/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "mergeconflictwindow.h"

#include "diffview.h"
#include "gitrunner.h"
#include "githubclient.h"

#include <KActionCollection>
#include <KLocalizedString>
#include <KStandardAction>
#include <KToolBar>
#include <KToggleAction>
#include <KMessageBox>

#include <QAction>
#include <QFile>
#include <QFontDatabase>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSaveFile>
#include <QScrollArea>
#include <QSplitter>
#include <QStatusBar>
#include <QVBoxLayout>

namespace
{
/** 只读的等宽代码块，高度按行数自适应（最多 9 行，再多内部滚动） */
QWidget *makePane(const QString &title, const QString &text, QWidget *parent)
{
    auto *pane = new QWidget(parent);
    auto *layout = new QVBoxLayout(pane);
    layout->setContentsMargins(0, 0, 0, 0);

    auto *label = new QLabel(title, pane);
    QFont f = label->font();
    f.setBold(true);
    label->setFont(f);
    layout->addWidget(label);

    auto *edit = new QPlainTextEdit(pane);
    edit->setReadOnly(true);
    edit->setLineWrapMode(QPlainTextEdit::NoWrap);
    edit->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    edit->setPlainText(text);

    const int lines = qBound(2, text.count(QLatin1Char('\n')) + 1, 9);
    const int lineHeight = edit->fontMetrics().lineSpacing();
    edit->setFixedHeight(lines * lineHeight + 14);
    layout->addWidget(edit);

    return pane;
}
}

MergeConflictWindow::MergeConflictWindow(GitHubClient *client, const QString &repoPath, QWidget *parent)
    : KXmlGuiWindow(parent)
    , m_client(client)
    , m_git(new GitRunner(this))
    , m_repoPath(repoPath)
{
    m_git->setRepository(repoPath);
    m_git->setToken(client ? client->token() : QString());

    buildUi();
    setupActions();

    setWindowTitle(i18n("解决冲突 — %1", repoPath));
    setupGUI(Default, QStringLiteral("conflictui.rc"));
    resize(1100, 820);

    reload();
}

void MergeConflictWindow::buildUi()
{
    auto *splitter = new QSplitter(Qt::Horizontal, this);

    auto *left = new QWidget(splitter);
    auto *leftLayout = new QVBoxLayout(left);
    leftLayout->setContentsMargins(0, 0, 0, 0);
    leftLayout->addWidget(new QLabel(i18n("冲突文件"), left));

    m_fileList = new QListWidget(left);
    connect(m_fileList, &QListWidget::currentRowChanged, this, &MergeConflictWindow::onFileSelected);
    leftLayout->addWidget(m_fileList, 1);

    auto *right = new QWidget(splitter);
    auto *rightLayout = new QVBoxLayout(right);
    rightLayout->setContentsMargins(0, 0, 0, 0);

    m_header = new QLabel(i18n("正在扫描…"), right);
    m_header->setTextInteractionFlags(Qt::TextSelectableByMouse);
    rightLayout->addWidget(m_header);

    auto *scroll = new QScrollArea(right);
    scroll->setWidgetResizable(true);
    m_cardHost = new QWidget(scroll);
    m_cardLayout = new QVBoxLayout(m_cardHost);
    scroll->setWidget(m_cardHost);
    rightLayout->addWidget(scroll, 1);

    auto *buttonRow = new QHBoxLayout;
    auto *saveButton = new QPushButton(QIcon::fromTheme(QStringLiteral("dialog-ok-apply")),
                                       i18n("保存当前文件并暂存"), right);
    connect(saveButton, &QPushButton::clicked, this, &MergeConflictWindow::saveCurrentFile);
    buttonRow->addWidget(saveButton);

    auto *oursAll = new QPushButton(i18n("当前文件全部用我方"), right);
    connect(oursAll, &QPushButton::clicked, this, &MergeConflictWindow::useOursForAll);
    buttonRow->addWidget(oursAll);

    auto *theirsAll = new QPushButton(i18n("当前文件全部用对方"), right);
    connect(theirsAll, &QPushButton::clicked, this, &MergeConflictWindow::useTheirsForAll);
    buttonRow->addWidget(theirsAll);

    auto *worktree = new QPushButton(i18n("标记为已解决（保留工作区）"), right);
    connect(worktree, &QPushButton::clicked, this, &MergeConflictWindow::takeWorktreeAsResolved);
    buttonRow->addWidget(worktree);
    buttonRow->addStretch(1);
    rightLayout->addLayout(buttonRow);

    splitter->addWidget(left);
    splitter->addWidget(right);
    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes({300, 800});

    setCentralWidget(splitter);
}

void MergeConflictWindow::setupActions()
{
    auto *reloadAction = actionCollection()->addAction(QStringLiteral("reload"), this, &MergeConflictWindow::reload);
    reloadAction->setText(i18n("重新扫描"));
    reloadAction->setIcon(QIcon::fromTheme(QStringLiteral("view-refresh")));
    actionCollection()->setDefaultShortcut(reloadAction, QKeySequence::Refresh);

    auto *oursAllAction = actionCollection()->addAction(QStringLiteral("ours_all"), this, &MergeConflictWindow::useOursForAll);
    oursAllAction->setText(i18n("当前文件全部用我方"));
    oursAllAction->setIcon(QIcon::fromTheme(QStringLiteral("go-previous")));

    auto *theirsAllAction = actionCollection()->addAction(QStringLiteral("theirs_all"), this, &MergeConflictWindow::useTheirsForAll);
    theirsAllAction->setText(i18n("当前文件全部用对方"));
    theirsAllAction->setIcon(QIcon::fromTheme(QStringLiteral("go-next")));

    auto *saveAction = actionCollection()->addAction(QStringLiteral("save_resolved"), this, &MergeConflictWindow::saveCurrentFile);
    saveAction->setText(i18n("保存并暂存当前文件"));
    saveAction->setIcon(QIcon::fromTheme(QStringLiteral("dialog-ok-apply")));

    auto *toggleToolbar = qobject_cast<KToggleAction *>(
        KStandardAction::create(KStandardAction::ShowToolbar, this, nullptr, actionCollection()));
    if (toggleToolbar) {
        connect(toggleToolbar, &QAction::toggled, this, [this](bool checked) {
            const auto bars = toolBars();
            for (KToolBar *bar : bars) { bar->setVisible(checked); }
        });
    }
    auto *toggleStatusbar = qobject_cast<KToggleAction *>(
        KStandardAction::create(KStandardAction::ShowStatusbar, this, nullptr, actionCollection()));
    if (toggleStatusbar) {
        connect(toggleStatusbar, &QAction::toggled, this, [this](bool checked) {
            statusBar()->setVisible(checked);
        });
    }

    auto *closeAction = actionCollection()->addAction(QStringLiteral("close_window"), this, &QWidget::close);
    closeAction->setText(i18n("关闭"));
    closeAction->setIcon(QIcon::fromTheme(QStringLiteral("window-close")));
    actionCollection()->setDefaultShortcut(closeAction, QKeySequence(Qt::Key_Escape));
}

MergeConflictWindow::FileState &MergeConflictWindow::stateFor(const QString &path)
{
    FileState &state = m_states[path];
    if (!state.loaded) {
        state.loaded = true;

        QFile file(QStringLiteral("%1/%2").arg(m_repoPath, path));
        if (!file.open(QIODevice::ReadOnly)) {
            state.error = i18n("读不到这个文件（可能被删除了，属于「删除/修改」冲突）");
            return state;
        }

        state.parsed = ConflictParser::parse(QString::fromUtf8(file.readAll()));
        state.choices.fill(ConflictParser::Choice::Undecided, state.parsed.chunks.size());
    }
    return state;
}

void MergeConflictWindow::reload()
{
    m_states.clear();
    m_fileList->clear();
    m_currentPath.clear();
    if (m_cardLayout) {
        while (QLayoutItem *item = m_cardLayout->takeAt(0)) {
            if (auto *w = item->widget()) {
                w->deleteLater();
            }
            delete item;
        }
    }
    m_cards.clear();

    statusBar()->showMessage(i18n("正在扫描未合并文件…"));

    // --diff-filter=U 直接列出「未合并」的路径，比解析 status 更直接
    m_git->run({QStringLiteral("diff"), QStringLiteral("--name-only"), QStringLiteral("--diff-filter=U"), QStringLiteral("-z")},
               [this](const GitRunner::Result &result) {
                   if (!result.ok) {
                       m_header->setText(i18n("扫描失败：%1", result.message()));
                       return;
                   }

                   const QStringList paths = result.out.split(QLatin1Char('\0'), Qt::SkipEmptyParts);
                   for (const QString &path : paths) {
                       auto *item = new QListWidgetItem(m_fileList);
                       item->setText(path);
                       item->setData(Qt::UserRole, path);
                   }

                   if (paths.isEmpty()) {
                       m_header->setText(i18n("没有未解决的冲突。"));
                       statusBar()->showMessage(i18n("干净"), 4000);
                       return;
                   }

                   m_header->setText(i18n("%1 个文件有冲突", paths.size()));
                   statusBar()->showMessage(i18n("%1 个文件待解决", paths.size()), 5000);
                   m_fileList->setCurrentRow(0);
               });
}

void MergeConflictWindow::onFileSelected()
{
    auto *item = m_fileList->currentItem();
    if (!item) {
        return;
    }
    m_currentPath = item->data(Qt::UserRole).toString();
    stateFor(m_currentPath); // 确保已加载
    rebuildCards();
}

QWidget *MergeConflictWindow::makeChunkCard(int index, const ConflictParser::Chunk &chunk)
{
    auto *box = new QGroupBox(i18n("第 %1 块 · 第 %2–%3 行", index + 1, chunk.startLine, chunk.endLine), m_cardHost);
    auto *layout = new QVBoxLayout(box);

    auto *columns = new QHBoxLayout;
    columns->addWidget(makePane(i18n("我方（%1）", chunk.oursLabel), chunk.ours, box));
    columns->addWidget(makePane(i18n("对方（%1）", chunk.theirsLabel), chunk.theirs, box));
    layout->addLayout(columns);

    if (chunk.hasBase()) {
        auto *baseNote = new QLabel(i18n("（这块有共同祖先，共 %1 行，未显示）",
                                         chunk.base.count(QLatin1Char('\n')) + 1),
                                    box);
        baseNote->setEnabled(false);
        layout->addWidget(baseNote);
    }

    auto *row = new QHBoxLayout;
    const ConflictParser::Choice current = m_states.value(m_currentPath).choices.value(index,
                                                                                       ConflictParser::Choice::Undecided);

    const auto addChoiceButton = [&](const QString &text, ConflictParser::Choice choice) {
        auto *button = new QPushButton(text, box);
        button->setCheckable(true);
        button->setChecked(current == choice);
        connect(button, &QPushButton::clicked, this, [this, index, choice]() {
            setChoice(index, choice);
        });
        row->addWidget(button);
        return button;
    };

    addChoiceButton(i18n("用我方"), ConflictParser::Choice::Ours);
    addChoiceButton(i18n("用对方"), ConflictParser::Choice::Theirs);
    addChoiceButton(i18n("两边都要"), ConflictParser::Choice::Both);
    addChoiceButton(i18n("稍后决定"), ConflictParser::Choice::Undecided);

    row->addStretch(1);
    layout->addLayout(row);

    return box;
}

void MergeConflictWindow::rebuildCards()
{
    for (auto *card : m_cards) {
        card->deleteLater();
    }
    m_cards.clear();
    while (QLayoutItem *item = m_cardLayout->takeAt(0)) {
        if (auto *w = item->widget()) {
            w->deleteLater();
        }
        delete item;
    }

    auto *item = m_fileList->currentItem();
    if (!item) {
        return;
    }

    FileState &state = stateFor(m_currentPath);

    if (!state.error.isEmpty()) {
        auto *label = new QLabel(state.error, m_cardHost);
        label->setWordWrap(true);
        m_cardLayout->addWidget(label);
        m_cardLayout->addStretch(1);
        updateHeaderLabel();
        return;
    }

    if (state.parsed.chunks.isEmpty()) {
        auto *label = new QLabel(i18n("这个文件没有冲突标记：属于「删除/修改」或「两边都新增」这类冲突，"
                                      "只能整文件取舍。\n\n"
                                      "用下面的按钮选一边，或者先手工编辑这个文件，然后点「标记为已解决」。"),
                                 m_cardHost);
        label->setWordWrap(true);
        m_cardLayout->addWidget(label);

        auto *row = new QHBoxLayout;
        auto *keepOurs = new QPushButton(i18n("整文件用我方"), m_cardHost);
        connect(keepOurs, &QPushButton::clicked, this, [this]() {
            checkoutWholeFile(true);
        });
        auto *keepTheirs = new QPushButton(i18n("整文件用对方"), m_cardHost);
        connect(keepTheirs, &QPushButton::clicked, this, [this]() {
            checkoutWholeFile(false);
        });
        row->addWidget(keepOurs);
        row->addWidget(keepTheirs);
        row->addStretch(1);
        auto *wrapper = new QWidget(m_cardHost);
        wrapper->setLayout(row);
        m_cardLayout->addWidget(wrapper);
        m_cards.append(wrapper);
    } else {
        for (int i = 0; i < state.parsed.chunks.size(); ++i) {
            auto *card = makeChunkCard(i, state.parsed.chunks.at(i));
            m_cardLayout->addWidget(card);
            m_cards.append(card);
        }
    }

    m_cardLayout->addStretch(1);
    updateHeaderLabel();
}

void MergeConflictWindow::updateHeaderLabel()
{
    auto *item = m_fileList->currentItem();
    if (!item) {
        return;
    }
    const FileState &state = m_states.value(m_currentPath);
    if (state.parsed.chunks.isEmpty()) {
        m_header->setText(i18n("%1 — 没有冲突标记，需要整文件取舍", m_currentPath));
        return;
    }

    int decided = 0;
    for (const auto choice : state.choices) {
        if (choice != ConflictParser::Choice::Undecided) {
            ++decided;
        }
    }
    m_header->setText(i18n("%1 — %2 块冲突，已决定 %3 块", m_currentPath, state.parsed.chunks.size(), decided));
}

void MergeConflictWindow::setChoice(int chunkIndex, ConflictParser::Choice choice)
{
    FileState &state = stateFor(m_currentPath);
    if (chunkIndex < 0 || chunkIndex >= state.choices.size()) {
        return;
    }
    state.choices[chunkIndex] = choice;
    rebuildCards();
}

void MergeConflictWindow::useOursForAll()
{
    FileState &state = stateFor(m_currentPath);
    state.choices.fill(ConflictParser::Choice::Ours, state.parsed.chunks.size());
    rebuildCards();
}

void MergeConflictWindow::useTheirsForAll()
{
    FileState &state = stateFor(m_currentPath);
    state.choices.fill(ConflictParser::Choice::Theirs, state.parsed.chunks.size());
    rebuildCards();
}

void MergeConflictWindow::saveCurrentFile()
{
    if (m_currentPath.isEmpty()) {
        return;
    }

    FileState &state = stateFor(m_currentPath);
    if (state.parsed.chunks.isEmpty()) {
        KMessageBox::information(this,
                                 i18n("这个文件没有冲突标记，请用「整文件用我方/对方」或"
                                      "「标记为已解决（保留工作区）」。"),
                                 i18n("无法按块保存"));
        return;
    }

    int undecided = 0;
    for (const auto choice : state.choices) {
        if (choice == ConflictParser::Choice::Undecided) {
            ++undecided;
        }
    }
    if (undecided > 0) {
        const auto answer = KMessageBox::warningContinueCancel(
            this,
            i18n("还有 %1 块没有决定。\n\n这些块会原样保留冲突标记（<<<<<<<），"
                 "文件不会被 git 标记为已解决。要继续吗？",
                 undecided),
            i18n("还有未决的块"),
            KGuiItem(i18n("继续保存")));
        if (answer != KMessageBox::Continue) {
            return;
        }
    }

    const QString merged = ConflictParser::rebuild(state.parsed, state.choices);
    const QString fullPath = QStringLiteral("%1/%2").arg(m_repoPath, m_currentPath);

    QSaveFile file(fullPath);
    if (!file.open(QIODevice::WriteOnly)) {
        KMessageBox::error(this, i18n("写不进 %1", fullPath), i18n("保存失败"));
        return;
    }
    file.write(merged.toUtf8());
    if (!file.commit()) {
        KMessageBox::error(this, i18n("写入失败"), i18n("保存失败"));
        return;
    }

    // 有未决块时不 add：留着标记，git 仍认为它未解决，这是合乎预期的
    if (undecided > 0) {
        statusBar()->showMessage(i18n("已保存，但还有未决的块"), 5000);
        return;
    }

    m_git->run({QStringLiteral("add"), QStringLiteral("--"), m_currentPath},
               [this](const GitRunner::Result &result) {
                   if (!result.ok) {
                       KMessageBox::error(this, result.message(), i18n("标记为已解决失败"));
                       return;
                   }
                   statusBar()->showMessage(i18n("已保存并标记为已解决"), 4000);
                   reload();
               });
}

void MergeConflictWindow::takeWorktreeAsResolved()
{
    if (m_currentPath.isEmpty()) {
        return;
    }
    m_git->run({QStringLiteral("add"), QStringLiteral("--"), m_currentPath},
               [this](const GitRunner::Result &result) {
                   if (!result.ok) {
                       KMessageBox::error(this, result.message(), i18n("标记失败"));
                       return;
                   }
                   statusBar()->showMessage(i18n("已标记为已解决"), 4000);
                   reload();
               });
}

void MergeConflictWindow::checkoutWholeFile(bool ours)
{
    if (m_currentPath.isEmpty()) {
        return;
    }
    const QString flag = ours ? QStringLiteral("--ours") : QStringLiteral("--theirs");
    m_git->run({QStringLiteral("checkout"), flag, QStringLiteral("--"), m_currentPath},
               [this](const GitRunner::Result &result) {
                   if (!result.ok) {
                       KMessageBox::error(this, result.message(), i18n("取整文件失败"));
                       return;
                   }
                   m_git->run({QStringLiteral("add"), QStringLiteral("--"), m_currentPath},
                              [this](const GitRunner::Result &r2) {
                                  if (!r2.ok) {
                                      KMessageBox::error(this, r2.message(), i18n("标记失败"));
                                      return;
                                  }
                                  reload();
                              });
               });
}

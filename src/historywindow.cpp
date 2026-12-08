/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "historywindow.h"

#include "diffview.h"
#include "graphdelegate.h"
#include "gitrunner.h"
#include "githubclient.h"

#include <KActionCollection>
#include <QClipboard>
#include <QDesktopServices>
#include <QGuiApplication>
#include <QUrl>

#include <KLocalizedString>
#include <KStandardAction>
#include <KToolBar>
#include <KToggleAction>

#include <QAction>
#include <QClipboard>
#include <QGuiApplication>
#include <QHeaderView>
#include <QSplitter>
#include <QStatusBar>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace
{
// 用不可能出现在提交信息里的控制字符做分隔，省掉一堆转义处理
constexpr QChar FIELD_SEP(0x1f);
constexpr QChar RECORD_SEP(0x1e);
}

HistoryWindow::HistoryWindow(GitHubClient *client, const QString &repoPath, QWidget *parent)
    : KXmlGuiWindow(parent)
    , m_client(client)
    , m_git(new GitRunner(this))
    , m_repoPath(repoPath)
{
    m_git->setRepository(repoPath);
    m_git->setToken(client ? client->token() : QString());

    buildUi();
    setupActions();

    setWindowTitle(i18n("提交历史 — %1", repoPath));
    setupGUI(Default, QStringLiteral("historyui.rc"));
    resize(1080, 760);

    reload();
}

void HistoryWindow::buildUi()
{
    auto *splitter = new QSplitter(Qt::Vertical, this);

    m_table = new QTreeWidget(splitter);
    m_table->setRootIsDecorated(false);
    m_table->setAlternatingRowColors(true);
    m_table->setUniformRowHeights(true);
    m_table->setColumnCount(6);
    m_table->setHeaderLabels({i18n("图"), i18n("哈希"), i18n("标题"), i18n("作者"), i18n("日期"), i18n("引用")});
    m_table->header()->setSectionResizeMode(0, QHeaderView::Fixed);
    m_table->header()->resizeSection(0, 60);
    m_table->header()->setSectionResizeMode(2, QHeaderView::Stretch);
    m_graphDelegate = new GraphDelegate(m_table);
    m_table->setItemDelegateForColumn(0, m_graphDelegate);
    connect(m_table, &QTreeWidget::itemSelectionChanged, this, &HistoryWindow::onSelectionChanged);

    m_patch = new DiffView(splitter);

    splitter->addWidget(m_table);
    splitter->addWidget(m_patch);
    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes({280, 460});

    setCentralWidget(splitter);
}

void HistoryWindow::setupActions()
{
    auto *reloadAction = actionCollection()->addAction(QStringLiteral("reload"), this, &HistoryWindow::reload);
    reloadAction->setText(i18n("刷新"));
    reloadAction->setIcon(QIcon::fromTheme(QStringLiteral("view-refresh")));
    actionCollection()->setDefaultShortcut(reloadAction, QKeySequence::Refresh);

    auto *copyAction = actionCollection()->addAction(QStringLiteral("copy_hash"), this, &HistoryWindow::copyHash);
    copyAction->setText(i18n("复制哈希"));
    copyAction->setIcon(QIcon::fromTheme(QStringLiteral("edit-copy")));
    actionCollection()->setDefaultShortcut(copyAction, QKeySequence(QStringLiteral("Ctrl+Shift+C")));

    auto *copySubjectAction = actionCollection()->addAction(QStringLiteral("copy_subject"), this, &HistoryWindow::copySubject);
    copySubjectAction->setText(i18n("复制提交标题"));
    copySubjectAction->setIcon(QIcon::fromTheme(QStringLiteral("edit-copy")));

    auto *openDirAction = actionCollection()->addAction(QStringLiteral("open_repo_dir"), this, &HistoryWindow::openRepoDirectory);
    openDirAction->setText(i18n("在文件管理器打开仓库"));
    openDirAction->setIcon(QIcon::fromTheme(QStringLiteral("document-open-folder")));

    // 标准显示开关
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

void HistoryWindow::copySubject()
{
    if (m_currentHash.isEmpty()) {
        return;
    }
    auto *item = m_table->currentItem();
    if (!item) {
        return;
    }
    QGuiApplication::clipboard()->setText(item->text(2));
    statusBar()->showMessage(i18n("已复制提交标题"), 3000);
}

void HistoryWindow::openRepoDirectory()
{
    if (!m_repoPath.isEmpty()) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(m_repoPath));
    }
}

void HistoryWindow::reload()
{
    statusBar()->showMessage(i18n("正在读取提交历史…"));
    m_table->clear();
    m_patch->showMessage(i18n("选一个提交看它的改动。"));

    // 注意：git 的 pretty 格式里没有 %1/%2，分隔符要用真实的控制字符拼进去
    QString format = QStringLiteral("%h") + FIELD_SEP + QStringLiteral("%p") + FIELD_SEP
        + QStringLiteral("%an") + FIELD_SEP + QStringLiteral("%ad") + FIELD_SEP
        + QStringLiteral("%d") + FIELD_SEP + QStringLiteral("%s") + RECORD_SEP;

    m_git->run({QStringLiteral("log"), QStringLiteral("--all"), QStringLiteral("-n"), QStringLiteral("200"),
                QStringLiteral("--date=short"), QStringLiteral("--pretty=format:") + format},
               [this](const GitRunner::Result &result) {
                   if (!result.ok) {
                       statusBar()->showMessage(result.message(), 8000);
                       return;
                   }

                   const QStringList records = result.out.split(RECORD_SEP, Qt::SkipEmptyParts);
                   for (const QString &record : records) {
                       const QString clean = record.trimmed();
                       if (clean.isEmpty()) {
                           continue;
                       }
                       const QStringList fields = clean.split(FIELD_SEP);
                       if (fields.size() < 6) {
                           continue;
                       }

                       auto *item = new QTreeWidgetItem(m_table);
                       // 第 0 列留空，由 GraphDelegate 画分叉线
                       item->setText(1, fields.at(0));   // 哈希
                       item->setText(2, fields.at(5));   // 标题
                       item->setText(3, fields.at(2));   // 作者
                       item->setText(4, fields.at(3));   // 日期
                       QString refs = fields.at(4);
                       refs.remove(QLatin1Char('(')).remove(QLatin1Char(')'));
                       item->setText(5, refs.trimmed());
                       item->setData(1, Qt::UserRole, fields.at(0));
                       item->setData(1, Qt::UserRole + 1,
                                     fields.at(1).split(QLatin1Char(' '), Qt::SkipEmptyParts));
                   }

                   // 给每个提交分配 lane，交给绘制代理
                   QVector<GraphModel::Node> nodes;
                   nodes.reserve(m_table->topLevelItemCount());
                   for (int i = 0; i < m_table->topLevelItemCount(); ++i) {
                       auto *item = m_table->topLevelItem(i);
                       GraphModel::Node node;
                       node.hash = item->text(1);
                       node.parents = item->data(1, Qt::UserRole + 1).toStringList();
                       nodes.append(node);
                   }
                   m_graphNodes = GraphModel::assign(nodes);
                   m_graphDelegate->setNodes(m_graphNodes);
                   m_table->header()->resizeSection(0,
                       14 + GraphModel::laneCount(m_graphNodes) * 16);

                   statusBar()->showMessage(i18n("%1 个提交", m_table->topLevelItemCount()), 4000);
                   if (m_table->topLevelItemCount() > 0) {
                       m_table->setCurrentItem(m_table->topLevelItem(0));
                   }
               });
}

void HistoryWindow::onSelectionChanged()
{
    auto *item = m_table->currentItem();
    if (!item) {
        return;
    }
    m_currentHash = item->data(1, Qt::UserRole).toString();
    if (m_currentHash.isEmpty()) {
        return;
    }

    statusBar()->showMessage(i18n("%1 · %2 · %3", item->text(1), item->text(2), item->text(4)));

    // --format= 只要 patch 本身，喂给现成的 diff 着色器
    m_git->run({QStringLiteral("show"), QStringLiteral("--format="), QStringLiteral("--patch"), m_currentHash},
               [this](const GitRunner::Result &result) {
                   if (result.out.trimmed().isEmpty()) {
                       m_patch->showMessage(i18n("这个提交没有可显示的改动（可能是空提交或合并提交）。"));
                       return;
                   }
                   m_patch->showPatch(m_currentHash, result.out);
               });
}

void HistoryWindow::copyHash()
{
    if (m_currentHash.isEmpty()) {
        return;
    }
    QGuiApplication::clipboard()->setText(m_currentHash);
    statusBar()->showMessage(i18n("已复制 %1", m_currentHash), 3000);
}

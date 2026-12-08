/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "localrepowindow.h"

#include "conflictparser.h"
#include "diffview.h"
#include "githubclient.h"
#include "appconfig.h"
#include "gitrunner.h"
#include "historywindow.h"
#include "mergeconflictwindow.h"

#include <KActionCollection>
#include <KLocalizedString>
#include <KStandardAction>
#include <KToolBar>
#include <KToggleAction>
#include <KMessageBox>

#include <QAction>
#include <QDialog>
#include <QClipboard>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QGuiApplication>
#include <QProcess>
#include <QUrl>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QStandardPaths>
#include <QSplitter>
#include <QStatusBar>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace
{
constexpr int COL_STATE = 0;
constexpr int COL_PATH = 1;

}

LocalRepoWindow::LocalRepoWindow(GitHubClient *client, QWidget *parent)
    : KXmlGuiWindow(parent)
    , m_client(client)
    , m_git(new GitRunner(this))
{
    m_git->setToken(client->token());
    connect(m_git, &GitRunner::progressLine, this, [this](const QString &line) {
        if (!line.isEmpty()) {
            statusBar()->showMessage(line, 1500);
        }
    });
    connect(m_git, &GitRunner::busyChanged, this, &LocalRepoWindow::setBusy);

    buildUi();
    setupActions();

    setWindowTitle(i18n("本地仓库 — %1", i18n("未打开")));
    setupGUI(Default, QStringLiteral("localrepoui.rc"));
    resize(1180, 780);

    m_diff->showMessage(i18n("先打开一个 Git 仓库（文件 → 打开仓库…），"
                             "或者直接克隆一个到本地。"));
    updateCommitButton();
}

void LocalRepoWindow::buildUi()
{
    auto *central = new QWidget(this);
    auto *layout = new QVBoxLayout(central);
    layout->setContentsMargins(6, 6, 6, 6);

    // ---- 顶部：仓库路径 ----
    auto *topRow = new QHBoxLayout;
    m_pathLabel = new QLabel(i18n("未打开仓库"), central);
    m_pathLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    topRow->addWidget(m_pathLabel, 1);

    auto *openButton = new QPushButton(QIcon::fromTheme(QStringLiteral("folder-open")), i18n("打开…"), central);
    connect(openButton, &QPushButton::clicked, this, &LocalRepoWindow::chooseRepository);
    topRow->addWidget(openButton);

    auto *cloneButton = new QPushButton(QIcon::fromTheme(QStringLiteral("vcs-clone")), i18n("克隆…"), central);
    connect(cloneButton, &QPushButton::clicked, this, &LocalRepoWindow::cloneRepository);
    topRow->addWidget(cloneButton);
    layout->addLayout(topRow);

    // ---- 主体：分支 | (改动文件 / diff) ----
    auto *outer = new QSplitter(Qt::Horizontal, central);

    auto *leftPanel = new QWidget(outer);
    auto *leftLayout = new QVBoxLayout(leftPanel);
    leftLayout->setContentsMargins(0, 0, 0, 0);
    leftLayout->addWidget(new QLabel(i18n("分支"), leftPanel));

    m_branches = new QListWidget(leftPanel);
    m_branches->setUniformItemSizes(true);
    leftLayout->addWidget(m_branches, 1);

    auto *switchButton = new QPushButton(i18n("切换到选中分支"), leftPanel);
    connect(switchButton, &QPushButton::clicked, this, &LocalRepoWindow::switchBranch);
    leftLayout->addWidget(switchButton);

    // 改动文件 + 按钮 组成上半区，diff 在下半区
    auto *filesPane = new QWidget;
    auto *filesLayout = new QVBoxLayout(filesPane);
    filesLayout->setContentsMargins(0, 0, 0, 0);

    m_files = new QTreeWidget(filesPane);
    m_files->setRootIsDecorated(false);
    m_files->setAlternatingRowColors(true);
    m_files->setUniformRowHeights(true);
    m_files->setColumnCount(2);
    m_files->setHeaderLabels({i18n("状态"), i18n("文件")});
    m_files->header()->setSectionResizeMode(COL_PATH, QHeaderView::Stretch);
    connect(m_files, &QTreeWidget::itemChanged, this, &LocalRepoWindow::onFileItemChanged);
    connect(m_files, &QTreeWidget::itemSelectionChanged, this, &LocalRepoWindow::onFileSelectionChanged);
    filesLayout->addWidget(m_files, 1);

    auto *fileButtons = new QWidget(filesPane);
    auto *fileButtonLayout = new QHBoxLayout(fileButtons);
    fileButtonLayout->setContentsMargins(0, 0, 0, 0);
    auto *stageAllButton = new QPushButton(i18n("全部暂存"), fileButtons);
    connect(stageAllButton, &QPushButton::clicked, this, &LocalRepoWindow::stageAll);
    auto *unstageAllButton = new QPushButton(i18n("全部取消暂存"), fileButtons);
    connect(unstageAllButton, &QPushButton::clicked, this, &LocalRepoWindow::unstageAll);
    fileButtonLayout->addWidget(stageAllButton);
    fileButtonLayout->addWidget(unstageAllButton);
    fileButtonLayout->addStretch(1);
    filesLayout->addWidget(fileButtons);

    m_diff = new DiffView;

    auto *rightSplitter = new QSplitter(Qt::Vertical, outer);
    rightSplitter->addWidget(filesPane);
    rightSplitter->addWidget(m_diff);
    rightSplitter->setStretchFactor(0, 0);
    rightSplitter->setStretchFactor(1, 1);
    rightSplitter->setSizes({220, 420});

    outer->addWidget(leftPanel);
    outer->addWidget(rightSplitter);
    outer->setStretchFactor(0, 0);
    outer->setStretchFactor(1, 1);
    outer->setSizes({240, 900});
    layout->addWidget(outer, 1);

    // ---- 底部：提交 ----
    auto *commitRow = new QHBoxLayout;
    m_commitMessage = new QPlainTextEdit(central);
    m_commitMessage->setPlaceholderText(i18n("提交信息（第一行是标题，空行之后是正文）"));
    m_commitMessage->setFixedHeight(80);
    connect(m_commitMessage, &QPlainTextEdit::textChanged, this, &LocalRepoWindow::updateCommitButton);
    commitRow->addWidget(m_commitMessage, 1);

    m_commitButton = new QPushButton(QIcon::fromTheme(QStringLiteral("vcs-commit")), i18n("提交已暂存"), central);
    m_commitButton->setMinimumHeight(36);
    connect(m_commitButton, &QPushButton::clicked, this, &LocalRepoWindow::commit);
    commitRow->addWidget(m_commitButton);
    layout->addLayout(commitRow);

    setCentralWidget(central);

    m_summaryLabel = new QLabel(this);
    statusBar()->addPermanentWidget(m_summaryLabel);
}

void LocalRepoWindow::setupActions()
{
    auto *openAction = actionCollection()->addAction(QStringLiteral("open_repo"), this, &LocalRepoWindow::chooseRepository);
    openAction->setText(i18n("打开仓库…"));
    openAction->setIcon(QIcon::fromTheme(QStringLiteral("folder-open")));
    actionCollection()->setDefaultShortcut(openAction, QKeySequence(QStringLiteral("Ctrl+O")));

    auto *cloneAction = actionCollection()->addAction(QStringLiteral("clone"), this, &LocalRepoWindow::cloneRepository);
    cloneAction->setText(i18n("克隆…"));
    cloneAction->setIcon(QIcon::fromTheme(QStringLiteral("vcs-clone")));

    auto *refreshAction = actionCollection()->addAction(QStringLiteral("refresh"), this, &LocalRepoWindow::refresh);
    refreshAction->setText(i18n("刷新"));
    refreshAction->setIcon(QIcon::fromTheme(QStringLiteral("view-refresh")));
    actionCollection()->setDefaultShortcut(refreshAction, QKeySequence::Refresh);

    auto *pullAction = actionCollection()->addAction(QStringLiteral("pull"), this, &LocalRepoWindow::pull);
    pullAction->setText(i18n("拉取"));
    pullAction->setIcon(QIcon::fromTheme(QStringLiteral("vcs-update")));

    auto *pushAction = actionCollection()->addAction(QStringLiteral("push"), this, &LocalRepoWindow::push);
    pushAction->setText(i18n("推送"));
    pushAction->setIcon(QIcon::fromTheme(QStringLiteral("vcs-commit")));

    auto *historyAction = actionCollection()->addAction(QStringLiteral("history"), this, &LocalRepoWindow::openHistory);
    historyAction->setText(i18n("提交历史…"));
    historyAction->setIcon(QIcon::fromTheme(QStringLiteral("view-history")));
    actionCollection()->setDefaultShortcut(historyAction, QKeySequence(QStringLiteral("Ctrl+H")));

    m_conflictsAction = actionCollection()->addAction(QStringLiteral("conflicts"), this, &LocalRepoWindow::resolveConflicts);
    m_conflictsAction->setText(i18n("解决冲突…"));
    m_conflictsAction->setIcon(QIcon::fromTheme(QStringLiteral("dialog-warning")));
    m_conflictsAction->setEnabled(false);

    auto *stageAllAction = actionCollection()->addAction(QStringLiteral("stage_all"), this, &LocalRepoWindow::stageAll);
    stageAllAction->setText(i18n("全部暂存"));
    stageAllAction->setIcon(QIcon::fromTheme(QStringLiteral("list-add")));

    auto *unstageAllAction = actionCollection()->addAction(QStringLiteral("unstage_all"), this, &LocalRepoWindow::unstageAll);
    unstageAllAction->setText(i18n("全部取消暂存"));
    unstageAllAction->setIcon(QIcon::fromTheme(QStringLiteral("list-remove")));

    auto *terminalAction = actionCollection()->addAction(QStringLiteral("open_terminal"), this, &LocalRepoWindow::openInTerminal);
    terminalAction->setText(i18n("在终端打开"));
    terminalAction->setIcon(QIcon::fromTheme(QStringLiteral("utilities-terminal")));
    actionCollection()->setDefaultShortcut(terminalAction, QKeySequence(QStringLiteral("Ctrl+`")));

    auto *copyPathAction = actionCollection()->addAction(QStringLiteral("copy_path"), this, &LocalRepoWindow::copyRepoPath);
    copyPathAction->setText(i18n("复制仓库路径"));
    copyPathAction->setIcon(QIcon::fromTheme(QStringLiteral("edit-copy")));

    auto *remoteAction = actionCollection()->addAction(QStringLiteral("open_remote"), this, &LocalRepoWindow::openRemoteInBrowser);
    remoteAction->setText(i18n("在浏览器打开远端"));
    remoteAction->setIcon(QIcon::fromTheme(QStringLiteral("applications-internet")));

    // 标准显示开关
    auto *toggleToolbar = qobject_cast<KToggleAction *>(
        KStandardAction::create(KStandardAction::ShowToolbar, this, nullptr, actionCollection()));
    if (toggleToolbar) {
        connect(toggleToolbar, &QAction::toggled, this, [this](bool checked) {
            const auto bars = toolBars();
            for (KToolBar *bar : bars) {
                bar->setVisible(checked);
            }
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

void LocalRepoWindow::openHistory()
{
    if (m_repoPath.isEmpty()) {
        return;
    }
    auto *window = new HistoryWindow(m_client, m_repoPath, this);
    window->setAttribute(Qt::WA_DeleteOnClose);
    window->show();
}

void LocalRepoWindow::resolveConflicts()
{
    if (m_repoPath.isEmpty()) {
        return;
    }
    auto *window = new MergeConflictWindow(m_client, m_repoPath, this);
    window->setAttribute(Qt::WA_DeleteOnClose);
    window->show();
}

void LocalRepoWindow::openInTerminal()
{
    if (m_repoPath.isEmpty()) {
        return;
    }
    // 优先用 KDE 终端，其次通用 x-terminal-emulator；都不在就退回文件管理器打开目录
    const QStringList terminals = {QStringLiteral("konsole"), QStringLiteral("x-terminal-emulator"),
                                   QStringLiteral("xfce4-terminal"), QStringLiteral("gnome-terminal")};
    for (const QString &terminal : terminals) {
        if (!QStandardPaths::findExecutable(terminal).isEmpty()) {
            QProcess::startDetached(terminal, {QStringLiteral("--working-directory"), m_repoPath});
            statusBar()->showMessage(i18n("已在终端打开 %1", m_repoPath), 3000);
            return;
        }
    }
    QDesktopServices::openUrl(QUrl::fromLocalFile(m_repoPath));
    statusBar()->showMessage(i18n("没有找到终端，已用文件管理器打开目录"), 3000);
}

void LocalRepoWindow::copyRepoPath()
{
    if (m_repoPath.isEmpty()) {
        return;
    }
    QGuiApplication::clipboard()->setText(m_repoPath);
    statusBar()->showMessage(i18n("已复制仓库路径：%1", m_repoPath), 3000);
}

void LocalRepoWindow::openRemoteInBrowser()
{
    if (m_repoPath.isEmpty()) {
        return;
    }
    // 从 remote.origin.url 解析网页地址：git@github.com:o/r.git 或 https://github.com/o/r.git
    QProcess git;
    git.setWorkingDirectory(m_repoPath);
    git.start(QStringLiteral("git"), {QStringLiteral("config"), QStringLiteral("--get"),
                                      QStringLiteral("remote.origin.url")});
    if (!git.waitForFinished(5000)) {
        return;
    }
    QString url = QString::fromUtf8(git.readAllStandardOutput()).trimmed();
    if (url.startsWith(QLatin1String("git@github.com:"))) {
        url = QStringLiteral("https://github.com/") + url.mid(QStringLiteral("git@github.com:").size());
    }
    if (url.endsWith(QLatin1String(".git"))) {
        url.chop(4);
    }
    if (url.startsWith(QLatin1String("https://")) || url.startsWith(QLatin1String("http://"))) {
        QDesktopServices::openUrl(QUrl(url));
    } else {
        statusBar()->showMessage(i18n("远端地址不是 GitHub HTTP 格式，无法在浏览器打开"), 5000);
    }
}

void LocalRepoWindow::chooseRepository()
{
    const QString start = m_repoPath.isEmpty() ? QDir::homePath() : m_repoPath;
    const QString dir = QFileDialog::getExistingDirectory(this, i18n("选择 Git 仓库目录"), start);
    if (!dir.isEmpty()) {
        openRepository(dir);
    }
}

void LocalRepoWindow::openRepository(const QString &path)
{
    const QString canonical = QFileInfo(path).absoluteFilePath();
    if (!QFileInfo(canonical).isDir()) {
        KMessageBox::error(this, i18n("不是一个目录：%1", path), i18n("打不开"));
        return;
    }

    m_git->setRepository(canonical);
    m_git->run({QStringLiteral("rev-parse"), QStringLiteral("--show-toplevel")},
               [this, canonical](const GitRunner::Result &result) {
                   if (!result.ok) {
                       m_repoPath = canonical;
                       m_pathLabel->setText(canonical);
                       m_files->clear();
                       m_branches->clear();
                       m_diff->showMessage(i18n("%1\n\n这个目录不是 Git 仓库。可以用「克隆…」从 GitHub 拉一个下来，"
                                                "或在终端里 git init。",
                                                canonical));
                       m_summaryLabel->setText(i18n("不是仓库"));
                       updateCommitButton();
                       return;
                   }

                   m_repoPath = result.out.trimmed();
                   setRepositoryPath(m_repoPath);
               });
}

void LocalRepoWindow::setRepositoryPath(const QString &path)
{
    m_repoPath = path;
    m_git->setRepository(path);
    m_pathLabel->setText(path);

    // 记住路径，桌面菜单的「打开最近的本地仓库」靠它
    AppConfig::self()->setLastLocalRepo(path);
    AppConfig::self()->save();
    setWindowTitle(i18n("本地仓库 — %1", QDir(path).dirName()));
    refresh();
}

void LocalRepoWindow::refresh()
{
    if (m_repoPath.isEmpty()) {
        return;
    }
    loadBranches();
    loadStatus();
}

void LocalRepoWindow::loadBranches()
{
    // 先拿本地分支集合（用来判断「远程分支是否已有同名本地分支」）
    m_git->run({QStringLiteral("branch"), QStringLiteral("--format=%(refname:short)")},
               [this](const GitRunner::Result &result) {
                   if (!result.ok) {
                       return;
                   }
                   m_localBranches.clear();
                   const QStringList lines = result.out.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
                   for (const QString &line : lines) {
                       m_localBranches.insert(line.trimmed());
                   }

                   // 再列全部（本地 + 远程）
                   m_git->run({QStringLiteral("branch"), QStringLiteral("--all"), QStringLiteral("--sort=-committerdate"),
                               QStringLiteral("--format=%(refname:short)")},
                              [this](const GitRunner::Result &allResult) {
                                  if (!allResult.ok) {
                                      return;
                                  }
                                  m_branches->clear();
                                  const QStringList all = allResult.out.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
                                  for (const QString &raw : all) {
                                      const QString name = raw.trimmed();
                                      if (name.isEmpty() || name.endsWith(QLatin1String("/HEAD"))) {
                                          continue;
                                      }
                                      auto *item = new QListWidgetItem(m_branches);
                                      item->setText(m_localBranches.contains(name) ? name : i18n("%1（远程）", name));
                                      item->setData(Qt::UserRole, name);
                                      if (m_localBranches.contains(name)) {
                                          item->setIcon(QIcon::fromTheme(QStringLiteral("vcs-branch")));
                                      }
                                  }
                              });
               });
}

void LocalRepoWindow::loadStatus()
{
    m_git->run({QStringLiteral("status"), QStringLiteral("--porcelain=v1"), QStringLiteral("-z"),
                QStringLiteral("--branch")},
               [this](const GitRunner::Result &result) {
                   if (!result.ok) {
                       reportError(i18n("读取状态失败"), result.message());
                       return;
                   }

                   const GitRunner::Status status = GitRunner::parseStatus(result.out);

                   m_updatingTree = true;
                   m_files->clear();
                   int staged = 0;
                   for (const auto &file : status.files) {
                       auto *item = new QTreeWidgetItem(m_files);
                       item->setText(COL_STATE, file.stateString());
                       item->setText(COL_PATH, file.originalPath.isEmpty()
                                                   ? file.path
                                                   : i18n("%1 ← %2", file.path, file.originalPath));
                       item->setData(COL_PATH, Qt::UserRole, file.path);
                       item->setData(COL_PATH, Qt::UserRole + 1, file.isUntracked());
                       item->setCheckState(COL_PATH, file.isStaged() ? Qt::Checked : Qt::Unchecked);
                       if (file.isStaged()) {
                           ++staged;
                       }
                   }
                   m_updatingTree = false;

                   // 自动选第一个文件，否则 diff 区一直停在提示文案上
                   if (m_files->topLevelItemCount() > 0 && !m_files->currentItem()) {
                       m_files->setCurrentItem(m_files->topLevelItem(0));
                   } else if (m_files->topLevelItemCount() == 0) {
                       m_diff->showMessage(i18n("工作区是干净的，没有待提交的改动。"));
                   }

                   QString parts;
                   if (!status.branch.isEmpty()) {
                       parts = status.detached ? i18n("HEAD 分离") : status.branch;
                   }
                   if (status.ahead > 0 || status.behind > 0) {
                       parts += i18n("（↑%1 ↓%2）", status.ahead, status.behind);
                   }
                   if (!status.upstream.isEmpty()) {
                       parts += i18n("  ⇢ %1", status.upstream);
                   }
                   m_summaryLabel->setText(parts);

                   m_conflictCount = 0;
                   for (const auto &file : status.files) {
                       if (ConflictParser::isConflictCode(file.indexStatus, file.worktreeStatus)) {
                           ++m_conflictCount;
                       }
                   }
                   if (m_conflictsAction) {
                       m_conflictsAction->setEnabled(m_conflictCount > 0);
                       m_conflictsAction->setText(m_conflictCount > 0
                                                      ? i18n("解决冲突（%1）…", m_conflictCount)
                                                      : i18n("解决冲突…"));
                   }

                   if (m_conflictCount > 0) {
                       statusBar()->showMessage(i18n("有 %1 个文件处于冲突状态，提交前必须解决", m_conflictCount), 0);
                   } else {
                       statusBar()->showMessage(i18n("%1 个改动，%2 个已暂存", status.files.size(), staged), 5000);
                   }
                   updateCommitButton();
               });
}

void LocalRepoWindow::showDiff(const QString &path, bool staged)
{
    if (path.isEmpty() || m_repoPath.isEmpty()) {
        m_diff->showMessage(i18n("选一个文件看改动。"));
        return;
    }

    QStringList args;
    if (staged) {
        args = {QStringLiteral("diff"), QStringLiteral("--cached"), QStringLiteral("--"), path};
    } else {
        args = {QStringLiteral("diff"), QStringLiteral("--"), path};
    }

    m_git->run(args, [this, path, staged](const GitRunner::Result &result) {
        if (result.out.startsWith(QLatin1String("* Unmerged path"))) {
            m_diff->showMessage(i18n("%1 处于冲突状态，没有可展示的普通 diff。\n\n"
                                     "用「仓库 → 解决冲突…」逐块选我方/对方，解决后再看这里的改动。",
                                     path));
            return;
        }
        if (!result.ok && result.out.isEmpty()) {
            // 未跟踪文件没有 diff：拿 /dev/null 对比，得到一份「全部新增」
            m_git->run({QStringLiteral("diff"), QStringLiteral("--no-index"), QStringLiteral("--"),
                        QStringLiteral("/dev/null"), path},
                       [this, path](const GitRunner::Result &added) {
                           m_diff->showPatch(path, added.out);
                       });
            return;
        }
        if (result.out.trimmed().isEmpty()) {
            m_diff->showMessage(staged ? i18n("这个文件没有已暂存的改动。")
                                       : i18n("这个文件在工作区没有改动（可能已全部暂存）。"));
            return;
        }
        m_diff->showPatch(path, result.out);
    });
}

void LocalRepoWindow::onFileSelectionChanged()
{
    auto *item = m_files->currentItem();
    if (!item) {
        return;
    }
    const QString path = item->data(COL_PATH, Qt::UserRole).toString();
    showDiff(path, item->checkState(COL_PATH) == Qt::Checked);
}

void LocalRepoWindow::onFileItemChanged(QTreeWidgetItem *item, int column)
{
    if (m_updatingTree || column != COL_PATH || !item) {
        return;
    }

    const QString path = item->data(COL_PATH, Qt::UserRole).toString();
    if (path.isEmpty()) {
        return;
    }

    // 勾上 = git add，取消 = git restore --staged（未跟踪文件直接不处理）
    if (item->checkState(COL_PATH) == Qt::Checked) {
        m_git->run({QStringLiteral("add"), QStringLiteral("--"), path}, [this](const GitRunner::Result &result) {
            if (!result.ok) {
                reportError(i18n("暂存失败"), result.message());
            }
            loadStatus();
        });
    } else if (!item->data(COL_PATH, Qt::UserRole + 1).toBool()) {
        m_git->run({QStringLiteral("restore"), QStringLiteral("--staged"), QStringLiteral("--"), path},
                   [this](const GitRunner::Result &result) {
                       if (!result.ok) {
                           reportError(i18n("取消暂存失败"), result.message());
                       }
                       loadStatus();
                   });
    }
}

void LocalRepoWindow::stageAll()
{
    if (m_repoPath.isEmpty()) {
        return;
    }
    m_git->run({QStringLiteral("add"), QStringLiteral("--all")}, [this](const GitRunner::Result &result) {
        if (!result.ok) {
            reportError(i18n("全部暂存失败"), result.message());
        }
        refresh();
    });
}

void LocalRepoWindow::unstageAll()
{
    if (m_repoPath.isEmpty()) {
        return;
    }
    m_git->run({QStringLiteral("reset")}, [this](const GitRunner::Result &result) {
        if (!result.ok) {
            reportError(i18n("取消暂存失败"), result.message());
        }
        refresh();
    });
}

void LocalRepoWindow::updateCommitButton()
{
    const bool hasMessage = m_commitMessage && !m_commitMessage->toPlainText().trimmed().isEmpty();
    const bool hasStaged = m_files && [this]() {
        for (int i = 0; i < m_files->topLevelItemCount(); ++i) {
            if (m_files->topLevelItem(i)->checkState(COL_PATH) == Qt::Checked) {
                return true;
            }
        }
        return false;
    }();

    m_commitButton->setEnabled(!m_repoPath.isEmpty() && hasMessage && hasStaged);
    m_commitButton->setToolTip(!hasStaged ? i18n("先勾选要提交的文件（勾选即暂存）")
                                          : (!hasMessage ? i18n("写一句提交信息") : QString()));
}

void LocalRepoWindow::commit()
{
    if (m_repoPath.isEmpty() || !m_commitMessage) {
        return;
    }
    const QString message = m_commitMessage->toPlainText().trimmed();
    if (message.isEmpty()) {
        return;
    }

    setBusy(true);
    statusBar()->showMessage(i18n("正在提交…"));

    // 用 -F - 从 stdin 读信息：避免长信息/特殊字符在命令行里被截断
    m_git->runWithInput({QStringLiteral("commit"), QStringLiteral("-F"), QStringLiteral("-")},
                        message.toUtf8(),
                        [this](const GitRunner::Result &result) {
                            setBusy(false);
                            if (!result.ok) {
                                reportError(i18n("提交失败"), result.message());
                                return;
                            }
                            m_commitMessage->clear();
                            statusBar()->showMessage(i18n("已提交"), 4000);
                            refresh();
                        });
}

void LocalRepoWindow::pull()
{
    if (m_repoPath.isEmpty()) {
        return;
    }
    setBusy(true);
    statusBar()->showMessage(i18n("正在拉取…"));
    // --ff-only：宁可失败也不给用户造一个意外的合并提交
    m_git->run({QStringLiteral("pull"), QStringLiteral("--ff-only")}, [this](const GitRunner::Result &result) {
        setBusy(false);
        if (!result.ok) {
            reportError(i18n("拉取失败"), result.message());
            return;
        }
        statusBar()->showMessage(i18n("已拉取"), 4000);
        refresh();
    });
}

void LocalRepoWindow::push()
{
    if (m_repoPath.isEmpty()) {
        return;
    }
    setBusy(true);
    statusBar()->showMessage(i18n("正在推送…"));
    m_git->run({QStringLiteral("push")}, [this](const GitRunner::Result &first) {
        if (first.ok) {
            setBusy(false);
            statusBar()->showMessage(i18n("已推送"), 4000);
            refresh();
            return;
        }
        // 没有上游分支时补一次 -u
        m_git->run({QStringLiteral("rev-parse"), QStringLiteral("--abbrev-ref"), QStringLiteral("--symbolic-full-name"),
                    QStringLiteral("@{upstream}")},
                   [this](const GitRunner::Result &upstream) {
                       if (upstream.ok) {
                           setBusy(false);
                           reportError(i18n("推送失败"), i18n("已有上游分支但推送仍失败，检查权限或先拉取。"));
                           return;
                       }
                       m_git->run({QStringLiteral("push"), QStringLiteral("-u"), QStringLiteral("origin"),
                                   QStringLiteral("HEAD")},
                                  [this](const GitRunner::Result &result) {
                                      setBusy(false);
                                      if (!result.ok) {
                                          reportError(i18n("推送失败"), result.message());
                                          return;
                                      }
                                      statusBar()->showMessage(i18n("已推送并建立上游"), 4000);
                                      refresh();
                                  });
                   });
    });
}

void LocalRepoWindow::switchBranch()
{
    auto *item = m_branches->currentItem();
    if (!item || m_repoPath.isEmpty()) {
        return;
    }

    const QString name = item->data(Qt::UserRole).toString();
    if (name.isEmpty()) {
        return;
    }

    QStringList args;
    if (m_localBranches.contains(name)) {
        args = {QStringLiteral("switch"), name};
    } else {
        // 远程分支：建一个同名本地分支并跟踪它
        QString local = name;
        const int slash = local.indexOf(QLatin1Char('/'));
        if (slash > 0) {
            local = local.mid(slash + 1);
        }
        args = {QStringLiteral("switch"), QStringLiteral("--track"), QStringLiteral("-c"), local, name};
    }

    m_git->run(args, [this, name](const GitRunner::Result &result) {
        if (!result.ok) {
            reportError(i18n("切换分支失败"), result.message());
            return;
        }
        statusBar()->showMessage(i18n("已切到 %1", name), 4000);
        refresh();
    });
}

void LocalRepoWindow::cloneRepository()
{
    QDialog dialog(this);
    dialog.setWindowTitle(i18n("克隆仓库"));

    auto *layout = new QVBoxLayout(&dialog);
    auto *urlEdit = new QLineEdit(&dialog);
    urlEdit->setPlaceholderText(QStringLiteral("https://github.com/owner/repo.git"));

    auto *dirEdit = new QLineEdit(&dialog);
    dirEdit->setPlaceholderText(i18n("本地目录（留空则用仓库名）"));

    layout->addWidget(new QLabel(i18n("仓库地址"), &dialog));
    layout->addWidget(urlEdit);
    layout->addWidget(new QLabel(i18n("克隆到"), &dialog));

    auto *dirRow = new QHBoxLayout;
    dirRow->addWidget(dirEdit, 1);
    auto *browse = new QPushButton(i18n("浏览…"), &dialog);
    connect(browse, &QPushButton::clicked, &dialog, [&]() {
        const QString dir = QFileDialog::getExistingDirectory(&dialog, i18n("选择克隆目标目录"), QDir::homePath());
        if (!dir.isEmpty()) {
            dirEdit->setText(dir);
        }
    });
    dirRow->addWidget(browse);
    layout->addLayout(dirRow);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);

    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    const QString url = urlEdit->text().trimmed();
    if (url.isEmpty()) {
        return;
    }

    QString target = dirEdit->text().trimmed();
    if (target.isEmpty()) {
        QString name = url;
        if (name.endsWith(QLatin1String(".git"))) {
            name.chop(4);
        }
        name = name.mid(name.lastIndexOf(QLatin1Char('/')) + 1);
        target = QDir(QDir::homePath() + QStringLiteral("/code")).filePath(name);
    }

    if (QFileInfo::exists(target) && !QDir(target).isEmpty()) {
        KMessageBox::error(this, i18n("目标目录已存在且非空：%1", target), i18n("不覆盖已有目录"));
        return;
    }

    m_git->setRepository(QString());  // 克隆没有工作目录
    setBusy(true);
    statusBar()->showMessage(i18n("正在克隆 %1 …", url));

    m_git->run({QStringLiteral("clone"), QStringLiteral("--progress"), url, target},
               [this, target](const GitRunner::Result &result) {
                   setBusy(false);
                   if (!result.ok) {
                       reportError(i18n("克隆失败"), result.message());
                       return;
                   }
                   statusBar()->showMessage(i18n("克隆完成"), 4000);
                   openRepository(target);
               });
}

void LocalRepoWindow::setBusy(bool busy)
{
    // 忙的时候只禁用提交按钮，别的按钮让用户继续点没意义（队列会串着跑），
    // 但不禁用它们会让人以为没反应——所以统一在状态栏给提示。
    if (busy) {
        m_commitButton->setEnabled(false);
    } else {
        updateCommitButton();
    }
}

void LocalRepoWindow::reportError(const QString &what, const QString &message)
{
    statusBar()->showMessage(what, 6000);
    KMessageBox::error(this, message.isEmpty() ? what : message, what);
}

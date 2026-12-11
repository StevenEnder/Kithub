/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "mainwindow.h"

#include "appconfig.h"
#include "codebrowserwindow.h"
#include "fileeditdialog.h"
#include "githubclient.h"
#include "githubcommitswindow.h"
#include "issuewindow.h"
#include "localrepowindow.h"
#include "notificationhelper.h"
#include "repoeditdialog.h"
#include "oauthflow.h"
#include "pullrequestwindow.h"
#include "releasewindow.h"
#include "repoworkspace.h"
#include "searchwindow.h"
#include "settingswindow.h"
#include "discussionwindow.h"
#include "tokenstore.h"
#include "welcomewindow.h"
#include "profilewindow.h"

#include <KActionCollection>
#include <KLocalizedString>
#include <KMessageBox>
#include <KStandardAction>
#include <KToolBar>
#include <KXMLGUIFactory>

#include <QAction>
#include <QDesktopServices>
#include <QIcon>
#include <QGuiApplication>
#include <QClipboard>
#include <QInputDialog>
#include <QLabel>
#include <QMenuBar>
#include <QStatusBar>
#include <QTabWidget>
#include <QTreeWidget>
#include <QToolBar>
#include <QUrl>

namespace
{
QString normalizeRepoName(QString input)
{
    const QString prefix = QStringLiteral("https://github.com/");
    if (input.startsWith(prefix)) input = input.mid(prefix.size());
    while (input.endsWith(QLatin1Char('/'))) input.chop(1);
    return input;
}
}

MainWindow::MainWindow(GitHubClient *client, QWidget *parent)
    : KXmlGuiWindow(parent)
    , m_client(client)
{
    buildUi();
    setupActions();

    setWindowTitle(i18nc("@title:window", "Kithub"));
    setWindowIcon(QIcon::fromTheme(QStringLiteral("io.github.kithub")));
    setupGUI(Default, QStringLiteral("kithubui.rc"));

    m_rateLabel = new QLabel(i18n("API 余量：未知"), this);
    statusBar()->addPermanentWidget(m_rateLabel);

    // 第一个空工作区；用户从欢迎页或「打开仓库」时会有更多
    addWorkspace(i18n("仓库"));
    resize(1180, 820);
}

void MainWindow::buildUi()
{
    m_workspaceTabs = new QTabWidget(this);
    m_workspaceTabs->setTabsClosable(false);   // 至少保留一个标签，关闭动作另行提供
    m_workspaceTabs->setMovable(true);
    setCentralWidget(m_workspaceTabs);
}

RepoWorkspace *MainWindow::currentWorkspace() const
{
    if (!m_workspaceTabs || m_workspaceTabs->currentIndex() < 0) {
        return nullptr;
    }
    return qobject_cast<RepoWorkspace *>(m_workspaceTabs->widget(m_workspaceTabs->currentIndex()));
}

RepoWorkspace *MainWindow::addWorkspace(const QString &title, const QString &initialRepo)
{
    auto *ws = new RepoWorkspace(m_client, statusBar(), m_workspaceTabs);
    const int index = m_workspaceTabs->addTab(ws, title);
    m_workspaceTabs->setCurrentIndex(index);

    connect(ws, &RepoWorkspace::repositoryChanged, this, [this](const QString &repo) {
        const int i = m_workspaceTabs->currentIndex();
        if (!repo.isEmpty() && i >= 0) {
            const QString name = repo.mid(repo.lastIndexOf(QLatin1Char('/')) + 1);
            m_workspaceTabs->setTabText(i, name);
        }
        const bool hasRepo = !repo.isEmpty();
        if (m_editRepoAction) m_editRepoAction->setEnabled(hasRepo);
        if (m_editFileAction) m_editFileAction->setEnabled(hasRepo);
        if (m_openInBrowserAction) m_openInBrowserAction->setEnabled(hasRepo);
        if (m_copyUrlAction) m_copyUrlAction->setEnabled(hasRepo);
        if (m_copyNameAction) m_copyNameAction->setEnabled(hasRepo);
        if (m_githubCommitsAction) m_githubCommitsAction->setEnabled(hasRepo);
        if (m_browseCodeAction) m_browseCodeAction->setEnabled(hasRepo);
        if (m_releasesAction) m_releasesAction->setEnabled(hasRepo);
        if (m_discussionsAction) m_discussionsAction->setEnabled(hasRepo);
        if (m_settingsWindowAction) m_settingsWindowAction->setEnabled(hasRepo);
        if (m_profileAction) m_profileAction->setEnabled(hasRepo);
        rememberRecentRepo(repo);
    });
    connect(ws, &RepoWorkspace::busyChanged, this, &MainWindow::setBusy);
    connect(ws, &RepoWorkspace::newNotifications, this,
            [](int count) { NotificationHelper::newNotifications(count); });
    connect(ws, &RepoWorkspace::openIssueRequested, this, [this](int number) {
        auto *w = currentWorkspace();
        if (w && !w->currentRepo().isEmpty()) {
            auto *win = new IssueWindow(m_client, w->currentRepo(), number, this);
            win->setAttribute(Qt::WA_DeleteOnClose);
            win->show();
        }
    });
    connect(ws, &RepoWorkspace::openPullRequestRequested, this, [this](int number) {
        auto *w = currentWorkspace();
        if (w && !w->currentRepo().isEmpty()) {
            auto *win = new PullRequestWindow(m_client, w->currentRepo(), number, this);
            win->setAttribute(Qt::WA_DeleteOnClose);
            win->show();
        }
    });
    connect(ws, &RepoWorkspace::openNotificationRequested, this, [this](QTreeWidgetItem *) {
        // 通知双击由 MainWindow::openNotification 处理，这里避免重复
    });

    // 有指定仓库时先锁定它，再拉列表——避免 loadRepositories 用全局 lastRepo
    // 自动加载一个错误的仓库（多标签下尤其明显）。
    if (!initialRepo.isEmpty()) {
        ws->setInitialRepo(initialRepo);
    }
    ws->loadRepositories();
    return ws;
}

void MainWindow::setupActions()
{
    m_refreshAction = actionCollection()->addAction(QStringLiteral("refresh"), this, &MainWindow::refresh);
    m_refreshAction->setText(i18n("刷新"));
    m_refreshAction->setIcon(QIcon::fromTheme(QStringLiteral("view-refresh")));
    actionCollection()->setDefaultShortcut(m_refreshAction, QKeySequence::Refresh);

    auto *openRepo = actionCollection()->addAction(QStringLiteral("open_repo"), this, &MainWindow::openRepositoryDialog);
    openRepo->setText(i18n("打开仓库…"));
    openRepo->setIcon(QIcon::fromTheme(QStringLiteral("folder-open")));
    actionCollection()->setDefaultShortcut(openRepo, QKeySequence(QStringLiteral("Ctrl+O")));

    auto *localRepo = actionCollection()->addAction(QStringLiteral("local_repo"), this, &MainWindow::openLocalRepository);
    localRepo->setText(i18n("本地仓库…"));
    localRepo->setIcon(QIcon::fromTheme(QStringLiteral("folder-sync")));
    actionCollection()->setDefaultShortcut(localRepo, QKeySequence(QStringLiteral("Ctrl+Shift+G")));

    auto *editRepo = actionCollection()->addAction(QStringLiteral("edit_repo"), this, &MainWindow::editCurrentRepository);
    editRepo->setText(i18n("编辑仓库设置…"));
    editRepo->setIcon(QIcon::fromTheme(QStringLiteral("document-edit")));
    actionCollection()->setDefaultShortcut(editRepo, QKeySequence(QStringLiteral("Ctrl+E")));
    m_editRepoAction = editRepo;

    auto *editFile = actionCollection()->addAction(QStringLiteral("edit_file"), this, &MainWindow::editFile);
    editFile->setText(i18n("编辑/新建文件…"));
    editFile->setIcon(QIcon::fromTheme(QStringLiteral("text-x-generic")));
    actionCollection()->setDefaultShortcut(editFile, QKeySequence(QStringLiteral("Ctrl+Shift+E")));
    m_editFileAction = editFile;

    auto *searchAction = actionCollection()->addAction(QStringLiteral("search_repos"), this, &MainWindow::openSearch);
    searchAction->setText(i18n("搜索仓库…"));
    searchAction->setIcon(QIcon::fromTheme(QStringLiteral("edit-find")));
    actionCollection()->setDefaultShortcut(searchAction, QKeySequence(QStringLiteral("Ctrl+Shift+F")));
    m_searchAction = searchAction;

    auto *newTabAction = actionCollection()->addAction(QStringLiteral("new_workspace_tab"), this, &MainWindow::newWorkspaceTab);
    newTabAction->setText(i18n("新建仓库标签页"));
    newTabAction->setIcon(QIcon::fromTheme(QStringLiteral("tab-new")));
    actionCollection()->setDefaultShortcut(newTabAction, QKeySequence(QStringLiteral("Ctrl+T")));

    auto *closeTabAction = actionCollection()->addAction(QStringLiteral("close_workspace_tab"), this, &MainWindow::closeWorkspaceTab);
    closeTabAction->setText(i18n("关闭当前标签页"));
    closeTabAction->setIcon(QIcon::fromTheme(QStringLiteral("tab-close")));
    // 不设 Ctrl+W：与 KStandardAction::close 冲突会让 setupGUI 卡死

    auto *welcomeAction = actionCollection()->addAction(QStringLiteral("welcome"), this, &MainWindow::openWelcome);
    welcomeAction->setText(i18n("欢迎页"));
    welcomeAction->setIcon(QIcon::fromTheme(QStringLiteral("user-home")));
    m_welcomeAction = welcomeAction;

    auto *profileAction = actionCollection()->addAction(QStringLiteral("profile"), this, &MainWindow::openProfile);
    profileAction->setText(i18n("我的主页"));
    profileAction->setIcon(QIcon::fromTheme(QStringLiteral("user-home")));
    m_profileAction = profileAction;

    auto *discussionsAction = actionCollection()->addAction(QStringLiteral("discussions"), this, &MainWindow::openDiscussions);
    discussionsAction->setText(i18n("讨论…"));
    discussionsAction->setIcon(QIcon::fromTheme(QStringLiteral("internet-services")));
    m_discussionsAction = discussionsAction;

    auto *settingsWindowAction = actionCollection()->addAction(QStringLiteral("settings_window"), this, &MainWindow::openSettings);
    settingsWindowAction->setText(i18n("仓库设置…"));
    settingsWindowAction->setIcon(QIcon::fromTheme(QStringLiteral("configure")));
    m_settingsWindowAction = settingsWindowAction;

    auto *releasesAction = actionCollection()->addAction(QStringLiteral("releases"), this, &MainWindow::openReleases);
    releasesAction->setText(i18n("Release 与下载…"));
    releasesAction->setIcon(QIcon::fromTheme(QStringLiteral("download")));
    actionCollection()->setDefaultShortcut(releasesAction, QKeySequence(QStringLiteral("Ctrl+Shift+R")));
    m_releasesAction = releasesAction;

    auto *browseAction = actionCollection()->addAction(QStringLiteral("browse_code"), this, &MainWindow::browseCode);
    browseAction->setText(i18n("浏览代码…"));
    browseAction->setIcon(QIcon::fromTheme(QStringLiteral("folder-open")));
    actionCollection()->setDefaultShortcut(browseAction, QKeySequence(QStringLiteral("Ctrl+B")));
    m_browseCodeAction = browseAction;

    auto *commitsAction = actionCollection()->addAction(QStringLiteral("github_commits"), this, &MainWindow::openCommits);
    commitsAction->setText(i18n("查看提交历史…"));
    commitsAction->setIcon(QIcon::fromTheme(QStringLiteral("view-history")));
    actionCollection()->setDefaultShortcut(commitsAction, QKeySequence(QStringLiteral("Ctrl+Shift+H")));
    m_githubCommitsAction = commitsAction;

    auto *openLast = actionCollection()->addAction(QStringLiteral("open_last"), this, &MainWindow::openLastRepository);
    openLast->setText(i18n("打开上次的仓库"));
    openLast->setIcon(QIcon::fromTheme(QStringLiteral("chronometer")));
    actionCollection()->setDefaultShortcut(openLast, QKeySequence(QStringLiteral("Ctrl+Shift+O")));

    auto *setToken = actionCollection()->addAction(QStringLiteral("set_token"), this, &MainWindow::configureToken);
    setToken->setText(i18n("设置访问令牌…"));
    setToken->setIcon(QIcon::fromTheme(QStringLiteral("configure")));

    // 依赖「当前仓库」的动作：初始禁用，选中仓库后启用
    m_openInBrowserAction = actionCollection()->addAction(QStringLiteral("open_in_browser"), this, &MainWindow::openCurrentInBrowser);
    m_openInBrowserAction->setText(i18n("在浏览器打开当前仓库"));
    m_openInBrowserAction->setIcon(QIcon::fromTheme(QStringLiteral("applications-internet")));
    m_openInBrowserAction->setEnabled(false);

    m_copyUrlAction = actionCollection()->addAction(QStringLiteral("copy_repo_url"), this, &MainWindow::copyRepoUrl);
    m_copyUrlAction->setText(i18n("复制仓库网址"));
    m_copyUrlAction->setIcon(QIcon::fromTheme(QStringLiteral("edit-copy")));
    m_copyUrlAction->setEnabled(false);

    m_copyNameAction = actionCollection()->addAction(QStringLiteral("copy_repo_name"), this, &MainWindow::copyRepoName);
    m_copyNameAction->setText(i18n("复制仓库名"));
    m_copyNameAction->setIcon(QIcon::fromTheme(QStringLiteral("edit-copy")));
    m_copyNameAction->setEnabled(false);

    // 视图菜单：跳到各标签页
    const auto addTabAction = [this](const char *name, const QString &text, const char *icon,
                                     void (MainWindow::*slot)(), const QString &shortcut) {
        auto *action = actionCollection()->addAction(QLatin1String(name), this, slot);
        action->setText(text);
        action->setIcon(QIcon::fromTheme(QLatin1String(icon)));
        actionCollection()->setDefaultShortcut(action, QKeySequence(shortcut));
    };
    addTabAction("goto_overview", i18n("概览"), "document-open", &MainWindow::showOverviewTab, "Ctrl+1");
    addTabAction("goto_issues", i18n("Issues"), "view-list-details", &MainWindow::showIssuesTab, "Ctrl+2");
    addTabAction("goto_pulls", i18n("拉取请求"), "view-list-tree", &MainWindow::showPullsTab, "Ctrl+3");
    addTabAction("goto_notifications", i18n("通知"), "notifications", &MainWindow::showNotificationsTab, "Ctrl+4");

    // 标准显示开关：工具栏/状态栏。KF6 里 showToolbar() 的旧签名已移除，
    // 用 create(ShowToolbar/ShowStatusbar) + 显式连接，行为等价于旧 API。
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

    auto *oauthAction = actionCollection()->addAction(QStringLiteral("oauth_login"), this,
                                                       &MainWindow::startOAuthDeviceFlow);
    oauthAction->setText(i18n("使用 GitHub 登录（设备码）…"));

    m_notifyAction = actionCollection()->addAction(QStringLiteral("system_notifications"), this,
                                                    &MainWindow::toggleSystemNotifications);
    m_notifyAction->setText(i18n("系统通知"));
    m_notifyAction->setCheckable(true);
    m_notifyAction->setChecked(NotificationHelper::enabled());

    KStandardAction::keyBindings(guiFactory(), &KXMLGUIFactory::showConfigureShortcutsDialog, actionCollection());
    KStandardAction::quit(qApp, &QCoreApplication::quit, actionCollection());
    setHelpMenuEnabled(true);
}
void MainWindow::openRepositoryDialog()
{
    bool ok = false;
    const QString input = QInputDialog::getText(this,
                                                i18n("打开仓库"),
                                                i18n("输入 owner/repo 或完整 URL："),
                                                QLineEdit::Normal,
                                                (currentWorkspace() && !currentWorkspace()->currentRepo().isEmpty() ? currentWorkspace()->currentRepo() : QStringLiteral("octocat/Hello-World")),
                                                &ok);
    if (!ok) {
        return;
    }

    const QString name = normalizeRepoName(input);
    if (name.count(QLatin1Char('/')) != 1 || name.startsWith(QLatin1Char('/'))) {
        KMessageBox::error(this, i18n("格式应为 owner/repo，例如 octocat/Hello-World"), i18n("看不懂这个仓库名"));
        return;
    }
    loadRepository(name);
}
void MainWindow::configureToken()
{
    bool ok = false;
    const QString token = QInputDialog::getText(this,
                                                i18n("设置访问令牌"),
                                                i18n("粘贴 GitHub Personal Access Token（只需 repo 与 notifications 读权限）："),
                                                QLineEdit::Password,
                                                QString(),
                                                &ok);
    if (!ok || token.trimmed().isEmpty()) {
        return;
    }

    if (!TokenStore::save(token.trimmed())) {
        KMessageBox::error(this,
                           i18n("无法写入 %1\n请检查目录权限。", TokenStore::filePath()),
                           i18n("保存失败"));
        return;
    }

    m_client->setToken(token.trimmed());
    statusBar()->showMessage(i18n("令牌已保存（0600 权限）"), 5000);
    refresh();
}
void MainWindow::handleTokenRejected()
{
    TokenStore::clear();
    m_client->setToken(QString());
    KMessageBox::error(this,
                       i18n("GitHub 拒绝了当前令牌（401）。\n"
                            "令牌可能已过期或被撤销，请重新生成后填写。"),
                       i18n("认证失败"));
}
void MainWindow::updateRateLimit(int remaining, int limit)
{
    m_rateLabel->setText(i18n("API 余量 %1/%2", remaining, limit));
}
void MainWindow::openUrl(const QString &url)
{
    if (!url.isEmpty()) {
        QDesktopServices::openUrl(QUrl(url));
    }
}
void MainWindow::setBusy(bool busy)
{
    m_refreshAction->setEnabled(!busy);
}
void MainWindow::startOAuthDeviceFlow()
{
    auto *flow = new OAuthFlow(m_client, this);
    connect(flow, &OAuthFlow::authorizationRequired, this,
            [this, flow](const QString &userCode, const QString &uri) {
                const int choice = KMessageBox::questionTwoActions(this,
                    i18n("请在浏览器打开 <b>%1</b>，并输入设备码 <b>%2</b>。<br><br>"
                         "授权完成后回到这里，程序会自动获取令牌。",
                         uri.toHtmlEscaped(), userCode.toHtmlEscaped()),
                    i18n("GitHub 设备授权"), KGuiItem(i18n("已授权，继续")), KGuiItem(i18n("取消")));
                if (choice != KMessageBox::PrimaryAction) {
                    flow->deleteLater();
                }
            });
    connect(flow, &OAuthFlow::succeeded, this, [this, flow](const QString &token) {
        TokenStore::save(token);
        m_client->setToken(token);
        KMessageBox::information(this, i18n("登录成功，令牌已保存。"));
        loadRepositories();
        flow->deleteLater();
    });
    connect(flow, &OAuthFlow::failed, this, [this, flow](const QString &error) {
        KMessageBox::error(this, error, i18n("设备授权失败"));
        flow->deleteLater();
    });
    flow->start();
}
void MainWindow::toggleSystemNotifications()
{
    const bool enabled = m_notifyAction && m_notifyAction->isChecked();
    NotificationHelper::setEnabled(enabled);
    statusBar()->showMessage(enabled ? i18n("系统通知已开启") : i18n("系统通知已关闭"), 3000);
}
void MainWindow::rememberRecentRepo(const QString &fullName)
{
    if (fullName.isEmpty()) return;
    QStringList recents = AppConfig::self()->recentRepos();
    recents.removeAll(fullName);
    recents.prepend(fullName);
    while (recents.size() > 8) recents.removeLast();
    AppConfig::self()->setRecentRepos(recents);
    AppConfig::self()->save();
}
void MainWindow::openWelcome()
{
    auto *window = new WelcomeWindow(m_client, this);
    window->setAttribute(Qt::WA_DeleteOnClose);
    connect(window, &WelcomeWindow::requestOpenRepository, this,
            [this](const QString &repo) {
                if (!repo.isEmpty()) showRepository(repo);
            });
    connect(window, &WelcomeWindow::requestSearch, this, &MainWindow::openSearch);
    connect(window, &WelcomeWindow::requestProfile, this, &MainWindow::openProfile);
    window->show();
}
void MainWindow::openProfile()
{
    auto *window = new ProfileWindow(m_client, this);
    window->setAttribute(Qt::WA_DeleteOnClose);
    window->show();
}
void MainWindow::openDiscussions()
{
    if (currentWorkspace() && !currentWorkspace()->currentRepo().isEmpty()) {
        auto *window = new DiscussionWindow(m_client, currentWorkspace()->currentRepo(), this);
        window->setAttribute(Qt::WA_DeleteOnClose);
        window->show();
    }
}
void MainWindow::openSettings()
{
    if (currentWorkspace() && !currentWorkspace()->currentRepo().isEmpty()) {
        auto *window = new SettingsWindow(m_client, currentWorkspace()->currentRepo(), this);
        window->setAttribute(Qt::WA_DeleteOnClose);
        window->show();
    }
}
void MainWindow::openSearch()
{
    auto *window = new SearchWindow(m_client, this);
    window->setAttribute(Qt::WA_DeleteOnClose);
    window->show();
}
void MainWindow::openReleases()
{
    if (currentWorkspace() && !currentWorkspace()->currentRepo().isEmpty()) {
        auto *window = new ReleaseWindow(m_client, currentWorkspace()->currentRepo(), this);
        window->setAttribute(Qt::WA_DeleteOnClose);
        window->show();
    }
}
void MainWindow::browseCode()
{
    if (currentWorkspace() && !currentWorkspace()->currentRepo().isEmpty()) {
        auto *window = new CodeBrowserWindow(m_client, currentWorkspace()->currentRepo(), this);
        window->setAttribute(Qt::WA_DeleteOnClose);
        window->show();
    }
}
void MainWindow::openCommits()
{
    if (currentWorkspace() && !currentWorkspace()->currentRepo().isEmpty()) {
        auto *window = new GitHubCommitsWindow(m_client, currentWorkspace()->currentRepo(), this);
        window->setAttribute(Qt::WA_DeleteOnClose);
        window->show();
    }
}
void MainWindow::openLastRepository()
{
    const QString last = AppConfig::self()->lastRepo();
    if (last.isEmpty()) {
        KMessageBox::information(this, i18n("还没有打开过 GitHub 仓库。"));
        return;
    }
    showRepository(last);
}







void MainWindow::selectTab(int index)
{
    if (auto *ws = currentWorkspace()) {
        ws->selectTab(index);
    }
}

// ---- 委托到当前标签的 RepoWorkspace ----
void MainWindow::openIssue()
{
    auto *ws = currentWorkspace();
    if (!ws || ws->currentRepo().isEmpty()) return;
    auto *item = ws->currentIssuesItem();
    if (!item) return;
    const int number = item->data(0, Qt::UserRole + 1).toInt();
    if (number <= 0) return;
    auto *window = new IssueWindow(m_client, ws->currentRepo(), number, this);
    window->setAttribute(Qt::WA_DeleteOnClose);
    window->show();
}

void MainWindow::openPullRequest()
{
    auto *ws = currentWorkspace();
    if (!ws || ws->currentRepo().isEmpty()) return;
    auto *item = ws->currentPullsItem();
    if (!item) return;
    const int number = item->data(0, Qt::UserRole + 1).toInt();
    if (number <= 0) return;
    auto *window = new PullRequestWindow(m_client, ws->currentRepo(), number, this);
    window->setAttribute(Qt::WA_DeleteOnClose);
    window->show();
}

void MainWindow::openNotification()
{
    auto *ws = currentWorkspace();
    if (!ws) return;
    auto *item = ws->currentNotificationsItem();
    if (!item) return;
    const QString repo = item->data(0, Qt::UserRole + 2).toString();
    const int number = item->data(0, Qt::UserRole + 1).toInt();
    const bool isPullRequest = item->data(0, Qt::UserRole + 3).toBool();
    if (repo.isEmpty() || number <= 0) {
        openUrl(item->data(0, Qt::UserRole).toString());
        return;
    }
    if (isPullRequest) {
        auto *window = new PullRequestWindow(m_client, repo, number, this);
        window->setAttribute(Qt::WA_DeleteOnClose);
        window->show();
    } else {
        auto *window = new IssueWindow(m_client, repo, number, this);
        window->setAttribute(Qt::WA_DeleteOnClose);
        window->show();
    }
}

void MainWindow::editCurrentRepository()
{
    auto *ws = currentWorkspace();
    if (!ws || ws->currentRepo().isEmpty()) return;
    RepoEditDialog dialog(m_client, ws->currentRepo(), this);
    if (dialog.exec() == QDialog::Accepted) {
        statusBar()->showMessage(i18n("仓库设置已提交"), 5000);
        ws->refresh();
    }
}

void MainWindow::editFile()
{
    auto *ws = currentWorkspace();
    if (!ws || ws->currentRepo().isEmpty()) return;
    auto *window = new FileEditWindow(m_client, ws->currentRepo(), QString(), this);
    window->setAttribute(Qt::WA_DeleteOnClose);
    window->show();
}

void MainWindow::openCurrentInBrowser()
{
    auto *ws = currentWorkspace();
    if (ws && !ws->currentRepo().isEmpty()) {
        openUrl(QStringLiteral("https://github.com/") + ws->currentRepo());
    }
}

void MainWindow::copyRepoUrl()
{
    auto *ws = currentWorkspace();
    if (!ws || ws->currentRepo().isEmpty()) return;
    QGuiApplication::clipboard()->setText(QStringLiteral("https://github.com/") + ws->currentRepo());
    statusBar()->showMessage(i18n("仓库网址已复制"), 3000);
}

void MainWindow::copyRepoName()
{
    auto *ws = currentWorkspace();
    if (!ws || ws->currentRepo().isEmpty()) return;
    QGuiApplication::clipboard()->setText(ws->currentRepo());
    statusBar()->showMessage(i18n("仓库名已复制"), 3000);
}

void MainWindow::onRepositoryActivated()
{
    // 仓库列表的激活由 RepoWorkspace 自己处理
}

void MainWindow::refresh()
{
    if (auto *ws = currentWorkspace()) ws->refresh();
}

void MainWindow::showRepository(const QString &fullName)
{
    if (fullName.isEmpty()) return;

    // 若当前标签已经是这个仓库，直接刷新；否则新开标签（支持同时看多个仓库）
    auto *current = currentWorkspace();
    if (current && current->currentRepo() == fullName) {
        current->refresh();
        return;
    }

    auto *ws = addWorkspace(fullName.mid(fullName.lastIndexOf(QLatin1Char('/')) + 1), fullName);
    // addWorkspace 里的 loadRepositories 会自动加载预设的仓库；
    // 无 token 时列表接口不请求，这里手动兜底。
    if (!m_client->hasToken()) {
        ws->loadRepository(fullName);
    }
}

void MainWindow::showIssuesTab()    { if (auto *ws = currentWorkspace()) ws->selectTab(1); }
void MainWindow::showPullsTab()     { if (auto *ws = currentWorkspace()) ws->selectTab(2); }
void MainWindow::showNotificationsTab() { if (auto *ws = currentWorkspace()) ws->selectTab(3); }
void MainWindow::showOverviewTab()  { if (auto *ws = currentWorkspace()) ws->selectTab(0); }

void MainWindow::newWorkspaceTab()
{
    addWorkspace(i18n("仓库"));
}

void MainWindow::closeWorkspaceTab()
{
    if (!m_workspaceTabs || m_workspaceTabs->count() <= 1) {
        // 最后一个标签只清空，不销毁，保证总有工作区
        if (auto *ws = currentWorkspace()) {
            ws->clearWorkspace();
            m_workspaceTabs->setTabText(m_workspaceTabs->currentIndex(), i18n("仓库"));
        }
        return;
    }
    const int index = m_workspaceTabs->currentIndex();
    if (QWidget *w = m_workspaceTabs->widget(index)) {
        m_workspaceTabs->removeTab(index);
        w->deleteLater();
    }
}

void MainWindow::openLocalRepository()
{
    auto *window = new LocalRepoWindow(m_client, this);
    window->setAttribute(Qt::WA_DeleteOnClose);
    window->show();
}

void MainWindow::loadRepositories()
{
    if (auto *ws = currentWorkspace()) ws->loadRepositories();
}

void MainWindow::loadRepository(const QString &fullName)
{
    showRepository(fullName);
}

void MainWindow::openRepoForSelfTest(const QString &fullName)
{
    showRepository(fullName);
}

void MainWindow::selectWorkspaceForSelfTest(int index)
{
    if (m_workspaceTabs && index >= 0 && index < m_workspaceTabs->count()) {
        m_workspaceTabs->setCurrentIndex(index);
    }
}

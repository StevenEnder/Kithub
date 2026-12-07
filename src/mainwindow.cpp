/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "mainwindow.h"

#include "appconfig.h"
#include "fileeditdialog.h"
#include "codebrowserwindow.h"
#include "githubclient.h"
#include "githubcommitswindow.h"
#include "issuewindow.h"
#include "languagebar.h"
#include "localrepowindow.h"
#include "notificationhelper.h"
#include "oauthflow.h"
#include "pullrequestwindow.h"
#include "releasewindow.h"
#include "repoeditdialog.h"
#include "tokenstore.h"

#include <KActionCollection>
#include <KLocalizedString>
#include <KMessageBox>
#include <KToolBar>
#include <KXMLGUIFactory>
#include <KStandardAction>

#include <QAction>
#include <QClipboard>
#include <QDateTime>
#include <QGuiApplication>
#include <QDesktopServices>
#include <QHeaderView>
#include <QInputDialog>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QSplitter>
#include <QStatusBar>
#include <QTabWidget>
#include <QTextBrowser>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>

namespace
{
QString humanDate(const QString &iso)
{
    const QDateTime dt = QDateTime::fromString(iso, Qt::ISODate);
    if (!dt.isValid()) {
        return QStringLiteral("—");
    }
    return dt.toLocalTime().toString(QStringLiteral("yyyy-MM-dd HH:mm"));
}

/** 把用户输入的 "owner/repo"、URL、带 .git 后缀 统一成 owner/repo */
QString normalizeRepoName(QString input)
{
    input = input.trimmed();
    if (input.startsWith(QLatin1String("http"))) {
        input = QUrl(input).path();
    }
    if (input.startsWith(QLatin1Char('/'))) {
        input.remove(0, 1);
    }
    if (input.endsWith(QLatin1String(".git"))) {
        input.chop(4);
    }
    while (input.endsWith(QLatin1Char('/'))) {
        input.chop(1);
    }
    return input;
}
}

MainWindow::MainWindow(GitHubClient *client, QWidget *parent)
    : KXmlGuiWindow(parent)
    , m_client(client)
{
    buildUi();
    setupActions();

    connect(m_client, &GitHubClient::rateLimitChanged, this, &MainWindow::updateRateLimit);
    connect(m_client, &GitHubClient::tokenRejected, this, &MainWindow::handleTokenRejected);

    setupGUI(Default, QStringLiteral("kithubui.rc"));
    resize(1100, 720);

    refresh();
}

void MainWindow::buildUi()
{
    auto *splitter = new QSplitter(Qt::Horizontal, this);

    // ---- 左侧：过滤框 + 仓库列表 ----
    auto *leftPanel = new QWidget(splitter);
    auto *leftLayout = new QVBoxLayout(leftPanel);
    leftLayout->setContentsMargins(0, 0, 0, 0);

    m_filter = new QLineEdit(leftPanel);
    m_filter->setPlaceholderText(i18n("过滤仓库…"));
    m_filter->setClearButtonEnabled(true);
    leftLayout->addWidget(m_filter);

    m_repos = new QListWidget(leftPanel);
    m_repos->setAlternatingRowColors(true);
    m_repos->setUniformItemSizes(true);
    leftLayout->addWidget(m_repos, 1);

    connect(m_filter, &QLineEdit::textChanged, this, [this](const QString &needle) {
        for (int i = 0; i < m_repos->count(); ++i) {
            auto *item = m_repos->item(i);
            item->setHidden(!needle.isEmpty() && !item->text().contains(needle, Qt::CaseInsensitive));
        }
    });
    connect(m_repos, &QListWidget::itemActivated, this, &MainWindow::onRepositoryActivated);
    connect(m_repos, &QListWidget::itemClicked, this, &MainWindow::onRepositoryActivated);

    // ---- 右侧：四页标签 ----
    m_tabs = new QTabWidget(splitter);

    auto *overviewPane = new QWidget(m_tabs);
    auto *overviewLayout = new QVBoxLayout(overviewPane);
    overviewLayout->setContentsMargins(0, 0, 0, 0);
    overviewLayout->setSpacing(6);

    m_languageBar = new LanguageBar(overviewPane);
    overviewLayout->addWidget(m_languageBar);

    m_overview = new QTextBrowser(overviewPane);
    m_overview->setOpenExternalLinks(true);
    overviewLayout->addWidget(m_overview, 1);
    m_tabs->addTab(overviewPane, i18n("概览"));

    const auto makeTree = [this](const QString &title, int tabIndex, bool browserOnActivate) {
        auto *tree = new QTreeWidget(m_tabs);
        tree->setRootIsDecorated(false);
        tree->setAlternatingRowColors(true);
        tree->setUniformRowHeights(true);
        tree->setColumnCount(4);
        tree->setHeaderLabels({i18n("编号"), i18n("标题"), i18n("作者"), i18n("更新")});
        tree->header()->setSectionResizeMode(1, QHeaderView::Stretch);
        tree->setSelectionMode(QAbstractItemView::SingleSelection);
        m_tabs->insertTab(tabIndex, tree, title);
        if (browserOnActivate) {
            connect(tree, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *item, int) {
                const QString url = item->data(0, Qt::UserRole).toString();
                if (!url.isEmpty()) {
                    openUrl(url);
                }
            });
        }
        return tree;
    };

    // 三个列表双击都开详情窗口；浏览器留给窗口里的「在浏览器里打开」
    m_issues = makeTree(i18n("Issues"), 1, false);
    connect(m_issues, &QTreeWidget::itemActivated, this, &MainWindow::openIssue);

    m_pulls = makeTree(i18n("拉取请求"), 2, false);
    connect(m_pulls, &QTreeWidget::itemActivated, this, &MainWindow::openPullRequest);

    m_notifications = makeTree(i18n("通知"), 3, false);
    connect(m_notifications, &QTreeWidget::itemActivated, this, &MainWindow::openNotification);

    splitter->addWidget(leftPanel);
    splitter->addWidget(m_tabs);
    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes({300, 800});

    setCentralWidget(splitter);

    m_rateLabel = new QLabel(i18n("API 余量：未知"), this);
    statusBar()->addPermanentWidget(m_rateLabel);

    showOverviewMarkdown(i18n("## 还没有选中仓库\n\n"
                              "左侧列表来自 `/user/repos`。没有登录的话，可以用 **打开仓库…** "
                              "直接看任意公开仓库，例如 `octocat/Hello-World`。"));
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

void MainWindow::refresh()
{
    loadRepositories();
    loadNotifications();
    if (!m_currentRepo.isEmpty()) {
        loadRepository(m_currentRepo);
    }
}

void MainWindow::loadRepositories()
{
    if (!m_client->hasToken()) {
        m_repos->clear();
        return;
    }

    statusBar()->showMessage(i18n("正在获取仓库列表…"));
    m_client->getAll(QStringLiteral("/user/repos?sort=pushed&affiliation=owner,collaborator,organization_member"),
                     3,
                     [this](const QJsonArray &items, const QString &error) {
                         if (!error.isEmpty()) {
                             statusBar()->showMessage(error, 8000);
                             return;
                         }

                         m_repos->clear();
                         const QString previous = m_currentRepo.isEmpty() ? AppConfig::self()->lastRepo() : m_currentRepo;
                         QListWidgetItem *toSelect = nullptr;

                         for (const auto &value : items) {
                             const QJsonObject repo = value.toObject();
                             const QString fullName = repo.value(QStringLiteral("full_name")).toString();
                             if (fullName.isEmpty()) {
                                 continue;
                             }

                             auto *item = new QListWidgetItem(m_repos);
                             item->setText(fullName);
                             item->setData(Qt::UserRole, fullName);

                             QString tip = repo.value(QStringLiteral("description")).toString();
                             if (tip.isEmpty()) {
                                 tip = i18n("（无描述）");
                             }
                             const int stars = repo.value(QStringLiteral("stargazers_count")).toInt();
                             tip += QStringLiteral("\n★ %1").arg(stars);
                             if (repo.value(QStringLiteral("private")).toBool()) {
                                 tip += QStringLiteral("  ·  ") + i18n("私有");
                             }
                             item->setToolTip(tip);

                             if (repo.value(QStringLiteral("private")).toBool()) {
                                 item->setIcon(QIcon::fromTheme(QStringLiteral("security-high")));
                             }

                             if (fullName == previous) {
                                 toSelect = item;
                             }
                         }

                         statusBar()->showMessage(i18n("共 %1 个仓库", m_repos->count()), 4000);
                         if (toSelect) {
                             m_repos->setCurrentItem(toSelect);
                             loadRepository(toSelect->data(Qt::UserRole).toString());
                         }
                     });
}

void MainWindow::showRepository(const QString &fullName)
{
    loadRepository(fullName);
}

void MainWindow::openIssue()
{
    auto *item = m_issues->currentItem();
    if (!item || m_currentRepo.isEmpty()) {
        return;
    }
    const int number = item->data(0, Qt::UserRole + 1).toInt();
    if (number <= 0) {
        return;
    }
    auto *window = new IssueWindow(m_client, m_currentRepo, number, this);
    window->setAttribute(Qt::WA_DeleteOnClose);
    window->show();
}

void MainWindow::openNotification()
{
    auto *item = m_notifications->currentItem();
    if (!item) {
        return;
    }
    const QString repo = item->data(0, Qt::UserRole + 2).toString();
    const int number = item->data(0, Qt::UserRole + 1).toInt();
    const bool isPullRequest = item->data(0, Qt::UserRole + 3).toBool();

    // Release / Discussion / Commit 之类的通知没有对应的详情窗口，退回浏览器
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
    if (m_currentRepo.isEmpty()) {
        return;
    }
    if (!m_client->hasToken()) {
        KMessageBox::information(this, i18n("修改仓库需要访问令牌，请先在「设置 → 设置访问令牌…」里填入。"),
                                 i18n("需要令牌"));
        return;
    }
    RepoEditDialog dialog(m_client, m_currentRepo, this);
    dialog.exec();
}

void MainWindow::editFile()
{
    if (m_currentRepo.isEmpty()) {
        return;
    }
    if (!m_client->hasToken()) {
        KMessageBox::information(this, i18n("编辑文件需要访问令牌，请先在「设置 → 设置访问令牌…」里填入。"),
                                 i18n("需要令牌"));
        return;
    }
    auto *window = new FileEditWindow(m_client, m_currentRepo, QString(), this);
    window->setAttribute(Qt::WA_DeleteOnClose);
    window->show();
}

void MainWindow::openLocalRepository()
{
    if (m_localRepoWindow) {
        m_localRepoWindow->show();
        m_localRepoWindow->raise();
        m_localRepoWindow->activateWindow();
        return;
    }
    m_localRepoWindow = new LocalRepoWindow(m_client, this);
    m_localRepoWindow->show();
}

void MainWindow::openPullRequest()
{
    auto *item = m_pulls->currentItem();
    if (!item || m_currentRepo.isEmpty()) {
        return;
    }
    const int number = item->data(0, Qt::UserRole + 1).toInt();
    if (number <= 0) {
        return;
    }
    auto *window = new PullRequestWindow(m_client, m_currentRepo, number, this);
    window->setAttribute(Qt::WA_DeleteOnClose);
    window->show();
}

void MainWindow::onRepositoryActivated()
{
    auto *item = m_repos->currentItem();
    if (!item) {
        return;
    }
    loadRepository(item->data(Qt::UserRole).toString());
}

void MainWindow::loadRepository(const QString &fullName)
{
    if (fullName.isEmpty()) {
        return;
    }
    m_currentRepo = fullName;
    if (m_editRepoAction) {
        m_editRepoAction->setEnabled(true);
    }
    if (m_editFileAction) {
        m_editFileAction->setEnabled(true);
    }
    if (m_openInBrowserAction) {
        m_openInBrowserAction->setEnabled(true);
    }
    if (m_copyUrlAction) {
        m_copyUrlAction->setEnabled(true);
    }
    if (m_copyNameAction) {
        m_copyNameAction->setEnabled(true);
    }
    if (m_githubCommitsAction) {
        m_githubCommitsAction->setEnabled(true);
    }
    if (m_browseCodeAction) {
        m_browseCodeAction->setEnabled(true);
    }
    if (m_releasesAction) {
        m_releasesAction->setEnabled(true);
    }
    AppConfig::self()->setLastRepo(fullName);
    AppConfig::self()->save();

    m_issues->clear();
    m_pulls->clear();
    m_languageBar->setLanguages({});
    statusBar()->showMessage(i18n("正在加载 %1 …", fullName));
    beginTask();
    beginTask();
    beginTask();
    beginTask();

    loadReadme(fullName);
    loadIssues(fullName);
    loadPullRequests(fullName);
    loadLanguages(fullName);
}

void MainWindow::loadLanguages(const QString &fullName)
{
    m_client->get(QStringLiteral("/repos/%1/languages").arg(fullName),
                  [this](const QJsonDocument &doc, const QString &error) {
                      if (error.isEmpty() && doc.isObject()) {
                          m_languageBar->setLanguages(doc.object());
                      }
                      endTask();
                  });
}

void MainWindow::loadReadme(const QString &fullName)
{
    QString header = QStringLiteral("# %1\n\n").arg(fullName);

    m_client->get(QStringLiteral("/repos/%1").arg(fullName), [this, header, fullName](const QJsonDocument &doc, const QString &error) {
        if (!error.isEmpty() || !doc.isObject()) {
            showOverviewMarkdown(header + i18n("*仓库信息加载失败：%1*", error));
            endTask();
            return;
        }
        const QJsonObject repo = doc.object();
        const QString desc = repo.value(QStringLiteral("description")).toString();
        const QString lang = repo.value(QStringLiteral("language")).toString();
        const QString branch = repo.value(QStringLiteral("default_branch")).toString();
        const int stars = repo.value(QStringLiteral("stargazers_count")).toInt();
        const int forks = repo.value(QStringLiteral("forks_count")).toInt();
        const int openIssues = repo.value(QStringLiteral("open_issues_count")).toInt();
        const QString htmlUrl = repo.value(QStringLiteral("html_url")).toString();

        QString md = header;
        if (!desc.isEmpty()) {
            md += QStringLiteral("*%1*\n\n").arg(desc);
        }
        md += i18n("★ %1 · Fork %2 · 未关闭 %3 · `%4` · 默认分支 `%5`\n\n",
                   stars, forks, openIssues, lang.isEmpty() ? i18n("无语言") : lang, branch);
        md += QStringLiteral("---\n\n");
        md += i18n("[在浏览器里打开 %1](%2)\n\n", fullName, htmlUrl);

        m_client->get(QStringLiteral("/repos/%1/readme").arg(fullName),
                      [this, md](const QJsonDocument &readmeDoc, const QString &readmeError) {
                          if (!readmeError.isEmpty() || !readmeDoc.isObject()) {
                              showOverviewMarkdown(md + i18n("*这个仓库没有 README*"));
                              endTask();
                              return;
                          }
                          const QJsonObject obj = readmeDoc.object();
                          const QByteArray raw = QByteArray::fromBase64(obj.value(QStringLiteral("content")).toString().toUtf8());
                          const QString text = QString::fromUtf8(raw);
                          showOverviewMarkdown(md + text);
                          endTask();
                      });
    });
}

void MainWindow::loadIssues(const QString &fullName)
{
    m_client->getAll(QStringLiteral("/repos/%1/issues?state=open").arg(fullName), 2,
                     [this](const QJsonArray &items, const QString &error) {
                         if (!error.isEmpty()) {
                             statusBar()->showMessage(error, 8000);
                             endTask();
                             return;
                         }
                         fillList(m_issues, items, false, false);
                         m_tabs->setTabText(1, i18n("Issues（%1）", m_issues->topLevelItemCount()));
                         endTask();
                     });
}

void MainWindow::loadPullRequests(const QString &fullName)
{
    m_client->getAll(QStringLiteral("/repos/%1/pulls?state=open").arg(fullName), 2,
                     [this](const QJsonArray &items, const QString &error) {
                         if (!error.isEmpty()) {
                             statusBar()->showMessage(error, 8000);
                             endTask();
                             return;
                         }
                         fillList(m_pulls, items, true, false);
                         m_tabs->setTabText(2, i18n("拉取请求（%1）", m_pulls->topLevelItemCount()));
                         endTask();
                     });
}

void MainWindow::loadNotifications()
{
    if (!m_client->hasToken()) {
        m_notifications->clear();
        return;
    }
    m_client->getAll(QStringLiteral("/notifications?all=false"), 2,
                     [this](const QJsonArray &items, const QString &error) {
                         if (!error.isEmpty()) {
                             return; // 通知是附加信息，失败不打扰主流程
                         }
                         const int previousCount = m_lastNotificationCount;
                         fillList(m_notifications, items, false, true);
                         m_lastNotificationCount = m_notifications->topLevelItemCount();
                         m_tabs->setTabText(3, i18n("通知（%1）", m_lastNotificationCount));
                         // 只在数量增加时推送，刷新不重复打扰
                         if (m_lastNotificationCount > previousCount && previousCount >= 0) {
                             NotificationHelper::newNotifications(m_lastNotificationCount - previousCount);
                         }
                     });
}

void MainWindow::fillList(QTreeWidget *tree, const QJsonArray &items, bool onlyPullRequests, bool notifications)
{
    tree->clear();

    for (const auto &value : items) {
        const QJsonObject obj = value.toObject();

        if (notifications) {
            const QJsonObject subject = obj.value(QStringLiteral("subject")).toObject();
            const QJsonObject repo = obj.value(QStringLiteral("repository")).toObject();

            auto *item = new QTreeWidgetItem(tree);
            item->setText(0, repo.value(QStringLiteral("full_name")).toString());
            item->setText(1, subject.value(QStringLiteral("title")).toString());
            item->setText(2, obj.value(QStringLiteral("reason")).toString());
            item->setText(3, humanDate(obj.value(QStringLiteral("updated_at")).toString()));
            const QString repoName = repo.value(QStringLiteral("full_name")).toString();
            item->setData(0, Qt::UserRole, QStringLiteral("https://github.com/") + repoName);

            // subject.url 形如 https://api.github.com/repos/o/r/pulls/126 或 .../issues/128
            // 取末段数字即可；类型优先看 type 字段，再退回 URL 判断
            const QString subjectUrl = subject.value(QStringLiteral("url")).toString();
            const int number = subjectUrl.mid(subjectUrl.lastIndexOf(QLatin1Char('/')) + 1).toInt();
            const QString subjectType = subject.value(QStringLiteral("type")).toString();
            const bool isPullRequest = subjectType == QLatin1String("PullRequest")
                || subjectUrl.contains(QLatin1String("/pulls/"));

            item->setData(0, Qt::UserRole + 1, number);
            item->setData(0, Qt::UserRole + 2, repoName);
            item->setData(0, Qt::UserRole + 3, isPullRequest);
            continue;
        }

        // /issues 会把 PR 混进来（带 pull_request 字段），Issues 页要剔除；
        // /pulls 的返回天然全是 PR，没有这个字段，所以不能拿它当判据
        const bool markedAsPullRequest = obj.contains(QStringLiteral("pull_request"));
        if (!onlyPullRequests && markedAsPullRequest) {
            continue;
        }

        auto *item = new QTreeWidgetItem(tree);
        item->setText(0, QStringLiteral("#%1").arg(obj.value(QStringLiteral("number")).toInt()));
        item->setText(1, obj.value(QStringLiteral("title")).toString());
        item->setText(2, obj.value(QStringLiteral("user")).toObject().value(QStringLiteral("login")).toString());
        item->setText(3, humanDate(obj.value(QStringLiteral("updated_at")).toString()));
        item->setData(0, Qt::UserRole, obj.value(QStringLiteral("html_url")).toString());
        item->setData(0, Qt::UserRole + 1, obj.value(QStringLiteral("number")).toInt());

        if (obj.value(QStringLiteral("draft")).toBool()) {
            item->setText(1, i18n("%1（草稿）", item->text(1)));
        }
    }
}

void MainWindow::showOverviewMarkdown(const QString &markdown)
{
    m_overview->setMarkdown(markdown);
}

void MainWindow::openRepositoryDialog()
{
    bool ok = false;
    const QString input = QInputDialog::getText(this,
                                                i18n("打开仓库"),
                                                i18n("输入 owner/repo 或完整 URL："),
                                                QLineEdit::Normal,
                                                m_currentRepo.isEmpty() ? QStringLiteral("octocat/Hello-World") : m_currentRepo,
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

void MainWindow::beginTask()
{
    if (m_pending++ == 0) {
        setBusy(true);
    }
}

void MainWindow::endTask()
{
    if (--m_pending <= 0) {
        m_pending = 0;
        setBusy(false);
        statusBar()->showMessage(i18n("就绪"), 2000);
    }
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

void MainWindow::openReleases()
{
    if (!m_currentRepo.isEmpty()) {
        auto *window = new ReleaseWindow(m_client, m_currentRepo, this);
        window->setAttribute(Qt::WA_DeleteOnClose);
        window->show();
    }
}

void MainWindow::browseCode()
{
    if (!m_currentRepo.isEmpty()) {
        auto *window = new CodeBrowserWindow(m_client, m_currentRepo, this);
        window->setAttribute(Qt::WA_DeleteOnClose);
        window->show();
    }
}

void MainWindow::openCommits()
{
    if (!m_currentRepo.isEmpty()) {
        auto *window = new GitHubCommitsWindow(m_client, m_currentRepo, this);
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
    loadRepository(last);
}

void MainWindow::openCurrentInBrowser()
{
    if (!m_currentRepo.isEmpty()) {
        openUrl(QStringLiteral("https://github.com/") + m_currentRepo);
    }
}

void MainWindow::copyRepoUrl()
{
    if (m_currentRepo.isEmpty()) {
        return;
    }
    QGuiApplication::clipboard()->setText(QStringLiteral("https://github.com/") + m_currentRepo);
    statusBar()->showMessage(i18n("已复制仓库网址：%1", m_currentRepo), 3000);
}

void MainWindow::copyRepoName()
{
    if (m_currentRepo.isEmpty()) {
        return;
    }
    QGuiApplication::clipboard()->setText(m_currentRepo);
    statusBar()->showMessage(i18n("已复制仓库名：%1", m_currentRepo), 3000);
}

void MainWindow::showOverviewTab() { selectTab(0); }
void MainWindow::showIssuesTab() { selectTab(1); }
void MainWindow::showPullsTab() { selectTab(2); }
void MainWindow::showNotificationsTab() { selectTab(3); }

void MainWindow::selectTab(int index)
{
    if (index >= 0 && index < m_tabs->count()) {
        m_tabs->setCurrentIndex(index);
    }
}

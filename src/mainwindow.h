/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <KXmlGuiWindow>

#include <QJsonArray>
#include <QPointer>
#include <QString>

class GitHubClient;
class LanguageBar;
class RepoWorkspace;
class LocalRepoWindow;
class OAuthFlow;
class QLineEdit;
class QListWidget;
class QTabWidget;
class QTextBrowser;
class QTreeWidget;
class QLabel;
class QAction;

/**
 * 主窗口：左侧仓库列表，右侧「概览 / Issues / 拉取请求 / 通知」四页。
 *
 * 刻意只读：所有请求都是 GET，不会改动远端任何状态。
 * 写操作（评论、关闭 issue、合并 PR）留到 v0.2，且必须先有确认流程。
 */
class MainWindow : public KXmlGuiWindow
{
    Q_OBJECT

public:
    explicit MainWindow(GitHubClient *client, QWidget *parent = nullptr);

    /** 直接打开指定仓库（命令行 --repo 用），格式 owner/repo */
    void showRepository(const QString &fullName);

    /** 切换右侧标签页（0 概览 / 1 Issues / 2 拉取请求 / 3 通知） */
    void selectTab(int index);
    /** 截图自检用：再开一个仓库标签 */
    void openRepoForSelfTest(const QString &fullName);
    /** 截图自检用：切到指定仓库标签 */
    void selectWorkspaceForSelfTest(int index);

    /** 欢迎页等外部组件请求打开这些窗口（public 供 main.cpp 接线） */
    void openSearch();
    void openProfile();

private Q_SLOTS:
    void refresh();
    void openRepositoryDialog();
    void configureToken();
    void onRepositoryActivated();
    void openPullRequest();
    void openIssue();
    void openNotification();
    void openLocalRepository();
    void editCurrentRepository();
    void editFile();
    void openLastRepository();
    void openCurrentInBrowser();
    void copyRepoUrl();
    void copyRepoName();
    void showIssuesTab();
    void showPullsTab();
    void showNotificationsTab();
    void showOverviewTab();
    void openCommits();
    void browseCode();
    void openReleases();
    void toggleSystemNotifications();
    void startOAuthDeviceFlow();
    void openWelcome();
    void openDiscussions();
    void openSettings();
    void rememberRecentRepo(const QString &fullName);
    void newWorkspaceTab();
    void closeWorkspaceTab();

private:
    void setupActions();
    void buildUi();
    RepoWorkspace *currentWorkspace() const;
    RepoWorkspace *addWorkspace(const QString &title, const QString &initialRepo = QString());

    void loadRepositories();
    void loadRepository(const QString &fullName);

    void setBusy(bool busy);
    void updateRateLimit(int remaining, int limit);
    void handleTokenRejected();
    void openUrl(const QString &url);

    GitHubClient *m_client;

    QLabel *m_rateLabel = nullptr;

    QAction *m_refreshAction = nullptr;
    QAction *m_editRepoAction = nullptr;
    QAction *m_editFileAction = nullptr;
    QAction *m_openInBrowserAction = nullptr;
    QAction *m_copyUrlAction = nullptr;
    QAction *m_copyNameAction = nullptr;
    QAction *m_githubCommitsAction = nullptr;
    QAction *m_browseCodeAction = nullptr;
    QAction *m_releasesAction = nullptr;
    QAction *m_notifyAction = nullptr;
    QAction *m_welcomeAction = nullptr;
    QAction *m_profileAction = nullptr;
    QAction *m_discussionsAction = nullptr;
    QAction *m_settingsWindowAction = nullptr;
    QAction *m_searchAction = nullptr;

    QTabWidget *m_workspaceTabs = nullptr;

    QPointer<LocalRepoWindow> m_localRepoWindow;

};

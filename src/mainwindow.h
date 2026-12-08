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

private:
    void setupActions();
    void buildUi();

    void loadRepositories();
    void loadRepository(const QString &fullName);
    void loadReadme(const QString &fullName);
    void loadLanguages(const QString &fullName);
    void loadIssues(const QString &fullName);
    void loadPullRequests(const QString &fullName);
    void loadNotifications();

    void fillList(QTreeWidget *tree, const QJsonArray &items, bool onlyPullRequests, bool notifications);
    void showOverviewMarkdown(const QString &markdown);
    void setBusy(bool busy);
    void beginTask();
    void endTask();
    void updateRateLimit(int remaining, int limit);
    void handleTokenRejected();
    void openUrl(const QString &url);

    GitHubClient *m_client;

    QLineEdit *m_filter = nullptr;
    QListWidget *m_repos = nullptr;
    QTabWidget *m_tabs = nullptr;
    QTextBrowser *m_overview = nullptr;
    LanguageBar *m_languageBar = nullptr;
    QTreeWidget *m_issues = nullptr;
    QTreeWidget *m_pulls = nullptr;
    QTreeWidget *m_notifications = nullptr;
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

    QString m_currentRepo;
    QPointer<LocalRepoWindow> m_localRepoWindow;

    int m_pending = 0;
    int m_lastNotificationCount = -1;
};

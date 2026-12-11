/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <QWidget>

#include <QJsonArray>
#include <QString>

class GitHubClient;
class LanguageBar;
class QLabel;
class QLineEdit;
class QListWidget;
class QSplitter;
class QStatusBar;
class QTabWidget;
class QTextBrowser;
class QTreeWidget;
class QTreeWidgetItem;

/**
 * 一个标签页里的完整仓库工作区：左侧仓库列表 + 右侧「概览 / Issues / PR / 通知」四页。
 *
 * 从 MainWindow 抽出来，让每个标签持有独立的状态（当前仓库、列表内容、加载计数），
 * 多个仓库可以同时打开、互不干扰。
 */
class RepoWorkspace : public QWidget
{
    Q_OBJECT

public:
    explicit RepoWorkspace(GitHubClient *client, QStatusBar *statusBar,
                           QWidget *parent = nullptr);

    /** 当前标签打开的仓库（空表示还没选仓库） */
    QString currentRepo() const;
    /** 在拉列表前预设当前仓库，避免自动选中全局 lastRepo */
    void setInitialRepo(const QString &repo);
    QTreeWidgetItem *currentIssuesItem() const;
    QTreeWidgetItem *currentPullsItem() const;
    QTreeWidgetItem *currentNotificationsItem() const;

Q_SIGNALS:
    /** 请求主窗口打开详情窗口（Issue / PR / 通知） */
    void openIssueRequested(int number);
    void openPullRequestRequested(int number);
    void openNotificationRequested(QTreeWidgetItem *item);
    /** 当前仓库变化，主窗口据此启用/禁用动作 */
    void repositoryChanged(const QString &fullName);
    /** 加载忙状态变化 */
    void busyChanged(bool busy);
    /** 新通知数增加 */
    void newNotifications(int count);

public Q_SLOTS:
    void refresh();
    void loadRepositories();
    void loadRepository(const QString &fullName);
    void showRepository(const QString &fullName) { loadRepository(fullName); }
    /** 清空本标签（关闭最后一个标签时用） */
    void clearWorkspace();
    void selectTab(int index);

private Q_SLOTS:
    void onRepositoryActivated();
    void onIssueActivated();
    void onPullActivated();
    void onNotificationActivated();

private:
    void buildUi();
    void loadLanguages(const QString &fullName);
    void loadReadme(const QString &fullName);
    void loadIssues(const QString &fullName);
    void loadPullRequests(const QString &fullName);
    void loadNotifications();
    void fillList(QTreeWidget *tree, const QJsonArray &items,
                  bool onlyPullRequests, bool notifications);
    void showOverviewMarkdown(const QString &markdown);
    void beginTask();
    void endTask();

    GitHubClient *m_client;
    QStatusBar *m_statusBar;

    QLineEdit *m_filter = nullptr;
    QListWidget *m_repos = nullptr;
    QTabWidget *m_tabs = nullptr;
    QTextBrowser *m_overview = nullptr;
    LanguageBar *m_languageBar = nullptr;
    QTreeWidget *m_issues = nullptr;
    QTreeWidget *m_pulls = nullptr;
    QTreeWidget *m_notifications = nullptr;

    QString m_currentRepo;
    int m_pending = 0;
    int m_lastNotificationCount = -1;
};

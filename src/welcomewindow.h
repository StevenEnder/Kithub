/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <KXmlGuiWindow>

#include <QStringList>

class GitHubClient;
class QLabel;
class QListWidget;
class QListWidgetItem;
class QPushButton;

/**
 * 欢迎页（仿 Kate 的 Welcome 视图）：启动后第一眼看到，
 * 左侧是快捷操作，中间是最近仓库列表，右侧是当前状态提示。
 *
 * 最近仓库来自 AppConfig::recentRepos，打开仓库时由 MainWindow 追加。
 */
class WelcomeWindow : public KXmlGuiWindow
{
    Q_OBJECT

public:
    explicit WelcomeWindow(GitHubClient *client, QWidget *parent = nullptr);

private Q_SLOTS:
    void openRecent(QListWidgetItem *item);
    void openRepositoryDialog();
    void openLocalRepository();
    void configureToken();
    void refresh();
    void openProfile();
    void openSearch();
    void openLastLocal();

Q_SIGNALS:
    /** 请求主窗口打开某个 GitHub 仓库 */
    void requestOpenRepository(const QString &fullName);
    /** 请求打开搜索窗口 */
    void requestSearch();
    /** 请求打开个人主页 */
    void requestProfile();

private:
    void buildUi();
    void setupActions();
    void loadRecents();

    GitHubClient *m_client;
    QListWidget *m_recentList = nullptr;
    QLabel *m_loginLabel = nullptr;
    QLabel *m_statusLabel = nullptr;
};

/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <KXmlGuiWindow>

#include <QDate>
#include <QHash>
#include <QString>

class GitHubClient;
class QLabel;
class QTextBrowser;
class QTreeWidget;

/**
 * 「我」的个人主页：GitHub 上的自己。
 *
 * 左上是头像/昵称/简介/统计（GET /user），下方是贡献热力图；
 * 右侧是个人 README（与用户同名的仓库里的 README.md）与公开仓库列表。
 *
 * 贡献图说明：GitHub REST 没有 contributions 端点（只有 GraphQL 有），
 * 这里用 /users/{login}/events/public 最近 300 条事件按天聚合 PushEvent，
 * 是"最近活动的近似视图"，不是官方贡献图——界面上明确标注来源。
 */
class ProfileWindow : public KXmlGuiWindow
{
    Q_OBJECT

public:
    explicit ProfileWindow(GitHubClient *client, QWidget *parent = nullptr);

private Q_SLOTS:
    void reload();
    void onRepoActivated();

private:
    void buildUi();
    void setupActions();
    void loadEvents(const QString &login);
    void drawContributionGrid();

    GitHubClient *m_client;
    QLabel *m_avatar = nullptr;
    QLabel *m_identity = nullptr;
    QLabel *m_stats = nullptr;
    QLabel *m_gridLabel = nullptr;
    QTextBrowser *m_readme = nullptr;
    QTreeWidget *m_repos = nullptr;
    QHash<QDate, int> m_activity;
};

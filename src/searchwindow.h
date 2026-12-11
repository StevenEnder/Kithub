/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <KXmlGuiWindow>

#include <QString>

class GitHubClient;
class QComboBox;
class QLabel;
class QLineEdit;
class QLineEdit;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

/**
 * 仓库搜索：GET /search/repositories?q=...&sort=...&order=desc
 * 支持分类筛选：语言、最低 star、最近更新、topic。
 * 搜索 API 限流 10 次/分钟（带令牌），所以点「搜索」才发请求，不做即时搜索。
 */
class SearchWindow : public KXmlGuiWindow
{
    Q_OBJECT

public:
    explicit SearchWindow(GitHubClient *client, QWidget *parent = nullptr);

    /** 截图自检用：自动填关键词并搜索 */
    void searchForSelfTest(const QString &query);

private Q_SLOTS:
    void search();
    void onResultActivated(QTreeWidgetItem *item, int column);

private:
    void buildUi();
    void setupActions();

    GitHubClient *m_client;
    QLineEdit *m_query = nullptr;
    QComboBox *m_language = nullptr;
    QComboBox *m_minStars = nullptr;
    QComboBox *m_sort = nullptr;
    QLineEdit *m_topic = nullptr;
    QTreeWidget *m_results = nullptr;
    QLabel *m_status = nullptr;
    bool m_busy = false;
};

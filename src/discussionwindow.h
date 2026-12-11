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
class QListWidget;
class QListWidgetItem;
class QPushButton;
class QTextBrowser;

/**
 * GitHub Discussions 页面：分类别浏览讨论、看详情与评论、发表新讨论。
 * 用 REST `/repos/{o}/{r}/discussions`（GA，2025 起可用），不需要 GraphQL。
 */
class DiscussionWindow : public KXmlGuiWindow
{
    Q_OBJECT

public:
    DiscussionWindow(GitHubClient *client, const QString &repo, QWidget *parent = nullptr);

private Q_SLOTS:
    void reload();
    void onCategoryChanged(int index);
    void onDiscussionSelected(QListWidgetItem *current, QListWidgetItem *previous);
    void newDiscussion();

private:
    void buildUi();
    void setupActions();

    GitHubClient *m_client;
    QString m_repo;
    QComboBox *m_category = nullptr;
    QListWidget *m_list = nullptr;
    QTextBrowser *m_detail = nullptr;
    QLabel *m_info = nullptr;
    QPushButton *m_newButton = nullptr;
};

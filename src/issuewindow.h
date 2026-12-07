/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <KXmlGuiWindow>

#include <QString>

class GitHubClient;
class QAction;
class QTextBrowser;

/**
 * 单个 Issue 的详情窗口：描述 + 全部评论，一个滚动视图搞定。
 *
 * 为什么不像 PR 那样分栏：issue 没有 diff 需要并排看，
 * 网页版 GitHub 本身也是「描述 + 评论」一条竖向流。跟着用户已有的阅读习惯走。
 */
class IssueWindow : public KXmlGuiWindow
{
    Q_OBJECT

public:
    IssueWindow(GitHubClient *client, const QString &repo, int number, QWidget *parent = nullptr);

private Q_SLOTS:
    void reload();
    void openInBrowser();
    void copyLink();
    void postComment();
    void toggleState();

private:
    void setupActions();
    void loadIssue();
    void loadComments();

    GitHubClient *m_client;
    QString m_repo;
    int m_number;
    QString m_htmlUrl;
    QString m_state;
    QString m_baseMarkdown;

    QTextBrowser *m_view = nullptr;
    QAction *m_stateAction = nullptr;
};

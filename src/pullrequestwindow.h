/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <KXmlGuiWindow>

#include "commentthread.h"

#include <QJsonArray>
#include <QSet>
#include <QString>

class GitHubClient;
class QAction;
class DiffView;
class QLabel;
class QListWidget;
class QTextBrowser;
class QTreeWidget;
class QTreeWidgetItem;

/**
 * 单个拉取请求的详情窗口：上方描述，下方「文件 + diff + 行内评论线程」。
 *
 * 评论面板复用 GitHub 的 review comments 语义：
 *  - 按 in_reply_to_id 组成线程（CommentThread 纯函数）
 *  - 点 diff 行号发行内评论；有评论的行号画圆点
 *  - 回复走 /comments/{id}/replies 端点
 *  - 所有写操作都带确认框
 */
class PullRequestWindow : public KXmlGuiWindow
{
    Q_OBJECT

public:
    PullRequestWindow(GitHubClient *client, const QString &repo, int number, QWidget *parent = nullptr);

private Q_SLOTS:
    void reload();
    void openInBrowser();
    void copyLink();
    void postComment();
    void toggleState();
    void submitReview();
    void onFileSelected();
    void loadReviewComments();
    void onDiffLineClicked(int line);
    void onCommentItemActivated(QTreeWidgetItem *item, int column);
    void replyToComment();

private:
    void setupActions();
    void buildUi();
    void loadDetails();
    void loadFiles();
    void fillFiles(const QJsonArray &files);
    void renderComments();
    void postInlineComment(int line);
    void postReply(int rootId, const QString &quote);

    GitHubClient *m_client;
    QString m_repo;
    int m_number;
    QString m_htmlUrl;
    QString m_state;
    QString m_headSha;

    QTextBrowser *m_header = nullptr;
    QListWidget *m_files = nullptr;
    DiffView *m_diff = nullptr;
    QTreeWidget *m_commentTree = nullptr;
    QLabel *m_commentSummary = nullptr;

    QJsonArray m_fileArray;
    QAction *m_stateAction = nullptr;
    QJsonArray m_reviewComments;
    QVector<CommentThread::Node> m_threads;
    QSet<int> m_commentLines;
    int m_pending = 0;
};

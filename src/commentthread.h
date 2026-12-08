/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QVector>

/**
 * GitHub PR review comments 的线程化：把扁平的 comments 数组按 in_reply_to_id
 * 组织成「顶层评论 + 回复」的树。
 *
 * 纯函数，不依赖 Qt 界面和网络——可以单独写测试程序验证。
 * 现实里 GitHub 的回复可能乱序返回（API 按创建时间，但 reply 可能先于 parent 出现），
 * 所以实现要容忍「父评论还没到」的情况：先把孤儿挂到根，等父评论出现再归位。
 */
class CommentThread
{
public:
    struct Node {
        QJsonObject comment;
        QVector<Node> replies;
        int depth = 0;
    };

    /** 输入：GET /pulls/{n}/comments 返回的数组 */
    static QVector<Node> build(const QJsonArray &comments);

    /** 线程里所有评论（含回复），按展示顺序展开——用于标记行号 */
    static QVector<QJsonObject> flatten(const QVector<Node> &threads);

    /** 找出某个线程的首条评论 id（回复 API 要用它） */
    static int rootId(const Node &thread);

    /** 评论属于哪个新文件行号；0 表示不是行内评论 */
    static int lineOf(const QJsonObject &comment);
};

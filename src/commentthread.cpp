/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "commentthread.h"

QVector<CommentThread::Node> CommentThread::build(const QJsonArray &comments)
{
    // 先按 id 建索引，同时记住每条的回复目标
    QHash<int, int> indexById;
    QVector<Node> nodes;
    nodes.reserve(comments.size());

    for (const auto &value : comments) {
        const QJsonObject obj = value.toObject();
        Node node;
        node.comment = obj;
        indexById.insert(obj.value(QStringLiteral("id")).toInt(), nodes.size());
        nodes.append(node);
    }

    // 把回复挂到父节点；父不在（乱序/跨页）就当根处理
    // 为避免索引失效，用一个"父下标"数组描述树，最后一次性构造 Node
    QVector<int> parentOf(nodes.size(), -1);
    for (int i = 0; i < nodes.size(); ++i) {
        const int replyTo = nodes.at(i).comment.value(QStringLiteral("in_reply_to_id")).toInt();
        const auto parentIndex = indexById.constFind(replyTo);
        if (replyTo > 0 && parentIndex != indexById.constEnd() && *parentIndex != i) {
            parentOf[i] = *parentIndex;
        }
    }

    // 检测环形引用（异常数据），把成环的节点当根处理
    for (int i = 0; i < parentOf.size(); ++i) {
        int p = parentOf[i];
        int steps = 0;
        while (p >= 0 && steps++ <= parentOf.size()) {
            if (p == i) {
                parentOf[i] = -1;
                break;
            }
            p = parentOf.value(p, -1);
        }
    }

    const auto collect = [&](auto &&self, int index, int depth) -> Node {
        Node node = nodes.at(index);
        node.depth = depth;
        for (int child = 0; child < parentOf.size(); ++child) {
            if (parentOf.at(child) == index) {
                node.replies.append(self(self, child, depth + 1));
            }
        }
        return node;
    };

    QVector<Node> result;
    for (int i = 0; i < nodes.size(); ++i) {
        if (parentOf.at(i) < 0) {
            result.append(collect(collect, i, 0));
        }
    }
    return result;
}

QVector<QJsonObject> CommentThread::flatten(const QVector<Node> &threads)
{
    QVector<QJsonObject> out;
    const auto walk = [&](auto &&self, const Node &node) -> void {
        out.append(node.comment);
        for (const auto &reply : node.replies) {
            self(self, reply);
        }
    };
    for (const auto &thread : threads) {
        walk(walk, thread);
    }
    return out;
}

int CommentThread::rootId(const Node &thread)
{
    return thread.comment.value(QStringLiteral("id")).toInt();
}

int CommentThread::lineOf(const QJsonObject &comment)
{
    // 优先用 line（当前行）；评论过时后 GitHub 会把它移到 original_line
    int line = comment.value(QStringLiteral("line")).toInt();
    if (line <= 0) {
        line = comment.value(QStringLiteral("original_line")).toInt();
    }
    return line;
}

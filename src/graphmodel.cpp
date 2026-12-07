/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "graphmodel.h"

#include <QHash>

QVector<GraphModel::Node> GraphModel::assign(const QVector<Node> &input)
{
    QVector<Node> nodes = input;

    // git log 新→旧，父提交一定排在子提交之后。
    // 先建索引，遍历时就能知道每个父在第几行、占用哪条 lane。
    QHash<QString, int> indexOf;
    for (int i = 0; i < nodes.size(); ++i) {
        indexOf.insert(nodes.at(i).hash, i);
    }

    for (int i = 0; i < nodes.size(); ++i) {
        Node &node = nodes[i];
        node.parentLanes.fill(-1, node.parents.size());

        int inherited = -1;
        for (int p = 0; p < node.parents.size(); ++p) {
            const auto idx = indexOf.constFind(node.parents.at(p));
            if (idx == indexOf.constEnd() || *idx <= i) {
                continue; // 父不在可见范围（--all 之外）或顺序异常
            }
            node.parentLanes[p] = nodes.at(*idx).lane;
            if (inherited < 0) {
                inherited = node.parentLanes[p];
            }
        }

        if (inherited >= 0) {
            node.lane = inherited;
        } else {
            // 根提交 / 父都在范围外：占一条新 lane。
            // 不复用旧 lane——200 个提交里列数可控，视觉上比 gitk 的复用策略更清晰。
            node.lane = nodes.isEmpty() ? 0 : maxLaneBefore(nodes, i) + 1;
        }
    }

    return nodes;
}

int GraphModel::maxLaneBefore(const QVector<Node> &nodes, int count)
{
    int max = -1;
    for (int i = 0; i < count && i < nodes.size(); ++i) {
        max = qMax(max, nodes.at(i).lane);
    }
    return max;
}

int GraphModel::laneCount(const QVector<Node> &nodes)
{
    int max = 0;
    for (const auto &node : nodes) {
        max = qMax(max, node.lane + 1);
        for (int parentLane : node.parentLanes) {
            if (parentLane >= 0) {
                max = qMax(max, parentLane + 1);
            }
        }
    }
    return max;
}

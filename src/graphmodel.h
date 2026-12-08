/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

/**
 * 提交图的 lane 分配（纯函数，可单独测试）。
 *
 * 输入是 `git log --all --pretty=format:%h%x1f%p...` 得到的提交序列（新→旧），
 * 输出每个提交占用的 lane（列号）以及它每个父提交所在的 lane——
 * 绘制代理据此画竖线、分叉点和合并线。
 *
 * 算法是贪心的：
 * - 子提交继承第一个父提交的 lane（主线延续）；
 * - 没有已知父（根提交或父不在列表里）就分配一个新 lane；
 * - merge 的其它父记录为跨 lane 连线，不改变本提交的 lane。
 */
class GraphModel
{
public:
    struct Node {
        QString hash;
        QStringList parents;
        int lane = 0;
        QVector<int> parentLanes; // 与 parents 一一对应；-1 表示父不在可见范围
    };

    /** lanes：按提交顺序排列的节点 */
    static QVector<Node> assign(const QVector<Node> &input);

    /** 最多用到多少列 */
    static int laneCount(const QVector<Node> &nodes);

private:
    /** 前 count 个节点里最大的 lane（给新根分配用） */
    static int maxLaneBefore(const QVector<Node> &nodes, int count);
};

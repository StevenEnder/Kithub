/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <QStyledItemDelegate>

#include "graphmodel.h"

#include <QVector>

/**
 * 提交历史表格第一列的绘制代理：画 git 风格的 lane 竖线 + 提交圆点 + 合并曲线。
 *
 * 不用 git log --graph 的字符画：字符画在等宽字体下对齐脆弱，
 * 而且没法跟表格的选中高亮、排序共存。QPainter 自绘可控得多。
 */
class GraphDelegate : public QStyledItemDelegate
{
    Q_OBJECT

public:
    explicit GraphDelegate(QObject *parent = nullptr);

    void setNodes(const QVector<GraphModel::Node> &nodes);

    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override;
    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override;

private:
    QVector<GraphModel::Node> m_nodes;
    int m_lanes = 1;
};

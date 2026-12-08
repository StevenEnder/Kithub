/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "graphdelegate.h"

#include <QPainter>

#include <algorithm>

namespace
{
constexpr int LANE_WIDTH = 16;
constexpr int DOT_RADIUS = 4;
constexpr int LEFT_MARGIN = 6;
}

GraphDelegate::GraphDelegate(QObject *parent)
    : QStyledItemDelegate(parent)
{
}

void GraphDelegate::setNodes(const QVector<GraphModel::Node> &nodes)
{
    m_nodes = nodes;
    m_lanes = qMax(1, GraphModel::laneCount(nodes));
}

QSize GraphDelegate::sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const
{
    return {LEFT_MARGIN * 2 + m_lanes * LANE_WIDTH, 24};
}

void GraphDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option,
                          const QModelIndex &index) const
{
    // 先让基类画背景（选中高亮、交替行色）
    QStyledItemDelegate::paint(painter, option, QModelIndex());

    const int row = index.row();
    if (row < 0 || row >= m_nodes.size()) {
        return;
    }

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);

    const int centerY = option.rect.center().y();
    const int top = option.rect.top();
    const int bottom = option.rect.bottom();

    const int left = option.rect.left();
    const auto laneX = [left](int lane) {
        return left + LEFT_MARGIN + lane * LANE_WIDTH + LANE_WIDTH / 2;
    };

    const QColor lineColor = option.palette.color(QPalette::Inactive, QPalette::Mid);
    const QColor dotColor = option.palette.color(QPalette::Active, QPalette::Highlight);

    const auto &node = m_nodes.at(row);

    // ---- 竖线：从本节点向上/下延伸 ----
    painter->setPen(QPen(lineColor, 2));
    painter->drawLine(laneX(node.lane), top, laneX(node.lane), centerY);
    painter->drawLine(laneX(node.lane), centerY, laneX(node.lane), bottom);

    // ---- 合并线：从其它父的 lane 弯到本 lane ----
    for (int parentLane : node.parentLanes) {
        if (parentLane < 0 || parentLane == node.lane) {
            continue;
        }
        painter->drawLine(laneX(parentLane), bottom, laneX(parentLane), centerY);
        painter->drawLine(laneX(parentLane), centerY, laneX(node.lane), centerY);
    }

    // ---- 提交圆点：merge 用空心区分 ----
    painter->setPen(QPen(dotColor, 2));
    if (node.parentLanes.size() > 1) {
        painter->setBrush(option.palette.color(QPalette::Base));
    } else {
        painter->setBrush(dotColor);
    }
    painter->drawEllipse(QPointF(laneX(node.lane), centerY), DOT_RADIUS, DOT_RADIUS);

    painter->restore();
}

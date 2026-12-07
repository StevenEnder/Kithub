/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <QWidget>

#include <QSet>
#include <QVector>

class DiffView;

/**
 * DiffView 左侧的行号栏。
 *
 * 两个作用：
 * 1. 显示新文件行号——diff 里 '-' 行不算新文件行号，'+' 和上下文行才递增，
 *    跟网页版 GitHub 的行为一致。
 * 2. 点击行号发 lineClicked(新文件行号)，作为「在这行加评论」的可视化入口。
 *    有评论的行会用小圆点标记（setCommentLines）。
 *
 * 只绘制可见区域，2 万行的 patch 也不会卡。
 */
class DiffGutter : public QWidget
{
    Q_OBJECT

public:
    explicit DiffGutter(DiffView *editor, QWidget *parent = nullptr);

    /** 哪些新文件行号有评论，画一个小圆点 */
    void setCommentLines(const QSet<int> &lines);

    QSize sizeHint() const override;

Q_SIGNALS:
    void lineClicked(int newLine);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;

private:
    /** 扫描整篇 diff 重建 blockNumber -> 新文件行号映射 */
    void rebuildMap();

    /** 文档第 blockNumber 行对应的新文件行号，0 表示无对应行（'-' 或 diff 头） */
    int newLineForBlock(int blockNumber) const;

    DiffView *m_editor;
    QSet<int> m_commentLines;
    QVector<int> m_lineMap; // blockNumber -> 新文件行号
    bool m_mapDirty = true;

    friend class DiffView;
};

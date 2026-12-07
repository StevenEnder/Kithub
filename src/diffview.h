/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <QPlainTextEdit>
#include <QSyntaxHighlighter>
#include <QTextCharFormat>

#include <QRectF>
#include <QSet>

#include "diffgutter.h"

/**
 * diff 着色：不解析编程语言，只按 diff 语义上色。
 *
 * 这是刻意的——patch 是「打过补丁的片段」，语法树本身残缺，
 * 用语言高亮器去啃会得到一堆半截 token。按 +/-/@@ 上色既准又快。
 * 颜色全部取自 KColorScheme，跟随当前配色方案（深色/浅色都不用改代码）。
 */
class DiffHighlighter : public QSyntaxHighlighter
{
    Q_OBJECT

public:
    explicit DiffHighlighter(QTextDocument *document);

protected:
    void highlightBlock(const QString &text) override;

private:
    QTextCharFormat m_added;
    QTextCharFormat m_removed;
    QTextCharFormat m_hunk;
    QTextCharFormat m_header;
    QTextCharFormat m_note;
};

/**
 * 只读的 diff 视图，带行号栏和评论挂载点。
 *
 * 大 patch 会拖死界面，所以超过 20000 行直接截断并提示；
 * GitHub 对二进制文件和超大改动本来就不给 patch，这时给一句人话。
 *
 * 行号栏显示新文件行号，点击时发 lineClicked(newLine)——
 * PR 评论窗口用它定位「在这行加评论」。
 */
class DiffView : public QPlainTextEdit
{
    Q_OBJECT

public:
    explicit DiffView(QWidget *parent = nullptr);

    void showPatch(const QString &fileName, const QString &patch);
    void showMessage(const QString &message);

    /** 标记哪些新文件行号已有评论（行号栏画小圆点） */
    void setCommentLines(const QSet<int> &lines);

    // 供 DiffGutter 使用：这些是 QPlainTextEdit 的 protected 方法，
    // 独立 gutter 类访问不到，必须由宿主转发。
    int firstVisibleBlockNumber() const;
    QRectF blockGeometry(int blockNumber) const;
    int documentBlockCount() const;

Q_SIGNALS:
    /** 用户点击了行号栏的某一行（参数是新文件行号） */
    void lineClicked(int newLine);

protected:
    void resizeEvent(QResizeEvent *event) override;
    void scrollContentsBy(int dx, int dy) override;

private:
    void updateGutterGeometry();

    DiffHighlighter *m_highlighter;
    DiffGutter *m_gutter;
};

/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

/**
 * 冲突标记的解析与重建。纯函数，不依赖界面和 git，方便单独验证。
 *
 * 认的是标准冲突标记：
 *   <<<<<<< HEAD          （我方，通常当前分支）
 *   ||||||| merged common ancestors   （diff3 风格才有，共同祖先）
 *   =======
 *   >>>>>>> feature/x     （对方）
 *
 * 注意：只有「内容冲突」才有标记。「修改/删除」「两边都新增」这类冲突
 * 在文件里根本没有标记，只能整文件做取舍——这是 git 的行为，不是解析器偷懒。
 */
namespace ConflictParser
{
enum class Choice {
    Undecided = -1,
    Ours = 0,
    Theirs = 1,
    Both = 2,
};

struct Chunk {
    int startLine = 0; // 0 基行号，用于显示「第 N 块在第几行」
    int endLine = 0;
    QString ours;
    QString theirs;
    QString base; // diff3 风格的共同祖先，可能为空
    QString oursLabel; // "HEAD" / "main" 之类
    QString theirsLabel;

    bool hasBase() const
    {
        return !base.isEmpty();
    }
};

struct Parsed {
    QStringList lines; // 原始文件按行切开（保留空行）
    QVector<Chunk> chunks;
    bool hasMarkers = false;

    bool isFullyResolved(const QVector<Choice> &choices) const;
};

/** 解析工作区文件内容 */
Parsed parse(const QString &text);

/**
 * 按逐块决策重建文件内容，返回新文本。
 * 未决（Undecided）的块原样保留冲突标记，方便先存一半。
 */
QString rebuild(const Parsed &parsed, const QVector<Choice> &choices);

/** 这些状态码代表冲突（porcelain 的 XY 组合） */
bool isConflictCode(char indexStatus, char worktreeStatus);
}

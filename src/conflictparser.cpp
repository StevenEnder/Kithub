/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "conflictparser.h"

namespace ConflictParser
{

bool Parsed::isFullyResolved(const QVector<Choice> &choices) const
{
    if (chunks.isEmpty()) {
        // 没有冲突标记 = 内容冲突以外的情况（删除/修改、两边新增），
        // 只能整文件取舍，不算「按块解决完」
        return false;
    }
    if (choices.size() != chunks.size()) {
        return false;
    }
    for (const Choice choice : choices) {
        if (choice == Choice::Undecided) {
            return false;
        }
    }
    return true;
}

Parsed parse(const QString &text)
{
    Parsed parsed;
    parsed.lines = text.split(QLatin1Char('\n'));

    int i = 0;
    while (i < parsed.lines.size()) {
        if (!parsed.lines.at(i).startsWith(QLatin1String("<<<<<<<"))) {
            ++i;
            continue;
        }

        // 在一块里找 ======= 与 >>>>>>>，同时兼容 diff3 的 |||||||
        int middle = -1;
        int baseSeparator = -1;
        int end = -1;
        for (int j = i + 1; j < parsed.lines.size(); ++j) {
            const QString &line = parsed.lines.at(j);
            if (line.startsWith(QLatin1String("<<<<<<<"))) {
                break; // 标记残缺，别把后面的整段吞掉
            }
            if (line.startsWith(QLatin1String("|||||||"))) {
                baseSeparator = j;
                continue;
            }
            if (line.startsWith(QLatin1String("======="))) {
                if (middle < 0 && baseSeparator < 0) {
                    middle = j;
                } else if (middle < 0) {
                    middle = j;
                }
                continue;
            }
            if (line.startsWith(QLatin1String(">>>>>>>"))) {
                end = j;
                break;
            }
        }

        if (middle < 0 || end < 0) {
            ++i; // 不完整，当普通文本处理
            continue;
        }

        Chunk chunk;
        chunk.startLine = i + 1; // 1 基，给界面显示
        chunk.endLine = end + 1;
        chunk.oursLabel = parsed.lines.at(i).mid(7).trimmed();
        chunk.theirsLabel = parsed.lines.at(end).mid(7).trimmed();
        if (chunk.oursLabel.isEmpty()) {
            chunk.oursLabel = QStringLiteral("HEAD");
        }
        if (chunk.theirsLabel.isEmpty()) {
            chunk.theirsLabel = QStringLiteral("theirs");
        }

        const int oursEnd = baseSeparator > 0 ? baseSeparator : middle;

        QStringList ours;
        QStringList base;
        QStringList theirs;
        for (int k = i + 1; k < oursEnd; ++k) {
            ours.append(parsed.lines.at(k));
        }
        if (baseSeparator > 0) {
            for (int k = baseSeparator + 1; k < middle; ++k) {
                base.append(parsed.lines.at(k));
            }
        }
        for (int k = middle + 1; k < end; ++k) {
            theirs.append(parsed.lines.at(k));
        }

        chunk.ours = ours.join(QLatin1Char('\n'));
        chunk.base = base.join(QLatin1Char('\n'));
        chunk.theirs = theirs.join(QLatin1Char('\n'));

        parsed.chunks.append(chunk);
        parsed.hasMarkers = true;
        i = end + 1;
    }

    return parsed;
}

QString rebuild(const Parsed &parsed, const QVector<Choice> &choices)
{
    QStringList out;
    int chunkIndex = 0;
    int i = 0;

    const auto appendText = [&out](const QString &text) {
        if (text.isEmpty()) {
            return;
        }
        const QStringList lines = text.split(QLatin1Char('\n'));
        for (const QString &line : lines) {
            out.append(line);
        }
    };

    while (i < parsed.lines.size()) {
        const bool isChunkStart = chunkIndex < parsed.chunks.size()
            && parsed.chunks.at(chunkIndex).startLine == i + 1;

        if (!isChunkStart) {
            out.append(parsed.lines.at(i));
            ++i;
            continue;
        }

        const Chunk &chunk = parsed.chunks.at(chunkIndex);
        const Choice choice = chunkIndex < choices.size() ? choices.at(chunkIndex) : Choice::Undecided;

        switch (choice) {
        case Choice::Ours:
            appendText(chunk.ours);
            break;
        case Choice::Theirs:
            appendText(chunk.theirs);
            break;
        case Choice::Both:
            appendText(chunk.ours);
            appendText(chunk.theirs);
            break;
        case Choice::Undecided:
        default:
            // 原样保留冲突标记，方便先存一半再继续
            for (int k = chunk.startLine - 1; k <= chunk.endLine - 1; ++k) {
                out.append(parsed.lines.at(k));
            }
            break;
        }

        ++chunkIndex;
        i = chunk.endLine; // endLine 是 1 基的最后一行，0 基的下一行正好等于它
    }

    return out.join(QLatin1Char('\n'));
}

bool isConflictCode(char indexStatus, char worktreeStatus)
{
    if (indexStatus == 'U' || worktreeStatus == 'U') {
        return true; // UU / AU / UA / DU / UD
    }
    if (indexStatus == 'A' && worktreeStatus == 'A') {
        return true; // 两边都新增
    }
    if (indexStatus == 'D' && worktreeStatus == 'D') {
        return true; // 两边都删除
    }
    return false;
}

}

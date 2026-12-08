/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "diffview.h"

#include <KColorScheme>
#include <KLocalizedString>

#include <QFontDatabase>
#include <QResizeEvent>
#include <QScrollBar>
#include <QTextDocument>

namespace
{
// 一次最多渲染这么多行，再多就截断——QPlainTextEdit 的文档模型撑不住几万行还能流畅
constexpr int MAX_PATCH_LINES = 20000;
}

DiffHighlighter::DiffHighlighter(QTextDocument *document)
    : QSyntaxHighlighter(document)
{
    const KColorScheme scheme(QPalette::Active, KColorScheme::View);

    // 不直接用 Positive/NegativeBackground：本机 Material You 配色里
    // NegativeBackground 接近白色，删除行几乎看不出底色。
    // 用「正/负文字色 + 半透明」自己调，深浅两套配色都成立。
    const auto tint = [](const QColor &color, int alpha) {
        QColor c = color;
        c.setAlpha(alpha);
        return c;
    };

    m_added.setBackground(tint(scheme.foreground(KColorScheme::PositiveText).color(), 54));
    m_removed.setBackground(tint(scheme.foreground(KColorScheme::NegativeText).color(), 54));
    m_hunk.setForeground(scheme.foreground(KColorScheme::LinkText));
    m_hunk.setFontWeight(QFont::Bold);
    m_header.setFontWeight(QFont::Bold);
    m_note.setForeground(scheme.foreground(KColorScheme::InactiveText));
    m_note.setFontItalic(true);
}

void DiffHighlighter::highlightBlock(const QString &text)
{
    if (text.isEmpty()) {
        return;
    }

    // 文件头必须先判，否则 "+++ b/x" 会被当成新增行
    if (text.startsWith(QLatin1String("+++")) || text.startsWith(QLatin1String("---"))) {
        setFormat(0, text.length(), m_header);
        return;
    }
    if (text.startsWith(QLatin1String("@@"))) {
        setFormat(0, text.length(), m_hunk);
        return;
    }
    if (text.startsWith(QLatin1String("\\"))) { // \ No newline at end of file
        setFormat(0, text.length(), m_note);
        return;
    }
    if (text.startsWith(QLatin1Char('+'))) {
        setFormat(0, text.length(), m_added);
        return;
    }
    if (text.startsWith(QLatin1Char('-'))) {
        setFormat(0, text.length(), m_removed);
    }
}

DiffView::DiffView(QWidget *parent)
    : QPlainTextEdit(parent)
    , m_highlighter(new DiffHighlighter(document()))
    , m_gutter(new DiffGutter(this, this))
{
    setReadOnly(true);
    setLineWrapMode(QPlainTextEdit::NoWrap);
    setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    setCenterOnScroll(false);

    QFont f = font();
    f.setPointSizeF(f.pointSizeF() * 0.95);
    setFont(f);

    connect(m_gutter, &DiffGutter::lineClicked, this, &DiffView::lineClicked);
    updateGutterGeometry();
}

void DiffView::updateGutterGeometry()
{
    const int width = m_gutter->sizeHint().width();
    // setViewportMargins 会触发 resizeEvent，若无条件调用就是无限递归。
    // 只有宽度真变了才设——这是 QPlainTextEdit 行号栏的经典陷阱。
    if (viewportMargins().left() != width) {
        setViewportMargins(width, 0, 0, 0);
    }
    m_gutter->setGeometry(0, 0, width, height());
}

void DiffView::resizeEvent(QResizeEvent *event)
{
    QPlainTextEdit::resizeEvent(event);
    updateGutterGeometry();
}

void DiffView::scrollContentsBy(int dx, int dy)
{
    QPlainTextEdit::scrollContentsBy(dx, dy);
    m_gutter->scroll(0, dy);
}

void DiffView::setCommentLines(const QSet<int> &lines)
{
    m_gutter->setCommentLines(lines);
}

int DiffView::firstVisibleBlockNumber() const
{
    return firstVisibleBlock().blockNumber();
}

QRectF DiffView::blockGeometry(int blockNumber) const
{
    if (blockNumber < 0 || blockNumber >= document()->blockCount()) {
        return {};
    }
    QTextBlock block = document()->findBlockByNumber(blockNumber);
    if (!block.isValid()) {
        return {};
    }
    return blockBoundingGeometry(block).translated(contentOffset());
}

int DiffView::documentBlockCount() const
{
    return document()->blockCount();
}

void DiffView::showMessage(const QString &message)
{
    setPlainText(message);
    m_gutter->m_mapDirty = true;
    m_gutter->update();
}

void DiffView::showPatch(const QString &fileName, const QString &patch)
{
    if (patch.isEmpty()) {
        setPlainText(i18n("GitHub 没有为这个文件提供 patch。\n\n"
                          "常见原因：二进制文件、改动太大（>300 个文件或单文件改动过多）、\n"
                          "或者只是重命名/权限变更。\n\n文件：%1",
                          fileName));
        return;
    }

    QString text = patch;
    const int newlineCount = text.count(QLatin1Char('\n'));
    if (newlineCount > MAX_PATCH_LINES) {
        const QStringList lines = text.split(QLatin1Char('\n'));
        text = lines.mid(0, MAX_PATCH_LINES).join(QLatin1Char('\n'));
        text += QLatin1Char('\n') + i18n("…（还有 %1 行未显示）", newlineCount - MAX_PATCH_LINES);
    }

    setPlainText(text);
    m_gutter->m_mapDirty = true;
    m_gutter->update();
    moveCursor(QTextCursor::Start);
    verticalScrollBar()->setValue(0);
}

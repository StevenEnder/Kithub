/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "diffgutter.h"
#include "diffview.h"

#include <QColor>
#include <QFontMetrics>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>

#include <QTextBlock>

#include <algorithm>

namespace
{
constexpr int GUTTER_MARGIN = 6;
constexpr int DOT_RADIUS = 3;
}

DiffGutter::DiffGutter(DiffView *editor, QWidget *parent)
    : QWidget(parent)
    , m_editor(editor)
{
    setObjectName(QStringLiteral("diffGutter"));
}

QSize DiffGutter::sizeHint() const
{
    const QFontMetrics fm(m_editor->font());
    const int digits = QString::number(qMax(1, m_editor->documentBlockCount())).size();
    return {fm.horizontalAdvance(QStringLiteral("0")) * (digits + 1) + GUTTER_MARGIN * 2 + DOT_RADIUS * 2,
            m_editor->height()};
}

void DiffGutter::setCommentLines(const QSet<int> &lines)
{
    m_commentLines = lines;
    update();
}

void DiffGutter::rebuildMap()
{
    m_lineMap.clear();

    int newLine = 0;
    QTextBlock block = m_editor->document()->firstBlock();
    while (block.isValid()) {
        const QString text = block.text();
        int mapped = 0;
        if (text.startsWith(QLatin1String("@@"))) {
            // 从 @@ -a,b +c,d @@ 里取 c（新文件起始行）
            const int plus = text.indexOf(QLatin1Char('+'));
            if (plus >= 0) {
                const QString number = text.mid(plus + 1).split(QLatin1Char(',')).first();
                bool ok = false;
                newLine = number.toInt(&ok);
                if (!ok) {
                    newLine = 1;
                }
            }
            mapped = newLine;
        } else if (text.startsWith(QLatin1String("+++")) || text.startsWith(QLatin1String("---"))
                   || text.startsWith(QLatin1String("diff ")) || text.startsWith(QLatin1String("index "))) {
            mapped = 0; // 文件头，无对应行号
        } else if (text.startsWith(QLatin1Char('-'))) {
            mapped = 0; // 删除行在新文件里不存在
        } else {
            mapped = newLine > 0 ? newLine : 0;
            if (newLine > 0) {
                ++newLine;
            }
        }
        m_lineMap.append(mapped);
        block = block.next();
    }
    m_mapDirty = false;
}

int DiffGutter::newLineForBlock(int blockNumber) const
{
    if (blockNumber < 0 || blockNumber >= m_lineMap.size()) {
        return 0;
    }
    return m_lineMap.at(blockNumber);
}

void DiffGutter::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)
    if (m_mapDirty) {
        rebuildMap();
    }

    QPainter painter(this);
    painter.setFont(m_editor->font());

    const QColor fg = palette().color(QPalette::Inactive, QPalette::WindowText);
    const QColor marker = palette().color(QPalette::Active, QPalette::Highlight);
    const QFontMetrics fm(font());

    for (int blockNumber = m_editor->firstVisibleBlockNumber();
         blockNumber < m_editor->documentBlockCount(); ++blockNumber) {
        const QRectF geo = m_editor->blockGeometry(blockNumber);
        if (geo.isEmpty()) {
            continue;
        }
        if (geo.top() > rect().bottom()) {
            break;
        }
        if (geo.bottom() >= rect().top()) {
            const int newLine = (blockNumber >= 0 && blockNumber < m_lineMap.size())
                ? m_lineMap.at(blockNumber) : 0;
            if (newLine > 0) {
                const int y = qRound(geo.top());
                painter.setPen(fg);
                painter.drawText(0, y, width() - DOT_RADIUS * 2 - GUTTER_MARGIN, fm.height(),
                                 Qt::AlignRight | Qt::AlignTop, QString::number(newLine));

                if (m_commentLines.contains(newLine)) {
                    painter.setPen(Qt::NoPen);
                    painter.setBrush(marker);
                    painter.drawEllipse(QPointF(width() - DOT_RADIUS - 2, y + fm.height() / 2.0),
                                        DOT_RADIUS, DOT_RADIUS);
                }
            }
        }
    }
}

void DiffGutter::mousePressEvent(QMouseEvent *event)
{
    if (m_mapDirty) {
        rebuildMap();
    }

    const qreal y = event->position().y();
    for (int blockNumber = m_editor->firstVisibleBlockNumber();
         blockNumber < m_editor->documentBlockCount(); ++blockNumber) {
        const QRectF geo = m_editor->blockGeometry(blockNumber);
        if (geo.isEmpty()) {
            continue;
        }
        if (geo.top() > y) {
            break;
        }
        if (y <= geo.bottom()) {
            const int newLine = (blockNumber >= 0 && blockNumber < m_lineMap.size())
                ? m_lineMap.at(blockNumber) : 0;
            if (newLine > 0) {
                Q_EMIT lineClicked(newLine);
            }
            return;
        }
    }
}

/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "languagebar.h"

#include <QColor>
#include <QFontMetrics>
#include <QPainter>
#include <QPalette>

#include <algorithm>

namespace
{
// GitHub 官方 linguist 语言色。只列常见的，其余走哈希兜底。
struct NamedColor { const char *name; const char *hex; };
constexpr NamedColor KNOWN_COLORS[] = {
    {"C++",        "#f34b7d"},
    {"C",          "#555555"},
    {"C#",         "#178600"},
    {"Python",     "#3572A5"},
    {"JavaScript", "#f1e05a"},
    {"TypeScript", "#3178c6"},
    {"Java",       "#b07219"},
    {"Go",         "#00ADD8"},
    {"Rust",       "#dea584"},
    {"Ruby",       "#701516"},
    {"PHP",        "#4F5D95"},
    {"Swift",      "#F05138"},
    {"Kotlin",     "#A97BFF"},
    {"QML",        "#44a51c"},
    {"CMake",      "#DA3434"},
    {"Shell",      "#89e051"},
    {"HTML",       "#e34c26"},
    {"CSS",        "#563d7c"},
    {"Markdown",   "#083fa1"},
    {"Lua",        "#000080"},
    {"R",          "#198CE7"},
    {"Objective-C","#438eff"},
    {"Dart",       "#00B4AB"},
    {"YAML",       "#cb171e"},
    {"JSON",       "#292929"},
    {"XML",        "#0060ac"},
    {"SQL",        "#e38c00"},
    {"Dockerfile", "#384d54"},
    {"Makefile",   "#427819"},
    {" Vim Script","#199f4b"},
};

constexpr int BAR_HEIGHT = 10;
constexpr int LEGEND_GAP = 12;
constexpr int SWATCH_SIZE = 9;
}

LanguageBar::LanguageBar(QWidget *parent)
    : QWidget(parent)
{
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
}

QString LanguageBar::colorFor(const QString &language)
{
    for (const auto &entry : KNOWN_COLORS) {
        if (language.compare(QLatin1String(entry.name), Qt::CaseInsensitive) == 0) {
            return QString::fromLatin1(entry.hex);
        }
    }
    // 未知语言：用稳定哈希取色相，避免每次刷新颜色跳变
    quint32 hash = 2166136261U;
    for (char ch : language.toUtf8()) {
        hash ^= static_cast<quint32>(static_cast<unsigned char>(ch));
        hash *= 16777619U;
    }
    const int hue = static_cast<int>(hash % 360);
    return QString::fromLatin1("#%1").arg(
        QColor::fromHsv(hue, 150, 190).rgb(), 6, 16, QLatin1Char('0'));
}

void LanguageBar::setLanguages(const QJsonObject &languages)
{
    m_slices.clear();
    m_total = 0;

    for (auto it = languages.constBegin(); it != languages.constEnd(); ++it) {
        const qint64 bytes = static_cast<qint64>(it.value().toDouble());
        if (bytes > 0) {
            m_slices.append({it.key(), bytes, 0.0, colorFor(it.key())});
            m_total += bytes;
        }
    }

    // 按字节数降序，跟网页版一致：占比大的在前
    std::sort(m_slices.begin(), m_slices.end(), [](const Slice &a, const Slice &b) {
        return a.bytes > b.bytes;
    });
    for (auto &slice : m_slices) {
        slice.ratio = m_total > 0 ? double(slice.bytes) / double(m_total) : 0.0;
    }

    updateGeometry();
    update();
}

bool LanguageBar::isEmpty() const
{
    return m_slices.isEmpty();
}

QSize LanguageBar::sizeHint() const
{
    if (isEmpty()) {
        return {100, 0};
    }
    const int rows = (m_slices.size() + 3) / 4; // 一行最多 4 个图例项
    return {100, BAR_HEIGHT + LEGEND_GAP + rows * 20};
}

void LanguageBar::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)
    if (isEmpty()) {
        return;
    }

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    // ---- 堆叠条 ----
    const QRect barRect = QRect(0, 0, width(), BAR_HEIGHT);
    int x = barRect.left();
    for (int i = 0; i < m_slices.size(); ++i) {
        const auto &slice = m_slices.at(i);
        const int sliceWidth = (i == m_slices.size() - 1)
            ? barRect.right() - x + 1                     // 最后一段吃掉取整误差
            : int(double(barRect.width()) * slice.ratio);
        if (sliceWidth <= 0) {
            continue;
        }
        painter.fillRect(QRect(x, barRect.top(), sliceWidth, BAR_HEIGHT),
                         QColor(slice.color));
        x += sliceWidth;
    }

    // ---- 图例 ----
    const QColor textColor = palette().color(QPalette::WindowText);
    painter.setPen(textColor);
    QFontMetrics fm(font());

    int lx = 0;
    int ly = BAR_HEIGHT + LEGEND_GAP + fm.ascent();
    const int rowHeight = 20;
    for (const auto &slice : m_slices) {
        const QString label = QStringLiteral("%1  %2%")
            .arg(slice.name)
            .arg(slice.ratio * 100.0, 0, 'f', 1);
        const int itemWidth = SWATCH_SIZE + 5 + fm.horizontalAdvance(label);

        if (lx > 0 && lx + itemWidth > width()) {
            lx = 0;
            ly += rowHeight;
        }

        painter.fillRect(QRect(lx, ly - fm.ascent() + 1, SWATCH_SIZE, SWATCH_SIZE),
                         QColor(slice.color));
        painter.drawText(lx + SWATCH_SIZE + 5, ly, label);
        lx += itemWidth + 18;
    }
}

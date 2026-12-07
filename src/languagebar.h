/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <QWidget>

#include <QJsonObject>
#include <QMap>
#include <QString>

/**
 * 仓库语言构成条：一条按比例分段-color 的横条 + 下方图例。
 * 对应网页版 GitHub 仓库首页那条彩色语言条。
 *
 * 颜色用 GitHub 官方语言色（固定色值，跟主题明暗无关），
 * 未知语言用哈希挑一个色相，保证同一语言每次颜色一致。
 * 文字色走 QPalette::WindowText，所以深浅主题都可读。
 */
class LanguageBar : public QWidget
{
    Q_OBJECT

public:
    explicit LanguageBar(QWidget *parent = nullptr);

    /** 从 /repos/{o}/{r}/languages 的 JSON 载入（key=语言名，value=字节数） */
    void setLanguages(const QJsonObject &languages);

    /** 目前有没有可显示的数据 */
    bool isEmpty() const;

    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    struct Slice {
        QString name;
        qint64 bytes = 0;
        double ratio = 0.0;
        QString color;
    };

    QList<Slice> m_slices;
    qint64 m_total = 0;

    static QString colorFor(const QString &language);
};

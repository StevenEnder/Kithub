/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <QDialog>
#include <QString>

class QLabel;
class QPlainTextEdit;
class QPushButton;

/**
 * 通用评论编写对话框：发新评论、回复已有评论共用。
 *
 * 只负责收集文字；真正的 POST 由调用方做，因为不同端点的 URL 和参数差别很大。
 * 确认框在发送前弹出——这是 v0.6 立下的写操作安全约定。
 */
class CommentComposeDialog : public QDialog
{
    Q_OBJECT

public:
    /** context 显示在标题下，例如 "回复 hit-lab 在 src/blockreader.cpp:44 的评论" */
    explicit CommentComposeDialog(const QString &context, QWidget *parent = nullptr);

    QString text() const;

private Q_SLOTS:
    void onTextChanged();
    void acceptIfValid();

private:
    QPlainTextEdit *m_editor = nullptr;
    QPushButton *m_sendButton = nullptr;
    QLabel *m_counter = nullptr;
};

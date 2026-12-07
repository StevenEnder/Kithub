/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "commentcomposedialog.h"

#include <KLocalizedString>

#include <QDialogButtonBox>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

CommentComposeDialog::CommentComposeDialog(const QString &context, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(i18nc("@title:window", "写评论"));
    setMinimumSize(520, 320);

    auto *layout = new QVBoxLayout(this);

    if (!context.isEmpty()) {
        auto *contextLabel = new QLabel(context, this);
        contextLabel->setWordWrap(true);
        layout->addWidget(contextLabel);
    }

    auto *hint = new QLabel(i18n("支持 Markdown。第一行可作为摘要。"), this);
    hint->setEnabled(false);
    layout->addWidget(hint);

    m_editor = new QPlainTextEdit(this);
    m_editor->setPlaceholderText(i18n("写下你的评论…"));
    layout->addWidget(m_editor, 1);

    m_counter = new QLabel(this);
    layout->addWidget(m_counter);

    auto *buttons = new QDialogButtonBox(this);
    m_sendButton = buttons->addButton(i18n("发表评论"), QDialogButtonBox::AcceptRole);
    buttons->addButton(QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, this, &CommentComposeDialog::acceptIfValid);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_editor, &QPlainTextEdit::textChanged, this, &CommentComposeDialog::onTextChanged);
    layout->addWidget(buttons);

    onTextChanged();
}

QString CommentComposeDialog::text() const
{
    return m_editor->toPlainText().trimmed();
}

void CommentComposeDialog::onTextChanged()
{
    const int chars = text().size();
    m_counter->setText(i18n("%1 字", chars));
    m_sendButton->setEnabled(chars > 0);
}

void CommentComposeDialog::acceptIfValid()
{
    if (!text().isEmpty()) {
        accept();
    }
}

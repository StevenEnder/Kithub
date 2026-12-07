/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "repoeditdialog.h"

#include "githubclient.h"

#include <KLocalizedString>
#include <KMessageBox>

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QJsonArray>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

RepoEditDialog::RepoEditDialog(GitHubClient *client, const QString &repo, QWidget *parent)
    : QDialog(parent)
    , m_client(client)
    , m_repo(repo)
{
    setWindowTitle(i18nc("@title:window", "编辑仓库设置 — %1", repo));
    setMinimumWidth(480);

    auto *layout = new QVBoxLayout(this);

    auto *form = new QFormLayout;

    m_description = new QPlainTextEdit(this);
    m_description->setPlaceholderText(i18n("仓库描述"));
    m_description->setMaximumHeight(80);
    form->addRow(i18n("描述："), m_description);

    m_homepage = new QLineEdit(this);
    m_homepage->setPlaceholderText(i18n("https://example.org"));
    form->addRow(i18n("主页："), m_homepage);

    m_topics = new QLineEdit(this);
    m_topics->setPlaceholderText(i18n("用逗号分隔，例如 c++, lidar, cmake"));
    form->addRow(i18n("话题："), m_topics);

    m_defaultBranch = new QLineEdit(this);
    m_defaultBranch->setPlaceholderText(i18n("main"));
    form->addRow(i18n("默认分支："), m_defaultBranch);

    m_private = new QCheckBox(i18n("私有仓库"), this);
    form->addRow(QString(), m_private);

    m_hasIssues = new QCheckBox(i18n("启用 Issues"), this);
    form->addRow(QString(), m_hasIssues);

    m_hasWiki = new QCheckBox(i18n("启用 Wiki"), this);
    form->addRow(QString(), m_hasWiki);

    layout->addLayout(form);

    auto *buttons = new QDialogButtonBox(this);
    m_saveButton = buttons->addButton(i18n("保存修改"), QDialogButtonBox::AcceptRole);
    auto *cancelButton = buttons->addButton(QDialogButtonBox::Cancel);
    connect(m_saveButton, &QPushButton::clicked, this, &RepoEditDialog::save);
    connect(cancelButton, &QPushButton::clicked, this, &QDialog::reject);
    layout->addWidget(buttons);

    load();
}

void RepoEditDialog::load()
{
    setBusy(true);
    m_client->get(QStringLiteral("/repos/%1").arg(m_repo),
                  [this](const QJsonDocument &doc, const QString &error) {
                      if (error.isEmpty() && doc.isObject()) {
                          m_original = doc.object();
                          m_description->setPlainText(m_original.value(QStringLiteral("description")).toString());
                          m_homepage->setText(m_original.value(QStringLiteral("homepage")).toString());
                          m_defaultBranch->setText(m_original.value(QStringLiteral("default_branch")).toString());
                          m_private->setChecked(m_original.value(QStringLiteral("private")).toBool());
                          m_hasIssues->setChecked(m_original.value(QStringLiteral("has_issues")).toBool(true));
                          m_hasWiki->setChecked(m_original.value(QStringLiteral("has_wiki")).toBool(true));
                      } else {
                          KMessageBox::error(this, error.isEmpty() ? i18n("仓库信息为空") : error,
                                             i18n("读取失败"));
                      }

                      // topics 单独一个端点，失败不影响其它字段
                      m_client->get(QStringLiteral("/repos/%1/topics").arg(m_repo),
                                    [this](const QJsonDocument &topicsDoc, const QString &topicsError) {
                                        if (topicsError.isEmpty() && topicsDoc.isObject()) {
                                            const QJsonArray names = topicsDoc.object()
                                                                         .value(QStringLiteral("names")).toArray();
                                            for (const auto &name : names) {
                                                m_originalTopics.append(name.toString());
                                            }
                                            m_topics->setText(m_originalTopics.join(QLatin1String(", ")));
                                        }
                                        setBusy(false);
                                    });
                  });
}

void RepoEditDialog::setBusy(bool busy)
{
    m_busy = busy;
    m_saveButton->setEnabled(!busy);
}

void RepoEditDialog::save()
{
    if (m_busy) {
        return;
    }

    // 只收集真正改过的字段——最小化写入面，也避免误覆盖远端并发修改
    QJsonObject patch;
    QStringList changes;

    const QString description = m_description->toPlainText().trimmed();
    const QString oldDescription = m_original.value(QStringLiteral("description")).toString();
    if (description != oldDescription) {
        patch.insert(QStringLiteral("description"), description);
        changes.append(i18n("描述：%1 → %2", oldDescription.isEmpty() ? i18n("（空）") : oldDescription,
                            description.isEmpty() ? i18n("（空）") : description));
    }

    const QString homepage = m_homepage->text().trimmed();
    const QString oldHomepage = m_original.value(QStringLiteral("homepage")).toString();
    if (homepage != oldHomepage) {
        patch.insert(QStringLiteral("homepage"), homepage);
        changes.append(i18n("主页：%1 → %2", oldHomepage.isEmpty() ? i18n("（空）") : oldHomepage,
                            homepage.isEmpty() ? i18n("（空）") : homepage));
    }

    const QString branch = m_defaultBranch->text().trimmed();
    const QString oldBranch = m_original.value(QStringLiteral("default_branch")).toString();
    if (branch != oldBranch && !branch.isEmpty()) {
        patch.insert(QStringLiteral("default_branch"), branch);
        changes.append(i18n("默认分支：%1 → %2", oldBranch, branch));
    }

    if (m_private->isChecked() != m_original.value(QStringLiteral("private")).toBool()) {
        const bool newValue = m_private->isChecked();
        patch.insert(QStringLiteral("private"), newValue);
        changes.append(i18n("私有仓库：%1 → %2",
                            m_original.value(QStringLiteral("private")).toBool() ? i18n("是") : i18n("否"),
                            newValue ? i18n("是") : i18n("否")));
    }

    if (m_hasIssues->isChecked() != m_original.value(QStringLiteral("has_issues")).toBool(true)) {
        patch.insert(QStringLiteral("has_issues"), m_hasIssues->isChecked());
        changes.append(i18n("Issues：%1 → %2",
                            m_original.value(QStringLiteral("has_issues")).toBool(true) ? i18n("开") : i18n("关"),
                            m_hasIssues->isChecked() ? i18n("开") : i18n("关")));
    }

    if (m_hasWiki->isChecked() != m_original.value(QStringLiteral("has_wiki")).toBool(true)) {
        patch.insert(QStringLiteral("has_wiki"), m_hasWiki->isChecked());
        changes.append(i18n("Wiki：%1 → %2",
                            m_original.value(QStringLiteral("has_wiki")).toBool(true) ? i18n("开") : i18n("关"),
                            m_hasWiki->isChecked() ? i18n("开") : i18n("关")));
    }

    // topics：逗号分隔 → 数组，跟原值比
    QStringList topics;
    for (const QString &part : m_topics->text().split(QLatin1Char(','), Qt::SkipEmptyParts)) {
        const QString topic = part.trimmed();
        if (!topic.isEmpty()) {
            topics.append(topic);
        }
    }
    const bool topicsChanged = topics != m_originalTopics;

    if (patch.isEmpty() && !topicsChanged) {
        KMessageBox::information(this, i18n("没有改动任何字段。"));
        return;
    }

    QString message = i18n("即将修改远端仓库 <b>%1</b>，以下字段会被写入：", m_repo) + QStringLiteral("<ul>");
    for (const QString &change : changes) {
        message += QStringLiteral("<li>") + change.toHtmlEscaped() + QStringLiteral("</li>");
    }
    if (topicsChanged) {
        message += QStringLiteral("<li>") + i18n("话题：%1 → %2",
                    m_originalTopics.isEmpty() ? i18n("（空）") : m_originalTopics.join(QLatin1String(", ")),
                    topics.isEmpty() ? i18n("（空）") : topics.join(QLatin1String(", "))).toHtmlEscaped()
            + QStringLiteral("</li>");
    }
    message += QStringLiteral("</ul>");
    if (m_private->isChecked() != m_original.value(QStringLiteral("private")).toBool()) {
        message += i18n("<p><b>注意：这会改变仓库的公开/私有状态，请确认你确实要这么做。</b></p>");
    }

    if (KMessageBox::questionTwoActions(this, message, i18n("确认修改仓库"),
                                        KGuiItem(i18n("确认保存")), KGuiItem(i18n("取消")))
        != KMessageBox::PrimaryAction) {
        return;
    }

    setBusy(true);

    const auto finish = [this](const QString &error) {
        setBusy(false);
        if (error.isEmpty()) {
            KMessageBox::information(this, i18n("仓库设置已保存。"));
            accept();
        } else {
            KMessageBox::error(this, error, i18n("保存失败"));
        }
    };

    // 先 PATCH 基本字段，再 PUT topics（两处端点不同）
    auto putTopics = [this, topics, finish]() {
        if (topics == m_originalTopics) {
            finish({});
            return;
        }
        QJsonArray names;
        for (const QString &topic : topics) {
            names.append(topic);
        }
        m_client->put(QStringLiteral("/repos/%1/topics").arg(m_repo),
                      QJsonObject{{QStringLiteral("names"), names}},
                      [finish](const QJsonDocument &, const QString &error) { finish(error); });
    };

    if (patch.isEmpty()) {
        putTopics();
        return;
    }

    m_client->patch(QStringLiteral("/repos/%1").arg(m_repo), patch,
                    [this, putTopics, finish](const QJsonDocument &doc, const QString &error) {
                        if (!error.isEmpty()) {
                            finish(error);
                            return;
                        }
                        m_original = doc.object(); // 成功后刷新基准值
                        putTopics();
                    });
}

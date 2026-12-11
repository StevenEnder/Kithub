/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "settingswindow.h"

#include "appconfig.h"
#include "githubclient.h"

#include <KActionCollection>
#include <KLocalizedString>
#include <KMessageBox>
#include <KStandardAction>

#include <QAction>
#include <QCheckBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QPointer>
#include <QStatusBar>
#include <QTabWidget>
#include <QVBoxLayout>

SettingsWindow::SettingsWindow(GitHubClient *client, const QString &repo, QWidget *parent)
    : KXmlGuiWindow(parent)
    , m_client(client)
    , m_repo(repo)
{
    buildUi();
    setupActions();

    setWindowTitle(i18n("设置 — %1", repo));
    setWindowIcon(QIcon::fromTheme(QStringLiteral("configure")));
    setupGUI(Default, QStringLiteral("settingsui.rc"));
    resize(740, 620);

    reload();
}

void SettingsWindow::buildUi()
{
    auto *tabs = new QTabWidget(this);

    // ---- 仓库设置 ----
    auto *repoPane = new QWidget(tabs);
    auto *repoLayout = new QVBoxLayout(repoPane);

    auto *group = new QGroupBox(i18n("仓库信息"), repoPane);
    auto *form = new QFormLayout(group);

    m_description = new QPlainTextEdit(group);
    m_description->setMaximumHeight(90);
    form->addRow(i18n("描述："), m_description);

    m_homepage = new QLineEdit(group);
    form->addRow(i18n("主页："), m_homepage);

    m_topics = new QLineEdit(group);
    m_topics->setPlaceholderText(i18n("用逗号分隔，例如 kde, cpp, github"));
    form->addRow(i18n("话题："), m_topics);

    m_defaultBranch = new QLineEdit(group);
    form->addRow(i18n("默认分支："), m_defaultBranch);

    repoLayout->addWidget(group);

    auto *flags = new QGroupBox(i18n("功能开关"), repoPane);
    auto *flagLayout = new QVBoxLayout(flags);
    m_private = new QCheckBox(i18n("私有仓库"), flags);
    m_hasIssues = new QCheckBox(i18n("启用 Issues"), flags);
    m_hasWiki = new QCheckBox(i18n("启用 Wiki"), flags);
    flagLayout->addWidget(m_private);
    flagLayout->addWidget(m_hasIssues);
    flagLayout->addWidget(m_hasWiki);
    repoLayout->addWidget(flags);

    auto *saveButton = new QPushButton(QIcon::fromTheme(QStringLiteral("document-save")),
                                       i18n("保存仓库设置"), repoPane);
    connect(saveButton, &QPushButton::clicked, this, &SettingsWindow::saveRepository);
    repoLayout->addWidget(saveButton);

    m_status = new QLabel(repoPane);
    m_status->setWordWrap(true);
    repoLayout->addWidget(m_status);
    repoLayout->addStretch(1);
    tabs->addTab(repoPane, i18n("仓库设置"));

    // ---- 应用设置 ----
    auto *appPane = new QWidget(tabs);
    auto *appLayout = new QVBoxLayout(appPane);
    auto *appGroup = new QGroupBox(i18n("应用偏好"), appPane);
    auto *appForm = new QFormLayout(appGroup);

    m_systemNotifications = new QCheckBox(i18n("显示系统通知（新通知与写操作结果）"), appGroup);
    m_systemNotifications->setChecked(true);
    connect(m_systemNotifications, &QCheckBox::toggled, this, [](bool checked) {
        AppConfig::self()->setSystemNotifications(checked);
        AppConfig::self()->save();
    });
    appForm->addRow(m_systemNotifications);
    appLayout->addWidget(appGroup);

    auto *recentGroup = new QGroupBox(i18n("最近仓库"), appPane);
    auto *recentLayout = new QVBoxLayout(recentGroup);
    recentLayout->addWidget(new QLabel(i18n("欢迎页显示的最近仓库列表保存在本地配置文件中。"), recentGroup));
    auto *clearButton = new QPushButton(QIcon::fromTheme(QStringLiteral("edit-clear")),
                                        i18n("清空最近仓库列表"), recentGroup);
    connect(clearButton, &QPushButton::clicked, this, &SettingsWindow::clearRecents);
    recentLayout->addWidget(clearButton);
    appLayout->addWidget(recentGroup);
    appLayout->addStretch(1);
    tabs->addTab(appPane, i18n("应用设置"));

    setCentralWidget(tabs);
}

void SettingsWindow::setupActions()
{
    auto *reloadAction = actionCollection()->addAction(QStringLiteral("reload"), this, &SettingsWindow::reload);
    reloadAction->setText(i18n("刷新"));
    reloadAction->setIcon(QIcon::fromTheme(QStringLiteral("view-refresh")));
    actionCollection()->setDefaultShortcut(reloadAction, QKeySequence::Refresh);
    KStandardAction::close(this, &QWidget::close, actionCollection());
}

void SettingsWindow::reload()
{
    m_status->setText(i18n("读取仓库设置…"));
    m_systemNotifications->setChecked(AppConfig::self()->systemNotifications());

    QPointer<SettingsWindow> guard(this);
    m_client->get(QStringLiteral("/repos/%1").arg(m_repo),
                  [this, guard](const QJsonDocument &doc, const QString &error) {
                      if (!guard) return;
                      if (!error.isEmpty() || !doc.isObject()) {
                          m_status->setText(i18n("读取失败：%1", error));
                          return;
                      }
                      m_original = doc.object();
                      m_description->setPlainText(m_original.value(QStringLiteral("description")).toString());
                      m_homepage->setText(m_original.value(QStringLiteral("homepage")).toString());

                      QStringList topics;
                      for (const auto &value : m_original.value(QStringLiteral("topics")).toArray()) {
                          topics.append(value.toString());
                      }
                      m_topics->setText(topics.join(QLatin1String(", ")));
                      m_defaultBranch->setText(m_original.value(QStringLiteral("default_branch")).toString());
                      m_private->setChecked(m_original.value(QStringLiteral("private")).toBool());
                      m_hasIssues->setChecked(m_original.value(QStringLiteral("has_issues")).toBool(true));
                      m_hasWiki->setChecked(m_original.value(QStringLiteral("has_wiki")).toBool(true));
                      m_status->setText(i18n("已读取 %1 的设置。只提交改动过的字段。", m_repo));
                  });
}

void SettingsWindow::saveRepository()
{
    if (!m_client->hasToken()) {
        KMessageBox::information(this, i18n("修改仓库设置需要访问令牌。"));
        return;
    }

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
    if (homepage != m_original.value(QStringLiteral("homepage")).toString()) {
        patch.insert(QStringLiteral("homepage"), homepage);
        changes.append(i18n("主页：%1 → %2", m_original.value(QStringLiteral("homepage")).toString(), homepage));
    }

    QStringList topics;
    for (const QString &part : m_topics->text().split(QLatin1Char(','), Qt::SkipEmptyParts)) {
        const QString topic = part.trimmed();
        if (!topic.isEmpty()) topics.append(topic);
    }
    QStringList oldTopics;
    for (const auto &value : m_original.value(QStringLiteral("topics")).toArray()) {
        oldTopics.append(value.toString());
    }
    if (topics != oldTopics) {
        QJsonArray arr;
        for (const QString &topic : topics) arr.append(topic);
        patch.insert(QStringLiteral("topics"), arr);
        changes.append(i18n("话题：%1 → %2", oldTopics.join(QLatin1String(", ")), topics.join(QLatin1String(", "))));
    }

    const QString branch = m_defaultBranch->text().trimmed();
    if (!branch.isEmpty() && branch != m_original.value(QStringLiteral("default_branch")).toString()) {
        patch.insert(QStringLiteral("default_branch"), branch);
        changes.append(i18n("默认分支：%1 → %2",
                            m_original.value(QStringLiteral("default_branch")).toString(), branch));
    }

    if (m_private->isChecked() != m_original.value(QStringLiteral("private")).toBool()) {
        patch.insert(QStringLiteral("private"), m_private->isChecked());
        changes.append(i18n("私有：%1 → %2",
                            m_original.value(QStringLiteral("private")).toBool() ? i18n("是") : i18n("否"),
                            m_private->isChecked() ? i18n("是") : i18n("否")));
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

    if (patch.isEmpty()) {
        m_status->setText(i18n("没有改动，无需提交。"));
        return;
    }

    QString message = i18n("即将修改 <b>%1</b> 的设置，这会真实改动远端仓库：<ul>", m_repo);
    for (const QString &change : changes) {
        message += QStringLiteral("<li>") + change.toHtmlEscaped() + QStringLiteral("</li>");
    }
    message += QStringLiteral("</ul>");
    if (KMessageBox::questionTwoActions(this, message, i18n("确认修改仓库设置"),
                                        KGuiItem(i18n("确认修改")), KGuiItem(i18n("取消")))
        != KMessageBox::PrimaryAction) {
        return;
    }

    QPointer<SettingsWindow> guard(this);
    m_client->patch(QStringLiteral("/repos/%1").arg(m_repo), patch,
                    [this, guard](const QJsonDocument &doc, const QString &error) {
                        if (!guard) return;
                        if (error.isEmpty()) {
                            if (doc.isObject()) m_original = doc.object();
                            m_status->setText(i18n("设置已保存。"));
                            statusBar()->showMessage(i18n("设置已保存"), 5000);
                        } else {
                            KMessageBox::error(this, error, i18n("保存失败"));
                        }
                    });
}

void SettingsWindow::clearRecents()
{
    if (KMessageBox::questionTwoActions(this, i18n("确定清空最近仓库列表吗？这只是本地记录。"),
                                        i18n("清空最近仓库"), KGuiItem(i18n("清空")), KGuiItem(i18n("取消")))
        != KMessageBox::PrimaryAction) {
        return;
    }
    AppConfig::self()->setRecentRepos(QStringList());
    AppConfig::self()->save();
    statusBar()->showMessage(i18n("最近仓库列表已清空"), 4000);
}

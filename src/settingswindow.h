/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <KXmlGuiWindow>

#include <QJsonObject>
#include <QString>

class GitHubClient;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QTabWidget;

/**
 * 设置页面：两个标签。
 *  - 仓库设置：描述 / 主页 / 话题 / 默认分支 / 可见性 / Issues·Wiki 开关，
 *    PATCH /repos/{o}/{r}，只提交改过的字段，逐项确认。
 *  - 应用设置：系统通知开关、最近仓库清理（本地）。
 */
class SettingsWindow : public KXmlGuiWindow
{
    Q_OBJECT

public:
    SettingsWindow(GitHubClient *client, const QString &repo, QWidget *parent = nullptr);

private Q_SLOTS:
    void reload();
    void saveRepository();
    void clearRecents();

private:
    void buildUi();
    void setupActions();

    GitHubClient *m_client;
    QString m_repo;
    QJsonObject m_original;

    QPlainTextEdit *m_description = nullptr;
    QLineEdit *m_homepage = nullptr;
    QLineEdit *m_topics = nullptr;
    QLineEdit *m_defaultBranch = nullptr;
    QCheckBox *m_private = nullptr;
    QCheckBox *m_hasIssues = nullptr;
    QCheckBox *m_hasWiki = nullptr;
    QCheckBox *m_systemNotifications = nullptr;
    QLabel *m_status = nullptr;
};

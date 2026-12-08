/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <QDialog>
#include <QJsonObject>
#include <QString>

class GitHubClient;
class QCheckBox;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;

/**
 * 仓库元数据编辑对话框：对应网页版 Settings 里的描述 / 主页 / 话题 / 默认分支 / 功能开关。
 *
 * 写操作安全约定：
 * - 打开时先把当前值读回来，只提交真正改过的字段（最小化写入面）；
 * - 点保存后弹确认框，逐条列出「字段：旧值 → 新值」；
 * - 确认后才发 PATCH / PUT；私有仓库切换这种高危项单独强调。
 */
class RepoEditDialog : public QDialog
{
    Q_OBJECT

public:
    explicit RepoEditDialog(GitHubClient *client, const QString &repo, QWidget *parent = nullptr);

private Q_SLOTS:
    void save();

private:
    void load();
    void setBusy(bool busy);

    GitHubClient *m_client;
    QString m_repo;

    // 打开时读回的原始值，用来算 diff
    QJsonObject m_original;
    QStringList m_originalTopics;

    QPlainTextEdit *m_description = nullptr;
    QLineEdit *m_homepage = nullptr;
    QLineEdit *m_topics = nullptr;
    QLineEdit *m_defaultBranch = nullptr;
    QCheckBox *m_private = nullptr;
    QCheckBox *m_hasIssues = nullptr;
    QCheckBox *m_hasWiki = nullptr;

    QPushButton *m_saveButton = nullptr;
    bool m_busy = false;
};

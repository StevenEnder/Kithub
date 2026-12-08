/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <KXmlGuiWindow>

#include <QJsonArray>
#include <QString>

class GitHubClient;
class DiffView;
class QLabel;
class QLineEdit;
class QTreeWidget;
class QTreeWidgetItem;

/**
 * 远端提交历史：GET /repos/{o}/{r}/commits 列出提交，选中后看该提交的 patch。
 *
 * 和本地 HistoryWindow（git log）的区别：这里看的是 GitHub 上的仓库，
 * 不需要本地 clone，未登录也能看公开仓库。
 * 两栏布局沿用本地历史窗口——左边扫列表，右边看 diff，用户不用重新学。
 */
class GitHubCommitsWindow : public KXmlGuiWindow
{
    Q_OBJECT

public:
    GitHubCommitsWindow(GitHubClient *client, const QString &repo, QWidget *parent = nullptr);

private Q_SLOTS:
    void reload();
    void onSelectionChanged();
    void copyHash();
    void openCommitInBrowser();

private:
    void buildUi();
    void setupActions();

    GitHubClient *m_client;
    QString m_repo;
    QString m_currentSha;
    QString m_currentHtmlUrl;

    QTreeWidget *m_table = nullptr;
    QLineEdit *m_filter = nullptr;
    DiffView *m_patch = nullptr;
    QLabel *m_summary = nullptr;
};

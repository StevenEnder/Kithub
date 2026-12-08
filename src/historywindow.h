/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <KXmlGuiWindow>

#include <QString>

#include "graphmodel.h"

class GraphDelegate;
class GitHubClient;
class GitRunner;
class DiffView;
class QTreeWidget;

/**
 * 提交历史：上面一张表（哈希 / 标题 / 作者 / 日期 / 分支引用），下面是该提交的 patch。
 *
 * 不用 `--graph` 的字符画：在表格里反而更难扫。
 * 受影响的分支用 `%d` 显示在「引用」列，够日常判断「这个 commit 在哪条分支上」。
 */
class HistoryWindow : public KXmlGuiWindow
{
    Q_OBJECT

public:
    HistoryWindow(GitHubClient *client, const QString &repoPath, QWidget *parent = nullptr);

private Q_SLOTS:
    void reload();
    void onSelectionChanged();
    void copyHash();
    void copySubject();
    void openRepoDirectory();

private:
    void buildUi();
    void setupActions();

    GitHubClient *m_client;
    GitRunner *m_git;
    QString m_repoPath;
    QString m_currentHash;

    QTreeWidget *m_table = nullptr;
    GraphDelegate *m_graphDelegate = nullptr;
    QVector<GraphModel::Node> m_graphNodes;
    DiffView *m_patch = nullptr;
};

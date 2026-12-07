/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <KXmlGuiWindow>

#include <QSet>
#include <QString>
#include <QVector>

class GitHubClient;
class GitRunner;
class DiffView;
class QLabel;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;
class QAction;

/**
 * 本地仓库窗口：把「看仓库」升级成「干活仓库」。
 *
 * 左侧分支列表，中间改动文件（勾选=已暂存），右侧 diff，底部提交框。
 * 所有 git 调用都走 GitRunner（异步、串行、禁交互）。
 */
class LocalRepoWindow : public KXmlGuiWindow
{
    Q_OBJECT

public:
    explicit LocalRepoWindow(GitHubClient *client, QWidget *parent = nullptr);

    /** 打开指定目录（命令行 --repo-dir 用）。不是 git 仓库时会在界面里提示 */
    void openRepository(const QString &path);

private Q_SLOTS:
    void chooseRepository();
    void cloneRepository();
    void refresh();
    void pull();
    void push();
    void switchBranch();
    void commit();
    void stageAll();
    void unstageAll();
    void onFileItemChanged(QTreeWidgetItem *item, int column);
    void openHistory();
    void resolveConflicts();
    void onFileSelectionChanged();
    void openInTerminal();
    void copyRepoPath();
    void openRemoteInBrowser();

private:
    void buildUi();
    void setupActions();
    void setRepositoryPath(const QString &path);
    void loadStatus();
    void loadBranches();
    void showDiff(const QString &path, bool staged);
    void updateCommitButton();
    void setBusy(bool busy);
    void reportError(const QString &what, const QString &message);

    GitHubClient *m_client;
    GitRunner *m_git;

    QString m_repoPath;
    int m_conflictCount = 0;
    QAction *m_conflictsAction = nullptr;
    QSet<QString> m_localBranches;
    bool m_updatingTree = false;

    QLabel *m_pathLabel = nullptr;
    QLabel *m_summaryLabel = nullptr;
    QListWidget *m_branches = nullptr;
    QTreeWidget *m_files = nullptr;
    DiffView *m_diff = nullptr;
    QPlainTextEdit *m_commitMessage = nullptr;
    QPushButton *m_commitButton = nullptr;
};

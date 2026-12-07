/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include "conflictparser.h"

#include <KXmlGuiWindow>

#include <QHash>
#include <QString>
#include <QVector>

class GitHubClient;
class GitRunner;
class QLabel;
class QListWidget;
class QVBoxLayout;
class QWidget;

/**
 * 冲突解决窗口：逐块选「我方 / 对方 / 两边都要」。
 *
 * 只处理 **内容冲突**（文件里有 <<<<<<< 标记的那些）。
 * 「修改/删除」「两边都新增」这类冲突根本没有标记，界面会退化成整文件取舍——
 * 这是 git 的事实，不是这里偷懒。
 */
class MergeConflictWindow : public KXmlGuiWindow
{
    Q_OBJECT

public:
    MergeConflictWindow(GitHubClient *client, const QString &repoPath, QWidget *parent = nullptr);

private Q_SLOTS:
    void reload();
    void onFileSelected();
    void saveCurrentFile();
    void useOursForAll();
    void useTheirsForAll();
    void takeWorktreeAsResolved();
    void checkoutWholeFile(bool ours);

private:
    struct FileState {
        ConflictParser::Parsed parsed;
        QVector<ConflictParser::Choice> choices;
        bool loaded = false;
        QString error; // 读取失败时的人话
    };

    void buildUi();
    void setupActions();
    void rebuildCards();
    void setChoice(int chunkIndex, ConflictParser::Choice choice);
    void updateHeaderLabel();
    QWidget *makeChunkCard(int index, const ConflictParser::Chunk &chunk);
    FileState &stateFor(const QString &path);

    GitHubClient *m_client;
    GitRunner *m_git;
    QString m_repoPath;
    QString m_currentPath;

    QHash<QString, FileState> m_states;

    QListWidget *m_fileList = nullptr;
    QLabel *m_header = nullptr;
    QWidget *m_cardHost = nullptr;
    QVBoxLayout *m_cardLayout = nullptr;
    QVector<QWidget *> m_cards;
};

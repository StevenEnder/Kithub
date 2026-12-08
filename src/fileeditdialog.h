/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <KXmlGuiWindow>

#include <QVector>
#include <QString>

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSplitter;
class QTabWidget;

namespace KTextEditor
{
class Document;
class View;
}

class GitHubClient;

/**
 * 仓库文件的在线编辑 / 新建窗口，对应网页版的 "Edit this file" / "Add file"。
 *
 * v0.9 起改用 KTextEditor（Kate 的编辑引擎）：459 种语法高亮（按扩展名自动匹配）、
 * 行号、代码折叠、括号匹配、自动缩进、撤销重做。
 *
 * v1.2 起支持多文件标签页：每个标签是独立的 Document（各自 path / sha / 加载状态），
 * 切换标签保存并恢复各自状态。每个标签内部还能再分屏（同一 Document 两个 View）。
 *
 * GitHub contents API：更新已有文件必须带 sha（GET 拿），新建不带。
 * 安全约定：保存前弹确认框，列出路径、分支、操作类型与提交信息。
 */
class FileEditWindow : public KXmlGuiWindow
{
    Q_OBJECT

public:
    FileEditWindow(GitHubClient *client, const QString &repo,
                   const QString &initialPath = QString(), QWidget *parent = nullptr);

    /** 当前标签编辑器里的文本 */
    QString editorText() const;

    /** 截图自检用：新建标签并加载指定路径 */
    void openSecondTabForSelfTest(const QString &path);
    /** 截图自检用：切到指定标签 */
    void selectTabForSelfTest(int index);

private Q_SLOTS:
    void loadFile();
    void saveFile();
    void onPathChanged();
    void onHighlightingChanged(int index);
    void uploadLocalFile();
    void splitView();
    void newTab();
    void closeTab(int index);
    void closeCurrentTab();
    void onTabChanged(int index);

private:
    struct TabState {
        KTextEditor::Document *document = nullptr;
        KTextEditor::View *view = nullptr;
        KTextEditor::View *secondView = nullptr;
        QSplitter *splitter = nullptr;
        QString path;
        QString sha;
        bool loaded = false;
    };

    void buildUi();
    void setupActions();
    void setBusy(bool busy);
    void statusBarHint(const QString &message);
    void applySyntaxHighlighting();
    void saveCurrentTabState();
    void restoreTabState(int index);
    TabState &currentTab();
    const TabState &currentTab() const;

    GitHubClient *m_client;
    QString m_repo;
    QString m_branch;       // 分支是全局的，不属于单个标签

    QLineEdit *m_path = nullptr;
    QLineEdit *m_branchEdit = nullptr;
    QLineEdit *m_commitMessage = nullptr;
    QComboBox *m_language = nullptr;
    QLabel *m_fileInfo = nullptr;
    QPushButton *m_loadButton = nullptr;
    QPushButton *m_saveButton = nullptr;
    QTabWidget *m_tabs = nullptr;

    QVector<TabState> m_tabStates;
    int m_currentTab = -1;

    bool m_busy = false;
};

// 兼容旧类名，避免所有调用点散落修改
using FileEditDialog = FileEditWindow;

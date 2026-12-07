/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <KXmlGuiWindow>

#include <QString>

class QSplitter;

namespace KTextEditor
{
class Document;
class View;
}

class GitHubClient;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;

/**
 * 仓库文件的在线编辑 / 新建窗口，对应网页版的 "Edit this file" / "Add file"。
 *
 * v0.9 起改用 KTextEditor（Kate 的编辑引擎）作为编辑器：
 * 自带语法高亮（459 种语言，按扩展名自动匹配）、行号、代码折叠、括号匹配、
 * 自动缩进、撤销重做等——跟 Kate 里编辑同一个文件几乎一样的体验。
 * 窗口也从小对话框改成独立大窗口（默认 1100×760）。
 *
 * GitHub contents API 的关键点：更新已有文件必须带 sha（从 GET 拿），
 * 新建文件则不带 sha。所以流程固定为「加载 → 编辑 → 提交」两步。
 *
 * 安全约定：保存前弹确认框，列出路径、分支、操作类型（新建/修改）与提交信息。
 */
class FileEditWindow : public KXmlGuiWindow
{
    Q_OBJECT

public:
    FileEditWindow(GitHubClient *client, const QString &repo,
                   const QString &initialPath = QString(), QWidget *parent = nullptr);

    /** 编辑器里的当前文本 */
    QString editorText() const;

private Q_SLOTS:
    void loadFile();
    void saveFile();
    void onPathChanged();
    void onHighlightingChanged(int index);
    void uploadLocalFile();
    void splitView();
    void toggleSplit();

private:
    void buildUi();
    void setupActions();
    void setBusy(bool busy);
    void statusBarHint(const QString &message);
    void applySyntaxHighlighting();

    GitHubClient *m_client;
    QString m_repo;
    QString m_sha;          // 非空表示修改已有文件，空表示新建

    QLineEdit *m_path = nullptr;
    QLineEdit *m_branch = nullptr;
    QLineEdit *m_commitMessage = nullptr;
    QComboBox *m_language = nullptr;
    QLabel *m_fileInfo = nullptr;
    QPushButton *m_loadButton = nullptr;
    QPushButton *m_saveButton = nullptr;

    KTextEditor::Document *m_document = nullptr;   // 当前标签的文档
    KTextEditor::View *m_view = nullptr;            // 当前标签的视图
    QSplitter *m_splitter = nullptr;
    KTextEditor::View *m_secondView = nullptr;      // 分屏对比用的第二视图
    QWidget *m_editorHost = nullptr;

    bool m_busy = false;
    bool m_loaded = false;   // 是否已经成功加载过（或确认过是新文件）
};

// 兼容旧类名，避免所有调用点散落修改
using FileEditDialog = FileEditWindow;

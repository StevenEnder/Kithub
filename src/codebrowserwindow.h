/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <KXmlGuiWindow>

#include <QString>

class GitHubClient;
namespace KTextEditor
{
class Document;
class View;
}
class QLabel;
class QLineEdit;
class QTreeWidget;
class QTreeWidgetItem;

/**
 * GitHub 代码浏览器：网页版仓库文件页的对应物。
 *
 * 左侧用 /repos/{o}/{r}/contents/{path} 列目录树（文件夹可展开逐层加载），
 * 右侧用 KTextEditor（Kate 引擎）显示文件内容并语法高亮——
 * 这是 KSyntaxHighlighting 真正派上用场的地方：459 种语言按扩展名自动匹配。
 */
class CodeBrowserWindow : public KXmlGuiWindow
{
    Q_OBJECT

public:
    CodeBrowserWindow(GitHubClient *client, const QString &repo, QWidget *parent = nullptr);

private Q_SLOTS:
    void reload();
    void onTreeActivated(QTreeWidgetItem *item, int column);
    void onTreeExpanded(QTreeWidgetItem *item);
    void copyPath();
    void openInBrowser();

private:
    void buildUi();
    void setupActions();
    void loadDirectory(const QString &path, QTreeWidgetItem *parentItem);
    void loadFile(const QString &path, const QString &name);

    GitHubClient *m_client;
    QString m_repo;
    QString m_currentPath;

    QTreeWidget *m_tree = nullptr;
    QLineEdit *m_pathEdit = nullptr;
    QLabel *m_info = nullptr;
    KTextEditor::Document *m_document = nullptr;
    KTextEditor::View *m_view = nullptr;
};

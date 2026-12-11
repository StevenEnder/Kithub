/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <KXmlGuiWindow>

#include <QSet>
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

    /** 截图自检用：按 / 分隔的路径逐层展开 */
    void expandByPath(const QString &path);
    /** 截图自检用：直接打开指定文件（验证内容真的显示） */
    void openFileForSelfTest(const QString &path);
    /** 截图自检用：触发刷新 */
    void reloadForSelfTest();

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
    /**
     * 临时开放写入 → setText → 恢复只读。
     * KTextEditor 的 setText() 在只读文档上返回 false 且不改内容，
     * 直接调用会静默失败（编辑器空白）。返回是否写入成功。
     */
    bool setDocumentText(const QString &text);

    GitHubClient *m_client;
    QString m_repo;
    QString m_currentPath;

    QTreeWidget *m_tree = nullptr;
    QLineEdit *m_pathEdit = nullptr;
    QLabel *m_info = nullptr;
    KTextEditor::Document *m_document = nullptr;
    KTextEditor::View *m_view = nullptr;
    /** 正在加载的目录路径——防止展开和双击各发一次请求 */
    QSet<QString> m_loadingDirs;
    int m_generation = 0;   // reload 时递增，用作在途回调的失效标记
};

/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "codebrowserwindow.h"

#include "githubclient.h"

#include <KActionCollection>
#include <KLocalizedString>
#include <KMessageBox>
#include <KStandardAction>
#include <KToolBar>
#include <KXMLGUIFactory>

#include <KTextEditor/Document>
#include <KTextEditor/Editor>
#include <KTextEditor/View>

#include <QDesktopServices>

#include <KSyntaxHighlighting/Definition>
#include <KSyntaxHighlighting/Repository>

#include <QAction>
#include <QBoxLayout>
#include <QClipboard>
#include <QGuiApplication>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QSplitter>
#include <QStatusBar>
#include <QTreeWidget>
#include <QUrl>
#include <QPointer>

namespace
{
QString joinPath(const QString &dir, const QString &name)
{
    return dir.isEmpty() ? name : dir + QLatin1Char('/') + name;
}

QString iconForEntry(const QString &type, const QString &name)
{
    if (type == QLatin1String("dir")) {
        return QStringLiteral("folder");
    }
    if (name.endsWith(QLatin1String(".md"))) {
        return QStringLiteral("text-markdown");
    }
    if (name.endsWith(QLatin1String(".cpp")) || name.endsWith(QLatin1String(".h"))
        || name.endsWith(QLatin1String(".c"))) {
        return QStringLiteral("text-x-c++src");
    }
    if (name.endsWith(QLatin1String(".py"))) {
        return QStringLiteral("text-x-python");
    }
    return QStringLiteral("text-plain");
}
}

CodeBrowserWindow::CodeBrowserWindow(GitHubClient *client, const QString &repo, QWidget *parent)
    : KXmlGuiWindow(parent)
    , m_client(client)
    , m_repo(repo)
{
    buildUi();
    setupActions();

    setWindowTitle(i18n("代码浏览 — %1", repo));
    setupGUI(Default, QStringLiteral("codebrowserui.rc"));
    resize(1120, 780);

    reload();
}

void CodeBrowserWindow::buildUi()
{
    auto *splitter = new QSplitter(Qt::Horizontal, this);

    // 左侧：路径栏 + 文件树
    auto *leftPane = new QWidget(splitter);
    auto *leftLayout = new QVBoxLayout(leftPane);
    leftLayout->setContentsMargins(0, 0, 0, 0);

    m_pathEdit = new QLineEdit(leftPane);
    m_pathEdit->setPlaceholderText(i18n("仓库根目录"));
    m_pathEdit->setReadOnly(true);
    leftLayout->addWidget(m_pathEdit);

    m_tree = new QTreeWidget(leftPane);
    m_tree->setColumnCount(1);
    m_tree->setHeaderHidden(true);
    m_tree->setAlternatingRowColors(true);
    m_tree->setUniformRowHeights(true);
    connect(m_tree, &QTreeWidget::itemActivated, this, &CodeBrowserWindow::onTreeActivated);
    connect(m_tree, &QTreeWidget::itemExpanded, this, &CodeBrowserWindow::onTreeExpanded);
    leftLayout->addWidget(m_tree, 1);

    splitter->addWidget(leftPane);

    // 右侧：KTextEditor 查看器
    auto *rightPane = new QWidget(splitter);
    auto *rightLayout = new QVBoxLayout(rightPane);
    rightLayout->setContentsMargins(0, 0, 0, 0);

    m_info = new QLabel(i18n("选择左侧文件查看内容"), rightPane);
    rightLayout->addWidget(m_info);

    auto *editor = KTextEditor::Editor::instance();
    m_document = editor->createDocument(this);
    m_document->setReadWrite(false);
    m_view = m_document->createView(rightPane);
    rightLayout->addWidget(m_view, 1);

    splitter->addWidget(rightPane);
    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes({300, 820});

    setCentralWidget(splitter);
}

void CodeBrowserWindow::setupActions()
{
    if (m_view) {
        guiFactory()->addClient(m_view);
    }

    auto *reloadAction = actionCollection()->addAction(QStringLiteral("reload"), this, &CodeBrowserWindow::reload);
    reloadAction->setText(i18n("刷新"));
    reloadAction->setIcon(QIcon::fromTheme(QStringLiteral("view-refresh")));
    actionCollection()->setDefaultShortcut(reloadAction, QKeySequence::Refresh);

    auto *copyAction = actionCollection()->addAction(QStringLiteral("copy_path"), this, &CodeBrowserWindow::copyPath);
    copyAction->setText(i18n("复制当前路径"));
    copyAction->setIcon(QIcon::fromTheme(QStringLiteral("edit-copy")));

    auto *browserAction = actionCollection()->addAction(QStringLiteral("open_in_browser"), this, &CodeBrowserWindow::openInBrowser);
    browserAction->setText(i18n("在浏览器打开"));
    browserAction->setIcon(QIcon::fromTheme(QStringLiteral("applications-internet")));

    KStandardAction::close(this, &QWidget::close, actionCollection());
}

void CodeBrowserWindow::reload()
{
    ++m_generation;   // 让在途的目录加载回调失效（树已清空，item 指针不能再碰）
    m_loadingDirs.clear();
    m_tree->clear();
    m_currentPath.clear();
    m_pathEdit->clear();
    m_info->setText(i18n("选择左侧文件查看内容"));
    setDocumentText(QString());
    loadDirectory(QString(), nullptr);
}

void CodeBrowserWindow::loadDirectory(const QString &path, QTreeWidgetItem *parentItem)
{
    // 用显式标记判断是否已加载，不用 childCount()——
    // 目录项创建时有个空占位子项，childCount()>0 不代表真的加载过。
    if (parentItem && parentItem->data(0, Qt::UserRole + 3).toBool()) {
        return;
    }
    if (m_loadingDirs.contains(path)) {
        return; // 在途请求，别重复发
    }
    m_loadingDirs.insert(path);

    // 根目录不能带末尾斜杠：GitHub API 的 /contents 和 /contents/ 是不同端点
    const QString apiPath = path.isEmpty()
        ? QStringLiteral("/repos/%1/contents").arg(m_repo)
        : QStringLiteral("/repos/%1/contents/%2").arg(m_repo, path);
    // 窗口和树节点都可能在请求在途时被销毁
    QPointer<CodeBrowserWindow> guard(this);
    const int generation = m_generation;
    m_client->get(apiPath,
                  [this, guard, path, parentItem, generation](const QJsonDocument &doc, const QString &error) {
                      if (!guard || generation != m_generation) return;
                      m_loadingDirs.remove(path);
                      if (!error.isEmpty()) {
                          statusBar()->showMessage(error, 8000);
                          return;
                      }
                      if (!doc.isArray()) {
                          // 单文件：直接当作文件内容显示
                          const int slash = path.lastIndexOf(QLatin1Char('/'));
                          loadFile(path, path.mid(slash + 1));
                          return;
                      }

                      // 清掉占位子项，否则展开后会留一个空行
                      if (parentItem) {
                          qDeleteAll(parentItem->takeChildren());
                      }

                      const QJsonArray entries = doc.array();
                      for (const auto &value : entries) {
                          const QJsonObject entry = value.toObject();
                          const QString name = entry.value(QStringLiteral("name")).toString();
                          const QString type = entry.value(QStringLiteral("type")).toString();
                          if (name.isEmpty()) {
                              continue;
                          }

                          auto *item = parentItem ? new QTreeWidgetItem(parentItem)
                                                  : new QTreeWidgetItem(m_tree);
                          item->setText(0, name);
                          item->setIcon(0, QIcon::fromTheme(iconForEntry(type, name)));
                          const QString fullPath = joinPath(path, name);
                          item->setData(0, Qt::UserRole, fullPath);
                          item->setData(0, Qt::UserRole + 1, type);
                          if (type == QLatin1String("dir")) {
                              // 占位子项，展开时真正加载
                              new QTreeWidgetItem(item);
                          } else {
                              item->setData(0, Qt::UserRole + 2,
                                            entry.value(QStringLiteral("download_url")).toString());
                          }
                      }
                      if (parentItem) {
                          parentItem->setData(0, Qt::UserRole + 3, true);
                      }
                      statusBar()->showMessage(i18n("%1 个条目", entries.size()), 3000);
                  });
}

void CodeBrowserWindow::onTreeExpanded(QTreeWidgetItem *item)
{
    if (!item || item->data(0, Qt::UserRole + 1).toString() != QLatin1String("dir")) {
        return;
    }
    loadDirectory(item->data(0, Qt::UserRole).toString(), item);
}

void CodeBrowserWindow::onTreeActivated(QTreeWidgetItem *item, int)
{
    if (!item) {
        return;
    }
    const QString type = item->data(0, Qt::UserRole + 1).toString();
    const QString path = item->data(0, Qt::UserRole).toString();
    if (type == QLatin1String("dir")) {
        if (!item->data(0, Qt::UserRole + 3).toBool()) {
            loadDirectory(path, item);
        }
        item->setExpanded(true);
        return;
    }
    loadFile(path, item->text(0));
}

bool CodeBrowserWindow::setDocumentText(const QString &text)
{
    if (!m_document) {
        return false;
    }
    m_document->setReadWrite(true);
    const bool ok = m_document->setText(text);
    m_document->setReadWrite(false);
    if (!ok) {
        statusBar()->showMessage(i18n("写入编辑器失败"), 5000);
    }
    return ok;
}

void CodeBrowserWindow::loadFile(const QString &path, const QString &name)
{
    m_currentPath = path;
    m_pathEdit->setText(path);
    m_info->setText(i18n("加载中：%1", path));

    m_client->get(QStringLiteral("/repos/%1/contents/%2").arg(m_repo, path),
                  [this, path, name](const QJsonDocument &doc, const QString &error) {
                      if (!error.isEmpty() || !doc.isObject()) {
                          m_info->setText(i18n("加载失败：%1", error));
                          return;
                      }
                      const QJsonObject obj = doc.object();
                      const QByteArray raw = QByteArray::fromBase64(
                          obj.value(QStringLiteral("content")).toString().toUtf8());
                      const QString text = QString::fromUtf8(raw);

                      // 用 KTextEditor 设内容——它会自动按扩展名匹配语法高亮。
                      // 注意：文档是只读的，必须先临时开放写入，否则 setText 静默失败。
                      m_document->setHighlightingMode(QStringLiteral("None"));
                      if (!setDocumentText(text)) {
                          m_info->setText(i18n("写入编辑器失败：%1", path));
                          return;
                      }
                      KSyntaxHighlighting::Repository repo;
                      const auto def = repo.definitionForFileName(name);
                      if (def.isValid()) {
                          m_document->setHighlightingMode(def.name());
                          m_info->setText(i18n("%1 · %2 字节 · 语法：%3",
                                               path, raw.size(), def.name()));
                      } else {
                          m_info->setText(i18n("%1 · %2 字节", path, raw.size()));
                      }
                  });
}

void CodeBrowserWindow::copyPath()
{
    if (!m_currentPath.isEmpty()) {
        QGuiApplication::clipboard()->setText(m_currentPath);
        statusBar()->showMessage(i18n("已复制路径：%1", m_currentPath), 3000);
    }
}

void CodeBrowserWindow::openInBrowser()
{
    if (!m_currentPath.isEmpty()) {
        QDesktopServices::openUrl(QUrl(QStringLiteral("https://github.com/%1/blob/main/%2")
                                           .arg(m_repo, m_currentPath)));
    }
}


void CodeBrowserWindow::expandByPath(const QString &path)
{
    const QStringList parts = path.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    QTreeWidgetItem *parent = nullptr;
    for (const QString &part : parts) {
        QTreeWidgetItem *found = nullptr;
        const int count = parent ? parent->childCount() : m_tree->topLevelItemCount();
        for (int i = 0; i < count; ++i) {
            auto *item = parent ? parent->child(i) : m_tree->topLevelItem(i);
            if (item && item->text(0) == part) {
                found = item;
                break;
            }
        }
        if (!found) {
            return; // 上一层还没加载完，等下次
        }
        found->setExpanded(true);
        parent = found;
    }
}


void CodeBrowserWindow::openFileForSelfTest(const QString &path)
{
    const int slash = path.lastIndexOf(QLatin1Char('/'));
    loadFile(path, path.mid(slash + 1));
}


void CodeBrowserWindow::reloadForSelfTest()
{
    reload();
}

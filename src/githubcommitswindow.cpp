/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "githubcommitswindow.h"

#include "diffview.h"
#include "githubclient.h"

#include <KActionCollection>
#include <KLocalizedString>
#include <KStandardAction>
#include <KToolBar>
#include <KToggleAction>

#include <QAction>
#include <QClipboard>
#include <QDateTime>
#include <QDesktopServices>
#include <QGuiApplication>
#include <QHeaderView>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QBoxLayout>
#include <QSplitter>
#include <QStatusBar>
#include <QTreeWidget>
#include <QUrl>
#include <QPointer>

namespace
{
QString humanDate(const QString &iso)
{
    const QDateTime dt = QDateTime::fromString(iso, Qt::ISODate);
    return dt.isValid() ? dt.toLocalTime().toString(QStringLiteral("yyyy-MM-dd HH:mm")) : QStringLiteral("—");
}
}

GitHubCommitsWindow::GitHubCommitsWindow(GitHubClient *client, const QString &repo, QWidget *parent)
    : KXmlGuiWindow(parent)
    , m_client(client)
    , m_repo(repo)
{
    buildUi();
    setupActions();

    setWindowTitle(i18n("提交历史 — %1", repo));
    setupGUI(Default, QStringLiteral("githubcommitsui.rc"));
    resize(1120, 720);

    reload();
}

void GitHubCommitsWindow::buildUi()
{
    auto *outer = new QSplitter(Qt::Vertical, this);

    // 上半：过滤 + 提交表格
    auto *topPane = new QWidget(outer);
    auto *topLayout = new QVBoxLayout(topPane);
    topLayout->setContentsMargins(0, 0, 0, 0);

    m_filter = new QLineEdit(topPane);
    m_filter->setPlaceholderText(i18n("过滤提交标题或作者…"));
    m_filter->setClearButtonEnabled(true);
    topLayout->addWidget(m_filter);

    m_table = new QTreeWidget(topPane);
    m_table->setRootIsDecorated(false);
    m_table->setAlternatingRowColors(true);
    m_table->setUniformRowHeights(true);
    m_table->setColumnCount(4);
    m_table->setHeaderLabels({i18n("哈希"), i18n("标题"), i18n("作者"), i18n("日期")});
    m_table->header()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    topLayout->addWidget(m_table, 1);

    m_summary = new QLabel(i18n("加载中…"), topPane);
    topLayout->addWidget(m_summary);

    connect(m_filter, &QLineEdit::textChanged, this, [this](const QString &needle) {
        for (int i = 0; i < m_table->topLevelItemCount(); ++i) {
            auto *item = m_table->topLevelItem(i);
            bool visible = needle.isEmpty();
            for (int col = 0; !visible && col < m_table->columnCount(); ++col) {
                if (item->text(col).contains(needle, Qt::CaseInsensitive)) {
                    visible = true;
                }
            }
            item->setHidden(!visible);
        }
    });

    outer->addWidget(topPane);

    // 下半：patch
    m_patch = new DiffView(outer);
    outer->addWidget(m_patch);
    outer->setStretchFactor(0, 1);
    outer->setStretchFactor(1, 2);
    outer->setSizes({280, 440});

    setCentralWidget(outer);

    connect(m_table, &QTreeWidget::currentItemChanged, this, &GitHubCommitsWindow::onSelectionChanged);
}

void GitHubCommitsWindow::setupActions()
{
    auto *reloadAction = actionCollection()->addAction(QStringLiteral("reload"), this, &GitHubCommitsWindow::reload);
    reloadAction->setText(i18n("刷新"));
    reloadAction->setIcon(QIcon::fromTheme(QStringLiteral("view-refresh")));
    actionCollection()->setDefaultShortcut(reloadAction, QKeySequence::Refresh);

    auto *copyAction = actionCollection()->addAction(QStringLiteral("copy_hash"), this, &GitHubCommitsWindow::copyHash);
    copyAction->setText(i18n("复制哈希"));
    copyAction->setIcon(QIcon::fromTheme(QStringLiteral("edit-copy")));
    actionCollection()->setDefaultShortcut(copyAction, QKeySequence(QStringLiteral("Ctrl+Shift+C")));

    auto *browserAction = actionCollection()->addAction(QStringLiteral("open_commit"), this, &GitHubCommitsWindow::openCommitInBrowser);
    browserAction->setText(i18n("在浏览器打开此提交"));
    browserAction->setIcon(QIcon::fromTheme(QStringLiteral("applications-internet")));

    auto *toggleToolbar = qobject_cast<KToggleAction *>(
        KStandardAction::create(KStandardAction::ShowToolbar, this, static_cast<const char *>(nullptr), actionCollection()));
    if (toggleToolbar) {
        connect(toggleToolbar, &QAction::toggled, this, [this](bool checked) {
            const auto bars = toolBars();
            for (KToolBar *bar : bars) { bar->setVisible(checked); }
        });
    }
    auto *toggleStatusbar = qobject_cast<KToggleAction *>(
        KStandardAction::create(KStandardAction::ShowStatusbar, this, static_cast<const char *>(nullptr), actionCollection()));
    if (toggleStatusbar) {
        connect(toggleStatusbar, &QAction::toggled, this, [this](bool checked) {
            statusBar()->setVisible(checked);
        });
    }

    auto *closeAction = actionCollection()->addAction(QStringLiteral("close_window"), this, &QWidget::close);
    closeAction->setText(i18n("关闭"));
    closeAction->setIcon(QIcon::fromTheme(QStringLiteral("window-close")));
    actionCollection()->setDefaultShortcut(closeAction, QKeySequence(Qt::Key_Escape));
}

void GitHubCommitsWindow::reload()
{
    m_table->clear();
    m_currentSha.clear();
    m_patch->showMessage(i18n("选中左侧提交即可查看改动。"));

    QPointer<GitHubCommitsWindow> guard(this);
    m_client->getAll(QStringLiteral("/repos/%1/commits").arg(m_repo), 3,
                     [this, guard](const QJsonArray &commits, const QString &error) {
                         if (!guard) return;
                         if (!error.isEmpty()) {
                             m_summary->setText(i18n("加载失败：%1", error));
                             return;
                         }
                         for (const auto &value : commits) {
                             const QJsonObject obj = value.toObject();
                             const QString sha = obj.value(QStringLiteral("sha")).toString();
                             const QJsonObject commit = obj.value(QStringLiteral("commit")).toObject();
                             const QString title = commit.value(QStringLiteral("message")).toString()
                                                       .section(QLatin1Char('\n'), 0, 0);
                             const QString author = commit.value(QStringLiteral("author")).toObject()
                                                         .value(QStringLiteral("name")).toString();
                             const QString date = commit.value(QStringLiteral("author")).toObject()
                                                       .value(QStringLiteral("date")).toString();

                             auto *item = new QTreeWidgetItem(m_table);
                             item->setText(0, sha.left(7));
                             item->setText(1, title);
                             item->setText(2, author);
                             item->setText(3, humanDate(date));
                             item->setData(0, Qt::UserRole, sha);
                             item->setData(0, Qt::UserRole + 1, obj.value(QStringLiteral("html_url")).toString());
                         }
                         m_summary->setText(i18n("%1 个提交", m_table->topLevelItemCount()));
                         if (m_table->topLevelItemCount() > 0) {
                             m_table->setCurrentItem(m_table->topLevelItem(0));
                         }
                     });
}

void GitHubCommitsWindow::onSelectionChanged()
{
    auto *item = m_table->currentItem();
    if (!item) {
        return;
    }
    const QString sha = item->data(0, Qt::UserRole).toString();
    m_currentSha = sha;
    m_currentHtmlUrl = item->data(0, Qt::UserRole + 1).toString();

    m_patch->showMessage(i18n("正在加载 %1 的改动…", sha.left(7)));

    // 单个 commit 的详情端点才带 files[].patch
    QPointer<GitHubCommitsWindow> guard(this);
    m_client->get(QStringLiteral("/repos/%1/commits/%2").arg(m_repo, sha),
                  [this, guard, sha](const QJsonDocument &doc, const QString &error) {
                      if (!guard) return;
                      if (!error.isEmpty() || !doc.isObject()) {
                          m_patch->showMessage(i18n("改动加载失败：%1", error));
                          return;
                      }
                      const QJsonArray files = doc.object().value(QStringLiteral("files")).toArray();
                      if (files.isEmpty()) {
                          m_patch->showMessage(i18n("这个提交没有可显示的文本改动。"));
                          return;
                      }
                      QString patch;
                      for (const auto &value : files) {
                          const QJsonObject file = value.toObject();
                          patch += QStringLiteral("diff --git a/%1 b/%1\n")
                                       .arg(file.value(QStringLiteral("filename")).toString());
                          patch += file.value(QStringLiteral("patch")).toString();
                          patch += QLatin1Char('\n');
                      }
                      m_patch->showPatch(sha.left(7), patch);
                  });
}

void GitHubCommitsWindow::copyHash()
{
    if (m_currentSha.isEmpty()) {
        return;
    }
    QGuiApplication::clipboard()->setText(m_currentSha);
    statusBar()->showMessage(i18n("已复制完整哈希：%1", m_currentSha.left(12)), 3000);
}

void GitHubCommitsWindow::openCommitInBrowser()
{
    if (!m_currentHtmlUrl.isEmpty()) {
        QDesktopServices::openUrl(QUrl(m_currentHtmlUrl));
    }
}

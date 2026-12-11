/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "discussionwindow.h"

#include "githubclient.h"

#include <KActionCollection>
#include <KLocalizedString>
#include <KMessageBox>
#include <KStandardAction>

#include <QAction>
#include <QBoxLayout>
#include <QComboBox>
#include <QDesktopServices>
#include <QInputDialog>
#include <QPointer>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QSplitter>
#include <QStatusBar>
#include <QTextBrowser>
#include <QUrl>

DiscussionWindow::DiscussionWindow(GitHubClient *client, const QString &repo, QWidget *parent)
    : KXmlGuiWindow(parent)
    , m_client(client)
    , m_repo(repo)
{
    buildUi();
    setupActions();

    setWindowTitle(i18n("讨论 — %1", repo));
    setWindowIcon(QIcon::fromTheme(QStringLiteral("internet-services")));
    setupGUI(Default, QStringLiteral("discussionui.rc"));
    resize(1020, 720);

    reload();
}

void DiscussionWindow::buildUi()
{
    auto *splitter = new QSplitter(Qt::Horizontal, this);

    auto *left = new QWidget(splitter);
    auto *leftLayout = new QVBoxLayout(left);
    leftLayout->setContentsMargins(0, 0, 0, 0);

    m_category = new QComboBox(left);
    m_category->addItem(i18n("全部分类"), QString());
    connect(m_category, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &DiscussionWindow::onCategoryChanged);
    leftLayout->addWidget(m_category);

    m_list = new QListWidget(left);
    m_list->setAlternatingRowColors(true);
    connect(m_list, &QListWidget::currentRowChanged, this,
            [this](int) { onDiscussionSelected(m_list->currentItem(), nullptr); });
    leftLayout->addWidget(m_list, 1);

    m_newButton = new QPushButton(QIcon::fromTheme(QStringLiteral("list-add")),
                                  i18n("发起讨论…"), left);
    connect(m_newButton, &QPushButton::clicked, this, &DiscussionWindow::newDiscussion);
    leftLayout->addWidget(m_newButton);

    splitter->addWidget(left);

    auto *right = new QWidget(splitter);
    auto *rightLayout = new QVBoxLayout(right);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    m_info = new QLabel(i18n("选择左侧讨论查看详情"), right);
    m_info->setWordWrap(true);
    rightLayout->addWidget(m_info);
    m_detail = new QTextBrowser(right);
    m_detail->setOpenExternalLinks(true);
    rightLayout->addWidget(m_detail, 1);
    splitter->addWidget(right);

    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes({340, 680});
    setCentralWidget(splitter);
}

void DiscussionWindow::setupActions()
{
    auto *reloadAction = actionCollection()->addAction(QStringLiteral("reload"), this, &DiscussionWindow::reload);
    reloadAction->setText(i18n("刷新"));
    reloadAction->setIcon(QIcon::fromTheme(QStringLiteral("view-refresh")));
    actionCollection()->setDefaultShortcut(reloadAction, QKeySequence::Refresh);

    auto *newAction = actionCollection()->addAction(QStringLiteral("new_discussion"), this, &DiscussionWindow::newDiscussion);
    newAction->setText(i18n("发起讨论…"));
    newAction->setIcon(QIcon::fromTheme(QStringLiteral("list-add")));
    actionCollection()->setDefaultShortcut(newAction, QKeySequence::New);

    KStandardAction::close(this, &QWidget::close, actionCollection());
}

void DiscussionWindow::reload()
{
    m_info->setText(i18n("加载中…"));
    m_detail->setMarkdown(i18n("*选择左侧讨论查看详情*"));
    m_list->clear();
    m_category->clear();
    m_category->addItem(i18n("全部分类"), QString());

    const QString base = QStringLiteral("/repos/%1").arg(m_repo);

    // GitHub 的 discussions 与 categories 都需要 X-GitHub-Api-Version: 2022-11-28（client 已统一带）
    m_client->get(base + QStringLiteral("/discussions/categories"),
                  [this](const QJsonDocument &doc, const QString &) {
                      if (!doc.isArray()) return;
                      m_category->blockSignals(true);
                      for (const auto &value : doc.array()) {
                          const QJsonObject cat = value.toObject();
                          m_category->addItem(cat.value(QStringLiteral("name")).toString(),
                                              cat.value(QStringLiteral("id")).toString());
                      }
                      m_category->blockSignals(false);
                  });

    m_client->getAll(base + QStringLiteral("/discussions?per_page=100"), 2,
                     [this](const QJsonArray &items, const QString &error) {
                         m_list->clear();
                         if (!error.isEmpty()) {
                             m_info->setText(i18n("加载失败：%1", error));
                             return;
                         }
                         for (const auto &value : items) {
                             const QJsonObject d = value.toObject();
                             auto *item = new QListWidgetItem(m_list);
                             item->setText(d.value(QStringLiteral("title")).toString());
                             item->setData(Qt::UserRole, d.value(QStringLiteral("number")).toInt());
                             item->setData(Qt::UserRole + 1,
                                           d.value(QStringLiteral("category")).toObject()
                                               .value(QStringLiteral("name")).toString());
                             item->setData(Qt::UserRole + 2, d.value(QStringLiteral("html_url")).toString());
                         }
                         m_info->setText(i18n("%1 个讨论", items.size()));
                     });
}

void DiscussionWindow::onCategoryChanged(int index)
{
    const QString categoryId = m_category->itemData(index).toString();
    const QString path = categoryId.isEmpty()
        ? QStringLiteral("/repos/%1/discussions?per_page=100").arg(m_repo)
        : QStringLiteral("/repos/%1/discussions?per_page=100&category_id=%2").arg(m_repo, categoryId);

    m_list->clear();
    m_client->getAll(path, 2, [this](const QJsonArray &items, const QString &error) {
        if (!error.isEmpty()) {
            m_info->setText(i18n("加载失败：%1", error));
            return;
        }
        for (const auto &value : items) {
            const QJsonObject d = value.toObject();
            auto *item = new QListWidgetItem(m_list);
            item->setText(d.value(QStringLiteral("title")).toString());
            item->setData(Qt::UserRole, d.value(QStringLiteral("number")).toInt());
            item->setData(Qt::UserRole + 1, d.value(QStringLiteral("category")).toObject()
                                                .value(QStringLiteral("name")).toString());
            item->setData(Qt::UserRole + 2, d.value(QStringLiteral("html_url")).toString());
        }
        m_info->setText(i18n("%1 个讨论", items.size()));
    });
}

void DiscussionWindow::onDiscussionSelected(QListWidgetItem *current, QListWidgetItem *)
{
    if (!current) return;
    const int number = current->data(Qt::UserRole).toInt();
    const QString url = current->data(Qt::UserRole + 2).toString();

    // 用 QPointer：窗口可能在请求在途时被关闭；item 也可能被列表清空销毁。
    QPointer<DiscussionWindow> guard(this);
    const QString title = current->text();
    m_client->get(QStringLiteral("/repos/%1/discussions/%2").arg(m_repo).arg(number),
                  [guard, title, this, url, number](const QJsonDocument &doc, const QString &error) {
                      if (!guard) return;
                      if (!error.isEmpty() || !doc.isObject()) {
                          m_detail->setMarkdown(i18n("*详情加载失败：%1*", error));
                          return;
                      }
                      const QJsonObject d = doc.object();
                      const QString author = d.value(QStringLiteral("user")).toObject()
                                              .value(QStringLiteral("login")).toString();
                      const QString body = d.value(QStringLiteral("body")).toString();
                      const int comments = d.value(QStringLiteral("comments")).toInt();
                      const QString category = d.value(QStringLiteral("category")).toObject()
                                                .value(QStringLiteral("name")).toString();

                      QString md = QStringLiteral("# %1\n\n").arg(title);
                      md += i18n("**%1** · 分类：%2 · %3 条评论\n\n", author, category, comments);
                      md += body.isEmpty() ? i18n("*无正文*") : body;

                      // 评论（最多 100 条）
                      m_client->get(QStringLiteral("/repos/%1/discussions/%2/comments?per_page=100")
                                        .arg(m_repo).arg(number),
                                    [guard, this, md, url](const QJsonDocument &doc2, const QString &) mutable {
                                        if (!guard) return;
                                        if (doc2.isArray()) {
                                            md += QStringLiteral("\n\n---\n\n## ") + i18n("评论") + QStringLiteral("\n");
                                            for (const auto &value : doc2.array()) {
                                                const QJsonObject c = value.toObject();
                                                const QString who = c.value(QStringLiteral("user")).toObject()
                                                                     .value(QStringLiteral("login")).toString();
                                                md += QStringLiteral("\n### %1\n\n%2\n")
                                                          .arg(who, c.value(QStringLiteral("body")).toString());
                                            }
                                        }
                                        if (!url.isEmpty()) {
                                            md += QStringLiteral("\n\n[") + i18n("在浏览器打开")
                                                  + QStringLiteral("](") + url + QStringLiteral(")");
                                        }
                                        m_detail->setMarkdown(md);
                                    });
                  });
}

void DiscussionWindow::newDiscussion()
{
    if (!m_client->hasToken()) {
        KMessageBox::information(this, i18n("发起讨论需要访问令牌。"));
        return;
    }
    const QString title = QInputDialog::getText(this, i18n("发起讨论"), i18n("标题："));
    if (title.isEmpty()) return;
    const QString body = QInputDialog::getMultiLineText(this, i18n("发起讨论"), i18n("正文："));
    if (body.isEmpty()) return;

    if (KMessageBox::questionTwoActions(this,
            i18n("即将在 <b>%1</b> 发起讨论「%2」。这会真实改动远端仓库。",
                 m_repo.toHtmlEscaped(), title.toHtmlEscaped()),
            i18n("确认发起讨论"), KGuiItem(i18n("发起")), KGuiItem(i18n("取消")))
        != KMessageBox::PrimaryAction) {
        return;
    }

    // 需要 category_id；取第一个分类，没有则用仓库通用分类
    m_client->get(QStringLiteral("/repos/%1/discussions/categories").arg(m_repo),
                  [this, title, body](const QJsonDocument &doc, const QString &) {
                      QString categoryId;
                      if (doc.isArray() && !doc.array().isEmpty()) {
                          categoryId = doc.array().first().toObject()
                                          .value(QStringLiteral("id")).toString();
                      }
                      QJsonObject payload;
                      payload.insert(QStringLiteral("title"), title);
                      payload.insert(QStringLiteral("body"), body);
                      payload.insert(QStringLiteral("category_id"), categoryId);
                      m_client->post(QStringLiteral("/repos/%1/discussions").arg(m_repo), payload,
                                     [this](const QJsonDocument &, const QString &error) {
                                         if (error.isEmpty()) {
                                             statusBar()->showMessage(i18n("讨论已发起"), 5000);
                                             reload();
                                         } else {
                                             KMessageBox::error(this, error, i18n("发起失败"));
                                         }
                                     });
                  });
}

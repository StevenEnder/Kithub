/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "pullrequestwindow.h"

#include "commentcomposedialog.h"
#include "diffview.h"
#include "githubclient.h"

#include <KActionCollection>
#include <QClipboard>
#include <QGuiApplication>

#include <KGuiItem>
#include <KLocalizedString>
#include <KMessageBox>
#include <KStandardAction>
#include <KToolBar>
#include "commentthread.h"
#include <KToggleAction>
#include <KStandardAction>

#include <QAction>
#include <QBoxLayout>
#include <QLabel>
#include <QDateTime>
#include <QDesktopServices>
#include <QJsonObject>
#include <QMessageBox>
#include <QListWidget>
#include <QPushButton>
#include <QTreeWidget>
#include <QSplitter>
#include <QStatusBar>
#include <QTextBrowser>
#include <QUrl>

namespace
{
QString humanDate(const QString &iso)
{
    const QDateTime dt = QDateTime::fromString(iso, Qt::ISODate);
    return dt.isValid() ? dt.toLocalTime().toString(QStringLiteral("yyyy-MM-dd HH:mm")) : QStringLiteral("—");
}

/** status 字段 -> 列表里那个单字母标记，跟 GitHub 网页一致 */
QString statusLetter(const QString &status)
{
    if (status == QLatin1String("added")) {
        return QStringLiteral("A");
    }
    if (status == QLatin1String("removed")) {
        return QStringLiteral("D");
    }
    if (status == QLatin1String("renamed")) {
        return QStringLiteral("R");
    }
    if (status == QLatin1String("modified")) {
        return QStringLiteral("M");
    }
    return QStringLiteral("•");
}
}

PullRequestWindow::PullRequestWindow(GitHubClient *client, const QString &repo, int number, QWidget *parent)
    : KXmlGuiWindow(parent)
    , m_client(client)
    , m_repo(repo)
    , m_number(number)
{
    buildUi();
    setupActions();

    setWindowTitle(i18n("%1 #%2 — %3", repo, number, i18n("加载中…")));
    setupGUI(Default, QStringLiteral("detailui.rc"));
    resize(1040, 760);

    reload();
}

void PullRequestWindow::buildUi()
{
    auto *vertical = new QSplitter(Qt::Vertical, this);

    m_header = new QTextBrowser(vertical);
    m_header->setOpenExternalLinks(true);
    m_header->setMinimumHeight(120);

    auto *horizontal = new QSplitter(Qt::Horizontal, vertical);

    m_files = new QListWidget(horizontal);
    m_files->setAlternatingRowColors(true);
    m_files->setUniformItemSizes(true);
    m_files->setMinimumWidth(260);
    connect(m_files, &QListWidget::currentRowChanged, this, &PullRequestWindow::onFileSelected);

    m_diff = new DiffView(horizontal);

    // 右侧评论面板：线程树 + 回复按钮
    auto *commentPane = new QWidget(horizontal);
    auto *commentLayout = new QVBoxLayout(commentPane);
    commentLayout->setContentsMargins(0, 0, 0, 0);

    m_commentSummary = new QLabel(i18n("行内评论"), commentPane);
    commentLayout->addWidget(m_commentSummary);

    m_commentTree = new QTreeWidget(commentPane);
    m_commentTree->setRootIsDecorated(true);
    m_commentTree->setAlternatingRowColors(true);
    m_commentTree->setUniformRowHeights(false);
    m_commentTree->setColumnCount(1);
    m_commentTree->setHeaderHidden(true);
    m_commentTree->setSelectionMode(QAbstractItemView::SingleSelection);
    connect(m_commentTree, &QTreeWidget::itemActivated, this, &PullRequestWindow::onCommentItemActivated);
    commentLayout->addWidget(m_commentTree, 1);

    auto *replyButton = new QPushButton(QIcon::fromTheme(QStringLiteral("document-edit")),
                                        i18n("回复选中评论"), commentPane);
    connect(replyButton, &QPushButton::clicked, this, &PullRequestWindow::replyToComment);
    commentLayout->addWidget(replyButton);

    horizontal->addWidget(m_files);
    horizontal->addWidget(m_diff);
    horizontal->addWidget(commentPane);
    horizontal->setStretchFactor(0, 0);
    horizontal->setStretchFactor(1, 2);
    horizontal->setStretchFactor(2, 1);
    horizontal->setSizes({260, 640, 320});

    // 点 diff 行号 → 在这行发评论
    connect(m_diff, &DiffView::lineClicked, this, &PullRequestWindow::onDiffLineClicked);

    vertical->addWidget(m_header);
    vertical->addWidget(horizontal);
    vertical->setStretchFactor(0, 0);
    vertical->setStretchFactor(1, 1);
    vertical->setSizes({270, 490});

    setCentralWidget(vertical);
}

void PullRequestWindow::setupActions()
{
    auto *reloadAction = actionCollection()->addAction(QStringLiteral("reload"), this, &PullRequestWindow::reload);
    reloadAction->setText(i18n("刷新"));
    reloadAction->setIcon(QIcon::fromTheme(QStringLiteral("view-refresh")));
    actionCollection()->setDefaultShortcut(reloadAction, QKeySequence::Refresh);

    auto *browserAction = actionCollection()->addAction(QStringLiteral("open_in_browser"), this, &PullRequestWindow::openInBrowser);
    browserAction->setText(i18n("在浏览器里打开"));
    browserAction->setIcon(QIcon::fromTheme(QStringLiteral("applications-internet")));
    actionCollection()->setDefaultShortcut(browserAction, QKeySequence(QStringLiteral("Ctrl+Shift+O")));

    auto *copyAction = actionCollection()->addAction(QStringLiteral("copy_link"), this, &PullRequestWindow::copyLink);
    copyAction->setText(i18n("复制网页链接"));
    copyAction->setIcon(QIcon::fromTheme(QStringLiteral("edit-copy")));
    actionCollection()->setDefaultShortcut(copyAction, QKeySequence(QStringLiteral("Ctrl+Shift+C")));

    auto *toggleToolbar = qobject_cast<KToggleAction *>(
        KStandardAction::create(KStandardAction::ShowToolbar, this, nullptr, actionCollection()));
    if (toggleToolbar) {
        connect(toggleToolbar, &QAction::toggled, this, [this](bool checked) {
            const auto bars = toolBars();
            for (KToolBar *bar : bars) { bar->setVisible(checked); }
        });
    }
    auto *toggleStatusbar = qobject_cast<KToggleAction *>(
        KStandardAction::create(KStandardAction::ShowStatusbar, this, nullptr, actionCollection()));
    if (toggleStatusbar) {
        connect(toggleStatusbar, &QAction::toggled, this, [this](bool checked) {
            statusBar()->setVisible(checked);
        });
    }

    auto *commentAction = actionCollection()->addAction(QStringLiteral("post_comment"), this, &PullRequestWindow::postComment);
    commentAction->setText(i18n("发表讨论评论…"));
    commentAction->setIcon(QIcon::fromTheme(QStringLiteral("document-edit")));
    actionCollection()->setDefaultShortcut(commentAction, QKeySequence(QStringLiteral("Ctrl+Return")));

    m_stateAction = actionCollection()->addAction(QStringLiteral("toggle_state"), this, &PullRequestWindow::toggleState);
    m_stateAction->setText(i18n("关闭拉取请求"));
    m_stateAction->setIcon(QIcon::fromTheme(QStringLiteral("dialog-ok")));

    auto *reviewAction = actionCollection()->addAction(QStringLiteral("submit_review"), this, &PullRequestWindow::submitReview);
    reviewAction->setText(i18n("提交评审…"));
    reviewAction->setIcon(QIcon::fromTheme(QStringLiteral("dialog-ok-apply")));

    auto *closeAction = actionCollection()->addAction(QStringLiteral("close_window"), this, &QWidget::close);
    closeAction->setText(i18n("关闭"));
    closeAction->setIcon(QIcon::fromTheme(QStringLiteral("window-close")));
    actionCollection()->setDefaultShortcut(closeAction, QKeySequence(Qt::Key_Escape));
}

void PullRequestWindow::reload()
{
    statusBar()->showMessage(i18n("正在加载 #%1 …", m_number));
    loadDetails();
    loadFiles();
    loadReviewComments();
}

void PullRequestWindow::loadDetails()
{
    m_client->get(QStringLiteral("/repos/%1/pulls/%2").arg(m_repo).arg(m_number),
                  [this](const QJsonDocument &doc, const QString &error) {
                      if (!error.isEmpty() || !doc.isObject()) {
                          m_header->setMarkdown(i18n("# #%1\n\n*加载失败：%2*", m_number, error));
                          statusBar()->showMessage(error, 8000);
                          return;
                      }

                      const QJsonObject pr = doc.object();
                      const QString title = pr.value(QStringLiteral("title")).toString();
                      const QString author = pr.value(QStringLiteral("user")).toObject().value(QStringLiteral("login")).toString();
                      const QString state = pr.value(QStringLiteral("state")).toString();
                      const QString body = pr.value(QStringLiteral("body")).toString();
                      const QJsonObject headObj = pr.value(QStringLiteral("head")).toObject();
                      const QString head = headObj.value(QStringLiteral("label")).toString();
                      m_headSha = headObj.value(QStringLiteral("sha")).toString();
                      m_state = pr.value(QStringLiteral("state")).toString();
                      if (m_stateAction) {
                          const bool isOpen = m_state == QLatin1String("open");
                          m_stateAction->setText(isOpen ? i18n("关闭拉取请求") : i18n("重新打开拉取请求"));
                      }
                      const QString base = pr.value(QStringLiteral("base")).toObject().value(QStringLiteral("label")).toString();
                      const int additions = pr.value(QStringLiteral("additions")).toInt();
                      const int deletions = pr.value(QStringLiteral("deletions")).toInt();
                      const int changedFiles = pr.value(QStringLiteral("changed_files")).toInt();
                      const bool draft = pr.value(QStringLiteral("draft")).toBool();
                      m_htmlUrl = pr.value(QStringLiteral("html_url")).toString();

                      setWindowTitle(i18n("%1 #%2 — %3", m_repo, m_number, title));

                      QString md = QStringLiteral("# #%1 %2\n\n").arg(m_number).arg(title);
                      md += i18n("**%1** · `%2`%3 · `%4` → `%5`\n\n",
                                 author.isEmpty() ? i18n("未知作者") : author,
                                 state,
                                 draft ? i18n("（草稿）") : QString(),
                                 head,
                                 base);
                      md += i18n("`+%1` `-%2` · %3 个文件 · 更新于 %4\n\n",
                                 additions, deletions, changedFiles,
                                 humanDate(pr.value(QStringLiteral("updated_at")).toString()));
                      md += QStringLiteral("---\n\n");
                      md += body.trimmed().isEmpty() ? i18n("*作者没有写描述。*") : body;
                      if (!m_htmlUrl.isEmpty()) {
                          md += i18n("\n\n[在浏览器里查看评论与评审](%1)", m_htmlUrl);
                      }
                      m_header->setMarkdown(md);
                  });
}

void PullRequestWindow::loadFiles()
{
    m_client->getAll(QStringLiteral("/repos/%1/pulls/%2/files").arg(m_repo).arg(m_number), 3,
                     [this](const QJsonArray &files, const QString &error) {
                         if (!error.isEmpty()) {
                             statusBar()->showMessage(error, 8000);
                             return;
                         }
                         fillFiles(files);
                     });
}

void PullRequestWindow::fillFiles(const QJsonArray &files)
{
    m_fileArray = files;
    m_files->clear();

    int totalAdd = 0;
    int totalDel = 0;

    for (const auto &value : files) {
        const QJsonObject file = value.toObject();
        const QString name = file.value(QStringLiteral("filename")).toString();
        const int add = file.value(QStringLiteral("additions")).toInt();
        const int del = file.value(QStringLiteral("deletions")).toInt();
        totalAdd += add;
        totalDel += del;

        auto *item = new QListWidgetItem(m_files);
        item->setText(QStringLiteral("%1  %2   +%3 −%4")
                          .arg(statusLetter(file.value(QStringLiteral("status")).toString()), name)
                          .arg(add)
                          .arg(del));
        item->setToolTip(file.value(QStringLiteral("previous_filename")).toString().isEmpty()
                             ? name
                             : i18n("%1（原名 %2）", name, file.value(QStringLiteral("previous_filename")).toString()));
        item->setData(Qt::UserRole, file.value(QStringLiteral("patch")).toString());
        item->setData(Qt::UserRole + 1, name);
    }

    statusBar()->showMessage(i18n("%1 个文件 · +%2 −%3", files.size(), totalAdd, totalDel), 0);

    if (m_files->count() > 0) {
        m_files->setCurrentRow(0);
    } else {
        m_diff->showMessage(i18n("这个拉取请求没有文件改动。"));
    }
}

void PullRequestWindow::onFileSelected()
{
    auto *item = m_files->currentItem();
    if (!item) {
        return;
    }
    m_diff->showPatch(item->data(Qt::UserRole + 1).toString(), item->data(Qt::UserRole).toString());
}

void PullRequestWindow::postComment()
{
    if (!m_client->hasToken()) {
        KMessageBox::information(this, i18n("发表评论需要访问令牌，请先在「设置 → 设置访问令牌…」里填入。"),
                                 i18n("需要令牌"));
        return;
    }
    CommentComposeDialog dialog(i18n("评论将发表到 PR %1 #%2 的讨论区", m_repo, m_number), this);
    if (dialog.exec() != QDialog::Accepted || dialog.text().isEmpty()) {
        return;
    }
    const QString text = dialog.text();
    if (KMessageBox::questionTwoActions(this,
            i18n("即将在 <b>%1 #%2</b> 发表讨论评论：\n\n%3", m_repo, m_number, text.toHtmlEscaped()),
            i18n("确认发表评论"), KGuiItem(i18n("发表")), KGuiItem(i18n("取消")))
        != KMessageBox::PrimaryAction) {
        return;
    }
    m_client->post(QStringLiteral("/repos/%1/issues/%2/comments").arg(m_repo).arg(m_number),
                   QJsonObject{{QStringLiteral("body"), text}},
                   [this](const QJsonDocument &, const QString &error) {
                       if (error.isEmpty()) {
                           statusBar()->showMessage(i18n("评论已发表"), 5000);
                       } else {
                           KMessageBox::error(this, error, i18n("发表失败"));
                       }
                   });
}

void PullRequestWindow::copyLink()
{
    if (!m_htmlUrl.isEmpty()) {
        QGuiApplication::clipboard()->setText(m_htmlUrl);
        statusBar()->showMessage(i18n("已复制网页链接"), 3000);
    }
}

void PullRequestWindow::openInBrowser()
{
    if (!m_htmlUrl.isEmpty()) {
        QDesktopServices::openUrl(QUrl(m_htmlUrl));
    }
}


void PullRequestWindow::loadReviewComments()
{
    m_client->getAll(QStringLiteral("/repos/%1/pulls/%2/comments").arg(m_repo).arg(m_number), 3,
                     [this](const QJsonArray &comments, const QString &error) {
                         if (!error.isEmpty()) {
                             m_commentSummary->setText(i18n("评论加载失败"));
                             return; // 评论是附加信息，不弹窗打扰
                         }
                         m_reviewComments = comments;
                         m_threads = CommentThread::build(comments);
                         renderComments();
                     });
}

void PullRequestWindow::renderComments()
{
    m_commentTree->clear();
    m_commentLines.clear();

    for (const auto &thread : m_threads) {
        const auto flat = CommentThread::flatten({thread});
        for (const auto &comment : flat) {
            const int line = CommentThread::lineOf(comment);
            if (line > 0) {
                m_commentLines.insert(line);
            }
        }

        const auto &root = thread.comment;
        const QString author = root.value(QStringLiteral("user")).toObject()
                                   .value(QStringLiteral("login")).toString();
        const int line = CommentThread::lineOf(root);
        const QString path = root.value(QStringLiteral("path")).toString();
        const QString body = root.value(QStringLiteral("body")).toString().trimmed();

        auto *item = new QTreeWidgetItem(m_commentTree);
        item->setText(0, i18n("%1 · %2:%3", author, path.isEmpty() ? i18n("PR") : path, line));
        item->setToolTip(0, body);
        item->setData(0, Qt::UserRole, root.value(QStringLiteral("id")).toInt());
        item->setData(0, Qt::UserRole + 1, line);

        for (const auto &reply : thread.replies) {
            const QString replyAuthor = reply.comment.value(QStringLiteral("user")).toObject()
                                             .value(QStringLiteral("login")).toString();
            auto *child = new QTreeWidgetItem(item);
            child->setText(0, QStringLiteral("↳ %1: %2").arg(replyAuthor,
                           reply.comment.value(QStringLiteral("body")).toString().trimmed().left(40)));
            child->setToolTip(0, reply.comment.value(QStringLiteral("body")).toString());
            child->setData(0, Qt::UserRole, reply.comment.value(QStringLiteral("id")).toInt());
            child->setData(0, Qt::UserRole + 1, line);
        }
        item->setExpanded(true);
    }

    m_diff->setCommentLines(m_commentLines);
    m_commentSummary->setText(i18n("行内评论（%1 个线程）", m_threads.size()));
}

void PullRequestWindow::onDiffLineClicked(int line)
{
    postInlineComment(line);
}

void PullRequestWindow::postInlineComment(int line)
{
    if (!m_client->hasToken()) {
        KMessageBox::information(this, i18n("发表行内评论需要访问令牌。"), i18n("需要令牌"));
        return;
    }
    auto *item = m_files->currentItem();
    if (!item) {
        KMessageBox::information(this, i18n("请先选择一个文件，才能在那一行发表评论。"));
        return;
    }
    const QString path = item->data(Qt::UserRole + 1).toString();
    if (path.isEmpty()) {
        KMessageBox::information(this, i18n("当前文件没有路径信息，无法发表行内评论。"));
        return;
    }

    CommentComposeDialog dialog(i18n("评论将发表在 %1 第 %2 行", path, line), this);
    if (dialog.exec() != QDialog::Accepted || dialog.text().isEmpty()) {
        return;
    }
    const QString text = dialog.text();
    if (KMessageBox::questionTwoActions(this,
            i18n("即将在 <b>%1:%2</b> 发表行内评论：\\n\\n%3", path, line, text.toHtmlEscaped()),
            i18n("确认发表行内评论"), KGuiItem(i18n("发表")), KGuiItem(i18n("取消")))
        != KMessageBox::PrimaryAction) {
        return;
    }

    QJsonObject body;
    body.insert(QStringLiteral("body"), text);
    body.insert(QStringLiteral("path"), path);
    body.insert(QStringLiteral("line"), line);
    body.insert(QStringLiteral("side"), QStringLiteral("RIGHT"));
    if (!m_headSha.isEmpty()) {
        body.insert(QStringLiteral("commit_id"), m_headSha);
    }

    m_client->post(QStringLiteral("/repos/%1/pulls/%2/comments").arg(m_repo).arg(m_number),
                   body, [this](const QJsonDocument &, const QString &error) {
                       if (error.isEmpty()) {
                           statusBar()->showMessage(i18n("行内评论已发表"), 5000);
                           loadReviewComments();
                       } else {
                           KMessageBox::error(this, error, i18n("发表失败"));
                       }
                   });
}

void PullRequestWindow::onCommentItemActivated(QTreeWidgetItem *item, int)
{
    Q_UNUSED(item)
    replyToComment();
}

void PullRequestWindow::replyToComment()
{
    auto *item = m_commentTree->currentItem();
    if (!item) {
        KMessageBox::information(this, i18n("请先选中一条评论。"));
        return;
    }
    // 找到线程根节点：向上走到没有父项的那层
    while (item->parent()) {
        item = item->parent();
    }
    const int rootId = item->data(0, Qt::UserRole).toInt();
    if (rootId <= 0) {
        return;
    }
    postReply(rootId, item->toolTip(0));
}

void PullRequestWindow::postReply(int rootId, const QString &quote)
{
    if (!m_client->hasToken()) {
        KMessageBox::information(this, i18n("回复评论需要访问令牌。"), i18n("需要令牌"));
        return;
    }
    CommentComposeDialog dialog(
        i18n("回复线程 #%1：%2", rootId, quote.left(60)), this);
    if (dialog.exec() != QDialog::Accepted || dialog.text().isEmpty()) {
        return;
    }
    const QString text = dialog.text();
    if (KMessageBox::questionTwoActions(this,
            i18n("即将回复评论线程 #%1：\\n\\n%2", rootId, text.toHtmlEscaped()),
            i18n("确认回复"), KGuiItem(i18n("回复")), KGuiItem(i18n("取消")))
        != KMessageBox::PrimaryAction) {
        return;
    }

    m_client->post(QStringLiteral("/repos/%1/pulls/%2/comments/%3/replies")
                       .arg(m_repo).arg(m_number).arg(rootId),
                   QJsonObject{{QStringLiteral("body"), text}},
                   [this](const QJsonDocument &, const QString &error) {
                       if (error.isEmpty()) {
                           statusBar()->showMessage(i18n("回复已发表"), 5000);
                           loadReviewComments();
                       } else {
                           KMessageBox::error(this, error, i18n("回复失败"));
                       }
                   });
}


void PullRequestWindow::toggleState()
{
    if (!m_client->hasToken()) {
        KMessageBox::information(this, i18n("修改 PR 状态需要访问令牌。"), i18n("需要令牌"));
        return;
    }
    const bool closing = m_state != QLatin1String("closed");
    const QString newState = closing ? QStringLiteral("closed") : QStringLiteral("open");
    const QString actionText = closing ? i18n("关闭") : i18n("重新打开");

    if (KMessageBox::questionTwoActions(this,
            i18n("即将<b>%1</b> PR #%2。这个操作会真实改动远端仓库。",
                 actionText, m_number),
            i18n("确认修改 PR 状态"), KGuiItem(actionText), KGuiItem(i18n("取消")))
        != KMessageBox::PrimaryAction) {
        return;
    }
    m_client->patch(QStringLiteral("/repos/%1/pulls/%2").arg(m_repo).arg(m_number),
                    QJsonObject{{QStringLiteral("state"), newState}},
                    [this](const QJsonDocument &doc, const QString &error) {
                        if (error.isEmpty()) {
                            if (doc.isObject()) {
                                m_state = doc.object().value(QStringLiteral("state")).toString();
                            }
                            statusBar()->showMessage(i18n("状态已更新"), 5000);
                            reload();
                        } else {
                            KMessageBox::error(this, error, i18n("修改失败"));
                        }
                    });
}

void PullRequestWindow::submitReview()
{
    if (!m_client->hasToken()) {
        KMessageBox::information(this, i18n("提交评审需要访问令牌。"), i18n("需要令牌"));
        return;
    }

    // 用 KMessageBox 三选一决定评审类型
    const auto choice = KMessageBox::questionTwoActionsCancel(this,
        i18n("要提交哪种评审？\n\n「批准」= APPROVE\n「请求修改」= REQUEST_CHANGES\n「评论」= COMMENT"),
        i18n("提交评审"), KGuiItem(i18n("批准")), KGuiItem(i18n("请求修改")), KGuiItem(i18n("评论")));
    if (choice == KMessageBox::Cancel) {
        return;
    }

    CommentComposeDialog dialog(i18n("评审意见将提交到 PR #%1", m_number), this);
    if (dialog.exec() != QDialog::Accepted || dialog.text().isEmpty()) {
        return;
    }
    const QString body = dialog.text();
    const QString event = choice == KMessageBox::PrimaryAction
        ? QStringLiteral("APPROVE") : QStringLiteral("REQUEST_CHANGES");

    if (KMessageBox::questionTwoActions(this,
            i18n("即将向 PR #%1 提交<b>%2</b>评审：\n\n%3",
                 m_number, event, body.toHtmlEscaped()),
            i18n("确认提交评审"), KGuiItem(i18n("提交")), KGuiItem(i18n("取消")))
        != KMessageBox::PrimaryAction) {
        return;
    }

    m_client->post(QStringLiteral("/repos/%1/pulls/%2/reviews").arg(m_repo).arg(m_number),
                   QJsonObject{{QStringLiteral("event"), event}, {QStringLiteral("body"), body}},
                   [this](const QJsonDocument &, const QString &error) {
                       if (error.isEmpty()) {
                           statusBar()->showMessage(i18n("评审已提交"), 5000);
                       } else {
                           KMessageBox::error(this, error, i18n("提交评审失败"));
                       }
                   });
}

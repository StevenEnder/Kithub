/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "issuewindow.h"

#include "commentcomposedialog.h"
#include "githubclient.h"

#include <KActionCollection>
#include <QClipboard>
#include <QGuiApplication>

#include <KLocalizedString>
#include <KGuiItem>
#include <KMessageBox>
#include <KStandardAction>
#include <KToolBar>
#include <KToggleAction>

#include <QAction>
#include <QDateTime>
#include <QDesktopServices>
#include <QJsonArray>
#include <QJsonObject>
#include <QScrollBar>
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
}

IssueWindow::IssueWindow(GitHubClient *client, const QString &repo, int number, QWidget *parent)
    : KXmlGuiWindow(parent)
    , m_client(client)
    , m_repo(repo)
    , m_number(number)
{
    m_view = new QTextBrowser(this);
    m_view->setOpenExternalLinks(true);
    m_view->setSearchPaths({});
    setCentralWidget(m_view);

    setupActions();

    setWindowTitle(i18n("%1 #%2 — %3", repo, number, i18n("加载中…")));
    setupGUI(Default, QStringLiteral("detailui.rc"));
    resize(820, 720);

    reload();
}

void IssueWindow::setupActions()
{
    auto *reloadAction = actionCollection()->addAction(QStringLiteral("reload"), this, &IssueWindow::reload);
    reloadAction->setText(i18n("刷新"));
    reloadAction->setIcon(QIcon::fromTheme(QStringLiteral("view-refresh")));
    actionCollection()->setDefaultShortcut(reloadAction, QKeySequence::Refresh);

    auto *browserAction = actionCollection()->addAction(QStringLiteral("open_in_browser"), this, &IssueWindow::openInBrowser);
    browserAction->setText(i18n("在浏览器里打开"));
    browserAction->setIcon(QIcon::fromTheme(QStringLiteral("applications-internet")));
    actionCollection()->setDefaultShortcut(browserAction, QKeySequence(QStringLiteral("Ctrl+Shift+O")));

    auto *copyAction = actionCollection()->addAction(QStringLiteral("copy_link"), this, &IssueWindow::copyLink);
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

    auto *commentAction = actionCollection()->addAction(QStringLiteral("post_comment"), this, &IssueWindow::postComment);
    commentAction->setText(i18n("发表评论…"));
    commentAction->setIcon(QIcon::fromTheme(QStringLiteral("document-edit")));
    actionCollection()->setDefaultShortcut(commentAction, QKeySequence(QStringLiteral("Ctrl+Return")));

    m_stateAction = actionCollection()->addAction(QStringLiteral("toggle_state"), this, &IssueWindow::toggleState);
    m_stateAction->setText(i18n("关闭 Issue"));
    m_stateAction->setIcon(QIcon::fromTheme(QStringLiteral("dialog-ok")));

    auto *closeAction = actionCollection()->addAction(QStringLiteral("close_window"), this, &QWidget::close);
    closeAction->setText(i18n("关闭"));
    closeAction->setIcon(QIcon::fromTheme(QStringLiteral("window-close")));
    actionCollection()->setDefaultShortcut(closeAction, QKeySequence(Qt::Key_Escape));
}

void IssueWindow::reload()
{
    statusBar()->showMessage(i18n("正在加载 #%1 …", m_number));
    loadIssue();
}

void IssueWindow::loadIssue()
{
    m_client->get(QStringLiteral("/repos/%1/issues/%2").arg(m_repo).arg(m_number),
                  [this](const QJsonDocument &doc, const QString &error) {
                      if (!error.isEmpty() || !doc.isObject()) {
                          m_view->setMarkdown(i18n("# #%1\n\n*加载失败：%2*", m_number, error));
                          statusBar()->showMessage(error, 8000);
                          return;
                      }

                      const QJsonObject issue = doc.object();
                      const QString title = issue.value(QStringLiteral("title")).toString();
                      const QString author = issue.value(QStringLiteral("user")).toObject().value(QStringLiteral("login")).toString();
                      const QString state = issue.value(QStringLiteral("state")).toString();
                      m_state = state;
                      if (m_stateAction) {
                          const bool isOpen = state == QLatin1String("open");
                          m_stateAction->setText(isOpen ? i18n("关闭 Issue") : i18n("重新打开 Issue"));
                          m_stateAction->setIcon(QIcon::fromTheme(isOpen ? QStringLiteral("dialog-ok")
                                                                        : QStringLiteral("view-refresh")));
                      }
                      const QString body = issue.value(QStringLiteral("body")).toString();
                      const int comments = issue.value(QStringLiteral("comments")).toInt();
                      m_htmlUrl = issue.value(QStringLiteral("html_url")).toString();

                      // 通知里的 PullRequest 也会走到这个窗口的入口，先标出来免得误判
                      const bool isPullRequest = issue.contains(QStringLiteral("pull_request"));

                      setWindowTitle(i18n("%1 #%2 — %3", m_repo, m_number, title));

                      QString md = QStringLiteral("# #%1 %2\n\n").arg(m_number).arg(title);
                      md += i18n("**%1** · `%2`%3 · 创建于 %4\n\n",
                                 author.isEmpty() ? i18n("未知作者") : author,
                                 state,
                                 isPullRequest ? i18n("（这是拉取请求）") : QString(),
                                 humanDate(issue.value(QStringLiteral("created_at")).toString()));

                      const QJsonArray labels = issue.value(QStringLiteral("labels")).toArray();
                      if (!labels.isEmpty()) {
                          QStringList names;
                          names.reserve(labels.size());
                          for (const auto &label : labels) {
                              names.append(QStringLiteral("`%1`").arg(label.toObject().value(QStringLiteral("name")).toString()));
                          }
                          md += i18n("标签：%1\n\n", names.join(QStringLiteral(" ")));
                      }

                      md += QStringLiteral("---\n\n");
                      md += body.trimmed().isEmpty() ? i18n("*作者没有写描述。*") : body;
                      if (!m_htmlUrl.isEmpty()) {
                          md += i18n("\n\n[在浏览器里查看完整讨论](%1)", m_htmlUrl);
                      }

                      m_baseMarkdown = md;
                      const int scroll = m_view->verticalScrollBar()->value();
                      m_view->setMarkdown(md);
                      m_view->verticalScrollBar()->setValue(scroll);

                      statusBar()->showMessage(comments > 0 ? i18n("%1 条评论", comments) : i18n("没有评论"), 4000);

                      if (comments > 0) {
                          loadComments();
                      }
                  });
}

void IssueWindow::loadComments()
{
    m_client->getAll(QStringLiteral("/repos/%1/issues/%2/comments").arg(m_repo).arg(m_number), 2,
                     [this](const QJsonArray &comments, const QString &error) {
                         if (!error.isEmpty() || comments.isEmpty()) {
                             return; // 评论是附加信息，拿不到就不打扰
                         }

                         QString md = m_baseMarkdown;
                         md += QStringLiteral("\n\n---\n\n");
                         md += i18n("## 评论（%1）\n\n", comments.size());

                         int index = 0;
                         for (const auto &value : comments) {
                             const QJsonObject comment = value.toObject();
                             ++index;
                             md += i18n("### %1 · %2\n\n",
                                        comment.value(QStringLiteral("user")).toObject().value(QStringLiteral("login")).toString(),
                                        humanDate(comment.value(QStringLiteral("created_at")).toString()));
                             md += comment.value(QStringLiteral("body")).toString().trimmed();
                             md += QStringLiteral("\n\n");
                         }

                         const int scroll = m_view->verticalScrollBar()->value();
                         m_view->setMarkdown(md);
                         m_view->verticalScrollBar()->setValue(scroll);
                     });
}

void IssueWindow::toggleState()
{
    if (!m_client->hasToken()) {
        KMessageBox::information(this, i18n("修改 Issue 状态需要访问令牌。"), i18n("需要令牌"));
        return;
    }
    const bool closing = m_state != QLatin1String("closed");
    const QString newState = closing ? QStringLiteral("closed") : QStringLiteral("open");
    const QString actionText = closing ? i18n("关闭") : i18n("重新打开");

    if (KMessageBox::questionTwoActions(this,
            i18n("即将<b>%1</b> %2 #%3。这个操作会真实改动远端仓库。",
                 actionText, m_repo, m_number),
            i18n("确认修改 Issue 状态"), KGuiItem(actionText), KGuiItem(i18n("取消")))
        != KMessageBox::PrimaryAction) {
        return;
    }

    m_client->patch(QStringLiteral("/repos/%1/issues/%2").arg(m_repo).arg(m_number),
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

void IssueWindow::postComment()
{
    if (!m_client->hasToken()) {
        KMessageBox::information(this, i18n("发表评论需要访问令牌，请先在「设置 → 设置访问令牌…」里填入。"),
                                 i18n("需要令牌"));
        return;
    }

    CommentComposeDialog dialog(i18n("评论将发表到 %1 #%2", m_repo, m_number), this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    const QString text = dialog.text();
    if (text.isEmpty()) {
        return;
    }

    if (KMessageBox::questionTwoActions(this,
            i18n("即将在 <b>%1 #%2</b> 发表评论：\n\n%3", m_repo, m_number, text.toHtmlEscaped()),
            i18n("确认发表评论"), KGuiItem(i18n("发表")), KGuiItem(i18n("取消")))
        != KMessageBox::PrimaryAction) {
        return;
    }

    m_client->post(QStringLiteral("/repos/%1/issues/%2/comments").arg(m_repo).arg(m_number),
                   QJsonObject{{QStringLiteral("body"), text}},
                   [this](const QJsonDocument &, const QString &error) {
                       if (error.isEmpty()) {
                           statusBar()->showMessage(i18n("评论已发表"), 5000);
                           reload();
                       } else {
                           KMessageBox::error(this, error, i18n("发表失败"));
                       }
                   });
}

void IssueWindow::copyLink()
{
    if (!m_htmlUrl.isEmpty()) {
        QGuiApplication::clipboard()->setText(m_htmlUrl);
        statusBar()->showMessage(i18n("已复制网页链接"), 3000);
    }
}

void IssueWindow::openInBrowser()
{
    if (!m_htmlUrl.isEmpty()) {
        QDesktopServices::openUrl(QUrl(m_htmlUrl));
    }
}

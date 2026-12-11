/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "profilewindow.h"

#include "githubclient.h"

#include <KActionCollection>
#include <KLocalizedString>
#include <KStandardAction>
#include <KToolBar>

#include <QAction>
#include <QBoxLayout>
#include <QDate>
#include <QDesktopServices>
#include <QGuiApplication>
#include <QPalette>
#include <QJsonArray>
#include <QJsonObject>
#include <QPointer>
#include <QHeaderView>
#include <QLabel>
#include <QPixmap>
#include <QSplitter>
#include <QStatusBar>
#include <QTextBrowser>
#include <QTreeWidget>
#include <QUrl>

ProfileWindow::ProfileWindow(GitHubClient *client, QWidget *parent)
    : KXmlGuiWindow(parent)
    , m_client(client)
{
    buildUi();
    setupActions();

    setWindowTitle(i18nc("@title:window", "我的主页"));
    setWindowIcon(QIcon::fromTheme(QStringLiteral("user-home")));
    setupGUI(Default, QStringLiteral("profileui.rc"));
    resize(1080, 780);

    reload();
}

void ProfileWindow::buildUi()
{
    auto *splitter = new QSplitter(Qt::Horizontal, this);

    // ---- 左：身份 + 贡献图 ----
    auto *left = new QWidget(splitter);
    auto *leftLayout = new QVBoxLayout(left);
    leftLayout->setContentsMargins(14, 14, 14, 14);
    leftLayout->setSpacing(10);

    m_avatar = new QLabel(left);
    m_avatar->setPixmap(QIcon::fromTheme(QStringLiteral("user-home")).pixmap(96, 96));
    m_avatar->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    leftLayout->addWidget(m_avatar);

    m_identity = new QLabel(i18n("加载中…"), left);
    m_identity->setWordWrap(true);
    m_identity->setTextInteractionFlags(Qt::TextBrowserInteraction);
    m_identity->setOpenExternalLinks(true);
    leftLayout->addWidget(m_identity);

    m_stats = new QLabel(left);
    m_stats->setWordWrap(true);
    leftLayout->addWidget(m_stats);

    auto *gridTitle = new QLabel(i18n("<b>最近活动</b><br><small>按天聚合 PushEvent（最近 300 条公开事件，非官方贡献图）</small>"), left);
    gridTitle->setWordWrap(true);
    leftLayout->addWidget(gridTitle);

    m_gridLabel = new QLabel(left);
    m_gridLabel->setWordWrap(false);
    m_gridLabel->setFont(QFont(QStringLiteral("monospace"), 9));
    leftLayout->addWidget(m_gridLabel);

    leftLayout->addStretch(1);
    splitter->addWidget(left);

    // ---- 右：个人 README + 仓库 ----
    auto *right = new QWidget(splitter);
    auto *rightLayout = new QVBoxLayout(right);
    rightLayout->setContentsMargins(0, 0, 0, 0);

    m_readme = new QTextBrowser(right);
    m_readme->setOpenExternalLinks(true);
    rightLayout->addWidget(m_readme, 2);

    m_repos = new QTreeWidget(right);
    m_repos->setColumnCount(3);
    m_repos->setHeaderLabels({i18n("仓库"), i18n("星标"), i18n("语言")});
    m_repos->setRootIsDecorated(false);
    m_repos->setAlternatingRowColors(true);
    m_repos->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    connect(m_repos, &QTreeWidget::itemActivated, this, &ProfileWindow::onRepoActivated);
    rightLayout->addWidget(m_repos, 1);

    splitter->addWidget(right);
    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes({340, 740});

    setCentralWidget(splitter);
}

void ProfileWindow::setupActions()
{
    auto *reloadAction = actionCollection()->addAction(QStringLiteral("reload"), this, &ProfileWindow::reload);
    reloadAction->setText(i18n("刷新"));
    reloadAction->setIcon(QIcon::fromTheme(QStringLiteral("view-refresh")));
    actionCollection()->setDefaultShortcut(reloadAction, QKeySequence::Refresh);
    KStandardAction::close(this, &QWidget::close, actionCollection());
}

void ProfileWindow::reload()
{
    m_readme->setMarkdown(i18n("*加载中…*"));
    m_repos->clear();
    m_gridLabel->setText(i18n("加载中…"));
    statusBar()->showMessage(i18n("正在读取个人信息…"));

    QPointer<ProfileWindow> guard(this);
    m_client->get(QStringLiteral("/user"), [this, guard](const QJsonDocument &doc, const QString &error) {
        if (!guard) return;
        if (!error.isEmpty() || !doc.isObject()) {
            m_identity->setText(i18n("读取失败：%1", error));
            return;
        }
        const QJsonObject user = doc.object();
        const QString login = user.value(QStringLiteral("login")).toString();
        const QString name = user.value(QStringLiteral("name")).toString();
        const QString bio = user.value(QStringLiteral("bio")).toString();
        const QString htmlUrl = user.value(QStringLiteral("html_url")).toString();
        const QString location = user.value(QStringLiteral("location")).toString();
        const QString blog = user.value(QStringLiteral("blog")).toString();
        const int repos = user.value(QStringLiteral("public_repos")).toInt();
        const int followers = user.value(QStringLiteral("followers")).toInt();
        const int following = user.value(QStringLiteral("following")).toInt();

        m_identity->setText(
            QStringLiteral("<h2>%1</h2><p>%2</p><p>%3</p>")
                .arg(name.isEmpty() ? login : name,
                     htmlUrl.isEmpty() ? login
                                       : QStringLiteral("<a href=\"%1\">@%2</a>").arg(htmlUrl, login),
                     bio.toHtmlEscaped()));

        QString stats = i18n("公开仓库 <b>%1</b> · 关注者 <b>%2</b> · 正在关注 <b>%3</b>",
                             repos, followers, following);
        if (!location.isEmpty()) {
            stats += QStringLiteral("<br>") + i18n("位置：%1", location.toHtmlEscaped());
        }
        if (!blog.isEmpty()) {
            stats += QStringLiteral("<br>") + i18n("主页：%1", blog.toHtmlEscaped());
        }
        m_stats->setText(stats);

        // 头像：用 download() 走原始字节，再存到临时文件
        const QString avatarUrl = user.value(QStringLiteral("avatar_url")).toString();
        if (!avatarUrl.isEmpty()) {
            m_client->download(avatarUrl, [this, guard](const QByteArray &data, const QString &) {
                if (!guard || data.isEmpty()) return;
                QPixmap pixmap;
                if (pixmap.loadFromData(data) && pixmap.width() >= 16) {
                    m_avatar->setPixmap(pixmap.scaled(96, 96, Qt::KeepAspectRatio,
                                                      Qt::SmoothTransformation));
                } else {
                    // 头像太小或解码失败：用首字母占位，避免出现色块
                    const QString initial = m_identity->text().isEmpty()
                        ? QStringLiteral("K") : QStringLiteral("S");
                    m_avatar->setText(QStringLiteral("<div style='font-size:36pt;color:#%1;'>%2</div>")
                                      .arg(QGuiApplication::palette().color(QPalette::Link).name().mid(1),
                                           initial));
                    m_avatar->setAlignment(Qt::AlignCenter);
                }
            });
        }

        // 个人 README：与用户名同名的仓库
        m_client->get(QStringLiteral("/repos/%1/%1/readme").arg(login),
                      [this, guard, login](const QJsonDocument &doc, const QString &) {
                          if (!guard) return;
                          if (doc.isObject()) {
                              const QByteArray raw = QByteArray::fromBase64(
                                  doc.object().value(QStringLiteral("content")).toString().toUtf8());
                              m_readme->setMarkdown(QString::fromUtf8(raw));
                          } else {
                              m_readme->setMarkdown(i18n("*%1 没有个人 README。*", login));
                          }
                      });

        // 公开仓库
        m_client->get(QStringLiteral("/users/%1/repos?per_page=100&sort=updated").arg(login),
                      [this, guard](const QJsonDocument &doc, const QString &) {
                          if (!guard || !doc.isArray()) return;
                          for (const auto &value : doc.array()) {
                              const QJsonObject repo = value.toObject();
                              auto *item = new QTreeWidgetItem(m_repos);
                              item->setText(0, repo.value(QStringLiteral("name")).toString());
                              item->setText(1, QString::number(
                                  repo.value(QStringLiteral("stargazers_count")).toInt()));
                              item->setText(2, repo.value(QStringLiteral("language")).toString());
                              item->setData(0, Qt::UserRole,
                                            repo.value(QStringLiteral("full_name")).toString());
                          }
                      });

        loadEvents(login);
        statusBar()->showMessage(i18n("已加载 %1 的资料", login), 4000);
    });
}

void ProfileWindow::loadEvents(const QString &login)
{
    QPointer<ProfileWindow> guard(this);
    m_client->get(QStringLiteral("/users/%1/events/public?per_page=100").arg(login),
                  [this, guard](const QJsonDocument &doc, const QString &) {
                      if (!guard) return;
                      m_activity.clear();
                      if (doc.isArray()) {
                          for (const auto &value : doc.array()) {
                              const QJsonObject event = value.toObject();
                              if (event.value(QStringLiteral("type")).toString()
                                  != QLatin1String("PushEvent")) {
                                  continue;
                              }
                              const QDate day = QDate::fromString(
                                  event.value(QStringLiteral("created_at")).toString().left(10),
                                  Qt::ISODate);
                              if (day.isValid()) {
                                  ++m_activity[day];
                              }
                          }
                      }
                      drawContributionGrid();
                  });
}

void ProfileWindow::drawContributionGrid()
{
    // 13 周 × 7 天，从今天往回推，跟 GitHub 草坪方向一致（列=周，行=星期）
    const QDate today = QDate::currentDate();
    const int endWeekday = today.dayOfWeek(); // 1=周一
    const QDate start = today.addDays(-(13 * 7 - (7 - endWeekday)));

    QString html;
    constexpr const char *LEVELS[] = {"⬛", "🟩", "🟩", "🟩", "🟩"}; // 占位，下面用彩色方块
    Q_UNUSED(LEVELS)

    html += QStringLiteral("<table cellspacing='2' cellpadding='0' style='font-family:monospace'>");
    for (int week = 0; week < 13; ++week) {
        html += QStringLiteral("<tr>");
        for (int day = 0; day < 7; ++day) {
            const QDate date = start.addDays(week * 7 + day);
            const int count = m_activity.value(date, 0);
            QString color;
            if (count <= 0) color = QStringLiteral("#ebedf0");
            else if (count == 1) color = QStringLiteral("#9be9a8");
            else if (count <= 3) color = QStringLiteral("#40c463");
            else if (count <= 6) color = QStringLiteral("#30a14e");
            else color = QStringLiteral("#216e39");
            html += QStringLiteral("<td width='11' height='11' bgcolor='%1' title='%2: %3 次提交'></td>")
                        .arg(color, date.toString(QStringLiteral("yyyy-MM-dd")))
                        .arg(count);
        }
        html += QStringLiteral("</tr>");
    }
    html += QStringLiteral("</table>");
    m_gridLabel->setText(html);
}

void ProfileWindow::onRepoActivated()
{
    auto *item = m_repos->currentItem();
    if (!item) return;
    const QString fullName = item->data(0, Qt::UserRole).toString();
    if (!fullName.isEmpty()) {
        QDesktopServices::openUrl(QUrl(QStringLiteral("https://github.com/%1").arg(fullName)));
    }
}

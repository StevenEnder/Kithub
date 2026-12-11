/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "repoworkspace.h"

#include "appconfig.h"
#include "githubclient.h"
#include "languagebar.h"
#include "notificationhelper.h"

#include <KLocalizedString>

#include <QBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPointer>
#include <QSplitter>
#include <QStatusBar>
#include <QTabWidget>
#include <QTextBrowser>
#include <QTreeWidget>

namespace
{
QString humanDate(const QString &iso)
{
    const QDateTime dt = QDateTime::fromString(iso, Qt::ISODate);
    if (!dt.isValid()) return QStringLiteral("—");
    return dt.toLocalTime().toString(QStringLiteral("MM-dd HH:mm"));
}
}

void RepoWorkspace::refresh()
{
    loadRepositories();
    loadNotifications();
    if (!m_currentRepo.isEmpty()) {
        loadRepository(m_currentRepo);
    }
}
void RepoWorkspace::loadRepositories()
{
    if (!m_client->hasToken()) {
        m_repos->clear();
        return;
    }

    m_statusBar->showMessage(i18n("正在获取仓库列表…"));
    QPointer<RepoWorkspace> guard(this);
    m_client->getAll(QStringLiteral("/user/repos?sort=pushed&affiliation=owner,collaborator,organization_member"),
                     3,
                     [this, guard](const QJsonArray &items, const QString &error) {
                         if (!guard) return;
                         if (!error.isEmpty()) {
                             m_statusBar->showMessage(error, 8000);
                             return;
                         }

                         m_repos->clear();
                         const QString previous = m_currentRepo.isEmpty() ? AppConfig::self()->lastRepo() : m_currentRepo;
                         QListWidgetItem *toSelect = nullptr;

                         for (const auto &value : items) {
                             const QJsonObject repo = value.toObject();
                             const QString fullName = repo.value(QStringLiteral("full_name")).toString();
                             if (fullName.isEmpty()) {
                                 continue;
                             }

                             auto *item = new QListWidgetItem(m_repos);
                             item->setText(fullName);
                             item->setData(Qt::UserRole, fullName);

                             QString tip = repo.value(QStringLiteral("description")).toString();
                             if (tip.isEmpty()) {
                                 tip = i18n("（无描述）");
                             }
                             const int stars = repo.value(QStringLiteral("stargazers_count")).toInt();
                             tip += QStringLiteral("\n★ %1").arg(stars);
                             if (repo.value(QStringLiteral("private")).toBool()) {
                                 tip += QStringLiteral("  ·  ") + i18n("私有");
                             }
                             item->setToolTip(tip);

                             if (repo.value(QStringLiteral("private")).toBool()) {
                                 item->setIcon(QIcon::fromTheme(QStringLiteral("security-high")));
                             }

                             if (fullName == previous) {
                                 toSelect = item;
                             }
                         }

                         m_statusBar->showMessage(i18n("共 %1 个仓库", m_repos->count()), 4000);
                         if (toSelect) {
                             m_repos->setCurrentItem(toSelect);
                             loadRepository(toSelect->data(Qt::UserRole).toString());
                         }
                     });
}
void RepoWorkspace::loadRepository(const QString &fullName)
{
    if (fullName.isEmpty()) {
        return;
    }
    m_currentRepo = fullName;
    Q_EMIT repositoryChanged(fullName);
    AppConfig::self()->setLastRepo(fullName);
    AppConfig::self()->save();

    m_issues->clear();
    m_pulls->clear();
    m_languageBar->setLanguages({});
    m_statusBar->showMessage(i18n("正在加载 %1 …", fullName));
    beginTask();
    beginTask();
    beginTask();
    beginTask();

    loadReadme(fullName);
    loadIssues(fullName);
    loadPullRequests(fullName);
    loadLanguages(fullName);
}
void RepoWorkspace::loadLanguages(const QString &fullName)
{
    QPointer<RepoWorkspace> guard(this);
    m_client->get(QStringLiteral("/repos/%1/languages").arg(fullName),
                  [this, guard](const QJsonDocument &doc, const QString &error) {
                      if (!guard) return;
                      if (error.isEmpty() && doc.isObject()) {
                          m_languageBar->setLanguages(doc.object());
                      }
                      endTask();
                  });
}
void RepoWorkspace::loadReadme(const QString &fullName)
{
    QString header = QStringLiteral("# %1\n\n").arg(fullName);

    QPointer<RepoWorkspace> guard(this);
    m_client->get(QStringLiteral("/repos/%1").arg(fullName), [this, guard, header, fullName](const QJsonDocument &doc, const QString &error) {
        if (!guard) return;
        if (!error.isEmpty() || !doc.isObject()) {
            showOverviewMarkdown(header + i18n("*仓库信息加载失败：%1*", error));
            endTask();
            return;
        }
        const QJsonObject repo = doc.object();
        const QString desc = repo.value(QStringLiteral("description")).toString();
        const QString lang = repo.value(QStringLiteral("language")).toString();
        const QString branch = repo.value(QStringLiteral("default_branch")).toString();
        const int stars = repo.value(QStringLiteral("stargazers_count")).toInt();
        const int forks = repo.value(QStringLiteral("forks_count")).toInt();
        const int openIssues = repo.value(QStringLiteral("open_issues_count")).toInt();
        const QString htmlUrl = repo.value(QStringLiteral("html_url")).toString();

        QString md = header;
        if (!desc.isEmpty()) {
            md += QStringLiteral("*%1*\n\n").arg(desc);
        }
        md += i18n("★ %1 · Fork %2 · 未关闭 %3 · `%4` · 默认分支 `%5`\n\n",
                   stars, forks, openIssues, lang.isEmpty() ? i18n("无语言") : lang, branch);
        md += QStringLiteral("---\n\n");
        md += i18n("[在浏览器里打开 %1](%2)\n\n", fullName, htmlUrl);

        m_client->get(QStringLiteral("/repos/%1/readme").arg(fullName),
                      [this, guard, md](const QJsonDocument &readmeDoc, const QString &readmeError) {
                          if (!guard) return;
                          if (!readmeError.isEmpty() || !readmeDoc.isObject()) {
                              showOverviewMarkdown(md + i18n("*这个仓库没有 README*"));
                              endTask();
                              return;
                          }
                          const QJsonObject obj = readmeDoc.object();
                          const QByteArray raw = QByteArray::fromBase64(obj.value(QStringLiteral("content")).toString().toUtf8());
                          const QString text = QString::fromUtf8(raw);
                          showOverviewMarkdown(md + text);
                          endTask();
                      });
    });
}
void RepoWorkspace::loadIssues(const QString &fullName)
{
    QPointer<RepoWorkspace> guard(this);
    m_client->getAll(QStringLiteral("/repos/%1/issues?state=open").arg(fullName), 2,
                     [this, guard](const QJsonArray &items, const QString &error) {
                         if (!guard) return;
                         if (!error.isEmpty()) {
                             m_statusBar->showMessage(error, 8000);
                             endTask();
                             return;
                         }
                         fillList(m_issues, items, false, false);
                         m_tabs->setTabText(1, i18n("Issues（%1）", m_issues->topLevelItemCount()));
                         endTask();
                     });
}
void RepoWorkspace::loadPullRequests(const QString &fullName)
{
    QPointer<RepoWorkspace> guard(this);
    m_client->getAll(QStringLiteral("/repos/%1/pulls?state=open").arg(fullName), 2,
                     [this, guard](const QJsonArray &items, const QString &error) {
                         if (!guard) return;
                         if (!error.isEmpty()) {
                             m_statusBar->showMessage(error, 8000);
                             endTask();
                             return;
                         }
                         fillList(m_pulls, items, true, false);
                         m_tabs->setTabText(2, i18n("拉取请求（%1）", m_pulls->topLevelItemCount()));
                         endTask();
                     });
}
void RepoWorkspace::loadNotifications()
{
    if (!m_client->hasToken()) {
        m_notifications->clear();
        return;
    }
    QPointer<RepoWorkspace> guard(this);
    m_client->getAll(QStringLiteral("/notifications?all=false"), 2,
                     [this, guard](const QJsonArray &items, const QString &error) {
                         if (!guard) return;
                         if (!error.isEmpty()) {
                             return; // 通知是附加信息，失败不打扰主流程
                         }
                         const int previousCount = m_lastNotificationCount;
                         fillList(m_notifications, items, false, true);
                         m_lastNotificationCount = m_notifications->topLevelItemCount();
                         m_tabs->setTabText(3, i18n("通知（%1）", m_lastNotificationCount));
                         // 只在数量增加时推送，刷新不重复打扰
                         if (m_lastNotificationCount > previousCount && previousCount >= 0) {
                             Q_EMIT newNotifications(m_lastNotificationCount - previousCount);
                         }
                     });
}
void RepoWorkspace::fillList(QTreeWidget *tree, const QJsonArray &items, bool onlyPullRequests, bool notifications)
{
    tree->clear();

    for (const auto &value : items) {
        const QJsonObject obj = value.toObject();

        if (notifications) {
            const QJsonObject subject = obj.value(QStringLiteral("subject")).toObject();
            const QJsonObject repo = obj.value(QStringLiteral("repository")).toObject();

            auto *item = new QTreeWidgetItem(tree);
            item->setText(0, repo.value(QStringLiteral("full_name")).toString());
            item->setText(1, subject.value(QStringLiteral("title")).toString());
            item->setText(2, obj.value(QStringLiteral("reason")).toString());
            item->setText(3, humanDate(obj.value(QStringLiteral("updated_at")).toString()));
            const QString repoName = repo.value(QStringLiteral("full_name")).toString();
            item->setData(0, Qt::UserRole, QStringLiteral("https://github.com/") + repoName);

            // subject.url 形如 https://api.github.com/repos/o/r/pulls/126 或 .../issues/128
            // 取末段数字即可；类型优先看 type 字段，再退回 URL 判断
            const QString subjectUrl = subject.value(QStringLiteral("url")).toString();
            const int number = subjectUrl.mid(subjectUrl.lastIndexOf(QLatin1Char('/')) + 1).toInt();
            const QString subjectType = subject.value(QStringLiteral("type")).toString();
            const bool isPullRequest = subjectType == QLatin1String("PullRequest")
                || subjectUrl.contains(QLatin1String("/pulls/"));

            item->setData(0, Qt::UserRole + 1, number);
            item->setData(0, Qt::UserRole + 2, repoName);
            item->setData(0, Qt::UserRole + 3, isPullRequest);
            continue;
        }

        // /issues 会把 PR 混进来（带 pull_request 字段），Issues 页要剔除；
        // /pulls 的返回天然全是 PR，没有这个字段，所以不能拿它当判据
        const bool markedAsPullRequest = obj.contains(QStringLiteral("pull_request"));
        if (!onlyPullRequests && markedAsPullRequest) {
            continue;
        }

        auto *item = new QTreeWidgetItem(tree);
        item->setText(0, QStringLiteral("#%1").arg(obj.value(QStringLiteral("number")).toInt()));
        item->setText(1, obj.value(QStringLiteral("title")).toString());
        item->setText(2, obj.value(QStringLiteral("user")).toObject().value(QStringLiteral("login")).toString());
        item->setText(3, humanDate(obj.value(QStringLiteral("updated_at")).toString()));
        item->setData(0, Qt::UserRole, obj.value(QStringLiteral("html_url")).toString());
        item->setData(0, Qt::UserRole + 1, obj.value(QStringLiteral("number")).toInt());

        if (obj.value(QStringLiteral("draft")).toBool()) {
            item->setText(1, i18n("%1（草稿）", item->text(1)));
        }
    }
}
void RepoWorkspace::showOverviewMarkdown(const QString &markdown)
{
    m_overview->setMarkdown(markdown);
}
void RepoWorkspace::onRepositoryActivated()
{
    auto *item = m_repos->currentItem();
    if (!item) {
        return;
    }
    loadRepository(item->data(Qt::UserRole).toString());
}
void RepoWorkspace::beginTask()
{
    if (m_pending++ == 0) {
        Q_EMIT busyChanged(true);
    }
}
void RepoWorkspace::endTask()
{
    if (--m_pending <= 0) {
        m_pending = 0;
        Q_EMIT busyChanged(false);
        m_statusBar->showMessage(i18n("就绪"), 2000);
    }
}

RepoWorkspace::RepoWorkspace(GitHubClient *client, QStatusBar *statusBar, QWidget *parent)
    : QWidget(parent)
    , m_client(client)
    , m_statusBar(statusBar)
{
    buildUi();
}

QString RepoWorkspace::currentRepo() const
{
    return m_currentRepo;
}

void RepoWorkspace::buildUi()
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);

    auto *splitter = new QSplitter(Qt::Horizontal, this);
    auto *leftPanel = new QWidget(splitter);
    auto *leftLayout = new QVBoxLayout(leftPanel);
    leftLayout->setContentsMargins(0, 0, 0, 0);

    m_filter = new QLineEdit(leftPanel);
    m_filter->setPlaceholderText(i18n("过滤仓库…"));
    m_filter->setClearButtonEnabled(true);
    leftLayout->addWidget(m_filter);

    m_repos = new QListWidget(leftPanel);
    m_repos->setAlternatingRowColors(true);
    m_repos->setUniformItemSizes(true);
    leftLayout->addWidget(m_repos, 1);

    connect(m_filter, &QLineEdit::textChanged, this, [this](const QString &needle) {
        for (int i = 0; i < m_repos->count(); ++i) {
            auto *item = m_repos->item(i);
            item->setHidden(!needle.isEmpty() && !item->text().contains(needle, Qt::CaseInsensitive));
        }
    });
    connect(m_repos, &QListWidget::itemActivated, this, &RepoWorkspace::onRepositoryActivated);
    connect(m_repos, &QListWidget::itemClicked, this, &RepoWorkspace::onRepositoryActivated);

    m_tabs = new QTabWidget(splitter);
    auto *overviewPane = new QWidget(m_tabs);
    auto *overviewLayout = new QVBoxLayout(overviewPane);
    overviewLayout->setContentsMargins(0, 0, 0, 0);
    m_languageBar = new LanguageBar(overviewPane);
    overviewLayout->addWidget(m_languageBar);
    m_overview = new QTextBrowser(overviewPane);
    m_overview->setOpenExternalLinks(true);
    overviewLayout->addWidget(m_overview, 1);
    m_tabs->addTab(overviewPane, i18n("概览"));

    const auto makeTree = [this](const QString &title, int tabIndex) {
        auto *tree = new QTreeWidget(m_tabs);
        tree->setRootIsDecorated(false);
        tree->setAlternatingRowColors(true);
        tree->setUniformRowHeights(true);
        tree->setColumnCount(4);
        tree->setHeaderLabels({i18n("编号"), i18n("标题"), i18n("作者"), i18n("更新")});
        tree->header()->setSectionResizeMode(1, QHeaderView::Stretch);
        tree->setSelectionMode(QAbstractItemView::SingleSelection);
        m_tabs->insertTab(tabIndex, tree, title);
        return tree;
    };
    m_issues = makeTree(i18n("Issues"), 1);
    m_pulls = makeTree(i18n("拉取请求"), 2);
    m_notifications = makeTree(i18n("通知"), 3);
    connect(m_issues, &QTreeWidget::itemActivated, this, &RepoWorkspace::onIssueActivated);
    connect(m_pulls, &QTreeWidget::itemActivated, this, &RepoWorkspace::onPullActivated);
    connect(m_notifications, &QTreeWidget::itemActivated, this, &RepoWorkspace::onNotificationActivated);

    splitter->addWidget(leftPanel);
    splitter->addWidget(m_tabs);
    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes({300, 800});
    layout->addWidget(splitter, 1);
}

void RepoWorkspace::selectTab(int index)
{
    if (index >= 0 && index < m_tabs->count()) {
        m_tabs->setCurrentIndex(index);
    }
}

void RepoWorkspace::onIssueActivated()
{
    auto *item = m_issues->currentItem();
    if (item) Q_EMIT openIssueRequested(item->data(0, Qt::UserRole + 1).toInt());
}

void RepoWorkspace::onPullActivated()
{
    auto *item = m_pulls->currentItem();
    if (item) Q_EMIT openPullRequestRequested(item->data(0, Qt::UserRole + 1).toInt());
}

void RepoWorkspace::onNotificationActivated()
{
    auto *item = m_notifications->currentItem();
    if (item) Q_EMIT openNotificationRequested(item);
}

QTreeWidgetItem *RepoWorkspace::currentIssuesItem() const { return m_issues ? m_issues->currentItem() : nullptr; }
QTreeWidgetItem *RepoWorkspace::currentPullsItem() const { return m_pulls ? m_pulls->currentItem() : nullptr; }
QTreeWidgetItem *RepoWorkspace::currentNotificationsItem() const { return m_notifications ? m_notifications->currentItem() : nullptr; }

void RepoWorkspace::setInitialRepo(const QString &repo)
{
    m_currentRepo = repo;
}

void RepoWorkspace::clearWorkspace()
{
    m_currentRepo.clear();
    Q_EMIT repositoryChanged(QString());
    m_repos->clear();
    m_issues->clear();
    m_pulls->clear();
    m_notifications->clear();
    m_languageBar->setLanguages({});
    m_overview->clear();
    m_tabs->setCurrentIndex(0);
    m_tabs->setTabText(1, i18n("Issues"));
    m_tabs->setTabText(2, i18n("拉取请求"));
    m_tabs->setTabText(3, i18n("通知"));
}

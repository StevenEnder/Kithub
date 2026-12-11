/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "searchwindow.h"

#include "githubclient.h"

#include <KActionCollection>
#include <KLocalizedString>
#include <KStandardAction>

#include <QAction>
#include <QBoxLayout>
#include <QComboBox>
#include <QDesktopServices>
#include <QFormLayout>
#include <QJsonArray>
#include <QJsonObject>
#include <QHeaderView>
#include <QLabel>
#include <QPointer>
#include <QLineEdit>
#include <QPushButton>
#include <QStatusBar>
#include <QTreeWidget>
#include <QUrl>

SearchWindow::SearchWindow(GitHubClient *client, QWidget *parent)
    : KXmlGuiWindow(parent)
    , m_client(client)
{
    buildUi();
    setupActions();

    setWindowTitle(i18nc("@title:window", "搜索仓库"));
    setWindowIcon(QIcon::fromTheme(QStringLiteral("edit-find")));
    setupGUI(Default, QStringLiteral("searchui.rc"));
    resize(1060, 720);
}

void SearchWindow::buildUi()
{
    auto *central = new QWidget(this);
    auto *layout = new QVBoxLayout(central);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->setSpacing(10);

    auto *formWidget = new QWidget(central);
    auto *form = new QFormLayout(formWidget);

    m_query = new QLineEdit(formWidget);
    m_query->setPlaceholderText(i18n("例如：kde client、lidar点云、markdown 编辑器"));
    m_query->setClearButtonEnabled(true);
    connect(m_query, &QLineEdit::returnPressed, this, &SearchWindow::search);
    form->addRow(i18n("关键词："), m_query);

    auto *filters = new QWidget(formWidget);
    auto *filterLayout = new QHBoxLayout(filters);
    filterLayout->setContentsMargins(0, 0, 0, 0);
    filterLayout->setSpacing(12);

    m_language = new QComboBox(filters);
    m_language->addItem(i18n("所有语言"), QString());
    for (const auto &lang : {QStringLiteral("C++"), QStringLiteral("Python"),
                             QStringLiteral("JavaScript"), QStringLiteral("TypeScript"),
                             QStringLiteral("Rust"), QStringLiteral("Go"),
                             QStringLiteral("Java"), QStringLiteral("QML"),
                             QStringLiteral("Markdown"), QStringLiteral("Shell")}) {
        m_language->addItem(lang, lang);
    }
    filterLayout->addWidget(new QLabel(i18n("语言："), filters));
    filterLayout->addWidget(m_language, 1);

    m_minStars = new QComboBox(filters);
    m_minStars->addItem(i18n("不限 star"), QString());
    m_minStars->addItem(i18n("≥ 10"), QStringLiteral("10"));
    m_minStars->addItem(i18n("≥ 100"), QStringLiteral("100"));
    m_minStars->addItem(i18n("≥ 1000"), QStringLiteral("1000"));
    filterLayout->addWidget(new QLabel(i18n("热度："), filters));
    filterLayout->addWidget(m_minStars, 1);

    m_sort = new QComboBox(filters);
    m_sort->addItem(i18n("最佳匹配"), QString());
    m_sort->addItem(i18n("最多星标"), QStringLiteral("stars"));
    m_sort->addItem(i18n("最近更新"), QStringLiteral("updated"));
    filterLayout->addWidget(new QLabel(i18n("排序："), filters));
    filterLayout->addWidget(m_sort, 1);

    m_topic = new QLineEdit(filters);
    m_topic->setPlaceholderText(i18n("topic:kde 之类"));
    filterLayout->addWidget(new QLabel(i18n("主题："), filters));
    filterLayout->addWidget(m_topic, 1);

    form->addRow(QString(), filters);
    layout->addWidget(formWidget);

    auto *buttonRow = new QWidget(central);
    auto *buttonLayout = new QHBoxLayout(buttonRow);
    buttonLayout->setContentsMargins(0, 0, 0, 0);
    auto *searchButton = new QPushButton(QIcon::fromTheme(QStringLiteral("edit-find")),
                                         i18n("搜索"), buttonRow);
    connect(searchButton, &QPushButton::clicked, this, &SearchWindow::search);
    buttonLayout->addWidget(searchButton);
    buttonLayout->addStretch(1);
    m_status = new QLabel(buttonRow);
    buttonLayout->addWidget(m_status);
    layout->addWidget(buttonRow);

    m_results = new QTreeWidget(central);
    m_results->setColumnCount(5);
    m_results->setHeaderLabels({i18n("仓库"), i18n("星标"), i18n("语言"), i18n("更新"), i18n("描述")});
    m_results->setRootIsDecorated(false);
    m_results->setAlternatingRowColors(true);
    m_results->setSortingEnabled(true);
    m_results->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_results->header()->setSectionResizeMode(4, QHeaderView::Stretch);
    connect(m_results, &QTreeWidget::itemActivated, this, &SearchWindow::onResultActivated);
    layout->addWidget(m_results, 1);

    setCentralWidget(central);
}

void SearchWindow::setupActions()
{
    auto *searchAction = actionCollection()->addAction(QStringLiteral("search"), this, &SearchWindow::search);
    searchAction->setText(i18n("搜索"));
    searchAction->setIcon(QIcon::fromTheme(QStringLiteral("edit-find")));
    actionCollection()->setDefaultShortcut(searchAction, QKeySequence::Find);
    KStandardAction::close(this, &QWidget::close, actionCollection());
}

void SearchWindow::search()
{
    if (m_busy) return;
    QString q = m_query->text().trimmed();
    if (q.isEmpty()) {
        m_status->setText(i18n("请输入关键词。"));
        return;
    }

    const QString language = m_language->currentData().toString();
    const QString stars = m_minStars->currentData().toString();
    const QString sort = m_sort->currentData().toString();
    const QString topic = m_topic->text().trimmed();

    if (!language.isEmpty()) q += QStringLiteral(" language:") + language;
    if (!stars.isEmpty()) q += QStringLiteral(" stars:>=") + stars;
    if (!topic.isEmpty()) {
        // 用户可能输入 topic:kde 或裸 kde，统一成 topic:xxx
        const QString t = topic.startsWith(QLatin1String("topic:")) ? topic
                                                                    : QStringLiteral("topic:") + topic;
        q += QLatin1Char(' ') + t;
    }

    QString path = QStringLiteral("/search/repositories?q=%1&per_page=100")
                       .arg(QString::fromUtf8(QUrl::toPercentEncoding(q)));
    if (!sort.isEmpty()) path += QStringLiteral("&sort=") + sort;
    path += QStringLiteral("&order=desc");

    m_busy = true;
    m_status->setText(i18n("搜索中…"));
    m_results->clear();

    QPointer<SearchWindow> guard(this);
    m_client->get(path, [this, guard](const QJsonDocument &doc, const QString &error) {
        if (!guard) return;
        m_busy = false;
        if (!error.isEmpty() || !doc.isObject()) {
            m_status->setText(i18n("搜索失败：%1", error));
            statusBar()->showMessage(i18n("搜索失败"), 6000);
            return;
        }
        const int total = doc.object().value(QStringLiteral("total_count")).toInt();
        const QJsonArray items = doc.object().value(QStringLiteral("items")).toArray();
        for (const auto &value : items) {
            const QJsonObject repo = value.toObject();
            auto *item = new QTreeWidgetItem(m_results);
            item->setText(0, repo.value(QStringLiteral("full_name")).toString());
            item->setText(1, QString::number(repo.value(QStringLiteral("stargazers_count")).toInt()));
            item->setText(2, repo.value(QStringLiteral("language")).toString());
            item->setText(3, repo.value(QStringLiteral("pushed_at")).toString().left(10));
            item->setText(4, repo.value(QStringLiteral("description")).toString());
            item->setData(0, Qt::UserRole, repo.value(QStringLiteral("html_url")).toString());
        }
        m_status->setText(i18n("共 %1 个结果，显示 %2 个", total, items.size()));
        statusBar()->showMessage(i18n("搜索完成：%1 个结果", total), 5000);
    });
}

void SearchWindow::onResultActivated(QTreeWidgetItem *item, int)
{
    if (!item) return;
    const QString url = item->data(0, Qt::UserRole).toString();
    if (!url.isEmpty()) {
        QDesktopServices::openUrl(QUrl(url));
    }
}


void SearchWindow::searchForSelfTest(const QString &query)
{
    m_query->setText(query);
    search();
}

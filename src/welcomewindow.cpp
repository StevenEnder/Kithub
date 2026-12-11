/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "welcomewindow.h"

#include "appconfig.h"
#include "githubclient.h"
#include "tokenstore.h"

#include <KActionCollection>
#include <KLocalizedString>
#include <KStandardAction>
#include <KToolBar>

#include <QAction>
#include <QBoxLayout>
#include <QFrame>
#include <QGuiApplication>
#include <QIcon>
#include <QLabel>
#include <QListWidget>
#include <QPointer>
#include <QPushButton>
#include <QStatusBar>
#include <QInputDialog>
#include <QJsonObject>
#include <QTimer>

WelcomeWindow::WelcomeWindow(GitHubClient *client, QWidget *parent)
    : KXmlGuiWindow(parent)
    , m_client(client)
{
    buildUi();
    setupActions();

    setWindowTitle(i18nc("@title:window", "欢迎使用 Kithub"));
    setWindowIcon(QIcon::fromTheme(QStringLiteral("io.github.kithub")));
    setupGUI(Default, QStringLiteral("welcomeui.rc"));
    resize(920, 620);

    loadRecents();
    refresh();
}

void WelcomeWindow::buildUi()
{
    auto *central = new QWidget(this);
    auto *outer = new QHBoxLayout(central);
    outer->setContentsMargins(24, 20, 24, 20);
    outer->setSpacing(28);

    // ---- 左侧：品牌 + 快捷操作 ----
    auto *left = new QVBoxLayout;
    left->setSpacing(10);

    auto *logo = new QLabel(central);
    logo->setPixmap(QIcon::fromTheme(QStringLiteral("io.github.kithub"))
                        .pixmap(96, 96));
    logo->setAlignment(Qt::AlignCenter);
    left->addWidget(logo);

    auto *title = new QLabel(i18n("<h1>Kithub</h1>"), central);
    title->setAlignment(Qt::AlignCenter);
    left->addWidget(title);

    auto *sub = new QLabel(i18n("原生 KDE GitHub 客户端<br>在线协作 + 本地 Git"), central);
    sub->setAlignment(Qt::AlignCenter);
    sub->setWordWrap(true);
    left->addWidget(sub);

    left->addSpacing(18);

    const auto addButton = [this, left, central](const QString &text, const QString &icon,
                                        void (WelcomeWindow::*slot)()) {
        auto *button = new QPushButton(QIcon::fromTheme(icon), text, central);
        button->setMinimumHeight(38);
        connect(button, &QPushButton::clicked, this, slot);
        left->addWidget(button);
    };
    addButton(i18n("打开仓库…"), QStringLiteral("folder-open"), &WelcomeWindow::openRepositoryDialog);
    addButton(i18n("搜索仓库…"), QStringLiteral("edit-find"), &WelcomeWindow::openSearch);
    addButton(i18n("我的主页"), QStringLiteral("user-home"), &WelcomeWindow::openProfile);
    addButton(i18n("打开本地仓库…"), QStringLiteral("repository"), &WelcomeWindow::openLocalRepository);
    addButton(i18n("设置访问令牌…"), QStringLiteral("configure"), &WelcomeWindow::configureToken);

    left->addStretch(1);
    outer->addLayout(left, 0);

    // 分隔线
    auto *line = new QFrame(central);
    line->setFrameShape(QFrame::VLine);
    line->setFrameShadow(QFrame::Sunken);
    outer->addWidget(line);

    // ---- 右侧：最近仓库 + 状态 ----
    auto *right = new QVBoxLayout;
    right->setSpacing(12);

    m_loginLabel = new QLabel(i18n("<b>登录状态</b>"), central);
    right->addWidget(m_loginLabel);

    auto *recentTitle = new QLabel(i18n("<b>最近的仓库</b>"), central);
    right->addWidget(recentTitle);

    m_recentList = new QListWidget(central);
    m_recentList->setAlternatingRowColors(true);
    connect(m_recentList, &QListWidget::itemActivated, this, &WelcomeWindow::openRecent);
    connect(m_recentList, &QListWidget::itemClicked, this, &WelcomeWindow::openRecent);
    right->addWidget(m_recentList, 1);

    m_statusLabel = new QLabel(central);
    m_statusLabel->setWordWrap(true);
    right->addWidget(m_statusLabel);

    outer->addLayout(right, 1);

    setCentralWidget(central);
}

void WelcomeWindow::setupActions()
{
    auto *refreshAction = actionCollection()->addAction(QStringLiteral("reload"), this, &WelcomeWindow::refresh);
    refreshAction->setText(i18n("刷新"));
    refreshAction->setIcon(QIcon::fromTheme(QStringLiteral("view-refresh")));

    KStandardAction::close(this, &QWidget::close, actionCollection());
}

void WelcomeWindow::loadRecents()
{
    m_recentList->clear();
    const QStringList recents = AppConfig::self()->recentRepos();
    if (recents.isEmpty()) {
        auto *item = new QListWidgetItem(m_recentList);
        item->setText(i18n("还没有打开过仓库。用左侧「打开仓库…」开始。"));
        item->setFlags(item->flags() & ~Qt::ItemIsEnabled);
        return;
    }
    for (const QString &repo : recents) {
        auto *item = new QListWidgetItem(m_recentList);
        item->setText(repo);
        item->setIcon(QIcon::fromTheme(QStringLiteral("folder-github")));
        item->setToolTip(i18n("打开 %1", repo));
    }
}

void WelcomeWindow::refresh()
{
    if (m_client->hasToken()) {
        m_loginLabel->setText(i18n("<b>登录状态</b>：已配置令牌"));
        m_statusLabel->setText(i18n("带令牌可用 5000 次/小时配额。点「我的主页」查看你的资料与贡献。"));
        // 用 QPointer：窗口可能在请求在途时被关闭（比如用户从欢迎页打开了仓库），
        // 回调里直接访问 this 的成员会段错误。
        QPointer<WelcomeWindow> guard(this);
        m_client->get(QStringLiteral("/user"), [guard](const QJsonDocument &doc, const QString &error) {
            if (!guard) return;
            if (error.isEmpty() && doc.isObject()) {
                const QString login = doc.object().value(QStringLiteral("login")).toString();
                guard->m_loginLabel->setText(i18n("<b>登录状态</b>：%1", login));
            }
        });
    } else {
        m_loginLabel->setText(i18n("<b>登录状态</b>：未登录（匿名 60 次/小时）"));
        m_statusLabel->setText(i18n("未登录也能看公开仓库；配置令牌后可看私有仓库、通知与写操作。"));
    }
}

void WelcomeWindow::openRecent(QListWidgetItem *item)
{
    if (!item || item->text().isEmpty()) {
        return;
    }
    Q_EMIT requestOpenRepository(item->text());
}

void WelcomeWindow::openRepositoryDialog()
{
    bool ok = false;
    const QString name = QInputDialog::getText(this, i18n("打开仓库"),
        i18n("仓库名（格式 owner/repo）："), QLineEdit::Normal, QString(), &ok);
    if (ok && !name.trimmed().isEmpty()) {
        Q_EMIT requestOpenRepository(name.trimmed());
    }
}

void WelcomeWindow::openLocalRepository()
{
    Q_EMIT requestOpenRepository(QString()); // 空字符串表示打开本地仓库
}

void WelcomeWindow::configureToken()
{
    bool ok = false;
    const QString token = QInputDialog::getText(this, i18n("设置访问令牌"),
        i18n("粘贴 GitHub 访问令牌："), QLineEdit::Password, QString(), &ok);
    if (ok && !token.trimmed().isEmpty()) {
        m_client->setToken(token.trimmed());
        TokenStore::save(token.trimmed());
        refresh();
    }
}

void WelcomeWindow::openProfile()
{
    Q_EMIT requestProfile();
}

void WelcomeWindow::openSearch()
{
    Q_EMIT requestSearch();
}

void WelcomeWindow::openLastLocal()
{
    const QString dir = AppConfig::self()->lastLocalRepo();
    if (!dir.isEmpty()) {
        Q_EMIT requestOpenRepository(dir);
    }
}

/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "releasewindow.h"

#include "githubclient.h"

#include <KActionCollection>
#include <KLocalizedString>
#include <KMessageBox>
#include <KStandardAction>
#include <KToolBar>

#include <QAction>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QHeaderView>
#include <QJsonObject>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QSaveFile>
#include <QSplitter>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTextBrowser>
#include <QTreeWidget>
#include <QUrl>
#include <QPointer>
#include <QVBoxLayout>

namespace
{
QString humanDate(const QString &iso)
{
    const QDateTime dt = QDateTime::fromString(iso, Qt::ISODate);
    return dt.isValid() ? dt.toLocalTime().toString(QStringLiteral("yyyy-MM-dd HH:mm")) : QStringLiteral("—");
}

QString humanSize(qint64 bytes)
{
    if (bytes <= 0) {
        return QStringLiteral("—");
    }
    const char *units[] = {"B", "KB", "MB", "GB"};
    int unit = 0;
    double value = bytes;
    while (value >= 1024.0 && unit < 3) {
        value /= 1024.0;
        ++unit;
    }
    return QStringLiteral("%1 %2").arg(value, 0, 'f', unit == 0 ? 0 : 1)
        .arg(QString::fromLatin1(units[unit]));
}
}

ReleaseWindow::ReleaseWindow(GitHubClient *client, const QString &repo, QWidget *parent)
    : KXmlGuiWindow(parent)
    , m_client(client)
    , m_repo(repo)
{
    buildUi();
    setupActions();

    setWindowTitle(i18n("Release / 下载 — %1", repo));
    setupGUI(Default, QStringLiteral("releaseui.rc"));
    resize(1060, 760);

    reload();
}

void ReleaseWindow::buildUi()
{
    auto *splitter = new QSplitter(Qt::Vertical, this);

    // 上半：Release 列表 + 发布说明
    auto *top = new QSplitter(Qt::Horizontal, splitter);

    m_releaseList = new QListWidget(top);
    m_releaseList->setAlternatingRowColors(true);
    m_releaseList->setUniformItemSizes(true);
    connect(m_releaseList, &QListWidget::currentRowChanged, this,
            [this](int) { onReleaseSelected(m_releaseList->currentItem(), nullptr); });

    m_detail = new QTextBrowser(top);
    m_detail->setOpenExternalLinks(true);

    top->addWidget(m_releaseList);
    top->addWidget(m_detail);
    top->setStretchFactor(0, 0);
    top->setStretchFactor(1, 1);
    top->setSizes({320, 740});

    splitter->addWidget(top);

    // 下半：assets 列表
    auto *bottomPane = new QWidget(splitter);
    auto *bottomLayout = new QVBoxLayout(bottomPane);
    bottomLayout->setContentsMargins(0, 0, 0, 0);

    m_summary = new QLabel(i18n("选择一个 Release 查看可下载文件"), bottomPane);
    bottomLayout->addWidget(m_summary);

    m_assets = new QTreeWidget(bottomPane);
    m_assets->setRootIsDecorated(false);
    m_assets->setAlternatingRowColors(true);
    m_assets->setUniformRowHeights(true);
    m_assets->setColumnCount(4);
    m_assets->setHeaderLabels({i18n("文件"), i18n("大小"), i18n("下载数"), i18n("类型")});
    m_assets->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    connect(m_assets, &QTreeWidget::itemActivated, this, [this]() { downloadAsset(); });
    bottomLayout->addWidget(m_assets, 1);

    m_downloadButton = new QPushButton(QIcon::fromTheme(QStringLiteral("download")),
                                       i18n("下载选中文件…"), bottomPane);
    connect(m_downloadButton, &QPushButton::clicked, this, &ReleaseWindow::downloadAsset);
    bottomLayout->addWidget(m_downloadButton);

    splitter->addWidget(bottomPane);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes({300, 400});

    setCentralWidget(splitter);
}

void ReleaseWindow::setupActions()
{
    auto *reloadAction = actionCollection()->addAction(QStringLiteral("reload"), this, &ReleaseWindow::reload);
    reloadAction->setText(i18n("刷新"));
    reloadAction->setIcon(QIcon::fromTheme(QStringLiteral("view-refresh")));
    actionCollection()->setDefaultShortcut(reloadAction, QKeySequence::Refresh);

    auto *downloadAction = actionCollection()->addAction(QStringLiteral("download_asset"), this, &ReleaseWindow::downloadAsset);
    downloadAction->setText(i18n("下载文件…"));
    downloadAction->setIcon(QIcon::fromTheme(QStringLiteral("download")));
    actionCollection()->setDefaultShortcut(downloadAction, QKeySequence(QStringLiteral("Ctrl+D")));

    auto *browserAction = actionCollection()->addAction(QStringLiteral("open_asset"), this, &ReleaseWindow::openAssetInBrowser);
    browserAction->setText(i18n("在浏览器下载"));
    browserAction->setIcon(QIcon::fromTheme(QStringLiteral("applications-internet")));

    auto *releaseBrowserAction = actionCollection()->addAction(QStringLiteral("open_release"), this, &ReleaseWindow::openReleaseInBrowser);
    releaseBrowserAction->setText(i18n("在浏览器打开 Release"));
    releaseBrowserAction->setIcon(QIcon::fromTheme(QStringLiteral("internet-services")));

    KStandardAction::close(this, &QWidget::close, actionCollection());
}

void ReleaseWindow::setBusy(bool busy)
{
    m_busy = busy;
    m_downloadButton->setEnabled(!busy);
}

void ReleaseWindow::reload()
{
    m_releaseList->clear();
    m_assets->clear();
    m_detail->setMarkdown(i18n("*选择左侧 Release 查看发布说明*"));
    m_summary->setText(i18n("加载中…"));

    QPointer<ReleaseWindow> guard(this);
    m_client->getAll(QStringLiteral("/repos/%1/releases").arg(m_repo), 2,
                     [this, guard](const QJsonArray &items, const QString &error) {
                         if (!guard) return;
                         if (!error.isEmpty()) {
                             m_summary->setText(i18n("加载失败：%1", error));
                             return;
                         }
                         m_releases = items;
                         for (const auto &value : items) {
                             const QJsonObject release = value.toObject();
                             const QString tag = release.value(QStringLiteral("tag_name")).toString();
                             const QString name = release.value(QStringLiteral("name")).toString();
                             const bool draft = release.value(QStringLiteral("draft")).toBool();
                             const bool prerelease = release.value(QStringLiteral("prerelease")).toBool();
                             QString label = tag.isEmpty() ? (name.isEmpty() ? i18n("（无标题）") : name)
                                                           : tag;
                             if (prerelease) {
                                 label += QStringLiteral(" · pre");
                             }
                             if (draft) {
                                 label += QStringLiteral(" · draft");
                             }
                             auto *item = new QListWidgetItem(m_releaseList);
                             item->setText(label);
                             item->setToolTip(i18n("%1 · %2", name, humanDate(
                                 release.value(QStringLiteral("published_at")).toString())));
                         }
                         m_summary->setText(i18n("%1 个 Release", m_releaseList->count()));
                         if (m_releaseList->count() > 0) {
                             m_releaseList->setCurrentRow(0);
                         }
                     });
}

void ReleaseWindow::onReleaseSelected(QListWidgetItem *current, QListWidgetItem *)
{
    m_assets->clear();
    if (!current) {
        return;
    }
    const int row = m_releaseList->row(current);
    if (row < 0 || row >= m_releases.size()) {
        return;
    }
    m_currentIndex = row;

    const QJsonObject release = m_releases.at(row).toObject();
    const QString tag = release.value(QStringLiteral("tag_name")).toString();
    const QString name = release.value(QStringLiteral("name")).toString();
    const QString author = release.value(QStringLiteral("author")).toObject()
                               .value(QStringLiteral("login")).toString();
    const QString body = release.value(QStringLiteral("body")).toString().trimmed();
    const QString htmlUrl = release.value(QStringLiteral("html_url")).toString();
    m_currentHtmlUrl = htmlUrl;

    QString md = QStringLiteral("# %1 %2\n\n").arg(name.isEmpty() ? tag : name, tag);
    md += i18n("**%1** · 发布于 %2\n\n", author,
               humanDate(release.value(QStringLiteral("published_at")).toString()));
    md += body.isEmpty() ? i18n("*没有发布说明。*") : body;
    if (!htmlUrl.isEmpty()) {
        md += QStringLiteral("\n\n[") + i18n("在浏览器查看") + QStringLiteral("](") + htmlUrl + QStringLiteral(")");
    }
    m_detail->setMarkdown(md);

    const QJsonArray assets = release.value(QStringLiteral("assets")).toArray();
    for (const auto &value : assets) {
        const QJsonObject asset = value.toObject();
        auto *item = new QTreeWidgetItem(m_assets);
        item->setText(0, asset.value(QStringLiteral("name")).toString());
        item->setText(1, humanSize(asset.value(QStringLiteral("size")).toInteger()));
        item->setText(2, QString::number(asset.value(QStringLiteral("download_count")).toInteger()));
        item->setText(3, asset.value(QStringLiteral("content_type")).toString());
        item->setData(0, Qt::UserRole, asset.value(QStringLiteral("browser_download_url")).toString());
        item->setData(0, Qt::UserRole + 1, asset.value(QStringLiteral("name")).toString());
    }
    m_summary->setText(i18n("%1 · %2 个可下载文件", tag, assets.size()));
}

void ReleaseWindow::downloadAsset()
{
    if (m_busy) {
        return;
    }
    auto *item = m_assets->currentItem();
    if (!item) {
        KMessageBox::information(this, i18n("请先选一个文件。"));
        return;
    }
    const QString url = item->data(0, Qt::UserRole).toString();
    if (url.isEmpty()) {
        KMessageBox::information(this, i18n("这个文件没有下载地址。"));
        return;
    }

    const QString fileName = item->data(0, Qt::UserRole + 1).toString();
    const QString target = QFileDialog::getSaveFileName(this, i18n("保存到"),
        QDir(QStandardPaths::writableLocation(QStandardPaths::DownloadLocation)).filePath(fileName));
    if (target.isEmpty()) {
        return;
    }

    setBusy(true);
    statusBar()->showMessage(i18n("正在下载 %1 …", fileName));
    QPointer<ReleaseWindow> guard(this);
    m_client->download(url, [this, guard, target, fileName](const QByteArray &data, const QString &error) {
        if (!guard) return;
        setBusy(false);
        if (!error.isEmpty()) {
            KMessageBox::error(this, error, i18n("下载失败"));
            return;
        }
        QSaveFile file(target);
        if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit()) {
            KMessageBox::error(this, i18n("写入文件失败：%1", target));
            return;
        }
        statusBar()->showMessage(i18n("已保存：%1（%2）", target, humanSize(data.size())), 6000);
    });
}

void ReleaseWindow::openAssetInBrowser()
{
    auto *item = m_assets->currentItem();
    if (item) {
        const QString url = item->data(0, Qt::UserRole).toString();
        if (!url.isEmpty()) {
            QDesktopServices::openUrl(QUrl(url));
        }
    }
}

void ReleaseWindow::openReleaseInBrowser()
{
    if (!m_currentHtmlUrl.isEmpty()) {
        QDesktopServices::openUrl(QUrl(m_currentHtmlUrl));
    }
}

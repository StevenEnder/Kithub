/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <KXmlGuiWindow>

#include <QJsonArray>
#include <QString>

class GitHubClient;
class QLabel;
class QListWidget;
class QListWidgetItem;
class QPushButton;
class QTextBrowser;
class QTreeWidget;
class QTreeWidgetItem;

/**
 * Release / Package 查看与下载窗口。
 *
 * GitHub 把二进制分发包挂在 Release 的 assets 上（安装包、源码压缩包、固件等），
 * "下载 package" 实际就是下载 release asset。所以一个窗口同时覆盖两件事：
 * 左列 Release（tag / 名称 / 时间），右上发布说明，右下 assets 列表。
 *
 * 下载走 GitHubClient::download()——GET 原始字节，不经过 JSON 解析。
 */
class ReleaseWindow : public KXmlGuiWindow
{
    Q_OBJECT

public:
    ReleaseWindow(GitHubClient *client, const QString &repo, QWidget *parent = nullptr);

private Q_SLOTS:
    void reload();
    void onReleaseSelected(QListWidgetItem *current, QListWidgetItem *previous);
    void downloadAsset();
    void openAssetInBrowser();
    void openReleaseInBrowser();

private:
    void buildUi();
    void setupActions();
    void setBusy(bool busy);

    GitHubClient *m_client;
    QString m_repo;
    QJsonArray m_releases;
    QString m_currentHtmlUrl;
    int m_currentIndex = -1;
    bool m_busy = false;

    QListWidget *m_releaseList = nullptr;
    QTextBrowser *m_detail = nullptr;
    QTreeWidget *m_assets = nullptr;
    QPushButton *m_downloadButton = nullptr;
    QLabel *m_summary = nullptr;
};

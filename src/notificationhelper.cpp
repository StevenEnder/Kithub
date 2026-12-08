/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "notificationhelper.h"

#include "appconfig.h"

#include <KLocalizedString>
#include <KNotification>

#include <QGuiApplication>

bool NotificationHelper::enabled()
{
    return AppConfig::self()->systemNotifications();
}

void NotificationHelper::setEnabled(bool enabled)
{
    AppConfig::self()->setSystemNotifications(enabled);
    AppConfig::self()->save();
}

void NotificationHelper::newNotifications(int count)
{
    if (!enabled() || count <= 0) {
        return;
    }
    auto *notification = new KNotification(QStringLiteral("new-notifications"));
    notification->setTitle(i18n("Kithub"));
    notification->setText(i18np("你有 1 条新通知", "你有 %1 条新通知", count));
    notification->setIconName(QStringLiteral("io.github.kithub"));
    notification->sendEvent();
}

void NotificationHelper::writeSucceeded(const QString &what)
{
    if (!enabled()) {
        return;
    }
    auto *notification = new KNotification(QStringLiteral("write-succeeded"));
    notification->setTitle(i18n("Kithub"));
    notification->setText(i18n("%1 已成功提交", what));
    notification->setIconName(QStringLiteral("dialog-ok-apply"));
    notification->sendEvent();
}

void NotificationHelper::writeFailed(const QString &what, const QString &error)
{
    if (!enabled()) {
        return;
    }
    auto *notification = new KNotification(QStringLiteral("write-failed"));
    notification->setTitle(i18n("Kithub"));
    notification->setText(i18n("%1 失败：%2", what, error.left(80)));
    notification->setIconName(QStringLiteral("dialog-warning"));
    notification->sendEvent();
}

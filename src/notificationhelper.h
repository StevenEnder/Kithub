/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <QString>

/**
 * KDE 通知中心集成的薄封装。
 *
 * 只在"新内容到达"时推送——刷新页面不算，否则每次刷新都弹会很烦。
 * 是否启用由 AppConfig::notifySystem() 控制（设置菜单可切换）。
 */
class NotificationHelper
{
public:
    /** 通知中心有新通知时调用；count 是总数 */
    static void newNotifications(int count);

    /** 写操作完成时调用 */
    static void writeSucceeded(const QString &what);

    /** 写操作失败时调用 */
    static void writeFailed(const QString &what, const QString &error);

    static bool enabled();
    static void setEnabled(bool enabled);
};

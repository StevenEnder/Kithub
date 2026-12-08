/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <QString>

/**
 * 访问令牌的存取。
 *
 * 存储策略（和 gh CLI 一致，先能跑再谈加密）：
 *  1. 环境变量 KITHUB_TOKEN / GITHUB_TOKEN 优先（CI、临时调试用）
 *  2. 否则读 $XDG_CONFIG_HOME/kithub/token，权限 0600（仅本人可读）
 *
 * 为什么第一版不上 KWallet：KWallet 打开是异步的，首次使用要弹解锁框，
 * 在无 KDE 会话（ssh、容器）里会卡住。等 v0.2 UI 稳定后再接，接口已经隔离在这层。
 */
class TokenStore
{
public:
    static QString load();
    static bool save(const QString &token);
    static void clear();

    /** 令牌所在的配置文件路径，用于在界面上告诉用户「存在哪」 */
    static QString filePath();

private:
    static QString envToken();
};

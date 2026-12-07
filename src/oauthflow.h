/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <QObject>
#include <QString>

class GitHubClient;

/**
 * GitHub OAuth Device Flow：不用手贴 token，浏览器授权即可。
 *
 * 流程（GitHub 官方文档）：
 * 1. POST /device/code {client_id, scope} → device_code / user_code / verification_uri / interval
 * 2. 把 user_code 和 verification_uri 显示给用户，让他在浏览器授权
 * 3. 每 interval 秒 POST /access_token {client_id, device_code, grant_type=urn:ietf:params:oauth:grant-type:device_code}
 *    - authorization_pending：继续轮询
 *    - slow_down：把间隔加 5 秒
 *    - success：拿到 access_token
 *
 * client_id 来自环境变量 KITHUB_CLIENT_ID，或用户手动输入。
 * 没有注册 OAuth App 时给清晰提示——这是 GitHub 侧的要求，客户端绕不过。
 */
class OAuthFlow : public QObject
{
    Q_OBJECT

public:
    explicit OAuthFlow(GitHubClient *client, QObject *parent = nullptr);

    /** 用环境变量里的 client_id 启动；为空返回 false */
    bool start(const QString &clientId = QString());

Q_SIGNALS:
    /** 需要用户去浏览器授权：显示 user_code 和 verification_uri */
    void authorizationRequired(const QString &userCode, const QString &verificationUri);
    /** 拿到 token */
    void succeeded(const QString &token);
    /** 失败或用户拒绝 */
    void failed(const QString &error);

private:
    void pollAccessToken();

    GitHubClient *m_client;
    QString m_clientId;
    QString m_deviceCode;
    int m_interval = 5;
    int m_polls = 0;
};

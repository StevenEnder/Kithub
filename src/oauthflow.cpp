/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "oauthflow.h"

#include "githubclient.h"

#include <KLocalizedString>

#include <QJsonObject>
#include <QTimer>

OAuthFlow::OAuthFlow(GitHubClient *client, QObject *parent)
    : QObject(parent)
    , m_client(client)
{
}

bool OAuthFlow::start(const QString &clientId)
{
    m_clientId = clientId.isEmpty()
        ? QString::fromLocal8Bit(qgetenv("KITHUB_CLIENT_ID"))
        : clientId;
    m_clientId = m_clientId.trimmed();
    if (m_clientId.isEmpty()) {
        Q_EMIT failed(i18n("没有配置 OAuth client_id。\n\n"
                           "请到 GitHub → Settings → Developer settings → OAuth Apps 注册一个应用，\n"
                           "然后把 client_id 填到设置里，或设环境变量 KITHUB_CLIENT_ID。"));
        return false;
    }

    m_polls = 0;
    m_client->post(QStringLiteral("/device/code"),
                   QJsonObject{{QStringLiteral("client_id"), m_clientId},
                               {QStringLiteral("scope"), QStringLiteral("repo notifications")}},
                   [this](const QJsonDocument &doc, const QString &error) {
                       if (!error.isEmpty() || !doc.isObject()) {
                           Q_EMIT failed(error.isEmpty() ? i18n("设备码请求失败") : error);
                           return;
                       }
                       const QJsonObject obj = doc.object();
                       m_deviceCode = obj.value(QStringLiteral("device_code")).toString();
                       m_interval = obj.value(QStringLiteral("interval")).toInt(5);
                       const QString userCode = obj.value(QStringLiteral("user_code")).toString();
                       const QString uri = obj.value(QStringLiteral("verification_uri")).toString();

                       if (m_deviceCode.isEmpty() || userCode.isEmpty()) {
                           Q_EMIT failed(i18n("设备码响应缺少必要字段"));
                           return;
                       }
                       Q_EMIT authorizationRequired(userCode, uri);
                       QTimer::singleShot(m_interval * 1000, this, &OAuthFlow::pollAccessToken);
                   });
    return true;
}

void OAuthFlow::pollAccessToken()
{
    if (++m_polls > 60) { // 最多轮询 5 分钟（默认 5 秒间隔）
        Q_EMIT failed(i18n("授权超时，请重新尝试"));
        return;
    }

    m_client->post(QStringLiteral("/access_token"),
                   QJsonObject{{QStringLiteral("client_id"), m_clientId},
                               {QStringLiteral("device_code"), m_deviceCode},
                               {QStringLiteral("grant_type"),
                                QStringLiteral("urn:ietf:params:oauth:grant-type:device_code")}},
                   [this](const QJsonDocument &doc, const QString &error) {
                       const QJsonObject obj = doc.isObject() ? doc.object() : QJsonObject();

                       // 错误分支：GitHub 把 pending/slow_down 也放在 error 字段里
                       if (!error.isEmpty() || obj.contains(QStringLiteral("error"))) {
                           const QString code = obj.value(QStringLiteral("error")).toString();
                           if (code == QLatin1String("authorization_pending")) {
                               QTimer::singleShot(m_interval * 1000, this, &OAuthFlow::pollAccessToken);
                               return;
                           }
                           if (code == QLatin1String("slow_down")) {
                               m_interval += 5;
                               QTimer::singleShot(m_interval * 1000, this, &OAuthFlow::pollAccessToken);
                               return;
                           }
                           if (code == QLatin1String("expired_token")) {
                               Q_EMIT failed(i18n("设备码已过期，请重新发起授权"));
                               return;
                           }
                           if (code == QLatin1String("access_denied")) {
                               Q_EMIT failed(i18n("你在浏览器里拒绝了授权"));
                               return;
                           }
                           Q_EMIT failed(error.isEmpty() ? code : error);
                           return;
                       }

                       const QString token = obj.value(QStringLiteral("access_token")).toString();
                       if (token.isEmpty()) {
                           Q_EMIT failed(i18n("授权成功但没拿到 token"));
                           return;
                       }
                       Q_EMIT succeeded(token);
                   });
}

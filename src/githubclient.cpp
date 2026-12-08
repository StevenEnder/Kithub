/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "githubclient.h"

#include <KLocalizedString>

#include <QJsonObject>
#include <QNetworkReply>
#include <QUrlQuery>

namespace
{
constexpr auto API_BASE = "https://api.github.com";
constexpr auto USER_AGENT = "Kithub/0.1 (+https://invent.kde.org/steven/kithub)";
constexpr auto API_VERSION = "2022-11-28";
// 每页条数的选择是被网络逼出来的：实测同一个 issues 接口
//   per_page=30  → 2.5s / 76 KB
//   per_page=50  → 6.2s / 128 KB
//   per_page=100 → 11~15s（校园网/PPPoE 下经常直接超时）
// 桌面客户端首屏要快，30 是甜点；想一次多拉就改这里。
constexpr int DEFAULT_PER_PAGE = 30;
// 慢网络下别太快放弃：45s 足够较大响应传完
constexpr int REQUEST_TIMEOUT_MS = 45000;
}

GitHubClient::GitHubClient(QObject *parent)
    : QObject(parent)
    , m_baseUrl(qEnvironmentVariable("KITHUB_API_BASE", QString::fromLatin1(API_BASE)))
{
    m_nam.setRedirectPolicy(QNetworkRequest::NoLessSafeRedirectPolicy);
}

void GitHubClient::setToken(const QString &token)
{
    m_token = token.trimmed();
}

QString GitHubClient::token() const
{
    return m_token;
}

bool GitHubClient::hasToken() const
{
    return !m_token.isEmpty();
}

int GitHubClient::pending() const
{
    return m_queue.size() + (m_running ? 1 : 0);
}

QNetworkRequest GitHubClient::makeRequest(const QString &pathWithQuery) const
{
    QNetworkRequest req(QUrl(m_baseUrl + pathWithQuery));
    // GitHub 强制要求 User-Agent，缺了直接 403
    req.setRawHeader("User-Agent", USER_AGENT);
    req.setRawHeader("Accept", "application/vnd.github+json");
    req.setRawHeader("X-GitHub-Api-Version", API_VERSION);
    if (!m_token.isEmpty()) {
        req.setRawHeader("Authorization", "Bearer " + m_token.toUtf8());
    }
    req.setTransferTimeout(REQUEST_TIMEOUT_MS);
    // 这条网络下 HTTP/2 多路复用会把后续请求挂死，强制回 HTTP/1.1
    req.setAttribute(QNetworkRequest::Http2AllowedAttribute, false);
    return req;
}

void GitHubClient::enqueue(const QNetworkRequest &request, Handler handler,
                           const QByteArray &body, const QByteArray &verb)
{
    m_queue.enqueue({request, std::move(handler), body, verb});
    processNext();
}

void GitHubClient::processNext()
{
    if (m_running || m_queue.isEmpty()) {
        return;
    }
    m_running = true;

    const Task task = m_queue.dequeue();
    // GET 用专用接口；写方法走 sendCustomRequest 才能带 body。
    // 注意：Qt 的 put()/post() 不支持 PATCH，所以统一用 custom verb。
    QNetworkReply *reply = task.verb == "GET"
        ? m_nam.get(task.request)
        : m_nam.sendCustomRequest(task.request, task.verb, task.body);

    connect(reply, &QNetworkReply::finished, this, [this, reply, task]() {
        reply->deleteLater();
        m_running = false;
        task.handler(reply); // handler 里可能再次 enqueue（翻页）
        processNext();
    });
}

QJsonDocument GitHubClient::parseReply(QNetworkReply *reply, QString &error, bool &authFailed)
{
    authFailed = false;

    const int remaining = reply->rawHeader("x-ratelimit-remaining").toInt();
    const int limit = reply->rawHeader("x-ratelimit-limit").toInt();
    if (limit > 0) {
        Q_EMIT rateLimitChanged(remaining, limit);
    }

    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());

    if (status == 401) {
        authFailed = true;
        error = i18n("访问令牌无效或已被撤销（401）");
        Q_EMIT tokenRejected();
        return {};
    }

    if (status >= 400 || reply->error() != QNetworkReply::NoError) {
        QString message = doc.isObject() ? doc.object().value(QStringLiteral("message")).toString() : QString();
        if (message.isEmpty()) {
            message = reply->errorString();
        }
        if (status == 403 && remaining == 0) {
            message = i18n("触发 API 速率限制，请稍后再试");
        }
        error = i18n("请求失败（%1）：%2", status, message);
        return {};
    }

    return doc;
}

void GitHubClient::get(const QString &path, JsonCallback callback)
{
    enqueue(makeRequest(path), [this, callback](QNetworkReply *reply) {
        QString error;
        bool authFailed = false;
        const QJsonDocument doc = parseReply(reply, error, authFailed);
        callback(doc, error);
    });
}

void GitHubClient::sendJson(const QByteArray &verb, const QString &path,
                            const QJsonObject &body, JsonCallback callback)
{
    QNetworkRequest req = makeRequest(path);
    req.setRawHeader("Content-Type", "application/json");
    const QByteArray data = QJsonDocument(body).toJson(QJsonDocument::Compact);

    enqueue(req, [this, callback](QNetworkReply *reply) {
        QString error;
        bool authFailed = false;
        const QJsonDocument doc = parseReply(reply, error, authFailed);
        callback(doc, error);
    }, data, verb);
}

void GitHubClient::patch(const QString &path, const QJsonObject &body, JsonCallback callback)
{
    sendJson("PATCH", path, body, callback);
}

void GitHubClient::put(const QString &path, const QJsonObject &body, JsonCallback callback)
{
    sendJson("PUT", path, body, callback);
}

void GitHubClient::post(const QString &path, const QJsonObject &body, JsonCallback callback)
{
    sendJson("POST", path, body, callback);
}

void GitHubClient::download(const QString &absoluteUrl, BinaryCallback callback)
{
    // 下载端点通常自带 token 查询参数，不能再覆盖 Authorization（GitHub 会拒绝双重认证）
    QNetworkRequest req{QUrl(absoluteUrl)};
    req.setRawHeader("User-Agent", USER_AGENT);
    req.setRawHeader("Accept", "application/octet-stream");
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                     QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setTransferTimeout(REQUEST_TIMEOUT_MS);
    req.setAttribute(QNetworkRequest::Http2AllowedAttribute, false);

    enqueue(req, [callback](QNetworkReply *reply) {
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status >= 400 || reply->error() != QNetworkReply::NoError) {
            callback({}, i18n("下载失败（%1）：%2", status, reply->errorString()));
            return;
        }
        callback(reply->readAll(), {});
    });
}

void GitHubClient::getAll(const QString &path, int maxPages, ArrayCallback callback)
{
    fetchPage(path, 1, qMax(1, maxPages), QJsonArray(), callback);
}

void GitHubClient::fetchPage(const QString &path, int page, int maxPages,
                             const QJsonArray &accumulated, ArrayCallback callback)
{
    QUrl url(m_baseUrl + path);
    QUrlQuery query(url);
    query.addQueryItem(QStringLiteral("per_page"), QString::number(DEFAULT_PER_PAGE));
    query.addQueryItem(QStringLiteral("page"), QString::number(page));
    url.setQuery(query);

    QNetworkRequest req = makeRequest(QString());
    req.setUrl(url);

    enqueue(req, [this, path, page, maxPages, accumulated, callback](QNetworkReply *reply) {
        QString error;
        bool authFailed = false;
        const QJsonDocument doc = parseReply(reply, error, authFailed);
        if (!error.isEmpty()) {
            callback({}, error);
            return;
        }
        if (!doc.isArray()) {
            callback({}, i18n("接口返回的不是列表，可能用错了 path"));
            return;
        }

        const QJsonArray batch = doc.array();
        QJsonArray merged = accumulated;
        for (const auto &item : batch) {
            merged.append(item);
        }

        // 满页说明可能还有下一页；不足一页就是最后一页
        if (batch.size() < DEFAULT_PER_PAGE || page >= maxPages) {
            callback(merged, {});
            return;
        }
        fetchPage(path, page + 1, maxPages, merged, callback);
    });
}

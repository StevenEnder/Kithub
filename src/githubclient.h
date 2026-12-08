/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <QObject>
#include <QQueue>
#include <QString>

#include <functional>

class QNetworkReply;

/**
 * GitHub REST v3 的最小封装。
 *
 * 三个刻意的设计：
 *
 * 1) 请求串行化（同一时刻只有一个在飞）。
 *    实测：并发 3 个请求时，在这条网络上（api.github.com 能通、github.com 主站被卡）
 *    只有第一个能回来，其余挂死；强制 HTTP/1.1 后也只多活了半个。
 *    客户端本来就没有高并发需求，排队执行最稳，也顺手避免触发二级速率限制。
 *
 * 2) 回调式而非信号式：调用点就近处理结果，不用写 tag 匹配。
 *
 * 3) 分页自己跟：GitHub 的 Link 头在 Qt 里解析麻烦，直接 page 递增 + 满页判断。
 */
class GitHubClient : public QObject
{
    Q_OBJECT

public:
    using JsonCallback = std::function<void(const QJsonDocument &, const QString &error)>;
    using ArrayCallback = std::function<void(const QJsonArray &, const QString &error)>;

    explicit GitHubClient(QObject *parent = nullptr);

    void setToken(const QString &token);
    QString token() const;
    bool hasToken() const;

    /** GET 单个资源，path 形如 "/user" 或 "/repos/owner/repo/readme" */
    void get(const QString &path, JsonCallback callback);

    /** GET 列表并自动翻页（每页 100，最多 maxPages 页） */
    void getAll(const QString &path, int maxPages, ArrayCallback callback);

    /**
     * 写操作：PATCH / PUT / POST，body 为 JSON 对象。
     *
     * 与 get() 共用同一条串行队列和同一套错误解析（含 401 / 限流）。
     * 调用方责任：真正发起写请求前必须先向用户确认——这些接口会真的改动远端。
     */
    void patch(const QString &path, const QJsonObject &body, JsonCallback callback);
    void put(const QString &path, const QJsonObject &body, JsonCallback callback);
    void post(const QString &path, const QJsonObject &body, JsonCallback callback);

    /**
     * 下载原始字节（release asset 等二进制），不走 JSON 解析。
     * callback 收到原始 body；失败时 error 非空且 data 为空。
     */
    using BinaryCallback = std::function<void(const QByteArray &, const QString &error)>;
    void download(const QString &absoluteUrl, BinaryCallback callback);

    /** 队列里还有多少没跑完（自检、状态栏可用） */
    int pending() const;

Q_SIGNALS:
    void rateLimitChanged(int remaining, int limit);
    /** 401：令牌失效或被撤销 */
    void tokenRejected();

private:
    using Handler = std::function<void(QNetworkReply *)>;
    struct Task {
        QNetworkRequest request;
        Handler handler;
        QByteArray body;       // 空 = GET；非空 = 写方法
        QByteArray verb = "GET";
    };

    void enqueue(const QNetworkRequest &request, Handler handler,
                 const QByteArray &body = {}, const QByteArray &verb = "GET");
    /** 发送带 JSON body 的写请求，verb 为 PATCH / PUT / POST */
    void sendJson(const QByteArray &verb, const QString &path,
                  const QJsonObject &body, JsonCallback callback);
    void processNext();
    /** 统一的响应解析：限流、401、错误文案都在这里，返回解析好的 JSON */
    QJsonDocument parseReply(QNetworkReply *reply, QString &error, bool &authFailed);

    void fetchPage(const QString &path, int page, int maxPages, const QJsonArray &accumulated, ArrayCallback callback);

    QNetworkRequest makeRequest(const QString &pathWithQuery) const;

    QNetworkAccessManager m_nam;
    /** API 根地址。可用 KITHUB_API_BASE 覆盖（GitHub Enterprise / 本地假接口自测） */
    QString m_baseUrl;
    QQueue<Task> m_queue;
    bool m_running = false;
    QString m_token;
};

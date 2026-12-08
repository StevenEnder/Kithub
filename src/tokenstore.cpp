/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "tokenstore.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>

QString TokenStore::envToken()
{
    const QByteArray fromKithub = qgetenv("KITHUB_TOKEN");
    if (!fromKithub.isEmpty()) {
        return QString::fromUtf8(fromKithub).trimmed();
    }
    const QByteArray fromGithub = qgetenv("GITHUB_TOKEN");
    if (!fromGithub.isEmpty()) {
        return QString::fromUtf8(fromGithub).trimmed();
    }
    return {};
}

QString TokenStore::filePath()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
        + QStringLiteral("/kithub");
    return dir + QStringLiteral("/token");
}

QString TokenStore::load()
{
    const QString fromEnv = envToken();
    if (!fromEnv.isEmpty()) {
        return fromEnv;
    }

    QFile f(filePath());
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return {};
    }
    return QString::fromUtf8(f.readAll()).trimmed();
}

bool TokenStore::save(const QString &token)
{
    const QString path = filePath();
    QDir().mkpath(QFileInfo(path).absolutePath());

    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        return false;
    }
    f.write(token.trimmed().toUtf8());
    f.close();

    // 0600：只有本人能读。令牌等同密码，别按默认 0644 留个后门
    return QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
}

void TokenStore::clear()
{
    QFile::remove(filePath());
}

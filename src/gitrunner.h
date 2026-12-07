/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#pragma once

#include <QObject>
#include <QQueue>
#include <QString>
#include <QStringList>
#include <QVector>

#include <functional>

class KProcess;

/**
 * 本地 git 的薄封装。
 *
 * 三条硬规则（都是从「客户端会卡死」的角度定下的）：
 *
 * 1) 永远设 GIT_TERMINAL_PROMPT=0 —— 否则碰到要账号密码的私有仓库，
 *    git 会静默等输入，界面就永远转圈。
 * 2) 认证走 GIT_CONFIG_* 环境变量（http.extraheader），不把 token 写进
 *    命令行参数（/proc/<pid>/cmdline 可见），也不写进 .git/config（会永久留痕）。
 * 3) 一次只跑一个 git 命令。git 自己会锁 index，并发只会互相打架。
 */
class GitRunner : public QObject
{
    Q_OBJECT

public:
    struct Result {
        bool ok = false;
        int exitCode = -1;
        QString out;
        QString err;

        /** 给界面用的一句人话：优先 stderr 末行 */
        QString message() const;
    };

    using Callback = std::function<void(const Result &)>;

    struct FileStatus {
        QString path;
        QString originalPath; // 重命名时的原名
        char indexStatus = ' ';    // X：暂存区相对 HEAD
        char worktreeStatus = ' '; // Y：工作区相对暂存区

        bool isUntracked() const
        {
            return indexStatus == '?' && worktreeStatus == '?';
        }
        bool isStaged() const
        {
            // 冲突（U/AA/DD）不是「已暂存」，界面上的勾选框不该为它打勾
            return !isConflicted() && indexStatus != ' ' && indexStatus != '?';
        }
        bool isConflicted() const
        {
            return indexStatus == 'U' || worktreeStatus == 'U';
        }

        /** 给人扫一眼的两字符状态：?? 未跟踪、UU 冲突、M· / ·M 之类 */
        QString stateString() const
        {
            if (isUntracked()) {
                return QStringLiteral("??");
            }
            if (isConflicted()) {
                return QStringLiteral("UU");
            }
            QString text;
            text += indexStatus == ' ' ? QChar(0x00B7) : QChar::fromLatin1(indexStatus);
            text += worktreeStatus == ' ' ? QChar(0x00B7) : QChar::fromLatin1(worktreeStatus);
            return text;
        }
    };

    struct Status {
        QString branch;
        QString upstream;
        int ahead = 0;
        int behind = 0;
        bool detached = false;
        QVector<FileStatus> files;
    };

    explicit GitRunner(QObject *parent = nullptr);

    void setRepository(const QString &path);
    QString repository() const;

    void setToken(const QString &token);

    void run(const QStringList &args, Callback callback);
    /** 需要往 stdin 写东西（比如 commit -F -）时用 */
    void runWithInput(const QStringList &args, const QByteArray &input, Callback callback);

    bool isBusy() const;
    void cancelAll();

    // ---- 纯解析函数，和进程无关，方便单测/自检 ----
    static Status parseStatus(const QString &porcelainV1z);
    /** git 的路径在 porcelain 里可能被引号包住，统一剥掉 */
    static QString unquotePath(const QString &path);

Q_SIGNALS:
    /** git 往 stderr 打的进度行（clone --progress 就靠它） */
    void progressLine(const QString &line);
    void busyChanged(bool busy);

private:
    struct Task {
        QStringList args;
        QByteArray input;
        Callback callback;
    };

    void enqueue(const Task &task);
    void processNext();

    QQueue<Task> m_queue;
    KProcess *m_process = nullptr;
    QString m_repository;
    QString m_token;
};

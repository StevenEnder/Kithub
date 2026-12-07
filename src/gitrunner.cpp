/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "gitrunner.h"

#include <KLocalizedString>
#include <KProcess>

#include <QProcessEnvironment>
#include <QRegularExpression>

#include <memory>

QString GitRunner::Result::message() const
{
    if (ok) {
        return out.trimmed();
    }
    const QStringList errLines = err.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (int i = errLines.size() - 1; i >= 0; --i) {
        const QString line = errLines.at(i).trimmed();
        if (!line.isEmpty() && !line.startsWith(QLatin1String("hint:"))) {
            return line;
        }
    }
    return out.trimmed().isEmpty() ? i18n("git 执行失败（退出码 %1）", exitCode) : out.trimmed();
}

GitRunner::GitRunner(QObject *parent)
    : QObject(parent)
{
}

void GitRunner::setRepository(const QString &path)
{
    m_repository = path;
}

QString GitRunner::repository() const
{
    return m_repository;
}

void GitRunner::setToken(const QString &token)
{
    m_token = token.trimmed();
}

bool GitRunner::isBusy() const
{
    return m_process != nullptr || !m_queue.isEmpty();
}

void GitRunner::cancelAll()
{
    m_queue.clear();
    if (m_process) {
        m_process->kill();
    }
}

void GitRunner::run(const QStringList &args, Callback callback)
{
    enqueue({args, {}, std::move(callback)});
}

void GitRunner::runWithInput(const QStringList &args, const QByteArray &input, Callback callback)
{
    enqueue({args, input, std::move(callback)});
}

void GitRunner::enqueue(const Task &task)
{
    m_queue.enqueue(task);
    processNext();
}

void GitRunner::processNext()
{
    if (m_process || m_queue.isEmpty()) {
        return;
    }

    const Task task = m_queue.dequeue();

    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    // 关键：没有终端时 git 绝不能等人输入
    env.insert(QStringLiteral("GIT_TERMINAL_PROMPT"), QStringLiteral("0"));
    env.insert(QStringLiteral("GIT_ASKPASS"), QStringLiteral("/bin/true"));
    env.insert(QStringLiteral("LC_ALL"), QStringLiteral("C"));

    if (!m_token.isEmpty()) {
        // 用 GIT_CONFIG_* 注入认证头：不进命令行、不落盘到 .git/config
        env.insert(QStringLiteral("GIT_CONFIG_COUNT"), QStringLiteral("1"));
        env.insert(QStringLiteral("GIT_CONFIG_KEY_0"), QStringLiteral("http.https://github.com/.extraheader"));
        env.insert(QStringLiteral("GIT_CONFIG_VALUE_0"), QStringLiteral("Authorization: Bearer ") + m_token);
    }

    auto *process = new KProcess(this);
    m_process = process;
    process->setOutputChannelMode(KProcess::SeparateChannels);
    process->setProcessEnvironment(env);
    if (!m_repository.isEmpty()) {
        process->setWorkingDirectory(m_repository);
    }
    process->setProgram(QStringLiteral("git"), task.args);

    // 注意：这两个缓冲区必须用 shared_ptr 按值捕获。
    // processNext() 启动进程后立刻返回，局部变量随之销毁，
    // 若按引用捕获，finished 回调里写的就是已释放内存。
    auto out = std::make_shared<QByteArray>();
    auto err = std::make_shared<QByteArray>();

    connect(process, &KProcess::readyReadStandardOutput, this, [out, process]() {
        *out += process->readAllStandardOutput();
    });
    connect(process, &KProcess::readyReadStandardError, this, [this, err, process]() {
        const QByteArray chunk = process->readAllStandardError();
        *err += chunk;
        // 进度行（clone/push 的计数）逐行抛出去，界面才能显示忙碌状态
        const QString text = QString::fromUtf8(chunk);
        for (const QString &line : text.split(QLatin1Char('\r'), Qt::SkipEmptyParts)) {
            Q_EMIT progressLine(line.trimmed());
        }
    });

    connect(process, qOverload<int, QProcess::ExitStatus>(&KProcess::finished), this,
            [this, process, task, out, err](int exitCode, QProcess::ExitStatus status) {
                *out += process->readAllStandardOutput();
                *err += process->readAllStandardError();

                Result result;
                result.exitCode = exitCode;
                // git diff --no-index 有差异时退出码是 1，这不是错误，由调用方按需覆盖
                result.ok = (status == QProcess::NormalExit && exitCode == 0);
                result.out = QString::fromUtf8(*out);
                result.err = QString::fromUtf8(*err);

                process->deleteLater();
                m_process = nullptr;

                if (task.callback) {
                    task.callback(result);
                }

                Q_EMIT busyChanged(isBusy());
                processNext();
            });

    Q_EMIT busyChanged(true);
    process->start();

    if (!task.input.isEmpty()) {
        process->write(task.input);
        process->closeWriteChannel();
    }
}

QString GitRunner::unquotePath(const QString &path)
{
    if (path.size() >= 2 && path.startsWith(QLatin1Char('"')) && path.endsWith(QLatin1Char('"'))) {
        return path.mid(1, path.size() - 2);
    }
    return path;
}

GitRunner::Status GitRunner::parseStatus(const QString &porcelainV1z)
{
    Status status;

    // -z 模式下记录之间用 \0 分隔；重命名会有额外一段原始路径
    const QStringList records = porcelainV1z.split(QLatin1Char('\0'), Qt::SkipEmptyParts);

    static const QRegularExpression branchRe(QStringLiteral(R"(^## (.+?)(?:\.\.\.(\S+?))?(?: \[(.+)\])?$)"));
    static const QRegularExpression aheadRe(QStringLiteral(R"(ahead (\d+))"));
    static const QRegularExpression behindRe(QStringLiteral(R"(behind (\d+))"));

    for (int i = 0; i < records.size(); ++i) {
        const QString &record = records.at(i);

        if (record.startsWith(QLatin1String("## "))) {
            const QString header = record.mid(3);
            if (header.startsWith(QLatin1String("HEAD (no branch)"))) {
                status.detached = true;
                status.branch = QStringLiteral("HEAD");
                continue;
            }

            const auto match = branchRe.match(record);
            if (match.hasMatch()) {
                status.branch = match.captured(1);
                status.upstream = match.captured(2);
                const QString extras = match.captured(3);
                if (!extras.isEmpty()) {
                    const auto a = aheadRe.match(extras);
                    const auto b = behindRe.match(extras);
                    status.ahead = a.hasMatch() ? a.captured(1).toInt() : 0;
                    status.behind = b.hasMatch() ? b.captured(1).toInt() : 0;
                }
            }
            continue;
        }

        if (record.size() < 4) {
            continue;
        }

        FileStatus file;
        file.indexStatus = record.at(0).toLatin1();
        file.worktreeStatus = record.at(1).toLatin1();
        file.path = unquotePath(record.mid(3));

        // R/C：下一段记录是原始路径
        if (file.indexStatus == 'R' || file.indexStatus == 'C' || file.worktreeStatus == 'R') {
            if (i + 1 < records.size()) {
                file.originalPath = unquotePath(records.at(++i));
            }
        }

        status.files.append(file);
    }

    return status;
}

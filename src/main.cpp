/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "appconfig.h"
#include "fileeditdialog.h"
#include "codebrowserwindow.h"
#include "githubclient.h"
#include "githubcommitswindow.h"
#include "mainwindow.h"
#include "gitrunner.h"
#include "historywindow.h"
#include "issuewindow.h"
#include "repoeditdialog.h"
#include "localrepowindow.h"
#include "mergeconflictwindow.h"
#include "pullrequestwindow.h"
#include "releasewindow.h"
#include "tokenstore.h"

#include "kithub_version.h"

#include <KAboutData>
#include <KLocalizedString>

#include <QApplication>
#include <QCommandLineParser>
#include <QIcon>
#include <QJsonArray>
#include <QJsonObject>
#include <QPixmap>
#include <QProcess>
#include <QTextStream>
#include <QTimer>

#include <cstdio>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);

    KLocalizedString::setApplicationDomain(QByteArrayLiteral("kithub"));

    KAboutData aboutData(QStringLiteral("kithub"),
                         i18n("Kithub"),
                         QStringLiteral(KITHUB_VERSION_STRING),
                         i18n("原生 KDE GitHub 客户端：仓库、Issues、拉取请求与通知"),
                         KAboutLicense::GPL_V3,
                         i18n("© 2026 Steven"));
    aboutData.addAuthor(i18n("Steven"), i18n("Maintainer"), QStringLiteral("steven@example.org"));
    aboutData.setDesktopFileName(QStringLiteral("io.github.kithub"));
    KAboutData::setApplicationData(aboutData);

    app.setWindowIcon(QIcon::fromTheme(QStringLiteral("io.github.kithub")));

    QCommandLineParser parser;
    parser.setApplicationDescription(i18n("原生 KDE GitHub 客户端"));
    parser.addOption(QCommandLineOption(QStringLiteral("self-test"),
                                        i18n("不开窗口，只打一次 API 请求验证网络与令牌")));
    parser.addOption(QCommandLineOption(QStringLiteral("repo-dir"),
                                        i18n("打开一个本地 Git 仓库目录（克隆/切分支/提交）"),
                                        QStringLiteral("path")));
    parser.addOption(QCommandLineOption(QStringLiteral("last-repo"),
                                        i18n("打开上次使用过的本地仓库（桌面菜单快捷动作用）")));
    parser.addOption(QCommandLineOption(QStringLiteral("conflicts"),
                                        i18n("打开某个仓库的冲突解决窗口"),
                                        QStringLiteral("path")));
    parser.addOption(QCommandLineOption(QStringLiteral("history"),
                                        i18n("打开某个仓库的提交历史窗口"),
                                        QStringLiteral("path")));
    parser.addOption(QCommandLineOption(QStringLiteral("git-status"),
                                        i18n("只打印某个目录的 git 状态后退出（自检用）"),
                                        QStringLiteral("path")));
    parser.addOption(QCommandLineOption(QStringLiteral("issue"),
                                        i18n("直接打开某个 issue，格式 owner/repo#123"),
                                        QStringLiteral("spec")));
    parser.addOption(QCommandLineOption(QStringLiteral("pr"),
                                        i18n("直接打开某个拉取请求，格式 owner/repo#123"),
                                        QStringLiteral("spec")));
    parser.addOption(QCommandLineOption(QStringLiteral("releases"),
                                        i18n("打开 GitHub Release 与下载窗口，格式 owner/repo"),
                                        QStringLiteral("name")));
    parser.addOption(QCommandLineOption(QStringLiteral("browse"),
                                        i18n("打开 GitHub 代码浏览器，格式 owner/repo"),
                                        QStringLiteral("name")));
    parser.addOption(QCommandLineOption(QStringLiteral("commits"),
                                        i18n("打开某个 GitHub 仓库的提交历史，格式 owner/repo"),
                                        QStringLiteral("name")));
    parser.addOption(QCommandLineOption(QStringLiteral("edit-repo"),
                                        i18n("打开某个仓库的设置编辑对话框，格式 owner/repo"),
                                        QStringLiteral("name")));
    parser.addOption(QCommandLineOption(QStringLiteral("edit-file"),
                                        i18n("打开某个仓库的文件编辑对话框，格式 owner/repo"),
                                        QStringLiteral("name")));
    parser.addOption(QCommandLineOption(QStringLiteral("repo"),
                                        i18n("启动时直接打开指定仓库，格式 owner/repo"),
                                        QStringLiteral("name")));
    parser.addOption(QCommandLineOption(QStringLiteral("screenshot"),
                                        i18n("启动后把窗口截图存到指定路径并退出（开发自检用）"),
                                        QStringLiteral("path")));
    aboutData.setupCommandLine(&parser);
    parser.process(app);

    GitHubClient client;
    const QString token = TokenStore::load();
    if (!token.isEmpty()) {
        client.setToken(token);
    }

    // --git-status：不开窗口，只把解析结果打出来，用于验证 porcelain 解析
    if (parser.isSet(QStringLiteral("git-status"))) {
        const QString dir = parser.value(QStringLiteral("git-status")).trimmed();
        QProcess git;
        git.setWorkingDirectory(dir);
        git.start(QStringLiteral("git"),
                  {QStringLiteral("status"), QStringLiteral("--porcelain=v1"), QStringLiteral("-z"),
                   QStringLiteral("--branch")});
        if (!git.waitForFinished(15000)) {
            QTextStream(stderr) << "git 超时或被取消\n";
            return 2;
        }

        const auto status = GitRunner::parseStatus(QString::fromUtf8(git.readAllStandardOutput()));

        QTextStream out(stdout);
        out << "branch=" << status.branch
            << " upstream=" << (status.upstream.isEmpty() ? QStringLiteral("-") : status.upstream)
            << " ahead=" << status.ahead << " behind=" << status.behind
            << " detached=" << (status.detached ? "yes" : "no") << "\n";
        out << "files=" << status.files.size() << "\n";
        for (const auto &file : status.files) {
            out << "  " << file.stateString() << "  " << file.path;
            if (!file.originalPath.isEmpty()) {
                out << "  (原名 " << file.originalPath << ")";
            }
            out << "\n";
        }
        return 0;
    }

    // 自检模式：给无 GUI 环境（ssh / CI）留的一条验证通道
    if (parser.isSet(QStringLiteral("self-test"))) {
        QTextStream out(stdout);
        out << "自检模式：" << (client.hasToken() ? "已带令牌 → GET /user" : "未带令牌 → GET 公共仓库 issues") << "\n";

        QObject::connect(&client, &GitHubClient::rateLimitChanged, &app, [&out](int remaining, int limit) {
            out << "API 余量：" << remaining << "/" << limit << "\n";
            out.flush();
        });

        int exitCode = 2;
        const QString path = client.hasToken()
            ? QStringLiteral("/user")
            : QStringLiteral("/repos/octocat/Hello-World/issues?state=all");

        client.get(path, [&out, &exitCode](const QJsonDocument &doc, const QString &error) {
            if (!error.isEmpty()) {
                out << "失败：" << error << "\n";
                exitCode = 1;
            } else if (doc.isObject()) {
                out << "OK，登录身份：" << doc.object().value(QStringLiteral("login")).toString() << "\n";
                exitCode = 0;
            } else {
                out << "OK，返回条目 " << doc.array().size() << " 条\n";
                exitCode = 0;
            }
            out.flush();
            QCoreApplication::exit(exitCode);
        });

        app.exec();
        return exitCode;
    }

    QWidget *shotTarget = nullptr;

    // --pr / --issue owner/repo#123：直接开详情窗口，不建主窗口
    const QString prSpec = parser.value(QStringLiteral("pr")).trimmed();
    const QString issueSpec = parser.value(QStringLiteral("issue")).trimmed();
    QString prRepo;
    int prNumber = 0;
    if (!prSpec.isEmpty()) {
        const int hashPos = prSpec.lastIndexOf(QLatin1Char('#'));
        if (hashPos > 0) {
            prRepo = prSpec.left(hashPos);
            prNumber = prSpec.mid(hashPos + 1).toInt();
        }
        if (prRepo.isEmpty() || prNumber <= 0) {
            QTextStream(stderr) << "错误：--pr 的格式应为 owner/repo#123\n";
            return 2;
        }
    }

    // --last-repo：从 KConfig 读上次的本地仓库；没有就退回主窗口
    QString repoDir = parser.value(QStringLiteral("repo-dir")).trimmed();
    if (parser.isSet(QStringLiteral("last-repo")) && repoDir.isEmpty()) {
        repoDir = AppConfig::self()->lastLocalRepo();
        if (repoDir.isEmpty()) {
            QTextStream(stderr) << "还没有打开过本地仓库，先运行 kithub --repo-dir <目录>\n";
        }
    }
    const QString releaseSpec = parser.value(QStringLiteral("releases")).trimmed();
    const QString browseSpec = parser.value(QStringLiteral("browse")).trimmed();
    const QString commitsSpec = parser.value(QStringLiteral("commits")).trimmed();
    const QString editRepoSpec = parser.value(QStringLiteral("edit-repo")).trimmed();
    const QString editFileSpec = parser.value(QStringLiteral("edit-file")).trimmed();
    const QString conflictsDir = parser.value(QStringLiteral("conflicts")).trimmed();
    const QString historyDir = parser.value(QStringLiteral("history")).trimmed();

    if (!releaseSpec.isEmpty()) {
        auto *window = new ReleaseWindow(&client, releaseSpec);
        window->show();
        shotTarget = window;
    } else if (!browseSpec.isEmpty()) {
        auto *window = new CodeBrowserWindow(&client, browseSpec);
        window->show();
        shotTarget = window;
        const QString expandPath = QString::fromLocal8Bit(qgetenv("KITHUB_EXPAND_PATH"));
        if (!expandPath.isEmpty()) {
            QTimer::singleShot(1200, window, [window, expandPath]() {
                window->expandByPath(expandPath);
            });
            QTimer::singleShot(2400, window, [window, expandPath]() {
                window->expandByPath(expandPath); // 第二层可能刚加载完
            });
        }
    } else if (!commitsSpec.isEmpty()) {
        auto *window = new GitHubCommitsWindow(&client, commitsSpec);
        window->show();
        shotTarget = window;
    } else if (!editRepoSpec.isEmpty()) {
        auto *dialog = new RepoEditDialog(&client, editRepoSpec);
        dialog->show();
        shotTarget = dialog;
    } else if (!editFileSpec.isEmpty()) {
        auto *dialog = new FileEditDialog(&client, editFileSpec,
                                          QString::fromLocal8Bit(qgetenv("KITHUB_EDIT_PATH")));
        dialog->show();
        shotTarget = dialog;
    } else if (!conflictsDir.isEmpty()) {
        auto *window = new MergeConflictWindow(&client, conflictsDir);
        window->show();
        shotTarget = window;
    } else if (!historyDir.isEmpty()) {
        auto *window = new HistoryWindow(&client, historyDir);
        window->show();
        shotTarget = window;
    } else if (!repoDir.isEmpty()) {
        auto *window = new LocalRepoWindow(&client);
        window->openRepository(repoDir);
        window->show();
        shotTarget = window;
    } else if (prSpec.isEmpty() && !issueSpec.isEmpty()) {
        const int hashPos = issueSpec.lastIndexOf(QLatin1Char('#'));

        QString issueRepo;
        int issueNumber = 0;
        if (hashPos > 0) {
            issueRepo = issueSpec.left(hashPos);
            issueNumber = issueSpec.mid(hashPos + 1).toInt();
        }
        if (issueRepo.isEmpty() || issueNumber <= 0) {
            QTextStream(stderr) << "错误：--issue 的格式应为 owner/repo#123\n";
            return 2;
        }

        auto *window = new IssueWindow(&client, issueRepo, issueNumber);
        window->show();
        shotTarget = window;
    } else if (prNumber > 0) {
        auto *window = new PullRequestWindow(&client, prRepo, prNumber);
        window->show();
        shotTarget = window;
    } else {
        auto *window = new MainWindow(&client);

        const QString initialRepo = parser.value(QStringLiteral("repo")).trimmed();
        if (!initialRepo.isEmpty()) {
            window->showRepository(initialRepo);
        }

        window->show();
        shotTarget = window;
    }

    // 开发自检：离屏渲染成 PNG，用来检查布局（QT_QPA_PLATFORM=offscreen 下也能出图）
    const QString shotPath = parser.value(QStringLiteral("screenshot"));
    if (!shotPath.isEmpty() && shotTarget) {
        QTimer::singleShot(qEnvironmentVariableIntValue("KITHUB_SHOT_DELAY") > 0 ? qEnvironmentVariableIntValue("KITHUB_SHOT_DELAY") : 8000, shotTarget, [shotTarget, shotPath]() {
            if (auto *main = qobject_cast<MainWindow *>(shotTarget)) {
                bool ok = false;
                const int tab = qEnvironmentVariableIntValue("KITHUB_SHOT_TAB", &ok);
                if (ok) {
                    main->selectTab(tab); // 仅截图自检用
                }
            }
            QTimer::singleShot(400, shotTarget, [shotTarget, shotPath]() {
                shotTarget->grab().save(shotPath);
                QCoreApplication::quit();
            });
        });
    }

    return app.exec();
}

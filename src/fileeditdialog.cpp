/*
    SPDX-FileCopyrightText: 2026 Steven <steven@example.org>
    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "fileeditdialog.h"

#include "githubclient.h"

#include <KActionCollection>
#include <KLocalizedString>
#include <KMessageBox>
#include <KStandardAction>
#include <KToolBar>
#include <KXMLGUIFactory>

#include <KTextEditor/Document>
#include <KTextEditor/Editor>
#include <KTextEditor/View>

#include <KSyntaxHighlighting/Definition>
#include <KSyntaxHighlighting/Repository>

#include <QBoxLayout>
#include <QClipboard>
#include <QComboBox>
#include <QDesktopServices>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGuiApplication>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSplitter>
#include <QTabWidget>
#include <QStatusBar>
#include <QUrl>

FileEditWindow::FileEditWindow(GitHubClient *client, const QString &repo,
                               const QString &initialPath, QWidget *parent)
    : KXmlGuiWindow(parent)
    , m_client(client)
    , m_repo(repo)
{
    buildUi();
    setupActions();

    setWindowTitle(i18nc("@title:window", "编辑文件 — %1", repo));
    setupGUI(Default, QStringLiteral("fileeditui.rc"));
    resize(1100, 760);

    if (!initialPath.isEmpty()) {
        m_path->setText(initialPath);
        loadFile();
    }
}

void FileEditWindow::buildUi()
{
    auto *central = new QWidget(this);
    auto *layout = new QVBoxLayout(central);
    layout->setContentsMargins(6, 6, 6, 6);
    layout->setSpacing(6);

    // ---- 顶部：路径 / 分支 / 语言 ----
    auto *topForm = new QFormLayout;

    m_path = new QLineEdit(central);
    m_path->setPlaceholderText(i18n("docs/说明.md"));
    m_path->setClearButtonEnabled(true);
    connect(m_path, &QLineEdit::textChanged, this, &FileEditWindow::onPathChanged);
    topForm->addRow(i18n("文件路径："), m_path);

    m_branch = new QLineEdit(central);
    m_branch->setPlaceholderText(i18n("main"));
    connect(m_branch, &QLineEdit::textChanged, this, &FileEditWindow::onPathChanged);
    topForm->addRow(i18n("分支："), m_branch);

    m_language = new QComboBox(central);
    m_language->setEditable(false);
    connect(m_language, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &FileEditWindow::onHighlightingChanged);
    topForm->addRow(i18n("语法："), m_language);

    m_fileInfo = new QLabel(i18n("填写路径后点「加载文件」"), central);
    topForm->addRow(QString(), m_fileInfo);

    auto *topRow = new QWidget(central);
    auto *topRowLayout = new QHBoxLayout(topRow);
    topRowLayout->setContentsMargins(0, 0, 0, 0);
    topRowLayout->addLayout(topForm, 1);

    m_loadButton = new QPushButton(QIcon::fromTheme(QStringLiteral("document-open")),
                                   i18n("加载文件"), topRow);
    connect(m_loadButton, &QPushButton::clicked, this, &FileEditWindow::loadFile);
    topRowLayout->addWidget(m_loadButton);
    layout->addWidget(topRow);

    // ---- 中部：KTextEditor（Kate 引擎）----
    // 注意：View 必须直接放在布局里，不能塞进 QTabWidget——
    // KTextEditor::View 是 KXMLGUIClient，嵌套进 QTabWidget 后
    // KXmlGuiWindow::setupGUI() 遍历子部件 client 会死循环（实测卡死）。
    // 多文档改用 KTextEditor 自带的多 View + QSplitter 分屏方案。
    auto *editor = KTextEditor::Editor::instance();
    m_document = editor->createDocument(this);
    m_document->setModified(false);

    // QSplitter 里先放主 view，分屏时再往里加第二个 view。
    // View 始终是 splitter 的直接子部件，不套 QTabWidget——
    // 套一层 QTabWidget 会让 KXMLGUI 遍历 client 时死循环（实测卡死）。
    m_splitter = new QSplitter(Qt::Horizontal, central);
    m_view = m_document->createView(m_splitter);
    m_view->setMinimumHeight(300);
    m_splitter->addWidget(m_view);
    layout->addWidget(m_splitter, 1);

    // ---- 底部：提交信息 ----
    auto *bottomRow = new QWidget(central);
    auto *bottomLayout = new QHBoxLayout(bottomRow);
    bottomLayout->setContentsMargins(0, 0, 0, 0);
    bottomLayout->addWidget(new QLabel(i18n("提交信息："), bottomRow));
    m_commitMessage = new QLineEdit(bottomRow);
    m_commitMessage->setPlaceholderText(i18n("第一行是标题，第二行起是正文"));
    bottomLayout->addWidget(m_commitMessage, 1);

    m_saveButton = new QPushButton(QIcon::fromTheme(QStringLiteral("cloud-upload")),
                                   i18n("提交到 GitHub"), bottomRow);
    connect(m_saveButton, &QPushButton::clicked, this, &FileEditWindow::saveFile);
    bottomLayout->addWidget(m_saveButton);
    layout->addWidget(bottomRow);

    setCentralWidget(central);

    // 语言下拉框：系统自带的 459 种语法定义
    KSyntaxHighlighting::Repository repo;
    const auto defs = repo.definitions();
    m_language->addItem(i18n("（自动检测）"), QString());
    for (const auto &def : defs) {
        if (def.name().isEmpty() || def.name() == QLatin1String("None")) {
            continue;
        }
        m_language->addItem(def.name(), def.name());
    }
}

void FileEditWindow::setupActions()
{
    // 编辑器的标准动作（撤销/重做/复制/粘贴等）通过 view 的 KXMLGUIClient merge 进菜单
    if (m_view) {
        guiFactory()->addClient(m_view);
    }

    auto *reloadAction = actionCollection()->addAction(QStringLiteral("reload_file"), this, &FileEditWindow::loadFile);
    reloadAction->setText(i18n("重新加载文件"));
    reloadAction->setIcon(QIcon::fromTheme(QStringLiteral("view-refresh")));
    actionCollection()->setDefaultShortcut(reloadAction, QKeySequence::Refresh);

    auto *splitAction = actionCollection()->addAction(QStringLiteral("split_view"), this, &FileEditWindow::splitView);
    splitAction->setText(i18n("分屏对比"));
    splitAction->setIcon(QIcon::fromTheme(QStringLiteral("view-split-left-right")));
    actionCollection()->setDefaultShortcut(splitAction, QKeySequence(QStringLiteral("Ctrl+Shift+S")));

    auto *uploadAction = actionCollection()->addAction(QStringLiteral("upload_file"), this, &FileEditWindow::uploadLocalFile);
    uploadAction->setText(i18n("上传本地文件…"));
    uploadAction->setIcon(QIcon::fromTheme(QStringLiteral("document-import")));
    actionCollection()->setDefaultShortcut(uploadAction, QKeySequence(QStringLiteral("Ctrl+U")));

    auto *submitAction = actionCollection()->addAction(QStringLiteral("submit_file"), this, &FileEditWindow::saveFile);
    submitAction->setText(i18n("提交到 GitHub"));
    submitAction->setIcon(QIcon::fromTheme(QStringLiteral("cloud-upload")));
    actionCollection()->setDefaultShortcut(submitAction, QKeySequence(QStringLiteral("Ctrl+S")));

    auto *toggleToolbar = qobject_cast<KToggleAction *>(
        KStandardAction::create(KStandardAction::ShowToolbar, this, static_cast<const char *>(nullptr), actionCollection()));
    if (toggleToolbar) {
        connect(toggleToolbar, &QAction::toggled, this, [this](bool checked) {
            const auto bars = toolBars();
            for (KToolBar *bar : bars) { bar->setVisible(checked); }
        });
    }
    auto *toggleStatusbar = qobject_cast<KToggleAction *>(
        KStandardAction::create(KStandardAction::ShowStatusbar, this, static_cast<const char *>(nullptr), actionCollection()));
    if (toggleStatusbar) {
        connect(toggleStatusbar, &QAction::toggled, this, [this](bool checked) {
            statusBar()->setVisible(checked);
        });
    }

    KStandardAction::close(this, &QWidget::close, actionCollection());
}

QString FileEditWindow::editorText() const
{
    return m_document ? m_document->text() : QString();
}

void FileEditWindow::applySyntaxHighlighting()
{
    if (!m_document) {
        return;
    }
    const QString selected = m_language->currentData().toString();
    KSyntaxHighlighting::Repository repo;
    KSyntaxHighlighting::Definition def;
    if (selected.isEmpty()) {
        def = repo.definitionForFileName(m_path->text().trimmed());
    } else {
        def = repo.definitionForName(selected);
    }
    if (def.isValid()) {
        m_document->setHighlightingMode(def.name());
        statusBar()->showMessage(i18n("语法高亮：%1", def.name()), 3000);
    } else {
        m_document->setHighlightingMode(QStringLiteral("None"));
    }
}

void FileEditWindow::onHighlightingChanged(int)
{
    applySyntaxHighlighting();
}

void FileEditWindow::onPathChanged()
{
    // 路径或分支改过后 sha 失效，必须重新加载
    m_sha.clear();
    m_loaded = false;
    if (!m_path->text().trimmed().isEmpty()) {
        applySyntaxHighlighting();
    }
}

void FileEditWindow::setBusy(bool busy)
{
    m_busy = busy;
    m_loadButton->setEnabled(!busy);
    m_saveButton->setEnabled(!busy);
}

void FileEditWindow::statusBarHint(const QString &message)
{
    statusBar()->showMessage(message, 5000);
}

void FileEditWindow::loadFile()
{
    const QString path = m_path->text().trimmed();
    if (path.isEmpty()) {
        KMessageBox::information(this, i18n("请先填写文件路径。"));
        return;
    }
    if (path.startsWith(QLatin1Char('/'))) {
        KMessageBox::information(this, i18n("路径不要以 / 开头，例如 docs/说明.md。"));
        return;
    }

    setBusy(true);
    m_sha.clear();
    m_loaded = false;

    const QString branch = m_branch->text().trimmed();
    const QString query = branch.isEmpty()
        ? QString()
        : QStringLiteral("?ref=") + QString::fromUtf8(QUrl::toPercentEncoding(branch));

    m_client->get(QStringLiteral("/repos/%1/contents/%2%3").arg(m_repo, path, query),
                  [this, path](const QJsonDocument &doc, const QString &error) {
                      setBusy(false);
                      if (!error.isEmpty()) {
                          if (error.contains(QLatin1String("404"))) {
                              m_document->setText(QString());
                              m_document->setModified(false);
                              m_loaded = true;
                              m_fileInfo->setText(i18n("新文件：%1（还不存在，提交时会创建）", path));
                              applySyntaxHighlighting();
                              statusBarHint(i18n("新文件：%1", path));
                              return;
                          }
                          KMessageBox::error(this, error, i18n("加载失败"));
                          return;
                      }
                      if (!doc.isObject()) {
                          KMessageBox::error(this, i18n("接口返回的不是文件对象"));
                          return;
                      }

                      const QJsonObject obj = doc.object();
                      const QString encoding = obj.value(QStringLiteral("encoding")).toString();
                      if (encoding != QLatin1String("base64")) {
                          KMessageBox::error(this, i18n("这个文件是 %1 编码，暂不支持编辑。", encoding));
                          return;
                      }
                      const QByteArray raw = QByteArray::fromBase64(
                          obj.value(QStringLiteral("content")).toString().toUtf8());
                      m_document->setText(QString::fromUtf8(raw));
                      m_document->setModified(false);
                      m_sha = obj.value(QStringLiteral("sha")).toString();
                      m_loaded = true;
                      m_fileInfo->setText(i18n("%1 · %2 字节 · sha %3", path, raw.size(), m_sha.left(8)));
                      applySyntaxHighlighting();
                      statusBarHint(i18n("已加载 %1（%2 字节）", path, raw.size()));
                  });
}

void FileEditWindow::saveFile()
{
    if (m_busy) {
        return;
    }

    const QString path = m_path->text().trimmed();
    const QString message = m_commitMessage->text().trimmed();
    if (path.isEmpty()) {
        KMessageBox::information(this, i18n("请先填写文件路径。"));
        return;
    }
    if (!m_loaded) {
        KMessageBox::information(this, i18n("文件还没加载过。请先点「加载文件」获取 sha，"
                                            "确认是新文件后才能直接提交。"));
        return;
    }
    if (message.isEmpty()) {
        KMessageBox::information(this, i18n("请填写提交信息，GitHub 要求每次提交都有说明。"));
        return;
    }

    const bool isNew = m_sha.isEmpty();
    const QString branch = m_branch->text().trimmed();
    const QString action = isNew ? i18n("新建文件") : i18n("修改文件");

    QString confirm = i18n("即将向远端仓库提交：")
        + QStringLiteral("<ul><li>") + i18n("操作：%1", action) + QStringLiteral("</li>")
        + QStringLiteral("<li>") + i18n("仓库：%1", m_repo) + QStringLiteral("</li>")
        + QStringLiteral("<li>") + i18n("路径：%1", path.toHtmlEscaped()) + QStringLiteral("</li>")
        + QStringLiteral("<li>") + i18n("分支：%1", branch.isEmpty() ? i18n("（默认分支）") : branch.toHtmlEscaped())
        + QStringLiteral("</li><li>") + i18n("提交信息：%1", message.toHtmlEscaped()) + QStringLiteral("</li></ul>");

    if (KMessageBox::questionTwoActions(this, confirm, i18n("确认提交文件"),
                                        KGuiItem(i18n("确认提交")), KGuiItem(i18n("取消")))
        != KMessageBox::PrimaryAction) {
        return;
    }

    setBusy(true);

    QJsonObject body;
    body.insert(QStringLiteral("message"), message);
    body.insert(QStringLiteral("content"), QString::fromUtf8(editorText().toUtf8().toBase64()));
    if (!m_sha.isEmpty()) {
        body.insert(QStringLiteral("sha"), m_sha);
    }
    if (!branch.isEmpty()) {
        body.insert(QStringLiteral("branch"), branch);
    }

    m_client->put(QStringLiteral("/repos/%1/contents/%2").arg(m_repo, path), body,
                  [this](const QJsonDocument &, const QString &error) {
                      setBusy(false);
                      if (error.isEmpty()) {
                          m_document->setModified(false);
                          statusBarHint(i18n("文件已提交到 GitHub"));
                      } else {
                          KMessageBox::error(this, error, i18n("提交失败"));
                      }
                  });
}


void FileEditWindow::uploadLocalFile()
{
    if (!m_client->hasToken()) {
        KMessageBox::information(this, i18n("上传文件需要访问令牌。"), i18n("需要令牌"));
        return;
    }

    const QString localPath = QFileDialog::getOpenFileName(this, i18n("选择要上传的文件"));
    if (localPath.isEmpty()) {
        return;
    }
    QFile file(localPath);
    if (!file.open(QIODevice::ReadOnly)) {
        KMessageBox::error(this, i18n("无法读取文件：%1", localPath));
        return;
    }
    const QByteArray raw = file.readAll();
    file.close();

    // 目标路径：用文件名，允许用户在顶部路径框里改目录
    const QString currentDir = m_path->text().trimmed();
    const int slash = currentDir.lastIndexOf(QLatin1Char('/'));
    const QString dir = slash >= 0 ? currentDir.left(slash) : QString();
    const QString fileName = QFileInfo(localPath).fileName();
    const QString targetPath = dir.isEmpty() ? fileName : dir + QLatin1Char('/') + fileName;

    const QString message = m_commitMessage->text().trimmed();
    if (message.isEmpty()) {
        KMessageBox::information(this, i18n("请先在底部填写提交信息。"));
        return;
    }

    const QString branch = m_branch->text().trimmed();
    if (KMessageBox::questionTwoActions(this,
            i18n("即将上传 <b>%1</b>（%2 字节）到 <b>%3/%4</b>，分支 %5。\n\n这会真实改动远端仓库。",
                 localPath, raw.size(), m_repo, targetPath.toHtmlEscaped(),
                 branch.isEmpty() ? i18n("默认分支") : branch.toHtmlEscaped()),
            i18n("确认上传文件"), KGuiItem(i18n("上传")), KGuiItem(i18n("取消")))
        != KMessageBox::PrimaryAction) {
        return;
    }

    setBusy(true);
    QJsonObject body;
    body.insert(QStringLiteral("message"), message);
    body.insert(QStringLiteral("content"), QString::fromLatin1(raw.toBase64()));
    if (!branch.isEmpty()) {
        body.insert(QStringLiteral("branch"), branch);
    }
    // 如果目标已存在，contents API 要求带 sha；先 GET 一下
    m_client->get(QStringLiteral("/repos/%1/contents/%2").arg(m_repo, targetPath),
                  [this, body, targetPath](const QJsonDocument &doc, const QString &) mutable {
                      if (doc.isObject()) {
                          const QString sha = doc.object().value(QStringLiteral("sha")).toString();
                          if (!sha.isEmpty()) {
                              body.insert(QStringLiteral("sha"), sha);
                          }
                      }
                      m_client->put(QStringLiteral("/repos/%1/contents/%2").arg(m_repo, targetPath), body,
                                    [this, targetPath](const QJsonDocument &, const QString &error) {
                                        setBusy(false);
                                        if (error.isEmpty()) {
                                            m_path->setText(targetPath);
                                            statusBarHint(i18n("文件已上传：%1", targetPath));
                                        } else {
                                            KMessageBox::error(this, error, i18n("上传失败"));
                                        }
                                    });
                  });
}




void FileEditWindow::splitView()
{
    if (!m_document || m_secondView) {
        // 已分屏则收起
        if (m_secondView && m_splitter) {
            m_secondView->hide();
            m_secondView->deleteLater();
            m_secondView = nullptr;
            m_splitter->setSizes({1, 0});
            statusBar()->showMessage(i18n("已关闭分屏"), 3000);
        }
        return;
    }

    // 同一个 Document 的第二个 View，左右并排——KTextEditor 原生支持多视图，
    // 两个视图看到的是同一份内容，滚动/光标独立，适合对照上下文。
    m_secondView = m_document->createView(m_splitter);
    m_splitter->addWidget(m_secondView);
    m_splitter->setSizes({450, 450});
    m_secondView->show();
    statusBar()->showMessage(i18n("已开启分屏对比"), 3000);
}

void FileEditWindow::toggleSplit()
{
    splitView();
}

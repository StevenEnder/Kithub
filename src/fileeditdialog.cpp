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
#include <QComboBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSplitter>
#include <QStatusBar>
#include <QTabWidget>
#include <QUrl>
#include <QPointer>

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

    // setupGUI 之后才注册第一个 view 的 GUI client——
    // 让编辑器的撤销/重做等动作合并进菜单，又不触发构建期遍历。
    if (!m_tabStates.isEmpty() && m_tabStates.first().view) {
        guiFactory()->addClient(m_tabStates.first().view);
    }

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

    // ---- 顶部：路径 / 分支 / 语法 ----
    auto *topForm = new QFormLayout;

    m_path = new QLineEdit(central);
    m_path->setPlaceholderText(i18n("docs/说明.md"));
    m_path->setClearButtonEnabled(true);
    connect(m_path, &QLineEdit::textChanged, this, &FileEditWindow::onPathChanged);
    topForm->addRow(i18n("文件路径："), m_path);

    m_branchEdit = new QLineEdit(central);
    m_branchEdit->setPlaceholderText(i18n("main"));
    connect(m_branchEdit, &QLineEdit::textChanged, this, [this](const QString &text) {
        m_branch = text.trimmed();
    });
    topForm->addRow(i18n("分支："), m_branchEdit);

    m_language = new QComboBox(central);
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

    // ---- 中部：多标签页，每页一个 QSplitter（内含 KTextEditor View）----
    // View 的父链是 QTabWidget 页 → QSplitter → View；最小实验证明这条链
    // 不会让 setupGUI 卡死（此前卡死是旧实现里 tabCloseRequested 的递归调用）。
    m_tabs = new QTabWidget(central);
    m_tabs->setTabsClosable(true);
    m_tabs->setMovable(true);
    connect(m_tabs, &QTabWidget::currentChanged, this, &FileEditWindow::onTabChanged);
    connect(m_tabs, &QTabWidget::tabCloseRequested, this, &FileEditWindow::closeTab);
    layout->addWidget(m_tabs, 1);

    // ---- 底部：提交信息（全局，不属于单个标签）----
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

    // 语言下拉框：系统自带的语法定义
    KSyntaxHighlighting::Repository repo;
    m_language->addItem(i18n("（自动检测）"), QString());
    for (const auto &def : repo.definitions()) {
        if (def.name().isEmpty() || def.name() == QLatin1String("None")) {
            continue;
        }
        m_language->addItem(def.name(), def.name());
    }

    // 第一个标签
    newTab();
}

void FileEditWindow::setupActions()
{
    auto *reloadAction = actionCollection()->addAction(QStringLiteral("reload_file"), this, &FileEditWindow::loadFile);
    reloadAction->setText(i18n("重新加载文件"));
    reloadAction->setIcon(QIcon::fromTheme(QStringLiteral("view-refresh")));
    actionCollection()->setDefaultShortcut(reloadAction, QKeySequence::Refresh);

    auto *newTabAction = actionCollection()->addAction(QStringLiteral("new_tab"), this, &FileEditWindow::newTab);
    newTabAction->setText(i18n("新建标签页"));
    newTabAction->setIcon(QIcon::fromTheme(QStringLiteral("tab-new")));
    actionCollection()->setDefaultShortcut(newTabAction, QKeySequence(QStringLiteral("Ctrl+T")));

    auto *closeTabAction = actionCollection()->addAction(QStringLiteral("close_tab"), this, &FileEditWindow::closeCurrentTab);
    closeTabAction->setText(i18n("关闭当前标签页"));
    closeTabAction->setIcon(QIcon::fromTheme(QStringLiteral("tab-close")));
    // 不设 Ctrl+W：跟 KStandardAction::close 的标准快捷键冲突，KXMLGUI 处理时会卡死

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

FileEditWindow::TabState &FileEditWindow::currentTab()
{
    if (m_currentTab < 0 || m_currentTab >= m_tabStates.size()) {
        static TabState dummy;
        return dummy;
    }
    return m_tabStates[m_currentTab];
}

const FileEditWindow::TabState &FileEditWindow::currentTab() const
{
    if (m_currentTab < 0 || m_currentTab >= m_tabStates.size()) {
        static const TabState dummy;
        return dummy;
    }
    return m_tabStates[m_currentTab];
}

void FileEditWindow::newTab()
{
    saveCurrentTabState();

    TabState state;
    state.splitter = new QSplitter(Qt::Horizontal, m_tabs);
    state.document = KTextEditor::Editor::instance()->createDocument(this);
    state.view = state.document->createView(state.splitter);
    state.view->setMinimumHeight(300);
    state.splitter->addWidget(state.view);

    const int index = m_tabs->addTab(state.splitter, i18n("未命名"));
    m_tabStates.append(state);
    m_tabs->setCurrentIndex(index);   // 触发 onTabChanged → restoreTabState
}

void FileEditWindow::closeTab(int index)
{
    if (index < 0 || index >= m_tabStates.size()) {
        return;
    }
    if (m_tabs->count() == 1) {
        // 最后一个标签不销毁，只清空——保证窗口始终有编辑器
        m_path->clear();
        currentTab().document->setText(QString());
        currentTab().document->setModified(false);
        return;
    }

    const TabState state = m_tabStates.at(index);
    m_tabs->removeTab(index);
    m_tabStates.remove(index);
    if (state.splitter) {
        state.splitter->deleteLater();
    }
    if (state.document) {
        state.document->deleteLater();
    }
}

void FileEditWindow::saveCurrentTabState()
{
    if (m_currentTab < 0 || m_currentTab >= m_tabStates.size()) {
        return;
    }
    TabState &state = m_tabStates[m_currentTab];
    state.path = m_path->text().trimmed();
    m_branch = m_branchEdit->text().trimmed();
    // sha / loaded 在 loadFile / onPathChanged 时已直接写进 TabState，这里不覆盖
}

void FileEditWindow::restoreTabState(int index)
{
    if (index < 0 || index >= m_tabStates.size()) {
        return;
    }
    const TabState &state = m_tabStates.at(index);

    // 全部 blockSignals：切换标签不能触发 onPathChanged → applySyntaxHighlighting 级联
    m_path->blockSignals(true);
    m_path->setText(state.path);
    m_path->blockSignals(false);

    m_language->blockSignals(true);
    const int langIndex = m_language->findData(state.document->highlightingMode());
    m_language->setCurrentIndex(langIndex >= 0 ? langIndex : 0);
    m_language->blockSignals(false);

    if (state.path.isEmpty()) {
        m_fileInfo->setText(i18n("填写路径后点「加载文件」"));
    } else if (state.loaded) {
        m_fileInfo->setText(i18n("%1 · 已加载", state.path));
    } else {
        m_fileInfo->setText(i18n("%1 · 未加载", state.path));
    }
}

void FileEditWindow::onTabChanged(int index)
{
    saveCurrentTabState();
    m_currentTab = index;
    restoreTabState(index);
}

QString FileEditWindow::editorText() const
{
    return currentTab().document ? currentTab().document->text() : QString();
}

void FileEditWindow::applySyntaxHighlighting()
{
    auto &tab = currentTab();
    if (!tab.document) {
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
        tab.document->setHighlightingMode(def.name());
        statusBar()->showMessage(i18n("语法高亮：%1", def.name()), 3000);
    } else {
        tab.document->setHighlightingMode(QStringLiteral("None"));
    }
}

void FileEditWindow::onHighlightingChanged(int)
{
    applySyntaxHighlighting();
}

void FileEditWindow::onPathChanged()
{
    // 路径改过后 sha 失效，必须重新加载
    auto &tab = currentTab();
    tab.sha.clear();
    tab.loaded = false;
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

    const int tabIndex = m_currentTab;
    setBusy(true);
    auto &tab = currentTab();
    tab.sha.clear();
    tab.loaded = false;

    const QString query = m_branch.isEmpty()
        ? QString()
        : QStringLiteral("?ref=") + QString::fromUtf8(QUrl::toPercentEncoding(m_branch));

    QPointer<FileEditWindow> guard(this);
    m_client->get(QStringLiteral("/repos/%1/contents/%2%3").arg(m_repo, path, query),
                  [this, guard, tabIndex, path](const QJsonDocument &doc, const QString &error) {
                      if (!guard) return;
                      setBusy(false);
                      if (tabIndex < 0 || tabIndex >= m_tabStates.size()) {
                          return; // 标签在请求途中被关掉了
                      }
                      auto &tab = m_tabStates[tabIndex];
                      if (!error.isEmpty()) {
                          if (error.contains(QLatin1String("404"))) {
                              tab.document->setText(QString());
                              tab.document->setModified(false);
                              tab.loaded = true;
                              if (tabIndex == m_currentTab) {
                                  m_fileInfo->setText(i18n("新文件：%1（还不存在，提交时会创建）", path));
                                  applySyntaxHighlighting();
                              }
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
                      tab.document->setText(QString::fromUtf8(raw));
                      tab.document->setModified(false);
                      tab.sha = obj.value(QStringLiteral("sha")).toString();
                      tab.loaded = true;

                      // 更新标签标题为文件名
                      const QString name = path.mid(path.lastIndexOf(QLatin1Char('/')) + 1);
                      m_tabs->setTabText(tabIndex, name);

                      if (tabIndex == m_currentTab) {
                          m_fileInfo->setText(i18n("%1 · %2 字节 · sha %3", path, raw.size(), tab.sha.left(8)));
                          applySyntaxHighlighting();
                      }
                      statusBarHint(i18n("已加载 %1（%2 字节）", path, raw.size()));
                  });
}

void FileEditWindow::saveFile()
{
    if (m_busy) {
        return;
    }

    auto &tab = currentTab();
    const QString path = m_path->text().trimmed();
    const QString message = m_commitMessage->text().trimmed();
    if (path.isEmpty()) {
        KMessageBox::information(this, i18n("请先填写文件路径。"));
        return;
    }
    if (!tab.loaded) {
        KMessageBox::information(this, i18n("文件还没加载过。请先点「加载文件」获取 sha，"
                                            "确认是新文件后才能直接提交。"));
        return;
    }
    if (message.isEmpty()) {
        KMessageBox::information(this, i18n("请填写提交信息，GitHub 要求每次提交都有说明。"));
        return;
    }

    const bool isNew = tab.sha.isEmpty();
    const QString action = isNew ? i18n("新建文件") : i18n("修改文件");

    QString confirm = i18n("即将向远端仓库提交：")
        + QStringLiteral("<ul><li>") + i18n("操作：%1", action) + QStringLiteral("</li>")
        + QStringLiteral("<li>") + i18n("仓库：%1", m_repo) + QStringLiteral("</li>")
        + QStringLiteral("<li>") + i18n("路径：%1", path.toHtmlEscaped()) + QStringLiteral("</li>")
        + QStringLiteral("<li>") + i18n("分支：%1", m_branch.isEmpty() ? i18n("（默认分支）") : m_branch.toHtmlEscaped())
        + QStringLiteral("</li><li>") + i18n("提交信息：%1", message.toHtmlEscaped()) + QStringLiteral("</li></ul>");

    if (KMessageBox::questionTwoActions(this, confirm, i18n("确认提交文件"),
                                        KGuiItem(i18n("确认提交")), KGuiItem(i18n("取消")))
        != KMessageBox::PrimaryAction) {
        return;
    }

    const int tabIndex = m_currentTab;
    setBusy(true);

    QJsonObject body;
    body.insert(QStringLiteral("message"), message);
    body.insert(QStringLiteral("content"), QString::fromUtf8(tab.document->text().toUtf8().toBase64()));
    if (!tab.sha.isEmpty()) {
        body.insert(QStringLiteral("sha"), tab.sha);
    }
    if (!m_branch.isEmpty()) {
        body.insert(QStringLiteral("branch"), m_branch);
    }

    QPointer<FileEditWindow> guard(this);
    m_client->put(QStringLiteral("/repos/%1/contents/%2").arg(m_repo, path), body,
                  [this, guard, tabIndex](const QJsonDocument &, const QString &error) {
                      if (!guard) return;
                      setBusy(false);
                      if (error.isEmpty()) {
                          if (tabIndex >= 0 && tabIndex < m_tabStates.size()) {
                              m_tabStates[tabIndex].document->setModified(false);
                          }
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

    if (KMessageBox::questionTwoActions(this,
            i18n("即将上传 <b>%1</b>（%2 字节）到 <b>%3/%4</b>，分支 %5。\n\n这会真实改动远端仓库。",
                 localPath, raw.size(), m_repo, targetPath.toHtmlEscaped(),
                 m_branch.isEmpty() ? i18n("默认分支") : m_branch.toHtmlEscaped()),
            i18n("确认上传文件"), KGuiItem(i18n("上传")), KGuiItem(i18n("取消")))
        != KMessageBox::PrimaryAction) {
        return;
    }

    setBusy(true);
    QJsonObject body;
    body.insert(QStringLiteral("message"), message);
    body.insert(QStringLiteral("content"), QString::fromLatin1(raw.toBase64()));
    if (!m_branch.isEmpty()) {
        body.insert(QStringLiteral("branch"), m_branch);
    }

    QPointer<FileEditWindow> guard(this);
    m_client->get(QStringLiteral("/repos/%1/contents/%2").arg(m_repo, targetPath),
                  [this, guard, body, targetPath](const QJsonDocument &doc, const QString &) mutable {
                      if (!guard) return;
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
    auto &tab = currentTab();
    if (!tab.document) {
        return;
    }
    if (tab.secondView) {
        tab.secondView->hide();
        tab.secondView->deleteLater();
        tab.secondView = nullptr;
        tab.splitter->setSizes({1, 0});
        statusBar()->showMessage(i18n("已关闭分屏"), 3000);
        return;
    }

    tab.secondView = tab.document->createView(tab.splitter);
    tab.splitter->addWidget(tab.secondView);
    tab.splitter->setSizes({450, 450});
    tab.secondView->show();
    statusBar()->showMessage(i18n("已开启分屏对比"), 3000);
}


void FileEditWindow::closeCurrentTab()
{
    closeTab(m_tabs ? m_tabs->currentIndex() : -1);
}


void FileEditWindow::openSecondTabForSelfTest(const QString &path)
{
    newTab();
    m_path->setText(path);
    loadFile();
}


void FileEditWindow::selectTabForSelfTest(int index)
{
    if (m_tabs && index >= 0 && index < m_tabs->count()) {
        m_tabs->setCurrentIndex(index);
    }
}

# Kithub

> 🌐 **语言 / Language**：**简体中文** ｜ [English](README.en.md)

**版本 1.2.0 · 2026-12-09**

❤️一个原生 KDE 桌面应用：在 Linux 上同时管理 **GitHub 在线协作**💻 和 **本地 Git 仓库**📦。
GitHub Desktop 没有 Linux 官方版，浏览器标签又关不掉——Kithub 就是补这个缺口的。

**默认启动显示欢迎页**（最近仓库 + 快捷入口），主界面是**多标签工作区**——每个仓库一个标签，
可以同时打开多个仓库，切换时各自的状态（列表、选中项、滚动位置）都保留。

> [!WARNING]
> 可能存在无法预测的 bug。

> [!NOTE]
> 本人大学课业繁重，后续项目将随缘维护；
> 可以提交 issues 以反馈问题；
> 如果这个项目可以解决你们的痛点，麻烦点个 star ⭐。

> **安全模型**：只读操作随便点；**任何写操作都要二次确认**，逐条列出改动后才真正发请求。
> 没有令牌时写操作直接拒绝。本地 git 提交也必须先填信息、勾选文件。

| | |
| --- | --- |
| 技术栈 | C++20 · Qt 6 · KDE Frameworks 6 · KTextEditor（Kate 引擎） |
| 许可 | GPL-3.0-or-later |
| 平台 | Linux / KDE Plasma（其它桌面环境也能跑，只是少些集成） |
| 安装位置 | 用户目录 `~/.local`，不碰系统文件 |

> **一句话安全模型**：只读操作随便点；**任何写操作都要二次确认**，逐条列出改动后才真正发请求。
> 没有令牌时，写操作直接拒绝。本地 git 提交也必须先填信息、勾选文件。

---

## 目录

1. [快速开始](#1-快速开始) —— 三步跑起来
2. [依赖](#2-依赖) —— 缺什么装什么📦
3. [编译](#3-编译) —— 开发模式与正式安装🔧
4. [安装 / 卸载](#4-安装--卸载) —— 装到用户目录，删得干净
5. [登录与令牌](#5-登录与令牌) —— 怎么拿 token、要哪些权限
6. [使用指南](#6-使用指南) —— 主窗口、在线协作、本地仓库、编辑器
7. [命令行](#7-命令行) —— 所有开关一览
8. [常见问题](#8-常见问题) —— 启动器找不到、配额、网络
9. [项目结构](#9-项目结构) —— 想改代码时从哪下手

---

## 1. 快速开始

已经装好了？直接看[使用指南](#6-使用指南)。想从源码跑起来：

```bash
# 1) 装依赖（Debian / Ubuntu）
sudo apt install build-essential cmake ninja-build qt6-base-dev extra-cmake-modules \
  libkf6coreaddons-dev libkf6config-dev libkf6configwidgets-dev libkf6i18n-dev \
  libkf6xmlgui-dev libkf6widgetsaddons-dev libkf6notifications-dev \
  libkf6texteditor-dev libkf6syntaxhighlighting-dev libkf6parts-dev

# 2) 编译并安装到用户目录
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_INSTALL_PREFIX="$HOME/.local"
cmake --build build
cmake --install build
kbuildsycoca6 --noincremental

# 3) 在启动器里搜 "Kithub"，或命令行直接跑
~/.local/bin/kithub
```

开发时不想安装，用 `./run.sh` 直接编译+运行（已配好资源搜索路径）。

---

## 2. 依赖

### Debian / Ubuntu

```bash
sudo apt install build-essential cmake ninja-build qt6-base-dev extra-cmake-modules \
  libkf6coreaddons-dev libkf6config-dev libkf6configwidgets-dev libkf6i18n-dev \
  libkf6xmlgui-dev libkf6widgetsaddons-dev libkf6notifications-dev \
  libkf6texteditor-dev libkf6syntaxhighlighting-dev libkf6parts-dev
```

### Arch

```bash
sudo pacman -Syu --needed \
  base-devel cmake ninja qt6-base extra-cmake-modules \
  kf6-kcoreaddons kf6-kconfig kf6-kconfigwidgets kf6-ki18n \
  kf6-kxmlgui kf6-kwidgetsaddons kf6-notifications \
  kf6-ktexteditor kf6-ksyntaxhighlighting kf6-kparts
```

### 版本要求

| 组件 | 最低版本 | 说明 |
| --- | --- | --- |
| CMake | 3.20 | |
| C++ 编译器 | C++20 | GCC / Clang 均可 |
| Qt | 6.7 | Core / Gui / Widgets / Network |
| KDE Frameworks | 6.0 | 用到 CoreAddons、Config、ConfigWidgets、I18n、XmlGui、WidgetsAddons |
| KTextEditor | KF6 | 编辑器引擎（Kate 同款） |
| KSyntaxHighlighting | KF6 | 459 种语言语法定义 |
| KNotifications | KF6 | 系统通知中心 |

> 其它发行版装对应的 `-devel` / `-dev` 包即可，按上面组件名对应安装。

本机实测环境：Qt 6.11.2 + KDE Frameworks 6.29，Ubuntu 26.10 / KDE Plasma。

---

## 3. 编译

### 方式 A：开发模式（改代码用）

```bash
./run.sh                 # 自动 cmake + build + 设置资源路径 + 启动
./run.sh --self-test     # 也可以带应用参数
```

`run.sh` 会把 `build/share` 加进 `XDG_DATA_DIRS`，所以未安装时也能找到菜单描述文件（`.rc`）。

### 方式 B：正式安装

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_INSTALL_PREFIX="$HOME/.local"
cmake --build build
cmake --install build
kbuildsycoca6 --noincremental
```

> ⚠️ **前缀必须在 configure 阶段给**。desktop 文件里的 `Exec` 是 `configure_file` 展开的绝对路径，
> 用 `cmake --install build --prefix ~/.local` 事后改前缀，会让菜单项指向错误位置。

### 用 CMake Preset

仓库带了 `CMakePresets.json`，两种方式等价：

```bash
cmake --preset debug && cmake --build --preset debug       # → build/
cmake --preset release && cmake --build --preset release   # → build-release/
```

---

## 4. 安装 / 卸载

### 装了哪些文件

全部在用户目录，**不写 `/usr`，不需要 root**：

| 文件 | 位置 |
| --- | --- |
| 可执行文件 | `~/.local/bin/kithub` |
| 启动器条目 | `~/.local/share/applications/io.github.kithub.desktop` |
| AppStream 元数据 | `~/.local/share/metainfo/io.github.kithub.metainfo.xml` |
| 图标 | `~/.local/share/icons/hicolor/scalable/apps/io.github.kithub.svg` |
| 菜单/工具栏描述 | `~/.local/share/kxmlgui5/kithub/*.rc` |

### 启动器里搜不到？

```bash
kbuildsycoca6 --menutest | grep -i kithub   # 有输出=已收录（在「开发」分类）
```

没输出就重跑 `kbuildsycoca6 --noincremental`。
菜单项的 `Exec` 是绝对路径，不依赖启动器进程的 PATH——这点在 Plasma 6 上很关键
（systemd 启动的会话不读 `~/.profile`）。

### 卸载

```bash
rm ~/.local/bin/kithub \
   ~/.local/share/applications/io.github.kithub.desktop \
   ~/.local/share/metainfo/io.github.kithub.metainfo.xml \
   ~/.local/share/icons/hicolor/scalable/apps/io.github.kithub.svg
rm -rf ~/.local/share/kxmlgui5/kithub
kbuildsycoca6 --noincremental
```

> 想连个人配置一起删，再执行 `rm -rf ~/.config/kithub ~/.config/kithubrc`。
> **令牌存在 `~/.config/kithub/token`**，删之前确认你不再需要它。

---

## 5. 登录与令牌

### 不登录能用吗？

能。公开仓库的浏览、Issues、PR、代码树都走匿名 API，配额 **60 次/小时**。
只是看不到自己的私有仓库，也没有通知页。

### 登录方式

界面：**文件 → 设置访问令牌…** 粘贴 token。
程序按下面顺序读取，优先级从高到低：

1. 环境变量 `KITHUB_TOKEN` 或 `GITHUB_TOKEN`
2. `~/.config/kithub/token`（权限 0600，由程序写入）

### 需要哪些权限

Classic token 勾选：

| 用途 | scope |
| --- | --- |
| 列仓库（含私有）、读写 Issues / PR / 文件 | `repo` |
| 通知页 | `notifications` |

> Fine-grained token 没有 notifications 权限，通知页用不了；日常建议 classic token。
> OAuth 设备码登录（免手贴 token）需要注册自己的 OAuth App 并设 `KITHUB_CLIENT_ID`。

带 token 配额 **5000 次/小时**，窗口右下角实时显示余量。

---

## 6. 使用指南

### 6.1 主窗口（多标签工作区）

启动后先看到欢迎页。从欢迎页点最近仓库、或用「打开仓库…」，会在主界面**新开一个标签**；
再开另一个仓库会再开一个标签，互不干扰。`Ctrl+T` 新建空标签，菜单「文件 → 关闭当前标签页」关闭。

每个标签内部左侧是仓库列表，右侧四个标签页，用 `Ctrl+1` ~ `Ctrl+4` 切换：

| 标签 | 内容 |
| --- | --- |
| 概览 | README 渲染、星标/Fork/未关闭数、语言构成彩色条 |
| Issues | 自动剔除 PR，只显示真正的 issue |
| 拉取请求 | PR 列表，双击进详情 |
| 通知 | 未读通知，双击直达对应窗口 |

**双击通知**会跳到对应窗口：PR / Issue 直接打开详情，其它类型（Release / Discussion / Commit）退回浏览器。

主窗口菜单：

| 菜单 | 常用项 |
| --- | --- |
| 文件 | 打开仓库 / 编辑仓库设置 / 在线编辑文件 / 本地仓库 / 设置令牌 |
| 视图 | 刷新 / 四个标签页切换 / 工具栏与状态栏显隐 |
| 仓库 | 在浏览器打开 / 复制网址或仓库名 |
| 帮助 | 关于 Kithub / 关于 KDE |

### 6.2 欢迎页与"我"

**欢迎页**（默认启动即显示；也可从菜单 文件 → 欢迎页，或 `kithub --welcome` 再次打开）：仿 Kate 的欢迎视图——左侧快捷操作
（打开仓库 / 搜索 / 我的主页 / 本地仓库 / 设置令牌），右侧最近仓库列表（最多 8 条，点击直达）。
打开过的仓库会自动记录，可在「设置 → 应用设置」里清空。

**我的主页**（`Ctrl+` 菜单 视图 → 我的主页，或 `kithub --profile`）：
- 头像、昵称、简介、公开仓库/关注者/正在关注统计
- **贡献热力图**：13 周 × 7 天的绿色方块网格，按天聚合 PushEvent
- 个人 README（与用户名同名的仓库里的 README.md，Markdown 渲染）
- 公开仓库列表（星标数 / 语言）

> 贡献图说明：GitHub REST 没有 contributions 端点（只有 GraphQL 有），
> 所以用 `/events/public` 最近 300 条事件按天聚合 PushEvent——是"最近活动的近似视图"，
> 不是官方贡献图。界面上已明确标注数据来源。

### 6.3 在线协作

**PR 详情窗口**（`kithub --pr owner/repo#123`）：描述 Markdown + 改动文件列表 + 逐文件 diff。
diff 左侧是新文件行号栏，**点击行号就能在那行发评论**，已有评论的行号画小圆点。

**Issue 详情窗口**：描述 + 标签 + 全部评论，一条竖向流，跟网页版阅读习惯一致。

**评论与评审**：
- 发表评论：`Ctrl+Return`，弹确认框后 POST
- 回复评论：PR 右栏按 `in_reply_to_id` 组成线程，回复缩进显示，乱序返回也不丢
- 提交评审：APPROVE / REQUEST_CHANGES / COMMENT 三选一，二次确认
- 关闭 / 重开 Issue 或 PR：菜单操作 + 确认框

**代码浏览器**（`Ctrl+B`）：左侧 GitHub 目录树，可逐层展开到任意深度；右侧用 Kate 引擎显示文件，
459 种语言按扩展名自动高亮。文件只读，不会误改。

**Release 与下载**（`Ctrl+Shift+R`）：列出 Release（预发布标 `pre`）、Markdown 发布说明、
assets 表（文件名/大小/下载数/类型），选中后下载到本地。

**远端提交历史**（`Ctrl+Shift+H`）：提交列表 + 选中的彩色 patch。

**在线编辑文件**（`Ctrl+Shift+E`）：填路径 → 点「加载文件」（拿 sha）→ 编辑 → 填提交信息 → 确认提交。
文件不存在时按新建处理。路径或分支改动会让 sha 失效，自动要求重新加载。

### 6.4 编辑器

点「在线编辑文件」打开的是独立大窗口，底层就是 **Kate 的编辑引擎**：

- 459 种语言语法高亮，按扩展名自动检测，也能在「语法」下拉框手动切
- 行号栏、右侧 minimap 缩略图、代码折叠、括号匹配、自动缩进
- 撤销重做 `Ctrl+Z` / `Ctrl+Y`
- Kate 原生状态栏：行列号、插入/覆盖模式、软制表符宽度、UTF-8、拼写语言
- **多标签页**：`Ctrl+T` 新建，每标签独立路径 / sha / 语法模式，切换自动保存恢复
- **分屏对比** `Ctrl+Shift+S`：同一文档开两个视图左右并排，光标和滚动独立
- **上传本地文件** `Ctrl+U`：直接读原始字节 base64，二进制文件也支持

窗口底部填提交信息（第一行标题，第二行起正文），点「提交到 GitHub」前会弹出逐项确认。

### 6.5 本地仓库

**文件 → 本地仓库…**（`Ctrl+Shift+G`），或直接 `kithub --repo-dir ~/code/xxx`：

- 列出改动文件（`M` / `A` / `D` / `R` / `??`），**勾选即暂存**
- 右侧看真实 diff：已暂存看 `--cached`，未跟踪文件用 `/dev/null` 对比生成「全新增」
- 左侧分支列表，一键切换；切远程分支会自动建同名跟踪分支
- 拉取用 `--ff-only`（宁可失败也不造意外合并提交）；推送无上游时自动 `-u origin`
- 底部提交框：填信息 → 提交（走 `git commit -F -`，长信息不会被命令行截断）
- 克隆：填 URL + 目标目录，进度显示在状态栏
- **提交历史** `Ctrl+H`：表格 +「图」列，自绘 lane 竖线和提交圆点，能看到分支分叉与 merge
- **冲突解决**：有冲突时工具栏出现「解决冲突（N）…」，逐块选「我方 / 对方 / 两边都要 / 稍后决定」，
  「保存当前文件并暂存」会重建文件并 `git add`。merge 和 rebase 冲突都能处理。

### 6.6 讨论、设置与搜索

**讨论页**（仓库菜单 → 讨论…，或 `kithub --discussions owner/repo`）：
按分类（Announcements / Q&A / Ideas）浏览 Discussions，列表 + 详情 + 评论线程，
支持发起新讨论（二次确认）。用 GitHub Discussions REST API，不需要 GraphQL。

**设置页**（仓库菜单 → 仓库设置…，或 `kithub --settings owner/repo`）：
两个标签——仓库设置（描述 / 主页 / 话题 / 默认分支 / 可见性 / Issues·Wiki 开关，
只提交改过的字段，逐项确认）与应用设置（系统通知开关、清空最近仓库）。

**搜索仓库**（`Ctrl+Shift+F`，或 `kithub --search`）：
关键词 + 分类筛选（语言 / 最低 star / 排序 / topic），结果表格显示仓库名、星标、语言、
更新日期、描述，双击在浏览器打开。搜索 API 限流 10 次/分钟，所以点「搜索」才发请求。

### 6.7 菜单入口小技巧

安装后启动器「开发」分类有 **Kithub** 条目；右键条目还有「打开最近的本地仓库」，
直接进上次用过的仓库，不必先开主窗口找路径。它读 `~/.config/kithubrc` 的 `lastLocalRepo`。

工具栏按钮太多时：**设置 → 显示工具栏** 可以隐藏，或用 KDE 的工具栏配置对话框自定义排列。

---

## 7. 命令行

```bash
kithub                          # 正常启动
kithub --repo owner/repo        # 直接打开仓库
kithub --pr owner/repo#123      # 直接打开 PR diff 窗口
kithub --issue owner/repo#123   # 直接打开 Issue 窗口
kithub --welcome                # 欢迎页
kithub --profile                # 我的主页（含贡献热力图）
kithub --discussions owner/repo # 讨论页
kithub --settings owner/repo    # 设置页
kithub --search                 # 仓库搜索（可用 KITHUB_QUERY 预填）
kithub --browse owner/repo      # 代码浏览器
kithub --releases owner/repo    # Release 与下载
kithub --commits owner/repo     # 远端提交历史
kithub --edit-repo owner/repo   # 仓库设置编辑
kithub --edit-file owner/repo   # 文件编辑器（路径可用 KITHUB_EDIT_PATH 预填）

kithub --repo-dir ~/code/xxx    # 本地仓库窗口
kithub --last-repo              # 上次的本地仓库
kithub --conflicts ~/code/xxx   # 冲突解决窗口
kithub --history ~/code/xxx     # 提交历史窗口

kithub --self-test              # 不开窗口，打一次 API 验证网络与令牌
kithub --git-status ~/code/xxx  # 只打印 git 状态解析结果（自检用）
```

开发/自检用的截图开关：

```bash
KITHUB_SHOT_DELAY=3000 QT_QPA_PLATFORM=offscreen \
  kithub --repo owner/repo --screenshot /tmp/ui.png
```

`KITHUB_API_BASE` 可指向 GitHub Enterprise（如 `https://ghe.example.com/api/v3`），
也可以指向本地假 API 做无网界面自检。

---

## 8. 常见问题

**Q：启动器里搜不到 Kithub？**
先跑 `kbuildsycoca6 --noincremental`，再用 `kbuildsycoca6 --menutest | grep -i kithub` 确认收录。
菜单项在「开发」分类。

**Q：提示 API 配额用完了？**
匿名 60 次/小时，登录 5000 次/小时。配好令牌后右下角能看到余量。

**Q：本地 git 操作卡住不动？**
多半是私有仓库要账号密码。程序已设 `GIT_TERMINAL_PROMPT=0` 禁止交互式等待，
如果仍卡住，检查远端 URL 和令牌的 `repo` 权限。

**Q：代码浏览器点开文件是空白？**
v1.2.1 已修复（只读文档写入前需临时开放）。如果还遇到，请看信息栏是否报告「写入编辑器失败」。

**Q：能改主题配色吗？**
界面跟随 KDE 系统配色方案（Material You / Breeze 等）自动适配，不需要单独设置。
diff 着色也针对明暗两套配色做了处理。

**Q：为什么请求是串行的？**
实测校园网 PPPoE 下并发请求会挂死；单请求队列稳定，顺带避免触发二级限流。
代价是首屏稍慢，但客户端没有并发需求。

---

## 9. 项目结构

想改代码时按这张表找入口：

| 位置 | 内容 |
| --- | --- |
| `src/githubclient.*` | REST 封装：串行队列、分页、限流、错误归一、二进制下载 |
| `src/tokenstore.*` | 令牌读写（0600，环境变量优先） |
| `src/mainwindow.*` | 主窗口：仓库列表 + 四标签页 |
| `src/pullrequestwindow.*` / `issuewindow.*` | PR / Issue 详情窗口 |
| `src/commentthread.*` | 评论按 `in_reply_to_id` 线程化（纯函数） |
| `src/diffview.*` / `diffgutter.*` | diff 着色与新文件行号栏（点击发评论） |
| `src/codebrowserwindow.*` | 代码浏览器：目录树 + KTextEditor 只读查看 |
| `src/releasewindow.*` | Release 列表与 assets 下载 |
| `src/fileeditdialog.*` | 多标签编辑器 + 在线编辑/上传 |
| `src/gitrunner.*` / `localrepowindow.*` | 本地 git 封装与仓库窗口 |
| `src/conflictparser.*` / `mergeconflictwindow.*` | 冲突解析（纯函数）与逐块解决窗口 |
| `src/historywindow.*` / `graphmodel.*` / `graphdelegate.*` | 提交历史表格与自绘分叉图 |
| `src/welcomewindow.*` | 欢迎页：快捷操作 + 最近仓库 |
| `src/repoworkspace.*` | 单个仓库标签：列表 + 四页 + 独立加载状态 |
| `src/profilewindow.*` | 个人主页：资料 + 贡献热力图 + README |
| `src/discussionwindow.*` | Discussions 分类浏览与详情 |
| `src/settingswindow.*` | 仓库设置与应用设置 |
| `src/searchwindow.*` | 分类搜索仓库 |
| `src/notificationhelper.*` | KDE 通知中心集成 |
| `src/oauthflow.*` | OAuth Device Flow |
| `data/` | desktop / AppStream / 图标 |
| `tests/fake_api.py` | 本地假 GitHub API，确定性界面自检 |

### 本地自检（不烧真实配额）

```bash
python3 tests/fake_api.py &                     # 监听 127.0.0.1:8765
KITHUB_API_BASE=http://127.0.0.1:8765 \
KITHUB_TOKEN=dummy \
QT_QPA_PLATFORM=offscreen \
./build/bin/kithub --repo steven/lasernote --screenshot /tmp/ui.png
```

假接口返回固定数据，覆盖目录树、评论线程、写操作等分支。
它故意放了一条带 `pull_request` 标记的 issue，用来验证 Issues 页会把它剔到 PR 页——
这个过滤逻辑当初就是被它抓出来的 bug。

### 几条设计约定

- **写操作先确认再发请求**：代码里没有跳过确认的开关；自检靠直接链接 `githubclient.cpp` 测写方法。
- **只提交改过的字段**：编辑对话框打开时先 GET 原值，PATCH body 只含差异项。
- **更新文件必须带 sha**：contents API 的硬性要求，流程固定「加载 → 编辑 → 提交」。
- **本地 git 三条硬规则**：禁交互提示、token 走环境变量（不进命令行和 `.git/config`）、一次只跑一个 git 命令。
- **diff 不接语法高亮器**：patch 是残缺片段，按 `+` / `-` / `@@` 上色反而更准。

## 10. 本地化

源码里的界面字符串是**中文原文**；英文翻译在 `po/en.po`，用 `msgfmt` 编译后安装到
`~/.local/share/locale/<语言>/LC_MESSAGES/kithub.mo`。

KI18n 把 `en` / `en_US` 当作源语言，对它们**故意不加载翻译目录**（因为默认就是源码原文）。
所以安装时把英文目录同时装成 **`en_GB`**：

```bash
# 中文界面（默认，直接用源码原文，不加载翻译文件）
kithub

# 英文界面
LANG=en_GB.UTF-8 LANGUAGE=en_GB kithub
```

要加其它语言：把 `po/en.po` 复制成 `po/<语言>.po`，翻译其中的 `msgstr` 字段后重新构建即可——
`cmake --install` 会自动处理所有 `*.po`。模板是 `po/kithub.pot`，新增 `i18n()` 调用后重新生成：

```bash
xgettext --from-code=UTF-8 --language=C++ \
  --keyword=i18n --keyword=i18nc:1c,2 --keyword=i18np:1,2 --keyword=i18ncp:1c,2,3 \
  -o po/kithub.pot $(grep -v '^#' po/POTFILES.in | grep -v '^$')
msgmerge --update po/en.po po/kithub.pot
```

> 英文版 README 见 [README.en.md](README.en.md)。

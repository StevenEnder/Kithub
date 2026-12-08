# Kithub

**当前版本：1.2.0**（2026-12-08；「关于 Kithub」对话框与 AppStream 元数据同步）

原生 KDE GitHub 客户端（Qt 6 + KDE Frameworks 6）。Linux 上 GitHub Desktop 没有官方版，
Web 端又绑不住任务栏——这个就是补那个缺口的。

**读默认安全，写必须确认**：浏览类操作（仓库 / Issues / PR / 通知 / 语言统计）全是 GET；
v0.6 起新增的写操作（改仓库设置、在线编辑/新建文件）会弹确认框，逐条列出改动后才发请求，
没有令牌时直接拒绝。本地 git 操作（v0.4）都在你自己机器上，提交前要填信息、勾文件。

## 现在能做什么

- 登录后列出你的仓库（含私有，按最近 push 排序），支持过滤
- 仓库概览：描述、星标 / Fork / 未关闭数、语言、默认分支，README 直接渲染成 Markdown
- Issues 列表（自动剔除 PR）、拉取请求列表、通知列表
- **双击 PR 行 → PR 详情窗口**：描述 Markdown + 改动文件列表 + 逐文件 diff（语义着色）
- **双击 Issue 行 → Issue 详情窗口**：描述 + 标签 + 全部评论（一条竖向流，跟网页版阅读习惯一致）
- **双击通知 → 直达对应窗口**：`PullRequest` 开 PR 窗口，`Issue` 开 Issue 窗口，
  其它类型（Release / Discussion / Commit）才退回浏览器
- 未登录也能用 **打开仓库…** 看任意公开仓库（配额 60 次/小时）

### 全功能补全（v1.0）

- **rebase 冲突**：与 merge 共用解析层，已用真实 rebase 冲突仓库验证（`git rebase --continue` 通过）
- **提交历史分叉图**：本地历史窗口新增「图」列，自绘 lane 竖线 + 提交圆点 + merge 曲线（`git log %p`）
- **代码浏览器**（`Ctrl+B`）：GitHub 目录树 + KTextEditor 语法高亮看文件（`--browse owner/repo`），
  支持逐层展开到任意深度
- **Release 与下载**（`Ctrl+Shift+R`）：列出 Release（含预发布/draft 标记）、Markdown 发布说明、
  assets 表（文件名/大小/下载数/类型），选中后下载到本地目录（`--releases owner/repo`）
- **关闭 Issue / PR**：确认框后 PATCH state，可重开
- **提交 Review**：APPROVE / REQUEST_CHANGES / COMMENT 三选一，二次确认
- **KNotification**：新通知数增加时推送系统通知；写操作成功/失败也推送，可开关
- **二进制文件上传**：编辑器「上传本地文件」直接读字节 base64，不要求 UTF-8
- **分屏对比**：同一文档两个 KTextEditor View 左右并排
- **OAuth Device Flow**（`KITHUB_CLIENT_ID`）：设备码授权，免手贴 token
- **真机写操作自检脚本**：见工作区 `kithub-真机写操作自检.sh`（需你在测试仓库上执行）

- **编辑器多文件标签页**（v1.2）：`Ctrl+T` 新建、`Ctrl+W` 之外的菜单关闭标签；
  每标签独立 path / sha / 加载状态 / 语法模式，切换自动保存恢复；每标签内还能分屏。

### 提交历史与评论（v0.8）

- **远端提交历史**（`Ctrl+Shift+H`，或仓库菜单「查看提交历史…」）：独立窗口，左列提交、
  右列该提交的彩色 patch（复用本地历史的 DiffView）。未登录也能看公开仓库
- **Diff 行号栏**：diff 视图左侧显示**新文件行号**（`-` 行无号，`@@ +c,d @@` 决定起始值），
  点击行号即可在那行发行内评论；已有评论的行号画小圆点
- **PR 行内评论线程**（v0.8 核心）：PR 窗口右栏是评论面板，按 `in_reply_to_id` 组成树——
  首评在上、回复缩进在下。支持「回复选中评论」，线程乱序返回也不丢（孤儿评论当根处理）
- **发表评论**：Issue 和 PR 都有「发表评论…」（`Ctrl+Return`），走确认框后 POST。
  PR 的顶层讨论用 `/issues/{n}/comments`，行内评论用 `/pulls/{n}/comments/{id}/replies`

> 所有评论写操作都带确认框，列出目标位置和正文摘要；没有令牌时直接拒绝。

### 远端写操作（v0.6）

- **语法统计**：概览页顶部一条按字节数占比的彩色语言条 + 百分比图例（对应网页版仓库首页那条）
- **编辑仓库设置**（`Ctrl+E`）：描述 / 主页 / 话题 / 默认分支 / 公开私有 / Issues 与 Wiki 开关。
  只提交真正改过的字段；点保存后弹窗逐条列出「旧值 → 新值」，确认才写入
- **在线编辑 / 新建文件**（`Ctrl+Shift+E`）：填路径 → 加载（拿 sha）→ 编辑 → 填提交信息 → 确认提交。
  文件不存在时按新建处理，已存在必须带 sha（GitHub contents API 的硬性要求）
- **类 Kate 编辑器**（v0.9）：文件编辑用 **KTextEditor**（Kate 的引擎），独立大窗口（1100×760）：
  - **459 种语言语法高亮**，按扩展名自动检测，也可手动切换
  - 行号栏、minimap 缩略图、代码折叠、括号匹配、自动缩进、撤销重做（Ctrl+Z/Y）
  - Kate 原生状态栏：行列号、插入/覆盖模式、软制表符宽度、UTF-8、拼写语言
  - 菜单「文件 / 编辑 / 设置 / 帮助」，编辑菜单含完整编辑动作

### 菜单与工具栏（v0.7）

每个窗口的菜单都按功能分组，常用操作同时放在工具栏上。 toolbar 和状态栏的显示/隐藏
可在「设置」菜单里切换，KXmlGui 会记住选择。

**主窗口**

| 菜单 | 内容 |
| --- | --- |
| 文件 | 打开仓库 / 打开上次的仓库 / 编辑仓库设置 / 编辑新建文件 / 本地仓库 / 设置令牌 / 退出 |
| 视图 | 刷新 / 跳到概览·Issues·PR·通知（Ctrl+1~4）/ 显示工具栏·状态栏 |
| 仓库 | 在浏览器打开当前仓库 / 复制仓库网址 / 复制仓库名 |
| 设置 | 快捷键配置 |
| 帮助 | 关于 Kithub / 关于 KDE |

工具栏：刷新、打开仓库、打开上次、编辑仓库设置、编辑文件、本地仓库、浏览器打开、设置令牌。

**本地仓库窗口**：文件（打开/克隆/终端/复制路径/关闭）、仓库（刷新/全部暂存·取消暂存/拉取/推送/历史/冲突/远端浏览器）、设置。
工具栏涵括以上大部分动作。

**详情窗口**：PR / Issue 有刷新、浏览器打开、复制网页链接、关闭；历史窗口有复制哈希、复制提交标题、在文件管理器打开；冲突窗口有全用我方、全用对方、保存并暂存。后两者另有「提交」「解决」菜单分类。

> 说明：工具栏按钮过多时可用「设置 → 显示工具栏」隐藏，或用 KDE 的工具栏配置对话框自定义排列。

### 本地仓库（v0.4）

`文件 → 本地仓库…`（Ctrl+Shift+G），或命令行 `kithub --repo-dir ~/code/xxx`：

- 打开任意本地 git 仓库，列出改动文件（`M` / `A` / `D` / `R` / `??`），**勾选即暂存**
- 右侧看该文件的 diff（已暂存的看 `--cached`，未跟踪的用 `/dev/null` 对比生成「全新增」）
- 左侧分支列表（本地带图标、远程标注），一键切换；切远程分支会自动建同名跟踪分支
- 拉取（`--ff-only`，宁可失败也不给你造意外合并提交）、推送（没有上游时自动 `-u origin`）
- 底部提交框：填信息 → 提交（走 `git commit -F -`，长信息不会被命令行截断）
- 克隆：填 URL + 目标目录，进度实时显示在状态栏
- **提交历史**（`Ctrl+H`）：表格列出哈希/标题/作者/日期/分支引用，选中即看该 commit 的 patch
- **冲突解决**：见下一节

## 构建

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
./run.sh
```

装到用户目录（不动系统）。**前缀要在 configure 期给**，因为 desktop 里的
`Exec` 是由 `configure_file` 展开成绝对路径的：

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_INSTALL_PREFIX="$HOME/.local"
cmake --build build
cmake --install build
kbuildsycoca6 --noincremental     # 刷新启动器缓存
```

> 为什么不用 `cmake --install build --prefix ~/.local`：那样 configure 期算出的
> `KDE_INSTALL_FULL_BINDIR` 还是默认前缀，desktop 里的绝对路径会指错地方。
>
> 装完在启动器里搜不到？先跑 `kbuildsycoca6 --menutest | grep -i kithub`，
> 有输出说明菜单已收录（分类在「开发」）；没输出就重跑 `kbuildsycoca6`。

### 应用程序菜单入口

安装后在启动器「开发」分类能搜到 **Kithub**，描述写明了它同时管 GitHub 与本地 Git。
右键条目还有一个动作：**打开最近的本地仓库**——直接进上次用过的仓库窗口，
不必先开主窗口再找路径。它读 `~/.config/kithubrc` 里的 `lastLocalRepo`，
只要用 `--repo-dir` 或界面打开过一次本地仓库就会自动记下。

> desktop 里的 `Exec` 是 configure 期展开的绝对路径，不依赖启动器进程的 PATH
> （Plasma 6 由 systemd 启动，不读 `~/.profile`，只写 `kithub` 会被整条隐藏）。

卸载（全部是用户级文件，删掉即可）：

```bash
rm ~/.local/bin/kithub
rm ~/.local/share/applications/io.github.kithub.desktop
rm ~/.local/share/metainfo/io.github.kithub.metainfo.xml
rm ~/.local/share/icons/hicolor/scalable/apps/io.github.kithub.svg
rm -rf ~/.local/share/kxmlgui5/kithub
```

## 访问令牌

程序只读一个 token，两种来源（优先级从高到低）：

1. 环境变量 `KITHUB_TOKEN` / `GITHUB_TOKEN`
2. `~/.config/kithub/token`（权限 0600，由程序写入）

在界面里 **文件 → 设置访问令牌…** 粘贴即可。需要勾的 scope：

| 用途 | Classic token scope |
| --- | --- |
| 列仓库 + 读 Issues / PR（含私有） | `repo` |
| 通知页 | `notifications` |
| 只看公开仓库 | 不用登录 |

Fine-grained token 走不通通知（它没有 notifications 权限），日常用 classic token 更省事。

**配额**：带 token 5000 次/小时，不带 60 次/小时。窗口右下角实时显示余量。

## 命令行

```bash
kithub                       # 正常启动
kithub --repo owner/repo     # 直接打开某个仓库
kithub --pr owner/repo#123   # 直接打开一个 PR 的 diff 窗口（可做桌面快捷方式）
kithub --issue owner/repo#123  # 直接打开一个 Issue 窗口
kithub --repo-dir ~/code/xxx   # 直接打开本地仓库窗口
kithub --last-repo             # 打开上次的本地仓库（桌面菜单右键动作走这条）
kithub --git-status ~/code/xxx # 不开窗口，打印 git 状态解析结果（自检用）
kithub --browse owner/repo    # 打开 GitHub 代码浏览器
kithub --releases owner/repo  # 打开 Release 与下载窗口
kithub --commits owner/repo   # 打开远端提交历史窗口
kithub --edit-repo owner/repo  # 打开仓库设置编辑对话框
kithub --edit-file owner/repo  # 打开文件编辑对话框（路径可用 KITHUB_EDIT_PATH 预填）
kithub --conflicts ~/code/xxx  # 直接打开冲突解决窗口
kithub --history ~/code/xxx    # 直接打开提交历史窗口
kithub --self-test          # 不开窗口，只打一次 API 请求（ssh/CI 里验证网络与令牌）
kithub --screenshot a.png    # 离屏渲染截图（开发自检用，配 QT_QPA_PLATFORM=offscreen）
                            # 延迟可用 KITHUB_SHOT_DELAY=毫秒 调整，默认 8000
```

## 自检 / 无网也能验界面

真实 API 有配额（未登录 60 次/小时），每次调界面都烧配额不划算。
`tests/fake_api.py` 起一个本地假接口，返回固定数据，用于验证列表渲染与错误分支：

```bash
python3 tests/fake_api.py &                       # 监听 127.0.0.1:8765
KITHUB_API_BASE=http://127.0.0.1:8765 \
KITHUB_TOKEN=dummy \
QT_QPA_PLATFORM=offscreen \
./build/bin/kithub --repo steven/lasernote --screenshot /tmp/ui.png
```

`KITHUB_API_BASE` 同时是 GitHub Enterprise 的接入点（改成 `https://ghe.example.com/api/v3`）。
假接口里故意放了一条带 `pull_request` 标记的 issue，用来确认 Issues 页会把它剔到 PR 页——
这个过滤逻辑当初就是被它抓出来的 bug。

## 目录

| 位置 | 内容 |
| --- | --- |
| `src/githubclient.*` | REST 封装：串行请求队列、分页、限流与错误归一 |
| `src/tokenstore.*` | 令牌读写（0600 文件，环境变量优先） |
| `src/mainwindow.*` | 主窗口：左侧仓库列表 + 右侧四页 |
| `src/pullrequestwindow.*` | PR 详情窗口（描述 + 文件列表 + diff） |
| `src/issuewindow.*` | Issue 详情窗口（描述 + 标签 + 评论） |
| `src/detailui.rc` | 两个详情窗口共用的界面描述（动作名一致，一份就够） |
| `src/gitrunner.*` | 本地 git 封装：串行队列、禁交互、token 走环境变量、porcelain 解析 |
| `src/localrepowindow.*` | 本地仓库窗口：文件/分支/diff/提交/克隆 |
| `src/conflictparser.*` | 冲突标记的解析与重建（纯函数，无界面无 git 依赖） |
| `src/mergeconflictwindow.*` | 冲突解决窗口：逐块选我方/对方/两边 |
| `src/historywindow.*` | 提交历史窗口：表格 + 选中提交的 patch |
| `src/languagebar.*` | 语言构成自绘控件：GitHub 官方语言色 + 百分比图例 |
| `src/repoeditdialog.*` | 仓库设置编辑：最小化写入面 + 逐字段确认 |
| `src/fileeditdialog.*` | 在线编辑/新建文件：GET 拿 sha → PUT contents |
| `src/githubcommitswindow.*` | 远端提交历史：commits 列表 + patch |
| `src/diffgutter.*` | diff 新文件行号栏：点击发评论、已评论行画点 |
| `src/commentthread.*` | review comments 按 in_reply_to_id 线程化（纯函数） |
| `src/commentcomposedialog.*` | 通用评论编写框（新评论/回复共用） |
| `src/diffview.*` | diff 视图 + 语义着色（按 +/−/@@ 上色，不解析语言） |
| `src/appconfig.kcfg` | KConfig XT，存上次的 GitHub 仓库与本地仓库目录 |
| `data/` | desktop / AppStream / 图标 |
| `tests/fake_api.py` | 本地假 GitHub API，确定性界面自检 |

### 冲突解决（v0.5）

有冲突时工具栏会出现醒目的「解决冲突（N）…」，打开后：

- 左侧列出所有未合并文件，右侧**逐块**展示：我方（HEAD）在左、对方在右
- 每块四个按钮：**用我方 / 用对方 / 两边都要 / 稍后决定**
- 「保存当前文件并暂存」：按你的选择重建文件 → 写盘 → `git add` 标记为已解决
- 有未决块时仍可保存（会保留 `<<<<<<<` 标记，git 不会认为它已解决）——先存一半再继续是常态
- 没有冲突标记的情况（修改/删除、两边都新增）会退化成整文件取舍：
  「整文件用我方 / 用对方 / 标记为已解决（保留工作区）」

> 为什么自己写而不用 KDiff3/Kompare：本机这两个都没装，而且逐块选择比三方合并窗口
> 更快出结果。外部工具仍然是好选择——需要时 `git mergetool` 随时可用。

## 本地 git 的三条硬规则

1. **`GIT_TERMINAL_PROMPT=0`**。否则遇到需要账号密码的私有仓库，git 会静默等输入，
   界面就永远转圈——而且没有任何报错。
2. **token 走 `GIT_CONFIG_*` 环境变量**（`http.https://github.com/.extraheader`），
   不进命令行参数（`/proc/<pid>/cmdline` 全世界可见），也不写 `.git/config`（会永久留痕）。
3. **一次只跑一个 git 命令**。git 自己会锁 index，并发只会互相打架。

另外 `git diff --no-index` 在「有差异」时退出码是 1，这不算失败——调用方要自己按需覆盖。

## 写操作的安全约定

GitHubClient 的 `patch()` / `put()` / `post()` 和 `get()` 共用同一条串行队列和同一套错误解析
（401 / 限流 / 错误文案），但对调用方有硬约束：

1. **先确认再发请求**。两个写对话框都弹逐字段 diff，用户点确认才调用 API；代码里没有
   绕过确认的开关——自检是靠直接链接 `githubclient.cpp` 测写方法，不是靠跳确认。
2. **只提交改过的字段**。编辑对话框打开时先 GET 回原值，PATCH body 只含差异项，
   避免把并发修改覆盖掉。
3. **更新文件必须带 sha**。contents API 的规则，所以流程固定「加载 → 编辑 → 提交」，
   不能跳过加载；改路径或分支会让 sha 失效，自动清空要求重新加载。
4. **binary / 非 base64 文件拒绝编辑**，不猜编码。

## diff 视图的两个取舍

**不接语法高亮器。** patch 是「打过补丁的片段」，语法树本身残缺，
用 `KSyntaxHighlighting` 去啃会得到一堆半截 token。按 `+` / `-` / `@@` 上色既准又快。

**颜色自己调，不用 `Positive/NegativeBackground`。** 本机 Material You 配色下
`NegativeBackground` 接近纯白，删除行几乎看不出底色。改成「正/负文字色 + 54 透明度」，
深色浅色两套配色都成立。

## 为什么请求是串行的

实测在同一台机器上（校园网 PPPoE）：三个并发请求只有第一个能回来，其余挂死；
强制 HTTP/1.1 后也只是多活半个。改成单请求队列后稳定。
代价是首屏慢一点，但客户端本来就没有并发需求——排队顺便把「触发二级限流」也避免了。

## 下一步（v1.3 候选）

已完成并去掉的旧条目：Issue 详情窗口、通知直达、本地 git、冲突解决、提交历史。

- 行内评论与评审线程（需要写接口 + 二次确认）
- 代码浏览（文件树 + 语法高亮，`KSyntaxHighlighting` 在这里才真正有用）
- 写操作：评论发表与回复已打通；关闭 issue、提交 review（approve/request changes）待做
- 通知中心接入 KDE 的 `KNotification`
- 文件上传支持二进制（目前只处理 UTF-8 文本，非 base64 会拒绝）
- （已完成）编辑器多文件标签页；曾误判 QTabWidget 会卡死，真实原因是
  关闭标签动作的 Ctrl+W 与 KStandardAction::close 标准快捷键冲突

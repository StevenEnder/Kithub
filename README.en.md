# Kithub

> 🌐 **Language / 语言**：**English** ｜ [简体中文](README.md)

**Version 1.2.0 · 2026-12-09**

❤️A native KDE desktop application that manages **GitHub collaboration**💻 and **local Git repositories**📦 in one place.
GitHub Desktop has no official Linux build, and browser tabs are easy to lose track of — Kithub fills that gap.

**The welcome page is shown at startup**, and the main window is a **multi-tab workspace**: one tab per repository,
so you can open several at once. Each tab keeps its own state (lists, selection, scroll position).

| | |
| --- | --- |
| Stack | C++20 · Qt 6 · KDE Frameworks 6 · KTextEditor (the Kate engine) |
| License | GPL-3.0-or-later |
| Platform | Linux / KDE Plasma (also runs on other desktops, with less integration) |
| Install location | User directory `~/.local`; no system files touched |

> [!WARNING]
> There may be unpredictable bugs.

> [!NOTE]
> The author is a university student with a heavy course load, so this project is maintained on a best-effort basis.
> Please open an issue to report problems. If this project solves a pain point for you, a star ⭐ would be appreciated.

> **Safety model**: read-only actions are free; **every write action asks for confirmation** and lists the exact changes before sending a request. Without a token, write actions are refused. Local Git commits also require a message and checked files.

---

## Contents

1. [Quick Start](#1-quick-start) — up and running in three commands
2. [Dependencies](#2-dependencies) — what to install
3. [Building](#3-building) — development mode and real install
4. [Install / Uninstall](#4-install--uninstall) — user-local files, clean removal
5. [Sign-in and Tokens](#5-sign-in-and-tokens) — how to get a token and which scopes you need
6. [Usage Guide](#6-usage-guide) — main window, collaboration, editor, local repos
7. [Command Line](#7-command-line) — every option
8. [FAQ](#8-faq) — launcher not found, quotas, networking
9. [Project Layout](#9-project-layout) — where to start when changing code
10. [Localization](#10-localization) — switching between Chinese and English

---

## 1. Quick Start

Already installed? Go to the [Usage Guide](#6-usage-guide). To build from source:

```bash
# 1) Install dependencies (Debian / Ubuntu)
sudo apt install build-essential cmake ninja-build qt6-base-dev extra-cmake-modules \
  libkf6coreaddons-dev libkf6config-dev libkf6configwidgets-dev libkf6i18n-dev \
  libkf6xmlgui-dev libkf6widgetsaddons-dev libkf6notifications-dev \
  libkf6texteditor-dev libkf6syntaxhighlighting-dev libkf6parts-dev

# 2) Build and install into the user directory
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_INSTALL_PREFIX="$HOME/.local"
cmake --build build
cmake --install build
kbuildsycoca6 --noincremental

# 3) Find "Kithub" in the launcher, or run it directly
~/.local/bin/kithub
```

For development without installing, use `./run.sh` — it compiles, sets up resource paths, and launches.

---

## 2. Dependencies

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

### Version requirements

| Component | Minimum | Notes |
| --- | --- | --- |
| CMake | 3.20 | |
| C++ compiler | C++20 | GCC or Clang |
| Qt | 6.7 | Core / Gui / Widgets / Network |
| KDE Frameworks | 6.0 | CoreAddons, Config, ConfigWidgets, I18n, XmlGui, WidgetsAddons |
| KTextEditor | KF6 | Editor engine (the one behind Kate) |
| KSyntaxHighlighting | KF6 | 459 language definitions |
| KNotifications | KF6 | System notification center |

> On other distributions, install the corresponding `-devel` / `-dev` packages using the component names above.

Verified environment: Qt 6.11.2 + KDE Frameworks 6.29, Ubuntu 26.10 / KDE Plasma.

---

## 3. Building

### Option A: Development mode

```bash
./run.sh                 # automatically configures, builds, sets resource paths, and launches
./run.sh --self-test     # application arguments work too
```

`run.sh` adds `build/share` to `XDG_DATA_DIRS` so the UI description files (`.rc`) are found without installing.

### Option B: Install properly

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_INSTALL_PREFIX="$HOME/.local"
cmake --build build
cmake --install build
kbuildsycoca6 --noincremental
```

> ⚠️ **The install prefix must be given at configure time.** The `Exec` line in the desktop file is expanded by `configure_file` into an absolute path. Using `cmake --install build --prefix ~/.local` afterwards leaves the menu entry pointing at the wrong place.

### Using CMake presets

The repository ships a `CMakePresets.json`; these are equivalent:

```bash
cmake --preset debug && cmake --build --preset debug       # → build/
cmake --preset release && cmake --build --preset release   # → build-release/
```

---

## 4. Install / Uninstall

### What gets installed

Everything lives under the user directory; **no `/usr` writes and no root required**:

| File | Location |
| --- | --- |
| Executable | `~/.local/bin/kithub` |
| Launcher entry | `~/.local/share/applications/io.github.kithub.desktop` |
| AppStream metadata | `~/.local/share/metainfo/io.github.kithub.metainfo.xml` |
| Icon | `~/.local/share/icons/hicolor/scalable/apps/io.github.kithub.svg` |
| Menu / toolbar definitions | `~/.local/share/kxmlgui5/kithub/*.rc` |
| Translations | `~/.local/share/locale/<lang>/LC_MESSAGES/kithub.mo` |

### Can't find it in the launcher?

```bash
kbuildsycoca6 --menutest | grep -i kithub   # output = registered (under the Development category)
```

If there is no output, rerun `kbuildsycoca6 --noincremental`.
The menu entry uses an absolute `Exec` path and does not depend on the launcher process's PATH — important on Plasma 6, where systemd-started sessions do not read `~/.profile`.

### Uninstall

```bash
rm ~/.local/bin/kithub \
   ~/.local/share/applications/io.github.kithub.desktop \
   ~/.local/share/metainfo/io.github.kithub.metainfo.xml \
   ~/.local/share/icons/hicolor/scalable/apps/io.github.kithub.svg
rm -rf ~/.local/share/kxmlgui5/kithub ~/.local/share/locale/*/LC_MESSAGES/kithub.mo
kbuildsycoca6 --noincremental
```

> To remove personal configuration too, also run `rm -rf ~/.config/kithub ~/.config/kithubrc`.
> **The token is stored in `~/.config/kithub/token`** — make sure you no longer need it before deleting.

---

## 5. Sign-in and Tokens

### Can I use it without signing in?

Yes. Browsing public repositories, issues, PRs, and code trees all work anonymously with a quota of **60 requests/hour**.
You just cannot see your private repositories or the notifications page.

### Signing in

In the UI: **File → Set Access Token…** and paste the token.
The app reads tokens in this order (highest priority first):

1. Environment variable `KITHUB_TOKEN` or `GITHUB_TOKEN`
2. `~/.config/kithub/token` (mode 0600, written by the app)

### Required scopes

Classic token:

| Purpose | Scope |
| --- | --- |
| List repositories (including private), read/write issues, PRs and files | `repo` |
| Notifications page | `notifications` |

> Fine-grained tokens have no notifications permission, so the notifications page will not work with them; a classic token is simpler for everyday use.
> OAuth Device Flow (no manual token pasting) requires your own OAuth App and `KITHUB_CLIENT_ID`.

With a token the quota is **5000 requests/hour**, shown live in the lower-right corner.

---

## 6. Usage Guide

### 6.1 Main Window (Multi-Tab Workspace)

The welcome page appears at startup. Clicking a recent repository — or using "Open Repository…" — opens a **new tab** in the main window; opening another repository opens another tab. `Ctrl+T` creates an empty tab, and "File → Close Current Tab" closes one.

Within each tab, the left pane is the repository list and the right pane has four pages, switchable with `Ctrl+1` … `Ctrl+4`:

| Page | Content |
| --- | --- |
| Overview | Rendered README, stars / forks / open count, colored language bar |
| Issues | Real issues only; pull requests are filtered out |
| Pull Requests | PR list; double-click for details |
| Notifications | Unread notifications; double-click jumps to the matching window |

**Double-clicking a notification** jumps to the right window: PRs and issues open their detail windows; other types (Release / Discussion / Commit) fall back to the browser.

Main-window menus:

| Menu | Common items |
| --- | --- |
| File | Open Repository / Edit Repository Settings / Edit File / Local Repository / Set Token |
| View | Refresh / four page switches / toggle toolbar and status bar |
| Repository | Open in Browser / copy URL or repository name |
| Help | About Kithub / About KDE |

### 6.2 Welcome Page and "My Profile"

**Welcome page** (shown at startup; reopen with File → Welcome or `kithub --welcome`): quick actions on the left (Open Repository / Search / My Profile / Local Repository / Set Token) and a recent-repository list on the right (up to 8 entries, click to open). Opened repositories are recorded automatically and can be cleared in Settings → Application Settings.

**My Profile** (View → My Profile, or `kithub --profile`):
- Avatar, name, bio, and public repo / follower / following counts
- **Contribution heatmap**: a 13×7 grid of green squares, PushEvents aggregated per day
- Personal README (the README.md in the repository named after your username, rendered as Markdown)
- Public repository list (stars / language)

> **Note on the heatmap:** the GitHub REST API has no contributions endpoint (only GraphQL does), so this uses `/events/public` — the last 300 public events, counting PushEvents per day. It is an *approximate recent-activity view*, not GitHub's official contribution graph. The UI labels the source explicitly.

### 6.3 Online Collaboration

**PR detail window** (`kithub --pr owner/repo#123`): description in Markdown, changed-file list, and per-file diff. The diff has a new-file line-number gutter on the left — **click a line number to comment on that line**; lines with existing comments show a dot.

**Issue detail window**: description + labels + all comments in a single vertical stream, like the web UI.

**Comments and reviews**:
- Post a comment: `Ctrl+Return`, then confirm
- Reply: PR comments are threaded by `in_reply_to_id` and shown indented; out-of-order responses still work
- Submit a review: APPROVE / REQUEST_CHANGES / COMMENT, with confirmation
- Close / reopen issues and PRs: menu action with confirmation

**Code browser** (`Ctrl+B`): GitHub directory tree on the left, expandable to any depth; the right pane uses the Kate engine to display files read-only, with automatic highlighting for 459 languages.

**Releases & Downloads** (`Ctrl+Shift+R`): release list (pre-releases marked), Markdown release notes, and an assets table (name / size / download count / type). Select a file and download it locally.

**Remote commit history** (`Ctrl+Shift+H`): commit list plus a colored patch for the selected commit.

**Edit a file online** (`Ctrl+Shift+E`): enter a path → Load File (gets the sha) → edit → enter a commit message → confirm. A missing path is treated as a new file. Changing the path or branch invalidates the sha and requires a reload.

### 6.4 Editor

Opening a file with "Edit File" gives a large standalone window powered by **Kate's editing engine**:

- 459 languages with automatic highlighting by extension, or pick one manually
- Line numbers, minimap, code folding, bracket matching, auto-indent
- Undo / redo (`Ctrl+Z` / `Ctrl+Y`)
- Kate's native status bar: line/column, insert/overwrite, tab width, UTF-8, spell-check language
- **Multiple tabs**: `Ctrl+T` creates a tab; each has its own path / sha / syntax mode, restored on switch
- **Split view** (`Ctrl+Shift+S`): two views of the same document side by side, independent cursors and scrolling
- **Upload local file** (`Ctrl+U`): reads raw bytes as base64, so binary files work

The commit message goes at the bottom (first line = subject, body from the third line), and "Commit to GitHub" shows an itemized confirmation first.

### 6.5 Local Repositories

**File → Local Repository…** (`Ctrl+Shift+G`), or `kithub --repo-dir ~/code/xxx`:

- Lists changed files (`M` / `A` / `D` / `R` / `??`); **checking a file stages it**
- Real diff on the right: `--cached` for staged files, `/dev/null` comparison for untracked files
- Branch list on the left with one-click switching; switching to a remote branch creates a tracking branch
- Pull uses `--ff-only` (fail rather than create surprise merge commits); push adds `-u origin` when there is no upstream
- Commit box at the bottom: enter a message → commit via `git commit -F -` (long messages are not truncated)
- Clone: URL + destination, progress in the status bar
- **Commit history** (`Ctrl+H`): table with a Graph column, drawn lanes and commit dots showing branch forks and merges
- **Conflict resolution**: when conflicts exist, a prominent "Resolve Conflicts (N)…" button opens a per-hunk chooser (ours / theirs / both / later); "Save Current File and Stage" rebuilds the file and runs `git add`. Both merge and rebase conflicts are supported.

### 6.6 Discussions, Settings, and Search

**Discussions** (Repository → Discussions…, or `kithub --discussions owner/repo`): browse by category (Announcements / Q&A / Ideas), with list, details and comments; start a new discussion with confirmation. Uses the GitHub Discussions REST API — no GraphQL needed.

**Settings** (Repository → Repository Settings…, or `kithub --settings owner/repo`): two tabs — repository settings (description / homepage / topics / default branch / visibility / Issues·Wiki toggles; only changed fields are submitted) and application settings (notifications and clearing recent repositories).

**Search** (`Ctrl+Shift+F`, or `kithub --search`): keyword plus filters (language / minimum stars / sort / topic), with a results table of name, stars, language, update date and description; double-click opens in the browser. The search API is limited to 10 requests/minute, so a request is sent only when you click Search.

### 6.7 Menu Tips

After installation, **Kithub** appears under the "Development" category in the launcher; right-clicking the entry offers "Open Last Local Repository", which jumps straight into your last repository window. It reads `lastLocalRepo` from `~/.config/kithubrc`, recorded whenever you open a local repository with `--repo-dir` or through the UI.

Too many toolbar buttons? Use Settings → Show Toolbar to hide it, or KDE's toolbar configuration dialog to rearrange it.

---

## 7. Command Line

```bash
kithub                          # normal startup (welcome page)
kithub --repo owner/repo        # open a repository directly
kithub --pr owner/repo#123      # open a PR diff window directly
kithub --issue owner/repo#123   # open an issue window directly
kithub --welcome                # welcome page
kithub --profile                # my profile (with contribution heatmap)
kithub --discussions owner/repo # discussions
kithub --settings owner/repo    # settings
kithub --search                 # repository search (KITHUB_QUERY pre-fills it)
kithub --browse owner/repo      # code browser
kithub --releases owner/repo    # releases and downloads
kithub --commits owner/repo     # remote commit history
kithub --edit-repo owner/repo   # repository settings editor
kithub --edit-file owner/repo   # file editor (KITHUB_EDIT_PATH pre-fills the path)

kithub --repo-dir ~/code/xxx    # local repository window
kithub --last-repo              # last local repository
kithub --conflicts ~/code/xxx   # conflict resolution window
kithub --history ~/code/xxx     # commit history window

kithub --self-test              # no window; one API request to check network and token
kithub --git-status ~/code/xxx  # print parsed git status only (self-test)
```

Development / screenshot options:

```bash
KITHUB_SHOT_DELAY=3000 QT_QPA_PLATFORM=offscreen \
  kithub --repo owner/repo --screenshot /tmp/ui.png
```

`KITHUB_API_BASE` can point at a GitHub Enterprise endpoint (e.g. `https://ghe.example.com/api/v3`) or a local fake API.

---

## 8. FAQ

**Q: Kithub is not in the launcher.**
Run `kbuildsycoca6 --noincremental`, then check `kbuildsycoca6 --menutest | grep -i kithub`. It is under "Development".

**Q: API quota exhausted?**
Anonymous is 60/hour; with a token it is 5000/hour. The remaining quota is shown in the lower-right corner once signed in.

**Q: A local git operation hangs?**
Usually a private repository asking for credentials. The app sets `GIT_TERMINAL_PROMPT=0` to prevent interactive waits; if it still hangs, check the remote URL and the token's `repo` scope.

**Q: The code browser shows a blank editor after opening a file?**
Fixed in 1.2.1 (read-only documents need writing temporarily enabled). If it recurs, check whether the info bar reports "Failed to write to the editor".

**Q: Can I change the theme?**
The UI follows the KDE color scheme (Material You / Breeze, etc.) automatically. Diff colors are tuned for both light and dark schemes.

**Q: Why are requests serialized?**
Concurrent requests hung on the author's campus PPPoE connection; a single request queue is stable and also avoids secondary rate limits. The cost is a slightly slower first paint, but a client like this has no need for concurrency.

---

## 9. Project Layout

Where to start when changing code:

| Location | Content |
| --- | --- |
| `src/githubclient.*` | REST wrapper: serialized queue, pagination, rate limits, normalized errors, binary downloads |
| `src/tokenstore.*` | Token storage (0600, environment variables take priority) |
| `src/mainwindow.*` | Main window: multi-tab workspace container and application-level actions |
| `src/repoworkspace.*` | One repository tab: list + four pages + independent loading state |
| `src/welcomewindow.*` | Welcome page: quick actions and recent repositories |
| `src/profilewindow.*` | Profile: identity + contribution heatmap + README |
| `src/pullrequestwindow.*` / `issuewindow.*` | PR / issue detail windows |
| `src/commentthread.*` | Comment threading by `in_reply_to_id` (pure function) |
| `src/diffview.*` / `diffgutter.*` | Diff coloring and new-file line-number gutter |
| `src/codebrowserwindow.*` | Code browser: directory tree + read-only KTextEditor |
| `src/releasewindow.*` | Release list and asset downloads |
| `src/discussionwindow.*` | Discussions browsing and details |
| `src/settingswindow.*` | Repository and application settings |
| `src/searchwindow.*` | Categorized repository search |
| `src/fileeditdialog.*` | Multi-tab editor + online editing / upload |
| `src/gitrunner.*` / `localrepowindow.*` | Local Git wrapper and repository window |
| `src/conflictparser.*` / `mergeconflictwindow.*` | Conflict parsing (pure function) and per-hunk resolution |
| `src/historywindow.*` / `graphmodel.*` / `graphdelegate.*` | Commit history table and custom branch graph |
| `src/notificationhelper.*` | KDE notification center integration |
| `src/oauthflow.*` | OAuth Device Flow |
| `data/` | Desktop entry / AppStream / icon |
| `po/` | Translation template and English translation |
| `tests/fake_api.py` | Local fake GitHub API for deterministic UI checks |

### Local self-test (no real quota used)

```bash
python3 tests/fake_api.py &                     # listens on 127.0.0.1:8765
KITHUB_API_BASE=http://127.0.0.1:8765 \
KITHUB_TOKEN=dummy \
QT_QPA_PLATFORM=offscreen \
./build/bin/kithub --repo steven/lasernote --screenshot /tmp/ui.png
```

The fake API returns fixed data covering directory trees, comment threads, and write paths. It deliberately includes an issue with a `pull_request` field to verify that the Issues page filters it out — a bug that fake API first caught.

### A few design decisions

- **Confirm before writing**: there is no switch to bypass confirmation; self-tests link `githubclient.cpp` directly to exercise write methods.
- **Submit only changed fields**: the editor GETs original values first and the PATCH body contains only differences.
- **Updating a file requires its sha**: a contents-API rule, hence the fixed "load → edit → commit" flow.
- **Three hard rules for local Git**: disable interactive prompts, pass the token via environment variables (never command line or `.git/config`), and run only one git command at a time.
- **No syntax highlighter in the diff view**: a patch is a fragment with an incomplete syntax tree, so coloring by `+` / `-` / `@@` is both more accurate and faster.

---

## 10. Localization

The source strings in the code are **Chinese** (the original language). The English translation lives in `po/en.po`, is compiled with `msgfmt`, and is installed to `~/.local/share/locale/<lang>/LC_MESSAGES/kithub.mo`.

KI18n treats `en` / `en_US` as source languages and deliberately skips loading a translation catalog for them. The build therefore installs the English catalog as **`en_GB`** as well:

```bash
# Chinese UI (default — original strings, no catalog loaded)
kithub

# English UI
LANG=en_GB.UTF-8 LANGUAGE=en_GB kithub
```

To add another language, copy `po/en.po` to `po/<lang>.po`, translate the `msgstr` fields, and rebuild — `cmake --install` picks up every `*.po` automatically. The template is `po/kithub.pot`; regenerate it after adding new `i18n()` calls:

```bash
xgettext --from-code=UTF-8 --language=C++ \
  --keyword=i18n --keyword=i18nc:1c,2 --keyword=i18np:1,2 --keyword=i18ncp:1c,2,3 \
  -o po/kithub.pot $(grep -v '^#' po/POTFILES.in | grep -v '^$')
msgmerge --update po/en.po po/kithub.pot
```

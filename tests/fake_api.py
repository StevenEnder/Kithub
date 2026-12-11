#!/usr/bin/env python3
"""本地假 GitHub API：给 Kithub 做确定性界面自检（不消耗真实配额）。"""
import base64
import json
import os
import re
from http.server import BaseHTTPRequestHandler, HTTPServer

REPO = "steven/lasernote"


def repo_list():
    return [
        {
            "full_name": REPO,
            "description": "把点云标注结果直接同步到 Git 的小工具",
            "stargazers_count": 37,
            "private": False,
            "language": "C++",
            "default_branch": "main",
            "forks_count": 4,
            "open_issues_count": 12,
            "html_url": "https://github.com/" + REPO,
        },
        {
            "full_name": "steven/secret-notes",
            "description": "",
            "stargazers_count": 0,
            "private": True,
            "language": "Python",
            "default_branch": "master",
            "forks_count": 0,
            "open_issues_count": 3,
            "html_url": "https://github.com/steven/secret-notes",
        },
    ]


ISSUES = [
    {
        "number": 128,
        "title": "导出 LAS 时坐标系被写成 WGS84，应该保留原投影",
        "user": {"login": "steven"},
        "updated_at": "2026-12-06T09:12:00Z",
        "html_url": "https://github.com/%s/issues/128" % REPO,
    },
    {
        "number": 127,
        "title": "标注队列在断网后会卡住不再重试",
        "user": {"login": "hit-lab"},
        "updated_at": "2026-12-05T18:40:00Z",
        "html_url": "https://github.com/%s/issues/127" % REPO,
    },
    {
        # 带 pull_request 字段 = PR，测试是否被 Issues 页正确剔除
        "number": 126,
        "title": "修复点云分块的内存泄漏",
        "user": {"login": "steven"},
        "updated_at": "2026-12-05T11:02:00Z",
        "html_url": "https://github.com/%s/pull/126" % REPO,
        "pull_request": {"url": "x"},
    },
]

PULLS = [
    {
        "number": 126,
        "title": "修复点云分块的内存泄漏",
        "user": {"login": "steven"},
        "updated_at": "2026-12-05T11:02:00Z",
        "html_url": "https://github.com/%s/pull/126" % REPO,
        "draft": False,
    },
    {
        "number": 124,
        "title": "[WIP] 尝试用 KDTree 加速邻域搜索",
        "user": {"login": "freshman"},
        "updated_at": "2026-12-03T08:20:00Z",
        "html_url": "https://github.com/%s/pull/124" % REPO,
        "draft": True,
    },
]

PR_DETAIL = {
    "number": 126,
    "title": "修复点云分块的内存泄漏",
    "user": {"login": "steven"},
    "state": "open",
    "draft": False,
    "body": """分块读取时 `BlockReader` 持有 `std::vector<Point>` 的副本，没有释放。

- 改成按 chunk 复用缓冲区
- 补了一个 500 万点的压力用例

## 影响

内存峰值从 1.8 GB 降到 320 MB。""",
    "head": {"label": "steven:fix/block-leak"},
    "base": {"label": "main"},
    "additions": 42,
    "deletions": 17,
    "changed_files": 3,
    "updated_at": "2026-12-05T11:02:00Z",
    "html_url": "https://github.com/%s/pull/126" % REPO,
}

PR_PATCH_CPP = """@@ -41,18 +41,24 @@ bool BlockReader::readNext(Block &out)
     if (!m_stream.isOpen()) {
         return false;
     }
-    std::vector<Point> buffer;
-    buffer.resize(m_chunkSize);
-    m_stream.read(buffer.data(), m_chunkSize);
-    out.points = buffer;
+    // 复用成员缓冲区，避免每块都重新分配
+    m_buffer.resize(m_chunkSize);
+    m_stream.read(m_buffer.data(), m_chunkSize);
+    out.points.assign(m_buffer.begin(), m_buffer.end());
+
+    if (out.points.empty()) {
+        qCWarning(LASERNOTE_LOG) << "chunk" << m_index << "is empty";
+        return false;
+    }
+
+    ++m_index;
     return true;
 }
 
 void BlockReader::reset()
 {
-    m_index = 0;
+    m_index = 0;
+    m_buffer.clear();
 }
@@ -70,6 +76,10 @@ int BlockReader::chunkSize() const
     return m_chunkSize;
 }
+
+void BlockReader::setChunkSize(int points)
+{
+    m_chunkSize = qMax(1000, points);
+}
"""

PR_PATCH_README = """@@ -1,7 +1,9 @@
 # LaserNote
 
-把点云标注结果同步到 Git。
+把点云标注结果同步到 Git，支持分块增量提交。
+
+## 性能
 
+500 万点的测区，全量导出约 42 秒（原 3 分 10 秒）。
"""

PR_FILES = [
    {
        "filename": "src/blockreader.cpp",
        "status": "modified",
        "additions": 30,
        "deletions": 14,
        "patch": PR_PATCH_CPP,
    },
    {
        "filename": "README.md",
        "status": "modified",
        "additions": 6,
        "deletions": 3,
        "patch": PR_PATCH_README,
    },
    {
        "filename": "tests/data/sample.las",
        "status": "added",
        "additions": 0,
        "deletions": 0,
        "patch": "",
    },
]

ISSUE_DETAIL = {
    "number": 128,
    "title": "导出 LAS 时坐标系被写成 WGS84，应该保留原投影",
    "user": {"login": "steven"},
    "state": "open",
    "created_at": "2026-12-01T08:00:00Z",
    "comments": 2,
    "labels": [{"name": "bug"}, {"name": "坐标系"}],
    "body": """导出流程最后一步调用了 `LasWriter::setCRS`，传的是硬编码的 EPSG:4326。

应该从源文件的 VLR 里读回原始投影，读不到才退回 WGS84，
并且要在日志里留一条 warning。

复现：

```bash
lasernote export --project 南岗测区 --out ./out
ogrinfo -al ./out/merged.las | grep -i "AUTHORITY"
# 期望 CGCS2000 / 3-degree Gauss-Kruger zone 42，实际 EPSG:4326
```""",
    "html_url": "https://github.com/%s/issues/128" % REPO,
}

REVIEW_COMMENTS = [
    {
        "id": 501, "user": {"login": "hit-lab"}, "body": "这里复用缓冲区是对的，但 reset 时忘了清空 m_index 会怎样？",
        "path": "src/blockreader.cpp", "line": 44, "diff_hunk": "@@ -41,18 +41,24 @@ bool readNext(Block &out)",
        "in_reply_to_id": 0, "created_at": "2026-12-05T12:00:00Z",
    },
    {
        "id": 502, "user": {"login": "steven"}, "body": "reset 里已经置 0 了，我补了 m_buffer.clear()。",
        "path": "src/blockreader.cpp", "line": 44, "diff_hunk": "@@ -41,18 +41,24 @@ bool readNext(Block &out)",
        "in_reply_to_id": 501, "created_at": "2026-12-05T12:20:00Z",
    },
    {
        "id": 503, "user": {"login": "freshman"}, "body": "空块直接 return false 会不会漏掉最后一个有效块？",
        "path": "src/blockreader.cpp", "line": 51, "diff_hunk": "@@ -41,18 +41,24 @@ bool readNext(Block &out)",
        "in_reply_to_id": 0, "created_at": "2026-12-05T13:00:00Z",
    },
]

TOKEN_POLLS = 0
NEW_ISSUE_COMMENTS = []
NEW_REVIEW_COMMENTS = []

ISSUE_COMMENTS = [
    {
        "user": {"login": "hit-lab"},
        "created_at": "2026-12-02T10:15:00Z",
        "body": "VLR 里不一定有 AUTHORITY 记录，有些老设备只写了 WKT。要不要两条路都兜一下？",
    },
    {
        "user": {"login": "steven"},
        "created_at": "2026-12-03T09:02:00Z",
        "body": "同意。先读 AUTHORITY，没有就解析 WKT，再没有才退回 4326 并打 warning。",
    },
]

NOTIFICATIONS = [
    {
        "subject": {
            "title": "有人在 #128 里 @ 了你",
            "type": "Issue",
            "url": "https://api.github.com/repos/%s/issues/128" % REPO,
        },
        "repository": {"full_name": REPO},
        "reason": "mention",
        "updated_at": "2026-12-06T10:00:00Z",
    },
    {
        "subject": {
            "title": "PR #126 需要你的 review",
            "type": "PullRequest",
            "url": "https://api.github.com/repos/%s/pulls/126" % REPO,
        },
        "repository": {"full_name": REPO},
        "reason": "review_requested",
        "updated_at": "2026-12-06T08:30:00Z",
    },
]

RELEASES = [
    {
        "tag_name": "v0.4.1",
        "name": "LAS 1.2 稳定版",
        "body": "## 更新\n\n- 支持 CGCS2000 坐标系\n- 修复大文件导出崩溃\n\n**完整变更见 CHANGELOG。**",
        "author": {"login": "steven"},
        "published_at": "2026-11-20T10:00:00Z",
        "html_url": "https://github.com/%s/releases/tag/v0.4.1" % REPO,
        "draft": False, "prerelease": False,
        "assets": [
            {"name": "lasernote-0.4.1-x86_64.AppImage", "size": 48231424, "download_count": 312,
             "content_type": "application/octet-stream",
             "browser_download_url": "http://127.0.0.1:8765/download/lasernote-0.4.1-x86_64.AppImage"},
            {"name": "source.tar.gz", "size": 1532411, "download_count": 87,
             "content_type": "application/gzip",
             "browser_download_url": "http://127.0.0.1:8765/download/source.tar.gz"},
        ],
    },
    {
        "tag_name": "v0.5.0-beta",
        "name": "分块导出预览",
        "body": "预览版，包含分块增量提交。",
        "author": {"login": "steven"},
        "published_at": "2026-12-01T08:00:00Z",
        "html_url": "https://github.com/%s/releases/tag/v0.5.0-beta" % REPO,
        "draft": False, "prerelease": True,
        "assets": [
            {"name": "lasernote-beta.deb", "size": 22118400, "download_count": 23,
             "content_type": "application/vnd.debian.binary-package",
             "browser_download_url": "http://127.0.0.1:8765/download/lasernote-beta.deb"},
        ],
    },
]

COMMITS = [
    {
        "sha": "dc0c67af1e2b3d4c5e6f7a8b9c0d1e2f3a4b5c6d",
        "commit": {"message": "feature: 改第二行\n\n行内评论的线程化测试", "author": {"name": "Steven", "date": "2026-12-07T12:00:00Z"}},
        "html_url": "https://github.com/%s/commit/dc0c67a" % REPO,
    },
    {
        "sha": "a9c2fa11e2b3d4c5e6f7a8b9c0d1e2f3a4b5c6d7e",
        "commit": {"message": "main: 也改第二行", "author": {"name": "Steven", "date": "2026-12-07T10:00:00Z"}},
        "html_url": "https://github.com/%s/commit/a9c2fa1" % REPO,
    },
    {
        "sha": "2a13cf4e2b3d4c5e6f7a8b9c0d1e2f3a4b5c6d7e8f",
        "commit": {"message": "初始", "author": {"name": "Steven", "date": "2026-12-06T08:00:00Z"}},
        "html_url": "https://github.com/%s/commit/2a13cf4" % REPO,
    },
]

COMMIT_DETAIL = {
    "sha": "dc0c67af1e2b3d4c5e6f7a8b9c0d1e2f3a4b5c6d",
    "files": [
        {"filename": "code.txt", "patch": "@@ -1,4 +1,4 @@\n 第一行\n-原始第二行\n+功能分支改的第二行\n 原始第三行\n 第四行\n"},
        {"filename": "other.txt", "patch": "@@ -1 +1,2 @@\n 其他文件\n+feature 追加\n"},
    ],
}

LANGUAGES = {
    "C++": 128430,
    "Python": 41220,
    "CMake": 15400,
    "QML": 6210,
    "Shell": 2380,
    "Lua": 940,
}

README = """# LaserNote

把点云标注结果直接同步到 Git 的小工具。

## 能力

- 读取 CloudCompare / LabelCloud 导出的标注文件
- 按分块校验坐标系与测区范围
- 一键生成可提交的差异集

> 当前版本：0.4.1（仅支持 LAS 1.2）

## 用法

```bash
lasernote export --project 哈尔滨南岗测区 --out ./out
```
""".encode("utf-8")


# 写操作会改这里的副本，并把记录追加到 KITHUB_FAKE_WRITES（便于断言）
REPO_STATE = dict(repo_list()[0])
FILE_CONTENT = README
CPP_FILE = """#include <QString>
#include <vector>

namespace laser {

// 分块读取点云，复用缓冲区避免重复分配
class BlockReader {
public:
    bool readNext(Block &out) {
        if (!m_stream.isOpen()) return false;
        m_buffer.resize(m_chunkSize);
        return !out.points.empty();
    }
private:
    std::vector<Point> m_buffer;
    int m_chunkSize = 1000;
};

} // namespace laser
""".encode("utf-8")

WRITES_LOG = os.environ.get("KITHUB_FAKE_WRITES", "/tmp/kithub-fake-writes.log")


def record(verb, path, body):
    with open(WRITES_LOG, "a", encoding="utf-8") as f:
        f.write(json.dumps({"verb": verb, "path": path, "body": body}, ensure_ascii=False) + "\n")




class Handler(BaseHTTPRequestHandler):
    def log_message(self, *args):  # 静默
        pass

    def _send(self, obj, status=200):
        body = json.dumps(obj, ensure_ascii=False).encode()
        self.send_response(status)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        # 假的限流头，界面右下角应该显示 4873/5000
        self.send_header("x-ratelimit-limit", "5000")
        self.send_header("x-ratelimit-remaining", "4873")
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        path = self.path.split("?")[0]
        if os.environ.get("KITHUB_FAKE_LOG"):
            with open(os.environ["KITHUB_FAKE_LOG"], "a") as f:
                f.write("GET " + path + "\n")
        if path == "/user/repos":
            self._send(repo_list())
        elif re.fullmatch(r"/repos/[^/]+/[^/]+/commits/[0-9a-f]{7,40}", path):
            self._send(COMMIT_DETAIL)
        elif path.endswith("/commits"):
            self._send(COMMITS)
        elif path.endswith("/languages"):
            self._send(LANGUAGES)
        elif path.endswith("/readme"):
            self._send(
                {
                    "content": base64.b64encode(README).decode(),
                    "encoding": "base64",
                }
            )
        elif re.fullmatch(r"/repos/[^/]+/[^/]+/issues/\d+/comments", path):
            self._send(ISSUE_COMMENTS + NEW_ISSUE_COMMENTS)
        elif re.fullmatch(r"/repos/[^/]+/[^/]+/issues/\d+", path):
            self._send(ISSUE_DETAIL)
        elif re.fullmatch(r"/repos/[^/]+/[^/]+/pulls/\d+/comments", path):
            self._send(REVIEW_COMMENTS + NEW_REVIEW_COMMENTS)
        elif re.fullmatch(r"/repos/[^/]+/[^/]+/pulls/\d+/files", path):
            self._send(PR_FILES)
        elif re.fullmatch(r"/repos/[^/]+/[^/]+/pulls/\d+", path):
            self._send(PR_DETAIL)
        elif path.endswith("/issues"):
            self._send(ISSUES)
        elif path.endswith("/pulls"):
            self._send(PULLS)
        elif path.endswith("/releases"):
            self._send(RELEASES)
        elif path.startswith("/download/"):
            # 二进制资产下载：返回固定字节，不走 JSON
            payload = ("FAKE-ASSET:" + path.split("/")[-1]).encode()
            self.send_response(200)
            self.send_header("Content-Type", "application/octet-stream")
            self.send_header("Content-Length", str(len(payload)))
            self.end_headers()
            self.wfile.write(payload)
        elif path == "/notifications":
            self._send(NOTIFICATIONS)
        elif path == "/user":
            self._send({
                "login": "StevenEnder", "name": "Steven Ender",
                "bio": "Linux Enthusiast | KDE Plasma Contributor",
                "public_repos": 2, "followers": 12, "following": 3,
                "html_url": "https://github.com/StevenEnder",
                "avatar_url": "http://127.0.0.1:8765/avatar.png",
                "location": "Harbin, China", "blog": "",
            })
        elif re.fullmatch(r"/users/[^/]+/repos", path):
            self._send([
                {"full_name": "StevenEnder/Kithub", "name": "Kithub",
                 "stargazers_count": 12, "language": "C++"},
                {"full_name": "StevenEnder/StevenEnder", "name": "StevenEnder",
                 "stargazers_count": 3, "language": "Markdown"},
            ])
        elif path == "/avatar.png":
            # 1x1 PNG，避免头像下载失败
            import base64 as _b64
            data = _b64.b64decode("iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mP8z8BQDwAEhQGAhKmMIQAAAABJRU5ErkJggg==")
            self.send_response(200)
            self.send_header("Content-Type", "image/png")
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            self.wfile.write(data)
        elif path.endswith("/events/public"):
            import datetime
            today = datetime.date.today()
            events = []
            for i in range(12):
                day = today - datetime.timedelta(days=i*2)
                for j in range(i % 3 + 1):
                    events.append({"type": "PushEvent", "created_at": day.isoformat() + "T10:00:00Z"})
            events.append({"type": "WatchEvent", "created_at": today.isoformat() + "T09:00:00Z"})
            self._send(events)
        elif path.endswith("/discussions/categories"):
            self._send([
                {"id": "CAT_1", "name": "Announcements", "emoji": ":mega:"},
                {"id": "CAT_2", "name": "Q&A", "emoji": ":question:"},
                {"id": "CAT_3", "name": "Ideas", "emoji": ":bulb:"},
            ])
        elif path.endswith("/discussions"):
            self._send([
                {"number": 7, "title": "欢迎来到讨论区", "category": {"name": "Announcements"},
                 "html_url": "https://github.com/steven/lasernote/discussions/7"},
                {"number": 8, "title": "如何贡献代码？", "category": {"name": "Q&A"},
                 "html_url": "https://github.com/steven/lasernote/discussions/8"},
            ])
        elif "/discussions/" in path and path.endswith("/comments"):
            self._send([
                {"user": {"login": "steven"}, "body": "这是一个示例评论。"},
            ])
        elif "/discussions/" in path:
            num = path.split("/")[-1]
            self._send({"number": int(num) if num.isdigit() else 7,
                        "title": "欢迎来到讨论区", "body": "这是示例讨论正文。",
                        "user": {"login": "steven"}, "comments": 1,
                        "category": {"name": "Announcements"}})
        elif path.startswith("/search/repositories"):
            self._send({
                "total_count": 3,
                "items": [
                    {"full_name": "KDE/kate", "stargazers_count": 4200, "language": "C++",
                     "pushed_at": "2026-12-01T00:00:00Z", "description": "KDE 的通用文本编辑器",
                     "html_url": "https://github.com/KDE/kate"},
                    {"full_name": "KDE/kdevelop", "stargazers_count": 2100, "language": "C++",
                     "pushed_at": "2026-11-20T00:00:00Z", "description": "KDE 集成开发环境",
                     "html_url": "https://github.com/KDE/kdevelop"},
                    {"full_name": "example/lidar-tool", "stargazers_count": 45, "language": "Python",
                     "pushed_at": "2026-12-05T00:00:00Z", "description": "点云处理小工具",
                     "html_url": "https://github.com/example/lidar-tool"},
                ],
            })
        elif re.fullmatch(r"/repos/[^/]+/[^/]+/contents", path):
            # 根目录列表
            self._send([
                {"name": "README.md", "type": "file", "download_url": "x"},
                {"name": "src", "type": "dir", "download_url": None},
                {"name": "docs", "type": "dir", "download_url": None},
            ])
        elif path.endswith("/contents/src"):
            self._send([
                {"name": "blockreader.cpp", "type": "file", "download_url": "x"},
                {"name": "main.cpp", "type": "file", "download_url": "x"},
                {"name": "internal", "type": "dir", "download_url": None},
            ])
        elif path.endswith("/contents/src/internal"):
            self._send([
                {"name": "detail.cpp", "type": "file", "download_url": "x"},
                {"name": "detail.h", "type": "file", "download_url": "x"},
            ])
        elif path.endswith("/contents/docs"):
            self._send([
                {"name": "guide.md", "type": "file", "download_url": "x"},
                {"name": "api", "type": "dir", "download_url": None},
            ])
        elif path.endswith("/contents/docs/api"):
            self._send([
                {"name": "index.md", "type": "file", "download_url": "x"},
            ])
        elif "/contents/" in path:
            data = CPP_FILE if path.endswith(".cpp") else FILE_CONTENT
            self._send({
                "encoding": "base64",
                "content": base64.b64encode(data).decode(),
                "sha": "abc123def456",
                "size": len(data),
            })
        elif path.endswith("/topics"):
            self._send({"names": ["git", "lidar", "cmake"]})
        elif re.fullmatch(r"/repos/[^/]+/[^/]+", path):
            self._send(REPO_STATE)
        else:
            self._send({"message": "Not Found"}, 404)


    def _read_body(self):
        length = int(self.headers.get("Content-Length", "0"))
        raw = self.rfile.read(length) if length else b"{}"
        try:
            return json.loads(raw.decode("utf-8"))
        except Exception:
            return {}

    def do_POST(self):
        path = self.path.split("?")[0]
        body = self._read_body()
        record("POST", path, {"keys": sorted(body.keys()), "body": body.get("body", "")[:40]})
        if path == "/device/code":
            self._send({
                "device_code": "fake-device-code-123",
                "user_code": "ABCD-1234",
                "verification_uri": "https://github.com/login/device",
                "interval": 1,
                "expires_in": 900,
            })
            return
        if path == "/access_token":
            # 第一次 pending，第二次成功——模拟用户授权过程
            global TOKEN_POLLS
            TOKEN_POLLS += 1
            if TOKEN_POLLS < 2:
                self._send({"error": "authorization_pending"}, 200)
            else:
                self._send({"access_token": "gho_faketoken1234567890", "token_type": "bearer", "scope": "repo,notifications"})
            return
        if path == "/repos/steven/lasernote/pulls/126/reviews":
            self._send({"id": 999, "state": "APPROVED", "body": body.get("body", "")}, 200)
            return
        m = re.fullmatch(r"/repos/[^/]+/[^/]+/issues/(\d+)/comments", path)
        if m:
            c = {"id": 900 + len(NEW_ISSUE_COMMENTS), "user": {"login": "steven"},
                 "body": body.get("body", ""), "created_at": "2026-12-07T20:00:00Z"}
            NEW_ISSUE_COMMENTS.append(c)
            self._send(c, 201)
            return
        m = re.fullmatch(r"/repos/[^/]+/[^/]+/pulls/(\d+)/comments/(\d+)/replies", path)
        if m:
            c = {"id": 800 + len(NEW_REVIEW_COMMENTS), "user": {"login": "steven"},
                 "body": body.get("body", ""), "in_reply_to_id": int(m.group(2)),
                 "path": "src/blockreader.cpp", "line": 44,
                 "created_at": "2026-12-07T20:00:00Z"}
            NEW_REVIEW_COMMENTS.append(c)
            self._send(c, 201)
            return
        m = re.fullmatch(r"/repos/[^/]+/[^/]+/pulls/(\d+)/comments", path)
        if m:
            c = {"id": 700 + len(NEW_REVIEW_COMMENTS), "user": {"login": "steven"},
                 "body": body.get("body", ""), "in_reply_to_id": 0,
                 "path": body.get("path", ""), "line": body.get("line", 0),
                 "created_at": "2026-12-07T20:00:00Z"}
            NEW_REVIEW_COMMENTS.append(c)
            self._send(c, 201)
            return
        self._send({"message": "Not Found"}, 404)

    def do_PATCH(self):
        path = self.path.split("?")[0]
        body = self._read_body()
        record("PATCH", path, body)
        if re.fullmatch(r"/repos/[^/]+/[^/]+/issues/\d+", path):
            self._send({"state": body.get("state", "open"), "number": 128})
        elif re.fullmatch(r"/repos/[^/]+/[^/]+/pulls/\d+", path):
            self._send({"state": body.get("state", "open"), "number": 126})
        elif re.fullmatch(r"/repos/[^/]+/[^/]+", path):
            REPO_STATE.update(body)  # 假实现：直接合入
            self._send(REPO_STATE)
        else:
            self._send({"message": "Not Found"}, 404)

    def do_PUT(self):
        global FILE_CONTENT
        path = self.path.split("?")[0]
        body = self._read_body()
        record("PUT", path, {"keys": sorted(body.keys()), "message": body.get("message", "")})
        if "/contents/" in path:
            FILE_CONTENT = base64.b64decode(body.get("content", ""))
            self._send({
                "content": {"path": path.split("/contents/", 1)[1],
                            "sha": "newsha789", "size": len(FILE_CONTENT)},
                "commit": {"message": body.get("message", "")},
            })
        elif path.endswith("/topics"):
            self._send({"names": body.get("names", [])})
        else:
            self._send({"message": "Not Found"}, 404)


if __name__ == "__main__":
    port = int(os.environ.get("PORT", "8765"))
    print(f"fake GitHub API on http://127.0.0.1:{port}")
    HTTPServer(("127.0.0.1", port), Handler).serve_forever()

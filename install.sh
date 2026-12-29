#!/usr/bin/env bash
# Kithub one-command installer / updater / uninstaller (user-local, no root).
#
# Usage:
#   curl -fsSL https://raw.githubusercontent.com/Ekonop/Kithub/packaging/appimage-ci/install.sh | bash
#   ./install.sh              # install or update to latest release
#   ./install.sh --uninstall  # remove installed files (keeps ~/.config/kithub)
#   ./install.sh --help
#
# Environment overrides:
#   KITHUB_REPO     GitHub repo slug (default: Ekonop/Kithub)
#   KITHUB_VERSION  Specific release tag to install (default: latest)

set -euo pipefail

REPO="${KITHUB_REPO:-Ekonop/Kithub}"
REQUESTED_VERSION="${KITHUB_VERSION:-}"
APP_ID="io.github.kithub"

BIN_DIR="${XDG_BIN_HOME:-$HOME/.local/bin}"
DATA_DIR="${XDG_DATA_HOME:-$HOME/.local/share}"
APPIMAGE_PATH="$BIN_DIR/kithub.AppImage"
WRAPPER_PATH="$BIN_DIR/kithub"
DESKTOP_PATH="$DATA_DIR/applications/${APP_ID}.desktop"
ICON_PATH="$DATA_DIR/icons/hicolor/scalable/apps/${APP_ID}.svg"

log()  { printf '[kithub-install] %s\n' "$*"; }
warn() { printf '[kithub-install] warning: %s\n' "$*" >&2; }
die()  { printf '[kithub-install] error: %s\n' "$*" >&2; exit 1; }

refresh_desktop() {
    if command -v update-desktop-database >/dev/null 2>&1; then
        update-desktop-database "$DATA_DIR/applications" >/dev/null 2>&1 || true
    fi
    if command -v gtk-update-icon-cache >/dev/null 2>&1; then
        gtk-update-icon-cache -f -t "$DATA_DIR/icons/hicolor" >/dev/null 2>&1 || true
    fi
    if command -v kbuildsycoca6 >/dev/null 2>&1; then
        kbuildsycoca6 --noincremental >/dev/null 2>&1 || true
    fi
}

uninstall() {
    log "Removing Kithub user-local installation..."
    rm -f "$APPIMAGE_PATH" "$WRAPPER_PATH" "$DESKTOP_PATH" "$ICON_PATH"
    refresh_desktop
    log "Done. User configuration and token (if any) were left untouched at ~/.config/kithub"
    exit 0
}

has_libfuse2() {
    if command -v ldconfig >/dev/null 2>&1; then
        ldconfig -p 2>/dev/null | grep -q 'libfuse\.so\.2' && return 0
    fi
    for p in /usr/lib/libfuse.so.2 /usr/lib64/libfuse.so.2 /lib/x86_64-linux-gnu/libfuse.so.2 /lib/aarch64-linux-gnu/libfuse.so.2; do
        [[ -e "$p" ]] && return 0
    done
    return 1
}

fetch_release_json() {
    local url
    if [[ -n "$REQUESTED_VERSION" ]]; then
        url="https://api.github.com/repos/${REPO}/releases/tags/${REQUESTED_VERSION}"
    else
        url="https://api.github.com/repos/${REPO}/releases/latest"
    fi
    curl -fsSL \
        -H "Accept: application/vnd.github+json" \
        -H "X-GitHub-Api-Version: 2022-11-28" \
        "$url"
}

parse_asset_url() {
    # Usage: parse_asset_url <json> <exact_name_or_suffix>
    local json="$1"
    local target="$2"
    if command -v python3 >/dev/null 2>&1; then
        python3 -c '
import json, sys
data = json.load(sys.stdin)
target = sys.argv[1]
for a in data.get("assets", []):
    name = a.get("name", "")
    if name == target or name.endswith(target):
        print(a["name"])
        print(a["browser_download_url"])
        sys.exit(0)
sys.exit(1)
' "$target" <<<"$json"
    elif command -v jq >/dev/null 2>&1; then
        jq -r --arg t "$target" '.assets[] | select(.name == $t or (.name | endswith($t))) | "\(.name)\n\(.browser_download_url)"' <<<"$json" | head -n 2
    else
        # Pure bash/grep fallback for minimal systems without python3 or jq
        local url
        url="$(grep -oE '"browser_download_url"[[:space:]]*:[[:space:]]*"[^"]*'"${target}"'"' <<<"$json" | head -n 1 | sed -E 's/.*"([^"]+)"$/\1/')"
        if [[ -n "$url" ]]; then
            printf '%s\n%s\n' "${url##*/}" "$url"
        fi
    fi
}

usage() {
    cat <<EOF
Usage: install.sh [OPTION]

Options:
  --uninstall   Remove Kithub AppImage, wrapper, desktop entry, and icon
  --help, -h    Show this help message

Environment:
  KITHUB_REPO     GitHub repository (default: Ekonop/Kithub)
  KITHUB_VERSION  Install a specific release tag (default: latest)
EOF
}

case "${1:-}" in
    --uninstall) uninstall ;;
    --help|-h)   usage; exit 0 ;;
    "")          ;;
    *)           die "Unknown option: $1 (try --help)" ;;
esac

command -v curl >/dev/null 2>&1 || die "curl is required"
command -v sha256sum >/dev/null 2>&1 || die "sha256sum is required"

RAW_ARCH="$(uname -m)"
case "$RAW_ARCH" in
    x86_64|amd64)  ARCH="x86_64" ;;
    aarch64|arm64) ARCH="aarch64" ;;
    *)             die "Unsupported architecture: $RAW_ARCH" ;;
esac

log "Querying latest release from ${REPO} (${ARCH})..."
RELEASE_JSON="$(fetch_release_json)" || die "Failed to fetch release metadata from GitHub API for ${REPO}. Check that a release exists and you are online."

APPIMAGE_INFO="$(parse_asset_url "$RELEASE_JSON" "-${ARCH}.AppImage" || true)"
[[ -n "$APPIMAGE_INFO" ]] || die "No ${ARCH} AppImage found in release."
ASSET_NAME="$(sed -n '1p' <<<"$APPIMAGE_INFO")"
ASSET_URL="$(sed -n '2p' <<<"$APPIMAGE_INFO")"

SUMS_INFO="$(parse_asset_url "$RELEASE_JSON" "SHA256SUMS" || true)"
[[ -n "$SUMS_INFO" ]] || die "No SHA256SUMS asset found in release; refusing unverified install."
SUMS_URL="$(sed -n '2p' <<<"$SUMS_INFO")"

TMPDIR="$(mktemp -d)"
trap 'rm -rf "$TMPDIR"' EXIT

log "Downloading ${ASSET_NAME}..."
curl -fL --progress-bar -o "$TMPDIR/$ASSET_NAME" "$ASSET_URL" || die "Download failed: $ASSET_URL"
curl -fsSL -o "$TMPDIR/SHA256SUMS" "$SUMS_URL" || die "Failed to download SHA256SUMS"

log "Verifying SHA256 checksum..."
EXPECTED_LINE="$(grep -E "[[:space:]\*]${ASSET_NAME}$" "$TMPDIR/SHA256SUMS" | head -n 1 || true)"
[[ -n "$EXPECTED_LINE" ]] || die "Checksum entry for ${ASSET_NAME} not found in SHA256SUMS"
EXPECTED_HASH="$(awk '{print $1}' <<<"$EXPECTED_LINE")"
ACTUAL_HASH="$(sha256sum "$TMPDIR/$ASSET_NAME" | awk '{print $1}')"
if [[ "$EXPECTED_HASH" != "$ACTUAL_HASH" ]]; then
    die "SHA256 mismatch for ${ASSET_NAME}! expected=${EXPECTED_HASH} actual=${ACTUAL_HASH}"
fi
log "Checksum OK (${ACTUAL_HASH:0:12}...)."

chmod +x "$TMPDIR/$ASSET_NAME"

mkdir -p "$BIN_DIR" "$(dirname "$DESKTOP_PATH")" "$(dirname "$ICON_PATH")"
mv -f "$TMPDIR/$ASSET_NAME" "$APPIMAGE_PATH"
chmod +x "$APPIMAGE_PATH"

USE_EXTRACT_AND_RUN=0
if ! has_libfuse2; then
    USE_EXTRACT_AND_RUN=1
    warn "libfuse2 not detected; configuring wrapper to use --appimage-extract-and-run."
    warn "For faster startup, install libfuse2 (Ubuntu: 'sudo apt install libfuse2t64', Arch: 'sudo pacman -S fuse2')."
fi

# Thin launcher wrapper handles libfuse2 fallback cleanly for both CLI and desktop entry
cat > "$WRAPPER_PATH" <<EOF
#!/usr/bin/env bash
set -euo pipefail
APPIMAGE="$APPIMAGE_PATH"
if [[ "$USE_EXTRACT_AND_RUN" -eq 1 ]] && [[ -z "\${APPIMAGE_EXTRACT_AND_RUN:-}" ]]; then
    if ! (ldconfig -p 2>/dev/null | grep -q 'libfuse\.so\.2') && [[ ! -e /usr/lib/libfuse.so.2 ]]; then
        exec "\$APPIMAGE" --appimage-extract-and-run "\$@"
    fi
fi
exec "\$APPIMAGE" "\$@"
EOF
chmod +x "$WRAPPER_PATH"

# Install icon (prefer extracting from the AppImage so it matches the release)
if (cd "$TMPDIR" && "$APPIMAGE_PATH" --appimage-extract "usr/share/icons/hicolor/scalable/apps/${APP_ID}.svg" >/dev/null 2>&1) \
   && [[ -f "$TMPDIR/squashfs-root/usr/share/icons/hicolor/scalable/apps/${APP_ID}.svg" ]]; then
    cp -f "$TMPDIR/squashfs-root/usr/share/icons/hicolor/scalable/apps/${APP_ID}.svg" "$ICON_PATH"
else
    curl -fsSL -o "$ICON_PATH" "https://raw.githubusercontent.com/${REPO}/packaging/appimage-ci/data/icons/scalable/apps/${APP_ID}.svg" \
        || warn "Could not install icon; desktop entry will still work."
fi

# Install desktop entry with absolute Exec path (works on Plasma 6 systemd sessions)
cat > "$DESKTOP_PATH" <<EOF
[Desktop Entry]
Type=Application
Name=Kithub
Name[zh_CN]=Kithub
GenericName=GitHub Client
GenericName[zh_CN]=GitHub 客户端
Comment=Browse GitHub repositories, issues and pull requests; manage local Git commits, history and conflicts
Comment[zh_CN]=浏览 GitHub 仓库、Issues 与拉取请求；管理本地 Git 提交、历史与冲突
Exec=${WRAPPER_PATH} %U
TryExec=${WRAPPER_PATH}
Icon=${APP_ID}
Terminal=false
Categories=Development;RevisionControl;
Keywords=github;git;issue;pull request;clone;commit;branch;diff;merge;conflict;
StartupNotify=true
StartupWMClass=kithub
Actions=LastRepo;

[Desktop Action LastRepo]
Name=Open last local repository
Name[zh_CN]=打开最近的本地仓库
Exec=${WRAPPER_PATH} --last-repo
Icon=${APP_ID}
EOF

refresh_desktop

log "Installed Kithub (${ASSET_NAME}):"
log "  AppImage: $APPIMAGE_PATH"
log "  Launcher: $WRAPPER_PATH"
log "  Desktop:  $DESKTOP_PATH"
log "  Icon:     $ICON_PATH"
if [[ ":$PATH:" != *":$BIN_DIR:"* ]]; then
    warn "$BIN_DIR is not in your PATH. Add 'export PATH=\"\$HOME/.local/bin:\$PATH\"' to your shell profile or launch Kithub from your app launcher."
fi
log "Note: local Git features require system 'git' to be installed."

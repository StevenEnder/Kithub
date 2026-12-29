#!/usr/bin/env bash
# Build a portable AppImage for Kithub on Arch Linux (works in containers too).
#
# Usage:
#   ./packaging/build-appimage.sh [version]
#
# Expects: cmake, ninja, gcc/clang, qt6-base, extra-cmake-modules, KF6 deps,
#          gettext, patchelf, file, curl (downloads linuxdeploy/appimagetool if
#          not already in PATH or TOOLS_DIR).
# Outputs: dist/Kithub-<version>-<arch>.AppImage, dist/SHA256SUMS,
#          and dist/Kithub-<version>-<arch>.AppImage.zsync (if zsyncmake exists).

set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT_DIR"

RAW_VERSION="${1:-$(grep -oE 'project\(kithub VERSION [0-9.]+' CMakeLists.txt | awk '{print $3}')}"
VERSION="${RAW_VERSION#v}"
ARCH="$(uname -m)"
APP_ID="io.github.kithub"
BUILD_DIR="$ROOT_DIR/build-appimage"
APPDIR="$ROOT_DIR/AppDir"
DIST_DIR="$ROOT_DIR/dist"
TOOLS_DIR="${TOOLS_DIR:-$ROOT_DIR/.appimage-tools}"

export APPIMAGE_EXTRACT_AND_RUN=1
export NO_STRIP="${NO_STRIP:-1}"
export ARCH

log() { printf '[build-appimage] %s\n' "$*" >&2; }

ensure_tool() {
    local name="$1"
    local url="$2"
    if command -v "$name" >/dev/null 2>&1; then
        command -v "$name"
        return 0
    fi
    mkdir -p "$TOOLS_DIR"
    local dest="$TOOLS_DIR/$name"
    if [[ ! -x "$dest" ]]; then
        log "Downloading $name..."
        curl -fL --retry 3 -o "$dest" "$url"
        chmod +x "$dest"
    fi
    echo "$dest"
}

LINUXDEPLOY="$(ensure_tool linuxdeploy \
    "https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-${ARCH}.AppImage")"
LINUXDEPLOY_QT="$(ensure_tool linuxdeploy-plugin-qt \
    "https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/continuous/linuxdeploy-plugin-qt-${ARCH}.AppImage")"
APPIMAGETOOL="$(ensure_tool appimagetool \
    "https://github.com/AppImage/appimagetool/releases/download/continuous/appimagetool-${ARCH}.AppImage")"

# Put plugin directory on PATH so linuxdeploy finds linuxdeploy-plugin-qt
export PATH="$TOOLS_DIR:$PATH"

log "Building Kithub ${VERSION} (${ARCH})..."
rm -rf "$BUILD_DIR" "$APPDIR"
mkdir -p "$DIST_DIR"

cmake -B "$BUILD_DIR" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX=/usr
cmake --build "$BUILD_DIR" -j"$(nproc)"
DESTDIR="$APPDIR" cmake --install "$BUILD_DIR"

# Patch AppDir desktop file: upstream uses @KDE_INSTALL_FULL_BINDIR@/kithub for
# Plasma 6 systemd user sessions, which breaks relocatable AppImage packaging.
DESKTOP_FILE="$APPDIR/usr/share/applications/${APP_ID}.desktop"
if [[ -f "$DESKTOP_FILE" ]]; then
    sed -i -E \
        -e 's|^Exec=/usr/bin/kithub|Exec=kithub|' \
        -e '/^TryExec=/d' \
        "$DESKTOP_FILE"
fi

# Verify required KF6 data files installed by CMake
[[ -d "$APPDIR/usr/share/kxmlgui5/kithub" ]] || { echo "Missing kxmlgui5 .rc files!" >&2; exit 1; }
log "Found $(find "$APPDIR/usr/share/kxmlgui5/kithub" -name '*.rc' | wc -l) XMLGUI .rc files."

# Upstream CMakeLists.txt expands $ENV{DESTDIR} at configure time in install(CODE),
# so msgfmt writes to /usr/share/locale instead of $APPDIR/usr/share/locale.
# Compile translations directly into AppDir so the AppImage is self-contained.
if command -v msgfmt >/dev/null 2>&1; then
    for po_file in "$ROOT_DIR"/po/*.po; do
        [[ -f "$po_file" ]] || continue
        lang="$(basename "$po_file" .po)"
        for variant in "$lang" en_GB; do
            dest_dir="$APPDIR/usr/share/locale/${variant}/LC_MESSAGES"
            mkdir -p "$dest_dir"
            msgfmt -o "$dest_dir/kithub.mo" "$po_file"
        done
    done
fi
log "Found $(find "$APPDIR/usr/share/locale" -name 'kithub.mo' 2>/dev/null | wc -l) kithub.mo translation file(s)."

# Defensively bundle external syntax-highlighting XML definitions if present.
# On modern Arch (KF6 6.x), definitions are compiled into libKF6SyntaxHighlighting.so
# as Qt resources, so these directories may not exist.
for syn_dir in /usr/share/kf6/syntax-highlighting /usr/share/org.kde.syntax-highlighting; do
    if [[ -d "$syn_dir" ]]; then
        rel="${syn_dir#/}"
        log "Bundling $syn_dir..."
        mkdir -p "$APPDIR/$(dirname "$rel")"
        cp -a "$syn_dir" "$APPDIR/$rel"
    fi
done

# Collect KF6/Qt6 plugins that linuxdeploy-plugin-qt does not automatically grab
# (especially KTextEditor's katepart.so and Qt's TLS backends for GitHub HTTPS).
EXTRA_PLUGINS=()
for plugin_rel in \
    kf6/parts/katepart.so \
    platforms/libqoffscreen.so \
    platforms/libqwayland.so \
    platforms/libqwayland-generic.so \
    wayland-shell-integration/libxdg-shell.so \
    wayland-decoration-client/libbradient.so \
    wayland-graphics-integration-client/libqt-plugin-wayland-egl.so \
    tls/libqopensslbackend.so \
    tls/libqcertonlybackend.so; do
    src="/usr/lib/qt6/plugins/${plugin_rel}"
    if [[ -f "$src" ]]; then
        dest="$APPDIR/usr/plugins/${plugin_rel}"
        mkdir -p "$(dirname "$dest")"
        cp -f "$src" "$dest"
        EXTRA_PLUGINS+=(--library "$dest")
        log "Bundling plugin: $plugin_rel"
    fi
done

# Ensure Qt6 QMake path is set for linuxdeploy-plugin-qt
if [[ -z "${QMAKE:-}" ]]; then
    for qm in /usr/bin/qmake6 /usr/lib/qt6/bin/qmake qmake6 qmake; do
        if command -v "$qm" >/dev/null 2>&1; then
            export QMAKE="$(command -v "$qm")"
            break
        fi
    done
fi
log "Using QMAKE=${QMAKE:-unset}"

# Deploy binary, shared libraries, Qt plugins, desktop file, and icon
export EXTRA_QT_PLUGINS="${EXTRA_QT_PLUGINS:-tls;iconengines;platformthemes}"
export DEPLOY_GTK_VERSION="${DEPLOY_GTK_VERSION:-}"

"$LINUXDEPLOY" \
    --appdir "$APPDIR" \
    --executable "$APPDIR/usr/bin/kithub" \
    --desktop-file "$DESKTOP_FILE" \
    --icon-file "$APPDIR/usr/share/icons/hicolor/scalable/apps/${APP_ID}.svg" \
    "${EXTRA_PLUGINS[@]}" \
    --plugin qt

# Make sure AppDir has a root AppStream metainfo file check & icon symlink
if [[ ! -f "$APPDIR/usr/share/metainfo/${APP_ID}.metainfo.xml" ]]; then
    mkdir -p "$APPDIR/usr/share/metainfo"
    cp -f "$ROOT_DIR/data/${APP_ID}.metainfo.xml" "$APPDIR/usr/share/metainfo/${APP_ID}.metainfo.xml"
fi

# Custom AppRun sets XDG_DATA_DIRS (for kxmlgui5 .rc & locale) and QT_PLUGIN_PATH
# (for katepart.so & Qt TLS/platform plugins).
# IMPORTANT: rm -f first because linuxdeploy creates AppRun as a symlink to
# usr/bin/kithub — writing through it would overwrite the binary!
rm -f "$APPDIR/AppRun"
cat > "$APPDIR/AppRun" <<'EOF'
#!/usr/bin/env bash
set -euo pipefail
HERE="$(dirname "$(readlink -f "$0")")"
export PATH="$HERE/usr/bin:$PATH"
export LD_LIBRARY_PATH="$HERE/usr/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export XDG_DATA_DIRS="$HERE/usr/share:${XDG_DATA_DIRS:-/usr/local/share:/usr/share}"
export QT_PLUGIN_PATH="$HERE/usr/plugins${QT_PLUGIN_PATH:+:$QT_PLUGIN_PATH}"
export QT_QPA_PLATFORM_PLUGIN_PATH="$HERE/usr/plugins/platforms${QT_QPA_PLATFORM_PLUGIN_PATH:+:$QT_QPA_PLATFORM_PLUGIN_PATH}"
exec "$HERE/usr/bin/kithub" "$@"
EOF
chmod +x "$APPDIR/AppRun"

# Provide a valid .DirIcon for appimagetool
rm -f "$APPDIR/.DirIcon"
cp -f "$APPDIR/usr/share/icons/hicolor/scalable/apps/${APP_ID}.svg" "$APPDIR/.DirIcon"

OUT_NAME="Kithub-${VERSION}-${ARCH}.AppImage"
OUT_PATH="$DIST_DIR/$OUT_NAME"

log "Packaging $OUT_NAME..."
rm -f "$OUT_PATH"
"$APPIMAGETOOL" "$APPDIR" "$OUT_PATH"
chmod +x "$OUT_PATH"

(
    cd "$DIST_DIR"
    sha256sum "$OUT_NAME" > SHA256SUMS
    if command -v zsyncmake >/dev/null 2>&1; then
        zsyncmake -u "$OUT_NAME" "$OUT_NAME" || true
    fi
)

log "Built successfully:"
ls -lh "$DIST_DIR"
cat "$DIST_DIR/SHA256SUMS"

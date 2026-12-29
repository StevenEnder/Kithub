# Packaging Notes — Kithub (`packaging/appimage-ci`)

## Verified Build & Dependency Audit

### Arch Linux (verified locally)
Built cleanly with `cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr`
on Arch/CachyOS (CMake 4.5.2, Qt 6.12.1, KF6 6.33.0, 36/36 targets).

- `./build/bin/kithub --version` → `kithub 1.2.0`
- `./build/bin/kithub --self-test` → `API 余量：26/60`, `OK，返回条目 30 条` (live GitHub API)

**Upstream README bug fixed in `README.fork.md`:**
Upstream lists `kf6-kcoreaddons`, `kf6-kconfig`, etc. On Arch Linux, KF6 packages
do **not** have a `kf6-` prefix, and syntax highlighting is named `syntax-highlighting`
(not `kf6-ksyntaxhighlighting`).

Minimal Arch build dependencies (matching `CMakeLists.txt` `find_package()` calls):
```
base-devel cmake ninja extra-cmake-modules qt6-base gettext
kcoreaddons kconfig kconfigwidgets ki18n kxmlgui kwidgetsaddons
knotifications ktexteditor syntax-highlighting kparts
```
Direct `DT_NEEDED` libraries on the built binary (via `readelf -d`):
- Qt6: `libQt6Core`, `libQt6Gui`, `libQt6Widgets`, `libQt6Network`, `libQt6DBus`, `libQt6Xml`
- KF6: `libKF6ColorScheme`, `libKF6Completion`, `libKF6ConfigCore`, `libKF6ConfigGui`,
  `libKF6ConfigWidgets`, `libKF6CoreAddons`, `libKF6GuiAddons`, `libKF6I18n`,
  `libKF6KIOCore`, `libKF6Notifications`, `libKF6Parts`, `libKF6SyntaxHighlighting`,
  `libKF6TextEditor`, `libKF6WidgetsAddons`, `libKF6XmlGui`
- Note: `KF6TextEditor` transitively pulls in `kio`, `kparts`, `syntax-highlighting`,
  `sonnet`, `kcompletion`, `kcolorscheme`, `kiconthemes`, `kxmlgui`, etc.
  CMake still explicitly calls `find_package()` for each listed component.
- `qt6-svg` is added in CI for crisp SVG icon rendering (`iconengines/libqsvgicon.so`).
- `libqtexttospeech_speechd.so` and `libqtexttospeech_flite.so` are removed in
  the ephemeral CI container before running `linuxdeploy-plugin-qt` because
  `KF6TextEditor` transitively links `Qt6TextToSpeech` and those optional
  backends fail deployment without `libspeechd`/`libflite`.
- `gettext` (`msgfmt`) is used at install time to compile `po/en.po` into `kithub.mo`.

### Ubuntu 24.04 LTS (`noble`) — source build NOT possible from default repos
- `qt6-base-dev` in `noble` is `6.4.2+dfsg-21.1build5`, which is **below**
  Kithub's `CMakeLists.txt` minimum `QT_MIN_VERSION "6.7.0"`.
- KF6 packages (e.g. `libkf6coreaddons-dev`) are **not** in the default Ubuntu 24.04
  repositories (Ubuntu introduced KF6 in 24.10 `oracular`).
- Therefore, building Kithub from source on Ubuntu 24.04 requires KDE Neon or a
  third-party backport PPA. Using the AppImage avoids this entirely (subject to
  glibc compatibility — see Trade-offs below).
- Note: attempting to pull `ubuntu:24.04` in a local Kiri container hung in this
  session and was cancelled; package versions above were confirmed from Ubuntu
  package archive search results (`packages.ubuntu.com`).

## Key Qt6 / KF6 AppImage Findings

1. **No QML imports**: Grep across `src/` shows Kithub is a pure Qt Widgets + KF6
   application. It does **not** directly import QML modules (only `libQt6Qml.so.6`
   appears as a transitive `ldd` dependency of KF6/KTextEditor).
2. **Syntax highlighting data**: `packaging/build-appimage.sh` copies
   `/usr/share/kf6/syntax-highlighting` and `/usr/share/org.kde.syntax-highlighting`
   if present. On `archlinux:latest` CI, `/usr/share/org.kde.syntax-highlighting`
   was found and bundled cleanly.
3. **KTextEditor plugin (`katepart.so`)**: `ktexteditor` ships
   `/usr/lib/qt6/plugins/kf6/parts/katepart.so`. `linuxdeploy-plugin-qt` can miss
   KF6 parts plugins and Qt TLS backends (`libqopensslbackend.so`,
   `libqcertonlybackend.so`), so `packaging/build-appimage.sh` explicitly passes
   them with `--library`.
4. **XMLGUI `.rc` files and translations**: All 14 `.rc` files under
   `/usr/share/kxmlgui5/kithub/` and `kithub.mo` translations under
   `/usr/share/locale/{en,en_GB}/LC_MESSAGES/` are bundled into `AppDir/usr/share/`
   and exposed at runtime via `XDG_DATA_DIRS` in `AppRun`. Note: upstream's
   `CMakeLists.txt` expands `$ENV{DESTDIR}` at configure time inside
   `install(CODE ...)`, causing `msgfmt` to ignore `DESTDIR`;
   `packaging/build-appimage.sh` works around this by compiling `po/*.po`
   directly into `AppDir/usr/share/locale/`.
5. **Relocatable `.desktop` file**: Upstream `data/io.github.kithub.desktop` uses
   `@KDE_INSTALL_FULL_BINDIR@/kithub %U` and `TryExec=` (needed for Plasma 6
   systemd sessions). `packaging/build-appimage.sh` patches only the `AppDir`
   copy to `Exec=kithub %U` and drops `TryExec=` without modifying upstream source.
6. **`libfuse2` fallback**: `install.sh` checks for `libfuse.so.2` and configures
   `~/.local/bin/kithub` to automatically pass `--appimage-extract-and-run` when
   absent (and switches back automatically if `libfuse2` is later installed).

## Trade-offs & Decisions

- **`linuxdeploy` + `linuxdeploy-plugin-qt` + `appimagetool` vs `appimage-builder`**:
  Chose `linuxdeploy` inside an `archlinux:latest` container because it matches
  Arch's current Qt6/KF6 versions with zero version mismatch and runs cleanly in
  GitHub Actions with `APPIMAGE_EXTRACT_AND_RUN=1`.
- **`x86_64` only vs `aarch64` matrix**:
  Shipped `x86_64` only to keep CI fast and reliable; cross-compiling KF6 +
  KTextEditor for `aarch64` or waiting on ARM Arch container images is out of
  scope for the initial pass.
- **glibc compatibility caveat**:
  An AppImage built on `archlinux:latest` links against Arch's rolling glibc
  (newer than Ubuntu 24.04's glibc 2.39). If a release fails to launch on Ubuntu
  24.04 with `GLIBC_2.xx not found`, the build container should be switched to a
  slightly older base (e.g. Debian/Ubuntu/Fedora container with Qt >= 6.7 and KF6).
- **Phase 3 optional Flatpak manifest & Phase 4 in-app update check**:
  Skipped in this fast pass to stay focused on getting the Arch build, CI
  AppImage release workflow, `install.sh`, and `PKGBUILD` shipped cleanly.

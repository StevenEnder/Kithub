# Kithub — Packaging & AppImage Fork

This fork (`Ekonop/Kithub`, branch `packaging/appimage-ci`) keeps upstream
[`StevenEnder/Kithub`](https://github.com/StevenEnder/Kithub)'s application code,
UI, API layer, and `GPL-3.0-or-later` license untouched. It adds trivial
installation, automated AppImage releases, and packaging metadata.

## What this fork adds

- **`install.sh`** — Rootless, idempotent one-command installer/updater/uninstaller
  that downloads the latest release AppImage, verifies `SHA256SUMS`, installs
  to `~/.local/bin/kithub.AppImage` + `~/.local/bin/kithub` launcher wrapper,
  and registers the desktop entry and icon under `~/.local/share/`.
  Automatically falls back to `--appimage-extract-and-run` when `libfuse2` is
  not installed.
- **`.github/workflows/release.yml`** — Builds `Kithub-<version>-x86_64.AppImage`
  inside an `archlinux:latest` container on every tag push (or manual
  `workflow_dispatch`), smoke-tests the extracted AppImage (`ldd` check,
  `katepart.so` and `.rc` checks, `--version`, `--help`), generates
  `SHA256SUMS` and `.zsync`, and attaches them to a GitHub Release.
- **`packaging/build-appimage.sh`** — Reproducible local/CI AppImage builder.
- **`packaging/aur/PKGBUILD`** — AUR recipe for `kithub-bin` (not pushed to AUR).
- **`packaging/NOTES.md`** — Packaging decisions, KF6/Qt6 gotchas, and
  verified minimal dependency findings.

## Install / Update (single command, no root)

```bash
curl -fsSL https://raw.githubusercontent.com/Ekonop/Kithub/packaging/appimage-ci/install.sh | bash
```

Re-running the same command updates Kithub in place.

## Uninstall

```bash
curl -fsSL https://raw.githubusercontent.com/Ekonop/Kithub/packaging/appimage-ci/install.sh | bash -s -- --uninstall
```

Personal configuration and your GitHub token (if stored) at `~/.config/kithub/`
are left untouched.

## Without `libfuse2`

AppImages use FUSE 2 to mount. On modern distros without it:

- **Automatic**: `install.sh` detects missing `libfuse.so.2` and configures the
  `~/.local/bin/kithub` wrapper to pass `--appimage-extract-and-run`.
- **Manual**: run `~/.local/bin/kithub.AppImage --appimage-extract-and-run`.
- **Faster startup**: install `libfuse2`
  - Arch: `sudo pacman -S fuse2`
  - Ubuntu 24.04+: `sudo apt install libfuse2t64`

## Runtime requirements

- `git` must be installed on the host for local repository features.
- A GitHub Personal Access Token (optional for public repos) can be set in
  **File → Set Access Token…** or via `KITHUB_TOKEN` / `GITHUB_TOKEN`.

## Build from source (Arch Linux)

Upstream's README lists `kf6-kcoreaddons`, etc.; on Arch Linux the actual
package names do **not** have a `kf6-` prefix:

```bash
sudo pacman -Syu --needed \
  base-devel cmake ninja extra-cmake-modules qt6-base gettext \
  kcoreaddons kconfig kconfigwidgets ki18n kxmlgui kwidgetsaddons \
  knotifications ktexteditor syntax-highlighting kparts
```

See [README.en.md](README.en.md) for upstream documentation and
[packaging/NOTES.md](packaging/NOTES.md) for packaging details.

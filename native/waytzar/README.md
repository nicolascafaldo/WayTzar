# Waytzar — Native Wayland File Manager (C++20)

Waytzar is a high-performance Linux GUI file manager written in modern C++20 directly against native Wayland and wlroots protocols, OpenGL ES 3.0 + EGL, FreeType/HarfBuzz, and freedesktop.org XDG specifications—with **zero Qt and zero GTK dependencies**.

It pairs the clean, familiar spatial clarity of Windows File Explorer (ribbon command bar, interactive breadcrumb path bar, quick-access sidebar, details/icons/tiles views) with KDE Dolphin's Linux power features (sidebar tabs, split view, embedded PTY terminal, POSIX permission editor, batch rename, XDG tags, undo/redo file transactions, and live directory watching).

## Protocol & System Stack

- **Wayland Core & XDG**: `xdg-shell`, `xdg-decoration-unstable-v1`, `xdg-activation-v1`, `fractional-scale-v1`, `viewporter`, `primary-selection-unstable-v1`, `wl_data_device` (drag-and-drop & clipboard)
- **wlroots Extensions**: `wlr-data-control-unstable-v1` (persistent clipboard), `wlr-layer-shell-unstable-v1` (overlay quick-jump/command palette), `wlr-foreign-toplevel-management-unstable-v1`
- **Renderer**: Retained damage-tracked UI scene graph over `wayland-egl` + OpenGL ES 3.0 with SDF rounded quads, glyph-atlas FreeType2 + HarfBuzz shaping, and `wl_surface::frame` vsync pacing
- **XDG Specifications**:
  - XDG Base Directory (`$XDG_CONFIG_HOME/waytzar`, `$XDG_DATA_HOME/waytzar`, `$XDG_CACHE_HOME/waytzar`)
  - XDG User Directories (`user-dirs.dirs`)
  - XDG Trash (`$XDG_DATA_HOME/Trash/{files,info}` with `.trashinfo` metadata & restore)
  - XDG Shared MIME-Info & `.desktop` entry parser + launcher
  - XDG Desktop Portal (`org.freedesktop.appearance.color-scheme`) via `libdbus-1` for live Dark/Light switching
- **Theming**: Native TOML theme engine with `inotify` live hot-reload and compositor transparency support for Sway, Hyprland, River, and Labwc.

## Building & Installing on Fedora (including Fedora 45)

### Option 1: One-Command Install (`./install.sh`)

```bash
unzip waytzar-fedora.zip
cd waytzar
./install.sh            # Installs dnf5 deps, builds with CMake/Ninja, installs to /usr/local
# ./install.sh --user   # Or install to ~/.local
# ./install.sh --rpm    # Or build & install a native .rpm package
```

### Option 2: Manual Build (`dnf5` + CMake + Ninja)

```bash
sudo dnf5 install -y gcc-c++ cmake ninja-build pkgconf-pkg-config \
  wayland-devel wayland-protocols-devel wlr-protocols-devel \
  libxkbcommon-devel mesa-libEGL-devel mesa-libGLES-devel \
  freetype-devel harfbuzz-devel fontconfig-devel dbus-devel \
  libarchive-devel desktop-file-utils libappstream-glib xdg-utils

cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel "$(nproc)"
./build/waytzar
```

### Option 2: Build & Install a Native Fedora 45 RPM (`.fc45.x86_64.rpm`)

```bash
./scripts/build-fedora45.sh --install-deps --rpm --install
```

Artifacts are written to `./dist-fedora45/` (`waytzar-1.0.0-1.fc45.x86_64.rpm` and SRPM) using `packaging/fedora45/waytzar.spec` with desktop-file and AppStream metainfo validation.

### Option 3: Build Fedora 45 RPMs via Podman (from any host)

```bash
mkdir -p dist-fedora45
podman build -f packaging/fedora45/Containerfile.fedora45 -t waytzar-fc45 .
podman run --rm -v ./dist-fedora45:/out:Z waytzar-fc45
```

## Custom Themes

Drop any `.toml` theme into `~/.config/waytzar/themes/` and select it in Waytzar or set `theme = "nord-frost"` in `~/.config/waytzar/config.toml`. Changes reload instantaneously via `inotify`.

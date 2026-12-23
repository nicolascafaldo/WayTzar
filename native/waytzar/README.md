# Waytzar — Native Wayland File Manager (C++20)

Waytzar is a high-performance Linux GUI file manager written in modern C++20 directly against native Wayland and wlroots protocols, OpenGL ES 3.0 + EGL, FreeType2 + HarfBuzz, UDisks2 D-Bus storage services, and freedesktop.org XDG specifications—with **strictly zero Qt and zero GTK dependencies**.

It combines clean spatial navigation (command bar, interactive breadcrumb address bar, quick-access sidebar, Details/Icons/Tiles views, sculpted vector icons, and full context menus) with Linux power tools (sidebar tabs, F3 dual-pane split view, F4 embedded PTY terminal, POSIX permission editor, batch undo, XDG Trash management, native Wayland drag-and-drop, and live directory watching).

## Protocol & System Stack

- **Wayland Core & XDG**: `xdg-shell`, `xdg-decoration-unstable-v1`, `xdg-activation-v1`, `fractional-scale-v1`, `viewporter`, `primary-selection-unstable-v1`, `wl_data_device` (native internal & cross-app drag-and-drop and clipboard)
- **wlroots Extensions**: `wlr-data-control-unstable-v1` (persistent clipboard), `wlr-layer-shell-unstable-v1`, `wlr-foreign-toplevel-management-unstable-v1`
- **GPU Renderer**: Retained damage-tracked UI scene graph over `wayland-egl` + OpenGL ES 3.0 with SDF rounded quads, gradient fills, SDF triangles, modern sculpted folder/file icons, glyph-atlas FreeType2 + HarfBuzz shaping, and `wl_surface::frame` vsync pacing
- **Storage & VFS**: Native UDisks2 D-Bus (`org.freedesktop.UDisks2`) drive enumeration with one-click mount/unmount, `/proc/mounts` network/FUSE fallback, `inotify` live directory watching, and transactional file undo
- **XDG Specifications**:
  - XDG Base Directory (`$XDG_CONFIG_HOME/waytzar`, `$XDG_DATA_HOME/waytzar`, `$XDG_CACHE_HOME/waytzar`)
  - XDG User Directories (`user-dirs.dirs`)
  - XDG Trash (`$XDG_DATA_HOME/Trash/{files,info}` with `.trashinfo` metadata, item restore, and one-click Empty Trash)
  - XDG Shared MIME-Info & `.desktop` entry parser + launcher
  - XDG Desktop Portal (`org.freedesktop.appearance.color-scheme`) via `libdbus-1`
- **Universal Live Desktop Theming**:
  - Live-synchronizes across **GNOME**, **KDE Plasma**, **COSMIC**, **XFCE**, **Cinnamon**, **MATE**, **Budgie**, **LXQt**, **`qt6ct`/`qt5ct`**, **ModernWM**, **Pywal / Wallust / Matugen**, and standalone wlroots compositors (Sway, Hyprland, River, Labwc, Niri, Wayfire)
  - Combines real-time D-Bus signals (`org.freedesktop.portal.Settings`, `org.kde.KGlobalSettings`, `org.xfce.Xfconf`, `ca.desrt.dconf.Writer`) with self-healing `inotify` watches
  - Native `.toml` theme engine in `~/.config/waytzar/themes/` with live hot-reload and compositor transparency support

## Building & Installing on Fedora (including Fedora 45)

### Option 1: One-Command Install (`./install.sh`)

```bash
unzip waytzar-fedora.zip
cd waytzar
./install.sh            # Installs dnf5 deps, builds with CMake/Ninja, installs to /usr/local
# ./install.sh --user   # Or install to ~/.local
# ./install.sh --rpm    # Or build & install a native .rpm package
# ./install.sh --uninstall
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

### Option 3: Build & Install a Native Fedora 45 RPM (`.fc45.x86_64.rpm`)

```bash
./scripts/build-fedora45.sh --install-deps --rpm --install
```

Artifacts are written to `./dist-fedora45/` (`waytzar-1.0.0-1.fc45.x86_64.rpm` and SRPM) using `packaging/fedora45/waytzar.spec` with desktop-file and AppStream metainfo validation.

### Option 4: Build Fedora 45 RPMs via Podman (from any host)

```bash
mkdir -p dist-fedora45
podman build -f packaging/fedora45/Containerfile.fedora45 -t waytzar-fc45 .
podman run --rm -v ./dist-fedora45:/out:Z waytzar-fc45
```

## Custom Themes

Drop any `.toml` theme into `~/.config/waytzar/themes/` and select it in Waytzar, or keep `theme = "system"` in `~/.config/waytzar/config.toml` to automatically follow your active desktop theme (ModernWM, Desktop Portal, GTK, KDE, or Pywal). Changes reload instantaneously via `inotify`.

## License

Waytzar is licensed under the **Apache License, Version 2.0**. See [`LICENSE`](./LICENSE) for full terms.

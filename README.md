# Waytzar

**Native Wayland / wlroots C++20 File Manager for Linux — strictly zero Qt and zero GTK dependencies.**

[![License: Apache-2.0](https://img.shields.io/badge/License-Apache_2.0-blue.svg)](./LICENSE)
[![Language: C++20](https://img.shields.io/badge/C%2B%2B-20-00599C.svg)](./native/waytzar/CMakeLists.txt)
[![Display: Wayland & wlroots](https://img.shields.io/badge/Display-Wayland%20%2F%20wlroots-F59E0B.svg)](./docs/ARCHITECTURE.md)
[![Target: Fedora 45](https://img.shields.io/badge/Target-Fedora%2045-3C6EB4.svg)](./docs/BUILDING.md)

Waytzar is a GPU-accelerated Linux file manager built directly on native Wayland protocols, OpenGL ES 3.0 + EGL, FreeType2 + HarfBuzz text shaping, UDisks2 D-Bus storage management, and freedesktop.org XDG specifications. It pairs the clean spatial clarity of modern desktop file explorers with Linux power-user workflows—tabs, dual-pane split view, embedded PTY terminal, POSIX permission tools, live desktop theme synchronization, and zero toolkit bloat.

---

## Screenshots

### Waytzar Dark — Details View, XDG Tags & Live Inspector
![Waytzar Dark — Details view of /home/alex/Projects/waytzar with Inspector preview, SHA-256 checksum, POSIX permissions, and XDG tags](docs/screenshots/waytzar-dark-overview.png)

### F3 Dual-Pane Split View — Icons Grid & Details Pane
![Waytzar F3 Split View — Active Home Icons grid alongside Details list of /home/alex/Projects/waytzar](docs/screenshots/waytzar-split-view.png)

### Waytzar Light & F4 Embedded PTY Terminal Drawer
![Waytzar Light — Light desktop theme with docked F4 embedded PTY terminal synced to /home/alex/Projects/waytzar](docs/screenshots/waytzar-light-terminal.png)

---

## Key Features

- **Zero Qt / Zero GTK Native Stack** — Pure C++20 compiled directly against `wayland-client`, `wayland-egl`, `xkbcommon`, OpenGL ES 3.0, FreeType2, HarfBuzz, Fontconfig, `libdbus-1`, and `libarchive`.
- **GPU SDF & Vector Icon Renderer** — Retained damage-tracked scene graph with hardware-accelerated SDF rounded rectangles, gradient fills, sculpted folders with debossed category emblems, and dog-ear file icons with color-coded extension badges (`CPP`, `RS`, `PNG`, `PDF`, `ZIP`, `TOML`, `MD`, and more).
- **Universal Live Desktop Theme Sync** — Automatically live-syncs across **all major Linux desktops and Wayland compositors**: **GNOME**, **KDE Plasma** (`kdeglobals` + `KGlobalSettings`), **COSMIC** (RON palettes & dark/light mode), **XFCE** (`xsettings.xml` + Xfconf), **Cinnamon**, **MATE**, **Budgie**, **LXQt**, **`qt6ct`/`qt5ct`**, **ModernWM**, **Pywal / Wallust / Matugen**, **XDG Desktop Portal** (`color-scheme`, `accent-color`, `contrast`), **`dconf` / `gsettings`**, and custom `~/.config/waytzar/themes/*.toml` themes via D-Bus signals and self-healing `inotify` watches.
- **UDisks2 D-Bus Storage & Scrollable Sidebar** — Enumerates internal NVMe/SATA drives, removable USB media, and `/proc/mounts` network/FUSE filesystems with real-time capacity bars, one-click mount/unmount, and right-click device context menus.
- **Native Wayland Drag-and-Drop** — Internal and cross-application `wl_data_device` drag-and-drop onto folders, split panes, breadcrumb segments, Places, Trash, and mounted devices (`Ctrl` to copy, default to move).
- **Power-User Workspace Tools** — Multi-tab navigation (`Ctrl+T`), dual-pane split view (`F3`), docked embedded PTY terminal (`F4`), Folders tree (`F7`), Inspector panel (`F11`), full left/right context menus, XDG Trash management with one-click **Empty Trash** & **Restore**, batch undo (`Ctrl+Z`), and live `inotify` directory watching.
- **100% Local, Zero Telemetry** — No background network calls, no analytics, and strict compliance with XDG Base Directory and XDG Trash specifications.

---

## Quick Installation (Fedora 45 & Linux)

Download the pre-packaged native source archive from the **[Downloads Page](docs/downloads.html)** (or use `public/waytzar-fedora.zip` directly from this repository):

```bash
unzip waytzar-fedora.zip
cd waytzar
./install.sh
```

`./install.sh` automatically purges any previous Waytzar installation, installs the required Fedora `dnf5` C++20/Wayland development libraries (strictly zero Qt/GTK), compiles with CMake + Ninja (`-DCMAKE_BUILD_TYPE=Release`), installs `/usr/local/bin/waytzar`, and registers the `.desktop` launcher and AppStream metainfo.

### Installer Options

```bash
./install.sh --user          # Install to ~/.local/bin without sudo for install step
./install.sh --rpm           # Build and install a native Fedora .rpm package
./install.sh --skip-deps     # Build immediately without invoking dnf5
./install.sh --uninstall     # Cleanly remove all Waytzar binaries and desktop entries
```

For manual CMake/Ninja compilation, RPM spec packaging, and Podman Fedora 45 container builds, see **[docs/BUILDING.md](docs/BUILDING.md)**.

---

## Keyboard Shortcuts

| Shortcut | Action |
| :--- | :--- |
| `F2` | Rename selected item |
| `F3` | Toggle dual-pane split view |
| `F4` | Toggle embedded PTY terminal drawer |
| `F5` | Refresh directory and UDisks2 mounts |
| `F7` | Toggle Folders tree in sidebar |
| `F11` | Toggle right-hand Inspector panel |
| `Ctrl+T` / `Ctrl+W` | Open new tab / Close active tab |
| `Ctrl+L` | Focus editable address bar |
| `Ctrl+F` / `Ctrl+I` | Focus instant filter / search bar |
| `Ctrl+H` | Toggle hidden dotfiles |
| `Ctrl+Shift+N` | Create new folder |
| `Ctrl+C` / `Ctrl+X` / `Ctrl+V` | Copy / Cut / Paste via Wayland clipboard |
| `Ctrl+A` / `Ctrl+D` | Select all / Duplicate selected item |
| `Ctrl+Z` | Undo last filesystem transaction |
| `Delete` | Move selected items to XDG Trash |
| `Backspace` / `Enter` | Go to parent folder / Open folder or launch file |

See **[docs/KEYBINDINGS.md](docs/KEYBINDINGS.md)** for mouse gestures, context menus, and drag-and-drop modifiers.

---

## Documentation

| Document | Description |
| :--- | :--- |
| **[Downloads Website](docs/downloads.html)** | Standalone GitHub Pages download site with SHA-256 checksums, install commands, and gallery |
| **[Architecture Guide](docs/ARCHITECTURE.md)** | Wayland/wlroots protocol stack, EGL/GLES 3.0 SDF renderer, VFS, and UDisks2 integration |
| **[Theming Guide](docs/THEMING.md)** | ModernWM live sync, Desktop Portal, GTK/KDE/Pywal detection, and custom `.toml` theme schema |
| **[Building & Packaging](docs/BUILDING.md)** | Fedora 45 dependencies, `./install.sh`, CMake/Ninja, RPM spec, and Podman builds |
| **[Keybindings & Mouse Guide](docs/KEYBINDINGS.md)** | Complete keyboard shortcuts, context menus, and Wayland drag-and-drop reference |

---

## Repository Structure

```text
.
├── README.md                  # Repository overview
├── LICENSE                    # Apache License 2.0
├── TERMS_OF_SERVICE.md        # Terms of Service & Privacy Policy
├── docs/                      # Documentation & GitHub Pages website
│   ├── index.html             # GitHub Pages landing & downloads portal
│   ├── downloads.html         # Dedicated downloads, checksums, license & ToS page
│   ├── screenshots/           # Application UI screenshots
│   ├── downloads/             # Packaged release archive (waytzar-fedora.zip)
│   ├── ARCHITECTURE.md
│   ├── BUILDING.md
│   ├── KEYBINDINGS.md
│   └── THEMING.md
├── native/waytzar/            # Native C++20 Wayland file manager source & packaging
│   ├── CMakeLists.txt
│   ├── LICENSE
│   ├── README.md
│   ├── install.sh
│   ├── include/waytzar/
│   ├── src/
│   ├── themes/
│   ├── data/
│   ├── packaging/fedora45/
│   └── scripts/
└── src/                       # Interactive browser preview studio (React + Vite)
```

---

## License & Legal

- **License:** Waytzar is licensed under the **[Apache License, Version 2.0](./LICENSE)**.
- **Terms of Service & Privacy:** Usage of the software, release downloads, and project site is covered by the **[Terms of Service](./TERMS_OF_SERVICE.md)**.

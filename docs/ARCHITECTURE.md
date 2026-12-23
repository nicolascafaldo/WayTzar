# Waytzar Architecture

Waytzar is engineered from the ground up in **C++20** with **zero Qt and zero GTK dependencies** at build time or runtime. Every layer—from Wayland window management and fractional HiDPI scaling to GPU text rendering, D-Bus UDisks2 storage control, and XDG Trash transactions—communicates directly with standard Linux system libraries.

---

## 1. High-Level Module Map

```text
native/waytzar/
├── include/waytzar/
│   ├── wayland_client.hpp   # Wayland/wlroots display, seat, pointer, keyboard, DnD
│   ├── renderer.hpp         # EGL + OpenGL ES 3.0 SDF quad/gradient/triangle & glyph atlas
│   ├── theme.hpp            # Desktop theme extractor (ModernWM/Portal/GTK/KDE/Pywal) & TOML loader
│   ├── xdg.hpp              # XDG Base Dir, User Dirs, Trash, MIME/desktop launcher, inotify watcher
│   ├── vfs.hpp              # Directory listing, UDisks2 D-Bus mounts, /proc/mounts, undo journal
│   └── ui_shell.hpp         # Spatial layout engine, tabs, split view, PTY terminal, context menus
└── src/
    ├── main.cpp             # Event loop (poll on Wayland fd, D-Bus, inotify, PTY)
    ├── wayland/wayland_client.cpp
    ├── render/renderer.cpp
    ├── theme/theme.cpp
    ├── xdg/xdg.cpp
    ├── fs/vfs.cpp
    └── ui/ui_shell.cpp
```

---

## 2. Wayland & wlroots Protocol Stack

Waytzar generates C protocol bindings at build time using `wayland-scanner` from system `wayland-protocols` and optional `wlr-protocols`:

| Protocol | Purpose |
| :--- | :--- |
| `xdg-shell` | Toplevel window lifecycle, maximize/minimize/close, configure acks |
| `xdg-decoration-unstable-v1` | Server-side / client-side window decoration negotiation |
| `viewporter` + `fractional-scale-v1` | Crisp fractional HiDPI scaling (e.g., 125%, 150%, 175%) without blurry upscaling |
| `xdg-activation-v1` | Clean focus handoff when launching external `.desktop` applications |
| `wl_data_device` | Native clipboard copy/paste and internal/cross-application `text/uri-list` drag-and-drop |
| `primary-selection-unstable-v1` | Middle-click primary selection integration |
| `wlr-data-control-unstable-v1` | Optional persistent clipboard support on wlroots compositors |
| `wlr-layer-shell-unstable-v1` | Optional overlay surfaces on wlroots compositors |
| `wlr-foreign-toplevel-management-unstable-v1` | Optional compositor toplevel integration |

---

## 3. GPU Renderer (EGL + OpenGL ES 3.0)

Instead of CPU software blitting or a heavy widget toolkit, Waytzar uses a retained damage-tracked UI scene graph paced by `wl_surface::frame`:

- **Signed Distance Field (SDF) Primitives**: Hardware-antialiased rounded rectangles, borders, hairline dividers, smooth vertical/diagonal gradients (`draw_gradient_rect`), and crisp SDF triangles (`draw_triangle`).
- **Modern Vector Icon Pipeline**: Procedural high-DPI folder icons (sculpted metallic tab, subtle gradient body, debossed semantic glyphs) and background-agnostic dog-ear file icons with color-coded extension badges (`CPP`, `HPP`, `RS`, `PY`, `PNG`, `PDF`, `ZIP`, `TOML`, `MD`, `SH`, etc.).
- **Typography**: Fontconfig discovery paired with FreeType2 glyph rasterization and HarfBuzz complex script shaping into a dynamic GPU texture atlas.
- **Zero Idle CPU**: Frames only re-render when `dirty_` is flagged by user input, `inotify` filesystem changes, theme reloads, or PTY terminal output.

---

## 4. Storage, VFS & UDisks2 Integration

Waytzar combines direct POSIX filesystem operations with Linux desktop storage services:

1. **UDisks2 D-Bus (`org.freedesktop.UDisks2`)**: Enumerates `Block`, `Filesystem`, and `Drive` interfaces over the system D-Bus to show internal NVMe/SATA volumes and removable USB media in the scrollable sidebar—even before they are mounted.
2. **One-Click Mount & Unmount**: Clicking or right-clicking an unmounted volume invokes `org.freedesktop.UDisks2.Filesystem.Mount` directly via `libdbus-1` and opens the resulting mount point. Mounted removable drives expose an **Unmount** action and capacity bar.
3. **`/proc/mounts` & Sysfs Fallback**: Supplements UDisks2 with network shares (NFS/SMB/SSHFS), ZFS datasets, and FUSE mounts, and gracefully falls back to `/dev/disk/by-uuid` if UDisks2 is unavailable.
4. **Transactional Undo**: Move, copy, rename, and Trash actions record reversible entries so `Ctrl+Z` cleanly restores prior state.

---

## 5. XDG Compliance & Universal Live Watching

- **XDG Base Directory**: Stores configuration in `$XDG_CONFIG_HOME/waytzar` and runtime data in `$XDG_DATA_HOME/waytzar`.
- **XDG Trash**: Moves deleted files into `$XDG_DATA_HOME/Trash/files` with compliant `.trashinfo` records in `$XDG_DATA_HOME/Trash/info`, supporting one-click **Restore** and **Empty Trash**.
- **Universal Live Theme Sync**: Subscribes over session D-Bus to `org.freedesktop.portal.Settings.SettingChanged`, `org.kde.KGlobalSettings.notifyChange`, `org.xfce.Xfconf.PropertyChanged`, and `ca.desrt.dconf.Writer.Notify`, paired with self-healing `inotify` watches across GNOME/GTK3/GTK4, KDE Plasma (`kdeglobals`), COSMIC (`com.system76.CosmicTheme.*`), XFCE (`xsettings.xml`), LXQt, `qt6ct`/`qt5ct`, ModernWM, Pywal/Wallust/Matugen, and `~/.config/waytzar/themes/*.toml`.
- **Live Directory Watching**: Watches active directories via `inotify` so external file creations, renames, and deletions appear immediately without polling.

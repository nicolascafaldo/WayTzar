# Theming & Universal Desktop Theme Live Sync

Waytzar ships with a native C++20 theming engine that **live-synchronizes with all major Linux desktop environments and Wayland compositors**—with zero GTK and zero Qt runtime dependencies—and also supports custom `.toml` themes with live `inotify` hot-reload.

---

## 1. How Live Synchronization Works

While Waytzar is running in `System` mode (the default), it combines **zero-latency D-Bus signals** with **self-healing `inotify` file watchers**:

### Real-Time D-Bus Signals
Waytzar subscribes on the session D-Bus to:
- **XDG Desktop Portal** (`org.freedesktop.portal.Settings.SettingChanged`) — covers `org.freedesktop.appearance` (`color-scheme`, `accent-color`, `contrast`), `org.gnome.desktop.interface`, `org.cinnamon.desktop.interface`, `org.mate.interface`, `org.kde.kdeglobals.*`, `com.system76.CosmicTheme.*`, `org.xfce.*`, and `org.lxqt.*`.
- **KDE Plasma** (`org.kde.KGlobalSettings.notifyChange`) — instantaneous updates when applying a new Color Scheme in KDE System Settings.
- **XFCE** (`org.xfce.Xfconf.PropertyChanged` on the `xsettings` channel) — live updates from XFCE Appearance settings.
- **dconf / gsettings** (`ca.desrt.dconf.Writer.Notify`) — catches live `gsettings`, GNOME Tweaks, Cinnamon, MATE, Budgie, and `nwg-look` changes even on sessions without a running XDG Desktop Portal.

### Self-Healing `inotify` Watchers
Waytzar monitors all desktop theme config directories and their parent directories (`~/.config`, `~/.cache`, `~/.local/share`). If a theme tool creates a config directory *after* Waytzar launches or atomically swaps files/folders via `rename()`, Waytzar automatically re-attaches `inotify` watches and reloads the palette without restarting.

---

## 2. Supported Desktop Environments & Compositors

| Desktop / Tool | Live Config Sources Read & Watched | Live Sync Trigger |
| :--- | :--- | :--- |
| **GNOME / Budgie / Pantheon** | XDG Desktop Portal (`color-scheme`, `accent-color`, `contrast`, `gtk-theme`), `~/.config/gtk-4.0/{gtk,colors}.css`, `~/.config/gtk-3.0/{gtk,colors}.css`, `settings.ini`, `GTK_THEME` | Portal `SettingChanged`, `dconf.Writer.Notify`, `inotify` |
| **KDE Plasma** | `~/.config/kdeglobals` (`[Colors:Window]`, `[Colors:View]`, `[Colors:Header]`, `[Colors:Button]`, `[Colors:Selection]`), `~/.local/share/color-schemes`, Portal `org.kde.kdeglobals` | `KGlobalSettings.notifyChange`, Portal `SettingChanged`, `inotify` |
| **COSMIC Desktop** | `~/.config/cosmic/com.system76.CosmicTheme.Mode/v1/is_dark`, `Dark/v1/{palette,accent,bg_color,primary_container_bg}`, `Light/v1/...` (RON format) | Portal `SettingChanged`, `inotify` |
| **XFCE** | `~/.config/xfce4/xfconf/xfce-perchannel-xml/xsettings.xml` (`ThemeName`) + resolved GTK3/4 CSS | `Xfconf.PropertyChanged`, `inotify` |
| **Cinnamon & MATE** | Portal (`org.cinnamon.desktop.interface`, `org.mate.interface`), GTK3/4 CSS, `settings.ini`, `~/.config/dconf/user` | Portal `SettingChanged`, `dconf.Writer.Notify`, `inotify` |
| **LXQt & Qt6ct / Qt5ct** | `~/.config/lxqt/lxqt.conf`, `~/.config/lxqt/palettes/*.conf`, `~/.config/qt6ct/qt6ct.conf`, `~/.config/qt5ct/qt5ct.conf` (`QPalette` active colors) | `inotify` |
| **ModernWM** | `~/.config/modernwm/modernwm.config` (presets: *Solaris Crimson*, *Astral Cyan*, *Phosphor Amber*, *PC-98 Jade*, *Nordic Mono* + explicit `[colors]` overrides) | `inotify` |
| **Sway, Hyprland, River, Labwc, Niri, Wayfire** | Automatically ranks all present desktop theme configs (GTK/`nwg-look`, `qt6ct`, ModernWM, KDE, COSMIC, Pywal/Pywal16, Wallust, Matugen) by **most recent modification time** so whichever tool you just used takes effect immediately | Portal, `dconf`, `inotify` |
| **Pywal / Wallust / Matugen** | `~/.cache/wal/colors.json`, `~/.cache/wallust/colors.json`, `~/.config/wallust/colors.json`, `~/.cache/matugen/colors.json`, `~/.config/gtk-4.0/colors.css` | `inotify` |

---

## 3. Desktop Priority & Conflict Resolution

1. **Explicit System Override**: If `~/.config/waytzar/themes/system.toml` or `desktop.toml` exists, it takes top precedence while `System` mode is active.
2. **Identified Desktop Session**: When `XDG_CURRENT_DESKTOP`, `XDG_SESSION_DESKTOP`, or `DESKTOP_SESSION` names a specific environment (`KDE`/`Plasma`, `GNOME`/`Cinnamon`/`MATE`/`Budgie`/`Pantheon`, `COSMIC`, `XFCE`, `LXQt`, `ModernWM`), Waytzar prioritizes that desktop's native theme source first and falls back gracefully if no custom palette is configured.
3. **Standalone Wayland / wlroots Compositors**: On compositors without a single monolithic desktop settings daemon (such as Hyprland, Sway, River, Labwc, Niri, or Wayfire), Waytzar compares modification timestamps across all configured theme sources so running `nwg-look`, `qt6ct`, `wal`, `wallust`, `matugen`, or ModernWM Config always updates Waytzar immediately.

---

## 4. Custom `.toml` Themes (Live Hot-Reload)

Built-in themes are installed to `/usr/local/share/waytzar/themes/` and seeded into `~/.config/waytzar/themes/` on first install. Drop any custom `.toml` file into `~/.config/waytzar/themes/`—editing an active `.toml` file hot-reloads the UI live via `inotify`.

### Example Custom Theme (`~/.config/waytzar/themes/obsidian-cobalt.toml`)

```toml
name = "Obsidian Cobalt"
mode = "dark"
window_opacity = 0.96

[colors]
window_bg = "#0E1117"
surface_bg = "#151A23"
sidebar_bg = "#12161F"
toolbar_bg = "#1B2230"
elevated_bg = "#222B3D"
border = "#2D384D"
text_primary = "#EDF2F7"
text_muted = "#8B9BB4"
accent = "#3B82F6"
danger = "#EF4444"
success = "#10B981"
warning = "#F59E0B"
```

---

## 5. Compositor Transparency (Sway, Hyprland, River, Labwc)

Waytzar supports alpha-blended EGL surfaces controlled by `window_opacity` in `.toml` themes (for example, `window_opacity = 0.92`). When paired with compositor blur rules in Hyprland, SwayFX, or Labwc, translucent surfaces composite natively at full frame rate.

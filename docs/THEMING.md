# Theming & Desktop Theme Synchronization

Waytzar ships with a native color and layout theme engine that automatically adapts to your active Linux desktop environment—and supports user-authored `.toml` themes with instantaneous `inotify` hot-reload.

---

## 1. Automatic Desktop Theme Following

When `theme = "system"` (the default) is active, Waytzar resolves your desktop palette automatically without requiring GTK or Qt runtime libraries:

1. **ModernWM (`~/.config/modernwm/modernwm.config`)**
   - Reads your active preset (`preset`, `theme`, `theme_preset`, or `color_preset`) as well as explicit hex/RGB overrides inside `[colors]`.
   - Built-in ModernWM preset palettes supported out of the box:
     - **Solaris Crimson** (`#211B24` canvas, `#FB7185` crimson accent, `#FBBF24` secondary)
     - **Astral Cyan** (`#121722` canvas, `#38BDF8` cyan accent, `#A78BFA` secondary)
     - **Phosphor Amber** (`#1A1510` canvas, `#F59E0B` amber accent, `#FB923C` secondary)
     - **PC-98 Jade** (`#121D1A` canvas, `#34D399` jade accent, `#FBBF24` secondary)
     - **Nordic Mono** (`#1B1E24` canvas, `#88C0D0` frost accent, `#D8DEE9` secondary)
   - Explicit `[colors]` entries always take precedence over preset defaults.
   - Waytzar watches `~/.config/modernwm` via `inotify`; saving changes in your ModernWM config app updates Waytzar live without restarting.

2. **XDG Desktop Portal (`org.freedesktop.appearance.color-scheme`)**
   - Listens on the session D-Bus for live Dark / Light color-scheme changes from GNOME, KDE, Sway/wlroots portals, and Hyprland.

3. **Desktop Config & Palette Extractors**
   - **GTK3 / GTK4 CSS**: Reads `@define-color` rules from `~/.config/gtk-4.0/gtk.css`, `~/.config/gtk-3.0/gtk.css`, and `colors.css`.
   - **KDE Plasma**: Parses `[Colors:Window]`, `[Colors:View]`, and `[Colors:Selection]` from `~/.config/kdeglobals`.
   - **qt6ct / qt5ct**: Extracts active color scheme files configured under `~/.config/qt6ct` or `~/.config/qt5ct`.
   - **Pywal**: Reads `~/.cache/wal/colors.json` when present.

---

## 2. Custom `.toml` Themes

Built-in themes are installed to `/usr/local/share/waytzar/themes/` and copied to `~/.config/waytzar/themes/` on first install. You can drop any custom `.toml` file into `~/.config/waytzar/themes/` and Waytzar will detect and reload it live.

### Example Custom Theme (`~/.config/waytzar/themes/obsidian-cobalt.toml`)

```toml
name = "Obsidian Cobalt"
variant = "dark"
window_opacity = 0.96

[colors]
window_bg = "#0E1117"
surface_bg = "#151A23"
toolbar_bg = "#1B2230"
elevated_bg = "#222B3D"
border = "#2D384D"
text_primary = "#EDF2F7"
text_muted = "#8B9BB4"
accent = "#3B82F6"
accent_hover = "#60A5FA"
danger = "#EF4444"
success = "#10B981"
warning = "#F59E0B"
```

### Selecting a Fixed Theme

Edit `~/.config/waytzar/config.toml`:

```toml
# Use "system" to follow your desktop theme automatically,
# or specify a theme filename (without .toml) from ~/.config/waytzar/themes/
theme = "system"
```

---

## 3. Compositor Transparency (Sway, Hyprland, River, Labwc)

Waytzar supports alpha-blended EGL surfaces controlled by `window_opacity` in `.toml` themes (for example, `window_opacity = 0.92`). When paired with compositor blur rules in Hyprland, SwayFX, or Labwc, translucent sidebar and toolbar surfaces composite natively at full frame rate.

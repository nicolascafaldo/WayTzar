import { DesktopAppAssoc, MountDevice, VfsNode, XdgTagDef } from '../types/waytzar';

export const XDG_TAGS: XdgTagDef[] = [
  { id: 'work', label: 'Work', color: '#4c9aff' },
  { id: 'important', label: 'Important', color: '#e5534b' },
  { id: 'linux', label: 'Linux', color: '#3fb950' },
  { id: 'archive', label: 'Archive', color: '#d29922' },
];

export const INITIAL_MOUNTS: MountDevice[] = [
  {
    id: 'root',
    label: 'Root NVMe',
    device: '/dev/nvme0n1p2',
    mountPath: '/',
    fsType: 'btrfs',
    usedGb: 84.2,
    totalGb: 256.0,
    removable: false,
    mounted: true,
  },
  {
    id: 'home',
    label: 'Home Volume',
    device: '/dev/nvme0n1p3',
    mountPath: '/home/alex',
    fsType: 'btrfs',
    usedGb: 412.6,
    totalGb: 1000.0,
    removable: false,
    mounted: true,
  },
  {
    id: 'nas',
    label: 'Studio NAS (SMB)',
    device: '//10.0.1.24/media',
    mountPath: '/mnt/nas',
    fsType: 'cifs',
    usedGb: 2840.0,
    totalGb: 8000.0,
    removable: false,
    mounted: true,
  },
  {
    id: 'usb',
    label: 'Arch_ISO_USB',
    device: '/dev/sda1',
    mountPath: '/run/media/alex/Arch_ISO_USB',
    fsType: 'exfat',
    usedGb: 14.8,
    totalGb: 64.0,
    removable: true,
    mounted: true,
  },
];

export const XDG_DESKTOP_APPS: DesktopAppAssoc[] = [
  {
    id: 'neovim.desktop',
    name: 'Neovim',
    exec: 'foot -e nvim %F',
    mimeTypes: ['text/x-c++src', 'text/plain', 'text/markdown', 'application/x-shellscript'],
    category: 'Development',
  },
  {
    id: 'helix.desktop',
    name: 'Helix Editor',
    exec: 'foot -e hx %F',
    mimeTypes: ['text/x-c++src', 'text/plain', 'text/markdown'],
    category: 'Development',
  },
  {
    id: 'imv.desktop',
    name: 'imv Wayland Image Viewer',
    exec: 'imv-wayland %F',
    mimeTypes: ['image/svg+xml', 'image/png', 'image/jpeg'],
    category: 'Graphics',
  },
  {
    id: 'zathura.desktop',
    name: 'Zathura Document Viewer',
    exec: 'zathura %U',
    mimeTypes: ['application/pdf'],
    category: 'Office',
  },
  {
    id: 'mpv.desktop',
    name: 'mpv Media Player',
    exec: 'mpv --gpu-api=vulkan %U',
    mimeTypes: ['video/mp4', 'audio/flac'],
    category: 'AudioVideo',
  },
  {
    id: 'foot.desktop',
    name: 'Foot Wayland Terminal',
    exec: 'foot --working-directory=%f',
    mimeTypes: ['inode/directory', 'application/x-shellscript'],
    category: 'System',
  },
];

const NOW = new Date('2026-12-21T18:30:00Z').getTime();
const HR = 3600 * 1000;
const DAY = 24 * HR;

function dir(
  path: string,
  modifiedOffsetMs = 0,
  mode = 0o755,
  tags: VfsNode['tags'] = []
): VfsNode {
  const parts = path.split('/').filter(Boolean);
  const name = parts.length === 0 ? '/' : parts[parts.length - 1];
  const parentPath =
    path === '/' ? null : '/' + parts.slice(0, -1).join('/');
  return {
    path,
    name,
    parentPath,
    kind: 'directory',
    size: 4096,
    modified: NOW - modifiedOffsetMs,
    mode,
    owner: path.startsWith('/home/alex') || path.startsWith('/run/media/alex') ? 'alex' : 'root',
    group: path.startsWith('/home/alex') || path.startsWith('/run/media/alex') ? 'alex' : 'root',
    mimeType: 'inode/directory',
    tags,
  };
}

function file(
  path: string,
  mimeType: string,
  size: number,
  modifiedOffsetMs: number,
  content: string,
  opts?: {
    mode?: number;
    tags?: VfsNode['tags'];
    kind?: 'file' | 'symlink';
    symlinkTarget?: string;
    trashMeta?: VfsNode['trashMeta'];
  }
): VfsNode {
  const parts = path.split('/').filter(Boolean);
  const name = parts[parts.length - 1];
  const parentPath = '/' + parts.slice(0, -1).join('/');
  return {
    path,
    name,
    parentPath,
    kind: opts?.kind ?? 'file',
    size,
    modified: NOW - modifiedOffsetMs,
    mode: opts?.mode ?? 0o644,
    owner: path.startsWith('/home/alex') || path.startsWith('/run/media/alex') ? 'alex' : 'root',
    group: path.startsWith('/home/alex') || path.startsWith('/run/media/alex') ? 'alex' : 'root',
    mimeType,
    content,
    symlinkTarget: opts?.symlinkTarget,
    tags: opts?.tags ?? [],
    trashMeta: opts?.trashMeta,
  };
}

export function createInitialVfs(): Record<string, VfsNode> {
  const nodes: VfsNode[] = [
    // Root hierarchy
    dir('/', 12 * DAY),
    dir('/etc', 8 * DAY),
    dir('/home', 30 * DAY),
    dir('/mnt', 15 * DAY),
    dir('/mnt/nas', 4 * HR, 0o755, ['work']),
    dir('/run', 2 * HR),
    dir('/run/media', 2 * HR),
    dir('/run/media/alex', 2 * HR),
    dir('/run/media/alex/Arch_ISO_USB', 2 * HR),
    dir('/usr', 20 * DAY),
    dir('/usr/bin', 5 * DAY),

    // /etc samples
    file(
      '/etc/fstab',
      'text/plain',
      612,
      14 * DAY,
      `# Static filesystem mount table
UUID=9f41-b802  /          btrfs  subvol=@,compress=zstd:1,noatime 0 0
UUID=3c8a-7d11  /home      btrfs  subvol=@home,compress=zstd:2     0 0
//10.0.1.24/media /mnt/nas cifs   credentials=/etc/smb.cred,uid=1000 0 0`
    ),
    file(
      '/etc/os-release',
      'text/plain',
      298,
      20 * DAY,
      `NAME="Arch Linux"
PRETTY_NAME="Arch Linux (Wayland / wlroots)"
ID=arch
BUILD_ID=rolling
ANSI_COLOR="38;2;23;147;209"`
    ),

    // /home/alex XDG User Dirs & Dotfiles
    dir('/home/alex', 1 * HR),
    dir('/home/alex/Desktop', 3 * DAY),
    dir('/home/alex/Documents', 4 * HR, 0o755, ['work']),
    dir('/home/alex/Downloads', 2 * HR),
    dir('/home/alex/Pictures', 1 * DAY),
    dir('/home/alex/Music', 6 * DAY),
    dir('/home/alex/Videos', 5 * DAY),
    dir('/home/alex/Projects', 1 * HR, 0o755, ['work', 'linux']),
    dir('/home/alex/Projects/waytzar', 1 * HR, 0o755, ['linux', 'important']),
    dir('/home/alex/.config', 2 * HR),
    dir('/home/alex/.config/waytzar', 1 * HR, 0o755, ['linux']),
    dir('/home/alex/.config/hypr', 2 * DAY, 0o755, ['linux']),
    dir('/home/alex/.local', 3 * DAY),
    dir('/home/alex/.local/share', 3 * DAY),
    dir('/home/alex/.local/share/applications', 4 * DAY),
    dir('/home/alex/.local/share/Trash', 2 * HR),

    // Dotfiles inside /home/alex
    file(
      '/home/alex/.zshrc',
      'application/x-shellscript',
      1420,
      6 * HR,
      `# Zsh configuration for Wayland workstation
export XDG_CONFIG_HOME="$HOME/.config"
export XDG_DATA_HOME="$HOME/.local/share"
export XDG_CACHE_HOME="$HOME/.cache"
export MOZ_ENABLE_WAYLAND=1
export EDITOR="nvim"

alias ll="ls -la --color=auto"
alias fm="waytzar ."
PROMPT='%F{cyan}%~%f %# '`,
      { tags: ['linux'] }
    ),
    file(
      '/home/alex/.gitconfig',
      'text/plain',
      418,
      10 * DAY,
      `[user]
    name = Alex Rivera
    email = alex@waytzar.dev
[init]
    defaultBranch = main
[core]
    editor = nvim`
    ),
    file(
      '/home/alex/waytzar-latest',
      'inode/directory',
      29,
      1 * HR,
      '',
      {
        kind: 'symlink',
        symlinkTarget: '/home/alex/Projects/waytzar',
        mode: 0o777,
        tags: ['linux'],
      }
    ),
    file(
      '/home/alex/waybar-reload.sh',
      'application/x-shellscript',
      384,
      12 * HR,
      `#!/usr/bin/env bash
set -euo pipefail
pkill -SIGUSR2 waybar || waybar &
notify-send "Waybar" "Reloaded Wayland status bar"`,
      { mode: 0o755, tags: ['linux'] }
    ),
    file(
      '/home/alex/README-Workstation.md',
      'text/markdown',
      2180,
      2 * HR,
      `# Wayland Workstation Notes

Running Sway / Hyprland with native wlroots protocols:

- **File Manager**: Waytzar (C++20, Wayland EGL + GLES3, zero Qt/GTK)
- **Terminal**: Foot (Wayland native, server mode)
- **Theme Sync**: \`xdg-desktop-portal\` \`org.freedesktop.appearance.color-scheme\`
- **Clipboard**: \`wlr-data-control-unstable-v1\` persistent daemon

## Keybindings
- \`F3\` Toggle Dolphin Split View
- \`F4\` Toggle Embedded Terminal
- \`F11\` Toggle Information & Preview Panel
- \`Ctrl+L\` Focus POSIX Address Bar
- \`Ctrl+H\` Toggle Dotfiles`,
      { tags: ['important', 'linux'] }
    ),

    // /home/alex/.config/waytzar
    file(
      '/home/alex/.config/waytzar/config.toml',
      'text/plain',
      542,
      1 * HR,
      `[window]
theme = "waytzar-dark"
follow_xdg_portal_color_scheme = true
prefer_client_side_decorations = true
fractional_scaling = true

[behavior]
folders_first = true
single_click_open = false
confirm_permanent_delete = true
terminal_shell = "/usr/bin/zsh"`,
      { tags: ['linux'] }
    ),
    file(
      '/home/alex/.config/hypr/hyprland.conf',
      'text/plain',
      894,
      2 * DAY,
      `monitor=,preferred,auto,1.25
exec-once = waybar & wl-paste --watch cliphist store

windowrulev2 = opacity 0.96 0.92, class:^(org.waytzar.FileManager)$
windowrulev2 = float, class:^(org.waytzar.FileManager)$, title:^(Properties)$

bind = SUPER, E, exec, waytzar
bind = SUPER, Return, exec, foot`,
      { tags: ['linux'] }
    ),

    // /home/alex/.local/share/applications
    file(
      '/home/alex/.local/share/applications/org.waytzar.FileManager.desktop',
      'text/plain',
      412,
      4 * DAY,
      `[Desktop Entry]
Type=Application
Name=Waytzar File Manager
Comment=Native Wayland & wlroots File Manager
Exec=waytzar %U
Icon=system-file-manager
Terminal=false
Categories=System;FileTools;FileManager;
MimeType=inode/directory;`
    ),

    // /home/alex/Projects/waytzar
    file(
      '/home/alex/Projects/waytzar/CMakeLists.txt',
      'text/plain',
      3240,
      1 * HR,
      `cmake_minimum_required(VERSION 3.24)
project(waytzar VERSION 1.0.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
# Zero Qt or GTK dependencies — native libwayland-client + EGL + GLES3`,
      { tags: ['work', 'linux'] }
    ),
    file(
      '/home/alex/Projects/waytzar/wayland_client.cpp',
      'text/x-c++src',
      9840,
      1 * HR,
      `// Native Wayland registry binding for xdg-shell, xdg-decoration,
// fractional-scale-v1, viewporter, and wlr-data-control-unstable-v1.
bool WaylandClient::connect(std::string_view app_id, std::string_view title,
                            uint32_t w, uint32_t h) {
    display_ = wl_display_connect(nullptr);
    registry_ = wl_display_get_registry(display_);
    wl_display_roundtrip(display_);
    return compositor_ && xdg_wm_base_;
}`,
      { tags: ['work', 'important', 'linux'] }
    ),
    file(
      '/home/alex/Projects/waytzar/renderer.cpp',
      'text/x-c++src',
      11420,
      2 * HR,
      `// OpenGL ES 3.0 SDF rounded-rect batcher + HarfBuzz glyph atlas
void Renderer::end_frame(const std::vector<Rect>& damage_regions) {
    flush_quads();
    eglSwapBuffers(egl_display_, egl_surface_);
}`,
      { tags: ['work', 'linux'] }
    ),
    file(
      '/home/alex/Projects/waytzar/build-release.sh',
      'application/x-shellscript',
      482,
      3 * HR,
      `#!/usr/bin/env bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
./build/waytzar`,
      { mode: 0o755 }
    ),

    // /home/alex/Documents
    file(
      '/home/alex/Documents/Wayland-Protocol-Notes.md',
      'text/markdown',
      4820,
      5 * HR,
      `# wlroots & XDG Protocol Checklist

1. **xdg-shell** — Toplevel window lifecycle, maximize, minimize, interactive move/resize, popup positioning.
2. **xdg-decoration-unstable-v1** — Seamless CSD/SSD negotiation across Sway, Hyprland, River, and Labwc.
3. **wlr-data-control-unstable-v1** — Persistent clipboard ownership even after Waytzar closes.
4. **fractional-scale-v1 + viewporter** — Pixel-accurate 125% / 150% / 175% rendering without blurry upscaling.
5. **xdg-activation-v1** — Focus-stealing-safe app launches via \`.desktop\` entries.`,
      { tags: ['work', 'linux'] }
    ),
    file(
      '/home/alex/Documents/Q4-Architecture-Spec.pdf',
      'application/pdf',
      1843200,
      2 * DAY,
      '[Binary PDF Document — 24 pages — Waytzar Native Linux File Manager Architecture]',
      { tags: ['work', 'important'] }
    ),
    file(
      '/home/alex/Documents/expenses-2026.csv',
      'text/plain',
      2450,
      3 * DAY,
      `date,category,vendor,amount_usd
2026-11-04,Hardware,Framework Laptop 16,1899.00
2026-11-18,Storage,Samsung 990 PRO 2TB NVMe,169.99
2026-12-02,Hosting,Hetzner Build Server,44.50`,
      { tags: ['archive'] }
    ),

    // /home/alex/Downloads
    file(
      '/home/alex/Downloads/archlinux-2026.12.01-x86_64.iso',
      'application/x-iso9660-image',
      1182793728,
      2 * HR,
      '[ISO 9660 Bootable Disk Image — SHA256 verified]',
      { tags: ['linux'] }
    ),
    file(
      '/home/alex/Downloads/wayland-protocols-1.38.tar.xz',
      'application/x-archive',
      118420,
      1 * DAY,
      '[XZ Compressed Tar Archive — 42 protocol XML definitions]',
      { tags: ['linux'] }
    ),
    file(
      '/home/alex/Downloads/waytzar-benchmark-results.json',
      'text/plain',
      924,
      18 * HR,
      `{
  "directory_entries": 50000,
  "scan_ms": 14.2,
  "frame_time_p99_ms": 1.84,
  "rss_memory_mb": 19.4,
  "toolkit": "native-wayland-egl-gles3"
}`
    ),

    // /home/alex/Pictures
    file(
      '/home/alex/Pictures/waytzar-architecture-diagram.svg',
      'image/svg+xml',
      1840,
      1 * DAY,
      `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 420 220" width="420" height="220">
  <rect width="420" height="220" rx="10" fill="#14171d"/>
  <rect x="20" y="20" width="380" height="44" rx="6" fill="#1e2430" stroke="#4c9aff" stroke-width="1.5"/>
  <text x="210" y="47" fill="#eceff4" font-family="sans-serif" font-size="13" text-anchor="middle" font-weight="600">Waytzar UI Shell (Tabs · Split View · Explorer + Dolphin)</text>
  <rect x="20" y="84" width="180" height="52" rx="6" fill="#1a1e26" stroke="#3fb950" stroke-width="1.2"/>
  <text x="110" y="108" fill="#eceff4" font-family="sans-serif" font-size="12" text-anchor="middle">Wayland + wlroots</text>
  <text x="110" y="124" fill="#8c98ad" font-family="monospace" font-size="10" text-anchor="middle">xdg-shell · wlr-data</text>
  <rect x="220" y="84" width="180" height="52" rx="6" fill="#1a1e26" stroke="#e5b567" stroke-width="1.2"/>
  <text x="310" y="108" fill="#eceff4" font-family="sans-serif" font-size="12" text-anchor="middle">EGL + GLES 3.0</text>
  <text x="310" y="124" fill="#8c98ad" font-family="monospace" font-size="10" text-anchor="middle">SDF UI · HarfBuzz</text>
  <rect x="20" y="154" width="380" height="44" rx="6" fill="#1a1e26" stroke="#2a303d" stroke-width="1.2"/>
  <text x="210" y="180" fill="#a5b0c2" font-family="monospace" font-size="11" text-anchor="middle">Linux VFS (inotify · statvfs) · XDG Trash · Portal D-Bus</text>
</svg>`,
      { tags: ['linux', 'work'] }
    ),
    file(
      '/home/alex/Pictures/nord-wallpaper-grid.svg',
      'image/svg+xml',
      1120,
      3 * DAY,
      `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 420 220" width="420" height="220">
  <defs>
    <linearGradient id="g" x1="0" y1="0" x2="1" y2="1">
      <stop offset="0%" stop-color="#2e3440"/>
      <stop offset="100%" stop-color="#434c5e"/>
    </linearGradient>
  </defs>
  <rect width="420" height="220" fill="url(#g)"/>
  <path d="M0 165 L110 95 L205 145 L315 72 L420 135 L420 220 L0 220 Z" fill="#3b4252"/>
  <path d="M0 190 L145 125 L260 175 L360 120 L420 155 L420 220 L0 220 Z" fill="#242933"/>
  <circle cx="330" cy="48" r="18" fill="#88c0d0" opacity="0.85"/>
</svg>`
    ),

    // /home/alex/Music & Videos & Desktop
    file(
      '/home/alex/Music/ambient-coding-session.flac',
      'audio/flac',
      48234496,
      6 * DAY,
      '[FLAC Lossless Audio — 24-bit / 96kHz — 08:42]'
    ),
    file(
      '/home/alex/Videos/wayland-144hz-scroll-capture.mp4',
      'video/mp4',
      128450560,
      5 * DAY,
      '[H.265 1440p 144fps Capture — Waytzar Damage-Tracked Scrolling]'
    ),
    file(
      '/home/alex/Desktop/Launch-Waytzar.desktop',
      'text/plain',
      240,
      3 * DAY,
      `[Desktop Entry]
Type=Application
Name=Waytzar
Exec=waytzar
Icon=system-file-manager`,
      { mode: 0o755 }
    ),

    // Mounted NAS & Removable USB files
    file(
      '/mnt/nas/backup-2026-12.tar.zst',
      'application/x-archive',
      4823449600,
      4 * HR,
      '[Zstandard Compressed Archive — Btrfs Snapshot Backup]',
      { tags: ['archive'] }
    ),
    file(
      '/mnt/nas/render-assets-index.md',
      'text/markdown',
      1240,
      2 * DAY,
      `# Studio NAS Index\n\nMounted via CIFS with Linux kernel SMB3 client.`,
      { tags: ['work'] }
    ),
    file(
      '/run/media/alex/Arch_ISO_USB/install-notes.txt',
      'text/plain',
      640,
      2 * HR,
      `pacstrap /mnt base linux-zen linux-firmware neovim wayland sway foot`
    ),

    // Pre-populated XDG Trash items (with .trashinfo metadata)
    file(
      '/home/alex/.local/share/Trash/old-gtk-prototype.c',
      'text/x-c++src',
      3120,
      10 * HR,
      `// Deprecated GTK4 prototype removed in favor of native Wayland EGL + GLES3
int main() { return 0; }`,
      {
        trashMeta: {
          originalPath: '/home/alex/Projects/waytzar/old-gtk-prototype.c',
          deletedAt: '2026-12-21T08:14:22',
        },
      }
    ),
    file(
      '/home/alex/.local/share/Trash/scratch-notes.md',
      'text/markdown',
      490,
      26 * HR,
      `# Scratchpad\nTemporary benchmark scratch notes.`,
      {
        trashMeta: {
          originalPath: '/home/alex/Documents/scratch-notes.md',
          deletedAt: '2026-12-20T16:40:09',
        },
      }
    ),
  ];

  const map: Record<string, VfsNode> = {};
  for (const n of nodes) {
    map[n.path] = n;
  }
  return map;
}

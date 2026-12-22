import cmakeLists from '../../native/waytzar/CMakeLists.txt?raw';
import readmeMd from '../../native/waytzar/README.md?raw';
import installSh from '../../native/waytzar/install.sh?raw';
import fedora45Spec from '../../native/waytzar/packaging/fedora45/waytzar.spec?raw';
import fedora45Containerfile from '../../native/waytzar/packaging/fedora45/Containerfile.fedora45?raw';
import fedora45BuildScript from '../../native/waytzar/scripts/build-fedora45.sh?raw';
import desktopEntry from '../../native/waytzar/data/org.waytzar.FileManager.desktop?raw';
import metainfoXml from '../../native/waytzar/data/org.waytzar.FileManager.metainfo.xml?raw';
import waylandClientHpp from '../../native/waytzar/include/waytzar/wayland_client.hpp?raw';
import waylandClientCpp from '../../native/waytzar/src/wayland/wayland_client.cpp?raw';
import rendererHpp from '../../native/waytzar/include/waytzar/renderer.hpp?raw';
import rendererCpp from '../../native/waytzar/src/render/renderer.cpp?raw';
import xdgHpp from '../../native/waytzar/include/waytzar/xdg.hpp?raw';
import xdgCpp from '../../native/waytzar/src/xdg/xdg.cpp?raw';
import themeHpp from '../../native/waytzar/include/waytzar/theme.hpp?raw';
import themeCpp from '../../native/waytzar/src/theme/theme.cpp?raw';
import vfsHpp from '../../native/waytzar/include/waytzar/vfs.hpp?raw';
import vfsCpp from '../../native/waytzar/src/fs/vfs.cpp?raw';
import uiShellHpp from '../../native/waytzar/include/waytzar/ui_shell.hpp?raw';
import uiShellCpp from '../../native/waytzar/src/ui/ui_shell.cpp?raw';
import mainCpp from '../../native/waytzar/src/main.cpp?raw';
import darkToml from '../../native/waytzar/themes/waytzar-dark.toml?raw';
import lightToml from '../../native/waytzar/themes/waytzar-light.toml?raw';

export interface CppSourceFile {
  path: string;
  category:
    | 'Fedora 45 & Packaging'
    | 'Build & Docs'
    | 'Wayland & wlroots'
    | 'EGL / GLES3 Renderer'
    | 'XDG & Themes'
    | 'VFS & UI Shell';
  language: 'cmake' | 'cpp' | 'toml' | 'markdown' | 'bash' | 'spec' | 'xml';
  summary: string;
  content: string;
  executable?: boolean;
}

export const CPP_PROJECT_FILES: CppSourceFile[] = [
  {
    path: 'waytzar/install.sh',
    category: 'Fedora 45 & Packaging',
    language: 'bash',
    summary: 'One-command local Fedora installer: dnf5 deps, CMake/Ninja release build, desktop entry & --rpm/--user/--uninstall.',
    content: installSh,
    executable: true,
  },
  {
    path: 'waytzar/scripts/build-fedora45.sh',
    category: 'Fedora 45 & Packaging',
    language: 'bash',
    summary: 'Automated Fedora 45 dnf5 dependency installer, Ninja release builder, and .fc45 RPM packager.',
    content: fedora45BuildScript,
    executable: true,
  },
  {
    path: 'waytzar/packaging/fedora45/waytzar.spec',
    category: 'Fedora 45 & Packaging',
    language: 'spec',
    summary: 'Native Fedora 45 RPM spec with pkgconfig Wayland/wlroots BuildRequires and AppStream validation.',
    content: fedora45Spec,
  },
  {
    path: 'waytzar/packaging/fedora45/Containerfile.fedora45',
    category: 'Fedora 45 & Packaging',
    language: 'bash',
    summary: 'Reproducible Podman/Docker Fedora 45 container build producing .fc45 binary & source RPMs.',
    content: fedora45Containerfile,
  },
  {
    path: 'waytzar/data/org.waytzar.FileManager.desktop',
    category: 'Fedora 45 & Packaging',
    language: 'toml',
    summary: 'Freedesktop .desktop launcher registering inode/directory MIME handler for Fedora desktops.',
    content: desktopEntry,
  },
  {
    path: 'waytzar/data/org.waytzar.FileManager.metainfo.xml',
    category: 'Fedora 45 & Packaging',
    language: 'xml',
    summary: 'AppStream metainfo XML validated during Fedora 45 %check for GNOME Software & Discover.',
    content: metainfoXml,
  },
  {
    path: 'waytzar/CMakeLists.txt',
    category: 'Build & Docs',
    language: 'cmake',
    summary: 'CMake 3.24 + GNUInstallDirs + wayland-scanner + Fedora wlr-protocols auto-detection; zero Qt/GTK.',
    content: cmakeLists,
  },
  {
    path: 'waytzar/README.md',
    category: 'Build & Docs',
    language: 'markdown',
    summary: 'Fedora 45 dnf5/RPM/Podman build guide, protocol architecture, and TOML theme setup.',
    content: readmeMd,
  },
  {
    path: 'waytzar/src/main.cpp',
    category: 'Build & Docs',
    language: 'cpp',
    summary: 'Unified epoll event loop multiplexing Wayland display fd and inotify directory watches.',
    content: mainCpp,
  },
  {
    path: 'waytzar/include/waytzar/wayland_client.hpp',
    category: 'Wayland & wlroots',
    language: 'cpp',
    summary: 'Native libwayland-client, xdg-shell, xdg-decoration, fractional-scale, and wlroots headers.',
    content: waylandClientHpp,
  },
  {
    path: 'waytzar/src/wayland/wayland_client.cpp',
    category: 'Wayland & wlroots',
    language: 'cpp',
    summary: 'Registry binding for xdg-shell, wlr-data-control, wlr-layer-shell, viewporter, and vsync callbacks.',
    content: waylandClientCpp,
  },
  {
    path: 'waytzar/include/waytzar/renderer.hpp',
    category: 'EGL / GLES3 Renderer',
    language: 'cpp',
    summary: 'Retained SDF quad batcher, clip stack, and FreeType2/HarfBuzz glyph atlas interface.',
    content: rendererHpp,
  },
  {
    path: 'waytzar/src/render/renderer.cpp',
    category: 'EGL / GLES3 Renderer',
    language: 'cpp',
    summary: 'OpenGL ES 3.0 anti-aliased SDF shaders, EGL alpha transparency, and Fontconfig/HarfBuzz shaping.',
    content: rendererCpp,
  },
  {
    path: 'waytzar/include/waytzar/xdg.hpp',
    category: 'XDG & Themes',
    language: 'cpp',
    summary: 'XDG BaseDir, UserDirs, Trash spec, Shared MIME-Info, .desktop entries, and Portal dark mode.',
    content: xdgHpp,
  },
  {
    path: 'waytzar/src/xdg/xdg.cpp',
    category: 'XDG & Themes',
    language: 'cpp',
    summary: 'Atomic XDG Trash .trashinfo generation, D-Bus org.freedesktop.appearance.color-scheme reader.',
    content: xdgCpp,
  },
  {
    path: 'waytzar/include/waytzar/theme.hpp',
    category: 'XDG & Themes',
    language: 'cpp',
    summary: 'ThemePalette struct and TOML theme engine supporting compositor transparency.',
    content: themeHpp,
  },
  {
    path: 'waytzar/src/theme/theme.cpp',
    category: 'XDG & Themes',
    language: 'cpp',
    summary: 'Built-in Dark, Light, Nord Frost, Catppuccin Mocha palettes and custom ~/.config TOML loader.',
    content: themeCpp,
  },
  {
    path: 'waytzar/themes/waytzar-dark.toml',
    category: 'XDG & Themes',
    language: 'toml',
    summary: 'Default Waytzar Dark native TOML theme with translucent Wayland surface opacity.',
    content: darkToml,
  },
  {
    path: 'waytzar/themes/waytzar-light.toml',
    category: 'XDG & Themes',
    language: 'toml',
    summary: 'High-clarity Waytzar Light native TOML theme.',
    content: lightToml,
  },
  {
    path: 'waytzar/include/waytzar/vfs.hpp',
    category: 'VFS & UI Shell',
    language: 'cpp',
    summary: 'POSIX lstat directory scanner, inotify watcher, /proc/mounts, batch rename, and undo stack.',
    content: vfsHpp,
  },
  {
    path: 'waytzar/src/fs/vfs.cpp',
    category: 'VFS & UI Shell',
    language: 'cpp',
    summary: 'Linux filesystem implementation with chmod, symlink resolution, and undoable operations.',
    content: vfsCpp,
  },
  {
    path: 'waytzar/include/waytzar/ui_shell.hpp',
    category: 'VFS & UI Shell',
    language: 'cpp',
    summary: 'Explorer + Dolphin UI shell state: sidebar tabs, split panes, PTY terminal, inspector.',
    content: uiShellHpp,
  },
  {
    path: 'waytzar/src/ui/ui_shell.cpp',
    category: 'VFS & UI Shell',
    language: 'cpp',
    summary: 'Sidebar tabs, F3 split view, F4 forkpty terminal host, F11 inspector, drag-and-drop URI handler.',
    content: uiShellCpp,
  },
];

// IEEE 802.3 CRC-32 table for standard PKZIP archives
const CRC32_TABLE = (() => {
  const table = new Uint32Array(256);
  for (let i = 0; i < 256; i++) {
    let c = i;
    for (let k = 0; k < 8; k++) {
      c = (c & 1) !== 0 ? 0xedb88320 ^ (c >>> 1) : c >>> 1;
    }
    table[i] = c >>> 0;
  }
  return table;
})();

function crc32(bytes: Uint8Array): number {
  let c = 0xffffffff;
  for (let i = 0; i < bytes.length; i++) {
    c = CRC32_TABLE[(c ^ bytes[i]) & 0xff] ^ (c >>> 8);
  }
  return (c ^ 0xffffffff) >>> 0;
}

function getBundleFiles(extraToml?: { filename: string; content: string }) {
  const baseFiles = CPP_PROJECT_FILES.map((f) => ({
    path: f.path,
    content: f.content,
    executable: Boolean(f.executable),
  }));
  if (!extraToml) return baseFiles;
  const extraPath = `waytzar/themes/${extraToml.filename}`;
  if (baseFiles.some((f) => f.path === extraPath)) {
    return baseFiles.map((f) =>
      f.path === extraPath ? { ...f, content: extraToml.content } : f
    );
  }
  return [...baseFiles, { path: extraPath, content: extraToml.content, executable: false }];
}

// Pure client-side PKZIP (.zip) archive creator preserving Unix +x permissions on scripts
export function buildCppProjectZipBlob(extraToml?: { filename: string; content: string }): Blob {
  const encoder = new TextEncoder();
  const files = getBundleFiles(extraToml);
  const now = new Date();
  const dosTime =
    ((now.getHours() & 0x1f) << 11) |
    ((now.getMinutes() & 0x3f) << 5) |
    ((Math.floor(now.getSeconds() / 2)) & 0x1f);
  const dosDate =
    (((Math.max(1980, now.getFullYear()) - 1980) & 0x7f) << 9) |
    (((now.getMonth() + 1) & 0x0f) << 5) |
    (now.getDate() & 0x1f);

  const localParts: Uint8Array[] = [];
  const centralParts: Uint8Array[] = [];
  let offset = 0;

  for (const file of files) {
    const nameBytes = encoder.encode(file.path);
    const data = encoder.encode(file.content);
    const checksum = crc32(data);

    // Local file header (30 bytes + filename)
    const localHeader = new Uint8Array(30 + nameBytes.length);
    const lv = new DataView(localHeader.buffer);
    lv.setUint32(0, 0x04034b50, true); // Local file header signature
    lv.setUint16(4, 20, true); // Version needed (2.0)
    lv.setUint16(6, 0x0800, true); // UTF-8 filename flag
    lv.setUint16(8, 0, true); // Compression method: 0 (store)
    lv.setUint16(10, dosTime, true);
    lv.setUint16(12, dosDate, true);
    lv.setUint32(14, checksum, true);
    lv.setUint32(18, data.length, true);
    lv.setUint32(22, data.length, true);
    lv.setUint16(26, nameBytes.length, true);
    lv.setUint16(28, 0, true); // Extra field length
    localHeader.set(nameBytes, 30);

    // Central directory header (46 bytes + filename)
    const centralHeader = new Uint8Array(46 + nameBytes.length);
    const cv = new DataView(centralHeader.buffer);
    const unixMode = file.executable ? 0o100755 : 0o100644;
    cv.setUint32(0, 0x02014b50, true); // Central directory signature
    cv.setUint16(4, (3 << 8) | 20, true); // Version made by: UNIX (3) + ZIP 2.0
    cv.setUint16(6, 20, true); // Version needed
    cv.setUint16(8, 0x0800, true); // UTF-8 filename flag
    cv.setUint16(10, 0, true); // Compression method: 0 (store)
    cv.setUint16(12, dosTime, true);
    cv.setUint16(14, dosDate, true);
    cv.setUint32(16, checksum, true);
    cv.setUint32(20, data.length, true);
    cv.setUint32(24, data.length, true);
    cv.setUint16(28, nameBytes.length, true);
    cv.setUint16(30, 0, true); // Extra field length
    cv.setUint16(32, 0, true); // Comment length
    cv.setUint16(34, 0, true); // Disk number start
    cv.setUint16(36, 0, true); // Internal file attributes
    cv.setUint32(38, (unixMode << 16) >>> 0, true); // External file attributes (POSIX mode)
    cv.setUint32(42, offset, true); // Relative offset of local header
    centralHeader.set(nameBytes, 46);

    localParts.push(localHeader, data);
    centralParts.push(centralHeader);
    offset += localHeader.length + data.length;
  }

  let centralSize = 0;
  for (const part of centralParts) centralSize += part.length;

  // End of central directory record (22 bytes)
  const eocd = new Uint8Array(22);
  const ev = new DataView(eocd.buffer);
  ev.setUint32(0, 0x06054b50, true);
  ev.setUint16(4, 0, true);
  ev.setUint16(6, 0, true);
  ev.setUint16(8, files.length, true);
  ev.setUint16(10, files.length, true);
  ev.setUint32(12, centralSize, true);
  ev.setUint32(16, offset, true);
  ev.setUint16(20, 0, true);

  const chunks: BlobPart[] = [
    ...localParts.map((p) => p.buffer as ArrayBuffer),
    ...centralParts.map((p) => p.buffer as ArrayBuffer),
    eocd.buffer as ArrayBuffer,
  ];
  return new Blob(chunks, { type: 'application/zip' });
}

// Pure client-side POSIX USTAR .tar archive creator (zero external libraries)
function writeTarString(buf: Uint8Array, offset: number, str: string, maxLen: number): void {
  const bytes = new TextEncoder().encode(str);
  for (let i = 0; i < Math.min(bytes.length, maxLen); i++) {
    buf[offset + i] = bytes[i];
  }
}

function writeTarOctal(buf: Uint8Array, offset: number, value: number, width: number): void {
  const oct = value.toString(8).padStart(width - 1, '0');
  writeTarString(buf, offset, oct, width - 1);
  buf[offset + width - 1] = 0;
}

export function buildCppProjectTarBlob(extraToml?: { filename: string; content: string }): Blob {
  const encoder = new TextEncoder();
  const chunks: BlobPart[] = [];
  const files = getBundleFiles(extraToml);
  const nowSec = Math.floor(Date.now() / 1000);

  for (const file of files) {
    const data = encoder.encode(file.content);
    const header = new Uint8Array(512);
    writeTarString(header, 0, file.path, 100);
    writeTarOctal(header, 100, file.executable ? 0o755 : 0o644, 8);
    writeTarOctal(header, 108, 1000, 8);
    writeTarOctal(header, 116, 1000, 8);
    writeTarOctal(header, 124, data.length, 12);
    writeTarOctal(header, 136, nowSec, 12);
    for (let i = 148; i < 156; i++) header[i] = 32;
    header[156] = 48; // '0' regular file
    writeTarString(header, 257, 'ustar', 6);
    writeTarString(header, 263, '00', 2);

    let chksum = 0;
    for (let i = 0; i < 512; i++) chksum += header[i];
    writeTarOctal(header, 148, chksum, 7);
    header[155] = 32;

    chunks.push(header);
    chunks.push(data);
    const pad = (512 - (data.length % 512)) % 512;
    if (pad > 0) chunks.push(new Uint8Array(pad));
  }

  chunks.push(new Uint8Array(1024));
  return new Blob(chunks, { type: 'application/x-tar' });
}

export function triggerDownloadBlob(blob: Blob, filename: string): void {
  const url = URL.createObjectURL(blob);
  const a = document.createElement('a');
  a.href = url;
  a.download = filename;
  document.body.appendChild(a);
  a.click();
  document.body.removeChild(a);
  URL.revokeObjectURL(url);
}

import { BatchRenameRule, GroupByField, SortDirection, SortField, VfsNode } from '../types/waytzar';

export const TRASH_PATH = '/home/alex/.local/share/Trash';
export const HOME_PATH = '/home/alex';

export function normalizePath(raw: string): string {
  const trimmed = raw.trim().replace(/^~(?=\/|$)/, HOME_PATH);
  if (!trimmed || trimmed === '/') return '/';
  const parts = trimmed.split('/').filter(Boolean);
  const stack: string[] = [];
  for (const part of parts) {
    if (part === '.') continue;
    if (part === '..') {
      stack.pop();
    } else {
      stack.push(part);
    }
  }
  return '/' + stack.join('/');
}

export function joinPath(base: string, name: string): string {
  const cleanName = name.replace(/^\/+|\/+$/g, '');
  if (!cleanName) return normalizePath(base);
  return base === '/' ? `/${cleanName}` : `${base.replace(/\/+$/, '')}/${cleanName}`;
}

export function parentOf(path: string): string {
  const norm = normalizePath(path);
  if (norm === '/') return '/';
  const idx = norm.lastIndexOf('/');
  return idx <= 0 ? '/' : norm.slice(0, idx);
}

export function formatBytes(bytes: number): string {
  if (bytes === 0) return '0 B';
  const units = ['B', 'KiB', 'MiB', 'GiB', 'TiB'];
  const exp = Math.min(Math.floor(Math.log(bytes) / Math.log(1024)), units.length - 1);
  const val = bytes / Math.pow(1024, exp);
  return `${val >= 100 || exp === 0 ? val.toFixed(0) : val.toFixed(1)} ${units[exp]}`;
}

export function formatTimestamp(ms: number): string {
  const d = new Date(ms);
  const yyyy = d.getFullYear();
  const mm = String(d.getMonth() + 1).padStart(2, '0');
  const dd = String(d.getDate()).padStart(2, '0');
  const hh = String(d.getHours()).padStart(2, '0');
  const mi = String(d.getMinutes()).padStart(2, '0');
  return `${yyyy}-${mm}-${dd} ${hh}:${mi}`;
}

export function formatPosixMode(mode: number, kind: VfsNode['kind']): string {
  const lead = kind === 'symlink' ? 'l' : kind === 'directory' ? 'd' : '-';
  const bits = [0o400, 0o200, 0o100, 0o040, 0o020, 0o010, 0o004, 0o002, 0o001];
  const chars = ['r', 'w', 'x', 'r', 'w', 'x', 'r', 'w', 'x'];
  return (
    lead +
    bits.map((b, i) => ((mode & b) !== 0 ? chars[i] : '-')).join('')
  );
}

export function formatOctalMode(mode: number): string {
  return '0' + (mode & 0o777).toString(8).padStart(3, '0');
}

export function detectMimeType(name: string, kind: VfsNode['kind']): string {
  if (kind === 'directory') return 'inode/directory';
  const lower = name.toLowerCase();
  if (lower.endsWith('.cpp') || lower.endsWith('.hpp') || lower.endsWith('.c') || lower.endsWith('.h')) {
    return 'text/x-c++src';
  }
  if (lower.endsWith('.md')) return 'text/markdown';
  if (lower.endsWith('.sh') || lower.endsWith('.zsh')) return 'application/x-shellscript';
  if (lower.endsWith('.toml') || lower.endsWith('.conf') || lower.endsWith('.json') || lower.endsWith('.txt') || lower.endsWith('.csv') || lower.endsWith('.desktop')) {
    return 'text/plain';
  }
  if (lower.endsWith('.svg')) return 'image/svg+xml';
  if (lower.endsWith('.png')) return 'image/png';
  if (lower.endsWith('.jpg') || lower.endsWith('.jpeg')) return 'image/jpeg';
  if (lower.endsWith('.pdf')) return 'application/pdf';
  if (lower.endsWith('.mp4') || lower.endsWith('.mkv')) return 'video/mp4';
  if (lower.endsWith('.flac') || lower.endsWith('.mp3')) return 'audio/flac';
  if (lower.endsWith('.iso')) return 'application/x-iso9660-image';
  if (lower.endsWith('.tar.zst') || lower.endsWith('.tar.xz') || lower.endsWith('.zip') || lower.endsWith('.tar')) {
    return 'application/x-archive';
  }
  return 'application/octet-stream';
}

export function friendlyTypeLabel(node: VfsNode): string {
  if (node.kind === 'symlink') return 'Symbolic Link';
  if (node.kind === 'directory') return 'Folder';
  const map: Record<string, string> = {
    'text/x-c++src': 'C/C++ Source',
    'text/markdown': 'Markdown',
    'application/x-shellscript': 'Shell Script',
    'text/plain': 'Plain Text',
    'image/svg+xml': 'SVG Vector',
    'image/png': 'PNG Image',
    'image/jpeg': 'JPEG Image',
    'application/pdf': 'PDF Document',
    'video/mp4': 'MP4 Video',
    'audio/flac': 'FLAC Audio',
    'application/x-archive': 'Archive',
    'application/x-iso9660-image': 'Disk Image',
  };
  return map[node.mimeType] ?? 'Binary File';
}

export function sortNodes(
  nodes: VfsNode[],
  field: SortField,
  dir: SortDirection,
  foldersFirst: boolean
): VfsNode[] {
  const mult = dir === 'asc' ? 1 : -1;
  return [...nodes].sort((a, b) => {
    if (foldersFirst) {
      const aDir = a.kind === 'directory' || a.mimeType === 'inode/directory';
      const bDir = b.kind === 'directory' || b.mimeType === 'inode/directory';
      if (aDir !== bDir) return aDir ? -1 : 1;
    }
    let cmp = 0;
    switch (field) {
      case 'name':
        cmp = a.name.localeCompare(b.name, undefined, { numeric: true, sensitivity: 'base' });
        break;
      case 'size':
        cmp = a.size - b.size;
        break;
      case 'modified':
        cmp = a.modified - b.modified;
        break;
      case 'type':
        cmp = friendlyTypeLabel(a).localeCompare(friendlyTypeLabel(b));
        break;
      case 'permissions':
        cmp = a.mode - b.mode;
        break;
      case 'owner':
        cmp = `${a.owner}:${a.group}`.localeCompare(`${b.owner}:${b.group}`);
        break;
    }
    return cmp * mult;
  });
}

export function previewBatchRename(
  nodes: VfsNode[],
  rule: BatchRenameRule
): Array<{ from: string; to: string; node: VfsNode }> {
  return nodes.map((node, idx) => {
    const dotIdx = node.kind === 'directory' ? -1 : node.name.lastIndexOf('.');
    let stem = dotIdx > 0 ? node.name.slice(0, dotIdx) : node.name;
    const ext = dotIdx > 0 ? node.name.slice(dotIdx) : '';

    if (rule.find) {
      stem = stem.split(rule.find).join(rule.replace);
    }

    const num = rule.startIndex + idx;
    let out = (rule.pattern || '{name}{ext}')
      .replaceAll('{name}', stem)
      .replaceAll('{ext}', ext)
      .replaceAll('{n:03}', String(num).padStart(3, '0'))
      .replaceAll('{n}', String(num));

    if (rule.caseTransform === 'lower') out = out.toLowerCase();
    else if (rule.caseTransform === 'upper') out = out.toUpperCase();

    return { from: node.name, to: out || node.name, node };
  });
}

export async function computeSha256Hex(text: string): Promise<string> {
  const bytes = new TextEncoder().encode(text);
  const hashBuffer = await crypto.subtle.digest('SHA-256', bytes);
  return Array.from(new Uint8Array(hashBuffer))
    .map((b) => b.toString(16).padStart(2, '0'))
    .join('');
}

export function getUniqueChildPath(vfs: Record<string, VfsNode>, dirPath: string, desiredName: string): string {
  const base = joinPath(dirPath, desiredName);
  if (!vfs[base]) return base;
  const dotIdx = desiredName.lastIndexOf('.');
  const stem = dotIdx > 0 ? desiredName.slice(0, dotIdx) : desiredName;
  const ext = dotIdx > 0 ? desiredName.slice(dotIdx) : '';
  let counter = 1;
  while (true) {
    const candidate = joinPath(dirPath, `${stem} (${counter})${ext}`);
    if (!vfs[candidate]) return candidate;
    counter++;
  }
}

export function remapSubtree(
  vfs: Record<string, VfsNode>,
  sourcePath: string,
  destPath: string,
  copyMode: boolean
): Record<string, VfsNode> {
  const next = { ...vfs };
  const prefix = sourcePath === '/' ? '/' : sourcePath + '/';
  const entriesToProcess = Object.values(vfs).filter(
    (n) => n.path === sourcePath || n.path.startsWith(prefix)
  );

  for (const item of entriesToProcess) {
    const suffix = item.path.slice(sourcePath.length);
    const targetPath = destPath + suffix;
    const parts = targetPath.split('/').filter(Boolean);
    const newName = parts[parts.length - 1] ?? '/';
    const newParent = targetPath === '/' ? null : parentOf(targetPath);

    next[targetPath] = {
      ...item,
      path: targetPath,
      name: newName,
      parentPath: newParent,
      modified: Date.now(),
      trashMeta: targetPath.startsWith(TRASH_PATH) ? item.trashMeta : undefined,
    };

    if (!copyMode && item.path !== targetPath) {
      delete next[item.path];
    }
  }
  return next;
}

export function formatDisplayName(node: VfsNode, showExtensions: boolean): string {
  if (showExtensions || node.kind === 'directory' || node.name.startsWith('.')) {
    return node.name;
  }
  const idx = node.name.lastIndexOf('.');
  return idx > 0 ? node.name.slice(0, idx) : node.name;
}

export interface NodeGroup {
  key: string;
  label: string;
  items: VfsNode[];
}

export function groupNodes(nodes: VfsNode[], groupBy: GroupByField): NodeGroup[] {
  if (groupBy === 'none') {
    return [{ key: 'all', label: '', items: nodes }];
  }

  const buckets = new Map<string, NodeGroup>();
  const now = Date.now();
  const dayMs = 24 * 3600 * 1000;

  for (const node of nodes) {
    let key = 'other';
    let label = 'Other';

    if (groupBy === 'type') {
      label = friendlyTypeLabel(node);
      key = label;
    } else if (groupBy === 'name') {
      const first = node.name.replace(/^\./, '')[0]?.toUpperCase() ?? '#';
      if (first >= 'A' && first <= 'H') {
        key = 'A-H';
        label = 'A – H';
      } else if (first >= 'I' && first <= 'P') {
        key = 'I-P';
        label = 'I – P';
      } else if (first >= 'Q' && first <= 'Z') {
        key = 'Q-Z';
        label = 'Q – Z';
      } else {
        key = '0-9';
        label = '0 – 9 & Symbols';
      }
    } else if (groupBy === 'date') {
      const age = now - node.modified;
      if (age < dayMs) {
        key = 'today';
        label = 'Today';
      } else if (age < 2 * dayMs) {
        key = 'yesterday';
        label = 'Yesterday';
      } else if (age < 7 * dayMs) {
        key = 'week';
        label = 'Earlier this week';
      } else {
        key = 'older';
        label = 'Earlier';
      }
    } else if (groupBy === 'size') {
      if (node.kind === 'directory') {
        key = '0-folders';
        label = 'Folders';
      } else if (node.size === 0) {
        key = '1-empty';
        label = 'Empty (0 B)';
      } else if (node.size < 64 * 1024) {
        key = '2-small';
        label = 'Small (< 64 KiB)';
      } else if (node.size < 10 * 1024 * 1024) {
        key = '3-medium';
        label = 'Medium (64 KiB – 10 MiB)';
      } else {
        key = '4-large';
        label = 'Large (> 10 MiB)';
      }
    }

    const existing = buckets.get(key);
    if (existing) {
      existing.items.push(node);
    } else {
      buckets.set(key, { key, label, items: [node] });
    }
  }

  return Array.from(buckets.values());
}

export function globToRegExp(pattern: string, caseSensitive = false): RegExp {
  const escaped = pattern
    .replace(/[.+^${}()|[\]\\]/g, '\\$&')
    .replace(/\*/g, '.*')
    .replace(/\?/g, '.');
  return new RegExp(`^${escaped}$`, caseSensitive ? '' : 'i');
}

export function computeRecursiveSize(vfs: Record<string, VfsNode>, path: string): number {
  const root = vfs[path];
  if (!root) return 0;
  if (root.kind !== 'directory') return root.size;
  const prefix = path === '/' ? '/' : path + '/';
  let total = 0;
  for (const node of Object.values(vfs)) {
    if (node.path.startsWith(prefix) && node.kind !== 'directory') {
      total += node.size;
    }
  }
  return total;
}

export interface DiffLine {
  kind: 'same' | 'added' | 'removed';
  leftNum: number | null;
  rightNum: number | null;
  text: string;
}

export function computeLineDiff(leftText: string, rightText: string): DiffLine[] {
  const a = leftText.split('\n');
  const b = rightText.split('\n');
  const m = a.length;
  const n = b.length;

  // DP LCS table for crisp side-by-side / unified line diffs
  const dp: number[][] = Array.from({ length: m + 1 }, () => new Array<number>(n + 1).fill(0));
  for (let i = m - 1; i >= 0; i--) {
    for (let j = n - 1; j >= 0; j--) {
      dp[i][j] = a[i] === b[j] ? dp[i + 1][j + 1] + 1 : Math.max(dp[i + 1][j], dp[i][j + 1]);
    }
  }

  const lines: DiffLine[] = [];
  let i = 0;
  let j = 0;
  while (i < m && j < n) {
    if (a[i] === b[j]) {
      lines.push({ kind: 'same', leftNum: i + 1, rightNum: j + 1, text: a[i] });
      i++;
      j++;
    } else if (dp[i + 1][j] >= dp[i][j + 1]) {
      lines.push({ kind: 'removed', leftNum: i + 1, rightNum: null, text: a[i] });
      i++;
    } else {
      lines.push({ kind: 'added', leftNum: null, rightNum: j + 1, text: b[j] });
      j++;
    }
  }
  while (i < m) {
    lines.push({ kind: 'removed', leftNum: i + 1, rightNum: null, text: a[i] });
    i++;
  }
  while (j < n) {
    lines.push({ kind: 'added', leftNum: null, rightNum: j + 1, text: b[j] });
    j++;
  }
  return lines;
}


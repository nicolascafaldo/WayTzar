import React, { useCallback, useEffect, useMemo, useRef, useState } from 'react';
import {
  Check,
  ChevronDown,
  Clipboard,
  Code2,
  Columns2,
  Command,
  Copy,
  CopyPlus,
  Download,
  Eye,
  EyeOff,
  FileDiff,
  FilePlus,
  Filter,
  FolderPlus,
  Grid2x2,
  HardDrive,
  Layers,
  LayoutGrid,
  LayoutList,
  List,
  Moon,
  Palette,
  PanelRight,
  Pencil,
  Redo2,
  Scissors,
  SlidersHorizontal,
  Sun,
  Terminal,
  Trash2,
  Undo2,
  Unlock,
  ZoomIn,
  ZoomOut,
} from 'lucide-react';
import { BatchRenameModal } from './components/BatchRenameModal';
import { BreadcrumbBar } from './components/BreadcrumbBar';
import { CommandPaletteModal, PaletteCommand } from './components/CommandPaletteModal';
import { ContextMenu } from './components/ContextMenu';
import { CppSourceModal } from './components/CppSourceModal';
import { DiffModal } from './components/DiffModal';
import { DiskUsageModal } from './components/DiskUsageModal';
import { FilePane } from './components/FilePane';
import { InspectorPanel } from './components/InspectorPanel';
import { PatternSelectModal } from './components/PatternSelectModal';
import { PropertiesModal } from './components/PropertiesModal';
import { ResizeHandle } from './components/ResizeHandle';
import { Sidebar } from './components/Sidebar';
import { TerminalDrawer } from './components/TerminalDrawer';
import { ThemeStudioModal } from './components/ThemeStudioModal';
import { createInitialVfs, INITIAL_MOUNTS } from './data/initialVfs';
import { buildCppProjectZipBlob, triggerDownloadBlob } from './data/cppProjectFiles';
import { applyThemeToDom, BUILTIN_THEMES, themeToToml } from './data/themes';
import {
  ClipboardState,
  ColumnWidths,
  ContextMenuState,
  ExplorerPrefs,
  GroupByField,
  LayoutConfig,
  MountDevice,
  PaneState,
  SortField,
  TabState,
  ThemeConfig,
  UndoEntry,
  VfsNode,
  ViewMode,
  XdgTagId,
} from './types/waytzar';
import {
  detectMimeType,
  formatBytes,
  getUniqueChildPath,
  HOME_PATH,
  joinPath,
  normalizePath,
  parentOf,
  remapSubtree,
  sortNodes,
  TRASH_PATH,
} from './utils/vfsOps';

const VFS_STORAGE_KEY = 'waytzar_vfs_v1';
const THEME_STORAGE_KEY = 'waytzar_theme_v1';
const LAYOUT_STORAGE_KEY = 'waytzar_layout_v1';
const PREFS_STORAGE_KEY = 'waytzar_prefs_v1';

const DEFAULT_COLUMNS: ColumnWidths = {
  name: 280,
  modified: 138,
  type: 112,
  size: 86,
  permissions: 98,
  owner: 96,
};

const DEFAULT_LAYOUT: LayoutConfig = {
  sidebarWidth: 228,
  inspectorWidth: 286,
  terminalHeight: 210,
  splitRatio: 0.5,
  zoomLevel: 1.0,
  columnWidths: DEFAULT_COLUMNS,
};

const DEFAULT_PREFS: ExplorerPrefs = {
  showCheckboxes: false,
  showExtensions: true,
  singleClickOpen: false,
  showFoldersTree: false,
  pinnedPaths: [`${HOME_PATH}/Projects/waytzar`],
};

function createPane(id: 'primary' | 'secondary', path: string): PaneState {
  return {
    id,
    path,
    backStack: [],
    forwardStack: [],
    selectedPaths: [],
    lastSelectedPath: null,
    viewMode: 'details',
    sortField: 'name',
    sortDir: 'asc',
    groupBy: 'none',
    foldersFirst: true,
    showHidden: false,
    filterQuery: '',
    searchRecursive: false,
    activeTagFilter: null,
    inlineFilterOpen: false,
    inlineFilterText: '',
    inlineFilterRegex: false,
    inlineFilterCase: false,
    inlineFilterInvert: false,
  };
}

function createTab(path: string, secondaryPath = `${HOME_PATH}/Projects/waytzar`): TabState {
  return {
    id: `tab-${Date.now()}-${Math.random().toString(36).slice(2, 7)}`,
    primary: createPane('primary', path),
    secondary: createPane('secondary', secondaryPath),
    splitView: false,
    activePane: 'primary',
    locked: false,
  };
}

function tabTitleForPath(path: string): string {
  if (path === '/') return '/';
  if (path === HOME_PATH) return 'Home';
  if (path === TRASH_PATH) return 'Trash';
  const parts = path.split('/').filter(Boolean);
  return parts[parts.length - 1] ?? '/';
}

export default function App() {
  const [vfs, setVfs] = useState<Record<string, VfsNode>>(() => {
    try {
      const saved = localStorage.getItem(VFS_STORAGE_KEY);
      if (saved) return JSON.parse(saved) as Record<string, VfsNode>;
    } catch {
      // fall through
    }
    return createInitialVfs();
  });

  const [theme, setTheme] = useState<ThemeConfig>(() => {
    try {
      const saved = localStorage.getItem(THEME_STORAGE_KEY);
      if (saved) return JSON.parse(saved) as ThemeConfig;
    } catch {
      // fall through
    }
    return BUILTIN_THEMES[0];
  });

  const [layout, setLayout] = useState<LayoutConfig>(() => {
    try {
      const saved = localStorage.getItem(LAYOUT_STORAGE_KEY);
      if (saved) {
        const parsed = JSON.parse(saved) as Partial<LayoutConfig>;
        return {
          ...DEFAULT_LAYOUT,
          ...parsed,
          columnWidths: { ...DEFAULT_COLUMNS, ...(parsed.columnWidths ?? {}) },
        };
      }
    } catch {
      // fall through
    }
    return DEFAULT_LAYOUT;
  });

  const [prefs, setPrefs] = useState<ExplorerPrefs>(() => {
    try {
      const saved = localStorage.getItem(PREFS_STORAGE_KEY);
      if (saved) return { ...DEFAULT_PREFS, ...(JSON.parse(saved) as Partial<ExplorerPrefs>) };
    } catch {
      // fall through
    }
    return DEFAULT_PREFS;
  });

  const [mounts, setMounts] = useState<MountDevice[]>(INITIAL_MOUNTS);
  const [tabs, setTabs] = useState<TabState[]>(() => [
    createTab(HOME_PATH, `${HOME_PATH}/Projects/waytzar`),
  ]);
  const [, setClosedTabs] = useState<TabState[]>([]);
  const [activeTabId, setActiveTabId] = useState<string>(() => tabs[0].id);

  const [clipboard, setClipboard] = useState<ClipboardState | null>(null);
  const [undoStack, setUndoStack] = useState<UndoEntry[]>([]);
  const [redoStack, setRedoStack] = useState<UndoEntry[]>([]);

  const [showTerminal, setShowTerminal] = useState(false);
  const [showInspector, setShowInspector] = useState(false);
  const [renamingPath, setRenamingPath] = useState<string | null>(null);
  const [contextMenu, setContextMenu] = useState<ContextMenuState | null>(null);
  const [propertiesNodePath, setPropertiesNodePath] = useState<string | null>(null);
  const [showBatchRename, setShowBatchRename] = useState(false);
  const [showThemeStudio, setShowThemeStudio] = useState(false);
  const [showCppSource, setShowCppSource] = useState(false);
  const [showDiffModal, setShowDiffModal] = useState(false);
  const [showDiskUsage, setShowDiskUsage] = useState(false);
  const [showPatternSelect, setShowPatternSelect] = useState(false);
  const [showCommandPalette, setShowCommandPalette] = useState(false);
  const [openMenu, setOpenMenu] = useState<'group' | 'options' | null>(null);

  const [focusPathTrigger, setFocusPathTrigger] = useState(0);
  const [focusSearchTrigger, setFocusSearchTrigger] = useState(0);
  const [statusNotice, setStatusNotice] = useState<string | null>(null);

  const panesContainerRef = useRef<HTMLDivElement>(null);

  useEffect(() => {
    applyThemeToDom(theme);
    try {
      localStorage.setItem(THEME_STORAGE_KEY, JSON.stringify(theme));
    } catch {
      // ignore
    }
  }, [theme]);

  useEffect(() => {
    try {
      localStorage.setItem(VFS_STORAGE_KEY, JSON.stringify(vfs));
    } catch {
      // ignore
    }
  }, [vfs]);

  useEffect(() => {
    try {
      localStorage.setItem(LAYOUT_STORAGE_KEY, JSON.stringify(layout));
    } catch {
      // ignore
    }
  }, [layout]);

  useEffect(() => {
    try {
      localStorage.setItem(PREFS_STORAGE_KEY, JSON.stringify(prefs));
    } catch {
      // ignore
    }
  }, [prefs]);

  // Close toolbar dropdowns on outside click
  useEffect(() => {
    if (!openMenu) return;
    const handler = () => setOpenMenu(null);
    window.addEventListener('click', handler);
    return () => window.removeEventListener('click', handler);
  }, [openMenu]);

  const notify = useCallback((message: string) => {
    setStatusNotice(message);
  }, []);

  useEffect(() => {
    if (!statusNotice) return;
    const t = setTimeout(() => setStatusNotice(null), 3200);
    return () => clearTimeout(t);
  }, [statusNotice]);

  const activeTab = useMemo(
    () => tabs.find((t) => t.id === activeTabId) ?? tabs[0],
    [tabs, activeTabId]
  );

  const activePane: PaneState =
    activeTab.splitView && activeTab.activePane === 'secondary'
      ? activeTab.secondary
      : activeTab.primary;

  const inactivePane: PaneState =
    activePane.id === 'primary' ? activeTab.secondary : activeTab.primary;

  const updateActiveTab = useCallback(
    (updater: (tab: TabState) => TabState) => {
      setTabs((prev) => prev.map((t) => (t.id === activeTab.id ? updater(t) : t)));
    },
    [activeTab.id]
  );

  const updatePane = useCallback(
    (paneId: 'primary' | 'secondary', updater: (pane: PaneState) => PaneState) => {
      updateActiveTab((tab) => ({
        ...tab,
        [paneId]: updater(tab[paneId]),
      }));
    },
    [updateActiveTab]
  );

  const mutateVfs = useCallback(
    (label: string, mutator: (prev: Record<string, VfsNode>) => Record<string, VfsNode>) => {
      setVfs((prev) => {
        setUndoStack((stack) => [
          ...stack.slice(-29),
          { id: `${Date.now()}`, label, snapshot: prev },
        ]);
        setRedoStack([]);
        return mutator(prev);
      });
    },
    []
  );

  const handleUndo = useCallback(() => {
    setUndoStack((stack) => {
      if (stack.length === 0) return stack;
      const last = stack[stack.length - 1];
      setVfs((current) => {
        setRedoStack((r) => [...r.slice(-29), { id: `${Date.now()}`, label: last.label, snapshot: current }]);
        return last.snapshot;
      });
      notify(`Undid: ${last.label}`);
      return stack.slice(0, -1);
    });
  }, [notify]);

  const handleRedo = useCallback(() => {
    setRedoStack((stack) => {
      if (stack.length === 0) return stack;
      const last = stack[stack.length - 1];
      setVfs((current) => {
        setUndoStack((u) => [...u.slice(-29), { id: `${Date.now()}`, label: last.label, snapshot: current }]);
        return last.snapshot;
      });
      notify(`Redid: ${last.label}`);
      return stack.slice(0, -1);
    });
  }, [notify]);

  const navigatePane = useCallback(
    (paneId: 'primary' | 'secondary', rawTarget: string, recordHistory = true) => {
      const target = normalizePath(rawTarget);
      const node = vfs[target];
      if (!node || node.kind !== 'directory') {
        notify(`Directory not found: ${target}`);
        return;
      }
      updatePane(paneId, (p) => ({
        ...p,
        path: target,
        activeTagFilter: null,
        selectedPaths: [],
        lastSelectedPath: null,
        backStack:
          recordHistory && p.path !== target
            ? [...p.backStack.slice(-30), p.path]
            : p.backStack,
        forwardStack: recordHistory ? [] : p.forwardStack,
      }));
    },
    [vfs, updatePane, notify]
  );

  const getPaneEntries = useCallback(
    (pane: PaneState): VfsNode[] => {
      let list: VfsNode[];
      if (pane.activeTagFilter) {
        list = Object.values(vfs).filter(
          (n) => n.tags.includes(pane.activeTagFilter!) && !n.path.startsWith(TRASH_PATH)
        );
      } else if (pane.filterQuery.trim() && pane.searchRecursive) {
        const prefix = pane.path === '/' ? '/' : pane.path + '/';
        list = Object.values(vfs).filter(
          (n) =>
            n.path !== pane.path &&
            n.path.startsWith(prefix) &&
            (pane.showHidden || !n.name.startsWith('.'))
        );
      } else {
        list = Object.values(vfs).filter(
          (n) => n.parentPath === pane.path && (pane.showHidden || !n.name.startsWith('.'))
        );
      }

      if (pane.filterQuery.trim()) {
        const q = pane.filterQuery.trim().toLowerCase();
        list = list.filter(
          (n) => n.name.toLowerCase().includes(q) || n.mimeType.toLowerCase().includes(q)
        );
      }

      if (pane.inlineFilterText.trim()) {
        const raw = pane.inlineFilterText.trim();
        let matcher: (name: string) => boolean;
        if (pane.inlineFilterRegex) {
          try {
            const rx = new RegExp(raw, pane.inlineFilterCase ? '' : 'i');
            matcher = (name) => rx.test(name);
          } catch {
            matcher = () => true;
          }
        } else {
          const needle = pane.inlineFilterCase ? raw : raw.toLowerCase();
          matcher = (name) =>
            (pane.inlineFilterCase ? name : name.toLowerCase()).includes(needle);
        }
        list = list.filter((n) => (pane.inlineFilterInvert ? !matcher(n.name) : matcher(n.name)));
      }

      return sortNodes(list, pane.sortField, pane.sortDir, pane.foldersFirst);
    },
    [vfs]
  );

  const primaryEntries = useMemo(
    () => getPaneEntries(activeTab.primary),
    [getPaneEntries, activeTab.primary]
  );
  const secondaryEntries = useMemo(
    () => getPaneEntries(activeTab.secondary),
    [getPaneEntries, activeTab.secondary]
  );
  const activeEntries = activePane.id === 'primary' ? primaryEntries : secondaryEntries;

  const selectedNodes = useMemo(
    () => activePane.selectedPaths.map((p) => vfs[p]).filter((n): n is VfsNode => Boolean(n)),
    [activePane.selectedPaths, vfs]
  );

  const comparablePair = useMemo(() => {
    const files = selectedNodes.filter((n) => n.kind === 'file');
    return files.length === 2 ? ([files[0], files[1]] as [VfsNode, VfsNode]) : null;
  }, [selectedNodes]);

  const trashCount = useMemo(
    () => Object.values(vfs).filter((n) => n.parentPath === TRASH_PATH).length,
    [vfs]
  );

  // File Operations
  const createNewFolder = useCallback(
    (dirPath = activePane.path, explicitName?: string) => {
      const targetPath = explicitName
        ? normalizePath(explicitName)
        : getUniqueChildPath(vfs, dirPath, 'New Folder');
      const parts = targetPath.split('/').filter(Boolean);
      const name = parts[parts.length - 1] ?? 'New Folder';
      mutateVfs(`Create folder ${name}`, (prev) => ({
        ...prev,
        [targetPath]: {
          path: targetPath,
          name,
          parentPath: parentOf(targetPath),
          kind: 'directory',
          size: 4096,
          modified: Date.now(),
          mode: 0o755,
          owner: 'alex',
          group: 'alex',
          mimeType: 'inode/directory',
          tags: [],
        },
      }));
      updatePane(activePane.id, (p) => ({
        ...p,
        selectedPaths: [targetPath],
        lastSelectedPath: targetPath,
      }));
      if (!explicitName) setRenamingPath(targetPath);
      notify(`Created folder "${name}"`);
    },
    [activePane.path, activePane.id, vfs, mutateVfs, updatePane, notify]
  );

  const createNewFile = useCallback(
    (dirPath = activePane.path, explicitName?: string) => {
      const targetPath = explicitName
        ? normalizePath(explicitName)
        : getUniqueChildPath(vfs, dirPath, 'untitled.txt');
      const parts = targetPath.split('/').filter(Boolean);
      const name = parts[parts.length - 1] ?? 'untitled.txt';
      mutateVfs(`Create file ${name}`, (prev) => ({
        ...prev,
        [targetPath]: {
          path: targetPath,
          name,
          parentPath: parentOf(targetPath),
          kind: 'file',
          size: 0,
          modified: Date.now(),
          mode: 0o644,
          owner: 'alex',
          group: 'alex',
          mimeType: detectMimeType(name, 'file'),
          content: '',
          tags: [],
        },
      }));
      updatePane(activePane.id, (p) => ({
        ...p,
        selectedPaths: [targetPath],
        lastSelectedPath: targetPath,
      }));
      if (!explicitName) setRenamingPath(targetPath);
      notify(`Created file "${name}"`);
    },
    [activePane.path, activePane.id, vfs, mutateVfs, updatePane, notify]
  );

  const commitRename = useCallback(
    (oldPath: string, rawNewName: string) => {
      setRenamingPath(null);
      const trimmed = rawNewName.trim().replace(/\//g, '');
      const node = vfs[oldPath];
      if (!node || !trimmed || trimmed === node.name) return;
      const newPath = joinPath(node.parentPath ?? '/', trimmed);
      if (vfs[newPath]) {
        notify(`An item named "${trimmed}" already exists`);
        return;
      }
      mutateVfs(`Rename ${node.name} to ${trimmed}`, (prev) => {
        const next = remapSubtree(prev, oldPath, newPath, false);
        if (next[newPath]) {
          next[newPath] = {
            ...next[newPath],
            mimeType: detectMimeType(trimmed, next[newPath].kind),
          };
        }
        return next;
      });
      updatePane(activePane.id, (p) => ({
        ...p,
        selectedPaths: [newPath],
        lastSelectedPath: newPath,
      }));
      notify(`Renamed to "${trimmed}"`);
    },
    [vfs, mutateVfs, updatePane, activePane.id, notify]
  );

  const applyBatchRename = useCallback(
    (pairs: Array<{ oldPath: string; newName: string }>) => {
      mutateVfs(`Batch rename ${pairs.length} items`, (prev) => {
        let current = { ...prev };
        for (const pair of pairs) {
          const node = current[pair.oldPath];
          if (!node || !pair.newName || pair.newName === node.name) continue;
          const dest = joinPath(node.parentPath ?? '/', pair.newName);
          if (current[dest]) continue;
          current = remapSubtree(current, pair.oldPath, dest, false);
        }
        return current;
      });
      updatePane(activePane.id, (p) => ({ ...p, selectedPaths: [] }));
      notify(`Batch renamed ${pairs.length} items`);
    },
    [mutateVfs, updatePane, activePane.id, notify]
  );

  const movePathsToTrash = useCallback(
    (paths: string[], permanent = false) => {
      if (paths.length === 0) return;
      const deletingInTrash = paths.every((p) => p.startsWith(TRASH_PATH));
      const doPermanent = permanent || deletingInTrash;

      mutateVfs(
        doPermanent ? `Delete ${paths.length} item(s)` : `Move ${paths.length} item(s) to Trash`,
        (prev) => {
          let next = { ...prev };
          for (const srcPath of paths) {
            const node = next[srcPath];
            if (!node) continue;
            if (doPermanent) {
              const prefix = srcPath + '/';
              for (const k of Object.keys(next)) {
                if (k === srcPath || k.startsWith(prefix)) delete next[k];
              }
            } else {
              const dest = getUniqueChildPath(next, TRASH_PATH, node.name);
              next = remapSubtree(next, srcPath, dest, false);
              if (next[dest]) {
                next[dest] = {
                  ...next[dest],
                  trashMeta: {
                    originalPath: srcPath,
                    deletedAt: new Date().toISOString().slice(0, 19),
                  },
                };
              }
            }
          }
          return next;
        }
      );

      updatePane(activePane.id, (p) => ({
        ...p,
        selectedPaths: [],
        lastSelectedPath: null,
      }));
      notify(
        doPermanent
          ? `Permanently deleted ${paths.length} item(s)`
          : `Moved ${paths.length} item(s) to XDG Trash`
      );
    },
    [mutateVfs, updatePane, activePane.id, notify]
  );

  const restoreFromTrash = useCallback(
    (paths: string[]) => {
      const items = paths.map((p) => vfs[p]).filter((n): n is VfsNode => Boolean(n?.trashMeta));
      if (items.length === 0) return;
      mutateVfs(`Restore ${items.length} item(s) from Trash`, (prev) => {
        let next = { ...prev };
        for (const item of items) {
          const orig = item.trashMeta!.originalPath;
          const origDir = parentOf(orig);
          const targetDir = next[origDir] ? origDir : HOME_PATH;
          const dest = getUniqueChildPath(next, targetDir, item.name);
          next = remapSubtree(next, item.path, dest, false);
        }
        return next;
      });
      updatePane(activePane.id, (p) => ({ ...p, selectedPaths: [] }));
      notify(`Restored ${items.length} item(s) from XDG Trash`);
    },
    [vfs, mutateVfs, updatePane, activePane.id, notify]
  );

  const emptyTrash = useCallback(() => {
    const items = Object.values(vfs)
      .filter((n) => n.parentPath === TRASH_PATH)
      .map((n) => n.path);
    if (items.length === 0) return;
    movePathsToTrash(items, true);
  }, [vfs, movePathsToTrash]);

  const pasteIntoDir = useCallback(
    (destDir: string, overrideClip?: ClipboardState) => {
      const clip = overrideClip ?? clipboard;
      if (!clip || clip.paths.length === 0) return;
      mutateVfs(
        `${clip.mode === 'copy' ? 'Copy' : 'Move'} ${clip.paths.length} item(s)`,
        (prev) => {
          let next = { ...prev };
          for (const srcPath of clip.paths) {
            const node = next[srcPath];
            if (!node) continue;
            if (destDir === srcPath || destDir.startsWith(srcPath + '/')) continue;
            const destPath = getUniqueChildPath(next, destDir, node.name);
            next = remapSubtree(next, srcPath, destPath, clip.mode === 'copy');
          }
          return next;
        }
      );
      if (clip.mode === 'cut' && !overrideClip) setClipboard(null);
      notify(
        `${clip.mode === 'copy' ? 'Copied' : 'Moved'} ${clip.paths.length} item(s) to ${tabTitleForPath(destDir)}`
      );
    },
    [clipboard, mutateVfs, notify]
  );

  const duplicatePaths = useCallback(
    (paths: string[]) => {
      if (paths.length === 0) return;
      pasteIntoDir(activePane.path, { mode: 'copy', paths });
    },
    [activePane.path, pasteIntoDir]
  );

  const createSymlink = useCallback(
    (targetPaths: string[], destDir = activePane.path) => {
      if (targetPaths.length === 0) return;
      mutateVfs(`Create symlink`, (prev) => {
        const next = { ...prev };
        for (const src of targetPaths) {
          const node = next[src];
          if (!node) continue;
          const linkPath = getUniqueChildPath(next, destDir, `${node.name}-link`);
          const linkName = linkPath.split('/').pop() ?? `${node.name}-link`;
          next[linkPath] = {
            path: linkPath,
            name: linkName,
            parentPath: destDir,
            kind: 'symlink',
            symlinkTarget: node.path,
            size: node.path.length,
            modified: Date.now(),
            mode: 0o777,
            owner: 'alex',
            group: 'alex',
            mimeType: node.mimeType,
            tags: [],
          };
        }
        return next;
      });
      notify(`Created ${targetPaths.length} symbolic link(s)`);
    },
    [activePane.path, mutateVfs, notify]
  );

  const compressSelected = useCallback(
    (paths: string[]) => {
      if (paths.length === 0) return;
      const first = vfs[paths[0]];
      const archiveBase = paths.length === 1 && first ? `${first.name}.tar.zst` : 'archive.tar.zst';
      const targetPath = getUniqueChildPath(vfs, activePane.path, archiveBase);
      const name = targetPath.split('/').pop() ?? archiveBase;
      const estSize = Math.max(
        512,
        Math.round(paths.reduce((acc, p) => acc + (vfs[p]?.size ?? 1024), 0) * 0.42)
      );
      mutateVfs(`Compress ${name}`, (prev) => ({
        ...prev,
        [targetPath]: {
          path: targetPath,
          name,
          parentPath: activePane.path,
          kind: 'file',
          size: estSize,
          modified: Date.now(),
          mode: 0o644,
          owner: 'alex',
          group: 'alex',
          mimeType: 'application/x-archive',
          content: `[Zstandard Archive containing ${paths.length} item(s): ${paths.map((p) => vfs[p]?.name).join(', ')}]`,
          tags: ['archive'],
        },
      }));
      notify(`Created archive "${name}"`);
    },
    [vfs, activePane.path, mutateVfs, notify]
  );

  const extractArchive = useCallback(
    (archivePath: string) => {
      const node = vfs[archivePath];
      if (!node) return;
      const folderBase = node.name.replace(/\.(tar\.zst|tar\.xz|tar\.gz|zip|tar)$/i, '') || 'extracted';
      const dirPath = getUniqueChildPath(vfs, activePane.path, folderBase);
      const dirName = dirPath.split('/').pop() ?? folderBase;
      const manifestPath = joinPath(dirPath, 'MANIFEST.txt');
      mutateVfs(`Extract ${node.name}`, (prev) => ({
        ...prev,
        [dirPath]: {
          path: dirPath,
          name: dirName,
          parentPath: activePane.path,
          kind: 'directory',
          size: 4096,
          modified: Date.now(),
          mode: 0o755,
          owner: 'alex',
          group: 'alex',
          mimeType: 'inode/directory',
          tags: [],
        },
        [manifestPath]: {
          path: manifestPath,
          name: 'MANIFEST.txt',
          parentPath: dirPath,
          kind: 'file',
          size: (node.content ?? '').length + 64,
          modified: Date.now(),
          mode: 0o644,
          owner: 'alex',
          group: 'alex',
          mimeType: 'text/plain',
          content: `Extracted from: ${node.path}\nDate: ${new Date().toISOString()}\n\n${node.content ?? ''}`,
          tags: [],
        },
      }));
      notify(`Extracted "${node.name}" into "${dirName}/"`);
    },
    [vfs, activePane.path, mutateVfs, notify]
  );

  const syncSplitPanes = useCallback(() => {
    if (!activeTab.splitView) return;
    const srcItems = Object.values(vfs).filter((n) => n.parentPath === activePane.path);
    const destNames = new Set(
      Object.values(vfs)
        .filter((n) => n.parentPath === inactivePane.path)
        .map((n) => n.name)
    );
    const missing = srcItems.filter((n) => !destNames.has(n.name)).map((n) => n.path);
    if (missing.length === 0) {
      notify('Panes are already synchronized');
      return;
    }
    pasteIntoDir(inactivePane.path, { mode: 'copy', paths: missing });
    notify(`Synced ${missing.length} missing item(s) to other pane`);
  }, [activeTab.splitView, vfs, activePane.path, inactivePane.path, pasteIntoDir, notify]);

  const toggleNodeTag = useCallback(
    (path: string, tagId: XdgTagId) => {
      mutateVfs(`Update tag on ${path}`, (prev) => {
        const node = prev[path];
        if (!node) return prev;
        const has = node.tags.includes(tagId);
        return {
          ...prev,
          [path]: {
            ...node,
            tags: has ? node.tags.filter((t) => t !== tagId) : [...node.tags, tagId],
          },
        };
      });
    },
    [mutateVfs]
  );

  const updateNodeMode = useCallback(
    (path: string, mode: number) => {
      mutateVfs(`chmod ${mode.toString(8)} ${path}`, (prev) => {
        const node = prev[path];
        if (!node) return prev;
        return { ...prev, [path]: { ...node, mode } };
      });
      notify(`Updated POSIX permissions to 0${mode.toString(8).padStart(3, '0')}`);
    },
    [mutateVfs, notify]
  );

  const saveFileContent = useCallback(
    (path: string, content: string) => {
      mutateVfs(`Edit ${path}`, (prev) => {
        const node = prev[path];
        if (!node) return prev;
        return {
          ...prev,
          [path]: {
            ...node,
            content,
            size: new TextEncoder().encode(content).length,
            modified: Date.now(),
          },
        };
      });
      notify('Saved file changes');
    },
    [mutateVfs, notify]
  );

  const togglePinPath = useCallback(
    (path: string) => {
      setPrefs((prev) => {
        const exists = prev.pinnedPaths.includes(path);
        notify(exists ? 'Unpinned from Quick Access' : 'Pinned to Quick Access');
        return {
          ...prev,
          pinnedPaths: exists
            ? prev.pinnedPaths.filter((p) => p !== path)
            : [...prev.pinnedPaths, path],
        };
      });
    },
    [notify]
  );

  const invertSelection = useCallback(() => {
    const selectedSet = new Set(activePane.selectedPaths);
    const next = activeEntries.filter((n) => !selectedSet.has(n.path)).map((n) => n.path);
    updatePane(activePane.id, (p) => ({
      ...p,
      selectedPaths: next,
      lastSelectedPath: next[next.length - 1] ?? null,
    }));
  }, [activePane.selectedPaths, activePane.id, activeEntries, updatePane]);

  const handleOpenNode = useCallback(
    (paneId: 'primary' | 'secondary', node: VfsNode) => {
      if (node.kind === 'directory') {
        navigatePane(paneId, node.path);
        return;
      }
      if (node.kind === 'symlink' && node.symlinkTarget) {
        const target = vfs[node.symlinkTarget];
        if (target?.kind === 'directory') {
          navigatePane(paneId, target.path);
          return;
        }
      }
      setShowInspector(true);
      updatePane(paneId, (p) => ({
        ...p,
        selectedPaths: [node.path],
        lastSelectedPath: node.path,
      }));
      notify(`Opened "${node.name}" in preview inspector`);
    },
    [navigatePane, vfs, updatePane, notify]
  );

  const handleSort = useCallback(
    (paneId: 'primary' | 'secondary', field: SortField) => {
      updatePane(paneId, (p) => ({
        ...p,
        sortField: field,
        sortDir: p.sortField === field && p.sortDir === 'asc' ? 'desc' : 'asc',
      }));
    },
    [updatePane]
  );

  const openNewTab = useCallback((path = HOME_PATH) => {
    const t = createTab(path);
    setTabs((prev) => [...prev, t]);
    setActiveTabId(t.id);
  }, []);

  const closeTab = useCallback(
    (tabId: string) => {
      setTabs((prev) => {
        if (prev.length <= 1) return prev;
        const victim = prev.find((t) => t.id === tabId);
        if (victim?.locked) {
          notify('Tab is locked — unlock to close');
          return prev;
        }
        const idx = prev.findIndex((t) => t.id === tabId);
        const filtered = prev.filter((t) => t.id !== tabId);
        if (victim) setClosedTabs((c) => [...c.slice(-10), victim]);
        if (tabId === activeTabId) {
          setActiveTabId(filtered[Math.max(0, idx - 1)].id);
        }
        return filtered;
      });
    },
    [activeTabId, notify]
  );

  const reopenClosedTab = useCallback(() => {
    setClosedTabs((prev) => {
      if (prev.length === 0) return prev;
      const restored = prev[prev.length - 1];
      setTabs((t) => [...t, restored]);
      setActiveTabId(restored.id);
      return prev.slice(0, -1);
    });
  }, []);

  const reorderTabs = useCallback((fromId: string, toId: string) => {
    if (fromId === toId) return;
    setTabs((prev) => {
      const fromIdx = prev.findIndex((t) => t.id === fromId);
      const toIdx = prev.findIndex((t) => t.id === toId);
      if (fromIdx === -1 || toIdx === -1) return prev;
      const copy = [...prev];
      const [moved] = copy.splice(fromIdx, 1);
      copy.splice(toIdx, 0, moved);
      return copy;
    });
  }, []);

  const resizeColumn = useCallback((col: keyof ColumnWidths, deltaPx: number) => {
    setLayout((prev) => ({
      ...prev,
      columnWidths: {
        ...prev.columnWidths,
        [col]: Math.max(64, Math.min(540, prev.columnWidths[col] + deltaPx)),
      },
    }));
  }, []);

  // Global Keyboard Shortcuts (Full Windows File Explorer + KDE Dolphin Parity)
  useEffect(() => {
    const onKeyDown = (e: KeyboardEvent) => {
      const tag = (e.target as HTMLElement)?.tagName;
      const inInput = tag === 'INPUT' || tag === 'TEXTAREA' || tag === 'SELECT';

      if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 'k') {
        e.preventDefault();
        setShowCommandPalette((v) => !v);
        return;
      }
      if (e.key === 'F3') {
        e.preventDefault();
        updateActiveTab((t) => ({ ...t, splitView: !t.splitView }));
        return;
      }
      if (e.key === 'F4') {
        e.preventDefault();
        setShowTerminal((v) => !v);
        return;
      }
      if (e.key === 'F7') {
        e.preventDefault();
        setPrefs((p) => ({ ...p, showFoldersTree: !p.showFoldersTree }));
        return;
      }
      if (e.key === 'F11') {
        e.preventDefault();
        setShowInspector((v) => !v);
        return;
      }
      if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 'l') {
        e.preventDefault();
        setFocusPathTrigger((n) => n + 1);
        return;
      }
      if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 'f') {
        e.preventDefault();
        setFocusSearchTrigger((n) => n + 1);
        return;
      }
      if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 'i') {
        e.preventDefault();
        updatePane(activePane.id, (p) => ({ ...p, inlineFilterOpen: !p.inlineFilterOpen }));
        return;
      }
      if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 'h' && !inInput) {
        e.preventDefault();
        updatePane(activePane.id, (p) => ({ ...p, showHidden: !p.showHidden }));
        return;
      }
      if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 't') {
        e.preventDefault();
        if (e.shiftKey) reopenClosedTab();
        else openNewTab(activePane.path);
        return;
      }
      if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 'w' && !inInput) {
        e.preventDefault();
        closeTab(activeTab.id);
        return;
      }
      if ((e.ctrlKey || e.metaKey) && (e.key === '=' || e.key === '+')) {
        e.preventDefault();
        setLayout((l) => ({ ...l, zoomLevel: Math.min(1.6, +(l.zoomLevel + 0.1).toFixed(2)) }));
        return;
      }
      if ((e.ctrlKey || e.metaKey) && e.key === '-') {
        e.preventDefault();
        setLayout((l) => ({ ...l, zoomLevel: Math.max(0.8, +(l.zoomLevel - 0.1).toFixed(2)) }));
        return;
      }

      if (inInput) return;

      if (e.key === 'F2' && activePane.selectedPaths.length === 1) {
        e.preventDefault();
        setRenamingPath(activePane.selectedPaths[0]);
      } else if (e.key === 'F5' && activeTab.splitView && activePane.selectedPaths.length > 0) {
        e.preventDefault();
        pasteIntoDir(inactivePane.path, { mode: 'copy', paths: activePane.selectedPaths });
      } else if (e.key === 'F6' && activeTab.splitView && activePane.selectedPaths.length > 0) {
        e.preventDefault();
        pasteIntoDir(inactivePane.path, { mode: 'cut', paths: activePane.selectedPaths });
      } else if (e.key === 'Delete' && activePane.selectedPaths.length > 0) {
        e.preventDefault();
        movePathsToTrash(activePane.selectedPaths, e.shiftKey);
      } else if (e.altKey && e.key === 'Enter') {
        e.preventDefault();
        const target = activePane.selectedPaths[0] ?? activePane.path;
        setPropertiesNodePath(target);
      } else if (e.altKey && e.key === 'ArrowLeft' && activePane.backStack.length > 0) {
        e.preventDefault();
        const prev = activePane.backStack[activePane.backStack.length - 1];
        updatePane(activePane.id, (p) => ({
          ...p,
          path: prev,
          backStack: p.backStack.slice(0, -1),
          forwardStack: [...p.forwardStack, p.path],
          selectedPaths: [],
        }));
      } else if (e.altKey && e.key === 'ArrowRight' && activePane.forwardStack.length > 0) {
        e.preventDefault();
        const next = activePane.forwardStack[activePane.forwardStack.length - 1];
        updatePane(activePane.id, (p) => ({
          ...p,
          path: next,
          forwardStack: p.forwardStack.slice(0, -1),
          backStack: [...p.backStack, p.path],
          selectedPaths: [],
        }));
      } else if (e.altKey && e.key === 'ArrowUp' && activePane.path !== '/') {
        e.preventDefault();
        navigatePane(activePane.id, parentOf(activePane.path));
      } else if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 'a') {
        e.preventDefault();
        if (e.shiftKey) {
          invertSelection();
        } else {
          updatePane(activePane.id, (p) => ({
            ...p,
            selectedPaths: activeEntries.map((n) => n.path),
          }));
        }
      } else if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 's') {
        e.preventDefault();
        setShowPatternSelect(true);
      } else if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 'd' && activePane.selectedPaths.length > 0) {
        e.preventDefault();
        duplicatePaths(activePane.selectedPaths);
      } else if ((e.ctrlKey || e.metaKey) && e.shiftKey && e.key.toLowerCase() === 'c' && activePane.selectedPaths.length > 0) {
        e.preventDefault();
        navigator.clipboard?.writeText(activePane.selectedPaths.join('\n'));
        notify(`Copied ${activePane.selectedPaths.length} POSIX path(s)`);
      } else if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 'c' && activePane.selectedPaths.length > 0) {
        e.preventDefault();
        setClipboard({ mode: 'copy', paths: activePane.selectedPaths });
        notify(`Copied ${activePane.selectedPaths.length} item(s)`);
      } else if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 'x' && activePane.selectedPaths.length > 0) {
        e.preventDefault();
        setClipboard({ mode: 'cut', paths: activePane.selectedPaths });
        notify(`Cut ${activePane.selectedPaths.length} item(s)`);
      } else if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 'v' && clipboard) {
        e.preventDefault();
        pasteIntoDir(activePane.path);
      } else if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 'y') {
        e.preventDefault();
        handleRedo();
      } else if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 'z') {
        e.preventDefault();
        if (e.shiftKey) handleRedo();
        else handleUndo();
      } else if ((e.ctrlKey || e.metaKey) && e.shiftKey && e.key.toLowerCase() === 'n') {
        e.preventDefault();
        createNewFolder();
      }
    };

    window.addEventListener('keydown', onKeyDown);
    return () => window.removeEventListener('keydown', onKeyDown);
  }, [
    activePane,
    inactivePane,
    activeTab,
    activeEntries,
    clipboard,
    updateActiveTab,
    updatePane,
    navigatePane,
    movePathsToTrash,
    pasteIntoDir,
    duplicatePaths,
    invertSelection,
    handleUndo,
    handleRedo,
    createNewFolder,
    openNewTab,
    closeTab,
    reopenClosedTab,
    notify,
  ]);

  const handleContextAction = (action: string, payload?: string) => {
    const targetPath = contextMenu?.targetPath ?? null;
    const targetNode = targetPath ? vfs[targetPath] ?? null : null;
    const sel =
      activePane.selectedPaths.length > 0
        ? activePane.selectedPaths
        : targetPath
        ? [targetPath]
        : [];

    switch (action) {
      case 'open':
        if (targetNode) handleOpenNode(activePane.id, targetNode);
        break;
      case 'open-new-tab':
        if (targetNode?.kind === 'directory') openNewTab(targetNode.path);
        break;
      case 'open-split':
        if (targetNode?.kind === 'directory') {
          updateActiveTab((t) => ({
            ...t,
            splitView: true,
            activePane: 'secondary',
            secondary: { ...t.secondary, path: targetNode.path, selectedPaths: [] },
          }));
        }
        break;
      case 'toggle-pin':
        if (targetNode?.kind === 'directory') togglePinPath(targetNode.path);
        break;
      case 'cut':
        setClipboard({ mode: 'cut', paths: sel });
        notify(`Cut ${sel.length} item(s)`);
        break;
      case 'copy':
        setClipboard({ mode: 'copy', paths: sel });
        notify(`Copied ${sel.length} item(s)`);
        break;
      case 'duplicate':
        duplicatePaths(sel);
        break;
      case 'copy-path':
        if (sel.length > 0) {
          navigator.clipboard?.writeText(sel.join('\n'));
          notify(`Copied POSIX path`);
        }
        break;
      case 'copy-other-pane':
        pasteIntoDir(inactivePane.path, { mode: 'copy', paths: sel });
        break;
      case 'move-other-pane':
        pasteIntoDir(inactivePane.path, { mode: 'cut', paths: sel });
        break;
      case 'paste':
        pasteIntoDir(activePane.path);
        break;
      case 'paste-symlink':
        if (clipboard) createSymlink(clipboard.paths, activePane.path);
        break;
      case 'create-symlink':
        createSymlink(sel, activePane.path);
        break;
      case 'rename':
        if (targetPath) setRenamingPath(targetPath);
        break;
      case 'batch-rename':
        setShowBatchRename(true);
        break;
      case 'compare':
        if (comparablePair) setShowDiffModal(true);
        break;
      case 'compress':
        compressSelected(sel);
        break;
      case 'extract':
        if (targetPath) extractArchive(targetPath);
        break;
      case 'toggle-tag':
        if (targetPath && payload) toggleNodeTag(targetPath, payload as XdgTagId);
        break;
      case 'select-pattern':
        setShowPatternSelect(true);
        break;
      case 'invert-selection':
        invertSelection();
        break;
      case 'disk-usage':
        setShowDiskUsage(true);
        break;
      case 'trash':
        movePathsToTrash(sel, false);
        break;
      case 'restore':
        restoreFromTrash(sel);
        break;
      case 'properties':
        if (targetPath) setPropertiesNodePath(targetPath);
        break;
      case 'folder-properties':
        setPropertiesNodePath(activePane.path);
        break;
      case 'new-folder':
        createNewFolder();
        break;
      case 'new-file':
        createNewFile();
        break;
      case 'terminal':
        setShowTerminal(true);
        break;
    }
  };

  const toggleLightDark = () => {
    const next =
      theme.mode === 'dark'
        ? BUILTIN_THEMES.find((t) => t.id === 'waytzar-light')!
        : BUILTIN_THEMES.find((t) => t.id === 'waytzar-dark')!;
    setTheme(next);
    notify(`Switched theme to ${next.name}`);
  };

  const paletteCommands: PaletteCommand[] = useMemo(
    () => [
      { id: 'split', label: 'Toggle Dolphin Split View', category: 'View', shortcut: 'F3', run: () => updateActiveTab((t) => ({ ...t, splitView: !t.splitView })) },
      { id: 'sync', label: 'Synchronize Split Panes (Copy Missing)', category: 'Split View', run: syncSplitPanes },
      { id: 'term', label: 'Toggle Embedded Terminal Drawer', category: 'Panels', shortcut: 'F4', run: () => setShowTerminal((v) => !v) },
      { id: 'tree', label: 'Toggle Sidebar Folders Tree', category: 'Panels', shortcut: 'F7', run: () => setPrefs((p) => ({ ...p, showFoldersTree: !p.showFoldersTree })) },
      { id: 'insp', label: 'Toggle Information & Preview Inspector', category: 'Panels', shortcut: 'F11', run: () => setShowInspector((v) => !v) },
      { id: 'filter', label: 'Toggle Dolphin Inline Filter Bar', category: 'Filter', shortcut: 'Ctrl+I', run: () => updatePane(activePane.id, (p) => ({ ...p, inlineFilterOpen: !p.inlineFilterOpen })) },
      { id: 'pattern', label: 'Select Items Matching Glob Pattern', category: 'Selection', shortcut: 'Ctrl+S', run: () => setShowPatternSelect(true) },
      { id: 'invert', label: 'Invert Selection', category: 'Selection', shortcut: 'Ctrl+Shift+A', run: invertSelection },
      { id: 'disk', label: 'Analyze Folder Disk Usage (Filelight)', category: 'Tools', run: () => setShowDiskUsage(true) },
      { id: 'chk', label: 'Toggle Item Check Boxes', category: 'View', run: () => setPrefs((p) => ({ ...p, showCheckboxes: !p.showCheckboxes })) },
      { id: 'ext', label: 'Toggle File Name Extensions', category: 'View', run: () => setPrefs((p) => ({ ...p, showExtensions: !p.showExtensions })) },
      { id: 'single', label: 'Toggle Single-Click to Open', category: 'Behavior', run: () => setPrefs((p) => ({ ...p, singleClickOpen: !p.singleClickOpen })) },
      { id: 'newtab', label: 'Open New Tab', category: 'Tabs', shortcut: 'Ctrl+T', run: () => openNewTab(activePane.path) },
      { id: 'reopen', label: 'Reopen Last Closed Tab', category: 'Tabs', shortcut: 'Ctrl+Shift+T', run: reopenClosedTab },
      { id: 'locktab', label: activeTab.locked ? 'Unlock Active Tab' : 'Lock Active Tab', category: 'Tabs', run: () => updateActiveTab((t) => ({ ...t, locked: !t.locked })) },
      { id: 'theme', label: 'Open Custom TOML Theme Studio', category: 'Appearance', run: () => setShowThemeStudio(true) },
      { id: 'cpp', label: 'Inspect & Download C++20 Wayland Source', category: 'Source', run: () => setShowCppSource(true) },
      { id: 'reset-layout', label: 'Reset All Panel & Column Sizes', category: 'Layout', run: () => setLayout(DEFAULT_LAYOUT) },
      {
        id: 'reset-vfs',
        label: 'Reset Demo Linux Filesystem',
        category: 'System',
        run: () => {
          setVfs(createInitialVfs());
          setUndoStack([]);
          setRedoStack([]);
          notify('Reset demo filesystem to initial state');
        },
      },
    ],
    [
      activePane.id,
      activePane.path,
      activeTab.locked,
      invertSelection,
      openNewTab,
      reopenClosedTab,
      syncSplitPanes,
      updateActiveTab,
      updatePane,
      notify,
    ]
  );

  const selectedBytes = selectedNodes.reduce(
    (sum, n) => sum + (n.kind === 'directory' ? 0 : n.size),
    0
  );

  const ToolBtn = ({
    icon: Icon,
    label,
    title,
    active = false,
    disabled = false,
    onClick,
  }: {
    icon: React.FC<{ size?: number; className?: string }>;
    label?: string;
    title: string;
    active?: boolean;
    disabled?: boolean;
    onClick: (e: React.MouseEvent) => void;
  }) => (
    <button
      type="button"
      title={title}
      disabled={disabled}
      onClick={onClick}
      className="h-7 px-2 flex items-center gap-1.5 text-[12px] font-medium transition-colors cursor-pointer disabled:opacity-35 disabled:cursor-not-allowed whitespace-nowrap shrink-0"
      style={{
        borderRadius: 'var(--k-radius)',
        backgroundColor: active ? 'var(--k-accent-soft)' : 'transparent',
        color: active ? 'var(--k-accent)' : 'var(--k-text-secondary)',
      }}
      onMouseEnter={(e) => {
        if (!disabled && !active) e.currentTarget.style.backgroundColor = 'var(--k-hover)';
      }}
      onMouseLeave={(e) => {
        if (!active) e.currentTarget.style.backgroundColor = 'transparent';
      }}
    >
      <Icon size={14} className="shrink-0" />
      {label && <span>{label}</span>}
    </button>
  );

  return (
    <div
      className="h-screen w-screen flex flex-col overflow-hidden"
      style={{
        backgroundColor: 'var(--k-window)',
        color: 'var(--k-text)',
      }}
    >
      {/* 1. Windows File Explorer + KDE Dolphin Unified Command Bar */}
      <div
        className="h-11 px-2.5 flex items-center justify-between gap-2 border-b shrink-0 relative z-30"
        style={{
          backgroundColor: 'var(--k-toolbar)',
          borderColor: 'var(--k-border)',
        }}
      >
        <div className="flex items-center gap-0.5 overflow-x-auto no-scrollbar">
          <ToolBtn
            icon={FolderPlus}
            label="New Folder"
            title="New Folder (Ctrl+Shift+N)"
            onClick={() => createNewFolder()}
          />
          <ToolBtn
            icon={FilePlus}
            title="New Empty File"
            onClick={() => createNewFile()}
          />

          <div className="h-4 w-px mx-1 shrink-0" style={{ backgroundColor: 'var(--k-border)' }} />

          <ToolBtn
            icon={Scissors}
            title="Cut (Ctrl+X)"
            disabled={activePane.selectedPaths.length === 0}
            onClick={() => {
              setClipboard({ mode: 'cut', paths: activePane.selectedPaths });
              notify(`Cut ${activePane.selectedPaths.length} item(s)`);
            }}
          />
          <ToolBtn
            icon={Copy}
            title="Copy (Ctrl+C)"
            disabled={activePane.selectedPaths.length === 0}
            onClick={() => {
              setClipboard({ mode: 'copy', paths: activePane.selectedPaths });
              notify(`Copied ${activePane.selectedPaths.length} item(s)`);
            }}
          />
          <ToolBtn
            icon={Clipboard}
            title="Paste (Ctrl+V)"
            disabled={!clipboard}
            onClick={() => pasteIntoDir(activePane.path)}
          />
          <ToolBtn
            icon={CopyPlus}
            title="Duplicate (Ctrl+D)"
            disabled={activePane.selectedPaths.length === 0}
            onClick={() => duplicatePaths(activePane.selectedPaths)}
          />
          <ToolBtn
            icon={Pencil}
            title="Rename (F2)"
            disabled={activePane.selectedPaths.length !== 1}
            onClick={() => setRenamingPath(activePane.selectedPaths[0])}
          />
          <ToolBtn
            icon={SlidersHorizontal}
            title="Dolphin Batch Rename (select 2+ items)"
            disabled={activePane.selectedPaths.length < 2}
            onClick={() => setShowBatchRename(true)}
          />
          <ToolBtn
            icon={FileDiff}
            title="Compare / Diff 2 Selected Files"
            disabled={!comparablePair}
            onClick={() => setShowDiffModal(true)}
          />
          <ToolBtn
            icon={Trash2}
            title="Move to XDG Trash (Del)"
            disabled={activePane.selectedPaths.length === 0}
            onClick={() => movePathsToTrash(activePane.selectedPaths, false)}
          />

          <div className="h-4 w-px mx-1 shrink-0" style={{ backgroundColor: 'var(--k-border)' }} />

          <ToolBtn
            icon={Undo2}
            title={
              undoStack.length > 0
                ? `Undo ${undoStack[undoStack.length - 1].label} (Ctrl+Z)`
                : 'Undo (Ctrl+Z)'
            }
            disabled={undoStack.length === 0}
            onClick={handleUndo}
          />
          <ToolBtn
            icon={Redo2}
            title={
              redoStack.length > 0
                ? `Redo ${redoStack[redoStack.length - 1].label} (Ctrl+Y)`
                : 'Redo (Ctrl+Y)'
            }
            disabled={redoStack.length === 0}
            onClick={handleRedo}
          />
        </div>

        {/* Right group: Group By + Options Menu + View Modes + Dolphin Toggles */}
        <div className="flex items-center gap-1 shrink-0">
          {/* Group By Dropdown */}
          <div className="relative">
            <button
              type="button"
              onClick={(e) => {
                e.stopPropagation();
                setOpenMenu((m) => (m === 'group' ? null : 'group'));
              }}
              className="h-7 px-2 flex items-center gap-1 text-[12px] font-medium transition-colors cursor-pointer whitespace-nowrap"
              style={{
                borderRadius: 'var(--k-radius)',
                backgroundColor: activePane.groupBy !== 'none' ? 'var(--k-accent-soft)' : 'transparent',
                color: activePane.groupBy !== 'none' ? 'var(--k-accent)' : 'var(--k-text-secondary)',
              }}
            >
              <Layers size={13} />
              <span>Group</span>
              <ChevronDown size={11} />
            </button>
            {openMenu === 'group' && (
              <div
                onClick={(e) => e.stopPropagation()}
                className="absolute right-0 mt-1 w-44 p-1.5 border shadow-xl z-50"
                style={{
                  backgroundColor: 'var(--k-elevated)',
                  borderColor: 'var(--k-border)',
                  borderRadius: 'calc(var(--k-radius) + 2px)',
                }}
              >
                {(
                  [
                    ['none', 'No Grouping'],
                    ['type', 'File Type'],
                    ['date', 'Date Modified'],
                    ['size', 'File Size'],
                    ['name', 'Name (A–Z)'],
                  ] as Array<[GroupByField, string]>
                ).map(([field, label]) => (
                  <button
                    key={field}
                    type="button"
                    onClick={() => {
                      updatePane(activePane.id, (p) => ({ ...p, groupBy: field }));
                      setOpenMenu(null);
                    }}
                    className="w-full px-2.5 py-1.5 flex items-center justify-between text-[12.5px] cursor-pointer"
                    style={{ borderRadius: '4px', color: 'var(--k-text)' }}
                    onMouseEnter={(e) => (e.currentTarget.style.backgroundColor = 'var(--k-hover)')}
                    onMouseLeave={(e) => (e.currentTarget.style.backgroundColor = 'transparent')}
                  >
                    <span>{label}</span>
                    {activePane.groupBy === field && <Check size={13} style={{ color: 'var(--k-accent)' }} />}
                  </button>
                ))}
              </div>
            )}
          </div>

          {/* Explorer & Dolphin Options Dropdown */}
          <div className="relative">
            <button
              type="button"
              onClick={(e) => {
                e.stopPropagation();
                setOpenMenu((m) => (m === 'options' ? null : 'options'));
              }}
              className="h-7 px-2 flex items-center gap-1 text-[12px] font-medium transition-colors cursor-pointer whitespace-nowrap"
              style={{
                borderRadius: 'var(--k-radius)',
                color: 'var(--k-text-secondary)',
              }}
            >
              <span>Options</span>
              <ChevronDown size={11} />
            </button>
            {openMenu === 'options' && (
              <div
                onClick={(e) => e.stopPropagation()}
                className="absolute right-0 mt-1 w-60 p-1.5 border shadow-xl z-50 text-[12.5px]"
                style={{
                  backgroundColor: 'var(--k-elevated)',
                  borderColor: 'var(--k-border)',
                  borderRadius: 'calc(var(--k-radius) + 2px)',
                }}
              >
                {[
                  {
                    label: 'Item Check Boxes',
                    checked: prefs.showCheckboxes,
                    onClick: () => setPrefs((p) => ({ ...p, showCheckboxes: !p.showCheckboxes })),
                  },
                  {
                    label: 'File Name Extensions',
                    checked: prefs.showExtensions,
                    onClick: () => setPrefs((p) => ({ ...p, showExtensions: !p.showExtensions })),
                  },
                  {
                    label: 'Folders First',
                    checked: activePane.foldersFirst,
                    onClick: () =>
                      updatePane(activePane.id, (p) => ({ ...p, foldersFirst: !p.foldersFirst })),
                  },
                  {
                    label: 'Single-Click to Open (Dolphin)',
                    checked: prefs.singleClickOpen,
                    onClick: () => setPrefs((p) => ({ ...p, singleClickOpen: !p.singleClickOpen })),
                  },
                  {
                    label: 'Lock Current Tab',
                    checked: Boolean(activeTab.locked),
                    onClick: () => updateActiveTab((t) => ({ ...t, locked: !t.locked })),
                  },
                ].map((opt) => (
                  <button
                    key={opt.label}
                    type="button"
                    onClick={opt.onClick}
                    className="w-full px-2.5 py-1.5 flex items-center justify-between cursor-pointer"
                    style={{ borderRadius: '4px', color: 'var(--k-text)' }}
                    onMouseEnter={(e) => (e.currentTarget.style.backgroundColor = 'var(--k-hover)')}
                    onMouseLeave={(e) => (e.currentTarget.style.backgroundColor = 'transparent')}
                  >
                    <span>{opt.label}</span>
                    {opt.checked && <Check size={13} style={{ color: 'var(--k-accent)' }} />}
                  </button>
                ))}

                <div className="my-1 border-t" style={{ borderColor: 'var(--k-border-subtle)' }} />

                <button
                  type="button"
                  onClick={() => {
                    setShowDiskUsage(true);
                    setOpenMenu(null);
                  }}
                  className="w-full px-2.5 py-1.5 flex items-center gap-2 cursor-pointer"
                  style={{ borderRadius: '4px', color: 'var(--k-text)' }}
                  onMouseEnter={(e) => (e.currentTarget.style.backgroundColor = 'var(--k-hover)')}
                  onMouseLeave={(e) => (e.currentTarget.style.backgroundColor = 'transparent')}
                >
                  <HardDrive size={13} style={{ color: 'var(--k-accent)' }} />
                  <span>Analyze Disk Usage</span>
                </button>
                {activeTab.splitView && (
                  <button
                    type="button"
                    onClick={() => {
                      syncSplitPanes();
                      setOpenMenu(null);
                    }}
                    className="w-full px-2.5 py-1.5 flex items-center gap-2 cursor-pointer"
                    style={{ borderRadius: '4px', color: 'var(--k-text)' }}
                    onMouseEnter={(e) => (e.currentTarget.style.backgroundColor = 'var(--k-hover)')}
                    onMouseLeave={(e) => (e.currentTarget.style.backgroundColor = 'transparent')}
                  >
                    <Columns2 size={13} style={{ color: 'var(--k-accent)' }} />
                    <span>Sync Split Panes</span>
                  </button>
                )}
                <button
                  type="button"
                  onClick={() => {
                    setShowThemeStudio(true);
                    setOpenMenu(null);
                  }}
                  className="w-full px-2.5 py-1.5 flex items-center gap-2 cursor-pointer"
                  style={{ borderRadius: '4px', color: 'var(--k-text)' }}
                  onMouseEnter={(e) => (e.currentTarget.style.backgroundColor = 'var(--k-hover)')}
                  onMouseLeave={(e) => (e.currentTarget.style.backgroundColor = 'transparent')}
                >
                  <Palette size={13} style={{ color: 'var(--k-accent)' }} />
                  <span>Themes & Custom TOML</span>
                </button>
                <button
                  type="button"
                  onClick={() => {
                    const blob = buildCppProjectZipBlob({
                      filename: `${theme.id}.toml`,
                      content: themeToToml(theme),
                    });
                    triggerDownloadBlob(blob, 'waytzar-fedora.zip');
                    setOpenMenu(null);
                    notify('Downloaded waytzar-fedora.zip — unzip and run ./install.sh');
                  }}
                  className="w-full px-2.5 py-1.5 flex items-center gap-2 cursor-pointer"
                  style={{ borderRadius: '4px', color: 'var(--k-text)' }}
                  onMouseEnter={(e) => (e.currentTarget.style.backgroundColor = 'var(--k-hover)')}
                  onMouseLeave={(e) => (e.currentTarget.style.backgroundColor = 'transparent')}
                >
                  <Download size={13} style={{ color: 'var(--k-accent)' }} />
                  <span>Download Fedora .zip</span>
                </button>
                <button
                  type="button"
                  onClick={() => {
                    setShowCppSource(true);
                    setOpenMenu(null);
                  }}
                  className="w-full px-2.5 py-1.5 flex items-center gap-2 cursor-pointer"
                  style={{ borderRadius: '4px', color: 'var(--k-text)' }}
                  onMouseEnter={(e) => (e.currentTarget.style.backgroundColor = 'var(--k-hover)')}
                  onMouseLeave={(e) => (e.currentTarget.style.backgroundColor = 'transparent')}
                >
                  <Code2 size={13} style={{ color: 'var(--k-accent)' }} />
                  <span>C++20 Wayland Source</span>
                </button>
                <button
                  type="button"
                  onClick={() => {
                    setLayout(DEFAULT_LAYOUT);
                    setOpenMenu(null);
                    notify('Reset all panel & column sizes');
                  }}
                  className="w-full px-2.5 py-1.5 flex items-center gap-2 cursor-pointer"
                  style={{ borderRadius: '4px', color: 'var(--k-text-secondary)' }}
                  onMouseEnter={(e) => (e.currentTarget.style.backgroundColor = 'var(--k-hover)')}
                  onMouseLeave={(e) => (e.currentTarget.style.backgroundColor = 'transparent')}
                >
                  <Unlock size={13} />
                  <span>Reset Panel & Column Sizes</span>
                </button>
              </div>
            )}
          </div>

          {/* View Mode Segmented Switch */}
          <div
            className="flex items-center p-0.5 border"
            style={{
              backgroundColor: 'var(--k-window)',
              borderColor: 'var(--k-border)',
              borderRadius: 'var(--k-radius)',
            }}
          >
            {(
              [
                ['details', 'Details view', List],
                ['icons', 'Icons view', Grid2x2],
                ['compact', 'Compact view', LayoutList],
                ['tiles', 'Tiles view', LayoutGrid],
              ] as Array<[ViewMode, string, React.FC<{ size?: number }>]>
            ).map(([mode, title, Icon]) => {
              const active = activePane.viewMode === mode;
              return (
                <button
                  key={mode}
                  type="button"
                  title={title}
                  onClick={() => updatePane(activePane.id, (p) => ({ ...p, viewMode: mode }))}
                  className="h-6 w-7 flex items-center justify-center transition-colors cursor-pointer"
                  style={{
                    borderRadius: '4px',
                    backgroundColor: active ? 'var(--k-elevated)' : 'transparent',
                    color: active ? 'var(--k-accent)' : 'var(--k-text-muted)',
                  }}
                >
                  <Icon size={13} />
                </button>
              );
            })}
          </div>

          <div className="h-4 w-px mx-1 shrink-0" style={{ backgroundColor: 'var(--k-border)' }} />

          <ToolBtn
            icon={Filter}
            title="Dolphin Inline Filter Bar (Ctrl+I)"
            active={activePane.inlineFilterOpen}
            onClick={() =>
              updatePane(activePane.id, (p) => ({ ...p, inlineFilterOpen: !p.inlineFilterOpen }))
            }
          />
          <ToolBtn
            icon={activePane.showHidden ? Eye : EyeOff}
            title="Toggle Hidden Dotfiles (Ctrl+H)"
            active={activePane.showHidden}
            onClick={() =>
              updatePane(activePane.id, (p) => ({ ...p, showHidden: !p.showHidden }))
            }
          />
          <ToolBtn
            icon={Columns2}
            label="Split"
            title="Dolphin Split View (F3)"
            active={activeTab.splitView}
            onClick={() => updateActiveTab((t) => ({ ...t, splitView: !t.splitView }))}
          />
          <ToolBtn
            icon={Terminal}
            label="Terminal"
            title="Embedded Terminal Drawer (F4)"
            active={showTerminal}
            onClick={() => setShowTerminal((v) => !v)}
          />
          <ToolBtn
            icon={PanelRight}
            label="Inspector"
            title="Information & Preview Panel (F11)"
            active={showInspector}
            onClick={() => setShowInspector((v) => !v)}
          />
        </div>
      </div>

      {/* 3. Navigation, Breadcrumbs / POSIX Path Bar & Recursive Filter */}
      <BreadcrumbBar
        path={activePane.path}
        canBack={activePane.backStack.length > 0}
        canForward={activePane.forwardStack.length > 0}
        canUp={activePane.path !== '/'}
        filterQuery={activePane.filterQuery}
        searchRecursive={activePane.searchRecursive}
        focusPathTrigger={focusPathTrigger}
        focusSearchTrigger={focusSearchTrigger}
        onBack={() => {
          if (activePane.backStack.length === 0) return;
          const prev = activePane.backStack[activePane.backStack.length - 1];
          updatePane(activePane.id, (p) => ({
            ...p,
            path: prev,
            activeTagFilter: null,
            backStack: p.backStack.slice(0, -1),
            forwardStack: [...p.forwardStack, p.path],
            selectedPaths: [],
          }));
        }}
        onForward={() => {
          if (activePane.forwardStack.length === 0) return;
          const next = activePane.forwardStack[activePane.forwardStack.length - 1];
          updatePane(activePane.id, (p) => ({
            ...p,
            path: next,
            activeTagFilter: null,
            forwardStack: p.forwardStack.slice(0, -1),
            backStack: [...p.backStack, p.path],
            selectedPaths: [],
          }));
        }}
        onUp={() => navigatePane(activePane.id, parentOf(activePane.path))}
        onRefresh={() => notify(`Refreshed ${activePane.path}`)}
        onNavigate={(target) => navigatePane(activePane.id, target)}
        onFilterChange={(q) => updatePane(activePane.id, (p) => ({ ...p, filterQuery: q }))}
        onToggleRecursive={() =>
          updatePane(activePane.id, (p) => ({ ...p, searchRecursive: !p.searchRecursive }))
        }
      />

      {/* 4. Main Workspace with Drag-Resizable Panels Everywhere */}
      <main className="flex-1 min-h-0 flex overflow-hidden">
        <Sidebar
          width={layout.sidebarWidth}
          currentPath={activePane.path}
          activeTagFilter={activePane.activeTagFilter}
          trashCount={trashCount}
          mounts={mounts}
          vfs={vfs}
          pinnedPaths={prefs.pinnedPaths}
          showFoldersTree={prefs.showFoldersTree}
          tabs={tabs}
          activeTabId={activeTab.id}
          onSelectTab={setActiveTabId}
          onNewTab={() => openNewTab(activePane.path)}
          onCloseTab={closeTab}
          onToggleLockTab={(tabId) =>
            setTabs((prev) =>
              prev.map((t) => (t.id === tabId ? { ...t, locked: !t.locked } : t))
            )
          }
          onReorderTabs={reorderTabs}
          onToggleFoldersTree={() =>
            setPrefs((p) => ({ ...p, showFoldersTree: !p.showFoldersTree }))
          }
          onNavigate={(path) => navigatePane(activePane.id, path)}
          onSelectTag={(tag) =>
            updatePane(activePane.id, (p) => ({
              ...p,
              activeTagFilter: tag,
              selectedPaths: [],
            }))
          }
          onToggleMount={(mountId) => {
            setMounts((prev) =>
              prev.map((m) => (m.id === mountId ? { ...m, mounted: !m.mounted } : m))
            );
            const target = mounts.find((m) => m.id === mountId);
            if (target?.mounted && activePane.path.startsWith(target.mountPath)) {
              navigatePane(activePane.id, HOME_PATH);
            }
            if (target) {
              notify(`${target.mounted ? 'Unmounted' : 'Mounted'} ${target.label}`);
            }
          }}
          onUnpinPath={togglePinPath}
          onDropPaths={(srcPaths, destDir) =>
            pasteIntoDir(destDir, { mode: 'cut', paths: srcPaths })
          }
        />

        {/* Drag-Resizable Sidebar Divider */}
        <ResizeHandle
          direction="vertical"
          label="Resize Sidebar"
          onDragDelta={(delta) =>
            setLayout((l) => ({
              ...l,
              sidebarWidth: Math.max(164, Math.min(440, l.sidebarWidth + delta)),
            }))
          }
          onDoubleClick={() => setLayout((l) => ({ ...l, sidebarWidth: DEFAULT_LAYOUT.sidebarWidth }))}
        />

        {/* Center Column: Resizable Split Panes + Drag-Resizable Terminal Drawer */}
        <div className="flex-1 min-w-0 flex flex-col overflow-hidden">
          <div ref={panesContainerRef} className="flex-1 min-h-0 flex overflow-hidden">
            <FilePane
              pane={activeTab.primary}
              entries={primaryEntries}
              isActivePane={activePane.id === 'primary'}
              isSplitMode={activeTab.splitView}
              rowDensity={theme.rowDensity}
              columnWidths={layout.columnWidths}
              zoomLevel={layout.zoomLevel}
              showCheckboxes={prefs.showCheckboxes}
              showExtensions={prefs.showExtensions}
              singleClickOpen={prefs.singleClickOpen}
              renamingPath={activePane.id === 'primary' ? renamingPath : null}
              cutPaths={clipboard?.mode === 'cut' ? clipboard.paths : []}
              style={
                activeTab.splitView
                  ? { width: `${layout.splitRatio * 100}%`, flexShrink: 0 }
                  : { flex: 1 }
              }
              onActivatePane={() => updateActiveTab((t) => ({ ...t, activePane: 'primary' }))}
              onSelect={(paths, last) =>
                updatePane('primary', (p) => ({
                  ...p,
                  selectedPaths: paths,
                  lastSelectedPath: last,
                }))
              }
              onOpenNode={(n) => handleOpenNode('primary', n)}
              onSort={(f) => handleSort('primary', f)}
              onResizeColumn={resizeColumn}
              onResetColumnWidths={() =>
                setLayout((l) => ({ ...l, columnWidths: DEFAULT_COLUMNS }))
              }
              onContextMenu={(e, targetPath) =>
                setContextMenu({ x: e.clientX, y: e.clientY, targetPath, paneId: 'primary' })
              }
              onCommitRename={commitRename}
              onCancelRename={() => setRenamingPath(null)}
              onDropPaths={(srcPaths, destDir) =>
                pasteIntoDir(destDir, { mode: 'cut', paths: srcPaths })
              }
              onCreateFolder={() => createNewFolder(activeTab.primary.path)}
              onRestoreSelected={() => restoreFromTrash(activeTab.primary.selectedPaths)}
              onEmptyTrash={emptyTrash}
              onClearTagFilter={() =>
                updatePane('primary', (p) => ({ ...p, activeTagFilter: null }))
              }
              onClearSearch={() => updatePane('primary', (p) => ({ ...p, filterQuery: '' }))}
              onUpdateInlineFilter={(patch) => updatePane('primary', (p) => ({ ...p, ...patch }))}
            />

            {activeTab.splitView && (
              <>
                <ResizeHandle
                  direction="vertical"
                  label="Resize Split Panes"
                  onDragDelta={(delta) => {
                    const totalW = panesContainerRef.current?.clientWidth || 800;
                    setLayout((l) => ({
                      ...l,
                      splitRatio: Math.max(0.2, Math.min(0.8, l.splitRatio + delta / totalW)),
                    }));
                  }}
                  onDoubleClick={() => setLayout((l) => ({ ...l, splitRatio: 0.5 }))}
                />

                <FilePane
                  pane={activeTab.secondary}
                  entries={secondaryEntries}
                  isActivePane={activePane.id === 'secondary'}
                  isSplitMode
                  rowDensity={theme.rowDensity}
                  columnWidths={layout.columnWidths}
                  zoomLevel={layout.zoomLevel}
                  showCheckboxes={prefs.showCheckboxes}
                  showExtensions={prefs.showExtensions}
                  singleClickOpen={prefs.singleClickOpen}
                  renamingPath={activePane.id === 'secondary' ? renamingPath : null}
                  cutPaths={clipboard?.mode === 'cut' ? clipboard.paths : []}
                  style={{ flex: 1 }}
                  onActivatePane={() => updateActiveTab((t) => ({ ...t, activePane: 'secondary' }))}
                  onSelect={(paths, last) =>
                    updatePane('secondary', (p) => ({
                      ...p,
                      selectedPaths: paths,
                      lastSelectedPath: last,
                    }))
                  }
                  onOpenNode={(n) => handleOpenNode('secondary', n)}
                  onSort={(f) => handleSort('secondary', f)}
                  onResizeColumn={resizeColumn}
                  onResetColumnWidths={() =>
                    setLayout((l) => ({ ...l, columnWidths: DEFAULT_COLUMNS }))
                  }
                  onContextMenu={(e, targetPath) =>
                    setContextMenu({ x: e.clientX, y: e.clientY, targetPath, paneId: 'secondary' })
                  }
                  onCommitRename={commitRename}
                  onCancelRename={() => setRenamingPath(null)}
                  onDropPaths={(srcPaths, destDir) =>
                    pasteIntoDir(destDir, { mode: 'cut', paths: srcPaths })
                  }
                  onCreateFolder={() => createNewFolder(activeTab.secondary.path)}
                  onRestoreSelected={() => restoreFromTrash(activeTab.secondary.selectedPaths)}
                  onEmptyTrash={emptyTrash}
                  onClearTagFilter={() =>
                    updatePane('secondary', (p) => ({ ...p, activeTagFilter: null }))
                  }
                  onClearSearch={() => updatePane('secondary', (p) => ({ ...p, filterQuery: '' }))}
                  onUpdateInlineFilter={(patch) =>
                    updatePane('secondary', (p) => ({ ...p, ...patch }))
                  }
                />
              </>
            )}
          </div>

          {showTerminal && (
            <>
              <ResizeHandle
                direction="horizontal"
                label="Resize Terminal Drawer"
                onDragDelta={(delta) =>
                  setLayout((l) => ({
                    ...l,
                    terminalHeight: Math.max(120, Math.min(480, l.terminalHeight - delta)),
                  }))
                }
                onDoubleClick={() =>
                  setLayout((l) => ({ ...l, terminalHeight: DEFAULT_LAYOUT.terminalHeight }))
                }
              />
              <TerminalDrawer
                height={layout.terminalHeight}
                cwd={activePane.path}
                vfs={vfs}
                onNavigate={(dest) => navigatePane(activePane.id, dest)}
                onCreateDir={(fullPath) => createNewFolder(parentOf(fullPath), fullPath)}
                onCreateFile={(fullPath) => createNewFile(parentOf(fullPath), fullPath)}
                onDeletePath={(fullPath) => movePathsToTrash([fullPath], false)}
                onChmod={updateNodeMode}
                onClose={() => setShowTerminal(false)}
              />
            </>
          )}
        </div>

        {/* Drag-Resizable Inspector Panel */}
        {showInspector && (
          <>
            <ResizeHandle
              direction="vertical"
              label="Resize Inspector Panel"
              onDragDelta={(delta) =>
                setLayout((l) => ({
                  ...l,
                  inspectorWidth: Math.max(210, Math.min(520, l.inspectorWidth - delta)),
                }))
              }
              onDoubleClick={() =>
                setLayout((l) => ({ ...l, inspectorWidth: DEFAULT_LAYOUT.inspectorWidth }))
              }
            />
            <InspectorPanel
              width={layout.inspectorWidth}
              selectedNodes={selectedNodes}
              currentDirNode={vfs[activePane.path] ?? null}
              vfs={vfs}
              onToggleTag={toggleNodeTag}
              onOpenProperties={(node) => setPropertiesNodePath(node.path)}
              onSaveFileContent={saveFileContent}
            />
          </>
        )}
      </main>

      {/* 5. Quiet Desktop Status Bar + Dolphin Zoom Slider */}
      <footer
        className="h-7 px-3 flex items-center justify-between gap-4 text-[11.5px] border-t shrink-0 select-none"
        style={{
          backgroundColor: 'var(--k-toolbar)',
          borderColor: 'var(--k-border)',
          color: 'var(--k-text-muted)',
        }}
      >
        <div className="flex items-center gap-2 font-mono-tabular truncate">
          <span>{activeEntries.length} items</span>
          {selectedNodes.length > 0 && (
            <>
              <span aria-hidden="true">·</span>
              <span style={{ color: 'var(--k-text-secondary)' }}>
                {selectedNodes.length} selected
                {selectedBytes > 0 ? ` (${formatBytes(selectedBytes)})` : ''}
              </span>
            </>
          )}
          {statusNotice && (
            <>
              <span aria-hidden="true">·</span>
              <span style={{ color: 'var(--k-accent)' }}>{statusNotice}</span>
            </>
          )}
        </div>

        {/* Right: Quick Tools + Dolphin Interactive Icon/Row Zoom Slider */}
        <div className="flex items-center gap-2.5 shrink-0 text-[11px]">
          <button
            type="button"
            title="Command Palette (Ctrl+K)"
            onClick={() => setShowCommandPalette(true)}
            className="flex items-center gap-1 hover:opacity-100 opacity-80 transition-opacity cursor-pointer"
            style={{ color: 'var(--k-text-secondary)' }}
          >
            <Command size={11} />
            <span className="hidden sm:inline font-mono-tabular">Ctrl+K</span>
          </button>
          <span aria-hidden="true">·</span>
          <button
            type="button"
            title={`Switch to ${theme.mode === 'dark' ? 'Light' : 'Dark'} mode`}
            onClick={toggleLightDark}
            className="flex items-center gap-1 hover:opacity-100 opacity-80 transition-opacity cursor-pointer"
            style={{ color: 'var(--k-text-secondary)' }}
          >
            {theme.mode === 'dark' ? <Sun size={12} /> : <Moon size={12} />}
          </button>
          <button
            type="button"
            title="Theme Studio & Custom TOML"
            onClick={() => setShowThemeStudio(true)}
            className="flex items-center gap-1 hover:opacity-100 opacity-85 transition-opacity cursor-pointer whitespace-nowrap"
            style={{ color: 'var(--k-text-secondary)' }}
          >
            <Palette size={11} style={{ color: 'var(--k-accent)' }} />
            <span className="hidden md:inline font-mono-tabular">{theme.name}</span>
          </button>
          <span aria-hidden="true">·</span>
          <button
            type="button"
            title="Download waytzar-fedora.zip with install.sh for local Fedora build"
            onClick={() => {
              const blob = buildCppProjectZipBlob({
                filename: `${theme.id}.toml`,
                content: themeToToml(theme),
              });
              triggerDownloadBlob(blob, 'waytzar-fedora.zip');
              notify('Downloaded waytzar-fedora.zip — unzip and run ./install.sh');
            }}
            className="flex items-center gap-1 hover:opacity-100 opacity-90 transition-opacity cursor-pointer whitespace-nowrap font-medium"
            style={{ color: 'var(--k-accent)' }}
          >
            <Download size={11} />
            <span>Fedora .zip</span>
          </button>
          <span aria-hidden="true">·</span>
          <button
            type="button"
            title="Inspect & Download Native C++20 Wayland Source"
            onClick={() => setShowCppSource(true)}
            className="flex items-center gap-1 hover:opacity-100 opacity-90 transition-opacity cursor-pointer whitespace-nowrap font-medium"
            style={{ color: 'var(--k-text-secondary)' }}
          >
            <Code2 size={11} />
            <span>C++20</span>
          </button>
          <span aria-hidden="true">·</span>
          <div className="flex items-center gap-1.5" title="Zoom scale (Ctrl+ / Ctrl-)">
            <button
              type="button"
              onClick={() =>
                setLayout((l) => ({ ...l, zoomLevel: Math.max(0.8, +(l.zoomLevel - 0.1).toFixed(2)) }))
              }
              className="p-0.5 cursor-pointer hover:opacity-100 opacity-70"
            >
              <ZoomOut size={12} />
            </button>
            <input
              type="range"
              aria-label="Icon and row zoom scale"
              min={80}
              max={160}
              step={5}
              value={Math.round(layout.zoomLevel * 100)}
              onChange={(e) =>
                setLayout((l) => ({ ...l, zoomLevel: Number(e.target.value) / 100 }))
              }
              className="w-20 h-1 accent-[var(--k-accent)] cursor-pointer"
            />
            <button
              type="button"
              onClick={() =>
                setLayout((l) => ({ ...l, zoomLevel: Math.min(1.6, +(l.zoomLevel + 0.1).toFixed(2)) }))
              }
              className="p-0.5 cursor-pointer hover:opacity-100 opacity-70"
            >
              <ZoomIn size={12} />
            </button>
            <span className="w-8 text-right font-mono-tabular">
              {Math.round(layout.zoomLevel * 100)}%
            </span>
          </div>
        </div>
      </footer>

      {/* Context Menu & Dialogs */}
      {contextMenu && (
        <ContextMenu
          menu={contextMenu}
          targetNode={contextMenu.targetPath ? vfs[contextMenu.targetPath] ?? null : null}
          selectedCount={activePane.selectedPaths.length}
          canCompareTwo={Boolean(comparablePair)}
          hasClipboard={Boolean(clipboard)}
          isSplitView={activeTab.splitView}
          isPinned={Boolean(
            contextMenu.targetPath && prefs.pinnedPaths.includes(contextMenu.targetPath)
          )}
          onClose={() => setContextMenu(null)}
          onAction={handleContextAction}
        />
      )}

      {propertiesNodePath && vfs[propertiesNodePath] && (
        <PropertiesModal
          node={vfs[propertiesNodePath]}
          onClose={() => setPropertiesNodePath(null)}
          onUpdateMode={updateNodeMode}
          onRename={commitRename}
        />
      )}

      {showBatchRename && selectedNodes.length > 1 && (
        <BatchRenameModal
          nodes={selectedNodes}
          onClose={() => setShowBatchRename(false)}
          onApply={applyBatchRename}
        />
      )}

      {showDiffModal && comparablePair && (
        <DiffModal
          leftNode={comparablePair[0]}
          rightNode={comparablePair[1]}
          onClose={() => setShowDiffModal(false)}
        />
      )}

      {showDiskUsage && (
        <DiskUsageModal
          dirPath={activePane.path}
          vfs={vfs}
          onNavigate={(dest) => navigatePane(activePane.id, dest)}
          onClose={() => setShowDiskUsage(false)}
        />
      )}

      {showPatternSelect && (
        <PatternSelectModal
          entries={activeEntries}
          onApply={(matched, mode) => {
            updatePane(activePane.id, (p) => {
              if (mode === 'select') {
                return { ...p, selectedPaths: Array.from(new Set([...p.selectedPaths, ...matched])) };
              }
              const drop = new Set(matched);
              return { ...p, selectedPaths: p.selectedPaths.filter((x) => !drop.has(x)) };
            });
            notify(`${mode === 'select' ? 'Selected' : 'Deselected'} ${matched.length} matching item(s)`);
          }}
          onClose={() => setShowPatternSelect(false)}
        />
      )}

      {showCommandPalette && (
        <CommandPaletteModal
          commands={paletteCommands}
          onClose={() => setShowCommandPalette(false)}
        />
      )}

      {showThemeStudio && (
        <ThemeStudioModal
          theme={theme}
          onChangeTheme={setTheme}
          onClose={() => setShowThemeStudio(false)}
        />
      )}

      {showCppSource && (
        <CppSourceModal
          activeTheme={theme}
          onClose={() => setShowCppSource(false)}
        />
      )}
    </div>
  );
}

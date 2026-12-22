import React, { useState } from 'react';
import {
  ChevronDown,
  ChevronRight,
  Code2,
  Download,
  FileText,
  Film,
  Folder,
  FolderOpen,
  FolderTree,
  HardDrive,
  Home,
  Image,
  Lock,
  Monitor,
  Music,
  Network,
  Pin,
  PinOff,
  Plus,
  Power,
  Tag,
  Trash2,
  Usb,
  X,
} from 'lucide-react';
import { XDG_TAGS } from '../data/initialVfs';
import { MountDevice, TabState, VfsNode, XdgTagId } from '../types/waytzar';
import { HOME_PATH, TRASH_PATH } from '../utils/vfsOps';

interface SidebarProps {
  width: number;
  currentPath: string;
  activeTagFilter: XdgTagId | null;
  trashCount: number;
  mounts: MountDevice[];
  vfs: Record<string, VfsNode>;
  pinnedPaths: string[];
  showFoldersTree: boolean;
  tabs: TabState[];
  activeTabId: string;
  onSelectTab: (tabId: string) => void;
  onNewTab: () => void;
  onCloseTab: (tabId: string) => void;
  onToggleLockTab: (tabId: string) => void;
  onReorderTabs: (fromId: string, toId: string) => void;
  onToggleFoldersTree: () => void;
  onNavigate: (path: string) => void;
  onSelectTag: (tag: XdgTagId | null) => void;
  onToggleMount: (mountId: string) => void;
  onUnpinPath: (path: string) => void;
  onDropPaths: (sourcePaths: string[], targetDirPath: string) => void;
}

function tabLabelForPath(path: string): string {
  if (path === '/') return '/';
  if (path === HOME_PATH) return 'Home';
  if (path === TRASH_PATH) return 'Trash';
  const parts = path.split('/').filter(Boolean);
  return parts[parts.length - 1] ?? '/';
}

const PLACES = [
  { label: 'Home', path: HOME_PATH, icon: Home },
  { label: 'Desktop', path: `${HOME_PATH}/Desktop`, icon: Monitor },
  { label: 'Documents', path: `${HOME_PATH}/Documents`, icon: FileText },
  { label: 'Downloads', path: `${HOME_PATH}/Downloads`, icon: Download },
  { label: 'Projects', path: `${HOME_PATH}/Projects`, icon: Code2 },
  { label: 'Pictures', path: `${HOME_PATH}/Pictures`, icon: Image },
  { label: 'Music', path: `${HOME_PATH}/Music`, icon: Music },
  { label: 'Videos', path: `${HOME_PATH}/Videos`, icon: Film },
];

export const Sidebar: React.FC<SidebarProps> = ({
  width,
  currentPath,
  activeTagFilter,
  trashCount,
  mounts,
  vfs,
  pinnedPaths,
  showFoldersTree,
  tabs,
  activeTabId,
  onSelectTab,
  onNewTab,
  onCloseTab,
  onToggleLockTab,
  onReorderTabs,
  onToggleFoldersTree,
  onNavigate,
  onSelectTag,
  onToggleMount,
  onUnpinPath,
  onDropPaths,
}) => {
  const [expandedDirs, setExpandedDirs] = useState<Record<string, boolean>>({
    '/': true,
    '/home': true,
    [HOME_PATH]: true,
    [`${HOME_PATH}/Projects`]: true,
  });
  const [dropTarget, setDropTarget] = useState<string | null>(null);
  const [draggingTabId, setDraggingTabId] = useState<string | null>(null);

  const toggleExpand = (path: string) => {
    setExpandedDirs((prev) => ({ ...prev, [path]: !prev[path] }));
  };

  const handleDrop = (e: React.DragEvent, targetDir: string) => {
    e.preventDefault();
    e.stopPropagation();
    setDropTarget(null);
    const raw = e.dataTransfer.getData('application/x-waytzar-paths');
    if (!raw) return;
    try {
      const paths = JSON.parse(raw) as string[];
      if (paths.length > 0) onDropPaths(paths, targetDir);
    } catch {
      // ignore
    }
  };

  const renderTreeBranch = (dirPath: string, depth: number): React.ReactNode => {
    const node = vfs[dirPath];
    if (!node || node.kind !== 'directory') return null;

    const childDirs = Object.values(vfs)
      .filter((n) => n.parentPath === dirPath && n.kind === 'directory' && n.path !== TRASH_PATH)
      .sort((a, b) => a.name.localeCompare(b.name));

    const expanded = Boolean(expandedDirs[dirPath]);
    const active = !activeTagFilter && currentPath === dirPath;
    const isDrop = dropTarget === dirPath;

    return (
      <div key={dirPath}>
        <div
          onDragOver={(e) => {
            e.preventDefault();
            setDropTarget(dirPath);
          }}
          onDragLeave={() => setDropTarget(null)}
          onDrop={(e) => handleDrop(e, dirPath)}
          className="flex items-center gap-1 pr-2 py-1 text-[12.5px] transition-colors cursor-pointer"
          style={{
            paddingLeft: `${8 + depth * 12}px`,
            borderRadius: 'var(--k-radius)',
            backgroundColor: isDrop
              ? 'var(--k-accent-soft)'
              : active
              ? 'var(--k-selected)'
              : 'transparent',
            color: active ? 'var(--k-text)' : 'var(--k-text-secondary)',
            fontWeight: active ? 600 : 400,
          }}
          onClick={() => {
            onSelectTag(null);
            onNavigate(dirPath);
          }}
        >
          <button
            type="button"
            onClick={(e) => {
              e.stopPropagation();
              if (childDirs.length > 0) toggleExpand(dirPath);
            }}
            className="w-4 h-4 flex items-center justify-center shrink-0 opacity-70"
          >
            {childDirs.length > 0 ? (
              expanded ? <ChevronDown size={12} /> : <ChevronRight size={12} />
            ) : null}
          </button>
          {expanded ? (
            <FolderOpen size={14} className="shrink-0" style={{ color: 'var(--k-folder)' }} />
          ) : (
            <Folder size={14} className="shrink-0" style={{ color: 'var(--k-folder)' }} />
          )}
          <span className="truncate whitespace-nowrap ml-1">{node.name}</span>
        </div>

        {expanded && childDirs.length > 0 && (
          <div>{childDirs.map((child) => renderTreeBranch(child.path, depth + 1))}</div>
        )}
      </div>
    );
  };

  return (
    <aside
      aria-label="Places, Folders Tree, and Devices"
      className="shrink-0 h-full overflow-y-auto k-scroll select-none flex flex-col"
      style={{
        width: `${width}px`,
        backgroundColor: 'var(--k-sidebar)',
      }}
    >
      {/* Sidebar Mode Switcher: Places vs Dolphin Folders Tree (F7) */}
      <div
        className="px-2.5 pt-2.5 pb-1.5 flex items-center justify-between gap-1 border-b shrink-0"
        style={{ borderColor: 'var(--k-border-subtle)' }}
      >
        <div
          className="flex-1 flex p-0.5 border"
          style={{
            backgroundColor: 'var(--k-window)',
            borderColor: 'var(--k-border)',
            borderRadius: 'var(--k-radius)',
          }}
        >
          <button
            type="button"
            onClick={() => {
              if (showFoldersTree) onToggleFoldersTree();
            }}
            className="flex-1 py-1 text-[11.5px] font-medium transition-colors cursor-pointer whitespace-nowrap"
            style={{
              borderRadius: '4px',
              backgroundColor: !showFoldersTree ? 'var(--k-elevated)' : 'transparent',
              color: !showFoldersTree ? 'var(--k-text)' : 'var(--k-text-muted)',
            }}
          >
            Places
          </button>
          <button
            type="button"
            onClick={() => {
              if (!showFoldersTree) onToggleFoldersTree();
            }}
            className="flex-1 py-1 text-[11.5px] font-medium flex items-center justify-center gap-1 transition-colors cursor-pointer whitespace-nowrap"
            style={{
              borderRadius: '4px',
              backgroundColor: showFoldersTree ? 'var(--k-elevated)' : 'transparent',
              color: showFoldersTree ? 'var(--k-text)' : 'var(--k-text-muted)',
            }}
          >
            <FolderTree size={11} />
            <span>Tree (F7)</span>
          </button>
        </div>
      </div>

      {/* Open Tabs (moved from top header into sidebar) */}
      <div
        className="px-2.5 pt-2.5 pb-2 border-b shrink-0"
        style={{ borderColor: 'var(--k-border-subtle)' }}
      >
        <div className="flex items-center justify-between px-2.5 pb-1">
          <span
            className="text-[11px] font-semibold tracking-wide"
            style={{ color: 'var(--k-text-muted)' }}
          >
            Tabs
          </span>
          <button
            type="button"
            onClick={onNewTab}
            title="New tab (Ctrl+T)"
            className="p-0.5 rounded transition-colors cursor-pointer"
            style={{ color: 'var(--k-text-muted)' }}
          >
            <Plus size={13} />
          </button>
        </div>
        <div className="space-y-0.5 max-h-36 overflow-y-auto k-scroll">
          {tabs.map((tab) => {
            const isActive = tab.id === activeTabId;
            const label = tab.splitView
              ? `${tabLabelForPath(tab.primary.path)} | ${tabLabelForPath(tab.secondary.path)}`
              : tabLabelForPath(tab.primary.path);
            return (
              <div
                key={tab.id}
                draggable
                onDragStart={() => setDraggingTabId(tab.id)}
                onDragOver={(e) => e.preventDefault()}
                onDrop={() => {
                  if (draggingTabId && draggingTabId !== tab.id) {
                    onReorderTabs(draggingTabId, tab.id);
                  }
                  setDraggingTabId(null);
                }}
                onDragEnd={() => setDraggingTabId(null)}
                onClick={() => onSelectTab(tab.id)}
                onDoubleClick={() => onToggleLockTab(tab.id)}
                title={`${label} (drag to reorder, double-click to ${tab.locked ? 'unlock' : 'lock'})`}
                className="group flex items-center justify-between gap-1.5 px-2.5 py-1.5 text-[12.5px] transition-colors cursor-pointer"
                style={{
                  borderRadius: 'var(--k-radius)',
                  backgroundColor: isActive ? 'var(--k-selected)' : 'transparent',
                  color: isActive ? 'var(--k-text)' : 'var(--k-text-secondary)',
                  fontWeight: isActive ? 600 : 400,
                }}
              >
                <div className="flex items-center gap-2 min-w-0">
                  {tab.locked ? (
                    <Lock size={12} className="shrink-0" style={{ color: 'var(--k-accent)' }} />
                  ) : (
                    <Folder
                      size={13}
                      className="shrink-0"
                      style={{ color: isActive ? 'var(--k-accent)' : 'var(--k-folder)' }}
                    />
                  )}
                  <span className="truncate whitespace-nowrap">{label}</span>
                </div>
                {tabs.length > 1 && !tab.locked && (
                  <button
                    type="button"
                    onClick={(e) => {
                      e.stopPropagation();
                      onCloseTab(tab.id);
                    }}
                    title="Close tab (Ctrl+W)"
                    className="p-0.5 rounded opacity-0 group-hover:opacity-100 transition-opacity cursor-pointer shrink-0"
                    style={{ color: 'var(--k-text-muted)' }}
                  >
                    <X size={12} />
                  </button>
                )}
              </div>
            );
          })}
        </div>
      </div>

      {showFoldersTree ? (
        <div className="p-2 flex-1 overflow-y-auto k-scroll">
          {renderTreeBranch('/', 0)}
        </div>
      ) : (
        <>
          {/* Quick Access Pinned Folders (Windows Explorer + Dolphin Bookmarks) */}
          {pinnedPaths.length > 0 && (
            <>
              <div className="px-2.5 pt-2.5 pb-1.5">
                <div
                  className="px-2.5 pb-1 text-[11px] font-semibold tracking-wide"
                  style={{ color: 'var(--k-text-muted)' }}
                >
                  Quick Access
                </div>
                <div className="space-y-0.5">
                  {pinnedPaths.map((p) => {
                    const node = vfs[p];
                    if (!node) return null;
                    const active = !activeTagFilter && currentPath === p;
                    const isDrop = dropTarget === p;
                    return (
                      <div
                        key={p}
                        onDragOver={(e) => {
                          e.preventDefault();
                          setDropTarget(p);
                        }}
                        onDragLeave={() => setDropTarget(null)}
                        onDrop={(e) => handleDrop(e, p)}
                        className="group flex items-center justify-between gap-1 px-2.5 py-1.5 text-[12.5px] transition-colors"
                        style={{
                          borderRadius: 'var(--k-radius)',
                          backgroundColor: isDrop
                            ? 'var(--k-accent-soft)'
                            : active
                            ? 'var(--k-selected)'
                            : 'transparent',
                        }}
                      >
                        <button
                          type="button"
                          onClick={() => {
                            onSelectTag(null);
                            onNavigate(p);
                          }}
                          className="flex items-center gap-2 min-w-0 flex-1 text-left cursor-pointer"
                          style={{
                            color: active ? 'var(--k-text)' : 'var(--k-text-secondary)',
                            fontWeight: active ? 600 : 400,
                          }}
                        >
                          <Pin size={13} className="shrink-0" style={{ color: 'var(--k-accent)' }} />
                          <span className="truncate whitespace-nowrap">{node.name}</span>
                        </button>
                        <button
                          type="button"
                          title="Unpin from Quick Access"
                          onClick={() => onUnpinPath(p)}
                          className="opacity-0 group-hover:opacity-75 hover:!opacity-100 p-0.5 cursor-pointer"
                          style={{ color: 'var(--k-text-muted)' }}
                        >
                          <PinOff size={11} />
                        </button>
                      </div>
                    );
                  })}
                </div>
              </div>
              <div className="mx-3 my-1 border-t" style={{ borderColor: 'var(--k-border-subtle)' }} />
            </>
          )}

          {/* Places / XDG User Directories */}
          <div className="px-2.5 pt-2 pb-2">
            <div
              className="px-2.5 pb-1.5 text-[11px] font-semibold tracking-wide"
              style={{ color: 'var(--k-text-muted)' }}
            >
              Places
            </div>
            <nav className="space-y-0.5">
              {PLACES.map((item) => {
                const Icon = item.icon;
                const active = !activeTagFilter && currentPath === item.path;
                const isDrop = dropTarget === item.path;
                return (
                  <button
                    key={item.path}
                    type="button"
                    onDragOver={(e) => {
                      e.preventDefault();
                      setDropTarget(item.path);
                    }}
                    onDragLeave={() => setDropTarget(null)}
                    onDrop={(e) => handleDrop(e, item.path)}
                    onClick={() => {
                      onSelectTag(null);
                      onNavigate(item.path);
                    }}
                    className="w-full flex items-center gap-2.5 px-2.5 py-1.5 text-[13px] transition-colors text-left cursor-pointer"
                    style={{
                      borderRadius: 'var(--k-radius)',
                      backgroundColor: isDrop
                        ? 'var(--k-accent-soft)'
                        : active
                        ? 'var(--k-selected)'
                        : 'transparent',
                      color: active ? 'var(--k-text)' : 'var(--k-text-secondary)',
                      fontWeight: active ? 600 : 400,
                    }}
                    onMouseEnter={(e) => {
                      if (!active && !isDrop) e.currentTarget.style.backgroundColor = 'var(--k-hover)';
                    }}
                    onMouseLeave={(e) => {
                      if (!active && !isDrop) e.currentTarget.style.backgroundColor = 'transparent';
                    }}
                  >
                    <Icon
                      size={15}
                      className="shrink-0"
                      style={{ color: active ? 'var(--k-accent)' : 'var(--k-text-muted)' }}
                    />
                    <span className="truncate whitespace-nowrap">{item.label}</span>
                  </button>
                );
              })}

              <button
                type="button"
                onDragOver={(e) => {
                  e.preventDefault();
                  setDropTarget(TRASH_PATH);
                }}
                onDragLeave={() => setDropTarget(null)}
                onDrop={(e) => handleDrop(e, TRASH_PATH)}
                onClick={() => {
                  onSelectTag(null);
                  onNavigate(TRASH_PATH);
                }}
                className="w-full flex items-center justify-between gap-2 px-2.5 py-1.5 text-[13px] transition-colors text-left cursor-pointer"
                style={{
                  borderRadius: 'var(--k-radius)',
                  backgroundColor:
                    dropTarget === TRASH_PATH
                      ? 'var(--k-accent-soft)'
                      : !activeTagFilter && currentPath === TRASH_PATH
                      ? 'var(--k-selected)'
                      : 'transparent',
                  color: !activeTagFilter && currentPath === TRASH_PATH ? 'var(--k-text)' : 'var(--k-text-secondary)',
                  fontWeight: !activeTagFilter && currentPath === TRASH_PATH ? 600 : 400,
                }}
              >
                <span className="flex items-center gap-2.5 min-w-0">
                  <Trash2
                    size={15}
                    className="shrink-0"
                    style={{
                      color:
                        !activeTagFilter && currentPath === TRASH_PATH
                          ? 'var(--k-accent)'
                          : 'var(--k-text-muted)',
                    }}
                  />
                  <span className="truncate whitespace-nowrap">Trash</span>
                </span>
                {trashCount > 0 && (
                  <span className="text-[11px] font-mono-tabular" style={{ color: 'var(--k-text-muted)' }}>
                    {trashCount}
                  </span>
                )}
              </button>
            </nav>
          </div>

          <div className="mx-3 my-1 border-t" style={{ borderColor: 'var(--k-border-subtle)' }} />

          {/* Devices & Mounts (/proc/mounts) */}
          <div className="px-2.5 py-2">
            <div
              className="px-2.5 pb-1.5 text-[11px] font-semibold tracking-wide"
              style={{ color: 'var(--k-text-muted)' }}
            >
              Devices
            </div>
            <div className="space-y-1">
              {mounts.map((m) => {
                const active = !activeTagFilter && currentPath === m.mountPath;
                const pct = Math.min(100, Math.round((m.usedGb / m.totalGb) * 100));
                const DevIcon = m.fsType === 'cifs' ? Network : m.removable ? Usb : HardDrive;

                return (
                  <div
                    key={m.id}
                    className="group px-2.5 py-1.5 transition-colors"
                    style={{
                      borderRadius: 'var(--k-radius)',
                      backgroundColor: active ? 'var(--k-selected)' : 'transparent',
                    }}
                  >
                    <div className="flex items-center justify-between gap-1">
                      <button
                        type="button"
                        disabled={!m.mounted}
                        onClick={() => {
                          if (!m.mounted) return;
                          onSelectTag(null);
                          onNavigate(m.mountPath);
                        }}
                        className="flex items-center gap-2 min-w-0 flex-1 text-left cursor-pointer disabled:opacity-45 disabled:cursor-not-allowed"
                      >
                        <DevIcon
                          size={14}
                          className="shrink-0"
                          style={{ color: active ? 'var(--k-accent)' : 'var(--k-text-muted)' }}
                        />
                        <span
                          className="text-[12.5px] truncate whitespace-nowrap"
                          style={{ color: active ? 'var(--k-text)' : 'var(--k-text-secondary)' }}
                        >
                          {m.label}
                        </span>
                      </button>
                      {m.removable && (
                        <button
                          type="button"
                          title={m.mounted ? 'Unmount drive' : 'Mount drive'}
                          onClick={() => onToggleMount(m.id)}
                          className="p-1 rounded hover:opacity-100 opacity-70 transition-opacity cursor-pointer"
                          style={{ color: m.mounted ? 'var(--k-text-muted)' : 'var(--k-accent)' }}
                        >
                          <Power size={12} />
                        </button>
                      )}
                    </div>

                    {m.mounted ? (
                      <div className="mt-1.5 pl-5.5">
                        <div
                          className="h-1 w-full rounded-full overflow-hidden"
                          style={{ backgroundColor: 'var(--k-border)' }}
                        >
                          <div
                            className="h-full rounded-full"
                            style={{
                              width: `${pct}%`,
                              backgroundColor: pct > 85 ? 'var(--k-warning)' : 'var(--k-accent)',
                            }}
                          />
                        </div>
                        <div
                          className="mt-1 flex items-center justify-between text-[10.5px] font-mono-tabular"
                          style={{ color: 'var(--k-text-muted)' }}
                        >
                          <span>{m.fsType}</span>
                          <span>
                            {m.usedGb >= 1000
                              ? `${(m.usedGb / 1000).toFixed(1)}T`
                              : `${Math.round(m.usedGb)}G`}{' '}
                            /{' '}
                            {m.totalGb >= 1000
                              ? `${(m.totalGb / 1000).toFixed(0)}T`
                              : `${Math.round(m.totalGb)}G`}
                          </span>
                        </div>
                      </div>
                    ) : (
                      <div className="mt-0.5 pl-5.5 text-[10.5px]" style={{ color: 'var(--k-text-muted)' }}>
                        Unmounted
                      </div>
                    )}
                  </div>
                );
              })}
            </div>
          </div>

          <div className="mx-3 my-1 border-t" style={{ borderColor: 'var(--k-border-subtle)' }} />

          {/* Dolphin XDG Tags */}
          <div className="px-2.5 py-2 pb-4">
            <div
              className="px-2.5 pb-1.5 text-[11px] font-semibold tracking-wide"
              style={{ color: 'var(--k-text-muted)' }}
            >
              XDG Tags
            </div>
            <div className="space-y-0.5">
              {XDG_TAGS.map((tag) => {
                const active = activeTagFilter === tag.id;
                return (
                  <button
                    key={tag.id}
                    type="button"
                    onClick={() => onSelectTag(active ? null : tag.id)}
                    className="w-full flex items-center gap-2.5 px-2.5 py-1.5 text-[12.5px] transition-colors text-left cursor-pointer"
                    style={{
                      borderRadius: 'var(--k-radius)',
                      backgroundColor: active ? 'var(--k-selected)' : 'transparent',
                      color: active ? 'var(--k-text)' : 'var(--k-text-secondary)',
                      fontWeight: active ? 600 : 400,
                    }}
                  >
                    <Tag size={13} className="shrink-0" style={{ color: tag.color }} />
                    <span className="truncate whitespace-nowrap">{tag.label}</span>
                  </button>
                );
              })}
            </div>
          </div>
        </>
      )}
    </aside>
  );
};

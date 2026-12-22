import React, { useEffect, useMemo, useRef, useState } from 'react';
import {
  ArrowDown,
  ArrowUp,
  ChevronDown,
  ChevronRight,
  Filter,
  FolderPlus,
  RotateCcw,
  Tag,
  Trash2,
  X,
} from 'lucide-react';
import { XDG_TAGS } from '../data/initialVfs';
import { ColumnWidths, PaneState, SortField, VfsNode } from '../types/waytzar';
import {
  formatBytes,
  formatDisplayName,
  formatPosixMode,
  formatTimestamp,
  friendlyTypeLabel,
  groupNodes,
  TRASH_PATH,
} from '../utils/vfsOps';
import { FileIcon } from './FileIcon';

interface FilePaneProps {
  pane: PaneState;
  entries: VfsNode[];
  isActivePane: boolean;
  isSplitMode: boolean;
  rowDensity: 'compact' | 'comfortable';
  columnWidths: ColumnWidths;
  zoomLevel: number;
  showCheckboxes: boolean;
  showExtensions: boolean;
  singleClickOpen: boolean;
  renamingPath: string | null;
  cutPaths: string[];
  onActivatePane: () => void;
  onSelect: (paths: string[], lastSelected: string | null) => void;
  onOpenNode: (node: VfsNode) => void;
  onSort: (field: SortField) => void;
  onResizeColumn: (col: keyof ColumnWidths, deltaPx: number) => void;
  onResetColumnWidths: () => void;
  onContextMenu: (e: React.MouseEvent, targetPath: string | null) => void;
  onCommitRename: (oldPath: string, newName: string) => void;
  onCancelRename: () => void;
  onDropPaths: (sourcePaths: string[], targetDirPath: string) => void;
  onCreateFolder: () => void;
  onRestoreSelected: () => void;
  onEmptyTrash: () => void;
  onClearTagFilter: () => void;
  onClearSearch: () => void;
  onUpdateInlineFilter: (patch: Partial<PaneState>) => void;
  style?: React.CSSProperties;
}

interface MarqueeRect {
  startX: number;
  startY: number;
  curX: number;
  curY: number;
}

export const FilePane: React.FC<FilePaneProps> = ({
  pane,
  entries,
  isActivePane,
  isSplitMode,
  rowDensity,
  columnWidths,
  zoomLevel,
  showCheckboxes,
  showExtensions,
  singleClickOpen,
  renamingPath,
  cutPaths,
  onActivatePane,
  onSelect,
  onOpenNode,
  onSort,
  onResizeColumn,
  onResetColumnWidths,
  onContextMenu,
  onCommitRename,
  onCancelRename,
  onDropPaths,
  onCreateFolder,
  onRestoreSelected,
  onEmptyTrash,
  onClearTagFilter,
  onClearSearch,
  onUpdateInlineFilter,
  style,
}) => {
  const [renameDraft, setRenameDraft] = useState('');
  const [dragOverPath, setDragOverPath] = useState<string | null>(null);
  const [collapsedGroups, setCollapsedGroups] = useState<Record<string, boolean>>({});
  const [marquee, setMarquee] = useState<MarqueeRect | null>(null);

  const renameInputRef = useRef<HTMLInputElement>(null);
  const inlineFilterRef = useRef<HTMLInputElement>(null);
  const scrollContainerRef = useRef<HTMLDivElement>(null);
  const itemRefs = useRef<Map<string, HTMLDivElement>>(new Map());
  const suppressNextCanvasClick = useRef(false);

  useEffect(() => {
    if (pane.inlineFilterOpen) {
      setTimeout(() => inlineFilterRef.current?.focus(), 10);
    }
  }, [pane.inlineFilterOpen]);

  useEffect(() => {
    if (renamingPath) {
      const target = entries.find((e) => e.path === renamingPath);
      if (target) {
        setRenameDraft(target.name);
        setTimeout(() => {
          renameInputRef.current?.focus();
          const dotIdx = target.kind === 'directory' ? -1 : target.name.lastIndexOf('.');
          if (dotIdx > 0) {
            renameInputRef.current?.setSelectionRange(0, dotIdx);
          } else {
            renameInputRef.current?.select();
          }
        }, 10);
      }
    }
  }, [renamingPath, entries]);

  const groups = useMemo(() => groupNodes(entries, pane.groupBy), [entries, pane.groupBy]);

  const handleRowClick = (e: React.MouseEvent, node: VfsNode) => {
    e.stopPropagation();
    onActivatePane();

    if (e.shiftKey && pane.lastSelectedPath) {
      const idxA = entries.findIndex((item) => item.path === pane.lastSelectedPath);
      const idxB = entries.findIndex((item) => item.path === node.path);
      if (idxA !== -1 && idxB !== -1) {
        const [start, end] = idxA < idxB ? [idxA, idxB] : [idxB, idxA];
        const range = entries.slice(start, end + 1).map((item) => item.path);
        onSelect(range, node.path);
        return;
      }
    }

    if (e.ctrlKey || e.metaKey) {
      const exists = pane.selectedPaths.includes(node.path);
      const next = exists
        ? pane.selectedPaths.filter((p) => p !== node.path)
        : [...pane.selectedPaths, node.path];
      onSelect(next, node.path);
      return;
    }

    onSelect([node.path], node.path);
    if (singleClickOpen && renamingPath !== node.path) {
      onOpenNode(node);
    }
  };

  const toggleCheckbox = (e: React.MouseEvent, path: string) => {
    e.stopPropagation();
    onActivatePane();
    const exists = pane.selectedPaths.includes(path);
    const next = exists
      ? pane.selectedPaths.filter((p) => p !== path)
      : [...pane.selectedPaths, path];
    onSelect(next, path);
  };

  // Rubber-band marquee drag selection on empty canvas
  const handleCanvasPointerDown = (e: React.PointerEvent) => {
    if (e.button !== 0) return;
    const target = e.target as HTMLElement;
    if (
      target.closest('[data-vfs-item="true"]') ||
      target.closest('button') ||
      target.closest('input') ||
      target.closest('[data-col-header="true"]')
    ) {
      return;
    }

    onActivatePane();
    const container = scrollContainerRef.current;
    if (!container) return;

    const startClientX = e.clientX;
    const startClientY = e.clientY;
    let moved = false;

    const onMove = (ev: PointerEvent) => {
      const dx = Math.abs(ev.clientX - startClientX);
      const dy = Math.abs(ev.clientY - startClientY);
      if (!moved && dx < 5 && dy < 5) return;
      moved = true;
      suppressNextCanvasClick.current = true;

      const cRect = container.getBoundingClientRect();
      const x1 = startClientX - cRect.left + container.scrollLeft;
      const y1 = startClientY - cRect.top + container.scrollTop;
      const x2 = ev.clientX - cRect.left + container.scrollLeft;
      const y2 = ev.clientY - cRect.top + container.scrollTop;
      setMarquee({ startX: x1, startY: y1, curX: x2, curY: y2 });

      const selLeft = Math.min(startClientX, ev.clientX);
      const selRight = Math.max(startClientX, ev.clientX);
      const selTop = Math.min(startClientY, ev.clientY);
      const selBottom = Math.max(startClientY, ev.clientY);

      const hits: string[] = [];
      itemRefs.current.forEach((el, path) => {
        const r = el.getBoundingClientRect();
        const intersects = !(
          r.right < selLeft ||
          r.left > selRight ||
          r.bottom < selTop ||
          r.top > selBottom
        );
        if (intersects) hits.push(path);
      });
      onSelect(hits, hits[hits.length - 1] ?? null);
    };

    const onUp = () => {
      setMarquee(null);
      window.removeEventListener('pointermove', onMove);
      window.removeEventListener('pointerup', onUp);
      if (moved) {
        setTimeout(() => {
          suppressNextCanvasClick.current = false;
        }, 20);
      }
    };

    window.addEventListener('pointermove', onMove);
    window.addEventListener('pointerup', onUp);
  };

  // Column header drag resize
  const startColResize = (e: React.PointerEvent, col: keyof ColumnWidths) => {
    e.preventDefault();
    e.stopPropagation();
    let lastX = e.clientX;
    document.body.style.cursor = 'col-resize';
    document.body.style.userSelect = 'none';

    const onMove = (ev: PointerEvent) => {
      const delta = ev.clientX - lastX;
      lastX = ev.clientX;
      if (delta !== 0) onResizeColumn(col, delta);
    };
    const onUp = () => {
      document.body.style.cursor = '';
      document.body.style.userSelect = '';
      window.removeEventListener('pointermove', onMove);
      window.removeEventListener('pointerup', onUp);
    };
    window.addEventListener('pointermove', onMove);
    window.addEventListener('pointerup', onUp);
  };

  const handleDragStart = (e: React.DragEvent, node: VfsNode) => {
    const dragging = pane.selectedPaths.includes(node.path) ? pane.selectedPaths : [node.path];
    e.dataTransfer.setData('application/x-waytzar-paths', JSON.stringify(dragging));
    e.dataTransfer.effectAllowed = 'copyMove';
  };

  const handleDropOnTarget = (e: React.DragEvent, targetDir: string) => {
    e.preventDefault();
    e.stopPropagation();
    setDragOverPath(null);
    const raw = e.dataTransfer.getData('application/x-waytzar-paths');
    if (!raw) return;
    try {
      const paths = JSON.parse(raw) as string[];
      if (paths.length > 0) onDropPaths(paths, targetDir);
    } catch {
      // ignore invalid drag payload
    }
  };

  const isTrash = pane.path === TRASH_PATH && !pane.activeTagFilter;
  const activeTagObj = pane.activeTagFilter
    ? XDG_TAGS.find((t) => t.id === pane.activeTagFilter)
    : null;

  const baseRowPx = rowDensity === 'compact' ? 30 : 38;
  const scaledRowPx = Math.round(baseRowPx * Math.min(1.35, Math.max(0.85, zoomLevel)));
  const scaledIconPx = Math.round(34 * zoomLevel);
  const iconCardMinW = Math.round(108 * zoomLevel);
  const tileMinW = Math.round(230 * Math.min(1.35, zoomLevel));

  const gridTemplateCols = `${showCheckboxes ? '28px ' : ''}minmax(150px, ${columnWidths.name}px) ${columnWidths.modified}px ${columnWidths.type}px ${columnWidths.size}px ${columnWidths.permissions}px ${columnWidths.owner}px`;

  const renderSortIndicator = (field: SortField) => {
    if (pane.sortField !== field) return null;
    return pane.sortDir === 'asc' ? <ArrowUp size={11} /> : <ArrowDown size={11} />;
  };

  const renderNameCell = (node: VfsNode) => {
    if (renamingPath === node.path) {
      return (
        <input
          ref={renameInputRef}
          type="text"
          value={renameDraft}
          onClick={(e) => e.stopPropagation()}
          onChange={(e) => setRenameDraft(e.target.value)}
          onBlur={() => onCommitRename(node.path, renameDraft)}
          onKeyDown={(e) => {
            e.stopPropagation();
            if (e.key === 'Enter') onCommitRename(node.path, renameDraft);
            else if (e.key === 'Escape') onCancelRename();
          }}
          className="w-full max-w-[260px] px-1.5 py-0.5 text-[13px] outline-none border"
          style={{
            backgroundColor: 'var(--k-window)',
            borderColor: 'var(--k-accent)',
            color: 'var(--k-text)',
            borderRadius: '4px',
          }}
        />
      );
    }
    return (
      <span className="truncate flex items-center gap-1.5 min-w-0">
        <span className="truncate">{formatDisplayName(node, showExtensions)}</span>
        {node.tags.length > 0 && (
          <span className="inline-flex items-center gap-1 shrink-0">
            {node.tags.map((tid) => {
              const t = XDG_TAGS.find((x) => x.id === tid);
              if (!t) return null;
              return (
                <span
                  key={tid}
                  title={`Tag: ${t.label}`}
                  className="w-2 h-2 rounded-full shrink-0"
                  style={{ backgroundColor: t.color }}
                />
              );
            })}
          </span>
        )}
      </span>
    );
  };

  const bindItemRef = (path: string) => (el: HTMLDivElement | null) => {
    if (el) itemRefs.current.set(path, el);
    else itemRefs.current.delete(path);
  };

  const renderGroupHeader = (groupKey: string, label: string, count: number) => {
    if (!label) return null;
    const collapsed = Boolean(collapsedGroups[groupKey]);
    return (
      <button
        type="button"
        onClick={(e) => {
          e.stopPropagation();
          setCollapsedGroups((prev) => ({ ...prev, [groupKey]: !prev[groupKey] }));
        }}
        className="w-full px-2.5 py-1.5 flex items-center gap-2 text-[11.5px] font-semibold border-b cursor-pointer select-none"
        style={{
          color: 'var(--k-text-secondary)',
          borderColor: 'var(--k-border-subtle)',
          backgroundColor: 'var(--k-window)',
        }}
      >
        {collapsed ? <ChevronRight size={13} /> : <ChevronDown size={13} />}
        <span>{label}</span>
        <span className="font-mono-tabular opacity-60">({count})</span>
      </button>
    );
  };

  return (
    <div
      className="min-w-0 h-full flex flex-col overflow-hidden relative select-none"
      style={{
        ...style,
        backgroundColor: 'var(--k-surface)',
        boxShadow: isSplitMode && isActivePane ? 'inset 0 2px 0 0 var(--k-accent)' : 'none',
      }}
      onClick={() => {
        if (suppressNextCanvasClick.current) return;
        onActivatePane();
        onSelect([], null);
      }}
      onContextMenu={(e) => {
        e.preventDefault();
        onActivatePane();
        onContextMenu(e, null);
      }}
      onDragOver={(e) => {
        e.preventDefault();
        setDragOverPath(pane.path);
      }}
      onDragLeave={() => setDragOverPath(null)}
      onDrop={(e) => handleDropOnTarget(e, pane.path)}
    >
      {/* Split pane header bar */}
      {isSplitMode && (
        <div
          className="h-7 px-3 flex items-center justify-between text-[11.5px] border-b shrink-0"
          style={{
            backgroundColor: isActivePane ? 'var(--k-toolbar)' : 'var(--k-sidebar)',
            borderColor: 'var(--k-border-subtle)',
            color: isActivePane ? 'var(--k-text)' : 'var(--k-text-muted)',
          }}
        >
          <span className="font-mono-tabular truncate">{pane.path}</span>
          <span className="text-[11px] whitespace-nowrap shrink-0 ml-2">
            {isActivePane ? 'Active pane' : 'Inactive pane'}
          </span>
        </div>
      )}

      {/* XDG Trash Banner */}
      {isTrash && (
        <div
          className="px-3.5 py-2 flex items-center justify-between gap-3 border-b shrink-0"
          style={{
            backgroundColor: 'var(--k-toolbar)',
            borderColor: 'var(--k-border)',
          }}
        >
          <div className="text-[12.5px] min-w-0 truncate" style={{ color: 'var(--k-text-secondary)' }}>
            XDG Trash — items retain original paths via <span className="font-mono-tabular">.trashinfo</span> metadata
          </div>
          <div className="flex items-center gap-2 shrink-0">
            <button
              type="button"
              disabled={pane.selectedPaths.length === 0}
              onClick={(e) => {
                e.stopPropagation();
                onRestoreSelected();
              }}
              className="px-2.5 py-1 text-[12px] font-medium flex items-center gap-1.5 border transition-colors cursor-pointer disabled:opacity-40 whitespace-nowrap"
              style={{
                borderRadius: 'var(--k-radius)',
                borderColor: 'var(--k-border)',
                backgroundColor: 'var(--k-elevated)',
                color: 'var(--k-text)',
              }}
            >
              <RotateCcw size={12} />
              Restore
            </button>
            <button
              type="button"
              disabled={entries.length === 0}
              onClick={(e) => {
                e.stopPropagation();
                onEmptyTrash();
              }}
              className="px-2.5 py-1 text-[12px] font-medium flex items-center gap-1.5 transition-colors cursor-pointer disabled:opacity-40 whitespace-nowrap"
              style={{
                borderRadius: 'var(--k-radius)',
                backgroundColor: 'var(--k-danger)',
                color: '#ffffff',
              }}
            >
              <Trash2 size={12} />
              Empty Trash
            </button>
          </div>
        </div>
      )}

      {/* Active XDG Tag Filter Banner */}
      {activeTagObj && (
        <div
          className="px-3.5 py-2 flex items-center justify-between gap-3 border-b shrink-0"
          style={{
            backgroundColor: 'var(--k-toolbar)',
            borderColor: 'var(--k-border)',
          }}
        >
          <div className="flex items-center gap-2 text-[12.5px]">
            <Tag size={13} style={{ color: activeTagObj.color }} />
            <span style={{ color: 'var(--k-text)' }}>
              Showing all items tagged <strong>{activeTagObj.label}</strong>
            </span>
          </div>
          <button
            type="button"
            onClick={(e) => {
              e.stopPropagation();
              onClearTagFilter();
            }}
            className="px-2 py-0.5 text-[12px] flex items-center gap-1 cursor-pointer"
            style={{ color: 'var(--k-text-secondary)' }}
          >
            <X size={13} />
            Clear tag
          </button>
        </div>
      )}

      {/* Content viewport with Rubber-band Marquee Selection */}
      {entries.length === 0 ? (
        <div className="flex-1 flex flex-col items-center justify-center p-8 text-center">
          <div className="text-[14px] font-medium" style={{ color: 'var(--k-text)' }}>
            {pane.filterQuery || pane.inlineFilterText
              ? `No files match active filter`
              : isTrash
              ? 'Trash is empty'
              : 'This folder is empty'}
          </div>
          <p className="mt-1 text-[12.5px] max-w-xs" style={{ color: 'var(--k-text-muted)' }}>
            {pane.filterQuery || pane.inlineFilterText
              ? 'Try clearing your filter or toggling recursive search.'
              : isTrash
              ? 'Deleted items moved to XDG Trash will appear here for restoration.'
              : 'Create a folder, drop files here, or open the embedded terminal (F4).'}
          </p>
          {pane.filterQuery || pane.inlineFilterText ? (
            <button
              type="button"
              onClick={(e) => {
                e.stopPropagation();
                onClearSearch();
                onUpdateInlineFilter({ inlineFilterText: '' });
              }}
              className="mt-3 px-3.5 py-1.5 text-[12.5px] font-medium border cursor-pointer"
              style={{
                borderRadius: 'var(--k-radius)',
                borderColor: 'var(--k-border)',
                backgroundColor: 'var(--k-elevated)',
                color: 'var(--k-text)',
              }}
            >
              Clear Filter
            </button>
          ) : (
            !isTrash &&
            !activeTagObj && (
              <button
                type="button"
                onClick={(e) => {
                  e.stopPropagation();
                  onCreateFolder();
                }}
                className="mt-3 px-3.5 py-1.5 text-[12.5px] font-medium flex items-center gap-1.5 cursor-pointer"
                style={{
                  borderRadius: 'var(--k-radius)',
                  backgroundColor: 'var(--k-accent)',
                  color: 'var(--k-accent-fg)',
                }}
              >
                <FolderPlus size={14} />
                New Folder
              </button>
            )
          )}
        </div>
      ) : (
        <div
          ref={scrollContainerRef}
          onPointerDown={handleCanvasPointerDown}
          className="flex-1 overflow-auto k-scroll relative"
        >
          {/* Rubber-band marquee box */}
          {marquee && (
            <div
              className="pointer-events-none absolute z-30 border"
              style={{
                left: Math.min(marquee.startX, marquee.curX),
                top: Math.min(marquee.startY, marquee.curY),
                width: Math.abs(marquee.curX - marquee.startX),
                height: Math.abs(marquee.curY - marquee.startY),
                backgroundColor: 'var(--k-accent-soft)',
                borderColor: 'var(--k-accent)',
              }}
            />
          )}

          {pane.viewMode === 'details' ? (
            <div className="min-w-max">
              {/* Resizable Column Headers */}
              <div
                data-col-header="true"
                className="sticky top-0 z-10 grid items-center h-8 px-3 text-[11.5px] font-medium border-b"
                style={{
                  gridTemplateColumns: gridTemplateCols,
                  backgroundColor: 'var(--k-surface)',
                  borderColor: 'var(--k-border)',
                  color: 'var(--k-text-muted)',
                }}
              >
                {showCheckboxes && (
                  <div className="flex items-center justify-center">
                    <input
                      type="checkbox"
                      aria-label="Select all"
                      checked={entries.length > 0 && pane.selectedPaths.length === entries.length}
                      onChange={(e) => {
                        e.stopPropagation();
                        onSelect(
                          e.target.checked ? entries.map((n) => n.path) : [],
                          null
                        );
                      }}
                      className="cursor-pointer"
                    />
                  </div>
                )}

                {(
                  [
                    ['name', 'Name', 'left'],
                    ['modified', 'Date modified', 'left'],
                    ['type', 'Type', 'left'],
                    ['size', 'Size', 'right'],
                    ['permissions', 'Mode', 'right'],
                    ['owner', 'Owner', 'right'],
                  ] as Array<[keyof ColumnWidths, string, 'left' | 'right']>
                ).map(([col, label, align]) => (
                  <div
                    key={col}
                    className="relative h-full flex items-center pr-2"
                  >
                    <button
                      type="button"
                      onClick={(e) => {
                        e.stopPropagation();
                        onSort(col);
                      }}
                      className={`w-full flex items-center gap-1 hover:opacity-100 transition-opacity cursor-pointer whitespace-nowrap truncate ${
                        align === 'right' ? 'justify-end' : 'justify-start'
                      }`}
                      style={{ color: pane.sortField === col ? 'var(--k-text)' : 'var(--k-text-muted)' }}
                    >
                      <span>{label}</span>
                      {renderSortIndicator(col)}
                    </button>
                    {/* Draggable column edge */}
                    <div
                      title={`Drag to resize ${label} column (double-click to reset)`}
                      onPointerDown={(e) => startColResize(e, col)}
                      onDoubleClick={(e) => {
                        e.stopPropagation();
                        onResetColumnWidths();
                      }}
                      className="absolute right-0 top-1 bottom-1 w-[5px] cursor-col-resize hover:bg-[var(--k-accent)]/60 rounded-full transition-colors"
                    />
                  </div>
                ))}
              </div>

              {/* Grouped Details Rows */}
              {groups.map((grp) => {
                const collapsed = Boolean(collapsedGroups[grp.key]);
                return (
                  <div key={grp.key}>
                    {renderGroupHeader(grp.key, grp.label, grp.items.length)}
                    {!collapsed && (
                      <div className="py-1 px-1.5 space-y-px">
                        {grp.items.map((node) => {
                          const selected = pane.selectedPaths.includes(node.path);
                          const isCut = cutPaths.includes(node.path);
                          const isDropTarget = dragOverPath === node.path && node.kind === 'directory';
                          return (
                            <div
                              key={node.path}
                              ref={bindItemRef(node.path)}
                              data-vfs-item="true"
                              draggable
                              onDragStart={(e) => handleDragStart(e, node)}
                              onDragOver={(e) => {
                                if (node.kind === 'directory') {
                                  e.preventDefault();
                                  e.stopPropagation();
                                  setDragOverPath(node.path);
                                }
                              }}
                              onDrop={(e) => {
                                if (node.kind === 'directory') handleDropOnTarget(e, node.path);
                              }}
                              onClick={(e) => handleRowClick(e, node)}
                              onDoubleClick={(e) => {
                                e.stopPropagation();
                                if (!singleClickOpen) onOpenNode(node);
                              }}
                              onContextMenu={(e) => {
                                e.preventDefault();
                                e.stopPropagation();
                                onActivatePane();
                                if (!selected) onSelect([node.path], node.path);
                                onContextMenu(e, node.path);
                              }}
                              className={`grid items-center px-1.5 text-[13px] transition-colors cursor-default ${
                                isCut ? 'opacity-45' : ''
                              }`}
                              style={{
                                gridTemplateColumns: gridTemplateCols,
                                height: `${scaledRowPx}px`,
                                borderRadius: 'var(--k-radius)',
                                backgroundColor: isDropTarget
                                  ? 'var(--k-accent-soft)'
                                  : selected
                                  ? 'var(--k-selected)'
                                  : 'transparent',
                                outline: isDropTarget
                                  ? '1px dashed var(--k-accent)'
                                  : selected
                                  ? '1px solid var(--k-selected-border)'
                                  : 'none',
                              }}
                              onMouseEnter={(e) => {
                                if (!selected && !isDropTarget) {
                                  e.currentTarget.style.backgroundColor = 'var(--k-hover)';
                                }
                              }}
                              onMouseLeave={(e) => {
                                if (!selected && !isDropTarget) {
                                  e.currentTarget.style.backgroundColor = 'transparent';
                                }
                              }}
                            >
                              {showCheckboxes && (
                                <div
                                  className="flex items-center justify-center"
                                  onClick={(e) => toggleCheckbox(e, node.path)}
                                >
                                  <input
                                    type="checkbox"
                                    checked={selected}
                                    onChange={() => {}}
                                    className="cursor-pointer"
                                  />
                                </div>
                              )}
                              <div className="flex items-center gap-2.5 min-w-0 pr-3">
                                <FileIcon node={node} size={Math.round(16 * Math.min(1.3, zoomLevel))} />
                                {renderNameCell(node)}
                              </div>
                              <div
                                className="text-[12px] font-mono-tabular truncate pr-2"
                                style={{ color: 'var(--k-text-secondary)' }}
                              >
                                {formatTimestamp(node.modified)}
                              </div>
                              <div
                                className="text-[12px] truncate pr-2"
                                style={{ color: 'var(--k-text-muted)' }}
                              >
                                {friendlyTypeLabel(node)}
                              </div>
                              <div
                                className="text-[12px] font-mono-tabular text-right pr-2"
                                style={{ color: 'var(--k-text-secondary)' }}
                              >
                                {node.kind === 'directory' ? '—' : formatBytes(node.size)}
                              </div>
                              <div
                                className="text-[11.5px] font-mono-tabular text-right pr-2"
                                style={{ color: 'var(--k-text-muted)' }}
                              >
                                {formatPosixMode(node.mode, node.kind)}
                              </div>
                              <div
                                className="text-[11.5px] font-mono-tabular text-right truncate"
                                style={{ color: 'var(--k-text-muted)' }}
                              >
                                {node.owner}:{node.group}
                              </div>
                            </div>
                          );
                        })}
                      </div>
                    )}
                  </div>
                );
              })}
            </div>
          ) : pane.viewMode === 'icons' ? (
            <div>
              {groups.map((grp) => {
                const collapsed = Boolean(collapsedGroups[grp.key]);
                return (
                  <div key={grp.key}>
                    {renderGroupHeader(grp.key, grp.label, grp.items.length)}
                    {!collapsed && (
                      <div
                        className="p-3 grid gap-2"
                        style={{ gridTemplateColumns: `repeat(auto-fill, minmax(${iconCardMinW}px, 1fr))` }}
                      >
                        {grp.items.map((node) => {
                          const selected = pane.selectedPaths.includes(node.path);
                          const isCut = cutPaths.includes(node.path);
                          const isSvg = node.mimeType === 'image/svg+xml' && node.content;
                          return (
                            <div
                              key={node.path}
                              ref={bindItemRef(node.path)}
                              data-vfs-item="true"
                              draggable
                              onDragStart={(e) => handleDragStart(e, node)}
                              onDragOver={(e) => {
                                if (node.kind === 'directory') {
                                  e.preventDefault();
                                  e.stopPropagation();
                                  setDragOverPath(node.path);
                                }
                              }}
                              onDrop={(e) => {
                                if (node.kind === 'directory') handleDropOnTarget(e, node.path);
                              }}
                              onClick={(e) => handleRowClick(e, node)}
                              onDoubleClick={(e) => {
                                e.stopPropagation();
                                if (!singleClickOpen) onOpenNode(node);
                              }}
                              onContextMenu={(e) => {
                                e.preventDefault();
                                e.stopPropagation();
                                onActivatePane();
                                if (!selected) onSelect([node.path], node.path);
                                onContextMenu(e, node.path);
                              }}
                              className={`group relative p-2.5 flex flex-col items-center text-center gap-2 transition-colors cursor-default ${
                                isCut ? 'opacity-45' : ''
                              }`}
                              style={{
                                borderRadius: 'var(--k-radius)',
                                backgroundColor: selected ? 'var(--k-selected)' : 'transparent',
                                outline: selected ? '1px solid var(--k-selected-border)' : 'none',
                              }}
                            >
                              {showCheckboxes && (
                                <input
                                  type="checkbox"
                                  checked={selected}
                                  onClick={(e) => toggleCheckbox(e, node.path)}
                                  onChange={() => {}}
                                  className={`absolute top-1.5 left-1.5 cursor-pointer ${
                                    selected ? 'opacity-100' : 'opacity-0 group-hover:opacity-100'
                                  }`}
                                />
                              )}
                              <div
                                className="flex items-center justify-center overflow-hidden rounded"
                                style={{
                                  width: `${Math.round(64 * zoomLevel)}px`,
                                  height: `${Math.round(48 * zoomLevel)}px`,
                                }}
                              >
                                {isSvg ? (
                                  <img
                                    src={`data:image/svg+xml;utf8,${encodeURIComponent(node.content!)}`}
                                    alt={node.name}
                                    className="w-full h-full object-contain"
                                  />
                                ) : (
                                  <FileIcon node={node} size={scaledIconPx} />
                                )}
                              </div>
                              <div className="w-full text-[12px] leading-snug line-clamp-2 break-all">
                                {renamingPath === node.path
                                  ? renderNameCell(node)
                                  : formatDisplayName(node, showExtensions)}
                              </div>
                            </div>
                          );
                        })}
                      </div>
                    )}
                  </div>
                );
              })}
            </div>
          ) : pane.viewMode === 'compact' ? (
            <div>
              {groups.map((grp) => {
                const collapsed = Boolean(collapsedGroups[grp.key]);
                return (
                  <div key={grp.key}>
                    {renderGroupHeader(grp.key, grp.label, grp.items.length)}
                    {!collapsed && (
                      <div className="p-2.5 grid grid-cols-2 md:grid-cols-3 xl:grid-cols-4 gap-1">
                        {grp.items.map((node) => {
                          const selected = pane.selectedPaths.includes(node.path);
                          return (
                            <div
                              key={node.path}
                              ref={bindItemRef(node.path)}
                              data-vfs-item="true"
                              draggable
                              onDragStart={(e) => handleDragStart(e, node)}
                              onClick={(e) => handleRowClick(e, node)}
                              onDoubleClick={(e) => {
                                e.stopPropagation();
                                if (!singleClickOpen) onOpenNode(node);
                              }}
                              onContextMenu={(e) => {
                                e.preventDefault();
                                e.stopPropagation();
                                onActivatePane();
                                if (!selected) onSelect([node.path], node.path);
                                onContextMenu(e, node.path);
                              }}
                              className="h-7 px-2 flex items-center gap-2 text-[12.5px] cursor-default"
                              style={{
                                borderRadius: 'var(--k-radius)',
                                backgroundColor: selected ? 'var(--k-selected)' : 'transparent',
                                outline: selected ? '1px solid var(--k-selected-border)' : 'none',
                              }}
                            >
                              {showCheckboxes && (
                                <input
                                  type="checkbox"
                                  checked={selected}
                                  onClick={(e) => toggleCheckbox(e, node.path)}
                                  onChange={() => {}}
                                  className="cursor-pointer shrink-0"
                                />
                              )}
                              <FileIcon node={node} size={15} />
                              {renderNameCell(node)}
                            </div>
                          );
                        })}
                      </div>
                    )}
                  </div>
                );
              })}
            </div>
          ) : (
            <div>
              {groups.map((grp) => {
                const collapsed = Boolean(collapsedGroups[grp.key]);
                return (
                  <div key={grp.key}>
                    {renderGroupHeader(grp.key, grp.label, grp.items.length)}
                    {!collapsed && (
                      <div
                        className="p-3 grid gap-2"
                        style={{ gridTemplateColumns: `repeat(auto-fill, minmax(${tileMinW}px, 1fr))` }}
                      >
                        {grp.items.map((node) => {
                          const selected = pane.selectedPaths.includes(node.path);
                          return (
                            <div
                              key={node.path}
                              ref={bindItemRef(node.path)}
                              data-vfs-item="true"
                              draggable
                              onDragStart={(e) => handleDragStart(e, node)}
                              onClick={(e) => handleRowClick(e, node)}
                              onDoubleClick={(e) => {
                                e.stopPropagation();
                                if (!singleClickOpen) onOpenNode(node);
                              }}
                              onContextMenu={(e) => {
                                e.preventDefault();
                                e.stopPropagation();
                                onActivatePane();
                                if (!selected) onSelect([node.path], node.path);
                                onContextMenu(e, node.path);
                              }}
                              className="p-2.5 flex items-center gap-3 border transition-colors cursor-default"
                              style={{
                                borderRadius: 'var(--k-radius)',
                                backgroundColor: selected ? 'var(--k-selected)' : 'var(--k-window)',
                                borderColor: selected ? 'var(--k-selected-border)' : 'var(--k-border-subtle)',
                              }}
                            >
                              {showCheckboxes && (
                                <input
                                  type="checkbox"
                                  checked={selected}
                                  onClick={(e) => toggleCheckbox(e, node.path)}
                                  onChange={() => {}}
                                  className="cursor-pointer shrink-0"
                                />
                              )}
                              <FileIcon node={node} size={Math.round(28 * Math.min(1.25, zoomLevel))} />
                              <div className="min-w-0 flex-1">
                                <div className="text-[13px] font-medium truncate">
                                  {renamingPath === node.path
                                    ? renderNameCell(node)
                                    : formatDisplayName(node, showExtensions)}
                                </div>
                                <div
                                  className="text-[11.5px] truncate mt-0.5 font-mono-tabular"
                                  style={{ color: 'var(--k-text-muted)' }}
                                >
                                  {friendlyTypeLabel(node)} · {node.kind === 'directory' ? 'dir' : formatBytes(node.size)} ·{' '}
                                  {formatPosixMode(node.mode, node.kind)}
                                </div>
                              </div>
                            </div>
                          );
                        })}
                      </div>
                    )}
                  </div>
                );
              })}
            </div>
          )}
        </div>
      )}

      {/* Dolphin Inline Filter Bar (Ctrl+I) */}
      {pane.inlineFilterOpen && (
        <div
          onClick={(e) => e.stopPropagation()}
          className="h-9 px-3 flex items-center gap-2 border-t shrink-0"
          style={{
            backgroundColor: 'var(--k-toolbar)',
            borderColor: 'var(--k-border)',
          }}
        >
          <Filter size={13} className="shrink-0" style={{ color: 'var(--k-accent)' }} />
          <input
            ref={inlineFilterRef}
            type="text"
            aria-label="Dolphin inline filter"
            placeholder="Filter current view (regex or text)..."
            value={pane.inlineFilterText}
            onChange={(e) => onUpdateInlineFilter({ inlineFilterText: e.target.value })}
            onKeyDown={(e) => {
              if (e.key === 'Escape') {
                onUpdateInlineFilter({ inlineFilterOpen: false, inlineFilterText: '' });
              }
            }}
            className="flex-1 min-w-0 h-6 px-2 text-[12px] font-mono-tabular border outline-none"
            style={{
              backgroundColor: 'var(--k-window)',
              borderColor: 'var(--k-border)',
              color: 'var(--k-text)',
              borderRadius: '4px',
            }}
          />
          <button
            type="button"
            title="Case sensitive"
            onClick={() => onUpdateInlineFilter({ inlineFilterCase: !pane.inlineFilterCase })}
            className="h-6 px-1.5 text-[11px] font-mono-tabular border cursor-pointer"
            style={{
              borderRadius: '4px',
              borderColor: pane.inlineFilterCase ? 'var(--k-accent)' : 'var(--k-border)',
              backgroundColor: pane.inlineFilterCase ? 'var(--k-accent-soft)' : 'transparent',
              color: pane.inlineFilterCase ? 'var(--k-accent)' : 'var(--k-text-muted)',
            }}
          >
            Aa
          </button>
          <button
            type="button"
            title="Regular expression"
            onClick={() => onUpdateInlineFilter({ inlineFilterRegex: !pane.inlineFilterRegex })}
            className="h-6 px-1.5 text-[11px] font-mono-tabular border cursor-pointer"
            style={{
              borderRadius: '4px',
              borderColor: pane.inlineFilterRegex ? 'var(--k-accent)' : 'var(--k-border)',
              backgroundColor: pane.inlineFilterRegex ? 'var(--k-accent-soft)' : 'transparent',
              color: pane.inlineFilterRegex ? 'var(--k-accent)' : 'var(--k-text-muted)',
            }}
          >
            .*
          </button>
          <button
            type="button"
            title="Invert filter"
            onClick={() => onUpdateInlineFilter({ inlineFilterInvert: !pane.inlineFilterInvert })}
            className="h-6 px-2 text-[11px] border cursor-pointer whitespace-nowrap"
            style={{
              borderRadius: '4px',
              borderColor: pane.inlineFilterInvert ? 'var(--k-accent)' : 'var(--k-border)',
              backgroundColor: pane.inlineFilterInvert ? 'var(--k-accent-soft)' : 'transparent',
              color: pane.inlineFilterInvert ? 'var(--k-accent)' : 'var(--k-text-muted)',
            }}
          >
            Invert
          </button>
          <button
            type="button"
            title="Close Filter Bar (Esc)"
            onClick={() => onUpdateInlineFilter({ inlineFilterOpen: false, inlineFilterText: '' })}
            className="p-1 cursor-pointer"
            style={{ color: 'var(--k-text-muted)' }}
          >
            <X size={13} />
          </button>
        </div>
      )}
    </div>
  );
};

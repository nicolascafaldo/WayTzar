import React, { useEffect, useRef } from 'react';
import {
  Archive,
  ArchiveRestore,
  CheckSquare,
  Clipboard,
  ClipboardCopy,
  Columns2,
  Copy,
  CopyPlus,
  ExternalLink,
  FileDiff,
  FilePlus,
  FolderPlus,
  HardDrive,
  Info,
  Link2,
  MoveRight,
  Pencil,
  Pin,
  RotateCcw,
  Scissors,
  SlidersHorizontal,
  Sparkles,
  Tag,
  Terminal,
  Trash2,
} from 'lucide-react';
import { XDG_TAGS } from '../data/initialVfs';
import { ContextMenuState, VfsNode, XdgTagId } from '../types/waytzar';
import { TRASH_PATH } from '../utils/vfsOps';

interface ContextMenuProps {
  menu: ContextMenuState;
  targetNode: VfsNode | null;
  selectedCount: number;
  canCompareTwo: boolean;
  hasClipboard: boolean;
  isSplitView: boolean;
  isPinned: boolean;
  onClose: () => void;
  onAction: (action: string, payload?: string) => void;
}

export const ContextMenu: React.FC<ContextMenuProps> = ({
  menu,
  targetNode,
  selectedCount,
  canCompareTwo,
  hasClipboard,
  isSplitView,
  isPinned,
  onClose,
  onAction,
}) => {
  const ref = useRef<HTMLDivElement>(null);

  useEffect(() => {
    const handleDown = (e: MouseEvent) => {
      if (ref.current && !ref.current.contains(e.target as Node)) onClose();
    };
    const handleKey = (e: KeyboardEvent) => {
      if (e.key === 'Escape') onClose();
    };
    window.addEventListener('mousedown', handleDown);
    window.addEventListener('keydown', handleKey);
    return () => {
      window.removeEventListener('mousedown', handleDown);
      window.removeEventListener('keydown', handleKey);
    };
  }, [onClose]);

  const left = Math.min(menu.x, window.innerWidth - 252);
  const top = Math.min(menu.y, window.innerHeight - 470);
  const inTrash = targetNode?.path.startsWith(TRASH_PATH) ?? false;
  const isArchive = targetNode?.mimeType === 'application/x-archive';

  const MenuItem = ({
    icon: Icon,
    label,
    shortcut,
    action,
    danger = false,
    disabled = false,
  }: {
    icon: React.FC<{ size?: number; className?: string }>;
    label: string;
    shortcut?: string;
    action: string;
    danger?: boolean;
    disabled?: boolean;
  }) => (
    <button
      type="button"
      disabled={disabled}
      onClick={() => {
        onAction(action);
        onClose();
      }}
      className="w-full px-2.5 py-1.5 flex items-center justify-between gap-4 text-[12.5px] transition-colors cursor-pointer disabled:opacity-35 disabled:cursor-not-allowed"
      style={{
        borderRadius: '4px',
        color: danger ? 'var(--k-danger)' : 'var(--k-text)',
      }}
      onMouseEnter={(e) => {
        if (!disabled) e.currentTarget.style.backgroundColor = 'var(--k-hover)';
      }}
      onMouseLeave={(e) => (e.currentTarget.style.backgroundColor = 'transparent')}
    >
      <span className="flex items-center gap-2.5 whitespace-nowrap">
        <Icon size={14} className="shrink-0 opacity-80" />
        <span>{label}</span>
      </span>
      {shortcut && (
        <span className="text-[11px] font-mono-tabular opacity-55 whitespace-nowrap">{shortcut}</span>
      )}
    </button>
  );

  const Divider = () => (
    <div className="my-1 border-t" style={{ borderColor: 'var(--k-border-subtle)' }} />
  );

  return (
    <div
      ref={ref}
      role="menu"
      className="fixed z-50 w-[244px] max-h-[82vh] overflow-y-auto k-scroll p-1.5 border shadow-xl select-none"
      style={{
        left,
        top: Math.max(8, top),
        backgroundColor: 'var(--k-elevated)',
        borderColor: 'var(--k-border)',
        borderRadius: 'calc(var(--k-radius) + 2px)',
      }}
    >
      {targetNode ? (
        <>
          <MenuItem icon={ExternalLink} label="Open" shortcut="Enter" action="open" />
          {targetNode.kind === 'directory' && (
            <>
              <MenuItem icon={FolderPlus} label="Open in New Tab" action="open-new-tab" />
              <MenuItem icon={Columns2} label="Open in Split Pane" action="open-split" />
              <MenuItem
                icon={Pin}
                label={isPinned ? 'Unpin from Quick Access' : 'Pin to Quick Access'}
                action="toggle-pin"
              />
            </>
          )}
          <Divider />
          <MenuItem icon={Scissors} label="Cut" shortcut="Ctrl+X" action="cut" />
          <MenuItem icon={Copy} label="Copy" shortcut="Ctrl+C" action="copy" />
          <MenuItem icon={CopyPlus} label="Duplicate" shortcut="Ctrl+D" action="duplicate" />
          <MenuItem icon={ClipboardCopy} label="Copy POSIX Path" shortcut="Ctrl+Shift+C" action="copy-path" />
          {isSplitView && (
            <>
              <MenuItem icon={Columns2} label="Copy to Other Pane" shortcut="F5" action="copy-other-pane" />
              <MenuItem icon={MoveRight} label="Move to Other Pane" shortcut="F6" action="move-other-pane" />
            </>
          )}
          <Divider />
          <MenuItem icon={Pencil} label="Rename" shortcut="F2" action="rename" />
          {selectedCount > 1 && (
            <MenuItem icon={SlidersHorizontal} label="Batch Rename..." action="batch-rename" />
          )}
          {canCompareTwo && (
            <MenuItem icon={FileDiff} label="Compare / Diff Files" action="compare" />
          )}
          <MenuItem icon={Link2} label="Create Symbolic Link" action="create-symlink" />
          {isArchive ? (
            <MenuItem icon={ArchiveRestore} label="Extract Archive Here" action="extract" />
          ) : (
            <MenuItem icon={Archive} label="Compress (.tar.zst)" action="compress" />
          )}
          <Divider />

          {/* Quick XDG Tag Toggle Row */}
          <div className="px-2.5 py-1">
            <div
              className="text-[11px] mb-1.5 flex items-center gap-1.5"
              style={{ color: 'var(--k-text-muted)' }}
            >
              <Tag size={11} />
              <span>XDG Tags</span>
            </div>
            <div className="flex items-center gap-1.5 flex-wrap">
              {XDG_TAGS.map((t) => {
                const active = targetNode.tags.includes(t.id as XdgTagId);
                return (
                  <button
                    key={t.id}
                    type="button"
                    title={`Toggle ${t.label}`}
                    onClick={() => {
                      onAction('toggle-tag', t.id);
                      onClose();
                    }}
                    className="px-1.5 py-0.5 text-[10.5px] border transition-colors cursor-pointer"
                    style={{
                      borderRadius: '4px',
                      borderColor: active ? t.color : 'var(--k-border)',
                      backgroundColor: active ? `${t.color}26` : 'transparent',
                      color: active ? 'var(--k-text)' : 'var(--k-text-muted)',
                    }}
                  >
                    {t.label}
                  </button>
                );
              })}
            </div>
          </div>

          <Divider />
          {inTrash ? (
            <MenuItem icon={RotateCcw} label="Restore from Trash" action="restore" />
          ) : (
            <MenuItem icon={Trash2} label="Move to Trash" shortcut="Del" action="trash" danger />
          )}
          <MenuItem icon={Info} label="Properties" shortcut="Alt+Enter" action="properties" />
        </>
      ) : (
        <>
          <MenuItem icon={FolderPlus} label="New Folder" shortcut="Ctrl+Shift+N" action="new-folder" />
          <MenuItem icon={FilePlus} label="New Empty File" action="new-file" />
          <Divider />
          <MenuItem
            icon={Clipboard}
            label="Paste"
            shortcut="Ctrl+V"
            action="paste"
            disabled={!hasClipboard}
          />
          <MenuItem
            icon={Link2}
            label="Paste as Symbolic Link"
            action="paste-symlink"
            disabled={!hasClipboard}
          />
          <Divider />
          <MenuItem icon={CheckSquare} label="Select by Pattern..." shortcut="Ctrl+S" action="select-pattern" />
          <MenuItem icon={Sparkles} label="Invert Selection" shortcut="Ctrl+Shift+A" action="invert-selection" />
          <MenuItem icon={HardDrive} label="Analyze Disk Usage" action="disk-usage" />
          <MenuItem icon={Terminal} label="Open Terminal Here" shortcut="F4" action="terminal" />
          <Divider />
          <MenuItem icon={Info} label="Folder Properties" shortcut="Alt+Enter" action="folder-properties" />
        </>
      )}
    </div>
  );
};

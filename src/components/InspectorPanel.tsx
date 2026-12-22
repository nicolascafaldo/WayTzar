import React, { useEffect, useState } from 'react';
import { Check, Copy, FileCode2, Shield, Tag } from 'lucide-react';
import { XDG_TAGS } from '../data/initialVfs';
import { VfsNode, XdgTagId } from '../types/waytzar';
import {
  computeSha256Hex,
  formatBytes,
  formatOctalMode,
  formatPosixMode,
  formatTimestamp,
  friendlyTypeLabel,
} from '../utils/vfsOps';
import { FileIcon } from './FileIcon';

interface InspectorPanelProps {
  width: number;
  selectedNodes: VfsNode[];
  currentDirNode: VfsNode | null;
  vfs: Record<string, VfsNode>;
  onToggleTag: (path: string, tag: XdgTagId) => void;
  onOpenProperties: (node: VfsNode) => void;
  onSaveFileContent: (path: string, nextContent: string) => void;
}

export const InspectorPanel: React.FC<InspectorPanelProps> = ({
  width,
  selectedNodes,
  currentDirNode,
  vfs,
  onToggleTag,
  onOpenProperties,
  onSaveFileContent,
}) => {
  const [sha256, setSha256] = useState<string>('');
  const [copiedHash, setCopiedHash] = useState(false);
  const [editingText, setEditingText] = useState(false);
  const [textDraft, setTextDraft] = useState('');

  const primary = selectedNodes.length === 1 ? selectedNodes[0] : selectedNodes.length === 0 ? currentDirNode : null;

  useEffect(() => {
    setEditingText(false);
    setSha256('');
    if (primary && primary.kind === 'file') {
      setTextDraft(primary.content ?? '');
      let cancelled = false;
      computeSha256Hex(primary.content ?? primary.path).then((hex) => {
        if (!cancelled) setSha256(hex);
      });
      return () => {
        cancelled = true;
      };
    }
  }, [primary?.path, primary?.content, primary?.kind]);

  if (selectedNodes.length > 1) {
    const totalSize = selectedNodes.reduce((acc, n) => acc + (n.kind === 'directory' ? 0 : n.size), 0);
    const dirCount = selectedNodes.filter((n) => n.kind === 'directory').length;
    const fileCount = selectedNodes.length - dirCount;

    return (
      <aside
        aria-label="Selection Inspector"
        className="shrink-0 h-full overflow-y-auto k-scroll p-4 select-none"
        style={{ width: `${width}px`, backgroundColor: 'var(--k-sidebar)' }}
      >
        <div className="text-[13px] font-semibold" style={{ color: 'var(--k-text)' }}>
          {selectedNodes.length} items selected
        </div>
        <div className="mt-1 text-[12px] font-mono-tabular" style={{ color: 'var(--k-text-muted)' }}>
          {dirCount > 0 ? `${dirCount} folders` : ''}
          {dirCount > 0 && fileCount > 0 ? ' · ' : ''}
          {fileCount > 0 ? `${fileCount} files` : ''}
        </div>

        <div
          className="mt-4 pt-3 border-t space-y-2 text-[12px]"
          style={{ borderColor: 'var(--k-border-subtle)' }}
        >
          <div className="flex justify-between">
            <span style={{ color: 'var(--k-text-muted)' }}>Total size</span>
            <span className="font-mono-tabular" style={{ color: 'var(--k-text)' }}>
              {formatBytes(totalSize)}
            </span>
          </div>
        </div>
      </aside>
    );
  }

  if (!primary) return null;

  const isTextPreviewable =
    primary.kind === 'file' &&
    (primary.mimeType.startsWith('text/') || primary.mimeType === 'application/x-shellscript');
  const isSvg = primary.kind === 'file' && primary.mimeType === 'image/svg+xml' && Boolean(primary.content);

  const dirChildren =
    primary.kind === 'directory'
      ? Object.values(vfs).filter((n) => n.parentPath === primary.path)
      : [];

  return (
    <aside
      aria-label="Information and Preview Panel"
      className="shrink-0 h-full overflow-y-auto k-scroll flex flex-col"
      style={{ width: `${width}px`, backgroundColor: 'var(--k-sidebar)' }}
    >
      {/* Visual Preview Header */}
      <div className="p-4 border-b" style={{ borderColor: 'var(--k-border-subtle)' }}>
        <div
          className="w-full h-36 flex items-center justify-center overflow-hidden border"
          style={{
            backgroundColor: 'var(--k-window)',
            borderColor: 'var(--k-border-subtle)',
            borderRadius: 'var(--k-radius)',
          }}
        >
          {isSvg ? (
            <img
              src={`data:image/svg+xml;utf8,${encodeURIComponent(primary.content!)}`}
              alt={primary.name}
              className="w-full h-full object-contain p-2"
            />
          ) : isTextPreviewable && primary.content ? (
            <pre
              className="w-full h-full p-2.5 text-[10.5px] leading-relaxed font-mono-tabular overflow-hidden text-left whitespace-pre-wrap break-all"
              style={{ color: 'var(--k-text-secondary)' }}
            >
              {primary.content.slice(0, 420)}
            </pre>
          ) : (
            <FileIcon node={primary} size={52} />
          )}
        </div>

        <div className="mt-3 flex items-start justify-between gap-2">
          <div className="min-w-0">
            <h3 className="text-[13.5px] font-semibold break-all leading-snug" style={{ color: 'var(--k-text)' }}>
              {primary.name}
            </h3>
            <div className="mt-0.5 text-[11.5px]" style={{ color: 'var(--k-text-muted)' }}>
              {friendlyTypeLabel(primary)} · <span className="font-mono-tabular">{primary.mimeType}</span>
            </div>
          </div>
        </div>

        {/* Inline text quick-edit button */}
        {isTextPreviewable && (
          <div className="mt-3">
            {editingText ? (
              <div className="space-y-2">
                <textarea
                  value={textDraft}
                  onChange={(e) => setTextDraft(e.target.value)}
                  rows={7}
                  className="w-full p-2 text-[11.5px] font-mono-tabular border outline-none resize-y"
                  style={{
                    backgroundColor: 'var(--k-window)',
                    borderColor: 'var(--k-accent)',
                    color: 'var(--k-text)',
                    borderRadius: 'var(--k-radius)',
                  }}
                />
                <div className="flex items-center gap-2">
                  <button
                    type="button"
                    onClick={() => {
                      onSaveFileContent(primary.path, textDraft);
                      setEditingText(false);
                    }}
                    className="px-2.5 py-1 text-[11.5px] font-medium cursor-pointer"
                    style={{
                      borderRadius: 'var(--k-radius)',
                      backgroundColor: 'var(--k-accent)',
                      color: 'var(--k-accent-fg)',
                    }}
                  >
                    Save File
                  </button>
                  <button
                    type="button"
                    onClick={() => {
                      setTextDraft(primary.content ?? '');
                      setEditingText(false);
                    }}
                    className="px-2.5 py-1 text-[11.5px] border cursor-pointer"
                    style={{
                      borderRadius: 'var(--k-radius)',
                      borderColor: 'var(--k-border)',
                      color: 'var(--k-text-secondary)',
                    }}
                  >
                    Cancel
                  </button>
                </div>
              </div>
            ) : (
              <button
                type="button"
                onClick={() => setEditingText(true)}
                className="w-full px-2.5 py-1.5 text-[12px] font-medium flex items-center justify-center gap-1.5 border transition-colors cursor-pointer"
                style={{
                  borderRadius: 'var(--k-radius)',
                  borderColor: 'var(--k-border)',
                  backgroundColor: 'var(--k-elevated)',
                  color: 'var(--k-text)',
                }}
              >
                <FileCode2 size={13} />
                Quick Edit File
              </button>
            )}
          </div>
        )}
      </div>

      {/* Metadata key/value list */}
      <div className="p-4 space-y-2.5 text-[12px] border-b" style={{ borderColor: 'var(--k-border-subtle)' }}>
        <div className="flex justify-between gap-2">
          <span style={{ color: 'var(--k-text-muted)' }}>Size</span>
          <span className="font-mono-tabular" style={{ color: 'var(--k-text)' }}>
            {primary.kind === 'directory' ? `${dirChildren.length} items` : formatBytes(primary.size)}
          </span>
        </div>
        <div className="flex justify-between gap-2">
          <span style={{ color: 'var(--k-text-muted)' }}>Modified</span>
          <span className="font-mono-tabular" style={{ color: 'var(--k-text-secondary)' }}>
            {formatTimestamp(primary.modified)}
          </span>
        </div>
        <div className="flex justify-between gap-2">
          <span style={{ color: 'var(--k-text-muted)' }}>Permissions</span>
          <span className="font-mono-tabular" style={{ color: 'var(--k-text-secondary)' }}>
            {formatPosixMode(primary.mode, primary.kind)} ({formatOctalMode(primary.mode)})
          </span>
        </div>
        <div className="flex justify-between gap-2">
          <span style={{ color: 'var(--k-text-muted)' }}>Owner</span>
          <span className="font-mono-tabular" style={{ color: 'var(--k-text-secondary)' }}>
            {primary.owner}:{primary.group}
          </span>
        </div>

        {primary.symlinkTarget && (
          <div className="pt-1">
            <div className="text-[11px]" style={{ color: 'var(--k-text-muted)' }}>
              Symlink target
            </div>
            <div className="mt-0.5 font-mono-tabular text-[11.5px] break-all" style={{ color: 'var(--k-accent)' }}>
              {primary.symlinkTarget}
            </div>
          </div>
        )}

        {primary.trashMeta && (
          <div className="pt-1">
            <div className="text-[11px]" style={{ color: 'var(--k-text-muted)' }}>
              Original XDG path
            </div>
            <div className="mt-0.5 font-mono-tabular text-[11.5px] break-all" style={{ color: 'var(--k-warning)' }}>
              {primary.trashMeta.originalPath}
            </div>
          </div>
        )}

        {sha256 && (
          <div className="pt-1">
            <div className="flex items-center justify-between text-[11px]" style={{ color: 'var(--k-text-muted)' }}>
              <span>SHA-256 Checksum</span>
              <button
                type="button"
                onClick={() => {
                  navigator.clipboard?.writeText(sha256);
                  setCopiedHash(true);
                  setTimeout(() => setCopiedHash(false), 1500);
                }}
                className="flex items-center gap-1 cursor-pointer"
                style={{ color: 'var(--k-accent)' }}
              >
                {copiedHash ? <Check size={11} /> : <Copy size={11} />}
                <span>{copiedHash ? 'Copied' : 'Copy'}</span>
              </button>
            </div>
            <div
              className="mt-1 p-1.5 font-mono-tabular text-[10.5px] break-all border"
              style={{
                backgroundColor: 'var(--k-window)',
                borderColor: 'var(--k-border-subtle)',
                color: 'var(--k-text-secondary)',
                borderRadius: '4px',
              }}
            >
              {sha256}
            </div>
          </div>
        )}
      </div>

      {/* XDG Tags & Permissions Button */}
      <div className="p-4 space-y-3">
        <div>
          <div className="text-[11.5px] font-medium flex items-center gap-1.5 mb-2" style={{ color: 'var(--k-text-muted)' }}>
            <Tag size={12} />
            <span>XDG Tags</span>
          </div>
          <div className="flex flex-wrap gap-1.5">
            {XDG_TAGS.map((t) => {
              const active = primary.tags.includes(t.id);
              return (
                <button
                  key={t.id}
                  type="button"
                  onClick={() => onToggleTag(primary.path, t.id)}
                  className="px-2 py-1 text-[11.5px] border transition-colors cursor-pointer"
                  style={{
                    borderRadius: 'var(--k-radius)',
                    borderColor: active ? t.color : 'var(--k-border)',
                    backgroundColor: active ? `${t.color}24` : 'transparent',
                    color: active ? 'var(--k-text)' : 'var(--k-text-secondary)',
                  }}
                >
                  {t.label}
                </button>
              );
            })}
          </div>
        </div>

        <button
          type="button"
          onClick={() => onOpenProperties(primary)}
          className="w-full px-3 py-1.5 text-[12px] font-medium flex items-center justify-center gap-1.5 border transition-colors cursor-pointer"
          style={{
            borderRadius: 'var(--k-radius)',
            borderColor: 'var(--k-border)',
            backgroundColor: 'var(--k-elevated)',
            color: 'var(--k-text)',
          }}
        >
          <Shield size={13} />
          Edit Permissions & Properties
        </button>
      </div>
    </aside>
  );
};

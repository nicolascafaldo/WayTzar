import React, { useEffect, useState } from 'react';
import { AppWindow, Check, Info, Shield, X } from 'lucide-react';
import { XDG_DESKTOP_APPS } from '../data/initialVfs';
import { VfsNode } from '../types/waytzar';
import {
  computeSha256Hex,
  formatBytes,
  formatOctalMode,
  formatPosixMode,
  formatTimestamp,
  friendlyTypeLabel,
} from '../utils/vfsOps';
import { FileIcon } from './FileIcon';

interface PropertiesModalProps {
  node: VfsNode;
  onClose: () => void;
  onUpdateMode: (path: string, mode: number) => void;
  onRename: (oldPath: string, newName: string) => void;
}

export const PropertiesModal: React.FC<PropertiesModalProps> = ({
  node,
  onClose,
  onUpdateMode,
  onRename,
}) => {
  const [tab, setTab] = useState<'general' | 'permissions' | 'openwith'>('general');
  const [nameDraft, setNameDraft] = useState(node.name);
  const [mode, setMode] = useState(node.mode);
  const [sha, setSha] = useState('');
  const [defaultAppId, setDefaultAppId] = useState<string>(() => {
    const match = XDG_DESKTOP_APPS.find((a) => a.mimeTypes.includes(node.mimeType));
    return match?.id ?? XDG_DESKTOP_APPS[0].id;
  });

  useEffect(() => {
    if (node.kind === 'file') {
      computeSha256Hex(node.content ?? node.path).then(setSha);
    }
  }, [node]);

  const toggleBit = (bit: number) => {
    setMode((prev) => prev ^ bit);
  };

  const applyChanges = () => {
    if (mode !== node.mode) onUpdateMode(node.path, mode);
    if (nameDraft.trim() && nameDraft.trim() !== node.name) {
      onRename(node.path, nameDraft.trim());
    }
    onClose();
  };

  const permRows = [
    { label: 'Owner', sub: node.owner, r: 0o400, w: 0o200, x: 0o100 },
    { label: 'Group', sub: node.group, r: 0o040, w: 0o020, x: 0o010 },
    { label: 'Others', sub: 'world', r: 0o004, w: 0o002, x: 0o001 },
  ];

  return (
    <div
      className="fixed inset-0 z-50 flex items-center justify-center bg-black/55 p-4"
      onClick={onClose}
    >
      <div
        role="dialog"
        aria-modal="true"
        aria-label={`Properties for ${node.name}`}
        onClick={(e) => e.stopPropagation()}
        className="w-[500px] max-w-[94vw] min-w-[380px] min-h-[360px] resize border shadow-2xl overflow-hidden flex flex-col"
        style={{
          backgroundColor: 'var(--k-surface)',
          borderColor: 'var(--k-border)',
          borderRadius: 'calc(var(--k-radius) + 4px)',
        }}
      >
        {/* Title bar */}
        <div
          className="h-11 px-4 flex items-center justify-between border-b"
          style={{ backgroundColor: 'var(--k-toolbar)', borderColor: 'var(--k-border)' }}
        >
          <div className="flex items-center gap-2 min-w-0">
            <FileIcon node={node} size={17} />
            <span className="text-[13.5px] font-semibold truncate">{node.name} — Properties</span>
          </div>
          <button
            type="button"
            onClick={onClose}
            className="p-1 cursor-pointer"
            style={{ color: 'var(--k-text-muted)' }}
          >
            <X size={15} />
          </button>
        </div>

        {/* Tabs */}
        <div
          className="px-4 pt-2.5 flex items-center gap-1 border-b"
          style={{ borderColor: 'var(--k-border-subtle)' }}
        >
          {(
            [
              ['general', 'General', Info],
              ['permissions', 'Permissions (POSIX)', Shield],
              ['openwith', 'Open With (XDG)', AppWindow],
            ] as const
          ).map(([id, label, Icon]) => {
            const active = tab === id;
            return (
              <button
                key={id}
                type="button"
                onClick={() => setTab(id)}
                className="px-3 py-2 text-[12.5px] font-medium flex items-center gap-1.5 border-b-2 transition-colors cursor-pointer whitespace-nowrap"
                style={{
                  borderColor: active ? 'var(--k-accent)' : 'transparent',
                  color: active ? 'var(--k-text)' : 'var(--k-text-muted)',
                }}
              >
                <Icon size={13} />
                <span>{label}</span>
              </button>
            );
          })}
        </div>

        {/* Body */}
        <div className="p-5 min-h-[270px]">
          {tab === 'general' && (
            <div className="space-y-4">
              <div className="flex items-center gap-3">
                <FileIcon node={node} size={36} />
                <input
                  type="text"
                  aria-label="File name"
                  value={nameDraft}
                  onChange={(e) => setNameDraft(e.target.value)}
                  className="flex-1 px-2.5 py-1.5 text-[13px] border outline-none"
                  style={{
                    backgroundColor: 'var(--k-window)',
                    borderColor: 'var(--k-border)',
                    color: 'var(--k-text)',
                    borderRadius: 'var(--k-radius)',
                  }}
                />
              </div>

              <div
                className="pt-3 border-t space-y-2.5 text-[12.5px]"
                style={{ borderColor: 'var(--k-border-subtle)' }}
              >
                <div className="grid grid-cols-[110px_1fr] gap-2">
                  <span style={{ color: 'var(--k-text-muted)' }}>Type</span>
                  <span>
                    {friendlyTypeLabel(node)}{' '}
                    <span className="font-mono-tabular text-[11.5px]" style={{ color: 'var(--k-text-muted)' }}>
                      ({node.mimeType})
                    </span>
                  </span>
                </div>
                <div className="grid grid-cols-[110px_1fr] gap-2">
                  <span style={{ color: 'var(--k-text-muted)' }}>Location</span>
                  <span className="font-mono-tabular break-all">{node.parentPath ?? '/'}</span>
                </div>
                <div className="grid grid-cols-[110px_1fr] gap-2">
                  <span style={{ color: 'var(--k-text-muted)' }}>Size</span>
                  <span className="font-mono-tabular">
                    {formatBytes(node.size)} ({node.size.toLocaleString()} bytes)
                  </span>
                </div>
                <div className="grid grid-cols-[110px_1fr] gap-2">
                  <span style={{ color: 'var(--k-text-muted)' }}>Modified</span>
                  <span className="font-mono-tabular">{formatTimestamp(node.modified)}</span>
                </div>
                {sha && (
                  <div className="grid grid-cols-[110px_1fr] gap-2">
                    <span style={{ color: 'var(--k-text-muted)' }}>SHA-256</span>
                    <span
                      className="font-mono-tabular text-[11px] break-all"
                      style={{ color: 'var(--k-text-secondary)' }}
                    >
                      {sha}
                    </span>
                  </div>
                )}
              </div>
            </div>
          )}

          {tab === 'permissions' && (
            <div className="space-y-4">
              <div
                className="p-3 border flex items-center justify-between"
                style={{
                  backgroundColor: 'var(--k-window)',
                  borderColor: 'var(--k-border-subtle)',
                  borderRadius: 'var(--k-radius)',
                }}
              >
                <div>
                  <div className="text-[11px]" style={{ color: 'var(--k-text-muted)' }}>
                    POSIX Symbolic & Octal Mode
                  </div>
                  <div className="mt-0.5 text-[15px] font-mono-tabular font-semibold">
                    {formatPosixMode(mode, node.kind)}{' '}
                    <span style={{ color: 'var(--k-accent)' }}>{formatOctalMode(mode)}</span>
                  </div>
                </div>
                <label className="flex items-center gap-2 text-[12.5px] cursor-pointer">
                  <input
                    type="checkbox"
                    checked={(mode & 0o111) !== 0}
                    onChange={() => {
                      setMode((prev) => ((prev & 0o111) !== 0 ? prev & ~0o111 : prev | 0o111));
                    }}
                  />
                  <span>Is executable</span>
                </label>
              </div>

              <div className="border overflow-hidden" style={{ borderColor: 'var(--k-border-subtle)', borderRadius: 'var(--k-radius)' }}>
                <div
                  className="grid grid-cols-[1fr_72px_72px_72px] px-3 py-2 text-[11.5px] font-medium border-b"
                  style={{ backgroundColor: 'var(--k-toolbar)', borderColor: 'var(--k-border-subtle)', color: 'var(--k-text-muted)' }}
                >
                  <span>Entity</span>
                  <span className="text-center">Read</span>
                  <span className="text-center">Write</span>
                  <span className="text-center">Execute</span>
                </div>
                {permRows.map((row) => (
                  <div
                    key={row.label}
                    className="grid grid-cols-[1fr_72px_72px_72px] items-center px-3 py-2.5 text-[12.5px] border-b last:border-b-0"
                    style={{ borderColor: 'var(--k-border-subtle)' }}
                  >
                    <div>
                      <span className="font-medium">{row.label}</span>
                      <span className="ml-2 text-[11px] font-mono-tabular" style={{ color: 'var(--k-text-muted)' }}>
                        ({row.sub})
                      </span>
                    </div>
                    {[row.r, row.w, row.x].map((bit, i) => (
                      <div key={i} className="flex justify-center">
                        <input
                          type="checkbox"
                          checked={(mode & bit) !== 0}
                          onChange={() => toggleBit(bit)}
                          className="cursor-pointer"
                        />
                      </div>
                    ))}
                  </div>
                ))}
              </div>
            </div>
          )}

          {tab === 'openwith' && (
            <div className="space-y-2.5">
              <div className="text-[12px]" style={{ color: 'var(--k-text-muted)' }}>
                Select default XDG <span className="font-mono-tabular">.desktop</span> handler for{' '}
                <span className="font-mono-tabular" style={{ color: 'var(--k-text)' }}>
                  {node.mimeType}
                </span>
              </div>
              <div className="space-y-1.5">
                {XDG_DESKTOP_APPS.map((app) => {
                  const selected = defaultAppId === app.id;
                  return (
                    <button
                      key={app.id}
                      type="button"
                      onClick={() => setDefaultAppId(app.id)}
                      className="w-full px-3 py-2 flex items-center justify-between text-left border transition-colors cursor-pointer"
                      style={{
                        borderRadius: 'var(--k-radius)',
                        borderColor: selected ? 'var(--k-accent)' : 'var(--k-border-subtle)',
                        backgroundColor: selected ? 'var(--k-selected)' : 'var(--k-window)',
                      }}
                    >
                      <div>
                        <div className="text-[13px] font-medium">{app.name}</div>
                        <div className="text-[11px] font-mono-tabular" style={{ color: 'var(--k-text-muted)' }}>
                          {app.id} · Exec={app.exec}
                        </div>
                      </div>
                      {selected && <Check size={15} style={{ color: 'var(--k-accent)' }} />}
                    </button>
                  );
                })}
              </div>
            </div>
          )}
        </div>

        {/* Footer */}
        <div
          className="px-4 py-3 flex items-center justify-end gap-2 border-t"
          style={{ backgroundColor: 'var(--k-toolbar)', borderColor: 'var(--k-border)' }}
        >
          <button
            type="button"
            onClick={onClose}
            className="px-3.5 py-1.5 text-[12.5px] font-medium border cursor-pointer"
            style={{
              borderRadius: 'var(--k-radius)',
              borderColor: 'var(--k-border)',
              color: 'var(--k-text-secondary)',
            }}
          >
            Cancel
          </button>
          <button
            type="button"
            onClick={applyChanges}
            className="px-4 py-1.5 text-[12.5px] font-medium cursor-pointer"
            style={{
              borderRadius: 'var(--k-radius)',
              backgroundColor: 'var(--k-accent)',
              color: 'var(--k-accent-fg)',
            }}
          >
            Apply Changes
          </button>
        </div>
      </div>
    </div>
  );
};

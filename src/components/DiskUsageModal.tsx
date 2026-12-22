import React, { useMemo } from 'react';
import { HardDrive, X } from 'lucide-react';
import { VfsNode } from '../types/waytzar';
import { computeRecursiveSize, formatBytes } from '../utils/vfsOps';
import { FileIcon } from './FileIcon';

interface DiskUsageModalProps {
  dirPath: string;
  vfs: Record<string, VfsNode>;
  onNavigate: (path: string) => void;
  onClose: () => void;
}

export const DiskUsageModal: React.FC<DiskUsageModalProps> = ({
  dirPath,
  vfs,
  onNavigate,
  onClose,
}) => {
  const breakdown = useMemo(() => {
    const children = Object.values(vfs).filter((n) => n.parentPath === dirPath);
    const items = children.map((node) => ({
      node,
      bytes: computeRecursiveSize(vfs, node.path),
    }));
    items.sort((a, b) => b.bytes - a.bytes);
    const total = items.reduce((sum, i) => sum + i.bytes, 0);
    return { items, total };
  }, [dirPath, vfs]);

  return (
    <div
      className="fixed inset-0 z-50 flex items-center justify-center bg-black/55 p-4"
      onClick={onClose}
    >
      <div
        role="dialog"
        aria-modal="true"
        aria-label="Disk Usage Analyzer"
        onClick={(e) => e.stopPropagation()}
        className="w-[620px] max-w-[94vw] max-h-[80vh] min-w-[380px] min-h-[280px] resize overflow-hidden border shadow-2xl flex flex-col"
        style={{
          backgroundColor: 'var(--k-surface)',
          borderColor: 'var(--k-border)',
          borderRadius: 'calc(var(--k-radius) + 4px)',
        }}
      >
        <div
          className="h-11 px-4 flex items-center justify-between border-b shrink-0"
          style={{ backgroundColor: 'var(--k-toolbar)', borderColor: 'var(--k-border)' }}
        >
          <div className="flex items-center gap-2 min-w-0">
            <HardDrive size={15} style={{ color: 'var(--k-accent)' }} />
            <span className="text-[13.5px] font-semibold truncate">
              Disk Usage — <span className="font-mono-tabular">{dirPath}</span>
            </span>
          </div>
          <button type="button" onClick={onClose} className="p-1 cursor-pointer" style={{ color: 'var(--k-text-muted)' }}>
            <X size={15} />
          </button>
        </div>

        <div
          className="px-4 py-2.5 flex items-center justify-between text-[12px] border-b shrink-0"
          style={{ backgroundColor: 'var(--k-window)', borderColor: 'var(--k-border-subtle)' }}
        >
          <span style={{ color: 'var(--k-text-muted)' }}>
            {breakdown.items.length} entries analyzed recursively
          </span>
          <span className="font-mono-tabular font-semibold" style={{ color: 'var(--k-text)' }}>
            Total: {formatBytes(breakdown.total)}
          </span>
        </div>

        <div className="flex-1 overflow-y-auto k-scroll p-4 space-y-2.5">
          {breakdown.items.length === 0 ? (
            <div className="py-10 text-center text-[13px]" style={{ color: 'var(--k-text-muted)' }}>
              Directory is empty.
            </div>
          ) : (
            breakdown.items.map(({ node, bytes }) => {
              const pct = breakdown.total > 0 ? (bytes / breakdown.total) * 100 : 0;
              return (
                <button
                  key={node.path}
                  type="button"
                  onClick={() => {
                    if (node.kind === 'directory') {
                      onNavigate(node.path);
                      onClose();
                    }
                  }}
                  className="w-full p-2.5 text-left border transition-colors cursor-pointer block"
                  style={{
                    borderRadius: 'var(--k-radius)',
                    backgroundColor: 'var(--k-window)',
                    borderColor: 'var(--k-border-subtle)',
                  }}
                >
                  <div className="flex items-center justify-between gap-3 text-[12.5px]">
                    <div className="flex items-center gap-2 min-w-0">
                      <FileIcon node={node} size={15} />
                      <span className="truncate font-medium">{node.name}</span>
                    </div>
                    <div className="flex items-center gap-3 font-mono-tabular shrink-0 text-[12px]">
                      <span style={{ color: 'var(--k-text-muted)' }}>{pct.toFixed(1)}%</span>
                      <span style={{ color: 'var(--k-text)' }}>{formatBytes(bytes)}</span>
                    </div>
                  </div>
                  <div
                    className="mt-2 h-1.5 w-full rounded-full overflow-hidden"
                    style={{ backgroundColor: 'var(--k-border)' }}
                  >
                    <div
                      className="h-full rounded-full"
                      style={{
                        width: `${Math.max(pct, bytes > 0 ? 1.5 : 0)}%`,
                        backgroundColor: node.kind === 'directory' ? 'var(--k-folder)' : 'var(--k-accent)',
                      }}
                    />
                  </div>
                </button>
              );
            })
          )}
        </div>
      </div>
    </div>
  );
};

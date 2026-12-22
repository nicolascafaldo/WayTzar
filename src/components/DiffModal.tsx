import React, { useMemo } from 'react';
import { FileDiff, X } from 'lucide-react';
import { VfsNode } from '../types/waytzar';
import { computeLineDiff, formatBytes } from '../utils/vfsOps';

interface DiffModalProps {
  leftNode: VfsNode;
  rightNode: VfsNode;
  onClose: () => void;
}

export const DiffModal: React.FC<DiffModalProps> = ({ leftNode, rightNode, onClose }) => {
  const diffLines = useMemo(
    () => computeLineDiff(leftNode.content ?? '', rightNode.content ?? ''),
    [leftNode.content, rightNode.content]
  );

  const addedCount = diffLines.filter((l) => l.kind === 'added').length;
  const removedCount = diffLines.filter((l) => l.kind === 'removed').length;

  return (
    <div
      className="fixed inset-0 z-50 flex items-center justify-center bg-black/55 p-4"
      onClick={onClose}
    >
      <div
        role="dialog"
        aria-modal="true"
        aria-label="Compare Files"
        onClick={(e) => e.stopPropagation()}
        className="w-[820px] max-w-[95vw] h-[72vh] min-w-[460px] min-h-[320px] resize overflow-hidden border shadow-2xl flex flex-col"
        style={{
          backgroundColor: 'var(--k-surface)',
          borderColor: 'var(--k-border)',
          borderRadius: 'calc(var(--k-radius) + 4px)',
        }}
      >
        <div
          className="h-11 px-4 flex items-center justify-between gap-4 border-b shrink-0"
          style={{ backgroundColor: 'var(--k-toolbar)', borderColor: 'var(--k-border)' }}
        >
          <div className="flex items-center gap-2 min-w-0">
            <FileDiff size={15} style={{ color: 'var(--k-accent)' }} />
            <span className="text-[13.5px] font-semibold truncate">
              Compare: {leftNode.name} vs {rightNode.name}
            </span>
          </div>
          <div className="flex items-center gap-3 shrink-0 text-[12px] font-mono-tabular">
            <span style={{ color: 'var(--k-success)' }}>+{addedCount}</span>
            <span style={{ color: 'var(--k-danger)' }}>-{removedCount}</span>
            <button type="button" onClick={onClose} className="p-1 cursor-pointer" style={{ color: 'var(--k-text-muted)' }}>
              <X size={15} />
            </button>
          </div>
        </div>

        <div
          className="px-4 py-2 grid grid-cols-2 gap-4 text-[11.5px] font-mono-tabular border-b shrink-0"
          style={{ backgroundColor: 'var(--k-window)', borderColor: 'var(--k-border-subtle)', color: 'var(--k-text-muted)' }}
        >
          <div className="truncate">
            A: {leftNode.path} ({formatBytes(leftNode.size)})
          </div>
          <div className="truncate">
            B: {rightNode.path} ({formatBytes(rightNode.size)})
          </div>
        </div>

        <div className="flex-1 overflow-auto k-scroll font-mono-tabular text-[12px]" style={{ backgroundColor: 'var(--k-window)' }}>
          {diffLines.map((line, idx) => {
            const bg =
              line.kind === 'added'
                ? 'rgba(63, 185, 80, 0.14)'
                : line.kind === 'removed'
                ? 'rgba(229, 83, 75, 0.14)'
                : 'transparent';
            const sign = line.kind === 'added' ? '+' : line.kind === 'removed' ? '-' : ' ';
            const signColor =
              line.kind === 'added'
                ? 'var(--k-success)'
                : line.kind === 'removed'
                ? 'var(--k-danger)'
                : 'var(--k-text-muted)';

            return (
              <div
                key={idx}
                className="grid grid-cols-[44px_44px_20px_1fr] px-2 py-0.5 leading-relaxed"
                style={{ backgroundColor: bg }}
              >
                <span className="text-right pr-2 select-none opacity-45">{line.leftNum ?? ''}</span>
                <span className="text-right pr-2 select-none opacity-45">{line.rightNum ?? ''}</span>
                <span className="text-center font-semibold select-none" style={{ color: signColor }}>
                  {sign}
                </span>
                <span className="whitespace-pre-wrap break-all" style={{ color: 'var(--k-text)' }}>
                  {line.text}
                </span>
              </div>
            );
          })}
        </div>
      </div>
    </div>
  );
};

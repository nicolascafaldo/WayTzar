import React, { useMemo, useState } from 'react';
import { CheckSquare, X } from 'lucide-react';
import { VfsNode } from '../types/waytzar';
import { globToRegExp } from '../utils/vfsOps';

interface PatternSelectModalProps {
  entries: VfsNode[];
  onApply: (matchedPaths: string[], mode: 'select' | 'deselect') => void;
  onClose: () => void;
}

export const PatternSelectModal: React.FC<PatternSelectModalProps> = ({
  entries,
  onApply,
  onClose,
}) => {
  const [pattern, setPattern] = useState('*.cpp');
  const [caseSensitive, setCaseSensitive] = useState(false);

  const matched = useMemo(() => {
    if (!pattern.trim()) return [];
    const rx = globToRegExp(pattern.trim(), caseSensitive);
    return entries.filter((n) => rx.test(n.name));
  }, [entries, pattern, caseSensitive]);

  return (
    <div
      className="fixed inset-0 z-50 flex items-center justify-center bg-black/55 p-4"
      onClick={onClose}
    >
      <div
        role="dialog"
        aria-modal="true"
        aria-label="Select Items Matching Pattern"
        onClick={(e) => e.stopPropagation()}
        className="w-full max-w-[440px] border shadow-2xl overflow-hidden"
        style={{
          backgroundColor: 'var(--k-surface)',
          borderColor: 'var(--k-border)',
          borderRadius: 'calc(var(--k-radius) + 4px)',
        }}
      >
        <div
          className="h-11 px-4 flex items-center justify-between border-b"
          style={{ backgroundColor: 'var(--k-toolbar)', borderColor: 'var(--k-border)' }}
        >
          <div className="flex items-center gap-2 text-[13.5px] font-semibold">
            <CheckSquare size={15} style={{ color: 'var(--k-accent)' }} />
            <span>Select Items Matching Pattern</span>
          </div>
          <button type="button" onClick={onClose} className="p-1 cursor-pointer" style={{ color: 'var(--k-text-muted)' }}>
            <X size={15} />
          </button>
        </div>

        <form
          onSubmit={(e) => {
            e.preventDefault();
            onApply(
              matched.map((m) => m.path),
              'select'
            );
            onClose();
          }}
          className="p-4 space-y-3"
        >
          <label className="block space-y-1.5">
            <span className="text-[12px]" style={{ color: 'var(--k-text-secondary)' }}>
              Glob pattern (supports <span className="font-mono-tabular">*</span> and{' '}
              <span className="font-mono-tabular">?</span>)
            </span>
            <input
              autoFocus
              type="text"
              value={pattern}
              onChange={(e) => setPattern(e.target.value)}
              className="w-full px-2.5 py-1.5 text-[13px] font-mono-tabular border outline-none"
              style={{
                backgroundColor: 'var(--k-window)',
                borderColor: 'var(--k-accent)',
                color: 'var(--k-text)',
                borderRadius: 'var(--k-radius)',
              }}
            />
          </label>

          <div className="flex items-center justify-between text-[12px]">
            <label className="flex items-center gap-2 cursor-pointer" style={{ color: 'var(--k-text-secondary)' }}>
              <input
                type="checkbox"
                checked={caseSensitive}
                onChange={(e) => setCaseSensitive(e.target.checked)}
              />
              <span>Case sensitive</span>
            </label>
            <span className="font-mono-tabular" style={{ color: 'var(--k-accent)' }}>
              {matched.length} matching item{matched.length === 1 ? '' : 's'}
            </span>
          </div>

          <div className="pt-2 flex items-center justify-end gap-2">
            <button
              type="button"
              onClick={() => {
                onApply(
                  matched.map((m) => m.path),
                  'deselect'
                );
                onClose();
              }}
              className="px-3 py-1.5 text-[12px] border cursor-pointer"
              style={{
                borderRadius: 'var(--k-radius)',
                borderColor: 'var(--k-border)',
                color: 'var(--k-text-secondary)',
              }}
            >
              Deselect Matching
            </button>
            <button
              type="submit"
              className="px-3.5 py-1.5 text-[12px] font-medium cursor-pointer"
              style={{
                borderRadius: 'var(--k-radius)',
                backgroundColor: 'var(--k-accent)',
                color: 'var(--k-accent-fg)',
              }}
            >
              Select Matching
            </button>
          </div>
        </form>
      </div>
    </div>
  );
};

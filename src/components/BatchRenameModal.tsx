import React, { useMemo, useState } from 'react';
import { ArrowRight, SlidersHorizontal, X } from 'lucide-react';
import { BatchRenameRule, VfsNode } from '../types/waytzar';
import { previewBatchRename } from '../utils/vfsOps';

interface BatchRenameModalProps {
  nodes: VfsNode[];
  onClose: () => void;
  onApply: (pairs: Array<{ oldPath: string; newName: string }>) => void;
}

export const BatchRenameModal: React.FC<BatchRenameModalProps> = ({
  nodes,
  onClose,
  onApply,
}) => {
  const [rule, setRule] = useState<BatchRenameRule>({
    pattern: '{name}_{n:03}{ext}',
    find: '',
    replace: '',
    caseTransform: 'none',
    startIndex: 1,
  });

  const previews = useMemo(() => previewBatchRename(nodes, rule), [nodes, rule]);

  return (
    <div
      className="fixed inset-0 z-50 flex items-center justify-center bg-black/55 p-4"
      onClick={onClose}
    >
      <div
        role="dialog"
        aria-modal="true"
        aria-label="Batch Rename"
        onClick={(e) => e.stopPropagation()}
        className="w-[600px] max-w-[94vw] min-w-[420px] min-h-[340px] resize border shadow-2xl overflow-hidden flex flex-col"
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
            <SlidersHorizontal size={15} style={{ color: 'var(--k-accent)' }} />
            <span>Batch Rename ({nodes.length} items)</span>
          </div>
          <button type="button" onClick={onClose} className="p-1 cursor-pointer" style={{ color: 'var(--k-text-muted)' }}>
            <X size={15} />
          </button>
        </div>

        <div className="p-4 space-y-4">
          <div className="grid grid-cols-1 sm:grid-cols-2 gap-3">
            <label className="block space-y-1">
              <span className="text-[11.5px]" style={{ color: 'var(--k-text-muted)' }}>
                Pattern tokens: <span className="font-mono-tabular">{'{name}'} {'{n:03}'} {'{ext}'}</span>
              </span>
              <input
                type="text"
                value={rule.pattern}
                onChange={(e) => setRule({ ...rule, pattern: e.target.value })}
                className="w-full px-2.5 py-1.5 text-[12.5px] font-mono-tabular border outline-none"
                style={{
                  backgroundColor: 'var(--k-window)',
                  borderColor: 'var(--k-border)',
                  color: 'var(--k-text)',
                  borderRadius: 'var(--k-radius)',
                }}
              />
            </label>

            <label className="block space-y-1">
              <span className="text-[11.5px]" style={{ color: 'var(--k-text-muted)' }}>
                Case & Counter Start
              </span>
              <div className="flex items-center gap-2">
                <select
                  value={rule.caseTransform}
                  onChange={(e) =>
                    setRule({ ...rule, caseTransform: e.target.value as BatchRenameRule['caseTransform'] })
                  }
                  className="flex-1 px-2 py-1.5 text-[12.5px] border outline-none"
                  style={{
                    backgroundColor: 'var(--k-window)',
                    borderColor: 'var(--k-border)',
                    color: 'var(--k-text)',
                    borderRadius: 'var(--k-radius)',
                  }}
                >
                  <option value="none">Keep Case</option>
                  <option value="lower">lowercase</option>
                  <option value="upper">UPPERCASE</option>
                </select>
                <input
                  type="number"
                  min={0}
                  value={rule.startIndex}
                  onChange={(e) => setRule({ ...rule, startIndex: Number(e.target.value) || 0 })}
                  className="w-20 px-2 py-1.5 text-[12.5px] font-mono-tabular border outline-none"
                  style={{
                    backgroundColor: 'var(--k-window)',
                    borderColor: 'var(--k-border)',
                    color: 'var(--k-text)',
                    borderRadius: 'var(--k-radius)',
                  }}
                />
              </div>
            </label>

            <label className="block space-y-1">
              <span className="text-[11.5px]" style={{ color: 'var(--k-text-muted)' }}>Find in stem</span>
              <input
                type="text"
                placeholder="e.g. old-"
                value={rule.find}
                onChange={(e) => setRule({ ...rule, find: e.target.value })}
                className="w-full px-2.5 py-1.5 text-[12.5px] font-mono-tabular border outline-none"
                style={{
                  backgroundColor: 'var(--k-window)',
                  borderColor: 'var(--k-border)',
                  color: 'var(--k-text)',
                  borderRadius: 'var(--k-radius)',
                }}
              />
            </label>

            <label className="block space-y-1">
              <span className="text-[11.5px]" style={{ color: 'var(--k-text-muted)' }}>Replace with</span>
              <input
                type="text"
                placeholder="e.g. new-"
                value={rule.replace}
                onChange={(e) => setRule({ ...rule, replace: e.target.value })}
                className="w-full px-2.5 py-1.5 text-[12.5px] font-mono-tabular border outline-none"
                style={{
                  backgroundColor: 'var(--k-window)',
                  borderColor: 'var(--k-border)',
                  color: 'var(--k-text)',
                  borderRadius: 'var(--k-radius)',
                }}
              />
            </label>
          </div>

          {/* Live Preview */}
          <div
            className="border max-h-[210px] overflow-y-auto k-scroll"
            style={{
              backgroundColor: 'var(--k-window)',
              borderColor: 'var(--k-border-subtle)',
              borderRadius: 'var(--k-radius)',
            }}
          >
            {previews.map((p) => (
              <div
                key={p.node.path}
                className="px-3 py-1.5 grid grid-cols-[1fr_20px_1fr] items-center gap-2 text-[12px] font-mono-tabular border-b last:border-b-0"
                style={{ borderColor: 'var(--k-border-subtle)' }}
              >
                <span className="truncate" style={{ color: 'var(--k-text-muted)' }}>
                  {p.from}
                </span>
                <ArrowRight size={12} className="mx-auto opacity-50" />
                <span className="truncate font-medium" style={{ color: 'var(--k-accent)' }}>
                  {p.to}
                </span>
              </div>
            ))}
          </div>
        </div>

        <div
          className="px-4 py-3 flex items-center justify-end gap-2 border-t"
          style={{ backgroundColor: 'var(--k-toolbar)', borderColor: 'var(--k-border)' }}
        >
          <button
            type="button"
            onClick={onClose}
            className="px-3.5 py-1.5 text-[12.5px] border cursor-pointer"
            style={{ borderRadius: 'var(--k-radius)', borderColor: 'var(--k-border)', color: 'var(--k-text-secondary)' }}
          >
            Cancel
          </button>
          <button
            type="button"
            onClick={() => {
              onApply(previews.map((p) => ({ oldPath: p.node.path, newName: p.to })));
              onClose();
            }}
            className="px-4 py-1.5 text-[12.5px] font-medium cursor-pointer"
            style={{
              borderRadius: 'var(--k-radius)',
              backgroundColor: 'var(--k-accent)',
              color: 'var(--k-accent-fg)',
            }}
          >
            Rename {nodes.length} Items
          </button>
        </div>
      </div>
    </div>
  );
};

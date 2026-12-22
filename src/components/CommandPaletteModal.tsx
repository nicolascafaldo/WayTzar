import React, { useEffect, useMemo, useState } from 'react';
import { Command, Search } from 'lucide-react';

export interface PaletteCommand {
  id: string;
  label: string;
  category: string;
  shortcut?: string;
  run: () => void;
}

interface CommandPaletteModalProps {
  commands: PaletteCommand[];
  onClose: () => void;
}

export const CommandPaletteModal: React.FC<CommandPaletteModalProps> = ({
  commands,
  onClose,
}) => {
  const [query, setQuery] = useState('');
  const [activeIdx, setActiveIdx] = useState(0);

  const filtered = useMemo(() => {
    const q = query.trim().toLowerCase();
    if (!q) return commands;
    return commands.filter(
      (c) =>
        c.label.toLowerCase().includes(q) ||
        c.category.toLowerCase().includes(q)
    );
  }, [commands, query]);

  useEffect(() => {
    setActiveIdx(0);
  }, [query]);

  const execute = (cmd: PaletteCommand | undefined) => {
    if (!cmd) return;
    cmd.run();
    onClose();
  };

  return (
    <div
      className="fixed inset-0 z-50 flex items-start justify-center bg-black/50 pt-[12vh] p-4"
      onClick={onClose}
    >
      <div
        role="dialog"
        aria-modal="true"
        aria-label="Command Palette"
        onClick={(e) => e.stopPropagation()}
        className="w-full max-w-[540px] border shadow-2xl overflow-hidden"
        style={{
          backgroundColor: 'var(--k-surface)',
          borderColor: 'var(--k-border)',
          borderRadius: 'calc(var(--k-radius) + 4px)',
        }}
      >
        <div
          className="h-11 px-3.5 flex items-center gap-2.5 border-b"
          style={{ backgroundColor: 'var(--k-window)', borderColor: 'var(--k-border)' }}
        >
          <Search size={15} style={{ color: 'var(--k-accent)' }} />
          <input
            autoFocus
            type="text"
            placeholder="Run any Waytzar, Dolphin, or Explorer command..."
            value={query}
            onChange={(e) => setQuery(e.target.value)}
            onKeyDown={(e) => {
              if (e.key === 'Escape') onClose();
              else if (e.key === 'ArrowDown') {
                e.preventDefault();
                setActiveIdx((i) => Math.min(i + 1, Math.max(0, filtered.length - 1)));
              } else if (e.key === 'ArrowUp') {
                e.preventDefault();
                setActiveIdx((i) => Math.max(0, i - 1));
              } else if (e.key === 'Enter') {
                e.preventDefault();
                execute(filtered[activeIdx]);
              }
            }}
            className="flex-1 bg-transparent outline-none text-[13.5px]"
            style={{ color: 'var(--k-text)' }}
          />
          <span className="text-[11px] font-mono-tabular" style={{ color: 'var(--k-text-muted)' }}>
            Esc
          </span>
        </div>

        <div className="max-h-[340px] overflow-y-auto k-scroll p-1.5">
          {filtered.length === 0 ? (
            <div className="py-8 text-center text-[12.5px]" style={{ color: 'var(--k-text-muted)' }}>
              No matching commands
            </div>
          ) : (
            filtered.map((cmd, idx) => {
              const active = idx === activeIdx;
              return (
                <button
                  key={cmd.id}
                  type="button"
                  onMouseEnter={() => setActiveIdx(idx)}
                  onClick={() => execute(cmd)}
                  className="w-full px-3 py-2 flex items-center justify-between gap-4 text-left text-[12.5px] transition-colors cursor-pointer"
                  style={{
                    borderRadius: 'var(--k-radius)',
                    backgroundColor: active ? 'var(--k-selected)' : 'transparent',
                    color: 'var(--k-text)',
                  }}
                >
                  <div className="flex items-center gap-2.5 min-w-0">
                    <Command size={13} className="shrink-0 opacity-55" />
                    <span className="truncate font-medium">{cmd.label}</span>
                    <span className="text-[11px] shrink-0" style={{ color: 'var(--k-text-muted)' }}>
                      {cmd.category}
                    </span>
                  </div>
                  {cmd.shortcut && (
                    <span className="text-[11px] font-mono-tabular shrink-0" style={{ color: 'var(--k-text-muted)' }}>
                      {cmd.shortcut}
                    </span>
                  )}
                </button>
              );
            })
          )}
        </div>
      </div>
    </div>
  );
};

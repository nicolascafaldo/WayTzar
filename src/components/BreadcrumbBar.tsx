import React, { useEffect, useRef, useState } from 'react';
import {
  ArrowLeft,
  ArrowRight,
  ArrowUp,
  ChevronRight,
  FolderSearch,
  RefreshCw,
  Search,
  X,
} from 'lucide-react';
import { normalizePath } from '../utils/vfsOps';

interface BreadcrumbBarProps {
  path: string;
  canBack: boolean;
  canForward: boolean;
  canUp: boolean;
  filterQuery: string;
  searchRecursive: boolean;
  focusPathTrigger: number;
  focusSearchTrigger: number;
  onBack: () => void;
  onForward: () => void;
  onUp: () => void;
  onRefresh: () => void;
  onNavigate: (path: string) => void;
  onFilterChange: (q: string) => void;
  onToggleRecursive: () => void;
}

export const BreadcrumbBar: React.FC<BreadcrumbBarProps> = ({
  path,
  canBack,
  canForward,
  canUp,
  filterQuery,
  searchRecursive,
  focusPathTrigger,
  focusSearchTrigger,
  onBack,
  onForward,
  onUp,
  onRefresh,
  onNavigate,
  onFilterChange,
  onToggleRecursive,
}) => {
  const [editingPath, setEditingPath] = useState(false);
  const [draftPath, setDraftPath] = useState(path);
  const pathInputRef = useRef<HTMLInputElement>(null);
  const searchInputRef = useRef<HTMLInputElement>(null);

  useEffect(() => {
    setDraftPath(path);
  }, [path]);

  useEffect(() => {
    if (focusPathTrigger > 0) {
      setEditingPath(true);
      setDraftPath(path);
      setTimeout(() => {
        pathInputRef.current?.focus();
        pathInputRef.current?.select();
      }, 10);
    }
  }, [focusPathTrigger, path]);

  useEffect(() => {
    if (focusSearchTrigger > 0) {
      searchInputRef.current?.focus();
      searchInputRef.current?.select();
    }
  }, [focusSearchTrigger]);

  const segments = path === '/' ? [] : path.split('/').filter(Boolean);

  const commitPath = () => {
    const normalized = normalizePath(draftPath);
    setEditingPath(false);
    onNavigate(normalized);
  };

  return (
    <div
      className="h-10 px-2.5 flex items-center gap-2 border-b shrink-0"
      style={{
        backgroundColor: 'var(--k-surface)',
        borderColor: 'var(--k-border)',
      }}
    >
      {/* Navigation controls */}
      <div className="flex items-center gap-0.5 shrink-0">
        <button
          type="button"
          title="Back (Alt+Left)"
          disabled={!canBack}
          onClick={onBack}
          className="p-1.5 transition-colors cursor-pointer disabled:opacity-30 disabled:cursor-not-allowed"
          style={{ borderRadius: 'var(--k-radius)', color: 'var(--k-text-secondary)' }}
          onMouseEnter={(e) => {
            if (canBack) e.currentTarget.style.backgroundColor = 'var(--k-hover)';
          }}
          onMouseLeave={(e) => (e.currentTarget.style.backgroundColor = 'transparent')}
        >
          <ArrowLeft size={15} />
        </button>
        <button
          type="button"
          title="Forward (Alt+Right)"
          disabled={!canForward}
          onClick={onForward}
          className="p-1.5 transition-colors cursor-pointer disabled:opacity-30 disabled:cursor-not-allowed"
          style={{ borderRadius: 'var(--k-radius)', color: 'var(--k-text-secondary)' }}
          onMouseEnter={(e) => {
            if (canForward) e.currentTarget.style.backgroundColor = 'var(--k-hover)';
          }}
          onMouseLeave={(e) => (e.currentTarget.style.backgroundColor = 'transparent')}
        >
          <ArrowRight size={15} />
        </button>
        <button
          type="button"
          title="Up one directory (Alt+Up)"
          disabled={!canUp}
          onClick={onUp}
          className="p-1.5 transition-colors cursor-pointer disabled:opacity-30 disabled:cursor-not-allowed"
          style={{ borderRadius: 'var(--k-radius)', color: 'var(--k-text-secondary)' }}
          onMouseEnter={(e) => {
            if (canUp) e.currentTarget.style.backgroundColor = 'var(--k-hover)';
          }}
          onMouseLeave={(e) => (e.currentTarget.style.backgroundColor = 'transparent')}
        >
          <ArrowUp size={15} />
        </button>
        <button
          type="button"
          title="Refresh directory (F5)"
          onClick={onRefresh}
          className="p-1.5 transition-colors cursor-pointer"
          style={{ borderRadius: 'var(--k-radius)', color: 'var(--k-text-secondary)' }}
          onMouseEnter={(e) => (e.currentTarget.style.backgroundColor = 'var(--k-hover)')}
          onMouseLeave={(e) => (e.currentTarget.style.backgroundColor = 'transparent')}
        >
          <RefreshCw size={14} />
        </button>
      </div>

      {/* Windows Explorer + Linux POSIX Breadcrumb / Editable Address Bar */}
      <div
        className="flex-1 min-w-0 h-7 px-2 flex items-center border transition-colors overflow-hidden"
        style={{
          backgroundColor: 'var(--k-window)',
          borderColor: editingPath ? 'var(--k-accent)' : 'var(--k-border)',
          borderRadius: 'var(--k-radius)',
        }}
        onClick={() => {
          if (!editingPath) {
            setEditingPath(true);
            setDraftPath(path);
            setTimeout(() => {
              pathInputRef.current?.focus();
              pathInputRef.current?.select();
            }, 10);
          }
        }}
      >
        {editingPath ? (
          <input
            ref={pathInputRef}
            type="text"
            aria-label="POSIX directory path"
            value={draftPath}
            onChange={(e) => setDraftPath(e.target.value)}
            onBlur={() => setEditingPath(false)}
            onKeyDown={(e) => {
              if (e.key === 'Enter') {
                e.preventDefault();
                commitPath();
              } else if (e.key === 'Escape') {
                setEditingPath(false);
                setDraftPath(path);
              }
            }}
            className="w-full bg-transparent outline-none text-[12.5px] font-mono-tabular"
            style={{ color: 'var(--k-text)' }}
          />
        ) : (
          <div className="flex items-center gap-0.5 overflow-x-auto no-scrollbar w-full">
            <button
              type="button"
              onClick={(e) => {
                e.stopPropagation();
                onNavigate('/');
              }}
              className="px-1.5 py-0.5 text-[12px] font-mono-tabular transition-colors cursor-pointer whitespace-nowrap shrink-0"
              style={{
                color: segments.length === 0 ? 'var(--k-text)' : 'var(--k-text-secondary)',
                borderRadius: '4px',
              }}
              onMouseEnter={(e) => (e.currentTarget.style.backgroundColor = 'var(--k-hover)')}
              onMouseLeave={(e) => (e.currentTarget.style.backgroundColor = 'transparent')}
            >
              /
            </button>
            {segments.map((seg, idx) => {
              const target = '/' + segments.slice(0, idx + 1).join('/');
              const isLast = idx === segments.length - 1;
              return (
                <React.Fragment key={target}>
                  <ChevronRight size={12} className="shrink-0 opacity-45" />
                  <button
                    type="button"
                    onClick={(e) => {
                      e.stopPropagation();
                      onNavigate(target);
                    }}
                    className="px-1.5 py-0.5 text-[12.5px] transition-colors cursor-pointer whitespace-nowrap shrink-0"
                    style={{
                      color: isLast ? 'var(--k-text)' : 'var(--k-text-secondary)',
                      fontWeight: isLast ? 600 : 400,
                      borderRadius: '4px',
                    }}
                    onMouseEnter={(e) => (e.currentTarget.style.backgroundColor = 'var(--k-hover)')}
                    onMouseLeave={(e) => (e.currentTarget.style.backgroundColor = 'transparent')}
                  >
                    {seg}
                  </button>
                </React.Fragment>
              );
            })}
          </div>
        )}
      </div>

      {/* Live Search & Filter Box */}
      <div
        className="w-[240px] lg:w-[270px] shrink-0 h-7 px-2 flex items-center gap-1.5 border"
        style={{
          backgroundColor: 'var(--k-window)',
          borderColor: filterQuery ? 'var(--k-accent)' : 'var(--k-border)',
          borderRadius: 'var(--k-radius)',
        }}
      >
        <Search size={13} className="shrink-0" style={{ color: 'var(--k-text-muted)' }} />
        <input
          ref={searchInputRef}
          type="text"
          aria-label="Filter or search files"
          placeholder={searchRecursive ? 'Search subfolders...' : 'Filter folder (Ctrl+F)'}
          value={filterQuery}
          onChange={(e) => onFilterChange(e.target.value)}
          className="w-full min-w-0 bg-transparent outline-none text-[12.5px]"
          style={{ color: 'var(--k-text)' }}
        />
        {filterQuery && (
          <button
            type="button"
            title="Clear filter"
            onClick={() => onFilterChange('')}
            className="p-0.5 cursor-pointer"
            style={{ color: 'var(--k-text-muted)' }}
          >
            <X size={12} />
          </button>
        )}
        <button
          type="button"
          title={searchRecursive ? 'Searching recursively in subfolders' : 'Toggle recursive subfolder search'}
          onClick={onToggleRecursive}
          className="p-1 transition-colors cursor-pointer shrink-0"
          style={{
            borderRadius: '4px',
            backgroundColor: searchRecursive ? 'var(--k-accent-soft)' : 'transparent',
            color: searchRecursive ? 'var(--k-accent)' : 'var(--k-text-muted)',
          }}
        >
          <FolderSearch size={13} />
        </button>
      </div>
    </div>
  );
};

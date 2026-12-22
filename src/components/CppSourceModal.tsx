import React, { useState } from 'react';
import { Check, Code2, Copy, Download, FileCode2, X } from 'lucide-react';
import {
  buildCppProjectZipBlob,
  CPP_PROJECT_FILES,
  CppSourceFile,
  triggerDownloadBlob,
} from '../data/cppProjectFiles';
import { themeToToml } from '../data/themes';
import { ThemeConfig } from '../types/waytzar';

interface CppSourceModalProps {
  activeTheme: ThemeConfig;
  onClose: () => void;
}

const CATEGORIES: CppSourceFile['category'][] = [
  'Fedora 45 & Packaging',
  'Build & Docs',
  'Wayland & wlroots',
  'EGL / GLES3 Renderer',
  'XDG & Themes',
  'VFS & UI Shell',
];

const FEDORA_INSTALL_CMD = 'unzip waytzar-fedora.zip && cd waytzar && ./install.sh';

export const CppSourceModal: React.FC<CppSourceModalProps> = ({ activeTheme, onClose }) => {
  const [selectedFile, setSelectedFile] = useState<CppSourceFile>(CPP_PROJECT_FILES[0]);
  const [copied, setCopied] = useState(false);
  const [copiedCmd, setCopiedCmd] = useState(false);

  const handleDownloadZip = () => {
    const blob = buildCppProjectZipBlob({
      filename: `${activeTheme.id}.toml`,
      content: themeToToml(activeTheme),
    });
    triggerDownloadBlob(blob, 'waytzar-fedora.zip');
  };

  return (
    <div
      className="fixed inset-0 z-50 flex items-center justify-center bg-black/60 p-4"
      onClick={onClose}
    >
      <div
        role="dialog"
        aria-modal="true"
        aria-label="Native C++20 Wayland Source & Fedora Packaging"
        onClick={(e) => e.stopPropagation()}
        className="w-[1160px] max-w-[96vw] h-[86vh] min-w-[640px] min-h-[420px] resize border shadow-2xl flex flex-col overflow-hidden"
        style={{
          backgroundColor: 'var(--k-surface)',
          borderColor: 'var(--k-border)',
          borderRadius: 'calc(var(--k-radius) + 4px)',
        }}
      >
        {/* Top bar */}
        <div
          className="h-12 px-4 flex items-center justify-between gap-4 border-b shrink-0"
          style={{ backgroundColor: 'var(--k-toolbar)', borderColor: 'var(--k-border)' }}
        >
          <div className="flex items-center gap-2.5 min-w-0">
            <Code2 size={16} style={{ color: 'var(--k-accent)' }} />
            <span className="text-[14px] font-semibold font-display truncate">
              Fedora Native C++20 Build & Installer Source (Wayland · wlroots · EGL/GLES3 · XDG)
            </span>
          </div>
          <div className="flex items-center gap-2 shrink-0">
            <button
              type="button"
              onClick={handleDownloadZip}
              className="px-3.5 py-1.5 text-[12px] font-medium flex items-center gap-1.5 cursor-pointer whitespace-nowrap"
              style={{
                borderRadius: 'var(--k-radius)',
                backgroundColor: 'var(--k-accent)',
                color: 'var(--k-accent-fg)',
              }}
            >
              <Download size={13} />
              Download Fedora Bundle (.zip)
            </button>
            <button
              type="button"
              onClick={onClose}
              className="p-1.5 cursor-pointer"
              style={{ color: 'var(--k-text-muted)' }}
            >
              <X size={16} />
            </button>
          </div>
        </div>

        {/* Fedora quick-install command bar */}
        <div
          className="px-4 py-2 flex items-center justify-between gap-3 border-b shrink-0"
          style={{ backgroundColor: 'var(--k-window)', borderColor: 'var(--k-border-subtle)' }}
        >
          <div className="flex items-center gap-2 min-w-0">
            <span
              className="text-[11px] font-semibold uppercase tracking-wider shrink-0"
              style={{ color: 'var(--k-accent)' }}
            >
              Fedora
            </span>
            <code
              className="text-[11.5px] font-mono-tabular truncate"
              style={{ color: 'var(--k-text-secondary)' }}
            >
              {FEDORA_INSTALL_CMD}
            </code>
          </div>
          <button
            type="button"
            onClick={() => {
              navigator.clipboard?.writeText(FEDORA_INSTALL_CMD);
              setCopiedCmd(true);
              setTimeout(() => setCopiedCmd(false), 1500);
            }}
            className="px-2.5 py-1 text-[11.5px] flex items-center gap-1.5 border shrink-0 cursor-pointer whitespace-nowrap"
            style={{
              borderRadius: 'var(--k-radius)',
              borderColor: 'var(--k-border)',
              color: 'var(--k-text)',
            }}
          >
            {copiedCmd ? <Check size={12} /> : <Copy size={12} />}
            <span>{copiedCmd ? 'Copied' : 'Copy Command'}</span>
          </button>
        </div>

        {/* Split Tree + Code Viewer */}
        <div className="flex-1 min-h-0 flex overflow-hidden">
          {/* File Tree */}
          <aside
            className="w-[290px] shrink-0 border-r overflow-y-auto k-scroll p-3 space-y-4"
            style={{ backgroundColor: 'var(--k-sidebar)', borderColor: 'var(--k-border)' }}
          >
            {CATEGORIES.map((cat) => {
              const items = CPP_PROJECT_FILES.filter((f) => f.category === cat);
              return (
                <div key={cat}>
                  <div
                    className="px-2 pb-1 text-[11px] font-semibold tracking-wide"
                    style={{ color: 'var(--k-text-muted)' }}
                  >
                    {cat}
                  </div>
                  <div className="space-y-0.5">
                    {items.map((file) => {
                      const active = selectedFile.path === file.path;
                      const shortName = file.path.replace(/^waytzar\//, '');
                      return (
                        <button
                          key={file.path}
                          type="button"
                          onClick={() => setSelectedFile(file)}
                          className="w-full px-2 py-1.5 flex items-center gap-2 text-left text-[12px] font-mono-tabular transition-colors cursor-pointer"
                          style={{
                            borderRadius: 'var(--k-radius)',
                            backgroundColor: active ? 'var(--k-selected)' : 'transparent',
                            color: active ? 'var(--k-text)' : 'var(--k-text-secondary)',
                          }}
                        >
                          <FileCode2
                            size={13}
                            className="shrink-0"
                            style={{ color: active ? 'var(--k-accent)' : 'var(--k-text-muted)' }}
                          />
                          <span className="truncate">{shortName}</span>
                        </button>
                      );
                    })}
                  </div>
                </div>
              );
            })}
          </aside>

          {/* Code Pane */}
          <div className="flex-1 min-w-0 flex flex-col overflow-hidden" style={{ backgroundColor: 'var(--k-window)' }}>
            <div
              className="px-4 py-2.5 flex items-center justify-between gap-4 border-b shrink-0"
              style={{ backgroundColor: 'var(--k-surface)', borderColor: 'var(--k-border-subtle)' }}
            >
              <div className="min-w-0">
                <div className="text-[13px] font-mono-tabular font-semibold truncate">
                  {selectedFile.path}
                </div>
                <div className="text-[11.5px] truncate mt-0.5" style={{ color: 'var(--k-text-muted)' }}>
                  {selectedFile.summary}
                </div>
              </div>
              <button
                type="button"
                onClick={() => {
                  navigator.clipboard?.writeText(selectedFile.content);
                  setCopied(true);
                  setTimeout(() => setCopied(false), 1500);
                }}
                className="px-3 py-1.5 text-[12px] flex items-center gap-1.5 border shrink-0 cursor-pointer"
                style={{
                  borderRadius: 'var(--k-radius)',
                  borderColor: 'var(--k-border)',
                  color: 'var(--k-text)',
                }}
              >
                {copied ? <Check size={13} /> : <Copy size={13} />}
                <span>{copied ? 'Copied' : 'Copy File'}</span>
              </button>
            </div>

            <div className="flex-1 overflow-auto k-scroll p-4">
              <pre
                className="text-[12px] font-mono-tabular leading-relaxed m-0 whitespace-pre"
                style={{ color: 'var(--k-text-secondary)' }}
              >
                {selectedFile.content}
              </pre>
            </div>
          </div>
        </div>
      </div>
    </div>
  );
};

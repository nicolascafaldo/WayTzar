import React, { useState } from 'react';
import { Check, Copy, Download, Palette, X } from 'lucide-react';
import { triggerDownloadBlob } from '../data/cppProjectFiles';
import { BUILTIN_THEMES, themeToToml } from '../data/themes';
import { ThemeConfig } from '../types/waytzar';

interface ThemeStudioModalProps {
  theme: ThemeConfig;
  onChangeTheme: (theme: ThemeConfig) => void;
  onClose: () => void;
}

export const ThemeStudioModal: React.FC<ThemeStudioModalProps> = ({
  theme,
  onChangeTheme,
  onClose,
}) => {
  const [copied, setCopied] = useState(false);
  const tomlString = themeToToml(theme);

  const updateField = <K extends keyof ThemeConfig>(key: K, val: ThemeConfig[K]) => {
    onChangeTheme({
      ...theme,
      id: theme.id.startsWith('custom-') ? theme.id : `custom-${theme.id}`,
      [key]: val,
    });
  };

  const colorFields: Array<{ key: keyof ThemeConfig; label: string }> = [
    { key: 'window', label: 'Window Frame' },
    { key: 'surface', label: 'File Canvas' },
    { key: 'sidebar', label: 'Places Sidebar' },
    { key: 'toolbar', label: 'Command Bar' },
    { key: 'border', label: 'Hairline Border' },
    { key: 'text', label: 'Primary Text' },
    { key: 'accent', label: 'Wayland Accent' },
    { key: 'folder', label: 'Folder Tint' },
  ];

  return (
    <div
      className="fixed inset-0 z-50 flex items-center justify-center bg-black/55 p-4"
      onClick={onClose}
    >
      <div
        role="dialog"
        aria-modal="true"
        aria-label="Theme Studio"
        onClick={(e) => e.stopPropagation()}
        className="w-[790px] max-w-[94vw] max-h-[90vh] min-w-[500px] min-h-[420px] resize border shadow-2xl flex flex-col overflow-hidden"
        style={{
          backgroundColor: 'var(--k-surface)',
          borderColor: 'var(--k-border)',
          borderRadius: 'calc(var(--k-radius) + 4px)',
        }}
      >
        {/* Header */}
        <div
          className="h-11 px-4 flex items-center justify-between border-b shrink-0"
          style={{ backgroundColor: 'var(--k-toolbar)', borderColor: 'var(--k-border)' }}
        >
          <div className="flex items-center gap-2 text-[13.5px] font-semibold">
            <Palette size={15} style={{ color: 'var(--k-accent)' }} />
            <span>Native Theme Engine & Custom TOML Studio</span>
          </div>
          <button type="button" onClick={onClose} className="p-1 cursor-pointer" style={{ color: 'var(--k-text-muted)' }}>
            <X size={15} />
          </button>
        </div>

        {/* Content */}
        <div className="flex-1 overflow-y-auto k-scroll p-5 grid grid-cols-1 md:grid-cols-2 gap-6">
          {/* Left: Presets + Live Color & Geometry Controls */}
          <div className="space-y-5">
            <div>
              <div className="text-[12px] font-semibold mb-2" style={{ color: 'var(--k-text-secondary)' }}>
                Built-in Linux & Wayland Presets
              </div>
              <div className="grid grid-cols-2 gap-2">
                {BUILTIN_THEMES.map((preset) => {
                  const active = theme.name === preset.name;
                  return (
                    <button
                      key={preset.id}
                      type="button"
                      onClick={() => onChangeTheme(preset)}
                      className="px-3 py-2 flex items-center justify-between gap-2 text-left border transition-colors cursor-pointer"
                      style={{
                        borderRadius: 'var(--k-radius)',
                        borderColor: active ? 'var(--k-accent)' : 'var(--k-border)',
                        backgroundColor: active ? 'var(--k-selected)' : 'var(--k-window)',
                      }}
                    >
                      <span className="text-[12.5px] font-medium truncate">{preset.name}</span>
                      <span className="flex items-center gap-1 shrink-0">
                        <span className="w-3 h-3 rounded-full border border-white/20" style={{ backgroundColor: preset.surface }} />
                        <span className="w-3 h-3 rounded-full" style={{ backgroundColor: preset.accent }} />
                      </span>
                    </button>
                  );
                })}
              </div>
            </div>

            <div>
              <div className="text-[12px] font-semibold mb-2" style={{ color: 'var(--k-text-secondary)' }}>
                Customize Tokens (Live Preview)
              </div>
              <div className="grid grid-cols-2 gap-2.5">
                {colorFields.map(({ key, label }) => (
                  <label
                    key={key}
                    className="flex items-center justify-between gap-2 px-2.5 py-1.5 border text-[12px]"
                    style={{
                      backgroundColor: 'var(--k-window)',
                      borderColor: 'var(--k-border-subtle)',
                      borderRadius: 'var(--k-radius)',
                    }}
                  >
                    <span style={{ color: 'var(--k-text-secondary)' }}>{label}</span>
                    <input
                      type="color"
                      value={String(theme[key])}
                      onChange={(e) => updateField(key, e.target.value as never)}
                      className="w-6 h-5 bg-transparent border-0 cursor-pointer"
                    />
                  </label>
                ))}
              </div>
            </div>

            <div className="grid grid-cols-2 gap-3">
              <label className="space-y-1 text-[12px]">
                <div className="flex justify-between">
                  <span style={{ color: 'var(--k-text-secondary)' }}>Corner Radius</span>
                  <span className="font-mono-tabular">{theme.radius}px</span>
                </div>
                <input
                  type="range"
                  min={0}
                  max={12}
                  value={theme.radius}
                  onChange={(e) => updateField('radius', Number(e.target.value))}
                  className="w-full accent-[var(--k-accent)]"
                />
              </label>

              <label className="space-y-1 text-[12px]">
                <div className="flex justify-between">
                  <span style={{ color: 'var(--k-text-secondary)' }}>Surface Opacity</span>
                  <span className="font-mono-tabular">{Math.round(theme.opacity * 100)}%</span>
                </div>
                <input
                  type="range"
                  min={80}
                  max={100}
                  value={Math.round(theme.opacity * 100)}
                  onChange={(e) => updateField('opacity', Number(e.target.value) / 100)}
                  className="w-full accent-[var(--k-accent)]"
                />
              </label>
            </div>

            <div className="flex items-center justify-between text-[12.5px]">
              <span style={{ color: 'var(--k-text-secondary)' }}>Row Density</span>
              <div
                className="flex p-0.5 border"
                style={{
                  backgroundColor: 'var(--k-window)',
                  borderColor: 'var(--k-border)',
                  borderRadius: 'var(--k-radius)',
                }}
              >
                {(['compact', 'comfortable'] as const).map((d) => (
                  <button
                    key={d}
                    type="button"
                    onClick={() => updateField('rowDensity', d)}
                    className="px-3 py-1 text-[12px] capitalize cursor-pointer"
                    style={{
                      borderRadius: '4px',
                      backgroundColor: theme.rowDensity === d ? 'var(--k-accent)' : 'transparent',
                      color: theme.rowDensity === d ? 'var(--k-accent-fg)' : 'var(--k-text-secondary)',
                    }}
                  >
                    {d}
                  </button>
                ))}
              </div>
            </div>
          </div>

          {/* Right: Generated ~/.config/waytzar/themes/*.toml */}
          <div className="flex flex-col">
            <div className="flex items-center justify-between mb-2">
              <span className="text-[12px] font-semibold" style={{ color: 'var(--k-text-secondary)' }}>
                Generated TOML Config
              </span>
              <div className="flex items-center gap-2">
                <button
                  type="button"
                  onClick={() => {
                    navigator.clipboard?.writeText(tomlString);
                    setCopied(true);
                    setTimeout(() => setCopied(false), 1500);
                  }}
                  className="px-2.5 py-1 text-[11.5px] flex items-center gap-1 border cursor-pointer"
                  style={{
                    borderRadius: 'var(--k-radius)',
                    borderColor: 'var(--k-border)',
                    color: 'var(--k-text)',
                  }}
                >
                  {copied ? <Check size={12} /> : <Copy size={12} />}
                  <span>{copied ? 'Copied' : 'Copy'}</span>
                </button>
                <button
                  type="button"
                  onClick={() =>
                    triggerDownloadBlob(
                      new Blob([tomlString], { type: 'text/plain' }),
                      `${theme.id}.toml`
                    )
                  }
                  className="px-2.5 py-1 text-[11.5px] font-medium flex items-center gap-1 cursor-pointer"
                  style={{
                    borderRadius: 'var(--k-radius)',
                    backgroundColor: 'var(--k-accent)',
                    color: 'var(--k-accent-fg)',
                  }}
                >
                  <Download size={12} />
                  <span>Export .toml</span>
                </button>
              </div>
            </div>
            <pre
              className="flex-1 p-3 text-[11.5px] font-mono-tabular leading-relaxed overflow-auto k-scroll border m-0"
              style={{
                backgroundColor: 'var(--k-window)',
                borderColor: 'var(--k-border-subtle)',
                color: 'var(--k-text-secondary)',
                borderRadius: 'var(--k-radius)',
              }}
            >
              {tomlString}
            </pre>
          </div>
        </div>
      </div>
    </div>
  );
};

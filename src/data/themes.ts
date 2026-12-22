import { ThemeConfig } from '../types/waytzar';

export const BUILTIN_THEMES: ThemeConfig[] = [
  {
    id: 'waytzar-dark',
    name: 'Waytzar Dark',
    mode: 'dark',
    window: '#111318',
    surface: '#171a21',
    sidebar: '#14171d',
    toolbar: '#1a1e26',
    elevated: '#212631',
    border: '#2a303d',
    borderSubtle: '#202530',
    text: '#eceff4',
    textSecondary: '#a5b0c2',
    textMuted: '#727d91',
    accent: '#4c9aff',
    accentFg: '#081220',
    folder: '#e5b567',
    danger: '#e5534b',
    success: '#3fb950',
    warning: '#d29922',
    radius: 6,
    opacity: 0.96,
    rowDensity: 'compact',
  },
  {
    id: 'waytzar-light',
    name: 'Waytzar Light',
    mode: 'light',
    window: '#f2f4f8',
    surface: '#ffffff',
    sidebar: '#f6f8fb',
    toolbar: '#eef1f6',
    elevated: '#ffffff',
    border: '#d6dce6',
    borderSubtle: '#e7ebf2',
    text: '#161b24',
    textSecondary: '#475366',
    textMuted: '#6b778c',
    accent: '#0067c0',
    accentFg: '#ffffff',
    folder: '#d4982a',
    danger: '#c9372c',
    success: '#1f883d',
    warning: '#b36b00',
    radius: 6,
    opacity: 0.98,
    rowDensity: 'compact',
  },
  {
    id: 'breeze-slate',
    name: 'Breeze Slate',
    mode: 'dark',
    window: '#1b1e20',
    surface: '#232629',
    sidebar: '#1f2225',
    toolbar: '#2a2e32',
    elevated: '#31363b',
    border: '#3b4045',
    borderSubtle: '#2d3136',
    text: '#eff0f1',
    textSecondary: '#bdc3c7',
    textMuted: '#7f8c8d',
    accent: '#3daee9',
    accentFg: '#0a161d',
    folder: '#3daee9',
    danger: '#da4453',
    success: '#27ae60',
    warning: '#f67400',
    radius: 5,
    opacity: 0.95,
    rowDensity: 'compact',
  },
  {
    id: 'nord-frost',
    name: 'Nord Frost',
    mode: 'dark',
    window: '#242933',
    surface: '#2e3440',
    sidebar: '#272c36',
    toolbar: '#323946',
    elevated: '#3b4252',
    border: '#434c5e',
    borderSubtle: '#353c4a',
    text: '#eceff4',
    textSecondary: '#d8dee9',
    textMuted: '#8c98ad',
    accent: '#88c0d0',
    accentFg: '#1d242e',
    folder: '#ebcb8b',
    danger: '#bf616a',
    success: '#a3be8c',
    warning: '#d08770',
    radius: 6,
    opacity: 0.94,
    rowDensity: 'compact',
  },
  {
    id: 'catppuccin-mocha',
    name: 'Catppuccin Mocha',
    mode: 'dark',
    window: '#11111b',
    surface: '#1e1e2e',
    sidebar: '#181825',
    toolbar: '#232334',
    elevated: '#313244',
    border: '#45475a',
    borderSubtle: '#2a2b3d',
    text: '#cdd6f4',
    textSecondary: '#bac2de',
    textMuted: '#7f849c',
    accent: '#89b4fa',
    accentFg: '#11111b',
    folder: '#f9e2af',
    danger: '#f38ba8',
    success: '#a6e3a1',
    warning: '#fab387',
    radius: 8,
    opacity: 0.95,
    rowDensity: 'comfortable',
  },
  {
    id: 'gruvbox-material',
    name: 'Gruvbox Material',
    mode: 'dark',
    window: '#1d2021',
    surface: '#282828',
    sidebar: '#222222',
    toolbar: '#2e2c2b',
    elevated: '#3c3836',
    border: '#504945',
    borderSubtle: '#353230',
    text: '#ebdbb2',
    textSecondary: '#d5c4a1',
    textMuted: '#928374',
    accent: '#83a598',
    accentFg: '#1d2021',
    folder: '#fabd2f',
    danger: '#fb4934',
    success: '#b8bb26',
    warning: '#fe8019',
    radius: 4,
    opacity: 0.97,
    rowDensity: 'compact',
  },
];

function hexToRgba(hex: string, alpha: number): string {
  const clean = hex.replace('#', '');
  if (clean.length !== 6) return `rgba(76, 154, 255, ${alpha})`;
  const r = parseInt(clean.slice(0, 2), 16);
  const g = parseInt(clean.slice(2, 4), 16);
  const b = parseInt(clean.slice(4, 6), 16);
  return `rgba(${r}, ${g}, ${b}, ${alpha})`;
}

export function applyThemeToDom(theme: ThemeConfig): void {
  const root = document.documentElement;
  if (theme.mode === 'dark') {
    root.classList.add('dark');
  } else {
    root.classList.remove('dark');
  }

  const vars: Record<string, string> = {
    '--k-window': theme.window,
    '--k-surface': theme.surface,
    '--k-sidebar': theme.sidebar,
    '--k-toolbar': theme.toolbar,
    '--k-elevated': theme.elevated,
    '--k-border': theme.border,
    '--k-border-subtle': theme.borderSubtle,
    '--k-text': theme.text,
    '--k-text-secondary': theme.textSecondary,
    '--k-text-muted': theme.textMuted,
    '--k-accent': theme.accent,
    '--k-accent-fg': theme.accentFg,
    '--k-accent-soft': hexToRgba(theme.accent, theme.mode === 'dark' ? 0.16 : 0.12),
    '--k-hover': theme.mode === 'dark' ? 'rgba(255, 255, 255, 0.055)' : 'rgba(15, 23, 42, 0.045)',
    '--k-selected': hexToRgba(theme.accent, theme.mode === 'dark' ? 0.22 : 0.14),
    '--k-selected-border': hexToRgba(theme.accent, theme.mode === 'dark' ? 0.55 : 0.45),
    '--k-folder': theme.folder,
    '--k-danger': theme.danger,
    '--k-success': theme.success,
    '--k-warning': theme.warning,
    '--k-radius': `${theme.radius}px`,
    '--k-opacity': `${theme.opacity}`,
  };

  for (const [k, v] of Object.entries(vars)) {
    root.style.setProperty(k, v);
  }
}

export function themeToToml(theme: ThemeConfig): string {
  return `# ~/.config/waytzar/themes/${theme.id}.toml
# Automatically hot-reloaded via inotify in Waytzar C++20

name = "${theme.name}"
mode = "${theme.mode}"

window_bg = "${theme.window}"
surface_bg = "${theme.surface}"
sidebar_bg = "${theme.sidebar}"
toolbar_bg = "${theme.toolbar}"
elevated_bg = "${theme.elevated}"
border = "${theme.border}"

text_primary = "${theme.text}"
text_secondary = "${theme.textSecondary}"
text_muted = "${theme.textMuted}"

accent = "${theme.accent}"
folder_tint = "${theme.folder}"
danger = "${theme.danger}"
success = "${theme.success}"

corner_radius = ${theme.radius}
window_opacity = ${theme.opacity.toFixed(2)}
row_height = ${theme.rowDensity === 'compact' ? 30 : 36}
`;
}

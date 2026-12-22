export type FileKind = 'directory' | 'file' | 'symlink';

export type ViewMode = 'details' | 'icons' | 'compact' | 'tiles';

export type SortField = 'name' | 'size' | 'modified' | 'type' | 'permissions' | 'owner';
export type SortDirection = 'asc' | 'desc';
export type GroupByField = 'none' | 'type' | 'date' | 'size' | 'name';

export type XdgTagId = 'work' | 'important' | 'linux' | 'archive';

export interface XdgTagDef {
  id: XdgTagId;
  label: string;
  color: string;
}

export interface TrashMeta {
  originalPath: string;
  deletedAt: string;
}

export interface VfsNode {
  path: string;
  name: string;
  parentPath: string | null;
  kind: FileKind;
  size: number;
  modified: number; // Unix ms
  mode: number;     // POSIX octal e.g. 0o755, 0o644
  owner: string;
  group: string;
  mimeType: string;
  content?: string;
  symlinkTarget?: string;
  tags: XdgTagId[];
  trashMeta?: TrashMeta;
}

export interface MountDevice {
  id: string;
  label: string;
  device: string;
  mountPath: string;
  fsType: string;
  usedGb: number;
  totalGb: number;
  removable: boolean;
  mounted: boolean;
}

export interface ColumnWidths {
  name: number;
  modified: number;
  type: number;
  size: number;
  permissions: number;
  owner: number;
}

export interface LayoutConfig {
  sidebarWidth: number;
  inspectorWidth: number;
  terminalHeight: number;
  splitRatio: number; // 0.2 - 0.8
  zoomLevel: number;  // 0.8 - 1.6
  columnWidths: ColumnWidths;
}

export interface ExplorerPrefs {
  showCheckboxes: boolean;
  showExtensions: boolean;
  singleClickOpen: boolean;
  showFoldersTree: boolean;
  pinnedPaths: string[];
}

export interface PaneState {
  id: 'primary' | 'secondary';
  path: string;
  backStack: string[];
  forwardStack: string[];
  selectedPaths: string[];
  lastSelectedPath: string | null;
  viewMode: ViewMode;
  sortField: SortField;
  sortDir: SortDirection;
  groupBy: GroupByField;
  foldersFirst: boolean;
  showHidden: boolean;
  filterQuery: string;
  searchRecursive: boolean;
  activeTagFilter: XdgTagId | null;
  inlineFilterOpen: boolean;
  inlineFilterText: string;
  inlineFilterRegex: boolean;
  inlineFilterCase: boolean;
  inlineFilterInvert: boolean;
}

export interface TabState {
  id: string;
  primary: PaneState;
  secondary: PaneState;
  splitView: boolean;
  activePane: 'primary' | 'secondary';
  locked?: boolean;
}

export interface ClipboardState {
  mode: 'copy' | 'cut';
  paths: string[];
}

export interface UndoEntry {
  id: string;
  label: string;
  snapshot: Record<string, VfsNode>;
}

export interface ThemeConfig {
  id: string;
  name: string;
  mode: 'dark' | 'light';
  window: string;
  surface: string;
  sidebar: string;
  toolbar: string;
  elevated: string;
  border: string;
  borderSubtle: string;
  text: string;
  textSecondary: string;
  textMuted: string;
  accent: string;
  accentFg: string;
  folder: string;
  danger: string;
  success: string;
  warning: string;
  radius: number;
  opacity: number;
  rowDensity: 'compact' | 'comfortable';
}

export interface ContextMenuState {
  x: number;
  y: number;
  targetPath: string | null;
  paneId: 'primary' | 'secondary';
}

export interface BatchRenameRule {
  pattern: string;
  find: string;
  replace: string;
  caseTransform: 'none' | 'lower' | 'upper';
  startIndex: number;
}

export interface DesktopAppAssoc {
  id: string;
  name: string;
  exec: string;
  mimeTypes: string[];
  category: string;
}

# Keyboard Shortcuts, Context Menus & Drag-and-Drop

Waytzar is designed for both fast keyboard-driven workflows and intuitive pointer interactions.

---

## 1. Keyboard Shortcuts

### Navigation & Workspace Layout

| Shortcut | Action |
| :--- | :--- |
| `Up` / `Down` | Move selection up or down in the active pane |
| `Home` / `End` | Jump to first or last item in the active pane |
| `Enter` | Open selected directory or launch selected file via XDG `.desktop` handler |
| `Backspace` | Navigate to parent directory |
| `Ctrl+L` | Focus editable address bar (type any path and press `Enter`) |
| `Ctrl+F` or `Ctrl+I` | Focus live search / filter input |
| `Ctrl+T` | Open a new sidebar tab |
| `Ctrl+W` | Close the current tab |
| `F3` | Toggle dual-pane split view |
| `F4` | Toggle docked embedded PTY terminal drawer |
| `F5` | Refresh active directory and UDisks2 storage devices |
| `F7` | Toggle hierarchical Folders tree in the sidebar |
| `F11` | Toggle right-hand Inspector metadata & permissions panel |
| `Ctrl+H` | Show or hide hidden dotfiles (`.` files) |
| `Escape` | Cancel active drag, close popup menu, or exit inline text edit |

### File Operations & Selection

| Shortcut | Action |
| :--- | :--- |
| `Ctrl+Shift+N` | Create a new folder in the active directory |
| `F2` | Inline rename of the selected file or folder |
| `Ctrl+A` | Select all visible items in the active pane |
| `Ctrl+D` | Duplicate selected item(s) |
| `Ctrl+C` | Copy selected item(s) to Wayland clipboard |
| `Ctrl+X` | Cut selected item(s) to Wayland clipboard |
| `Ctrl+V` | Paste item(s) from Wayland clipboard into active directory |
| `Ctrl+Z` | Undo last file transaction (move, copy, rename, or Trash) |
| `Delete` | Move selected item(s) to XDG Trash |

---

## 2. Mouse & Context Menus

- **Right-click on a file or folder**: Opens the item context menu (Open, Open in New Tab, Cut, Copy, Duplicate, Rename, Copy Path, Move to Trash, Properties/Inspector).
- **Right-click on empty pane space**: Opens the folder background menu (New Folder, Paste, Select All, Toggle Hidden Files, Refresh, Open Embedded Terminal).
- **Right-click inside Trash**: Offers **Restore Selected**, **Delete Permanently**, and **Empty Trash** (also available as a one-click banner button at the top of Trash view).
- **Right-click on a Storage Device in Sidebar**: Opens the UDisks2 device menu (**Mount & Open**, **Open**, **Open in New Tab**, or **Unmount** for non-root mounted volumes).
- **Scroll Wheel on Sidebar**: Smoothly scrolls the sidebar independently when many tabs, folders, and UDisks2 devices are present.

---

## 3. Native Wayland Drag-and-Drop

Waytzar implements native `wl_data_device` drag-and-drop with live visual drop-target highlighting:

- **Default Drag**: Moves dragged file(s) into the target directory.
- **Hold `Ctrl` while dropping**: Copies dragged file(s) instead of moving.
- **Supported Drop Targets**:
  - Any folder row or grid tile inside the active pane or opposite F3 split pane
  - Any segment in the top breadcrumb path bar
  - Sidebar **Places** (Home, Documents, Downloads, Pictures, etc.)
  - Sidebar **Trash** (moves dropped items to XDG Trash)
  - Sidebar **Tabs** and mounted **Storage Devices**
  - External Wayland applications accepting `text/uri-list` (e.g., editors, browsers, terminals)
- **Cancel Drag**: Press `Escape` at any time before releasing the pointer button.

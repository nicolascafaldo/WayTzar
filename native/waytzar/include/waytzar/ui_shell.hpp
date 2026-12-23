#pragma once

#include "waytzar/vfs.hpp"
#include "waytzar/renderer.hpp"
#include "waytzar/theme.hpp"
#include "waytzar/wayland_client.hpp"
#include "waytzar/xdg.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace waytzar::ui {

enum class ViewMode { Details, Icons, Compact, Tiles };
enum class SortColumn { Name, Size, Modified, Type, Permissions, Owner };
enum class GroupByField { None, Type, DateModified, Size, Name };

enum class DragTarget {
    None,
    SidebarBorder,
    InspectorBorder,
    SplitPaneDivider,
    TerminalBorder,
    ColumnDivider,
    MarqueeSelect,
    ZoomSlider,
    FileDrag,
};

struct LayoutMetrics {
    float sidebar_width{228.0f};
    float inspector_width{286.0f};
    float terminal_height{210.0f};
    float split_ratio{0.5f};
    float zoom_level{1.0f};
    float col_name_w{280.0f};
    float col_modified_w{138.0f};
    float col_type_w{112.0f};
    float col_size_w{86.0f};
    float col_mode_w{98.0f};
    float col_owner_w{96.0f};
};

struct PaneState {
    std::filesystem::path current_dir;
    std::vector<std::filesystem::path> back_history;
    std::vector<std::filesystem::path> forward_history;
    std::vector<fs_core::FileEntry> entries;
    std::vector<size_t> selected_indices;
    ViewMode view_mode{ViewMode::Details};
    SortColumn sort_column{SortColumn::Name};
    GroupByField group_by{GroupByField::None};
    bool sort_ascending{true};
    bool folders_first{true};
    bool show_hidden{false};
    bool inline_filter_open{false};
    std::string inline_filter_query;
    std::string filter_query;
    float scroll_offset{0.0f};
};

struct TabState {
    std::string title;
    PaneState primary;
    PaneState secondary;
    bool split_view{false};
    bool secondary_active{false};
    bool locked{false};
};

enum class FocusInput { None, AddressBar, SearchFilter, RenameRow };

struct MenuItem {
    std::string id;
    std::string label;
    std::string shortcut;
    bool separator{false};
    bool disabled{false};
    bool checked{false};
    bool danger{false};
};

struct PopupMenu {
    bool open{false};
    std::string tag;
    float x{0.0f};
    float y{0.0f};
    float w{218.0f};
    size_t target_entry_idx{static_cast<size_t>(-1)};
    std::vector<MenuItem> items;
};

class UiShell {
public:
    UiShell(wayland::WaylandClient& wl, render::Renderer& renderer,
            xdg::XdgService& xdg, theme::ThemeEngine& themes,
            fs_core::VirtualFileSystem& vfs);
    ~UiShell();

    void open_initial_tab(const std::filesystem::path& start_dir);
    void handle_pointer(const wayland::PointerEvent& ev);
    void handle_key(const wayland::KeyEvent& ev);
    void handle_drag_hover(const wayland::DragHoverEvent& ev);
    void handle_drop(const wayland::DropEvent& ev);
    void reload_active_directory();
    void refresh_mounts();

    void toggle_split_view();       // F3 (Dolphin)
    void toggle_terminal_drawer();  // F4 (Dolphin embedded PTY)
    void toggle_folders_tree();     // F7 (Dolphin Folders Tree)
    void toggle_inspector_panel();  // F11 (Dolphin Information / Explorer Preview)
    void toggle_hidden_files();     // Ctrl+H
    void toggle_inline_filter();    // Ctrl+I

    void render(uint32_t width, uint32_t height);
    bool needs_redraw() const { return dirty_; }
    void mark_dirty() { dirty_ = true; }
    void on_desktop_theme_updated();

private:
    PaneState& active_pane();
    const PaneState& active_pane() const;
    bool is_trash_dir(const std::filesystem::path& dir) const;
    size_t count_trash_items() const;
    std::vector<size_t> filtered_entry_indices(const PaneState& pane) const;
    DragTarget hit_test_splitter(float px, float py, float win_w, float win_h) const;
    void navigate_to(PaneState& pane, const std::filesystem::path& target);
    void activate_mount(size_t mount_idx);
    float sidebar_content_height() const;
    void sort_entries(PaneState& pane);
    void draw_command_bar(float width);
    void draw_breadcrumb_bar(float width);
    void draw_sidebar(float x, float y, float w, float h);
    void draw_pane(const PaneState& pane, float x, float y, float w, float h, bool active, bool show_active_accent);
    void draw_status_bar(float width, float height);
    void draw_popup_menu(float win_w, float win_h);
    void draw_hover_tooltip(float win_w, float win_h);
    void draw_drag_overlay(float win_w, float win_h);
    void draw_folder_icon(float x, float y, float size, render::Color tint,
                          std::string_view folder_name = {});
    void draw_file_icon(float x, float y, float size, const fs_core::FileEntry& entry);
    std::string truncate_text(std::string_view text, float max_w, float size_px, bool mono = false);
    struct ResolvedDropTarget {
        bool valid{false};
        bool is_trash{false};
        std::filesystem::path target_dir;
        std::string label;
        render::Rect highlight_rect{};
    };
    ResolvedDropTarget resolve_drop_target(float px, float py, float win_w, float win_h) const;
    void perform_file_drop(const std::vector<std::filesystem::path>& sources,
                           float drop_x, float drop_y, bool force_copy);
    void clear_drag_state();
    void open_new_menu(float x, float y);
    void open_sort_menu(float x, float y);
    void open_options_menu(float x, float y);
    void open_entry_context_menu(float x, float y, size_t entry_idx);
    void open_background_context_menu(float x, float y);
    void open_trash_sidebar_menu(float x, float y);
    void open_device_sidebar_menu(float x, float y, size_t mount_idx);
    void clamp_popup_menu(float win_w, float win_h);
    void execute_menu_action(const std::string& id);
    void create_new_tab(const std::filesystem::path& dir_override = {});
    void close_tab(size_t index);
    void create_new_folder_in_active();
    void create_new_file_in_active();
    void duplicate_selected();
    void start_rename_selected();
    void commit_rename();
    void copy_selected(bool cut);
    void paste_clipboard();
    void trash_selected();
    void restore_selected_from_trash();
    void delete_selected_from_trash();
    void empty_trash_now();
    void toggle_light_dark();
    void cycle_theme();
    void notify(std::string msg);
    void ensure_row_visible(PaneState& pane, size_t visible_idx, float view_h);

    wayland::WaylandClient& wl_;
    render::Renderer& renderer_;
    xdg::XdgService& xdg_;
    theme::ThemeEngine& themes_;
    fs_core::VirtualFileSystem& vfs_;

    std::vector<TabState> tabs_;
    std::vector<fs_core::MountPoint> mounts_;
    size_t active_tab_{0};
    LayoutMetrics layout_{};
    DragTarget active_drag_{DragTarget::None};
    FocusInput focus_input_{FocusInput::None};
    PopupMenu popup_{};
    std::string path_draft_;
    std::string rename_draft_;
    size_t rename_entry_idx_{static_cast<size_t>(-1)};
    std::vector<std::filesystem::path> clipboard_paths_;
    bool clipboard_is_cut_{false};
    std::string status_notice_;
    std::string hover_tooltip_;
    render::Rect hover_tooltip_anchor_{};
    size_t cached_trash_count_{0};
    double drag_last_x_{0.0};
    double drag_last_y_{0.0};
    bool drag_press_pending_{false};
    float drag_origin_x_{0.0f};
    float drag_origin_y_{0.0f};
    uint32_t drag_press_serial_{0};
    bool drag_active_{false};
    bool drag_external_{false};
    bool drag_is_copy_{false};
    float drag_cursor_x_{0.0f};
    float drag_cursor_y_{0.0f};
    std::vector<std::filesystem::path> drag_paths_;
    float hover_x_{-1.0f};
    float hover_y_{-1.0f};
    float sidebar_scroll_offset_{0.0f};
    uint64_t last_click_ms_{0};
    size_t last_click_idx_{static_cast<size_t>(-1)};
    bool last_click_secondary_{false};
    bool show_terminal_{false};
    bool show_inspector_{false};
    bool show_folders_tree_{false};
    bool show_checkboxes_{false};
    bool show_extensions_{true};
    bool single_click_open_{false};
    bool dirty_{true};
    int pty_master_fd_{-1};
};

}  // namespace waytzar::ui

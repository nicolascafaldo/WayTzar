#pragma once

#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace waytzar::xdg {

enum class ColorScheme {
    NoPreference = 0,
    PreferDark   = 1,
    PreferLight  = 2,
};

struct RgbColor {
    float r{0.0f};
    float g{0.0f};
    float b{0.0f};
};

struct DesktopThemeInfo {
    ColorScheme color_scheme{ColorScheme::NoPreference};
    std::optional<RgbColor> accent_color;
    bool high_contrast{false};
    std::string gtk_theme_name;
    std::string kde_color_scheme;
    std::string portal_accent_name;
};

struct UserDirs {
    std::filesystem::path home;
    std::filesystem::path desktop;
    std::filesystem::path documents;
    std::filesystem::path downloads;
    std::filesystem::path music;
    std::filesystem::path pictures;
    std::filesystem::path videos;
    std::filesystem::path templates;
};

struct DesktopApp {
    std::string id;
    std::string name;
    std::string exec;
    std::string icon;
    std::vector<std::string> mime_types;
    bool terminal{false};
};

struct TrashItem {
    std::string trash_name;
    std::filesystem::path trash_file_path;
    std::filesystem::path original_path;
    std::string deletion_date;
};

class XdgService {
public:
    XdgService();
    ~XdgService();

    // XDG Base Directory Specification
    std::filesystem::path config_home() const;
    std::filesystem::path data_home() const;
    std::filesystem::path cache_home() const;
    std::filesystem::path trash_dir() const;
    UserDirs user_dirs() const;

    // XDG Shared MIME-Info & .desktop application associations
    std::string detect_mime_type(const std::filesystem::path& path) const;
    std::vector<DesktopApp> apps_for_mime(std::string_view mime_type) const;
    bool launch_file(const std::filesystem::path& path,
                     std::string_view activation_token = {}) const;

    // XDG Trash Specification (atomic move + .trashinfo metadata)
    std::filesystem::path ensure_trash_files_dir() const;
    bool move_to_trash(const std::filesystem::path& path, std::string& err_out) const;
    std::vector<TrashItem> list_trash() const;
    bool restore_from_trash(const TrashItem& item, std::string& err_out) const;
    bool delete_from_trash(std::string_view trash_name, std::string& err_out) const;
    bool empty_trash(std::string& err_out) const;

    // XDG Desktop Portal appearance & desktop theme queries + live watcher
    ColorScheme query_portal_color_scheme() const;
    DesktopThemeInfo query_desktop_theme() const;
    void watch_color_scheme_changes(std::function<void(ColorScheme)> on_change);
    void start_theme_watcher(std::function<void()> on_theme_changed);
    int theme_watch_fd() const { return theme_inotify_fd_; }
    void poll_theme_events();

private:
    void index_desktop_entries();
    void stop_theme_watcher();
    void reconcile_theme_watches();

    std::vector<DesktopApp> desktop_apps_;
    void* dbus_watch_conn_{nullptr};
    int theme_inotify_fd_{-1};
    std::vector<std::pair<int, std::filesystem::path>> theme_watches_;
    std::function<void()> on_theme_changed_;
    std::function<void(ColorScheme)> on_scheme_changed_;
};

}  // namespace waytzar::xdg

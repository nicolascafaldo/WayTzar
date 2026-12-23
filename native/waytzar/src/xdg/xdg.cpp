#include "waytzar/xdg.hpp"

#include <dbus/dbus.h>
#include <sys/inotify.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace waytzar::xdg {

namespace fs = std::filesystem;

namespace {

std::string env_or(const char* key, const std::string& fallback) {
    if (const char* v = std::getenv(key); v && *v) return v;
    return fallback;
}

std::string iso_timestamp_now() {
    const auto now = std::chrono::system_clock::now();
    const std::time_t tt = std::chrono::system_clock::to_time_t(now);
    std::tm tm{};
    localtime_r(&tt, &tm);
    std::ostringstream os;
    os << std::put_time(&tm, "%Y-%m-%dT%H:%M:%S");
    return os.str();
}

std::string percent_encode_path(const std::string& input) {
    std::ostringstream out;
    for (unsigned char c : input) {
        if (std::isalnum(c) || c == '/' || c == '-' || c == '_' || c == '.' || c == '~') {
            out << static_cast<char>(c);
        } else {
            out << '%' << std::uppercase << std::hex << std::setw(2) << std::setfill('0')
                << static_cast<int>(c);
        }
    }
    return out.str();
}

std::string percent_decode_path(const std::string& input) {
    std::string out;
    out.reserve(input.size());
    for (size_t i = 0; i < input.size(); ++i) {
        if (input[i] == '%' && i + 2 < input.size() &&
            std::isxdigit(static_cast<unsigned char>(input[i + 1])) &&
            std::isxdigit(static_cast<unsigned char>(input[i + 2]))) {
            const int hi = std::isdigit(static_cast<unsigned char>(input[i + 1]))
                               ? (input[i + 1] - '0')
                               : (std::tolower(static_cast<unsigned char>(input[i + 1])) - 'a' + 10);
            const int lo = std::isdigit(static_cast<unsigned char>(input[i + 2]))
                               ? (input[i + 2] - '0')
                               : (std::tolower(static_cast<unsigned char>(input[i + 2])) - 'a' + 10);
            out.push_back(static_cast<char>((hi << 4) | lo));
            i += 2;
        } else {
            out.push_back(input[i]);
        }
    }
    return out;
}

}  // namespace

XdgService::XdgService() {
    index_desktop_entries();
}

XdgService::~XdgService() {
    stop_theme_watcher();
}

fs::path XdgService::config_home() const {
    const fs::path home = env_or("HOME", "/tmp");
    return fs::path(env_or("XDG_CONFIG_HOME", (home / ".config").string()));
}

fs::path XdgService::data_home() const {
    const fs::path home = env_or("HOME", "/tmp");
    return fs::path(env_or("XDG_DATA_HOME", (home / ".local/share").string()));
}

fs::path XdgService::cache_home() const {
    const fs::path home = env_or("HOME", "/tmp");
    return fs::path(env_or("XDG_CACHE_HOME", (home / ".cache").string()));
}

fs::path XdgService::trash_dir() const {
    return data_home() / "Trash";
}

UserDirs XdgService::user_dirs() const {
    const fs::path home = env_or("HOME", "/tmp");
    UserDirs d{
        .home = home,
        .desktop = home / "Desktop",
        .documents = home / "Documents",
        .downloads = home / "Downloads",
        .music = home / "Music",
        .pictures = home / "Pictures",
        .videos = home / "Videos",
        .templates = home / "Templates",
    };

    std::ifstream in(config_home() / "user-dirs.dirs");
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;
        const auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = line.substr(0, eq);
        std::string val = line.substr(eq + 1);
        if (val.size() >= 2 && val.front() == '"' && val.back() == '"') {
            val = val.substr(1, val.size() - 2);
        }
        if (val.rfind("$HOME/", 0) == 0) {
            val = (home / val.substr(6)).string();
        }
        if (key == "XDG_DESKTOP_DIR") d.desktop = val;
        else if (key == "XDG_DOCUMENTS_DIR") d.documents = val;
        else if (key == "XDG_DOWNLOAD_DIR") d.downloads = val;
        else if (key == "XDG_MUSIC_DIR") d.music = val;
        else if (key == "XDG_PICTURES_DIR") d.pictures = val;
        else if (key == "XDG_VIDEOS_DIR") d.videos = val;
    }
    return d;
}

std::string XdgService::detect_mime_type(const fs::path& path) const {
    std::error_code ec;
    if (fs::is_directory(path, ec)) return "inode/directory";
    const std::string ext = path.extension().string();
    if (ext == ".cpp" || ext == ".hpp" || ext == ".cc" || ext == ".h") return "text/x-c++src";
    if (ext == ".rs") return "text/x-rust";
    if (ext == ".py") return "text/x-python";
    if (ext == ".sh") return "application/x-shellscript";
    if (ext == ".toml" || ext == ".conf" || ext == ".json") return "text/plain";
    if (ext == ".md") return "text/markdown";
    if (ext == ".png") return "image/png";
    if (ext == ".jpg" || ext == ".jpeg") return "image/jpeg";
    if (ext == ".svg") return "image/svg+xml";
    if (ext == ".pdf") return "application/pdf";
    if (ext == ".zst" || ext == ".gz" || ext == ".tar" || ext == ".zip") return "application/x-archive";
    return "application/octet-stream";
}

std::vector<DesktopApp> XdgService::apps_for_mime(std::string_view mime_type) const {
    std::vector<DesktopApp> matches;
    for (const auto& app : desktop_apps_) {
        for (const auto& m : app.mime_types) {
            if (m == mime_type) {
                matches.push_back(app);
                break;
            }
        }
    }
    return matches;
}

bool XdgService::launch_file(const fs::path& path, std::string_view activation_token) const {
    const pid_t pid = fork();
    if (pid < 0) return false;
    if (pid == 0) {
        setsid();
        const pid_t grandchild = fork();
        if (grandchild == 0) {
            if (!activation_token.empty()) {
                setenv("XDG_ACTIVATION_TOKEN", std::string(activation_token).c_str(), 1);
            }
            execlp("xdg-open", "xdg-open", path.c_str(), nullptr);
            _exit(127);
        }
        _exit(0);
    }
    int status = 0;
    (void)waitpid(pid, &status, 0);
    return true;
}

fs::path XdgService::ensure_trash_files_dir() const {
    std::error_code ec;
    const fs::path files_dir = trash_dir() / "files";
    const fs::path info_dir = trash_dir() / "info";
    fs::create_directories(files_dir, ec);
    fs::create_directories(info_dir, ec);
    return files_dir;
}

bool XdgService::move_to_trash(const fs::path& path, std::string& err_out) const {
    std::error_code ec;
    const fs::path files_dir = trash_dir() / "files";
    const fs::path info_dir = trash_dir() / "info";
    fs::create_directories(files_dir, ec);
    fs::create_directories(info_dir, ec);
    if (ec) {
        err_out = ec.message();
        return false;
    }

    std::string base = path.filename().string();
    std::string candidate = base;
    int suffix = 1;
    while (fs::exists(files_dir / candidate, ec) || fs::exists(info_dir / (candidate + ".trashinfo"), ec)) {
        candidate = base + "." + std::to_string(suffix++);
    }

    const fs::path info_path = info_dir / (candidate + ".trashinfo");
    std::ofstream info_file(info_path);
    info_file << "[Trash Info]\n"
              << "Path=" << percent_encode_path(fs::weakly_canonical(path, ec).string()) << "\n"
              << "DeletionDate=" << iso_timestamp_now() << "\n";
    info_file.close();

    fs::rename(path, files_dir / candidate, ec);
    if (ec) {
        // Cross-filesystem move fallback (copy + remove)
        std::error_code copy_ec;
        fs::copy(path, files_dir / candidate,
                 fs::copy_options::recursive | fs::copy_options::copy_symlinks, copy_ec);
        if (!copy_ec) {
            std::error_code rm_ec;
            fs::remove_all(path, rm_ec);
            if (!rm_ec) return true;
            err_out = rm_ec.message();
        } else {
            err_out = ec.message();
        }
        fs::remove_all(files_dir / candidate, copy_ec);
        fs::remove(info_path, copy_ec);
        return false;
    }
    return true;
}

std::vector<TrashItem> XdgService::list_trash() const {
    std::vector<TrashItem> items;
    std::error_code ec;
    const fs::path info_dir = trash_dir() / "info";
    if (!fs::exists(info_dir, ec)) return items;

    for (const auto& entry : fs::directory_iterator(info_dir, ec)) {
        if (entry.path().extension() != ".trashinfo") continue;
        TrashItem item;
        item.trash_name = entry.path().stem().string();
        item.trash_file_path = trash_dir() / "files" / item.trash_name;
        std::ifstream in(entry.path());
        std::string line;
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.rfind("Path=", 0) == 0) {
                item.original_path = percent_decode_path(line.substr(5));
            } else if (line.rfind("DeletionDate=", 0) == 0) {
                item.deletion_date = line.substr(13);
            }
        }
        items.push_back(std::move(item));
    }
    return items;
}

bool XdgService::restore_from_trash(const TrashItem& item, std::string& err_out) const {
    std::error_code ec;
    if (item.original_path.empty()) {
        err_out = "Missing original path in .trashinfo";
        return false;
    }
    fs::create_directories(item.original_path.parent_path(), ec);
    fs::path dest = item.original_path;
    if (fs::exists(dest, ec)) {
        const std::string stem = dest.stem().string();
        const std::string ext = dest.extension().string();
        for (int n = 1; fs::exists(dest, ec); ++n) {
            dest = item.original_path.parent_path() / (stem + " (restored " + std::to_string(n) + ")" + ext);
        }
    }
    fs::rename(item.trash_file_path, dest, ec);
    if (ec) {
        std::error_code copy_ec;
        fs::copy(item.trash_file_path, dest,
                 fs::copy_options::recursive | fs::copy_options::copy_symlinks, copy_ec);
        if (copy_ec) {
            err_out = ec.message();
            return false;
        }
        fs::remove_all(item.trash_file_path, copy_ec);
    }
    fs::remove(trash_dir() / "info" / (item.trash_name + ".trashinfo"), ec);
    return true;
}

bool XdgService::delete_from_trash(std::string_view trash_name, std::string& err_out) const {
    std::error_code ec;
    const std::string name(trash_name);
    fs::remove_all(trash_dir() / "files" / name, ec);
    if (ec) {
        err_out = ec.message();
        return false;
    }
    fs::remove(trash_dir() / "info" / (name + ".trashinfo"), ec);
    return true;
}

bool XdgService::empty_trash(std::string& err_out) const {
    std::error_code ec;
    const fs::path files_dir = trash_dir() / "files";
    const fs::path info_dir = trash_dir() / "info";
    const fs::path expunged_dir = trash_dir() / "expunged";

    if (fs::exists(files_dir, ec)) {
        for (const auto& entry : fs::directory_iterator(files_dir, ec)) {
            std::error_code rm_ec;
            fs::remove_all(entry.path(), rm_ec);
            if (rm_ec && err_out.empty()) err_out = rm_ec.message();
        }
    }
    if (fs::exists(info_dir, ec)) {
        for (const auto& entry : fs::directory_iterator(info_dir, ec)) {
            std::error_code rm_ec;
            fs::remove_all(entry.path(), rm_ec);
            if (rm_ec && err_out.empty()) err_out = rm_ec.message();
        }
    }
    if (fs::exists(expunged_dir, ec)) {
        std::error_code rm_ec;
        fs::remove_all(expunged_dir, rm_ec);
    }

    fs::create_directories(files_dir, ec);
    fs::create_directories(info_dir, ec);
    return err_out.empty();
}

namespace {

DBusMessage* portal_settings_read(DBusConnection* conn, const char* ns, const char* key,
                                  bool& portal_unreachable) {
    if (!conn || portal_unreachable) return nullptr;
    DBusMessage* msg = dbus_message_new_method_call(
        "org.freedesktop.portal.Desktop",
        "/org/freedesktop/portal/desktop",
        "org.freedesktop.portal.Settings",
        "Read");
    if (!msg) return nullptr;

    dbus_message_append_args(msg, DBUS_TYPE_STRING, &ns, DBUS_TYPE_STRING, &key, DBUS_TYPE_INVALID);
    DBusError err;
    dbus_error_init(&err);
    DBusMessage* reply = dbus_connection_send_with_reply_and_block(conn, msg, 120, &err);
    dbus_message_unref(msg);
    if (dbus_error_is_set(&err)) {
        if (err.name &&
            (std::strcmp(err.name, "org.freedesktop.DBus.Error.ServiceUnknown") == 0 ||
             std::strcmp(err.name, "org.freedesktop.DBus.Error.NoReply") == 0 ||
             std::strcmp(err.name, "org.freedesktop.DBus.Error.TimedOut") == 0)) {
            portal_unreachable = true;
        }
        dbus_error_free(&err);
        if (reply) dbus_message_unref(reply);
        return nullptr;
    }
    dbus_error_free(&err);
    return reply;
}

bool unwrap_portal_variant(DBusMessage* reply, DBusMessageIter& out_inner) {
    DBusMessageIter iter;
    if (!reply || !dbus_message_iter_init(reply, &iter)) return false;
    if (dbus_message_iter_get_arg_type(&iter) != DBUS_TYPE_VARIANT) return false;
    DBusMessageIter outer;
    dbus_message_iter_recurse(&iter, &outer);
    if (dbus_message_iter_get_arg_type(&outer) == DBUS_TYPE_VARIANT) {
        dbus_message_iter_recurse(&outer, &out_inner);
        return true;
    }
    out_inner = outer;
    return true;
}

bool read_portal_uint32(DBusConnection* conn, const char* ns, const char* key,
                        uint32_t& out, bool& unreachable) {
    DBusMessage* reply = portal_settings_read(conn, ns, key, unreachable);
    if (!reply) return false;
    DBusMessageIter inner;
    bool ok = false;
    if (unwrap_portal_variant(reply, inner) &&
        dbus_message_iter_get_arg_type(&inner) == DBUS_TYPE_UINT32) {
        dbus_message_iter_get_basic(&inner, &out);
        ok = true;
    }
    dbus_message_unref(reply);
    return ok;
}

bool read_portal_string(DBusConnection* conn, const char* ns, const char* key,
                        std::string& out, bool& unreachable) {
    DBusMessage* reply = portal_settings_read(conn, ns, key, unreachable);
    if (!reply) return false;
    DBusMessageIter inner;
    bool ok = false;
    if (unwrap_portal_variant(reply, inner) &&
        dbus_message_iter_get_arg_type(&inner) == DBUS_TYPE_STRING) {
        const char* s = nullptr;
        dbus_message_iter_get_basic(&inner, &s);
        if (s && *s) {
            out = s;
            ok = true;
        }
    }
    dbus_message_unref(reply);
    return ok;
}

bool read_portal_rgb(DBusConnection* conn, const char* ns, const char* key,
                     RgbColor& out, bool& unreachable) {
    DBusMessage* reply = portal_settings_read(conn, ns, key, unreachable);
    if (!reply) return false;
    DBusMessageIter inner;
    bool ok = false;
    if (unwrap_portal_variant(reply, inner) &&
        dbus_message_iter_get_arg_type(&inner) == DBUS_TYPE_STRUCT) {
        DBusMessageIter fields;
        dbus_message_iter_recurse(&inner, &fields);
        double vals[3]{0.0, 0.0, 0.0};
        int idx = 0;
        while (idx < 3 && dbus_message_iter_get_arg_type(&fields) == DBUS_TYPE_DOUBLE) {
            dbus_message_iter_get_basic(&fields, &vals[idx]);
            ++idx;
            if (!dbus_message_iter_next(&fields)) break;
        }
        if (idx == 3 &&
            vals[0] >= 0.0 && vals[0] <= 1.0 &&
            vals[1] >= 0.0 && vals[1] <= 1.0 &&
            vals[2] >= 0.0 && vals[2] <= 1.0) {
            out.r = static_cast<float>(vals[0]);
            out.g = static_cast<float>(vals[1]);
            out.b = static_cast<float>(vals[2]);
            ok = true;
        }
    }
    dbus_message_unref(reply);
    return ok;
}

bool ends_with_sv(std::string_view sv, std::string_view suffix) {
    return sv.size() >= suffix.size() && sv.substr(sv.size() - suffix.size()) == suffix;
}

bool is_relevant_theme_filename(std::string_view name) {
    if (name == "modernwm.config" || name == "gtk.css" || name == "colors.css" ||
        name == "settings.ini" || name == "kdeglobals" || name == "qt6ct.conf" ||
        name == "qt5ct.conf" || name == "colors.json" || name == "colors" ||
        name == "xsettings.xml" || name == "lxqt.conf" || name == "user" ||
        name == "is_dark" || name == "palette" || name == "accent" ||
        name == "background" || name == "dark" || name == "light") {
        return true;
    }
    return ends_with_sv(name, ".toml") || ends_with_sv(name, ".config") ||
           ends_with_sv(name, ".conf") || ends_with_sv(name, ".ini") ||
           ends_with_sv(name, ".css") || ends_with_sv(name, ".json") ||
           ends_with_sv(name, ".xml") || ends_with_sv(name, ".colors") ||
           ends_with_sv(name, ".ron");
}

bool is_relevant_portal_namespace(std::string_view ns) {
    if (ns == "org.freedesktop.appearance" ||
        ns == "org.gnome.desktop.interface" ||
        ns == "org.cinnamon.desktop.interface" ||
        ns == "org.mate.interface" ||
        ns.rfind("org.kde.kdeglobals", 0) == 0 ||
        ns.rfind("com.system76.CosmicTheme", 0) == 0 ||
        ns.rfind("org.xfce.", 0) == 0 ||
        ns.rfind("org.lxqt.", 0) == 0) {
        return true;
    }
    // Catch custom/future desktop portal namespaces related to appearance/theming
    std::string low(ns);
    for (char& c : low) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return low.find("appearance") != std::string::npos ||
           low.find("theme") != std::string::npos ||
           low.find("color") != std::string::npos ||
           low.find("xsettings") != std::string::npos ||
           low.find("interface") != std::string::npos;
}

bool dconf_path_is_theme_related(std::string_view path) {
    return path.find("interface") != std::string_view::npos ||
           path.find("theme") != std::string_view::npos ||
           path.find("color") != std::string_view::npos ||
           path.find("appearance") != std::string_view::npos ||
           path.find("xsettings") != std::string_view::npos;
}

}  // namespace

ColorScheme XdgService::query_portal_color_scheme() const {
    const auto info = query_desktop_theme();
    if (info.color_scheme == ColorScheme::NoPreference) {
        return ColorScheme::PreferDark;
    }
    return info.color_scheme;
}

DesktopThemeInfo XdgService::query_desktop_theme() const {
    DesktopThemeInfo info;

    DBusError err;
    dbus_error_init(&err);
    DBusConnection* conn = dbus_bus_get(DBUS_BUS_SESSION, &err);
    if (!conn || dbus_error_is_set(&err)) {
        dbus_error_free(&err);
        return info;
    }

    bool unreachable = false;
    uint32_t scheme_val = 0;
    if (read_portal_uint32(conn, "org.freedesktop.appearance", "color-scheme", scheme_val, unreachable)) {
        if (scheme_val <= 2) {
            info.color_scheme = static_cast<ColorScheme>(scheme_val);
        }
    }

    RgbColor accent{};
    if (read_portal_rgb(conn, "org.freedesktop.appearance", "accent-color", accent, unreachable)) {
        info.accent_color = accent;
    }

    uint32_t contrast_val = 0;
    if (read_portal_uint32(conn, "org.freedesktop.appearance", "contrast", contrast_val, unreachable)) {
        info.high_contrast = (contrast_val == 1);
    }

    std::string gnome_scheme;
    if (read_portal_string(conn, "org.gnome.desktop.interface", "color-scheme", gnome_scheme, unreachable)) {
        if (info.color_scheme == ColorScheme::NoPreference) {
            if (gnome_scheme == "prefer-dark") info.color_scheme = ColorScheme::PreferDark;
            else if (gnome_scheme == "prefer-light") info.color_scheme = ColorScheme::PreferLight;
        }
    }

    read_portal_string(conn, "org.gnome.desktop.interface", "gtk-theme", info.gtk_theme_name, unreachable);
    if (info.gtk_theme_name.empty()) {
        read_portal_string(conn, "org.cinnamon.desktop.interface", "gtk-theme", info.gtk_theme_name, unreachable);
    }
    if (info.gtk_theme_name.empty()) {
        read_portal_string(conn, "org.mate.interface", "gtk-theme", info.gtk_theme_name, unreachable);
    }
    read_portal_string(conn, "org.gnome.desktop.interface", "accent-color", info.portal_accent_name, unreachable);
    read_portal_string(conn, "org.kde.kdeglobals.General", "ColorScheme", info.kde_color_scheme, unreachable);

    dbus_connection_unref(conn);
    dbus_error_free(&err);
    return info;
}

void XdgService::watch_color_scheme_changes(std::function<void(ColorScheme)> on_change) {
    on_scheme_changed_ = std::move(on_change);
    if (!dbus_watch_conn_ && theme_inotify_fd_ < 0) {
        start_theme_watcher({});
    }
}

void XdgService::reconcile_theme_watches() {
    if (theme_inotify_fd_ < 0) return;

    const uint32_t mask = IN_CLOSE_WRITE | IN_MOVED_TO | IN_CREATE | IN_DELETE |
                          IN_MODIFY | IN_ATTRIB | IN_DELETE_SELF | IN_MOVE_SELF;
    const fs::path cfg = config_home();
    const fs::path cache = cache_home();
    const fs::path data = data_home();
    const std::vector<fs::path> dirs = {
        cfg,
        cache,
        data,
        cfg / "dconf",
        cfg / "gtk-4.0",
        cfg / "gtk-3.0",
        cfg / "qt6ct",
        cfg / "qt6ct" / "colors",
        cfg / "qt5ct",
        cfg / "qt5ct" / "colors",
        cfg / "cosmic",
        cfg / "cosmic" / "com.system76.CosmicTheme.Mode",
        cfg / "cosmic" / "com.system76.CosmicTheme.Mode" / "v1",
        cfg / "cosmic" / "com.system76.CosmicTheme.Dark",
        cfg / "cosmic" / "com.system76.CosmicTheme.Dark" / "v1",
        cfg / "cosmic" / "com.system76.CosmicTheme.Light",
        cfg / "cosmic" / "com.system76.CosmicTheme.Light" / "v1",
        cfg / "xfce4" / "xfconf" / "xfce-perchannel-xml",
        cfg / "lxqt",
        cfg / "lxqt" / "palettes",
        cfg / "modernwm",
        cfg / "modernwm" / "themes",
        cfg / "waytzar",
        cfg / "waytzar" / "themes",
        cfg / "waybar",
        cfg / "matugen",
        cfg / "wallust",
        cache / "wal",
        cache / "wallust",
        cache / "matugen",
        data / "color-schemes",
        data / "themes",
    };

    std::error_code ec;
    for (const auto& dir : dirs) {
        if (!fs::is_directory(dir, ec)) continue;
        bool already_watched = false;
        for (const auto& entry : theme_watches_) {
            if (entry.second == dir) {
                already_watched = true;
                break;
            }
        }
        if (already_watched) continue;
        const int wd = inotify_add_watch(theme_inotify_fd_, dir.c_str(), mask);
        if (wd >= 0) {
            theme_watches_.emplace_back(wd, dir);
        }
    }
}

void XdgService::start_theme_watcher(std::function<void()> on_theme_changed) {
    stop_theme_watcher();
    on_theme_changed_ = std::move(on_theme_changed);

    // 1. Subscribe to live desktop theme D-Bus signals across all major Linux desktops
    DBusError err;
    dbus_error_init(&err);
    DBusConnection* conn = dbus_bus_get_private(DBUS_BUS_SESSION, &err);
    if (conn && !dbus_error_is_set(&err)) {
        dbus_connection_set_exit_on_disconnect(conn, FALSE);
        const char* match_rules[] = {
            "type='signal',interface='org.freedesktop.portal.Settings',member='SettingChanged'",
            "type='signal',interface='org.kde.KGlobalSettings',member='notifyChange'",
            "type='signal',interface='org.xfce.Xfconf',member='PropertyChanged'",
            "type='signal',interface='ca.desrt.dconf.Writer',member='Notify'",
        };
        bool any_match_ok = false;
        for (const char* rule : match_rules) {
            DBusError rule_err;
            dbus_error_init(&rule_err);
            dbus_bus_add_match(conn, rule, &rule_err);
            if (!dbus_error_is_set(&rule_err)) {
                any_match_ok = true;
            }
            dbus_error_free(&rule_err);
        }
        if (!any_match_ok) {
            dbus_connection_close(conn);
            dbus_connection_unref(conn);
        } else {
            dbus_connection_flush(conn);
            dbus_watch_conn_ = conn;
        }
    } else {
        dbus_error_free(&err);
    }

    // 2. Watch desktop theme config directories via self-healing inotify
    theme_inotify_fd_ = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    if (theme_inotify_fd_ >= 0) {
        reconcile_theme_watches();
    }
}

void XdgService::stop_theme_watcher() {
    if (dbus_watch_conn_) {
        auto* conn = static_cast<DBusConnection*>(dbus_watch_conn_);
        dbus_connection_close(conn);
        dbus_connection_unref(conn);
        dbus_watch_conn_ = nullptr;
    }
    if (theme_inotify_fd_ >= 0) {
        close(theme_inotify_fd_);
        theme_inotify_fd_ = -1;
    }
    theme_watches_.clear();
}

void XdgService::poll_theme_events() {
    bool changed = false;
    bool need_reconcile = false;

    // 1. Drain D-Bus desktop theme signals (strictly non-blocking)
    if (dbus_watch_conn_) {
        auto* conn = static_cast<DBusConnection*>(dbus_watch_conn_);
        dbus_connection_read_write(conn, 0);
        while (DBusMessage* msg = dbus_connection_pop_message(conn)) {
            if (dbus_message_is_signal(msg, "org.freedesktop.portal.Settings", "SettingChanged")) {
                DBusMessageIter iter;
                if (dbus_message_iter_init(msg, &iter) &&
                    dbus_message_iter_get_arg_type(&iter) == DBUS_TYPE_STRING) {
                    const char* ns = nullptr;
                    dbus_message_iter_get_basic(&iter, &ns);
                    if (ns && is_relevant_portal_namespace(ns)) {
                        changed = true;
                    }
                }
            } else if (dbus_message_is_signal(msg, "org.kde.KGlobalSettings", "notifyChange")) {
                // KDE Plasma broadcasts palette/style changes directly on KGlobalSettings
                changed = true;
            } else if (dbus_message_is_signal(msg, "org.xfce.Xfconf", "PropertyChanged")) {
                DBusMessageIter iter;
                if (dbus_message_iter_init(msg, &iter) &&
                    dbus_message_iter_get_arg_type(&iter) == DBUS_TYPE_STRING) {
                    const char* channel = nullptr;
                    dbus_message_iter_get_basic(&iter, &channel);
                    if (channel && std::string_view(channel) == "xsettings") {
                        changed = true;
                    }
                }
            } else if (dbus_message_is_signal(msg, "ca.desrt.dconf.Writer", "Notify")) {
                DBusMessageIter iter;
                if (dbus_message_iter_init(msg, &iter) &&
                    dbus_message_iter_get_arg_type(&iter) == DBUS_TYPE_STRING) {
                    const char* prefix = nullptr;
                    dbus_message_iter_get_basic(&iter, &prefix);
                    if (prefix && dconf_path_is_theme_related(prefix)) {
                        changed = true;
                    }
                }
            }
            dbus_message_unref(msg);
        }
    }

    // 2. Drain inotify events for desktop theme config files and heal replaced directories
    if (theme_inotify_fd_ >= 0) {
        alignas(inotify_event) char buf[4096];
        for (;;) {
            const ssize_t n = read(theme_inotify_fd_, buf, sizeof(buf));
            if (n <= 0) break;
            ssize_t off = 0;
            while (off < n) {
                const auto* ev = reinterpret_cast<const inotify_event*>(buf + off);
                if (ev->mask & (IN_IGNORED | IN_DELETE_SELF | IN_MOVE_SELF)) {
                    theme_watches_.erase(
                        std::remove_if(theme_watches_.begin(), theme_watches_.end(),
                                       [wd = ev->wd](const auto& p) { return p.first == wd; }),
                        theme_watches_.end());
                    need_reconcile = true;
                    changed = true;
                }
                if (ev->mask & IN_ISDIR) {
                    need_reconcile = true;
                }
                if (ev->len > 0) {
                    const std::string_view fname(ev->name);
                    if (is_relevant_theme_filename(fname)) {
                        changed = true;
                    }
                }
                off += static_cast<ssize_t>(sizeof(inotify_event) + ev->len);
            }
        }
    }

    if (need_reconcile) {
        reconcile_theme_watches();
    }

    if (changed) {
        if (on_theme_changed_) on_theme_changed_();
        if (on_scheme_changed_) on_scheme_changed_(query_portal_color_scheme());
    }
}

void XdgService::index_desktop_entries() {
    const std::vector<fs::path> search_dirs = {
        data_home() / "applications",
        "/usr/local/share/applications",
        "/usr/share/applications",
    };

    for (const auto& dir : search_dirs) {
        std::error_code ec;
        if (!fs::exists(dir, ec)) continue;
        for (const auto& entry : fs::directory_iterator(dir, ec)) {
            if (entry.path().extension() != ".desktop") continue;
            DesktopApp app;
            app.id = entry.path().filename().string();
            std::ifstream in(entry.path());
            std::string line;
            bool in_entry = false;
            while (std::getline(in, line)) {
                if (line == "[Desktop Entry]") { in_entry = true; continue; }
                if (!line.empty() && line[0] == '[') { in_entry = false; continue; }
                if (!in_entry) continue;
                if (line.rfind("Name=", 0) == 0 && app.name.empty()) app.name = line.substr(5);
                else if (line.rfind("Exec=", 0) == 0) app.exec = line.substr(5);
                else if (line.rfind("Icon=", 0) == 0) app.icon = line.substr(5);
                else if (line.rfind("MimeType=", 0) == 0) {
                    std::istringstream ss(line.substr(9));
                    std::string mime;
                    while (std::getline(ss, mime, ';')) {
                        if (!mime.empty()) app.mime_types.push_back(mime);
                    }
                }
            }
            if (!app.name.empty() && !app.exec.empty()) {
                desktop_apps_.push_back(std::move(app));
            }
        }
    }
}

}  // namespace waytzar::xdg

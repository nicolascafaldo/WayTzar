#include "waytzar/theme.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <optional>
#include <sstream>
#include <unordered_map>

namespace waytzar::theme {

namespace fs = std::filesystem;

namespace {

float clamp01(float v) {
    return std::clamp(v, 0.0f, 1.0f);
}

float luminance(render::Color c) {
    return 0.2126f * c.r + 0.7152f * c.g + 0.0722f * c.b;
}

render::Color with_alpha(render::Color c, float a) {
    c.a = clamp01(a);
    return c;
}

render::Color mix_color(render::Color a, render::Color b, float t) {
    const float k = clamp01(t);
    return {
        a.r + (b.r - a.r) * k,
        a.g + (b.g - a.g) * k,
        a.b + (b.b - a.b) * k,
        a.a + (b.a - a.a) * k,
    };
}

render::Color shade_color(render::Color c, float factor) {
    return {
        clamp01(c.r * factor),
        clamp01(c.g * factor),
        clamp01(c.b * factor),
        c.a,
    };
}

bool color_eq(render::Color a, render::Color b) {
    return std::fabs(a.r - b.r) < 0.002f &&
           std::fabs(a.g - b.g) < 0.002f &&
           std::fabs(a.b - b.b) < 0.002f &&
           std::fabs(a.a - b.a) < 0.002f;
}

bool palette_eq(const ThemePalette& a, const ThemePalette& b) {
    return a.id == b.id && a.name == b.name && a.is_dark == b.is_dark &&
           color_eq(a.window_bg, b.window_bg) &&
           color_eq(a.surface_bg, b.surface_bg) &&
           color_eq(a.sidebar_bg, b.sidebar_bg) &&
           color_eq(a.toolbar_bg, b.toolbar_bg) &&
           color_eq(a.elevated_bg, b.elevated_bg) &&
           color_eq(a.border, b.border) &&
           color_eq(a.text_primary, b.text_primary) &&
           color_eq(a.accent, b.accent);
}

std::string to_lower(std::string s) {
    for (char& ch : s) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return s;
}

std::string trim_ws(std::string s) {
    const auto a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return {};
    const auto b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

std::string trim_quotes(std::string s) {
    s = trim_ws(std::move(s));
    if (s.size() >= 2 &&
        ((s.front() == '"' && s.back() == '"') || (s.front() == '\'' && s.back() == '\''))) {
        return s.substr(1, s.size() - 2);
    }
    return s;
}

int hex_digit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}

std::optional<render::Color> try_parse_hex(std::string_view sv, float default_alpha = 1.0f) {
    if (sv.empty() || sv[0] != '#') return std::nullopt;
    sv.remove_prefix(1);
    auto byte_at = [&](size_t idx) -> int {
        const int hi = hex_digit(sv[idx]);
        const int lo = hex_digit(sv[idx + 1]);
        if (hi < 0 || lo < 0) return -1;
        return (hi << 4) | lo;
    };
    if (sv.size() == 3) {
        const int r = hex_digit(sv[0]);
        const int g = hex_digit(sv[1]);
        const int b = hex_digit(sv[2]);
        if (r < 0 || g < 0 || b < 0) return std::nullopt;
        return render::Color{(r * 17) / 255.0f, (g * 17) / 255.0f, (b * 17) / 255.0f, clamp01(default_alpha)};
    }
    if (sv.size() == 6 || sv.size() == 8) {
        const int r = byte_at(0);
        const int g = byte_at(2);
        const int b = byte_at(4);
        if (r < 0 || g < 0 || b < 0) return std::nullopt;
        float a = default_alpha;
        if (sv.size() == 8) {
            const int av = byte_at(6);
            if (av < 0) return std::nullopt;
            a = av / 255.0f;
        }
        return render::Color{r / 255.0f, g / 255.0f, b / 255.0f, clamp01(a)};
    }
    return std::nullopt;
}

render::Color parse_hex_color(const std::string& hex, float alpha = 1.0f) {
    if (auto c = try_parse_hex(hex, alpha)) return *c;
    return {0.0f, 0.0f, 0.0f, alpha};
}

std::optional<float> parse_float_safe(const std::string& s) {
    try {
        size_t pos = 0;
        const float v = std::stof(trim_ws(s), &pos);
        if (pos == 0) return std::nullopt;
        return v;
    } catch (...) {
        return std::nullopt;
    }
}

std::optional<render::Color> parse_rgb_tuple(const std::string& s) {
    // Parses "r, g, b" or "r, g, b, a" (0..255 or percentage)
    std::vector<std::string> parts;
    std::string cur;
    for (char ch : s) {
        if (ch == ',') {
            parts.push_back(trim_ws(cur));
            cur.clear();
        } else {
            cur.push_back(ch);
        }
    }
    if (!cur.empty()) parts.push_back(trim_ws(cur));
    if (parts.size() < 3 || parts.size() > 4) return std::nullopt;

    auto comp = [](const std::string& p) -> std::optional<float> {
        if (!p.empty() && p.back() == '%') {
            auto v = parse_float_safe(p.substr(0, p.size() - 1));
            if (!v) return std::nullopt;
            return clamp01(*v / 100.0f);
        }
        auto v = parse_float_safe(p);
        if (!v) return std::nullopt;
        return clamp01(*v / 255.0f);
    };

    const auto r = comp(parts[0]);
    const auto g = comp(parts[1]);
    const auto b = comp(parts[2]);
    if (!r || !g || !b) return std::nullopt;
    float a = 1.0f;
    if (parts.size() == 4) {
        const auto av = parse_float_safe(parts[3]);
        if (!av) return std::nullopt;
        a = (*av > 1.0f) ? clamp01(*av / 255.0f) : clamp01(*av);
    }
    return render::Color{*r, *g, *b, a};
}

std::vector<std::string> split_css_args(const std::string& s) {
    std::vector<std::string> args;
    int depth = 0;
    std::string cur;
    for (char ch : s) {
        if (ch == '(') ++depth;
        else if (ch == ')') --depth;
        if (ch == ',' && depth == 0) {
            args.push_back(trim_ws(cur));
            cur.clear();
        } else {
            cur.push_back(ch);
        }
    }
    if (!cur.empty()) args.push_back(trim_ws(cur));
    return args;
}

std::optional<render::Color> resolve_css_color(
    const std::string& expr_raw,
    const std::unordered_map<std::string, std::string>& defs,
    int depth = 0) {
    if (depth > 8) return std::nullopt;
    const std::string expr = trim_ws(expr_raw);
    if (expr.empty()) return std::nullopt;

    if (expr[0] == '#') {
        return try_parse_hex(expr);
    }
    if (expr[0] == '@') {
        const auto it = defs.find(expr.substr(1));
        if (it == defs.end()) return std::nullopt;
        return resolve_css_color(it->second, defs, depth + 1);
    }

    const std::string low = to_lower(expr);
    if (low == "white") return render::Color{1, 1, 1, 1};
    if (low == "black") return render::Color{0, 0, 0, 1};
    if (low == "transparent") return render::Color{0, 0, 0, 0};

    const auto lp = expr.find('(');
    const auto rp = expr.rfind(')');
    if (lp != std::string::npos && rp != std::string::npos && rp > lp) {
        const std::string fn = to_lower(trim_ws(expr.substr(0, lp)));
        const std::string inner = expr.substr(lp + 1, rp - lp - 1);
        if (fn == "rgb" || fn == "rgba") {
            return parse_rgb_tuple(inner);
        }
        if (fn == "alpha") {
            const auto args = split_css_args(inner);
            if (args.size() == 2) {
                const auto base = resolve_css_color(args[0], defs, depth + 1);
                const auto factor = parse_float_safe(args[1]);
                if (base && factor) return with_alpha(*base, base->a * (*factor));
            }
        } else if (fn == "shade") {
            const auto args = split_css_args(inner);
            if (args.size() == 2) {
                const auto base = resolve_css_color(args[0], defs, depth + 1);
                const auto factor = parse_float_safe(args[1]);
                if (base && factor) return shade_color(*base, *factor);
            }
        } else if (fn == "mix") {
            const auto args = split_css_args(inner);
            if (args.size() == 3) {
                const auto c1 = resolve_css_color(args[0], defs, depth + 1);
                const auto c2 = resolve_css_color(args[1], defs, depth + 1);
                const auto ratio = parse_float_safe(args[2]);
                if (c1 && c2 && ratio) return mix_color(*c1, *c2, *ratio);
            }
        } else if (fn == "lighter") {
            if (const auto base = resolve_css_color(inner, defs, depth + 1)) {
                return shade_color(*base, 1.18f);
            }
        } else if (fn == "darker") {
            if (const auto base = resolve_css_color(inner, defs, depth + 1)) {
                return shade_color(*base, 0.82f);
            }
        }
    }
    return std::nullopt;
}

std::string strip_css_comments(const std::string& src) {
    std::string out;
    out.reserve(src.size());
    bool in_comment = false;
    for (size_t i = 0; i < src.size(); ++i) {
        if (!in_comment && i + 1 < src.size() && src[i] == '/' && src[i + 1] == '*') {
            in_comment = true;
            ++i;
        } else if (in_comment && i + 1 < src.size() && src[i] == '*' && src[i + 1] == '/') {
            in_comment = false;
            ++i;
        } else if (!in_comment) {
            out.push_back(src[i]);
        }
    }
    return out;
}

void parse_gtk_css_file(const fs::path& path,
                        std::unordered_map<std::string, std::string>& defs,
                        int depth = 0) {
    if (depth > 3) return;
    std::error_code ec;
    if (!fs::is_regular_file(path, ec)) return;
    if (fs::file_size(path, ec) > 2 * 1024 * 1024) return;

    std::ifstream in(path);
    if (!in.is_open()) return;
    std::ostringstream ss;
    ss << in.rdbuf();
    const std::string clean = strip_css_comments(ss.str());

    size_t pos = 0;
    while (pos < clean.size()) {
        const size_t at = clean.find('@', pos);
        if (at == std::string::npos) break;
        const size_t semi = clean.find(';', at);
        if (semi == std::string::npos) break;
        const std::string stmt = trim_ws(clean.substr(at, semi - at));
        pos = semi + 1;

        if (stmt.rfind("@import", 0) == 0) {
            std::string target = trim_ws(stmt.substr(7));
            if (target.rfind("url(", 0) == 0 && target.back() == ')') {
                target = trim_quotes(target.substr(4, target.size() - 5));
            } else {
                target = trim_quotes(target);
            }
            if (!target.empty() && target.rfind("resource://", 0) != 0) {
                fs::path imp = target;
                if (imp.is_relative()) imp = path.parent_path() / imp;
                parse_gtk_css_file(imp, defs, depth + 1);
            }
        } else if (stmt.rfind("@define-color", 0) == 0) {
            const std::string rest = trim_ws(stmt.substr(13));
            const auto sp = rest.find_first_of(" \t");
            if (sp != std::string::npos) {
                const std::string name = trim_ws(rest.substr(0, sp));
                const std::string val = trim_ws(rest.substr(sp + 1));
                if (!name.empty() && !val.empty()) {
                    defs[name] = val;
                }
            }
        }
    }
}

struct GtkIniInfo {
    std::string theme_name;
    std::optional<bool> prefer_dark;
};

void read_gtk_settings_ini(const fs::path& path, GtkIniInfo& out) {
    std::ifstream in(path);
    if (!in.is_open()) return;
    std::string line;
    while (std::getline(in, line)) {
        const auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = trim_ws(line.substr(0, eq));
        const std::string v = trim_quotes(line.substr(eq + 1));
        if (k == "gtk-theme-name" && !v.empty()) {
            out.theme_name = v;
        } else if (k == "gtk-application-prefer-dark-theme") {
            const std::string lv = to_lower(v);
            if (lv == "1" || lv == "true" || lv == "yes") out.prefer_dark = true;
            else if (lv == "0" || lv == "false" || lv == "no") out.prefer_dark = false;
        }
    }
}

struct ExtractedColors {
    std::string source_name;
    bool from_user_override{false};
    std::optional<render::Color> window_bg;
    std::optional<render::Color> surface_bg;
    std::optional<render::Color> sidebar_bg;
    std::optional<render::Color> toolbar_bg;
    std::optional<render::Color> elevated_bg;
    std::optional<render::Color> border;
    std::optional<render::Color> text_primary;
    std::optional<render::Color> text_secondary;
    std::optional<render::Color> text_muted;
    std::optional<render::Color> accent;
    std::optional<render::Color> secondary_accent;
    std::optional<render::Color> danger;
    std::optional<render::Color> success;
    std::optional<render::Color> warning;

    bool has_base_palette() const {
        return window_bg.has_value() || surface_bg.has_value();
    }
};

std::optional<render::Color> pick_css(const std::unordered_map<std::string, std::string>& defs,
                                      std::initializer_list<const char*> keys,
                                      bool require_opaque = false) {
    for (const char* k : keys) {
        const auto it = defs.find(k);
        if (it == defs.end()) continue;
        if (auto c = resolve_css_color(it->second, defs)) {
            if (c->a < 0.05f) continue;
            if (require_opaque && c->a < 0.75f) continue;
            return c;
        }
    }
    return std::nullopt;
}

bool extract_gtk_colors(const fs::path& config_home,
                        const std::string& theme_name,
                        bool prefer_dark,
                        ExtractedColors& out) {
    std::unordered_map<std::string, std::string> defs;

    // 1. Named GTK theme base files (pure CSS parsing, zero GTK dependency)
    if (!theme_name.empty()) {
        const fs::path home = std::getenv("HOME") ? fs::path(std::getenv("HOME")) : config_home.parent_path();
        const std::vector<fs::path> theme_roots = {
            home / ".local" / "share" / "themes" / theme_name,
            home / ".themes" / theme_name,
            fs::path("/usr/local/share/themes") / theme_name,
            fs::path("/usr/share/themes") / theme_name,
        };
        std::error_code ec;
        for (const auto& root : theme_roots) {
            if (!fs::is_directory(root, ec)) continue;
            const char* css_file = prefer_dark ? "gtk-dark.css" : "gtk.css";
            const fs::path gtk3_pref = root / "gtk-3.0" / css_file;
            const fs::path gtk3_base = root / "gtk-3.0" / "gtk.css";
            const fs::path gtk4_pref = root / "gtk-4.0" / css_file;
            const fs::path gtk4_base = root / "gtk-4.0" / "gtk.css";
            if (fs::is_regular_file(gtk3_pref, ec)) parse_gtk_css_file(gtk3_pref, defs);
            else if (fs::is_regular_file(gtk3_base, ec)) parse_gtk_css_file(gtk3_base, defs);
            if (fs::is_regular_file(gtk4_pref, ec)) parse_gtk_css_file(gtk4_pref, defs);
            else if (fs::is_regular_file(gtk4_base, ec)) parse_gtk_css_file(gtk4_base, defs);
            break;
        }
    }

    // 2. User overrides (~/.config/gtk-3.0 and ~/.config/gtk-4.0, e.g. Matugen/Gradience/nwg-look/Stylix)
    std::unordered_map<std::string, std::string> user_defs;
    parse_gtk_css_file(config_home / "gtk-3.0" / "colors.css", user_defs);
    parse_gtk_css_file(config_home / "gtk-3.0" / "gtk.css", user_defs);
    parse_gtk_css_file(config_home / "gtk-4.0" / "colors.css", user_defs);
    parse_gtk_css_file(config_home / "gtk-4.0" / "gtk.css", user_defs);

    const bool has_user_css = !user_defs.empty();
    for (const auto& [k, v] : user_defs) {
        defs[k] = v;
    }

    if (defs.empty()) return false;

    out.window_bg = pick_css(defs, {"window_bg_color", "theme_bg_color", "bg_color"}, true);
    out.surface_bg = pick_css(defs, {"view_bg_color", "theme_base_color", "base_color"}, true);
    out.sidebar_bg = pick_css(defs, {"sidebar_bg_color", "secondary_sidebar_bg_color"}, true);
    out.toolbar_bg = pick_css(defs, {"headerbar_bg_color", "headerbar_backdrop_color"}, true);
    out.elevated_bg = pick_css(defs, {"card_bg_color", "popover_bg_color", "dialog_bg_color"}, true);
    out.border = pick_css(defs, {"borders", "unfocused_borders", "border_color"}, false);
    out.text_primary = pick_css(defs, {"window_fg_color", "view_fg_color", "theme_fg_color", "theme_text_color", "fg_color"}, true);
    out.accent = pick_css(defs, {"accent_bg_color", "accent_color", "theme_selected_bg_color", "selected_bg_color"}, true);
    out.danger = pick_css(defs, {"destructive_bg_color", "destructive_color", "error_color"}, true);
    out.success = pick_css(defs, {"success_bg_color", "success_color"}, true);
    out.warning = pick_css(defs, {"warning_bg_color", "warning_color"}, true);

    if (out.has_base_palette() || out.accent.has_value()) {
        out.from_user_override = has_user_css;
        if (!theme_name.empty()) out.source_name = theme_name;
        else if (has_user_css) out.source_name = "Desktop GTK";
        return true;
    }
    return false;
}

bool extract_kde_colors(const fs::path& config_home, ExtractedColors& out) {
    const fs::path kde_path = config_home / "kdeglobals";
    std::ifstream in(kde_path);
    if (!in.is_open()) return false;

    std::string section;
    std::string line;
    std::string scheme_name;
    while (std::getline(in, line)) {
        line = trim_ws(line);
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;
        if (line.front() == '[' && line.back() == ']') {
            section = line.substr(1, line.size() - 2);
            continue;
        }
        const auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = trim_ws(line.substr(0, eq));
        const std::string v = trim_ws(line.substr(eq + 1));

        if (section == "General" && k == "ColorScheme") {
            scheme_name = v;
        } else if (section == "Colors:Window") {
            if (k == "BackgroundNormal") out.window_bg = parse_rgb_tuple(v);
            else if (k == "BackgroundAlternate" && !out.sidebar_bg) out.sidebar_bg = parse_rgb_tuple(v);
            else if (k == "ForegroundNormal") out.text_primary = parse_rgb_tuple(v);
            else if (k == "ForegroundInactive") out.text_secondary = parse_rgb_tuple(v);
            else if (k == "DecorationFocus" && !out.accent) out.accent = parse_rgb_tuple(v);
            else if (k == "ForegroundNegative") out.danger = parse_rgb_tuple(v);
            else if (k == "ForegroundPositive") out.success = parse_rgb_tuple(v);
            else if (k == "ForegroundNeutral") out.warning = parse_rgb_tuple(v);
        } else if (section == "Colors:View") {
            if (k == "BackgroundNormal") out.surface_bg = parse_rgb_tuple(v);
            else if (k == "ForegroundNormal" && !out.text_primary) out.text_primary = parse_rgb_tuple(v);
            else if (k == "ForegroundNegative" && !out.danger) out.danger = parse_rgb_tuple(v);
            else if (k == "ForegroundPositive" && !out.success) out.success = parse_rgb_tuple(v);
            else if (k == "ForegroundNeutral" && !out.warning) out.warning = parse_rgb_tuple(v);
        } else if (section == "Colors:Header") {
            if (k == "BackgroundNormal") out.toolbar_bg = parse_rgb_tuple(v);
        } else if (section == "Colors:Button") {
            if (k == "BackgroundNormal") out.elevated_bg = parse_rgb_tuple(v);
        } else if (section == "Colors:Selection") {
            if (k == "BackgroundNormal") out.accent = parse_rgb_tuple(v);
        }
    }

    if (out.has_base_palette()) {
        out.source_name = scheme_name.empty() ? "KDE Palette" : scheme_name;
        return true;
    }
    return false;
}

bool extract_qtct_colors(const fs::path& config_home, ExtractedColors& out) {
    std::string scheme_path_str;
    for (const char* dir : {"qt6ct", "qt5ct"}) {
        const fs::path conf = config_home / dir / (std::string(dir) + ".conf");
        std::ifstream in(conf);
        if (!in.is_open()) continue;
        std::string line;
        bool custom_palette = false;
        std::string candidate;
        while (std::getline(in, line)) {
            const auto eq = line.find('=');
            if (eq == std::string::npos) continue;
            const std::string k = trim_ws(line.substr(0, eq));
            const std::string v = trim_quotes(line.substr(eq + 1));
            if (k == "custom_palette") custom_palette = (to_lower(v) == "true" || v == "1");
            else if (k == "color_scheme_path") candidate = v;
        }
        if (custom_palette && !candidate.empty()) {
            scheme_path_str = candidate;
            break;
        }
    }
    if (scheme_path_str.empty()) return false;

    std::ifstream in(scheme_path_str);
    if (!in.is_open()) return false;
    std::string line;
    std::vector<render::Color> active_colors;
    while (std::getline(in, line)) {
        const auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        if (trim_ws(line.substr(0, eq)) != "active_colors") continue;
        std::istringstream ss(line.substr(eq + 1));
        std::string tok;
        while (std::getline(ss, tok, ',')) {
            tok = trim_ws(tok);
            // qt6ct stores #AARRGGBB
            if (tok.size() == 9 && tok[0] == '#') {
                const std::string rrggbb = "#" + tok.substr(3, 6);
                if (auto c = try_parse_hex(rrggbb)) active_colors.push_back(*c);
            } else if (auto c = try_parse_hex(tok)) {
                active_colors.push_back(*c);
            }
        }
        break;
    }
    // Qt QPalette ColorRole order: 0=WindowText, 1=Button, 9=Base, 10=Window, 12=Highlight
    if (active_colors.size() >= 13) {
        out.text_primary = active_colors[0];
        out.elevated_bg = active_colors[1];
        out.surface_bg = active_colors[9];
        out.window_bg = active_colors[10];
        out.accent = active_colors[12];
        out.source_name = fs::path(scheme_path_str).stem().string();
        return true;
    }
    return false;
}

std::filesystem::file_time_type latest_existing_mtime(std::initializer_list<fs::path> paths) {
    std::error_code ec;
    fs::file_time_type latest = fs::file_time_type::min();
    for (const auto& p : paths) {
        if (fs::is_regular_file(p, ec)) {
            const auto t = fs::last_write_time(p, ec);
            if (!ec && t > latest) latest = t;
        }
    }
    return latest;
}

bool extract_pywal_colors(const fs::path& config_home, const fs::path& cache_home, ExtractedColors& out) {
    struct JsonSource {
        fs::path path;
        const char* label;
    };
    const std::vector<JsonSource> candidates = {
        {cache_home / "wal" / "colors.json", "Pywal"},
        {cache_home / "wallust" / "colors.json", "Wallust"},
        {config_home / "wallust" / "colors.json", "Wallust"},
        {cache_home / "matugen" / "colors.json", "Matugen"},
        {config_home / "matugen" / "colors.json", "Matugen"},
    };

    std::error_code ec;
    fs::path chosen_path;
    const char* chosen_label = "Pywal";
    fs::file_time_type best_time = fs::file_time_type::min();
    for (const auto& c : candidates) {
        if (!fs::is_regular_file(c.path, ec)) continue;
        const auto t = fs::last_write_time(c.path, ec);
        if (!ec && (chosen_path.empty() || t > best_time)) {
            best_time = t;
            chosen_path = c.path;
            chosen_label = c.label;
        }
    }
    if (chosen_path.empty()) return false;

    std::ifstream in(chosen_path);
    if (!in.is_open()) return false;
    std::ostringstream ss;
    ss << in.rdbuf();
    const std::string text = ss.str();

    auto find_json_hex = [&](const std::string& key) -> std::optional<render::Color> {
        const std::string needle = "\"" + key + "\"";
        const auto p = text.find(needle);
        if (p == std::string::npos) return std::nullopt;
        const auto colon = text.find(':', p + needle.size());
        if (colon == std::string::npos) return std::nullopt;
        const auto q1 = text.find('"', colon + 1);
        if (q1 == std::string::npos) return std::nullopt;
        const auto q2 = text.find('"', q1 + 1);
        if (q2 == std::string::npos) return std::nullopt;
        return try_parse_hex(text.substr(q1 + 1, q2 - q1 - 1));
    };

    out.window_bg = find_json_hex("background");
    if (!out.window_bg) out.window_bg = find_json_hex("surface");
    out.surface_bg = find_json_hex("surface_container");
    out.text_primary = find_json_hex("foreground");
    if (!out.text_primary) out.text_primary = find_json_hex("on_surface");
    out.accent = find_json_hex("primary");
    if (!out.accent) out.accent = find_json_hex("color4");
    if (!out.accent) out.accent = find_json_hex("color6");
    out.danger = find_json_hex("error");
    if (!out.danger) out.danger = find_json_hex("color1");
    out.success = find_json_hex("color2");
    out.warning = find_json_hex("color3");
    if ((out.window_bg || out.surface_bg) && out.text_primary) {
        out.source_name = chosen_label;
        return true;
    }
    return false;
}

std::string extract_xfce_theme_name(const fs::path& config_home) {
    const fs::path xml_path = config_home / "xfce4" / "xfconf" / "xfce-perchannel-xml" / "xsettings.xml";
    std::ifstream in(xml_path);
    if (!in.is_open()) return {};
    std::string line;
    while (std::getline(in, line)) {
        if (line.find("name=\"ThemeName\"") == std::string::npos) continue;
        const auto vpos = line.find("value=\"");
        if (vpos == std::string::npos) continue;
        const auto vend = line.find('"', vpos + 7);
        if (vend != std::string::npos && vend > vpos + 7) {
            return line.substr(vpos + 7, vend - (vpos + 7));
        }
    }
    return {};
}

std::optional<render::Color> parse_ron_rgb(const std::string& text) {
    // Parses COSMIC RON colors like: (red: 0.12, green: 0.14, blue: 0.18, alpha: 1.0)
    auto read_field = [&](const char* field) -> std::optional<float> {
        const std::string needle = std::string(field) + ":";
        const auto pos = text.find(needle);
        if (pos == std::string::npos) return std::nullopt;
        size_t i = pos + needle.size();
        while (i < text.size() && std::isspace(static_cast<unsigned char>(text[i]))) ++i;
        size_t j = i;
        while (j < text.size() &&
               (std::isdigit(static_cast<unsigned char>(text[j])) ||
                text[j] == '.' || text[j] == '-' || text[j] == 'e' || text[j] == 'E')) {
            ++j;
        }
        if (j == i) return std::nullopt;
        return parse_float_safe(text.substr(i, j - i));
    };
    const auto r = read_field("red");
    const auto g = read_field("green");
    const auto b = read_field("blue");
    if (!r || !g || !b) return std::nullopt;
    const auto a = read_field("alpha");
    return render::Color{
        clamp01(*r > 1.0f ? *r / 255.0f : *r),
        clamp01(*g > 1.0f ? *g / 255.0f : *g),
        clamp01(*b > 1.0f ? *b / 255.0f : *b),
        a ? clamp01(*a) : 1.0f,
    };
}

std::optional<render::Color> read_cosmic_ron_color_file(const fs::path& file_path) {
    std::ifstream in(file_path);
    if (!in.is_open()) return std::nullopt;
    std::ostringstream ss;
    ss << in.rdbuf();
    return parse_ron_rgb(ss.str());
}

std::optional<render::Color> find_cosmic_palette_key(const std::string& ron, const char* key) {
    const std::string needle = std::string(key) + ":";
    const auto pos = ron.find(needle);
    if (pos == std::string::npos) return std::nullopt;
    const auto lp = ron.find('(', pos + needle.size());
    if (lp == std::string::npos) return std::nullopt;
    const auto rp = ron.find(')', lp + 1);
    if (rp == std::string::npos) return std::nullopt;
    return parse_ron_rgb(ron.substr(lp, rp - lp + 1));
}

bool extract_cosmic_colors(const fs::path& config_home, bool prefer_dark_hint, ExtractedColors& out) {
    const fs::path cosmic_root = config_home / "cosmic";
    std::error_code ec;
    if (!fs::is_directory(cosmic_root, ec)) return false;

    bool is_dark = prefer_dark_hint;
    {
        std::ifstream mode_in(cosmic_root / "com.system76.CosmicTheme.Mode" / "v1" / "is_dark");
        if (mode_in.is_open()) {
            std::string val;
            std::getline(mode_in, val);
            const std::string lv = to_lower(trim_ws(val));
            if (lv == "true") is_dark = true;
            else if (lv == "false") is_dark = false;
        }
    }

    const fs::path theme_dir =
        cosmic_root / (is_dark ? "com.system76.CosmicTheme.Dark" : "com.system76.CosmicTheme.Light") / "v1";
    if (!fs::is_directory(theme_dir, ec)) return false;

    std::ifstream pal_in(theme_dir / "palette");
    if (pal_in.is_open()) {
        std::ostringstream ss;
        ss << pal_in.rdbuf();
        const std::string ron = ss.str();
        out.window_bg = find_cosmic_palette_key(ron, "neutral_0");
        if (!out.window_bg) out.window_bg = find_cosmic_palette_key(ron, "neutral_1");
        out.surface_bg = find_cosmic_palette_key(ron, "neutral_1");
        if (!out.surface_bg) out.surface_bg = find_cosmic_palette_key(ron, "neutral_2");
        out.toolbar_bg = find_cosmic_palette_key(ron, "neutral_2");
        out.elevated_bg = find_cosmic_palette_key(ron, "neutral_3");
        out.border = find_cosmic_palette_key(ron, "neutral_4");
        out.text_primary = find_cosmic_palette_key(ron, "neutral_10");
        if (!out.text_primary) out.text_primary = find_cosmic_palette_key(ron, "neutral_9");
        out.text_muted = find_cosmic_palette_key(ron, "neutral_7");
        out.accent = find_cosmic_palette_key(ron, "accent_blue");
        out.danger = find_cosmic_palette_key(ron, "bright_red");
        out.success = find_cosmic_palette_key(ron, "bright_green");
        out.warning = find_cosmic_palette_key(ron, "bright_orange");
    }

    // Individual COSMIC v1 override files take precedence over palette defaults
    if (auto c = read_cosmic_ron_color_file(theme_dir / "accent")) out.accent = c;
    if (auto c = read_cosmic_ron_color_file(theme_dir / "bg_color")) out.window_bg = c;
    if (auto c = read_cosmic_ron_color_file(theme_dir / "primary_container_bg")) out.surface_bg = c;

    if (out.has_base_palette() || out.accent.has_value()) {
        out.from_user_override = true;
        out.source_name = is_dark ? "COSMIC Dark" : "COSMIC Light";
        return true;
    }
    return false;
}

bool extract_lxqt_colors(const fs::path& config_home, ExtractedColors& out) {
    const fs::path lxqt_conf = config_home / "lxqt" / "lxqt.conf";
    std::ifstream in(lxqt_conf);
    if (!in.is_open()) return false;

    auto parse_lxqt_palette_stream = [&](std::istream& st) {
        std::string section;
        std::string line;
        while (std::getline(st, line)) {
            line = trim_ws(line);
            if (line.empty() || line[0] == '#' || line[0] == ';') continue;
            if (line.front() == '[' && line.back() == ']') {
                section = line.substr(1, line.size() - 2);
                continue;
            }
            if (section != "Palette" && !section.empty()) continue;
            const auto eq = line.find('=');
            if (eq == std::string::npos) continue;
            const std::string k = trim_ws(line.substr(0, eq));
            const std::string v = trim_quotes(line.substr(eq + 1));
            const auto c = try_parse_hex(v);
            if (!c) continue;
            if (k == "window_color") out.window_bg = *c;
            else if (k == "base_color") out.surface_bg = *c;
            else if (k == "window_text_color" || k == "text_color") out.text_primary = *c;
            else if (k == "highlight_color") out.accent = *c;
            else if (k == "button_color") out.elevated_bg = *c;
        }
    };

    std::string palette_file;
    {
        std::string line;
        while (std::getline(in, line)) {
            const auto eq = line.find('=');
            if (eq == std::string::npos) continue;
            if (trim_ws(line.substr(0, eq)) == "palette_file") {
                palette_file = trim_quotes(line.substr(eq + 1));
                break;
            }
        }
    }
    if (!palette_file.empty()) {
        std::ifstream pal_in(palette_file);
        if (pal_in.is_open()) {
            parse_lxqt_palette_stream(pal_in);
            if (out.has_base_palette()) {
                out.source_name = "LXQt " + fs::path(palette_file).stem().string();
                return true;
            }
        }
    }
    in.clear();
    in.seekg(0);
    parse_lxqt_palette_stream(in);
    if (out.has_base_palette()) {
        out.source_name = "LXQt";
        return true;
    }
    return false;
}

std::string normalize_key(std::string_view raw) {
    std::string out;
    out.reserve(raw.size());
    bool prev_underscore = false;
    for (char ch : raw) {
        if (std::isalnum(static_cast<unsigned char>(ch))) {
            out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
            prev_underscore = false;
        } else if (ch == '_' || ch == '-' || ch == '.' || ch == ' ' || ch == '/') {
            if (!out.empty() && !prev_underscore) {
                out.push_back('_');
                prev_underscore = true;
            }
        }
    }
    while (!out.empty() && out.back() == '_') out.pop_back();
    return out;
}

std::string strip_value_comments(std::string raw) {
    raw = trim_ws(std::move(raw));
    if (raw.empty()) return raw;
    if (raw.front() == '"' || raw.front() == '\'') {
        const char q = raw.front();
        const auto endq = raw.find(q, 1);
        if (endq != std::string::npos) {
            return raw.substr(1, endq - 1);
        }
        return trim_quotes(std::move(raw));
    }
    // Strip inline ';' or '//' comments
    for (size_t i = 0; i < raw.size(); ++i) {
        if (raw[i] == ';' || (raw[i] == '/' && i + 1 < raw.size() && raw[i + 1] == '/')) {
            raw = raw.substr(0, i);
            break;
        }
        // Strip inline '#' comment only when preceded by whitespace (preserve leading '#RRGGBB')
        if (i > 0 && raw[i] == '#' && std::isspace(static_cast<unsigned char>(raw[i - 1]))) {
            raw = raw.substr(0, i);
            break;
        }
    }
    return trim_ws(std::move(raw));
}

std::optional<render::Color> try_parse_any_color(std::string_view raw_sv) {
    std::string s = strip_value_comments(std::string(raw_sv));
    if (s.empty()) return std::nullopt;
    if (s[0] == '#') {
        const auto sp = s.find_first_of(" \t");
        if (sp != std::string::npos) s = s.substr(0, sp);
        return try_parse_hex(s);
    }
    if (s.size() >= 8 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
        std::string hex = "#" + s.substr(2);
        const auto sp = hex.find_first_of(" \t");
        if (sp != std::string::npos) hex = hex.substr(0, sp);
        return try_parse_hex(hex);
    }
    const std::string low = to_lower(s);
    if (low.rfind("rgb(", 0) == 0 || low.rfind("rgba(", 0) == 0) {
        const auto lp = s.find('(');
        const auto rp = s.rfind(')');
        if (lp != std::string::npos && rp != std::string::npos && rp > lp) {
            return parse_rgb_tuple(s.substr(lp + 1, rp - lp - 1));
        }
    }
    if (s.size() == 6 || s.size() == 8) {
        bool all_hex = true;
        for (char c : s) {
            if (hex_digit(c) < 0) {
                all_hex = false;
                break;
            }
        }
        if (all_hex) return try_parse_hex("#" + s);
    }
    return std::nullopt;
}

std::string apply_modernwm_preset_defaults(const std::string& preset_raw, ExtractedColors& out) {
    const std::string norm = normalize_key(preset_raw);
    if (norm.empty()) return {};

    if (norm.find("solaris") != std::string::npos || norm.find("crimson") != std::string::npos) {
        out.window_bg = parse_hex_color("#211B24");
        out.surface_bg = parse_hex_color("#2A232E");
        out.toolbar_bg = parse_hex_color("#332B38");
        out.elevated_bg = parse_hex_color("#332B38");
        out.border = parse_hex_color("#4F4059");
        out.text_primary = parse_hex_color("#F8EDF1");
        out.text_muted = parse_hex_color("#B291A6");
        out.accent = parse_hex_color("#FB7185");
        out.secondary_accent = parse_hex_color("#FBBF24");
        return "Solaris Crimson";
    }
    if (norm.find("astral") != std::string::npos || norm.find("cyan") != std::string::npos) {
        out.window_bg = parse_hex_color("#121722");
        out.surface_bg = parse_hex_color("#1A2232");
        out.toolbar_bg = parse_hex_color("#232E42");
        out.elevated_bg = parse_hex_color("#232E42");
        out.border = parse_hex_color("#364663");
        out.text_primary = parse_hex_color("#EBF4FF");
        out.text_muted = parse_hex_color("#8EA3BF");
        out.accent = parse_hex_color("#38BDF8");
        out.secondary_accent = parse_hex_color("#A78BFA");
        return "Astral Cyan";
    }
    if (norm.find("phosphor") != std::string::npos || norm.find("amber") != std::string::npos) {
        out.window_bg = parse_hex_color("#1A1510");
        out.surface_bg = parse_hex_color("#241D16");
        out.toolbar_bg = parse_hex_color("#2E251C");
        out.elevated_bg = parse_hex_color("#2E251C");
        out.border = parse_hex_color("#4D3E2D");
        out.text_primary = parse_hex_color("#FBF2E1");
        out.text_muted = parse_hex_color("#B59D7B");
        out.accent = parse_hex_color("#F59E0B");
        out.secondary_accent = parse_hex_color("#FB923C");
        return "Phosphor Amber";
    }
    if (norm.find("pc_98") != std::string::npos || norm.find("pc98") != std::string::npos ||
        norm.find("jade") != std::string::npos) {
        out.window_bg = parse_hex_color("#121D1A");
        out.surface_bg = parse_hex_color("#192824");
        out.toolbar_bg = parse_hex_color("#21342F");
        out.elevated_bg = parse_hex_color("#21342F");
        out.border = parse_hex_color("#345249");
        out.text_primary = parse_hex_color("#E9FAF4");
        out.text_muted = parse_hex_color("#8BB3A5");
        out.accent = parse_hex_color("#34D399");
        out.secondary_accent = parse_hex_color("#FBBF24");
        return "PC-98 Jade";
    }
    if (norm.find("nordic") != std::string::npos || norm.find("mono") != std::string::npos) {
        out.window_bg = parse_hex_color("#1B1E24");
        out.surface_bg = parse_hex_color("#232730");
        out.toolbar_bg = parse_hex_color("#2C313C");
        out.elevated_bg = parse_hex_color("#2C313C");
        out.border = parse_hex_color("#414857");
        out.text_primary = parse_hex_color("#ECEFF4");
        out.text_muted = parse_hex_color("#9AA4B5");
        out.accent = parse_hex_color("#88C0D0");
        out.secondary_accent = parse_hex_color("#D8DEE9");
        return "Nordic Mono";
    }
    if (norm == "custom") {
        return "ModernWM";
    }
    return trim_ws(preset_raw);
}

bool extract_modernwm_colors(const fs::path& config_home, ExtractedColors& out) {
    const fs::path base_dir = config_home / "modernwm";
    std::error_code ec;
    if (!fs::is_directory(base_dir, ec)) return false;

    const std::vector<fs::path> candidates = {
        base_dir / "modernwm.config",
        base_dir / "modernwm.conf",
        base_dir / "modernwm.toml",
        base_dir / "colors.config",
        base_dir / "colors.conf",
        base_dir / "colors.toml",
        base_dir / "theme.conf",
        base_dir / "theme.toml",
    };

    fs::path config_path;
    for (const auto& p : candidates) {
        if (fs::is_regular_file(p, ec)) {
            config_path = p;
            break;
        }
    }
    if (config_path.empty()) return false;

    std::ifstream in(config_path);
    if (!in.is_open()) return false;

    std::string section;
    std::string line;
    std::string preset_name;
    std::vector<std::pair<std::string, std::string>> color_entries;

    while (std::getline(in, line)) {
        std::string trimmed = trim_ws(line);
        if (trimmed.empty() || trimmed[0] == '#' || trimmed[0] == ';' ||
            (trimmed.size() >= 2 && trimmed[0] == '/' && trimmed[1] == '/')) {
            continue;
        }
        if (trimmed.front() == '[' && trimmed.back() == ']') {
            section = normalize_key(trimmed.substr(1, trimmed.size() - 2));
            continue;
        }

        std::string raw_key;
        std::string raw_val;
        const auto eq = trimmed.find('=');
        if (eq != std::string::npos) {
            raw_key = trimmed.substr(0, eq);
            raw_val = trimmed.substr(eq + 1);
        } else {
            const auto colon = trimmed.find(':');
            if (colon != std::string::npos && trimmed.find('#') > colon) {
                raw_key = trimmed.substr(0, colon);
                raw_val = trimmed.substr(colon + 1);
            } else {
                const auto sp = trimmed.find_first_of(" \t");
                if (sp == std::string::npos) continue;
                raw_key = trimmed.substr(0, sp);
                raw_val = trimmed.substr(sp + 1);
            }
        }

        const std::string k = normalize_key(raw_key);
        const std::string v = strip_value_comments(raw_val);
        if (k.empty() || v.empty()) continue;

        const bool in_theme_sec = section.empty() || section == "colors" || section == "color" ||
                                  section == "theme" || section == "appearance" ||
                                  section == "general" || section == "palette";
        if (in_theme_sec &&
            (k == "preset" || k == "theme" || k == "theme_preset" || k == "color_preset" ||
             k == "color_scheme" || k == "scheme" || k == "palette")) {
            preset_name = v;
            continue;
        }

        const bool in_color_sec = section.empty() || section == "colors" || section == "color" ||
                                  section == "theme" || section == "appearance" ||
                                  section == "palette" || section == "borders" ||
                                  section == "bar" || section == "panel" || section == "status_bar";
        if (in_color_sec) {
            color_entries.emplace_back(k, v);
        }
    }

    // 1. Seed preset defaults if a known ModernWM preset name is present
    std::string pretty_name;
    if (!preset_name.empty()) {
        pretty_name = apply_modernwm_preset_defaults(preset_name, out);
    }

    // 2. Apply explicit hex/rgb overrides from [colors] (always wins over preset defaults)
    std::optional<render::Color> explicit_canvas;
    std::optional<render::Color> explicit_surface;
    std::optional<render::Color> explicit_panel;
    std::optional<render::Color> explicit_sidebar;
    std::optional<render::Color> explicit_border;
    std::optional<render::Color> explicit_text;
    std::optional<render::Color> explicit_muted;
    std::optional<render::Color> explicit_accent;
    std::optional<render::Color> fallback_accent;
    std::optional<render::Color> explicit_secondary_accent;
    std::optional<render::Color> explicit_danger;
    std::optional<render::Color> explicit_success;
    std::optional<render::Color> explicit_warning;

    auto key_matches = [](const std::string& key, std::initializer_list<const char*> names) {
        for (const char* n : names) {
            if (key == n) return true;
        }
        return false;
    };

    for (const auto& [orig_k, raw_v] : color_entries) {
        const auto parsed = try_parse_any_color(raw_v);
        if (!parsed || parsed->a < 0.05f) continue;

        std::string k = orig_k;
        if (k.rfind("color_", 0) == 0 && k.size() > 6) k = k.substr(6);
        else if (k.rfind("theme_", 0) == 0 && k.size() > 6) k = k.substr(6);

        if (key_matches(k, {"canvas_bg", "canvas_background", "canvas", "bg_canvas",
                            "desktop_bg", "desktop_background", "background", "bg",
                            "base_bg", "root_bg", "bg_primary", "primary_bg", "bg0"})) {
            explicit_canvas = *parsed;
        } else if (key_matches(k, {"window_surface", "surface_window", "window_bg", "window_background",
                                   "window", "surface", "surface_bg", "surface_background", "bg_surface",
                                   "view_bg", "content_bg", "bg_secondary", "secondary_bg", "bg1"})) {
            explicit_surface = *parsed;
        } else if (key_matches(k, {"sidebar_bg", "sidebar", "sidebar_surface"})) {
            explicit_sidebar = *parsed;
        } else if (key_matches(k, {"panel_bg", "panel_background", "panel_surface", "panel_bar", "panel",
                                   "panel_status_bar", "panel_and_status_bar",
                                   "status_bar_bg", "statusbar_bg", "status_bar", "statusbar",
                                   "bar_bg", "bar_background", "bar_surface", "bar", "header_bg",
                                   "toolbar_bg", "elevated_bg", "surface_elevated", "bg_elevated",
                                   "card_bg", "bg2"})) {
            explicit_panel = *parsed;
        } else if (key_matches(k, {"ui_divider_frame", "ui_divider", "divider_frame", "divider",
                                   "divider_color", "ui_frame", "frame", "frame_color", "frame_border",
                                   "border_frame", "border", "border_color", "ui_border",
                                   "border_inactive", "inactive_border", "unfocused_border",
                                   "border_unfocused", "outline", "separator", "stroke"})) {
            explicit_border = *parsed;
        } else if (key_matches(k, {"primary_text", "text_primary", "text", "text_color", "text_fg",
                                   "fg_text", "fg", "foreground", "fg_primary", "primary_fg",
                                   "font_color"})) {
            explicit_text = *parsed;
        } else if (key_matches(k, {"muted_text", "text_muted", "muted", "fg_muted", "muted_fg",
                                   "secondary_text", "text_secondary", "fg_secondary",
                                   "subtext", "text_sub", "dim_text", "text_dim"})) {
            explicit_muted = *parsed;
        } else if (key_matches(k, {"primary_accent", "accent_primary", "accent", "accent_color",
                                   "accent_1", "accent1", "primary", "highlight", "highlight_color",
                                   "focus_color", "focus"})) {
            explicit_accent = *parsed;
        } else if (key_matches(k, {"active_border", "border_active", "focused_border",
                                   "border_focused", "border_focus", "active_border_start"})) {
            fallback_accent = *parsed;
        } else if (key_matches(k, {"secondary_accent", "accent_secondary", "accent2", "accent_2",
                                   "secondary", "accent_alt", "alt_accent", "active_border_end",
                                   "border_active_end", "border_active_2"})) {
            explicit_secondary_accent = *parsed;
        } else if (key_matches(k, {"danger", "error", "urgent", "critical", "destructive", "red"})) {
            explicit_danger = *parsed;
        } else if (key_matches(k, {"success", "ok", "positive", "green"})) {
            explicit_success = *parsed;
        } else if (key_matches(k, {"warning", "warn", "yellow", "amber"})) {
            explicit_warning = *parsed;
        }
    }

    if (explicit_canvas) out.window_bg = explicit_canvas;
    if (explicit_surface) out.surface_bg = explicit_surface;
    if (explicit_sidebar) out.sidebar_bg = explicit_sidebar;
    if (explicit_panel) {
        out.toolbar_bg = explicit_panel;
        out.elevated_bg = explicit_panel;
    }
    if (explicit_border) out.border = explicit_border;
    if (explicit_text) out.text_primary = explicit_text;
    if (explicit_muted) out.text_muted = explicit_muted;
    if (explicit_accent) out.accent = explicit_accent;
    else if (fallback_accent && !out.accent) out.accent = fallback_accent;
    if (explicit_secondary_accent) out.secondary_accent = explicit_secondary_accent;
    if (explicit_danger) out.danger = explicit_danger;
    if (explicit_success) out.success = explicit_success;
    if (explicit_warning) out.warning = explicit_warning;

    if (out.has_base_palette() || out.accent.has_value()) {
        out.from_user_override = true;
        out.source_name = pretty_name.empty() ? "ModernWM" : pretty_name;
        return true;
    }
    return false;
}

std::optional<render::Color> gnome_named_accent(const std::string& name) {
    const std::string n = to_lower(name);
    if (n == "blue") return parse_hex_color("#3584E4");
    if (n == "teal") return parse_hex_color("#2190A4");
    if (n == "green") return parse_hex_color("#3A944A");
    if (n == "yellow") return parse_hex_color("#C88800");
    if (n == "orange") return parse_hex_color("#ED5B00");
    if (n == "red") return parse_hex_color("#E62D42");
    if (n == "pink") return parse_hex_color("#D56199");
    if (n == "purple") return parse_hex_color("#9141AC");
    if (n == "slate") return parse_hex_color("#6F8396");
    return std::nullopt;
}

bool name_suggests_dark(const std::string& s) {
    const std::string l = to_lower(s);
    return l.find("dark") != std::string::npos ||
           l.find("mocha") != std::string::npos ||
           l.find("macchiato") != std::string::npos ||
           l.find("frappe") != std::string::npos ||
           l.find("dracula") != std::string::npos ||
           l.find("nord") != std::string::npos ||
           l.find("night") != std::string::npos ||
           l.find("obsidian") != std::string::npos;
}

bool name_suggests_light(const std::string& s) {
    const std::string l = to_lower(s);
    return l.find("light") != std::string::npos ||
           l.find("latte") != std::string::npos ||
           l.find("day") != std::string::npos;
}

void derive_accent_tokens(ThemePalette& p) {
    p.accent.a = 1.0f;
    p.accent_soft = with_alpha(p.accent, p.is_dark ? 0.16f : 0.12f);
    p.selection = with_alpha(p.accent, p.is_dark ? 0.22f : 0.15f);
    p.selected_border = with_alpha(p.accent, p.is_dark ? 0.56f : 0.46f);
}

void build_harmonious_palette(ThemePalette& p, const ExtractedColors& ext, bool high_contrast) {
    // Establish primary background and dark/light polarity from actual background luminance
    if (ext.window_bg) {
        p.window_bg = with_alpha(*ext.window_bg, 1.0f);
        p.is_dark = luminance(p.window_bg) < 0.45f;
    } else if (ext.surface_bg) {
        p.surface_bg = with_alpha(*ext.surface_bg, 1.0f);
        p.is_dark = luminance(p.surface_bg) < 0.45f;
        p.window_bg = p.is_dark ? shade_color(p.surface_bg, 0.88f)
                                : mix_color(p.surface_bg, render::Color{0.92f, 0.93f, 0.96f, 1.0f}, 0.5f);
    }

    const render::Color contrast_anchor =
        p.is_dark ? render::Color{1.0f, 1.0f, 1.0f, 1.0f} : render::Color{0.0f, 0.0f, 0.0f, 1.0f};

    if (ext.surface_bg) {
        p.surface_bg = with_alpha(*ext.surface_bg, 1.0f);
    } else {
        p.surface_bg = p.is_dark ? mix_color(p.window_bg, contrast_anchor, 0.04f)
                                 : mix_color(p.window_bg, render::Color{1, 1, 1, 1}, 0.72f);
    }

    if (ext.sidebar_bg) {
        p.sidebar_bg = with_alpha(*ext.sidebar_bg, 1.0f);
    } else {
        p.sidebar_bg = p.is_dark ? mix_color(p.window_bg, p.surface_bg, 0.42f)
                                 : mix_color(p.window_bg, p.surface_bg, 0.35f);
    }

    if (ext.toolbar_bg) {
        p.toolbar_bg = with_alpha(*ext.toolbar_bg, 1.0f);
    } else {
        p.toolbar_bg = p.is_dark ? mix_color(p.surface_bg, contrast_anchor, 0.03f)
                                 : mix_color(p.window_bg, contrast_anchor, 0.02f);
    }

    if (ext.elevated_bg) {
        p.elevated_bg = with_alpha(*ext.elevated_bg, 1.0f);
    } else {
        p.elevated_bg = p.is_dark ? mix_color(p.surface_bg, contrast_anchor, 0.07f)
                                  : render::Color{1.0f, 1.0f, 1.0f, 1.0f};
    }

    if (ext.text_primary) {
        p.text_primary = with_alpha(*ext.text_primary, 1.0f);
    } else {
        p.text_primary = p.is_dark ? parse_hex_color("#ECEFF4") : parse_hex_color("#181C24");
    }

    // Ensure text_primary actually contrasts with surface_bg
    if (std::fabs(luminance(p.text_primary) - luminance(p.surface_bg)) < 0.25f) {
        p.text_primary = p.is_dark ? parse_hex_color("#ECEFF4") : parse_hex_color("#181C24");
    }

    if (ext.text_muted) {
        p.text_muted = with_alpha(*ext.text_muted, 1.0f);
        if (ext.text_secondary) {
            p.text_secondary = with_alpha(*ext.text_secondary, 1.0f);
        } else {
            p.text_secondary = mix_color(p.text_primary, p.text_muted, high_contrast ? 0.35f : 0.48f);
        }
    } else {
        if (ext.text_secondary) {
            p.text_secondary = with_alpha(*ext.text_secondary, 1.0f);
        } else {
            p.text_secondary = mix_color(p.text_primary, p.surface_bg, high_contrast ? 0.20f : 0.32f);
        }
        p.text_muted = mix_color(p.text_primary, p.surface_bg, high_contrast ? 0.36f : 0.50f);
    }

    if (ext.border && ext.border->a >= 0.45f) {
        p.border = with_alpha(*ext.border, 1.0f);
    } else {
        p.border = mix_color(p.surface_bg, p.text_primary,
                             high_contrast ? 0.34f : (p.is_dark ? 0.14f : 0.16f));
    }
    p.border_subtle = mix_color(p.surface_bg, p.border, high_contrast ? 0.80f : 0.58f);

    if (ext.accent) {
        p.accent = with_alpha(*ext.accent, 1.0f);
    }
    derive_accent_tokens(p);

    p.hover = with_alpha(p.text_primary, p.is_dark ? 0.06f : 0.055f);
    if (ext.secondary_accent) {
        p.folder_tint = with_alpha(*ext.secondary_accent, 1.0f);
    } else {
        p.folder_tint = p.is_dark ? parse_hex_color("#E5B567") : parse_hex_color("#D49B35");
    }
    if (ext.danger) p.danger = with_alpha(*ext.danger, 1.0f);
    if (ext.success) p.success = with_alpha(*ext.success, 1.0f);
    if (ext.warning) p.warning = with_alpha(*ext.warning, 1.0f);
    else if (ext.secondary_accent) p.warning = with_alpha(*ext.secondary_accent, 1.0f);
    p.window_opacity = 1.0f;
}

}  // namespace

ThemeEngine::ThemeEngine() {
    system_palette_ = builtin_dark();
    system_palette_.id = "system-desktop";
    system_palette_.name = "System (Desktop)";

    themes_ = {
        system_palette_,
        builtin_dark(),
        builtin_light(),
        builtin_nord_frost(),
        builtin_catppuccin_mocha(),
    };
    active_ = system_palette_;
    following_system_ = true;
}

ThemePalette ThemeEngine::builtin_dark() {
    return {
        .id = "waytzar-dark",
        .name = "Waytzar Dark",
        .is_dark = true,
        .window_bg = parse_hex_color("#111318", 1.0f),
        .surface_bg = parse_hex_color("#171A21"),
        .sidebar_bg = parse_hex_color("#14171D"),
        .toolbar_bg = parse_hex_color("#1A1E26"),
        .elevated_bg = parse_hex_color("#212631"),
        .border = parse_hex_color("#2A303D"),
        .border_subtle = parse_hex_color("#202530"),
        .text_primary = parse_hex_color("#ECEFF4"),
        .text_secondary = parse_hex_color("#A5B0C2"),
        .text_muted = parse_hex_color("#727D91"),
        .accent = parse_hex_color("#4C9AFF"),
        .accent_soft = parse_hex_color("#4C9AFF", 0.16f),
        .selection = parse_hex_color("#4C9AFF", 0.22f),
        .selected_border = parse_hex_color("#4C9AFF", 0.55f),
        .hover = parse_hex_color("#FFFFFF", 0.055f),
        .folder_tint = parse_hex_color("#E5B567"),
        .danger = parse_hex_color("#E5534B"),
        .success = parse_hex_color("#3FB950"),
        .warning = parse_hex_color("#D29922"),
        .window_opacity = 1.0f,
    };
}

ThemePalette ThemeEngine::builtin_light() {
    return {
        .id = "waytzar-light",
        .name = "Waytzar Light",
        .is_dark = false,
        .window_bg = parse_hex_color("#F3F5F8", 1.0f),
        .surface_bg = parse_hex_color("#FFFFFF"),
        .sidebar_bg = parse_hex_color("#F6F8FA"),
        .toolbar_bg = parse_hex_color("#F0F2F6"),
        .elevated_bg = parse_hex_color("#FFFFFF"),
        .border = parse_hex_color("#D8DEE9"),
        .border_subtle = parse_hex_color("#E6EAF2"),
        .text_primary = parse_hex_color("#181C24"),
        .text_secondary = parse_hex_color("#4B5565"),
        .text_muted = parse_hex_color("#6F7A8C"),
        .accent = parse_hex_color("#0067C0"),
        .accent_soft = parse_hex_color("#0067C0", 0.12f),
        .selection = parse_hex_color("#0067C0", 0.14f),
        .selected_border = parse_hex_color("#0067C0", 0.45f),
        .hover = parse_hex_color("#0F172A", 0.05f),
        .folder_tint = parse_hex_color("#D49B35"),
        .danger = parse_hex_color("#C9372C"),
        .success = parse_hex_color("#1F883D"),
        .warning = parse_hex_color("#9A6700"),
        .window_opacity = 1.0f,
    };
}

ThemePalette ThemeEngine::builtin_nord_frost() {
    return {
        .id = "nord-frost",
        .name = "Nord Frost",
        .is_dark = true,
        .window_bg = parse_hex_color("#242933", 1.0f),
        .surface_bg = parse_hex_color("#2E3440"),
        .sidebar_bg = parse_hex_color("#272C36"),
        .toolbar_bg = parse_hex_color("#323946"),
        .elevated_bg = parse_hex_color("#3B4252"),
        .border = parse_hex_color("#434C5E"),
        .border_subtle = parse_hex_color("#373F4E"),
        .text_primary = parse_hex_color("#ECEFF4"),
        .text_secondary = parse_hex_color("#D8DEE9"),
        .text_muted = parse_hex_color("#8C98AD"),
        .accent = parse_hex_color("#88C0D0"),
        .accent_soft = parse_hex_color("#88C0D0", 0.16f),
        .selection = parse_hex_color("#88C0D0", 0.22f),
        .selected_border = parse_hex_color("#88C0D0", 0.52f),
        .hover = parse_hex_color("#ECEFF4", 0.06f),
        .folder_tint = parse_hex_color("#EBCB8B"),
        .danger = parse_hex_color("#BF616A"),
        .success = parse_hex_color("#A3BE8C"),
        .warning = parse_hex_color("#D08770"),
        .window_opacity = 1.0f,
    };
}

ThemePalette ThemeEngine::builtin_catppuccin_mocha() {
    return {
        .id = "catppuccin-mocha",
        .name = "Catppuccin Mocha",
        .is_dark = true,
        .window_bg = parse_hex_color("#11111B", 1.0f),
        .surface_bg = parse_hex_color("#1E1E2E"),
        .sidebar_bg = parse_hex_color("#181825"),
        .toolbar_bg = parse_hex_color("#232334"),
        .elevated_bg = parse_hex_color("#313244"),
        .border = parse_hex_color("#45475A"),
        .border_subtle = parse_hex_color("#313244"),
        .text_primary = parse_hex_color("#CDD6F4"),
        .text_secondary = parse_hex_color("#BAC2DE"),
        .text_muted = parse_hex_color("#7F849C"),
        .accent = parse_hex_color("#89B4FA"),
        .accent_soft = parse_hex_color("#89B4FA", 0.16f),
        .selection = parse_hex_color("#89B4FA", 0.22f),
        .selected_border = parse_hex_color("#89B4FA", 0.55f),
        .hover = parse_hex_color("#CDD6F4", 0.06f),
        .folder_tint = parse_hex_color("#F9E2AF"),
        .danger = parse_hex_color("#F38BA8"),
        .success = parse_hex_color("#A6E3A1"),
        .warning = parse_hex_color("#FAB387"),
        .window_opacity = 1.0f,
    };
}

ThemePalette ThemeEngine::resolve_desktop_theme(const xdg::DesktopThemeInfo& portal_info,
                                                const fs::path& config_home,
                                                const fs::path& cache_home,
                                                bool* detected_custom_out) const {
    if (detected_custom_out) *detected_custom_out = false;

    // 1. Explicit Waytzar desktop theme override (~/.config/waytzar/themes/system.toml or desktop.toml)
    std::error_code ec;
    for (const char* fname : {"system.toml", "desktop.toml"}) {
        const fs::path override_path = config_home / "waytzar" / "themes" / fname;
        if (fs::is_regular_file(override_path, ec)) {
            ThemePalette custom;
            if (load_from_toml(override_path, custom)) {
                custom.id = "system-desktop";
                if (custom.name == "system" || custom.name == "desktop") {
                    custom.name = "System (Custom)";
                } else {
                    custom.name = "System (" + custom.name + ")";
                }
                if (detected_custom_out) *detected_custom_out = true;
                return custom;
            }
        }
    }

    // 2. Gather GTK settings.ini + GTK_THEME env + Portal hints
    GtkIniInfo gtk_ini;
    read_gtk_settings_ini(config_home / "gtk-3.0" / "settings.ini", gtk_ini);
    read_gtk_settings_ini(config_home / "gtk-4.0" / "settings.ini", gtk_ini);

    std::string gtk_theme_name = !portal_info.gtk_theme_name.empty()
                                     ? portal_info.gtk_theme_name
                                     : gtk_ini.theme_name;
    if (gtk_theme_name.empty()) {
        gtk_theme_name = extract_xfce_theme_name(config_home);
    }
    std::optional<bool> env_dark;
    if (const char* env_gtk = std::getenv("GTK_THEME"); env_gtk && *env_gtk) {
        std::string raw(env_gtk);
        const auto colon = raw.find(':');
        if (colon != std::string::npos) {
            const std::string variant = to_lower(raw.substr(colon + 1));
            if (variant == "dark") env_dark = true;
            else if (variant == "light") env_dark = false;
            raw = raw.substr(0, colon);
        }
        if (!raw.empty()) gtk_theme_name = raw;
    }

    bool prefer_dark = true;
    bool has_explicit_polarity = false;
    if (portal_info.color_scheme == xdg::ColorScheme::PreferDark) {
        prefer_dark = true;
        has_explicit_polarity = true;
    } else if (portal_info.color_scheme == xdg::ColorScheme::PreferLight) {
        prefer_dark = false;
        has_explicit_polarity = true;
    } else if (env_dark.has_value()) {
        prefer_dark = *env_dark;
        has_explicit_polarity = true;
    } else if (gtk_ini.prefer_dark.has_value()) {
        prefer_dark = *gtk_ini.prefer_dark;
        has_explicit_polarity = true;
    } else if (name_suggests_dark(gtk_theme_name) || name_suggests_dark(portal_info.kde_color_scheme)) {
        prefer_dark = true;
        has_explicit_polarity = true;
    } else if (name_suggests_light(gtk_theme_name) || name_suggests_light(portal_info.kde_color_scheme)) {
        prefer_dark = false;
        has_explicit_polarity = true;
    }

    // 3. Extract real desktop colors for ALL Linux desktop environments & Wayland compositors
    std::string desktop_low;
    for (const char* env_key : {"XDG_CURRENT_DESKTOP", "XDG_SESSION_DESKTOP", "DESKTOP_SESSION"}) {
        if (const char* val = std::getenv(env_key); val && *val) {
            if (!desktop_low.empty()) desktop_low.push_back(' ');
            desktop_low += to_lower(val);
        }
    }
    const bool is_kde = desktop_low.find("kde") != std::string::npos ||
                        desktop_low.find("plasma") != std::string::npos;
    const bool is_cosmic = desktop_low.find("cosmic") != std::string::npos;
    const bool is_xfce = desktop_low.find("xfce") != std::string::npos;
    const bool is_lxqt = desktop_low.find("lxqt") != std::string::npos;
    const bool is_modernwm = desktop_low.find("modernwm") != std::string::npos;
    const bool is_gtk_de = desktop_low.find("gnome") != std::string::npos ||
                           desktop_low.find("cinnamon") != std::string::npos ||
                           desktop_low.find("mate") != std::string::npos ||
                           desktop_low.find("budgie") != std::string::npos ||
                           desktop_low.find("pantheon") != std::string::npos ||
                           is_xfce;

    ExtractedColors ext;
    bool got_colors = false;
    if (is_kde) {
        got_colors = extract_kde_colors(config_home, ext);
        if (!got_colors) got_colors = extract_qtct_colors(config_home, ext);
        if (!got_colors) got_colors = extract_gtk_colors(config_home, gtk_theme_name, prefer_dark, ext);
        if (!got_colors) got_colors = extract_cosmic_colors(config_home, prefer_dark, ext);
        if (!got_colors) got_colors = extract_modernwm_colors(config_home, ext);
    } else if (is_cosmic) {
        got_colors = extract_cosmic_colors(config_home, prefer_dark, ext);
        if (!got_colors) got_colors = extract_gtk_colors(config_home, gtk_theme_name, prefer_dark, ext);
        if (!got_colors) got_colors = extract_kde_colors(config_home, ext);
        if (!got_colors) got_colors = extract_modernwm_colors(config_home, ext);
    } else if (is_lxqt) {
        got_colors = extract_lxqt_colors(config_home, ext);
        if (!got_colors) got_colors = extract_qtct_colors(config_home, ext);
        if (!got_colors) got_colors = extract_kde_colors(config_home, ext);
        if (!got_colors) got_colors = extract_gtk_colors(config_home, gtk_theme_name, prefer_dark, ext);
    } else if (is_gtk_de) {
        got_colors = extract_gtk_colors(config_home, gtk_theme_name, prefer_dark, ext);
        if (!got_colors) got_colors = extract_cosmic_colors(config_home, prefer_dark, ext);
        if (!got_colors) got_colors = extract_kde_colors(config_home, ext);
        if (!got_colors) got_colors = extract_qtct_colors(config_home, ext);
        if (!got_colors) got_colors = extract_modernwm_colors(config_home, ext);
    } else if (is_modernwm) {
        got_colors = extract_modernwm_colors(config_home, ext);
        if (!got_colors) got_colors = extract_gtk_colors(config_home, gtk_theme_name, prefer_dark, ext);
        if (!got_colors) got_colors = extract_kde_colors(config_home, ext);
        if (!got_colors) got_colors = extract_qtct_colors(config_home, ext);
    } else {
        // Standalone Wayland/wlroots compositors (Sway, Hyprland, River, Labwc, Niri, Wayfire, etc.):
        // Rank all installed desktop theme configs by most recent modification time so switching
        // themes in ANY tool (nwg-look, qt6ct, ModernWM, COSMIC, KDE, Pywal/Wallust/Matugen) wins live.
        struct RankedCandidate {
            fs::file_time_type mtime;
            ExtractedColors colors;
        };
        std::vector<RankedCandidate> candidates;

        auto push_if_valid = [&](ExtractedColors c, fs::file_time_type t) {
            candidates.push_back({t, std::move(c)});
        };

        if (ExtractedColors c; extract_modernwm_colors(config_home, c)) {
            push_if_valid(std::move(c), latest_existing_mtime({
                config_home / "modernwm" / "modernwm.config",
                config_home / "modernwm" / "modernwm.conf",
                config_home / "modernwm" / "modernwm.toml",
                config_home / "modernwm" / "config.toml",
                config_home / "modernwm" / "config",
            }));
        }
        if (ExtractedColors c; extract_gtk_colors(config_home, gtk_theme_name, prefer_dark, c)) {
            push_if_valid(std::move(c), latest_existing_mtime({
                config_home / "gtk-4.0" / "gtk.css",
                config_home / "gtk-4.0" / "colors.css",
                config_home / "gtk-4.0" / "settings.ini",
                config_home / "gtk-3.0" / "gtk.css",
                config_home / "gtk-3.0" / "colors.css",
                config_home / "gtk-3.0" / "settings.ini",
                config_home / "xfce4" / "xfconf" / "xfce-perchannel-xml" / "xsettings.xml",
            }));
        }
        if (ExtractedColors c; extract_cosmic_colors(config_home, prefer_dark, c)) {
            push_if_valid(std::move(c), latest_existing_mtime({
                config_home / "cosmic" / "com.system76.CosmicTheme.Mode" / "v1" / "is_dark",
                config_home / "cosmic" / "com.system76.CosmicTheme.Dark" / "v1" / "palette",
                config_home / "cosmic" / "com.system76.CosmicTheme.Light" / "v1" / "palette",
            }));
        }
        if (ExtractedColors c; extract_kde_colors(config_home, c)) {
            push_if_valid(std::move(c), latest_existing_mtime({config_home / "kdeglobals"}));
        }
        if (ExtractedColors c; extract_qtct_colors(config_home, c)) {
            push_if_valid(std::move(c), latest_existing_mtime({
                config_home / "qt6ct" / "qt6ct.conf",
                config_home / "qt5ct" / "qt5ct.conf",
            }));
        }
        if (ExtractedColors c; extract_lxqt_colors(config_home, c)) {
            push_if_valid(std::move(c), latest_existing_mtime({config_home / "lxqt" / "lxqt.conf"}));
        }
        if (ExtractedColors c; extract_pywal_colors(config_home, cache_home, c)) {
            push_if_valid(std::move(c), latest_existing_mtime({
                cache_home / "wal" / "colors.json",
                cache_home / "wallust" / "colors.json",
                config_home / "wallust" / "colors.json",
                cache_home / "matugen" / "colors.json",
                config_home / "matugen" / "colors.json",
            }));
        }

        if (!candidates.empty()) {
            auto best = std::max_element(
                candidates.begin(), candidates.end(),
                [](const RankedCandidate& a, const RankedCandidate& b) { return a.mtime < b.mtime; });
            ext = std::move(best->colors);
            got_colors = true;
        }
    }
    if (!got_colors) {
        got_colors = extract_pywal_colors(config_home, cache_home, ext);
    }

    // Seed baseline palette from dark/light or well-known named preset
    ThemePalette result = prefer_dark ? builtin_dark() : builtin_light();
    const std::string combined_name = to_lower(gtk_theme_name + " " + portal_info.kde_color_scheme);
    if (!got_colors) {
        if (combined_name.find("catppuccin") != std::string::npos && prefer_dark) {
            result = builtin_catppuccin_mocha();
            ext.source_name = "Catppuccin";
        } else if (combined_name.find("nord") != std::string::npos && prefer_dark) {
            result = builtin_nord_frost();
            ext.source_name = "Nord";
        }
    }

    // Apply extracted desktop palette
    if (got_colors) {
        build_harmonious_palette(result, ext, portal_info.high_contrast);
        if (detected_custom_out) *detected_custom_out = true;
    } else if (portal_info.high_contrast) {
        result.border = mix_color(result.surface_bg, result.text_primary, 0.34f);
        result.border_subtle = mix_color(result.surface_bg, result.border, 0.80f);
        result.text_secondary = mix_color(result.text_primary, result.surface_bg, 0.20f);
    }

    // Apply XDG Desktop Portal accent-color (unless user wrote an explicit custom CSS accent override)
    if (!ext.from_user_override || !ext.accent.has_value()) {
        if (portal_info.accent_color.has_value()) {
            result.accent = {
                clamp01(portal_info.accent_color->r),
                clamp01(portal_info.accent_color->g),
                clamp01(portal_info.accent_color->b),
                1.0f,
            };
            derive_accent_tokens(result);
            if (detected_custom_out) *detected_custom_out = true;
        } else if (!portal_info.portal_accent_name.empty()) {
            if (const auto named = gnome_named_accent(portal_info.portal_accent_name)) {
                result.accent = *named;
                derive_accent_tokens(result);
                if (detected_custom_out) *detected_custom_out = true;
            }
        }
    }

    // Final id & friendly display name
    result.id = "system-desktop";
    if (!ext.source_name.empty()) {
        std::string label = ext.source_name;
        if (label.size() > 22) label = label.substr(0, 21) + "...";
        result.name = "System (" + label + ")";
    } else if (has_explicit_polarity) {
        result.name = result.is_dark ? "System (Dark)" : "System (Light)";
    } else {
        result.name = "System (Desktop)";
    }
    return result;
}

bool ThemeEngine::apply_desktop_theme(const xdg::DesktopThemeInfo& portal_info,
                                      const fs::path& config_home,
                                      const fs::path& cache_home) {
    ThemePalette resolved = resolve_desktop_theme(portal_info, config_home, cache_home);
    const bool changed_sys = !palette_eq(system_palette_, resolved);
    system_palette_ = resolved;

    if (!themes_.empty() && themes_[0].id == "system-desktop") {
        themes_[0] = system_palette_;
    } else {
        themes_.insert(themes_.begin(), system_palette_);
    }

    if (following_system_) {
        const bool changed_active = !palette_eq(active_, system_palette_);
        active_ = system_palette_;
        return changed_sys || changed_active;
    }
    return false;
}

void ThemeEngine::set_active(ThemePalette palette) {
    following_system_ = (palette.id == "system-desktop");
    active_ = std::move(palette);
}

void ThemeEngine::set_follow_system(bool follow) {
    following_system_ = follow;
    if (follow) {
        active_ = system_palette_;
    }
}

bool ThemeEngine::load_from_toml(const fs::path& file_path, ThemePalette& out) const {
    std::ifstream in(file_path);
    if (!in.is_open()) return false;
    out = builtin_dark();
    out.id = file_path.stem().string();
    out.name = out.id;

    bool has_opacity = false;
    bool custom_accent = false;
    bool custom_accent_soft = false;
    bool custom_selection = false;
    bool custom_selected_border = false;
    bool mode_light = false;

    std::string line;
    while (std::getline(in, line)) {
        const auto eq = line.find('=');
        if (eq == std::string::npos || line.empty() || line[0] == '#') continue;
        auto trim = [](std::string s) {
            const auto a = s.find_first_not_of(" \t\"");
            const auto b = s.find_last_not_of(" \t\"\r");
            return (a == std::string::npos) ? "" : s.substr(a, b - a + 1);
        };
        const std::string k = trim(line.substr(0, eq));
        const std::string v = trim(line.substr(eq + 1));

        if (k == "name") out.name = v;
        else if (k == "mode") {
            mode_light = (to_lower(v) == "light");
            if (mode_light) {
                const std::string id_save = out.id;
                const std::string name_save = out.name;
                out = builtin_light();
                out.id = id_save;
                out.name = name_save;
            }
            out.is_dark = !mode_light;
        } else if (k == "window_bg") out.window_bg = parse_hex_color(v, out.window_opacity);
        else if (k == "surface_bg") out.surface_bg = parse_hex_color(v);
        else if (k == "sidebar_bg") out.sidebar_bg = parse_hex_color(v);
        else if (k == "toolbar_bg") out.toolbar_bg = parse_hex_color(v);
        else if (k == "elevated_bg") out.elevated_bg = parse_hex_color(v);
        else if (k == "border") out.border = parse_hex_color(v);
        else if (k == "border_subtle") out.border_subtle = parse_hex_color(v);
        else if (k == "text_primary") out.text_primary = parse_hex_color(v);
        else if (k == "text_secondary") out.text_secondary = parse_hex_color(v);
        else if (k == "text_muted") out.text_muted = parse_hex_color(v);
        else if (k == "accent") {
            out.accent = parse_hex_color(v);
            custom_accent = true;
        } else if (k == "accent_soft") {
            out.accent_soft = parse_hex_color(v);
            custom_accent_soft = true;
        } else if (k == "selection") {
            out.selection = parse_hex_color(v);
            custom_selection = true;
        } else if (k == "selected_border") {
            out.selected_border = parse_hex_color(v);
            custom_selected_border = true;
        } else if (k == "hover") out.hover = parse_hex_color(v);
        else if (k == "folder_tint") out.folder_tint = parse_hex_color(v);
        else if (k == "danger") out.danger = parse_hex_color(v);
        else if (k == "success") out.success = parse_hex_color(v);
        else if (k == "warning") out.warning = parse_hex_color(v);
        else if (k == "corner_radius") {
            if (auto fv = parse_float_safe(v)) out.corner_radius = *fv;
        } else if (k == "row_height") {
            if (auto fv = parse_float_safe(v)) out.row_height = std::clamp(*fv, 22.0f, 52.0f);
        } else if (k == "window_opacity") {
            if (auto fv = parse_float_safe(v)) {
                out.window_opacity = clamp01(*fv);
                has_opacity = true;
            }
        }
    }

    if (custom_accent) {
        if (!custom_accent_soft) out.accent_soft = with_alpha(out.accent, out.is_dark ? 0.16f : 0.12f);
        if (!custom_selection) out.selection = with_alpha(out.accent, out.is_dark ? 0.22f : 0.15f);
        if (!custom_selected_border) out.selected_border = with_alpha(out.accent, out.is_dark ? 0.55f : 0.45f);
    }
    if (has_opacity) {
        out.window_bg.a = out.window_opacity;
    }
    return true;
}

void ThemeEngine::scan_user_themes(const fs::path& themes_dir) {
    (void)reload_user_themes(themes_dir);
}

bool ThemeEngine::reload_user_themes(const fs::path& themes_dir) {
    std::error_code ec;
    if (!fs::exists(themes_dir, ec)) return false;
    bool active_changed = false;
    for (const auto& entry : fs::directory_iterator(themes_dir, ec)) {
        if (entry.path().extension() != ".toml") continue;
        const std::string stem = entry.path().stem().string();
        if (stem == "system" || stem == "desktop") continue;
        ThemePalette custom;
        if (load_from_toml(entry.path(), custom)) {
            bool replaced = false;
            for (auto& existing : themes_) {
                if (existing.id == custom.id) {
                    existing = custom;
                    replaced = true;
                    break;
                }
            }
            if (!replaced) {
                themes_.push_back(custom);
            }
            if (!following_system_ && active_.id == custom.id && !palette_eq(active_, custom)) {
                active_ = custom;
                active_changed = true;
            }
        }
    }
    return active_changed;
}

}  // namespace waytzar::theme

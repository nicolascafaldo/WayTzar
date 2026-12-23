#pragma once

#include "waytzar/renderer.hpp"
#include "waytzar/xdg.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace waytzar::theme {

struct ThemePalette {
    std::string id;
    std::string name;
    bool is_dark{true};

    render::Color window_bg;
    render::Color surface_bg;
    render::Color sidebar_bg;
    render::Color toolbar_bg;
    render::Color elevated_bg;
    render::Color border;
    render::Color border_subtle;
    render::Color text_primary;
    render::Color text_secondary;
    render::Color text_muted;
    render::Color accent;
    render::Color accent_soft;
    render::Color selection;
    render::Color selected_border;
    render::Color hover;
    render::Color folder_tint;
    render::Color danger;
    render::Color success;
    render::Color warning;

    float corner_radius{6.0f};
    float window_opacity{1.0f};
    float row_height{30.0f};
};

class ThemeEngine {
public:
    ThemeEngine();

    static ThemePalette builtin_dark();
    static ThemePalette builtin_light();
    static ThemePalette builtin_nord_frost();
    static ThemePalette builtin_catppuccin_mocha();

    ThemePalette resolve_desktop_theme(const xdg::DesktopThemeInfo& portal_info,
                                       const std::filesystem::path& config_home,
                                       const std::filesystem::path& cache_home,
                                       bool* detected_custom_out = nullptr) const;
    bool apply_desktop_theme(const xdg::DesktopThemeInfo& portal_info,
                             const std::filesystem::path& config_home,
                             const std::filesystem::path& cache_home);

    bool load_from_toml(const std::filesystem::path& file_path, ThemePalette& out) const;
    void scan_user_themes(const std::filesystem::path& themes_dir);
    bool reload_user_themes(const std::filesystem::path& themes_dir);

    const ThemePalette& active() const { return active_; }
    void set_active(ThemePalette palette);
    bool following_system() const { return following_system_; }
    void set_follow_system(bool follow);
    const ThemePalette& system_palette() const { return system_palette_; }
    const std::vector<ThemePalette>& available() const { return themes_; }

private:
    ThemePalette active_;
    ThemePalette system_palette_;
    bool following_system_{true};
    std::vector<ThemePalette> themes_;
};

}  // namespace waytzar::theme

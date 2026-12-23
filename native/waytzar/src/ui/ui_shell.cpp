#include "waytzar/ui_shell.hpp"

#include <pty.h>
#include <sys/stat.h>
#include <unistd.h>
#include <xkbcommon/xkbcommon-keysyms.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <unordered_set>
#include <utility>

namespace waytzar::ui {

namespace {

constexpr float kCommandBarH = 42.0f;
constexpr float kBreadcrumbH = 40.0f;
constexpr float kStatusBarH = 28.0f;
constexpr float kColHeaderH = 30.0f;
constexpr float kTrashBannerH = 40.0f;
constexpr float kScrollbarW = 6.0f;
constexpr float kMenuItemH = 28.0f;
constexpr float kMenuSepH = 9.0f;
constexpr float kMenuPadY = 5.0f;
constexpr uint64_t kDoubleClickMs = 420;
constexpr float kPi = 3.14159265358979323846f;

uint64_t now_ms() {
    using namespace std::chrono;
    return static_cast<uint64_t>(
        duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}

render::Color with_alpha(render::Color c, float a) {
    c.a = std::clamp(a, 0.0f, 1.0f);
    return c;
}

render::Color shade_color(render::Color c, float factor) {
    return {
        std::clamp(c.r * factor, 0.0f, 1.0f),
        std::clamp(c.g * factor, 0.0f, 1.0f),
        std::clamp(c.b * factor, 0.0f, 1.0f),
        c.a,
    };
}

render::Color mix_color(render::Color a, render::Color b, float t) {
    const float k = std::clamp(t, 0.0f, 1.0f);
    return {
        a.r + (b.r - a.r) * k,
        a.g + (b.g - a.g) * k,
        a.b + (b.b - a.b) * k,
        a.a + (b.a - a.a) * k,
    };
}

std::string format_size(uint64_t bytes) {
    char buf[48];
    if (bytes < 1024) {
        std::snprintf(buf, sizeof(buf), "%llu B", static_cast<unsigned long long>(bytes));
    } else if (bytes < 1024ULL * 1024ULL) {
        std::snprintf(buf, sizeof(buf), "%.1f KB", static_cast<double>(bytes) / 1024.0);
    } else if (bytes < 1024ULL * 1024ULL * 1024ULL) {
        std::snprintf(buf, sizeof(buf), "%.1f MB", static_cast<double>(bytes) / (1024.0 * 1024.0));
    } else {
        std::snprintf(buf, sizeof(buf), "%.1f GB", static_cast<double>(bytes) / (1024.0 * 1024.0 * 1024.0));
    }
    return buf;
}

std::string format_drive_gb(uint64_t bytes) {
    const double gb = static_cast<double>(bytes) / (1024.0 * 1024.0 * 1024.0);
    char buf[32];
    if (gb >= 1000.0) {
        std::snprintf(buf, sizeof(buf), "%.1fT", gb / 1000.0);
    } else {
        std::snprintf(buf, sizeof(buf), "%.0fG", std::round(gb));
    }
    return buf;
}

std::string format_mtime(int64_t epoch) {
    if (epoch <= 0) return "—";
    std::time_t tt = static_cast<std::time_t>(epoch);
    std::tm tm_val{};
    localtime_r(&tt, &tm_val);
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d %02d:%02d",
                  tm_val.tm_year + 1900, tm_val.tm_mon + 1, tm_val.tm_mday,
                  tm_val.tm_hour, tm_val.tm_min);
    return buf;
}

std::string lowercase_str(std::string_view s) {
    std::string out(s);
    for (char& c : out) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return out;
}

std::string lowercase_ext(const std::filesystem::path& p) {
    return lowercase_str(p.extension().string());
}

std::string friendly_type(const fs_core::FileEntry& e) {
    if (e.is_dir) return "Folder";
    if (e.is_symlink) return "Symlink";
    const std::string ext = lowercase_ext(e.full_path);
    if (ext == ".cpp" || ext == ".cc" || ext == ".cxx") return "C++ Source";
    if (ext == ".hpp" || ext == ".h") return "C++ Header";
    if (ext == ".c") return "C Source";
    if (ext == ".rs") return "Rust Source";
    if (ext == ".py") return "Python Script";
    if (ext == ".ts" || ext == ".tsx") return "TypeScript";
    if (ext == ".js" || ext == ".jsx") return "JavaScript";
    if (ext == ".sh" || ext == ".bash" || ext == ".zsh") return "Shell Script";
    if (ext == ".json") return "JSON";
    if (ext == ".toml" || ext == ".yaml" || ext == ".yml" || ext == ".ini" || ext == ".conf") return "Config";
    if (ext == ".md" || ext == ".txt") return "Text Document";
    if (ext == ".pdf") return "PDF Document";
    if (ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".webp" || ext == ".svg") return "Image";
    if (ext == ".mp3" || ext == ".flac" || ext == ".ogg" || ext == ".wav") return "Audio";
    if (ext == ".mp4" || ext == ".mkv" || ext == ".webm" || ext == ".mov") return "Video";
    if (ext == ".zip" || ext == ".tar" || ext == ".gz" || ext == ".xz" || ext == ".zst" || ext == ".rpm") return "Archive";
    if ((e.posix_mode & 0111u) != 0) return "Executable";
    return "File";
}

int icase_compare(std::string_view a, std::string_view b) {
    const size_t n = std::min(a.size(), b.size());
    for (size_t i = 0; i < n; ++i) {
        const unsigned char ca = static_cast<unsigned char>(std::tolower(static_cast<unsigned char>(a[i])));
        const unsigned char cb = static_cast<unsigned char>(std::tolower(static_cast<unsigned char>(b[i])));
        if (ca != cb) return ca < cb ? -1 : 1;
    }
    if (a.size() == b.size()) return 0;
    return a.size() < b.size() ? -1 : 1;
}

// ---------- Modern Duotone & Filled-Geometry Vector Icons ----------

enum class IconKind {
    ArrowLeft, ArrowRight, ArrowUp, Refresh, Search, Close, Plus, Minus,
    FolderPlus, FilePlus, Scissors, Copy, Clipboard, Trash, Undo, Restore,
    ViewDetails, ViewIcons, ViewCompact, ViewTiles,
    Eye, EyeOff, Split, Terminal, Inspector,
    Home, Monitor, Document, Download, Image, Music, Video, HardDrive,
    ChevronRight, ChevronUp, ChevronDown, Sun, Moon, Palette, FolderTree,
    Sort, Sliders, DotsVertical, Check,
};

void draw_arc_polyline(render::Renderer& r, float cx, float cy, float radius,
                       float start_deg, float end_deg, int steps, float thickness, render::Color c) {
    for (int i = 0; i < steps; ++i) {
        const float t0 = static_cast<float>(i) / static_cast<float>(steps);
        const float t1 = static_cast<float>(i + 1) / static_cast<float>(steps);
        const float a0 = (start_deg + (end_deg - start_deg) * t0) * (kPi / 180.0f);
        const float a1 = (start_deg + (end_deg - start_deg) * t1) * (kPi / 180.0f);
        r.draw_line(cx + std::cos(a0) * radius, cy + std::sin(a0) * radius,
                    cx + std::cos(a1) * radius, cy + std::sin(a1) * radius, thickness, c);
    }
}

void draw_eye_almond(render::Renderer& r, float cx, float cy, float rx, float ry,
                     float thickness, render::Color c) {
    constexpr int kSteps = 12;
    for (int i = 0; i < kSteps; ++i) {
        const float t0 = -1.0f + 2.0f * (static_cast<float>(i) / static_cast<float>(kSteps));
        const float t1 = -1.0f + 2.0f * (static_cast<float>(i + 1) / static_cast<float>(kSteps));
        const float x0 = cx + t0 * rx;
        const float x1 = cx + t1 * rx;
        const float y0 = std::cos(t0 * kPi * 0.5f) * ry;
        const float y1 = std::cos(t1 * kPi * 0.5f) * ry;
        r.draw_line(x0, cy - y0, x1, cy - y1, thickness, c);
        r.draw_line(x0, cy + y0, x1, cy + y1, thickness, c);
    }
}

void draw_vector_icon(render::Renderer& r, IconKind kind, float cx, float cy, float s, render::Color c) {
    const float w = std::max(1.45f, s * 0.108f);
    const float h = s * 0.5f;
    const render::Color fill_soft = with_alpha(c, c.a * 0.18f);
    const render::Color fill_mid = with_alpha(c, c.a * 0.34f);
    const render::Color stroke_dim = with_alpha(c, c.a * 0.68f);

    switch (kind) {
        case IconKind::ArrowLeft:
            r.draw_line(cx + h * 0.68f, cy, cx - h * 0.54f, cy, w, c);
            r.draw_line(cx - h * 0.04f, cy - h * 0.54f, cx - h * 0.60f, cy, w, c);
            r.draw_line(cx - h * 0.04f, cy + h * 0.54f, cx - h * 0.60f, cy, w, c);
            break;

        case IconKind::ArrowRight:
            r.draw_line(cx - h * 0.68f, cy, cx + h * 0.54f, cy, w, c);
            r.draw_line(cx + h * 0.04f, cy - h * 0.54f, cx + h * 0.60f, cy, w, c);
            r.draw_line(cx + h * 0.04f, cy + h * 0.54f, cx + h * 0.60f, cy, w, c);
            break;

        case IconKind::ArrowUp:
            r.draw_line(cx, cy + h * 0.68f, cx, cy - h * 0.54f, w, c);
            r.draw_line(cx - h * 0.54f, cy - h * 0.04f, cx, cy - h * 0.60f, w, c);
            r.draw_line(cx + h * 0.54f, cy - h * 0.04f, cx, cy - h * 0.60f, w, c);
            break;

        case IconKind::Refresh: {
            const float rad = h * 0.64f;
            draw_arc_polyline(r, cx, cy, rad, 36.0f, 318.0f, 16, w, c);
            const float ax = cx + std::cos(-42.0f * kPi / 180.0f) * rad;
            const float ay = cy + std::sin(-42.0f * kPi / 180.0f) * rad;
            r.draw_triangle(ax + h * 0.14f, ay + h * 0.16f,
                            ax + h * 0.20f, ay - h * 0.36f,
                            ax - h * 0.34f, ay + h * 0.06f, c);
            break;
        }

        case IconKind::Restore: {
            const float rad = h * 0.62f;
            draw_arc_polyline(r, cx, cy, rad, -142.0f, 146.0f, 16, w, c);
            const float ax = cx + std::cos(-142.0f * kPi / 180.0f) * rad;
            const float ay = cy + std::sin(-142.0f * kPi / 180.0f) * rad;
            r.draw_triangle(ax - h * 0.12f, ay + h * 0.14f,
                            ax + h * 0.36f, ay + h * 0.04f,
                            ax - h * 0.08f, ay - h * 0.38f, c);
            break;
        }

        case IconKind::Search:
            r.draw_circle(cx - h * 0.16f, cy - h * 0.16f, h * 0.52f, fill_soft, c, w);
            r.draw_line(cx + h * 0.24f, cy + h * 0.24f, cx + h * 0.74f, cy + h * 0.74f, w + 0.45f, c);
            break;

        case IconKind::Close:
            r.draw_line(cx - h * 0.48f, cy - h * 0.48f, cx + h * 0.48f, cy + h * 0.48f, w, c);
            r.draw_line(cx + h * 0.48f, cy - h * 0.48f, cx - h * 0.48f, cy + h * 0.48f, w, c);
            break;

        case IconKind::Plus:
            r.draw_line(cx - h * 0.56f, cy, cx + h * 0.56f, cy, w + 0.15f, c);
            r.draw_line(cx, cy - h * 0.56f, cx, cy + h * 0.56f, w + 0.15f, c);
            break;

        case IconKind::Minus:
            r.draw_line(cx - h * 0.56f, cy, cx + h * 0.56f, cy, w + 0.15f, c);
            break;

        case IconKind::ChevronRight:
            r.draw_line(cx - h * 0.22f, cy - h * 0.46f, cx + h * 0.26f, cy, w, c);
            r.draw_line(cx + h * 0.26f, cy, cx - h * 0.22f, cy + h * 0.46f, w, c);
            break;

        case IconKind::ChevronUp:
            r.draw_line(cx - h * 0.46f, cy + h * 0.20f, cx, cy - h * 0.26f, w, c);
            r.draw_line(cx, cy - h * 0.26f, cx + h * 0.46f, cy + h * 0.20f, w, c);
            break;

        case IconKind::ChevronDown:
            r.draw_line(cx - h * 0.46f, cy - h * 0.20f, cx, cy + h * 0.26f, w, c);
            r.draw_line(cx, cy + h * 0.26f, cx + h * 0.46f, cy - h * 0.20f, w, c);
            break;

        case IconKind::FolderPlus: {
            const float x0 = cx - h * 0.84f;
            const float y0 = cy - h * 0.68f;
            r.draw_rect({x0, y0, s * 0.34f, s * 0.22f}, fill_mid, 1.8f);
            r.draw_triangle(x0 + s * 0.30f, y0 + 0.5f,
                            x0 + s * 0.44f, y0 + s * 0.22f,
                            x0 + s * 0.30f, y0 + s * 0.22f, fill_mid);
            r.draw_rect({x0, y0 + s * 0.16f, s * 0.84f, s * 0.56f}, fill_soft, 2.6f, c, w);
            r.draw_line(cx - h * 0.26f, cy + h * 0.16f, cx + h * 0.26f, cy + h * 0.16f, w, c);
            r.draw_line(cx, cy - h * 0.10f, cx, cy + h * 0.42f, w, c);
            break;
        }

        case IconKind::FilePlus: {
            const float fw = s * 0.62f;
            const float fh = s * 0.78f;
            const float x0 = cx - fw * 0.5f;
            const float y0 = cy - fh * 0.5f;
            const float fold = s * 0.20f;
            r.draw_rect({x0, y0, fw, fh}, fill_soft, 2.2f, c, w);
            r.draw_triangle(x0 + fw - fold, y0, x0 + fw, y0 + fold, x0 + fw - fold, y0 + fold, fill_mid);
            r.draw_line(cx - h * 0.24f, cy + h * 0.18f, cx + h * 0.24f, cy + h * 0.18f, w, c);
            r.draw_line(cx, cy - h * 0.06f, cx, cy + h * 0.42f, w, c);
            break;
        }

        case IconKind::Scissors:
            r.draw_circle(cx - h * 0.46f, cy - h * 0.42f, h * 0.28f, fill_soft, c, w);
            r.draw_circle(cx - h * 0.46f, cy + h * 0.42f, h * 0.28f, fill_soft, c, w);
            r.draw_line(cx - h * 0.18f, cy - h * 0.28f, cx + h * 0.72f, cy + h * 0.46f, w, c);
            r.draw_line(cx - h * 0.18f, cy + h * 0.28f, cx + h * 0.72f, cy - h * 0.46f, w, c);
            r.draw_circle(cx + h * 0.14f, cy, h * 0.11f, c);
            break;

        case IconKind::Copy:
            r.draw_rect({cx - h * 0.70f, cy - h * 0.76f, s * 0.52f, s * 0.62f}, {0, 0, 0, 0}, 2.4f, stroke_dim, w * 0.9f);
            r.draw_rect({cx - h * 0.22f, cy - h * 0.34f, s * 0.56f, s * 0.66f}, fill_soft, 2.4f, c, w);
            r.draw_line(cx + h * 0.04f, cy + h * 0.10f, cx + h * 0.58f, cy + h * 0.10f, w * 0.85f, c);
            r.draw_line(cx + h * 0.04f, cy + h * 0.44f, cx + h * 0.42f, cy + h * 0.44f, w * 0.85f, stroke_dim);
            break;

        case IconKind::Clipboard:
            r.draw_rect({cx - h * 0.62f, cy - h * 0.52f, s * 0.62f, s * 0.70f}, fill_soft, 2.6f, c, w);
            r.draw_rect({cx - h * 0.30f, cy - h * 0.82f, s * 0.30f, s * 0.22f}, c, 2.0f);
            r.draw_line(cx - h * 0.32f, cy + h * 0.04f, cx + h * 0.32f, cy + h * 0.04f, w * 0.85f, c);
            r.draw_line(cx - h * 0.32f, cy + h * 0.38f, cx + h * 0.18f, cy + h * 0.38f, w * 0.85f, stroke_dim);
            break;

        case IconKind::Trash: {
            // Sleek modern rounded-lid bin with subtle tapered fill & clean vertical ribs
            r.draw_rect({cx - h * 0.26f, cy - h * 0.84f, s * 0.26f, s * 0.16f}, {0, 0, 0, 0}, 1.8f, c, w * 0.9f);
            r.draw_rect({cx - h * 0.78f, cy - h * 0.58f, s * 0.78f, std::max(1.8f, s * 0.11f)}, c, 1.2f);
            r.draw_rect({cx - h * 0.54f, cy - h * 0.44f, s * 0.54f, s * 0.64f}, fill_soft, 2.6f, c, w);
            r.draw_line(cx - h * 0.18f, cy - h * 0.14f, cx - h * 0.18f, cy + h * 0.52f, w * 0.85f, stroke_dim);
            r.draw_line(cx + h * 0.18f, cy - h * 0.14f, cx + h * 0.18f, cy + h * 0.52f, w * 0.85f, stroke_dim);
            break;
        }

        case IconKind::Undo:
            r.draw_line(cx - h * 0.50f, cy - h * 0.26f, cx + h * 0.22f, cy - h * 0.26f, w, c);
            draw_arc_polyline(r, cx + h * 0.22f, cy + h * 0.16f, h * 0.42f, -90.0f, 90.0f, 12, w, c);
            r.draw_line(cx - h * 0.28f, cy + h * 0.58f, cx + h * 0.22f, cy + h * 0.58f, w, c);
            r.draw_triangle(cx - h * 0.76f, cy - h * 0.26f,
                            cx - h * 0.28f, cy - h * 0.64f,
                            cx - h * 0.28f, cy + h * 0.12f, c);
            break;

        case IconKind::ViewDetails:
            for (int row = -1; row <= 1; ++row) {
                const float ry = cy + static_cast<float>(row) * h * 0.48f;
                r.draw_circle(cx - h * 0.62f, ry, std::max(1.25f, h * 0.15f), c);
                r.draw_rect({cx - h * 0.30f, ry - w * 0.5f, h * 1.04f, w}, c, w * 0.5f);
            }
            break;

        case IconKind::ViewIcons:
            r.draw_rect({cx - h * 0.72f, cy - h * 0.72f, h * 0.58f, h * 0.58f}, fill_soft, 2.4f, c, w * 0.9f);
            r.draw_rect({cx + h * 0.14f, cy - h * 0.72f, h * 0.58f, h * 0.58f}, fill_soft, 2.4f, c, w * 0.9f);
            r.draw_rect({cx - h * 0.72f, cy + h * 0.14f, h * 0.58f, h * 0.58f}, fill_soft, 2.4f, c, w * 0.9f);
            r.draw_rect({cx + h * 0.14f, cy + h * 0.14f, h * 0.58f, h * 0.58f}, fill_soft, 2.4f, c, w * 0.9f);
            break;

        case IconKind::ViewCompact:
            for (int row = -1; row <= 1; ++row) {
                const float ry = cy + static_cast<float>(row) * h * 0.48f;
                r.draw_circle(cx - h * 0.68f, ry, std::max(1.1f, h * 0.12f), c);
                r.draw_rect({cx - h * 0.44f, ry - w * 0.45f, h * 0.36f, w * 0.9f}, c, w * 0.45f);
                r.draw_circle(cx + h * 0.14f, ry, std::max(1.1f, h * 0.12f), c);
                r.draw_rect({cx + h * 0.38f, ry - w * 0.45f, h * 0.36f, w * 0.9f}, c, w * 0.45f);
            }
            break;

        case IconKind::ViewTiles:
            r.draw_rect({cx - h * 0.74f, cy - h * 0.66f, h * 0.54f, h * 0.54f}, fill_mid, 2.0f, c, w * 0.85f);
            r.draw_rect({cx - h * 0.04f, cy - h * 0.56f, h * 0.78f, w}, c, w * 0.5f);
            r.draw_rect({cx - h * 0.04f, cy - h * 0.28f, h * 0.52f, w * 0.85f}, stroke_dim, w * 0.4f);
            r.draw_rect({cx - h * 0.74f, cy + h * 0.12f, h * 0.54f, h * 0.54f}, fill_mid, 2.0f, c, w * 0.85f);
            r.draw_rect({cx - h * 0.04f, cy + h * 0.22f, h * 0.78f, w}, c, w * 0.5f);
            r.draw_rect({cx - h * 0.04f, cy + h * 0.50f, h * 0.52f, w * 0.85f}, stroke_dim, w * 0.4f);
            break;

        case IconKind::Eye:
            draw_eye_almond(r, cx, cy, h * 0.82f, h * 0.50f, w, c);
            r.draw_circle(cx, cy, h * 0.30f, fill_mid, c, w * 0.9f);
            r.draw_circle(cx, cy, h * 0.13f, c);
            break;

        case IconKind::EyeOff:
            draw_eye_almond(r, cx, cy, h * 0.82f, h * 0.48f, w * 0.9f, stroke_dim);
            r.draw_circle(cx, cy, h * 0.20f, fill_mid);
            r.draw_line(cx - h * 0.70f, cy - h * 0.68f, cx + h * 0.70f, cy + h * 0.68f, w + 0.25f, c);
            break;

        case IconKind::Split:
            r.draw_rect({cx - h * 0.80f, cy - h * 0.64f, s * 0.40f, s * 0.64f}, fill_soft, 2.6f);
            r.draw_rect({cx - h * 0.80f, cy - h * 0.64f, s * 0.80f, s * 0.64f}, {0, 0, 0, 0}, 2.6f, c, w);
            r.draw_line(cx, cy - h * 0.60f, cx, cy + h * 0.60f, w, c);
            break;

        case IconKind::Terminal:
            r.draw_rect({cx - h * 0.82f, cy - h * 0.64f, s * 0.82f, s * 0.64f}, fill_soft, 2.8f, c, w);
            r.draw_line(cx - h * 0.46f, cy - h * 0.24f, cx - h * 0.12f, cy + h * 0.04f, w, c);
            r.draw_line(cx - h * 0.12f, cy + h * 0.04f, cx - h * 0.46f, cy + h * 0.32f, w, c);
            r.draw_rect({cx + h * 0.04f, cy + h * 0.24f, h * 0.46f, w}, c, w * 0.5f);
            break;

        case IconKind::Inspector:
            r.draw_rect({cx + h * 0.16f, cy - h * 0.64f, s * 0.32f, s * 0.64f}, fill_soft, 2.2f);
            r.draw_rect({cx - h * 0.80f, cy - h * 0.64f, s * 0.80f, s * 0.64f}, {0, 0, 0, 0}, 2.6f, c, w);
            r.draw_line(cx + h * 0.16f, cy - h * 0.60f, cx + h * 0.16f, cy + h * 0.60f, w, c);
            r.draw_circle(cx + h * 0.46f, cy - h * 0.26f, std::max(1.1f, h * 0.11f), c);
            r.draw_line(cx + h * 0.32f, cy + h * 0.14f, cx + h * 0.60f, cy + h * 0.14f, w * 0.85f, c);
            break;

        case IconKind::Home: {
            // Sleek modern filled-roof house silhouette with rounded doorway
            r.draw_triangle(cx, cy - h * 0.82f,
                            cx - h * 0.86f, cy - h * 0.06f,
                            cx + h * 0.86f, cy - h * 0.06f, fill_mid);
            r.draw_line(cx - h * 0.82f, cy - h * 0.06f, cx, cy - h * 0.78f, w + 0.15f, c);
            r.draw_line(cx, cy - h * 0.78f, cx + h * 0.82f, cy - h * 0.06f, w + 0.15f, c);
            r.draw_rect({cx - h * 0.56f, cy - h * 0.10f, s * 0.56f, s * 0.42f}, fill_soft, 2.2f, c, w);
            r.draw_rect({cx - h * 0.18f, cy + h * 0.22f, s * 0.18f, s * 0.26f}, c, 1.5f);
            break;
        }

        case IconKind::Monitor:
            r.draw_rect({cx - h * 0.82f, cy - h * 0.68f, s * 0.82f, s * 0.52f}, fill_soft, 2.8f, c, w);
            r.draw_rect({cx - h * 0.14f, cy + h * 0.34f, s * 0.14f, s * 0.20f}, c, 1.0f);
            r.draw_rect({cx - h * 0.46f, cy + h * 0.64f, s * 0.46f, w}, c, w * 0.5f);
            break;

        case IconKind::Document: {
            const float fw = s * 0.62f;
            const float fh = s * 0.78f;
            const float x0 = cx - fw * 0.5f;
            const float y0 = cy - fh * 0.5f;
            const float fold = s * 0.22f;
            r.draw_rect({x0, y0, fw, fh}, fill_soft, 2.4f, c, w);
            r.draw_triangle(x0 + fw - fold, y0, x0 + fw, y0 + fold, x0 + fw - fold, y0 + fold, fill_mid);
            r.draw_rect({cx - h * 0.32f, cy - h * 0.16f, s * 0.32f, w * 0.85f}, c, w * 0.4f);
            r.draw_rect({cx - h * 0.32f, cy + h * 0.16f, s * 0.32f, w * 0.85f}, stroke_dim, w * 0.4f);
            r.draw_rect({cx - h * 0.32f, cy + h * 0.46f, s * 0.20f, w * 0.85f}, stroke_dim, w * 0.4f);
            break;
        }

        case IconKind::Download:
            r.draw_line(cx, cy - h * 0.74f, cx, cy + h * 0.12f, w + 0.1f, c);
            r.draw_triangle(cx, cy + h * 0.42f,
                            cx - h * 0.44f, cy - h * 0.08f,
                            cx + h * 0.44f, cy - h * 0.08f, c);
            r.draw_rect({cx - h * 0.72f, cy + h * 0.56f, s * 0.72f, w + 0.15f}, c, w * 0.5f);
            r.draw_line(cx - h * 0.72f, cy + h * 0.36f, cx - h * 0.72f, cy + h * 0.64f, w, c);
            r.draw_line(cx + h * 0.72f, cy + h * 0.36f, cx + h * 0.72f, cy + h * 0.64f, w, c);
            break;

        case IconKind::Image:
            r.draw_rect({cx - h * 0.80f, cy - h * 0.64f, s * 0.80f, s * 0.64f}, fill_soft, 2.8f, c, w);
            r.draw_circle(cx - h * 0.32f, cy - h * 0.22f, h * 0.17f, c);
            r.draw_triangle(cx - h * 0.66f, cy + h * 0.52f,
                            cx - h * 0.06f, cy - h * 0.10f,
                            cx + h * 0.46f, cy + h * 0.52f, fill_mid);
            r.draw_triangle(cx + h * 0.04f, cy + h * 0.52f,
                            cx + h * 0.42f, cy + h * 0.04f,
                            cx + h * 0.72f, cy + h * 0.52f, c);
            break;

        case IconKind::Music:
            r.draw_line(cx - h * 0.10f, cy + h * 0.44f, cx - h * 0.10f, cy - h * 0.58f, w, c);
            r.draw_line(cx + h * 0.56f, cy + h * 0.28f, cx + h * 0.56f, cy - h * 0.72f, w, c);
            r.draw_line(cx - h * 0.10f, cy - h * 0.58f, cx + h * 0.56f, cy - h * 0.72f, w + 0.7f, c);
            r.draw_circle(cx - h * 0.32f, cy + h * 0.48f, h * 0.26f, c);
            r.draw_circle(cx + h * 0.34f, cy + h * 0.34f, h * 0.26f, c);
            break;

        case IconKind::Video:
            r.draw_rect({cx - h * 0.82f, cy - h * 0.62f, s * 0.82f, s * 0.62f}, fill_soft, 2.8f, c, w);
            r.draw_triangle(cx - h * 0.22f, cy - h * 0.36f,
                            cx + h * 0.44f, cy,
                            cx - h * 0.22f, cy + h * 0.36f, c);
            break;

        case IconKind::HardDrive:
            r.draw_rect({cx - h * 0.82f, cy - h * 0.48f, s * 0.82f, s * 0.48f}, fill_soft, 3.0f, c, w);
            r.draw_rect({cx - h * 0.52f, cy - w * 0.45f, s * 0.28f, w * 0.9f}, stroke_dim, w * 0.45f);
            r.draw_circle(cx + h * 0.42f, cy, h * 0.16f, c);
            break;

        case IconKind::Sun: {
            r.draw_circle(cx, cy, h * 0.38f, fill_mid, c, w);
            for (int i = 0; i < 8; ++i) {
                const float a = static_cast<float>(i) * (kPi * 0.25f);
                r.draw_line(cx + std::cos(a) * h * 0.60f, cy + std::sin(a) * h * 0.60f,
                            cx + std::cos(a) * h * 0.86f, cy + std::sin(a) * h * 0.86f, w, c);
            }
            break;
        }

        case IconKind::Moon:
            draw_arc_polyline(r, cx, cy, h * 0.66f, 28.0f, 252.0f, 16, w, c);
            draw_arc_polyline(r, cx + h * 0.34f, cy - h * 0.24f, h * 0.52f, 68.0f, 212.0f, 12, w, c);
            break;

        case IconKind::Palette:
            r.draw_circle(cx, cy, h * 0.72f, fill_soft, c, w);
            r.draw_circle(cx - h * 0.28f, cy - h * 0.18f, h * 0.15f, c);
            r.draw_circle(cx + h * 0.20f, cy - h * 0.26f, h * 0.15f, c);
            r.draw_circle(cx + h * 0.30f, cy + h * 0.18f, h * 0.15f, c);
            r.draw_circle(cx - h * 0.16f, cy + h * 0.28f, h * 0.15f, c);
            break;

        case IconKind::FolderTree:
            r.draw_line(cx - h * 0.56f, cy - h * 0.66f, cx - h * 0.56f, cy + h * 0.48f, w, stroke_dim);
            r.draw_line(cx - h * 0.56f, cy - h * 0.24f, cx + h * 0.04f, cy - h * 0.24f, w, stroke_dim);
            r.draw_line(cx - h * 0.56f, cy + h * 0.46f, cx + h * 0.04f, cy + h * 0.46f, w, stroke_dim);
            r.draw_rect({cx + h * 0.06f, cy - h * 0.52f, h * 0.68f, h * 0.50f}, fill_soft, 2.0f, c, w * 0.9f);
            r.draw_rect({cx + h * 0.06f, cy + h * 0.18f, h * 0.68f, h * 0.50f}, fill_soft, 2.0f, c, w * 0.9f);
            break;

        case IconKind::Sort:
            r.draw_rect({cx - h * 0.76f, cy - h * 0.52f, h * 0.90f, w}, c, w * 0.5f);
            r.draw_rect({cx - h * 0.76f, cy - w * 0.5f, h * 0.66f, w}, c, w * 0.5f);
            r.draw_rect({cx - h * 0.76f, cy + h * 0.42f, h * 0.42f, w}, stroke_dim, w * 0.5f);
            r.draw_line(cx + h * 0.50f, cy - h * 0.56f, cx + h * 0.50f, cy + h * 0.34f, w, c);
            r.draw_triangle(cx + h * 0.50f, cy + h * 0.64f,
                            cx + h * 0.20f, cy + h * 0.24f,
                            cx + h * 0.80f, cy + h * 0.24f, c);
            break;

        case IconKind::Sliders:
            r.draw_rect({cx - h * 0.74f, cy - h * 0.48f - w * 0.4f, s * 0.74f, w * 0.8f}, stroke_dim, w * 0.4f);
            r.draw_circle(cx - h * 0.24f, cy - h * 0.48f, h * 0.22f, c);
            r.draw_rect({cx - h * 0.74f, cy - w * 0.4f, s * 0.74f, w * 0.8f}, stroke_dim, w * 0.4f);
            r.draw_circle(cx + h * 0.30f, cy, h * 0.22f, c);
            r.draw_rect({cx - h * 0.74f, cy + h * 0.48f - w * 0.4f, s * 0.74f, w * 0.8f}, stroke_dim, w * 0.4f);
            r.draw_circle(cx - h * 0.12f, cy + h * 0.48f, h * 0.22f, c);
            break;

        case IconKind::DotsVertical:
            r.draw_circle(cx, cy - h * 0.50f, std::max(1.35f, h * 0.17f), c);
            r.draw_circle(cx, cy, std::max(1.35f, h * 0.17f), c);
            r.draw_circle(cx, cy + h * 0.50f, std::max(1.35f, h * 0.17f), c);
            break;

        case IconKind::Check:
            r.draw_line(cx - h * 0.56f, cy + h * 0.04f, cx - h * 0.12f, cy + h * 0.48f, w + 0.2f, c);
            r.draw_line(cx - h * 0.12f, cy + h * 0.48f, cx + h * 0.62f, cy - h * 0.46f, w + 0.2f, c);
            break;
    }
}

struct PlaceEntry {
    std::string label;
    std::filesystem::path target;
    IconKind icon;
    bool is_trash{false};
};

std::vector<PlaceEntry> build_places(const xdg::UserDirs& dirs, const xdg::XdgService& xdg) {
    return {
        {"Home", dirs.home, IconKind::Home, false},
        {"Desktop", dirs.desktop, IconKind::Monitor, false},
        {"Documents", dirs.documents, IconKind::Document, false},
        {"Downloads", dirs.downloads, IconKind::Download, false},
        {"Pictures", dirs.pictures, IconKind::Image, false},
        {"Music", dirs.music, IconKind::Music, false},
        {"Videos", dirs.videos, IconKind::Video, false},
        {"Trash", xdg.trash_dir() / "files", IconKind::Trash, true},
    };
}

enum class CmdAction {
    NewMenu, Cut, Copy, Paste, Trash, Undo,
    SortMenu, OptionsMenu,
    ViewDetails, ViewIcons, ViewCompact, ViewTiles,
    Hidden, Split, Terminal, Inspector,
};

struct CmdButton {
    CmdAction action;
    IconKind icon;
    std::string label;
    std::string tooltip;
    render::Rect rect;
    bool active{false};
    bool disabled{false};
    bool in_segment{false};
    bool has_dropdown{false};
    bool danger{false};
};

struct CmdLayout {
    std::vector<CmdButton> buttons;
    std::vector<float> dividers_x;
    render::Rect view_switch_box;
};

CmdLayout layout_command_bar(float width, render::Renderer& renderer,
                             const TabState& tab, const PaneState& pane,
                             bool has_clipboard, bool can_undo, bool in_trash,
                             bool show_terminal, bool show_inspector,
                             const PopupMenu& popup) {
    CmdLayout out{};
    const float btn_y = 6.0f;
    const float btn_h = 30.0f;
    const bool has_sel = !pane.selected_indices.empty();

    // Right group (right-to-left so it always docks cleanly)
    float rx = width - 10.0f;
    auto push_right = [&](CmdAction action, IconKind icon, std::string label, std::string tooltip,
                          bool active, bool has_dropdown = false) {
        const float tw = label.empty() ? 0.0f : renderer.measure_text(label, 12.0f, false);
        const float bw = label.empty()
                             ? (has_dropdown ? 38.0f : 30.0f)
                             : std::ceil(tw) + (has_dropdown ? 44.0f : 34.0f);
        rx -= bw;
        out.buttons.push_back({action, icon, std::move(label), std::move(tooltip),
                               {rx, btn_y, bw, btn_h}, active, false, false, has_dropdown, false});
        rx -= 3.0f;
    };

    const bool labels_right = width >= 940.0f;
    const bool labels_menus = width >= 740.0f;
    push_right(CmdAction::OptionsMenu, IconKind::Sliders, labels_menus ? "Options" : "",
               "Options & settings menu", popup.open && popup.tag == "options", true);
    push_right(CmdAction::Inspector, IconKind::Inspector, labels_right ? "Inspector" : "",
               "Toggle Inspector panel (F11)", show_inspector);
    push_right(CmdAction::Terminal, IconKind::Terminal, labels_right ? "Terminal" : "",
               "Toggle Terminal drawer (F4)", show_terminal);
    push_right(CmdAction::Split, IconKind::Split, labels_right ? "Split" : "",
               "Toggle Split View (F3)", tab.split_view);
    push_right(CmdAction::Hidden, pane.show_hidden ? IconKind::Eye : IconKind::EyeOff, "",
               pane.show_hidden ? "Hide dotfiles (Ctrl+H)" : "Show hidden files (Ctrl+H)", pane.show_hidden);

    rx -= 4.0f;
    out.dividers_x.push_back(rx);
    rx -= 7.0f;

    // Segmented View Mode Switcher (Details | Icons | Compact | Tiles)
    const float seg_btn_w = 29.0f;
    const float seg_pad = 2.0f;
    const float seg_w = seg_btn_w * 4.0f + seg_pad * 2.0f;
    rx -= seg_w;
    out.view_switch_box = {rx, 7.0f, seg_w, 28.0f};
    struct ModeDef {
        CmdAction action;
        IconKind icon;
        ViewMode mode;
        const char* tip;
    };
    const ModeDef modes[4] = {
        {CmdAction::ViewDetails, IconKind::ViewDetails, ViewMode::Details, "Details view"},
        {CmdAction::ViewIcons, IconKind::ViewIcons, ViewMode::Icons, "Icons grid view"},
        {CmdAction::ViewCompact, IconKind::ViewCompact, ViewMode::Compact, "Compact multi-column view"},
        {CmdAction::ViewTiles, IconKind::ViewTiles, ViewMode::Tiles, "Tiles card view"},
    };
    for (int i = 0; i < 4; ++i) {
        const float bx = rx + seg_pad + static_cast<float>(i) * seg_btn_w;
        out.buttons.push_back({
            modes[i].action,
            modes[i].icon,
            "",
            modes[i].tip,
            {bx, 9.0f, seg_btn_w, 24.0f},
            pane.view_mode == modes[i].mode,
            false,
            true,
            false,
            false,
        });
    }

    rx -= 5.0f;
    push_right(CmdAction::SortMenu, IconKind::Sort, labels_menus ? "Sort" : "",
               "Sort order menu", popup.open && popup.tag == "sort", true);

    const float left_limit = rx - 8.0f;

    // Left group: [+ New ▾] | [Cut] [Copy] [Paste] [Trash] | [Undo]
    float lx = 10.0f;
    const bool labels_actions = width >= 1140.0f;
    auto push_left = [&](CmdAction action, IconKind icon, std::string label, std::string tooltip,
                         bool active = false, bool disabled = false, bool has_dropdown = false,
                         bool danger = false) {
        const float tw = label.empty() ? 0.0f : renderer.measure_text(label, 12.0f, false);
        const float bw = label.empty()
                             ? (has_dropdown ? 38.0f : 30.0f)
                             : std::ceil(tw) + (has_dropdown ? 44.0f : 34.0f);
        if (lx + bw > left_limit) return;
        out.buttons.push_back({action, icon, std::move(label), std::move(tooltip),
                               {lx, btn_y, bw, btn_h}, active, disabled, false, has_dropdown, danger});
        lx += bw + 3.0f;
    };

    push_left(CmdAction::NewMenu, IconKind::Plus, width >= 540.0f ? "New" : "",
              "Create new folder, file, or tab",
              popup.open && popup.tag == "new", false, true);

    if (lx + 10.0f < left_limit) {
        lx += 3.0f;
        out.dividers_x.push_back(lx);
        lx += 7.0f;
    }

    push_left(CmdAction::Cut, IconKind::Scissors, labels_actions ? "Cut" : "",
              "Cut selected (Ctrl+X)", false, !has_sel || in_trash);
    push_left(CmdAction::Copy, IconKind::Copy, labels_actions ? "Copy" : "",
              "Copy selected (Ctrl+C)", false, !has_sel || in_trash);
    push_left(CmdAction::Paste, IconKind::Clipboard, labels_actions ? "Paste" : "",
              "Paste into folder (Ctrl+V)", false, !has_clipboard || in_trash);
    push_left(CmdAction::Trash, IconKind::Trash,
              labels_actions ? (in_trash ? "Delete" : "Trash") : "",
              in_trash ? "Delete selected permanently (Del)" : "Move selected to Trash (Del)",
              false, !has_sel, false, in_trash && has_sel);

    if (lx + 10.0f < left_limit) {
        lx += 3.0f;
        out.dividers_x.push_back(lx);
        lx += 7.0f;
    }

    push_left(CmdAction::Undo, IconKind::Undo, "", "Undo last action (Ctrl+Z)", false, !can_undo);

    return out;
}

struct NavBarLayout {
    render::Rect back_btn;
    render::Rect fwd_btn;
    render::Rect up_btn;
    render::Rect refresh_btn;
    render::Rect address_box;
    render::Rect search_box;
    render::Rect search_clear_btn;
};

NavBarLayout layout_nav_bar(float width) {
    NavBarLayout nl{};
    const float by = kCommandBarH + 6.0f;
    nl.back_btn = {10.0f, by, 28.0f, 28.0f};
    nl.fwd_btn = {40.0f, by, 28.0f, 28.0f};
    nl.up_btn = {70.0f, by, 28.0f, 28.0f};
    nl.refresh_btn = {100.0f, by, 28.0f, 28.0f};

    const float search_w = width >= 960.0f ? 250.0f : (width >= 700.0f ? 200.0f : 140.0f);
    nl.search_box = {std::max(280.0f, width - search_w - 10.0f), by, search_w, 28.0f};
    nl.search_clear_btn = {nl.search_box.x + nl.search_box.w - 22.0f, by + 4.0f, 18.0f, 20.0f};

    const float addr_x = 136.0f;
    const float addr_w = std::max(120.0f, nl.search_box.x - addr_x - 8.0f);
    nl.address_box = {addr_x, by, addr_w, 28.0f};
    return nl;
}

struct CrumbSegment {
    std::string label;
    std::filesystem::path target;
    render::Rect rect;
};

std::vector<CrumbSegment> layout_breadcrumbs(const std::filesystem::path& dir,
                                             const render::Rect& box,
                                             render::Renderer& renderer) {
    std::vector<CrumbSegment> segs;
    std::vector<std::pair<std::string, std::filesystem::path>> parts;
    std::filesystem::path acc;
    for (const auto& part : dir) {
        acc /= part;
        const std::string s = part.string();
        if (s.empty()) continue;
        parts.emplace_back(s, acc);
    }
    if (parts.empty()) parts.emplace_back("/", std::filesystem::path("/"));

    float x = box.x + 6.0f;
    const float sy = box.y + 3.0f;
    const float sh = box.h - 6.0f;
    const float max_x = box.x + box.w - 8.0f;

    for (size_t i = 0; i < parts.size(); ++i) {
        const float tw = renderer.measure_text(parts[i].first, 12.0f, false);
        const float sw = std::ceil(tw) + 12.0f;
        if (x + sw > max_x && i + 1 < parts.size()) continue;
        segs.push_back({parts[i].first, parts[i].second, {x, sy, std::min(sw, std::max(20.0f, max_x - x)), sh}});
        x += sw + 14.0f;
    }
    return segs;
}

struct TrashBannerLayout {
    render::Rect bar;
    render::Rect restore_btn;
    render::Rect empty_btn;
};

TrashBannerLayout layout_trash_banner(float x, float y, float w, render::Renderer& renderer) {
    TrashBannerLayout tb{};
    tb.bar = {x, y, w, kTrashBannerH};
    const float by = y + 6.0f;
    const float bh = 28.0f;
    const float empty_w = std::ceil(renderer.measure_text("Empty Trash", 12.0f, false)) + 36.0f;
    const float restore_w = std::ceil(renderer.measure_text("Restore Selected", 12.0f, false)) + 36.0f;
    tb.empty_btn = {x + w - 12.0f - empty_w, by, empty_w, bh};
    tb.restore_btn = {tb.empty_btn.x - 8.0f - restore_w, by, restore_w, bh};
    return tb;
}

struct StatusLayout {
    render::Rect light_dark_btn;
    render::Rect theme_btn;
    render::Rect zoom_out_btn;
    render::Rect zoom_track;
    render::Rect zoom_in_btn;
};

StatusLayout layout_status_bar(float width, float height, render::Renderer& renderer,
                               const std::string& theme_name) {
    StatusLayout sl{};
    const float sy = height - kStatusBarH;
    float rx = width - 12.0f;

    rx -= 36.0f;
    sl.zoom_in_btn = {rx - 18.0f, sy + 5.0f, 18.0f, 18.0f};
    rx -= 22.0f;
    sl.zoom_track = {rx - 76.0f, sy + 7.0f, 76.0f, 14.0f};
    rx -= 80.0f;
    sl.zoom_out_btn = {rx - 18.0f, sy + 5.0f, 18.0f, 18.0f};
    rx -= 30.0f;

    const float th_w = std::ceil(renderer.measure_text(theme_name, 11.0f, true)) + 24.0f;
    sl.theme_btn = {rx - th_w, sy + 4.0f, th_w, 20.0f};
    rx -= th_w + 8.0f;

    sl.light_dark_btn = {rx - 22.0f, sy + 4.0f, 22.0f, 20.0f};
    return sl;
}

float compute_popup_height(const PopupMenu& popup) {
    float h = kMenuPadY * 2.0f;
    for (const auto& item : popup.items) {
        h += item.separator ? kMenuSepH : kMenuItemH;
    }
    return h;
}

}  // namespace

UiShell::UiShell(wayland::WaylandClient& wl, render::Renderer& renderer,
                 xdg::XdgService& xdg, theme::ThemeEngine& themes,
                 fs_core::VirtualFileSystem& vfs)
    : wl_(wl), renderer_(renderer), xdg_(xdg), themes_(themes), vfs_(vfs) {}

UiShell::~UiShell() {
    if (pty_master_fd_ >= 0) close(pty_master_fd_);
}

bool UiShell::is_trash_dir(const std::filesystem::path& dir) const {
    const std::filesystem::path trash_files = xdg_.trash_dir() / "files";
    std::error_code ec1, ec2;
    const auto a = std::filesystem::weakly_canonical(dir, ec1);
    const auto b = std::filesystem::weakly_canonical(trash_files, ec2);
    if (!ec1 && !ec2) return a == b;
    return dir.lexically_normal() == trash_files.lexically_normal();
}

size_t UiShell::count_trash_items() const {
    const std::filesystem::path trash_files = xdg_.trash_dir() / "files";
    std::error_code ec;
    if (!std::filesystem::is_directory(trash_files, ec)) return 0;
    size_t n = 0;
    for (const auto& entry : std::filesystem::directory_iterator(trash_files, ec)) {
        (void)entry;
        ++n;
    }
    return n;
}

void UiShell::refresh_mounts() {
    auto fresh = vfs_.list_mounts();
    bool changed = (fresh.size() != mounts_.size());
    if (!changed) {
        for (size_t i = 0; i < fresh.size(); ++i) {
            const auto& a = fresh[i];
            const auto& b = mounts_[i];
            if (a.device != b.device || a.label != b.label || a.target != b.target ||
                a.fs_type != b.fs_type || a.mounted != b.mounted ||
                a.total_bytes != b.total_bytes || a.used_bytes != b.used_bytes ||
                a.removable != b.removable) {
                changed = true;
                break;
            }
        }
    }
    if (changed) {
        mounts_ = std::move(fresh);
        dirty_ = true;
    }
}

void UiShell::activate_mount(size_t mount_idx) {
    if (mount_idx >= mounts_.size()) return;
    const auto mp = mounts_[mount_idx];
    if (mp.mounted && !mp.target.empty()) {
        navigate_to(active_pane(), mp.target);
        return;
    }
    std::filesystem::path target;
    std::string err;
    if (vfs_.mount_device(mp, target, err)) {
        refresh_mounts();
        navigate_to(active_pane(), target);
        notify("Mounted " + (mp.label.empty() ? mp.device : mp.label));
    } else {
        notify("Mount failed: " + err);
    }
}

float UiShell::sidebar_content_height() const {
    float h = 4.0f + 20.0f + static_cast<float>(tabs_.size()) * 28.0f + 12.0f;
    if (show_folders_tree_) {
        const auto places = build_places(xdg_.user_dirs(), xdg_);
        size_t tree_count = 3;
        for (const auto& place : places) {
            if (place.target != xdg_.user_dirs().home) ++tree_count;
        }
        h += static_cast<float>(tree_count) * 26.0f + 12.0f;
        return h;
    }
    const auto places = build_places(xdg_.user_dirs(), xdg_);
    h += 20.0f + static_cast<float>(places.size()) * 28.0f;
    if (!mounts_.empty()) {
        h += 12.0f + 20.0f + static_cast<float>(mounts_.size()) * 52.0f;
    }
    h += 12.0f;
    return h;
}

void UiShell::open_initial_tab(const std::filesystem::path& start_dir) {
    TabState tab;
    tab.primary.current_dir = start_dir;
    tab.secondary.current_dir = start_dir;
    tab.title = start_dir.filename().empty() ? "/" : start_dir.filename().string();
    tabs_.push_back(std::move(tab));
    active_tab_ = 0;

    refresh_mounts();
    cached_trash_count_ = count_trash_items();
    reload_active_directory();
}

PaneState& UiShell::active_pane() {
    auto& t = tabs_[active_tab_];
    return (t.split_view && t.secondary_active) ? t.secondary : t.primary;
}

const PaneState& UiShell::active_pane() const {
    const auto& t = tabs_[active_tab_];
    return (t.split_view && t.secondary_active) ? t.secondary : t.primary;
}

std::vector<size_t> UiShell::filtered_entry_indices(const PaneState& pane) const {
    std::vector<size_t> indices;
    indices.reserve(pane.entries.size());
    const std::string q = lowercase_str(pane.filter_query);
    for (size_t i = 0; i < pane.entries.size(); ++i) {
        if (!q.empty()) {
            const std::string lname = lowercase_str(pane.entries[i].name);
            if (lname.find(q) == std::string::npos) continue;
        }
        indices.push_back(i);
    }
    return indices;
}

void UiShell::notify(std::string msg) {
    status_notice_ = std::move(msg);
    dirty_ = true;
}

void UiShell::create_new_tab(const std::filesystem::path& dir_override) {
    TabState tab;
    const auto cur = dir_override.empty() ? active_pane().current_dir : dir_override;
    tab.primary.current_dir = cur;
    tab.secondary.current_dir = cur;
    tab.title = is_trash_dir(cur) ? "Trash" : (cur.filename().empty() ? "/" : cur.filename().string());
    tabs_.push_back(std::move(tab));
    active_tab_ = tabs_.size() - 1;
    reload_active_directory();
}

void UiShell::close_tab(size_t index) {
    if (tabs_.size() <= 1 || index >= tabs_.size()) return;
    tabs_.erase(tabs_.begin() + static_cast<std::ptrdiff_t>(index));
    if (active_tab_ >= tabs_.size()) active_tab_ = tabs_.size() - 1;
    reload_active_directory();
}

void UiShell::create_new_folder_in_active() {
    auto& p = active_pane();
    if (is_trash_dir(p.current_dir)) {
        notify("Cannot create folders inside Trash");
        return;
    }
    std::error_code ec;
    std::filesystem::path target = p.current_dir / "New Folder";
    for (int n = 2; std::filesystem::exists(target, ec); ++n) {
        target = p.current_dir / ("New Folder " + std::to_string(n));
    }
    std::string err;
    if (vfs_.create_directory(target, err)) {
        reload_active_directory();
        notify("Created " + target.filename().string());
    } else if (!err.empty()) {
        notify(err);
    }
}

void UiShell::create_new_file_in_active() {
    auto& p = active_pane();
    if (is_trash_dir(p.current_dir)) {
        notify("Cannot create files inside Trash");
        return;
    }
    std::error_code ec;
    std::filesystem::path target = p.current_dir / "untitled.txt";
    for (int n = 2; std::filesystem::exists(target, ec); ++n) {
        target = p.current_dir / ("untitled-" + std::to_string(n) + ".txt");
    }
    std::ofstream ofs(target);
    if (ofs.is_open()) {
        ofs.close();
        reload_active_directory();
        notify("Created " + target.filename().string());
    }
}

void UiShell::duplicate_selected() {
    auto& p = active_pane();
    if (p.selected_indices.empty() || is_trash_dir(p.current_dir)) return;
    size_t count = 0;
    std::string err;
    std::error_code ec;
    for (size_t idx : p.selected_indices) {
        if (idx >= p.entries.size()) continue;
        const auto& src = p.entries[idx].full_path;
        const std::string stem = src.stem().string();
        const std::string ext = src.extension().string();
        std::filesystem::path dst = p.current_dir / (stem + " (copy)" + ext);
        for (int n = 2; std::filesystem::exists(dst, ec); ++n) {
            dst = p.current_dir / (stem + " (copy " + std::to_string(n) + ")" + ext);
        }
        if (vfs_.copy_entry(src, dst, err)) ++count;
    }
    reload_active_directory();
    if (count > 0) notify("Duplicated " + std::to_string(count) + " item(s)");
}

void UiShell::start_rename_selected() {
    auto& p = active_pane();
    if (p.selected_indices.empty() || is_trash_dir(p.current_dir)) return;
    const size_t idx = p.selected_indices[0];
    if (idx >= p.entries.size()) return;
    rename_entry_idx_ = idx;
    rename_draft_ = p.entries[idx].name;
    focus_input_ = FocusInput::RenameRow;
    dirty_ = true;
}

void UiShell::commit_rename() {
    auto& p = active_pane();
    focus_input_ = FocusInput::None;
    if (rename_entry_idx_ >= p.entries.size()) {
        rename_entry_idx_ = static_cast<size_t>(-1);
        dirty_ = true;
        return;
    }
    const auto old_path = p.entries[rename_entry_idx_].full_path;
    const std::string old_name = p.entries[rename_entry_idx_].name;
    rename_entry_idx_ = static_cast<size_t>(-1);
    if (rename_draft_.empty() || rename_draft_ == old_name ||
        rename_draft_.find('/') != std::string::npos) {
        dirty_ = true;
        return;
    }
    const auto new_path = old_path.parent_path() / rename_draft_;
    std::string err;
    if (vfs_.rename_entry(old_path, new_path, err)) {
        reload_active_directory();
        notify("Renamed to " + rename_draft_);
    } else {
        notify(err.empty() ? "Rename failed" : err);
    }
}

void UiShell::copy_selected(bool cut) {
    const auto& p = active_pane();
    if (p.selected_indices.empty()) return;
    clipboard_paths_.clear();
    for (size_t idx : p.selected_indices) {
        if (idx < p.entries.size()) {
            clipboard_paths_.push_back(p.entries[idx].full_path);
        }
    }
    clipboard_is_cut_ = cut;
    notify((cut ? "Cut " : "Copied ") + std::to_string(clipboard_paths_.size()) + " item(s)");
}

void UiShell::paste_clipboard() {
    if (clipboard_paths_.empty()) return;
    const auto dest_dir = active_pane().current_dir;
    if (is_trash_dir(dest_dir)) {
        notify("Cannot paste inside Trash");
        return;
    }
    std::string err;
    size_t ok_count = 0;
    for (const auto& src : clipboard_paths_) {
        std::filesystem::path dst = dest_dir / src.filename();
        std::error_code ec;
        if (std::filesystem::exists(dst, ec)) {
            const std::string stem = src.stem().string();
            const std::string ext = src.extension().string();
            for (int n = 1; std::filesystem::exists(dst, ec); ++n) {
                dst = dest_dir / (stem + " (copy " + std::to_string(n) + ")" + ext);
            }
        }
        bool ok = clipboard_is_cut_ ? vfs_.move_entry(src, dst, err) : vfs_.copy_entry(src, dst, err);
        if (ok) ++ok_count;
    }
    if (clipboard_is_cut_) clipboard_paths_.clear();
    reload_active_directory();
    if (ok_count > 0) notify("Pasted " + std::to_string(ok_count) + " item(s)");
}

void UiShell::trash_selected() {
    auto& p = active_pane();
    if (p.selected_indices.empty()) return;
    if (is_trash_dir(p.current_dir)) {
        delete_selected_from_trash();
        return;
    }
    size_t count = 0;
    std::string err;
    for (size_t idx : p.selected_indices) {
        if (idx < p.entries.size() && xdg_.move_to_trash(p.entries[idx].full_path, err)) {
            ++count;
        }
    }
    p.selected_indices.clear();
    cached_trash_count_ = count_trash_items();
    reload_active_directory();
    if (count > 0) notify("Moved " + std::to_string(count) + " item(s) to Trash");
    else if (!err.empty()) notify(err);
}

void UiShell::restore_selected_from_trash() {
    auto& p = active_pane();
    if (!is_trash_dir(p.current_dir) || p.selected_indices.empty()) return;
    const auto items = xdg_.list_trash();
    size_t restored = 0;
    std::string err;
    for (size_t idx : p.selected_indices) {
        if (idx >= p.entries.size()) continue;
        const std::string& name = p.entries[idx].name;
        auto it = std::find_if(items.begin(), items.end(), [&](const xdg::TrashItem& ti) {
            return ti.trash_name == name;
        });
        if (it != items.end()) {
            if (xdg_.restore_from_trash(*it, err)) ++restored;
        } else {
            // Fallback: restore into Home if .trashinfo metadata was absent
            xdg::TrashItem fallback{name, p.entries[idx].full_path, xdg_.user_dirs().home / name, ""};
            if (xdg_.restore_from_trash(fallback, err)) ++restored;
        }
    }
    p.selected_indices.clear();
    cached_trash_count_ = count_trash_items();
    reload_active_directory();
    if (restored > 0) notify("Restored " + std::to_string(restored) + " item(s) from Trash");
    else if (!err.empty()) notify(err);
}

void UiShell::delete_selected_from_trash() {
    auto& p = active_pane();
    if (!is_trash_dir(p.current_dir) || p.selected_indices.empty()) return;
    size_t deleted = 0;
    std::string err;
    for (size_t idx : p.selected_indices) {
        if (idx < p.entries.size() && xdg_.delete_from_trash(p.entries[idx].name, err)) {
            ++deleted;
        }
    }
    p.selected_indices.clear();
    cached_trash_count_ = count_trash_items();
    reload_active_directory();
    if (deleted > 0) notify("Permanently deleted " + std::to_string(deleted) + " item(s)");
    else if (!err.empty()) notify(err);
}

void UiShell::empty_trash_now() {
    std::string err;
    if (xdg_.empty_trash(err)) {
        cached_trash_count_ = 0;
        for (auto& tab : tabs_) {
            if (is_trash_dir(tab.primary.current_dir)) {
                tab.primary.selected_indices.clear();
            }
            if (is_trash_dir(tab.secondary.current_dir)) {
                tab.secondary.selected_indices.clear();
            }
        }
        reload_active_directory();
        notify("Trash emptied");
    } else {
        notify(err.empty() ? "Failed to empty Trash" : err);
    }
}

void UiShell::toggle_light_dark() {
    if (themes_.active().is_dark) {
        themes_.set_active(theme::ThemeEngine::builtin_light());
    } else {
        themes_.set_active(theme::ThemeEngine::builtin_dark());
    }
    dirty_ = true;
}

void UiShell::cycle_theme() {
    const auto& all = themes_.available();
    if (all.empty()) return;
    size_t cur = 0;
    for (size_t i = 0; i < all.size(); ++i) {
        if (all[i].id == themes_.active().id) { cur = i; break; }
    }
    themes_.set_active(all[(cur + 1) % all.size()]);
    notify("Theme: " + themes_.active().name);
    dirty_ = true;
}

void UiShell::on_desktop_theme_updated() {
    notify("Desktop theme synced: " + themes_.active().name);
    dirty_ = true;
}

void UiShell::ensure_row_visible(PaneState& pane, size_t visible_idx, float view_h) {
    const float row_h = std::round(themes_.active().row_height * layout_.zoom_level);
    const float row_top = static_cast<float>(visible_idx) * row_h;
    const float row_bot = row_top + row_h;
    if (row_top < pane.scroll_offset) {
        pane.scroll_offset = row_top;
    } else if (row_bot > pane.scroll_offset + view_h) {
        pane.scroll_offset = std::max(0.0f, row_bot - view_h);
    }
}

void UiShell::navigate_to(PaneState& pane, const std::filesystem::path& target) {
    std::error_code ec;
    if (!std::filesystem::is_directory(target, ec)) return;
    if (!pane.current_dir.empty() && pane.current_dir != target) {
        pane.back_history.push_back(pane.current_dir);
        pane.forward_history.clear();
    }
    pane.current_dir = target;
    pane.selected_indices.clear();
    pane.filter_query.clear();
    pane.scroll_offset = 0.0f;
    pane.entries = vfs_.list_directory(target, pane.show_hidden);
    sort_entries(pane);
    vfs_.watch_directory(target);
    tabs_[active_tab_].title =
        is_trash_dir(target) ? "Trash" : (target.filename().empty() ? "/" : target.filename().string());
    wl_.set_title(tabs_[active_tab_].title + " — Waytzar");
    focus_input_ = FocusInput::None;
    popup_.open = false;
    cached_trash_count_ = count_trash_items();
    dirty_ = true;
}

void UiShell::reload_active_directory() {
    auto& tab = tabs_[active_tab_];
    auto& pane = active_pane();
    pane.entries = vfs_.list_directory(pane.current_dir, pane.show_hidden);
    sort_entries(pane);
    if (tab.split_view) {
        auto& other = tab.secondary_active ? tab.primary : tab.secondary;
        if (!other.current_dir.empty()) {
            other.entries = vfs_.list_directory(other.current_dir, other.show_hidden);
            sort_entries(other);
        }
    }
    vfs_.watch_directory(pane.current_dir);
    cached_trash_count_ = count_trash_items();
    dirty_ = true;
}

void UiShell::sort_entries(PaneState& pane) {
    std::sort(pane.entries.begin(), pane.entries.end(),
              [&](const fs_core::FileEntry& a, const fs_core::FileEntry& b) {
                  if (pane.folders_first && a.is_dir != b.is_dir) return a.is_dir;
                  int cmp = 0;
                  switch (pane.sort_column) {
                      case SortColumn::Name:
                          cmp = icase_compare(a.name, b.name);
                          break;
                      case SortColumn::Size:
                          cmp = (a.size_bytes < b.size_bytes) ? -1 : (a.size_bytes > b.size_bytes ? 1 : 0);
                          break;
                      case SortColumn::Modified:
                          cmp = (a.mtime_epoch < b.mtime_epoch) ? -1 : (a.mtime_epoch > b.mtime_epoch ? 1 : 0);
                          break;
                      case SortColumn::Type:
                          cmp = icase_compare(friendly_type(a), friendly_type(b));
                          break;
                      case SortColumn::Permissions:
                          cmp = (a.posix_mode < b.posix_mode) ? -1 : (a.posix_mode > b.posix_mode ? 1 : 0);
                          break;
                      case SortColumn::Owner:
                          cmp = icase_compare(a.owner_name, b.owner_name);
                          break;
                  }
                  if (cmp == 0) cmp = icase_compare(a.name, b.name);
                  return pane.sort_ascending ? (cmp < 0) : (cmp > 0);
              });
}

void UiShell::toggle_split_view() {
    auto& tab = tabs_[active_tab_];
    tab.split_view = !tab.split_view;
    if (tab.split_view && tab.secondary.entries.empty()) {
        tab.secondary.current_dir = tab.primary.current_dir;
        tab.secondary.entries = vfs_.list_directory(tab.secondary.current_dir, tab.secondary.show_hidden);
        sort_entries(tab.secondary);
    }
    dirty_ = true;
}

void UiShell::toggle_terminal_drawer() {
    show_terminal_ = !show_terminal_;
    if (show_terminal_ && pty_master_fd_ < 0) {
        pid_t pid = forkpty(&pty_master_fd_, nullptr, nullptr, nullptr);
        if (pid == 0) {
            if (chdir(active_pane().current_dir.c_str()) == 0) {}
            const char* shell = std::getenv("SHELL");
            execlp(shell ? shell : "/bin/sh", shell ? shell : "/bin/sh", nullptr);
            _exit(127);
        }
    }
    dirty_ = true;
}

void UiShell::toggle_folders_tree() {
    show_folders_tree_ = !show_folders_tree_;
    dirty_ = true;
}

void UiShell::toggle_inspector_panel() {
    show_inspector_ = !show_inspector_;
    dirty_ = true;
}

void UiShell::toggle_hidden_files() {
    auto& p = active_pane();
    p.show_hidden = !p.show_hidden;
    reload_active_directory();
}

void UiShell::toggle_inline_filter() {
    focus_input_ = (focus_input_ == FocusInput::SearchFilter) ? FocusInput::None : FocusInput::SearchFilter;
    dirty_ = true;
}

// ---------- Popup Menus (Left-click toolbar dropdowns, Row ⋮ menu, & Right-click context menus) ----------

void UiShell::clamp_popup_menu(float win_w, float win_h) {
    float max_w = 216.0f;
    for (const auto& item : popup_.items) {
        if (item.separator) continue;
        const float lw = renderer_.measure_text(item.label, 12.5f, false);
        const float sw = item.shortcut.empty() ? 0.0f : renderer_.measure_text(item.shortcut, 11.0f, true) + 22.0f;
        max_w = std::max(max_w, lw + sw + 44.0f);
    }
    popup_.w = std::min(300.0f, std::ceil(max_w));
    const float mh = compute_popup_height(popup_);
    if (popup_.x + popup_.w > win_w - 8.0f) {
        popup_.x = std::max(8.0f, win_w - popup_.w - 8.0f);
    }
    if (popup_.y + mh > win_h - 8.0f) {
        popup_.y = std::max(8.0f, win_h - mh - 8.0f);
    }
}

void UiShell::open_new_menu(float x, float y) {
    if (popup_.open && popup_.tag == "new") {
        popup_.open = false;
        dirty_ = true;
        return;
    }
    const bool in_trash = is_trash_dir(active_pane().current_dir);
    popup_ = {};
    popup_.open = true;
    popup_.tag = "new";
    popup_.x = x;
    popup_.y = y;
    popup_.items = {
        {"new_folder", "New Folder", "Ctrl+Shift+N", false, in_trash, false, false},
        {"new_file", "New Text File", "", false, in_trash, false, false},
        {"new_script", "New Shell Script (.sh)", "", false, in_trash, false, false},
        {"", "", "", true, false, false, false},
        {"new_tab", "New Tab", "Ctrl+T", false, false, false, false},
        {"toggle_split", "Toggle Split Pane", "F3", false, false, tabs_[active_tab_].split_view, false},
    };
    clamp_popup_menu(static_cast<float>(wl_.logical_width()), static_cast<float>(wl_.logical_height()));
    dirty_ = true;
}

void UiShell::open_sort_menu(float x, float y) {
    if (popup_.open && popup_.tag == "sort") {
        popup_.open = false;
        dirty_ = true;
        return;
    }
    const auto& p = active_pane();
    popup_ = {};
    popup_.open = true;
    popup_.tag = "sort";
    popup_.x = x;
    popup_.y = y;
    popup_.items = {
        {"sort_name", "Name", "", false, false, p.sort_column == SortColumn::Name, false},
        {"sort_modified", "Date Modified", "", false, false, p.sort_column == SortColumn::Modified, false},
        {"sort_type", "Type", "", false, false, p.sort_column == SortColumn::Type, false},
        {"sort_size", "Size", "", false, false, p.sort_column == SortColumn::Size, false},
        {"sort_mode", "Permissions", "", false, false, p.sort_column == SortColumn::Permissions, false},
        {"sort_owner", "Owner", "", false, false, p.sort_column == SortColumn::Owner, false},
        {"", "", "", true, false, false, false},
        {"sort_asc", "Ascending (A → Z)", "", false, false, p.sort_ascending, false},
        {"sort_desc", "Descending (Z → A)", "", false, false, !p.sort_ascending, false},
        {"", "", "", true, false, false, false},
        {"toggle_folders_first", "Folders First", "", false, false, p.folders_first, false},
    };
    clamp_popup_menu(static_cast<float>(wl_.logical_width()), static_cast<float>(wl_.logical_height()));
    dirty_ = true;
}

void UiShell::open_options_menu(float x, float y) {
    if (popup_.open && popup_.tag == "options") {
        popup_.open = false;
        dirty_ = true;
        return;
    }
    const auto& p = active_pane();
    popup_ = {};
    popup_.open = true;
    popup_.tag = "options";
    popup_.x = x;
    popup_.y = y;
    popup_.items = {
        {"toggle_hidden", "Show Hidden Files", "Ctrl+H", false, false, p.show_hidden, false},
        {"toggle_single_click", "Single-Click to Open", "", false, false, single_click_open_, false},
        {"", "", "", true, false, false, false},
        {"toggle_tree", "Sidebar Folders Tree", "F7", false, false, show_folders_tree_, false},
        {"toggle_split", "Split View", "F3", false, false, tabs_[active_tab_].split_view, false},
        {"toggle_terminal", "Terminal Drawer", "F4", false, false, show_terminal_, false},
        {"toggle_inspector", "Inspector Panel", "F11", false, false, show_inspector_, false},
        {"", "", "", true, false, false, false},
        {"follow_system_theme", "Follow Desktop Theme", "", false, false, themes_.following_system(), false},
        {"toggle_light_dark", themes_.active().is_dark ? "Switch to Light Mode" : "Switch to Dark Mode", "", false, false, false, false},
        {"cycle_theme", "Next Color Theme (" + themes_.active().name + ")", "", false, false, false, false},
        {"reset_layout", "Reset Panel Sizes & Zoom", "", false, false, false, false},
        {"", "", "", true, false, false, false},
        {"open_trash", "Open Trash", "", false, false, false, false},
        {"empty_trash", cached_trash_count_ > 0
                            ? ("Empty Trash (" + std::to_string(cached_trash_count_) + ")")
                            : "Empty Trash",
         "", false, cached_trash_count_ == 0, false, true},
    };
    clamp_popup_menu(static_cast<float>(wl_.logical_width()), static_cast<float>(wl_.logical_height()));
    dirty_ = true;
}

void UiShell::open_entry_context_menu(float x, float y, size_t entry_idx) {
    const auto& p = active_pane();
    if (entry_idx >= p.entries.size()) return;
    const auto& e = p.entries[entry_idx];
    const bool in_trash = is_trash_dir(p.current_dir);

    popup_ = {};
    popup_.open = true;
    popup_.tag = "entry";
    popup_.x = x;
    popup_.y = y;
    popup_.target_entry_idx = entry_idx;

    if (in_trash) {
        popup_.items = {
            {"restore_trash", "Restore from Trash", "", false, false, false, false},
            {"inspect_entry", "Inspect Properties", "F11", false, false, false, false},
            {"", "", "", true, false, false, false},
            {"delete_trash_perm", "Delete Permanently", "Del", false, false, false, true},
            {"empty_trash", "Empty Trash", "", false, cached_trash_count_ == 0, false, true},
        };
    } else {
        popup_.items.push_back({"open_entry", e.is_dir ? "Open Folder" : "Open", "Enter", false, false, false, false});
        if (e.is_dir) {
            popup_.items.push_back({"open_in_new_tab", "Open in New Tab", "", false, false, false, false});
            popup_.items.push_back({"open_in_split", "Open in Split Pane", "", false, false, false, false});
        }
        popup_.items.push_back({"", "", "", true, false, false, false});
        popup_.items.push_back({"cut", "Cut", "Ctrl+X", false, false, false, false});
        popup_.items.push_back({"copy", "Copy", "Ctrl+C", false, false, false, false});
        popup_.items.push_back({"duplicate", "Duplicate", "Ctrl+D", false, false, false, false});
        popup_.items.push_back({"paste", "Paste Here", "Ctrl+V", false, clipboard_paths_.empty(), false, false});
        popup_.items.push_back({"copy_path", "Copy Full Path", "", false, false, false, false});
        popup_.items.push_back({"", "", "", true, false, false, false});
        popup_.items.push_back({"rename", "Rename", "F2", false, false, false, false});
        popup_.items.push_back({"inspect_entry", "Inspect Properties", "F11", false, false, false, false});
        popup_.items.push_back({"", "", "", true, false, false, false});
        popup_.items.push_back({"trash", "Move to Trash", "Del", false, false, false, true});
    }
    clamp_popup_menu(static_cast<float>(wl_.logical_width()), static_cast<float>(wl_.logical_height()));
    dirty_ = true;
}

void UiShell::open_background_context_menu(float x, float y) {
    const auto& p = active_pane();
    const bool in_trash = is_trash_dir(p.current_dir);

    popup_ = {};
    popup_.open = true;
    popup_.tag = "background";
    popup_.x = x;
    popup_.y = y;

    if (in_trash) {
        popup_.items = {
            {"refresh", "Refresh", "F5", false, false, false, false},
            {"select_all", "Select All", "Ctrl+A", false, p.entries.empty(), false, false},
            {"", "", "", true, false, false, false},
            {"restore_trash", "Restore Selected", "", false, p.selected_indices.empty(), false, false},
            {"empty_trash", "Empty Trash", "", false, cached_trash_count_ == 0, false, true},
        };
    } else {
        popup_.items = {
            {"new_folder", "New Folder", "Ctrl+Shift+N", false, false, false, false},
            {"new_file", "New Text File", "", false, false, false, false},
            {"", "", "", true, false, false, false},
            {"paste", "Paste", "Ctrl+V", false, clipboard_paths_.empty(), false, false},
            {"refresh", "Refresh", "F5", false, false, false, false},
            {"select_all", "Select All", "Ctrl+A", false, p.entries.empty(), false, false},
            {"", "", "", true, false, false, false},
            {"toggle_hidden", "Show Hidden Files", "Ctrl+H", false, false, p.show_hidden, false},
            {"sort_name", "Sort by Name", "", false, false, p.sort_column == SortColumn::Name, false},
            {"sort_modified", "Sort by Date Modified", "", false, false, p.sort_column == SortColumn::Modified, false},
            {"sort_size", "Sort by Size", "", false, false, p.sort_column == SortColumn::Size, false},
            {"", "", "", true, false, false, false},
            {"toggle_terminal", "Open Terminal Here", "F4", false, false, show_terminal_, false},
        };
    }
    clamp_popup_menu(static_cast<float>(wl_.logical_width()), static_cast<float>(wl_.logical_height()));
    dirty_ = true;
}

void UiShell::open_trash_sidebar_menu(float x, float y) {
    popup_ = {};
    popup_.open = true;
    popup_.tag = "trash_sidebar";
    popup_.x = x;
    popup_.y = y;
    popup_.items = {
        {"open_trash", "Open Trash", "", false, false, false, false},
        {"", "", "", true, false, false, false},
        {"empty_trash", cached_trash_count_ > 0
                            ? ("Empty Trash (" + std::to_string(cached_trash_count_) + ")")
                            : "Empty Trash",
         "", false, cached_trash_count_ == 0, false, true},
    };
    clamp_popup_menu(static_cast<float>(wl_.logical_width()), static_cast<float>(wl_.logical_height()));
    dirty_ = true;
}

void UiShell::open_device_sidebar_menu(float x, float y, size_t mount_idx) {
    if (mount_idx >= mounts_.size()) return;
    const auto& m = mounts_[mount_idx];
    popup_ = {};
    popup_.open = true;
    popup_.tag = "device_sidebar";
    popup_.x = x;
    popup_.y = y;
    popup_.target_entry_idx = mount_idx;
    if (m.mounted) {
        popup_.items.push_back({"device_open", "Open", "", false, false, false, false});
        if (m.target != "/" && !m.udisks_path.empty()) {
            popup_.items.push_back({"device_unmount", "Unmount", "", false, false, false, false});
        }
    } else {
        popup_.items.push_back({"device_open", "Mount & Open", "", false, m.udisks_path.empty(), false, false});
    }
    popup_.items.push_back({"", "", "", true, false, false, false});
    popup_.items.push_back({"device_refresh", "Refresh Devices", "", false, false, false, false});
    clamp_popup_menu(static_cast<float>(wl_.logical_width()), static_cast<float>(wl_.logical_height()));
    dirty_ = true;
}

void UiShell::execute_menu_action(const std::string& id) {
    auto& p = active_pane();
    const size_t target_idx = popup_.target_entry_idx;
    popup_.open = false;

    if (id == "new_folder") {
        create_new_folder_in_active();
    } else if (id == "new_file") {
        create_new_file_in_active();
    } else if (id == "new_script") {
        if (!is_trash_dir(p.current_dir)) {
            std::error_code ec;
            std::filesystem::path target = p.current_dir / "script.sh";
            for (int n = 2; std::filesystem::exists(target, ec); ++n) {
                target = p.current_dir / ("script-" + std::to_string(n) + ".sh");
            }
            std::ofstream ofs(target);
            if (ofs.is_open()) {
                ofs << "#!/usr/bin/env bash\nset -euo pipefail\n";
                ofs.close();
                chmod(target.c_str(), 0755);
                reload_active_directory();
                notify("Created " + target.filename().string());
            }
        }
    } else if (id == "new_tab") {
        create_new_tab();
    } else if (id == "toggle_split") {
        toggle_split_view();
    } else if (id == "toggle_tree") {
        toggle_folders_tree();
    } else if (id == "toggle_terminal") {
        toggle_terminal_drawer();
    } else if (id == "toggle_inspector") {
        toggle_inspector_panel();
    } else if (id == "toggle_hidden") {
        toggle_hidden_files();
    } else if (id == "toggle_single_click") {
        single_click_open_ = !single_click_open_;
        notify(single_click_open_ ? "Single-click open enabled" : "Double-click open enabled");
    } else if (id == "follow_system_theme") {
        themes_.set_follow_system(true);
        themes_.apply_desktop_theme(xdg_.query_desktop_theme(), xdg_.config_home(), xdg_.cache_home());
        notify("Following desktop theme: " + themes_.active().name);
    } else if (id == "toggle_light_dark") {
        toggle_light_dark();
    } else if (id == "cycle_theme") {
        cycle_theme();
    } else if (id == "reset_layout") {
        layout_ = LayoutMetrics{};
        notify("Reset panel sizes & zoom");
    } else if (id == "open_trash") {
        auto trash_files = xdg_.ensure_trash_files_dir();
        navigate_to(p, trash_files);
    } else if (id == "empty_trash") {
        empty_trash_now();
    } else if (id == "restore_trash") {
        restore_selected_from_trash();
    } else if (id == "delete_trash_perm") {
        delete_selected_from_trash();
    } else if (id == "sort_name") {
        p.sort_column = SortColumn::Name;
        sort_entries(p);
    } else if (id == "sort_modified") {
        p.sort_column = SortColumn::Modified;
        sort_entries(p);
    } else if (id == "sort_type") {
        p.sort_column = SortColumn::Type;
        sort_entries(p);
    } else if (id == "sort_size") {
        p.sort_column = SortColumn::Size;
        sort_entries(p);
    } else if (id == "sort_mode") {
        p.sort_column = SortColumn::Permissions;
        sort_entries(p);
    } else if (id == "sort_owner") {
        p.sort_column = SortColumn::Owner;
        sort_entries(p);
    } else if (id == "sort_asc") {
        p.sort_ascending = true;
        sort_entries(p);
    } else if (id == "sort_desc") {
        p.sort_ascending = false;
        sort_entries(p);
    } else if (id == "toggle_folders_first") {
        p.folders_first = !p.folders_first;
        sort_entries(p);
    } else if (id == "open_entry") {
        const size_t idx = target_idx < p.entries.size()
                               ? target_idx
                               : (p.selected_indices.empty() ? static_cast<size_t>(-1) : p.selected_indices[0]);
        if (idx < p.entries.size()) {
            const auto entry = p.entries[idx];
            if (entry.is_dir) navigate_to(p, entry.full_path);
            else xdg_.launch_file(entry.full_path);
        }
    } else if (id == "open_in_new_tab") {
        if (target_idx < p.entries.size() && p.entries[target_idx].is_dir) {
            create_new_tab(p.entries[target_idx].full_path);
        }
    } else if (id == "open_in_split") {
        if (target_idx < p.entries.size() && p.entries[target_idx].is_dir) {
            const auto target_dir = p.entries[target_idx].full_path;
            auto& tab = tabs_[active_tab_];
            tab.split_view = true;
            tab.secondary_active = true;
            navigate_to(tab.secondary, target_dir);
        }
    } else if (id == "cut") {
        copy_selected(true);
    } else if (id == "copy") {
        copy_selected(false);
    } else if (id == "duplicate") {
        duplicate_selected();
    } else if (id == "paste") {
        paste_clipboard();
    } else if (id == "copy_path") {
        const size_t idx = target_idx < p.entries.size()
                               ? target_idx
                               : (p.selected_indices.empty() ? static_cast<size_t>(-1) : p.selected_indices[0]);
        if (idx < p.entries.size()) {
            const std::string full = p.entries[idx].full_path.string();
            wl_.copy_to_clipboard("text/plain;charset=utf-8", full);
            notify("Copied path: " + full);
        }
    } else if (id == "rename") {
        if (target_idx < p.entries.size()) p.selected_indices = {target_idx};
        start_rename_selected();
    } else if (id == "inspect_entry") {
        if (target_idx < p.entries.size()) p.selected_indices = {target_idx};
        show_inspector_ = true;
    } else if (id == "trash") {
        trash_selected();
    } else if (id == "refresh") {
        refresh_mounts();
        reload_active_directory();
        notify("Refreshed " + p.current_dir.string());
    } else if (id == "device_open") {
        activate_mount(target_idx);
    } else if (id == "device_unmount") {
        if (target_idx < mounts_.size()) {
            const auto mp = mounts_[target_idx];
            std::string err;
            if (vfs_.unmount_device(mp, err)) {
                if (mp.mounted && !mp.target.empty() && p.current_dir.string().rfind(mp.target.string(), 0) == 0) {
                    navigate_to(p, xdg_.user_dirs().home);
                }
                refresh_mounts();
                notify("Unmounted " + (mp.label.empty() ? mp.device : mp.label));
            } else {
                notify("Unmount failed: " + err);
            }
        }
    } else if (id == "device_refresh") {
        refresh_mounts();
        notify("Refreshed storage devices (" + std::to_string(mounts_.size()) + ")");
    } else if (id == "select_all") {
        p.selected_indices = filtered_entry_indices(p);
    }
    dirty_ = true;
}

DragTarget UiShell::hit_test_splitter(float px, float py, float win_w, float win_h) const {
    const float body_y = kCommandBarH + kBreadcrumbH;
    const float term_h = show_terminal_ ? layout_.terminal_height : 0.0f;
    const float body_h = std::max(0.0f, win_h - body_y - kStatusBarH - term_h);
    const float insp_w = show_inspector_ ? layout_.inspector_width : 0.0f;
    const float content_w = std::max(0.0f, win_w - layout_.sidebar_width - insp_w);

    if (std::abs(px - layout_.sidebar_width) <= 4.0f && py >= body_y && py <= win_h - kStatusBarH) {
        return DragTarget::SidebarBorder;
    }
    if (show_inspector_ && std::abs(px - (win_w - insp_w)) <= 4.0f && py >= body_y && py <= win_h - kStatusBarH) {
        return DragTarget::InspectorBorder;
    }
    if (tabs_[active_tab_].split_view) {
        const float split_x = layout_.sidebar_width + content_w * layout_.split_ratio;
        if (std::abs(px - split_x) <= 4.0f && py >= body_y && py <= body_y + body_h) {
            return DragTarget::SplitPaneDivider;
        }
    }
    if (show_terminal_ && std::abs(py - (body_y + body_h)) <= 4.0f &&
        px >= layout_.sidebar_width && px <= win_w - insp_w) {
        return DragTarget::TerminalBorder;
    }
    return DragTarget::None;
}

void UiShell::handle_pointer(const wayland::PointerEvent& ev) {
    const float w = static_cast<float>(wl_.logical_width());
    const float h = static_cast<float>(wl_.logical_height());
    const float px = static_cast<float>(ev.x);
    const float py = static_cast<float>(ev.y);

    if (ev.kind == wayland::PointerEvent::Kind::Leave) {
        hover_x_ = -1.0f;
        hover_y_ = -1.0f;
        dirty_ = true;
        return;
    }

    if (ev.kind == wayland::PointerEvent::Kind::Enter ||
        ev.kind == wayland::PointerEvent::Kind::Motion) {
        hover_x_ = px;
        hover_y_ = py;

        if (active_drag_ != DragTarget::None) {
            const float dx = static_cast<float>(ev.x - drag_last_x_);
            const float dy = static_cast<float>(ev.y - drag_last_y_);
            drag_last_x_ = ev.x;
            drag_last_y_ = ev.y;

            if (active_drag_ == DragTarget::SidebarBorder) {
                layout_.sidebar_width = std::clamp(layout_.sidebar_width + dx, 176.0f, 420.0f);
            } else if (active_drag_ == DragTarget::InspectorBorder) {
                layout_.inspector_width = std::clamp(layout_.inspector_width - dx, 210.0f, 520.0f);
            } else if (active_drag_ == DragTarget::TerminalBorder) {
                layout_.terminal_height = std::clamp(layout_.terminal_height - dy, 120.0f, 480.0f);
            } else if (active_drag_ == DragTarget::SplitPaneDivider) {
                const float insp_w = show_inspector_ ? layout_.inspector_width : 0.0f;
                const float content_w = std::max(1.0f, w - layout_.sidebar_width - insp_w);
                layout_.split_ratio = std::clamp(layout_.split_ratio + dx / content_w, 0.2f, 0.8f);
            } else if (active_drag_ == DragTarget::ZoomSlider) {
                const auto sl = layout_status_bar(w, h, renderer_, themes_.active().name);
                const float frac = std::clamp((px - sl.zoom_track.x) / std::max(1.0f, sl.zoom_track.w), 0.0f, 1.0f);
                layout_.zoom_level = 0.8f + frac * 0.8f;
            } else if (active_drag_ == DragTarget::FileDrag) {
                drag_cursor_x_ = px;
                drag_cursor_y_ = py;
                drag_is_copy_ = wayland::has_mod(ev.mods, wayland::Modifiers::Ctrl);
                wl_.set_cursor("grabbing");
            }
            dirty_ = true;
            return;
        }

        // Transition a held left-click on a file row into an active drag after 6px movement
        if (drag_press_pending_ && !drag_paths_.empty()) {
            const float dist = std::hypot(px - drag_origin_x_, py - drag_origin_y_);
            if (dist >= 6.0f) {
                drag_press_pending_ = false;
                drag_active_ = true;
                drag_external_ = false;
                drag_cursor_x_ = px;
                drag_cursor_y_ = py;
                drag_is_copy_ = wayland::has_mod(ev.mods, wayland::Modifiers::Ctrl);

                std::vector<std::string> str_paths;
                str_paths.reserve(drag_paths_.size());
                for (const auto& p : drag_paths_) str_paths.push_back(p.string());

                if (!wl_.start_file_drag(str_paths, drag_press_serial_)) {
                    // Compositor has no wl_data_device: use smooth in-app pointer drag fallback
                    active_drag_ = DragTarget::FileDrag;
                    wl_.set_cursor("grabbing");
                }
                dirty_ = true;
                return;
            }
        }

        if (popup_.open) {
            wl_.set_cursor("left_ptr");
            dirty_ = true;
            return;
        }

        const DragTarget hit = hit_test_splitter(px, py, w, h);
        if (hit == DragTarget::SidebarBorder || hit == DragTarget::InspectorBorder ||
            hit == DragTarget::SplitPaneDivider) {
            wl_.set_cursor("ew-resize");
        } else if (hit == DragTarget::TerminalBorder) {
            wl_.set_cursor("ns-resize");
        } else {
            wl_.set_cursor("left_ptr");
        }
        dirty_ = true;
        return;
    }

    // Helper: compute file pane hit entry & row-menu button for both BTN_LEFT and BTN_RIGHT
    auto hit_test_file_pane = [&](bool update_active_pane, size_t& out_entry_idx,
                                  bool& out_hit_row_menu, render::Rect& out_menu_anchor,
                                  bool& out_in_pane, bool& out_in_trash_banner,
                                  TrashBannerLayout& out_banner) {
        out_entry_idx = static_cast<size_t>(-1);
        out_hit_row_menu = false;
        out_in_pane = false;
        out_in_trash_banner = false;

        const float body_y = kCommandBarH + kBreadcrumbH;
        const float term_h = show_terminal_ ? layout_.terminal_height : 0.0f;
        const float body_h = std::max(0.0f, h - body_y - kStatusBarH - term_h);
        const float insp_w = show_inspector_ ? layout_.inspector_width : 0.0f;
        const float content_x = layout_.sidebar_width + 1.0f;
        const float content_w = std::max(0.0f, w - content_x - insp_w);

        if (px < content_x || px > content_x + content_w || py < body_y || py > body_y + body_h) {
            return;
        }
        out_in_pane = true;

        auto& tab = tabs_[active_tab_];
        float pane_x = content_x;
        float pane_w = content_w;
        if (tab.split_view) {
            const float left_w = std::floor(content_w * layout_.split_ratio);
            const float split_x = content_x + left_w;
            const bool is_sec = (px > split_x);
            if (update_active_pane) tab.secondary_active = is_sec;
            if (is_sec) {
                pane_x = split_x + 1.0f;
                pane_w = std::max(0.0f, content_w - left_w - 1.0f);
            } else {
                pane_w = left_w;
            }
        }

        const auto& pane = active_pane();
        const bool in_trash = is_trash_dir(pane.current_dir);
        float top_y = body_y;
        if (in_trash) {
            out_banner = layout_trash_banner(pane_x, body_y, pane_w, renderer_);
            if (py < body_y + kTrashBannerH) {
                out_in_trash_banner = true;
                return;
            }
            top_y += kTrashBannerH;
        }

        const auto visible = filtered_entry_indices(pane);
        const auto& th = themes_.active();

        if (pane.view_mode == ViewMode::Details) {
            if (py < top_y + kColHeaderH) return;
            const float row_h = std::round(th.row_height * layout_.zoom_level);
            const float list_y = top_y + kColHeaderH;
            const float list_h = std::max(0.0f, (body_y + body_h) - list_y - 2.0f);
            const float content_h = static_cast<float>(visible.size()) * row_h + 8.0f;
            const float row_right_pad = (content_h > list_h) ? 14.0f : 6.0f;
            const float rel_y = (py - (list_y + 4.0f)) + pane.scroll_offset;
            if (rel_y >= 0.0f) {
                const size_t vis_i = static_cast<size_t>(rel_y / row_h);
                if (vis_i < visible.size()) {
                    out_entry_idx = visible[vis_i];
                    const float row_y = list_y + 4.0f + static_cast<float>(vis_i) * row_h - pane.scroll_offset;
                    const render::Rect menu_btn{pane_x + pane_w - row_right_pad - 26.0f,
                                                row_y + std::round((row_h - 22.0f) * 0.5f),
                                                22.0f, 22.0f};
                    if (menu_btn.contains(px, py)) {
                        out_hit_row_menu = true;
                        out_menu_anchor = menu_btn;
                    }
                }
            }
        } else if (pane.view_mode == ViewMode::Icons) {
            const float card_w = std::round(104.0f * layout_.zoom_level);
            const float card_h = std::round(94.0f * layout_.zoom_level);
            const float gap = 8.0f;
            const int cols = std::max(1, static_cast<int>((pane_w - 24.0f + gap) / (card_w + gap)));
            const float rx = px - (pane_x + 12.0f);
            const float ry = (py - (top_y + 12.0f)) + pane.scroll_offset;
            if (rx >= 0.0f && ry >= 0.0f) {
                const int col = static_cast<int>(rx / (card_w + gap));
                const int row = static_cast<int>(ry / (card_h + gap));
                if (col < cols) {
                    const size_t vis_i = static_cast<size_t>(row * cols + col);
                    if (vis_i < visible.size()) {
                        out_entry_idx = visible[vis_i];
                        const float cx = pane_x + 12.0f + static_cast<float>(col) * (card_w + gap);
                        const float cy = top_y + 12.0f + static_cast<float>(row) * (card_h + gap) - pane.scroll_offset;
                        const render::Rect menu_btn{cx + card_w - 24.0f, cy + 4.0f, 20.0f, 20.0f};
                        if (menu_btn.contains(px, py)) {
                            out_hit_row_menu = true;
                            out_menu_anchor = menu_btn;
                        }
                    }
                }
            }
        } else if (pane.view_mode == ViewMode::Compact) {
            const float col_w = std::round(210.0f * layout_.zoom_level);
            const float row_h = std::round(26.0f * layout_.zoom_level);
            const int cols = std::max(1, static_cast<int>((pane_w - 20.0f) / col_w));
            const float rx = px - (pane_x + 10.0f);
            const float ry = (py - (top_y + 8.0f)) + pane.scroll_offset;
            if (rx >= 0.0f && ry >= 0.0f) {
                const int col = std::min(cols - 1, static_cast<int>(rx / col_w));
                const int row = static_cast<int>(ry / row_h);
                const size_t vis_i = static_cast<size_t>(row * cols + col);
                if (vis_i < visible.size()) {
                    out_entry_idx = visible[vis_i];
                    const float cx = pane_x + 10.0f + static_cast<float>(col) * col_w;
                    const float cy = top_y + 8.0f + static_cast<float>(row) * row_h - pane.scroll_offset;
                    const render::Rect menu_btn{cx + col_w - 28.0f, cy + std::round((row_h - 20.0f) * 0.5f), 20.0f, 20.0f};
                    if (menu_btn.contains(px, py)) {
                        out_hit_row_menu = true;
                        out_menu_anchor = menu_btn;
                    }
                }
            }
        } else {  // Tiles
            const float card_w = std::round(240.0f * layout_.zoom_level);
            const float card_h = std::round(56.0f * layout_.zoom_level);
            const float gap = 8.0f;
            const int cols = std::max(1, static_cast<int>((pane_w - 24.0f + gap) / (card_w + gap)));
            const float rx = px - (pane_x + 12.0f);
            const float ry = (py - (top_y + 12.0f)) + pane.scroll_offset;
            if (rx >= 0.0f && ry >= 0.0f) {
                const int col = static_cast<int>(rx / (card_w + gap));
                const int row = static_cast<int>(ry / (card_h + gap));
                if (col < cols) {
                    const size_t vis_i = static_cast<size_t>(row * cols + col);
                    if (vis_i < visible.size()) {
                        out_entry_idx = visible[vis_i];
                        const float cx = pane_x + 12.0f + static_cast<float>(col) * (card_w + gap);
                        const float cy = top_y + 12.0f + static_cast<float>(row) * (card_h + gap) - pane.scroll_offset;
                        const render::Rect menu_btn{cx + card_w - 26.0f, cy + 6.0f, 20.0f, 20.0f};
                        if (menu_btn.contains(px, py)) {
                            out_hit_row_menu = true;
                            out_menu_anchor = menu_btn;
                        }
                    }
                }
            }
        }
    };

    // ----- RIGHT CLICK (BTN_RIGHT = 273): Context Menus -----
    if (ev.kind == wayland::PointerEvent::Kind::Button && ev.button == 273 /* BTN_RIGHT */) {
        if (!ev.pressed) return;
        focus_input_ = FocusInput::None;

        // Sidebar Trash & Devices right-click
        const float body_y = kCommandBarH + kBreadcrumbH;
        if (px < layout_.sidebar_width && py >= body_y + 42.0f && py <= h - kStatusBarH && !show_folders_tree_) {
            float ty = body_y + 46.0f - sidebar_scroll_offset_ + 20.0f +
                       static_cast<float>(tabs_.size()) * 28.0f + 12.0f + 20.0f;
            for (const auto& place : build_places(xdg_.user_dirs(), xdg_)) {
                if (place.is_trash && py >= ty && py <= ty + 26.0f) {
                    open_trash_sidebar_menu(px, py);
                    return;
                }
                ty += 28.0f;
            }
            if (!mounts_.empty()) {
                ty += 12.0f + 20.0f;
                for (size_t i = 0; i < mounts_.size(); ++i) {
                    if (py >= ty && py <= ty + 48.0f) {
                        open_device_sidebar_menu(px, py, i);
                        return;
                    }
                    ty += 52.0f;
                }
            }
            popup_.open = false;
            dirty_ = true;
            return;
        }

        size_t hit_idx = static_cast<size_t>(-1);
        bool hit_row_menu = false;
        render::Rect menu_anchor{};
        bool in_pane = false;
        bool in_trash_banner = false;
        TrashBannerLayout banner{};
        hit_test_file_pane(true, hit_idx, hit_row_menu, menu_anchor, in_pane, in_trash_banner, banner);

        if (in_pane && !in_trash_banner) {
            auto& pane = active_pane();
            if (hit_idx < pane.entries.size()) {
                const bool already_selected =
                    std::find(pane.selected_indices.begin(), pane.selected_indices.end(), hit_idx) !=
                    pane.selected_indices.end();
                if (!already_selected) {
                    pane.selected_indices = {hit_idx};
                }
                open_entry_context_menu(px, py, hit_idx);
            } else {
                open_background_context_menu(px, py);
            }
        } else {
            popup_.open = false;
            dirty_ = true;
        }
        return;
    }

    // ----- LEFT CLICK (BTN_LEFT = 272) -----
    if (ev.kind == wayland::PointerEvent::Kind::Button && ev.button == 272 /* BTN_LEFT */) {
        if (!ev.pressed) {
            if (active_drag_ == DragTarget::FileDrag && !drag_paths_.empty()) {
                const auto paths = drag_paths_;
                const bool copy_mode = wayland::has_mod(ev.mods, wayland::Modifiers::Ctrl);
                clear_drag_state();
                wl_.set_cursor("left_ptr");
                perform_file_drop(paths, px, py, copy_mode);
                return;
            }
            drag_press_pending_ = false;
            if (!drag_active_) drag_paths_.clear();
            active_drag_ = DragTarget::None;
            return;
        }

        // 0. If a popup menu is open, handle menu item click or dismiss
        if (popup_.open) {
            const float mh = compute_popup_height(popup_);
            const render::Rect menu_rect{popup_.x, popup_.y, popup_.w, mh};
            if (menu_rect.contains(px, py)) {
                float iy = popup_.y + kMenuPadY;
                for (const auto& item : popup_.items) {
                    if (item.separator) {
                        iy += kMenuSepH;
                        continue;
                    }
                    if (py >= iy && py <= iy + kMenuItemH) {
                        if (!item.disabled) {
                            execute_menu_action(item.id);
                        }
                        return;
                    }
                    iy += kMenuItemH;
                }
                return;
            }
            // Clicked outside menu: close it (if on command bar dropdown button, allow immediate switch below)
            const std::string prev_tag = popup_.tag;
            popup_.open = false;
            dirty_ = true;
            if (py > kCommandBarH) return;
            // On command bar, let the user switch straight from New -> Sort -> Options seamlessly
            const auto cmd = layout_command_bar(w, renderer_, tabs_[active_tab_], active_pane(),
                                                !clipboard_paths_.empty(), vfs_.can_undo(),
                                                is_trash_dir(active_pane().current_dir),
                                                show_terminal_, show_inspector_, popup_);
            for (const auto& b : cmd.buttons) {
                if (!b.has_dropdown || !b.rect.contains(px, py)) continue;
                if (b.action == CmdAction::NewMenu && prev_tag != "new") open_new_menu(b.rect.x, kCommandBarH + 2.0f);
                else if (b.action == CmdAction::SortMenu && prev_tag != "sort") open_sort_menu(b.rect.x, kCommandBarH + 2.0f);
                else if (b.action == CmdAction::OptionsMenu && prev_tag != "options") open_options_menu(b.rect.x, kCommandBarH + 2.0f);
                return;
            }
            return;
        }

        active_drag_ = hit_test_splitter(px, py, w, h);
        drag_last_x_ = ev.x;
        drag_last_y_ = ev.y;
        if (active_drag_ != DragTarget::None) return;

        // Commit inline rename if clicking away
        if (focus_input_ == FocusInput::RenameRow) {
            commit_rename();
        }

        // 1. Command Bar hits
        if (py <= kCommandBarH) {
            focus_input_ = FocusInput::None;
            const auto cmd = layout_command_bar(w, renderer_, tabs_[active_tab_], active_pane(),
                                                !clipboard_paths_.empty(), vfs_.can_undo(),
                                                is_trash_dir(active_pane().current_dir),
                                                show_terminal_, show_inspector_, popup_);
            for (const auto& b : cmd.buttons) {
                if (b.disabled || !b.rect.contains(px, py)) continue;
                switch (b.action) {
                    case CmdAction::NewMenu: open_new_menu(b.rect.x, kCommandBarH + 2.0f); break;
                    case CmdAction::SortMenu: open_sort_menu(b.rect.x, kCommandBarH + 2.0f); break;
                    case CmdAction::OptionsMenu: open_options_menu(b.rect.x, kCommandBarH + 2.0f); break;
                    case CmdAction::Cut: copy_selected(true); break;
                    case CmdAction::Copy: copy_selected(false); break;
                    case CmdAction::Paste: paste_clipboard(); break;
                    case CmdAction::Trash: trash_selected(); break;
                    case CmdAction::Undo: {
                        std::string err;
                        if (vfs_.undo(err)) { reload_active_directory(); notify("Undid last action"); }
                        break;
                    }
                    case CmdAction::ViewDetails: active_pane().view_mode = ViewMode::Details; dirty_ = true; break;
                    case CmdAction::ViewIcons: active_pane().view_mode = ViewMode::Icons; dirty_ = true; break;
                    case CmdAction::ViewCompact: active_pane().view_mode = ViewMode::Compact; dirty_ = true; break;
                    case CmdAction::ViewTiles: active_pane().view_mode = ViewMode::Tiles; dirty_ = true; break;
                    case CmdAction::Hidden: toggle_hidden_files(); break;
                    case CmdAction::Split: toggle_split_view(); break;
                    case CmdAction::Terminal: toggle_terminal_drawer(); break;
                    case CmdAction::Inspector: toggle_inspector_panel(); break;
                }
                return;
            }
            return;
        }

        // 2. Navigation / Breadcrumb / Search Bar hits
        if (py > kCommandBarH && py <= kCommandBarH + kBreadcrumbH) {
            const auto nl = layout_nav_bar(w);
            auto& p = active_pane();
            if (nl.back_btn.contains(px, py)) {
                focus_input_ = FocusInput::None;
                if (!p.back_history.empty()) {
                    auto prev = p.back_history.back();
                    p.back_history.pop_back();
                    p.forward_history.push_back(p.current_dir);
                    p.current_dir = prev;
                    p.selected_indices.clear();
                    p.scroll_offset = 0.0f;
                    tabs_[active_tab_].title =
                        is_trash_dir(prev) ? "Trash" : (prev.filename().empty() ? "/" : prev.filename().string());
                    wl_.set_title(tabs_[active_tab_].title + " — Waytzar");
                    reload_active_directory();
                }
                return;
            }
            if (nl.fwd_btn.contains(px, py)) {
                focus_input_ = FocusInput::None;
                if (!p.forward_history.empty()) {
                    auto nxt = p.forward_history.back();
                    p.forward_history.pop_back();
                    p.back_history.push_back(p.current_dir);
                    p.current_dir = nxt;
                    p.selected_indices.clear();
                    p.scroll_offset = 0.0f;
                    tabs_[active_tab_].title =
                        is_trash_dir(nxt) ? "Trash" : (nxt.filename().empty() ? "/" : nxt.filename().string());
                    wl_.set_title(tabs_[active_tab_].title + " — Waytzar");
                    reload_active_directory();
                }
                return;
            }
            if (nl.up_btn.contains(px, py)) {
                focus_input_ = FocusInput::None;
                if (p.current_dir.has_parent_path() && p.current_dir != p.current_dir.parent_path()) {
                    navigate_to(p, p.current_dir.parent_path());
                }
                return;
            }
            if (nl.refresh_btn.contains(px, py)) {
                focus_input_ = FocusInput::None;
                refresh_mounts();
                reload_active_directory();
                notify("Refreshed " + p.current_dir.string());
                return;
            }
            if (nl.search_box.contains(px, py)) {
                if (!p.filter_query.empty() && nl.search_clear_btn.contains(px, py)) {
                    p.filter_query.clear();
                } else {
                    focus_input_ = FocusInput::SearchFilter;
                }
                dirty_ = true;
                return;
            }
            if (nl.address_box.contains(px, py)) {
                if (focus_input_ != FocusInput::AddressBar) {
                    const auto segs = layout_breadcrumbs(p.current_dir, nl.address_box, renderer_);
                    for (const auto& s : segs) {
                        if (s.rect.contains(px, py)) {
                            navigate_to(p, s.target);
                            return;
                        }
                    }
                    focus_input_ = FocusInput::AddressBar;
                    path_draft_ = p.current_dir.string();
                    dirty_ = true;
                }
                return;
            }
            focus_input_ = FocusInput::None;
            dirty_ = true;
            return;
        }

        // 3. Bottom Status Bar hits
        if (py >= h - kStatusBarH) {
            focus_input_ = FocusInput::None;
            const auto sl = layout_status_bar(w, h, renderer_, themes_.active().name);
            if (sl.light_dark_btn.contains(px, py)) {
                toggle_light_dark();
                return;
            }
            if (sl.theme_btn.contains(px, py)) {
                cycle_theme();
                return;
            }
            if (sl.zoom_out_btn.contains(px, py)) {
                layout_.zoom_level = std::max(0.8f, layout_.zoom_level - 0.1f);
                dirty_ = true;
                return;
            }
            if (sl.zoom_in_btn.contains(px, py)) {
                layout_.zoom_level = std::min(1.6f, layout_.zoom_level + 0.1f);
                dirty_ = true;
                return;
            }
            if (sl.zoom_track.contains(px, py)) {
                const float frac = std::clamp((px - sl.zoom_track.x) / std::max(1.0f, sl.zoom_track.w), 0.0f, 1.0f);
                layout_.zoom_level = 0.8f + frac * 0.8f;
                active_drag_ = DragTarget::ZoomSlider;
                dirty_ = true;
                return;
            }
            return;
        }

        focus_input_ = FocusInput::None;
        const float body_y = kCommandBarH + kBreadcrumbH;

        // 4. Sidebar clicks
        if (px < layout_.sidebar_width && py >= body_y && py <= h - kStatusBarH) {
            const render::Rect seg_box{10.0f, body_y + 10.0f, layout_.sidebar_width - 20.0f, 26.0f};
            if (seg_box.contains(px, py)) {
                const bool clicked_tree = px >= seg_box.x + seg_box.w * 0.5f;
                if (show_folders_tree_ != clicked_tree) {
                    show_folders_tree_ = clicked_tree;
                    sidebar_scroll_offset_ = 0.0f;
                    dirty_ = true;
                }
                return;
            }

            if (py < body_y + 42.0f) return;

            float ty = body_y + 46.0f - sidebar_scroll_offset_;
            const render::Rect add_tab_btn{layout_.sidebar_width - 28.0f, ty - 2.0f, 18.0f, 18.0f};
            if (add_tab_btn.contains(px, py)) {
                create_new_tab();
                return;
            }
            ty += 20.0f;
            for (size_t i = 0; i < tabs_.size(); ++i) {
                if (py >= ty && py <= ty + 26.0f) {
                    if (tabs_.size() > 1 && px >= layout_.sidebar_width - 30.0f) {
                        close_tab(i);
                    } else {
                        active_tab_ = i;
                        reload_active_directory();
                    }
                    return;
                }
                ty += 28.0f;
            }
            ty += 12.0f;

            if (show_folders_tree_) {
                std::vector<std::filesystem::path> tree_nodes = {
                    std::filesystem::path("/"),
                    xdg_.user_dirs().home.parent_path(),
                    xdg_.user_dirs().home,
                };
                for (const auto& place : build_places(xdg_.user_dirs(), xdg_)) {
                    if (place.target != xdg_.user_dirs().home) tree_nodes.push_back(place.target);
                }
                for (const auto& p : tree_nodes) {
                    if (py >= ty && py <= ty + 25.0f) {
                        if (is_trash_dir(p)) {
                            navigate_to(active_pane(), xdg_.ensure_trash_files_dir());
                        } else {
                            navigate_to(active_pane(), p);
                        }
                        return;
                    }
                    ty += 26.0f;
                }
                return;
            }

            // Places section
            ty += 20.0f;
            for (const auto& place : build_places(xdg_.user_dirs(), xdg_)) {
                if (py >= ty && py <= ty + 26.0f) {
                    if (place.is_trash) {
                        const render::Rect trash_menu_btn{layout_.sidebar_width - 32.0f, ty + 3.0f, 20.0f, 20.0f};
                        if (trash_menu_btn.contains(px, py)) {
                            open_trash_sidebar_menu(trash_menu_btn.x, trash_menu_btn.y + trash_menu_btn.h + 4.0f);
                            return;
                        }
                        auto trash_files = xdg_.ensure_trash_files_dir();
                        navigate_to(active_pane(), trash_files);
                        return;
                    }
                    std::error_code ec;
                    if (std::filesystem::is_directory(place.target, ec)) {
                        navigate_to(active_pane(), place.target);
                    } else {
                        notify(place.label + " folder does not exist");
                    }
                    return;
                }
                ty += 28.0f;
            }

            if (!mounts_.empty()) {
                ty += 12.0f;
                ty += 20.0f;
                for (size_t i = 0; i < mounts_.size(); ++i) {
                    if (py >= ty && py <= ty + 48.0f) {
                        activate_mount(i);
                        return;
                    }
                    ty += 52.0f;
                }
            }
            return;
        }

        // 5. File pane clicks (including Trash Banner buttons, Column Headers, Row ⋮ menu, and Rows)
        size_t hit_entry_idx = static_cast<size_t>(-1);
        bool hit_row_menu = false;
        render::Rect menu_anchor{};
        bool in_pane = false;
        bool in_trash_banner = false;
        TrashBannerLayout banner{};
        hit_test_file_pane(true, hit_entry_idx, hit_row_menu, menu_anchor, in_pane, in_trash_banner, banner);

        if (!in_pane) return;

        auto& tab = tabs_[active_tab_];
        auto& pane = active_pane();
        const bool in_trash = is_trash_dir(pane.current_dir);

        if (in_trash_banner) {
            if (banner.empty_btn.contains(px, py) && cached_trash_count_ > 0) {
                empty_trash_now();
            } else if (banner.restore_btn.contains(px, py) && !pane.selected_indices.empty()) {
                restore_selected_from_trash();
            }
            return;
        }

        // Column header sorting in Details mode
        const float top_y = body_y + (in_trash ? kTrashBannerH : 0.0f);
        if (pane.view_mode == ViewMode::Details && py < top_y + kColHeaderH) {
            const float insp_w = show_inspector_ ? layout_.inspector_width : 0.0f;
            const float content_x = layout_.sidebar_width + 1.0f;
            const float content_w = std::max(0.0f, w - content_x - insp_w);
            float pane_x = content_x;
            float pane_w = content_w;
            if (tab.split_view) {
                const float left_w = std::floor(content_w * layout_.split_ratio);
                if (tab.secondary_active) {
                    pane_x = content_x + left_w + 1.0f;
                    pane_w = std::max(0.0f, content_w - left_w - 1.0f);
                } else {
                    pane_w = left_w;
                }
            }
            const bool show_owner = pane_w >= 580.0f;
            const bool show_mode = pane_w >= 380.0f;
            const bool show_size = pane_w >= 470.0f;
            const bool show_type = pane_w >= 800.0f;
            const bool show_mod = pane_w >= 680.0f;

            float rx = pane_x + pane_w - 38.0f;
            SortColumn clicked = SortColumn::Name;
            if (show_owner) {
                if (px >= rx - 88.0f) clicked = SortColumn::Owner;
                rx -= 94.0f;
            }
            if (clicked == SortColumn::Name && show_mode) {
                if (px >= rx - 88.0f) clicked = SortColumn::Permissions;
                rx -= 94.0f;
            }
            if (clicked == SortColumn::Name && show_size) {
                if (px >= rx - 76.0f) clicked = SortColumn::Size;
                rx -= 82.0f;
            }
            if (clicked == SortColumn::Name && show_type) {
                if (px >= rx - 102.0f) clicked = SortColumn::Type;
                rx -= 108.0f;
            }
            if (clicked == SortColumn::Name && show_mod) {
                if (px >= rx - 126.0f) clicked = SortColumn::Modified;
            }

            if (pane.sort_column == clicked) {
                pane.sort_ascending = !pane.sort_ascending;
            } else {
                pane.sort_column = clicked;
                pane.sort_ascending = true;
            }
            sort_entries(pane);
            dirty_ = true;
            return;
        }

        if (hit_entry_idx < pane.entries.size()) {
            // Left-clicked the row's ⋮ action button -> open floating action menu right away!
            if (hit_row_menu) {
                const bool already_sel =
                    std::find(pane.selected_indices.begin(), pane.selected_indices.end(), hit_entry_idx) !=
                    pane.selected_indices.end();
                if (!already_sel) pane.selected_indices = {hit_entry_idx};
                open_entry_context_menu(menu_anchor.x, menu_anchor.y + menu_anchor.h + 4.0f, hit_entry_idx);
                return;
            }

            // Ctrl+click toggles multi-selection
            if (wayland::has_mod(ev.mods, wayland::Modifiers::Ctrl)) {
                auto it = std::find(pane.selected_indices.begin(), pane.selected_indices.end(), hit_entry_idx);
                if (it != pane.selected_indices.end()) pane.selected_indices.erase(it);
                else pane.selected_indices.push_back(hit_entry_idx);
                dirty_ = true;
                return;
            }

            const uint64_t t_ms = now_ms();
            const bool is_double_click =
                (hit_entry_idx == last_click_idx_) &&
                (tab.secondary_active == last_click_secondary_) &&
                (t_ms - last_click_ms_ <= kDoubleClickMs);
            last_click_ms_ = t_ms;
            last_click_idx_ = hit_entry_idx;
            last_click_secondary_ = tab.secondary_active;

            if ((is_double_click || single_click_open_) && !in_trash) {
                drag_press_pending_ = false;
                drag_paths_.clear();
                const auto entry = pane.entries[hit_entry_idx];
                if (entry.is_dir) navigate_to(pane, entry.full_path);
                else xdg_.launch_file(entry.full_path);
            } else {
                const bool already_sel =
                    std::find(pane.selected_indices.begin(), pane.selected_indices.end(), hit_entry_idx) !=
                    pane.selected_indices.end();
                if (!already_sel) {
                    pane.selected_indices = {hit_entry_idx};
                }
                // Arm drag candidate so moving >= 6px while holding left mouse starts drag-and-drop
                drag_press_pending_ = true;
                drag_origin_x_ = px;
                drag_origin_y_ = py;
                drag_press_serial_ = ev.serial;
                drag_paths_.clear();
                for (size_t idx : pane.selected_indices) {
                    if (idx < pane.entries.size()) {
                        drag_paths_.push_back(pane.entries[idx].full_path);
                    }
                }
                dirty_ = true;
            }
        } else {
            pane.selected_indices.clear();
            drag_press_pending_ = false;
            drag_paths_.clear();
            dirty_ = true;
        }
        return;
    }

    if (ev.kind == wayland::PointerEvent::Kind::Axis) {
        if (popup_.open) {
            popup_.open = false;
            dirty_ = true;
            return;
        }
        const float body_y = kCommandBarH + kBreadcrumbH;
        if (px < layout_.sidebar_width && py >= body_y && py <= h - kStatusBarH) {
            const float sb_view_h = std::max(32.0f, (h - kStatusBarH) - (body_y + 43.0f));
            const float max_sb_scroll = std::max(0.0f, sidebar_content_height() - sb_view_h);
            sidebar_scroll_offset_ = std::clamp(
                sidebar_scroll_offset_ + static_cast<float>(ev.scroll_y) * 28.0f,
                0.0f, max_sb_scroll);
            dirty_ = true;
            return;
        }
        auto& p = active_pane();
        const float term_h = show_terminal_ ? layout_.terminal_height : 0.0f;
        const float trash_h = is_trash_dir(p.current_dir) ? kTrashBannerH : 0.0f;
        const float hdr_h = (p.view_mode == ViewMode::Details) ? kColHeaderH : 0.0f;
        const float view_h = std::max(64.0f, h - body_y - kStatusBarH - term_h - trash_h - hdr_h - 4.0f);
        const float row_h = std::round(themes_.active().row_height * layout_.zoom_level);
        const float content_h = static_cast<float>(filtered_entry_indices(p).size()) * row_h + 40.0f;
        const float max_scroll = std::max(0.0f, content_h - view_h);
        p.scroll_offset = std::clamp(p.scroll_offset + static_cast<float>(ev.scroll_y) * 30.0f,
                                     0.0f, max_scroll);
        dirty_ = true;
    }
}

void UiShell::handle_key(const wayland::KeyEvent& ev) {
    if (!ev.pressed) return;

    if (drag_active_ && ev.keysym == XKB_KEY_Escape) {
        clear_drag_state();
        wl_.set_cursor("left_ptr");
        return;
    }

    if (popup_.open && ev.keysym == XKB_KEY_Escape) {
        popup_.open = false;
        dirty_ = true;
        return;
    }

    // Text input routing when Address Bar, Search Filter, or Inline Rename is focused
    if (focus_input_ != FocusInput::None) {
        if (ev.keysym == XKB_KEY_Escape) {
            if (focus_input_ == FocusInput::SearchFilter) {
                active_pane().filter_query.clear();
            } else if (focus_input_ == FocusInput::RenameRow) {
                rename_entry_idx_ = static_cast<size_t>(-1);
            }
            focus_input_ = FocusInput::None;
            dirty_ = true;
            return;
        }
        if (ev.keysym == XKB_KEY_Return || ev.keysym == XKB_KEY_KP_Enter) {
            if (focus_input_ == FocusInput::AddressBar) {
                std::filesystem::path target(path_draft_);
                std::error_code ec;
                if (std::filesystem::is_directory(target, ec)) {
                    navigate_to(active_pane(), target);
                } else {
                    notify("Path not found: " + path_draft_);
                }
                focus_input_ = FocusInput::None;
            } else if (focus_input_ == FocusInput::RenameRow) {
                commit_rename();
                return;
            } else {
                focus_input_ = FocusInput::None;
            }
            dirty_ = true;
            return;
        }
        if (ev.keysym == XKB_KEY_BackSpace) {
            std::string& dst = (focus_input_ == FocusInput::AddressBar)
                                   ? path_draft_
                                   : (focus_input_ == FocusInput::RenameRow
                                          ? rename_draft_
                                          : active_pane().filter_query);
            if (!dst.empty()) {
                dst.pop_back();
                while (!dst.empty() && (static_cast<unsigned char>(dst.back()) & 0xC0u) == 0x80u) {
                    dst.pop_back();
                }
            }
            dirty_ = true;
            return;
        }
        if (!ev.utf8.empty() && static_cast<unsigned char>(ev.utf8[0]) >= 0x20 &&
            !wayland::has_mod(ev.mods, wayland::Modifiers::Ctrl)) {
            std::string& dst = (focus_input_ == FocusInput::AddressBar)
                                   ? path_draft_
                                   : (focus_input_ == FocusInput::RenameRow
                                          ? rename_draft_
                                          : active_pane().filter_query);
            dst += ev.utf8;
            dirty_ = true;
            return;
        }
        return;
    }

    const float h = static_cast<float>(wl_.logical_height());
    const float body_y = kCommandBarH + kBreadcrumbH;
    const float term_h = show_terminal_ ? layout_.terminal_height : 0.0f;
    const float trash_h = is_trash_dir(active_pane().current_dir) ? kTrashBannerH : 0.0f;
    const float view_h = std::max(64.0f, h - body_y - kStatusBarH - term_h - trash_h - kColHeaderH - 8.0f);

    if (ev.keysym == XKB_KEY_F2) start_rename_selected();
    else if (ev.keysym == XKB_KEY_F3) toggle_split_view();
    else if (ev.keysym == XKB_KEY_F4) toggle_terminal_drawer();
    else if (ev.keysym == XKB_KEY_F5) { refresh_mounts(); reload_active_directory(); notify("Refreshed"); }
    else if (ev.keysym == XKB_KEY_F7) toggle_folders_tree();
    else if (ev.keysym == XKB_KEY_F11) toggle_inspector_panel();
    else if (ev.keysym == XKB_KEY_Delete) trash_selected();
    else if (ev.keysym == XKB_KEY_Up || ev.keysym == XKB_KEY_Down ||
             ev.keysym == XKB_KEY_Home || ev.keysym == XKB_KEY_End) {
        auto& p = active_pane();
        const auto visible = filtered_entry_indices(p);
        if (visible.empty()) return;
        size_t cur_vis = 0;
        if (!p.selected_indices.empty()) {
            auto it = std::find(visible.begin(), visible.end(), p.selected_indices[0]);
            if (it != visible.end()) cur_vis = static_cast<size_t>(it - visible.begin());
        }
        size_t next_vis = 0;
        if (ev.keysym == XKB_KEY_Home) next_vis = 0;
        else if (ev.keysym == XKB_KEY_End) next_vis = visible.size() - 1;
        else if (p.selected_indices.empty()) next_vis = 0;
        else if (ev.keysym == XKB_KEY_Up) next_vis = cur_vis > 0 ? cur_vis - 1 : 0;
        else next_vis = std::min(visible.size() - 1, cur_vis + 1);

        p.selected_indices = {visible[next_vis]};
        ensure_row_visible(p, next_vis, view_h);
        dirty_ = true;
    } else if (ev.keysym == XKB_KEY_BackSpace) {
        auto& p = active_pane();
        if (p.current_dir.has_parent_path() && p.current_dir != p.current_dir.parent_path()) {
            navigate_to(p, p.current_dir.parent_path());
        }
    } else if (ev.keysym == XKB_KEY_Return || ev.keysym == XKB_KEY_KP_Enter) {
        auto& p = active_pane();
        if (!p.selected_indices.empty() && p.selected_indices[0] < p.entries.size() &&
            !is_trash_dir(p.current_dir)) {
            const auto entry = p.entries[p.selected_indices[0]];
            if (entry.is_dir) navigate_to(p, entry.full_path);
            else xdg_.launch_file(entry.full_path);
        }
    } else if (wayland::has_mod(ev.mods, wayland::Modifiers::Ctrl)) {
        if (ev.keysym == XKB_KEY_h) toggle_hidden_files();
        else if (ev.keysym == XKB_KEY_a) {
            auto& p = active_pane();
            p.selected_indices = filtered_entry_indices(p);
            dirty_ = true;
        } else if (ev.keysym == XKB_KEY_d) {
            duplicate_selected();
        } else if (ev.keysym == XKB_KEY_N || (ev.keysym == XKB_KEY_n && wayland::has_mod(ev.mods, wayland::Modifiers::Shift))) {
            create_new_folder_in_active();
        } else if (ev.keysym == XKB_KEY_f || ev.keysym == XKB_KEY_i) {
            focus_input_ = FocusInput::SearchFilter;
            dirty_ = true;
        } else if (ev.keysym == XKB_KEY_l) {
            focus_input_ = FocusInput::AddressBar;
            path_draft_ = active_pane().current_dir.string();
            dirty_ = true;
        } else if (ev.keysym == XKB_KEY_t) create_new_tab();
        else if (ev.keysym == XKB_KEY_w) close_tab(active_tab_);
        else if (ev.keysym == XKB_KEY_c) copy_selected(false);
        else if (ev.keysym == XKB_KEY_x) copy_selected(true);
        else if (ev.keysym == XKB_KEY_v) paste_clipboard();
        else if (ev.keysym == XKB_KEY_z) {
            std::string err;
            if (vfs_.undo(err)) { reload_active_directory(); notify("Undid last action"); }
        }
    }
}

void UiShell::clear_drag_state() {
    drag_press_pending_ = false;
    drag_active_ = false;
    drag_external_ = false;
    drag_is_copy_ = false;
    drag_paths_.clear();
    if (active_drag_ == DragTarget::FileDrag) {
        active_drag_ = DragTarget::None;
    }
    dirty_ = true;
}

UiShell::ResolvedDropTarget UiShell::resolve_drop_target(float px, float py, float win_w, float win_h) const {
    ResolvedDropTarget res{};
    const auto& th = themes_.active();

    // 1. Breadcrumb segments in the address bar
    if (py > kCommandBarH && py <= kCommandBarH + kBreadcrumbH) {
        const auto nl = layout_nav_bar(win_w);
        if (focus_input_ != FocusInput::AddressBar && nl.address_box.contains(px, py)) {
            const auto segs = layout_breadcrumbs(active_pane().current_dir, nl.address_box, renderer_);
            for (const auto& s : segs) {
                if (s.rect.contains(px, py)) {
                    res.valid = true;
                    res.is_trash = is_trash_dir(s.target);
                    res.target_dir = s.target;
                    res.label = s.label;
                    res.highlight_rect = s.rect;
                    return res;
                }
            }
        }
        return res;
    }

    const float body_y = kCommandBarH + kBreadcrumbH;
    const float term_h = show_terminal_ ? layout_.terminal_height : 0.0f;
    const float body_h = std::max(0.0f, win_h - body_y - kStatusBarH - term_h);

    // 2. Sidebar targets (Tabs, Folders Tree, Places including Trash, Devices)
    if (px < layout_.sidebar_width && py >= body_y + 42.0f && py <= win_h - kStatusBarH) {
        float ty = body_y + 46.0f - sidebar_scroll_offset_ + 20.0f;
        for (size_t i = 0; i < tabs_.size(); ++i) {
            const render::Rect row_rect{10.0f, ty, std::max(0.0f, layout_.sidebar_width - 20.0f), 26.0f};
            if (row_rect.contains(px, py)) {
                const auto& t_pane = (tabs_[i].split_view && tabs_[i].secondary_active)
                                         ? tabs_[i].secondary
                                         : tabs_[i].primary;
                res.valid = true;
                res.is_trash = is_trash_dir(t_pane.current_dir);
                res.target_dir = t_pane.current_dir;
                res.label = tabs_[i].title;
                res.highlight_rect = row_rect;
                return res;
            }
            ty += 28.0f;
        }
        ty += 12.0f;

        if (show_folders_tree_) {
            std::vector<std::filesystem::path> tree_nodes = {
                std::filesystem::path("/"),
                xdg_.user_dirs().home.parent_path(),
                xdg_.user_dirs().home,
            };
            for (const auto& place : build_places(xdg_.user_dirs(), xdg_)) {
                if (place.target != xdg_.user_dirs().home) tree_nodes.push_back(place.target);
            }
            for (const auto& p : tree_nodes) {
                const render::Rect row_rect{8.0f, ty, std::max(0.0f, layout_.sidebar_width - 16.0f), 25.0f};
                if (row_rect.contains(px, py)) {
                    res.valid = true;
                    res.is_trash = is_trash_dir(p);
                    res.target_dir = p;
                    res.label = res.is_trash ? "Trash" : (p == "/" ? "/" : p.filename().string());
                    res.highlight_rect = row_rect;
                    return res;
                }
                ty += 26.0f;
            }
            return res;
        }

        ty += 20.0f;
        for (const auto& place : build_places(xdg_.user_dirs(), xdg_)) {
            const render::Rect row_rect{10.0f, ty, std::max(0.0f, layout_.sidebar_width - 20.0f), 26.0f};
            if (row_rect.contains(px, py)) {
                res.valid = true;
                res.is_trash = place.is_trash;
                res.target_dir = place.target;
                res.label = place.label;
                res.highlight_rect = row_rect;
                return res;
            }
            ty += 28.0f;
        }

        if (!mounts_.empty()) {
            ty += 12.0f + 20.0f;
            for (size_t i = 0; i < mounts_.size(); ++i) {
                const render::Rect row_rect{10.0f, ty, std::max(0.0f, layout_.sidebar_width - 20.0f), 46.0f};
                if (mounts_[i].mounted && !mounts_[i].target.empty() && row_rect.contains(px, py)) {
                    res.valid = true;
                    res.is_trash = false;
                    res.target_dir = mounts_[i].target;
                    res.label = !mounts_[i].label.empty()
                                    ? mounts_[i].label
                                    : (mounts_[i].target == "/" ? "Root (/)" : mounts_[i].target.filename().string());
                    res.highlight_rect = row_rect;
                    return res;
                }
                ty += 52.0f;
            }
        }
        return res;
    }

    // 3. File Panes (Primary or Split Secondary) — drop onto any folder row/card OR onto the pane itself
    const float insp_w = show_inspector_ ? layout_.inspector_width : 0.0f;
    const float content_x = layout_.sidebar_width + 1.0f;
    const float content_w = std::max(0.0f, win_w - content_x - insp_w);
    if (px < content_x || px > content_x + content_w || py < body_y || py > body_y + body_h) {
        return res;
    }

    const auto& tab = tabs_[active_tab_];
    float pane_x = content_x;
    float pane_w = content_w;
    const PaneState* target_pane = &tab.primary;
    if (tab.split_view) {
        const float left_w = std::floor(content_w * layout_.split_ratio);
        const float split_x = content_x + left_w;
        if (px > split_x) {
            pane_x = split_x + 1.0f;
            pane_w = std::max(0.0f, content_w - left_w - 1.0f);
            target_pane = &tab.secondary;
        } else {
            pane_w = left_w;
        }
    }

    const auto& pane = *target_pane;
    const bool in_trash = is_trash_dir(pane.current_dir);
    const float pane_top = body_y + (in_trash ? kTrashBannerH : 0.0f);
    const float pane_h = std::max(0.0f, body_h - (in_trash ? kTrashBannerH : 0.0f));
    const auto visible = filtered_entry_indices(pane);

    // Check if hovering a specific folder row/card inside this pane
    if (!in_trash && py >= pane_top) {
        size_t hit_idx = static_cast<size_t>(-1);
        render::Rect item_rect{};

        if (pane.view_mode == ViewMode::Details && py >= pane_top + kColHeaderH) {
            const float row_h = std::round(th.row_height * layout_.zoom_level);
            const float list_y = pane_top + kColHeaderH;
            const float list_h = std::max(0.0f, pane_h - kColHeaderH - 2.0f);
            const float content_h = static_cast<float>(visible.size()) * row_h + 8.0f;
            const float row_right_pad = (content_h > list_h) ? 14.0f : 6.0f;
            const float rel_y = (py - (list_y + 4.0f)) + pane.scroll_offset;
            if (rel_y >= 0.0f) {
                const size_t vis_i = static_cast<size_t>(rel_y / row_h);
                if (vis_i < visible.size()) {
                    hit_idx = visible[vis_i];
                    const float ry = list_y + 4.0f + static_cast<float>(vis_i) * row_h - pane.scroll_offset;
                    item_rect = {pane_x + 6.0f, ry + 1.0f, std::max(0.0f, pane_w - 6.0f - row_right_pad), row_h - 2.0f};
                }
            }
        } else if (pane.view_mode == ViewMode::Icons) {
            const float card_w = std::round(104.0f * layout_.zoom_level);
            const float card_h = std::round(94.0f * layout_.zoom_level);
            const float gap = 8.0f;
            const int cols = std::max(1, static_cast<int>((pane_w - 24.0f + gap) / (card_w + gap)));
            const float rx = px - (pane_x + 12.0f);
            const float ry = (py - (pane_top + 12.0f)) + pane.scroll_offset;
            if (rx >= 0.0f && ry >= 0.0f) {
                const int col = static_cast<int>(rx / (card_w + gap));
                const int row = static_cast<int>(ry / (card_h + gap));
                if (col < cols) {
                    const size_t vis_i = static_cast<size_t>(row * cols + col);
                    if (vis_i < visible.size()) {
                        hit_idx = visible[vis_i];
                        item_rect = {pane_x + 12.0f + static_cast<float>(col) * (card_w + gap),
                                     pane_top + 12.0f + static_cast<float>(row) * (card_h + gap) - pane.scroll_offset,
                                     card_w, card_h};
                    }
                }
            }
        } else if (pane.view_mode == ViewMode::Compact) {
            const float col_w = std::round(210.0f * layout_.zoom_level);
            const float row_h = std::round(26.0f * layout_.zoom_level);
            const int cols = std::max(1, static_cast<int>((pane_w - 20.0f) / col_w));
            const float rx = px - (pane_x + 10.0f);
            const float ry = (py - (pane_top + 8.0f)) + pane.scroll_offset;
            if (rx >= 0.0f && ry >= 0.0f) {
                const int col = std::min(cols - 1, static_cast<int>(rx / col_w));
                const int row = static_cast<int>(ry / row_h);
                const size_t vis_i = static_cast<size_t>(row * cols + col);
                if (vis_i < visible.size()) {
                    hit_idx = visible[vis_i];
                    item_rect = {pane_x + 10.0f + static_cast<float>(col) * col_w,
                                 pane_top + 8.0f + static_cast<float>(row) * row_h - pane.scroll_offset + 1.0f,
                                 col_w - 6.0f, row_h - 2.0f};
                }
            }
        } else if (pane.view_mode == ViewMode::Tiles) {
            const float card_w = std::round(240.0f * layout_.zoom_level);
            const float card_h = std::round(56.0f * layout_.zoom_level);
            const float gap = 8.0f;
            const int cols = std::max(1, static_cast<int>((pane_w - 24.0f + gap) / (card_w + gap)));
            const float rx = px - (pane_x + 12.0f);
            const float ry = (py - (pane_top + 12.0f)) + pane.scroll_offset;
            if (rx >= 0.0f && ry >= 0.0f) {
                const int col = static_cast<int>(rx / (card_w + gap));
                const int row = static_cast<int>(ry / (card_h + gap));
                if (col < cols) {
                    const size_t vis_i = static_cast<size_t>(row * cols + col);
                    if (vis_i < visible.size()) {
                        hit_idx = visible[vis_i];
                        item_rect = {pane_x + 12.0f + static_cast<float>(col) * (card_w + gap),
                                     pane_top + 12.0f + static_cast<float>(row) * (card_h + gap) - pane.scroll_offset,
                                     card_w, card_h};
                    }
                }
            }
        }

        if (hit_idx < pane.entries.size() && pane.entries[hit_idx].is_dir) {
            const auto& e = pane.entries[hit_idx];
            // Don't highlight a folder as a drop target for itself
            const bool is_self = std::find(drag_paths_.begin(), drag_paths_.end(), e.full_path) != drag_paths_.end();
            if (!is_self) {
                res.valid = true;
                res.is_trash = false;
                res.target_dir = e.full_path;
                res.label = e.name;
                res.highlight_rect = item_rect;
                return res;
            }
        }
    }

    // Fallback: drop into the pane's current directory (or Trash if pane is showing Trash)
    res.valid = true;
    res.is_trash = in_trash;
    res.target_dir = pane.current_dir;
    res.label = in_trash ? "Trash"
                         : (pane.current_dir.filename().empty() ? "/" : pane.current_dir.filename().string());
    res.highlight_rect = {pane_x + 3.0f, body_y + 3.0f, std::max(0.0f, pane_w - 6.0f), std::max(0.0f, body_h - 6.0f)};
    return res;
}

void UiShell::perform_file_drop(const std::vector<std::filesystem::path>& sources,
                                float drop_x, float drop_y, bool force_copy) {
    if (sources.empty()) return;
    const float w = static_cast<float>(wl_.logical_width());
    const float h = static_cast<float>(wl_.logical_height());
    const auto target = resolve_drop_target(drop_x, drop_y, w, h);
    if (!target.valid) return;

    std::string err;
    size_t ok_count = 0;

    if (target.is_trash) {
        for (const auto& src : sources) {
            if (is_trash_dir(src.parent_path())) continue;
            if (xdg_.move_to_trash(src, err)) ++ok_count;
        }
        active_pane().selected_indices.clear();
        reload_active_directory();
        if (ok_count > 0) notify("Moved " + std::to_string(ok_count) + " item(s) to Trash");
        else if (!err.empty()) notify(err);
        return;
    }

    std::error_code ec;
    if (!std::filesystem::is_directory(target.target_dir, ec)) {
        notify("Drop target folder does not exist");
        return;
    }

    auto is_same_or_descendant = [](const std::filesystem::path& src, const std::filesystem::path& dst_dir) {
        std::error_code ec1, ec2;
        const auto c_src = std::filesystem::weakly_canonical(src, ec1);
        auto cur = std::filesystem::weakly_canonical(dst_dir, ec2);
        if (ec1 || ec2) return src == dst_dir;
        while (true) {
            if (cur == c_src) return true;
            if (!cur.has_parent_path() || cur == cur.parent_path()) break;
            cur = cur.parent_path();
        }
        return false;
    };

    for (const auto& src : sources) {
        if (!std::filesystem::exists(src, ec)) continue;
        if (is_same_or_descendant(src, target.target_dir)) continue;

        const bool same_parent = (src.parent_path() == target.target_dir);
        if (!force_copy && same_parent) continue;

        std::filesystem::path dst = target.target_dir / src.filename();
        if (std::filesystem::exists(dst, ec)) {
            const std::string stem = src.stem().string();
            const std::string ext = src.extension().string();
            for (int n = 1; std::filesystem::exists(dst, ec); ++n) {
                dst = target.target_dir /
                      (force_copy ? (stem + " (copy " + std::to_string(n) + ")" + ext)
                                  : (stem + " (" + std::to_string(n) + ")" + ext));
            }
        }

        const bool ok = force_copy ? vfs_.copy_entry(src, dst, err) : vfs_.move_entry(src, dst, err);
        if (ok) ++ok_count;
    }

    if (ok_count > 0) {
        tabs_[active_tab_].primary.selected_indices.clear();
        tabs_[active_tab_].secondary.selected_indices.clear();
        reload_active_directory();
        notify((force_copy ? "Copied " : "Moved ") + std::to_string(ok_count) +
               " item(s) to " + target.label);
    } else if (!err.empty()) {
        notify(err);
    }
}

void UiShell::handle_drag_hover(const wayland::DragHoverEvent& ev) {
    if (ev.kind == wayland::DragHoverEvent::Kind::Leave) {
        drag_active_ = false;
        drag_external_ = false;
        drag_press_pending_ = false;
        if (!wl_.is_wayland_drag_active()) {
            drag_paths_.clear();
        }
        dirty_ = true;
        return;
    }
    drag_active_ = true;
    drag_external_ = !ev.is_internal;
    drag_is_copy_ = ev.is_copy;
    drag_cursor_x_ = static_cast<float>(ev.x);
    drag_cursor_y_ = static_cast<float>(ev.y);
    hover_x_ = drag_cursor_x_;
    hover_y_ = drag_cursor_y_;
    dirty_ = true;
}

void UiShell::handle_drop(const wayland::DropEvent& ev) {
    std::vector<std::filesystem::path> sources;
    sources.reserve(ev.uri_list.size());
    for (const auto& uri : ev.uri_list) {
        if (uri.rfind("file://", 0) == 0) {
            sources.emplace_back(uri.substr(7));
        } else if (!uri.empty() && uri[0] == '/') {
            sources.emplace_back(uri);
        }
    }
    clear_drag_state();
    perform_file_drop(sources, static_cast<float>(ev.x), static_cast<float>(ev.y), ev.is_copy);
}

std::string UiShell::truncate_text(std::string_view text, float max_w, float size_px, bool mono) {
    if (text.empty() || max_w <= 8.0f) return "";
    if (renderer_.measure_text(text, size_px, mono) <= max_w) {
        return std::string(text);
    }
    const std::string ellipsis = "...";
    const float ell_w = renderer_.measure_text(ellipsis, size_px, mono);
    if (ell_w >= max_w) return ellipsis;

    size_t len = text.size();
    while (len > 0) {
        --len;
        while (len > 0 && (static_cast<unsigned char>(text[len]) & 0xC0u) == 0x80u) {
            --len;
        }
        std::string candidate(text.substr(0, len));
        candidate += ellipsis;
        if (renderer_.measure_text(candidate, size_px, mono) <= max_w) {
            return candidate;
        }
    }
    return ellipsis;
}

void UiShell::draw_folder_icon(float x, float y, float size, render::Color tint,
                               std::string_view folder_name) {
    const render::Color white{1.0f, 1.0f, 1.0f, 1.0f};
    const render::Color black{0.0f, 0.0f, 0.0f, 1.0f};
    const float w = size;
    const float h = std::round(size * 0.84f);
    const float y0 = y + std::round((size - h) * 0.45f);
    const float tab_w = std::round(w * 0.38f);
    const float slope_w = std::max(2.0f, std::round(w * 0.13f));
    const float tab_h = std::max(2.5f, std::round(h * 0.22f));
    const float r_back = std::clamp(size * 0.14f, 1.8f, 5.5f);
    const float r_front = std::clamp(size * 0.17f, 2.0f, 6.5f);

    // 1. Subtle grounded shadow
    renderer_.draw_rect({x + 0.5f, y0 + h - std::max(1.5f, size * 0.08f), std::max(2.0f, w - 1.0f),
                         std::max(2.0f, size * 0.13f)},
                        with_alpha(black, 0.24f), r_front);

    // 2. Sculpted back flap + organic angled tab shoulder
    const render::Color back_top = shade_color(tint, 0.80f);
    const render::Color back_bot = shade_color(tint, 0.66f);
    renderer_.draw_gradient_rect({x, y0, tab_w, tab_h + 3.0f}, back_top, back_bot, r_back);
    renderer_.draw_triangle(x + tab_w - 1.0f, y0 + 0.4f,
                            x + tab_w + slope_w, y0 + tab_h + 1.0f,
                            x + tab_w - 1.0f, y0 + tab_h + 1.0f, back_top);
    renderer_.draw_gradient_rect({x, y0 + tab_h - 0.5f, w, h - tab_h + 0.5f},
                                 back_top, back_bot, r_back);

    // 3. Tactile paper sheet peeking inside the folder mouth
    const float front_y = y0 + std::max(3.5f, std::round(h * 0.28f));
    if (size >= 14.0f) {
        const float pad = std::max(1.5f, std::round(w * 0.09f));
        renderer_.draw_rect({x + pad, front_y - std::max(1.2f, size * 0.06f),
                             std::max(3.0f, w - pad * 2.0f), std::max(2.5f, size * 0.14f)},
                            with_alpha(white, 0.72f), std::max(1.0f, r_back * 0.6f));
    }

    // 4. Layered front pocket with vertical gradient + specular top bevel + bottom depth rim
    const float front_h = std::max(4.0f, (y0 + h) - front_y);
    const render::Color front_top = mix_color(tint, white, 0.16f);
    const render::Color front_bot = shade_color(tint, 0.82f);
    renderer_.draw_gradient_rect({x, front_y, w, front_h}, front_top, front_bot, r_front,
                                 with_alpha(black, 0.14f), 0.75f);
    renderer_.draw_rect({x + 1.5f, front_y + 0.9f, std::max(2.0f, w - 3.0f),
                         std::max(1.0f, size * 0.055f)},
                        with_alpha(white, 0.30f), 1.0f);

    // 5. Optional subtle debossed emblem for special folders (at >= 15px)
    if (size >= 15.0f && !folder_name.empty()) {
        const std::string low = lowercase_str(folder_name);
        std::optional<IconKind> emblem;
        if (low == "downloads") emblem = IconKind::Download;
        else if (low == "documents") emblem = IconKind::Document;
        else if (low == "pictures" || low == "photos" || low == "images") emblem = IconKind::Image;
        else if (low == "music" || low == "audio") emblem = IconKind::Music;
        else if (low == "videos" || low == "movies") emblem = IconKind::Video;
        else if (low == "desktop") emblem = IconKind::Monitor;
        else if (low == "projects" || low == "code" || low == "src" || low == ".git") emblem = IconKind::Terminal;

        if (emblem.has_value()) {
            const float ecx = x + w * 0.5f;
            const float ecy = front_y + front_h * 0.53f;
            const float esz = std::clamp(front_h * 0.56f, 7.0f, 16.0f);
            draw_vector_icon(renderer_, *emblem, ecx, ecy, esz, with_alpha(shade_color(tint, 0.38f), 0.72f));
        }
    }
}

void UiShell::draw_file_icon(float x, float y, float size, const fs_core::FileEntry& entry) {
    const auto& th = themes_.active();
    const render::Color white{1.0f, 1.0f, 1.0f, 1.0f};
    const render::Color black{0.0f, 0.0f, 0.0f, 1.0f};

    const float doc_w = std::round(size * 0.80f);
    const float doc_h = std::round(size * 0.96f);
    const float dx = x + std::round((size - doc_w) * 0.5f);
    const float dy = y + std::round((size - doc_h) * 0.5f);
    const float rad = std::clamp(size * 0.13f, 1.8f, 5.0f);
    const float fold = std::max(3.5f, std::round(doc_w * 0.30f));

    const std::string ext = lowercase_ext(entry.full_path);
    enum class FileKind { Generic, Code, Image, Video, Audio, Archive, Pdf, Script, Config, Text };
    FileKind kind = FileKind::Generic;
    render::Color accent = th.text_muted;
    std::string badge_text;

    if (ext == ".cpp" || ext == ".cc" || ext == ".cxx" || ext == ".hpp" || ext == ".h" || ext == ".c") {
        kind = FileKind::Code;
        accent = render::Color::from_hex(0x4C9AFFFF);
        badge_text = (ext == ".c") ? "C" : (ext == ".h" || ext == ".hpp" ? "H" : "CPP");
    } else if (ext == ".rs") {
        kind = FileKind::Code;
        accent = render::Color::from_hex(0xF07142FF);
        badge_text = "RS";
    } else if (ext == ".py") {
        kind = FileKind::Code;
        accent = render::Color::from_hex(0x4B9CD3FF);
        badge_text = "PY";
    } else if (ext == ".ts" || ext == ".tsx") {
        kind = FileKind::Code;
        accent = render::Color::from_hex(0x3178C6FF);
        badge_text = "TS";
    } else if (ext == ".js" || ext == ".jsx") {
        kind = FileKind::Code;
        accent = render::Color::from_hex(0xE8B931FF);
        badge_text = "JS";
    } else if (ext == ".go" || ext == ".java" || ext == ".lua" || ext == ".rb" ||
               ext == ".html" || ext == ".css" || ext == ".sql") {
        kind = FileKind::Code;
        accent = th.accent;
        badge_text = ext.size() > 1 ? ext.substr(1, 3) : "SRC";
    } else if (ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".webp" ||
               ext == ".svg" || ext == ".gif" || ext == ".bmp" || ext == ".avif") {
        kind = FileKind::Image;
        accent = render::Color::from_hex(0x2EC4B6FF);
        badge_text = ext.size() > 1 ? ext.substr(1, 3) : "IMG";
    } else if (ext == ".mp4" || ext == ".mkv" || ext == ".webm" || ext == ".mov" || ext == ".avi") {
        kind = FileKind::Video;
        accent = render::Color::from_hex(0x9B6BFFFF);
        badge_text = ext.size() > 1 ? ext.substr(1, 3) : "VID";
    } else if (ext == ".mp3" || ext == ".flac" || ext == ".wav" || ext == ".ogg" ||
               ext == ".opus" || ext == ".m4a") {
        kind = FileKind::Audio;
        accent = render::Color::from_hex(0xF45B93FF);
        badge_text = ext.size() > 1 ? ext.substr(1, 3) : "AUD";
    } else if (ext == ".zip" || ext == ".tar" || ext == ".gz" || ext == ".xz" ||
               ext == ".zst" || ext == ".bz2" || ext == ".7z" || ext == ".rar" ||
               ext == ".rpm" || ext == ".deb") {
        kind = FileKind::Archive;
        accent = render::Color::from_hex(0xE5A035FF);
        badge_text = ext.size() > 1 ? ext.substr(1, 3) : "ARC";
    } else if (ext == ".pdf") {
        kind = FileKind::Pdf;
        accent = render::Color::from_hex(0xE5534BFF);
        badge_text = "PDF";
    } else if (ext == ".sh" || ext == ".bash" || ext == ".zsh" || ext == ".fish" ||
               (entry.posix_mode & 0111u) != 0) {
        kind = FileKind::Script;
        accent = render::Color::from_hex(0x3FB950FF);
        badge_text = ext == ".sh" ? "SH" : "BIN";
    } else if (ext == ".toml" || ext == ".json" || ext == ".yaml" || ext == ".yml" ||
               ext == ".ini" || ext == ".conf" || ext == ".xml" || ext == ".env") {
        kind = FileKind::Config;
        accent = render::Color::from_hex(0x56B6C2FF);
        badge_text = ext.size() > 1 ? ext.substr(1, 4) : "CFG";
    } else if (ext == ".md" || ext == ".txt" || ext == ".log" || ext == ".rst" ||
               ext == ".csv" || ext == ".doc" || ext == ".docx") {
        kind = FileKind::Text;
        accent = mix_color(th.accent, th.text_secondary, 0.35f);
        badge_text = ext.size() > 1 ? ext.substr(1, 3) : "TXT";
    }

    for (char& ch : badge_text) {
        ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    }

    // 1. Subtle drop shadow
    renderer_.draw_rect({dx + 0.5f, dy + doc_h - std::max(1.5f, size * 0.08f),
                         std::max(2.0f, doc_w - 1.0f), std::max(2.0f, size * 0.12f)},
                        with_alpha(black, 0.22f), rad);

    // 2. Document sheet with subtle gradient surface & themed tint
    render::Color page_top = th.is_dark ? mix_color(th.elevated_bg, white, 0.08f)
                                        : white;
    render::Color page_bot = th.is_dark ? mix_color(th.surface_bg, accent, 0.07f)
                                        : mix_color(th.window_bg, accent, 0.06f);
    if (kind == FileKind::Script) {
        page_top = th.is_dark ? mix_color(th.window_bg, accent, 0.10f) : render::Color::from_hex(0x1F242DFF);
        page_bot = th.is_dark ? shade_color(th.window_bg, 0.85f) : render::Color::from_hex(0x14181FFF);
    } else if (kind == FileKind::Archive) {
        page_top = mix_color(accent, white, th.is_dark ? 0.10f : 0.30f);
        page_bot = shade_color(accent, th.is_dark ? 0.62f : 0.78f);
    }

    const render::Color page_border =
        (kind == FileKind::Archive) ? with_alpha(shade_color(accent, 0.55f), 0.7f)
                                    : with_alpha(mix_color(th.border, accent, 0.28f), 0.9f);
    renderer_.draw_gradient_rect({dx, dy, doc_w, doc_h}, page_top, page_bot, rad, page_border, 0.9f);

    // 3. Modern dog-ear folded top-right corner (background-agnostic for hover/selection/inspector)
    if (kind != FileKind::Archive) {
        const float fx0 = dx + doc_w - fold;
        const float fx1 = dx + doc_w - 0.8f;
        const float fy0 = dy + 0.8f;
        const float fy1 = dy + fold;
        // Shaded corner recess inside sheet border
        const render::Color recess_col =
            th.is_dark ? with_alpha(black, 0.36f) : with_alpha(black, 0.12f);
        renderer_.draw_triangle(fx0 + 0.5f, fy0, fx1, fy0, fx1, fy1 - 0.5f, recess_col);
        // Subtle crease shadow just below the fold
        renderer_.draw_triangle(fx0, fy1 + 0.6f, fx1, fy1 + 0.6f, fx1, fy1 + 2.0f,
                                with_alpha(black, 0.16f));
        // Folded inner flap triangle
        const render::Color flap_col =
            (kind == FileKind::Script) ? mix_color(page_top, accent, 0.34f)
                                       : mix_color(page_top, accent, th.is_dark ? 0.32f : 0.20f);
        renderer_.draw_triangle(fx0, fy0, fx1, fy1, fx0, fy1, flap_col);
        renderer_.draw_line(fx0, fy0, fx1, fy1, 0.8f, with_alpha(page_border, 0.65f));
    }

    // 4. Category-specific crisp interior artwork
    const float cx = dx + doc_w * 0.5f;
    const float art_cy = (size >= 26.0f && !badge_text.empty())
                             ? (dy + doc_h * 0.44f)
                             : (dy + doc_h * 0.56f);
    const float sw = std::max(1.2f, size * 0.085f);

    if (kind == FileKind::Archive) {
        // Vertical zipper track + alternating metallic teeth + pull ring
        const float track_w = std::max(2.0f, doc_w * 0.18f);
        renderer_.draw_rect({cx - track_w * 0.5f, dy + 1.5f, track_w, doc_h - 3.0f},
                            with_alpha(black, 0.28f), 1.0f);
        const int teeth = (size >= 24.0f) ? 5 : 3;
        const float step = (doc_h * 0.62f) / static_cast<float>(teeth);
        for (int i = 0; i < teeth; ++i) {
            const float ty = dy + doc_h * 0.14f + static_cast<float>(i) * step;
            const float tx = (i % 2 == 0) ? (cx - track_w * 0.55f) : (cx - track_w * 0.05f);
            renderer_.draw_rect({tx, ty, track_w * 0.6f, std::max(1.2f, step * 0.45f)},
                                with_alpha(white, 0.85f), 0.5f);
        }
        renderer_.draw_rect({cx - track_w * 0.65f, dy + doc_h * 0.64f, track_w * 1.3f,
                             std::max(2.5f, doc_h * 0.16f)},
                            white, 1.2f);
    } else if (kind == FileKind::Image) {
        // Framed photo tile with solid mountain silhouettes + glowing sun
        const float fw = doc_w * 0.72f;
        const float fh = doc_h * 0.44f;
        const float fx = cx - fw * 0.5f;
        const float fy = art_cy - fh * 0.5f;
        renderer_.draw_gradient_rect({fx, fy, fw, fh},
                                     with_alpha(accent, 0.34f), with_alpha(accent, 0.14f),
                                     std::max(1.4f, rad * 0.55f), with_alpha(accent, 0.75f), 0.75f);
        renderer_.draw_circle(fx + fw * 0.26f, fy + fh * 0.30f, std::max(1.2f, fh * 0.16f),
                              render::Color::from_hex(0xFFD166FF));
        renderer_.draw_triangle(fx + 0.8f, fy + fh - 0.8f,
                                fx + fw * 0.44f, fy + fh * 0.34f,
                                fx + fw * 0.76f, fy + fh - 0.8f, shade_color(accent, 0.85f));
        renderer_.draw_triangle(fx + fw * 0.46f, fy + fh - 0.8f,
                                fx + fw * 0.74f, fy + fh * 0.48f,
                                fx + fw - 0.8f, fy + fh - 0.8f, accent);
    } else if (kind == FileKind::Video) {
        const float pr = std::max(3.2f, doc_w * 0.28f);
        renderer_.draw_circle(cx, art_cy, pr, with_alpha(accent, 0.28f), accent, 0.9f);
        renderer_.draw_triangle(cx - pr * 0.28f, art_cy - pr * 0.46f,
                                cx + pr * 0.54f, art_cy,
                                cx - pr * 0.28f, art_cy + pr * 0.46f, accent);
    } else if (kind == FileKind::Audio) {
        const float aw = doc_w * 0.24f;
        const float ah = doc_h * 0.22f;
        renderer_.draw_line(cx - aw * 0.45f, art_cy + ah * 0.6f, cx - aw * 0.45f, art_cy - ah * 0.7f, sw, accent);
        renderer_.draw_line(cx + aw * 0.95f, art_cy + ah * 0.35f, cx + aw * 0.95f, art_cy - ah * 0.95f, sw, accent);
        renderer_.draw_line(cx - aw * 0.45f, art_cy - ah * 0.7f, cx + aw * 0.95f, art_cy - ah * 0.95f, sw + 0.5f, accent);
        renderer_.draw_circle(cx - aw * 0.85f, art_cy + ah * 0.65f, std::max(1.5f, aw * 0.55f), accent);
        renderer_.draw_circle(cx + aw * 0.55f, art_cy + ah * 0.42f, std::max(1.5f, aw * 0.55f), accent);
    } else if (kind == FileKind::Code) {
        // Crisp < /> code chevrons
        const float cw = doc_w * 0.28f;
        const float ch = doc_h * 0.14f;
        renderer_.draw_line(cx - cw * 0.48f, art_cy - ch, cx - cw, art_cy, sw, accent);
        renderer_.draw_line(cx - cw, art_cy, cx - cw * 0.48f, art_cy + ch, sw, accent);
        renderer_.draw_line(cx + cw * 0.48f, art_cy - ch, cx + cw, art_cy, sw, accent);
        renderer_.draw_line(cx + cw, art_cy, cx + cw * 0.48f, art_cy + ch, sw, accent);
        if (size >= 16.0f) {
            renderer_.draw_line(cx + cw * 0.16f, art_cy - ch * 1.15f,
                                cx - cw * 0.16f, art_cy + ch * 1.15f, sw * 0.85f, with_alpha(accent, 0.78f));
        }
    } else if (kind == FileKind::Script) {
        // Dark terminal card with vibrant emerald >_ prompt
        const float cw = doc_w * 0.26f;
        const float ch = doc_h * 0.13f;
        renderer_.draw_line(cx - cw, art_cy - ch, cx - cw * 0.25f, art_cy, sw, accent);
        renderer_.draw_line(cx - cw * 0.25f, art_cy, cx - cw, art_cy + ch, sw, accent);
        renderer_.draw_rect({cx, art_cy + ch * 0.55f, cw * 0.95f, sw}, accent, sw * 0.5f);
    } else if (kind == FileKind::Pdf) {
        // Bold coral-red header ribbon + clean document lines
        const float pad = std::max(2.0f, doc_w * 0.14f);
        renderer_.draw_rect({dx + pad, art_cy - doc_h * 0.16f, doc_w - pad * 2.0f,
                             std::max(2.6f, doc_h * 0.14f)}, accent, 1.2f);
        renderer_.draw_rect({dx + pad, art_cy + doc_h * 0.08f, (doc_w - pad * 2.0f) * 0.85f,
                             std::max(1.3f, doc_h * 0.06f)}, with_alpha(th.text_muted, 0.55f), 0.7f);
    } else if (kind == FileKind::Config) {
        // Structured key-value bars with accent dots
        const float pad = std::max(2.0f, doc_w * 0.15f);
        const float bar_h = std::max(1.4f, doc_h * 0.07f);
        for (int i = -1; i <= 1; ++i) {
            const float ly = art_cy + static_cast<float>(i) * doc_h * 0.14f;
            renderer_.draw_circle(dx + pad + 1.2f, ly, std::max(1.0f, bar_h * 0.65f), accent);
            const float bw = (doc_w - pad * 2.0f - 4.0f) * (i == 1 ? 0.68f : 0.95f);
            renderer_.draw_rect({dx + pad + 4.0f, ly - bar_h * 0.5f, std::max(2.0f, bw), bar_h},
                                with_alpha(th.text_secondary, 0.55f), bar_h * 0.5f);
        }
    } else {
        // Clean typographic document lines with subtle top accent rule
        const float pad = std::max(2.0f, doc_w * 0.16f);
        const float bar_h = std::max(1.3f, doc_h * 0.068f);
        const float full_w = std::max(2.0f, doc_w - pad * 2.0f);
        renderer_.draw_rect({dx + pad, art_cy - doc_h * 0.16f, full_w * 0.65f, bar_h + 0.4f},
                            accent, bar_h * 0.5f);
        renderer_.draw_rect({dx + pad, art_cy, full_w, bar_h},
                            with_alpha(th.text_muted, 0.55f), bar_h * 0.5f);
        renderer_.draw_rect({dx + pad, art_cy + doc_h * 0.15f, full_w * 0.78f, bar_h},
                            with_alpha(th.text_muted, 0.42f), bar_h * 0.5f);
    }

    // 5. Crisp extension badge pill at larger sizes (Icons, Tiles, Inspector views)
    if (size >= 26.0f && !badge_text.empty() && kind != FileKind::Archive) {
        const float pill_h = std::round(std::clamp(size * 0.26f, 9.0f, 12.5f));
        const float font_px = std::clamp(pill_h - 3.0f, 6.5f, 9.0f);
        const float tw = renderer_.measure_text(badge_text, font_px, true);
        const float pill_w = std::min(doc_w + 3.0f, std::max(doc_w * 0.66f, std::ceil(tw) + 7.0f));
        const float px = cx - pill_w * 0.5f;
        const float py = dy + doc_h - pill_h - 2.0f;
        renderer_.draw_gradient_rect({px, py, pill_w, pill_h},
                                     mix_color(accent, white, 0.08f), shade_color(accent, 0.84f),
                                     3.0f);
        renderer_.draw_text(badge_text, px + std::round((pill_w - tw) * 0.5f),
                            py + std::round(pill_h * 0.5f + font_px * 0.34f),
                            font_px, white, true);
    }
}

void UiShell::render(uint32_t width, uint32_t height) {
    const auto& th = themes_.active();
    const float w = static_cast<float>(width);
    const float h = static_cast<float>(height);

    hover_tooltip_.clear();

    renderer_.begin_frame(th.window_bg);
    draw_command_bar(w);
    draw_breadcrumb_bar(w);

    const float body_y = kCommandBarH + kBreadcrumbH;
    const float term_h = show_terminal_ ? layout_.terminal_height : 0.0f;
    const float body_h = std::max(0.0f, h - body_y - kStatusBarH - term_h);

    draw_sidebar(0.0f, body_y, layout_.sidebar_width, body_h + term_h);
    renderer_.draw_rect({layout_.sidebar_width, body_y, 1.0f, body_h + term_h}, th.border);

    const float insp_w = show_inspector_ ? layout_.inspector_width : 0.0f;
    const float content_x = layout_.sidebar_width + 1.0f;
    const float content_w = std::max(0.0f, w - content_x - insp_w);
    const auto& tab = tabs_[active_tab_];

    if (tab.split_view) {
        const float left_w = std::floor(content_w * layout_.split_ratio);
        const float right_w = std::max(0.0f, content_w - left_w - 1.0f);
        draw_pane(tab.primary, content_x, body_y, left_w, body_h, !tab.secondary_active, true);
        renderer_.draw_rect({content_x + left_w, body_y, 1.0f, body_h}, th.border);
        draw_pane(tab.secondary, content_x + left_w + 1.0f, body_y, right_w, body_h, tab.secondary_active, true);
    } else {
        draw_pane(tab.primary, content_x, body_y, content_w, body_h, true, false);
    }

    if (show_inspector_) {
        const float ix = w - insp_w;
        renderer_.draw_rect({ix, body_y, 1.0f, body_h + term_h}, th.border);
        renderer_.draw_rect({ix + 1.0f, body_y, std::max(0.0f, insp_w - 1.0f), body_h + term_h},
                            th.sidebar_bg);
        renderer_.push_clip({ix + 1.0f, body_y, std::max(0.0f, insp_w - 1.0f), body_h + term_h});
        renderer_.draw_text("Inspector", ix + 16.0f, body_y + 20.0f, 12.0f, th.text_primary);
        renderer_.draw_rect({ix + 1.0f, body_y + kColHeaderH - 1.0f, std::max(0.0f, insp_w - 1.0f), 1.0f}, th.border);
        const auto& pane = active_pane();
        if (!pane.selected_indices.empty() && pane.selected_indices[0] < pane.entries.size()) {
            const auto& e = pane.entries[pane.selected_indices[0]];
            const float text_max = std::max(40.0f, insp_w - 32.0f);
            renderer_.draw_rect({ix + 16.0f, body_y + 44.0f, std::max(40.0f, insp_w - 32.0f), 84.0f},
                                th.window_bg, th.corner_radius, th.border, 1.0f);
            if (e.is_dir) {
                draw_folder_icon(ix + std::round((insp_w - 38.0f) * 0.5f), body_y + 66.0f, 38.0f, th.folder_tint, e.name);
            } else {
                draw_file_icon(ix + std::round((insp_w - 38.0f) * 0.5f), body_y + 64.0f, 38.0f, e);
            }
            renderer_.draw_text(truncate_text(e.name, text_max, 13.5f),
                                ix + 16.0f, body_y + 150.0f, 13.5f, th.text_primary);
            renderer_.draw_text(friendly_type(e), ix + 16.0f, body_y + 168.0f, 11.5f, th.text_muted);

            float my = body_y + 198.0f;
            auto meta_row = [&](const char* k, const std::string& v, bool mono = false) {
                renderer_.draw_text(k, ix + 16.0f, my, 11.5f, th.text_muted);
                const std::string tv = truncate_text(v, std::max(40.0f, text_max - 86.0f), 11.5f, mono);
                const float vw = renderer_.measure_text(tv, 11.5f, mono);
                renderer_.draw_text(tv, ix + insp_w - 16.0f - vw, my, 11.5f, th.text_secondary, mono);
                my += 22.0f;
            };
            meta_row("Size", e.is_dir ? "—" : format_size(e.size_bytes), true);
            meta_row("Modified", format_mtime(e.mtime_epoch), true);
            meta_row("Mode", fs_core::VirtualFileSystem::format_mode(e.posix_mode, e.is_dir, e.is_symlink), true);
            meta_row("Owner", e.owner_name + ":" + e.group_name, true);
        } else {
            renderer_.draw_text("Select an item to preview metadata",
                                ix + 16.0f, body_y + 56.0f, 12.0f, th.text_muted);
        }
        renderer_.pop_clip();
    }

    if (show_terminal_) {
        renderer_.draw_rect({content_x, body_y + body_h, content_w, 1.0f}, th.border);
        renderer_.draw_rect({content_x, body_y + body_h + 1.0f, content_w, std::max(0.0f, term_h - 1.0f)},
                            th.window_bg);
        renderer_.push_clip({content_x, body_y + body_h + 1.0f, content_w, std::max(0.0f, term_h - 1.0f)});
        renderer_.draw_rect({content_x, body_y + body_h + 1.0f, content_w, 28.0f}, th.toolbar_bg);
        renderer_.draw_rect({content_x, body_y + body_h + 29.0f, content_w, 1.0f}, th.border);
        draw_vector_icon(renderer_, IconKind::Terminal, content_x + 16.0f, body_y + body_h + 15.0f, 14.0f, th.accent);
        const std::string title = "Terminal (F4) — " + active_pane().current_dir.string();
        renderer_.draw_text(truncate_text(title, std::max(40.0f, content_w - 44.0f), 11.5f, true),
                            content_x + 30.0f, body_y + body_h + 19.0f, 11.5f, th.text_secondary, true);
        renderer_.draw_text("$ " + active_pane().current_dir.string(),
                            content_x + 14.0f, body_y + body_h + 52.0f, 12.0f, th.success, true);
        renderer_.pop_clip();
    }

    draw_status_bar(w, h);
    if (drag_active_) {
        draw_drag_overlay(w, h);
    } else if (popup_.open) {
        draw_popup_menu(w, h);
    } else if (!hover_tooltip_.empty()) {
        draw_hover_tooltip(w, h);
    }

    renderer_.end_frame({});
    dirty_ = false;
}

void UiShell::draw_command_bar(float width) {
    const auto& th = themes_.active();
    renderer_.draw_rect({0.0f, 0.0f, width, kCommandBarH}, th.toolbar_bg);
    renderer_.draw_rect({0.0f, kCommandBarH - 1.0f, width, 1.0f}, th.border);

    const auto cmd = layout_command_bar(width, renderer_, tabs_[active_tab_], active_pane(),
                                        !clipboard_paths_.empty(), vfs_.can_undo(),
                                        is_trash_dir(active_pane().current_dir),
                                        show_terminal_, show_inspector_, popup_);

    // Recessed View Mode Switcher container
    renderer_.draw_rect(cmd.view_switch_box, th.window_bg, th.corner_radius, th.border, 1.0f);

    // Subtle 18px vertical hairline dividers between button groups
    for (float dx : cmd.dividers_x) {
        renderer_.draw_rect({dx, 12.0f, 1.0f, 18.0f}, th.border);
    }

    for (const auto& b : cmd.buttons) {
        const bool hovered = !popup_.open && !b.disabled && b.rect.contains(hover_x_, hover_y_);
        if (hovered && !b.tooltip.empty()) {
            hover_tooltip_ = b.tooltip;
            hover_tooltip_anchor_ = b.rect;
        }

        if (b.in_segment) {
            if (b.active) {
                renderer_.draw_rect(b.rect, th.elevated_bg, 4.0f, th.border_subtle, 1.0f);
            } else if (hovered) {
                renderer_.draw_rect(b.rect, th.hover, 4.0f);
            }
            const render::Color ic = b.active ? th.accent : (hovered ? th.text_primary : th.text_secondary);
            draw_vector_icon(renderer_, b.icon, b.rect.x + b.rect.w * 0.5f, b.rect.y + b.rect.h * 0.5f, 14.0f, ic);
            continue;
        }

        if (b.active) {
            renderer_.draw_rect(b.rect, th.accent_soft, th.corner_radius, with_alpha(th.accent, 0.45f), 1.0f);
        } else if (b.danger && hovered) {
            renderer_.draw_rect(b.rect, with_alpha(th.danger, 0.18f), th.corner_radius, with_alpha(th.danger, 0.5f), 1.0f);
        } else if (hovered) {
            renderer_.draw_rect(b.rect, th.hover, th.corner_radius);
        }

        const render::Color fg = b.disabled
                                     ? with_alpha(th.text_muted, 0.36f)
                                     : (b.danger
                                            ? th.danger
                                            : (b.active ? th.accent : (hovered ? th.text_primary : th.text_secondary)));
        const float cy = b.rect.y + b.rect.h * 0.5f;
        if (b.label.empty()) {
            if (b.has_dropdown) {
                draw_vector_icon(renderer_, b.icon, b.rect.x + 13.0f, cy, 14.5f, fg);
                draw_vector_icon(renderer_, IconKind::ChevronDown, b.rect.x + b.rect.w - 9.0f, cy + 0.5f, 8.5f, fg);
            } else {
                draw_vector_icon(renderer_, b.icon, b.rect.x + b.rect.w * 0.5f, cy, 15.0f, fg);
            }
        } else {
            draw_vector_icon(renderer_, b.icon, b.rect.x + 14.0f, cy, 14.5f, fg);
            renderer_.draw_text(b.label, b.rect.x + 26.0f, cy + 4.5f, 12.0f, fg);
            if (b.has_dropdown) {
                draw_vector_icon(renderer_, IconKind::ChevronDown, b.rect.x + b.rect.w - 10.0f, cy + 0.5f, 8.5f,
                                 with_alpha(fg, 0.85f));
            }
        }
    }
}

void UiShell::draw_breadcrumb_bar(float width) {
    const auto& th = themes_.active();
    renderer_.draw_rect({0.0f, kCommandBarH, width, kBreadcrumbH}, th.surface_bg);
    renderer_.draw_rect({0.0f, kCommandBarH + kBreadcrumbH - 1.0f, width, 1.0f}, th.border);

    const auto nl = layout_nav_bar(width);
    const auto& pane = active_pane();
    const bool can_back = !pane.back_history.empty();
    const bool can_fwd = !pane.forward_history.empty();
    const bool can_up = pane.current_dir.has_parent_path() && pane.current_dir != pane.current_dir.parent_path();

    auto draw_nav_btn = [&](const render::Rect& rect, IconKind icon, bool enabled, const char* tip) {
        const bool hovered = !popup_.open && enabled && rect.contains(hover_x_, hover_y_);
        if (hovered) {
            renderer_.draw_rect(rect, th.hover, th.corner_radius);
            hover_tooltip_ = tip;
            hover_tooltip_anchor_ = rect;
        }
        const render::Color c = enabled
                                    ? (hovered ? th.text_primary : th.text_secondary)
                                    : with_alpha(th.text_muted, 0.35f);
        draw_vector_icon(renderer_, icon, rect.x + rect.w * 0.5f, rect.y + rect.h * 0.5f, 14.5f, c);
    };

    draw_nav_btn(nl.back_btn, IconKind::ArrowLeft, can_back, "Back");
    draw_nav_btn(nl.fwd_btn, IconKind::ArrowRight, can_fwd, "Forward");
    draw_nav_btn(nl.up_btn, IconKind::ArrowUp, can_up, "Up one folder (Backspace)");
    draw_nav_btn(nl.refresh_btn, IconKind::Refresh, true, "Refresh folder (F5)");

    // Recessed Address / Breadcrumb Box
    const bool editing_path = (focus_input_ == FocusInput::AddressBar);
    renderer_.draw_rect(nl.address_box, th.window_bg, th.corner_radius,
                        editing_path ? th.accent : th.border, 1.0f);
    renderer_.push_clip({nl.address_box.x + 2.0f, nl.address_box.y + 1.0f,
                         std::max(0.0f, nl.address_box.w - 4.0f), nl.address_box.h - 2.0f});
    if (editing_path) {
        const std::string display = path_draft_ + "|";
        renderer_.draw_text(display, nl.address_box.x + 8.0f, nl.address_box.y + 18.0f,
                            12.0f, th.text_primary, true);
    } else {
        const auto segs = layout_breadcrumbs(pane.current_dir, nl.address_box, renderer_);
        for (size_t i = 0; i < segs.size(); ++i) {
            const auto& s = segs[i];
            const bool is_last = (i + 1 == segs.size());
            const bool hovered = !popup_.open && s.rect.contains(hover_x_, hover_y_);
            if (hovered) renderer_.draw_rect(s.rect, th.hover, 4.0f);
            renderer_.draw_text(s.label, s.rect.x + 6.0f, s.rect.y + 15.0f, 12.0f,
                                (is_last || hovered) ? th.text_primary : th.text_secondary,
                                i == 0 && s.label == "/");
            if (!is_last) {
                draw_vector_icon(renderer_, IconKind::ChevronRight,
                                 s.rect.x + s.rect.w + 7.0f, s.rect.y + s.rect.h * 0.5f,
                                 9.5f, with_alpha(th.text_muted, 0.7f));
            }
        }
    }
    renderer_.pop_clip();

    // Recessed Search / Filter Box
    const bool search_active = (focus_input_ == FocusInput::SearchFilter) || !pane.filter_query.empty();
    renderer_.draw_rect(nl.search_box, th.window_bg, th.corner_radius,
                        search_active ? th.accent : th.border, 1.0f);
    draw_vector_icon(renderer_, IconKind::Search,
                     nl.search_box.x + 14.0f, nl.search_box.y + nl.search_box.h * 0.5f,
                     13.0f, th.text_muted);

    const float text_max = std::max(24.0f, nl.search_box.w - (pane.filter_query.empty() ? 32.0f : 48.0f));
    renderer_.push_clip({nl.search_box.x + 24.0f, nl.search_box.y + 1.0f, text_max, nl.search_box.h - 2.0f});
    if (pane.filter_query.empty() && focus_input_ != FocusInput::SearchFilter) {
        renderer_.draw_text(truncate_text("Filter folder (Ctrl+F)", text_max, 12.0f),
                            nl.search_box.x + 26.0f, nl.search_box.y + 18.0f, 12.0f, th.text_muted);
    } else {
        const std::string qtxt = pane.filter_query + (focus_input_ == FocusInput::SearchFilter ? "|" : "");
        renderer_.draw_text(qtxt, nl.search_box.x + 26.0f, nl.search_box.y + 18.0f, 12.0f, th.text_primary);
    }
    renderer_.pop_clip();

    if (!pane.filter_query.empty()) {
        draw_vector_icon(renderer_, IconKind::Close,
                         nl.search_clear_btn.x + nl.search_clear_btn.w * 0.5f,
                         nl.search_clear_btn.y + nl.search_clear_btn.h * 0.5f,
                         10.0f, th.text_muted);
    }
}

void UiShell::draw_sidebar(float x, float y, float w, float h) {
    const auto& th = themes_.active();
    renderer_.draw_rect({x, y, w, h}, th.sidebar_bg);
    renderer_.push_clip({x, y, w, h});

    // 1. Places | Tree (F7) Segmented Switcher
    const render::Rect seg_box{x + 10.0f, y + 10.0f, std::max(40.0f, w - 20.0f), 26.0f};
    renderer_.draw_rect(seg_box, th.window_bg, th.corner_radius, th.border, 1.0f);
    const float half_w = (seg_box.w - 4.0f) * 0.5f;
    const render::Rect places_tab{seg_box.x + 2.0f, seg_box.y + 2.0f, half_w, seg_box.h - 4.0f};
    const render::Rect tree_tab{seg_box.x + 2.0f + half_w, seg_box.y + 2.0f, half_w, seg_box.h - 4.0f};

    if (!show_folders_tree_) {
        renderer_.draw_rect(places_tab, th.elevated_bg, 4.0f);
    } else {
        renderer_.draw_rect(tree_tab, th.elevated_bg, 4.0f);
    }
    {
        const float pw = renderer_.measure_text("Places", 11.5f, false);
        renderer_.draw_text("Places", places_tab.x + std::round((places_tab.w - pw) * 0.5f),
                            places_tab.y + 15.0f, 11.5f,
                            !show_folders_tree_ ? th.text_primary : th.text_muted);
        const std::string tlbl = w >= 210.0f ? "Tree (F7)" : "Tree";
        const float tw = renderer_.measure_text(tlbl, 11.5f, false);
        const float tx = tree_tab.x + std::round((tree_tab.w - tw - 15.0f) * 0.5f);
        draw_vector_icon(renderer_, IconKind::FolderTree, tx + 5.0f, tree_tab.y + tree_tab.h * 0.5f,
                         11.5f, show_folders_tree_ ? th.text_primary : th.text_muted);
        renderer_.draw_text(tlbl, tx + 15.0f, tree_tab.y + 15.0f, 11.5f,
                            show_folders_tree_ ? th.text_primary : th.text_muted);
    }
    renderer_.draw_rect({x, y + 42.0f, w, 1.0f}, th.border_subtle);

    const float sb_view_y = y + 43.0f;
    const float sb_view_h = std::max(0.0f, h - 43.0f);
    const float sb_content_h = sidebar_content_height();
    const float max_sb_scroll = std::max(0.0f, sb_content_h - sb_view_h);
    sidebar_scroll_offset_ = std::clamp(sidebar_scroll_offset_, 0.0f, max_sb_scroll);

    renderer_.push_clip({x, sb_view_y, w, sb_view_h});
    const bool pointer_in_body = !popup_.open && hover_x_ >= x && hover_x_ <= x + w &&
                                 hover_y_ >= sb_view_y && hover_y_ <= y + h;

    // 2. Tabs Section
    float ty = y + 46.0f - sidebar_scroll_offset_;
    renderer_.draw_text("Tabs", x + 16.0f, ty + 12.0f, 11.0f, th.text_muted);
    const render::Rect add_btn{x + w - 28.0f, ty - 2.0f, 18.0f, 18.0f};
    const bool add_hover = pointer_in_body && add_btn.contains(hover_x_, hover_y_);
    if (add_hover) {
        renderer_.draw_rect(add_btn, th.hover, 4.0f);
        hover_tooltip_ = "New tab (Ctrl+T)";
        hover_tooltip_anchor_ = add_btn;
    }
    draw_vector_icon(renderer_, IconKind::Plus, add_btn.x + 9.0f, add_btn.y + 9.0f,
                     11.0f, add_hover ? th.text_primary : th.text_muted);

    ty += 20.0f;
    for (size_t i = 0; i < tabs_.size(); ++i) {
        const bool active = (i == active_tab_);
        const render::Rect row_rect{x + 10.0f, ty, std::max(0.0f, w - 20.0f), 26.0f};
        if (ty + 26.0f >= sb_view_y && ty <= y + h) {
            const bool hovered = pointer_in_body && row_rect.contains(hover_x_, hover_y_);
            if (active) {
                renderer_.draw_rect(row_rect, th.selection, th.corner_radius);
            } else if (hovered) {
                renderer_.draw_rect(row_rect, th.hover, th.corner_radius);
            }

            draw_folder_icon(x + 18.0f, ty + 7.5f, 12.5f, active ? th.accent : th.folder_tint);
            std::string tab_label = tabs_[i].title;
            if (tabs_[i].split_view) {
                const std::string rtitle = tabs_[i].secondary.current_dir.filename().empty()
                                               ? "/"
                                               : tabs_[i].secondary.current_dir.filename().string();
                tab_label += " | " + rtitle;
            }
            const float label_max = std::max(24.0f, w - (tabs_.size() > 1 ? 66.0f : 48.0f));
            renderer_.draw_text(truncate_text(tab_label, label_max, 12.5f),
                                x + 36.0f, ty + 17.0f, 12.5f,
                                active ? th.text_primary : th.text_secondary);

            if (tabs_.size() > 1 && (hovered || active)) {
                draw_vector_icon(renderer_, IconKind::Close, x + w - 21.0f, ty + 13.0f, 9.5f, th.text_muted);
            }
        }
        ty += 28.0f;
    }

    renderer_.draw_rect({x + 12.0f, ty + 4.0f, std::max(0.0f, w - 24.0f), 1.0f}, th.border_subtle);
    ty += 12.0f;

    const auto cur = active_pane().current_dir;

    if (show_folders_tree_) {
        std::vector<std::pair<int, std::filesystem::path>> nodes = {
            {0, std::filesystem::path("/")},
            {1, xdg_.user_dirs().home.parent_path()},
            {2, xdg_.user_dirs().home},
        };
        for (const auto& place : build_places(xdg_.user_dirs(), xdg_)) {
            if (place.target != xdg_.user_dirs().home) nodes.push_back({3, place.target});
        }
        for (const auto& [depth, path] : nodes) {
            if (ty + 25.0f >= sb_view_y && ty <= y + h) {
                const bool active = (cur == path);
                const render::Rect row_rect{x + 8.0f, ty, std::max(0.0f, w - 16.0f), 25.0f};
                const bool hovered = pointer_in_body && row_rect.contains(hover_x_, hover_y_);
                if (active) renderer_.draw_rect(row_rect, th.selection, th.corner_radius);
                else if (hovered) renderer_.draw_rect(row_rect, th.hover, th.corner_radius);

                const float ix = x + 14.0f + static_cast<float>(depth) * 12.0f;
                draw_folder_icon(ix, ty + 6.5f, 12.5f, th.folder_tint);
                const std::string lbl = is_trash_dir(path) ? "Trash" : (path == "/" ? "/" : path.filename().string());
                renderer_.draw_text(truncate_text(lbl, std::max(24.0f, w - (ix - x) - 28.0f), 12.0f),
                                    ix + 18.0f, ty + 16.5f, 12.0f,
                                    active ? th.text_primary : th.text_secondary);
            }
            ty += 26.0f;
        }
    } else {
        // 3. Places Section
        if (ty + 20.0f >= sb_view_y && ty <= y + h) {
            renderer_.draw_text("Places", x + 16.0f, ty + 12.0f, 11.0f, th.text_muted);
        }
        ty += 20.0f;
        for (const auto& place : build_places(xdg_.user_dirs(), xdg_)) {
            if (ty + 26.0f >= sb_view_y && ty <= y + h) {
                const bool active = place.is_trash ? is_trash_dir(cur) : (cur == place.target);
                const render::Rect row_rect{x + 10.0f, ty, std::max(0.0f, w - 20.0f), 26.0f};
                const bool hovered = pointer_in_body && row_rect.contains(hover_x_, hover_y_);
                if (active) {
                    renderer_.draw_rect(row_rect, th.selection, th.corner_radius);
                } else if (hovered) {
                    renderer_.draw_rect(row_rect, th.hover, th.corner_radius);
                }
                render::Color place_col = th.text_secondary;
                if (active) {
                    place_col = th.accent;
                } else if (place.is_trash) {
                    place_col = cached_trash_count_ > 0 ? th.danger : mix_color(th.text_secondary, th.danger, 0.35f);
                } else {
                    switch (place.icon) {
                        case IconKind::Home: place_col = mix_color(th.accent, th.text_primary, 0.15f); break;
                        case IconKind::Monitor: place_col = render::Color::from_hex(0x64B5F6FF); break;
                        case IconKind::Document: place_col = render::Color::from_hex(0x7CC4FAFF); break;
                        case IconKind::Download: place_col = render::Color::from_hex(0x3FB984FF); break;
                        case IconKind::Image: place_col = render::Color::from_hex(0x2EC4B6FF); break;
                        case IconKind::Music: place_col = render::Color::from_hex(0xF472B6FF); break;
                        case IconKind::Video: place_col = render::Color::from_hex(0xA78BFAFF); break;
                        default: break;
                    }
                }
                draw_vector_icon(renderer_, place.icon, x + 23.0f, ty + 13.0f, 15.0f, place_col);

                float right_reserve = 50.0f;
                if (place.is_trash) {
                    const render::Rect trash_menu_btn{x + w - 32.0f, ty + 3.0f, 20.0f, 20.0f};
                    if (hovered || active) {
                        const bool mhov = pointer_in_body && trash_menu_btn.contains(hover_x_, hover_y_);
                        if (mhov) {
                            renderer_.draw_rect(trash_menu_btn, th.elevated_bg, 4.0f);
                            hover_tooltip_ = "Trash menu (Empty Trash)";
                            hover_tooltip_anchor_ = trash_menu_btn;
                        }
                        draw_vector_icon(renderer_, IconKind::DotsVertical,
                                         trash_menu_btn.x + trash_menu_btn.w * 0.5f,
                                         trash_menu_btn.y + trash_menu_btn.h * 0.5f,
                                         12.0f, mhov ? th.text_primary : th.text_muted);
                        right_reserve = 74.0f;
                    }
                    if (cached_trash_count_ > 0) {
                        const std::string cnt = std::to_string(cached_trash_count_);
                        const float cw = renderer_.measure_text(cnt, 10.5f, true);
                        const float bw = std::max(18.0f, std::ceil(cw) + 10.0f);
                        const float bx = (hovered || active) ? (x + w - 36.0f - bw) : (x + w - 16.0f - bw);
                        renderer_.draw_rect({bx, ty + 5.0f, bw, 16.0f}, with_alpha(th.danger, 0.2f), 8.0f);
                        renderer_.draw_text(cnt, bx + std::round((bw - cw) * 0.5f), ty + 16.5f, 10.5f, th.danger, true);
                        right_reserve = std::max(right_reserve, (x + w - bx) + 46.0f);
                    }
                }

                renderer_.draw_text(truncate_text(place.label, std::max(24.0f, w - right_reserve), 12.5f),
                                    x + 39.0f, ty + 17.0f, 12.5f,
                                    (active || hovered) ? th.text_primary : th.text_secondary);
            }
            ty += 28.0f;
        }

        // 4. Devices Section (all detected mounted & unmounted storage devices)
        if (!mounts_.empty()) {
            if (ty + 32.0f >= sb_view_y && ty <= y + h) {
                renderer_.draw_rect({x + 12.0f, ty + 4.0f, std::max(0.0f, w - 24.0f), 1.0f}, th.border_subtle);
                renderer_.draw_text("Devices", x + 16.0f, ty + 24.0f, 11.0f, th.text_muted);
            }
            ty += 32.0f;
            for (size_t i = 0; i < mounts_.size(); ++i) {
                if (ty + 46.0f >= sb_view_y && ty <= y + h) {
                    const auto& m = mounts_[i];
                    const bool active = m.mounted && !m.target.empty() && (cur == m.target);
                    const render::Rect row_rect{x + 10.0f, ty, std::max(0.0f, w - 20.0f), 46.0f};
                    const bool hovered = pointer_in_body && row_rect.contains(hover_x_, hover_y_);
                    if (active) renderer_.draw_rect(row_rect, th.selection, th.corner_radius);
                    else if (hovered) renderer_.draw_rect(row_rect, th.hover, th.corner_radius);

                    if (hovered) {
                        hover_tooltip_ = m.mounted
                                             ? (m.target.string() + " (" + m.device + ")")
                                             : ("Click to mount " + m.device);
                        hover_tooltip_anchor_ = row_rect;
                    }

                    const render::Color icon_col =
                        active ? th.accent : (m.mounted ? th.text_secondary : th.text_muted);
                    draw_vector_icon(renderer_, IconKind::HardDrive, x + 23.0f, ty + 13.0f, 14.5f, icon_col);

                    const std::string mount_label =
                        !m.label.empty()
                            ? m.label
                            : (m.target == "/" ? "Root (/)"
                                               : (!m.target.empty() ? m.target.filename().string() : m.device));
                    const render::Color label_col =
                        (active || hovered) ? th.text_primary
                                            : (m.mounted ? th.text_secondary : th.text_muted);
                    renderer_.draw_text(truncate_text(mount_label, std::max(24.0f, w - 50.0f), 12.0f),
                                        x + 37.0f, ty + 17.0f, 12.0f, label_col);

                    const float bar_x = x + 37.0f;
                    const float bar_w = std::max(30.0f, w - 55.0f);
                    renderer_.draw_rect({bar_x, ty + 24.0f, bar_w, 4.0f},
                                        m.mounted ? th.border : with_alpha(th.border, 0.45f), 2.0f);
                    if (m.mounted && m.total_bytes > 0) {
                        const float pct = std::clamp(
                            static_cast<float>(m.used_bytes) / static_cast<float>(m.total_bytes), 0.0f, 1.0f);
                        if (pct > 0.01f) {
                            renderer_.draw_rect({bar_x, ty + 24.0f, std::max(4.0f, bar_w * pct), 4.0f},
                                                pct > 0.85f ? th.warning : th.accent, 2.0f);
                        }
                    }

                    const std::string left_meta = m.mounted ? m.fs_type : (m.fs_type + " · Unmounted");
                    const std::string cap = m.mounted
                                                ? (format_drive_gb(m.used_bytes) + " / " + format_drive_gb(m.total_bytes))
                                                : (m.total_bytes > 0 ? format_drive_gb(m.total_bytes) : "");
                    const float cap_w = cap.empty() ? 0.0f : renderer_.measure_text(cap, 10.0f, true);
                    const float left_max_w = std::max(24.0f, bar_w - (cap_w > 0.0f ? cap_w + 8.0f : 0.0f));
                    renderer_.draw_text(truncate_text(left_meta, left_max_w, 10.0f, true),
                                        bar_x, ty + 40.0f, 10.0f, th.text_muted, true);
                    if (!cap.empty() && bar_x + cap_w + 32.0f < x + w - 12.0f) {
                        renderer_.draw_text(cap, bar_x + bar_w - cap_w, ty + 40.0f, 10.0f, th.text_muted, true);
                    }
                }
                ty += 52.0f;
            }
        }
    }

    // Subtle sidebar scrollbar thumb when content overflows
    if (max_sb_scroll > 0.5f && sb_view_h > 24.0f) {
        const float thumb_h = std::max(24.0f, sb_view_h * (sb_view_h / std::max(sb_view_h, sb_content_h)));
        const float frac = std::clamp(sidebar_scroll_offset_ / max_sb_scroll, 0.0f, 1.0f);
        const float thumb_y = sb_view_y + 4.0f + frac * std::max(0.0f, sb_view_h - thumb_h - 8.0f);
        renderer_.draw_rect({x + w - 5.0f, thumb_y, 3.0f, thumb_h}, with_alpha(th.text_muted, 0.35f), 1.5f);
    }

    renderer_.pop_clip();
    renderer_.pop_clip();
}

void UiShell::draw_pane(const PaneState& pane, float x, float y, float w, float h,
                        bool active, bool show_active_accent) {
    const auto& th = themes_.active();
    renderer_.draw_rect({x, y, w, h}, th.surface_bg);
    renderer_.push_clip({x, y, w, h});

    if (show_active_accent && active) {
        renderer_.draw_rect({x, y, w, 2.0f}, th.accent);
    }

    const bool in_trash = is_trash_dir(pane.current_dir);
    float pane_top = y;
    float pane_h = h;

    // Dedicated Trash Banner Bar (Restore Selected + Empty Trash)
    if (in_trash) {
        const auto tb = layout_trash_banner(x, y, w, renderer_);
        renderer_.draw_rect(tb.bar, th.toolbar_bg);
        renderer_.draw_rect({x, y + kTrashBannerH - 1.0f, w, 1.0f}, th.border);
        draw_vector_icon(renderer_, IconKind::Trash, x + 22.0f, y + kTrashBannerH * 0.5f, 15.0f,
                         cached_trash_count_ > 0 ? th.danger : th.text_muted);

        const std::string summary =
            cached_trash_count_ == 0
                ? "Trash is empty"
                : ("Trash — " + std::to_string(cached_trash_count_) +
                   (cached_trash_count_ == 1 ? " item" : " items"));
        const float sum_max = std::max(40.0f, tb.restore_btn.x - (x + 38.0f) - 10.0f);
        renderer_.draw_text(truncate_text(summary, sum_max, 12.5f),
                            x + 38.0f, y + 24.5f, 12.5f, th.text_primary);

        // Restore Selected button
        const bool can_restore = !pane.selected_indices.empty();
        const bool rest_hov = !popup_.open && can_restore && tb.restore_btn.contains(hover_x_, hover_y_);
        if (rest_hov) {
            hover_tooltip_ = "Restore selected items to original folder";
            hover_tooltip_anchor_ = tb.restore_btn;
        }
        renderer_.draw_rect(tb.restore_btn,
                            rest_hov ? th.hover : th.elevated_bg,
                            th.corner_radius,
                            can_restore ? th.border : th.border_subtle, 1.0f);
        const render::Color rfg = can_restore ? (rest_hov ? th.text_primary : th.text_secondary)
                                              : with_alpha(th.text_muted, 0.4f);
        draw_vector_icon(renderer_, IconKind::Restore, tb.restore_btn.x + 14.0f,
                         tb.restore_btn.y + tb.restore_btn.h * 0.5f, 13.5f, rfg);
        renderer_.draw_text("Restore Selected", tb.restore_btn.x + 26.0f, tb.restore_btn.y + 18.0f, 12.0f, rfg);

        // Empty Trash button (danger accented)
        const bool can_empty = cached_trash_count_ > 0;
        const bool emp_hov = !popup_.open && can_empty && tb.empty_btn.contains(hover_x_, hover_y_);
        if (emp_hov) {
            hover_tooltip_ = "Permanently delete all items in Trash";
            hover_tooltip_anchor_ = tb.empty_btn;
        }
        const render::Color ebg = can_empty
                                      ? with_alpha(th.danger, emp_hov ? 0.28f : 0.16f)
                                      : th.elevated_bg;
        const render::Color ebd = can_empty ? with_alpha(th.danger, 0.55f) : th.border_subtle;
        const render::Color efg = can_empty ? th.danger : with_alpha(th.text_muted, 0.4f);
        renderer_.draw_rect(tb.empty_btn, ebg, th.corner_radius, ebd, 1.0f);
        draw_vector_icon(renderer_, IconKind::Trash, tb.empty_btn.x + 14.0f,
                         tb.empty_btn.y + tb.empty_btn.h * 0.5f, 13.5f, efg);
        renderer_.draw_text("Empty Trash", tb.empty_btn.x + 26.0f, tb.empty_btn.y + 18.0f, 12.0f, efg);

        pane_top += kTrashBannerH;
        pane_h = std::max(0.0f, pane_h - kTrashBannerH);
    }

    const auto visible = filtered_entry_indices(pane);

    // ----- DETAILS VIEW -----
    if (pane.view_mode == ViewMode::Details) {
        renderer_.draw_rect({x, pane_top + (show_active_accent && active && !in_trash ? 2.0f : 0.0f), w, kColHeaderH},
                            th.surface_bg);
        renderer_.draw_rect({x, pane_top + kColHeaderH - 1.0f, w, 1.0f}, th.border);

        const bool show_owner = w >= 580.0f;
        const bool show_mode = w >= 380.0f;
        const bool show_size = w >= 470.0f;
        const bool show_type = w >= 800.0f;
        const bool show_mod = w >= 680.0f;

        float rx = x + w - 38.0f;
        float owner_r = 0.0f, mode_r = 0.0f, size_r = 0.0f, type_x = 0.0f, mod_x = 0.0f;
        if (show_owner) { owner_r = rx; rx -= 94.0f; }
        if (show_mode)  { mode_r = rx;  rx -= 94.0f; }
        if (show_size)  { size_r = rx;  rx -= 82.0f; }
        if (show_type)  { type_x = rx - 102.0f; rx -= 108.0f; }
        if (show_mod)   { mod_x = rx - 126.0f;  rx -= 134.0f; }

        const float name_x = x + 38.0f;
        const float name_max_w = std::max(72.0f, rx - name_x - 10.0f);

        auto draw_hdr = [&](const char* label, SortColumn col, float hx, bool right_align) {
            const bool sorted = (pane.sort_column == col);
            const render::Color c = sorted ? th.text_primary : th.text_muted;
            const float tw = renderer_.measure_text(label, 11.5f, false);
            const float tx = right_align ? (hx - tw - (sorted ? 12.0f : 0.0f)) : hx;
            renderer_.draw_text(label, tx, pane_top + 19.0f, 11.5f, c);
            if (sorted) {
                draw_vector_icon(renderer_, pane.sort_ascending ? IconKind::ChevronUp : IconKind::ChevronDown,
                                 tx + tw + 7.0f, pane_top + 15.0f, 9.5f, th.accent);
            }
        };

        draw_hdr("Name", SortColumn::Name, name_x, false);
        if (show_mod)   draw_hdr("Date modified", SortColumn::Modified, mod_x, false);
        if (show_type)  draw_hdr("Type", SortColumn::Type, type_x, false);
        if (show_size)  draw_hdr("Size", SortColumn::Size, size_r, true);
        if (show_mode)  draw_hdr("Mode", SortColumn::Permissions, mode_r, true);
        if (show_owner) draw_hdr("Owner", SortColumn::Owner, owner_r, true);

        const float list_y = pane_top + kColHeaderH;
        const float list_h = std::max(0.0f, pane_h - kColHeaderH - 2.0f);
        renderer_.push_clip({x, list_y, w, list_h});

        const float row_h = std::round(th.row_height * layout_.zoom_level);
        const float icon_sz = std::round(15.0f * std::min(1.25f, layout_.zoom_level));
        const float content_h = static_cast<float>(visible.size()) * row_h + 8.0f;
        const bool has_scrollbar = content_h > list_h;
        const float row_right_pad = has_scrollbar ? 14.0f : 6.0f;

        float row_y = list_y + 4.0f - pane.scroll_offset;
        for (size_t vi = 0; vi < visible.size(); ++vi) {
            if (row_y + row_h >= list_y && row_y <= list_y + list_h) {
                const size_t idx = visible[vi];
                const auto& e = pane.entries[idx];
                const bool selected =
                    std::find(pane.selected_indices.begin(), pane.selected_indices.end(), idx) !=
                    pane.selected_indices.end();
                const render::Rect row_rect{
                    x + 6.0f, row_y + 1.0f, std::max(0.0f, w - 6.0f - row_right_pad), row_h - 2.0f};
                const bool hovered = !popup_.open && hover_y_ >= list_y && hover_y_ <= list_y + list_h &&
                                     row_rect.contains(hover_x_, hover_y_);

                if (selected) {
                    renderer_.draw_rect(row_rect, th.selection, th.corner_radius, th.selected_border, 1.0f);
                } else if (hovered) {
                    renderer_.draw_rect(row_rect, th.hover, th.corner_radius);
                }

                const float icon_y = row_y + std::round((row_h - icon_sz) * 0.5f);
                if (e.is_dir) {
                    draw_folder_icon(x + 15.0f, icon_y, icon_sz, th.folder_tint, e.name);
                } else {
                    draw_file_icon(x + 15.0f, icon_y, icon_sz, e);
                }

                const float text_y = row_y + std::round(row_h * 0.5f + 4.5f);
                if (active && focus_input_ == FocusInput::RenameRow && rename_entry_idx_ == idx) {
                    const render::Rect rbox{name_x - 4.0f, row_y + 3.0f, std::max(90.0f, name_max_w), row_h - 6.0f};
                    renderer_.draw_rect(rbox, th.window_bg, 4.0f, th.accent, 1.0f);
                    renderer_.draw_text(rename_draft_ + "|", name_x, text_y, 12.5f, th.text_primary);
                } else {
                    renderer_.draw_text(truncate_text(e.name, name_max_w, 13.0f),
                                        name_x, text_y, 13.0f,
                                        selected || e.is_dir ? th.text_primary : th.text_secondary);
                }

                if (show_mod) {
                    renderer_.draw_text(format_mtime(e.mtime_epoch), mod_x, text_y, 11.5f, th.text_secondary, true);
                }
                if (show_type) {
                    renderer_.draw_text(truncate_text(friendly_type(e), 96.0f, 11.5f),
                                        type_x, text_y, 11.5f, th.text_muted);
                }
                if (show_size) {
                    const std::string sz = e.is_dir ? "—" : format_size(e.size_bytes);
                    const float sz_w = renderer_.measure_text(sz, 11.5f, true);
                    renderer_.draw_text(sz, size_r - sz_w, text_y, 11.5f, th.text_secondary, true);
                }
                if (show_mode) {
                    const std::string md = fs_core::VirtualFileSystem::format_mode(e.posix_mode, e.is_dir, e.is_symlink);
                    const float md_w = renderer_.measure_text(md, 11.0f, true);
                    renderer_.draw_text(md, mode_r - md_w, text_y, 11.0f, th.text_muted, true);
                }
                if (show_owner) {
                    const std::string ow = truncate_text(e.owner_name + ":" + e.group_name, 84.0f, 11.0f, true);
                    const float ow_w = renderer_.measure_text(ow, 11.0f, true);
                    renderer_.draw_text(ow, owner_r - ow_w, text_y, 11.0f, th.text_muted, true);
                }

                // Left-click row action button (⋮) visible on hover or selection
                if (hovered || selected) {
                    const render::Rect menu_btn{x + w - row_right_pad - 26.0f,
                                                row_y + std::round((row_h - 22.0f) * 0.5f),
                                                22.0f, 22.0f};
                    const bool mhov = !popup_.open && menu_btn.contains(hover_x_, hover_y_);
                    if (mhov) {
                        renderer_.draw_rect(menu_btn, th.elevated_bg, 4.0f, th.border, 1.0f);
                        hover_tooltip_ = "Item actions";
                        hover_tooltip_anchor_ = menu_btn;
                    }
                    draw_vector_icon(renderer_, IconKind::DotsVertical,
                                     menu_btn.x + menu_btn.w * 0.5f,
                                     menu_btn.y + menu_btn.h * 0.5f,
                                     13.0f, mhov ? th.text_primary : th.text_muted);
                }
            }
            row_y += row_h;
        }

        if (visible.empty()) {
            const std::string msg =
                in_trash ? "Trash is empty"
                         : (pane.filter_query.empty() ? "This folder is empty" : "No files match active filter");
            const float ew = renderer_.measure_text(msg, 13.0f, false);
            renderer_.draw_text(msg, x + std::round((w - ew) * 0.5f), list_y + 56.0f, 13.0f, th.text_muted);
        }

        if (has_scrollbar && list_h > 24.0f) {
            const float track_h = list_h - 8.0f;
            const float thumb_h = std::max(28.0f, track_h * (list_h / content_h));
            const float max_scroll = std::max(1.0f, content_h - list_h);
            const float frac = std::clamp(pane.scroll_offset / max_scroll, 0.0f, 1.0f);
            renderer_.draw_rect({x + w - kScrollbarW - 3.0f, list_y + 4.0f + frac * (track_h - thumb_h),
                                 kScrollbarW, thumb_h}, th.border, 3.0f);
        }
        renderer_.pop_clip();
    } else if (pane.view_mode == ViewMode::Icons) {
        const float card_w = std::round(104.0f * layout_.zoom_level);
        const float card_h = std::round(94.0f * layout_.zoom_level);
        const float gap = 8.0f;
        const int cols = std::max(1, static_cast<int>((w - 24.0f + gap) / (card_w + gap)));
        const float icon_sz = std::round(36.0f * layout_.zoom_level);

        renderer_.push_clip({x, pane_top, w, pane_h});
        for (size_t vi = 0; vi < visible.size(); ++vi) {
            const int col = static_cast<int>(vi) % cols;
            const int row = static_cast<int>(vi) / cols;
            const float cx = x + 12.0f + static_cast<float>(col) * (card_w + gap);
            const float cy = pane_top + 12.0f + static_cast<float>(row) * (card_h + gap) - pane.scroll_offset;
            if (cy + card_h < pane_top || cy > pane_top + pane_h) continue;

            const size_t idx = visible[vi];
            const auto& e = pane.entries[idx];
            const bool selected = std::find(pane.selected_indices.begin(), pane.selected_indices.end(), idx) !=
                                  pane.selected_indices.end();
            const render::Rect card{cx, cy, card_w, card_h};
            const bool hovered = !popup_.open && card.contains(hover_x_, hover_y_);
            if (selected) renderer_.draw_rect(card, th.selection, th.corner_radius, th.selected_border, 1.0f);
            else if (hovered) renderer_.draw_rect(card, th.hover, th.corner_radius);

            const float ix = cx + std::round((card_w - icon_sz) * 0.5f);
            if (e.is_dir) draw_folder_icon(ix, cy + 14.0f, icon_sz, th.folder_tint, e.name);
            else draw_file_icon(ix, cy + 12.0f, icon_sz, e);

            const std::string lbl = truncate_text(e.name, card_w - 12.0f, 12.0f);
            const float lw = renderer_.measure_text(lbl, 12.0f, false);
            renderer_.draw_text(lbl, cx + std::round((card_w - lw) * 0.5f), cy + card_h - 16.0f,
                                12.0f, selected ? th.text_primary : th.text_secondary);

            if (hovered || selected) {
                const render::Rect menu_btn{cx + card_w - 24.0f, cy + 4.0f, 20.0f, 20.0f};
                const bool mhov = !popup_.open && menu_btn.contains(hover_x_, hover_y_);
                if (mhov) {
                    renderer_.draw_rect(menu_btn, th.elevated_bg, 4.0f, th.border, 1.0f);
                    hover_tooltip_ = "Item actions";
                    hover_tooltip_anchor_ = menu_btn;
                }
                draw_vector_icon(renderer_, IconKind::DotsVertical,
                                 menu_btn.x + 10.0f, menu_btn.y + 10.0f, 12.0f,
                                 mhov ? th.text_primary : th.text_muted);
            }
        }
        renderer_.pop_clip();
    } else if (pane.view_mode == ViewMode::Compact) {
        const float col_w = std::round(210.0f * layout_.zoom_level);
        const float row_h = std::round(26.0f * layout_.zoom_level);
        const int cols = std::max(1, static_cast<int>((w - 20.0f) / col_w));
        renderer_.push_clip({x, pane_top, w, pane_h});
        for (size_t vi = 0; vi < visible.size(); ++vi) {
            const int col = static_cast<int>(vi) % cols;
            const int row = static_cast<int>(vi) / cols;
            const float cx = x + 10.0f + static_cast<float>(col) * col_w;
            const float cy = pane_top + 8.0f + static_cast<float>(row) * row_h - pane.scroll_offset;
            if (cy + row_h < pane_top || cy > pane_top + pane_h) continue;
            const size_t idx = visible[vi];
            const auto& e = pane.entries[idx];
            const bool selected = std::find(pane.selected_indices.begin(), pane.selected_indices.end(), idx) !=
                                  pane.selected_indices.end();
            const render::Rect cell{cx, cy + 1.0f, col_w - 6.0f, row_h - 2.0f};
            const bool hovered = !popup_.open && cell.contains(hover_x_, hover_y_);
            if (selected) renderer_.draw_rect(cell, th.selection, th.corner_radius, th.selected_border, 1.0f);
            else if (hovered) renderer_.draw_rect(cell, th.hover, th.corner_radius);

            if (e.is_dir) draw_folder_icon(cx + 8.0f, cy + 6.0f, 14.0f, th.folder_tint, e.name);
            else draw_file_icon(cx + 8.0f, cy + 6.0f, 14.0f, e);
            renderer_.draw_text(truncate_text(e.name, col_w - 58.0f, 12.5f),
                                cx + 28.0f, cy + std::round(row_h * 0.5f + 4.0f), 12.5f,
                                selected || e.is_dir ? th.text_primary : th.text_secondary);

            if (hovered || selected) {
                const render::Rect menu_btn{cx + col_w - 28.0f, cy + std::round((row_h - 20.0f) * 0.5f), 20.0f, 20.0f};
                const bool mhov = !popup_.open && menu_btn.contains(hover_x_, hover_y_);
                if (mhov) renderer_.draw_rect(menu_btn, th.elevated_bg, 4.0f, th.border, 1.0f);
                draw_vector_icon(renderer_, IconKind::DotsVertical,
                                 menu_btn.x + 10.0f, menu_btn.y + 10.0f, 11.5f,
                                 mhov ? th.text_primary : th.text_muted);
            }
        }
        renderer_.pop_clip();
    } else {  // Tiles
        const float card_w = std::round(240.0f * layout_.zoom_level);
        const float card_h = std::round(56.0f * layout_.zoom_level);
        const float gap = 8.0f;
        const int cols = std::max(1, static_cast<int>((w - 24.0f + gap) / (card_w + gap)));
        renderer_.push_clip({x, pane_top, w, pane_h});
        for (size_t vi = 0; vi < visible.size(); ++vi) {
            const int col = static_cast<int>(vi) % cols;
            const int row = static_cast<int>(vi) / cols;
            const float cx = x + 12.0f + static_cast<float>(col) * (card_w + gap);
            const float cy = pane_top + 12.0f + static_cast<float>(row) * (card_h + gap) - pane.scroll_offset;
            if (cy + card_h < pane_top || cy > pane_top + pane_h) continue;
            const size_t idx = visible[vi];
            const auto& e = pane.entries[idx];
            const bool selected = std::find(pane.selected_indices.begin(), pane.selected_indices.end(), idx) !=
                                  pane.selected_indices.end();
            const render::Rect card{cx, cy, card_w, card_h};
            const bool hovered = !popup_.open && card.contains(hover_x_, hover_y_);
            if (selected) renderer_.draw_rect(card, th.selection, th.corner_radius, th.selected_border, 1.0f);
            else if (hovered) renderer_.draw_rect(card, th.hover, th.corner_radius);

            if (e.is_dir) draw_folder_icon(cx + 12.0f, cy + 13.0f, 30.0f, th.folder_tint, e.name);
            else draw_file_icon(cx + 12.0f, cy + 12.0f, 30.0f, e);

            renderer_.draw_text(truncate_text(e.name, card_w - 78.0f, 12.5f),
                                cx + 48.0f, cy + 25.0f, 12.5f, th.text_primary);
            const std::string sub = e.is_dir ? "Folder" : (friendly_type(e) + "  ·  " + format_size(e.size_bytes));
            renderer_.draw_text(truncate_text(sub, card_w - 78.0f, 11.0f),
                                cx + 48.0f, cy + 43.0f, 11.0f, th.text_muted);

            if (hovered || selected) {
                const render::Rect menu_btn{cx + card_w - 26.0f, cy + 6.0f, 20.0f, 20.0f};
                const bool mhov = !popup_.open && menu_btn.contains(hover_x_, hover_y_);
                if (mhov) renderer_.draw_rect(menu_btn, th.elevated_bg, 4.0f, th.border, 1.0f);
                draw_vector_icon(renderer_, IconKind::DotsVertical,
                                 menu_btn.x + 10.0f, menu_btn.y + 10.0f, 12.0f,
                                 mhov ? th.text_primary : th.text_muted);
            }
        }
        renderer_.pop_clip();
    }

    renderer_.pop_clip();
}

void UiShell::draw_popup_menu(float win_w, float win_h) {
    clamp_popup_menu(win_w, win_h);
    const auto& th = themes_.active();
    const float mh = compute_popup_height(popup_);

    // Soft drop shadow layers + elevated rounded menu card
    renderer_.draw_rect({popup_.x + 2.0f, popup_.y + 4.0f, popup_.w, mh},
                        {0.0f, 0.0f, 0.0f, th.is_dark ? 0.36f : 0.14f}, th.corner_radius + 2.0f);
    renderer_.draw_rect({popup_.x, popup_.y, popup_.w, mh},
                        th.elevated_bg, th.corner_radius + 1.0f, th.border, 1.0f);

    float iy = popup_.y + kMenuPadY;
    for (const auto& item : popup_.items) {
        if (item.separator) {
            renderer_.draw_rect({popup_.x + 8.0f, iy + 4.0f, popup_.w - 16.0f, 1.0f}, th.border_subtle);
            iy += kMenuSepH;
            continue;
        }
        const render::Rect row{popup_.x + 4.0f, iy, popup_.w - 8.0f, kMenuItemH};
        const bool hovered = !item.disabled && row.contains(hover_x_, hover_y_);
        if (hovered) {
            renderer_.draw_rect(row,
                                item.danger ? with_alpha(th.danger, 0.18f) : th.hover,
                                th.corner_radius - 1.0f);
        }

        const render::Color fg = item.disabled
                                     ? with_alpha(th.text_muted, 0.40f)
                                     : (item.danger ? th.danger : (hovered ? th.text_primary : th.text_secondary));
        if (item.checked) {
            draw_vector_icon(renderer_, IconKind::Check, popup_.x + 16.0f, iy + kMenuItemH * 0.5f, 11.5f, th.accent);
        }

        const float sc_w = item.shortcut.empty() ? 0.0f : renderer_.measure_text(item.shortcut, 11.0f, true) + 12.0f;
        const float lbl_max = std::max(40.0f, popup_.w - 38.0f - sc_w);
        renderer_.draw_text(truncate_text(item.label, lbl_max, 12.5f),
                            popup_.x + 28.0f, iy + 18.0f, 12.5f, fg);
        if (!item.shortcut.empty()) {
            const float sw = renderer_.measure_text(item.shortcut, 11.0f, true);
            renderer_.draw_text(item.shortcut, popup_.x + popup_.w - 12.0f - sw, iy + 17.5f,
                                11.0f, with_alpha(th.text_muted, item.disabled ? 0.35f : 0.85f), true);
        }
        iy += kMenuItemH;
    }
}

void UiShell::draw_hover_tooltip(float win_w, float win_h) {
    if (hover_tooltip_.empty()) return;
    const auto& th = themes_.active();
    const float tw = std::ceil(renderer_.measure_text(hover_tooltip_, 11.5f, false)) + 16.0f;
    const float th_h = 24.0f;
    float tx = hover_tooltip_anchor_.x + (hover_tooltip_anchor_.w - tw) * 0.5f;
    tx = std::clamp(tx, 8.0f, std::max(8.0f, win_w - tw - 8.0f));
    float ty = hover_tooltip_anchor_.y + hover_tooltip_anchor_.h + 6.0f;
    if (ty + th_h > win_h - 6.0f) {
        ty = std::max(6.0f, hover_tooltip_anchor_.y - th_h - 6.0f);
    }

    renderer_.draw_rect({tx + 1.0f, ty + 2.0f, tw, th_h}, {0.0f, 0.0f, 0.0f, th.is_dark ? 0.32f : 0.12f}, 5.0f);
    renderer_.draw_rect({tx, ty, tw, th_h}, th.elevated_bg, 5.0f, th.border, 1.0f);
    renderer_.draw_text(hover_tooltip_, tx + 8.0f, ty + 16.0f, 11.5f, th.text_primary);
}

void UiShell::draw_drag_overlay(float win_w, float win_h) {
    const auto& th = themes_.active();
    const auto target = resolve_drop_target(drag_cursor_x_, drag_cursor_y_, win_w, win_h);

    bool show_highlight = target.valid;
    if (show_highlight && !target.is_trash && !drag_is_copy_ && !drag_paths_.empty()) {
        bool all_same_parent = true;
        for (const auto& src : drag_paths_) {
            if (src.parent_path() != target.target_dir) {
                all_same_parent = false;
                break;
            }
        }
        if (all_same_parent) show_highlight = false;
    }

    if (show_highlight && target.highlight_rect.w > 2.0f && target.highlight_rect.h > 2.0f) {
        const render::Color ring = target.is_trash ? th.danger : th.accent;
        renderer_.draw_rect(target.highlight_rect, with_alpha(ring, 0.15f),
                            th.corner_radius, ring, 2.0f);
    }

    // Floating drag card following cursor
    std::string title;
    if (drag_external_ || drag_paths_.empty()) {
        title = "Drop external files";
    } else if (drag_paths_.size() == 1) {
        title = drag_paths_[0].filename().string();
    } else {
        title = std::to_string(drag_paths_.size()) + " items";
    }

    std::string sub;
    render::Color accent = th.accent;
    if (target.valid && show_highlight) {
        if (target.is_trash) {
            sub = "Move to Trash";
            accent = th.danger;
        } else {
            sub = (drag_is_copy_ ? "Copy to " : "Move to ") + target.label;
        }
    } else {
        sub = drag_is_copy_ ? "Copy · Drop on folder or sidebar" : "Move · Hold Ctrl to copy";
    }

    const float title_w = renderer_.measure_text(title, 12.5f, false);
    const float sub_w = renderer_.measure_text(sub, 11.0f, false);
    const float card_w = std::clamp(std::ceil(std::max(title_w, sub_w)) + 44.0f, 156.0f, 290.0f);
    const float card_h = 46.0f;

    float cx = drag_cursor_x_ + 16.0f;
    float cy = drag_cursor_y_ + 14.0f;
    if (cx + card_w > win_w - 8.0f) cx = std::max(8.0f, drag_cursor_x_ - card_w - 10.0f);
    if (cy + card_h > win_h - 8.0f) cy = std::max(8.0f, drag_cursor_y_ - card_h - 10.0f);

    renderer_.draw_rect({cx + 2.0f, cy + 4.0f, card_w, card_h},
                        {0.0f, 0.0f, 0.0f, th.is_dark ? 0.40f : 0.16f}, th.corner_radius + 2.0f);
    renderer_.draw_rect({cx, cy, card_w, card_h}, th.elevated_bg, th.corner_radius + 1.0f, accent, 1.5f);

    if (target.is_trash) {
        draw_vector_icon(renderer_, IconKind::Trash, cx + 18.0f, cy + card_h * 0.5f, 16.0f, th.danger);
    } else {
        draw_folder_icon(cx + 10.0f, cy + 14.0f, 16.0f, th.folder_tint);
    }

    const float max_txt = card_w - 42.0f;
    renderer_.draw_text(truncate_text(title, max_txt, 12.5f), cx + 34.0f, cy + 19.0f, 12.5f, th.text_primary);
    renderer_.draw_text(truncate_text(sub, max_txt, 11.0f), cx + 34.0f, cy + 36.0f, 11.0f, accent);
}

void UiShell::draw_status_bar(float width, float height) {
    const auto& th = themes_.active();
    const float sy = height - kStatusBarH;
    renderer_.draw_rect({0.0f, sy, width, kStatusBarH}, th.toolbar_bg);
    renderer_.draw_rect({0.0f, sy, width, 1.0f}, th.border);

    const auto& pane = active_pane();
    const auto visible = filtered_entry_indices(pane);
    uint64_t sel_bytes = 0;
    for (size_t idx : pane.selected_indices) {
        if (idx < pane.entries.size() && !pane.entries[idx].is_dir) {
            sel_bytes += pane.entries[idx].size_bytes;
        }
    }

    float lx = 12.0f;
    const float ty = sy + 18.0f;
    const std::string item_txt = std::to_string(visible.size()) + (visible.size() == 1 ? " item" : " items");
    renderer_.draw_text(item_txt, lx, ty, 11.5f, th.text_muted, true);
    lx += renderer_.measure_text(item_txt, 11.5f, true) + 10.0f;

    if (!pane.selected_indices.empty()) {
        std::string sel_txt = "·  " + std::to_string(pane.selected_indices.size()) + " selected";
        if (sel_bytes > 0) sel_txt += " (" + format_size(sel_bytes) + ")";
        renderer_.draw_text(sel_txt, lx, ty, 11.5f, th.text_secondary, true);
        lx += renderer_.measure_text(sel_txt, 11.5f, true) + 10.0f;
    }

    const auto sl = layout_status_bar(width, height, renderer_, th.name);
    if (!status_notice_.empty() && lx + 40.0f < sl.light_dark_btn.x - 16.0f) {
        const std::string ntxt = "·  " + status_notice_;
        renderer_.draw_text(truncate_text(ntxt, sl.light_dark_btn.x - lx - 16.0f, 11.5f),
                            lx, ty, 11.5f, th.accent);
    }

    // Light/Dark toggle
    if (!popup_.open && sl.light_dark_btn.contains(hover_x_, hover_y_)) {
        renderer_.draw_rect(sl.light_dark_btn, th.hover, 4.0f);
        hover_tooltip_ = th.is_dark ? "Switch to Light mode" : "Switch to Dark mode";
        hover_tooltip_anchor_ = sl.light_dark_btn;
    }
    draw_vector_icon(renderer_, th.is_dark ? IconKind::Sun : IconKind::Moon,
                     sl.light_dark_btn.x + sl.light_dark_btn.w * 0.5f,
                     sl.light_dark_btn.y + sl.light_dark_btn.h * 0.5f,
                     13.0f, th.text_secondary);

    // Theme cycler
    if (!popup_.open && sl.theme_btn.contains(hover_x_, hover_y_)) {
        renderer_.draw_rect(sl.theme_btn, th.hover, 4.0f);
        hover_tooltip_ = "Cycle color theme";
        hover_tooltip_anchor_ = sl.theme_btn;
    }
    draw_vector_icon(renderer_, IconKind::Palette,
                     sl.theme_btn.x + 10.0f, sl.theme_btn.y + sl.theme_btn.h * 0.5f,
                     12.5f, th.accent);
    renderer_.draw_text(th.name, sl.theme_btn.x + 21.0f, ty, 11.0f, th.text_secondary, true);

    // Zoom controls
    if (!popup_.open && sl.zoom_out_btn.contains(hover_x_, hover_y_)) {
        renderer_.draw_rect(sl.zoom_out_btn, th.hover, 4.0f);
        hover_tooltip_ = "Zoom out";
        hover_tooltip_anchor_ = sl.zoom_out_btn;
    }
    draw_vector_icon(renderer_, IconKind::Minus,
                     sl.zoom_out_btn.x + sl.zoom_out_btn.w * 0.5f,
                     sl.zoom_out_btn.y + sl.zoom_out_btn.h * 0.5f,
                     10.0f, th.text_secondary);

    const float zfrac = std::clamp((layout_.zoom_level - 0.8f) / 0.8f, 0.0f, 1.0f);
    const float track_y = sl.zoom_track.y + sl.zoom_track.h * 0.5f - 1.5f;
    renderer_.draw_rect({sl.zoom_track.x, track_y, sl.zoom_track.w, 3.0f}, th.border, 1.5f);
    renderer_.draw_rect({sl.zoom_track.x, track_y, std::max(3.0f, sl.zoom_track.w * zfrac), 3.0f}, th.accent, 1.5f);
    renderer_.draw_circle(sl.zoom_track.x + sl.zoom_track.w * zfrac, track_y + 1.5f, 4.5f, th.accent);

    if (!popup_.open && sl.zoom_in_btn.contains(hover_x_, hover_y_)) {
        renderer_.draw_rect(sl.zoom_in_btn, th.hover, 4.0f);
        hover_tooltip_ = "Zoom in";
        hover_tooltip_anchor_ = sl.zoom_in_btn;
    }
    draw_vector_icon(renderer_, IconKind::Plus,
                     sl.zoom_in_btn.x + sl.zoom_in_btn.w * 0.5f,
                     sl.zoom_in_btn.y + sl.zoom_in_btn.h * 0.5f,
                     10.0f, th.text_secondary);

    char zbuf[16];
    std::snprintf(zbuf, sizeof(zbuf), "%d%%", static_cast<int>(std::lround(layout_.zoom_level * 100.0f)));
    renderer_.draw_text(zbuf, width - 42.0f, ty, 11.0f, th.text_muted, true);
}

}  // namespace waytzar::ui

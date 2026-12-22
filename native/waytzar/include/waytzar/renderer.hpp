#pragma once

#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include <hb.h>
#include <hb-ft.h>

#include <cstdint>
#include <string_view>
#include <unordered_map>
#include <vector>

struct wl_display;
struct wl_egl_window;

namespace waytzar::render {

struct Color {
    float r{0.0f}, g{0.0f}, b{0.0f}, a{1.0f};
    static Color from_hex(uint32_t rgba);
};

struct Rect {
    float x{0.0f}, y{0.0f}, w{0.0f}, h{0.0f};
    bool contains(float px, float py) const {
        return px >= x && py >= y && px <= x + w && py <= y + h;
    }
};

struct RoundedQuadCommand {
    Rect bounds;
    Color fill;
    Color fill_bottom;
    Color border;
    float radius{0.0f};
    float border_width{0.0f};
};

struct LineCommand {
    float x0{0.0f}, y0{0.0f}, x1{0.0f}, y1{0.0f};
    Color color;
    float thickness{1.5f};
};

struct TriangleCommand {
    float x0{0.0f}, y0{0.0f};
    float x1{0.0f}, y1{0.0f};
    float x2{0.0f}, y2{0.0f};
    Color color;
};

struct TextGlyphCommand {
    float x{0.0f}, y{0.0f}, w{0.0f}, h{0.0f};
    float u0{0.0f}, v0{0.0f}, u1{0.0f}, v1{0.0f};
    Color color;
};

struct GlyphKey {
    uint32_t glyph_id;
    uint16_t size_px;
    bool mono;
    bool operator==(const GlyphKey&) const = default;
};

struct GlyphKeyHash {
    size_t operator()(const GlyphKey& k) const noexcept {
        return (static_cast<size_t>(k.glyph_id) << 17) ^ (k.size_px << 1) ^ k.mono;
    }
};

struct AtlasGlyph {
    float u0, v0, u1, v1;
    int16_t bearing_x, bearing_y;
    uint16_t width, height;
};

// High-performance GPU-batched SDF UI & HarfBuzz text renderer (OpenGL ES 3.0 / EGL)
class Renderer {
public:
    Renderer();
    ~Renderer();

    bool init(wl_display* display, wl_egl_window* egl_window);
    void resize(uint32_t phys_width, uint32_t phys_height, double scale);

    void begin_frame(Color clear_color);
    void push_clip(Rect clip);
    void pop_clip();

    void draw_rect(Rect rect, Color fill, float radius = 0.0f,
                   Color border = {0, 0, 0, 0}, float border_width = 0.0f);
    void draw_gradient_rect(Rect rect, Color top_fill, Color bottom_fill, float radius = 0.0f,
                            Color border = {0, 0, 0, 0}, float border_width = 0.0f);
    void draw_circle(float cx, float cy, float radius, Color fill,
                     Color border = {0, 0, 0, 0}, float border_width = 0.0f);
    void draw_line(float x0, float y0, float x1, float y1, float thickness, Color color);
    void draw_triangle(float x0, float y0, float x1, float y1, float x2, float y2, Color color);
    void draw_text(std::string_view utf8, float x, float y, float size_px,
                   Color color, bool monospace = false);
    float measure_text(std::string_view utf8, float size_px, bool monospace = false);

    // Submits batched draw calls and swaps EGL buffer with damage tracking
    void end_frame(const std::vector<Rect>& damage_regions);

private:
    bool compile_shaders();
    bool init_fonts();
    void flush_quads();
    void flush_lines();
    void flush_triangles();
    void flush_text();
    const AtlasGlyph& rasterize_glyph(uint32_t glyph_id, uint16_t size_px, bool mono);

    EGLDisplay egl_display_{EGL_NO_DISPLAY};
    EGLConfig egl_config_{nullptr};
    EGLContext egl_context_{EGL_NO_CONTEXT};
    EGLSurface egl_surface_{EGL_NO_SURFACE};

    GLuint quad_program_{0};
    GLuint line_program_{0};
    GLuint tri_program_{0};
    GLuint text_program_{0};
    GLuint unit_vbo_{0};
    GLuint quad_vao_{0};
    GLuint quad_vbo_{0};
    GLuint line_vao_{0};
    GLuint line_vbo_{0};
    GLuint tri_vao_{0};
    GLuint tri_vbo_{0};
    GLuint text_vao_{0};
    GLuint text_vbo_{0};
    GLuint atlas_tex_{0};

    FT_Library ft_lib_{nullptr};
    FT_Face ui_face_{nullptr};
    FT_Face mono_face_{nullptr};
    hb_font_t* ui_hb_font_{nullptr};
    hb_font_t* mono_hb_font_{nullptr};

    uint32_t phys_width_{1280};
    uint32_t phys_height_{800};
    double scale_{1.0};

    uint32_t atlas_cursor_x_{1};
    uint32_t atlas_cursor_y_{1};
    uint32_t atlas_row_h_{0};

    std::vector<RoundedQuadCommand> quad_batch_;
    std::vector<LineCommand> line_batch_;
    std::vector<TriangleCommand> tri_batch_;
    std::vector<TextGlyphCommand> text_batch_;
    std::vector<Rect> clip_stack_;
    std::unordered_map<GlyphKey, AtlasGlyph, GlyphKeyHash> glyph_cache_;
};

}  // namespace waytzar::render

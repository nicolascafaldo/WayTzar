#include "waytzar/renderer.hpp"

#include <fontconfig/fontconfig.h>
#include <wayland-egl.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iostream>

namespace waytzar::render {

namespace {

constexpr uint32_t kAtlasSize = 2048;

constexpr const char* kQuadVertexShader = R"GLSL(#version 300 es
precision highp float;
layout(location = 0) in vec2 a_corner;
layout(location = 1) in vec4 a_rect;
layout(location = 2) in vec4 a_fill;
layout(location = 3) in vec4 a_border;
layout(location = 4) in vec2 a_params; // radius, border_width
layout(location = 5) in vec4 a_fill_bottom;

uniform vec2 u_viewport;

out vec2 v_local_pos;
out vec2 v_half_size;
out vec4 v_fill;
out vec4 v_border;
out float v_radius;
out float v_border_w;

void main() {
    vec2 pos = a_rect.xy + a_corner * a_rect.zw;
    vec2 ndc = (pos / u_viewport) * 2.0 - 1.0;
    gl_Position = vec4(ndc.x, -ndc.y, 0.0, 1.0);
    v_half_size = a_rect.zw * 0.5;
    v_local_pos = (a_corner - 0.5) * a_rect.zw;
    v_fill = mix(a_fill, a_fill_bottom, a_corner.y);
    v_border = a_border;
    v_radius = a_params.x;
    v_border_w = a_params.y;
}
)GLSL";

// Anti-aliased SDF rounded rectangle with crisp 1px hairline border support
constexpr const char* kQuadFragmentShader = R"GLSL(#version 300 es
precision highp float;
in vec2 v_local_pos;
in vec2 v_half_size;
in vec4 v_fill;
in vec4 v_border;
in float v_radius;
in float v_border_w;

out vec4 o_color;

float rounded_box_sdf(vec2 p, vec2 b, float r) {
    vec2 q = abs(p) - b + vec2(r);
    return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - r;
}

void main() {
    float r = min(v_radius, min(v_half_size.x, v_half_size.y));
    float dist = rounded_box_sdf(v_local_pos, v_half_size, r);
    float aa = max(fwidth(dist) * 0.5, 0.25);
    float outer_alpha = (r <= 0.01) ? 1.0 : (1.0 - smoothstep(-aa, aa, dist));
    if (outer_alpha <= 0.001) discard;

    vec4 col = v_fill;
    if (v_border_w > 0.0 && v_border.a > 0.0) {
        float border_mix = smoothstep(-v_border_w - aa, -v_border_w + aa, dist);
        if (v_fill.a <= 0.001) {
            col = vec4(v_border.rgb, v_border.a * border_mix);
        } else {
            col = mix(v_fill, v_border, border_mix);
        }
    }
    o_color = vec4(col.rgb, col.a * outer_alpha);
}
)GLSL";

constexpr const char* kLineVertexShader = R"GLSL(#version 300 es
precision highp float;
layout(location = 0) in vec2 a_corner;
layout(location = 1) in vec4 a_seg;       // x0, y0, x1, y1
layout(location = 2) in vec4 a_color;
layout(location = 3) in float a_thickness;

uniform vec2 u_viewport;

out vec2 v_pos;
out vec2 v_p0;
out vec2 v_p1;
out vec4 v_color;
out float v_half_w;

void main() {
    float pad = a_thickness * 0.5 + 1.5;
    vec2 lo = min(a_seg.xy, a_seg.zw) - vec2(pad);
    vec2 hi = max(a_seg.xy, a_seg.zw) + vec2(pad);
    vec2 pos = mix(lo, hi, a_corner);
    vec2 ndc = (pos / u_viewport) * 2.0 - 1.0;
    gl_Position = vec4(ndc.x, -ndc.y, 0.0, 1.0);
    v_pos = pos;
    v_p0 = a_seg.xy;
    v_p1 = a_seg.zw;
    v_color = a_color;
    v_half_w = a_thickness * 0.5;
}
)GLSL";

constexpr const char* kLineFragmentShader = R"GLSL(#version 300 es
precision highp float;
in vec2 v_pos;
in vec2 v_p0;
in vec2 v_p1;
in vec4 v_color;
in float v_half_w;

out vec4 o_color;

void main() {
    vec2 pa = v_pos - v_p0;
    vec2 ba = v_p1 - v_p0;
    float denom = max(dot(ba, ba), 1e-6);
    float h = clamp(dot(pa, ba) / denom, 0.0, 1.0);
    float dist = length(pa - ba * h) - v_half_w;
    float aa = max(fwidth(dist) * 0.5, 0.35);
    float alpha = 1.0 - smoothstep(-aa, aa, dist);
    if (alpha <= 0.002) discard;
    o_color = vec4(v_color.rgb, v_color.a * alpha);
}
)GLSL";

constexpr const char* kTriVertexShader = R"GLSL(#version 300 es
precision highp float;
layout(location = 0) in vec2 a_corner;
layout(location = 1) in vec2 a_p0;
layout(location = 2) in vec2 a_p1;
layout(location = 3) in vec2 a_p2;
layout(location = 4) in vec4 a_color;

uniform vec2 u_viewport;

out vec2 v_pos;
out vec2 v_p0;
out vec2 v_p1;
out vec2 v_p2;
out vec4 v_color;

void main() {
    vec2 lo = min(a_p0, min(a_p1, a_p2)) - vec2(1.5);
    vec2 hi = max(a_p0, max(a_p1, a_p2)) + vec2(1.5);
    vec2 pos = mix(lo, hi, a_corner);
    vec2 ndc = (pos / u_viewport) * 2.0 - 1.0;
    gl_Position = vec4(ndc.x, -ndc.y, 0.0, 1.0);
    v_pos = pos;
    v_p0 = a_p0;
    v_p1 = a_p1;
    v_p2 = a_p2;
    v_color = a_color;
}
)GLSL";

constexpr const char* kTriFragmentShader = R"GLSL(#version 300 es
precision highp float;
in vec2 v_pos;
in vec2 v_p0;
in vec2 v_p1;
in vec2 v_p2;
in vec4 v_color;

out vec4 o_color;

float sd_triangle(vec2 p, vec2 p0, vec2 p1, vec2 p2) {
    vec2 e0 = p1 - p0, e1 = p2 - p1, e2 = p0 - p2;
    vec2 v0 = p - p0, v1 = p - p1, v2 = p - p2;
    vec2 pq0 = v0 - e0 * clamp(dot(v0, e0) / max(dot(e0, e0), 1e-6), 0.0, 1.0);
    vec2 pq1 = v1 - e1 * clamp(dot(v1, e1) / max(dot(e1, e1), 1e-6), 0.0, 1.0);
    vec2 pq2 = v2 - e2 * clamp(dot(v2, e2) / max(dot(e2, e2), 1e-6), 0.0, 1.0);
    float s = sign(e0.x * e2.y - e0.y * e2.x);
    vec2 d = min(min(vec2(dot(pq0, pq0), s * (v0.x * e0.y - v0.y * e0.x)),
                     vec2(dot(pq1, pq1), s * (v1.x * e1.y - v1.y * e1.x))),
                     vec2(dot(pq2, pq2), s * (v2.x * e2.y - v2.y * e2.x)));
    return -sqrt(d.x) * sign(d.y);
}

void main() {
    float dist = sd_triangle(v_pos, v_p0, v_p1, v_p2);
    float aa = max(fwidth(dist) * 0.5, 0.35);
    float alpha = 1.0 - smoothstep(-aa, aa, dist);
    if (alpha <= 0.002) discard;
    o_color = vec4(v_color.rgb, v_color.a * alpha);
}
)GLSL";

constexpr const char* kTextVertexShader = R"GLSL(#version 300 es
precision highp float;
layout(location = 0) in vec2 a_corner;
layout(location = 1) in vec4 a_rect;
layout(location = 2) in vec4 a_uv;
layout(location = 3) in vec4 a_color;

uniform vec2 u_viewport;

out vec2 v_uv;
out vec4 v_color;

void main() {
    vec2 pos = a_rect.xy + a_corner * a_rect.zw;
    vec2 ndc = (pos / u_viewport) * 2.0 - 1.0;
    gl_Position = vec4(ndc.x, -ndc.y, 0.0, 1.0);
    v_uv = mix(a_uv.xy, a_uv.zw, a_corner);
    v_color = a_color;
}
)GLSL";

constexpr const char* kTextFragmentShader = R"GLSL(#version 300 es
precision highp float;
uniform sampler2D u_atlas;
in vec2 v_uv;
in vec4 v_color;
out vec4 o_color;

void main() {
    float alpha = texture(u_atlas, v_uv).r;
    if (alpha <= 0.005) discard;
    o_color = vec4(v_color.rgb, v_color.a * alpha);
}
)GLSL";

std::string resolve_font_path(const char* family) {
    FcPattern* pat = FcNameParse(reinterpret_cast<const FcChar8*>(family));
    FcConfigSubstitute(nullptr, pat, FcMatchPattern);
    FcDefaultSubstitute(pat);
    FcResult res;
    FcPattern* match = FcFontMatch(nullptr, pat, &res);
    std::string path;
    if (match) {
        FcChar8* file = nullptr;
        if (FcPatternGetString(match, FC_FILE, 0, &file) == FcResultMatch && file) {
            path = reinterpret_cast<const char*>(file);
        }
        FcPatternDestroy(match);
    }
    FcPatternDestroy(pat);
    return path;
}

GLuint compile_stage(GLenum type, const char* src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512];
        glGetShaderInfoLog(s, sizeof(log), nullptr, log);
        std::cerr << "waytzar: shader compile error: " << log << "\n";
    }
    return s;
}

GLuint link_program(const char* vs_src, const char* fs_src) {
    GLuint vs = compile_stage(GL_VERTEX_SHADER, vs_src);
    GLuint fs = compile_stage(GL_FRAGMENT_SHADER, fs_src);
    GLuint prog = glCreateProgram();
    glAttachShader(prog, vs);
    glAttachShader(prog, fs);
    glLinkProgram(prog);
    GLint ok = 0;
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[512];
        glGetProgramInfoLog(prog, sizeof(log), nullptr, log);
        std::cerr << "waytzar: shader link error: " << log << "\n";
        glDeleteProgram(prog);
        prog = 0;
    }
    glDeleteShader(vs);
    glDeleteShader(fs);
    return prog;
}

}  // namespace

Color Color::from_hex(uint32_t rgba) {
    return {
        .r = static_cast<float>((rgba >> 24) & 0xFF) / 255.0f,
        .g = static_cast<float>((rgba >> 16) & 0xFF) / 255.0f,
        .b = static_cast<float>((rgba >> 8) & 0xFF) / 255.0f,
        .a = static_cast<float>(rgba & 0xFF) / 255.0f,
    };
}

Renderer::Renderer() = default;

Renderer::~Renderer() {
    if (ui_hb_font_) hb_font_destroy(ui_hb_font_);
    if (mono_hb_font_) hb_font_destroy(mono_hb_font_);
    if (ui_face_) FT_Done_Face(ui_face_);
    if (mono_face_) FT_Done_Face(mono_face_);
    if (ft_lib_) FT_Done_FreeType(ft_lib_);
    if (egl_display_ != EGL_NO_DISPLAY) {
        if (egl_context_ != EGL_NO_CONTEXT && egl_surface_ != EGL_NO_SURFACE) {
            eglMakeCurrent(egl_display_, egl_surface_, egl_surface_, egl_context_);
            if (atlas_tex_) glDeleteTextures(1, &atlas_tex_);
            if (text_vbo_) glDeleteBuffers(1, &text_vbo_);
            if (text_vao_) glDeleteVertexArrays(1, &text_vao_);
            if (tri_vbo_) glDeleteBuffers(1, &tri_vbo_);
            if (tri_vao_) glDeleteVertexArrays(1, &tri_vao_);
            if (line_vbo_) glDeleteBuffers(1, &line_vbo_);
            if (line_vao_) glDeleteVertexArrays(1, &line_vao_);
            if (quad_vbo_) glDeleteBuffers(1, &quad_vbo_);
            if (quad_vao_) glDeleteVertexArrays(1, &quad_vao_);
            if (unit_vbo_) glDeleteBuffers(1, &unit_vbo_);
            if (text_program_) glDeleteProgram(text_program_);
            if (tri_program_) glDeleteProgram(tri_program_);
            if (line_program_) glDeleteProgram(line_program_);
            if (quad_program_) glDeleteProgram(quad_program_);
        }
        eglMakeCurrent(egl_display_, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        if (egl_surface_ != EGL_NO_SURFACE) eglDestroySurface(egl_display_, egl_surface_);
        if (egl_context_ != EGL_NO_CONTEXT) eglDestroyContext(egl_display_, egl_context_);
        eglTerminate(egl_display_);
    }
}

bool Renderer::init(wl_display* display, wl_egl_window* egl_window) {
    egl_display_ = eglGetDisplay(reinterpret_cast<EGLNativeDisplayType>(display));
    if (egl_display_ == EGL_NO_DISPLAY) return false;

    EGLint major = 0, minor = 0;
    if (!eglInitialize(egl_display_, &major, &minor)) return false;

    constexpr EGLint kConfigAttribs[] = {
        EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
        EGL_RED_SIZE, 8,
        EGL_GREEN_SIZE, 8,
        EGL_BLUE_SIZE, 8,
        EGL_ALPHA_SIZE, 8,
        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
        EGL_NONE,
    };

    EGLint count = 0;
    if (!eglChooseConfig(egl_display_, kConfigAttribs, &egl_config_, 1, &count) || count == 0) {
        return false;
    }

    constexpr EGLint kCtxAttribs[] = {
        EGL_CONTEXT_CLIENT_VERSION, 3,
        EGL_NONE,
    };
    egl_context_ = eglCreateContext(egl_display_, egl_config_, EGL_NO_CONTEXT, kCtxAttribs);
    egl_surface_ = eglCreateWindowSurface(
        egl_display_, egl_config_, reinterpret_cast<EGLNativeWindowType>(egl_window), nullptr);

    if (egl_context_ == EGL_NO_CONTEXT || egl_surface_ == EGL_NO_SURFACE ||
        !eglMakeCurrent(egl_display_, egl_surface_, egl_surface_, egl_context_)) {
        return false;
    }

    eglSwapInterval(egl_display_, 0);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

    if (!compile_shaders() || !init_fonts()) return false;

    glGenTextures(1, &atlas_tex_);
    glBindTexture(GL_TEXTURE_2D, atlas_tex_);
    std::vector<uint8_t> zeros(static_cast<size_t>(kAtlasSize) * kAtlasSize, 0);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, kAtlasSize, kAtlasSize, 0, GL_RED, GL_UNSIGNED_BYTE, zeros.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    quad_batch_.reserve(1024);
    line_batch_.reserve(1024);
    tri_batch_.reserve(512);
    text_batch_.reserve(4096);
    return true;
}

bool Renderer::compile_shaders() {
    quad_program_ = link_program(kQuadVertexShader, kQuadFragmentShader);
    line_program_ = link_program(kLineVertexShader, kLineFragmentShader);
    tri_program_ = link_program(kTriVertexShader, kTriFragmentShader);
    text_program_ = link_program(kTextVertexShader, kTextFragmentShader);

    constexpr float kUnitCorners[8] = {
        0.0f, 0.0f,
        1.0f, 0.0f,
        0.0f, 1.0f,
        1.0f, 1.0f,
    };
    glGenBuffers(1, &unit_vbo_);
    glBindBuffer(GL_ARRAY_BUFFER, unit_vbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(kUnitCorners), kUnitCorners, GL_STATIC_DRAW);

    // Instanced SDF quad VAO
    glGenVertexArrays(1, &quad_vao_);
    glGenBuffers(1, &quad_vbo_);
    glBindVertexArray(quad_vao_);

    glBindBuffer(GL_ARRAY_BUFFER, unit_vbo_);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), nullptr);
    glVertexAttribDivisor(0, 0);

    glBindBuffer(GL_ARRAY_BUFFER, quad_vbo_);
    const GLsizei qstride = static_cast<GLsizei>(sizeof(RoundedQuadCommand));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, qstride,
                          reinterpret_cast<const void*>(offsetof(RoundedQuadCommand, bounds)));
    glVertexAttribDivisor(1, 1);

    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, qstride,
                          reinterpret_cast<const void*>(offsetof(RoundedQuadCommand, fill)));
    glVertexAttribDivisor(2, 1);

    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, qstride,
                          reinterpret_cast<const void*>(offsetof(RoundedQuadCommand, border)));
    glVertexAttribDivisor(3, 1);

    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4, 2, GL_FLOAT, GL_FALSE, qstride,
                          reinterpret_cast<const void*>(offsetof(RoundedQuadCommand, radius)));
    glVertexAttribDivisor(4, 1);

    glEnableVertexAttribArray(5);
    glVertexAttribPointer(5, 4, GL_FLOAT, GL_FALSE, qstride,
                          reinterpret_cast<const void*>(offsetof(RoundedQuadCommand, fill_bottom)));
    glVertexAttribDivisor(5, 1);

    // Instanced glyph-atlas text VAO
    glGenVertexArrays(1, &text_vao_);
    glGenBuffers(1, &text_vbo_);
    glBindVertexArray(text_vao_);

    glBindBuffer(GL_ARRAY_BUFFER, unit_vbo_);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), nullptr);
    glVertexAttribDivisor(0, 0);

    glBindBuffer(GL_ARRAY_BUFFER, text_vbo_);
    const GLsizei tstride = static_cast<GLsizei>(sizeof(TextGlyphCommand));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, tstride,
                          reinterpret_cast<const void*>(offsetof(TextGlyphCommand, x)));
    glVertexAttribDivisor(1, 1);

    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, tstride,
                          reinterpret_cast<const void*>(offsetof(TextGlyphCommand, u0)));
    glVertexAttribDivisor(2, 1);

    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, tstride,
                          reinterpret_cast<const void*>(offsetof(TextGlyphCommand, color)));
    glVertexAttribDivisor(3, 1);

    // Instanced SDF line/capsule VAO
    glGenVertexArrays(1, &line_vao_);
    glGenBuffers(1, &line_vbo_);
    glBindVertexArray(line_vao_);

    glBindBuffer(GL_ARRAY_BUFFER, unit_vbo_);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), nullptr);
    glVertexAttribDivisor(0, 0);

    glBindBuffer(GL_ARRAY_BUFFER, line_vbo_);
    const GLsizei lstride = static_cast<GLsizei>(sizeof(LineCommand));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, lstride,
                          reinterpret_cast<const void*>(offsetof(LineCommand, x0)));
    glVertexAttribDivisor(1, 1);

    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, lstride,
                          reinterpret_cast<const void*>(offsetof(LineCommand, color)));
    glVertexAttribDivisor(2, 1);

    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, lstride,
                          reinterpret_cast<const void*>(offsetof(LineCommand, thickness)));
    glVertexAttribDivisor(3, 1);

    // Instanced SDF filled triangle VAO
    glGenVertexArrays(1, &tri_vao_);
    glGenBuffers(1, &tri_vbo_);
    glBindVertexArray(tri_vao_);

    glBindBuffer(GL_ARRAY_BUFFER, unit_vbo_);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), nullptr);
    glVertexAttribDivisor(0, 0);

    glBindBuffer(GL_ARRAY_BUFFER, tri_vbo_);
    const GLsizei trstride = static_cast<GLsizei>(sizeof(TriangleCommand));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, trstride,
                          reinterpret_cast<const void*>(offsetof(TriangleCommand, x0)));
    glVertexAttribDivisor(1, 1);

    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, trstride,
                          reinterpret_cast<const void*>(offsetof(TriangleCommand, x1)));
    glVertexAttribDivisor(2, 1);

    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, trstride,
                          reinterpret_cast<const void*>(offsetof(TriangleCommand, x2)));
    glVertexAttribDivisor(3, 1);

    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, trstride,
                          reinterpret_cast<const void*>(offsetof(TriangleCommand, color)));
    glVertexAttribDivisor(4, 1);

    glBindVertexArray(0);
    return quad_program_ != 0 && line_program_ != 0 && tri_program_ != 0 && text_program_ != 0;
}

bool Renderer::init_fonts() {
    if (FT_Init_FreeType(&ft_lib_) != 0) return false;
    FcInit();

    const std::string ui_path = resolve_font_path("sans-serif");
    const std::string mono_path = resolve_font_path("monospace");

    if (!ui_path.empty() && FT_New_Face(ft_lib_, ui_path.c_str(), 0, &ui_face_) == 0) {
        ui_hb_font_ = hb_ft_font_create_referenced(ui_face_);
        hb_ft_font_set_load_flags(ui_hb_font_, FT_LOAD_DEFAULT | FT_LOAD_TARGET_LIGHT);
    }
    if (!mono_path.empty() && FT_New_Face(ft_lib_, mono_path.c_str(), 0, &mono_face_) == 0) {
        mono_hb_font_ = hb_ft_font_create_referenced(mono_face_);
        hb_ft_font_set_load_flags(mono_hb_font_, FT_LOAD_DEFAULT | FT_LOAD_TARGET_LIGHT);
    }
    return ui_face_ != nullptr;
}

void Renderer::resize(uint32_t phys_width, uint32_t phys_height, double scale) {
    phys_width_ = std::max(1u, phys_width);
    phys_height_ = std::max(1u, phys_height);
    scale_ = scale > 0.0 ? scale : 1.0;
    glViewport(0, 0, static_cast<GLsizei>(phys_width_), static_cast<GLsizei>(phys_height_));
}

void Renderer::begin_frame(Color clear_color) {
    quad_batch_.clear();
    line_batch_.clear();
    tri_batch_.clear();
    text_batch_.clear();
    clip_stack_.clear();
    glViewport(0, 0, static_cast<GLsizei>(phys_width_), static_cast<GLsizei>(phys_height_));
    glDisable(GL_SCISSOR_TEST);
    glClearColor(clear_color.r * clear_color.a, clear_color.g * clear_color.a,
                 clear_color.b * clear_color.a, clear_color.a);
    glClear(GL_COLOR_BUFFER_BIT);
}

void Renderer::push_clip(Rect clip) {
    flush_quads();
    flush_lines();
    flush_triangles();
    flush_text();
    if (!clip_stack_.empty()) {
        const Rect& prev = clip_stack_.back();
        const float x0 = std::max(clip.x, prev.x);
        const float y0 = std::max(clip.y, prev.y);
        const float x1 = std::min(clip.x + clip.w, prev.x + prev.w);
        const float y1 = std::min(clip.y + clip.h, prev.y + prev.h);
        clip = {x0, y0, std::max(0.0f, x1 - x0), std::max(0.0f, y1 - y0)};
    }
    clip_stack_.push_back(clip);
    glEnable(GL_SCISSOR_TEST);
    const int x = static_cast<int>(std::floor(clip.x * scale_));
    const int y = static_cast<int>(phys_height_ - std::ceil((clip.y + clip.h) * scale_));
    const int w = static_cast<int>(std::ceil(clip.w * scale_));
    const int h = static_cast<int>(std::ceil(clip.h * scale_));
    glScissor(x, y, std::max(0, w), std::max(0, h));
}

void Renderer::pop_clip() {
    flush_quads();
    flush_lines();
    flush_triangles();
    flush_text();
    if (!clip_stack_.empty()) clip_stack_.pop_back();
    if (clip_stack_.empty()) {
        glDisable(GL_SCISSOR_TEST);
    } else {
        const Rect top = clip_stack_.back();
        const int x = static_cast<int>(std::floor(top.x * scale_));
        const int y = static_cast<int>(phys_height_ - std::ceil((top.y + top.h) * scale_));
        const int w = static_cast<int>(std::ceil(top.w * scale_));
        const int h = static_cast<int>(std::ceil(top.h * scale_));
        glScissor(x, y, std::max(0, w), std::max(0, h));
    }
}

void Renderer::draw_rect(Rect rect, Color fill, float radius, Color border, float border_width) {
    draw_gradient_rect(rect, fill, fill, radius, border, border_width);
}

void Renderer::draw_gradient_rect(Rect rect, Color top_fill, Color bottom_fill, float radius,
                                  Color border, float border_width) {
    if (!line_batch_.empty()) flush_lines();
    if (!tri_batch_.empty()) flush_triangles();
    if (!text_batch_.empty()) flush_text();
    quad_batch_.push_back({rect, top_fill, bottom_fill, border, radius, border_width});
}

void Renderer::draw_circle(float cx, float cy, float radius, Color fill,
                           Color border, float border_width) {
    draw_rect({cx - radius, cy - radius, radius * 2.0f, radius * 2.0f},
              fill, radius, border, border_width);
}

void Renderer::draw_line(float x0, float y0, float x1, float y1, float thickness, Color color) {
    if (!quad_batch_.empty()) flush_quads();
    if (!tri_batch_.empty()) flush_triangles();
    if (!text_batch_.empty()) flush_text();
    line_batch_.push_back({x0, y0, x1, y1, color, thickness});
}

void Renderer::draw_triangle(float x0, float y0, float x1, float y1, float x2, float y2, Color color) {
    if (!quad_batch_.empty()) flush_quads();
    if (!line_batch_.empty()) flush_lines();
    if (!text_batch_.empty()) flush_text();
    tri_batch_.push_back({x0, y0, x1, y1, x2, y2, color});
}

void Renderer::draw_text(std::string_view utf8, float x, float y, float size_px,
                         Color color, bool monospace) {
    if (!quad_batch_.empty()) flush_quads();
    if (!line_batch_.empty()) flush_lines();
    if (!tri_batch_.empty()) flush_triangles();

    hb_font_t* font = (monospace && mono_hb_font_) ? mono_hb_font_ : ui_hb_font_;
    FT_Face face = (monospace && mono_face_) ? mono_face_ : ui_face_;
    if (!font || !face || utf8.empty()) return;

    const float scale_f = static_cast<float>(scale_);
    const float inv_scale = 1.0f / scale_f;
    const uint16_t scaled_px = std::max<uint16_t>(8, static_cast<uint16_t>(std::lround(size_px * scale_)));
    FT_Set_Pixel_Sizes(face, 0, scaled_px);
    hb_ft_font_changed(font);

    hb_buffer_t* buf = hb_buffer_create();
    hb_buffer_add_utf8(buf, utf8.data(), static_cast<int>(utf8.size()), 0, -1);
    hb_buffer_guess_segment_properties(buf);
    hb_shape(font, buf, nullptr, 0);

    unsigned int count = 0;
    const auto* infos = hb_buffer_get_glyph_infos(buf, &count);
    const auto* pos = hb_buffer_get_glyph_positions(buf, &count);

    float pen_x = std::round(x * scale_f);
    const float baseline_y = std::round(y * scale_f);
    for (unsigned int i = 0; i < count; ++i) {
        const AtlasGlyph& g = rasterize_glyph(infos[i].codepoint, scaled_px, monospace);
        if (g.width > 0 && g.height > 0) {
            const float gx_phys = std::round(pen_x + static_cast<float>(pos[i].x_offset) / 64.0f) +
                                  static_cast<float>(g.bearing_x);
            const float gy_phys = baseline_y - static_cast<float>(g.bearing_y) -
                                  std::round(static_cast<float>(pos[i].y_offset) / 64.0f);
            text_batch_.push_back({
                .x = gx_phys * inv_scale,
                .y = gy_phys * inv_scale,
                .w = static_cast<float>(g.width) * inv_scale,
                .h = static_cast<float>(g.height) * inv_scale,
                .u0 = g.u0,
                .v0 = g.v0,
                .u1 = g.u1,
                .v1 = g.v1,
                .color = color,
            });
        }
        pen_x += static_cast<float>(pos[i].x_advance) / 64.0f;
    }
    hb_buffer_destroy(buf);
}

float Renderer::measure_text(std::string_view utf8, float size_px, bool monospace) {
    hb_font_t* font = (monospace && mono_hb_font_) ? mono_hb_font_ : ui_hb_font_;
    FT_Face face = (monospace && mono_face_) ? mono_face_ : ui_face_;
    if (!font || !face || utf8.empty()) return 0.0f;

    const uint16_t scaled_px = std::max<uint16_t>(8, static_cast<uint16_t>(std::lround(size_px * scale_)));
    FT_Set_Pixel_Sizes(face, 0, scaled_px);
    hb_ft_font_changed(font);

    hb_buffer_t* buf = hb_buffer_create();
    hb_buffer_add_utf8(buf, utf8.data(), static_cast<int>(utf8.size()), 0, -1);
    hb_buffer_guess_segment_properties(buf);
    hb_shape(font, buf, nullptr, 0);

    unsigned int count = 0;
    const auto* pos = hb_buffer_get_glyph_positions(buf, &count);
    float total = 0.0f;
    for (unsigned int i = 0; i < count; ++i) {
        total += static_cast<float>(pos[i].x_advance) / 64.0f;
    }
    hb_buffer_destroy(buf);
    return total / static_cast<float>(scale_);
}

const AtlasGlyph& Renderer::rasterize_glyph(uint32_t glyph_id, uint16_t size_px, bool mono) {
    const GlyphKey key{glyph_id, size_px, mono};
    if (auto it = glyph_cache_.find(key); it != glyph_cache_.end()) {
        return it->second;
    }

    FT_Face face = (mono && mono_face_) ? mono_face_ : ui_face_;
    FT_Set_Pixel_Sizes(face, 0, size_px);
    if (FT_Load_Glyph(face, glyph_id, FT_LOAD_RENDER | FT_LOAD_TARGET_LIGHT) != 0) {
        return glyph_cache_.emplace(key, AtlasGlyph{}).first->second;
    }

    const auto& bmp = face->glyph->bitmap;
    const uint32_t bw = static_cast<uint32_t>(bmp.width);
    const uint32_t bh = static_cast<uint32_t>(bmp.rows);

    if (atlas_cursor_x_ + bw + 2 >= kAtlasSize) {
        atlas_cursor_x_ = 1;
        atlas_cursor_y_ += atlas_row_h_ + 2;
        atlas_row_h_ = 0;
    }

    if (bw > 0 && bh > 0 && atlas_cursor_y_ + bh + 2 >= kAtlasSize) {
        // Flush pending glyphs before resetting a full atlas so active batches keep valid UVs
        flush_text();
        glyph_cache_.clear();
        atlas_cursor_x_ = 1;
        atlas_cursor_y_ = 1;
        atlas_row_h_ = 0;
        std::vector<uint8_t> zeros(static_cast<size_t>(kAtlasSize) * kAtlasSize, 0);
        glBindTexture(GL_TEXTURE_2D, atlas_tex_);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, kAtlasSize, kAtlasSize,
                        GL_RED, GL_UNSIGNED_BYTE, zeros.data());
    }

    if (bw > 0 && bh > 0 && bmp.buffer != nullptr && atlas_cursor_y_ + bh + 2 < kAtlasSize) {
        std::vector<uint8_t> packed(static_cast<size_t>(bw) * bh, 0);
        const int pitch = bmp.pitch;
        const int abs_pitch = pitch < 0 ? -pitch : pitch;
        for (uint32_t row = 0; row < bh; ++row) {
            const uint32_t src_row = (pitch < 0) ? (bh - 1 - row) : row;
            const uint8_t* src = bmp.buffer + static_cast<size_t>(src_row) * static_cast<size_t>(abs_pitch);
            uint8_t* dst = packed.data() + static_cast<size_t>(row) * bw;
            if (bmp.pixel_mode == FT_PIXEL_MODE_GRAY) {
                std::copy_n(src, bw, dst);
            } else if (bmp.pixel_mode == FT_PIXEL_MODE_MONO) {
                for (uint32_t col = 0; col < bw; ++col) {
                    dst[col] = (src[col >> 3] & (0x80u >> (col & 7u))) ? 255u : 0u;
                }
            }
        }

        glBindTexture(GL_TEXTURE_2D, atlas_tex_);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexSubImage2D(GL_TEXTURE_2D, 0,
                        static_cast<GLint>(atlas_cursor_x_), static_cast<GLint>(atlas_cursor_y_),
                        static_cast<GLsizei>(bw), static_cast<GLsizei>(bh),
                        GL_RED, GL_UNSIGNED_BYTE, packed.data());
    }

    AtlasGlyph g{
        .u0 = static_cast<float>(atlas_cursor_x_) / static_cast<float>(kAtlasSize),
        .v0 = static_cast<float>(atlas_cursor_y_) / static_cast<float>(kAtlasSize),
        .u1 = static_cast<float>(atlas_cursor_x_ + bw) / static_cast<float>(kAtlasSize),
        .v1 = static_cast<float>(atlas_cursor_y_ + bh) / static_cast<float>(kAtlasSize),
        .bearing_x = static_cast<int16_t>(face->glyph->bitmap_left),
        .bearing_y = static_cast<int16_t>(face->glyph->bitmap_top),
        .width = static_cast<uint16_t>(bw),
        .height = static_cast<uint16_t>(bh),
    };

    atlas_cursor_x_ += bw + 2;
    atlas_row_h_ = std::max(atlas_row_h_, bh);
    return glyph_cache_.emplace(key, g).first->second;
}

void Renderer::flush_quads() {
    if (quad_batch_.empty()) return;
    glUseProgram(quad_program_);
    const GLint loc = glGetUniformLocation(quad_program_, "u_viewport");
    glUniform2f(loc, static_cast<float>(phys_width_ / scale_),
                static_cast<float>(phys_height_ / scale_));
    glBindVertexArray(quad_vao_);
    glBindBuffer(GL_ARRAY_BUFFER, quad_vbo_);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(quad_batch_.size() * sizeof(RoundedQuadCommand)),
                 quad_batch_.data(), GL_STREAM_DRAW);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, static_cast<GLsizei>(quad_batch_.size()));
    glBindVertexArray(0);
    quad_batch_.clear();
}

void Renderer::flush_lines() {
    if (line_batch_.empty()) return;
    glUseProgram(line_program_);
    const GLint loc = glGetUniformLocation(line_program_, "u_viewport");
    glUniform2f(loc, static_cast<float>(phys_width_ / scale_),
                static_cast<float>(phys_height_ / scale_));
    glBindVertexArray(line_vao_);
    glBindBuffer(GL_ARRAY_BUFFER, line_vbo_);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(line_batch_.size() * sizeof(LineCommand)),
                 line_batch_.data(), GL_STREAM_DRAW);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, static_cast<GLsizei>(line_batch_.size()));
    glBindVertexArray(0);
    line_batch_.clear();
}

void Renderer::flush_triangles() {
    if (tri_batch_.empty()) return;
    glUseProgram(tri_program_);
    const GLint loc = glGetUniformLocation(tri_program_, "u_viewport");
    glUniform2f(loc, static_cast<float>(phys_width_ / scale_),
                static_cast<float>(phys_height_ / scale_));
    glBindVertexArray(tri_vao_);
    glBindBuffer(GL_ARRAY_BUFFER, tri_vbo_);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(tri_batch_.size() * sizeof(TriangleCommand)),
                 tri_batch_.data(), GL_STREAM_DRAW);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, static_cast<GLsizei>(tri_batch_.size()));
    glBindVertexArray(0);
    tri_batch_.clear();
}

void Renderer::flush_text() {
    if (text_batch_.empty()) return;
    glUseProgram(text_program_);
    const GLint vp_loc = glGetUniformLocation(text_program_, "u_viewport");
    glUniform2f(vp_loc, static_cast<float>(phys_width_ / scale_),
                static_cast<float>(phys_height_ / scale_));
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, atlas_tex_);
    glUniform1i(glGetUniformLocation(text_program_, "u_atlas"), 0);

    glBindVertexArray(text_vao_);
    glBindBuffer(GL_ARRAY_BUFFER, text_vbo_);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(text_batch_.size() * sizeof(TextGlyphCommand)),
                 text_batch_.data(), GL_STREAM_DRAW);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, static_cast<GLsizei>(text_batch_.size()));
    glBindVertexArray(0);
    text_batch_.clear();
}

void Renderer::end_frame(const std::vector<Rect>&) {
    flush_quads();
    flush_lines();
    flush_triangles();
    flush_text();
    eglSwapBuffers(egl_display_, egl_surface_);
}

}  // namespace waytzar::render

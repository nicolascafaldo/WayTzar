#pragma once

#include <wayland-client.h>
#include <wayland-cursor.h>
#include <wayland-egl.h>
#include <xkbcommon/xkbcommon.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

struct xdg_wm_base;
struct xdg_surface;
struct xdg_toplevel;
struct xdg_popup;
struct zxdg_decoration_manager_v1;
struct zxdg_toplevel_decoration_v1;
struct wp_viewporter;
struct wp_viewport;
struct wp_fractional_scale_manager_v1;
struct wp_fractional_scale_v1;
struct xdg_activation_v1;
struct zwp_primary_selection_device_manager_v1;

#ifdef WAYTZAR_HAS_WLR_DATA_CONTROL
struct zwlr_data_control_manager_v1;
struct zwlr_data_control_device_v1;
#endif

#ifdef WAYTZAR_HAS_WLR_LAYER_SHELL
struct zwlr_layer_shell_v1;
#endif

namespace waytzar::wayland {

enum class Modifiers : uint32_t {
    None  = 0,
    Shift = 1 << 0,
    Ctrl  = 1 << 1,
    Alt   = 1 << 2,
    Super = 1 << 3,
};

inline Modifiers operator|(Modifiers a, Modifiers b) {
    return static_cast<Modifiers>(static_cast<uint32_t>(a) | static_cast<uint32_t>(b));
}

inline bool has_mod(Modifiers mask, Modifiers flag) {
    return (static_cast<uint32_t>(mask) & static_cast<uint32_t>(flag)) != 0;
}

struct PointerEvent {
    enum class Kind { Motion, Button, Axis, Enter, Leave };
    Kind kind{Kind::Motion};
    double x{0.0};
    double y{0.0};
    uint32_t button{0};
    bool pressed{false};
    double scroll_x{0.0};
    double scroll_y{0.0};
    uint32_t serial{0};
    Modifiers mods{Modifiers::None};
};

struct KeyEvent {
    uint32_t keysym{0};
    uint32_t scancode{0};
    bool pressed{false};
    Modifiers mods{Modifiers::None};
    std::string utf8;
};

struct DragHoverEvent {
    enum class Kind { Enter, Motion, Leave };
    Kind kind{Kind::Motion};
    double x{0.0};
    double y{0.0};
    bool is_copy{false};
    bool is_internal{false};
};

struct DropEvent {
    double x{0.0};
    double y{0.0};
    std::vector<std::string> uri_list;
    bool is_copy{false};
    bool is_internal{false};
};

struct WindowCallbacks {
    std::function<void(uint32_t width, uint32_t height, double scale)> on_configure;
    std::function<void()> on_frame;
    std::function<void()> on_close;
    std::function<void(const PointerEvent&)> on_pointer;
    std::function<void(const KeyEvent&)> on_key;
    std::function<void(const DragHoverEvent&)> on_drag_hover;
    std::function<void(const DropEvent&)> on_drop;
    std::function<void(bool focused)> on_focus;
};

struct ProtocolSupport {
    bool xdg_decoration{false};
    bool fractional_scale{false};
    bool viewporter{false};
    bool xdg_activation{false};
    bool primary_selection{false};
    bool wlr_data_control{false};
    bool wlr_layer_shell{false};
    bool wlr_foreign_toplevel{false};
    bool server_side_decorations{false};
};

class WaylandClient {
public:
    WaylandClient();
    ~WaylandClient();

    WaylandClient(const WaylandClient&) = delete;
    WaylandClient& operator=(const WaylandClient&) = delete;

    bool connect(std::string_view app_id, std::string_view title,
                 uint32_t initial_width, uint32_t initial_height);
    void set_callbacks(WindowCallbacks callbacks);

    // Main epoll-friendly file descriptor integration (canonical libwayland prepare/read pattern)
    int display_fd() const;
    bool prepare_read();
    bool read_events();
    void cancel_read();
    bool dispatch_pending();
    bool flush();
    bool frame_pending() const { return frame_pending_; }

    // Window state management (xdg-shell + xdg-decoration)
    void set_title(std::string_view title);
    void set_maximized(bool maximized);
    void set_minimized();
    void set_cursor(const char* cursor_name);
    void start_interactive_move(uint32_t serial);
    void start_interactive_resize(uint32_t serial, uint32_t edges);
    void request_frame_callback();
    void damage_buffer(int32_t x, int32_t y, int32_t w, int32_t h);

    // Native Wayland / wlroots clipboard, drag-and-drop & xdg-activation
    void copy_to_clipboard(std::string_view mime_type, std::string_view payload);
    std::optional<std::string> read_clipboard(std::string_view preferred_mime) const;
    bool start_file_drag(const std::vector<std::string>& file_paths, uint32_t serial);
    bool is_wayland_drag_active() const { return self_drag_active_ || dnd_offer_ != nullptr; }
    std::string request_activation_token();

    wl_display* display() const { return display_; }
    wl_surface* surface() const { return surface_; }
    wl_egl_window* egl_window() const { return egl_window_; }
    uint32_t logical_width() const { return width_; }
    uint32_t logical_height() const { return height_; }
    double scale_factor() const { return scale_factor_; }
    bool should_close() const { return should_close_; }
    const ProtocolSupport& protocols() const { return protocols_; }

private:
    static void registry_global(void* data, wl_registry* reg, uint32_t id,
                                const char* iface, uint32_t version);
    static void registry_global_remove(void* data, wl_registry* reg, uint32_t id);
    static void xdg_surface_configure(void* data, xdg_surface* surface, uint32_t serial);
    static void xdg_toplevel_configure(void* data, xdg_toplevel* toplevel,
                                       int32_t width, int32_t height, wl_array* states);
    static void xdg_toplevel_close(void* data, xdg_toplevel* toplevel);
    static void xdg_toplevel_configure_bounds(void* data, xdg_toplevel* toplevel,
                                              int32_t width, int32_t height);
    static void xdg_toplevel_wm_capabilities(void* data, xdg_toplevel* toplevel,
                                             wl_array* capabilities);
    static void fractional_scale_preferred(void* data, wp_fractional_scale_v1* fs,
                                           uint32_t scale_120);
    static void decoration_configure(void* data, zxdg_toplevel_decoration_v1* dec, uint32_t mode);
    static void seat_capabilities(void* data, wl_seat* seat, uint32_t caps);
    static void seat_name(void* data, wl_seat* seat, const char* name);
    static void pointer_enter(void* data, wl_pointer* ptr, uint32_t serial,
                              wl_surface* surface, wl_fixed_t sx, wl_fixed_t sy);
    static void pointer_leave(void* data, wl_pointer* ptr, uint32_t serial, wl_surface* surface);
    static void pointer_motion(void* data, wl_pointer* ptr, uint32_t time,
                               wl_fixed_t sx, wl_fixed_t sy);
    static void pointer_button(void* data, wl_pointer* ptr, uint32_t serial,
                               uint32_t time, uint32_t button, uint32_t state);
    static void pointer_axis(void* data, wl_pointer* ptr, uint32_t time,
                             uint32_t axis, wl_fixed_t value);
    static void keyboard_keymap(void* data, wl_keyboard* kbd, uint32_t format,
                                int32_t fd, uint32_t size);
    static void keyboard_enter(void* data, wl_keyboard* kbd, uint32_t serial,
                               wl_surface* surface, wl_array* keys);
    static void keyboard_leave(void* data, wl_keyboard* kbd, uint32_t serial, wl_surface* surface);
    static void keyboard_key(void* data, wl_keyboard* kbd, uint32_t serial,
                             uint32_t time, uint32_t key, uint32_t state);
    static void keyboard_modifiers(void* data, wl_keyboard* kbd, uint32_t serial,
                                   uint32_t depressed, uint32_t latched,
                                   uint32_t locked, uint32_t group);

    // Wayland Drag-and-Drop & Clipboard (wl_data_device / wl_data_offer / wl_data_source)
    static void data_device_data_offer(void* data, wl_data_device* dev, wl_data_offer* offer);
    static void data_device_enter(void* data, wl_data_device* dev, uint32_t serial,
                                  wl_surface* surface, wl_fixed_t x, wl_fixed_t y,
                                  wl_data_offer* offer);
    static void data_device_leave(void* data, wl_data_device* dev);
    static void data_device_motion(void* data, wl_data_device* dev, uint32_t time,
                                   wl_fixed_t x, wl_fixed_t y);
    static void data_device_drop(void* data, wl_data_device* dev);
    static void data_device_selection(void* data, wl_data_device* dev, wl_data_offer* offer);

    static void data_offer_offer(void* data, wl_data_offer* offer, const char* mime_type);
    static void data_offer_source_actions(void* data, wl_data_offer* offer, uint32_t actions);
    static void data_offer_action(void* data, wl_data_offer* offer, uint32_t dnd_action);

    static void drag_source_target(void* data, wl_data_source* src, const char* mime_type);
    static void drag_source_send(void* data, wl_data_source* src, const char* mime_type, int32_t fd);
    static void drag_source_cancelled(void* data, wl_data_source* src);
    static void drag_source_dnd_drop_performed(void* data, wl_data_source* src);
    static void drag_source_dnd_finished(void* data, wl_data_source* src);
    static void drag_source_action(void* data, wl_data_source* src, uint32_t dnd_action);

    static void clip_source_target(void* data, wl_data_source* src, const char* mime_type);
    static void clip_source_send(void* data, wl_data_source* src, const char* mime_type, int32_t fd);
    static void clip_source_cancelled(void* data, wl_data_source* src);

    void update_dnd_offer_action();

    wl_display* display_{nullptr};
    wl_registry* registry_{nullptr};
    wl_compositor* compositor_{nullptr};
    wl_shm* shm_{nullptr};
    wl_seat* seat_{nullptr};
    wl_pointer* pointer_{nullptr};
    wl_keyboard* keyboard_{nullptr};
    wl_cursor_theme* cursor_theme_{nullptr};
    wl_surface* cursor_surface_{nullptr};
    wl_data_device_manager* data_device_mgr_{nullptr};
    wl_data_device* data_device_{nullptr};
    wl_data_offer* dnd_offer_{nullptr};
    wl_data_offer* selection_offer_{nullptr};
    wl_data_source* drag_source_{nullptr};
    wl_data_source* clipboard_source_{nullptr};

    uint32_t data_device_mgr_version_{1};
    uint32_t dnd_enter_serial_{0};
    uint32_t dnd_source_actions_{0};
    uint32_t dnd_chosen_action_{0};
    double dnd_x_{0.0};
    double dnd_y_{0.0};
    bool dnd_offer_has_uri_list_{false};
    bool dnd_offer_has_plain_text_{false};
    bool self_drag_active_{false};
    std::vector<std::string> self_drag_uris_;
    std::string self_drag_uri_payload_;
    std::string self_drag_plain_payload_;

    xdg_wm_base* xdg_wm_base_{nullptr};
    zxdg_decoration_manager_v1* decoration_mgr_{nullptr};
    wp_viewporter* viewporter_{nullptr};
    wp_fractional_scale_manager_v1* fractional_scale_mgr_{nullptr};
    xdg_activation_v1* xdg_activation_{nullptr};
    zwp_primary_selection_device_manager_v1* primary_selection_mgr_{nullptr};

#ifdef WAYTZAR_HAS_WLR_DATA_CONTROL
    zwlr_data_control_manager_v1* wlr_data_control_mgr_{nullptr};
    zwlr_data_control_device_v1* wlr_data_control_dev_{nullptr};
#endif
#ifdef WAYTZAR_HAS_WLR_LAYER_SHELL
    zwlr_layer_shell_v1* wlr_layer_shell_{nullptr};
#endif

    wl_surface* surface_{nullptr};
    wl_egl_window* egl_window_{nullptr};
    xdg_surface* xdg_surface_{nullptr};
    xdg_toplevel* xdg_toplevel_{nullptr};
    zxdg_toplevel_decoration_v1* toplevel_decoration_{nullptr};
    wp_viewport* viewport_{nullptr};
    wp_fractional_scale_v1* fractional_scale_{nullptr};
    wl_callback* frame_callback_{nullptr};

    xkb_context* xkb_ctx_{nullptr};
    xkb_keymap* xkb_keymap_{nullptr};
    xkb_state* xkb_state_{nullptr};

    uint32_t width_{1280};
    uint32_t height_{800};
    double scale_factor_{1.0};
    bool configured_{false};
    bool should_close_{false};
    bool frame_pending_{false};
    Modifiers active_mods_{Modifiers::None};
    double pointer_x_{0.0};
    double pointer_y_{0.0};
    uint32_t pointer_enter_serial_{0};
    uint32_t last_input_serial_{0};
    std::string active_cursor_;

    ProtocolSupport protocols_{};
    WindowCallbacks callbacks_{};
    std::string clipboard_mime_;
    std::string clipboard_data_;
};

}  // namespace waytzar::wayland

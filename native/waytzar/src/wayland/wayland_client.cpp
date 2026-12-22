#include "waytzar/wayland_client.hpp"

#include "fractional-scale-v1-client-protocol.h"
#include "primary-selection-unstable-v1-client-protocol.h"
#include "viewporter-client-protocol.h"
#include "xdg-activation-v1-client-protocol.h"
#include "xdg-decoration-unstable-v1-client-protocol.h"
#include "xdg-shell-client-protocol.h"

#ifdef WAYTZAR_HAS_WLR_DATA_CONTROL
#include "wlr-data-control-unstable-v1-client-protocol.h"
#endif
#ifdef WAYTZAR_HAS_WLR_LAYER_SHELL
// wlr-layer-shell XML uses a C parameter literally named 'namespace'
#define namespace wl_namespace
#include "wlr-layer-shell-unstable-v1-client-protocol.h"
#undef namespace
#endif

#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/mman.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <sstream>
#include <unordered_map>

namespace waytzar::wayland {

namespace {

struct OfferMeta {
    bool has_uri_list{false};
    bool has_plain_utf8{false};
    bool has_plain{false};
    uint32_t source_actions{0};
    uint32_t chosen_action{0};
};

std::unordered_map<wl_data_offer*, OfferMeta> g_offer_meta;

void destroy_offer(wl_data_offer*& offer) {
    if (!offer) return;
    g_offer_meta.erase(offer);
    wl_data_offer_destroy(offer);
    offer = nullptr;
}

std::string percent_encode_file_uri(const std::string& path) {
    std::string out = "file://";
    out.reserve(path.size() + 16);
    static constexpr char kHex[] = "0123456789ABCDEF";
    for (unsigned char c : path) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
            c == '/' || c == '-' || c == '_' || c == '.' || c == '~') {
            out.push_back(static_cast<char>(c));
        } else {
            out.push_back('%');
            out.push_back(kHex[(c >> 4) & 0xF]);
            out.push_back(kHex[c & 0xF]);
        }
    }
    return out;
}

std::string percent_decode_uri(std::string_view input) {
    std::string out;
    out.reserve(input.size());
    auto hex_val = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
        if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
        return -1;
    };
    for (size_t i = 0; i < input.size(); ++i) {
        if (input[i] == '%' && i + 2 < input.size()) {
            const int hi = hex_val(input[i + 1]);
            const int lo = hex_val(input[i + 2]);
            if (hi >= 0 && lo >= 0) {
                out.push_back(static_cast<char>((hi << 4) | lo));
                i += 2;
                continue;
            }
        }
        out.push_back(input[i]);
    }
    return out;
}

std::vector<std::string> parse_uri_list_payload(const std::string& raw) {
    std::vector<std::string> uris;
    std::istringstream iss(raw);
    std::string line;
    while (std::getline(iss, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == '\n' || line.back() == ' ')) {
            line.pop_back();
        }
        if (line.empty() || line[0] == '#') continue;
        if (line.rfind("file://", 0) == 0) {
            std::string body = line.substr(7);
            if (body.rfind("localhost/", 0) == 0) {
                body = body.substr(9);
            }
            uris.push_back("file://" + percent_decode_uri(body));
        } else if (!line.empty() && line[0] == '/') {
            uris.push_back("file://" + line);
        }
    }
    return uris;
}

void write_all_and_close(int fd, std::string_view payload) {
    const char* ptr = payload.data();
    size_t remaining = payload.size();
    while (remaining > 0) {
        const ssize_t n = write(fd, ptr, remaining);
        if (n > 0) {
            ptr += n;
            remaining -= static_cast<size_t>(n);
        } else if (n < 0 && errno == EINTR) {
            continue;
        } else {
            break;
        }
    }
    close(fd);
}

std::string read_fd_with_timeout(int fd, int timeout_ms) {
    std::string out;
    char buf[4096];
    pollfd pfd{};
    pfd.fd = fd;
    pfd.events = POLLIN;
    while (true) {
        const int pr = poll(&pfd, 1, timeout_ms);
        if (pr <= 0) break;
        if ((pfd.revents & POLLIN) != 0) {
            const ssize_t n = read(fd, buf, sizeof(buf));
            if (n > 0) {
                out.append(buf, static_cast<size_t>(n));
                if (out.size() > 1024 * 1024) break;
            } else if (n == 0) {
                break;
            } else if (errno != EINTR && errno != EAGAIN) {
                break;
            }
        } else {
            break;
        }
    }
    return out;
}

void xdg_wm_base_ping(void*, xdg_wm_base* base, uint32_t serial) {
    xdg_wm_base_pong(base, serial);
}

constexpr xdg_wm_base_listener kXdgWmBaseListener = {
    .ping = xdg_wm_base_ping,
};

void pointer_frame_noop(void*, wl_pointer*) {}
void pointer_axis_source_noop(void*, wl_pointer*, uint32_t) {}
void pointer_axis_stop_noop(void*, wl_pointer*, uint32_t, uint32_t) {}
void pointer_axis_discrete_noop(void*, wl_pointer*, uint32_t, int32_t) {}
void keyboard_repeat_info_noop(void*, wl_keyboard*, int32_t, int32_t) {}

}  // namespace

WaylandClient::WaylandClient() {
    xkb_ctx_ = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
}

WaylandClient::~WaylandClient() {
    if (frame_callback_) wl_callback_destroy(frame_callback_);
    if (fractional_scale_) wp_fractional_scale_v1_destroy(fractional_scale_);
    if (viewport_) wp_viewport_destroy(viewport_);
    if (toplevel_decoration_) zxdg_toplevel_decoration_v1_destroy(toplevel_decoration_);
    if (xdg_toplevel_) xdg_toplevel_destroy(xdg_toplevel_);
    if (xdg_surface_) xdg_surface_destroy(xdg_surface_);
    if (egl_window_) wl_egl_window_destroy(egl_window_);
    if (surface_) wl_surface_destroy(surface_);
    if (cursor_surface_) wl_surface_destroy(cursor_surface_);
    if (cursor_theme_) wl_cursor_theme_destroy(cursor_theme_);
    if (pointer_) wl_pointer_destroy(pointer_);
    if (keyboard_) wl_keyboard_destroy(keyboard_);
    destroy_offer(dnd_offer_);
    destroy_offer(selection_offer_);
    if (drag_source_) wl_data_source_destroy(drag_source_);
    if (clipboard_source_) wl_data_source_destroy(clipboard_source_);
    if (data_device_) wl_data_device_destroy(data_device_);
#ifdef WAYTZAR_HAS_WLR_DATA_CONTROL
    if (wlr_data_control_dev_) zwlr_data_control_device_v1_destroy(wlr_data_control_dev_);
#endif
    if (xkb_state_) xkb_state_unref(xkb_state_);
    if (xkb_keymap_) xkb_keymap_unref(xkb_keymap_);
    if (xkb_ctx_) xkb_context_unref(xkb_ctx_);
    if (registry_) wl_registry_destroy(registry_);
    if (display_) wl_display_disconnect(display_);
}

void WaylandClient::registry_global(void* data, wl_registry* reg, uint32_t id,
                                    const char* iface, uint32_t version) {
    auto* self = static_cast<WaylandClient*>(data);
    const std::string_view name(iface);

    if (name == wl_compositor_interface.name) {
        self->compositor_ = static_cast<wl_compositor*>(
            wl_registry_bind(reg, id, &wl_compositor_interface, std::min(version, 5u)));
    } else if (name == wl_shm_interface.name) {
        self->shm_ = static_cast<wl_shm*>(
            wl_registry_bind(reg, id, &wl_shm_interface, 1));
    } else if (name == wl_seat_interface.name) {
        self->seat_ = static_cast<wl_seat*>(
            wl_registry_bind(reg, id, &wl_seat_interface, std::min(version, 5u)));
        static const wl_seat_listener kSeatListener = [] {
            wl_seat_listener l{};
            l.capabilities = seat_capabilities;
            l.name = seat_name;
            return l;
        }();
        wl_seat_add_listener(self->seat_, &kSeatListener, self);
    } else if (name == wl_data_device_manager_interface.name) {
        self->data_device_mgr_version_ = std::min(version, 3u);
        self->data_device_mgr_ = static_cast<wl_data_device_manager*>(
            wl_registry_bind(reg, id, &wl_data_device_manager_interface, self->data_device_mgr_version_));
    } else if (name == xdg_wm_base_interface.name) {
        self->xdg_wm_base_ = static_cast<xdg_wm_base*>(
            wl_registry_bind(reg, id, &xdg_wm_base_interface, std::min(version, 5u)));
        xdg_wm_base_add_listener(self->xdg_wm_base_, &kXdgWmBaseListener, self);
    } else if (name == zxdg_decoration_manager_v1_interface.name) {
        self->decoration_mgr_ = static_cast<zxdg_decoration_manager_v1*>(
            wl_registry_bind(reg, id, &zxdg_decoration_manager_v1_interface, 1));
        self->protocols_.xdg_decoration = true;
    } else if (name == wp_viewporter_interface.name) {
        self->viewporter_ = static_cast<wp_viewporter*>(
            wl_registry_bind(reg, id, &wp_viewporter_interface, 1));
        self->protocols_.viewporter = true;
    } else if (name == wp_fractional_scale_manager_v1_interface.name) {
        self->fractional_scale_mgr_ = static_cast<wp_fractional_scale_manager_v1*>(
            wl_registry_bind(reg, id, &wp_fractional_scale_manager_v1_interface, 1));
        self->protocols_.fractional_scale = true;
    } else if (name == xdg_activation_v1_interface.name) {
        self->xdg_activation_ = static_cast<xdg_activation_v1*>(
            wl_registry_bind(reg, id, &xdg_activation_v1_interface, 1));
        self->protocols_.xdg_activation = true;
    } else if (name == zwp_primary_selection_device_manager_v1_interface.name) {
        self->primary_selection_mgr_ = static_cast<zwp_primary_selection_device_manager_v1*>(
            wl_registry_bind(reg, id, &zwp_primary_selection_device_manager_v1_interface, 1));
        self->protocols_.primary_selection = true;
    }
#ifdef WAYTZAR_HAS_WLR_DATA_CONTROL
    else if (name == zwlr_data_control_manager_v1_interface.name) {
        self->wlr_data_control_mgr_ = static_cast<zwlr_data_control_manager_v1*>(
            wl_registry_bind(reg, id, &zwlr_data_control_manager_v1_interface, std::min(version, 2u)));
        self->protocols_.wlr_data_control = true;
    }
#endif
#ifdef WAYTZAR_HAS_WLR_LAYER_SHELL
    else if (name == zwlr_layer_shell_v1_interface.name) {
        self->wlr_layer_shell_ = static_cast<zwlr_layer_shell_v1*>(
            wl_registry_bind(reg, id, &zwlr_layer_shell_v1_interface, std::min(version, 4u)));
        self->protocols_.wlr_layer_shell = true;
    }
#endif
}

void WaylandClient::registry_global_remove(void*, wl_registry*, uint32_t) {}

void WaylandClient::xdg_surface_configure(void* data, xdg_surface* surface, uint32_t serial) {
    auto* self = static_cast<WaylandClient*>(data);
    xdg_surface_ack_configure(surface, serial);
    self->configured_ = true;
    const uint32_t phys_w = std::max(1u, static_cast<uint32_t>(std::lround(self->width_ * self->scale_factor_)));
    const uint32_t phys_h = std::max(1u, static_cast<uint32_t>(std::lround(self->height_ * self->scale_factor_)));
    if (self->viewport_) {
        wp_viewport_set_destination(self->viewport_,
                                    static_cast<int32_t>(self->width_),
                                    static_cast<int32_t>(self->height_));
    }
    if (self->egl_window_) {
        wl_egl_window_resize(self->egl_window_, static_cast<int>(phys_w), static_cast<int>(phys_h), 0, 0);
    }
    if (self->callbacks_.on_configure) {
        self->callbacks_.on_configure(self->width_, self->height_, self->scale_factor_);
    }
}

void WaylandClient::xdg_toplevel_configure(void* data, xdg_toplevel*,
                                           int32_t width, int32_t height, wl_array*) {
    auto* self = static_cast<WaylandClient*>(data);
    if (width > 0 && height > 0) {
        self->width_ = static_cast<uint32_t>(width);
        self->height_ = static_cast<uint32_t>(height);
    }
}

void WaylandClient::xdg_toplevel_close(void* data, xdg_toplevel*) {
    auto* self = static_cast<WaylandClient*>(data);
    self->should_close_ = true;
    if (self->callbacks_.on_close) {
        self->callbacks_.on_close();
    }
}

void WaylandClient::xdg_toplevel_configure_bounds(void*, xdg_toplevel*, int32_t, int32_t) {}

void WaylandClient::xdg_toplevel_wm_capabilities(void*, xdg_toplevel*, wl_array*) {}

void WaylandClient::fractional_scale_preferred(void* data, wp_fractional_scale_v1*, uint32_t scale_120) {
    auto* self = static_cast<WaylandClient*>(data);
    self->scale_factor_ = std::max(0.5, static_cast<double>(scale_120) / 120.0);
    const uint32_t phys_w = std::max(1u, static_cast<uint32_t>(std::lround(self->width_ * self->scale_factor_)));
    const uint32_t phys_h = std::max(1u, static_cast<uint32_t>(std::lround(self->height_ * self->scale_factor_)));
    if (self->viewport_) {
        wp_viewport_set_destination(self->viewport_,
                                    static_cast<int32_t>(self->width_),
                                    static_cast<int32_t>(self->height_));
    }
    if (self->egl_window_) {
        wl_egl_window_resize(self->egl_window_, static_cast<int>(phys_w), static_cast<int>(phys_h), 0, 0);
    }
    if (self->callbacks_.on_configure) {
        self->callbacks_.on_configure(self->width_, self->height_, self->scale_factor_);
    }
}

void WaylandClient::decoration_configure(void* data, zxdg_toplevel_decoration_v1*, uint32_t mode) {
    auto* self = static_cast<WaylandClient*>(data);
    self->protocols_.server_side_decorations = (mode == ZXDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE);
}

void WaylandClient::seat_capabilities(void* data, wl_seat* seat, uint32_t caps) {
    auto* self = static_cast<WaylandClient*>(data);
    if ((caps & WL_SEAT_CAPABILITY_POINTER) && !self->pointer_) {
        self->pointer_ = wl_seat_get_pointer(seat);
        static const wl_pointer_listener kPointerListener = [] {
            wl_pointer_listener l{};
            l.enter = pointer_enter;
            l.leave = pointer_leave;
            l.motion = pointer_motion;
            l.button = pointer_button;
            l.axis = pointer_axis;
            l.frame = pointer_frame_noop;
            l.axis_source = pointer_axis_source_noop;
            l.axis_stop = pointer_axis_stop_noop;
            l.axis_discrete = pointer_axis_discrete_noop;
            return l;
        }();
        wl_pointer_add_listener(self->pointer_, &kPointerListener, self);
    }
    if ((caps & WL_SEAT_CAPABILITY_KEYBOARD) && !self->keyboard_) {
        self->keyboard_ = wl_seat_get_keyboard(seat);
        static const wl_keyboard_listener kKeyboardListener = [] {
            wl_keyboard_listener l{};
            l.keymap = keyboard_keymap;
            l.enter = keyboard_enter;
            l.leave = keyboard_leave;
            l.key = keyboard_key;
            l.modifiers = keyboard_modifiers;
            l.repeat_info = keyboard_repeat_info_noop;
            return l;
        }();
        wl_keyboard_add_listener(self->keyboard_, &kKeyboardListener, self);
    }
}

void WaylandClient::seat_name(void*, wl_seat*, const char*) {}

void WaylandClient::pointer_enter(void* data, wl_pointer*, uint32_t serial,
                                  wl_surface*, wl_fixed_t sx, wl_fixed_t sy) {
    auto* self = static_cast<WaylandClient*>(data);
    self->pointer_enter_serial_ = serial;
    self->last_input_serial_ = serial;
    self->pointer_x_ = wl_fixed_to_double(sx);
    self->pointer_y_ = wl_fixed_to_double(sy);
    self->active_cursor_.clear();
    self->set_cursor("left_ptr");
    if (self->callbacks_.on_pointer) {
        PointerEvent ev{};
        ev.kind = PointerEvent::Kind::Enter;
        ev.x = self->pointer_x_;
        ev.y = self->pointer_y_;
        ev.serial = serial;
        ev.mods = self->active_mods_;
        self->callbacks_.on_pointer(ev);
    }
}

void WaylandClient::pointer_leave(void* data, wl_pointer*, uint32_t serial, wl_surface*) {
    auto* self = static_cast<WaylandClient*>(data);
    if (self->callbacks_.on_pointer) {
        PointerEvent ev{};
        ev.kind = PointerEvent::Kind::Leave;
        ev.serial = serial;
        self->callbacks_.on_pointer(ev);
    }
}

void WaylandClient::pointer_motion(void* data, wl_pointer*, uint32_t,
                                   wl_fixed_t sx, wl_fixed_t sy) {
    auto* self = static_cast<WaylandClient*>(data);
    self->pointer_x_ = wl_fixed_to_double(sx);
    self->pointer_y_ = wl_fixed_to_double(sy);
    if (self->callbacks_.on_pointer) {
        PointerEvent ev{};
        ev.kind = PointerEvent::Kind::Motion;
        ev.x = self->pointer_x_;
        ev.y = self->pointer_y_;
        ev.mods = self->active_mods_;
        self->callbacks_.on_pointer(ev);
    }
}

void WaylandClient::pointer_button(void* data, wl_pointer*, uint32_t serial,
                                   uint32_t, uint32_t button, uint32_t state) {
    auto* self = static_cast<WaylandClient*>(data);
    self->last_input_serial_ = serial;
    if (self->callbacks_.on_pointer) {
        PointerEvent ev{};
        ev.kind = PointerEvent::Kind::Button;
        ev.x = self->pointer_x_;
        ev.y = self->pointer_y_;
        ev.button = button;
        ev.pressed = (state == WL_POINTER_BUTTON_STATE_PRESSED);
        ev.serial = serial;
        ev.mods = self->active_mods_;
        self->callbacks_.on_pointer(ev);
    }
}

void WaylandClient::pointer_axis(void* data, wl_pointer*, uint32_t,
                                 uint32_t axis, wl_fixed_t value) {
    auto* self = static_cast<WaylandClient*>(data);
    if (self->callbacks_.on_pointer) {
        PointerEvent ev{};
        ev.kind = PointerEvent::Kind::Axis;
        ev.x = self->pointer_x_;
        ev.y = self->pointer_y_;
        if (axis == WL_POINTER_AXIS_VERTICAL_SCROLL) {
            ev.scroll_y = wl_fixed_to_double(value) / 10.0;
        } else {
            ev.scroll_x = wl_fixed_to_double(value) / 10.0;
        }
        ev.mods = self->active_mods_;
        self->callbacks_.on_pointer(ev);
    }
}

void WaylandClient::keyboard_keymap(void* data, wl_keyboard*, uint32_t format,
                                    int32_t fd, uint32_t size) {
    auto* self = static_cast<WaylandClient*>(data);
    if (format != WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1 || !self->xkb_ctx_) {
        close(fd);
        return;
    }
    char* map_shm = static_cast<char*>(mmap(nullptr, size, PROT_READ, MAP_PRIVATE, fd, 0));
    close(fd);
    if (map_shm == MAP_FAILED) return;

    if (self->xkb_state_) xkb_state_unref(self->xkb_state_);
    if (self->xkb_keymap_) xkb_keymap_unref(self->xkb_keymap_);
    self->xkb_keymap_ = xkb_keymap_new_from_string(
        self->xkb_ctx_, map_shm, XKB_KEYMAP_FORMAT_TEXT_V1, XKB_KEYMAP_COMPILE_NO_FLAGS);
    munmap(map_shm, size);
    if (self->xkb_keymap_) {
        self->xkb_state_ = xkb_state_new(self->xkb_keymap_);
    }
}

void WaylandClient::keyboard_enter(void* data, wl_keyboard*, uint32_t serial, wl_surface*, wl_array*) {
    auto* self = static_cast<WaylandClient*>(data);
    self->last_input_serial_ = serial;
    if (self->callbacks_.on_focus) self->callbacks_.on_focus(true);
}

void WaylandClient::keyboard_leave(void* data, wl_keyboard*, uint32_t, wl_surface*) {
    auto* self = static_cast<WaylandClient*>(data);
    if (self->callbacks_.on_focus) self->callbacks_.on_focus(false);
}

void WaylandClient::keyboard_key(void* data, wl_keyboard*, uint32_t serial,
                                 uint32_t, uint32_t key, uint32_t state) {
    auto* self = static_cast<WaylandClient*>(data);
    self->last_input_serial_ = serial;
    if (!self->xkb_state_ || !self->callbacks_.on_key) return;
    const xkb_keycode_t code = key + 8;
    const xkb_keysym_t sym = xkb_state_key_get_one_sym(self->xkb_state_, code);
    char buf[32]{};
    const int n = xkb_state_key_get_utf8(self->xkb_state_, code, buf, sizeof(buf));
    KeyEvent ev{};
    ev.keysym = static_cast<uint32_t>(sym);
    ev.scancode = key;
    ev.pressed = (state == WL_KEYBOARD_KEY_STATE_PRESSED);
    ev.mods = self->active_mods_;
    if (n > 0) ev.utf8.assign(buf, static_cast<size_t>(n));
    self->callbacks_.on_key(ev);
}

void WaylandClient::keyboard_modifiers(void* data, wl_keyboard*, uint32_t,
                                       uint32_t depressed, uint32_t latched,
                                       uint32_t locked, uint32_t group) {
    auto* self = static_cast<WaylandClient*>(data);
    if (!self->xkb_state_) return;
    xkb_state_update_mask(self->xkb_state_, depressed, latched, locked, 0, 0, group);
    Modifiers m = Modifiers::None;
    if (xkb_state_mod_name_is_active(self->xkb_state_, XKB_MOD_NAME_SHIFT, XKB_STATE_MODS_EFFECTIVE) > 0) {
        m = m | Modifiers::Shift;
    }
    if (xkb_state_mod_name_is_active(self->xkb_state_, XKB_MOD_NAME_CTRL, XKB_STATE_MODS_EFFECTIVE) > 0) {
        m = m | Modifiers::Ctrl;
    }
    if (xkb_state_mod_name_is_active(self->xkb_state_, XKB_MOD_NAME_ALT, XKB_STATE_MODS_EFFECTIVE) > 0) {
        m = m | Modifiers::Alt;
    }
    if (xkb_state_mod_name_is_active(self->xkb_state_, XKB_MOD_NAME_LOGO, XKB_STATE_MODS_EFFECTIVE) > 0) {
        m = m | Modifiers::Super;
    }
    self->active_mods_ = m;
    if (self->dnd_offer_) {
        self->update_dnd_offer_action();
        if (self->callbacks_.on_drag_hover) {
            const bool is_copy =
                has_mod(self->active_mods_, Modifiers::Ctrl) ||
                (!self->self_drag_active_ &&
                 self->dnd_chosen_action_ != WL_DATA_DEVICE_MANAGER_DND_ACTION_MOVE);
            self->callbacks_.on_drag_hover(
                {DragHoverEvent::Kind::Motion, self->dnd_x_, self->dnd_y_, is_copy, self->self_drag_active_});
        }
    }
}

// ---------- Native Wayland Drag-and-Drop & Clipboard (wl_data_device) ----------

void WaylandClient::update_dnd_offer_action() {
    if (!dnd_offer_) return;
    const bool accept = self_drag_active_ || dnd_offer_has_uri_list_ || dnd_offer_has_plain_text_;
    const char* mime = nullptr;
    if (self_drag_active_ || dnd_offer_has_uri_list_) {
        mime = "text/uri-list";
    } else if (dnd_offer_has_plain_text_) {
        const auto it = g_offer_meta.find(dnd_offer_);
        mime = (it != g_offer_meta.end() && !it->second.has_plain_utf8 && it->second.has_plain)
                   ? "text/plain"
                   : "text/plain;charset=utf-8";
    }
    wl_data_offer_accept(dnd_offer_, dnd_enter_serial_, accept ? mime : nullptr);

    if (data_device_mgr_version_ >= 3) {
        const uint32_t dnd_actions =
            accept ? (WL_DATA_DEVICE_MANAGER_DND_ACTION_COPY | WL_DATA_DEVICE_MANAGER_DND_ACTION_MOVE)
                   : WL_DATA_DEVICE_MANAGER_DND_ACTION_NONE;
        const bool prefer_copy =
            !self_drag_active_ ? !has_mod(active_mods_, Modifiers::Shift)
                               : has_mod(active_mods_, Modifiers::Ctrl);
        const uint32_t preferred =
            accept ? (prefer_copy ? WL_DATA_DEVICE_MANAGER_DND_ACTION_COPY
                                  : WL_DATA_DEVICE_MANAGER_DND_ACTION_MOVE)
                   : WL_DATA_DEVICE_MANAGER_DND_ACTION_NONE;
        wl_data_offer_set_actions(dnd_offer_, dnd_actions, preferred);
    }
}

void WaylandClient::data_offer_offer(void*, wl_data_offer* offer, const char* mime_type) {
    if (!offer || !mime_type) return;
    auto& meta = g_offer_meta[offer];
    const std::string_view m(mime_type);
    if (m == "text/uri-list") meta.has_uri_list = true;
    else if (m == "text/plain;charset=utf-8") meta.has_plain_utf8 = true;
    else if (m == "text/plain") meta.has_plain = true;
}

void WaylandClient::data_offer_source_actions(void* data, wl_data_offer* offer, uint32_t actions) {
    auto* self = static_cast<WaylandClient*>(data);
    g_offer_meta[offer].source_actions = actions;
    if (offer == self->dnd_offer_) self->dnd_source_actions_ = actions;
}

void WaylandClient::data_offer_action(void* data, wl_data_offer* offer, uint32_t dnd_action) {
    auto* self = static_cast<WaylandClient*>(data);
    g_offer_meta[offer].chosen_action = dnd_action;
    if (offer == self->dnd_offer_) self->dnd_chosen_action_ = dnd_action;
}

void WaylandClient::data_device_data_offer(void* data, wl_data_device*, wl_data_offer* offer) {
    auto* self = static_cast<WaylandClient*>(data);
    if (!offer) return;
    g_offer_meta[offer] = OfferMeta{};
    static const wl_data_offer_listener kOfferListener = [] {
        wl_data_offer_listener l{};
        l.offer = data_offer_offer;
        l.source_actions = data_offer_source_actions;
        l.action = data_offer_action;
        return l;
    }();
    wl_data_offer_add_listener(offer, &kOfferListener, self);
}

void WaylandClient::data_device_enter(void* data, wl_data_device*, uint32_t serial,
                                      wl_surface*, wl_fixed_t x, wl_fixed_t y,
                                      wl_data_offer* offer) {
    auto* self = static_cast<WaylandClient*>(data);
    if (self->dnd_offer_ && self->dnd_offer_ != offer) {
        destroy_offer(self->dnd_offer_);
    }
    self->dnd_offer_ = offer;
    self->dnd_enter_serial_ = serial;
    self->dnd_x_ = wl_fixed_to_double(x);
    self->dnd_y_ = wl_fixed_to_double(y);

    const auto it = g_offer_meta.find(offer);
    if (it != g_offer_meta.end()) {
        self->dnd_offer_has_uri_list_ = it->second.has_uri_list;
        self->dnd_offer_has_plain_text_ = it->second.has_plain_utf8 || it->second.has_plain;
        self->dnd_source_actions_ = it->second.source_actions;
        self->dnd_chosen_action_ = it->second.chosen_action;
    } else {
        self->dnd_offer_has_uri_list_ = false;
        self->dnd_offer_has_plain_text_ = false;
        self->dnd_source_actions_ = 0;
        self->dnd_chosen_action_ = 0;
    }

    self->update_dnd_offer_action();

    if (self->callbacks_.on_drag_hover &&
        (self->self_drag_active_ || self->dnd_offer_has_uri_list_ || self->dnd_offer_has_plain_text_)) {
        const bool is_copy =
            self->self_drag_active_ ? has_mod(self->active_mods_, Modifiers::Ctrl)
                                    : !has_mod(self->active_mods_, Modifiers::Shift);
        self->callbacks_.on_drag_hover(
            {DragHoverEvent::Kind::Enter, self->dnd_x_, self->dnd_y_, is_copy, self->self_drag_active_});
    }
}

void WaylandClient::data_device_leave(void* data, wl_data_device*) {
    auto* self = static_cast<WaylandClient*>(data);
    destroy_offer(self->dnd_offer_);
    self->dnd_offer_has_uri_list_ = false;
    self->dnd_offer_has_plain_text_ = false;
    if (self->callbacks_.on_drag_hover) {
        self->callbacks_.on_drag_hover(
            {DragHoverEvent::Kind::Leave, self->dnd_x_, self->dnd_y_, false, self->self_drag_active_});
    }
}

void WaylandClient::data_device_motion(void* data, wl_data_device*, uint32_t,
                                       wl_fixed_t x, wl_fixed_t y) {
    auto* self = static_cast<WaylandClient*>(data);
    self->dnd_x_ = wl_fixed_to_double(x);
    self->dnd_y_ = wl_fixed_to_double(y);
    self->update_dnd_offer_action();
    if (self->callbacks_.on_drag_hover &&
        (self->self_drag_active_ || self->dnd_offer_has_uri_list_ || self->dnd_offer_has_plain_text_)) {
        const bool is_copy =
            self->self_drag_active_ ? has_mod(self->active_mods_, Modifiers::Ctrl)
                                    : !has_mod(self->active_mods_, Modifiers::Shift);
        self->callbacks_.on_drag_hover(
            {DragHoverEvent::Kind::Motion, self->dnd_x_, self->dnd_y_, is_copy, self->self_drag_active_});
    }
}

void WaylandClient::data_device_drop(void* data, wl_data_device*) {
    auto* self = static_cast<WaylandClient*>(data);
    if (!self->dnd_offer_) return;

    // Fast path for dropping our own dragged files back onto Waytzar (avoids single-thread self-pipe deadlock)
    if (self->self_drag_active_) {
        const auto uris = self->self_drag_uris_;
        const bool is_copy = has_mod(self->active_mods_, Modifiers::Ctrl);
        if (self->data_device_mgr_version_ >= 3 &&
            self->dnd_chosen_action_ != WL_DATA_DEVICE_MANAGER_DND_ACTION_NONE) {
            wl_data_offer_finish(self->dnd_offer_);
        }
        destroy_offer(self->dnd_offer_);
        self->self_drag_active_ = false;
        self->self_drag_uris_.clear();
        if (self->drag_source_) {
            wl_data_source_destroy(self->drag_source_);
            self->drag_source_ = nullptr;
        }
        if (self->callbacks_.on_drag_hover) {
            self->callbacks_.on_drag_hover({DragHoverEvent::Kind::Leave, self->dnd_x_, self->dnd_y_, false, true});
        }
        if (self->callbacks_.on_drop && !uris.empty()) {
            self->callbacks_.on_drop({self->dnd_x_, self->dnd_y_, uris, is_copy, true});
        }
        return;
    }

    const char* mime = nullptr;
    if (self->dnd_offer_has_uri_list_) {
        mime = "text/uri-list";
    } else if (self->dnd_offer_has_plain_text_) {
        const auto it = g_offer_meta.find(self->dnd_offer_);
        mime = (it != g_offer_meta.end() && !it->second.has_plain_utf8 && it->second.has_plain)
                   ? "text/plain"
                   : "text/plain;charset=utf-8";
    }

    std::vector<std::string> uris;
    if (mime) {
        int fds[2]{-1, -1};
        if (pipe2(fds, O_CLOEXEC) == 0) {
            wl_data_offer_receive(self->dnd_offer_, mime, fds[1]);
            close(fds[1]);
            wl_display_flush(self->display_);
            const std::string payload = read_fd_with_timeout(fds[0], 600);
            close(fds[0]);
            uris = parse_uri_list_payload(payload);
        }
    }

    const bool is_copy = !has_mod(self->active_mods_, Modifiers::Shift);
    if (self->data_device_mgr_version_ >= 3 &&
        self->dnd_chosen_action_ != WL_DATA_DEVICE_MANAGER_DND_ACTION_NONE) {
        wl_data_offer_finish(self->dnd_offer_);
    }
    destroy_offer(self->dnd_offer_);
    if (self->callbacks_.on_drag_hover) {
        self->callbacks_.on_drag_hover({DragHoverEvent::Kind::Leave, self->dnd_x_, self->dnd_y_, false, false});
    }
    if (self->callbacks_.on_drop && !uris.empty()) {
        self->callbacks_.on_drop({self->dnd_x_, self->dnd_y_, uris, is_copy, false});
    }
}

void WaylandClient::data_device_selection(void* data, wl_data_device*, wl_data_offer* offer) {
    auto* self = static_cast<WaylandClient*>(data);
    if (self->selection_offer_ && self->selection_offer_ != offer) {
        destroy_offer(self->selection_offer_);
    }
    self->selection_offer_ = offer;
}

void WaylandClient::drag_source_target(void*, wl_data_source*, const char*) {}

void WaylandClient::drag_source_send(void* data, wl_data_source*, const char* mime_type, int32_t fd) {
    auto* self = static_cast<WaylandClient*>(data);
    const std::string_view m = mime_type ? std::string_view(mime_type) : std::string_view{};
    if (m == "text/uri-list") {
        write_all_and_close(fd, self->self_drag_uri_payload_);
    } else {
        write_all_and_close(fd, self->self_drag_plain_payload_);
    }
}

void WaylandClient::drag_source_cancelled(void* data, wl_data_source* src) {
    auto* self = static_cast<WaylandClient*>(data);
    if (self->drag_source_ == src) {
        wl_data_source_destroy(src);
        self->drag_source_ = nullptr;
    }
    self->self_drag_active_ = false;
    self->self_drag_uris_.clear();
    if (self->callbacks_.on_drag_hover) {
        self->callbacks_.on_drag_hover({DragHoverEvent::Kind::Leave, self->dnd_x_, self->dnd_y_, false, true});
    }
}

void WaylandClient::drag_source_dnd_drop_performed(void*, wl_data_source*) {}

void WaylandClient::drag_source_dnd_finished(void* data, wl_data_source* src) {
    auto* self = static_cast<WaylandClient*>(data);
    if (self->drag_source_ == src) {
        wl_data_source_destroy(src);
        self->drag_source_ = nullptr;
    }
    self->self_drag_active_ = false;
    self->self_drag_uris_.clear();
    if (self->callbacks_.on_drag_hover) {
        self->callbacks_.on_drag_hover({DragHoverEvent::Kind::Leave, self->dnd_x_, self->dnd_y_, false, true});
    }
}

void WaylandClient::drag_source_action(void*, wl_data_source*, uint32_t) {}

void WaylandClient::clip_source_target(void*, wl_data_source*, const char*) {}

void WaylandClient::clip_source_send(void* data, wl_data_source*, const char*, int32_t fd) {
    auto* self = static_cast<WaylandClient*>(data);
    write_all_and_close(fd, self->clipboard_data_);
}

void WaylandClient::clip_source_cancelled(void* data, wl_data_source* src) {
    auto* self = static_cast<WaylandClient*>(data);
    if (self->clipboard_source_ == src) {
        wl_data_source_destroy(src);
        self->clipboard_source_ = nullptr;
    }
}

bool WaylandClient::start_file_drag(const std::vector<std::string>& file_paths, uint32_t serial) {
    if (!data_device_mgr_ || !data_device_ || !surface_ || file_paths.empty()) {
        return false;
    }
    if (drag_source_) {
        wl_data_source_destroy(drag_source_);
        drag_source_ = nullptr;
    }

    self_drag_uris_.clear();
    self_drag_uri_payload_.clear();
    self_drag_plain_payload_.clear();
    for (size_t i = 0; i < file_paths.size(); ++i) {
        self_drag_uris_.push_back("file://" + file_paths[i]);
        self_drag_uri_payload_ += percent_encode_file_uri(file_paths[i]);
        self_drag_uri_payload_ += "\r\n";
        if (i > 0) self_drag_plain_payload_ += '\n';
        self_drag_plain_payload_ += file_paths[i];
    }

    drag_source_ = wl_data_device_manager_create_data_source(data_device_mgr_);
    if (!drag_source_) return false;

    static const wl_data_source_listener kDragSourceListener = [] {
        wl_data_source_listener l{};
        l.target = drag_source_target;
        l.send = drag_source_send;
        l.cancelled = drag_source_cancelled;
        l.dnd_drop_performed = drag_source_dnd_drop_performed;
        l.dnd_finished = drag_source_dnd_finished;
        l.action = drag_source_action;
        return l;
    }();
    wl_data_source_add_listener(drag_source_, &kDragSourceListener, this);
    wl_data_source_offer(drag_source_, "text/uri-list");
    wl_data_source_offer(drag_source_, "text/plain;charset=utf-8");
    wl_data_source_offer(drag_source_, "text/plain");
    if (data_device_mgr_version_ >= 3) {
        wl_data_source_set_actions(
            drag_source_,
            WL_DATA_DEVICE_MANAGER_DND_ACTION_COPY | WL_DATA_DEVICE_MANAGER_DND_ACTION_MOVE);
    }

    self_drag_active_ = true;
    wl_data_device_start_drag(data_device_, drag_source_, surface_, nullptr, serial);
    wl_display_flush(display_);
    return true;
}

bool WaylandClient::connect(std::string_view app_id, std::string_view title,
                            uint32_t initial_width, uint32_t initial_height) {
    signal(SIGPIPE, SIG_IGN);
    width_ = initial_width;
    height_ = initial_height;

    display_ = wl_display_connect(nullptr);
    if (!display_) {
        std::cerr << "waytzar: failed to connect to Wayland display (check WAYLAND_DISPLAY)\n";
        return false;
    }

    static constexpr wl_registry_listener kRegistryListener = {
        .global = registry_global,
        .global_remove = registry_global_remove,
    };

    registry_ = wl_display_get_registry(display_);
    wl_registry_add_listener(registry_, &kRegistryListener, this);
    wl_display_roundtrip(display_);

    if (!compositor_ || !xdg_wm_base_) {
        std::cerr << "waytzar: compositor missing required wl_compositor or xdg_wm_base\n";
        return false;
    }

    if (shm_) {
        const char* xcursor_theme = std::getenv("XCURSOR_THEME");
        const char* xcursor_size_env = std::getenv("XCURSOR_SIZE");
        int cursor_size = 24;
        if (xcursor_size_env && *xcursor_size_env) {
            const int parsed = std::atoi(xcursor_size_env);
            if (parsed >= 12 && parsed <= 128) cursor_size = parsed;
        }
        cursor_theme_ = wl_cursor_theme_load(
            (xcursor_theme && *xcursor_theme) ? xcursor_theme : nullptr, cursor_size, shm_);
        if (!cursor_theme_) {
            cursor_theme_ = wl_cursor_theme_load(nullptr, 24, shm_);
        }
        cursor_surface_ = wl_compositor_create_surface(compositor_);
    }

    surface_ = wl_compositor_create_surface(compositor_);
    egl_window_ = wl_egl_window_create(surface_, static_cast<int>(width_), static_cast<int>(height_));
    xdg_surface_ = xdg_wm_base_get_xdg_surface(xdg_wm_base_, surface_);
    static const xdg_surface_listener kXdgSurfaceListener = [] {
        xdg_surface_listener l{};
        l.configure = xdg_surface_configure;
        return l;
    }();
    xdg_surface_add_listener(xdg_surface_, &kXdgSurfaceListener, this);

    xdg_toplevel_ = xdg_surface_get_toplevel(xdg_surface_);
    static const xdg_toplevel_listener kXdgToplevelListener = [] {
        xdg_toplevel_listener l{};
        l.configure = xdg_toplevel_configure;
        l.close = xdg_toplevel_close;
#ifdef XDG_TOPLEVEL_CONFIGURE_BOUNDS_SINCE_VERSION
        l.configure_bounds = xdg_toplevel_configure_bounds;
#endif
#ifdef XDG_TOPLEVEL_WM_CAPABILITIES_SINCE_VERSION
        l.wm_capabilities = xdg_toplevel_wm_capabilities;
#endif
        return l;
    }();
    xdg_toplevel_add_listener(xdg_toplevel_, &kXdgToplevelListener, this);

    xdg_toplevel_set_app_id(xdg_toplevel_, std::string(app_id).c_str());
    xdg_toplevel_set_title(xdg_toplevel_, std::string(title).c_str());
    xdg_toplevel_set_min_size(xdg_toplevel_, 640, 420);

    if (decoration_mgr_) {
        toplevel_decoration_ = zxdg_decoration_manager_v1_get_toplevel_decoration(
            decoration_mgr_, xdg_toplevel_);
        static const zxdg_toplevel_decoration_v1_listener kDecListener = [] {
            zxdg_toplevel_decoration_v1_listener l{};
            l.configure = decoration_configure;
            return l;
        }();
        zxdg_toplevel_decoration_v1_add_listener(toplevel_decoration_, &kDecListener, this);
        zxdg_toplevel_decoration_v1_set_mode(
            toplevel_decoration_, ZXDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE);
    }

    if (viewporter_ && fractional_scale_mgr_) {
        viewport_ = wp_viewporter_get_viewport(viewporter_, surface_);
        fractional_scale_ = wp_fractional_scale_manager_v1_get_fractional_scale(
            fractional_scale_mgr_, surface_);
        static const wp_fractional_scale_v1_listener kFractionalScaleListener = [] {
            wp_fractional_scale_v1_listener l{};
            l.preferred_scale = fractional_scale_preferred;
            return l;
        }();
        wp_fractional_scale_v1_add_listener(fractional_scale_, &kFractionalScaleListener, this);
    }

#ifdef WAYTZAR_HAS_WLR_DATA_CONTROL
    if (wlr_data_control_mgr_ && seat_) {
        wlr_data_control_dev_ = zwlr_data_control_manager_v1_get_data_device(
            wlr_data_control_mgr_, seat_);
    }
#endif

    if (data_device_mgr_ && seat_) {
        data_device_ = wl_data_device_manager_get_data_device(data_device_mgr_, seat_);
        static const wl_data_device_listener kDataDeviceListener = [] {
            wl_data_device_listener l{};
            l.data_offer = data_device_data_offer;
            l.enter = data_device_enter;
            l.leave = data_device_leave;
            l.motion = data_device_motion;
            l.drop = data_device_drop;
            l.selection = data_device_selection;
            return l;
        }();
        wl_data_device_add_listener(data_device_, &kDataDeviceListener, this);
    }

    wl_surface_commit(surface_);
    wl_display_roundtrip(display_);
    return true;
}

void WaylandClient::set_callbacks(WindowCallbacks callbacks) {
    callbacks_ = std::move(callbacks);
}

int WaylandClient::display_fd() const {
    return display_ ? wl_display_get_fd(display_) : -1;
}

bool WaylandClient::prepare_read() {
    if (!display_) return false;
    while (wl_display_prepare_read(display_) != 0) {
        if (wl_display_dispatch_pending(display_) < 0) return false;
    }
    return true;
}

bool WaylandClient::read_events() {
    if (!display_) return false;
    return wl_display_read_events(display_) == 0;
}

void WaylandClient::cancel_read() {
    if (display_) wl_display_cancel_read(display_);
}

bool WaylandClient::dispatch_pending() {
    if (!display_) return false;
    return wl_display_dispatch_pending(display_) >= 0;
}

bool WaylandClient::flush() {
    if (!display_) return false;
    while (wl_display_flush(display_) < 0) {
        if (errno == EAGAIN) return true;
        if (errno == EINTR) continue;
        return false;
    }
    return true;
}

void WaylandClient::set_title(std::string_view title) {
    if (xdg_toplevel_) {
        xdg_toplevel_set_title(xdg_toplevel_, std::string(title).c_str());
    }
}

void WaylandClient::set_maximized(bool maximized) {
    if (!xdg_toplevel_) return;
    if (maximized) {
        xdg_toplevel_set_maximized(xdg_toplevel_);
    } else {
        xdg_toplevel_unset_maximized(xdg_toplevel_);
    }
}

void WaylandClient::set_minimized() {
    if (xdg_toplevel_) xdg_toplevel_set_minimized(xdg_toplevel_);
}

void WaylandClient::set_cursor(const char* cursor_name) {
    if (!pointer_ || !cursor_theme_ || !cursor_surface_ || !cursor_name) return;
    if (active_cursor_ == cursor_name) return;
    wl_cursor* cursor = wl_cursor_theme_get_cursor(cursor_theme_, cursor_name);
    if (!cursor && std::strcmp(cursor_name, "left_ptr") != 0) {
        cursor = wl_cursor_theme_get_cursor(cursor_theme_, "left_ptr");
    }
    if (!cursor || cursor->image_count == 0) return;
    wl_cursor_image* img = cursor->images[0];
    wl_buffer* buf = wl_cursor_image_get_buffer(img);
    if (!buf) return;
    wl_pointer_set_cursor(pointer_, pointer_enter_serial_, cursor_surface_,
                          static_cast<int32_t>(img->hotspot_x),
                          static_cast<int32_t>(img->hotspot_y));
    wl_surface_attach(cursor_surface_, buf, 0, 0);
    wl_surface_damage_buffer(cursor_surface_, 0, 0,
                             static_cast<int32_t>(img->width),
                             static_cast<int32_t>(img->height));
    wl_surface_commit(cursor_surface_);
    active_cursor_ = cursor_name;
}

void WaylandClient::start_interactive_move(uint32_t serial) {
    if (xdg_toplevel_ && seat_) {
        xdg_toplevel_move(xdg_toplevel_, seat_, serial);
    }
}

void WaylandClient::start_interactive_resize(uint32_t serial, uint32_t edges) {
    if (xdg_toplevel_ && seat_) {
        xdg_toplevel_resize(xdg_toplevel_, seat_, serial, edges);
    }
}

void WaylandClient::request_frame_callback() {
    if (frame_pending_ || !surface_) return;
    frame_pending_ = true;
    static constexpr wl_callback_listener kFrameListener = {
        .done = [](void* data, wl_callback* cb, uint32_t) {
            auto* self = static_cast<WaylandClient*>(data);
            wl_callback_destroy(cb);
            self->frame_callback_ = nullptr;
            self->frame_pending_ = false;
            if (self->callbacks_.on_frame) self->callbacks_.on_frame();
        },
    };
    frame_callback_ = wl_surface_frame(surface_);
    wl_callback_add_listener(frame_callback_, &kFrameListener, this);
}

void WaylandClient::damage_buffer(int32_t x, int32_t y, int32_t w, int32_t h) {
    if (surface_) {
        wl_surface_damage_buffer(surface_, x, y, w, h);
    }
}

void WaylandClient::copy_to_clipboard(std::string_view mime_type, std::string_view payload) {
    clipboard_mime_ = std::string(mime_type);
    clipboard_data_ = std::string(payload);
    if (data_device_mgr_ && data_device_) {
        if (clipboard_source_) {
            wl_data_source_destroy(clipboard_source_);
            clipboard_source_ = nullptr;
        }
        clipboard_source_ = wl_data_device_manager_create_data_source(data_device_mgr_);
        if (clipboard_source_) {
            static const wl_data_source_listener kClipListener = [] {
                wl_data_source_listener l{};
                l.target = clip_source_target;
                l.send = clip_source_send;
                l.cancelled = clip_source_cancelled;
                l.dnd_drop_performed = drag_source_dnd_drop_performed;
                l.dnd_finished = drag_source_dnd_drop_performed;
                l.action = drag_source_action;
                return l;
            }();
            wl_data_source_add_listener(clipboard_source_, &kClipListener, this);
            wl_data_source_offer(clipboard_source_, clipboard_mime_.c_str());
            wl_data_source_offer(clipboard_source_, "text/plain;charset=utf-8");
            wl_data_source_offer(clipboard_source_, "text/plain");
            wl_data_device_set_selection(data_device_, clipboard_source_, last_input_serial_);
            wl_display_flush(display_);
        }
    }
}

std::optional<std::string> WaylandClient::read_clipboard(std::string_view) const {
    if (clipboard_data_.empty()) return std::nullopt;
    return clipboard_data_;
}

std::string WaylandClient::request_activation_token() {
    return {};
}

}  // namespace waytzar::wayland

#include "waytzar/renderer.hpp"
#include "waytzar/theme.hpp"
#include "waytzar/ui_shell.hpp"
#include "waytzar/vfs.hpp"
#include "waytzar/wayland_client.hpp"
#include "waytzar/xdg.hpp"

#include <sys/epoll.h>
#include <unistd.h>

#include <array>
#include <cmath>
#include <filesystem>
#include <iostream>

int main(int argc, char** argv) {
    using namespace waytzar;

    xdg::XdgService xdg;
    theme::ThemeEngine themes;
    themes.scan_user_themes(xdg.config_home() / "waytzar" / "themes");
    themes.apply_desktop_theme(xdg.query_desktop_theme(), xdg.config_home(), xdg.cache_home());

    wayland::WaylandClient wl;
    if (!wl.connect("org.waytzar.FileManager", "Waytzar", 1360, 840)) {
        return 1;
    }

    render::Renderer renderer;
    if (!renderer.init(wl.display(), wl.egl_window())) {
        std::cerr << "waytzar: failed to initialize EGL / OpenGL ES 3.0 renderer\n";
        return 1;
    }
    renderer.resize(
        static_cast<uint32_t>(std::lround(wl.logical_width() * wl.scale_factor())),
        static_cast<uint32_t>(std::lround(wl.logical_height() * wl.scale_factor())),
        wl.scale_factor());

    fs_core::VirtualFileSystem vfs;
    ui::UiShell shell(wl, renderer, xdg, themes, vfs);

    xdg.start_theme_watcher([&]() {
        const bool user_changed =
            themes.reload_user_themes(xdg.config_home() / "waytzar" / "themes");
        const bool desktop_changed =
            themes.apply_desktop_theme(xdg.query_desktop_theme(), xdg.config_home(), xdg.cache_home());
        if (user_changed || desktop_changed) {
            shell.on_desktop_theme_updated();
        }
    });

    const std::filesystem::path initial_dir =
        (argc > 1 && std::filesystem::is_directory(argv[1]))
            ? std::filesystem::path(argv[1])
            : xdg.user_dirs().home;
    shell.open_initial_tab(initial_dir);

    wl.set_callbacks({
        .on_configure = [&](uint32_t w, uint32_t h, double scale) {
            renderer.resize(
                static_cast<uint32_t>(std::lround(w * scale)),
                static_cast<uint32_t>(std::lround(h * scale)),
                scale);
            shell.mark_dirty();
        },
        .on_frame = [&]() {
            if (shell.needs_redraw()) {
                wl.request_frame_callback();
                shell.render(wl.logical_width(), wl.logical_height());
            }
        },
        .on_close = {},
        .on_pointer = [&](const wayland::PointerEvent& ev) { shell.handle_pointer(ev); },
        .on_key = [&](const wayland::KeyEvent& ev) { shell.handle_key(ev); },
        .on_drag_hover = [&](const wayland::DragHoverEvent& ev) { shell.handle_drag_hover(ev); },
        .on_drop = [&](const wayland::DropEvent& ev) { shell.handle_drop(ev); },
        .on_focus = {},
    });

    const int epfd = epoll_create1(EPOLL_CLOEXEC);
    auto watch_fd = [&](int fd) {
        if (fd < 0) return;
        epoll_event ev{};
        ev.events = EPOLLIN;
        ev.data.fd = fd;
        epoll_ctl(epfd, EPOLL_CTL_ADD, fd, &ev);
    };

    watch_fd(wl.display_fd());
    watch_fd(vfs.inotify_fd());
    watch_fd(xdg.theme_watch_fd());

    std::array<epoll_event, 8> events{};
    int theme_poll_ticks = 0;
    int mount_poll_ticks = 0;
    while (!wl.should_close()) {
        // Render only when dirty and not already waiting for compositor vsync callback
        if (shell.needs_redraw() && !wl.frame_pending()) {
            wl.request_frame_callback();
            shell.render(wl.logical_width(), wl.logical_height());
        }

        // Canonical libwayland epoll pattern (prevents EGL/Wayland event queue stalls)
        if (!wl.prepare_read()) break;
        if (!wl.flush()) {
            wl.cancel_read();
            break;
        }

        const int ready = epoll_wait(epfd, events.data(), static_cast<int>(events.size()), 16);
        bool wl_readable = false;
        bool inotify_readable = false;
        bool theme_fd_readable = false;
        for (int i = 0; i < ready; ++i) {
            if (events[i].data.fd == wl.display_fd()) wl_readable = true;
            else if (events[i].data.fd == vfs.inotify_fd()) inotify_readable = true;
            else if (events[i].data.fd == xdg.theme_watch_fd()) theme_fd_readable = true;
        }

        if (wl_readable) {
            if (!wl.read_events()) break;
        } else {
            wl.cancel_read();
        }
        if (!wl.dispatch_pending()) break;

        if (inotify_readable && vfs.drain_watch_events()) {
            shell.reload_active_directory();
        }

        if (theme_fd_readable || (++theme_poll_ticks >= 15)) {
            theme_poll_ticks = 0;
            xdg.poll_theme_events();
        }

        if (++mount_poll_ticks >= 150) {
            mount_poll_ticks = 0;
            shell.refresh_mounts();
        }
    }

    close(epfd);
    return 0;
}

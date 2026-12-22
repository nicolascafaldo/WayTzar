#!/usr/bin/env bash
# Waytzar — Local Fedora Installer & Builder (Native Wayland/wlroots C++20, zero Qt/GTK)
#
# Quick start after unzipping:
#   unzip waytzar-fedora.zip && cd waytzar && ./install.sh
#
# Automatically purges any previous Waytzar installations (RPM, /usr/local, /usr,
# ~/.local, stale build caches, and desktop entries) before building and installing.
#
# Options:
#   --user          Install to ~/.local instead of /usr/local
#   --rpm           Build a native Fedora RPM (.rpm) and install via dnf
#   --skip-deps     Skip installing Fedora build dependencies via dnf
#   --purge-config  Also remove ~/.config/waytzar and ~/.local/share/waytzar
#   --uninstall     Purge all Waytzar installs from the system and exit
#   -h, --help      Show this help message
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PREFIX="/usr/local"
USER_INSTALL=0
BUILD_RPM=0
SKIP_DEPS=0
PURGE_CONFIG=0
UNINSTALL=0

for arg in "$@"; do
    case "$arg" in
        --user)
            USER_INSTALL=1
            PREFIX="${HOME}/.local"
            ;;
        --rpm)
            BUILD_RPM=1
            ;;
        --skip-deps)
            SKIP_DEPS=1
            ;;
        --purge-config)
            PURGE_CONFIG=1
            ;;
        --uninstall)
            UNINSTALL=1
            ;;
        -h|--help)
            sed -n '2,16p' "$0"
            exit 0
            ;;
        *)
            echo "Error: unknown option '$arg' (run ./install.sh --help)" >&2
            exit 1
            ;;
    esac
done

# Pick dnf5 (Fedora 41–45+) or fall back to dnf
if command -v dnf5 >/dev/null 2>&1; then
    DNF="dnf5"
elif command -v dnf >/dev/null 2>&1; then
    DNF="dnf"
else
    DNF=""
fi

purge_old_installs() {
    echo "==> Purging any previous Waytzar installations..."

    # Stop running Waytzar instances cleanly
    if command -v pkill >/dev/null 2>&1 && pgrep -x waytzar >/dev/null 2>&1; then
        echo "    Stopping running waytzar process(es)..."
        pkill -x waytzar 2>/dev/null || true
    fi

    # Remove any installed Waytzar RPM package
    if command -v rpm >/dev/null 2>&1 && rpm -q waytzar >/dev/null 2>&1; then
        echo "    Removing previous waytzar RPM package..."
        if [[ -n "$DNF" ]]; then
            sudo "$DNF" remove -y waytzar
        else
            sudo rpm -e waytzar
        fi
    fi

    # Remove previous user-level installation (~/.local)
    local user_paths=(
        "${HOME}/.local/bin/waytzar"
        "${HOME}/.local/share/waytzar"
        "${HOME}/.local/share/applications/org.waytzar.FileManager.desktop"
        "${HOME}/.local/share/metainfo/org.waytzar.FileManager.metainfo.xml"
        "${XDG_CACHE_HOME:-$HOME/.cache}/waytzar"
    )
    local found_user=0
    for p in "${user_paths[@]}"; do
        if [[ -e "$p" || -L "$p" ]]; then
            rm -rf "$p"
            found_user=1
        fi
    done
    if [[ "$found_user" -eq 1 ]]; then
        echo "    Purged user-level files from ~/.local and cache."
    fi

    # Remove previous system-level installations (/usr/local and unmanaged /usr leftovers)
    local sys_paths=(
        "/usr/local/bin/waytzar"
        "/usr/local/share/waytzar"
        "/usr/local/share/applications/org.waytzar.FileManager.desktop"
        "/usr/local/share/metainfo/org.waytzar.FileManager.metainfo.xml"
        "/usr/bin/waytzar"
        "/usr/share/waytzar"
        "/usr/share/applications/org.waytzar.FileManager.desktop"
        "/usr/share/metainfo/org.waytzar.FileManager.metainfo.xml"
    )
    local existing_sys=()
    for p in "${sys_paths[@]}"; do
        if [[ -e "$p" || -L "$p" ]]; then
            existing_sys+=("$p")
        fi
    done
    if [[ "${#existing_sys[@]}" -gt 0 ]]; then
        echo "    Purging system-level files from /usr/local and /usr..."
        sudo rm -rf "${existing_sys[@]}"
    fi

    # Optionally purge user config & data directories
    if [[ "$PURGE_CONFIG" -eq 1 ]]; then
        rm -rf "${XDG_CONFIG_HOME:-$HOME/.config}/waytzar" \
               "${XDG_DATA_HOME:-$HOME/.local/share}/waytzar"
        echo "    Purged user config and data directories."
    fi

    # Remove stale local build artifacts so rebuilds are always clean
    rm -rf "$ROOT_DIR/build" "$ROOT_DIR/dist-fedora45"

    # Refresh desktop entry databases where present
    if command -v update-desktop-database >/dev/null 2>&1; then
        [[ -d "${HOME}/.local/share/applications" ]] && \
            update-desktop-database "${HOME}/.local/share/applications" 2>/dev/null || true
        if [[ "${#existing_sys[@]}" -gt 0 ]]; then
            [[ -d "/usr/local/share/applications" ]] && \
                sudo update-desktop-database "/usr/local/share/applications" 2>/dev/null || true
            [[ -d "/usr/share/applications" ]] && \
                sudo update-desktop-database "/usr/share/applications" 2>/dev/null || true
        fi
    fi

    # Clear bash/zsh command hash table
    hash -r 2>/dev/null || true
}

if [[ "$UNINSTALL" -eq 1 ]]; then
    purge_old_installs
    echo "==> Waytzar completely purged from system."
    exit 0
fi

if [[ -f /etc/os-release ]]; then
    # shellcheck disable=SC1091
    source /etc/os-release
    echo "==> Detected OS: ${PRETTY_NAME:-Linux}"
fi

# Always purge old installs and stale build caches before building & installing
purge_old_installs

CORE_DEPS=(
    gcc-c++
    cmake
    ninja-build
    pkgconf-pkg-config
    wayland-devel
    wayland-protocols-devel
    libxkbcommon-devel
    mesa-libEGL-devel
    mesa-libGLES-devel
    freetype-devel
    harfbuzz-devel
    fontconfig-devel
    dbus-devel
    libarchive-devel
    desktop-file-utils
    libappstream-glib
    xdg-utils
)

if [[ "$BUILD_RPM" -eq 1 ]]; then
    CORE_DEPS+=(rpm-build rpmdevtools tar gzip)
fi

if [[ "$SKIP_DEPS" -eq 0 ]]; then
    if [[ -z "$DNF" ]]; then
        echo "Warning: dnf/dnf5 not found; skipping automatic package installation." >&2
    else
        echo "==> Installing Fedora C++20/Wayland build dependencies via $DNF (zero Qt/GTK)..."
        sudo "$DNF" install -y "${CORE_DEPS[@]}"
        # Optional wlroots protocol XMLs (enables wlr-data-control & wlr-layer-shell when available)
        sudo "$DNF" install -y wlr-protocols-devel 2>/dev/null || \
            echo "Note: wlr-protocols-devel not available in enabled repos; building with core Wayland/XDG protocols."
    fi
fi

if [[ "$BUILD_RPM" -eq 1 ]]; then
    chmod +x "$ROOT_DIR/scripts/build-fedora45.sh"
    exec "$ROOT_DIR/scripts/build-fedora45.sh" --rpm --install
fi

BUILD_DIR="$ROOT_DIR/build"
echo "==> Configuring Waytzar (C++20, Wayland, EGL/GLES3, XDG)..."
cmake -S "$ROOT_DIR" -B "$BUILD_DIR" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX="$PREFIX" \
    -DWAYTZAR_NATIVE_ARCH=ON

echo "==> Building Waytzar with Ninja ($(nproc) cores)..."
cmake --build "$BUILD_DIR" --parallel "$(nproc)"

echo "==> Installing Waytzar to $PREFIX..."
if [[ "$USER_INSTALL" -eq 1 ]]; then
    cmake --install "$BUILD_DIR"
else
    sudo cmake --install "$BUILD_DIR"
fi

# Seed user theme directory without overwriting customized themes
USER_THEMES_DIR="${XDG_CONFIG_HOME:-$HOME/.config}/waytzar/themes"
mkdir -p "$USER_THEMES_DIR"
for theme_file in "$ROOT_DIR"/themes/*.toml; do
    base="$(basename "$theme_file")"
    if [[ ! -f "$USER_THEMES_DIR/$base" ]]; then
        cp "$theme_file" "$USER_THEMES_DIR/$base"
    fi
done

if command -v update-desktop-database >/dev/null 2>&1; then
    if [[ "$USER_INSTALL" -eq 1 ]]; then
        update-desktop-database "$PREFIX/share/applications" 2>/dev/null || true
    else
        sudo update-desktop-database "$PREFIX/share/applications" 2>/dev/null || true
    fi
fi

hash -r 2>/dev/null || true

echo ""
echo "==> Waytzar installed cleanly to $PREFIX/bin/waytzar"
echo "    Themes directory: $USER_THEMES_DIR"
if [[ "$USER_INSTALL" -eq 1 && ":$PATH:" != *":$HOME/.local/bin:"* ]]; then
    echo "    Note: add \$HOME/.local/bin to your PATH to launch 'waytzar' directly."
fi
echo "    Launch with: waytzar"

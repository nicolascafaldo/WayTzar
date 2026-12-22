#!/usr/bin/env bash
# Automated Fedora 45 native build & RPM packaging script for Waytzar (C++20 Wayland File Manager)
# Usage:
#   ./scripts/build-fedora45.sh                 # Configure & build native binary (./build/waytzar)
#   ./scripts/build-fedora45.sh --install-deps  # Install Fedora 45 dnf5 build dependencies first
#   ./scripts/build-fedora45.sh --rpm           # Build Fedora 45 .fc45.x86_64.rpm package
#   ./scripts/build-fedora45.sh --rpm --install # Build and install the RPM via dnf5
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
VERSION="1.0.0"
INSTALL_DEPS=0
BUILD_RPM=0
INSTALL_RPM=0

for arg in "$@"; do
    case "$arg" in
        --install-deps) INSTALL_DEPS=1 ;;
        --rpm)          BUILD_RPM=1 ;;
        --install)      INSTALL_RPM=1 ;;
        -h|--help)
            sed -n '2,7p' "$0"
            exit 0
            ;;
        *)
            echo "Unknown option: $arg" >&2
            exit 1
            ;;
    esac
done

FEDORA_DEPS=(
    gcc-c++
    cmake
    ninja-build
    pkgconf-pkg-config
    wayland-devel
    wayland-protocols-devel
    wlr-protocols-devel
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
    FEDORA_DEPS+=(rpm-build rpmdevtools)
fi

if [[ "$INSTALL_DEPS" -eq 1 ]]; then
    echo "==> Installing Fedora 45 build dependencies via dnf5 (zero Qt/GTK)..."
    sudo dnf5 install -y "${FEDORA_DEPS[@]}"
fi

if [[ "$BUILD_RPM" -eq 1 ]]; then
    echo "==> Packaging Waytzar ${VERSION} RPM for Fedora 45..."
    RPM_TOP="$(mktemp -d "${TMPDIR:-/tmp}/waytzar-rpmbuild.XXXXXX")"
    trap 'rm -rf "$RPM_TOP"' EXIT

    mkdir -p "$RPM_TOP"/{BUILD,BUILDROOT,RPMS,SOURCES,SPECS,SRPMS}
    tar --exclude='./build' --exclude='./dist-fedora45' --exclude='./.git' \
        --transform "s,^\.,waytzar-${VERSION}," \
        -czf "$RPM_TOP/SOURCES/waytzar-${VERSION}.tar.gz" -C "$ROOT_DIR" .

    cp "$ROOT_DIR/packaging/fedora45/waytzar.spec" "$RPM_TOP/SPECS/waytzar.spec"

    rpmbuild -ba \
        --define "_topdir $RPM_TOP" \
        "$RPM_TOP/SPECS/waytzar.spec"

    OUT_DIR="$ROOT_DIR/dist-fedora45"
    mkdir -p "$OUT_DIR"
    cp "$RPM_TOP"/RPMS/*/*.rpm "$OUT_DIR/"
    cp "$RPM_TOP"/SRPMS/*.rpm "$OUT_DIR/"

    echo "==> Fedora 45 RPM artifacts written to: $OUT_DIR"
    ls -lh "$OUT_DIR"

    if [[ "$INSTALL_RPM" -eq 1 ]]; then
        BIN_RPM="$(find "$OUT_DIR" -maxdepth 1 -name "waytzar-${VERSION}-*.rpm" ! -name "*.src.rpm" ! -name "*debug*" | head -n 1)"
        echo "==> Installing $BIN_RPM via dnf5..."
        sudo dnf5 install -y "$BIN_RPM"
    fi
else
    echo "==> Building Waytzar native binary on Fedora 45 with CMake + Ninja..."
    cmake -S "$ROOT_DIR" -B "$ROOT_DIR/build" -G Ninja \
        -DCMAKE_BUILD_TYPE=Release \
        -DWAYTZAR_NATIVE_ARCH=ON
    cmake --build "$ROOT_DIR/build" --parallel "$(nproc)"
    echo "==> Build complete! Run with:"
    echo "    $ROOT_DIR/build/waytzar"
fi

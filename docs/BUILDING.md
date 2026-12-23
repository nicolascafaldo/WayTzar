# Building & Packaging Waytzar

Waytzar compiles cleanly with GCC or Clang (C++20) using CMake and Ninja. It has **zero Qt and zero GTK build or runtime dependencies**.

---

## 1. Quick One-Command Install (Fedora 41–45+)

Download `waytzar-fedora.zip` from the [Downloads Page](./downloads.html) or repository `docs/downloads/waytzar-fedora.zip`:

```bash
unzip waytzar-fedora.zip
cd waytzar
./install.sh
```

### What `./install.sh` Does

1. Cleanly stops running `waytzar` instances and removes any prior RPM, `/usr/local`, `/usr`, or `~/.local` installation and stale build caches.
2. Installs required Fedora development packages via `dnf5` (falling back to `dnf`).
3. Configures and builds a Release binary with CMake + Ninja (`-DWAYTZAR_NATIVE_ARCH=ON`).
4. Installs `/usr/local/bin/waytzar`, default `.toml` themes, the `.desktop` entry, and AppStream metainfo.

### Installer Flags

| Flag | Behavior |
| :--- | :--- |
| `--user` | Install to `~/.local` (`~/.local/bin/waytzar`) instead of `/usr/local` |
| `--rpm` | Build a native `.rpm` package via `rpmbuild` and install it with `dnf5` |
| `--skip-deps` | Skip installing packages with `dnf5` (useful offline or on non-Fedora distros) |
| `--purge-config` | Also delete `~/.config/waytzar` and `~/.local/share/waytzar` during purge |
| `--uninstall` | Completely remove Waytzar from the system and exit |

---

## 2. Manual Build Dependencies

### Fedora 45 / Fedora Linux

```bash
sudo dnf5 install -y \
  gcc-c++ cmake ninja-build pkgconf-pkg-config \
  wayland-devel wayland-protocols-devel wlr-protocols-devel \
  libxkbcommon-devel mesa-libEGL-devel mesa-libGLES-devel \
  freetype-devel harfbuzz-devel fontconfig-devel \
  dbus-devel libarchive-devel \
  desktop-file-utils libappstream-glib xdg-utils
```

*(Note: `wlr-protocols-devel` is optional; if absent, Waytzar builds seamlessly with core Wayland and XDG protocols.)*

### Arch Linux

```bash
sudo pacman -S --needed \
  base-devel cmake ninja pkgconf \
  wayland wayland-protocols libxkbcommon mesa \
  freetype2 harfbuzz fontconfig dbus libarchive xdg-utils
```

### Ubuntu / Debian

```bash
sudo apt install -y \
  g++ cmake ninja-build pkg-config \
  libwayland-dev wayland-protocols libxkbcommon-dev \
  libegl-dev libgles2-mesa-dev \
  libfreetype-dev libharfbuzz-dev libfontconfig-dev \
  libdbus-1-dev libarchive-dev xdg-utils
```

---

## 3. Manual CMake & Ninja Compilation

From inside `native/waytzar/`:

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel "$(nproc)"

# Run directly from build directory
./build/waytzar

# Or install system-wide
sudo cmake --install build
```

---

## 4. Building a Native Fedora 45 RPM

Waytzar ships with a validated RPM spec (`packaging/fedora45/waytzar.spec`) and helper script:

```bash
cd native/waytzar
./scripts/build-fedora45.sh --install-deps --rpm --install
```

Generated packages (`.fc45.x86_64.rpm` and `.src.rpm`) are written to `./dist-fedora45/`. The `%check` phase validates both `org.waytzar.FileManager.desktop` via `desktop-file-validate` and `org.waytzar.FileManager.metainfo.xml` via `appstream-util`.

---

## 5. Reproducible Fedora 45 RPM Build via Podman

Build Fedora 45 RPMs from any Linux host using `packaging/fedora45/Containerfile.fedora45`:

```bash
cd native/waytzar
mkdir -p dist-fedora45
podman build -f packaging/fedora45/Containerfile.fedora45 -t waytzar-fc45 .
podman run --rm -v ./dist-fedora45:/out:Z waytzar-fc45
ls -lh dist-fedora45/
```

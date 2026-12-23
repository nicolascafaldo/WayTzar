Name:           waytzar
Version:        1.0.0
Release:        1%{?dist}
Summary:        Native Wayland/wlroots C++20 file manager (zero Qt/GTK)

License:        Apache-2.0
URL:            https://github.com/waytzar-fm/waytzar
Source0:        %{name}-%{version}.tar.gz

# Fedora 45 native build toolchain & pure Wayland/EGL/XDG stack (no Qt/GTK)
BuildRequires:  cmake >= 3.24
BuildRequires:  ninja-build
BuildRequires:  gcc-c++
BuildRequires:  pkgconfig
BuildRequires:  wayland-devel
BuildRequires:  wayland-protocols-devel >= 1.32
BuildRequires:  wlr-protocols-devel
BuildRequires:  pkgconfig(wayland-client)
BuildRequires:  pkgconfig(wayland-egl)
BuildRequires:  pkgconfig(wayland-cursor)
BuildRequires:  pkgconfig(xkbcommon)
BuildRequires:  pkgconfig(egl)
BuildRequires:  pkgconfig(glesv2)
BuildRequires:  pkgconfig(freetype2)
BuildRequires:  pkgconfig(harfbuzz)
BuildRequires:  pkgconfig(fontconfig)
BuildRequires:  pkgconfig(dbus-1)
BuildRequires:  pkgconfig(libarchive)
BuildRequires:  desktop-file-utils
BuildRequires:  libappstream-glib

Requires:       xdg-utils
Requires:       mesa-libEGL
Requires:       mesa-libGLES

%description
Waytzar is a high-performance Linux GUI file manager written in modern C++20
directly against native Wayland and wlroots protocols, OpenGL ES 3.0 / EGL,
FreeType2 + HarfBuzz text shaping, and freedesktop.org XDG specifications,
with strictly zero Qt or GTK toolkit dependencies.

%prep
%autosetup -n %{name}-%{version}

%build
%cmake -GNinja \
    -DCMAKE_BUILD_TYPE=RelWithDebInfo \
    -DWAYTZAR_NATIVE_ARCH=OFF
%cmake_build

%install
%cmake_install

%check
desktop-file-validate %{buildroot}%{_datadir}/applications/org.waytzar.FileManager.desktop
appstream-util validate-relax --nonet %{buildroot}%{_datadir}/metainfo/org.waytzar.FileManager.metainfo.xml

%files
%license LICENSE
%doc README.md
%{_bindir}/waytzar
%{_datadir}/waytzar/
%{_datadir}/applications/org.waytzar.FileManager.desktop
%{_datadir}/metainfo/org.waytzar.FileManager.metainfo.xml

%changelog
* Tue Dec 22 2026 Waytzar Maintainers <maintainers@waytzar.local> - 1.0.0-1
- Initial Fedora 45 package (Wayland, wlroots, OpenGL ES 3.0, XDG, zero Qt/GTK)

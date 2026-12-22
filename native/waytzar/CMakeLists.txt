cmake_minimum_required(VERSION 3.24)
project(waytzar VERSION 1.0.0 LANGUAGES C CXX)

include(GNUInstallDirs)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(WAYTZAR_NATIVE_ARCH "Enable -march=native for local non-packaged builds" OFF)

find_package(PkgConfig REQUIRED)
find_package(Threads REQUIRED)

# Pure Wayland + GPU/Font/XDG dependencies — strictly zero Qt or GTK
pkg_check_modules(WAYLAND_CLIENT REQUIRED IMPORTED_TARGET wayland-client)
pkg_check_modules(WAYLAND_EGL    REQUIRED IMPORTED_TARGET wayland-egl)
pkg_check_modules(WAYLAND_CURSOR REQUIRED IMPORTED_TARGET wayland-cursor)
pkg_check_modules(WAYLAND_PROTO  REQUIRED wayland-protocols>=1.32)
pkg_check_modules(XKBCOMMON      REQUIRED IMPORTED_TARGET xkbcommon)
pkg_check_modules(EGL            REQUIRED IMPORTED_TARGET egl)
pkg_check_modules(GLESV2         REQUIRED IMPORTED_TARGET glesv2)
pkg_check_modules(FREETYPE       REQUIRED IMPORTED_TARGET freetype2)
pkg_check_modules(HARFBUZZ       REQUIRED IMPORTED_TARGET harfbuzz)
pkg_check_modules(FONTCONFIG     REQUIRED IMPORTED_TARGET fontconfig)
pkg_check_modules(DBUS           REQUIRED IMPORTED_TARGET dbus-1)
pkg_check_modules(LIBARCHIVE     IMPORTED_TARGET libarchive)
pkg_check_modules(WLR_PROTOCOLS  wlr-protocols)

find_program(WAYLAND_SCANNER wayland-scanner REQUIRED)
pkg_get_variable(WL_PROTOCOLS_DIR wayland-protocols pkgdatadir)

if(WLR_PROTOCOLS_FOUND)
    pkg_get_variable(WLR_PKGDATADIR wlr-protocols pkgdatadir)
    set(WLR_DEFAULT_DIR "${WLR_PKGDATADIR}/unstable")
else()
    set(WLR_DEFAULT_DIR "${CMAKE_SOURCE_DIR}/protocols/wlr")
endif()

set(WLR_PROTOCOLS_DIR "${WLR_DEFAULT_DIR}"
    CACHE PATH "Directory containing wlroots XML protocol definitions")

set(PROTO_GEN_DIR "${CMAKE_BINARY_DIR}/generated-protocols")
file(MAKE_DIRECTORY "${PROTO_GEN_DIR}")

function(add_wayland_protocol XML_PATH BASENAME)
    set(HDR "${PROTO_GEN_DIR}/${BASENAME}-client-protocol.h")
    set(SRC "${PROTO_GEN_DIR}/${BASENAME}-protocol.c")
    add_custom_command(
        OUTPUT "${HDR}" "${SRC}"
        COMMAND "${WAYLAND_SCANNER}" client-header "${XML_PATH}" "${HDR}"
        COMMAND "${WAYLAND_SCANNER}" private-code  "${XML_PATH}" "${SRC}"
        DEPENDS "${XML_PATH}"
        COMMENT "Generating Wayland protocol bindings for ${BASENAME}"
    )
    list(APPEND WAYTZAR_PROTO_SRCS "${SRC}" "${HDR}")
    set(WAYTZAR_PROTO_SRCS "${WAYTZAR_PROTO_SRCS}" PARENT_SCOPE)
endfunction()

# Core XDG & Wayland protocols (provided by Fedora wayland-protocols-devel)
add_wayland_protocol("${WL_PROTOCOLS_DIR}/stable/xdg-shell/xdg-shell.xml" "xdg-shell")
add_wayland_protocol("${WL_PROTOCOLS_DIR}/stable/viewporter/viewporter.xml" "viewporter")
add_wayland_protocol("${WL_PROTOCOLS_DIR}/staging/fractional-scale/fractional-scale-v1.xml" "fractional-scale-v1")
add_wayland_protocol("${WL_PROTOCOLS_DIR}/staging/xdg-activation/xdg-activation-v1.xml" "xdg-activation-v1")
add_wayland_protocol("${WL_PROTOCOLS_DIR}/unstable/xdg-decoration/xdg-decoration-unstable-v1.xml" "xdg-decoration-unstable-v1")
add_wayland_protocol("${WL_PROTOCOLS_DIR}/unstable/primary-selection/primary-selection-unstable-v1.xml" "primary-selection-unstable-v1")

# Standard wlroots protocols (auto-detected from Fedora wlr-protocols-devel)
if(EXISTS "${WLR_PROTOCOLS_DIR}/wlr-data-control-unstable-v1.xml")
    add_wayland_protocol("${WLR_PROTOCOLS_DIR}/wlr-data-control-unstable-v1.xml" "wlr-data-control-unstable-v1")
    add_compile_definitions(WAYTZAR_HAS_WLR_DATA_CONTROL=1)
endif()
if(EXISTS "${WLR_PROTOCOLS_DIR}/wlr-layer-shell-unstable-v1.xml")
    add_wayland_protocol("${WLR_PROTOCOLS_DIR}/wlr-layer-shell-unstable-v1.xml" "wlr-layer-shell-unstable-v1")
    add_compile_definitions(WAYTZAR_HAS_WLR_LAYER_SHELL=1)
endif()
if(EXISTS "${WLR_PROTOCOLS_DIR}/wlr-foreign-toplevel-management-unstable-v1.xml")
    add_wayland_protocol("${WLR_PROTOCOLS_DIR}/wlr-foreign-toplevel-management-unstable-v1.xml" "wlr-foreign-toplevel-management-unstable-v1")
    add_compile_definitions(WAYTZAR_HAS_WLR_FOREIGN_TOPLEVEL=1)
endif()

add_executable(waytzar
    src/main.cpp
    src/wayland/wayland_client.cpp
    src/render/renderer.cpp
    src/xdg/xdg.cpp
    src/theme/theme.cpp
    src/fs/vfs.cpp
    src/ui/ui_shell.cpp
    ${WAYTZAR_PROTO_SRCS}
)

target_include_directories(waytzar PRIVATE
    "${CMAKE_SOURCE_DIR}/include"
    "${PROTO_GEN_DIR}"
)

target_compile_options(waytzar PRIVATE
    -Wall -Wextra -Wpedantic
    $<$<AND:$<BOOL:${WAYTZAR_NATIVE_ARCH}>,$<CONFIG:Release>>:-march=native>
)

target_link_libraries(waytzar PRIVATE
    Threads::Threads
    PkgConfig::WAYLAND_CLIENT
    PkgConfig::WAYLAND_EGL
    PkgConfig::WAYLAND_CURSOR
    PkgConfig::XKBCOMMON
    PkgConfig::EGL
    PkgConfig::GLESV2
    PkgConfig::FREETYPE
    PkgConfig::HARFBUZZ
    PkgConfig::FONTCONFIG
    PkgConfig::DBUS
    $<$<BOOL:${LIBARCHIVE_FOUND}>:PkgConfig::LIBARCHIVE>
    util
)

install(TARGETS waytzar
    RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
)
install(DIRECTORY themes/
    DESTINATION "${CMAKE_INSTALL_DATADIR}/waytzar/themes"
)
install(FILES data/org.waytzar.FileManager.desktop
    DESTINATION "${CMAKE_INSTALL_DATADIR}/applications"
)
install(FILES data/org.waytzar.FileManager.metainfo.xml
    DESTINATION "${CMAKE_INSTALL_DATADIR}/metainfo"
)

# Optional CPack RPM packaging (e.g. `cpack -G RPM` on Fedora 45)
set(CPACK_PACKAGE_NAME "waytzar")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_VENDOR "Waytzar")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Native Wayland/wlroots C++20 file manager (zero Qt/GTK)")
set(CPACK_RPM_PACKAGE_LICENSE "Apache-2.0")
set(CPACK_RPM_PACKAGE_GROUP "Applications/System")
set(CPACK_RPM_PACKAGE_AUTOREQPROV ON)
include(CPack)

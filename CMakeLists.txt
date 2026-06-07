cmake_minimum_required(VERSION 3.20)
project(PinImage VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

# ---- Dependencies ----
find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets DBus)
find_package(PkgConfig REQUIRED)
pkg_check_modules(WAYLAND REQUIRED wayland-client)

# ---- Wayland protocol generation ----

# wlr-layer-shell protocol
set(PROTOCOL_XML ${CMAKE_SOURCE_DIR}/protocols/wlr-layer-shell-unstable-v1.xml)
set(PROTOCOL_CLIENT_HEADER ${CMAKE_CURRENT_BINARY_DIR}/layer-shell-client-protocol.h)
set(PROTOCOL_SOURCE ${CMAKE_CURRENT_BINARY_DIR}/layer-shell-protocol.c)

# xdg-shell protocol (required by layer-shell for xdg_popup_interface)
set(XDG_SHELL_XML /usr/share/qt6/wayland/protocols/xdg-shell/xdg-shell.xml)
set(XDG_SHELL_CLIENT_HEADER ${CMAKE_CURRENT_BINARY_DIR}/xdg-shell-client-protocol.h)
set(XDG_SHELL_SOURCE ${CMAKE_CURRENT_BINARY_DIR}/xdg-shell-protocol.c)

find_program(WAYLAND_SCANNER wayland-scanner REQUIRED)

add_custom_command(
    OUTPUT ${PROTOCOL_CLIENT_HEADER}
    COMMAND ${WAYLAND_SCANNER} client-header ${PROTOCOL_XML} ${PROTOCOL_CLIENT_HEADER}
    DEPENDS ${PROTOCOL_XML}
    COMMENT "Generating Wayland client header for wlr-layer-shell"
)

add_custom_command(
    OUTPUT ${PROTOCOL_SOURCE}
    COMMAND ${WAYLAND_SCANNER} private-code ${PROTOCOL_XML} ${PROTOCOL_SOURCE}
    DEPENDS ${PROTOCOL_XML}
    COMMENT "Generating Wayland protocol source for wlr-layer-shell"
)

add_custom_command(
    OUTPUT ${XDG_SHELL_CLIENT_HEADER}
    COMMAND ${WAYLAND_SCANNER} client-header ${XDG_SHELL_XML} ${XDG_SHELL_CLIENT_HEADER}
    DEPENDS ${XDG_SHELL_XML}
    COMMENT "Generating Wayland client header for xdg-shell"
)

add_custom_command(
    OUTPUT ${XDG_SHELL_SOURCE}
    COMMAND ${WAYLAND_SCANNER} private-code ${XDG_SHELL_XML} ${XDG_SHELL_SOURCE}
    DEPENDS ${XDG_SHELL_XML}
    COMMENT "Generating Wayland protocol source for xdg-shell"
)

# ---- Sources ----
set(SOURCES
    src/main.cpp
    src/app/application.cpp
    src/wayland/wayland_backend.cpp
    src/wayland/shm_buffer.cpp
    src/render/qt_renderer.cpp
    src/input/input_handler.cpp
    src/core/pin_window.cpp
    src/core/pin_manager.cpp
    src/daemon/signal_handler.cpp
    src/tray/tray_manager.cpp
    src/hotkeys/keyboard_grabber.cpp
    src/capture/clipboard_manager.cpp
    ${PROTOCOL_SOURCE}
    ${XDG_SHELL_SOURCE}
)

set(HEADERS
    src/app/application.h
    src/wayland/wayland_backend.h
    src/wayland/layer_shell_protocol.h
    src/wayland/shm_buffer.h
    src/render/qt_renderer.h
    src/input/input_handler.h
    src/core/pin_window.h
    src/core/pin_manager.h
    src/daemon/signal_handler.h
    src/tray/tray_manager.h
    src/hotkeys/keyboard_grabber.h
    src/capture/clipboard_manager.h
)

# ---- Executable ----
add_executable(pinimage ${SOURCES} ${HEADERS})

target_include_directories(pinimage PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_CURRENT_BINARY_DIR}
    ${WAYLAND_INCLUDE_DIRS}
)

target_link_libraries(pinimage
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::DBus
    ${WAYLAND_LIBRARIES}
)

# ---- Install ----
install(TARGETS pinimage RUNTIME DESTINATION bin)

cmake_minimum_required(VERSION 3.20)
project(PinImageTests LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Test)
find_package(PkgConfig REQUIRED)
pkg_check_modules(WAYLAND REQUIRED wayland-client)

enable_testing()

# ---- ShmBuffer tests (construction, move, destroy — no Wayland init) ----
add_executable(test_shm_buffer
    test_shm_buffer.cpp
    ../src/wayland/shm_buffer.cpp
)
target_include_directories(test_shm_buffer PRIVATE ../src)
target_link_libraries(test_shm_buffer
    Qt6::Core Qt6::Gui Qt6::Test
    ${WAYLAND_LIBRARIES}
)
add_test(NAME shm_buffer COMMAND test_shm_buffer)

# ---- InputHandler tests (state machine, edge detection) ----
add_executable(test_input_handler
    test_input_handler.cpp
    ../src/input/input_handler.cpp
)
target_include_directories(test_input_handler PRIVATE ../src)
target_link_libraries(test_input_handler
    Qt6::Core Qt6::Gui Qt6::Test
    ${WAYLAND_LIBRARIES}
)
add_test(NAME input_handler COMMAND test_input_handler)

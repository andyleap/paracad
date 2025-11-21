cmake_minimum_required(VERSION 3.21)

# vcpkg toolchain must be set before project()
if(DEFINED ENV{VCPKG_ROOT} AND NOT DEFINED CMAKE_TOOLCHAIN_FILE)
    set(CMAKE_TOOLCHAIN_FILE "$ENV{VCPKG_ROOT}/scripts/buildsystems/vcpkg.cmake"
        CACHE STRING "Vcpkg toolchain file")
endif()

project(paracad
    VERSION 1.0.0
    DESCRIPTION "Parametric CAD tool for 3D-printable parts"
    LANGUAGES CXX
)

# C++20 standard
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Export compile_commands.json for clangd
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Output directories
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)

# Find dependencies via vcpkg
find_package(glfw3 CONFIG REQUIRED)
find_package(glad CONFIG REQUIRED)
find_package(glm CONFIG REQUIRED)
find_package(imgui CONFIG REQUIRED)
find_package(Lua REQUIRED)
find_path(SOL2_INCLUDE_DIRS "sol/sol.hpp")
find_package(Catch2 3 CONFIG REQUIRED)
find_package(manifold CONFIG REQUIRED)
find_package(lib3mf CONFIG REQUIRED)
find_package(nfd CONFIG REQUIRED)

# ImGuiColorTextEdit as submodule/vendored
# We'll include it directly since it's header-only with one cpp file
set(IMGUI_COLOR_TEXT_EDIT_DIR ${CMAKE_SOURCE_DIR}/third_party/ImGuiColorTextEdit)

# Main library target (geometry, CSG, etc.)
add_library(paracad_core STATIC
    src/geom/vector3.cpp
    src/geom/vertex.cpp
    src/geom/polygon.cpp
    src/geom/plane.cpp
    src/geom/triangulate.cpp
    src/csg/csg.cpp
    src/primitives/primitives.cpp
    src/render/render.cpp
    src/export/threemf.cpp
)

target_include_directories(paracad_core
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_link_libraries(paracad_core
    PUBLIC
        glm::glm
        glad::glad
        manifold::manifold
        lib3mf::lib3mf
)

# Compiler warnings
if(MSVC)
    target_compile_options(paracad_core PRIVATE /W4 /WX-)
else()
    target_compile_options(paracad_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

# Main executable
add_executable(paracad
    src/main.cpp
    src/ui/editor.cpp
    src/ui/render_tree.cpp
    src/compile/compilation_coordinator.cpp
    src/compile/csg_cache.cpp
    src/assembly/interpreter.cpp
)

# Add ImGuiColorTextEdit source if available
if(EXISTS ${IMGUI_COLOR_TEXT_EDIT_DIR}/TextEditor.cpp)
    target_sources(paracad PRIVATE ${IMGUI_COLOR_TEXT_EDIT_DIR}/TextEditor.cpp)
    target_include_directories(paracad PRIVATE ${IMGUI_COLOR_TEXT_EDIT_DIR})
    target_include_directories(paracad_core PUBLIC ${IMGUI_COLOR_TEXT_EDIT_DIR})
endif()

# Add Lua and sol2 include directories
target_include_directories(paracad PRIVATE ${LUA_INCLUDE_DIR} ${SOL2_INCLUDE_DIRS})

target_link_libraries(paracad
    PRIVATE
        paracad_core
        glfw
        glad::glad
        imgui::imgui
        nfd::nfd
        ${LUA_LIBRARIES}
)

if(MSVC)
    target_compile_options(paracad PRIVATE /W4 /WX-)
else()
    target_compile_options(paracad PRIVATE -Wall -Wextra -Wpedantic)
endif()

# Tests
enable_testing()

add_executable(paracad_tests
    tests/test_main.cpp
    tests/test_vector3.cpp
    tests/test_triangulate.cpp
    tests/test_csg.cpp
    tests/test_primitives.cpp
)

target_link_libraries(paracad_tests
    PRIVATE
        paracad_core
        Catch2::Catch2WithMain
)

include(CTest)
include(Catch)
catch_discover_tests(paracad_tests)

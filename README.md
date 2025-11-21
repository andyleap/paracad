# ParaCAD

Parametric CAD tool for designing 3D-printable parts using Lua scripting.

## Features

- **Lua Scripting**: Define parametric 3D models with Lua scripts
- **CSG Operations**: Union, subtract, and intersect powered by the Manifold library
- **Primitives**: Box, cube, sphere, cylinder, cone, torus
- **Export**: STL and 3MF file formats
- **Live Preview**: Real-time 3D viewport with OpenGL rendering

## Prerequisites

- CMake 3.21+
- vcpkg (set `VCPKG_ROOT` environment variable)
- C++20 compatible compiler:
  - MSVC 2022+ (Windows)
  - GCC 11+ (Linux)
  - Clang 14+ / AppleClang 14+ (macOS)
- Ninja (recommended) or Visual Studio generators

## Building

### Windows (MSVC)

```powershell
# From Developer PowerShell for VS 2022
cmake --preset debug
cmake --build --preset debug
```

### Linux

```bash
cmake --preset linux-debug
cmake --build --preset linux-debug
```

### macOS

```bash
cmake --preset macos-debug
cmake --build --preset macos-debug
```

## Running

```bash
# Windows
./build/debug/bin/paracad.exe [script.paracad]

# Linux/macOS
./build/linux-debug/bin/paracad [script.paracad]
```

## Running Tests

```bash
ctest --preset debug
```

## Example Script

```lua
-- A simple box with a hole
local my_part = part({
    name = "Box with Hole",
    geometry = box(20, 20, 10):subtract(cylinder(5, 15))
})

view("Main", { part = my_part })
```

## Project Structure

```
paracad/
├── include/paracad/    # Public headers
│   ├── geom/           # Geometry types (Vector3, Polygon, etc.)
│   ├── csg/            # CSG wrapper around Manifold
│   ├── primitives/     # Mesh generators
│   ├── compile/        # CSG caching
│   ├── export/         # STL/3MF export
│   └── ui/             # ImGui UI components
├── src/                # Implementation files
├── tests/              # Catch2 tests
├── third_party/        # Git submodules (ImGuiColorTextEdit, ImGuiFileDialog)
└── examples/           # .paracad Lua scripts
```

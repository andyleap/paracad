# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Build Commands

```powershell
# Windows (from Developer PowerShell for VS 2022)
cmake --preset debug
cmake --build --preset debug
.\build\debug\bin\paracad.exe

# Linux
cmake --preset linux-debug
cmake --build --preset linux-debug

# macOS
cmake --preset macos-debug
cmake --build --preset macos-debug

# Run tests
ctest --preset debug
# or directly: .\build\debug\bin\paracad_tests.exe
```

## Architecture

ParaCAD is a parametric CAD tool for 3D-printable parts. The architecture flows as:

```
.paracad Lua Script → LuaRuntime → AssemblyFile (CSGNode tree)
    → Interpreter → Manifold CSG → MeshCache (GPU) → Renderer → ImGui Viewports
```

**Key Layers** (in `include/paracad/`):
- `geom/` - Core geometry: Vector3, Vertex, Plane, Polygon, triangulation (ear-clipping)
- `csg/` - CSG wrapper around Manifold library for boolean operations
- `primitives/` - Mesh generators: box, cube, sphere, cylinder, cone, torus
- `render/` - OpenGL 4.1: Phong shader, orbit camera, grid, axis gizmo
- `lua/` - sol2 bindings: LuaRuntime, CSGNodeWrapper, AssemblyBuilder
- `assembly/` - Schema (CSGNode tree), Interpreter, AnimationController
- `compile/` - CSGCache (LRU cache for Manifold objects), CompilationCoordinator
- `ui/` - ImGui docking: Framebuffer, Viewport, ViewportManager, GUI, Editor
- `export/` - STL and 3MF export

## Key Technical Details

- **CSG Engine**: Uses Manifold library for robust boolean operations
- **Caching**: CSGCache stores Manifold objects directly (not polygons) with LRU eviction
- **Transforms**: Applied natively via Manifold's Transform() - no polygon conversion
- **Coordinate system**: Z-up
- **Precision**: Double-precision geometry throughout (`double`, not `float`)
- **Primitives**: All centered at origin - use `:translate()` for positioning
- **Thread safety**: ViewportManager and CSGCache use mutex for thread-safe access

## Lua Scripting Patterns

```lua
-- CSG with transforms
local result = box(10, 10, 5)
    :subtract(cylinder(3, 10):translate(0, 0, -1))
    :translate(0, 0, 2.5)

-- Parts and views
local my_part = part({
    name = "My Part",
    geometry = box(10, 10, 5):subtract(cylinder(2, 10))
})

view("My View", { part = my_part })

-- Function-based animation
local myTimeline = timeline({
    duration = 4,
    stages = {
        {name = "extend", startTime = 0, endTime = 1.5, fromValue = 0, toValue = 1, easing = "ease-out"}
    }
})

local myAssembly = assembly({
    timeline = myTimeline,
    function(t)
        return { parts = { my_part:translate(0, 0, t.extend * 50) } }
    end
})

view("animated", { assembly = myAssembly })
```

## Dependencies (vcpkg)

glfw3, glad, glm, imgui (docking-experimental), sol2, lua, catch2, manifold

ImGuiColorTextEdit and ImGuiFileDialog are git submodules in `third_party/`.

#pragma once

#include <string>
#include <map>
#include <vector>
#include <optional>
#include <chrono>
#include <memory>
#include <paracad/assembly/schema.hpp>
#include <paracad/geom/polygon.hpp>

namespace paracad::compile {

/// Result from a background compilation
/// Contains either the compiled assembly + meshes, or an error
struct CompilationResult {
    /// The compiled assembly file with Lua state (success case)
    std::unique_ptr<assembly::AssemblyFile> assemblyFile;

    /// Built meshes - CPU-side polygons ready for GPU upload
    /// Key = partId, Value = triangulated polygon list
    std::map<std::string, std::vector<geom::Polygon>> partMeshes;

    /// Debug meshes - built from debug-marked CSGNodes
    /// Key = debug mesh ID (e.g., "debug_part1_0"), Value = polygon list
    std::map<std::string, std::vector<geom::Polygon>> debugMeshes;

    /// Error message (failure case)
    std::optional<std::string> errorMessage;

    /// Line number where error occurred (1-based)
    int errorLine = 1;

    /// Statistics
    int partCount = 0;
    int assemblyCount = 0;
    int timelineCount = 0;

    /// Timing information
    std::chrono::milliseconds luaCompileDuration{0};
    std::chrono::milliseconds csgBuildDuration{0};

    /// Check if compilation succeeded
    bool isSuccess() const { return !errorMessage.has_value(); }

    /// Get total compilation time
    std::chrono::milliseconds totalDuration() const {
        return luaCompileDuration + csgBuildDuration;
    }
};

} // namespace paracad::compile

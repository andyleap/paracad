#pragma once

#include <string>
#include <vector>
#include <functional>

namespace paracad::export_common {

/// Progress callback for export operations
/// @param progress Value from 0.0 to 1.0
/// @param currentPart Name of the part currently being exported
using ExportProgressCallback = std::function<void(float progress, const std::string& currentPart)>;

/// Result of exporting multiple parts
struct ExportPartsResult {
    int exportedCount = 0;
    int skippedCount = 0;
    std::vector<std::string> errors;
    std::vector<std::string> exportedFiles;
    bool cancelled = false;
};

} // namespace paracad::export_common

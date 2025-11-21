#pragma once

#include <paracad/csg/csg.hpp>
#include <paracad/geom/geom.hpp>
#include <paracad/assembly/schema.hpp>
#include <paracad/assembly/interpreter.hpp>
#include <paracad/export/common.hpp>
#include <string>
#include <vector>
#include <functional>
#include <atomic>
#include <map>

// Forward declare lib3mf types
namespace Lib3MF {
    class CWrapper;
}

namespace paracad::export_3mf {

// Use common types
using ExportPartsResult = export_common::ExportPartsResult;
using ExportProgressCallback = export_common::ExportProgressCallback;

/// Export CSG to 3MF file
/// Returns empty string on success, error message on failure
std::string to3MF(const csg::CSG& csg, const std::string& filename, const std::string& partName = "Part");

/// Export multiple CSG objects to a single 3MF file with multiple meshes
/// @param meshes Map of part name to CSG object
/// @param filename Output filename
/// @return Empty string on success, error message on failure
std::string to3MFMultiple(const std::map<std::string, csg::CSG>& meshes, const std::string& filename);

/// Export all explicitly-named parts as a single 3MF file with multiple meshes
/// Parts with auto-generated names (name == partID) are skipped
/// @param asmFile The assembly file containing parts
/// @param filename Output 3MF file path
/// @param progressCallback Optional callback for progress updates
/// @param cancelFlag Optional atomic flag to request cancellation
/// @return Result with counts and any errors
ExportPartsResult exportPartsTo3MF(
    const assembly::AssemblyFile& asmFile,
    const std::string& filename,
    ExportProgressCallback progressCallback = nullptr,
    std::atomic<bool>* cancelFlag = nullptr);

} // namespace paracad::export_3mf

#pragma once

#include <paracad/csg/csg.hpp>
#include <paracad/geom/geom.hpp>
#include <paracad/assembly/schema.hpp>
#include <paracad/assembly/interpreter.hpp>
#include <paracad/export/common.hpp>
#include <string>
#include <fstream>
#include <cstdint>
#include <cstring>
#include <iomanip>
#include <sstream>
#include <vector>
#include <functional>
#include <atomic>

namespace paracad::export_stl {

// Use common types
using ExportPartsResult = export_common::ExportPartsResult;
using ExportProgressCallback = export_common::ExportProgressCallback;

/// Sanitize a string for use as a filename (cross-platform safe)
/// Replaces characters invalid on Windows, macOS, or Linux with '_'
inline std::string sanitizeFilename(const std::string& name) {
    std::string result = name;
    // Invalid on Windows: \ / : * ? " < > |
    // Invalid on macOS/Linux: / and null
    // Also avoid leading/trailing spaces and dots
    const std::string invalid = "\\/:*?\"<>|";
    for (char& c : result) {
        if (invalid.find(c) != std::string::npos || c < 32) {
            c = '_';
        }
    }
    // Trim leading/trailing spaces and dots (Windows issue)
    while (!result.empty() && (result.front() == ' ' || result.front() == '.')) {
        result.erase(0, 1);
    }
    while (!result.empty() && (result.back() == ' ' || result.back() == '.')) {
        result.pop_back();
    }
    // If empty after sanitization, use fallback
    if (result.empty()) {
        result = "unnamed_part";
    }
    return result;
}

/// Export CSG to binary STL file
/// Returns empty string on success, error message on failure
inline std::string toSTL(const csg::CSG& csg, const std::string& filename) {
    std::ofstream file(filename, std::ios::binary);
    if (!file) {
        return "Failed to create file: " + filename;
    }

    const auto& polygons = csg.polygons();

    // Count triangles
    uint32_t triangleCount = 0;
    for (const auto& poly : polygons) {
        if (poly.vertices.size() == 3) {
            triangleCount++;
        } else if (poly.vertices.size() > 3) {
            // Fan triangulation for non-triangular polygons
            triangleCount += static_cast<uint32_t>(poly.vertices.size() - 2);
        }
    }

    // Write 80-byte header
    char header[80] = {};
#ifdef _MSC_VER
    strncpy_s(header, sizeof(header), "ParaCAD STL Export", 79);
#else
    std::strncpy(header, "ParaCAD STL Export", 79);
#endif
    file.write(header, 80);

    // Write triangle count (uint32, little-endian)
    file.write(reinterpret_cast<const char*>(&triangleCount), sizeof(uint32_t));

    // Helper to write a float32
    auto writeFloat = [&file](double value) {
        float f = static_cast<float>(value);
        file.write(reinterpret_cast<const char*>(&f), sizeof(float));
    };

    // Helper to write a triangle with winding correction
    // expectedNormal is the authoritative normal from polygon.plane after CSG operations
    auto writeTriangle = [&](const geom::Vertex& v0, const geom::Vertex& v1,
                             const geom::Vertex& v2, const geom::Vector3& expectedNormal) {
        // Calculate face normal from vertices using right-hand rule
        geom::Vector3 edge1 = v1.pos - v0.pos;
        geom::Vector3 edge2 = v2.pos - v0.pos;
        geom::Vector3 computedNormal = edge1.cross(edge2);

        // Check if winding matches expected normal direction
        // If not, swap v1 and v2 to correct the winding order
        const geom::Vertex* pv0 = &v0;
        const geom::Vertex* pv1 = &v1;
        const geom::Vertex* pv2 = &v2;

        if (computedNormal.dot(expectedNormal) < 0) {
            // Winding is reversed - swap v1 and v2
            std::swap(pv1, pv2);
            // Recompute normal with corrected winding
            edge1 = pv1->pos - pv0->pos;
            edge2 = pv2->pos - pv0->pos;
            computedNormal = edge1.cross(edge2);
        }

        geom::Vector3 normal = computedNormal.normalize();

        // Write normal vector
        writeFloat(normal.x);
        writeFloat(normal.y);
        writeFloat(normal.z);

        // Write vertices
        writeFloat(pv0->pos.x);
        writeFloat(pv0->pos.y);
        writeFloat(pv0->pos.z);

        writeFloat(pv1->pos.x);
        writeFloat(pv1->pos.y);
        writeFloat(pv1->pos.z);

        writeFloat(pv2->pos.x);
        writeFloat(pv2->pos.y);
        writeFloat(pv2->pos.z);

        // Write attribute byte count (uint16) - typically 0
        uint16_t attrByteCount = 0;
        file.write(reinterpret_cast<const char*>(&attrByteCount), sizeof(uint16_t));
    };

    // Write each triangle
    for (const auto& poly : polygons) {
        if (poly.vertices.size() < 3) {
            continue;
        }

        if (poly.vertices.size() == 3) {
            writeTriangle(poly.vertices[0], poly.vertices[1], poly.vertices[2],
                          poly.plane.normal);
        } else {
            // Fan triangulation - all triangles share the polygon's plane normal
            for (size_t i = 1; i < poly.vertices.size() - 1; i++) {
                writeTriangle(poly.vertices[0], poly.vertices[i], poly.vertices[i + 1],
                              poly.plane.normal);
            }
        }
    }

    if (!file) {
        return "Failed to write STL data";
    }

    return ""; // Success
}

/// Export CSG to ASCII STL file
/// Returns empty string on success, error message on failure
inline std::string toSTLASCII(const csg::CSG& csg, const std::string& filename) {
    std::ofstream file(filename);
    if (!file) {
        return "Failed to create file: " + filename;
    }

    const auto& polygons = csg.polygons();

    // Write header
    file << "solid ParaCAD\n";

    // Helper to write a triangle with winding correction
    // expectedNormal is the authoritative normal from polygon.plane after CSG operations
    auto writeTriangle = [&](const geom::Vertex& v0, const geom::Vertex& v1,
                             const geom::Vertex& v2, const geom::Vector3& expectedNormal) {
        // Calculate face normal from vertices using right-hand rule
        geom::Vector3 edge1 = v1.pos - v0.pos;
        geom::Vector3 edge2 = v2.pos - v0.pos;
        geom::Vector3 computedNormal = edge1.cross(edge2);

        // Check if winding matches expected normal direction
        // If not, swap v1 and v2 to correct the winding order
        const geom::Vertex* pv0 = &v0;
        const geom::Vertex* pv1 = &v1;
        const geom::Vertex* pv2 = &v2;

        if (computedNormal.dot(expectedNormal) < 0) {
            // Winding is reversed - swap v1 and v2
            std::swap(pv1, pv2);
            // Recompute normal with corrected winding
            edge1 = pv1->pos - pv0->pos;
            edge2 = pv2->pos - pv0->pos;
            computedNormal = edge1.cross(edge2);
        }

        geom::Vector3 normal = computedNormal.normalize();

        file << std::scientific << std::setprecision(6);
        file << "  facet normal " << normal.x << " " << normal.y << " " << normal.z << "\n";
        file << "    outer loop\n";
        file << "      vertex " << pv0->pos.x << " " << pv0->pos.y << " " << pv0->pos.z << "\n";
        file << "      vertex " << pv1->pos.x << " " << pv1->pos.y << " " << pv1->pos.z << "\n";
        file << "      vertex " << pv2->pos.x << " " << pv2->pos.y << " " << pv2->pos.z << "\n";
        file << "    endloop\n";
        file << "  endfacet\n";
    };

    // Write each triangle
    for (const auto& poly : polygons) {
        if (poly.vertices.size() < 3) {
            continue;
        }

        if (poly.vertices.size() == 3) {
            writeTriangle(poly.vertices[0], poly.vertices[1], poly.vertices[2],
                          poly.plane.normal);
        } else {
            // Fan triangulation - all triangles share the polygon's plane normal
            for (size_t i = 1; i < poly.vertices.size() - 1; i++) {
                writeTriangle(poly.vertices[0], poly.vertices[i], poly.vertices[i + 1],
                              poly.plane.normal);
            }
        }
    }

    // Write footer
    file << "endsolid ParaCAD\n";

    if (!file) {
        return "Failed to write STL data";
    }

    return ""; // Success
}

/// Export all explicitly-named parts as separate STL files
/// Parts with auto-generated names (name == partID) are skipped
/// @param asmFile The assembly file containing parts
/// @param outputDir Directory to write STL files to
/// @param progressCallback Optional callback for progress updates
/// @param cancelFlag Optional atomic flag to request cancellation
/// @return Result with counts and any errors
inline ExportPartsResult exportPartsToFolder(
    const assembly::AssemblyFile& asmFile,
    const std::string& outputDir,
    ExportProgressCallback progressCallback = nullptr,
    std::atomic<bool>* cancelFlag = nullptr)
{
    ExportPartsResult result;

    // First pass: count how many parts we'll actually export
    std::vector<std::pair<std::string, std::shared_ptr<assembly::Part>>> partsToExport;
    for (const auto& [partId, partPtr] : asmFile.parts) {
        if (!partPtr) continue;
        // Skip parts where name was auto-generated (name equals the part ID)
        if (partPtr->name != partId) {
            partsToExport.emplace_back(partId, partPtr);
        } else {
            result.skippedCount++;
        }
    }

    if (partsToExport.empty()) {
        if (progressCallback) {
            progressCallback(1.0f, "");
        }
        return result;
    }

    // Count total CSG nodes across all parts for granular progress
    size_t totalNodesAllParts = 0;
    for (const auto& [partId, partPtr] : partsToExport) {
        if (partPtr->geometry.type == "csg" && partPtr->geometry.tree) {
            totalNodesAllParts += assembly::Interpreter::countCSGNodes(*partPtr->geometry.tree);
        }
    }

    // Export each part
    size_t nodesProcessedTotal = 0;
    size_t processedCount = 0;
    for (const auto& [partId, partPtr] : partsToExport) {
        // Check for cancellation
        if (cancelFlag && cancelFlag->load()) {
            result.cancelled = true;
            break;
        }

        const assembly::Part& part = *partPtr;

        // Count nodes in this part for progress tracking
        size_t nodesInThisPart = 0;
        if (part.geometry.type == "csg" && part.geometry.tree) {
            nodesInThisPart = assembly::Interpreter::countCSGNodes(*part.geometry.tree);
        }

        // Create CSG progress callback that updates the export progress
        size_t nodesAtPartStart = nodesProcessedTotal;
        auto csgProgressCallback = [&progressCallback, cancelFlag, &part, nodesAtPartStart, totalNodesAllParts]
            (size_t nodesProcessed, size_t /*totalNodes*/, const std::string& currentNode) -> bool
        {
            if (cancelFlag && cancelFlag->load()) {
                return false;
            }

            if (progressCallback && totalNodesAllParts > 0) {
                size_t globalNodesProcessed = nodesAtPartStart + nodesProcessed;
                float nodeProgress = static_cast<float>(globalNodesProcessed) / static_cast<float>(totalNodesAllParts);
                progressCallback(nodeProgress, part.name + ": " + currentNode);
            }

            return true;
        };

        // Build the CSG mesh for this part with progress tracking
        csg::CSG partCSG = assembly::Interpreter::buildPart(part, csgProgressCallback);

        // Check for cancellation after build
        if (cancelFlag && cancelFlag->load()) {
            result.cancelled = true;
            break;
        }

        if (partCSG.polygons().empty()) {
            result.errors.push_back("Part '" + part.name + "' has no geometry");
            nodesProcessedTotal += nodesInThisPart;
            processedCount++;
            continue;
        }

        // Sanitize the part name for use as a filename
        std::string sanitizedName = sanitizeFilename(part.name);

        // Construct full file path
        // Use forward slash which works on all platforms, or native separator
#ifdef _WIN32
        std::string filePath = outputDir + "\\" + sanitizedName + ".stl";
#else
        std::string filePath = outputDir + "/" + sanitizedName + ".stl";
#endif

        // Export to STL
        std::string error = toSTL(partCSG, filePath);
        if (error.empty()) {
            result.exportedCount++;
            result.exportedFiles.push_back(filePath);
        } else {
            result.errors.push_back("Failed to export '" + part.name + "': " + error);
        }

        nodesProcessedTotal += nodesInThisPart;
        processedCount++;
    }

    // Final progress update
    if (progressCallback && !result.cancelled) {
        progressCallback(1.0f, "");
    }

    return result;
}

} // namespace paracad::export_stl

#include <paracad/export/threemf.hpp>
#include <Bindings/Cpp/lib3mf_implicit.hpp>
#include <manifold/manifold.h>

namespace paracad::export_3mf {

namespace {

/// Sanitize a string for use as a filename (cross-platform safe)
std::string sanitizeFilename(const std::string& name) {
    std::string result = name;
    const std::string invalid = "\\/:*?\"<>|";
    for (char& c : result) {
        if (invalid.find(c) != std::string::npos || c < 32) {
            c = '_';
        }
    }
    while (!result.empty() && (result.front() == ' ' || result.front() == '.')) {
        result.erase(0, 1);
    }
    while (!result.empty() && (result.back() == ' ' || result.back() == '.')) {
        result.pop_back();
    }
    if (result.empty()) {
        result = "unnamed_part";
    }
    return result;
}

/// Add a CSG mesh to a lib3mf model and return the mesh object
/// Extracts mesh directly from Manifold to preserve shared vertex indices
Lib3MF::PMeshObject addMeshToModel(Lib3MF::PModel& model, const csg::CSG& csg, const std::string& name) {
    auto meshObject = model->AddMeshObject();
    meshObject->SetName(name);

    const auto& manifold = csg.manifold();
    if (manifold.IsEmpty()) {
        return meshObject;
    }

    // Get mesh directly from Manifold - this preserves shared vertex indices
    manifold::MeshGL64 mesh = manifold.GetMeshGL64();

    size_t numVert = mesh.NumVert();
    size_t numTri = mesh.NumTri();

    if (numTri == 0) {
        return meshObject;
    }

    // Add vertices - extract x,y,z from vertProperties (first 3 of numProp values per vertex)
    for (size_t v = 0; v < numVert; ++v) {
        size_t offset = v * mesh.numProp;
        Lib3MF::sPosition pos;
        pos.m_Coordinates[0] = static_cast<float>(mesh.vertProperties[offset + 0]);
        pos.m_Coordinates[1] = static_cast<float>(mesh.vertProperties[offset + 1]);
        pos.m_Coordinates[2] = static_cast<float>(mesh.vertProperties[offset + 2]);
        meshObject->AddVertex(pos);
    }

    // Add triangles using the shared vertex indices from Manifold
    for (size_t t = 0; t < numTri; ++t) {
        Lib3MF::sTriangle tri;
        tri.m_Indices[0] = static_cast<Lib3MF_uint32>(mesh.triVerts[t * 3 + 0]);
        tri.m_Indices[1] = static_cast<Lib3MF_uint32>(mesh.triVerts[t * 3 + 1]);
        tri.m_Indices[2] = static_cast<Lib3MF_uint32>(mesh.triVerts[t * 3 + 2]);
        meshObject->AddTriangle(tri);
    }

    return meshObject;
}

} // anonymous namespace

std::string to3MF(const csg::CSG& csg, const std::string& filename, const std::string& partName) {
    try {
        auto wrapper = Lib3MF::CWrapper::loadLibrary();
        auto model = wrapper->CreateModel();
        model->SetUnit(Lib3MF::eModelUnit::MilliMeter);

        auto meshObject = addMeshToModel(model, csg, partName);

        // Add the mesh as a build item (required for the object to appear in the output)
        model->AddBuildItem(meshObject.get(), wrapper->GetIdentityTransform());

        // Write to file
        auto writer = model->QueryWriter("3mf");
        writer->WriteToFile(filename);

        return ""; // Success
    } catch (const std::exception& e) {
        return std::string("3MF export failed: ") + e.what();
    }
}

std::string to3MFMultiple(const std::map<std::string, csg::CSG>& meshes, const std::string& filename) {
    try {
        auto wrapper = Lib3MF::CWrapper::loadLibrary();
        auto model = wrapper->CreateModel();
        model->SetUnit(Lib3MF::eModelUnit::MilliMeter);

        for (const auto& [name, csg] : meshes) {
            auto meshObject = addMeshToModel(model, csg, name);
            model->AddBuildItem(meshObject.get(), wrapper->GetIdentityTransform());
        }

        auto writer = model->QueryWriter("3mf");
        writer->WriteToFile(filename);

        return ""; // Success
    } catch (const std::exception& e) {
        return std::string("3MF export failed: ") + e.what();
    }
}

ExportPartsResult exportPartsTo3MF(
    const assembly::AssemblyFile& asmFile,
    const std::string& filename,
    ExportProgressCallback progressCallback,
    std::atomic<bool>* cancelFlag)
{
    ExportPartsResult result;

    try {
        auto wrapper = Lib3MF::CWrapper::loadLibrary();
        auto model = wrapper->CreateModel();
        model->SetUnit(Lib3MF::eModelUnit::MilliMeter);

        // First pass: identify parts to export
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

        // Count total CSG nodes for progress tracking
        size_t totalNodesAllParts = 0;
        for (const auto& [partId, partPtr] : partsToExport) {
            if (partPtr->geometry.type == "csg" && partPtr->geometry.tree) {
                totalNodesAllParts += assembly::Interpreter::countCSGNodes(*partPtr->geometry.tree);
            }
        }

        // Export each part
        size_t nodesProcessedTotal = 0;
        for (const auto& [partId, partPtr] : partsToExport) {
            if (cancelFlag && cancelFlag->load()) {
                result.cancelled = true;
                break;
            }

            const assembly::Part& part = *partPtr;

            // Count nodes in this part
            size_t nodesInThisPart = 0;
            if (part.geometry.type == "csg" && part.geometry.tree) {
                nodesInThisPart = assembly::Interpreter::countCSGNodes(*part.geometry.tree);
            }

            // Create progress callback
            size_t nodesAtPartStart = nodesProcessedTotal;
            auto csgProgressCallback = [&progressCallback, cancelFlag, &part, nodesAtPartStart, totalNodesAllParts]
                (size_t nodesProcessed, size_t, const std::string& currentNode) -> bool
            {
                if (cancelFlag && cancelFlag->load()) {
                    return false;
                }

                if (progressCallback && totalNodesAllParts > 0) {
                    size_t globalNodesProcessed = nodesAtPartStart + nodesProcessed;
                    float nodeProgress = static_cast<float>(globalNodesProcessed) / static_cast<float>(totalNodesAllParts);
                    progressCallback(nodeProgress * 0.9f, part.name + ": " + currentNode);
                }

                return true;
            };

            // Build CSG mesh
            csg::CSG partCSG = assembly::Interpreter::buildPart(part, csgProgressCallback);

            if (cancelFlag && cancelFlag->load()) {
                result.cancelled = true;
                break;
            }

            if (partCSG.empty()) {
                result.errors.push_back("Part '" + part.name + "' has no geometry");
                nodesProcessedTotal += nodesInThisPart;
                continue;
            }

            // Add mesh to model
            auto meshObject = addMeshToModel(model, partCSG, part.name);
            model->AddBuildItem(meshObject.get(), wrapper->GetIdentityTransform());
            result.exportedCount++;

            nodesProcessedTotal += nodesInThisPart;
        }

        if (!result.cancelled && result.exportedCount > 0) {
            // Write 3MF file
            if (progressCallback) {
                progressCallback(0.95f, "Writing 3MF file...");
            }

            auto writer = model->QueryWriter("3mf");
            writer->WriteToFile(filename);
            result.exportedFiles.push_back(filename);
        }

        if (progressCallback && !result.cancelled) {
            progressCallback(1.0f, "");
        }

    } catch (const std::exception& e) {
        result.errors.push_back(std::string("3MF export failed: ") + e.what());
    }

    return result;
}

} // namespace paracad::export_3mf

#pragma once

#include <string>
#include <vector>
#include <map>
#include <memory>
#include <array>
#include <functional>
#include <glm/glm.hpp>

// Forward declarations
namespace paracad::assembly {
    struct CSGNode;
    struct AssemblyFile;
}

namespace paracad::render {
    class MeshCache;
}

namespace paracad::ui {

/// Type of node in the render tree
enum class RenderTreeNodeType {
    Part,       // Top-level part
    Operation,  // union, subtract, intersect, inverse
    Primitive   // box, sphere, cylinder, etc.
};

/// A node in the render tree (UI representation)
struct RenderTreeNode {
    std::string id;              // Unique ID (tree_partId_path)
    std::string displayName;     // Human-readable name for UI
    RenderTreeNodeType type;
    std::string partId;          // Parent part ID (for mesh lookup)
    std::string operationOrPrimitive; // "union", "box", etc.

    // Tree structure
    std::vector<std::shared_ptr<RenderTreeNode>> children;
    RenderTreeNode* parent = nullptr;  // Non-owning back-pointer

    // Transform for rendering the intermediate mesh
    // This is the parent's accumulated transform (NOT including this node's transform)
    // because buildCSG already bakes the node's own transform into the mesh vertices
    glm::mat4 parentAccumulatedTransform = glm::mat4(1.0f);

    // Pointer back to the CSGNode for mesh building (non-owning)
    const assembly::CSGNode* csgNode = nullptr;
};

/// State for the render tree panel
struct RenderTreeState {
    // The built tree (rebuilt on each compilation)
    std::vector<std::shared_ptr<RenderTreeNode>> rootNodes;  // One per part

    // Currently selected node ID (empty = none)
    std::string selectedNodeId;

    // Cached intermediate meshes (built on-demand)
    // Key = node ID, Value = mesh ID in MeshCache
    std::map<std::string, std::string> intermediateMeshIds;

    // Clear all state (call on recompilation)
    void clear() {
        rootNodes.clear();
        // Don't clear selectedNodeId - we want to preserve it across recompiles
        intermediateMeshIds.clear();
    }

    // Clear cached meshes from mesh cache
    void clearCachedMeshes(render::MeshCache& meshCache);
};

/// Build render tree from an assembly file
/// @param state The render tree state to populate
/// @param asmFile The assembly file containing parts
void buildRenderTree(
    RenderTreeState& state,
    const assembly::AssemblyFile& asmFile);

/// Find a node by ID in the tree
/// @param state The render tree state
/// @param nodeId The node ID to find
/// @return Pointer to the node, or nullptr if not found
RenderTreeNode* findNodeById(RenderTreeState& state, const std::string& nodeId);

/// Find all nodes that have a source location matching the given line
/// @param state The render tree state
/// @param line The 1-based line number to search for
/// @return Vector of pointers to matching nodes
std::vector<RenderTreeNode*> findNodesByLine(RenderTreeState& state, int line);

/// Format source location for display (e.g., "line 5: box")
/// @param node The render tree node
/// @return Formatted string, or empty if no source location
std::string formatSourceLocation(const RenderTreeNode* node);

/// Build intermediate mesh for a selected node (on-demand)
/// @param state The render tree state
/// @param nodeId The selected node ID
/// @param meshCache The mesh cache to store result in
/// @return The mesh ID in the cache, or empty string on failure
std::string buildIntermediateMesh(
    RenderTreeState& state,
    const std::string& nodeId,
    render::MeshCache& meshCache);

} // namespace paracad::ui

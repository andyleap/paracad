#include <paracad/ui/render_tree.hpp>
#include <paracad/assembly/schema.hpp>
#include <paracad/assembly/interpreter.hpp>
#include <paracad/render/scene_object.hpp>

namespace paracad::ui {

namespace {

/// Get display name for an operation type
std::string getOperationDisplayName(const std::string& op) {
    if (op == "union") return "Union";
    if (op == "subtract") return "Subtract";
    if (op == "intersect") return "Intersect";
    if (op == "inverse") return "Inverse";
    return op;
}

/// Get display name for a primitive type
std::string getPrimitiveDisplayName(const std::string& prim) {
    if (prim == "box") return "Box";
    if (prim == "cube") return "Cube";
    if (prim == "sphere") return "Sphere";
    if (prim == "cylinder") return "Cylinder";
    if (prim == "cone") return "Cone";
    if (prim == "torus") return "Torus";
    return prim;
}

/// Check if a CSGNode represents a trivial operation (just transform, no boolean)
bool isTrivialNode(const assembly::CSGNode& node) {
    // A node is trivial if it's just a primitive with no operations
    // We want to skip transform-only wrappers and show the actual operations
    return node.operation.empty() && !node.primitive.empty();
}

/// Recursively build render tree from CSGNode
/// @param node The CSG node to build from
/// @param partId The parent part ID
/// @param path Path to this node (for unique ID generation)
/// @param parentTransform Accumulated transform from ancestors (NOT including this node's transform)
/// @return The built render tree node, or nullptr if node should be skipped
std::shared_ptr<RenderTreeNode> buildNodeFromCSG(
    const assembly::CSGNode& node,
    const std::string& partId,
    const std::string& path,
    const glm::mat4& parentTransform)
{
    // Calculate transform AFTER this node (for children)
    // This is the accumulated transform including this node's transform
    glm::mat4 transformAfterThisNode = parentTransform;
    if (node.transform) {
        transformAfterThisNode = parentTransform * assembly::Interpreter::transformToMat4f(*node.transform);
    }

    // Handle primitives - always create a node
    if (!node.primitive.empty()) {
        auto treeNode = std::make_shared<RenderTreeNode>();
        treeNode->id = "tree_" + partId + "_" + path;
        treeNode->displayName = getPrimitiveDisplayName(node.primitive);
        treeNode->type = RenderTreeNodeType::Primitive;
        treeNode->partId = partId;
        treeNode->operationOrPrimitive = node.primitive;
        // Store the PARENT's transform (before this node)
        // because buildCSG will bake this node's transform into the mesh
        treeNode->parentAccumulatedTransform = parentTransform;
        treeNode->csgNode = &node;
        return treeNode;
    }

    // Handle operations
    if (!node.operation.empty()) {
        auto treeNode = std::make_shared<RenderTreeNode>();
        treeNode->id = "tree_" + partId + "_" + path;
        treeNode->displayName = getOperationDisplayName(node.operation);
        treeNode->type = RenderTreeNodeType::Operation;
        treeNode->partId = partId;
        treeNode->operationOrPrimitive = node.operation;
        // Store the PARENT's transform (before this node)
        treeNode->parentAccumulatedTransform = parentTransform;
        treeNode->csgNode = &node;

        // Build children - pass the transform AFTER this node
        int childIndex = 0;
        if (node.left) {
            auto leftChild = buildNodeFromCSG(*node.left, partId, path + "_" + std::to_string(childIndex++), transformAfterThisNode);
            if (leftChild) {
                leftChild->parent = treeNode.get();
                treeNode->children.push_back(leftChild);
            }
        }
        if (node.right) {
            auto rightChild = buildNodeFromCSG(*node.right, partId, path + "_" + std::to_string(childIndex++), transformAfterThisNode);
            if (rightChild) {
                rightChild->parent = treeNode.get();
                treeNode->children.push_back(rightChild);
            }
        }
        if (node.child) {
            auto childNode = buildNodeFromCSG(*node.child, partId, path + "_" + std::to_string(childIndex++), transformAfterThisNode);
            if (childNode) {
                childNode->parent = treeNode.get();
                treeNode->children.push_back(childNode);
            }
        }

        return treeNode;
    }

    return nullptr;
}

/// Find node by ID recursively
RenderTreeNode* findNodeRecursive(RenderTreeNode* node, const std::string& nodeId) {
    if (node->id == nodeId) {
        return node;
    }
    for (auto& child : node->children) {
        RenderTreeNode* found = findNodeRecursive(child.get(), nodeId);
        if (found) {
            return found;
        }
    }
    return nullptr;
}

} // anonymous namespace

void RenderTreeState::clearCachedMeshes(render::MeshCache& /*meshCache*/) {
    // Note: MeshCache doesn't have a remove() method, so we just track IDs
    // The intermediate meshes will be cleared when the cache is cleared on recompile
    intermediateMeshIds.clear();
}

void buildRenderTree(
    RenderTreeState& state,
    const assembly::AssemblyFile& asmFile)
{
    // Clear existing tree (but preserve selectedNodeId)
    std::string previousSelection = state.selectedNodeId;
    state.rootNodes.clear();
    state.intermediateMeshIds.clear();

    // Build tree for each part
    for (const auto& [partId, part] : asmFile.parts) {
        if (part->geometry.type != "csg" || !part->geometry.tree) {
            continue;
        }

        // Create part-level node
        auto partNode = std::make_shared<RenderTreeNode>();
        partNode->id = "tree_" + partId;
        partNode->displayName = part->name.empty() ? partId : part->name;
        partNode->type = RenderTreeNodeType::Part;
        partNode->partId = partId;
        partNode->parentAccumulatedTransform = glm::mat4(1.0f);
        partNode->csgNode = part->geometry.tree.get();

        // Build CSG tree under part
        auto csgRoot = buildNodeFromCSG(*part->geometry.tree, partId, "0", glm::mat4(1.0f));
        if (csgRoot) {
            csgRoot->parent = partNode.get();
            partNode->children.push_back(csgRoot);
        }

        state.rootNodes.push_back(partNode);
    }

    // Restore previous selection if node still exists
    if (!previousSelection.empty()) {
        RenderTreeNode* found = findNodeById(state, previousSelection);
        if (found) {
            state.selectedNodeId = previousSelection;
        } else {
            state.selectedNodeId.clear();
        }
    }
}

RenderTreeNode* findNodeById(RenderTreeState& state, const std::string& nodeId) {
    for (auto& root : state.rootNodes) {
        RenderTreeNode* found = findNodeRecursive(root.get(), nodeId);
        if (found) {
            return found;
        }
    }
    return nullptr;
}

namespace {

/// Check if a node's source location matches a line number
/// Checks ANY frame in the source stack (definition site or call sites)
bool nodeMatchesLine(const RenderTreeNode* node, int line) {
    if (!node || !node->csgNode || node->csgNode->sourceStack.empty()) return false;
    for (const auto& loc : node->csgNode->sourceStack) {
        if (loc.line == line) {
            return true;
        }
    }
    return false;
}

/// Recursively find all nodes matching a line
/// When a node matches, we add it to results but DON'T descend into its children.
/// This ensures that selecting a call site (e.g., line 13 where round() is called)
/// highlights only the outermost result, not all internal primitives.
/// Each branch of the tree is walked independently until it hits a match.
void findNodesByLineRecursive(RenderTreeNode* node, int line, std::vector<RenderTreeNode*>& results) {
    if (!node) return;

    if (nodeMatchesLine(node, line)) {
        // Found a match - add it and stop descending this branch
        results.push_back(node);
        return;
    }

    // No match at this node - continue searching children
    for (auto& child : node->children) {
        findNodesByLineRecursive(child.get(), line, results);
    }
}

} // anonymous namespace

std::vector<RenderTreeNode*> findNodesByLine(RenderTreeState& state, int line) {
    std::vector<RenderTreeNode*> results;
    for (auto& root : state.rootNodes) {
        findNodesByLineRecursive(root.get(), line, results);
    }
    return results;
}


std::string formatSourceLocation(const RenderTreeNode* node) {
    if (!node || !node->csgNode || node->csgNode->sourceStack.empty()) {
        return "";
    }

    std::string result;
    const auto& stack = node->csgNode->sourceStack;

    // Show the first (innermost) location - this is the definition site
    const auto& loc = stack[0];
    result = "Line " + std::to_string(loc.line);
    if (!loc.funcName.empty()) {
        result += ": " + loc.funcName;
    }

    // If there are more frames (call stack), show them
    if (stack.size() > 1) {
        result += "\nCall stack:";
        for (size_t i = 0; i < stack.size(); ++i) {
            result += "\n  " + std::to_string(i) + ": line " + std::to_string(stack[i].line);
            if (!stack[i].funcName.empty()) {
                result += " (" + stack[i].funcName + ")";
            }
        }
    }

    return result;
}

std::string buildIntermediateMesh(
    RenderTreeState& state,
    const std::string& nodeId,
    render::MeshCache& meshCache)
{
    // Check if already cached
    auto it = state.intermediateMeshIds.find(nodeId);
    if (it != state.intermediateMeshIds.end()) {
        // Verify mesh still exists in cache
        if (meshCache.contains(it->second)) {
            return it->second;
        }
        // Mesh was cleared, remove from our tracking
        state.intermediateMeshIds.erase(it);
    }

    // Find the node
    RenderTreeNode* node = findNodeById(state, nodeId);
    if (!node || !node->csgNode) {
        return "";
    }

    // Build CSG for this node's subtree
    csg::CSG csgResult = assembly::Interpreter::buildCSG(*node->csgNode);
    if (csgResult.polygons().empty()) {
        return "";
    }

    // Generate mesh ID
    std::string meshId = "intermediate_" + nodeId;

    // Upload to mesh cache
    meshCache.add(meshId, csgResult.polygons());

    // Track in our state
    state.intermediateMeshIds[nodeId] = meshId;

    return meshId;
}

} // namespace paracad::ui

#pragma once

#include <paracad/assembly/schema.hpp>
#include <paracad/assembly/animation.hpp>
#include <paracad/csg/csg.hpp>
#include <paracad/primitives/primitives.hpp>
#include <paracad/geom/geom.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <functional>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

// Forward declaration for CSG cache
namespace paracad::compile {
    class CSGCache;
}

namespace paracad::assembly {

/// Progress callback for CSG building operations
/// @param nodesProcessed Number of nodes processed so far
/// @param totalNodes Total number of nodes to process
/// @param currentNode Description of the current node being processed (operation or primitive name)
/// @return true to continue, false to request cancellation
using CSGProgressCallback = std::function<bool(size_t nodesProcessed, size_t totalNodes, const std::string& currentNode)>;

/// Forward declaration for evaluateAssemblyBuilder (defined in lua/assembly_builder.hpp)
/// This avoids circular dependency - the actual function is in the lua namespace
namespace detail {
    // Function pointer type for assembly builder evaluation
    // Set by lua module at initialization
    using AssemblyBuilderEvaluator = std::shared_ptr<Assembly>(*)(
        const AssemblyFile&,
        const Assembly&,
        const AnimationState&);

    inline AssemblyBuilderEvaluator g_evaluateAssemblyBuilder = nullptr;
}

/// Interpreter converts CSGNode trees to actual polygon meshes
class Interpreter {
public:
    /// Set the assembly builder evaluator function (called from lua module)
    static void setAssemblyBuilderEvaluator(detail::AssemblyBuilderEvaluator evaluator) {
        detail::g_evaluateAssemblyBuilder = evaluator;
    }

    /// Count total CSG nodes in a tree (for progress calculation)
    /// @param node The root node to count from
    /// @return Total number of nodes (primitives + operations)
    static size_t countCSGNodes(const CSGNode& node) {
        size_t count = 1;  // Count this node
        if (node.left) count += countCSGNodes(*node.left);
        if (node.right) count += countCSGNodes(*node.right);
        if (node.child) count += countCSGNodes(*node.child);
        return count;
    }

    /// Build CSG polygons from a CSGNode tree
    static csg::CSG buildCSG(const CSGNode& node) {
        return buildCSG(node, nullptr, nullptr);
    }

    /// Build CSG polygons from a CSGNode tree with progress reporting
    /// @param node The root CSGNode
    /// @param progressCallback Callback invoked after each node is processed (can be nullptr)
    /// @return The built CSG (may be empty if cancelled)
    static csg::CSG buildCSG(const CSGNode& node, CSGProgressCallback progressCallback) {
        return buildCSG(node, progressCallback, nullptr);
    }

    /// Build CSG polygons from a CSGNode tree with progress reporting and caching
    /// @param node The root CSGNode
    /// @param progressCallback Callback invoked after each node is processed (can be nullptr)
    /// @param cache Optional cache for storing/retrieving intermediate results
    /// @return The built CSG (may be empty if cancelled)
    static csg::CSG buildCSG(const CSGNode& node, CSGProgressCallback progressCallback,
                             compile::CSGCache* cache);

    /// Build polygons for a Part
    static csg::CSG buildPart(const Part& part) {
        return buildPart(part, nullptr, nullptr);
    }

    /// Build polygons for a Part with progress reporting
    /// @param part The part to build
    /// @param progressCallback Callback invoked after each node is processed (can be nullptr)
    /// @return The built CSG (may be empty if cancelled)
    static csg::CSG buildPart(const Part& part, CSGProgressCallback progressCallback) {
        return buildPart(part, progressCallback, nullptr);
    }

    /// Build polygons for a Part with progress reporting and caching
    /// @param part The part to build
    /// @param progressCallback Callback invoked after each node is processed (can be nullptr)
    /// @param cache Optional cache for storing/retrieving intermediate results
    /// @return The built CSG (may be empty if cancelled)
    static csg::CSG buildPart(const Part& part, CSGProgressCallback progressCallback,
                              compile::CSGCache* cache) {
        if (part.geometry.type == "csg" && part.geometry.tree) {
            return buildCSG(*part.geometry.tree, progressCallback, cache);
        }
        // For other geometry types (stl, script), return empty CSG
        return csg::CSG();
    }

    /// Build all parts in an assembly and return combined CSG
    /// @param asmFile The assembly file containing parts and assemblies
    /// @param asm_ The assembly to build
    /// @param parentTransform Transform to apply to all parts
    /// @return Combined CSG of all parts
    static csg::CSG buildAssembly(
        const AssemblyFile& asmFile,
        const Assembly& asm_,
        const glm::dmat4& parentTransform = glm::dmat4(1.0))
    {
        csg::CSG result;

        // Build all parts
        for (const auto& ap : asm_.parts) {
            auto partIt = asmFile.parts.find(ap.partRef);
            if (partIt == asmFile.parts.end()) continue;

            csg::CSG partCSG = buildPart(*partIt->second);

            // Apply part transform
            if (ap.transform) {
                partCSG = applyTransform(partCSG, *ap.transform);
            }

            // Apply parent transform
            if (parentTransform != glm::dmat4(1.0)) {
                // Convert glm matrix to Transform
                std::array<double, 16> matArray;
                for (int col = 0; col < 4; ++col) {
                    for (int row = 0; row < 4; ++row) {
                        matArray[col * 4 + row] = parentTransform[col][row];
                    }
                }
                Transform parentT = Transform::fromMatrix(matArray);
                partCSG = applyTransform(partCSG, parentT);
            }

            // Union with result
            if (result.empty()) {
                result = partCSG;
            } else {
                result = result.unionWith(partCSG);
            }
        }

        // Build sub-assemblies recursively
        for (const auto& subAsmInst : asm_.subAssemblies) {
            auto subAsmIt = asmFile.assemblies.find(subAsmInst.assemblyRef);
            if (subAsmIt == asmFile.assemblies.end()) continue;

            glm::dmat4 subTransform = parentTransform;
            if (subAsmInst.transform) {
                subTransform = subTransform * transformToMat4(*subAsmInst.transform);
            }

            csg::CSG subCSG = buildAssembly(asmFile, *subAsmIt->second, subTransform);

            if (result.empty()) {
                result = subCSG;
            } else {
                result = result.unionWith(subCSG);
            }
        }

        return result;
    }

    /// Build an assembly at a specific timeline time
    /// If the assembly has a builder function, it evaluates it with the timeline state
    /// @param asmFile The assembly file containing parts, assemblies, and timelines
    /// @param assemblyID The ID of the assembly to build
    /// @param time The timeline time in seconds
    /// @return Combined CSG of all parts at the given time
    static csg::CSG buildAssemblyAtTime(
        const AssemblyFile& asmFile,
        const std::string& assemblyID,
        double time)
    {
        auto asmIt = asmFile.assemblies.find(assemblyID);
        if (asmIt == asmFile.assemblies.end()) {
            return csg::CSG();
        }

        const Assembly& asm_ = *asmIt->second;

        // Evaluate timeline to get stage values
        AnimationState timelineState;
        if (!asm_.timelineRef.empty()) {
            auto tlIt = asmFile.timelines.find(asm_.timelineRef);
            if (tlIt != asmFile.timelines.end()) {
                timelineState = AnimationEvaluator::evaluate(*tlIt->second, time);
            }
        }

        // If assembly has a builder function, evaluate it with timeline state
        const Assembly* effectiveAsm = &asm_;
        std::shared_ptr<Assembly> evaluatedAsm;

        if (asm_.hasBuilderFunc() && detail::g_evaluateAssemblyBuilder) {
            evaluatedAsm = detail::g_evaluateAssemblyBuilder(asmFile, asm_, timelineState);
            effectiveAsm = evaluatedAsm.get();
        }

        // Build the assembly
        return buildAssembly(asmFile, *effectiveAsm);
    }

    /// Convert Transform to glm::dmat4
    static glm::dmat4 transformToMat4(const Transform& transform) {
        // Transform now stores a column-major 4x4 matrix directly
        glm::dmat4 mat;
        for (int col = 0; col < 4; ++col) {
            for (int row = 0; row < 4; ++row) {
                mat[col][row] = transform.matrix[col * 4 + row];
            }
        }
        return mat;
    }

    /// Convert Transform to glm::mat4 (single precision for rendering)
    static glm::mat4 transformToMat4f(const Transform& transform) {
        // Transform now stores a column-major 4x4 matrix directly
        glm::mat4 mat;
        for (int col = 0; col < 4; ++col) {
            for (int row = 0; row < 4; ++row) {
                mat[col][row] = static_cast<float>(transform.matrix[col * 4 + row]);
            }
        }
        return mat;
    }

    /// Scene object data for animation (transform + part reference)
    struct SceneObjectData {
        std::string id;          // Unique instance ID
        std::string partId;      // Reference to part for mesh lookup
        glm::mat4 transform;     // Model transform
        std::array<float, 3> color = {0.7f, 0.7f, 0.7f};
        bool visible = true;
    };

    /// Debug object data collected during scene building
    struct DebugObjectData {
        std::string id;                // Unique debug instance ID
        std::string debugMeshId;       // Reference to debug mesh in cache
        glm::mat4 transform;           // Accumulated model transform
        std::array<float, 3> color = {1.0f, 0.5f, 0.0f};  // Default orange
        float alpha = 0.3f;            // Default 30% opacity
        bool visible = true;
    };

    /// Complete scene data including debug objects
    struct SceneData {
        std::vector<SceneObjectData> objects;
        std::vector<DebugObjectData> debugObjects;
    };

    /// Build scene object data from an assembly at a specific time
    /// This evaluates transforms but does NOT rebuild CSG - parts must be pre-built
    /// @param asmFile The assembly file
    /// @param assemblyID The assembly to build
    /// @param time The timeline time
    /// @return Vector of scene objects with transforms
    static std::vector<SceneObjectData> buildSceneAtTime(
        const AssemblyFile& asmFile,
        const std::string& assemblyID,
        double time)
    {
        return buildSceneDataAtTime(asmFile, assemblyID, time).objects;
    }

    /// Build complete scene data (objects + debug objects) from an assembly at a specific time
    /// This evaluates transforms but does NOT rebuild CSG - parts must be pre-built
    /// @param asmFile The assembly file
    /// @param assemblyID The assembly to build
    /// @param time The timeline time
    /// @return SceneData containing scene objects and debug objects
    static SceneData buildSceneDataAtTime(
        const AssemblyFile& asmFile,
        const std::string& assemblyID,
        double time)
    {
        SceneData result;
        std::map<std::string, int> partInstances;  // Track instance counts
        std::map<std::string, int> debugCounters;  // Track debug object counts per part

        auto asmIt = asmFile.assemblies.find(assemblyID);
        if (asmIt == asmFile.assemblies.end()) {
            return result;
        }

        const Assembly& asm_ = *asmIt->second;

        // Evaluate timeline to get stage values
        AnimationState timelineState;
        if (!asm_.timelineRef.empty()) {
            auto tlIt = asmFile.timelines.find(asm_.timelineRef);
            if (tlIt != asmFile.timelines.end()) {
                timelineState = AnimationEvaluator::evaluate(*tlIt->second, time);
            }
        }

        // If assembly has a builder function, evaluate it
        const Assembly* effectiveAsm = &asm_;
        std::shared_ptr<Assembly> evaluatedAsm;

        if (asm_.hasBuilderFunc() && detail::g_evaluateAssemblyBuilder) {
            evaluatedAsm = detail::g_evaluateAssemblyBuilder(asmFile, asm_, timelineState);
            effectiveAsm = evaluatedAsm.get();
        }

        // Build scene objects from assembly parts
        buildSceneObjectsRecursive(asmFile, *effectiveAsm, result.objects, glm::mat4(1.0f), partInstances);

        // Collect debug objects from all parts
        collectDebugObjectsFromAssembly(asmFile, *effectiveAsm, result.debugObjects, glm::mat4(1.0f), debugCounters);

        return result;
    }

    /// Build scene data from a single part (for part-based views)
    /// @param asmFile The assembly file containing parts
    /// @param partID The part to display
    /// @param partTransform Optional transform to apply to the part
    /// @return SceneData with a single scene object
    static SceneData buildSceneDataFromPart(
        const AssemblyFile& asmFile,
        const std::string& partID,
        const std::optional<Transform>& partTransform = std::nullopt)
    {
        SceneData result;

        auto partIt = asmFile.parts.find(partID);
        if (partIt == asmFile.parts.end()) {
            return result;  // Part not found
        }

        const Part& part = *partIt->second;

        // Create a single scene object
        SceneObjectData obj;
        obj.id = partID;
        obj.partId = partID;
        obj.transform = partTransform ? transformToMat4f(*partTransform) : glm::mat4(1.0f);
        obj.color = part.color;
        obj.visible = true;

        result.objects.push_back(obj);

        // Collect debug objects if the part has any
        if (part.geometry.type == "csg" && part.geometry.tree) {
            int counter = 0;
            collectDebugObjectsFromTree(*part.geometry.tree, obj.transform, partID, result.debugObjects, counter);
        }

        return result;
    }

    /// Build scene data from a View at a specific time
    /// Handles both assembly-based and part-based views
    /// @param asmFile The assembly file
    /// @param view The view to render
    /// @param time The timeline time (only relevant for assembly-based views)
    /// @return SceneData with scene objects
    static SceneData buildSceneDataFromView(
        const AssemblyFile& asmFile,
        const View& view,
        double time)
    {
        if (view.hasAssembly()) {
            return buildSceneDataAtTime(asmFile, view.assemblyRef, time);
        } else if (view.hasPart()) {
            return buildSceneDataFromPart(asmFile, view.partRef, view.partTransform);
        }
        return SceneData{};  // Empty view
    }

private:
    /// Recursively build scene objects from an assembly
    static void buildSceneObjectsRecursive(
        const AssemblyFile& asmFile,
        const Assembly& asm_,
        std::vector<SceneObjectData>& sceneObjects,
        const glm::mat4& parentTransform,
        std::map<std::string, int>& partInstances)
    {
        // Add parts
        for (const auto& ap : asm_.parts) {
            auto partIt = asmFile.parts.find(ap.partRef);
            if (partIt == asmFile.parts.end()) continue;

            const Part& part = *partIt->second;

            // Generate unique instance ID
            int instanceNum = partInstances[ap.partRef]++;
            std::string objId = instanceNum == 0
                ? ap.partRef
                : ap.partRef + "_" + std::to_string(instanceNum);

            // Calculate transform
            glm::mat4 transform = parentTransform;
            if (ap.transform) {
                transform = transform * transformToMat4f(*ap.transform);
            }

            SceneObjectData obj;
            obj.id = objId;
            obj.partId = ap.partRef;
            obj.transform = transform;
            obj.color = part.color;
            obj.visible = ap.visible.value_or(true);

            sceneObjects.push_back(obj);
        }

        // Add sub-assemblies recursively
        for (const auto& subAsmInst : asm_.subAssemblies) {
            auto subAsmIt = asmFile.assemblies.find(subAsmInst.assemblyRef);
            if (subAsmIt == asmFile.assemblies.end()) continue;

            glm::mat4 subTransform = parentTransform;
            if (subAsmInst.transform) {
                subTransform = subTransform * transformToMat4f(*subAsmInst.transform);
            }

            const Assembly& subAsm = *subAsmIt->second;

            // If timeValue is set and sub-assembly has a builder function, evaluate it at that time
            if (subAsmInst.timeValue.has_value() && subAsm.hasBuilderFunc() && detail::g_evaluateAssemblyBuilder) {
                // Evaluate sub-assembly's timeline at the specified time
                // Note: applyLoop=false because time is externally controlled - clamp instead of loop
                AnimationState subTimelineState;
                if (!subAsm.timelineRef.empty()) {
                    auto tlIt = asmFile.timelines.find(subAsm.timelineRef);
                    if (tlIt != asmFile.timelines.end()) {
                        subTimelineState = AnimationEvaluator::evaluate(*tlIt->second, *subAsmInst.timeValue, false);
                    }
                }

                // Evaluate the builder function with the timeline state
                auto evaluatedSubAsm = detail::g_evaluateAssemblyBuilder(asmFile, subAsm, subTimelineState);
                buildSceneObjectsRecursive(asmFile, *evaluatedSubAsm, sceneObjects, subTransform, partInstances);
            } else {
                buildSceneObjectsRecursive(asmFile, subAsm, sceneObjects, subTransform, partInstances);
            }
        }
    }

    /// Collect debug objects from a CSGNode tree
    static void collectDebugObjectsFromTree(
        const CSGNode& node,
        const glm::mat4& parentTransform,
        const std::string& partId,
        std::vector<DebugObjectData>& debugObjects,
        int& counter)
    {
        // Calculate current transform
        glm::mat4 currentTransform = parentTransform;
        if (node.transform) {
            currentTransform = parentTransform * transformToMat4f(*node.transform);
        }

        // If this node has debug info, record it
        if (node.debugInfo) {
            DebugObjectData debugObj;
            debugObj.id = "debug_" + partId + "_" + std::to_string(counter);
            debugObj.debugMeshId = "debug_" + partId + "_" + std::to_string(counter);
            debugObj.transform = currentTransform;
            debugObj.color = node.debugInfo->color;
            debugObj.alpha = node.debugInfo->alpha;
            debugObj.visible = true;
            debugObjects.push_back(debugObj);
            counter++;
        }

        // Recurse into children
        if (node.left) {
            collectDebugObjectsFromTree(*node.left, currentTransform, partId, debugObjects, counter);
        }
        if (node.right) {
            collectDebugObjectsFromTree(*node.right, currentTransform, partId, debugObjects, counter);
        }
        if (node.child) {
            collectDebugObjectsFromTree(*node.child, currentTransform, partId, debugObjects, counter);
        }
    }

    /// Collect debug objects from all parts in an assembly
    static void collectDebugObjectsFromAssembly(
        const AssemblyFile& asmFile,
        const Assembly& asm_,
        std::vector<DebugObjectData>& debugObjects,
        const glm::mat4& parentTransform,
        std::map<std::string, int>& counters)
    {
        for (const auto& ap : asm_.parts) {
            auto partIt = asmFile.parts.find(ap.partRef);
            if (partIt == asmFile.parts.end()) continue;

            const Part& part = *partIt->second;
            if (part.geometry.type != "csg" || !part.geometry.tree) continue;

            glm::mat4 partTransform = parentTransform;
            if (ap.transform) {
                partTransform = parentTransform * transformToMat4f(*ap.transform);
            }

            int& counter = counters[ap.partRef];
            collectDebugObjectsFromTree(*part.geometry.tree, partTransform, ap.partRef, debugObjects, counter);
        }

        // Recurse into sub-assemblies
        for (const auto& subAsmInst : asm_.subAssemblies) {
            auto subAsmIt = asmFile.assemblies.find(subAsmInst.assemblyRef);
            if (subAsmIt == asmFile.assemblies.end()) continue;

            glm::mat4 subTransform = parentTransform;
            if (subAsmInst.transform) {
                subTransform = parentTransform * transformToMat4f(*subAsmInst.transform);
            }

            collectDebugObjectsFromAssembly(asmFile, *subAsmIt->second, debugObjects, subTransform, counters);
        }
    }

    /// Helper to get double from variant param
    static double getParamDouble(const std::map<std::string, std::variant<double, int, std::vector<double>>>& params,
                                  const std::string& key, double defaultVal = 0.0) {
        auto it = params.find(key);
        if (it == params.end()) return defaultVal;

        if (std::holds_alternative<double>(it->second)) {
            return std::get<double>(it->second);
        } else if (std::holds_alternative<int>(it->second)) {
            return static_cast<double>(std::get<int>(it->second));
        }
        return defaultVal;
    }

    /// Helper to get int from variant param
    static int getParamInt(const std::map<std::string, std::variant<double, int, std::vector<double>>>& params,
                           const std::string& key, int defaultVal = 0) {
        auto it = params.find(key);
        if (it == params.end()) return defaultVal;

        if (std::holds_alternative<int>(it->second)) {
            return std::get<int>(it->second);
        } else if (std::holds_alternative<double>(it->second)) {
            return static_cast<int>(std::get<double>(it->second));
        }
        return defaultVal;
    }

    // Note: No center parameter - all primitives are centered at origin
    // Use :translate() in Lua for positioning

    /// Recursively build CSG from node tree
    static csg::CSG buildCSGRecursive(const CSGNode& node) {
        // Handle primitives
        if (!node.primitive.empty()) {
            return buildPrimitive(node);
        }

        // Handle operations
        if (!node.operation.empty()) {
            return buildOperation(node);
        }

        // Empty node
        return csg::CSG();
    }

    /// State for tracking progress during CSG building
    struct CSGBuildState {
        size_t nodesProcessed = 0;
        size_t totalNodes = 0;
        CSGProgressCallback callback;
        compile::CSGCache* cache = nullptr;
        bool cancelled = false;
    };

    /// Recursively build CSG from node tree with progress tracking
    static csg::CSG buildCSGRecursiveWithProgress(const CSGNode& node, CSGBuildState& state);

    /// Recursively build CSG with progress tracking and caching (implementation)
    static csg::CSG buildCSGRecursiveWithProgressImpl(const CSGNode& node, CSGBuildState& state) {
        // Check if cancelled
        if (state.cancelled) {
            return csg::CSG();
        }

        csg::CSG result;

        // Handle primitives
        if (!node.primitive.empty()) {
            result = buildPrimitive(node);
        }
        // Handle operations
        else if (!node.operation.empty()) {
            result = buildOperationWithProgress(node, state);
        }

        // Update progress after processing this node
        state.nodesProcessed++;
        if (state.callback) {
            std::string nodeDesc = node.primitive.empty() ? node.operation : node.primitive;
            if (!state.callback(state.nodesProcessed, state.totalNodes, nodeDesc)) {
                state.cancelled = true;
            }
        }

        return result;
    }

    /// Build a CSG operation with progress tracking
    static csg::CSG buildOperationWithProgress(const CSGNode& node, CSGBuildState& state) {
        if (node.operation == "union") {
            if (node.left && node.right) {
                csg::CSG left = buildCSGRecursiveWithProgress(*node.left, state);
                if (state.cancelled) return csg::CSG();

                csg::CSG right = buildCSGRecursiveWithProgress(*node.right, state);
                if (state.cancelled) return csg::CSG();

                // Apply transforms to children
                if (node.left->transform) {
                    left = applyTransform(left, *node.left->transform);
                }
                if (node.right->transform) {
                    right = applyTransform(right, *node.right->transform);
                }

                return left.unionWith(right);
            }
        }
        else if (node.operation == "subtract") {
            if (node.left && node.right) {
                csg::CSG left = buildCSGRecursiveWithProgress(*node.left, state);
                if (state.cancelled) return csg::CSG();

                csg::CSG right = buildCSGRecursiveWithProgress(*node.right, state);
                if (state.cancelled) return csg::CSG();

                if (node.left->transform) {
                    left = applyTransform(left, *node.left->transform);
                }
                if (node.right->transform) {
                    right = applyTransform(right, *node.right->transform);
                }

                return left.subtract(right);
            }
        }
        else if (node.operation == "intersect") {
            if (node.left && node.right) {
                csg::CSG left = buildCSGRecursiveWithProgress(*node.left, state);
                if (state.cancelled) return csg::CSG();

                csg::CSG right = buildCSGRecursiveWithProgress(*node.right, state);
                if (state.cancelled) return csg::CSG();

                if (node.left->transform) {
                    left = applyTransform(left, *node.left->transform);
                }
                if (node.right->transform) {
                    right = applyTransform(right, *node.right->transform);
                }

                return left.intersect(right);
            }
        }
        else if (node.operation == "inverse") {
            if (node.child) {
                csg::CSG child = buildCSGRecursiveWithProgress(*node.child, state);
                if (state.cancelled) return csg::CSG();

                if (node.child->transform) {
                    child = applyTransform(child, *node.child->transform);
                }
                return child.inverse();
            }
        }

        return csg::CSG();
    }

    /// Build a primitive CSG - all primitives centered at origin
    /// Use transforms via :translate() for positioning
    /// Uses Manifold's native primitives where available for guaranteed manifold output
    static csg::CSG buildPrimitive(const CSGNode& node) {
        // Use Manifold's native primitives directly for common shapes
        // This guarantees watertight, manifold output
        if (node.primitive == "box") {
            double width = getParamDouble(node.params, "width", 10.0);
            double height = getParamDouble(node.params, "height", 10.0);
            double depth = getParamDouble(node.params, "depth", 10.0);
            return csg::CSG::Box(width, height, depth);
        }
        else if (node.primitive == "cube") {
            double size = getParamDouble(node.params, "size", 10.0);
            return csg::CSG::Cube(size);
        }
        else if (node.primitive == "sphere") {
            double radius = getParamDouble(node.params, "radius", 10.0);
            // Manifold uses a single "segments" parameter, use slices as the segment count
            int slices = getParamInt(node.params, "slices", 16);
            return csg::CSG::Sphere(radius, slices);
        }
        else if (node.primitive == "cylinder") {
            double radius = getParamDouble(node.params, "radius", 10.0);
            double height = getParamDouble(node.params, "height", 20.0);
            int slices = getParamInt(node.params, "slices", 16);
            return csg::CSG::Cylinder(radius, height, slices);
        }
        else if (node.primitive == "cone") {
            double bottomRadius = getParamDouble(node.params, "bottomRadius", 10.0);
            double topRadius = getParamDouble(node.params, "topRadius", 0.0);
            double height = getParamDouble(node.params, "height", 20.0);
            int slices = getParamInt(node.params, "slices", 16);
            return csg::CSG::Cone(bottomRadius, topRadius, height, slices);
        }
        else if (node.primitive == "torus") {
            // Torus is not a native Manifold primitive, so we use the polygon-based version
            double majorRadius = getParamDouble(node.params, "majorRadius", 20.0);
            double minorRadius = getParamDouble(node.params, "minorRadius", 5.0);
            int majorSegments = getParamInt(node.params, "majorSegments", 24);
            int minorSegments = getParamInt(node.params, "minorSegments", 12);
            auto polygons = primitives::torus(majorRadius, minorRadius, majorSegments, minorSegments);
            return csg::CSG(std::move(polygons));
        }

        return csg::CSG();
    }

    /// Build a CSG operation
    static csg::CSG buildOperation(const CSGNode& node) {
        if (node.operation == "union") {
            if (node.left && node.right) {
                csg::CSG left = buildCSGRecursive(*node.left);
                csg::CSG right = buildCSGRecursive(*node.right);

                // Apply transforms to children
                if (node.left->transform) {
                    left = applyTransform(left, *node.left->transform);
                }
                if (node.right->transform) {
                    right = applyTransform(right, *node.right->transform);
                }

                return left.unionWith(right);
            }
        }
        else if (node.operation == "subtract") {
            if (node.left && node.right) {
                csg::CSG left = buildCSGRecursive(*node.left);
                csg::CSG right = buildCSGRecursive(*node.right);

                if (node.left->transform) {
                    left = applyTransform(left, *node.left->transform);
                }
                if (node.right->transform) {
                    right = applyTransform(right, *node.right->transform);
                }

                return left.subtract(right);
            }
        }
        else if (node.operation == "intersect") {
            if (node.left && node.right) {
                csg::CSG left = buildCSGRecursive(*node.left);
                csg::CSG right = buildCSGRecursive(*node.right);

                if (node.left->transform) {
                    left = applyTransform(left, *node.left->transform);
                }
                if (node.right->transform) {
                    right = applyTransform(right, *node.right->transform);
                }

                return left.intersect(right);
            }
        }
        else if (node.operation == "inverse") {
            if (node.child) {
                csg::CSG child = buildCSGRecursive(*node.child);
                if (node.child->transform) {
                    child = applyTransform(child, *node.child->transform);
                }
                return child.inverse();
            }
        }

        return csg::CSG();
    }

    /// Apply a transform to a CSG
    /// Uses Manifold's native Transform for efficiency - no polygon extraction needed
    static csg::CSG applyTransform(const csg::CSG& csgObj, const Transform& transform) {
        // Use CSG's native transform method which delegates to Manifold
        // This avoids the expensive polygon extraction and re-creation
        return csgObj.transform(transform.matrix);
    }
};

} // namespace paracad::assembly

#pragma once

#include <paracad/lua/runtime.hpp>
#include <paracad/assembly/schema.hpp>
#include <cmath>

namespace paracad::lua {

namespace {

/// Capture the current Lua call stack for source tracking
/// @param L The Lua state
/// @param funcName The name of the function being called (e.g., "box", "translate")
/// @return Vector of source locations, [0] = innermost frame
std::vector<assembly::SourceLocation> captureSourceStack(lua_State* L, const std::string& funcName) {
    std::vector<assembly::SourceLocation> stack;
    lua_Debug ar;

    // Level 0 is this C function, level 1+ is Lua code
    for (int level = 1; lua_getstack(L, level, &ar); ++level) {
        lua_getinfo(L, "nSl", &ar);
        if (ar.currentline > 0) {  // Skip frames with no line info (C functions)
            assembly::SourceLocation loc;
            loc.line = ar.currentline;
            // For the immediate caller (level 1), use the provided funcName
            // For outer frames, use Lua's reported name
            loc.funcName = (level == 1) ? funcName : (ar.name ? ar.name : "");
            loc.source = ar.source ? ar.source : "";
            stack.push_back(loc);
        }
    }
    return stack;
}

} // anonymous namespace

// Forward declarations for type conversion helpers
class PartWrapper;
class CSGNodeWrapper;

// Helper function declarations (implementations after PartWrapper definition)
CSGNodeWrapper partToCSGNode(const PartWrapper& pw, sol::this_state L);
CSGNodeWrapper toCSGNode(const sol::object& obj, sol::this_state L);

/// CSGNodeWrapper - wraps a CSGNode for use in Lua with methods
class CSGNodeWrapper {
public:
    std::shared_ptr<assembly::CSGNode> node;

    CSGNodeWrapper() : node(std::make_shared<assembly::CSGNode>()) {}
    explicit CSGNodeWrapper(std::shared_ptr<assembly::CSGNode> n) : node(std::move(n)) {}

    /// Create a translated copy (composes with existing transform)
    /// NOTE: Transform methods preserve the original sourceStack if it exists,
    /// because transforms are modifiers on the underlying CSG operation, not new operations.
    CSGNodeWrapper translate(double x, double y, double z, sol::this_state L) const {
        auto newNode = std::make_shared<assembly::CSGNode>(*node);
        if (!newNode->transform) {
            newNode->transform = assembly::Transform::fromTranslate(x, y, z);
        } else {
            newNode->transform = newNode->transform->translate(x, y, z);
        }
        // Only set sourceStack if the node doesn't already have one
        // (preserve the original CSG operation's source location)
        if (newNode->sourceStack.empty()) {
            newNode->sourceStack = captureSourceStack(L, "translate");
        }
        return CSGNodeWrapper(newNode);
    }

    /// Create a rotated copy (composes with existing transform)
    CSGNodeWrapper rotate(double rx, double ry, double rz, sol::this_state L) const {
        auto newNode = std::make_shared<assembly::CSGNode>(*node);
        if (!newNode->transform) {
            newNode->transform = assembly::Transform::fromRotate(rx, ry, rz);
        } else {
            newNode->transform = newNode->transform->rotate(rx, ry, rz);
        }
        // Only set sourceStack if the node doesn't already have one
        if (newNode->sourceStack.empty()) {
            newNode->sourceStack = captureSourceStack(L, "rotate");
        }
        return CSGNodeWrapper(newNode);
    }

    /// Create a scaled copy (uniform, composes with existing transform)
    CSGNodeWrapper scaleUniform(double s, sol::this_state L) const {
        auto newNode = std::make_shared<assembly::CSGNode>(*node);
        if (!newNode->transform) {
            newNode->transform = assembly::Transform::fromScale(s);
        } else {
            newNode->transform = newNode->transform->scale(s);
        }
        // Only set sourceStack if the node doesn't already have one
        if (newNode->sourceStack.empty()) {
            newNode->sourceStack = captureSourceStack(L, "scale");
        }
        return CSGNodeWrapper(newNode);
    }

    /// Create a scaled copy (non-uniform, composes with existing transform)
    CSGNodeWrapper scaleNonUniform(double sx, double sy, double sz, sol::this_state L) const {
        auto newNode = std::make_shared<assembly::CSGNode>(*node);
        if (!newNode->transform) {
            newNode->transform = assembly::Transform::fromScale(sx, sy, sz);
        } else {
            newNode->transform = newNode->transform->scale(sx, sy, sz);
        }
        // Only set sourceStack if the node doesn't already have one
        if (newNode->sourceStack.empty()) {
            newNode->sourceStack = captureSourceStack(L, "scale");
        }
        return CSGNodeWrapper(newNode);
    }

    /// Create a mirrored copy
    /// Mirror is implemented as a scale of -1 along the specified axis
    CSGNodeWrapper mirror(double nx, double ny, double nz, sol::this_state L) const {
        auto newNode = std::make_shared<assembly::CSGNode>(*node);
        // Mirror is a scale of -1 along the normal axis
        // For simplicity, we support axis-aligned mirrors
        double sx = (nx != 0) ? -1.0 : 1.0;
        double sy = (ny != 0) ? -1.0 : 1.0;
        double sz = (nz != 0) ? -1.0 : 1.0;
        if (!newNode->transform) {
            newNode->transform = assembly::Transform::fromScale(sx, sy, sz);
        } else {
            newNode->transform = newNode->transform->scale(sx, sy, sz);
        }
        // Only set sourceStack if the node doesn't already have one
        if (newNode->sourceStack.empty()) {
            newNode->sourceStack = captureSourceStack(L, "mirror");
        }
        return CSGNodeWrapper(newNode);
    }

    /// Union with another CSG node or Part
    CSGNodeWrapper unionWith(sol::object other, sol::this_state L) const {
        CSGNodeWrapper otherNode = toCSGNode(other, L);
        auto newNode = std::make_shared<assembly::CSGNode>();
        newNode->operation = "union";
        newNode->left = node;
        newNode->right = otherNode.node;
        newNode->sourceStack = captureSourceStack(L, "union");
        return CSGNodeWrapper(newNode);
    }

    /// Subtract another CSG node or Part
    CSGNodeWrapper subtract(sol::object other, sol::this_state L) const {
        CSGNodeWrapper otherNode = toCSGNode(other, L);
        auto newNode = std::make_shared<assembly::CSGNode>();
        newNode->operation = "subtract";
        newNode->left = node;
        newNode->right = otherNode.node;
        newNode->sourceStack = captureSourceStack(L, "subtract");
        return CSGNodeWrapper(newNode);
    }

    /// Intersect with another CSG node or Part
    CSGNodeWrapper intersect(sol::object other, sol::this_state L) const {
        CSGNodeWrapper otherNode = toCSGNode(other, L);
        auto newNode = std::make_shared<assembly::CSGNode>();
        newNode->operation = "intersect";
        newNode->left = node;
        newNode->right = otherNode.node;
        newNode->sourceStack = captureSourceStack(L, "intersect");
        return CSGNodeWrapper(newNode);
    }

    /// Mark this CSG node for debug visualization
    /// Returns a new node with debug info set (immutable pattern)
    CSGNodeWrapper debug(sol::optional<sol::table> options, sol::this_state L) const {
        auto newNode = std::make_shared<assembly::CSGNode>(*node);

        assembly::DebugOptions debugOpts;

        if (options) {
            sol::table opts = *options;

            // Parse color
            if (opts["color"].valid()) {
                sol::table colorTable = opts["color"];
                if (colorTable.size() >= 3) {
                    debugOpts.color[0] = colorTable[1].get<float>();
                    debugOpts.color[1] = colorTable[2].get<float>();
                    debugOpts.color[2] = colorTable[3].get<float>();
                }
            }

            // Parse alpha
            if (opts["alpha"].valid()) {
                debugOpts.alpha = opts["alpha"].get<float>();
            }
        }

        newNode->debugInfo = debugOpts;
        newNode->sourceStack = captureSourceStack(L, "debug");
        return CSGNodeWrapper(newNode);
    }
};

/// PartWrapper - wraps a Part for use in Lua
class PartWrapper {
public:
    std::string id;
    std::shared_ptr<assembly::Part> part;
    std::optional<assembly::Transform> transform;

    PartWrapper() = default;
    PartWrapper(std::string i, std::shared_ptr<assembly::Part> p)
        : id(std::move(i)), part(std::move(p)) {}

    /// Create a translated copy (composes with existing transform)
    PartWrapper translate(double x, double y, double z) const {
        PartWrapper result = *this;
        if (!result.transform) {
            result.transform = assembly::Transform::fromTranslate(x, y, z);
        } else {
            result.transform = result.transform->translate(x, y, z);
        }
        return result;
    }

    /// Create a rotated copy (composes with existing transform)
    PartWrapper rotate(double rx, double ry, double rz) const {
        PartWrapper result = *this;
        if (!result.transform) {
            result.transform = assembly::Transform::fromRotate(rx, ry, rz);
        } else {
            result.transform = result.transform->rotate(rx, ry, rz);
        }
        return result;
    }

    /// Create a scaled copy (uniform, composes with existing transform)
    PartWrapper scale(double s) const {
        PartWrapper result = *this;
        if (!result.transform) {
            result.transform = assembly::Transform::fromScale(s);
        } else {
            result.transform = result.transform->scale(s);
        }
        return result;
    }

    /// Create a scaled copy (non-uniform, composes with existing transform)
    PartWrapper scaleXYZ(double sx, double sy, double sz) const {
        PartWrapper result = *this;
        if (!result.transform) {
            result.transform = assembly::Transform::fromScale(sx, sy, sz);
        } else {
            result.transform = result.transform->scale(sx, sy, sz);
        }
        return result;
    }

    /// Union with another CSG node or Part
    CSGNodeWrapper unionWith(sol::object other, sol::this_state L) const;

    /// Subtract another CSG node or Part
    CSGNodeWrapper subtract(sol::object other, sol::this_state L) const;

    /// Intersect with another CSG node or Part
    CSGNodeWrapper intersect(sol::object other, sol::this_state L) const;

    /// Get the geometry as a CSGNodeWrapper (explicit conversion)
    CSGNodeWrapper geometry(sol::this_state L) const;
};

/// AssemblyWrapper - wraps an Assembly for use in Lua
class AssemblyWrapper {
public:
    std::string id;
    std::shared_ptr<assembly::Assembly> asm_;
    std::optional<assembly::Transform> transform;
    std::optional<double> timeValue;

    AssemblyWrapper() = default;
    AssemblyWrapper(std::string i, std::shared_ptr<assembly::Assembly> a)
        : id(std::move(i)), asm_(std::move(a)) {}

    /// Create a translated copy (composes with existing transform)
    AssemblyWrapper translate(double x, double y, double z) const {
        AssemblyWrapper result = *this;
        if (!result.transform) {
            result.transform = assembly::Transform::fromTranslate(x, y, z);
        } else {
            result.transform = result.transform->translate(x, y, z);
        }
        return result;
    }

    /// Create a rotated copy (composes with existing transform)
    AssemblyWrapper rotate(double rx, double ry, double rz) const {
        AssemblyWrapper result = *this;
        if (!result.transform) {
            result.transform = assembly::Transform::fromRotate(rx, ry, rz);
        } else {
            result.transform = result.transform->rotate(rx, ry, rz);
        }
        return result;
    }

    /// Create a scaled copy (uniform, composes with existing transform)
    AssemblyWrapper scale(double s) const {
        AssemblyWrapper result = *this;
        if (!result.transform) {
            result.transform = assembly::Transform::fromScale(s);
        } else {
            result.transform = result.transform->scale(s);
        }
        return result;
    }

    /// Set the timeline time for this sub-assembly instance
    AssemblyWrapper time(double t) const {
        AssemblyWrapper result = *this;
        result.timeValue = t;
        return result;
    }
};

/// TimelineWrapper - wraps a Timeline for use in Lua
class TimelineWrapper {
public:
    std::string id;
    std::shared_ptr<assembly::Timeline> timeline;

    TimelineWrapper() = default;
    TimelineWrapper(std::string i, std::shared_ptr<assembly::Timeline> t)
        : id(std::move(i)), timeline(std::move(t)) {}
};

/// StageBuilder - fluent builder for timeline stages
/// Usage: stage("extend", 0, 1.5):interp(0, 1):easing("ease-out")
class StageBuilder {
public:
    assembly::TimelineStage stage;

    StageBuilder(const std::string& name, double startTime, double endTime)
    {
        stage.name = name;
        stage.startTime = startTime;
        stage.endTime = endTime;
        stage.fromValue = 0;
        stage.toValue = 1;
        stage.easing = "linear";
    }

    /// Set interpolation values (from, to)
    StageBuilder interp(double from, double to) {
        StageBuilder result = *this;
        result.stage.fromValue = from;
        result.stage.toValue = to;
        return result;
    }

    /// Set easing function
    StageBuilder easing(const std::string& easingType) {
        StageBuilder result = *this;
        result.stage.easing = easingType;
        return result;
    }

    /// Shorthand: hold value (fromValue == toValue)
    StageBuilder hold(double value) {
        StageBuilder result = *this;
        result.stage.fromValue = value;
        result.stage.toValue = value;
        return result;
    }
};

// ============================================================================
// Helper Function Implementations
// ============================================================================

/// Convert a PartWrapper to a CSGNodeWrapper by extracting its geometry
/// Throws if the part has no CSG geometry
/// Applies any transform from the PartWrapper to the resulting node
inline CSGNodeWrapper partToCSGNode(const PartWrapper& pw, sol::this_state L) {
    if (!pw.part) {
        throw LuaError("Part has no geometry");
    }
    if (pw.part->geometry.type != "csg" || !pw.part->geometry.tree) {
        throw LuaError("Part '" + pw.id + "' does not have CSG geometry");
    }

    // Start with the part's CSG tree
    auto node = pw.part->geometry.tree;

    // Apply any transform from the PartWrapper
    if (pw.transform) {
        auto newNode = std::make_shared<assembly::CSGNode>(*node);
        if (!newNode->transform) {
            newNode->transform = *pw.transform;
        } else {
            // Compose transforms: wrapper transform applied after node transform
            newNode->transform = pw.transform->compose(*newNode->transform);
        }
        node = newNode;
    }

    return CSGNodeWrapper(node);
}

/// Convert a sol::object (either CSGNodeWrapper or PartWrapper) to CSGNodeWrapper
inline CSGNodeWrapper toCSGNode(const sol::object& obj, sol::this_state L) {
    if (obj.is<CSGNodeWrapper>()) {
        return obj.as<CSGNodeWrapper>();
    } else if (obj.is<PartWrapper>()) {
        return partToCSGNode(obj.as<PartWrapper>(), L);
    }
    throw LuaError("Expected CSGNode or Part in CSG operation");
}

// PartWrapper CSG method implementations
inline CSGNodeWrapper PartWrapper::unionWith(sol::object other, sol::this_state L) const {
    return partToCSGNode(*this, L).unionWith(other, L);
}

inline CSGNodeWrapper PartWrapper::subtract(sol::object other, sol::this_state L) const {
    return partToCSGNode(*this, L).subtract(other, L);
}

inline CSGNodeWrapper PartWrapper::intersect(sol::object other, sol::this_state L) const {
    return partToCSGNode(*this, L).intersect(other, L);
}

inline CSGNodeWrapper PartWrapper::geometry(sol::this_state L) const {
    return partToCSGNode(*this, L);
}

// ============================================================================
// API Registration Implementation
// ============================================================================

inline void LuaRuntime::registerAPI() {
    // Register CSGNodeWrapper type
    auto csgType = m_luaPtr->new_usertype<CSGNodeWrapper>("CSGNode",
        sol::constructors<CSGNodeWrapper()>(),
        "translate", &CSGNodeWrapper::translate,
        "rotate", &CSGNodeWrapper::rotate,
        "scale", sol::overload(
            &CSGNodeWrapper::scaleUniform,
            &CSGNodeWrapper::scaleNonUniform
        ),
        "mirror", &CSGNodeWrapper::mirror,
        "union", &CSGNodeWrapper::unionWith,
        "subtract", &CSGNodeWrapper::subtract,
        "intersect", &CSGNodeWrapper::intersect,
        "debug", &CSGNodeWrapper::debug
    );

    // Register PartWrapper type
    m_luaPtr->new_usertype<PartWrapper>("PartWrapper",
        "translate", &PartWrapper::translate,
        "rotate", &PartWrapper::rotate,
        "scale", &PartWrapper::scale,
        "scaleXYZ", &PartWrapper::scaleXYZ,
        "union", &PartWrapper::unionWith,
        "subtract", &PartWrapper::subtract,
        "intersect", &PartWrapper::intersect,
        "geometry", &PartWrapper::geometry
    );

    // Register AssemblyWrapper type
    m_luaPtr->new_usertype<AssemblyWrapper>("AssemblyWrapper",
        "translate", &AssemblyWrapper::translate,
        "rotate", &AssemblyWrapper::rotate,
        "time", &AssemblyWrapper::time
    );

    // Register TimelineWrapper type
    m_luaPtr->new_usertype<TimelineWrapper>("TimelineWrapper");

    // Register StageBuilder type for fluent timeline stages
    m_luaPtr->new_usertype<StageBuilder>("StageBuilder",
        sol::constructors<StageBuilder(const std::string&, double, double)>(),
        "interp", &StageBuilder::interp,
        "easing", &StageBuilder::easing,
        "hold", &StageBuilder::hold
    );

    // stage(name, startTime, endTime) - create a stage builder
    m_luaPtr->set_function("stage", [](const std::string& name, double startTime, double endTime) {
        return StageBuilder(name, startTime, endTime);
    });

    // ========================================================================
    // Primitives
    // ========================================================================

    // box(width, height, depth) - centered at origin
    m_luaPtr->set_function("box", [](double width, double height, double depth, sol::this_state L) {
        auto node = std::make_shared<assembly::CSGNode>();
        node->primitive = "box";
        node->params["width"] = width;
        node->params["height"] = height;
        node->params["depth"] = depth;
        node->sourceStack = captureSourceStack(L, "box");
        return CSGNodeWrapper(node);
    });

    // cube(size) - centered at origin
    m_luaPtr->set_function("cube", [](double size, sol::this_state L) {
        auto node = std::make_shared<assembly::CSGNode>();
        node->primitive = "cube";
        node->params["size"] = size;
        node->sourceStack = captureSourceStack(L, "cube");
        return CSGNodeWrapper(node);
    });

    // sphere(radius, [stacks], [slices]) - centered at origin
    m_luaPtr->set_function("sphere", [](double radius, sol::optional<int> stacks, sol::optional<int> slices, sol::this_state L) {
        auto node = std::make_shared<assembly::CSGNode>();
        node->primitive = "sphere";
        node->params["radius"] = radius;
        if (stacks) node->params["stacks"] = *stacks;
        if (slices) node->params["slices"] = *slices;
        node->sourceStack = captureSourceStack(L, "sphere");
        return CSGNodeWrapper(node);
    });

    // cylinder(radius, height, [slices]) - centered at origin
    m_luaPtr->set_function("cylinder", [](double radius, double height, sol::optional<int> slices, sol::this_state L) {
        auto node = std::make_shared<assembly::CSGNode>();
        node->primitive = "cylinder";
        node->params["radius"] = radius;
        node->params["height"] = height;
        if (slices) node->params["slices"] = *slices;
        node->sourceStack = captureSourceStack(L, "cylinder");
        return CSGNodeWrapper(node);
    });

    // cone(bottomRadius, topRadius, height, [slices]) - centered at origin
    m_luaPtr->set_function("cone", [](double bottomRadius, double topRadius, double height, sol::optional<int> slices, sol::this_state L) {
        auto node = std::make_shared<assembly::CSGNode>();
        node->primitive = "cone";
        node->params["bottomRadius"] = bottomRadius;
        node->params["topRadius"] = topRadius;
        node->params["height"] = height;
        if (slices) node->params["slices"] = *slices;
        node->sourceStack = captureSourceStack(L, "cone");
        return CSGNodeWrapper(node);
    });

    // torus(majorRadius, minorRadius, [majorSegments], [minorSegments]) - centered at origin
    m_luaPtr->set_function("torus", [](double majorRadius, double minorRadius,
                                    sol::optional<int> majorSegments, sol::optional<int> minorSegments, sol::this_state L) {
        auto node = std::make_shared<assembly::CSGNode>();
        node->primitive = "torus";
        node->params["majorRadius"] = majorRadius;
        node->params["minorRadius"] = minorRadius;
        if (majorSegments) node->params["majorSegments"] = *majorSegments;
        if (minorSegments) node->params["minorSegments"] = *minorSegments;
        node->sourceStack = captureSourceStack(L, "torus");
        return CSGNodeWrapper(node);
    });

    // ========================================================================
    // CSG Operations (global functions)
    // ========================================================================

    // union(a, b, ...) - variadic union (accepts CSGNodeWrapper or PartWrapper)
    // Capture source stack at entry point so all union nodes from this call get the correct line
    m_luaPtr->set_function("union", [](sol::variadic_args va, sol::this_state L) -> CSGNodeWrapper {
        if (va.size() < 2) {
            throw LuaError("union requires at least 2 arguments");
        }

        // Capture source stack once at the actual call site
        auto sourceStack = captureSourceStack(L, "union");

        CSGNodeWrapper result = toCSGNode(va[0], L);
        for (size_t i = 1; i < va.size(); ++i) {
            auto newNode = std::make_shared<assembly::CSGNode>();
            newNode->operation = "union";
            newNode->left = result.node;
            newNode->right = toCSGNode(va[i], L).node;
            newNode->sourceStack = sourceStack;  // Use the captured stack
            result = CSGNodeWrapper(newNode);
        }
        return result;
    });

    // subtract(a, b, ...) - variadic subtract (accepts CSGNodeWrapper or PartWrapper)
    // Capture source stack at entry point so all subtract nodes from this call get the correct line
    m_luaPtr->set_function("subtract", [](sol::variadic_args va, sol::this_state L) -> CSGNodeWrapper {
        if (va.size() < 2) {
            throw LuaError("subtract requires at least 2 arguments");
        }

        // Capture source stack once at the actual call site
        auto sourceStack = captureSourceStack(L, "subtract");

        CSGNodeWrapper result = toCSGNode(va[0], L);
        for (size_t i = 1; i < va.size(); ++i) {
            auto newNode = std::make_shared<assembly::CSGNode>();
            newNode->operation = "subtract";
            newNode->left = result.node;
            newNode->right = toCSGNode(va[i], L).node;
            newNode->sourceStack = sourceStack;  // Use the captured stack
            result = CSGNodeWrapper(newNode);
        }
        return result;
    });

    // intersect(a, b, ...) - variadic intersect (accepts CSGNodeWrapper or PartWrapper)
    // Capture source stack at entry point so all intersect nodes from this call get the correct line
    m_luaPtr->set_function("intersect", [](sol::variadic_args va, sol::this_state L) -> CSGNodeWrapper {
        if (va.size() < 2) {
            throw LuaError("intersect requires at least 2 arguments");
        }

        // Capture source stack once at the actual call site
        auto sourceStack = captureSourceStack(L, "intersect");

        CSGNodeWrapper result = toCSGNode(va[0], L);
        for (size_t i = 1; i < va.size(); ++i) {
            auto newNode = std::make_shared<assembly::CSGNode>();
            newNode->operation = "intersect";
            newNode->left = result.node;
            newNode->right = toCSGNode(va[i], L).node;
            newNode->sourceStack = sourceStack;  // Use the captured stack
            result = CSGNodeWrapper(newNode);
        }
        return result;
    });

    // inverse(a)
    m_luaPtr->set_function("inverse", [](const CSGNodeWrapper& a, sol::this_state L) -> CSGNodeWrapper {
        auto newNode = std::make_shared<assembly::CSGNode>();
        newNode->operation = "inverse";
        newNode->child = a.node;
        newNode->sourceStack = captureSourceStack(L, "inverse");
        return CSGNodeWrapper(newNode);
    });

    // debug(csg, [options]) - mark CSG for debug visualization
    // Returns the CSG unchanged but marked for translucent overlay rendering
    m_luaPtr->set_function("debug", [](const CSGNodeWrapper& csg, sol::optional<sol::table> options, sol::this_state L) {
        return csg.debug(options, L);
    });

    // ========================================================================
    // Assembly API
    // ========================================================================

    // part({...}) - create a part
    m_luaPtr->set_function("part", [this](sol::table def, sol::this_state L) -> PartWrapper {
        auto part = std::make_shared<assembly::Part>();

        // Extract geometry (accepts CSGNodeWrapper or PartWrapper)
        if (def["geometry"].valid()) {
            sol::object geomObj = def["geometry"];
            CSGNodeWrapper geom = toCSGNode(geomObj, L);
            part->geometry.type = "csg";
            part->geometry.tree = geom.node;
        }

        // Extract name
        if (def["name"].valid()) {
            part->name = def["name"].get<std::string>();
        }

        // Extract description
        if (def["description"].valid()) {
            part->description = def["description"].get<std::string>();
        }

        // Extract color
        if (def["color"].valid()) {
            sol::table colorTable = def["color"];
            if (colorTable.size() >= 3) {
                part->color[0] = colorTable[1].get<float>();
                part->color[1] = colorTable[2].get<float>();
                part->color[2] = colorTable[3].get<float>();
            }
        }

        // Extract material
        if (def["material"].valid()) {
            part->material = def["material"].get<std::string>();
        }

        // Generate ID and store
        std::string id = m_ctx->generatePartID();
        m_ctx->parts[id] = part;

        if (part->name.empty()) {
            part->name = id;
        }

        return PartWrapper(id, part);
    });

    // assembly({...}) - create an assembly
    // Supports both static table definition and function-based assemblies:
    // Static:   assembly({ parts = {...} })
    // Function: assembly({ timeline = tl, function(t) return {...} end })
    m_luaPtr->set_function("assembly", [this](sol::table def) -> AssemblyWrapper {
        auto asm_ = std::make_shared<assembly::Assembly>();

        // Extract name
        if (def["name"].valid()) {
            asm_->name = def["name"].get<std::string>();
        }

        // Extract description
        if (def["description"].valid()) {
            asm_->description = def["description"].get<std::string>();
        }

        // Extract timeline reference
        if (def["timeline"].valid()) {
            if (def["timeline"].is<std::string>()) {
                asm_->timelineRef = def["timeline"].get<std::string>();
            } else if (def["timeline"].is<TimelineWrapper>()) {
                asm_->timelineRef = def["timeline"].get<TimelineWrapper>().id;
            }
        }

        // Check if this is a function-based assembly
        // Look for a function at index 1 (the first unnamed element in the table)
        sol::object firstElement = def[1];
        if (firstElement.is<sol::function>()) {
            // Function-based assembly - store the function for later evaluation
            sol::function builderFunc = firstElement.as<sol::function>();
            asm_->builderFunc = builderFunc;

            // Generate ID and store
            std::string id = m_ctx->generateAssemblyID();
            m_ctx->assemblies[id] = asm_;

            if (asm_->name.empty()) {
                asm_->name = id;
            }

            return AssemblyWrapper(id, asm_);
        }

        // Static assembly - parse table definition

        // Extract parts array (can contain PartWrapper OR AssemblyWrapper)
        if (def["parts"].valid()) {
            sol::table partsTable = def["parts"];
            for (auto& [_, v] : partsTable) {
                if (v.is<PartWrapper>()) {
                    // Regular part
                    PartWrapper pw = v.as<PartWrapper>();
                    assembly::AssemblyPart ap;
                    ap.partRef = pw.id;
                    ap.transform = pw.transform;
                    asm_->parts.push_back(ap);
                } else if (v.is<AssemblyWrapper>()) {
                    // Sub-assembly used as part - add to subAssemblies instead
                    AssemblyWrapper aw = v.as<AssemblyWrapper>();
                    assembly::AssemblyInstance ai;
                    ai.assemblyRef = aw.id;
                    ai.transform = aw.transform;
                    ai.timeValue = aw.timeValue;
                    asm_->subAssemblies.push_back(ai);
                }
            }
        }

        // Extract subAssemblies array
        if (def["subAssemblies"].valid()) {
            sol::table subAsmTable = def["subAssemblies"];
            for (auto& [_, v] : subAsmTable) {
                if (v.is<AssemblyWrapper>()) {
                    AssemblyWrapper aw = v.as<AssemblyWrapper>();
                    assembly::AssemblyInstance ai;
                    ai.assemblyRef = aw.id;
                    ai.transform = aw.transform;
                    ai.timeValue = aw.timeValue;
                    asm_->subAssemblies.push_back(ai);
                }
            }
        }

        // Generate ID and store
        std::string id = m_ctx->generateAssemblyID();
        m_ctx->assemblies[id] = asm_;

        if (asm_->name.empty()) {
            asm_->name = id;
        }

        return AssemblyWrapper(id, asm_);
    });

    // view(id, {...}) or view(id, part) or view(id, assembly) - create a view
    // Supports multiple signatures:
    //   view("id", { assembly = asm, camera = {...} })  -- table with options
    //   view("id", { part = part, camera = {...} })     -- table with part
    //   view("id", my_part)                             -- shorthand for part
    //   view("id", my_assembly)                         -- shorthand for assembly

    // Handler for table-based view definition (full options)
    auto viewFromTable = [this](const std::string& id, sol::table def) {
        auto view = std::make_shared<assembly::View>();
        view->name = id;

        // Extract name (overrides id if provided)
        if (def["name"].valid()) {
            view->name = def["name"].get<std::string>();
        }

        // Extract description
        if (def["description"].valid()) {
            view->description = def["description"].get<std::string>();
        }

        // Extract assembly reference
        if (def["assembly"].valid()) {
            if (def["assembly"].is<std::string>()) {
                view->assemblyRef = def["assembly"].get<std::string>();
            } else if (def["assembly"].is<AssemblyWrapper>()) {
                view->assemblyRef = def["assembly"].get<AssemblyWrapper>().id;
            }
        }

        // Extract part reference (alternative to assembly)
        if (def["part"].valid()) {
            if (!view->assemblyRef.empty()) {
                throw LuaError("view() cannot have both 'assembly' and 'part' - use one or the other");
            }
            if (def["part"].is<std::string>()) {
                view->partRef = def["part"].get<std::string>();
            } else if (def["part"].is<PartWrapper>()) {
                auto pw = def["part"].get<PartWrapper>();
                view->partRef = pw.id;
                view->partTransform = pw.transform;
            }
        }

        // Extract camera
        if (def["camera"].valid()) {
            sol::table camTable = def["camera"];
            assembly::Camera camera;

            if (camTable["position"].valid()) {
                sol::table pos = camTable["position"];
                camera.position = {pos[1].get<double>(), pos[2].get<double>(), pos[3].get<double>()};
            }
            if (camTable["target"].valid()) {
                sol::table target = camTable["target"];
                camera.target = {target[1].get<double>(), target[2].get<double>(), target[3].get<double>()};
            }
            if (camTable["up"].valid()) {
                sol::table up = camTable["up"];
                camera.up = {up[1].get<double>(), up[2].get<double>(), up[3].get<double>()};
            }
            if (camTable["fov"].valid()) {
                camera.fov = camTable["fov"].get<double>();
            }

            view->camera = camera;
        }

        // Extract timeline time
        if (def["timelineTime"].valid()) {
            view->timelineTime = def["timelineTime"].get<double>();
        }

        // Extract animation playback options
        if (def["loop"].valid()) {
            view->loop = def["loop"].get<bool>();
        }

        if (def["boomerang"].valid()) {
            view->boomerang = def["boomerang"].get<bool>();
        }

        m_ctx->views[id] = view;

        // Set as default view if none set yet
        if (m_ctx->defaultView.empty()) {
            m_ctx->defaultView = id;
        }
    };

    // Handler for part shorthand: view("id", my_part)
    auto viewFromPart = [this](const std::string& id, PartWrapper pw) {
        auto view = std::make_shared<assembly::View>();
        view->name = id;
        view->partRef = pw.id;
        view->partTransform = pw.transform;

        m_ctx->views[id] = view;

        // Set as default view if none set yet
        if (m_ctx->defaultView.empty()) {
            m_ctx->defaultView = id;
        }
    };

    // Handler for assembly shorthand: view("id", my_assembly)
    auto viewFromAssembly = [this](const std::string& id, AssemblyWrapper aw) {
        auto view = std::make_shared<assembly::View>();
        view->name = id;
        view->assemblyRef = aw.id;

        m_ctx->views[id] = view;

        // Set as default view if none set yet
        if (m_ctx->defaultView.empty()) {
            m_ctx->defaultView = id;
        }
    };

    // Register view() with sol::overload for automatic type dispatch
    m_luaPtr->set_function("view", sol::overload(
        viewFromTable,
        viewFromPart,
        viewFromAssembly
    ));

    // setMetadata({...})
    m_luaPtr->set_function("setMetadata", [this](sol::table meta) {
        if (meta["name"].valid()) {
            m_ctx->metadata.name = meta["name"].get<std::string>();
        }
        if (meta["description"].valid()) {
            m_ctx->metadata.description = meta["description"].get<std::string>();
        }
        if (meta["version"].valid()) {
            m_ctx->metadata.version = meta["version"].get<std::string>();
        }
        if (meta["author"].valid()) {
            m_ctx->metadata.author = meta["author"].get<std::string>();
        }
        if (meta["units"].valid()) {
            m_ctx->metadata.units = meta["units"].get<std::string>();
        }
    });

    // setDefaultView(viewId)
    m_luaPtr->set_function("setDefaultView", [this](const std::string& viewId) {
        m_ctx->defaultView = viewId;
    });

    // ========================================================================
    // Timeline API
    // ========================================================================

    // timeline({...}) - create a timeline from a table definition
    // The ID is auto-generated, and name can be specified in the table
    m_luaPtr->set_function("timeline", [this](sol::table def) -> TimelineWrapper {
        auto timeline = std::make_shared<assembly::Timeline>();

        // Generate ID
        std::string id = m_ctx->generateTimelineID();

        if (def["name"].valid()) {
            timeline->name = def["name"].get<std::string>();
        } else {
            timeline->name = id;
        }

        if (def["description"].valid()) {
            timeline->description = def["description"].get<std::string>();
        }

        if (def["duration"].valid()) {
            timeline->duration = def["duration"].get<double>();
        }

        if (def["playbackRate"].valid()) {
            timeline->playbackRate = def["playbackRate"].get<double>();
        }

        // Extract stages (can be StageBuilder or table)
        if (def["stages"].valid()) {
            sol::table stagesTable = def["stages"];
            for (auto& [_, v] : stagesTable) {
                if (v.is<StageBuilder>()) {
                    // Fluent builder pattern: stage("extend", 0, 1.5):interp(0, 1):easing("ease-out")
                    StageBuilder sb = v.as<StageBuilder>();
                    timeline->stages.push_back(sb.stage);
                } else if (v.is<sol::table>()) {
                    // Old table syntax: {name = "extend", startTime = 0, ...}
                    sol::table stageTable = v.as<sol::table>();
                    assembly::TimelineStage stage;

                    if (stageTable["name"].valid()) {
                        stage.name = stageTable["name"].get<std::string>();
                    }
                    if (stageTable["startTime"].valid()) {
                        stage.startTime = stageTable["startTime"].get<double>();
                    }
                    if (stageTable["endTime"].valid()) {
                        stage.endTime = stageTable["endTime"].get<double>();
                    }
                    if (stageTable["fromValue"].valid()) {
                        stage.fromValue = stageTable["fromValue"].get<double>();
                    }
                    if (stageTable["toValue"].valid()) {
                        stage.toValue = stageTable["toValue"].get<double>();
                    }
                    if (stageTable["easing"].valid()) {
                        stage.easing = stageTable["easing"].get<std::string>();
                    }

                    timeline->stages.push_back(stage);
                }
            }
        }

        m_ctx->timelines[id] = timeline;
        return TimelineWrapper(id, timeline);
    });
}

} // namespace paracad::lua

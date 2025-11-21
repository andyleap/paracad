#pragma once

#include <string>
#include <vector>
#include <map>
#include <variant>
#include <optional>
#include <memory>
#include <array>
#include <any>
#include <cmath>

namespace paracad::assembly {

/// Transform represents a 3D transformation stored as a 4x4 matrix (column-major)
/// This allows proper composition of multiple transforms in sequence
struct Transform {
    // 4x4 matrix stored in column-major order (compatible with GLM)
    // Default is identity matrix
    std::array<double, 16> matrix = {
        1, 0, 0, 0,  // column 0
        0, 1, 0, 0,  // column 1
        0, 0, 1, 0,  // column 2
        0, 0, 0, 1   // column 3
    };

    /// Create identity transform
    static Transform identity() {
        return Transform{};
    }

    /// Create translation transform
    static Transform fromTranslate(double x, double y, double z) {
        Transform t;
        t.matrix[12] = x;
        t.matrix[13] = y;
        t.matrix[14] = z;
        return t;
    }

    /// Create rotation transform from Euler angles (degrees, applied as Z * Y * X)
    static Transform fromRotate(double rx, double ry, double rz) {
        Transform t;
        // Convert to radians
        const double PI = 3.14159265358979323846;
        double radX = rx * PI / 180.0;
        double radY = ry * PI / 180.0;
        double radZ = rz * PI / 180.0;

        double cx = std::cos(radX), sx = std::sin(radX);
        double cy = std::cos(radY), sy = std::sin(radY);
        double cz = std::cos(radZ), sz = std::sin(radZ);

        // Combined rotation matrix (Z * Y * X order)
        t.matrix[0]  = cy * cz;
        t.matrix[1]  = cy * sz;
        t.matrix[2]  = -sy;
        t.matrix[3]  = 0;

        t.matrix[4]  = sx * sy * cz - cx * sz;
        t.matrix[5]  = sx * sy * sz + cx * cz;
        t.matrix[6]  = sx * cy;
        t.matrix[7]  = 0;

        t.matrix[8]  = cx * sy * cz + sx * sz;
        t.matrix[9]  = cx * sy * sz - sx * cz;
        t.matrix[10] = cx * cy;
        t.matrix[11] = 0;

        t.matrix[12] = 0;
        t.matrix[13] = 0;
        t.matrix[14] = 0;
        t.matrix[15] = 1;

        return t;
    }

    /// Create uniform scale transform
    static Transform fromScale(double s) {
        Transform t;
        t.matrix[0] = s;
        t.matrix[5] = s;
        t.matrix[10] = s;
        return t;
    }

    /// Create non-uniform scale transform
    static Transform fromScale(double sx, double sy, double sz) {
        Transform t;
        t.matrix[0] = sx;
        t.matrix[5] = sy;
        t.matrix[10] = sz;
        return t;
    }

    /// Compose this transform with another (this * other)
    /// The result applies 'other' first, then 'this'
    Transform compose(const Transform& other) const {
        Transform result;
        // Matrix multiplication (column-major)
        for (int col = 0; col < 4; ++col) {
            for (int row = 0; row < 4; ++row) {
                double sum = 0;
                for (int k = 0; k < 4; ++k) {
                    sum += matrix[k * 4 + row] * other.matrix[col * 4 + k];
                }
                result.matrix[col * 4 + row] = sum;
            }
        }
        return result;
    }

    /// Apply a translation to this transform
    /// For chaining like :rotate():translate(), translate is applied AFTER rotate
    /// Matrix order: newTransform * this (so translate moves the already-transformed object)
    Transform translate(double x, double y, double z) const {
        return fromTranslate(x, y, z).compose(*this);
    }

    /// Apply a rotation to this transform
    /// For chaining like :translate():rotate(), rotate is applied AFTER translate
    /// Matrix order: newTransform * this
    Transform rotate(double rx, double ry, double rz) const {
        return fromRotate(rx, ry, rz).compose(*this);
    }

    /// Apply a uniform scale to this transform
    /// Matrix order: newTransform * this
    Transform scale(double s) const {
        return fromScale(s).compose(*this);
    }

    /// Apply a non-uniform scale to this transform
    /// Matrix order: newTransform * this
    Transform scale(double sx, double sy, double sz) const {
        return fromScale(sx, sy, sz).compose(*this);
    }

    /// Create Transform from a column-major 4x4 matrix array
    static Transform fromMatrix(const std::array<double, 16>& mat) {
        Transform t;
        t.matrix = mat;
        return t;
    }
};

/// Debug visualization options for a CSG node
struct DebugOptions {
    std::array<float, 3> color = {1.0f, 0.5f, 0.0f};  // Default orange
    float alpha = 0.3f;                                 // Default 30% opacity
};

/// Source location for tracing CSG nodes back to Lua code
struct SourceLocation {
    int line = -1;              // 1-based line number (-1 = unknown)
    std::string funcName;       // Function name: "box", "translate", "subtract", etc.
    std::string source;         // Source chunk name (e.g., filename)
};

/// CSGNode represents a node in a CSG tree (primitives or operations)
struct CSGNode {
    // Primitive specification
    std::string primitive;  // "box", "sphere", "cylinder", "cone", "torus"
    std::map<std::string, std::variant<double, int, std::vector<double>>> params;

    // Operation specification
    std::string operation;  // "union", "subtract", "intersect", "inverse"
    std::shared_ptr<CSGNode> left;
    std::shared_ptr<CSGNode> right;
    std::shared_ptr<CSGNode> child;  // For unary operations like "inverse"

    // Transform specification
    std::optional<Transform> transform;

    // Debug visualization (optional)
    std::optional<DebugOptions> debugInfo;  // If set, this node should be rendered as debug overlay

    // Source location tracking for editor integration
    // Full Lua call stack at creation time
    // [0] = innermost (definition site), [n] = outermost (call site)
    std::vector<SourceLocation> sourceStack;
};

/// Camera represents a camera configuration
struct Camera {
    std::array<double, 3> position = {100, 100, 100};
    std::array<double, 3> target = {0, 0, 0};
    std::array<double, 3> up = {0, 0, 1};
    double fov = 45.0;
};

/// Geometry defines how a part's 3D geometry is specified
struct Geometry {
    std::string type;  // "csg", "stl", "script"
    std::shared_ptr<CSGNode> tree;  // For type="csg"
    std::string file;   // For type="stl"
    std::string code;   // For type="script" (future)
};

/// Part represents a single CAD part with geometry and metadata
struct Part {
    std::string name;
    std::string description;
    Geometry geometry;
    std::optional<Transform> printOrientation;
    std::array<float, 3> color = {0.7f, 0.7f, 0.7f};  // RGB 0.0-1.0
    std::string material;
    std::map<std::string, std::string> exports;  // format -> filepath
};

/// ViewPart represents a part in a print layout view
struct ViewPart {
    std::string partRef;
    bool usePrintOrientation = false;
    std::optional<Transform> transform;
};

/// AssemblyPart represents a part instance in an assembly
struct AssemblyPart {
    std::string partRef;  // Reference to part ID
    std::optional<Transform> transform;
    std::optional<bool> visible;  // nullopt = true

    bool isVisible() const {
        return !visible.has_value() || visible.value();
    }
};

/// TimelineStage represents a single interpolated variable over a time range
struct TimelineStage {
    std::string name;      // Stage variable name
    double startTime = 0;
    double endTime = 1;
    double fromValue = 0;
    double toValue = 1;
    std::string easing = "linear";  // "linear", "ease-in", "ease-out", "ease-in-out"
    std::string nestedTimelineRef;  // For nested timelines
};

/// Timeline represents a time-based animation with multiple stages
struct Timeline {
    std::string name;
    std::string description;
    double duration = 1.0;
    std::vector<TimelineStage> stages;
    double playbackRate = 1.0;
};

/// AssemblyInstance represents a sub-assembly instance
struct AssemblyInstance {
    std::string assemblyRef;  // Reference to assembly ID
    std::optional<Transform> transform;
    std::optional<double> timeValue;  // Fixed time value for sub-assembly's timeline
};

/// Assembly represents a collection of parts and sub-assemblies with transforms
struct Assembly {
    std::string name;
    std::string description;
    std::vector<AssemblyPart> parts;
    std::vector<AssemblyInstance> subAssemblies;
    std::string timelineRef;  // Reference to Timeline ID

    // For function-based assemblies
    // This is populated during Lua compilation and used at scene-building time
    // Stored as std::any to avoid sol2 header dependency here
    std::any builderFunc;  // Contains sol::function if set

    bool hasBuilderFunc() const {
        return builderFunc.has_value();
    }
};

/// View represents a viewing configuration
struct View {
    std::string name;
    std::string description;
    std::string assemblyRef;  // Assembly to display (mutually exclusive with partRef)
    std::string partRef;      // Part to display directly (mutually exclusive with assemblyRef)
    std::optional<Transform> partTransform;  // Transform for part-based views
    std::optional<Camera> camera;
    std::map<std::string, Transform> transformOverrides;
    std::map<std::string, bool> visibilityOverrides;
    std::array<float, 3> backgroundColor = {0.15f, 0.15f, 0.15f};
    std::array<float, 3> lightDirection = {1.0f, 1.0f, 1.0f};

    // For print layout views
    std::vector<ViewPart> parts;

    // Fixed time position for assembly timeline
    double timelineTime = 0;

    // Animation playback control
    bool loop = false;       // Loop the animation
    bool boomerang = false;  // Play forward then reverse (ping-pong)

    /// Returns true if this view references an assembly
    bool hasAssembly() const { return !assemblyRef.empty(); }

    /// Returns true if this view references a part directly
    bool hasPart() const { return !partRef.empty(); }

    /// Returns true if this view has any content to display
    bool hasContent() const { return hasAssembly() || hasPart(); }
};

/// Metadata contains information about the assembly file
struct Metadata {
    std::string name;
    std::string description;
    std::string version;
    std::string author;
    std::string created;  // ISO 8601 timestamp
    std::string units = "mm";  // "mm", "cm", "in"
};

/// AssemblyFile represents the root structure of a ParaCAD assembly
struct AssemblyFile {
    // IMPORTANT: luaState must be declared BEFORE assemblies!
    // C++ destroys members in reverse order of declaration.
    // Assembly::builderFunc contains sol::function which needs the Lua state
    // to be alive when it's destroyed (to call luaL_unref).
    // By declaring luaState first, it will be destroyed LAST.
    std::any luaState;  // Contains shared_ptr<sol::state> if set

    std::string schema;
    Metadata metadata;
    std::map<std::string, std::shared_ptr<Part>> parts;
    std::map<std::string, std::shared_ptr<Assembly>> assemblies;
    std::map<std::string, std::shared_ptr<View>> views;
    std::map<std::string, std::shared_ptr<Timeline>> timelines;
    std::string defaultView;

    bool hasLuaState() const {
        return luaState.has_value();
    }
};

} // namespace paracad::assembly

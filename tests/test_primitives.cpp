#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <paracad/primitives/primitives.hpp>
#include <paracad/csg/csg.hpp>
#include <cmath>

using namespace paracad::geom;
using namespace paracad::primitives;
using namespace paracad::csg;

// Helper to check all polygons are triangles
bool allTriangles(const std::vector<Polygon>& polygons) {
    for (const auto& p : polygons) {
        if (p.vertices.size() != 3) {
            return false;
        }
    }
    return true;
}

// Helper to check no degenerate triangles (all vertices distinct)
bool noDegenerate(const std::vector<Polygon>& polygons) {
    for (const auto& p : polygons) {
        if (p.vertices.size() < 3) return false;

        // Check all vertices are distinct
        const auto& v0 = p.vertices[0].pos;
        const auto& v1 = p.vertices[1].pos;
        const auto& v2 = p.vertices[2].pos;

        if (v0.equals(v1) || v1.equals(v2) || v0.equals(v2)) {
            return false;
        }
    }
    return true;
}

// Helper to check all normals are unit vectors
bool allNormalsUnit(const std::vector<Polygon>& polygons) {
    for (const auto& p : polygons) {
        for (const auto& v : p.vertices) {
            double len = v.normal.length();
            if (std::abs(len - 1.0) > 1e-6) {
                return false;
            }
        }
    }
    return true;
}

// ============================================================================
// Box/Cube Tests
// ============================================================================

TEST_CASE("Box creates 12 triangles", "[primitives][box]") {
    auto polygons = box(2.0, 3.0, 4.0);

    CHECK(polygons.size() == 12);  // 2 triangles per face * 6 faces
    CHECK(allTriangles(polygons));
    CHECK(noDegenerate(polygons));
    CHECK(allNormalsUnit(polygons));
}

TEST_CASE("Box centered at custom position", "[primitives][box]") {
    Vector3 center{10, 20, 30};
    auto polygons = box(2.0, 2.0, 2.0, center);

    CHECK(polygons.size() == 12);

    // Check that all vertices are around the center
    for (const auto& p : polygons) {
        for (const auto& v : p.vertices) {
            CHECK(v.pos.x >= 9.0);
            CHECK(v.pos.x <= 11.0);
            CHECK(v.pos.y >= 19.0);
            CHECK(v.pos.y <= 21.0);
            CHECK(v.pos.z >= 29.0);
            CHECK(v.pos.z <= 31.0);
        }
    }
}

TEST_CASE("Cube creates unit cube", "[primitives][cube]") {
    auto polygons = cube(1.0);

    CHECK(polygons.size() == 12);
    CHECK(allTriangles(polygons));

    // Check bounds are -0.5 to 0.5
    for (const auto& p : polygons) {
        for (const auto& v : p.vertices) {
            CHECK(v.pos.x >= -0.5 - 1e-9);
            CHECK(v.pos.x <= 0.5 + 1e-9);
            CHECK(v.pos.y >= -0.5 - 1e-9);
            CHECK(v.pos.y <= 0.5 + 1e-9);
            CHECK(v.pos.z >= -0.5 - 1e-9);
            CHECK(v.pos.z <= 0.5 + 1e-9);
        }
    }
}

// ============================================================================
// Sphere Tests
// ============================================================================

TEST_CASE("Sphere creates correct number of triangles", "[primitives][sphere]") {
    // For stacks=4, slices=8:
    // - Top cap: slices triangles = 8
    // - Middle bands: (stacks-2) * slices * 2 = 2 * 8 * 2 = 32
    // - Bottom cap: slices triangles = 8
    // Total: 8 + 32 + 8 = 48
    auto polygons = sphere(1.0, 4, 8);

    // Each band creates 2 triangles per slice, poles create 1 per slice
    // stacks=4: top pole (8 tri) + 2 middle bands (32 tri) + bottom pole (8 tri) = 48
    CHECK(polygons.size() == 48);
    CHECK(allTriangles(polygons));
    CHECK(noDegenerate(polygons));
}

TEST_CASE("Sphere handles poles correctly (no degenerate triangles)", "[primitives][sphere]") {
    auto polygons = sphere(1.0, 8, 16);

    // Check all triangles are valid (no duplicate vertices)
    CHECK(noDegenerate(polygons));
    CHECK(allNormalsUnit(polygons));
}

TEST_CASE("Sphere minimum segments are enforced", "[primitives][sphere]") {
    // Even with very low values, should get valid geometry
    auto polygons = sphere(1.0, 1, 2);  // Will be clamped to stacks=2, slices=3

    CHECK_FALSE(polygons.empty());
    CHECK(allTriangles(polygons));
}

TEST_CASE("Sphere all vertices on sphere surface", "[primitives][sphere]") {
    double radius = 2.5;
    auto polygons = sphere(radius, 8, 16);

    for (const auto& p : polygons) {
        for (const auto& v : p.vertices) {
            double dist = v.pos.length();
            CHECK(std::abs(dist - radius) < 1e-9);
        }
    }
}

// ============================================================================
// Cylinder Tests
// ============================================================================

TEST_CASE("Cylinder creates correct structure", "[primitives][cylinder]") {
    auto polygons = cylinder(1.0, 2.0, 8);

    // Per slice: 2 side triangles + 1 bottom + 1 top = 4
    // Total: 4 * 8 = 32
    CHECK(polygons.size() == 32);
    CHECK(allTriangles(polygons));
    CHECK(noDegenerate(polygons));
}

TEST_CASE("Cylinder between arbitrary points", "[primitives][cylinder]") {
    Vector3 start{0, 0, 0};
    Vector3 end{1, 1, 1};
    auto polygons = cylinderBetween(start, end, 0.5, 8);

    CHECK(polygons.size() == 32);
    CHECK(allTriangles(polygons));
}

TEST_CASE("Cylinder minimum slices enforced", "[primitives][cylinder]") {
    auto polygons = cylinder(1.0, 2.0, 1);  // Will be clamped to 3

    CHECK_FALSE(polygons.empty());
    CHECK(allTriangles(polygons));
}

// ============================================================================
// Cone Tests
// ============================================================================

TEST_CASE("Frustum creates correct structure", "[primitives][cone]") {
    // Frustum with both radii > 0
    auto polygons = cone(1.0, 0.5, 2.0, 8);

    // Per slice: 2 side triangles + 1 bottom + 1 top = 4
    // Total: 4 * 8 = 32
    CHECK(polygons.size() == 32);
    CHECK(allTriangles(polygons));
    CHECK(noDegenerate(polygons));
}

TEST_CASE("True cone (topRadius=0) handles apex correctly", "[primitives][cone]") {
    auto polygons = cone(1.0, 0.0, 2.0, 8);

    // Per slice: 1 side triangle + 1 bottom cap = 2
    // Total: 2 * 8 = 16
    CHECK(polygons.size() == 16);
    CHECK(allTriangles(polygons));
    CHECK(noDegenerate(polygons));
}

TEST_CASE("Inverted cone (bottomRadius=0) handles apex correctly", "[primitives][cone]") {
    auto polygons = cone(0.0, 1.0, 2.0, 8);

    // Per slice: 1 side triangle + 1 top cap = 2
    // Total: 2 * 8 = 16
    CHECK(polygons.size() == 16);
    CHECK(allTriangles(polygons));
    CHECK(noDegenerate(polygons));
}

TEST_CASE("Cone with equal radii is like cylinder", "[primitives][cone]") {
    double r = 1.0;
    auto conePolys = cone(r, r, 2.0, 8);
    auto cylPolys = cylinder(r, 2.0, 8);

    // Should have same number of polygons
    CHECK(conePolys.size() == cylPolys.size());
}

// ============================================================================
// Torus Tests
// ============================================================================

TEST_CASE("Torus creates correct number of triangles", "[primitives][torus]") {
    int major = 8;
    int minor = 6;
    auto polygons = torus(2.0, 0.5, major, minor);

    // Expected: majorSegments * minorSegments * 2 = 8 * 6 * 2 = 96
    CHECK(polygons.size() == static_cast<size_t>(major * minor * 2));
    CHECK(allTriangles(polygons));
    CHECK(noDegenerate(polygons));
}

TEST_CASE("Torus no degenerate geometry", "[primitives][torus]") {
    auto polygons = torus(2.0, 0.5, 16, 12);

    // Unlike sphere, torus has no poles - all vertices should be distinct
    CHECK(noDegenerate(polygons));
    CHECK(allNormalsUnit(polygons));
}

TEST_CASE("Torus minimum segments enforced", "[primitives][torus]") {
    auto polygons = torus(2.0, 0.5, 1, 1);  // Will be clamped to 3, 3

    // 3 * 3 * 2 = 18
    CHECK(polygons.size() == 18);
    CHECK(allTriangles(polygons));
}

TEST_CASE("Torus centered at custom position", "[primitives][torus]") {
    Vector3 center{5, 10, 15};
    double majorR = 2.0;
    double minorR = 0.5;
    auto polygons = torus(majorR, minorR, 8, 6, center);

    // Check vertices are around the center
    for (const auto& p : polygons) {
        for (const auto& v : p.vertices) {
            // Distance from center in XY plane should be around majorR
            double dx = v.pos.x - center.x;
            double dy = v.pos.y - center.y;
            double xyDist = std::sqrt(dx * dx + dy * dy);

            // Should be within majorR ± minorR
            CHECK(xyDist >= majorR - minorR - 1e-9);
            CHECK(xyDist <= majorR + minorR + 1e-9);

            // Z should be within minorR of center
            CHECK(std::abs(v.pos.z - center.z) <= minorR + 1e-9);
        }
    }
}

// ============================================================================
// CSG Integration Tests
// ============================================================================

TEST_CASE("Primitives work with CSG operations", "[primitives][csg]") {
    SECTION("Box union") {
        CSG box1(box(1.0, 1.0, 1.0));
        CSG box2(box(1.0, 1.0, 1.0, Vector3{0.5, 0, 0}));

        auto result = box1.unionWith(box2);
        CHECK_FALSE(result.empty());
    }

    SECTION("Sphere subtraction") {
        CSG cubeObj(cube(2.0));
        CSG sphereObj(sphere(1.0, 8, 16));

        auto result = cubeObj.subtract(sphereObj);
        CHECK_FALSE(result.empty());
    }

    SECTION("Cylinder intersection") {
        CSG cyl1(cylinder(1.0, 3.0, 16));
        CSG cyl2(cylinder(1.0, 3.0, 16));

        auto result = cyl1.intersect(cyl2);
        CHECK_FALSE(result.empty());
    }
}

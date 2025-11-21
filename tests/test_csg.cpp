#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <paracad/csg/csg.hpp>
#include <paracad/primitives/primitives.hpp>

using namespace paracad::geom;
using namespace paracad::csg;

// Helper to count triangles in a CSG
int countTriangles(const CSG& csg) {
    int count = 0;
    for (const auto& poly : csg.polygons()) {
        if (poly.vertices.size() == 3) {
            count++;
        }
    }
    return count;
}

// Helper to verify all polygons are triangles
bool allTriangles(const CSG& csg) {
    for (const auto& poly : csg.polygons()) {
        if (poly.vertices.size() != 3) {
            return false;
        }
    }
    return true;
}

// Helper to create a cube using Manifold's built-in primitive
// This guarantees a valid manifold mesh
CSG makeCube(double size = 1.0) {
    return CSG::Cube(size);
}

TEST_CASE("CSG new", "[csg]") {
    // Create a cube using Manifold's factory method
    // Note: Manifold requires closed, watertight meshes - single triangles are not valid
    auto csg = CSG::Cube(1.0);

    // A unit cube has 12 triangles (2 per face * 6 faces)
    CHECK(csg.polygons().size() == 12);
}

TEST_CASE("CSG clone", "[csg]") {
    auto original = makeCube(1.0);
    auto clone = original.clone();

    CHECK(clone.polygons().size() == original.polygons().size());
}

TEST_CASE("CSG inverse", "[csg]") {
    auto cube = makeCube(1.0);
    auto inverted = cube.inverse();

    // Should have same number of polygons
    CHECK(inverted.polygons().size() == cube.polygons().size());
}

TEST_CASE("CSG triangulate", "[csg]") {
    auto cube = makeCube(1.0);

    // Cube should already be triangular
    REQUIRE(allTriangles(cube));

    auto triangulated = cube.triangulate();

    // All polygons should be triangles
    CHECK(allTriangles(triangulated));

    // Should have at least as many polygons as original
    CHECK(triangulated.polygons().size() >= cube.polygons().size());
}

TEST_CASE("CSG union two cubes", "[csg]") {
    auto cube1 = makeCube(1.0);
    auto cube2 = makeCube(1.0);

    // Union of two identical cubes (perfectly overlapping)
    auto result = cube1.unionWith(cube2);

    CHECK_FALSE(result.empty());

    // Result should have triangular polygons
    CHECK(allTriangles(result));
}

TEST_CASE("CSG subtract cube from cube", "[csg]") {
    auto cube1 = makeCube(2.0);  // Larger cube
    auto cube2 = makeCube(1.0);  // Smaller cube

    auto result = cube1.subtract(cube2);

    CHECK_FALSE(result.empty());

    // Result should have triangular polygons
    CHECK(allTriangles(result));

    // Subtracting a smaller cube should leave some polygons
    CHECK(result.polygons().size() > 0);
}

TEST_CASE("CSG intersect two cubes", "[csg]") {
    auto cube1 = makeCube(1.0);
    auto cube2 = makeCube(1.0);

    // Intersecting identical cubes should give back a cube
    auto result = cube1.intersect(cube2);

    CHECK_FALSE(result.empty());

    // Result should have triangular polygons
    CHECK(allTriangles(result));
}

TEST_CASE("CSG union with empty", "[csg]") {
    auto cube = makeCube(1.0);
    CSG empty;

    auto result = cube.unionWith(empty);

    // Should still have the cube's polygons
    CHECK_FALSE(result.empty());
}

TEST_CASE("CSG triangulate already triangular", "[csg]") {
    auto cube = makeCube(1.0);

    // Cube should already be triangular
    REQUIRE(allTriangles(cube));

    size_t originalCount = cube.polygons().size();

    // Triangulating should not change the count
    auto triangulated = cube.triangulate();

    CHECK(triangulated.polygons().size() == originalCount);
}

TEST_CASE("CSG empty operations", "[csg]") {
    CSG empty1;
    CSG empty2;

    // These should not crash
    auto union_result = empty1.unionWith(empty2);
    auto subtract_result = empty1.subtract(empty2);
    auto intersect_result = empty1.intersect(empty2);

    CHECK(union_result.empty());
    CHECK(subtract_result.empty());
    CHECK(intersect_result.empty());
}

TEST_CASE("CSG polygons accessor", "[csg]") {
    auto cube = makeCube(1.0);
    const auto& polys = cube.polygons();

    CHECK_FALSE(polys.empty());

    // Verify all polygons have vertices
    for (const auto& poly : polys) {
        CHECK(poly.vertices.size() >= 3);
    }
}

TEST_CASE("CSG size and empty", "[csg]") {
    CSG empty;
    CHECK(empty.empty());
    CHECK(empty.size() == 0);

    auto cube = makeCube(1.0);
    CHECK_FALSE(cube.empty());
    CHECK(cube.size() == 12);  // 2 triangles per face * 6 faces
}

TEST_CASE("CSG mesh validation - box minus cylinder (coplanar)", "[csg][manifold]") {
    // This was a known issue with BSP - coplanar faces caused non-manifold edges
    // With Manifold library, this should always be watertight
    auto boxPolys = paracad::primitives::box(20, 20, 20);
    CSG box(boxPolys);

    auto cylPolys = paracad::primitives::cylinder(5, 20, 32);
    CSG cyl(cylPolys);

    auto result = box.subtract(cyl);

    // Validate the mesh
    auto validation = result.validate();

    INFO("Total triangles: " << validation.totalTriangles);
    INFO("Total edges: " << validation.totalEdges);
    INFO("Manifold edges: " << validation.manifoldEdges);
    INFO("Boundary edges: " << validation.boundaryEdges);
    INFO("Non-manifold edges: " << validation.nonManifoldEdges);

    // Manifold library guarantees watertight output
    CHECK(validation.isWatertight());
    CHECK(validation.isManifold());
}

TEST_CASE("CSG mesh validation - box minus cylinder (non-coplanar)", "[csg][manifold]") {
    // Same test but with cylinder taller than box
    auto boxPolys = paracad::primitives::box(20, 20, 20);
    CSG box(boxPolys);

    // Cylinder is taller (height=30) so it extends through the box
    auto cylPolys = paracad::primitives::cylinder(5, 30, 32);
    CSG cyl(cylPolys);

    auto result = box.subtract(cyl);

    // Validate the mesh
    auto validation = result.validate();

    INFO("Total triangles: " << validation.totalTriangles);
    INFO("Total edges: " << validation.totalEdges);
    INFO("Manifold edges: " << validation.manifoldEdges);
    INFO("Boundary edges: " << validation.boundaryEdges);
    INFO("Non-manifold edges: " << validation.nonManifoldEdges);

    CHECK(validation.isWatertight());
    CHECK(validation.isManifold());
}

TEST_CASE("CSG mesh validation - cube minus cube", "[csg][manifold]") {
    // Simple case: two cubes
    auto cube1 = makeCube(2.0);
    auto cube2Polys = paracad::primitives::box(1, 1, 3);  // Smaller, extends through
    CSG cube2(cube2Polys);

    auto result = cube1.subtract(cube2);

    auto validation = result.validate();

    INFO("Total triangles: " << validation.totalTriangles);
    INFO("Total edges: " << validation.totalEdges);
    INFO("Manifold edges: " << validation.manifoldEdges);
    INFO("Boundary edges: " << validation.boundaryEdges);
    INFO("Non-manifold edges: " << validation.nonManifoldEdges);

    CHECK(validation.isWatertight());
    CHECK(validation.isManifold());
}

TEST_CASE("CSG mesh validation - basic primitives", "[csg][manifold]") {
    // Test that basic primitives are manifold
    SECTION("box") {
        auto boxPolys = paracad::primitives::box(10, 10, 10);
        CSG box(boxPolys);
        auto validation = box.validate();

        INFO("Boundary edges: " << validation.boundaryEdges);
        INFO("Non-manifold edges: " << validation.nonManifoldEdges);

        CHECK(validation.isWatertight());
        CHECK(validation.isManifold());
    }

    SECTION("cylinder") {
        auto cylPolys = paracad::primitives::cylinder(5, 10, 32);
        CSG cyl(cylPolys);
        auto validation = cyl.validate();

        INFO("Boundary edges: " << validation.boundaryEdges);
        INFO("Non-manifold edges: " << validation.nonManifoldEdges);

        CHECK(validation.isWatertight());
        CHECK(validation.isManifold());
    }
}

TEST_CASE("CSG Manifold factory methods", "[csg][manifold]") {
    // Test the new static factory methods that use Manifold directly
    SECTION("Box") {
        auto box = CSG::Box(10, 20, 30);
        CHECK_FALSE(box.empty());

        auto validation = box.validate();
        CHECK(validation.isWatertight());
        CHECK(validation.isManifold());
    }

    SECTION("Cube") {
        auto cube = CSG::Cube(15);
        CHECK_FALSE(cube.empty());

        auto validation = cube.validate();
        CHECK(validation.isWatertight());
        CHECK(validation.isManifold());
    }

    SECTION("Sphere") {
        auto sphere = CSG::Sphere(10);
        CHECK_FALSE(sphere.empty());

        auto validation = sphere.validate();
        CHECK(validation.isWatertight());
        CHECK(validation.isManifold());
    }

    SECTION("Cylinder") {
        auto cylinder = CSG::Cylinder(5, 20);
        CHECK_FALSE(cylinder.empty());

        auto validation = cylinder.validate();
        CHECK(validation.isWatertight());
        CHECK(validation.isManifold());
    }

    SECTION("Cone") {
        auto cone = CSG::Cone(10, 5, 20);
        CHECK_FALSE(cone.empty());

        auto validation = cone.validate();
        CHECK(validation.isWatertight());
        CHECK(validation.isManifold());
    }
}

TEST_CASE("CSG Manifold boolean operations always manifold", "[csg][manifold]") {
    // The key test: boolean operations should always produce manifold output
    SECTION("box minus cylinder") {
        auto box = CSG::Box(20, 20, 20);
        auto cyl = CSG::Cylinder(5, 30);  // Extends through box

        auto result = box.subtract(cyl);

        auto validation = result.validate();
        CHECK(validation.isWatertight());
        CHECK(validation.isManifold());
    }

    SECTION("two spheres intersect") {
        auto sphere1 = CSG::Sphere(10);
        auto sphere2 = CSG::Sphere(10).translate(8, 0, 0);  // Overlapping

        auto result = sphere1.intersect(sphere2);

        auto validation = result.validate();
        CHECK(validation.isWatertight());
        CHECK(validation.isManifold());
    }

    SECTION("union of multiple shapes") {
        auto box = CSG::Box(10, 10, 10);
        auto cyl = CSG::Cylinder(3, 20);
        auto sphere = CSG::Sphere(6);

        auto result = box.unionWith(cyl).unionWith(sphere);

        auto validation = result.validate();
        CHECK(validation.isWatertight());
        CHECK(validation.isManifold());
    }
}

TEST_CASE("CSG transforms", "[csg][manifold]") {
    auto box = CSG::Box(10, 10, 10);

    SECTION("translate") {
        auto translated = box.translate(5, 10, 15);
        CHECK_FALSE(translated.empty());
        // Should still be manifold after transform
        CHECK(translated.validate().isManifold());
    }

    SECTION("rotate") {
        auto rotated = box.rotate(45, 30, 60);
        CHECK_FALSE(rotated.empty());
        CHECK(rotated.validate().isManifold());
    }

    SECTION("scale uniform") {
        auto scaled = box.scale(2.0);
        CHECK_FALSE(scaled.empty());
        CHECK(scaled.validate().isManifold());
    }

    SECTION("scale non-uniform") {
        auto scaled = box.scale(1.0, 2.0, 0.5);
        CHECK_FALSE(scaled.empty());
        CHECK(scaled.validate().isManifold());
    }

    SECTION("mirror") {
        auto mirrored = box.mirror(1, 0, 0);
        CHECK_FALSE(mirrored.empty());
        CHECK(mirrored.validate().isManifold());
    }
}

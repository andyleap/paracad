#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <paracad/geom/geom.hpp>

using namespace paracad::geom;

// Helper to create a simple polygon from positions (normals pointing +Z)
Polygon makePolygon(std::initializer_list<Vector3> positions) {
    std::vector<Vertex> verts;
    verts.reserve(positions.size());
    Vector3 normal{0, 0, 1};
    for (const auto& pos : positions) {
        verts.emplace_back(pos, normal);
    }
    return Polygon(std::move(verts));
}

TEST_CASE("Triangulate degenerate polygons", "[triangulate]") {
    SECTION("empty polygon returns empty") {
        Polygon poly;
        auto triangles = triangulatePolygon(poly);
        CHECK(triangles.empty());
    }

    SECTION("2-vertex polygon returns empty") {
        auto poly = makePolygon({{0, 0, 0}, {1, 0, 0}});
        auto triangles = triangulatePolygon(poly);
        CHECK(triangles.empty());
    }

    SECTION("triangle returns itself") {
        auto poly = makePolygon({{0, 0, 0}, {1, 0, 0}, {0.5, 1, 0}});
        auto triangles = triangulatePolygon(poly);
        REQUIRE(triangles.size() == 1);
        CHECK(triangles[0].vertices.size() == 3);
    }
}

TEST_CASE("Triangulate convex polygons", "[triangulate]") {
    SECTION("square becomes 2 triangles") {
        auto poly = makePolygon({
            {0, 0, 0},
            {1, 0, 0},
            {1, 1, 0},
            {0, 1, 0}
        });
        auto triangles = triangulatePolygon(poly);
        REQUIRE(triangles.size() == 2);
        for (const auto& tri : triangles) {
            CHECK(tri.vertices.size() == 3);
        }
    }

    SECTION("pentagon becomes 3 triangles") {
        // Regular pentagon
        auto poly = makePolygon({
            {0.0, 1.0, 0},
            {-0.951, 0.309, 0},
            {-0.588, -0.809, 0},
            {0.588, -0.809, 0},
            {0.951, 0.309, 0}
        });
        auto triangles = triangulatePolygon(poly);
        REQUIRE(triangles.size() == 3);
    }

    SECTION("hexagon becomes 4 triangles") {
        // Regular hexagon
        auto poly = makePolygon({
            {1, 0, 0},
            {0.5, 0.866, 0},
            {-0.5, 0.866, 0},
            {-1, 0, 0},
            {-0.5, -0.866, 0},
            {0.5, -0.866, 0}
        });
        auto triangles = triangulatePolygon(poly);
        REQUIRE(triangles.size() == 4);
    }
}

TEST_CASE("Triangulate concave polygons", "[triangulate]") {
    SECTION("L-shaped polygon (concave)") {
        // L-shape: 6 vertices
        //   +--+
        //   |  |
        // +-+  |
        // |    |
        // +----+
        auto poly = makePolygon({
            {0, 0, 0},
            {2, 0, 0},
            {2, 2, 0},
            {1, 2, 0},
            {1, 1, 0},
            {0, 1, 0}
        });
        auto triangles = triangulatePolygon(poly);
        REQUIRE(triangles.size() == 4);  // 6 vertices -> 4 triangles
        for (const auto& tri : triangles) {
            CHECK(tri.vertices.size() == 3);
        }
    }

    SECTION("arrow/chevron shape (concave)") {
        // Arrow pointing right with indent on left
        //     +
        //    /|
        // +-< |
        //    \|
        //     +
        auto poly = makePolygon({
            {0, 0.5, 0},
            {0.5, 1, 0},
            {1, 1, 0},
            {1, 0, 0},
            {0.5, 0, 0}
        });
        auto triangles = triangulatePolygon(poly);
        REQUIRE(triangles.size() == 3);  // 5 vertices -> 3 triangles
    }
}

TEST_CASE("Point in triangle test", "[triangulate]") {
    Vector3 v0{0, 0, 0};
    Vector3 v1{1, 0, 0};
    Vector3 v2{0, 1, 0};
    Vector3 normal{0, 0, 1};

    SECTION("point inside triangle") {
        Vector3 p{0.25, 0.25, 0};
        CHECK(pointInTriangle(p, v0, v1, v2, normal));
    }

    SECTION("point on vertex") {
        CHECK(pointInTriangle(v0, v0, v1, v2, normal));
        CHECK(pointInTriangle(v1, v0, v1, v2, normal));
        CHECK(pointInTriangle(v2, v0, v1, v2, normal));
    }

    SECTION("point on edge") {
        Vector3 p{0.5, 0, 0};  // Middle of v0-v1 edge
        CHECK(pointInTriangle(p, v0, v1, v2, normal));
    }

    SECTION("point outside triangle") {
        Vector3 p{1, 1, 0};
        CHECK_FALSE(pointInTriangle(p, v0, v1, v2, normal));

        Vector3 p2{-0.1, -0.1, 0};
        CHECK_FALSE(pointInTriangle(p2, v0, v1, v2, normal));
    }

    SECTION("centroid is inside") {
        Vector3 centroid{(v0.x + v1.x + v2.x) / 3, (v0.y + v1.y + v2.y) / 3, 0};
        CHECK(pointInTriangle(centroid, v0, v1, v2, normal));
    }
}

TEST_CASE("Fan triangulation", "[triangulate]") {
    SECTION("square fan triangulation") {
        auto poly = makePolygon({
            {0, 0, 0},
            {1, 0, 0},
            {1, 1, 0},
            {0, 1, 0}
        });
        auto triangles = triangulatePolygonFan(poly);
        REQUIRE(triangles.size() == 2);

        // Fan from vertex 0, so triangles are (0,1,2) and (0,2,3)
        CHECK(triangles[0].vertices[0].pos.equals(poly.vertices[0].pos));
        CHECK(triangles[0].vertices[1].pos.equals(poly.vertices[1].pos));
        CHECK(triangles[0].vertices[2].pos.equals(poly.vertices[2].pos));

        CHECK(triangles[1].vertices[0].pos.equals(poly.vertices[0].pos));
        CHECK(triangles[1].vertices[1].pos.equals(poly.vertices[2].pos));
        CHECK(triangles[1].vertices[2].pos.equals(poly.vertices[3].pos));
    }
}

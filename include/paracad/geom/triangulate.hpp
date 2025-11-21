#pragma once

#include <vector>
#include "polygon.hpp"

namespace paracad::geom {

/// Check if a point is inside a triangle using barycentric coordinates
/// @param p The point to test
/// @param v0, v1, v2 Triangle vertices
/// @param normal The polygon's plane normal (for orientation)
/// @return true if point is inside or on the edge of the triangle
[[nodiscard]] inline bool pointInTriangle(
    const Vector3& p,
    const Vector3& v0,
    const Vector3& v1,
    const Vector3& v2,
    const Vector3& normal
) {
    // Use edge cross products to determine if point is on correct side of all edges
    Vector3 edge0 = v1 - v0;
    Vector3 edge1 = v2 - v1;
    Vector3 edge2 = v0 - v2;

    Vector3 c0 = p - v0;
    Vector3 c1 = p - v1;
    Vector3 c2 = p - v2;

    Vector3 cross0 = edge0.cross(c0);
    Vector3 cross1 = edge1.cross(c1);
    Vector3 cross2 = edge2.cross(c2);

    double dot0 = normal.dot(cross0);
    double dot1 = normal.dot(cross1);
    double dot2 = normal.dot(cross2);

    // Point is inside if all cross products point in the same direction as the normal
    return dot0 >= -Epsilon && dot1 >= -Epsilon && dot2 >= -Epsilon;
}

/// Check if the triangle formed by prev-curr-next is an "ear" (can be clipped)
/// @param vertices The polygon vertex list
/// @param prev, curr, next Indices into vertices
/// @param planeNormal The polygon's plane normal
/// @return true if this is a valid ear
[[nodiscard]] inline bool isEar(
    const std::vector<Vertex>& vertices,
    size_t prev,
    size_t curr,
    size_t next,
    const Vector3& planeNormal
) {
    const Vector3& v0 = vertices[prev].pos;
    const Vector3& v1 = vertices[curr].pos;
    const Vector3& v2 = vertices[next].pos;

    // Check if triangle is oriented correctly (same direction as polygon)
    Vector3 edge1 = v1 - v0;
    Vector3 edge2 = v2 - v0;
    Vector3 cross = edge1.cross(edge2);

    // If triangle is oriented opposite to polygon normal, it's reflex (not an ear)
    if (cross.dot(planeNormal) < 0) {
        return false;
    }

    // Check if any other vertex is inside this triangle
    for (size_t i = 0; i < vertices.size(); ++i) {
        if (i == prev || i == curr || i == next) {
            continue;
        }

        if (pointInTriangle(vertices[i].pos, v0, v1, v2, planeNormal)) {
            return false;
        }
    }

    return true;
}

/// Simple fan triangulation from the first vertex
/// Works only for convex polygons
/// @param poly The polygon to triangulate
/// @return Vector of triangular polygons
[[nodiscard]] inline std::vector<Polygon> triangulatePolygonFan(const Polygon& poly) {
    if (poly.vertices.size() < 3) {
        return {};
    }

    if (poly.vertices.size() == 3) {
        return {poly};
    }

    std::vector<Polygon> triangles;
    triangles.reserve(poly.vertices.size() - 2);

    for (size_t i = 1; i < poly.vertices.size() - 1; ++i) {
        triangles.emplace_back(std::vector<Vertex>{
            poly.vertices[0],
            poly.vertices[i],
            poly.vertices[i + 1]
        });
    }

    return triangles;
}

/// Ear clipping triangulation algorithm
/// Works for both convex and concave simple polygons
/// @param poly The polygon to triangulate
/// @return Vector of triangular polygons
[[nodiscard]] inline std::vector<Polygon> triangulatePolygonEarClipping(const Polygon& poly) {
    if (poly.vertices.size() < 3) {
        return {};
    }

    if (poly.vertices.size() == 3) {
        return {poly};
    }

    // Create a working copy of vertices
    std::vector<Vertex> vertices = poly.vertices;
    std::vector<Polygon> triangles;
    triangles.reserve(vertices.size() - 2);

    // Ear clipping algorithm
    while (vertices.size() > 3) {
        bool earFound = false;

        // Try to find an ear
        for (size_t i = 0; i < vertices.size(); ++i) {
            size_t prev = (i == 0) ? vertices.size() - 1 : i - 1;
            size_t next = (i + 1) % vertices.size();

            if (isEar(vertices, prev, i, next, poly.plane.normal)) {
                // Create triangle from the ear
                triangles.emplace_back(std::vector<Vertex>{
                    vertices[prev],
                    vertices[i],
                    vertices[next]
                });

                // Remove the ear vertex
                vertices.erase(vertices.begin() + static_cast<std::ptrdiff_t>(i));
                earFound = true;
                break;
            }
        }

        if (!earFound) {
            // Fallback to fan triangulation if ear clipping fails
            // This can happen with degenerate or self-intersecting polygons
            for (size_t i = 1; i < vertices.size() - 1; ++i) {
                triangles.emplace_back(std::vector<Vertex>{
                    vertices[0],
                    vertices[i],
                    vertices[i + 1]
                });
            }
            break;
        }
    }

    // Add the final triangle
    if (vertices.size() == 3) {
        triangles.emplace_back(std::move(vertices));
    }

    return triangles;
}

/// Primary triangulation function - uses ear clipping
/// @param poly The polygon to triangulate
/// @return Vector of triangular polygons
[[nodiscard]] inline std::vector<Polygon> triangulatePolygon(const Polygon& poly) {
    return triangulatePolygonEarClipping(poly);
}

} // namespace paracad::geom

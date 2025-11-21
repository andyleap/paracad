#pragma once

#include <vector>
#include <algorithm>
#include "plane.hpp"

namespace paracad::geom {

/// Represents a convex polygon (typically a triangle) with vertices
struct Polygon {
    std::vector<Vertex> vertices;  ///< Ordered list of vertices
    Plane plane;                   ///< The plane containing this polygon

    /// Default constructor (empty polygon)
    Polygon() = default;

    /// Construct from a vector of vertices
    /// Automatically calculates the plane from the first three vertices
    explicit Polygon(std::vector<Vertex> verts) : vertices(std::move(verts)) {
        if (vertices.size() >= 3) {
            std::vector<Vector3> points;
            points.reserve(vertices.size());
            for (const auto& v : vertices) {
                points.push_back(v.pos);
            }
            plane = Plane::fromPoints(points);
        }
    }

    /// Construct from initializer list
    Polygon(std::initializer_list<Vertex> verts) : Polygon(std::vector<Vertex>(verts)) {}

    /// Check if polygon is valid (has at least 3 vertices)
    [[nodiscard]] bool isValid() const {
        return vertices.size() >= 3;
    }

    /// Check if polygon is a triangle
    [[nodiscard]] bool isTriangle() const {
        return vertices.size() == 3;
    }

    /// Returns a polygon with reversed vertex order and flipped normals
    [[nodiscard]] Polygon flip() const {
        std::vector<Vertex> flipped;
        flipped.reserve(vertices.size());
        for (auto it = vertices.rbegin(); it != vertices.rend(); ++it) {
            flipped.push_back(it->flip());
        }
        return Polygon{std::move(flipped)};
    }

    /// Returns a deep copy of the polygon
    [[nodiscard]] Polygon clone() const {
        return Polygon{std::vector<Vertex>(vertices)};
    }

    /// Number of vertices
    [[nodiscard]] size_t size() const {
        return vertices.size();
    }

    /// Access vertex by index
    [[nodiscard]] const Vertex& operator[](size_t i) const {
        return vertices[i];
    }

    /// Access vertex by index (mutable)
    [[nodiscard]] Vertex& operator[](size_t i) {
        return vertices[i];
    }
};

} // namespace paracad::geom

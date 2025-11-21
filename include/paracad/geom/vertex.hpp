#pragma once

#include "vector3.hpp"

namespace paracad::geom {

/// Represents a point in 3D space with an associated normal vector
struct Vertex {
    Vector3 pos;     ///< Position in 3D space
    Vector3 normal;  ///< Unit normal vector

    /// Default constructor
    constexpr Vertex() = default;

    /// Construct from position and normal
    constexpr Vertex(const Vector3& pos, const Vector3& normal)
        : pos(pos), normal(normal) {}

    /// Linear interpolation between two vertices
    /// The resulting normal is re-normalized
    [[nodiscard]] Vertex lerp(const Vertex& other, double t) const {
        return {
            pos.lerp(other.pos, t),
            normal.lerp(other.normal, t).normalize()
        };
    }

    /// Returns a vertex with the normal flipped
    [[nodiscard]] constexpr Vertex flip() const {
        return {pos, -normal};
    }

    /// Check if two vertices are approximately equal
    [[nodiscard]] bool equals(const Vertex& other) const {
        return pos.equals(other.pos) && normal.equals(other.normal);
    }
};

} // namespace paracad::geom

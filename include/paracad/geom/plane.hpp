#pragma once

#include <algorithm>
#include <span>
#include "vertex.hpp"

namespace paracad::geom {

/// Classification of a point or polygon relative to a plane
enum class PolygonType {
    Coplanar,  ///< On the plane (within Epsilon)
    Front,     ///< In front of the plane (positive side)
    Back,      ///< Behind the plane (negative side)
    Spanning   ///< Crosses the plane
};

/// Represents a plane in 3D space defined by a normal vector and distance from origin
/// The plane equation is: normal · p = w
struct Plane {
    Vector3 normal;  ///< Unit normal vector
    double w = 0.0;  ///< Distance from origin along normal

    /// Default constructor (degenerate plane)
    constexpr Plane() = default;

    /// Construct from normal and distance
    constexpr Plane(const Vector3& normal, double w) : normal(normal), w(w) {}

    /// Create a plane from three points
    /// Points should be in counter-clockwise order when viewed from the front
    [[nodiscard]] static Plane fromPoints(const Vector3& a, const Vector3& b, const Vector3& c) {
        Vector3 n = (b - a).cross(c - a).normalize();
        return {n, n.dot(a)};
    }

    /// Create a plane from a span of points (uses first three)
    [[nodiscard]] static Plane fromPoints(std::span<const Vector3> points) {
        if (points.size() < 3) {
            return {};
        }
        return fromPoints(points[0], points[1], points[2]);
    }

    /// Returns a plane with the normal flipped
    [[nodiscard]] constexpr Plane flip() const {
        return {-normal, -w};
    }

    /// Returns the signed distance from a point to the plane
    /// Positive = in front, Negative = behind
    [[nodiscard]] constexpr double signedDistance(const Vector3& point) const {
        return normal.dot(point) - w;
    }

    /// Classifies a point relative to the plane
    [[nodiscard]] PolygonType classifyPoint(const Vector3& point) const {
        double dist = signedDistance(point);
        if (dist < -Epsilon) {
            return PolygonType::Back;
        } else if (dist > Epsilon) {
            return PolygonType::Front;
        }
        return PolygonType::Coplanar;
    }

    /// Interpolates between two vertices to find the intersection point with the plane
    [[nodiscard]] Vertex splitVertex(const Vertex& a, const Vertex& b) const {
        double t = (w - normal.dot(a.pos)) / normal.dot(b.pos - a.pos);
        // Clamp t to [0, 1] to handle floating point errors
        t = std::clamp(t, 0.0, 1.0);
        return a.lerp(b, t);
    }
};

} // namespace paracad::geom

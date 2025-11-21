#pragma once

#include <cmath>
#include <glm/glm.hpp>
#include "constants.hpp"

namespace paracad::geom {

/// Represents a point or vector in 3D space using double precision
struct Vector3 {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;

    /// Default constructor (zero vector)
    constexpr Vector3() = default;

    /// Construct from components
    constexpr Vector3(double x, double y, double z) : x(x), y(y), z(z) {}

    /// Add two vectors
    [[nodiscard]] constexpr Vector3 operator+(const Vector3& other) const {
        return {x + other.x, y + other.y, z + other.z};
    }

    /// Subtract two vectors
    [[nodiscard]] constexpr Vector3 operator-(const Vector3& other) const {
        return {x - other.x, y - other.y, z - other.z};
    }

    /// Multiply by scalar
    [[nodiscard]] constexpr Vector3 operator*(double scalar) const {
        return {x * scalar, y * scalar, z * scalar};
    }

    /// Divide by scalar
    [[nodiscard]] constexpr Vector3 operator/(double scalar) const {
        return {x / scalar, y / scalar, z / scalar};
    }

    /// Negate vector
    [[nodiscard]] constexpr Vector3 operator-() const {
        return {-x, -y, -z};
    }

    /// Compound addition
    constexpr Vector3& operator+=(const Vector3& other) {
        x += other.x;
        y += other.y;
        z += other.z;
        return *this;
    }

    /// Compound subtraction
    constexpr Vector3& operator-=(const Vector3& other) {
        x -= other.x;
        y -= other.y;
        z -= other.z;
        return *this;
    }

    /// Compound multiplication
    constexpr Vector3& operator*=(double scalar) {
        x *= scalar;
        y *= scalar;
        z *= scalar;
        return *this;
    }

    /// Compound division
    constexpr Vector3& operator/=(double scalar) {
        x /= scalar;
        y /= scalar;
        z /= scalar;
        return *this;
    }

    /// Dot product
    [[nodiscard]] constexpr double dot(const Vector3& other) const {
        return x * other.x + y * other.y + z * other.z;
    }

    /// Cross product
    [[nodiscard]] constexpr Vector3 cross(const Vector3& other) const {
        return {
            y * other.z - z * other.y,
            z * other.x - x * other.z,
            x * other.y - y * other.x
        };
    }

    /// Squared magnitude (faster than length)
    [[nodiscard]] constexpr double lengthSquared() const {
        return x * x + y * y + z * z;
    }

    /// Magnitude of the vector
    [[nodiscard]] double length() const {
        return std::sqrt(lengthSquared());
    }

    /// Returns a unit vector in the same direction
    /// Returns zero vector if length is below Epsilon
    [[nodiscard]] Vector3 normalize() const {
        const double len = length();
        if (len < Epsilon) {
            return {0.0, 0.0, 0.0};
        }
        return *this / len;
    }

    /// Linear interpolation between two vectors
    [[nodiscard]] constexpr Vector3 lerp(const Vector3& other, double t) const {
        return *this + (other - *this) * t;
    }

    /// Distance to another point
    [[nodiscard]] double distance(const Vector3& other) const {
        return (*this - other).length();
    }

    /// Squared distance to another point (faster than distance)
    [[nodiscard]] constexpr double distanceSquared(const Vector3& other) const {
        return (*this - other).lengthSquared();
    }

    /// Check if two vectors are approximately equal
    [[nodiscard]] bool equals(const Vector3& other) const {
        return std::abs(x - other.x) < Epsilon &&
               std::abs(y - other.y) < Epsilon &&
               std::abs(z - other.z) < Epsilon;
    }

    /// Convert to GLM vec3 (float) for OpenGL
    [[nodiscard]] glm::vec3 toGLM() const {
        return {static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)};
    }

    /// Convert to GLM dvec3 (double)
    [[nodiscard]] glm::dvec3 toGLMd() const {
        return {x, y, z};
    }

    /// Create from GLM vec3
    [[nodiscard]] static Vector3 fromGLM(const glm::vec3& v) {
        return {static_cast<double>(v.x), static_cast<double>(v.y), static_cast<double>(v.z)};
    }

    /// Create from GLM dvec3
    [[nodiscard]] static constexpr Vector3 fromGLM(const glm::dvec3& v) {
        return {v.x, v.y, v.z};
    }
};

/// Scalar * Vector multiplication (commutative)
[[nodiscard]] inline constexpr Vector3 operator*(double scalar, const Vector3& v) {
    return v * scalar;
}

} // namespace paracad::geom

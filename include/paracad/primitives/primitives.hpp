#pragma once

#include <vector>
#include <array>
#include <cmath>
#include <algorithm>
#include <paracad/geom/geom.hpp>

// M_PI is not defined on MSVC by default
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace paracad::primitives {

// ============================================================================
// Box / Cube
// ============================================================================

/// Create a box (rectangular prism) centered at the specified position
/// @param width  Width (X dimension)
/// @param height Height (Y dimension)
/// @param depth  Depth (Z dimension)
/// @param center Center position (default: origin)
/// @return Vector of 12 triangular polygons (2 per face)
inline std::vector<geom::Polygon> box(
    double width,
    double height,
    double depth,
    const geom::Vector3& center = geom::Vector3{0, 0, 0}
) {
    double hw = width / 2.0;
    double hh = height / 2.0;
    double hd = depth / 2.0;

    // Define the 8 vertices of the box
    std::array<geom::Vector3, 8> vertices = {{
        center + geom::Vector3{-hw, -hh, -hd},  // 0: left-bottom-back
        center + geom::Vector3{ hw, -hh, -hd},  // 1: right-bottom-back
        center + geom::Vector3{ hw,  hh, -hd},  // 2: right-top-back
        center + geom::Vector3{-hw,  hh, -hd},  // 3: left-top-back
        center + geom::Vector3{-hw, -hh,  hd},  // 4: left-bottom-front
        center + geom::Vector3{ hw, -hh,  hd},  // 5: right-bottom-front
        center + geom::Vector3{ hw,  hh,  hd},  // 6: right-top-front
        center + geom::Vector3{-hw,  hh,  hd},  // 7: left-top-front
    }};

    // Define the 6 faces (indices and normals)
    struct Face {
        std::array<int, 4> indices;
        geom::Vector3 normal;
    };

    std::array<Face, 6> faces = {{
        // Front face (+Z)
        {{4, 5, 6, 7}, geom::Vector3{0, 0, 1}},
        // Back face (-Z)
        {{1, 0, 3, 2}, geom::Vector3{0, 0, -1}},
        // Right face (+X)
        {{5, 1, 2, 6}, geom::Vector3{1, 0, 0}},
        // Left face (-X)
        {{0, 4, 7, 3}, geom::Vector3{-1, 0, 0}},
        // Top face (+Y)
        {{7, 6, 2, 3}, geom::Vector3{0, 1, 0}},
        // Bottom face (-Y)
        {{0, 1, 5, 4}, geom::Vector3{0, -1, 0}},
    }};

    std::vector<geom::Polygon> polygons;
    polygons.reserve(12);

    for (const auto& face : faces) {
        std::array<geom::Vertex, 4> v;
        for (int i = 0; i < 4; ++i) {
            v[i] = geom::Vertex(vertices[face.indices[i]], face.normal);
        }

        // First triangle (0, 1, 2)
        polygons.emplace_back(std::vector<geom::Vertex>{v[0], v[1], v[2]});
        // Second triangle (0, 2, 3)
        polygons.emplace_back(std::vector<geom::Vertex>{v[0], v[2], v[3]});
    }

    return polygons;
}

/// Create a cube centered at the origin
/// @param size Side length
/// @return Vector of 12 triangular polygons
inline std::vector<geom::Polygon> cube(double size) {
    return box(size, size, size);
}

// ============================================================================
// Sphere
// ============================================================================

namespace detail {
    /// Compute a vertex on the sphere surface
    inline geom::Vertex sphereVertex(
        double radius,
        int i, int j,
        int stacks, int slices,
        const geom::Vector3& center
    ) {
        double phi = M_PI * static_cast<double>(i) / static_cast<double>(stacks);
        double theta = 2.0 * M_PI * static_cast<double>(j) / static_cast<double>(slices);

        double sinPhi = std::sin(phi);
        double cosPhi = std::cos(phi);
        double sinTheta = std::sin(theta);
        double cosTheta = std::cos(theta);

        // Position on unit sphere
        double x = sinPhi * cosTheta;
        double y = cosPhi;
        double z = sinPhi * sinTheta;

        geom::Vector3 normal{x, y, z};
        geom::Vector3 position = center + normal * radius;

        return geom::Vertex(position, normal);
    }
} // namespace detail

/// Create a UV sphere centered at the specified position
/// @param radius Radius of the sphere
/// @param stacks Number of horizontal divisions (latitude), minimum 2
/// @param slices Number of vertical divisions (longitude), minimum 3
/// @param center Center position (default: origin)
/// @return Vector of triangular polygons
inline std::vector<geom::Polygon> sphere(
    double radius,
    int stacks,
    int slices,
    const geom::Vector3& center = geom::Vector3{0, 0, 0}
) {
    stacks = std::max(2, stacks);
    slices = std::max(3, slices);

    std::vector<geom::Polygon> polygons;

    for (int i = 0; i <= stacks; ++i) {
        for (int j = 0; j < slices; ++j) {
            if (i < stacks) {
                int nextI = i + 1;
                int nextJ = (j + 1) % slices;

                // Get the four corners of the quad
                auto v0 = detail::sphereVertex(radius, i, j, stacks, slices, center);
                auto v1 = detail::sphereVertex(radius, i, nextJ, stacks, slices, center);
                auto v2 = detail::sphereVertex(radius, nextI, nextJ, stacks, slices, center);
                auto v3 = detail::sphereVertex(radius, nextI, j, stacks, slices, center);

                // Handle poles (degenerate quads)
                if (i == 0) {
                    // Top pole: v0 and v1 are the same point (the pole)
                    // Create triangle from pole to two adjacent vertices on next stack
                    polygons.emplace_back(std::vector<geom::Vertex>{v0, v2, v3});
                } else if (i == stacks - 1) {
                    // Bottom pole: v2 and v3 are the same point (the pole)
                    // Create triangle from two adjacent vertices on previous stack to pole
                    polygons.emplace_back(std::vector<geom::Vertex>{v0, v1, v2});
                } else {
                    // Regular quad: split into two triangles
                    polygons.emplace_back(std::vector<geom::Vertex>{v0, v1, v2});
                    polygons.emplace_back(std::vector<geom::Vertex>{v0, v2, v3});
                }
            }
        }
    }

    return polygons;
}

// ============================================================================
// Cylinder
// ============================================================================

/// Create a cylinder between two points
/// @param start Start point (center of bottom cap)
/// @param end End point (center of top cap)
/// @param radius Radius of the cylinder
/// @param slices Number of divisions around circumference, minimum 3
/// @return Vector of triangular polygons
inline std::vector<geom::Polygon> cylinderBetween(
    const geom::Vector3& start,
    const geom::Vector3& end,
    double radius,
    int slices
) {
    slices = std::max(3, slices);

    geom::Vector3 axis = end - start;
    geom::Vector3 axisNorm = axis.normalize();

    // Find perpendicular vectors for the circular cross-section
    geom::Vector3 perpendicular;
    if (std::abs(axisNorm.x) > 0.5) {
        perpendicular = geom::Vector3{0, 1, 0};
    } else {
        perpendicular = geom::Vector3{1, 0, 0};
    }

    // Create orthonormal basis
    geom::Vector3 u = perpendicular.cross(axisNorm).normalize();
    geom::Vector3 v = axisNorm.cross(u).normalize();

    std::vector<geom::Polygon> polygons;

    for (int i = 0; i < slices; ++i) {
        double angle = 2.0 * M_PI * static_cast<double>(i) / static_cast<double>(slices);
        double nextAngle = 2.0 * M_PI * static_cast<double>((i + 1) % slices) / static_cast<double>(slices);

        double cos1 = std::cos(angle);
        double sin1 = std::sin(angle);
        double cos2 = std::cos(nextAngle);
        double sin2 = std::sin(nextAngle);

        // Radial direction vectors
        geom::Vector3 radial1 = u * cos1 + v * sin1;
        geom::Vector3 radial2 = u * cos2 + v * sin2;

        // Vertices on the circles
        geom::Vector3 p1Start = start + radial1 * radius;
        geom::Vector3 p2Start = start + radial2 * radius;
        geom::Vector3 p1End = end + radial1 * radius;
        geom::Vector3 p2End = end + radial2 * radius;

        // Side face (two triangles)
        geom::Vertex sv1(p1Start, radial1);
        geom::Vertex sv2(p2Start, radial2);
        geom::Vertex sv3(p2End, radial2);
        geom::Vertex sv4(p1End, radial1);

        polygons.emplace_back(std::vector<geom::Vertex>{sv1, sv2, sv3});
        polygons.emplace_back(std::vector<geom::Vertex>{sv1, sv3, sv4});

        // Bottom cap (pointing down along axis)
        geom::Vertex vCenterStart(start, -axisNorm);
        geom::Vertex vBottomStart1(p1Start, -axisNorm);
        geom::Vertex vBottomStart2(p2Start, -axisNorm);
        polygons.emplace_back(std::vector<geom::Vertex>{vCenterStart, vBottomStart2, vBottomStart1});

        // Top cap (pointing up along axis)
        geom::Vertex vCenterEnd(end, axisNorm);
        geom::Vertex vTopEnd1(p1End, axisNorm);
        geom::Vertex vTopEnd2(p2End, axisNorm);
        polygons.emplace_back(std::vector<geom::Vertex>{vCenterEnd, vTopEnd1, vTopEnd2});
    }

    return polygons;
}

/// Create a cylinder along the Z axis centered at the origin
/// @param radius Radius of the cylinder
/// @param height Height of the cylinder
/// @param slices Number of divisions around circumference
/// @return Vector of triangular polygons
inline std::vector<geom::Polygon> cylinder(
    double radius,
    double height,
    int slices
) {
    geom::Vector3 start{0, 0, -height / 2};
    geom::Vector3 end{0, 0, height / 2};
    return cylinderBetween(start, end, radius, slices);
}

// ============================================================================
// Cone
// ============================================================================

/// Create a cone or frustum centered at the specified position
/// @param bottomRadius Radius at the base (z = -height/2), use 0 for inverted cone
/// @param topRadius Radius at the top (z = +height/2), use 0 for true cone
/// @param height Total height along Z axis
/// @param slices Number of divisions around circumference, minimum 3
/// @param center Center position (default: origin)
/// @return Vector of triangular polygons
inline std::vector<geom::Polygon> cone(
    double bottomRadius,
    double topRadius,
    double height,
    int slices,
    const geom::Vector3& center = geom::Vector3{0, 0, 0}
) {
    slices = std::max(3, slices);

    std::vector<geom::Polygon> polygons;

    // Define the axis direction (along Z)
    geom::Vector3 axisNorm{0, 0, 1};

    // Calculate start (bottom) and end (top) positions
    geom::Vector3 start = center + axisNorm * (-height / 2);
    geom::Vector3 end = center + axisNorm * (height / 2);

    // Create basis vectors perpendicular to the axis
    geom::Vector3 u{1, 0, 0};
    geom::Vector3 v{0, 1, 0};

    // Generate side faces
    for (int i = 0; i < slices; ++i) {
        double angle = 2.0 * M_PI * static_cast<double>(i) / static_cast<double>(slices);
        double nextAngle = 2.0 * M_PI * static_cast<double>(i + 1) / static_cast<double>(slices);

        double cos1 = std::cos(angle);
        double sin1 = std::sin(angle);
        double cos2 = std::cos(nextAngle);
        double sin2 = std::sin(nextAngle);

        // Radial unit vectors
        geom::Vector3 radial1 = u * cos1 + v * sin1;
        geom::Vector3 radial2 = u * cos2 + v * sin2;

        // Positions at bottom and top
        geom::Vector3 p1Start = start + radial1 * bottomRadius;
        geom::Vector3 p2Start = start + radial2 * bottomRadius;
        geom::Vector3 p1End = end + radial1 * topRadius;
        geom::Vector3 p2End = end + radial2 * topRadius;

        // Slant normals (perpendicular to slant surface)
        double dr = topRadius - bottomRadius;
        geom::Vector3 slantNormal1 = (radial1 * height + axisNorm * dr).normalize();
        geom::Vector3 slantNormal2 = (radial2 * height + axisNorm * dr).normalize();

        // Handle different cases based on radii
        if (bottomRadius > 0 && topRadius > 0) {
            // Regular frustum: create quad as two triangles
            geom::Vertex sv1(p1Start, slantNormal1);
            geom::Vertex sv2(p2Start, slantNormal2);
            geom::Vertex sv3(p2End, slantNormal2);
            geom::Vertex sv4(p1End, slantNormal1);

            polygons.emplace_back(std::vector<geom::Vertex>{sv1, sv2, sv3});
            polygons.emplace_back(std::vector<geom::Vertex>{sv1, sv3, sv4});

        } else if (topRadius == 0) {
            // True cone with apex at top: single triangle
            geom::Vector3 apex = end;
            geom::Vector3 apexNormal = slantNormal1;

            geom::Vertex sv1(p1Start, slantNormal1);
            geom::Vertex sv2(p2Start, slantNormal2);
            geom::Vertex sv3(apex, apexNormal);

            polygons.emplace_back(std::vector<geom::Vertex>{sv1, sv2, sv3});

        } else if (bottomRadius == 0) {
            // Inverted cone with apex at bottom: single triangle
            geom::Vector3 apex = start;
            geom::Vector3 apexNormal = slantNormal1;

            geom::Vertex sv1(apex, apexNormal);
            geom::Vertex sv2(p2End, slantNormal2);
            geom::Vertex sv3(p1End, slantNormal1);

            polygons.emplace_back(std::vector<geom::Vertex>{sv1, sv2, sv3});
        }
    }

    // Add bottom cap if bottomRadius > 0
    if (bottomRadius > 0) {
        geom::Vector3 centerStart = start;
        geom::Vector3 normalStart = -axisNorm;

        for (int i = 0; i < slices; ++i) {
            double angle = 2.0 * M_PI * static_cast<double>(i) / static_cast<double>(slices);
            double nextAngle = 2.0 * M_PI * static_cast<double>(i + 1) / static_cast<double>(slices);

            geom::Vector3 radial1 = u * std::cos(angle) + v * std::sin(angle);
            geom::Vector3 radial2 = u * std::cos(nextAngle) + v * std::sin(nextAngle);

            geom::Vector3 p1 = start + radial1 * bottomRadius;
            geom::Vector3 p2 = start + radial2 * bottomRadius;

            geom::Vertex vCenter(centerStart, normalStart);
            geom::Vertex bv1(p1, normalStart);
            geom::Vertex bv2(p2, normalStart);

            // Triangle fan: center -> p2 -> p1 (CCW when viewed from below)
            polygons.emplace_back(std::vector<geom::Vertex>{vCenter, bv2, bv1});
        }
    }

    // Add top cap if topRadius > 0
    if (topRadius > 0) {
        geom::Vector3 centerEnd = end;
        geom::Vector3 normalEnd = axisNorm;

        for (int i = 0; i < slices; ++i) {
            double angle = 2.0 * M_PI * static_cast<double>(i) / static_cast<double>(slices);
            double nextAngle = 2.0 * M_PI * static_cast<double>(i + 1) / static_cast<double>(slices);

            geom::Vector3 radial1 = u * std::cos(angle) + v * std::sin(angle);
            geom::Vector3 radial2 = u * std::cos(nextAngle) + v * std::sin(nextAngle);

            geom::Vector3 p1 = end + radial1 * topRadius;
            geom::Vector3 p2 = end + radial2 * topRadius;

            geom::Vertex vCenter(centerEnd, normalEnd);
            geom::Vertex tv1(p1, normalEnd);
            geom::Vertex tv2(p2, normalEnd);

            // Triangle fan: center -> p1 -> p2 (CCW when viewed from above)
            polygons.emplace_back(std::vector<geom::Vertex>{vCenter, tv1, tv2});
        }
    }

    return polygons;
}

// ============================================================================
// Torus
// ============================================================================

namespace detail {
    /// Compute a vertex on the torus surface
    inline geom::Vertex torusVertex(
        double majorRadius,
        double minorRadius,
        int i, int j,
        int majorSegments, int minorSegments,
        const geom::Vector3& center
    ) {
        // Calculate angles for this grid position
        double u = 2.0 * M_PI * static_cast<double>(i) / static_cast<double>(majorSegments);
        double vAngle = 2.0 * M_PI * static_cast<double>(j) / static_cast<double>(minorSegments);

        double cosU = std::cos(u);
        double sinU = std::sin(u);
        double cosV = std::cos(vAngle);
        double sinV = std::sin(vAngle);

        // Calculate position on torus surface
        double r = majorRadius + minorRadius * cosV;
        double x = r * cosU;
        double y = r * sinU;
        double z = minorRadius * sinV;

        geom::Vector3 position = center + geom::Vector3{x, y, z};

        // Calculate normal: vector from minor circle center to the surface point
        geom::Vector3 minorCircleCenter = center + geom::Vector3{majorRadius * cosU, majorRadius * sinU, 0};
        geom::Vector3 normal = (position - minorCircleCenter).normalize();

        return geom::Vertex(position, normal);
    }
} // namespace detail

/// Create a torus (donut shape) centered at the specified position
/// @param majorRadius Distance from torus center to tube center (R)
/// @param minorRadius Radius of the tube cross-section (r)
/// @param majorSegments Number of divisions around major circle, minimum 3
/// @param minorSegments Number of divisions around minor circle, minimum 3
/// @param center Center position (default: origin)
/// @return Vector of triangular polygons (majorSegments * minorSegments * 2)
inline std::vector<geom::Polygon> torus(
    double majorRadius,
    double minorRadius,
    int majorSegments,
    int minorSegments,
    const geom::Vector3& center = geom::Vector3{0, 0, 0}
) {
    majorSegments = std::max(3, majorSegments);
    minorSegments = std::max(3, minorSegments);

    std::vector<geom::Polygon> polygons;

    for (int i = 0; i < majorSegments; ++i) {
        for (int j = 0; j < minorSegments; ++j) {
            // Get the four corners of the current quad
            auto v0 = detail::torusVertex(majorRadius, minorRadius, i, j,
                                          majorSegments, minorSegments, center);
            auto v1 = detail::torusVertex(majorRadius, minorRadius, i, (j + 1) % minorSegments,
                                          majorSegments, minorSegments, center);
            auto v2 = detail::torusVertex(majorRadius, minorRadius, (i + 1) % majorSegments, (j + 1) % minorSegments,
                                          majorSegments, minorSegments, center);
            auto v3 = detail::torusVertex(majorRadius, minorRadius, (i + 1) % majorSegments, j,
                                          majorSegments, minorSegments, center);

            // Split the quad into two triangles with counter-clockwise winding
            polygons.emplace_back(std::vector<geom::Vertex>{v0, v1, v2});
            polygons.emplace_back(std::vector<geom::Vertex>{v0, v2, v3});
        }
    }

    return polygons;
}

} // namespace paracad::primitives

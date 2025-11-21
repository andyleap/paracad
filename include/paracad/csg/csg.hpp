#pragma once

#include <vector>
#include <cmath>
#include <functional>
#include <unordered_map>
#include <paracad/geom/geom.hpp>
#include <manifold/manifold.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace paracad::csg {

/// An edge represented by two vertex positions
struct Edge {
    geom::Vector3 v0;
    geom::Vector3 v1;
};

/// Result of mesh validation
struct MeshValidation {
    size_t totalTriangles = 0;
    size_t totalEdges = 0;
    size_t boundaryEdges = 0;      ///< Edges with only 1 triangle (holes)
    size_t nonManifoldEdges = 0;   ///< Edges with >2 triangles
    size_t manifoldEdges = 0;      ///< Edges with exactly 2 triangles
    std::vector<Edge> boundaryEdgeList;    ///< Actual boundary edges for visualization
    std::vector<Edge> nonManifoldEdgeList; ///< Actual non-manifold edges for visualization
    manifold::Manifold::Error manifoldStatus = manifold::Manifold::Error::NoError; ///< Manifold's internal status
    int genus = 0;                 ///< Topological genus (0=sphere-like, 1=torus-like)
    bool isManifold() const { return boundaryEdges == 0 && nonManifoldEdges == 0; }
    bool isWatertight() const { return boundaryEdges == 0; }
    bool hasManifoldError() const { return manifoldStatus != manifold::Manifold::Error::NoError; }
};

/// Constructive Solid Geometry container using Manifold library
/// Provides guaranteed watertight, manifold mesh output for boolean operations
class CSG {
public:
    /// Default constructor creates empty CSG
    CSG() : m_manifold() {}

    /// Construct from a Manifold object
    explicit CSG(manifold::Manifold m) : m_manifold(std::move(m)) {}

    /// Construct from a list of polygons (for backwards compatibility with primitives)
    /// Converts polygons to Manifold format
    explicit CSG(std::vector<geom::Polygon> polys) {
        if (polys.empty()) return;

        // Convert polygons to MeshGL format
        manifold::MeshGL64 mesh;
        mesh.numProp = 6;  // x, y, z, nx, ny, nz

        // Build vertex properties and triangle indices
        for (const auto& poly : polys) {
            if (poly.vertices.size() < 3) continue;

            // Only handle triangles (our primitives output triangulated meshes)
            if (poly.vertices.size() == 3) {
                // Get current vertex count before adding
                size_t baseIdx = mesh.vertProperties.size() / mesh.numProp;

                // Add all three vertices
                for (int i = 0; i < 3; ++i) {
                    const auto& v = poly.vertices[i];
                    mesh.vertProperties.push_back(v.pos.x);
                    mesh.vertProperties.push_back(v.pos.y);
                    mesh.vertProperties.push_back(v.pos.z);
                    mesh.vertProperties.push_back(v.normal.x);
                    mesh.vertProperties.push_back(v.normal.y);
                    mesh.vertProperties.push_back(v.normal.z);
                }

                // Add triangle indices
                mesh.triVerts.push_back(static_cast<uint64_t>(baseIdx));
                mesh.triVerts.push_back(static_cast<uint64_t>(baseIdx + 1));
                mesh.triVerts.push_back(static_cast<uint64_t>(baseIdx + 2));
            }
        }

        if (!mesh.triVerts.empty()) {
            mesh.Merge();  // Merge duplicate vertices to ensure manifoldness
            m_manifold = manifold::Manifold(mesh);
        }
    }

    /// Get the polygons in this CSG (converts from Manifold on demand)
    /// Returns triangulated mesh
    [[nodiscard]] std::vector<geom::Polygon> polygons() const {
        std::vector<geom::Polygon> result;

        if (m_manifold.IsEmpty()) return result;

        // Get mesh from manifold without requesting normals (safer)
        // We'll compute face normals ourselves from the triangle vertices
        manifold::MeshGL64 mesh = m_manifold.GetMeshGL64();

        size_t numTri = mesh.NumTri();
        size_t numVert = mesh.NumVert();
        result.reserve(numTri);

        for (size_t t = 0; t < numTri; ++t) {
            // Get the three vertex indices for this triangle
            size_t idx0 = mesh.triVerts[t * 3 + 0];
            size_t idx1 = mesh.triVerts[t * 3 + 1];
            size_t idx2 = mesh.triVerts[t * 3 + 2];

            // Bounds check
            if (idx0 >= numVert || idx1 >= numVert || idx2 >= numVert) continue;

            // Get vertex positions (first 3 properties are always x, y, z)
            size_t off0 = idx0 * mesh.numProp;
            size_t off1 = idx1 * mesh.numProp;
            size_t off2 = idx2 * mesh.numProp;

            if (off0 + 2 >= mesh.vertProperties.size() ||
                off1 + 2 >= mesh.vertProperties.size() ||
                off2 + 2 >= mesh.vertProperties.size()) continue;

            geom::Vector3 p0{mesh.vertProperties[off0], mesh.vertProperties[off0 + 1], mesh.vertProperties[off0 + 2]};
            geom::Vector3 p1{mesh.vertProperties[off1], mesh.vertProperties[off1 + 1], mesh.vertProperties[off1 + 2]};
            geom::Vector3 p2{mesh.vertProperties[off2], mesh.vertProperties[off2 + 1], mesh.vertProperties[off2 + 2]};

            // Compute face normal from cross product
            geom::Vector3 edge1 = p1 - p0;
            geom::Vector3 edge2 = p2 - p0;
            geom::Vector3 normal = edge1.cross(edge2).normalize();

            // Build the polygon with computed normal for all vertices
            std::vector<geom::Vertex> vertices;
            vertices.reserve(3);
            vertices.push_back(geom::Vertex{p0, normal});
            vertices.push_back(geom::Vertex{p1, normal});
            vertices.push_back(geom::Vertex{p2, normal});

            result.emplace_back(std::move(vertices));
        }

        return result;
    }

    /// Get the underlying Manifold object
    [[nodiscard]] const manifold::Manifold& manifold() const {
        return m_manifold;
    }

    /// Deep copy of the CSG
    [[nodiscard]] CSG clone() const {
        return CSG(m_manifold);
    }

    /// Return a new CSG with all faces flipped (inverts inside/outside)
    [[nodiscard]] CSG inverse() const {
        // Manifold doesn't have a direct inverse, so we invert by reversing winding
        auto mesh = m_manifold.GetMeshGL64();

        // Reverse triangle winding by swapping indices
        for (size_t i = 0; i < mesh.triVerts.size(); i += 3) {
            std::swap(mesh.triVerts[i + 1], mesh.triVerts[i + 2]);
        }

        // Flip normals if present (numProp >= 6)
        if (mesh.numProp >= 6) {
            for (size_t v = 0; v < mesh.NumVert(); ++v) {
                size_t offset = v * mesh.numProp;
                mesh.vertProperties[offset + 3] = -mesh.vertProperties[offset + 3];
                mesh.vertProperties[offset + 4] = -mesh.vertProperties[offset + 4];
                mesh.vertProperties[offset + 5] = -mesh.vertProperties[offset + 5];
            }
        }

        mesh.Merge();
        return CSG(manifold::Manifold(mesh));
    }

    /// Union: Returns a new CSG representing A ∪ B
    /// Result contains all volume from both CSGs
    [[nodiscard]] CSG unionWith(const CSG& other) const {
        return CSG(m_manifold + other.m_manifold);
    }

    /// Subtract: Returns a new CSG representing A - B
    /// Result contains volume from this CSG that is not in the other
    [[nodiscard]] CSG subtract(const CSG& other) const {
        return CSG(m_manifold - other.m_manifold);
    }

    /// Intersect: Returns a new CSG representing A ∩ B
    /// Result contains only volume that exists in both CSGs
    [[nodiscard]] CSG intersect(const CSG& other) const {
        return CSG(m_manifold ^ other.m_manifold);
    }

    /// Convert all polygons to triangles - no-op for Manifold (always triangulated)
    [[nodiscard]] CSG triangulate() const {
        return *this;
    }

    /// Weld vertices - no-op for Manifold (handled automatically)
    [[nodiscard]] CSG weldVertices(double /*epsilon*/ = geom::Epsilon) const {
        return *this;
    }

    /// Check if the underlying Manifold has any errors
    [[nodiscard]] manifold::Manifold::Error status() const {
        return m_manifold.Status();
    }

    /// Get the genus of the manifold (0 for sphere-like, 1 for torus-like, etc.)
    [[nodiscard]] int genus() const {
        return m_manifold.Genus();
    }

    /// Validate the mesh and return statistics
    /// Uses Manifold's internal topology for accurate edge analysis
    [[nodiscard]] MeshValidation validate() const {
        MeshValidation result;

        if (m_manifold.IsEmpty()) return result;

        // Get Manifold's internal status and genus
        result.manifoldStatus = m_manifold.Status();
        result.genus = m_manifold.Genus();

        // Get the mesh data
        manifold::MeshGL64 mesh = m_manifold.GetMeshGL64();

        result.totalTriangles = mesh.NumTri();

        // Build a union-find structure to track merged vertices
        // When MeshGL has duplicated vertices (for property interpolation),
        // mergeFromVert/mergeToVert tell us which vertices are topologically the same
        std::vector<uint64_t> parent(mesh.NumVert());
        for (uint64_t i = 0; i < mesh.NumVert(); ++i) {
            parent[i] = i;
        }

        // Path-compressed find
        std::function<uint64_t(uint64_t)> find = [&](uint64_t x) -> uint64_t {
            if (parent[x] != x) {
                parent[x] = find(parent[x]);
            }
            return parent[x];
        };

        // Union operation
        auto unite = [&](uint64_t a, uint64_t b) {
            uint64_t pa = find(a);
            uint64_t pb = find(b);
            if (pa != pb) {
                parent[pa] = pb;
            }
        };

        // Apply merge vectors from Manifold
        for (size_t i = 0; i < mesh.mergeFromVert.size(); ++i) {
            unite(mesh.mergeFromVert[i], mesh.mergeToVert[i]);
        }

        // Build a map of edge -> triangle count
        // Use canonical (merged) vertex indices for edge keys
        struct EdgeKey {
            uint64_t v0, v1;
            bool operator==(const EdgeKey& other) const {
                return v0 == other.v0 && v1 == other.v1;
            }
        };
        struct EdgeKeyHash {
            size_t operator()(const EdgeKey& k) const {
                return std::hash<uint64_t>()(k.v0) ^ (std::hash<uint64_t>()(k.v1) << 1);
            }
        };

        std::unordered_map<EdgeKey, int, EdgeKeyHash> edgeCount;

        // Also store the original vertex indices for visualization
        std::unordered_map<EdgeKey, std::pair<uint64_t, uint64_t>, EdgeKeyHash> edgeOriginalVerts;

        // Count triangles per edge using canonical vertex indices
        for (size_t t = 0; t < result.totalTriangles; ++t) {
            uint64_t i0 = mesh.triVerts[t * 3 + 0];
            uint64_t i1 = mesh.triVerts[t * 3 + 1];
            uint64_t i2 = mesh.triVerts[t * 3 + 2];

            // Get canonical indices after merging
            uint64_t c0 = find(i0);
            uint64_t c1 = find(i1);
            uint64_t c2 = find(i2);

            // Three edges per triangle (using canonical indices)
            EdgeKey e0 = {std::min(c0, c1), std::max(c0, c1)};
            EdgeKey e1 = {std::min(c1, c2), std::max(c1, c2)};
            EdgeKey e2 = {std::min(c2, c0), std::max(c2, c0)};

            edgeCount[e0]++;
            edgeCount[e1]++;
            edgeCount[e2]++;

            // Store original vertices for visualization (first occurrence)
            if (edgeOriginalVerts.find(e0) == edgeOriginalVerts.end()) {
                edgeOriginalVerts[e0] = {i0, i1};
            }
            if (edgeOriginalVerts.find(e1) == edgeOriginalVerts.end()) {
                edgeOriginalVerts[e1] = {i1, i2};
            }
            if (edgeOriginalVerts.find(e2) == edgeOriginalVerts.end()) {
                edgeOriginalVerts[e2] = {i2, i0};
            }
        }

        result.totalEdges = edgeCount.size();

        // Helper to get vertex position from mesh
        auto getVertex = [&mesh](uint64_t idx) -> geom::Vector3 {
            size_t offset = idx * mesh.numProp;
            return {mesh.vertProperties[offset + 0],
                    mesh.vertProperties[offset + 1],
                    mesh.vertProperties[offset + 2]};
        };

        // Classify edges and collect problem edges for visualization
        for (const auto& [edge, count] : edgeCount) {
            if (count == 1) {
                result.boundaryEdges++;
                auto [v0, v1] = edgeOriginalVerts[edge];
                result.boundaryEdgeList.push_back({getVertex(v0), getVertex(v1)});
            } else if (count == 2) {
                result.manifoldEdges++;
            } else {
                result.nonManifoldEdges++;
                auto [v0, v1] = edgeOriginalVerts[edge];
                result.nonManifoldEdgeList.push_back({getVertex(v0), getVertex(v1)});
            }
        }

        return result;
    }

    /// Remove duplicate triangles - no-op for Manifold
    [[nodiscard]] CSG removeDuplicateTriangles() const {
        return *this;
    }

    /// Check if empty
    [[nodiscard]] bool empty() const {
        return m_manifold.IsEmpty();
    }

    /// Get number of triangles
    [[nodiscard]] size_t size() const {
        return m_manifold.NumTri();
    }

    // ========================================================================
    // Static factory methods for primitives using Manifold directly
    // These produce guaranteed watertight meshes
    // ========================================================================

    /// Create a box centered at origin
    static CSG Box(double width, double height, double depth) {
        return CSG(manifold::Manifold::Cube(
            manifold::vec3(width, height, depth),
            true  // center
        ));
    }

    /// Create a cube centered at origin
    static CSG Cube(double size) {
        return Box(size, size, size);
    }

    /// Create a sphere centered at origin
    /// @param radius Radius of the sphere
    /// @param segments Number of circular segments (0 for auto)
    static CSG Sphere(double radius, int segments = 0) {
        return CSG(manifold::Manifold::Sphere(radius, segments));
    }

    /// Create a cylinder centered at origin (along Z axis)
    /// @param radius Radius of the cylinder
    /// @param height Height of the cylinder
    /// @param segments Number of circular segments (0 for auto)
    static CSG Cylinder(double radius, double height, int segments = 0) {
        return CSG(manifold::Manifold::Cylinder(
            height, radius, radius, segments, true  // center
        ));
    }

    /// Create a cone/frustum centered at origin (along Z axis)
    /// @param bottomRadius Radius at z = -height/2
    /// @param topRadius Radius at z = +height/2 (0 for pointed cone)
    /// @param height Height of the cone
    /// @param segments Number of circular segments (0 for auto)
    static CSG Cone(double bottomRadius, double topRadius, double height, int segments = 0) {
        return CSG(manifold::Manifold::Cylinder(
            height, bottomRadius, topRadius, segments, true  // center
        ));
    }

    // ========================================================================
    // Transform methods (return new CSG, original unchanged)
    // ========================================================================

    /// Translate the CSG
    [[nodiscard]] CSG translate(double x, double y, double z) const {
        return CSG(m_manifold.Translate(manifold::vec3(x, y, z)));
    }

    /// Rotate the CSG (angles in degrees)
    [[nodiscard]] CSG rotate(double xDeg, double yDeg, double zDeg) const {
        return CSG(m_manifold.Rotate(xDeg, yDeg, zDeg));
    }

    /// Scale the CSG uniformly
    [[nodiscard]] CSG scale(double s) const {
        return CSG(m_manifold.Scale(manifold::vec3(s, s, s)));
    }

    /// Scale the CSG non-uniformly
    [[nodiscard]] CSG scale(double sx, double sy, double sz) const {
        return CSG(m_manifold.Scale(manifold::vec3(sx, sy, sz)));
    }

    /// Mirror the CSG across a plane through origin with given normal
    [[nodiscard]] CSG mirror(double nx, double ny, double nz) const {
        return CSG(m_manifold.Mirror(manifold::vec3(nx, ny, nz)));
    }

    /// Apply a general affine transform using a 4x4 matrix (column-major)
    /// This uses Manifold's native Transform for efficiency and correctness
    [[nodiscard]] CSG transform(const std::array<double, 16>& mat4x4) const {
        // Manifold's mat3x4 is column-major: 4 columns of vec3 (3 rows, 4 columns)
        // Our input is column-major 4x4:
        //   col0    col1    col2    col3
        //   [0]     [4]     [8]     [12]    <- row 0
        //   [1]     [5]     [9]     [13]    <- row 1
        //   [2]     [6]     [10]    [14]    <- row 2
        //   [3]     [7]     [11]    [15]    <- row 3 (dropped - always 0,0,0,1)
        //
        // mat3x4[i] = column i as vec3 (first 3 elements of our column)
        manifold::mat3x4 mat(
            manifold::vec3(mat4x4[0],  mat4x4[1],  mat4x4[2]),   // column 0
            manifold::vec3(mat4x4[4],  mat4x4[5],  mat4x4[6]),   // column 1
            manifold::vec3(mat4x4[8],  mat4x4[9],  mat4x4[10]),  // column 2
            manifold::vec3(mat4x4[12], mat4x4[13], mat4x4[14])   // column 3 (translation)
        );
        return CSG(m_manifold.Transform(mat));
    }

private:
    manifold::Manifold m_manifold;
};

} // namespace paracad::csg

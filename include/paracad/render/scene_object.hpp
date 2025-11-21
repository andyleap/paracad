#pragma once

#include <string>
#include <vector>
#include <memory>
#include <unordered_map>
#include <glad/glad.h>
#include <glm/glm.hpp>
#include <paracad/geom/geom.hpp>
#include <paracad/csg/csg.hpp>

namespace paracad::render {

/// GPU resources for a mesh
struct MeshResources {
    GLuint vao = 0;
    GLuint vbo = 0;
    GLsizei vertexCount = 0;

    MeshResources() = default;
    ~MeshResources() {
        cleanup();
    }

    // Non-copyable
    MeshResources(const MeshResources&) = delete;
    MeshResources& operator=(const MeshResources&) = delete;

    // Movable
    MeshResources(MeshResources&& other) noexcept
        : vao(other.vao), vbo(other.vbo), vertexCount(other.vertexCount) {
        other.vao = 0;
        other.vbo = 0;
        other.vertexCount = 0;
    }

    MeshResources& operator=(MeshResources&& other) noexcept {
        if (this != &other) {
            cleanup();
            vao = other.vao;
            vbo = other.vbo;
            vertexCount = other.vertexCount;
            other.vao = 0;
            other.vbo = 0;
            other.vertexCount = 0;
        }
        return *this;
    }

    void cleanup() {
        if (vao != 0) {
            glDeleteVertexArrays(1, &vao);
            vao = 0;
        }
        if (vbo != 0) {
            glDeleteBuffers(1, &vbo);
            vbo = 0;
        }
        vertexCount = 0;
    }

    /// Upload mesh data from polygons
    void upload(const std::vector<geom::Polygon>& polygons) {
        // Create VAO and VBO if needed
        if (vao == 0) {
            glGenVertexArrays(1, &vao);
            glGenBuffers(1, &vbo);
        }

        // Convert polygons to flat float array
        std::vector<float> vertices;
        vertices.reserve(polygons.size() * 3 * 6);

        for (const auto& poly : polygons) {
            for (const auto& vertex : poly.vertices) {
                vertices.push_back(static_cast<float>(vertex.pos.x));
                vertices.push_back(static_cast<float>(vertex.pos.y));
                vertices.push_back(static_cast<float>(vertex.pos.z));
                vertices.push_back(static_cast<float>(vertex.normal.x));
                vertices.push_back(static_cast<float>(vertex.normal.y));
                vertices.push_back(static_cast<float>(vertex.normal.z));
            }
        }

        vertexCount = static_cast<GLsizei>(vertices.size() / 6);

        glBindVertexArray(vao);
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(float),
                     vertices.data(), GL_STATIC_DRAW);

        // Position attribute (location = 0)
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)0);
        glEnableVertexAttribArray(0);

        // Normal attribute (location = 1)
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)(3 * sizeof(float)));
        glEnableVertexAttribArray(1);

        glBindVertexArray(0);
    }
};

/// A scene object represents a single part instance with its transform
struct SceneObject {
    std::string id;           // Unique ID for this object
    std::string partId;       // Reference to the part (for caching)
    glm::mat4 transform{1.0f}; // Model transform
    glm::vec3 color{0.7f, 0.7f, 0.7f}; // Object color
    bool visible = true;       // Visibility flag

    SceneObject() = default;
    SceneObject(const std::string& id_, const std::string& partId_)
        : id(id_), partId(partId_) {}
};

/// Cache for part meshes - maps part ID to GPU resources
class MeshCache {
public:
    /// Get or create mesh resources for a part
    /// @param partId The part ID to look up
    /// @return Pointer to mesh resources (never null if part exists in cache)
    MeshResources* get(const std::string& partId) {
        auto it = m_cache.find(partId);
        if (it != m_cache.end()) {
            return it->second.get();
        }
        return nullptr;
    }

    /// Add a mesh to the cache
    /// @param partId The part ID
    /// @param polygons The polygons to upload
    /// @return Pointer to the created mesh resources
    MeshResources* add(const std::string& partId, const std::vector<geom::Polygon>& polygons) {
        auto mesh = std::make_unique<MeshResources>();
        mesh->upload(polygons);
        MeshResources* ptr = mesh.get();
        m_cache[partId] = std::move(mesh);
        return ptr;
    }

    /// Check if a part is in the cache
    bool contains(const std::string& partId) const {
        return m_cache.find(partId) != m_cache.end();
    }

    /// Clear all cached meshes
    void clear() {
        m_cache.clear();
    }

    /// Get the number of cached meshes
    size_t size() const {
        return m_cache.size();
    }

private:
    std::unordered_map<std::string, std::unique_ptr<MeshResources>> m_cache;
};

/// Scene contains multiple objects to render
class Scene {
public:
    /// Add a scene object
    void addObject(SceneObject obj) {
        m_objects.push_back(std::move(obj));
    }

    /// Clear all objects
    void clear() {
        m_objects.clear();
    }

    /// Get all objects
    std::vector<SceneObject>& objects() { return m_objects; }
    const std::vector<SceneObject>& objects() const { return m_objects; }

    /// Get total vertex count (for stats)
    int getTotalVertexCount(const MeshCache& cache) const {
        int total = 0;
        for (const auto& obj : m_objects) {
            if (!obj.visible) continue;
            MeshResources* mesh = const_cast<MeshCache&>(cache).get(obj.partId);
            if (mesh) {
                total += mesh->vertexCount;
            }
        }
        return total;
    }

private:
    std::vector<SceneObject> m_objects;
};

} // namespace paracad::render

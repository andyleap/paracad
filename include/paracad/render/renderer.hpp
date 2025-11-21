#pragma once

#include <vector>
#include <glad/glad.h>
#include <glm/glm.hpp>
#include <paracad/geom/geom.hpp>
#include <paracad/csg/csg.hpp>
#include <paracad/render/shader.hpp>

namespace paracad::render {

/// Mesh renderer for CSG objects
class Renderer {
public:
    Renderer() : m_vao(0), m_vbo(0), m_vertexCount(0) {}

    ~Renderer() {
        cleanup();
    }

    // Non-copyable
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    // Movable
    Renderer(Renderer&& other) noexcept
        : m_vao(other.m_vao)
        , m_vbo(other.m_vbo)
        , m_vertexCount(other.m_vertexCount)
        , m_shader(std::move(other.m_shader))
    {
        other.m_vao = 0;
        other.m_vbo = 0;
        other.m_vertexCount = 0;
    }

    Renderer& operator=(Renderer&& other) noexcept {
        if (this != &other) {
            cleanup();
            m_vao = other.m_vao;
            m_vbo = other.m_vbo;
            m_vertexCount = other.m_vertexCount;
            m_shader = std::move(other.m_shader);
            other.m_vao = 0;
            other.m_vbo = 0;
            other.m_vertexCount = 0;
        }
        return *this;
    }

    /// Initialize the renderer (must be called after OpenGL context is created)
    void init() {
        // Initialize shader
        m_shader.init();

        // Create VAO and VBO
        glGenVertexArrays(1, &m_vao);
        glGenBuffers(1, &m_vbo);

        glBindVertexArray(m_vao);
        glBindBuffer(GL_ARRAY_BUFFER, m_vbo);

        // Position attribute (location = 0)
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)0);
        glEnableVertexAttribArray(0);

        // Normal attribute (location = 1)
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)(3 * sizeof(float)));
        glEnableVertexAttribArray(1);

        glBindVertexArray(0);
    }

    /// Upload mesh data from polygons
    void uploadMesh(const std::vector<geom::Polygon>& polygons) {
        // Convert polygons to flat float array
        // Each vertex: [x, y, z, nx, ny, nz]
        std::vector<float> vertices;
        vertices.reserve(polygons.size() * 3 * 6); // Estimate: triangles * 3 verts * 6 floats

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

        m_vertexCount = static_cast<GLsizei>(vertices.size() / 6);

        glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
        glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(float),
                     vertices.data(), GL_STATIC_DRAW);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
    }

    /// Upload mesh data from CSG object
    void uploadMesh(const csg::CSG& csgObj) {
        uploadMesh(csgObj.polygons());
    }

    /// Draw the uploaded mesh
    void draw(const glm::mat4& model, const glm::mat4& view, const glm::mat4& projection,
              const glm::vec3& lightDir, const glm::vec3& viewPos, const glm::vec3& color) {
        m_shader.use();

        m_shader.setMat4("model", model);
        m_shader.setMat4("view", view);
        m_shader.setMat4("projection", projection);
        m_shader.setVec3("lightDir", lightDir);
        m_shader.setVec3("viewPos", viewPos);
        m_shader.setVec3("objectColor", color);

        glBindVertexArray(m_vao);
        glDrawArrays(GL_TRIANGLES, 0, m_vertexCount);
        glBindVertexArray(0);
    }

    /// Get the shader (for advanced usage)
    Shader& shader() { return m_shader; }
    const Shader& shader() const { return m_shader; }

    /// Get vertex count
    GLsizei vertexCount() const { return m_vertexCount; }

private:
    GLuint m_vao;
    GLuint m_vbo;
    GLsizei m_vertexCount;
    Shader m_shader;

    void cleanup() {
        if (m_vao != 0) {
            glDeleteVertexArrays(1, &m_vao);
            m_vao = 0;
        }
        if (m_vbo != 0) {
            glDeleteBuffers(1, &m_vbo);
            m_vbo = 0;
        }
    }
};

} // namespace paracad::render

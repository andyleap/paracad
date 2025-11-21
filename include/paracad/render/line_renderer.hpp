#pragma once

#include <vector>
#include <stdexcept>
#include <glad/glad.h>
#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <paracad/csg/csg.hpp>

namespace paracad::render {

/// Renderer for line segments (edges, debug visualization)
class LineRenderer {
public:
    LineRenderer() : m_vao(0), m_vbo(0), m_vertexCount(0), m_shader(0), m_initialized(false) {}

    ~LineRenderer() {
        cleanup();
    }

    // Non-copyable
    LineRenderer(const LineRenderer&) = delete;
    LineRenderer& operator=(const LineRenderer&) = delete;

    // Movable
    LineRenderer(LineRenderer&& other) noexcept
        : m_vao(other.m_vao)
        , m_vbo(other.m_vbo)
        , m_vertexCount(other.m_vertexCount)
        , m_shader(other.m_shader)
        , m_initialized(other.m_initialized)
    {
        other.m_vao = 0;
        other.m_vbo = 0;
        other.m_vertexCount = 0;
        other.m_shader = 0;
        other.m_initialized = false;
    }

    LineRenderer& operator=(LineRenderer&& other) noexcept {
        if (this != &other) {
            cleanup();
            m_vao = other.m_vao;
            m_vbo = other.m_vbo;
            m_vertexCount = other.m_vertexCount;
            m_shader = other.m_shader;
            m_initialized = other.m_initialized;
            other.m_vao = 0;
            other.m_vbo = 0;
            other.m_vertexCount = 0;
            other.m_shader = 0;
            other.m_initialized = false;
        }
        return *this;
    }

    /// Initialize the line renderer (must be called after OpenGL context is created)
    void init() {
        if (m_initialized) return;

        // Create shader program
        GLuint vertexShader = compileShader(vertexShaderSource, GL_VERTEX_SHADER);
        GLuint fragmentShader = compileShader(fragmentShaderSource, GL_FRAGMENT_SHADER);

        m_shader = glCreateProgram();
        glAttachShader(m_shader, vertexShader);
        glAttachShader(m_shader, fragmentShader);
        glLinkProgram(m_shader);

        GLint success;
        glGetProgramiv(m_shader, GL_LINK_STATUS, &success);
        if (!success) {
            char infoLog[512];
            glGetProgramInfoLog(m_shader, 512, nullptr, infoLog);
            glDeleteShader(vertexShader);
            glDeleteShader(fragmentShader);
            throw std::runtime_error("Failed to link line shader: " + std::string(infoLog));
        }

        glDeleteShader(vertexShader);
        glDeleteShader(fragmentShader);

        // Create VAO and VBO
        glGenVertexArrays(1, &m_vao);
        glGenBuffers(1, &m_vbo);

        glBindVertexArray(m_vao);
        glBindBuffer(GL_ARRAY_BUFFER, m_vbo);

        // Position attribute (location = 0)
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);
        glEnableVertexAttribArray(0);

        glBindVertexArray(0);

        m_initialized = true;
    }

    /// Upload edge data for rendering
    void uploadEdges(const std::vector<csg::Edge>& edges) {
        if (!m_initialized) return;

        std::vector<float> vertices;
        vertices.reserve(edges.size() * 6); // 2 vertices per edge, 3 floats per vertex

        for (const auto& edge : edges) {
            vertices.push_back(static_cast<float>(edge.v0.x));
            vertices.push_back(static_cast<float>(edge.v0.y));
            vertices.push_back(static_cast<float>(edge.v0.z));
            vertices.push_back(static_cast<float>(edge.v1.x));
            vertices.push_back(static_cast<float>(edge.v1.y));
            vertices.push_back(static_cast<float>(edge.v1.z));
        }

        m_vertexCount = static_cast<GLsizei>(vertices.size() / 3);

        glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
        glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(float),
                     vertices.data(), GL_DYNAMIC_DRAW);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
    }

    /// Clear the uploaded edge data
    void clear() {
        m_vertexCount = 0;
    }

    /// Draw the edges with identity model transform
    void draw(const glm::mat4& view, const glm::mat4& projection,
              const glm::vec3& color, float lineWidth = 3.0f) {
        draw(glm::mat4(1.0f), view, projection, color, lineWidth);
    }

    /// Draw the edges with a model transform
    void draw(const glm::mat4& model, const glm::mat4& view, const glm::mat4& projection,
              const glm::vec3& color, float lineWidth = 3.0f) {
        if (!m_initialized || m_vertexCount == 0) return;

        glUseProgram(m_shader);

        // Set uniforms
        GLint modelLoc = glGetUniformLocation(m_shader, "model");
        glUniformMatrix4fv(modelLoc, 1, GL_FALSE, glm::value_ptr(model));

        GLint viewLoc = glGetUniformLocation(m_shader, "view");
        glUniformMatrix4fv(viewLoc, 1, GL_FALSE, glm::value_ptr(view));

        GLint projLoc = glGetUniformLocation(m_shader, "projection");
        glUniformMatrix4fv(projLoc, 1, GL_FALSE, glm::value_ptr(projection));

        GLint colorLoc = glGetUniformLocation(m_shader, "lineColor");
        glUniform3fv(colorLoc, 1, glm::value_ptr(color));

        // Save line width state
        GLfloat prevLineWidth;
        glGetFloatv(GL_LINE_WIDTH, &prevLineWidth);
        glLineWidth(lineWidth);

        // Disable depth test for overlay effect (lines always visible)
        glDisable(GL_DEPTH_TEST);

        glBindVertexArray(m_vao);
        glDrawArrays(GL_LINES, 0, m_vertexCount);
        glBindVertexArray(0);

        // Restore state
        glEnable(GL_DEPTH_TEST);
        glLineWidth(prevLineWidth);
    }

    /// Check if edges are loaded
    bool hasEdges() const { return m_vertexCount > 0; }

    /// Get number of edges
    size_t edgeCount() const { return m_vertexCount / 2; }

private:
    GLuint m_vao;
    GLuint m_vbo;
    GLsizei m_vertexCount;
    GLuint m_shader;
    bool m_initialized;

    void cleanup() {
        if (m_vao != 0) {
            glDeleteVertexArrays(1, &m_vao);
            m_vao = 0;
        }
        if (m_vbo != 0) {
            glDeleteBuffers(1, &m_vbo);
            m_vbo = 0;
        }
        if (m_shader != 0) {
            glDeleteProgram(m_shader);
            m_shader = 0;
        }
        m_vertexCount = 0;
        m_initialized = false;
    }

    static GLuint compileShader(const char* source, GLenum type) {
        GLuint shader = glCreateShader(type);
        glShaderSource(shader, 1, &source, nullptr);
        glCompileShader(shader);

        GLint success;
        glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
        if (!success) {
            char infoLog[512];
            glGetShaderInfoLog(shader, 512, nullptr, infoLog);
            const char* typeName = (type == GL_VERTEX_SHADER) ? "VERTEX" : "FRAGMENT";
            throw std::runtime_error("Failed to compile " + std::string(typeName) +
                                     " shader: " + std::string(infoLog));
        }

        return shader;
    }

    static constexpr const char* vertexShaderSource = R"(
#version 410 core
layout(location = 0) in vec3 position;

uniform mat4 model;
uniform mat4 view;
uniform mat4 projection;

void main() {
    gl_Position = projection * view * model * vec4(position, 1.0);
}
)";

    static constexpr const char* fragmentShaderSource = R"(
#version 410 core
out vec4 FragColor;

uniform vec3 lineColor;

void main() {
    FragColor = vec4(lineColor, 1.0);
}
)";
};

} // namespace paracad::render

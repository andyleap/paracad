#pragma once

#include <vector>
#include <stdexcept>
#include <glad/glad.h>
#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>

namespace paracad::render {

/// Ground plane grid with procedural lines
class Grid {
public:
    Grid() : m_vao(0), m_vbo(0), m_vertexCount(0), m_shader(0) {}

    ~Grid() {
        cleanup();
    }

    // Non-copyable
    Grid(const Grid&) = delete;
    Grid& operator=(const Grid&) = delete;

    /// Initialize the grid (must be called after OpenGL context is created)
    void init(float size = 1000.0f) {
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
            throw std::runtime_error("Failed to link grid shader: " + std::string(infoLog));
        }

        glDeleteShader(vertexShader);
        glDeleteShader(fragmentShader);

        // Generate grid vertices (simple quad covering the ground plane)
        float halfSize = size / 2.0f;
        std::vector<float> vertices = {
            -halfSize, -halfSize, 0.0f,
             halfSize, -halfSize, 0.0f,
             halfSize,  halfSize, 0.0f,

            -halfSize, -halfSize, 0.0f,
             halfSize,  halfSize, 0.0f,
            -halfSize,  halfSize, 0.0f,
        };

        m_vertexCount = static_cast<GLsizei>(vertices.size() / 3);

        // Create VAO and VBO
        glGenVertexArrays(1, &m_vao);
        glGenBuffers(1, &m_vbo);

        glBindVertexArray(m_vao);
        glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
        glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(float),
                     vertices.data(), GL_STATIC_DRAW);

        // Position attribute
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);

        glBindVertexArray(0);
    }

    /// Draw the grid
    void draw(const glm::mat4& view, const glm::mat4& projection) {
        glUseProgram(m_shader);

        // Set uniforms
        GLint viewLoc = glGetUniformLocation(m_shader, "view");
        glUniformMatrix4fv(viewLoc, 1, GL_FALSE, glm::value_ptr(view));

        GLint projLoc = glGetUniformLocation(m_shader, "projection");
        glUniformMatrix4fv(projLoc, 1, GL_FALSE, glm::value_ptr(projection));

        GLint colorLoc = glGetUniformLocation(m_shader, "gridColor");
        glUniform3f(colorLoc, 0.4f, 0.4f, 0.4f);  // Gray color

        GLint gridSizeLoc = glGetUniformLocation(m_shader, "gridSize");
        glUniform1f(gridSizeLoc, 10.0f);  // Minor grid every 10 units

        GLint majorGridSizeLoc = glGetUniformLocation(m_shader, "majorGridSize");
        glUniform1f(majorGridSizeLoc, 100.0f);  // Major grid every 100 units

        // Enable blending for transparency
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

        glBindVertexArray(m_vao);
        glDrawArrays(GL_TRIANGLES, 0, m_vertexCount);
        glBindVertexArray(0);

        glDisable(GL_BLEND);
    }

private:
    GLuint m_vao;
    GLuint m_vbo;
    GLsizei m_vertexCount;
    GLuint m_shader;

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

uniform mat4 view;
uniform mat4 projection;

out vec3 worldPos;

void main() {
    worldPos = position;
    gl_Position = projection * view * vec4(position, 1.0);
}
)";

    static constexpr const char* fragmentShaderSource = R"(
#version 410 core
in vec3 worldPos;
out vec4 FragColor;

uniform vec3 gridColor;
uniform float gridSize;
uniform float majorGridSize;

void main() {
    // Calculate grid lines
    vec2 coord = worldPos.xy / gridSize;
    vec2 grid = abs(fract(coord - 0.5) - 0.5) / fwidth(coord);
    float line = min(grid.x, grid.y);

    // Major grid lines
    vec2 majorCoord = worldPos.xy / majorGridSize;
    vec2 majorGrid = abs(fract(majorCoord - 0.5) - 0.5) / fwidth(majorCoord);
    float majorLine = min(majorGrid.x, majorGrid.y);

    // Combine lines
    float alpha = 1.0 - min(line, 1.0);
    float majorAlpha = 1.0 - min(majorLine, 1.0);

    // Make major lines thicker/more visible
    alpha = max(alpha * 0.3, majorAlpha * 0.6);

    // Fade out with distance from center
    float dist = length(worldPos.xy);
    float fadeFactor = 1.0 - smoothstep(400.0, 600.0, dist);
    alpha *= fadeFactor;

    if (alpha < 0.01) discard;

    FragColor = vec4(gridColor, alpha);
}
)";
};

} // namespace paracad::render

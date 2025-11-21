#pragma once

#include <string>
#include <stdexcept>
#include <glad/glad.h>
#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>

namespace paracad::render {

/// Phong lighting shader for 3D mesh rendering
class Shader {
public:
    Shader() : m_program(0) {}

    ~Shader() {
        if (m_program != 0) {
            glDeleteProgram(m_program);
        }
    }

    // Non-copyable
    Shader(const Shader&) = delete;
    Shader& operator=(const Shader&) = delete;

    // Movable
    Shader(Shader&& other) noexcept : m_program(other.m_program) {
        other.m_program = 0;
    }

    Shader& operator=(Shader&& other) noexcept {
        if (this != &other) {
            if (m_program != 0) {
                glDeleteProgram(m_program);
            }
            m_program = other.m_program;
            other.m_program = 0;
        }
        return *this;
    }

    /// Initialize the shader (must be called after OpenGL context is created)
    void init() {
        GLuint vertexShader = compileShader(vertexShaderSource, GL_VERTEX_SHADER);
        GLuint fragmentShader = compileShader(fragmentShaderSource, GL_FRAGMENT_SHADER);

        m_program = glCreateProgram();
        glAttachShader(m_program, vertexShader);
        glAttachShader(m_program, fragmentShader);
        glLinkProgram(m_program);

        // Check for linking errors
        GLint success;
        glGetProgramiv(m_program, GL_LINK_STATUS, &success);
        if (!success) {
            char infoLog[512];
            glGetProgramInfoLog(m_program, 512, nullptr, infoLog);
            glDeleteShader(vertexShader);
            glDeleteShader(fragmentShader);
            throw std::runtime_error("Failed to link shader program: " + std::string(infoLog));
        }

        glDeleteShader(vertexShader);
        glDeleteShader(fragmentShader);
    }

    /// Use this shader program
    void use() const {
        glUseProgram(m_program);
    }

    /// Set a mat4 uniform
    void setMat4(const std::string& name, const glm::mat4& value) const {
        GLint location = glGetUniformLocation(m_program, name.c_str());
        glUniformMatrix4fv(location, 1, GL_FALSE, glm::value_ptr(value));
    }

    /// Set a vec3 uniform
    void setVec3(const std::string& name, const glm::vec3& value) const {
        GLint location = glGetUniformLocation(m_program, name.c_str());
        glUniform3f(location, value.x, value.y, value.z);
    }

    /// Set a vec3 uniform from float components
    void setVec3(const std::string& name, float x, float y, float z) const {
        GLint location = glGetUniformLocation(m_program, name.c_str());
        glUniform3f(location, x, y, z);
    }

    /// Set a float uniform
    void setFloat(const std::string& name, float value) const {
        GLint location = glGetUniformLocation(m_program, name.c_str());
        glUniform1f(location, value);
    }

    /// Get the program ID
    GLuint program() const { return m_program; }

private:
    GLuint m_program;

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

    // Vertex shader source
    static constexpr const char* vertexShaderSource = R"(
#version 410 core

layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;

uniform mat4 model;
uniform mat4 view;
uniform mat4 projection;

out vec3 fragPos;
out vec3 fragNormal;

void main() {
    vec4 worldPos = model * vec4(position, 1.0);
    fragPos = worldPos.xyz;
    fragNormal = mat3(transpose(inverse(model))) * normal;
    gl_Position = projection * view * worldPos;
}
)";

    // Fragment shader source (Phong lighting)
    static constexpr const char* fragmentShaderSource = R"(
#version 410 core

in vec3 fragPos;
in vec3 fragNormal;

uniform vec3 lightDir;
uniform vec3 viewPos;
uniform vec3 objectColor;
uniform float alpha;

out vec4 fragColor;

void main() {
    // Ambient
    float ambientStrength = 0.3;
    vec3 ambient = ambientStrength * objectColor;

    // Diffuse
    vec3 norm = normalize(fragNormal);
    vec3 lightDirection = normalize(lightDir);
    float diff = max(dot(norm, lightDirection), 0.0);
    vec3 diffuse = diff * objectColor;

    // Specular
    float specularStrength = 0.5;
    vec3 viewDir = normalize(viewPos - fragPos);
    vec3 reflectDir = reflect(-lightDirection, norm);
    float spec = pow(max(dot(viewDir, reflectDir), 0.0), 32.0);
    vec3 specular = specularStrength * spec * vec3(1.0, 1.0, 1.0);

    vec3 result = ambient + diffuse + specular;
    fragColor = vec4(result, alpha);
}
)";
};

} // namespace paracad::render

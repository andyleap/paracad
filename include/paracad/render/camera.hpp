#pragma once

#include <cmath>
#include <algorithm>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace paracad::render {

/// Input state for camera control (framework-agnostic)
struct InputState {
    // Mouse buttons
    bool mouseLeftDown = false;
    bool mouseRightDown = false;
    bool mouseMiddleDown = false;

    // Mouse delta (for dragging operations)
    glm::vec2 mouseDelta{0.0f, 0.0f};

    // Mouse wheel
    float mouseWheel = 0.0f;

    // Keyboard keys
    bool keyW = false;
    bool keyA = false;
    bool keyS = false;
    bool keyD = false;
    bool keyQ = false;
    bool keyE = false;
    bool keyR = false;
    bool keyShift = false;
};

/// Camera animation state
struct CameraAnimation {
    bool active = false;
    glm::vec3 startPos{0.0f};
    glm::vec3 startTarget{0.0f};
    glm::vec3 startUp{0.0f, 0.0f, 1.0f};
    glm::vec3 endPos{0.0f};
    glm::vec3 endTarget{0.0f};
    glm::vec3 endUp{0.0f, 0.0f, 1.0f};
    float duration = 0.0f;
    float elapsed = 0.0f;
};

/// Orbit camera with Z-up coordinate system
class Camera {
public:
    Camera(float aspectRatio = 16.0f / 9.0f)
        : m_position{0.0f, -200.0f, 0.0f}
        , m_target{0.0f, 0.0f, 0.0f}
        , m_up{0.0f, 0.0f, 1.0f}
        , m_distance(200.0f)
        , m_yaw(0.0f)
        , m_pitch(0.0f)
        , m_fov(45.0f)
        , m_aspectRatio(aspectRatio)
        , m_near(0.1f)
        , m_far(10000.0f)
        , m_moveSpeed(50.0f)
        , m_sensitivity(0.5f)
    {
        calculateYawPitchFromPosition();
    }

    /// Get the view matrix
    glm::mat4 viewMatrix() const {
        return glm::lookAt(m_position, m_target, m_up);
    }

    /// Get the projection matrix
    glm::mat4 projectionMatrix() const {
        return glm::perspective(glm::radians(m_fov), m_aspectRatio, m_near, m_far);
    }

    /// Get camera target (orbit point)
    glm::vec3 getTarget() const { return m_target; }

    /// Check if currently orbiting with mouse
    bool isOrbiting() const { return m_isOrbiting; }

    /// Update camera based on input state
    void update(const InputState& input, float deltaTime) {
        // Handle camera animation if active
        if (m_animation.active) {
            if (isManualInput(input)) {
                // User is manually controlling camera, cancel animation
                m_animation.active = false;
            } else {
                // Continue animation
                m_animation.elapsed += deltaTime;
                float t = m_animation.elapsed / m_animation.duration;

                if (t >= 1.0f) {
                    // Animation complete - snap to final position
                    m_position = m_animation.endPos;
                    m_target = m_animation.endTarget;
                    m_up = m_animation.endUp;
                    m_distance = glm::length(m_position - m_target);
                    calculateYawPitchFromPosition();
                    m_animation.active = false;
                } else {
                    // Interpolate with easing
                    float easedT = easeInOutCubic(t);
                    m_position = glm::mix(m_animation.startPos, m_animation.endPos, easedT);
                    m_target = glm::mix(m_animation.startTarget, m_animation.endTarget, easedT);
                    m_up = slerpVec3(m_animation.startUp, m_animation.endUp, easedT);
                    m_distance = glm::length(m_position - m_target);
                    calculateYawPitchFromPosition();
                }
                return; // Don't process manual input during animation
            }
        }

        // Keyboard movement - scale with distance for better control
        // Use a percentage of current distance so movement feels natural at all zoom levels
        float moveSpeed = std::max(m_distance * 0.5f, 1.0f) * deltaTime;
        if (input.keyShift) {
            moveSpeed *= 2.0f;
        }

        glm::vec3 forward = glm::normalize(m_target - m_position);
        glm::vec3 right = glm::normalize(glm::cross(forward, m_up));
        glm::vec3 cameraUp = glm::normalize(glm::cross(right, forward));

        if (input.keyW) {
            m_position += forward * moveSpeed;
            m_target += forward * moveSpeed;
        }
        if (input.keyS) {
            m_position -= forward * moveSpeed;
            m_target -= forward * moveSpeed;
        }
        if (input.keyA) {
            m_position -= right * moveSpeed;
            m_target -= right * moveSpeed;
        }
        if (input.keyD) {
            m_position += right * moveSpeed;
            m_target += right * moveSpeed;
        }
        if (input.keyQ) {
            m_position -= m_up * moveSpeed;
            m_target -= m_up * moveSpeed;
        }
        if (input.keyE) {
            m_position += m_up * moveSpeed;
            m_target += m_up * moveSpeed;
        }

        // Reset camera
        if (input.keyR) {
            m_position = glm::vec3{0.0f, -200.0f, 0.0f};
            m_target = glm::vec3{0.0f, 0.0f, 0.0f};
            m_yaw = 0.0f;
            m_pitch = 0.0f;
            m_distance = 200.0f;
            updatePosition();
        }

        // Mouse orbit (left button)
        if (input.mouseLeftDown && (input.mouseDelta.x != 0 || input.mouseDelta.y != 0)) {
            m_isOrbiting = true;
            float xoffset = input.mouseDelta.x * m_sensitivity;
            float yoffset = input.mouseDelta.y * m_sensitivity;

            m_yaw += xoffset;
            m_pitch += yoffset;

            // Constrain pitch
            m_pitch = std::clamp(m_pitch, -89.0f, 89.0f);

            updatePosition();
        } else if (!input.mouseLeftDown) {
            m_isOrbiting = false;
        }

        // Mouse pan (right button)
        if (input.mouseRightDown && (input.mouseDelta.x != 0 || input.mouseDelta.y != 0)) {
            // Adaptive pan speed based on distance
            float panSpeed = std::max(m_distance * 0.002f, 0.01f);
            float xoffset = input.mouseDelta.x * panSpeed;
            float yoffset = input.mouseDelta.y * panSpeed;

            m_target -= right * xoffset;
            m_target += cameraUp * yoffset;
            m_position -= right * xoffset;
            m_position += cameraUp * yoffset;
        }

        // Mouse wheel zoom
        if (input.mouseWheel != 0) {
            handleScroll(input.mouseWheel);
        }
    }

    /// Handle scroll wheel zoom
    void handleScroll(float yoffset) {
        // Adaptive zoom speed based on current distance
        float zoomSpeed = std::max(m_distance * 0.1f, 1.0f);

        m_distance -= yoffset * zoomSpeed;
        m_distance = std::clamp(m_distance, 0.1f, 5000.0f);
        updatePosition();
    }

    /// Start a smooth camera animation
    void animateTo(const glm::vec3& targetPos, const glm::vec3& targetLookAt,
                   const glm::vec3& targetUp, float duration) {
        m_animation.active = true;
        m_animation.startPos = m_position;
        m_animation.startTarget = m_target;
        m_animation.startUp = m_up;
        m_animation.endPos = targetPos;
        m_animation.endTarget = targetLookAt;
        m_animation.endUp = targetUp;
        m_animation.duration = duration;
        m_animation.elapsed = 0.0f;
    }

    // Setters
    void setAspectRatio(float aspectRatio) { m_aspectRatio = aspectRatio; }

    void setPosition(const glm::vec3& pos) {
        m_position = pos;
        m_distance = glm::length(m_position - m_target);
        calculateYawPitchFromPosition();
    }

    void setTarget(const glm::vec3& target) {
        m_target = target;
        m_distance = glm::length(m_position - m_target);
    }

    void setUp(const glm::vec3& up) {
        m_up = glm::normalize(up);
    }

    // Getters
    const glm::vec3& position() const { return m_position; }
    const glm::vec3& target() const { return m_target; }
    const glm::vec3& up() const { return m_up; }
    float distance() const { return m_distance; }
    float fov() const { return m_fov; }
    float aspectRatio() const { return m_aspectRatio; }

private:
    glm::vec3 m_position;
    glm::vec3 m_target;
    glm::vec3 m_up;

    float m_distance;
    float m_yaw;
    float m_pitch;

    float m_fov;
    float m_aspectRatio;
    float m_near;
    float m_far;

    float m_moveSpeed;
    float m_sensitivity;
    bool m_isOrbiting = false;  // Track if actively orbiting

    CameraAnimation m_animation;

    bool isManualInput(const InputState& input) const {
        if (input.mouseLeftDown && (input.mouseDelta.x != 0 || input.mouseDelta.y != 0)) {
            return true;
        }
        if (input.mouseRightDown && (input.mouseDelta.x != 0 || input.mouseDelta.y != 0)) {
            return true;
        }
        if (input.mouseWheel != 0) {
            return true;
        }
        if (input.keyW || input.keyA || input.keyS || input.keyD ||
            input.keyQ || input.keyE || input.keyR) {
            return true;
        }
        return false;
    }

    void updatePosition() {
        // Calculate new camera position based on yaw, pitch, and distance
        // Z-up coordinate system: pitch controls vertical (Z), yaw controls horizontal rotation
        float x = m_distance * std::cos(glm::radians(-m_yaw)) * std::cos(glm::radians(m_pitch));
        float y = m_distance * std::sin(glm::radians(-m_yaw)) * std::cos(glm::radians(m_pitch));
        float z = m_distance * std::sin(glm::radians(m_pitch));

        m_position = m_target + glm::vec3{x, y, z};
    }

    void calculateYawPitchFromPosition() {
        glm::vec3 dir = m_position - m_target;
        if (glm::length(dir) < 0.0001f) {
            return;
        }
        dir = glm::normalize(dir);

        m_pitch = glm::degrees(std::asin(dir.z));
        m_yaw = -glm::degrees(std::atan2(dir.y, dir.x));
    }

    static float easeInOutCubic(float t) {
        if (t < 0.5f) {
            return 4.0f * t * t * t;
        }
        float p = -2.0f * t + 2.0f;
        return 1.0f - p * p * p / 2.0f;
    }

    static glm::vec3 slerpVec3(const glm::vec3& a, const glm::vec3& b, float t) {
        glm::vec3 na = glm::normalize(a);
        glm::vec3 nb = glm::normalize(b);

        float dot = glm::dot(na, nb);

        // If vectors are nearly parallel, use regular lerp
        if (dot > 0.9995f) {
            return glm::normalize(glm::mix(na, nb, t));
        }

        dot = std::clamp(dot, -1.0f, 1.0f);
        float theta = std::acos(dot);
        float sinTheta = std::sin(theta);

        float wa = std::sin((1.0f - t) * theta) / sinTheta;
        float wb = std::sin(t * theta) / sinTheta;

        return na * wa + nb * wb;
    }
};

} // namespace paracad::render

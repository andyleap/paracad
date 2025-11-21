#pragma once

#include <string>
#include <vector>
#include <memory>
#include <cmath>
#include <glm/glm.hpp>
#include <paracad/render/camera.hpp>
#include <paracad/ui/framebuffer.hpp>

// Forward declarations to avoid circular dependency
namespace paracad::assembly {
    struct Timeline;
    class Interpreter;
}

namespace paracad::ui {

/// Animation state for a viewport
struct ViewportAnimationState {
    bool enabled = false;                           // Whether this viewport's view has a timeline
    std::string viewID;                             // The view ID being displayed
    std::string timelineID;                         // ID of the timeline being played
    std::string assemblyID;                         // Which assembly is being animated
    const assembly::Timeline* timeline = nullptr;   // Direct pointer to timeline
    double currentTime = 0.0;                       // Current playback time in seconds
    double lastFrameTime = 0.0;                     // Time from last frame (for detecting manual changes)
    bool playing = false;                           // Whether animation is currently playing
    bool loop = false;                              // Whether to loop the animation
    bool boomerang = false;                         // Whether to play forward then reverse (ping-pong)
    bool reverse = false;                           // Current playback direction (for boomerang)
    double duration = 0.0;                          // Total duration of the timeline
    double playbackRate = 1.0;                      // Speed multiplier (1.0 = normal speed)
    bool isStatic = false;                          // Whether this is a static view (no controls shown)
    bool needsSceneRebuild = true;                  // Dirty flag for scene updates
};

/// Scene object data for rendering (mirrors Interpreter::SceneObjectData to avoid circular deps)
struct ViewportSceneObject {
    std::string id;          // Unique instance ID
    std::string partId;      // Reference to part for mesh lookup
    glm::mat4 transform;     // Model transform
    std::array<float, 3> color = {0.7f, 0.7f, 0.7f};
    bool visible = true;
};

/// Debug scene object for transparent overlay rendering
struct ViewportDebugObject {
    std::string id;                // Unique debug instance ID
    std::string debugMeshId;       // Reference to debug mesh in cache
    glm::mat4 transform;           // Accumulated model transform
    std::array<float, 3> color = {1.0f, 0.5f, 0.0f};  // Default orange
    float alpha = 0.3f;            // Default 30% opacity
    bool visible = true;
};

/// Single highlight object entry
struct ViewportHighlightEntry {
    std::string meshId;            // Reference to mesh in cache (intermediate mesh)
    glm::mat4 transform;           // Transform for the highlighted node
    std::array<float, 3> color = {1.0f, 0.5f, 0.0f};  // Orange highlight
    float alpha = 0.3f;            // 30% opacity
};

/// Highlight state for render tree selection (supports multiple highlights)
struct ViewportHighlight {
    std::vector<ViewportHighlightEntry> entries;  // All active highlights
    bool active = false;           // Whether any highlights are active

    // Legacy single-highlight accessors for backward compatibility
    const std::string& meshId() const {
        static std::string empty;
        return entries.empty() ? empty : entries[0].meshId;
    }
    const glm::mat4& transform() const {
        static glm::mat4 identity(1.0f);
        return entries.empty() ? identity : entries[0].transform;
    }
    const std::array<float, 3>& color() const {
        static std::array<float, 3> defaultColor = {1.0f, 0.5f, 0.0f};
        return entries.empty() ? defaultColor : entries[0].color;
    }
    float alpha() const {
        return entries.empty() ? 0.3f : entries[0].alpha;
    }
};

/// Configuration for creating a viewport (serializable, no OpenGL resources)
struct ViewportConfig {
    std::string id;
    std::string title;
    std::string sceneID;
    std::string cameraPreset = "perspective"; // "perspective", "top", "front", "right", etc.
    int width = 800;
    int height = 600;
    bool showGrid = true;
    bool wireframe = false;
};

/// Single independent 3D viewport with its own camera and framebuffer
class Viewport {
public:
    Viewport() = default;

    ~Viewport() {
        cleanup();
    }

    // Non-copyable
    Viewport(const Viewport&) = delete;
    Viewport& operator=(const Viewport&) = delete;

    // Movable
    Viewport(Viewport&& other) noexcept = default;
    Viewport& operator=(Viewport&& other) noexcept = default;

    /// Initialize the viewport with the given configuration
    void init(const ViewportConfig& config) {
        m_id = config.id;
        m_title = config.title;
        m_sceneID = config.sceneID;
        m_width = config.width;
        m_height = config.height;
        m_showGrid = config.showGrid;
        m_wireframe = config.wireframe;

        // Calculate aspect ratio
        float aspectRatio = static_cast<float>(config.width) / static_cast<float>(config.height);

        // Create camera with aspect ratio (Camera initializes in constructor)
        m_camera = render::Camera(aspectRatio);
        applyCameraPreset(config.cameraPreset);

        // Create framebuffer
        m_framebuffer.init(config.width, config.height);

        // Initialize animation state
        m_animation = ViewportAnimationState{};
        m_animation.playbackRate = 1.0;
    }

    /// Resize the viewport and framebuffer
    void resize(int width, int height) {
        if (m_width == width && m_height == height) {
            return;
        }

        m_width = width;
        m_height = height;

        // Update camera aspect ratio
        float aspectRatio = static_cast<float>(width) / static_cast<float>(height);
        m_camera.setAspectRatio(aspectRatio);

        // Resize framebuffer
        m_framebuffer.resize(width, height);
    }

    /// Update the camera based on input
    void update(const render::InputState& input, float deltaTime) {
        m_camera.update(input, deltaTime);
    }

    /// Advance animation time if playing
    /// @return true if animation state changed (needs scene rebuild)
    bool updateAnimation(float deltaTime) {
        if (!m_animation.enabled || !m_animation.playing || !m_animation.timeline) {
            return false;
        }

        double prevTime = m_animation.currentTime;

        // Advance time in the current direction
        double delta = deltaTime * m_animation.playbackRate;
        if (m_animation.reverse) {
            m_animation.currentTime -= delta;
        } else {
            m_animation.currentTime += delta;
        }

        // Handle boomerang mode (ping-pong)
        if (m_animation.boomerang) {
            if (!m_animation.reverse && m_animation.currentTime >= m_animation.duration) {
                // Hit the end going forward, reverse direction
                m_animation.currentTime = m_animation.duration;
                m_animation.reverse = true;
            } else if (m_animation.reverse && m_animation.currentTime <= 0) {
                // Hit the start going backward
                m_animation.currentTime = 0.0;
                if (m_animation.loop) {
                    // Start forward again
                    m_animation.reverse = false;
                } else {
                    // Stop at start
                    m_animation.playing = false;
                }
            }
        }
        // Handle regular looping (no boomerang)
        else if (m_animation.loop && m_animation.duration > 0) {
            if (m_animation.currentTime >= m_animation.duration) {
                m_animation.currentTime = std::fmod(m_animation.currentTime, m_animation.duration);
            }
        } else {
            // No loop, no boomerang - stop at end
            if (m_animation.currentTime >= m_animation.duration) {
                m_animation.currentTime = m_animation.duration;
                m_animation.playing = false;
            }
        }

        // Mark for rebuild if time actually changed
        if (m_animation.currentTime != prevTime) {
            m_animation.needsSceneRebuild = true;
            return true;
        }
        return false;
    }

    /// Get the camera's view matrix
    glm::mat4 getViewMatrix() const { return m_camera.viewMatrix(); }

    /// Get the camera's projection matrix
    glm::mat4 getProjectionMatrix() const { return m_camera.projectionMatrix(); }

    /// Get the camera's position
    glm::vec3 getViewPosition() const { return m_camera.position(); }

    // Accessors
    const std::string& getID() const { return m_id; }
    const std::string& getTitle() const { return m_title; }
    const std::string& getSceneID() const { return m_sceneID; }
    void setSceneID(const std::string& sceneID) { m_sceneID = sceneID; }

    int getWidth() const { return m_width; }
    int getHeight() const { return m_height; }

    bool getShowGrid() const { return m_showGrid; }
    void setShowGrid(bool show) { m_showGrid = show; }

    bool getWireframe() const { return m_wireframe; }
    void setWireframe(bool wireframe) { m_wireframe = wireframe; }

    render::Camera& getCamera() { return m_camera; }
    const render::Camera& getCamera() const { return m_camera; }

    Framebuffer& getFramebuffer() { return m_framebuffer; }
    const Framebuffer& getFramebuffer() const { return m_framebuffer; }

    ViewportAnimationState& getAnimation() { return m_animation; }
    const ViewportAnimationState& getAnimation() const { return m_animation; }

    // Scene object accessors
    std::vector<ViewportSceneObject>& getSceneObjects() { return m_sceneObjects; }
    const std::vector<ViewportSceneObject>& getSceneObjects() const { return m_sceneObjects; }
    void setSceneObjects(std::vector<ViewportSceneObject> objects) {
        m_sceneObjects = std::move(objects);
    }

    // Debug object accessors
    std::vector<ViewportDebugObject>& getDebugObjects() { return m_debugObjects; }
    const std::vector<ViewportDebugObject>& getDebugObjects() const { return m_debugObjects; }
    void setDebugObjects(std::vector<ViewportDebugObject> objects) {
        m_debugObjects = std::move(objects);
    }

    // Highlight accessors (for render tree selection)
    const ViewportHighlight& getHighlight() const { return m_highlight; }

    /// Add a highlight entry (supports multiple highlights)
    void addHighlight(const std::string& meshId, const glm::mat4& transform) {
        ViewportHighlightEntry entry;
        entry.meshId = meshId;
        entry.transform = transform;
        m_highlight.entries.push_back(entry);
        m_highlight.active = true;
    }

    /// Set a single highlight (clears any existing, for backward compatibility)
    void setHighlight(const std::string& meshId, const glm::mat4& transform) {
        m_highlight.entries.clear();
        addHighlight(meshId, transform);
    }

    void clearHighlight() {
        m_highlight.active = false;
        m_highlight.entries.clear();
    }

    // Animation transport controls
    void play() {
        if (m_animation.enabled) {
            m_animation.playing = true;
        }
    }

    void pause() {
        m_animation.playing = false;
    }

    void stop() {
        m_animation.playing = false;
        m_animation.currentTime = 0.0;
        m_animation.reverse = false;
        m_animation.needsSceneRebuild = true;
    }

    void togglePlay() {
        if (m_animation.playing) {
            pause();
        } else {
            play();
        }
    }

    void setAnimationTime(double time) {
        if (m_animation.duration > 0) {
            m_animation.currentTime = std::clamp(time, 0.0, m_animation.duration);
            m_animation.needsSceneRebuild = true;
        }
    }

    double getAnimationProgress() const {
        if (m_animation.duration <= 0) return 0.0;
        return m_animation.currentTime / m_animation.duration;
    }

    /// Apply a camera preset
    void applyCameraPreset(const std::string& preset) {
        if (preset == "top") {
            // Top-down view (looking down Z axis in Z-up system)
            m_camera.setPosition(glm::vec3{0, 0, 200});
            m_camera.setTarget(glm::vec3{0, 0, 0});
            m_camera.setUp(glm::vec3{0, 1, 0}); // Y points "up" in top view
        }
        else if (preset == "front") {
            // Front view (looking along -Y axis in Z-up system)
            m_camera.setPosition(glm::vec3{0, -200, 0});
            m_camera.setTarget(glm::vec3{0, 0, 0});
            m_camera.setUp(glm::vec3{0, 0, 1}); // Z is up
        }
        else if (preset == "right") {
            // Right side view (looking along -X axis in Z-up system)
            m_camera.setPosition(glm::vec3{200, 0, 0});
            m_camera.setTarget(glm::vec3{0, 0, 0});
            m_camera.setUp(glm::vec3{0, 0, 1}); // Z is up
        }
        else if (preset == "left") {
            // Left side view (looking along +X axis in Z-up system)
            m_camera.setPosition(glm::vec3{-200, 0, 0});
            m_camera.setTarget(glm::vec3{0, 0, 0});
            m_camera.setUp(glm::vec3{0, 0, 1}); // Z is up
        }
        else if (preset == "bottom") {
            // Bottom view (looking up Z axis in Z-up system)
            m_camera.setPosition(glm::vec3{0, 0, -200});
            m_camera.setTarget(glm::vec3{0, 0, 0});
            m_camera.setUp(glm::vec3{0, -1, 0}); // -Y points "up" in bottom view
        }
        else if (preset == "back") {
            // Back view (looking along +Y axis in Z-up system)
            m_camera.setPosition(glm::vec3{0, 200, 0});
            m_camera.setTarget(glm::vec3{0, 0, 0});
            m_camera.setUp(glm::vec3{0, 0, 1}); // Z is up
        }
        else {
            // Default perspective view (45-degree angle)
            // Use Z-up coordinate system
            m_camera.setPosition(glm::vec3{0, -200, 0});
            m_camera.setTarget(glm::vec3{0, 0, 0});
            m_camera.setUp(glm::vec3{0, 0, 1});
        }
    }

private:
    std::string m_id;
    std::string m_title;
    std::string m_sceneID;
    int m_width = 0;
    int m_height = 0;
    bool m_showGrid = true;
    bool m_wireframe = false;

    render::Camera m_camera;
    Framebuffer m_framebuffer;
    ViewportAnimationState m_animation;
    std::vector<ViewportSceneObject> m_sceneObjects;
    std::vector<ViewportDebugObject> m_debugObjects;
    ViewportHighlight m_highlight;

    void cleanup() {
        // Framebuffer cleanup is automatic via destructor
    }
};

} // namespace paracad::ui

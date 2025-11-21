#pragma once

#include <string>
#include <vector>
#include <unordered_map>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <algorithm>
#include <paracad/ui/viewport.hpp>

namespace paracad::ui {

/// Manages a collection of viewports with thread-safe access
class ViewportManager {
public:
    ViewportManager() = default;

    ~ViewportManager() {
        clear();
    }

    // Non-copyable
    ViewportManager(const ViewportManager&) = delete;
    ViewportManager& operator=(const ViewportManager&) = delete;

    /// Create a new viewport with the given configuration
    /// @throws std::runtime_error if viewport with same ID already exists
    Viewport* createViewport(const ViewportConfig& config) {
        std::lock_guard<std::mutex> lock(m_mutex);

        // Check if viewport with this ID already exists
        if (m_viewports.find(config.id) != m_viewports.end()) {
            throw std::runtime_error("Viewport with ID " + config.id + " already exists");
        }

        // Create the viewport
        auto viewport = std::make_unique<Viewport>();
        viewport->init(config);

        // Get raw pointer before moving
        Viewport* ptr = viewport.get();

        // Add to collection
        m_viewports[config.id] = std::move(viewport);
        m_order.push_back(config.id);

        return ptr;
    }

    /// Get a viewport by ID (returns nullptr if not found)
    Viewport* getViewport(const std::string& id) {
        std::lock_guard<std::mutex> lock(m_mutex);
        auto it = m_viewports.find(id);
        return (it != m_viewports.end()) ? it->second.get() : nullptr;
    }

    /// Get a viewport by ID (const version)
    const Viewport* getViewport(const std::string& id) const {
        std::lock_guard<std::mutex> lock(m_mutex);
        auto it = m_viewports.find(id);
        return (it != m_viewports.end()) ? it->second.get() : nullptr;
    }

    /// Remove a viewport by ID and clean up its resources
    /// @throws std::runtime_error if viewport does not exist
    void removeViewport(const std::string& id) {
        std::lock_guard<std::mutex> lock(m_mutex);

        auto it = m_viewports.find(id);
        if (it == m_viewports.end()) {
            throw std::runtime_error("Viewport with ID " + id + " does not exist");
        }

        // Remove from map (destructor handles cleanup)
        m_viewports.erase(it);

        // Remove from order
        auto orderIt = std::find(m_order.begin(), m_order.end(), id);
        if (orderIt != m_order.end()) {
            m_order.erase(orderIt);
        }
    }

    /// Get all viewports in creation order
    std::vector<Viewport*> getAllViewports() {
        std::lock_guard<std::mutex> lock(m_mutex);

        std::vector<Viewport*> result;
        result.reserve(m_order.size());

        for (const auto& id : m_order) {
            auto it = m_viewports.find(id);
            if (it != m_viewports.end()) {
                result.push_back(it->second.get());
            }
        }

        return result;
    }

    /// Get all viewport IDs in creation order
    std::vector<std::string> getViewportIDs() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_order;
    }

    /// Get the number of viewports
    size_t count() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_viewports.size();
    }

    /// Remove all viewports and clean up their resources
    void clear() {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_viewports.clear();
        m_order.clear();
    }

    /// Resize a specific viewport
    void resizeViewport(const std::string& id, int width, int height) {
        Viewport* viewport = nullptr;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            auto it = m_viewports.find(id);
            if (it != m_viewports.end()) {
                viewport = it->second.get();
            }
        }

        if (viewport == nullptr) {
            throw std::runtime_error("Viewport with ID " + id + " does not exist");
        }

        viewport->resize(width, height);
    }

    /// Update a viewport's camera based on input
    void updateViewport(const std::string& id, const render::InputState& input, float deltaTime) {
        Viewport* viewport = nullptr;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            auto it = m_viewports.find(id);
            if (it != m_viewports.end()) {
                viewport = it->second.get();
            }
        }

        if (viewport == nullptr) {
            throw std::runtime_error("Viewport with ID " + id + " does not exist");
        }

        viewport->update(input, deltaTime);
    }

    /// Change which scene a viewport is displaying
    void setViewportScene(const std::string& viewportID, const std::string& sceneID) {
        std::lock_guard<std::mutex> lock(m_mutex);

        auto it = m_viewports.find(viewportID);
        if (it == m_viewports.end()) {
            throw std::runtime_error("Viewport with ID " + viewportID + " does not exist");
        }

        it->second->setSceneID(sceneID);
    }

    /// Get the current configuration for a viewport (for serialization)
    ViewportConfig getViewportConfig(const std::string& id) const {
        std::lock_guard<std::mutex> lock(m_mutex);

        auto it = m_viewports.find(id);
        if (it == m_viewports.end()) {
            throw std::runtime_error("Viewport with ID " + id + " does not exist");
        }

        const Viewport* vp = it->second.get();
        return ViewportConfig{
            vp->getID(),
            vp->getTitle(),
            vp->getSceneID(),
            "perspective", // Camera preset is not stored, would need to reverse-engineer
            vp->getWidth(),
            vp->getHeight(),
            vp->getShowGrid()
        };
    }

    /// Get configurations for all viewports
    std::vector<ViewportConfig> getAllViewportConfigs() const {
        std::lock_guard<std::mutex> lock(m_mutex);

        std::vector<ViewportConfig> configs;
        configs.reserve(m_order.size());

        for (const auto& id : m_order) {
            auto it = m_viewports.find(id);
            if (it != m_viewports.end()) {
                const Viewport* vp = it->second.get();
                configs.push_back(ViewportConfig{
                    vp->getID(),
                    vp->getTitle(),
                    vp->getSceneID(),
                    "perspective",
                    vp->getWidth(),
                    vp->getHeight(),
                    vp->getShowGrid()
                });
            }
        }

        return configs;
    }

private:
    mutable std::mutex m_mutex;
    std::unordered_map<std::string, std::unique_ptr<Viewport>> m_viewports;
    std::vector<std::string> m_order; // Maintains viewport creation order
};

} // namespace paracad::ui

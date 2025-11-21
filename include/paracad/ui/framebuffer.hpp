#pragma once

#include <stdexcept>
#include <glad/glad.h>

namespace paracad::ui {

/// OpenGL framebuffer for off-screen rendering to texture
class Framebuffer {
public:
    Framebuffer() = default;

    ~Framebuffer() {
        cleanup();
    }

    // Non-copyable
    Framebuffer(const Framebuffer&) = delete;
    Framebuffer& operator=(const Framebuffer&) = delete;

    // Movable
    Framebuffer(Framebuffer&& other) noexcept {
        *this = std::move(other);
    }

    Framebuffer& operator=(Framebuffer&& other) noexcept {
        if (this != &other) {
            cleanup();
            m_fbo = other.m_fbo;
            m_colorTexture = other.m_colorTexture;
            m_pickTexture = other.m_pickTexture;
            m_depthRenderbuffer = other.m_depthRenderbuffer;
            m_width = other.m_width;
            m_height = other.m_height;
            m_oldColorTexture = other.m_oldColorTexture;
            m_oldPickTexture = other.m_oldPickTexture;
            m_oldWidth = other.m_oldWidth;
            m_oldHeight = other.m_oldHeight;
            m_pendingResize = other.m_pendingResize;

            other.m_fbo = 0;
            other.m_colorTexture = 0;
            other.m_pickTexture = 0;
            other.m_depthRenderbuffer = 0;
            other.m_oldColorTexture = 0;
            other.m_oldPickTexture = 0;
        }
        return *this;
    }

    /// Initialize the framebuffer with specified dimensions
    /// @param width Framebuffer width in pixels
    /// @param height Framebuffer height in pixels
    /// @throws std::runtime_error if framebuffer creation fails
    void init(int width, int height) {
        m_width = width;
        m_height = height;

        // Generate framebuffer
        glGenFramebuffers(1, &m_fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, m_fbo);

        // Create color texture
        glGenTextures(1, &m_colorTexture);
        glBindTexture(GL_TEXTURE_2D, m_colorTexture);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_colorTexture, 0);

        // Create pick texture (integer format for object IDs)
        glGenTextures(1, &m_pickTexture);
        glBindTexture(GL_TEXTURE_2D, m_pickTexture);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R32UI, width, height, 0, GL_RED_INTEGER, GL_UNSIGNED_INT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, m_pickTexture, 0);

        // Create depth renderbuffer
        glGenRenderbuffers(1, &m_depthRenderbuffer);
        glBindRenderbuffer(GL_RENDERBUFFER, m_depthRenderbuffer);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT, width, height);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, m_depthRenderbuffer);

        // Check framebuffer completeness
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            cleanup();
            throw std::runtime_error("Framebuffer is not complete");
        }

        // Unbind framebuffer
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }

    /// Bind the framebuffer for rendering
    void bind() {
        glBindFramebuffer(GL_FRAMEBUFFER, m_fbo);
        glViewport(0, 0, m_width, m_height);
        bindForColor();  // Default to color rendering
    }

    /// Unbind the framebuffer (bind default framebuffer)
    void unbind() {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }

    /// Set draw buffer to color attachment (for normal rendering)
    void bindForColor() {
        GLenum drawBuffer = GL_COLOR_ATTACHMENT0;
        glDrawBuffers(1, &drawBuffer);
    }

    /// Set draw buffer to pick attachment (for ID rendering)
    void bindForPicking() {
        GLenum drawBuffer = GL_COLOR_ATTACHMENT1;
        glDrawBuffers(1, &drawBuffer);
    }

    /// Read object ID from pick buffer at specified pixel
    /// @param x Pixel X coordinate (framebuffer space)
    /// @param y Pixel Y coordinate (framebuffer space)
    /// @return Object ID (0 = no object)
    uint32_t readPickID(int x, int y) const {
        if (x < 0 || x >= m_width || y < 0 || y >= m_height) {
            return 0;
        }

        glBindFramebuffer(GL_READ_FRAMEBUFFER, m_fbo);
        glReadBuffer(GL_COLOR_ATTACHMENT1);

        uint32_t pixelID = 0;
        glReadPixels(x, y, 1, 1, GL_RED_INTEGER, GL_UNSIGNED_INT, &pixelID);

        glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
        return pixelID;
    }

    /// Resize the framebuffer
    /// @param width New width in pixels
    /// @param height New height in pixels
    void resize(int width, int height) {
        if (m_width == width && m_height == height) {
            return;
        }

        // Save old textures to display while new ones are being rendered
        if (m_colorTexture != 0) {
            m_oldColorTexture = m_colorTexture;
            m_oldPickTexture = m_pickTexture;
            m_oldWidth = m_width;
            m_oldHeight = m_height;
            m_pendingResize = true;
        }

        m_width = width;
        m_height = height;

        // Create new color texture
        glGenTextures(1, &m_colorTexture);
        glBindTexture(GL_TEXTURE_2D, m_colorTexture);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

        // Create new pick texture
        glGenTextures(1, &m_pickTexture);
        glBindTexture(GL_TEXTURE_2D, m_pickTexture);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R32UI, width, height, 0, GL_RED_INTEGER, GL_UNSIGNED_INT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

        // Update framebuffer attachments
        glBindFramebuffer(GL_FRAMEBUFFER, m_fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_colorTexture, 0);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, m_pickTexture, 0);

        // Resize depth renderbuffer
        glBindRenderbuffer(GL_RENDERBUFFER, m_depthRenderbuffer);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT, width, height);

        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }

    /// Get the color texture ID (current texture)
    GLuint getTexture() const { return m_colorTexture; }

    /// Get the texture that should be displayed
    /// During resize, returns the old texture until the new one is ready
    GLuint getDisplayTexture() const {
        if (m_pendingResize && m_oldColorTexture != 0) {
            return m_oldColorTexture;
        }
        return m_colorTexture;
    }

    /// Get the size of the texture being displayed
    void getDisplaySize(int& width, int& height) const {
        if (m_pendingResize && m_oldColorTexture != 0) {
            width = m_oldWidth;
            height = m_oldHeight;
        } else {
            width = m_width;
            height = m_height;
        }
    }

    /// Mark that a frame has been rendered at the new size
    /// This allows switching from the old texture to the new one
    void markResizeComplete() {
        if (m_pendingResize) {
            // Delete the old textures now that the new ones are ready
            if (m_oldColorTexture != 0) {
                glDeleteTextures(1, &m_oldColorTexture);
                m_oldColorTexture = 0;
            }
            if (m_oldPickTexture != 0) {
                glDeleteTextures(1, &m_oldPickTexture);
                m_oldPickTexture = 0;
            }
            m_pendingResize = false;
        }
    }

    /// Get the framebuffer width
    int getWidth() const { return m_width; }

    /// Get the framebuffer height
    int getHeight() const { return m_height; }

    /// Check if a resize is pending
    bool isPendingResize() const { return m_pendingResize; }

private:
    GLuint m_fbo = 0;
    GLuint m_colorTexture = 0;
    GLuint m_pickTexture = 0;
    GLuint m_depthRenderbuffer = 0;
    int m_width = 0;
    int m_height = 0;

    // For smooth resizing - keep old texture until new one is rendered
    GLuint m_oldColorTexture = 0;
    GLuint m_oldPickTexture = 0;
    int m_oldWidth = 0;
    int m_oldHeight = 0;
    bool m_pendingResize = false;

    void cleanup() {
        if (m_colorTexture != 0) {
            glDeleteTextures(1, &m_colorTexture);
            m_colorTexture = 0;
        }
        if (m_pickTexture != 0) {
            glDeleteTextures(1, &m_pickTexture);
            m_pickTexture = 0;
        }
        if (m_oldColorTexture != 0) {
            glDeleteTextures(1, &m_oldColorTexture);
            m_oldColorTexture = 0;
        }
        if (m_oldPickTexture != 0) {
            glDeleteTextures(1, &m_oldPickTexture);
            m_oldPickTexture = 0;
        }
        if (m_depthRenderbuffer != 0) {
            glDeleteRenderbuffers(1, &m_depthRenderbuffer);
            m_depthRenderbuffer = 0;
        }
        if (m_fbo != 0) {
            glDeleteFramebuffers(1, &m_fbo);
            m_fbo = 0;
        }
    }
};

} // namespace paracad::ui

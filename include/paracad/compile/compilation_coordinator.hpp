#pragma once

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

#include <paracad/compile/compilation_result.hpp>
#include <paracad/compile/csg_cache.hpp>

namespace paracad::compile {

/// Coordinates background Lua compilation
///
/// Usage:
///   CompilationCoordinator coordinator;
///   coordinator.requestCompilation(script);
///
///   // In main loop:
///   if (coordinator.update()) {
///       if (coordinator.getState() == State::IDLE) {
///           auto result = coordinator.takeResult();
///           // Process result...
///       }
///   }
class CompilationCoordinator {
public:
    enum class State {
        IDLE,           // No compilation in progress
        COMPILING,      // Worker thread is running
        PENDING_UPLOAD, // Compilation done, waiting for main thread to process
        CANCELLING      // Cancellation requested, waiting for worker to stop
    };

    CompilationCoordinator() = default;
    ~CompilationCoordinator();

    // Non-copyable, non-movable (owns a thread)
    CompilationCoordinator(const CompilationCoordinator&) = delete;
    CompilationCoordinator& operator=(const CompilationCoordinator&) = delete;
    CompilationCoordinator(CompilationCoordinator&&) = delete;
    CompilationCoordinator& operator=(CompilationCoordinator&&) = delete;

    /// Request a new compilation
    /// If already compiling, cancels the current compilation first
    /// @param script The Lua script to compile
    void requestCompilation(const std::string& script);

    /// Request cancellation of current compilation
    /// The worker will stop at the next safe point
    void cancelCompilation();

    /// Process state machine - call once per frame
    /// @return true if state changed (caller should check getState())
    bool update();

    /// Get current state (thread-safe)
    State getState() const { return m_state.load(); }

    /// Check if currently compiling
    bool isCompiling() const {
        State s = m_state.load();
        return s == State::COMPILING || s == State::CANCELLING;
    }

    /// Get compilation progress (0.0 to 1.0)
    float getProgress() const { return m_progress.load(); }

    /// Get current status message for UI display
    std::string getStatusMessage() const;

    /// Take the compilation result (only valid after PENDING_UPLOAD)
    /// Transfers ownership to caller
    std::unique_ptr<CompilationResult> takeResult();

    /// Get the CSG cache (for statistics display)
    CSGCache& getCache() { return m_csgCache; }
    const CSGCache& getCache() const { return m_csgCache; }

    /// Clear the CSG cache
    void clearCache() { m_csgCache.clear(); }

private:
    // State machine
    std::atomic<State> m_state{State::IDLE};
    std::atomic<bool> m_cancelRequested{false};
    std::atomic<float> m_progress{0.0f};

    // Status message for UI
    mutable std::mutex m_statusMutex;
    std::string m_statusMessage;

    // Result from worker
    std::mutex m_resultMutex;
    std::unique_ptr<CompilationResult> m_result;

    // Worker thread
    std::thread m_workerThread;
    std::string m_pendingScript;

    // CSG build cache (persists across compilations)
    CSGCache m_csgCache;

    // Worker thread entry point
    void workerThreadMain(std::string script);

    // Update status message (thread-safe)
    void setStatusMessage(const std::string& msg);

    // Wait for worker to finish and join the thread
    void joinWorker();
};

} // namespace paracad::compile

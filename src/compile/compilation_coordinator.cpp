#include <paracad/compile/compilation_coordinator.hpp>
#include <paracad/lua/lua.hpp>
#include <paracad/assembly/interpreter.hpp>

#include <chrono>
#include <regex>
#include <iostream>

namespace paracad::compile {

namespace {

/// Parse error line number from Lua error message
/// Format: "[string \"...\"]:LINE: message"
int parseErrorLine(const std::string& error) {
    std::regex lineRegex(R"(:(\d+):)");
    std::smatch match;
    if (std::regex_search(error, match, lineRegex)) {
        return std::stoi(match[1].str());
    }
    return 1;
}

/// Recursively build debug meshes from a CSGNode tree
void buildDebugMeshesRecursive(
    const assembly::CSGNode& node,
    const std::string& partId,
    std::map<std::string, std::vector<geom::Polygon>>& debugMeshes,
    int& counter)
{
    // If this node has debug info, build its mesh
    if (node.debugInfo) {
        std::string debugId = "debug_" + partId + "_" + std::to_string(counter++);

        // Build CSG for this node (including its subtree, but without the transform
        // since transform is applied at render time via the collected DebugObjectData)
        auto csg = assembly::Interpreter::buildCSG(node);
        debugMeshes[debugId] = csg.polygons();
    }

    // Recurse into children
    if (node.left) {
        buildDebugMeshesRecursive(*node.left, partId, debugMeshes, counter);
    }
    if (node.right) {
        buildDebugMeshesRecursive(*node.right, partId, debugMeshes, counter);
    }
    if (node.child) {
        buildDebugMeshesRecursive(*node.child, partId, debugMeshes, counter);
    }
}

} // anonymous namespace

CompilationCoordinator::~CompilationCoordinator() {
    // Request cancellation and wait for worker to finish
    m_cancelRequested = true;
    joinWorker();
}

void CompilationCoordinator::requestCompilation(const std::string& script) {
    State current = m_state.load();

    // If already compiling, cancel first
    if (current == State::COMPILING || current == State::CANCELLING) {
        cancelCompilation();
        // Wait for cancellation to complete
        while (m_state.load() != State::IDLE) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }

    // Store script and transition to COMPILING
    m_pendingScript = script;
    m_cancelRequested = false;
    m_progress = 0.0f;
    setStatusMessage("Starting compilation...");

    // Launch worker thread
    m_workerThread = std::thread(&CompilationCoordinator::workerThreadMain, this, m_pendingScript);
    m_state = State::COMPILING;
}

void CompilationCoordinator::cancelCompilation() {
    State current = m_state.load();
    if (current == State::COMPILING) {
        m_cancelRequested = true;
        m_state = State::CANCELLING;
        setStatusMessage("Cancelling...");
    }
}

bool CompilationCoordinator::update() {
    State current = m_state.load();

    switch (current) {
    case State::PENDING_UPLOAD:
        // Worker done, join thread and transition to IDLE
        joinWorker();
        m_state = State::IDLE;
        return true;

    case State::CANCELLING:
        // Check if worker is done
        if (m_workerThread.joinable()) {
            // Try to join without blocking too long
            // The worker should exit soon since cancel was requested
            m_workerThread.join();
        }
        // Clear result on cancel
        {
            std::lock_guard<std::mutex> lock(m_resultMutex);
            m_result.reset();
        }
        m_state = State::IDLE;
        setStatusMessage("");
        return true;

    default:
        return false;
    }
}

std::string CompilationCoordinator::getStatusMessage() const {
    std::lock_guard<std::mutex> lock(m_statusMutex);
    return m_statusMessage;
}

std::unique_ptr<CompilationResult> CompilationCoordinator::takeResult() {
    std::lock_guard<std::mutex> lock(m_resultMutex);
    return std::move(m_result);
}

void CompilationCoordinator::workerThreadMain(std::string script) {
    auto result = std::make_unique<CompilationResult>();

    try {
        // Phase 1: Lua compilation
        setStatusMessage("Compiling Lua script...");
        auto luaStart = std::chrono::high_resolution_clock::now();

        lua::LuaRuntime luaRuntime;
        result->assemblyFile = luaRuntime.compileString(script);

        auto luaEnd = std::chrono::high_resolution_clock::now();
        result->luaCompileDuration = std::chrono::duration_cast<std::chrono::milliseconds>(
            luaEnd - luaStart);

        // Check for cancellation
        if (m_cancelRequested) {
            return;
        }

        m_progress = 0.3f;

        // Collect statistics
        result->partCount = static_cast<int>(result->assemblyFile->parts.size());
        result->assemblyCount = static_cast<int>(result->assemblyFile->assemblies.size());
        result->timelineCount = static_cast<int>(result->assemblyFile->timelines.size());

        // Phase 2: Build CSG for all parts
        setStatusMessage("Building meshes...");
        auto csgStart = std::chrono::high_resolution_clock::now();

        // First pass: count total CSG nodes across all parts for granular progress
        size_t totalNodesAllParts = 0;
        for (const auto& [partId, part] : result->assemblyFile->parts) {
            if (part->geometry.type == "csg" && part->geometry.tree) {
                totalNodesAllParts += assembly::Interpreter::countCSGNodes(*part->geometry.tree);
            }
        }

        size_t nodesProcessedTotal = 0;
        size_t partIndex = 0;
        size_t totalParts = result->assemblyFile->parts.size();

        for (const auto& [partId, part] : result->assemblyFile->parts) {
            // Check for cancellation before each part
            if (m_cancelRequested) {
                return;
            }

            // Count nodes in this part for progress tracking
            size_t nodesInThisPart = 0;
            if (part->geometry.type == "csg" && part->geometry.tree) {
                nodesInThisPart = assembly::Interpreter::countCSGNodes(*part->geometry.tree);
            }

            // Create progress callback for this part
            size_t nodesAtPartStart = nodesProcessedTotal;
            auto progressCallback = [this, &nodesProcessedTotal, nodesAtPartStart, totalNodesAllParts,
                                    partIndex, totalParts, &partId]
                (size_t nodesProcessed, size_t /*totalNodes*/, const std::string& currentNode) -> bool
            {
                // Calculate overall progress within the 0.3-0.9 range
                size_t globalNodesProcessed = nodesAtPartStart + nodesProcessed;
                float overallNodeProgress = totalNodesAllParts > 0
                    ? static_cast<float>(globalNodesProcessed) / static_cast<float>(totalNodesAllParts)
                    : 0.0f;

                m_progress = 0.3f + 0.6f * overallNodeProgress;

                // Update status message with node-level detail
                setStatusMessage("Building part " + std::to_string(partIndex + 1) + "/" +
                               std::to_string(totalParts) + " (" + partId + "): " + currentNode);

                return !m_cancelRequested.load();  // Return false to cancel
            };

            // Build CSG with progress callback and cache
            auto csg = assembly::Interpreter::buildPart(*part, progressCallback, &m_csgCache);

            if (m_cancelRequested) {
                return;
            }

            result->partMeshes[partId] = csg.polygons();

            // Update total nodes processed
            nodesProcessedTotal += nodesInThisPart;
            partIndex++;
        }

        // Phase 3: Build debug meshes from debug-marked CSGNodes
        if (m_cancelRequested) {
            return;
        }
        setStatusMessage("Building debug meshes...");

        for (const auto& [partId, part] : result->assemblyFile->parts) {
            if (m_cancelRequested) {
                return;
            }

            if (part->geometry.type == "csg" && part->geometry.tree) {
                int debugCounter = 0;
                buildDebugMeshesRecursive(
                    *part->geometry.tree,
                    partId,
                    result->debugMeshes,
                    debugCounter
                );
            }
        }

        m_progress = 0.95f;

        auto csgEnd = std::chrono::high_resolution_clock::now();
        result->csgBuildDuration = std::chrono::duration_cast<std::chrono::milliseconds>(
            csgEnd - csgStart);

        setStatusMessage("Compilation complete");

    } catch (const lua::LuaError& e) {
        result->errorMessage = e.what();
        result->errorLine = parseErrorLine(e.what());
        setStatusMessage("Compilation failed");
    } catch (const std::exception& e) {
        result->errorMessage = e.what();
        result->errorLine = 1;
        setStatusMessage("Compilation failed");
    }

    // Store result and signal completion
    {
        std::lock_guard<std::mutex> lock(m_resultMutex);
        m_result = std::move(result);
    }

    m_progress = 1.0f;
    m_state = State::PENDING_UPLOAD;
}

void CompilationCoordinator::setStatusMessage(const std::string& msg) {
    std::lock_guard<std::mutex> lock(m_statusMutex);
    m_statusMessage = msg;
}

void CompilationCoordinator::joinWorker() {
    if (m_workerThread.joinable()) {
        m_workerThread.join();
    }
}

} // namespace paracad::compile

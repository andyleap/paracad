#pragma once

#include <string>
#include <memory>
#include <stdexcept>
#include <fstream>
#include <sstream>

#define SOL_ALL_SAFETIES_ON 1
#include <sol/sol.hpp>

#include <paracad/assembly/schema.hpp>
#include <paracad/geom/geom.hpp>

namespace paracad::lua {

/// Exception for Lua compilation/execution errors
class LuaError : public std::runtime_error {
public:
    explicit LuaError(const std::string& msg) : std::runtime_error(msg) {}
};

/// Assembly context - holds state being built from Lua execution
class AssemblyContext {
public:
    std::map<std::string, std::shared_ptr<assembly::Part>> parts;
    std::map<std::string, std::shared_ptr<assembly::Assembly>> assemblies;
    std::map<std::string, std::shared_ptr<assembly::View>> views;
    std::map<std::string, std::shared_ptr<assembly::Timeline>> timelines;
    assembly::Metadata metadata;
    std::string defaultView;

    int partCounter = 0;
    int assemblyCounter = 0;
    int timelineCounter = 0;

    std::string generatePartID() {
        return "part_" + std::to_string(++partCounter);
    }

    std::string generateAssemblyID() {
        return "assembly_" + std::to_string(++assemblyCounter);
    }

    std::string generateTimelineID() {
        return "timeline_" + std::to_string(++timelineCounter);
    }
};

/// LuaRuntime manages the Lua state and provides the ParaCAD API
/// The runtime can be kept alive to allow re-calling assembly builder functions
class LuaRuntime {
public:
    LuaRuntime()
        : m_luaPtr(std::make_shared<sol::state>())
        , m_ctx(std::make_shared<AssemblyContext>())
    {
        // Open standard libraries
        m_luaPtr->open_libraries(sol::lib::base, sol::lib::math, sol::lib::string, sol::lib::table);

        // Register the ParaCAD API
        registerAPI();
    }

    ~LuaRuntime() = default;

    // Non-copyable but movable
    LuaRuntime(const LuaRuntime&) = delete;
    LuaRuntime& operator=(const LuaRuntime&) = delete;
    LuaRuntime(LuaRuntime&&) = default;
    LuaRuntime& operator=(LuaRuntime&&) = default;

    /// Execute a Lua string
    void doString(const std::string& script) {
        auto result = m_luaPtr->safe_script(script, sol::script_pass_on_error);
        if (!result.valid()) {
            sol::error err = result;
            throw LuaError(err.what());
        }
    }

    /// Execute a Lua file
    void doFile(const std::string& filename) {
        // Read the file
        std::ifstream file(filename);
        if (!file) {
            throw LuaError("Failed to open file: " + filename);
        }
        std::stringstream buffer;
        buffer << file.rdbuf();
        doString(buffer.str());
    }

    /// Compile a Lua string to an AssemblyFile
    /// The returned AssemblyFile holds a reference to this runtime's Lua state
    /// for function-based assemblies
    std::unique_ptr<assembly::AssemblyFile> compileString(const std::string& script) {
        // Reset context for fresh compilation
        m_ctx = std::make_shared<AssemblyContext>();

        doString(script);

        return buildAssemblyFile();
    }

    /// Compile a Lua file to an AssemblyFile
    std::unique_ptr<assembly::AssemblyFile> compileFile(const std::string& filename) {
        // Reset context for fresh compilation
        m_ctx = std::make_shared<AssemblyContext>();

        doFile(filename);

        return buildAssemblyFile();
    }

    /// Get the assembly context
    std::shared_ptr<AssemblyContext> context() { return m_ctx; }

    /// Get the Lua state for advanced usage
    sol::state& lua() { return *m_luaPtr; }

    /// Get the shared Lua state pointer
    std::shared_ptr<sol::state> luaPtr() { return m_luaPtr; }

private:
    std::shared_ptr<sol::state> m_luaPtr;
    std::shared_ptr<AssemblyContext> m_ctx;

    /// Build an AssemblyFile from the current context
    std::unique_ptr<assembly::AssemblyFile> buildAssemblyFile() {
        auto asmFile = std::make_unique<assembly::AssemblyFile>();
        asmFile->schema = "1.0";
        asmFile->metadata = m_ctx->metadata;
        asmFile->parts = m_ctx->parts;
        asmFile->assemblies = m_ctx->assemblies;
        asmFile->views = m_ctx->views;
        asmFile->timelines = m_ctx->timelines;
        asmFile->defaultView = m_ctx->defaultView;

        // Store the Lua state in the AssemblyFile for function-based assemblies
        // This keeps the Lua state alive as long as the AssemblyFile exists
        asmFile->luaState = m_luaPtr;

        return asmFile;
    }

    /// Register all ParaCAD API functions
    void registerAPI();
};

} // namespace paracad::lua

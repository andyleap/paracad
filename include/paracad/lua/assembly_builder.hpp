#pragma once

#include <paracad/assembly/schema.hpp>
#include <paracad/assembly/animation.hpp>
#include <paracad/lua/runtime.hpp>
#include <paracad/lua/api.hpp>

namespace paracad::lua {

/// EvaluateAssemblyBuilder calls a Lua assembly builder function with timeline state
/// and returns the resulting assembly definition with populated parts/subAssemblies
///
/// @param asmFile The assembly file containing parts, assemblies, and Lua state
/// @param asm_ The assembly with a builder function to evaluate
/// @param timelineState The current animation state with stage values
/// @return A new Assembly with parts and subAssemblies populated from the builder function result
inline std::shared_ptr<assembly::Assembly> evaluateAssemblyBuilder(
    const assembly::AssemblyFile& asmFile,
    const assembly::Assembly& asm_,
    const assembly::AnimationState& timelineState)
{
    if (!asm_.hasBuilderFunc()) {
        // Not a function-based assembly, return copy as-is
        return std::make_shared<assembly::Assembly>(asm_);
    }

    // Get the Lua state from the AssemblyFile
    if (!asmFile.hasLuaState()) {
        throw LuaError("Lua state not available for function-based assembly");
    }

    auto luaStatePtr = std::any_cast<std::shared_ptr<sol::state>>(asmFile.luaState);
    if (!luaStatePtr) {
        throw LuaError("Invalid Lua state in AssemblyFile");
    }
    sol::state& L = *luaStatePtr;

    // Get the builder function from the assembly
    sol::function builderFunc;
    try {
        builderFunc = std::any_cast<sol::function>(asm_.builderFunc);
    } catch (const std::bad_any_cast&) {
        throw LuaError("Assembly builderFunc is not a sol::function");
    }

    // Create timeline state table for Lua
    sol::table stateTable = L.create_table();
    for (const auto& [name, value] : timelineState.values) {
        stateTable[name] = value;
    }

    // Call the builder function with the timeline state
    sol::protected_function_result result = builderFunc(stateTable);
    if (!result.valid()) {
        sol::error err = result;
        throw LuaError(std::string("Error calling assembly builder function: ") + err.what());
    }

    // Get the result table
    if (!result[0].is<sol::table>()) {
        throw LuaError("Assembly builder function must return a table");
    }
    sol::table resultTable = result[0].as<sol::table>();

    // Create a new assembly with the result
    auto newAsm = std::make_shared<assembly::Assembly>();
    newAsm->name = asm_.name;
    newAsm->description = asm_.description;
    newAsm->timelineRef = asm_.timelineRef;

    // Extract parts array from result table
    if (resultTable["parts"].valid()) {
        sol::table partsTable = resultTable["parts"];
        for (auto& [_, v] : partsTable) {
            if (v.is<PartWrapper>()) {
                PartWrapper pw = v.as<PartWrapper>();
                assembly::AssemblyPart ap;
                ap.partRef = pw.id;
                ap.transform = pw.transform;
                newAsm->parts.push_back(ap);
            } else if (v.is<AssemblyWrapper>()) {
                AssemblyWrapper aw = v.as<AssemblyWrapper>();
                assembly::AssemblyInstance ai;
                ai.assemblyRef = aw.id;
                ai.transform = aw.transform;
                ai.timeValue = aw.timeValue;
                newAsm->subAssemblies.push_back(ai);
            }
        }
    }

    // Extract subAssemblies array from result table (optional)
    if (resultTable["subAssemblies"].valid()) {
        sol::table subAsmTable = resultTable["subAssemblies"];
        for (auto& [_, v] : subAsmTable) {
            if (v.is<AssemblyWrapper>()) {
                AssemblyWrapper aw = v.as<AssemblyWrapper>();
                assembly::AssemblyInstance ai;
                ai.assemblyRef = aw.id;
                ai.transform = aw.transform;
                ai.timeValue = aw.timeValue;
                newAsm->subAssemblies.push_back(ai);
            }
        }
    }

    return newAsm;
}

/// Evaluate a timeline at the given time and return the animation state
/// @param asmFile The assembly file containing timelines
/// @param timelineID The ID of the timeline to evaluate
/// @param time The time in seconds to evaluate at
/// @return AnimationState with all stage values interpolated
inline assembly::AnimationState evaluateTimeline(
    const assembly::AssemblyFile& asmFile,
    const std::string& timelineID,
    double time)
{
    auto it = asmFile.timelines.find(timelineID);
    if (it == asmFile.timelines.end()) {
        throw LuaError("Timeline not found: " + timelineID);
    }

    return assembly::AnimationEvaluator::evaluate(*it->second, time);
}

/// Initialize the Lua assembly builder system
/// This must be called before using function-based assemblies
/// It registers the evaluateAssemblyBuilder function with the Interpreter
inline void initAssemblyBuilder() {
    // Forward declaration of assembly::Interpreter is needed here
    // but we can't include interpreter.hpp due to circular dependency
    // Instead, this should be called from main.cpp after both headers are included
}

} // namespace paracad::lua

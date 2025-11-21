#include <iostream>
#include <stdexcept>
#include <chrono>
#include <regex>
#include <fstream>
#include <ctime>
#include <cstring>
#include <csignal>
#include <thread>
#include <atomic>
#include <mutex>
#include <future>

#ifdef _WIN32
#include <windows.h>
#include <dbghelp.h>
#pragma comment(lib, "dbghelp.lib")
#endif

#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#include <paracad/geom/geom.hpp>
#include <paracad/primitives/primitives.hpp>
#include <paracad/csg/csg.hpp>
#include <paracad/render/render.hpp>
#include <paracad/ui/ui.hpp>
#include <paracad/lua/lua.hpp>
#include <paracad/assembly/assembly.hpp>
#include <paracad/export/export.hpp>
#include <paracad/compile/compilation_coordinator.hpp>
#include <paracad/ui/render_tree.hpp>

// ============================================================================
// Crash Handling
// ============================================================================

static void writeCrashLog(const std::string& message) {
    // Write to stderr
    std::cerr << "\n========== PARACAD CRASH ==========\n";
    std::cerr << message << std::endl;
    std::cerr << "====================================\n";

    // Also write to a crash log file
    try {
        std::time_t now = std::time(nullptr);
        char timeStr[64];
#ifdef _WIN32
        ctime_s(timeStr, sizeof(timeStr), &now);
#else
        std::strncpy(timeStr, std::ctime(&now), sizeof(timeStr) - 1);
        timeStr[sizeof(timeStr) - 1] = '\0';
#endif
        std::ofstream log("paracad_crash.log", std::ios::app);
        if (log.is_open()) {
            log << "\n========== CRASH at " << timeStr;
            log << message << std::endl;
            log << "====================================\n";
        }
    } catch (...) {
        // Ignore file write errors during crash handling
    }
}

#ifdef _WIN32
// Windows: Capture stack trace
static std::string captureStackTrace(CONTEXT* context) {
    std::string result = "\nStack Trace:\n";

    HANDLE process = GetCurrentProcess();
    HANDLE thread = GetCurrentThread();

    // Initialize symbol handler
    SymSetOptions(SYMOPT_LOAD_LINES | SYMOPT_UNDNAME);
    if (!SymInitialize(process, nullptr, TRUE)) {
        result += "  (Failed to initialize symbol handler)\n";
        return result;
    }

    // Set up stack frame
    STACKFRAME64 stackFrame = {};
    DWORD machineType;

#ifdef _M_X64
    machineType = IMAGE_FILE_MACHINE_AMD64;
    stackFrame.AddrPC.Offset = context->Rip;
    stackFrame.AddrPC.Mode = AddrModeFlat;
    stackFrame.AddrFrame.Offset = context->Rbp;
    stackFrame.AddrFrame.Mode = AddrModeFlat;
    stackFrame.AddrStack.Offset = context->Rsp;
    stackFrame.AddrStack.Mode = AddrModeFlat;
#elif defined(_M_IX86)
    machineType = IMAGE_FILE_MACHINE_I386;
    stackFrame.AddrPC.Offset = context->Eip;
    stackFrame.AddrPC.Mode = AddrModeFlat;
    stackFrame.AddrFrame.Offset = context->Ebp;
    stackFrame.AddrFrame.Mode = AddrModeFlat;
    stackFrame.AddrStack.Offset = context->Esp;
    stackFrame.AddrStack.Mode = AddrModeFlat;
#elif defined(_M_ARM64)
    machineType = IMAGE_FILE_MACHINE_ARM64;
    stackFrame.AddrPC.Offset = context->Pc;
    stackFrame.AddrPC.Mode = AddrModeFlat;
    stackFrame.AddrFrame.Offset = context->Fp;
    stackFrame.AddrFrame.Mode = AddrModeFlat;
    stackFrame.AddrStack.Offset = context->Sp;
    stackFrame.AddrStack.Mode = AddrModeFlat;
#else
    result += "  (Unsupported architecture)\n";
    SymCleanup(process);
    return result;
#endif

    // Buffer for symbol info
    char symbolBuffer[sizeof(SYMBOL_INFO) + MAX_SYM_NAME * sizeof(TCHAR)];
    PSYMBOL_INFO symbol = reinterpret_cast<PSYMBOL_INFO>(symbolBuffer);
    symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
    symbol->MaxNameLen = MAX_SYM_NAME;

    IMAGEHLP_LINE64 line = {};
    line.SizeOfStruct = sizeof(IMAGEHLP_LINE64);

    int frameNum = 0;
    const int maxFrames = 50;

    while (frameNum < maxFrames) {
        if (!StackWalk64(machineType, process, thread, &stackFrame, context,
                         nullptr, SymFunctionTableAccess64, SymGetModuleBase64, nullptr)) {
            break;
        }

        if (stackFrame.AddrPC.Offset == 0) {
            break;
        }

        DWORD64 address = stackFrame.AddrPC.Offset;

        // Get module name
        char moduleName[MAX_PATH] = "<unknown>";
        HMODULE hModule = nullptr;
        GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                          reinterpret_cast<LPCSTR>(address), &hModule);
        if (hModule) {
            GetModuleFileNameA(hModule, moduleName, MAX_PATH);
            // Extract just the filename
            char* lastSlash = strrchr(moduleName, '\\');
            if (lastSlash) {
                memmove(moduleName, lastSlash + 1, strlen(lastSlash));
            }
        }

        // Get symbol name
        DWORD64 displacement = 0;
        char funcName[256] = "<unknown>";
        if (SymFromAddr(process, address, &displacement, symbol)) {
            strncpy_s(funcName, symbol->Name, sizeof(funcName) - 1);
        }

        // Get source file and line
        DWORD lineDisplacement = 0;
        char locationStr[512];
        if (SymGetLineFromAddr64(process, address, &lineDisplacement, &line)) {
            // Extract just the filename from the path
            const char* fileName = line.FileName;
            const char* lastSlash = strrchr(line.FileName, '\\');
            if (lastSlash) fileName = lastSlash + 1;

            snprintf(locationStr, sizeof(locationStr), "  #%d  0x%llx in %s at %s:%lu (%s)",
                     frameNum, static_cast<unsigned long long>(address), funcName,
                     fileName, line.LineNumber, moduleName);
        } else {
            snprintf(locationStr, sizeof(locationStr), "  #%d  0x%llx in %s (%s)",
                     frameNum, static_cast<unsigned long long>(address), funcName, moduleName);
        }

        result += locationStr;
        result += "\n";
        frameNum++;
    }

    if (frameNum == 0) {
        result += "  (No stack frames captured)\n";
    }

    SymCleanup(process);
    return result;
}

// Windows: Generate minidump on crash
static LONG WINAPI windowsCrashHandler(EXCEPTION_POINTERS* exceptionInfo) {
    const char* exceptionName = "Unknown exception";
    switch (exceptionInfo->ExceptionRecord->ExceptionCode) {
        case EXCEPTION_ACCESS_VIOLATION:
            exceptionName = "Access Violation (EXCEPTION_ACCESS_VIOLATION)";
            break;
        case EXCEPTION_ARRAY_BOUNDS_EXCEEDED:
            exceptionName = "Array Bounds Exceeded";
            break;
        case EXCEPTION_STACK_OVERFLOW:
            exceptionName = "Stack Overflow";
            break;
        case EXCEPTION_ILLEGAL_INSTRUCTION:
            exceptionName = "Illegal Instruction";
            break;
        case EXCEPTION_FLT_DIVIDE_BY_ZERO:
        case EXCEPTION_INT_DIVIDE_BY_ZERO:
            exceptionName = "Division by Zero";
            break;
        default:
            break;
    }

    std::string message = "Windows Exception: ";
    message += exceptionName;
    message += "\nException Code: 0x" + std::to_string(exceptionInfo->ExceptionRecord->ExceptionCode);
    message += "\nException Address: 0x" + std::to_string(reinterpret_cast<uintptr_t>(exceptionInfo->ExceptionRecord->ExceptionAddress));

    // Add access violation details
    if (exceptionInfo->ExceptionRecord->ExceptionCode == EXCEPTION_ACCESS_VIOLATION &&
        exceptionInfo->ExceptionRecord->NumberParameters >= 2) {
        const char* accessType = exceptionInfo->ExceptionRecord->ExceptionInformation[0] == 0 ? "reading" : "writing";
        message += "\nAttempted ";
        message += accessType;
        message += " address: 0x" + std::to_string(exceptionInfo->ExceptionRecord->ExceptionInformation[1]);
    }

    // Capture stack trace
    message += captureStackTrace(exceptionInfo->ContextRecord);

    writeCrashLog(message);

    // Try to create a minidump
    HANDLE hFile = CreateFileA("paracad_crash.dmp", GENERIC_WRITE, 0, nullptr,
                               CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile != INVALID_HANDLE_VALUE) {
        MINIDUMP_EXCEPTION_INFORMATION mdei;
        mdei.ThreadId = GetCurrentThreadId();
        mdei.ExceptionPointers = exceptionInfo;
        mdei.ClientPointers = FALSE;

        MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), hFile,
                         MiniDumpWithDataSegs, &mdei, nullptr, nullptr);
        CloseHandle(hFile);
        std::cerr << "Minidump written to paracad_crash.dmp\n";
    }

    return EXCEPTION_EXECUTE_HANDLER;
}
#endif

#ifdef _WIN32
// Windows: Capture stack trace from current context (for signal handler)
static std::string captureCurrentStackTrace() {
    std::string result = "\nStack Trace:\n";

    HANDLE process = GetCurrentProcess();
    HANDLE thread = GetCurrentThread();

    // Capture current context
    CONTEXT context = {};
    context.ContextFlags = CONTEXT_FULL;
    RtlCaptureContext(&context);

    // Initialize symbol handler
    SymSetOptions(SYMOPT_LOAD_LINES | SYMOPT_UNDNAME);
    if (!SymInitialize(process, nullptr, TRUE)) {
        result += "  (Failed to initialize symbol handler)\n";
        return result;
    }

    // Set up stack frame
    STACKFRAME64 stackFrame = {};
    DWORD machineType;

#ifdef _M_X64
    machineType = IMAGE_FILE_MACHINE_AMD64;
    stackFrame.AddrPC.Offset = context.Rip;
    stackFrame.AddrPC.Mode = AddrModeFlat;
    stackFrame.AddrFrame.Offset = context.Rbp;
    stackFrame.AddrFrame.Mode = AddrModeFlat;
    stackFrame.AddrStack.Offset = context.Rsp;
    stackFrame.AddrStack.Mode = AddrModeFlat;
#elif defined(_M_IX86)
    machineType = IMAGE_FILE_MACHINE_I386;
    stackFrame.AddrPC.Offset = context.Eip;
    stackFrame.AddrPC.Mode = AddrModeFlat;
    stackFrame.AddrFrame.Offset = context.Ebp;
    stackFrame.AddrFrame.Mode = AddrModeFlat;
    stackFrame.AddrStack.Offset = context.Esp;
    stackFrame.AddrStack.Mode = AddrModeFlat;
#elif defined(_M_ARM64)
    machineType = IMAGE_FILE_MACHINE_ARM64;
    stackFrame.AddrPC.Offset = context.Pc;
    stackFrame.AddrPC.Mode = AddrModeFlat;
    stackFrame.AddrFrame.Offset = context.Fp;
    stackFrame.AddrFrame.Mode = AddrModeFlat;
    stackFrame.AddrStack.Offset = context.Sp;
    stackFrame.AddrStack.Mode = AddrModeFlat;
#else
    result += "  (Unsupported architecture)\n";
    SymCleanup(process);
    return result;
#endif

    // Buffer for symbol info
    char symbolBuffer[sizeof(SYMBOL_INFO) + MAX_SYM_NAME * sizeof(TCHAR)];
    PSYMBOL_INFO symbol = reinterpret_cast<PSYMBOL_INFO>(symbolBuffer);
    symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
    symbol->MaxNameLen = MAX_SYM_NAME;

    IMAGEHLP_LINE64 line = {};
    line.SizeOfStruct = sizeof(IMAGEHLP_LINE64);

    int frameNum = 0;
    const int maxFrames = 50;

    while (frameNum < maxFrames) {
        if (!StackWalk64(machineType, process, thread, &stackFrame, &context,
                         nullptr, SymFunctionTableAccess64, SymGetModuleBase64, nullptr)) {
            break;
        }

        if (stackFrame.AddrPC.Offset == 0) {
            break;
        }

        DWORD64 address = stackFrame.AddrPC.Offset;

        // Get module name
        char moduleName[MAX_PATH] = "<unknown>";
        HMODULE hModule = nullptr;
        GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                          reinterpret_cast<LPCSTR>(address), &hModule);
        if (hModule) {
            GetModuleFileNameA(hModule, moduleName, MAX_PATH);
            char* lastSlash = strrchr(moduleName, '\\');
            if (lastSlash) {
                memmove(moduleName, lastSlash + 1, strlen(lastSlash));
            }
        }

        // Get symbol name
        DWORD64 displacement = 0;
        char funcName[256] = "<unknown>";
        if (SymFromAddr(process, address, &displacement, symbol)) {
            strncpy_s(funcName, symbol->Name, sizeof(funcName) - 1);
        }

        // Get source file and line
        DWORD lineDisplacement = 0;
        char locationStr[512];
        if (SymGetLineFromAddr64(process, address, &lineDisplacement, &line)) {
            const char* fileName = line.FileName;
            const char* lastSlash = strrchr(line.FileName, '\\');
            if (lastSlash) fileName = lastSlash + 1;

            snprintf(locationStr, sizeof(locationStr), "  #%d  0x%llx in %s at %s:%lu (%s)",
                     frameNum, static_cast<unsigned long long>(address), funcName,
                     fileName, line.LineNumber, moduleName);
        } else {
            snprintf(locationStr, sizeof(locationStr), "  #%d  0x%llx in %s (%s)",
                     frameNum, static_cast<unsigned long long>(address), funcName, moduleName);
        }

        result += locationStr;
        result += "\n";
        frameNum++;
    }

    if (frameNum == 0) {
        result += "  (No stack frames captured)\n";
    }

    SymCleanup(process);
    return result;
}
#endif

// Signal handler for Unix-style signals (also works on Windows for some signals)
static void signalHandler(int signal) {
    const char* signalName = "Unknown signal";
    switch (signal) {
        case SIGSEGV: signalName = "Segmentation Fault (SIGSEGV)"; break;
        case SIGABRT: signalName = "Abort (SIGABRT)"; break;
        case SIGFPE:  signalName = "Floating Point Exception (SIGFPE)"; break;
        case SIGILL:  signalName = "Illegal Instruction (SIGILL)"; break;
        default: break;
    }

    std::string message = "Signal received: ";
    message += signalName;
    message += " (";
    message += std::to_string(signal);
    message += ")";

#ifdef _WIN32
    // On Windows, try to capture stack trace from current context
    message += captureCurrentStackTrace();
#endif

    writeCrashLog(message);

    // Re-raise to get default behavior (core dump on Linux, etc.)
    std::signal(signal, SIG_DFL);
    std::raise(signal);
}

static void installCrashHandlers() {
#ifdef _WIN32
    SetUnhandledExceptionFilter(windowsCrashHandler);
#endif

    // Install signal handlers
    std::signal(SIGSEGV, signalHandler);
    std::signal(SIGABRT, signalHandler);
    std::signal(SIGFPE, signalHandler);
    std::signal(SIGILL, signalHandler);
}

// ============================================================================
// Lua Assembly Builder Registration
// ============================================================================

// Register the assembly builder evaluator function with the Interpreter
// This needs to be done before any function-based assemblies are evaluated
static void initLuaAssemblyBuilder() {
    paracad::assembly::Interpreter::setAssemblyBuilderEvaluator(
        paracad::lua::evaluateAssemblyBuilder);
}


// Error callback for GLFW
static void glfwErrorCallback(int error, const char* description) {
    std::cerr << "GLFW Error " << error << ": " << description << std::endl;
}

// Global state for mouse delta calculation
static float g_lastMouseX = 0.0f;
static float g_lastMouseY = 0.0f;
static bool g_firstMouse = true;

// Build input state from GLFW/ImGui
paracad::render::InputState buildInputState(GLFWwindow* window) {
    paracad::render::InputState input;

    // Mouse position and delta
    double mouseX, mouseY;
    glfwGetCursorPos(window, &mouseX, &mouseY);

    if (g_firstMouse) {
        g_lastMouseX = static_cast<float>(mouseX);
        g_lastMouseY = static_cast<float>(mouseY);
        g_firstMouse = false;
    }

    input.mouseDelta.x = static_cast<float>(mouseX) - g_lastMouseX;
    input.mouseDelta.y = static_cast<float>(mouseY) - g_lastMouseY;
    g_lastMouseX = static_cast<float>(mouseX);
    g_lastMouseY = static_cast<float>(mouseY);

    // Mouse buttons
    input.mouseLeftDown = glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS;
    input.mouseRightDown = glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS;
    input.mouseMiddleDown = glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_MIDDLE) == GLFW_PRESS;

    // Scroll wheel
    ImGuiIO& io = ImGui::GetIO();
    input.mouseWheel = io.MouseWheel;

    // Keyboard
    input.keyW = glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS;
    input.keyA = glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS;
    input.keyS = glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS;
    input.keyD = glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS;
    input.keyQ = glfwGetKey(window, GLFW_KEY_Q) == GLFW_PRESS;
    input.keyE = glfwGetKey(window, GLFW_KEY_E) == GLFW_PRESS;
    input.keyR = glfwGetKey(window, GLFW_KEY_R) == GLFW_PRESS;
    input.keyShift = glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS ||
                     glfwGetKey(window, GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS;

    return input;
}

int main(int argc, char* argv[]) {
    // Install crash handlers first thing
    installCrashHandlers();

    try {
    // Setup GLFW
    glfwSetErrorCallback(glfwErrorCallback);
    if (!glfwInit()) {
        std::cerr << "Failed to initialize GLFW" << std::endl;
        return 1;
    }

    // GL 4.1 Core (matches Go version, macOS compatible)
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 1);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
#ifdef __APPLE__
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
#endif

    // Create window
    GLFWwindow* window = glfwCreateWindow(1280, 720, "ParaCAD", nullptr, nullptr);
    if (!window) {
        std::cerr << "Failed to create GLFW window" << std::endl;
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1); // Enable vsync

    // Initialize GLAD
    if (!gladLoadGLLoader(reinterpret_cast<GLADloadproc>(glfwGetProcAddress))) {
        std::cerr << "Failed to initialize GLAD" << std::endl;
        glfwDestroyWindow(window);
        glfwTerminate();
        return 1;
    }

    std::cout << "OpenGL Version: " << glGetString(GL_VERSION) << std::endl;
    std::cout << "GLSL Version: " << glGetString(GL_SHADING_LANGUAGE_VERSION) << std::endl;

    // Setup Dear ImGui context
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    io.IniFilename = nullptr; // Disable imgui.ini

    // Setup Dear ImGui style
    ImGui::StyleColorsDark();

    // Setup Platform/Renderer backends
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 410");

    // Initialize rendering components
    paracad::render::Renderer renderer;
    renderer.init();

    paracad::render::Grid grid;
    grid.init();

    // Initialize GUI
    paracad::ui::GUI gui;
    gui.init(window);

    // Create viewport manager and default viewport
    paracad::ui::ViewportManager viewportManager;
    paracad::ui::ViewportConfig viewportConfig;
    viewportConfig.id = "viewport_1";
    viewportConfig.title = "3D View";
    viewportConfig.sceneID = "default";
    viewportConfig.cameraPreset = "perspective";
    viewportConfig.width = 800;
    viewportConfig.height = 600;
    viewportConfig.showGrid = true;

    (void)viewportManager.createViewport(viewportConfig);

    // Initialize the Lua assembly builder system
    initLuaAssemblyBuilder();

    // Track stats (will be updated by compile function)
    int triangleCount = 0;
    int vertexCount = 0;

    // Current CSG for export (combined from all parts)
    paracad::csg::CSG currentCSG;

    // Persistent assembly file for animation support
    // The Lua state is stored in the AssemblyFile to allow re-calling builder functions
    std::unique_ptr<paracad::assembly::AssemblyFile> currentAsmFile;
    std::string currentAssemblyID;  // The assembly to rebuild for animation

    // Mesh cache for parts - built once, reused on animation
    paracad::render::MeshCache meshCache;

    // Available scenes for viewport dropdown (populated from assembly file)
    std::vector<std::string> availableScenes = {"default"};

    // Background compilation coordinator
    paracad::compile::CompilationCoordinator compilationCoordinator;

    // Background export state
    std::atomic<bool> exportInProgress{false};
    std::atomic<bool> exportCancelRequested{false};
    std::atomic<float> exportProgress{0.0f};
    std::mutex exportStatusMutex;
    std::string exportStatusMessage;
    std::future<paracad::export_common::ExportPartsResult> exportFuture;

    // Validation state (stored so it can be rendered and accessed later)
    // Per-part validation: maps partId -> LineRenderer for boundary and non-manifold edges
    std::map<std::string, paracad::render::LineRenderer> partBoundaryEdges;
    std::map<std::string, paracad::render::LineRenderer> partNonManifoldEdges;
    paracad::csg::MeshValidation validationResult;  // Aggregated stats for UI
    bool validationDataReady = false;  // True when validation has run and edges are ready to render
    bool showValidationPanel = false;  // True when the validation panel should be shown (user triggered)

    // Per-part validation info for UI display
    std::vector<paracad::ui::GUIStats::PartValidationInfo> perPartValidationInfo;

    // Helper function to run validation on all parts and update visualization
    auto runValidation = [&currentAsmFile, &partBoundaryEdges, &partNonManifoldEdges,
                          &validationResult, &validationDataReady, &perPartValidationInfo]() {
        // Clear previous validation
        partBoundaryEdges.clear();
        partNonManifoldEdges.clear();
        validationResult = paracad::csg::MeshValidation{};
        perPartValidationInfo.clear();

        if (!currentAsmFile || currentAsmFile->parts.empty()) {
            validationDataReady = false;
            return;
        }

        // Validate each part individually
        size_t totalTriangles = 0;
        size_t totalEdges = 0;
        size_t boundaryEdges = 0;
        size_t nonManifoldEdges = 0;
        size_t manifoldEdges = 0;

        for (const auto& [partId, partPtr] : currentAsmFile->parts) {
            if (!partPtr) continue;

            try {
                auto partCSG = paracad::assembly::Interpreter::buildPart(*partPtr);
                if (partCSG.empty()) continue;

                auto partValidation = partCSG.validate();

                totalTriangles += partValidation.totalTriangles;
                totalEdges += partValidation.totalEdges;
                boundaryEdges += partValidation.boundaryEdges;
                nonManifoldEdges += partValidation.nonManifoldEdges;
                manifoldEdges += partValidation.manifoldEdges;

                // Store per-part validation info for UI
                paracad::ui::GUIStats::PartValidationInfo partInfo;
                partInfo.partName = partPtr->name.empty() ? partId : partPtr->name;
                partInfo.totalEdges = partValidation.totalEdges;
                partInfo.boundaryEdges = partValidation.boundaryEdges;
                partInfo.nonManifoldEdges = partValidation.nonManifoldEdges;
                perPartValidationInfo.push_back(partInfo);

                // Create per-part line renderers if there are issues
                if (!partValidation.boundaryEdgeList.empty()) {
                    auto& renderer = partBoundaryEdges[partId];
                    renderer.init();
                    renderer.uploadEdges(partValidation.boundaryEdgeList);
                }
                if (!partValidation.nonManifoldEdgeList.empty()) {
                    auto& renderer = partNonManifoldEdges[partId];
                    renderer.init();
                    renderer.uploadEdges(partValidation.nonManifoldEdgeList);
                }

            } catch (const std::exception& e) {
                std::cerr << "Error validating part " << partPtr->name << ": " << e.what() << std::endl;
            }
        }

        // Store aggregated results for UI
        validationResult.totalTriangles = totalTriangles;
        validationResult.totalEdges = totalEdges;
        validationResult.boundaryEdges = boundaryEdges;
        validationResult.nonManifoldEdges = nonManifoldEdges;
        validationResult.manifoldEdges = manifoldEdges;

        // Mark validation data as ready (edges will be rendered, panel only shows if manually triggered)
        validationDataReady = true;

        // Log results if there are issues
        if (!validationResult.isManifold()) {
            std::cout << "Mesh validation issues detected:" << std::endl;
            std::cout << "  Boundary edges (holes): " << validationResult.boundaryEdges << std::endl;
            std::cout << "  Non-manifold edges: " << validationResult.nonManifoldEdges << std::endl;
        }
    };

    // Frame timing for animation (declared early so callbacks can capture it)
    auto lastFrameTime = std::chrono::high_resolution_clock::now();

    // Note: Scene objects are now stored per-viewport (viewport.getSceneObjects())

    // Helper function to parse Lua error and extract line number
    auto parseErrorLine = [](const std::string& error) -> int {
        // Lua errors typically have format: [string "..."]:LINE: message
        // or filename:LINE: message
        std::regex lineRegex(R"(:(\d+):)");
        std::smatch match;
        if (std::regex_search(error, match, lineRegex)) {
            return std::stoi(match[1].str());
        }
        return 1; // Default to line 1 if we can't parse
    };

    // Function to ensure all parts have cached meshes
    auto cacheParts = [&]() {
        if (!currentAsmFile) return;

        for (const auto& [partId, part] : currentAsmFile->parts) {
            if (!meshCache.contains(partId)) {
                auto csg = paracad::assembly::Interpreter::buildPart(*part);
                meshCache.add(partId, csg.polygons());
                std::cout << "Cached mesh for part: " << partId
                          << " (" << csg.polygons().size() << " triangles)" << std::endl;
            }
        }
    };

    // Function to update scene for a specific viewport at its current animation time
    auto updateViewportScene = [&](paracad::ui::Viewport* vp) {
        if (!currentAsmFile) return;

        auto& anim = vp->getAnimation();

        // Check if we have a view to render from
        paracad::assembly::Interpreter::SceneData sceneData;

        try {
            // Try to get scene data from the view first (supports both assembly and part views)
            if (!anim.viewID.empty()) {
                auto viewIt = currentAsmFile->views.find(anim.viewID);
                if (viewIt != currentAsmFile->views.end()) {
                    sceneData = paracad::assembly::Interpreter::buildSceneDataFromView(
                        *currentAsmFile, *viewIt->second, anim.currentTime);
                } else if (!anim.assemblyID.empty()) {
                    // Fallback to assembly-based rendering
                    sceneData = paracad::assembly::Interpreter::buildSceneDataAtTime(
                        *currentAsmFile, anim.assemblyID, anim.currentTime);
                }
            } else if (!anim.assemblyID.empty()) {
                // No view, use assembly directly
                sceneData = paracad::assembly::Interpreter::buildSceneDataAtTime(
                    *currentAsmFile, anim.assemblyID, anim.currentTime);
            } else {
                // Nothing to render
                return;
            }

            // Convert to viewport scene objects
            std::vector<paracad::ui::ViewportSceneObject> vpSceneObjects;
            vpSceneObjects.reserve(sceneData.objects.size());
            for (const auto& obj : sceneData.objects) {
                paracad::ui::ViewportSceneObject vpObj;
                vpObj.id = obj.id;
                vpObj.partId = obj.partId;
                vpObj.transform = obj.transform;
                vpObj.color = obj.color;
                vpObj.visible = obj.visible;
                vpSceneObjects.push_back(std::move(vpObj));
            }
            vp->setSceneObjects(std::move(vpSceneObjects));

            // Convert debug objects
            std::vector<paracad::ui::ViewportDebugObject> vpDebugObjects;
            vpDebugObjects.reserve(sceneData.debugObjects.size());
            for (const auto& dbg : sceneData.debugObjects) {
                paracad::ui::ViewportDebugObject vpDbg;
                vpDbg.id = dbg.id;
                vpDbg.debugMeshId = dbg.debugMeshId;
                vpDbg.transform = dbg.transform;
                vpDbg.color = dbg.color;
                vpDbg.alpha = dbg.alpha;
                vpDbg.visible = dbg.visible;
                vpDebugObjects.push_back(std::move(vpDbg));
            }
            vp->setDebugObjects(std::move(vpDebugObjects));

            anim.needsSceneRebuild = false;
        } catch (const std::exception& e) {
            std::cerr << "Error updating scene for viewport " << vp->getID()
                      << " at time " << anim.currentTime << ": " << e.what() << std::endl;
        }
    };

    // Function to initialize viewport animation state for a given assembly ID and view
    // If preservePlaybackState is true, keeps currentTime, playing, and reverse state
    auto initViewportAnimationForAssembly = [&](paracad::ui::Viewport* vp, const std::string& assemblyID, const std::string& viewID = "", bool preservePlaybackState = false) {
        auto& anim = vp->getAnimation();

        // Save current playback state if we need to preserve it
        double savedTime = anim.currentTime;
        bool savedPlaying = anim.playing;
        bool savedReverse = anim.reverse;

        anim.assemblyID = assemblyID;
        anim.viewID = viewID;

        // Get loop and boomerang from the View if available
        bool viewLoop = false;
        bool viewBoomerang = false;
        if (!viewID.empty() && currentAsmFile) {
            auto viewIt = currentAsmFile->views.find(viewID);
            if (viewIt != currentAsmFile->views.end()) {
                viewLoop = viewIt->second->loop;
                viewBoomerang = viewIt->second->boomerang;
            }
        }

        if (!assemblyID.empty() && currentAsmFile) {
            auto asmIt = currentAsmFile->assemblies.find(assemblyID);
            if (asmIt != currentAsmFile->assemblies.end() && !asmIt->second->timelineRef.empty()) {
                auto tlIt = currentAsmFile->timelines.find(asmIt->second->timelineRef);
                if (tlIt != currentAsmFile->timelines.end()) {
                    anim.enabled = true;
                    anim.timeline = tlIt->second.get();
                    anim.timelineID = asmIt->second->timelineRef;
                    anim.duration = tlIt->second->duration;
                    anim.loop = viewLoop;
                    anim.boomerang = viewBoomerang;
                    anim.playbackRate = tlIt->second->playbackRate;

                    if (preservePlaybackState) {
                        // Restore playback state, clamping time to new duration
                        anim.currentTime = std::min(savedTime, anim.duration);
                        anim.playing = savedPlaying;
                        anim.reverse = savedReverse;
                    } else {
                        anim.currentTime = 0.0;
                        anim.playing = false;
                        anim.reverse = false;
                    }
                    anim.needsSceneRebuild = true;
                    return;
                }
            }
        }

        // No timeline
        anim.enabled = false;
        anim.timeline = nullptr;
        anim.timelineID.clear();
        anim.needsSceneRebuild = true;
    };

    // Function to initialize viewport animation state from current assembly
    auto initViewportAnimation = [&](paracad::ui::Viewport* vp) {
        initViewportAnimationForAssembly(vp, currentAssemblyID);
    };

    // Function to switch a viewport to display a different view
    // If preservePlaybackState is true, keeps currentTime, playing, and reverse state
    auto switchViewportToView = [&](paracad::ui::Viewport* vp, const std::string& viewID, bool preservePlaybackState = false) {
        if (!currentAsmFile) return;

        // Find the view
        auto viewIt = currentAsmFile->views.find(viewID);
        if (viewIt == currentAsmFile->views.end()) return;

        const auto& view = *viewIt->second;

        if (view.hasAssembly()) {
            // Assembly-based view
            initViewportAnimationForAssembly(vp, view.assemblyRef, viewID, preservePlaybackState);
        } else if (view.hasPart()) {
            // Part-based view - no assembly, no timeline animation
            auto& anim = vp->getAnimation();
            anim.assemblyID.clear();
            anim.viewID = viewID;
            anim.enabled = false;
            anim.timeline = nullptr;
            anim.timelineID.clear();
            anim.needsSceneRebuild = true;
        }

        updateViewportScene(vp);
    };

    // Track previous sceneID for each viewport to detect changes
    std::map<std::string, std::string> viewportPreviousSceneID;

    // Legacy function to build combined CSG for export (slow - rebuilds geometry)
    // Exports at time=0 (parts are static geometry)
    auto buildCombinedCSGForExport = [&]() {
        if (!currentAsmFile || currentAssemblyID.empty()) return;

        try {
            // Export at time 0 (parts are static)
            currentCSG = paracad::assembly::Interpreter::buildAssemblyAtTime(
                *currentAsmFile, currentAssemblyID, 0.0);
        } catch (const std::exception& e) {
            std::cerr << "Error building CSG for export: " << e.what() << std::endl;
        }
    };

    // Initiate background compilation
    auto initiateCompilation = [&](const std::string& script) {
        gui.getEditor().clearErrorMarkers();
        compilationCoordinator.requestCompilation(script);
    };

    // Handle completed compilation results (called from main loop)
    auto handleCompilationResult = [&](std::unique_ptr<paracad::compile::CompilationResult> result) {
        if (!result) return;

        if (result->isSuccess()) {
            std::cout << "Lua script compiled in " << result->luaCompileDuration.count() << " ms" << std::endl;
            std::cout << "CSG built in " << result->csgBuildDuration.count() << " ms" << std::endl;
            std::cout << "Parts: " << result->partCount << std::endl;
            std::cout << "Assemblies: " << result->assemblyCount << std::endl;
            std::cout << "Timelines: " << result->timelineCount << std::endl;

            // Clear timeline pointers before swapping AssemblyFile
            {
                auto allViewports = viewportManager.getAllViewports();
                for (auto* vp : allViewports) {
                    vp->getAnimation().timeline = nullptr;
                }
            }

            // Swap to new AssemblyFile (old one is destroyed here)
            currentAsmFile = std::move(result->assemblyFile);

            std::cout << "Metadata: " << currentAsmFile->metadata.name << " by " << currentAsmFile->metadata.author << std::endl;

            // Clear mesh cache and upload new meshes to GPU
            meshCache.clear();
            for (const auto& [partId, polygons] : result->partMeshes) {
                meshCache.add(partId, polygons);
                std::cout << "Cached mesh for part: " << partId
                          << " (" << polygons.size() << " triangles)" << std::endl;
            }

            // Upload debug meshes to GPU
            for (const auto& [debugId, polygons] : result->debugMeshes) {
                meshCache.add(debugId, polygons);
                std::cout << "Cached debug mesh: " << debugId
                          << " (" << polygons.size() << " triangles)" << std::endl;
            }

            // Find the default view's assembly to build
            currentAssemblyID.clear();
            std::string viewID = currentAsmFile->defaultView;
            if (!viewID.empty()) {
                auto viewIt = currentAsmFile->views.find(viewID);
                if (viewIt != currentAsmFile->views.end() && !viewIt->second->assemblyRef.empty()) {
                    currentAssemblyID = viewIt->second->assemblyRef;
                }
            }

            // If no view found, try to find any assembly
            if (currentAssemblyID.empty() && !currentAsmFile->assemblies.empty()) {
                currentAssemblyID = currentAsmFile->assemblies.begin()->first;
            }

            // Check if assembly has timeline and log it
            if (!currentAssemblyID.empty()) {
                auto asmIt = currentAsmFile->assemblies.find(currentAssemblyID);
                if (asmIt != currentAsmFile->assemblies.end() && !asmIt->second->timelineRef.empty()) {
                    auto tlIt = currentAsmFile->timelines.find(asmIt->second->timelineRef);
                    if (tlIt != currentAsmFile->timelines.end()) {
                        std::cout << "Found timeline: " << tlIt->second->name
                                  << " (duration: " << tlIt->second->duration << "s)" << std::endl;
                    }
                }
            }

            // Update available scenes from the assembly file
            availableScenes.clear();
            for (const auto& [vID, view] : currentAsmFile->views) {
                availableScenes.push_back(vID);
            }
            if (availableScenes.empty()) {
                availableScenes.push_back("default");
            }

            // Initialize all viewport animation states and build initial scenes
            auto allViewports = viewportManager.getAllViewports();
            for (auto* vp : allViewports) {
                const std::string& previousViewID = vp->getSceneID();

                // Check if the previous view still exists in the new assembly
                if (currentAsmFile->views.find(previousViewID) != currentAsmFile->views.end()) {
                    switchViewportToView(vp, previousViewID, true);
                    viewportPreviousSceneID[vp->getID()] = previousViewID;
                } else {
                    // Determine which view to use
                    std::string viewToUse;
                    if (!currentAsmFile->defaultView.empty()) {
                        viewToUse = currentAsmFile->defaultView;
                    } else if (!availableScenes.empty()) {
                        viewToUse = availableScenes[0];
                    }

                    // Use switchViewportToView if we have a valid view, otherwise fallback
                    if (!viewToUse.empty() && currentAsmFile->views.find(viewToUse) != currentAsmFile->views.end()) {
                        switchViewportToView(vp, viewToUse, true);
                        viewportPreviousSceneID[vp->getID()] = viewToUse;
                    } else {
                        // Fallback for files with no views defined
                        initViewportAnimation(vp);
                        updateViewportScene(vp);
                        vp->setSceneID(!availableScenes.empty() ? availableScenes[0] : "default");
                        viewportPreviousSceneID[vp->getID()] = vp->getSceneID();
                    }
                }
            }

            // Update stats from first viewport
            if (!allViewports.empty()) {
                const auto& sceneObjs = allViewports[0]->getSceneObjects();
                triangleCount = 0;
                for (const auto& obj : sceneObjs) {
                    auto* mesh = meshCache.get(obj.partId);
                    if (mesh) {
                        triangleCount += mesh->vertexCount / 3;
                    }
                }
                vertexCount = triangleCount * 3;
            }

            // Fallback for scripts with only parts (no assembly)
            if (currentAssemblyID.empty() && !currentAsmFile->parts.empty()) {
                auto& [partId, part] = *currentAsmFile->parts.begin();
                std::cout << "Building CSG for part: " << part->name << std::endl;

                auto* mesh = meshCache.get(partId);
                if (mesh) {
                    currentCSG = paracad::csg::CSG();  // Clear - mesh already in cache
                    renderer.uploadMesh(result->partMeshes.at(partId));
                    triangleCount = static_cast<int>(result->partMeshes.at(partId).size());
                    vertexCount = triangleCount * 3;
                }
            }

            // Build render tree from the assembly file
            paracad::ui::buildRenderTree(gui.getRenderTreeState(), *currentAsmFile);

            // Run automatic validation to detect and show any mesh issues
            runValidation();

            // Reset frame time after compile so animation doesn't jump forward
            lastFrameTime = std::chrono::high_resolution_clock::now();
        } else {
            // Compilation failed - show error in editor
            std::string errorMsg = result->errorMessage.value_or("Unknown error");
            std::cerr << "Compilation error: " << errorMsg << std::endl;

            std::map<int, std::string> errors;
            errors[result->errorLine] = errorMsg;
            gui.getEditor().setErrorMarkers(errors);
        }
    };

    // Set viewport manager reference for animation panel sync controls
    gui.setViewportManager(&viewportManager);

    // Set recompile callback - initiates background compilation
    gui.setRecompileCallback([&initiateCompilation](const std::string& script) {
        initiateCompilation(script);
    });

    // Set cancel compilation callback
    gui.setCancelCompilationCallback([&compilationCoordinator]() {
        compilationCoordinator.cancelCompilation();
    });

    // Set export callbacks - build combined CSG for export
    gui.setExportSTLCallback([&currentCSG, &buildCombinedCSGForExport](const std::string& filename) {
        buildCombinedCSGForExport();
        if (currentCSG.polygons().empty()) {
            std::cerr << "No geometry to export" << std::endl;
            return;
        }
        std::string error = paracad::export_stl::toSTL(currentCSG, filename);
        if (error.empty()) {
            std::cout << "Exported " << currentCSG.polygons().size() << " triangles to " << filename << std::endl;
        } else {
            std::cerr << "Export failed: " << error << std::endl;
        }
    });

    gui.setExportSTLASCIICallback([&currentCSG, &buildCombinedCSGForExport](const std::string& filename) {
        buildCombinedCSGForExport();
        if (currentCSG.polygons().empty()) {
            std::cerr << "No geometry to export" << std::endl;
            return;
        }
        std::string error = paracad::export_stl::toSTLASCII(currentCSG, filename);
        if (error.empty()) {
            std::cout << "Exported " << currentCSG.polygons().size() << " triangles to " << filename << " (ASCII)" << std::endl;
        } else {
            std::cerr << "Export failed: " << error << std::endl;
        }
    });

    // Set 3MF export callback (single combined mesh)
    gui.setExport3MFCallback([&currentCSG, &buildCombinedCSGForExport](const std::string& filename) {
        buildCombinedCSGForExport();
        if (currentCSG.polygons().empty()) {
            std::cerr << "No geometry to export" << std::endl;
            return;
        }
        std::string error = paracad::export_3mf::to3MF(currentCSG, filename);
        if (error.empty()) {
            std::cout << "Exported " << currentCSG.polygons().size() << " triangles to " << filename << " (3MF)" << std::endl;
        } else {
            std::cerr << "Export failed: " << error << std::endl;
        }
    });

    // Set 3MF export callback for all parts (multiple objects in single 3MF)
    gui.setExportParts3MFCallback([&currentAsmFile, &exportInProgress, &exportCancelRequested,
                                   &exportProgress, &exportStatusMutex, &exportStatusMessage,
                                   &exportFuture](const std::string& filename) {
        if (!currentAsmFile) {
            std::cerr << "No assembly loaded" << std::endl;
            return;
        }
        if (exportInProgress.load()) {
            std::cerr << "Export already in progress" << std::endl;
            return;
        }

        // Reset export state
        exportCancelRequested.store(false);
        exportProgress.store(0.0f);
        {
            std::lock_guard<std::mutex> lock(exportStatusMutex);
            exportStatusMessage = "Starting 3MF export...";
        }
        exportInProgress.store(true);

        auto asmFileCopy = std::make_shared<paracad::assembly::AssemblyFile>(*currentAsmFile);

        exportFuture = std::async(std::launch::async,
            [asmFileCopy, filename, &exportProgress, &exportStatusMutex, &exportStatusMessage,
             &exportCancelRequested]() {
                auto progressCallback = [&](float progress, const std::string& currentPart) {
                    exportProgress.store(progress);
                    std::lock_guard<std::mutex> lock(exportStatusMutex);
                    if (currentPart.empty()) {
                        exportStatusMessage = "Export complete";
                    } else {
                        exportStatusMessage = "Exporting: " + currentPart;
                    }
                };

                return paracad::export_3mf::exportPartsTo3MF(
                    *asmFileCopy, filename, progressCallback, &exportCancelRequested);
            });
    });

    // Set export parts to folder callback (STL) - runs in background thread
    gui.setExportPartsFolderCallback([&currentAsmFile, &exportInProgress, &exportCancelRequested,
                                       &exportProgress, &exportStatusMutex, &exportStatusMessage,
                                       &exportFuture](const std::string& folderPath) {
        if (!currentAsmFile) {
            std::cerr << "No assembly loaded" << std::endl;
            return;
        }
        if (exportInProgress.load()) {
            std::cerr << "Export already in progress" << std::endl;
            return;
        }

        // Reset export state
        exportCancelRequested.store(false);
        exportProgress.store(0.0f);
        {
            std::lock_guard<std::mutex> lock(exportStatusMutex);
            exportStatusMessage = "Starting export...";
        }
        exportInProgress.store(true);

        // Make a copy of the parts we need to export (since we're going to another thread)
        // We need to capture everything we need by value or shared_ptr
        auto asmFileCopy = std::make_shared<paracad::assembly::AssemblyFile>(*currentAsmFile);

        // Launch export in background thread
        exportFuture = std::async(std::launch::async,
            [asmFileCopy, folderPath, &exportProgress, &exportStatusMutex, &exportStatusMessage,
             &exportCancelRequested]() {
                // Progress callback updates the atomic progress and status
                auto progressCallback = [&](float progress, const std::string& currentPart) {
                    exportProgress.store(progress);
                    std::lock_guard<std::mutex> lock(exportStatusMutex);
                    if (currentPart.empty()) {
                        exportStatusMessage = "Export complete";
                    } else {
                        exportStatusMessage = "Exporting: " + currentPart;
                    }
                };

                return paracad::export_stl::exportPartsToFolder(
                    *asmFileCopy, folderPath, progressCallback, &exportCancelRequested);
            });
    });

    // Set cancel export callback
    gui.setCancelExportCallback([&exportCancelRequested]() {
        exportCancelRequested.store(true);
    });

    // Set file load callback - load file into editor and compile
    gui.setFileLoadCallback([&gui, &initiateCompilation](const std::string& filename) {
        if (gui.getEditor().loadFile(filename)) {
            std::cout << "Loaded: " << filename << std::endl;
            initiateCompilation(gui.getEditor().getText());
        } else {
            std::cerr << "Failed to load: " << filename << std::endl;
        }
    });

    // Set render tree selection callback - build intermediate mesh and update viewport highlights
    gui.setRenderTreeSelectionCallback([&gui, &meshCache, &viewportManager](const std::string& nodeId) {
        auto& renderTreeState = gui.getRenderTreeState();

        // Clear previous highlight from all viewports
        auto allViewports = viewportManager.getAllViewports();
        for (auto* vp : allViewports) {
            vp->clearHighlight();
        }

        if (nodeId.empty()) {
            // Deselected - nothing more to do
            return;
        }

        // Find the selected node
        paracad::ui::RenderTreeNode* node = paracad::ui::findNodeById(renderTreeState, nodeId);
        if (!node) {
            return;
        }

        // Build intermediate mesh for the selected node (on-demand)
        std::string meshId = paracad::ui::buildIntermediateMesh(renderTreeState, nodeId, meshCache);
        if (meshId.empty()) {
            std::cerr << "Failed to build intermediate mesh for node: " << nodeId << std::endl;
            return;
        }

        // Set highlight on all viewports showing the same part
        for (auto* vp : allViewports) {
            // Check if any scene object in this viewport references the same part
            const auto& sceneObjs = vp->getSceneObjects();
            for (const auto& obj : sceneObjs) {
                if (obj.partId == node->partId) {
                    // Compose scene object transform with node's parent accumulated transform
                    // This handles part-based views where the view has a partTransform
                    glm::mat4 highlightTransform = obj.transform * node->parentAccumulatedTransform;
                    vp->setHighlight(meshId, highlightTransform);
                    break;
                }
            }
        }
    });

    // Set editor line change callback - highlight geometry matching cursor line
    gui.setEditorLineChangeCallback([&gui, &meshCache, &viewportManager](int line) {
        auto& renderTreeState = gui.getRenderTreeState();

        // Clear previous highlights from all viewports
        auto allViewports = viewportManager.getAllViewports();
        for (auto* vp : allViewports) {
            vp->clearHighlight();
        }

        // Find all nodes matching this line
        auto matchingNodes = paracad::ui::findNodesByLine(renderTreeState, line);
        if (matchingNodes.empty()) {
            return;
        }

        // Build meshes and add highlights for ALL matching nodes
        for (auto* node : matchingNodes) {
            // Build intermediate mesh for the node (on-demand)
            std::string meshId = paracad::ui::buildIntermediateMesh(renderTreeState, node->id, meshCache);
            if (meshId.empty()) {
                continue;
            }

            // Add highlight on all viewports showing the same part
            for (auto* vp : allViewports) {
                const auto& sceneObjs = vp->getSceneObjects();
                for (const auto& obj : sceneObjs) {
                    if (obj.partId == node->partId) {
                        // Compose scene object transform with node's parent accumulated transform
                        // This handles part-based views where the view has a partTransform
                        glm::mat4 highlightTransform = obj.transform * node->parentAccumulatedTransform;
                        vp->addHighlight(meshId, highlightTransform);
                        break;
                    }
                }
            }
        }

        // Select the first node in the render tree for visual consistency
        renderTreeState.selectedNodeId = matchingNodes[0]->id;
    });

    // Set mesh validation callback - runs validation and shows the panel
    gui.setValidateMeshCallback([&runValidation, &showValidationPanel]() {
        runValidation();
        showValidationPanel = true;  // User manually triggered, so show the panel
    });

    // Set clear validation callback - clears data and hides the panel
    gui.setClearValidationCallback([&partBoundaryEdges, &partNonManifoldEdges, &validationDataReady, &showValidationPanel]() {
        partBoundaryEdges.clear();
        partNonManifoldEdges.clear();
        validationDataReady = false;
        showValidationPanel = false;
    });

    // Handle command-line argument: open file if provided, else start empty
    if (argc > 1) {
        std::string filename = argv[1];
        auto error = gui.getEditor().loadFile(filename);
        if (error) {
            std::cerr << *error << std::endl;
            // Fall back to empty file on error
            gui.getEditor().newFile();
        } else {
            std::cout << "Loaded: " << filename << std::endl;
            initiateCompilation(gui.getEditor().getText());
        }
    } else {
        // Start with empty editor
        gui.getEditor().newFile();
    }

    // FPS tracking
    float fps = 0.0f;
    int frameCount = 0;
    float fpsTimer = 0.0f;

    std::cout << "Triangle count: " << triangleCount << std::endl;
    std::cout << "Entering main loop..." << std::endl;

    // Main loop
    while (!glfwWindowShouldClose(window)) {
        glfwPollEvents();

        // Calculate delta time
        auto currentTime = std::chrono::high_resolution_clock::now();
        float deltaTime = std::chrono::duration<float>(currentTime - lastFrameTime).count();
        lastFrameTime = currentTime;

        // FPS calculation
        frameCount++;
        fpsTimer += deltaTime;
        if (fpsTimer >= 1.0f) {
            fps = static_cast<float>(frameCount) / fpsTimer;
            frameCount = 0;
            fpsTimer = 0.0f;
        }

        // Start the Dear ImGui frame
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        gui.newFrame();

        // Handle F5 key for compile (global shortcut)
        static bool f5WasPressed = false;
        bool f5Pressed = glfwGetKey(window, GLFW_KEY_F5) == GLFW_PRESS;
        if (f5Pressed && !f5WasPressed) {
            initiateCompilation(gui.getEditor().getText());
        }
        f5WasPressed = f5Pressed;

        // Process background compilation state machine
        if (compilationCoordinator.update()) {
            // State changed - check if compilation completed
            if (compilationCoordinator.getState() == paracad::compile::CompilationCoordinator::State::IDLE) {
                auto result = compilationCoordinator.takeResult();
                handleCompilationResult(std::move(result));
            }
        }

        // Update per-viewport animation and rebuild scenes as needed
        {
            auto allViewports = viewportManager.getAllViewports();
            for (auto* vp : allViewports) {
                // Check if viewport's sceneID (view) has changed
                const std::string& vpID = vp->getID();
                const std::string& currentSceneID = vp->getSceneID();
                auto prevIt = viewportPreviousSceneID.find(vpID);
                if (prevIt == viewportPreviousSceneID.end()) {
                    // First time seeing this viewport, store its sceneID
                    viewportPreviousSceneID[vpID] = currentSceneID;
                } else if (prevIt->second != currentSceneID) {
                    // SceneID changed, switch to the new view
                    switchViewportToView(vp, currentSceneID);
                    viewportPreviousSceneID[vpID] = currentSceneID;
                }

                // Animation updates are safe even during compilation since old state stays valid
                // Only skip if we don't have an assembly file yet
                if (currentAsmFile) {
                    // Advance animation time if playing
                    vp->updateAnimation(deltaTime);

                    // Rebuild scene if needed (time changed or scrubbed)
                    if (vp->getAnimation().needsSceneRebuild) {
                        updateViewportScene(vp);
                    }
                }
            }
        }

        // Render main UI
        gui.renderUI();

        // Handle new viewport requests
        if (gui.wasNewViewportRequested()) {
            gui.clearNewViewportRequest();
            static int viewportCounter = 2;
            paracad::ui::ViewportConfig newConfig;
            newConfig.id = "viewport_" + std::to_string(viewportCounter++);
            newConfig.title = "3D View";
            // Use the current assembly file's default view or first available view
            if (currentAsmFile && !currentAsmFile->defaultView.empty()) {
                newConfig.sceneID = currentAsmFile->defaultView;
            } else if (!availableScenes.empty()) {
                newConfig.sceneID = availableScenes[0];
            } else {
                newConfig.sceneID = "default";
            }
            newConfig.cameraPreset = "perspective";
            newConfig.width = 600;
            newConfig.height = 400;
            newConfig.showGrid = true;
            auto* newVp = viewportManager.createViewport(newConfig);

            // Initialize animation state for new viewport (starts at time=0, paused)
            initViewportAnimation(newVp);
            updateViewportScene(newVp);
        }

        // Handle viewport deletions
        for (const auto& vpId : gui.getViewportsToDelete()) {
            try {
                viewportManager.removeViewport(vpId);
            } catch (...) {}
        }
        gui.clearViewportsToDelete();

        // Clear hover state from previous frame
        gui.clearHoverState();

        // Reset mouse tracking if interaction just started (prevents jump)
        if (gui.didInteractionJustStart()) {
            g_firstMouse = true;
            gui.clearInteractionStartFlag();
        }

        // Build input state (after UI rendered so WantCapture flags are correct)
        paracad::render::InputState inputState = buildInputState(window);

        // Render all viewports
        auto viewports = viewportManager.getAllViewports();
        for (auto* vp : viewports) {
            // Render viewport ImGui window
            gui.renderViewport(vp, &inputState, availableScenes);

            // Render 3D content to viewport's framebuffer
            vp->getFramebuffer().bind();

            glClearColor(0.15f, 0.15f, 0.15f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

            // Clear pick buffer to 0 (no object)
            vp->getFramebuffer().bindForPicking();
            GLuint zero = 0;
            glClearBufferuiv(GL_COLOR, 0, &zero);
            vp->getFramebuffer().bindForColor();

            glEnable(GL_DEPTH_TEST);

            glm::mat4 view = vp->getViewMatrix();
            glm::mat4 projection = vp->getProjectionMatrix();
            glm::vec3 cameraPos = vp->getViewPosition();

            // Draw grid
            if (vp->getShowGrid()) {
                grid.draw(view, projection);
            }

            // Draw scene objects from this viewport (each with its own transform)
            glm::vec3 lightDir = glm::normalize(glm::vec3(1.0f, 1.0f, 1.0f));
            const auto& vpSceneObjects = vp->getSceneObjects();

            // Set wireframe mode if enabled for this viewport
            bool wireframeMode = vp->getWireframe();
            if (wireframeMode) {
                glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
            }

            if (!vpSceneObjects.empty()) {
                // Pass 1: Opaque objects
                for (const auto& obj : vpSceneObjects) {
                    if (!obj.visible) continue;

                    auto* mesh = meshCache.get(obj.partId);
                    if (!mesh || mesh->vertexCount == 0) continue;

                    glm::vec3 objectColor(obj.color[0], obj.color[1], obj.color[2]);

                    // Use the shader from the renderer
                    renderer.shader().use();
                    renderer.shader().setMat4("model", obj.transform);
                    renderer.shader().setMat4("view", view);
                    renderer.shader().setMat4("projection", projection);
                    renderer.shader().setVec3("lightDir", lightDir);
                    renderer.shader().setVec3("viewPos", cameraPos);
                    renderer.shader().setVec3("objectColor", objectColor);
                    renderer.shader().setFloat("alpha", 1.0f);  // Fully opaque

                    glBindVertexArray(mesh->vao);
                    glDrawArrays(GL_TRIANGLES, 0, mesh->vertexCount);
                    glBindVertexArray(0);
                }
            } else {
                // Legacy single-mesh path (fallback)
                glm::mat4 model(1.0f);
                glm::vec3 objectColor(0.7f, 0.7f, 0.7f);
                renderer.shader().use();
                renderer.shader().setFloat("alpha", 1.0f);  // Fully opaque
                renderer.draw(model, view, projection, lightDir, cameraPos, objectColor);
            }

            // Pass 2: Debug objects (translucent, X-ray style - always on top)
            const auto& debugObjects = vp->getDebugObjects();
            if (!debugObjects.empty()) {
                // Enable blending for transparency
                glEnable(GL_BLEND);
                glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

                // Disable depth test so debug objects render on top of everything (X-ray)
                glDisable(GL_DEPTH_TEST);

                // Cull back faces to reduce visual clutter
                glEnable(GL_CULL_FACE);
                glCullFace(GL_BACK);

                for (const auto& debugObj : debugObjects) {
                    if (!debugObj.visible) continue;

                    auto* mesh = meshCache.get(debugObj.debugMeshId);
                    if (!mesh || mesh->vertexCount == 0) continue;

                    glm::vec3 objectColor(debugObj.color[0], debugObj.color[1], debugObj.color[2]);

                    renderer.shader().use();
                    renderer.shader().setMat4("model", debugObj.transform);
                    renderer.shader().setMat4("view", view);
                    renderer.shader().setMat4("projection", projection);
                    renderer.shader().setVec3("lightDir", lightDir);
                    renderer.shader().setVec3("viewPos", cameraPos);
                    renderer.shader().setVec3("objectColor", objectColor);
                    renderer.shader().setFloat("alpha", debugObj.alpha);

                    glBindVertexArray(mesh->vao);
                    glDrawArrays(GL_TRIANGLES, 0, mesh->vertexCount);
                    glBindVertexArray(0);
                }

                // Restore state
                glDisable(GL_CULL_FACE);
                glEnable(GL_DEPTH_TEST);
                glDisable(GL_BLEND);
            }

            // Pass 3: Render tree highlights (translucent, X-ray style - always on top)
            const auto& highlight = vp->getHighlight();
            if (highlight.active && !highlight.entries.empty()) {
                // Enable blending for transparency
                glEnable(GL_BLEND);
                glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
                glDisable(GL_DEPTH_TEST);

                // Cull back faces to reduce visual clutter
                glEnable(GL_CULL_FACE);
                glCullFace(GL_BACK);

                renderer.shader().use();
                renderer.shader().setMat4("view", view);
                renderer.shader().setMat4("projection", projection);
                renderer.shader().setVec3("lightDir", lightDir);
                renderer.shader().setVec3("viewPos", cameraPos);

                // Render all highlight entries
                for (const auto& entry : highlight.entries) {
                    auto* mesh = meshCache.get(entry.meshId);
                    if (!mesh || mesh->vertexCount == 0) continue;

                    glm::vec3 objectColor(entry.color[0], entry.color[1], entry.color[2]);

                    renderer.shader().setMat4("model", entry.transform);
                    renderer.shader().setVec3("objectColor", objectColor);
                    renderer.shader().setFloat("alpha", entry.alpha);

                    glBindVertexArray(mesh->vao);
                    glDrawArrays(GL_TRIANGLES, 0, mesh->vertexCount);
                    glBindVertexArray(0);
                }

                glDisable(GL_CULL_FACE);
                glEnable(GL_DEPTH_TEST);
                glDisable(GL_BLEND);
            }

            // Restore polygon mode after main rendering passes
            if (wireframeMode) {
                glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
            }

            // Draw orbit center indicator when orbiting
            if (vp->getCamera().isOrbiting()) {
                glm::vec3 target = vp->getCamera().getTarget();
                float cameraDistance = vp->getCamera().distance();

                // Draw a simple wireframe sphere using line segments
                glDisable(GL_DEPTH_TEST); // Always visible
                glLineWidth(2.0f);

                // Use the shader to draw lines
                renderer.shader().use();
                glm::mat4 model = glm::translate(glm::mat4(1.0f), target);
                renderer.shader().setMat4("model", model);
                renderer.shader().setMat4("view", view);
                renderer.shader().setMat4("projection", projection);
                renderer.shader().setVec3("objectColor", glm::vec3(1.0f, 0.6f, 0.0f)); // Orange

                // Draw three orthogonal circles (simple sphere indicator)
                // Scale radius with camera distance (1% of distance, clamped)
                const int segments = 16;
                const float radius = std::clamp(cameraDistance * 0.01f, 0.5f, 5.0f);

                // Create a simple VAO for lines
                GLuint vao, vbo;
                glGenVertexArrays(1, &vao);
                glGenBuffers(1, &vbo);
                glBindVertexArray(vao);
                glBindBuffer(GL_ARRAY_BUFFER, vbo);

                std::vector<float> vertices;
                // XY circle
                for (int i = 0; i <= segments; i++) {
                    float angle = (float)i / segments * 2.0f * 3.14159f;
                    vertices.push_back(radius * cos(angle));
                    vertices.push_back(radius * sin(angle));
                    vertices.push_back(0.0f);
                }
                // XZ circle
                for (int i = 0; i <= segments; i++) {
                    float angle = (float)i / segments * 2.0f * 3.14159f;
                    vertices.push_back(radius * cos(angle));
                    vertices.push_back(0.0f);
                    vertices.push_back(radius * sin(angle));
                }
                // YZ circle
                for (int i = 0; i <= segments; i++) {
                    float angle = (float)i / segments * 2.0f * 3.14159f;
                    vertices.push_back(0.0f);
                    vertices.push_back(radius * cos(angle));
                    vertices.push_back(radius * sin(angle));
                }

                glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(float), vertices.data(), GL_STATIC_DRAW);
                glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);
                glEnableVertexAttribArray(0);

                glDrawArrays(GL_LINE_STRIP, 0, segments + 1); // XY circle
                glDrawArrays(GL_LINE_STRIP, segments + 1, segments + 1); // XZ circle
                glDrawArrays(GL_LINE_STRIP, 2 * (segments + 1), segments + 1); // YZ circle

                glDeleteBuffers(1, &vbo);
                glDeleteVertexArrays(1, &vao);

                glLineWidth(1.0f);
                glEnable(GL_DEPTH_TEST);
            }

            // Pass 4: Draw validation edges for parts visible in this viewport
            if (validationDataReady) {
                // Iterate over scene objects and draw edges for each part instance
                for (const auto& obj : vpSceneObjects) {
                    if (!obj.visible) continue;

                    // Draw boundary edges (holes) in yellow for this part
                    auto boundaryIt = partBoundaryEdges.find(obj.partId);
                    if (boundaryIt != partBoundaryEdges.end() && boundaryIt->second.hasEdges()) {
                        boundaryIt->second.draw(obj.transform, view, projection,
                                                glm::vec3(1.0f, 1.0f, 0.0f), 3.0f);
                    }

                    // Draw non-manifold edges in red for this part
                    auto nonManifoldIt = partNonManifoldEdges.find(obj.partId);
                    if (nonManifoldIt != partNonManifoldEdges.end() && nonManifoldIt->second.hasEdges()) {
                        nonManifoldIt->second.draw(obj.transform, view, projection,
                                                   glm::vec3(1.0f, 0.0f, 0.0f), 3.0f);
                    }
                }
            }

            vp->getFramebuffer().unbind();
            vp->getFramebuffer().markResizeComplete();
        }

        // Update stats
        if (!viewports.empty()) {
            glm::vec3 pos = viewports[0]->getViewPosition();
            paracad::ui::GUIStats stats;
            stats.fps = fps;
            stats.triangleCount = triangleCount;
            stats.vertexCount = vertexCount;
            stats.cameraPos[0] = pos.x;
            stats.cameraPos[1] = pos.y;
            stats.cameraPos[2] = pos.z;

            // Compilation status
            stats.isCompiling = compilationCoordinator.isCompiling();
            stats.compilationProgress = compilationCoordinator.getProgress();
            stats.compilationStatus = compilationCoordinator.getStatusMessage();

            // Export status
            stats.isExporting = exportInProgress.load();
            stats.exportProgress = exportProgress.load();
            {
                std::lock_guard<std::mutex> lock(exportStatusMutex);
                stats.exportStatus = exportStatusMessage;
            }

            // Validation status - use showValidationPanel for the panel, validationDataReady for edges
            stats.showValidation = showValidationPanel;
            stats.validationBoundaryEdges = validationResult.boundaryEdges;
            stats.validationNonManifoldEdges = validationResult.nonManifoldEdges;
            stats.validationTotalEdges = validationResult.totalEdges;
            stats.perPartValidation = perPartValidationInfo;

            // Check if export completed
            if (exportInProgress.load() && exportFuture.valid()) {
                // Check if future is ready (non-blocking)
                if (exportFuture.wait_for(std::chrono::milliseconds(0)) == std::future_status::ready) {
                    auto result = exportFuture.get();
                    exportInProgress.store(false);

                    // Print results
                    if (result.cancelled) {
                        std::cout << "Export cancelled" << std::endl;
                    } else {
                        std::cout << "Exported " << result.exportedCount << " parts, skipped "
                                  << result.skippedCount << " unnamed parts" << std::endl;
                    }

                    for (const auto& file : result.exportedFiles) {
                        std::cout << "  - " << file << std::endl;
                    }
                    for (const auto& error : result.errors) {
                        std::cerr << "  Error: " << error << std::endl;
                    }
                }
            }

            gui.setStats(stats);
        }

        // Rendering
        ImGui::Render();
        int display_w, display_h;
        glfwGetFramebufferSize(window, &display_w, &display_h);
        glViewport(0, 0, display_w, display_h);
        glClearColor(0.1f, 0.1f, 0.1f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        // Update and Render additional Platform Windows
        if (io.ConfigFlags & ImGuiConfigFlags_ViewportsEnable) {
            GLFWwindow* backup_current_context = glfwGetCurrentContext();
            ImGui::UpdatePlatformWindows();
            ImGui::RenderPlatformWindowsDefault();
            glfwMakeContextCurrent(backup_current_context);
        }

        glfwSwapBuffers(window);
    }

    // Cleanup
    viewportManager.clear();

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();

    glfwDestroyWindow(window);
    glfwTerminate();

    return 0;

    } catch (const std::exception& e) {
        writeCrashLog(std::string("Unhandled exception: ") + e.what());
        return 1;
    } catch (...) {
        writeCrashLog("Unhandled unknown exception");
        return 1;
    }
}

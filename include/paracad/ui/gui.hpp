#pragma once

#include <string>
#include <vector>
#include <functional>
#include <imgui.h>
#include <imgui_internal.h>
#include <GLFW/glfw3.h>
#include <paracad/ui/viewport.hpp>
#include <paracad/ui/viewport_manager.hpp>
#include <paracad/ui/editor.hpp>
#include <paracad/ui/render_tree.hpp>
#include <nfd.hpp>

namespace paracad::ui {

/// File dialog operation mode
enum class FileDialogMode {
    None,
    Open,
    SaveAs,
    ExportSTL,
    ExportSTLASCII,
    Export3MF,
    ExportPartsFolder,      // STL per part to folder
    ExportParts3MF          // All parts to single 3MF
};

/// Statistics for display in the GUI
struct GUIStats {
    int triangleCount = 0;
    int vertexCount = 0;
    float cameraPos[3] = {0, 0, 0};
    float fps = 0.0f;

    // Compilation status
    bool isCompiling = false;
    float compilationProgress = 0.0f;  // 0.0 to 1.0
    std::string compilationStatus;     // Status message

    // Export status
    bool isExporting = false;
    float exportProgress = 0.0f;       // 0.0 to 1.0
    std::string exportStatus;          // Status message (e.g., "Exporting: PartName")

    // Validation status
    bool showValidation = false;
    size_t validationBoundaryEdges = 0;
    size_t validationNonManifoldEdges = 0;
    size_t validationTotalEdges = 0;

    // Per-part validation breakdown
    struct PartValidationInfo {
        std::string partName;
        size_t totalEdges = 0;
        size_t boundaryEdges = 0;
        size_t nonManifoldEdges = 0;
    };
    std::vector<PartValidationInfo> perPartValidation;
};

/// Event publisher interface - GUI publishes events through this
class EventPublisher {
public:
    virtual ~EventPublisher() = default;
    virtual void publishViewChanged(const std::string& viewName) = 0;
    virtual void publishFileLoad(const std::string& filename) = 0;
    virtual void publishRecompile() = 0;
};

/// Main GUI class for Dear ImGui integration with docking layout
class GUI {
public:
    GUI() = default;
    ~GUI() { destroy(); }

    // Non-copyable
    GUI(const GUI&) = delete;
    GUI& operator=(const GUI&) = delete;

    /// Initialize the GUI (must be called after OpenGL context is created)
    /// @param window GLFW window handle
    /// @return true if initialization succeeded
    bool init(GLFWwindow* window);

    /// Clean up GUI resources
    void destroy();

    /// Begin a new ImGui frame
    void newFrame();

    /// Render the ImGui frame
    void render();

    /// Set statistics for display
    void setStats(const GUIStats& stats) { m_stats = stats; }

    /// Set available view names
    void setViewNames(const std::vector<std::string>& views);

    /// Set current view by name
    void setCurrentView(const std::string& viewName);

    /// Get current view name
    std::string getCurrentView() const;

    /// Set event publisher for UI events
    void setEventPublisher(EventPublisher* publisher) { m_eventPublisher = publisher; }

    /// Check if ImGui wants to capture mouse input
    bool wantsCaptureMouse() const;

    /// Check if ImGui wants to capture keyboard input
    bool wantsCaptureKeyboard() const;

    /// Render the main UI (dockspace, menus, panels)
    void renderUI();

    /// Render a viewport as an ImGui window
    /// @param viewport The viewport to render
    /// @param inputProvider Input state for camera updates
    /// @param availableScenes List of available scene names
    void renderViewport(Viewport* viewport, const render::InputState* inputProvider,
                        const std::vector<std::string>& availableScenes);

    /// Check if a new viewport was requested
    bool wasNewViewportRequested() const { return m_requestNewViewport; }

    /// Clear the new viewport request flag
    void clearNewViewportRequest() { m_requestNewViewport = false; }

    /// Get list of viewports to delete
    const std::vector<std::string>& getViewportsToDelete() const { return m_viewportsToDelete; }

    /// Clear the delete list
    void clearViewportsToDelete() { m_viewportsToDelete.clear(); }

    // UI visibility toggles
    bool isShowingStats() const { return m_showStats; }
    void setShowStats(bool show) { m_showStats = show; }

    /// Set callback for exit request
    void setExitCallback(std::function<void()> callback) { m_exitCallback = callback; }

    /// Get the code editor
    Editor& getEditor() { return m_editor; }
    const Editor& getEditor() const { return m_editor; }

    /// Check if editor is shown
    bool isShowingEditor() const { return m_showEditor; }
    void setShowEditor(bool show) { m_showEditor = show; }

    /// Set callback for when code is recompiled
    void setRecompileCallback(std::function<void(const std::string&)> callback) {
        m_recompileCallback = callback;
    }

    /// Set callback for STL export (binary)
    void setExportSTLCallback(std::function<void(const std::string&)> callback) {
        m_exportSTLCallback = callback;
    }

    /// Set callback for STL export (ASCII)
    void setExportSTLASCIICallback(std::function<void(const std::string&)> callback) {
        m_exportSTLASCIICallback = callback;
    }

    /// Set callback for exporting parts to a folder (STL)
    void setExportPartsFolderCallback(std::function<void(const std::string&)> callback) {
        m_exportPartsFolderCallback = callback;
    }

    /// Set callback for 3MF export (single mesh)
    void setExport3MFCallback(std::function<void(const std::string&)> callback) {
        m_export3MFCallback = callback;
    }

    /// Set callback for exporting all parts to single 3MF file
    void setExportParts3MFCallback(std::function<void(const std::string&)> callback) {
        m_exportParts3MFCallback = callback;
    }

    /// Set callback for file load (open assembly)
    void setFileLoadCallback(std::function<void(const std::string&)> callback) {
        m_fileLoadCallback = callback;
    }

    /// Set callback for cancelling compilation
    void setCancelCompilationCallback(std::function<void()> callback) {
        m_cancelCompilationCallback = callback;
    }

    /// Set callback for cancelling export
    void setCancelExportCallback(std::function<void()> callback) {
        m_cancelExportCallback = callback;
    }

    /// Check if animation panel is shown
    bool isShowingAnimation() const { return m_showAnimation; }
    void setShowAnimation(bool show) { m_showAnimation = show; }

    /// Check if render tree panel is shown
    bool isShowingRenderTree() const { return m_showRenderTree; }
    void setShowRenderTree(bool show) { m_showRenderTree = show; }

    /// Get render tree state
    RenderTreeState& getRenderTreeState() { return m_renderTreeState; }
    const RenderTreeState& getRenderTreeState() const { return m_renderTreeState; }

    /// Set callback for render tree selection changes
    void setRenderTreeSelectionCallback(std::function<void(const std::string&)> callback) {
        m_renderTreeSelectionCallback = callback;
    }

    /// Set callback for editor cursor line changes (for geometry highlighting)
    /// Callback receives the current cursor line (1-based)
    void setEditorLineChangeCallback(std::function<void(int)> callback) {
        m_editorLineChangeCallback = callback;
    }

    /// Set callback for mesh validation
    void setValidateMeshCallback(std::function<void()> callback) {
        m_validateMeshCallback = callback;
    }

    /// Set callback for clearing validation visualization
    void setClearValidationCallback(std::function<void()> callback) {
        m_clearValidationCallback = callback;
    }

    /// Set viewport manager reference for animation panel sync controls
    void setViewportManager(ViewportManager* viewportManager) {
        m_viewportManager = viewportManager;
    }

    /// Clear hover state (called each frame before rendering viewports)
    void clearHoverState() { m_hoveredViewportID.clear(); }

    /// Check if interaction just started this frame (for resetting mouse tracking)
    bool didInteractionJustStart() const { return m_interactionJustStarted; }
    void clearInteractionStartFlag() { m_interactionJustStarted = false; }

private:
    GLFWwindow* m_window = nullptr;
    GUIStats m_stats;

    // View state
    std::vector<std::string> m_viewNames = {"None"};
    int m_currentViewIdx = 0;

    // Event publisher
    EventPublisher* m_eventPublisher = nullptr;

    // UI visibility toggles
    bool m_showStats = false;
    FileDialogMode m_fileDialogMode = FileDialogMode::None;
    bool m_showAboutDialog = false;
    bool m_showControlsDialog = false;
    bool m_showEditor = true;  // Show editor by default
    bool m_showAnimation = false;
    bool m_showRenderTree = false;

    // Render tree state
    RenderTreeState m_renderTreeState;

    // Editor
    Editor m_editor;

    // Animation - ViewportManager reference for sync controls
    ViewportManager* m_viewportManager = nullptr;

    // Docking state
    bool m_dockLayoutInitialized = false;

    // Viewport management
    bool m_requestNewViewport = false;
    std::vector<std::string> m_viewportsToDelete;
    std::string m_interactingViewportID;
    std::string m_hoveredViewportID;  // Track which viewport mouse is over
    bool m_interactionJustStarted = false;  // Flag for resetting mouse tracking

    // Callbacks
    std::function<void()> m_exitCallback;
    std::function<void(const std::string&)> m_recompileCallback;
    std::function<void(const std::string&)> m_exportSTLCallback;
    std::function<void(const std::string&)> m_exportSTLASCIICallback;
    std::function<void(const std::string&)> m_export3MFCallback;
    std::function<void(const std::string&)> m_exportPartsFolderCallback;
    std::function<void(const std::string&)> m_exportParts3MFCallback;
    std::function<void(const std::string&)> m_fileLoadCallback;
    std::function<void()> m_cancelCompilationCallback;
    std::function<void()> m_cancelExportCallback;
    std::function<void(const std::string&)> m_renderTreeSelectionCallback;
    std::function<void(int)> m_editorLineChangeCallback;
    std::function<void()> m_validateMeshCallback;
    std::function<void()> m_clearValidationCallback;
    int m_lastEditorLine = -1;  // Track last cursor line for change detection

    // Private methods
    void setupDockspace();
    void renderMenuBar();
    void renderStatsPanel();
    void renderViewsPanel();
    void renderEditorPanel();
    void renderAnimationPanel();
    void renderRenderTreePanel();
    void renderValidationPanel();
    void renderAboutDialog();
    void renderControlsDialog();
    void renderFileDialog();
    void renderCompilationProgress();
    void renderExportProgress();
    void processGlobalShortcuts();

    // View switching
    void nextView();
    void prevView();
    void setViewByIndex(int idx);
};

// ============================================================================
// Implementation
// ============================================================================

inline bool GUI::init(GLFWwindow* window) {
    m_window = window;

    // Initialize NFD (Native File Dialog)
    NFD_Init();

    // Create ImGui context
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();

    // Enable docking and multi-viewports
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    io.ConfigFlags |= ImGuiConfigFlags_ViewportsEnable;

    // Disable imgui.ini - we manage all state ourselves
    io.IniFilename = nullptr;

    // Setup Dear ImGui style
    ImGui::StyleColorsDark();

    // When viewports are enabled, tweak WindowRounding/WindowBg for platform consistency
    ImGuiStyle& style = ImGui::GetStyle();
    if (io.ConfigFlags & ImGuiConfigFlags_ViewportsEnable) {
        style.WindowRounding = 0.0f;
        style.Colors[ImGuiCol_WindowBg].w = 1.0f;
    }

    return true;
}

inline void GUI::destroy() {
    // Clean up NFD
    NFD_Quit();

    // Note: ImGui backends should be shut down by the application
    // ImGui::DestroyContext() should be called after backend shutdown
}

inline void GUI::newFrame() {
    ImGui::NewFrame();
}

inline void GUI::render() {
    ImGui::Render();

    // Update and render platform windows (for multi-viewport support)
    ImGuiIO& io = ImGui::GetIO();
    if (io.ConfigFlags & ImGuiConfigFlags_ViewportsEnable) {
        ImGui::UpdatePlatformWindows();
        ImGui::RenderPlatformWindowsDefault();

        // Restore context to main window after rendering platform windows
        glfwMakeContextCurrent(m_window);
    }
}

inline void GUI::setViewNames(const std::vector<std::string>& views) {
    m_viewNames = views;
    if (!views.empty()) {
        m_currentViewIdx = 0;
    }
}

inline void GUI::setCurrentView(const std::string& viewName) {
    for (size_t i = 0; i < m_viewNames.size(); ++i) {
        if (m_viewNames[i] == viewName) {
            m_currentViewIdx = static_cast<int>(i);
            return;
        }
    }
}

inline std::string GUI::getCurrentView() const {
    if (m_currentViewIdx >= 0 && m_currentViewIdx < static_cast<int>(m_viewNames.size())) {
        return m_viewNames[m_currentViewIdx];
    }
    return "None";
}

inline bool GUI::wantsCaptureMouse() const {
    return ImGui::GetIO().WantCaptureMouse;
}

inline bool GUI::wantsCaptureKeyboard() const {
    return ImGui::GetIO().WantCaptureKeyboard;
}

inline void GUI::renderUI() {
    // Process global keyboard shortcuts
    processGlobalShortcuts();

    // Setup main dockspace
    setupDockspace();

    // Render menu bar
    renderMenuBar();

    // Render stats panel if enabled
    if (m_showStats) {
        renderStatsPanel();
    }

    // Render views panel if multiple views
    renderViewsPanel();

    // Render editor panel if enabled
    if (m_showEditor) {
        renderEditorPanel();
    }

    // Render animation panel if enabled
    if (m_showAnimation) {
        renderAnimationPanel();
    }

    // Render render tree panel if enabled
    if (m_showRenderTree) {
        renderRenderTreePanel();
    }

    // Render validation panel if showing validation results
    if (m_stats.showValidation) {
        renderValidationPanel();
    }

    // Render dialogs
    renderAboutDialog();
    renderControlsDialog();
    renderFileDialog();

    // Render compilation progress overlay if compiling
    renderCompilationProgress();

    // Render export progress overlay if exporting
    renderExportProgress();
}

inline void GUI::setupDockspace() {
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(viewport->WorkSize);
    ImGui::SetNextWindowViewport(viewport->ID);

    ImGuiWindowFlags windowFlags = ImGuiWindowFlags_MenuBar | ImGuiWindowFlags_NoDocking |
        ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
        ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus |
        ImGuiWindowFlags_NoBackground;

    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));

    ImGui::Begin("DockSpaceWindow", nullptr, windowFlags);
    ImGui::PopStyleVar(3);

    // Create dockspace
    ImGuiID dockspaceID = ImGui::GetID("MainDockSpace");
    ImGui::DockSpace(dockspaceID);

    // Set up initial dock layout (only once)
    if (!m_dockLayoutInitialized) {
        m_dockLayoutInitialized = true;

        // Clear existing layout and rebuild
        ImGui::DockBuilderRemoveNode(dockspaceID);
        ImGui::DockBuilderAddNode(dockspaceID, ImGuiDockNodeFlags_DockSpace);
        ImGui::DockBuilderSetNodeSize(dockspaceID, viewport->WorkSize);

        // Split: left for editor, right for viewport
        ImGuiID leftDock, rightDock;
        ImGui::DockBuilderSplitNode(dockspaceID, ImGuiDir_Left, 0.35f, &leftDock, &rightDock);

        // Dock editor on left, viewport on right
        ImGui::DockBuilderDockWindow("Code Editor", leftDock);
        ImGui::DockBuilderDockWindow("3D View###viewport_1", rightDock);

        ImGui::DockBuilderFinish(dockspaceID);
    }

    ImGui::End();
}

inline void GUI::renderMenuBar() {
    if (ImGui::BeginMainMenuBar()) {
        if (ImGui::BeginMenu("File")) {
            if (ImGui::MenuItem("New", "Ctrl+N")) {
                m_editor.newFile();
            }
            if (ImGui::MenuItem("Open...", "Ctrl+O")) {
                m_fileDialogMode = FileDialogMode::Open;
            }
            if (ImGui::MenuItem("Save", "Ctrl+S", false, !m_editor.getFilePath().empty())) {
                m_editor.saveFile();
            }
            if (ImGui::MenuItem("Save As...", "Ctrl+Shift+S")) {
                m_fileDialogMode = FileDialogMode::SaveAs;
            }
            ImGui::Separator();

            // Export submenu
            if (ImGui::BeginMenu("Export")) {
                // 3MF exports (recommended - guaranteed manifold)
                if (ImGui::MenuItem("Export 3MF...")) {
                    m_fileDialogMode = FileDialogMode::Export3MF;
                }
                if (ImGui::MenuItem("Export All Parts to 3MF...")) {
                    m_fileDialogMode = FileDialogMode::ExportParts3MF;
                }
                ImGui::Separator();
                // STL exports (legacy)
                if (ImGui::MenuItem("Export STL (Binary)...")) {
                    m_fileDialogMode = FileDialogMode::ExportSTL;
                }
                if (ImGui::MenuItem("Export STL (ASCII)...")) {
                    m_fileDialogMode = FileDialogMode::ExportSTLASCII;
                }
                if (ImGui::MenuItem("Export Parts to Folder (STL)...")) {
                    m_fileDialogMode = FileDialogMode::ExportPartsFolder;
                }
                ImGui::EndMenu();
            }

            ImGui::Separator();
            if (ImGui::MenuItem("Exit", "Alt+F4")) {
                if (m_exitCallback) {
                    m_exitCallback();
                } else if (m_window) {
                    glfwSetWindowShouldClose(m_window, GLFW_TRUE);
                }
            }
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Edit")) {
            if (ImGui::MenuItem("Undo", "Ctrl+Z", false, m_editor.canUndo())) {
                m_editor.undo();
            }
            if (ImGui::MenuItem("Redo", "Ctrl+Y", false, m_editor.canRedo())) {
                m_editor.redo();
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Cut", "Ctrl+X", false, m_editor.hasSelection())) {
                m_editor.cut();
            }
            if (ImGui::MenuItem("Copy", "Ctrl+C", false, m_editor.hasSelection())) {
                m_editor.copy();
            }
            if (ImGui::MenuItem("Paste", "Ctrl+V")) {
                m_editor.paste();
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Select All", "Ctrl+A")) {
                m_editor.selectAll();
            }
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("View")) {
            // Editor toggle
            if (ImGui::MenuItem("Show Editor", "Ctrl+E", m_showEditor)) {
                m_showEditor = !m_showEditor;
            }

            // Statistics toggle
            if (ImGui::MenuItem("Show Statistics", "", m_showStats)) {
                m_showStats = !m_showStats;
            }

            // Animation panel toggle
            if (ImGui::MenuItem("Show Animation", "", m_showAnimation)) {
                m_showAnimation = !m_showAnimation;
            }

            // Render tree panel toggle
            if (ImGui::MenuItem("Show Render Tree", "", m_showRenderTree)) {
                m_showRenderTree = !m_showRenderTree;
            }

            ImGui::Separator();

            // Mesh validation
            if (ImGui::MenuItem("Validate Mesh...")) {
                if (m_validateMeshCallback) {
                    m_validateMeshCallback();
                }
            }

            ImGui::Separator();

            // New viewport menu item
            if (ImGui::MenuItem("New Viewport")) {
                m_requestNewViewport = true;
            }

            // View switching if multiple views
            if (m_viewNames.size() > 1) {
                ImGui::Separator();
                ImGui::Text("Switch View:");
                for (size_t i = 0; i < m_viewNames.size(); ++i) {
                    bool selected = (static_cast<int>(i) == m_currentViewIdx);
                    if (ImGui::MenuItem(m_viewNames[i].c_str(), "", selected)) {
                        setViewByIndex(static_cast<int>(i));
                    }
                }
            }

            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Help")) {
            if (ImGui::MenuItem("Controls")) {
                m_showControlsDialog = true;
            }
            if (ImGui::MenuItem("About")) {
                m_showAboutDialog = true;
            }
            ImGui::EndMenu();
        }

        ImGui::EndMainMenuBar();
    }
}

inline void GUI::processGlobalShortcuts() {
    ImGuiIO& io = ImGui::GetIO();

    // Skip shortcuts when ImGui is capturing keyboard for text input
    // (except the editor handles its own shortcuts internally)
    if (io.WantTextInput) {
        return;
    }

    bool ctrl = io.KeyCtrl;
    bool shift = io.KeyShift;

    // Ctrl+N - New file
    if (ctrl && !shift && ImGui::IsKeyPressed(ImGuiKey_N, false)) {
        m_editor.newFile();
    }

    // Ctrl+O - Open file
    if (ctrl && !shift && ImGui::IsKeyPressed(ImGuiKey_O, false)) {
        m_fileDialogMode = FileDialogMode::Open;
    }

    // Ctrl+S - Save file
    if (ctrl && !shift && ImGui::IsKeyPressed(ImGuiKey_S, false)) {
        if (!m_editor.getFilePath().empty()) {
            m_editor.saveFile();
        } else {
            // No file path yet, trigger Save As
            m_fileDialogMode = FileDialogMode::SaveAs;
        }
    }

    // Ctrl+Shift+S - Save As
    if (ctrl && shift && ImGui::IsKeyPressed(ImGuiKey_S, false)) {
        m_fileDialogMode = FileDialogMode::SaveAs;
    }

    // Ctrl+E - Toggle editor visibility
    if (ctrl && !shift && ImGui::IsKeyPressed(ImGuiKey_E, false)) {
        m_showEditor = !m_showEditor;
    }
}

inline void GUI::renderStatsPanel() {
    ImGui::SetNextWindowPos(ImVec2(10, 30), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(300, 150), ImGuiCond_FirstUseEver);

    if (ImGui::Begin("Statistics", nullptr, ImGuiWindowFlags_NoCollapse)) {
        ImGui::Text("FPS: %.1f", m_stats.fps);
        ImGui::Separator();
        ImGui::Text("Triangles: %d", m_stats.triangleCount);
        ImGui::Text("Vertices: %d", m_stats.vertexCount);
        ImGui::Separator();
        ImGui::Text("Camera Position:");
        ImGui::Text("  X: %.2f", m_stats.cameraPos[0]);
        ImGui::Text("  Y: %.2f", m_stats.cameraPos[1]);
        ImGui::Text("  Z: %.2f", m_stats.cameraPos[2]);
    }
    ImGui::End();
}

inline void GUI::renderViewsPanel() {
    // Only show if we have multiple views
    if (m_viewNames.size() <= 1) {
        return;
    }

    ImGui::SetNextWindowPos(ImVec2(10, 190), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(300, 200), ImGuiCond_FirstUseEver);

    if (ImGui::Begin("Views", nullptr, ImGuiWindowFlags_NoCollapse)) {
        ImGui::Text("Available Views:");
        ImGui::Separator();

        for (size_t i = 0; i < m_viewNames.size(); ++i) {
            bool selected = (static_cast<int>(i) == m_currentViewIdx);
            if (ImGui::Selectable(m_viewNames[i].c_str(), selected)) {
                setViewByIndex(static_cast<int>(i));
            }
        }
    }
    ImGui::End();
}

inline void GUI::renderEditorPanel() {
    ImGui::SetNextWindowSize(ImVec2(500, 600), ImGuiCond_FirstUseEver);

    if (ImGui::Begin("Code Editor", &m_showEditor)) {
        // Toolbar
        {
            if (ImGui::Button("Run (F5)")) {
                if (m_recompileCallback) {
                    m_recompileCallback(m_editor.getText());
                }
            }
            if (m_editor.isModified()) {
                ImGui::SameLine();
                ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.0f, 1.0f), "[Modified]");
            }
        }

        // Editor content - fill remaining space
        ImVec2 contentSize = ImGui::GetContentRegionAvail();
        m_editor.render("##LuaEditor", contentSize);

        // Status bar
        auto [line, col] = m_editor.getCursorPosition();
        ImGui::Text("Ln %d, Col %d | %d lines", line, col, m_editor.getLineCount());

        // Detect cursor line changes and notify callback
        if (line != m_lastEditorLine) {
            m_lastEditorLine = line;
            if (m_editorLineChangeCallback) {
                m_editorLineChangeCallback(line);
            }
        }
    }
    ImGui::End();
}

inline void GUI::renderAnimationPanel() {
    ImGui::SetNextWindowSize(ImVec2(400, 250), ImGuiCond_FirstUseEver);

    if (ImGui::Begin("Animation", &m_showAnimation)) {
        if (!m_viewportManager) {
            ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.0f, 1.0f), "ViewportManager not set");
            ImGui::End();
            return;
        }

        // Collect animated viewports and check if they all share the same timeline
        auto viewports = m_viewportManager->getAllViewports();
        std::vector<Viewport*> animatedViewports;
        std::string sharedTimelineID;
        bool allSameTimeline = true;
        bool anyPlaying = false;
        double duration = 0.0;
        double currentTime = 0.0;

        for (auto* vp : viewports) {
            const auto& anim = vp->getAnimation();
            if (anim.enabled && !anim.isStatic) {
                animatedViewports.push_back(vp);
                if (anim.playing) anyPlaying = true;

                if (sharedTimelineID.empty()) {
                    sharedTimelineID = anim.timelineID;
                    duration = anim.duration;
                    currentTime = anim.currentTime;
                } else if (sharedTimelineID != anim.timelineID) {
                    allSameTimeline = false;
                }
            }
        }

        if (animatedViewports.empty()) {
            ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.0f, 1.0f), "No animated viewports");
            ImGui::TextWrapped("Create a timeline in your .paracad script and ensure viewports have animation enabled.");
            ImGui::End();
            return;
        }

        if (!allSameTimeline) {
            ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.0f, 1.0f), "Viewports have different timelines");
            ImGui::TextWrapped("Use per-viewport controls in each viewport's toolbar.");
            ImGui::Separator();
            ImGui::Text("Animated viewports: %zu", animatedViewports.size());
            ImGui::End();
            return;
        }

        // Sync controls - all viewports share the same timeline
        ImGui::Text("Sync All Viewports (%zu)", animatedViewports.size());
        ImGui::Separator();

        // Transport controls
        {
            if (anyPlaying) {
                if (ImGui::Button("Pause All")) {
                    for (auto* vp : animatedViewports) {
                        vp->pause();
                    }
                }
            } else {
                if (ImGui::Button("Play All")) {
                    for (auto* vp : animatedViewports) {
                        vp->play();
                    }
                }
            }
            ImGui::SameLine();
            if (ImGui::Button("Stop All")) {
                for (auto* vp : animatedViewports) {
                    vp->stop();
                }
            }
        }

        // Timeline scrubber (syncs all viewports to same time)
        {
            if (duration > 0) {
                float progress = static_cast<float>(currentTime / duration);
                ImGui::Text("Time: %.2f / %.2f s", currentTime, duration);

                ImGui::SetNextItemWidth(-1);
                if (ImGui::SliderFloat("##timeline_sync", &progress, 0.0f, 1.0f, "")) {
                    double newTime = progress * duration;
                    for (auto* vp : animatedViewports) {
                        vp->setAnimationTime(newTime);
                    }
                }
            }
        }

        // Show animation state from first animated viewport
        if (!animatedViewports.empty()) {
            ImGui::Separator();
            ImGui::Text("Current Time: %.3f s", animatedViewports[0]->getAnimation().currentTime);

            // Show loop status
            const auto& firstAnim = animatedViewports[0]->getAnimation();
            if (firstAnim.loop) {
                ImGui::TextDisabled("(looping)");
            }
        }
    }
    ImGui::End();
}

inline void GUI::renderRenderTreePanel() {
    ImGui::SetNextWindowSize(ImVec2(300, 400), ImGuiCond_FirstUseEver);

    if (ImGui::Begin("Render Tree", &m_showRenderTree)) {
        if (m_renderTreeState.rootNodes.empty()) {
            ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.0f, 1.0f), "No parts in scene");
            ImGui::TextWrapped("Compile a .paracad script to see the CSG tree structure.");
        } else {
            // Recursive function to render tree nodes
            std::function<void(RenderTreeNode*)> renderNode = [&](RenderTreeNode* node) {
                if (!node) return;

                // Determine node flags
                ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick;

                // Leaf nodes (primitives with no children)
                if (node->children.empty()) {
                    flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
                }

                // Selected node
                if (node->id == m_renderTreeState.selectedNodeId) {
                    flags |= ImGuiTreeNodeFlags_Selected;
                }

                // Default open for part nodes
                if (node->type == RenderTreeNodeType::Part) {
                    flags |= ImGuiTreeNodeFlags_DefaultOpen;
                }

                // Add icon prefix based on type
                std::string label;
                switch (node->type) {
                    case RenderTreeNodeType::Part:
                        label = "[P] " + node->displayName;
                        break;
                    case RenderTreeNodeType::Operation:
                        label = "[O] " + node->displayName;
                        break;
                    case RenderTreeNodeType::Primitive:
                        label = "[#] " + node->displayName;
                        break;
                }

                bool nodeOpen = ImGui::TreeNodeEx(node->id.c_str(), flags, "%s", label.c_str());

                // Show tooltip with source location on hover
                if (ImGui::IsItemHovered()) {
                    std::string sourceInfo = formatSourceLocation(node);
                    if (!sourceInfo.empty()) {
                        ImGui::SetTooltip("%s", sourceInfo.c_str());
                    }
                }

                // Handle selection
                if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen()) {
                    std::string previousSelection = m_renderTreeState.selectedNodeId;
                    if (m_renderTreeState.selectedNodeId == node->id) {
                        // Deselect if clicking same node
                        m_renderTreeState.selectedNodeId.clear();
                    } else {
                        m_renderTreeState.selectedNodeId = node->id;
                    }

                    // Notify callback if selection changed
                    if (m_renderTreeSelectionCallback && previousSelection != m_renderTreeState.selectedNodeId) {
                        m_renderTreeSelectionCallback(m_renderTreeState.selectedNodeId);
                    }
                }

                // Render children if node is open (and not a leaf)
                if (nodeOpen && !node->children.empty()) {
                    for (auto& child : node->children) {
                        renderNode(child.get());
                    }
                    ImGui::TreePop();
                }
            };

            // Render all root nodes
            for (auto& root : m_renderTreeState.rootNodes) {
                renderNode(root.get());
            }
        }
    }
    ImGui::End();
}

inline void GUI::renderValidationPanel() {
    ImGui::SetNextWindowSize(ImVec2(400, 300), ImGuiCond_FirstUseEver);

    bool showPanel = m_stats.showValidation;
    if (ImGui::Begin("Mesh Validation", &showPanel)) {
        // Summary
        bool isValid = m_stats.validationBoundaryEdges == 0 && m_stats.validationNonManifoldEdges == 0;

        if (isValid) {
            ImGui::TextColored(ImVec4(0.2f, 0.9f, 0.2f, 1.0f), "Mesh is valid (manifold)");
        } else {
            ImGui::TextColored(ImVec4(1.0f, 0.3f, 0.3f, 1.0f), "Mesh has issues!");
        }

        ImGui::Separator();

        // Edge statistics (totals)
        ImGui::Text("Total edges: %zu", m_stats.validationTotalEdges);

        // Boundary edges (holes)
        if (m_stats.validationBoundaryEdges > 0) {
            ImGui::TextColored(ImVec4(1.0f, 1.0f, 0.0f, 1.0f),
                "Boundary edges (holes): %zu", m_stats.validationBoundaryEdges);
            ImGui::SameLine();
            ImGui::TextDisabled("(yellow lines)");
        } else {
            ImGui::TextColored(ImVec4(0.5f, 0.5f, 0.5f, 1.0f), "Boundary edges: 0");
        }

        // Non-manifold edges
        if (m_stats.validationNonManifoldEdges > 0) {
            ImGui::TextColored(ImVec4(1.0f, 0.0f, 0.0f, 1.0f),
                "Non-manifold edges: %zu", m_stats.validationNonManifoldEdges);
            ImGui::SameLine();
            ImGui::TextDisabled("(red lines)");
        } else {
            ImGui::TextColored(ImVec4(0.5f, 0.5f, 0.5f, 1.0f), "Non-manifold edges: 0");
        }

        // Per-part breakdown
        if (!m_stats.perPartValidation.empty()) {
            ImGui::Separator();
            ImGui::Text("Per-Part Breakdown:");

            // Table of parts
            if (ImGui::BeginTable("PartValidation", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
                ImGui::TableSetupColumn("Part", ImGuiTableColumnFlags_WidthStretch);
                ImGui::TableSetupColumn("Edges", ImGuiTableColumnFlags_WidthFixed, 60.0f);
                ImGui::TableSetupColumn("Boundary", ImGuiTableColumnFlags_WidthFixed, 70.0f);
                ImGui::TableSetupColumn("Non-Manifold", ImGuiTableColumnFlags_WidthFixed, 90.0f);
                ImGui::TableHeadersRow();

                for (const auto& part : m_stats.perPartValidation) {
                    ImGui::TableNextRow();

                    // Part name
                    ImGui::TableNextColumn();
                    bool hasIssues = part.boundaryEdges > 0 || part.nonManifoldEdges > 0;
                    if (hasIssues) {
                        ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.3f, 1.0f), "%s", part.partName.c_str());
                    } else {
                        ImGui::TextColored(ImVec4(0.5f, 0.8f, 0.5f, 1.0f), "%s", part.partName.c_str());
                    }

                    // Total edges
                    ImGui::TableNextColumn();
                    ImGui::Text("%zu", part.totalEdges);

                    // Boundary edges
                    ImGui::TableNextColumn();
                    if (part.boundaryEdges > 0) {
                        ImGui::TextColored(ImVec4(1.0f, 1.0f, 0.0f, 1.0f), "%zu", part.boundaryEdges);
                    } else {
                        ImGui::TextDisabled("0");
                    }

                    // Non-manifold edges
                    ImGui::TableNextColumn();
                    if (part.nonManifoldEdges > 0) {
                        ImGui::TextColored(ImVec4(1.0f, 0.0f, 0.0f, 1.0f), "%zu", part.nonManifoldEdges);
                    } else {
                        ImGui::TextDisabled("0");
                    }
                }

                ImGui::EndTable();
            }
        }

        ImGui::Separator();

        // Clear button
        if (ImGui::Button("Clear Validation")) {
            if (m_clearValidationCallback) {
                m_clearValidationCallback();
            }
            m_stats.showValidation = false;
        }

        ImGui::SameLine();

        // Re-validate button
        if (ImGui::Button("Re-validate")) {
            if (m_validateMeshCallback) {
                m_validateMeshCallback();
            }
        }
    }
    ImGui::End();

    // Handle window close
    if (!showPanel) {
        if (m_clearValidationCallback) {
            m_clearValidationCallback();
        }
        m_stats.showValidation = false;
    }
}

inline void GUI::renderAboutDialog() {
    if (!m_showAboutDialog) return;

    ImGui::OpenPopup("About ParaCAD");

    ImVec2 center = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));

    if (ImGui::BeginPopupModal("About ParaCAD", &m_showAboutDialog,
            ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove)) {
        ImGui::Text("ParaCAD - Parametric CAD Tool");
        ImGui::Separator();
        ImGui::Text("A parametric CAD tool for designing 3D-printable parts.");
        ImGui::Text("Uses CSG (Constructive Solid Geometry) with BSP trees.");
        ImGui::Separator();
        ImGui::Text("C++ Port using Dear ImGui");

        if (ImGui::Button("OK", ImVec2(120, 0))) {
            m_showAboutDialog = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

inline void GUI::renderControlsDialog() {
    if (!m_showControlsDialog) return;

    ImGui::OpenPopup("Controls");

    ImVec2 center = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));

    if (ImGui::BeginPopupModal("Controls", &m_showControlsDialog,
            ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove)) {
        ImGui::Text("Camera Controls:");
        ImGui::Separator();
        ImGui::BulletText("Left Mouse: Orbit camera");
        ImGui::BulletText("Right Mouse: Pan camera");
        ImGui::BulletText("Scroll Wheel: Zoom in/out");
        ImGui::BulletText("WASD: Move camera");
        ImGui::BulletText("Q/E: Move up/down");
        ImGui::Separator();
        ImGui::Text("Keyboard Shortcuts:");
        ImGui::BulletText("Ctrl+O: Open file");
        ImGui::BulletText("[/]: Previous/Next view");

        if (ImGui::Button("OK", ImVec2(120, 0))) {
            m_showControlsDialog = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

inline void GUI::renderFileDialog() {
    if (m_fileDialogMode == FileDialogMode::None) return;

    // NFD dialogs are synchronous - they block until user confirms/cancels
    // We handle each mode type differently
    nfdchar_t* outPath = nullptr;
    nfdresult_t result = NFD_CANCEL;

    switch (m_fileDialogMode) {
        case FileDialogMode::Open: {
            nfdfilteritem_t filterItem[1] = { { "ParaCAD Files", "paracad" } };
            result = NFD_OpenDialog(&outPath, filterItem, 1, nullptr);
            if (result == NFD_OKAY && outPath) {
                if (m_fileLoadCallback) {
                    m_fileLoadCallback(outPath);
                }
                NFD_FreePath(outPath);
            }
            break;
        }
        case FileDialogMode::SaveAs: {
            nfdfilteritem_t filterItem[1] = { { "ParaCAD Files", "paracad" } };
            result = NFD_SaveDialog(&outPath, filterItem, 1, nullptr, "untitled.paracad");
            if (result == NFD_OKAY && outPath) {
                m_editor.saveFileAs(outPath);
                NFD_FreePath(outPath);
            }
            break;
        }
        case FileDialogMode::ExportSTL: {
            nfdfilteritem_t filterItem[1] = { { "STL Files", "stl" } };
            result = NFD_SaveDialog(&outPath, filterItem, 1, nullptr, "export.stl");
            if (result == NFD_OKAY && outPath) {
                if (m_exportSTLCallback) {
                    m_exportSTLCallback(outPath);
                }
                NFD_FreePath(outPath);
            }
            break;
        }
        case FileDialogMode::ExportSTLASCII: {
            nfdfilteritem_t filterItem[1] = { { "STL Files", "stl" } };
            result = NFD_SaveDialog(&outPath, filterItem, 1, nullptr, "export.stl");
            if (result == NFD_OKAY && outPath) {
                if (m_exportSTLASCIICallback) {
                    m_exportSTLASCIICallback(outPath);
                }
                NFD_FreePath(outPath);
            }
            break;
        }
        case FileDialogMode::Export3MF: {
            nfdfilteritem_t filterItem[1] = { { "3MF Files", "3mf" } };
            result = NFD_SaveDialog(&outPath, filterItem, 1, nullptr, "export.3mf");
            if (result == NFD_OKAY && outPath) {
                if (m_export3MFCallback) {
                    m_export3MFCallback(outPath);
                }
                NFD_FreePath(outPath);
            }
            break;
        }
        case FileDialogMode::ExportParts3MF: {
            nfdfilteritem_t filterItem[1] = { { "3MF Files", "3mf" } };
            result = NFD_SaveDialog(&outPath, filterItem, 1, nullptr, "parts.3mf");
            if (result == NFD_OKAY && outPath) {
                if (m_exportParts3MFCallback) {
                    m_exportParts3MFCallback(outPath);
                }
                NFD_FreePath(outPath);
            }
            break;
        }
        case FileDialogMode::ExportPartsFolder: {
            result = NFD_PickFolder(&outPath, nullptr);
            if (result == NFD_OKAY && outPath) {
                if (m_exportPartsFolderCallback) {
                    m_exportPartsFolderCallback(outPath);
                }
                NFD_FreePath(outPath);
            }
            break;
        }
        default:
            break;
    }

    // Reset mode after dialog closes (whether OK or Cancel)
    m_fileDialogMode = FileDialogMode::None;
}

inline void GUI::renderCompilationProgress() {
    if (!m_stats.isCompiling) return;

    // Position the overlay at the bottom center of the main viewport
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImVec2 windowSize(300, 80);
    ImVec2 windowPos(
        viewport->WorkPos.x + (viewport->WorkSize.x - windowSize.x) * 0.5f,
        viewport->WorkPos.y + viewport->WorkSize.y - windowSize.y - 20
    );

    ImGui::SetNextWindowPos(windowPos);
    ImGui::SetNextWindowSize(windowSize);
    ImGui::SetNextWindowBgAlpha(0.9f);

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                             ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar |
                             ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings;

    if (ImGui::Begin("##CompilationProgress", nullptr, flags)) {
        // Status text
        ImGui::TextUnformatted(m_stats.compilationStatus.c_str());

        // Progress bar
        ImGui::ProgressBar(m_stats.compilationProgress, ImVec2(-1, 0));

        // Cancel button
        ImGui::Spacing();
        float buttonWidth = 80;
        ImGui::SetCursorPosX((windowSize.x - buttonWidth) * 0.5f);
        if (ImGui::Button("Cancel", ImVec2(buttonWidth, 0))) {
            if (m_cancelCompilationCallback) {
                m_cancelCompilationCallback();
            }
        }
    }
    ImGui::End();
}

inline void GUI::renderExportProgress() {
    if (!m_stats.isExporting) return;

    // Position the overlay at the bottom center of the main viewport
    // Offset slightly higher if compilation progress is also showing
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImVec2 windowSize(300, 80);
    float yOffset = m_stats.isCompiling ? 110.0f : 20.0f;  // Stack above compilation progress
    ImVec2 windowPos(
        viewport->WorkPos.x + (viewport->WorkSize.x - windowSize.x) * 0.5f,
        viewport->WorkPos.y + viewport->WorkSize.y - windowSize.y - yOffset
    );

    ImGui::SetNextWindowPos(windowPos);
    ImGui::SetNextWindowSize(windowSize);
    ImGui::SetNextWindowBgAlpha(0.9f);

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                             ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar |
                             ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings;

    if (ImGui::Begin("##ExportProgress", nullptr, flags)) {
        // Status text
        ImGui::TextUnformatted(m_stats.exportStatus.c_str());

        // Progress bar
        ImGui::ProgressBar(m_stats.exportProgress, ImVec2(-1, 0));

        // Cancel button
        ImGui::Spacing();
        float buttonWidth = 80;
        ImGui::SetCursorPosX((windowSize.x - buttonWidth) * 0.5f);
        if (ImGui::Button("Cancel", ImVec2(buttonWidth, 0))) {
            if (m_cancelExportCallback) {
                m_cancelExportCallback();
            }
        }
    }
    ImGui::End();
}

inline void GUI::renderViewport(Viewport* viewport, const render::InputState* inputProvider,
                                const std::vector<std::string>& availableScenes) {
    if (!viewport) return;

    // Window title with hidden ID
    std::string windowTitle = viewport->getTitle() + "###" + viewport->getID();

    // Set initial size
    ImGui::SetNextWindowSize(ImVec2(static_cast<float>(viewport->getWidth()),
                                     static_cast<float>(viewport->getHeight())),
                             ImGuiCond_FirstUseEver);

    // Minimum size constraints
    ImGui::SetNextWindowSizeConstraints(ImVec2(350, 200), ImVec2(16384, 16384));

    bool open = true;
    if (ImGui::Begin(windowTitle.c_str(), &open, ImGuiWindowFlags_NoScrollbar)) {
        // Toolbar
        {
            // Scene selector combo
            const std::string& currentSceneID = viewport->getSceneID();
            if (ImGui::BeginCombo(("##view_select_" + viewport->getID()).c_str(),
                                  currentSceneID.c_str(), ImGuiComboFlags_WidthFitPreview)) {
                for (const auto& sceneID : availableScenes) {
                    bool isSelected = (sceneID == currentSceneID);
                    if (ImGui::Selectable(sceneID.c_str(), isSelected)) {
                        viewport->setSceneID(sceneID);
                    }
                    if (isSelected) {
                        ImGui::SetItemDefaultFocus();
                    }
                }
                ImGui::EndCombo();
            }

            ImGui::SameLine();

            // Grid toggle
            bool showGrid = viewport->getShowGrid();
            if (showGrid) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.2f, 0.5f, 0.2f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.25f, 0.6f, 0.25f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.15f, 0.4f, 0.15f, 1.0f));
            }
            if (ImGui::Button(("Grid##" + viewport->getID()).c_str())) {
                viewport->setShowGrid(!showGrid);
            }
            if (showGrid) {
                ImGui::PopStyleColor(3);
            }

            ImGui::SameLine();

            // Wireframe toggle
            bool wireframe = viewport->getWireframe();
            if (wireframe) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.5f, 0.3f, 0.2f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.6f, 0.35f, 0.25f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.4f, 0.25f, 0.15f, 1.0f));
            }
            if (ImGui::Button(("Wire##" + viewport->getID()).c_str())) {
                viewport->setWireframe(!wireframe);
            }
            if (wireframe) {
                ImGui::PopStyleColor(3);
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("Toggle wireframe mode");
            }

            // Animation controls (only show if viewport has animation enabled)
            const auto& anim = viewport->getAnimation();
            if (anim.enabled && !anim.isStatic) {
                ImGui::SameLine();
                ImGui::SeparatorEx(ImGuiSeparatorFlags_Vertical);
                ImGui::SameLine();

                // Play/Pause button
                if (anim.playing) {
                    if (ImGui::Button(("||##pause_" + viewport->getID()).c_str())) {
                        viewport->pause();
                    }
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("Pause");
                    }
                } else {
                    if (ImGui::Button((">##play_" + viewport->getID()).c_str())) {
                        viewport->play();
                    }
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("Play");
                    }
                }

                ImGui::SameLine();

                // Stop button
                if (ImGui::Button(("[]##stop_" + viewport->getID()).c_str())) {
                    viewport->stop();
                }
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("Stop (reset to start)");
                }

                ImGui::SameLine();

                // Timeline scrubber
                float progress = static_cast<float>(viewport->getAnimationProgress());
                ImGui::SetNextItemWidth(120);
                if (ImGui::SliderFloat(("##timeline_" + viewport->getID()).c_str(), &progress, 0.0f, 1.0f, "%.2f")) {
                    viewport->setAnimationTime(progress * anim.duration);
                }
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("Time: %.2fs / %.2fs", anim.currentTime, anim.duration);
                }
            }
        }

        // Push zero padding for 3D content
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));

        // Get available space and resize viewport if needed
        ImVec2 availSize = ImGui::GetContentRegionAvail();
        if (availSize.x > 0 && availSize.y > 0) {
            int newWidth = static_cast<int>(availSize.x);
            int newHeight = static_cast<int>(availSize.y);
            if (newWidth != viewport->getWidth() || newHeight != viewport->getHeight()) {
                viewport->resize(newWidth, newHeight);
            }
        }

        // Get texture from framebuffer
        GLuint textureID = viewport->getFramebuffer().getDisplayTexture();

        // Display size (use display texture size during resize)
        int displayWidth, displayHeight;
        viewport->getFramebuffer().getDisplaySize(displayWidth, displayHeight);
        ImVec2 displaySize(static_cast<float>(displayWidth), static_cast<float>(displayHeight));

        // Remember cursor position for overlay
        ImVec2 cursorPos = ImGui::GetCursorPos();

        // Display texture with flipped UV (OpenGL convention)
        // Cast GLuint to ImTextureID
        ImTextureID texID = (ImTextureID)(uintptr_t)textureID;
        ImGui::Image(texID, displaySize, ImVec2(0, 1), ImVec2(1, 0));

        // Overlay invisible button for mouse input capture
        ImGui::SetCursorPos(cursorPos);
        ImGui::InvisibleButton(("##viewport_interact_" + viewport->getID()).c_str(), availSize);

        bool imageHovered = ImGui::IsItemHovered();

        // Track hovered viewport (for scroll wheel to work on hover)
        if (imageHovered) {
            m_hoveredViewportID = viewport->getID();
        }

        // Handle camera interaction (for mouse drag operations)
        if (imageHovered && (ImGui::IsMouseClicked(ImGuiMouseButton_Left) ||
                              ImGui::IsMouseClicked(ImGuiMouseButton_Right))) {
            m_interactingViewportID = viewport->getID();
            m_interactionJustStarted = true;  // Signal to reset mouse tracking
            // Hide cursor during drag interaction
            if (m_window) {
                glfwSetInputMode(m_window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
            }
        }

        // Stop interaction when mouse released
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left) &&
            !ImGui::IsMouseDown(ImGuiMouseButton_Right) &&
            m_interactingViewportID == viewport->getID()) {
            m_interactingViewportID.clear();
            if (m_window) {
                glfwSetInputMode(m_window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
            }
        }

        // Update camera if this viewport is hovered OR interacting
        // Hovered: allows scroll wheel zoom
        // Interacting: allows drag orbit/pan + scroll + keyboard
        if (inputProvider &&
            (m_interactingViewportID == viewport->getID() ||
             m_hoveredViewportID == viewport->getID())) {

            // Filter input based on ImGui window focus
            paracad::render::InputState filteredInput = *inputProvider;

            // Only allow keyboard input when this viewport window has focus
            // ImGui automatically manages focus when clicking on windows
            bool viewportHasFocus = ImGui::IsWindowFocused();
            if (!viewportHasFocus) {
                // Viewport doesn't have focus - block keyboard
                filteredInput.keyW = false;
                filteredInput.keyA = false;
                filteredInput.keyS = false;
                filteredInput.keyD = false;
                filteredInput.keyQ = false;
                filteredInput.keyE = false;
                filteredInput.keyR = false;
                filteredInput.keyShift = false;
            }

            // Mouse/scroll input is already filtered by hover/interaction tracking
            // (we only reach this code if hovering or interacting with THIS viewport)

            float deltaTime = ImGui::GetIO().DeltaTime;
            viewport->update(filteredInput, deltaTime);
        }

        ImGui::PopStyleVar();
    }
    ImGui::End();

    // Handle window close
    if (!open) {
        m_viewportsToDelete.push_back(viewport->getID());
    }
}

inline void GUI::nextView() {
    if (m_viewNames.empty()) return;
    m_currentViewIdx = (m_currentViewIdx + 1) % static_cast<int>(m_viewNames.size());
    if (m_eventPublisher) {
        m_eventPublisher->publishViewChanged(m_viewNames[m_currentViewIdx]);
    }
}

inline void GUI::prevView() {
    if (m_viewNames.empty()) return;
    m_currentViewIdx--;
    if (m_currentViewIdx < 0) {
        m_currentViewIdx = static_cast<int>(m_viewNames.size()) - 1;
    }
    if (m_eventPublisher) {
        m_eventPublisher->publishViewChanged(m_viewNames[m_currentViewIdx]);
    }
}

inline void GUI::setViewByIndex(int idx) {
    if (idx < 0 || idx >= static_cast<int>(m_viewNames.size())) return;
    if (m_currentViewIdx != idx) {
        m_currentViewIdx = idx;
        if (m_eventPublisher) {
            m_eventPublisher->publishViewChanged(m_viewNames[m_currentViewIdx]);
        }
    }
}

} // namespace paracad::ui

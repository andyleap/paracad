#include <paracad/ui/editor.hpp>
#include <fstream>
#include <sstream>
#include <imgui.h>

namespace paracad::ui {

namespace {

TextEditor::LanguageDefinition createParaCADLuaDefinition() {
    auto langDef = TextEditor::LanguageDefinition::Lua();

    // Helper to add identifier with documentation
    auto addId = [&langDef](const char* name, const char* doc) {
        TextEditor::Identifier id;
        id.mDeclaration = doc;
        langDef.mIdentifiers[name] = id;
    };

    // Primitives
    addId("box",
        "box(width, height, depth) -> CSGNode\n\n"
        "Create a rectangular box centered at origin.\n"
        "  width:  Size along X axis\n"
        "  height: Size along Y axis\n"
        "  depth:  Size along Z axis");

    addId("cube",
        "cube(size) -> CSGNode\n\n"
        "Create a cube centered at origin.\n"
        "  size: Length of each edge");

    addId("sphere",
        "sphere(radius, [stacks], [slices]) -> CSGNode\n\n"
        "Create a sphere centered at origin.\n"
        "  radius: Sphere radius\n"
        "  stacks: Vertical segments (default: 24)\n"
        "  slices: Horizontal segments (default: 24)");

    addId("cylinder",
        "cylinder(radius, height, [slices]) -> CSGNode\n\n"
        "Create a cylinder centered at origin, extending along Z.\n"
        "  radius: Cylinder radius\n"
        "  height: Total height (extends from -height/2 to +height/2)\n"
        "  slices: Number of radial segments (default: 24)");

    addId("cone",
        "cone(bottomRadius, topRadius, height, [slices]) -> CSGNode\n\n"
        "Create a cone/frustum centered at origin, extending along Z.\n"
        "  bottomRadius: Radius at bottom (Z = -height/2)\n"
        "  topRadius:    Radius at top (Z = +height/2), 0 for point\n"
        "  height:       Total height\n"
        "  slices:       Number of radial segments (default: 24)");

    addId("torus",
        "torus(majorRadius, minorRadius, [majorSegs], [minorSegs]) -> CSGNode\n\n"
        "Create a torus centered at origin in XY plane.\n"
        "  majorRadius: Distance from center to tube center\n"
        "  minorRadius: Radius of the tube\n"
        "  majorSegs:   Segments around the ring (default: 24)\n"
        "  minorSegs:   Segments around the tube (default: 24)");

    // CSG operations
    addId("union",
        "union(a, b, ...) -> CSGNode\n\n"
        "Combine multiple shapes into one.\n"
        "Also available as method: a:union(b)");

    addId("subtract",
        "subtract(a, b, ...) -> CSGNode\n\n"
        "Remove subsequent shapes from the first.\n"
        "Also available as method: a:subtract(b)");

    addId("intersect",
        "intersect(a, b, ...) -> CSGNode\n\n"
        "Keep only the overlapping volume.\n"
        "Also available as method: a:intersect(b)");

    addId("inverse",
        "inverse(node) -> CSGNode\n\n"
        "Invert inside/outside of a shape.");

    // Assembly functions
    addId("part",
        "part({...}) -> PartWrapper\n\n"
        "Create a named part with geometry.\n"
        "  geometry:    CSGNode (required)\n"
        "  name:        Part name (optional)\n"
        "  description: Description text (optional)\n"
        "  color:       {r, g, b} with values 0-1 (optional)\n"
        "  material:    Material name for export (optional)");

    addId("assembly",
        "assembly({...}) -> AssemblyWrapper\n\n"
        "Create an assembly of parts.\n\n"
        "Static assembly:\n"
        "  parts:         Array of PartWrappers\n"
        "  subAssemblies: Array of AssemblyWrappers\n"
        "  name:          Assembly name\n\n"
        "Animated assembly:\n"
        "  timeline: TimelineWrapper\n"
        "  function(t): Builder function receiving TimelineState");

    addId("view",
        "view(id, {...})\n\n"
        "Define a named view configuration.\n"
        "  id:           View identifier string\n"
        "  assembly:     AssemblyWrapper to display\n"
        "  name:         Display name\n"
        "  camera:       {position, target, up, fov}\n"
        "  timelineTime: Fixed time for animation\n"
        "  loop:         Loop animation (boolean)\n"
        "  boomerang:    Reverse at end (boolean)");

    addId("timeline",
        "timeline({...}) -> TimelineWrapper\n\n"
        "Create an animation timeline.\n"
        "  name:         Timeline name\n"
        "  duration:     Total duration in seconds\n"
        "  playbackRate: Speed multiplier (default: 1.0)\n"
        "  stages:       Array of stages");

    addId("stage",
        "stage(name, startTime, endTime) -> StageBuilder\n\n"
        "Create a timeline stage (fluent builder).\n"
        "Chain methods:\n"
        "  :interp(from, to)  - Interpolate between values\n"
        "  :easing(type)      - 'linear', 'ease-in', 'ease-out', 'ease-in-out'\n"
        "  :hold(value)       - Hold constant value");

    // Metadata functions
    addId("setMetadata",
        "setMetadata({...})\n\n"
        "Set project metadata.\n"
        "  name:        Project name\n"
        "  description: Project description\n"
        "  version:     Version string\n"
        "  author:      Author name\n"
        "  units:       Unit system (e.g., 'mm')");

    addId("setDefaultView",
        "setDefaultView(viewId)\n\n"
        "Set the default view to display.\n"
        "  viewId: ID of a view defined with view()");

    return langDef;
}

} // anonymous namespace

Editor::Editor() {
    // Set ParaCAD-enhanced Lua language definition
    m_editor.SetLanguageDefinition(createParaCADLuaDefinition());

    // Use dark palette
    m_editor.SetPalette(TextEditor::GetDarkPalette());

    // Configure editor
    m_editor.SetTabSize(2);
    m_editor.SetShowWhitespaces(false);
}

bool Editor::render(const char* title, bool* open) {
    bool changed = false;

    // Build window title with modified indicator
    std::string windowTitle = title;
    if (m_modified) {
        windowTitle += " *";
    }
    if (!m_filePath.empty()) {
        // Extract filename from path
        size_t lastSlash = m_filePath.find_last_of("/\\");
        std::string filename = (lastSlash != std::string::npos)
            ? m_filePath.substr(lastSlash + 1)
            : m_filePath;
        windowTitle = filename + (m_modified ? " *" : "") + " - " + title;
    }

    ImGuiWindowFlags flags = ImGuiWindowFlags_MenuBar;

    if (open) {
        if (!ImGui::Begin(windowTitle.c_str(), open, flags)) {
            ImGui::End();
            return false;
        }
    } else {
        if (!ImGui::Begin(windowTitle.c_str(), nullptr, flags)) {
            ImGui::End();
            return false;
        }
    }

    // Menu bar
    if (ImGui::BeginMenuBar()) {
        if (ImGui::BeginMenu("Edit")) {
            if (ImGui::MenuItem("Undo", "Ctrl+Z", false, canUndo())) {
                undo();
            }
            if (ImGui::MenuItem("Redo", "Ctrl+Y", false, canRedo())) {
                redo();
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Cut", "Ctrl+X", false, hasSelection())) {
                cut();
            }
            if (ImGui::MenuItem("Copy", "Ctrl+C", false, hasSelection())) {
                copy();
            }
            if (ImGui::MenuItem("Paste", "Ctrl+V")) {
                paste();
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Select All", "Ctrl+A")) {
                selectAll();
            }
            ImGui::EndMenu();
        }
        ImGui::EndMenuBar();
    }

    // Render editor
    m_editor.Render("##editor");

    // Check if text changed
    if (m_editor.IsTextChanged()) {
        m_modified = true;
        changed = true;
    }

    // Status bar
    auto cursor = getCursorPosition();
    ImGui::Text("Ln %d, Col %d | %d lines", cursor.first, cursor.second, getLineCount());

    ImGui::End();
    return changed;
}

bool Editor::render(const char* title, const ImVec2& size) {
    // Render editor directly (no window wrapper)
    m_editor.Render(title, size, false);

    // Check if text changed
    if (m_editor.IsTextChanged()) {
        m_modified = true;
        return true;
    }
    return false;
}

void Editor::setText(const std::string& text) {
    m_editor.SetText(text);
    m_modified = false;
}

std::string Editor::getText() const {
    return m_editor.GetText();
}

void Editor::setErrorMarkers(const std::map<int, std::string>& errors) {
    TextEditor::ErrorMarkers markers;
    for (const auto& [line, message] : errors) {
        markers[line] = message;
    }
    m_editor.SetErrorMarkers(markers);
}

void Editor::clearErrorMarkers() {
    m_editor.SetErrorMarkers(TextEditor::ErrorMarkers{});
}

std::optional<std::string> Editor::loadFile(const std::string& path) {
    std::ifstream file(path);
    if (!file) {
        return "Failed to open file: " + path;
    }

    std::stringstream buffer;
    buffer << file.rdbuf();

    m_editor.SetText(buffer.str());
    m_filePath = path;
    m_modified = false;
    clearErrorMarkers();

    return std::nullopt;
}

std::optional<std::string> Editor::saveFile() {
    if (m_filePath.empty()) {
        return "No file path set";
    }
    return saveFileAs(m_filePath);
}

std::optional<std::string> Editor::saveFileAs(const std::string& path) {
    std::ofstream file(path);
    if (!file) {
        return "Failed to save file: " + path;
    }

    file << m_editor.GetText();
    m_filePath = path;
    m_modified = false;

    return std::nullopt;
}

bool Editor::hasContent() const {
    return !m_editor.GetText().empty();
}

void Editor::newFile() {
    m_editor.SetText("");
    m_filePath.clear();
    m_modified = false;
    clearErrorMarkers();
}

std::pair<int, int> Editor::getCursorPosition() const {
    auto coords = m_editor.GetCursorPosition();
    return {coords.mLine + 1, coords.mColumn + 1};
}

int Editor::getLineCount() const {
    return m_editor.GetTotalLines();
}

} // namespace paracad::ui

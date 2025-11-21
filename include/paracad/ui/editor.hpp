#pragma once

#include <string>
#include <optional>
#include <functional>
#include <imgui.h>
#include <TextEditor.h>

namespace paracad::ui {

/// Lua script editor with syntax highlighting and error markers
class Editor {
public:
    Editor();
    ~Editor() = default;

    /// Render the editor as a standalone window
    /// Returns true if the code changed since last frame
    bool render(const char* title, bool* open = nullptr);

    /// Render the editor content only (no window)
    /// Pass size for the editor area
    /// Returns true if the code changed since last frame
    bool render(const char* title, const ImVec2& size);

    /// Set the editor text content
    void setText(const std::string& text);

    /// Get the current editor text content
    std::string getText() const;

    /// Set error markers (line number -> error message)
    /// Line numbers are 1-based
    void setErrorMarkers(const std::map<int, std::string>& errors);

    /// Clear all error markers
    void clearErrorMarkers();

    /// Check if text has been modified since last save
    bool isModified() const { return m_modified; }

    /// Mark as saved (clears modified flag)
    void markSaved() { m_modified = false; }

    /// Get current file path (empty if new file)
    const std::string& getFilePath() const { return m_filePath; }

    /// Set file path
    void setFilePath(const std::string& path) { m_filePath = path; }

    /// Load file from path
    /// Returns true on success, error message on failure
    std::optional<std::string> loadFile(const std::string& path);

    /// Save file to current path
    /// Returns true on success, error message on failure
    std::optional<std::string> saveFile();

    /// Save file to new path
    std::optional<std::string> saveFileAs(const std::string& path);

    /// Check if editor has content
    bool hasContent() const;

    /// New file (clear content)
    void newFile();

    /// Cursor position (line, column) - 1-based
    std::pair<int, int> getCursorPosition() const;

    /// Get total line count
    int getLineCount() const;

    /// Undo/Redo
    bool canUndo() const { return m_editor.CanUndo(); }
    bool canRedo() const { return m_editor.CanRedo(); }
    void undo() { m_editor.Undo(); }
    void redo() { m_editor.Redo(); }

    /// Selection
    bool hasSelection() const { return m_editor.HasSelection(); }
    std::string getSelectedText() const { return m_editor.GetSelectedText(); }
    void selectAll() { m_editor.SelectAll(); }

    /// Get selection line range (1-based, inclusive)
    /// Returns {startLine, endLine}, or {cursorLine, cursorLine} if no selection
    std::pair<int, int> getSelectionLineRange() const {
        auto start = m_editor.GetSelectionStart();
        auto end = m_editor.GetSelectionEnd();
        // If no selection, both will be at cursor position
        // Lines are 0-based in TextEditor, convert to 1-based
        int startLine = start.mLine + 1;
        int endLine = end.mLine + 1;
        // Ensure start <= end
        if (startLine > endLine) {
            std::swap(startLine, endLine);
        }
        return {startLine, endLine};
    }

    /// Jump to a specific line (1-based)
    void goToLine(int line) {
        // Convert to 0-based for TextEditor
        m_editor.SetCursorPosition(TextEditor::Coordinates(line - 1, 0));
    }

    /// Clipboard
    void copy() { m_editor.Copy(); }
    void cut() { m_editor.Cut(); m_modified = true; }
    void paste() { m_editor.Paste(); m_modified = true; }

private:
    TextEditor m_editor;
    std::string m_filePath;
    bool m_modified = false;
};

} // namespace paracad::ui

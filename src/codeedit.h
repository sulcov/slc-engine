// SLC Engine - the built-in code editor for Script objects
// Syntax highlighting, line numbers, selection, clipboard, undo, auto-indent and a live syntax check.
#pragma once
#include "ui.h"
#include "platform.h"
#include <string>
#include <vector>

class CodeEditor {
public:
    int scriptId = 0;            // the Script being edited (0 = none)
    bool focused = false;        // keyboard goes to the editor

    void open(int id, const std::string& text);
    void close();
    bool isOpen() const { return scriptId != 0; }
    std::string text() const;
    void setText(const std::string& t);     // replaces the text (e.g. after an undo in the scene)
    void goToLine(int line);
    void markRuntimeError(int line, const std::string& msg);

    // Draws the editor into the rectangle and handles input. Returns true if the text changed.
    bool frame(UI& ui, const plat::Input& in, float x, float y, float w, float h, double clock);

    int  errorLine() const { return errLine; }
    bool hasSyntaxError() const { return errLine && !runtimeErr; }
    const std::string& errorMessage() const { return errMsg; }
    int  cursorLine() const { return cl + 1; }
    int  lineCount() const { return (int)lines.size(); }

private:
    std::vector<std::string> lines{""};
    int cl = 0, cc = 0;          // cursor line / column
    int al = 0, ac = 0;          // selection anchor
    bool sel = false;
    float scrollY = 0, scrollX = 0;
    bool dragging = false;
    double lastClick = -1;
    int lastClickLine = -1;

    struct Snap { std::string text; int cl, cc; };
    std::vector<Snap> undoStack, redoStack;
    double lastEditTime = -10;
    int lastEditKind = 0;

    bool needCheck = true;
    double changedAt = 0;
    int errLine = 0;
    std::string errMsg;
    bool runtimeErr = false;

    void pushUndo(int kind, double clock);
    void undo();
    void redo();
    void normalize(int& l, int& c) const;
    bool hasSelection() const { return sel && (al != cl || ac != cc); }
    void selRange(int& l0, int& c0, int& l1, int& c1) const;
    std::string selectedText() const;
    void deleteSelection();
    void insert(const std::string& t);
    void backspace();
    void del();
    void newline();
    void electricDedent();
    void indentLines(bool out);
    void moveTo(int l, int c, bool extend);
    void wordLeft(bool extend);
    void wordRight(bool extend);
    void selectWord();
    void ensureVisible(float viewH, float viewW, float lineH, float charW);
};

// SLC Engine - operating system layer (window, input, time)
// Each OS (Windows, Linux) has its own implementation in platform_*.cpp
#pragma once
#include <string>
#include <vector>

namespace plat {

enum Key {
    KEY_A, KEY_B, KEY_C, KEY_D, KEY_E, KEY_F, KEY_G, KEY_H, KEY_I, KEY_J, KEY_K, KEY_L, KEY_M,
    KEY_N, KEY_O, KEY_P, KEY_Q, KEY_R, KEY_S, KEY_T, KEY_U, KEY_V, KEY_W, KEY_X, KEY_Y, KEY_Z,
    KEY_0, KEY_1, KEY_2, KEY_3, KEY_4, KEY_5, KEY_6, KEY_7, KEY_8, KEY_9,
    KEY_SPACE, KEY_SHIFT, KEY_CTRL, KEY_ALT, KEY_ESC, KEY_ENTER, KEY_BACKSPACE, KEY_DELETE, KEY_TAB,
    KEY_LEFT, KEY_RIGHT, KEY_UP, KEY_DOWN, KEY_HOME, KEY_END,
    KEY_F1, KEY_F2, KEY_F3, KEY_F5, KEY_F6, KEY_F7, KEY_F8, KEY_F11,
    KEY_COUNT
};

enum MouseButton { MOUSE_LEFT, MOUSE_RIGHT, MOUSE_MIDDLE, MOUSE_COUNT };

struct Input {
    bool  down[KEY_COUNT] = {};      // key is held down
    bool  pressed[KEY_COUNT] = {};   // key was pressed this frame
    bool  repeat[KEY_COUNT] = {};    // press including auto-repeat (for typing)
    bool  mouseDown[MOUSE_COUNT] = {};
    bool  mousePressed[MOUSE_COUNT] = {};
    bool  mouseReleased[MOUSE_COUNT] = {};
    float mouseX = 0, mouseY = 0;    // cursor position in the window (pixels)
    float mouseDX = 0, mouseDY = 0;  // mouse movement since the last frame
    float wheel = 0;                 // mouse wheel (+ up)
    std::string text;                // typed characters ('\b' = backspace)
};

// Headless: the window is never shown and the mouse is never captured (the MCP server). Call before createWindow.
void   setHeadless(bool on);
bool   headless();
bool   createWindow(const char* title, int width, int height, bool maximized);
void   destroyWindow();
bool   pollEvents(Input& in);   // returns false when the user closed the window
void   requestQuit();
void   cancelQuit();                  // undo a close request (e.g. "save changes?" was answered Cancel)
void   swapBuffers();
void   getSize(int& w, int& h);
double timeSeconds();
void*  glProc(const char* name);
void   setMouseLocked(bool locked);
bool   mouseLocked();
void   setTitle(const char* title);
void   toggleFullscreen();
bool   isFullscreen();
void   setFullscreen(bool on);
void   setVsync(bool on);

// folders and the shell
std::string exePath();                // full path of the running program
std::string exeDir();                 // its folder, ending with a slash
std::string userDataDir();            // where the launcher keeps its settings (created if missing)
// A built game keeps its settings and saves in its own folder (e.g. "Author/Game") instead of the engine's.
void   setDataFolderName(const std::string& name);
std::string documentsDir();           // the user's Documents folder
void   openInShell(const std::string& pathOrUrl);   // open a folder in Explorer or a URL in the browser
bool   restartWith(const std::string& exePath);     // start a program (the updated engine) and return

// text clipboard (ASCII / UTF-8)
void        setClipboard(const std::string& text);
std::string getClipboard();

enum Cursor { CURSOR_ARROW, CURSOR_RESIZE_H, CURSOR_RESIZE_V };
void   setCursor(Cursor c);   // mouse pointer shape (e.g. while hovering a panel border)

// files: a native "open file" dialog (Windows) and files dropped onto the window
// filter: 0 = models and images (import), 1 = SLC projects and scenes
bool   openFileDialog(std::vector<std::string>& files, int filter = 0);   // false if cancelled / not available
bool   takeDroppedFiles(std::vector<std::string>& files); // true if any files were dropped since the last call

// ---- standard input / output, for the MCP server (JSON-RPC over stdio)
// Keeps the real stdout for protocol messages and points the C runtime's stdout at stderr,
// so nothing else printed by the engine can break the protocol.
int    processId();
void   claimStdout();
bool   readStdinLine(std::string& line);      // false at the end of input
void   writeStdout(const std::string& text);  // written as-is

} // namespace plat

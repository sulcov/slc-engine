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
    KEY_F2, KEY_F5, KEY_F11,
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

bool   createWindow(const char* title, int width, int height, bool maximized);
void   destroyWindow();
bool   pollEvents(Input& in);   // returns false when the user closed the window
void   requestQuit();
void   swapBuffers();
void   getSize(int& w, int& h);
double timeSeconds();
void*  glProc(const char* name);
void   setMouseLocked(bool locked);
bool   mouseLocked();
void   setTitle(const char* title);
void   toggleFullscreen();
void   setVsync(bool on);

// text clipboard (ASCII / UTF-8)
void        setClipboard(const std::string& text);
std::string getClipboard();

enum Cursor { CURSOR_ARROW, CURSOR_RESIZE_H, CURSOR_RESIZE_V };
void   setCursor(Cursor c);   // mouse pointer shape (e.g. while hovering a panel border)

// files: a native "open file" dialog (Windows) and files dropped onto the window
bool   openFileDialog(std::vector<std::string>& files);   // false if cancelled / not available
bool   takeDroppedFiles(std::vector<std::string>& files); // true if any files were dropped since the last call

} // namespace plat

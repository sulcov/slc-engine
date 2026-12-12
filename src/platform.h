// SLC Engine - rozhrani k operacnimu systemu (okno, vstup, cas)
// Kazdy system (Windows, Linux) ma vlastni implementaci v platform_*.cpp
#pragma once
#include <string>

namespace plat {

enum Key {
    KEY_A, KEY_B, KEY_C, KEY_D, KEY_E, KEY_F, KEY_G, KEY_H, KEY_I, KEY_J, KEY_K, KEY_L, KEY_M,
    KEY_N, KEY_O, KEY_P, KEY_Q, KEY_R, KEY_S, KEY_T, KEY_U, KEY_V, KEY_W, KEY_X, KEY_Y, KEY_Z,
    KEY_0, KEY_1, KEY_2, KEY_3, KEY_4, KEY_5, KEY_6, KEY_7, KEY_8, KEY_9,
    KEY_SPACE, KEY_SHIFT, KEY_CTRL, KEY_ALT, KEY_ESC, KEY_ENTER, KEY_BACKSPACE, KEY_DELETE, KEY_TAB,
    KEY_LEFT, KEY_RIGHT, KEY_UP, KEY_DOWN, KEY_HOME, KEY_END,
    KEY_F5, KEY_F11,
    KEY_COUNT
};

enum MouseButton { MOUSE_LEFT, MOUSE_RIGHT, MOUSE_MIDDLE, MOUSE_COUNT };

struct Input {
    bool  down[KEY_COUNT] = {};      // klavesa je prave drzena
    bool  pressed[KEY_COUNT] = {};   // klavesa byla zmacknuta v tomto snimku
    bool  repeat[KEY_COUNT] = {};    // zmacknuti vcetne automatickeho opakovani (pro psani)
    bool  mouseDown[MOUSE_COUNT] = {};
    bool  mousePressed[MOUSE_COUNT] = {};
    bool  mouseReleased[MOUSE_COUNT] = {};
    float mouseX = 0, mouseY = 0;    // pozice kurzoru v okne (pixely)
    float mouseDX = 0, mouseDY = 0;  // pohyb mysi od minuleho snimku
    float wheel = 0;                 // kolecko mysi (+ nahoru)
    std::string text;                // napsane znaky ('\b' = backspace)
};

bool   createWindow(const char* title, int width, int height, bool maximized);
void   destroyWindow();
bool   pollEvents(Input& in);   // vraci false, kdyz uzivatel zavrel okno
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

} // namespace plat

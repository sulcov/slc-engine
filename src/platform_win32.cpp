// SLC Engine - Windows: window (Win32), OpenGL context (WGL), keyboard and mouse
#if defined(_WIN32)

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <filesystem>
#include <windowsx.h>
#include <shellapi.h>
#include <commdlg.h>
#include <shlobj.h>
#include <io.h>
#include <fcntl.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "platform.h"

#define WGL_CONTEXT_MAJOR_VERSION_ARB    0x2091
#define WGL_CONTEXT_MINOR_VERSION_ARB    0x2092
#define WGL_CONTEXT_PROFILE_MASK_ARB     0x9126
#define WGL_CONTEXT_CORE_PROFILE_BIT_ARB 0x00000001

typedef HGLRC (WINAPI *PFNWGLCREATECONTEXTATTRIBSARB)(HDC, HGLRC, const int*);
typedef BOOL  (WINAPI *PFNWGLSWAPINTERVALEXT)(int);

namespace {
HWND    g_hwnd = nullptr;
HDC     g_hdc = nullptr;
HGLRC   g_glrc = nullptr;
HMODULE g_opengl32 = nullptr;
bool    g_quit = false;
bool    g_locked = false;
POINT   g_lockPos = {0, 0};
bool    g_fullscreen = false;
WINDOWPLACEMENT g_prevPlacement = {sizeof(WINDOWPLACEMENT)};
int     g_width = 0, g_height = 0;
LARGE_INTEGER g_freq, g_start;
std::vector<std::string> g_dropped;
int g_cursor = 0;

void applyCursor() {
    LPCTSTR c = g_cursor == plat::CURSOR_RESIZE_H ? IDC_SIZEWE : (g_cursor == plat::CURSOR_RESIZE_V ? IDC_SIZENS : IDC_ARROW);
    SetCursor(LoadCursor(nullptr, c));
}

std::string toUtf8(const wchar_t* w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    std::string s(n > 0 ? n - 1 : 0, '\0');
    if (n > 1) WideCharToMultiByte(CP_UTF8, 0, w, -1, &s[0], n, nullptr, nullptr);
    return s;
}

plat::Input g_in;  // state filled from Windows messages

int mapKey(WPARAM vk) {
    if (vk >= 'A' && vk <= 'Z') return plat::KEY_A + (int)(vk - 'A');
    if (vk >= '0' && vk <= '9') return plat::KEY_0 + (int)(vk - '0');
    switch (vk) {
        case VK_SPACE:   return plat::KEY_SPACE;
        case VK_SHIFT:   return plat::KEY_SHIFT;
        case VK_CONTROL: return plat::KEY_CTRL;
        case VK_MENU:    return plat::KEY_ALT;
        case VK_ESCAPE:  return plat::KEY_ESC;
        case VK_RETURN:  return plat::KEY_ENTER;
        case VK_BACK:    return plat::KEY_BACKSPACE;
        case VK_DELETE:  return plat::KEY_DELETE;
        case VK_TAB:     return plat::KEY_TAB;
        case VK_LEFT:    return plat::KEY_LEFT;
        case VK_RIGHT:   return plat::KEY_RIGHT;
        case VK_UP:      return plat::KEY_UP;
        case VK_DOWN:    return plat::KEY_DOWN;
        case VK_HOME:    return plat::KEY_HOME;
        case VK_END:     return plat::KEY_END;
        case VK_F1:      return plat::KEY_F1;
        case VK_F2:      return plat::KEY_F2;
        case VK_F3:      return plat::KEY_F3;
        case VK_F6:      return plat::KEY_F6;
        case VK_F7:      return plat::KEY_F7;
        case VK_F8:      return plat::KEY_F8;
        case VK_F5:      return plat::KEY_F5;
        case VK_F11:     return plat::KEY_F11;
    }
    return -1;
}

void clipToWindow() {
    RECT r;
    GetClientRect(g_hwnd, &r);
    POINT a{r.left, r.top}, b{r.right, r.bottom};
    ClientToScreen(g_hwnd, &a);
    ClientToScreen(g_hwnd, &b);
    RECT s{a.x, a.y, b.x, b.y};
    ClipCursor(&s);
}

void mouseButton(int b, bool down) {
    if (down) {
        g_in.mouseDown[b] = true;
        g_in.mousePressed[b] = true;
        SetCapture(g_hwnd);
    } else {
        g_in.mouseDown[b] = false;
        g_in.mouseReleased[b] = true;
        if (!g_in.mouseDown[0] && !g_in.mouseDown[1] && !g_in.mouseDown[2]) ReleaseCapture();
    }
}

LRESULT CALLBACK wndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_SETCURSOR:
            if (LOWORD(lp) == HTCLIENT) {
                if (!g_locked) applyCursor();
                return TRUE;
            }
            break;
        case WM_DROPFILES: {
            HDROP drop = (HDROP)wp;
            UINT n = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
            for (UINT i = 0; i < n; ++i) {
                wchar_t path[MAX_PATH * 2];
                if (DragQueryFileW(drop, i, path, MAX_PATH * 2)) g_dropped.push_back(toUtf8(path));
            }
            DragFinish(drop);
            return 0;
        }
        case WM_CLOSE:
            g_quit = true;
            return 0;
        case WM_SIZE:
            g_width = LOWORD(lp);
            g_height = HIWORD(lp);
            if (g_locked) clipToWindow();
            return 0;
        case WM_KILLFOCUS:
            plat::setMouseLocked(false);
            std::memset(g_in.down, 0, sizeof(g_in.down));
            std::memset(g_in.mouseDown, 0, sizeof(g_in.mouseDown));
            return 0;
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN: {
            int k = mapKey(wp);
            if (k >= 0) {
                if (!(lp & (1 << 30))) g_in.pressed[k] = true; // first press, not a repeat
                g_in.repeat[k] = true;
                g_in.down[k] = true;
            }
            if (msg == WM_SYSKEYDOWN && wp == VK_F4) g_quit = true;
            if (msg == WM_SYSKEYDOWN) return 0;
            break; // let it through to TranslateMessage -> WM_CHAR
        }
        case WM_KEYUP:
        case WM_SYSKEYUP: {
            int k = mapKey(wp);
            if (k >= 0) g_in.down[k] = false;
            return 0;
        }
        case WM_CHAR:
            if (wp == 8) g_in.text += '\b';
            else if (wp >= 32 && wp < 127) g_in.text += (char)wp;
            else {
                // strip diacritics from accented letters (the engine font is ASCII only)
                static const wchar_t from[] = L"\u00e1\u010d\u010f\u00e9\u011b\u00ed\u0148\u00f3\u0159\u0161\u0165\u00fa\u016f\u00fd\u017e"
                                              L"\u00c1\u010c\u010e\u00c9\u011a\u00cd\u0147\u00d3\u0158\u0160\u0164\u00da\u016e\u00dd\u017d";
                static const char to[] = "acdeeinorstuuyzACDEEINORSTUUYZ";
                for (int i = 0; from[i]; ++i)
                    if ((wchar_t)wp == from[i]) { g_in.text += to[i]; break; }
            }
            return 0;
        case WM_MOUSEMOVE:
            if (!g_locked) {
                g_in.mouseX = (float)GET_X_LPARAM(lp);
                g_in.mouseY = (float)GET_Y_LPARAM(lp);
            }
            return 0;
        case WM_LBUTTONDOWN: mouseButton(plat::MOUSE_LEFT, true); return 0;
        case WM_LBUTTONUP:   mouseButton(plat::MOUSE_LEFT, false); return 0;
        case WM_RBUTTONDOWN: mouseButton(plat::MOUSE_RIGHT, true); return 0;
        case WM_RBUTTONUP:   mouseButton(plat::MOUSE_RIGHT, false); return 0;
        case WM_MBUTTONDOWN: mouseButton(plat::MOUSE_MIDDLE, true); return 0;
        case WM_MBUTTONUP:   mouseButton(plat::MOUSE_MIDDLE, false); return 0;
        case WM_MOUSEWHEEL:
            g_in.wheel += (float)GET_WHEEL_DELTA_WPARAM(wp) / (float)WHEEL_DELTA;
            return 0;
        case WM_INPUT: {
            RAWINPUT raw;
            UINT size = sizeof(raw);
            if (GetRawInputData((HRAWINPUT)lp, RID_INPUT, &raw, &size, sizeof(RAWINPUTHEADER)) != (UINT)-1 &&
                raw.header.dwType == RIM_TYPEMOUSE &&
                !(raw.data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE)) {
                g_in.mouseDX += (float)raw.data.mouse.lLastX;
                g_in.mouseDY += (float)raw.data.mouse.lLastY;
            }
            break;
        }
    }
    return DefWindowProcW(h, msg, wp, lp);
}
} // namespace

namespace plat {

static bool g_headless = false;
void setHeadless(bool on) { g_headless = on; }
bool headless() { return g_headless; }

bool createWindow(const char* title, int width, int height, bool maximized) {
    SetProcessDPIAware();
    QueryPerformanceFrequency(&g_freq);
    QueryPerformanceCounter(&g_start);

    HINSTANCE inst = GetModuleHandleA(nullptr);
    WNDCLASSW wc = {};
    wc.style = CS_OWNDC | CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = wndProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    // the program's own icon (a built game's icon), or the standard one
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
    if (!wc.hIcon) wc.hIcon = LoadIcon(nullptr, IDI_APPLICATION);
    wc.lpszClassName = L"SLCEngineWindow";
    if (!RegisterClassW(&wc)) return false;

    RECT r{0, 0, width, height};
    AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
    g_hwnd = CreateWindowExW(0, wc.lpszClassName, L"SLC Engine", WS_OVERLAPPEDWINDOW,
                             CW_USEDEFAULT, CW_USEDEFAULT, r.right - r.left, r.bottom - r.top,
                             nullptr, nullptr, inst, nullptr);
    if (!g_hwnd) return false;
    SetWindowTextA(g_hwnd, title);
    g_hdc = GetDC(g_hwnd);

    PIXELFORMATDESCRIPTOR pfd = {};
    pfd.nSize = sizeof(pfd);
    pfd.nVersion = 1;
    pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    pfd.iPixelType = PFD_TYPE_RGBA;
    pfd.cColorBits = 32;
    pfd.cDepthBits = 24;
    pfd.cStencilBits = 8;
    int pf = ChoosePixelFormat(g_hdc, &pfd);
    if (!pf || !SetPixelFormat(g_hdc, pf, &pfd)) {
        MessageBoxA(g_hwnd, "Failed to set the pixel format.", "SLC Engine", MB_ICONERROR);
        return false;
    }

    // temporary legacy context, needed to get the modern context function
    HGLRC temp = wglCreateContext(g_hdc);
    wglMakeCurrent(g_hdc, temp);
    auto createAttribs = (PFNWGLCREATECONTEXTATTRIBSARB)wglGetProcAddress("wglCreateContextAttribsARB");
    if (!createAttribs) {
        MessageBoxA(g_hwnd, "Your graphics card does not support OpenGL 3.3.\nTry updating your drivers.", "SLC Engine", MB_ICONERROR);
        return false;
    }
    const int attribs[] = {
        WGL_CONTEXT_MAJOR_VERSION_ARB, 3,
        WGL_CONTEXT_MINOR_VERSION_ARB, 3,
        WGL_CONTEXT_PROFILE_MASK_ARB, WGL_CONTEXT_CORE_PROFILE_BIT_ARB,
        0
    };
    g_glrc = createAttribs(g_hdc, nullptr, attribs);
    wglMakeCurrent(nullptr, nullptr);
    wglDeleteContext(temp);
    if (!g_glrc || !wglMakeCurrent(g_hdc, g_glrc)) {
        MessageBoxA(g_hwnd, "Failed to create an OpenGL 3.3 context.\nTry updating your graphics drivers.", "SLC Engine", MB_ICONERROR);
        return false;
    }
    g_opengl32 = LoadLibraryA("opengl32.dll");

    // Raw Input for precise mouse movement (no Windows acceleration)
    RAWINPUTDEVICE rid = {};
    rid.usUsagePage = 0x01;
    rid.usUsage = 0x02;
    rid.hwndTarget = g_hwnd;
    RegisterRawInputDevices(&rid, 1, sizeof(rid));
    DragAcceptFiles(g_hwnd, TRUE);  // files can be dragged into the window to import them

    if (!g_headless) ShowWindow(g_hwnd, maximized ? SW_SHOWMAXIMIZED : SW_SHOW);
    RECT cr;
    GetClientRect(g_hwnd, &cr);
    g_width = cr.right;
    g_height = cr.bottom;
    setVsync(true);
    return true;
}

void destroyWindow() {
    setMouseLocked(false);
    if (g_glrc) { wglMakeCurrent(nullptr, nullptr); wglDeleteContext(g_glrc); }
    if (g_hdc) ReleaseDC(g_hwnd, g_hdc);
    if (g_hwnd) DestroyWindow(g_hwnd);
}

bool pollEvents(Input& in) {
    std::memset(g_in.pressed, 0, sizeof(g_in.pressed));
    std::memset(g_in.repeat, 0, sizeof(g_in.repeat));
    std::memset(g_in.mousePressed, 0, sizeof(g_in.mousePressed));
    std::memset(g_in.mouseReleased, 0, sizeof(g_in.mouseReleased));
    g_in.mouseDX = g_in.mouseDY = 0;
    g_in.wheel = 0;
    g_in.text.clear();
    MSG msg;
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    in = g_in;
    return !g_quit;
}

void swapBuffers() { SwapBuffers(g_hdc); }

void getSize(int& w, int& h) { w = g_width; h = g_height; }

double timeSeconds() {
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return (double)(now.QuadPart - g_start.QuadPart) / (double)g_freq.QuadPart;
}

void* glProc(const char* name) {
    void* p = (void*)wglGetProcAddress(name);
    if (p == nullptr || p == (void*)1 || p == (void*)2 || p == (void*)3 || p == (void*)-1)
        p = (void*)GetProcAddress(g_opengl32, name); // legacy functions (OpenGL 1.1) live directly in opengl32.dll
    return p;
}

void setMouseLocked(bool locked) {
    if (locked == g_locked || !g_hwnd) return;
    g_locked = locked;
    if (g_headless) return;  // never take the user's mouse
    if (locked) {
        GetCursorPos(&g_lockPos);
        while (ShowCursor(FALSE) >= 0) {}
        clipToWindow();
    } else {
        ClipCursor(nullptr);
        SetCursorPos(g_lockPos.x, g_lockPos.y);  // cursor returns to where it was
        while (ShowCursor(TRUE) < 0) {}
    }
}

bool mouseLocked() { return g_locked; }

void setTitle(const char* title) { SetWindowTextA(g_hwnd, title); }

bool isFullscreen() { return g_fullscreen; }
void setFullscreen(bool on) { if (on != g_fullscreen) toggleFullscreen(); }

void toggleFullscreen() {
    DWORD style = GetWindowLongA(g_hwnd, GWL_STYLE);
    if (!g_fullscreen) {
        MONITORINFO mi = {sizeof(mi)};
        if (GetWindowPlacement(g_hwnd, &g_prevPlacement) &&
            GetMonitorInfoA(MonitorFromWindow(g_hwnd, MONITOR_DEFAULTTOPRIMARY), &mi)) {
            SetWindowLongA(g_hwnd, GWL_STYLE, style & ~WS_OVERLAPPEDWINDOW);
            SetWindowPos(g_hwnd, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top,
                         mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top,
                         SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        }
    } else {
        SetWindowLongA(g_hwnd, GWL_STYLE, style | WS_OVERLAPPEDWINDOW);
        SetWindowPlacement(g_hwnd, &g_prevPlacement);
        SetWindowPos(g_hwnd, nullptr, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    }
    g_fullscreen = !g_fullscreen;
    if (g_locked) clipToWindow();
}

void setVsync(bool on) {
    auto swapInterval = (PFNWGLSWAPINTERVALEXT)wglGetProcAddress("wglSwapIntervalEXT");
    if (swapInterval) swapInterval(on ? 1 : 0);
}

void requestQuit() { g_quit = true; }
void cancelQuit() { g_quit = false; }

static std::wstring widen(const std::string& s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring w(n > 0 ? n - 1 : 0, L'\0');
    if (n > 1) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &w[0], n);
    return w;
}

std::string exePath() {
    wchar_t w[MAX_PATH * 2];
    DWORD n = GetModuleFileNameW(nullptr, w, MAX_PATH * 2);
    if (n >= MAX_PATH * 2) n = MAX_PATH * 2 - 1;
    w[n] = 0;
    return toUtf8(w);
}

std::string exeDir() {
    std::string p = exePath();
    size_t sl = p.find_last_of("\\/");
    return sl == std::string::npos ? std::string() : p.substr(0, sl + 1);
}

static std::string g_dataName = "SLC Engine";

void setDataFolderName(const std::string& name) { g_dataName = name.empty() ? std::string("SLC Engine") : name; }

std::string userDataDir() {
    wchar_t* path = nullptr;
    std::string d;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &path))) {
        d = toUtf8(path) + "\\" + g_dataName;
        CoTaskMemFree(path);
    } else {
        d = exeDir() + "settings";
    }
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::u8path(d), ec);
    return d;
}

std::string documentsDir() {
    wchar_t* path = nullptr;
    std::string d;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &path))) {
        d = toUtf8(path);
        CoTaskMemFree(path);
    } else {
        d = exeDir();
    }
    return d;
}

void openInShell(const std::string& p) {
    ShellExecuteW(g_hwnd, L"open", widen(p).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

bool restartWith(const std::string& exe) {
    std::wstring w = widen(exe);
    std::wstring cmd = L"\"" + w + L"\"";
    STARTUPINFOW si = {};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi = {};
    std::wstring dir = w.substr(0, w.find_last_of(L"\\/"));
    if (!CreateProcessW(w.c_str(), &cmd[0], nullptr, nullptr, FALSE, 0, nullptr, dir.c_str(), &si, &pi)) return false;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

bool openFileDialog(std::vector<std::string>& files, int filter) {
    files.clear();
    std::vector<wchar_t> buf(65536, 0);
    OPENFILENAMEW ofn = {};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_hwnd;
    if (filter == 1)
        ofn.lpstrFilter = L"SLC projects and scenes (project.slcproj, *.slc)\0*.slcproj;*.slc\0All files\0*.*\0";
    else
        ofn.lpstrFilter = L"Models, images and sounds\0*.obj;*.png;*.jpg;*.jpeg;*.bmp;*.tga;*.wav;*.ogg;*.mp3\0"
                          L"3D models (*.obj)\0*.obj\0"
                          L"Images (*.png, *.jpg, *.bmp, *.tga)\0*.png;*.jpg;*.jpeg;*.bmp;*.tga\0"
                          L"Sounds (*.wav, *.ogg, *.mp3)\0*.wav;*.ogg;*.mp3\0"
                          L"All files\0*.*\0";
    ofn.lpstrFile = buf.data();
    ofn.nMaxFile = (DWORD)buf.size();
    ofn.lpstrTitle = filter == 1 ? L"Open an SLC project" : L"Import into SLC Engine";
    // NOCHANGEDIR: the project folder must stay the working directory
    ofn.Flags = OFN_EXPLORER | OFN_ALLOWMULTISELECT | OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    bool wasLocked = g_locked;
    setMouseLocked(false);
    BOOL ok = GetOpenFileNameW(&ofn);
    if (wasLocked) setMouseLocked(true);
    if (!ok) return false;
    // one file: the full path. Several: the folder, then the file names, separated by zeros
    const wchar_t* p = buf.data();
    std::wstring first = p;
    p += first.size() + 1;
    if (!*p) {
        files.push_back(toUtf8(first.c_str()));
    } else {
        while (*p) {
            std::wstring name = p;
            files.push_back(toUtf8((first + L"\\" + name).c_str()));
            p += name.size() + 1;
        }
    }
    return !files.empty();
}

void setClipboard(const std::string& text) {
    // \n -> \r\n, UTF-8 -> UTF-16
    std::string t;
    for (char c : text) { if (c == '\n') t += '\r'; t += c; }
    int n = MultiByteToWideChar(CP_UTF8, 0, t.c_str(), -1, nullptr, 0);
    if (n <= 0 || !OpenClipboard(g_hwnd)) return;
    EmptyClipboard();
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, (SIZE_T)n * sizeof(wchar_t));
    if (mem) {
        wchar_t* w = (wchar_t*)GlobalLock(mem);
        MultiByteToWideChar(CP_UTF8, 0, t.c_str(), -1, w, n);
        GlobalUnlock(mem);
        if (!SetClipboardData(CF_UNICODETEXT, mem)) GlobalFree(mem);
    }
    CloseClipboard();
}

std::string getClipboard() {
    std::string out;
    if (!OpenClipboard(g_hwnd)) return out;
    HANDLE h = GetClipboardData(CF_UNICODETEXT);
    if (h) {
        const wchar_t* w = (const wchar_t*)GlobalLock(h);
        if (w) {
            out = toUtf8(w);
            GlobalUnlock(h);
        }
    }
    CloseClipboard();
    std::string clean;
    for (char c : out) if (c != '\r') clean += c;
    return clean;
}

void setCursor(Cursor c) {
    if (g_headless) return;
    if (g_cursor == (int)c) return;
    g_cursor = (int)c;
    if (!g_locked) applyCursor();
}

bool takeDroppedFiles(std::vector<std::string>& files) {
    files = g_dropped;
    g_dropped.clear();
    return !files.empty();
}

int processId() { return (int)GetCurrentProcessId(); }

// ---------------------------------------------------------------- stdio (MCP)

static HANDLE g_out = INVALID_HANDLE_VALUE, g_inH = INVALID_HANDLE_VALUE;

void claimStdout() {
    // our own copy of the stdout pipe: redirecting the C runtime's stdout below closes the original handle
    HANDLE orig = GetStdHandle(STD_OUTPUT_HANDLE);
    g_out = INVALID_HANDLE_VALUE;
    if (orig != INVALID_HANDLE_VALUE && orig != nullptr &&
        !DuplicateHandle(GetCurrentProcess(), orig, GetCurrentProcess(), &g_out, 0, FALSE, DUPLICATE_SAME_ACCESS))
        g_out = INVALID_HANDLE_VALUE;
    if (g_out == INVALID_HANDLE_VALUE) std::fprintf(stderr, "SLC Engine MCP: can't keep stdout (error %lu)\n", GetLastError());
    g_inH = GetStdHandle(STD_INPUT_HANDLE);
    HANDLE err = GetStdHandle(STD_ERROR_HANDLE);
    SetStdHandle(STD_OUTPUT_HANDLE, err);
    // the C runtime's stdout (printf) goes to stderr from now on
    std::fflush(stdout);
    if (err != INVALID_HANDLE_VALUE && err != nullptr) {
        HANDLE dupErr = nullptr;
        DuplicateHandle(GetCurrentProcess(), err, GetCurrentProcess(), &dupErr, 0, FALSE, DUPLICATE_SAME_ACCESS);
        int fd = dupErr ? _open_osfhandle((intptr_t)dupErr, _O_TEXT) : -1;
        if (fd >= 0) _dup2(fd, 1);
    } else {
        FILE* f = nullptr;
        freopen_s(&f, "NUL", "w", stdout);
    }
}

bool readStdinLine(std::string& line) {
    static std::string buf;
    line.clear();
    while (true) {
        size_t nl = buf.find('\n');
        if (nl != std::string::npos) {
            line = buf.substr(0, nl);
            buf.erase(0, nl + 1);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            return true;
        }
        char tmp[65536];
        DWORD got = 0;
        if (!ReadFile(g_inH, tmp, sizeof(tmp), &got, nullptr) || got == 0) {
            if (!buf.empty()) { line = buf; buf.clear(); return true; }
            return false;
        }
        buf.append(tmp, got);
    }
}

void writeStdout(const std::string& text) {
    const char* p = text.data();
    size_t left = text.size();
    while (left > 0) {
        DWORD chunk = (DWORD)(left < (1u << 20) ? left : (1u << 20));
        DWORD wrote = 0;
        if (!WriteFile(g_out, p, chunk, &wrote, nullptr) || wrote == 0) {
            static int reported = 0;
            if (reported++ < 3) std::fprintf(stderr, "SLC Engine MCP: writing to stdout failed (error %lu)\n", GetLastError());
            return;
        }
        p += wrote;
        left -= wrote;
    }
}

} // namespace plat

#endif

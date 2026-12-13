// SLC Engine - Linux: window (X11) and OpenGL context (GLX loaded at runtime)
#if defined(__linux__)

#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <X11/cursorfont.h>
#include <X11/XKBlib.h>
#include <dlfcn.h>
#include <time.h>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <sys/stat.h>
#include <unistd.h>
#include "platform.h"
#include <filesystem>

// GLX is declared by hand so no OpenGL dev headers are needed
typedef struct __GLXcontextRec* GLXContext;
typedef struct __GLXFBConfigRec* GLXFBConfig;
typedef XID GLXDrawable;

#define GLX_X_RENDERABLE   0x8012
#define GLX_DRAWABLE_TYPE  0x8010
#define GLX_WINDOW_BIT     0x0001
#define GLX_RENDER_TYPE    0x8011
#define GLX_RGBA_BIT       0x0001
#define GLX_DOUBLEBUFFER   5
#define GLX_RED_SIZE       8
#define GLX_GREEN_SIZE     9
#define GLX_BLUE_SIZE      10
#define GLX_DEPTH_SIZE     12
#define GLX_CONTEXT_MAJOR_VERSION_ARB    0x2091
#define GLX_CONTEXT_MINOR_VERSION_ARB    0x2092
#define GLX_CONTEXT_PROFILE_MASK_ARB     0x9126
#define GLX_CONTEXT_CORE_PROFILE_BIT_ARB 0x0001

typedef GLXFBConfig* (*PFN_glXChooseFBConfig)(Display*, int, const int*, int*);
typedef XVisualInfo* (*PFN_glXGetVisualFromFBConfig)(Display*, GLXFBConfig);
typedef GLXContext   (*PFN_glXCreateContextAttribsARB)(Display*, GLXFBConfig, GLXContext, Bool, const int*);
typedef Bool         (*PFN_glXMakeCurrent)(Display*, GLXDrawable, GLXContext);
typedef void         (*PFN_glXSwapBuffers)(Display*, GLXDrawable);
typedef void         (*PFN_glXDestroyContext)(Display*, GLXContext);
typedef void*        (*PFN_glXGetProcAddressARB)(const unsigned char*);
typedef void         (*PFN_glXSwapIntervalEXT)(Display*, GLXDrawable, int);

namespace {
void* g_lib = nullptr;
PFN_glXChooseFBConfig        pChooseFBConfig;
PFN_glXGetVisualFromFBConfig pGetVisual;
PFN_glXMakeCurrent           pMakeCurrent;
PFN_glXSwapBuffers           pSwapBuffers;
PFN_glXDestroyContext        pDestroyContext;
PFN_glXGetProcAddressARB     pGetProc;

Display*   g_dpy = nullptr;
Window     g_win = 0;
GLXContext g_ctx = nullptr;
Atom       g_wmDelete;
bool       g_quit = false, g_locked = false, g_fullscreen = false;
int        g_w = 0, g_h = 0;
double     g_t0 = 0;

plat::Input g_in;
int g_lockX = 0, g_lockY = 0;

double nowSec() {
    timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec * 1e-9;
}

int mapKey(KeySym k) {
    if (k >= XK_a && k <= XK_z) return plat::KEY_A + (int)(k - XK_a);
    if (k >= XK_0 && k <= XK_9) return plat::KEY_0 + (int)(k - XK_0);
    switch (k) {
        case XK_space: return plat::KEY_SPACE;
        case XK_Shift_L: case XK_Shift_R: return plat::KEY_SHIFT;
        case XK_Control_L: case XK_Control_R: return plat::KEY_CTRL;
        case XK_Alt_L: case XK_Alt_R: return plat::KEY_ALT;
        case XK_Escape: return plat::KEY_ESC;
        case XK_Return: return plat::KEY_ENTER;
        case XK_BackSpace: return plat::KEY_BACKSPACE;
        case XK_Delete: return plat::KEY_DELETE;
        case XK_Tab: return plat::KEY_TAB;
        case XK_Left: return plat::KEY_LEFT;
        case XK_Right: return plat::KEY_RIGHT;
        case XK_Up: return plat::KEY_UP;
        case XK_Down: return plat::KEY_DOWN;
        case XK_Home: return plat::KEY_HOME;
        case XK_End: return plat::KEY_END;
        case XK_F1: return plat::KEY_F1;
        case XK_F2: return plat::KEY_F2;
        case XK_F3: return plat::KEY_F3;
        case XK_F6: return plat::KEY_F6;
        case XK_F7: return plat::KEY_F7;
        case XK_F8: return plat::KEY_F8;
        case XK_F5: return plat::KEY_F5;
        case XK_F11: return plat::KEY_F11;
    }
    return -1;
}

template <typename T> bool sym(T& out, const char* name) {
    out = (T)dlsym(g_lib, name);
    if (!out) std::fprintf(stderr, "Missing %s\n", name);
    return out != nullptr;
}
} // namespace

namespace plat {

static bool g_headless = false;
void setHeadless(bool on) { g_headless = on; }
bool headless() { return g_headless; }

bool createWindow(const char* title, int width, int height, bool maximized) {
    (void)maximized;
    g_t0 = nowSec();
    g_lib = dlopen("libGL.so.1", RTLD_NOW | RTLD_GLOBAL);
    if (!g_lib) { std::fprintf(stderr, "Cannot load libGL.so.1\n"); return false; }
    if (!sym(pChooseFBConfig, "glXChooseFBConfig") || !sym(pGetVisual, "glXGetVisualFromFBConfig") ||
        !sym(pMakeCurrent, "glXMakeCurrent") || !sym(pSwapBuffers, "glXSwapBuffers") ||
        !sym(pDestroyContext, "glXDestroyContext") || !sym(pGetProc, "glXGetProcAddressARB"))
        return false;

    g_dpy = XOpenDisplay(nullptr);
    if (!g_dpy) { std::fprintf(stderr, "Cannot open X display\n"); return false; }

    const int fbAttr[] = {
        GLX_X_RENDERABLE, True, GLX_DRAWABLE_TYPE, GLX_WINDOW_BIT, GLX_RENDER_TYPE, GLX_RGBA_BIT,
        GLX_RED_SIZE, 8, GLX_GREEN_SIZE, 8, GLX_BLUE_SIZE, 8, GLX_DEPTH_SIZE, 24, GLX_DOUBLEBUFFER, True, None
    };
    int count = 0;
    GLXFBConfig* fbs = pChooseFBConfig(g_dpy, DefaultScreen(g_dpy), fbAttr, &count);
    if (!fbs || count == 0) { std::fprintf(stderr, "No suitable GLX framebuffer\n"); return false; }
    GLXFBConfig fb = fbs[0];
    XFree(fbs);
    XVisualInfo* vi = pGetVisual(g_dpy, fb);

    XSetWindowAttributes swa = {};
    swa.colormap = XCreateColormap(g_dpy, RootWindow(g_dpy, vi->screen), vi->visual, AllocNone);
    swa.event_mask = KeyPressMask | KeyReleaseMask | ButtonPressMask | ButtonReleaseMask |
                     PointerMotionMask | StructureNotifyMask | FocusChangeMask;
    g_win = XCreateWindow(g_dpy, RootWindow(g_dpy, vi->screen), 0, 0, width, height, 0, vi->depth,
                          InputOutput, vi->visual, CWColormap | CWEventMask, &swa);
    XFree(vi);
    XStoreName(g_dpy, g_win, title);
    g_wmDelete = XInternAtom(g_dpy, "WM_DELETE_WINDOW", False);
    XSetWMProtocols(g_dpy, g_win, &g_wmDelete, 1);
    if (!g_headless) XMapWindow(g_dpy, g_win);
    XkbSetDetectableAutoRepeat(g_dpy, True, nullptr);

    auto createCtx = (PFN_glXCreateContextAttribsARB)pGetProc((const unsigned char*)"glXCreateContextAttribsARB");
    const int ctxAttr[] = {
        GLX_CONTEXT_MAJOR_VERSION_ARB, 3, GLX_CONTEXT_MINOR_VERSION_ARB, 3,
        GLX_CONTEXT_PROFILE_MASK_ARB, GLX_CONTEXT_CORE_PROFILE_BIT_ARB, None
    };
    g_ctx = createCtx ? createCtx(g_dpy, fb, nullptr, True, ctxAttr) : nullptr;
    if (!g_ctx || !pMakeCurrent(g_dpy, g_win, g_ctx)) {
        std::fprintf(stderr, "Cannot create OpenGL 3.3 context\n");
        return false;
    }
    g_w = width;
    g_h = height;
    setVsync(true);
    return true;
}

void destroyWindow() {
    if (!g_dpy) return;
    setMouseLocked(false);
    if (g_ctx) { pMakeCurrent(g_dpy, 0, nullptr); pDestroyContext(g_dpy, g_ctx); }
    if (g_win) XDestroyWindow(g_dpy, g_win);
    XCloseDisplay(g_dpy);
    g_dpy = nullptr;
}

bool pollEvents(Input& in) {
    std::memset(g_in.pressed, 0, sizeof(g_in.pressed));
    std::memset(g_in.repeat, 0, sizeof(g_in.repeat));
    std::memset(g_in.mousePressed, 0, sizeof(g_in.mousePressed));
    std::memset(g_in.mouseReleased, 0, sizeof(g_in.mouseReleased));
    g_in.mouseDX = g_in.mouseDY = 0;
    g_in.wheel = 0;
    g_in.text.clear();
    while (XPending(g_dpy)) {
        XEvent e;
        XNextEvent(g_dpy, &e);
        switch (e.type) {
            case ClientMessage:
                if ((Atom)e.xclient.data.l[0] == g_wmDelete) g_quit = true;
                break;
            case ConfigureNotify:
                g_w = e.xconfigure.width;
                g_h = e.xconfigure.height;
                break;
            case KeyPress: {
                int k = mapKey(XLookupKeysym(&e.xkey, 0));
                if (k >= 0) {
                    if (!g_in.down[k]) g_in.pressed[k] = true;
                    g_in.repeat[k] = true;
                    g_in.down[k] = true;
                }
                char buf[16];
                int n = XLookupString(&e.xkey, buf, sizeof(buf), nullptr, nullptr);
                for (int i = 0; i < n; ++i) {
                    if (buf[i] == 8) g_in.text += '\b';
                    else if (buf[i] >= 32 && buf[i] < 127) g_in.text += buf[i];
                }
                break;
            }
            case KeyRelease: {
                int k = mapKey(XLookupKeysym(&e.xkey, 0));
                if (k >= 0) g_in.down[k] = false;
                break;
            }
            case ButtonPress:
            case ButtonRelease: {
                bool dn = e.type == ButtonPress;
                int b = -1;
                if (e.xbutton.button == 1) b = MOUSE_LEFT;
                if (e.xbutton.button == 2) b = MOUSE_MIDDLE;
                if (e.xbutton.button == 3) b = MOUSE_RIGHT;
                if (dn && e.xbutton.button == 4) g_in.wheel += 1;
                if (dn && e.xbutton.button == 5) g_in.wheel -= 1;
                if (b >= 0) {
                    g_in.mouseDown[b] = dn;
                    if (dn) g_in.mousePressed[b] = true; else g_in.mouseReleased[b] = true;
                }
                break;
            }
            case MotionNotify:
                if (g_locked) {
                    if (e.xmotion.x != g_lockX || e.xmotion.y != g_lockY) {
                        g_in.mouseDX += (float)(e.xmotion.x - g_lockX);
                        g_in.mouseDY += (float)(e.xmotion.y - g_lockY);
                        XWarpPointer(g_dpy, None, g_win, 0, 0, 0, 0, g_lockX, g_lockY);
                    }
                } else {
                    g_in.mouseDX += (float)e.xmotion.x - g_in.mouseX;
                    g_in.mouseDY += (float)e.xmotion.y - g_in.mouseY;
                    g_in.mouseX = (float)e.xmotion.x;
                    g_in.mouseY = (float)e.xmotion.y;
                }
                break;
            case FocusOut:
                setMouseLocked(false);
                std::memset(g_in.down, 0, sizeof(g_in.down));
                std::memset(g_in.mouseDown, 0, sizeof(g_in.mouseDown));
                break;
        }
    }
    in = g_in;
    return !g_quit;
}

void swapBuffers() { pSwapBuffers(g_dpy, g_win); }
void getSize(int& w, int& h) { w = g_w; h = g_h; }
double timeSeconds() { return nowSec() - g_t0; }
void* glProc(const char* name) { return pGetProc((const unsigned char*)name); }

void setMouseLocked(bool locked) {
    if (locked == g_locked || !g_dpy) return;
    g_locked = locked;
    if (g_headless) return;  // never take the user's mouse
    if (locked) {
        static char empty[8] = {0};
        Pixmap bm = XCreateBitmapFromData(g_dpy, g_win, empty, 8, 8);
        XColor black = {};
        ::Cursor inv = XCreatePixmapCursor(g_dpy, bm, bm, &black, &black, 0, 0);
        XDefineCursor(g_dpy, g_win, inv);
        XGrabPointer(g_dpy, g_win, True, PointerMotionMask | ButtonPressMask | ButtonReleaseMask,
                     GrabModeAsync, GrabModeAsync, g_win, None, CurrentTime);
        g_lockX = (int)g_in.mouseX;
        g_lockY = (int)g_in.mouseY;
    } else {
        XUngrabPointer(g_dpy, CurrentTime);
        XUndefineCursor(g_dpy, g_win);
    }
}

bool mouseLocked() { return g_locked; }
void setTitle(const char* title) { XStoreName(g_dpy, g_win, title); }

bool isFullscreen() { return g_fullscreen; }
void setFullscreen(bool on) { if (on != g_fullscreen) toggleFullscreen(); }

void toggleFullscreen() {
    Atom state = XInternAtom(g_dpy, "_NET_WM_STATE", False);
    Atom fs = XInternAtom(g_dpy, "_NET_WM_STATE_FULLSCREEN", False);
    XEvent e = {};
    e.type = ClientMessage;
    e.xclient.window = g_win;
    e.xclient.message_type = state;
    e.xclient.format = 32;
    e.xclient.data.l[0] = 2; // toggle
    e.xclient.data.l[1] = (long)fs;
    XSendEvent(g_dpy, DefaultRootWindow(g_dpy), False, SubstructureRedirectMask | SubstructureNotifyMask, &e);
    g_fullscreen = !g_fullscreen;
}

void requestQuit() { g_quit = true; }

void setVsync(bool on) {
    auto f = (PFN_glXSwapIntervalEXT)pGetProc((const unsigned char*)"glXSwapIntervalEXT");
    if (f) f(g_dpy, g_win, on ? 1 : 0);
}

// no native file dialog or drag and drop on Linux (yet)
bool openFileDialog(std::vector<std::string>& files, int) { files.clear(); return false; }
bool takeDroppedFiles(std::vector<std::string>& files) { files.clear(); return false; }

void cancelQuit() { g_quit = false; }

std::string exePath() {
    char buf[4096];
    ssize_t n = ::readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (n <= 0) return "";
    buf[n] = 0;
    return buf;
}

std::string exeDir() {
    std::string p = exePath();
    size_t sl = p.find_last_of('/');
    return sl == std::string::npos ? std::string() : p.substr(0, sl + 1);
}

static std::string g_dataName = "slc-engine";

void setDataFolderName(const std::string& name) { g_dataName = name.empty() ? std::string("slc-engine") : name; }

std::string userDataDir() {
    const char* xdg = std::getenv("XDG_CONFIG_HOME");
    const char* home = std::getenv("HOME");
    std::string d = xdg && *xdg ? std::string(xdg) : std::string(home ? home : ".") + "/.config";
    d += "/" + g_dataName;
    std::error_code ec;
    std::filesystem::create_directories(d, ec);
    return d;
}

std::string documentsDir() {
    const char* home = std::getenv("HOME");
    std::string h = home ? home : ".";
    std::string docs = h + "/Documents";
    struct stat st;
    return ::stat(docs.c_str(), &st) == 0 ? docs : h;
}

void openInShell(const std::string& p) {
    std::string cmd = "xdg-open '" + p + "' >/dev/null 2>&1 &";
    int r = std::system(cmd.c_str());
    (void)r;
}

bool restartWith(const std::string&) { return false; }

// clipboard inside the program only (the X11 clipboard protocol is not implemented)
static std::string g_clip;
void setClipboard(const std::string& text) { g_clip = text; }
std::string getClipboard() { return g_clip; }

void setCursor(Cursor c) {
    if (g_headless) return;
    static int current = -1;
    static ::Cursor shapes[3] = {0, 0, 0};
    if (!g_dpy || current == (int)c || g_locked) return;
    current = (int)c;
    if (!shapes[c]) shapes[c] = XCreateFontCursor(g_dpy, c == CURSOR_RESIZE_H ? XC_sb_h_double_arrow : (c == CURSOR_RESIZE_V ? XC_sb_v_double_arrow : XC_left_ptr));
    XDefineCursor(g_dpy, g_win, shapes[c]);
}

int processId() { return (int)getpid(); }

// ---------------------------------------------------------------- stdio (MCP)

static int g_outFd = 1;

void claimStdout() {
    std::fflush(stdout);
    g_outFd = dup(1);
    dup2(2, 1);  // printf now goes to stderr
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
        ssize_t got = read(0, tmp, sizeof(tmp));
        if (got <= 0) {
            if (!buf.empty()) { line = buf; buf.clear(); return true; }
            return false;
        }
        buf.append(tmp, (size_t)got);
    }
}

void writeStdout(const std::string& text) {
    const char* p = text.data();
    size_t left = text.size();
    while (left > 0) {
        ssize_t w = write(g_outFd, p, left);
        if (w <= 0) return;
        p += w;
        left -= (size_t)w;
    }
}

} // namespace plat

#endif

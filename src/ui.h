// SLC Engine - simple "immediate mode" UI for the editor (buttons, fields, sliders)
#pragma once
#include "renderer.h"
#include "platform.h"
#include <string>
#include <unordered_map>

namespace theme {
const vec3 bg       {0.16f, 0.17f, 0.19f};
const vec3 bgDark   {0.11f, 0.12f, 0.13f};
const vec3 header   {0.20f, 0.21f, 0.24f};
const vec3 widget   {0.24f, 0.25f, 0.28f};
const vec3 hover    {0.31f, 0.32f, 0.36f};
const vec3 pressed  {0.38f, 0.40f, 0.45f};
const vec3 accent   {0.26f, 0.56f, 0.96f};
const vec3 text     {0.90f, 0.91f, 0.93f};
const vec3 dim      {0.56f, 0.58f, 0.63f};
const vec3 axisX    {0.92f, 0.33f, 0.33f};
const vec3 axisY    {0.45f, 0.86f, 0.38f};
const vec3 axisZ    {0.33f, 0.55f, 0.96f};
const vec3 play     {0.30f, 0.75f, 0.40f};
const vec3 danger   {0.85f, 0.30f, 0.30f};
}

class UI {
public:
    float s = 2.0f;   // scale (font pixel size)

    void begin(Renderer& r, const plat::Input& in, int winW, int winH);
    void end();

    float rowH() const { return 12 * s; }
    float pad() const { return 4 * s; }
    float textH() const { return 7 * s; }
    float textW(const char* t) const { return Renderer::textWidth(t, s); }

    // drawing
    void rect(float x, float y, float w, float h, const vec3& c, float a = 1.0f);
    void outline(float x, float y, float w, float h, const vec3& c, float t = 1.0f);
    void label(float x, float y, const char* t, const vec3& c = theme::text, float size = 0);
    void labelCentered(float x, float y, float w, float h, const char* t, const vec3& c = theme::text);

    // widgets (return true when something changed / was clicked)
    bool button(const char* id, float x, float y, float w, float h, const char* text,
                bool highlighted = false, const vec3* color = nullptr);
    bool selectable(const char* id, float x, float y, float w, float h, const char* text, bool selected);
    bool checkbox(const char* id, float x, float y, float w, const char* text, bool& v);
    bool dragFloat(const char* id, float x, float y, float w, float h, float& v, float speed,
                   int decimals, const vec3* stripe = nullptr);
    bool slider(const char* id, float x, float y, float w, float h, float& v, float mn, float mx,
                const vec3& fill);
    bool textField(const char* id, float x, float y, float w, float h, std::string& v);

    // state
    bool mouseIn(float x, float y, float w, float h) const;
    bool wantsKeyboard() const { return focus != 0; }
    bool busy() const { return active != 0 || focus != 0; }
    void pushId(int n) { idSeed = idSeed * 31u + (unsigned)n + 7u; }
    void popId(unsigned saved) { idSeed = saved; }
    unsigned idState() const { return idSeed; }
    // a rectangle (e.g. an open menu) that blocks the widgets drawn under it
    void setBlock(float x, float y, float w, float h) { blockOn = true; bX = x; bY = y; bW = w; bH = h; }
    void clearBlock() { blockOn = false; }
    // start editing a text field on its next draw (e.g. F2 = rename)
    void requestFocus(const char* id) { pendingFocus = id; }
    // last drawn rectangle of a widget, by its id (used by the automatic test)
    struct Rect { float x, y, w, h; };
    void record(const std::string& id, float x, float y, float w, float h) { rects[id] = {x, y, w, h}; }
    bool rectOf(const std::string& id, Rect& r) const {
        auto it = rects.find(id);
        if (it == rects.end()) return false;
        r = it->second;
        return true;
    }
    void setClip(float x, float y, float w, float h);
    void clearClip();
    bool clipped(float y, float h) const { return clipOn && (y + h < clipY || y > clipY + clipH); }

    const plat::Input* in = nullptr;
    float mx = 0, my = 0;

private:
    unsigned makeId(const char* s) const;
    bool     beginTextEdit(unsigned id, const std::string& initial);
    void     editText();           // handles typing into editBuf
    void     drawEditBox(float x, float y, float w, float h);

    Renderer* r = nullptr;
    int winW = 0, winH = 0;
    unsigned hot = 0, active = 0, focus = 0;
    bool     focusSeen = false;
    std::string editBuf;
    int      caret = 0;
    float    dragStartX = 0, dragStartVal = 0;
    bool     dragged = false;
    unsigned idSeed = 0;
    bool     clipOn = false;
    bool     blockOn = false;
    float    bX = 0, bY = 0, bW = 0, bH = 0;
    std::string pendingFocus;
    std::unordered_map<std::string, Rect> rects;
    float    clipX = 0, clipY = 0, clipW = 0, clipH = 0;
    double   blink = 0;
};

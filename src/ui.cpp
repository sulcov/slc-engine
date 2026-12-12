#include "ui.h"
#include <cstdio>
#include <cstdlib>

unsigned UI::makeId(const char* str) const {
    unsigned h = 2166136261u ^ idSeed;
    for (const char* p = str; *p; ++p) h = (h ^ (unsigned char)*p) * 16777619u;
    return h ? h : 1;
}

void UI::begin(Renderer& rr, const plat::Input& input, int w, int h) {
    r = &rr;
    in = &input;
    winW = w;
    winH = h;
    mx = input.mouseX;
    my = input.mouseY;
    hot = 0;
    focusSeen = false;
    idSeed = 0;
    blink += 1.0 / 60.0;
    r->begin2D(w, h);
}

void UI::end() {
    if (!in->mouseDown[plat::MOUSE_LEFT]) active = 0;
    if (focus && !focusSeen) focus = 0;  // field is no longer visible -> stop editing
    clearClip();
    r->end2D();
}

bool UI::mouseIn(float x, float y, float w, float h) const {
    if (blockOn && mx >= bX && mx < bX + bW && my >= bY && my < bY + bH) return false;
    if (clipOn && (mx < clipX || mx > clipX + clipW || my < clipY || my > clipY + clipH)) return false;
    return mx >= x && mx < x + w && my >= y && my < y + h;
}

void UI::setClip(float x, float y, float w, float h) {
    clipOn = true;
    clipX = x; clipY = y; clipW = w; clipH = h;
    glEnable(GL_SCISSOR_TEST);
    glScissor((GLint)x, (GLint)(winH - y - h), (GLsizei)(w > 0 ? w : 0), (GLsizei)(h > 0 ? h : 0));
}

void UI::clearClip() {
    clipOn = false;
    glDisable(GL_SCISSOR_TEST);
}

void UI::rect(float x, float y, float w, float h, const vec3& c, float a) { r->rect2D(x, y, w, h, c, a); }

void UI::outline(float x, float y, float w, float h, const vec3& c, float t) {
    rect(x, y, w, t, c);
    rect(x, y + h - t, w, t, c);
    rect(x, y, t, h, c);
    rect(x + w - t, y, t, h, c);
}

void UI::label(float x, float y, const char* t, const vec3& c, float size) {
    r->text2D(x, y, size > 0 ? size : s, t, c);
}

void UI::labelCentered(float x, float y, float w, float h, const char* t, const vec3& c) {
    label(x + (w - textW(t)) * 0.5f, y + (h - textH()) * 0.5f, t, c);
}

bool UI::button(const char* idStr, float x, float y, float w, float h, const char* text,
                bool highlighted, const vec3* color) {
    unsigned id = makeId(idStr);
    record(idStr, x, y, w, h);
    bool over = mouseIn(x, y, w, h);
    bool clicked = false;
    if (over) hot = id;
    if (over && in->mousePressed[plat::MOUSE_LEFT] && active == 0) active = id;
    if (active == id && in->mouseReleased[plat::MOUSE_LEFT] && over) clicked = true;

    vec3 base = color ? *color : (highlighted ? theme::accent : theme::widget);
    vec3 c = base;
    if (active == id) c = base * 1.25f;
    else if (over) c = base * 1.15f + vec3(0.03f, 0.03f, 0.03f);
    rect(x, y, w, h, c);
    labelCentered(x, y, w, h, text, (color || highlighted) ? theme::textOn(c) : theme::text);
    return clicked;
}

bool UI::selectable(const char* idStr, float x, float y, float w, float h, const char* text, bool selected) {
    unsigned id = makeId(idStr);
    record(idStr, x, y, w, h);
    bool over = mouseIn(x, y, w, h);
    bool clicked = false;
    if (over) hot = id;
    if (over && in->mousePressed[plat::MOUSE_LEFT] && active == 0) { active = id; clicked = true; }
    if (selected) rect(x, y, w, h, theme::accent * 0.75f);
    else if (over) rect(x, y, w, h, theme::hover);
    label(x + pad(), y + (h - textH()) * 0.5f, text, selected ? theme::textOn(theme::accent * 0.75f) : theme::text);
    return clicked;
}

bool UI::checkbox(const char* idStr, float x, float y, float w, const char* text, bool& v) {
    unsigned id = makeId(idStr);
    float h = rowH();
    record(idStr, x, y, w, h);
    bool over = mouseIn(x, y, w, h);
    bool changed = false;
    if (over) hot = id;
    if (over && in->mousePressed[plat::MOUSE_LEFT] && active == 0) { active = id; v = !v; changed = true; }
    float b = h - 2 * s;
    rect(x, y + s, b, b, over ? theme::hover : theme::widget);
    if (v) rect(x + 2.5f * s, y + 3.5f * s, b - 5 * s, b - 5 * s, theme::accent);
    label(x + b + pad(), y + (h - textH()) * 0.5f, text);
    return changed;
}

bool UI::beginTextEdit(unsigned id, const std::string& initial) {
    focus = id;
    editBuf = initial;
    caret = (int)editBuf.size();
    blink = 0;
    return true;
}

void UI::editText() {
    for (char ch : in->text) {
        if (ch == '\b') {
            if (caret > 0) { editBuf.erase(caret - 1, 1); --caret; }
        } else if (editBuf.size() < 64) {
            editBuf.insert(editBuf.begin() + caret, ch);
            ++caret;
        }
        blink = 0;
    }
    if (in->repeat[plat::KEY_LEFT] && caret > 0) { --caret; blink = 0; }
    if (in->repeat[plat::KEY_RIGHT] && caret < (int)editBuf.size()) { ++caret; blink = 0; }
    if (in->pressed[plat::KEY_HOME]) caret = 0;
    if (in->pressed[plat::KEY_END]) caret = (int)editBuf.size();
    if (in->repeat[plat::KEY_DELETE] && caret < (int)editBuf.size()) editBuf.erase(caret, 1);
}

void UI::drawEditBox(float x, float y, float w, float h) {
    rect(x, y, w, h, theme::bgDark);
    outline(x, y, w, h, theme::accent, s * 0.5f);
    // show the end of the text when it doesn't fit
    float cw = 6 * s;
    int maxChars = (int)((w - 2 * pad()) / cw);
    int start = 0;
    if (caret > maxChars) start = caret - maxChars;
    std::string vis = editBuf.substr(start, maxChars);
    float ty = y + (h - textH()) * 0.5f;
    label(x + pad(), ty, vis.c_str());
    if (std::fmod(blink, 1.0) < 0.6) rect(x + pad() + (caret - start) * cw - s, ty - s, s, textH() + 2 * s, theme::text);
}

bool UI::dragFloat(const char* idStr, float x, float y, float w, float h, float& v, float speed,
                   int decimals, const vec3* stripe) {
    unsigned id = makeId(idStr);
    record(idStr, x, y, w, h);
    bool over = mouseIn(x, y, w, h);
    bool changed = false;
    if (over) hot = id;

    if (focus == id) {
        focusSeen = true;
        editText();
        bool commit = in->pressed[plat::KEY_ENTER] || in->pressed[plat::KEY_TAB] ||
                      (in->mousePressed[plat::MOUSE_LEFT] && !over);
        if (commit) {
            char* end = nullptr;
            std::string t = editBuf;
            for (char& c : t) if (c == ',') c = '.';
            float nv = std::strtof(t.c_str(), &end);
            if (end != t.c_str() && nv != v) { v = nv; changed = true; }
            focus = 0;
        } else if (in->pressed[plat::KEY_ESC]) {
            focus = 0;
        } else {
            drawEditBox(x, y, w, h);
            return false;
        }
    }

    if (over && in->mousePressed[plat::MOUSE_LEFT] && active == 0 && focus == 0) {
        active = id;
        dragStartX = mx;
        dragStartVal = v;
        dragged = false;
    }
    if (active == id) {
        if (std::fabs(mx - dragStartX) > 3) dragged = true;
        if (dragged) {
            float mul = in->down[plat::KEY_SHIFT] ? 0.1f : (in->down[plat::KEY_CTRL] ? 10.0f : 1.0f);
            float nv = dragStartVal + (mx - dragStartX) * speed * mul;
            if (nv != v) { v = nv; changed = true; }
        }
        if (in->mouseReleased[plat::MOUSE_LEFT] && !dragged) {
            char buf[32];
            std::snprintf(buf, sizeof(buf), "%.*f", decimals, v);
            beginTextEdit(id, buf);
            focusSeen = true;
        }
    }

    vec3 c = active == id ? theme::pressed : (over ? theme::hover : theme::widget);
    rect(x, y, w, h, c);
    if (stripe) rect(x, y, 2 * s, h, *stripe);
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.*f", decimals, v);
    if (std::string(buf) == "-0" || std::string(buf).find_first_not_of("-0.") == std::string::npos)
        std::snprintf(buf, sizeof(buf), "%.*f", decimals, 0.0f);
    labelCentered(x, y, w, h, buf);
    return changed;
}

bool UI::slider(const char* idStr, float x, float y, float w, float h, float& v, float mn, float mx_,
                const vec3& fill) {
    unsigned id = makeId(idStr);
    record(idStr, x, y, w, h);
    bool over = mouseIn(x, y, w, h);
    bool changed = false;
    if (over) hot = id;
    if (over && in->mousePressed[plat::MOUSE_LEFT] && active == 0) active = id;
    if (active == id) {
        float t = clampf((mx - x) / w, 0, 1);
        float nv = mn + t * (mx_ - mn);
        if (nv != v) { v = nv; changed = true; }
    }
    rect(x, y, w, h, over || active == id ? theme::hover : theme::widget);
    float t = clampf((v - mn) / (mx_ - mn), 0, 1);
    rect(x, y, w * t, h, fill * 0.85f);
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%d", (int)(v * 255.0f + 0.5f));
    labelCentered(x, y, w, h, buf);
    return changed;
}

bool UI::textField(const char* idStr, float x, float y, float w, float h, std::string& v) {
    unsigned id = makeId(idStr);
    record(idStr, x, y, w, h);
    bool over = mouseIn(x, y, w, h);
    if (over) hot = id;
    if (!pendingFocus.empty() && pendingFocus == idStr) {
        pendingFocus.clear();
        beginTextEdit(id, v);
    }
    if (focus == id) {
        focusSeen = true;
        editText();
        bool changed = editBuf != v;
        v = editBuf; // the change applies immediately
        if (in->pressed[plat::KEY_ENTER] || in->pressed[plat::KEY_ESC] || in->pressed[plat::KEY_TAB] ||
            (in->mousePressed[plat::MOUSE_LEFT] && !over)) {
            focus = 0;
        } else {
            drawEditBox(x, y, w, h);
            return changed;
        }
    }
    if (over && in->mousePressed[plat::MOUSE_LEFT] && active == 0 && focus == 0) {
        active = id;
        beginTextEdit(id, v);
        focusSeen = true;
    }
    rect(x, y, w, h, over ? theme::hover : theme::widget);
    float cw = 6 * s;
    int maxChars = (int)((w - 2 * pad()) / cw);
    std::string vis = (int)v.size() > maxChars ? v.substr(0, maxChars > 2 ? maxChars - 2 : 0) + ".." : v;
    label(x + pad(), y + (h - textH()) * 0.5f, vis.c_str());
    return false;
}

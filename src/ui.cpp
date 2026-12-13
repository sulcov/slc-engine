#include "ui.h"
#include <cstdio>
#include <cstdlib>
#include <cctype>
#include <cmath>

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
    ++frameNo;
    r->begin2D(w, h);
}

void UI::end() {
    if (cpId && cpOwnerFrame != frameNo) cpId = 0;   // its color field is gone (another object selected...)
    if (cpId) {
        clearClip();
        drawColorPicker();
    }
    if (!in->mouseDown[plat::MOUSE_LEFT]) active = 0;
    if (focus && !focusSeen) focus = 0;  // field is no longer visible -> stop editing
    clearClip();
    r->end2D();
}

bool UI::mouseIn(float x, float y, float w, float h) const {
    if (cpId && !cpDrawing && overColorPicker(mx, my)) return false;   // the color picker is on top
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
    labelCentered(x, y, w, h, nice(text).c_str(), (color || highlighted) ? theme::textOn(c) : theme::text);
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
    label(x + pad(), y + (h - textH()) * 0.5f, nice(text).c_str(), selected ? theme::textOn(theme::accent * 0.75f) : theme::text);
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
    label(x + b + pad(), y + (h - textH()) * 0.5f, nice(text).c_str());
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

// ---------------------------------------------------------------- colors

static void hsvToRgb(float h, float s, float v, vec3& out) {
    h = h - std::floor(h);
    float c = v * s, x = c * (1 - std::fabs(std::fmod(h * 6, 2.0f) - 1)), m = v - c;
    float r = 0, g = 0, b = 0;
    int i = (int)(h * 6) % 6;
    if (i == 0) { r = c; g = x; }
    else if (i == 1) { r = x; g = c; }
    else if (i == 2) { g = c; b = x; }
    else if (i == 3) { g = x; b = c; }
    else if (i == 4) { r = x; b = c; }
    else { r = c; b = x; }
    out = {r + m, g + m, b + m};
}

static void rgbToHsv(const vec3& c, float& h, float& s, float& v) {
    float mx = std::fmax(c.x, std::fmax(c.y, c.z)), mn = std::fmin(c.x, std::fmin(c.y, c.z)), d = mx - mn;
    v = mx;
    s = mx > 0 ? d / mx : 0;
    if (d <= 1e-6f) return;   // grey: keep the hue
    if (mx == c.x) h = (c.y - c.z) / d / 6.0f;
    else if (mx == c.y) h = ((c.z - c.x) / d + 2) / 6.0f;
    else h = ((c.x - c.y) / d + 4) / 6.0f;
    if (h < 0) h += 1;
}

std::string UI::toHex(const vec3& c) {
    char b[8];
    auto q = [](float f) { int v = (int)std::lround(f * 255.0f); return v < 0 ? 0 : (v > 255 ? 255 : v); };
    std::snprintf(b, sizeof(b), "%02X%02X%02X", q(c.x), q(c.y), q(c.z));
    return std::string("#") + b;
}

bool UI::fromHex(const std::string& t0, vec3& out) {
    std::string t;
    for (char ch : t0) if (ch != '#' && ch != ' ') t += ch;
    if (t.size() == 3) t = std::string() + t[0] + t[0] + t[1] + t[1] + t[2] + t[2];
    if (t.size() != 6) return false;
    for (char ch : t) if (!std::isxdigit((unsigned char)ch)) return false;
    unsigned v = (unsigned)std::strtoul(t.c_str(), nullptr, 16);
    out = {((v >> 16) & 255) / 255.0f, ((v >> 8) & 255) / 255.0f, (v & 255) / 255.0f};
    return true;
}

bool UI::colorField(const char* idStr, float x, float y, float w, float h, vec3& c) {
    unsigned id = makeId(idStr);
    record(idStr, x, y, w, h);
    bool over = mouseIn(x, y, w, h);
    bool changed = false;
    if (cpId == id) {
        cpOwnerFrame = frameNo;
        if (cpChanged) {
            c = cpColor;
            cpChanged = false;
            changed = true;
        } else if (std::fabs(c.x - cpColor.x) + std::fabs(c.y - cpColor.y) + std::fabs(c.z - cpColor.z) > 1e-4f) {
            cpColor = c;   // changed from somewhere else (undo, a preset)
            rgbToHsv(c, cpHue, cpSat, cpVal);
        }
    }
    if (over) hot = id;
    if (over && in->mousePressed[plat::MOUSE_LEFT] && active == 0) {
        active = id;
        if (cpId == id) cpId = 0;   // a second click closes it
        else {
            cpId = id;
            cpOwnerFrame = frameNo;
            cpColor = c;
            rgbToHsv(c, cpHue, cpSat, cpVal);
            cpW = 128 * s;
            cpH = 134 * s;
            // under the field, aligned to its right edge; above it when there is no room below
            cpX = std::fmax(2.0f, std::fmin(x + w - cpW, winW - cpW - 2.0f));
            cpY = y + h + 2 * s;
            if (cpY + cpH > winH - 2) cpY = std::fmax(2.0f, y - cpH - 2 * s);
            cpDrag = 0;
        }
    }
    bool open = cpId == id;
    rect(x, y, w, h, over || open ? theme::hover : theme::widget);
    float sw = h - 4 * s;
    rect(x + 2 * s, y + 2 * s, sw, sw, c);
    outline(x + 2 * s, y + 2 * s, sw, sw, theme::bgDark, s * 0.5f);
    std::string hex = toHex(c);
    label(x + sw + 6 * s, y + (h - textH()) * 0.5f, hex.c_str(), open ? theme::accent : theme::text);
    return changed;
}

void UI::drawColorPicker() {
    cpDrawing = true;
    float x = cpX, y = cpY, w = cpW, h = cpH, p = 5 * s;
    rect(x + 2 * s, y + 2 * s, w, h, {0, 0, 0}, 0.35f);
    rect(x, y, w, h, theme::bg);
    outline(x, y, w, h, theme::header, s * 0.5f);

    // the textures: the square for the current hue, and the hue bar
    if (!cpHueTex) {
        unsigned char px[64 * 4];
        for (int i = 0; i < 64; ++i) {
            vec3 c;
            hsvToRgb(i / 63.0f, 1, 1, c);
            px[i * 4] = (unsigned char)(c.x * 255); px[i * 4 + 1] = (unsigned char)(c.y * 255);
            px[i * 4 + 2] = (unsigned char)(c.z * 255); px[i * 4 + 3] = 255;
        }
        GLuint t = 0;
        glGenTextures(1, &t);
        glBindTexture(GL_TEXTURE_2D, t);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 64, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        cpHueTex = t;
    }
    if (!cpSvTex || std::fabs(cpTexHue - cpHue) > 1e-4f) {
        const int N = 32;
        static unsigned char px[N * N * 4];
        for (int j = 0; j < N; ++j)          // rows bottom first: brightness goes up
            for (int i = 0; i < N; ++i) {
                vec3 c;
                hsvToRgb(cpHue, i / (N - 1.0f), j / (N - 1.0f), c);
                unsigned char* q = &px[(j * N + i) * 4];
                q[0] = (unsigned char)(c.x * 255); q[1] = (unsigned char)(c.y * 255); q[2] = (unsigned char)(c.z * 255); q[3] = 255;
            }
        if (!cpSvTex) {
            GLuint t = 0;
            glGenTextures(1, &t);
            cpSvTex = t;
        }
        glBindTexture(GL_TEXTURE_2D, cpSvTex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, N, N, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        cpTexHue = cpHue;
    }

    float sqX = x + p, sqY = y + p, sqW = w - 2 * p, sqH = 62 * s;
    float hbY = sqY + sqH + 4 * s, hbH = 8 * s;
    r->image2D(sqX, sqY, sqW, sqH, cpSvTex, 0, 0);
    r->image2D(sqX, hbY, sqW, hbH, cpHueTex, 0, 0);
    outline(sqX, sqY, sqW, sqH, theme::bgDark, s * 0.5f);
    outline(sqX, hbY, sqW, hbH, theme::bgDark, s * 0.5f);
    record("cp_square", sqX, sqY, sqW, sqH);
    record("cp_hue", sqX, hbY, sqW, hbH);

    // dragging in the square or along the hue bar
    bool down = in->mouseDown[plat::MOUSE_LEFT];
    if (in->mousePressed[plat::MOUSE_LEFT]) {
        if (mx >= sqX && mx < sqX + sqW && my >= sqY && my < sqY + sqH) cpDrag = 1;
        else if (mx >= sqX && mx < sqX + sqW && my >= hbY && my < hbY + hbH) cpDrag = 2;
    }
    if (!down) cpDrag = 0;
    auto apply = [&]() {
        hsvToRgb(cpHue, cpSat, cpVal, cpColor);
        cpChanged = true;
    };
    if (cpDrag == 1) {
        float ns = (mx - sqX) / sqW, nv = 1 - (my - sqY) / sqH;
        cpSat = ns < 0 ? 0 : (ns > 1 ? 1 : ns);
        cpVal = nv < 0 ? 0 : (nv > 1 ? 1 : nv);
        apply();
    } else if (cpDrag == 2) {
        float nh = (mx - sqX) / sqW;
        cpHue = nh < 0 ? 0 : (nh > 0.9999f ? 0.9999f : nh);
        apply();
    }
    // the markers
    float kx = sqX + cpSat * sqW, ky = sqY + (1 - cpVal) * sqH;
    vec3 ring = cpVal > 0.6f && cpSat < 0.5f ? vec3(0, 0, 0) : vec3(1, 1, 1);
    outline(kx - 3 * s, ky - 3 * s, 6 * s, 6 * s, ring, s * 0.75f);
    float hx = sqX + cpHue * sqW;
    rect(hx - s, hbY - s, 2 * s, hbH + 2 * s, {1, 1, 1});
    outline(hx - 1.5f * s, hbY - s, 3 * s, hbH + 2 * s, {0, 0, 0}, s * 0.5f);

    // the hex code (typing a valid one applies it) and the new color
    float ry = hbY + hbH + 6 * s, rh = rowH();
    rect(sqX, ry, rh, rh, cpColor);
    outline(sqX, ry, rh, rh, theme::bgDark, s * 0.5f);
    label(sqX + rh + 4 * s, ry + (rh - textH()) * 0.5f, "Hex", theme::dim);
    float fx = sqX + rh + 4 * s + textW("Hex") + 4 * s;
    unsigned hexId = makeId("cp_hex");
    if (focus != hexId) cpHex = toHex(cpColor);
    if (textField("cp_hex", fx, ry, sqX + sqW - fx, rh, cpHex)) {
        vec3 c;
        if (fromHex(cpHex, c)) {
            cpColor = c;
            rgbToHsv(c, cpHue, cpSat, cpVal);
            cpChanged = true;
        }
    }
    // quick colors
    static const vec3 quick[10] = {
        {0.95f, 0.95f, 0.95f}, {0.20f, 0.20f, 0.22f}, {0.85f, 0.25f, 0.22f}, {0.95f, 0.55f, 0.15f},
        {0.97f, 0.85f, 0.25f}, {0.35f, 0.75f, 0.30f}, {0.25f, 0.55f, 0.95f}, {0.60f, 0.35f, 0.85f},
        {0.70f, 0.50f, 0.32f}, {0.55f, 0.58f, 0.62f}};
    float qy = ry + rh + 5 * s, qs = (sqW - 9 * s) / 10;
    for (int i = 0; i < 10; ++i) {
        float qx = sqX + i * (qs + s);
        rect(qx, qy, qs, qs, quick[i]);
        bool ov = mx >= qx && mx < qx + qs && my >= qy && my < qy + qs;
        if (ov) outline(qx, qy, qs, qs, theme::text, s * 0.5f);
        record("cp_quick" + std::to_string(i), qx, qy, qs, qs);
        if (ov && in->mousePressed[plat::MOUSE_LEFT]) {
            cpColor = quick[i];
            rgbToHsv(cpColor, cpHue, cpSat, cpVal);
            cpChanged = true;
        }
    }
    cpH = qy + qs + p - y;

    // a click outside (not on its own field) or Esc closes it
    bool inside = overColorPicker(mx, my);
    if (in->mousePressed[plat::MOUSE_LEFT] && !inside && hot != cpId && cpDrag == 0) cpId = 0;
    if (in->pressed[plat::KEY_ESC] && focus != hexId) cpId = 0;
    cpDrawing = false;
}

// ---------------------------------------------------------------- normal case

std::string UI::nice(const std::string& t) {
    bool anyLower = false, anyUpper = false;
    for (unsigned char c : t) {
        if (c >= 'a' && c <= 'z') anyLower = true;
        if (c >= 'A' && c <= 'Z') anyUpper = true;
    }
    if (anyLower || !anyUpper) return t;
    // words that keep their capitals, and names that keep a capital first letter
    static const char* keep[] = {"GUI", "AI", "SLC", "HDR", "FPS", "MCP", "OBJ", "GLB", "GLTF", "UV", "RGB", "ID", "FOV", "MP3", "OGG",
                                 "WAV", "PNG", "JPG", "TGA", "BMP", "UDP", "HQ", "OK", "XYZ", "VFX", "HEX", "3D", "2D", "URL", "LAN", "IP", "PBR", "PHSX", "KM"};
    static const char* names[] = {"WORKSPACE", "LIGHTING", "GAMESTORAGE", "CLAUDE", "WINDOWS", "LINUX", "BLENDER", "ENGINE", "SPACE",
                                  "MODEL", "FOLDER", "CTRL", "ALT", "SHIFT", "ESC", "ENTER", "TAB", "DEL", "DELETE", "BACKSPACE", "WASD", "APPDATA"};
    std::string out;
    out.reserve(t.size());
    bool sentenceStart = true;
    size_t i = 0;
    while (i < t.size()) {
        unsigned char c = (unsigned char)t[i];
        bool wordChar = (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
        if (!wordChar) {
            out += (char)c;
            if (c == '.' || c == '!' || c == '?' || c == ':') sentenceStart = true;
            ++i;
            continue;
        }
        size_t j = i;
        while (j < t.size() && (((unsigned char)t[j] >= 'A' && (unsigned char)t[j] <= 'Z') || (t[j] >= '0' && t[j] <= '9') || t[j] == '_')) ++j;
        std::string w = t.substr(i, j - i);
        bool hasLetter = false;
        for (char ch : w) if (ch >= 'A' && ch <= 'Z') hasLetter = true;
        bool keepWord = !hasLetter || w.size() == 1 || (w[0] == 'F' && w.size() <= 3 && w.size() >= 2 && std::isdigit((unsigned char)w[1]));
        for (const char* k : keep) if (w == k) keepWord = true;
        std::string lw = w;
        if (!keepWord) {
            for (char& ch : lw) ch = (char)std::tolower((unsigned char)ch);
            bool name = false;
            for (const char* n : names) if (w == n) name = true;
            if (w == "GAMESTORAGE") lw = "GameStorage";
            else if (name || sentenceStart) lw[0] = (char)std::toupper((unsigned char)lw[0]);
        }
        // a single letter in a sentence ("A MODEL") is a word, not a code
        bool afterPlus = i > 0 && t[i - 1] == '+';   // a key in a shortcut: Ctrl+S
        if (w.size() == 1 && !sentenceStart && !afterPlus && w != "X" && w != "Y" && w != "Z" && w != "W" && w != "E" && w != "R" && w != "F" && w != "Q" && w != "G" && w != "U" && w != "D")
            lw = std::string(1, (char)std::tolower((unsigned char)w[0]));
        out += lw;
        sentenceStart = false;
        i = j;
    }
    return out;
}

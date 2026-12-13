#include "settingsui.h"
#include <algorithm>
#include <cmath>
#include <string>

namespace settingsui {

static bool g_dirty = false;
static int g_base = 0;   // the preset COPY takes the custom theme from

// a small picture of a theme: title bar, panel, buttons, accent, text lines
static void preview(UI& ui, const theme::Theme& t, float x, float y, float w, float h) {
    float s = ui.s;
    ui.rect(x, y, w, h, t.bgDark);
    ui.rect(x, y, w, 6 * s, t.header);
    ui.rect(x + 3 * s, y + 1.5f * s, 3 * s, 3 * s, t.accent);
    float pw = w * 0.34f;
    ui.rect(x, y + 6 * s, pw, h - 6 * s, t.bg);
    for (int i = 0; i < 3; ++i) ui.rect(x + 3 * s, y + 10 * s + i * 6 * s, pw - 6 * s, 4 * s, i == 1 ? t.accent : t.widget);
    float rx = x + pw + 4 * s;
    ui.rect(rx, y + 10 * s, w * 0.45f, 2 * s, t.text);
    ui.rect(rx, y + 15 * s, w * 0.35f, 2 * s, t.dim);
    ui.rect(rx, y + 20 * s, w * 0.40f, 2 * s, t.dim);
    ui.rect(x + w - 20 * s, y + h - 8 * s, 16 * s, 5 * s, t.play);
}

void drawTheme(UI& ui, float x0, float y0, float w, float h, float& scroll) {
    float s = ui.s;
    float p = ui.pad();
    // scrolling
    if (ui.mouseIn(x0, y0, w, h) && ui.in->wheel != 0) scroll -= ui.in->wheel * 40 * s;
    ui.setClip(x0, y0, w, h);
    float x = x0, y = y0 - scroll, iw = w - 8 * s;

    ui.label(x, y, "THEME", theme::accent);
    y += 12 * s;
    ui.label(x, y, "The colors of the editor and the launcher. Click one - it is saved at once.", theme::dim);
    y += 14 * s;

    const auto& list = theme::presets();
    float cw = 104 * s, ch = 58 * s, gap = 8 * s;
    int cols = std::max(1, (int)((iw + gap) / (cw + gap)));
    int n = (int)list.size() + 1;   // + custom
    for (int i = 0; i < n; ++i) {
        float cx = x + (i % cols) * (cw + gap), cy = y + (i / cols) * (ch + gap + 12 * s);
        bool isCustom = i == (int)list.size();
        const theme::Theme& t = isCustom ? theme::custom() : list[(size_t)i];
        bool sel = theme::current() == (isCustom ? -1 : i);
        std::string id = "theme_" + std::string(isCustom ? "CUSTOM" : t.name);
        ui.record(id, cx, cy, cw, ch + 11 * s);
        bool over = ui.mouseIn(cx, cy, cw, ch + 11 * s) && !ui.clipped(cy, ch);
        preview(ui, t, cx, cy, cw, ch);
        ui.outline(cx - s, cy - s, cw + 2 * s, ch + 2 * s, sel ? theme::accent : (over ? theme::hover : theme::bgDark), sel ? 2 * s : s);
        ui.label(cx, cy + ch + 3 * s, isCustom ? "CUSTOM" : t.name.c_str(), sel ? theme::accent : theme::text);
        if (over && ui.in->mousePressed[plat::MOUSE_LEFT]) {
            if (isCustom && theme::current() >= 0) g_base = theme::current();
            theme::use(isCustom ? -1 : i);
            theme::save();
        }
    }
    y += ((n + cols - 1) / cols) * (ch + gap + 12 * s) + 6 * s;

    // the designer for the custom theme
    if (theme::current() == -1) {
        ui.rect(x, y, iw, ui.rowH(), theme::header);
        ui.label(x + p, y + (ui.rowH() - ui.textH()) * 0.5f, "THEME DESIGNER", theme::text);
        y += ui.rowH() + p;
        float rh = ui.rowH();
        // start from a ready theme
        ui.label(x, y + (rh - ui.textH()) * 0.5f, "START FROM", theme::dim);
        float bx = x + 90 * s;
        if (ui.button("td_prev", bx, y, rh, rh, "<")) g_base = (g_base + (int)list.size() - 1) % (int)list.size();
        ui.labelCentered(bx + rh, y, 80 * s, rh, list[(size_t)g_base].name.c_str());
        if (ui.button("td_next", bx + rh + 80 * s, y, rh, rh, ">")) g_base = (g_base + 1) % (int)list.size();
        if (ui.button("td_copy", bx + 2 * rh + 84 * s, y, 60 * s, rh, "COPY IT", false, &theme::accent)) {
            theme::Theme c = list[(size_t)g_base];
            c.name = "CUSTOM";
            theme::customMut() = c;
            theme::applyCustom();
            theme::save();
        }
        y += rh + 2 * p;
        // one row per color: name, swatch, R G B
        float labelW = 100 * s, sw = 14 * s;
        float sx = x + labelW + sw + 6 * s;
        float slw = (iw - (sx - x) - 4 * s) / 3 - 2 * s;
        const vec3 rgb[3] = {theme::axisX, theme::axisY, theme::axisZ};
        for (const theme::Slot& sl : theme::slots()) {
            vec3& c = theme::customMut().*(sl.color);
            ui.label(x, y + 1 * s, sl.name, theme::text);
            if (*sl.help) ui.label(x, y + 9.5f * s, sl.help, theme::dim, s * 0.75f);
            ui.rect(x + labelW, y, sw, rh, c);
            ui.outline(x + labelW, y, sw, rh, theme::bgDark, s * 0.5f);
            for (int k = 0; k < 3; ++k) {
                std::string id = std::string("td_") + sl.name + std::to_string(k);
                if (ui.slider(id.c_str(), sx + k * (slw + 2 * s), y, slw, rh, (&c.x)[k], 0, 1, rgb[k])) {
                    theme::applyCustom();
                    g_dirty = true;
                }
            }
            y += rh + 6 * s;
        }
        if (g_dirty && !ui.in->mouseDown[plat::MOUSE_LEFT]) {   // save when the slider is let go
            theme::save();
            g_dirty = false;
        }
        y += 4 * s;
        ui.label(x, y, "Tip: keep TEXT far from BACKGROUND, so everything stays easy to read.", theme::dim);
        y += 14 * s;
    }
    y += 6 * s;
    ui.label(x, y, "TESTING", theme::accent);
    y += 12 * s;
    {
        bool full = theme::testFullscreen(), hints = theme::showTestHints();
        if (ui.checkbox("set_testfull", x, y, std::fmin(iw, 260 * s), "START TESTS IN FULLSCREEN", full)) theme::setTestFullscreen(full);
        y += ui.rowH() + 4 * s;
        if (ui.checkbox("set_hints", x, y, std::fmin(iw, 260 * s), "SHOW TEST HINTS (ESC = EDITOR...)", hints)) theme::setShowTestHints(hints);
        y += ui.rowH() + 4 * s;
        ui.label(x, y, "F11 switches fullscreen any time. The hints show for a few seconds; hold Tab to see them again.", theme::dim);
        y += 20 * s;
    }
    ui.label(x, y, "GRAPHICS", theme::accent);
    y += 12 * s;
    {
        bool high = theme::graphicsHigh();
        if (ui.checkbox("set_gfx", x, y, std::fmin(iw, 300 * s), "HIGH QUALITY (BLOOM, REFLECTIONS, SOFT CORNERS)", high)) {
            theme::setGraphicsHigh(high);
            Renderer::highQuality = high;
        }
        y += ui.rowH() + 4 * s;
        ui.label(x, y, "Turn it off on a slow computer: the game runs faster and looks simpler.", theme::dim);
        y += 20 * s;
    }
    ui.clearClip();
    float content = y + scroll - y0;
    scroll = std::max(0.0f, std::min(scroll, std::max(0.0f, content - h + 10 * s)));
}

} // namespace settingsui

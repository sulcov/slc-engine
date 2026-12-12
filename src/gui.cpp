#include "gui.h"
#include <algorithm>
#include <cmath>

namespace gui {

static void place(const Scene& s, int parent, const Rect& area, Layout& out) {
    for (int id : s.children(parent)) {
        const Entity* e = s.find(id);
        if (!e || !e->isGui() || !e->visible) continue;
        Rect r;
        r.w = std::max(0.0f, e->gsize.sx * area.w + e->gsize.ox);
        r.h = std::max(0.0f, e->gsize.sy * area.h + e->gsize.oy);
        r.x = area.x + e->gpos.sx * area.w + e->gpos.ox - e->anchor.x * r.w;
        r.y = area.y + e->gpos.sy * area.h + e->gpos.oy - e->anchor.y * r.h;
        // whole pixels keep the pixel font sharp
        r.x = std::floor(r.x + 0.5f);
        r.y = std::floor(r.y + 0.5f);
        r.w = std::floor(r.w + 0.5f);
        r.h = std::floor(r.h + 0.5f);
        out.rects[id] = r;
        out.order.push_back(id);
        place(s, id, r, out);
    }
}

void layout(const Scene& s, const Rect& screen, Layout& out) {
    out.rects.clear();
    out.order.clear();
    out.screen = screen;
    place(s, GUI_SERVICE, screen, out);
}

std::vector<std::string> wrapText(const std::string& text, float width, float size) {
    std::vector<std::string> lines;
    int maxChars = std::max(1, (int)((width + size) / (6 * size)));
    size_t start = 0;
    while (start <= text.size()) {
        size_t nl = text.find('\n', start);
        std::string para = text.substr(start, nl == std::string::npos ? std::string::npos : nl - start);
        // break the paragraph at spaces
        std::string line;
        size_t i = 0;
        while (i <= para.size()) {
            size_t sp = para.find(' ', i);
            std::string word = para.substr(i, sp == std::string::npos ? std::string::npos : sp - i);
            std::string tryLine = line.empty() ? word : line + " " + word;
            if ((int)tryLine.size() <= maxChars || line.empty()) {
                line = tryLine;
                while ((int)line.size() > maxChars) {  // one very long word
                    lines.push_back(line.substr(0, (size_t)maxChars));
                    line.erase(0, (size_t)maxChars);
                }
            } else {
                lines.push_back(line);
                line = word;
            }
            if (sp == std::string::npos) break;
            i = sp + 1;
        }
        lines.push_back(line);
        if (nl == std::string::npos) break;
        start = nl + 1;
    }
    return lines;
}

static vec3 mixc(const vec3& a, const vec3& b, float t) { return a * (1 - t) + b * t; }

void draw(Renderer& r, const Scene& s, const Layout& l, int hover, int pressed) {
    for (int id : l.order) {
        const Entity* e = s.find(id);
        auto it = l.rects.find(id);
        if (!e || it == l.rects.end()) continue;
        const Rect& g = it->second;
        if (g.w <= 0 || g.h <= 0) continue;

        vec3 bg = e->color;
        if (e->kind == Kind::TextButton) {
            if (id == pressed) bg = bg * 0.75f;
            else if (id == hover) bg = mixc(bg, {1, 1, 1}, 0.18f);
        }
        float a = std::max(0.0f, std::min(1.0f, e->bgAlpha));
        if (e->kind == Kind::ImageLabel && !e->texture.empty()) {
            GLuint tex = r.texture(e->texture);
            int tw = 0, th = 0;
            Renderer::textureSize(tex, tw, th);
            if (tex) r.image2D(g.x, g.y, g.w, g.h, tex, 0, 0, a, e->color);  // stretched, tinted by Color
            else r.rect2D(g.x, g.y, g.w, g.h, {0.5f, 0.2f, 0.5f}, a);
        } else if (a > 0) {
            r.rect2D(g.x, g.y, g.w, g.h, bg, a);
        }
        if (e->border > 0) {
            float b = std::min(e->border, std::min(g.w, g.h) * 0.5f);
            r.rect2D(g.x, g.y, g.w, b, e->borderColor);
            r.rect2D(g.x, g.y + g.h - b, g.w, b, e->borderColor);
            r.rect2D(g.x, g.y + b, b, g.h - 2 * b, e->borderColor);
            r.rect2D(g.x + g.w - b, g.y + b, b, g.h - 2 * b, e->borderColor);
        }
        if ((e->kind == Kind::TextLabel || e->kind == Kind::TextButton) && !e->text.empty()) {
            float size = (float)std::max(1, e->textSize);
            float pad = std::min(6.0f, g.w * 0.1f);
            std::vector<std::string> lines = wrapText(e->text, g.w - 2 * pad, size);
            float lineH = 9 * size;
            float total = lines.size() * lineH - 2 * size;
            float y = g.y + (g.h - total) * 0.5f;
            for (const std::string& ln : lines) {
                float w = Renderer::textWidth(ln.c_str(), size);
                float x = e->align == 0 ? g.x + pad : e->align == 2 ? g.x + g.w - pad - w : g.x + (g.w - w) * 0.5f;
                r.text2D(std::floor(x + 0.5f), std::floor(y + 0.5f), size, ln.c_str(), e->textColor);
                y += lineH;
            }
        }
    }
}

int hit(const Scene& s, const Layout& l, float x, float y, bool buttonsOnly) {
    for (auto it = l.order.rbegin(); it != l.order.rend(); ++it) {
        auto r = l.rects.find(*it);
        if (r == l.rects.end() || !r->second.contains(x, y)) continue;
        const Entity* e = s.find(*it);
        if (!e) continue;
        if (!buttonsOnly) return *it;
        if (e->kind == Kind::TextButton) return *it;
        // a fully transparent element without text doesn't block clicks
        bool blocks = e->bgAlpha > 0.01f || (e->kind == Kind::ImageLabel && !e->texture.empty());
        if (blocks) return 0;
    }
    return 0;
}

} // namespace gui

#include "gui.h"
#include "gl.h"
#include <algorithm>
#include <cmath>

namespace gui {

Xf Xf::inverse() const {
    float det = a * d - b * c;
    if (std::fabs(det) < 1e-12f) return Xf();
    Xf r;
    r.a = d / det; r.b = -b / det; r.c = -c / det; r.d = a / det;
    r.tx = -(r.a * tx + r.c * ty);
    r.ty = -(r.b * tx + r.d * ty);
    return r;
}

Xf Xf::operator*(const Xf& o) const {
    Xf r;
    r.a = a * o.a + c * o.b;
    r.b = b * o.a + d * o.b;
    r.c = a * o.c + c * o.d;
    r.d = b * o.c + d * o.d;
    r.tx = a * o.tx + c * o.ty + tx;
    r.ty = b * o.tx + d * o.ty + ty;
    return r;
}

static Rect screenBox(const Rect& r, const Xf& xf) {
    float xs[4], ys[4];
    xf.apply(r.x, r.y, xs[0], ys[0]);
    xf.apply(r.x + r.w, r.y, xs[1], ys[1]);
    xf.apply(r.x, r.y + r.h, xs[2], ys[2]);
    xf.apply(r.x + r.w, r.y + r.h, xs[3], ys[3]);
    float x0 = std::min({xs[0], xs[1], xs[2], xs[3]}), x1 = std::max({xs[0], xs[1], xs[2], xs[3]});
    float y0 = std::min({ys[0], ys[1], ys[2], ys[3]}), y1 = std::max({ys[0], ys[1], ys[2], ys[3]});
    return {x0, y0, x1 - x0, y1 - y0};
}

static Rect intersect(const Rect& a, const Rect& b) {
    float x0 = std::max(a.x, b.x), y0 = std::max(a.y, b.y);
    float x1 = std::min(a.x + a.w, b.x + b.w), y1 = std::min(a.y + a.h, b.y + b.h);
    return {x0, y0, std::max(0.0f, x1 - x0), std::max(0.0f, y1 - y0)};
}

static void place(const Scene& s, int parent, const Rect& area, const Xf& parentXf, const Rect& clip, bool clipped, Layout& out) {
    std::vector<int> kids;
    for (int id : s.children(parent)) {
        const Entity* e = s.find(id);
        if (e && e->isGui() && e->visible) kids.push_back(id);
    }
    std::stable_sort(kids.begin(), kids.end(), [&](int p, int q) { return s.find(p)->zindex < s.find(q)->zindex; });
    for (int id : kids) {
        const Entity* e = s.find(id);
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
        Node n;
        n.xf = parentXf;
        if (e->grot != 0) {
            float cx = r.x + r.w * 0.5f, cy = r.y + r.h * 0.5f;
            float an = e->grot * 3.14159265f / 180.0f, co = std::cos(an), si = std::sin(an);
            Xf rot{co, si, -si, co, cx - co * cx + si * cy, cy - si * cx - co * cy};   // turn around the centre (clockwise on screen)
            n.xf = parentXf * rot;
        }
        n.clip = clip;
        n.clipped = clipped;
        out.rects[id] = r;
        size_t index = out.order.size();
        out.order.push_back(id);
        // the children: cut off at the edges, moved up by the scroll
        Rect inner = clip;
        bool innerClipped = clipped;
        if (e->clipChildren || e->scrollable) {
            Rect box = screenBox(r, n.xf);
            inner = clipped ? intersect(clip, box) : box;
            innerClipped = true;
        }
        Rect area2 = r;
        area2.y -= e->scrollable ? e->scrollY : 0;
        out.nodes[id] = n;
        place(s, id, area2, n.xf, inner, innerClipped, out);
        // how tall the content is
        float bottom = 0;
        for (int c : s.children(id)) {
            auto it = out.rects.find(c);
            if (it != out.rects.end()) bottom = std::max(bottom, it->second.y + it->second.h - area2.y);
        }
        Node& me = out.nodes[id];
        me.contentH = bottom;
        me.end = (int)out.order.size();
        (void)index;
    }
}

void layout(const Scene& s, const Rect& screen, Layout& out) {
    out.rects.clear();
    out.nodes.clear();
    out.order.clear();
    out.screen = screen;
    place(s, GUI_SERVICE, screen, Xf(), screen, false, out);
}

// ---------------------------------------------------------------- text

static size_t utf8Len(unsigned char c) { return c < 0x80 ? 1 : c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1; }

std::vector<std::string> wrapText(const std::string& text, float width, float size, int font) {
    std::vector<std::string> lines;
    auto w = [&](const std::string& t) { return Renderer::textWidthFont(t.c_str(), size, font); };
    size_t start = 0;
    while (start <= text.size()) {
        size_t nl = text.find('\n', start);
        std::string para = text.substr(start, nl == std::string::npos ? std::string::npos : nl - start);
        std::string line;
        size_t i = 0;
        while (i <= para.size()) {
            size_t sp = para.find(' ', i);
            std::string word = para.substr(i, sp == std::string::npos ? std::string::npos : sp - i);
            std::string tryLine = line.empty() ? word : line + " " + word;
            if (w(tryLine) <= width + 0.5f || line.empty()) {
                line = tryLine;
                // one very long word: break it where it doesn't fit
                while (w(line) > width + 0.5f && line.size() > 1) {
                    size_t cut = 0, k = 0;
                    while (k < line.size()) {
                        size_t n = utf8Len((unsigned char)line[k]);
                        if (cut > 0 && w(line.substr(0, k + n)) > width + 0.5f) break;
                        k += n;
                        cut = k;
                    }
                    if (cut == 0 || cut >= line.size()) break;
                    lines.push_back(line.substr(0, cut));
                    line.erase(0, cut);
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

// ---------------------------------------------------------------- drawing

static vec3 mixc(const vec3& a, const vec3& b, float t) { return a * (1 - t) + b * t; }

void draw(Renderer& r, const Scene& s, const Layout& l, const DrawState& st) {
    bool scissor = false;
    for (int id : l.order) {
        const Entity* e = s.find(id);
        auto it = l.rects.find(id);
        auto nt = l.nodes.find(id);
        if (!e || it == l.rects.end() || nt == l.nodes.end()) continue;
        const Rect& g = it->second;
        const Node& node = nt->second;
        if (g.w <= 0 || g.h <= 0) continue;
        // cut off by a parent (and by the editor's view)
        Rect c = node.clip;
        bool cut = node.clipped;
        if (st.baseClip) { c = cut ? intersect(c, *st.baseClip) : *st.baseClip; cut = true; }
        if (cut) {
            if (c.w <= 0 || c.h <= 0) continue;
            glEnable(GL_SCISSOR_TEST);
            glScissor((GLint)std::floor(c.x), (GLint)std::floor(st.windowH - c.y - c.h), (GLsizei)std::ceil(c.w), (GLsizei)std::ceil(c.h));
            scissor = true;
        } else if (scissor) {
            glDisable(GL_SCISSOR_TEST);
            scissor = false;
        }
        r.setTransform2D(node.xf.a, node.xf.b, node.xf.c, node.xf.d, node.xf.tx, node.xf.ty);

        vec3 bg = e->color;
        if (e->kind == Kind::TextButton) {
            if (id == st.pressed) bg = bg * 0.75f;
            else if (id == st.hover) bg = mixc(bg, {1, 1, 1}, 0.18f);
        }
        float a = std::max(0.0f, std::min(1.0f, e->bgAlpha));
        if (e->kind == Kind::ImageLabel && !e->texture.empty()) {
            GLuint tex = r.texture(e->texture);
            if (tex) r.image2D(g.x, g.y, g.w, g.h, tex, 0, 0, a, e->color);  // stretched, tinted by Color
            else r.rect2D(g.x, g.y, g.w, g.h, {0.5f, 0.2f, 0.5f}, a);
        } else if (a > 0) {
            r.rect2D(g.x, g.y, g.w, g.h, bg, a);
        }
        bool focused = e->kind == Kind::TextBox && id == st.focus;
        float bw = e->border;
        vec3 bc = e->borderColor;
        if (focused) { bw = std::max(bw, 2.0f); bc = mixc(bc, {1, 1, 1}, 0.25f); }
        if (bw > 0) {
            float b = std::min(bw, std::min(g.w, g.h) * 0.5f);
            r.rect2D(g.x, g.y, g.w, b, bc);
            r.rect2D(g.x, g.y + g.h - b, g.w, b, bc);
            r.rect2D(g.x, g.y + b, b, g.h - 2 * b, bc);
            r.rect2D(g.x + g.w - b, g.y + b, b, g.h - 2 * b, bc);
        }
        if (e->hasText()) {
            float size = e->font == 0 ? std::max(1.0f, std::round(e->textSize)) : std::max(0.5f, e->textSize);
            float pad = std::min(e->kind == Kind::TextBox ? 8.0f : 6.0f, g.w * 0.1f);
            bool placeholder = e->kind == Kind::TextBox && e->text.empty() && !e->placeholder.empty();
            const std::string& shown = placeholder ? e->placeholder : e->text;
            vec3 col = placeholder ? mixc(e->textColor, bg, 0.55f) : e->textColor;
            std::vector<std::string> lines = e->kind == Kind::TextBox ? std::vector<std::string>{shown}
                                                                     : wrapText(shown, g.w - 2 * pad, size, e->font);
            float lineH = 9 * size;
            float total = lines.size() * lineH - 2 * size;
            float y = g.y + (g.h - total) * 0.5f;
            float caretX = g.x + pad;
            for (const std::string& ln : lines) {
                float w = Renderer::textWidthFont(ln.c_str(), size, e->font);
                float x = e->align == 0 ? g.x + pad : e->align == 2 ? g.x + g.w - pad - w : g.x + (g.w - w) * 0.5f;
                if (e->kind == Kind::TextBox && w > g.w - 2 * pad) x = g.x + g.w - pad - w;   // long text: show its end
                if (!ln.empty() && e->textTransparency < 1.0f)
                    r.textFont2D(std::floor(x + 0.5f), std::floor(y + 0.5f), size, ln.c_str(), col, e->font, 1.0f - e->textTransparency);
                caretX = placeholder ? x : x + w;
                if (placeholder && e->align == 1) caretX = g.x + g.w * 0.5f;
                y += lineH;
            }
            if (focused && st.caret) {
                float cy = g.y + (g.h - total) * 0.5f - size;
                r.rect2D(std::floor(caretX + 1), std::floor(cy), std::max(1.0f, std::round(size * 0.6f)), std::floor(9 * size), e->textColor);
            }
        }
    }
    r.setTransform2D(1, 0, 0, 1, 0, 0);
    if (scissor) glDisable(GL_SCISSOR_TEST);
}

// ---------------------------------------------------------------- the mouse

bool takesMouse(const Entity& e) {
    if (e.mousePass) return false;
    if (e.kind == Kind::TextButton || e.kind == Kind::TextBox) return true;
    return e.bgAlpha > 0.01f || (e.kind == Kind::ImageLabel && !e.texture.empty());
}

void toLocal(const Layout& l, int id, float x, float y, float& lx, float& ly) {
    auto it = l.nodes.find(id);
    if (it == l.nodes.end()) { lx = x; ly = y; return; }
    it->second.xf.inverse().apply(x, y, lx, ly);
}

int hit(const Scene& s, const Layout& l, float x, float y, Hit mode) {
    for (auto it = l.order.rbegin(); it != l.order.rend(); ++it) {
        auto r = l.rects.find(*it);
        auto n = l.nodes.find(*it);
        if (r == l.rects.end() || n == l.nodes.end()) continue;
        if (n->second.clipped && !n->second.clip.contains(x, y)) continue;
        float lx, ly;
        n->second.xf.inverse().apply(x, y, lx, ly);
        if (!r->second.contains(lx, ly)) continue;
        const Entity* e = s.find(*it);
        if (!e) continue;
        if (mode == Hit::Any || takesMouse(*e)) return *it;
    }
    return 0;
}

} // namespace gui

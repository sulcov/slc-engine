// SLC Engine - GUI elements on top of the game: Frame, TextLabel, TextButton, ImageLabel
//
// Every element has a Position and a Size made of a fraction of its parent (scale) plus
// pixels (offset), and an AnchorPoint that says which point of the element sits at Position.
// Elements inside other elements are placed relative to them. Later elements draw on top.
#pragma once
#include "scene.h"
#include "renderer.h"
#include <unordered_map>
#include <vector>

namespace gui {

struct Rect {
    float x = 0, y = 0, w = 0, h = 0;
    bool contains(float px, float py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};

struct Layout {
    std::unordered_map<int, Rect> rects;   // every shown element
    std::vector<int> order;                // drawing order (parents before children)
    Rect screen;
};

// Places every visible element of the GUI service inside `screen`.
void layout(const Scene& s, const Rect& screen, Layout& out);

// Draws them. `hover` / `pressed`: a button under the mouse / held down (0 = none).
void draw(Renderer& r, const Scene& s, const Layout& l, int hover, int pressed);

// The topmost element under the point (0 = none). With `buttonsOnly`, only TextButtons count,
// but other elements on top still block the click.
int hit(const Scene& s, const Layout& l, float x, float y, bool buttonsOnly);

// Text broken into lines that fit `width` pixels at the given size.
std::vector<std::string> wrapText(const std::string& text, float width, float size);

} // namespace gui

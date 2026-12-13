// SLC Engine - GUI elements on top of the game: Frame, TextLabel, TextButton, TextBox, ImageLabel
//
// Every element has a Position and a Size made of a fraction of its parent (scale) plus
// pixels (offset), and an AnchorPoint that says which point of the element sits at Position.
// Elements inside other elements are placed relative to them. Among brothers and sisters, a higher
// ZIndex draws on top; with the same ZIndex, later ones draw on top. Rotation turns an element and
// everything inside it around its centre. ClipChildren / Scrollable cut children off at the edges.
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

// 2D transform: x' = a*x + c*y + tx, y' = b*x + d*y + ty
struct Xf {
    float a = 1, b = 0, c = 0, d = 1, tx = 0, ty = 0;
    bool identity() const { return a == 1 && b == 0 && c == 0 && d == 1 && tx == 0 && ty == 0; }
    void apply(float x, float y, float& ox, float& oy) const { ox = a * x + c * y + tx; oy = b * x + d * y + ty; }
    Xf inverse() const;
    Xf operator*(const Xf& o) const;   // this after o
};

struct Node {
    Xf xf;                   // the element's own rect -> screen
    Rect clip;               // screen area it is cut to
    bool clipped = false;
    int end = 0;             // index in Layout::order after its last descendant
    float contentH = 0;      // how tall its children are (for scrolling)
};

struct Layout {
    std::unordered_map<int, Rect> rects;   // every shown element (before its rotation; screen pixels when nothing is turned)
    std::unordered_map<int, Node> nodes;
    std::vector<int> order;                // drawing order (parents before children)
    Rect screen;
};

// Places every visible element of the GUI service inside `screen`.
void layout(const Scene& s, const Rect& screen, Layout& out);

struct DrawState {
    int hover = 0, pressed = 0;   // a button under the mouse / held down
    int focus = 0;                // the TextBox being typed in
    bool caret = false;           // its cursor blinks
    const Rect* baseClip = nullptr;
    int windowH = 0;              // for cutting off (scissor)
};
void draw(Renderer& r, const Scene& s, const Layout& l, const DrawState& st);

enum class Hit {
    Any,       // the topmost element under the point
    Mouse,     // the topmost element that takes the mouse (not MousePassThrough, not fully see-through)
};
int hit(const Scene& s, const Layout& l, float x, float y, Hit mode);

// does this element take the mouse (MouseDown, Clicked...)? See-through elements without an image let it through.
bool takesMouse(const Entity& e);

// the point in the element's own (unturned) frame
void toLocal(const Layout& l, int id, float x, float y, float& lx, float& ly);

// Text broken into lines that fit `width` pixels at the given size and font.
std::vector<std::string> wrapText(const std::string& text, float width, float size, int font = 0);

} // namespace gui

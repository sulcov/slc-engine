#include "codeedit.h"
#include "script.h"
#include <algorithm>
#include <cctype>
#include <cstdio>

namespace {

// syntax colors: bright ones for dark themes, deeper ones for light themes
#define C_KEYWORD (theme::light ? vec3{0.55f, 0.20f, 0.75f} : vec3{0.80f, 0.52f, 0.98f})
#define C_BUILTIN (theme::light ? vec3{0.05f, 0.45f, 0.65f} : vec3{0.40f, 0.82f, 0.98f})
#define C_STRING  (theme::light ? vec3{0.70f, 0.35f, 0.05f} : vec3{0.98f, 0.70f, 0.40f})
#define C_NUMBER  (theme::light ? vec3{0.15f, 0.52f, 0.15f} : vec3{0.62f, 0.90f, 0.52f})
#define C_COMMENT (theme::light ? vec3{0.45f, 0.50f, 0.45f} : vec3{0.47f, 0.55f, 0.47f})
#define C_CALL    (theme::light ? vec3{0.55f, 0.42f, 0.00f} : vec3{0.98f, 0.90f, 0.55f})
#define C_TEXT    (theme::text)

bool isKeyword(const std::string& w) {
    static const char* k[] = {"and", "break", "continue", "do", "else", "elseif", "end", "false", "for", "function",
                              "if", "in", "local", "nil", "not", "or", "return", "then", "true", "while", "self"};
    for (const char* x : k) if (w == x) return true;
    return false;
}

bool isBuiltin(const std::string& w) {
    static const char* k[] = {"game", "script", "workspace", "print", "after", "every", "message", "new", "Vector",
                              "Color", "rgb", "math", "tostring", "tonumber", "type", "time", "error", "wait"};
    for (const char* x : k) if (w == x) return true;
    return false;
}

bool wordChar(char c) { return std::isalnum((unsigned char)c) || c == '_'; }

int leadingSpaces(const std::string& s) {
    int n = 0;
    while (n < (int)s.size() && s[n] == ' ') ++n;
    return n;
}

} // namespace

// ---------------------------------------------------------------- text

void CodeEditor::open(int id, const std::string& t) {
    scriptId = id;
    setText(t);
    undoStack.clear();
    redoStack.clear();
    cl = cc = al = ac = 0;
    sel = false;
    scrollX = scrollY = 0;
    focused = true;
}

void CodeEditor::close() {
    scriptId = 0;
    focused = false;
    dragging = false;
}

std::string CodeEditor::text() const {
    std::string s;
    for (size_t i = 0; i < lines.size(); ++i) {
        s += lines[i];
        if (i + 1 < lines.size()) s += '\n';
    }
    if (!s.empty() && s.back() != '\n') s += '\n';
    return s;
}

void CodeEditor::setText(const std::string& t) {
    lines.clear();
    size_t st = 0;
    while (true) {
        size_t nl = t.find('\n', st);
        std::string ln = t.substr(st, nl == std::string::npos ? std::string::npos : nl - st);
        if (!ln.empty() && ln.back() == '\r') ln.pop_back();
        // tabs become 4 spaces
        std::string out;
        for (char c : ln) {
            if (c == '\t') out += "    ";
            else out += c;
        }
        lines.push_back(out);
        if (nl == std::string::npos) break;
        st = nl + 1;
    }
    if (lines.size() > 1 && lines.back().empty()) lines.pop_back();  // the trailing newline
    if (lines.empty()) lines.push_back("");
    normalize(cl, cc);
    normalize(al, ac);
    needCheck = true;
    runtimeErr = false;   // an old error from the game doesn't belong to new text
    errLine = 0;
    errMsg.clear();
}

void CodeEditor::goToLine(int line) {
    cl = std::max(0, std::min(line - 1, (int)lines.size() - 1));
    cc = leadingSpaces(lines[cl]);
    sel = false;
    scrollY = -1;  // ensureVisible centers it on the next frame
}

void CodeEditor::markRuntimeError(int line, const std::string& msg) {
    errLine = line;
    errMsg = msg;
    runtimeErr = true;
}

void CodeEditor::normalize(int& l, int& c) const {
    l = std::max(0, std::min(l, (int)lines.size() - 1));
    c = std::max(0, std::min(c, (int)lines[l].size()));
}

void CodeEditor::pushUndo(int kind, double clock) {
    // typing within a second counts as one step
    if ((kind == 1 || kind == 3) && lastEditKind == kind && clock - lastEditTime < 1.0 && !undoStack.empty()) {
        lastEditTime = clock;
        return;
    }
    undoStack.push_back({text(), cl, cc});
    if (undoStack.size() > 300) undoStack.erase(undoStack.begin());
    redoStack.clear();
    lastEditKind = kind;
    lastEditTime = clock;
}

void CodeEditor::undo() {
    if (undoStack.empty()) return;
    redoStack.push_back({text(), cl, cc});
    Snap s = undoStack.back();
    undoStack.pop_back();
    setText(s.text);
    cl = s.cl;
    cc = s.cc;
    normalize(cl, cc);
    sel = false;
    lastEditKind = 0;
}

void CodeEditor::redo() {
    if (redoStack.empty()) return;
    undoStack.push_back({text(), cl, cc});
    Snap s = redoStack.back();
    redoStack.pop_back();
    setText(s.text);
    cl = s.cl;
    cc = s.cc;
    normalize(cl, cc);
    sel = false;
    lastEditKind = 0;
}

void CodeEditor::selRange(int& l0, int& c0, int& l1, int& c1) const {
    int al = this->al, ac = this->ac;
    normalize(al, ac);  // never trust a stale anchor
    if (al < cl || (al == cl && ac < cc)) { l0 = al; c0 = ac; l1 = cl; c1 = cc; }
    else { l0 = cl; c0 = cc; l1 = al; c1 = ac; }
}

std::string CodeEditor::selectedText() const {
    if (!hasSelection()) return "";
    int l0, c0, l1, c1;
    selRange(l0, c0, l1, c1);
    if (l0 == l1) return lines[l0].substr(c0, c1 - c0);
    std::string s = lines[l0].substr(c0) + "\n";
    for (int l = l0 + 1; l < l1; ++l) s += lines[l] + "\n";
    return s + lines[l1].substr(0, c1);
}

void CodeEditor::deleteSelection() {
    if (!hasSelection()) { sel = false; return; }
    int l0, c0, l1, c1;
    selRange(l0, c0, l1, c1);
    sel = false;
    if (l0 == l1 && c0 == c1) return;
    lines[l0] = lines[l0].substr(0, c0) + lines[l1].substr(c1);
    lines.erase(lines.begin() + l0 + 1, lines.begin() + l1 + 1);
    cl = l0;
    cc = c0;
    sel = false;
}

void CodeEditor::insert(const std::string& t) {
    deleteSelection();
    std::string rest = lines[cl].substr(cc);
    lines[cl] = lines[cl].substr(0, cc);
    for (char ch : t) {
        if (ch == '\r') continue;
        if (ch == '\n') {
            lines.insert(lines.begin() + cl + 1, "");
            ++cl;
            cc = 0;
        } else if (ch == '\t') {
            lines[cl] += "    ";
            cc += 4;
        } else if (ch >= 32 && ch < 127) {
            lines[cl] += ch;
            ++cc;
        }
    }
    lines[cl] += rest;
    needCheck = true;
}

void CodeEditor::backspace() {
    if (hasSelection()) { deleteSelection(); return; }
    sel = false;
    if (cc > 0) {
        // in the indentation, remove back to the previous tab stop
        int lead = leadingSpaces(lines[cl]);
        int n = 1;
        if (cc <= lead) n = ((cc - 1) % 4) + 1;
        lines[cl].erase(cc - n, n);
        cc -= n;
    } else if (cl > 0) {
        cc = (int)lines[cl - 1].size();
        lines[cl - 1] += lines[cl];
        lines.erase(lines.begin() + cl);
        --cl;
    }
}

void CodeEditor::del() {
    if (hasSelection()) { deleteSelection(); return; }
    sel = false;
    if (cc < (int)lines[cl].size()) lines[cl].erase(cc, 1);
    else if (cl + 1 < (int)lines.size()) {
        lines[cl] += lines[cl + 1];
        lines.erase(lines.begin() + cl + 1);
    }
}

// How many blocks a line opens minus how many it closes ("if x then" = 1, "end)" = -1, "f(function() x() end)" = 0).
static int blockBalance(const std::string& ln) {
    int bal = 0;
    size_t i = 0;
    bool first = true;
    while (i < ln.size()) {
        char c = ln[i];
        if (c == '-' && i + 1 < ln.size() && ln[i + 1] == '-') break;  // comment
        if (c == '"' || c == '\'') {
            size_t e = i + 1;
            while (e < ln.size() && ln[e] != c) { if (ln[e] == '\\') ++e; ++e; }
            i = e + 1;
            first = false;
            continue;
        }
        if (wordChar(c)) {
            size_t e = i;
            while (e < ln.size() && wordChar(ln[e])) ++e;
            std::string w = ln.substr(i, e - i);
            if (w == "then" || w == "do" || w == "function") ++bal;
            else if (w == "end") --bal;
            else if ((w == "else" || w == "elseif") && first) ++bal;  // "else" closes and reopens
            if (w == "elseif" && first) --bal;                          // ... its "then" opens again
            first = false;
            i = e;
            continue;
        }
        if (c == '{' || c == '[') ++bal;
        if (c == '}' || c == ']') --bal;
        if (c != ' ') first = false;
        ++i;
    }
    return bal;
}

void CodeEditor::newline() {
    deleteSelection();
    std::string before = lines[cl].substr(0, cc);
    int indent = leadingSpaces(lines[cl]);
    if (indent > cc) indent = cc;
    // one level deeper after a line that opens a block
    std::string pad((size_t)indent + (blockBalance(before) > 0 ? 4 : 0), ' ');
    insert("\n" + pad);
}

// typing "end", "else", "elseif", "}" or "]" at the start of a line moves it one level out
void CodeEditor::electricDedent() {
    std::string& ln = lines[cl];
    int lead = leadingSpaces(ln);
    if (lead < 4 || cc != (int)ln.size()) return;
    std::string w = ln.substr(lead);
    if (w != "end" && w != "else" && w != "}" && w != "]") return;
    // only if the line above is indented deeper or equal (we are closing its block)
    int above = cl > 0 ? leadingSpaces(lines[cl - 1]) : 0;
    if (cl > 0 && lines[cl - 1].find_first_not_of(' ') == std::string::npos) above = lead;
    if (above < lead) return;
    ln.erase(0, 4);
    cc -= 4;
}

void CodeEditor::indentLines(bool out) {
    int l0 = cl, l1 = cl, c0 = cc, c1 = cc;
    if (hasSelection()) selRange(l0, c0, l1, c1);
    if (hasSelection() && c1 == 0 && l1 > l0) --l1;
    normalize(al, ac);
    for (int l = l0; l <= l1; ++l) {
        if (out) {
            int n = std::min(4, leadingSpaces(lines[l]));
            lines[l].erase(0, n);
            if (l == cl) cc = std::max(0, cc - n);
            if (l == al) ac = std::max(0, ac - n);
        } else {
            lines[l].insert(0, "    ");
            if (l == cl) cc += 4;
            if (l == al && sel) ac += 4;
        }
    }
    needCheck = true;
}

void CodeEditor::moveTo(int l, int c, bool extend) {
    if (extend && !sel) { sel = true; al = cl; ac = cc; }
    if (!extend) sel = false;
    cl = l;
    cc = c;
    normalize(cl, cc);
}

void CodeEditor::wordLeft(bool extend) {
    int l = cl, c = cc;
    if (c == 0 && l > 0) { --l; c = (int)lines[l].size(); }
    else {
        while (c > 0 && lines[l][c - 1] == ' ') --c;
        if (c > 0 && wordChar(lines[l][c - 1])) while (c > 0 && wordChar(lines[l][c - 1])) --c;
        else if (c > 0) --c;
    }
    moveTo(l, c, extend);
}

void CodeEditor::wordRight(bool extend) {
    int l = cl, c = cc;
    int n = (int)lines[l].size();
    if (c >= n && l + 1 < (int)lines.size()) { ++l; c = 0; }
    else {
        if (c < n && wordChar(lines[l][c])) while (c < n && wordChar(lines[l][c])) ++c;
        else if (c < n) ++c;
        while (c < n && lines[l][c] == ' ') ++c;
    }
    moveTo(l, c, extend);
}

void CodeEditor::selectWord() {
    const std::string& s = lines[cl];
    int a = cc, b = cc;
    while (a > 0 && wordChar(s[a - 1])) --a;
    while (b < (int)s.size() && wordChar(s[b])) ++b;
    sel = true;
    al = cl;
    ac = a;
    cc = b;
}

void CodeEditor::ensureVisible(float viewH, float viewW, float lineH, float charW) {
    float cy = cl * lineH;
    if (scrollY < 0) scrollY = std::max(0.0f, cy - viewH * 0.4f);  // goToLine: center
    if (cy < scrollY) scrollY = cy;
    if (cy + lineH > scrollY + viewH) scrollY = cy + lineH - viewH;
    float cx = cc * charW;
    if (cx < scrollX) scrollX = std::max(0.0f, cx - charW * 8);
    if (cx > scrollX + viewW - charW * 2) scrollX = cx - viewW + charW * 8;
}

// ---------------------------------------------------------------- drawing and input

bool CodeEditor::frame(UI& ui, const plat::Input& in, float x0, float y0, float w, float h, double clock) {
    if (!isOpen()) return false;
    float s = ui.s;
    float cw = 6 * s, lh = 10 * s;
    float statusH = ui.rowH();
    float gutter = 6 * cw;
    float tx = x0 + gutter + 4 * s, ty = y0 + 3 * s;
    float viewH = h - statusH - 3 * s, viewW = w - gutter - 6 * s;
    bool changed = false;
    std::string before = text();

    // --- mouse
    bool over = ui.mouseIn(x0, y0, w, h - statusH);
    auto posAt = [&](float mx, float my, int& l, int& c) {
        l = (int)((my - ty + scrollY) / lh);
        c = (int)((mx - tx + scrollX) / cw + 0.5f);
        normalize(l, c);
    };
    if (in.mousePressed[plat::MOUSE_LEFT]) {
        if (over) {
            focused = true;
            int l, c;
            posAt(in.mouseX, in.mouseY, l, c);
            bool dbl = l == lastClickLine && clock - lastClick < 0.35;
            moveTo(l, c, in.down[plat::KEY_SHIFT]);
            if (dbl) selectWord();
            else dragging = true;
            lastClick = clock;
            lastClickLine = l;
        } else {
            focused = false;
        }
    }
    if (dragging) {
        if (!in.mouseDown[plat::MOUSE_LEFT]) dragging = false;
        else {
            int l, c;
            posAt(in.mouseX, in.mouseY, l, c);
            if (l != cl || c != cc) moveTo(l, c, true);
        }
    }
    if (over && in.wheel != 0) scrollY -= in.wheel * lh * 3;

    // --- keyboard
    if (focused) {
        bool ctrl = in.down[plat::KEY_CTRL], shift = in.down[plat::KEY_SHIFT];
        bool moved = false;
        if (ctrl) {
            if (in.pressed[plat::KEY_A]) { sel = true; al = 0; ac = 0; cl = (int)lines.size() - 1; cc = (int)lines[cl].size(); }
            if (in.pressed[plat::KEY_C] && hasSelection()) plat::setClipboard(selectedText());
            if (in.pressed[plat::KEY_X] && hasSelection()) {
                plat::setClipboard(selectedText());
                pushUndo(2, clock);
                deleteSelection();
            }
            if (in.pressed[plat::KEY_V]) {
                std::string clip = plat::getClipboard();
                if (!clip.empty()) { pushUndo(2, clock); insert(clip); }
            }
            if (in.repeat[plat::KEY_Z]) { if (shift) redo(); else undo(); }
            if (in.repeat[plat::KEY_Y]) redo();
            if (in.pressed[plat::KEY_D]) {  // duplicate the line
                pushUndo(2, clock);
                lines.insert(lines.begin() + cl + 1, lines[cl]);
                ++cl;
                needCheck = true;
            }
            if (in.repeat[plat::KEY_LEFT]) { wordLeft(shift); moved = true; }
            if (in.repeat[plat::KEY_RIGHT]) { wordRight(shift); moved = true; }
            if (in.pressed[plat::KEY_HOME]) { moveTo(0, 0, shift); moved = true; }
            if (in.pressed[plat::KEY_END]) { moveTo((int)lines.size() - 1, 1 << 30, shift); moved = true; }
        } else {
            for (char ch : in.text) {
                if (ch == '\b') { pushUndo(3, clock); backspace(); }
                else { pushUndo(1, clock); insert(std::string(1, ch)); electricDedent(); }
            }
            if (in.repeat[plat::KEY_ENTER]) { pushUndo(2, clock); newline(); }
            if (in.repeat[plat::KEY_TAB]) {
                pushUndo(2, clock);
                if (shift || (hasSelection() && al != cl)) indentLines(shift);
                else insert(std::string((size_t)(4 - cc % 4), ' '));
            }
            if (in.repeat[plat::KEY_DELETE]) { pushUndo(3, clock); del(); }
            if (in.repeat[plat::KEY_LEFT]) {
                if (hasSelection() && !shift) { int l0, c0, l1, c1; selRange(l0, c0, l1, c1); moveTo(l0, c0, false); }
                else if (cc > 0) moveTo(cl, cc - 1, shift);
                else if (cl > 0) moveTo(cl - 1, (int)lines[cl - 1].size(), shift);
                moved = true;
            }
            if (in.repeat[plat::KEY_RIGHT]) {
                if (hasSelection() && !shift) { int l0, c0, l1, c1; selRange(l0, c0, l1, c1); moveTo(l1, c1, false); }
                else if (cc < (int)lines[cl].size()) moveTo(cl, cc + 1, shift);
                else if (cl + 1 < (int)lines.size()) moveTo(cl + 1, 0, shift);
                moved = true;
            }
            if (in.repeat[plat::KEY_UP]) { moveTo(cl - 1, cc, shift); moved = true; }
            if (in.repeat[plat::KEY_DOWN]) { moveTo(cl + 1, cc, shift); moved = true; }
            if (in.pressed[plat::KEY_HOME]) {
                int lead = leadingSpaces(lines[cl]);
                moveTo(cl, cc == lead ? 0 : lead, shift);  // smart home: first the indentation, then column 0
                moved = true;
            }
            if (in.pressed[plat::KEY_END]) { moveTo(cl, (int)lines[cl].size(), shift); moved = true; }
            if (in.pressed[plat::KEY_ESC]) sel = false;
        }
        normalize(cl, cc);
        std::string after = text();
        if (after != before) { changed = true; moved = true; changedAt = clock; runtimeErr = false; needCheck = true; }
        if (moved) ensureVisible(viewH, viewW, lh, cw);
    }
    if (scrollY < 0) ensureVisible(viewH, viewW, lh, cw);
    float maxScroll = std::max(0.0f, lines.size() * lh - viewH * 0.5f);
    scrollY = std::max(0.0f, std::min(scrollY, maxScroll));

    // --- live syntax check (a moment after typing stops)
    if (needCheck && clock - changedAt > 0.25) {
        needCheck = false;
        if (!runtimeErr) {
            errLine = 0;
            errMsg.clear();
            try { slc::parse(text()); }
            catch (const slc::ScriptError& e) { errLine = e.line; errMsg = e.msg; }
        }
    }

    // --- drawing
    ui.rect(x0, y0, w, h, theme::codeBg);
    ui.rect(x0, y0, gutter, h - statusH, theme::codeGutter);
    ui.setClip(x0, y0, w, h - statusH);
    int first = std::max(0, (int)(scrollY / lh));
    int last = std::min((int)lines.size() - 1, (int)((scrollY + viewH) / lh) + 1);

    // block comments: find the state at the first visible line
    bool inBlock = false;
    for (int l = 0; l < first; ++l) {
        const std::string& ln = lines[l];
        size_t p = 0;
        while (p < ln.size()) {
            if (inBlock) {
                size_t e = ln.find("]]", p);
                if (e == std::string::npos) { p = ln.size(); break; }
                inBlock = false;
                p = e + 2;
            } else {
                size_t q = ln.find_first_of("\"'-", p);
                if (q == std::string::npos) break;
                if (ln[q] == '-' && ln.compare(q, 4, "--[[") == 0) { inBlock = true; p = q + 4; }
                else if (ln[q] == '-' && ln.compare(q, 2, "--") == 0) break;
                else if (ln[q] == '"' || ln[q] == '\'') {
                    size_t e = ln.find(ln[q], q + 1);
                    p = e == std::string::npos ? ln.size() : e + 1;
                } else p = q + 1;
            }
        }
    }

    int l0 = 0, c0 = 0, l1 = 0, c1 = 0;
    bool hs = hasSelection();
    if (hs) selRange(l0, c0, l1, c1);
    for (int l = first; l <= last; ++l) {
        float ly = ty + l * lh - scrollY;
        const std::string& ln = lines[l];
        if (l == cl && focused) ui.rect(x0 + gutter, ly - s, w - gutter, lh, {0.14f, 0.15f, 0.18f});
        if (errLine == l + 1) ui.rect(x0 + gutter, ly - s, w - gutter, lh, {0.35f, 0.10f, 0.10f}, 0.55f);
        // selection
        if (hs && l >= l0 && l <= l1) {
            int a = l == l0 ? c0 : 0;
            int b = l == l1 ? c1 : (int)ln.size() + 1;
            ui.rect(tx + a * cw - scrollX, ly - s, (b - a) * cw, lh, theme::accent * 0.55f);
        }
        // line number
        char num[16];
        std::snprintf(num, sizeof(num), "%4d", l + 1);
        vec3 nc = errLine == l + 1 ? theme::danger : (l == cl ? theme::text : theme::dim * 0.8f);
        ui.label(x0 + s * 2, ly, num, nc);

        // tokens
        size_t p = 0;
        auto put = [&](size_t a, size_t b, const vec3& col) {
            if (b <= a) return;
            float px = tx + a * cw - scrollX;
            if (px > x0 + w || px + (b - a) * cw < tx) return;
            ui.label(px, ly, ln.substr(a, b - a).c_str(), col);
        };
        while (p < ln.size()) {
            if (inBlock) {
                size_t e = ln.find("]]", p);
                size_t end = e == std::string::npos ? ln.size() : e + 2;
                put(p, end, C_COMMENT);
                if (e != std::string::npos) inBlock = false;
                p = end;
                continue;
            }
            char c = ln[p];
            if (c == '-' && ln.compare(p, 4, "--[[") == 0) { inBlock = true; continue; }
            if (c == '-' && ln.compare(p, 2, "--") == 0) { put(p, ln.size(), C_COMMENT); break; }
            if (c == '"' || c == '\'') {
                size_t e = p + 1;
                while (e < ln.size() && ln[e] != c) { if (ln[e] == '\\') ++e; ++e; }
                e = std::min(e + 1, ln.size());
                put(p, e, C_STRING);
                p = e;
                continue;
            }
            if (std::isdigit((unsigned char)c)) {
                size_t e = p;
                while (e < ln.size() && (std::isalnum((unsigned char)ln[e]) || ln[e] == '.')) ++e;
                put(p, e, C_NUMBER);
                p = e;
                continue;
            }
            if (wordChar(c)) {
                size_t e = p;
                while (e < ln.size() && wordChar(ln[e])) ++e;
                std::string wd = ln.substr(p, e - p);
                size_t nx = e;
                while (nx < ln.size() && ln[nx] == ' ') ++nx;
                bool afterDot = p > 0 && (ln[p - 1] == '.' || ln[p - 1] == ':');
                vec3 col = C_TEXT;
                if (isKeyword(wd)) col = C_KEYWORD;
                else if (!afterDot && isBuiltin(wd)) col = C_BUILTIN;
                else if (nx < ln.size() && ln[nx] == '(') col = C_CALL;
                put(p, e, col);
                p = e;
                continue;
            }
            size_t e = p;
            while (e < ln.size() && !wordChar(ln[e]) && ln[e] != '"' && ln[e] != '\'' && ln.compare(e, 2, "--") != 0) ++e;
            if (e == p) e = p + 1;
            put(p, e, theme::dim * 1.15f);
            p = e;
        }
    }
    // cursor
    if (focused && std::fmod(clock, 1.0) < 0.6) {
        float px = tx + cc * cw - scrollX, py = ty + cl * lh - scrollY;
        ui.rect(px - s * 0.5f, py - s, s, lh, theme::text);
    }
    ui.clearClip();

    // status line
    float sy = y0 + h - statusH;
    ui.rect(x0, sy, w, statusH, theme::bgDark);
    char pos[48];
    std::snprintf(pos, sizeof(pos), "LN %d  COL %d", cl + 1, cc + 1);
    ui.label(x0 + w - ui.textW(pos) - 4 * s, sy + (statusH - ui.textH()) * 0.5f, pos, theme::dim);
    std::string msg;
    vec3 mc;
    if (errLine) {
        msg = (runtimeErr ? "RUNTIME ERROR, LINE " : "LINE ") + std::to_string(errLine) + ": " + errMsg;
        mc = theme::danger * 1.2f;
    } else {
        msg = needCheck ? "..." : "NO SYNTAX ERRORS";
        mc = theme::play;
    }
    float maxW = w - ui.textW(pos) - 16 * s;
    while (msg.size() > 4 && ui.textW(msg.c_str()) > maxW) msg = msg.substr(0, msg.size() - 3) + "..";
    ui.label(x0 + 4 * s, sy + (statusH - ui.textH()) * 0.5f, msg.c_str(), mc);
    ui.record("code", x0, y0, w, h);
    return changed;
}

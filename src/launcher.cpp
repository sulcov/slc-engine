#include "launcher.h"
#include "settingsui.h"
#include "claudeconnect.h"
#include "mcpstatus.h"
#include "platform.h"
#include "version.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>

namespace fs = std::filesystem;

// cards follow the theme
#define cardBg (theme::bg * 0.55f + theme::widget * 0.45f)
#define cardHover (theme::hover)
#define green (theme::play)
#define warn (theme::light ? vec3{0.78f, 0.48f, 0.02f} : vec3{0.95f, 0.70f, 0.30f})

// text that fits in `w` pixels (ends with ".." when cut)
static std::string fit(const UI& ui, const std::string& t, float w) {
    if (ui.textW(t.c_str()) <= w) return t;
    int n = (int)(w / (6 * ui.s)) - 2;
    if (n < 1) return "";
    return t.substr(0, (size_t)n) + "..";
}

static std::string lower(std::string s) {
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

// splits text into lines no wider than `chars` characters
static std::vector<std::string> wrap(const std::string& text, int chars) {
    std::vector<std::string> out;
    if (chars < 8) chars = 8;
    std::string line, word;
    auto flushWord = [&]() {
        if (word.empty()) return;
        while ((int)word.size() > chars) {  // very long words (links) are cut
            if (!line.empty()) { out.push_back(line); line.clear(); }
            out.push_back(word.substr(0, (size_t)chars));
            word.erase(0, (size_t)chars);
        }
        if (line.empty()) line = word;
        else if ((int)(line.size() + 1 + word.size()) <= chars) line += " " + word;
        else { out.push_back(line); line = word; }
        word.clear();
    };
    for (char c : text) {
        if (c == ' ') flushWord();
        else word += c;
    }
    flushWord();
    if (!line.empty()) out.push_back(line);
    if (out.empty()) out.push_back("");
    return out;
}

// GitHub release notes (Markdown) -> plain ASCII text the engine font can show
static std::string plain(const std::string& md) {
    std::string out;
    for (size_t i = 0; i < md.size(); ++i) {
        unsigned char c = (unsigned char)md[i];
        if (c >= 0x80) continue;  // emoji and other symbols
        if (c == '*' || c == '`') continue;
        if (c == '[') {  // [text](link) -> text
            size_t close = md.find("](", i);
            size_t end = close == std::string::npos ? std::string::npos : md.find(')', close);
            size_t nl = md.find('\n', i);
            if (close != std::string::npos && end != std::string::npos && (nl == std::string::npos || end < nl)) {
                out += plain(md.substr(i + 1, close - i - 1));
                i = end;
                continue;
            }
        }
        out += (char)c;
    }
    // trim spaces left behind by removed emoji
    while (!out.empty() && out.back() == ' ') out.pop_back();
    size_t a = out.find_first_not_of(' ');
    return a == std::string::npos ? "" : out.substr(a);
}

void Launcher::init(Renderer* rr, Updater* u, project::Library* lib) {
    r = rr;
    updater = u;
    library = lib;
    refresh();
}

void Launcher::refresh() {
    list = library->list();
    for (const ProjectInfo& p : list) r->forgetTexture(project::thumbnailPath(p.folder));
}

void Launcher::openProject(int i) {
    if (i < 0 || i >= (int)list.size()) return;
    if (list[i].missing) {
        say("THE FOLDER OF THIS PROJECT WAS MOVED OR DELETED");
        return;
    }
    chosen = list[i];
    pending = Action::OpenProject;
}

void Launcher::openFromDisk() {
    std::vector<std::string> files;
    if (!plat::openFileDialog(files, 1) || files.empty()) return;
    fs::path p = fs::u8path(files[0]);
    std::error_code ec;
    fs::path folder = fs::is_directory(p, ec) ? p : p.parent_path();
    ProjectInfo info;
    if (!project::adopt(folder.u8string(), info)) {
        say("CAN'T OPEN THIS FOLDER AS A PROJECT");
        return;
    }
    // an .slc file that was picked becomes the main scene
    if (p.extension() == ".slc" && p.stem().u8string() != info.mainScene) {
        info.mainScene = p.stem().u8string();
        project::write(info);
    }
    library->add(info.folder);
    library->save();
    refresh();
    chosen = info;
    pending = Action::OpenProject;
}

Launcher::Action Launcher::frame(const plat::Input& in, float dt, int w, int h) {
    winW = w > 0 ? w : 1;
    winH = h > 0 ? h : 1;
    clock += dt;
    if (toastTime > 0) toastTime -= dt;
    ui.s = winH >= 1300 ? 3.0f : 2.0f;
    pending = Action::None;
    plat::setCursor(plat::CURSOR_ARROW);

    // a click outside an open menu closes it
    plat::Input input = in;
    if (menu.open) {
        bool inside = in.mouseX >= menu.x && in.mouseX < menu.x + menu.w && in.mouseY >= menu.y && in.mouseY < menu.y + menu.h;
        if ((in.mousePressed[plat::MOUSE_LEFT] || in.mousePressed[plat::MOUSE_RIGHT]) && !inside) {
            menu.open = false;
            input.mousePressed[plat::MOUSE_LEFT] = input.mousePressed[plat::MOUSE_RIGHT] = false;
        }
        if (in.pressed[plat::KEY_ESC]) menu.open = false;
    }

    r->clear(winW, winH, theme::bgDark);
    ui.begin(*r, input, winW, winH);
    if (menu.open) ui.setBlock(menu.x, menu.y, menu.w, menu.h);
    if (newOpen) ui.setBlock(0, 0, (float)winW, (float)winH);

    float s = ui.s;
    float side = 136 * s;
    drawSidebar(side);
    if (page == Page::Projects) drawProjects(side, 0, winW - side, (float)winH);
    else if (page == Page::WhatsNew) drawWhatsNew(side, 0, winW - side, (float)winH);
    else if (page == Page::Claude) drawClaude(side, 0, winW - side, (float)winH);
    else drawSettings(side, 0, winW - side, (float)winH);

    ui.clearBlock();
    if (menu.open) drawMenu();
    if (newOpen) drawNewDialog();

    if (toastTime > 0) {
        float a = std::min(1.0f, toastTime);
        float tw = ui.textW(toast.c_str()) + 16 * s;
        float tx = side + (winW - side - tw) * 0.5f, ty = winH - 26 * s;
        ui.rect(tx, ty, tw, 16 * s, theme::header, 0.95f * a);
        ui.label(tx + 8 * s, ty + 4.5f * s, toast.c_str(), theme::text * a + theme::header * (1 - a));
    }
    ui.end();
    return pending;
}

// ---------------------------------------------------------------- sidebar

void Launcher::drawSidebar(float w) {
    float s = ui.s;
    ui.rect(0, 0, w, (float)winH, theme::bg);
    ui.rect(w - s * 0.5f, 0, s * 0.5f, (float)winH, theme::header);

    // logo: a small isometric cube + the name
    float lx = 12 * s, ly = 14 * s;
    ui.rect(lx, ly, 14 * s, 14 * s, theme::accent);
    ui.rect(lx + 3 * s, ly + 3 * s, 8 * s, 8 * s, theme::bg);
    ui.rect(lx + 5 * s, ly + 5 * s, 4 * s, 4 * s, theme::accent);
    ui.label(lx + 20 * s, ly - 1 * s, "SLC", theme::accent);
    ui.label(lx + 20 * s, ly + 8 * s, UI::nice("ENGINE").c_str(), theme::text);
    std::string ver = std::string("VERSION ") + SLC_VERSION;
    ui.label(12 * s, ly + 24 * s, ver.c_str(), theme::dim);

    float y = ly + 42 * s;
    float bh = 16 * s;
    if (ui.selectable("nav_projects", 6 * s, y, w - 12 * s, bh, "  PROJECTS", page == Page::Projects)) page = Page::Projects;
    y += bh + 2 * s;
    if (ui.selectable("nav_news", 6 * s, y, w - 12 * s, bh, "  WHAT'S NEW", page == Page::WhatsNew)) {
        page = Page::WhatsNew;
        if (updater->state() == Updater::State::Idle) updater->check();
    }
    y += bh + 2 * s;
    if (ui.selectable("nav_claude", 6 * s, y, w - 12 * s, bh, "  CLAUDE (AI)", page == Page::Claude)) {
        page = Page::Claude;
        claudeStatus = -1;
        claudeMsg.clear();
    }
    y += bh + 2 * s;
    if (ui.selectable("nav_settings", 6 * s, y, w - 12 * s, bh, "  SETTINGS", page == Page::Settings)) {
        page = Page::Settings;
        settingsScroll = 0;
    }
    // a light when Claude is connected right now (an MCP server is running)
    claudeLive += 1.0 / 60.0;
    if (claudeLive > 1.0) {
        claudeLive = 0;
        mcpstatus::Info inf = mcpstatus::read("");
        claudeOnline = inf.connected;
        claudeOnProject = inf.project;
    }
    {
        // the AI light: green = connected, red = not connected
        y += bh + 4 * s;
        const vec3 c = claudeOnline ? green : theme::danger;
        ui.rect(14 * s, y + 4 * s, 5 * s, 5 * s, c);
        ui.label(23 * s, y + 3 * s, claudeOnline ? UI::nice(UI::nice("AI CONNECTED").c_str()).c_str() : UI::nice("AI NOT CONNECTED").c_str(), c);
        if (claudeOnline && !claudeOnProject.empty()) ui.label(23 * s, y + 13 * s, fit(ui, claudeOnProject, w - 30 * s).c_str(), theme::dim);
        ui.record("claude_online", 6 * s, y, w - 12 * s, 20 * s);
    }

    // update box at the bottom
    float bw = w - 12 * s;
    float boxH = 58 * s;
    float bx = 6 * s, by = winH - boxH - 6 * s;
    ui.rect(bx, by, bw, boxH, theme::bgDark);
    ui.label(bx + 6 * s, by + 6 * s, UI::nice("UPDATES").c_str(), theme::dim);
    float ty = by + 18 * s;
    float btnY = by + boxH - 20 * s;
    using S = Updater::State;
    S st = updater->state();
    switch (st) {
        case S::Idle:
            ui.label(bx + 6 * s, ty, UI::nice("NOT CHECKED YET").c_str(), theme::text);
            if (ui.button("upd_check", bx + 6 * s, btnY, bw - 12 * s, 14 * s, "CHECK NOW")) updater->check();
            break;
        case S::Checking: {
            int dots = (int)(clock * 3) % 4;
            std::string t = "CHECKING" + std::string((size_t)dots, '.');
            ui.label(bx + 6 * s, ty, t.c_str(), theme::text);
            break;
        }
        case S::UpToDate:
            ui.label(bx + 6 * s, ty, UI::nice("UP TO DATE").c_str(), green);
            if (ui.button("upd_check", bx + 6 * s, btnY, bw - 12 * s, 14 * s, "CHECK AGAIN")) updater->check();
            break;
        case S::Available: {
            std::string t = "NEW: VERSION " + updater->latestVersion();
            ui.label(bx + 6 * s, ty, fit(ui, t, bw - 12 * s).c_str(), warn);
            if (ui.button("upd_now", bx + 6 * s, btnY, bw - 12 * s, 14 * s, "UPDATE NOW", true, &theme::accent)) updater->download();
            break;
        }
        case S::Downloading: {
            char buf[48];
            std::snprintf(buf, sizeof(buf), "DOWNLOADING %d%%", (int)(updater->progress() * 100));
            ui.label(bx + 6 * s, ty, buf, theme::text);
            ui.rect(bx + 6 * s, btnY + 4 * s, bw - 12 * s, 6 * s, theme::widget);
            ui.rect(bx + 6 * s, btnY + 4 * s, (bw - 12 * s) * updater->progress(), 6 * s, theme::accent);
            break;
        }
        case S::Downloaded:
            ui.label(bx + 6 * s, ty, UI::nice("READY TO INSTALL").c_str(), green);
            if (ui.button("upd_restart", bx + 6 * s, btnY, bw - 12 * s, 14 * s, "RESTART NOW", true, &theme::play)) {
                std::string err;
                if (updater->install(err)) quitAfterUpdate = true;
                else say(err);
            }
            break;
        case S::Failed: {
            ui.label(bx + 6 * s, ty, UI::nice("COULDN'T CHECK").c_str(), theme::danger);
            ui.label(bx + 6 * s, ty + 9 * s, fit(ui, updater->error(), bw - 12 * s).c_str(), theme::dim);
            if (ui.button("upd_check", bx + 6 * s, btnY, bw - 12 * s, 14 * s, "TRY AGAIN")) updater->check();
            break;
        }
    }
    ui.record("upd_box", bx, by, bw, boxH);
}

// ---------------------------------------------------------------- update banner

void Launcher::drawUpdateBanner(float x, float& y, float w) {
    if (updater->state() != Updater::State::Available) return;
    float s = ui.s;
    float h = 20 * s;
    ui.rect(x, y, w, h, theme::accent * 0.4f + theme::bgDark * 0.6f);
    std::string t = "SLC Engine " + updater->latestVersion() + " is available. You have " + SLC_VERSION + ".";
    ui.label(x + 8 * s, y + (h - ui.textH()) * 0.5f, t.c_str(), theme::text);
    float bw1 = ui.textW("UPDATE NOW") + 14 * s, bw2 = ui.textW("WHAT'S NEW") + 14 * s;
    float bx = x + w - bw1 - bw2 - 10 * s;
    if (ui.button("banner_news", bx, y + 3 * s, bw2, h - 6 * s, "WHAT'S NEW")) page = Page::WhatsNew;
    if (ui.button("banner_update", bx + bw2 + 4 * s, y + 3 * s, bw1, h - 6 * s, "UPDATE NOW", true, &theme::accent))
        updater->download();
    y += h + 8 * s;
}

// ---------------------------------------------------------------- projects page

void Launcher::drawProjects(float x0, float y0, float w, float h) {
    float s = ui.s;
    float m = 14 * s;
    float x = x0 + m, y = y0 + 12 * s, iw = w - 2 * m;
    drawUpdateBanner(x, y, iw);

    ui.label(x, y + 2 * s, UI::nice("PROJECTS").c_str(), theme::text, s * 1.6f);
    float bh = 16 * s;
    float nw = ui.textW("+ NEW PROJECT") + 16 * s, ow = ui.textW("OPEN...") + 16 * s;
    float bx = x + iw - nw;
    if (ui.button("new_project", bx, y, nw, bh, "+ NEW PROJECT", true, &theme::accent)) {
        newOpen = true;
        newName = "My Game";
        newTemplate = 0;
        newError.clear();
        ui.requestFocus("np_name");
    }
    bx -= ow + 4 * s;
    if (ui.button("open_project", bx, y, ow, bh, "OPEN...")) openFromDisk();
    float sw = 96 * s;
    bx -= sw + 8 * s;
    ui.textField("search", bx, y, sw, bh, search);
    if (search.empty() && !ui.wantsKeyboard()) ui.label(bx + ui.pad(), y + (bh - ui.textH()) * 0.5f, "Search...", theme::dim);
    y += bh + 12 * s;

    // the cards that match the search
    std::vector<int> shown;
    std::string q = lower(search);
    for (int i = 0; i < (int)list.size(); ++i)
        if (q.empty() || lower(list[i].name).find(q) != std::string::npos) shown.push_back(i);

    if (list.empty()) {
        float cy = y + 40 * s;
        const char* a = "NO PROJECTS YET";
        const char* b = "Make your first game with + NEW PROJECT, or open an existing folder with OPEN...";
        ui.label(x + (iw - ui.textW(a)) * 0.5f, cy, a, theme::text);
        ui.label(x + (iw - ui.textW(b)) * 0.5f, cy + 14 * s, b, theme::dim);
        return;
    }
    if (shown.empty()) {
        std::string t = "NOTHING MATCHES \"" + search + "\"";
        ui.label(x, y + 10 * s, t.c_str(), theme::dim);
        return;
    }

    float gap = 10 * s;
    int cols = std::max(1, (int)((iw + gap) / (150 * s + gap)));
    float cw = (iw - gap * (cols - 1)) / cols;
    float thumbH = cw * 9.0f / 16.0f;
    float ch = thumbH + 34 * s;
    int rowsN = ((int)shown.size() + cols - 1) / cols;
    float areaY = y, areaH = y0 + h - y;
    contentH = rowsN * (ch + gap);
    bool overArea = ui.mouseIn(x0, areaY, w, areaH);
    if (overArea && ui.in->wheel != 0 && !menu.open && !newOpen) scroll -= ui.in->wheel * 40 * s;
    scroll = std::max(0.0f, std::min(scroll, std::max(0.0f, contentH - areaH + 10 * s)));

    ui.setClip(x0, areaY, w, areaH);
    hoverCard = -1;
    bool blocked = menu.open || newOpen;
    for (int k = 0; k < (int)shown.size(); ++k) {
        int i = shown[k];
        const ProjectInfo& p = list[i];
        float cx = x + (k % cols) * (cw + gap);
        float cy = areaY + (k / cols) * (ch + gap) - scroll;
        if (cy + ch < areaY || cy > areaY + areaH) continue;
        std::string rid = "card" + std::to_string(k);
        ui.record(rid, cx, cy, cw, ch);
        bool over = !blocked && ui.mouseIn(cx, cy, cw, ch) && ui.mouseIn(x0, areaY, w, areaH);
        if (over) hoverCard = i;
        ui.rect(cx, cy, cw, ch, over ? cardHover : cardBg);

        // picture
        GLuint tex = 0;
        int tw = 0, th = 0;
        std::string thumb = project::thumbnailPath(p.folder);
        std::error_code ec;
        if (!p.missing && fs::exists(fs::u8path(thumb), ec)) {
            tex = r->texture(thumb);
            Renderer::textureSize(tex, tw, th);
        }
        if (tex) {
            r->image2D(cx, cy, cw, thumbH, tex, tw, th, p.missing ? 0.3f : 1.0f);
        } else {
            // no picture yet: the first letter on a color made from the name
            unsigned hsh = 7;
            for (char c : p.name) hsh = hsh * 31 + (unsigned char)c;
            vec3 col{0.25f + (hsh % 7) * 0.03f, 0.30f + (hsh / 7 % 5) * 0.04f, 0.42f + (hsh / 35 % 4) * 0.05f};
            ui.rect(cx, cy, cw, thumbH, p.missing ? theme::bgDark : col);
            std::string letter = p.name.empty() ? "?" : std::string(1, (char)std::toupper((unsigned char)p.name[0]));
            float ls = s * 4;
            ui.label(cx + (cw - Renderer::textWidth(letter.c_str(), ls)) * 0.5f, cy + (thumbH - 7 * ls) * 0.5f, letter.c_str(),
                     theme::text * 0.9f, ls);
        }
        if (over) ui.outline(cx, cy, cw, ch, theme::accent, s);

        float tx = cx + 7 * s, ty = cy + thumbH + 6 * s;
        ui.label(tx, ty, fit(ui, p.name, cw - 14 * s).c_str(), p.missing ? theme::dim : theme::text);
        std::string sub = p.missing ? "FOLDER NOT FOUND" : ("EDITED " + project::niceTime(p.opened));
        ui.label(tx, ty + 11 * s, fit(ui, sub, cw - 14 * s).c_str(), p.missing ? theme::danger : theme::dim);
        if (p.engine.size() && Updater::compareVersions(p.engine, SLC_VERSION) > 0) {
            const char* nb = "NEWER ENGINE";
            ui.label(cx + cw - ui.textW(nb) - 7 * s, ty + 11 * s, nb, warn);
        }

        if (over && ui.in->mousePressed[plat::MOUSE_LEFT]) {
            bool dbl = lastClick == i && clock - lastClickTime < 0.45;
            lastClick = i;
            lastClickTime = clock;
            if (dbl) openProject(i);
        }
        if (over && ui.in->mousePressed[plat::MOUSE_RIGHT]) {
            menu.open = true;
            menu.index = i;
            menu.w = 110 * s;
            menu.h = 3 * 14 * s + 4 * s;
            menu.x = std::min(ui.mx, winW - menu.w - 2);
            menu.y = std::min(ui.my, winH - menu.h - 2);
        }
    }
    ui.clearClip();
    if (overArea && hoverCard >= 0) {
        const char* hint = "DOUBLE-CLICK TO OPEN  |  RIGHT-CLICK FOR MORE";
        ui.label(x0 + w - ui.textW(hint) - m, y0 + h - 12 * s, hint, theme::dim);
    }
}

void Launcher::drawMenu() {
    float s = ui.s;
    ui.rect(menu.x, menu.y, menu.w, menu.h, theme::bgDark);
    ui.outline(menu.x, menu.y, menu.w, menu.h, theme::header, s * 0.5f);
    const char* items[] = {"OPEN", "SHOW IN FOLDER", "REMOVE FROM LIST"};
    for (int k = 0; k < 3; ++k) {
        float iy = menu.y + 2 * s + k * 14 * s;
        std::string id = std::string("pm_") + items[k];
        if (ui.button(id.c_str(), menu.x + 2 * s, iy, menu.w - 4 * s, 14 * s, items[k])) {
            menu.open = false;
            if (menu.index < 0 || menu.index >= (int)list.size()) return;
            const ProjectInfo p = list[menu.index];
            if (k == 0) openProject(menu.index);
            else if (k == 1) {
                plat::openInShell(p.folder);
            } else {
                library->remove(p.folder);
                library->save();
                refresh();
                say("REMOVED \"" + p.name + "\" FROM THE LIST (THE FILES ARE STILL THERE)");
            }
            return;
        }
    }
}

// ---------------------------------------------------------------- new project dialog

void Launcher::drawNewDialog() {
    float s = ui.s;
    ui.rect(0, 0, (float)winW, (float)winH, {0, 0, 0}, 0.55f);
    float w = 300 * s, h = 180 * s;
    float x = (winW - w) * 0.5f, y = (winH - h) * 0.5f;
    ui.rect(x, y, w, h, theme::bg);
    ui.outline(x, y, w, h, theme::header, s);
    ui.rect(x, y, w, ui.rowH() + 4 * s, theme::header);
    ui.label(x + 8 * s, y + (ui.rowH() + 4 * s - ui.textH()) * 0.5f, UI::nice("NEW PROJECT").c_str(), theme::text);

    float px = x + 10 * s, iw = w - 20 * s;
    float yy = y + ui.rowH() + 14 * s;
    ui.label(px, yy, UI::nice("NAME").c_str(), theme::dim);
    yy += 10 * s;
    ui.textField("np_name", px, yy, iw, 15 * s, newName);
    yy += 24 * s;
    ui.label(px, yy, UI::nice("START FROM").c_str(), theme::dim);
    yy += 10 * s;
    float tw = (iw - 18 * s) / 4, th = 50 * s;
    const char* names[] = {"BASEPLATE", "DEMO", "MULTIPLAYER", "PHSX TEST"};
    const char* desc[] = {"Empty world", "Sample level", "Play together", "Car, track, parkour"};
    for (int t = 0; t < 4; ++t) {
        float tx = px + t * (tw + 6 * s);
        std::string id = std::string("np_t") + std::to_string(t);
        bool sel = newTemplate == t;
        ui.record(id, tx, yy, tw, th);
        bool over = ui.mouseIn(tx, yy, tw, th);
        ui.rect(tx, yy, tw, th, sel ? theme::accent * 0.35f + theme::bg * 0.65f : (over ? cardHover : cardBg));
        if (sel) ui.outline(tx, yy, tw, th, theme::accent, s);
        // little picture of the template
        float ix = tx + 6 * s, iy = yy + 8 * s;
        ui.rect(ix, iy + 14 * s, 24 * s, 4 * s, {0.46f, 0.50f, 0.46f});
        ui.rect(ix + 10 * s, iy + 10 * s, 4 * s, 4 * s, theme::play);
        if (t == 1) {
            ui.rect(ix + 2 * s, iy + 6 * s, 6 * s, 8 * s, {0.70f, 0.50f, 0.30f});
            ui.rect(ix + 17 * s, iy + 2 * s, 5 * s, 5 * s, {0.4f, 0.8f, 1.0f});
        }
        if (t == 3) {   // a car and crates
            ui.rect(ix + 1 * s, iy + 8 * s, 12 * s, 4 * s, {0.85f, 0.2f, 0.2f});
            ui.rect(ix + 3 * s, iy + 5 * s, 7 * s, 3 * s, {0.2f, 0.22f, 0.28f});
            ui.rect(ix + 2 * s, iy + 12 * s, 3 * s, 2 * s, {0.1f, 0.1f, 0.1f});
            ui.rect(ix + 9 * s, iy + 12 * s, 3 * s, 2 * s, {0.1f, 0.1f, 0.1f});
            ui.rect(ix + 16 * s, iy + 9 * s, 5 * s, 5 * s, {0.62f, 0.42f, 0.22f});
            ui.rect(ix + 18 * s, iy + 4 * s, 5 * s, 5 * s, {0.55f, 0.37f, 0.2f});
        }
        if (t == 2) {   // two players
            ui.rect(ix + 3 * s, iy + 6 * s, 4 * s, 8 * s, {0.95f, 0.45f, 0.25f});
            ui.rect(ix + 17 * s, iy + 6 * s, 4 * s, 8 * s, {0.26f, 0.56f, 0.96f});
            ui.rect(ix + 3 * s, iy + 3 * s, 4 * s, 3 * s, {0.95f, 0.85f, 0.72f});
            ui.rect(ix + 17 * s, iy + 3 * s, 4 * s, 3 * s, {0.95f, 0.85f, 0.72f});
        }
        ui.label(tx + 6 * s, yy + 29 * s, UI::nice(names[t]).c_str(), theme::text);
        ui.label(tx + 6 * s, yy + 39 * s, fit(ui, desc[t], tw - 10 * s).c_str(), theme::dim, s * 0.75f);
        if (over && ui.in->mousePressed[plat::MOUSE_LEFT]) newTemplate = t;
    }
    yy += th + 10 * s;
    ui.label(px, yy, UI::nice("LOCATION").c_str(), theme::dim);
    yy += 10 * s;
    ui.label(px, yy, fit(ui, library->parentDir, iw).c_str(), theme::text);
    yy += 12 * s;
    if (!newError.empty()) ui.label(px, yy, fit(ui, newError, iw).c_str(), theme::danger);

    float bh = 15 * s, bw = 70 * s;
    float by = y + h - bh - 8 * s;
    bool create = ui.button("np_create", x + w - bw - 10 * s, by, bw, bh, "CREATE", true, &theme::accent);
    bool cancel = ui.button("np_cancel", x + w - 2 * bw - 14 * s, by, bw, bh, "CANCEL");
    if (ui.in->pressed[plat::KEY_ESC]) cancel = true;
    if (ui.in->pressed[plat::KEY_ENTER]) create = true;
    if (cancel) { newOpen = false; return; }
    if (create) {
        std::string name = newName;
        while (!name.empty() && name.back() == ' ') name.pop_back();
        if (name.empty()) { newError = "GIVE YOUR PROJECT A NAME"; return; }
        ProjectInfo info;
        std::string err;
        if (!project::create(library->parentDir, name,
                             newTemplate == 1 ? project::Template::Demo : newTemplate == 2 ? project::Template::Multiplayer
                             : newTemplate == 3 ? project::Template::PhysicsTest : project::Template::Baseplate,
                             info, err)) {
            newError = err;
            return;
        }
        library->add(info.folder);
        library->save();
        refresh();
        newOpen = false;
        chosen = info;
        pending = Action::OpenProject;
    }
}

// ---------------------------------------------------------------- what's new page

void Launcher::drawWhatsNew(float x0, float y0, float w, float h) {
    float s = ui.s;
    float m = 14 * s;
    float x = x0 + m, y = y0 + 12 * s, iw = w - 2 * m;
    drawUpdateBanner(x, y, iw);
    ui.label(x, y + 2 * s, UI::nice("WHAT'S NEW").c_str(), theme::text, s * 1.6f);
    float bw = ui.textW("RELEASE PAGE") + 16 * s;
    std::string url = updater->releaseUrl();
    if (!url.empty() && ui.button("release_page", x + iw - bw, y, bw, 16 * s, "RELEASE PAGE")) plat::openInShell(url);
    y += 28 * s;

    using S = Updater::State;
    if (!updater->notesLoaded()) {
        const char* t = updater->state() == S::Failed ? "COULDN'T LOAD THE RELEASE NOTES." : "LOADING THE RELEASE NOTES FROM GITHUB...";
        ui.label(x, y, t, theme::dim);
        if (updater->state() == S::Failed) ui.label(x, y + 12 * s, updater->error().c_str(), theme::dim);
        return;
    }
    std::string head = "SLC Engine " + updater->latestVersion();
    if (Updater::compareVersions(updater->latestVersion(), SLC_VERSION) == 0) head += "  (the version you have)";
    else if (Updater::compareVersions(updater->latestVersion(), SLC_VERSION) > 0) head += "  (new)";
    ui.label(x, y, head.c_str(), theme::accent);
    y += 16 * s;

    // Markdown -> lines
    struct L { std::string t; vec3 c; float indent; float before; };
    std::vector<L> lines;
    int chars = (int)((iw - 20 * s) / (6 * s));
    std::string notes = updater->releaseNotes(), line;
    size_t pos = 0;
    while (pos <= notes.size()) {
        size_t nl = notes.find('\n', pos);
        line = notes.substr(pos, nl == std::string::npos ? std::string::npos : nl - pos);
        pos = nl == std::string::npos ? notes.size() + 1 : nl + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        size_t lead = line.find_first_not_of(' ');
        if (lead == std::string::npos) { lines.push_back({"", theme::text, 0, 0}); continue; }
        std::string t = line.substr(lead);
        float indent = (float)(lead / 2) * 10 * s;
        if (t.rfind("#", 0) == 0) {
            std::string hd = plain(t.substr(t.find_first_not_of('#')));
            for (char& c : hd) c = (char)std::toupper((unsigned char)c);
            lines.push_back({hd, theme::accent, 0, 6 * s});
            continue;
        }
        bool bullet = t.rfind("- ", 0) == 0 || t.rfind("* ", 0) == 0;
        if (bullet) t = t.substr(2);
        std::vector<std::string> wr = wrap(plain(t), chars - (int)(indent / (6 * s)) - (bullet ? 2 : 0));
        for (size_t k = 0; k < wr.size(); ++k)
            lines.push_back({(bullet ? (k == 0 ? "- " : "  ") : "") + wr[k], theme::text, indent, 0});
    }

    float areaY = y, areaH = y0 + h - y - 6 * s;
    float lh = 11 * s;
    notesH = 0;
    for (const L& l : lines) notesH += lh + l.before;
    if (ui.mouseIn(x0, areaY, w, areaH) && ui.in->wheel != 0) notesScroll -= ui.in->wheel * 40 * s;
    notesScroll = std::max(0.0f, std::min(notesScroll, std::max(0.0f, notesH - areaH)));
    ui.setClip(x0, areaY, w, areaH);
    float ly = areaY - notesScroll;
    for (const L& l : lines) {
        ly += l.before;
        if (ly + lh > areaY && ly < areaY + areaH) ui.label(x + l.indent, ly, l.t.c_str(), l.c);
        ly += lh;
    }
    ui.clearClip();
}

// ---------------------------------------------------------------- Claude page

void Launcher::drawClaude(float x0, float y0, float w, float h) {
    (void)h;
    float s = ui.s;
    float m = 14 * s;
    float x = x0 + m, y = y0 + 12 * s, iw = w - 2 * m;
    drawUpdateBanner(x, y, iw);
    ui.label(x, y + 2 * s, UI::nice("CLAUDE").c_str(), theme::text, s * 1.6f);
    y += 22 * s;
    if (claudeStatus < 0) claudeStatus = (int)claude::desktopStatus(&claudeDetail);
    int chars = (int)(iw / (6 * s));
    auto para = [&](const std::string& t, const vec3& c) {
        for (const std::string& l : wrap(t, chars)) { ui.label(x, y, l.c_str(), c); y += 11 * s; }
        y += 4 * s;
    };
    para("Claude can build in SLC Engine for you: add and change objects, write SLC scripts, set up lighting and GUI, "
         "take pictures of the scene and play-test your game. It works through MCP with the Claude desktop app and Claude Code.", theme::text);
    para("What Claude changes is saved at once and shows up in your open editor (Ctrl+Z undoes it).", theme::dim);

    // Claude desktop app
    ui.rect(x, y, iw, 70 * s, theme::bg);
    float bx = x + 8 * s, by = y + 8 * s;
    ui.label(bx, by, UI::nice("CLAUDE DESKTOP APP").c_str(), theme::accent);
    using St = claude::Status;
    St st = (St)claudeStatus;
    const char* stText = "";
    vec3 stCol = theme::dim;
    switch (st) {
        case St::NoClaude: stText = "NOT FOUND - install the Claude app from claude.ai/download first"; break;
        case St::NotConnected: stText = "NOT CONNECTED YET"; stCol = warn; break;
        case St::Connected: stText = "CONNECTED"; stCol = green; break;
        case St::OtherExe: stText = "CONNECTED TO ANOTHER COPY OF THE ENGINE - CONNECT AGAIN TO USE THIS ONE"; stCol = warn; break;
        case St::BadConfig: stText = "CLAUDE'S SETTINGS FILE HAS AN ERROR - FIX IT OR ADD SLC ENGINE BY HAND"; stCol = theme::danger; break;
    }
    ui.label(bx, by + 13 * s, fit(ui, stText, iw - 16 * s).c_str(), stCol);
    float bh = 16 * s;
    float b1 = ui.textW(st == St::Connected ? "CONNECT AGAIN" : "CONNECT") + 20 * s;
    if (st != St::BadConfig) {
        if (ui.button("claude_connect", bx, by + 28 * s, b1, bh, st == St::Connected ? "CONNECT AGAIN" : "CONNECT", true, &theme::accent)) {
            claudeOk = claude::connectDesktop(claudeMsg);
            claudeStatus = -1;
        }
    }
    if (st == St::Connected || st == St::OtherExe) {
        float b2 = ui.textW("DISCONNECT") + 20 * s;
        if (ui.button("claude_disconnect", bx + b1 + 6 * s, by + 28 * s, b2, bh, "DISCONNECT")) {
            claudeOk = claude::disconnectDesktop(claudeMsg);
            claudeStatus = -1;
        }
    }
    if (!claudeMsg.empty()) ui.label(bx, by + 48 * s, fit(ui, claudeMsg, iw - 16 * s).c_str(), claudeOk ? green : theme::danger);
    y += 78 * s;

    // Claude Code
    ui.rect(x, y, iw, 44 * s, theme::bg);
    ui.label(x + 8 * s, y + 8 * s, UI::nice("CLAUDE CODE (TERMINAL)").c_str(), theme::accent);
    std::string cmd = claude::claudeCodeCommand();
    float cw = ui.textW("COPY") + 16 * s;
    ui.rect(x + 8 * s, y + 21 * s, iw - cw - 22 * s, 15 * s, theme::bgDark);
    ui.label(x + 12 * s, y + 25 * s, fit(ui, cmd, iw - cw - 30 * s).c_str(), theme::text);
    if (ui.button("claude_copy_cmd", x + iw - cw - 8 * s, y + 21 * s, cw, 15 * s, "COPY")) {
        plat::setClipboard(cmd);
        say("COPIED - PASTE IT INTO A TERMINAL");
    }
    y += 52 * s;

    // by hand
    ui.label(x, y, "BY HAND: ADD THIS TO claude_desktop_config.json", theme::dim);
    float cw2 = ui.textW("COPY JSON") + 16 * s;
    if (ui.button("claude_copy_json", x + iw - cw2, y - 3 * s, cw2, 14 * s, "COPY JSON")) {
        plat::setClipboard(claude::configSnippet());
        say("COPIED");
    }
    y += 16 * s;

    // ideas
    ui.label(x, y, UI::nice("TRY ASKING CLAUDE:").c_str(), theme::accent);
    y += 13 * s;
    const char* ideas[] = {
        "\"Open my project Crystal Run and build a tower of 10 jumping platforms with a goal at the top.\"",
        "\"Add a score in the top-right corner and a coin that gives 10 points.\"",
        "\"Make the crates unfrozen and test if I can push them.\"",
        "\"Take a screenshot and tell me what could look better.\"",
    };
    for (const char* t : ideas) {
        for (const std::string& l : wrap(t, chars - 2)) { ui.label(x + 6 * s, y, l.c_str(), theme::text); y += 11 * s; }
        y += 3 * s;
    }
}

void Launcher::drawSettings(float x0, float y0, float w, float h) {
    float s = ui.s;
    float m = 14 * s;
    float x = x0 + m, y = y0 + 12 * s, iw = w - 2 * m;
    drawUpdateBanner(x, y, iw);
    ui.label(x, y + 2 * s, UI::nice("SETTINGS").c_str(), theme::text, s * 1.6f);
    y += 22 * s;
    ui.label(x, y, "These settings are shared by the launcher and the editor.", theme::dim);
    y += 16 * s;
    settingsui::drawTheme(ui, x, y, iw, y0 + h - y - 8 * s, settingsScroll);
}

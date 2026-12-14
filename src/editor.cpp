#include "editor.h"
#include "profiler.h"
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include <iomanip>
#include <sstream>
#include "settingsui.h"
#include "anim.h"
#include "gltf.h"
#include "assets.h"
#include "script.h"
#include "version.h"
#include "audio.h"
#include "sounds.h"
#include "physics.h"
#include "gui.h"
#include "vfx.h"
#include "mcpstatus.h"
#include "json.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <filesystem>

static const float DEG = PI / 180.0f;

// ================================================================ basics

bool Editor::init() {
    if (!renderer.init()) return false;
    meshes[(int)Shape::Cube]     = meshBox();
    meshes[(int)Shape::Sphere]   = meshSphere(32);
    meshes[(int)Shape::Cylinder] = meshCylinder(32);
    meshes[(int)Shape::Pyramid]  = meshPyramid();
    meshes[(int)Shape::Ramp]     = meshRamp();
    meshes[(int)Shape::Spawn]    = meshCylinder(20);
    // simpler round shapes for objects far away (level of detail)
    lodMeshes[0][0] = meshSphere(14);
    lodMeshes[0][1] = meshCylinder(14);
    lodMeshes[1][0] = meshSphere(7);
    lodMeshes[1][1] = meshCylinder(8);
    edCam.pos = {10, 7.5f, 15};
    edCam.yaw = -0.55f;
    edCam.pitch = -0.38f;
    textureList = assets::listTextures();
    loadLayout();
    return true;
}

// ---------------------------------------------------------------- panel layout (saved in slc_editor.ini)

void Editor::loadLayout() {
    std::ifstream f("slc_editor.ini");
    std::string key;
    float v;
    while (f >> key >> v) {
        if (key == "insertWidth") leftUnits = v;
        else if (key == "rightWidth") rightUnits = v;
        else if (key == "explorerHeight") explorerFrac = v;
        else if (key == "outputHeight") outputUnits = v;
        else if (key == "outputOpen") outputOpen = v != 0;
    }
}

// the Explorer remembers which groups are folded, per scene: "scene id id id" lines
void Editor::loadCollapsed() {
    collapsed.clear();
    std::ifstream f("slc_explorer.ini");
    std::string line;
    while (std::getline(f, line)) {
        std::istringstream ls(line);
        std::string name;
        if (!(ls >> std::quoted(name)) || name != fileName) continue;
        int id;
        while (ls >> id) collapsed.insert(id);
    }
    collapsedSaved = collapsed;
}

void Editor::saveCollapsed() {
    std::vector<std::string> keep;
    {
        std::ifstream f("slc_explorer.ini");
        std::string line;
        while (std::getline(f, line)) {
            std::istringstream ls(line);
            std::string name;
            if ((ls >> std::quoted(name)) && name != fileName) keep.push_back(line);
        }
    }
    std::ofstream f("slc_explorer.ini");
    for (const std::string& l : keep) f << l << "\n";
    if (!collapsed.empty()) {
        f << std::quoted(fileName);
        for (int id : collapsed) f << " " << id;
        f << "\n";
    }
    collapsedSaved = collapsed;
}

void Editor::saveLayout() const {
    std::ofstream f("slc_editor.ini");
    f << "insertWidth " << leftUnits << "\nrightWidth " << rightUnits << "\nexplorerHeight " << explorerFrac
      << "\noutputHeight " << outputUnits << "\noutputOpen " << (outputOpen ? 1 : 0) << "\n";
}

void Editor::setLayout(float l, float r, float frac) {
    leftUnits = l;
    rightUnits = r;
    explorerFrac = frac;
}

// Panel borders can be dragged to resize: Insert | viewport, viewport | right column, Explorer / Properties.
void Editor::handleSplitters(plat::Input& in) {
    float s = ui.s;
    float grab = 3 * s;
    float mx = in.mouseX, my = in.mouseY;
    bool inBody = my > topH && my < winH - statusH;
    float rightX = winW - rightW;
    splitHover = 0;
    if (!menu.open && !flying && gizmoDrag < 0 && !rowDragging) {
        if (inBody && std::fabs(mx - rightX) <= grab) splitHover = 2;
        else if (mx > rightX && std::fabs(my - propY) <= grab) splitHover = 3;
        else if (outputOpen && mx > leftW && mx < rightX && std::fabs(my - outY) <= grab) splitHover = 4;
    }
    if (in.mousePressed[plat::MOUSE_LEFT] && splitHover && !ui.busy()) {
        splitDrag = splitHover;
        splitGrab = splitDrag == 3 ? my - propY : (splitDrag == 4 ? my - outY : (splitDrag == 1 ? mx - leftW : mx - rightX));
        in.mousePressed[plat::MOUSE_LEFT] = false;  // the press belongs to the splitter
    }
    if (splitDrag) {
        if (!in.mouseDown[plat::MOUSE_LEFT]) {
            splitDrag = 0;
            saveLayout();
        } else {
            if (splitDrag == 1) leftUnits = (mx - splitGrab) / s;
            if (splitDrag == 2) rightUnits = (winW - (mx - splitGrab)) / s;
            if (splitDrag == 3) explorerFrac = (my - splitGrab - topH) / (winH - topH - statusH);
            if (splitDrag == 4) outputUnits = (winH - statusH - (my - splitGrab)) / s;
            layout();
        }
        in.mousePressed[plat::MOUSE_LEFT] = in.mouseReleased[plat::MOUSE_LEFT] = false;
    }
    int cur = splitDrag ? splitDrag : splitHover;
    plat::setCursor(cur >= 3 ? plat::CURSOR_RESIZE_V : (cur ? plat::CURSOR_RESIZE_H : plat::CURSOR_ARROW));
}

void Editor::shutdown() {
    for (Mesh& m : meshes) meshFree(m);
    for (auto& row : lodMeshes) for (Mesh& m : row) meshFree(m);
    assets::releaseGpu();
    renderer.shutdown();
}

void Editor::loadOrDefault() {
    closeAnimator();
    if (!scene.load(fileName + ".slc")) {
        scene.makeDefault();
        status("NEW SCENE - SAVE IT WITH SAVE OR CTRL+S");
        savedState = "";
    } else {
        status("OPENED: " + fileName + ".slc");
        savedState = scene.serialize();
    }
    committed = scene.serialize();
    loadCollapsed();
    undoStack.clear();
    redoStack.clear();
    selection.clear();
    rememberDiskTime();
}

bool Editor::saveScene() {
    if (fileName.empty()) fileName = "scene";
    std::string text = sceneText();
    bool ok = false;
    {
        std::ofstream f(fileName + ".slc", std::ios::binary);
        if (f) { f << text; ok = (bool)f; }
    }
    if (ok) {
        savedState = text;
        rememberDiskTime();
        if (hasProject) {
            project.engine = SLC_VERSION;
            project.opened = project::now();
            project::write(project);
            thumbPending = true;  // a fresh picture for the launcher, made after this frame's update
        }
    }
    status(ok ? "SAVED: " + fileName + ".slc" : "ERROR: CANNOT SAVE " + fileName + ".slc");
    return ok;
}

bool Editor::loadScene() {
    Scene s;
    if (!s.load(fileName + ".slc")) {
        status("FILE " + fileName + ".slc DOES NOT EXIST");
        return false;
    }
    closeAnimator();
    undoStack.push_back(scene.serialize());
    redoStack.clear();
    scene = s;
    committed = savedState = scene.serialize();
    selection.clear();
    loadCollapsed();
    rememberDiskTime();
    status("OPENED: " + fileName + ".slc");
    return true;
}

void Editor::status(const std::string& msg) {
    statusMsg = msg;
    statusTime = 4.0f;
}

// ---------------------------------------------------------------- GUI elements

void Editor::layoutGui() {
    gui::Rect area = playing ? gui::Rect{0, 0, (float)winW, (float)winH} : gui::Rect{(float)vx, (float)vy, (float)vw, (float)vh};
    gui::layout(scene, area, guiLayout);
}

void Editor::drawGui(bool editorView) {
    layoutGui();
    gui::DrawState st;
    st.hover = playing ? guiHover : 0;
    st.pressed = playing ? guiPressed : 0;
    st.focus = playing ? guiFocus : 0;
    st.caret = std::fmod(caretClock, 1.0f) < 0.55f;
    gui::Rect view{(float)vx, (float)vy, (float)vw, (float)vh};
    if (editorView) st.baseClip = &view;
    st.windowH = winH;
    gui::draw(renderer, scene, guiLayout, st);
    if (editorView) {
        ui.setClip((float)vx, (float)vy, (float)vw, (float)vh);
        // selected elements: an outline and the anchor point
        float s = ui.s;
        for (int id : selection) {
            auto it = guiLayout.rects.find(id);
            const Entity* e = scene.find(id);
            if (it == guiLayout.rects.end() || !e) continue;
            const gui::Rect& r = it->second;
            const gui::Xf& xf = guiLayout.nodes[id].xf;
            renderer.setTransform2D(xf.a, xf.b, xf.c, xf.d, xf.tx, xf.ty);
            ui.outline(r.x - s, r.y - s, r.w + 2 * s, r.h + 2 * s, theme::accent, s);
            float axp = r.x + e->anchor.x * r.w, ayp = r.y + e->anchor.y * r.h;
            ui.rect(axp - 2 * s, ayp - 2 * s, 4 * s, 4 * s, {1, 1, 1});
            ui.rect(axp - s, ayp - s, 2 * s, 2 * s, theme::accent);
            renderer.setTransform2D(1, 0, 0, 1, 0, 0);
        }
        ui.clearClip();
    }
}

void Editor::previewSound(Entity& e) {
    if (e.audio.empty()) { status("CHOOSE A SOUND FILE FIRST (PROPERTIES > FILE)"); return; }
    std::string err = audio::loadError(e.audio);
    if (!err.empty()) { status("CAN'T PLAY: " + err); return; }
    sounds::play(e);
    if (!audio::hasDevice()) status("PLAYING (NO SOUND DEVICE FOUND - YOU WON'T HEAR IT)");
}

// ---------------------------------------------------------------- tools (MCP server)

static long long fileTime(const std::string& path) {
    std::error_code ec;
    auto t = std::filesystem::last_write_time(std::filesystem::u8path(path), ec);
    if (ec) return 0;
    return (long long)t.time_since_epoch().count();
}

void Editor::rememberDiskTime() {
    diskTime = fileTime(sceneFile());
    diskWarned = false;
}

void Editor::checkDiskChanges() {
    long long t = fileTime(sceneFile());
    if (!t || t == diskTime) return;
    Scene s;
    if (!s.load(sceneFile())) return;  // maybe still being written: try again later
    std::string text = s.serialize();
    if (text == sceneText()) { diskTime = t; return; }
    if (dirty()) {
        if (!diskWarned) status("THE SCENE FILE WAS CHANGED BY ANOTHER PROGRAM - SAVE TO KEEP YOURS, OR OPEN TO LOAD IT");
        diskWarned = true;
        return;
    }
    // no unsaved work here: take the new version (Ctrl+Z brings the old one back)
    closeAnimator();
    undoStack.push_back(scene.serialize());
    redoStack.clear();
    scene = s;
    committed = savedState = text;
    diskTime = t;
    diskWarned = false;
    pruneSelection();
    if (code.isOpen()) {
        const Entity* se = scene.find(code.scriptId);
        if (!se || se->kind != Kind::Script) closeScript();
        else code.setText(se->source);
    }
    textureList = assets::listTextures();
    soundList = assets::listSounds();
    if (hasProject) thumbPending = true;
    status("UPDATED FROM DISK (CHANGED BY CLAUDE OR ANOTHER PROGRAM) - CTRL+Z TO UNDO");
}

void Editor::pushUndo() {
    undoStack.push_back(sceneText());
    redoStack.clear();
}

bool Editor::runCommand(const std::string& code, std::vector<std::string>* out, std::vector<std::string>* errors) {
    if (playing) return false;
    ScriptRuntime rt;
    ScriptContext ctx;
    ctx.scene = &scene;
    ctx.player = &player;
    ctx.lookDir = &lookDir;
    ctx.message = [out](const std::string& t, float) { if (out) out->push_back("message: " + t); };
    bool failed = false;
    ctx.output = [&](const std::string& t, bool err) {
        if (err) { failed = true; if (errors) errors->push_back(t); }
        else if (out) out->push_back(t);
    };
    ctx.respawn = []() {};
    ctx.mouseFree = &scriptMouseFree;
    // DataSave works in commands too (the same file as the game's)
    if (hasProject || !fileName.empty()) {
        if (!dataSave.isOpen() || dataSave.path() != DataSave::fileFor(gameName())) dataSave.open(gameName());
        ctx.dataSave = &dataSave;
    }
    rt.attach(ctx);
    bool ok = rt.runCommand(code);
    if (ctx.dataSave) dataSave.flush();
    // the command bar doesn't play sounds: stop anything it started
    for (Entity& e : scene.entities)
        if (e.voice) sounds::stop(e);
    scene.refresh();
    pruneSelection();
    return ok && !failed;
}

Camera Editor::overviewCamera(float aspect) const {
    // everything in Workspace except very flat, wide floors (they would make the view far away)
    AABB all{}, box{};
    bool any = false, anyAll = false;
    for (const Entity& e : scene.entities) {
        if (!e.live || !(e.isGeometry() || e.isMarker())) continue;
        AABB b = e.isMarker() ? AABB{e.pos - vec3(0.2f, 0.2f, 0.2f), e.pos + vec3(0.2f, 0.2f, 0.2f)} : e.bounds();
        auto grow = [&](AABB& a, bool& has) {
            if (!has) a = b;
            a.min = {std::fmin(a.min.x, b.min.x), std::fmin(a.min.y, b.min.y), std::fmin(a.min.z, b.min.z)};
            a.max = {std::fmax(a.max.x, b.max.x), std::fmax(a.max.y, b.max.y), std::fmax(a.max.z, b.max.z)};
            has = true;
        };
        grow(all, anyAll);
        vec3 ext = b.max - b.min;
        bool floor = ext.y < 0.15f * std::fmax(ext.x, ext.z) && ext.x * ext.z > 150;
        if (!floor) grow(box, any);
    }
    if (!any) box = anyAll ? all : AABB{{-5, 0, -5}, {5, 2, 5}};
    vec3 c = (box.min + box.max) * 0.5f;
    float r = std::fmax(2.0f, length(box.max - box.min) * 0.5f);
    Camera cam;
    cam.yaw = -0.6f;
    cam.pitch = -0.45f;
    float half = cam.fov * 0.5f;
    float hfov = std::atan(std::tan(half) * std::fmax(0.3f, aspect));
    float dist = r / std::sin(std::fmin(half, hfov)) * 1.05f;
    cam.pos = c - cam.forward() * dist;
    return cam;
}

Camera Editor::playerStartCamera() const {
    Camera cam;
    if (const Entity* sp = scene.spawn()) {
        cam.pos = {sp->pos.x, sp->pos.y - sp->scale.y * 0.5f + 1.62f, sp->pos.z};
        cam.yaw = sp->rot.y * DEG;
    } else {
        cam.pos = {0, 3.6f, 0};
    }
    cam.pitch = -0.08f;
    return cam;
}

bool Editor::captureView(const Camera& cam, int w, int h, bool gameLook, std::vector<unsigned char>& rgb, bool hud) {
    if (w < 16 || h < 16 || w > 4096 || h > 4096) return false;
    GLuint fbo = 0, col = 0, dep = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glGenTextures(1, &col);
    glBindTexture(GL_TEXTURE_2D, col);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, col, 0);
    glGenTextures(1, &dep);
    glBindTexture(GL_TEXTURE_2D, dep);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, w, h, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, dep, 0);
    glBindTexture(GL_TEXTURE_2D, 0);
    bool ok = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    if (ok) {
        int sw = winW, sh = winH, svx = vx, svy = vy, svw = vw, svh = vh;
        winW = w; winH = h; vx = 0; vy = 0; vw = w; vh = h;
        renderer.targetFbo = fbo;
        Light light = makeLight(scene.lighting);
        light.points = scene.pointLights();
        if (playing) light.flashlight = flashlight;
        renderer.clear(w, h, theme::bgDark);
        drawScene(cam, light, !gameLook);
        plat::Input none;
        if (hud && playing) {
            drawPlayHud(none);   // GUI, messages, speedometer, crosshair: what the player sees
        } else {
            ui.begin(renderer, none, w, h);
            drawGui(false);
            ui.end();
        }
        glFinish();
        renderer.readPixels(0, 0, w, h, h, rgb);
        winW = sw; winH = sh; vx = svx; vy = svy; vw = svw; vh = svh;
        renderer.targetFbo = 0;
        layoutGui();
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteTextures(1, &col);
    glDeleteTextures(1, &dep);
    glDeleteFramebuffers(1, &fbo);
    return ok;
}

// ---------------------------------------------------------------- projects

bool Editor::openProject(const ProjectInfo& p) {
    if (playing) stopPlay();
    std::error_code ec;
    std::filesystem::current_path(std::filesystem::u8path(p.folder), ec);
    if (ec) return false;
    project = p;
    project.opened = project::now();
    project::write(project);
    hasProject = true;
    fileName = p.mainScene.empty() ? "main" : p.mainScene;
    closeScript();
    output.clear();
    menu.open = false;
    collapsed.clear();
    explorerScroll = propScroll = 0;
    edCam.pos = {10, 7.5f, 15};
    edCam.yaw = -0.55f;
    edCam.pitch = -0.38f;
    askExit = doneExit = Exit::None;
    renderer.releaseTextures();  // textures are relative to the project folder
    assets::releaseGpu();
    textureList = assets::listTextures();
    loadLayout();
    loadOrDefault();
    if (savedState.empty()) saveScene();  // no scene file yet: save the new one so the project is complete
    std::error_code tec;
    if (!std::filesystem::exists(std::filesystem::u8path(project::thumbnailPath(project.folder)), tec))
        thumbPending = true;  // the launcher shows this picture
    status("OPENED PROJECT: " + project.name);
    return true;
}

// the scene as saved, made again only when something in it changed (big scenes take milliseconds to write)
const std::string& Editor::currentText(bool fresh) const {
    // the checksum is worked out once per frame, unless the caller needs the very latest (undo history)
    if (fresh || fpFrame != frameNo || !textCacheOk) { fpValue = scene.fingerprint(); fpFrame = frameNo; }
    unsigned long long fp = fpValue ^ (animEdit ? 0x9e3779b97f4a7c15ULL : 0);
    if (!textCacheOk || fp != textCacheFp) { textCache = sceneText(); textCacheFp = fp; textCacheOk = true; }
    return textCache;
}

bool Editor::dirty() const {
    if (playing) {
        // The title bar asks every frame. Only applying live code edits the backup.
        if (!backupCacheOk) { backupCache = playBackup.serialize(); backupCacheOk = true; }
        return backupCache != savedState;
    }
    return currentText() != savedState;
}

void Editor::requestExit(Exit e) {
    if (e == Exit::None) return;
    if (playing) stopPlay();
    if (!dirty()) { doneExit = e; return; }
    askExit = e;
    menu.open = false;
}

Editor::Exit Editor::takeExit() {
    Exit e = doneExit;
    doneExit = Exit::None;
    return e;
}

void Editor::drawSavePrompt() {
    float s = ui.s;
    ui.rect(0, 0, (float)winW, (float)winH, {0, 0, 0}, 0.55f);
    float w = 236 * s, h = 70 * s;
    float x = (winW - w) * 0.5f, y = (winH - h) * 0.5f;
    ui.rect(x, y, w, h, theme::bg);
    ui.outline(x, y, w, h, theme::header, s);
    ui.rect(x, y, w, ui.rowH(), theme::header);
    ui.label(x + ui.pad(), y + (ui.rowH() - ui.textH()) * 0.5f, UI::nice("UNSAVED CHANGES").c_str(), theme::text);
    std::string q = "Save changes to " + fileName + ".slc?";
    ui.label(x + 8 * s, y + ui.rowH() + 9 * s, q.c_str(), theme::text);
    ui.label(x + 8 * s, y + ui.rowH() + 20 * s, "If you don't, they will be lost.", theme::dim);
    float bh = 14 * s, by = y + h - bh - 7 * s;
    float bw = 64 * s;
    float bx = x + w - 3 * (bw + 4 * s) - 4 * s;
    bool save = ui.button("sp_save", bx, by, bw, bh, "SAVE", true, &theme::accent);
    bool drop = ui.button("sp_dont", bx + bw + 4 * s, by, bw, bh, "DON'T SAVE");
    bool cancel = ui.button("sp_cancel", bx + 2 * (bw + 4 * s), by, bw, bh, "CANCEL");
    if (ui.in && ui.in->pressed[plat::KEY_ESC]) cancel = true;
    if (ui.in && ui.in->pressed[plat::KEY_ENTER] && !ui.wantsKeyboard()) save = true;
    if (save) {
        if (saveScene()) { doneExit = askExit; askExit = Exit::None; }
    } else if (drop) {
        savedState = sceneText();  // nothing to ask about any more
        doneExit = askExit;
        askExit = Exit::None;
    } else if (cancel) {
        askExit = Exit::None;
    }
}

// A small picture of the scene for the launcher (thumbnail.bmp, 320x180), seen like the game.
void Editor::captureThumbnail(const Light& light) {
    (void)light;
    thumbPending = false;
    if (!hasProject) return;
    const int TW = 320, TH = 180;
    Camera cam = thumbFromOverview ? overviewCamera(16.0f / 9.0f) : edCam;
    std::vector<unsigned char> px;
    if (!captureView(cam, TW * 2, TH * 2, true, px)) return;  // drawn off-screen, then made smaller
    std::vector<unsigned char> out((size_t)TW * TH * 3);
    for (int y = 0; y < TH; ++y)
        for (int x = 0; x < TW; ++x)
            for (int c = 0; c < 3; ++c) {
                const int W2 = TW * 2;
                int sum = px[((size_t)(2 * y) * W2 + 2 * x) * 3 + c] + px[((size_t)(2 * y) * W2 + 2 * x + 1) * 3 + c] +
                          px[((size_t)(2 * y + 1) * W2 + 2 * x) * 3 + c] + px[((size_t)(2 * y + 1) * W2 + 2 * x + 1) * 3 + c];
                out[((size_t)y * TW + x) * 3 + c] = (unsigned char)(sum / 4);
            }
    project::writeBMP(project::thumbnailPath(project.folder), TW, TH, out);
}

void Editor::layout() {
    ui.s = winH >= 1300 ? 3.0f : 2.0f;
    float s = ui.s;
    topH = 27 * s;
    statusH = 11 * s;
    // keep every panel and the viewport usable at any window size
    leftUnits = clampf(leftUnits, 60, 200);
    rightUnits = clampf(rightUnits, 110, 330);
    explorerFrac = clampf(explorerFrac, 0.08f, 0.92f);
    leftW = 0;   // no panel on the left: objects are inserted from the INSERT menu
    rightW = rightUnits * s;
    float colH = winH - topH - statusH;
    float minView = 160 * s;
    if (winW - leftW - rightW < minView) {
        float over = minView - (winW - leftW - rightW);
        rightW = std::fmax(110 * s, rightW - over);
        leftW = 0;
    }
    expH = std::round(clampf(colH * explorerFrac, 3 * ui.rowH(), colH - 4 * ui.rowH()));
    propY = topH + expH;
    propH = colH - expH;
    // central column: tabs (when a script is open), the viewport or code editor, then Output
    tabH = code.isOpen() ? ui.rowH() + 2 * s : 0;
    float rowH = ui.rowH();
    outH = outputOpen ? std::round(clampf(outputUnits * s, 3 * rowH, std::fmax(3 * rowH, (colH - tabH) * 0.75f))) : rowH;
    if (animEdit) outH = std::round(clampf(std::fmax(outputUnits * s, 120 * s), 3 * rowH, std::fmax(3 * rowH, (colH - tabH) * 0.75f)));
    if (playing) {
        vx = 0; vy = 0; vw = winW; vh = winH;
    } else {
        vx = (int)leftW;
        vy = (int)(topH + tabH);
        vw = winW - (int)(leftW + rightW);
        vh = (int)(colH - tabH - outH);
    }
    outY = vy + vh;
    if (vw < 1) vw = 1;
    if (vh < 1) vh = 1;
}

// ================================================================ selection

bool Editor::isSelected(int id) const {
    return std::find(selection.begin(), selection.end(), id) != selection.end();
}

void Editor::select(int id, bool additive) {
    if (isService(id) || !additive) {
        selection = {id};
        return;
    }
    // services can't be mixed with objects
    if (!selection.empty() && isService(selection.front())) selection.clear();
    auto it = std::find(selection.begin(), selection.end(), id);
    if (it != selection.end()) selection.erase(it);
    else selection.push_back(id);
}

void Editor::pruneSelection() {
    selection.erase(std::remove_if(selection.begin(), selection.end(),
                                   [&](int id) { return !isService(id) && !scene.find(id); }),
                    selection.end());
}

// the selected objects without the ones already inside another selected object
static std::vector<int> selectionRoots(const Scene& scene, const std::vector<int>& sel) {
    std::vector<int> out;
    for (int id : sel) {
        if (isService(id) || !scene.find(id)) continue;
        bool inside = false;
        for (int other : sel)
            if (other != id && !isService(other) && scene.isAncestor(other, id)) inside = true;
        if (!inside) out.push_back(id);
    }
    return out;
}

void Editor::transformTargets(std::vector<int>& ids, vec3& pivot, bool& single) const {
    ids.clear();
    single = false;
    std::vector<int> roots = selectionRoots(scene, selection);
    if (roots.size() == 1) {
        const Entity* e = scene.find(roots[0]);
        if (e && e->hasTransform()) {
            if (e->live) { ids.push_back(e->id); pivot = e->pos; single = true; }
            return;
        }
    }
    std::vector<int> all;
    for (int r : roots) {
        all.push_back(r);
        scene.descendants(r, all);
    }
    for (int id : all) {
        const Entity* e = scene.find(id);
        if (e && e->live && e->hasTransform() && std::find(ids.begin(), ids.end(), id) == ids.end()) ids.push_back(id);
    }
    AABB b;
    if (selectionBounds(b)) pivot = (b.min + b.max) * 0.5f;
}

bool Editor::selectionBounds(AABB& box) const {
    std::vector<int> roots = selectionRoots(scene, selection), all;
    for (int r : roots) {
        all.push_back(r);
        scene.descendants(r, all);
    }
    bool any = false;
    for (int id : all) {
        const Entity* e = scene.find(id);
        if (!e || !e->live || !e->hasTransform()) continue;
        AABB b = e->isMarker() ? AABB{e->pos - vec3(0.2f, 0.2f, 0.2f), e->pos + vec3(0.2f, 0.2f, 0.2f)} : e->bounds();
        if (!any) box = b;
        box.min = {std::fmin(box.min.x, b.min.x), std::fmin(box.min.y, b.min.y), std::fmin(box.min.z, b.min.z)};
        box.max = {std::fmax(box.max.x, b.max.x), std::fmax(box.max.y, b.max.y), std::fmax(box.max.z, b.max.z)};
        any = true;
    }
    return any;
}

std::string Editor::displayName(int id) const {
    if (isService(id)) return serviceName(id);
    const Entity* e = scene.find(id);
    return e ? e->name : "?";
}

// ================================================================ frame

void Editor::frame(const plat::Input& input, float dt, int w, int h) {
    prof::Scope frameScope(prof::Frame);
    struct EndFrame { ~EndFrame() { prof::endFrame(); } } endFrame;   // after frameScope has added its time
    winW = w > 0 ? w : 1;
    winH = h > 0 ? h : 1;
    layout();
    clock += dt;

    fpsTimer += dt;
    ++fpsFrames;
    if (fpsTimer >= 0.5f) { fps = (int)(fpsFrames / fpsTimer + 0.5f); fpsTimer = 0; fpsFrames = 0; }
    if (statusTime > 0) statusTime -= dt;

    plat::Input in = input;
    if (in.pressed[plat::KEY_F3]) showPerf = !showPerf;
    ++frameNo;
    std::vector<std::string> dropped;
    if (plat::takeDroppedFiles(dropped) && !playing) importFiles(dropped);

    // an open context menu (and the INSERT window next to it): a click outside closes them and does nothing else
    if (!menu.open && !picker.standalone) picker.open = false;
    if ((menu.open || picker.open) && !playing) {
        bool inMenu = menu.open && in.mouseX >= menu.x && in.mouseX < menu.x + menu.w && in.mouseY >= menu.y && in.mouseY < menu.y + menu.h;
        bool inPicker = overPicker(in.mouseX, in.mouseY);
        if ((in.mousePressed[plat::MOUSE_LEFT] || in.mousePressed[plat::MOUSE_RIGHT]) && !inMenu && !inPicker) {
            menu.open = false;
            picker.open = picker.standalone = false;
            in.mousePressed[plat::MOUSE_LEFT] = in.mousePressed[plat::MOUSE_RIGHT] = false;
        }
        picker.wheel = 0;
        if (inPicker) { picker.wheel = in.wheel; in.wheel = 0; }
        if (in.pressed[plat::KEY_ESC]) {
            menu.open = false;
            picker.open = picker.standalone = false;
            in.pressed[plat::KEY_ESC] = false;
        }
    }

    // Esc with the color picker open only closes the picker
    if (ui.colorPickerOpen() && in.pressed[plat::KEY_ESC] && !ui.wantsKeyboard()) {
        ui.closeColorPicker();
        in.pressed[plat::KEY_ESC] = false;
    }
    bool modal = askExit != Exit::None || showSettings || showJoin || showBuild;
    if (!playing && !modal) handleSplitters(in);
    else plat::setCursor(plat::CURSOR_ARROW);

    claudeCheck += dt;
    if (claudeCheck > 1.0) { claudeCheck = 0; refreshClaude(); }
    if (claudeFlash > 0) claudeFlash -= dt;
    if (keepOffer && !playing) { keepTimer -= dt; if (keepTimer <= 0) keepOffer = false; }

    // Play updates lay out the GUI before input and refresh the scene after scripts.
    if (!playing || rewinding) {
        scene.refresh();
        layoutGui();
    }
    if (!playing) updateCamAnim(dt);
    if (hasProject && !playing && collapsed != collapsedSaved) saveCollapsed();   // folded groups are remembered
    if (playing && rewinding) rewindUpdate(in, dt);
    else if (playing) playUpdate(in, dt);
    else if (!modal) {
        // the INSERT window and the color picker are on top: the view under them doesn't get the mouse
        if (overPicker(in.mouseX, in.mouseY) || ui.overColorPicker(in.mouseX, in.mouseY) || overViewCube(in.mouseX, in.mouseY)) {
            plat::Input under = in;
            for (int b = 0; b < plat::MOUSE_COUNT; ++b) under.mousePressed[b] = under.mouseReleased[b] = false;
            under.wheel = 0;
            editorUpdate(under, dt);
        } else editorUpdate(in, dt);
    }
    if (!playing && animEdit) animatorUpdate(dt);
    if (!playing && (showJoin || mpJoining)) {
        mpBrowser.update(dt);
        mp.update(dt);
        if (mpJoining && mp.state() == net::State::Joined) {
            // the host's world: play it; afterwards our own scene comes back
            mpJoining = false;
            closeAnimator();
            beforeJoin = scene;
            Scene s;
            if (!s.deserialize(mp.scene())) { joinError = "The host's scene couldn't be read"; mp.leave(); }
            else {
                scene = s;
                showJoin = false;
                mpJoined = true;
                startPlay();
                addOutput("--- joined " + mp.gameName() + " as " + mp.myName() + " ---", false);
            }
        } else if (mpJoining && mp.state() == net::State::Failed) {
            mpJoining = false;
            joinError = mp.error();
        }
    }
    if (!playing) scene.refresh();
    if (!playing) vfx::update(scene, dt, false);   // live preview of effects in the editor
    if (!playing && !modal) {
        diskCheck += dt;
        if (diskCheck > 0.5) { diskCheck = 0; checkDiskChanges(); }
    }
    if (!playing) {
        // sounds previewed in the editor: forget them when they end
        for (Entity& e : scene.entities)
            if (e.voice && !audio::isPlaying(e.voice)) e.voice = 0;
    }

    // the open script must still exist; outside changes (undo) update the editor
    if (code.isOpen() && !playing) {
        const Entity* se = scene.find(code.scriptId);
        if (!se || se->kind != Kind::Script) closeScript();
        else if (!code.focused && se->source != code.text()) code.setText(se->source);
    }

    Light light = makeLight(scene.lighting);
    light.points = scene.pointLights();
    if (thumbPending && !playing) captureThumbnail(light);
    renderer.clear(winW, winH, theme::bgDark);
    if (playing && rewinding) {
        drawScene(rewindCam, light, false);
        // the player at that moment: a see-through figure
        if (rewindFrame >= 0) {
            const TLFrame& f = timeline.frame(rewindFrame);
            DrawParams gp;
            gp.tint = {0.35f, 0.75f, 1.0f};
            gp.alpha = 0.55f;
            gp.emissive = 0.5f;
            renderer.drawMesh(meshes[(int)Shape::Cylinder], mat4::translate(f.playerPos + vec3(0, 0.875f, 0)) * mat4::scale({0.6f, 1.75f, 0.6f}), gp);
            vec3 head = f.playerPos + vec3(0, 1.62f, 0);
            vec3 look{std::sin(f.yaw) * std::cos(f.pitch), std::sin(f.pitch), -std::cos(f.yaw) * std::cos(f.pitch)};
            renderer.drawLines({{head, {1, 1, 0.4f}}, {head + look * 1.2f, {1, 1, 0.4f}}}, false);
        }
        if (const Entity* se = scene.find(rewindSel)) {
            if (se->hasTransform()) {
                AABB b = se->isMarker() ? AABB{se->pos - vec3(0.2f, 0.2f, 0.2f), se->pos + vec3(0.2f, 0.2f, 0.2f)} : se->bounds();
                vec3 c[8];
                for (int i = 0; i < 8; ++i) c[i] = {(i & 1) ? b.max.x : b.min.x, (i & 2) ? b.max.y : b.min.y, (i & 4) ? b.max.z : b.min.z};
                std::vector<LineVert> lines;
                const int edges[12][2] = {{0,1},{2,3},{4,5},{6,7},{0,2},{1,3},{4,6},{5,7},{0,4},{1,5},{2,6},{3,7}};
                for (auto& ed : edges) { lines.push_back({c[ed[0]], {1, 0.6f, 0.1f}}); lines.push_back({c[ed[1]], {1, 0.6f, 0.1f}}); }
                renderer.drawLines(lines, false);
            }
        }
        drawRewindHud(in);
    } else if (playing) {
        light.flashlight = flashlight;
        drawScene(viewCam, light, false);
        prof::Scope us(prof::Ui);
        drawPlayHud(in);
    } else {
        if (!(showCode && code.isOpen())) drawScene(edCam, light, true);
        prof::Scope us(prof::Ui);
        drawUI(in);
        updateHistory(in);
    }
}

// ================================================================ editor: input

static GizmoMode effectiveMode(GizmoMode m, bool single, const Entity* e) {
    if (single && e && e->isMarker()) return GizmoMode::Move;  // lights and effects only move
    return m;
}

void Editor::editorUpdate(const plat::Input& in, float dt) {
    bool mouseInView = inViewport(in.mouseX, in.mouseY) && !menu.open && !(showCode && code.isOpen());

    // fly camera: hold right mouse + WASD
    if (in.mousePressed[plat::MOUSE_RIGHT] && mouseInView && !ui.busy()) {
        flying = true;
        plat::setMouseLocked(true);
    }
    if (flying && !in.mouseDown[plat::MOUSE_RIGHT]) {
        flying = false;
        plat::setMouseLocked(false);
    }
    if (flying) {
        edCam.yaw += in.mouseDX * 0.0025f;
        edCam.pitch = clampf(edCam.pitch - in.mouseDY * 0.0025f, -1.55f, 1.55f);
        if (in.wheel != 0) flySpeed = clampf(flySpeed * (in.wheel > 0 ? 1.25f : 0.8f), 1.0f, 120.0f);
        vec3 move;
        if (in.down[plat::KEY_W]) move += edCam.forward();
        if (in.down[plat::KEY_S]) move -= edCam.forward();
        if (in.down[plat::KEY_D]) move += edCam.right();
        if (in.down[plat::KEY_A]) move -= edCam.right();
        if (in.down[plat::KEY_E]) move += vec3(0, 1, 0);
        if (in.down[plat::KEY_Q]) move -= vec3(0, 1, 0);
        float sp = flySpeed * (in.down[plat::KEY_SHIFT] ? 3.0f : 1.0f);
        if (length(move) > 0) edCam.pos += normalize(move) * sp * dt;
        return;
    }

    // wheel = zoom, middle button = pan camera
    if (mouseInView && !ui.busy()) {
        if (in.wheel != 0) edCam.pos += edCam.forward() * in.wheel * 1.5f;
        if (in.mouseDown[plat::MOUSE_MIDDLE]) {
            vec3 up = cross(edCam.right(), edCam.forward());
            edCam.pos += (edCam.right() * -in.mouseDX + up * in.mouseDY) * 0.02f;
        }
    }

    handleShortcuts(in);

    std::vector<int> ids;
    vec3 pivot;
    bool single = false;
    transformTargets(ids, pivot, single);
    const Entity* first = ids.empty() ? nullptr : scene.find(ids[0]);
    GizmoMode mode = effectiveMode(gizmo, single, first);

    // gizmo: hover
    gizmoHover = -1;
    if (!ids.empty() && gizmoDrag < 0 && mouseInView && !ui.busy()) {
        float cx, cy;
        if (worldToScreen(pivot, cx, cy)) {
            float best = 9.0f * ui.s / 2.0f + 4.0f;
            for (int a = 0; a < 3; ++a) {
                if (mode == GizmoMode::Rotate && !single && a != 1) continue;  // groups rotate around Y only
                float tx, ty;
                if (!worldToScreen(pivot + gizmoAxis(a, single, first) * gizmoSize(pivot), tx, ty)) continue;
                // mouse distance from the segment center -> axis tip
                float dx = tx - cx, dy = ty - cy;
                float len2 = dx * dx + dy * dy;
                if (len2 < 1) continue;
                float t = clampf(((in.mouseX - cx) * dx + (in.mouseY - cy) * dy) / len2, 0.15f, 1.1f);
                float px = cx + dx * t - in.mouseX, py = cy + dy * t - in.mouseY;
                float d = std::sqrt(px * px + py * py);
                if (d < best) { best = d; gizmoHover = a; }
            }
        }
    }

    // left click: gizmo or object selection
    if (in.mousePressed[plat::MOUSE_LEFT] && mouseInView && !ui.busy()) {
        if (gizmoHover >= 0) {
            gizmoDrag = gizmoHover;
            dragMouseX = in.mouseX;
            dragMouseY = in.mouseY;
            dragPivot = pivot;
            dragOrig.clear();
            for (int id : ids) dragOrig.push_back(*scene.find(id));
            float cx, cy, tx, ty;
            float size = gizmoSize(pivot);
            worldToScreen(pivot, cx, cy);
            worldToScreen(pivot + gizmoAxis(gizmoDrag, single, first) * size, tx, ty);
            float dx = tx - cx, dy = ty - cy;
            float len = std::sqrt(dx * dx + dy * dy);
            dragDirX = dx / len;
            dragDirY = dy / len;
            dragPxPerUnit = len / size;
        } else if (int gid = gui::hit(scene, guiLayout, in.mouseX, in.mouseY, gui::Hit::Any)) {
            // GUI elements are on top of the 3D view: select and start dragging
            bool additive = in.down[plat::KEY_CTRL] || in.down[plat::KEY_SHIFT];
            if (!(isSelected(gid) && !additive)) select(gid, additive);
            guiDrag = gid;
            guiDragX = in.mouseX;
            guiDragY = in.mouseY;
            guiOrig.clear();
            for (int id : selection)
                if (const Entity* ge = scene.find(id)) if (ge->isGui()) guiOrig.push_back({id, ge->gpos});
        } else {
            vec3 o, d;
            mouseRay(in.mouseX, in.mouseY, o, d);
            int hit = scene.pick(o, d, true);
            int id = hit >= 0 ? scene.entities[hit].id : 0;
            // clicking a part of a model selects the whole model (Alt = the part itself)
            if (id && !in.down[plat::KEY_ALT]) {
                const Entity* e = scene.find(id);
                int top = 0;
                while (e && !isService(e->parent)) {
                    const Entity* p = scene.find(e->parent);
                    if (p && p->kind == Kind::Model) top = p->id;
                    e = p;
                }
                if (top) id = top;
            }
            bool additive = in.down[plat::KEY_CTRL] || in.down[plat::KEY_SHIFT];
            if (id) select(id, additive);
            else if (!additive) clearSelection();
        }
    }

    // dragging GUI elements (snap: 5 pixels)
    if (guiDrag) {
        if (!in.mouseDown[plat::MOUSE_LEFT]) {
            guiDrag = 0;
        } else {
            float dx = in.mouseX - guiDragX, dy = in.mouseY - guiDragY;
            if (snap) { dx = std::round(dx / 5) * 5; dy = std::round(dy / 5) * 5; }
            for (auto& o : guiOrig)
                if (Entity* ge = scene.find(o.first)) { ge->gpos.ox = o.second.ox + dx; ge->gpos.oy = o.second.oy + dy; }
        }
    }

    // gizmo dragging
    if (gizmoDrag >= 0) {
        bool ok = in.mouseDown[plat::MOUSE_LEFT] && !dragOrig.empty();
        for (const Entity& o : dragOrig) if (!scene.find(o.id)) ok = false;
        if (!ok) {
            gizmoDrag = -1;
            dragOrig.clear();
        } else {
            float px = (in.mouseX - dragMouseX) * dragDirX + (in.mouseY - dragMouseY) * dragDirY;
            float units = px / dragPxPerUnit;
            int a = gizmoDrag;
            bool one = dragOrig.size() == 1 && single;
            if (mode == GizmoMode::Move) {
                vec3 axis = gizmoAxis(a, false, nullptr);
                float d = units;
                if (one) {
                    float v = (&dragOrig[0].pos.x)[a] + units;
                    if (snap) v = std::round(v * 4.0f) / 4.0f;
                    d = v - (&dragOrig[0].pos.x)[a];
                } else if (snap) {
                    d = std::round(d * 4.0f) / 4.0f;
                }
                for (const Entity& o : dragOrig) scene.find(o.id)->pos = o.pos + axis * d;
            } else if (mode == GizmoMode::Rotate) {
                float ang = px * 0.6f;
                auto wrap = [](float v) { while (v > 180) v -= 360; while (v < -180) v += 360; return v; };
                if (one) {
                    float v = (&dragOrig[0].rot.x)[a] + ang;
                    if (snap) v = std::round(v / 15.0f) * 15.0f;
                    (&scene.find(dragOrig[0].id)->rot.x)[a] = wrap(v);
                } else {
                    if (snap) ang = std::round(ang / 15.0f) * 15.0f;
                    mat4 r = mat4::rotateY(-ang * DEG);
                    for (const Entity& o : dragOrig) {
                        Entity* e = scene.find(o.id);
                        e->pos = dragPivot + r.transformDir(o.pos - dragPivot);
                        e->rot.y = wrap(o.rot.y + ang);
                    }
                }
            } else {
                float size = gizmoSize(dragPivot);
                if (one && !in.down[plat::KEY_SHIFT]) {
                    float v = (&dragOrig[0].scale.x)[a] + units;
                    if (snap) v = std::round(v * 4.0f) / 4.0f;
                    (&scene.find(dragOrig[0].id)->scale.x)[a] = std::fmax(v, 0.05f);
                } else {
                    // uniform scale (Shift, or several objects around their pivot)
                    float f = std::fmax(1.0f + units / size, 0.05f);
                    if (snap) f = std::fmax(std::round(f * 20.0f) / 20.0f, 0.05f);
                    for (const Entity& o : dragOrig) {
                        Entity* e = scene.find(o.id);
                        if (!one) e->pos = dragPivot + (o.pos - dragPivot) * f;
                        if (!e->isMarker())
                            e->scale = {std::fmax(o.scale.x * f, 0.02f), std::fmax(o.scale.y * f, 0.02f), std::fmax(o.scale.z * f, 0.02f)};
                    }
                }
            }
        }
    }
}

void Editor::handleShortcuts(const plat::Input& in) {
    bool ctrl = in.down[plat::KEY_CTRL];
    if (code.focused && showCode && code.isOpen()) {
        // the code editor has the keyboard: only save and play stay global
        if (ctrl && in.pressed[plat::KEY_S]) saveScene();
        if (in.pressed[plat::KEY_F5]) startPlay();
        if (in.pressed[plat::KEY_F6]) startPlay(true);
        return;
    }
    if (ui.wantsKeyboard() || flying) return;
    if (ctrl) {
        if (in.pressed[plat::KEY_Z]) undo();
        if (in.pressed[plat::KEY_Y]) redo();
        if (in.pressed[plat::KEY_S]) saveScene();
        if (in.pressed[plat::KEY_D]) duplicateSelected();
        if (in.pressed[plat::KEY_G]) groupSelected(in.down[plat::KEY_ALT] ? Kind::Folder : Kind::Model);
        if (in.pressed[plat::KEY_U]) ungroupSelected();
        if (in.pressed[plat::KEY_I]) {
            std::vector<std::string> files;
            if (plat::openFileDialog(files)) importFiles(files);
        }
        return;
    }
    if (in.pressed[plat::KEY_W]) gizmo = GizmoMode::Move;
    if (in.pressed[plat::KEY_E]) gizmo = GizmoMode::Rotate;
    if (in.pressed[plat::KEY_R]) gizmo = GizmoMode::Scale;
    if (in.pressed[plat::KEY_DELETE]) deleteSelected();
    if (in.pressed[plat::KEY_F]) focusSelected();
    if (in.pressed[plat::KEY_F2] && scene.find(primary())) ui.requestFocus("name");
    if (in.pressed[plat::KEY_ESC]) clearSelection();
    if (in.pressed[plat::KEY_F5]) startPlay();
    if (in.pressed[plat::KEY_F6]) startPlay(true);
}

// History: when the user finishes a change (releases the mouse, finishes typing), the previous state is stored.
void Editor::updateHistory(const plat::Input& in) {
    if (in.mouseDown[plat::MOUSE_LEFT] || ui.busy() || gizmoDrag >= 0) return;
    if (code.focused && showCode && code.isOpen()) return;  // typing: one undo step when you leave the editor
    const std::string& now = currentText(true);
    if (now != committed) {
        undoStack.push_back(committed);
        if (undoStack.size() > 200) undoStack.erase(undoStack.begin());
        redoStack.clear();
        committed = now;
    }
}

void Editor::undo() {
    if (undoStack.empty()) { status("NOTHING TO UNDO"); return; }
    redoStack.push_back(sceneText());
    scene.deserialize(undoStack.back());
    undoStack.pop_back();
    committed = scene.serialize();
    animatorResync();
    pruneSelection();
    status("UNDONE (CTRL+Z)");
}

void Editor::redo() {
    if (redoStack.empty()) { status("NOTHING TO REDO"); return; }
    undoStack.push_back(sceneText());
    scene.deserialize(redoStack.back());
    redoStack.pop_back();
    committed = scene.serialize();
    animatorResync();
    pruneSelection();
    status("REDONE (CTRL+Y)");
}

// ================================================================ editor: actions

int Editor::insertParent() const {
    int p = primary();
    if (p == WORKSPACE || p == GAMESTORAGE || p == GUI_SERVICE) return p;
    const Entity* e = scene.find(p);
    if (!e) return WORKSPACE;
    if (e->isGroup()) return e->id;
    return e->parent;  // next to the selected object
}

// where a new object of this kind goes, given the selection
int Editor::insertParentFor(Kind kind) const {
    int p = insertParent();
    const Entity* sel = scene.find(primary());
    if (kind == Kind::Frame || kind == Kind::TextLabel || kind == Kind::TextButton || kind == Kind::ImageLabel || kind == Kind::TextBox) {
        if (sel && sel->kind == Kind::Frame) return sel->id;   // inside the selected frame
        if (primary() == GUI_SERVICE || (sel && sel->isGui())) return sel && sel->isGui() ? sel->parent : GUI_SERVICE;
        return GUI_SERVICE;
    }
    if (kind == Kind::Effect && sel && sel->isGeometry()) return sel->id;   // on the part, moves with it
    if (kind == Kind::Sound) {
        if (sel && (sel->isGeometry() || sel->kind == Kind::Light)) return sel->id;   // a 3D sound in the part
        if (sel && sel->isGui()) return GUI_SERVICE;
        return p == GUI_SERVICE ? GUI_SERVICE : p;
    }
    if (p == GUI_SERVICE || (scene.find(p) && scene.find(p)->isGui())) return kind == Kind::Script ? p : WORKSPACE;
    return p;
}

vec3 Editor::placeInFront(float height) {
    // on the surface the camera is looking at
    vec3 o, d;
    mouseRay(vx + vw * 0.5f, vy + vh * 0.5f, o, d);
    float dist = 0;
    int hit = scene.pick(o, d, false, &dist);
    vec3 p;
    if (hit >= 0 && dist < 60) p = o + d * dist;
    else if (d.y < -0.05f && -o.y / d.y < 60) p = o + d * (-o.y / d.y);
    else p = o + d * 8.0f;
    p.y += height * 0.5f;
    if (snap) { p.x = std::round(p.x * 2) / 2; p.z = std::round(p.z * 2) / 2; p.y = std::round(p.y * 4) / 4; }
    return p;
}

void Editor::addObject(Kind kind, Shape shape, int preset) {
    if (kind == Kind::Part && shape == Shape::Spawn) {
        if (const Entity* sp = scene.spawn()) {
            select(sp->id);
            status("PLAYER START ALREADY EXISTS - SELECTED IT");
            return;
        }
    }
    int parent = insertParentFor(kind);
    if (kind == Kind::Animation) {
        // an Animation goes into what it moves: the selected Model, or the Model the selected part is in, or the part
        const Entity* sel = scene.find(primary());
        if (sel && !sel->hasTransform() && !sel->isGroup()) sel = scene.find(sel->parent);
        if (sel && sel->hasTransform() && !sel->isGui()) {
            const Entity* top = sel;
            for (const Entity* q = scene.find(sel->parent); q; q = scene.find(q->parent))
                if (q->kind == Kind::Model) top = q;
            sel = top;
        }
        if (!sel || sel->isGui() || isService(sel->id) || (!sel->hasTransform() && !sel->isGroup())) {
            status("SELECT A MODEL OR A PART TO ANIMATE FIRST");
            return;
        }
        parent = sel->id;
    }
    Entity& e = scene.add(kind, shape, parent);
    if (preset == 1) {        // crystal
        e.scale = {0.5f, 0.5f, 0.5f};
        e.color = {0.25f, 0.95f, 1.0f};
        e.glow = true;
        e.solid = false;
        e.castShadow = false;
        e.behavior = Behavior::Collect;
        e.name = scene.uniqueName("Crystal");
    } else if (preset == 2) { // lava
        e.scale = {3, 0.2f, 3};
        e.color = {1.0f, 0.35f, 0.08f};
        e.glow = true;
        e.behavior = Behavior::Lava;
        e.name = scene.uniqueName("Lava");
    } else if (preset == 3) { // goal
        e.scale = {2, 0.2f, 2};
        e.color = {1.0f, 0.82f, 0.2f};
        e.glow = true;
        e.behavior = Behavior::Goal;
        e.name = scene.uniqueName("Goal");
    }
    int id = e.id;
    if (e.hasTransform()) {
        float h = kind == Kind::Light ? 4.0f : kind == Kind::Effect ? 1.0f : e.scale.y;
        vec3 p = placeInFront(h);
        const Entity* par = scene.find(parent);
        if (kind == Kind::Effect && par && par->isGeometry()) p = par->pos + vec3(0, par->bounds().max.y - par->pos.y, 0);
        scene.find(id)->pos = p;
    }
    if (!isService(parent)) collapsed.erase(parent);
    select(id);
    status("ADDED: " + scene.find(id)->name);
    if (kind == Kind::Script) openScript(id);
    if (kind == Kind::Animation) openAnimator(id);
    if (kind == Kind::Sound && soundList.empty()) status("ADDED: " + scene.find(id)->name + " - IMPORT A .WAV, .OGG OR .MP3 FILE TO USE IT");
}

void Editor::importFiles(const std::vector<std::string>& paths) {
    for (const std::string& p : paths) {
        std::string rel, err;
        if (gltf::isGltfFile(p)) {
            closeAnimator();
            gltf::Result r;
            vec3 at = placeInFront(0);
            if (!gltf::importInto(p, scene, insertParent() == GUI_SERVICE ? WORKSPACE : insertParent(), at, r, err)) {
                status("IMPORT FAILED: " + err);
                continue;
            }
            collapsed.erase(r.model);
            select(r.model);
            char buf[200];
            std::snprintf(buf, sizeof(buf), "IMPORTED: %s (%d MESH%s, %d TRIANGLES, %d ANIMATION%s)", scene.find(r.model)->name.c_str(),
                          r.meshes, r.meshes == 1 ? "" : "ES", r.triangles, r.animations, r.animations == 1 ? "" : "S");
            status(buf);
            for (const std::string& n : r.notes) addOutput("Import: " + n, false);
            continue;
        }
        if (!assets::importFile(p, rel, err)) { status("IMPORT FAILED: " + err); continue; }
        if (audio::isSoundFile(rel)) {
            soundList = assets::listSounds();
            std::string err = audio::loadError(rel);
            if (!err.empty()) { status("IMPORT FAILED: " + err); continue; }
            // into the selected Sound, or a new Sound (inside the selected part = 3D sound)
            Entity* sel = scene.find(primary());
            int id;
            if (sel && sel->kind == Kind::Sound) {
                id = sel->id;
            } else {
                Entity& e = scene.add(Kind::Sound, Shape::Cube, insertParentFor(Kind::Sound));
                std::string stem = assets::fileName(rel);
                stem = stem.substr(0, stem.find_last_of('.'));
                bool used = false;
                for (const Entity& o : scene.entities) if (o.id != e.id && o.name == stem) used = true;
                e.name = used ? scene.uniqueName(stem) : stem;
                id = e.id;
            }
            scene.find(id)->audio = rel;
            select(id);
            char buf[160];
            std::snprintf(buf, sizeof(buf), "IMPORTED SOUND: %s (%.1f S)", assets::fileName(rel).c_str(), audio::length(rel));
            status(buf);
            continue;
        }
        if (assets::isModelFile(rel)) {
            ModelAsset* m = assets::model(rel);
            if (!m->ok) { status("IMPORT FAILED: " + m->error); continue; }
            int parent = insertParent();
            Entity& e = scene.add(Kind::MeshPart, Shape::Cube, parent);
            e.mesh = rel;
            std::string stem = assets::fileName(rel);
            stem = stem.substr(0, stem.find_last_of('.'));
            bool used = false;
            for (const Entity& o : scene.entities) if (o.id != e.id && o.name == stem) used = true;
            e.name = used ? scene.uniqueName(stem) : stem;
            // make huge or tiny models a usable size (the real size can be set in Properties)
            vec3 ext = m->bmax - m->bmin;
            float mx = std::fmax(ext.x, std::fmax(ext.y, ext.z));
            float f = mx > 30.0f ? 4.0f / mx : (mx < 0.1f ? 1.0f / mx : 1.0f);
            e.scale = {f, f, f};
            int id = e.id;
            scene.find(id)->pos = placeInFront(ext.y * f);
            select(id);
            char buf[160];
            std::snprintf(buf, sizeof(buf), "IMPORTED MODEL: %s (%d TRIANGLES)", scene.find(id)->name.c_str(), m->triangles);
            status(buf);
        } else {
            textureList = assets::listTextures();
            int applied = 0;
            for (int id : selection) {
                Entity* e = scene.find(id);
                if (e && e->isGeometry()) { e->texture = rel; ++applied; }
            }
            status("IMPORTED TEXTURE: " + assets::fileName(rel) +
                   (applied ? " - APPLIED TO THE SELECTION" : " - CHOOSE IT IN PROPERTIES > TEXTURE"));
        }
    }
}

void Editor::deleteSelected() {
    std::vector<int> roots = selectionRoots(scene, selection);
    if (roots.empty()) return;
    std::string name = scene.find(roots[0])->name;
    for (int id : roots) scene.removeTree(id);
    selection.clear();
    status(roots.size() == 1 ? "DELETED: " + name + "  (CTRL+Z TO UNDO)"
                             : "DELETED " + std::to_string(roots.size()) + " OBJECTS  (CTRL+Z TO UNDO)");
}

void Editor::duplicateSelected() {
    std::vector<int> roots = selectionRoots(scene, selection);
    std::vector<int> created;
    for (int id : roots) {
        int parent = scene.find(id)->parent;
        int n = scene.duplicate(id, parent);
        if (!n) { status("THERE CAN BE ONLY ONE PLAYER START"); continue; }
        created.push_back(n);
        std::vector<int> all{n};
        scene.descendants(n, all);
        for (int d : all) {
            Entity* e = scene.find(d);
            if (e->hasTransform()) e->pos.x += 1.0f;
        }
    }
    if (created.empty()) return;
    selection = created;
    status(created.size() == 1 ? "DUPLICATED: " + scene.find(created[0])->name
                               : "DUPLICATED " + std::to_string(created.size()) + " OBJECTS");
}

void Editor::groupSelected(Kind kind) {
    std::vector<int> roots = selectionRoots(scene, selection);
    if (roots.empty()) return;
    for (int id : roots)
        if (scene.find(id)->isGui()) { status("GUI ELEMENTS CAN'T BE GROUPED - PUT THEM IN A FRAME INSTEAD"); return; }
    int parent = scene.find(roots[0])->parent;
    int g = scene.add(kind, Shape::Cube, parent).id;
    for (int id : roots) scene.setParent(id, g);
    selection = {g};
    collapsed.erase(g);
    status(std::string(kind == Kind::Model ? "GROUPED AS MODEL: " : "GROUPED AS FOLDER: ") + scene.find(g)->name);
}

void Editor::ungroupSelected() {
    std::vector<int> freed;
    for (int id : selectionRoots(scene, selection)) {
        Entity* g = scene.find(id);
        if (!g || !g->isGroup()) continue;
        int parent = g->parent;
        for (int k : scene.children(id)) {
            scene.setParent(k, parent);
            freed.push_back(k);
        }
        scene.removeTree(id);
    }
    if (freed.empty()) { status("SELECT A MODEL OR FOLDER TO UNGROUP"); return; }
    selection = freed;
    status("UNGROUPED " + std::to_string(freed.size()) + " OBJECTS");
}

void Editor::moveSelectedTo(int parent) {
    int moved = 0;
    for (int id : selectionRoots(scene, selection))
        if (scene.setParent(id, parent)) ++moved;
    if (moved) {
        collapsed.erase(parent);
        status("MOVED " + std::to_string(moved) + (moved == 1 ? " OBJECT TO " : " OBJECTS TO ") + displayName(parent));
    } else {
        status("CANNOT MOVE THERE");
    }
}

void Editor::focusSelected() {
    AABB b;
    if (!selectionBounds(b)) return;
    vec3 c = (b.min + b.max) * 0.5f;
    float r = length(b.max - b.min) * 0.5f + 1.0f;
    edCam.pos = c - edCam.forward() * (r * 2.2f + 2.0f);
}

// ================================================================ coordinate conversions

bool Editor::worldToScreen(const vec3& p, float& sx, float& sy) const {
    if (viewProj.transformW(p) <= 0.01f) return false;
    vec3 n = viewProj.transformPoint(p);
    sx = vx + (n.x * 0.5f + 0.5f) * vw;
    sy = vy + (1.0f - (n.y * 0.5f + 0.5f)) * vh;
    return true;
}

void Editor::mouseRay(float mx, float my, vec3& origin, vec3& dir) const {
    const Camera& cam = playing ? viewCam : edCam;
    mat4 proj = mat4::perspective(cam.fov, (float)vw / (float)vh, 0.05f, 1000.0f);
    mat4 view = mat4::lookAt(cam.pos, cam.pos + cam.forward(), {0, 1, 0});
    mat4 inv = (proj * view).inverse();
    float nx = (mx - vx) / vw * 2.0f - 1.0f;
    float ny = 1.0f - (my - vy) / vh * 2.0f;
    vec3 a = inv.transformPoint({nx, ny, -1});
    vec3 b = inv.transformPoint({nx, ny, 1});
    origin = cam.pos;
    dir = normalize(b - a);
}

static mat4 rotationOf(const Entity& e) {
    return mat4::rotateY(-e.rot.y * DEG) * mat4::rotateX(e.rot.x * DEG) * mat4::rotateZ(e.rot.z * DEG);
}

vec3 Editor::gizmoAxis(int axis, bool single, const Entity* e) const {
    vec3 a = axis == 0 ? vec3(1, 0, 0) : (axis == 1 ? vec3(0, 1, 0) : vec3(0, 0, 1));
    if (gizmo == GizmoMode::Scale && single && e && !e->isMarker())
        a = normalize(rotationOf(*e).transformDir(a));  // scale uses the object's local axes
    return a;
}

float Editor::gizmoSize(const vec3& pivot) const {
    return length(pivot - edCam.pos) * 0.16f;
}

// ================================================================ scene rendering

namespace {
struct DrawItem {
    const Mesh* mesh;
    mat4 model;
    DrawParams p;
    bool shadow;
    int  lodShape = -1;   // 0 sphere, 1 cylinder: has simpler versions for far away
};

// the six planes of the camera's view (a point is inside when dot(n, p) + d >= 0 for all)
struct Frustum {
    float pl[6][4];
    explicit Frustum(const mat4& m) {
        // rows of the (column-major) matrix
        auto row = [&](int r, int c) { return m.m[c * 4 + r]; };
        for (int i = 0; i < 3; ++i)
            for (int sgn = 0; sgn < 2; ++sgn) {
                float* p = pl[i * 2 + sgn];
                float k = sgn ? -1.0f : 1.0f;
                for (int c = 0; c < 4; ++c) p[c] = row(3, c) + k * row(i, c);
                float l = std::sqrt(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]);
                if (l > 0) for (float& v : *reinterpret_cast<float(*)[4]>(p)) v /= l;
            }
    }
    bool sphere(const vec3& c, float r) const {
        for (const auto& p : pl)
            if (p[0] * c.x + p[1] * c.y + p[2] * c.z + p[3] < -r) return false;
        return true;
    }
};

// the bounding sphere of a mesh placed with a matrix
static void worldSphere(const Mesh& mesh, const mat4& m, vec3& c, float& r) {
    vec3 lc = (mesh.bmin + mesh.bmax) * 0.5f, he = (mesh.bmax - mesh.bmin) * 0.5f;
    float sx = std::sqrt(m.m[0] * m.m[0] + m.m[1] * m.m[1] + m.m[2] * m.m[2]);
    float sy = std::sqrt(m.m[4] * m.m[4] + m.m[5] * m.m[5] + m.m[6] * m.m[6]);
    float sz = std::sqrt(m.m[8] * m.m[8] + m.m[9] * m.m[9] + m.m[10] * m.m[10]);
    c = m.transformPoint(lc);
    r = length(vec3(he.x * sx, he.y * sy, he.z * sz));
}
}

static vec3 playerColor(int id) {
    static const vec3 pal[8] = {{0.26f, 0.56f, 0.96f}, {0.95f, 0.45f, 0.25f}, {0.35f, 0.80f, 0.40f}, {0.85f, 0.35f, 0.80f},
                                {0.97f, 0.80f, 0.25f}, {0.25f, 0.80f, 0.85f}, {0.90f, 0.30f, 0.35f}, {0.60f, 0.50f, 0.95f}};
    return pal[(unsigned)id % 8];
}

void Editor::drawScene(const Camera& cam, const Light& light, bool editorView) {
    // collect what to draw
    std::optional<prof::Scope> collectScope(std::in_place, prof::Collect);
    std::vector<DrawItem> items;
    items.reserve(scene.entities.size());
    if (playing && !rewinding && mp.active()) {
        // the other players: a body, a head and a visor that shows where they look
        for (const net::PlayerInfo& o : mp.others()) {
            float hgt = o.crouch ? 1.2f : 1.75f;
            DrawItem body{&meshes[(int)Shape::Cylinder], mat4::translate(o.pos + vec3(0, hgt * 0.4f, 0)) * mat4::scale({0.6f, hgt * 0.8f, 0.6f}), {}, true};
            body.p.tint = playerColor(o.id);
            items.push_back(body);
            vec3 head = o.pos + vec3(0, hgt - 0.22f, 0);
            DrawItem hd{&meshes[(int)Shape::Sphere], mat4::translate(head) * mat4::scale({0.46f, 0.46f, 0.46f}), {}, true};
            hd.p.tint = {0.95f, 0.85f, 0.72f};
            items.push_back(hd);
            DrawItem visor{&meshes[(int)Shape::Cube],
                           mat4::translate(head + vec3(std::sin(o.yaw) * 0.2f, 0.03f, -std::cos(o.yaw) * 0.2f)) * mat4::rotateY(-o.yaw) *
                               mat4::scale({0.34f, 0.12f, 0.12f}), {}, false};
            visor.p.tint = {0.1f, 0.12f, 0.16f};
            items.push_back(visor);
        }
    }
    for (const Entity& e : scene.entities) {
        if (!e.live || e.collected || e.isGroup()) continue;
        if (e.isMarker()) {
            if (!editorView) continue;  // light and effect cubes only show in the editor
            DrawItem it{&meshes[(int)Shape::Cube], e.model(), {}, false};
            float m = std::fmax(e.color.x, std::fmax(e.color.y, e.color.z));
            it.p.tint = m > 0.01f ? e.color * (1.0f / m) : vec3(0.2f, 0.2f, 0.2f);
            it.p.emissive = 1.0f;
            if (!e.visible) it.p.alpha = 0.35f;
            items.push_back(it);
            continue;
        }
        if (!e.isGeometry()) continue;  // scripts have nothing to draw
        bool spawn = e.kind == Kind::Part && e.shape == Shape::Spawn;
        if (spawn && !editorView) continue;
        if (!e.visible && !editorView) continue;
        DrawParams p;
        p.tint = e.color;
        p.checker = e.checker;
        p.emissive = e.glow ? 0.85f : 0.0f;
        p.glowPower = e.glow ? 3.0f : 1.0f;
        p.material = e.material;
        p.roughness = e.roughness;
        p.metalness = e.metalness;
        if (!e.normalMap.empty()) p.normalTex = renderer.texture(e.normalMap);
        if (e.material == 8) p.glowPower = 3.5f;   // neon
        p.alpha = 1.0f - clampf(e.transparency, 0, 1);
        if (spawn) { p.alpha = 0.55f; p.emissive = 0.5f; p.glowPower = 1.0f; }
        if (!e.visible) { p.alpha *= 0.25f; p.emissive = 0.5f; }
        bool shadow = e.castShadow && e.visible && !spawn && e.transparency < 0.5f;
        mat4 m = e.model();
        if (e.kind == Kind::Part) {
            p.tex = renderer.texture(e.texture);
            p.texMode = 2;
            p.texScale = e.texScale;
            p.objScale = e.scale;
            int lod = e.shape == Shape::Sphere ? 0 : e.shape == Shape::Cylinder ? 1 : -1;
            items.push_back({&meshes[(int)e.shape], m, p, shadow, lod});
        } else {
            ModelAsset* ma = assets::model(e.mesh);
            if (!ma->ok) {  // missing model file: show a placeholder cube
                DrawParams q = p;
                q.tint = {1.0f, 0.2f, 0.8f};
                items.push_back({&meshes[(int)Shape::Cube], m, q, shadow});
                continue;
            }
            assets::upload(*ma);
            for (const ModelPart& part : ma->parts) {
                DrawParams q = p;
                q.tint = e.color * part.color;
                std::string tex = e.texture.empty() ? part.texture : e.texture;
                q.tex = renderer.texture(tex);
                q.texMode = 1;
                items.push_back({&part.gpu, m, q, shadow});
            }
        }
    }

    collectScope.reset();

    // shadows of the sun and the lamps
    {
        prof::Scope ss(prof::Shadows);
        renderer.beginShadowPass(cam, light);
        for (const DrawItem& it : items)
            if (it.shadow) renderer.shadowMesh(*it.mesh, it.model);
        renderer.endShadowPass();
    }
    std::optional<prof::Scope> drawScope(std::in_place, prof::Draw);

    renderer.farPlane = std::fmax(scene.drawDistance * 1.05f, 50.0f);
    renderer.begin3D(vx, vy, vw, vh, winH, cam, light);
    viewProj = renderer.viewProjection();
    renderer.drawSky();
    {
        // only what the camera sees: outside the view, beyond the draw distance or smaller than a pixel is skipped;
        // round shapes far away use simpler meshes; the rest is drawn in batches (one draw call per mesh and texture)
        Frustum fr(viewProj);
        float pxPerRad = vh / (2.0f * std::tan(cam.fov * 0.5f));   // pixels per (radius / distance)
        float maxDist = scene.drawDistance;
        struct Vis { const DrawItem* it; const Mesh* mesh; float dist; bool blend; };
        std::vector<Vis> vis;
        vis.reserve(items.size());
        int culled = 0;
        for (const DrawItem& it : items) {
            vec3 c; float r;
            worldSphere(*it.mesh, it.model, c, r);
            float dist = length(c - cam.pos);
            float near = dist - r;
            if (near > maxDist || !fr.sphere(c, r)) { ++culled; continue; }
            float px = near > 0.5f ? r / dist * pxPerRad : 1e9f;   // its size on the screen
            if (px < 0.75f) { ++culled; continue; }
            const Mesh* mesh = it.mesh;
            if (it.lodShape >= 0) {
                if (px < 10.0f) mesh = &lodMeshes[1][it.lodShape];
                else if (px < 40.0f) mesh = &lodMeshes[0][it.lodShape];
            }
            vis.push_back({&it, mesh, dist, it.p.alpha < 1.0f || it.p.material == 6});
        }
        lastCulled = culled;
        lastDrawn = (int)vis.size();
        auto sameBatch = [](const Vis& a, const Vis& b) {
            return a.mesh == b.mesh && a.it->p.tex == b.it->p.tex && a.it->p.texMode == b.it->p.texMode && a.it->p.normalTex == b.it->p.normalTex;
        };
        std::vector<InstanceData> batch;
        auto drawRuns = [&](std::vector<Vis>& list, bool blend) {
            size_t i = 0;
            while (i < list.size()) {
                size_t j = i;
                batch.clear();
                while (j < list.size() && sameBatch(list[i], list[j])) { batch.push_back(makeInstance(list[j].it->model, list[j].it->p)); ++j; }
                const DrawParams& p = list[i].it->p;
                renderer.drawInstances(*list[i].mesh, batch.data(), (int)batch.size(), p.tex, p.texMode, p.normalTex, blend);
                i = j;
            }
        };
        std::vector<Vis> opaque, clear;
        for (const Vis& v : vis) (v.blend ? clear : opaque).push_back(v);
        std::sort(opaque.begin(), opaque.end(), [](const Vis& a, const Vis& b) {
            if (a.mesh != b.mesh) return a.mesh < b.mesh;
            if (a.it->p.tex != b.it->p.tex) return a.it->p.tex < b.it->p.tex;
            if (a.it->p.texMode != b.it->p.texMode) return a.it->p.texMode < b.it->p.texMode;
            return a.it->p.normalTex < b.it->p.normalTex;
        });
        drawRuns(opaque, false);
        // see-through objects last, from far to near
        std::sort(clear.begin(), clear.end(), [](const Vis& a, const Vis& b) { return a.dist > b.dist; });
        drawRuns(clear, true);
    }
    // effects: normal particles back to front, then the glowing ones
    {
        std::vector<ParticleVert> glowP, normalP;
        vfx::build(scene, cam, glowP, normalP);
        renderer.drawParticles(normalP, false);
        renderer.drawParticles(glowP, true);
    }
    drawScope.reset();
    {
        prof::Scope ps(prof::Post);
        renderer.endScene();   // post-processing: from here on, drawing goes straight to the window
    }
    if (editorView) drawGrid();

    if (editorView) {
        // arrow showing the player's facing
        if (const Entity* sp = scene.spawn()) {
            vec3 f{std::sin(sp->rot.y * DEG), 0, -std::cos(sp->rot.y * DEG)};
            vec3 a = sp->pos + vec3(0, sp->scale.y * 0.25f, 0);
            vec3 b = a + f * 1.2f;
            vec3 side{-f.z, 0, f.x};
            vec3 g{0.3f, 1.0f, 0.4f};
            renderer.drawLines({{a, g}, {b, g}, {b, g}, {b - f * 0.35f + side * 0.25f, g},
                                {b, g}, {b - f * 0.35f - side * 0.25f, g}}, false);
        }
        drawSelection();
        drawGizmo();
    }
}

void Editor::drawGrid() {
    std::vector<LineVert> lines;
    int n = 30;
    vec3 c1{0.42f, 0.44f, 0.48f}, c2{0.58f, 0.60f, 0.64f};
    for (int i = -n; i <= n; ++i) {
        vec3 c = (i % 10 == 0) ? c2 : c1;
        if (i == 0) continue;
        lines.push_back({{(float)i, 0.002f, (float)-n}, c});
        lines.push_back({{(float)i, 0.002f, (float)n}, c});
        lines.push_back({{(float)-n, 0.002f, (float)i}, c});
        lines.push_back({{(float)n, 0.002f, (float)i}, c});
    }
    lines.push_back({{(float)-n, 0.003f, 0}, theme::axisX});
    lines.push_back({{(float)n, 0.003f, 0}, theme::axisX});
    lines.push_back({{0, 0.003f, (float)-n}, theme::axisZ});
    lines.push_back({{0, 0.003f, (float)n}, theme::axisZ});
    renderer.drawLines(lines, true);
}

static void boxLines(std::vector<LineVert>& lines, const vec3 c[8], const vec3& col) {
    const int edges[12][2] = {{0,1},{2,3},{4,5},{6,7},{0,2},{1,3},{4,6},{5,7},{0,4},{1,5},{2,6},{3,7}};
    for (auto& ed : edges) { lines.push_back({c[ed[0]], col}); lines.push_back({c[ed[1]], col}); }
}

void Editor::drawSelection() {
    std::vector<LineVert> lines;
    const vec3 orange{1.0f, 0.62f, 0.15f}, blue{0.35f, 0.7f, 1.0f};
    for (int id : selection) {
        const Entity* e = scene.find(id);
        if (!e || !e->live) continue;
        vec3 c[8];
        if (e->hasTransform()) {
            vec3 mn, mx;
            e->localBounds(mn, mx);
            mat4 m = e->model();
            for (int i = 0; i < 8; ++i)
                c[i] = m.transformPoint({(i & 1) ? mx.x : mn.x, (i & 2) ? mx.y : mn.y, (i & 4) ? mx.z : mn.z});
            boxLines(lines, c, orange);
            if (e->kind == Kind::Light && e->spot) {
                // a spot light: its cone
                vec3 col = e->color * 0.8f + vec3(0.2f, 0.2f, 0.2f);
                vec3 d = e->spotDirection();
                vec3 u0 = std::fabs(d.y) > 0.9f ? vec3(1, 0, 0) : vec3(0, 1, 0);
                vec3 r = normalize(cross(u0, d)), u = cross(d, r);
                float half = e->spotAngle * 0.5f * DEG;
                float len = e->range * std::cos(half), rad = e->range * std::sin(half);
                vec3 tip = e->pos + d * len;
                lines.push_back({e->pos, col});
                lines.push_back({tip, col});
                for (int i = 0; i < 48; ++i) {
                    auto pt = [&](int k) { float t = k / 48.0f * 2 * PI; return tip + (r * std::cos(t) + u * std::sin(t)) * rad; };
                    lines.push_back({pt(i), col});
                    lines.push_back({pt(i + 1), col});
                    if (i % 12 == 0) { lines.push_back({e->pos, col}); lines.push_back({pt(i), col}); }
                }
            } else if (e->kind == Kind::Light) {
                // the light's range
                vec3 col = e->color * 0.8f + vec3(0.2f, 0.2f, 0.2f);
                for (int a = 0; a < 3; ++a)
                    for (int i = 0; i < 64; ++i) {
                        auto pt = [&](int k) {
                            float t = k / 64.0f * 2 * PI;
                            float x = std::cos(t) * e->range, y = std::sin(t) * e->range;
                            return e->pos + (a == 0 ? vec3(x, y, 0) : (a == 1 ? vec3(x, 0, y) : vec3(0, x, y)));
                        };
                        lines.push_back({pt(i), col});
                        lines.push_back({pt(i + 1), col});
                    }
            }
        } else {
            // a group: the box around everything inside it
            std::vector<int> saved = selection;
            selection = {id};
            AABB b;
            bool any = selectionBounds(b);
            selection = saved;
            if (!any) continue;
            for (int i = 0; i < 8; ++i)
                c[i] = {(i & 1) ? b.max.x : b.min.x, (i & 2) ? b.max.y : b.min.y, (i & 4) ? b.max.z : b.min.z};
            boxLines(lines, c, blue);
        }
    }
    renderer.drawLines(lines, false);
}

void Editor::drawGizmo() {
    std::vector<int> ids;
    vec3 pivot;
    bool single = false;
    transformTargets(ids, pivot, single);
    if (ids.empty()) return;
    const Entity* e = scene.find(ids[0]);
    GizmoMode mode = effectiveMode(gizmo, single, e);
    float size = gizmoSize(pivot);
    vec3 cols[3] = {theme::axisX, theme::axisY, theme::axisZ};
    renderer.setDepthTest(false);
    mat4 rot = mat4::identity();
    if (mode == GizmoMode::Scale && single && e) rot = rotationOf(*e);
    for (int a = 0; a < 3; ++a) {
        if (mode == GizmoMode::Rotate && !single && a != 1) continue;
        vec3 dir = mode == GizmoMode::Scale ? gizmoAxis(a, single, e) : gizmoAxis(a, false, nullptr);
        bool hl = (gizmoDrag == a) || (gizmoDrag < 0 && gizmoHover == a);
        vec3 col = hl ? vec3(1.0f, 0.92f, 0.3f) : cols[a];
        DrawParams p;
        p.tint = col;
        p.emissive = 1.0f;
        // orientation: Y axis is the base, X and Z are rotated
        mat4 axisRot = a == 0 ? mat4::rotateZ(-PI / 2) : (a == 2 ? mat4::rotateX(PI / 2) : mat4::identity());
        float thick = size * 0.025f;
        vec3 mid = pivot + dir * (size * 0.5f);
        renderer.drawMesh(meshes[(int)Shape::Cube], mat4::translate(mid) * rot * axisRot * mat4::scale({thick, size, thick}), p);
        vec3 tip = pivot + dir * size;
        float hs = size * 0.12f;
        if (mode == GizmoMode::Move)
            renderer.drawMesh(meshes[(int)Shape::Pyramid], mat4::translate(tip) * rot * axisRot * mat4::scale({hs, hs * 1.6f, hs}), p);
        else if (mode == GizmoMode::Scale)
            renderer.drawMesh(meshes[(int)Shape::Cube], mat4::translate(tip) * rot * mat4::scale({hs, hs, hs}), p);
        else
            renderer.drawMesh(meshes[(int)Shape::Sphere], mat4::translate(tip) * mat4::scale({hs * 1.3f, hs * 1.3f, hs * 1.3f}), p);
    }
    if (mode == GizmoMode::Rotate) {
        // rings around the axes
        std::vector<LineVert> lines;
        for (int a = 0; a < 3; ++a) {
            if (!single && a != 1) continue;
            vec3 col = (gizmoDrag == a || (gizmoDrag < 0 && gizmoHover == a)) ? vec3(1.0f, 0.92f, 0.3f) : cols[a];
            for (int i = 0; i < 48; ++i) {
                float t0 = i / 48.0f * 2 * PI, t1 = (i + 1) / 48.0f * 2 * PI;
                auto pt = [&](float t) {
                    float c = std::cos(t) * size * 0.7f, s = std::sin(t) * size * 0.7f;
                    if (a == 0) return pivot + vec3(0, c, s);
                    if (a == 1) return pivot + vec3(c, 0, s);
                    return pivot + vec3(c, s, 0);
                };
                lines.push_back({pt(t0), col});
                lines.push_back({pt(t1), col});
            }
        }
        renderer.drawLines(lines, false);
    }
    DrawParams c;
    c.tint = {0.95f, 0.95f, 0.95f};
    c.emissive = 1.0f;
    float cs = size * 0.06f;
    renderer.drawMesh(meshes[(int)Shape::Cube], mat4::translate(pivot) * mat4::scale({cs, cs, cs}), c);
    renderer.setDepthTest(true);
}

// ================================================================ editor UI

void Editor::drawUI(const plat::Input& in) {
    ui.begin(renderer, in, winW, winH);
    if (menu.open && picker.open) {
        float bx = std::fmin(menu.x, picker.x), by = std::fmin(menu.y, picker.y);
        ui.setBlock(bx, by, std::fmax(menu.x + menu.w, picker.x + picker.w) - bx, std::fmax(menu.y + menu.h, picker.y + picker.h) - by);
    } else if (menu.open) ui.setBlock(menu.x, menu.y, menu.w, menu.h);
    else if (picker.open) ui.setBlock(picker.x, picker.y, picker.w, picker.h);
    if (askExit != Exit::None || showSettings || showJoin || showBuild) ui.setBlock(0, 0, (float)winW, (float)winH);
    if (!(showCode && code.isOpen())) drawGui(true);
    drawTopBar();
    drawExplorer(in, winW - rightW, topH, rightW, expH);
    drawProperties(in);
    drawStatusBar();
    drawTabs();
    if (showCode && code.isOpen()) {
        if (code.frame(ui, in, (float)vx, (float)vy, (float)vw, (float)vh, clock)) {
            if (Entity* se = scene.find(code.scriptId)) se->source = code.text();
        }
    }
    drawOutput(in);

    // splitters: a thin line that lights up when it can be dragged
    {
        float s = ui.s;
        int sp = splitDrag ? splitDrag : splitHover;
        vec3 hl = theme::accent;
        float colH = winH - topH - statusH;
        if (sp == 1) ui.rect(leftW - s, topH, 2 * s, colH, hl);
        if (sp == 2) ui.rect(winW - rightW - s, topH, 2 * s, colH, hl);
        if (sp == 3) ui.rect(winW - rightW, propY - s, rightW, 2 * s, hl);
        if (sp == 4) ui.rect(leftW, outY - s, winW - leftW - rightW, 2 * s, hl);
    }

    // hint in the viewport corner
    float s = ui.s;
    if (showCode && code.isOpen()) {
        ui.clearBlock();
        if (menu.open) drawMenu(in);
        if (picker.open) drawPicker(in);
        if (showSettings) drawSettings();
        if (showJoin) drawJoin();
        if (showBuild) drawBuild();
        if (askExit != Exit::None) drawSavePrompt();
        ui.end();
        return;
    }
    const char* modeName = gizmo == GizmoMode::Move ? "MOVE" : (gizmo == GizmoMode::Rotate ? "ROTATE" : "SCALE");
    char buf[96];
    std::snprintf(buf, sizeof(buf), "Tool: %s%s", UI::nice(modeName).c_str(), snap ? "  |  Snap on" : "");
    ui.rect(vx + 6 * s, vy + 6 * s, ui.textW(buf) + 8 * s, 11 * s, theme::bgDark, 0.6f);
    ui.label(vx + 10 * s, vy + 8 * s, buf, theme::text);
    if (claude.connected || claudeWasOn) {
        bool busy = claude.connected && claude.here && (claude.busy || claudeFlash > 0);
        std::string t = !claude.connected ? std::string("CLAUDE DISCONNECTED")
                        : claude.here ? (busy ? "CLAUDE: " + claude.lastAction : "CLAUDE IS CONNECTED")
                                      : "CLAUDE IS ON " + (claude.project.empty() ? std::string("NO PROJECT") : claude.project);
        float bw = 9 * s + ui.textW(t.c_str()) + 8 * s;
        drawClaudeBadge(vx + vw - bw - 6 * s, vy + 6 * s, 11 * s, false);
    }
    drawViewCube();
    if (keepOffer) drawKeepBanner();
    if (flying) {
        const char* f = "FLY: WASD  Q/E DOWN/UP  SHIFT FAST  WHEEL SPEED";
        ui.rect(vx + 6 * s, vy + vh - 17 * s, ui.textW(f) + 8 * s, 11 * s, theme::bgDark, 0.6f);
        ui.label(vx + 10 * s, vy + vh - 15 * s, f, theme::text);
    }
    ui.clearBlock();
    if (menu.open) drawMenu(in);
    if (picker.open) drawPicker(in);
    if (showSettings) drawSettings();
    if (showJoin) drawJoin();
    if (showBuild) drawBuild();
    if (askExit != Exit::None) drawSavePrompt();
    if (showPerf) drawPerf(vx + 8 * s, vy + 30 * s);
    ui.end();
}

void Editor::drawSettings() {
    float s = ui.s;
    ui.rect(0, 0, (float)winW, (float)winH, {0, 0, 0}, 0.55f);
    float w = std::fmin(560 * s, winW - 20 * s), h = std::fmin(380 * s, winH - 20 * s);
    float x = (winW - w) * 0.5f, y = (winH - h) * 0.5f;
    ui.rect(x, y, w, h, theme::bg);
    ui.outline(x, y, w, h, theme::header, s);
    ui.rect(x, y, w, ui.rowH() + 4 * s, theme::header);
    ui.label(x + ui.pad(), y + (ui.rowH() + 4 * s - ui.textH()) * 0.5f, UI::nice("SETTINGS").c_str(), theme::text);
    float bw = ui.rowH() + 4 * s;
    bool close = ui.button("set_close", x + w - bw, y, bw, ui.rowH() + 4 * s, "X", false, &theme::header);
    if (ui.in && ui.in->pressed[plat::KEY_ESC]) close = true;
    float top = y + ui.rowH() + 12 * s;
    settingsui::drawTheme(ui, x + 10 * s, top, w - 20 * s, y + h - top - 8 * s, settingsScroll);
    if (close) showSettings = false;
}

// ---------------------------------------------------------------- the top bar

namespace {
// pixel icons for the top bar ('#' = a pixel), drawn with plain rectangles so they stay sharp at any scale
const char* ICON_FILE[] = {
    "######...", "#....##..", "#....#.#.", "#....####", "#.......#", "#.###...#", "#.......#", "#.####..#", "#.......#", "#.###...#", "#########"};
const char* ICON_INSERT[] = {
    "....#....", "....#....", "....#....", "....#....", "#########", "....#....", "....#....", "....#....", "....#...."};
const char* ICON_IMPORT[] = {
    "....#....", "....#....", "....#....", "..#.#.#..", "...###...", "....#....", ".........", "#.......#", "#.......#", "#########"};
const char* ICON_MOVE[] = {
    ".....#.....", "....###....", "...#.#.#...", ".....#.....", ".#...#...#.", "###########", ".#...#...#.", ".....#.....", "...#.#.#...", "....###....", ".....#....."};
const char* ICON_ROTATE[] = {
    "...#####.#.", "..#.....##.", ".#.....###.", "#..........", "#..........", "#..........", "#.........#", ".#.......#.", "..#.....#..", "...#####..."};
const char* ICON_SCALE[] = {
    ".....######", ".........##", "........#.#", ".......#..#", "######.#...", "#....##....", "#...#.#....", "#..#..#....", "#.....#....", "#.....#....", "#######...."};
const char* ICON_SNAP[] = {
    "###...###", "###...###", "#.#...#.#", "#.#...#.#", "#.#...#.#", "#.#...#.#", "#..#.#..#", ".#.....#.", "..#####.."};
const char* ICON_GROUP[] = {
    "##.##.##.##", "#.........#", "...........", "#.###......", "#.###.....#", "..###.###..", "#.....###.#", "#.....###.#", "...........", "#.........#", "##.##.##.##"};
const char* ICON_FREEZE[] = {
    "...########", "..#.....###", ".#.....#.##", "########..#", "#.##...#..#", "#.#....#..#", "#......#..#", "#......#.#.", "#......##..", "########..."};
const char* ICON_UNDO[] = {
    "...#.......", "..##.......", ".########..", "..##.....#.", "...#......#", "..........#", "..........#", ".........#.", "....#####.."};
const char* ICON_BUILD[] = {
    "...#####...", "..#.....#..", ".#########.", ".#.......#.", ".#..###..#.", ".#.......#.", ".#.......#.", ".#########."};
const char* ICON_TEST[] = {
    "#......", "###....", "#####..", "#######", "#####..", "###....", "#......"};

void drawIcon(UI& ui, const char* const* rows, int n, float cx, float cy, float cell, const vec3& c, bool mirror = false) {
    int w = 0;
    for (int i = 0; i < n; ++i) w = std::max(w, (int)std::strlen(rows[i]));
    float x0 = std::floor(cx - w * cell * 0.5f), y0 = std::floor(cy - n * cell * 0.5f);
    for (int j = 0; j < n; ++j) {
        int len = (int)std::strlen(rows[j]);
        // runs of '#' as one rectangle each
        for (int i = 0; i < len;) {
            if (rows[j][i] != '#') { ++i; continue; }
            int k = i;
            while (k < len && rows[j][k] == '#') ++k;
            float a = mirror ? (w - k) : i;
            ui.rect(x0 + a * cell, y0 + j * cell, (k - i) * cell, cell, c);
            i = k;
        }
    }
}
#define ICON(name) name, (int)(sizeof(name) / sizeof(name[0]))
}  // namespace

// ---------------------------------------------------------------- Explorer icons

namespace {
// 9 x 9 pixel icons. '#' = the main color, '+' = lighter, '-' = darker, 'w' = white, 'k' = black,
// 'r' 'g' 'b' 'y' = fixed red, green, blue, yellow
struct PixelIcon { const char* rows[9]; };
const PixelIcon IC_WORKSPACE = {{"..#####..", ".#+#+#+#.", "#++#+#++#", "#########", "#++#+#++#", "#########", "#++#+#++#", ".#+#+#+#.", "..#####.."}};
const PixelIcon IC_LIGHTING = {{"..#####..", ".#+++++#.", ".#++w++#.", ".#+++++#.", "..#+++#..", "...###...", "...---...", "...---...", "....-...."}};
const PixelIcon IC_STORAGE = {{".........", "#########", "#+++++++#", "#########", ".#+++++#.", ".#++#++#.", ".#+++++#.", ".#+++++#.", ".#######."}};
const PixelIcon IC_GUI = {{"#########", "#+++++++#", "#+w+++++#", "#+++++++#", "#+++++++#", "#########", "...#-#...", "..#####..", "........."}};
const PixelIcon IC_MODEL = {{"..r......", ".rrr.....", "rrrrr.yyy", ".......yyy", "bbb...yyy", "bbb......", "bbb.ggg..", "....ggg..", "....ggg.."}};
const PixelIcon IC_FOLDER = {{".........", "####.....", "#++#####.", "#+++++++#", "#########", "#+++++++#", "#+++++++#", "#+++++++#", "#########"}};
const PixelIcon IC_CUBE = {{"..#######", ".#+++++##", "#######+#", "#-----#+#", "#-----#+#", "#-----#+#", "#-----#-.", "#######..", "........."}};
const PixelIcon IC_SPHERE = {{"...###...", ".##+++##.", ".#+w++++#", "#++++++-#", "#+++++--#", "#++++---#", ".#+----#.", ".##---##.", "...###..."}};
const PixelIcon IC_CYLINDER = {{".#######.", "#+++++++#", ".#######.", "#-------#", "#-------#", "#-------#", "#-------#", ".#######.", "........."}};
const PixelIcon IC_PYRAMID = {{"....#....", "...#+#...", "...#+-#..", "..#++-#..", "..#++--#.", ".#+++--#.", ".#+++---#", "#########", "........."}};
const PixelIcon IC_RAMP = {{".........", "#........", "##.......", "#+#......", "#++##....", "#+++##...", "#+++++##.", "#########", "........."}};
const PixelIcon IC_SPAWN = {{"##.......", "#+##.....", "#+++##...", "#+++++#..", "#+++##...", "###......", "#........", "#........", "#####...."}};
const PixelIcon IC_MESH = {{"....#....", "...#+#...", "..#+#+#..", ".#+#+#+#.", "#########", "#-#-#-#-#", ".#-#-#-#.", "..#####..", "........."}};
const PixelIcon IC_LIGHT = {{"...###...", "..#+++#..", ".#++w++#.", ".#+++++#.", ".#+++++#.", "..#+++#..", "...---...", "...---...", "....-...."}};
const PixelIcon IC_SPOT = {{"..#####..", "..#+++#..", "...#+#...", "...w.w...", "..w...w..", "..w...w..", ".w.....w.", ".w.....w.", "w.......w"}};
const PixelIcon IC_SCRIPT = {{"######...", "#++++##..", "#+--+#+#.", "#++++####", "#+----++#", "#+++++++#", "#+---+++#", "#+++++++#", "#########"}};
const PixelIcon IC_SOUND = {{"....#....", "...##..#.", "#####.#..", "#+++#.#.#", "#+++#.#.#", "#####.#..", "...##..#.", "....#....", "........."}};
const PixelIcon IC_EFFECT = {{"....#....", "....+....", ".#..+..#.", "...+++...", "#+++w+++#", "...+++...", ".#..+..#.", "....+....", "....#...."}};
const PixelIcon IC_ANIMATION = {{"#########", "#k#k#k#k#", "#########", "#+++#+++#", "#+w+#+++#", "#+++#+++#", "#########", "#k#k#k#k#", "#########"}};
const PixelIcon IC_FRAME = {{"#########", "#+++++++#", "#+.....+#", "#+.....+#", "#+.....+#", "#+.....+#", "#+++++++#", "#########", "........."}};
const PixelIcon IC_LABEL = {{"#########", "#########", "...###...", "...###...", "...###...", "...###...", "...###...", "...###...", "........."}};
const PixelIcon IC_BUTTON = {{".........", ".#######.", "#+++++++#", "#+w---++#", "#+++++++#", "#-------#", ".#######.", ".........", "........."}};
const PixelIcon IC_TEXTBOX = {{"#########", "#+++++++#", "#+#+++++#", "#+#+++++#", "#+#+++++#", "#+++++++#", "#########", ".........", "........."}};
const PixelIcon IC_CAR = {{".........", "..#####..", ".#+w+w+#.", "#########", "#+#####+#", "#########", ".kk...kk.", ".kk...kk.", "........."}};
const PixelIcon IC_IMAGE = {{"#########", "#+++++w+#", "#+++++++#", "#++#++++#", "#+###+#+#", "#######+#", "#########", ".........", "........."}};

void drawPixelIcon(UI& ui, const PixelIcon& ic, float x, float y, float cell, const vec3& main, bool dim) {
    auto pick = [&](char ch) -> vec3 {
        vec3 c;
        switch (ch) {
            case '#': c = main; break;
            case '+': c = vec3(std::fmin(main.x * 1.3f + 0.12f, 1.0f), std::fmin(main.y * 1.3f + 0.12f, 1.0f), std::fmin(main.z * 1.3f + 0.12f, 1.0f)); break;
            case '-': c = main * 0.6f; break;
            case 'w': c = {0.96f, 0.97f, 1.0f}; break;
            case 'k': c = {0.08f, 0.08f, 0.1f}; break;
            case 'r': c = {0.92f, 0.32f, 0.28f}; break;
            case 'g': c = {0.35f, 0.80f, 0.40f}; break;
            case 'b': c = {0.30f, 0.58f, 0.98f}; break;
            case 'y': c = {0.98f, 0.82f, 0.25f}; break;
            default: c = main;
        }
        return dim ? c * 0.5f + theme::bg * 0.5f : c;
    };
    for (int j = 0; j < 9; ++j) {
        const char* row = ic.rows[j];
        int len = (int)std::strlen(row);
        for (int i = 0; i < len;) {
            char ch = row[i];
            if (ch == '.') { ++i; continue; }
            int k = i;
            while (k < len && row[k] == ch) ++k;
            ui.rect(x + i * cell, y + j * cell, (k - i) * cell, cell, pick(ch));
            i = k;
        }
    }
}

// the icon and its color for an object (or a service: id < 0)
const PixelIcon& iconFor(const Entity* e, int serviceId, vec3& col) {
    if (!e) {
        if (serviceId == WORKSPACE) { col = {0.30f, 0.60f, 0.95f}; return IC_WORKSPACE; }
        if (serviceId == LIGHTING) { col = {0.95f, 0.80f, 0.25f}; return IC_LIGHTING; }
        if (serviceId == GAMESTORAGE) { col = {0.65f, 0.45f, 0.90f}; return IC_STORAGE; }
        col = {0.95f, 0.45f, 0.60f};
        return IC_GUI;
    }
    switch (e->kind) {
        case Kind::Model:
            if (e->vehicle) { col = {0.85f, 0.2f, 0.2f}; return IC_CAR; }
            col = {0.95f, 0.60f, 0.25f};
            return IC_MODEL;
        case Kind::Folder: col = {0.85f, 0.70f, 0.40f}; return IC_FOLDER;
        case Kind::Light: col = {1.00f, 0.85f, 0.35f}; return e->spot ? IC_SPOT : IC_LIGHT;
        case Kind::Effect: col = {1.00f, 0.50f, 0.85f}; return IC_EFFECT;
        case Kind::MeshPart: col = {0.60f, 0.50f, 0.95f}; return IC_MESH;
        case Kind::Script: col = e->module ? vec3(0.70f, 0.50f, 0.98f) : vec3(0.30f, 0.80f, 0.68f); return IC_SCRIPT;
        case Kind::Sound: col = {0.40f, 0.80f, 0.95f}; return IC_SOUND;
        case Kind::Animation: col = {0.98f, 0.62f, 0.25f}; return IC_ANIMATION;
        case Kind::Frame: col = {0.80f, 0.82f, 0.88f}; return IC_FRAME;
        case Kind::TextLabel: col = {0.85f, 0.87f, 0.92f}; return IC_LABEL;
        case Kind::TextButton: col = {0.45f, 0.70f, 1.00f}; return IC_BUTTON;
        case Kind::TextBox: col = {0.75f, 0.78f, 0.85f}; return IC_TEXTBOX;
        case Kind::ImageLabel: col = {0.45f, 0.75f, 0.55f}; return IC_IMAGE;
        default: break;
    }
    col = e->color;
    switch (e->shape) {
        case Shape::Sphere: return IC_SPHERE;
        case Shape::Cylinder: return IC_CYLINDER;
        case Shape::Pyramid: return IC_PYRAMID;
        case Shape::Ramp: return IC_RAMP;
        case Shape::Spawn: col = {0.35f, 0.85f, 0.45f}; return IC_SPAWN;
        default: return IC_CUBE;
    }
}
}  // namespace

void Editor::freezeSelected() {
    // everything selected, and everything inside selected groups
    std::vector<Entity*> parts;
    for (Entity& e : scene.entities) {
        if (!e.live && scene.rootService(e.id) != GAMESTORAGE) continue;
        if (!e.isGeometry()) continue;
        bool in = false;
        for (int id = e.id; id > 0 && !in; ) {
            if (isSelected(id)) in = true;
            const Entity* q = scene.find(id);
            id = q ? q->parent : 0;
        }
        if (in) parts.push_back(&e);
    }
    if (parts.empty()) { status("SELECT PARTS TO FREEZE"); return; }
    bool all = selectionFrozen();
    for (Entity* e : parts) e->frozen = !all;
    // a selected Model moves as one body when it isn't frozen
    for (int id : selection)
        if (Entity* m = scene.find(id)) if (m->kind == Kind::Model) m->frozen = !all;
    status(std::string(all ? "UNFROZE " : "FROZE ") + std::to_string(parts.size()) + (parts.size() == 1 ? " PART" : " PARTS"));
}

bool Editor::selectionFrozen() const {
    // the selected parts and the parts inside selected groups: all frozen? (an unfrozen Model counts as unfrozen)
    for (int id : selection)
        if (const Entity* m = scene.find(id)) if (m->kind == Kind::Model && !m->frozen) return false;
    bool any = false;
    for (const Entity& e : scene.entities) {
        if (!e.isGeometry()) continue;
        bool in = false;
        for (int id = e.id; id > 0 && !in; ) {
            if (isSelected(id)) in = true;
            const Entity* q = scene.find(id);
            id = q ? q->parent : 0;
        }
        if (!in) continue;
        if (!e.frozen) return false;
        any = true;
    }
    return any;
}

void Editor::openDropdown(int target, const std::vector<std::string>& items, float x, float y) {
    float s = ui.s;
    menu.items = items;
    menu.target = target;
    float w = 0, h = 2 * s;
    for (const std::string& it : items) {
        w = std::fmax(w, it == "@NAME" ? 110 * s : ui.textW(it.c_str()));
        h += it == "-" ? 5 * s : ui.rowH() + (it == "@NAME" ? 4 * s : 0);
    }
    menu.w = w + 16 * s;
    menu.h = h + 2 * s;
    menu.x = std::fmax(2.0f, std::fmin(x, winW - menu.w - 2));
    menu.y = y;
    menu.open = true;
    picker.open = picker.standalone = false;
}

void Editor::drawTopBar() {
    float s = ui.s;
    ui.rect(0, 0, (float)winW, topH, theme::bgDark);
    ui.rect(0, topH - s * 0.5f, (float)winW, s * 0.5f, theme::header);
    float y = 2 * s, h = topH - 4 * s;
    float x = 6 * s;
    // labels under the icons when there is room; icons only on small windows
    bool labels = winW >= 640 * s;
    float cell = s;                       // one icon pixel
    ui.label(x, (topH - ui.textH()) * 0.5f, "SLC", theme::accent);
    x += ui.textW("SLC") + 3 * s;
    ui.label(x, (topH - ui.textH()) * 0.5f, "Engine", theme::text);
    x += ui.textW("Engine") + 10 * s;

    // a big button: an icon with its name under it
    const vec3* iconTint = nullptr;   // a color for the next icon
    auto big = [&](const char* id, const char* const* icon, int n, const char* label, bool on, const vec3* col = nullptr,
                   bool mirror = false) {
        float w = labels ? std::fmax(ui.textW(label) + 10 * s, 24 * s) : 18 * s;
        const vec3 off = theme::bgDark;
        bool r = ui.button(id, x, y, w, h, "", on, col ? col : (on ? nullptr : &off));
        vec3 bg = col ? *col : (on ? theme::accent : theme::bgDark);
        vec3 fg = (col || on) ? theme::textOn(bg) : theme::text;
        float iy = labels ? y + 8 * s : y + h * 0.5f;
        drawIcon(ui, icon, n, x + w * 0.5f, iy, cell, iconTint && !(col || on) ? *iconTint : fg, mirror);
        iconTint = nullptr;
        if (labels) ui.label(x + (w - ui.textW(label)) * 0.5f, y + h - ui.textH() - 3 * s, label, fg);
        x += w;
        return r;
    };
    // the small arrow next to a big button: its dropdown
    auto arrow = [&](const char* id, bool open) {
        float w = 7 * s;
        const vec3 off = theme::bgDark;
        bool r = ui.button(id, x, y, w, h, "", open, open ? nullptr : &off);
        vec3 fg = open ? theme::textOn(theme::accent) : theme::dim;
        float ax = x + 2 * s, ay = y + h * 0.5f - s;
        ui.rect(ax, ay, 3 * s, s * 0.75f, fg);
        ui.rect(ax + s * 0.5f, ay + s * 0.75f, 2 * s, s * 0.75f, fg);
        ui.rect(ax + s, ay + 1.5f * s, s, s * 0.75f, fg);
        x += w + 2 * s;
        return r;
    };
    auto gap = [&]() {
        x += 3 * s;
        ui.rect(x, y + 3 * s, s * 0.5f, h - 6 * s, theme::header);
        x += 4 * s;
    };

    // File: new, open, save, the scene's name, settings, build, back to the projects
    {
        float fx = x;
        bool open = menu.open && menu.target == -98;
        if (big("filemenu", ICON(ICON_FILE), "File", open) && !open) {
            std::vector<std::string> items = {"NEW SCENE", "OPEN SCENE", "SAVE SCENE      CTRL+S", "@NAME", "-", "SETTINGS"};
            if (hasProject) { items.push_back("BUILD GAME"); items.push_back("-"); items.push_back("BACK TO PROJECTS"); }
            openDropdown(-98, items, fx, y + h + s);
        } else if (open && ui.in->mousePressed[plat::MOUSE_LEFT] && ui.mouseIn(fx, y, x - fx, h)) menu.open = false;
        x += 2 * s;
    }
    gap();
    {
        // + Insert: the INSERT window under the button, for the selected object
        float ix = x;
        if (big("insert", ICON(ICON_INSERT), "Insert", picker.open && picker.standalone)) {
            if (picker.open && picker.standalone) picker.open = picker.standalone = false;
            else {
                menu.open = false;
                openPicker(ix, y + h + s, true);
            }
        }
        x += 2 * s;
    }
    if (big("import", ICON(ICON_IMPORT), "Import", false)) {
        std::vector<std::string> files;
        if (plat::openFileDialog(files)) importFiles(files);
        else status("NO FILE CHOSEN");
    }
    gap();
    if (big("gm", ICON(ICON_MOVE), "Move", gizmo == GizmoMode::Move)) gizmo = GizmoMode::Move;
    x += s;
    if (big("gr", ICON(ICON_ROTATE), "Rotate", gizmo == GizmoMode::Rotate)) gizmo = GizmoMode::Rotate;
    x += s;
    if (big("gs", ICON(ICON_SCALE), "Scale", gizmo == GizmoMode::Scale)) gizmo = GizmoMode::Scale;
    x += 3 * s;
    if (big("snap", ICON(ICON_SNAP), "Snap", snap)) snap = !snap;
    gap();
    {
        float gx = x;
        if (big("group", ICON(ICON_GROUP), "Group", false)) groupSelected(Kind::Model);
        bool open = menu.open && menu.target == -97;
        if (arrow("groupmenu", open) && !open) openDropdown(-97, {"GROUP AS MODEL   CTRL+G", "GROUP AS FOLDER  CTRL+ALT+G", "-", "UNGROUP          CTRL+U"}, gx, y + h + s);
    }
    static const vec3 ice{0.55f, 0.85f, 1.0f};
    bool frozenSel = selectionFrozen();
    iconTint = &ice;
    if (big("freeze", ICON(ICON_FREEZE), frozenSel ? "Frozen" : "Freeze", frozenSel, frozenSel ? &ice : nullptr)) freezeSelected();
    gap();
    if (big("undo", ICON(ICON_UNDO), "Undo", false)) undo();
    x += s;
    if (big("redo", ICON(ICON_UNDO), "Redo", false, nullptr, true)) redo();

    // Build and Test above the right column; the AI light on the far right
    float badge = 9 * s + ui.textW("AI") + 8 * s;
    float tw = labels ? std::fmax(ui.textW("Test") + 10 * s, 24 * s) : 18 * s;
    float bwid = labels ? std::fmax(ui.textW("Build") + 10 * s, 24 * s) : 18 * s;
    float px = winW - rightW + 4 * s;
    if (hasProject) px -= bwid + 3 * s;
    if (px < x + 4 * s) px = x + 4 * s;
    x = px;
    if (hasProject) {
        if (big("build", ICON(ICON_BUILD), "Build", showBuild)) openBuild();
        x += 3 * s;
    }
    float tx = x;
    (void)tw;
    if (big("play", ICON(ICON_TEST), "Test", false, &theme::play)) startPlay();
    static const vec3 arrowCol{0.22f, 0.58f, 0.32f};
    {
        float w = 7 * s;
        bool open = menu.open && menu.target == -99;
        if (ui.button("playmenu", x + s * 0.5f, y, w, h, "", open, &arrowCol) && !open)
            openDropdown(-99, {"TEST       F5", "TEST HERE  F6", "-", "HOST GAME", "JOIN GAME"}, tx, y + h + s);
        vec3 fg = theme::textOn(arrowCol);
        float ax = x + s * 0.5f + 2 * s, ay = y + h * 0.5f - s;
        ui.rect(ax, ay, 3 * s, s * 0.75f, fg);
        ui.rect(ax + s * 0.5f, ay + s * 0.75f, 2 * s, s * 0.75f, fg);
        ui.rect(ax + s, ay + 1.5f * s, s, s * 0.75f, fg);
        x += w + s;
    }
    if (x + 6 * s + badge < winW) drawClaudeBadge(winW - badge - 4 * s, y + (h - 12 * s) * 0.5f, 12 * s, true);
}

void Editor::refreshClaude() {
    claude = mcpstatus::read(hasProject ? project.folder : "");
    if (claude.connected) claudeWasOn = true;
    if (claude.here && claude.actionId && claude.actionId != claudeSeen) {
        if (claudeSeen && !claude.lastAction.empty()) {
            status("CLAUDE " + claude.lastAction);
            claudeFlash = 3;
        }
        claudeSeen = claude.actionId;
    }
}

// The AI light: green = Claude is connected, pulsing green = it is working, red = not connected (or the connection was lost).
void Editor::drawClaudeBadge(float x, float y, float h, bool compact) {
    float s = ui.s;
    bool on = claude.connected;
    bool busy = on && claude.here && (claude.busy || claudeFlash > 0);
    vec3 col = on ? theme::play : theme::danger;
    float pulse = busy ? 0.45f + 0.55f * (0.5f + 0.5f * std::sin((float)clock * 7.0f)) : 1.0f;
    std::string t = compact ? "AI"
                            : !on ? std::string("CLAUDE DISCONNECTED")
                            : (claude.here ? (busy ? "CLAUDE: " + claude.lastAction : "CLAUDE IS CONNECTED")
                                           : "CLAUDE IS ON " + (claude.project.empty() ? std::string("NO PROJECT") : claude.project));
    float w = 9 * s + ui.textW(t.c_str()) + 8 * s;
    ui.rect(x, y, w, h, theme::bgDark, 0.85f);
    ui.outline(x, y, w, h, col * (0.5f + 0.5f * pulse), s * 0.5f);
    float d = 5 * s;
    ui.rect(x + 3 * s, y + (h - d) * 0.5f, d, d, col * pulse + theme::bgDark * (1 - pulse));
    ui.label(x + 9 * s + 2 * s, y + (h - ui.textH()) * 0.5f, t.c_str(), on ? (busy ? col : theme::text) : col);
    ui.record(compact ? "claude_badge" : "claude_view_badge", x, y, w, h);
}

// small triangle for the explorer: pointing right (collapsed) or down (expanded)
static void arrowIcon(UI& ui, float x, float y, bool expanded, const vec3& c) {
    float s = ui.s;
    for (int i = 0; i < 3; ++i) {
        if (expanded) ui.rect(x + i * s, y + i * s, (5 - 2 * i) * s, s, c);
        else ui.rect(x + i * s, y + i * s, s, (5 - 2 * i) * s, c);
    }
}

void Editor::drawExplorer(const plat::Input& in, float x0, float y0, float w, float h) {
    float s = ui.s;
    float p = ui.pad();
    ui.rect(x0, y0, w, h, theme::bg);
    ui.rect(x0, y0, s * 0.5f, h, theme::bgDark);
    ui.rect(x0, y0, w, ui.rowH(), theme::header);
    ui.label(x0 + p, y0 + (ui.rowH() - ui.textH()) * 0.5f, "Explorer", theme::text);
    float listY = y0 + ui.rowH() + s, listH = h - ui.rowH() - s - s;
    float rowH = 11 * s;

    // visible rows
    rows.clear();
    struct Walk {
        Editor* ed;
        void kids(int parent, int depth) {
            for (int c : ed->scene.childIds(parent)) {
                bool has = !ed->scene.childIds(c).empty();
                ed->rows.push_back({c, depth, has});
                if (has && !ed->collapsed.count(c)) kids(c, depth + 1);
            }
        }
    } walk{this};
    for (int svc : {WORKSPACE, LIGHTING, GAMESTORAGE, GUI_SERVICE}) {
        bool has = !scene.childIds(svc).empty();
        rows.push_back({svc, 0, has});
        if (has && !collapsed.count(svc)) walk.kids(svc, 1);
    }

    float total = rows.size() * rowH;
    bool overList = ui.mouseIn(x0, listY, w, listH);
    if (overList && in.wheel != 0) explorerScroll -= in.wheel * rowH * 3;
    explorerScroll = clampf(explorerScroll, 0, std::fmax(0.0f, total - listH));

    int hover = -1;
    if (overList) {
        int i = (int)((in.mouseY - listY + explorerScroll) / rowH);
        if (i >= 0 && i < (int)rows.size()) hover = i;
    }

    // --- input
    bool ctrl = in.down[plat::KEY_CTRL], shift = in.down[plat::KEY_SHIFT];
    if (in.mousePressed[plat::MOUSE_LEFT] && hover >= 0 && !ui.busy()) {
        const Row& r = rows[hover];
        float indent = 4 * s + r.depth * 8 * s;
        if (r.hasKids && in.mouseX < x0 + indent + 7 * s) {
            if (collapsed.count(r.id)) collapsed.erase(r.id); else collapsed.insert(r.id);
        } else {
            pressRow = r.id;
            pressX = in.mouseX;
            pressY = in.mouseY;
            bool dbl = r.id == lastClickRow && clock - lastClickTime < 0.35 && !isService(r.id);
            if (dbl) {
                select(r.id);
                const Entity* de = scene.find(r.id);
                if (de && de->kind == Kind::Script) openScript(r.id);  // double-click opens the code
                else ui.requestFocus("name");
            } else if (ctrl && !isService(r.id)) {
                select(r.id, true);
                anchorRow = r.id;
            } else if (shift && anchorRow && !isService(r.id)) {
                int a = -1, b = -1;
                for (int i = 0; i < (int)rows.size(); ++i) {
                    if (rows[i].id == anchorRow) a = i;
                    if (rows[i].id == r.id) b = i;
                }
                if (a >= 0 && b >= 0) {
                    selection.clear();
                    for (int i = std::min(a, b); i <= std::max(a, b); ++i)
                        if (!isService(rows[i].id)) selection.push_back(rows[i].id);
                }
            } else {
                if (!isSelected(r.id)) select(r.id);
                anchorRow = r.id;
            }
            lastClickRow = r.id;
            lastClickTime = clock;
        }
    }
    if (pressRow && in.mouseDown[plat::MOUSE_LEFT]) {
        float dx = in.mouseX - pressX, dy = in.mouseY - pressY;
        if (!rowDragging && !isService(pressRow) && dx * dx + dy * dy > 36) rowDragging = true;
        dropTarget = 0;
        if (rowDragging && hover >= 0) {
            int t = rows[hover].id;
            bool ok = true;
            for (int id : selectionRoots(scene, selection))
                if (!scene.canParent(id, t)) ok = false;
            if (ok) dropTarget = t;
        }
    }
    if (in.mouseReleased[plat::MOUSE_LEFT] && pressRow) {
        if (rowDragging) {
            if (dropTarget) moveSelectedTo(dropTarget);
        } else if (!ctrl && !shift && selection.size() > 1 && isSelected(pressRow)) {
            select(pressRow);
        }
        pressRow = 0;
        rowDragging = false;
        dropTarget = 0;
    }
    if (in.mousePressed[plat::MOUSE_RIGHT] && hover >= 0 && !ui.busy()) {
        int id = rows[hover].id;
        if (!isSelected(id)) select(id);
        openMenu(id, in.mouseX, in.mouseY);
    }

    // --- drawing
    ui.setClip(x0, listY, w - s, listH);
    for (int i = 0; i < (int)rows.size(); ++i) {
        const Row& r = rows[i];
        float ry = listY + i * rowH - explorerScroll;
        if (ry + rowH < listY || ry > listY + listH) continue;
        ui.record("row:" + std::to_string(r.id), x0, ry, w, rowH);
        bool sel = isSelected(r.id);
        if (sel) ui.rect(x0 + s, ry, w - 3 * s, rowH, theme::accent * 0.75f);
        else if (i == hover && !rowDragging) ui.rect(x0 + s, ry, w - 3 * s, rowH, theme::hover);
        if (rowDragging && r.id == dropTarget) ui.outline(x0 + s, ry, w - 3 * s, rowH, theme::accent, s);

        float x = x0 + 4 * s + r.depth * 8 * s;
        if (r.hasKids) arrowIcon(ui, x, ry + 3 * s, !collapsed.count(r.id), sel ? theme::textOn(theme::accent * 0.75f) : theme::dim);
        x += 7 * s;

        // icon
        std::string name;
        bool dim = false;
        const Entity* re = isService(r.id) ? nullptr : scene.find(r.id);
        if (!re) name = serviceName(r.id);
        else {
            const Entity* e = re;
            name = e->name;
            dim = !e->live || (!e->visible && (e->hasTransform() || e->isGui()));
            if ((e->kind == Kind::Light || e->kind == Kind::Script || e->kind == Kind::Effect) && !e->visible) name += " (off)";
            else if (!e->visible && (e->hasTransform() || e->isGui())) name += " (hidden)";
            if (e->kind == Kind::Sound && e->voice && !playing) name += "  (playing)";
        }
        vec3 ic;
        const PixelIcon& pic = iconFor(re, r.id, ic);
        float isz = 9 * s;
        drawPixelIcon(ui, pic, x, std::floor(ry + (rowH - isz) * 0.5f), s, ic, dim && !sel);
        x += isz + 4 * s;
        vec3 tc = sel ? theme::textOn(theme::accent * 0.75f) : (dim ? theme::dim : theme::text);
        ui.label(x, ry + (rowH - ui.textH()) * 0.5f, name.c_str(), tc);
    }
    ui.clearClip();
    if (total > listH) {
        float bh2 = listH * listH / total;
        float by = listY + (listH - bh2) * (explorerScroll / (total - listH));
        ui.rect(x0 + w - 2.5f * s, by, 1.5f * s, bh2, theme::hover);
    }
    // the dragged objects follow the mouse
    if (rowDragging) {
        std::string t = selection.size() == 1 ? displayName(selection[0]) : std::to_string(selection.size()) + " OBJECTS";
        ui.rect(in.mouseX + 10 * s, in.mouseY + 4 * s, ui.textW(t.c_str()) + 8 * s, 11 * s, theme::bgDark, 0.85f);
        ui.label(in.mouseX + 14 * s, in.mouseY + 6 * s, t.c_str(), theme::text);
    }
}

// ---------------------------------------------------------------- context menu

void Editor::openMenu(int target, float x, float y) {
    menu.items.clear();
    menu.target = target;
    const Entity* te = scene.find(target);
    bool inGui = target == GUI_SERVICE || (te && te->isGui());
    if (target == LIGHTING) {
        menu.items = {"PRESET: DAY", "PRESET: SUNSET", "PRESET: NIGHT", "PRESET: FOG"};
    } else {
        (void)inGui;
        menu.items = {"INSERT"};
        if (!isService(target)) {
            const Entity* e = scene.find(target);
            menu.items.push_back("-");
            if (e && e->kind == Kind::Script) menu.items.push_back("EDIT SCRIPT");
            if (e && e->kind == Kind::Animation) menu.items.push_back("EDIT ANIMATION");
            menu.items.push_back("DUPLICATE      CTRL+D");
            menu.items.push_back("RENAME         F2");
            if (e && e->kind == Kind::Sound) menu.items.push_back(e->voice ? "STOP SOUND" : "PLAY SOUND");
            if (!(e && e->isGui())) {
                menu.items.push_back("GROUP          CTRL+G");
                menu.items.push_back("GROUP AS FOLDER");
            }
            if (e && e->isGroup()) menu.items.push_back("UNGROUP        CTRL+U");
            if (scene.rootService(target) == GAMESTORAGE) menu.items.push_back(e && e->isGui() ? "MOVE TO GUI" : "MOVE TO WORKSPACE");
            else menu.items.push_back("MOVE TO GAMESTORAGE");
            menu.items.push_back("-");
            menu.items.push_back("DELETE         DEL");
        }
    }
    float s = ui.s;
    float w = 0, h = 2 * s;
    for (const std::string& it : menu.items) {
        w = std::fmax(w, ui.textW(it.c_str()));
        h += it == "-" ? 5 * s : ui.rowH();
    }
    menu.w = std::fmax(w + 16 * s, 90 * s);
    picker.open = picker.standalone = false;
    menu.h = h + 2 * s;
    menu.x = std::fmin(x, winW - menu.w - 2);
    menu.y = std::fmin(y, winH - menu.h - 2);
    menu.open = true;
}

void Editor::drawMenu(const plat::Input& in) {
    (void)in;
    float s = ui.s;
    ui.rect(menu.x + 2 * s, menu.y + 2 * s, menu.w, menu.h, {0, 0, 0}, 0.35f);  // shadow
    ui.rect(menu.x, menu.y, menu.w, menu.h, theme::header);
    ui.outline(menu.x, menu.y, menu.w, menu.h, theme::bgDark, s * 0.5f);
    float y = menu.y + 2 * s;
    std::string clicked;
    for (const std::string& it : menu.items) {
        if (it == "-") {
            ui.rect(menu.x + 4 * s, y + 2 * s, menu.w - 8 * s, s * 0.5f, theme::hover);
            y += 5 * s;
            continue;
        }
        if (it == "@NAME") {
            // the scene's file name, used by SAVE SCENE
            float rh = ui.rowH();
            ui.label(menu.x + 8 * s, y + 2 * s + (rh - ui.textH()) * 0.5f, "Scene", theme::dim);
            float fx = menu.x + 8 * s + ui.textW("Scene") + 5 * s, fw = menu.x + menu.w - 6 * s - ui.textW(".slc") - 3 * s - fx;
            ui.textField("file", fx, y + 2 * s, fw, rh, fileName);
            ui.label(fx + fw + 3 * s, y + 2 * s + (rh - ui.textH()) * 0.5f, ".slc", theme::dim);
            y += rh + 4 * s;
            continue;
        }
        std::string id = "menu:" + it.substr(0, it.find("  "));
        bool danger = it.rfind("DELETE", 0) == 0;
        bool sub = it == "INSERT";   // opens the INSERT window to the side
        bool over = ui.mouseIn(menu.x, y, menu.w, ui.rowH()) && !overPicker(ui.in->mouseX, ui.in->mouseY);
        if (over && !sub && picker.open) picker.open = false;      // another item: the side window closes
        if (over && sub && !picker.open) openPicker(menu.x + menu.w - s, y - 2 * s, false);
        bool lit = over || (sub && picker.open);
        if (lit) ui.rect(menu.x + s, y, menu.w - 2 * s, ui.rowH(), danger ? theme::danger : theme::accent * 0.8f);
        ui.record(id, menu.x, y, menu.w, ui.rowH());
        {
            // the name on the left, the shortcut on the right
            size_t gapAt = it.find("  ");
            std::string name = UI::nice(it.substr(0, gapAt));
            ui.label(menu.x + 8 * s, y + (ui.rowH() - ui.textH()) * 0.5f, name.c_str(), theme::text);
            if (gapAt != std::string::npos) {
                std::string key = UI::nice(it.substr(it.find_first_not_of(' ', gapAt)));
                ui.label(menu.x + menu.w - 8 * s - ui.textW(key.c_str()), y + (ui.rowH() - ui.textH()) * 0.5f, key.c_str(), theme::dim);
            }
        }
        if (sub) ui.label(menu.x + menu.w - 10 * s, y + (ui.rowH() - ui.textH()) * 0.5f, ">", theme::text);
        if (over && sub && ui.in->mousePressed[plat::MOUSE_LEFT] && !picker.open) openPicker(menu.x + menu.w - s, y - 2 * s, false);
        else if (over && !sub && ui.in->mousePressed[plat::MOUSE_LEFT]) clicked = it;
        y += ui.rowH();
    }
    if (!clicked.empty()) {
        menu.open = false;
        runMenuItem(clicked.substr(0, clicked.find("  ")));
    }
}

void Editor::runMenuItem(const std::string& item) {
    if (item.rfind("PRESET: ", 0) == 0) {
        for (int p = 0; p < PRESET_COUNT; ++p)
            if (item.substr(8) == presetName(p)) applyPreset(scene.lighting, p);
        return;
    }
    if (item == "NEW SCENE") {
        scene.makeDefault();
        selection.clear();
        status("NEW SCENE (CTRL+Z TO UNDO)");
    }
    else if (item == "OPEN SCENE") loadScene();
    else if (item == "SAVE SCENE") saveScene();
    else if (item == "SETTINGS") { showSettings = true; settingsScroll = 0; }
    else if (item == "BUILD GAME") openBuild();
    else if (item == "BACK TO PROJECTS") requestExit(Exit::Home);
    else if (item == "GROUP AS MODEL") groupSelected(Kind::Model);
    else if (item == "INSERT PART") addObject(Kind::Part, Shape::Cube);
    else if (item == "INSERT LIGHT") addObject(Kind::Light);
    else if (item == "INSERT MODEL") addObject(Kind::Model);
    else if (item == "INSERT FOLDER") addObject(Kind::Folder);
    else if (item == "INSERT SCRIPT") addObject(Kind::Script);
    else if (item == "INSERT SOUND") addObject(Kind::Sound);
    else if (item == "INSERT EFFECT") addObject(Kind::Effect);
    else if (item == "INSERT FRAME") addObject(Kind::Frame);
    else if (item == "INSERT TEXTLABEL") addObject(Kind::TextLabel);
    else if (item == "INSERT TEXTBUTTON") addObject(Kind::TextButton);
    else if (item == "INSERT TEXTBOX") addObject(Kind::TextBox);
    else if (item == "INSERT IMAGELABEL") addObject(Kind::ImageLabel);
    else if (item == "PLAY SOUND") { if (Entity* e = scene.find(menu.target)) previewSound(*e); }
    else if (item == "STOP SOUND") { if (Entity* e = scene.find(menu.target)) sounds::stop(*e); }
    else if (item == "MOVE TO GUI") moveSelectedTo(GUI_SERVICE);
    else if (item == "TEST") startPlay(false);
    else if (item == "TEST HERE") startPlay(true);
    else if (item == "EDIT SCRIPT") openScript(menu.target);
    else if (item == "EDIT ANIMATION") openAnimator(menu.target);
    else if (item == "HOST GAME") hostGame();
    else if (item == "JOIN GAME") openJoin();
    else if (item == "INSERT ANIMATION") addObject(Kind::Animation);
    else if (item == "DUPLICATE") duplicateSelected();
    else if (item == "RENAME") ui.requestFocus("name");
    else if (item == "GROUP") groupSelected(Kind::Model);
    else if (item == "GROUP AS FOLDER") groupSelected(Kind::Folder);
    else if (item == "UNGROUP") ungroupSelected();
    else if (item == "MOVE TO WORKSPACE") moveSelectedTo(WORKSPACE);
    else if (item == "MOVE TO GAMESTORAGE") moveSelectedTo(GAMESTORAGE);
    else if (item == "DELETE") deleteSelected();
}

// ---------------------------------------------------------------- properties

// draws text wrapped to a width; returns the height used
static float wrapText(UI& ui, float x, float y, float w, const std::string& text0, const vec3& c) {
    std::string text = UI::nice(text0);
    int maxChars = (int)(w / (6 * ui.s));
    float yy = y;
    std::string line, word;
    auto flush = [&]() { ui.label(x, yy, line.c_str(), c); yy += ui.textH() + 3 * ui.s; line.clear(); };
    for (size_t i = 0; i <= text.size(); ++i) {
        char ch = i < text.size() ? text[i] : ' ';
        if (ch == ' ' || ch == '\n') {
            if (!word.empty()) {
                if (!line.empty() && (int)(line.size() + 1 + word.size()) > maxChars) flush();
                line += (line.empty() ? "" : " ") + word;
                word.clear();
            }
            if (ch == '\n') flush();
        } else {
            word += ch;
        }
    }
    if (!line.empty()) flush();
    return yy - y;
}

// a category row inside Properties, like "TRANSFORM" or "APPEARANCE"
static void sectionRow(UI& ui, float x, float& y, float w, const char* title) {
    float s = ui.s;
    y += s;
    ui.rect(x - ui.pad(), y, w + 2 * ui.pad(), ui.rowH() * 0.85f, theme::bgDark);
    ui.label(x, y + (ui.rowH() * 0.85f - ui.textH()) * 0.5f, UI::nice(title).c_str(), theme::accent);
    y += ui.rowH() * 0.85f + ui.pad();
}

void Editor::drawProperties(const plat::Input& in) {
    float s = ui.s;
    float x0 = winW - rightW, y0 = propY, w = rightW, h = propH;
    float p = ui.pad();
    float rh = ui.rowH();
    ui.rect(x0, y0, w, h, theme::bg);
    ui.rect(x0, y0, s * 0.5f, h, theme::bgDark);
    ui.rect(x0, y0, w, s * 0.5f, theme::bgDark);
    ui.rect(x0, y0, w, rh, theme::header);
    ui.label(x0 + p, y0 + (rh - ui.textH()) * 0.5f, "Properties", theme::text);

    // what is shown: the class and name of the selection
    pruneSelection();
    std::string what;
    vec3 whatCol = theme::dim;
    if (selection.size() > 1) what = std::to_string(selection.size()) + " OBJECTS";
    else if (!selection.empty()) {
        int id = primary();
        if (isService(id)) { what = serviceName(id); whatCol = theme::text; }
        else if (const Entity* e = scene.find(id)) {
            std::string k = kindName(e->kind);
            if (e->kind == Kind::Part && e->shape == Shape::Spawn) k = "SPAWN";
            what = UI::nice(k) + "  " + e->name;
            whatCol = theme::text;
        }
    }
    float ty = y0 + rh;
    if (!what.empty()) {
        float maxW = w - 2 * p;
        while (what.size() > 3 && ui.textW(what.c_str()) > maxW) what = what.substr(0, what.size() - 3) + "..";
        ui.label(x0 + p, ty + (rh - ui.textH()) * 0.5f, what.c_str(), whatCol);
        ty += rh;
    }

    // scrollable content
    float cy0 = ty + p, ch = y0 + h - cy0 - s;
    if (ch < 1) return;
    bool over = ui.mouseIn(x0, cy0, w, ch);
    if (over && in.wheel != 0) propScroll -= in.wheel * rh * 3;
    propScroll = clampf(propScroll, 0, std::fmax(0.0f, propContentH - ch));
    ui.setClip(x0, cy0, w - s, ch);
    float y = cy0 - propScroll;
    float startY = y;
    drawPropertiesContent(x0 + p, y, w - 2 * p - 3 * s);
    propContentH = y - startY + ui.rowH() + 3 * p;   // room for the last row of buttons (Duplicate, Delete)
    ui.clearClip();
    if (propContentH > ch) {
        float bh2 = ch * ch / propContentH;
        float by = cy0 + (ch - bh2) * (propScroll / (propContentH - ch));
        ui.rect(x0 + w - 2.5f * s, by, 1.5f * s, bh2, theme::hover);
    }
}

void Editor::drawPropertiesContent(float x, float& y, float iw) {
    float s = ui.s;
    float p = ui.pad();
    float rh = ui.rowH();

    if (selection.empty()) {
        y += wrapText(ui, x, y, iw, "SELECT SOMETHING IN THE EXPLORER OR CLICK AN OBJECT IN THE VIEW.", theme::dim) + p;
        sectionRow(ui, x, y, iw, "EDITOR CONTROLS");
        const char* help[] = {
            "RIGHT MOUSE + WASD = FLY",
            "Q / E = DOWN / UP",
            "WHEEL = ZOOM, MIDDLE = PAN", "",
            "CLICK = SELECT",
            "CTRL/SHIFT+CLICK = MULTI",
            "ALT+CLICK = PART IN MODEL",
            "W/E/R = MOVE/ROTATE/SCALE", "",
            "CTRL+G = GROUP AS MODEL",
            "CTRL+U = UNGROUP",
            "DRAG IN EXPLORER = MOVE",
            "RIGHT CLICK = MORE ACTIONS",
            "F2 = RENAME",
            "CTRL+D = DUPLICATE",
            "DELETE = DELETE",
            "CTRL+Z / Y = UNDO / REDO",
            "CTRL+I = IMPORT MODEL/IMAGE/SOUND",
            "CTRL+S = SAVE",
            "F = FOCUS", "F5 = TEST, F6 = TEST HERE", "",
            "DRAG PANEL EDGES TO RESIZE",
        };
        for (const char* l : help) {
            ui.label(x, y, l, theme::dim);
            y += ui.textH() + 3 * s;
        }
        return;
    }

    int id = primary();
    if (id == WORKSPACE) {
        float labelW = ui.textW("POSITION") + 5 * s;
        sectionRow(ui, x, y, iw, "PHYSICS");
        ui.label(x, y + (rh - ui.textH()) * 0.5f, UI::nice("GRAVITY").c_str(), theme::dim);
        if (ui.dragFloat("gravity", x + labelW, y, iw - labelW, rh, scene.gravity, 0.1f, 1)) scene.gravity = clampf(scene.gravity, 0, 200);
        y += rh + 2 * p;
        sectionRow(ui, x, y, iw, "Performance");
        ui.label(x, y + (rh - ui.textH()) * 0.5f, "View m", theme::dim);
        if (ui.dragFloat("drawdist", x + labelW, y, iw - labelW, rh, scene.drawDistance, 2.0f, 0)) scene.drawDistance = clampf(scene.drawDistance, 50, 5000);
        y += rh + p;
        y += wrapText(ui, x, y, iw, "Objects further away than this aren't drawn. Lower it for big maps.", theme::dim) + p;
        int live = 0;
        for (const Entity& e : scene.entities) if (e.live) ++live;
        y += wrapText(ui, x, y, iw, "THE 3D WORLD. EVERYTHING INSIDE WORKSPACE IS DRAWN AND TAKES PART IN THE GAME.", theme::dim) + p;
        ui.label(x, y, ("Objects: " + std::to_string(live)).c_str(), theme::text);
        y += rh + p;
        // what the game remembers (DataSave)
        sectionRow(ui, x, y, iw, "DATASAVE");
        if (!dataSave.isOpen() || dataSave.path() != DataSave::fileFor(gameName())) dataSave.open(gameName());
        ui.label(x, y, (std::to_string(dataSave.size()) + (dataSave.size() == 1 ? " VALUE SAVED" : " VALUES SAVED")).c_str(), theme::text);
        y += rh;
        int shown = 0;
        for (const auto& kv : dataSave.all().obj) {
            if (shown++ >= 6) { ui.label(x, y, "...", theme::dim); y += rh; break; }
            std::string v = json::dump(kv.second);
            std::string line = kv.first + " = " + (v.size() > 24 ? v.substr(0, 22) + ".." : v);
            ui.label(x + 4 * s, y, line.c_str(), theme::dim);
            y += rh;
        }
        if (ui.button("dsclear", x, y, iw, rh, "CLEAR SAVED DATA", false, &theme::danger)) {
            dataSave.clear();
            dataSave.flush();
            status("SAVED DATA CLEARED - THE GAME STARTS FROM ZERO");
        }
        y += rh + p;
        y += wrapText(ui, x, y, iw, "SCRIPTS SAVE WITH DataSave:Set(\"coins\", 10) AND READ WITH DataSave:Get(\"coins\", 0).", theme::dim) + p;
        return;
    }
    if (id == LIGHTING) {
        drawLightingProperties(x, y, iw);
        return;
    }
    if (id == GUI_SERVICE) {
        int n = 0;
        for (const Entity& e : scene.entities) if (scene.rootService(e.id) == GUI_SERVICE) ++n;
        y += wrapText(ui, x, y, iw, "2D ELEMENTS DRAWN ON TOP OF THE GAME: SCORES, MENUS, BUTTONS, PICTURES.", theme::dim) + p;
        float bw = (iw - p) / 2;
        if (ui.button("g_frame", x, y, bw, rh, "+ FRAME")) addObject(Kind::Frame);
        if (ui.button("g_label", x + bw + p, y, bw, rh, "+ LABEL")) addObject(Kind::TextLabel);
        y += rh + p;
        if (ui.button("g_button", x, y, bw, rh, "+ BUTTON")) addObject(Kind::TextButton);
        if (ui.button("g_image", x + bw + p, y, bw, rh, "+ IMAGE")) addObject(Kind::ImageLabel);
        y += rh + p;
        if (ui.button("g_textbox", x, y, bw, rh, "+ TEXTBOX")) addObject(Kind::TextBox);
        y += rh + 2 * p;
        y += wrapText(ui, x, y, iw, "POSITION AND SIZE ARE PIXELS PLUS A PERCENTAGE OF THE PARENT (THE SCREEN OR A FRAME), "
                                    "SO THE LAYOUT FITS ANY WINDOW SIZE. CLICK AND DRAG ELEMENTS IN THE VIEW.", theme::dim) + p;
        y += wrapText(ui, x, y, iw, "IN THE GAME, HOLD ALT TO CLICK BUTTONS, OR SET game.Player.MouseFree = true IN A SCRIPT.", theme::dim) + p;
        ui.label(x, y, ("Elements: " + std::to_string(n)).c_str(), theme::text);
        y += rh;
        return;
    }
    if (id == GAMESTORAGE) {
        int n = 0;
        for (const Entity& e : scene.entities) if (scene.rootService(e.id) == GAMESTORAGE) ++n;
        y += wrapText(ui, x, y, iw, "OBJECTS HERE ARE KEPT OUT OF THE WORLD: THEY ARE NOT DRAWN AND DON'T COLLIDE. "
                                    "SCRIPTS WILL BE ABLE TO MOVE THEM INTO WORKSPACE (E.G. TO SPAWN THEM).", theme::dim) + p;
        y += wrapText(ui, x, y, iw, "DRAG OBJECTS HERE IN THE EXPLORER, OR RIGHT CLICK > MOVE TO GAMESTORAGE.", theme::dim) + p;
        ui.label(x, y, ("Objects: " + std::to_string(n)).c_str(), theme::text);
        y += rh;
        return;
    }

    if (selection.size() > 1) {
        sectionRow(ui, x, y, iw, "ACTIONS");
        float bw = (iw - p) / 2;
        if (ui.button("mgroup", x, y, bw, rh, "GROUP")) groupSelected(Kind::Model);
        if (ui.button("mfolder", x + bw + p, y, bw, rh, "AS FOLDER")) groupSelected(Kind::Folder);
        y += rh + p;
        if (ui.button("mdup", x, y, bw, rh, "DUPLICATE")) duplicateSelected();
        if (ui.button("mdel", x + bw + p, y, bw, rh, "DELETE", false, &theme::danger)) { deleteSelected(); return; }
        y += rh + 2 * p;
        y += wrapText(ui, x, y, iw, "THE GIZMO MOVES, TURNS (AROUND Y) AND SCALES ALL SELECTED OBJECTS TOGETHER.", theme::dim);
        return;
    }

    Entity* e = scene.find(id);
    if (!e) return;
    unsigned saved = ui.idState();
    ui.pushId(e->id);
    drawEntityProperties(*e, x, y, iw);
    ui.popId(saved);
}

void Editor::drawEntityProperties(Entity& e0, float x, float& y, float iw) {
    float s = ui.s;
    float p = ui.pad();
    float rh = ui.rowH();
    float labelW = ui.textW("POSITION") + 5 * s;
    float fx = x + labelW, fw = iw - labelW;
    int id = e0.id;
    auto rowLabel = [&](const char* t) { ui.label(x, y + (rh - ui.textH()) * 0.5f, UI::nice(t).c_str(), theme::dim); };
    const vec3 axisCol[3] = {theme::axisX, theme::axisY, theme::axisZ};

    sectionRow(ui, x, y, iw, "DATA");
    rowLabel("NAME");
    ui.textField("name", fx, y, fw, rh, e0.name);
    y += rh + p;
    rowLabel("PARENT");
    ui.label(fx + p, y + (rh - ui.textH()) * 0.5f, displayName(e0.parent).c_str(), theme::text);
    y += rh + p;

    auto vecRow = [&](const char* label, const char* idp, vec3& v, float speed, int dec, float minV) {
        rowLabel(label);
        float cw = (fw - 2 * s) / 3;
        bool changed = false;
        for (int a = 0; a < 3; ++a) {
            char fid[24];
            std::snprintf(fid, sizeof(fid), "%s%d", idp, a);
            float& f = (&v.x)[a];
            if (ui.dragFloat(fid, fx + a * (cw + s), y, cw, rh, f, speed, dec, &axisCol[a])) {
                changed = true;
                if (f < minV) f = minV;
            }
        }
        y += rh + p;
        return changed;
    };
    auto cycle = [&](const char* label, const char* idp, const std::string& text, int& dir) {
        rowLabel(label);
        dir = 0;
        std::string l = std::string(idp) + "<", r = std::string(idp) + ">";
        if (ui.button(l.c_str(), fx, y, rh, rh, "<")) dir = -1;
        ui.labelCentered(fx + rh, y, fw - 2 * rh, rh, UI::nice(text).c_str());
        if (ui.button(r.c_str(), fx + fw - rh, y, rh, rh, ">")) dir = 1;
        y += rh + p;
    };
    auto colorEditorAs = [&](vec3& c, const char* label, const char* idp) {
        rowLabel(label);
        std::string id = std::string("color") + idp;
        ui.colorField(id.c_str(), fx, y, fw, rh, c);
        y += rh + p;
    };
    auto colorEditor = [&](vec3& c) { colorEditorAs(c, "COLOR", ""); };
    auto pairRow = [&](const char* label, const char* idp, float& a, float& b, float speed, int dec) {
        rowLabel(label);
        float cw = (fw - s) / 2;
        char fa[24], fb[24];
        std::snprintf(fa, sizeof(fa), "%s0", idp);
        std::snprintf(fb, sizeof(fb), "%s1", idp);
        bool c1 = ui.dragFloat(fa, fx, y, cw, rh, a, speed, dec, &axisCol[0]);
        bool c2 = ui.dragFloat(fb, fx + cw + s, y, cw, rh, b, speed, dec, &axisCol[1]);
        y += rh + p;
        return c1 || c2;
    };
    auto buttons = [&]() {
        float bw = (iw - p) / 2;
        if (ui.button("dup", x, y, bw, rh, "DUPLICATE")) duplicateSelected();
        if (ui.button("del", x + bw + p, y, bw, rh, "DELETE", false, &theme::danger)) deleteSelected();
        y += rh;
    };

    // --- effects: the VFX maker
    if (e0.kind == Kind::Effect) {
        Entity& e = e0;
        sectionRow(ui, x, y, iw, "VFX MAKER");
        // presets: one click for a ready effect
        {
            float cw = (iw - 2 * s) / 3;
            for (int i = 0; i < EFFECT_PRESETS; ++i) {
                float bx = x + (i % 3) * (cw + s), by = y + (i / 3) * (rh + s);
                std::string bid = std::string("fxp") + std::to_string(i);
                if (ui.button(bid.c_str(), bx, by, cw, rh, effectPresetName(i))) {
                    vec3 keep = e.pos;
                    std::string nm = e.name;
                    applyEffectPreset(e, i);
                    e.pos = keep;
                    vfx::clear(e.id);
                    vfx::emit(e, e.burst);
                    status(std::string("EFFECT PRESET: ") + effectPresetName(i));
                }
            }
            y += ((EFFECT_PRESETS + 2) / 3) * (rh + s) + p;
        }
        float half = iw / 2;
        ui.checkbox("vis", x, y, half, "ENABLED", e.visible);
        if (ui.button("fxemit", x + half, y, half, rh, "> EMIT NOW", false, &theme::play)) vfx::emit(e, std::max(20, e.burst));
        y += rh + p;
        char cnt[48];
        std::snprintf(cnt, sizeof(cnt), "%d PARTICLES ALIVE", vfx::count(e.id));
        ui.label(x, y, cnt, theme::dim);
        y += rh;

        sectionRow(ui, x, y, iw, "EMISSION");
        rowLabel("RATE");
        if (ui.dragFloat("fxrate", fx, y, fw, rh, e.rate, 0.5f, 1)) e.rate = clampf(e.rate, 0, 2000);
        y += rh + p;
        float bu = (float)e.burst;
        rowLabel("BURST");
        if (ui.dragFloat("fxburst", fx, y, fw, rh, bu, 0.5f, 0)) e.burst = (int)clampf(std::round(bu), 0, 5000);
        y += rh + p;
        float li = (float)e.limit;
        rowLabel("LIMIT");
        if (ui.dragFloat("fxlimit", fx, y, fw, rh, li, 2, 0)) e.limit = (int)clampf(std::round(li), 1, 5000);
        y += rh + p;
        if (vecRow("AREA", "fxarea", e.area, 0.05f, 2, 0)) {}

        sectionRow(ui, x, y, iw, "MOVEMENT");
        if (pairRow("LIFE", "fxlife", e.lifeMin, e.lifeMax, 0.02f, 2)) {
            e.lifeMin = clampf(e.lifeMin, 0.05f, 60);
            e.lifeMax = clampf(e.lifeMax, e.lifeMin, 60);
        }
        if (pairRow("SPEED", "fxspd", e.speedMin, e.speedMax, 0.05f, 2)) e.speedMax = std::fmax(e.speedMax, e.speedMin);
        vecRow("DIR", "fxdir", e.dir, 0.02f, 2, -1e9f);
        rowLabel("SPREAD");
        if (ui.dragFloat("fxspread", fx, y, fw, rh, e.spread, 0.5f, 0)) e.spread = clampf(e.spread, 0, 180);
        y += rh + p;
        rowLabel("GRAVITY");
        if (ui.dragFloat("fxgrav", fx, y, fw, rh, e.fxGravity, 0.01f, 2)) e.fxGravity = clampf(e.fxGravity, -5, 5);
        y += rh + p;
        rowLabel("DRAG");
        if (ui.dragFloat("fxdrag", fx, y, fw, rh, e.drag, 0.01f, 2)) e.drag = clampf(e.drag, 0, 20);
        y += rh + p;

        sectionRow(ui, x, y, iw, "LOOK");
        {
            int dir;
            const char* looks[3] = {"SOFT", "SQUARE", "SPARK"};
            cycle("SHAPE", "fxlook", looks[e.look], dir);
            if (dir) e.look = (e.look + 3 + dir) % 3;
        }
        ui.checkbox("fxglow", x, y, iw, "GLOW (LIGHT ADDS UP)", e.glow);
        y += rh + p;
        if (pairRow("SIZE", "fxsize", e.sizeStart, e.sizeEnd, 0.01f, 2)) {
            e.sizeStart = clampf(e.sizeStart, 0, 50);
            e.sizeEnd = clampf(e.sizeEnd, 0, 50);
        }
        if (pairRow("OPACITY", "fxalpha", e.alphaStart, e.alphaEnd, 0.01f, 2)) {
            e.alphaStart = clampf(e.alphaStart, 0, 1);
            e.alphaEnd = clampf(e.alphaEnd, 0, 1);
        }
        colorEditorAs(e.color, "START C", "fxc0");
        colorEditorAs(e.colorEnd, "END C", "fxc1");
        sectionRow(ui, x, y, iw, "TRANSFORM");
        vecRow("POSITION", "pos", e.pos, 0.02f, 2, -1e9f);
        const Entity* par = scene.find(e.parent);
        y += wrapText(ui, x, y, iw, par && par->isGeometry() ? "INSIDE " + par->name + ": IN THE GAME IT MOVES WITH IT."
                                                             : "PUT IT INSIDE A PART TO MAKE IT MOVE WITH THE PART.", theme::dim) + p;
        y += wrapText(ui, x, y, iw, "LEFT VALUE = WHEN A PARTICLE IS BORN, RIGHT = WHEN IT DISAPPEARS. "
                                    "SCRIPTS: effect:Emit(30), effect:Clear(), effect.Enabled", theme::dim) + p;
        buttons();
        return;
    }

    // --- sounds
    if (e0.kind == Kind::Animation) {
        Entity& e = e0;
        sectionRow(ui, x, y, iw, "ANIMATION");
        bool open = animEdit == e.id;
        if (ui.button("animedit", x, y, iw, rh, open ? "CLOSE THE ANIMATOR" : "EDIT IN ANIMATOR", !open, open ? nullptr : &theme::accent)) {
            if (open) closeAnimator(); else openAnimator(e.id);
        }
        y += rh + p;
        rowLabel("LENGTH");
        if (ui.dragFloat("alen", fx, y, fw, rh, e.length, 0.02f, 2)) e.length = clampf(e.length, 0.05f, 600);
        y += rh + p;
        rowLabel("SPEED");
        ui.dragFloat("aspeed", fx, y, fw, rh, e.animSpeed, 0.01f, 2);
        y += rh + p;
        float half = iw / 2;
        ui.checkbox("aloop", x, y, half, "LOOPED", e.looped);
        ui.checkbox("aauto", x + half, y, half, "AUTOPLAY", e.autoplay);
        y += rh + p;
        int keys = 0;
        for (const AnimTrack& tr : e.tracks) keys += (int)tr.keys.size();
        char buf[96];
        const Entity* root = scene.find(e.parent);
        std::snprintf(buf, sizeof(buf), "MOVES %d OBJECT%s, %d KEYS", (int)e.tracks.size(), e.tracks.size() == 1 ? "" : "S", keys);
        ui.label(x, y, buf, theme::dim);
        y += rh;
        if (root) { y += wrapText(ui, x, y, iw, "IN " + root->name + ": IT CAN MOVE " + root->name + " AND EVERYTHING INSIDE IT.", theme::dim) + p; }
        y += wrapText(ui, x, y, iw, "AUTOPLAY STARTS IT WITH THE GAME. SCRIPTS: anim:Play(), :Stop(), :Pause(), anim.Finished", theme::dim) + p;
        buttons();        return;
    }
    if (e0.kind == Kind::Sound) {
        Entity& e = e0;
        sectionRow(ui, x, y, iw, "SOUND");
        int dir;
        cycle("FILE", "snd", e.audio.empty() ? "NONE" : assets::fileName(e.audio), dir);
        if (dir) {
            soundList = assets::listSounds();
            int n = (int)soundList.size() + 1, cur = 0;
            for (int i = 0; i < (int)soundList.size(); ++i)
                if (soundList[i] == e.audio) cur = i + 1;
            cur = (cur + n + dir) % n;
            e.audio = cur == 0 ? "" : soundList[cur - 1];
            sounds::stop(e);
            if (soundList.empty()) status("NO SOUNDS YET - IMPORT A .WAV, .OGG OR .MP3 FILE (CTRL+I OR DRAG IT INTO THE WINDOW)");
        }
        if (!e.audio.empty()) {
            std::string err = audio::loadError(e.audio);
            char buf[64];
            std::snprintf(buf, sizeof(buf), "LENGTH %.2f S", audio::length(e.audio));
            ui.label(fx + p, y, err.empty() ? buf : err.c_str(), err.empty() ? theme::dim : theme::danger);
            y += rh;
        }
        bool on = e.voice != 0;
        if (ui.button("sndplay", x, y, iw, rh, on ? "STOP" : "> PREVIEW", on, on ? nullptr : &theme::play)) {
            if (on) sounds::stop(e); else previewSound(e);
        }
        y += rh + p;
        rowLabel("VOLUME");
        if (ui.dragFloat("vol", fx, y, fw, rh, e.volume, 0.01f, 2)) {
            e.volume = clampf(e.volume, 0, 2);
            if (e.voice) audio::setVolume(e.voice, e.volume);
        }
        y += rh + p;
        rowLabel("PITCH");
        if (ui.dragFloat("pitch", fx, y, fw, rh, e.pitch, 0.01f, 2)) {
            e.pitch = clampf(e.pitch, 0.1f, 4);
            if (e.voice) audio::setPitch(e.voice, e.pitch);
        }
        y += rh + p;
        float half = iw / 2;
        if (ui.checkbox("loop", x, y, half, "LOOPED", e.looped) && e.voice) audio::setLoop(e.voice, e.looped);
        ui.checkbox("auto", x + half, y, half, "AUTOPLAY", e.autoplay);
        y += rh + p;
        const Entity* src = sounds::emitter(scene, e);
        if (src) {
            rowLabel("RANGE");
            if (ui.dragFloat("range", fx, y, fw, rh, e.range, 0.1f, 1)) e.range = clampf(e.range, 0.5f, 1000);
            y += rh + p;
            y += wrapText(ui, x, y, iw, "3D SOUND: IT COMES FROM " + src->name + " AND FADES OUT TOWARDS THE RANGE.", theme::dim) + p;
        } else {
            y += wrapText(ui, x, y, iw, "HEARD EVERYWHERE THE SAME. PUT IT INSIDE A PART TO MAKE IT A 3D SOUND.", theme::dim) + p;
        }
        y += wrapText(ui, x, y, iw, "AUTOPLAY STARTS IT WITH THE GAME. SCRIPTS: sound:Play(), :Stop(), sound.Ended", theme::dim) + p;
        buttons();
        return;
    }

    // --- GUI elements
    if (e0.isGui()) {
        Entity& e = e0;
        sectionRow(ui, x, y, iw, "LAYOUT");
        pairRow("POSITION", "gp", e.gpos.ox, e.gpos.oy, 1, 0);
        float psx = e.gpos.sx * 100, psy = e.gpos.sy * 100;
        if (pairRow("POS %", "gps", psx, psy, 0.5f, 1)) { e.gpos.sx = psx / 100; e.gpos.sy = psy / 100; }
        if (pairRow("SIZE", "gs", e.gsize.ox, e.gsize.oy, 1, 0)) { e.gsize.ox = std::fmax(e.gsize.ox, -10000.0f); }
        float ssx = e.gsize.sx * 100, ssy = e.gsize.sy * 100;
        if (pairRow("SIZE %", "gss", ssx, ssy, 0.5f, 1)) { e.gsize.sx = ssx / 100; e.gsize.sy = ssy / 100; }
        float ax = e.anchor.x, ay = e.anchor.y;
        if (pairRow("ANCHOR", "ga", ax, ay, 0.01f, 2)) { e.anchor.x = clampf(ax, 0, 1); e.anchor.y = clampf(ay, 0, 1); }
        // quick placement: the nine anchor points
        {
            rowLabel("PLACE");
            float cw = (fw - 2 * s) / 3, ch = rh * 0.7f;
            const char* names[9] = {"TL", "T", "TR", "L", "C", "R", "BL", "B", "BR"};
            for (int i = 0; i < 9; ++i) {
                float bx = fx + (i % 3) * (cw + s), by = y + (i / 3) * (ch + s);
                std::string bid = std::string("place") + names[i];
                if (ui.button(bid.c_str(), bx, by, cw, ch, names[i])) {
                    float fxr = (i % 3) * 0.5f, fyr = (i / 3) * 0.5f;
                    e.anchor = {fxr, fyr, 0};
                    e.gpos = {fxr, (fxr == 0 ? 20.0f : fxr == 1 ? -20.0f : 0.0f), fyr, (fyr == 0 ? 20.0f : fyr == 1 ? -20.0f : 0.0f)};
                }
            }
            y += 3 * (ch + s) + p;
        }
        ui.checkbox("vis", x, y, iw, "VISIBLE", e.visible);
        y += rh + p;
        {
            rowLabel("Z INDEX");
            float z = (float)e.zindex;
            if (ui.dragFloat("gz", fx, y, fw, rh, z, 0.05f, 0)) e.zindex = (int)std::round(z);
            y += rh + p;
            rowLabel("ROTATION");
            ui.dragFloat("grot", fx, y, fw, rh, e.grot, 0.5f, 1);
            y += rh + p;
            float half = iw / 2;
            ui.checkbox("gclip", x, y, half, "CLIP KIDS", e.clipChildren);
            ui.checkbox("gscroll", x + half, y, half, "SCROLLABLE", e.scrollable);
            y += rh + p;
            ui.checkbox("gpass", x, y, iw, "MOUSE PASSES THROUGH", e.mousePass);
            y += rh + p;
        }

        sectionRow(ui, x, y, iw, e.kind == Kind::ImageLabel ? "IMAGE" : "BACKGROUND");
        if (e.kind == Kind::ImageLabel) {
            int dir;
            cycle("IMAGE", "img", e.texture.empty() ? "NONE" : assets::fileName(e.texture), dir);
            if (dir) {
                textureList = assets::listTextures();
                int n = (int)textureList.size() + 1, cur = 0;
                for (int i = 0; i < (int)textureList.size(); ++i)
                    if (textureList[i] == e.texture) cur = i + 1;
                cur = (cur + n + dir) % n;
                e.texture = cur == 0 ? "" : textureList[cur - 1];
                if (textureList.empty()) status("NO IMAGES YET - IMPORT ONE (CTRL+I OR DRAG IT INTO THE WINDOW)");
            }
            colorEditorAs(e.color, "TINT", "");
        } else {
            colorEditor(e.color);
        }
        rowLabel("OPACITY");
        if (ui.dragFloat("bga", fx, y, fw, rh, e.bgAlpha, 0.01f, 2)) e.bgAlpha = clampf(e.bgAlpha, 0, 1);
        y += rh + p;
        rowLabel("BORDER");
        if (ui.dragFloat("border", fx, y, fw, rh, e.border, 0.1f, 0)) e.border = clampf(std::round(e.border), 0, 50);
        y += rh + p;
        if (e.border > 0) colorEditorAs(e.borderColor, "BORDER C", "bc");

        if (e.hasText()) {
            sectionRow(ui, x, y, iw, "TEXT");
            rowLabel("TEXT");
            ui.textField("text", fx, y, fw, rh, e.text);
            y += rh + p;
            if (e.kind == Kind::TextBox) {
                rowLabel("HINT");
                ui.textField("tph", fx, y, fw, rh, e.placeholder);
                y += rh + p;
                ui.checkbox("tnum", x, y, iw, "NUMBERS ONLY", e.numbersOnly);
                y += rh + p;
            }
            int dir;
            static const char* fontNames[5] = {"PIXEL", "SANS", "BOLD", "MONO", "TITLE"};
            cycle("FONT", "font", fontNames[std::max(0, std::min(4, e.font))], dir);
            if (dir) e.font = (e.font + 5 + dir) % 5;
            float ts = e.textSize;
            rowLabel("SIZE");
            if (ui.dragFloat("tsize", fx, y, fw, rh, ts, 0.02f, e.font == 0 ? 0 : 1))
                e.textSize = e.font == 0 ? clampf(std::round(ts), 1, 16) : clampf(std::round(ts * 10) / 10, 0.5f, 16);
            y += rh + p;
            const char* al[3] = {"LEFT", "CENTER", "RIGHT"};
            cycle("ALIGN", "align", al[e.align], dir);
            if (dir) e.align = (e.align + 3 + dir) % 3;
            colorEditorAs(e.textColor, "TEXT C", "tc");
            rowLabel("See-through");
            if (ui.dragFloat("ttr", fx, y, fw, rh, e.textTransparency, 0.005f, 2)) e.textTransparency = clampf(e.textTransparency, 0, 1);
            y += rh + p;
        }
        if (e.kind == Kind::TextBox)
            y += wrapText(ui, x, y, iw, "THE PLAYER CLICKS IT AND TYPES. SCRIPTS: box.Submitted:Connect(function(text) ... end)", theme::dim) + p;
        else if (e.kind == Kind::TextButton)
            y += wrapText(ui, x, y, iw, "SCRIPTS: button.Clicked:Connect(function() ... end). IN THE GAME, HOLD ALT TO USE THE MOUSE.", theme::dim) + p;
        else
            y += wrapText(ui, x, y, iw, "DRAWN ON TOP OF THE GAME. DRAG IT IN THE VIEW TO MOVE IT.", theme::dim) + p;
        buttons();
        return;
    }

    // --- scripts
    if (e0.kind == Kind::Script) {
        sectionRow(ui, x, y, iw, "SCRIPT");
        ui.checkbox("vis", x, y, iw, "ENABLED", e0.visible);
        y += rh + p;
        ui.checkbox("module", x, y, iw, "MODULE (RUNS WHEN REQUIRED)", e0.module);
        y += rh + p;
        int lines = 0;
        for (char c : e0.source) if (c == '\n') ++lines;
        std::string err;
        try { slc::parse(e0.source); } catch (const slc::ScriptError& ex) { err = "LINE " + std::to_string(ex.line) + ": " + ex.msg; }
        ui.label(x, y + (rh - ui.textH()) * 0.5f, (std::to_string(lines) + " LINES").c_str(), theme::text);
        y += rh;
        if (err.empty()) ui.label(x, y + (rh - ui.textH()) * 0.5f, UI::nice("NO SYNTAX ERRORS").c_str(), theme::play);
        else y += wrapText(ui, x, y + 3 * s, iw, err, theme::danger * 1.2f) - rh;
        y += rh + p;
        if (ui.button("edit", x, y, iw, rh, "EDIT SCRIPT", false, &theme::accent)) openScript(id);
        y += rh + 2 * p;
        bool live = scene.rootService(id) == WORKSPACE;
        if (e0.module) y += wrapText(ui, x, y, iw, "A MODULE DOESN'T RUN BY ITSELF. OTHER SCRIPTS GET WHAT IT RETURNS WITH require(" + e0.name + ").", theme::dim) + p;
        else y += wrapText(ui, x, y, iw, live ? "RUNS WHEN YOU PRESS PLAY. DOUBLE-CLICK IT IN THE EXPLORER TO EDIT."
                                         : "NOT IN WORKSPACE, SO IT WON'T RUN. MOVE IT INTO WORKSPACE TO RUN IT.",
                      live ? theme::dim : theme::danger) + p;
        float bw = (iw - p) / 2;
        if (ui.button("dup", x, y, bw, rh, "DUPLICATE")) duplicateSelected();
        if (ui.button("del", x + bw + p, y, bw, rh, "DELETE", false, &theme::danger)) deleteSelected();
        y += rh;
        return;
    }

    // --- groups
    if (e0.isGroup()) {
        std::vector<int> all;
        scene.descendants(id, all);
        sectionRow(ui, x, y, iw, e0.kind == Kind::Model ? "MODEL" : "FOLDER");
        ui.label(x, y + (rh - ui.textH()) * 0.5f, ("Contains " + std::to_string(all.size()) + " objects").c_str(), theme::text);
        y += rh + p;
        AABB b;
        if (e0.kind == Kind::Model && selectionBounds(b)) {
            // moving the pivot moves everything inside
            vec3 c = (b.min + b.max) * 0.5f, v = c;
            if (vecRow("PIVOT", "piv", v, 0.02f, 2, -1e9f)) {
                vec3 d = v - c;
                for (int k : all) {
                    Entity* ch = scene.find(k);
                    if (ch && ch->hasTransform()) ch->pos += d;
                }
            }
        }
        if (e0.kind == Kind::Model) {
            Entity& m = *scene.find(id);
            bool loose = !m.frozen;
            if (ui.checkbox("mfrozen", x, y, iw, "Frozen", m.frozen)) loose = !m.frozen;
            y += rh + p;
            (void)loose;
            ui.checkbox("mvehicle", x, y, iw, "Vehicle (drive it with E)", m.vehicle);
            y += rh + p;
            if (m.vehicle) {
                Entity::VehicleCfg& v = m.veh;
                sectionRow(ui, x, y, iw, "Vehicle");
                auto num = [&](const char* label, const char* idp, float& val, float speed, int dec, float lo, float hi) {
                    rowLabel(label);
                    if (ui.dragFloat(idp, fx, y, fw, rh, val, speed, dec)) val = clampf(val, lo, hi);
                    y += rh + p;
                };
                rowLabel("Driving");
                if (ui.button("vmode", fx, y, fw, rh, v.mode ? "Simulation" : "Normal")) v.mode = 1 - v.mode;
                y += rh + p;
                num("Mass kg", "vmass", v.mass, 5, 0, 50, 100000);
                num("Max km/h", "vtop", v.topSpeed, 0.5f, 0, 5, 600);
                num("Power", "vpow", v.driveForce, 0.002f, 2, 0, 5);
                float gears = (float)v.gears;
                num("Gears", "vgears", gears, 0.05f, 0, 1, 8);
                v.gears = (int)std::round(gears);
                num("Drive front", "vbias", v.driveBias, 0.005f, 2, 0, 1);
                sectionRow(ui, x, y, iw, "Tires");
                num("Grip", "vgmax", v.gripMax, 0.005f, 2, 0.05f, 5);
                num("Slide grip", "vgmin", v.gripMin, 0.005f, 2, 0.05f, 5);
                num("Slip angle", "vslip", v.slipAngle, 0.05f, 1, 1, 45);
                num("Steering", "vsteer", v.steerLock, 0.1f, 0, 1, 80);
                num("Brakes", "vbrake", v.brakeForce, 0.005f, 2, 0, 5);
                num("Brakes front", "vbbias", v.brakeBias, 0.005f, 2, 0, 1);
                num("Handbrake", "vhand", v.handbrake, 0.005f, 2, 0, 5);
                sectionRow(ui, x, y, iw, "Suspension");
                num("Stiffness", "vstiff", v.stiffness, 0.005f, 2, 0.1f, 10);
                num("Damping", "vdamp", v.damping, 0.005f, 2, 0, 3);
                num("Travel m", "vtravel", v.travel, 0.002f, 2, 0.02f, 2);
                num("Anti-roll", "vanti", v.antiRoll, 0.005f, 2, 0, 5);
                num("Roll centre", "vroll", v.rollCentre, 0.005f, 2, 0, 1);
                num("Downforce", "vdown", v.downforce, 0.005f, 2, 0, 5);
                vecRow("Weight at", "vcom", v.comOffset, 0.01f, 2, -1e9f);
                y += wrapText(ui, x, y, iw, "Parts named Wheel... are the wheels. The biggest other part is the body; its front is its -Z side. "
                                            "Normal helps you steer; Simulation is heavy and slides more.", theme::dim) + p;
            }
        }
        y += p;
        y += wrapText(ui, x, y, iw, e0.kind == Kind::Model
                          ? "A MODEL GROUPS OBJECTS INTO ONE THING: CLICKING ANY PART IN THE VIEW SELECTS THE WHOLE MODEL."
                          : "A FOLDER ONLY ORGANIZES THE EXPLORER. PARTS INSIDE ARE STILL SELECTED ONE BY ONE.", theme::dim) + p;
        float bw = (iw - p) / 2;
        if (ui.button("ungroup", x, y, iw, rh, "UNGROUP")) { ungroupSelected(); return; }
        y += rh + p;
        if (ui.button("dup", x, y, bw, rh, "DUPLICATE")) duplicateSelected();
        if (ui.button("del", x + bw + p, y, bw, rh, "DELETE", false, &theme::danger)) deleteSelected();
        return;
    }

    // --- lights
    if (e0.kind == Kind::Light) {
        sectionRow(ui, x, y, iw, "TRANSFORM");
        vecRow("POSITION", "pos", e0.pos, 0.02f, 2, -1e9f);
        sectionRow(ui, x, y, iw, "LIGHT");
        colorEditor(scene.find(id)->color);
        Entity& e = *scene.find(id);
        rowLabel("BRIGHTNESS");
        if (ui.dragFloat("bright", fx, y, fw, rh, e.brightness, 0.02f, 2)) e.brightness = clampf(e.brightness, 0, 50);
        y += rh + p;
        rowLabel("RANGE");
        if (ui.dragFloat("range", fx, y, fw, rh, e.range, 0.05f, 1)) e.range = clampf(e.range, 0.5f, 200);
        y += rh + p;
        rowLabel("TYPE");
        if (ui.button("ltype", fx, y, fw, rh, e.spot ? "SPOT" : "POINT")) {
            bool to = !e.spot;
            for (int sid : selection)
                if (Entity* o = scene.find(sid)) if (o->kind == Kind::Light) o->spot = to;
        }
        y += rh + p;
        if (e.spot) {
            rowLabel("ANGLE");
            if (ui.dragFloat("sangle", fx, y, fw, rh, e.spotAngle, 0.3f, 0)) e.spotAngle = clampf(e.spotAngle, 1, 170);
            y += rh + p;
            vecRow("ROTATION", "rot", e0.rot, 0.3f, 1, -1e9f);
        }
        ui.checkbox("lshadow", x, y, iw, "CASTS SHADOWS", e.lightShadows);
        y += rh + p;
        ui.checkbox("vis", x, y, iw, "ENABLED", e.visible);
        y += rh + 2 * p;
        y += wrapText(ui, x, y, iw, e.spot ? "A SPOT LIGHT: A CONE OF LIGHT. IT POINTS DOWN - TURN IT WITH ROTATION. THE CUBE IS ONLY SHOWN IN THE EDITOR."
                                         : "A POINT LIGHT: IT SHINES IN ALL DIRECTIONS. THE CUBE IS ONLY SHOWN IN THE EDITOR - IN THE GAME YOU SEE JUST ITS LIGHT.", theme::dim) + p;
        y += wrapText(ui, x, y, iw, "THE 4 CLOSEST LIGHTS WITH CASTS SHADOWS ON HAVE SHADOWS.", theme::dim) + p;
        float bw = (iw - p) / 2;
        if (ui.button("dup", x, y, bw, rh, "DUPLICATE")) duplicateSelected();
        if (ui.button("del", x + bw + p, y, bw, rh, "DELETE", false, &theme::danger)) deleteSelected();
        return;
    }

    // --- parts and mesh parts
    bool spawn = e0.kind == Kind::Part && e0.shape == Shape::Spawn;
    sectionRow(ui, x, y, iw, e0.kind == Kind::Part ? "SHAPE" : "MESH");
    if (e0.kind == Kind::Part) {
        if (spawn) {
            rowLabel("SHAPE");
            ui.labelCentered(fx, y, fw, rh, shapeName(e0.shape), theme::play);
            y += rh + p;
        } else {
            int dir;
            cycle("SHAPE", "sh", shapeName(e0.shape), dir);
            int n = (int)Shape::Spawn;  // spawn can't be chosen in the shape switcher
            if (dir) scene.find(id)->shape = (Shape)(((int)e0.shape + n + dir) % n);
        }
    } else {
        rowLabel("MESH");
        const ModelAsset* m = assets::model(e0.mesh);
        std::string info = assets::fileName(e0.mesh);
        ui.label(fx + p, y + (rh - ui.textH()) * 0.5f, info.c_str(), m->ok ? theme::text : theme::danger);
        y += rh;
        char buf[64];
        if (m->ok) std::snprintf(buf, sizeof(buf), "%d TRIANGLES", m->triangles);
        else std::snprintf(buf, sizeof(buf), "FILE NOT FOUND");
        ui.label(fx + p, y + (rh - ui.textH()) * 0.5f, buf, theme::dim);
        y += rh + p;
    }
    Entity& e = *scene.find(id);
    sectionRow(ui, x, y, iw, "TRANSFORM");
    vecRow("POSITION", "pos", e.pos, 0.02f, 2, -1e9f);
    vecRow("ROTATION", "rot", e.rot, 0.5f, 0, -1e9f);
    vecRow("SCALE", "scl", e.scale, 0.02f, 2, 0.01f);
    sectionRow(ui, x, y, iw, "APPEARANCE");
    colorEditor(e.color);
    if (!spawn) {
        int dir;
        cycle("MATERIAL", "mat", materialName(e.material), dir);
        if (dir) {
            int m = (e.material + MATERIAL_COUNT + dir) % MATERIAL_COUNT;
            for (int sid : selection)
                if (Entity* se = scene.find(sid); se && se->isGeometry()) applyMaterial(*se, m);
            status(std::string("MATERIAL: ") + materialName(m) + " (ROUGHNESS AND METALNESS SET TO MATCH)");
        }
        rowLabel("ROUGHNESS");
        if (ui.dragFloat("rough", fx, y, fw, rh, e.roughness, 0.005f, 2)) e.roughness = clampf(e.roughness, 0, 1);
        y += rh + p;
        rowLabel("METALNESS");
        if (ui.dragFloat("metal", fx, y, fw, rh, e.metalness, 0.005f, 2)) e.metalness = clampf(e.metalness, 0, 1);
        y += rh + p;
    }

    // texture picker: the images in the project's assets folder
    if (!spawn) {
        int dir;
        std::string tname = e.texture.empty() ? (e.kind == Kind::MeshPart ? "FROM MODEL" : "NONE") : assets::fileName(e.texture);
        cycle("TEXTURE", "tex", tname, dir);
        if (dir) {
            textureList = assets::listTextures();
            int n = (int)textureList.size() + 1, cur = 0;
            for (int i = 0; i < (int)textureList.size(); ++i)
                if (textureList[i] == e.texture) cur = i + 1;
            cur = (cur + n + dir) % n;
            e.texture = cur == 0 ? "" : textureList[cur - 1];
            if (textureList.empty()) status("NO TEXTURES YET - IMPORT AN IMAGE (CTRL+I OR DRAG IT INTO THE WINDOW)");
        }
        if (e.kind == Kind::Part) {
            rowLabel("TILING");
            if (ui.dragFloat("tiling", fx, y, fw, rh, e.texScale, 0.01f, 2)) e.texScale = clampf(e.texScale, 0.01f, 100);
            y += rh + p;
        }
        std::string nname = e.normalMap.empty() ? "NONE" : assets::fileName(e.normalMap);
        cycle("NORMAL MAP", "nmap", nname, dir);
        if (dir) {
            textureList = assets::listTextures();
            int n = (int)textureList.size() + 1, cur = 0;
            for (int i = 0; i < (int)textureList.size(); ++i)
                if (textureList[i] == e.normalMap) cur = i + 1;
            cur = (cur + n + dir) % n;
            e.normalMap = cur == 0 ? "" : textureList[cur - 1];
            if (textureList.empty()) status("NO IMAGES YET - IMPORT A NORMAL MAP (THE BLUE-PURPLE BUMP IMAGE OF A TEXTURE)");
        }
    }

    // toggles
    float half = iw / 2;
    bool chk = e.checker > 0;
    ui.checkbox("glow", x, y, half, "GLOW", e.glow);
    if (ui.checkbox("chk", x + half, y, half, "CHECKER", chk)) e.checker = chk ? 1.0f : 0.0f;
    y += rh + s;
    ui.checkbox("vis", x, y, half, "VISIBLE", e.visible);
    ui.checkbox("shadow", x + half, y, half, "SHADOW", e.castShadow);
    y += rh + s;
    rowLabel("Transparency");
    if (ui.dragFloat("transp", fx, y, fw, rh, e.transparency, 0.005f, 2)) e.transparency = clampf(e.transparency, 0, 1);
    y += rh + p;
    sectionRow(ui, x, y, iw, "PHYSICS");
    ui.checkbox("solid", x, y, iw, "SOLID (PLAYER COLLIDES)", e.solid);
    y += rh + s;
    if (!spawn) {
        if (ui.checkbox("frozen", x, y, iw, "FROZEN (STAYS IN PLACE)", e.frozen)) e.vel = {};
        y += rh + s;
        y += wrapText(ui, x, y, iw, e.frozen ? "UNTICK IT TO MAKE THE OBJECT FALL, SLIDE AND GET PUSHED IN THE GAME."
                                             : "IN THE GAME IT FALLS, LANDS ON THINGS AND THE PLAYER CAN PUSH IT.", theme::dim) + p;
    }

    // behavior
    sectionRow(ui, x, y, iw, "BEHAVIOR");
    if (spawn) {
        y += wrapText(ui, x, y, iw, "PLAYER STARTS HERE. ROTATION Y = FACING.", theme::dim) + p;
    } else {
        int dir;
        cycle("BEHAVIOR", "bh", behaviorName(e.behavior), dir);
        int n = (int)Behavior::Count;
        if (dir) e.behavior = (Behavior)(((int)e.behavior + n + dir) % n);
        const char* desc = "";
        switch (e.behavior) {
            case Behavior::None:    desc = "OBJECT STAYS IN PLACE"; break;
            case Behavior::Rotate:  desc = "SPINS AROUND"; break;
            case Behavior::Bob:     desc = "FLOATS UP AND DOWN"; break;
            case Behavior::Collect: desc = "PLAYER CAN PICK IT UP"; break;
            case Behavior::Lava:    desc = "TOUCH = PLAYER RESTARTS"; break;
            case Behavior::Goal:    desc = "TOUCH = WIN"; break;
            default: break;
        }
        ui.label(x, y, UI::nice(desc).c_str(), theme::dim);
        y += rh + p;
    }

    float bw = (iw - p) / 2;
    if (ui.button("dup", x, y, bw, rh, "DUPLICATE")) duplicateSelected();
    if (ui.button("del", x + bw + p, y, bw, rh, "DELETE", false, &theme::danger)) deleteSelected();
}

void Editor::drawLightingProperties(float x, float& y, float iw) {
    float s = ui.s;
    float p = ui.pad();
    float rh = ui.rowH();
    float labelW = ui.textW("BOUNCE LIGHT") + 5 * s;
    float fx = x + labelW, fw = iw - labelW;
    Lighting& l = scene.lighting;
    auto rowLabel = [&](const char* t) { ui.label(x, y + (rh - ui.textH()) * 0.5f, UI::nice(t).c_str(), theme::dim); };
    auto num = [&](const char* label, const char* id, float& v, float speed, int dec, float mn, float mx) {
        rowLabel(label);
        if (ui.dragFloat(id, fx, y, fw, rh, v, speed, dec)) v = clampf(v, mn, mx);
        y += rh + p;
    };
    auto color = [&](const char* label, const char* id, vec3& c) {
        rowLabel(label);
        ui.colorField(id, fx, y, fw, rh, c);
        y += rh + p;
    };

    sectionRow(ui, x, y, iw, "PRESET");
    rowLabel("PRESET");
    if (ui.button("lt<", fx, y, rh, rh, "<")) applyPreset(l, (l.preset + PRESET_COUNT - 1) % PRESET_COUNT);
    ui.labelCentered(fx + rh, y, fw - 2 * rh, rh, presetName(l.preset));
    if (ui.button("lt>", fx + fw - rh, y, rh, rh, ">")) applyPreset(l, (l.preset + 1) % PRESET_COUNT);
    y += rh + 2 * p;

    sectionRow(ui, x, y, iw, "SUN");
    num("HEIGHT", "sunp", l.sunPitch, 0.3f, 0, -10, 90);
    num("ANGLE", "suny", l.sunYaw, 0.5f, 0, -360, 360);
    num("POWER", "sunb", l.sunBrightness, 0.01f, 2, 0, 5);
    color("COLOR", "sunc", l.sunColor);
    sectionRow(ui, x, y, iw, "AMBIENT, SKY AND FOG");
    color("AMBIENT", "amb", l.ambient);
    color("SKY", "skyt", l.skyTop);
    color("HORIZON", "skyh", l.skyHorizon);
    color("FOG", "fogc", l.fogColor);
    num("DENSITY", "fogd", l.fogDensity, 0.0002f, 4, 0, 0.5f);
    sectionRow(ui, x, y, iw, "SHADOWS");
    ui.checkbox("shadows", x, y, iw / 2, "SHADOWS", l.shadows);
    ui.checkbox("disc", x + iw / 2, y, iw / 2, "SUN DISC", l.sunDisc);
    y += rh + p;
    num("DARKNESS", "shs", l.shadowStrength, 0.005f, 2, 0, 1);
    num("SOFTNESS", "shsoft", l.shadowSoftness, 0.005f, 2, 0, 1);
    num("CONTACT", "shcon", l.contactShadows, 0.005f, 2, 0, 1);
    sectionRow(ui, x, y, iw, "CAMERA PICTURE");
    num("EXPOSURE", "pexp", l.exposure, 0.005f, 2, 0.05f, 8);
    num("BLOOM", "pbloom", l.bloom, 0.005f, 2, 0, 3);
    num("SOFT CORNERS", "pao", l.ao, 0.005f, 2, 0, 1);
    num("BOUNCE LIGHT", "pgi", l.bounceLight, 0.005f, 2, 0, 2);
    num("SUN RAYS", "prays", l.sunRays, 0.005f, 2, 0, 2);
    num("CONTRAST", "pcon", l.contrast, 0.003f, 2, 0.5f, 1.8f);
    num("SATURATION", "psat", l.saturation, 0.003f, 2, 0, 2);
    num("WARMTH", "ptemp", l.temperature, 0.005f, 2, -1, 1);
    num("VIGNETTE", "pvig", l.vignette, 0.005f, 2, 0, 1);
    ui.checkbox("prefl", x, y, iw, "REFLECTIONS (SMOOTH SURFACES)", l.reflections);
    y += rh + p;
    if (!Renderer::highQuality)
        y += wrapText(ui, x, y, iw, "GRAPHICS ARE SET TO LOW IN SETTINGS: BLOOM, SOFT CORNERS, BOUNCE LIGHT, SUN RAYS, CONTACT SHADOWS AND REFLECTIONS ARE OFF.", theme::danger) + p;
    y += p;
    y += wrapText(ui, x, y, iw, "A PRESET RESETS ALL VALUES. THEN TUNE THEM HERE - THE VIEW UPDATES LIVE.", theme::dim);
}

// ---------------------------------------------------------------- scripts: tabs, Output

void Editor::openScript(int id, int line) {
    Entity* e = scene.find(id);
    if (!e || e->kind != Kind::Script) return;
    if (code.scriptId != id) code.open(id, e->source);
    showCode = true;
    code.focused = true;
    if (line > 0) code.goToLine(line);
    select(id);
}

void Editor::closeScript() {
    code.close();
    showCode = false;
}

void Editor::addOutput(const std::string& t, bool error) {
    output.push_back({t, error, clock});
    ++outputTotal;
    if (output.size() > 500) output.erase(output.begin());
    outputFollow = true;
    // a runtime error in the open script: mark the line
    if (error && code.isOpen()) {
        const Entity* se = scene.find(code.scriptId);
        if (se) {
            std::string pre = se->name + ":";
            if (t.compare(0, pre.size(), pre) == 0) {
                int ln = std::atoi(t.c_str() + pre.size());
                size_t msgAt = t.find(": ", pre.size());
                if (ln > 0) code.markRuntimeError(ln, msgAt == std::string::npos ? t : t.substr(msgAt + 2));
            }
        }
    }
}

void Editor::drawTabs() {
    if (!code.isOpen()) return;
    float s = ui.s;
    float x = (float)vx, y = topH, h = tabH;
    ui.rect(x, y, (float)vw, h, theme::bgDark);
    const Entity* se = scene.find(code.scriptId);
    std::string name = se ? se->name : "script";
    auto tab = [&](const char* id, const std::string& label, bool active, float w) {
        bool over = ui.mouseIn(x, y + s, w, h - s);
        ui.rect(x, y + s, w, h - s, active ? theme::bg : (over ? theme::hover : theme::header));
        if (active) ui.rect(x, y + s, w, s, theme::accent);
        ui.label(x + 6 * s, y + (h - ui.textH()) * 0.5f + s * 0.5f, label.c_str(), active ? theme::text : theme::dim);
        ui.record(id, x, y, w, h);
        bool clicked = over && ui.in->mousePressed[plat::MOUSE_LEFT];
        x += w + s;
        return clicked;
    };
    if (tab("tab:scene", "SCENE", !showCode, ui.textW("SCENE") + 12 * s)) showCode = false;
    float cw = ui.textW(name.c_str()) + 26 * s;
    float cx = x;
    if (tab("tab:code", name, showCode, cw)) { showCode = true; code.focused = true; }
    // close button on the script tab
    float bx = cx + cw - 10 * s, by = y + (h - 8 * s) * 0.5f + s * 0.5f;
    bool overX = ui.mouseIn(bx, by, 8 * s, 8 * s);
    if (overX) ui.rect(bx, by, 8 * s, 8 * s, theme::danger);
    ui.labelCentered(bx, by, 8 * s, 8 * s, "x", theme::text);
    ui.record("tab:close", bx, by, 8 * s, 8 * s);
    if (overX && ui.in->mousePressed[plat::MOUSE_LEFT]) closeScript();
}

void Editor::drawOutput(const plat::Input& in) {
    if (animEdit && scene.find(animEdit)) { drawAnimator(in); return; }
    float s = ui.s;
    float x0 = (float)vx, y0 = outY, w = (float)vw, h = outH;
    float rh = ui.rowH(), p = ui.pad();
    ui.rect(x0, y0, w, h, theme::codeBg);
    ui.rect(x0, y0, w, rh, theme::header);
    // header: click to open / close
    bool overHead = ui.mouseIn(x0, y0, w - 50 * s, rh);
    arrowIcon(ui, x0 + p, y0 + 3.5f * s, outputOpen, theme::dim);
    int errors = 0;
    for (const OutLine& o : output) if (o.error) ++errors;
    std::string title = "Output";
    if (errors) title += "  (" + std::to_string(errors) + (errors == 1 ? " error)" : " errors)");
    ui.label(x0 + p + 8 * s, y0 + (rh - ui.textH()) * 0.5f, title.c_str(), errors ? theme::danger * 1.2f : theme::text);
    ui.record("output:head", x0, y0, w, rh);
    if (overHead && in.mousePressed[plat::MOUSE_LEFT]) { outputOpen = !outputOpen; saveLayout(); }
    if (ui.button("output:clear", x0 + w - 44 * s, y0 + s, 40 * s, rh - 2 * s, "CLEAR")) output.clear();
    if (!outputOpen) return;

    float ly0 = y0 + rh + s, lh = ui.textH() + 4 * s, listH = h - rh - 2 * s;
    float total = output.size() * lh;
    bool over = ui.mouseIn(x0, ly0, w, listH);
    if (over && in.wheel != 0) { outputScroll -= in.wheel * lh * 3; outputFollow = false; }
    float maxScroll = std::fmax(0.0f, total - listH);
    if (outputFollow) outputScroll = maxScroll;
    outputScroll = clampf(outputScroll, 0, maxScroll);
    if (outputScroll >= maxScroll - 1) outputFollow = true;
    ui.setClip(x0, ly0, w, listH);
    if (output.empty())
        ui.label(x0 + p, ly0 + 2 * s, "print() OUTPUT AND SCRIPT ERRORS APPEAR HERE", theme::dim * 0.8f);
    for (size_t i = 0; i < output.size(); ++i) {
        float y = ly0 + i * lh - outputScroll;
        if (y + lh < ly0 || y > ly0 + listH) continue;
        const OutLine& o = output[i];
        bool hover = ui.mouseIn(x0, y, w, lh);
        if (hover && o.error) ui.rect(x0, y, w, lh, theme::hover, 0.5f);
        ui.label(x0 + p, y + 2 * s, o.text.c_str(), o.error ? vec3(1.0f, 0.45f, 0.42f) : theme::text);
        // clicking an error opens the script at that line ("Name:12: message")
        if (hover && o.error && in.mousePressed[plat::MOUSE_LEFT]) {
            size_t c1 = o.text.find(':');
            if (c1 != std::string::npos) {
                std::string name = o.text.substr(0, c1);
                int line = std::atoi(o.text.c_str() + c1 + 1);
                for (const Entity& e : scene.entities)
                    if (e.kind == Kind::Script && e.name == name) { openScript(e.id, line); break; }
            }
        }
    }
    ui.clearClip();
}

void Editor::drawStatusBar() {
    float s = ui.s;
    float y = winH - statusH;
    ui.rect(0, y, (float)winW, statusH, theme::bgDark);
    float ty = y + (statusH - ui.textH()) * 0.5f;
    if (statusTime > 0) {
        float a = clampf(statusTime, 0, 1);
        ui.label(6 * s, ty, UI::nice(statusMsg).c_str(), theme::text * a + theme::bgDark * (1 - a));
    }
    char buf[96];
    bool dirty = this->dirty();
    std::snprintf(buf, sizeof(buf), "%s%s.slc  |  Objects: %d  |  %d FPS", dirty ? "* " : "", fileName.c_str(),
                  (int)scene.entities.size(), fps);
    ui.label(winW - ui.textW(buf) - 6 * s, ty, buf, theme::dim);
}

// ================================================================ play mode

std::string Editor::gameName() const {
    if (!builtName.empty()) return builtName;
    return hasProject && !project.name.empty() ? project.name : fileName;
}

void Editor::startPlay(bool here) {
    if (playing) return;
    quitRequested = false;
    physics::reset();
    driving = 0;
    chaseInit = false;
    closeAnimator();
    keepOffer = false;
    rewinding = false;
    liveCode = false;
    rewindSel = 0;
    timeline.clear();
    menu.open = false;
    sounds::stopAll(scene);   // editor previews
    vfx::clearAll();          // effects start fresh (their bursts fire again)
    controls = ControlsState();
    dataSave.open(gameName(), keepSaves);
    dataSaveFlush = 0;
    playBackup = scene;
    backupCacheOk = false;
    playing = true;
    gemsTotal = gemsTaken = 0;
    won = false;
    playMsgs.clear();
    for (Entity& e : scene.entities) {
        e.basePos = e.pos;
        e.baseRotY = e.rot.y;
        e.time = 0;
        e.collected = false;
        if (e.live && e.behavior == Behavior::Collect) ++gemsTotal;
    }
    flashlight = scene.lighting.preset == 2;
    respawn();
    if (here) {
        // TEST HERE: feet on whatever is under the editor camera, looking the same way
        vec3 o = edCam.pos;
        vec3 feet = o - vec3(0, 1.62f, 0);
        // the first solid floor below the camera (the player stands on it)
        for (float yy = o.y - 0.1f; yy > o.y - 80; yy -= 0.05f) {
            if (scene.collides(player.boxAt({o.x, yy - 0.05f, o.z}))) { feet = {o.x, yy, o.z}; break; }
        }
        player.pos = feet;
        player.vel = {};
        playCam.yaw = edCam.yaw;
        playCam.pitch = clampf(edCam.pitch, -1.2f, 1.2f);
        playCam.pos = player.eye();
    }
    plat::setMouseLocked(true);
    scriptMouseFree = mouseFree = false;
    guiHover = guiPressed = guiDrag = guiFocus = guiOver = 0;
    guiLeftDown = false;
    hintClock = 0;
    if (theme::testFullscreen() && !standalone && !plat::isFullscreen()) {
        plat::setFullscreen(true);
        fullForTest = true;
    }
    camState = CameraState();
    pendingScene.clear();
    sceneSwitched = false;
    playSceneName = fileName;
    for (Entity& e : scene.entities) {
        e.vel = {};
        e.asleep = false;
    }
    gizmoDrag = -1;
    flying = false;
    touching.clear();
    code.focused = false;

    // run the scripts
    ScriptContext ctx;
    ctx.scene = &scene;
    ctx.player = &player;
    ctx.lookDir = &lookDir;
    ctx.message = [this](const std::string& t, float secs) { showMessage(t, secs); };
    ctx.output = [this](const std::string& t, bool err) { addOutput(t, err); };
    ctx.respawn = [this]() { respawn(); };
    ctx.mouseFree = &scriptMouseFree;
    ctx.controls = &controls;
    ctx.dataSave = &dataSave;
    ctx.net = &mp;
    ctx.guiRect = [this](int id, float& x, float& y, float& w, float& h) {
        layoutGui();
        auto it = guiLayout.rects.find(id);
        if (it == guiLayout.rects.end()) return false;
        x = it->second.x; y = it->second.y; w = it->second.w; h = it->second.h;
        return true;
    };
    ctx.guiContentHeight = [this](int id) {
        layoutGui();
        auto it = guiLayout.nodes.find(id);
        return it == guiLayout.nodes.end() ? 0.0f : it->second.contentH;
    };
    ctx.guiFocus = &guiFocus;
    ctx.camera = &camState;
    ctx.loadScene = [this](const std::string& name, const std::string& at) { pendingScene = name; pendingStart = at; };
    ctx.quit = [this]() { quitRequested = true; };
    ctx.enterVehicle = [this](int id) { if (driving != id) { if (driving) exitVehicle(); enterVehicle(id); } };
    ctx.exitVehicle = [this]() { if (driving) exitVehicle(); };
    ctx.driving = &driving;   // a built game closes; a test goes back to the editor
    ctx.sceneName = playSceneName;
    ctx.getFullscreen = []() { return plat::isFullscreen(); };
    ctx.setFullscreen = [this](bool on) {
        plat::setFullscreen(on);
        fullForTest = false;   // the game decides now: it stays like this after the test
    };
    playCtx = ctx;
    scripts.resetShared();
    int n = 0;
    for (const Entity& e : scene.entities) if (e.kind == Kind::Script && e.live && e.visible) ++n;
    if (n) addOutput("--- test started, running " + std::to_string(n) + (n == 1 ? " script ---" : " scripts ---"), false);
    // sounds that start with the game (before the scripts, so scripts can stop them)
    for (Entity& e : scene.entities)
        if (e.kind == Kind::Sound && e.live && e.autoplay) sounds::play(e);
    anim::startAll(scene);
    scripts.start(ctx);
    scene.refresh();
    updateViewCam();
}

void Editor::updateViewCam() {
    if (camState.lookRequest) {   // Player:LookAt / Player.LookDirection
        vec3 d = normalize(camState.look);
        playCam.yaw = std::atan2(d.x, -d.z);
        playCam.pitch = clampf(std::asin(clampf(d.y, -1, 1)), -1.5f, 1.5f);
        camState.lookRequest = false;
        lookDir = playCam.forward();
    }
    playCam.fov = camState.fov * DEG;
    if (camState.mode == 0) {
        camState.pos = playCam.pos;
        camState.dir = playCam.forward();
        viewCam = playCam;
    } else {
        vec3 d = normalize(camState.dir);
        viewCam.pos = camState.pos;
        viewCam.yaw = std::atan2(d.x, -d.z);
        viewCam.pitch = std::asin(clampf(d.y, -0.999f, 0.999f));
        viewCam.fov = playCam.fov;
    }
}

void Editor::switchScene() {
    std::string name = pendingScene, at = pendingStart;
    pendingScene.clear();
    pendingStart.clear();
    std::string file = name;
    if (file.size() < 4 || file.compare(file.size() - 4, 4, ".slc") != 0) file += ".slc";
    Scene next;
    if (!next.load(file)) {
        addOutput("game:LoadScene: there is no scene \"" + name + "\" (" + file + " in the project folder)", true);
        return;
    }
    // the old scene stops; `shared` and DataSave stay
    scripts.stop();
    sounds::stopAll(scene);
    vfx::clearAll();
    timeline.clear();
    scene = next;
    sceneSwitched = true;
    playSceneName = file.substr(0, file.size() - 4);
    gemsTotal = gemsTaken = 0;
    won = false;
    for (Entity& e : scene.entities) {
        e.basePos = e.pos;
        e.baseRotY = e.rot.y;
        e.time = 0;
        e.collected = false;
        e.vel = {};
        e.asleep = false;
        if (e.live && e.behavior == Behavior::Collect) ++gemsTotal;
    }
    respawn();
    if (!at.empty()) {
        const Entity* start = nullptr;
        for (const Entity& e : scene.entities) if (e.name == at && e.hasTransform()) { start = &e; break; }
        if (start) {
            player.pos = start->pos + vec3(0, start->scale.y * 0.5f + 0.01f, 0);
            playCam.yaw = start->rot.y * DEG;
        } else addOutput("game:LoadScene: no part named \"" + at + "\" in " + name + " - starting at its player start", true);
    }
    guiHover = guiPressed = guiFocus = guiOver = 0;
    touching.clear();
    camState = CameraState();
    playCam.pos = player.eye();
    addOutput("--- scene " + playSceneName + " ---", false);
    for (Entity& e : scene.entities)
        if (e.kind == Kind::Sound && e.live && e.autoplay) sounds::play(e);
    anim::startAll(scene);
    playCtx.scene = &scene;
    playCtx.sceneName = playSceneName;
    scripts.start(playCtx);
    scene.refresh();
    updateViewCam();
}

void Editor::stopPlay() {
    driving = 0;
    physics::reset();
    if (!playing) return;
    scripts.stop();
    sounds::stopAll(scene);
    dataSave.flush();
    vfx::clearAll();
    playing = false;
    if (rewinding) { scene = liveScene; rewinding = false; }
    liveCode = false;
    testEnd = scene;
    scene = playBackup;  // everything goes back to the state before playing
    bool wasJoined = mpJoined;
    if (mp.state() != net::State::Off) mp.leave();
    mpJoined = false;
    if (wasJoined) {     // someone else's game: our own scene comes back, nothing to keep
        scene = beforeJoin;
        beforeJoin = Scene();
        testEnd = playBackup = scene;
    }
    // offer to keep what the test changed
    keepCount = standalone || sceneSwitched ? 0 : countTestChanges(playBackup, testEnd);
    keepOffer = keepCount > 0;
    keepTimer = 20;
    mouseFree = scriptMouseFree = false;
    plat::setMouseLocked(false);
    if (fullForTest) {   // "start tests in fullscreen": back to the window
        if (plat::isFullscreen()) plat::setFullscreen(false);
        fullForTest = false;
    }
    if (standalone) plat::requestQuit();
}

void Editor::respawn() {
    if (driving) exitVehicle();
    // speeds set by scripts survive a respawn
    float walk = player.walkSpeed, sprint = player.sprintSpeed, jump = player.jumpSpeed;
    bool keep = playing && scripts.running();
    player = Player();
    if (keep) { player.walkSpeed = walk; player.sprintSpeed = sprint; player.jumpSpeed = jump; }
    player.gravity = scene.gravity;
    const Entity* sp = scene.spawn();
    if (sp) {
        player.pos = sp->pos - vec3(0, sp->scale.y * 0.5f, 0) + vec3(0, 0.01f, 0);
        playCam.yaw = sp->rot.y * DEG;
    } else {
        player.pos = {0, 2, 0};
        playCam.yaw = 0;
    }
    playCam.pitch = 0;
    player.vel = {};
}

void Editor::playUpdate(const plat::Input& in, float dt) {
    hintClock += dt;
    if (in.pressed[plat::KEY_ESC]) {
        if (guiFocus) guiFocus = 0;   // stop typing in a TextBox
        else if (liveCode) { liveCode = false; code.focused = false; }
        else if (!standalone || escQuits) { stopPlay(); return; }
    }
    if (quitRequested) { quitRequested = false; stopPlay(); return; }
    if (in.pressed[plat::KEY_F1] && !standalone && timeline.count() > 0) { enterRewind(); return; }
    if (in.pressed[plat::KEY_F2] && !standalone) {
        if (liveCode) { liveCode = false; code.focused = false; }
        else openLiveCode();
    }
    // the mouse: locked for looking around, or free for GUI buttons (hold Alt, or a script sets MouseFree)
    bool wantFree = scriptMouseFree || in.down[plat::KEY_ALT] || liveCode || camState.mode == 1;
    if (wantFree && plat::mouseLocked()) plat::setMouseLocked(false);
    if (!wantFree && mouseFree) plat::setMouseLocked(true);   // Alt released: back to looking around
    mouseFree = wantFree;
    if (!mouseFree && !plat::mouseLocked() && in.mousePressed[plat::MOUSE_LEFT]) plat::setMouseLocked(true);
    bool active = plat::mouseLocked() || mouseFree;

    // GUI: the element under the mouse, clicks, typing in a TextBox, scrolling
    layoutGui();
    caretClock += dt;
    if (guiFocus) {
        const Entity* f = scene.find(guiFocus);
        if (!f || f->kind != Kind::TextBox || !guiLayout.rects.count(guiFocus)) guiFocus = 0;
    }
    int top = mouseFree ? gui::hit(scene, guiLayout, in.mouseX, in.mouseY, gui::Hit::Mouse) : 0;
    guiHover = top;
    auto mouseAt = [&]() { return std::vector<slc::Value>{slc::Value::number(in.mouseX), slc::Value::number(in.mouseY)}; };
    if (top != guiOver) {
        int old = guiOver;
        guiOver = top;
        if (old && scene.find(old)) scripts.guiEvent(old, "MouseLeave", {});
        if (top) scripts.guiEvent(top, "MouseEnter", {});
    }
    if (mouseFree && in.mousePressed[plat::MOUSE_LEFT]) {
        guiPressed = top;
        const Entity* t = scene.find(top);
        int nf = t && t->kind == Kind::TextBox ? top : 0;
        if (nf != guiFocus) { guiFocus = nf; caretClock = 0; }
        if (top) scripts.guiEvent(top, "MouseDown", mouseAt());
    }
    if (mouseFree && in.mousePressed[plat::MOUSE_RIGHT] && top) scripts.guiEvent(top, "RightClicked", mouseAt());
    if (guiLeftDown && !in.mouseDown[plat::MOUSE_LEFT]) {
        int b = guiPressed;
        guiPressed = 0;
        if (top) scripts.guiEvent(top, "MouseUp", mouseAt());
        if (b && b == top && scene.find(b)) scripts.clicked(b);
    }
    guiLeftDown = in.mouseDown[plat::MOUSE_LEFT];
    bool typing = guiFocus != 0;
    if (typing) {
        Entity* tb = scene.find(guiFocus);
        std::string before = tb->text;
        for (char ch : in.text) {
            if (ch == '\b') {
                while (!tb->text.empty() && ((unsigned char)tb->text.back() & 0xC0) == 0x80) tb->text.pop_back();   // a whole UTF-8 letter
                if (!tb->text.empty()) tb->text.pop_back();
            } else if ((unsigned char)ch >= 32 && ch != 127) {
                if (tb->numbersOnly && !(std::isdigit((unsigned char)ch) || ch == '-' || ch == '.' || ch == ',')) continue;
                if (tb->text.size() < 1000) tb->text += (tb->numbersOnly && ch == ',') ? '.' : ch;
            }
        }
        int id = guiFocus;
        if (tb->text != before) { caretClock = 0; scripts.guiEvent(id, "TextChanged", {slc::Value::string(tb->text)}); }
        if (in.pressed[plat::KEY_ENTER] && scene.find(id)) {
            std::string t = scene.find(id)->text;
            guiFocus = 0;
            scripts.guiEvent(id, "Submitted", {slc::Value::string(t)});
        }
    }
    bool scrolled = false;
    if (in.wheel != 0 && mouseFree) {
        for (int q = gui::hit(scene, guiLayout, in.mouseX, in.mouseY, gui::Hit::Any); q > 0; ) {
            Entity* e = scene.find(q);
            if (!e) break;
            if (e->scrollable && guiLayout.rects.count(q)) {
                float maxY = std::max(0.0f, guiLayout.nodes[q].contentH - guiLayout.rects[q].h);
                e->scrollY = clampf(e->scrollY - in.wheel * 40.0f, 0, maxY);
                scrolled = true;
                break;
            }
            q = e->parent;
        }
    }

    // keyboard and mouse for scripts (not while typing code or text)
    if (!liveCode) {
        for (int k = 0; k < plat::KEY_COUNT && !typing; ++k) {
            if (!*keyName(k)) continue;
            bool was = controls.keys[k];
            controls.keys[k] = in.down[k];
            if (in.pressed[k]) scripts.controlEvent("KeyPress", slc::Value::string(keyName(k)));
            else if (was && !in.down[k]) scripts.controlEvent("KeyRelease", slc::Value::string(keyName(k)));
        }
        static const char* mouseNames[plat::MOUSE_COUNT] = {"Left", "Right", "Middle"};
        for (int b = 0; b < plat::MOUSE_COUNT; ++b) {
            bool was = controls.mouse[b];
            controls.mouse[b] = in.mouseDown[b];
            bool usable = plat::mouseLocked() || mouseFree;   // a click that only catches the mouse doesn't count
            bool onButton = b == plat::MOUSE_LEFT && guiHover != 0;
            if (in.mousePressed[b] && usable && !onButton) scripts.controlEvent("MousePress", slc::Value::string(mouseNames[b]));
            else if (was && !in.mouseDown[b]) scripts.controlEvent("MouseRelease", slc::Value::string(mouseNames[b]));
        }
        if (in.wheel != 0 && !scrolled) scripts.controlEvent("Scroll", slc::Value::number(in.wheel));
        controls.mousePos = mouseFree ? vec3(in.mouseX, in.mouseY, 0) : vec3(winW * 0.5f, winH * 0.5f, 0);
        controls.mouseMove = {in.mouseDX, in.mouseDY, 0};
        // what the crosshair (or the free mouse) points at
        vec3 o, d;
        mouseRay(controls.mousePos.x, controls.mousePos.y, o, d);
        float dist = 0;
        int hit = scene.pick(o, d, false, &dist);
        controls.target = hit >= 0 && dist < 1000 ? scene.entities[hit].id : 0;
        controls.targetPoint = o + d * dist;
        controls.targetDist = dist;
    }

    PlayerInput pi;
    if (active && !liveCode && !typing) {
        if (plat::mouseLocked()) {
            playCam.yaw += in.mouseDX * 0.0022f;
            playCam.pitch = clampf(playCam.pitch - in.mouseDY * 0.0022f, -1.5f, 1.5f);
        }
        pi.forward = (in.down[plat::KEY_W] ? 1.f : 0.f) - (in.down[plat::KEY_S] ? 1.f : 0.f);
        pi.right   = (in.down[plat::KEY_D] ? 1.f : 0.f) - (in.down[plat::KEY_A] ? 1.f : 0.f);
        pi.jump    = in.down[plat::KEY_SPACE];
        pi.sprint  = in.down[plat::KEY_SHIFT];
        pi.crouch  = in.down[plat::KEY_CTRL] || in.down[plat::KEY_C];
        if (in.pressed[plat::KEY_F] && controls.defaultKeys) flashlight = !flashlight;
        if (in.pressed[plat::KEY_R] && controls.defaultKeys) { respawn(); for (Entity& e : scene.entities) e.collected = false; gemsTaken = 0; won = false; }
    }

    mpPlayUpdate(dt);
    if (!playing) return;

    // animations
    {
        std::vector<int> done;
        anim::update(scene, dt, done);
        for (int id : done) scripts.animationFinished(id);
    }

    // object behavior
    for (Entity& e : scene.entities) {
        if (!e.live) continue;
        e.time += dt;
        switch (e.behavior) {
            case Behavior::Rotate: e.rot.y = e.baseRotY + e.time * 90.0f; break;
            case Behavior::Bob:    e.pos.y = e.basePos.y + std::sin(e.time * 2.0f) * 0.5f; break;
            case Behavior::Collect:
                e.rot.y = e.baseRotY + e.time * 120.0f;
                e.pos.y = e.basePos.y + std::sin(e.time * 2.5f) * 0.12f;
                break;
            default: break;
        }
    }

    float left = dt;
    while (left > 0) {
        float step = left > 1.0f / 120.0f ? 1.0f / 120.0f : left;
        physics::Body body;
        if (driving) {
            // in a vehicle: the player rides along, the vehicle takes the keys
            const Entity* car = scene.find(driving);
            if (!car || !car->vehicle || !car->live) exitVehicle();
            else {
                bool keys = active && !liveCode && !typing;
                float thr = keys ? (in.down[plat::KEY_W] ? 1.f : 0.f) - (in.down[plat::KEY_S] ? 1.f : 0.f) : 0;
                float str = keys ? (in.down[plat::KEY_D] ? 1.f : 0.f) - (in.down[plat::KEY_A] ? 1.f : 0.f) : 0;
                physics::setVehicleInput(driving, thr, 0, str, keys && in.down[plat::KEY_SPACE]);
            }
        } else {
            prof::Scope ps(prof::Player);
            player.update(scene, pi, playCam.yaw, step);
            body.exists = true;
            body.box = player.boxAt(player.pos);
            body.vel = player.wishVel;
        }
        {
            prof::Scope ps(prof::Physics);
            physics::step(scene, step, body);
        }
        left -= step;
    }
    float targetEye = pi.crouch ? 1.0f : 1.62f;
    player.eyeHeight = lerpf(player.eyeHeight, targetEye, clampf(dt * 12.0f, 0, 1));
    playCam.pos = player.eye();

    // vehicles: get in and out with E, the chase camera behind the car
    nearVehicle = driving ? 0 : vehicleNear();
    bool useKey = active && !liveCode && !typing && controls.defaultKeys && in.pressed[plat::KEY_E];
    if (useKey && driving) exitVehicle();
    else if (useKey && nearVehicle) enterVehicle(nearVehicle);
    if (driving) {
        vec3 cp, cf, cu, cv;
        if (physics::vehicleFrame(driving, cp, cf, cu, cv)) {
            player.pos = cp - vec3(0, 0.5f, 0);
            player.vel = cv;
            // the camera swings behind the car; the mouse looks around, then it comes back
            if (plat::mouseLocked() && (in.mouseDX != 0 || in.mouseDY != 0)) {
                chaseYaw += in.mouseDX * 0.004f;
                chasePitch = clampf(chasePitch + in.mouseDY * 0.003f, -0.2f, 1.1f);
                chaseIdle = 0;
            } else chaseIdle += dt;
            if (chaseIdle > 1.2f) {
                chaseYaw *= std::exp(-3.0f * dt);
                chasePitch = lerpf(chasePitch, 0.18f, clampf(2.0f * dt, 0, 1));
            }
            vec3 flat = normalize(vec3(cf.x, 0, cf.z));
            if (length(flat) < 0.1f) flat = vec3(0, 0, -1);
            float baseYaw = std::atan2(flat.x, -flat.z) + chaseYaw;
            vec3 back{-std::sin(baseYaw), 0, std::cos(baseYaw)};
            float dist = 7.0f + clampf(length(cv) * 0.04f, 0, 2.5f);
            vec3 want = cp + back * (dist * std::cos(chasePitch)) + vec3(0, 1.4f + dist * std::sin(chasePitch), 0);
            // don't go through walls
            vec3 look = cp + vec3(0, 1.0f, 0);
            vec3 dir = want - look;
            float dl = length(dir);
            float hit = dl > 0.01f ? physics::raycast(scene, look, dir * (1.0f / dl), dl, nullptr, driving) : -1;
            if (hit >= 0) want = look + dir * ((hit - 0.3f) / dl);
            if (!chaseInit) { chasePos = want; chaseInit = true; }
            chasePos = chasePos + (want - chasePos) * clampf(8.0f * dt, 0, 1);
            vec3 d = normalize(look - chasePos);
            playCam.pos = chasePos;
            playCam.yaw = std::atan2(d.x, -d.z);
            playCam.pitch = std::asin(clampf(d.y, -0.99f, 0.99f));
        }
    }

    // object interaction
    AABB pb = player.boxAt(player.pos);
    AABB grow{pb.min - vec3(0.08f, 0.08f, 0.08f), pb.max + vec3(0.08f, 0.08f, 0.08f)};
    vec3 center = player.pos + vec3(0, 0.9f, 0);
    for (Entity& e : scene.entities) {
        if (e.collected || !e.live || !e.isGeometry()) continue;
        if (e.behavior == Behavior::Collect) {
            float r = std::fmax(e.scale.x, std::fmax(e.scale.y, e.scale.z)) * 0.5f;
            if (length(e.pos - center) < 0.95f + r) {
                e.collected = true;
                ++gemsTaken;
                if (gemsTaken == gemsTotal) showMessage("All collected!", 3);
            }
        } else if (e.behavior == Behavior::Lava && e.bounds().overlaps(grow)) {
            respawn();
            showMessage("Ouch! Try again", 2);
        } else if (e.behavior == Behavior::Goal && !won && e.bounds().overlaps(grow)) {
            won = true;
            showMessage("You win!", 1e9f, true);
        }
    }
    if (player.pos.y < -40.0f) {
        respawn();
        showMessage("You fell off the map", 2);
    }

    // scripts: Touched events for parts the player just started touching, then timers and game.Update
    lookDir = playCam.forward();
    std::vector<int> now;
    for (const Entity& e : scene.entities) {
        if (!e.live || !e.isGeometry() || e.collected) continue;
        // A rotated unit part cannot extend farther than the sum of its half axes.
        if (e.kind == Kind::Part) {
            float extent = (std::fabs(e.scale.x) + std::fabs(e.scale.y) + std::fabs(e.scale.z)) * 0.501f;
            if (e.pos.x - extent > grow.max.x || e.pos.x + extent < grow.min.x ||
                e.pos.z - extent > grow.max.z || e.pos.z + extent < grow.min.z) continue;
        }
        if (e.bounds().overlaps(grow)) now.push_back(e.id);
    }
    std::vector<int> fresh;
    for (int id : now)
        if (std::find(touching.begin(), touching.end(), id) == touching.end()) fresh.push_back(id);
    touching = now;
    {
        prof::Scope ss(prof::Scripts);
        for (int id : fresh) scripts.touched(id);
        scripts.update(dt);
    }
    scene.refresh();
    updateViewCam();
    if (!pendingScene.empty()) { switchScene(); if (!playing) return; }
    // the recorder for rewind
    if (!standalone) timeline.record(scene, player.pos, playCam.yaw, playCam.pitch, output.size(), dt);

    // effects, and the saved data (written at most once a second)
    vfx::update(scene, dt, true);
    dataSaveFlush += dt;
    if (dataSaveFlush > 1.0) { dataSaveFlush = 0; dataSave.flush(); }

    // sounds: 3D position, and Ended events
    std::vector<int> ended;
    sounds::update(scene, viewCam.pos, viewCam.right(), ended);
    for (int id : ended) scripts.soundEnded(id);
    for (PlayMsg& m : playMsgs) m.time -= dt;
    playMsgs.erase(std::remove_if(playMsgs.begin(), playMsgs.end(), [](const PlayMsg& m) { return m.time <= 0; }), playMsgs.end());
}

// a big message in the middle of the screen; several at once are shown under each other
void Editor::showMessage(const std::string& t, float secs, bool win) {
    if (t.empty()) return;
    for (PlayMsg& m : playMsgs)
        if (m.text == t) { m.time = secs; m.won = win; return; }
    playMsgs.push_back({t, secs, win});
    if (playMsgs.size() > 4) playMsgs.erase(playMsgs.begin());
    ++messageCount;
    messageLog.push_back(t);
    if (messageLog.size() > 50) messageLog.erase(messageLog.begin());
}

void Editor::drawPlayHud(const plat::Input& in) {
    ui.begin(renderer, in, winW, winH);
    if (mp.active()) {
        float s = ui.s;
        // names above the other players
        for (const net::PlayerInfo& o : mp.others()) {
            float sx, sy;
            vec3 top = o.pos + vec3(0, (o.crouch ? 1.2f : 1.75f) + 0.35f, 0);
            if (!worldToScreen(top, sx, sy)) continue;
            float d = length(top - viewCam.pos);
            if (d > 80) continue;
            float tw = ui.textW(o.name.c_str());
            ui.rect(sx - tw * 0.5f - 3 * s, sy - 10 * s, tw + 6 * s, 10 * s, {0, 0, 0}, 0.5f);
            ui.label(sx - tw * 0.5f, sy - 8.5f * s, o.name.c_str(), playerColor(o.id) * 0.5f + vec3(0.5f, 0.5f, 0.5f));
        }
        // the game and its code
        std::string info = mp.isHost() ? "HOSTING - CODE " + mp.code() : "IN " + mp.gameName();
        info += "  |  " + std::to_string(mp.others().size() + 1) + (mp.others().empty() ? " PLAYER" : " PLAYERS");
        float iw = ui.textW(info.c_str()) + 12 * s;
        ui.rect((winW - iw) * 0.5f, 4 * s, iw, 12 * s, {0, 0, 0}, 0.45f);
        ui.label((winW - iw) * 0.5f + 6 * s, 6.5f * s, info.c_str(), {1, 1, 1});
    }
    drawGui(false);
    if (liveCode) {
        drawLiveCode(in);
        ui.end();
        return;
    }
    float s = ui.s;
    float cx = winW * 0.5f, cy = winH * 0.5f;
    // vehicles: "E Drive" next to a car, the speedometer while driving
    if (controls.defaultKeys && nearVehicle && !driving) {
        const char* t = "E  Drive";
        float tw = ui.textW(t) + 12 * s;
        ui.rect(cx - tw * 0.5f, cy + 30 * s, tw, 13 * s, {0, 0, 0}, 0.5f);
        ui.label(cx - tw * 0.5f + 6 * s, cy + 33 * s, t, {1, 1, 1});
    }
    if (driving) {
        physics::VehicleState st;
        if (physics::vehicleState(driving, st)) {
            char sp[16], gr[16];
            std::snprintf(sp, sizeof(sp), "%d", (int)std::round(std::fabs(st.speed)));
            std::snprintf(gr, sizeof(gr), "%s", st.gear < 0 ? "R" : std::to_string(st.gear).c_str());
            float bw = 70 * s, bh = 36 * s, bx = winW - bw - 10 * s, by = winH - bh - 22 * s;   // above the key hints
            ui.rect(bx, by, bw, bh, {0, 0, 0}, 0.5f);
            renderer.text2D(bx + 6 * s, by + 5 * s, s * 2.6f, sp, {1, 1, 1});
            ui.label(bx + 8 * s + Renderer::textWidth(sp, s * 2.6f), by + 14 * s, "km/h", {0.8f, 0.8f, 0.85f});
            ui.label(bx + 6 * s, by + bh - 10 * s, (std::string("Gear ") + gr).c_str(), {0.8f, 0.8f, 0.85f});
            // the engine's speed
            float rx = bx + 6 * s + ui.textW((std::string("Gear ") + gr).c_str()) + 5 * s;   // after the gear, never over it
            float rw = std::max(8 * s, bx + bw - 6 * s - rx);
            ui.rect(rx, by + bh - 8 * s, rw, 3 * s, {0.25f, 0.25f, 0.28f});
            ui.rect(rx, by + bh - 8 * s, rw * clampf(st.rpm, 0, 1), 3 * s, st.rpm > 0.9f ? vec3(1, 0.3f, 0.2f) : vec3(0.3f, 0.8f, 1.0f));
            if (st.skidding) ui.label(bx + bw - 30 * s, by + 4 * s, "Skid", {1, 0.6f, 0.2f});
            const char* dk = "W S  Gas / brake    A D  Steer    Space  Handbrake    E  Get out";
            float dw = ui.textW(dk) + 10 * s;
            ui.rect((winW - dw) * 0.5f, 8 * s, dw, 13 * s, {0, 0, 0}, 0.45f);
            ui.label((winW - dw) * 0.5f + 5 * s, 11 * s, dk, {1, 1, 1});
        }
    }
    if (mouseFree || driving) {
        // no crosshair: the mouse is for the GUI, or the player sits in a car
    } else if (plat::mouseLocked()) {
        ui.rect(cx - 9, cy - 1, 18, 2, {1, 1, 1}, 0.85f);
        ui.rect(cx - 1, cy - 9, 2, 18, {1, 1, 1}, 0.85f);
    } else {
        ui.rect(0, 0, (float)winW, (float)winH, {0, 0, 0}, 0.45f);
        std::string ct = UI::nice("CLICK TO CONTINUE");
        const char* t = ct.c_str();
        ui.label((winW - ui.textW(t) * 1.5f) * 0.5f, cy - 10 * s, t, {1, 1, 1}, s * 1.5f);
    }
    char buf[64];
    if (gemsTotal > 0) {
        std::snprintf(buf, sizeof(buf), "Crystals %d/%d", gemsTaken, gemsTotal);
        ui.rect(8 * s, 8 * s, ui.textW(buf) + 10 * s, 13 * s, {0, 0, 0}, 0.45f);
        ui.label(13 * s, 11 * s, buf, {0.6f, 1.0f, 1.0f});
    }
    const char* t0 = controls.defaultKeys
                        ? (standalone ? "ESC = QUIT   F = FLASHLIGHT   R = RESTART   ALT = MOUSE"
                                      : "ESC = EDITOR   F1 = REWIND   F2 = CODE   F = LIGHT   R = RESTART   ALT = MOUSE")
                        : (standalone ? "ESC = QUIT   ALT = MOUSE" : "ESC = EDITOR   F1 = REWIND   F2 = CODE   ALT = MOUSE");
    std::string tn = UI::nice(t0);
    const char* t = tn.c_str();
    // the key hints: for the first seconds of a test, and while Tab is held; never in the finished game
    float hintAlpha = 0;
    if (!standalone) {
        if (in.down[plat::KEY_TAB] && guiFocus == 0) hintAlpha = 1;
        else if (theme::showTestHints()) hintAlpha = clampf(5.0f - hintClock, 0, 1);
    }
    if (hintAlpha > 0) {
        float tw = ui.textW(t);
        ui.rect((winW - tw) * 0.5f - 6 * s, winH - 17 * s, tw + 12 * s, 13 * s, {0, 0, 0}, 0.4f * hintAlpha);
        renderer.text2D(std::floor((winW - tw) * 0.5f), winH - 14 * s, s, t, {1, 1, 1}, hintAlpha);
    }
    // recent script output (fades after a few seconds); a built game doesn't show it to its players
    if (builtName.empty()) {
        int shown = 0;
        float y = winH - 30 * s;
        for (int i = (int)output.size() - 1; i >= 0 && shown < 6; --i) {
            const OutLine& o = output[i];
            float age = (float)(clock - o.time);
            if (age > 8.0f) break;
            float a = clampf(8.0f - age, 0, 1);
            ui.rect(8 * s, y - 2 * s, ui.textW(o.text.c_str()) + 8 * s, ui.textH() + 4 * s, {0, 0, 0}, 0.45f * a);
            ui.label(12 * s, y, o.text.c_str(), (o.error ? vec3(1.0f, 0.45f, 0.42f) : vec3(1, 1, 1)) * a);
            y -= ui.textH() + 6 * s;
            ++shown;
        }
    }
    {
        float big = s * 3, my = winH * 0.25f;
        for (const PlayMsg& m : playMsgs) {
            float a = clampf(m.time, 0, 1);
            vec3 col = m.won ? vec3(1.0f, 0.85f, 0.25f) : vec3(1, 1, 1);
            ui.label((winW - Renderer::textWidth(m.text.c_str(), big)) * 0.5f, my, m.text.c_str(), col * a, big);
            my += 7 * big + 8 * s;
        }
    }
    if (showPerf) drawPerf(vx + 8 * s, vy + 30 * s);
    ui.end();
}

// F3: where the time of a frame goes
void Editor::drawPerf(float x, float y) {
    float s = ui.s;
    std::vector<std::string> lines;
    char b[160];
    double frame = prof::average(prof::Frame);
    std::snprintf(b, sizeof b, "%d FPS   %.1f ms", fps, frame);
    lines.push_back(b);
    std::snprintf(b, sizeof b, "Objects drawn %d   skipped %d   draw calls %d", lastDrawn, lastCulled, prof::drawCalls());
    lines.push_back(b);
    for (int i = 1; i < prof::COUNT; ++i) {
        double ms = prof::average(i);
        if (ms < 0.01) continue;
        std::snprintf(b, sizeof b, "%-8s %6.2f ms", prof::name(i), ms);
        lines.push_back(b);
    }
    float w = 0;
    for (const std::string& l : lines) w = std::max(w, ui.textW(l.c_str()));
    float lh = ui.textH() + 3 * s;
    ui.rect(x, y, w + 12 * s, lh * lines.size() + 8 * s, {0, 0, 0}, 0.6f);
    for (size_t i = 0; i < lines.size(); ++i) ui.label(x + 6 * s, y + 4 * s + lh * i, lines[i].c_str(), i == 0 ? vec3(0.5f, 1.0f, 0.6f) : vec3(1, 1, 1));
}

bool Editor::gizmoScreen(int axis, float& cx, float& cy, float& tx, float& ty) {
    std::vector<int> ids;
    vec3 pivot;
    bool single = false;
    transformTargets(ids, pivot, single);
    if (ids.empty()) return false;
    const Entity* e = scene.find(ids[0]);
    return worldToScreen(pivot, cx, cy) &&
           worldToScreen(pivot + gizmoAxis(axis, single, e) * gizmoSize(pivot) * 0.85f, tx, ty);
}

// ================================================================ testing extras: rewind, live code, keeping changes

void Editor::enterRewind() {
    if (!playing || rewinding || timeline.count() == 0) return;
    rewinding = true;
    liveCode = false;
    code.focused = false;
    liveScene = scene;
    rewindFrame = timeline.count() - 1;
    rewindTime = timeline.frame(rewindFrame).time;
    rewindPlay = 0;
    rewindCam = playCam;
    rewindFly = false;
    for (Entity& e : scene.entities)
        if (e.voice) audio::setPaused(e.voice, true);
    plat::setMouseLocked(false);
    addOutput("--- rewind: the game is paused ---", false);
}

void Editor::leaveRewind() {
    if (!rewinding) return;
    scene = liveScene;
    rewinding = false;
    for (Entity& e : scene.entities)
        if (e.voice) audio::setPaused(e.voice, false);
    plat::setMouseLocked(true);
    mouseFree = false;
}

void Editor::scrubTo(int f) {
    if (!rewinding || timeline.count() == 0) return;
    f = std::max(0, std::min(timeline.count() - 1, f));
    rewindFrame = f;
    rewindTime = timeline.frame(f).time;
    timeline.rebuild(f, liveScene, scene);
}

void Editor::rewindUpdate(const plat::Input& in, float dt) {
    if (in.pressed[plat::KEY_ESC]) { leaveRewind(); stopPlay(); return; }
    if (in.pressed[plat::KEY_F1]) {
        if (rewindFrame >= timeline.count() - 1) { leaveRewind(); return; }
        scrubTo(timeline.count() - 1);
    }
    if (in.pressed[plat::KEY_SPACE]) rewindPlay = rewindPlay ? 0 : 1;
    if (in.repeat[plat::KEY_LEFT]) { rewindPlay = 0; scrubTo(rewindFrame - 1); }
    if (in.repeat[plat::KEY_RIGHT]) { rewindPlay = 0; scrubTo(rewindFrame + 1); }
    if (rewindPlay != 0 && timeline.count() > 0) {
        rewindTime += dt * rewindPlay;
        float t0 = timeline.frame(0).time, t1 = timeline.frame(timeline.count() - 1).time;
        if (rewindTime <= t0 || rewindTime >= t1) { rewindTime = clampf(rewindTime, t0, t1); rewindPlay = 0; }
        int f = timeline.frameAt(rewindTime);
        if (f != rewindFrame) {
            float keepT = rewindTime;
            scrubTo(f);
            rewindTime = keepT;
        }
    }
    // look around: right mouse + WASD, like in the editor
    bool overBar = in.mouseY > winH - 62 * ui.s;
    if (in.mousePressed[plat::MOUSE_RIGHT] && !overBar) { rewindFly = true; plat::setMouseLocked(true); }
    if (rewindFly && !in.mouseDown[plat::MOUSE_RIGHT]) { rewindFly = false; plat::setMouseLocked(false); }
    if (rewindFly) {
        rewindCam.yaw += in.mouseDX * 0.0025f;
        rewindCam.pitch = clampf(rewindCam.pitch - in.mouseDY * 0.0025f, -1.55f, 1.55f);
        vec3 move;
        if (in.down[plat::KEY_W]) move += rewindCam.forward();
        if (in.down[plat::KEY_S]) move -= rewindCam.forward();
        if (in.down[plat::KEY_D]) move += rewindCam.right();
        if (in.down[plat::KEY_A]) move -= rewindCam.right();
        if (in.down[plat::KEY_E]) move += vec3(0, 1, 0);
        if (in.down[plat::KEY_Q]) move -= vec3(0, 1, 0);
        if (length(move) > 0) rewindCam.pos += normalize(move) * flySpeed * (in.down[plat::KEY_SHIFT] ? 3.0f : 1.0f) * dt;
    }
    // click an object to see it (and to keep only it)
    if (in.mousePressed[plat::MOUSE_LEFT] && !overBar && !rewindFly && !ui.busy()) {
        mat4 proj = mat4::perspective(rewindCam.fov, (float)winW / (float)winH, 0.05f, 1000.0f);
        mat4 view = mat4::lookAt(rewindCam.pos, rewindCam.pos + rewindCam.forward(), {0, 1, 0});
        mat4 inv = (proj * view).inverse();
        float nx = in.mouseX / winW * 2.0f - 1.0f, ny = 1.0f - in.mouseY / winH * 2.0f;
        vec3 a = inv.transformPoint({nx, ny, -1}), b = inv.transformPoint({nx, ny, 1});
        int hit = scene.pick(rewindCam.pos, normalize(b - a), true);
        rewindSel = hit >= 0 ? scene.entities[hit].id : 0;
    }
}

void Editor::drawRewindHud(const plat::Input& in) {
    ui.begin(renderer, in, winW, winH);
    drawGui(false);
    float s = ui.s;
    // top: what this is
    const char* title = "REWIND - THE GAME IS PAUSED";
    ui.rect(0, 0, (float)winW, 16 * s, {0.10f, 0.12f, 0.20f}, 0.85f);
    ui.label(8 * s, 4.5f * s, title, {0.55f, 0.75f, 1.0f});
    const char* hint = "SPACE = REPLAY   LEFT/RIGHT = STEP   RIGHT MOUSE + WASD = LOOK   CLICK = SELECT   F1 = BACK TO NOW   ESC = STOP";
    if (ui.textW(hint) + ui.textW(title) + 24 * s < winW) ui.label(winW - ui.textW(hint) - 8 * s, 4.5f * s, hint, theme::dim);

    // script output up to that moment
    if (rewindFrame >= 0) {
        size_t upTo = std::min(output.size(), timeline.frame(rewindFrame).outputCount);
        int shown = 0;
        float y = winH - 72 * s;
        for (int i = (int)upTo - 1; i >= 0 && shown < 6; --i, ++shown) {
            const OutLine& o = output[(size_t)i];
            ui.rect(8 * s, y - 2 * s, ui.textW(o.text.c_str()) + 8 * s, ui.textH() + 4 * s, {0, 0, 0}, 0.5f);
            ui.label(12 * s, y, o.text.c_str(), o.error ? vec3(1, 0.45f, 0.4f) : vec3(1, 1, 1));
            y -= 13 * s;
        }
    }
    // the selected object then
    if (const Entity* se = scene.find(rewindSel)) {
        std::string a = se->name, b;
        char pb[96];
        std::snprintf(pb, sizeof(pb), "AT %.1f, %.1f, %.1f", se->pos.x, se->pos.y, se->pos.z);
        b = se->hasTransform() ? pb : "";
        float w = std::fmax(ui.textW(a.c_str()), ui.textW(b.c_str())) + 16 * s;
        ui.rect(winW - w - 8 * s, 22 * s, w, 26 * s, {0, 0, 0}, 0.6f);
        ui.label(winW - w, 26 * s, a.c_str(), {1, 0.7f, 0.3f});
        ui.label(winW - w, 37 * s, b.c_str(), theme::text);
    }

    // the timeline bar
    float bh = 56 * s, by = winH - bh;
    ui.rect(0, by, (float)winW, bh, {0.08f, 0.09f, 0.12f}, 0.92f);
    int n = timeline.count();
    float t0 = n ? timeline.frame(0).time : 0, t1 = n ? timeline.frame(n - 1).time : 0;
    float tx = 12 * s, tw = winW - 24 * s, ty = by + 8 * s, th = 10 * s;
    ui.rect(tx, ty, tw, th, theme::widget);
    float frac = t1 > t0 ? (rewindTime - t0) / (t1 - t0) : 1;
    ui.rect(tx, ty, tw * frac, th, {0.30f, 0.55f, 0.95f});
    // a mark for every printed line
    for (int i = 1; i < n; i += 1) {
        if (timeline.frame(i).outputCount != timeline.frame(i - 1).outputCount) {
            float mx = tx + tw * (timeline.frame(i).time - t0) / std::fmax(0.001f, t1 - t0);
            ui.rect(mx, ty - 2 * s, s, th + 4 * s, {1, 0.85f, 0.3f});
        }
    }
    ui.rect(tx + tw * frac - 1.5f * s, ty - 3 * s, 3 * s, th + 6 * s, {1, 1, 1});
    ui.record("rw_bar", tx, ty, tw, th);
    if (ui.in->mouseDown[plat::MOUSE_LEFT] && ui.mouseIn(tx, ty - 4 * s, tw, th + 8 * s) && n > 0) {
        float want = t0 + (t1 - t0) * clampf((ui.mx - tx) / tw, 0, 1);
        rewindPlay = 0;
        scrubTo(timeline.frameAt(want));
        rewindTime = want;
    }
    char tl[64];
    std::snprintf(tl, sizeof(tl), "%.1f S  /  %.1f S", rewindTime, t1);
    float bx = tx, yb = by + 26 * s, hb = 16 * s;
    auto btn = [&](const char* id, const char* t, bool hl = false, const vec3* c = nullptr) {
        float w = ui.textW(t) + 14 * s;
        bool r = ui.button(id, bx, yb, w, hb, t, hl, c);
        bx += w + 4 * s;
        return r;
    };
    if (btn("rw_back", "<< REPLAY", rewindPlay < 0)) rewindPlay = rewindPlay < 0 ? 0 : -1;
    if (btn("rw_play", rewindPlay > 0 ? "|| PAUSE" : "> REPLAY", rewindPlay > 0)) rewindPlay = rewindPlay > 0 ? 0 : 1;
    ui.label(bx + 4 * s, yb + (hb - ui.textH()) * 0.5f, tl, theme::text);
    bx += ui.textW(tl) + 14 * s;
    bool atNow = rewindFrame >= n - 1;
    static const vec3 keepCol{0.55f, 0.35f, 0.85f};
    // right side: what to do with this moment
    float rx = winW - 12 * s;
    auto rbtn = [&](const char* id, const char* t, const vec3* c) {
        float w = ui.textW(t) + 14 * s;
        rx -= w;
        bool r = ui.button(id, rx, yb, w, hb, t, false, c);
        rx -= 4 * s;
        return r;
    };
    if (rbtn("rw_now", atNow ? "> GO ON  F1" : "BACK TO NOW  F1", &theme::play)) {
        if (atNow) { leaveRewind(); ui.end(); return; }
        scrubTo(n - 1);
    }
    if (rbtn("rw_keep", "KEEP THIS MOMENT", &keepCol)) { ui.end(); keepMoment(false); return; }
    if (rewindSel && rbtn("rw_keepsel", "KEEP SELECTED", &keepCol)) { ui.end(); keepMoment(true); return; }
    ui.end();
}

// Resolve each animation track once, not once for every entity in the scene.
static std::unordered_set<int> animatedIds(const Scene& scene) {
    std::unordered_set<int> ids;
    for (const Entity& e : scene.entities) {
        if (e.kind != Kind::Animation) continue;
        for (const AnimTrack& tr : e.tracks) ids.insert(anim::targetOf(scene, e, tr.target));
    }
    return ids;
}

// the play-only state is removed; animated objects (spin, bob) go back to how they are in the editor
void Editor::cleanAfterTest(Scene& s, const Scene& editorVersion) const {
    const auto animated = animatedIds(editorVersion);
    std::vector<int> loose;
    for (const Entity& e : s.entities)
        if (e.parent == NO_PARENT) loose.push_back(e.id);
    for (int id : loose) s.removeTree(id);
    for (Entity& e : s.entities) {
        e.vel = {};
        e.asleep = false;
        e.voice = 0;
        e.collected = false;
        e.time = 0;
        e.animPlaying = false;
        e.animTime = 0;
        e.animRest.clear();
        if (e.behavior == Behavior::Rotate || e.behavior == Behavior::Bob || e.behavior == Behavior::Collect ||
            animated.count(e.id)) {
            if (const Entity* o = editorVersion.find(e.id)) { e.pos = o->pos; e.rot = o->rot; e.scale = o->scale; }
        }
    }
    s.refresh();
}

static bool differs(const Entity& a, const Entity& b, bool animated) {
    auto far = [](const vec3& p, const vec3& q) { return length(p - q) > 0.001f; };
    if (a.behavior == Behavior::Rotate || a.behavior == Behavior::Bob || a.behavior == Behavior::Collect) return false;
    bool moved = !animated && (far(a.pos, b.pos) || far(a.rot, b.rot) || far(a.scale, b.scale));   // animations move by themselves
    return a.parent != b.parent || moved || far(a.color, b.color) ||
           a.visible != b.visible || a.text != b.text || a.name != b.name || a.solid != b.solid || a.frozen != b.frozen ||
           a.gpos.ox != b.gpos.ox || a.gpos.oy != b.gpos.oy || a.gpos.sx != b.gpos.sx || a.gpos.sy != b.gpos.sy ||
           a.gsize.ox != b.gsize.ox || a.gsize.oy != b.gsize.oy || a.gsize.sx != b.gsize.sx || a.gsize.sy != b.gsize.sy ||
           a.texture != b.texture || a.brightness != b.brightness;
}

int Editor::countTestChanges(const Scene& before, const Scene& after) const {
    const auto animated = animatedIds(before);
    int n = 0;
    for (const Entity& e : after.entities) {
        if (e.parent == NO_PARENT) continue;
        const Entity* o = before.find(e.id);
        if (!o || differs(e, *o, animated.count(e.id) != 0)) ++n;
    }
    for (const Entity& o : before.entities)
        if (!after.find(o.id)) ++n;
    return n;
}

void Editor::copyFromTest(const Scene& from, const std::vector<int>& ids) {
    for (int root : ids) {
        std::vector<int> all{root};
        from.descendants(root, all);
        for (int id : all) {
            const Entity* src = from.find(id);
            if (!src) continue;
            Entity keep = *src;
            keep.vel = {};
            keep.voice = 0;
            keep.collected = false;
            keep.asleep = false;
            if (Entity* dst = scene.find(id)) {
                if (!scene.find(keep.parent) && !isService(keep.parent)) keep.parent = dst->parent;
                if (dst->parent != keep.parent) scene.invalidateIndex();
                *dst = keep;
            }
        }
    }
    scene.refresh();
}

void Editor::keepMoment(bool selectedOnly) {
    if (!playing || !rewinding) return;
    Scene moment = scene;   // the world shown in rewind
    int sel = rewindSel;
    float when = rewindTime;
    stopPlay();
    keepOffer = false;
    undoStack.push_back(scene.serialize());
    redoStack.clear();
    if (selectedOnly) {
        if (sel) copyFromTest(moment, {sel});
    } else {
        Scene before = scene;
        scene = moment;
        cleanAfterTest(scene, before);
    }
    committed = scene.serialize();
    pruneSelection();
    char buf[96];
    std::snprintf(buf, sizeof(buf), "KEPT %s FROM %.1f S OF THE TEST (CTRL+Z TO UNDO)", selectedOnly ? "THE OBJECT" : "THE WORLD", when);
    status(buf);
}

void Editor::keepTestChanges(bool selectedOnly) {
    if (playing || !keepOffer) return;
    undoStack.push_back(scene.serialize());
    redoStack.clear();
    if (selectedOnly) {
        copyFromTest(testEnd, selection);
        status("KEPT THE TEST'S CHANGES OF THE SELECTION (CTRL+Z TO UNDO)");
    } else {
        Scene before = scene;
        scene = testEnd;
        cleanAfterTest(scene, before);
        status("Kept everything the test changed (Ctrl+Z to undo)");
    }
    committed = scene.serialize();
    keepOffer = false;
    pruneSelection();
}

void Editor::drawKeepBanner() {
    float s = ui.s;
    std::string t = "The test changed " + std::to_string(keepCount) + (keepCount == 1 ? " object" : " objects");
    float bh = 16 * s, by = vy + vh - bh - 6 * s;
    float bx = vx + 6 * s;
    float w1 = ui.textW("KEEP ALL") + 14 * s, w2 = selection.empty() ? -4 * s : ui.textW("KEEP SELECTED") + 14 * s, w3 = 14 * s;
    float total = ui.textW(t.c_str()) + 16 * s + w1 + w2 + w3 + 12 * s;
    ui.rect(bx, by, total, bh, theme::bgDark, 0.95f);
    ui.outline(bx, by, total, bh, {0.55f, 0.35f, 0.85f}, s * 0.5f);
    ui.label(bx + 8 * s, by + (bh - ui.textH()) * 0.5f, t.c_str(), theme::text);
    float x = bx + ui.textW(t.c_str()) + 16 * s;
    static const vec3 keepCol{0.55f, 0.35f, 0.85f};
    if (ui.button("keep_all", x, by + 2 * s, w1, bh - 4 * s, "KEEP ALL", false, &keepCol)) keepTestChanges(false);
    x += w1 + 4 * s;
    if (!selection.empty() && ui.button("keep_sel", x, by + 2 * s, w2, bh - 4 * s, "KEEP SELECTED")) keepTestChanges(true);
    x += w2 + 4 * s;
    if (ui.button("keep_x", x, by + 2 * s, w3, bh - 4 * s, "X")) keepOffer = false;
}

void Editor::openLiveCode(int id) {
    if (!playing) return;
    if (!id) id = code.isOpen() && scene.find(code.scriptId) ? code.scriptId : 0;
    if (!id)
        for (const Entity& e : scene.entities)
            if (e.kind == Kind::Script && e.live) { id = e.id; break; }
    const Entity* e = scene.find(id);
    if (!e || e->kind != Kind::Script) { addOutput("there is no script to edit", true); return; }
    if (code.scriptId != id) code.open(id, e->source);
    else if (code.text() != e->source && !code.focused) code.setText(e->source);
    code.focused = true;
    liveCode = true;
}

bool Editor::applyLiveCode() {
    if (!playing || !code.isOpen()) return false;
    Entity* e = scene.find(code.scriptId);
    if (!e) return false;
    std::string src = code.text();
    try {
        slc::parse(src);
    } catch (const slc::ScriptError& err) {
        addOutput(e->name + ":" + std::to_string(err.line) + ": " + err.msg + " (not applied)", true);
        return false;
    }
    e->source = src;
    // the new code stays after the test, too
    if (Entity* b = playBackup.find(e->id)) { b->source = src; backupCacheOk = false; }
    addOutput("--- " + e->name + " reloaded ---", false);
    scripts.reloadScript(e->id, src);
    return true;
}

void Editor::drawLiveCode(const plat::Input& in) {
    float s = ui.s;
    float w = std::fmax(winW * 0.48f, 300 * s), x = winW - w, h = (float)winH;
    ui.rect(x, 0, w, h, theme::bg, 0.97f);
    // tabs: every script in the game
    float tx = x + 4 * s, th = 14 * s;
    ui.rect(x, 0, w, th + 4 * s, theme::bgDark);
    for (const Entity& e : scene.entities) {
        if (e.kind != Kind::Script || !e.live) continue;
        float tw = ui.textW(e.name.c_str()) + 12 * s;
        if (tx + tw > x + w - 4 * s) break;
        std::string id = "lc_tab" + std::to_string(e.id);
        if (ui.button(id.c_str(), tx, 2 * s, tw, th, e.name.c_str(), e.id == code.scriptId)) openLiveCode(e.id);
        tx += tw + 2 * s;
    }
    float barH = 18 * s;
    float ey = th + 6 * s, eh = h - ey - barH - 4 * s;
    plat::Input ci = in;
    bool ctrl = in.down[plat::KEY_CTRL];
    if (ctrl && in.pressed[plat::KEY_S]) { ci.pressed[plat::KEY_S] = false; applyLiveCode(); }
    code.frame(ui, ci, x, ey, w, eh, clock);
    float by = h - barH;
    ui.rect(x, by, w, barH, theme::bgDark);
    float bw = ui.textW("APPLY  CTRL+S") + 14 * s;
    if (ui.button("lc_apply", x + 4 * s, by + 2 * s, bw, barH - 4 * s, "APPLY  CTRL+S", false, &theme::play)) applyLiveCode();
    float cw = ui.textW("CLOSE  F2") + 14 * s;
    if (ui.button("lc_close", x + 8 * s + bw, by + 2 * s, cw, barH - 4 * s, "CLOSE  F2")) { liveCode = false; code.focused = false; }
    bool bad = code.hasSyntaxError();
    const char* note = bad ? "SYNTAX ERROR - FIX IT FIRST" : "APPLY RUNS THE NEW CODE";
    ui.label(x + 16 * s + bw + cw, by + (barH - ui.textH()) * 0.5f, note, bad ? theme::danger : theme::dim);
    // the output on the left, so you see what the new code prints
    int shown = 0;
    float y = winH - 30 * s;
    for (int i = (int)output.size() - 1; i >= 0 && shown < 8; --i, ++shown) {
        const OutLine& o = output[(size_t)i];
        ui.rect(8 * s, y - 2 * s, std::fmin(ui.textW(o.text.c_str()) + 8 * s, x - 16 * s), ui.textH() + 4 * s, {0, 0, 0}, 0.55f);
        ui.label(12 * s, y, o.text.c_str(), o.error ? vec3(1, 0.45f, 0.4f) : vec3(1, 1, 1));
        y -= 13 * s;
    }
    const char* head = "LIVE CODE - YOUR CHANGES RUN WHILE THE GAME GOES ON";
    ui.rect(6 * s, 4 * s, ui.textW(head) + 12 * s, 14 * s, {0.06f, 0.07f, 0.10f}, 0.8f);
    ui.label(12 * s, 7.5f * s, head, {0.55f, 0.75f, 1.0f});
}

// ================================================================ animator

std::string Editor::sceneText() const {
    if (!animEdit || animRestPose.empty()) return scene.serialize();
    Scene c = scene;   // the posed objects are saved where they rest
    anim::restore(c, animRestPose);
    return c.serialize();
}

void Editor::openAnimator(int id) {
    Entity* a = scene.find(id);
    if (!a || a->kind != Kind::Animation || playing) return;
    if (animEdit == id) return;
    closeAnimator();
    if (!scene.find(a->parent) || isService(a->parent)) { status("PUT THE ANIMATION INSIDE A MODEL OR A PART FIRST"); return; }
    animEdit = id;
    animT = 0;
    animPreview = animScrub = false;
    animScroll = 0;
    showCode = false;
    anim::captureRest(scene, *a, animRestPose);
    anim::pose(scene, *a, animRestPose, animT);
    anim::captureRest(scene, *a, animApplied);
    status("ANIMATOR: MOVE, TURN OR SCALE OBJECTS - EACH CHANGE IS A KEY AT THE PLAYHEAD");
}

void Editor::closeAnimator() {
    if (!animEdit) return;
    anim::restore(scene, animRestPose);
    animEdit = 0;
    animPreview = animScrub = false;
    animRestPose.clear();
    animApplied.clear();
}

void Editor::setAnimatorTime(float t) {
    Entity* a = scene.find(animEdit);
    if (!a) return;
    animT = clampf(t, 0, a->length);
    anim::pose(scene, *a, animRestPose, animT);
    animApplied.clear();
    for (const AnimRest& r : animRestPose)
        if (const Entity* e = scene.find(r.id)) animApplied.push_back({r.id, e->pos, e->rot, e->scale});
}

void Editor::animatorResync() {
    if (!animEdit) return;
    Entity* a = scene.find(animEdit);
    if (!a || a->kind != Kind::Animation) { animEdit = 0; animRestPose.clear(); animApplied.clear(); return; }
    anim::captureRest(scene, *a, animRestPose);   // the scene from the history is at rest
    setAnimatorTime(animT);
}

void Editor::animatorKey() {
    Entity* a = scene.find(animEdit);
    if (!a) return;
    std::vector<int> ids;
    for (const AnimRest& r : animRestPose)
        if (std::find(selection.begin(), selection.end(), r.id) != selection.end()) ids.push_back(r.id);
    if (ids.empty()) for (const AnimRest& r : animRestPose) ids.push_back(r.id);
    for (int id : ids)
        for (const AnimRest& r : animRestPose)
            if (r.id == id) anim::setKey(scene, *a, r, animT);
    char buf[80];
    std::snprintf(buf, sizeof(buf), "KEY AT %.2f S: %d OBJECT%s", animT, (int)ids.size(), ids.size() == 1 ? "" : "S");
    status(buf);
}

void Editor::animatorUpdate(float dt) {
    Entity* a = scene.find(animEdit);
    if (!a || a->kind != Kind::Animation || isService(a->parent) || !scene.find(a->parent)) {
        animEdit = 0;
        animRestPose.clear();
        animApplied.clear();
        return;
    }
    bool editing = gizmoDrag >= 0 || ui.busy();
    if (!animPreview && !editing) {
        // objects added to the model while animating rest where they were put
        for (int id : anim::movable(scene, *a)) {
            bool known = false;
            for (const AnimRest& r : animRestPose) if (r.id == id) known = true;
            if (!known) {
                const Entity* e = scene.find(id);
                animRestPose.push_back({id, e->pos, e->rot, e->scale});
                animApplied.push_back(animRestPose.back());
            }
        }
        // a moved object gets a key at the playhead
        auto far = [](const vec3& p, const vec3& q) { return length(p - q) > 0.0005f; };
        std::string keyed;
        int count = 0;
        for (const AnimRest& was : animApplied) {
            const Entity* e = scene.find(was.id);
            if (!e || !(far(e->pos, was.pos) || far(e->rot, was.rot) || far(e->scale, was.scale))) continue;
            for (const AnimRest& r : animRestPose)
                if (r.id == was.id) anim::setKey(scene, *a, r, animT);
            keyed = e->name;
            ++count;
        }
        if (count) {
            char buf[120];
            if (count == 1) std::snprintf(buf, sizeof(buf), "KEY AT %.2f S: %s", animT, keyed.c_str());
            else std::snprintf(buf, sizeof(buf), "KEY AT %.2f S: %d OBJECTS", animT, count);
            status(buf);
        }
    }
    if (animPreview) {
        animT += dt * a->animSpeed;
        if (animT >= a->length || animT < 0) {
            if (a->looped && a->length > 0) animT = animT < 0 ? a->length + std::fmod(animT, a->length) : std::fmod(animT, a->length);
            else { animT = clampf(animT, 0, a->length); animPreview = false; }
        }
    }
    if (animPreview || !editing) setAnimatorTime(animT);
}

void Editor::drawAnimator(const plat::Input& in) {
    float s = ui.s;
    float x0 = (float)vx, y0 = outY, w = (float)vw, h = outH;
    float rh = ui.rowH(), p = ui.pad();
    Entity* a = scene.find(animEdit);
    if (!a) return;
    ui.rect(x0, y0, w, h, theme::codeBg);
    float hh = rh + 4 * s;
    ui.rect(x0, y0, w, hh, theme::header);
    float bx = x0 + p, by = y0 + 2 * s;
    ui.label(bx, y0 + (hh - ui.textH()) * 0.5f, UI::nice("ANIMATOR").c_str(), theme::accent);
    bx += ui.textW("ANIMATOR") + 6 * s;
    std::string nm = a->name;
    if (nm.size() > 16) nm = nm.substr(0, 15) + ".";
    ui.label(bx, y0 + (hh - ui.textH()) * 0.5f, nm.c_str(), theme::text);
    bx += ui.textW(nm.c_str()) + 8 * s;
    auto hb = [&](const char* id, const char* t, bool hl = false, const vec3* c = nullptr) {
        float bw = ui.textW(t) + 10 * s;
        bool r = ui.button(id, bx, by, bw, rh, t, hl, c);
        bx += bw + 2 * s;
        return r;
    };
    if (hb("an_play", animPreview ? "|| STOP" : "> PLAY", animPreview, animPreview ? nullptr : &theme::play)) {
        animPreview = !animPreview;
        if (animPreview && animT >= a->length - 0.001f) animT = 0;
    }
    if (hb("an_start", "|<")) { animPreview = false; setAnimatorTime(0); }
    bx += 4 * s;
    if (hb("an_key", "+ KEY", false, &theme::accent)) animatorKey();
    std::vector<float> times = anim::keyTimes(*a);
    bool onKey = false;
    for (float t : times) if (std::fabs(t - animT) < 0.0005f) onKey = true;
    if (hb("an_del", "- KEY")) {
        int n = anim::removeKeysAt(*a, animT);
        status(n ? "REMOVED THE KEYS AT THE PLAYHEAD" : "NO KEY AT THE PLAYHEAD - CLICK A KEY FIRST");
        setAnimatorTime(animT);
    }
    // ease of the keys at the playhead
    int ease = -1;
    for (const AnimTrack& tr : a->tracks)
        for (const AnimKey& k : tr.keys) if (std::fabs(k.t - animT) < 0.0005f) ease = k.ease;
    static const char* easeNames[3] = {"LINEAR", "SMOOTH", "JUMP"};
    std::string et = std::string("EASE: ") + (ease < 0 ? "-" : easeNames[ease]);
    if (hb("an_ease", et.c_str()) ) {
        if (ease < 0) status("NO KEY AT THE PLAYHEAD - CLICK A KEY FIRST");
        else {
            for (AnimTrack& tr : a->tracks)
                for (AnimKey& k : tr.keys) if (std::fabs(k.t - animT) < 0.0005f) k.ease = (ease + 1) % 3;
            status(std::string("EASE: ") + easeNames[(ease + 1) % 3] + " (HOW IT GOES TO THE NEXT KEY)");
        }
    }
    bx += 4 * s;
    ui.checkbox("an_loop", bx, by, ui.textW("LOOP") + 16 * s, "LOOP", a->looped);
    bx += ui.textW("LOOP") + 26 * s;
    ui.label(bx, y0 + (hh - ui.textH()) * 0.5f, UI::nice("LENGTH").c_str(), theme::dim);
    bx += ui.textW("LENGTH") + 4 * s;
    if (ui.dragFloat("an_len", bx, by, 44 * s, rh, a->length, 0.02f, 2)) a->length = clampf(a->length, 0.05f, 600);
    bx += 48 * s;
    char tb[48];
    std::snprintf(tb, sizeof(tb), "%.2f S", animT);
    if (bx + ui.textW(tb) < x0 + w - rh - 8 * s) ui.label(bx, y0 + (hh - ui.textH()) * 0.5f, tb, onKey ? theme::accent : theme::text);
    if (ui.button("an_close", x0 + w - rh - 4 * s, by, rh + 2 * s, rh, "X")) { closeAnimator(); return; }

    // timeline
    float nameW = 92 * s;
    float ty = y0 + hh + 2 * s, rulerH = 11 * s;
    float tx = x0 + nameW, tw = w - nameW - 10 * s;
    float len = std::fmax(0.05f, a->length);
    auto xOf = [&](float t) { return tx + tw * (t / len); };
    ui.rect(tx, ty, tw, rulerH, theme::bgDark);
    float step = len <= 2.5f ? 0.25f : len <= 6 ? 0.5f : len <= 20 ? 1.0f : len <= 60 ? 5.0f : 10.0f;
    for (int i = 0; i * step <= len + 0.0001f; ++i) {
        float t = i * step, xx = xOf(t);
        bool major = std::fabs(std::fmod(t + 0.0001f, step * 4)) < 0.001f || step >= 1;
        ui.rect(xx, ty + (major ? 0 : rulerH * 0.55f), s * 0.5f, major ? rulerH : rulerH * 0.45f, theme::dim);
        if (major) {
            char lb[16];
            std::snprintf(lb, sizeof(lb), t == (int)t ? "%.0f" : "%.1f", t);
            ui.label(xx + 2 * s, ty + 2 * s, lb, theme::dim, s * 0.75f);
        }
    }
    // rows: all keys, then one per moved object
    float rowH2 = 11 * s;
    float ly = ty + rulerH + 2 * s, listH = y0 + h - ly - 2 * s;
    int rows = 1 + (int)a->tracks.size();
    if (ui.mouseIn(x0, ly, w, listH) && in.wheel != 0) animScroll -= in.wheel * rowH2 * 2;
    animScroll = clampf(animScroll, 0, std::fmax(0.0f, rows * rowH2 - listH));
    ui.setClip(x0, ly, w, listH);
    auto diamond = [&](float cx, float cy, const vec3& c, bool big) {
        float r = big ? 3.0f * s : 2.2f * s;
        for (int k = 0; k < 3; ++k) {
            float ww = r * 2 - k * r * 0.6f;
            ui.rect(cx - ww * 0.5f, cy - (k + 0.5f) * s * 0.7f, ww, s * 0.7f, c);
            ui.rect(cx - ww * 0.5f, cy + (k - 0.5f) * s * 0.7f, ww, s * 0.7f, c);
        }
    };
    for (int r = 0; r < rows; ++r) {
        float ry = ly + r * rowH2 - animScroll;
        if (ry + rowH2 < ly || ry > ly + listH) continue;
        if (r % 2 == 0) ui.rect(x0, ry, w, rowH2, theme::bg, 0.35f);
        float cy = ry + rowH2 * 0.5f;
        if (r == 0) {
            ui.label(x0 + p, ry + (rowH2 - ui.textH()) * 0.5f, UI::nice("ALL KEYS").c_str(), theme::text);
            for (float t : times) diamond(xOf(t), cy, std::fabs(t - animT) < 0.0005f ? theme::accent : theme::text, true);
            continue;
        }
        const AnimTrack& tr = a->tracks[(size_t)(r - 1)];
        int tid = anim::targetOf(scene, *a, tr.target);
        std::string label = tr.target.empty() ? (scene.find(a->parent) ? scene.find(a->parent)->name : "?") : tr.target;
        if (label.size() > 13) label = label.substr(0, 12) + ".";
        bool sel = tid && std::find(selection.begin(), selection.end(), tid) != selection.end();
        std::string rid = "an_row" + std::to_string(r);
        ui.record(rid, x0, ry, nameW - 2 * s, rowH2);
        if (ui.mouseIn(x0, ry, nameW - 2 * s, rowH2) && in.mousePressed[plat::MOUSE_LEFT] && tid) select(tid);
        ui.label(x0 + p, ry + (rowH2 - ui.textH()) * 0.5f, label.c_str(), tid ? (sel ? theme::accent : theme::dim) : theme::danger);
        for (const AnimKey& k : tr.keys) diamond(xOf(k.t), cy, std::fabs(k.t - animT) < 0.0005f ? theme::accent : theme::dim, false);
    }
    ui.clearClip();
    if (a->tracks.empty())
        ui.label(tx + 6 * s, ly + rowH2 + 3 * s, UI::nice("MOVE, TURN OR SCALE AN OBJECT - IT BECOMES A KEY AT THE PLAYHEAD").c_str(), theme::dim);
    // the playhead
    float px = xOf(animT);
    ui.rect(px - s * 0.5f, ty, s, y0 + h - ty - 2 * s, theme::accent);
    ui.rect(px - 3 * s, ty, 6 * s, 4 * s, theme::accent);
    // scrubbing: click or drag on the ruler or the rows (snaps to keys and to 0.05 s)
    ui.record("an_timeline", tx, ty, tw, y0 + h - ty);
    bool overLine = ui.mouseIn(tx - 4 * s, ty, tw + 8 * s, y0 + h - ty);
    if (overLine && in.mousePressed[plat::MOUSE_LEFT]) { animScrub = true; animPreview = false; }
    if (animScrub && !in.mouseDown[plat::MOUSE_LEFT]) animScrub = false;
    if (animScrub) {
        float t = clampf((in.mouseX - tx) / tw * len, 0, len);
        t = std::round(t * 20) / 20;
        for (float k : times) if (std::fabs(xOf(k) - in.mouseX) < 4 * s) t = k;
        if (std::fabs(t - animT) > 0.0001f) setAnimatorTime(t);
    }
}

// ================================================================ multiplayer

bool Editor::hostGame() {
    if (playing) return false;
    closeAnimator();
    std::string text = scene.serialize();
    std::string game = hasProject && !project.name.empty() ? project.name : fileName;
    if (!mp.host(theme::playerName(), game, text)) {
        status("CAN'T HOST: " + mp.error());
        addOutput("Multiplayer: " + mp.error(), true);
        return false;
    }
    startPlay();
    addOutput("--- hosting \"" + game + "\" - code " + mp.code() + " (port " + std::to_string(mp.port()) + ") ---", false);
    status("HOSTING - OTHERS JOIN WITH THE CODE " + mp.code());
    return true;
}

void Editor::openJoin() {
    if (playing) return;
    showJoin = true;
    joinError.clear();
    if (joinName.empty()) joinName = theme::playerName();
    mpBrowser.refresh();
}

bool Editor::joinGame(const std::string& target) {
    joinError.clear();
    if (!joinName.empty()) theme::setPlayerName(joinName);
    if (!mp.join(target, theme::playerName())) { joinError = mp.error(); return false; }
    mpJoining = true;
    return true;
}

void Editor::mpPlayUpdate(float dt) {
    if (mp.state() == net::State::Off) return;
    mp.setMine(player.pos, playCam.yaw, playCam.pitch, player.height < 1.5f);
    mp.update(dt);
    for (int id : mp.joinedIds) addOutput(mp.nameOf(id) + " joined the game", false);
    for (int id : mp.leftIds) addOutput(mp.nameOf(id) + " left the game", false);
    scripts.multiplayerEvents();
    if (mpJoined && mp.state() == net::State::Failed) {
        std::string why = mp.error();
        stopPlay();
        addOutput("Multiplayer: " + why, true);
        status(why);
    }
}

void Editor::drawJoin() {
    float s = ui.s;
    ui.rect(0, 0, (float)winW, (float)winH, {0, 0, 0}, 0.55f);
    float w = std::fmin(330 * s, winW - 20 * s), h = std::fmin(300 * s, winH - 20 * s);
    float x = (winW - w) * 0.5f, y = (winH - h) * 0.5f;
    float rh = ui.rowH(), p = ui.pad();
    ui.rect(x, y, w, h, theme::bg);
    ui.outline(x, y, w, h, theme::header, s);
    ui.rect(x, y, w, rh + 4 * s, theme::header);
    ui.label(x + p, y + (rh + 4 * s - ui.textH()) * 0.5f, UI::nice("JOIN A GAME").c_str(), theme::text);
    bool close = ui.button("join_close", x + w - rh - 4 * s, y, rh + 4 * s, rh + 4 * s, "X", false, &theme::header);
    if (ui.in && ui.in->pressed[plat::KEY_ESC]) close = true;
    float cx = x + 10 * s, cw = w - 20 * s, cy = y + rh + 12 * s;
    float lw = 70 * s;
    ui.label(cx, cy + (rh - ui.textH()) * 0.5f, UI::nice("YOUR NAME").c_str(), theme::dim);
    ui.textField("join_name", cx + lw, cy, cw - lw, rh, joinName);
    cy += rh + 6 * s;
    ui.label(cx, cy + (rh - ui.textH()) * 0.5f, UI::nice("GAME CODE").c_str(), theme::dim);
    float jb = 50 * s;
    ui.textField("join_code", cx + lw, cy, cw - lw - jb - 4 * s, rh, joinCode);
    bool busy = mpJoining;
    if (ui.button("join_go", cx + cw - jb, cy, jb, rh, "JOIN", true, &theme::play) && !busy) joinGame(joinCode);
    cy += rh + 4 * s;
    ui.label(cx + lw, cy, UI::nice("THE CODE THE HOST SEES, OR AN ADDRESS (1.2.3.4:47801)").c_str(), theme::dim, s * 0.75f);
    cy += 12 * s;
    // games on this network
    ui.rect(cx, cy, cw, rh, theme::header);
    ui.label(cx + p, cy + (rh - ui.textH()) * 0.5f, UI::nice("GAMES ON YOUR NETWORK").c_str(), theme::text);
    if (ui.button("join_refresh", cx + cw - 56 * s, cy + s, 54 * s, rh - 2 * s, "REFRESH")) mpBrowser.refresh();
    cy += rh + 2 * s;
    float listH = y + h - cy - 34 * s;
    ui.setClip(cx, cy, cw, listH);
    if (mpBrowser.games.empty())
        ui.label(cx + p, cy + 4 * s, mpBrowser.searching() ? UI::nice(UI::nice("LOOKING FOR GAMES...").c_str()).c_str() : UI::nice("NO GAMES FOUND - ASK FOR THE CODE").c_str(), theme::dim);
    float ry = cy;
    for (size_t i = 0; i < mpBrowser.games.size(); ++i) {
        const net::GameInfo& g = mpBrowser.games[i];
        float rowH = 22 * s;
        ui.rect(cx, ry, cw, rowH, theme::widget * 0.9f + theme::bg * 0.1f);
        ui.label(cx + p, ry + 3 * s, g.game.c_str(), theme::text);
        std::string sub = "BY " + g.host + "  |  " + std::to_string(g.players) + (g.players == 1 ? " PLAYER" : " PLAYERS") + "  |  " + g.code;
        ui.label(cx + p, ry + 12 * s, sub.c_str(), theme::dim, s * 0.75f);
        std::string id = "join_game" + std::to_string(i);
        if (ui.button(id.c_str(), cx + cw - 46 * s, ry + 4 * s, 42 * s, rowH - 8 * s, "JOIN", false, &theme::play) && !busy) {
            joinCode = g.code;
            joinGame(g.code);
        }
        ry += rowH + 2 * s;
    }
    ui.clearClip();
    // what is happening
    float sy = y + h - 30 * s;
    std::string line;
    vec3 col = theme::dim;
    if (mpJoining) {
        int pc = (int)(mp.progress() * 100);
        line = mp.state() == net::State::Connecting ? "CONNECTING TO " + mp.code() + "..." : "DOWNLOADING THE WORLD... " + std::to_string(pc) + "%";
        col = theme::accent;
    } else if (!joinError.empty()) {
        line = joinError;
        col = theme::danger;
    } else line = "OVER THE INTERNET, THE HOST'S ROUTER MUST FORWARD UDP PORT 47801";
    ui.label(cx, sy, line.c_str(), col);
    ui.label(cx, sy + 11 * s, "HOST YOUR OWN: TEST MENU (v) > HOST GAME", theme::dim, s * 0.75f);
    if (close) {
        if (mpJoining) { mp.leave(); mpJoining = false; }
        showJoin = false;
    }
}

// ================================================================ BUILD: a finished game

void Editor::openBuild() {
    if (playing || !hasProject) return;
    buildCfg = BuildSettings();
    buildCfg.name = project.name;
    buildCfg.startScene = project.mainScene.empty() ? "main" : project.mainScene;
    gamebuild::load(project.folder, buildCfg);
    if (buildCfg.name.empty()) buildCfg.name = project.name;
    buildDone = false;
    showBuild = true;
}

BuildResult Editor::buildGameNow() {
    if (dirty()) saveScene();   // the build uses the saved scenes
    gamebuild::save(project.folder, buildCfg);
    lastBuild = gamebuild::build(project.folder, buildCfg);
    buildDone = true;
    if (lastBuild.ok) {
        addOutput("Built " + buildCfg.name + " " + buildCfg.version + ": " + lastBuild.exe, false);
        for (const std::string& n : lastBuild.notes) addOutput("Build: " + n, false);
        status("GAME BUILT");
    } else {
        addOutput("Build failed: " + lastBuild.error, true);
        status("BUILD FAILED");
    }
    return lastBuild;
}

void Editor::drawBuild() {
    float s = ui.s;
    ui.rect(0, 0, (float)winW, (float)winH, {0, 0, 0}, 0.55f);
    float w = std::fmin(340 * s, winW - 20 * s), h = std::fmin(318 * s, winH - 20 * s);
    float x = (winW - w) * 0.5f, y = (winH - h) * 0.5f;
    float rh = ui.rowH(), p = ui.pad();
    ui.rect(x, y, w, h, theme::bg);
    ui.outline(x, y, w, h, theme::header, s);
    ui.rect(x, y, w, rh + 4 * s, theme::header);
    ui.label(x + p, y + (rh + 4 * s - ui.textH()) * 0.5f, UI::nice("BUILD GAME").c_str(), theme::text);
    bool close = ui.button("build_close", x + w - rh - 4 * s, y, rh + 4 * s, rh + 4 * s, "X", false, &theme::header);
    if (ui.in && ui.in->pressed[plat::KEY_ESC] && !ui.wantsKeyboard()) close = true;
    float cx = x + 10 * s, cw = w - 20 * s, cy = y + rh + 10 * s;
    float lw = 74 * s, fx = cx + lw, fw = cw - lw;
    auto row = [&](const char* label) { ui.label(cx, cy + (rh - ui.textH()) * 0.5f, UI::nice(label).c_str(), theme::dim); };
    auto next = [&]() { cy += rh + 4 * s; };
    auto cycle = [&](const char* idp, const std::string& text) {
        int dir = 0;
        std::string l = std::string(idp) + "<", r = std::string(idp) + ">";
        if (ui.button(l.c_str(), fx, cy, rh, rh, "<")) dir = -1;
        ui.labelCentered(fx + rh, cy, fw - 2 * rh, rh, text.c_str());
        if (ui.button(r.c_str(), fx + fw - rh, cy, rh, rh, ">")) dir = 1;
        return dir;
    };

    // the icon preview, top right of the fields
    float iconS = rh * 3 + 8 * s;
    float tfw = fw - iconS - 6 * s;
    row("GAME NAME");
    ui.textField("build_name", fx, cy, tfw, rh, buildCfg.name);
    float iconY = cy;
    next();
    row("AUTHOR");
    ui.textField("build_author", fx, cy, tfw, rh, buildCfg.author);
    next();
    row("VERSION");
    ui.textField("build_version", fx, cy, tfw, rh, buildCfg.version);
    next();
    ui.rect(fx + fw - iconS, iconY, iconS, iconS, theme::bgDark);
    GLuint itex = buildCfg.icon.empty() ? 0 : renderer.texture(buildCfg.icon);
    int iw = 0, ih = 0;
    if (itex && Renderer::textureSize(itex, iw, ih)) {
        float k = std::fmin(iconS / iw, iconS / ih);
        float dw = iw * k, dh = ih * k;
        renderer.image2D(fx + fw - iconS + (iconS - dw) * 0.5f, iconY + (iconS - dh) * 0.5f, dw, dh, itex, 0, 0);
    } else ui.labelCentered(fx + fw - iconS, iconY, iconS, iconS, "SLC", theme::dim);
    ui.outline(fx + fw - iconS, iconY, iconS, iconS, theme::header, s * 0.5f);

    row("DESCRIPTION");
    ui.textField("build_desc", fx, cy, fw, rh, buildCfg.description);
    next();
    // the icon: any image in the project's assets
    row("ICON");
    {
        std::vector<std::string> imgs = assets::listTextures();
        imgs.insert(imgs.begin(), "");
        int cur = 0;
        for (size_t i = 0; i < imgs.size(); ++i) if (imgs[i] == buildCfg.icon) cur = (int)i;
        int d = cycle("build_icon", buildCfg.icon.empty() ? "ENGINE ICON" : assets::fileName(buildCfg.icon));
        if (d) buildCfg.icon = imgs[(cur + d + (int)imgs.size()) % (int)imgs.size()];
    }
    next();
    row("START SCENE");
    {
        std::vector<std::string> scenes;
        std::error_code ec;
        for (auto& it : std::filesystem::directory_iterator(std::filesystem::u8path(project.folder), ec))
            if (it.path().extension() == ".slc") scenes.push_back(it.path().stem().u8string());
        std::sort(scenes.begin(), scenes.end());
        if (scenes.empty()) scenes.push_back(buildCfg.startScene);
        int cur = 0;
        for (size_t i = 0; i < scenes.size(); ++i) if (scenes[i] == buildCfg.startScene) cur = (int)i;
        int d = cycle("build_scene", buildCfg.startScene + ".slc");
        if (d) buildCfg.startScene = scenes[(cur + d + (int)scenes.size()) % (int)scenes.size()];
    }
    next();
    row("WINDOW");
    {
        static const int sizes[][2] = {{960, 540}, {1280, 720}, {1600, 900}, {1920, 1080}};
        int cur = 1;
        for (int i = 0; i < 4; ++i) if (sizes[i][0] == buildCfg.width && sizes[i][1] == buildCfg.height) cur = i;
        std::string t = std::to_string(buildCfg.width) + " X " + std::to_string(buildCfg.height);
        int d = cycle("build_size", t);
        if (d) {
            cur = (cur + d + 4) % 4;
            buildCfg.width = sizes[cur][0];
            buildCfg.height = sizes[cur][1];
        }
    }
    next();
    ui.checkbox("build_full", fx, cy, fw / 2, "FULLSCREEN", buildCfg.fullscreen);
    ui.checkbox("build_esc", fx + fw / 2, cy, fw / 2, "ESC QUITS", buildCfg.escQuits);
    next();
    row("FOLDER");
    std::string shown = buildCfg.output.empty() ? std::string("BUILDS (IN THE PROJECT)") : buildCfg.output;
    if (ui.textField("build_out", fx, cy, fw, rh, buildCfg.output)) {}
    if (buildCfg.output.empty() && !ui.wantsKeyboard()) ui.label(fx + p, cy + (rh - ui.textH()) * 0.5f, shown.c_str(), theme::dim);
    next();
    ui.checkbox("build_zip", fx, cy, fw, "ALSO MAKE A .ZIP TO SEND", buildCfg.zip);
    next();
#if defined(_WIN32)
    const char* platform = "WINDOWS 64-BIT";
#else
    const char* platform = "LINUX 64-BIT (THIS ENGINE)";
#endif
    row("PLATFORM");
    ui.label(fx, cy + (rh - ui.textH()) * 0.5f, platform, theme::text);
    next();

    // the result of the last build, above the buttons
    float bw = 70 * s, bh = rh + 2 * s, byy = y + h - bh - 6 * s;
    float by = byy - 30 * s;
    auto fit = [&](std::string t, float size) {
        while (t.size() > 4 && ui.textW(t.c_str()) * size > cw) t = "..." + t.substr(4);
        return t;
    };
    if (buildDone) {
        if (lastBuild.ok) {
            char sz[64];
            std::snprintf(sz, sizeof(sz), "%d FILES, %.1f MB", lastBuild.files, lastBuild.bytes / 1048576.0);
            ui.label(cx, by, UI::nice(std::string("BUILT: ") + sz).c_str(), theme::play);
            ui.label(cx, by + 10 * s, fit(lastBuild.folder, 0.75f).c_str(), theme::dim, s * 0.75f);
            if (!lastBuild.notes.empty()) {
                std::string n = lastBuild.notes[0];
                while (n.size() > 4 && ui.textW(n.c_str()) * 0.75f > cw) n = n.substr(0, n.size() - 4) + "...";
                ui.label(cx, by + 18 * s, n.c_str(), theme::dim, s * 0.75f);
            }
        } else {
            ui.label(cx, by, UI::nice("BUILD FAILED").c_str(), theme::danger);
            ui.label(cx, by + 10 * s, fit(lastBuild.error, 0.75f).c_str(), theme::danger, s * 0.75f);
        }
    } else {
        ui.label(cx, by, UI::nice("THE GAME RUNS WITHOUT THE EDITOR. SEND THE FOLDER OR THE ZIP.").c_str(), theme::dim, s * 0.75f);
        ui.label(cx, by + 9 * s, UI::nice("SETTINGS AND SAVES GO TO APPDATA / AUTHOR / GAME NAME.").c_str(), theme::dim, s * 0.75f);
    }
    if (ui.button("build_go", x + w - bw - 8 * s, byy, bw, bh, "BUILD", true, &theme::play)) buildGameNow();
    if (buildDone && lastBuild.ok && ui.button("build_open", x + w - 2 * bw - 12 * s, byy, bw, bh, "OPEN FOLDER"))
        plat::openInShell(lastBuild.folder);
#if defined(_WIN32)
    if (buildDone && lastBuild.ok && ui.button("build_run", x + w - 3 * bw - 16 * s, byy, bw, bh, "PLAY IT"))
        plat::restartWith(lastBuild.exe);
#endif
    if (close) {
        gamebuild::save(project.folder, buildCfg);
        showBuild = false;
    }
}

// ================================================================ INSERT window

namespace {
struct InsertItem {
    const char* category;
    const char* label;
    Kind kind;
    Shape shape;
    int preset;          // addObject presets: 1 crystal, 2 lava, 3 goal; 10 = spot light
    vec3 icon;
    const char* letter;
};
const InsertItem INSERT_ITEMS[] = {
    {"PARTS", "CUBE", Kind::Part, Shape::Cube, 0, {0.62f, 0.66f, 0.74f}, ""},
    {"PARTS", "SPHERE", Kind::Part, Shape::Sphere, 0, {0.62f, 0.66f, 0.74f}, "O"},
    {"PARTS", "CYLINDER", Kind::Part, Shape::Cylinder, 0, {0.62f, 0.66f, 0.74f}, "U"},
    {"PARTS", "PYRAMID", Kind::Part, Shape::Pyramid, 0, {0.62f, 0.66f, 0.74f}, "A"},
    {"PARTS", "RAMP", Kind::Part, Shape::Ramp, 0, {0.62f, 0.66f, 0.74f}, "/"},
    {"GAMEPLAY", "PLAYER START", Kind::Part, Shape::Spawn, 0, {0.35f, 0.85f, 0.45f}, "P"},
    {"GAMEPLAY", "CRYSTAL", Kind::Part, Shape::Pyramid, 1, {0.25f, 0.95f, 1.0f}, "*"},
    {"GAMEPLAY", "LAVA", Kind::Part, Shape::Cube, 2, {1.0f, 0.42f, 0.12f}, "~"},
    {"GAMEPLAY", "GOAL", Kind::Part, Shape::Cylinder, 3, {0.98f, 0.85f, 0.25f}, "G"},
    {"LIGHT AND EFFECTS", "POINT LIGHT", Kind::Light, Shape::Cube, 0, {1.0f, 0.90f, 0.45f}, "*"},
    {"LIGHT AND EFFECTS", "SPOT LIGHT", Kind::Light, Shape::Cube, 10, {1.0f, 0.90f, 0.45f}, "V"},
    {"LIGHT AND EFFECTS", "EFFECT", Kind::Effect, Shape::Cube, 0, {1.0f, 0.55f, 0.85f}, "+"},
    {"ORGANIZE", "MODEL", Kind::Model, Shape::Cube, 0, {0.95f, 0.60f, 0.25f}, "M"},
    {"ORGANIZE", "FOLDER", Kind::Folder, Shape::Cube, 0, {0.80f, 0.68f, 0.45f}, "F"},
    {"SCRIPTS AND ANIMATION", "SCRIPT", Kind::Script, Shape::Cube, 0, {0.35f, 0.85f, 0.70f}, ">"},
    {"SCRIPTS AND ANIMATION", "MODULE SCRIPT", Kind::Script, Shape::Cube, 11, {0.35f, 0.85f, 0.70f}, "{"},
    {"SCRIPTS AND ANIMATION", "ANIMATION", Kind::Animation, Shape::Cube, 0, {0.98f, 0.62f, 0.25f}, "A"},
    {"SOUND", "SOUND", Kind::Sound, Shape::Cube, 0, {0.40f, 0.80f, 0.95f}, "~"},
    {"VEHICLES AND PHYSICS", "CAR", Kind::Model, Shape::Cube, 20, {0.85f, 0.2f, 0.2f}, ""},
    {"VEHICLES AND PHYSICS", "PHYSICS CRATE", Kind::Part, Shape::Cube, 21, {0.62f, 0.42f, 0.22f}, ""},
    {"VEHICLES AND PHYSICS", "BALL", Kind::Part, Shape::Sphere, 22, {0.9f, 0.9f, 0.92f}, ""},
    {"GUI", "FRAME", Kind::Frame, Shape::Cube, 0, {0.80f, 0.82f, 0.88f}, "#"},
    {"GUI", "LABEL", Kind::TextLabel, Shape::Cube, 0, {0.80f, 0.82f, 0.88f}, "T"},
    {"GUI", "BUTTON", Kind::TextButton, Shape::Cube, 0, {0.45f, 0.70f, 1.00f}, "B"},
    {"GUI", "TEXT BOX", Kind::TextBox, Shape::Cube, 0, {0.95f, 0.95f, 0.97f}, "_"},
    {"GUI", "IMAGE", Kind::ImageLabel, Shape::Cube, 0, {0.80f, 0.82f, 0.88f}, "I"},
};
const int INSERT_COUNT = (int)(sizeof(INSERT_ITEMS) / sizeof(INSERT_ITEMS[0]));

std::string upper(std::string t) {
    for (char& c : t) c = (char)std::toupper((unsigned char)c);
    return t;
}
}  // namespace

void Editor::openPicker(float x, float y, bool standalone) {
    float s = ui.s;
    picker.open = true;
    picker.standalone = standalone;
    picker.search.clear();
    picker.scroll = 0;
    picker.w = 118 * s;
    picker.maxH = picker.h = std::fmin(190 * s, winH - topH - statusH - 4 * s);
    // next to the menu, flipped to the left when there is no room on the right
    if (!standalone && x + picker.w > winW - 2) x = menu.x - picker.w + s;
    picker.x = std::fmax(2.0f, std::fmin(x, winW - picker.w - 2));
    picker.y = std::fmax(topH, std::fmin(y, winH - statusH - picker.h - 2));
    ui.requestFocus("pick_search");
}

void Editor::drawPicker(const plat::Input& in) {
    (void)in;
    float s = ui.s;
    float x = picker.x, y = picker.y, w = picker.w;
    float rh = ui.rowH(), p = ui.pad();
    std::string q = upper(picker.search);

    // which items: in the GUI, its elements come first
    const Entity* te = scene.find(primary());
    bool inGui = primary() == GUI_SERVICE || (te && te->isGui());
    struct Row { std::string header; int item = -1; };
    std::vector<Row> rows;
    auto matches = [&](const InsertItem& it) {
        return q.empty() || std::string(it.label).find(q) != std::string::npos || std::string(it.category).find(q) != std::string::npos;
    };
    if (q.empty()) {
        // the most inserted ones (this session)
        std::vector<std::pair<int, int>> used;
        for (int i = 0; i < INSERT_COUNT; ++i) {
            auto f = insertCounts.find(INSERT_ITEMS[i].label);
            if (f != insertCounts.end()) used.push_back({f->second, i});
        }
        std::stable_sort(used.begin(), used.end(), [](const std::pair<int, int>& a, const std::pair<int, int>& b) { return a.first > b.first; });
        if (!used.empty()) {
            rows.push_back({"FREQUENTLY USED"});
            for (size_t k = 0; k < used.size() && k < 4; ++k) rows.push_back({"", used[k].second});
        }
    }
    std::vector<std::string> cats;
    if (inGui) cats.push_back("GUI");
    for (int i = 0; i < INSERT_COUNT; ++i)
        if (std::find(cats.begin(), cats.end(), INSERT_ITEMS[i].category) == cats.end()) cats.push_back(INSERT_ITEMS[i].category);
    for (const std::string& c : cats) {
        bool any = false;
        for (int i = 0; i < INSERT_COUNT; ++i) {
            if (c != INSERT_ITEMS[i].category || !matches(INSERT_ITEMS[i])) continue;
            if (!any) rows.push_back({c});
            any = true;
            rows.push_back({"", i});
        }
    }

    // the window: as tall as its list, up to its full height
    float headH = 10 * s, itemH = rh + s;
    float total = 0;
    for (const Row& r : rows) total += r.item < 0 ? headH : itemH;
    float fy = y + 3 * s;
    float ly = fy + rh + 3 * s;
    float h = std::fmin(picker.maxH, ly - y + std::fmax(total, itemH) + 3 * s);
    picker.h = h;
    float lh = y + h - ly - 2 * s;
    ui.rect(x + 2 * s, y + 2 * s, w, h, {0, 0, 0}, 0.35f);   // shadow
    ui.rect(x, y, w, h, theme::bg);
    ui.outline(x, y, w, h, theme::bgDark, s * 0.5f);
    ui.record("picker", x, y, w, h);
    // the search field
    ui.textField("pick_search", x + 3 * s, fy, w - 6 * s, rh, picker.search);
    if (picker.search.empty() && !ui.wantsKeyboard())
        ui.label(x + 3 * s + p, fy + (rh - ui.textH()) * 0.5f, "Search", theme::dim);
    picker.scroll = clampf(picker.scroll - picker.wheel * itemH * 2, 0, std::fmax(0.0f, total - lh));
    ui.setClip(x, ly, w, lh);
    float ry = ly - picker.scroll;
    int chosen = -1;
    for (const Row& r : rows) {
        if (r.item < 0) {
            if (ry + headH > ly && ry < ly + lh) ui.label(x + 5 * s, ry + 2 * s, UI::nice(r.header).c_str(), theme::accent, s * 0.75f);
            ry += headH;
            continue;
        }
        const InsertItem& it = INSERT_ITEMS[r.item];
        if (ry + itemH > ly && ry < ly + lh) {
            std::string id = std::string("pick:") + it.label;
            bool over = ui.mouseIn(x + s, std::fmax(ry, ly), w - 2 * s, std::fmin(ry + itemH, ly + lh) - std::fmax(ry, ly));
            if (over) ui.rect(x + s, ry, w - 5 * s, itemH, theme::accent * 0.8f);
            ui.record(id, x + s, ry, w - 5 * s, itemH);
            float isz = 9 * s, ix = x + 6 * s, iy = std::floor(ry + (itemH - isz) * 0.5f);
            Entity tmp;
            tmp.kind = it.kind;
            tmp.shape = it.shape;
            tmp.color = it.icon;
            tmp.spot = it.preset == 10;
            tmp.module = it.preset == 11;
            tmp.vehicle = it.preset == 20;
            vec3 icol;
            const PixelIcon& pic = iconFor(&tmp, 0, icol);
            drawPixelIcon(ui, pic, ix, iy, s, icol, false);
            ui.label(ix + isz + 5 * s, ry + (itemH - ui.textH()) * 0.5f, UI::nice(it.label).c_str(), over ? theme::textOn(theme::accent * 0.8f) : theme::text);
            if (over && ui.in->mousePressed[plat::MOUSE_LEFT]) chosen = r.item;
        }
        ry += itemH;
    }
    if (rows.empty()) ui.label(x + 5 * s, ly + 3 * s, "Nothing found", theme::dim);
    ui.clearClip();
    if (total > lh) {
        float bh = lh * lh / total;
        float by = ly + (lh - bh) * (picker.scroll / (total - lh));
        ui.rect(x + w - 3 * s, by, 1.5f * s, bh, theme::hover);
    }
    // Enter inserts the first match
    if (chosen < 0 && !q.empty() && ui.in->pressed[plat::KEY_ENTER])
        for (const Row& r : rows) if (r.item >= 0) { chosen = r.item; break; }

    if (chosen >= 0) {
        const InsertItem& it = INSERT_ITEMS[chosen];
        menu.open = false;
        picker.open = picker.standalone = false;
        ui.clearFocus();
        insertCounts[it.label]++;
        if (it.preset == 20) {
            // a car where the camera looks, facing the same way
            vec3 at = placeInFront(0.0f);
            int car = scene.addCar(at, edCam.yaw / DEG, insertParentFor(Kind::Model));
            scene.refresh();
            select(car);
            status("CAR ADDED - TEST AND PRESS E NEXT TO IT TO DRIVE");
            return;
        }
        size_t before = scene.entities.size();
        addObject(it.kind, it.shape, it.preset >= 10 ? 0 : it.preset);
        if (scene.entities.size() > before) {
            Entity& e = scene.entities.back();
            if (it.preset == 10) { e.spot = true; e.name = scene.uniqueName("SpotLight"); }
            if (it.preset == 11) { e.module = true; e.name = scene.uniqueName("Module"); }
            if (it.preset == 21) { e.frozen = false; applyMaterial(e, 2); e.color = {0.62f, 0.42f, 0.22f}; e.name = scene.uniqueName("Crate"); }
            if (it.preset == 22) { e.frozen = false; applyMaterial(e, 0); e.color = {0.9f, 0.9f, 0.92f}; e.name = scene.uniqueName("Ball"); }
        }
    }
}

// ================================================================ the view cube

namespace {
struct CubeFace { vec3 n, u, v; const char* name; };
// u = right and v = up on the face, as you read its name when looking at it
const CubeFace CUBE_FACES[6] = {
    {{0, 0, 1}, {1, 0, 0}, {0, 1, 0}, "Front"},
    {{0, 0, -1}, {-1, 0, 0}, {0, 1, 0}, "Back"},
    {{1, 0, 0}, {0, 0, -1}, {0, 1, 0}, "Right"},
    {{-1, 0, 0}, {0, 0, 1}, {0, 1, 0}, "Left"},
    {{0, 1, 0}, {1, 0, 0}, {0, 0, -1}, "Top"},
    {{0, -1, 0}, {1, 0, 0}, {0, 0, 1}, "Bottom"},
};
float wrapAngle(float a) {
    while (a > PI) a -= 2 * PI;
    while (a < -PI) a += 2 * PI;
    return a;
}
}  // namespace

void Editor::lookFromSide(int face) {
    // turn around the point in the middle of the view, at the same distance
    vec3 o, d;
    mouseRay(vx + vw * 0.5f, vy + vh * 0.5f, o, d);
    float dist = 0;
    int hit = scene.pick(o, d, false, &dist);
    camDist = hit >= 0 && dist > 0.5f && dist < 200 ? dist : 15.0f;
    camFocus = edCam.pos + edCam.forward() * camDist;
    camFromYaw = edCam.yaw;
    camFromPitch = edCam.pitch;
    const float side[4] = {0, PI, -PI / 2, PI / 2};
    if (face < 4) {
        camToYaw = side[face];
        camToPitch = 0;
    } else {
        camToYaw = std::round(edCam.yaw / (PI / 2)) * (PI / 2);   // keep facing the nearest side
        camToPitch = face == 4 ? -1.55f : 1.55f;
    }
    camAnim = true;
    camAnimT = 0;
    status(std::string("View: ") + CUBE_FACES[face].name);
}

void Editor::updateCamAnim(float dt) {
    if (!camAnim) return;
    camAnimT = std::fmin(1.0f, camAnimT + dt / 0.35f);
    float k = camAnimT * camAnimT * (3 - 2 * camAnimT);
    edCam.yaw = camFromYaw + wrapAngle(camToYaw - camFromYaw) * k;
    edCam.pitch = camFromPitch + (camToPitch - camFromPitch) * k;
    edCam.pos = camFocus - edCam.forward() * camDist;
    if (camAnimT >= 1) {
        edCam.yaw = wrapAngle(camToYaw);
        camAnim = false;
    }
}

void Editor::drawViewCube() {
    vcShown = !playing && !(showCode && code.isOpen()) && vw > 200 && vh > 160;
    if (!vcShown) return;
    float s = ui.s;
    vcR = 10.5f * s;
    vcX = vx + vw - vcR * 2.2f - 8 * s;
    vcY = vy + vcR * 2.2f + 16 * s;
    vec3 f = edCam.forward(), r = edCam.right(), u = cross(r, f);
    auto proj = [&](const vec3& p) { return vec3(vcX + dot(p, r) * vcR, vcY - dot(p, u) * vcR, 0); };
    float mx = ui.in->mouseX, my = ui.in->mouseY;

    // the axes from the back bottom corner, drawn first so the cube covers them
    vec3 origin = proj({-1, -1, -1});
    const vec3 axisCol[3] = {theme::axisX, theme::axisY, theme::axisZ};
    const char* axisName[3] = {"X", "Y", "Z"};
    for (int a = 0; a < 3; ++a) {
        vec3 end3{-1, -1, -1};
        (&end3.x)[a] += 3.0f;
        vec3 e = proj(end3);
        float dx = e.x - origin.x, dy = e.y - origin.y, len = std::sqrt(dx * dx + dy * dy);
        if (len > 1) {
            renderer.setTransform2D(dx / len, dy / len, -dy / len, dx / len, origin.x, origin.y);
            ui.rect(0, -0.5f * s, len, s, axisCol[a]);
            renderer.setTransform2D(1, 0, 0, 1, 0, 0);
        }
        ui.label(e.x + (dx >= 0 ? 2 * s : -ui.textW(axisName[a]) - 2 * s), e.y - ui.textH() * 0.5f, axisName[a], axisCol[a]);
    }

    // the sides that face the camera
    vcHover = -1;
    const float L = 100;   // a side in its own units
    for (int i = 0; i < 6; ++i) {
        const CubeFace& fc = CUBE_FACES[i];
        float facing = -dot(fc.n, f);
        if (facing <= 0.02f) continue;
        vec3 p0 = proj(fc.n - fc.u + fc.v);          // top left corner
        vec3 pu = proj(fc.n + fc.u + fc.v) - p0;     // along the top edge
        vec3 pv = proj(fc.n - fc.u - fc.v) - p0;     // down the left edge
        // is the mouse on this side?
        float det = pu.x * pv.y - pu.y * pv.x;
        if (std::fabs(det) > 1e-3f) {
            float qx = mx - p0.x, qy = my - p0.y;
            float a = (qx * pv.y - qy * pv.x) / det, b = (pu.x * qy - pu.y * qx) / det;
            if (a >= 0 && a <= 1 && b >= 0 && b <= 1) vcHover = i;
        }
        bool hov = vcHover == i;
        renderer.setTransform2D(pu.x / L, pu.y / L, pv.x / L, pv.y / L, p0.x, p0.y);
        vec3 base = hov ? theme::accent : vec3(0.80f, 0.84f, 0.90f) * (0.72f + 0.28f * facing);
        ui.rect(4, 4, L - 8, L - 8, base, 0.92f);
        ui.rect(0, 0, L, 4, base * 0.8f, 0.92f);
        ui.rect(0, L - 4, L, 4, base * 0.8f, 0.92f);
        ui.rect(0, 4, 4, L - 8, base * 0.8f, 0.92f);
        ui.rect(L - 4, 4, 4, L - 8, base * 0.8f, 0.92f);
        // the name, as big as fits
        float tw = Renderer::textWidth(fc.name, 1.0f);
        float ts = std::fmin((L - 18) / tw, 16.0f);
        if (facing > 0.5f || hov)   // a side seen at a steep angle is too thin to read
            renderer.text2D((L - tw * ts) * 0.5f, (L - 7 * ts) * 0.5f, ts, fc.name, hov ? theme::textOn(theme::accent) : vec3(0.18f, 0.2f, 0.26f));
        renderer.setTransform2D(1, 0, 0, 1, 0, 0);
    }
    ui.record("viewcube", vcX - vcR * 2, vcY - vcR * 2, vcR * 4, vcR * 4);
    if (vcHover >= 0) ui.record(std::string("viewcube:") + CUBE_FACES[vcHover].name, mx - 1, my - 1, 2, 2);
    if (vcHover >= 0 && ui.in->mousePressed[plat::MOUSE_LEFT] && !menu.open && !picker.open) lookFromSide(vcHover);
}

// ================================================================ vehicles

int Editor::vehicleNear() const {
    vec3 c = player.pos + vec3(0, 0.9f, 0);
    int best = 0;
    float bestD = 3.2f;
    for (const Entity& e : scene.entities) {
        if (!e.live || !e.vehicle) continue;
        // Only this vehicle's parts can affect its distance.
        std::vector<int> parts;
        scene.descendants(e.id, parts);
        for (int id : parts) {
            const Entity& p = *scene.find(id);
            if (!p.isGeometry() || !p.live) continue;
            AABB b = p.bounds();
            vec3 cl{clampf(c.x, b.min.x, b.max.x), clampf(c.y, b.min.y, b.max.y), clampf(c.z, b.min.z, b.max.z)};
            float d = length(c - cl);
            if (d < bestD) { bestD = d; best = e.id; }
        }
    }
    return best;
}

void Editor::enterVehicle(int id) {
    driving = id;
    chaseInit = false;
    chaseYaw = 0;
    chasePitch = 0.18f;
    if (const Entity* e = scene.find(id)) addOutput("Driving " + e->name + " (E = get out)", false);
    scripts.vehicleEvent(id, "Entered");
}

void Editor::exitVehicle() {
    int id = driving;
    driving = 0;
    physics::setVehicleInput(id, 0, 0.3f, 0, true);
    vec3 cp, cf, cu, cv;
    if (physics::vehicleFrame(id, cp, cf, cu, cv)) {
        // out on the left side, on the ground
        vec3 rightV = normalize(cross(cf, cu));
        vec3 spot = cp - rightV * 2.2f + vec3(0, 1.5f, 0);
        vec3 n;
        float t = physics::raycast(scene, spot, {0, -1, 0}, 10, &n);
        player.pos = t >= 0 ? spot - vec3(0, t - 0.02f, 0) : cp + vec3(0, 2, 0);
        player.vel = vec3();
        playCam.yaw = std::atan2(cf.x, -cf.z);
        playCam.pitch = 0;
    }
    if (scene.find(id)) scripts.vehicleEvent(id, "Exited");
}

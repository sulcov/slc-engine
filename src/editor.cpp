#include "editor.h"
#include <cstdio>
#include <cstring>
#include <fstream>

static const float DEG = PI / 180.0f;

// ================================================================ zaklad

bool Editor::init() {
    if (!renderer.init()) return false;
    meshes[(int)Shape::Cube]     = meshBox();
    meshes[(int)Shape::Sphere]   = meshSphere(32);
    meshes[(int)Shape::Cylinder] = meshCylinder(32);
    meshes[(int)Shape::Pyramid]  = meshPyramid();
    meshes[(int)Shape::Ramp]     = meshRamp();
    meshes[(int)Shape::Spawn]    = meshCylinder(20);
    edCam.pos = {9, 7, 14};
    edCam.yaw = -0.55f;
    edCam.pitch = -0.38f;
    return true;
}

void Editor::shutdown() {
    for (Mesh& m : meshes) meshFree(m);
    renderer.shutdown();
}

void Editor::loadOrDefault() {
    if (!scene.load(fileName + ".slc")) {
        scene.makeDefault();
        status("NOVA SCENA - ULOZ JI PRES ULOZIT NEBO CTRL+S");
        savedState = "";
    } else {
        status("NACTENO: " + fileName + ".slc");
        savedState = scene.serialize();
    }
    committed = scene.serialize();
    undoStack.clear();
    redoStack.clear();
    selectedId = -1;
}

bool Editor::saveScene() {
    if (fileName.empty()) fileName = "scena";
    bool ok = scene.save(fileName + ".slc");
    if (ok) savedState = scene.serialize();
    status(ok ? "ULOZENO: " + fileName + ".slc" : "CHYBA: NELZE ULOZIT " + fileName + ".slc");
    return ok;
}

bool Editor::loadScene() {
    Scene s;
    if (!s.load(fileName + ".slc")) {
        status("SOUBOR " + fileName + ".slc NEEXISTUJE");
        return false;
    }
    undoStack.push_back(scene.serialize());
    redoStack.clear();
    scene = s;
    committed = savedState = scene.serialize();
    selectedId = -1;
    status("NACTENO: " + fileName + ".slc");
    return true;
}

void Editor::status(const std::string& msg) {
    statusMsg = msg;
    statusTime = 4.0f;
}

void Editor::layout() {
    ui.s = winH >= 1300 ? 3.0f : 2.0f;
    float s = ui.s;
    topH = 16 * s;
    leftW = 118 * s;
    rightW = (winW >= 1500 ? 170 : 150) * s;
    statusH = 11 * s;
    if (playing) {
        vx = 0; vy = 0; vw = winW; vh = winH;
    } else {
        vx = (int)leftW;
        vy = (int)topH;
        vw = winW - (int)(leftW + rightW);
        vh = winH - (int)(topH + statusH);
    }
    if (vw < 1) vw = 1;
    if (vh < 1) vh = 1;
}

// ================================================================ snimek

void Editor::frame(const plat::Input& in, float dt, int w, int h) {
    winW = w > 0 ? w : 1;
    winH = h > 0 ? h : 1;
    layout();

    fpsTimer += dt;
    ++fpsFrames;
    if (fpsTimer >= 0.5f) { fps = (int)(fpsFrames / fpsTimer + 0.5f); fpsTimer = 0; fpsFrames = 0; }
    if (statusTime > 0) statusTime -= dt;

    if (playing) playUpdate(in, dt);
    else editorUpdate(in, dt);

    renderer.clear(winW, winH, theme::bgDark);
    Light light = makeLight(scene.env);
    if (playing) {
        light.flashlight = flashlight;
        drawScene(playCam, light, false);
        drawPlayHud(in);
    } else {
        drawScene(edCam, light, true);
        drawUI(in);
        updateHistory(in);
    }
}

// ================================================================ editor: vstup

void Editor::editorUpdate(const plat::Input& in, float dt) {
    bool mouseInView = inViewport(in.mouseX, in.mouseY);

    // letani kamerou: drz prave tlacitko + WASD (jako v Unity)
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

    // kolecko = priblizeni, prostredni tlacitko = posun kamery
    if (mouseInView && !ui.busy()) {
        if (in.wheel != 0) edCam.pos += edCam.forward() * in.wheel * 1.5f;
        if (in.mouseDown[plat::MOUSE_MIDDLE]) {
            vec3 up = cross(edCam.right(), edCam.forward());
            edCam.pos += (edCam.right() * -in.mouseDX + up * in.mouseDY) * 0.02f;
        }
    }

    handleShortcuts(in);

    // gizmo: najeti mysi
    Entity* sel = selected();
    gizmoHover = -1;
    if (sel && gizmoDrag < 0 && mouseInView && !ui.busy()) {
        float cx, cy;
        if (worldToScreen(sel->pos, cx, cy)) {
            float best = 9.0f * ui.s / 2.0f + 4.0f;
            for (int a = 0; a < 3; ++a) {
                float tx, ty;
                if (!worldToScreen(sel->pos + gizmoAxis(*sel, a) * gizmoSize(*sel), tx, ty)) continue;
                // vzdalenost mysi od usecky stred -> konec osy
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

    // levy klik: gizmo nebo vyber objektu
    if (in.mousePressed[plat::MOUSE_LEFT] && mouseInView && !ui.busy()) {
        if (sel && gizmoHover >= 0) {
            gizmoDrag = gizmoHover;
            dragMouseX = in.mouseX;
            dragMouseY = in.mouseY;
            dragStart = gizmo == GizmoMode::Move ? sel->pos : (gizmo == GizmoMode::Rotate ? sel->rot : sel->scale);
            float cx, cy, tx, ty;
            worldToScreen(sel->pos, cx, cy);
            worldToScreen(sel->pos + gizmoAxis(*sel, gizmoDrag) * gizmoSize(*sel), tx, ty);
            float dx = tx - cx, dy = ty - cy;
            float len = std::sqrt(dx * dx + dy * dy);
            dragDirX = dx / len;
            dragDirY = dy / len;
            dragPxPerUnit = len / gizmoSize(*sel);
        } else {
            vec3 o, d;
            mouseRay(in.mouseX, in.mouseY, o, d);
            int hit = scene.pick(o, d);
            selectedId = hit >= 0 ? scene.entities[hit].id : -1;
        }
    }

    // tahani gizmem
    if (gizmoDrag >= 0) {
        sel = selected();
        if (!sel || !in.mouseDown[plat::MOUSE_LEFT]) {
            gizmoDrag = -1;
        } else {
            float px = (in.mouseX - dragMouseX) * dragDirX + (in.mouseY - dragMouseY) * dragDirY;
            float units = px / dragPxPerUnit;
            int a = gizmoDrag;
            if (gizmo == GizmoMode::Move) {
                float v = (&dragStart.x)[a] + units;
                if (snap) v = std::round(v * 4.0f) / 4.0f;
                (&sel->pos.x)[a] = v;
            } else if (gizmo == GizmoMode::Rotate) {
                float v = (&dragStart.x)[a] + px * 0.6f;
                if (snap) v = std::round(v / 15.0f) * 15.0f;
                while (v > 180) v -= 360;
                while (v < -180) v += 360;
                (&sel->rot.x)[a] = v;
            } else {
                if (in.down[plat::KEY_SHIFT]) {
                    // stejnomerne meritko
                    float f = 1.0f + units / gizmoSize(*sel);
                    if (f < 0.05f) f = 0.05f;
                    vec3 v = dragStart * f;
                    if (snap) v = {std::round(v.x * 4) / 4, std::round(v.y * 4) / 4, std::round(v.z * 4) / 4};
                    sel->scale = {std::fmax(v.x, 0.05f), std::fmax(v.y, 0.05f), std::fmax(v.z, 0.05f)};
                } else {
                    float v = (&dragStart.x)[a] + units;
                    if (snap) v = std::round(v * 4.0f) / 4.0f;
                    (&sel->scale.x)[a] = std::fmax(v, 0.05f);
                }
            }
        }
    }
}

void Editor::handleShortcuts(const plat::Input& in) {
    if (ui.wantsKeyboard() || flying) return;
    bool ctrl = in.down[plat::KEY_CTRL];
    if (ctrl) {
        if (in.pressed[plat::KEY_Z]) undo();
        if (in.pressed[plat::KEY_Y]) redo();
        if (in.pressed[plat::KEY_S]) saveScene();
        if (in.pressed[plat::KEY_D]) duplicateSelected();
        return;
    }
    if (in.pressed[plat::KEY_W]) gizmo = GizmoMode::Move;
    if (in.pressed[plat::KEY_E]) gizmo = GizmoMode::Rotate;
    if (in.pressed[plat::KEY_R]) gizmo = GizmoMode::Scale;
    if (in.pressed[plat::KEY_DELETE]) deleteSelected();
    if (in.pressed[plat::KEY_F]) focusSelected();
    if (in.pressed[plat::KEY_ESC]) selectedId = -1;
    if (in.pressed[plat::KEY_F5]) startPlay();
}

// Historie: kdyz uzivatel dokonci zmenu (pusti mys, dopise text), ulozi se predchozi stav.
void Editor::updateHistory(const plat::Input& in) {
    if (in.mouseDown[plat::MOUSE_LEFT] || ui.busy() || gizmoDrag >= 0) return;
    std::string now = scene.serialize();
    if (now != committed) {
        undoStack.push_back(committed);
        if (undoStack.size() > 200) undoStack.erase(undoStack.begin());
        redoStack.clear();
        committed = now;
    }
}

void Editor::undo() {
    if (undoStack.empty()) { status("NENI CO VRATIT"); return; }
    redoStack.push_back(scene.serialize());
    scene.deserialize(undoStack.back());
    undoStack.pop_back();
    committed = scene.serialize();
    if (!scene.find(selectedId)) selectedId = -1;
    status("VRACENO ZPET (CTRL+Z)");
}

void Editor::redo() {
    if (redoStack.empty()) { status("NENI CO OPAKOVAT"); return; }
    undoStack.push_back(scene.serialize());
    scene.deserialize(redoStack.back());
    redoStack.pop_back();
    committed = scene.serialize();
    if (!scene.find(selectedId)) selectedId = -1;
    status("OPAKOVANO (CTRL+Y)");
}

// ================================================================ editor: akce

void Editor::addObject(Shape shape, int preset) {
    if (shape == Shape::Spawn) {
        if (const Entity* sp = scene.spawn()) {
            selectedId = sp->id;
            status("START HRACE UZ VE SCENE JE - VYBRAL JSEM HO");
            return;
        }
    }
    Entity& e = scene.add(shape);
    if (preset == 1) {        // krystal
        e.name = "Krystal";
        e.scale = {0.5f, 0.5f, 0.5f};
        e.color = {0.25f, 0.95f, 1.0f};
        e.glow = true;
        e.solid = false;
        e.behavior = Behavior::Collect;
    } else if (preset == 2) { // lava
        e.name = "Lava";
        e.scale = {3, 0.2f, 3};
        e.color = {1.0f, 0.35f, 0.08f};
        e.glow = true;
        e.behavior = Behavior::Lava;
    } else if (preset == 3) { // cil
        e.name = "Cil";
        e.scale = {2, 0.2f, 2};
        e.color = {1.0f, 0.82f, 0.2f};
        e.glow = true;
        e.behavior = Behavior::Goal;
    }
    if (preset) {
        // jedinecne jmeno i pro predvolby
        std::string base = e.name;
        for (int n = 1;; ++n) {
            std::string nm = base + " " + std::to_string(n);
            bool used = false;
            for (const Entity& o : scene.entities) if (&o != &e && o.name == nm) used = true;
            if (!used) { e.name = nm; break; }
        }
    }

    // umistime pred kameru: na povrch, na ktery kamera miri
    vec3 o, d;
    mouseRay(vx + vw * 0.5f, vy + vh * 0.5f, o, d);
    float dist = 0;
    int hit = scene.pick(o, d, &dist);
    vec3 p;
    if (hit >= 0 && dist < 60) p = o + d * dist;
    else if (d.y < -0.05f && -o.y / d.y < 60) p = o + d * (-o.y / d.y);
    else p = o + d * 8.0f;
    p.y += e.scale.y * 0.5f;
    if (snap) { p.x = std::round(p.x * 2) / 2; p.z = std::round(p.z * 2) / 2; p.y = std::round(p.y * 4) / 4; }
    e.pos = p;
    selectedId = e.id;
    status("PRIDANO: " + e.name);
}

void Editor::deleteSelected() {
    Entity* e = selected();
    if (!e) return;
    status("SMAZANO: " + e->name + "  (CTRL+Z VRATI)");
    scene.remove(selectedId);
    selectedId = -1;
}

void Editor::duplicateSelected() {
    Entity* e = selected();
    if (!e) return;
    if (e->shape == Shape::Spawn) { status("START HRACE MUZE BYT JEN JEDEN"); return; }
    Entity copy = *e;
    Entity& n = scene.addCopy(copy);
    n.pos.x += 1.0f;
    selectedId = n.id;
    status("DUPLIKOVANO: " + n.name);
}

void Editor::focusSelected() {
    Entity* e = selected();
    if (!e) return;
    float r = length(e->scale) * 0.5f + 1.0f;
    edCam.pos = e->pos - edCam.forward() * (r * 2.2f + 2.0f);
}

// ================================================================ prepocty souradnic

bool Editor::worldToScreen(const vec3& p, float& sx, float& sy) const {
    if (viewProj.transformW(p) <= 0.01f) return false;
    vec3 n = viewProj.transformPoint(p);
    sx = vx + (n.x * 0.5f + 0.5f) * vw;
    sy = vy + (1.0f - (n.y * 0.5f + 0.5f)) * vh;
    return true;
}

void Editor::mouseRay(float mx, float my, vec3& origin, vec3& dir) const {
    const Camera& cam = playing ? playCam : edCam;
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

vec3 Editor::gizmoAxis(const Entity& e, int axis) const {
    vec3 a = axis == 0 ? vec3(1, 0, 0) : (axis == 1 ? vec3(0, 1, 0) : vec3(0, 0, 1));
    if (gizmo == GizmoMode::Scale) {
        // meritko je v mistnich osach objektu
        mat4 r = mat4::rotateY(-e.rot.y * DEG) * mat4::rotateX(e.rot.x * DEG) * mat4::rotateZ(e.rot.z * DEG);
        a = normalize(r.transformDir(a));
    }
    return a;
}

float Editor::gizmoSize(const Entity& e) const {
    return length(e.pos - edCam.pos) * 0.16f;
}

// ================================================================ kresleni sceny

void Editor::drawScene(const Camera& cam, const Light& light, bool editorView) {
    renderer.begin3D(vx, vy, vw, vh, winH, cam, light);
    viewProj = renderer.viewProjection();
    renderer.drawSky();
    if (editorView) drawGrid();

    for (const Entity& e : scene.entities) {
        if (e.collected) continue;
        if (e.shape == Shape::Spawn && !editorView) continue;
        if (!e.visible && !editorView) continue;
        DrawParams p;
        p.tint = e.color;
        p.checker = e.checker;
        p.emissive = e.glow ? 0.85f : 0.0f;
        if (e.shape == Shape::Spawn) { p.alpha = 0.55f; p.emissive = 0.5f; }
        if (!e.visible) p.alpha = 0.25f;
        if (p.alpha < 1.0f) continue; // pruhledne az nakonec
        renderer.drawMesh(meshes[(int)e.shape], e.model(), p);
    }
    if (editorView) {
        for (const Entity& e : scene.entities) {
            if (e.shape != Shape::Spawn && e.visible) continue;
            DrawParams p;
            p.tint = e.color;
            p.alpha = e.shape == Shape::Spawn ? 0.55f : 0.25f;
            p.emissive = 0.5f;
            renderer.drawMesh(meshes[(int)e.shape], e.model(), p);
            if (e.shape == Shape::Spawn) {
                // sipka smeru pohledu hrace
                vec3 f{std::sin(e.rot.y * DEG), 0, -std::cos(e.rot.y * DEG)};
                vec3 a = e.pos + vec3(0, e.scale.y * 0.25f, 0);
                vec3 b = a + f * 1.2f;
                vec3 side{-f.z, 0, f.x};
                vec3 g{0.3f, 1.0f, 0.4f};
                renderer.drawLines({{a, g}, {b, g}, {b, g}, {b - f * 0.35f + side * 0.25f, g},
                                    {b, g}, {b - f * 0.35f - side * 0.25f, g}}, false);
            }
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

void Editor::drawSelection() {
    const Entity* e = scene.find(selectedId);
    if (!e) return;
    mat4 m = e->model();
    vec3 c[8];
    for (int i = 0; i < 8; ++i)
        c[i] = m.transformPoint({(i & 1) ? 0.5f : -0.5f, (i & 2) ? 0.5f : -0.5f, (i & 4) ? 0.5f : -0.5f});
    const int edges[12][2] = {{0,1},{2,3},{4,5},{6,7},{0,2},{1,3},{4,6},{5,7},{0,4},{1,5},{2,6},{3,7}};
    std::vector<LineVert> lines;
    vec3 col{1.0f, 0.62f, 0.15f};
    for (auto& ed : edges) { lines.push_back({c[ed[0]], col}); lines.push_back({c[ed[1]], col}); }
    renderer.drawLines(lines, false);
}

void Editor::drawGizmo() {
    const Entity* e = scene.find(selectedId);
    if (!e) return;
    float size = gizmoSize(*e);
    vec3 cols[3] = {theme::axisX, theme::axisY, theme::axisZ};
    renderer.setDepthTest(false);
    for (int a = 0; a < 3; ++a) {
        vec3 dir = gizmoAxis(*e, a);
        bool hl = (gizmoDrag == a) || (gizmoDrag < 0 && gizmoHover == a);
        vec3 col = hl ? vec3(1.0f, 0.92f, 0.3f) : cols[a];
        DrawParams p;
        p.tint = col;
        p.emissive = 1.0f;

        // natoceni: osa Y je zaklad, X a Z otocime
        mat4 rot = mat4::identity();
        if (gizmo == GizmoMode::Scale) {
            rot = mat4::rotateY(-e->rot.y * DEG) * mat4::rotateX(e->rot.x * DEG) * mat4::rotateZ(e->rot.z * DEG);
        }
        mat4 axisRot = a == 0 ? mat4::rotateZ(-PI / 2) : (a == 2 ? mat4::rotateX(PI / 2) : mat4::identity());
        float thick = size * 0.025f;
        vec3 mid = e->pos + dir * (size * 0.5f);
        renderer.drawMesh(meshes[(int)Shape::Cube],
                          mat4::translate(mid) * rot * axisRot * mat4::scale({thick, size, thick}), p);
        vec3 tip = e->pos + dir * size;
        float hs = size * 0.12f;
        if (gizmo == GizmoMode::Move)
            renderer.drawMesh(meshes[(int)Shape::Pyramid],
                              mat4::translate(tip) * rot * axisRot * mat4::scale({hs, hs * 1.6f, hs}), p);
        else if (gizmo == GizmoMode::Scale)
            renderer.drawMesh(meshes[(int)Shape::Cube], mat4::translate(tip) * rot * mat4::scale({hs, hs, hs}), p);
        else
            renderer.drawMesh(meshes[(int)Shape::Sphere], mat4::translate(tip) * mat4::scale({hs * 1.3f, hs * 1.3f, hs * 1.3f}), p);
    }
    if (gizmo == GizmoMode::Rotate) {
        // kruhy kolem os
        std::vector<LineVert> lines;
        for (int a = 0; a < 3; ++a) {
            vec3 col = (gizmoDrag == a || (gizmoDrag < 0 && gizmoHover == a)) ? vec3(1.0f, 0.92f, 0.3f) : cols[a];
            for (int i = 0; i < 48; ++i) {
                float t0 = i / 48.0f * 2 * PI, t1 = (i + 1) / 48.0f * 2 * PI;
                auto pt = [&](float t) {
                    float c = std::cos(t) * size * 0.7f, s = std::sin(t) * size * 0.7f;
                    if (a == 0) return e->pos + vec3(0, c, s);
                    if (a == 1) return e->pos + vec3(c, 0, s);
                    return e->pos + vec3(c, s, 0);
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
    renderer.drawMesh(meshes[(int)Shape::Cube], mat4::translate(e->pos) * mat4::scale({cs, cs, cs}), c);
    renderer.setDepthTest(true);
}

// ================================================================ UI editoru

void Editor::drawUI(const plat::Input& in) {
    ui.begin(renderer, in, winW, winH);
    drawTopBar();
    drawLeftPanel(in);
    drawInspector();
    drawStatusBar();

    // napoveda v rohu viewportu
    float s = ui.s;
    const char* modeName = gizmo == GizmoMode::Move ? "POSUN" : (gizmo == GizmoMode::Rotate ? "ROTACE" : "MERITKO");
    char buf[96];
    std::snprintf(buf, sizeof(buf), "NASTROJ: %s%s", modeName, snap ? "  |  PRICHYT ZAP" : "");
    ui.rect(vx + 6 * s, vy + 6 * s, ui.textW(buf) + 8 * s, 11 * s, theme::bgDark, 0.6f);
    ui.label(vx + 10 * s, vy + 8 * s, buf, theme::text);
    if (flying) {
        const char* f = "LETANI: WASD  Q/E DOLU/NAHORU  SHIFT RYCHLE  KOLECKO RYCHLOST";
        ui.rect(vx + 6 * s, vy + vh - 17 * s, ui.textW(f) + 8 * s, 11 * s, theme::bgDark, 0.6f);
        ui.label(vx + 10 * s, vy + vh - 15 * s, f, theme::text);
    }
    ui.end();
}

void Editor::drawTopBar() {
    float s = ui.s;
    ui.rect(0, 0, (float)winW, topH, theme::bgDark);
    ui.rect(0, topH - s * 0.5f, (float)winW, s * 0.5f, theme::header);
    float y = 2 * s, h = topH - 4 * s;
    float x = 6 * s;
    ui.label(x, (topH - ui.textH()) * 0.5f, "SLC", theme::accent);
    x += ui.textW("SLC") + 3 * s;
    ui.label(x, (topH - ui.textH()) * 0.5f, "ENGINE", theme::text);
    x += ui.textW("ENGINE") + 10 * s;

    auto btn = [&](const char* id, const char* t, bool hl = false, const vec3* c = nullptr) {
        float w = ui.textW(t) + 10 * s;
        bool r = ui.button(id, x, y, w, h, t, hl, c);
        x += w + 2 * s;
        return r;
    };
    if (btn("new", "NOVA")) {
        scene.makeDefault();
        selectedId = -1;
        status("NOVA SCENA (CTRL+Z VRATI)");
    }
    if (btn("save", "ULOZIT")) saveScene();
    if (btn("load", "NACIST")) loadScene();
    ui.label(x + 2 * s, (topH - ui.textH()) * 0.5f, "SOUBOR:", theme::dim);
    x += ui.textW("SOUBOR:") + 6 * s;
    ui.textField("file", x, y, 64 * s, h, fileName);
    x += 64 * s + 2 * s;
    ui.label(x, (topH - ui.textH()) * 0.5f, ".SLC", theme::dim);
    x += ui.textW(".SLC") + 10 * s;

    bool wide = winW >= 1700 * s / 2;  // na mensich obrazovkach kratsi popisky
    if (btn("gm", wide ? "POSUN W" : "POSUN", gizmo == GizmoMode::Move)) gizmo = GizmoMode::Move;
    if (btn("gr", wide ? "ROTACE E" : "ROTACE", gizmo == GizmoMode::Rotate)) gizmo = GizmoMode::Rotate;
    if (btn("gs", wide ? "MERITKO R" : "MERITKO", gizmo == GizmoMode::Scale)) gizmo = GizmoMode::Scale;
    x += 4 * s;
    if (btn("snap", "PRICHYT", snap)) snap = !snap;
    x += 4 * s;
    if (btn("undo", wide ? "<- ZPET" : "<-")) undo();
    if (btn("redo", wide ? "DOPREDU ->" : "->")) redo();

    // tlacitko hrat uprostred vpravo
    const char* pt = wide ? "> HRAT  F5" : "> HRAT";
    float pw = ui.textW(pt) + 16 * s;
    float px = winW - rightW + (rightW - pw) * 0.5f;
    if (px < x) px = x;
    if (ui.button("play", px, y, pw, h, pt, false, &theme::play)) startPlay();
}

void Editor::drawLeftPanel(const plat::Input& in) {
    float s = ui.s;
    float x0 = 0, y0 = topH, w = leftW, h = winH - topH - statusH;
    ui.rect(x0, y0, w, h, theme::bg);
    ui.rect(x0 + w - s * 0.5f, y0, s * 0.5f, h, theme::bgDark);
    float p = ui.pad();
    float y = y0 + p;

    ui.label(x0 + p, y, "PRIDAT OBJEKT", theme::dim);
    y += ui.textH() + p;
    struct B { const char* t; Shape sh; int preset; };
    const B buttons[] = {
        {"KRYCHLE", Shape::Cube, 0}, {"KOULE", Shape::Sphere, 0}, {"VALEC", Shape::Cylinder, 0},
        {"JEHLAN", Shape::Pyramid, 0}, {"RAMPA", Shape::Ramp, 0}, {"START", Shape::Spawn, 0},
        {"KRYSTAL", Shape::Pyramid, 1}, {"LAVA", Shape::Cube, 2}, {"CIL", Shape::Cylinder, 3},
    };
    float bw = (w - 3 * p) / 2, bh = ui.rowH();
    for (int i = 0; i < 9; ++i) {
        float bx = x0 + p + (i % 2) * (bw + p);
        float by = y + (i / 2) * (bh + s * 2);
        char id[16];
        std::snprintf(id, sizeof(id), "add%d", i);
        if (ui.button(id, bx, by, bw, bh, buttons[i].t)) addObject(buttons[i].sh, buttons[i].preset);
    }
    y += 5 * (bh + s * 2) + p;

    // hierarchie
    char hdr[48];
    std::snprintf(hdr, sizeof(hdr), "SCENA (%d)", (int)scene.entities.size());
    ui.rect(x0, y, w, ui.rowH(), theme::header);
    ui.label(x0 + p, y + (ui.rowH() - ui.textH()) * 0.5f, hdr, theme::text);
    y += ui.rowH() + s;

    float listY = y, listH = y0 + h - y - p;
    float rowH = 11 * s;
    float total = scene.entities.size() * rowH;
    if (ui.mouseIn(x0, listY, w, listH) && in.wheel != 0) hierarchyScroll -= in.wheel * rowH * 3;
    hierarchyScroll = clampf(hierarchyScroll, 0, std::fmax(0.0f, total - listH));

    ui.setClip(x0, listY, w - s, listH);
    for (size_t i = 0; i < scene.entities.size(); ++i) {
        const Entity& e = scene.entities[i];
        float ry = listY + i * rowH - hierarchyScroll;
        if (ry + rowH < listY || ry > listY + listH) continue;
        unsigned saved = ui.idState();
        ui.pushId(e.id);
        std::string label = e.name;
        if (!e.visible) label += " (SKRYTY)";
        if (ui.selectable("row", x0 + s, ry, w - 3 * s, rowH, label.c_str(), e.id == selectedId)) selectedId = e.id;
        ui.popId(saved);
        // barevny ctverecek tvaru
        ui.rect(x0 + w - 9 * s, ry + 3 * s, 4 * s, rowH - 6 * s, e.color);
    }
    ui.clearClip();
    if (total > listH) {
        float bh2 = listH * listH / total;
        float by = listY + (listH - bh2) * (hierarchyScroll / (total - listH));
        ui.rect(x0 + w - 2.5f * s, by, 1.5f * s, bh2, theme::hover);
    }
}

void Editor::drawInspector() {
    float s = ui.s;
    float x0 = winW - rightW, y0 = topH, w = rightW, h = winH - topH - statusH;
    ui.rect(x0, y0, w, h, theme::bg);
    ui.rect(x0, y0, s * 0.5f, h, theme::bgDark);
    float p = ui.pad();
    float x = x0 + p, y = y0 + p;
    float iw = w - 2 * p;
    float rh = ui.rowH();
    float labelW = 44 * s;

    Entity* e = selected();
    if (!e) {
        ui.rect(x0, y0, w, rh, theme::header);
        ui.label(x, y0 + (rh - ui.textH()) * 0.5f, "NASTAVENI SCENY", theme::text);
        y = y0 + rh + p;
        ui.label(x, y + (rh - ui.textH()) * 0.5f, "PROSTREDI", theme::dim);
        float bx = x + labelW + 12 * s, bw = iw - labelW - 12 * s;
        if (ui.button("env<", bx, y, rh, rh, "<")) scene.env.preset = (scene.env.preset + ENV_COUNT - 1) % ENV_COUNT;
        ui.labelCentered(bx + rh, y, bw - 2 * rh, rh, environmentName(scene.env.preset));
        if (ui.button("env>", bx + bw - rh, y, rh, rh, ">")) scene.env.preset = (scene.env.preset + 1) % ENV_COUNT;
        y += rh + p;
        ui.label(x, y + (rh - ui.textH()) * 0.5f, "MLHA", theme::dim);
        if (ui.dragFloat("fog", bx, y, bw, rh, scene.env.fog, 0.01f, 2)) scene.env.fog = clampf(scene.env.fog, 0, 5);
        y += rh + 3 * p;

        const char* help[] = {
            "OVLADANI EDITORU",
            "",
            "PRAVE TLACITKO + WASD",
            "  = LETANI KAMEROU",
            "Q / E = DOLU / NAHORU",
            "KOLECKO = PRIBLIZIT",
            "PROSTREDNI TL. = POSUN",
            "",
            "KLIK = VYBRAT OBJEKT",
            "TAHNI ZA SIPKY = UPRAVA",
            "W / E / R = POSUN/ROTACE/",
            "  MERITKO",
            "SHIFT PRI MERITKU",
            "  = VSECHNY OSY",
            "",
            "DELETE = SMAZAT",
            "CTRL+D = DUPLIKOVAT",
            "CTRL+Z / Y = ZPET/DOPREDU",
            "CTRL+S = ULOZIT",
            "F = NAJET NA OBJEKT",
            "F5 = HRAT, ESC = STOP",
        };
        for (const char* l : help) {
            ui.label(x, y, l, l == help[0] ? theme::accent : theme::dim);
            y += ui.textH() + 3 * s;
        }
        return;
    }

    unsigned saved = ui.idState();
    ui.pushId(e->id);

    ui.rect(x0, y0, w, rh, theme::header);
    ui.label(x, y0 + (rh - ui.textH()) * 0.5f, "VLASTNOSTI OBJEKTU", theme::text);
    y = y0 + rh + p;

    auto rowLabel = [&](const char* t) { ui.label(x, y + (rh - ui.textH()) * 0.5f, t, theme::dim); };
    float fx = x + labelW, fw = iw - labelW;

    rowLabel("NAZEV");
    ui.textField("name", fx, y, fw, rh, e->name);
    y += rh + p;

    rowLabel("TVAR");
    if (e->shape == Shape::Spawn) {
        ui.labelCentered(fx, y, fw, rh, shapeName(e->shape), theme::play);
    } else {
        int sh = (int)e->shape;
        int n = (int)Shape::Spawn; // spawn nejde vybrat prepinacem
        if (ui.button("sh<", fx, y, rh, rh, "<")) e->shape = (Shape)((sh + n - 1) % n);
        ui.labelCentered(fx + rh, y, fw - 2 * rh, rh, shapeName(e->shape));
        if (ui.button("sh>", fx + fw - rh, y, rh, rh, ">")) e->shape = (Shape)((sh + 1) % n);
    }
    y += rh + 2 * p;

    const vec3 axisCol[3] = {theme::axisX, theme::axisY, theme::axisZ};
    auto vecRow = [&](const char* label, const char* id, vec3& v, float speed, int dec, float minV) {
        rowLabel(label);
        float cw = (fw - 2 * s) / 3;
        for (int a = 0; a < 3; ++a) {
            char fid[24];
            std::snprintf(fid, sizeof(fid), "%s%d", id, a);
            float& f = (&v.x)[a];
            if (ui.dragFloat(fid, fx + a * (cw + s), y, cw, rh, f, speed, dec, &axisCol[a]) && f < minV) f = minV;
        }
        y += rh + p;
    };
    vecRow("POZICE", "pos", e->pos, 0.02f, 2, -1e9f);
    vecRow("ROTACE", "rot", e->rot, 0.5f, 0, -1e9f);
    vecRow("MERITKO", "scl", e->scale, 0.02f, 2, 0.01f);
    y += p;

    // barva
    rowLabel("BARVA");
    ui.rect(fx, y, fw, rh, e->color);
    ui.outline(fx, y, fw, rh, theme::bgDark, s * 0.5f);
    y += rh + p;
    const char* ch[3] = {"R", "G", "B"};
    for (int c = 0; c < 3; ++c) {
        ui.label(x + 2 * s, y + (rh - ui.textH()) * 0.5f, ch[c], axisCol[c]);
        char sid[8];
        std::snprintf(sid, sizeof(sid), "col%d", c);
        ui.slider(sid, fx, y, fw, rh * 0.8f, (&e->color.x)[c], 0, 1, axisCol[c]);
        y += rh * 0.8f + s * 1.5f;
    }
    // rychla paleta
    static const vec3 palette[10] = {
        {0.92f, 0.92f, 0.92f}, {0.20f, 0.20f, 0.22f}, {0.85f, 0.25f, 0.22f}, {0.95f, 0.55f, 0.15f},
        {0.97f, 0.85f, 0.25f}, {0.35f, 0.75f, 0.30f}, {0.25f, 0.55f, 0.95f}, {0.60f, 0.35f, 0.85f},
        {0.70f, 0.50f, 0.32f}, {0.55f, 0.58f, 0.62f}};
    float sw = (fw - 9 * s) / 10;
    for (int i = 0; i < 10; ++i) {
        float sx = fx + i * (sw + s);
        char pid[8];
        std::snprintf(pid, sizeof(pid), "pal%d", i);
        if (ui.button(pid, sx, y, sw, sw, "", false, &palette[i])) e->color = palette[i];
    }
    y += sw + 2 * p;

    // prepinace
    float half = iw / 2;
    ui.checkbox("solid", x, y, half, "PEVNY", e->solid);
    ui.checkbox("vis", x + half, y, half, "VIDITELNY", e->visible);
    y += rh + s;
    bool chk = e->checker > 0;
    ui.checkbox("glow", x, y, half, "SVITI", e->glow);
    if (ui.checkbox("chk", x + half, y, half, "SACHOVNICE", chk)) e->checker = chk ? 1.0f : 0.0f;
    y += rh + 2 * p;

    // chovani
    rowLabel("CHOVANI");
    {
        int b = (int)e->behavior, n = (int)Behavior::Count;
        if (ui.button("bh<", fx, y, rh, rh, "<")) e->behavior = (Behavior)((b + n - 1) % n);
        ui.labelCentered(fx + rh, y, fw - 2 * rh, rh, behaviorName(e->behavior));
        if (ui.button("bh>", fx + fw - rh, y, rh, rh, ">")) e->behavior = (Behavior)((b + 1) % n);
    }
    y += rh + s;
    const char* desc = "";
    switch (e->behavior) {
        case Behavior::None:    desc = "OBJEKT STOJI NA MISTE"; break;
        case Behavior::Rotate:  desc = "TOCI SE DOKOLA"; break;
        case Behavior::Bob:     desc = "HOUPE SE NAHORU A DOLU"; break;
        case Behavior::Collect: desc = "HRAC HO MUZE SEBRAT"; break;
        case Behavior::Lava:    desc = "DOTYK = HRAC ZACINA ZNOVU"; break;
        case Behavior::Goal:    desc = "DOTYK = VYHRA"; break;
        default: break;
    }
    if (e->shape == Shape::Spawn) desc = "TADY HRAC ZACINA. ROTACE Y = SMER";
    ui.label(x, y + s, desc, theme::dim);
    y += rh + 2 * p;

    float bw = (iw - p) / 2;
    if (ui.button("dup", x, y, bw, rh, "DUPLIKOVAT")) duplicateSelected();
    if (ui.button("del", x + bw + p, y, bw, rh, "SMAZAT", false, &theme::danger)) {
        ui.popId(saved);
        deleteSelected();
        return;
    }
    ui.popId(saved);
}

void Editor::drawStatusBar() {
    float s = ui.s;
    float y = winH - statusH;
    ui.rect(0, y, (float)winW, statusH, theme::bgDark);
    float ty = y + (statusH - ui.textH()) * 0.5f;
    if (statusTime > 0) {
        float a = clampf(statusTime, 0, 1);
        ui.label(6 * s, ty, statusMsg.c_str(), theme::text * a + theme::bgDark * (1 - a));
    }
    char buf[96];
    bool dirty = scene.serialize() != savedState;
    std::snprintf(buf, sizeof(buf), "%s%s.SLC  |  OBJEKTU: %d  |  %d FPS", dirty ? "* " : "", fileName.c_str(),
                  (int)scene.entities.size(), fps);
    ui.label(winW - ui.textW(buf) - 6 * s, ty, buf, theme::dim);
}

// ================================================================ hrani

void Editor::startPlay() {
    if (playing) return;
    playBackup = scene;
    playing = true;
    gemsTotal = gemsTaken = 0;
    won = false;
    playMsg.clear();
    msgTime = 0;
    for (Entity& e : scene.entities) {
        e.basePos = e.pos;
        e.baseRotY = e.rot.y;
        e.time = 0;
        e.collected = false;
        if (e.behavior == Behavior::Collect) ++gemsTotal;
    }
    flashlight = scene.env.preset == 2;
    respawn();
    plat::setMouseLocked(true);
    gizmoDrag = -1;
    flying = false;
}

void Editor::stopPlay() {
    if (!playing) return;
    playing = false;
    scene = playBackup;  // vse se vrati do stavu pred hranim
    plat::setMouseLocked(false);
    if (standalone) plat::requestQuit();
}

void Editor::respawn() {
    player = Player();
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
    if (in.pressed[plat::KEY_ESC]) { stopPlay(); return; }
    if (!plat::mouseLocked() && in.mousePressed[plat::MOUSE_LEFT]) plat::setMouseLocked(true);
    bool active = plat::mouseLocked();

    PlayerInput pi;
    if (active) {
        playCam.yaw += in.mouseDX * 0.0022f;
        playCam.pitch = clampf(playCam.pitch - in.mouseDY * 0.0022f, -1.5f, 1.5f);
        pi.forward = (in.down[plat::KEY_W] ? 1.f : 0.f) - (in.down[plat::KEY_S] ? 1.f : 0.f);
        pi.right   = (in.down[plat::KEY_D] ? 1.f : 0.f) - (in.down[plat::KEY_A] ? 1.f : 0.f);
        pi.jump    = in.down[plat::KEY_SPACE];
        pi.sprint  = in.down[plat::KEY_SHIFT];
        pi.crouch  = in.down[plat::KEY_CTRL] || in.down[plat::KEY_C];
        if (in.pressed[plat::KEY_F]) flashlight = !flashlight;
        if (in.pressed[plat::KEY_R]) { respawn(); for (Entity& e : scene.entities) e.collected = false; gemsTaken = 0; won = false; }
    }

    // chovani objektu
    for (Entity& e : scene.entities) {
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
        player.update(scene, pi, playCam.yaw, step);
        left -= step;
    }
    float targetEye = pi.crouch ? 1.0f : 1.62f;
    player.eyeHeight = lerpf(player.eyeHeight, targetEye, clampf(dt * 12.0f, 0, 1));
    playCam.pos = player.eye();

    // interakce s objekty
    AABB pb = player.boxAt(player.pos);
    AABB grow{pb.min - vec3(0.08f, 0.08f, 0.08f), pb.max + vec3(0.08f, 0.08f, 0.08f)};
    vec3 center = player.pos + vec3(0, 0.9f, 0);
    for (Entity& e : scene.entities) {
        if (e.collected) continue;
        if (e.behavior == Behavior::Collect) {
            float r = std::fmax(e.scale.x, std::fmax(e.scale.y, e.scale.z)) * 0.5f;
            if (length(e.pos - center) < 0.95f + r) {
                e.collected = true;
                ++gemsTaken;
                if (gemsTaken == gemsTotal) { playMsg = "VSECHNO SEBRANO!"; msgTime = 3; }
            }
        } else if (e.behavior == Behavior::Lava && e.bounds().overlaps(grow)) {
            respawn();
            playMsg = "AU! ZKUS TO ZNOVU";
            msgTime = 2;
        } else if (e.behavior == Behavior::Goal && !won && e.bounds().overlaps(grow)) {
            won = true;
            playMsg = "VYHRAL JSI!";
            msgTime = 1e9f;
        }
    }
    if (player.pos.y < -40.0f) {
        respawn();
        playMsg = "SPADL JSI Z MAPY";
        msgTime = 2;
    }
    if (msgTime > 0) msgTime -= dt;
}

void Editor::drawPlayHud(const plat::Input& in) {
    (void)in;
    ui.begin(renderer, in, winW, winH);
    float s = ui.s;
    float cx = winW * 0.5f, cy = winH * 0.5f;
    if (plat::mouseLocked()) {
        ui.rect(cx - 9, cy - 1, 18, 2, {1, 1, 1}, 0.85f);
        ui.rect(cx - 1, cy - 9, 2, 18, {1, 1, 1}, 0.85f);
    } else {
        ui.rect(0, 0, (float)winW, (float)winH, {0, 0, 0}, 0.45f);
        const char* t = "KLIKNI PRO POKRACOVANI";
        ui.label((winW - ui.textW(t) * 1.5f) * 0.5f, cy - 10 * s, t, {1, 1, 1}, s * 1.5f);
    }
    char buf[64];
    if (gemsTotal > 0) {
        std::snprintf(buf, sizeof(buf), "KRYSTALY %d/%d", gemsTaken, gemsTotal);
        ui.rect(8 * s, 8 * s, ui.textW(buf) + 10 * s, 13 * s, {0, 0, 0}, 0.45f);
        ui.label(13 * s, 11 * s, buf, {0.6f, 1.0f, 1.0f});
    }
    if (!standalone) {
        const char* t = "ESC = ZPET DO EDITORU   F = BATERKA   R = RESTART";
        ui.label((winW - ui.textW(t)) * 0.5f, winH - 14 * s, t, {1, 1, 1});
    } else {
        const char* t = "ESC = KONEC   F = BATERKA   R = RESTART";
        ui.label((winW - ui.textW(t)) * 0.5f, winH - 14 * s, t, {1, 1, 1});
    }
    if (msgTime > 0 && !playMsg.empty()) {
        float big = s * 3;
        float a = clampf(msgTime, 0, 1);
        vec3 col = won ? vec3(1.0f, 0.85f, 0.25f) : vec3(1, 1, 1);
        ui.label((winW - Renderer::textWidth(playMsg.c_str(), big)) * 0.5f, winH * 0.25f, playMsg.c_str(), col * a, big);
    }
    ui.end();
}

bool Editor::gizmoScreen(int axis, float& cx, float& cy, float& tx, float& ty) {
    Entity* e = selected();
    if (!e) return false;
    return worldToScreen(e->pos, cx, cy) &&
           worldToScreen(e->pos + gizmoAxis(*e, axis) * gizmoSize(*e) * 0.85f, tx, ty);
}

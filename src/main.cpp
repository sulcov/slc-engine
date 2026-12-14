// SLC Engine - entry point
//   SLCEngine.exe                         -> launcher (projects and updates), then the editor
//   SLCEngine.exe --project "C:\My Game"  -> opens that project in the editor right away
//   SLCEngine.exe --play map.slc          -> game only, no editor
#include "theme.h"
#include "net.h"
#include <cctype>
#include "platform.h"
#include "gl.h"
#include "editor.h"
#include "launcher.h"
#include "updater.h"
#include "audio.h"
#include "mcp.h"
#include "json.h"
#include <fstream>
#include <sstream>
#include "gui.h"
#include "physics.h"
#include "profiler.h"
#include "vfx.h"
#include "datasave.h"
#include "mcpstatus.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <thread>
#include <filesystem>
#include <functional>
#include "version.h"
#include "gamebuild.h"
#include "assets.h"
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <string>
#include <vector>

static bool savePPM(const std::string& path, int w, int h) {
    std::vector<unsigned char> px((size_t)w * h * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, px.data());
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    std::fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (int y = h - 1; y >= 0; --y) std::fwrite(&px[(size_t)y * w * 3], 1, (size_t)w * 3, f);
    std::fclose(f);
    return true;
}

// ---------------------------------------------------------------- the app: launcher or editor

struct App {
    Editor& editor;
    Updater updater;
    project::Library library;
    Launcher launcher;
    bool inEditor = false;
    bool quit = false;

    explicit App(Editor& e) : editor(e) {}

    void init(bool checkUpdates) {
        if (const char* cfg = std::getenv("SLC_CONFIG_DIR")) library.configDir = cfg;
        library.load();
        launcher.init(&editor.gfx(), &updater, &library);
        if (checkUpdates && library.autoCheckUpdates) updater.check();
    }

    // An old (0.5) setup: scene.slc next to the exe. It becomes the first project.
    void adoptOldScenes() {
        if (!library.folders.empty()) return;
        std::error_code ec;
        std::string dir = plat::exeDir();
        bool found = false;
        for (auto it = std::filesystem::directory_iterator(std::filesystem::u8path(dir), ec);
             !ec && it != std::filesystem::directory_iterator(); it.increment(ec))
            if (it->path().extension() == ".slc" && it->path().stem() != "test_scene") found = true;
        if (!found) return;
        ProjectInfo p;
        if (project::adopt(dir, p)) {
            library.add(p.folder);
            library.save();
            launcher.refresh();
        }
    }

    bool open(const ProjectInfo& p) {
        if (!editor.openProject(p)) {
            launcher.notify("CAN'T OPEN " + p.folder);
            return false;
        }
        library.add(p.folder);
        library.save();
        inEditor = true;
        return true;
    }

    void step(const plat::Input& in, float dt, int w, int h) {
        if (!inEditor) {
            if (launcher.frame(in, dt, w, h) == Launcher::Action::OpenProject) open(launcher.chosen);
            if (launcher.quitAfterUpdate) quit = true;
        } else {
            editor.frame(in, dt, w, h);
            Editor::Exit e = editor.takeExit();
            if (e == Editor::Exit::Home) {
                inEditor = false;
                launcher.refresh();
                plat::setMouseLocked(false);
            } else if (e == Editor::Exit::Quit) {
                quit = true;
            }
        }
    }

    // the window's X button / Alt+F4
    void closeRequested() {
        if (inEditor) editor.requestExit(Editor::Exit::Quit);
        else quit = true;
    }

    std::string title() const {
        std::string t = "SLC Engine " SLC_VERSION;
        if (inEditor) {
            if (editor.hasProject) t += " - " + editor.project.name;
            t += " - " + editor.fileName + ".slc";
            if (editor.dirty()) t += " *";
            if (editor.playing) t += editor.isRewinding() ? "  [REWIND]" : "  [TESTING]";
        }
        return t;
    }
};

// ---------------------------------------------------------------- automatic test (--test folder)
// Simulates mouse and keyboard, clicks buttons and takes screenshots.
struct Tester {
    Editor& ed;
    std::string dir;
    int w, h;
    plat::Input in{};
    float mx = 0, my = 0;
    int fails = 0;
    std::function<void(const plat::Input&)> draw;  // empty = the editor
    void render() {
        if (draw) draw(in);
        else ed.frame(in, 1.0f / 60.0f, w, h);
    }

    void frame(int n = 1) {
        for (int i = 0; i < n; ++i) {
            plat::Input dummy;
            plat::pollEvents(dummy);
            in.mouseX = mx;
            in.mouseY = my;
            render();
            plat::swapBuffers();
            // one-shot events last a single frame
            std::memset(in.pressed, 0, sizeof(in.pressed));
            std::memset(in.repeat, 0, sizeof(in.repeat));
            std::memset(in.mousePressed, 0, sizeof(in.mousePressed));
            std::memset(in.mouseReleased, 0, sizeof(in.mouseReleased));
            in.text.clear();
            in.wheel = 0;
            in.mouseDX = in.mouseDY = 0;
        }
    }
    void move(float x, float y) { in.mouseDX += x - mx; in.mouseDY += y - my; mx = x; my = y; frame(); }
    void click(float x, float y) {
        move(x, y);
        in.mouseDown[0] = true; in.mousePressed[0] = true; frame();
        in.mouseDown[0] = false; in.mouseReleased[0] = true; frame();
    }
    void drag(float x0, float y0, float x1, float y1, int steps = 12) {
        move(x0, y0);
        in.mouseDown[0] = true; in.mousePressed[0] = true; frame();
        for (int i = 1; i <= steps; ++i) move(x0 + (x1 - x0) * i / steps, y0 + (y1 - y0) * i / steps);
        in.mouseDown[0] = false; in.mouseReleased[0] = true; frame();
    }
    void key(plat::Key k, bool ctrl = false) {
        if (ctrl) in.down[plat::KEY_CTRL] = true;
        in.down[k] = true; in.pressed[k] = true; in.repeat[k] = true; frame();
        in.down[k] = false;
        in.down[plat::KEY_CTRL] = false;
        frame();
    }
    void type(const char* t) { in.text = t; frame(); }
    void shot(const char* name) {
        frame();
        std::string p = dir + "/" + name + ".ppm";
        // the last frame is already in the front buffer; render again and read it
        plat::Input dummy;
        plat::pollEvents(dummy);
        in.mouseX = mx; in.mouseY = my;
        render();
        glFinish();
        savePPM(p, w, h);
        plat::swapBuffers();
        std::printf("  screenshot %s\n", p.c_str());
    }
    void check(bool ok, const char* what) {
        std::printf("  [%s] %s\n", ok ? " OK " : "FAIL", what);
        if (!ok) ++fails;
    }
};

// a short beep (16-bit mono WAV) to test sounds
static void writeTestWav(const std::string& path, float seconds, float hz) {
    const int rate = 22050;
    int n = (int)(seconds * rate);
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return;
    auto u32 = [&](unsigned v) { std::fwrite(&v, 4, 1, f); };
    auto u16 = [&](unsigned short v) { std::fwrite(&v, 2, 1, f); };
    std::fwrite("RIFF", 1, 4, f); u32(36 + n * 2); std::fwrite("WAVE", 1, 4, f);
    std::fwrite("fmt ", 1, 4, f); u32(16); u16(1); u16(1); u32(rate); u32(rate * 2); u16(2); u16(16);
    std::fwrite("data", 1, 4, f); u32(n * 2);
    for (int i = 0; i < n; ++i) {
        float env = std::fmin(1.0f, std::fmin(i / 200.0f, (n - i) / 200.0f));
        short v = (short)(std::sin(i * hz * 6.2831853f / rate) * 12000 * env);
        u16((unsigned short)v);
    }
    std::fclose(f);
}

// writes a small textured model (a crate) and an image, to test importing
static void writeTestAssets(const std::string& dir) {
    // 64x64 TGA checker texture
    {
        FILE* f = std::fopen((dir + "/crate.tga").c_str(), "wb");
        unsigned char hdr[18] = {0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 64, 0, 64, 0, 24, 0};
        std::fwrite(hdr, 1, 18, f);
        for (int y = 0; y < 64; ++y)
            for (int x = 0; x < 64; ++x) {
                bool edge = x < 4 || y < 4 || x > 59 || y > 59 || std::abs(x - y) < 3;
                unsigned char c[3] = {(unsigned char)(edge ? 30 : 60), (unsigned char)(edge ? 70 : 120), (unsigned char)(edge ? 110 : 190)};
                std::fwrite(c, 1, 3, f);
            }
        std::fclose(f);
    }
    {
        FILE* f = std::fopen((dir + "/crate.mtl").c_str(), "wb");
        std::fprintf(f, "newmtl wood\nKd 1 1 1\nmap_Kd crate.tga\n");
        std::fclose(f);
    }
    {
        // a box 2 x 1 x 1 with UVs on every face, plus a roof made of a quad
        FILE* f = std::fopen((dir + "/crate.obj").c_str(), "wb");
        std::fprintf(f, "mtllib crate.mtl\no crate\n");
        const float v[8][3] = {{-1,0,-0.5f},{1,0,-0.5f},{1,1,-0.5f},{-1,1,-0.5f},{-1,0,0.5f},{1,0,0.5f},{1,1,0.5f},{-1,1,0.5f}};
        for (auto& p : v) std::fprintf(f, "v %g %g %g\n", p[0], p[1], p[2]);
        std::fprintf(f, "vt 0 0\nvt 1 0\nvt 1 1\nvt 0 1\n");
        std::fprintf(f, "usemtl wood\n");
        const int faces[6][4] = {{5,6,7,8},{2,1,4,3},{6,2,3,7},{1,5,8,4},{8,7,3,4},{1,2,6,5}};
        for (auto& q : faces) std::fprintf(f, "f %d/1 %d/2 %d/3 %d/4\n", q[0], q[1], q[2], q[3]);
        std::fclose(f);
    }
}

static int runTest(Editor& ed, App& app, const std::string& dir, int w, int h) {
    std::setvbuf(stdout, nullptr, _IOLBF, 1024);
    Tester t{ed, dir, w, h, {}, 0, 0, 0, nullptr};
    {
        Scene sc;
        int group = sc.add(Kind::Model).id;
        int leaf = sc.add(Kind::Part, Shape::Cube, group).id;
        t.check(sc.children(group) == std::vector<int>{leaf}, "index includes new child");
        sc.setParent(leaf, GAMESTORAGE);
        t.check(sc.children(group).empty() && !sc.find(leaf)->live, "index follows last child into storage");
        sc.setParent(leaf, group);
        int copy = sc.duplicate(group, WORKSPACE);
        sc.removeTree(group);
        t.check(sc.children(WORKSPACE) == std::vector<int>{copy} && sc.children(copy).size() == 1 &&
                !sc.find(leaf), "removing a subtree preserves the other indexed children");
        Timeline tl;
        int label = sc.add(Kind::TextLabel, Shape::Cube, GUI_SERVICE).id;
        tl.record(sc, {}, 0, 0, 0, 0.1f);
        sc.find(label)->text = "changed";
        sc.find(copy)->pos.x = 2;
        tl.record(sc, {}, 0, 0, 0, 0.1f);
        sc.removeTree(copy);
        sc.find(label)->text.clear();
        tl.record(sc, {}, 0, 0, 0, 0.1f);
        Scene out;
        tl.rebuild(1, sc, out);
        t.check(tl.frame(0).objs.empty() && out.find(copy) && out.find(copy)->pos.x == 2 &&
                out.find(label)->text == "changed", "rewind restores changed objects in scene order");
        tl.rebuild(2, sc, out);
        t.check(!out.find(copy) && out.find(label)->text.empty(), "rewind handles deletion and restored text");
    }
    auto rect = [&](const std::string& id, UI::Rect& r) {
        bool ok = ed.uiState().rectOf(id, r);
        if (!ok) std::printf("  (no widget %s)\n", id.c_str());
        return ok;
    };
    auto clickId = [&](const std::string& id) {
        UI::Rect r;
        if (rect(id, r)) t.click(r.x + r.w * 0.5f, r.y + r.h * 0.5f);
    };
    // + INSERT in the top bar, then the item in the INSERT window (found by typing its name)
    auto insertVia = [&](const std::string& label) {
        clickId("insert");
        t.frame(2);
        t.type(label.c_str());
        t.frame(2);
        clickId("pick:" + label);
        t.frame(2);
    };
    auto findName = [&](const std::string& n) {
        for (const Entity& e : ed.scene.entities) if (e.name == n) return e.id;
        return 0;
    };
    auto rowId = [&](int id) { return "row:" + std::to_string(id); };
    auto clickRow = [&](int id, bool ctrl = false) {
        UI::Rect r;
        if (!rect(rowId(id), r)) return;
        if (ctrl) t.in.down[plat::KEY_CTRL] = true;
        t.click(r.x + r.w * 0.6f, r.y + r.h * 0.5f);
        t.in.down[plat::KEY_CTRL] = false;
        t.frame(12);  // wait past the double-click time
    };

    std::remove("test_scene.slc");
    ed.fileName = "test_scene";

    // ---------------- physics: rigid bodies and a car, without the editor
    {
        std::printf("physics\n");
        const float H = 1.0f / 120.0f;
        auto run = [&](Scene& sc, float seconds) {
            physics::Body none;
            for (int i = 0; i < (int)(seconds / H); ++i) physics::step(sc, H, none);
        };
        auto upOf = [&](const Entity& e) { float m[9]; physics::eulerToMatrix(e.rot, m); return vec3(m[3], m[4], m[5]); };
        {
            // Move a static platform into a different grid cell, then remove it.
            Scene sc;
            int floor = sc.add(Kind::Part).id;
            sc.find(floor)->scale = {6, 1, 6};
            sc.find(floor)->pos = {-32, -0.5f, 0};
            Entity& box = sc.add(Kind::Part);
            box.pos = {32, 3, 0};
            box.frozen = false;
            int id = box.id;
            physics::reset();
            run(sc, 0.1f);
            sc.find(floor)->pos.x = 32;
            run(sc, 3);
            t.check(std::fabs(sc.find(id)->pos.y - 0.5f) < 0.05f, "a moved platform enters its new grid cell");
            sc.removeTree(floor);
            run(sc, 1);
            t.check(sc.find(id)->pos.y < -1, "removing the platform clears cached contacts");
            physics::reset();
        }
        {
            // Euler angles survive the trip through a rotation matrix
            bool ok = true;
            for (vec3 r : {vec3(10, 20, 30), vec3(-45, 170, 5), vec3(80, -30, -60), vec3(0, 90, 0)}) {
                float m[9];
                physics::eulerToMatrix(r, m);
                vec3 back = physics::matrixToEuler(m);
                float m2[9];
                physics::eulerToMatrix(back, m2);
                for (int k = 0; k < 9; ++k) if (std::fabs(m[k] - m2[k]) > 1e-4f) ok = false;
            }
            t.check(ok, "rotations convert to a matrix and back");
        }
        {
            Scene sc;
            sc.makeBaseplate();
            Entity& a = sc.add(Kind::Part, Shape::Cube);
            a.pos = {0, 3, 0}; a.frozen = false; applyMaterial(a, 2); int ia = a.id;
            Entity& b = sc.add(Kind::Part, Shape::Cube);
            b.pos = {3, 4, 0}; b.rot = {35, 20, 25}; b.frozen = false; int ib = b.id;
            sc.refresh();
            physics::reset();
            run(sc, 4);
            const Entity* ea = sc.find(ia), *eb = sc.find(ib);
            std::printf("  crate y %.3f, tilted crate y %.3f up %.2f %.2f %.2f\n", ea->pos.y, eb->pos.y, upOf(*eb).x, upOf(*eb).y, upOf(*eb).z);
            t.check(std::fabs(ea->pos.y - 0.5f) < 0.05f && ea->asleep, "a dropped crate lands on the floor and rests");
            float rm[9];
            physics::eulerToMatrix(eb->rot, rm);
            bool axisUp = std::fabs(rm[1]) > 0.98f || std::fabs(rm[4]) > 0.98f || std::fabs(rm[7]) > 0.98f;
            bool flat = std::fabs(eb->pos.y - 0.5f) < 0.06f && axisUp;
            t.check(flat, "a tilted crate tips over and lies flat on a side");
            t.check(std::fabs(physics::mass(*ea) - 600) < 1 && physics::mass(*eb) > physics::mass(*ea), "mass comes from the material (wood 600 kg/m3)");
        }
        {
            Scene sc;
            sc.makeBaseplate();
            int ids[3];
            for (int i = 0; i < 3; ++i) {
                Entity& c = sc.add(Kind::Part, Shape::Cube);
                c.pos = {0, 0.55f + i * 1.05f, 0}; c.frozen = false; ids[i] = c.id;
            }
            sc.refresh();
            physics::reset();
            for (int k = 0; k < 10; ++k) {
                run(sc, 0.1f);
                if (std::getenv("SLC_PHYS_DEBUG")) std::printf("    t %.1f: %.3f %.3f %.3f\n", 0.1f * (k + 1), sc.find(ids[0])->pos.y, sc.find(ids[1])->pos.y, sc.find(ids[2])->pos.y);
            }
            run(sc, 4);
            const Entity* top = sc.find(ids[2]);
            std::printf("  stack top %.3f %.3f %.3f\n", top->pos.x, top->pos.y, top->pos.z);
            t.check(std::fabs(top->pos.y - 2.5f) < 0.08f && std::fabs(top->pos.x) < 0.1f && std::fabs(top->pos.z) < 0.1f, "a stack of three crates stands");
        }
        {
            Scene sc;
            sc.makeBaseplate();
            Entity& r = sc.add(Kind::Part, Shape::Ramp);
            r.pos = {0, 1, 0}; r.scale = {4, 2, 6};
            Entity& ball = sc.add(Kind::Part, Shape::Sphere);
            ball.pos = {0, 2.6f, -2.2f}; ball.frozen = false; int ib = ball.id;
            sc.refresh();
            physics::reset();
            run(sc, 2);
            const Entity* eb = sc.find(ib);
            std::printf("  ball %.2f %.2f %.2f\n", eb->pos.x, eb->pos.y, eb->pos.z);
            t.check(eb->pos.z > 1.5f && eb->pos.y < 1.2f, "a ball rolls down a ramp");
        }
        {
            Scene sc;
            sc.makeBaseplate();
            for (Entity& e : sc.entities) if (e.name == "Baseplate") e.scale = {1000, 1, 1000};
            int car = sc.addCar({0, 0, 0}, 0);
            sc.refresh();
            physics::reset();
            run(sc, 2);
            vec3 p, f, u, v;
            physics::vehicleFrame(car, p, f, u, v);
            std::printf("  car at rest: y %.3f up %.3f\n", p.y, u.y);
            t.check(u.y > 0.99f && p.y > 0.2f && p.y < 1.2f, "a car stands on its wheels");
            physics::setVehicleInput(car, 1, 0, 0, false);
            run(sc, 4);
            physics::VehicleState st;
            physics::vehicleState(car, st);
            vec3 p2;
            physics::vehicleFrame(car, p2, f, u, v);
            std::printf("  car after 4 s of throttle: %.1f km/h, gear %d, moved %.1f m forward\n", st.speed, st.gear, p.z - p2.z);
            t.check(st.speed > 45 && p.z - p2.z > 25 && st.gear >= 2, "throttle drives it forward and shifts up");
            physics::setVehicleInput(car, 1, 0, 1, false);
            for (int k = 0; k < 15; ++k) {
                run(sc, 0.1f);
                if (std::getenv("SLC_PHYS_DEBUG")) {
                    vec3 q1, q2, q3, q4;
                    physics::vehicleFrame(car, q1, q2, q3, q4);
                    physics::VehicleState vs;
                    physics::vehicleState(car, vs);
                    std::printf("    t %.1f: heading %.1f up %.3f %.3f %.3f speed %.1f wheels %d steer %.1f y %.2f\n", 0.1f * (k + 1),
                                std::atan2(q2.x, -q2.z) / (PI / 180), q3.x, q3.y, q3.z, vs.speed, vs.wheelsOnGround, vs.steer, q1.y);
                }
            }
            vec3 f2;
            physics::vehicleFrame(car, p2, f2, u, v);
            float yaw = std::atan2(f2.x, -f2.z) / (PI / 180);
            std::printf("  steering right: heading %.1f deg, up %.3f\n", yaw, u.y);
            t.check(yaw > 20 && u.y > 0.9f, "steering right turns the car right without rolling over");
            physics::setVehicleInput(car, 0, 1, 0, false);
            run(sc, 4);
            physics::vehicleState(car, st);
            std::printf("  after braking: %.1f km/h\n", st.speed);
            t.check(std::fabs(st.speed) < 8, "braking stops it");
        }
        if (std::getenv("SLC_PHYS_ONLY")) return 0;
    }

    // ---------------- graphics: materials, post-processing (screenshots to look at)
    {
        std::printf("graphics\n");
        Renderer::highQuality = true;
        Scene& sc = ed.scene;
        sc.makeBaseplate();
        for (Entity& e : sc.entities) if (e.name == "Baseplate" || e.name == "Ground") { applyMaterial(e, 10); e.color = {0.42f, 0.62f, 0.32f}; e.checker = 0; }
        auto part = [&](Shape sh, vec3 pos, vec3 size, vec3 col, int mat) -> Entity& {
            Entity& e = sc.add(Kind::Part, sh);
            e.pos = pos; e.scale = size; e.color = col;
            applyMaterial(e, mat);
            return e;
        };
        part(Shape::Cube, {0, 2.5f, -9}, {14, 5, 0.6f}, {0.62f, 0.30f, 0.22f}, 5);              // brick wall
        part(Shape::Cube, {0, 0.05f, -4}, {14, 0.1f, 8}, {0.55f, 0.55f, 0.55f}, 4);            // concrete floor
        const char* names[12] = {};
        (void)names;
        vec3 cols[12] = {{0.9f, 0.2f, 0.2f}, {0.75f, 0.75f, 0.78f}, {0.55f, 0.36f, 0.2f}, {0.5f, 0.5f, 0.48f},
                         {0.6f, 0.6f, 0.6f}, {0.65f, 0.3f, 0.2f}, {0.85f, 0.95f, 1.0f}, {0.2f, 0.3f, 0.7f},
                         {1.0f, 0.2f, 0.8f}, {0.7f, 0.85f, 1.0f}, {0.3f, 0.6f, 0.25f}, {0.85f, 0.75f, 0.5f}};
        for (int i = 0; i < 12; ++i) {
            float x = -5.5f + (i % 6) * 2.2f, z = i < 6 ? -6.0f : -3.2f;
            Shape sh = i % 3 == 1 ? Shape::Sphere : Shape::Cube;
            part(sh, {x, 0.85f, z}, {1.4f, 1.4f, 1.4f}, cols[i], i);
        }
        part(Shape::Sphere, {-7.5f, 1.2f, -1.5f}, {2, 2, 2}, {1.0f, 0.78f, 0.35f}, 1).roughness = 0.12f;   // gold
        part(Shape::Sphere, {7.5f, 1.2f, -1.5f}, {2, 2, 2}, {0.95f, 0.95f, 0.97f}, 1).roughness = 0.03f;   // chrome
        part(Shape::Cube, {0, 3.6f, -8.5f}, {6, 0.25f, 0.25f}, {0.2f, 0.9f, 1.0f}, 8);                      // neon sign
        Entity& lamp = sc.add(Kind::Light, Shape::Cube);
        lamp.pos = {3, 2.5f, -2};
        lamp.color = {1.0f, 0.75f, 0.45f};
        lamp.brightness = 2.5f;
        lamp.range = 9;
        Entity& cs = sc.add(Kind::Script, Shape::Cube);
        cs.source = "Camera.Mode = \"Fixed\"\nCamera.Position = Vector(0, 3.2, 6.5)\nCamera:LookAt(Vector(0, 1.2, -5))\nCamera.FieldOfView = 62\n";
        const std::string camSrc = cs.source;
        ed.markSaved();
        auto shoot = [&](const char* name, int preset) {
            applyPreset(sc.lighting, preset);
            t.key(plat::KEY_F5);
            t.frame(4);
            t.shot(name);
            t.key(plat::KEY_ESC);
            t.frame(2);
        };
        shoot("g1_day", 0);
        shoot("g2_sunset", 1);
        shoot("g3_night", 2);
        Renderer::highQuality = false;
        shoot("g4_day_low", 0);
        Renderer::highQuality = true;
        {
            // night lights: a spot light from above and a lamp between pillars, both with shadows
            sc.makeBaseplate();
            for (Entity& e : sc.entities) if (e.name == "Baseplate") { applyMaterial(e, 4); e.checker = 0; e.color = {0.5f, 0.5f, 0.5f}; }
            for (int i = 0; i < 4; ++i)
                part(Shape::Cube, {-3.0f + i * 2.0f, 1.5f, -6}, {0.5f, 3, 0.5f}, {0.7f, 0.68f, 0.64f}, 3);   // pillars
            part(Shape::Sphere, {-3.2f, 0.6f, -2.5f}, {1.2f, 1.2f, 1.2f}, {0.85f, 0.2f, 0.2f}, 0);
            part(Shape::Cube, {-1.4f, 0.5f, -2.8f}, {1, 1, 1}, {0.55f, 0.36f, 0.2f}, 2);
            part(Shape::Cube, {0, 2.5f, -8}, {12, 5, 0.4f}, {0.62f, 0.30f, 0.22f}, 5);
            Entity& pl = sc.add(Kind::Light, Shape::Cube);
            pl.pos = {0, 1.2f, -6.8f};
            pl.color = {1.0f, 0.6f, 0.3f};
            pl.brightness = 3;
            pl.range = 10;
            Entity& cs2 = sc.add(Kind::Script, Shape::Cube);
            cs2.source = camSrc;
            Entity& sp = sc.add(Kind::Light, Shape::Cube);
            sp.name = "Spot";
            sp.pos = {-2.5f, 4.5f, -0.5f};
            sp.spot = true;
            sp.spotAngle = 50;
            sp.rot = {25, 0, 0};
            sp.color = {0.75f, 0.85f, 1.0f};
            sp.brightness = 3;
            sp.range = 12;
            shoot("g7_spot_night", 2);
            Scene c;
            c.deserialize(sc.serialize());
            const Entity* back = nullptr;
            for (const Entity& e : c.entities) if (e.name == "Spot") back = &e;
            t.check(back && back->spot && std::fabs(back->spotAngle - 50) < 0.01f && std::fabs(back->rot.x - 25) < 0.01f,
                    "spot lights are saved with their angle and direction");
            t.check(std::fabs(sp.spotDirection().y + std::cos(25 * 3.14159265f / 180)) < 0.01f, "a spot light points down, tilted by its rotation");
            std::vector<std::string> outp, errs;
            bool ok = ed.runCommand("local l = new(\"Light\")\nl.Type = \"Spot\"\nl.Angle = 30\nl.Shadows = false\nl.Rotation = Vector(0, 0, 90)\n"
                                    "print(l.Type .. \" \" .. l.Angle)\nprint(l.Direction.X)\n"
                                    "game.Lighting.SunRays = 1.2\ngame.Lighting.BounceLight = 0.8\ngame.Lighting.ContactShadows = 0.4\ngame.Lighting.ShadowSoftness = 0.7",
                                    &outp, &errs);
            bool typed = false, dirOk = false;
            for (const std::string& o : outp) {
                if (o.find("Spot 30") != std::string::npos) typed = true;
                if (o == "1" || o == "-1" || o.find("0.99") != std::string::npos || o.find("1") == 0 || o.find("-1") == 0) dirOk = true;
            }
            t.check(ok && typed && dirOk, "scripts make spot lights: Type, Angle, Rotation, Direction");
            t.check(std::fabs(sc.lighting.sunRays - 1.2f) < 0.001f && std::fabs(sc.lighting.bounceLight - 0.8f) < 0.001f &&
                    std::fabs(sc.lighting.contactShadows - 0.4f) < 0.001f && std::fabs(sc.lighting.shadowSoftness - 0.7f) < 0.001f,
                    "scripts set SunRays, BounceLight, ContactShadows and ShadowSoftness");
            Scene c2;
            c2.deserialize(sc.serialize());
            t.check(std::fabs(c2.lighting.sunRays - 1.2f) < 0.001f && std::fabs(c2.lighting.shadowSoftness - 0.7f) < 0.001f &&
                    std::fabs(c2.lighting.contactShadows - 0.4f) < 0.001f, "the new lighting values are saved");
        }
        {
            // sun rays: low sun behind a row of pillars and a tree-like shape, the camera looking into it
            sc.makeBaseplate();
            for (Entity& e : sc.entities) if (e.name == "Baseplate") { applyMaterial(e, 10); e.checker = 0; e.color = {0.42f, 0.62f, 0.32f}; }
            for (int i = 0; i < 9; ++i)
                part(Shape::Cube, {-8.0f + i * 2.0f, 3.0f, -10}, {0.6f, 6, 0.6f}, {0.7f, 0.68f, 0.64f}, 3);
            part(Shape::Cube, {0, 6.3f, -10}, {18, 0.6f, 0.8f}, {0.7f, 0.68f, 0.64f}, 3);
            part(Shape::Sphere, {-2, 0.8f, -3}, {1.6f, 1.6f, 1.6f}, {0.9f, 0.9f, 0.92f}, 1).roughness = 0.1f;
            Entity& cs3 = sc.add(Kind::Script, Shape::Cube);
            cs3.source = "Camera.Mode = \"Fixed\"\nCamera.Position = Vector(0, 1.7, 6)\nCamera:LookAt(Vector(0, 3.2, -20))\nCamera.FieldOfView = 70\n";
            applyPreset(sc.lighting, 1);
            sc.lighting.setSunDir({0.05f, 0.22f, -1.0f});
            t.key(plat::KEY_F5);
            t.frame(4);
            t.shot("g8_sun_rays");
            t.key(plat::KEY_ESC);
            t.frame(2);
        }
        sc.makeDefault();
        ed.markSaved();
        t.key(plat::KEY_F5);
        t.frame(6);
        t.shot("g5_demo_play");
        t.key(plat::KEY_ESC);
        t.frame(3);
        t.shot("g6_demo_editor");
        {
            // the PHSX Test template: drive a car around the track, then walk the parkour course
            sc.makePhysicsTest();
            ed.markSaved();
            int car = 0, cones = 0, loose = 0, fixScript = 0;
            for (const Entity& e : sc.entities) {
                if (e.vehicle && !car) car = e.id;
                if (e.name == "Cone") ++cones;
                if (!e.frozen && e.kind == Kind::Part) ++loose;
            }
            t.check(car && cones == 10 && loose > 30, "the PHSX Test has cars, cones and loose crates");
            {
                std::vector<std::string> outp, errs;
                bool ok = ed.runCommand("local c = workspace[\"Car 1\"]\nc.GripMax = 1.9\nc.DrivingModel = \"Simulation\"\n"
                                        "print(\"veh \" .. tostring(c.IsVehicle) .. \" \" .. tostring(c.GripMax > 1.85) .. \" \" .. c.DrivingModel)\n"
                                        "c.DrivingModel = \"Normal\"\nc.GripMax = 1.7", &outp, &errs);
                bool seen = false;
                for (const std::string& o : outp) if (o.find("veh true true Simulation") != std::string::npos) seen = true;
                if (!seen) { for (auto& o : outp) std::printf("    out: %s\n", o.c_str()); for (auto& o : errs) std::printf("    err: %s\n", o.c_str()); }
                t.check(ok && seen, "scripts read and change a car's handling");
            }
            {
                // Transparency, a car's inputs read back, the draw distance
                std::vector<std::string> outp, errs;
                bool ok = ed.runCommand("local c = workspace[\"Car 1\"]\nlocal p = new(\"Part\")\np.Material = \"Glass\"\n"
                                        "local g0 = p.Transparency\np.Transparency = 0.25\n"
                                        "workspace.DrawDistance = 400\n"
                                        "print(\"tr \" .. tostring(math.abs(g0 - 0.7) < 0.001) .. \" \" .. p.Transparency .. \" \" .. workspace.DrawDistance .. \" \" .. c.Throttle)\n"
                                        "p:Destroy()\nworkspace.DrawDistance = 1000", &outp, &errs);
                bool seen = false;
                for (const std::string& o : outp) if (o.find("tr true 0.25 400 0") != std::string::npos) seen = true;
                if (!seen) { for (auto& o : outp) std::printf("    out: %s\n", o.c_str()); for (auto& o : errs) std::printf("    err: %s\n", o.c_str()); }
                t.check(ok && seen, "Transparency, Throttle and DrawDistance work in scripts");
            }
            {
                // only what the camera sees is drawn
                Camera keep = ed.edCam;
                ed.edCam.pos = {0, 30, 0};
                ed.edCam.pitch = 1.4f;   // looking up at the sky
                t.frame(2);
                int drawnSky = ed.lastDrawn;
                ed.edCam = keep;
                t.frame(2);
                std::printf("  drawn looking up %d, looking at the track %d (skipped %d)\n", drawnSky, ed.lastDrawn, ed.lastCulled);
                t.check(drawnSky < 5 && ed.lastDrawn > 20, "objects outside the view are skipped");
            }
            {
                // the fixes from the agents' list, checked in a game
                std::vector<std::string> outp, errs;
                bool ok = ed.runCommand("DataSave:Set(\"fixcheck\", 5)\nprint(\"ds \" .. DataSave:Get(\"fixcheck\", 0))", &outp, &errs);
                bool ds = false;
                for (auto& o : outp) if (o == "ds 5") ds = true;
                t.check(ok && ds, "DataSave works in commands (run_slc)");
                Entity& rl = sc.add(Kind::Script, Shape::Cube);
                rl.name = "Reloader";
                rl.source = "print('old code')\n";
                Entity& fx = sc.add(Kind::Script, Shape::Cube);
                fx.name = "FixCheck";
                fx.source =
                    "message(\"First\", 3)\nmessage(\"Second\", 3)\n"
                    "local p = new(\"Part\")\np.Position = Vector(0, 50, 0)\np:Destroy()\n"
                    "print(\"exists \" .. tostring(p.Exists))\n"
                    "local r = try(function() return p.Name end)\n"
                    "print(\"try \" .. tostring(r.ok) .. \" \" .. tostring(r.error ~= nil))\n"
                    "print(\"acos \" .. math.floor(math.deg(math.acos(0.5)) + 0.5) .. \" \" .. math.floor(math.deg(math.atan(1)) + 0.5))\n"
                    "local m = new(\"Model\")\nlocal a = new(\"Part\", m)\na.Position = Vector(100, 5, 100)\n"
                    "local b = new(\"Part\", m)\nb.Position = Vector(102, 5, 100)\nm.Rotation = Vector(0, 90, 0)\n"
                    "print(\"rot \" .. math.floor(b.Position.X + 0.5) .. \" \" .. math.floor(b.Position.Z + 0.5) .. \" \" .. math.floor(b.Rotation.Y + 0.5))\n"
                    "local lbl = new(\"TextLabel\", gui)\nlbl.TextTransparency = 0.5\nprint(\"tt \" .. lbl.TextTransparency)\n"
                    "local cm = new(\"Model\", workspace)\nlocal c1 = new(\"Part\", cm)\nc1.Position = Vector(-70, 0.5, -70)\n"
                    "local c2 = new(\"Part\", cm)\nc2.Position = Vector(-70, 1.5, -70)\ncm.Frozen = false\n"
                    "after(0.3, function() c1.Velocity = Vector(0, 12, 0) end)\n"
                    "after(0.6, function() print(\"lift \" .. tostring(c2.Position.Y > 3)) end)\n"
                    "local s2 = workspace.Reloader\n"
                    "after(0.4, function() s2.Source = \"print('new code runs')\" end)\n"
                    "local car = workspace[\"Car 1\"]\n"
                    "after(2.2, function() car:PivotTo(car.Pivot + Vector(0, 1, -12), car.Rotation) print(\"moved car\") end)\n";
                fixScript = fx.id;
            }
            ed.edCam.pos = {80, 38, 75};
            ed.edCam.yaw = -0.85f;
            ed.edCam.pitch = -0.45f;
            t.frame(3);
            t.shot("p1_phsx_editor");
            ed.select(car);
            ed.edCam.pos = sc.find(car)->pos + vec3(5, 2.5f, 6);
            ed.edCam.yaw = -0.7f;
            ed.edCam.pitch = -0.25f;
            t.frame(3);
            t.shot("p1b_car_properties");
            ed.selection.clear();
            t.key(plat::KEY_F5);
            t.frame(30);   // let the loose objects settle
            const Entity* ce = sc.find(car);
            ed.teleportPlayer(ce->pos + vec3(-3, 0.8f, 0));
            ed.playCameraMut().yaw = 1.5708f;
            ed.playCameraMut().pitch = -0.15f;
            t.frame(3);
            t.check(ed.vehicleNear() == car, "the player stands next to the car");
            t.shot("p2_phsx_get_in");
            t.key(plat::KEY_E);
            t.check(ed.driving == car, "E gets into the car");
            vec3 start = sc.find(car)->pos;
            t.in.down[plat::KEY_W] = true;
            t.frame(150);
            t.shot("p3_phsx_driving");
            physics::VehicleState vs;
            physics::vehicleState(car, vs);
            float dist = length(sc.find(car)->pos - start);
            std::printf("  car: %.1f km/h, gear %d, %.1f m\n", vs.speed, vs.gear, dist);
            t.check(vs.speed > 20 && dist > 8, "the car drives in the test");
            {
                const Entity* cr = sc.find(car);
                bool moved = false;
                std::map<std::string, bool> seen;
                for (const auto& o : ed.outputLines()) {
                    for (const char* k : {"exists false", "try false true", "acos 60 45", "rot 101 101 90", "tt 0.5", "lift true", "new code runs", "moved car"})
                        if (o.text == k) seen[k] = true;
                    if (o.text == "moved car") moved = true;
                }
                for (const char* k : {"exists false", "try false true", "acos 60 45", "rot 101 101 90", "tt 0.5", "lift true", "new code runs"})
                    if (!seen[k]) std::printf("    missing: %s\n", k);
                for (const auto& o : ed.outputLines())
                    if (o.error) std::printf("    error: %s\n", o.text.c_str());
                t.check(seen.size() >= 7 || (seen.size() == 8), "Exists, try(), math, Model.Rotation, TextTransparency, Velocity of a part, Source");
                const auto& shown = ed.messagesShown();
                bool both = std::find(shown.begin(), shown.end(), "First") != shown.end() && std::find(shown.begin(), shown.end(), "Second") != shown.end();
                t.check(both, "two messages in one frame are both shown");
                std::printf("  car after the scripted move: y=%.2f (moved %d)\n", cr->pos.y, moved ? 1 : 0);
                t.check(moved && cr->pos.y > 0.0f && cr->pos.y < 3.0f, "a car moved by a script while driving stays on the road");
            }
            t.in.down[plat::KEY_D] = true;
            t.in.down[plat::KEY_SPACE] = true;
            t.frame(25);
            t.shot("p4_phsx_handbrake_turn");
            t.in.down[plat::KEY_W] = t.in.down[plat::KEY_D] = t.in.down[plat::KEY_SPACE] = false;
            t.in.down[plat::KEY_S] = true;
            t.frame(90);
            t.in.down[plat::KEY_S] = false;
            t.key(plat::KEY_E);
            t.check(ed.driving == 0, "E gets out again");
            t.frame(3);
            t.shot("p5_phsx_got_out");
            // the crate pyramid and the parkour tower, on foot
            ed.teleportPlayer({56, 0.9f, 44});
            ed.playCameraMut().yaw = 1.2f;
            t.frame(4);
            t.shot("p6_phsx_crates");
            t.key(plat::KEY_ESC);
            t.frame(2);
            (void)fixScript;
            sc.makeDefault();
            ed.markSaved();
        }
        Renderer::highQuality = false;
        {
            // materials and picture settings are saved, and scripts can use them
            Scene c;
            c.deserialize(sc.serialize());
            int wood = 0, chrome = 0;
            for (const Entity& e : c.entities) {
                if (e.material == 2) wood = e.id;
                if (e.material == 1 && e.roughness < 0.2f) chrome = e.id;
            }
            t.check(wood && chrome && std::fabs(c.find(chrome)->metalness - 1) < 0.001f, "materials, roughness and metalness are saved");
            t.check(std::fabs(c.lighting.exposure - sc.lighting.exposure) < 0.001f && c.lighting.reflections == sc.lighting.reflections,
                    "the picture settings are saved");
            std::vector<std::string> outp, errs;
            bool ok = ed.runCommand("local p = new(\"Part\")\np.Material = \"Brick\"\nprint(p.Material .. \" \" .. p.Roughness)\n"
                                    "game.Lighting.Bloom = 1.5\ngame.Lighting.Warmth = 0.3\nprint(game.Lighting.Bloom)", &outp, &errs);
            bool printed = false;
            for (const std::string& o : outp) if (o.find("Brick 0.85") != std::string::npos) printed = true;
            t.check(ok && printed && std::fabs(sc.lighting.bloom - 1.5f) < 0.001f && std::fabs(sc.lighting.temperature - 0.3f) < 0.001f,
                    "scripts set Material, Bloom and Warmth");
        }
        if (std::getenv("SLC_GFX_ONLY")) return 0;
        sc.makeDefault();
        ed.markSaved();
    }
    ed.loadOrDefault();
    t.check(ed.scene.entities.size() == 14, "demo scene has 14 objects");
    t.frame(3);
    t.shot("01_editor");

    // drag the border between Explorer and Properties
    {
        float frac0 = ed.explorerFraction();
        float y = ed.propertiesTop();
        t.drag(1450, y, 1450, y + 120, 10);
        t.check(ed.explorerFraction() > frac0 + 0.1f, "dragging the Explorer/Properties border resizes them");
        UI::Rect before{}, after{};
        rect(rowId(WORKSPACE), before);
        float x = 1600 - 170 * 2;
        t.drag(x, 500, x - 60, 500, 10);
        t.frame(2);
        rect(rowId(WORKSPACE), after);
        t.check(after.w > before.w + 50, "dragging the left edge of the right column makes it wider");
        t.shot("01b_resized");
        ed.setLayout(118, 170, 0.55f);
        t.frame(2);
    }

    // explorer: select Platform
    int platform = findName("Platform");
    clickRow(platform);
    t.check(ed.primary() == platform, "clicking in the explorer selects Platform");
    t.shot("02_select");
    {
        // the view cube: a click on a side turns the camera to look at that side
        float cx3, cy3;
        t.check(ed.viewCubeAt(cx3, cy3), "the view cube is in the corner of the view");
        t.move(cx3, cy3);
        t.frame(2);
        t.shot("02a_view_cube");
        t.click(cx3, cy3);
        t.frame(30);
        const Camera& vc = ed.editorCamera();
        float qy = std::fabs(std::remainder(vc.yaw, 3.14159265f / 2));
        t.check(qy < 0.01f && (std::fabs(vc.pitch) < 0.01f || std::fabs(std::fabs(vc.pitch) - 1.55f) < 0.01f),
                "clicking the cube turns the camera straight at a side");
        ed.viewFromSide(0);
        t.frame(2);
        t.check(std::fabs(ed.editorCamera().yaw) < 0.01f && std::fabs(ed.editorCamera().pitch) < 0.01f, "Front looks along -Z");
        t.shot("02e_view_front");
        ed.viewFromSide(4);
        t.frame(2);
        t.check(ed.editorCamera().pitch < -1.5f, "Top looks down");
        t.shot("02f_view_top");
        ed.resetCamera();
        t.frame(2);
    }
    {
        // the top bar: Freeze, the File and Group menus, and the color picker of a part
        bool was = ed.scene.find(platform)->frozen;
        clickId("freeze");
        t.check(ed.scene.find(platform)->frozen != was, "Freeze switches Frozen for the selection");
        clickId("freeze");
        t.check(ed.scene.find(platform)->frozen == was, "a second click switches it back");
        {
            // a Model: Freeze works on the parts inside it, and the button shows it
            int crates = findName("Crates");
            clickRow(crates);
            bool before = ed.selectionFrozen();
            clickId("freeze");
            t.check(ed.selectionFrozen() != before, "Freeze on a Model shows Frozen / Freeze for the parts inside it");
            clickId("freeze");
            t.check(ed.selectionFrozen() == before, "and switches back");
            clickRow(platform);
        }
        {
            // scrolled to the bottom of Properties, Duplicate and Delete are above the status bar
            UI::Rect pr;
            if (rect("name", pr)) t.move(pr.x, pr.y + 20);
            t.in.wheel = -100;
            t.frame();
            t.in.wheel = 0;
            t.frame(2);
            UI::Rect dr;
            t.check(rect("del", dr) && dr.y + dr.h < 900 - 11 * 2, "Delete is above the status bar at the bottom of Properties");
            t.shot("02g_properties_bottom");
            t.in.wheel = 100;
            t.frame();
            t.in.wheel = 0;
            t.frame();
        }
        clickId("filemenu");
        t.check(ed.menuOpen(), "File opens its menu");
        t.shot("02b_file_menu");
        t.key(plat::KEY_ESC);
        clickId("groupmenu");
        t.check(ed.menuOpen(), "the arrow next to Group opens its menu");
        t.shot("02c_group_menu");
        t.key(plat::KEY_ESC);
        ed.setLayout(118, 170, 0.12f);
        t.frame(2);
        clickId("color");
        t.frame(2);
        t.check(ed.uiState().colorPickerOpen(), "a click on the color opens the color picker");
        t.shot("02d_color_picker");
        vec3 c0 = ed.scene.find(platform)->color;
        clickId("cp_quick2");
        t.frame(2);
        vec3 c1 = ed.scene.find(platform)->color;
        t.check(std::fabs(c1.x - 0.85f) < 0.01f && std::fabs(c1.y - 0.25f) < 0.01f, "a quick color in the picker colors the part");
        t.key(plat::KEY_ESC);
        t.frame(2);
        t.check(!ed.uiState().colorPickerOpen(), "Esc closes the color picker");
        ed.scene.find(platform)->color = c0;
        ed.setLayout(118, 170, 0.55f);
        t.frame(2);
    }

    // dragging the gizmo along X, then undo
    float cx, cy, tx, ty;
    float before = ed.scene.find(platform)->pos.x;
    if (ed.gizmoScreen(0, cx, cy, tx, ty)) t.drag(tx, ty, tx + (tx - cx) * 1.5f, ty + (ty - cy) * 1.5f);
    float after = ed.scene.find(platform)->pos.x;
    std::printf("  platform x: %.2f -> %.2f\n", before, after);
    t.check(after > before + 0.5f, "gizmo moved the object along X");
    t.key(plat::KEY_Z, true);
    t.check(std::fabs(ed.scene.find(platform)->pos.x - before) < 0.01f, "Ctrl+Z undid the move");

    // insert a cube, rename it, type a scale (Properties made tall for these steps)
    ed.setLayout(118, 170, 0.12f);
    t.frame(2);
    size_t n0 = ed.scene.entities.size();
    t.key(plat::KEY_ESC);
    insertVia("CUBE");
    t.check(ed.scene.entities.size() == n0 + 1, "INSERT CUBE added an object");
    int crate = ed.primary();
    clickId("name");
    for (int i = 0; i < 12; ++i) t.type("\b");
    t.type("My crate");
    t.key(plat::KEY_ENTER);
    t.check(ed.scene.find(crate)->name == "My crate", "rename in the properties");
    clickId("scl0");
    for (int i = 0; i < 8; ++i) t.type("\b");
    t.type("4");
    t.key(plat::KEY_ENTER);
    t.check(std::fabs(ed.scene.find(crate)->scale.x - 4.0f) < 0.01f, "typing scale 4");
    t.shot("03_new_crate");

    // duplicate and delete
    size_t n1 = ed.scene.entities.size();
    t.key(plat::KEY_D, true);
    t.check(ed.scene.entities.size() == n1 + 1, "Ctrl+D duplicated");
    t.key(plat::KEY_DELETE);
    t.check(ed.scene.entities.size() == n1, "Delete removed the object");

    // multi-select with Ctrl+click, group with Ctrl+G, move the group, ungroup
    ed.setLayout(118, 170, 0.62f);
    t.frame(2);
    int sphere = findName("Sphere 1");
    clickRow(crate);
    clickRow(sphere, true);
    t.check(ed.selection.size() == 2, "Ctrl+click selected two objects");
    t.key(plat::KEY_G, true);
    int model = ed.primary();
    const Entity* m = ed.scene.find(model);
    t.check(m && m->kind == Kind::Model && ed.scene.children(model).size() == 2, "Ctrl+G grouped them into a Model");
    t.shot("04_group");
    float sx = ed.scene.find(sphere)->pos.x, cxr = ed.scene.find(crate)->pos.x;
    if (ed.gizmoScreen(0, cx, cy, tx, ty)) t.drag(tx, ty, tx + (tx - cx) * 1.2f, ty + (ty - cy) * 1.2f);
    float dS = ed.scene.find(sphere)->pos.x - sx, dC = ed.scene.find(crate)->pos.x - cxr;
    std::printf("  group moved: sphere %.2f, crate %.2f\n", dS, dC);
    t.check(dS > 0.4f && std::fabs(dS - dC) < 0.01f, "the gizmo moves the whole Model");
    t.key(plat::KEY_U, true);
    t.check(!ed.scene.find(model) && ed.scene.find(sphere)->parent == WORKSPACE, "Ctrl+U ungrouped");

    // drag in the explorer: My crate -> GameStorage (leaves the world)
    clickRow(crate);
    {
        UI::Rect a, b;
        if (rect(rowId(crate), a) && rect(rowId(GAMESTORAGE), b))
            t.drag(a.x + a.w * 0.6f, a.y + a.h * 0.5f, b.x + b.w * 0.6f, b.y + b.h * 0.5f, 16);
    }
    t.check(ed.scene.find(crate)->parent == GAMESTORAGE && !ed.scene.find(crate)->live, "drag into GameStorage takes it out of the world");
    t.shot("05_gamestorage");

    // right click menu: Move to Workspace
    {
        UI::Rect r;
        if (rect(rowId(crate), r)) {
            t.move(r.x + r.w * 0.6f, r.y + r.h * 0.5f);
            t.in.mouseDown[1] = true; t.in.mousePressed[1] = true; t.frame();
            t.in.mouseDown[1] = false; t.in.mouseReleased[1] = true; t.frame();
        }
        t.check(ed.menuOpen(), "right click opens the context menu");
        t.shot("06_menu");
        clickId("menu:MOVE TO WORKSPACE");
        t.check(ed.scene.find(crate)->parent == WORKSPACE, "menu: Move to Workspace");
    }
    // right click > INSERT: the INSERT window opens next to the menu, with categories and a search field
    {
        UI::Rect r;
        int folder = findName("Crates");
        if (folder && rect(rowId(folder), r)) {
            t.move(r.x + r.w * 0.6f, r.y + r.h * 0.5f);
            t.in.mouseDown[1] = true; t.in.mousePressed[1] = true; t.frame();
            t.in.mouseDown[1] = false; t.in.mouseReleased[1] = true; t.frame();
        }
        UI::Rect ir;
        if (rect("menu:INSERT", ir)) t.move(ir.x + ir.w * 0.5f, ir.y + ir.h * 0.5f);
        t.frame(2);
        t.check(ed.menuOpen() && ed.pickerOpen(), "hovering INSERT opens the INSERT window");
        t.shot("06b_insert_window");
        t.type("lig");
        t.frame(2);
        t.shot("06c_insert_search");
        UI::Rect pr;
        t.check(rect("pick:POINT LIGHT", pr) && rect("pick:SPOT LIGHT", pr), "the search shows the lights");
        size_t n1 = ed.scene.entities.size();
        clickId("pick:SPOT LIGHT");
        t.frame(2);
        const Entity* nl = ed.scene.find(ed.primary());
        t.check(ed.scene.entities.size() == n1 + 1 && nl && nl->kind == Kind::Light && nl->spot && nl->parent == folder,
                "SPOT LIGHT goes into the right-clicked folder");
        t.check(!ed.menuOpen() && !ed.pickerOpen(), "inserting closes the menu");
        t.key(plat::KEY_DELETE);
    }

    // a light, then night lighting
    t.key(plat::KEY_ESC);
    insertVia("POINT LIGHT");
    int light = ed.primary();
    t.check(ed.scene.find(light) && ed.scene.find(light)->kind == Kind::Light, "INSERT LIGHT");
    ed.scene.find(light)->color = {0.3f, 0.6f, 1.0f};
    ed.scene.find(light)->brightness = 4;
    clickRow(LIGHTING);
    clickId("lt>");
    clickId("lt>");
    t.check(ed.scene.lighting.preset == 2, "Lighting preset switched to NIGHT");
    t.key(plat::KEY_ESC);
    t.shot("07_night_lights");
    clickRow(LIGHTING);
    clickId("lt<");
    clickId("lt<");
    t.shot("08_lighting_panel");
    t.key(plat::KEY_ESC);

    // import a model and a texture
    writeTestAssets(".");
    size_t n2 = ed.scene.entities.size();
    ed.importFiles({"crate.obj"});
    int mesh = ed.primary();
    const Entity* me = ed.scene.find(mesh);
    t.check(ed.scene.entities.size() == n2 + 1 && me && me->kind == Kind::MeshPart, "import .obj creates a MeshPart");
    t.check(me && assets::model(me->mesh)->ok && assets::model(me->mesh)->triangles == 12, "the model loaded (12 triangles)");
    FILE* copied = std::fopen("assets/models/crate/crate.tga", "rb");
    t.check(copied != nullptr, "the model's texture was copied into assets/");
    if (copied) std::fclose(copied);
    ed.scene.find(mesh)->scale = {2, 2, 2};
    t.frame(2);
    t.shot("09_import_model");
    clickRow(findName("Ground"));
    ed.importFiles({"crate.tga"});
    t.check(ed.scene.find(findName("Ground"))->texture == "assets/textures/crate.tga", "import an image applies it to the selection");
    ed.setLayout(118, 170, 0.12f);
    t.frame(2);
    clickId("tiling");
    for (int i = 0; i < 8; ++i) t.type("\b");
    t.type("0.25");
    t.key(plat::KEY_ENTER);
    t.check(std::fabs(ed.scene.find(findName("Ground"))->texScale - 0.25f) < 0.001f, "tiling typed in Properties");
    ed.setLayout(118, 170, 0.45f);
    t.frame(2);
    t.shot("10_texture");

    // save and load everything back
    t.key(plat::KEY_S, true);
    Scene check;
    bool loaded = check.load("test_scene.slc");
    t.check(loaded && check.entities.size() == ed.scene.entities.size(), "save to file");
    const Entity* cl = check.find(light);
    t.check(cl && cl->kind == Kind::Light && std::fabs(cl->brightness - 4) < 0.01f, "lights are saved");
    t.check(check.find(mesh) && check.find(mesh)->mesh == "assets/models/crate/crate.obj", "mesh parts are saved");
    int spare = findName("Spare Crate");
    t.check(check.find(spare) && check.find(spare)->parent == GAMESTORAGE, "GameStorage is saved");

    // ---- scripting: open the Welcome script by double-clicking it in the Explorer
    ed.setLayout(118, 170, 0.6f);
    t.frame(2);
    {
        int welcome = findName("Welcome");
        UI::Rect r;
        if (rect(rowId(welcome), r)) {
            t.click(r.x + r.w * 0.6f, r.y + r.h * 0.5f);
            t.click(r.x + r.w * 0.6f, r.y + r.h * 0.5f);
        }
        t.check(ed.codeOpen() && ed.editingScript() == welcome, "double-click opens the script in the code editor");
        t.frame(20);
        t.check(ed.codeEditor().errorLine() == 0, "the demo script has no syntax errors");
        t.shot("13_code_editor");
    }

    // a new script, typed in the editor
    insertVia("SCRIPT");
    int myScript = ed.editingScript();
    t.check(myScript && ed.scene.find(myScript)->kind == Kind::Script && ed.codeOpen(), "INSERT SCRIPT opens a new script");
    {
        UI::Rect c;
        rect("code", c);
        t.click(c.x + c.w * 0.5f, c.y + c.h * 0.6f);
        t.key(plat::KEY_A, true);
        t.type("\b");
        const char* lines[] = {
            "local hits = 0",
            "game.Update:Connect(function(dt)",
            "hits += 1",
            "if hits == 30 then",
            "print(\"updates: \" .. hits)",
            "end",
            "end)",
            "after(0.2, function() print(\"timer fired\") end)",
            "after(0.4, function() print(nothing.Name) end)",
            "local list = [3, 1, 2]",
            "list:sort()",
            "print(\"sorted\", list:join(\",\"))",
            "local box = new(\"Part\")",
            "box.Name = \"Scripted Box\"",
            "box.Position = Vector(-6, 3, 2)",
            "box.Color = rgb(255, 60, 60)",
            "box.Parent = workspace",
        };
        for (const char* l : lines) {
            t.type(l);
            t.key(plat::KEY_ENTER);  // the editor indents the next line by itself
        }
        t.frame(20);
        const std::string& src = ed.scene.find(myScript)->source;
        t.check(src.find("list:sort()") != std::string::npos && src.find("Scripted Box") != std::string::npos, "typed code is stored in the Script");
        t.check(ed.codeEditor().errorLine() == 0, "typed code has no syntax errors");
        // a syntax error, then fix it
        t.type("if true then");
        t.frame(20);
        t.check(ed.codeEditor().errorLine() > 0, "a missing 'end' is reported while typing");
        t.shot("14_syntax_error");
        for (int i = 0; i < 12; ++i) t.type("\b");
        t.frame(20);
        t.check(ed.codeEditor().errorLine() == 0, "the error goes away when fixed");
    }
    clickId("tab:scene");
    t.check(!ed.codeOpen(), "the SCENE tab shows the 3D view again");

    // a script that exercises the rest of the API (added directly, not typed)
    {
        Entity& api = ed.scene.add(Kind::Script);
        api.name = "ApiTest";
        api.source =
            "local c1 = workspace.Crates[\"Crate 1\"]\n"
            "print(\"api crate\", c1.ClassName, c1:IsA(\"BasePart\"), c1.Parent.Name)\n"
            "local n = 0\n"
            "for child in workspace:GetChildren() do n += 1 end\n"
            "print(\"api children\", n > 5)\n"
            "game.Lighting.Preset = \"Night\"\n"
            "print(\"api lighting\", game.Lighting.Preset)\n"
            "workspace.Crates:PivotTo(Vector(0, 5, 0))\n"
            "print(\"api pivot\", math.round(workspace.Crates:GetPivot().Y))\n"
            "local lamp = workspace.Lamp\n"
            "lamp.Brightness = 7\n"
            "print(\"api light\", lamp.Brightness, lamp.Enabled)\n"
            "local conn = game.Update:Connect(function(dt) error(\"should be disconnected\") end)\n"
            "conn:Disconnect()\n"
            "local ticks = 0\n"
            "local tm = every(0.05, function() ticks += 1 end)\n"
            "after(0.3, function() tm:Stop() print(\"api ticks\", ticks >= 4 and ticks <= 7) end)\n"
            "local tmp = new(\"Folder\", workspace)\n"
            "tmp:Destroy()\n"
            "print(\"api destroyed\", workspace:FindFirstChild(\"Folder\") == nil)\n"
            "game.Player.WalkSpeed = 9\n"
            "print(\"api player\", game.Player.WalkSpeed, type(game.Player.Position))\n"
            "print(\"api script\", script.Name, script.Parent == workspace)\n";
    }

    // play mode with scripts
    t.key(plat::KEY_F5);
    t.check(ed.playing && ed.runningScripts() == 3, "all three scripts run in play mode");
    t.frame(60);
    auto outHas = [&](const std::string& x) {
        for (const auto& o : ed.outputLines()) if (o.text.find(x) != std::string::npos) return true;
        return false;
    };
    auto outErr = [&](const std::string& x) {
        for (const auto& o : ed.outputLines()) if (o.error && o.text.find(x) != std::string::npos) return true;
        return false;
    };
    t.check(outHas("Welcome to SLC Engine!"), "print() writes to the Output");
    t.check(outHas("sorted 1,2,3"), "lists and methods work");
    t.check(outHas("timer fired"), "after() timers fire");
    t.check(outHas("updates: 30"), "game.Update runs every frame");
    t.check(outErr("'nothing' is not defined"), "runtime errors are reported with the line");
    t.check(outHas("api crate Part true Crates"), "API: children by name, ClassName, IsA, Parent");
    t.check(outHas("api children true"), "API: GetChildren");
    t.check(outHas("api lighting Night") && ed.scene.lighting.preset == 2, "API: Lighting.Preset");
    t.check(outHas("api pivot 5"), "API: PivotTo / GetPivot on a Model");
    t.check(outHas("api light 7 true"), "API: Light properties");
    t.check(!outErr("should be disconnected"), "API: Disconnect");
    t.check(outHas("api ticks true"), "API: every() and Stop()");
    t.check(outHas("api destroyed true"), "API: new() and Destroy()");
    t.check(outHas("api player 9 vector") && ed.playerState().walkSpeed == 9, "API: Player properties");
    t.check(outHas("api script ApiTest true"), "API: script and script.Parent");
    int box = findName("Scripted Box");
    t.check(box && ed.scene.find(box)->live, "new() creates a part in Workspace");
    int spares = 0;
    for (const Entity& e : ed.scene.entities) if (e.name == "Spare Crate") ++spares;
    ed.teleportPlayer({4, 2.05f, -6});
    t.frame(10);
    int spares2 = 0, liveCrates = 0;
    for (const Entity& e : ed.scene.entities) if (e.name == "Spare Crate") { ++spares2; if (e.live) ++liveCrates; }
    t.check(spares2 == spares + 1 && liveCrates == 1, "Touched + Clone() brought a crate from GameStorage");
    t.shot("15_play_scripts");
    t.key(plat::KEY_ESC);
    t.check(!findName("Scripted Box"), "objects made by scripts disappear after play");
    t.frame(2);
    t.shot("16_output");

    // play mode
    size_t beforePlay = ed.scene.entities.size();
    t.key(plat::KEY_F5);
    t.check(ed.playing, "F5 started the game");
    t.frame(30);
    t.shot("11_play_start");
    t.in.down[plat::KEY_W] = true;
    t.frame(100);
    t.in.down[plat::KEY_W] = false;
    t.frame(20);
    const Player& p = ed.playerState();
    std::printf("  player: %.2f %.2f %.2f\n", p.pos.x, p.pos.y, p.pos.z);
    t.check(p.pos.z < 4.0f, "player walked forward");
    t.shot("12_play_walk");
    t.key(plat::KEY_ESC);
    t.check(!ed.playing && ed.scene.entities.size() == beforePlay, "Esc returned to the editor and the scene is intact");
    {
        // game:Quit() ends a test (in a built game it closes the program)
        Entity& q = ed.scene.add(Kind::Script, Shape::Cube);
        q.source = "game:Quit()";
        int qid = q.id;
        t.key(plat::KEY_F5);
        t.frame(3);
        t.check(!ed.playing, "game:Quit() ends the test");
        ed.scene.removeTree(qid);
    }

    std::remove("test_scene.slc");

    // ---------------- 0.7: sounds, physics, GUI
    std::printf("sounds, physics, gui\n");
    ed.loadOrDefault();
    ed.scene.makeDefault();
    t.frame(2);
    {
        // sound files and the mixer
        std::error_code mk;
        std::filesystem::create_directories(std::filesystem::u8path(dir), mk);
        writeTestWav(dir + "/beep.wav", 0.3f, 440);
        t.check(std::fabs(audio::length(dir + "/beep.wav") - 0.3f) < 0.01f, "WAV file loads with the right length");
        t.check(!audio::loadError(dir + "/missing.ogg").empty(), "a missing sound reports an error");
        int v = audio::play(dir + "/beep.wav", 1.0f, 1.0f, false);
        std::vector<short> buf(2048 * 2);
        audio::mixFrames(buf.data(), 2048);
        int peak = 0;
        for (short x : buf) peak = std::max(peak, std::abs((int)x));
        t.check(v != 0 && peak > 3000, "the mixer plays the sound");
        audio::stop(v);
        t.check(!audio::isPlaying(v), "stop() stops it");

        // import: a Sound object is created
        ed.clearSelection();
        ed.importFiles({dir + "/beep.wav"});
        int snd = findName("beep");
        const Entity* se = ed.scene.find(snd);
        t.check(se && se->kind == Kind::Sound && se->audio == "assets/sounds/beep.wav" && se->parent == WORKSPACE,
                "importing a .wav makes a Sound in Workspace");
        if (!se) { std::printf("Test finished: %d failures (stopped early)\n", t.fails + 1); return t.fails + 1; }
        ed.scene.find(snd)->autoplay = true;
        // a 3D sound inside the platform
        ed.select(findName("Platform"));
        t.frame(2);
        insertVia("SOUND");
        const Entity* s3 = ed.scene.find(ed.primary());
        t.check(s3 && s3->kind == Kind::Sound && s3->parent == findName("Platform"), "a Sound inserted with a part selected goes inside it (3D)");
        t.shot("22_sound_properties");
    }
    {
        // GUI: insert, nest, drag
        ed.select(GUI_SERVICE);
        t.frame(2);
        insertVia("FRAME");
        int frame = ed.primary();
        t.check(ed.scene.find(frame) && ed.scene.find(frame)->parent == GUI_SERVICE, "FRAME goes into GUI");
        insertVia("BUTTON");
        int btn = ed.primary();
        t.check(ed.scene.find(btn) && ed.scene.find(btn)->parent == frame, "BUTTON with a frame selected goes inside the frame");
        ed.scene.find(btn)->name = "PlayButton";
        ed.scene.find(btn)->text = "Click me";
        ed.scene.find(btn)->gpos = {0.5f, 0, 1, -16};
        ed.scene.find(btn)->anchor = {0.5f, 1, 0};
        ed.select(frame);
        t.frame(1);
        insertVia("LABEL");
        int lbl = ed.primary();
        ed.scene.find(lbl)->name = "Status";
        ed.scene.find(lbl)->text = "Hello GUI";
        ed.scene.find(lbl)->gpos = {0.5f, 0, 0, 14};
        ed.scene.find(lbl)->anchor = {0.5f, 0, 0};
        t.frame(2);
        gui::Rect fr = ed.guiState().rects.count(frame) ? ed.guiState().rects.at(frame) : gui::Rect{};
        float ox = ed.scene.find(frame)->gpos.ox;
        t.drag(fr.x + 5, fr.y + fr.h * 0.5f, fr.x + 45, fr.y + fr.h * 0.5f + 30);
        t.check(std::fabs(ed.scene.find(frame)->gpos.ox - (ox + 40)) < 0.5f && ed.primary() == frame, "dragging a frame in the view moves it");
        t.check(!ed.scene.canParent(findName("Ramp 1"), GUI_SERVICE) && !ed.scene.canParent(frame, WORKSPACE), "3D objects stay out of GUI and GUI out of Workspace");

        // layout math: centered element
        Scene ls;
        Entity& c = ls.add(Kind::Frame, Shape::Cube, GUI_SERVICE);
        c.gpos = {0.5f, 0, 0.5f, 0};
        c.gsize = {0, 100, 0.5f, 0};
        c.anchor = {0.5f, 0.5f, 0};
        int cid = c.id;
        Entity& k = ls.add(Kind::TextLabel, Shape::Cube, cid);
        k.gpos = {1, -10, 0, 0};
        k.gsize = {0, 20, 0, 20};
        gui::Layout L;
        gui::layout(ls, {0, 0, 1000, 500}, L);
        gui::Rect rc = L.rects[cid], rk = L.rects[k.id];
        t.check(rc.x == 450 && rc.y == 125 && rc.w == 100 && rc.h == 250, "GUI layout: scale + offset + anchor");
        t.check(rk.x == 540 && rk.y == 125, "GUI layout: children are placed inside their parent");

        // the save file keeps everything
        std::string a = ed.scene.serialize();
        Scene back;
        back.deserialize(a);
        t.check(back.serialize() == a, "sounds, GUI and Frozen survive saving and loading");
        t.shot("23_gui_editor");

        // physics: an unfrozen crate falls, and the player pushes another
        ed.addObject(Kind::Part, Shape::Cube);
        int fall = ed.primary();
        Entity* fe = ed.scene.find(fall);
        fe->name = "Falling";
        fe->pos = {6, 6, 6};
        fe->frozen = false;
        ed.addObject(Kind::Part, Shape::Cube);
        int push = ed.primary();
        Entity* pe = ed.scene.find(push);
        pe->name = "Pushable";
        pe->pos = {0, 0.5f, 5.5f};
        pe->color = {0.9f, 0.5f, 0.2f};
        pe->frozen = false;

        // a script: button clicks, sound events, physics from code
        ed.addObject(Kind::Script);
        int sc = ed.primary();
        ed.closeScript();
        ed.scene.find(sc)->name = "GuiTest";
        ed.scene.find(sc)->source =
            "local clicks = 0\n"
            "local status = gui:FindFirstChild(\"Status\", true)\n"
            "local button = gui:FindFirstChild(\"PlayButton\", true)\n"
            "button.Clicked:Connect(function()\n"
            "    clicks += 1\n"
            "    status.Text = \"Clicks: \" .. clicks\n"
            "    print(\"clicked \" .. clicks)\n"
            "end)\n"
            "workspace.beep.Ended:Connect(function() print(\"beep ended\") end)\n"
            "print(\"playing: \" .. tostring(workspace.beep.Playing))\n"
            "local score = new(\"TextLabel\")\n"
            "score.Name = \"Score\"\n"
            "score.Text = \"Score: 0\"\n"
            "score.PositionScale = Vector(1, 0, 0)\n"
            "score.AnchorPoint = Vector(1, 0, 0)\n"
            "score.Position = Vector(-20, 20, 0)\n"
            "score.TextAlign = \"Right\"\n"
            "score.Parent = gui\n"
            "local ball = new(\"Part\", workspace)\n"
            "ball.Name = \"Thrown\"\n"
            "ball.Shape = \"Sphere\"\n"
            "ball.Position = Vector(-6, 3, 4)\n"
            "ball.Frozen = false\n"
            "ball:ApplyImpulse(Vector(0, 0, -4) * ball.Mass)\n"
            "print(\"mass \" .. ball.Mass)\n";
        auto printed = [&](const std::string& what) {
            for (const auto& o : ed.outputLines()) if (o.text.find(what) != std::string::npos) return true;
            return false;
        };
        t.key(plat::KEY_F5);
        t.check(ed.playing && printed("playing: true"), "Autoplay sounds start with the game");
        t.check(findName("Score") && ed.scene.find(findName("Score"))->parent == GUI_SERVICE, "scripts create GUI elements with new()");
        t.frame(170);
        const Entity* f2 = ed.scene.find(fall);
        std::printf("  falling crate: y=%.3f asleep=%d v=%.3f w=%.3f rot=%.1f %.1f %.1f\n", f2->pos.y, f2->asleep ? 1 : 0, length(f2->vel), length(f2->angVel), f2->rot.x, f2->rot.y, f2->rot.z);
        t.check(std::fabs(f2->pos.y - 0.5f) < 0.02f && f2->asleep, "an unfrozen crate fell onto the ground and came to rest");
        const Entity* th = ed.scene.find(findName("Thrown"));
        t.check(th && th->pos.z < 3.5f && th->pos.y < 1.0f, "ApplyImpulse threw a part");
        std::this_thread::sleep_for(std::chrono::milliseconds(450));
        t.frame(2);
        t.check(printed("beep ended"), "Sound.Ended fires when the sound finishes");

        // walk into the pushable crate
        float z0 = ed.scene.find(push)->pos.z;
        t.in.down[plat::KEY_W] = true;
        t.frame(70);
        t.in.down[plat::KEY_W] = false;
        t.frame(30);
        std::printf("  pushed crate: z %.2f -> %.2f\n", z0, ed.scene.find(push)->pos.z);
        t.check(ed.scene.find(push)->pos.z < z0 - 1.0f, "the player pushes an unfrozen crate");
        t.check(ed.scene.find(fall)->pos.y > 0.4f, "frozen objects still hold unfrozen ones");

        // free the mouse with Alt and click the button
        t.in.down[plat::KEY_ALT] = true;
        t.frame(2);
        t.check(ed.mouseIsFree(), "holding Alt frees the mouse");
        gui::Rect br = ed.guiState().rects.count(btn) ? ed.guiState().rects.at(btn) : gui::Rect{};
        t.click(br.x + br.w * 0.5f, br.y + br.h * 0.5f);
        t.click(br.x + br.w * 0.5f, br.y + br.h * 0.5f);
        t.frame(2);
        t.check(printed("clicked 2") && ed.scene.find(lbl)->text == "Clicks: 2", "TextButton.Clicked runs the script");
        t.move(br.x + br.w * 0.5f, br.y + br.h * 0.5f);
        t.shot("24_play_gui");
        t.in.down[plat::KEY_ALT] = false;
        t.frame(2);
        t.check(!ed.mouseIsFree(), "releasing Alt locks the mouse again");
        t.key(plat::KEY_ESC);
        t.check(!ed.playing && !findName("Score") && ed.scene.find(fall)->pos.y > 5.9f, "after play everything is back");
        t.check(audio::voiceCount() == 0, "sounds stop with the game");
        // keep the GUI test scene out of the next tests
        ed.scene.makeDefault();
        ed.clearSelection();
    }
    {
        // another program (Claude through MCP) changes the scene file: the editor picks it up
        ed.fileName = "live_test";
        ed.scene.makeDefault();
        ed.saveScene();
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        Scene other;
        other.load("live_test.slc");
        Entity& added = other.add(Kind::Part, Shape::Sphere);
        added.name = "From Claude";
        other.save("live_test.slc");
        t.frame(40);
        t.check(findName("From Claude") != 0 && !ed.dirty(), "the editor reloads a scene file changed by another program");
        ed.undo();
        t.check(findName("From Claude") == 0, "...and Ctrl+Z takes that change back");
        // with unsaved work in the editor, the file is not loaded over it
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        other.add(Kind::Part, Shape::Cube).name = "Second";
        other.save("live_test.slc");
        t.frame(40);
        t.check(findName("Second") == 0 && ed.dirty(), "unsaved work in the editor is never replaced");
        std::remove("live_test.slc");
        ed.fileName = "test_scene";
        ed.scene.makeDefault();
        ed.markSaved();
    }

    // ---------------- 0.9: Controls, DataSave, effects
    std::printf("controls, datasave, vfx\n");
    {
        auto printed = [&](const std::string& what) {
            for (const auto& o : ed.outputLines()) if (o.text.find(what) != std::string::npos) return true;
            return false;
        };
        ed.fileName = "fx_test";
        ed.scene.makeDefault();
        ed.markSaved();
        ed.clearSelection();
        t.frame(2);
        // an effect from the Insert panel, with a part selected: it sits on the part
        ed.select(findName("Platform"));
        t.frame(1);
        insertVia("EFFECT");
        int fx = ed.primary();
        const Entity* fe = ed.scene.find(fx);
        t.check(fe && fe->kind == Kind::Effect && fe->parent == findName("Platform"), "EFFECT with a part selected goes on the part");
        ed.scene.find(fx)->name = "Fire";
        clickId("fxp1");  // FIRE preset
        t.check(ed.scene.find(fx)->rate == 60 && ed.scene.find(fx)->look == 0, "the FIRE preset sets up the effect");
        t.frame(60);
        int alive = vfx::count(fx);
        std::printf("  particles in the editor preview: %d\n", alive);
        t.check(alive > 20, "the editor shows the effect live");
        t.shot("26_vfx_maker");
        {
            std::string a1 = ed.scene.serialize();
            Scene back;
            back.deserialize(a1);
            t.check(back.serialize() == a1, "effects survive saving and loading");
        }
        // the clear-then-count of Emit
        vfx::clear(fx);
        vfx::emit(*ed.scene.find(fx), 25);
        t.check(vfx::count(fx) == 25, "Emit(25) makes 25 particles");

        // a script using Controls, DataSave and an effect
        DataSave::fileFor("fx_test");
        {
            DataSave wipe;
            wipe.open("fx_test");
            wipe.clear();
            wipe.flush();
        }
        ed.addObject(Kind::Script);
        int sc = ed.primary();
        ed.closeScript();
        ed.scene.find(sc)->source =
            "local plays = DataSave:Add(\"plays\", 1)\n"
            "print(\"plays \" .. plays)\n"
            "DataSave:Set(\"best\", {score = 42, name = \"Bob\", spot = Vector(1, 2, 3)})\n"
            "local fire = workspace.Platform.Fire\n"
            "Controls.DefaultKeys = false\n"
            "Controls.KeyPress:Connect(function(key)\n"
            "    print(\"key \" .. key)\n"
            "    if key == \"E\" then fire:Emit(40) end\n"
            "end)\n"
            "Controls.KeyRelease:Connect(function(key) print(\"released \" .. key) end)\n"
            "Controls.MousePress:Connect(function(button)\n"
            "    local thing = Controls.Target\n"
            "    print(button .. \" click on \" .. (thing and thing.Name or \"nothing\"))\n"
            "end)\n"
            "game.Update:Connect(function()\n"
            "    if Controls:IsDown(\"Q\") then print(\"holding Q\") end\n"
            "end)\n";
        // the Sphere in front of the player start, a little lower: aim at it
        t.key(plat::KEY_F5);
        t.check(ed.playing && printed("plays 1"), "DataSave:Add counts from zero");
        t.key(plat::KEY_E);
        t.check(printed("key E") && printed("released E"), "Controls.KeyPress / KeyRelease");
        t.in.down[plat::KEY_Q] = true;
        t.frame(3);
        t.in.down[plat::KEY_Q] = false;
        t.frame(1);
        t.check(printed("holding Q"), "Controls:IsDown");
        t.in.down[plat::KEY_R] = true; t.in.pressed[plat::KEY_R] = true;
        float zBefore = ed.playerState().pos.z;
        t.frame(1);
        t.in.down[plat::KEY_R] = false;
        t.frame(1);
        ed.teleportPlayer({0, 0.0f, 0});
        t.frame(2);
        t.check(printed("key R"), "DefaultKeys = false gives R to the script");
        (void)zBefore;
        // look at the sphere (0, 1.5, -8) and click
        ed.teleportPlayer({0, 0, 0});
        t.frame(2);
        t.in.mouseDown[0] = true; t.in.mousePressed[0] = true; t.frame(1);
        t.in.mouseDown[0] = false; t.in.mouseReleased[0] = true; t.frame(1);
        bool clicked = false;
        for (const auto& o : ed.outputLines()) if (o.text.find("Left click on") != std::string::npos) { clicked = true; std::printf("  %s\n", o.text.c_str()); }
        t.check(clicked, "Controls.MousePress with Controls.Target");
        t.check(vfx::count(findName("Fire")) > 0, "effects run in the game");
        t.shot("27_play_fire");
        t.key(plat::KEY_ESC);
        // play again: the save remembers
        t.key(plat::KEY_F5);
        t.check(printed("plays 2"), "DataSave remembers between plays");
        t.key(plat::KEY_ESC);
        {
            DataSave check;
            check.open("fx_test");
            const json::Value* best = check.get("best");
            t.check(best && best->get("score").num() == 42 && best->get("spot").get("$vector").arr.size() == 3,
                    "lists, maps and vectors are saved");
            check.clear();
            check.flush();
        }
        ed.fileName = "test_scene";
        ed.scene.makeDefault();
        ed.markSaved();
        ed.clearSelection();
    }

    // ---------------- 0.10: TEST HERE, rewind, live code, keeping changes
    std::printf("test here, rewind, live code, keep\n");
    {
        auto printed = [&](const std::string& what) {
            for (const auto& o : ed.outputLines()) if (o.text.find(what) != std::string::npos) return true;
            return false;
        };
        ed.fileName = "rewind_test";
        ed.scene.makeDefault();
        ed.markSaved();
        ed.clearSelection();
        t.frame(2);
        // TEST HERE: the player starts on the platform under the camera
        ed.edCam.pos = {4, 6, -6};
        ed.edCam.yaw = 1.0f;
        ed.edCam.pitch = -0.3f;
        t.frame(1);
        clickId("playmenu");
        t.check(ed.menuOpen(), "the arrow next to TEST opens its menu");
        t.shot("27b_test_menu");
        clickId("menu:TEST HERE");
        t.frame(2);
        const Player& pl = ed.playerState();
        std::printf("  test here: player at %.2f %.2f %.2f\n", pl.pos.x, pl.pos.y, pl.pos.z);
        t.check(ed.playing && std::fabs(pl.pos.x - 4) < 0.05f && std::fabs(pl.pos.z + 6) < 0.05f && std::fabs(pl.pos.y - 2.0f) < 0.1f,
                "TEST HERE starts the player under the editor camera");
        t.key(plat::KEY_ESC);

        // a script that moves a box: rewind and keep a moment
        ed.addObject(Kind::Part, Shape::Cube);
        int box = ed.primary();
        ed.scene.find(box)->name = "Mover";
        ed.scene.find(box)->pos = {-6, 0.5f, 3};
        ed.scene.find(box)->color = {0.3f, 0.6f, 1};
        ed.addObject(Kind::Script);
        int sc = ed.primary();
        ed.closeScript();
        ed.scene.find(sc)->name = "Move";
        ed.scene.find(sc)->source =
            "local box = workspace.Mover\n"
            "game.Update:Connect(function(dt)\n"
            "    box.Position = box.Position + Vector(0, dt * 3, 0)\n"
            "end)\n"
            "every(0.5, function() print(\"tick v1\") end)\n";
        ed.markSaved();
        ed.clearSelection();
        t.key(plat::KEY_F5);
        t.frame(90);
        float yNow = ed.scene.find(box)->pos.y;
        t.key(plat::KEY_F1);
        t.check(ed.isRewinding() && ed.testTimeline().count() > 30, "F1 pauses the test into rewind");
        ed.scrubTo(0);
        t.frame(2);
        float yStart = ed.scene.find(box)->pos.y;
        int mid = ed.testTimeline().count() / 2;
        ed.scrubTo(mid);
        t.frame(2);
        float yMid = ed.scene.find(box)->pos.y;
        std::printf("  mover: start %.2f, middle %.2f, now %.2f\n", yStart, yMid, yNow);
        t.check(yStart < 0.7f && yMid > yStart + 0.5f && yMid < yNow - 0.5f, "the timeline shows the world at any moment");
        ed.setRewindSelection(box);
        t.move(800, 400);
        t.shot("28_rewind");
        clickId("rw_keep");
        t.frame(2);
        t.check(!ed.playing && std::fabs(ed.scene.find(box)->pos.y - yMid) < 0.01f, "KEEP THIS MOMENT puts that world into the editor");
        ed.undo();
        t.check(std::fabs(ed.scene.find(box)->pos.y - 0.5f) < 0.01f, "...and Ctrl+Z takes it back");

        // live code: change the script while the game runs
        t.key(plat::KEY_F5);
        t.frame(40);
        t.check(printed("tick v1"), "the old code runs");
        t.key(plat::KEY_F2);
        t.check(ed.liveCodeOpen(), "F2 opens the live code editor");
        ed.openLiveCode(sc);   // its tab
        ed.codeEditorMut().setText(
            "local box = workspace.Mover\n"
            "game.Update:Connect(function(dt)\n"
            "    box.Position = box.Position - Vector(0, dt * 3, 0)\n"
            "end)\n"
            "every(0.5, function() print(\"tick v2\") end)\n");
        t.shot("29_live_code");
        t.in.down[plat::KEY_CTRL] = true; t.in.pressed[plat::KEY_S] = true; t.frame(1);
        t.in.down[plat::KEY_CTRL] = false; t.frame(1);
        size_t before = ed.outputLines().size();
        float y1 = ed.scene.find(box)->pos.y;
        t.frame(40);
        bool v1after = false, v2after = false;
        for (size_t i = before; i < ed.outputLines().size(); ++i) {
            if (ed.outputLines()[i].text.find("tick v1") != std::string::npos) v1after = true;
            if (ed.outputLines()[i].text.find("tick v2") != std::string::npos) v2after = true;
        }
        t.check(printed("Move reloaded") && v2after && !v1after && ed.scene.find(box)->pos.y < y1,
                "Ctrl+S runs the new code at once, and the old code stops");
        t.key(plat::KEY_ESC);   // closes the code editor
        t.check(ed.playing && !ed.liveCodeOpen(), "Esc closes the live code editor first");
        t.key(plat::KEY_ESC);
        t.check(ed.scene.find(sc)->source.find("tick v2") != std::string::npos, "the new code stays after the test");

        // keeping what a test changed
        t.check(ed.keepOffered() && ed.keepChangeCount() >= 1, "after a test, the editor offers to keep the changes");
        t.frame(2);
        t.shot("30_keep_banner");
        float yEnd = 0;
        // the world at the end of the test is in the offer; keep it
        clickId("keep_all");
        yEnd = ed.scene.find(box)->pos.y;
        std::printf("  box kept at y=%.2f\n", yEnd);
        t.check(!ed.keepOffered() && std::fabs(yEnd - 0.5f) > 0.05f, "KEEP ALL keeps the box where the test left it");
        t.check(findName("Sphere 1") && std::fabs(ed.scene.find(findName("Sphere 1"))->pos.y - 1.5f) < 0.01f,
                "animated objects (bob, spin) are not kept in their play position");
        ed.undo();
        t.check(std::fabs(ed.scene.find(box)->pos.y - 0.5f) < 0.01f, "Ctrl+Z undoes keeping");
        std::remove("rewind_test.slc");
        ed.fileName = "test_scene";
        ed.scene.makeDefault();
        ed.markSaved();
        ed.clearSelection();
    }

    // ---------------- 0.12: animations, the animator, glTF import
    std::printf("animations\n");
    {
        ed.scene.makeDefault();
        ed.markSaved();
        ed.clearSelection();
        t.frame(2);
        insertVia("ANIMATION");
        t.check(ed.animatorOpen() == 0, "ANIMATION needs something selected to animate");
        int plat = findName("Platform");
        ed.select(plat);
        insertVia("ANIMATION");
        int an = ed.animatorOpen();
        const Entity* ae = ed.scene.find(an);
        t.check(an && ae && ae->kind == Kind::Animation && ae->parent == plat, "ANIMATION goes into the selected part and opens the animator");
        vec3 rest = ed.scene.find(plat)->pos;
        // at 1 s, move the platform up and turn it: a key appears by itself
        ed.select(plat);
        ed.setAnimatorTime(1.0f);
        t.frame(1);
        ed.scene.find(plat)->pos.y += 3;
        ed.scene.find(plat)->rot.y += 90;
        t.frame(2);
        ae = ed.scene.find(an);
        t.check(ae->tracks.size() == 1 && ae->tracks[0].target.empty() && ae->tracks[0].keys.size() == 2,
                "moving an object makes a key at the playhead (and one at 0 for its rest pose)");
        ed.setAnimatorTime(0.5f);
        t.frame(1);
        const Entity* pe = ed.scene.find(plat);
        std::printf("  at 0.5 s: y=%.3f rotY=%.2f\n", pe->pos.y, pe->rot.y);
        t.check(std::fabs(pe->pos.y - (rest.y + 1.5f)) < 0.01f && std::fabs(pe->rot.y - 45) < 0.5f, "between keys it moves smoothly");
        {
            Scene c;
            c.deserialize(ed.sceneText());
            const Entity* cp = c.find(plat);
            const Entity* ca = c.find(an);
            t.check(cp && std::fabs(cp->pos.y - rest.y) < 0.001f, "the scene saves objects at their rest pose while animating");
            t.check(ca && ca->tracks.size() == 1 && ca->tracks[0].keys.size() == 2 && std::fabs(ca->tracks[0].keys[1].t - 1) < 0.001f &&
                    std::fabs(ca->tracks[0].keys[1].dpos.y - 3) < 0.001f, "keys are saved and loaded");
        }
        ed.setAnimatorTime(1.0f);
        ed.select(plat);
        t.key(plat::KEY_F);
        t.frame(2);
        t.shot("41_animator");
        // ease: JUMP at 0 s
        ed.setAnimatorTime(0);
        t.frame(1);
        clickId("an_ease");   // SMOOTH -> JUMP
        ed.setAnimatorTime(0.9f);
        t.frame(1);
        t.check(std::fabs(ed.scene.find(plat)->pos.y - rest.y) < 0.01f, "EASE: JUMP stays until the next key");
        ed.setAnimatorTime(0);
        t.frame(1);
        clickId("an_ease");   // JUMP -> LINEAR
        clickId("an_ease");   // LINEAR -> SMOOTH
        // Ctrl+Z undoes a key
        size_t before = ed.scene.find(an)->tracks[0].keys.size();
        ed.setAnimatorTime(2.0f);
        t.frame(1);
        clickId("an_key");
        t.frame(2);
        t.check(ed.scene.find(an)->tracks[0].keys.size() == before + 1 && ed.scene.find(an)->length >= 2.0f - 0.001f, "+ KEY adds a key");
        ed.undo();
        t.frame(2);
        t.check(ed.scene.find(an)->tracks[0].keys.size() == before && ed.animatorOpen() == an, "Ctrl+Z removes it, the animator stays open");
        // preview
        ed.setAnimatorTime(0);
        clickId("an_play");
        t.frame(30);
        float yPrev = ed.scene.find(plat)->pos.y;
        t.check(yPrev > rest.y + 0.3f, "> PLAY previews the animation in the editor");
        clickId("an_play");
        clickId("an_close");
        t.check(ed.animatorOpen() == 0 && std::fabs(ed.scene.find(plat)->pos.y - rest.y) < 0.001f, "closing the animator puts the objects back");

        // in a test: Autoplay, a script with Finished, and nothing is offered to keep
        ed.scene.find(an)->autoplay = true;
        ed.scene.find(an)->looped = false;
        ed.scene.find(an)->length = 1.0f;
        ed.scene.find(an)->name = "Lift";
        Entity& sc = ed.scene.add(Kind::Script, Shape::Cube, plat);
        sc.source = "local lift = script.Parent.Lift\nlift.Finished:Connect(function()\n  print(\"lift done at \" .. math.floor(lift.Time))\n  lift.Speed = 2\nend)\n";
        t.key(plat::KEY_F5);
        t.frame(30);
        float yMid = ed.scene.find(plat)->pos.y;
        t.frame(50);
        std::printf("  test: y=%.2f after 0.5 s, %.2f after 1.3 s\n", yMid, ed.scene.find(plat)->pos.y);
        t.check(yMid > rest.y + 0.5f && yMid < rest.y + 3 && std::fabs(ed.scene.find(plat)->pos.y - (rest.y + 3)) < 0.01f,
                "Autoplay plays it in a test");
        bool done = false;
        for (const auto& o : ed.outputLines()) { if (o.text.find("lift done at 1") != std::string::npos) done = true; }
        t.check(done, "anim.Finished fires at the end");
        t.key(plat::KEY_ESC);
        t.frame(2);
        t.check(!ed.playing && std::fabs(ed.scene.find(plat)->pos.y - rest.y) < 0.001f && !ed.keepOffered(),
                "after the test the platform is back; its movement is not offered to keep");

        // glTF from Blender: a Base with a Door inside it, the Base turns 90 degrees in 2 s
        {
            std::vector<float> P = {-0.5f,-0.5f,-0.5f, 0.5f,-0.5f,-0.5f, 0.5f,0.5f,-0.5f, -0.5f,0.5f,-0.5f,
                                    -0.5f,-0.5f,0.5f, 0.5f,-0.5f,0.5f, 0.5f,0.5f,0.5f, -0.5f,0.5f,0.5f};
            std::vector<unsigned short> I = {0,2,1, 0,3,2, 4,5,6, 4,6,7, 0,1,5, 0,5,4, 3,7,6, 3,6,2, 0,4,7, 0,7,3, 1,2,6, 1,6,5};
            std::vector<float> T = {0, 2};
            float h = 0.70710678f;
            std::vector<float> R = {0, 0, 0, 1, 0, h, 0, h};
            std::string bin;
            auto put = [&](const void* d, size_t n) { bin.append((const char*)d, n); while (bin.size() % 4) bin.push_back(0); };
            size_t oP = bin.size(); put(P.data(), P.size() * 4);
            size_t oI = bin.size(); put(I.data(), I.size() * 2);
            size_t oT = bin.size(); put(T.data(), T.size() * 4);
            size_t oR = bin.size(); put(R.data(), R.size() * 4);
            char js[3000];
            std::snprintf(js, sizeof(js),
                "{\"asset\":{\"version\":\"2.0\"},\"scene\":0,\"scenes\":[{\"nodes\":[0]}],"
                "\"nodes\":[{\"name\":\"Base\",\"mesh\":0,\"translation\":[0,0.5,0],\"children\":[1]},{\"name\":\"Door\",\"mesh\":0,\"translation\":[1.5,0,0],\"scale\":[1,2,0.2]}],"
                "\"meshes\":[{\"name\":\"Cube\",\"primitives\":[{\"attributes\":{\"POSITION\":0},\"indices\":1,\"material\":0}]}],"
                "\"materials\":[{\"pbrMetallicRoughness\":{\"baseColorFactor\":[0.9,0.4,0.2,1]}}],"
                "\"buffers\":[{\"byteLength\":%zu}],"
                "\"bufferViews\":[{\"buffer\":0,\"byteOffset\":%zu,\"byteLength\":96},{\"buffer\":0,\"byteOffset\":%zu,\"byteLength\":72},"
                "{\"buffer\":0,\"byteOffset\":%zu,\"byteLength\":8},{\"buffer\":0,\"byteOffset\":%zu,\"byteLength\":32}],"
                "\"accessors\":[{\"bufferView\":0,\"componentType\":5126,\"count\":8,\"type\":\"VEC3\",\"min\":[-0.5,-0.5,-0.5],\"max\":[0.5,0.5,0.5]},"
                "{\"bufferView\":1,\"componentType\":5123,\"count\":36,\"type\":\"SCALAR\"},"
                "{\"bufferView\":2,\"componentType\":5126,\"count\":2,\"type\":\"SCALAR\",\"min\":[0],\"max\":[2]},"
                "{\"bufferView\":3,\"componentType\":5126,\"count\":2,\"type\":\"VEC4\"}],"
                "\"animations\":[{\"name\":\"Open\",\"channels\":[{\"sampler\":0,\"target\":{\"node\":0,\"path\":\"rotation\"}}],"
                "\"samplers\":[{\"input\":2,\"output\":3,\"interpolation\":\"LINEAR\"}]}]}",
                bin.size(), oP, oI, oT, oR);
            std::string j = js;
            while (j.size() % 4) j.push_back(' ');
            std::string glb = "glTF";
            auto u32 = [&](std::string& o, unsigned v) { o.append((const char*)&v, 4); };
            u32(glb, 2);
            u32(glb, (unsigned)(12 + 8 + j.size() + 8 + bin.size()));
            u32(glb, (unsigned)j.size()); u32(glb, 0x4E4F534A); glb += j;
            u32(glb, (unsigned)bin.size()); u32(glb, 0x004E4942); glb += bin;
            std::ofstream(dir + "/gate.glb", std::ios::binary) << glb;
        }
        ed.clearSelection();
        ed.importFiles({dir + "/gate.glb"});
        int gate = findName("gate");
        int base = findName("Base"), door = findName("Door"), open = findName("Open");
        const Entity* de = ed.scene.find(door);
        const Entity* oe = ed.scene.find(open);
        std::printf("  gate=%d base=%d door=%d open=%d\n", gate, base, door, open);
        if (oe) std::printf("  anim parent=%d auto=%d loop=%d len=%.2f tracks=%zu\n", oe->parent, oe->autoplay, oe->looped, oe->length, oe->tracks.size());
        t.check(gate && ed.scene.find(gate)->kind == Kind::Model && base && door && ed.scene.find(door)->parent == gate &&
                ed.scene.find(base)->kind == Kind::MeshPart, ".glb import: a Model with a MeshPart per object");
        t.check(oe && oe->kind == Kind::Animation && oe->parent == gate && oe->autoplay && oe->looped && std::fabs(oe->length - 2) < 0.01f &&
                oe->tracks.size() == 2, ".glb import: the animation becomes an Animation object");
        t.check(de && std::fabs(de->scale.y - 2) < 0.001f && std::fabs(ed.scene.find(base)->color.x - 1) < 0.01f &&
                assets::model(de->mesh)->ok && std::fabs(assets::model(de->mesh)->parts[0].color.x - 0.9f) < 0.01f,
                ".glb import: sizes and material colors");
        vec3 doorRest = de->pos;
        ed.openAnimator(open);
        ed.setAnimatorTime(2.0f);
        t.frame(2);
        de = ed.scene.find(door);
        vec3 moved = de->pos - doorRest;
        std::printf("  door moved (%.2f %.2f %.2f), rot y %.1f\n", moved.x, moved.y, moved.z, de->rot.y);
        // +90 degrees about Y turns +X to -Z; the engine's Rotation Y turns the other way round
        t.check(std::fabs(moved.x + 1.5f) < 0.02f && std::fabs(moved.z + 1.5f) < 0.02f && std::fabs(std::fabs(de->rot.y) - 90) < 0.5f,
                "children of an animated object move with it (baked from the hierarchy)");
        t.check(oe->tracks[0].keys.size() == 2, "a steady turn is stored as just two keys");
        ed.setAnimatorTime(1.0f);
        ed.select(gate);
        t.key(plat::KEY_F);
        ed.select(door);
        t.frame(2);
        t.shot("42_gltf_animator");
        ed.closeAnimator();
        ed.scene.makeDefault();
        ed.markSaved();
        ed.clearSelection();
        t.frame(2);
    }

    // ---------------- 0.13: multiplayer
    std::printf("multiplayer\n");
    {
        uint32_t ip; uint16_t port;
        t.check(net::decodeCode(net::encodeCode(0xC0A8010A, 47801), ip, port) && ip == 0xC0A8010A && port == 47801 &&
                net::parseTarget("192.168.1.10:47802", ip, port) && port == 47802 && net::parseTarget(net::encodeCode(0x7F000001, 47805), ip, port) &&
                ip == 0x7F000001 && !net::parseTarget("hello", ip, port), "game codes and addresses");
        theme::setPlayerName("Hosty");
        ed.scene.makeMultiplayer();
        ed.markSaved();
        ed.clearSelection();
        const Entity* lift = ed.scene.find(findName("Lift"));
        t.check(findName("Gems") && findName("Gem 6") && findName("Scoreboard") && findName("Multiplayer") && lift &&
                ed.scene.find(findName("Up and down"))->autoplay, "the Multiplayer Test template");
        t.check(ed.hostGame() && ed.playing && ed.mp.isHost() && ed.mp.code().size() == 11, "HOST GAME starts a test others can join");
        int hostPort = ed.mp.port();
        std::printf("  hosting on port %d, code %s\n", hostPort, ed.mp.code().c_str());
        // the game browser finds it
        net::Browser br;
        br.refresh();
        for (int i = 0; i < 40 && br.games.empty(); ++i) { br.update(1 / 60.0f); t.frame(); }
        t.check(!br.games.empty() && br.games[0].host == "Hosty" && br.games[0].port == hostPort, "the game browser lists the game");
        // a second player joins over the network
        net::Session cl;
        cl.join("127.0.0.1:" + std::to_string(hostPort), "Tester");
        for (int i = 0; i < 300 && cl.state() != net::State::Joined && cl.state() != net::State::Failed; ++i) { cl.update(1 / 60.0f); t.frame(); }
        t.check(cl.state() == net::State::Joined && cl.myId() == 2, "a player joins with the address");
        Scene got;
        t.check(got.deserialize(cl.scene()) && got.entities.size() == ed.playBackupScene().entities.size(), "...and gets the host's world");
        // the joined player stands in front of the host
        for (int i = 0; i < 40; ++i) { cl.setMine({1.5f, 0, 4}, 3.14159f, 0, false); cl.update(1 / 60.0f); t.frame(); }
        t.check(ed.mp.others().size() == 1 && ed.mp.others()[0].name == "Tester" && std::fabs(ed.mp.others()[0].pos.z - 4) < 0.01f,
                "the host sees the other player move");
        t.check(cl.others().size() == 1 && cl.others()[0].name == "Hosty", "the other player sees the host");
        bool joinedMsg = false;
        for (const auto& o : ed.outputLines()) if (o.text.find("Tester joined the game") != std::string::npos) joinedMsg = true;
        t.check(joinedMsg, "the Output says who joined");
        // the template's script: the host tells the new player the state; a gem taken by the other player goes for everyone
        bool state = false;
        for (int i = 0; i < 30; ++i) { cl.update(1 / 60.0f); t.frame(); }
        for (const net::Message& m : cl.inbox) if (m.name == "state" && m.from == 1) state = true;
        t.check(state, "scripts send messages (the host sent the game state)");
        cl.inbox.clear();
        cl.send("take", "\"Gem 2\"");
        for (int i = 0; i < 30; ++i) { cl.update(1 / 60.0f); t.frame(); }
        const Entity* board = ed.scene.find(findName("Scoreboard"));
        std::printf("  scoreboard: %s\n", board ? board->text.c_str() : "?");
        t.check(!findName("Gem 2") && board && board->text.find("Tester: 1") != std::string::npos &&
                board->text.find("Hosty: 0") != std::string::npos, "a message from the other player runs the host's script (gem taken, score)");
        for (int i = 0; i < 20; ++i) { cl.setMine({1.5f, 0, 4}, 3.14159f, 0, false); cl.update(1 / 60.0f); t.frame(); }
        t.shot("43_mp_host");
        cl.leave();
        for (int i = 0; i < 5; ++i) t.frame();
        bool leftMsg = false;
        for (const auto& o : ed.outputLines()) if (o.text.find("Tester left the game") != std::string::npos) leftMsg = true;
        t.check(ed.mp.others().empty() && leftMsg, "leaving is seen at once");
        t.key(plat::KEY_ESC);
        t.frame(2);
        t.check(!ed.playing && ed.mp.state() == net::State::Off, "ending the test ends the game");

        // joining someone else's game from the editor
        ed.scene.makeDefault();
        ed.markSaved();
        std::string own = ed.scene.serialize();
        Scene mpScene;
        mpScene.makeMultiplayer();
        net::Session hs;
        t.check(hs.host("Friend", "Friend's game", mpScene.serialize()), "a second game to join");
        hs.setMine({-1.5f, 0, 5}, 0, 0, false);
        ed.openJoin();
        for (int i = 0; i < 40; ++i) { hs.update(1 / 60.0f); t.frame(); }
        t.check(ed.joinOpen() && !ed.mpBrowser.games.empty(), "JOIN GAME shows the games on the network");
        t.shot("44_mp_join");
        ed.joinCode = net::encodeCode(0x7F000001, (uint16_t)hs.port());
        clickId("join_go");
        for (int i = 0; i < 300 && !ed.playing; ++i) { hs.update(1 / 60.0f); t.frame(); }
        t.check(ed.playing && ed.joinedGame() && findName("Gems") && findName("Scoreboard"), "JOIN downloads the host's world and starts playing");
        for (int i = 0; i < 60; ++i) { hs.setMine({-1.5f, 0, 5}, 0, 0, false); hs.update(1 / 60.0f); t.frame(); }
        t.check(hs.others().size() == 1 && ed.mp.others().size() == 1 && ed.mp.others()[0].name == "Friend", "both see each other");
        t.shot("45_mp_joined");
        hs.leave();
        for (int i = 0; i < 5; ++i) t.frame();
        t.check(!ed.playing && !ed.joinedGame() && ed.scene.serialize() == own && !ed.keepOffered(),
                "when the host ends the game, the test stops and your own scene is back");
        ed.scene.makeDefault();
        ed.markSaved();
        t.frame(2);
    }

    // ---------------- 0.14: camera, modules and signals, GUI mouse events, TextBox, scrolling, fonts, scenes
    std::printf("game toolkit\n");
    {
        t.check(Renderer::textWidthFont("Hello", 2, 1) > 10 && Renderer::textWidthFont("iii", 2, 1) < Renderer::textWidthFont("MMM", 2, 1) &&
                Renderer::textWidthFont("ŘeŽ", 2, 1) > 5, "smooth fonts: proportional widths, Czech letters");
        {
            auto lines = gui::wrapText("one two three four", Renderer::textWidthFont("one two", 2, 2) + 1, 2, 2);
            t.check(lines.size() >= 2 && lines[0] == "one two", "text wraps by the font's real widths");
        }
        ed.scene.makeBaseplate();
        ed.markSaved();
        ed.clearSelection();
        auto addGui = [&](Kind k, int parent, const char* name, float x, float y, float w, float h) {
            Entity& e = ed.scene.add(k, Shape::Cube, parent);
            e.name = name;
            e.gpos = {0, x, 0, y};
            e.gsize = {0, w, 0, h};
            e.anchor = {};
            return e.id;
        };
        int grid = addGui(Kind::Frame, GUI_SERVICE, "Grid", 100, 100, 300, 300);
        ed.scene.find(grid)->color = {0.15f, 0.16f, 0.2f};
        ed.scene.find(grid)->clipChildren = true;
        int cell = addGui(Kind::Frame, grid, "Cell", 0, 0, 100, 100);
        ed.scene.find(cell)->color = {0.3f, 0.35f, 0.45f};
        ed.scene.find(cell)->border = 2;
        int item = addGui(Kind::Frame, grid, "Item", 20, 20, 60, 120);   // on top (ZIndex), lets the mouse through
        ed.scene.find(item)->color = {0.95f, 0.6f, 0.2f};
        ed.scene.find(item)->zindex = 5;
        ed.scene.find(item)->mousePass = true;
        int under = addGui(Kind::Frame, grid, "Under", 40, 40, 60, 60);    // added later, but ZIndex 0: below the item
        ed.scene.find(under)->color = {0.2f, 0.8f, 0.4f};
        int outside = addGui(Kind::Frame, grid, "Outside", 280, 280, 100, 100);   // half cut off by the grid
        ed.scene.find(outside)->color = {0.8f, 0.3f, 0.3f};
        int rot = addGui(Kind::TextLabel, GUI_SERVICE, "Turned", 600, 180, 200, 40);
        ed.scene.find(rot)->grot = 90;
        ed.scene.find(rot)->bgAlpha = 1;
        ed.scene.find(rot)->text = "TURNED 90";
        int list = addGui(Kind::Frame, GUI_SERVICE, "List", 100, 450, 220, 120);
        ed.scene.find(list)->scrollable = true;
        ed.scene.find(list)->color = {0.12f, 0.12f, 0.15f};
        for (int i = 0; i < 10; ++i) {
            std::string nm = "Row " + std::to_string(i + 1);
            int r = addGui(Kind::TextLabel, list, nm.c_str(), 0, i * 40.0f, 220, 36);
            ed.scene.find(r)->text = "WANTED #" + std::to_string(i + 1) + " - Řezník";
            ed.scene.find(r)->font = 1;
            ed.scene.find(r)->align = 0;
            ed.scene.find(r)->bgAlpha = 0.3f;
            ed.scene.find(r)->color = {0.3f, 0.3f, 0.4f};
        }
        int price = addGui(Kind::TextBox, GUI_SERVICE, "Price", 420, 450, 220, 44);
        ed.scene.find(price)->numbersOnly = true;
        ed.scene.find(price)->placeholder = "Your price";
        ed.scene.find(price)->font = 1;
        const char* fontNames[4] = {"Sans: The quick brown fox", "Bold: Haggle for it!", "Mono: 0123456789 $", "TITLE: THE BORDER"};
        for (int i = 0; i < 4; ++i) {
            std::string nm = "Font " + std::to_string(i + 1);
            int f = addGui(Kind::TextLabel, GUI_SERVICE, nm.c_str(), 900, 100 + i * 60.0f, 600, 50);
            ed.scene.find(f)->text = fontNames[i];
            ed.scene.find(f)->font = i + 1;
            ed.scene.find(f)->textSize = i == 3 ? 4.5f : 3;
            ed.scene.find(f)->align = 0;
        }
        int out = addGui(Kind::TextLabel, GUI_SERVICE, "Out", 420, 520, 400, 40);
        ed.scene.find(out)->text = "";
        // a module with a signal, and the script that uses it
        Entity& mod = ed.scene.add(Kind::Script, Shape::Cube, GAMESTORAGE);
        mod.name = "Inventory";
        mod.module = true;
        mod.source =
            "local inv = {count = 0}\n"
            "inv.changed = Signal()\n"
            "inv.add = function(name)\n"
            "    inv.count = inv.count + 1\n"
            "    inv.changed:Fire(name, inv.count)\n"
            "end\n"
            "print(\"inventory module loaded\")\n"
            "return inv\n";
        Entity& shop = ed.scene.add(Kind::Script, Shape::Cube, WORKSPACE);
        shop.name = "Shop";
        shop.source =
            "local inv = require(game.GameStorage.Inventory)\n"
            "local inv2 = require(game.GameStorage.Inventory)\n"
            "print(\"same module: \" .. tostring(inv == inv2))\n"
            "shared.money = 100\n"
            "inv.changed:Connect(function(name, n) print(\"got \" .. name .. \" \" .. n) end)\n"
            "Camera.Mode = \"Fixed\"\n"
            "Camera.Position = Vector(0, 6, 14)\n"
            "Camera:LookAt(Vector(0, 0, 0))\n"
            "Camera.FieldOfView = 50\n"
            "local cell = gui.Grid.Cell\n"
            "cell.MouseEnter:Connect(function() print(\"enter cell\") end)\n"
            "cell.MouseLeave:Connect(function() print(\"leave cell\") end)\n"
            "cell.MouseDown:Connect(function(x, y) print(\"down at \" .. math.floor(x)) end)\n"
            "cell.MouseUp:Connect(function() print(\"up on cell\") end)\n"
            "cell.Clicked:Connect(function() inv.add(\"gem\") end)\n"
            "gui.Price.Submitted:Connect(function(t) print(\"price \" .. t) end)\n"
            "gui.Price.TextChanged:Connect(function(t) gui.Out.Text = \"typing \" .. t end)\n"
            "Controls.KeyPress:Connect(function(k) if k == \"L\" then game:LoadScene(\"tunnels\", \"Entrance\") end end)\n";
        Entity& other = ed.scene.add(Kind::Script, Shape::Cube, WORKSPACE);
        other.name = "Other";
        other.source = "after(0.1, function() print(\"other sees money \" .. tostring(shared.money)) end)\n";
        // the second scene
        {
            Scene tun;
            tun.makeBaseplate();
            Entity& en = tun.add(Kind::Part, Shape::Cube);
            en.name = "Entrance";
            en.pos = {40, 0.5f, 40};
            en.scale = {4, 1, 4};
            Entity& ts = tun.add(Kind::Script, Shape::Cube);
            ts.name = "Tunnels";
            ts.source = "print(\"in tunnels \" .. tostring(shared.money) .. \" \" .. game.SceneName)\n"
                        "game.Player:LookAt(game.Player.Position + Vector(1, 2.62, 0))\n";
            tun.save((std::filesystem::current_path() / "tunnels.slc").u8string());
        }
        // layout checks (before playing)
        gui::Layout L;
        gui::layout(ed.scene, {0, 0, 1600, 900}, L);
        auto pos = [&](int id) { return std::find(L.order.begin(), L.order.end(), id) - L.order.begin(); };
        t.check(pos(item) > pos(under) && pos(item) > pos(outside), "ZIndex: a higher one draws on top even if added first");
        t.check(gui::hit(ed.scene, L, 150, 150, gui::Hit::Any) == item && gui::hit(ed.scene, L, 150, 150, gui::Hit::Mouse) == under,
                "MousePassThrough lets the mouse reach what is below");
        t.check(gui::hit(ed.scene, L, 395, 395, gui::Hit::Any) == outside && gui::hit(ed.scene, L, 405, 405, gui::Hit::Any) == 0,
                "ClipChildren cuts off what sticks out");
        // turned 90 degrees around its centre (700, 200): now 40 wide, 200 tall
        t.check(gui::hit(ed.scene, L, 700, 280, gui::Hit::Any) == rot && gui::hit(ed.scene, L, 780, 200, gui::Hit::Any) == 0,
                "Rotation turns the element (and where it takes the mouse)");
        t.check(std::fabs(L.nodes.at(list).contentH - 396) < 1, "a scrollable frame knows how tall its content is");

        auto out_has = [&](const std::string& what) {
            for (const auto& o : ed.outputLines()) if (o.text.find(what) != std::string::npos) return true;
            return false;
        };
        t.key(plat::KEY_F5);
        t.frame(12);
        for (const auto& o : ed.outputLines()) if (o.error) std::printf("  error: %s\n", o.text.c_str());
        t.check(out_has("inventory module loaded") && out_has("same module: true"), "require() runs a module once and gives everyone the same value");
        t.check(out_has("other sees money 100"), "shared is the same table in every script");
        const Camera& vc = ed.viewCamera();
        vec3 f = vc.forward();
        t.check(length(vc.pos - vec3(0, 6, 14)) < 0.01f && dot(f, normalize(vec3(0, -6, -14))) > 0.999f && std::fabs(vc.fov - 50 * 3.14159265f / 180) < 0.01f,
                "Camera.Mode = Fixed, Position, LookAt, FieldOfView");
        t.check(ed.mouseIsFree(), "a Fixed camera frees the mouse");
        // the mouse over the cell (through the item), press, release: Enter, Down, Up, Clicked
        t.move(110, 110);
        t.frame(2);
        t.click(110, 110);
        t.frame(3);
        t.check(out_has("enter cell") && out_has("down at 110") && out_has("up on cell"), "MouseEnter, MouseDown and MouseUp on a Frame");
        t.check(out_has("got gem 1"), "Clicked on a Frame, and a Signal fired by a module");
        t.move(500, 300);
        t.frame(2);
        t.check(out_has("leave cell"), "MouseLeave");
        // scrolling the list with the wheel
        t.move(200, 500);
        t.in.wheel = -1;
        t.frame();
        t.in.wheel = 0;
        t.frame();
        t.check(std::fabs(ed.scene.find(list)->scrollY - 40) < 0.01f, "the mouse wheel scrolls a Scrollable frame");
        // typing a price
        t.click(500, 470);
        t.frame(2);
        t.check(ed.guiFocused() == price, "clicking a TextBox starts typing");
        t.type("12a5");
        t.frame(2);
        t.check(ed.scene.find(price)->text == "125" && ed.scene.find(out)->text == "typing 125", "TextBox: NumbersOnly, TextChanged");
        t.shot("46_toolkit_gui");
        bool wasPlaying = ed.playing;
        t.key(plat::KEY_ENTER);
        t.frame(2);
        t.check(out_has("price 125") && ed.guiFocused() == 0 && wasPlaying && ed.playing, "Enter submits (and doesn't stop the test)");
        // Esc while typing stops typing, not the test
        t.click(500, 470);
        t.key(plat::KEY_ESC);
        t.check(ed.playing && ed.guiFocused() == 0, "Esc while typing only stops the typing");
        // another scene
        t.key(plat::KEY_L);
        t.frame(4);
        t.check(out_has("in tunnels 100 tunnels") && findName("Entrance") && !findName("Grid") && ed.switchedScene(),
                "game:LoadScene switches the scene; shared stays");
        t.check(length(ed.playerPos() - vec3(40, 1.0f, 40)) < 0.3f, "...the player starts on the named part");
        vec3 ld = ed.viewCamera().forward();
        t.check(ld.x > 0.5f && ld.y > 0.3f && std::fabs(ld.z) < 0.05f, "Player:LookAt turns the player (the camera is FirstPerson again)");
        t.shot("47_toolkit_tunnels");
        t.key(plat::KEY_ESC);
        t.frame(2);
        t.check(!ed.playing && findName("Grid") && !findName("Entrance") && !ed.keepOffered(), "after the test the first scene is back, nothing to keep");
        std::filesystem::remove(std::filesystem::current_path() / "tunnels.slc");
        ed.scene.makeDefault();
        ed.markSaved();
        ed.clearSelection();
        t.frame(2);
    }

    // ---------------- 0.14.1: fullscreen, test hints
    std::printf("fullscreen\n");
    {
        ed.scene.makeDefault();
        ed.markSaved();
        t.check(!plat::isFullscreen() && !theme::testFullscreen() && theme::showTestHints(), "windowed, hints on by default");
        theme::setTestFullscreen(true);
        t.key(plat::KEY_F5);
        t.frame(2);
        t.check(ed.playing && plat::isFullscreen(), "START TESTS IN FULLSCREEN");
        t.key(plat::KEY_ESC);
        t.frame(2);
        t.check(!ed.playing && !plat::isFullscreen(), "...and back to the window afterwards");
        theme::setTestFullscreen(false);
        Entity& sc = ed.scene.add(Kind::Script, Shape::Cube, WORKSPACE);
        sc.source = "print(\"full before \" .. tostring(game.Fullscreen))\ngame.Fullscreen = true\nprint(\"full after \" .. tostring(game.Fullscreen))\n";
        t.key(plat::KEY_F5);
        t.frame(2);
        bool before = false, after = false;
        for (const auto& o : ed.outputLines()) {
            if (o.text.find("full before false") != std::string::npos) before = true;
            if (o.text.find("full after true") != std::string::npos) after = true;
        }
        t.check(before && after && plat::isFullscreen(), "game.Fullscreen from a script");
        t.key(plat::KEY_ESC);
        t.frame(2);
        t.check(plat::isFullscreen(), "a fullscreen the game chose stays after the test");
        plat::setFullscreen(false);
        t.frame(2);
        // the hints fade after a few seconds; Tab shows them again
        t.key(plat::KEY_F5);
        t.frame(2);
        t.shot("48_hints_start");
        for (int i = 0; i < 380; ++i) t.frame();
        t.shot("49_hints_gone");
        t.in.down[plat::KEY_TAB] = true;
        t.frame(2);
        t.shot("50_hints_tab");
        t.in.down[plat::KEY_TAB] = false;
        t.key(plat::KEY_ESC);
        t.frame(2);
        ed.scene.makeDefault();
        ed.markSaved();
    }

    // ---------------- 0.6: launcher, projects, updates
    std::printf("launcher\n");
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::remove_all(fs::u8path(dir + "/launcher"), ec);
    fs::create_directories(fs::u8path(dir + "/launcher/config"), ec);
    app.library.configDir = dir + "/launcher/config";
    app.library.load();
    app.library.parentDir = dir + "/launcher/SLC Projects";
    app.library.save();
    app.launcher.refresh();
    app.inEditor = false;
    t.draw = [&](const plat::Input& in) { app.step(in, 1.0f / 60.0f, w, h); };
    auto lrect = [&](const std::string& id, UI::Rect& r) {
        bool ok = (app.inEditor ? ed.uiState() : app.launcher.uiState()).rectOf(id, r);
        if (!ok) std::printf("  (no widget %s)\n", id.c_str());
        return ok;
    };
    auto lclick = [&](const std::string& id) {
        UI::Rect r;
        if (lrect(id, r)) t.click(r.x + r.w * 0.5f, r.y + r.h * 0.5f);
        t.frame(2);
    };
    auto typeName = [&](const char* name) {
        t.type(std::string(20, '\b').c_str());
        t.type(name);
    };
    t.move(5, 5);
    t.frame(3);
    t.check(app.launcher.projects().empty(), "launcher starts with no projects");
    t.shot("13_launcher_empty");

    lclick("new_project");
    t.check(app.launcher.newDialogOpen(), "NEW PROJECT opens the dialog");
    typeName("Crystal Run");
    lclick("np_t3");
    t.check(app.launcher.newTemplate == 3, "the PHSX Test template can be chosen");
    t.shot("14a_new_project_phsx");
    lclick("np_t1");
    t.check(app.launcher.newName == "Crystal Run" && app.launcher.newTemplate == 1, "typed the name and chose the Demo template");
    t.shot("14_new_project");
    lclick("np_create");
    t.frame(3);
    t.check(app.inEditor && ed.hasProject && ed.project.name == "Crystal Run", "CREATE made the project and opened it");
    t.check(ed.scene.entities.size() == 14, "the Demo template has the sample level");
    std::string crystalDir = ed.project.folder;
    t.check(fs::exists(fs::u8path(crystalDir + "/project.slcproj")) && fs::exists(fs::u8path(crystalDir + "/main.slc")),
            "the project folder has project.slcproj and main.slc");
    t.check(fs::exists(fs::u8path(crystalDir + "/thumbnail.bmp")), "a thumbnail was made for the launcher");
    {
        // folded groups in the Explorer stay folded when the project is opened again
        int crates = findName("Crates");
        ed.setCollapsed(crates, true);
        t.frame(2);
        ProjectInfo again = ed.project;
        ed.openProject(again);
        t.frame(2);
        t.check(crates && ed.isCollapsed(findName("Crates")) && !ed.isCollapsed(WORKSPACE), "the Explorer remembers folded groups");
        ed.setCollapsed(findName("Crates"), false);
        t.frame(2);
    }
    {
        // BUILD GAME: a folder with the game's program, its data and a zip
        fs::create_directories(fs::u8path(crystalDir + "/assets/textures"));
        std::vector<unsigned char> px(96 * 64 * 4);
        for (int y = 0; y < 64; ++y)
            for (int x = 0; x < 96; ++x) {
                unsigned char* q = &px[(y * 96 + x) * 4];
                bool gem = std::abs(x - 48) + std::abs(y - 32) < 26;
                q[0] = gem ? 90 : 20; q[1] = gem ? 230 : 40; q[2] = gem ? 255 : 70; q[3] = 255;
            }
        std::vector<unsigned char> png = gamebuild::iconPNG(px, 96, 64, 64);
        { std::ofstream f(fs::u8path(crystalDir + "/assets/textures/gem.png"), std::ios::binary); f.write((const char*)png.data(), (std::streamsize)png.size()); }
        lclick("build");
        t.check(ed.buildOpen(), "BUILD opens the build window");
        BuildSettings& b = ed.buildSettings();
        t.check(b.name == "Crystal Run" && b.startScene == "main", "the build starts with the project's name and main scene");
        b.author = "sulcov";
        b.version = "1.2.0";
        b.icon = "assets/textures/gem.png";
        b.description = "Collect every crystal";
        t.frame(3);
        t.shot("15b_build_window");
        lclick("build_go");
        t.frame(3);
        t.shot("15c_build_done");
        std::string gdir = crystalDir + "/Builds/Crystal Run";
#if defined(_WIN32)
        std::string gexe = gdir + "/Crystal Run.exe";
#else
        std::string gexe = gdir + "/Crystal Run";
#endif
        t.check(fs::exists(fs::u8path(gexe)) && fs::exists(fs::u8path(gdir + "/Crystal Run_Data/main.slc")) &&
                    fs::exists(fs::u8path(gdir + "/Crystal Run_Data/assets/textures/gem.png")) && fs::exists(fs::u8path(gdir + "/Crystal Run_Data/icon.png")),
                "the build has the program, the scenes, the assets and the icon");
        json::Value gj;
        {
            std::ifstream f(fs::u8path(gdir + "/Crystal Run_Data/game.json"));
            std::stringstream ss;
            ss << f.rdbuf();
            json::tryParse(ss.str(), gj);
        }
        t.check(gj.get("name").str() == "Crystal Run" && gj.get("author").str() == "sulcov" && gj.get("version").str() == "1.2.0" &&
                    gj.get("startScene").str() == "main", "game.json has the name, author, version and start scene");
        std::vector<std::string> names;
        bool zipOk = gamebuild::readZipNames(crystalDir + "/Builds/Crystal Run-1.2.0.zip", names);
        bool hasExe = false, hasJson = false;
        for (const std::string& n : names) {
            if (n == "Crystal Run/Crystal Run" || n == "Crystal Run/Crystal Run.exe") hasExe = true;
            if (n == "Crystal Run/Crystal Run_Data/game.json") hasJson = true;
        }
        t.check(zipOk && hasExe && hasJson, "the zip has the whole game in one folder");
        t.check(fs::exists(fs::u8path(crystalDir + "/build.json")), "the build settings are kept in the project");
        BuildResult again = ed.buildGameNow();
        t.check(again.ok, "building again replaces the old build");
        lclick("build_close");
        t.check(!ed.buildOpen(), "X closes the build window");
        BuildSettings bad = b;
        bad.startScene = "nothing_here";
        t.check(!gamebuild::build(crystalDir, bad).ok, "a missing start scene stops the build with an error");
        t.check(gamebuild::safeName("My: Game?*") == "My Game" && gamebuild::safeName("...") == "Game", "game names become safe file names");
    }
    ed.addObject(Kind::Part, Shape::Sphere);
    t.frame(3);
    t.shot("15_project_editor");
    t.check(ed.dirty(), "the new sphere is an unsaved change");
    lclick("filemenu"); lclick("menu:BACK TO PROJECTS");
    t.check(ed.savePromptOpen() && app.inEditor, "HOME asks to save the changes first");
    t.shot("16_save_prompt");
    lclick("sp_save");
    t.frame(3);
    t.check(!app.inEditor, "SAVE saved and went back to the launcher");
    {
        Scene check;
        check.load(crystalDir + "/main.slc");
        t.check(check.entities.size() == 15, "the saved scene has the new sphere");
    }

    lclick("new_project");
    typeName("Obby Tower");
    lclick("np_t0");
    lclick("np_create");
    t.frame(3);
    t.check(app.inEditor && ed.scene.entities.size() == 2, "Baseplate template: a floor and a player start");
    t.check(!ed.dirty(), "a new project has no unsaved changes");
    lclick("filemenu"); lclick("menu:BACK TO PROJECTS");
    t.check(!app.inEditor && !ed.savePromptOpen(), "HOME without changes goes straight back");
    t.check(app.launcher.projects().size() == 2, "the launcher lists both projects");
    t.check(app.launcher.projects()[0].name == "Obby Tower", "the newest opened project comes first");

    // an old 0.5 folder (just .slc files) can be opened as a project
    {
        fs::create_directories(fs::u8path(dir + "/launcher/Old Game"), ec);
        Scene old;
        old.makeDefault();
        old.save(dir + "/launcher/Old Game/scene.slc");
        ProjectInfo info;
        t.check(project::adopt(dir + "/launcher/Old Game", info) && info.mainScene == "scene", "an old folder becomes a project");
        app.library.add(info.folder);
        app.library.save();
        app.launcher.refresh();
    }
    app.updater.fake("9.9.0", "## The next update\n\n### Added\n- **Something** new and `useful` for your games.\n- A longer line that goes on and on to show that the notes wrap nicely when they are too long for one line on the screen.\n\n### Fixed\n- A bug.\n");
    t.frame(3);
    t.check(app.updater.state() == Updater::State::Available, "a newer version shows as available");
    t.shot("17_launcher_update");

    // reopen a project from its card (double-click)
    UI::Rect card;
    int crystalCard = 0;
    for (size_t i = 0; i < app.launcher.projects().size(); ++i)
        if (app.launcher.projects()[i].name == "Crystal Run") crystalCard = (int)i;
    if (lrect("card" + std::to_string(crystalCard), card)) {
        t.click(card.x + card.w * 0.5f, card.y + card.h * 0.4f);
        t.click(card.x + card.w * 0.5f, card.y + card.h * 0.4f);
    }
    t.frame(3);
    t.check(app.inEditor && ed.project.name == "Crystal Run" && ed.scene.entities.size() == 15, "double-click reopened Crystal Run with its changes");
    {
        // Claude through MCP: a heartbeat file says it is working on this project
        std::string beat = mcpstatus::folder() + "/999999.json";
        auto writeBeat = [&](int actionId, const std::string& action) {
            json::Value v = json::Value::object();
            v["pid"] = 999999;
            v["time"] = (double)mcpstatus::now();
            v["client"] = "claude-ai";
            v["project"] = ed.project.name;
            v["projectFolder"] = ed.project.folder;
            v["lastAction"] = action;
            v["actionTime"] = (double)mcpstatus::now();
            v["actionId"] = actionId;
            std::ofstream f(beat);
            f << json::dump(v);
        };
        writeBeat(1, "is looking at the scene");
        ed.refreshClaude();
        writeBeat(2, "added #16 Workspace/Tower");
        ed.refreshClaude();
        t.frame(2);
        t.check(ed.claudeState().connected && ed.claudeState().here && ed.claudeState().busy, "the editor sees Claude working on this project");
        UI::Rect br;
        t.check(ed.uiState().rectOf("claude_badge", br) && ed.uiState().rectOf("claude_view_badge", br), "the Claude light is shown");
        t.shot("31_claude_light");
        std::remove(beat.c_str());
        ed.refreshClaude();
        t.check(!ed.claudeState().connected, "no heartbeat: not connected");
        t.frame(2);
        t.check(ed.uiState().rectOf("claude_view_badge", br), "a lost connection shows a red warning");
        t.shot("32_claude_lost");
    }
    lclick("filemenu"); lclick("menu:BACK TO PROJECTS");

    lclick("nav_news");
    t.check(app.launcher.page == Launcher::Page::WhatsNew, "WHAT'S NEW page");
    t.shot("18_whats_new");
    // connecting Claude (the settings file of the Claude desktop app)
    {
        std::string cfgDir = dir + "/launcher/Claude";
        fs::create_directories(fs::u8path(cfgDir), ec);
        std::string cfg = cfgDir + "/claude_desktop_config.json";
        {
            std::ofstream f(cfg);
            f << "{\n  \"globalShortcut\": \"Ctrl+Space\",\n  \"mcpServers\": {\"other\": {\"command\": \"x.exe\"}}\n}\n";
        }
#if defined(_WIN32)
        _putenv_s("SLC_CLAUDE_CONFIG", cfg.c_str());
#else
        setenv("SLC_CLAUDE_CONFIG", cfg.c_str(), 1);
#endif
        lclick("nav_claude");
        t.check(app.launcher.page == Launcher::Page::Claude, "CLAUDE page");
        lclick("claude_connect");
        json::Value v;
        std::ifstream f(cfg);
        std::stringstream ss;
        ss << f.rdbuf();
        bool parsed = json::tryParse(ss.str(), v);
        t.check(parsed && v.get("mcpServers").get("slc-engine").get("command").str() == plat::exePath() &&
                v.get("mcpServers").get("slc-engine").get("args").arr.size() == 1 &&
                v.get("mcpServers").get("other").get("command").str() == "x.exe" && v.get("globalShortcut").str() == "Ctrl+Space",
                "CONNECT adds SLC Engine to Claude's settings and keeps the rest");
        t.frame(2);
        t.shot("25_launcher_claude");
        lclick("claude_disconnect");
        std::ifstream f2(cfg);
        std::stringstream ss2;
        ss2 << f2.rdbuf();
        json::tryParse(ss2.str(), v);
        t.check(!v.get("mcpServers").has("slc-engine") && v.get("mcpServers").has("other"), "DISCONNECT removes only SLC Engine");
        json::Value j = json::parse("{\"a\":[1,2.5,true,null,\"\\u010d\\n\"],\"b\":{}}");
        t.check(json::dump(j) == "{\"a\":[1,2.5,true,null,\"\xc4\x8d\\n\"],\"b\":{}}", "JSON reads and writes");
    }
    lclick("nav_projects");

    // search
    {
        UI::Rect sr;
        if (lrect("search", sr)) t.click(sr.x + 10, sr.y + sr.h * 0.5f);
        t.type("obby");
        t.key(plat::KEY_ENTER);
        t.frame(2);
        t.check(app.launcher.search == "obby", "typed into the search field");
        t.shot("19_search");
        if (lrect("search", sr)) t.click(sr.x + 10, sr.y + sr.h * 0.5f);
        t.type(std::string(10, '\b').c_str());
        t.key(plat::KEY_ENTER);
    }

    // right-click menu: remove from list
    if (lrect("card2", card)) {
        t.move(card.x + card.w * 0.5f, card.y + card.h * 0.5f);
        t.in.mouseDown[1] = true; t.in.mousePressed[1] = true; t.frame();
        t.in.mouseDown[1] = false; t.in.mouseReleased[1] = true; t.frame();
    }
    t.check(app.launcher.menuOpen(), "right-click opens the project menu");
    t.shot("20_project_menu");
    size_t listBefore = app.launcher.projects().size();
    lclick("pm_REMOVE FROM LIST");
    t.check(app.launcher.projects().size() == listBefore - 1, "REMOVE FROM LIST removed it");
    t.check(fs::exists(fs::u8path(crystalDir)), "...but the files are still there");
    t.frame(2);
    t.shot("21_launcher");

    // ---------------- 0.11: settings, themes
    std::printf("themes\n");
    {
        lclick("nav_settings");
        t.check(app.launcher.page == Launcher::Page::Settings, "SETTINGS page");
        t.check(theme::current() == 0 && theme::active().name == "SLC DARK", "SLC DARK is the theme at first");
        t.shot("33_settings");
        lclick("theme_LIGHT");
        t.check(theme::current() == 1 && theme::light && theme::bg.x > 0.8f, "LIGHT applies at once");
        t.shot("34_settings_light");
        // saved, and read back at the next start
        theme::use(0);
        theme::load();
        t.check(theme::active().name == "LIGHT", "the chosen theme is saved and loaded again");
        lclick("nav_projects");
        t.shot("35_projects_light");
        const char* more[] = {"MIDNIGHT", "FOREST", "SUNSET", "OCEAN", "CANDY", "TERMINAL", "CONTRAST"};
        int n = 0;
        for (const char* name : more) {
            lclick("nav_settings");
            lclick(std::string("theme_") + name);
            t.check(theme::active().name == name, (std::string(name) + " applies").c_str());
            lclick("nav_projects");
            char shotName[64];
            std::snprintf(shotName, sizeof(shotName), "36_projects_%d_%s", ++n, name);
            for (char* c = shotName; *c; ++c) *c = (char)std::tolower((unsigned char)*c);
            t.shot(shotName);
        }
        // the designer: CUSTOM starts as a copy, the sliders change one color
        lclick("nav_settings");
        lclick("theme_SUNSET");
        lclick("theme_CUSTOM");
        t.check(theme::current() == -1, "CUSTOM is chosen");
        lclick("td_copy");
        t.check(theme::custom().accent.x == theme::presets()[4].accent.x, "COPY IT starts the custom theme from SUNSET");
        // the color picker: a click on the color opens it, a hex code changes the color at once
        lclick("td_ACCENT");
        lclick("cp_hex");
        t.type(std::string(10, '\b').c_str());
        t.type("1E90FF");
        t.frame(2);
        t.shot("37b_color_picker");
        t.check(theme::custom().accent.z > 0.95f && theme::accent.z > 0.95f && std::fabs(theme::custom().accent.x - 30 / 255.0f) < 0.01f,
                "a hex code in the color picker changes the custom color at once");
        t.key(plat::KEY_ENTER);
        lclick("cp_square");
        t.check(theme::custom().accent.z < 0.95f, "a click in the color square picks a color");
        lclick("cp_hex");
        t.type(std::string(10, '\b').c_str());
        t.type("1E90FF");
        t.key(plat::KEY_ENTER);
        t.frame(2);
        t.key(plat::KEY_ESC);
        t.frame(2);
        theme::customMut().accent.z = 0;
        theme::load();
        t.check(theme::current() == -1 && theme::custom().accent.z > 0.95f, "the custom colors are saved");
        t.check(theme::textOn(vec3{1, 0.9f, 0.2f}).x < 0.2f && theme::textOn(vec3{0.1f, 0.2f, 0.5f}).x > 0.9f,
                "text on a colored button picks black or white");
        t.shot("37_theme_designer");
        theme::use(0);
        theme::save();
        lclick("nav_projects");
    }

    // the updater reads GitHub's answer
    {
        std::string json = "{\"tag_name\":\"v1.2.3\",\"html_url\":\"https://x\",\"body\":\"Hi\\n- a \\u2014 b\",\"assets\":[{\"name\":\"README.md\",\"size\":5,\"browser_download_url\":\"https://a\"},{\"name\":\"SLCEngine.exe\",\"size\":1234,\"browser_download_url\":\"https://b/SLCEngine.exe\"}]}";
        std::string tag, notes, page, url;
        long long size = 0;
        Updater::parseRelease(json, tag, notes, page, url, size);
        t.check(tag == "v1.2.3" && url == "https://b/SLCEngine.exe" && size == 1234 && notes == "Hi\n- a - b", "release JSON is read correctly");
        t.check(Updater::compareVersions("0.10.0", "0.9.9") > 0 && Updater::compareVersions("v0.6.0", "0.6.0") == 0, "versions compare as numbers");
    }
    t.draw = nullptr;

    // the editor has the same settings in a window
    {
        app.inEditor = false;
        ed.scene.makeDefault();
        ed.markSaved();
        t.frame(3);
        clickId("filemenu"); clickId("menu:SETTINGS");
        t.check(ed.settingsOpen(), "SETTINGS opens the window in the editor");
        clickId("theme_LIGHT");
        t.check(theme::active().name == "LIGHT", "the editor changes the theme too");
        t.frame(2);
        t.shot("38_editor_settings_light");
        clickId("set_close");
        t.check(!ed.settingsOpen(), "X closes the settings");
        t.frame(2);
        t.shot("39_editor_light");
        clickId("filemenu"); clickId("menu:SETTINGS");
        clickId("theme_MIDNIGHT");
        clickId("set_close");
        t.frame(2);
        t.shot("40_editor_midnight");
        theme::use(0);
        theme::save();
        t.frame(2);
    }

    std::printf("Test finished: %d failures\n", t.fails);
    return t.fails;
}

// ---------------------------------------------------------------- performance benchmark (--bench scene.slc)
static int runBench(Editor& ed, const std::string& file, int w, int h) {
    std::setvbuf(stdout, nullptr, _IOLBF, 1024);
    std::string f = file;
    if (f.size() > 4 && f.substr(f.size() - 4) == ".slc") f = f.substr(0, f.size() - 4);
    if (!ed.scene.load(f + ".slc")) { std::fprintf(stderr, "can't load %s\n", file.c_str()); return 1; }
    ed.fileName = f;
    ed.markSaved();
    std::printf("bench: %zu objects, %dx%d\n", ed.scene.entities.size(), w, h);
    plat::Input in{};
    auto run = [&](const char* what, int frames) {
        std::vector<double> samples;
        samples.reserve(frames);
        double t0 = plat::timeSeconds(), prev = t0;
        for (int i = 0; i < frames; ++i) {
            plat::Input dummy;
            plat::pollEvents(dummy);
            if (ed.playing) in.down[plat::KEY_W] = (i / 60) % 2 == 0;
            ed.frame(in, 1.0f / 60.0f, w, h);
            plat::swapBuffers();
            double next = plat::timeSeconds();
            samples.push_back(1000 * (next - prev));
            prev = next;
            std::memset(in.pressed, 0, sizeof(in.pressed));
        }
        glFinish();
        double ms = (plat::timeSeconds() - t0) * 1000.0 / frames;
        std::sort(samples.begin(), samples.end());
        std::printf("median %.2f p95 %.2f max %.2f ", samples[frames / 2], samples[frames * 95 / 100], samples.back());
        std::printf("  %-8s %7.2f ms/frame (%5.1f fps) |", what, ms, 1000.0 / ms);
        for (int s = 1; s < prof::COUNT; ++s) if (prof::average(s) > 0.005) std::printf(" %s %.2f", prof::name(s), prof::average(s));
        std::printf(" | draws %d\n", prof::drawCalls());
    };
    run("editor", 60);
    run("editor", 60);
    if (const char* shot = std::getenv("SLC_BENCH_SHOT")) {
        plat::Input dummy;
        plat::pollEvents(dummy);
        ed.frame(in, 1.0f / 60.0f, w, h);
        glFinish();
        savePPM(std::string(shot) + "_editor.ppm", w, h);
        plat::swapBuffers();
    }
    ed.startPlay();
    run("play", 60);
    run("play", 120);
    for (const auto& l : ed.outputLines()) if (l.error) std::fprintf(stderr, "Script error: %s\n", l.text.c_str());
    if (const char* shot = std::getenv("SLC_BENCH_SHOT")) {
        // a picture of the game, to check how it looks (with the F3 numbers)
        plat::Input dummy;
        plat::pollEvents(dummy);
        in.pressed[plat::KEY_F3] = true;
        ed.frame(in, 1.0f / 60.0f, w, h);
        in.pressed[plat::KEY_F3] = false;
        for (int i = 0; i < 40; ++i) { plat::pollEvents(dummy); ed.frame(in, 1.0f / 60.0f, w, h); plat::swapBuffers(); }
        plat::pollEvents(dummy);
        ed.frame(in, 1.0f / 60.0f, w, h);
        glFinish();
        savePPM(std::string(shot) + "_play.ppm", w, h);
        plat::swapBuffers();
    }
    in.down[plat::KEY_W] = false;
    ed.stopPlay();
    return 0;
}

int main(int argc, char** argv) {
    std::string playFile, testDir, projectArg, benchFile;
    bool mcp = false, fullscreen = false;
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--mcp")) mcp = true;
        if (!std::strcmp(argv[i], "--fullscreen")) fullscreen = true;
        if (!std::strcmp(argv[i], "--play") && i + 1 < argc) playFile = argv[++i];
        else if (!std::strcmp(argv[i], "--test") && i + 1 < argc) testDir = argv[++i];
        else if (!std::strcmp(argv[i], "--bench") && i + 1 < argc) benchFile = argv[++i];
        else if (!std::strcmp(argv[i], "--project") && i + 1 < argc) projectArg = argv[++i];
        else if (!std::strcmp(argv[i], "--build") && i + 1 < argc) {
            // build a game without opening the editor: SLCEngine.exe --build "C:/path/to/project"
            std::error_code ec;
            std::string folder = std::filesystem::absolute(std::filesystem::u8path(argv[++i]), ec).u8string();
            BuildSettings bs;
            bs.name = std::filesystem::u8path(folder).filename().u8string();
            ProjectInfo pi;
            if (project::read(folder, pi)) {
                if (!pi.name.empty()) bs.name = pi.name;
                if (!pi.mainScene.empty()) bs.startScene = pi.mainScene;
            }
            gamebuild::load(folder, bs);
            BuildResult r = gamebuild::build(folder, bs);
            std::string log = r.ok ? "Built " + bs.name + " " + bs.version + "\n" + r.exe + "\n" + r.zip + "\n" : "Build failed: " + r.error + "\n";
            for (const std::string& n : r.notes) log += "Note: " + n + "\n";
            std::fputs(log.c_str(), stdout);
            std::ofstream(std::filesystem::u8path(folder) / "build.log", std::ios::binary) << log;
            return r.ok ? 0 : 1;
        }
    }
    Updater::cleanup();  // the old exe from an update
    if (!testDir.empty()) {
        std::error_code ec;
        testDir = std::filesystem::absolute(std::filesystem::u8path(testDir), ec).u8string();
    }

    if (mcp) {
        // MCP server for Claude: no window on screen, the protocol on stdin/stdout
        plat::setHeadless(true);
        plat::claimStdout();
        if (!plat::createWindow("SLC Engine (MCP)", 1280, 720, false) || !kgl::load()) {
            std::fprintf(stderr, "SLC Engine MCP: no OpenGL 3.3 available.\n");
            return 1;
        }
        Editor editor;
        if (!editor.init()) return 1;
        project::Library lib;
        if (const char* cfg = std::getenv("SLC_CONFIG_DIR")) lib.configDir = cfg;
        int r = runMcpServer(editor, lib);
        audio::shutdown();
        editor.shutdown();
        plat::destroyWindow();
        return r;
    }

    bool test = !testDir.empty();

    // a built game: <Name>.exe with <Name>_Data/game.json next to it
    GameInfo game;
    bool built = !test && playFile.empty() && projectArg.empty() && gamebuild::findGame(game);
    if (built) {
        std::error_code ec;
        std::filesystem::current_path(std::filesystem::u8path(game.dataFolder), ec);
        plat::setDataFolderName(game.author.empty() ? gamebuild::safeName(game.name)
                                                    : gamebuild::safeName(game.author) + "/" + gamebuild::safeName(game.name));
        playFile = game.startScene;
        if (game.fullscreen) fullscreen = true;
    }
    int winW = built ? game.width : 1600, winH = built ? game.height : 900;
    if (!plat::createWindow(built ? game.name.c_str() : "SLC Engine", winW, winH, !test && !built)) {
        std::fprintf(stderr, "Failed to create the window.\n");
        return 1;
    }
    if (!kgl::load()) {
        std::fprintf(stderr, "Failed to load OpenGL.\n");
        return 1;
    }
    std::printf("SLC Engine " SLC_VERSION " | OpenGL %s | %s\n", (const char*)glGetString(GL_VERSION), (const char*)glGetString(GL_RENDERER));

    if (test) theme::setSettingsFile((std::filesystem::u8path(testDir) / "settings.json").u8string());
    theme::load();   // the user's colors
    Renderer::highQuality = theme::graphicsHigh() && !test;   // the automatic test checks the graphics in one place
    Editor editor;
    if (!editor.init()) return 1;
    App app(editor);
    audio::init();

    if (!benchFile.empty()) {
        // performance: SLCEngine.exe --bench scene.slc [width height] - times the editor and the game
        int bw = argc > 3 ? std::atoi(argv[argc - 2]) : 1600, bh = argc > 3 ? std::atoi(argv[argc - 1]) : 900;
        if (bw < 64 || bh < 64) { bw = 1600; bh = 900; }
        audio::init();
        int r = runBench(editor, benchFile, bw, bh);
        audio::shutdown();
        editor.shutdown();
        plat::destroyWindow();
        return r;
    }
    if (test) {
        app.init(false);
        int r = runTest(editor, app, testDir, 1600, 900);
        audio::shutdown();
        editor.shutdown();
        plat::destroyWindow();
        return r;
    }

    if (!playFile.empty()) {
        // standalone game
        std::string f = playFile;
        if (f.size() > 4 && f.substr(f.size() - 4) == ".slc") f = f.substr(0, f.size() - 4);
        editor.fileName = f;
        editor.standalone = true;
        if (built) {
            editor.builtName = game.name;
            editor.escQuits = game.escQuits;
        }
        if (fullscreen) plat::setFullscreen(true);
        if (!editor.scene.load(f + ".slc")) editor.scene.makeDefault();
        editor.startPlay();
    } else {
        app.init(true);
        app.adoptOldScenes();
        if (!projectArg.empty()) {
            ProjectInfo p;
            std::error_code ec;
            std::filesystem::path pp = std::filesystem::u8path(projectArg);
            if (pp.filename() == project::FILE_NAME) pp = pp.parent_path();
            if (project::adopt(std::filesystem::absolute(pp, ec).u8string(), p)) app.open(p);
        }
    }

    double last = plat::timeSeconds();
    plat::Input in;
    std::string lastTitle;
    while (!app.quit) {
        if (!plat::pollEvents(in)) {
            plat::cancelQuit();
            if (!playFile.empty()) break;
            app.closeRequested();
        }
        double now = plat::timeSeconds();
        float dt = (float)(now - last);
        last = now;
        if (dt > 0.1f) dt = 0.1f;
        if (in.pressed[plat::KEY_F11]) plat::toggleFullscreen();

        int w, h;
        plat::getSize(w, h);
        if (w > 0 && h > 0) {
            if (!playFile.empty()) editor.frame(in, dt, w, h);
            else app.step(in, dt, w, h);
        }
        plat::swapBuffers();

        std::string title = built ? game.name
                            : playFile.empty() ? app.title() : std::string("SLC Engine " SLC_VERSION " - ") + editor.fileName + ".slc";
        if (title != lastTitle) { plat::setTitle(title.c_str()); lastTitle = title; }
    }

    audio::shutdown();
    editor.shutdown();
    plat::destroyWindow();
    return 0;
}

#if defined(_WIN32)
#include <windows.h>
int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) { return main(__argc, __argv); }
#endif

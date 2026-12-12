// SLC Engine - entry point
//   SLCEngine.exe                 -> editor (opens scene.slc, otherwise the demo scene)
//   SLCEngine.exe --play map.slc  -> game only, no editor
#include "platform.h"
#include "gl.h"
#include "editor.h"
#include "version.h"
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

// ---------------------------------------------------------------- automatic test (--test folder)
// Simulates mouse and keyboard, clicks buttons and takes screenshots.
struct Tester {
    Editor& ed;
    std::string dir;
    int w, h;
    plat::Input in{};
    float mx = 0, my = 0;
    int fails = 0;

    void frame(int n = 1) {
        for (int i = 0; i < n; ++i) {
            plat::Input dummy;
            plat::pollEvents(dummy);
            in.mouseX = mx;
            in.mouseY = my;
            ed.frame(in, 1.0f / 60.0f, w, h);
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
        ed.frame(in, 1.0f / 60.0f, w, h);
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

static int runTest(Editor& ed, const std::string& dir, int w, int h) {
    Tester t{ed, dir, w, h};
    std::remove("test_scene.slc");
    ed.fileName = "test_scene";
    ed.loadOrDefault();
    t.check(ed.scene.entities.size() == 9, "demo scene has 9 objects");
    t.frame(3);
    t.shot("01_editor");

    // select an object by clicking in the hierarchy (row 5 = Platform)
    float s = 2;
    float rowY = 32 + 8 + 14 + 8 + 5 * (24 + 2 * s) + 8 + 24 + s;
    t.click(100, rowY + 5 * 22 + 11);
    t.check(ed.selectedId > 0 && ed.scene.find(ed.selectedId)->name == "Platform", "clicking in the hierarchy selects Platform");
    t.shot("02_select");

    // dragging the gizmo along X
    float cx, cy, tx, ty;
    float before = ed.scene.find(ed.selectedId)->pos.x;
    if (ed.gizmoScreen(0, cx, cy, tx, ty)) {
        float dx = tx - cx, dy = ty - cy;
        t.drag(tx, ty, tx + dx * 1.5f, ty + dy * 1.5f);
    }
    float after = ed.scene.find(ed.selectedId)->pos.x;
    std::printf("  platform x: %.2f -> %.2f\n", before, after);
    t.check(after > before + 0.5f, "gizmo moved the object along X");

    // Ctrl+Z undoes the move
    t.key(plat::KEY_Z, true);
    t.check(std::fabs(ed.scene.find(ed.selectedId)->pos.x - before) < 0.01f, "Ctrl+Z undid the move");

    // add a cube with the button
    size_t n0 = ed.scene.entities.size();
    t.click(61, 32 + 8 + 14 + 8 + 12);
    t.check(ed.scene.entities.size() == n0 + 1, "CUBE button added an object");

    // rename in the inspector
    t.click(1500, 32 + 24 + 8 + 12);
    for (int i = 0; i < 12; ++i) t.type("\b");
    t.type("My crate");
    t.key(plat::KEY_ENTER);
    t.check(ed.scene.find(ed.selectedId)->name == "My crate", "rename in the inspector");
    int bednaId = ed.selectedId;

    // scale by typing a number (SCALE X)
    float sclY = 32 + 24 + 8 + 4 * (24 + 8) + 8;  // name, shape(+p), position, rotation -> scale
    sclY = 32 + 24 + 8 + (24 + 8) + (24 + 16) + (24 + 8) + (24 + 8);
    t.click(1260 + 8 + 88 + 40, sclY + 12);
    for (int i = 0; i < 8; ++i) t.type("\b");
    t.type("4");
    t.key(plat::KEY_ENTER);
    t.check(std::fabs(ed.scene.find(ed.selectedId)->scale.x - 4.0f) < 0.01f, "typing scale 4");

    // red from the palette
    t.shot("03_new_crate");

    // duplicate and delete
    size_t n1 = ed.scene.entities.size();
    t.key(plat::KEY_D, true);
    t.check(ed.scene.entities.size() == n1 + 1, "Ctrl+D duplicated");
    t.key(plat::KEY_DELETE);
    t.check(ed.scene.entities.size() == n1, "Delete removed the object");

    // rotate and scale modes
    t.key(plat::KEY_E);
    t.check(ed.gizmo == GizmoMode::Rotate, "E key = rotate");
    t.shot("04_rotate");
    t.key(plat::KEY_W);

    // save and load
    t.key(plat::KEY_S, true);
    Scene check;
    t.check(check.load("test_scene.slc") && check.entities.size() == ed.scene.entities.size(), "save to file");
    t.check(check.find(bednaId) && check.find(bednaId)->name == "My crate", "name was saved");

    // night environment (deselect and click the environment arrow)
    t.key(plat::KEY_ESC);
    t.click(1600 - 8 - 24 + 2, 32 + 24 + 8 + 12);
    t.click(1600 - 8 - 24 + 2, 32 + 24 + 8 + 12);
    t.check(ed.scene.env.preset == 2, "environment switched to NIGHT");
    t.shot("05_night");
    t.key(plat::KEY_Z, true);
    t.key(plat::KEY_Z, true);

    // play mode
    t.key(plat::KEY_F5);
    t.check(ed.playing, "F5 started the game");
    t.frame(30);
    t.shot("06_play_start");
    t.in.down[plat::KEY_W] = true;
    t.frame(100);
    t.in.down[plat::KEY_W] = false;
    t.frame(20);
    const Player& p = ed.playerState();
    std::printf("  player: %.2f %.2f %.2f\n", p.pos.x, p.pos.y, p.pos.z);
    t.check(p.pos.z < 4.0f, "player walked forward");
    t.shot("07_play_walk");
    size_t n2 = ed.scene.entities.size();
    t.key(plat::KEY_ESC);
    t.check(!ed.playing && ed.scene.entities.size() == n2, "Esc returned to the editor and the scene is intact");

    std::remove("test_scene.slc");
    std::printf("Test finished: %d failures\n", t.fails);
    return t.fails;
}

int main(int argc, char** argv) {
    std::string playFile, testDir;
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--play") && i + 1 < argc) playFile = argv[++i];
        else if (!std::strcmp(argv[i], "--test") && i + 1 < argc) testDir = argv[++i];
    }

    bool test = !testDir.empty();
    if (!plat::createWindow("SLC Engine", 1600, 900, !test)) {
        std::fprintf(stderr, "Failed to create the window.\n");
        return 1;
    }
    if (!kgl::load()) {
        std::fprintf(stderr, "Failed to load OpenGL.\n");
        return 1;
    }
    std::printf("SLC Engine " SLC_VERSION " | OpenGL %s | %s\n", (const char*)glGetString(GL_VERSION), (const char*)glGetString(GL_RENDERER));

    Editor editor;
    if (!editor.init()) return 1;

    if (test) {
        int r = runTest(editor, testDir, 1600, 900);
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
        if (!editor.scene.load(f + ".slc")) editor.scene.makeDefault();
        editor.startPlay();
    } else {
        editor.loadOrDefault();
    }

    double last = plat::timeSeconds();
    plat::Input in;
    std::string lastTitle;
    while (plat::pollEvents(in)) {
        double now = plat::timeSeconds();
        float dt = (float)(now - last);
        last = now;
        if (dt > 0.1f) dt = 0.1f;
        if (in.pressed[plat::KEY_F11]) plat::toggleFullscreen();

        int w, h;
        plat::getSize(w, h);
        if (w > 0 && h > 0) editor.frame(in, dt, w, h);
        plat::swapBuffers();

        std::string title = "SLC Engine " SLC_VERSION " - " + editor.fileName + ".slc" + (editor.playing ? "  [PLAYING]" : "");
        if (title != lastTitle) { plat::setTitle(title.c_str()); lastTitle = title; }
    }

    editor.shutdown();
    plat::destroyWindow();
    return 0;
}

#if defined(_WIN32)
#include <windows.h>
int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) { return main(__argc, __argv); }
#endif

// SLC Engine - entry point
//   SLCEngine.exe                 -> editor (opens scene.slc, otherwise the demo scene)
//   SLCEngine.exe --play map.slc  -> game only, no editor
#include "platform.h"
#include "gl.h"
#include "editor.h"
#include "version.h"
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

static int runTest(Editor& ed, const std::string& dir, int w, int h) {
    Tester t{ed, dir, w, h};
    auto rect = [&](const std::string& id, UI::Rect& r) {
        bool ok = ed.uiState().rectOf(id, r);
        if (!ok) std::printf("  (no widget %s)\n", id.c_str());
        return ok;
    };
    auto clickId = [&](const std::string& id) {
        UI::Rect r;
        if (rect(id, r)) t.click(r.x + r.w * 0.5f, r.y + r.h * 0.5f);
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
    clickId("ins:CUBE");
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

    // a light, then night lighting
    t.key(plat::KEY_ESC);
    clickId("ins:LIGHT");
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
    clickId("ins:SCRIPT");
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

// SLC Engine - editor sceny (jako v Unity) a rezim hrani
#pragma once
#include "scene.h"
#include "player.h"
#include "renderer.h"
#include "ui.h"
#include "platform.h"
#include <string>
#include <vector>

enum class GizmoMode { Move, Rotate, Scale };

class Editor {
public:
    bool init();
    void shutdown();
    // jeden snimek: zpracuje vstup, aktualizuje a vykresli
    void frame(const plat::Input& in, float dt, int winW, int winH);

    void loadOrDefault();
    bool saveScene();
    bool loadScene();
    void startPlay();
    void stopPlay();

    bool standalone = false;     // jen hra bez editoru (--play)
    std::string fileName = "scena";
    Scene scene;
    int selectedId = -1;
    bool playing = false;
    Camera edCam;
    GizmoMode gizmo = GizmoMode::Move;
    bool snap = true;

    // pro automaticky test
    bool gizmoScreen(int axis, float& cx, float& cy, float& tx, float& ty);
    const Player& playerState() const { return player; }

private:
    // rozlozeni
    float topH = 0, leftW = 0, rightW = 0, statusH = 0;
    int   vx = 0, vy = 0, vw = 1, vh = 1;     // viewport
    int   winW = 1, winH = 1;

    Renderer renderer;
    UI ui;
    Mesh meshes[(int)Shape::Count];

    // editor
    bool  flying = false;
    float flySpeed = 8.0f;
    float hierarchyScroll = 0;
    int   gizmoHover = -1, gizmoDrag = -1;
    vec3  dragStart;
    float dragMouseX = 0, dragMouseY = 0;
    float dragDirX = 0, dragDirY = 0, dragPxPerUnit = 1;
    std::string statusMsg;
    float statusTime = 0;
    float fpsTimer = 0;
    int   fpsFrames = 0, fps = 0;

    // historie (Ctrl+Z / Ctrl+Y)
    std::vector<std::string> undoStack, redoStack;
    std::string committed;      // posledni stav sceny ulozeny do historie
    std::string savedState;     // stav pri poslednim ulozeni na disk

    // hra
    Scene playBackup;
    Player player;
    Camera playCam;
    int   gemsTotal = 0, gemsTaken = 0;
    bool  won = false;
    float msgTime = 0;
    std::string playMsg;
    bool  flashlight = false;

    void layout();
    void editorUpdate(const plat::Input& in, float dt);
    void handleShortcuts(const plat::Input& in);
    void updateHistory(const plat::Input& in);
    void undo();
    void redo();
    void status(const std::string& msg);

    void drawScene(const Camera& cam, const Light& light, bool editorView);
    void drawGrid();
    void drawSelection();
    void drawGizmo();
    void drawUI(const plat::Input& in);
    void drawTopBar();
    void drawLeftPanel(const plat::Input& in);
    void drawInspector();
    void drawStatusBar();

    void playUpdate(const plat::Input& in, float dt);
    void drawPlayHud(const plat::Input& in);
    void respawn();

    Entity* selected() { return scene.find(selectedId); }
    void    addObject(Shape s, int preset = 0);
    void    deleteSelected();
    void    duplicateSelected();
    void    focusSelected();

    bool worldToScreen(const vec3& p, float& sx, float& sy) const;
    void mouseRay(float mx, float my, vec3& origin, vec3& dir) const;
    bool inViewport(float x, float y) const { return x >= vx && x < vx + vw && y >= vy && y < vy + vh; }
    vec3 gizmoAxis(const Entity& e, int axis) const;
    float gizmoSize(const Entity& e) const;
    mat4 viewProj;
};

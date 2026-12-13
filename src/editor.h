// SLC Engine - scene editor (Explorer, Properties, gizmos) and play mode
#pragma once
#include "net.h"
#include "scene.h"
#include "gamebuild.h"
#include "player.h"
#include "renderer.h"
#include "ui.h"
#include "platform.h"
#include "scriptapi.h"
#include "codeedit.h"
#include "project.h"
#include "gui.h"
#include "timeline.h"
#include "mcpstatus.h"
#include <set>
#include <string>
#include <vector>
#include <map>

enum class GizmoMode { Move, Rotate, Scale };

class Editor {
public:
    bool init();
    void shutdown();
    // one frame: handle input, update and render
    void frame(const plat::Input& in, float dt, int winW, int winH);

    void loadOrDefault();
    bool saveScene();
    bool loadScene();
    void startPlay(bool here = false);   // TEST (F5); here = TEST HERE (F6): the player starts under the editor camera
    void stopPlay();
    void importFiles(const std::vector<std::string>& paths);
    void openScript(int id, int line = 0);
    void closeScript();
    void addOutput(const std::string& text, bool error);

    // projects (the launcher opens them)
    ProjectInfo project;
    bool hasProject = false;
    bool openProject(const ProjectInfo& p);   // makes the project folder current and loads its main scene
    bool dirty() const;                       // unsaved changes
    enum class Exit { None, Home, Quit };
    void requestExit(Exit e);                 // asks "save changes?" first when needed
    Exit takeExit();                          // an exit the user confirmed (then cleared)
    bool savePromptOpen() const { return askExit != Exit::None; }
    Renderer& gfx() { return renderer; }

    // ---- testing extras
    bool isRewinding() const { return rewinding; }
    void enterRewind();                        // F1 during a test: pause and look back in time
    void leaveRewind();                        // back to now, the game goes on
    void scrubTo(int frame);
    int  rewindFrameIndex() const { return rewindFrame; }
    const Timeline& testTimeline() const { return timeline; }
    void keepMoment(bool selectedOnly);        // ends the test; the editor scene becomes the world at that moment
    bool keepOffered() const { return keepOffer; }
    int  keepChangeCount() const { return keepCount; }
    void keepTestChanges(bool selectedOnly);   // after a test: keep what it changed
    bool liveCodeOpen() const { return liveCode; }
    void openLiveCode(int scriptId = 0);       // F2 during a test: edit scripts while the game runs
    bool applyLiveCode();                      // Ctrl+S in it: the new code runs at once
    int  rewindSelection() const { return rewindSel; }
    void setRewindSelection(int id) { rewindSel = id; }
    const mcpstatus::Info& claudeState() const { return claude; }
    void refreshClaude();

    // ---- used by the MCP server (and handy for tools)
    // Runs SLC code once against the scene (a "command bar"). Output lines are added to `out`.
    bool runCommand(const std::string& code, std::vector<std::string>* out = nullptr, std::vector<std::string>* errors = nullptr);
    // Draws the scene from a camera into an off-screen picture (RGB, rows bottom first).
    bool captureView(const Camera& cam, int w, int h, bool gameLook, std::vector<unsigned char>& rgb, bool hud = false);
    Camera overviewCamera(float aspect) const;    // looks at everything in Workspace
    Camera playerStartCamera() const;             // what the player sees at the start
    void   checkDiskChanges();                    // reloads the scene if another program changed the file
    void   rememberDiskTime();                    // the file on disk is the scene as it is now
    std::string sceneFile() const { return fileName + ".slc"; }
    void   pushUndo();                            // the scene is about to change (e.g. by a tool)
    void   undo();
    void   redo();
    bool   canUndo() const { return !undoStack.empty(); }
    Player& playerMut() { return player; }
    const Camera& playCamera() const { return playCam; }
    Camera& playCameraMut() { return playCam; }
    int  lastDrawn = 0, lastCulled = 0;   // objects drawn and skipped in the last frame
    const std::string& playMessage() const { static const std::string none; return playMsgs.empty() ? none : playMsgs.back().text; }
    // every message shown since the start (the newest last), and how many there were
    const std::vector<std::string>& messagesShown() const { return messageLog; }
    int messagesCount() const { return messageCount; }
    bool   gameWon() const { return won; }
    void   markSaved() { savedState = scene.serialize(); committed = savedState; }
    bool   thumbFromOverview = false;             // project pictures frame the whole scene (no editor camera)
    bool   keepSaves = true;                      // false: DataSave stays in memory (MCP play-tests)
    std::string gameName() const;                 // the project's name (the scene's without a project)
    const ControlsState& controlsState() const { return controls; }

    bool standalone = false;     // game only, no editor (--play)
    bool escQuits = true;        // standalone: Esc closes the game (a built game can turn it off)
    std::string builtName;       // a built game's name (its saves are kept under it)
    bool quitRequested = false;  // game:Quit()
    // driving: the vehicle the player sits in (0 = on foot), the chase camera
    int   driving = 0;
    float chaseYaw = 0, chasePitch = 0.18f, chaseIdle = 0;
    vec3  chasePos;
    bool  chaseInit = false;
    int   nearVehicle = 0;
    int   vehicleNear() const;               // a vehicle the player can get into
    void  enterVehicle(int id);
    void  exitVehicle();
    std::string fileName = "scene";
    Scene scene;
    std::vector<int> selection;  // selected objects (or one service); the last one is the primary
    bool playing = false;
    Camera edCam;
    GizmoMode gizmo = GizmoMode::Move;
    bool snap = true;

    // selection helpers
    int  primary() const { return selection.empty() ? 0 : selection.back(); }
    bool isSelected(int id) const;
    void select(int id, bool additive = false);
    void clearSelection() { selection.clear(); }

    // actions (also used by menus and shortcuts)
    void addObject(Kind kind, Shape shape = Shape::Cube, int preset = 0);
    void deleteSelected();
    void duplicateSelected();
    void groupSelected(Kind kind);   // Model or Folder
    void freezeSelected();           // Freeze / Unfreeze the selected parts (and the parts in selected groups)
    bool selectionFrozen() const;
    void ungroupSelected();
    void moveSelectedTo(int parent);
    void focusSelected();

    // for the automatic test
    bool gizmoScreen(int axis, float& cx, float& cy, float& tx, float& ty);
    const Player& playerState() const { return player; }
    void teleportPlayer(const vec3& p) { player.pos = p; player.vel = {}; }
    const UI& uiState() const { return ui; }
    const gui::Layout& guiState() const { return guiLayout; }
    bool mouseIsFree() const { return mouseFree; }
    bool menuOpen() const { return menu.open; }
    bool codeOpen() const { return code.isOpen() && showCode; }
    int  editingScript() const { return code.scriptId; }
    const CodeEditor& codeEditor() const { return code; }
    CodeEditor& codeEditorMut() { return code; }
    struct OutLine { std::string text; bool error; double time; };
    const std::vector<OutLine>& outputLines() const { return output; }
    unsigned long long outputCount() const { return outputTotal; }   // lines printed since the start (the list keeps the last 500)
    int  runningScripts() const { return scripts.scriptCount(); }
    float explorerFraction() const { return explorerFrac; }
    float propertiesTop() const { return propY; }
    void setLayout(float leftUnits_, float rightUnits_, float explorerFrac_);

private:
    // layout (panel sizes are in UI units, so they scale with the UI)
    float topH = 0, leftW = 0, rightW = 0, statusH = 0;
    float leftUnits = 118, rightUnits = 170, explorerFrac = 0.42f;
    float expH = 0, propY = 0, propH = 0;   // right column: Explorer on top, Properties below
    int   splitDrag = 0, splitHover = 0;   // 1 = Insert | view, 2 = view | right column, 3 = Explorer / Properties
    float splitGrab = 0;
    float propScroll = 0, propContentH = 0;
    float outputUnits = 58;          // height of the Output panel
    bool  outputOpen = true;
    float outY = 0, outH = 0, tabH = 0;
    float outputScroll = 0;
    bool  outputFollow = true;       // keep showing the newest lines

    // GUI elements on screen (editor viewport or game window)
    gui::Layout guiLayout;
    int   guiHover = 0, guiPressed = 0;
    bool  scriptMouseFree = false;   // game.Player.MouseFree
    bool  mouseFree = false;         // the mouse is free for GUI this frame (Alt or script)
    int   guiDrag = 0;               // dragging GUI elements in the editor view
    int   guiFocus = 0;              // the TextBox being typed in (in a test)
    int   guiOver = 0;               // the GUI element under the mouse (for MouseEnter / MouseLeave)
    float caretClock = 0;
    CameraState camState;            // Camera.Mode, Position, ... (scripts)
    Camera viewCam;                  // what the test shows (the player's eyes, or the fixed camera)
    std::string pendingScene, pendingStart;   // game:LoadScene, done after the frame
    bool sceneSwitched = false;      // the test moved to another scene: nothing to keep afterwards
    std::string playSceneName;
    ScriptContext playCtx;
    void switchScene();
    void updateViewCam();
    bool guiLeftDown = false;
    float hintClock = 0;             // seconds since the test started (the key hints fade out)
    bool fullForTest = false;        // fullscreen was turned on by "start tests in fullscreen"
    float guiDragX = 0, guiDragY = 0;
    std::vector<std::pair<int, UDim2>> guiOrig;
    void  layoutGui();
    void  drawGui(bool editorView);

    // leaving the editor
    Exit askExit = Exit::None, doneExit = Exit::None;
    bool thumbPending = false;
    double diskCheck = 0;
    long long diskTime = 0;           // last-write time of the scene file we know about
    bool  diskWarned = false;
    void drawSavePrompt();
    void captureThumbnail(const Light& light);

    // testing extras
    Timeline timeline;
    bool  rewinding = false;
    int   rewindFrame = -1;
    float rewindTime = 0;
    int   rewindPlay = 0;             // -1 backwards, 0 still, 1 forwards
    Scene liveScene;                  // the world at the moment the test was paused
    Camera rewindCam;
    bool  rewindFly = false;
    int   rewindSel = 0;
    bool  liveCode = false;
    Scene testEnd;                    // the world when the last test ended
    bool  keepOffer = false;
    float keepTimer = 0;
    int   keepCount = 0;
    mcpstatus::Info claude;
    double claudeCheck = 10;
    long long claudeSeen = 0;
    bool  claudeWasOn = false;       // it was connected once: losing it shows a red warning
    double claudeFlash = 0;
    void  rewindUpdate(const plat::Input& in, float dt);
    void  drawRewindHud(const plat::Input& in);
    void  drawLiveCode(const plat::Input& in);
    void  drawKeepBanner();
    void  drawClaudeBadge(float x, float y, float h, bool compact);
    void  cleanAfterTest(Scene& s, const Scene& editorVersion) const;
    int   countTestChanges(const Scene& before, const Scene& after) const;
    void  copyFromTest(const Scene& from, const std::vector<int>& ids);

    // keyboard / mouse for scripts, and the game's saved data
    ControlsState controls;
    DataSave dataSave;
    double dataSaveFlush = 0;

    // scripting
    ScriptRuntime scripts;
    CodeEditor code;
    bool showCode = false;           // the code tab is active (otherwise the 3D scene)
    std::vector<OutLine> output;
    std::vector<int> touching;       // parts the player touched last frame
    vec3 lookDir;
    int   vx = 0, vy = 0, vw = 1, vh = 1;     // viewport
    int   winW = 1, winH = 1;

    Renderer renderer;
    UI ui;
    Mesh meshes[(int)Shape::Count];
    Mesh lodMeshes[2][2];            // [detail level][0 sphere, 1 cylinder]: for objects far away

    // editor camera and gizmo
    bool  flying = false;
    float flySpeed = 8.0f;
    int   gizmoHover = -1, gizmoDrag = -1;
    std::vector<Entity> dragOrig;    // transforms at the start of a gizmo drag
    vec3  dragPivot;
    float dragMouseX = 0, dragMouseY = 0;
    float dragDirX = 0, dragDirY = 0, dragPxPerUnit = 1;

    // explorer
    struct Row { int id; int depth; bool hasKids; };
    std::vector<Row> rows;           // visible explorer rows of the last frame
    std::set<int> collapsed;
    std::set<int> collapsedSaved;     // what slc_explorer.ini has for this scene
    void loadCollapsed();             // which groups are folded in the Explorer, per scene (slc_explorer.ini)
    void saveCollapsed();
    float explorerScroll = 0;
    int   pressRow = 0;              // explorer row id under the last left press (0 = none)
    float pressX = 0, pressY = 0;
    bool  rowDragging = false;
    int   dropTarget = 0;
    int   lastClickRow = 0, anchorRow = 0;
    double lastClickTime = -1;
    double clock = 0;

    // context menu
    struct Menu {
        bool open = false;
        float x = 0, y = 0, w = 0, h = 0;
        int target = 0;
        std::vector<std::string> items;
    } menu;
    // INSERT: a small window with every kind of object, in categories, with a search field. It opens
    // next to the context menu's INSERT item, or under the + INSERT button in the top bar.
    struct Picker {
        bool  open = false;
        bool  standalone = false;   // from the top bar (no context menu with it)
        float x = 0, y = 0, w = 0, h = 0;
        float scroll = 0, wheel = 0, maxH = 0;
        std::string search;
    } picker;
    std::map<std::string, int> insertCounts;   // FREQUENTLY USED
    void openPicker(float x, float y, bool standalone);
    void drawPicker(const plat::Input& in);
    bool overPicker(float x, float y) const {
        return picker.open && x >= picker.x && x < picker.x + picker.w && y >= picker.y && y < picker.y + picker.h;
    }
public:
    bool pickerOpen() const { return picker.open; }
private:

    // texture and sound pickers
    std::vector<std::string> textureList;
    std::vector<std::string> soundList;

    std::string statusMsg;
    float statusTime = 0;
    float fpsTimer = 0;
    int   fpsFrames = 0, fps = 0;

    // history (Ctrl+Z / Ctrl+Y)
    std::vector<std::string> undoStack, redoStack;
    std::string committed;      // last scene state stored in history
    std::string savedState;     // state at the last save to disk

    // game
    Scene playBackup;
    Player player;
    Camera playCam;
    int   gemsTotal = 0, gemsTaken = 0;
    bool  won = false;
    unsigned long long outputTotal = 0;
    struct PlayMsg { std::string text; float time; bool won; };
    std::vector<PlayMsg> playMsgs;
    std::vector<std::string> messageLog;
    int messageCount = 0;
    void showMessage(const std::string& t, float secs, bool win = false);
    bool  flashlight = false;

    void layout();
    void handleSplitters(plat::Input& in);
    void loadLayout();
    void saveLayout() const;
    void editorUpdate(const plat::Input& in, float dt);
    void handleShortcuts(const plat::Input& in);
    void updateHistory(const plat::Input& in);
    void status(const std::string& msg);
    void pruneSelection();

    // transform set: the objects a gizmo moves
    void transformTargets(std::vector<int>& ids, vec3& pivot, bool& single) const;
    bool selectionBounds(AABB& box) const;

    void drawScene(const Camera& cam, const Light& light, bool editorView);
    void drawGrid();
    void drawSelection();
    void drawGizmo();
    void drawUI(const plat::Input& in);
    void drawTopBar();
    void drawExplorer(const plat::Input& in, float x0, float y0, float w, float h);
    void drawProperties(const plat::Input& in);
    void drawPropertiesContent(float x, float& y, float iw);
    void drawEntityProperties(Entity& e, float x, float& y, float iw);
    void drawLightingProperties(float x, float& y, float iw);
    void drawStatusBar();
    void drawTabs();
    void drawOutput(const plat::Input& in);
    void drawMenu(const plat::Input& in);
    void openMenu(int target, float x, float y);
    void openDropdown(int target, const std::vector<std::string>& items, float x, float y);
    // the view cube in the corner of the view: click a side to look at the scene from that side
    float vcX = 0, vcY = 0, vcR = 0;            // its center and size on screen
    bool  vcShown = false;
    int   vcHover = -1;
    bool  camAnim = false;
    float camAnimT = 0, camFromYaw = 0, camFromPitch = 0, camToYaw = 0, camToPitch = 0, camDist = 15;
    vec3  camFocus;
    void  drawViewCube();
    void  lookFromSide(int face);               // 0 Front (+Z), 1 Back, 2 Right (+X), 3 Left, 4 Top, 5 Bottom
    void  updateCamAnim(float dt);
    bool  overViewCube(float x, float y) const {
        return vcShown && (x - vcX) * (x - vcX) + (y - vcY) * (y - vcY) < vcR * vcR * 4.0f;
    }
public:
    void  viewFromSide(int face) { lookFromSide(face); camAnimT = 1; updateCamAnim(0); }
    bool  isCollapsed(int id) const { return collapsed.count(id) > 0; }
    void  resetCamera() { edCam.pos = {10, 7.5f, 15}; edCam.yaw = -0.55f; edCam.pitch = -0.38f; camAnim = false; }
    void  setCollapsed(int id, bool on) { if (on) collapsed.insert(id); else collapsed.erase(id); }
    const Camera& editorCamera() const { return edCam; }
    bool  viewCubeAt(float& x, float& y) const { x = vcX; y = vcY; return vcShown; }
private:
    bool showSettings = false;        // the SETTINGS window (themes)
    float settingsScroll = 0;
    void drawSettings();
public:
    bool settingsOpen() const { return showSettings; }
    // multiplayer: a test others can join, or joining someone's game
    net::Session mp;
    net::Browser mpBrowser;
    bool hostGame();
    void openJoin();
    bool joinGame(const std::string& codeOrAddress);
    bool joinedGame() const { return mpJoined; }
    bool joinOpen() const { return showJoin; }
    const Scene& playBackupScene() const { return playBackup; }
    const Camera& viewCamera() const { return viewCam; }
    vec3 playerPos() const { return player.pos; }
    void layoutGuiNow() { layoutGui(); }
    int guiFocused() const { return guiFocus; }
    bool switchedScene() const { return sceneSwitched; }
    std::string joinCode, joinName;
    // the animator: edit an Animation's keys on a timeline under the view
    int   animatorOpen() const { return animEdit; }
    void  openAnimator(int animationId);
    void  closeAnimator();             // the objects go back to their rest pose
    float animatorTime() const { return animT; }
    void  setAnimatorTime(float t);
    void  animatorKey();               // KEY: the selected objects (or all) at the playhead
    std::string sceneText() const;     // the scene as saved (objects at rest while animating)
    const std::string& currentText(bool fresh = false) const;   // sceneText(), remembered until the scene changes
    mutable std::string textCache, backupCache;
    mutable unsigned long long textCacheFp = 0, backupCacheFp = 0;
    mutable bool textCacheOk = false, backupCacheOk = false;
    mutable unsigned long long fpValue = 0, fpFrame = ~0ULL;
    unsigned long long frameNo = 0;
    bool showPerf = false;           // F3: the performance numbers
    void drawPerf(float x, float y);
private:
    int   animEdit = 0;
    float animT = 0;
    bool  animPreview = false, animScrub = false;
    float animScroll = 0;
    std::vector<AnimRest> animRestPose, animApplied;
    void  animatorUpdate(float dt);
    void  animatorResync();            // after undo / redo
    void  drawAnimator(const plat::Input& in);
    bool  showJoin = false, mpJoined = false, mpJoining = false;
    Scene beforeJoin;
    std::string joinError;
    void  drawJoin();
    // BUILD: a finished game with its own .exe, icon and details
    bool  showBuild = false;
    BuildSettings buildCfg;
    BuildResult   lastBuild;
    bool  buildDone = false;
    void  openBuild();
    void  drawBuild();
public:
    BuildResult buildGameNow();      // builds with buildCfg (also used by the automatic test)
    BuildSettings& buildSettings() { return buildCfg; }
    bool buildOpen() const { return showBuild; }
private:
    void  mpPlayUpdate(float dt);
    void runMenuItem(const std::string& item);

    void playUpdate(const plat::Input& in, float dt);
    void drawPlayHud(const plat::Input& in);
    void respawn();

    int  insertParent() const;     // where new objects go (selected container or Workspace)
    int  insertParentFor(Kind kind) const;
    void previewSound(Entity& e);  // plays a Sound in the editor (2D)
    vec3 placeInFront(float height);
    std::string displayName(int id) const;

    bool worldToScreen(const vec3& p, float& sx, float& sy) const;
    void mouseRay(float mx, float my, vec3& origin, vec3& dir) const;
    bool inViewport(float x, float y) const { return x >= vx && x < vx + vw && y >= vy && y < vy + vh; }
    vec3 gizmoAxis(int axis, bool single, const Entity* e) const;
    float gizmoSize(const vec3& pivot) const;
    mat4 viewProj;
};

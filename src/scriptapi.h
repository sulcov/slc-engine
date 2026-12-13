// SLC Engine - runs SLC scripts in play mode and connects them to the scene
//
// Every enabled Script object inside Workspace runs once when play mode starts.
// Scripts react to the game through events (part.Touched, game.Update) and timers
// (after, every). The full API is described in docs/scripting.md.
#pragma once
#include "script.h"
#include "scene.h"
#include "player.h"
#include "platform.h"
#include "datasave.h"
#include "net.h"
#include <functional>
#include <memory>
#include <string>
#include <vector>

constexpr int GAME_ID   = -10;   // the `game` object
constexpr int PLAYER_ID = -20;   // game.Player
constexpr int CONTROLS_ID = -30; // Controls: keyboard and mouse
constexpr int DATASAVE_ID = -40; // DataSave: what the game remembers
constexpr int MULTI_ID = -50;    // Multiplayer: the other players, messages
constexpr int CAMERA_ID = -60;   // Camera: what the player sees
constexpr int SIGNAL_BASE = -1000000;   // Signal() objects: SIGNAL_BASE - n

// the camera, as scripts set it
struct CameraState {
    int   mode = 0;                // 0 FirstPerson (follows the player), 1 Fixed (stays where Position / LookAt put it)
    vec3  pos{0, 2, 0};            // FirstPerson: the player's eyes (kept up to date)
    vec3  dir{0, 0, -1};
    float fov = 70;                // degrees
    bool  lookRequest = false;     // Player:LookAt / Player.LookDirection: turn the player
    vec3  look{0, 0, -1};
};

// keyboard and mouse as scripts see them (filled in by the editor every frame)
struct ControlsState {
    bool  keys[plat::KEY_COUNT] = {};
    bool  mouse[plat::MOUSE_COUNT] = {};
    vec3  mousePos, mouseMove;     // pixels
    int   target = 0;              // what the crosshair / mouse points at (0 = nothing)
    vec3  targetPoint;
    float targetDist = 0;
    bool  defaultKeys = true;      // F = flashlight, R = restart
};

const char* keyName(int key);              // "A", "Space", ... ("" = not for scripts)
int keyFromName(const std::string& name);  // -1 if unknown

struct ScriptContext {
    Scene*  scene = nullptr;
    Player* player = nullptr;
    vec3*   lookDir = nullptr;                                  // camera direction
    std::function<void(const std::string&, float)> message;     // big text on screen
    std::function<void(const std::string&, bool)> output;       // print / errors
    std::function<void()> respawn;
    bool*   mouseFree = nullptr;                                // game.Player.MouseFree
    ControlsState* controls = nullptr;
    DataSave* dataSave = nullptr;
    net::Session* net = nullptr;                                // multiplayer (null or not active = playing alone)
    // screen rectangle of a GUI element (false = not shown)
    std::function<bool(int, float&, float&, float&, float&)> guiRect;
    std::function<float(int)> guiContentHeight;                 // how tall a GUI element's children are
    int*    guiFocus = nullptr;                                 // the TextBox being typed in (0 = none)
    CameraState* camera = nullptr;
    std::function<void(const std::string&, const std::string&)> loadScene;   // game:LoadScene (done after the frame)
    std::function<void()> quit;                                             // game:Quit()
    std::function<void(int)> enterVehicle;                                  // vehicle:Enter()
    std::function<void()> exitVehicle;                                      // vehicle:Exit()
    const int* driving = nullptr;                                           // the vehicle the player is in
    std::string sceneName;
    std::function<bool()> getFullscreen;
    std::function<void(bool)> setFullscreen;
};

class ScriptRuntime : public slc::Host {
public:
    void start(const ScriptContext& ctx);   // runs every enabled Script in Workspace
    void stop();
    // edit mode (no Play): connects to the scene without running any Script objects
    void attach(const ScriptContext& ctx);
    // runs code once against the scene, like a command bar. Events and timers it sets up don't fire.
    bool runCommand(const std::string& code, const std::string& name = "Command");
    void update(float dt);                  // timers and game.Update
    void touched(int partId);               // the player started touching a part
    void clicked(int buttonId);             // a TextButton was clicked
    void soundEnded(int soundId);           // a Sound finished playing
    void animationFinished(int animId);     // an Animation reached its end
    void vehicleEvent(int id, const char* name) { fire(id, name, {}); }   // Entered, Exited
    void multiplayerEvents();               // PlayerJoined, PlayerLeft, Received (from ctx.net)
    void guiEvent(int id, const char* event, const std::vector<slc::Value>& args);   // MouseDown, MouseEnter, Submitted...
    void resetShared();                     // a new test: `shared` starts empty (LoadScene keeps it)
    void controlEvent(const char* event, const slc::Value& arg);   // KeyPress, MousePress, Scroll...
    // Live editing: stops what the script set up (events, timers) and runs its new code.
    bool reloadScript(int scriptId, const std::string& source);
    bool running() const { return active; }
    int  scriptCount() const { return (int)runners.size(); }

    // slc::Host
    void output(const std::string& text, bool error) override;
    slc::Value getProp(slc::Interp& in, int id, const std::string& name, int line) override;
    void setProp(slc::Interp& in, int id, const std::string& name, const slc::Value& v, int line) override;
    slc::Value callMethod(slc::Interp& in, int id, const std::string& name, std::vector<slc::Value>& args, int line) override;
    slc::Value eventMethod(slc::Interp& in, const slc::Value& ev, const std::string& name, std::vector<slc::Value>& args, int line) override;
    slc::Value handleMethod(slc::Interp& in, const slc::Value& h, const std::string& name, std::vector<slc::Value>& args, int line) override;
    std::string objectName(int id) override;

    // the class name scripts see: "Part", "Workspace", ...
    std::string className(int id) const;

private:
    struct Runner {
        int scriptId;
        std::unique_ptr<slc::Interp> interp;
    };
    struct Conn {
        int id, owner;
        std::string event;
        slc::Value fn;
        slc::Interp* in;
        bool alive = true;
    };
    struct Timer {
        int id;
        double next, interval;
        bool repeat;
        slc::Value fn;
        slc::Interp* in;
        bool alive = true;
    };

    ScriptContext ctx;
    bool active = false;
    double time = 0;
    int nextHandle = 1;
    std::vector<Runner> runners;
    std::vector<Conn> conns;
    std::vector<Timer> timers;
    slc::Value shared = slc::Value::newMap();   // the `shared` table, the same for every script (and kept by LoadScene)
    int nextSignal = 1;
    struct Module { int scriptId; slc::Value result; bool loading; };
    std::vector<Module> modules;
    std::vector<std::unique_ptr<slc::Interp>> moduleInterps;
    slc::Value require(slc::Interp& in, int scriptId, int line);

    void installGlobals(slc::Interp& in, int scriptId);
    Entity* entity(slc::Interp& in, int id, int line);
    void rotateGroup(slc::Interp& in, int id, const vec3& rot, int line);
    std::vector<int> pendingReload;
    void checkAlive(slc::Interp& in, int id, int line);
    slc::Value childByName(int parent, const std::string& name, bool recursive);
    slc::Value lightingProp(const std::string& name, bool& found);
    bool setLightingProp(slc::Interp& in, const std::string& name, const slc::Value& v, int line);
    void prepareNew(int rootId);   // play-mode state for objects created by scripts
    void fire(int owner, const char* event, const std::vector<slc::Value>& args);
};

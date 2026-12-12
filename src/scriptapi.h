// SLC Engine - runs SLC scripts in play mode and connects them to the scene
//
// Every enabled Script object inside Workspace runs once when play mode starts.
// Scripts react to the game through events (part.Touched, game.Update) and timers
// (after, every). The full API is described in docs/scripting.md.
#pragma once
#include "script.h"
#include "scene.h"
#include "player.h"
#include <functional>
#include <memory>
#include <string>
#include <vector>

constexpr int GAME_ID   = -10;   // the `game` object
constexpr int PLAYER_ID = -20;   // game.Player

struct ScriptContext {
    Scene*  scene = nullptr;
    Player* player = nullptr;
    vec3*   lookDir = nullptr;                                  // camera direction
    std::function<void(const std::string&, float)> message;     // big text on screen
    std::function<void(const std::string&, bool)> output;       // print / errors
    std::function<void()> respawn;
    bool*   mouseFree = nullptr;                                // game.Player.MouseFree
    // screen rectangle of a GUI element (false = not shown)
    std::function<bool(int, float&, float&, float&, float&)> guiRect;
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

    void installGlobals(slc::Interp& in, int scriptId);
    Entity* entity(slc::Interp& in, int id, int line);
    void checkAlive(slc::Interp& in, int id, int line);
    slc::Value childByName(int parent, const std::string& name, bool recursive);
    slc::Value lightingProp(const std::string& name, bool& found);
    bool setLightingProp(slc::Interp& in, const std::string& name, const slc::Value& v, int line);
    void prepareNew(int rootId);   // play-mode state for objects created by scripts
    void fire(int owner, const char* event, const std::vector<slc::Value>& args);
};

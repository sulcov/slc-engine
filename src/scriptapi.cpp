#include "anim.h"
#include "scriptapi.h"
#include <map>
#include "vfx.h"
#include "json.h"
#include <cctype>
#include "physics.h"
#include "sounds.h"
#include "audio.h"
#include <algorithm>

using slc::Value;
using slc::Type;
using slc::Interp;

static const float DEG = PI / 180.0f;

// ---------------------------------------------------------------- names

static const char* behaviorKey(Behavior b) {
    switch (b) {
        case Behavior::Rotate:  return "Spin";
        case Behavior::Bob:     return "Bob";
        case Behavior::Collect: return "Collectible";
        case Behavior::Lava:    return "Lava";
        case Behavior::Goal:    return "Goal";
        default:                return "None";
    }
}

static const char* shapeKeyName(Shape s) {
    switch (s) {
        case Shape::Sphere:   return "Sphere";
        case Shape::Cylinder: return "Cylinder";
        case Shape::Pyramid:  return "Pyramid";
        case Shape::Ramp:     return "Ramp";
        case Shape::Spawn:    return "Spawn";
        default:              return "Cube";
    }
}

static const char* classOf(Kind k) {
    switch (k) {
        case Kind::Part:     return "Part";
        case Kind::Model:    return "Model";
        case Kind::Folder:   return "Folder";
        case Kind::Light:    return "Light";
        case Kind::MeshPart: return "MeshPart";
        case Kind::Script:   return "Script";
        case Kind::Sound:    return "Sound";
        case Kind::Frame:    return "Frame";
        case Kind::TextLabel:  return "TextLabel";
        case Kind::TextButton: return "TextButton";
        case Kind::ImageLabel: return "ImageLabel";
        case Kind::Effect:   return "Effect";
        case Kind::Animation: return "Animation";
        case Kind::TextBox: return "TextBox";
        default:             return "?";
    }
}

const char* keyName(int k) {
    static char letter[2];
    if (k >= plat::KEY_A && k <= plat::KEY_Z) { letter[0] = (char)('A' + (k - plat::KEY_A)); letter[1] = 0; return letter; }
    if (k >= plat::KEY_0 && k <= plat::KEY_9) { letter[0] = (char)('0' + (k - plat::KEY_0)); letter[1] = 0; return letter; }
    switch (k) {
        case plat::KEY_SPACE: return "Space";
        case plat::KEY_SHIFT: return "Shift";
        case plat::KEY_CTRL: return "Ctrl";
        case plat::KEY_ALT: return "Alt";
        case plat::KEY_ENTER: return "Enter";
        case plat::KEY_BACKSPACE: return "Backspace";
        case plat::KEY_DELETE: return "Delete";
        case plat::KEY_TAB: return "Tab";
        case plat::KEY_LEFT: return "Left";
        case plat::KEY_RIGHT: return "Right";
        case plat::KEY_UP: return "Up";
        case plat::KEY_DOWN: return "Down";
        case plat::KEY_HOME: return "Home";
        case plat::KEY_END: return "End";
        default: return "";
    }
}

int keyFromName(const std::string& name) {
    auto low = [](std::string t) { for (char& c : t) c = (char)std::tolower((unsigned char)c); return t; };
    std::string n = low(name);
    for (int k = 0; k < plat::KEY_COUNT; ++k) {
        const char* kn = keyName(k);
        if (*kn) { std::string a = low(kn); if (a == n) return k; }
    }
    return -1;
}

static int mouseFromName(const std::string& n) {
    if (n == "Left") return plat::MOUSE_LEFT;
    if (n == "Right") return plat::MOUSE_RIGHT;
    if (n == "Middle") return plat::MOUSE_MIDDLE;
    return -1;
}

std::string ScriptRuntime::className(int id) const {
    if (id == GAME_ID) return "Game";
    if (id == PLAYER_ID) return "Player";
    if (id == CONTROLS_ID) return "Controls";
    if (id == DATASAVE_ID) return "DataSave";
    if (id == MULTI_ID) return "Multiplayer";
    if (id == CAMERA_ID) return "Camera";
    if (id <= SIGNAL_BASE) return "Signal";
    if (isService(id)) return serviceName(id);
    const Entity* e = ctx.scene ? ctx.scene->find(id) : nullptr;
    return e ? classOf(e->kind) : "?";
}

std::string ScriptRuntime::objectName(int id) {
    if (id == GAME_ID) return "game";
    if (id == PLAYER_ID) return "Player";
    if (id == CONTROLS_ID) return "Controls";
    if (id == DATASAVE_ID) return "DataSave";
    if (id == MULTI_ID) return "Multiplayer";
    if (id == CAMERA_ID) return "Camera";
    if (id <= SIGNAL_BASE) return "Signal";
    if (isService(id)) return serviceName(id);
    const Entity* e = ctx.scene->find(id);
    return e ? e->name : "(destroyed object)";
}

// ---------------------------------------------------------------- argument helpers

static double num(Interp& in, const Value& v, const std::string& what, int line) {
    if (v.t != Type::Number) in.error(what + " must be a number, not " + slc::typeName(v.t), line);
    return v.n;
}
static bool boolean(Interp& in, const Value& v, const std::string& what, int line) {
    if (v.t != Type::Bool) in.error(what + " must be true or false, not " + slc::typeName(v.t), line);
    return v.b;
}
static vec3 vector(Interp& in, const Value& v, const std::string& what, int line) {
    if (v.t != Type::Vector) in.error(what + " must be a Vector(x, y, z), not " + slc::typeName(v.t), line);
    return v.v;
}
static vec3 color(Interp& in, const Value& v, const std::string& what, int line) {
    if (v.t != Type::Color) in.error(what + " must be a Color(r, g, b) or rgb(r, g, b), not " + slc::typeName(v.t), line);
    return v.v;
}
static std::string text(Interp& in, const Value& v, const std::string& what, int line) {
    if (v.t != Type::String) in.error(what + " must be text, not " + slc::typeName(v.t), line);
    return v.s;
}

// ---------------------------------------------------------------- lifecycle

void ScriptRuntime::start(const ScriptContext& c) {
    stop();
    ctx = c;
    active = true;
    time = 0;
    // collect first: running a script may add or remove objects
    std::vector<int> ids;
    for (const Entity& e : ctx.scene->entities)
        if (e.kind == Kind::Script && e.live && e.visible && !e.module) ids.push_back(e.id);
    for (int id : ids) {
        const Entity* e = ctx.scene->find(id);
        if (!e) continue;
        Runner r;
        r.scriptId = id;
        r.interp = std::make_unique<Interp>(this, e->name);
        installGlobals(*r.interp, id);
        std::string src = e->source;
        runners.push_back(std::move(r));
        runners.back().interp->run(src);
    }
}

void ScriptRuntime::attach(const ScriptContext& c) {
    stop();
    ctx = c;
}

bool ScriptRuntime::runCommand(const std::string& code, const std::string& name) {
    Interp in(this, name);
    installGlobals(in, 0);
    bool ok = in.run(code);
    // nothing it connected can run later: the interpreter is gone
    conns.clear();
    timers.clear();
    return ok;
}

bool ScriptRuntime::reloadScript(int id, const std::string& source) {
    if (!active) return false;
    const Entity* e = ctx.scene->find(id);
    if (!e || e->kind != Kind::Script) return false;
    for (Runner& r : runners) {
        if (r.scriptId != id) continue;
        slc::Interp* old = r.interp.get();
        conns.erase(std::remove_if(conns.begin(), conns.end(), [old](const Conn& c) { return c.in == old; }), conns.end());
        timers.erase(std::remove_if(timers.begin(), timers.end(), [old](const Timer& t) { return t.in == old; }), timers.end());
        r.interp = std::make_unique<Interp>(this, e->name);
        installGlobals(*r.interp, id);
        return r.interp->run(source);
    }
    // it wasn't running yet (e.g. it was disabled): start it now
    Runner r;
    r.scriptId = id;
    r.interp = std::make_unique<Interp>(this, e->name);
    installGlobals(*r.interp, id);
    runners.push_back(std::move(r));
    return runners.back().interp->run(source);
}

void ScriptRuntime::stop() {
    active = false;
    conns.clear();
    timers.clear();
    runners.clear();
    modules.clear();
    moduleInterps.clear();
}

void ScriptRuntime::resetShared() {
    shared = Value::newMap();
    nextSignal = 1;
}

void ScriptRuntime::guiEvent(int id, const char* event, const std::vector<Value>& args) { fire(id, event, args); }

Value ScriptRuntime::require(Interp& in, int id, int line) {
    const Entity* e = ctx.scene ? ctx.scene->find(id) : nullptr;
    if (!e || e->kind != Kind::Script) in.error("require() needs a Script (with Module on)", line);
    for (Module& m : modules) {
        if (m.scriptId != id) continue;
        if (m.loading) in.error("'" + e->name + "' and another module require each other", line);
        return m.result;
    }
    // runs once; everyone who requires it gets the same value (lists and maps are shared)
    modules.push_back({id, Value(), true});
    auto mi = std::make_unique<Interp>(this, e->name);
    installGlobals(*mi, id);
    std::string src = e->source;
    Interp* raw = mi.get();
    moduleInterps.push_back(std::move(mi));
    bool ok = raw->run(src);
    for (Module& m : modules)
        if (m.scriptId == id) { m.loading = false; m.result = ok ? raw->result() : Value(); return m.result; }
    return Value();
}

void ScriptRuntime::update(float dt) {
    if (!active) return;
    time += dt;
    // scripts whose Source a script changed: start them again with the new code (not while they run)
    if (!pendingReload.empty()) {
        std::vector<int> ids;
        ids.swap(pendingReload);
        for (int sid : ids) {
            const Entity* e = ctx.scene->find(sid);
            if (e && e->kind == Kind::Script && e->visible && !e->module) reloadScript(sid, e->source);
        }
    }
    // game.Update handlers (iterate by index: handlers may connect new ones)
    size_t n = conns.size();
    for (size_t i = 0; i < n && i < conns.size(); ++i) {
        if (!conns[i].alive || conns[i].owner != GAME_ID || conns[i].event != "Update") continue;
        Conn c = conns[i];
        c.in->callSafe(c.fn, {Value::number(dt)});
    }
    // timers
    n = timers.size();
    for (size_t i = 0; i < n && i < timers.size(); ++i) {
        if (!timers[i].alive || timers[i].next > time) continue;
        Timer t = timers[i];
        if (t.repeat) timers[i].next = std::max(t.next + t.interval, time);
        else timers[i].alive = false;
        t.in->callSafe(t.fn, {});
    }
    conns.erase(std::remove_if(conns.begin(), conns.end(), [](const Conn& c) { return !c.alive; }), conns.end());
    timers.erase(std::remove_if(timers.begin(), timers.end(), [](const Timer& t) { return !t.alive; }), timers.end());
}

void ScriptRuntime::fire(int owner, const char* event, const std::vector<Value>& args) {
    if (!active) return;
    size_t n = conns.size();
    for (size_t i = 0; i < n && i < conns.size(); ++i) {
        if (!conns[i].alive || conns[i].owner != owner || conns[i].event != event) continue;
        Conn c = conns[i];
        c.in->callSafe(c.fn, args);
    }
}

void ScriptRuntime::touched(int partId) { fire(partId, "Touched", {Value::object(PLAYER_ID)}); }
void ScriptRuntime::clicked(int buttonId) { fire(buttonId, "Clicked", {}); }
void ScriptRuntime::soundEnded(int soundId) { fire(soundId, "Ended", {}); }
void ScriptRuntime::animationFinished(int animId) { fire(animId, "Finished", {}); }

static Value fromJson(const json::Value& j);

void ScriptRuntime::multiplayerEvents() {
    if (!ctx.net) return;
    net::Session& s = *ctx.net;
    std::vector<int> joined, left;
    std::vector<net::Message> msgs;
    joined.swap(s.joinedIds);
    left.swap(s.leftIds);
    msgs.swap(s.inbox);
    for (int id : joined) fire(MULTI_ID, "PlayerJoined", {Value::string(s.nameOf(id))});
    for (int id : left) fire(MULTI_ID, "PlayerLeft", {Value::string(s.nameOf(id))});
    for (const net::Message& m : msgs) {
        json::Value v;
        if (!json::tryParse(m.value, v)) v = json::Value();
        fire(MULTI_ID, "Received", {Value::string(m.name), fromJson(v), Value::string(s.nameOf(m.from))});
    }
}
void ScriptRuntime::controlEvent(const char* event, const Value& arg) { fire(CONTROLS_ID, event, {arg}); }

// ---------------------------------------------------------------- DataSave values

static json::Value toJson(Interp& in, const Value& v, int line, int depth = 0) {
    if (depth > 50) in.error("DataSave: the value is nested too deeply", line);
    switch (v.t) {
        case Type::Nil: return json::Value();
        case Type::Bool: return json::Value(v.b);
        case Type::Number: return json::Value(v.n);
        case Type::String: return json::Value(v.s);
        case Type::List: {
            json::Value a = json::Value::array();
            for (const Value& x : *v.list) a.push(toJson(in, x, line, depth + 1));
            return a;
        }
        case Type::Map: {
            json::Value o = json::Value::object();
            for (const auto& kv : *v.map) o[kv.first] = toJson(in, kv.second, line, depth + 1);
            return o;
        }
        case Type::Vector:
        case Type::Color: {
            json::Value o = json::Value::object();
            json::Value a = json::Value::array();
            a.push(v.v.x); a.push(v.v.y); a.push(v.v.z);
            o[v.t == Type::Vector ? "$vector" : "$color"] = a;
            return o;
        }
        default:
            in.error(std::string("DataSave can keep numbers, text, true/false, lists, maps, vectors and colors - not ") +
                     slc::typeName(v.t) + " (save its Name or Position instead)", line);
    }
}

static Value fromJson(const json::Value& j) {
    switch (j.type) {
        case json::Value::Type::Null: return Value();
        case json::Value::Type::Bool: return Value::boolean(j.b);
        case json::Value::Type::Number: return Value::number(j.n);
        case json::Value::Type::String: return Value::string(j.s);
        case json::Value::Type::Array: {
            Value l = Value::newList();
            for (const json::Value& x : j.arr) l.list->push_back(fromJson(x));
            return l;
        }
        case json::Value::Type::Object: {
            for (const char* tag : {"$vector", "$color"}) {
                const json::Value* a = j.find(tag);
                if (a && j.size() == 1 && a->isArray() && a->arr.size() == 3) {
                    vec3 v{(float)a->arr[0].num(), (float)a->arr[1].num(), (float)a->arr[2].num()};
                    return tag[1] == 'v' ? Value::vector(v) : Value::color(v);
                }
            }
            Value m = Value::newMap();
            for (const auto& kv : j.obj) (*m.map)[kv.first] = fromJson(kv.second);
            return m;
        }
    }
    return Value();
}

void ScriptRuntime::output(const std::string& t, bool error) {
    if (ctx.output) ctx.output(t, error);
}

// ---------------------------------------------------------------- globals

void ScriptRuntime::installGlobals(Interp& in, int scriptId) {
    in.setGlobal("game", Value::object(GAME_ID));
    in.setGlobal("workspace", Value::object(WORKSPACE));
    in.setGlobal("gui", Value::object(GUI_SERVICE));
    in.setGlobal("Controls", Value::object(CONTROLS_ID));
    in.setGlobal("DataSave", Value::object(DATASAVE_ID));
    in.setGlobal("Multiplayer", Value::object(MULTI_ID));
    in.setGlobal("Camera", Value::object(CAMERA_ID));
    in.setGlobal("shared", shared);
    in.setGlobal("script", Value::object(scriptId));
    in.setGlobal("Signal", Value::nativeFn("Signal", [this](Interp&, std::vector<Value>&, int) {
        return Value::object(SIGNAL_BASE - nextSignal++);
    }));
    in.setGlobal("require", Value::nativeFn("require", [this](Interp& in, std::vector<Value>& a, int line) {
        if (a.empty() || a[0].t != Type::Object) in.error("use: require(workspace.MyModule) - a Script with Module on", line);
        return require(in, a[0].id, line);
    }));
    in.setGlobal("after", Value::nativeFn("after", [this](Interp& in, std::vector<Value>& a, int line) {
        if (a.size() < 2 || a[1].t != Type::Function) in.error("use: after(seconds, function() ... end)", line);
        double s = num(in, a[0], "the delay", line);
        Timer t{nextHandle++, time + s, 0, false, a[1], &in};
        timers.push_back(t);
        return Value::handle(t.id, "timer");
    }));
    in.setGlobal("every", Value::nativeFn("every", [this](Interp& in, std::vector<Value>& a, int line) {
        if (a.size() < 2 || a[1].t != Type::Function) in.error("use: every(seconds, function() ... end)", line);
        double s = num(in, a[0], "the interval", line);
        if (s < 0.01) s = 0.01;
        Timer t{nextHandle++, time + s, s, true, a[1], &in};
        timers.push_back(t);
        return Value::handle(t.id, "timer");
    }));
    in.setGlobal("wait", Value::nativeFn("wait", [](Interp& in, std::vector<Value>&, int line) -> Value {
        in.error("SLC has no wait() - use after(seconds, function() ... end) or every(seconds, ...)", line);
    }));
    in.setGlobal("message", Value::nativeFn("message", [this](Interp& in, std::vector<Value>& a, int line) {
        if (a.empty()) in.error("use: message(\"text\", seconds)", line);
        float secs = a.size() > 1 ? (float)num(in, a[1], "the time", line) : 3.0f;
        if (ctx.message) ctx.message(in.toString(a[0]), secs);
        return Value();
    }));
    in.setGlobal("time", Value::nativeFn("time", [this](Interp&, std::vector<Value>&, int) { return Value::number(time); }));
    in.setGlobal("new", Value::nativeFn("new", [this](Interp& in, std::vector<Value>& a, int line) {
        const char* classes = "Part, Light, Model, Folder, Sound, Frame, TextLabel, TextButton, TextBox, ImageLabel, Effect, Animation";
        if (a.empty()) in.error(std::string("use: new(\"Part\") - classes: ") + classes, line);
        std::string cls = text(in, a[0], "the class name", line);
        Kind k = Kind::Count;
        for (Kind c : {Kind::Part, Kind::Light, Kind::Model, Kind::Folder, Kind::Sound, Kind::Frame, Kind::TextLabel,
                       Kind::TextButton, Kind::TextBox, Kind::ImageLabel, Kind::Effect, Kind::Animation})
            if (cls == classOf(c)) k = c;
        if (k == Kind::Count) in.error("new() can create " + std::string(classes) + ", not '" + cls + "'", line);
        Entity& e = ctx.scene->add(k, Shape::Cube, NO_PARENT);
        e.name = cls;
        int id = e.id;
        if (a.size() > 1 && a[1].t == Type::Object) setProp(in, id, "Parent", a[1], line);
        prepareNew(id);
        ctx.scene->refresh();
        return Value::object(id);
    }));
}

void ScriptRuntime::prepareNew(int rootId) {
    std::vector<int> all{rootId};
    ctx.scene->descendants(rootId, all);
    for (int id : all) {
        Entity* e = ctx.scene->find(id);
        if (!e) continue;
        e->basePos = e->pos;
        e->baseRotY = e->rot.y;
        e->time = 0;
        e->collected = false;
    }
}

// ---------------------------------------------------------------- objects

void ScriptRuntime::checkAlive(Interp& in, int id, int line) {
    if (id == GAME_ID || id == PLAYER_ID || id == CONTROLS_ID || id == DATASAVE_ID || id == MULTI_ID || id == CAMERA_ID || id <= SIGNAL_BASE || isService(id)) return;
    if (!ctx.scene->find(id)) in.error("this object was destroyed (check obj.Exists before using an object that may be gone)", line);
}

Entity* ScriptRuntime::entity(Interp& in, int id, int line) {
    Entity* e = ctx.scene->find(id);
    if (!e) in.error("this object was destroyed (check obj.Exists before using an object that may be gone)", line);
    return e;
}

Value ScriptRuntime::childByName(int parent, const std::string& name, bool recursive) {
    for (int c : ctx.scene->children(parent)) {
        const Entity* e = ctx.scene->find(c);
        if (e && e->name == name) return Value::object(c);
    }
    if (recursive)
        for (int c : ctx.scene->children(parent)) {
            Value v = childByName(c, name, true);
            if (!v.isNil()) return v;
        }
    return Value();
}

Value ScriptRuntime::lightingProp(const std::string& n, bool& found) {
    const Lighting& l = ctx.scene->lighting;
    found = true;
    if (n == "Preset") return Value::string(l.preset == 1 ? "Sunset" : l.preset == 2 ? "Night" : l.preset == 3 ? "Fog" : "Day");
    if (n == "SunHeight") return Value::number(l.sunPitch);
    if (n == "SunAngle") return Value::number(l.sunYaw);
    if (n == "SunPower") return Value::number(l.sunBrightness);
    if (n == "SunColor") return Value::color(l.sunColor);
    if (n == "Ambient") return Value::color(l.ambient);
    if (n == "SkyTop") return Value::color(l.skyTop);
    if (n == "SkyHorizon") return Value::color(l.skyHorizon);
    if (n == "FogColor") return Value::color(l.fogColor);
    if (n == "FogDensity") return Value::number(l.fogDensity);
    if (n == "Shadows") return Value::boolean(l.shadows);
    if (n == "ShadowDarkness") return Value::number(l.shadowStrength);
    if (n == "SunDisc") return Value::boolean(l.sunDisc);
    if (n == "Exposure") return Value::number(l.exposure);
    if (n == "Bloom") return Value::number(l.bloom);
    if (n == "SoftCorners") return Value::number(l.ao);
    if (n == "Reflections") return Value::boolean(l.reflections);
    if (n == "Contrast") return Value::number(l.contrast);
    if (n == "Saturation") return Value::number(l.saturation);
    if (n == "Warmth") return Value::number(l.temperature);
    if (n == "Vignette") return Value::number(l.vignette);
    if (n == "ShadowSoftness") return Value::number(l.shadowSoftness);
    if (n == "ContactShadows") return Value::number(l.contactShadows);
    if (n == "SunRays") return Value::number(l.sunRays);
    if (n == "BounceLight") return Value::number(l.bounceLight);
    found = false;
    return Value();
}

bool ScriptRuntime::setLightingProp(Interp& in, const std::string& n, const Value& v, int line) {
    Lighting& l = ctx.scene->lighting;
    if (n == "Preset") {
        std::string p = text(in, v, "Preset", line);
        int i = p == "Day" ? 0 : p == "Sunset" ? 1 : p == "Night" ? 2 : p == "Fog" ? 3 : -1;
        if (i < 0) in.error("Preset must be \"Day\", \"Sunset\", \"Night\" or \"Fog\"", line);
        applyPreset(l, i);
    }
    else if (n == "SunHeight") l.sunPitch = (float)num(in, v, n, line);
    else if (n == "SunAngle") l.sunYaw = (float)num(in, v, n, line);
    else if (n == "SunPower") l.sunBrightness = (float)num(in, v, n, line);
    else if (n == "SunColor") l.sunColor = color(in, v, n, line);
    else if (n == "Ambient") l.ambient = color(in, v, n, line);
    else if (n == "SkyTop") l.skyTop = color(in, v, n, line);
    else if (n == "SkyHorizon") l.skyHorizon = color(in, v, n, line);
    else if (n == "FogColor") l.fogColor = color(in, v, n, line);
    else if (n == "FogDensity") l.fogDensity = (float)num(in, v, n, line);
    else if (n == "Shadows") l.shadows = boolean(in, v, n, line);
    else if (n == "ShadowDarkness") l.shadowStrength = (float)num(in, v, n, line);
    else if (n == "SunDisc") l.sunDisc = boolean(in, v, n, line);
    else if (n == "Exposure") l.exposure = std::max(0.0f, (float)num(in, v, n, line));
    else if (n == "Bloom") l.bloom = std::max(0.0f, (float)num(in, v, n, line));
    else if (n == "SoftCorners") l.ao = std::max(0.0f, std::min(1.0f, (float)num(in, v, n, line)));
    else if (n == "Reflections") l.reflections = boolean(in, v, n, line);
    else if (n == "Contrast") l.contrast = (float)num(in, v, n, line);
    else if (n == "Saturation") l.saturation = (float)num(in, v, n, line);
    else if (n == "Warmth") l.temperature = (float)num(in, v, n, line);
    else if (n == "Vignette") l.vignette = std::max(0.0f, std::min(1.0f, (float)num(in, v, n, line)));
    else if (n == "ShadowSoftness") l.shadowSoftness = clampf((float)num(in, v, n, line), 0, 1);
    else if (n == "ContactShadows") l.contactShadows = clampf((float)num(in, v, n, line), 0, 1);
    else if (n == "SunRays") l.sunRays = clampf((float)num(in, v, n, line), 0, 2);
    else if (n == "BounceLight") l.bounceLight = clampf((float)num(in, v, n, line), 0, 2);
    else return false;
    return true;
}

Value ScriptRuntime::getProp(Interp& in, int id, const std::string& n, int line) {
    if (id == GAME_ID) {
        if (n == "Workspace") return Value::object(WORKSPACE);
        if (n == "Lighting") return Value::object(LIGHTING);
        if (n == "GameStorage") return Value::object(GAMESTORAGE);
        if (n == "GUI") return Value::object(GUI_SERVICE);
        if (n == "Controls") return Value::object(CONTROLS_ID);
        if (n == "DataSave") return Value::object(DATASAVE_ID);
        if (n == "Multiplayer") return Value::object(MULTI_ID);
        if (n == "Player") return Value::object(PLAYER_ID);
        if (n == "Update") return Value::event(GAME_ID, "Update");
        if (n == "Time") return Value::number(time);
        if (n == "Camera") return Value::object(CAMERA_ID);
        if (n == "SceneName") return Value::string(ctx.sceneName);
        if (n == "Fullscreen") return Value::boolean(ctx.getFullscreen && ctx.getFullscreen());
        in.error("'" + n + "' is not part of game (try Workspace, Lighting, GameStorage, GUI, Player, Controls, DataSave, Update, Time)", line);
    }
    if (id == CONTROLS_ID) {
        static ControlsState none;
        const ControlsState& c = ctx.controls ? *ctx.controls : none;
        if (n == "KeyPress" || n == "KeyRelease" || n == "MousePress" || n == "MouseRelease" || n == "Scroll")
            return Value::event(CONTROLS_ID, n);
        if (n == "MousePosition") return Value::vector(c.mousePos);
        if (n == "MouseMove") return Value::vector(c.mouseMove);
        if (n == "Target") return c.target && ctx.scene->find(c.target) ? Value::object(c.target) : Value();
        if (n == "TargetPoint") return c.target ? Value::vector(c.targetPoint) : Value();
        if (n == "TargetDistance") return c.target ? Value::number(c.targetDist) : Value();
        if (n == "DefaultKeys") return Value::boolean(c.defaultKeys);
        if (n == "Name" || n == "ClassName") return Value::string("Controls");
        in.error("'" + n + "' is not part of Controls (try KeyPress, KeyRelease, MousePress, MouseRelease, Scroll, "
                 "MousePosition, MouseMove, Target, TargetPoint, TargetDistance, DefaultKeys, :IsDown(key))", line);
    }
    if (id == MULTI_ID) {
        const net::Session* s = ctx.net && ctx.net->active() ? ctx.net : nullptr;
        if (n == "PlayerJoined" || n == "PlayerLeft" || n == "Received") return Value::event(MULTI_ID, n);
        if (n == "Active") return Value::boolean(s != nullptr);
        if (n == "IsHost") return Value::boolean(!s || s->isHost());   // playing alone: you are the host
        if (n == "Code") return s ? Value::string(s->code()) : Value();
        if (n == "MyName") return Value::string(s ? s->myName() : "Player");
        if (n == "Players") {
            Value l = Value::newList();
            l.list->push_back(Value::string(s ? s->myName() : "Player"));
            if (s) for (const net::PlayerInfo& p : s->others()) l.list->push_back(Value::string(p.name));
            return l;
        }
        if (n == "Count") return Value::number(s ? 1.0 + s->others().size() : 1.0);
        if (n == "Name" || n == "ClassName") return Value::string("Multiplayer");
        in.error("'" + n + "' is not part of Multiplayer (try Active, IsHost, Code, MyName, Players, Count, PlayerJoined, PlayerLeft, "
                 "Received, :Send(name, value), :PositionOf(player))", line);
    }
    if (id == DATASAVE_ID) {
        if (n == "Count") return Value::number(ctx.dataSave ? (double)ctx.dataSave->size() : 0);
        if (n == "Name" || n == "ClassName") return Value::string("DataSave");
        in.error("'" + n + "' is not part of DataSave (use DataSave:Get(\"key\") and DataSave:Set(\"key\", value))", line);
    }
    if (id == CAMERA_ID) {
        static CameraState none;
        const CameraState& c = ctx.camera ? *ctx.camera : none;
        if (n == "Mode") return Value::string(c.mode == 1 ? "Fixed" : "FirstPerson");
        if (n == "Position") return Value::vector(c.pos);
        if (n == "LookDirection") return Value::vector(c.dir);
        if (n == "FieldOfView") return Value::number(c.fov);
        if (n == "Name" || n == "ClassName") return Value::string("Camera");
        in.error("'" + n + "' is not part of the Camera (try Mode, Position, LookDirection, FieldOfView, :LookAt(point))", line);
    }
    if (id <= SIGNAL_BASE) {
        if (n == "Fired") return Value::event(id, "Fired");
        if (n == "Name" || n == "ClassName") return Value::string("Signal");
        in.error("a Signal has :Connect(function), :Fire(...) and the event Fired", line);
    }
    if (id == WORKSPACE && n == "Camera") return Value::object(CAMERA_ID);
    if (id == PLAYER_ID) {
        Player& p = *ctx.player;
        if (n == "Position") return Value::vector(p.pos);
        if (n == "Velocity") return Value::vector(p.vel);
        if (n == "WalkSpeed") return Value::number(p.walkSpeed);
        if (n == "SprintSpeed") return Value::number(p.sprintSpeed);
        if (n == "JumpPower") return Value::number(p.jumpSpeed);
        if (n == "OnGround") return Value::boolean(p.onGround);
        if (n == "LookDirection") return Value::vector(ctx.lookDir ? *ctx.lookDir : vec3(0, 0, -1));
        if (n == "MouseFree") return Value::boolean(ctx.mouseFree && *ctx.mouseFree);
        if (n == "Name") return Value::string("Player");
        if (n == "ClassName") return Value::string("Player");
        in.error("'" + n + "' is not a property of the Player (try Position, Velocity, WalkSpeed, SprintSpeed, JumpPower, OnGround, LookDirection, MouseFree)", line);
    }
    if (n == "Exists") return Value::boolean(isService(id) || ctx.scene->find(id) != nullptr);   // never an error
    if (n == "ClassName") { checkAlive(in, id, line); return Value::string(className(id)); }
    if (isService(id)) {
        if (n == "Name") return Value::string(serviceName(id));
        if (n == "Parent") return Value::object(GAME_ID);
        if (id == WORKSPACE && n == "Gravity") return Value::number(ctx.scene->gravity);
        if (id == WORKSPACE && n == "DrawDistance") return Value::number(ctx.scene->drawDistance);
        if (id == LIGHTING) {
            bool found;
            Value v = lightingProp(n, found);
            if (found) return v;
        }
        Value c = childByName(id, n, false);
        if (!c.isNil()) return c;
        in.error("'" + n + "' is not a property or child of " + serviceName(id), line);
    }

    Entity& e = *entity(in, id, line);
    if (n == "Name") return Value::string(e.name);
    if (n == "Parent") {
        if (e.parent == NO_PARENT) return Value();
        return Value::object(e.parent);
    }
    bool part = e.isGeometry();
    if (e.hasTransform()) {
        if (n == "Position") return Value::vector(e.pos);
        if (n == "Color") return Value::color(e.color);
        if (n == "Pivot") return Value::vector(e.pos);
    }
    if (part) {
        if (n == "Rotation") return Value::vector(e.rot);
        if (n == "Size") return Value::vector(e.scale);
        if (n == "Texture") return Value::string(e.texture);
        if (n == "Material") return Value::string(materialName(e.material));
        if (n == "Roughness") return Value::number(e.roughness);
        if (n == "Metalness") return Value::number(e.metalness);
        if (n == "NormalMap") return Value::string(e.normalMap);
        if (n == "Tiling") return Value::number(e.texScale);
        if (n == "Solid") return Value::boolean(e.solid);
        if (n == "Visible") return Value::boolean(e.visible);
        if (n == "Glow") return Value::boolean(e.glow);
        if (n == "Transparency") return Value::number(e.transparency);
        if (n == "Checker") return Value::boolean(e.checker > 0);
        if (n == "CastsShadow") return Value::boolean(e.castShadow);
        if (n == "Behavior") return Value::string(behaviorKey(e.behavior));
        if (n == "Touched") return Value::event(id, "Touched");
        if (e.kind == Kind::Part && n == "Shape") return Value::string(shapeKeyName(e.shape));
        if (e.kind == Kind::MeshPart && n == "Mesh") return Value::string(e.mesh);
        if (n == "Frozen") return Value::boolean(e.frozen);
        if (n == "Velocity") return Value::vector(e.vel);
        if (n == "Mass") return Value::number(physics::mass(e));
    }
    if (e.kind == Kind::Animation) {
        if (n == "Length") return Value::number(e.length);
        if (n == "Speed") return Value::number(e.animSpeed);
        if (n == "Looped") return Value::boolean(e.looped);
        if (n == "Autoplay") return Value::boolean(e.autoplay);
        if (n == "Playing") return Value::boolean(e.animPlaying);
        if (n == "Time") return Value::number(e.animTime);
        if (n == "Finished") return Value::event(id, "Finished");
    }
    if (e.kind == Kind::Sound) {
        if (n == "SoundFile") return Value::string(e.audio);
        if (n == "Volume") return Value::number(e.volume);
        if (n == "Pitch") return Value::number(e.pitch);
        if (n == "Looped") return Value::boolean(e.looped);
        if (n == "Autoplay") return Value::boolean(e.autoplay);
        if (n == "Range") return Value::number(e.range);
        if (n == "Playing") return Value::boolean(sounds::playing(e));
        if (n == "Paused") return Value::boolean(sounds::paused(e));
        if (n == "TimePosition") return Value::number(sounds::position(e));
        if (n == "TimeLength") return Value::number(audio::length(e.audio));
        if (n == "Ended") return Value::event(id, "Ended");
    }
    if (e.kind == Kind::Effect) {
        if (n == "Enabled") return Value::boolean(e.visible);
        if (n == "Rate") return Value::number(e.rate);
        if (n == "Burst") return Value::number(e.burst);
        if (n == "LifeMin") return Value::number(e.lifeMin);
        if (n == "LifeMax") return Value::number(e.lifeMax);
        if (n == "SpeedMin") return Value::number(e.speedMin);
        if (n == "SpeedMax") return Value::number(e.speedMax);
        if (n == "Spread") return Value::number(e.spread);
        if (n == "Direction") return Value::vector(e.dir);
        if (n == "Gravity") return Value::number(e.fxGravity);
        if (n == "Drag") return Value::number(e.drag);
        if (n == "StartSize") return Value::number(e.sizeStart);
        if (n == "EndSize") return Value::number(e.sizeEnd);
        if (n == "StartColor") return Value::color(e.color);
        if (n == "EndColor") return Value::color(e.colorEnd);
        if (n == "StartOpacity") return Value::number(e.alphaStart);
        if (n == "EndOpacity") return Value::number(e.alphaEnd);
        if (n == "Look") return Value::string(e.look == 1 ? "Square" : e.look == 2 ? "Spark" : "Soft");
        if (n == "Glow") return Value::boolean(e.glow);
        if (n == "Area") return Value::vector(e.area);
        if (n == "Limit") return Value::number(e.limit);
        if (n == "Count") return Value::number(vfx::count(id));
    }
    if (e.isGui()) {
        if (n == "Visible") return Value::boolean(e.visible);
        if (n == "Position") return Value::vector({e.gpos.ox, e.gpos.oy, 0});
        if (n == "Size") return Value::vector({e.gsize.ox, e.gsize.oy, 0});
        if (n == "PositionScale") return Value::vector({e.gpos.sx, e.gpos.sy, 0});
        if (n == "SizeScale") return Value::vector({e.gsize.sx, e.gsize.sy, 0});
        if (n == "AnchorPoint") return Value::vector({e.anchor.x, e.anchor.y, 0});
        if (n == "BackgroundColor" || n == "Color") return Value::color(e.color);
        if (n == "BackgroundOpacity") return Value::number(e.bgAlpha);
        if (n == "BorderSize") return Value::number(e.border);
        if (n == "BorderColor") return Value::color(e.borderColor);
        if (n == "AbsolutePosition" || n == "AbsoluteSize") {
            float x = 0, y = 0, w = 0, h = 0;
            if (ctx.guiRect) ctx.guiRect(id, x, y, w, h);
            return n == "AbsolutePosition" ? Value::vector({x, y, 0}) : Value::vector({w, h, 0});
        }
        if (n == "ZIndex") return Value::number(e.zindex);
        if (n == "Rotation") return Value::number(e.grot);
        if (n == "ClipChildren") return Value::boolean(e.clipChildren);
        if (n == "Scrollable") return Value::boolean(e.scrollable);
        if (n == "ScrollY") return Value::number(e.scrollY);
        if (n == "ScrollHeight") return Value::number(ctx.guiContentHeight ? ctx.guiContentHeight(id) : 0);
        if (n == "MousePassThrough") return Value::boolean(e.mousePass);
        if (n == "Clicked" || n == "MouseDown" || n == "MouseUp" || n == "MouseEnter" || n == "MouseLeave" || n == "RightClicked")
            return Value::event(id, n);
        if (e.hasText()) {
            if (n == "Text") return Value::string(e.text);
            if (n == "TextColor") return Value::color(e.textColor);
            if (n == "TextTransparency") return Value::number(e.textTransparency);
            if (n == "TextSize") return Value::number(e.textSize);
            if (n == "TextAlign") return Value::string(e.align == 0 ? "Left" : e.align == 2 ? "Right" : "Center");
            if (n == "Font") { static const char* f[5] = {"Pixel", "Sans", "Bold", "Mono", "Title"}; return Value::string(f[std::max(0, std::min(4, e.font))]); }
        }
        if (e.kind == Kind::TextBox) {
            if (n == "PlaceholderText") return Value::string(e.placeholder);
            if (n == "NumbersOnly") return Value::boolean(e.numbersOnly);
            if (n == "Focused") return Value::boolean(ctx.guiFocus && *ctx.guiFocus == id);
            if (n == "Submitted" || n == "TextChanged") return Value::event(id, n);
        }
        if (e.kind == Kind::ImageLabel && n == "Image") return Value::string(e.texture);
    }
    if (e.kind == Kind::Light) {
        if (n == "Brightness") return Value::number(e.brightness);
        if (n == "Range") return Value::number(e.range);
        if (n == "Enabled") return Value::boolean(e.visible);
        if (n == "Rotation") return Value::vector(e.rot);
        if (n == "Type") return Value::string(e.spot ? "Spot" : "Point");
        if (n == "Angle") return Value::number(e.spotAngle);
        if (n == "Shadows") return Value::boolean(e.lightShadows);
        if (n == "Direction") return Value::vector(e.spotDirection());
    }
    if (e.kind == Kind::Script) {
        if (n == "Enabled") return Value::boolean(e.visible);
        if (n == "Source") return Value::string(e.source);
        if (n == "Module") return Value::boolean(e.module);
    }
    if (e.kind == Kind::Model) {
        if (n == "Rotation") return Value::vector(e.rot);
        if (n == "Velocity") return Value::vector(e.vel);
        if (n == "Frozen") return Value::boolean(e.frozen);
        if (n == "IsVehicle") return Value::boolean(e.vehicle);
        if (e.vehicle) {
            physics::VehicleState st;
            physics::vehicleState(id, st);
            const Entity::VehicleCfg& v = e.veh;
            if (n == "Speed") return Value::number(st.speed);
            if (n == "Gear") return Value::number(st.gear);
            if (n == "RPM") return Value::number(st.rpm);
            if (n == "Skidding") return Value::boolean(st.skidding);
            if (n == "Driver") return Value::boolean(ctx.driving && *ctx.driving == id);
            if (n == "Throttle" || n == "Steer" || n == "Brake" || n == "Handbrake") {
                float thr, br, sr;
                bool hb;
                physics::vehicleInput(id, thr, br, sr, hb);
                if (n == "Handbrake") return Value::boolean(hb);
                return Value::number(n == "Throttle" ? thr : n == "Steer" ? sr : br);
            }
            if (n == "Entered" || n == "Exited") return Value::event(id, n);
            if (n == "Mass") return Value::number(v.mass);
            if (n == "DriveForce") return Value::number(v.driveForce);
            if (n == "TopSpeed") return Value::number(v.topSpeed);
            if (n == "Gears") return Value::number(v.gears);
            if (n == "DriveBias") return Value::number(v.driveBias);
            if (n == "BrakeForce") return Value::number(v.brakeForce);
            if (n == "BrakeBias") return Value::number(v.brakeBias);
            if (n == "HandbrakeForce") return Value::number(v.handbrake);
            if (n == "SteeringLock") return Value::number(v.steerLock);
            if (n == "GripMax") return Value::number(v.gripMax);
            if (n == "GripMin") return Value::number(v.gripMin);
            if (n == "SlipAngle") return Value::number(v.slipAngle);
            if (n == "SuspensionStiffness") return Value::number(v.stiffness);
            if (n == "SuspensionDamping") return Value::number(v.damping);
            if (n == "SuspensionTravel") return Value::number(v.travel);
            if (n == "AntiRoll") return Value::number(v.antiRoll);
            if (n == "Downforce") return Value::number(v.downforce);
            if (n == "RollCentre") return Value::number(v.rollCentre);
            if (n == "CenterOfMass") return Value::vector(v.comOffset);
            if (n == "DrivingModel") return Value::string(v.mode ? "Simulation" : "Normal");
        }
    }
    if (e.isGroup() && n == "Pivot") {
        std::vector<int> all;
        ctx.scene->descendants(id, all);
        bool any = false;
        AABB box{};
        for (int d : all) {
            const Entity* c = ctx.scene->find(d);
            if (!c || !c->hasTransform()) continue;
            AABB b = c->bounds();
            if (!any) box = b;
            box.min = {std::fmin(box.min.x, b.min.x), std::fmin(box.min.y, b.min.y), std::fmin(box.min.z, b.min.z)};
            box.max = {std::fmax(box.max.x, b.max.x), std::fmax(box.max.y, b.max.y), std::fmax(box.max.z, b.max.z)};
            any = true;
        }
        return Value::vector(any ? (box.min + box.max) * 0.5f : vec3());
    }
    Value c = childByName(id, n, false);
    if (!c.isNil()) return c;
    in.error("'" + n + "' is not a property or child of " + e.name + " (" + classOf(e.kind) + ")", line);
}

void ScriptRuntime::setProp(Interp& in, int id, const std::string& n, const Value& v, int line) {
    if (id == GAME_ID) {
        if (n == "Fullscreen") { bool b = boolean(in, v, n, line); if (ctx.setFullscreen) ctx.setFullscreen(b); return; }
        in.error("game." + n + " can't be changed (only Fullscreen can)", line);
    }
    if (id == CONTROLS_ID) {
        if (n == "DefaultKeys") { if (ctx.controls) ctx.controls->defaultKeys = boolean(in, v, n, line); return; }
        in.error("Controls." + n + " can't be set (only DefaultKeys can)", line);
    }
    if (id == DATASAVE_ID) in.error("use DataSave:Set(\"" + n + "\", value) to save something", line);
    if (id == MULTI_ID) in.error("Multiplayer." + n + " can't be set", line);
    if (id <= SIGNAL_BASE) in.error("a Signal has nothing to set", line);
    if (id == CAMERA_ID) {
        if (!ctx.camera) return;
        CameraState& c = *ctx.camera;
        if (n == "Mode") {
            std::string m = text(in, v, n, line);
            if (m == "FirstPerson") c.mode = 0;
            else if (m == "Fixed") c.mode = 1;
            else in.error("Camera.Mode must be \"FirstPerson\" or \"Fixed\"", line);
            return;
        }
        if (n == "Position") { c.pos = vector(in, v, n, line); return; }
        if (n == "LookDirection") { vec3 d = vector(in, v, n, line); if (length(d) > 1e-5f) c.dir = normalize(d); return; }
        if (n == "FieldOfView") { c.fov = std::max(10.0f, std::min(120.0f, (float)num(in, v, n, line))); return; }
        in.error("Camera." + n + " can't be set (try Mode, Position, LookDirection, FieldOfView)", line);
    }
    if (id == PLAYER_ID) {
        Player& p = *ctx.player;
        if (n == "Position") { p.pos = vector(in, v, n, line); p.vel = {}; return; }
        if (n == "Velocity") { p.vel = vector(in, v, n, line); p.onGround = false; return; }
        if (n == "WalkSpeed") { p.walkSpeed = (float)num(in, v, n, line); return; }
        if (n == "SprintSpeed") { p.sprintSpeed = (float)num(in, v, n, line); return; }
        if (n == "JumpPower") { p.jumpSpeed = (float)num(in, v, n, line); return; }
        if (n == "MouseFree") { bool b = boolean(in, v, n, line); if (ctx.mouseFree) *ctx.mouseFree = b; return; }
        if (n == "LookDirection") {
            vec3 d = vector(in, v, n, line);
            if (ctx.camera && length(d) > 1e-5f) { ctx.camera->look = normalize(d); ctx.camera->lookRequest = true; }
            return;
        }
        in.error("the Player's '" + n + "' can't be set (try Position, Velocity, WalkSpeed, SprintSpeed, JumpPower, MouseFree, LookDirection)", line);
    }
    if (isService(id)) {
        if (id == WORKSPACE && n == "Gravity") { ctx.scene->gravity = (float)num(in, v, n, line); ctx.player->gravity = ctx.scene->gravity; return; }
        if (id == WORKSPACE && n == "DrawDistance") { ctx.scene->drawDistance = std::max(50.0f, std::min(5000.0f, (float)num(in, v, n, line))); return; }
        if (id == LIGHTING && setLightingProp(in, n, v, line)) return;
        in.error(std::string(serviceName(id)) + "." + n + " can't be set", line);
    }

    Entity& e = *entity(in, id, line);
    if (n == "Name") { e.name = in.toString(v); return; }
    if (n == "Parent") {
        int target = NO_PARENT;
        if (v.t == Type::Object) {
            target = v.id;
            if (target == GAME_ID || target == PLAYER_ID) in.error("Parent must be Workspace, GameStorage, an object or nil", line);
            checkAlive(in, target, line);
        } else if (!v.isNil()) {
            in.error("Parent must be an object or nil", line);
        }
        if (e.kind == Kind::Part && e.shape == Shape::Spawn && target == NO_PARENT) in.error("the player start can't be removed", line);
        if (!ctx.scene->setParent(id, target)) {
            if (target == LIGHTING) in.error("Lighting can't hold objects", line);
            const Entity* t = ctx.scene->find(target);
            bool guiTarget = target == GUI_SERVICE || (t && t->isGui());
            if (e.isGui() && !guiTarget) in.error("GUI elements go in game.GUI (or inside other GUI elements)", line);
            if (guiTarget) in.error("only GUI elements, Scripts and Sounds can go in GUI", line);
            if (t && (t->kind == Kind::Script || t->kind == Kind::Sound)) in.error("a " + std::string(classOf(t->kind)) + " can't hold objects", line);
            in.error("an object can't be put inside itself", line);
        }
        if (e.kind == Kind::Sound && !e.live) sounds::stop(e);
        return;
    }
    bool part = e.isGeometry();
    if (e.hasTransform()) {
        if (n == "Position" || n == "Pivot") { e.pos = vector(in, v, n, line); e.basePos = e.pos; return; }
        if (n == "Color") { e.color = color(in, v, n, line); return; }
    }
    if (part) {
        if (n == "Rotation") { e.rot = vector(in, v, n, line); e.baseRotY = e.rot.y; return; }
        if (n == "Size") {
            vec3 s = vector(in, v, n, line);
            e.scale = {std::fmax(s.x, 0.01f), std::fmax(s.y, 0.01f), std::fmax(s.z, 0.01f)};
            return;
        }
        if (n == "Texture") { e.texture = text(in, v, n, line); return; }
        if (n == "Material") {
            int m = materialFromName(text(in, v, n, line));
            if (m < 0) in.error("Material must be Plastic, Metal, Wood, Stone, Concrete, Brick, Glass, Fabric, Neon, Ice, Grass or Sand", line);
            applyMaterial(e, m);
            return;
        }
        if (n == "Roughness") { e.roughness = std::max(0.0f, std::min(1.0f, (float)num(in, v, n, line))); return; }
        if (n == "Metalness") { e.metalness = std::max(0.0f, std::min(1.0f, (float)num(in, v, n, line))); return; }
        if (n == "NormalMap") { e.normalMap = text(in, v, n, line); return; }
        if (n == "Tiling") { e.texScale = (float)num(in, v, n, line); return; }
        if (n == "Solid") { e.solid = boolean(in, v, n, line); return; }
        if (n == "Visible") { e.visible = boolean(in, v, n, line); return; }
        if (n == "Glow") { e.glow = boolean(in, v, n, line); return; }
        if (n == "Transparency") { e.transparency = std::max(0.0f, std::min(1.0f, (float)num(in, v, n, line))); return; }
        if (n == "Checker") { e.checker = boolean(in, v, n, line) ? 1.0f : 0.0f; return; }
        if (n == "CastsShadow") { e.castShadow = boolean(in, v, n, line); return; }
        if (n == "Behavior") {
            std::string b = text(in, v, n, line);
            for (int i = 0; i < (int)Behavior::Count; ++i)
                if (b == behaviorKey((Behavior)i)) { e.behavior = (Behavior)i; e.basePos = e.pos; e.time = 0; return; }
            in.error("Behavior must be \"None\", \"Spin\", \"Bob\", \"Collectible\", \"Lava\" or \"Goal\"", line);
        }
        if (n == "Frozen") { e.frozen = boolean(in, v, n, line); e.asleep = false; if (e.frozen) e.vel = {}; return; }
        if (n == "Velocity") { e.vel = vector(in, v, n, line); e.asleep = false; return; }
        if (e.kind == Kind::Part && n == "Shape") {
            std::string s = text(in, v, n, line);
            for (int i = 0; i < (int)Shape::Spawn; ++i)
                if (s == shapeKeyName((Shape)i)) { e.shape = (Shape)i; return; }
            in.error("Shape must be \"Cube\", \"Sphere\", \"Cylinder\", \"Pyramid\" or \"Ramp\"", line);
        }
    }
    if (e.kind == Kind::Light) {
        if (n == "Brightness") { e.brightness = (float)num(in, v, n, line); return; }
        if (n == "Range") { e.range = (float)num(in, v, n, line); return; }
        if (n == "Enabled") { e.visible = boolean(in, v, n, line); return; }
        if (n == "Type") {
            std::string s = text(in, v, n, line);
            if (s == "Point") e.spot = false;
            else if (s == "Spot") e.spot = true;
            else in.error("Type must be \"Point\" or \"Spot\"", line);
            return;
        }
        if (n == "Rotation") { e.rot = vector(in, v, n, line); return; }
        if (n == "Angle") { e.spotAngle = clampf((float)num(in, v, n, line), 1, 170); return; }
        if (n == "Shadows") { e.lightShadows = boolean(in, v, n, line); return; }
    }
    if (e.kind == Kind::Script && n == "Enabled") { e.visible = boolean(in, v, n, line); return; }
    if (e.kind == Kind::Script && n == "Source") {
        if (v.t != slc::Type::String) in.error("Source must be a string (the script's code)", line);
        e.source = v.s;
        if (active && e.live && e.visible && !e.module) pendingReload.push_back(id);   // runs the new code from the next frame
        return;
    }
    if (e.kind == Kind::Script && n == "Module") { e.module = boolean(in, v, n, line); return; }
    if (e.kind == Kind::Animation) {
        if (n == "Length") { e.length = std::max(0.05f, (float)num(in, v, n, line)); return; }
        if (n == "Speed") { e.animSpeed = (float)num(in, v, n, line); return; }
        if (n == "Looped") { e.looped = boolean(in, v, n, line); return; }
        if (n == "Autoplay") { e.autoplay = boolean(in, v, n, line); return; }
        if (n == "Playing") { if (boolean(in, v, n, line)) anim::play(*ctx.scene, e); else anim::pause(e); return; }
        if (n == "Time") { anim::setTime(*ctx.scene, e, (float)num(in, v, n, line)); return; }
    }
    if (e.kind == Kind::Sound) {
        if (n == "SoundFile") { e.audio = text(in, v, n, line); return; }
        if (n == "Volume") { e.volume = std::max(0.0f, (float)num(in, v, n, line)); return; }
        if (n == "Pitch") { e.pitch = std::max(0.05f, (float)num(in, v, n, line)); return; }
        if (n == "Looped") { e.looped = boolean(in, v, n, line); return; }
        if (n == "Autoplay") { e.autoplay = boolean(in, v, n, line); return; }
        if (n == "Range") { e.range = std::max(0.5f, (float)num(in, v, n, line)); return; }
        if (n == "Playing") { if (boolean(in, v, n, line)) sounds::resume(e); else sounds::pause(e); return; }
        if (n == "TimePosition") { sounds::setPosition(e, (float)num(in, v, n, line)); return; }
    }
    if (e.kind == Kind::Effect) {
        auto f = [&]() { return (float)num(in, v, n, line); };
        if (n == "Enabled") { e.visible = boolean(in, v, n, line); return; }
        if (n == "Rate") { e.rate = std::max(0.0f, f()); return; }
        if (n == "Burst") { e.burst = std::max(0, std::min(5000, (int)f())); return; }
        if (n == "LifeMin") { e.lifeMin = std::max(0.05f, f()); return; }
        if (n == "LifeMax") { e.lifeMax = std::max(0.05f, f()); return; }
        if (n == "SpeedMin") { e.speedMin = f(); return; }
        if (n == "SpeedMax") { e.speedMax = f(); return; }
        if (n == "Spread") { e.spread = std::max(0.0f, std::min(180.0f, f())); return; }
        if (n == "Direction") { e.dir = vector(in, v, n, line); return; }
        if (n == "Gravity") { e.fxGravity = f(); return; }
        if (n == "Drag") { e.drag = std::max(0.0f, f()); return; }
        if (n == "StartSize") { e.sizeStart = std::max(0.0f, f()); return; }
        if (n == "EndSize") { e.sizeEnd = std::max(0.0f, f()); return; }
        if (n == "StartColor" || n == "Color") { e.color = color(in, v, n, line); return; }
        if (n == "EndColor") { e.colorEnd = color(in, v, n, line); return; }
        if (n == "StartOpacity") { e.alphaStart = std::max(0.0f, std::min(1.0f, f())); return; }
        if (n == "EndOpacity") { e.alphaEnd = std::max(0.0f, std::min(1.0f, f())); return; }
        if (n == "Look") {
            std::string l = text(in, v, n, line);
            if (l == "Soft") e.look = 0; else if (l == "Square") e.look = 1; else if (l == "Spark") e.look = 2;
            else in.error("Look must be \"Soft\", \"Square\" or \"Spark\"", line);
            return;
        }
        if (n == "Glow") { e.glow = boolean(in, v, n, line); return; }
        if (n == "Area") { vec3 q = vector(in, v, n, line); e.area = {std::fabs(q.x), std::fabs(q.y), std::fabs(q.z)}; return; }
        if (n == "Limit") { e.limit = std::max(1, std::min(5000, (int)f())); return; }
        if (n == "Preset") {
            std::string p = text(in, v, n, line);
            for (int i = 0; i < EFFECT_PRESETS; ++i) {
                std::string pn = effectPresetName(i);
                std::string a = p;
                for (char& c : a) c = (char)std::toupper((unsigned char)c);
                if (a == pn) { vec3 keep = e.pos; applyEffectPreset(e, i); e.pos = keep; return; }
            }
            in.error("Preset must be Sparkle, Fire, Smoke, Sparks, Magic, Snow, Rain, Explosion, Fountain or Dust", line);
        }
    }
    if (e.isGui()) {
        auto v2 = [&](float& a, float& b) { vec3 q = vector(in, v, n, line); a = q.x; b = q.y; };
        if (n == "Visible") { e.visible = boolean(in, v, n, line); return; }
        if (n == "Position") { v2(e.gpos.ox, e.gpos.oy); return; }
        if (n == "Size") { v2(e.gsize.ox, e.gsize.oy); return; }
        if (n == "PositionScale") { v2(e.gpos.sx, e.gpos.sy); return; }
        if (n == "SizeScale") { v2(e.gsize.sx, e.gsize.sy); return; }
        if (n == "AnchorPoint") { v2(e.anchor.x, e.anchor.y); return; }
        if (n == "BackgroundColor" || n == "Color") { e.color = color(in, v, n, line); return; }
        if (n == "BackgroundOpacity") { e.bgAlpha = std::max(0.0f, std::min(1.0f, (float)num(in, v, n, line))); return; }
        if (n == "BorderSize") { e.border = std::max(0.0f, (float)num(in, v, n, line)); return; }
        if (n == "BorderColor") { e.borderColor = color(in, v, n, line); return; }
        if (n == "ZIndex") { e.zindex = (int)num(in, v, n, line); return; }
        if (n == "Rotation") { e.grot = (float)num(in, v, n, line); return; }
        if (n == "ClipChildren") { e.clipChildren = boolean(in, v, n, line); return; }
        if (n == "Scrollable") { e.scrollable = boolean(in, v, n, line); return; }
        if (n == "ScrollY") {
            float maxY = ctx.guiContentHeight && ctx.guiRect ? 0 : 1e9f;
            if (ctx.guiContentHeight && ctx.guiRect) {
                float x, y, w, h;
                if (ctx.guiRect(id, x, y, w, h)) maxY = std::max(0.0f, ctx.guiContentHeight(id) - h);
            }
            e.scrollY = std::max(0.0f, std::min(maxY, (float)num(in, v, n, line)));
            return;
        }
        if (n == "MousePassThrough") { e.mousePass = boolean(in, v, n, line); return; }
        if (e.kind == Kind::TextBox) {
            if (n == "PlaceholderText") { e.placeholder = in.toString(v); return; }
            if (n == "NumbersOnly") { e.numbersOnly = boolean(in, v, n, line); return; }
        }
        if (e.hasText()) {
            if (n == "Text") { e.text = in.toString(v); return; }
            if (n == "TextColor") { e.textColor = color(in, v, n, line); return; }
            if (n == "TextTransparency") { e.textTransparency = std::max(0.0f, std::min(1.0f, (float)num(in, v, n, line))); return; }
            if (n == "TextSize") { e.textSize = std::max(0.5f, std::min(16.0f, (float)num(in, v, n, line))); return; }
            if (n == "Font") {
                std::string f = text(in, v, n, line);
                static const char* names[5] = {"Pixel", "Sans", "Bold", "Mono", "Title"};
                for (int i = 0; i < 5; ++i) if (f == names[i]) { e.font = i; return; }
                in.error("Font must be \"Pixel\", \"Sans\", \"Bold\", \"Mono\" or \"Title\"", line);
            }
            if (n == "TextAlign") {
                std::string a = text(in, v, n, line);
                if (a == "Left") e.align = 0; else if (a == "Center") e.align = 1; else if (a == "Right") e.align = 2;
                else in.error("TextAlign must be \"Left\", \"Center\" or \"Right\"", line);
                return;
            }
        }
        if (e.kind == Kind::ImageLabel && n == "Image") { e.texture = text(in, v, n, line); return; }
    }
    if (e.kind == Kind::Model) {
        if (n == "Frozen") { e.frozen = boolean(in, v, n, line); return; }
        if (n == "IsVehicle") { e.vehicle = boolean(in, v, n, line); return; }
        if (e.vehicle) {
            Entity::VehicleCfg& c = e.veh;
            auto f = [&](float lo, float hi) { return clampf((float)num(in, v, n, line), lo, hi); };
            if (n == "Throttle" || n == "Steer" || n == "Brake" || n == "Handbrake") {
                float thr, br, st;
                bool hb;
                physics::vehicleInput(id, thr, br, st, hb);
                if (n == "Throttle") thr = f(-1, 1);
                if (n == "Steer") st = f(-1, 1);
                if (n == "Brake") br = f(0, 1);
                if (n == "Handbrake") hb = boolean(in, v, n, line);
                physics::setVehicleInput(id, thr, br, st, hb);
                return;
            }
            if (n == "Mass") { c.mass = f(50, 100000); return; }
            if (n == "DriveForce") { c.driveForce = f(0, 5); return; }
            if (n == "TopSpeed") { c.topSpeed = f(5, 600); return; }
            if (n == "Gears") { c.gears = (int)f(1, 8); return; }
            if (n == "DriveBias") { c.driveBias = f(0, 1); return; }
            if (n == "BrakeForce") { c.brakeForce = f(0, 5); return; }
            if (n == "BrakeBias") { c.brakeBias = f(0, 1); return; }
            if (n == "HandbrakeForce") { c.handbrake = f(0, 5); return; }
            if (n == "SteeringLock") { c.steerLock = f(1, 80); return; }
            if (n == "GripMax") { c.gripMax = f(0.05f, 5); return; }
            if (n == "GripMin") { c.gripMin = f(0.05f, 5); return; }
            if (n == "SlipAngle") { c.slipAngle = f(1, 45); return; }
            if (n == "SuspensionStiffness") { c.stiffness = f(0.1f, 10); return; }
            if (n == "SuspensionDamping") { c.damping = f(0, 3); return; }
            if (n == "SuspensionTravel") { c.travel = f(0.02f, 2); return; }
            if (n == "AntiRoll") { c.antiRoll = f(0, 5); return; }
            if (n == "Downforce") { c.downforce = f(0, 5); return; }
            if (n == "RollCentre") { c.rollCentre = f(0, 1); return; }
            if (n == "CenterOfMass") { c.comOffset = vector(in, v, n, line); return; }
            if (n == "DrivingModel") {
                std::string t = text(in, v, n, line);
                if (t == "Normal") c.mode = 0;
                else if (t == "Simulation") c.mode = 1;
                else in.error("DrivingModel must be \"Normal\" or \"Simulation\"", line);
                return;
            }
        }
    }
    if (e.isGroup() && n == "Pivot") {
        std::vector<Value> args{v};
        callMethod(in, id, "PivotTo", args, line);
        return;
    }
    if (e.kind == Kind::Model && n == "Rotation") { rotateGroup(in, id, vector(in, v, n, line), line); return; }
    if (e.kind == Kind::Model && n == "Velocity") { e.vel = vector(in, v, n, line); e.asleep = false; return; }
    in.error("'" + n + "' can't be set on " + e.name + " (" + classOf(e.kind) + ")", line);
}

// turns everything in a Model around its pivot, so that the Model's Rotation becomes 'rot' (degrees)
void ScriptRuntime::rotateGroup(Interp& in, int id, const vec3& rot, int line) {
    Entity* g = entity(in, id, line);
    float a[9], b[9];
    physics::eulerToMatrix(g->rot, a);
    physics::eulerToMatrix(rot, b);
    // delta = new * old^T (column-major 3x3)
    auto at = [](const float* m, int r, int c) { return m[c * 3 + r]; };
    float d[9];
    for (int rr = 0; rr < 3; ++rr)
        for (int cc = 0; cc < 3; ++cc) {
            float v = 0;
            for (int k = 0; k < 3; ++k) v += at(b, rr, k) * at(a, cc, k);
            d[cc * 3 + rr] = v;
        }
    auto apply = [&](const vec3& v) {
        return vec3(at(d, 0, 0) * v.x + at(d, 0, 1) * v.y + at(d, 0, 2) * v.z, at(d, 1, 0) * v.x + at(d, 1, 1) * v.y + at(d, 1, 2) * v.z,
                    at(d, 2, 0) * v.x + at(d, 2, 1) * v.y + at(d, 2, 2) * v.z);
    };
    auto turn = [&](const vec3& r0) {
        float m[9], o[9];
        physics::eulerToMatrix(r0, m);
        for (int rr = 0; rr < 3; ++rr)
            for (int cc = 0; cc < 3; ++cc) {
                float v = 0;
                for (int k = 0; k < 3; ++k) v += at(d, rr, k) * at(m, k, cc);
                o[cc * 3 + rr] = v;
            }
        return physics::matrixToEuler(o);
    };
    vec3 pivot = getProp(in, id, "Pivot", line).v;
    std::vector<int> all;
    ctx.scene->descendants(id, all);
    for (int c : all) {
        Entity* ch = ctx.scene->find(c);
        if (!ch) continue;
        if (ch->hasTransform()) { ch->pos = pivot + apply(ch->pos - pivot); ch->basePos = ch->pos; }
        if (ch->isGeometry() || ch->kind == Kind::Light || ch->kind == Kind::Model) { ch->rot = turn(ch->rot); ch->baseRotY = ch->rot.y; }
    }
    g = entity(in, id, line);
    g->rot = rot;
}

Value ScriptRuntime::callMethod(Interp& in, int id, const std::string& m, std::vector<Value>& a, int line) {
    if (id == CONTROLS_ID) {
        static ControlsState none;
        const ControlsState& c = ctx.controls ? *ctx.controls : none;
        if (m == "IsDown") {
            if (a.empty()) in.error("use: Controls:IsDown(\"E\")", line);
            std::string k = text(in, a[0], "the key", line);
            int key = keyFromName(k);
            if (key < 0) in.error("unknown key \"" + k + "\" (letters, digits, Space, Shift, Ctrl, Alt, Enter, Tab, Backspace, Delete, Left, Right, Up, Down, Home, End)", line);
            return Value::boolean(c.keys[key]);
        }
        if (m == "IsMouseDown") {
            std::string b = a.empty() ? "Left" : text(in, a[0], "the button", line);
            int mb = mouseFromName(b);
            if (mb < 0) in.error("the mouse button is \"Left\", \"Right\" or \"Middle\"", line);
            return Value::boolean(c.mouse[mb]);
        }
        in.error("Controls has no method '" + m + "' (try :IsDown(key) or :IsMouseDown(button))", line);
    }
    if (id == MULTI_ID) {
        net::Session* s = ctx.net && ctx.net->active() ? ctx.net : nullptr;
        if (m == "Send") {
            if (a.empty()) in.error("use: Multiplayer:Send(\"name\", value)", line);
            std::string name = text(in, a[0], "the message name", line);
            json::Value v = a.size() > 1 ? toJson(in, a[1], line) : json::Value();
            if (s) s->send(name, json::dump(v));
            return Value();
        }
        if (m == "PositionOf") {
            if (a.empty()) in.error("use: Multiplayer:PositionOf(\"name\")", line);
            std::string who = text(in, a[0], "the player's name", line);
            if (!s || who == s->myName()) return ctx.player ? Value::vector(ctx.player->pos) : Value();
            for (const net::PlayerInfo& p : s->others()) if (p.name == who) return Value::vector(p.pos);
            return Value();
        }
        in.error("Multiplayer has no method '" + m + "' (try :Send(name, value) or :PositionOf(player))", line);
    }
    if (id == DATASAVE_ID) {
        if (!ctx.dataSave) in.error("DataSave isn't available here", line);
        DataSave& d = *ctx.dataSave;
        auto key = [&](int i) {
            if ((int)a.size() <= i) in.error("use: DataSave:" + m + "(\"key\", ...)", line);
            std::string k = text(in, a[i], "the key", line);
            if (k.empty()) in.error("the key can't be empty", line);
            return k;
        };
        if (m == "Set") {
            std::string k = key(0);
            if (a.size() < 2 || a[1].isNil()) { d.remove(k); return Value(); }
            d.set(k, toJson(in, a[1], line));
            return Value();
        }
        if (m == "Get") {
            std::string k = key(0);
            const json::Value* v = d.get(k);
            if (!v) return a.size() > 1 ? a[1] : Value();
            return fromJson(*v);
        }
        if (m == "Has") return Value::boolean(d.has(key(0)));
        if (m == "Remove") { d.remove(key(0)); return Value(); }
        if (m == "Add") {
            std::string k = key(0);
            double amount = a.size() > 1 ? num(in, a[1], "the amount", line) : 1;
            const json::Value* v = d.get(k);
            if (v && !v->isNumber()) in.error("DataSave \"" + k + "\" isn't a number, so it can't be added to", line);
            double now = (v ? v->n : 0) + amount;
            d.set(k, json::Value(now));
            return Value::number(now);
        }
        if (m == "Clear") { d.clear(); return Value(); }
        if (m == "Keys") {
            Value l = Value::newList();
            for (const auto& kv : d.all().obj) l.list->push_back(Value::string(kv.first));
            return l;
        }
        in.error("DataSave has no method '" + m + "' (try Set, Get, Has, Remove, Add, Clear, Keys)", line);
    }
    if (id == PLAYER_ID) {
        if (m == "Respawn") { if (ctx.respawn) ctx.respawn(); return Value(); }
        if (m == "LookAt") {
            if (a.empty()) in.error("use: game.Player:LookAt(Vector(x, y, z))", line);
            vec3 eye = ctx.player->eye();
            vec3 d = vector(in, a[0], "the point", line) - eye;
            if (ctx.camera && length(d) > 1e-5f) { ctx.camera->look = normalize(d); ctx.camera->lookRequest = true; }
            return Value();
        }
        in.error("the Player has no method '" + m + "' (try :Respawn() or :LookAt(point))", line);
    }
    if (id == GAME_ID) {
        if (m == "LoadScene") {
            if (a.empty()) in.error("use: game:LoadScene(\"tunnels\") - a scene file in the project folder", line);
            std::string name = text(in, a[0], "the scene name", line);
            std::string at = a.size() > 1 && !a[1].isNil() ? text(in, a[1], "the name of the part to start at", line) : "";
            if (ctx.loadScene) ctx.loadScene(name, at);
            return Value();
        }
        if (m == "Quit") {
            if (ctx.quit) ctx.quit();
            return Value();
        }
        in.error("game has no method '" + m + "' (try :LoadScene(name) or :Quit())", line);
    }
    if (id <= SIGNAL_BASE) {
        if (m == "Connect") {
            if (a.empty() || a[0].t != Type::Function) in.error("use: signal:Connect(function(...) ... end)", line);
            Conn c{nextHandle++, id, "Fired", a[0], &in};
            conns.push_back(c);
            return Value::handle(c.id, "connection");
        }
        if (m == "Fire") { fire(id, "Fired", a); return Value(); }
        in.error("a Signal has :Connect(function) and :Fire(...)", line);
    }
    if (id == CAMERA_ID) {
        if (!ctx.camera) return Value();
        if (m == "LookAt") {
            if (a.empty()) in.error("use: Camera:LookAt(Vector(x, y, z))", line);
            vec3 d = vector(in, a[0], "the point", line) - ctx.camera->pos;
            if (length(d) > 1e-5f) ctx.camera->dir = normalize(d);
            return Value();
        }
        in.error("Camera has no method '" + m + "' (try :LookAt(point))", line);
    }
    if (const Entity* tb = ctx.scene->find(id); tb && tb->kind == Kind::TextBox && (m == "Focus" || m == "Release")) {
        if (ctx.guiFocus) {
            if (m == "Focus") *ctx.guiFocus = id;
            else if (*ctx.guiFocus == id) *ctx.guiFocus = 0;
        }
        return Value();
    }
    checkAlive(in, id, line);

    if (m == "FindFirstChild") {
        if (a.empty()) in.error("use: obj:FindFirstChild(\"Name\")", line);
        bool rec = a.size() > 1 && a[1].truthy();
        return childByName(id, text(in, a[0], "the name", line), rec);
    }
    if (m == "GetChildren" || m == "GetDescendants") {
        Value l = Value::newList();
        std::vector<int> ids;
        if (m == "GetChildren") ids = ctx.scene->children(id);
        else ctx.scene->descendants(id, ids);
        for (int c : ids) l.list->push_back(Value::object(c));
        return l;
    }
    if (m == "IsA") {
        if (a.empty()) in.error("use: obj:IsA(\"Part\")", line);
        std::string c = text(in, a[0], "the class name", line);
        std::string mine = className(id);
        bool basePart = (mine == "Part" || mine == "MeshPart") && c == "BasePart";
        return Value::boolean(c == mine || basePart);
    }
    if (isService(id)) in.error(std::string(serviceName(id)) + " has no method '" + m + "' (try FindFirstChild, GetChildren, GetDescendants)", line);

    Entity& e = *entity(in, id, line);
    if (m == "Clone") {
        if (e.kind == Kind::Part && e.shape == Shape::Spawn) in.error("the player start can't be cloned", line);
        int copy = ctx.scene->duplicate(id, NO_PARENT);
        if (!copy) return Value();
        prepareNew(copy);
        ctx.scene->refresh();
        return Value::object(copy);
    }
    if (m == "Destroy") {
        if (e.kind == Kind::Part && e.shape == Shape::Spawn) in.error("the player start can't be destroyed", line);
        std::vector<int> all{id};
        ctx.scene->descendants(id, all);
        for (int d : all)
            if (Entity* de = ctx.scene->find(d)) if (de->kind == Kind::Sound) sounds::stop(*de);
        for (Conn& c : conns)
            if (std::find(all.begin(), all.end(), c.owner) != all.end()) c.alive = false;
        ctx.scene->removeTree(id);
        ctx.scene->refresh();
        return Value();
    }
    if (e.kind == Kind::Effect) {
        if (m == "Emit") {
            int count = a.empty() ? std::max(1, e.burst) : (int)num(in, a[0], "the number of particles", line);
            vfx::emit(e, count);
            return Value();
        }
        if (m == "Clear") { vfx::clear(id); return Value(); }
    }
    if (e.kind == Kind::Animation) {
        if (m == "Play") { anim::play(*ctx.scene, e); return Value(); }
        if (m == "Stop") { anim::stop(*ctx.scene, e); return Value(); }
        if (m == "Pause") { anim::pause(e); return Value(); }
        if (m == "Resume") { if (!e.animRest.empty() || e.animTime > 0) e.animPlaying = true; else anim::play(*ctx.scene, e); return Value(); }
    }
    if (e.kind == Kind::Sound) {
        if (m == "Play") { sounds::play(e); return Value(); }
        if (m == "Stop") { sounds::stop(e); return Value(); }
        if (m == "Pause") { sounds::pause(e); return Value(); }
        if (m == "Resume") { sounds::resume(e); return Value(); }
    }
    if (e.isGeometry() && m == "ApplyImpulse") {
        if (a.empty()) in.error("use: part:ApplyImpulse(Vector(x, y, z))", line);
        vec3 j = vector(in, a[0], "the impulse", line);
        physics::applyImpulse(*ctx.scene, e, j);
        e.asleep = false;
        return Value();
    }
    if (e.vehicle && m == "Enter") { if (ctx.enterVehicle) ctx.enterVehicle(id); return Value(); }
    if (e.vehicle && m == "Exit") { if (ctx.exitVehicle && ctx.driving && *ctx.driving == id) ctx.exitVehicle(); return Value(); }
    if (m == "GetPivot") return getProp(in, id, "Pivot", line);
    if (m == "PivotTo") {
        if (a.empty()) in.error("use: obj:PivotTo(Vector(x, y, z)) or obj:PivotTo(position, rotation)", line);
        vec3 target = vector(in, a[0], "the position", line);
        if (a.size() > 1 && !a[1].isNil()) {
            vec3 rot = vector(in, a[1], "the rotation", line);
            if (e.kind == Kind::Model) rotateGroup(in, id, rot, line);
            else if (e.isGeometry() || e.kind == Kind::Light) { e.rot = rot; e.baseRotY = rot.y; }
        }
        Entity& e2 = *entity(in, id, line);
        if (e2.hasTransform()) { e2.pos = target; e2.basePos = target; return Value(); }
        vec3 cur = getProp(in, id, "Pivot", line).v;
        vec3 d = target - cur;
        std::vector<int> all;
        ctx.scene->descendants(id, all);
        for (int c : all) {
            Entity* ch = ctx.scene->find(c);
            if (ch && ch->hasTransform()) { ch->pos += d; ch->basePos = ch->pos; }
        }
        return Value();
    }
    if (m == "LookAt" && e.isGeometry()) {
        if (a.empty()) in.error("use: part:LookAt(Vector(x, y, z))", line);
        vec3 d = vector(in, a[0], "the target", line) - e.pos;
        e.rot.y = std::atan2(d.x, -d.z) / DEG;
        e.baseRotY = e.rot.y;
        return Value();
    }
    in.error(e.name + " (" + classOf(e.kind) + ") has no method '" + m + "'", line);
}

Value ScriptRuntime::eventMethod(Interp& in, const Value& ev, const std::string& m, std::vector<Value>& a, int line) {
    if (m != "Connect") in.error("events only have :Connect(function ... end)", line);
    if (a.empty() || a[0].t != Type::Function) in.error("use: " + ev.s + ":Connect(function(...) ... end)", line);
    checkAlive(in, ev.id, line);
    Conn c{nextHandle++, ev.id, ev.s, a[0], &in};
    conns.push_back(c);
    return Value::handle(c.id, "connection");
}

Value ScriptRuntime::handleMethod(Interp& in, const Value& h, const std::string& m, std::vector<Value>&, int line) {
    if (h.s == "connection" && m == "Disconnect") {
        for (Conn& c : conns) if (c.id == h.id) c.alive = false;
        return Value();
    }
    if (h.s == "timer" && (m == "Stop" || m == "Cancel")) {
        for (Timer& t : timers) if (t.id == h.id) t.alive = false;
        return Value();
    }
    in.error(std::string("a ") + h.s + " has no method '" + m + "' (" + (h.s == "timer" ? "use :Stop()" : "use :Disconnect()") + ")", line);
}

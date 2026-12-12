#include "scriptapi.h"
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
        default:             return "?";
    }
}

std::string ScriptRuntime::className(int id) const {
    if (id == GAME_ID) return "Game";
    if (id == PLAYER_ID) return "Player";
    if (isService(id)) return serviceName(id);
    const Entity* e = ctx.scene ? ctx.scene->find(id) : nullptr;
    return e ? classOf(e->kind) : "?";
}

std::string ScriptRuntime::objectName(int id) {
    if (id == GAME_ID) return "game";
    if (id == PLAYER_ID) return "Player";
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
        if (e.kind == Kind::Script && e.live && e.visible) ids.push_back(e.id);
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

void ScriptRuntime::stop() {
    active = false;
    conns.clear();
    timers.clear();
    runners.clear();
}

void ScriptRuntime::update(float dt) {
    if (!active) return;
    time += dt;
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

void ScriptRuntime::touched(int partId) {
    if (!active) return;
    size_t n = conns.size();
    for (size_t i = 0; i < n && i < conns.size(); ++i) {
        if (!conns[i].alive || conns[i].owner != partId || conns[i].event != "Touched") continue;
        Conn c = conns[i];
        c.in->callSafe(c.fn, {Value::object(PLAYER_ID)});
    }
}

void ScriptRuntime::output(const std::string& t, bool error) {
    if (ctx.output) ctx.output(t, error);
}

// ---------------------------------------------------------------- globals

void ScriptRuntime::installGlobals(Interp& in, int scriptId) {
    in.setGlobal("game", Value::object(GAME_ID));
    in.setGlobal("workspace", Value::object(WORKSPACE));
    in.setGlobal("script", Value::object(scriptId));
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
        if (a.empty()) in.error("use: new(\"Part\") - classes: Part, Light, Model, Folder", line);
        std::string cls = text(in, a[0], "the class name", line);
        Kind k;
        if (cls == "Part") k = Kind::Part;
        else if (cls == "Light") k = Kind::Light;
        else if (cls == "Model") k = Kind::Model;
        else if (cls == "Folder") k = Kind::Folder;
        else in.error("new() can create Part, Light, Model or Folder, not '" + cls + "'", line);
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
    if (id == GAME_ID || id == PLAYER_ID || isService(id)) return;
    if (!ctx.scene->find(id)) in.error("this object was destroyed", line);
}

Entity* ScriptRuntime::entity(Interp& in, int id, int line) {
    Entity* e = ctx.scene->find(id);
    if (!e) in.error("this object was destroyed", line);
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
    else return false;
    return true;
}

Value ScriptRuntime::getProp(Interp& in, int id, const std::string& n, int line) {
    if (id == GAME_ID) {
        if (n == "Workspace") return Value::object(WORKSPACE);
        if (n == "Lighting") return Value::object(LIGHTING);
        if (n == "GameStorage") return Value::object(GAMESTORAGE);
        if (n == "Player") return Value::object(PLAYER_ID);
        if (n == "Update") return Value::event(GAME_ID, "Update");
        if (n == "Time") return Value::number(time);
        in.error("'" + n + "' is not part of game (try Workspace, Lighting, GameStorage, Player, Update, Time)", line);
    }
    if (id == PLAYER_ID) {
        Player& p = *ctx.player;
        if (n == "Position") return Value::vector(p.pos);
        if (n == "Velocity") return Value::vector(p.vel);
        if (n == "WalkSpeed") return Value::number(p.walkSpeed);
        if (n == "SprintSpeed") return Value::number(p.sprintSpeed);
        if (n == "JumpPower") return Value::number(p.jumpSpeed);
        if (n == "OnGround") return Value::boolean(p.onGround);
        if (n == "LookDirection") return Value::vector(ctx.lookDir ? *ctx.lookDir : vec3(0, 0, -1));
        if (n == "Name") return Value::string("Player");
        if (n == "ClassName") return Value::string("Player");
        in.error("'" + n + "' is not a property of the Player (try Position, Velocity, WalkSpeed, SprintSpeed, JumpPower, OnGround, LookDirection)", line);
    }
    if (n == "ClassName") { checkAlive(in, id, line); return Value::string(className(id)); }
    if (isService(id)) {
        if (n == "Name") return Value::string(serviceName(id));
        if (n == "Parent") return Value::object(GAME_ID);
        if (id == WORKSPACE && n == "Gravity") return Value::number(ctx.scene->gravity);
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
        if (n == "Tiling") return Value::number(e.texScale);
        if (n == "Solid") return Value::boolean(e.solid);
        if (n == "Visible") return Value::boolean(e.visible);
        if (n == "Glow") return Value::boolean(e.glow);
        if (n == "Checker") return Value::boolean(e.checker > 0);
        if (n == "CastsShadow") return Value::boolean(e.castShadow);
        if (n == "Behavior") return Value::string(behaviorKey(e.behavior));
        if (n == "Touched") return Value::event(id, "Touched");
        if (e.kind == Kind::Part && n == "Shape") return Value::string(shapeKeyName(e.shape));
        if (e.kind == Kind::MeshPart && n == "Mesh") return Value::string(e.mesh);
    }
    if (e.kind == Kind::Light) {
        if (n == "Brightness") return Value::number(e.brightness);
        if (n == "Range") return Value::number(e.range);
        if (n == "Enabled") return Value::boolean(e.visible);
    }
    if (e.kind == Kind::Script) {
        if (n == "Enabled") return Value::boolean(e.visible);
        if (n == "Source") return Value::string(e.source);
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
    if (id == GAME_ID) in.error("game can't be changed (" + n + ")", line);
    if (id == PLAYER_ID) {
        Player& p = *ctx.player;
        if (n == "Position") { p.pos = vector(in, v, n, line); p.vel = {}; return; }
        if (n == "Velocity") { p.vel = vector(in, v, n, line); p.onGround = false; return; }
        if (n == "WalkSpeed") { p.walkSpeed = (float)num(in, v, n, line); return; }
        if (n == "SprintSpeed") { p.sprintSpeed = (float)num(in, v, n, line); return; }
        if (n == "JumpPower") { p.jumpSpeed = (float)num(in, v, n, line); return; }
        in.error("the Player's '" + n + "' can't be set (try Position, Velocity, WalkSpeed, SprintSpeed, JumpPower)", line);
    }
    if (isService(id)) {
        if (id == WORKSPACE && n == "Gravity") { ctx.scene->gravity = (float)num(in, v, n, line); ctx.player->gravity = ctx.scene->gravity; return; }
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
        if (!ctx.scene->setParent(id, target))
            in.error(target == LIGHTING ? "Lighting can't hold objects" : "an object can't be put inside itself", line);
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
        if (n == "Tiling") { e.texScale = (float)num(in, v, n, line); return; }
        if (n == "Solid") { e.solid = boolean(in, v, n, line); return; }
        if (n == "Visible") { e.visible = boolean(in, v, n, line); return; }
        if (n == "Glow") { e.glow = boolean(in, v, n, line); return; }
        if (n == "Checker") { e.checker = boolean(in, v, n, line) ? 1.0f : 0.0f; return; }
        if (n == "CastsShadow") { e.castShadow = boolean(in, v, n, line); return; }
        if (n == "Behavior") {
            std::string b = text(in, v, n, line);
            for (int i = 0; i < (int)Behavior::Count; ++i)
                if (b == behaviorKey((Behavior)i)) { e.behavior = (Behavior)i; e.basePos = e.pos; e.time = 0; return; }
            in.error("Behavior must be \"None\", \"Spin\", \"Bob\", \"Collectible\", \"Lava\" or \"Goal\"", line);
        }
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
    }
    if (e.kind == Kind::Script && n == "Enabled") { e.visible = boolean(in, v, n, line); return; }
    if (e.isGroup() && n == "Pivot") {
        std::vector<Value> args{v};
        callMethod(in, id, "PivotTo", args, line);
        return;
    }
    in.error("'" + n + "' can't be set on " + e.name + " (" + classOf(e.kind) + ")", line);
}

Value ScriptRuntime::callMethod(Interp& in, int id, const std::string& m, std::vector<Value>& a, int line) {
    if (id == PLAYER_ID) {
        if (m == "Respawn") { if (ctx.respawn) ctx.respawn(); return Value(); }
        in.error("the Player has no method '" + m + "' (try Respawn)", line);
    }
    if (id == GAME_ID) in.error("game has no method '" + m + "'", line);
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
        for (Conn& c : conns)
            if (std::find(all.begin(), all.end(), c.owner) != all.end()) c.alive = false;
        ctx.scene->removeTree(id);
        ctx.scene->refresh();
        return Value();
    }
    if (m == "GetPivot") return getProp(in, id, "Pivot", line);
    if (m == "PivotTo") {
        if (a.empty()) in.error("use: obj:PivotTo(Vector(x, y, z))", line);
        vec3 target = vector(in, a[0], "the position", line);
        if (e.hasTransform()) { e.pos = target; e.basePos = target; return Value(); }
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

#include "mcp.h"
#include "physics.h"
#include "assets.h"
#include "audio.h"
#include "docs_embedded.h"
#include "json.h"
#include "platform.h"
#include "script.h"
#include "scriptapi.h"
#include "version.h"
#include "vfx.h"
#include "mcpstatus.h"
#include <atomic>
#include <fstream>
#include <mutex>
#include <thread>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <functional>
#include <map>
#include <sstream>

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#pragma GCC diagnostic ignored "-Wsign-compare"
#endif
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WRITE_NO_STDIO
#include "../third_party/stb/stb_image_write.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace fs = std::filesystem;
using json::Value;

namespace {

const float DEG = PI / 180.0f;

// a tool failed: the message goes back to Claude as an error result
struct ToolError {
    std::string msg;
};

std::string fmt(float v) {
    if (std::fabs(v) < 0.0005f) v = 0;
    char b[32];
    std::snprintf(b, sizeof(b), "%.3g", (double)v);
    if (std::string(b) == "-0") return "0";
    return b;
}
std::string fmtVec(const vec3& v) { return "(" + fmt(v.x) + ", " + fmt(v.y) + ", " + fmt(v.z) + ")"; }

const char* className(Kind k) {
    switch (k) {
        case Kind::Part: return "Part";
        case Kind::Model: return "Model";
        case Kind::Folder: return "Folder";
        case Kind::Light: return "Light";
        case Kind::MeshPart: return "MeshPart";
        case Kind::Script: return "Script";
        case Kind::Sound: return "Sound";
        case Kind::Frame: return "Frame";
        case Kind::TextLabel: return "TextLabel";
        case Kind::TextButton: return "TextButton";
        case Kind::TextBox: return "TextBox";
        case Kind::ImageLabel: return "ImageLabel";
        case Kind::Effect: return "Effect";
        case Kind::Animation: return "Animation";
        default: return "?";
    }
}

std::string base64(const std::vector<unsigned char>& d) {
    static const char* t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string o;
    o.reserve((d.size() + 2) / 3 * 4);
    size_t i = 0;
    for (; i + 2 < d.size(); i += 3) {
        unsigned v = (d[i] << 16) | (d[i + 1] << 8) | d[i + 2];
        o += t[v >> 18]; o += t[(v >> 12) & 63]; o += t[(v >> 6) & 63]; o += t[v & 63];
    }
    if (i + 1 == d.size()) {
        unsigned v = d[i] << 16;
        o += t[v >> 18]; o += t[(v >> 12) & 63]; o += "==";
    } else if (i + 2 == d.size()) {
        unsigned v = (d[i] << 16) | (d[i + 1] << 8);
        o += t[v >> 18]; o += t[(v >> 12) & 63]; o += t[(v >> 6) & 63]; o += '=';
    }
    return o;
}

std::vector<unsigned char> encodePng(const std::vector<unsigned char>& rgb, int w, int h) {
    std::vector<unsigned char> out;
    stbi_flip_vertically_on_write(1);  // our pixels are bottom row first
    stbi_write_png_to_func([](void* ctx, void* data, int size) {
        auto* v = (std::vector<unsigned char>*)ctx;
        v->insert(v->end(), (unsigned char*)data, (unsigned char*)data + size);
    }, &out, w, h, 3, rgb.data(), w * 3);
    return out;
}

// ---------------------------------------------------------------- the server

class Server {
public:
    Server(Editor& e, project::Library& l) : ed(e), lib(l) {}
    int run();

private:
    Editor& ed;
    project::Library& lib;
    ScriptRuntime rt;            // property access (same names as in scripts)
    std::vector<std::string> rtOut, rtErr;
    bool open = false;

    // heartbeat: tells the editor and the launcher that Claude is connected
    std::mutex beatLock;
    std::string client = "an MCP client", lastAction;
    std::string bProject, bFolder, bScene;   // copies for the heartbeat thread
    std::mutex fileLock;
    void notePlace() {
        std::lock_guard<std::mutex> g(beatLock);
        bProject = open ? ed.project.name : "";
        bFolder = open ? ed.project.folder : "";
        bScene = open ? ed.sceneFile() : "";
    }
    long long actionTime = 0, actionId = 0;
    std::atomic<bool> beating{false};
    std::thread beatThread;
    std::string beatFile;
    void writeBeat();
    void startBeat();
    void stopBeat();
    void noteAction(const std::string& tool, const Value& result);

    struct Tool {
        std::string name, description;
        Value schema;
        std::function<Value(const Value&)> fn;   // returns the MCP result (content + isError)
    };
    std::vector<Tool> tools;

    void addTool(const std::string& name, const std::string& desc, const std::string& schema,
                 std::function<Value(const Value&)> fn) {
        tools.push_back({name, desc, json::parse(schema), fn});
    }
    void registerTools();
    Value handle(const Value& msg, bool& reply);

    // helpers
    void needProject();
    void attachRuntime();
    void syncFromDisk() { if (open) ed.checkDiskChanges(); }
    void commit(const std::string& what);   // saves the scene (the editor window reloads it)
    int  resolve(const Value& ref);
    std::string pathOf(int id) const;
    std::string sceneOutline(bool details);
    Value propsOf(int id);
    void setProp(int id, const std::string& name, const Value& v);
    slc::Value toSlc(const std::string& prop, const Value& v);
    Value fromSlc(const slc::Value& v);
    Value text(const std::string& t, bool error = false);
    Value screenshotResult(const Camera& cam, int w, int h, bool gameLook, const std::string& caption, bool hud = false);
    std::string projectLine();
};

Value Server::text(const std::string& t, bool error) {
    Value r = Value::object();
    Value c = Value::array();
    Value item = Value::object();
    item["type"] = "text";
    item["text"] = t;
    c.push(item);
    r["content"] = c;
    if (error) r["isError"] = true;
    return r;
}

void Server::needProject() {
    if (!open) throw ToolError{"No project is open. Use list_projects and open_project, or create_project first."};
}

void Server::attachRuntime() {
    ScriptContext ctx;
    ctx.scene = &ed.scene;
    ctx.player = &ed.playerMut();
    ctx.output = [this](const std::string& t, bool err) { (err ? rtErr : rtOut).push_back(t); };
    ctx.message = [](const std::string&, float) {};
    ctx.respawn = []() {};
    rt.attach(ctx);
}

void Server::commit(const std::string& what) {
    (void)what;
    ed.scene.refresh();
    if (!ed.saveScene()) throw ToolError{"The scene couldn't be saved to " + ed.sceneFile() + " (is the folder read-only?)"};
    // one frame so the project picture for the launcher is updated
    plat::Input none;
    ed.frame(none, 0.0f, 1280, 720);
}

std::string Server::projectLine() {
    if (!open) return "No project open.";
    return "Project \"" + ed.project.name + "\" (" + ed.project.folder + "), scene " + ed.sceneFile();
}

// ---- object references: an id (number or "#12"), a service name, a path "Workspace/Crates/Crate 1", or a unique name
int Server::resolve(const Value& ref) {
    needProject();
    if (ref.isNumber()) {
        int id = (int)ref.n;
        if (isService(id) || ed.scene.find(id)) return id;
        throw ToolError{"There is no object with id " + std::to_string(id) + "."};
    }
    if (!ref.isString() || ref.s.empty()) throw ToolError{"Give an object as an id (12), a path (\"Workspace/Crates/Crate 1\") or a name."};
    std::string s = ref.s;
    if (s[0] == '#') s = s.substr(1);
    if (std::all_of(s.begin(), s.end(), [](char c) { return std::isdigit((unsigned char)c) || c == '-'; })) {
        Value n((double)std::atoi(s.c_str()));
        return resolve(n);
    }
    for (int svc : {WORKSPACE, LIGHTING, GAMESTORAGE, GUI_SERVICE})
        if (s == serviceName(svc)) return svc;
    // a path
    auto walk = [&](char sep) -> int {
        std::vector<std::string> parts;
        std::string cur;
        for (char c : s) {
            if (c == sep) { parts.push_back(cur); cur.clear(); } else cur += c;
        }
        parts.push_back(cur);
        if (parts.size() < 2) return 0;
        int at = 0;
        for (int svc : {WORKSPACE, LIGHTING, GAMESTORAGE, GUI_SERVICE})
            if (parts[0] == serviceName(svc) || (parts[0] == "game" && false)) at = svc;
        size_t k = 1;
        if (!at) { at = WORKSPACE; k = 0; }
        for (; k < parts.size(); ++k) {
            int found = 0;
            for (int c : ed.scene.children(at))
                if (ed.scene.find(c)->name == parts[k]) { found = c; break; }
            if (!found) return 0;
            at = found;
        }
        return at;
    };
    if (s.find('/') != std::string::npos) {
        if (int id = walk('/')) return id;
        throw ToolError{"Nothing found at \"" + s + "\". Use get_scene to see the tree."};
    }
    // a name, unique in the scene
    std::vector<int> hits;
    for (const Entity& e : ed.scene.entities) if (e.name == s) hits.push_back(e.id);
    if (hits.size() == 1) return hits[0];
    if (hits.size() > 1) {
        std::string list;
        for (int id : hits) list += "\n  #" + std::to_string(id) + " " + pathOf(id);
        throw ToolError{"Several objects are called \"" + s + "\" - use an id or a path:" + list};
    }
    if (s.find('.') != std::string::npos)
        if (int id = walk('.')) return id;
    throw ToolError{"No object called \"" + s + "\". Use get_scene to see the tree."};
}

std::string Server::pathOf(int id) const {
    if (isService(id)) return serviceName(id);
    std::vector<std::string> parts;
    const Entity* e = ed.scene.find(id);
    int guard = 0;
    while (e && guard++ < 1000) {
        parts.push_back(e->name);
        if (isService(e->parent) || e->parent == NO_PARENT) {
            parts.push_back(e->parent == NO_PARENT ? "(nowhere)" : serviceName(e->parent));
            break;
        }
        e = ed.scene.find(e->parent);
    }
    std::string p;
    for (auto it = parts.rbegin(); it != parts.rend(); ++it) p += (p.empty() ? "" : "/") + *it;
    return p;
}

// ---- property values: JSON <-> SLC

static bool isColorProp(const std::string& p) {
    static const char* names[] = {"Color", "BackgroundColor", "TextColor", "BorderColor", "SunColor", "Ambient",
                                  "SkyTop", "SkyHorizon", "FogColor"};
    for (const char* n : names) if (p == n) return true;
    return false;
}

slc::Value Server::toSlc(const std::string& prop, const Value& v) {
    switch (v.type) {
        case Value::Type::Null: return slc::Value();
        case Value::Type::Bool: return slc::Value::boolean(v.b);
        case Value::Type::Number: return slc::Value::number(v.n);
        case Value::Type::String: {
            if (prop == "Parent") return slc::Value::object(resolve(v));
            if (isColorProp(prop) && v.s.size() == 7 && v.s[0] == '#') {
                unsigned c = (unsigned)std::strtoul(v.s.c_str() + 1, nullptr, 16);
                return slc::Value::color({((c >> 16) & 255) / 255.0f, ((c >> 8) & 255) / 255.0f, (c & 255) / 255.0f});
            }
            return slc::Value::string(v.s);
        }
        case Value::Type::Array: {
            if (v.arr.size() < 2 || v.arr.size() > 3) throw ToolError{prop + ": use [x, y, z] (or [x, y] for GUI)"};
            vec3 r;
            for (size_t k = 0; k < v.arr.size(); ++k) {
                if (!v.arr[k].isNumber()) throw ToolError{prop + ": the list must contain numbers"};
                (&r.x)[k] = (float)v.arr[k].n;
            }
            if (isColorProp(prop)) {
                if (r.x > 1 || r.y > 1 || r.z > 1) r = r * (1.0f / 255.0f);  // 0-255 is fine too
                return slc::Value::color(r);
            }
            return slc::Value::vector(r);
        }
        case Value::Type::Object:
            if (v.has("id")) return slc::Value::object(resolve(v.get("id")));
            if (v.has("path")) return slc::Value::object(resolve(v.get("path")));
            throw ToolError{prop + ": unexpected object value"};
    }
    return slc::Value();
}

Value Server::fromSlc(const slc::Value& v) {
    switch (v.t) {
        case slc::Type::Nil: return Value();
        case slc::Type::Bool: return Value(v.b);
        case slc::Type::Number: return Value(std::round(v.n * 1000) / 1000);
        case slc::Type::String: return Value(v.s);
        case slc::Type::Vector:
        case slc::Type::Color: {
            Value a = Value::array();
            a.push(Value(std::round(v.v.x * 1000) / 1000.0));
            a.push(Value(std::round(v.v.y * 1000) / 1000.0));
            a.push(Value(std::round(v.v.z * 1000) / 1000.0));
            return a;
        }
        case slc::Type::Object: return Value(pathOf(v.id));
        default: return Value();
    }
}

static std::vector<std::string> propNames(const Entity* e, int id) {
    if (!e) {
        if (id == WORKSPACE) return {"Gravity", "DrawDistance"};
        if (id == LIGHTING)
            return {"Preset", "SunHeight", "SunAngle", "SunPower", "SunColor", "Ambient", "SkyTop", "SkyHorizon",
                    "FogColor", "FogDensity", "Shadows", "ShadowDarkness", "SunDisc", "Exposure", "Bloom", "SoftCorners", "Reflections", "Contrast", "Saturation", "Warmth", "Vignette", "ShadowSoftness", "ContactShadows", "SunRays", "BounceLight"};
        return {};
    }
    std::vector<std::string> p = {"Name", "ClassName", "Parent"};
    auto add = [&](std::initializer_list<const char*> l) { for (const char* n : l) p.push_back(n); };
    switch (e->kind) {
        case Kind::Part:
            add({"Shape", "Position", "Rotation", "Size", "Color", "Material", "Roughness", "Metalness", "NormalMap", "Texture", "Tiling", "Solid", "Visible", "Glow",
                 "Transparency", "Checker", "CastsShadow", "Behavior", "Frozen"});
            break;
        case Kind::MeshPart:
            add({"Mesh", "Position", "Rotation", "Size", "Color", "Material", "Roughness", "Metalness", "NormalMap", "Texture", "Solid", "Visible", "Glow", "Transparency",
                 "CastsShadow", "Behavior", "Frozen"});
            break;
        case Kind::Light: add({"Position", "Rotation", "Color", "Brightness", "Range", "Type", "Angle", "Shadows", "Enabled"}); break;
        case Kind::Script: add({"Enabled", "Module"}); break;
        case Kind::Sound: add({"SoundFile", "Volume", "Pitch", "Looped", "Autoplay", "Range", "TimeLength"}); break;
        case Kind::Model:
            add({"Pivot", "Frozen", "IsVehicle"});
            if (e->vehicle)
                add({"DrivingModel", "Mass", "DriveForce", "TopSpeed", "Gears", "DriveBias", "BrakeForce", "BrakeBias", "HandbrakeForce", "SteeringLock",
                     "GripMax", "GripMin", "SlipAngle", "SuspensionStiffness", "SuspensionDamping", "SuspensionTravel", "AntiRoll", "Downforce",
                     "RollCentre", "CenterOfMass"});
            break;
        case Kind::Animation: add({"Length", "Speed", "Looped", "Autoplay"}); break;
        case Kind::Effect:
            add({"Position", "Enabled", "Rate", "Burst", "Limit", "Area", "LifeMin", "LifeMax", "SpeedMin", "SpeedMax",
                 "Direction", "Spread", "Gravity", "Drag", "Look", "Glow", "StartSize", "EndSize", "StartOpacity", "EndOpacity",
                 "StartColor", "EndColor"});
            break;
        case Kind::Frame:
        case Kind::TextLabel:
        case Kind::TextButton:
        case Kind::TextBox:
        case Kind::ImageLabel:
            add({"Position", "PositionScale", "Size", "SizeScale", "AnchorPoint", "Visible", "BackgroundColor",
                 "BackgroundOpacity", "BorderSize", "BorderColor", "ZIndex", "Rotation", "ClipChildren", "Scrollable",
                 "MousePassThrough"});
            if (e->hasText()) add({"Text", "TextColor", "TextTransparency", "TextSize", "TextAlign", "Font"});
            if (e->kind == Kind::TextBox) add({"PlaceholderText", "NumbersOnly"});
            if (e->kind == Kind::ImageLabel) add({"Image"});
            break;
        default: break;
    }
    return p;
}

Value Server::propsOf(int id) {
    attachRuntime();
    slc::Interp in(&rt, "mcp");
    const Entity* e = ed.scene.find(id);
    Value o = Value::object();
    o["id"] = id;
    o["path"] = pathOf(id);
    if (isService(id)) o["ClassName"] = serviceName(id);
    for (const std::string& n : propNames(e, id)) {
        try {
            o[n] = fromSlc(rt.getProp(in, id, n, 0));
        } catch (const slc::ScriptError&) {
        }
    }
    if (e && e->kind == Kind::Script) o["Source"] = e->source;
    if (e && e->kind == Kind::Sound && !e->audio.empty()) {
        std::string err = audio::loadError(e->audio);
        if (!err.empty()) o["SoundFileError"] = err;
    }
    Value kids = Value::array();
    for (int c : ed.scene.children(id)) {
        const Entity* ce = ed.scene.find(c);
        kids.push(Value("#" + std::to_string(c) + " " + className(ce->kind) + " \"" + ce->name + "\""));
    }
    o["Children"] = kids;
    return o;
}

void Server::setProp(int id, const std::string& name, const Value& v) {
    Entity* e = ed.scene.find(id);
    if (e && name == "Source") {
        if (e->kind != Kind::Script) throw ToolError{"Only Scripts have a Source."};
        if (!v.isString()) throw ToolError{"Source must be text (the SLC code)."};
        e->source = v.s;
        return;
    }
    if (e && name == "Mesh" && e->kind == Kind::MeshPart) {
        if (!v.isString()) throw ToolError{"Mesh must be the path of an .obj in assets."};
        e->mesh = v.s;
        return;
    }
    if (name == "ClassName" || name == "id" || name == "path" || name == "Children") return;
    attachRuntime();
    slc::Interp in(&rt, "mcp");
    try {
        rt.setProp(in, id, name, toSlc(name, v), 0);
    } catch (const slc::ScriptError& err) {
        throw ToolError{name + ": " + err.msg};
    }
}

// ---- the scene as text

std::string Server::sceneOutline(bool details) {
    std::ostringstream o;
    std::function<void(int, int)> walk = [&](int parent, int depth) {
        for (int id : ed.scene.children(parent)) {
            const Entity& e = *ed.scene.find(id);
            o << std::string((size_t)depth * 2, ' ') << "#" << id << " " << className(e.kind) << " \"" << e.name << "\"";
            if (details) {
                switch (e.kind) {
                    case Kind::Part:
                        o << " " << shapeName(e.shape) << " pos" << fmtVec(e.pos) << " size" << fmtVec(e.scale);
                        if (e.rot.x != 0 || e.rot.y != 0 || e.rot.z != 0) o << " rot" << fmtVec(e.rot);
                        o << " color" << fmtVec(e.color);
                        break;
                    case Kind::MeshPart: o << " mesh=" << e.mesh << " pos" << fmtVec(e.pos) << " size" << fmtVec(e.scale); break;
                    case Kind::Light: o << " pos" << fmtVec(e.pos) << " brightness=" << fmt(e.brightness) << " range=" << fmt(e.range); break;
                    case Kind::Script: {
                        int lines = 0;
                        for (char c : e.source) if (c == '\n') ++lines;
                        o << " (" << lines << " lines)";
                        break;
                    }
                    case Kind::Animation: {
                        int keys = 0;
                        for (const AnimTrack& tr : e.tracks) keys += (int)tr.keys.size();
                        o << " length=" << fmt(e.length) << " tracks=" << e.tracks.size() << " keys=" << keys << (e.autoplay ? " autoplay" : "") << (e.looped ? " looped" : "");
                        break;
                    }
                    case Kind::Sound: o << " file=" << (e.audio.empty() ? "none" : e.audio) << (e.autoplay ? " autoplay" : "") << (e.looped ? " looped" : ""); break;
                    default:
                        if (e.isGui()) {
                            o << " pos=(" << fmt(e.gpos.sx) << "," << fmt(e.gpos.ox) << " | " << fmt(e.gpos.sy) << "," << fmt(e.gpos.oy)
                              << ") size=(" << fmt(e.gsize.sx) << "," << fmt(e.gsize.ox) << " | " << fmt(e.gsize.sy) << "," << fmt(e.gsize.oy) << ")";
                            if (!e.text.empty()) o << " text=\"" << e.text << "\"";
                        }
                        break;
                }
                if (e.isGeometry()) {
                    if (!e.frozen) o << " unfrozen";
                    if (!e.solid) o << " not-solid";
                    if (e.behavior != Behavior::None) o << " behavior=" << behaviorName(e.behavior);
                    if (!e.texture.empty()) o << " texture=" << e.texture;
                }
                if (!e.visible && (e.hasTransform() || e.isGui() || e.kind == Kind::Script)) o << " (off/hidden)";
            }
            o << "\n";
            walk(id, depth + 1);
        }
    };
    o << projectLine() << "\n" << ed.scene.entities.size() << " objects. Workspace gravity " << fmt(ed.scene.gravity) << ".\n\n";
    for (int svc : {WORKSPACE, LIGHTING, GAMESTORAGE, GUI_SERVICE}) {
        o << serviceName(svc);
        if (svc == LIGHTING) {
            const Lighting& l = ed.scene.lighting;
            o << " (preset " << presetName(l.preset) << ", sun height " << fmt(l.sunPitch) << " angle " << fmt(l.sunYaw)
              << ", fog " << fmt(l.fogDensity) << ", shadows " << (l.shadows ? "on" : "off") << ")";
        }
        o << "\n";
        walk(svc, 1);
    }
    return o.str();
}

Value Server::screenshotResult(const Camera& cam, int w, int h, bool gameLook, const std::string& caption, bool hud) {
    std::vector<unsigned char> rgb;
    if (!ed.playing) {
        // let effects run for a moment, so the picture shows them going
        vfx::clearAll();
        vfx::warm(ed.scene, 2.0f);
    }
    if (!ed.captureView(cam, w, h, gameLook, rgb, hud)) throw ToolError{"The picture couldn't be drawn (graphics error)."};
    std::vector<unsigned char> png = encodePng(rgb, w, h);
    Value r = Value::object();
    Value c = Value::array();
    Value img = Value::object();
    img["type"] = "image";
    img["data"] = base64(png);
    img["mimeType"] = "image/png";
    c.push(img);
    Value t = Value::object();
    t["type"] = "text";
    vec3 f = cam.forward();
    t["text"] = caption + "\nCamera at " + fmtVec(cam.pos) + " looking " + fmtVec(f) + ", " + std::to_string(w) + "x" + std::to_string(h) + ".";
    c.push(t);
    r["content"] = c;
    return r;
}

static Camera lookCamera(const vec3& pos, const vec3& target) {
    Camera c;
    c.pos = pos;
    vec3 d = target - pos;
    float len = length(d);
    if (len < 1e-4f) d = {0, 0, -1}; else d = d * (1.0f / len);
    c.yaw = std::atan2(d.x, -d.z);
    c.pitch = std::asin(std::max(-1.0f, std::min(1.0f, d.y)));
    return c;
}

static vec3 vecArg(const Value& v, const char* what) {
    if (!v.isArray() || v.arr.size() != 3) throw ToolError{std::string(what) + " must be [x, y, z]"};
    return {(float)v.arr[0].num(), (float)v.arr[1].num(), (float)v.arr[2].num()};
}

static plat::Key keyByName(std::string k) {
    for (char& c : k) c = (char)std::toupper((unsigned char)c);
    if (k.size() == 1 && k[0] >= 'A' && k[0] <= 'Z') return (plat::Key)(plat::KEY_A + (k[0] - 'A'));
    if (k == "SPACE" || k == "JUMP") return plat::KEY_SPACE;
    if (k == "SHIFT" || k == "SPRINT") return plat::KEY_SHIFT;
    if (k == "CTRL" || k == "CROUCH") return plat::KEY_CTRL;
    if (k == "UP") return plat::KEY_UP;
    if (k == "DOWN") return plat::KEY_DOWN;
    if (k == "LEFT") return plat::KEY_LEFT;
    if (k == "RIGHT") return plat::KEY_RIGHT;
    if (k == "ENTER") return plat::KEY_ENTER;
    throw ToolError{"Unknown key \"" + k + "\" (use W, A, S, D, SPACE, SHIFT, CTRL, a letter, or arrows)."};
}

// ---------------------------------------------------------------- tools

const char* GUIDE = R"(SLC Engine is a 3D game engine with its own editor and its own scripting language. You are connected to it through MCP.

How a game is made:
- A project is a folder with scenes (.slc). The scene is a tree under four services: Workspace (the 3D world),
  Lighting (sun, sky, fog), GameStorage (objects kept out of the world, for scripts to spawn) and GUI (2D elements on screen).
- Classes: Part (Shape: Cube, Sphere, Cylinder, Pyramid, Ramp), MeshPart (.obj), Light, Model, Folder, Script, Sound,
  and the GUI classes Frame, TextLabel, TextButton, TextBox, ImageLabel, plus Effect and Animation.
- Units are meters; Y is up; rotations are degrees; colors are [r, g, b] from 0 to 1 (or "#rrggbb").
  A 1x1x1 cube standing on the ground (top at y = 0) has Position y = 0.5. The player is 1.75 m tall and jumps ~1.2 m.
- Scripts are written in SLC, the engine's own language (read_docs "scripting" before writing one).
  Every enabled Script in Workspace or GUI runs when the game starts; it reacts through events (part.Touched,
  button.Clicked, game.Update) and timers (after, every). There is no wait().
- Parts are Frozen by default. Set Frozen = false for objects that should fall and be pushed.
- Keyboard and mouse in scripts: Controls (Controls.KeyPress:Connect(function(key) ... end), Controls:IsDown("E"),
  Controls.Target = what the crosshair points at). Saving progress: DataSave:Set("coins", 10) / DataSave:Get("coins", 0).
- Effect objects are particle effects (fire, smoke, sparks...): set Preset = "Fire" etc., or tune Rate, LifeMin/Max,
  SpeedMin/Max, Spread, StartColor/EndColor... effect:Emit(30) shoots a burst. Read read_docs "vfx".
- Names in this engine are its own (Controls, DataSave, Effect...): check read_docs before guessing any name.

Good workflow:
1. get_scene to see what exists (ids and paths like "Workspace/Crates/Crate 1" refer to objects).
2. Build with add_object / set_properties, or many objects at once with run_slc (SLC code run once, like a command bar).
3. Look at the result with screenshot, and test gameplay and scripts with play_test (it reports script output and errors).
Every change is saved at once and appears in the user's open editor. undo reverts the last change.)";

void Server::registerTools() {
    addTool("read_docs",
            "Read the SLC Engine documentation. Without a page, lists the pages. Important pages: scripting (the SLC language and "
            "the full game API), objects (every class and property), gui, sound, physics, lighting.",
            R"({"type":"object","properties":{"page":{"type":"string","description":"Page name, e.g. \"scripting\". Leave out to list the pages."}}})",
            [this](const Value& a) {
                std::string page = a.get("page").str();
                if (page.empty()) {
                    std::string t = std::string(GUIDE) + "\n\nDocumentation pages (read_docs page=...):\n";
                    for (const docs::Page& p : docs::pages()) {
                        std::string first = p.text.substr(0, p.text.find('\n'));
                        if (first.rfind("# ", 0) == 0) first = first.substr(2);
                        t += "- " + p.name + ": " + first + "\n";
                    }
                    return text(t);
                }
                if (page.size() > 3 && page.substr(page.size() - 3) == ".md") page = page.substr(0, page.size() - 3);
                for (const docs::Page& p : docs::pages())
                    if (p.name == page) return text(p.text);
                throw ToolError{"No page \"" + page + "\". Call read_docs without a page to list them."};
            });

    addTool("list_projects", "List the user's SLC Engine projects (games), most recently used first. Shows which one is open.",
            R"({"type":"object","properties":{}})", [this](const Value&) {
                lib.load();
                std::string t;
                for (const ProjectInfo& p : lib.list()) {
                    bool cur = open && fs::u8path(p.folder) == fs::u8path(ed.project.folder);
                    t += (cur ? "* " : "- ") + p.name + (p.missing ? "  [folder missing]" : "") + "\n    " + p.folder +
                         "\n    edited " + project::niceTime(p.opened) + ", " + std::to_string(p.scenes) + " scene(s)\n";
                }
                if (t.empty()) t = "No projects yet. Use create_project.\n";
                t += "\nNew projects go to: " + lib.parentDir;
                return text(t);
            });

    addTool("open_project", "Open one of the user's projects by name (from list_projects) or by folder path. Its main scene becomes the scene you work on.",
            R"({"type":"object","properties":{"project":{"type":"string","description":"Project name or folder path"}},"required":["project"]})",
            [this](const Value& a) {
                std::string want = a.get("project").str();
                lib.load();
                ProjectInfo found;
                bool ok = false;
                for (const ProjectInfo& p : lib.list())
                    if (!p.missing && (p.name == want || p.folder == want)) { found = p; ok = true; break; }
                std::error_code ec;
                if (!ok && fs::is_directory(fs::u8path(want), ec)) ok = project::adopt(want, found);
                if (!ok) throw ToolError{"No project \"" + want + "\". Use list_projects."};
                if (!ed.openProject(found)) throw ToolError{"Couldn't open " + found.folder};
                open = true;
                lib.add(found.folder);
                lib.save();
                return text("Opened. " + projectLine() + "\n\n" + sceneOutline(false));
            });

    addTool("create_project", "Create a new project (a new game) in the user's projects folder and open it.",
            R"({"type":"object","properties":{"name":{"type":"string"},"template":{"type":"string","enum":["baseplate","demo","multiplayer","physics"],"description":"baseplate = a big floor and a player start (default); demo = the sample level; multiplayer = the Multiplayer Test with shared gems, a lift and a scoreboard; physics = the PHSX Test with a car, a race track, a parkour course and crates"}},"required":["name"]})",
            [this](const Value& a) {
                std::string name = a.get("name").str();
                if (name.empty()) throw ToolError{"Give the project a name."};
                lib.load();
                ProjectInfo info;
                std::string err;
                auto tpl = a.get("template").str() == "demo" ? project::Template::Demo
                         : a.get("template").str() == "multiplayer" ? project::Template::Multiplayer
                         : a.get("template").str() == "physics" ? project::Template::PhysicsTest : project::Template::Baseplate;
                if (!project::create(lib.parentDir, name, tpl, info, err)) throw ToolError{err};
                lib.add(info.folder);
                lib.save();
                if (!ed.openProject(info)) throw ToolError{"Created, but couldn't open " + info.folder};
                open = true;
                return text("Created and opened. " + projectLine() + "\n\n" + sceneOutline(true));
            });

    addTool("get_scene", "The whole scene tree with object ids, classes, names and (with details) the main properties.",
            R"({"type":"object","properties":{"details":{"type":"boolean","description":"Include positions, sizes, colors etc. Default true."}}})",
            [this](const Value& a) {
                needProject();
                syncFromDisk();
                return text(sceneOutline(a.get("details").boolean(true)));
            });

    addTool("get_object", "All properties of one object (or a service: Workspace, Lighting) and its children. Scripts include their Source code.",
            R"({"type":"object","properties":{"object":{"type":["string","integer"],"description":"id, path like \"Workspace/Crates/Crate 1\", or a unique name"}},"required":["object"]})",
            [this](const Value& a) {
                syncFromDisk();
                int id = resolve(a.get("object"));
                return text(json::dump(propsOf(id), 2));
            });

    addTool("add_object",
            "Add an object. Properties use the same names as in SLC scripts (see read_docs objects / gui / sound), e.g. "
            "{\"Shape\":\"Sphere\",\"Position\":[0,2,0],\"Size\":[1,1,1],\"Color\":[1,0,0],\"Frozen\":false}. "
            "For a Script give \"Source\" (SLC code). For a MeshPart give \"Mesh\" (an .obj from list_assets).",
            R"({"type":"object","properties":{
                "class":{"type":"string","enum":["Part","MeshPart","Light","Model","Folder","Script","Sound","Frame","TextLabel","TextButton","TextBox","ImageLabel","Effect","Animation"]},
                "parent":{"type":["string","integer"],"description":"Where to put it. Default: Workspace (GUI for GUI classes)."},
                "name":{"type":"string"},
                "properties":{"type":"object"}},"required":["class"]})",
            [this](const Value& a) {
                needProject();
                syncFromDisk();
                std::string cls = a.get("class").str();
                Kind k = Kind::Count;
                for (int i = 0; i < (int)Kind::Count; ++i)
                    if (cls == className((Kind)i)) k = (Kind)i;
                if (k == Kind::Count) throw ToolError{"Unknown class \"" + cls + "\"."};
                bool guiKind = k == Kind::Frame || k == Kind::TextLabel || k == Kind::TextButton || k == Kind::ImageLabel || k == Kind::TextBox;
                int parent = a.has("parent") ? resolve(a.get("parent")) : (guiKind ? GUI_SERVICE : WORKSPACE);
                ed.pushUndo();
                Entity& e = ed.scene.add(k, Shape::Cube, NO_PARENT);
                int id = e.id;
                if (k == Kind::Script) e.source = "";
                if (k == Kind::Part) e.pos = {0, 0.5f, 0};
                if (k == Kind::Light) e.pos = {0, 4, 0};
                try {
                    if (!ed.scene.setParent(id, parent)) throw ToolError{"A " + cls + " can't go inside " + pathOf(parent) + "."};
                    if (a.has("name")) ed.scene.find(id)->name = a.get("name").str();
                    const Value& props = a.get("properties");
                    // Shape first, so Size etc. apply to the final shape
                    if (const Value* sh = props.find("Shape")) setProp(id, "Shape", *sh);
                    for (const auto& kv : props.obj)
                        if (kv.first != "Shape") setProp(id, kv.first, kv.second);
                } catch (...) {
                    ed.scene.removeTree(id);
                    ed.scene.refresh();
                    throw;
                }
                commit("add");
                std::string extra;
                if (k == Kind::Script) {
                    try { slc::parse(ed.scene.find(id)->source); }
                    catch (const slc::ScriptError& err) { extra = "\nWarning: the script has a syntax error at line " + std::to_string(err.line) + ": " + err.msg; }
                }
                return text("Added #" + std::to_string(id) + " " + pathOf(id) + extra);
            });

    addTool("set_properties",
            "Change properties of an object, or of Lighting / Workspace (e.g. {\"Preset\":\"Sunset\"} or {\"Gravity\":30}). "
            "Same names as in SLC scripts. \"Parent\" moves the object; \"Source\" replaces a Script's code.",
            R"({"type":"object","properties":{"object":{"type":["string","integer"]},"properties":{"type":"object"}},"required":["object","properties"]})",
            [this](const Value& a) {
                syncFromDisk();
                int id = resolve(a.get("object"));
                ed.pushUndo();
                std::string before = ed.scene.serialize();
                std::vector<std::string> done;
                try {
                    for (const auto& kv : a.get("properties").obj) {
                        setProp(id, kv.first, kv.second);
                        done.push_back(kv.first);
                    }
                } catch (const ToolError& err) {
                    ed.scene.deserialize(before);
                    throw ToolError{err.msg + "\n(Nothing was changed.)"};
                }
                commit("set");
                std::string t = "Set ";
                for (size_t i = 0; i < done.size(); ++i) t += (i ? ", " : "") + done[i];
                t += " on " + pathOf(id) + ".";
                const Entity* e = ed.scene.find(id);
                if (e && e->kind == Kind::Script) {
                    try { slc::parse(e->source); }
                    catch (const slc::ScriptError& err) { t += "\nWarning: the script has a syntax error at line " + std::to_string(err.line) + ": " + err.msg; }
                }
                return text(t);
            });

    addTool("delete_object", "Delete an object with everything inside it.",
            R"({"type":"object","properties":{"object":{"type":["string","integer"]}},"required":["object"]})",
            [this](const Value& a) {
                syncFromDisk();
                int id = resolve(a.get("object"));
                if (isService(id)) throw ToolError{"Services can't be deleted."};
                std::string p = pathOf(id);
                ed.pushUndo();
                ed.scene.removeTree(id);
                commit("delete");
                return text("Deleted " + p + ".");
            });

    addTool("clone_object", "Copy an object (with everything inside). The copy goes next to the original unless a parent is given.",
            R"({"type":"object","properties":{"object":{"type":["string","integer"]},"parent":{"type":["string","integer"]},"properties":{"type":"object","description":"Changes for the copy, e.g. a new Position"}},"required":["object"]})",
            [this](const Value& a) {
                syncFromDisk();
                int id = resolve(a.get("object"));
                if (isService(id)) throw ToolError{"Services can't be copied."};
                int parent = a.has("parent") ? resolve(a.get("parent")) : ed.scene.find(id)->parent;
                ed.pushUndo();
                int copy = ed.scene.duplicate(id, parent);
                if (!copy) throw ToolError{"Couldn't copy it."};
                for (const auto& kv : a.get("properties").obj) setProp(copy, kv.first, kv.second);
                commit("clone");
                return text("Copied to #" + std::to_string(copy) + " " + pathOf(copy) + ".");
            });

    addTool("run_slc",
            "Run SLC code once against the scene, like a command bar - great for building many objects with loops. "
            "Same API as game scripts (workspace, gui, new(), Clone, properties...). Returns what it prints and any errors. "
            "Events and timers it sets up don't fire here (use a Script object for game logic). The result is saved.",
            R"({"type":"object","properties":{"code":{"type":"string"}},"required":["code"]})",
            [this](const Value& a) {
                needProject();
                syncFromDisk();
                std::string code = a.get("code").str();
                try { slc::parse(code); }
                catch (const slc::ScriptError& err) { throw ToolError{"Syntax error at line " + std::to_string(err.line) + ": " + err.msg + "\n(Nothing ran.)"}; }
                std::string before = ed.scene.serialize();
                size_t n0 = ed.scene.entities.size();
                std::vector<std::string> out, errs;
                bool ok = ed.runCommand(code, &out, &errs);
                std::string t;
                for (const std::string& l : out) t += l + "\n";
                if (!ok) {
                    ed.scene.deserialize(before);
                    for (const std::string& l : errs) t += "ERROR: " + l + "\n";
                    t += "(The scene was left as it was before.)";
                    return text(t, true);
                }
                bool changed = ed.scene.serialize() != before;
                if (changed) {
                    // keep the old state for undo
                    std::string now = ed.scene.serialize();
                    ed.scene.deserialize(before);
                    ed.pushUndo();
                    ed.scene.deserialize(now);
                    commit("run");
                }
                long long diff = (long long)ed.scene.entities.size() - (long long)n0;
                t += changed ? "Done. The scene changed (" + std::string(diff >= 0 ? "+" : "") + std::to_string(diff) + " objects) and was saved."
                             : "Done. The scene didn't change.";
                return text(t);
            });

    addTool("check_slc", "Check SLC code for syntax errors without running it.",
            R"({"type":"object","properties":{"code":{"type":"string"}},"required":["code"]})",
            [this](const Value& a) {
                try {
                    slc::parse(a.get("code").str());
                    return text("No syntax errors.");
                } catch (const slc::ScriptError& err) {
                    return text("Line " + std::to_string(err.line) + ": " + err.msg, true);
                }
            });

    addTool("screenshot",
            "Take a picture of the scene. view: \"overview\" (default, frames everything), \"player\" (from the player start), "
            "or give position and look_at. game_look = true hides the editor grid and light markers. GUI elements are drawn on top.",
            R"({"type":"object","properties":{
                "view":{"type":"string","enum":["overview","player"]},
                "position":{"type":"array","items":{"type":"number"}},
                "look_at":{"type":"array","items":{"type":"number"}},
                "width":{"type":"integer"},"height":{"type":"integer"},
                "game_look":{"type":"boolean"}}})",
            [this](const Value& a) {
                needProject();
                syncFromDisk();
                int w = (int)a.get("width").num(960), h = (int)a.get("height").num(540);
                w = std::max(160, std::min(1920, w));
                h = std::max(120, std::min(1080, h));
                Camera cam;
                std::string what;
                if (a.has("position")) {
                    vec3 p = vecArg(a.get("position"), "position");
                    vec3 t = a.has("look_at") ? vecArg(a.get("look_at"), "look_at") : vec3(0, 0, 0);
                    cam = lookCamera(p, t);
                    what = "Custom view";
                } else if (a.get("view").str() == "player") {
                    cam = ed.playerStartCamera();
                    what = "From the player start";
                } else {
                    cam = ed.overviewCamera((float)w / h);
                    what = "Overview";
                }
                return screenshotResult(cam, w, h, a.get("game_look").boolean(a.get("view").str() == "player"), what);
            });

    addTool("play_test",
            "Play the game for a few seconds without the user seeing it, then report: script output and errors, messages, "
            "where the player ended up, which sounds played, and a picture of what the player sees. Optional inputs hold keys "
            "(W/A/S/D, SPACE, SHIFT...) or click GUI buttons at given times. The scene is restored afterwards.",
            R"({"type":"object","properties":{
                "seconds":{"type":"number","description":"1 to 30, default 3"},
                "inputs":{"type":"array","items":{"type":"object","properties":{
                    "key":{"type":"string"},"from":{"type":"number"},"to":{"type":"number"},
                    "click":{"type":"string","description":"a TextButton (name or path) to click"},"at":{"type":"number"},
                    "turn":{"type":"number","description":"turn the camera by this many degrees (+ = right), at 'at'"},
                    "mouse":{"type":"string","enum":["Left","Right","Middle"],"description":"press this mouse button at 'at' - scripts get Controls.MousePress"}}}},
                "screenshot":{"type":"boolean","description":"default true"}}})",
            [this](const Value& a) {
                needProject();
                syncFromDisk();
                float secs = (float)std::max(0.1, std::min(30.0, a.get("seconds").num(3)));
                const int W = 960, H = 540;
                unsigned long long out0 = ed.outputCount();
                int msg0 = ed.messagesCount();
                ed.startPlay();
                std::vector<std::string> messages, soundsPlayed;
                int frames = (int)(secs * 60);
                plat::Input in;
                std::vector<short> mixBuf(735 * 2);
                for (int f = 0; f < frames && ed.playing; ++f) {
                    float t = f / 60.0f;
                    std::memset(in.down, 0, sizeof(in.down));
                    std::memset(in.pressed, 0, sizeof(in.pressed));
                    std::memset(in.mousePressed, 0, sizeof(in.mousePressed));
                    std::memset(in.mouseDown, 0, sizeof(in.mouseDown));
                    in.mouseDX = in.mouseDY = 0;
                    for (const Value& inp : a.get("inputs").arr) {
                        if (inp.has("key")) {
                            float from = (float)inp.get("from").num(0), to = (float)inp.get("to").num(secs);
                            if (t >= from && t < to) {
                                plat::Key k = keyByName(inp.get("key").str());
                                in.down[k] = true;
                                if (t - from < 1.0f / 60.0f) in.pressed[k] = true;
                            }
                        }
                        float at = (float)inp.get("at").num(-1);
                        bool now = at >= 0 && t >= at && t - at < 1.0f / 60.0f;
                        if (inp.has("turn") && now) in.mouseDX = (float)(inp.get("turn").num() * DEG / 0.0022f);
                        if (inp.has("mouse") && t >= at && t - at < 2.0f / 60.0f) {
                            std::string b = inp.get("mouse").str();
                            int mb = b == "Right" ? plat::MOUSE_RIGHT : b == "Middle" ? plat::MOUSE_MIDDLE : plat::MOUSE_LEFT;
                            in.mouseDown[mb] = t - at < 1.5f / 60.0f;
                            if (now) in.mousePressed[mb] = true;
                        }
                        if (inp.has("click") && t >= at && t - at < 3.0f / 60.0f) {
                            int bid = resolve(inp.get("click"));
                            in.down[plat::KEY_ALT] = true;  // free the mouse like a player would
                            auto it = ed.guiState().rects.find(bid);
                            if (it != ed.guiState().rects.end()) {
                                in.mouseX = it->second.x + it->second.w * 0.5f;
                                in.mouseY = it->second.y + it->second.h * 0.5f;
                                if (now) in.mousePressed[plat::MOUSE_LEFT] = true;
                                in.mouseDown[plat::MOUSE_LEFT] = t - at < 1.5f / 60.0f;
                            }
                        }
                    }
                    ed.frame(in, 1.0f / 60.0f, W, H);
                    audio::mixFrames(mixBuf.data(), 735);  // sounds advance in time (nothing is heard)
                    // every message() of this frame, even several at once
                    int newMsgs = ed.messagesCount() - msg0;
                    if (newMsgs > 0) {
                        const auto& log = ed.messagesShown();
                        size_t from = log.size() >= (size_t)newMsgs ? log.size() - (size_t)newMsgs : 0;
                        for (size_t i = from; i < log.size(); ++i) messages.push_back(log[i]);
                        msg0 = ed.messagesCount();
                    }
                    for (const Entity& e : ed.scene.entities)
                        if (e.kind == Kind::Sound && e.voice &&
                            std::find(soundsPlayed.begin(), soundsPlayed.end(), e.name) == soundsPlayed.end())
                            soundsPlayed.push_back(e.name);
                }
                bool stillPlaying = ed.playing;
                std::ostringstream o;
                o << "Played " << fmt(secs) << " s.\n";
                const auto& lines = ed.outputLines();
                int errors = 0;
                std::string outText;
                // the list keeps the last 500 lines: count back from the end
                unsigned long long printed = ed.outputCount() - out0;
                size_t first = printed >= lines.size() ? 0 : lines.size() - (size_t)printed;
                if (printed > lines.size()) outText += "(" + std::to_string(printed - lines.size()) + " earlier lines not shown)\n";
                for (size_t i = first; i < lines.size(); ++i) {
                    if (lines[i].text.rfind("--- play", 0) == 0) continue;
                    outText += (lines[i].error ? "ERROR: " : "") + lines[i].text + "\n";
                    if (lines[i].error) ++errors;
                }
                o << (outText.empty() ? "Script output: (nothing)\n" : "Script output:\n" + outText);
                o << errors << " error(s).\n";
                if (!messages.empty()) {
                    o << "Messages on screen:";
                    for (auto& m : messages) o << " \"" << m << "\"";
                    o << "\n";
                }
                if (!soundsPlayed.empty()) {
                    o << "Sounds that played:";
                    for (auto& s : soundsPlayed) o << " " << s;
                    o << "\n";
                }
                const Player& p = ed.playerState();
                if (ed.driving && ed.scene.find(ed.driving)) {
                    physics::VehicleState vs;
                    physics::vehicleState(ed.driving, vs);
                    const Entity* car = ed.scene.find(ed.driving);
                    vec3 cp = car->pos, fwd, up, vel;
                    physics::vehicleFrame(ed.driving, cp, fwd, up, vel);
                    o << "The player is driving " << car->name << " at " << fmt(std::fabs(vs.speed)) << " km/h (gear " << vs.gear << "), car at "
                      << fmtVec(cp) << ".\n";
                } else {
                    o << "Player at " << fmtVec(p.pos) << (p.onGround ? " (on the ground)" : " (in the air)") << ".\n";
                }
                if (ed.gameWon()) o << "The player reached the goal (won).\n";
                if (!stillPlaying) o << "The game ended early.\n";
                Value result;
                if (a.get("screenshot").boolean(true) && stillPlaying) {
                    result = screenshotResult(ed.viewCamera(), W, H, true, o.str() + "Picture: what the player sees at the end (with the HUD).", true);
                } else {
                    result = text(o.str());
                }
                if (ed.playing) ed.stopPlay();
                return result;
            });

    addTool("undo", "Undo the last change (yours or the user's last saved change).",
            R"({"type":"object","properties":{}})", [this](const Value&) {
                needProject();
                syncFromDisk();
                if (!ed.canUndo()) throw ToolError{"Nothing to undo."};
                ed.undo();
                commit("undo");
                return text("Undone. " + std::to_string(ed.scene.entities.size()) + " objects now.");
            });

    addTool("list_assets", "List the models (.obj), images and sounds in the project's assets folder, as paths to use in properties (Texture, Image, SoundFile, Mesh).",
            R"({"type":"object","properties":{}})", [this](const Value&) {
                needProject();
                std::string t = "Images:\n";
                for (const std::string& p : assets::listTextures()) t += "  " + p + "\n";
                t += "Sounds:\n";
                for (const std::string& p : assets::listSounds()) t += "  " + p + " (" + fmt(audio::length(p)) + " s)\n";
                t += "Models:\n";
                std::error_code ec;
                if (fs::is_directory("assets", ec))
                    for (auto it = fs::recursive_directory_iterator("assets", ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec))
                        if (it->path().extension() == ".obj") t += "  " + it->path().generic_u8string() + "\n";
                return text(t);
            });

    addTool("import_asset", "Copy a file from the user's computer (.obj model, image, .wav/.ogg/.mp3 sound) into the project's assets. Returns the path to use.",
            R"({"type":"object","properties":{"file":{"type":"string","description":"Full path of the file"}},"required":["file"]})",
            [this](const Value& a) {
                needProject();
                std::string rel, err;
                if (!assets::importFile(a.get("file").str(), rel, err)) throw ToolError{err};
                return text("Imported as " + rel);
            });

    addTool("list_scenes", "List the scenes (.slc files) of the open project.",
            R"({"type":"object","properties":{}})", [this](const Value&) {
                needProject();
                std::string t;
                std::error_code ec;
                for (auto it = fs::directory_iterator(".", ec); !ec && it != fs::directory_iterator(); it.increment(ec))
                    if (it->path().extension() == ".slc") {
                        std::string n = it->path().stem().u8string();
                        t += "- " + n + (n == ed.fileName ? "  (open)" : "") + (n == ed.project.mainScene ? "  (main)" : "") + "\n";
                    }
                return text(t.empty() ? "No scenes." : t);
            });

    addTool("open_scene", "Switch to another scene of the project (it is created if it doesn't exist). make_main = true makes it the one the project opens with.",
            R"({"type":"object","properties":{"name":{"type":"string"},"make_main":{"type":"boolean"},"template":{"type":"string","enum":["baseplate","demo","empty"]}},"required":["name"]})",
            [this](const Value& a) {
                needProject();
                std::string n = a.get("name").str();
                if (n.empty() || n.find_first_of("\\/:*?\"<>|") != std::string::npos) throw ToolError{"Use a simple name without \\ / : * ? \" < > |"};
                bool exists = fs::exists(fs::u8path(n + ".slc"));
                if (!exists) {
                    Scene s;
                    std::string tpl = a.get("template").str();
                    if (tpl == "demo") s.makeDefault();
                    else if (tpl == "empty") s.clear();
                    else s.makeBaseplate();
                    if (!s.save(n + ".slc")) throw ToolError{"Couldn't create " + n + ".slc"};
                }
                ed.fileName = n;
                ed.loadScene();
                if (a.get("make_main").boolean(false)) {
                    ed.project.mainScene = n;
                    project::write(ed.project);
                }
                return text(std::string(exists ? "Opened" : "Created") + " scene " + n + ".slc.\n\n" + sceneOutline(false));
            });
}

// ---------------------------------------------------------------- heartbeat

void Server::writeBeat() {
    Value v = Value::object();
    {
        std::lock_guard<std::mutex> g(beatLock);
        v["pid"] = (double)plat::processId();
        v["time"] = (double)mcpstatus::now();
        v["client"] = client;
        v["project"] = bProject;
        v["projectFolder"] = bFolder;
        v["scene"] = bScene;
        v["lastAction"] = lastAction;
        v["actionTime"] = (double)actionTime;
        v["actionId"] = (double)actionId;
    }
    std::lock_guard<std::mutex> fg(fileLock);
    std::string tmp = beatFile + ".tmp";
    {
        std::ofstream f(fs::u8path(tmp), std::ios::binary);
        f << json::dump(v);
    }
    std::error_code ec;
    fs::rename(fs::u8path(tmp), fs::u8path(beatFile), ec);
}

void Server::startBeat() {
    beatFile = (fs::u8path(mcpstatus::folder()) / (std::to_string(plat::processId()) + ".json")).u8string();
    writeBeat();
    beating = true;
    beatThread = std::thread([this]() {
        int ticks = 0;
        while (beating) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            if (++ticks >= 20) { ticks = 0; writeBeat(); }
        }
    });
}

void Server::stopBeat() {
    beating = false;
    if (beatThread.joinable()) beatThread.join();
    std::error_code ec;
    fs::remove(fs::u8path(beatFile), ec);
}

void Server::noteAction(const std::string& tool, const Value& result) {
    std::string what;
    if (tool == "read_docs") what = "is reading the documentation";
    else if (tool == "get_scene" || tool == "get_object" || tool == "list_assets" || tool == "list_scenes") what = "is looking at the scene";
    else if (tool == "screenshot") what = "took a picture of the scene";
    else if (tool == "play_test") what = "play-tested the game";
    else if (tool == "check_slc") what = "checked a script";
    else if (tool == "run_slc") what = "ran SLC code";
    else if (tool == "list_projects") what = "is looking at your projects";
    else {
        // the first line of the answer: "Added #12 Workspace/Red Box", "Set Size on ..."
        for (const Value& c : result.get("content").arr)
            if (c.get("type").str() == "text") { what = c.get("text").str(); break; }
        what = what.substr(0, what.find('\n'));
        if (what.size() > 90) what = what.substr(0, 87) + "...";
        if (!what.empty()) what[0] = (char)std::tolower((unsigned char)what[0]);
    }
    if (result.get("isError").boolean()) what = "tried: " + tool + " (it failed)";
    notePlace();
    {
        std::lock_guard<std::mutex> g(beatLock);
        lastAction = what;
        actionTime = mcpstatus::now();
        ++actionId;
    }
    writeBeat();
}

// ---------------------------------------------------------------- JSON-RPC

Value Server::handle(const Value& msg, bool& reply) {
    std::string method = msg.get("method").str();
    reply = msg.has("id");
    Value res = Value::object();
    if (method == "initialize") {
        std::string want = msg.get("params").get("protocolVersion").str();
        {
            std::lock_guard<std::mutex> g(beatLock);
            std::string cn = msg.get("params").get("clientInfo").get("name").str();
            if (!cn.empty()) client = cn;
        }
        static const char* known[] = {"2025-11-25", "2025-06-18", "2025-03-26", "2024-11-05"};
        std::string ver = "2025-06-18";
        for (const char* k : known) if (want == k) ver = want;
        res["protocolVersion"] = ver;
        Value caps = Value::object();
        caps["tools"] = Value::object();
        res["capabilities"] = caps;
        Value info = Value::object();
        info["name"] = "slc-engine";
        info["title"] = "SLC Engine";
        info["version"] = SLC_VERSION;
        res["serverInfo"] = info;
        res["instructions"] = std::string(GUIDE) + (open ? "\n\nOpen now: " + projectLine() : "\n\nNo project is open yet.");
        return res;
    }
    if (method == "ping") return res;
    if (method == "tools/list") {
        Value list = Value::array();
        for (const Tool& t : tools) {
            Value o = Value::object();
            o["name"] = t.name;
            o["description"] = t.description;
            o["inputSchema"] = t.schema;
            list.push(o);
        }
        res["tools"] = list;
        return res;
    }
    if (method == "tools/call") {
        std::string name = msg.get("params").get("name").str();
        const Value& args = msg.get("params").get("arguments");
        for (const Tool& t : tools) {
            if (t.name != name) continue;
            Value r;
            try {
                r = t.fn(args);
            } catch (const ToolError& e) {
                r = text(e.msg, true);
            } catch (const std::exception& e) {
                r = text(std::string("Internal error: ") + e.what(), true);
            }
            noteAction(name, r);
            return r;
        }
        return text("Unknown tool " + name, true);
    }
    if (method == "resources/list") { res["resources"] = Value::array(); return res; }
    if (method == "prompts/list") { res["prompts"] = Value::array(); return res; }
    if (!reply) return res;  // a notification we don't need
    Value err = Value::object();
    err["code"] = -32601;
    err["message"] = "Method not found: " + method;
    Value e = Value::object();
    e["__error"] = err;
    return e;
}

int Server::run() {
    registerTools();
    ed.thumbFromOverview = true;
    ed.keepSaves = false;   // play-tests never touch the player's real saved data
    // start with the project the user worked on last
    lib.load();
    for (const ProjectInfo& p : lib.list()) {
        if (p.missing) continue;
        if (ed.openProject(p)) open = true;
        break;
    }
    std::fprintf(stderr, "SLC Engine %s MCP server ready%s\n", SLC_VERSION, open ? (" - " + projectLine()).c_str() : "");
    notePlace();
    startBeat();
    std::string line;
    while (plat::readStdinLine(line)) {
        if (line.find_first_not_of(" \t") == std::string::npos) continue;
        Value msg, out = Value::object();
        std::string perr;
        out["jsonrpc"] = "2.0";
        if (!json::tryParse(line, msg, &perr) || !msg.isObject()) {
            out["id"] = Value();
            Value e = Value::object();
            e["code"] = -32700;
            e["message"] = "Parse error: " + perr;
            out["error"] = e;
            plat::writeStdout(json::dump(out) + "\n");
            continue;
        }
        bool reply = false;
        Value res = handle(msg, reply);
        if (!reply) continue;
        out["id"] = msg.get("id");
        if (const Value* e = res.find("__error")) out["error"] = *e;
        else out["result"] = res;
        plat::writeStdout(json::dump(out) + "\n");
    }
    stopBeat();
    return 0;
}

} // namespace

int runMcpServer(Editor& editor, project::Library& library) {
    Server s(editor, library);
    return s.run();
}

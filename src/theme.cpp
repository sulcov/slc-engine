#include "theme.h"
#include "json.h"
#include "platform.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace theme {

vec3 bg{0.16f, 0.17f, 0.19f}, bgDark{0.11f, 0.12f, 0.13f}, header{0.20f, 0.21f, 0.24f}, widget{0.24f, 0.25f, 0.28f},
     hover{0.31f, 0.32f, 0.36f}, pressed{0.38f, 0.40f, 0.45f}, accent{0.26f, 0.56f, 0.96f}, text{0.90f, 0.91f, 0.93f},
     dim{0.56f, 0.58f, 0.63f}, play{0.30f, 0.75f, 0.40f}, danger{0.85f, 0.30f, 0.30f};
vec3 axisX{0.92f, 0.33f, 0.33f}, axisY{0.45f, 0.86f, 0.38f}, axisZ{0.33f, 0.55f, 0.96f};
vec3 codeBg{0.10f, 0.105f, 0.12f}, codeGutter{0.13f, 0.135f, 0.155f};
bool light = false;

static int g_current = 0;
static Theme g_custom;
static bool g_loaded = false;
static std::string g_player;
static bool g_testFull = false, g_hints = true, g_gfxHigh = true;

const std::vector<Theme>& presets() {
    static const std::vector<Theme> list = {
        {"SLC DARK", {0.16f, 0.17f, 0.19f}, {0.11f, 0.12f, 0.13f}, {0.20f, 0.21f, 0.24f}, {0.24f, 0.25f, 0.28f},
         {0.31f, 0.32f, 0.36f}, {0.38f, 0.40f, 0.45f}, {0.26f, 0.56f, 0.96f}, {0.90f, 0.91f, 0.93f}, {0.56f, 0.58f, 0.63f},
         {0.30f, 0.75f, 0.40f}, {0.85f, 0.30f, 0.30f}},
        {"LIGHT", {0.93f, 0.93f, 0.95f}, {0.84f, 0.85f, 0.88f}, {0.79f, 0.81f, 0.85f}, {0.87f, 0.88f, 0.91f},
         {0.80f, 0.82f, 0.87f}, {0.71f, 0.74f, 0.80f}, {0.18f, 0.46f, 0.90f}, {0.11f, 0.12f, 0.15f}, {0.40f, 0.42f, 0.48f},
         {0.18f, 0.60f, 0.30f}, {0.82f, 0.22f, 0.22f}},
        {"MIDNIGHT", {0.10f, 0.11f, 0.18f}, {0.06f, 0.07f, 0.12f}, {0.14f, 0.15f, 0.25f}, {0.17f, 0.19f, 0.30f},
         {0.23f, 0.25f, 0.38f}, {0.30f, 0.32f, 0.48f}, {0.58f, 0.46f, 1.00f}, {0.90f, 0.90f, 0.98f}, {0.55f, 0.57f, 0.74f},
         {0.35f, 0.80f, 0.62f}, {0.92f, 0.35f, 0.45f}},
        {"FOREST", {0.12f, 0.16f, 0.13f}, {0.08f, 0.11f, 0.09f}, {0.16f, 0.21f, 0.17f}, {0.19f, 0.25f, 0.20f},
         {0.25f, 0.32f, 0.26f}, {0.32f, 0.40f, 0.33f}, {0.56f, 0.82f, 0.34f}, {0.90f, 0.94f, 0.88f}, {0.56f, 0.65f, 0.55f},
         {0.38f, 0.76f, 0.40f}, {0.88f, 0.36f, 0.30f}},
        {"SUNSET", {0.18f, 0.12f, 0.14f}, {0.12f, 0.08f, 0.10f}, {0.25f, 0.15f, 0.18f}, {0.29f, 0.18f, 0.21f},
         {0.37f, 0.23f, 0.27f}, {0.46f, 0.29f, 0.33f}, {1.00f, 0.52f, 0.30f}, {0.98f, 0.92f, 0.88f}, {0.74f, 0.59f, 0.57f},
         {0.95f, 0.70f, 0.25f}, {0.95f, 0.30f, 0.35f}},
        {"OCEAN", {0.09f, 0.15f, 0.18f}, {0.06f, 0.10f, 0.12f}, {0.12f, 0.20f, 0.24f}, {0.14f, 0.24f, 0.28f},
         {0.19f, 0.31f, 0.36f}, {0.25f, 0.40f, 0.46f}, {0.20f, 0.80f, 0.85f}, {0.88f, 0.96f, 0.98f}, {0.52f, 0.67f, 0.71f},
         {0.35f, 0.85f, 0.55f}, {0.95f, 0.38f, 0.38f}},
        {"CANDY", {0.98f, 0.92f, 0.95f}, {0.94f, 0.84f, 0.90f}, {0.91f, 0.78f, 0.86f}, {0.96f, 0.84f, 0.91f},
         {0.93f, 0.76f, 0.86f}, {0.88f, 0.66f, 0.79f}, {0.88f, 0.28f, 0.60f}, {0.30f, 0.11f, 0.22f}, {0.60f, 0.42f, 0.52f},
         {0.30f, 0.66f, 0.48f}, {0.86f, 0.22f, 0.30f}},
        {"TERMINAL", {0.04f, 0.05f, 0.04f}, {0.00f, 0.01f, 0.00f}, {0.06f, 0.10f, 0.06f}, {0.08f, 0.13f, 0.08f},
         {0.12f, 0.20f, 0.12f}, {0.16f, 0.28f, 0.16f}, {0.20f, 0.92f, 0.40f}, {0.56f, 1.00f, 0.60f}, {0.30f, 0.60f, 0.34f},
         {0.20f, 0.92f, 0.40f}, {1.00f, 0.32f, 0.30f}},
        {"CONTRAST", {0.00f, 0.00f, 0.00f}, {0.00f, 0.00f, 0.00f}, {0.12f, 0.12f, 0.12f}, {0.16f, 0.16f, 0.16f},
         {0.30f, 0.30f, 0.30f}, {0.45f, 0.45f, 0.45f}, {1.00f, 0.86f, 0.00f}, {1.00f, 1.00f, 1.00f}, {0.80f, 0.80f, 0.80f},
         {0.00f, 0.90f, 0.40f}, {1.00f, 0.30f, 0.30f}},
    };
    return list;
}

const std::vector<Slot>& slots() {
    static const std::vector<Slot> list = {
        {"BACKGROUND", "panels", &Theme::bg},
        {"DARK", "edges, bars, code", &Theme::bgDark},
        {"HEADERS", "panel titles", &Theme::header},
        {"BUTTONS", "buttons and fields", &Theme::widget},
        {"HOVER", "under the mouse", &Theme::hover},
        {"PRESSED", "held down", &Theme::pressed},
        {"ACCENT", "selection", &Theme::accent},
        {"TEXT", "", &Theme::text},
        {"DIM TEXT", "hints, labels", &Theme::dim},
        {"TEST", "TEST, OK", &Theme::play},
        {"DANGER", "errors", &Theme::danger},
    };
    return list;
}

static float luminance(const vec3& c) { return 0.2126f * c.x + 0.7152f * c.y + 0.0722f * c.z; }

static void apply(const Theme& t) {
    bg = t.bg; bgDark = t.bgDark; header = t.header; widget = t.widget; hover = t.hover; pressed = t.pressed;
    accent = t.accent; text = t.text; dim = t.dim; play = t.play; danger = t.danger;
    light = luminance(t.bg) > 0.5f;
    // the code editor: a little darker than the panels (lighter on light themes)
    codeBg = light ? t.bg * 0.98f + vec3(0.02f, 0.02f, 0.02f) : t.bgDark * 0.9f + t.bg * 0.1f;
    codeGutter = light ? t.bgDark : t.bg * 0.85f + t.header * 0.15f;
}

int current() { return g_current; }
const Theme& custom() { return g_custom; }
Theme& customMut() { return g_custom; }
const Theme& active() { return g_current < 0 ? g_custom : presets()[(size_t)g_current]; }

void use(int p) {
    if (p >= (int)presets().size()) p = 0;
    g_current = p;
    apply(active());
}

void applyCustom() {
    if (g_current < 0) apply(g_custom);
}

static std::string g_file;
void setSettingsFile(const std::string& path) { g_file = path; }

vec3 textOn(const vec3& c) { return luminance(c) > 0.55f ? vec3{0.08f, 0.08f, 0.10f} : vec3{1, 1, 1}; }

std::string settingsFile() {
    if (!g_file.empty()) return g_file;
    return (fs::u8path(plat::userDataDir()) / "settings.json").u8string();
}

// colors are saved as "#RRGGBB"
static std::string colorHex(const vec3& c) {
    auto b = [](float v) { return (int)std::lround(std::fmin(1.0f, std::fmax(0.0f, v)) * 255); };
    char buf[8];
    std::snprintf(buf, sizeof(buf), "#%02X%02X%02X", b(c.x), b(c.y), b(c.z));
    return buf;
}

static bool readHex(const std::string& t, vec3& out) {
    if (t.size() != 7 || t[0] != '#') return false;
    unsigned v = 0;
    for (size_t i = 1; i < 7; ++i) {
        char ch = t[i];
        int d = ch >= '0' && ch <= '9' ? ch - '0' : (ch >= 'a' && ch <= 'f' ? ch - 'a' + 10 : (ch >= 'A' && ch <= 'F' ? ch - 'A' + 10 : -1));
        if (d < 0) return false;
        v = v * 16 + (unsigned)d;
    }
    out = {((v >> 16) & 255) / 255.0f, ((v >> 8) & 255) / 255.0f, (v & 255) / 255.0f};
    return true;
}

void load() {
    g_custom = presets()[0];
    g_custom.name = "CUSTOM";
    g_current = 0;
    std::ifstream f(fs::u8path(settingsFile()), std::ios::binary);
    if (f) {
        std::stringstream ss;
        ss << f.rdbuf();
        json::Value v;
        if (json::tryParse(ss.str(), v)) {
            const json::Value& c = v.get("customTheme");
            for (const Slot& sl : slots()) {
                vec3 col;
                if (readHex(c.get(sl.name).str(), col)) g_custom.*(sl.color) = col;
            }
            g_player = v.get("playerName").str();
            g_testFull = v.get("testFullscreen").boolean(false);
            g_hints = v.get("showTestHints").boolean(true);
            g_gfxHigh = v.get("graphics").str("High") != "Low";
            std::string name = v.get("theme").str();
            if (name == "CUSTOM") g_current = -1;
            for (size_t i = 0; i < presets().size(); ++i)
                if (presets()[i].name == name) g_current = (int)i;
        }
    }
    g_loaded = true;
    apply(active());
}

void save() {
    json::Value v = json::Value::object();
    v["theme"] = g_current < 0 ? std::string("CUSTOM") : presets()[(size_t)g_current].name;
    json::Value c = json::Value::object();
    for (const Slot& sl : slots()) c[sl.name] = colorHex(g_custom.*(sl.color));
    v["customTheme"] = c;
    if (!g_player.empty()) v["playerName"] = g_player;
    v["testFullscreen"] = g_testFull;
    v["showTestHints"] = g_hints;
    v["graphics"] = std::string(g_gfxHigh ? "High" : "Low");
    std::ofstream f(fs::u8path(settingsFile()), std::ios::binary);
    f << json::dump(v, 2) << "\n";
}

} // namespace theme

namespace theme {

std::string playerName() {
    if (!g_player.empty()) return g_player;
    const char* u = std::getenv("USERNAME");
    if (!u || !*u) u = std::getenv("USER");
    std::string n = u && *u ? u : "Player";
    return n.substr(0, 20);
}

bool testFullscreen() { return g_testFull; }
void setTestFullscreen(bool on) { if (on != g_testFull) { g_testFull = on; save(); } }
bool showTestHints() { return g_hints; }
bool graphicsHigh() { return g_gfxHigh; }
void setGraphicsHigh(bool on) { if (on != g_gfxHigh) { g_gfxHigh = on; save(); } }
void setShowTestHints(bool on) { if (on != g_hints) { g_hints = on; save(); } }

void setPlayerName(const std::string& name) {
    std::string n = name.substr(0, 20);
    if (n == g_player) return;
    g_player = n;
    save();
}

} // namespace theme

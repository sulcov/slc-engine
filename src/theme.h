// SLC Engine - themes: the colors of the editor and the launcher
//
// The colors in use live in theme:: (used everywhere in the UI). A theme is a full set of
// them; there are ready-made ones and a custom one the user designs. The choice is saved in
// <settings folder>/settings.json.
#pragma once
#include "kmath.h"
#include <string>
#include <vector>

namespace theme {

// the colors in use right now
extern vec3 bg, bgDark, header, widget, hover, pressed, accent, text, dim, play, danger;
extern vec3 axisX, axisY, axisZ;
extern vec3 codeBg, codeGutter;
extern bool light;                 // a light theme (dark text): the code editor picks darker syntax colors

struct Theme {
    std::string name;
    vec3 bg, bgDark, header, widget, hover, pressed, accent, text, dim, play, danger;
};

// a color slot that can be designed, with its name for the settings
struct Slot {
    const char* name;
    const char* help;
    vec3 Theme::*color;
};
const std::vector<Slot>& slots();

const std::vector<Theme>& presets();
int  current();                    // index in presets(), or -1 = the custom theme
const Theme& custom();
Theme& customMut();
void use(int preset);              // -1 = custom
void applyCustom();                // after changing custom()
const Theme& active();
vec3 textOn(const vec3& background);   // white or near-black text, whichever reads better on it
void setSettingsFile(const std::string& path);   // tests use their own file

// the name other players see in multiplayer (also kept in settings.json)
std::string playerName();
void setPlayerName(const std::string& name);

// testing (also in settings.json)
bool testFullscreen();             // tests start in fullscreen
void setTestFullscreen(bool on);
bool showTestHints();              // the key hints at the bottom during a test (first seconds, and while Tab is held)
void setShowTestHints(bool on);
bool graphicsHigh();               // post-processing (bloom, ambient occlusion, reflections...); off for slow computers
void setGraphicsHigh(bool on);

void load();                       // reads settings.json (call once at start)
void save();
std::string settingsFile();

} // namespace theme

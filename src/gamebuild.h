#pragma once
// Building a finished game: a folder with the game's .exe (its own name, icon and version details)
// and a <Name>_Data folder with the scenes, the assets and game.json. Optionally also a .zip of it.
#include <string>
#include <vector>

struct BuildSettings {
    std::string name;            // the game's name: the .exe, the window title, the save folder
    std::string author;          // shown in the .exe's details, and the save folder is <author>/<name>
    std::string version = "1.0.0";
    std::string description;     // shown in the .exe's details (empty = the name)
    std::string icon;            // an image from the project's assets (empty = the engine's icon)
    std::string startScene = "main";
    int  width = 1280, height = 720;
    bool fullscreen = false;
    bool escQuits = true;        // Esc closes the game (off: your scripts handle Esc, e.g. a pause menu)
    std::string output;          // the folder the build goes into (empty = <project>/Builds)
    bool zip = true;             // also make <Name>-<version>.zip next to it
};

struct BuildResult {
    bool ok = false;
    std::string error;
    std::string folder;          // the built game's folder
    std::string exe;             // its .exe
    std::string zip;             // the zip, if one was made
    int files = 0;
    long long bytes = 0;
    std::vector<std::string> notes;   // things worth knowing (icon not applied, ...)
};

// What a built game reads when it starts (<exe folder>/<Name>_Data/game.json).
struct GameInfo {
    std::string name, author, version, startScene = "main", dataFolder;
    int  width = 1280, height = 720;
    bool fullscreen = false, escQuits = true;
};

namespace gamebuild {

std::string safeName(const std::string& name);                     // usable as a file name
bool load(const std::string& projectFolder, BuildSettings& out);    // build.json in the project
bool save(const std::string& projectFolder, const BuildSettings& s);
// Builds the game from `projectFolder` with the running engine as the program.
BuildResult build(const std::string& projectFolder, const BuildSettings& s);
// Is the running program a built game? Looks for <exe name>_Data/game.json (or any *_Data/game.json) next to it.
bool findGame(GameInfo& out);

// helpers (also used by the tests)
std::vector<unsigned char> iconPNG(const std::vector<unsigned char>& rgbaTopFirst, int w, int h, int size);
bool writeZip(const std::string& zipPath, const std::string& folder, const std::string& rootName, int& files, std::string& error);
bool readZipNames(const std::string& zipPath, std::vector<std::string>& names);

}  // namespace gamebuild

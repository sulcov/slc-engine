// SLC Engine - projects: one folder per game, with its scenes, assets and settings
//
//   My Game/
//   ├── project.slcproj     name, main scene, dates, engine version
//   ├── main.slc            scenes
//   ├── assets/             imported models and textures
//   └── thumbnail.bmp       picture of the scene, made when you save (shown in the launcher)
#pragma once
#include <string>
#include <vector>

struct ProjectInfo {
    std::string folder;          // absolute path (UTF-8)
    std::string name;
    std::string mainScene = "main";
    std::string engine;          // engine version that last saved it
    std::string created, opened; // "2026-12-12 17:30:05"
    int  scenes = 0;
    bool missing = false;        // the folder is gone
};

namespace project {

constexpr const char* FILE_NAME = "project.slcproj";
enum class Template { Baseplate, Demo, Multiplayer, PhysicsTest };

bool read(const std::string& folder, ProjectInfo& out);
bool write(const ProjectInfo& p);
// Creates a new project folder (with a unique name inside `parentDir`) and its main scene.
bool create(const std::string& parentDir, const std::string& name, Template t, ProjectInfo& out, std::string& error);
// Turns any folder with .slc scenes (e.g. from engine 0.5) into a project.
bool adopt(const std::string& folder, ProjectInfo& out);
std::string now();                                 // local time "YYYY-MM-DD HH:MM:SS"
std::string niceTime(const std::string& stamp);    // "TODAY 17:30", "YESTERDAY", "3 DAYS AGO", or the date
std::string defaultParentDir();                    // Documents/SLC Projects
std::string thumbnailPath(const std::string& folder);
bool writeBMP(const std::string& path, int w, int h, const std::vector<unsigned char>& rgb);  // rows bottom first

// The launcher's list of known projects (stored in the user's settings folder).
struct Library {
    std::vector<std::string> folders;
    std::string parentDir;
    bool autoCheckUpdates = true;
    std::string configDir;       // empty = plat::userDataDir()

    void load();
    void save() const;
    void add(const std::string& folder);
    void remove(const std::string& folder);
    std::vector<ProjectInfo> list() const;  // most recently opened first
};

} // namespace project

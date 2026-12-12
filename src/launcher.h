// SLC Engine - the launcher: the start screen with your projects and engine updates
#pragma once
#include "project.h"
#include "renderer.h"
#include "ui.h"
#include "updater.h"
#include <string>
#include <vector>

class Launcher {
public:
    enum class Action { None, OpenProject };
    enum class Page { Projects, WhatsNew, Claude, Settings };

    void init(Renderer* r, Updater* u, project::Library* lib);
    Action frame(const plat::Input& in, float dt, int winW, int winH);
    void refresh();               // re-reads the project list (and thumbnails)
    void notify(const std::string& msg) { say(msg); }

    ProjectInfo chosen;           // the project to open after Action::OpenProject
    Page page = Page::Projects;
    std::string search;
    bool quitAfterUpdate = false; // the new engine was started; this one should close

    // for the automatic test
    const UI& uiState() const { return ui; }
    const std::vector<ProjectInfo>& projects() const { return list; }
    bool newDialogOpen() const { return newOpen; }
    bool menuOpen() const { return menu.open; }
    std::string newName = "My Game";
    int newTemplate = 0;          // 0 = Baseplate, 1 = Demo

private:
    Renderer* r = nullptr;
    Updater* updater = nullptr;
    project::Library* library = nullptr;
    UI ui;
    int winW = 1, winH = 1;
    double clock = 0;

    std::vector<ProjectInfo> list;
    float scroll = 0, contentH = 0;
    float notesScroll = 0, notesH = 0;
    int lastClick = -1;
    double lastClickTime = -10;
    int hoverCard = -1;

    bool newOpen = false;
    std::string newError;

    struct Menu {
        bool open = false;
        float x = 0, y = 0, w = 0, h = 0;
        int index = -1;
    } menu;

    std::string toast;
    float toastTime = 0;
    std::string updateError;

    void say(const std::string& msg) { toast = msg; toastTime = 4; }
    void drawSidebar(float w);
    void drawProjects(float x, float y, float w, float h);
    void drawWhatsNew(float x, float y, float w, float h);
    void drawClaude(float x, float y, float w, float h);
    void drawSettings(float x, float y, float w, float h);
    float settingsScroll = 0;
    int  claudeStatus = -1;
    double claudeLive = 10;          // seconds since the MCP heartbeat files were read
    bool claudeOnline = false;
    std::string claudeOnProject;          // claude::Status, -1 = not checked yet
    std::string claudeDetail, claudeMsg;
    bool claudeOk = true;
    void drawUpdateBanner(float x, float& y, float w);
    void drawNewDialog();
    void drawMenu();
    void openProject(int index);
    void openFromDisk();
    Action pending = Action::None;
};

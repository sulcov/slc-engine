#include "claudeconnect.h"
#include "json.h"
#include "platform.h"
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace claude {

static const char* SERVER = "slc-engine";

std::string desktopConfigPath() {
    if (const char* o = std::getenv("SLC_CLAUDE_CONFIG")) return o;
    // %APPDATA%\Claude on Windows, ~/.config/Claude on Linux: next to our own settings folder
    fs::path ours = fs::u8path(plat::userDataDir());
    return (ours.parent_path() / "Claude" / "claude_desktop_config.json").u8string();
}

static bool readText(const std::string& path, std::string& out) {
    std::ifstream f(fs::u8path(path), std::ios::binary);
    if (!f) return false;
    std::stringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    // a UTF-8 byte order mark (some editors add one)
    if (out.size() >= 3 && (unsigned char)out[0] == 0xEF && (unsigned char)out[1] == 0xBB && (unsigned char)out[2] == 0xBF) out.erase(0, 3);
    return true;
}

static bool load(json::Value& cfg, std::string* err) {
    std::string text;
    cfg = json::Value::object();
    if (!readText(desktopConfigPath(), text)) return true;   // no file yet: an empty config
    if (text.find_first_not_of(" \t\r\n") == std::string::npos) return true;
    if (!json::tryParse(text, cfg, err) || !cfg.isObject()) {
        if (err && err->empty()) *err = "the file is not a JSON object";
        return false;
    }
    return true;
}

Status desktopStatus(std::string* detail) {
    std::error_code ec;
    fs::path p = fs::u8path(desktopConfigPath());
    if (!fs::is_directory(p.parent_path(), ec)) return Status::NoClaude;
    json::Value cfg;
    std::string err;
    if (!load(cfg, &err)) { if (detail) *detail = err; return Status::BadConfig; }
    const json::Value* s = cfg.get("mcpServers").find(SERVER);
    if (!s) return Status::NotConnected;
    std::string cmd = s->get("command").str();
    if (detail) *detail = cmd;
    std::error_code e2;
    bool same = fs::equivalent(fs::u8path(cmd), fs::u8path(plat::exePath()), e2) || cmd == plat::exePath();
    return same ? Status::Connected : Status::OtherExe;
}

bool connectDesktop(std::string& msg) {
    std::string path = desktopConfigPath();
    json::Value cfg;
    std::string err;
    if (!load(cfg, &err)) {
        msg = "Claude's settings file has an error (" + err + "). Fix it, or add SLC Engine by hand.";
        return false;
    }
    std::error_code ec;
    fs::create_directories(fs::u8path(path).parent_path(), ec);
    // keep a copy of the old file, just in case
    if (fs::exists(fs::u8path(path), ec)) fs::copy_file(fs::u8path(path), fs::u8path(path + ".bak"), fs::copy_options::overwrite_existing, ec);
    json::Value server = json::Value::object();
    server["command"] = plat::exePath();
    json::Value args = json::Value::array();
    args.push("--mcp");
    server["args"] = args;
    json::Value& servers = cfg["mcpServers"];
    if (!servers.isObject()) servers = json::Value::object();
    servers[SERVER] = server;
    std::ofstream f(fs::u8path(path), std::ios::binary);
    f << json::dump(cfg, 2) << "\n";
    if (!f) {
        msg = "Couldn't write " + path;
        return false;
    }
    msg = "Done! Now quit Claude completely (also from the tray icon) and start it again.";
    return true;
}

bool disconnectDesktop(std::string& msg) {
    std::string path = desktopConfigPath();
    json::Value cfg;
    std::string err;
    if (!load(cfg, &err)) { msg = "Claude's settings file has an error (" + err + ")."; return false; }
    json::Value* servers = cfg.find("mcpServers");
    if (servers) servers->remove(SERVER);
    std::ofstream f(fs::u8path(path), std::ios::binary);
    f << json::dump(cfg, 2) << "\n";
    msg = f ? "Removed. Restart Claude to apply it." : "Couldn't write " + path;
    return (bool)f;
}

std::string claudeCodeCommand() {
    return "claude mcp add slc-engine -- \"" + plat::exePath() + "\" --mcp";
}

std::string configSnippet() {
    json::Value cfg = json::Value::object();
    json::Value server = json::Value::object();
    server["command"] = plat::exePath();
    json::Value args = json::Value::array();
    args.push("--mcp");
    server["args"] = args;
    cfg["mcpServers"][SERVER] = server;
    return json::dump(cfg, 2);
}

} // namespace claude

#include "mcpstatus.h"
#include "json.h"
#include "platform.h"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace mcpstatus {

std::string folder() {
    fs::path d = fs::u8path(plat::userDataDir()) / "mcp";
    std::error_code ec;
    fs::create_directories(d, ec);
    return d.u8string();
}

long long now() {
    return (long long)std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}

static bool sameFolder(const std::string& a, const std::string& b) {
    if (a.empty() || b.empty()) return false;
    std::error_code ec;
    if (fs::equivalent(fs::u8path(a), fs::u8path(b), ec)) return true;
    return fs::u8path(a).lexically_normal() == fs::u8path(b).lexically_normal();
}

Info read(const std::string& projectFolder) {
    Info info;
    std::error_code ec;
    long long t = now();
    long long bestAction = 0;
    for (auto it = fs::directory_iterator(fs::u8path(folder()), ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
        if (it->path().extension() != ".json") continue;
        std::ifstream f(it->path(), std::ios::binary);
        std::stringstream ss;
        ss << f.rdbuf();
        json::Value v;
        if (!json::tryParse(ss.str(), v)) continue;
        long long beat = (long long)v.get("time").num();
        if (t - beat > 6) {  // an old file: that server is gone
            f.close();
            if (t - beat > 60) fs::remove(it->path(), ec);
            continue;
        }
        ++info.servers;
        info.connected = true;
        if (info.client.empty()) info.client = v.get("client").str();
        bool here = sameFolder(v.get("projectFolder").str(), projectFolder);
        if (here) info.here = true;
        if (info.project.empty() || here) info.project = v.get("project").str();
        long long at = (long long)v.get("actionTime").num();
        if (here && at > bestAction) {
            bestAction = at;
            info.lastAction = v.get("lastAction").str();
            info.actionId = (long long)v.get("actionId").num() * 1000003LL + at;
            info.busy = t - at <= 3;
        }
    }
    return info;
}

} // namespace mcpstatus

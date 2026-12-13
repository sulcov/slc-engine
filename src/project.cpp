#include "project.h"
#include "platform.h"
#include "scene.h"
#include "version.h"
#include <algorithm>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace project {

static fs::path P(const std::string& s) { return fs::u8path(s); }
static std::string U(const fs::path& p) { return p.u8string(); }

std::string now() {
    std::time_t t = std::time(nullptr);
    std::tm tm{};
#if defined(_WIN32)
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    char buf[32];
    std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &tm);
    return buf;
}

static long long dayNumber(int y, int m, int d) {
    // days since a fixed date (civil calendar), enough to compare dates
    y -= m <= 2;
    long long era = (y >= 0 ? y : y - 399) / 400;
    long long yoe = y - era * 400;
    long long doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    long long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe;
}

std::string niceTime(const std::string& stamp) {
    int y, mo, d, h, mi;
    if (std::sscanf(stamp.c_str(), "%d-%d-%d %d:%d", &y, &mo, &d, &h, &mi) != 5) return stamp;
    int y2, mo2, d2, h2, mi2;
    std::sscanf(now().c_str(), "%d-%d-%d %d:%d", &y2, &mo2, &d2, &h2, &mi2);
    long long days = dayNumber(y2, mo2, d2) - dayNumber(y, mo, d);
    char buf[48];
    if (days == 0) std::snprintf(buf, sizeof(buf), "TODAY %02d:%02d", h, mi);
    else if (days == 1) std::snprintf(buf, sizeof(buf), "YESTERDAY %02d:%02d", h, mi);
    else if (days > 1 && days < 7) std::snprintf(buf, sizeof(buf), "%lld DAYS AGO", days);
    else std::snprintf(buf, sizeof(buf), "%d.%d.%d", d, mo, y);
    return buf;
}

std::string defaultParentDir() {
    return U(P(plat::documentsDir()) / "SLC Projects");
}

std::string thumbnailPath(const std::string& folder) {
    return U(P(folder) / "thumbnail.bmp");
}

static int countScenes(const std::string& folder) {
    int n = 0;
    std::error_code ec;
    for (auto it = fs::directory_iterator(P(folder), ec); !ec && it != fs::directory_iterator(); it.increment(ec))
        if (it->path().extension() == ".slc") ++n;
    return n;
}

bool read(const std::string& folder, ProjectInfo& out) {
    out = ProjectInfo();
    out.folder = folder;
    std::ifstream f(P(folder) / FILE_NAME);
    if (!f) { out.missing = true; out.name = U(P(folder).filename()); return false; }
    std::string line;
    if (!std::getline(f, line) || line.rfind("SLC_PROJECT", 0) != 0) { out.missing = true; return false; }
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        size_t sp = line.find(' ');
        if (sp == std::string::npos) continue;
        std::string k = line.substr(0, sp), v = line.substr(sp + 1);
        if (k == "name") out.name = v;
        else if (k == "mainScene") out.mainScene = v;
        else if (k == "engine") out.engine = v;
        else if (k == "created") out.created = v;
        else if (k == "opened") out.opened = v;
    }
    if (out.name.empty()) out.name = U(P(folder).filename());
    if (out.mainScene.empty()) out.mainScene = "main";
    out.scenes = countScenes(folder);
    return true;
}

bool write(const ProjectInfo& p) {
    std::ofstream f(P(p.folder) / FILE_NAME, std::ios::binary);
    if (!f) return false;
    f << "SLC_PROJECT 1\n"
      << "name " << p.name << "\n"
      << "mainScene " << p.mainScene << "\n"
      << "engine " << (p.engine.empty() ? SLC_VERSION : p.engine) << "\n"
      << "created " << p.created << "\n"
      << "opened " << p.opened << "\n";
    return (bool)f;
}

// a folder name that works on Windows: no \ / : * ? " < > |
static std::string safeFolderName(const std::string& name) {
    std::string s;
    for (char c : name) s += std::string("\\/:*?\"<>|").find(c) == std::string::npos ? c : '_';
    while (!s.empty() && (s.back() == ' ' || s.back() == '.')) s.pop_back();
    while (!s.empty() && s.front() == ' ') s.erase(s.begin());
    return s.empty() ? "New Game" : s;
}

bool create(const std::string& parentDir, const std::string& name, Template t, ProjectInfo& out, std::string& error) {
    std::error_code ec;
    fs::create_directories(P(parentDir), ec);
    if (ec) { error = "Can't create the folder " + parentDir + ": " + ec.message(); return false; }
    std::string base = safeFolderName(name);
    fs::path dir = P(parentDir) / P(base);
    for (int n = 2; fs::exists(dir, ec); ++n) dir = P(parentDir) / P(base + " " + std::to_string(n));
    fs::create_directories(dir, ec);
    if (ec) { error = "Can't create the folder " + U(dir) + ": " + ec.message(); return false; }

    Scene s;
    if (t == Template::Demo) s.makeDefault();
    else if (t == Template::Multiplayer) s.makeMultiplayer();
    else if (t == Template::PhysicsTest) s.makePhysicsTest();
    else s.makeBaseplate();
    if (!s.save(U(dir / "main.slc"))) { error = "Can't write the scene in " + U(dir); return false; }

    out = ProjectInfo();
    out.folder = U(fs::absolute(dir, ec));
    out.name = name.empty() ? base : name;
    out.mainScene = "main";
    out.engine = SLC_VERSION;
    out.created = out.opened = now();
    out.scenes = 1;
    if (!write(out)) { error = "Can't write " + std::string(FILE_NAME); return false; }
    return true;
}

bool adopt(const std::string& folder, ProjectInfo& out) {
    if (read(folder, out)) return true;
    out = ProjectInfo();
    out.folder = folder;
    out.name = U(P(folder).filename());
    // the main scene: scene.slc (the old default), else the first .slc found
    std::error_code ec;
    std::string first;
    for (auto it = fs::directory_iterator(P(folder), ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
        if (it->path().extension() != ".slc") continue;
        std::string stem = U(it->path().stem());
        if (stem == "test_scene") continue;
        if (stem == "scene" || first.empty()) first = stem;
    }
    out.mainScene = first.empty() ? "main" : first;
    out.engine = SLC_VERSION;
    out.created = out.opened = now();
    out.scenes = countScenes(folder);
    return write(out);
}

bool writeBMP(const std::string& path, int w, int h, const std::vector<unsigned char>& rgb) {
    std::ofstream f(P(path), std::ios::binary);
    if (!f) return false;
    int rowSize = (w * 3 + 3) & ~3;
    int dataSize = rowSize * h;
    auto u32 = [&](unsigned v) { char b[4] = {(char)v, (char)(v >> 8), (char)(v >> 16), (char)(v >> 24)}; f.write(b, 4); };
    auto u16 = [&](unsigned v) { char b[2] = {(char)v, (char)(v >> 8)}; f.write(b, 2); };
    f.write("BM", 2);
    u32(54 + dataSize); u32(0); u32(54);
    u32(40); u32((unsigned)w); u32((unsigned)h); u16(1); u16(24); u32(0); u32((unsigned)dataSize);
    u32(2835); u32(2835); u32(0); u32(0);
    std::vector<char> row((size_t)rowSize, 0);
    for (int y = 0; y < h; ++y) {  // BMP rows are stored bottom first, like OpenGL
        for (int x = 0; x < w; ++x) {
            const unsigned char* p = &rgb[((size_t)y * w + x) * 3];
            row[(size_t)x * 3] = (char)p[2];
            row[(size_t)x * 3 + 1] = (char)p[1];
            row[(size_t)x * 3 + 2] = (char)p[0];
        }
        f.write(row.data(), rowSize);
    }
    return (bool)f;
}

// ---------------------------------------------------------------- library

static std::string configFile(const Library& l) {
    std::string dir = l.configDir.empty() ? plat::userDataDir() : l.configDir;
    return U(P(dir) / "launcher.ini");
}

void Library::load() {
    folders.clear();
    parentDir = defaultParentDir();
    std::ifstream f(P(configFile(*this)));
    std::string line;
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        size_t sp = line.find(' ');
        if (sp == std::string::npos) continue;
        std::string k = line.substr(0, sp), v = line.substr(sp + 1);
        if (k == "project") folders.push_back(v);
        else if (k == "projectsDir") parentDir = v;
        else if (k == "autoCheckUpdates") autoCheckUpdates = v != "0";
    }
    // projects in the default folder appear even if they were never opened from the launcher
    std::error_code ec;
    for (auto it = fs::directory_iterator(P(parentDir), ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
        if (!it->is_directory(ec)) continue;
        if (fs::exists(it->path() / FILE_NAME, ec)) add(U(it->path()));
    }
}

void Library::save() const {
    std::ofstream f(P(configFile(*this)), std::ios::binary);
    f << "projectsDir " << parentDir << "\n";
    f << "autoCheckUpdates " << (autoCheckUpdates ? 1 : 0) << "\n";
    for (const std::string& p : folders) f << "project " << p << "\n";
}

static bool samePath(const std::string& a, const std::string& b) {
    std::error_code ec;
    if (fs::equivalent(P(a), P(b), ec)) return true;
    return P(a).lexically_normal() == P(b).lexically_normal();
}

void Library::add(const std::string& folder) {
    for (const std::string& f : folders) if (samePath(f, folder)) return;
    folders.push_back(folder);
}

void Library::remove(const std::string& folder) {
    folders.erase(std::remove_if(folders.begin(), folders.end(), [&](const std::string& f) { return samePath(f, folder); }),
                  folders.end());
}

std::vector<ProjectInfo> Library::list() const {
    std::vector<std::pair<ProjectInfo, size_t>> all;
    for (size_t i = 0; i < folders.size(); ++i) {
        ProjectInfo p;
        read(folders[i], p);
        all.push_back({p, i});
    }
    std::sort(all.begin(), all.end(), [](const std::pair<ProjectInfo, size_t>& a, const std::pair<ProjectInfo, size_t>& b) {
        if (a.first.missing != b.first.missing) return !a.first.missing;
        if (a.first.opened != b.first.opened) return a.first.opened > b.first.opened;  // "YYYY-MM-DD HH:MM:SS" sorts as text
        return a.second > b.second;  // same second: the one added later first
    });
    std::vector<ProjectInfo> out;
    for (auto& p : all) out.push_back(p.first);
    return out;
}

} // namespace project

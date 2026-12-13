// SLC Engine - building a finished game (see gamebuild.h).
#include "gamebuild.h"
#include "image.h"
#include "json.h"
#include "platform.h"
#include "version.h"
#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <sys/stat.h>
#endif

// from stb_image_write (compiled in mcp.cpp)
extern "C" unsigned char* stbi_write_png_to_mem(const unsigned char* pixels, ptrdiff_t stride, int x, int y, int n, int* outLen);
extern "C" unsigned char* stbi_zlib_compress(unsigned char* data, int len, int* outLen, int quality);

namespace fs = std::filesystem;

namespace {

fs::path P(const std::string& s) { return fs::u8path(s); }
std::string U(const fs::path& p) { return p.u8string(); }

bool readFile(const fs::path& p, std::vector<unsigned char>& out) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return false;
    out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    return true;
}

bool writeFile(const fs::path& p, const void* data, size_t n) {
    std::ofstream f(p, std::ios::binary);
    if (!f) return false;
    f.write((const char*)data, (std::streamsize)n);
    return (bool)f;
}

std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t"), b = s.find_last_not_of(" \t");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

// ------------------------------------------------------------------ icons

// a square icon: the image fitted inside (transparent around it), averaged down
std::vector<unsigned char> fitSquare(const std::vector<unsigned char>& src, int w, int h, int size) {
    std::vector<unsigned char> out((size_t)size * size * 4, 0);
    float scale = (float)size / (float)std::max(w, h);
    float dw = w * scale, dh = h * scale;
    float ox = (size - dw) * 0.5f, oy = (size - dh) * 0.5f;
    const int SS = 4;   // samples per pixel side
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x) {
            float acc[4] = {0, 0, 0, 0};
            int n = 0;
            for (int sy = 0; sy < SS; ++sy)
                for (int sx = 0; sx < SS; ++sx) {
                    float fx = (x + (sx + 0.5f) / SS - ox) / scale, fy = (y + (sy + 0.5f) / SS - oy) / scale;
                    ++n;
                    if (fx < 0 || fy < 0 || fx >= w || fy >= h) continue;
                    const unsigned char* p = &src[((size_t)(int)fy * w + (int)fx) * 4];
                    float a = p[3] / 255.0f;
                    acc[0] += p[0] * a; acc[1] += p[1] * a; acc[2] += p[2] * a; acc[3] += a;
                }
            unsigned char* d = &out[((size_t)y * size + x) * 4];
            if (acc[3] > 0) {
                d[0] = (unsigned char)std::lround(acc[0] / acc[3]);
                d[1] = (unsigned char)std::lround(acc[1] / acc[3]);
                d[2] = (unsigned char)std::lround(acc[2] / acc[3]);
            }
            d[3] = (unsigned char)std::lround(255.0f * acc[3] / n);
        }
    return out;
}

// ------------------------------------------------------------------ zip

uint32_t crc32(const unsigned char* d, size_t n, uint32_t c = 0) {
    static uint32_t table[256];
    static bool made = false;
    if (!made) {
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t r = i;
            for (int k = 0; k < 8; ++k) r = (r & 1) ? 0xEDB88320u ^ (r >> 1) : r >> 1;
            table[i] = r;
        }
        made = true;
    }
    c = ~c;
    for (size_t i = 0; i < n; ++i) c = table[(c ^ d[i]) & 0xFF] ^ (c >> 8);
    return ~c;
}

void put16(std::vector<unsigned char>& v, uint32_t x) { v.push_back(x & 0xFF); v.push_back((x >> 8) & 0xFF); }
void put32(std::vector<unsigned char>& v, uint32_t x) { put16(v, x & 0xFFFF); put16(v, x >> 16); }
uint32_t get16(const unsigned char* p) { return p[0] | (p[1] << 8); }
uint32_t get32(const unsigned char* p) { return get16(p) | (get16(p + 2) << 16); }

#if defined(_WIN32)
// ------------------------------------------------------------------ Windows: icon and details in the .exe

std::wstring W(const std::string& s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring w(n > 0 ? n - 1 : 0, L'\0');
    if (n > 1) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &w[0], n);
    return w;
}

// the resource types, as wide strings (RT_ICON etc. are narrow without UNICODE)
const LPCWSTR R_ICON = MAKEINTRESOURCEW(3), R_GROUP_ICON = MAKEINTRESOURCEW(14), R_VERSION = MAKEINTRESOURCEW(16);

struct ResEntry { LPCWSTR type; std::wstring name; WORD id; bool byId; WORD lang; };

BOOL CALLBACK onLang(HMODULE, LPCWSTR type, LPCWSTR name, WORD lang, LONG_PTR param) {
    auto* v = (std::vector<ResEntry>*)param;
    ResEntry e;
    e.type = type;
    e.byId = IS_INTRESOURCE(name);
    e.id = e.byId ? (WORD)(ULONG_PTR)name : 0;
    if (!e.byId) e.name = name;
    e.lang = lang;
    v->push_back(e);
    return TRUE;
}
BOOL CALLBACK onName(HMODULE m, LPCWSTR type, LPWSTR name, LONG_PTR param) {
    EnumResourceLanguagesW(m, type, name, onLang, param);
    return TRUE;
}

// the details Windows shows for the .exe (Properties > Details)
std::vector<unsigned char> versionResource(const BuildSettings& s, const std::string& exeName) {
    std::vector<unsigned char> b;
    auto align = [&]() { while (b.size() % 4) b.push_back(0); };
    auto wstr = [&](const std::string& t) {
        std::wstring w = W(t);
        for (wchar_t c : w) put16(b, (uint16_t)c);
        put16(b, 0);
    };
    // a block: length, value length, type, key, then the value and the children; returns where it starts
    auto begin = [&](uint16_t valueLen, uint16_t type, const std::string& key) {
        align();
        size_t at = b.size();
        put16(b, 0);
        put16(b, valueLen);
        put16(b, type);
        wstr(key);
        align();
        return at;
    };
    auto end = [&](size_t at) {
        size_t len = b.size() - at;
        b[at] = len & 0xFF;
        b[at + 1] = (len >> 8) & 0xFF;
    };
    int v[4] = {0, 0, 0, 0};
    std::sscanf(s.version.c_str(), "%d.%d.%d.%d", &v[0], &v[1], &v[2], &v[3]);
    size_t root = begin(52, 0, "VS_VERSION_INFO");
    put32(b, 0xFEEF04BD);
    put32(b, 0x00010000);
    put32(b, (v[0] << 16) | (v[1] & 0xFFFF));
    put32(b, (v[2] << 16) | (v[3] & 0xFFFF));
    put32(b, (v[0] << 16) | (v[1] & 0xFFFF));
    put32(b, (v[2] << 16) | (v[3] & 0xFFFF));
    put32(b, 0x3F);        // flags mask
    put32(b, 0);           // flags
    put32(b, 0x00040004);  // VOS_NT_WINDOWS32
    put32(b, 1);           // VFT_APP
    put32(b, 0);
    put32(b, 0);
    put32(b, 0);
    size_t sfi = begin(0, 1, "StringFileInfo");
    size_t table = begin(0, 1, "040904b0");
    std::time_t now = std::time(nullptr);
    std::tm* lt = std::localtime(&now);
    std::string year = std::to_string(lt ? lt->tm_year + 1900 : 2026);
    std::string desc = s.description.empty() ? s.name : s.description;
    const std::pair<std::string, std::string> strings[] = {
        {"CompanyName", s.author},
        {"FileDescription", desc},
        {"FileVersion", s.version},
        {"InternalName", s.name},
        {"LegalCopyright", s.author.empty() ? "" : "(c) " + year + " " + s.author},
        {"OriginalFilename", exeName},
        {"ProductName", s.name},
        {"ProductVersion", s.version},
        {"Comments", "Made with SLC Engine " SLC_VERSION},
    };
    for (const auto& kv : strings) {
        uint16_t n = (uint16_t)(W(kv.second).size() + 1);
        size_t at = begin(n, 1, kv.first);
        wstr(kv.second);
        end(at);
    }
    end(table);
    end(sfi);
    size_t vfi = begin(0, 1, "VarFileInfo");
    size_t var = begin(4, 0, "Translation");
    put16(b, 0x0409);
    put16(b, 0x04B0);
    end(var);
    end(vfi);
    end(root);
    return b;
}

bool applyResources(const std::string& exe, const BuildSettings& s, const std::vector<std::vector<unsigned char>>& icons,
                    const std::vector<int>& sizes, std::string& error) {
    std::wstring we = W(exe);
    // the resources it already has (the engine's icon and details): removed first
    std::vector<ResEntry> old;
    if (HMODULE m = LoadLibraryExW(we.c_str(), nullptr, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE)) {
        if (!icons.empty()) {
            EnumResourceNamesW(m, R_ICON, onName, (LONG_PTR)&old);
            EnumResourceNamesW(m, R_GROUP_ICON, onName, (LONG_PTR)&old);
        }
        EnumResourceNamesW(m, R_VERSION, onName, (LONG_PTR)&old);
        FreeLibrary(m);
    }
    HANDLE h = BeginUpdateResourceW(we.c_str(), FALSE);
    if (!h) { error = "Can't change the game's .exe (icon and details)"; return false; }
    for (const ResEntry& e : old)
        UpdateResourceW(h, e.type, e.byId ? MAKEINTRESOURCEW(e.id) : e.name.c_str(), e.lang, nullptr, 0);
    const WORD lang = MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US);
    if (!icons.empty()) {
        std::vector<unsigned char> group;
        put16(group, 0);
        put16(group, 1);
        put16(group, (uint32_t)icons.size());
        for (size_t i = 0; i < icons.size(); ++i) {
            UpdateResourceW(h, R_ICON, MAKEINTRESOURCEW(i + 1), lang, (void*)icons[i].data(), (DWORD)icons[i].size());
            int sz = sizes[i];
            group.push_back(sz >= 256 ? 0 : (unsigned char)sz);
            group.push_back(sz >= 256 ? 0 : (unsigned char)sz);
            group.push_back(0);
            group.push_back(0);
            put16(group, 1);
            put16(group, 32);
            put32(group, (uint32_t)icons[i].size());
            put16(group, (uint32_t)(i + 1));
        }
        UpdateResourceW(h, R_GROUP_ICON, MAKEINTRESOURCEW(1), lang, group.data(), (DWORD)group.size());
    }
    std::vector<unsigned char> ver = versionResource(s, U(P(exe).filename()));
    UpdateResourceW(h, R_VERSION, MAKEINTRESOURCEW(1), lang, ver.data(), (DWORD)ver.size());
    if (!EndUpdateResourceW(h, FALSE)) { error = "Can't save the icon and details into the game's .exe"; return false; }
    return true;
}
#endif

}  // namespace

namespace gamebuild {

std::string safeName(const std::string& name) {
    std::string out;
    for (unsigned char c : name) {
        if (c >= 0x80 || std::isalnum(c) || c == ' ' || c == '-' || c == '_' || c == '.') out += (char)c;
    }
    out = trim(out);
    while (!out.empty() && out.back() == '.') out.pop_back();
    return out.empty() ? "Game" : out;
}

bool load(const std::string& folder, BuildSettings& s) {
    std::vector<unsigned char> d;
    if (!readFile(P(folder) / "build.json", d)) return false;
    json::Value v;
    if (!json::tryParse(std::string(d.begin(), d.end()), v) || !v.isObject()) return false;
    s.name = v.get("name").str(s.name);
    s.author = v.get("author").str(s.author);
    s.version = v.get("version").str(s.version);
    s.description = v.get("description").str(s.description);
    s.icon = v.get("icon").str(s.icon);
    s.startScene = v.get("startScene").str(s.startScene);
    s.width = (int)v.get("width").num(s.width);
    s.height = (int)v.get("height").num(s.height);
    s.fullscreen = v.get("fullscreen").boolean(s.fullscreen);
    s.escQuits = v.get("escQuits").boolean(s.escQuits);
    s.output = v.get("output").str(s.output);
    s.zip = v.get("zip").boolean(s.zip);
    return true;
}

bool save(const std::string& folder, const BuildSettings& s) {
    json::Value v = json::Value::object();
    v["name"] = s.name;
    v["author"] = s.author;
    v["version"] = s.version;
    v["description"] = s.description;
    v["icon"] = s.icon;
    v["startScene"] = s.startScene;
    v["width"] = (double)s.width;
    v["height"] = (double)s.height;
    v["fullscreen"] = s.fullscreen;
    v["escQuits"] = s.escQuits;
    v["output"] = s.output;
    v["zip"] = s.zip;
    std::string t = json::dump(v, 2);
    return writeFile(P(folder) / "build.json", t.data(), t.size());
}

std::vector<unsigned char> iconPNG(const std::vector<unsigned char>& rgba, int w, int h, int size) {
    std::vector<unsigned char> px = fitSquare(rgba, w, h, size), out;
    int len = 0;
    unsigned char* png = stbi_write_png_to_mem(px.data(), size * 4, size, size, 4, &len);
    if (png) {
        out.assign(png, png + len);
        std::free(png);
    }
    return out;
}

bool writeZip(const std::string& zipPath, const std::string& folder, const std::string& rootName, int& files, std::string& error) {
    std::vector<fs::path> list;
    std::error_code ec;
    for (auto it = fs::recursive_directory_iterator(P(folder), ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec))
        if (it->is_regular_file(ec)) list.push_back(it->path());
    std::sort(list.begin(), list.end());
    std::ofstream f(P(zipPath), std::ios::binary);
    if (!f) { error = "Can't write " + zipPath; return false; }
    std::time_t now = std::time(nullptr);
    std::tm* t = std::localtime(&now);
    uint32_t dosTime = t ? (uint32_t)((t->tm_hour << 11) | (t->tm_min << 5) | (t->tm_sec / 2)) : 0;
    uint32_t dosDate = t ? (uint32_t)(((t->tm_year - 80) << 9) | ((t->tm_mon + 1) << 5) | t->tm_mday) : 0;
    std::vector<unsigned char> central;
    uint64_t offset = 0;
    files = 0;
    for (const fs::path& p : list) {
        std::vector<unsigned char> data;
        if (!readFile(p, data)) { error = "Can't read " + U(p); return false; }
        std::string name = rootName + "/" + fs::relative(p, P(folder), ec).generic_u8string();
        uint32_t crc = crc32(data.data(), data.size());
        // deflate (zlib's stream without its 2-byte header and 4-byte checksum); stored when that is not smaller
        std::vector<unsigned char> packed;
        uint16_t method = 0;
        if (data.size() > 64 && data.size() < 0x7FFFFFFF) {
            int zlen = 0;
            unsigned char* z = stbi_zlib_compress(data.data(), (int)data.size(), &zlen, 6);
            if (z && zlen > 6 && (size_t)(zlen - 6) < data.size()) {
                packed.assign(z + 2, z + zlen - 4);
                method = 8;
            }
            if (z) std::free(z);
        }
        const std::vector<unsigned char>& body = method ? packed : data;
        if (offset > 0xFFFFFFFFull || body.size() > 0xFFFFFFFFull) { error = "The game is too big for a zip (over 4 GB)"; return false; }
        std::vector<unsigned char> h;
        put32(h, 0x04034b50);
        put16(h, 20);
        put16(h, 0x0800);    // the names are UTF-8
        put16(h, method);
        put16(h, dosTime);
        put16(h, dosDate);
        put32(h, crc);
        put32(h, (uint32_t)body.size());
        put32(h, (uint32_t)data.size());
        put16(h, (uint32_t)name.size());
        put16(h, 0);
        h.insert(h.end(), name.begin(), name.end());
        f.write((const char*)h.data(), (std::streamsize)h.size());
        f.write((const char*)body.data(), (std::streamsize)body.size());
        put32(central, 0x02014b50);
        put16(central, 0x031E);   // made by: Unix-style attributes
        put16(central, 20);
        put16(central, 0x0800);
        put16(central, method);
        put16(central, dosTime);
        put16(central, dosDate);
        put32(central, crc);
        put32(central, (uint32_t)body.size());
        put32(central, (uint32_t)data.size());
        put16(central, (uint32_t)name.size());
        put16(central, 0);
        put16(central, 0);
        put16(central, 0);
        put16(central, 0);
        bool exe = p.extension() == ".exe" || p.extension().empty();
        put32(central, (uint32_t)((exe ? 0100755u : 0100644u) << 16));
        put32(central, (uint32_t)offset);
        central.insert(central.end(), name.begin(), name.end());
        offset += h.size() + body.size();
        ++files;
    }
    std::vector<unsigned char> e;
    put32(e, 0x06054b50);
    put16(e, 0);
    put16(e, 0);
    put16(e, (uint32_t)files);
    put16(e, (uint32_t)files);
    put32(e, (uint32_t)central.size());
    put32(e, (uint32_t)offset);
    put16(e, 0);
    f.write((const char*)central.data(), (std::streamsize)central.size());
    f.write((const char*)e.data(), (std::streamsize)e.size());
    if (!f) { error = "Can't write " + zipPath; return false; }
    return true;
}

bool readZipNames(const std::string& zipPath, std::vector<std::string>& names) {
    std::vector<unsigned char> d;
    if (!readFile(P(zipPath), d) || d.size() < 22) return false;
    size_t eocd = d.size() - 22;
    while (eocd > 0 && get32(&d[eocd]) != 0x06054b50) --eocd;
    if (get32(&d[eocd]) != 0x06054b50) return false;
    uint32_t count = get16(&d[eocd + 10]), at = get32(&d[eocd + 16]);
    for (uint32_t i = 0; i < count; ++i) {
        if (at + 46 > d.size() || get32(&d[at]) != 0x02014b50) return false;
        uint32_t n = get16(&d[at + 28]), x = get16(&d[at + 30]), c = get16(&d[at + 32]);
        if (at + 46 + n > d.size()) return false;
        names.emplace_back((const char*)&d[at + 46], n);
        at += 46 + n + x + c;
    }
    return true;
}

BuildResult build(const std::string& projectFolder, const BuildSettings& s0) {
    BuildResult r;
    BuildSettings s = s0;
    s.name = trim(s.name);
    s.version = trim(s.version);
    if (s.name.empty()) { r.error = "The game needs a name"; return r; }
    if (s.version.empty()) s.version = "1.0.0";
    std::string safe = safeName(s.name);
    std::error_code ec;
    fs::path proj = P(projectFolder);
    if (!fs::exists(proj / (s.startScene + ".slc"), ec)) { r.error = "The start scene " + s.startScene + ".slc doesn't exist"; return r; }

    fs::path out = s.output.empty() ? proj / "Builds" : P(s.output);
    fs::path dir = out / P(safe);
    fs::path data = dir / P(safe + "_Data");
#if defined(_WIN32)
    fs::path exe = dir / P(safe + ".exe");
#else
    fs::path exe = dir / P(safe);
#endif
    // an older build of this game is replaced; any other folder with files in it is left alone
    if (fs::exists(dir, ec)) {
        bool ours = false;
        for (auto& it : fs::directory_iterator(dir, ec))
            if (it.is_directory() && fs::exists(it.path() / "game.json")) ours = true;
        if (ours) fs::remove_all(dir, ec);
        else if (!fs::is_empty(dir, ec)) { r.error = "The folder " + U(dir) + " already has other files in it"; return r; }
    }
    fs::create_directories(data, ec);
    if (ec) { r.error = "Can't create " + U(data); return r; }

    // the program: a copy of this engine, under the game's name
    fs::copy_file(P(plat::exePath()), exe, fs::copy_options::overwrite_existing, ec);
    if (ec) { r.error = "Can't copy the engine to " + U(exe); return r; }
#if !defined(_WIN32)
    ::chmod(U(exe).c_str(), 0755);
#endif

    // the game: every scene and the assets folder
    for (auto& it : fs::directory_iterator(proj, ec))
        if (it.is_regular_file() && it.path().extension() == ".slc") fs::copy_file(it.path(), data / it.path().filename(), fs::copy_options::overwrite_existing, ec);
    if (fs::exists(proj / "assets", ec)) {
        fs::copy(proj / "assets", data / "assets", fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
        if (ec) { r.error = "Can't copy the assets: " + ec.message(); return r; }
    }

    // the icon
    std::vector<std::vector<unsigned char>> icons;
    std::vector<int> sizes;
    if (!s.icon.empty()) {
        std::vector<unsigned char> px;
        int w = 0, h = 0;
        if (loadImageRGBA(U(proj / P(s.icon)), px, w, h) && w > 0 && h > 0) {
            // the loader gives rows bottom first
            std::vector<unsigned char> top(px.size());
            for (int y = 0; y < h; ++y) std::memcpy(&top[(size_t)y * w * 4], &px[(size_t)(h - 1 - y) * w * 4], (size_t)w * 4);
            for (int sz : {256, 64, 48, 32, 16}) {
                icons.push_back(iconPNG(top, w, h, sz));
                sizes.push_back(sz);
            }
            writeFile(data / "icon.png", icons[0].data(), icons[0].size());
        } else r.notes.push_back("The icon " + s.icon + " couldn't be read, so the game uses the engine's icon");
    }

    // what the game reads when it starts
    json::Value g = json::Value::object();
    g["name"] = s.name;
    g["author"] = s.author;
    g["version"] = s.version;
    g["startScene"] = s.startScene;
    g["width"] = (double)s.width;
    g["height"] = (double)s.height;
    g["fullscreen"] = s.fullscreen;
    g["escQuits"] = s.escQuits;
    g["engine"] = std::string(SLC_VERSION);
    std::string gj = json::dump(g, 2);
    if (!writeFile(data / "game.json", gj.data(), gj.size())) { r.error = "Can't write game.json"; return r; }

#if defined(_WIN32)
    std::string resErr;
    if (!applyResources(U(exe), s, icons, sizes, resErr)) r.notes.push_back(resErr);
#else
    if (!icons.empty()) r.notes.push_back("The .exe icon is set when you build on Windows; icon.png is in the game's data");
#endif

    for (auto it = fs::recursive_directory_iterator(dir, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec))
        if (it->is_regular_file(ec)) {
            ++r.files;
            r.bytes += (long long)it->file_size(ec);
        }

    if (s.zip) {
        std::string ver;
        for (char c : s.version) ver += std::isalnum((unsigned char)c) || c == '.' || c == '-' ? c : '_';
        fs::path z = out / P(safe + "-" + ver + ".zip");
        int n = 0;
        std::string err;
        if (writeZip(U(z), U(dir), safe, n, err)) r.zip = U(z);
        else r.notes.push_back(err);
    }
    r.ok = true;
    r.folder = U(dir);
    r.exe = U(exe);
    return r;
}

bool findGame(GameInfo& out) {
    std::error_code ec;
    fs::path exe = P(plat::exePath());
    fs::path dir = exe.parent_path();
    std::vector<fs::path> tries = {dir / P(exe.stem().u8string() + "_Data")};
    for (auto& it : fs::directory_iterator(dir, ec)) {
        std::string n = it.path().filename().u8string();
        if (it.is_directory() && n.size() > 5 && n.substr(n.size() - 5) == "_Data") tries.push_back(it.path());
    }
    for (const fs::path& d : tries) {
        std::vector<unsigned char> raw;
        if (!readFile(d / "game.json", raw)) continue;
        json::Value v;
        if (!json::tryParse(std::string(raw.begin(), raw.end()), v) || !v.isObject()) continue;
        out.name = v.get("name").str("Game");
        out.author = v.get("author").str();
        out.version = v.get("version").str("1.0.0");
        out.startScene = v.get("startScene").str("main");
        out.width = std::max(320, (int)v.get("width").num(1280));
        out.height = std::max(240, (int)v.get("height").num(720));
        out.fullscreen = v.get("fullscreen").boolean(false);
        out.escQuits = v.get("escQuits").boolean(true);
        out.dataFolder = U(d);
        return true;
    }
    return false;
}

}  // namespace gamebuild

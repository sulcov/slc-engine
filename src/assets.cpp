#include "assets.h"
#include "audio.h"
#include "image.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <sstream>
#include <unordered_map>

namespace fs = std::filesystem;

namespace {

std::map<std::string, std::unique_ptr<ModelAsset>> g_models;

fs::path upath(const std::string& s) { return fs::u8path(s); }
std::string ustr(const fs::path& p) { return p.generic_u8string(); }

std::string lower(std::string s) {
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

std::string extOf(const std::string& path) {
    return lower(ustr(upath(path).extension()));
}

std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

// "map_Kd -s 2 2 1 textures/wood.png" -> "textures/wood.png"
// (options start with '-'; the file name is everything after them and may contain spaces)
std::string mtlMapPath(const std::string& rest) {
    std::istringstream in(rest);
    std::vector<std::string> tok;
    std::string t;
    while (in >> t) tok.push_back(t);
    size_t i = 0;
    while (i < tok.size() && tok[i].size() > 1 && tok[i][0] == '-') {
        // skip the option and its numeric arguments
        ++i;
        while (i < tok.size() && (std::isdigit((unsigned char)tok[i][0]) || tok[i][0] == '.' ||
                                  (tok[i][0] == '-' && tok[i].size() > 1 && std::isdigit((unsigned char)tok[i][1]))))
            ++i;
    }
    std::string out;
    for (; i < tok.size(); ++i) out += (out.empty() ? "" : " ") + tok[i];
    for (char& c : out) if (c == '\\') c = '/';
    return out;
}

struct Material {
    vec3 color{1, 1, 1};
    std::string texture;
};

void loadMtl(const fs::path& file, std::map<std::string, Material>& mats) {
    std::ifstream f(file);
    if (!f) return;
    std::string line, cur;
    while (std::getline(f, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#') continue;
        std::string key = line.substr(0, line.find_first_of(" \t"));
        std::string rest = line.size() > key.size() ? trim(line.substr(key.size())) : "";
        if (key == "newmtl") { cur = rest; mats[cur] = Material(); }
        else if (cur.empty()) continue;
        else if (key == "Kd") {
            vec3 c{1, 1, 1};
            std::sscanf(rest.c_str(), "%f %f %f", &c.x, &c.y, &c.z);
            mats[cur].color = c;
        } else if (key == "map_Kd") {
            std::string p = mtlMapPath(rest);
            if (!p.empty()) mats[cur].texture = ustr((file.parent_path() / upath(p)).lexically_normal());
        }
    }
}

struct VKey {
    int v, t, n;
    bool operator==(const VKey& o) const { return v == o.v && t == o.t && n == o.n; }
};
struct VKeyHash {
    size_t operator()(const VKey& k) const { return ((size_t)k.v * 73856093u) ^ ((size_t)k.t * 19349663u) ^ ((size_t)k.n * 83492791u); }
};

void loadObj(const std::string& path, ModelAsset& m) {
    fs::path file = upath(path);
    std::ifstream f(file);
    if (!f) { m.error = "Cannot open " + path; return; }

    std::vector<vec3> pos, nrm;
    std::vector<float> uvs;  // pairs
    std::map<std::string, Material> mats;
    std::map<std::string, int> partOf;    // material -> part index
    std::vector<std::unordered_map<VKey, unsigned, VKeyHash>> dedup;
    int cur = -1;
    bool keepOrigin = false;

    auto usePart = [&](const std::string& matName) {
        auto it = partOf.find(matName);
        if (it != partOf.end()) { cur = it->second; return; }
        ModelPart p;
        auto mt = mats.find(matName);
        if (mt != mats.end()) { p.color = mt->second.color; p.texture = mt->second.texture; }
        m.parts.push_back(p);
        dedup.emplace_back();
        cur = (int)m.parts.size() - 1;
        partOf[matName] = cur;
    };
    auto resolve = [](int i, size_t n) { return i < 0 ? (int)n + i : i - 1; };

    std::string line;
    while (std::getline(f, line)) {
        if (line.compare(0, 17, "# slc-keep-origin") == 0) keepOrigin = true;
        if (line.empty() || line[0] == '#') continue;
        const char* s = line.c_str();
        if (s[0] == 'v' && s[1] == ' ') {
            vec3 p;
            std::sscanf(s + 2, "%f %f %f", &p.x, &p.y, &p.z);
            pos.push_back(p);
        } else if (s[0] == 'v' && s[1] == 't') {
            float u = 0, v = 0;
            std::sscanf(s + 3, "%f %f", &u, &v);
            uvs.push_back(u);
            uvs.push_back(v);
        } else if (s[0] == 'v' && s[1] == 'n') {
            vec3 n;
            std::sscanf(s + 3, "%f %f %f", &n.x, &n.y, &n.z);
            nrm.push_back(n);
        } else if (line.compare(0, 7, "mtllib ") == 0) {
            loadMtl(file.parent_path() / upath(trim(line.substr(7))), mats);
        } else if (line.compare(0, 7, "usemtl ") == 0) {
            usePart(trim(line.substr(7)));
        } else if (s[0] == 'f' && s[1] == ' ') {
            if (cur < 0) usePart("");
            std::istringstream in(line.substr(2));
            std::string tok;
            std::vector<VKey> face;
            while (in >> tok) {
                VKey k{0, -1, -1};
                int a = 0, b = 0, c = 0;
                if (std::sscanf(tok.c_str(), "%d/%d/%d", &a, &b, &c) == 3) k = {a, b, c};
                else if (std::sscanf(tok.c_str(), "%d//%d", &a, &c) == 2) k = {a, 0, c};
                else if (std::sscanf(tok.c_str(), "%d/%d", &a, &b) == 2) k = {a, b, 0};
                else if (std::sscanf(tok.c_str(), "%d", &a) == 1) k = {a, 0, 0};
                else continue;
                k.v = resolve(k.v, pos.size());
                k.t = k.t ? resolve(k.t, uvs.size() / 2) : -1;
                k.n = k.n ? resolve(k.n, nrm.size()) : -1;
                if (k.v < 0 || k.v >= (int)pos.size()) continue;
                if (k.t >= (int)(uvs.size() / 2)) k.t = -1;
                if (k.n >= (int)nrm.size()) k.n = -1;
                face.push_back(k);
            }
            if (face.size() < 3) continue;
            ModelPart& part = m.parts[cur];
            vec3 fn = normalize(cross(pos[face[1].v] - pos[face[0].v], pos[face[2].v] - pos[face[0].v]));
            std::vector<unsigned> ids;
            for (const VKey& k : face) {
                if (k.n >= 0) {
                    auto& d = dedup[cur];
                    auto it = d.find(k);
                    if (it != d.end()) { ids.push_back(it->second); continue; }
                    d[k] = (unsigned)part.verts.size();
                }
                Vertex v;
                v.pos = pos[k.v];
                v.normal = k.n >= 0 ? normalize(nrm[k.n]) : fn;  // no normals in the file: flat shading
                v.color = {1, 1, 1};
                if (k.t >= 0) { v.u = uvs[k.t * 2]; v.v = uvs[k.t * 2 + 1]; }
                ids.push_back((unsigned)part.verts.size());
                part.verts.push_back(v);
            }
            for (size_t i = 1; i + 1 < ids.size(); ++i) {  // polygon -> triangle fan
                part.idx.insert(part.idx.end(), {ids[0], ids[i], ids[i + 1]});
                ++m.triangles;
            }
        }
    }

    // drop empty parts, center the model on the origin
    m.parts.erase(std::remove_if(m.parts.begin(), m.parts.end(), [](const ModelPart& p) { return p.idx.empty(); }),
                  m.parts.end());
    if (m.parts.empty()) { m.error = "No faces in " + path; return; }
    vec3 mn{1e30f, 1e30f, 1e30f}, mx{-1e30f, -1e30f, -1e30f};
    for (const ModelPart& p : m.parts)
        for (const Vertex& v : p.verts) {
            mn = {std::fmin(mn.x, v.pos.x), std::fmin(mn.y, v.pos.y), std::fmin(mn.z, v.pos.z)};
            mx = {std::fmax(mx.x, v.pos.x), std::fmax(mx.y, v.pos.y), std::fmax(mx.z, v.pos.z)};
        }
    vec3 c = keepOrigin ? vec3() : (mn + mx) * 0.5f;   // imported glTF keeps its pivot
    for (ModelPart& p : m.parts)
        for (Vertex& v : p.verts) v.pos -= c;
    m.bmin = mn - c;
    m.bmax = mx - c;
    // keep a minimum thickness so flat models can still be picked
    for (int a = 0; a < 3; ++a)
        if ((&m.bmax.x)[a] - (&m.bmin.x)[a] < 0.02f) { (&m.bmin.x)[a] -= 0.01f; (&m.bmax.x)[a] += 0.01f; }
    m.ok = true;
}

bool copyFile(const fs::path& from, const fs::path& to, std::string& err) {
    std::error_code ec;
    fs::create_directories(to.parent_path(), ec);
    if (fs::exists(to, ec) && fs::equivalent(from, to, ec)) return true;  // already in place
    fs::copy_file(from, to, fs::copy_options::overwrite_existing, ec);
    if (ec) { err = "Cannot copy " + ustr(from) + ": " + ec.message(); return false; }
    return true;
}

// a relative path that stays inside its folder (no "..", not absolute)
bool safeRelative(const std::string& p) {
    fs::path r = upath(p).lexically_normal();
    if (r.is_absolute() || r.has_root_name()) return false;
    for (const auto& part : r) if (part == "..") return false;
    return true;
}

bool importModel(const fs::path& src, std::string& outPath, std::string& err) {
    fs::path dstDir = fs::path("assets") / "models" / src.stem();
    if (!copyFile(src, dstDir / src.filename(), err)) return false;

    // copy the .mtl files and every texture they reference
    std::ifstream f(src);
    std::string line;
    while (std::getline(f, line)) {
        if (line.compare(0, 7, "mtllib ") != 0) continue;
        std::string mtlName = trim(line.substr(7));
        fs::path mtlSrc = src.parent_path() / upath(mtlName);
        std::ifstream mf(mtlSrc);
        if (!mf) continue;  // missing .mtl: the model still works, just without materials
        std::ostringstream out;
        std::string ml;
        while (std::getline(mf, ml)) {
            std::string t = trim(ml);
            std::string key = t.substr(0, t.find_first_of(" \t"));
            if (key.compare(0, 4, "map_") == 0 || key == "bump" || key == "disp" || key == "decal" || key == "refl") {
                std::string rest = trim(t.substr(key.size()));
                std::string tex = mtlMapPath(rest);
                if (!tex.empty()) {
                    fs::path texSrc = upath(tex).is_absolute() ? upath(tex) : mtlSrc.parent_path() / upath(tex);
                    std::string rel = safeRelative(tex) ? tex : ustr(upath(tex).filename());
                    std::string e2;
                    if (fs::exists(texSrc)) copyFile(texSrc, dstDir / upath(rel), e2);
                    if (rel != tex) ml = key + " " + rel;  // rewrite paths that pointed outside the model folder
                }
            }
            out << ml << "\n";
        }
        fs::path mtlDst = dstDir / (safeRelative(mtlName) ? upath(mtlName) : upath(mtlName).filename());
        std::error_code ec;
        fs::create_directories(mtlDst.parent_path(), ec);
        std::ofstream o(mtlDst, std::ios::binary);
        o << out.str();
    }
    outPath = ustr(dstDir / src.filename());
    g_models.erase(outPath);  // reload if it was imported before
    return true;
}

} // namespace

namespace assets {

bool isModelFile(const std::string& path) { return extOf(path) == ".obj"; }

std::string fileName(const std::string& path) { return ustr(upath(path).filename()); }

ModelAsset* model(const std::string& path) {
    auto it = g_models.find(path);
    if (it != g_models.end()) return it->second.get();
    auto m = std::make_unique<ModelAsset>();
    loadObj(path, *m);
    if (!m->ok) std::fprintf(stderr, "Model error: %s\n", m->error.c_str());
    ModelAsset* raw = m.get();
    g_models[path] = std::move(m);
    return raw;
}

void upload(ModelAsset& m) {
    for (ModelPart& p : m.parts)
        if (!p.gpu.vao) p.gpu = meshUpload(p.verts, p.idx);
}

void releaseGpu() {
    for (auto& kv : g_models)
        for (ModelPart& p : kv.second->parts) meshFree(p.gpu);
}

bool importFile(const std::string& source, std::string& outPath, std::string& error) {
    fs::path src = upath(source);
    std::error_code ec;
    if (!fs::is_regular_file(src, ec)) { error = "File not found: " + source; return false; }
    if (isModelFile(source)) return importModel(src, outPath, error);
    if (isImageFile(source)) {
        fs::path dst = fs::path("assets") / "textures" / src.filename();
        if (!copyFile(src, dst, error)) return false;
        outPath = ustr(dst);
        return true;
    }
    if (audio::isSoundFile(source)) {
        fs::path dst = fs::path("assets") / "sounds" / src.filename();
        if (!copyFile(src, dst, error)) return false;
        outPath = ustr(dst);
        audio::forget(outPath);  // reload if it was imported before
        return true;
    }
    error = "Unsupported file type: " + fileName(source) + " (use .obj, .png, .jpg, .bmp, .tga, .wav, .ogg or .mp3)";
    return false;
}

std::vector<std::string> listSounds() {
    std::vector<std::string> out;
    std::error_code ec;
    if (!fs::is_directory("assets", ec)) return out;
    for (auto it = fs::recursive_directory_iterator("assets", ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        if (it->is_regular_file(ec) && audio::isSoundFile(ustr(it->path()))) out.push_back(ustr(it->path()));
    }
    std::sort(out.begin(), out.end());
    return out;
}

std::vector<std::string> listTextures() {
    std::vector<std::string> out;
    std::error_code ec;
    if (!fs::is_directory("assets", ec)) return out;
    for (auto it = fs::recursive_directory_iterator("assets", ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        if (it->is_regular_file(ec) && isImageFile(ustr(it->path()))) out.push_back(ustr(it->path()));
    }
    std::sort(out.begin(), out.end());
    return out;
}

} // namespace assets

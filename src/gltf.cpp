#include "gltf.h"
#include "anim.h"
#include "json.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <sstream>

namespace fs = std::filesystem;

namespace gltf {

static std::string lower(std::string s) {
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

bool isGltfFile(const std::string& path) {
    std::string e = lower(fs::u8path(path).extension().u8string());
    return e == ".glb" || e == ".gltf";
}

namespace {

struct TRS {
    vec3 t;
    quat r;
    vec3 s{1, 1, 1};
};

struct Node {
    std::string name;
    int mesh = -1, skin = -1;
    std::vector<int> children;
    int parent = -1;
    bool hasMatrix = false;
    mat4 matrix = mat4::identity();
    TRS rest;
};

mat4 matOf(const TRS& x) {
    quat q = anim::normalized(x.r);
    float X = q.x, Y = q.y, Z = q.z, W = q.w;
    mat4 m = mat4::identity();
    m.m[0] = (1 - 2 * (Y * Y + Z * Z)) * x.s.x; m.m[1] = 2 * (X * Y + Z * W) * x.s.x;       m.m[2] = 2 * (X * Z - Y * W) * x.s.x;
    m.m[4] = 2 * (X * Y - Z * W) * x.s.y;       m.m[5] = (1 - 2 * (X * X + Z * Z)) * x.s.y; m.m[6] = 2 * (Y * Z + X * W) * x.s.y;
    m.m[8] = 2 * (X * Z + Y * W) * x.s.z;       m.m[9] = 2 * (Y * Z - X * W) * x.s.z;       m.m[10] = (1 - 2 * (X * X + Y * Y)) * x.s.z;
    m.m[12] = x.t.x; m.m[13] = x.t.y; m.m[14] = x.t.z;
    return m;
}

void decompose(const mat4& m, vec3& t, quat& r, vec3& s) {
    t = {m.m[12], m.m[13], m.m[14]};
    s = {length(vec3{m.m[0], m.m[1], m.m[2]}), length(vec3{m.m[4], m.m[5], m.m[6]}), length(vec3{m.m[8], m.m[9], m.m[10]})};
    r = anim::fromMatrix(m);
}

std::string base64(const std::string& in) {
    std::string out;
    int val = 0, bits = -8;
    for (unsigned char c : in) {
        int d;
        if (c >= 'A' && c <= 'Z') d = c - 'A';
        else if (c >= 'a' && c <= 'z') d = c - 'a' + 26;
        else if (c >= '0' && c <= '9') d = c - '0' + 52;
        else if (c == '+' || c == '-') d = 62;
        else if (c == '/' || c == '_') d = 63;
        else continue;
        val = (val << 6) | d;
        bits += 6;
        if (bits >= 0) { out.push_back((char)((val >> bits) & 0xFF)); bits -= 8; }
    }
    return out;
}

bool readAll(const fs::path& p, std::string& out) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return false;
    std::stringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    return true;
}

struct Doc {
    json::Value j;
    std::vector<std::string> buffers;
    fs::path dir;
    std::string error;

    const json::Value& arr(const char* k) const { return j.get(k); }
    const json::Value& item(const char* k, int i) const {
        static const json::Value none;
        const json::Value& a = j.get(k);
        return a.isArray() && i >= 0 && i < (int)a.arr.size() ? a.arr[(size_t)i] : none;
    }

    // raw bytes of a bufferView
    bool view(int idx, const char*& data, size_t& len, size_t& stride) const {
        const json::Value& bv = item("bufferViews", idx);
        int b = (int)bv.get("buffer").num(-1);
        if (b < 0 || b >= (int)buffers.size()) return false;
        size_t off = (size_t)bv.get("byteOffset").num(0);
        len = (size_t)bv.get("byteLength").num(0);
        stride = (size_t)bv.get("byteStride").num(0);
        if (off + len > buffers[(size_t)b].size()) return false;
        data = buffers[(size_t)b].data() + off;
        return true;
    }

    // an accessor as floats (count * comps)
    std::vector<float> floats(int idx, int& comps) const {
        std::vector<float> out;
        const json::Value& a = item("accessors", idx);
        std::string type = a.get("type").str();
        comps = type == "SCALAR" ? 1 : type == "VEC2" ? 2 : type == "VEC3" ? 3 : type == "VEC4" ? 4 : type == "MAT4" ? 16 : 1;
        int ct = (int)a.get("componentType").num(5126);
        size_t count = (size_t)a.get("count").num(0);
        bool norm = a.get("normalized").boolean(false);
        int csize = (ct == 5120 || ct == 5121) ? 1 : (ct == 5122 || ct == 5123) ? 2 : 4;
        out.assign(count * (size_t)comps, 0.0f);
        if (a.get("bufferView").isNull()) return out;   // all zeros (sparse only)
        const char* data;
        size_t len, stride;
        if (!view((int)a.get("bufferView").num(), data, len, stride)) return {};
        size_t off = (size_t)a.get("byteOffset").num(0);
        size_t elem = (size_t)csize * (size_t)comps;
        if (stride == 0) stride = elem;
        if (count && off + (count - 1) * stride + elem > len) return {};
        for (size_t i = 0; i < count; ++i)
            for (int c = 0; c < comps; ++c) {
                const char* p = data + off + i * stride + (size_t)c * (size_t)csize;
                float v = 0;
                switch (ct) {
                    case 5126: std::memcpy(&v, p, 4); break;
                    case 5121: { unsigned char x; std::memcpy(&x, p, 1); v = norm ? x / 255.0f : x; break; }
                    case 5120: { signed char x; std::memcpy(&x, p, 1); v = norm ? std::max(x / 127.0f, -1.0f) : x; break; }
                    case 5123: { unsigned short x; std::memcpy(&x, p, 2); v = norm ? x / 65535.0f : x; break; }
                    case 5122: { short x; std::memcpy(&x, p, 2); v = norm ? std::max(x / 32767.0f, -1.0f) : x; break; }
                    case 5125: { unsigned x; std::memcpy(&x, p, 4); v = (float)x; break; }
                }
                out[i * (size_t)comps + (size_t)c] = v;
            }
        return out;
    }

    // bytes of a URI or bufferView (images)
    bool bytesOf(const json::Value& img, std::string& out) const {
        if (!img.get("bufferView").isNull()) {
            const char* d;
            size_t len, stride;
            if (!view((int)img.get("bufferView").num(), d, len, stride)) return false;
            out.assign(d, len);
            return true;
        }
        std::string uri = img.get("uri").str();
        if (uri.compare(0, 5, "data:") == 0) {
            size_t c = uri.find(',');
            if (c == std::string::npos) return false;
            out = base64(uri.substr(c + 1));
            return true;
        }
        return !uri.empty() && readAll(dir / fs::u8path(uri), out);
    }
};

bool load(const std::string& file, Doc& d) {
    std::string raw;
    fs::path p = fs::u8path(file);
    d.dir = p.parent_path();
    if (!readAll(p, raw)) { d.error = "Cannot open " + file; return false; }
    std::string jsonText, bin;
    bool glb = raw.size() >= 12 && raw.compare(0, 4, "glTF") == 0;
    if (glb) {
        size_t pos = 12;
        while (pos + 8 <= raw.size()) {
            unsigned len, type;
            std::memcpy(&len, raw.data() + pos, 4);
            std::memcpy(&type, raw.data() + pos + 4, 4);
            if (pos + 8 + len > raw.size()) break;
            if (type == 0x4E4F534A) jsonText = raw.substr(pos + 8, len);        // JSON
            else if (type == 0x004E4942) bin = raw.substr(pos + 8, len);        // BIN
            pos += 8 + len;
        }
    } else jsonText = raw;
    std::string err;
    if (!json::tryParse(jsonText, d.j, &err)) { d.error = "Not a valid glTF file (" + err + ")"; return false; }
    const json::Value& bufs = d.j.get("buffers");
    for (size_t i = 0; i < bufs.arr.size(); ++i) {
        std::string uri = bufs.arr[i].get("uri").str(), data;
        if (uri.empty()) data = bin;    // the .glb's own binary chunk
        else if (uri.compare(0, 5, "data:") == 0) { size_t c = uri.find(','); if (c != std::string::npos) data = base64(uri.substr(c + 1)); }
        else if (!readAll(d.dir / fs::u8path(uri), data)) { d.error = "Missing file next to the model: " + uri; return false; }
        d.buffers.push_back(data);
    }
    return true;
}

std::string safeName(std::string s) {
    for (char& c : s)
        if (!(std::isalnum((unsigned char)c) || c == '_' || c == '-')) c = '_';
    return s.empty() ? "model" : s;
}

void worlds(const std::vector<Node>& nodes, const std::vector<TRS>& local, std::vector<mat4>& out) {
    out.assign(nodes.size(), mat4::identity());
    std::vector<int> done(nodes.size(), 0);
    // nodes in parent-first order
    std::function<void(int)> visit = [&](int i) {
        if (done[(size_t)i]) return;
        done[(size_t)i] = 1;
        const Node& n = nodes[(size_t)i];
        mat4 l = matOf(local[(size_t)i]);
        if (n.parent >= 0) { visit(n.parent); out[(size_t)i] = out[(size_t)n.parent] * l; }
        else out[(size_t)i] = l;
    };
    for (size_t i = 0; i < nodes.size(); ++i) visit((int)i);
}

}  // namespace

bool importInto(const std::string& file, Scene& scene, int parent, const vec3& offset, Result& res, std::string& error) {
    Doc d;
    if (!load(file, d)) { error = d.error; return false; }
    std::string stem = fs::u8path(file).stem().u8string();

    // nodes
    std::vector<Node> nodes;
    const json::Value& jn = d.arr("nodes");
    for (const json::Value& n : jn.arr) {
        Node x;
        x.name = n.get("name").str();
        x.mesh = (int)n.get("mesh").num(-1);
        x.skin = (int)n.get("skin").num(-1);
        for (const json::Value& c : n.get("children").arr) x.children.push_back((int)c.num());
        const json::Value& m = n.get("matrix");
        if (m.isArray() && m.arr.size() == 16) {
            mat4 mm;
            for (int i = 0; i < 16; ++i) mm.m[i] = (float)m.arr[(size_t)i].num();
            decompose(mm, x.rest.t, x.rest.r, x.rest.s);
        } else {
            const json::Value& t = n.get("translation");
            const json::Value& r = n.get("rotation");
            const json::Value& s = n.get("scale");
            if (t.arr.size() == 3) x.rest.t = {(float)t.arr[0].num(), (float)t.arr[1].num(), (float)t.arr[2].num()};
            if (r.arr.size() == 4) x.rest.r = {(float)r.arr[0].num(), (float)r.arr[1].num(), (float)r.arr[2].num(), (float)r.arr[3].num(1)};
            if (s.arr.size() == 3) x.rest.s = {(float)s.arr[0].num(1), (float)s.arr[1].num(1), (float)s.arr[2].num(1)};
        }
        nodes.push_back(x);
    }
    for (size_t i = 0; i < nodes.size(); ++i)
        for (int c : nodes[i].children)
            if (c >= 0 && c < (int)nodes.size() && c != (int)i) nodes[(size_t)c].parent = (int)i;
    // only the nodes of the shown scene
    std::vector<char> inScene(nodes.size(), 1);
    const json::Value& scenes = d.arr("scenes");
    if (scenes.isArray() && !scenes.arr.empty()) {
        std::fill(inScene.begin(), inScene.end(), 0);
        int si = (int)d.j.get("scene").num(0);
        const json::Value& sc = d.item("scenes", si);
        std::function<void(int)> mark = [&](int i) {
            if (i < 0 || i >= (int)nodes.size() || inScene[(size_t)i]) return;
            inScene[(size_t)i] = 1;
            for (int c : nodes[(size_t)i].children) mark(c);
        };
        for (const json::Value& r : sc.get("nodes").arr) mark((int)r.num());
    }
    std::vector<TRS> rest;
    for (const Node& n : nodes) rest.push_back(n.rest);
    std::vector<mat4> restWorld;
    worlds(nodes, rest, restWorld);

    // meshes -> .obj files
    fs::path dir = fs::path("assets") / "models" / fs::u8path(safeName(stem));
    std::error_code ec;
    fs::create_directories(dir, ec);
    std::map<int, std::string> meshFile;
    std::map<int, int> meshTris;
    std::map<int, std::string> imageFile;
    bool skinned = false;
    auto imagePath = [&](int texIndex) -> std::string {
        const json::Value& tex = d.item("textures", texIndex);
        int src = (int)tex.get("source").num(-1);
        if (src < 0) return "";
        auto it = imageFile.find(src);
        if (it != imageFile.end()) return it->second;
        const json::Value& img = d.item("images", src);
        std::string bytes;
        std::string name;
        if (d.bytesOf(img, bytes) && bytes.size() > 4) {
            std::string ext = bytes.compare(0, 4, "\x89PNG") == 0 ? ".png" : ".jpg";
            name = "texture" + std::to_string(src) + ext;
            std::ofstream o(dir / name, std::ios::binary);
            o.write(bytes.data(), (std::streamsize)bytes.size());
        }
        imageFile[src] = name;
        return name;
    };
    for (size_t ni = 0; ni < nodes.size(); ++ni) {
        int mi = nodes[ni].mesh;
        if (mi < 0 || !inScene[ni] || meshFile.count(mi)) continue;
        if (nodes[ni].skin >= 0) skinned = true;
        const json::Value& mesh = d.item("meshes", mi);
        std::string base = "mesh" + std::to_string(mi);
        std::ostringstream obj, mtl;
        obj << "# exported from " << stem << " by SLC Engine\n# slc-keep-origin\nmtllib " << base << ".mtl\n";
        size_t vbase = 1;
        int tris = 0, pi = 0;
        for (const json::Value& prim : mesh.get("primitives").arr) {
            int mode = (int)prim.get("mode").num(4);
            const json::Value& at = prim.get("attributes");
            if (mode != 4 || at.get("POSITION").isNull()) { ++pi; continue; }
            int pc = 0, nc = 0, tc = 0;
            std::vector<float> P = d.floats((int)at.get("POSITION").num(), pc);
            std::vector<float> N = at.get("NORMAL").isNull() ? std::vector<float>() : d.floats((int)at.get("NORMAL").num(), nc);
            std::vector<float> T = at.get("TEXCOORD_0").isNull() ? std::vector<float>() : d.floats((int)at.get("TEXCOORD_0").num(), tc);
            if (pc != 3 || P.empty()) { ++pi; continue; }
            size_t nv = P.size() / 3;
            bool hasN = nc == 3 && N.size() == nv * 3, hasT = tc == 2 && T.size() == nv * 2;
            std::vector<unsigned> idx;
            if (!prim.get("indices").isNull()) {
                int ic = 0;
                for (float f : d.floats((int)prim.get("indices").num(), ic)) idx.push_back(std::min((unsigned)f, (unsigned)(nv - 1)));
            } else for (size_t i = 0; i < nv; ++i) idx.push_back((unsigned)i);
            // every vertex gets a uv and a normal, so one index works for v, vt and vn
            if (!hasT) T.assign(nv * 2, 0.0f);
            if (!hasN) {   // smooth normals from the triangles
                N.assign(nv * 3, 0.0f);
                for (size_t i = 0; i + 2 < idx.size(); i += 3) {
                    unsigned a = idx[i], b = idx[i + 1], c = idx[i + 2];
                    vec3 pa{P[a * 3], P[a * 3 + 1], P[a * 3 + 2]}, pb{P[b * 3], P[b * 3 + 1], P[b * 3 + 2]}, pc{P[c * 3], P[c * 3 + 1], P[c * 3 + 2]};
                    vec3 fn = cross(pb - pa, pc - pa);
                    for (unsigned v : {a, b, c}) { N[v * 3] += fn.x; N[v * 3 + 1] += fn.y; N[v * 3 + 2] += fn.z; }
                }
                for (size_t i = 0; i < nv; ++i) {
                    vec3 n = normalize(vec3{N[i * 3], N[i * 3 + 1], N[i * 3 + 2]});
                    if (length(n) < 0.5f) n = {0, 1, 0};
                    N[i * 3] = n.x; N[i * 3 + 1] = n.y; N[i * 3 + 2] = n.z;
                }
            }
            // material
            std::string mat = "m" + std::to_string(pi);
            vec3 col{1, 1, 1};
            std::string tex;
            int matIdx = (int)prim.get("material").num(-1);
            if (matIdx >= 0) {
                const json::Value& pbr = d.item("materials", matIdx).get("pbrMetallicRoughness");
                const json::Value& f = pbr.get("baseColorFactor");
                if (f.arr.size() >= 3) col = {(float)f.arr[0].num(1), (float)f.arr[1].num(1), (float)f.arr[2].num(1)};
                if (!pbr.get("baseColorTexture").isNull()) tex = imagePath((int)pbr.get("baseColorTexture").get("index").num(-1));
            }
            mtl << "newmtl " << mat << "\nKd " << col.x << " " << col.y << " " << col.z << "\n";
            if (!tex.empty()) mtl << "map_Kd " << tex << "\n";
            obj << "usemtl " << mat << "\n";
            for (size_t i = 0; i < nv; ++i) obj << "v " << P[i * 3] << " " << P[i * 3 + 1] << " " << P[i * 3 + 2] << "\n";
            for (size_t i = 0; i < nv; ++i) obj << "vt " << T[i * 2] << " " << 1.0f - T[i * 2 + 1] << "\n";
            for (size_t i = 0; i < nv; ++i) obj << "vn " << N[i * 3] << " " << N[i * 3 + 1] << " " << N[i * 3 + 2] << "\n";
            for (size_t i = 0; i + 2 < idx.size(); i += 3) {
                obj << "f";
                for (int k = 0; k < 3; ++k) {
                    size_t n = vbase + idx[i + (size_t)k];
                    obj << " " << n << "/" << n << "/" << n;
                }
                obj << "\n";
                ++tris;
            }
            vbase += nv;
            ++pi;
        }
        if (tris == 0) { meshFile[mi] = ""; continue; }
        std::ofstream(dir / (base + ".obj"), std::ios::binary) << obj.str();
        std::ofstream(dir / (base + ".mtl"), std::ios::binary) << mtl.str();
        meshFile[mi] = (dir / (base + ".obj")).generic_u8string();
        meshTris[mi] = tris;
    }

    // the Model and its MeshParts
    Entity& model = scene.add(Kind::Model, Shape::Cube, parent);
    bool taken = false;
    for (const Entity& o : scene.entities) if (o.id != model.id && o.name == stem) taken = true;
    model.name = taken ? scene.uniqueName(stem) : stem;
    int modelId = model.id;
    std::map<int, int> entityOf;   // node -> entity id
    std::map<std::string, int> used;
    for (size_t ni = 0; ni < nodes.size(); ++ni) {
        int mi = nodes[ni].mesh;
        if (mi < 0 || !inScene[ni] || meshFile[mi].empty()) continue;
        std::string name = nodes[ni].name.empty() ? d.item("meshes", mi).get("name").str() : nodes[ni].name;
        if (name.empty()) name = "Part";
        if (used[name]++) name += " " + std::to_string(used[name]);
        Entity& e = scene.add(Kind::MeshPart, Shape::Cube, modelId);
        e.mesh = meshFile[mi];
        e.name = name;
        vec3 t, s;
        quat r;
        decompose(restWorld[ni], t, r, s);
        e.pos = t + offset;
        e.rot = anim::toEuler(r);
        e.scale = s;
        e.color = {1, 1, 1};
        entityOf[(int)ni] = e.id;
        ++res.meshes;
        res.triangles += meshTris[mi];
    }

    // animations: bake object movement, 30 keys per second
    const json::Value& anims = d.arr("animations");
    int animIndex = 0;
    for (const json::Value& a : anims.arr) {
        struct Ch { int node; std::string path; std::vector<float> in, out; int comps; std::string interp; };
        std::vector<Ch> chans;
        float end = 0;
        for (const json::Value& c : a.get("channels").arr) {
            const json::Value& tg = c.get("target");
            Ch ch;
            ch.node = (int)tg.get("node").num(-1);
            ch.path = tg.get("path").str();
            if (ch.node < 0 || ch.node >= (int)nodes.size() || (ch.path != "translation" && ch.path != "rotation" && ch.path != "scale")) continue;
            const json::Value& sm = a.get("samplers").arr.size() > (size_t)c.get("sampler").num(-1) && c.get("sampler").num(-1) >= 0
                                        ? a.get("samplers").arr[(size_t)c.get("sampler").num()] : json::Value();
            int ic = 0;
            ch.in = d.floats((int)sm.get("input").num(-1), ic);
            ch.out = d.floats((int)sm.get("output").num(-1), ch.comps);
            ch.interp = sm.get("interpolation").str("LINEAR");
            if (ch.in.empty() || ch.out.empty()) continue;
            end = std::max(end, ch.in.back());
            chans.push_back(ch);
        }
        if (chans.empty()) continue;
        Entity& ae = scene.add(Kind::Animation, Shape::Cube, modelId);
        std::string an = a.get("name").str();
        ae.name = an.empty() ? "Animation" : an;
        ae.length = std::max(0.05f, end);
        ae.looped = true;
        ae.autoplay = animIndex == 0;   // the first one plays by itself in a test
        int aid = ae.id;
        int frames = std::max(1, (int)std::ceil(end * 30.0f));
        std::map<int, AnimTrack> tracks;   // node -> track
        for (int f = 0; f <= frames; ++f) {
            float t = std::min(end, f / 30.0f);
            std::vector<TRS> local = rest;
            for (const Ch& ch : chans) {
                // sample the channel
                size_t n = ch.in.size();
                size_t i1 = 0;
                while (i1 < n && ch.in[i1] < t) ++i1;
                size_t i0 = i1 == 0 ? 0 : i1 - 1;
                if (i1 >= n) i1 = n - 1;
                float u = (i1 != i0 && ch.in[i1] > ch.in[i0]) ? (t - ch.in[i0]) / (ch.in[i1] - ch.in[i0]) : 0.0f;
                if (i1 == i0 && i1 < n && ch.in[i1] <= t) u = 0;
                if (t <= ch.in[0]) { i0 = i1 = 0; u = 0; }
                if (ch.interp == "STEP") u = 0;
                bool cubic = ch.interp == "CUBICSPLINE";
                int k = ch.comps;
                auto val = [&](size_t i, int c) { return ch.out[(cubic ? i * 3 + 1 : i) * (size_t)k + (size_t)c]; };
                if ((cubic ? (i1 * 3 + 2) : i1) * (size_t)k + (size_t)k > ch.out.size()) continue;
                TRS& L = local[(size_t)ch.node];
                if (ch.path == "rotation" && k == 4) {
                    quat a0{val(i0, 0), val(i0, 1), val(i0, 2), val(i0, 3)}, a1{val(i1, 0), val(i1, 1), val(i1, 2), val(i1, 3)};
                    L.r = anim::slerp(anim::normalized(a0), anim::normalized(a1), u);
                } else if (k == 3) {
                    vec3 a0{val(i0, 0), val(i0, 1), val(i0, 2)}, a1{val(i1, 0), val(i1, 1), val(i1, 2)};
                    vec3 v = a0 + (a1 - a0) * u;
                    if (ch.path == "translation") L.t = v; else L.s = v;
                }
            }
            std::vector<mat4> w;
            worlds(nodes, local, w);
            for (auto& [node, id] : entityOf) {
                vec3 t0, s0, t1, s1;
                quat r0, r1;
                decompose(restWorld[(size_t)node], t0, r0, s0);
                decompose(w[(size_t)node], t1, r1, s1);
                AnimKey key;
                key.t = t;
                key.ease = 0;
                key.dpos = t1 - t0;
                quat dq = anim::normalized(anim::mul(r1, anim::inverse(r0)));
                key.q[0] = dq.x; key.q[1] = dq.y; key.q[2] = dq.z; key.q[3] = dq.w;
                auto ratio = [](float a, float b) { return std::fabs(b) > 1e-6f ? a / b : 1.0f; };
                key.dscale = {ratio(s1.x, s0.x), ratio(s1.y, s0.y), ratio(s1.z, s0.z)};
                AnimTrack& tr = tracks[node];
                tr.target = scene.find(id)->name;
                tr.keys.push_back(key);
            }
        }
        // drop tracks that never move, and keys in the middle of a still stretch
        auto same = [](const AnimKey& a, const AnimKey& b) {
            float dq = std::fabs(a.q[0] * b.q[0] + a.q[1] * b.q[1] + a.q[2] * b.q[2] + a.q[3] * b.q[3]);
            return length(a.dpos - b.dpos) < 1e-4f && length(a.dscale - b.dscale) < 1e-4f && dq > 0.999999f;
        };
        Entity* ap = scene.find(aid);
        for (auto& [node, tr] : tracks) {
            AnimKey still;
            bool moves = false;
            for (const AnimKey& k : tr.keys) if (!same(k, still)) moves = true;
            if (!moves) continue;
            // keep only the keys that can't be worked out from their neighbours (a steady turn needs just two)
            auto between = [](const AnimKey& a0, const AnimKey& b0, float t) {
                AnimKey k;
                float u = b0.t > a0.t ? (t - a0.t) / (b0.t - a0.t) : 0;
                k.dpos = a0.dpos + (b0.dpos - a0.dpos) * u;
                k.dscale = a0.dscale + (b0.dscale - a0.dscale) * u;
                quat q = anim::slerp({a0.q[0], a0.q[1], a0.q[2], a0.q[3]}, {b0.q[0], b0.q[1], b0.q[2], b0.q[3]}, u);
                k.q[0] = q.x; k.q[1] = q.y; k.q[2] = q.z; k.q[3] = q.w;
                return k;
            };
            auto close = [](const AnimKey& a0, const AnimKey& b0) {
                float dq = std::fabs(a0.q[0] * b0.q[0] + a0.q[1] * b0.q[1] + a0.q[2] * b0.q[2] + a0.q[3] * b0.q[3]);
                return length(a0.dpos - b0.dpos) < 0.002f && length(a0.dscale - b0.dscale) < 0.002f && dq > 0.99999f;
            };
            std::vector<AnimKey> keep{tr.keys.front()};
            size_t last = 0;
            for (size_t i = 1; i + 1 < tr.keys.size(); ++i) {
                // can everything from `last` to i+1 be drawn as one straight move?
                bool ok = true;
                for (size_t j = last + 1; j <= i && ok; ++j)
                    ok = close(between(tr.keys[last], tr.keys[i + 1], tr.keys[j].t), tr.keys[j]);
                if (!ok) { keep.push_back(tr.keys[i]); last = i; }
            }
            if (tr.keys.size() > 1) keep.push_back(tr.keys.back());
            tr.keys = keep;
            ap->tracks.push_back(tr);
        }
        if (ap->tracks.empty()) { scene.removeTree(aid); continue; }
        ++res.animations;
        ++animIndex;
    }
    if (skinned) res.notes.push_back("bone (armature) animations are not supported yet - the mesh is at its rest pose");
    if (!anims.arr.empty() && res.animations == 0 && !skinned) res.notes.push_back("the animations don't move any object with a mesh");
    if (res.meshes == 0) { scene.removeTree(modelId); error = "No meshes found in " + fs::u8path(file).filename().u8string(); return false; }
    res.model = modelId;
    return true;
}

} // namespace gltf

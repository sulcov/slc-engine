#include "anim.h"
#include <algorithm>
#include <cmath>

namespace anim {

static const float RAD2DEG = 57.29577951308232f;
static const float DEG = 1.0f / RAD2DEG;

static quat axisAngle(const vec3& axis, float radians) {
    float s = std::sin(radians * 0.5f);
    return {axis.x * s, axis.y * s, axis.z * s, std::cos(radians * 0.5f)};
}

quat mul(const quat& a, const quat& b) {
    return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
            a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
            a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w,
            a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}

quat inverse(const quat& q) { return {-q.x, -q.y, -q.z, q.w}; }

quat normalized(quat q) {
    float l = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    if (l < 1e-8f) return quat();
    return {q.x / l, q.y / l, q.z / l, q.w / l};
}

// the model matrix turns with rotateY(-y) * rotateX(x) * rotateZ(z)
quat fromEuler(const vec3& r) {
    return normalized(mul(mul(axisAngle({0, 1, 0}, -r.y * DEG), axisAngle({1, 0, 0}, r.x * DEG)), axisAngle({0, 0, 1}, r.z * DEG)));
}

vec3 toEuler(const quat& q0) {
    quat q = normalized(q0);
    float x = q.x, y = q.y, z = q.z, w = q.w;
    float r00 = 1 - 2 * (y * y + z * z), r02 = 2 * (x * z + y * w);
    float r10 = 2 * (x * y + z * w), r11 = 1 - 2 * (x * x + z * z), r12 = 2 * (y * z - x * w);
    float r20 = 2 * (x * z - y * w), r22 = 1 - 2 * (x * x + y * y);
    float sb = std::max(-1.0f, std::min(1.0f, -r12));
    float b = std::asin(sb), a, c;
    if (std::fabs(sb) < 0.9999f) {
        a = std::atan2(r02, r22);
        c = std::atan2(r10, r11);
    } else {
        a = std::atan2(-r20, r00);
        c = 0;
    }
    auto clean = [](float d) { float r = std::round(d * 1000) / 1000; return r == 0 ? 0.0f : r; };   // no -0 or 89.99999
    return {clean(b * RAD2DEG), clean(-a * RAD2DEG), clean(c * RAD2DEG)};
}

quat fromMatrix(const mat4& m) {
    vec3 c0{m.m[0], m.m[1], m.m[2]}, c1{m.m[4], m.m[5], m.m[6]}, c2{m.m[8], m.m[9], m.m[10]};
    c0 = normalize(c0); c1 = normalize(c1); c2 = normalize(c2);
    float r00 = c0.x, r10 = c0.y, r20 = c0.z, r01 = c1.x, r11 = c1.y, r21 = c1.z, r02 = c2.x, r12 = c2.y, r22 = c2.z;
    quat q;
    float tr = r00 + r11 + r22;
    if (tr > 0) {
        float s = std::sqrt(tr + 1) * 2;
        q = {(r21 - r12) / s, (r02 - r20) / s, (r10 - r01) / s, 0.25f * s};
    } else if (r00 > r11 && r00 > r22) {
        float s = std::sqrt(1 + r00 - r11 - r22) * 2;
        q = {0.25f * s, (r01 + r10) / s, (r02 + r20) / s, (r21 - r12) / s};
    } else if (r11 > r22) {
        float s = std::sqrt(1 + r11 - r00 - r22) * 2;
        q = {(r01 + r10) / s, 0.25f * s, (r12 + r21) / s, (r02 - r20) / s};
    } else {
        float s = std::sqrt(1 + r22 - r00 - r11) * 2;
        q = {(r02 + r20) / s, (r12 + r21) / s, 0.25f * s, (r10 - r01) / s};
    }
    return normalized(q);
}

quat slerp(quat a, quat b, float t) {
    float d = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
    if (d < 0) { b = {-b.x, -b.y, -b.z, -b.w}; d = -d; }
    if (d > 0.9995f)
        return normalized({a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t});
    float th = std::acos(d), s = std::sin(th);
    float wa = std::sin((1 - t) * th) / s, wb = std::sin(t * th) / s;
    return {a.x * wa + b.x * wb, a.y * wa + b.y * wb, a.z * wa + b.z * wb, a.w * wa + b.w * wb};
}

// ---------------------------------------------------------------- targets

std::vector<int> movable(const Scene& s, const Entity& a) {
    std::vector<int> out;
    const Entity* root = s.find(a.parent);
    if (!root) return out;
    std::vector<int> all{root->id};
    s.descendants(root->id, all);
    for (int id : all) {
        const Entity* e = s.find(id);
        if (e && e->hasTransform()) out.push_back(id);
    }
    return out;
}

int targetOf(const Scene& s, const Entity& a, const std::string& target) {
    const Entity* root = s.find(a.parent);
    if (!root) return 0;
    if (target.empty()) return root->hasTransform() ? root->id : 0;
    std::vector<int> all;
    s.descendants(root->id, all);
    for (int id : all) {
        const Entity* e = s.find(id);
        if (e && e->name == target && e->hasTransform()) return id;
    }
    return 0;
}

std::string targetName(const Scene& s, const Entity& a, int id) {
    if (id == a.parent) return "";
    const Entity* e = s.find(id);
    return e ? e->name : "?";
}

// ---------------------------------------------------------------- sampling

static AnimKey blend(const AnimKey& a, const AnimKey& b, float u) {
    AnimKey k;
    k.dpos = a.dpos + (b.dpos - a.dpos) * u;
    k.dscale = a.dscale + (b.dscale - a.dscale) * u;
    quat q = slerp({a.q[0], a.q[1], a.q[2], a.q[3]}, {b.q[0], b.q[1], b.q[2], b.q[3]}, u);
    k.q[0] = q.x; k.q[1] = q.y; k.q[2] = q.z; k.q[3] = q.w;
    return k;
}

bool sample(const AnimTrack& tr, float t, vec3& dpos, quat& dq, vec3& ds) {
    if (tr.keys.empty()) return false;
    const AnimKey* k = &tr.keys.front();
    AnimKey mixed;
    if (t >= tr.keys.back().t) k = &tr.keys.back();
    else if (t > tr.keys.front().t) {
        size_t i = 1;
        while (i < tr.keys.size() && tr.keys[i].t <= t) ++i;
        const AnimKey& a = tr.keys[i - 1];
        const AnimKey& b = tr.keys[i];
        float u = b.t > a.t ? (t - a.t) / (b.t - a.t) : 1.0f;
        if (a.ease == 1) u = u * u * (3 - 2 * u);
        else if (a.ease == 2) u = 0;
        mixed = blend(a, b, u);
        k = &mixed;
    }
    dpos = k->dpos;
    dq = normalized({k->q[0], k->q[1], k->q[2], k->q[3]});
    ds = k->dscale;
    return true;
}

// ---------------------------------------------------------------- rest and poses

void captureRest(const Scene& s, const Entity& a, std::vector<AnimRest>& out) {
    out.clear();
    for (int id : movable(s, a)) {
        const Entity* e = s.find(id);
        out.push_back({id, e->pos, e->rot, e->scale});
    }
}

void restore(Scene& s, const std::vector<AnimRest>& rest) {
    for (const AnimRest& r : rest)
        if (Entity* e = s.find(r.id)) { e->pos = r.pos; e->rot = r.rot; e->scale = r.scale; }
}

static const AnimRest* restOf(const std::vector<AnimRest>& rest, int id) {
    for (const AnimRest& r : rest) if (r.id == id) return &r;
    return nullptr;
}

void pose(Scene& s, const Entity& a, const std::vector<AnimRest>& rest, float t) {
    restore(s, rest);
    for (const AnimTrack& tr : a.tracks) {
        int id = targetOf(s, a, tr.target);
        const AnimRest* r = restOf(rest, id);
        Entity* e = s.find(id);
        if (!r || !e) continue;
        vec3 dp, ds;
        quat dq;
        if (!sample(tr, t, dp, dq, ds)) continue;
        e->pos = r->pos + dp;
        e->rot = toEuler(mul(dq, fromEuler(r->rot)));
        e->scale = r->scale * ds;
    }
}

void setKey(Scene& s, Entity& a, const AnimRest& r, float t, int ease) {
    const Entity* e = s.find(r.id);
    if (!e) return;
    AnimKey k;
    k.t = t;
    k.ease = ease;
    k.dpos = e->pos - r.pos;
    quat dq = normalized(mul(fromEuler(e->rot), inverse(fromEuler(r.rot))));
    k.q[0] = dq.x; k.q[1] = dq.y; k.q[2] = dq.z; k.q[3] = dq.w;
    auto ratio = [](float now, float was) { return std::fabs(was) > 1e-5f ? now / was : 1.0f; };
    k.dscale = {ratio(e->scale.x, r.scale.x), ratio(e->scale.y, r.scale.y), ratio(e->scale.z, r.scale.z)};
    std::string name = targetName(s, a, r.id);
    AnimTrack* tr = nullptr;
    for (AnimTrack& x : a.tracks) if (x.target == name) tr = &x;
    if (!tr) {
        a.tracks.push_back(AnimTrack());
        tr = &a.tracks.back();
        tr->target = name;
        // a new track starts from the rest pose, so the object moves from where it was placed
        if (t > 0.001f) { AnimKey k0; k0.ease = ease; tr->keys.push_back(k0); }
    }
    for (AnimKey& x : tr->keys)
        if (std::fabs(x.t - t) < 0.0005f) { k.ease = x.ease; x = k; return; }
    tr->keys.push_back(k);
    std::sort(tr->keys.begin(), tr->keys.end(), [](const AnimKey& p, const AnimKey& q) { return p.t < q.t; });
    if (t > a.length) a.length = t;
}

int removeKeysAt(Entity& a, float t) {
    int n = 0;
    for (AnimTrack& tr : a.tracks) {
        size_t before = tr.keys.size();
        tr.keys.erase(std::remove_if(tr.keys.begin(), tr.keys.end(), [&](const AnimKey& k) { return std::fabs(k.t - t) < 0.0005f; }),
                      tr.keys.end());
        n += (int)(before - tr.keys.size());
    }
    a.tracks.erase(std::remove_if(a.tracks.begin(), a.tracks.end(), [](const AnimTrack& tr) { return tr.keys.empty(); }), a.tracks.end());
    return n;
}

std::vector<float> keyTimes(const Entity& a) {
    std::vector<float> out;
    for (const AnimTrack& tr : a.tracks)
        for (const AnimKey& k : tr.keys) {
            bool have = false;
            for (float x : out) if (std::fabs(x - k.t) < 0.0005f) have = true;
            if (!have) out.push_back(k.t);
        }
    std::sort(out.begin(), out.end());
    return out;
}

// ---------------------------------------------------------------- playing

void play(Scene& s, Entity& a) {
    if (a.animRest.empty()) captureRest(s, a, a.animRest);
    if (!a.animPlaying && a.animTime >= a.length) a.animTime = 0;   // finished: from the start again
    a.animPlaying = true;
}

void stop(Scene& s, Entity& a) {
    a.animPlaying = false;
    a.animTime = 0;
    if (!a.animRest.empty()) pose(s, a, a.animRest, 0);
}

void pause(Entity& a) { a.animPlaying = false; }

void setTime(Scene& s, Entity& a, float t) {
    if (a.animRest.empty()) captureRest(s, a, a.animRest);
    a.animTime = std::max(0.0f, std::min(a.length, t));
    pose(s, a, a.animRest, a.animTime);
}

void startAll(Scene& s) {
    for (Entity& e : s.entities)
        if (e.kind == Kind::Animation && e.live && e.autoplay) play(s, e);
}

void update(Scene& s, float dt, std::vector<int>& finished) {
    for (size_t i = 0; i < s.entities.size(); ++i) {
        Entity& a = s.entities[i];
        if (a.kind != Kind::Animation || !a.animPlaying) continue;
        if (!a.live) { a.animPlaying = false; continue; }
        a.animTime += dt * a.animSpeed;
        bool done = false;
        if (a.length <= 0) a.length = 0.05f;
        if (a.animTime >= a.length) {
            if (a.looped) a.animTime = std::fmod(a.animTime, a.length);
            else { a.animTime = a.length; a.animPlaying = false; done = true; }
        } else if (a.animTime < 0) {   // playing backwards (negative Speed)
            if (a.looped) a.animTime = a.length + std::fmod(a.animTime, a.length);
            else { a.animTime = 0; a.animPlaying = false; done = true; }
        }
        int id = a.id;
        pose(s, a, a.animRest, a.animTime);
        if (done) finished.push_back(id);
    }
}

bool animates(const Scene& s, int objectId) {
    for (const Entity& a : s.entities) {
        if (a.kind != Kind::Animation || a.tracks.empty()) continue;
        for (const AnimTrack& tr : a.tracks)
            if (targetOf(s, a, tr.target) == objectId) return true;
    }
    return false;
}

} // namespace anim

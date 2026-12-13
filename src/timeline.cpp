#include "timeline.h"
#include <algorithm>

void Timeline::clear() {
    frames.clear();
    known.clear();
    clock = 0;
    next = 0;
}

void Timeline::record(const Scene& s, const vec3& playerPos, float yaw, float pitch, size_t outputCount, float dt) {
    clock += dt;
    if (clock < next) return;
    // big scenes are recorded less often, so memory stays reasonable
    float step = s.entities.size() > 1500 ? interval * 3 : s.entities.size() > 600 ? interval * 2 : interval;
    next = clock + step;
    TLFrame f;
    f.time = clock;
    f.playerPos = playerPos;
    f.yaw = yaw;
    f.pitch = pitch;
    f.lighting = s.lighting;
    f.gravity = s.gravity;
    f.outputCount = outputCount;
    f.objs.reserve(s.entities.size());
    for (const Entity& e : s.entities) {
        if (!known.count(e.id)) known[e.id] = e;
        TLObj o;
        o.id = e.id;
        o.parent = e.parent;
        o.pos = e.pos;
        o.rot = e.rot;
        o.scale = e.scale;
        o.color = e.color;
        o.visible = e.visible;
        o.collected = e.collected;
        if (e.isGui()) {
            o.gpos = e.gpos;
            o.gsize = e.gsize;
            o.text = e.text;
        }
        f.objs.push_back(std::move(o));
    }
    frames.push_back(std::move(f));
    while (!frames.empty() && frames.back().time - frames.front().time > maxSeconds) frames.pop_front();
}

int Timeline::frameAt(float time) const {
    if (frames.empty()) return -1;
    auto it = std::upper_bound(frames.begin(), frames.end(), time, [](float t, const TLFrame& f) { return t < f.time; });
    if (it == frames.begin()) return 0;
    return (int)(it - frames.begin()) - 1;
}

void Timeline::rebuild(int i, const Scene& base, Scene& out) const {
    if (i < 0 || i >= (int)frames.size()) { out = base; return; }
    const TLFrame& f = frames[(size_t)i];
    out = base;
    out.entities.clear();
    out.lighting = f.lighting;
    out.gravity = f.gravity;
    int maxId = 0;
    for (const TLObj& o : f.objs) {
        auto it = known.find(o.id);
        if (it == known.end()) continue;
        Entity e = it->second;
        e.parent = o.parent;
        e.pos = o.pos;
        e.rot = o.rot;
        e.scale = o.scale;
        e.color = o.color;
        e.visible = o.visible;
        e.collected = o.collected;
        if (e.isGui()) {
            e.gpos = o.gpos;
            e.gsize = o.gsize;
            e.text = o.text;
        }
        e.vel = {};
        e.voice = 0;
        maxId = std::max(maxId, e.id);
        out.entities.push_back(e);
    }
    out.nextId = std::max(base.nextId, maxId + 1);
    out.invalidateIndex();
    out.refresh();
}

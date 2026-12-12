#include "sounds.h"
#include "audio.h"
#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace sounds {

static std::unordered_map<int, bool> g_paused;   // voice -> paused

void play(Entity& e) {
    stop(e);
    e.voice = audio::play(e.audio, 0, e.pitch, e.looped);  // the volume is set by update()
    if (e.voice) audio::setVolume(e.voice, e.volume);
}

void stop(Entity& e) {
    if (e.voice) audio::stop(e.voice);
    g_paused.erase(e.voice);
    e.voice = 0;
}

void pause(Entity& e) {
    if (!e.voice) return;
    audio::setPaused(e.voice, true);
    g_paused[e.voice] = true;
}

void resume(Entity& e) {
    if (e.voice && audio::isPlaying(e.voice)) {
        audio::setPaused(e.voice, false);
        g_paused.erase(e.voice);
    } else {
        play(e);
    }
}

bool playing(const Entity& e) { return e.voice && audio::isPlaying(e.voice) && !paused(e); }
bool paused(const Entity& e) { return e.voice && g_paused.count(e.voice); }
float position(const Entity& e) { return e.voice ? audio::position(e.voice) : 0; }
void setPosition(Entity& e, float s) { if (e.voice) audio::setPosition(e.voice, s); }

const Entity* emitter(const Scene& s, const Entity& sound) {
    const Entity* p = s.find(sound.parent);
    int guard = 0;
    while (p && guard++ < 1000) {
        if (p->isGeometry() || p->kind == Kind::Light) return p;
        if (!p->isGroup()) return nullptr;
        p = s.find(p->parent);
    }
    return nullptr;
}

void update(Scene& s, const vec3& listener, const vec3& right, std::vector<int>& ended) {
    for (Entity& e : s.entities) {
        if (e.kind != Kind::Sound || !e.voice) continue;
        if (!e.live) { stop(e); continue; }
        if (!audio::isPlaying(e.voice)) {
            g_paused.erase(e.voice);
            e.voice = 0;
            ended.push_back(e.id);
            continue;
        }
        float gain = 1, pan = 0;
        if (const Entity* src = emitter(s, e)) {
            vec3 d = src->pos - listener;
            float dist = length(d);
            float range = std::max(0.5f, e.range);
            float t = std::max(0.0f, 1.0f - dist / range);
            gain = t * t;                                   // fades out towards Range
            if (dist > 0.01f) pan = dot(d * (1.0f / dist), right) * 0.85f;
        }
        audio::setVolume(e.voice, std::max(0.0f, e.volume) * gain);
        audio::setPitch(e.voice, std::max(0.05f, e.pitch));
        audio::setLoop(e.voice, e.looped);
        audio::setPan(e.voice, pan);
    }
}

void stopAll(Scene& s) {
    for (Entity& e : s.entities) e.voice = 0;
    g_paused.clear();
    audio::stopAll();
}

} // namespace sounds

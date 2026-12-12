#include "audio.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <vector>

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-value"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wmisleading-indentation"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
#endif
#if defined(_MSC_VER)
#pragma warning(push, 0)
#endif
#define STB_VORBIS_NO_STDIO
#include "../third_party/stb/stb_vorbis.c"
#define DR_MP3_IMPLEMENTATION
#define DR_MP3_NO_STDIO
#include "../third_party/dr_libs/dr_mp3.h"
#if defined(_MSC_VER)
#pragma warning(pop)
#endif
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
// stb_vorbis leaves short macro names behind
#undef L
#undef C
#undef R

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>
#endif

namespace fs = std::filesystem;

namespace audio {

// ---------------------------------------------------------------- clips (decoded files)

struct Clip {
    std::vector<float> data;   // interleaved stereo
    int rate = RATE;
    size_t frames = 0;
    std::string error;
    bool ok() const { return frames > 0; }
    float seconds() const { return rate > 0 ? (float)frames / rate : 0; }
};

static std::string extOf(const std::string& p) {
    std::string e = fs::u8path(p).extension().u8string();
    for (char& c : e) c = (char)std::tolower((unsigned char)c);
    return e;
}

bool isSoundFile(const std::string& path) {
    std::string e = extOf(path);
    return e == ".wav" || e == ".ogg" || e == ".mp3";
}

static bool readFile(const std::string& path, std::vector<unsigned char>& out) {
    std::ifstream f(fs::u8path(path), std::ios::binary);
    if (!f) return false;
    f.seekg(0, std::ios::end);
    std::streamoff n = f.tellg();
    if (n <= 0) return false;
    f.seekg(0);
    out.resize((size_t)n);
    f.read((char*)out.data(), n);
    return (bool)f;
}

static unsigned rd16(const unsigned char* p) { return p[0] | (p[1] << 8); }
static unsigned rd32(const unsigned char* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((unsigned)p[3] << 24); }

// RIFF WAVE: PCM 8/16/24/32-bit or 32-bit float, mono or stereo (more channels: the first two)
static void decodeWav(const std::vector<unsigned char>& b, Clip& c) {
    if (b.size() < 12 || std::memcmp(b.data(), "RIFF", 4) || std::memcmp(b.data() + 8, "WAVE", 4)) {
        c.error = "not a WAV file";
        return;
    }
    unsigned fmt = 0, ch = 0, bits = 0, rate = 0;
    const unsigned char* data = nullptr;
    size_t dataLen = 0;
    size_t p = 12;
    while (p + 8 <= b.size()) {
        unsigned len = rd32(&b[p + 4]);
        const unsigned char* body = &b[p + 8];
        size_t avail = b.size() - (p + 8);
        if (!std::memcmp(&b[p], "fmt ", 4) && len >= 16 && avail >= 16) {
            fmt = rd16(body);
            ch = rd16(body + 2);
            rate = rd32(body + 4);
            bits = rd16(body + 14);
            if (fmt == 0xFFFE && len >= 26 && avail >= 26) fmt = rd16(body + 24);  // WAVE_FORMAT_EXTENSIBLE
        } else if (!std::memcmp(&b[p], "data", 4)) {
            data = body;
            dataLen = std::min<size_t>(len, avail);
        }
        p += 8 + (size_t)len + (len & 1);
    }
    if (!data || !ch || !rate) { c.error = "the WAV file has no sound data"; return; }
    bool isFloat = fmt == 3;
    if (!(fmt == 1 || isFloat) || !(bits == 8 || bits == 16 || bits == 24 || bits == 32) || (isFloat && bits != 32)) {
        c.error = "unsupported WAV format (use 8/16/24-bit PCM or 32-bit float)";
        return;
    }
    size_t bps = bits / 8, frameBytes = bps * ch;
    c.frames = dataLen / frameBytes;
    c.rate = (int)rate;
    c.data.resize(c.frames * 2);
    auto sample = [&](const unsigned char* s) -> float {
        switch (bits) {
            case 8: return (s[0] - 128) / 128.0f;
            case 16: return (short)rd16(s) / 32768.0f;
            case 24: { int v = (int)(s[0] << 8 | s[1] << 16 | (unsigned)s[2] << 24) >> 8; return v / 8388608.0f; }
            default:
                if (isFloat) { float f; std::memcpy(&f, s, 4); return f; }
                return (int)rd32(s) / 2147483648.0f;
        }
    };
    for (size_t i = 0; i < c.frames; ++i) {
        const unsigned char* f = data + i * frameBytes;
        float l = sample(f), r = ch > 1 ? sample(f + bps) : l;
        c.data[i * 2] = l;
        c.data[i * 2 + 1] = r;
    }
}

static void decodeOgg(const std::vector<unsigned char>& b, Clip& c) {
    int ch = 0, rate = 0;
    short* out = nullptr;
    int frames = stb_vorbis_decode_memory(b.data(), (int)b.size(), &ch, &rate, &out);
    if (frames <= 0 || !out || ch <= 0) {
        if (out) free(out);
        c.error = "can't decode this OGG file (only Ogg Vorbis is supported)";
        return;
    }
    c.frames = (size_t)frames;
    c.rate = rate;
    c.data.resize(c.frames * 2);
    for (size_t i = 0; i < c.frames; ++i) {
        float l = out[i * ch] / 32768.0f, r = ch > 1 ? out[i * ch + 1] / 32768.0f : l;
        c.data[i * 2] = l;
        c.data[i * 2 + 1] = r;
    }
    free(out);
}

static void decodeMp3(const std::vector<unsigned char>& b, Clip& c) {
    drmp3_config cfg{};
    drmp3_uint64 frames = 0;
    drmp3_int16* out = drmp3_open_memory_and_read_pcm_frames_s16(b.data(), b.size(), &cfg, &frames, nullptr);
    if (!out || frames == 0 || cfg.channels == 0) {
        if (out) drmp3_free(out, nullptr);
        c.error = "can't decode this MP3 file";
        return;
    }
    unsigned ch = cfg.channels;
    c.frames = (size_t)frames;
    c.rate = (int)cfg.sampleRate;
    c.data.resize(c.frames * 2);
    for (size_t i = 0; i < c.frames; ++i) {
        float l = out[i * ch] / 32768.0f, r = ch > 1 ? out[i * ch + 1] / 32768.0f : l;
        c.data[i * 2] = l;
        c.data[i * 2 + 1] = r;
    }
    drmp3_free(out, nullptr);
}

static std::mutex g_lock;   // guards everything below
static std::unordered_map<std::string, std::shared_ptr<Clip>> g_clips;

static std::shared_ptr<Clip> clip(const std::string& path) {
    auto it = g_clips.find(path);
    if (it != g_clips.end()) return it->second;
    auto c = std::make_shared<Clip>();
    std::vector<unsigned char> bytes;
    if (path.empty()) c->error = "no sound file chosen";
    else if (!readFile(path, bytes)) c->error = "can't open " + path;
    else if (extOf(path) == ".ogg") decodeOgg(bytes, *c);
    else if (extOf(path) == ".mp3") decodeMp3(bytes, *c);
    else decodeWav(bytes, *c);
    if (!c->ok() && c->error.empty()) c->error = "the file is empty";
    if (!c->ok()) std::fprintf(stderr, "Sound error: %s: %s\n", path.c_str(), c->error.c_str());
    g_clips[path] = c;
    return c;
}

float length(const std::string& path) {
    std::lock_guard<std::mutex> g(g_lock);
    return clip(path)->seconds();
}

std::string loadError(const std::string& path) {
    std::lock_guard<std::mutex> g(g_lock);
    return clip(path)->error;
}

void forget(const std::string& path) {
    std::lock_guard<std::mutex> g(g_lock);
    g_clips.erase(path);
}

// ---------------------------------------------------------------- voices and mixing

struct Voice {
    int id = 0;
    std::shared_ptr<Clip> clip;
    double pos = 0;            // in source frames
    float volume = 1, pitch = 1, pan = 0;
    bool loop = false, paused = false, done = false;
};

static std::vector<Voice> g_voices;
static int g_nextVoice = 1;
static float g_master = 1.0f;
static std::atomic<float> g_peak{0};

static Voice* findVoice(int id) {
    for (Voice& v : g_voices) if (v.id == id) return &v;
    return nullptr;
}

int play(const std::string& path, float volume, float pitch, bool loop) {
    std::lock_guard<std::mutex> g(g_lock);
    auto c = clip(path);
    if (!c->ok()) return 0;
    if (g_voices.size() >= 128) return 0;  // enough is enough
    Voice v;
    v.id = g_nextVoice++;
    v.clip = c;
    v.volume = volume;
    v.pitch = pitch;
    v.loop = loop;
    g_voices.push_back(v);
    return v.id;
}

void stop(int id) {
    std::lock_guard<std::mutex> g(g_lock);
    g_voices.erase(std::remove_if(g_voices.begin(), g_voices.end(), [&](const Voice& v) { return v.id == id; }), g_voices.end());
}

void stopAll() {
    std::lock_guard<std::mutex> g(g_lock);
    g_voices.clear();
}

#define VOICE_SET(name, field, type)                       \
    void name(int id, type x) {                            \
        std::lock_guard<std::mutex> g(g_lock);             \
        if (Voice* v = findVoice(id)) v->field = x;        \
    }
VOICE_SET(setPaused, paused, bool)
VOICE_SET(setVolume, volume, float)
VOICE_SET(setPitch, pitch, float)
VOICE_SET(setLoop, loop, bool)
VOICE_SET(setPan, pan, float)
#undef VOICE_SET

bool isPlaying(int id) {
    std::lock_guard<std::mutex> g(g_lock);
    Voice* v = findVoice(id);
    return v && !v->done;
}

float position(int id) {
    std::lock_guard<std::mutex> g(g_lock);
    Voice* v = findVoice(id);
    return v ? (float)(v->pos / v->clip->rate) : 0;
}

void setPosition(int id, float s) {
    std::lock_guard<std::mutex> g(g_lock);
    if (Voice* v = findVoice(id)) v->pos = std::max(0.0, std::min((double)s * v->clip->rate, (double)v->clip->frames - 1));
}

int voiceCount() {
    std::lock_guard<std::mutex> g(g_lock);
    int n = 0;
    for (const Voice& v : g_voices) if (!v.done) ++n;
    return n;
}

float masterVolume() { std::lock_guard<std::mutex> g(g_lock); return g_master; }
void setMasterVolume(float v) { std::lock_guard<std::mutex> g(g_lock); g_master = std::max(0.0f, v); }
float lastPeak() { return g_peak.load(); }

// called with g_lock held
static void mixLocked(short* out, int frames) {
    std::vector<float> acc((size_t)frames * 2, 0.0f);
    for (Voice& v : g_voices) {
        if (v.done || v.paused) continue;
        const Clip& c = *v.clip;
        double step = (double)c.rate / RATE * std::max(0.05f, v.pitch);
        // equal-power pan
        float a = (std::max(-1.0f, std::min(1.0f, v.pan)) + 1) * 0.25f * 3.14159265f;
        float gl = std::cos(a) * 1.41421356f * v.volume, gr = std::sin(a) * 1.41421356f * v.volume;
        for (int i = 0; i < frames; ++i) {
            if (v.pos >= (double)c.frames) {
                if (v.loop) v.pos = std::fmod(v.pos, (double)c.frames);
                else { v.done = true; break; }
            }
            size_t i0 = (size_t)v.pos;
            size_t i1 = i0 + 1 < c.frames ? i0 + 1 : (v.loop ? 0 : i0);
            float t = (float)(v.pos - (double)i0);
            float l = c.data[i0 * 2] + (c.data[i1 * 2] - c.data[i0 * 2]) * t;
            float r = c.data[i0 * 2 + 1] + (c.data[i1 * 2 + 1] - c.data[i0 * 2 + 1]) * t;
            acc[(size_t)i * 2] += l * gl;
            acc[(size_t)i * 2 + 1] += r * gr;
            v.pos += step;
        }
    }
    float peak = 0;
    for (size_t i = 0; i < acc.size(); ++i) {
        float s = acc[i] * g_master;
        // soft limit so many loud sounds don't crackle
        if (s > 0.8f) s = 0.8f + (1 - 0.8f) * std::tanh((s - 0.8f) / (1 - 0.8f));
        else if (s < -0.8f) s = -0.8f - (1 - 0.8f) * std::tanh((-s - 0.8f) / (1 - 0.8f));
        peak = std::max(peak, std::fabs(s));
        out[i] = (short)std::lrint(std::max(-1.0f, std::min(1.0f, s)) * 32767.0f);
    }
    g_peak = peak;
    // finished voices go away (isPlaying() then answers false)
    g_voices.erase(std::remove_if(g_voices.begin(), g_voices.end(), [](const Voice& v) { return v.done; }), g_voices.end());
}

void mixFrames(short* out, int frames) {
    std::lock_guard<std::mutex> g(g_lock);
    mixLocked(out, frames);
}

// ---------------------------------------------------------------- output

static std::thread g_thread;
static std::atomic<bool> g_run{false};
static bool g_device = false;

bool hasDevice() { return g_device; }

#if defined(_WIN32)
static void outputThread() {
    const int BUFS = 4, FRAMES = 1024;  // ~23 ms each, ~93 ms latency
    WAVEFORMATEX wf = {};
    wf.wFormatTag = WAVE_FORMAT_PCM;
    wf.nChannels = 2;
    wf.nSamplesPerSec = RATE;
    wf.wBitsPerSample = 16;
    wf.nBlockAlign = 4;
    wf.nAvgBytesPerSec = RATE * 4;
    HANDLE ev = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    HWAVEOUT wo = nullptr;
    if (waveOutOpen(&wo, WAVE_MAPPER, &wf, (DWORD_PTR)ev, 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) {
        g_device = false;
        CloseHandle(ev);
        // no sound card: keep sounds moving in time anyway
        std::vector<short> buf(FRAMES * 2);
        while (g_run) {
            mixFrames(buf.data(), FRAMES);
            std::this_thread::sleep_for(std::chrono::milliseconds(FRAMES * 1000 / RATE));
        }
        return;
    }
    std::vector<std::vector<short>> mem(BUFS, std::vector<short>(FRAMES * 2));
    WAVEHDR hdr[BUFS] = {};
    for (int i = 0; i < BUFS; ++i) {
        hdr[i].lpData = (LPSTR)mem[i].data();
        hdr[i].dwBufferLength = FRAMES * 4;
        waveOutPrepareHeader(wo, &hdr[i], sizeof(WAVEHDR));
        mixFrames(mem[i].data(), FRAMES);
        waveOutWrite(wo, &hdr[i], sizeof(WAVEHDR));
    }
    while (g_run) {
        WaitForSingleObject(ev, 50);
        for (int i = 0; i < BUFS; ++i) {
            if (!(hdr[i].dwFlags & WHDR_DONE)) continue;
            mixFrames(mem[i].data(), FRAMES);
            hdr[i].dwFlags &= ~WHDR_DONE;
            waveOutWrite(wo, &hdr[i], sizeof(WAVEHDR));
        }
    }
    waveOutReset(wo);
    for (int i = 0; i < BUFS; ++i) waveOutUnprepareHeader(wo, &hdr[i], sizeof(WAVEHDR));
    waveOutClose(wo);
    CloseHandle(ev);
}
#else
static void outputThread() {
    // silent: sounds still advance in real time
    const int FRAMES = 1024;
    std::vector<short> buf(FRAMES * 2);
    while (g_run) {
        mixFrames(buf.data(), FRAMES);
        std::this_thread::sleep_for(std::chrono::milliseconds(FRAMES * 1000 / RATE));
    }
}
#endif

bool init() {
    if (g_run) return true;
#if defined(_WIN32)
    g_device = waveOutGetNumDevs() > 0;
#else
    g_device = false;
#endif
    g_run = true;
    g_thread = std::thread(outputThread);
    return true;
}

void shutdown() {
    if (!g_run) return;
    g_run = false;
    if (g_thread.joinable()) g_thread.join();
    std::lock_guard<std::mutex> g(g_lock);
    g_voices.clear();
    g_clips.clear();
}

} // namespace audio

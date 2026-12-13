#include "profiler.h"

namespace prof {

static double acc[COUNT], avg[COUNT];
static int frames = 0, draws = 0, drawsAvg = 0;
static std::chrono::steady_clock::time_point since = std::chrono::steady_clock::now();

const char* name(int s) {
    static const char* n[COUNT] = {"Frame", "Physics", "Player", "Scripts", "Scene", "Shadows", "Draw", "Post", "UI", "Other"};
    return s >= 0 && s < COUNT ? n[s] : "";
}

void add(int section, double ms) { if (section >= 0 && section < COUNT) acc[section] += ms; }
void countDraw(int n) { draws += n; }

void endFrame() {
    ++frames;
    auto now = std::chrono::steady_clock::now();
    if (std::chrono::duration<double>(now - since).count() < 0.5) return;
    for (int i = 0; i < COUNT; ++i) { avg[i] = acc[i] / frames; acc[i] = 0; }
    drawsAvg = draws / frames;
    draws = 0;
    frames = 0;
    since = now;
}

double average(int section) { return section >= 0 && section < COUNT ? avg[section] : 0; }
int drawCalls() { return drawsAvg; }

}  // namespace prof

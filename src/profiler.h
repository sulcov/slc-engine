// SLC Engine - a tiny frame profiler: named sections, averaged over the last half second
#pragma once
#include <chrono>

namespace prof {

enum Section { Frame, Physics, Player, Scripts, Collect, Shadows, Draw, Post, Ui, Other, COUNT };
const char* name(int s);

void add(int section, double ms);
void endFrame();                 // call once per frame; publishes averages every half second
double average(int section);     // ms per frame, last published
int    drawCalls();              // last published
void   countDraw(int n = 1);

struct Scope {
    int s;
    std::chrono::steady_clock::time_point t0;
    explicit Scope(int section) : s(section), t0(std::chrono::steady_clock::now()) {}
    ~Scope() { add(s, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count()); }
};

}  // namespace prof

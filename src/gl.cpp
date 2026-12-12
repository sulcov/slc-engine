#include "gl.h"
#include "platform.h"
#include <cstdio>

namespace kgl {
#define KGL_DEFINE(ret, name, args) PFN_##name name = nullptr;
GL_FUNCS(KGL_DEFINE)
#undef KGL_DEFINE

bool load() {
    bool ok = true;
#define KGL_LOAD(ret, name, args) \
    name = (PFN_##name)plat::glProc(#name); \
    if (!name) { std::fprintf(stderr, "Missing OpenGL function: %s\n", #name); ok = false; }
    GL_FUNCS(KGL_LOAD)
#undef KGL_LOAD
    return ok;
}
}

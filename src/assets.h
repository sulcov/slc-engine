// SLC Engine - assets: 3D models (.obj) and textures imported into the project
//
// Imported files are copied into the project's "assets" folder:
//   assets/models/<name>/...   model, its .mtl files and the textures they use
//   assets/textures/...        images
// Scenes refer to assets by these relative paths, so a project folder can be
// moved or zipped as a whole.
#pragma once
#include "kmath.h"
#include "renderer.h"
#include <string>
#include <vector>

struct ModelPart {
    std::vector<Vertex>   verts;
    std::vector<unsigned> idx;
    vec3        color{1, 1, 1};   // Kd from the .mtl
    std::string texture;          // map_Kd from the .mtl (project-relative path), may be empty
    Mesh        gpu;              // uploaded on first draw
};

struct ModelAsset {
    bool ok = false;
    std::string error;
    std::vector<ModelPart> parts;
    vec3 bmin{-0.5f, -0.5f, -0.5f}, bmax{0.5f, 0.5f, 0.5f};  // the model is centered on the origin
    int  triangles = 0;
};

namespace assets {

// Loads (once) and returns a model. Never null; check ->ok.
ModelAsset* model(const std::string& path);
// Uploads the model's meshes to the GPU if needed.
void upload(ModelAsset& m);
// Frees all GPU meshes (call before the OpenGL context goes away).
void releaseGpu();

// Copies an external file into the project's assets folder.
// On success, outPath is the project-relative path to use in the scene.
bool importFile(const std::string& source, std::string& outPath, std::string& error);

bool isModelFile(const std::string& path);
std::vector<std::string> listTextures();   // every image under assets/, sorted
std::vector<std::string> listSounds();     // every .wav / .ogg under assets/, sorted
std::string fileName(const std::string& path);  // "assets/textures/wood.png" -> "wood.png"

} // namespace assets

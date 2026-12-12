// SLC Engine - importing glTF 2.0 (.glb / .gltf), the format Blender exports with animations
//
// Every object with a mesh becomes a MeshPart inside a new Model (its mesh is written to
// assets/models/<file>/ as .obj + .mtl, textures included). Every animation becomes an Animation
// object in the Model, with the object movement baked into keys (30 per second).
// Armature (bone) animations are not supported yet: the mesh comes in at its rest pose.
#pragma once
#include "scene.h"
#include <string>
#include <vector>

namespace gltf {

bool isGltfFile(const std::string& path);

struct Result {
    int model = 0;                 // the new Model
    int meshes = 0, animations = 0, triangles = 0;
    std::vector<std::string> notes;  // things that were skipped
};

// Imports into `scene` under `parent`; `offset` is added to every position.
bool importInto(const std::string& file, Scene& scene, int parent, const vec3& offset, Result& out, std::string& error);

} // namespace gltf

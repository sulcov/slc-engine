# Engine architecture

This page is for people working on the engine itself.

## Overview

SLC Engine is C++17 with OpenGL 3.3 Core. It doesn't use a windowing library, a GL loader, a UI library or a scripting library: those parts are written in the engine, including its own language, SLC. The only third-party code is [stb_image](https://github.com/nothings/stb) (public domain) for decoding PNG, JPG, BMP and TGA images.

```
main.cpp ──► Editor ──► Scene (objects, services, save/load)
                │          └── assets (OBJ loading, importing)
                ├── Player (physics)
                ├── Renderer (shaders, shadows, lights, textures)
                │      └── gl (OpenGL loader)
                └── UI (immediate-mode widgets) ──► Renderer 2D + pixel font
platform_win32.cpp / platform_linux.cpp: window, input, files
```

## Source files

| File | Responsibility |
|---|---|
| `platform.h` | OS abstraction: window, OpenGL context, keyboard and mouse, time, file dialog, dropped files |
| `platform_win32.cpp` | Win32 + WGL, Raw Input for the mouse, `GetOpenFileNameW`, `WM_DROPFILES` |
| `platform_linux.cpp` | X11 + GLX (loaded at runtime). Used for development and the automatic test. |
| `gl.h`, `gl.cpp` | OpenGL loader. Every GL function the engine uses is listed once in the `GL_FUNCS` X-macro. |
| `kmath.h` | `vec3`, `mat4` (column-major), perspective, ortho, look-at, inverse |
| `image.*` | Image loading through stb_image (RGBA, bottom row first) |
| `renderer.*` | Mesh upload and primitive meshes, the main shader (sun, shadows, point lights, fog, textures), shadow pass, sky, lines, 2D rectangles, pixel font, texture cache |
| `assets.*` | OBJ/MTL parser, model cache (CPU and GPU), import into `assets/`, texture listing |
| `scene.*` | `Entity`, `Scene`, services, hierarchy, `Lighting` and presets, `.slc` serialization, collisions and picking |
| `player.*` | First-person physics: axis-separated movement, step-up, ramps |
| `ui.*` | Immediate-mode UI: buttons, drag fields, sliders, text fields, checkboxes, clipping, blocking for menus |
| `script.*` | The SLC language: lexer, parser (syntax tree), tree-walking interpreter, values, built-in functions. Knows nothing about scenes. |
| `scriptapi.*` | `ScriptRuntime`: runs Scripts in play mode and implements `slc::Host`: object properties and methods, events (`Touched`, `game.Update`), timers, the player |
| `codeedit.*` | The built-in code editor: highlighting, selection, clipboard, undo, auto-indent, live syntax check |
| `editor.*` | Editor and play mode: layout, Explorer, Properties, gizmos, selection, undo, context menu, import, HUD |
| `main.cpp` | Entry point, main loop, `--play` and the `--test` automatic test |
| `version.h` | `SLC_VERSION`. Bumping it publishes a release. |

## Scene model

- `Scene::entities` is a flat `std::vector<Entity>`. The tree comes from `Entity::parent`, which holds either a service id (`WORKSPACE = -1`, `LIGHTING = -2`, `GAMESTORAGE = -3`) or another entity's `id`.
- Sibling order is the order in the vector. `setParent` moves an entity to the end.
- `Entity::live` caches "is under Workspace". `Scene::refresh()` recomputes it every frame and after tree changes. Rendering, collisions, lights and behaviors only use live entities.
- Groups (`Model`, `Folder`) have no transform. All transforms are in world space. Moving a group moves its descendants.

## Rendering a frame

1. Build a draw list from live entities. Light cubes are only added in the editor.
2. **Shadow pass**: render casters into a 2048² depth texture from the sun, using an orthographic box (±42 m) centered in front of the camera and snapped to texels.
3. **Main pass**: sky, then the grid (editor), opaque items, then transparent items.
4. Editor overlays: player start arrow, selection boxes, gizmo.
5. 2D UI.

The main fragment shader does: albedo (vertex color × tint × texture), optional checker, hemispheric ambient, sun diffuse × 3×3 PCF shadow, up to 16 point lights with smooth range falloff, flashlight, exponential fog and a light gamma.

Textures use mode 1 (mesh UVs, for MeshParts) or mode 2 (box mapping in object space scaled by the object size, for Parts).

## Editor internals

- **Undo** stores whole-scene text snapshots (`Scene::serialize`). After each frame, if no mouse button or text field is active and the text differs from the last committed state, the old state is pushed. Simple and robust. Scenes are small.
- **Selection** is `std::vector<int>`. The last item is the primary selection. Services can't be mixed with objects.
- **Gizmo targets**: `transformTargets()` returns the live, transformable entities affected (a single object, or every descendant of the selected roots) and the pivot.
- **Panels**: `layout()` computes the Insert, viewport, Explorer and Properties rectangles from sizes in UI units (`leftUnits`, `rightUnits`, `explorerFrac`). `handleSplitters()` runs before the rest of the editor input, so a press on a panel border is consumed by the resize. The sizes are stored in `slc_editor.ini`.
- **UI blocking**: an open context menu registers its rectangle with `UI::setBlock`, so widgets underneath ignore the mouse.

## Scripting internals

- `slc::parse` turns source into a tree of `slc::Node`. Errors are `slc::ScriptError` with a line number.
- `slc::Interp` walks the tree. Each Script gets its own interpreter and globals. Environments are chained maps, and closures keep theirs alive through `shared_ptr`.
- Every statement and loop round counts a step. Past 5 million steps in one run or callback, the script stops with an "endless loop" error, so a bad script can't freeze the engine.
- Objects are referenced by id (`Value::Object`). Every property access goes through `ScriptRuntime::getProp` / `setProp`, so destroyed objects give a clear error instead of a crash.
- `ScriptRuntime::update` runs `game.Update` handlers and due timers each frame. The editor detects new player contacts and calls `touched(id)`.
- Objects created during play have `parent = NO_PARENT (0)` until a script sets their Parent. The whole scene is restored from a copy when play stops.

## Automatic test

`SLCEngine --test <folder>` drives the editor with simulated mouse and keyboard input. It clicks Explorer rows, drags gizmos, uses shortcuts and menus, imports a generated model and texture, saves and reloads, plays, and saves screenshots (`.ppm`) along the way. It prints `[ OK ]` / `[FAIL]` per check and exits with the number of failures. On Linux it runs headless under Xvfb.

## Building

See the [README](../README.md#building-from-source). GitHub Actions builds the Windows exe on every push and publishes a release when `SLC_VERSION` changes.

# Engine architecture

This page is for people working on the engine itself.

## Overview

SLC Engine is C++17 with OpenGL 3.3 Core. It doesn't use a windowing library, a GL loader, a UI library or a scripting library: those parts are written in the engine, including its own language, SLC. The only third-party code is [stb_image](https://github.com/nothings/stb) for decoding PNG, JPG, BMP and TGA images [stb_vorbis](https://github.com/nothings/stb) for OGG sounds, [stb_image_write](https://github.com/nothings/stb) for PNG screenshots and [dr_mp3](https://github.com/mackron/dr_libs) for MP3 sounds (all public domain). The GUI fonts Inter, DejaVu Sans Mono and Anton are built in as small texture atlases (licenses in `third_party/fonts`).

```
main.cpp ──► App ──► Launcher (projects, updates) ──► project, Updater
              └────► Editor ──► Scene (objects, services, save/load)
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
| `platform.h` | OS abstraction: window, OpenGL context, keyboard and mouse, time, file dialog, dropped files, folders (exe, settings, Documents), opening a folder or link, restarting |
| `platform_win32.cpp` | Win32 + WGL, Raw Input for the mouse, `GetOpenFileNameW`, `WM_DROPFILES` |
| `platform_linux.cpp` | X11 + GLX (loaded at runtime). Used for development and the automatic test. |
| `gl.h`, `gl.cpp` | OpenGL loader. Every GL function the engine uses is listed once in the `GL_FUNCS` X-macro. |
| `kmath.h` | `vec3`, `mat4` (column-major), perspective, ortho, look-at, inverse |
| `image.*` | Image loading through stb_image (RGBA, bottom row first) |
| `renderer.*` | Mesh upload and primitive meshes, instanced drawing (one draw call per mesh and texture), the main PBR shader (Cook-Torrance GGX with sky lighting, sun, shadows, point lights, fog, textures, procedural materials, normal maps), shadow pass, sky, lines, 2D rectangles, fonts, texture cache |
| `gamebuild.*` | BUILD: copies the running engine as `<Name>.exe` and the scenes and assets into `<Name>_Data` with `game.json`; on Windows it rewrites the copy's icon (RT_ICON / RT_GROUP_ICON with PNG images) and version details (RT_VERSION) with `UpdateResourceW`; writes the zip (deflate from stb_image_write's zlib). `findGame` lets `main` start a built game. |
| `shadows.cpp` | Shadow pass: 4 sun cascades in a 2 x 2 depth atlas, lamp shadows in a 6 x 4 atlas (6 faces per point light, 1 per spot light, the 4 closest lights). `shadowMesh` only collects casters with bounding spheres; `endShadowPass` draws each one into every cascade and lamp face it can reach. The mesh shader builds the same lamp projections to read them. |
| `postfx.cpp` | HDR targets and the camera picture: `begin3D` draws into an RGBA16F target with a second output for normals and roughness; `endScene` runs SSAO, bounce light (screen-space GI), bloom (5-level down/up chain), screen-space reflections, contact shadows, sun rays, exposure, ACES tone mapping, color grading, vignette and FXAA. FXAA writes the depth back, so lines and the gizmo drawn later are still depth-tested. When the post chain is off or unavailable the mesh shader tone maps directly (`uDirect`). |
| `assets.*` | OBJ/MTL parser, model cache (CPU and GPU), import into `assets/`, texture listing |
| `scene.*` | `Entity`, `Scene`, services, hierarchy, `Lighting` and presets, `.slc` serialization, collisions and picking |
| `player.*` | First-person movement: momentum, coyote time and jump buffering, axis-separated collisions, step-up, ramps, ice and sand |
| `ui.*` | Immediate-mode UI: buttons, drag fields, sliders, text fields, checkboxes, clipping, blocking for menus |
| `anim.*` | Animations: keys, sampling, rest poses, playing; quaternion math |
| `gltf.*` | glTF 2.0 import (.glb / .gltf): meshes to .obj, animations baked into keys |
| `net.*` | Multiplayer over UDP: hosting, joining, game codes, sending the scene, player positions, script messages, the game browser |
| `fonts_embedded.*` | The smooth GUI fonts (Sans, Bold, Mono, Title), baked by `tools/bake_fonts.py` |
| `theme.*` | The UI colors in use, the ready-made themes, the custom theme, `settings.json` |
| `settingsui.*` | The theme picker and theme designer, shared by the launcher and the editor |
| `script.*` | The SLC language: lexer, parser (syntax tree), tree-walking interpreter, values, built-in functions. Knows nothing about scenes. |
| `scriptapi.*` | `ScriptRuntime`: runs Scripts in play mode and implements `slc::Host`: object properties and methods, events (`Touched`, `game.Update`), timers, the player |
| `codeedit.*` | The built-in code editor: highlighting, selection, clipboard, undo, auto-indent, live syntax check |
| `editor.*` | Editor and play mode: layout, Explorer, Properties, gizmos, selection, undo, context menu, import, HUD, the "unsaved changes" prompt and project thumbnails |
| `project.*` | Project folders: `project.slcproj`, templates, the launcher's project list (`launcher.ini`), BMP writer for thumbnails |
| `updater.*` | Update check and install: GitHub Releases API over WinHTTP (on a background thread), a small JSON reader, version compare, exe swap |
| `audio.*` | Sound files (WAV reader, OGG through stb_vorbis) and the mixer: voices with volume, pitch, pan and looping, mixed on a thread into waveOut (Windows) |
| `sounds.*` | Sound objects: play / stop / pause, 3D volume and panning from the camera, `Ended` |
| `profiler.*` | The frame timer behind F3 and `--bench` |
| `physics.*` | Rigid bodies: convex shapes and spheres, separating-axis contacts, a sequential impulse solver with friction and bounce, sleeping, Models as one body, pushing by the player, raycasts; vehicles: raycast wheels with springs, dampers and anti-roll bars, a slip-angle tire model with load sensitivity and a friction circle, gearbox, drag and downforce, Normal-mode assists |
| `vfx.*` | Effects: particle simulation (live in the editor too) and camera-facing quads; drawn by `Renderer::drawParticles` (normal ones sorted, glowing ones added) |
| `datasave.*` | DataSave: a JSON file per game in the settings folder, written safely through a temporary file |
| `timeline.*` | The test recorder for rewind: light snapshots 30 times a second, full copies of every object seen, rebuilding any moment |
| `mcpstatus.*` | Reads the MCP servers' heartbeat files (`<settings>/mcp/<pid>.json`) for the Claude light |
| `gui.*` | GUI layout (scale + offset + anchor, nested), drawing and hit-testing |
| `json.*` | A small JSON reader and writer |
| `mcp.*` | The MCP server (`--mcp`): JSON-RPC over stdin/stdout, the tools, off-screen screenshots (PNG via stb_image_write) and invisible play-tests |
| `claudeconnect.*` | Adds the MCP server to the Claude desktop app's `claude_desktop_config.json` |
| `docs_embedded.*` | The docs pages built into the exe. Generated by `tools/embed_docs.py`; the build checks it is up to date. |
| `launcher.*` | The start screen: project cards, new-project dialog, right-click menu, What's New page, update box and banner |
| `main.cpp` | Entry point, `App` (switches between the launcher and the editor), main loop, `--project`, `--play` (with `--fullscreen`), `--build`, a built game's start (`gamebuild::findGame`) and the `--test` automatic test |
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

`SLCEngine --test <folder>` drives the editor with simulated mouse and keyboard input. It clicks Explorer rows, drags gizmos, uses shortcuts and menus, imports a generated model and texture, saves and reloads, plays, and saves screenshots (`.ppm`) along the way. Then it switches to the launcher (with its settings in a temporary folder), creates two projects through the dialog, edits one, answers the save prompt, reopens a project by double-clicking its card, fakes an available update, opens What's New, searches and removes a card. It prints `[ OK ]` / `[FAIL]` per check and exits with the number of failures. On Linux it runs headless under Xvfb.

## Launcher and updates

`App` in `main.cpp` owns the `Launcher`, the `Updater` and the `project::Library`. Each frame it runs either `Launcher::frame` or `Editor::frame`, both drawing with the editor's `Renderer`. `Launcher::frame` returns `Action::OpenProject`; then `Editor::openProject` changes the working folder to the project, reloads textures and the panel layout, and loads the main scene. `Editor::requestExit(Home or Quit)` shows the save prompt when `dirty()`; the confirmed exit comes back through `Editor::takeExit()`. Closing the window calls `plat::cancelQuit()` and turns into `requestExit(Quit)`.

The `Updater` runs its network work on one background thread; the UI only reads its atomic state and copies of the strings. Downloads go to `SLCEngine.new.exe`; `install()` renames the running exe (Windows allows renaming, not overwriting, a running exe), moves the new one into place and starts it with `plat::restartWith`. The release on GitHub must contain an asset named exactly `SLCEngine.exe`, which the build workflow uploads.

## The MCP server

`main.cpp` starts `runMcpServer` when the exe gets `--mcp`: the platform layer is put in headless mode (the window is never shown, the mouse is never captured), the real stdout is kept for protocol messages and `printf` goes to stderr. The server owns an `Editor` without a visible UI and uses the same code as the editor: properties are set through `ScriptRuntime::setProp` (so the names match SLC scripts), `run_slc` through `ScriptRuntime::runCommand`, screenshots through `Editor::captureView` (an off-screen framebuffer, `Renderer::targetFbo`), play-tests by calling `Editor::frame` with simulated input. Every change is saved; an open editor notices the new file time (`Editor::checkDiskChanges`, twice a second) and reloads when it has no unsaved changes.

After changing anything in `docs/`, run `python tools/embed_docs.py`.

## Building

See the [README](../README.md#building-from-source). GitHub Actions builds the Windows exe on every push and publishes a release when `SLC_VERSION` changes.

# SLC Engine

A 3D game engine with its own editor and its own scripting language, **SLC**, all written from scratch in C++17 and OpenGL 3.3.

Build worlds in the editor, organize them in the Explorer, light them, import your own models and textures, then press **Test** and walk through them in first person.

[![Build](https://github.com/sulcov/slc-engine/actions/workflows/build.yml/badge.svg)](https://github.com/sulcov/slc-engine/actions/workflows/build.yml)

## Download

Grab the latest `SLCEngine.exe` from the [**Releases**](https://github.com/sulcov/slc-engine/releases) page.

> Windows may show *"Windows protected your PC"* the first time, because the exe isn't code-signed. Click **More info → Run anyway**.

You only need to download it once: the launcher tells you when a new version is out and updates the engine with one click.

## Documentation

The full documentation is in [`docs/`](docs/README.md):
[Getting started](docs/getting-started.md) ·
[Launcher](docs/launcher.md) ·
[Building with Claude](docs/mcp.md) ·
[Settings and themes](docs/settings.md) ·
[Editor](docs/editor.md) ·
[Explorer](docs/explorer.md) ·
[Object reference](docs/objects.md) ·
[Lighting](docs/lighting.md) ·
[Graphics](docs/graphics.md) ·
[Building your game](docs/building.md) ·
[Assets](docs/assets.md) ·
[Gameplay](docs/gameplay.md) ·
[Physics](docs/physics.md) ·
[Sound](docs/sound.md) ·
[GUI](docs/gui.md) ·
[Controls](docs/controls.md) ·
[DataSave](docs/datasave.md) ·
[VFX maker](docs/vfx.md) ·
[Animation](docs/animation.md) ·
[Multiplayer](docs/multiplayer.md) ·
[Camera, scenes, modules](docs/game-toolkit.md) ·
[Scene format](docs/scene-format.md) ·
[Scripting with SLC](docs/scripting.md) ·
[Architecture](docs/architecture.md)

## Features

### Launcher
- **Projects**: every game is its own folder. Cards with a picture of the scene, last-edited time, search and a right-click menu.
- **New projects** from a template: **Baseplate** (empty world) or **Demo** (the sample level).
- **Open** any project or old scene folder from disk.
- **Automatic updates**: checks GitHub Releases, downloads the new `SLCEngine.exe` and restarts into it with one click. **What's New** shows the release notes.
- **< HOME** in the editor returns to the launcher, and the editor asks before throwing away unsaved changes.

### Editor
- **Explorer** with the scene tree:
  - **Workspace**: the 3D world
  - **Lighting**: sun, sky, fog and shadows
  - **GameStorage**: objects kept out of the world, ready to be spawned
- **Models and Folders** to group objects. Drag and drop in the Explorer, plus a right-click menu.
- **Properties** panel under the Explorer, with sections for everything: transform, color, texture, collisions, behavior, light settings.
- **Resizable panels**: drag any border between panels. The layout is remembered.
- **Multi-select** (`Ctrl`/`Shift` + click). Gizmos move, rotate and scale the whole selection.
- **Move / rotate / scale gizmos** with snapping.
- **Import** `.obj` models and PNG/JPG/BMP/TGA textures with a button or by dragging files into the window.
- **Undo / redo**, duplicate, group, rename. Scenes are saved as readable `.slc` text files.

### Effects, controls and saves
- **VFX maker**: particle effects with 10 presets (fire, smoke, sparks, magic, snow, rain, explosion…), designed with a live preview in the editor
- **Controls**: keyboard and mouse in scripts (`Controls.KeyPress`, `Controls:IsDown("E")`, `Controls.Target` = what you look at)
- **DataSave**: the game remembers coins, records and checkpoints between plays (`DataSave:Set` / `DataSave:Get`)

### Build with Claude
- A built-in **MCP server** (`SLCEngine.exe --mcp`): Claude can look at your scene, add and change objects, write SLC scripts, take screenshots and play-test the game
- **One-click setup** for the Claude desktop app in the launcher (CLAUDE page), or one command for Claude Code
- Claude's changes appear live in your open editor, and `Ctrl+Z` undoes them

### Sound, physics and GUI
- **Sounds**: WAV, OGG and MP3, music and effects, **3D sound** from objects (louder close by, from the right direction), looping, autoplay, pitch
- **Physics**: untick **Frozen** and objects fall, stack, slide and can be pushed by the player
- **GUI**: frames, text, buttons and images on top of the game, laid out in pixels and percentages so they fit any screen; buttons for scripts (`Clicked`)

### Scripting
- **SLC**, the engine's own language: variables, functions, closures, lists, maps, loops
- **Built-in code editor** with syntax highlighting, auto-indent, clipboard, undo and a live syntax check
- **Output** window for `print()` and errors. Click an error to jump to the line.
- Game API: `workspace.Door`, `part.Touched:Connect(...)`, `obj:Clone()`, `obj.Parent = workspace`, `game.Update`, `after()`, `every()`
- See [Scripting with SLC](docs/scripting.md)

### Graphics
- **Physically based materials**: Plastic, Metal, Wood, Stone, Concrete, Brick, Glass, Fabric, Neon, Ice, Grass and Sand, with roughness, metalness and normal maps
- **HDR camera picture**: bloom, soft corners (ambient occlusion), reflections, film tone mapping, color grading, vignette and anti-aliasing
- **Sun shadows** in 4 cascades with adjustable softness, and **shadows from lamps**
- **Point lights and spot lights**, sun rays, bounce light (screen-space GI) and contact shadows
- **Textures** on any object, with box mapping and adjustable tiling for parts and UV mapping for models
- Sky gradient, fog, glowing materials, flashlight
- Day, sunset, night and fog presets, every value adjustable

### Building
- **BUILD** makes a standalone game: its own `.exe` name, icon, author, version and description
- Start scene, window size, fullscreen and whether Esc quits
- A zip to send, and `--build` to build from the command line

### Testing
- **TEST** (`F5`) and **TEST HERE** (`F6`: start where the editor camera is)
- **Rewind** (`F1`): pause the test and go back in time on a timeline, look around, and keep any moment in the editor
- **Live code** (`F2`): change scripts while the game runs; `Ctrl+S` runs the new code at once
- **Keep changes**: after a test, keep what it changed with one click

### Gameplay
- First-person walking, sprinting, jumping and crouching
- Collisions, stairs and ramps
- Behaviors: spinning, bobbing, collectible crystals, lava (restart) and goal (win)

## Controls (short version)

| Editor | |
|---|---|
| Right mouse + `WASD` | Fly the camera |
| Click / `Ctrl`+click | Select / multi-select |
| `W` / `E` / `R` | Move / rotate / scale |
| `Ctrl+G` / `Ctrl+U` | Group / ungroup |
| `Ctrl+D`, `Delete`, `F2` | Duplicate, delete, rename |
| `Ctrl+I` | Import |
| `Ctrl+Z` / `Ctrl+Y` | Undo / redo |
| `Ctrl+S` | Save |
| `F5` / `F6` | Test / Test here |

| Testing | |
|---|---|
| `WASD`, mouse | Walk, look |
| `Space` / `Shift` / `C` | Jump / sprint / crouch |
| `F` | Flashlight |
| `R` | Restart |
| `Esc` | Back to the editor |

All shortcuts are listed in the [Editor docs](docs/editor.md).

## Building your game

**BUILD** in the editor makes a finished game: `Your Game.exe` with your icon, author and version, its data folder, and a zip to send. See [Building your game](docs/building.md).

## Running a scene without the editor

```
SLCEngine.exe --play map.slc
SLCEngine.exe --play map.slc --fullscreen
```

## Building from source

**On GitHub:** every push builds `SLCEngine.exe` automatically (see the *Actions* tab). When the version in `src/version.h` changes, a new release is published automatically with notes taken from [`CHANGELOG.md`](CHANGELOG.md).

**On Windows:** install Visual Studio Community with the *Desktop development with C++* workload (or MinGW-w64) and run `build.bat`.

**With CMake (Windows or Linux):**

```
cmake -B build
cmake --build build --config Release
```

On Linux you need the X11 development package (`libx11-dev`).

## Third-party code

The engine is written from scratch, apart from [stb_image](https://github.com/nothings/stb) and [stb_vorbis](https://github.com/nothings/stb), [stb_image_write](https://github.com/nothings/stb) and [dr_mp3](https://github.com/mackron/dr_libs) (all public domain / MIT), which read images, OGG and MP3 sounds and write PNG screenshots. See [`third_party/`](third_party/).

## Requirements

A graphics card with OpenGL 3.3 support (practically any PC from the last ~12 years).

## Changelog

See [`CHANGELOG.md`](CHANGELOG.md).

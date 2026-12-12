# SLC Engine

A 3D game engine with a Unity-style scene editor, written from scratch in C++17 and OpenGL 3.3 — no third-party libraries.

Build levels in the editor, then press **Play** and walk through them in first person.

[![Build](https://github.com/sulcov/slc-engine/actions/workflows/build.yml/badge.svg)](https://github.com/sulcov/slc-engine/actions/workflows/build.yml)

## Download

Grab the latest `SLCEngine.exe` from the [**Releases**](https://github.com/sulcov/slc-engine/releases) page.

> Windows may show *"Windows protected your PC"* the first time, because the exe isn't code-signed. Click **More info → Run anyway**.

## Features

### Editor
- **Add Object** – cube, sphere, cylinder, pyramid, ramp, player start, crystal, lava and goal
- **Hierarchy** – every object in the scene; click to select
- **Object Properties** – name, shape, position, rotation, scale, color, solid, visible, glow, checker and behavior
- **Gizmos** – move, rotate and scale objects right in the viewport, with snapping
- **Undo / redo**, duplicate and delete
- **Environments** – day, sunset, night and fog
- **Save / open** scenes as `.slc` files

### Play mode
- First-person walking, sprinting, jumping and crouching
- Collisions, stairs and ramps
- Behaviors: spinning, bobbing, collectible crystals, lava (restart) and goal (win)
- Flashlight

## Controls

### Editor

| Input | Action |
|---|---|
| Right mouse + `WASD` | Fly the camera |
| `Q` / `E` | Down / up |
| Mouse wheel | Zoom |
| Middle mouse | Pan |
| Left click | Select object |
| Drag gizmo arrows | Edit object |
| `W` / `E` / `R` | Move / rotate / scale tool |
| `Shift` while scaling | Scale all axes |
| `Delete` | Delete object |
| `Ctrl+D` | Duplicate |
| `Ctrl+Z` / `Ctrl+Y` | Undo / redo |
| `Ctrl+S` | Save |
| `F` | Focus selected object |
| `F5` | Play |

### Play mode

| Input | Action |
|---|---|
| `WASD` | Walk |
| Mouse | Look around |
| `Space` | Jump |
| `Shift` | Sprint |
| `C` / `Ctrl` | Crouch |
| `F` | Flashlight |
| `R` | Restart |
| `Esc` | Back to the editor |

## Running a scene without the editor

```
SLCEngine.exe --play map.slc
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

## Project structure

| Path | Purpose |
|---|---|
| `src/platform.h`, `src/platform_*.cpp` | Window, keyboard and mouse (Windows and Linux) |
| `src/gl.h`, `src/gl.cpp` | Custom OpenGL loader |
| `src/kmath.h` | Vectors and matrices |
| `src/renderer.*` | 3D rendering, sky, lines, 2D and pixel font |
| `src/ui.*` | Immediate-mode UI used by the editor |
| `src/scene.*` | Objects, environments, saving and loading |
| `src/player.*` | First-person player physics |
| `src/editor.*` | Editor and play mode |
| `src/main.cpp` | Entry point |
| `src/version.h` | Version number |

## Requirements

A graphics card with OpenGL 3.3 support (practically any PC from the last ~12 years).

## Changelog

See [`CHANGELOG.md`](CHANGELOG.md).

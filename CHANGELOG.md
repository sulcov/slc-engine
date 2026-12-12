# Changelog

All notable changes to **SLC Engine** are documented here.

The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and the project uses [Semantic Versioning](https://semver.org/).

## [Unreleased]

Nothing yet.

## [0.2.0] - 2026-12-12

### ✨ Added
- **GitHub Releases** – every new version in `src/version.h` is published automatically as a release with `SLCEngine.exe` and a zip attached, so builds can be downloaded without signing in.
- **Changelog** – this file. The notes for each release are taken from it automatically.
- **Version number** in the window title (`SLC Engine 0.2.0`).

### 🔄 Changed
- **Everything is now in English**: editor UI, in-game messages, error dialogs, code comments, README and build scripts.
- The default scene file is now `scene.slc` (was `scena.slc`).
- Inspector labels have a wider column so longer names like *Position* and *Behavior* fit.
- The inspector shows *Rotation* instead of *Rotate* for the transform row.

## [0.1.0] - 2026-12-12

First version of SLC Engine. 🎉

### ✨ Added
- **Custom 3D engine** written from scratch in C++17 and OpenGL 3.3, with no third-party libraries.
  - Own window and input layer for Windows (Win32) and Linux (X11).
  - Own OpenGL function loader.
  - Lighting with sun and sky, fog, checker patterns, glowing materials and a flashlight.
  - Built-in pixel font for all UI text.
- **Unity-style scene editor**
  - *Add Object* panel: cube, sphere, cylinder, pyramid, ramp, player start, crystal, lava and goal.
  - *Hierarchy* listing every object in the scene.
  - *Object Properties* inspector: name, shape, position, rotation, scale, color, solid, visible, glow, checker and behavior.
  - Move, rotate and scale gizmos with snapping (`W` / `E` / `R`).
  - Fly camera (right mouse + `WASD`), zoom with the wheel and pan with the middle button.
  - Undo / redo, duplicate and delete.
  - Day, sunset, night and fog environments.
  - Save and open scenes as `.slc` files.
- **Play mode** (`F5`): walk through your scene in first person, jump, climb stairs and ramps, collect crystals, avoid lava and reach the goal. `Esc` returns to the editor with the scene untouched.
- **Standalone game mode**: `SLCEngine.exe --play map.slc` runs a scene without the editor.
- **Automatic build** of `SLCEngine.exe` on GitHub Actions.

[Unreleased]: https://github.com/sulcov/slc-engine/compare/v0.2.0...HEAD
[0.2.0]: https://github.com/sulcov/slc-engine/releases/tag/v0.2.0
[0.1.0]: https://github.com/sulcov/slc-engine/commit/6de3157

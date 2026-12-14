# SLC Engine documentation

Welcome to the SLC Engine docs. SLC Engine is a 3D game engine with a built-in editor. You build a world out of objects in the editor, then press **Test** to walk through it in first person.

This documentation describes **version 0.21.1**.

## Contents

| Page | What it covers |
|---|---|
| [Getting started](getting-started.md) | Installing, the editor window, building your first level |
| [Launcher, projects and updates](launcher.md) | The start screen, project folders, templates, automatic updates |
| [Building with Claude (MCP)](mcp.md) | Connecting Claude so it can build, script and test in the engine |
| [Settings and themes](settings.md) | Ready-made color themes and designing your own |
| [Editor](editor.md) | Viewport, camera, gizmos, selection, shortcuts |
| [Explorer and the scene tree](explorer.md) | Services, parents and children, Models, Folders, GameStorage |
| [Object reference](objects.md) | Every class and every property: Part, MeshPart, Light, Model, Folder, Workspace, Lighting, GameStorage |
| [Lighting and shadows](lighting.md) | Sun, sky, fog, shadows, point lights and spot lights |
| [Graphics](graphics.md) | Materials, roughness, metal, normal maps, bloom, reflections and the camera picture |
| [Assets: models and textures](assets.md) | Importing `.obj` models and images, the `assets` folder |
| [Building your game](building.md) | BUILD: a finished game with its own .exe, icon, author and version, and a zip to send |
| [Testing: Test, Test here, rewind, live code](testing.md) | Testing your game, going back in time, changing scripts while it runs, keeping what a test changed |
| [Animation](animation.md) | The animator, keys and easing, importing Blender animations (.glb), playing them from scripts |
| [Camera, scenes and scripts working together](game-toolkit.md) | A fixed camera, switching scenes, `shared`, your own Signals, Module scripts and `require` |
| [Multiplayer](multiplayer.md) | Hosting a game, joining with a code or from the list, the Multiplayer Test, scripting with Multiplayer |
| [Gameplay](gameplay.md) | Player controls, collisions, behaviors |
| [Physics](physics.md) | Rigid bodies: falling, tipping over, rolling, stacking, pushing, materials and mass |
| [Performance](performance.md) | Big maps: what the engine skips, draw distance, the F3 numbers, tips |
| [Vehicles](vehicles.md) | Cars you can drive: suspension, tires, handling values, Normal and Simulation driving, scripting cars |
| [Sound](sound.md) | Sound objects, 2D and 3D sound, WAV and OGG |
| [GUI](gui.md) | Frames, labels, buttons and images on top of the game |
| [Controls](controls.md) | Keyboard and mouse in scripts |
| [DataSave](datasave.md) | Remembering progress between plays |
| [VFX maker](vfx.md) | Effects: fire, smoke, sparks, magic, snow, explosions… |
| [Scene file format](scene-format.md) | The `.slc` text format, line by line |
| [Scripting with SLC](scripting.md) | The SLC language, the code editor and the full game API |
| [Engine architecture](architecture.md) | How the source code is organized, for engine developers |

## Core ideas in one minute

- Every game is a **project**: a folder with its scenes and assets. The **launcher** lists your projects and keeps the engine up to date.
- A **scene** is a tree of objects.
- At the top are four **services**:
  - **Workspace** is the 3D world. Everything inside it is drawn and takes part in the game.
  - **Lighting** holds the global light settings: sun, sky, fog and shadows.
  - **GUI** holds 2D elements drawn on top of the game: text, buttons, pictures.
  - **GameStorage** holds objects that are kept *out* of the world. They are not drawn and don't collide, but they still exist, so scripts can move them into Workspace (for example to spawn an enemy).
- Objects are instances of a **class**: `Part`, `MeshPart`, `Light`, `Model`, `Folder`, `Script`, `Sound`, `Effect`, or one of the GUI classes `Frame`, `TextLabel`, `TextButton`, `ImageLabel`.
- **Scripts** are written in **SLC**, the engine's own language, in the built-in code editor. They run when you press Test.
- Every object has a **Name**, a **Parent** and a set of **properties** that you edit in the Properties panel.
- A scene is saved as a readable text file with the `.slc` extension.

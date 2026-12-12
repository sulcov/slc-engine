# SLC Engine documentation

Welcome to the SLC Engine docs. SLC Engine is a 3D game engine with a built-in editor. You build a world out of objects in the editor, then press **Play** to walk through it in first person.

This documentation describes **version 0.3.0**.

## Contents

| Page | What it covers |
|---|---|
| [Getting started](getting-started.md) | Installing, the editor window, building your first level |
| [Editor](editor.md) | Viewport, camera, gizmos, selection, shortcuts |
| [Explorer and the scene tree](explorer.md) | Services, parents and children, Models, Folders, GameStorage |
| [Object reference](objects.md) | Every class and every property: Part, MeshPart, Light, Model, Folder, Workspace, Lighting, GameStorage |
| [Lighting and shadows](lighting.md) | Sun, sky, fog, shadows and point lights |
| [Assets: models and textures](assets.md) | Importing `.obj` models and images, the `assets` folder |
| [Play mode and gameplay](gameplay.md) | Player controls, physics, behaviors |
| [Scene file format](scene-format.md) | The `.slc` text format, line by line |
| [Scripting (planned)](scripting.md) | Design draft of the scripting API built on the object model |
| [Engine architecture](architecture.md) | How the source code is organized, for engine developers |

## Core ideas in one minute

- A **scene** is a tree of objects, like in Roblox Studio.
- At the top are three **services**:
  - **Workspace** is the 3D world. Everything inside it is drawn and takes part in the game.
  - **Lighting** holds the global light settings: sun, sky, fog and shadows.
  - **GameStorage** holds objects that are kept *out* of the world. They are not drawn and don't collide, but they still exist, so scripts will be able to move them into Workspace later (for example to spawn an enemy).
- Objects are instances of a **class**: `Part`, `MeshPart`, `Light`, `Model` or `Folder`.
- Every object has a **Name**, a **Parent** and a set of **properties** that you edit in the Properties panel.
- A scene is saved as a readable text file with the `.slc` extension.

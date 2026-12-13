# Getting started

## Installing

1. Download `SLCEngine.exe` (or the zip) from the [Releases](https://github.com/sulcov/slc-engine/releases) page.
2. Put it in a folder you can write to, for example `C:\Games\SLC Engine` (not `C:\Program Files`, so it can update itself).
3. Run it. Windows may show *"Windows protected your PC"* because the exe isn't code-signed. Click **More info → Run anyway**.
4. The **launcher** opens. Click **+ New project**, give your game a name, pick **Baseplate** (empty), **Demo** (the sample level), **Multiplayer** or **PHSX Test** (cars, physics and parkour) and click **Create**.

Each project is its own folder in `Documents\SLC Projects`, with its scenes (`.slc`) and imported assets (`assets/`). From then on the launcher shows the project as a card with a picture; double-click it to continue. The launcher also tells you when a new version of the engine is out and installs it with one click. See [Launcher, projects and updates](launcher.md).

Requirements: Windows 10 or 11, and a graphics card with OpenGL 3.3 (practically any PC from the last ~12 years).

## The editor window

```
+------------------------------------------------------------------------+
| SLC ENGINE  NEW SAVE OPEN  FILE:[scene].SLC  + INSERT  IMPORT  MOVE ... |  top bar
+-------------------------------------------------------+----------------+
|                                                       | EXPLORER       |
|                                                       |  Workspace     |
|                                                       |  Lighting      |
|                     3D viewport                       |  GameStorage   |
|                                                       +----------------+
|                                                       | PROPERTIES     |
|                                                       |  Part  Crate 1 |
|                                                       |  DATA          |
+-------------------------------------------------------+  TRANSFORM ... |
| OUTPUT  print() and script errors                     |                |
+-------------------------------------------------------+----------------+
| status messages                          scene.slc | OBJECTS | FPS     |  status bar
+------------------------------------------------------------------------+
```

- **Top bar**: new / save / open scene, the scene file name, **+ Insert**, import, transform tools, snapping, undo / redo, **Test** (its arrow has **Test here**) and the **AI** light.
- **Inserting objects**: right-click a row in the Explorer and point at **Insert**, or click **+ Insert** in the top bar. See [Editor](editor.md#inserting-objects).
- **Viewport** (middle): the 3D view of Workspace. When a script is open, tabs above it switch between the scene and the code.
- **Output** (middle, bottom): what scripts print, and their errors.
- **Explorer** (right, top): the tree of everything in the scene. See [Explorer](explorer.md).
- **Properties** (right, bottom): the properties of whatever is selected, grouped into sections. See [Object reference](objects.md).
- **Status bar**: what just happened (on the left), the file name (`*` = unsaved changes), object count and FPS.

Every panel can be **resized**: drag the border between two panels. See [Editor → Panels](editor.md#panels).

## Your first level in five minutes

1. **Look around.** Hold the **right mouse button** and use `W` `A` `S` `D` to fly. `Q` / `E` move down / up. The mouse wheel zooms.
2. **Add a floor.** Click **+ Insert** and **Cube**. In Properties set **Scale** to `20`, `1`, `20` and **Position Y** to `-0.5`. Tick **Checker** for a tiled look.
3. **Add some platforms.** Add more cubes and drag the colored arrows to move them. Press `R` and drag to resize, `E` to rotate.
4. **Add a goal.** Click **Goal** and place it on the highest platform.
5. **Light it.** Select **Lighting** in the Explorer and switch the preset to **Sunset** or **Night**. Add lamps with **+ Insert** > **Point light**, and set their **Color** and **Brightness**.
6. **Test.** Press `F5` or the green **Test** button (`F6`, or the arrow next to it → **Test here**, starts where the camera is). Walk with `WASD`, jump with `Space`. Press `Esc` to return to the editor. Everything you did while playing is undone, so the scene stays exactly as you built it.
7. **Save.** Type a name in the **File** field and press `Ctrl+S`.
8. **Script it.** Click **Script**, type `print("Hello!")` and press `F5`. The text appears in Output. Then read [Scripting with SLC](scripting.md).

Next: [Editor](editor.md).

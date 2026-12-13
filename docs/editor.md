# Editor

## The top bar

| Button | |
|---|---|
| **File** | New scene, Open scene, Save scene (`Ctrl+S`), the scene's file name, Settings, Build game, Back to projects |
| **Insert** | The INSERT window for the selection. See [Inserting objects](#inserting-objects). |
| **Import** | Models, images and sounds into the project's assets |
| **Move**, **Rotate**, **Scale** | The tools (`W`, `E`, `R`) |
| **Snap** | Rounds moves, rotations and sizes |
| **Group** | Groups the selection into a Model; its arrow has Group as Model, Group as Folder and Ungroup |
| **Freeze** | Freezes or unfreezes the selected parts (and the parts in selected groups). It lights up when the selection is frozen. |
| **Undo**, **Redo** | `Ctrl+Z`, `Ctrl+Y` |
| **Build** | Builds the game. See [Building your game](building.md). |
| **Test** | Tests the game (`F5`); its arrow has Test here, Host game and Join game |

## The view cube

The cube in the top right corner of the 3D view shows which way the camera looks, with the **X** (red), **Y** (green) and **Z** (blue) axes. Click one of its sides and the camera turns to look at the scene from that side, around the point in the middle of the view:

| Side | The camera looks |
|---|---|
| Front | along −Z |
| Back | along +Z |
| Right | along −X (from the +X side) |
| Left | along +X |
| Top | straight down |
| Bottom | straight up |

## Colors

Every color (parts, lights, GUI, Lighting, effects, themes) is a swatch with its hex code. Click it to open the **color picker**: drag in the square for saturation and brightness, along the bar for the hue, type a **Hex** code like `#1E90FF`, or click a quick color. Click outside it or press Esc to close it.

## Panels

| Panel | Where | Content |
|---|---|---|
| Viewport | Middle | The 3D view, or the code editor when a script tab is active |
| Output | Middle, bottom | `print()` output and script errors ([Scripting](scripting.md#the-output-window)) |
| Explorer | Right, top | The scene tree ([Explorer](explorer.md)) |
| Properties | Right, bottom | Properties of the selection, in sections (Data, Shape, Transform, Appearance, Physics, Behavior…). Scroll with the mouse wheel. |

**Resizing:** move the mouse over the border between two panels. The cursor changes and the border lights up blue. Then drag:

- the border between the viewport and the **right column** changes the width of Explorer and Properties,
- the border between **Explorer** and **Properties** changes how the column is shared,
- the border above **Output** changes its height. Click the OUTPUT title to fold it.

The layout is saved to `slc_editor.ini` in the project folder and restored on the next start. Delete that file to go back to the default layout.

## Camera

| Input | Action |
|---|---|
| Hold right mouse + `W` `A` `S` `D` | Fly |
| Hold right mouse + `Q` / `E` | Down / up |
| Hold right mouse + `Shift` | Fly 3× faster |
| Hold right mouse + mouse wheel | Change flying speed |
| Mouse wheel | Zoom forward / back |
| Hold middle mouse | Pan |
| `F` | Focus the camera on the selection |

## Selecting

| Input | Action |
|---|---|
| Click an object in the viewport | Select it. If it is inside a **Model**, the whole Model is selected. |
| `Alt` + click | Select the part itself, even inside a Model |
| `Ctrl` + click or `Shift` + click (viewport) | Add to / remove from the selection |
| Click in the Explorer | Select |
| `Ctrl` + click in the Explorer | Add to / remove from the selection |
| `Shift` + click in the Explorer | Select a range of rows |
| `Esc` | Clear the selection |

The last selected object is the **primary** selection. Its properties are shown in the Properties panel. With several objects selected, the panel shows group actions instead.

## Transform tools (gizmos)

| Key | Tool | What dragging an arrow does |
|---|---|---|
| `W` | Move | Moves along the world X (red), Y (green) or Z (blue) axis |
| `E` | Rotate | Rotates around that axis |
| `R` | Scale | Resizes along the object's own axes; hold `Shift` to scale all axes |

- **Settings** (top bar, **Set** on smaller screens) opens the theme settings: see [Settings and themes](settings.md).
- **Build** (top bar, in a project) makes a finished game: see [Building your game](building.md).
- **Snap** (top bar) rounds moves to 0.25 m, rotations to 15° and sizes to 0.25 m.
- With **several objects or a Model** selected, the gizmo sits at the center of the group:
  - Move moves everything together.
  - Rotate turns the group around the vertical (Y) axis.
  - Scale resizes the whole group uniformly around its center.
- **Lights** can only be moved.
- Exact values can be typed in Properties: click a number field, type, press `Enter`. Drag a number field sideways to change it smoothly (`Shift` = slower, `Ctrl` = faster).

## Keyboard shortcuts

| Shortcut | Action |
|---|---|
| `Ctrl+S` | Save the scene |
| `Ctrl+Z` / `Ctrl+Y` | Undo / redo (200 steps) |
| `Ctrl+D` | Duplicate |
| `Delete` | Delete (including everything inside) |
| `Ctrl+G` | Group the selection into a Model |
| `Ctrl+Alt+G` | Group the selection into a Folder |
| `Ctrl+U` | Ungroup |
| `F2` | Rename |
| `Ctrl+I` | Import a model or image |
| `F` | Focus selection |
| `F5` / `F6` | Test / Test here |
| `F3` | Show or hide the performance numbers. See [Performance](performance.md). |
| `F11` | Fullscreen |
| `W` / `E` / `R` | Move / rotate / scale tool |

## Inserting objects

There are two ways to open the **Insert** window:

- **right-click** a row in the Explorer (Workspace, a Model, a Folder, GUI…) and point at **Insert**: the window opens next to the menu, and the new object goes into the row you clicked;
- click **+ Insert** in the top bar: the new object goes into (or next to) the selection.

The window has a **search** field at the top (just start typing; **Enter** inserts the first match) and a scrolling list in categories. **Frequently used** at the top shows what you inserted most. When you right-click in **GUI**, the GUI category comes first.

| Category | Items |
|---|---|
| PARTS | CUBE, SPHERE, CYLINDER, PYRAMID, RAMP: a `Part` with that shape |
| GAMEPLAY | PLAYER START (only one per scene), CRYSTAL (a glowing collectible), LAVA (restarts the player), GOAL (wins the game) |
| LIGHT AND EFFECTS | POINT LIGHT, SPOT LIGHT, EFFECT (particles, designed in the VFX MAKER; with a part selected it sits on the part, see [VFX maker](vfx.md)) |
| VEHICLES AND PHYSICS | CAR (a car you can drive, see [Vehicles](vehicles.md)), PHYSICS CRATE (an unfrozen wooden crate), BALL (an unfrozen ball). See [Physics](physics.md). |
| ORGANIZE | MODEL, FOLDER: empty groups |
| SCRIPTS AND ANIMATION | SCRIPT (opens in the code editor), MODULE SCRIPT (for `require`), ANIMATION (into the selected Model or part, opens the animator) |
| SOUND | SOUND. With a part selected it goes inside the part (3D sound). See [Sound](sound.md). |
| GUI | FRAME, LABEL, BUTTON, TEXT BOX, IMAGE: in **GUI** or inside the selected Frame. See [GUI](gui.md). |

New objects are placed where the camera is looking. **Where they go in the tree** depends on the selection:

- a Model, Folder, Workspace or GameStorage is selected → inside it
- another object is selected → next to it (same parent)
- nothing is selected → Workspace

GUI elements always go into GUI (or the selected Frame), and 3D objects never do. **Click and drag GUI elements in the view** to move them.

## Scripts and the code editor

Double-click a Script in the Explorer to open it in a tab above the viewport. **Scene** switches back to the 3D view. While you type code, the editor shortcuts are off, except `Ctrl+S`, `F5` and `F6`. Everything about the editor and the SLC language is in [Scripting with SLC](scripting.md).

## Saving and opening

- Type the scene name in **File** (without `.slc`).
- **Save** (`Ctrl+S`) writes `name.slc` into the project folder.
- **Open** loads `name.slc`. Opening can be undone with `Ctrl+Z`.
- **New** replaces the scene with the demo scene (can be undone).
- Opening a project from the launcher opens its main scene (usually `main.slc`).
- Every save also updates the project's picture in the launcher.
- **< Home** goes back to the [launcher](launcher.md). If there are unsaved changes, the editor asks whether to save them first. Closing the window asks the same.

See [Scene file format](scene-format.md) for the file contents.

## Undo

Every finished change is one undo step: releasing a gizmo, finishing typing in a field, adding, deleting, moving in the Explorer and so on. Up to 200 steps are kept.

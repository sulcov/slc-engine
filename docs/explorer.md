# Explorer and the scene tree

The Explorer shows the scene as a tree. Every object has exactly one **Parent**: either one of the three services, or another object.

```
Workspace              <- the 3D world
├── Ground
├── Player Start 1
├── Crates             <- a Model
│   ├── Crate 1
│   └── Crate 2
├── Crystals           <- a Folder
│   ├── Crystal
│   └── Crystal
└── Lamp               <- a Light
Lighting               <- global light settings (no children)
GameStorage            <- kept out of the world
└── Spare Crate
```

## Icons

Every row has an icon: a globe for **Workspace**, a bulb for **Lighting**, a box for **GameStorage**, a screen for **GUI**, colorful shapes for a **Model**, a folder for a **Folder**, the shape and color of a **Part** (cube, sphere, cylinder, pyramid, ramp, a flag for the player start), a bulb or a cone for a **Light**, a page for a **Script** (purple for a module script), a speaker for a **Sound**, a sparkle for an **Effect**, a film for an **Animation**, and a frame, a "T", a button, a text field or a picture for GUI elements. Hidden and switched-off objects have faded icons.

## Services

Services are the four fixed top-level entries. They can't be deleted, renamed or moved.

| Service | Purpose | Children |
|---|---|---|
| **Workspace** | The 3D world. Everything inside it (at any depth) is drawn, lit, collides and runs its behavior in play mode. | Any objects |
| **Lighting** | Global lighting: sun, sky, fog and shadows. Select it to edit its properties. | None |
| **GameStorage** | Storage outside the world. Objects here are saved with the scene but are not drawn, don't collide, don't emit light and their scripts don't run. Scripts can move them into Workspace. | Any objects |
| **GUI** | 2D elements drawn on top of the game: frames, labels, buttons, images. See [GUI](gui.md). Scripts and Sounds inside it work too. | GUI elements, Scripts, Sounds |

An object is **in the world** when Workspace is somewhere above it. Objects in GameStorage are shown dimmed in the Explorer.

## Models and Folders

Both group other objects. The difference is how they behave in the viewport:

| | Model | Folder |
|---|---|---|
| Clicking a child in the viewport | Selects the **whole Model** (`Alt`+click selects the child) | Selects the child |
| Selection box | Blue box around everything inside | Blue box around everything inside |
| Gizmo | Moves / rotates / scales all children together | Same, when the Folder is selected in the Explorer |
| Typical use | One "thing" built from several parts: a house, a car, a tree | Organizing: "Crystals", "Lights", "Level 2" |

A **Model** has a **Pivot** property in Properties. Changing it moves every child.

Groups have no position of their own. Children keep their world positions, so moving an object into or out of a group never moves it in the world.

Create groups with **Insert** > **Model** / **Folder**, or select objects and press `Ctrl+G` (Model) or `Ctrl+Alt+G` (Folder). `Ctrl+U` ungroups: the children move up to the group's parent and the empty group is deleted.

## Working with the tree

| Action | How |
|---|---|
| Expand / collapse | Click the small triangle. Folded groups stay folded, also when you open the project again (remembered per scene in `slc_explorer.ini`). |
| Select | Click a row (`Ctrl` = add, `Shift` = range) |
| Rename | Double-click a row, press `F2`, or edit **Name** in Properties |
| Edit a script | Double-click a Script row |
| Move into another object | **Drag** rows onto the new parent (a service, Model, Folder or any object) |
| Context menu | **Right-click** a row |

### Context menu

| Item | Action |
|---|---|
| INSERT > | Opens the INSERT window next to the menu: every kind of object in categories, with a search field. The new object goes inside (or next to) the clicked row. See [Editor](editor.md#inserting-objects). |
| EDIT SCRIPT | Opens a Script in the code editor |
| DUPLICATE | Copies the object with everything inside it |
| RENAME | Starts editing the name |
| GROUP | Groups the selection into a Model |
| GROUP AS FOLDER | Groups the selection into a Folder |
| UNGROUP | Dissolves a Model or Folder |
| MOVE TO GAMESTORAGE / MOVE TO WORKSPACE | Takes the object out of the world, or puts it back |
| DELETE | Deletes the object with everything inside it |

Right-clicking **Lighting** offers the four lighting presets.

### Rules

- An object can't be moved inside itself or inside one of its own children.
- Lighting can't hold objects.
- There can be only one player start. Duplicating it does nothing.
- Deleting or duplicating an object always includes everything inside it.

## GameStorage in practice

GameStorage is for things that exist in the game but shouldn't be in the world yet:

- enemies or items that will be spawned later,
- alternative versions of a level piece,
- objects you want to keep but hide while building.

Moving an object to GameStorage removes it from the world immediately (and from play mode). Moving it back to Workspace restores it exactly where it was.

In a script, an object is moved by setting its `Parent`:

```slc
local enemy = game.GameStorage.Enemy:Clone()
enemy.Parent = workspace
```

See [Scripting with SLC](scripting.md).

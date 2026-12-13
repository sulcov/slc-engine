# Launcher, projects and updates

When you start `SLCEngine.exe`, the **launcher** opens first. It lists your games (projects), creates new ones, and keeps the engine up to date. When you open a project, the same window turns into the editor. Click **< Home** in the editor's top bar to come back.

```
+-------------+-----------------------------------------------------------+
| [#] SLC     |  SLC Engine 0.7.0 is available.     [WHAT'S NEW][UPDATE]  |  update banner
|     ENGINE  |                                                           |
| VERSION ... |  PROJECTS          [Search...] [OPEN...] [+ NEW PROJECT]  |
|             |                                                           |
| > PROJECTS  |  +-----------+  +-----------+  +-----------+              |
|   WHAT'S NEW|  | picture   |  | picture   |  |     O     |              |
|             |  |           |  |           |  |           |              |
|             |  | Crystal.. |  | Obby Tow..|  | Old Game  |              |
|             |  | EDITED .. |  | EDITED .. |  | EDITED .. |              |
| +---------+ |  +-----------+  +-----------+  +-----------+              |
| | UPDATES | |                                                           |
| | UP TO.. | |                                                           |
| +---------+ |                                                           |
+-------------+-----------------------------------------------------------+
```

## Projects

A **project** is one game. Each project is a folder:

```
Documents\SLC Projects\Crystal Run\
├── project.slcproj     the project file (name, main scene, dates)
├── main.slc            the main scene (more .slc files are fine)
├── assets\             models and textures you imported
├── slc_editor.ini      the editor's panel sizes for this project
├── slc_explorer.ini    which groups are folded in the Explorer, per scene
└── thumbnail.bmp       the picture on the launcher card
```

New projects go to **Documents\SLC Projects** (on Linux: `~/Documents/SLC Projects`). Any project folder inside it shows up in the launcher automatically, even if you copied it there from another PC.

### Creating a project

1. Click **+ New project**.
2. Type a **name**. The folder gets the same name. Characters Windows doesn't allow in folder names (`\ / : * ? " < > |`) become `_`, and a number is added if the folder already exists.
3. Pick what to **start from**:
   - **Baseplate**: an empty world with a large floor and a player start.
   - **Demo**: the sample level with crates, crystals, a lamp and the Welcome script.
   - **Multiplayer**: the Multiplayer Test with shared crystals, a lift and a scoreboard. See [Multiplayer](multiplayer.md).
   - **PHSX Test**: a playground for physics and movement: two cars on an oval race track with a jump, cones and a wall of crates; concrete, sand and ice to drive on; a crate pyramid and balls on a slope; and a parkour course with stairs, gaps, a beam, a moving platform and a tower with a goal. See [Vehicles](vehicles.md) and [Physics](physics.md).
4. Click **Create** (or press `Enter`). The project opens in the editor.

### Opening a project

- **Double-click** a card.
- Or right-click it and choose **Open**.
- **Open...** opens a project from anywhere on disk. Pick its `project.slcproj`, or any `.slc` scene. A folder that has scenes but no `project.slcproj` (for example from SLC Engine 0.5 or older) becomes a project automatically, and the scene you picked becomes its main scene.
- From the command line: `SLCEngine.exe --project "C:\Games\Crystal Run"` opens the project straight in the editor.

When a project opens, its folder becomes the working folder: scenes, `assets/` and texture paths are all relative to it. Projects never share files, so two games can each have their own `assets/crate.png`.

### The card

- The **picture** is taken from the editor view every time you save (`thumbnail.bmp`, 320×180, drawn like the game, without the grid or gizmos). Projects without one show their first letter.
- **Edited** is when the project was last opened or saved: `TODAY 17:30`, `YESTERDAY 09:12`, `3 DAYS AGO`, or a date.
- **Newer Engine** (orange) means the project was saved by a newer SLC Engine than the one you are running. Update the engine before editing it.
- **Folder not found** means the folder was moved or deleted. Remove the card with the right-click menu, or move the folder back.

The most recently used project is always first. Type in **Search** to filter the cards by name.

### Right-click menu

| Item | What it does |
|---|---|
| OPEN | Opens the project in the editor |
| SHOW IN FOLDER | Opens the project folder in Explorer (Windows) or your file manager (Linux) |
| REMOVE FROM LIST | Removes the card. **The files stay on disk.** Projects inside `Documents\SLC Projects` come back the next time the launcher starts; to remove one for good, delete its folder. |

### Going back to the launcher

**< Home** in the editor's top bar returns to the launcher. If the scene has unsaved changes, the engine asks first:

| Button | What happens |
|---|---|
| SAVE (`Enter`) | Saves the scene, then goes back |
| DON'T SAVE | Throws away the changes and goes back |
| CANCEL (`Esc`) | Stays in the editor |

The same question appears when you close the window (the **X** button or `Alt+F4`) with unsaved changes. If you are in play mode, the game stops first.

## Claude

**Claude (AI)** in the sidebar connects the engine to the Claude desktop app with one click, so Claude can build in your projects. See [Building with Claude (MCP)](mcp.md).

## Updates

The launcher checks GitHub for a newer release when it starts. The result is shown in the **Updates** box at the bottom of the sidebar:

| Status | Meaning |
|---|---|
| CHECKING... | Asking GitHub |
| UP TO DATE | You have the newest version. **Check again** asks again. |
| NEW: VERSION x.y.z | A newer version exists. A blue banner appears above the projects too. |
| DOWNLOADING 42% | The new engine is being downloaded |
| READY TO INSTALL | Click **Restart now** |
| COULDN'T CHECK | No internet, or GitHub didn't answer. The reason is shown; **Try again** retries. |

### How updating works

1. **Update now** downloads the new `SLCEngine.exe` from the newest [GitHub release](https://github.com/sulcov/slc-engine/releases) and saves it next to the running engine as `SLCEngine.new.exe`. The download is checked: it must have the exact size GitHub reports and be a Windows program.
2. **Restart now** renames the running engine to `SLCEngine.old.exe`, puts the new one in its place (keeping the exe's name), and starts it. The launcher closes.
3. On its first start, the new engine deletes `SLCEngine.old.exe`.

If an old copy is still running (for example the engine that Claude started through MCP), it can't be deleted yet. The update then uses another name, such as `SLCEngine.old2.exe`, and every later start deletes the old copies that have closed.

Your projects are never touched by an update: they live in their own folders, not next to the exe.

> Put `SLCEngine.exe` in a folder you can write to (for example `C:\Games\SLC Engine` or your Desktop), not in `C:\Program Files`, otherwise the update can't replace it.

Automatic updates work in the Windows version. On Linux, the launcher still shows whether there is a newer version; build it from source to update.

### What's new

The **What'S new** page shows the release notes of the newest version (the same text as on the GitHub release page, which is also the matching part of [CHANGELOG.md](../CHANGELOG.md)). **Release page** opens it in your browser.

## Where the launcher keeps its settings

| System | File |
|---|---|
| Windows | `%APPDATA%\SLC Engine\launcher.ini` |
| Linux | `~/.config/slc-engine/launcher.ini` |

`launcher.ini` is a small text file:

```
projectsDir C:\Users\you\Documents\SLC Projects
autoCheckUpdates 1
project C:\Users\you\Documents\SLC Projects\Crystal Run
project D:\Games\Old Game
```

| Key | Meaning |
|---|---|
| `projectsDir` | Where new projects are created |
| `autoCheckUpdates` | `1` = check GitHub at start, `0` = only when you click CHECK NOW |
| `project` | One line per project in the list |

## The project file

`project.slcproj` is plain text, one `key value` per line:

```
SLC_PROJECT 1
name Crystal Run
mainScene main
engine 0.6.0
created 2026-12-12 17:30:05
opened 2026-12-14 09:12:44
```

| Key | Meaning |
|---|---|
| `SLC_PROJECT 1` | Format marker and version (always the first line) |
| `name` | The project's display name (can differ from the folder name) |
| `mainScene` | The scene that opens first, without `.slc` |
| `engine` | The engine version that last saved the project |
| `created`, `opened` | Local time of creation and of the last open or save |

You can switch the main scene by typing another name in the editor's **File** field and saving, then changing `mainScene` here.

## Coming from 0.5 or older

Before 0.6, scenes were saved next to `SLCEngine.exe`. When 0.6 starts for the first time and finds `.slc` files next to the exe, it turns that folder into a project automatically (main scene: `scene.slc`), so your old work is the first card in the launcher.

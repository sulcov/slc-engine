# Building your game

**BUILD** in the top bar turns your project into a finished game that runs without the editor. Send the folder or the zip to your friends; they don't need SLC Engine.

## The build window

| Field | |
|---|---|
| **GAME NAME** | The name of the program (`Crystal Run.exe`), the window title, and the folder for its settings and saves |
| **AUTHOR** | You or your studio. Windows shows it in the program's details (Properties > Details), with "© year Author". |
| **VERSION** | E.g. `1.0.0`. It is in the program's details and in the name of the zip. |
| **DESCRIPTION** | Shown in the program's details. Empty = the game's name. |
| **ICON** | Any image from the project's `assets` folder. It becomes the icon of the `.exe`, the window and the taskbar. A square PNG of 256 × 256 pixels looks best; other images are fitted in with transparent edges. **ENGINE ICON** keeps the SLC Engine icon. |
| **START SCENE** | The scene the game starts with. Other scenes are included too, for `game:LoadScene`. |
| **WINDOW** | The window size when the game starts: 960 × 540, 1280 × 720, 1600 × 900 or 1920 × 1080 |
| **FULLSCREEN** | The game starts in fullscreen. Players can always switch with `F11`. |
| **ESC QUITS** | Esc closes the game. Turn it off when your scripts use Esc themselves, e.g. for a pause menu, and close the game with `game:Quit()`. |
| **FOLDER** | Where builds go. Empty = the `Builds` folder in the project. |
| **ALSO MAKE A .ZIP TO SEND** | Also packs the game into `<Name>-<version>.zip` next to the folder |

**BUILD** saves the scene, builds the game and shows where it went. **OPEN FOLDER** opens it, and **PLAY IT** starts the built game. The settings are kept in the project (`build.json`), so the next build only needs one click.

## What is in a build

```
Builds/
  Crystal Run/
    Crystal Run.exe          the game, with its icon and details
    Crystal Run_Data/
      game.json              name, author, version, start scene, window
      main.slc               every scene of the project
      tunnels.slc
      icon.png
      assets/                the project's models, textures and sounds
  Crystal Run-1.0.0.zip      the same folder, packed
```

Building again replaces the old build of the same game. The editor's own files (`project.slcproj`, the thumbnail, `build.json`) are not included.

## How the built game behaves

- It starts the start scene straight away, like **TEST**, in its own window with its name and icon.
- There are no editor keys: no rewind, no live code, and the key hints at the bottom are not shown.
- `print` output is not shown to the players.
- Esc closes the game (unless ESC QUITS is off). `game:Quit()` closes it from a script, for example from a QUIT button.
- Settings and saves are kept in the game's own folder, not the engine's:

| System | Folder |
|---|---|
| Windows | `%APPDATA%\<Author>\<Game name>` |
| Linux | `~/.config/<Author>/<Game name>` |

## A QUIT button

```slc
-- a Frame "Menu" in GUI with a TextButton "Quit" inside
gui.Menu.Quit.Clicked:Connect(function()
    game:Quit()
end)
```

In the editor, `game:Quit()` ends the TEST and goes back to the editor.

## Building without the editor

```
SLCEngine.exe --build "C:\Users\you\Documents\SLC Projects\Crystal Run"
```

builds the project with the settings in its `build.json` and writes what happened to `build.log` in the project. The exit code is 0 when the build worked.

## Notes

- A build is made with the engine you are running: a Windows engine makes a Windows game.
- The game's `.exe` is the engine's program with the game's name, icon and details. It finds its data by the folder name `<Name>_Data`, so keep the two together. Renaming the `.exe` is fine.

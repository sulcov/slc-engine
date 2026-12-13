# Testing: Test, Test here, rewind, live code

Testing is where you find out whether your game works. SLC Engine has a few tools for it that most engines don't.

| Key | Button | What it does |
|---|---|---|
| `F5` | **TEST** | Plays the game from the player start |
| `F6` | **TEST HERE** (the arrow next to TEST) | Plays the game with the player standing **where the editor camera is**, looking the same way |
| | **HOST GAME** / **JOIN GAME** (the arrow next to TEST) | Play together with others: see [Multiplayer](multiplayer.md) |
| `F1` | | **Rewind**: pauses the game and lets you go back in time |
| `F2` | | **Live code**: change scripts while the game keeps running |
| `Esc` | | Back to the editor |
| `F11` | | Fullscreen on / off (works in the editor too) |
| `Tab` (hold) | | Shows the key hints at the bottom again |

The key hints at the bottom (ESC = EDITOR, F1 = REWIND...) show for the first few seconds of a test and then fade out, so they don't cover your game's GUI. Hold `Tab` to see them again. In **SETTINGS** you can turn them off completely (**SHOW TEST HINTS**) and make every test start in fullscreen (**START TESTS IN FULLSCREEN**; the window comes back when the test ends). A game started with `--play` never shows them.

After a test, everything goes back to how it was in the editor, unless you **keep** what the test changed.

## Test here

Fly the editor camera to the part of the level you are working on and press `F6` (or click the arrow next to **TEST** in the top bar and choose **TEST HERE**). The player starts on the first solid floor under the camera, facing where the camera faces. No more running through the whole level to check one jump.

Scripts still start from the beginning, as in a normal test. `R` (restart) and falling off the map take the player back to the real player start.

## Rewind

During a test the engine records the world 30 times a second (the last 2 minutes). Press `F1` and the game **pauses**:

- A **timeline** appears at the bottom. Drag it to any moment and the world shows exactly what it looked like then: where everything was, its color, what the GUI said.
- **> REPLAY** plays it forward, **<< REPLAY** backwards, `Space` starts and stops, `Left` / `Right` step one frame.
- The **player** is shown as a see-through blue figure, with a yellow line where they were looking.
- Hold the **right mouse button** and use `W` `A` `S` `D` (`Q` / `E` down / up) to fly around and look from anywhere.
- **Click an object** to select it. Its name and position at that moment are shown in the top-right corner.
- The **script output** on the left shows what was printed up to that moment. The yellow marks on the timeline are the moments something was printed, so you can jump right to them.

When you're done:

| Button | |
|---|---|
| **BACK TO NOW** / **> GO ON** (`F1`) | Back to the newest moment, and then the game goes on where it was paused |
| **KEEP THIS MOMENT** | Ends the test and makes the world of that moment your editor scene |
| **KEEP SELECTED** | Ends the test and keeps only the selected object (with everything inside it) as it was at that moment |
| `Esc` | Ends the test (the usual "keep what the test changed" bar then appears, see below) |

Keeping can be undone with `Ctrl+Z`.

Rewind shows the past; it doesn't change it. When the game goes on, it goes on from the moment you paused (scripts keep their state).

### What is recorded

Position, rotation, size, color, visibility and parent of every object, the GUI's texts and layout, the lighting, the player's position and view, and the output. Objects created by scripts are recorded too, and objects destroyed later are still there in the past. Particles and sounds aren't recorded.

## Live code

Press `F2` during a test. A code editor opens on the right, and the game keeps running on the left.

- The tabs at the top are the scripts in the game. Click one to edit it.
- Change the code and press **APPLY** or `Ctrl+S`. The script's **new code runs at once**: everything the old version connected (events, timers) is stopped first, so nothing runs twice. Objects it already made stay.
- If the code has a syntax error, nothing is applied and the error is shown.
- **The changes stay** after the test: the script in the editor has the new code.
- `F2` or `Esc` closes the code editor and gives the keyboard back to the game.

While the code editor is open, the keyboard types code: the player doesn't move and scripts don't get the keys.

Tip: put the things you are tuning (speeds, colors, times) at the top of a script as `local` variables, change them in live code and apply. You see the result in a second.

## Keeping what a test changed

Moved some crates around in a test and like where they ended up? When the test ends, a bar at the bottom of the view says how many objects the test changed:

| Button | |
|---|---|
| **KEEP ALL** | The editor scene becomes the world as the test left it |
| **KEEP SELECTED** | Only the objects selected in the editor take their state from the test |
| **X** | Forget it |

The bar disappears after 20 seconds or when you start another test. `Ctrl+Z` undoes keeping.

Objects that only moved because of their **Spin**, **Bob** or **Collectible** behavior aren't counted and stay where you placed them in the editor. Objects that a script took out of the tree (`Parent = nil`) aren't kept.

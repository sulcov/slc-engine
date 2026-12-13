# Gameplay

Press `F5` or **Test** to test the scene in first person (`F6`, or the arrow next to TEST → **Test here**, starts where the editor camera is; see [Testing](testing.md)). Press `Esc` to stop. All changes made during play (collected crystals, moved objects) are thrown away, and the scene returns exactly to how it was in the editor.

## Player controls

| Input | Action |
|---|---|
| `W` `A` `S` `D` | Walk |
| Mouse | Look around |
| `Space` | Jump |
| `Shift` | Sprint |
| `C` or `Ctrl` | Crouch |
| `E` | Get in or out of a car. See [Vehicles](vehicles.md). |
| `F` | Flashlight on / off |
| `R` | Restart: back to the start, crystals reset |
| hold `Alt` | Free the mouse to click GUI buttons. See [GUI](gui.md#clicking-buttons-in-the-game). |

Scripts can react to any key and mouse button with [Controls](controls.md), and use F and R themselves with `Controls.DefaultKeys = false`.
| `Esc` | Back to the editor (or quit, in standalone mode) |
| `F1` | Rewind: pause and go back in time. See [Testing](testing.md#rewind). |
| `F2` | Live code: change scripts while the game runs |
| `F3` | The performance numbers. See [Performance](performance.md). |

If the window loses focus, the mouse is released. Click to continue.

## The player

| Value | Amount |
|---|---|
| Size | 0.6 m wide, 1.75 m tall, eyes at 1.62 m (1.0 m crouched) |
| Walk / sprint / crouch speed | 5 / 8.5 / 2.5 m/s |
| Jump | 7 m/s upwards (about 1.2 m high with the default gravity) |
| Gravity | Workspace **Gravity**, 20 m/s² by default |
| Step height | Climbs steps up to 0.55 m without jumping |
| Speeding up | About 0.15 s to walking speed, 0.3 s to sprinting speed; turning around takes a moment too |
| In the air | You keep the speed you jumped with and can steer a little |
| Late jump | A jump still works 0.12 s after walking off an edge |
| Early jump | Pressing jump up to 0.12 s before landing jumps as soon as you land |
| Landing | The camera dips a little after a fall |
| Ice and sand | On **Ice** the player slides and needs time to speed up or stop; **Sand** is slower to walk on |

The player starts at the **player start** (the green START object). Its **Rotation Y** sets the facing direction, shown in the editor by a green arrow. Without a player start, the player begins at (0, 2, 0).

Falling below −40 m respawns the player.

### Collisions

- The player collides with every **Solid** Part and MeshPart in Workspace, including invisible ones.
- Collisions use axis-aligned boxes. A rotated part collides as the box that encloses it.
- **Ramps** are walkable slopes. Rotate them around Y only.
- Spheres, cylinders and pyramids collide as their bounding box.
- Parts that aren't **Frozen** fall and can be pushed. See [Physics](physics.md).

## Behaviors

Every Part and MeshPart has a **Behavior** that runs in play mode:

| Behavior | What happens |
|---|---|
| **None** | Stays in place |
| **Spin** | Turns around its Y axis at 90° per second |
| **Bob** | Floats up and down by ±0.5 m |
| **Collectible** | Spins and bobs. Touching it collects it. The HUD shows `Crystals n/total`, and "ALL COLLECTED!" appears when all are taken. |
| **Lava (restart)** | Touching it sends the player back to the start |
| **Goal (win)** | Touching it shows "YOU WIN!" |

Behaviors only run for objects in Workspace.

For anything beyond these behaviors (doors, jump pads, timers, spawning), use a **Script**. See [Scripting with SLC](scripting.md).

## Standalone game

To run a scene as a game without the editor:

```
SLCEngine.exe --play level1.slc
```

The game starts immediately, without any key hints. `Esc` quits. Add `--fullscreen` to start in fullscreen:

```
SLCEngine.exe --play level1.slc --fullscreen
```

`F11` switches fullscreen in the game too, and scripts can set `game.Fullscreen` (for an option in your game's menu). You can create a Windows shortcut with this command line to give a level to friends: send them the exe, the `.slc` file and the `assets` folder.

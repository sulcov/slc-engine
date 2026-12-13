# Performance: big maps

SLC Engine is built to handle big maps with thousands of parts. This page explains what the engine does for you, how to see where the time goes, and what you can do to make a map faster.

## What the engine does

| | |
|---|---|
| Only what the camera sees | Objects outside the view (behind you, to the side, above) aren't drawn |
| Draw distance | Objects further away than **Workspace → Draw distance** aren't drawn (1000 m by default) |
| Tiny objects | An object smaller than about a pixel on the screen isn't drawn (a bin 300 m away) |
| Simpler shapes far away | Spheres and cylinders use simpler meshes when they are small on the screen (level of detail) |
| Batches | Objects with the same shape and texture are drawn together, in one draw call. 5000 parts are drawn in about 10 to 40 draw calls instead of 5000. |
| Static physics | Frozen parts are prepared for collisions once, and again only when one of them changes. A grid finds what is near a moving object, so it only checks those. |
| Saving and undo | The editor notices changes with a quick checksum instead of writing the whole scene every frame |

## Seeing where the time goes: F3

Press **F3** in the editor or in a test to show the performance numbers:

| Line | What it is |
|---|---|
| FPS and ms | Frames per second and the time of one frame |
| Objects drawn, skipped | How many objects were drawn in this frame and how many were skipped (outside the view, too far, too small) |
| Draw calls | How many batches were sent to the graphics card |
| Physics | Unfrozen objects and vehicles |
| Player | The player's movement and collisions |
| Scripts | All scripts together |
| Scene | Getting the objects ready to draw |
| Shadows | Drawing the shadow maps (sun and lamps) |
| Draw | Drawing the objects |
| Post | The camera picture: bloom, reflections, bounce light, sun rays, ambient occlusion |
| UI | The editor panels, or the GUI and the HUD in a test |

Press **F3** again to hide them.

## Tips for big maps

- **Lower the draw distance** for maps with many objects: select **Workspace** and change **View m** under **Performance** (for example 400). Add a little **fog** in Lighting so far objects fade out instead of popping in.
- **Keep the scenery frozen.** Only unfrozen objects are simulated. Thousands of frozen parts cost almost nothing in physics.
- **Reuse textures.** Objects with the same texture (or no texture) can be drawn in one batch.
- **Shadows** draw the scene again from the sun (and from up to 4 lamps). If the numbers show a lot of time in **Shadows**, turn off **Shadow** on small objects (Properties) or turn lamp shadows off.
- **The camera picture** (Post) depends on the window size and the graphics card, not on the number of parts. On a slow graphics card, lower **Bounce light**, **Sun rays** or **Reflections** in Lighting, or choose **Graphics: Low** in the settings.

## Measuring a scene: --bench

From a command line, the engine can time a scene by itself:

```
SLCEngine.exe --bench "C:\path\to\project\main.slc" 1600 900
```

It loads the scene, draws it in the editor and in a test (walking forward), and prints the time per frame and per part (the same parts as F3). The size at the end is optional.

## Scripts

| | |
|---|---|
| `workspace.DrawDistance` | Number, meters (50 to 5000). Objects further away aren't drawn. |

```slc
-- a foggy level: see less far, draw less
game.Lighting.FogDensity = 0.02
workspace.DrawDistance = 250
```

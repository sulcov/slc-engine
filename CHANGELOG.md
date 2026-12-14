# Changelog

All notable changes to **SLC Engine** are documented here.

The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and the project uses [Semantic Versioning](https://semver.org/).

## [Unreleased]

Nothing yet.

## [0.21.1] - 2026-12-14

### Changed
- Large maps run faster. The Explorer, GUI, scripts and vehicles now use an index to find children and descendants.
- Physics updates only the static collision shapes that changed. Walking into a wall takes fewer collision checks.
- Rewind uses less memory on large maps by storing changes relative to the first recorded state of each object.
- The editor spends less time checking for changes while testing and when returning from a test.
- `--bench` reports median, 95th percentile and maximum frame times, plus script errors.

### Fixed
- Resting objects fall again when the platform underneath them is removed.

## [0.21.0] - 2026-12-14

Fixes and gaps found while building games with the MCP tools. 🔧

### ✨ Added
- **Turning Models**: `Model.Rotation` turns everything inside around the pivot as one piece, and `obj:PivotTo(position, rotation)` moves and turns in one go. An unfrozen Model or a car keeps its `Rotation` up to date as it moves.
- `Model.Velocity` for unfrozen Models and cars.
- `obj.Exists`: `false` once an object is destroyed, and the only property you can read on a destroyed object. Lists of objects can skip the destroyed ones.
- `try(fn, ...)`: an error inside `fn` doesn't stop the script. It gives `{ok = true, value = ...}` or `{ok = false, error = "..."}`.
- `math.asin`, `math.acos`, `math.atan` (with one or two values), `math.exp`, `math.log`, `math.pow` and `math.sign`.
- **TextTransparency** for text in the GUI (Properties, scripts, MCP): fade text in and out.
- `Script.Source` can be set: the script starts again with the new code from the next frame.
- `DataSave` works in commands and in the MCP `run_slc` tool.
- Docs: the starting position and size of new GUI elements, and which way rotations turn (a positive Y turns clockwise seen from above, like a compass).

### 🐛 Fixed
- **MCP `play_test`** stopped showing script output after a few runs (the Output keeps its last 500 lines, and the count went wrong once it was full).
- `play_test` now lists **every message** shown, also several in one frame, and its picture shows the **HUD** (GUI, messages, the speedometer) from the camera the player really sees, also the chase camera in a car. It says when the player is driving.
- **Several messages at once**: `message()` called by several scripts in the same frame showed only the last one. Up to 4 are now shown under each other.
- **Moving a car while it's driven** (moving its parts, `PivotTo`, `Rotation`) made it fall through the road. The car now follows to the new place and keeps driving.
- **Setting `Velocity` on one part** of an unfrozen Model didn't move the Model. Now the whole Model gets it.
- The speedometer covered the key hints at the bottom of the screen, and its engine bar covered the gear number.
- The built-in messages ("You win!", "All collected!"...) are in normal case.

## [0.20.0] - 2026-12-13

Much faster big maps, and fixes. ⚡

### ⚡ Faster
- **Big maps run many times faster.** In a city map with 5100 parts, the work the engine does every frame (besides the graphics card's) dropped from over 100 ms to a few ms.
- **Batched drawing**: objects with the same shape and texture are drawn together. 5000 parts take about 10 to 40 draw calls instead of 5000.
- **Only what the camera sees is drawn**: objects outside the view, beyond the draw distance, or smaller than a pixel are skipped.
- **Level of detail**: spheres and cylinders use simpler meshes when they are small on the screen.
- **Draw distance**: a new **Workspace** setting (**View m**, 1000 m by default) and `workspace.DrawDistance` for scripts.
- **Finding objects is instant**: the scene keeps an index by id. Before, every look-up searched the whole scene, so big scenes slowed down everything (scripts, physics, the Explorer, vehicles).
- **Physics** prepares the frozen world once and keeps it until something in it changes, and a grid finds what is near a moving object. Physics in the test map went from 13 ms to 0.3 ms per frame.
- **The editor** no longer writes the whole scene every frame to check for changes (for undo and the unsaved marker): a quick checksum tells when something changed.
- The **Explorer** builds its tree once per frame instead of searching the scene for every row.

### ✨ Added
- **F3** shows the performance numbers in the editor and in a test: FPS, objects drawn and skipped, draw calls, and the time spent in physics, the player, scripts, shadows, drawing, the camera picture and the UI.
- **Transparency** for parts and mesh parts (Properties, scripts and MCP): 0 = solid, 1 = invisible. Glass starts at 0.7; lower it for tinted glass. Very see-through objects (0.5 or more) cast no shadow.
- `SLCEngine.exe --bench scene.slc [width height]` times a scene in the editor and in a test.
- New docs page: **Performance**.

### 🐛 Fixed
- **Bounce light** could leave black squares on walls and in the sky (one bad pixel spread by the blur). Bad values are now filtered out, in the bounce light and in bloom.
- **Glass** hid other see-through objects behind it. See-through objects no longer block each other.
- **Metal** had a blotchy pattern on big surfaces that looked like rust. It now has fine brushed lines that fade out with distance.
- `car.Throttle`, `Steer`, `Brake` and `Handbrake` can be read, not only set. Setting one no longer resets the others, and setting them before the car first moves works too.
- `get_object` (MCP) shows a Model's **Frozen** and **IsVehicle**, and all handling values of a vehicle.

## [0.19.0] - 2026-12-13

Real physics: objects that tip over and roll, cars you can drive, and movement with weight. 🚗💨

### ✨ Added
- **Rigid body physics.** Unfrozen objects now turn, tip over, roll and knock each other over. Cubes, ramps, pyramids and cylinders collide with their real (rotated) shape and spheres roll. Stacks and pyramids of crates stand until something hits them.
- **Materials matter**: every material has a density, friction and bounce. **Mass** is in kg (a 1 m wooden crate weighs 600 kg, a metal one 7800 kg), ice slides, plastic bounces.
- **Unfrozen Models** move as one rigid body: build a cart, a seesaw or a wrecking ball from several parts.
- **Vehicles.** Walk up to a car and press **E** to drive: W / S gas and brake (hold S to reverse), A / D steer, **Space** handbrake, **E** to get out. A chase camera follows the car (the mouse looks around, then it swings back) and a speedometer shows km/h, the gear, the engine speed and skids.
  - Every wheel is a spring with a damper: the car **leans** in corners, the nose **dips** when braking and the car **squats** when speeding up.
  - Tires with a **slip angle** grip curve, more grip under more weight and a **friction circle** (brake hard in a corner and you run wide). Drifts with the handbrake.
  - Surfaces: best grip on concrete, less on grass, sand slows you down, ice is slippery.
  - An automatic gearbox, air drag and downforce.
  - Two driving models: **Normal** (easy: gentler steering at speed, the car straightens itself and doesn't roll over easily) and **Simulation** (no help).
  - Every handling value can be changed in Properties (**Vehicle**, **Tires**, **Suspension**) and by scripts.
- **Any Model can be a vehicle**: name the wheels "Wheel…", tick **Vehicle** in Properties.
- **Scripts**: `car.Speed`, `Gear`, `RPM`, `Skidding`, `Driver`, all handling values, `DrivingModel`, `Throttle`, `Steer`, `Brake`, `Handbrake` (to drive a car from a script), `car:Enter()`, `car:Exit()`, and the `Entered` and `Exited` events. `Frozen` and `IsVehicle` on Models.
- **The INSERT window** has a **Vehicles and physics** category: **Car**, **Physics crate** and **Ball**.
- **The PHSX Test template**: a playground for everything new. Two cars on an oval race track with a jump, cones and a wall of crates; concrete, sand and ice to drive on; a crate pyramid and balls on a slope; and a parkour course with stairs, gaps, a beam, a moving platform and a tower with a goal. Also in the MCP `create_project` tool (`"physics"`).
- New docs page: **Vehicles**. The **Physics** page is rewritten.

### 🔄 Changed
- **Player movement has weight**: the player speeds up and slows down smoothly instead of instantly, keeps the jump's speed in the air (with a little air control), slides on ice and walks slower on sand.
- **Late and early jumps**: a jump still works for a moment after walking off an edge, and a jump pressed just before landing happens on landing.
- The camera dips a little after a landing.
- `ApplyImpulse` is a real impulse in kg·m/s (it adds `impulse / Mass` to the velocity, with Mass in kg). Multiply by `part.Mass` to change the speed by an exact amount.
- The key hints, the crystal counter and the "The test changed…" bar are in normal case.

## [0.18.2] - 2026-12-13

### 🐛 Fixed
- **Freeze** shows **Frozen** for a selected Model or Folder whose parts are all frozen (before, it only looked at selected parts).
- At the bottom of Properties, **Duplicate** and **Delete** were hidden under the status bar for some objects; Properties now scrolls far enough.
- The last texts in capitals (dialogs, the launcher, the animator, descriptions) are in normal case too.

## [0.18.1] - 2026-12-13

### 🔄 Changed
- The view cube is half the size, so it takes less of the view.
- Only the sides that face the camera show their names (thin sides were too small to read). Every visible side can still be clicked.

## [0.18.0] - 2026-12-13

A new editor look: an INSERT window, a color picker, a top bar with icons, new Explorer icons and a view cube. 🎨

### ✨ Added
- **The view cube** in the corner of the 3D view, with the X, Y and Z axes. Click a side (Front, Back, Left, Right, Top, Bottom) and the camera turns smoothly to look at the scene from that side.
- **New Explorer icons**: a globe for Workspace, a bulb for Lighting and lights, a box for GameStorage, a screen for GUI, a folder, colorful shapes for Models, the part's own shape and color for parts, a page for scripts (purple for module scripts), a speaker for sounds, and more. The INSERT window uses the same icons.
- **The INSERT window**: right-click a row in the Explorer and point at **INSERT**, or click **+ INSERT** in the top bar. Every kind of object is there in categories (Parts, Gameplay, Light and effects, Organize, Scripts and animation, Sound, GUI), with a **search** field and **FREQUENTLY USED** at the top.
- **SPOT LIGHT** and **MODULE SCRIPT** can be inserted directly.
- **A color picker** for every color: a saturation and brightness square, a hue bar, a **Hex** field (`#1E90FF`) and quick colors. It replaces the R G B sliders.
- **A new top bar** with icons: **File** (new, open, save, the scene name, settings, build, back to the projects), **Insert**, **Import**, **Move**, **Rotate**, **Scale**, **Snap**, **Group** with a menu (as Model / as Folder / Ungroup), **Freeze** (an ice cube: freezes or unfreezes the selected parts), **Undo**, **Redo**, **Build** and **Test**.

### 🔄 Changed
- The Insert panel on the left is gone: the 3D view is wider.
- The right-click menu has one **INSERT** item that opens the window to the side, instead of a long list.
- The editor's text is in normal case ("Move to Workspace" instead of "MOVE TO WORKSPACE"), and menus show their shortcuts on the right.
- The top bar is taller; NEW, SAVE, OPEN, SETTINGS and the file name moved into the **File** menu.

### 🐛 Fixed
- Folded Models and Folders in the Explorer stay folded: the Explorer remembers them per scene (in `slc_explorer.ini`), also after closing and opening the project.

## [0.17.0] - 2026-12-13

Build your game: a finished program with its own name, icon and author, ready to send. 📦

### ✨ Added
- **BUILD** in the top bar opens the build window:
  - **game name, author, version and description**, shown in the program's details on Windows (Properties > Details);
  - an **icon** from your assets, used for the `.exe`, the window and the taskbar;
  - **start scene, window size, fullscreen** and **Esc quits**;
  - the output folder and **a zip to send**;
  - **OPEN FOLDER** and **PLAY IT** after the build.
- A build is `<Name>.exe` with a `<Name>_Data` folder (scenes, assets, `game.json`), like other engines make it.
- A built game starts straight into the game, keeps its settings and saves in its own folder (`%APPDATA%\<Author>\<Game>`), and doesn't show `print` output or editor keys.
- `game:Quit()` closes a built game (in the editor it ends the TEST).
- `SLCEngine.exe --build <project folder>` builds from the command line.
- SLC Engine has its own icon.
- New documentation page: [Building your game](docs/building.md).

## [0.16.0] - 2026-12-13

Light and shadow: soft cascaded sun shadows, lamps and spot lights with shadows, sun rays and bounced light. 🌅

### ✨ Added
- **Spot lights**: a light's **TYPE** can be POINT or **SPOT**, a cone with an adjustable **ANGLE**. Rotate it to aim it; the editor shows its cone.
- **Shadows from lights**: every light has **CASTS SHADOWS**, and the 4 closest ones have real shadows. Point lights cast them in all directions.
- **Sun rays**: beams of light when you look towards the sun past objects (`SunRays`).
- **Bounce light**: light bounces off surfaces onto others, so a red wall tints the floor next to it (`BounceLight`).
- **Contact shadows**: small sharp shadows where objects touch (`ContactShadows`).
- **Shadow softness**: from sharp to cloudy-day soft (`ShadowSoftness`).
- Scripts: `Light.Type`, `Angle`, `Rotation`, `Direction` and `Shadows`.
- The Graphics page explains which effects work like ray tracing.

### 🔄 Changed
- **Sun shadows** are much sharper close to the camera and now reach about 200 m. They use 4 cascades that blend into each other, with soft, noise-free edges.
- Shadows no longer have "acne" stripes on surfaces facing away from the sun.
- The Sunset preset has sun rays; the Fog preset has soft shadows.

## [0.15.1] - 2026-12-13

### 🐛 Fixed
- **RESTART NOW** failed with "Can't rename the running engine" while Claude was connected. An older copy of the engine was still running as the MCP server, so it couldn't be replaced. The update now moves the running engine aside under a new name, and later starts clean up every old copy that has closed.

## [0.15.0] - 2026-12-13

A new look: physically based materials and a real camera picture. ✨

### ✨ Added
- **Materials** for every Part and MeshPart:
  - Plastic, Metal, Wood, Stone, Concrete, Brick, Glass, Fabric, Neon, Ice, Grass and Sand;
  - each one has its own fine surface pattern that never repeats and needs no texture;
  - **Roughness** (mirror to matte) and **Metalness** for full control, e.g. gold, chrome or wet stone.
- **Normal maps**: `NormalMap` makes a flat surface look bumpy, using images from texture websites or Blender.
- **Physically based lighting**: shiny surfaces reflect the sky, metal takes the color of its highlight, and highlights stay sharp or blur with roughness.
- **The camera picture** in Lighting (CAMERA PICTURE section, also for scripts):
  - `Exposure`, `Bloom` (glow around bright things), `SoftCorners` (ambient occlusion) and `Reflections` (shiny floors reflect the scene);
  - `Contrast`, `Saturation`, `Warmth` and `Vignette` for color grading.
- Smoother edges (anti-aliasing) and film-like tone mapping, so bright light no longer clips to flat white.
- **SETTINGS > GRAPHICS > HIGH QUALITY** turns the camera effects off on slow graphics cards.
- New documentation page: [Graphics](docs/graphics.md).

### 🔄 Changed
- Lighting is calculated in HDR with correct colors (linear light), so scenes look more natural.
- The Day, Sunset, Night and Fog presets also set the camera picture: Sunset is warmer with more bloom, Night is colder and brighter.
- The default scene uses materials: grass ground, wooden crates, a concrete platform and a metal sphere.

## [0.14.1] - 2026-12-13

### ✨ Added
- **SETTINGS > TESTING**, shared by the launcher and the editor:
  - **START TESTS IN FULLSCREEN**: the window comes back when the test ends;
  - **SHOW TEST HINTS** turns the key hints at the bottom of a test on or off.
- `game.Fullscreen` for scripts, e.g. a fullscreen option in your game's menu.
- `--fullscreen` for a standalone game: `SLCEngine.exe --play map.slc --fullscreen`.

### 🔄 Changed
- The key hints (ESC = EDITOR, F1 = REWIND...) show for the first few seconds of a test and then fade out, so they don't cover your GUI. Hold `Tab` to see them again.
- A game started with `--play` doesn't show the hints at all.
- `F11` (fullscreen) is now listed on the Testing and Gameplay pages too.

## [0.14.0] - 2026-12-13

A toolkit for bigger games: camera control, scripts that work together, a much better GUI, new fonts and several scenes. 🧰

### ✨ Added
- **Camera** (`Camera`, `game.Camera`, `workspace.Camera`):
  - `Mode` = `"FirstPerson"` or `"Fixed"`, plus `Position`, `LookDirection`, `FieldOfView` and `:LookAt(point)`;
  - a Fixed camera frees the mouse cursor, so the GUI and the world can be clicked.
- **Turning the player**: `game.Player:LookAt(point)`, and `Player.LookDirection` can now be set.
- **Scripts working together:**
  - `shared`, one map that every script sees;
  - `Signal()` with `:Connect` and `:Fire`, for your own events;
  - **Module** scripts with `require(module)`, which run once and give everyone the same value.
- **Mouse on every GUI element**: `MouseDown`, `MouseUp`, `MouseEnter`, `MouseLeave`, `RightClicked`, and `Clicked` on Frames, labels and images too.
- **GUI layout:**
  - `ZIndex` decides what is on top;
  - `Rotation` turns an element and everything inside it;
  - `MousePassThrough` lets the mouse through, for drag and drop.
- **TextBox**: a field the player types into, with `PlaceholderText`, `NumbersOnly`, `TextChanged`, `Submitted` (Enter), `:Focus()` and `:Release()`.
- **Cutting off and scrolling**: `ClipChildren`, and `Scrollable` with the mouse wheel, `ScrollY` and `ScrollHeight`.
- **Fonts**: besides Pixel, text can use **Sans**, **Bold**, **Mono** and **Title**. They are smooth at any size and have Czech and other European letters. `TextSize` can now be a decimal number for them, like 2.5.
- **Scenes**: `game:LoadScene(name, startAt)` switches to another scene of the project during a test. `shared` and DataSave are kept. Also `game.SceneName`.
- `new()` can create a TextBox and an Animation.
- New documentation page: [Camera, scenes and scripts working together](docs/game-toolkit.md). The GUI page has drag and drop, scrolling, typing and fonts.

### 🔄 Changed
- `Esc` while typing in a TextBox stops the typing, not the test.
- While the player types, the keys don't move them and don't reach `Controls`.

## [0.13.1] - 2026-12-12

### 🐛 Fixed
- **Claude could connect but never got an answer on Windows.** The MCP server closed its own reply channel (stdout) at start, so every answer was lost without a word. It now keeps its own copy, and if writing an answer ever fails, the reason goes to the log (stderr).

## [0.13.0] - 2026-12-12

Play together! Multiplayer hosted by a player, with no server needed. 🎮

### ✨ Added
- **HOST GAME** in the TEST menu: the test starts and others can join. The top of the screen shows the game's **code**.
- **JOIN GAME**: join with the code or an address, or pick a game from **GAMES ON YOUR NETWORK**. The host's world is downloaded, and your own scene comes back when the game ends.
- Players see each other as figures with their names, moving smoothly, 20 updates a second. The Output says who joins and who leaves.
- Scripting: the **Multiplayer** object with `Active`, `IsHost`, `MyName`, `Players`, `Count`, `Code`, `:Send(name, value)`, `:PositionOf(name)` and the events `Received`, `PlayerJoined` and `PlayerLeft`. Messages are sent again until they arrive.
- **Multiplayer Test** project template: shared gems, a scoreboard and a lift, with a script to learn from. Claude can create it too (`create_project` with `template: multiplayer`).
- Your player name is saved in `settings.json`.
- New documentation page: [Multiplayer](docs/multiplayer.md).

### 🔄 Changed
- The new project window has three templates: **BASEPLATE**, **DEMO** and **MULTIPLAYER**.

## [0.12.0] - 2026-12-12

Things move now: an animator in the editor, and animations straight from Blender. 🎬

### ✨ Added
- **Animation** object: put it in a part or a Model and it moves it and everything inside it. It has **Length**, **Speed** (negative = backwards), **Looped** and **Autoplay**.
- **Animator** under the view:
  - a timeline with a row per moved object;
  - move, turn or scale objects and each change becomes a **key** at the playhead;
  - **+ KEY** / **- KEY**, and **EASE** per key (**SMOOTH**, **LINEAR** or **JUMP**);
  - **> PLAY** preview, scrubbing that snaps to keys, and `Ctrl+Z` for keys.
- **glTF import** (`.glb` / `.gltf`), the format Blender exports:
  - every object becomes a MeshPart in a new Model, keeping its origin, size, material color and texture;
  - every animation becomes an Animation, with parents and children worked out;
  - a steady movement is stored as just a few keys.
- Scripting: `anim:Play()`, `:Pause()`, `:Resume()`, `:Stop()`, `anim.Time`, `anim.Playing`, `anim.Speed` and the `anim.Finished` event.
- Claude (MCP) sees Animations in the scene with their length and keys.
- New documentation page: [Animation](docs/animation.md).

### 🔄 Changed
- After a test, objects moved by animations are not offered by **KEEP CHANGES**.

### Known limits
- Bone (armature) animation and shape keys from Blender are not supported yet. The mesh comes in at its rest pose and the Output says so.

## [0.11.0] - 2026-12-12

Make the engine yours: themes and a theme designer. 🎨

### ✨ Added
- **SETTINGS** in the launcher sidebar and in the editor top bar. Both share the same settings.
- **Themes**: pick one of nine ready-made themes, each with a small preview:
  - **SLC DARK** (the look so far), **LIGHT**, **MIDNIGHT**, **FOREST**, **SUNSET**, **OCEAN**, **CANDY**, **TERMINAL** and **CONTRAST**.
- **Theme designer**: a **CUSTOM** theme with red, green and blue sliders for each of its 11 colors. **START FROM** + **COPY IT** begins from any ready-made theme.
- Everything is saved at once in `settings.json`, with colors as `#RRGGBB`, so it can be edited by hand.
- New documentation page: [Settings and themes](docs/settings.md).

### 🔄 Changed
- Text on colored buttons and selected rows turns white or black, whichever reads better.
- The code editor picks deeper syntax colors on light themes.
- Project cards, the update banner, the output panel and the Claude light follow the theme.

## [0.10.1] - 2026-12-12

### 🔄 Changed
- **TEST HERE** moved into a menu: the small arrow next to **TEST** opens it (`F6` still works).
- The **AI light** is always shown: **green** when Claude is connected, **pulsing green** while it works, **red** when it isn't connected. A lost connection also shows *CLAUDE DISCONNECTED* in red in the view, and the launcher shows a red *AI NOT CONNECTED*.
- The engine, its docs and its comments no longer describe themselves by comparing with other engines or languages. The scripting guide's last chapter is now *Good to know*, and code examples are marked as `slc`.

### 🐛 Fixed
- The hint at the bottom of the live code editor no longer runs off the edge.

## [0.10.0] - 2026-12-12

Testing gets superpowers: rewind time, change code while the game runs, and keep what a test did. 🕹️

### ✨ Added
- **TEST HERE** (`F6`): the test starts with the player standing under the editor camera, looking the same way.
- **Rewind** (`F1` during a test): the game pauses and a **timeline** lets you go back to any moment of the last 2 minutes.
  - Replay forwards or backwards, step frame by frame, fly around freely.
  - The player is shown as a see-through figure; click objects to see where they were.
  - The output up to that moment, with marks on the timeline where something was printed.
  - **KEEP THIS MOMENT** / **KEEP SELECTED** turn the world (or one object) of that moment into your editor scene.
  - **> GO ON** continues the game.
- **Live code** (`F2` during a test): edit scripts next to the running game; **APPLY** / `Ctrl+S` runs the new code at once, without running anything twice. The change stays after the test.
- **Keep changes**: after a test, a bar shows how many objects the test changed, with **KEEP ALL** and **KEEP SELECTED**.
- **Claude light**: when Claude is connected through MCP, the editor shows **AI** in the top bar and a badge in the view; it turns orange and shows Claude's latest action while it is building in your project. The launcher shows it too.
- More function keys (`F1`, `F3`, `F6`–`F8`).
- New documentation page: [Testing](docs/testing.md).

### 🔄 Changed
- **PLAY is now TEST** in the editor, the window title and the docs.
- The code editor clears an old error from the game when its text is replaced.
- The automatic test covers Test here, rewind, live code, keeping changes and the Claude light (147 checks).

## [0.9.0] - 2026-12-12

Effects, keyboard and mouse in scripts, and games that remember. ✨

### ✨ Added
- **VFX maker** and the new **Effect** class: particles for fire, smoke, sparks, magic, snow, rain, explosions, fountains, dust and sparkles.
  - **10 presets** in one click, then every setting by hand: rate, burst, limit, start area, life, speed, direction, spread, gravity, drag, size, opacity and color from start to end, soft / square / spark shapes, glow.
  - A **live preview** in the editor while you change it, and **> EMIT NOW**.
  - An effect placed on a part moves with the part in the game.
  - Scripts: every setting, `effect:Emit(count)`, `effect:Clear()`, `effect.Preset = "Fire"`.
- **Controls**: keyboard and mouse in scripts.
  - Events `Controls.KeyPress`, `KeyRelease`, `MousePress`, `MouseRelease`, `Scroll`.
  - `Controls:IsDown("E")`, `Controls:IsMouseDown("Left")`, `MousePosition`, `MouseMove`.
  - `Controls.Target`, `TargetPoint` and `TargetDistance`: what the crosshair (or the free mouse) points at.
  - `Controls.DefaultKeys = false` gives F and R to the game.
- **DataSave**: the game remembers values between plays (`Set`, `Get`, `Has`, `Remove`, `Add`, `Keys`, `Clear`), including lists, maps, vectors and colors. One file per game in the settings folder; Workspace in the editor shows what is saved and can clear it.
- MCP: Claude can build effects, press mouse buttons in play-tests, and its play-tests use a temporary DataSave. Screenshots let effects run for a moment first.
- New documentation pages: [VFX maker](docs/vfx.md), [Controls](docs/controls.md) and [DataSave](docs/datasave.md).

### 🔄 Changed
- New engine features get their own names (Controls, DataSave, Effect…) instead of copying other engines.
- The automatic test covers effects, Controls and DataSave (130 checks).

## [0.8.0] - 2026-12-12

Claude can build in the engine: a built-in MCP server. 🤖

### ✨ Added
- **MCP server**: `SLCEngine.exe --mcp` lets Claude (or any MCP client) work in your projects:
  - look at the scene (`get_scene`, `get_object`) and read the whole documentation, which is now built into the engine
  - build: add, change, copy and delete objects, with the same property names as SLC scripts; change Lighting and Workspace
  - `run_slc`: run SLC code once, like a command bar, to build many objects with a loop (nothing changes if it fails)
  - **screenshots** of the scene (overview, player view or any camera), with the GUI on top
  - **play-tests**: play the game invisibly for a few seconds, holding keys and clicking buttons, and get the script output, errors, messages, sounds, the player's position and a picture of the player's view
  - projects and scenes: list, open, create; assets: list and import; undo
- **CLAUDE (AI)** page in the launcher: **CONNECT** adds SLC Engine to the Claude desktop app in one click (keeping the rest of its settings, with a backup), plus the command for Claude Code and the JSON to paste by hand.
- **Live reload**: when another program (like Claude) changes the open scene file, the editor loads it automatically, and `Ctrl+Z` takes it back. Unsaved work in the editor is never replaced; you get a warning instead.
- **MP3** sounds (through dr_mp3), next to WAV and OGG.
- New documentation page: [Building with Claude (MCP)](docs/mcp.md).

### 🔄 Changed
- Project pictures in the launcher are drawn off-screen, so they also work when the window is hidden or covered.
- The automatic test also covers the Claude page, JSON and live reload (117 checks), and the MCP server was tested end to end with an MCP client.

## [0.7.0] - 2026-12-12

Sound, physics and GUI: games can now make noise, things can fall over, and there is a screen on top of the world. 🔊

### ✨ Added
- **Sound** objects:
  - Plays **WAV** (8/16/24/32-bit, float) and **OGG Vorbis** files, imported like models and images (`assets/sounds/`).
  - **3D sound**: a Sound inside a part comes from that part. It gets quieter with distance (**Range**) and is louder in the ear facing it. Elsewhere it is heard the same everywhere (music, interface).
  - **Volume**, **Pitch**, **Looped**, **Autoplay** (starts with the game).
  - **> PREVIEW** in Properties and **PLAY SOUND** in the right-click menu to listen in the editor.
  - Scripts: `:Play()`, `:Stop()`, `:Pause()`, `:Resume()`, `Playing`, `TimePosition`, `TimeLength`, and the **`Ended`** event.
  - Own mixer (up to 128 sounds at once, with a soft limiter) playing through the standard Windows sound output.
- **Frozen** for Parts and MeshParts (Properties → Physics). **Unfrozen** objects **fall**, **land**, **stack**, **slide** with friction, rest on ramps, and the **player can push** them (heavy ones move slower). Resting objects sleep until something touches them.
  - Scripts: `part.Frozen`, `part.Velocity`, `part.Mass`, `part:ApplyImpulse(vector)`.
- **GUI** service with four new classes:
  - **Frame**, **TextLabel**, **TextButton** and **ImageLabel**.
  - Position and size in **pixels plus a percentage of the parent**, with an **AnchorPoint**, so a layout fits any window size. **PLACE** buttons snap an element to a corner, an edge or the middle.
  - Elements nest inside Frames. Background color and opacity, borders, text color, size and alignment, word wrap, images with a tint.
  - Shown in the editor view, where you **click and drag** them to move them.
  - Buttons light up under the mouse. In the game, **hold `Alt`** (or set `game.Player.MouseFree = true` in a script) to use the mouse.
  - Scripts: the `gui` shortcut, `button.Clicked`, every property, `AbsolutePosition` / `AbsoluteSize`, and `new("TextLabel")` etc.
- Insert buttons **SOUND**, **FRAME**, **LABEL**, **BUTTON**, **IMAGE**, and matching right-click menu items.
- Scripts inside **GUI** run too.
- New documentation pages: [Sound](docs/sound.md), [Physics](docs/physics.md) and [GUI](docs/gui.md). The scripting reference, object reference and scene format are updated.

### 🔄 Changed
- Scene files are now version **3** (new keys for sounds, GUI and `frozen`). Older scenes load unchanged, with everything frozen as before.
- The **Spare Crate** in the demo scene is unfrozen, so it falls when the Welcome script brings it into the world.
- The automatic test covers sounds, physics and the GUI (110 checks in total).

## [0.6.0] - 2026-12-12

The launcher update: a start screen for all your games, and an engine that updates itself. 🚀

### ✨ Added
- **Launcher**, the new start screen of `SLCEngine.exe`:
  - **Project cards** with a picture of the scene, the name and when it was last edited (`TODAY 17:30`, `YESTERDAY`, `3 DAYS AGO`…). The most recent project comes first.
  - **Search** projects by name.
  - **Right-click menu**: Open, Show in folder, Remove from list (the files stay on disk).
  - Double-click a card to open the project.
- **Projects**: every game is its own folder in `Documents\SLC Projects` with a `project.slcproj` file, its scenes, its `assets/` and its own panel layout. Several games can be in progress at the same time and you can come back to any of them.
- **+ NEW PROJECT** with two templates: **Baseplate** (a large floor and a player start) and **Demo** (the sample level with the Welcome script).
- **OPEN...** opens any project or `.slc` scene from disk. Folders from older versions become projects automatically.
- **Automatic updates**: the launcher checks [GitHub Releases](https://github.com/sulcov/slc-engine/releases) at start, shows a banner when a newer version is out, downloads it with a progress bar, checks the download, swaps the exe and restarts into the new version. The old exe is cleaned up on the next start.
- **What's New** page with the release notes of the newest version and a link to the release page.
- **< HOME** button in the editor to return to the launcher.
- **"Unsaved changes" prompt** (Save / Don't save / Cancel) when going home or closing the window with unsaved changes. It used to close without asking.
- **Thumbnails**: every save takes a 320×180 picture of the scene, drawn like the game (no grid or gizmos), for the project card.
- The window title shows the project name and `*` for unsaved changes.
- `--project <folder>` command-line option opens a project straight in the editor.
- New documentation page: [Launcher, projects and updates](docs/launcher.md).

### 🔄 Changed
- `SLCEngine.exe` starts in the launcher instead of opening `scene.slc` next to the exe. The first time 0.6 starts, scenes found next to the exe become your first project, so nothing is lost.
- Scenes, assets and textures are now relative to the open project's folder.
- The automatic test also covers the launcher, projects, the save prompt and the update check (85 checks in total).

## [0.5.0] - 2026-12-12

The scripting update: **SLC**, a programming language made for the engine, with a code editor built in. 📜

### ✨ Added
- **The SLC language**, written from scratch: numbers, text, booleans, lists `[1, 2]`, maps `{a = 1}`, functions and closures, `if` / `elseif` / `else`, `while`, numeric and `for ... in` loops, `break`, `continue`, `+=`-style operators, methods on text, lists and maps, `math`, vectors and colors.
- **Script** objects. Insert them like any other object. Every enabled Script in Workspace runs when you press Play.
- **Game API**:
  - `game.Workspace`, `game.Lighting`, `game.GameStorage`, `game.Player`, and `workspace` / `script` shortcuts
  - children by name (`workspace.Crates["Crate 1"]`), `FindFirstChild`, `GetChildren`, `GetDescendants`, `IsA`
  - `Clone()`, `Destroy()`, setting `Parent` (spawn things from GameStorage), `new("Part")`, `PivotTo` / `GetPivot`, `LookAt`
  - every property from the Properties panel: Position, Rotation, Size, Color, Visible, Solid, Texture, Behavior, Brightness, Range, Gravity, Lighting values…
  - events `part.Touched` and `game.Update` with `:Connect` / `:Disconnect`
  - timers `after(seconds, fn)` and `every(seconds, fn)` with `:Stop()`
  - `print()`, `message()` (big text on screen), `time()`
  - the player: Position (teleport), Velocity (launch), WalkSpeed, SprintSpeed, JumpPower, LookDirection, `Respawn()`
- **Built-in code editor** that opens in a tab above the viewport (double-click a Script): syntax highlighting, line numbers, auto-indent (in after `then` / `do` / `function`, out when you type `end` / `else`), mouse and keyboard selection, `Ctrl+C` / `X` / `V`, undo / redo, `Tab` / `Shift+Tab` indenting, word jumps, line duplication.
- **Live syntax check** while typing, with the error line highlighted. Properties shows it too.
- **Output** window under the viewport for `print()` and errors (`Script:line: message`). Click an error to jump to the line. Resizable and foldable. In play mode the newest lines also appear on screen.
- Friendly error messages, e.g. *"'scroe' is not defined (a typo…?)"*, *"use '..' to join text"*, *"expected 'end' to close 'if' at line 4"*.
- Protection against endless loops and runaway recursion: the script stops with an error instead of freezing the engine.
- **Lowercase letters** and more symbols (`{ } ^ ~ \ @ $`) in the engine font. Names now show as you typed them.
- The demo scene has a **Welcome** script: the sphere changes color, and stepping on the platform brings a crate out of GameStorage.
- Full language and API reference in [`docs/scripting.md`](docs/scripting.md).

### 🔄 Changed
- Names in the Explorer, Properties and Output are no longer forced to uppercase.
- Speeds set by scripts are kept when the player respawns.

## [0.4.0] - 2026-12-12

A new layout with resizable panels. 🪟

### ✨ Added
- **Resizable panels**: drag the border between Insert and the viewport, between the viewport and the right column, or between Explorer and Properties. The border lights up and the cursor changes when it can be dragged.
- The panel layout is **remembered** between sessions (`slc_editor.ini` in the project folder).
- **Properties** is now its own window with a title line showing the selected class and name (for example `PART  Crate 1`), a scroll bar and **sections**: Data, Shape / Mesh, Transform, Appearance, Physics, Behavior for parts; Transform and Light for lights; Preset, Sun, Ambient / Sky / Fog and Shadows for Lighting.
- The Insert panel switches to a single column of buttons when it is made narrow.

### 🔄 Changed
- **Explorer moved to the right**, above Properties, so both share one column. The left side now holds only the Insert panel.
- Lighting colors are shown as 0–255, like object colors, and the Lighting labels are shorter (Height, Angle, Power, Horizon, Density, Darkness…).
- Visible and Shadow are now in the Appearance section. Solid has its own Physics section.
- Documentation updated for the new layout.

## [0.3.0] - 2026-12-12

The "Explorer" update: a scene tree with services, real lighting with shadows, and your own models and textures. 🌗

### ✨ Added
- **Explorer** replaces the flat scene list with a tree of three services:
  - **Workspace**: the 3D world. Everything inside it is drawn and simulated.
  - **Lighting**: global lighting settings, edited in Properties.
  - **GameStorage**: objects kept out of the world (not drawn, no collisions) but saved with the scene, ready to be spawned by scripts later.
- **Models and Folders** to group objects, with `Ctrl+G` (Model), `Ctrl+Alt+G` (Folder) and `Ctrl+U` (ungroup). Clicking any part of a Model in the viewport selects the whole Model (`Alt`+click selects the part).
- **Drag and drop in the Explorer** to change an object's parent, including moving it to GameStorage and back.
- **Right-click menu** in the Explorer: Insert Part / Light / Model / Folder, Duplicate, Rename, Group, Ungroup, Move to GameStorage / Workspace, Delete.
- **Multi-select** with `Ctrl`+click and `Shift`+click (range in the Explorer). The gizmo moves, rotates (around Y) and scales the whole selection around its center.
- **Sun shadows**: soft-edged shadow mapping that follows the camera. Each part has a **Casts Shadow** option.
- **Point lights**: a new `Light` object with color, brightness, range and on/off. It appears as a small glowing cube in the editor (with range circles when selected) and only as light in the game. Up to 16 lights are used at once.
- **Lighting properties**: sun height, angle, power and color, ambient, sky top and horizon, fog color and density, shadows, shadow darkness and sun disc. Presets (Day, Sunset, Night, Fog) are now starting points that can be tuned.
- **Textures**: import PNG, JPG, BMP or TGA images and put them on any part. Parts use box mapping, so textures don't stretch, with adjustable **Tiling**.
- **3D model import (.obj)** with materials (`.mtl` colors and textures), UVs and normals, as a new `MeshPart` object.
- **Import** button (`Ctrl+I`) with a native Windows file dialog, plus **drag files into the window** to import them. Imported files are copied into the project's `assets` folder.
- **Workspace Gravity** property.
- **Rename** with `F2` or by double-clicking a row in the Explorer.
- **Documentation** in `docs/`: getting started, editor, Explorer, full object and property reference, lighting, assets, gameplay, scene file format, a scripting API design draft and an architecture overview.

### 🔄 Changed
- The left panel is now **Insert** (12 buttons, including Light, Model and Folder) above the **Explorer**. The right panel is **Properties** and adapts to what is selected.
- New objects go into the selected Model, Folder or service, or next to the selected object.
- Delete and Duplicate include everything inside an object.
- The default sun comes from the side, so shadows are visible from the editor camera.
- The demo scene now shows a Model, a Folder, a Light and an object in GameStorage.
- Scene files are now **version 2** (classes, parents, lighting values, lights, meshes and textures). Version 1 scenes still open and are converted.

### 📦 Third-party
- Added [stb_image](https://github.com/nothings/stb) (public domain / MIT) for decoding images. Everything else is still written from scratch.

## [0.2.0] - 2026-12-12

### ✨ Added
- **GitHub Releases** – every new version in `src/version.h` is published automatically as a release with `SLCEngine.exe` and a zip attached, so builds can be downloaded without signing in.
- **Changelog** – this file. The notes for each release are taken from it automatically.
- **Version number** in the window title (`SLC Engine 0.2.0`).

### 🔄 Changed
- **Everything is now in English**: editor UI, in-game messages, error dialogs, code comments, README and build scripts.
- The default scene file is now `scene.slc` (was `scena.slc`).
- Inspector labels have a wider column so longer names like *Position* and *Behavior* fit.
- The inspector shows *Rotation* instead of *Rotate* for the transform row.

## [0.1.0] - 2026-12-12

First version of SLC Engine. 🎉

### ✨ Added
- **Custom 3D engine** written from scratch in C++17 and OpenGL 3.3, with no third-party libraries.
  - Own window and input layer for Windows (Win32) and Linux (X11).
  - Own OpenGL function loader.
  - Lighting with sun and sky, fog, checker patterns, glowing materials and a flashlight.
  - Built-in pixel font for all UI text.
- **Scene editor**
  - *Add Object* panel: cube, sphere, cylinder, pyramid, ramp, player start, crystal, lava and goal.
  - *Hierarchy* listing every object in the scene.
  - *Object Properties* inspector: name, shape, position, rotation, scale, color, solid, visible, glow, checker and behavior.
  - Move, rotate and scale gizmos with snapping (`W` / `E` / `R`).
  - Fly camera (right mouse + `WASD`), zoom with the wheel and pan with the middle button.
  - Undo / redo, duplicate and delete.
  - Day, sunset, night and fog environments.
  - Save and open scenes as `.slc` files.
- **Play mode** (`F5`): walk through your scene in first person, jump, climb stairs and ramps, collect crystals, avoid lava and reach the goal. `Esc` returns to the editor with the scene untouched.
- **Standalone game mode**: `SLCEngine.exe --play map.slc` runs a scene without the editor.
- **Automatic build** of `SLCEngine.exe` on GitHub Actions.

[Unreleased]: https://github.com/sulcov/slc-engine/compare/v0.21.1...HEAD
[0.21.1]: https://github.com/sulcov/slc-engine/compare/v0.21.0...v0.21.1
[0.21.0]: https://github.com/sulcov/slc-engine/compare/v0.20.0...v0.21.0
[0.20.0]: https://github.com/sulcov/slc-engine/compare/v0.19.0...v0.20.0
[0.19.0]: https://github.com/sulcov/slc-engine/compare/v0.18.2...v0.19.0
[0.18.2]: https://github.com/sulcov/slc-engine/compare/v0.18.1...v0.18.2
[0.18.1]: https://github.com/sulcov/slc-engine/compare/v0.18.0...v0.18.1
[0.18.0]: https://github.com/sulcov/slc-engine/compare/v0.17.0...v0.18.0
[0.17.0]: https://github.com/sulcov/slc-engine/compare/v0.16.0...v0.17.0
[0.16.0]: https://github.com/sulcov/slc-engine/compare/v0.15.1...v0.16.0
[0.15.1]: https://github.com/sulcov/slc-engine/compare/v0.15.0...v0.15.1
[0.15.0]: https://github.com/sulcov/slc-engine/compare/v0.14.1...v0.15.0
[0.14.1]: https://github.com/sulcov/slc-engine/compare/v0.14.0...v0.14.1
[0.14.0]: https://github.com/sulcov/slc-engine/compare/v0.13.1...v0.14.0
[0.13.1]: https://github.com/sulcov/slc-engine/compare/v0.13.0...v0.13.1
[0.13.0]: https://github.com/sulcov/slc-engine/compare/v0.12.0...v0.13.0
[0.12.0]: https://github.com/sulcov/slc-engine/compare/v0.11.0...v0.12.0
[0.11.0]: https://github.com/sulcov/slc-engine/compare/v0.10.1...v0.11.0
[0.10.1]: https://github.com/sulcov/slc-engine/releases/tag/v0.10.1
[0.10.0]: https://github.com/sulcov/slc-engine/releases/tag/v0.10.0
[0.9.0]: https://github.com/sulcov/slc-engine/releases/tag/v0.9.0
[0.8.0]: https://github.com/sulcov/slc-engine/releases/tag/v0.8.0
[0.7.0]: https://github.com/sulcov/slc-engine/releases/tag/v0.7.0
[0.6.0]: https://github.com/sulcov/slc-engine/releases/tag/v0.6.0
[0.5.0]: https://github.com/sulcov/slc-engine/releases/tag/v0.5.0
[0.4.0]: https://github.com/sulcov/slc-engine/releases/tag/v0.4.0
[0.3.0]: https://github.com/sulcov/slc-engine/releases/tag/v0.3.0
[0.2.0]: https://github.com/sulcov/slc-engine/releases/tag/v0.2.0
[0.1.0]: https://github.com/sulcov/slc-engine/commit/6de3157

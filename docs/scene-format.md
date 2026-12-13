# Scene file format (.slc)

Scenes are plain UTF-8 text files, one value per line, so they are easy to read, compare in Git and edit by hand.

## Example

```
SLC_SCENE 2
workspace gravity 20
lighting preset 0
lighting sun 129.289 41.1034 1
lighting sunColor 1 0.95 0.85
lighting ambient 0.38 0.42 0.5
lighting skyTop 0.3 0.52 0.85
lighting skyHorizon 0.78 0.85 0.92
lighting fogColor 0.75 0.82 0.9
lighting fogDensity 0.012
lighting shadows 1 0.85
lighting sunDisc 1
entity
id 3
class model
parent -1
name Crates
end
entity
id 4
class part
parent 3
name Crate 1
pos -3 0.5 0
rot 0 0 0
scale 1 1 1
color 0.75 0.52 0.32
visible 1
shape cube
texscale 1
solid 1
checker 0
glow 0
shadow 1
behavior 0
end
entity
id 12
class light
parent -1
name Lamp
pos 4 3.6 -4
color 1 0.85 0.6
visible 1
brightness 2
range 14
end
```

## Structure

1. The first line is the header `SLC_SCENE <version>`. The current version is **3** (0.7: sounds, GUI and `frozen`; 0.9 adds the `effect` class with new keys).
2. `workspace` and `lighting` lines hold service properties.
3. Each object is a block from `entity` to `end`.

Unknown keys are ignored, so newer files still open in older versions (without the new features). Missing keys use their default values.

## Service lines

| Line | Values |
|---|---|
| `workspace gravity <g>` | Gravity in m/s² |
| `workspace drawdistance <m>` | Draw distance in meters (only written when it isn't 1000) |
| `lighting preset <n>` | 0 Day, 1 Sunset, 2 Night, 3 Fog |
| `lighting sun <angle> <height> <power>` | Degrees, degrees, multiplier |
| `lighting sunColor <r> <g> <b>` | 0–1 |
| `lighting ambient <r> <g> <b>` | |
| `lighting skyTop <r> <g> <b>` | |
| `lighting skyHorizon <r> <g> <b>` | |
| `lighting fogColor <r> <g> <b>` | |
| `lighting fogDensity <d>` | |
| `lighting shadows <on> <darkness>` | 0/1, 0–1 |
| `lighting sunDisc <on>` | 0/1 |

## Object keys

| Key | Classes | Value |
|---|---|---|
| `id` | all | Positive integer, unique in the file |
| `class` | all | `part`, `meshpart`, `light`, `model`, `folder`, `script`, `sound`, `frame`, `textlabel`, `textbutton`, `imagelabel`, `effect` (missing = `part`) |
| `parent` | all | `-1` Workspace, `-3` GameStorage, `-4` GUI, or the `id` of another object |
| `name` | all | The rest of the line (may contain spaces) |
| `pos` | part, meshpart, light | x y z |
| `rot` | part, meshpart | Degrees x y z |
| `scale` | part, meshpart | x y z |
| `color` | part, meshpart, light | r g b (0–1) |
| `visible` | part, meshpart, light, script | 0/1 (for lights and scripts: enabled) |
| `line` | script | One line of the script's code. Repeated for every line, in order. |
| `shape` | part | `cube`, `sphere`, `cylinder`, `pyramid`, `ramp`, `spawn` |
| `mesh` | meshpart | Project-relative path of the `.obj` |
| `texture` | part, meshpart | Project-relative image path (line omitted = none) |
| `texscale` | part, meshpart | Texture tiles per meter |
| `solid` | part, meshpart | 0/1 |
| `checker` | part, meshpart | 0 = off, otherwise checker tiles per meter |
| `glow` | part, meshpart | 0/1 |
| `transparency` | part, meshpart | 0 to 1. Glass without this line (older files) gets 0.7. |
| `shadow` | part, meshpart | 0/1, casts shadow |
| `behavior` | part, meshpart | 0 None, 1 Spin, 2 Bob, 3 Collectible, 4 Lava, 5 Goal |
| `brightness` | light | Number |
| `range` | light, sound | Meters |
| `frozen` | part, meshpart, model | 0/1 (missing = 1) |
| `vehicle` | model | A drivable car: mass, power, top speed, gears, drive front, brakes, brakes front, handbrake, steering, grip, slide grip, slip angle, stiffness, damping, travel, anti-roll, downforce, roll centre, weight at x y z, driving model (0 Normal, 1 Simulation) |
| `audio` | sound | Project-relative `.wav` / `.ogg` path |
| `volume`, `pitch` | sound | Numbers |
| `looped`, `autoplay` | sound | 0/1 |
| `gpos`, `gsize` | GUI elements | scale-x offset-x scale-y offset-y |
| `anchor` | GUI elements | x y (0–1) |
| `color`, `bgalpha`, `visible` | GUI elements | Background color, opacity (0–1), shown |
| `border`, `bordercolor` | GUI elements | Pixels; r g b |
| `text`, `textcolor`, `textsize`, `align` | textlabel, textbutton | The rest of the line; r g b; 1–16; 0 left, 1 center, 2 right |
| `texture` | imagelabel | The image |
| `rate`, `burst`, `limit`, `spread`, `drag`, `fxgravity`, `look` | effect | Numbers (look: 0 soft, 1 square, 2 spark) |
| `life`, `speed`, `size`, `alpha` | effect | Two numbers: start and end (or min and max) |
| `dir`, `area`, `colorend` | effect | x y z / r g b |
| `pos`, `color`, `glow`, `visible` | effect | Position, start color, glow, enabled |

Objects can appear in any order. A child may come before its parent.

A script looks like this:

```
entity
id 15
class script
parent -1
name Welcome
visible 1
line print("Hello!")
line message("Welcome", 3)
end
```

## Loading rules

- A missing or duplicate `id` gets a new one.
- A `parent` that doesn't exist, points to Lighting, or would create a loop is replaced by Workspace.
- Lights always have size 0.4 and don't collide or cast shadows.

## Version 1 files

Version 1 scenes (SLC Engine 0.1–0.2) are still supported. They have no classes or parents (every object becomes a Part in Workspace) and store lighting as a single line `environment <preset> <fog multiplier>`. They are converted when opened, and saving writes version 2.

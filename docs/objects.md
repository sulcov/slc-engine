# Object reference

Every object in a scene is an instance of one **class**. This page lists each class and all of its properties.

For each property you'll find:

- **Property**: the name used in these docs and in [scripts](scripting.md)
- **Panel**: the label in the Properties panel
- **File key**: the key in the [`.slc` file](scene-format.md)

Positions and sizes are in meters (1 unit = 1 m). Rotations are in degrees. Colors are stored as RGB values from 0 to 1. The panel shows them as 0–255.

## Properties every object has

| Property | Panel | File key | Type | Description |
|---|---|---|---|---|
| `Name` | NAME | `name` | text | Display name. Doesn't have to be unique. |
| `Parent` | PARENT | `parent` | object / service | What the object is inside. See [Explorer](explorer.md). |
| `ClassName` | (panel title) | `class` | text | `Part`, `MeshPart`, `Light`, `Model`, `Folder`, `Script`, `Sound`, `Frame`, `TextLabel`, `TextButton`, `ImageLabel` or `Effect`. Read-only. |

Every object also has a numeric **id** (file key `id`) that is unique within the scene. It identifies the object in the file and never changes.

---

## Part

The basic building block: a solid shape.

| Property | Panel | File key | Type | Default | Description |
|---|---|---|---|---|---|
| `Shape` | SHAPE | `shape` | enum | `Cube` | `Cube`, `Sphere`, `Cylinder`, `Pyramid`, `Ramp`, or `Spawn` (player start) |
| `Position` | POSITION | `pos` | vector | – | Center of the part |
| `Rotation` | ROTATION | `rot` | vector (°) | 0, 0, 0 | Euler angles. Z is applied first, then X, then Y. A positive Y turns the object **clockwise seen from above**, like a compass heading: an object facing -Z (north) faces +X (east) at Y = 90. X and Z follow the usual right-hand rule. |
| `Size` | SCALE | `scale` | vector | 1, 1, 1 | Size in meters along the part's own axes |
| `Color` | COLOR | `color` | color | depends on shape | Base color. Multiplies the texture. |
| `Texture` | TEXTURE | `texture` | asset path | none | Image from the `assets` folder. See [Assets](assets.md). |
| `Tiling` | TILING | `texscale` | number | 1 | Texture repeats per meter |
| `Solid` | SOLID | `solid` | bool | true | The player collides with it |
| `Visible` | VISIBLE | `visible` | bool | true | Drawn in play mode. An invisible solid part is an invisible wall. In the editor it shows as a ghost. |
| `Glow` | GLOW | `glow` | bool | false | Ignores lighting and appears self-lit. Doesn't light other objects (use a Light for that). |
| `Transparency` | Transparency | `transparency` | number | 0 | 0 = solid, 1 = invisible. Glass starts at 0.7 (lower it for tinted glass). Objects with 0.5 or more cast no shadow. |
| `Checker` | CHECKER | `checker` | bool | false | Adds a one-meter checker pattern, handy for floors |
| `Material` | MATERIAL | `material` (1st value) | enum | `Plastic` | Surface type: Plastic, Metal, Wood, Stone, Concrete, Brick, Glass, Fabric, Neon, Ice, Grass, Sand. See [Graphics](graphics.md#materials). |
| `Roughness` | ROUGHNESS | `material` (2nd value) | number | 0.45 | 0 = mirror, 1 = matte |
| `Metalness` | METALNESS | `material` (3rd value) | number | 0 | 0 = non-metal, 1 = metal |
| `NormalMap` | NORMAL MAP | `normalmap` | asset path | none | Image that makes the surface look bumpy. See [Graphics](graphics.md#normal-maps). |
| `CastsShadow` | CASTS SHADOW | `shadow` | bool | true | Casts a sun shadow |
| `Behavior` | BEHAVIOR | `behavior` | enum | `None` | What it does in play mode. See [Gameplay](gameplay.md#behaviors). |
| `Frozen` | FROZEN | `frozen` | bool | true | Stays in place. Unfrozen parts fall, slide and can be pushed in the game. See [Physics](physics.md). |
| `Velocity` | – | – | vector | 0, 0, 0 | Scripts only: speed of an unfrozen part |
| `Mass` | – | – | number | kg | Scripts only, read-only: volume × material density |

### Shapes

| Shape | Description | Collision |
|---|---|---|
| Cube | 1×1×1 box | Its box |
| Sphere | Sphere with diameter 1 | Its bounding box |
| Cylinder | Diameter 1, height 1 | Its bounding box |
| Pyramid | Square base 1×1, height 1 | Its bounding box |
| Ramp | Wedge, low at +Z, high at −Z | Walkable slope (rotate it around Y only) |
| Spawn | Player start, green and see-through in the editor, invisible in play mode | None |

Collisions use the axis-aligned box around the part. A rotated part therefore collides as the box that encloses it.

---

## MeshPart

A 3D model imported from an `.obj` file. It has the same properties as a Part, except:

| Property | Panel | File key | Description |
|---|---|---|---|
| `Mesh` | MESH | `mesh` | Path of the `.obj` file inside `assets/`. Read-only. The panel shows its triangle count. |
| `Size` | SCALE | `scale` | A scale **multiplier**: 1 = the model's original size |
| `Color` | COLOR | `color` | Multiplies the model's own material colors (white = unchanged) |
| `Texture` | TEXTURE | `texture` | **From Model** uses the textures named in the model's `.mtl`. Choosing an image overrides them. |

MeshParts have no `Shape`, `Tiling` or `Checker`. They collide using their bounding box. If the `.obj` file is missing, a pink cube is shown instead.

---

MeshParts also have **Frozen**, `Velocity` and `Mass`, like Parts.

## Light

A point light that shines in all directions, or a spot light that shines in a cone. In the editor it is a small cube in the light's color. In play mode only the light itself is visible.

| Property | Panel | File key | Type | Default | Description |
|---|---|---|---|---|---|
| `Position` | POSITION | `pos` | vector | – | Where the light is |
| `Color` | COLOR | `color` | color | warm white | Light color |
| `Brightness` | BRIGHTNESS | `brightness` | number 0–50 | 2 | Intensity multiplier |
| `Range` | RANGE | `range` | number 0.5–200 | 14 | Distance in meters at which the light fades to zero |
| `Type` | TYPE | `spot` | enum | `Point` | `Point` or `Spot` (a cone) |
| `Angle` | ANGLE | `spot` | number 1–170 | 60 | Spot lights: width of the cone in degrees |
| `Rotation` | ROTATION | `rot` | vector (°) | 0, 0, 0 | Spot lights: turns the cone, which points down when not rotated |
| `Direction` | – | – | vector | – | Scripts only, read-only: where a spot light points |
| `Shadows` | CASTS SHADOWS | `lightshadows` | bool | true | The light casts shadows (the 4 closest lights with it on) |
| `Enabled` | ENABLED | `visible` | bool | true | Off = no light (shown dimmed in the Explorer as "(OFF)") |

The 16 lights nearest to the camera are used at a time. When a point light is selected, three circles show its range; a selected spot light shows its cone. See [Lighting and shadows](lighting.md#lights).

---

## Model

Groups objects into one "thing".

| Panel item | Description |
|---|---|
| CONTAINS | Number of objects inside (at any depth) |
| PIVOT | Center of everything inside. Editing it moves all children. |
| FROZEN | On (default): the parts inside follow their own Frozen setting. Off: the whole Model is one rigid body. See [Physics](physics.md#models-are-one-body). |
| VEHICLE | The Model is a car the player can drive, with its handling values below. See [Vehicles](vehicles.md). |
| UNGROUP | Moves the children to the Model's parent and deletes the Model |

Clicking any part of a Model in the viewport selects the whole Model.

## Folder

Like a Model, but only for organizing: clicking a child in the viewport selects the child itself. Folders have no PIVOT field.

---

## Script

A piece of SLC code. See [Scripting with SLC](scripting.md).

| Property | Panel | File key | Type | Default | Description |
|---|---|---|---|---|---|
| `Enabled` | ENABLED | `visible` | bool | true | Off = the script doesn't run |
| `Source` | (code editor) | `line` | text | a hello-world example | The code. Edited in the code editor. |

Properties also shows the number of lines, whether the code has a syntax error, and an **Edit script** button. A Script runs when you press Test, but only if it is inside Workspace or GUI.

---

## Workspace (service)

| Property | Panel | File key | Default | Description |
|---|---|---|---|---|
| `Gravity` | GRAVITY | `workspace gravity` | 20 | Downward acceleration of the player in m/s² (Earth is 9.8; games usually feel better higher) |
| `DrawDistance` | View m | `workspace drawdistance` | 1000 | Objects further away (in meters) aren't drawn. See [Performance](performance.md). |

## Lighting (service)

In Properties the values are grouped into the sections PRESET, SUN, AMBIENT, SKY AND FOG, SHADOWS and CAMERA PICTURE.

| Property | Panel | File key | Default (Day) | Description |
|---|---|---|---|---|
| `Preset` | PRESET | `lighting preset` | Day | Day, Sunset, Night or Fog. Choosing one resets every value below. |
| `SunHeight` | HEIGHT | `lighting sun` (2nd value) | 41° | Sun elevation: 90 = straight up, 0 = horizon, below 0 = no sun shadows |
| `SunAngle` | ANGLE | `lighting sun` (1st value) | 129° | Compass direction of the sun |
| `SunPower` | POWER | `lighting sun` (3rd value) | 1 | Sun brightness multiplier |
| `SunColor` | COLOR (Sun) | `lighting sunColor` | warm white | |
| `Ambient` | AMBIENT | `lighting ambient` | blue-grey | Light that reaches everywhere, including shadows |
| `SkyTop` | SKY | `lighting skyTop` | blue | Sky color straight up |
| `SkyHorizon` | HORIZON | `lighting skyHorizon` | light blue | Sky color at the horizon |
| `FogColor` | FOG | `lighting fogColor` | light blue | |
| `FogDensity` | DENSITY | `lighting fogDensity` | 0.012 | 0 = no fog. Higher values make distant objects fade sooner. |
| `Shadows` | SHADOWS | `lighting shadows` (1st value) | on | Sun shadows |
| `ShadowDarkness` | DARKNESS | `lighting shadows` (2nd value) | 0.85 | 0 = invisible shadows, 1 = no sunlight at all in shadow |
| `SunDisc` | SUN DISC | `lighting sunDisc` | on | Draws the sun in the sky |
| `Exposure` | EXPOSURE | `lighting picture` (1st value) | 1 | Overall brightness |
| `Bloom` | BLOOM | `lighting picture` (2nd) | 0.6 | Glow around bright things |
| `SoftCorners` | SOFT CORNERS | `lighting picture` (3rd) | 0.8 | Soft shadows in corners |
| `Reflections` | REFLECTIONS | `lighting picture` (4th) | on | Screen-space reflections |
| `Contrast` | CONTRAST | `lighting picture` (5th) | 1.05 | |
| `Saturation` | SATURATION | `lighting picture` (6th) | 1.05 | |
| `Warmth` | WARMTH | `lighting picture` (7th) | 0 | Color temperature, −1 to 1 |
| `Vignette` | VIGNETTE | `lighting picture` (8th) | 0.25 | Darker picture edges |
| `ShadowSoftness` | SOFTNESS | `lighting shadows` (3rd value) | 0.25 | 0 = sharp shadow edges, 1 = very soft |
| `ContactShadows` | CONTACT | `lighting rays` (3rd value) | 0.6 | Small shadows where things touch |
| `SunRays` | SUN RAYS | `lighting rays` (1st value) | 0.5 | Light shafts towards the sun |
| `BounceLight` | BOUNCE LIGHT | `lighting rays` (2nd value) | 0.5 | Light bouncing off surfaces |

See [Lighting and shadows](lighting.md) for the presets and [Graphics](graphics.md#the-camera-picture) for the camera picture.

## GameStorage (service)

GameStorage has no properties. It shows how many objects it holds. See [Explorer](explorer.md#gamestorage-in-practice).

## Sound

Plays a `.wav` or `.ogg` file. Inside a part it is a 3D sound. All properties are on the [Sound](sound.md#properties) page.

## Frame, TextLabel, TextButton, ImageLabel

2D elements in the **GUI** service, drawn on top of the game. All properties are on the [GUI](gui.md#properties) page.

## Effect

Shoots particles (fire, smoke, sparks…). Shown as a small cube in the editor only. All properties are on the [VFX maker](vfx.md#settings) page.

## Animation

Moves the part or Model it is in, and the parts inside that, along keys made in the animator or imported from Blender. All properties are on the [Animation](animation.md#the-animation-object) page.

## GUI (service)

Holds the GUI elements. Selecting it shows buttons to add elements. See [GUI](gui.md).

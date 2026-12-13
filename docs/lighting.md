# Lighting and shadows

Light in SLC Engine comes from three sources:

1. **The sun**: one directional light for the whole scene, set up in the **Lighting** service. It is the only light that casts shadows.
2. **Ambient light**: a soft base light that reaches every surface, including surfaces in shadow. Also set in Lighting.
3. **Point lights**: `Light` objects placed in Workspace (lamps, torches, glowing crystals).

Parts with **Glow** look self-lit, but they don't light anything around them. To make a glowing object light up its surroundings, put a `Light` next to it.

The editor viewport shows exactly the same lighting as play mode.

## The Lighting service

Select **Lighting** in the Explorer to edit it. All properties are described in the [Object reference](objects.md#lighting-service).

### Presets

| Preset | Sun | Mood |
|---|---|---|
| **Day** | High, warm white | Blue sky, light fog, clear shadows |
| **Sunset** | Low, orange | Long shadows, orange horizon |
| **Night** | Faint blue moonlight | Almost black sky, dense dark fog. Point lights stand out. The flashlight starts switched on in play mode. |
| **Fog** | Dim, grey | Thick grey fog, soft light |

A preset is a starting point. Choosing one **resets every Lighting value**. After that you can tune each value. The scene saves the values themselves, not only the preset name.

### Sun direction

- **Height** (Sun section) is the elevation in degrees. 90 = noon, overhead. 10–20 = long evening shadows. Below 1 the sun no longer casts shadows.
- **Angle** turns the sun around the horizon (0–360°). Use it to make shadows fall where they look best from your main camera angle.

### Fog

Fog blends distant surfaces into the **Fog** color. Make it close to **Horizon** so objects fade into the sky naturally. **Density** sets how thick it is: 0.005 is a light haze, 0.05 is thick fog.

## Shadows

- The sun casts shadows when **Shadows** is on in Lighting. Lights cast shadows when their **Casts shadows** is on.
- Each Part or MeshPart can opt out with **Casts shadow**. Crystals, the player start and lights don't cast shadows by default.
- Invisible parts never cast shadows.
- **Darkness** (Shadows section) controls how dark sun shadows are. Ambient light always remains.
- **Softness** goes from sharp edges (0) to very soft ones (1), like a sunny day versus a cloudy one.
- **Contact** adds small sharp shadows where objects touch the ground or each other. They are calculated on the screen, so they only appear close to the camera.

Sun shadows use 4 cascades: a sharp one close to the camera and bigger ones further away. Together they cover about 200 m in front of the camera and follow it as it moves.

## Lights

Insert one with **Insert** > **Point light** or **Spot light** (right-click in the Explorer, or **+ Insert** in the top bar). Then set:

| Property | Tip |
|---|---|
| Color | Warm orange for torches, cold blue for magic or screens |
| Brightness | 1–3 is a lamp, 5–10 a strong light, 20+ a flash |
| Range | The light fades smoothly to zero at this distance. Keep it as small as looks right. |
| Type | **Point** shines in all directions, like a bulb or a torch. **Spot** is a cone, like a street lamp, a stage light or a car's headlight. |
| Angle | Spot lights: the width of the cone in degrees |
| Rotation | Spot lights: a spot light points down. Rotate it to aim it. When it is selected, the editor shows its cone. |
| Casts shadows | The light casts shadows from every object that casts shadows |
| Enabled | Switch a light off without deleting it |

Light fades with distance and is stronger on surfaces that face it. The edge of a spot light's cone is soft.

**Limits:**
- the 16 lights closest to the camera are used. More can exist in the scene, but distant ones are skipped;
- the 4 closest lights with **Casts shadows** have shadows at the same time. Turn it off for small lights that don't need them;
- lights in GameStorage don't shine.

## Recipes

**Spooky night**
1. Lighting → Preset **Night**.
2. Add a few Lights with a warm color (1.0, 0.6, 0.3), Brightness 3, Range 8.
3. In play mode press `F` for the flashlight.

**Golden hour**
1. Preset **Sunset**.
2. Sun HEIGHT 12, then turn ANGLE until long shadows cross your level.
3. Shadow DARKNESS 0.7 for softer shadows.

**Indoor level**
1. Turn SHADOWS off (walls would block the sun anyway) and set AMBIENT darker.
2. Light the rooms with Lights.

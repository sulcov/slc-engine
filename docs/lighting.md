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

- **HEIGHT** (Sun section) is the elevation in degrees. 90 = noon, overhead. 10–20 = long evening shadows. Below 1 the sun no longer casts shadows.
- **ANGLE** turns the sun around the horizon (0–360°). Use it to make shadows fall where they look best from your main camera angle.

### Fog

Fog blends distant surfaces into the **FOG** color. Make it close to **HORIZON** so objects fade into the sky naturally. **DENSITY** sets how thick it is: 0.005 is a light haze, 0.05 is thick fog.

## Shadows

- Only the sun casts shadows, and only when **SHADOWS** is on in Lighting.
- Each Part or MeshPart can opt out with **CASTS SHADOW**. Crystals, the player start and lights don't cast shadows by default.
- Invisible parts never cast shadows.
- **DARKNESS** (Shadows section) controls how dark shadows are. Ambient light always remains.
- Shadows cover about 80 m around the camera and follow it as it moves.

## Point lights

Insert one with **LIGHT** in the Insert panel or the context menu. Then set:

| Property | Tip |
|---|---|
| Color | Warm orange for torches, cold blue for magic or screens |
| Brightness | 1–3 is a lamp, 5–10 a strong light, 20+ a flash |
| Range | The light fades smoothly to zero at this distance. Keep it as small as looks right. |
| Enabled | Switch a light off without deleting it |

Light fades with distance and is stronger on surfaces that face it.

**Limits:** the 16 lights closest to the camera are used. More can exist in the scene, but distant ones are skipped. Lights in GameStorage don't shine.

## Recipes

**Spooky night**
1. Lighting → Preset **NIGHT**.
2. Add a few Lights with a warm color (1.0, 0.6, 0.3), Brightness 3, Range 8.
3. In play mode press `F` for the flashlight.

**Golden hour**
1. Preset **SUNSET**.
2. Sun HEIGHT 12, then turn ANGLE until long shadows cross your level.
3. Shadow DARKNESS 0.7 for softer shadows.

**Indoor level**
1. Turn SHADOWS off (walls would block the sun anyway) and set AMBIENT darker.
2. Light the rooms with Lights.

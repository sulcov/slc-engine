# Graphics: materials, light and the camera picture

SLC Engine draws with physically based lighting, so a surface looks right under any light. Light is calculated in HDR and goes through a chain of camera effects before it reaches the screen. All of it works without extra files.

Sun shadows, lamp shadows and spot lights are described in [Lighting and shadows](lighting.md#shadows).

## Materials

Every Part and MeshPart has a **Material**. The material sets how rough or shiny the surface is, whether it is metal, and adds a fine surface pattern. The pattern doesn't need a texture, and it never repeats.

| Material | Roughness | Metal | Looks like |
|---|---|---|---|
| `Plastic` | 0.45 | no | Smooth plastic with a soft highlight (the default) |
| `Metal` | 0.30 | yes | Brushed metal that mirrors the sky. Its color is the color of the metal. |
| `Wood` | 0.65 | no | Wood grain along the part |
| `Stone` | 0.85 | no | Rough stone with darker spots |
| `Concrete` | 0.90 | no | Concrete with small pores |
| `Brick` | 0.85 | no | Bricks with mortar lines, about 25 × 8 cm each |
| `Glass` | 0.05 | no | Clear and shiny. Use `Transparency` to set how see-through it is. |
| `Fabric` | 0.95 | no | Woven cloth, no highlight |
| `Neon` | 0.50 | no | Glows brightly and makes a halo with Bloom |
| `Ice` | 0.12 | no | Shiny, pale and slightly cracked |
| `Grass` | 0.95 | no | Grass color variation and small blades |
| `Sand` | 0.90 | no | Fine sand grains and gentle ripples |

Choosing a material also sets **Roughness** and **Metalness** to its values. You can change them afterwards:

- **Roughness**: 0 is a perfect mirror, 1 is completely matte.
- **Metalness**: 0 is non-metal (plastic, wood, stone), 1 is metal. Values in between are rarely useful.

A gold coin is `Metal` with a yellow color and Roughness 0.2. Chrome is `Metal` with a light grey color and Roughness 0.05.

### Normal maps

**Normal Map** takes an image from the `assets` folder that makes a flat surface look bumpy. Normal maps from texture websites and Blender work directly (the usual blue-purple images, OpenGL style). The normal map uses the same mapping and Tiling as the Texture.

### In the editor

In Properties, the APPEARANCE section has MATERIAL, ROUGHNESS, METALNESS and NORMAL MAP. MATERIAL changes every selected object at once.

### In scripts

```slc
local coin = new("Part")
coin.Shape = "Cylinder"
coin.Material = "Metal"
coin.Color = Color(1, 0.8, 0.3)
coin.Roughness = 0.2

local wall = workspace:Find("Wall")
if wall then
    wall.Material = "Brick"
end
```

## The camera picture

The **Lighting** service has a CAMERA PICTURE section. It works like the settings of a real camera.

| Property | Panel | Default (Day) | Description |
|---|---|---|---|
| `Exposure` | EXPOSURE | 1 | Overall brightness. Raise it at night, lower it on a snowy day. |
| `Bloom` | BLOOM | 0.6 | Glow around bright things: the sun, neon, lamps, shiny highlights. 0 = off. |
| `SoftCorners` | SOFT CORNERS | 0.8 | Soft shadow in corners and where objects touch (ambient occlusion). 0 = off. |
| `Reflections` | REFLECTIONS | on | Shiny floors and metal reflect the scene around them, not just the sky |
| `BounceLight` | BOUNCE LIGHT | 0.5 | Light that bounces off surfaces onto others: a red wall gives the floor next to it a red glow, a sunlit floor lights the room. 0 = off. |
| `SunRays` | SUN RAYS | 0.5 | Beams of light when you look towards the sun past objects. 0 = off. |
| `Contrast` | CONTRAST | 1.05 | 1 = unchanged |
| `Saturation` | SATURATION | 1.05 | 0 = black and white, 1 = unchanged, 2 = very colorful |
| `Warmth` | WARMTH | 0 | Below 0 is colder (bluer), above 0 is warmer (more orange) |
| `Vignette` | VIGNETTE | 0.25 | Darker edges of the picture. 0 = off. |

The presets set these too: Sunset is warm and has more bloom and sun rays, Night is cold and brighter, Fog is softer and less colorful.

### Rays on the screen instead of hardware ray tracing

Bounce light, reflections, soft corners and contact shadows follow rays through what the camera sees. They look like ray tracing and work on any graphics card, but they only know what is on the screen: a reflection of something behind the camera fades out, and bounce light only comes from visible surfaces.

```slc
-- a street lamp
local lamp = new("Light")
lamp.Position = Vector(0, 5, 0)
lamp.Type = "Spot"
lamp.Angle = 70
lamp.Color = Color(1, 0.8, 0.5)
lamp.Brightness = 4
lamp.Range = 12
```

```slc
-- a scary moment: cold, dark edges, less color
game.Lighting.Warmth = -0.4
game.Lighting.Vignette = 0.6
game.Lighting.Saturation = 0.6
```

The camera picture is saved in the scene file as `lighting picture`.

Edges are smoothed (anti-aliasing) and the result is tone mapped like film, so very bright light doesn't turn into flat white.

## Graphics quality

**Settings > graphics > high quality** turns the camera effects on or off for the whole engine. With it off, materials and lights still look the same, but there is no Bloom, Soft corners, Bounce light, Sun rays, Contact shadows, Reflections or anti-aliasing, and sun shadows are a little less sharp. Turn it off on a slow or very old graphics card.

## Tips for good-looking scenes

- Give every object a material. Even plain Plastic looks better next to Wood and Concrete than everything in one material.
- Metal needs something to reflect. Metal looks best with a sky and other objects around it.
- Use `Neon` for signs and lamps and keep Bloom around 0.6–1.
- For night scenes, raise Exposure a little and add Lights rather than raising Ambient.
- Small changes go a long way. Contrast and Saturation between 0.9 and 1.2 are usually enough.
- For dramatic light, put a strong light behind objects: shadows of pillars, bars or trees stretch towards the camera.
- A spot light with shadows above a table, a street or a stage is often all a night scene needs.
- Sun rays show best with a low sun (SunHeight 5–20) and gaps between objects.

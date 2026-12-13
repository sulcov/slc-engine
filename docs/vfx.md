# VFX maker: effects

An **Effect** shoots out particles: fire, smoke, sparks, magic, snow, rain, explosions, fountains, dust. You design it in the **VFX MAKER** in the Properties panel and see it live in the editor while you change it.

## Making an effect

1. Choose **INSERT** > **EFFECT** (right-click in the Explorer, or **+ INSERT** in the top bar). With a part selected, the effect goes **on top of the part** and moves with it in the game (good for a torch or a rocket). Otherwise it goes where the camera looks.
2. Pick a **preset**: SPARKLE, FIRE, SMOKE, SPARKS, MAGIC, SNOW, RAIN, EXPLOSION, FOUNTAIN, DUST.
3. Change anything you like. The editor shows the result right away. **> EMIT NOW** shoots a burst to try it.
4. Press **Test**. Particles also fly in the game, of course.

In the editor an effect is shown as a small cube (like a light), only in the editor.

## Settings

Values with two numbers are **at the start and the end** of a particle's life (left = when it appears, right = when it disappears). Particles change smoothly from one to the other.

| Property (script) | Panel | File key | Default | What it does |
|---|---|---|---|---|
| `Enabled` | ENABLED | `visible` | on | Shoots particles. Particles already flying finish their life. |
| `Rate` | RATE | `rate` | 20 | Particles per second |
| `Burst` | BURST | `burst` | 0 | Particles shot at once when the game starts (an explosion uses only this) |
| `Limit` | LIMIT | `limit` | 500 | The most particles of this effect alive at once (up to 5000) |
| `Area` | AREA | `area` | 0, 0, 0 | A box the particles start in. 0 = one point. Snow and rain use a large flat area. |
| `LifeMin`, `LifeMax` | LIFE | `life` | 1, 1.5 | How long a particle lives (seconds, random between the two) |
| `SpeedMin`, `SpeedMax` | SPEED | `speed` | 1, 2 | Speed at the start (m/s) |
| `Direction` | DIR | `dir` | 0, 1, 0 | Where particles fly (up by default) |
| `Spread` | SPREAD | `spread` | 25 | Degrees around the direction: 0 = a thin line, 180 = every way |
| `Gravity` | GRAVITY | `fxgravity` | 0 | 1 = particles fall like everything else, negative = they rise (fire, smoke) |
| `Drag` | DRAG | `drag` | 0 | Slows them down (air) |
| `Look` | SHAPE | `look` | Soft | `"Soft"` round dot, `"Square"`, `"Spark"` a streak along the movement |
| `Glow` | GLOW | `glow` | on | Light adds up and shines (fire, magic). Off = normal see-through particles (smoke, snow). |
| `StartSize`, `EndSize` | SIZE | `size` | 0.3, 0.1 | Size in meters |
| `StartOpacity`, `EndOpacity` | OPACITY | `alpha` | 1, 0 | 1 = solid, 0 = invisible. Ending at 0 makes particles fade out. |
| `StartColor`, `EndColor` | START C, END C | `color`, `colorend` | | Colors at birth and at the end |
| `Position` | POSITION | `pos` | | Where the particles come from |
| `Count` | (shown under ENABLED) | – | | Scripts, read-only: particles alive now |

Scripts can also set `effect.Preset = "Fire"` (any preset name).

## Scripts

| | |
|---|---|
| `effect:Emit(count)` | Shoots `count` particles at once (without a number: as many as `Burst`) |
| `effect:Clear()` | Removes every particle of the effect |
| `effect.Enabled = false` | Stops shooting new particles |

```slc
-- an explosion where the player clicks
local boom = workspace.Boom      -- an Effect with the EXPLOSION preset, Rate 0
Controls.MousePress:Connect(function()
    if Controls.TargetPoint then
        boom.Position = Controls.TargetPoint
        boom:Emit(80)
    end
end)
```

```slc
-- a campfire you can put out with E
local fire = workspace.Campfire.Fire
local smoke = workspace.Campfire.Smoke
smoke.Enabled = false
Controls.KeyPress:Connect(function(key)
    if key == "E" and Controls.Target == workspace.Campfire then
        fire.Enabled = false
        smoke.Enabled = true
        after(4, function() smoke.Enabled = false end)
    end
end)
```

```slc
-- a pickup that bursts into sparkles
local coin = workspace.Coin
local sparkle = new("Effect", workspace)
sparkle.Preset = "Sparkle"
sparkle.Rate = 0
coin.Touched:Connect(function()
    sparkle.Position = coin.Position
    sparkle:Emit(40)
    coin.Parent = game.GameStorage
end)
```

## Good to know

- Particles don't collide with anything and don't light up the scene (put a Light next to a fire for that).
- Many particles cost speed. A few thousand in total are fine on any PC.
- Snow and rain look best with a large **Area** placed high above the player.
- Particles are never saved: every time the game starts, effects start fresh.

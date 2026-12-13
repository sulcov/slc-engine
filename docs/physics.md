# Physics: rigid bodies

Every Part, MeshPart and Model has a **Frozen** setting (Properties → **Frozen**, or **Freeze** in the top bar).

- **Frozen** (the default) objects stay exactly where you put them. Floors, walls, buildings and platforms should be frozen.
- **Unfrozen** objects are real **rigid bodies** in the game: they fall, bounce, **tip over**, **roll**, **stack**, slide with friction, knock each other over, and the **player can push** them.

Untick **Frozen** on a crate, press `F5`, and walk into it. For a quick playground, create a project from the **PHSX Test** template (see [Launcher](launcher.md#creating-a-project)).

## How it behaves

| | |
|---|---|
| Gravity | Workspace **Gravity** (20 m/s² by default), the same as the player |
| Shapes | Cubes, ramps, pyramids and cylinders collide with their real shape (rotated too); spheres are perfect spheres and roll |
| Rotation | Objects turn when they are hit off-center: a crate hit at the top tips over, a ball rolls down a ramp, dominoes fall |
| Stacking | Objects rest on each other. Stacks and pyramids of crates stand until something knocks them over. |
| Bouncing | Hard landings bounce, depending on the material (plastic more than stone) |
| Friction | Depends on the material: ice slides, concrete, sand and fabric grip |
| Pushing | Walking into an object pushes it like an 80 kg person would: a plastic ball flies away, a heavy block barely moves |
| Resting | Objects that stopped moving go to sleep and cost nothing until something touches them or the floor under them disappears |
| Falling out | Objects that fall 200 m below the world stop being simulated |

### Mass and materials

**Mass** is in kilograms: the object's volume times the density of its **Material**.

| Material | Density (kg/m³) | Friction | Bounce |
|---|---|---|---|
| Plastic | 950 | 0.5 | 0.35 |
| Metal | 7800 | 0.45 | 0.2 |
| Wood | 600 | 0.6 | 0.3 |
| Stone | 2500 | 0.75 | 0.1 |
| Concrete | 2400 | 0.8 | 0.1 |
| Brick | 1900 | 0.75 | 0.1 |
| Glass | 2500 | 0.35 | 0.25 |
| Fabric | 300 | 0.9 | 0.05 |
| Neon | 950 | 0.5 | 0.35 |
| Ice | 920 | 0.05 | 0.1 |
| Grass | 1500 | 0.7 | 0.05 |
| Sand | 1600 | 0.8 | 0 |

A 1 m wooden crate weighs 600 kg, a 1 m metal cube 7800 kg. Heavier objects push lighter ones away and are harder to stop.

### Models are one body

An unfrozen **Model** moves as one solid object: all its parts stay together, like one rigid shape. Build a cart, a seesaw or a wrecking ball from several parts, group them as a Model (`Ctrl+G`) and untick **Frozen** on the Model.

A Model can also be a **vehicle**: see [Vehicles](vehicles.md).

Objects with the **Spin**, **Bob** or **Collectible** behavior are always treated as frozen, because the behavior moves them. Non-solid parts (Solid off) don't collide.

## Scripts

| | Type | |
|---|---|---|
| `part.Frozen` | boolean | Read and set (Parts, MeshParts and Models). Unfreezing an object in the game makes it fall. |
| `part.Velocity` | vector | Its speed in m/s. Setting it launches the object. |
| `part.Mass` | number | In kg. Read-only. |
| `part:ApplyImpulse(vector)` | method | A push in kg·m/s: adds `vector / Mass` to the velocity. Multiply by `Mass` to change the speed by an exact amount. |
| `model.Velocity`, `model.Rotation` | vector | An unfrozen Model's speed and rotation. Setting `Velocity` on any part of an unfrozen Model moves the whole Model. |

```slc
-- a trap: the bridge falls when the player steps on it
local bridge = workspace.Bridge
bridge.Touched:Connect(function()
    after(0.5, function() bridge.Frozen = false end)
end)
```

```slc
-- a cannon that throws balls
every(2, function()
    local ball = new("Part", workspace)
    ball.Shape = "Sphere"
    ball.Size = Vector(0.6, 0.6, 0.6)
    ball.Position = workspace.Cannon.Position + Vector(0, 1, 0)
    ball.Frozen = false
    ball.Velocity = Vector(0, 6, -14)
    after(10, function() ball:Destroy() end)
end)
```

```slc
-- an explosion that blows crates away (the same speed for light and heavy crates)
local center = workspace.Bomb.Position
for crate in workspace.Crates:GetChildren() do
    local away = crate.Position - center
    crate.Frozen = false
    crate:ApplyImpulse((away.Unit * 12 + Vector(0, 8, 0)) * crate.Mass)
end
```

## How it works

The physics runs at a fixed rate with a **sequential impulse** solver (12 iterations): contacts between convex shapes are found with the separating axis test, then the solver pushes the bodies apart with friction (two directions per contact), bounce and a little position correction, so stacks stay steady. Sleeping bodies hold still like the ground for the bodies on top of them.

## In the save file

Parts, MeshParts and Models have a `frozen 1` or `frozen 0` line. Files from older versions don't have it, so everything in them stays frozen, exactly as before.

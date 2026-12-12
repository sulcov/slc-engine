# Physics: Frozen and unfrozen parts

Every Part and MeshPart has a **Frozen** setting (Properties → **PHYSICS** → **FROZEN**).

- **Frozen** (the default) objects stay exactly where you put them. Floors, walls, buildings and platforms should be frozen.
- **Unfrozen** objects are moved by physics in the game: they **fall** with gravity, **land** on other objects, **stack**, **slide** and slow down with friction, and the **player can push** them.

Untick **FROZEN** on a crate, press `F5`, and walk into it.

## How it behaves

| | |
|---|---|
| Gravity | Workspace **Gravity** (20 m/s² by default), the same as the player |
| Landing | Objects stop on anything solid, including other unfrozen objects (so they stack). Hard landings bounce a little. |
| Ramps | Objects rest on ramps |
| Friction | Objects on the ground slow down quickly; in the air they keep their speed |
| Pushing | Walking into an object pushes it. Heavy objects move slower: an object of 1 m³ moves at walking speed, an object of 2×2×2 m (8 m³) at about a seventh of it. |
| Resting | Objects that stopped moving go to sleep and cost nothing until something touches them or the floor under them disappears |
| Falling out | Objects that fall 200 m below the world stop being simulated |

**Mass** is the object's volume in m³ (at least 0.05). It decides how hard objects are to push and how much `ApplyImpulse` moves them.

### What it doesn't do (yet)

Objects **don't tip over or roll**: they keep their rotation while they move, and collisions use the box around the object (like the player's). A sphere slides instead of rolling. Unfrozen objects don't push each other sideways, and they don't carry objects or the player standing on them.

Objects with the **Spin**, **Bob** or **Collectible** behavior are always treated as frozen, because the behavior moves them.

## Scripts

| | Type | |
|---|---|---|
| `part.Frozen` | boolean | Read and set. Unfreezing an object in the game makes it fall. |
| `part.Velocity` | vector | Its speed in m/s. Setting it launches the object. |
| `part.Mass` | number | Read-only |
| `part:ApplyImpulse(vector)` | method | A push: adds `vector / Mass` to the velocity |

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
-- an explosion that blows crates away
local center = workspace.Bomb.Position
for crate in workspace.Crates:GetChildren() do
    local away = crate.Position - center
    crate.Frozen = false
    crate:ApplyImpulse(away.Unit * 12 + Vector(0, 8, 0))
end
```

## In the save file

Parts and MeshParts have a `frozen 1` or `frozen 0` line. Files from older versions don't have it, so everything in them stays frozen, exactly as before.

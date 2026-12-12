# Scripting (planned)

> **Status: design draft.** SLC Engine has no scripting yet. This page describes how scripts are meant to work with the object model, so the language and the engine can be designed together. Names and details may still change.

The scripting API is built on the same objects, names and properties you see in the Explorer and Properties panel. Anything you can do by hand in the editor should be possible from a script.

## The object model as scripts will see it

```
game
├── Workspace      (service)
├── Lighting       (service)
└── GameStorage    (service)
```

- `game` is the root of the scene.
- Services are reached by name: `game.Workspace`, `game.Lighting`, `game.GameStorage`.
- Every object is an **instance** with a `ClassName` (`Part`, `MeshPart`, `Light`, `Model`, `Folder`).
- Properties use the names from the [Object reference](objects.md): `Name`, `Parent`, `Position`, `Rotation`, `Size`, `Color`, `Texture`, `Solid`, `Visible`, `Behavior`, `Brightness`, `Range` and so on.
- Children can be reached by name: `game.Workspace.Crates`.

## Proposed API

The examples use neutral pseudocode. The final syntax depends on the language that is chosen.

### Finding objects

| Call | Returns |
|---|---|
| `obj:FindFirstChild(name)` | The first child with that name, or nothing |
| `obj:GetChildren()` | List of direct children |
| `obj:GetDescendants()` | List of everything inside, at any depth |
| `obj:IsA(className)` | True if the object is of that class |

### Changing the tree

| Call | Effect |
|---|---|
| `obj.Parent = game.Workspace` | Moves the object into the world. This is how GameStorage objects are spawned. |
| `obj.Parent = game.GameStorage` | Takes the object out of the world without deleting it |
| `obj:Clone()` | Returns a copy with everything inside it. The copy has no parent until one is set. |
| `obj:Destroy()` | Deletes the object and everything inside it |
| `model:PivotTo(position)` | Moves a Model (everything inside it) so its pivot is at `position` |
| `Instance.new(className)` | Creates a new object |

### Properties

```
local door = game.Workspace.House.Door
door.Color = Color(0.8, 0.2, 0.2)
door.Position = door.Position + Vector(0, 3, 0)
game.Lighting.Preset = "Night"
game.Workspace.Gravity = 9.8
```

### Events

| Event | Fires when |
|---|---|
| `part.Touched(player)` | The player touches the part |
| `part.Collected(player)` | The player collects a Collectible |
| `game.Started()` | Play mode starts |
| `every(seconds, fn)` | Repeatedly, on a timer |

### Example: spawning an enemy from GameStorage

```
local template = game.GameStorage.Enemy

game.Workspace.SpawnButton.Touched(function(player)
    local enemy = template:Clone()
    enemy.Parent = game.Workspace
    enemy:PivotTo(game.Workspace.SpawnPoint.Position)
end)
```

### Example: a door that opens

```
local door = game.Workspace.Door
local open = false

game.Workspace.Lever.Touched(function()
    open = not open
    door.Solid = not open
    door.Visible = not open
end)
```

## Where scripts will live

The plan is a new class, `Script`, that can be placed anywhere in the tree like any other object. Its source code would be saved in the scene, or in a `.slcs` file next to it. A script runs in play mode only, and only while it is inside Workspace (like everything else).

## Open questions

- **Language**: a custom language designed for SLC Engine, or an existing embeddable one. The object model above works with either.
- **Player access**: how scripts read and change the player (position, health, input).
- **Timing**: per-frame updates versus events only.
- **Safety**: limits so a broken script can't freeze the editor.

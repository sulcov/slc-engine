# Camera, scenes and scripts working together

Tools for bigger games: a camera you control, several scenes, and many scripts that talk to each other.

## Camera

`Camera` (also `game.Camera` and `workspace.Camera`) is what the player sees.

| Property | Type | |
|---|---|---|
| `Mode` | text | `"FirstPerson"` (default): the camera is the player's eyes. `"Fixed"`: it stays where `Position` and `LookAt` put it. |
| `Position` | vector | Where the camera is. In FirstPerson it follows the eyes (read it to know where they are). |
| `LookDirection` | vector | Where it looks |
| `FieldOfView` | number | Degrees, 10–120. Default 70. Smaller = zoomed in. Works in both modes. |

| Method | |
|---|---|
| `Camera:LookAt(point)` | Turns the camera towards a point (from its Position) |

With a **Fixed** camera the mouse cursor is free all the time, so the player can click the GUI and objects in the world. `Controls.Target` tells which object is under the cursor. The player still walks with WASD unless you stop them with `game.Player.WalkSpeed = 0`.

```slc
-- sitting behind the counter: a fixed view of the window and the counter
Camera.Mode = "Fixed"
Camera.Position = workspace.CounterSeat.Position + Vector(0, 1.2, 0)
Camera:LookAt(workspace.Window.Position)
Camera.FieldOfView = 55
game.Player.WalkSpeed = 0

-- getting up again
gui.Leave.Clicked:Connect(function()
    Camera.Mode = "FirstPerson"
    game.Player.WalkSpeed = 5
end)
```

To turn the **player** (in FirstPerson), use `game.Player:LookAt(point)` or set `game.Player.LookDirection`.

## Scripts working together

A bigger game has several systems: money, the inventory, customers... Keep each in its own script and connect them with these three things.

### shared

`shared` is one map that every script sees. Put values in it, read them anywhere.

```slc
-- script "Economy"
shared.money = 250

-- script "Shop"
if shared.money >= price then
    shared.money -= price
end
```

`shared` starts empty at every TEST and is kept when you switch scenes with `game:LoadScene`.

### Signals: your own events

`Signal()` makes an event of your own. `:Connect(function)` listens, `:Fire(...)` calls every listener with the values you give.

```slc
shared.moneyChanged = Signal()

-- anywhere: listen
shared.moneyChanged:Connect(function(amount)
    gui.Money.Text = amount .. " $"
end)

-- anywhere: fire
shared.money += 30
shared.moneyChanged:Fire(shared.money)
```

### Modules

A **module** is a Script with **Module** turned on (Properties > MODULE). It doesn't run by itself. The first `require(module)` runs it and gives back what it returns. Every later `require` gives the same value, so all scripts share the module's lists, maps, functions and signals.

```slc
-- Script "Inventory" in GameStorage, with Module on
local inv = {items = [], changed = Signal()}

inv.add = function(name)
    inv.items:push(name)
    inv.changed:Fire(name)
end

inv.has = function(name)
    return inv.items:find(name) ~= nil
end

return inv
```

```slc
-- any other script
local inv = require(game.GameStorage.Inventory)
inv.changed:Connect(function(name) message("You got " .. name, 2) end)
inv.add("old radio")
```

Modules can require other modules. Two modules that require each other give an error.

## Switching scenes

A project can have more scenes (`.slc` files in the project folder, made with **NEW** / **SAVE** in the editor). During a test:

```slc
game:LoadScene("tunnels")                 -- tunnels.slc, the player at its player start
game:LoadScene("tunnels", "Entrance")     -- ...standing on the part called "Entrance"
print(game.SceneName)                     -- "tunnels"
```

What happens:

- the current scene's scripts, sounds and effects stop;
- the new scene loads, and its scripts start;
- **`shared` and `DataSave` are kept**, so carry the inventory and money there. The Camera goes back to FirstPerson;
- the scene switches after the current frame, so the code after `LoadScene` still runs.

When the test ends, the editor shows the scene you started from, and nothing is offered to keep.

## The player start

Scripts can move the player start, and `Respawn()` uses where it is now (and which way it faces):

```slc
local start = workspace["Player start"]
start.Position = workspace.Checkpoint.Position + Vector(0, 1, 0)
start.Rotation = Vector(0, 90, 0)
game.Player:Respawn()
```

## Good to know

- GUI elements made with `new()` and given a Parent are drawn on top of what was there before (later = on top), unless a ZIndex says otherwise. Moving an element to another parent doesn't change its order; use ZIndex for that.
- More about the mouse on the GUI, TextBoxes, scrolling and fonts: [GUI](gui.md).

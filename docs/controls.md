# Controls: keyboard and mouse in scripts

**Controls** tells scripts what the player does with the keyboard and the mouse: press E to open a door, click to shoot, hold Q to run a machine, scroll to zoom.

`Controls` can be used in any script (it is also `game.Controls`).

## Events

```slc
Controls.KeyPress:Connect(function(key)
    if key == "E" then
        print("E was pressed")
    end
end)
```

| Event | Fires | Passes |
|---|---|---|
| `Controls.KeyPress` | A key was pressed (once, not while held) | the key's name, e.g. `"E"` |
| `Controls.KeyRelease` | A key was let go | the key's name |
| `Controls.MousePress` | A mouse button was pressed | `"Left"`, `"Right"` or `"Middle"` |
| `Controls.MouseRelease` | A mouse button was let go | the button |
| `Controls.Scroll` | The mouse wheel turned | how much: positive = up, negative = down |

A click on a GUI button goes to the button's `Clicked` and not to `MousePress`. The click that only catches the mouse (after the window lost focus) doesn't count either.

## Checking at any moment

| | Type | |
|---|---|---|
| `Controls:IsDown(key)` | boolean | Is this key held down right now? |
| `Controls:IsMouseDown(button)` | boolean | `"Left"` (default), `"Right"` or `"Middle"` |
| `Controls.MousePosition` | vector | The mouse on the screen in pixels (x, y). When the mouse turns the camera, this is the middle of the screen (the crosshair). |
| `Controls.MouseMove` | vector | How far the mouse moved this frame (x, y) |
| `Controls.Target` | object / `nil` | The object under the crosshair (or under the free mouse) |
| `Controls.TargetPoint` | vector / `nil` | The exact point on it |
| `Controls.TargetDistance` | number / `nil` | How far away it is, in meters |
| `Controls.DefaultKeys` | boolean | `true` (default): **F** switches the flashlight and **R** restarts. Set it to `false` to use F and R in your own game. |

```slc
-- hold Shift + W for a turbo
game.Update:Connect(function(dt)
    if Controls:IsDown("Shift") and Controls:IsDown("W") then
        game.Player.SprintSpeed = 14
    else
        game.Player.SprintSpeed = 8.5
    end
end)
```

## Key names

| Keys | Names |
|---|---|
| Letters | `"A"` … `"Z"` |
| Digits | `"0"` … `"9"` |
| Others | `"Space"`, `"Shift"`, `"Ctrl"`, `"Alt"`, `"Enter"`, `"Tab"`, `"Backspace"`, `"Delete"`, `"Home"`, `"End"` |
| Arrows | `"Left"`, `"Right"`, `"Up"`, `"Down"` |

Names don't care about upper or lower case in `IsDown` (`"e"` works too). The events always pass them as in the table.

**Esc** always stops the game, and holding **Alt** frees the mouse for GUI buttons. W, A, S, D, Space, Shift and C / Ctrl still move the player; scripts see them too. To take the movement away (in a menu), set `game.Player.WalkSpeed = 0`.

## Examples

```slc
-- E opens the door you look at, if you are close enough
Controls.KeyPress:Connect(function(key)
    if key ~= "E" then return end
    local thing = Controls.Target
    if thing and thing.Name == "Door" and Controls.TargetDistance < 3 then
        thing.Solid = false
        thing.Visible = false
    end
end)
```

```slc
-- left click throws a ball where you look
Controls.MousePress:Connect(function(button)
    if button ~= "Left" then return end
    local ball = new("Part", workspace)
    ball.Shape = "Sphere"
    ball.Size = Vector(0.4, 0.4, 0.4)
    ball.Position = game.Player.Position + Vector(0, 1.5, 0) + game.Player.LookDirection
    ball.Frozen = false
    ball.Velocity = game.Player.LookDirection * 18
    after(5, function() ball:Destroy() end)
end)
```

```slc
-- number keys pick a color for what you look at
local colors = {["1"] = rgb(230, 60, 60), ["2"] = rgb(60, 200, 90), ["3"] = rgb(60, 120, 240)}
Controls.KeyPress:Connect(function(key)
    local c = colors[key]
    if c and Controls.Target then Controls.Target.Color = c end
end)
```

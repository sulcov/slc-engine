# Scripting with SLC

**SLC** is the scripting language of SLC Engine, written from scratch for the engine. It is small and easy to read, and anyone who knows Lua or Roblox Luau will feel at home.

```lua
-- make a part spin faster every time the player touches it
local part = workspace.Spinner
local speed = 1

part.Touched:Connect(function(player)
    speed += 1
    message("Speed: " .. speed, 1)
end)

game.Update:Connect(function(dt)
    part.Rotation = part.Rotation + Vector(0, 90 * speed * dt, 0)
end)
```

Contents:

1. [Scripts in the editor](#1-scripts-in-the-editor)
2. [The language](#2-the-language)
3. [Built-in functions](#3-built-in-functions)
4. [The game API](#4-the-game-api)
5. [Events and timers](#5-events-and-timers)
6. [Examples](#6-examples)
7. [Errors and debugging](#7-errors-and-debugging)
8. [Differences from Lua / Luau](#8-differences-from-lua--luau)

---

## 1. Scripts in the editor

### Creating a script

- Click **SCRIPT** in the Insert panel, or right-click in the Explorer and choose **INSERT SCRIPT**.
- The new script opens in the **code editor**, in a tab above the viewport.
- Like any object, a Script has a name and a parent. You can put it inside a Model or Folder.

### When scripts run

- Every **enabled** Script inside **Workspace** or **GUI** runs **once, from top to bottom, when you press Play**.
- Scripts in GameStorage, or with **ENABLED** turned off in Properties, don't run.
- What keeps a game alive after that first run are **events** (`part.Touched`, `game.Update`) and **timers** (`after`, `every`).
- When you stop playing, everything goes back to how it was. Objects created, moved or destroyed by scripts are restored.

### The code editor

| Action | How |
|---|---|
| Open a script | Double-click it in the Explorer, **EDIT SCRIPT** in Properties, or right-click → **EDIT SCRIPT** |
| Switch between the code and the 3D view | The **SCENE** and script tabs above the viewport |
| Close the script | The **x** on its tab |
| Select | Drag with the mouse, `Shift` + arrows, double-click a word, `Ctrl+A` |
| Copy / cut / paste | `Ctrl+C` / `Ctrl+X` / `Ctrl+V` |
| Undo / redo | `Ctrl+Z` / `Ctrl+Y` (or `Ctrl+Shift+Z`) |
| Duplicate a line | `Ctrl+D` |
| Indent / unindent | `Tab` / `Shift+Tab` (works on several selected lines) |
| Jump by words | `Ctrl` + left / right |
| Start / end of the line | `Home` (first press: the indentation) / `End` |
| Start / end of the script | `Ctrl+Home` / `Ctrl+End` |
| Scroll | Mouse wheel |

The editor highlights keywords, built-in names, text, numbers and comments, and indents automatically: after a line that opens a block (`then`, `do`, `function(...)`) the next line is indented, and typing `end` or `else` moves it back out.

**Live syntax check:** while you type, the bar under the code shows `NO SYNTAX ERRORS` or the first error with its line number, and that line turns red.

While the code editor has the keyboard, editor shortcuts like `Delete` or `W` go to the code. `Ctrl+S` (save) and `F5` (play) still work. Click the 3D view, the Explorer or Properties to give the keyboard back to the editor.

### The Output window

Under the viewport, **OUTPUT** shows:

- everything scripts `print()`,
- errors, in red, as `ScriptName:line: message`.

**Click an error** to open the script at that line. **CLEAR** empties the window. Click the **OUTPUT** title to fold it, and drag its top border to resize it. During play the last lines also appear for a few seconds in the bottom-left corner.

---

## 2. The language

### Comments

```lua
-- a comment until the end of the line
--[[ a comment
     over several lines ]]
```

### Values and types

| Type | Examples | Notes |
|---|---|---|
| `nil` | `nil` | "nothing" |
| `boolean` | `true`, `false` | |
| `number` | `5`, `-2.5`, `1e3`, `0xFF` | All numbers are decimals (64-bit) |
| `string` | `"hello"`, `'hi'` | Escapes: `\n`, `\t`, `\"`, `\\` |
| `list` | `[1, 2, 3]` | Ordered, starts at index **1** |
| `map` | `{name = "Bob", hp = 100}` | Key → value |
| `function` | `function(x) return x * 2 end` | Functions are values |
| `object` | `workspace.Platform` | A scene object (see [the game API](#4-the-game-api)) |
| `vector` | `Vector(1, 2, 3)` | Position, size, direction |
| `color` | `Color(1, 0.5, 0)`, `rgb(255, 128, 0)` | |
| `event` | `part.Touched` | Something you can `:Connect` to |

Only `nil` and `false` count as false in conditions. `0` and `""` count as true.

### Variables

```lua
local score = 0          -- a local variable (visible in this block and inside it)
local a, b = 1, 2        -- several at once
lives = 3                -- without 'local': global for the whole script
score = score + 10
score += 10              -- also -=, *=, /=
```

Using a variable that was never set is an error (`'x' is not defined`), which catches typos early. Use `local x = nil` if you want an empty variable.

### Operators

| Operators | Meaning |
|---|---|
| `+ - * / % ^` | Math (`%` remainder, `^` power) |
| `..` | Join text: `"Score: " .. score` (numbers are converted automatically) |
| `== !=` (or `~=`) | Equal / not equal |
| `< > <= >=` | Compare numbers or text |
| `and or not` | Logic. `x and y or z` works like "if x then y else z". |
| `#` | Length of text, a list or a map |
| `-` | Negative number or vector |

Vectors and colors support `+`, `-`, `*` and `/` with each other and with numbers: `pos + Vector(0, 1, 0)`, `dir * 5`.

Precedence, from lowest to highest: `or` → `and` → comparisons → `..` → `+ -` → `* / %` → unary `not - #` → `^`.

### If

```lua
if hp <= 0 then
    print("dead")
elseif hp < 20 then
    print("almost dead")
else
    print("fine")
end
```

### Loops

```lua
for i = 1, 10 do print(i) end           -- 1, 2, ..., 10
for i = 10, 1, -2 do print(i) end       -- 10, 8, 6, 4, 2

for item in ["a", "b"] do print(item) end            -- the values of a list
for i, item in ["a", "b"] do print(i, item) end      -- position and value
for key, value in {x = 1, y = 2} do print(key, value) end
for child in workspace:GetChildren() do print(child.Name) end

while lives > 0 do
    lives -= 1
end
```

`break` leaves a loop, `continue` jumps to its next round.

### Functions

```lua
function add(a, b)
    return a + b
end

local function shout(text)      -- local function
    print(text:upper() .. "!")
end

local double = function(x) return x * 2 end

print(add(2, 3), double(4))
```

- Missing arguments are `nil`. Extra arguments are ignored.
- A function returns **one** value (`return x`).
- Functions remember the variables around them (closures):

```lua
local function makeCounter()
    local n = 0
    return function()
        n += 1
        return n
    end
end
local nextNumber = makeCounter()
print(nextNumber(), nextNumber())   -- 1  2
```

### Lists

```lua
local fruits = ["apple", "pear"]
fruits:push("plum")            -- add to the end
print(fruits[1], #fruits)      -- apple  3
fruits[2] = "kiwi"
local last = fruits:pop()      -- removes and returns "plum"
```

| Method | Does |
|---|---|
| `list:push(v)` | Adds to the end |
| `list:pop()` | Removes and returns the last item |
| `list:insert(i, v)` | Inserts at position `i` |
| `list:remove(i)` | Removes and returns the item at `i` |
| `list:find(v)` | Position of `v`, or `nil` |
| `list:contains(v)` | `true` / `false` |
| `list:join(sep)` | Text of all items, e.g. `"1-2"` for `[1, 2]` and `"-"` |
| `list:sort()` | Sorts numbers or text |
| `list:clear()` | Removes everything |
| `list:copy()` | A new list with the same items |

Reading past the end gives `nil`. Writing to position `#list + 1` adds an item.

### Maps

```lua
local player = {name = "Bob", hp = 100}
player.hp -= 10
player["coins"] = 5
player.name = nil              -- removes the key
print(player:has("coins"), player:keys())
```

| Method | Does |
|---|---|
| `map:keys()` | List of keys (sorted) |
| `map:values()` | List of values |
| `map:has(key)` | `true` / `false` |
| `map:remove(key)` | Removes the key |

Maps can hold functions, which gives simple objects. `obj:method()` passes the map as `self`:

```lua
local door = {open = false}
function door:toggle()
    self.open = not self.open
end
door:toggle()
```

### Text

```lua
local s = "Hello"
print(#s, s:upper(), s:lower(), s:sub(2, 4), s[1])   -- 5 HELLO hello ell H
```

| Method | Does |
|---|---|
| `s:upper()`, `s:lower()` | Upper / lower case |
| `s:sub(i, j)` | Characters `i` to `j` (negative = from the end) |
| `s:find(text)` | Position of `text`, or `nil` |
| `s:split(sep)` | List of parts: `"a,b"` split by `","` gives `["a", "b"]` |
| `s:trim()` | Without spaces at both ends |
| `s:rep(n)` | Repeated `n` times |
| `s:startsWith(t)`, `s:endsWith(t)` | `true` / `false` |
| `s:len()` | Same as `#s` |

To call a method directly on a literal, wrap it in parentheses: `("a,b"):split(",")`, `([3, 1, 2]):join(" ")`.

---

## 3. Built-in functions

| Function | Does |
|---|---|
| `print(...)` | Writes values to the Output window |
| `message(text, seconds)` | Shows big text in the middle of the screen (default 3 s) |
| `tostring(v)`, `tonumber(text)` | Convert. `tonumber` returns `nil` if the text isn't a number. |
| `type(v)` | `"nil"`, `"boolean"`, `"number"`, `"string"`, `"list"`, `"map"`, `"function"`, `"object"`, `"vector"`, `"color"`, `"event"` |
| `error(text)` | Stops with an error |
| `time()` | Seconds since play started |
| `after(seconds, fn)` | Calls `fn` once, later. Returns a timer. |
| `every(seconds, fn)` | Calls `fn` repeatedly. Returns a timer. |
| `new(className, parent)` | Creates `"Part"`, `"Light"`, `"Model"`, `"Folder"`, `"Sound"`, `"Frame"`, `"TextLabel"`, `"TextButton"`, `"ImageLabel"` or `"Effect"`. `parent` is optional. |
| `Vector(x, y, z)` | A vector |
| `Color(r, g, b)` | A color, 0–1 |
| `rgb(r, g, b)` | A color, 0–255 |

### math

`math.floor`, `math.ceil`, `math.round`, `math.abs`, `math.sqrt`, `math.sin`, `math.cos`, `math.tan`, `math.atan2(y, x)`, `math.rad`, `math.deg`, `math.min(...)`, `math.max(...)`, `math.clamp(x, min, max)`, `math.pi`, `math.huge`.

`math.random()` gives a decimal from 0 to 1. `math.random(n)` gives a whole number from 1 to `n`. `math.random(a, b)` gives a whole number from `a` to `b`.

### Vectors and colors

| | |
|---|---|
| `v.X`, `v.Y`, `v.Z` | Parts of a vector |
| `v.Magnitude` | Length |
| `v.Unit` | Same direction, length 1 |
| `v:Dot(w)`, `v:Cross(w)` | Dot / cross product |
| `v:Lerp(w, t)` | Blend between `v` and `w` (`t` from 0 to 1) |
| `c.R`, `c.G`, `c.B` | Parts of a color (0–1) |

Vectors and colors can't be changed in place. `part.Position.Y = 5` is an error. Make a new one instead:

```lua
local p = part.Position
part.Position = Vector(p.X, 5, p.Z)
```

---

## 4. The game API

### Global names

| Name | Is |
|---|---|
| `game` | The root of everything |
| `workspace` | Same as `game.Workspace` |
| `gui` | Same as `game.GUI` |
| `Controls` | Keyboard and mouse. See [Controls](controls.md). |
| `DataSave` | What the game remembers between plays. See [DataSave](datasave.md). |
| `script` | The Script object that is running (e.g. `script.Parent`) |

### game

| Property | |
|---|---|
| `game.Workspace`, `game.Lighting`, `game.GameStorage`, `game.GUI` | The services |
| `game.Controls`, `game.DataSave` | Same as `Controls` and `DataSave` |
| `game.Player` | The player |
| `game.Update` | Event fired every frame with the frame time `dt` |
| `game.Time` | Seconds since play started |

### Finding objects

Children can be reached by name with a dot, like in Roblox:

```lua
local crate = workspace.Crates["Crate 1"]   -- names with spaces: use [ ]
local lamp = workspace.Lamp
```

If no child has that name, you get an error. Use `FindFirstChild` when the object might not exist:

```lua
local door = workspace:FindFirstChild("Door")
if door then door.Visible = false end
```

### Methods of every object

| Method | Does |
|---|---|
| `obj:FindFirstChild(name)` | The child with that name, or `nil`. `obj:FindFirstChild(name, true)` also searches deeper. |
| `obj:GetChildren()` | List of children |
| `obj:GetDescendants()` | List of everything inside, at any depth |
| `obj:IsA(className)` | `true` if the class matches. `"BasePart"` matches Part and MeshPart. |
| `obj:Clone()` | A copy with everything inside. Its `Parent` is `nil` until you set it. |
| `obj:Destroy()` | Removes the object with everything inside |
| `obj:GetPivot()` | Its position (for a Model: the center of everything inside) |
| `obj:PivotTo(vector)` | Moves it (a Model moves all its children) |
| `part:LookAt(vector)` | Turns a part around Y to face a point |

Services (`Workspace`, `GameStorage`, `Lighting`) have `FindFirstChild`, `GetChildren`, `GetDescendants` and `IsA`.

### Properties of every object

| Property | Type | |
|---|---|---|
| `Name` | text | Readable and writable |
| `Parent` | object / `nil` | Setting it moves the object. `nil` takes it out of the tree. |
| `ClassName` | text | `"Part"`, `"MeshPart"`, `"Light"`, `"Model"`, `"Folder"`, `"Script"`, `"Sound"`, `"Frame"`, `"TextLabel"`, `"TextButton"`, `"ImageLabel"`, `"Effect"`, `"Workspace"`, … Read-only. |

Moving objects between **GameStorage** and **Workspace** is how you spawn and hide things:

```lua
local enemy = game.GameStorage.Enemy:Clone()
enemy.Parent = workspace           -- now it's in the world
-- ...
enemy.Parent = game.GameStorage    -- gone from the world, but not destroyed
```

### Part and MeshPart

| Property | Type | |
|---|---|---|
| `Position` | vector | Center |
| `Rotation` | vector | Degrees |
| `Size` | vector | Size (for a MeshPart: scale) |
| `Color` | color | |
| `Texture` | text | Path of an image in `assets`, `""` = none |
| `Tiling` | number | Texture repeats per meter |
| `Solid` | boolean | The player collides with it |
| `Visible` | boolean | |
| `Glow` | boolean | |
| `Checker` | boolean | |
| `CastsShadow` | boolean | |
| `Behavior` | text | `"None"`, `"Spin"`, `"Bob"`, `"Collectible"`, `"Lava"`, `"Goal"` |
| `Shape` | text | Part only: `"Cube"`, `"Sphere"`, `"Cylinder"`, `"Pyramid"`, `"Ramp"` |
| `Mesh` | text | MeshPart only, read-only: the `.obj` path |
| `Touched` | event | Fires when the player starts touching it |
| `Frozen` | boolean | `false` = physics moves it (falls, slides, can be pushed). See [Physics](physics.md). |
| `Velocity` | vector | Speed of an unfrozen part. Setting it launches the part. |
| `Mass` | number | Its volume in m³. Read-only. |

| Method | |
|---|---|
| `part:ApplyImpulse(vector)` | Pushes an unfrozen part: adds `vector / Mass` to its velocity |

### Light

| Property | Type |
|---|---|
| `Position` | vector |
| `Color` | color |
| `Brightness` | number |
| `Range` | number |
| `Enabled` | boolean |

### Sound

`SoundFile`, `Volume`, `Pitch`, `Looped`, `Autoplay`, `Range`, `Playing`, `Paused` (read-only), `TimePosition`, `TimeLength` (read-only). Methods `:Play()`, `:Stop()`, `:Pause()`, `:Resume()`. Event `Ended`. Details and examples: [Sound](sound.md).

```lua
workspace.Music.Volume = 0.3
workspace.Explosion:Play()
```

### Effect

`Enabled`, `Rate`, `Burst`, `Limit`, `Area`, `LifeMin`, `LifeMax`, `SpeedMin`, `SpeedMax`, `Direction`, `Spread`, `Gravity`, `Drag`, `Look`, `Glow`, `StartSize`, `EndSize`, `StartOpacity`, `EndOpacity`, `StartColor`, `EndColor`, `Position`, `Count` (read-only), `Preset` (set only). Methods `:Emit(count)` and `:Clear()`. Details: [VFX maker](vfx.md).

```lua
workspace.Torch.Fire.Enabled = false
workspace.Boom:Emit(60)
```

### Controls and DataSave

Keyboard and mouse: [Controls](controls.md). Saving progress: [DataSave](datasave.md).

```lua
Controls.KeyPress:Connect(function(key) print(key) end)
DataSave:Set("coins", DataSave:Get("coins", 0) + 1)
```

### GUI elements

Frame, TextLabel, TextButton and ImageLabel: `Position`, `PositionScale`, `Size`, `SizeScale`, `AnchorPoint` (vectors, x and y), `Visible`, `BackgroundColor`, `BackgroundOpacity`, `BorderSize`, `BorderColor`, `AbsolutePosition`, `AbsoluteSize` (read-only). Text elements add `Text`, `TextColor`, `TextSize`, `TextAlign`; ImageLabel adds `Image`; TextButton has the event `Clicked`. Details and examples: [GUI](gui.md).

```lua
gui.Score.Text = "Score: " .. points
gui.Menu.Play.Clicked:Connect(function() gui.Menu.Visible = false end)
```

### Model and Folder

| Property | |
|---|---|
| `Pivot` | Center of everything inside. Setting it moves all children (same as `:PivotTo`). |

### Script

| Property | |
|---|---|
| `Enabled` | Turning it off doesn't stop a script that is already running |
| `Source` | The code, read-only |

### Workspace

| Property | |
|---|---|
| `Gravity` | Number, m/s² |

### Lighting

`Preset` (`"Day"`, `"Sunset"`, `"Night"`, `"Fog"`; setting it resets the other values), `SunHeight`, `SunAngle`, `SunPower`, `SunColor`, `Ambient`, `SkyTop`, `SkyHorizon`, `FogColor`, `FogDensity`, `Shadows`, `ShadowDarkness`, `SunDisc`.

```lua
game.Lighting.Preset = "Night"
game.Lighting.FogDensity = 0.08
```

### Player

`game.Player`, also passed to `Touched` handlers.

| Property | Type | |
|---|---|---|
| `Position` | vector | Feet position. Setting it teleports the player. |
| `Velocity` | vector | Setting it launches the player (e.g. a jump pad) |
| `WalkSpeed` | number | Default 5 |
| `SprintSpeed` | number | Default 8.5 |
| `JumpPower` | number | Default 7 |
| `OnGround` | boolean | Read-only |
| `LookDirection` | vector | Where the camera looks. Read-only. |
| `MouseFree` | boolean | `true` shows the mouse cursor so the player can click GUI buttons (the camera stops turning). Default `false`. |

| Method | |
|---|---|
| `Player:Respawn()` | Back to the player start |

Speeds set by scripts are kept when the player respawns.

---

## 5. Events and timers

### Events

```lua
local connection = part.Touched:Connect(function(player)
    print("touched!")
end)
connection:Disconnect()   -- stop listening
```

| Event | Fires | Passes |
|---|---|---|
| `part.Touched` | When the player starts touching the part (once per contact) | the player |
| `game.Update` | Every frame | `dt`, the frame time in seconds |
| `button.Clicked` | When a TextButton is clicked | nothing |
| `sound.Ended` | When a Sound plays to its end | nothing |
| `Controls.KeyPress`, `Controls.KeyRelease` | A key is pressed / let go | the key's name |
| `Controls.MousePress`, `Controls.MouseRelease` | A mouse button is pressed / let go | `"Left"`, `"Right"` or `"Middle"` |
| `Controls.Scroll` | The mouse wheel turns | the amount |

`Touched` also works on parts that aren't Solid (pickups, invisible trigger zones).

### Timers

```lua
after(2, function() print("two seconds later") end)

local t = every(0.5, function() print("tick") end)
after(3, function() t:Stop() end)    -- stop the repeating timer
```

There is **no `wait()`** in SLC. Use `after` and `every` instead. Scripts never pause, so the game never freezes waiting for one.

---

## 6. Examples

### A door that opens with a button

```lua
local door = workspace.Door
local button = workspace.Button

button.Touched:Connect(function()
    door.Solid = false
    door.Visible = false
    message("The door is open!", 2)
    after(5, function()
        door.Solid = true
        door.Visible = true
    end)
end)
```

### A jump pad

```lua
workspace.JumpPad.Touched:Connect(function(player)
    player.Velocity = Vector(0, 18, 0)
end)
```

### A moving platform

```lua
local platform = workspace.Lift
local start = platform.Position

game.Update:Connect(function(dt)
    local y = math.sin(game.Time) * 3
    platform.Position = start + Vector(0, y + 3, 0)
end)
```

### Spawning enemies from GameStorage

```lua
local template = game.GameStorage.Enemy
local spawned = 0

every(5, function()
    if spawned >= 10 then return end
    local enemy = template:Clone()
    enemy.Position = Vector(math.random(-15, 15), 1, math.random(-15, 15))
    enemy.Parent = workspace
    spawned += 1
end)
```

### A timer on screen

```lua
local timeLeft = 60
every(1, function()
    timeLeft -= 1
    message(tostring(timeLeft), 0.9)
    if timeLeft == 0 then
        message("Time's up!", 3)
        game.Player:Respawn()
        timeLeft = 60
    end
end)
```

### Building with code

```lua
-- a staircase of 10 steps
for i = 1, 10 do
    local step = new("Part", workspace)
    step.Size = Vector(3, 0.5, 1)
    step.Position = Vector(10, i * 0.5, -i)
    step.Color = rgb(120 + i * 10, 90, 60)
end
```

---

## 7. Errors and debugging

- **Syntax errors** are shown in the code editor while you type, and in Properties for the selected Script. A script with a syntax error doesn't run.
- **Runtime errors** appear in Output as `ScriptName:line: message`. The failing function stops, but the game and other handlers continue. Click the error to jump to the line.
- **Endless loops** (`while true do end`) are stopped automatically after a few million steps, with an error.
- Calling a function from inside itself more than 200 levels deep is an error.
- Use `print()` to see what's happening. Lists, maps, vectors and objects print readably.

Common messages:

| Message | Meaning |
|---|---|
| `'x' is not defined` | A typo, or a variable used before it was set |
| `attempt to read 'Name' of nil` | The object doesn't exist. Check the name, or use `FindFirstChild`. |
| `'Foo' is not a property or child of Platform (Part)` | Misspelled property, or no child with that name |
| `use '..' to join text` | `"a" + 1` should be `"a" .. 1` |
| `expected 'end' to close 'if' at line 3` | A missing `end` |
| `this object was destroyed` | The object was `:Destroy()`ed earlier |

---

## 8. Differences from Lua / Luau

If you know Roblox scripting, most things work the same. The differences:

| Lua / Luau | SLC |
|---|---|
| Tables `{}` for lists and maps | Lists `[1, 2, 3]`, maps `{a = 1}` |
| `for i, v in ipairs(t)` / `pairs(t)` | `for i, v in list do` / `for k, v in map do` |
| `wait(2)` | `after(2, function() ... end)` |
| `Vector3.new(x, y, z)` | `Vector(x, y, z)` |
| `Color3.new(r, g, b)` / `Color3.fromRGB(...)` | `Color(r, g, b)` / `rgb(...)` |
| `Instance.new("Part")` | `new("Part")` |
| `game:GetService("Workspace")` | `game.Workspace` |
| `RunService.Heartbeat` | `game.Update` |
| `~=` | `!=` (`~=` works too) |
| Undefined variable = `nil` | Undefined variable = error |
| Multiple return values | One return value |
| — | `continue`, `+=`, `-=`, `*=`, `/=` |
| `table.insert(t, v)` | `list:push(v)` |

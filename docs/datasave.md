# DataSave: remembering progress

**DataSave** keeps values after the game ends: coins, the best time, unlocked levels, settings. The next time the game starts, they are still there.

```slc
local coins = DataSave:Get("coins", 0)     -- 0 when nothing is saved yet
coins = coins + 10
DataSave:Set("coins", coins)
```

## Methods

| | |
|---|---|
| `DataSave:Set(key, value)` | Saves a value under a name. `nil` removes it. |
| `DataSave:Get(key, default)` | The saved value, or `default` (or `nil`) when there is none |
| `DataSave:Has(key)` | `true` if something is saved under that name |
| `DataSave:Remove(key)` | Forgets one value |
| `DataSave:Add(key, amount)` | Adds to a saved number (starting from 0) and returns the new value. `amount` is 1 when left out. |
| `DataSave:Keys()` | A list of every saved name |
| `DataSave:Clear()` | Forgets everything |
| `DataSave.Count` | How many values are saved |

Keys are text. Values can be **numbers, text, true/false, lists, maps, vectors and colors**, also nested:

```slc
DataSave:Set("best", {time = 41.7, name = "Bob"})
DataSave:Set("checkpoint", Vector(12, 3, -40))
DataSave:Set("unlocked", ["Level 1", "Level 2"])

local best = DataSave:Get("best", {time = 999})
print(best.time)
```

Objects (parts, GUI elements...) can't be saved, because they don't exist any more next time. Save their name or position instead.

## Where it is kept

Each game has one small file in your settings folder, named after the project:

| System | File |
|---|---|
| Windows | `%APPDATA%\SLC Engine\saves\<project>.json` |
| Linux | `~/.config/slc-engine/saves/<project>.json` |

A built game keeps its saves in its own folder instead: see [Building your game](building.md#how-the-built-game-behaves).

It is written about once a second while something changes, and when the game stops.

**Playing in the editor uses the same save as the game**, so you can test that things are remembered. Select **Workspace** in the Explorer to see what is saved; **Clear saved data** starts from zero.

Play-tests made by Claude through MCP use a temporary save and never touch the real one.

## Examples

```slc
-- count how many times the game was played
local plays = DataSave:Add("plays")
message("Welcome back! Game number " .. plays, 3)
```

```slc
-- a checkpoint: touching the flag saves the spot, starting the game puts you back there
workspace.Flag.Touched:Connect(function()
    DataSave:Set("checkpoint", workspace.Flag.Position + Vector(0, 1, 0))
    message("Checkpoint!", 2)
end)
local spot = DataSave:Get("checkpoint")
if spot then game.Player.Position = spot end
```

```slc
-- the best time
local start = time()
workspace.Goal.Touched:Connect(function()
    local t = time() - start
    local best = DataSave:Get("bestTime", 9999)
    if t < best then
        DataSave:Set("bestTime", t)
        message("New record: " .. math.floor(t * 10) / 10 .. " s", 4)
    end
end)
```

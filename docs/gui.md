# GUI: frames, labels, buttons and images

The **GUI** service in the Explorer holds 2D elements that are drawn on top of the game: a score, a health bar, a main menu, a "You win!" screen, a picture.

| Class | Insert button | What it is |
|---|---|---|
| **Frame** | FRAME | A rectangle. Used as a background and to group other elements. |
| **TextLabel** | LABEL | Text (with an optional background) |
| **TextButton** | BUTTON | Text that can be clicked; scripts react with `Clicked` |
| **ImageLabel** | IMAGE | A picture from `assets` |

## Building a GUI

1. Click **FRAME**, **LABEL**, **BUTTON** or **IMAGE** in the Insert panel (or select **GUI** in the Explorer and use the buttons in Properties).
2. New elements go into **GUI**, or **inside the selected Frame**. Elements inside a Frame are placed relative to it and move with it.
3. **Click an element in the view** to select it and **drag it** to move it (with SNAP on, in steps of 5 pixels). The selected element has a blue outline and a white dot at its anchor point.
4. Set the text, colors and size in Properties.

The GUI is shown on top of the editor view, the same way as in the game. Elements later in the Explorer are drawn on top of earlier ones; children are drawn on top of their Frame.

Only GUI elements (and Scripts and Sounds) can be inside GUI, and GUI elements can only be inside GUI, a Frame or another GUI element, or in GameStorage (to show them later from a script).

## Position and size

Every element has a **Position** and a **Size**, each made of two parts:

- **pixels** (`POSITION`, `SIZE` in Properties)
- **a percentage of the parent** (`POS %`, `SIZE %`): of the screen for elements directly in GUI, of the Frame for elements inside a Frame

The final value is *percentage of the parent + pixels*. So the layout adapts to any window size:

| You want | Set |
|---|---|
| A 200×50 box, 20 pixels from the top-left corner | POSITION 20, 20 · SIZE 200, 50 |
| A bar across the whole top of the screen, 40 pixels high | POSITION 0, 0 · SIZE 0, 40 · SIZE % 100, 0 |
| A box in the exact middle | POS % 50, 50 · ANCHOR 0.5, 0.5 |
| A score in the top-right corner | POS % 100, 0 · POSITION -20, 20 · ANCHOR 1, 0 |
| A health bar that is 75 % full | the bar inside a Frame, SIZE % 75, 100 |

**ANCHOR** says which point of the element sits at its position: `0, 0` the top-left corner (default), `0.5, 0.5` the center, `1, 1` the bottom-right corner. The **PLACE** buttons (TL, T, TR, L, C, R, BL, B, BR) put an element in a corner, at an edge or in the middle of its parent in one click.

## Properties

| Property | Panel | File key | Type | Classes | Description |
|---|---|---|---|---|---|
| `Position` | POSITION | `gpos` (2nd, 4th value) | vector (x, y) | all | Pixels |
| `PositionScale` | POS % | `gpos` (1st, 3rd value) | vector (x, y) | all | Fraction of the parent: 0.5 = 50 % (the panel shows percent) |
| `Size` | SIZE | `gsize` (2nd, 4th value) | vector (w, h) | all | Pixels |
| `SizeScale` | SIZE % | `gsize` (1st, 3rd value) | vector (w, h) | all | Fraction of the parent |
| `AnchorPoint` | ANCHOR | `anchor` | vector (x, y) | all | 0–1 |
| `Visible` | VISIBLE | `visible` | boolean | all | Hidden elements hide everything inside them too |
| `BackgroundColor` (also `Color`) | COLOR | `color` | color | all | For an ImageLabel: TINT, multiplies the picture's colors |
| `BackgroundOpacity` | OPACITY | `bgalpha` | number | all | 0 = no background, 1 = solid |
| `BorderSize` | BORDER | `border` | number | all | Pixels, 0 = no border |
| `BorderColor` | BORDER C | `bordercolor` | color | all | |
| `Text` | TEXT | `text` | text | TextLabel, TextButton | Long text wraps onto more lines. `\n` starts a new line. |
| `TextColor` | TEXT C | `textcolor` | color | TextLabel, TextButton | |
| `TextSize` | SIZE (Text section) | `textsize` | number | TextLabel, TextButton | 1–16: the size of one pixel of the font. 2 = small, 3 = normal, 5 = big |
| `TextAlign` | ALIGN | `align` | text | TextLabel, TextButton | `"Left"`, `"Center"`, `"Right"` (file: 0, 1, 2) |
| `Image` | IMAGE | `texture` | text | ImageLabel | Path of an image in `assets` (stretched to the element) |
| `AbsolutePosition` | — | — | vector | all | Scripts, read-only: where it is on the screen now, in pixels |
| `AbsoluteSize` | — | — | vector | all | Scripts, read-only: its size on the screen now |
| `Clicked` | — | — | event | TextButton | Fires when the button is clicked |

Vectors for GUI use only x and y: `Vector(20, 40, 0)`.

Buttons get lighter when the mouse is over them and darker while they are held down.

## Clicking buttons in the game

In the game the mouse turns the camera, so there is no cursor. There are two ways to use the mouse for buttons:

- **Hold `Alt`**: the cursor appears and you can click. Let go of `Alt` to look around again.
- **From a script**: `game.Player.MouseFree = true` shows the cursor until the script sets it back to `false`. Good for menus.

The player can still walk with the keys while the mouse is free.

## Scripts

`gui` is a shortcut for `game.GUI`.

```lua
-- a score in the top-right corner
local score = new("TextLabel")
score.Text = "Score: 0"
score.TextSize = 4
score.TextAlign = "Right"
score.PositionScale = Vector(1, 0, 0)
score.AnchorPoint = Vector(1, 0, 0)
score.Position = Vector(-20, 20, 0)
score.Size = Vector(300, 40, 0)
score.Parent = gui

local points = 0
workspace.Coin.Touched:Connect(function()
    points += 10
    score.Text = "Score: " .. points
end)
```

```lua
-- a start menu: the game waits until START is clicked
local menu = gui.Menu                  -- a Frame with a TextButton "Start" inside
game.Player.MouseFree = true
game.Player.WalkSpeed = 0
menu.Start.Clicked:Connect(function()
    menu.Visible = false
    game.Player.MouseFree = false
    game.Player.WalkSpeed = 5
end)
```

```lua
-- a health bar: "Bar" is a Frame inside the Frame "Health"
local health = 100
local function hurt(amount)
    health = math.max(0, health - amount)
    gui.Health.Bar.SizeScale = Vector(health / 100, 1, 0)
    if health == 0 then message("Game over", 3) end
end
workspace.Spikes.Touched:Connect(function() hurt(25) end)
```

## In the save file

```
entity
id 21
class textbutton
parent 20
name PlayButton
gpos 0.5 0 1 -16
gsize 0 180 0 44
anchor 0.5 1
color 0.26 0.56 0.96
bgalpha 1
visible 1
text Click me
textcolor 1 1 1
textsize 3
align 1
end
```

`gpos` and `gsize` are *scale-x offset-x scale-y offset-y*, like Roblox's `UDim2`. The GUI service has the parent id `-4`.

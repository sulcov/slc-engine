# GUI: frames, labels, buttons, text boxes and images

The **GUI** service in the Explorer holds 2D elements that are drawn on top of the game: a score, a health bar, a main menu, a "You win!" screen, a picture.

| Class | Insert button | What it is |
|---|---|---|
| **Frame** | FRAME | A rectangle. Used as a background and to group other elements. |
| **TextLabel** | LABEL | Text (with an optional background) |
| **TextButton** | BUTTON | Text that can be clicked; scripts react with `Clicked` |
| **TextBox** | TEXTBOX | A field the player clicks and types into (a name, a price...) |
| **ImageLabel** | IMAGE | A picture from `assets` |

Every element can react to the mouse (MouseDown, MouseUp, MouseEnter, MouseLeave, Clicked), be turned (Rotation), go on top of others (ZIndex), and cut off or scroll what is inside it.

## Building a GUI

1. Right-click **GUI** in the Explorer > **Insert** and choose **Frame**, **Label**, **Button**, **Text box** or **Image** (or select **GUI** and use the buttons in Properties).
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

**Anchor** says which point of the element sits at its position: `0, 0` the top-left corner (default), `0.5, 0.5` the center, `1, 1` the bottom-right corner. The **Place** buttons (TL, T, TR, L, C, R, BL, B, BR) put an element in a corner, at an edge or in the middle of its parent in one click.

### New elements

A GUI element made by `new()` (or Insert) starts in the top-left corner, at **Position 20, 20**, with these sizes:

| Class | Size | Looks |
|---|---|---|
| Frame | 240 × 140 | Dark, 80 % opaque |
| TextLabel | 200 × 40 | No background, text "Label", TextSize 3 |
| TextButton | 180 × 44 | Blue, text "Button", TextSize 3 |
| TextBox | 220 × 40 | Light, blue border, hint "Type here...", TextSize 2 |
| ImageLabel | 120 × 120 | No picture, white tint |

Set `Position` and `Size` (or the % versions) right after `new()` to place it.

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
| `ZIndex` | Z INDEX | `zindex` | number | all | Higher = on top of its brothers and sisters (same parent). Default 0; equal ones: the later one is on top. |
| `Rotation` | ROTATION | `grot` | number | all | Degrees, clockwise, around the element's centre. Everything inside turns with it. |
| `ClipChildren` | CLIP KIDS | `clipchildren` | boolean | all | What is inside is cut off at the element's edges (and can't be clicked outside them) |
| `Scrollable` | SCROLLABLE | `scrollable` | boolean | all | The mouse wheel over it scrolls what is inside (cuts it off too) |
| `ScrollY` | — | — | number | all | Scripts: how far it is scrolled, in pixels (0 = top) |
| `ScrollHeight` | — | — | number | all | Scripts, read-only: how tall the content is |
| `MousePassThrough` | MOUSE PASSES THROUGH | `mousepass` | boolean | all | The mouse ignores it and reaches what is below (for something you drag) |
| `Text` | TEXT | `text` | text | TextLabel, TextButton, TextBox | Long text wraps onto more lines. `\n` starts a new line. |
| `TextColor` | TEXT C | `textcolor` | color | text elements | |
| `TextTransparency` | SEE-THROUGH | `texttransparency` | number | text elements | 0 = solid text (default), 1 = invisible. Fade text in and out with it. |
| `TextSize` | SIZE (Text section) | `textsize` | number | text elements | A line is 9 × TextSize pixels tall. Pixel font: whole numbers 1–16 (2 = small, 3 = normal, 5 = big). Other fonts: 0.5–16 in steps of 0.1. |
| `Font` | FONT | `font` | text | text elements | `"Pixel"` (default), `"Sans"`, `"Bold"`, `"Mono"`, `"Title"` (file: 0–4). See [Fonts](#fonts). |
| `TextAlign` | ALIGN | `align` | text | text elements | `"Left"`, `"Center"`, `"Right"` (file: 0, 1, 2) |
| `PlaceholderText` | HINT | `placeholder` | text | TextBox | Grey text shown while it is empty |
| `NumbersOnly` | NUMBERS ONLY | `numbersonly` | boolean | TextBox | Only digits, `-` and `.` can be typed |
| `Focused` | — | — | boolean | TextBox | Scripts, read-only: is the player typing in it? |
| `Image` | IMAGE | `texture` | text | ImageLabel | Path of an image in `assets` (stretched to the element) |
| `AbsolutePosition` | — | — | vector | all | Scripts, read-only: where it is on the screen now, in pixels (before Rotation) |
| `AbsoluteSize` | — | — | vector | all | Scripts, read-only: its size on the screen now |

### Events and methods

| Name | Classes | |
|---|---|---|
| `Clicked` | all | Pressed and let go over the same element (left button) |
| `RightClicked` | all | `(x, y)`: the right mouse button |
| `MouseDown`, `MouseUp` | all | `(x, y)`: the left button goes down / up over it. MouseUp fires on the element under the mouse, even if the press started somewhere else, so you can drop things on it. |
| `MouseEnter`, `MouseLeave` | all | The mouse comes over it / leaves it |
| `TextChanged` | TextBox | `(text)`: after every typed letter |
| `Submitted` | TextBox | `(text)`: the player pressed Enter |
| `:Focus()`, `:Release()` | TextBox | Start / stop typing in it from a script |

`(x, y)` are screen pixels, like `Controls.MousePosition`.

**Which element gets the mouse:** the topmost one under the mouse that takes it. Buttons and TextBoxes always do; other elements do when they have a background or an image (BackgroundOpacity above 0). Elements with **MousePassThrough** never do, so the mouse goes to what is below them. Text labels without a background let the mouse through too.

Vectors for GUI use only x and y: `Vector(20, 40, 0)`.

Buttons get lighter when the mouse is over them and darker while they are held down.

## Fonts

Text elements have five fonts. **Pixel** is the engine's own; the others are smooth and have Czech and other European letters (č, ř, ž, ü, é, ß...).

| Font | Looks | Good for |
|---|---|---|
| `Pixel` | The blocky engine font (letters A–Z, digits, signs) | Retro games, the default |
| `Sans` | Clean modern letters (Inter) | Most text, long text |
| `Bold` | The same, thick (Inter Bold) | Titles of panels, buttons, prices |
| `Mono` | Every letter the same width (DejaVu Sans Mono) | Numbers in columns, codes, a terminal |
| `Title` | Tall and narrow (Anton) | Big headlines, signs, posters |

A line is 9 × TextSize pixels tall in every font, so switching the font keeps the layout. Smooth fonts look good at any size, including half sizes like 2.5.

## Typing: the TextBox

The player clicks a TextBox and types; a blinking cursor shows it is active. **Enter** sends the text (`Submitted`), **Esc** or a click elsewhere stops typing. While typing, the keys don't move the player or reach `Controls`.

```slc
-- haggling: the player types their price
local box = gui.Offer                  -- a TextBox with NumbersOnly on
box.PlaceholderText = "Your price"
box.Submitted:Connect(function(text)
    local price = tonumber(text)
    if price == nil then return end
    if price >= 80 then message("Deal!", 2) else message("Too low...", 2) end
    box.Text = ""
end)
```

## Drag and drop

MouseDown, MouseUp, MousePassThrough and ZIndex are all you need. The dragged item lets the mouse through, so the cell under it gets `MouseEnter` and `MouseUp`:

```slc
local item = gui.Bag.Item              -- an ImageLabel
local dragging = false
local over = nil                       -- the cell under the mouse

item.MouseDown:Connect(function()
    dragging = true
    item.MousePassThrough = true       -- the cells below get the mouse now
    item.ZIndex = 100                  -- on top of everything in the bag
end)

for cell in gui.Bag.Grid:GetChildren() do
    cell.MouseEnter:Connect(function() over = cell end)
    cell.MouseUp:Connect(function()
        if dragging then
            item.Position = cell.Position       -- snap into the cell
        end
    end)
end

Controls.MouseRelease:Connect(function()
    dragging = false
    item.MousePassThrough = false
    item.ZIndex = 1
end)

game.Update:Connect(function()
    if dragging then
        local m = Controls.MousePosition - gui.Bag.AbsolutePosition
        item.Position = m - item.Size / 2
    end
end)

-- R turns the item while dragging
Controls.KeyPress:Connect(function(key)
    if key == "R" and dragging then item.Rotation = (item.Rotation + 90) % 360 end
end)
```

## Long lists: scrolling

Turn on **Scrollable** on a Frame and put more inside it than fits. The mouse wheel over it scrolls, and what sticks out is cut off. Scripts can scroll it too: `list.ScrollY = 0` goes back to the top, `list.ScrollY = list.ScrollHeight` to the bottom.

**ClipChildren** only cuts off (no scrolling), e.g. for a window or a map that shows part of something bigger.

## Clicking buttons in the game

In the game the mouse turns the camera, so there is no cursor. There are three ways to use the mouse for buttons:

- **Hold `Alt`**: the cursor appears and you can click. Let go of `Alt` to look around again.
- **From a script**: `game.Player.MouseFree = true` shows the cursor until the script sets it back to `false`. Good for menus.
- **A fixed camera**: with `Camera.Mode = "Fixed"` the cursor is always free (see [Camera, scenes and scripts working together](game-toolkit.md#camera)).

The player can still walk with the keys while the mouse is free.

## Scripts

`gui` is a shortcut for `game.GUI`.

```slc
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

```slc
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

```slc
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

`gpos` and `gsize` are *scale-x offset-x scale-y offset-y*. The GUI service has the parent id `-4`.

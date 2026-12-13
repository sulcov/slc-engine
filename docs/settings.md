# Settings and themes

SLC Engine lets you choose its colors. The launcher and the editor share the same settings, so a theme you pick in one shows up in the other.

## Where to find them

- **Launcher:** **Settings** in the sidebar.
- **Editor:** the **Settings** button in the top bar (**Set** on smaller screens). It opens a window; close it with **X** or `Esc`.

Every change applies at once and is saved at once. There is no *Save* button.

## Ready-made themes

| Theme | Look |
|---|---|
| **SLC dark** | The default: dark gray with a blue accent |
| **Light** | Light gray panels, dark text |
| **Midnight** | Deep blue with violet |
| **Forest** | Dark green with lime |
| **Sunset** | Dark plum with orange |
| **Ocean** | Dark teal with cyan |
| **Candy** | Light pink with raspberry |
| **Terminal** | Black with bright green |
| **Contrast** | Pure black, white text and a yellow accent, for the best readability |

Each theme is shown as a small preview. Click one to use it.

## Your own theme

Click **Custom** and the **Theme designer** opens below the themes.

1. **Start from**: pick a ready-made theme with **<** and **>**, then **Copy it**. Your custom theme now has its colors.
2. Change any color with its three sliders: red, green and blue (0 to 255). The square next to the name shows the color.

| Color | Used for |
|---|---|
| **Background** | Panels |
| **Dark** | Edges, bars, the code editor and the output |
| **Headers** | Panel titles and sections |
| **Buttons** | Buttons and fields |
| **Hover** | A button under the mouse |
| **Pressed** | A button held down |
| **Accent** | The selection and highlights |
| **Text** | Text |
| **Dim text** | Hints and labels |
| **Test** | The **Test** button and *OK* messages |
| **Danger** | Errors and deleting |

Tips:
- Keep **Text** far from **Background** so everything stays easy to read.
- Text on colored buttons switches between white and black by itself, whichever reads better.
- On a light theme (a light **Background**), the code editor uses deeper syntax colors.

Your custom colors are kept even when you switch to another theme, so **Custom** brings them back.

## Testing

Under the themes:

| Setting | |
|---|---|
| **Start tests in fullscreen** | Every TEST switches to fullscreen and back to the window when it ends. `F11` switches any time. |
| **Show test hints** | The key hints at the bottom of a test (ESC = EDITOR...). They show for the first seconds anyway; off = only while `Tab` is held. |

## Graphics

| Setting | |
|---|---|
| **High quality (bloom, reflections, soft corners)** | The camera effects from [Graphics](graphics.md). Off = faster on slow graphics cards; materials still work. |

## Where settings are saved

In `settings.json` in the engine's settings folder (`%APPDATA%\SLC Engine` on Windows, `~/.config/slc-engine` on Linux, next to `launcher.ini`):

```json
{
  "theme": "LIGHT",
  "testFullscreen": false,
  "showTestHints": true,
  "playerName": "Pepa",
  "customTheme": {
    "BACKGROUND": "#2E1F24",
    "ACCENT": "#FF85FD",
    "TEXT": "#FAEBE0"
  }
}
```

`theme` is the name of a ready-made theme or `CUSTOM`; `playerName` is your name in [Multiplayer](multiplayer.md). Colors are written as `#RRGGBB`. You can edit the file by hand; a color that can't be read keeps its old value. Deleting the file brings back **SLC dark**.

Themes only change the editor and the launcher. Your games look the same whatever theme you use.

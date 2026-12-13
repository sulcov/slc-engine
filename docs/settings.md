# Settings and themes

SLC Engine lets you choose its colors. The launcher and the editor share the same settings, so a theme you pick in one shows up in the other.

## Where to find them

- **Launcher:** **SETTINGS** in the sidebar.
- **Editor:** the **SETTINGS** button in the top bar (**SET** on smaller screens). It opens a window; close it with **X** or `Esc`.

Every change applies at once and is saved at once. There is no *Save* button.

## Ready-made themes

| Theme | Look |
|---|---|
| **SLC DARK** | The default: dark gray with a blue accent |
| **LIGHT** | Light gray panels, dark text |
| **MIDNIGHT** | Deep blue with violet |
| **FOREST** | Dark green with lime |
| **SUNSET** | Dark plum with orange |
| **OCEAN** | Dark teal with cyan |
| **CANDY** | Light pink with raspberry |
| **TERMINAL** | Black with bright green |
| **CONTRAST** | Pure black, white text and a yellow accent, for the best readability |

Each theme is shown as a small preview. Click one to use it.

## Your own theme

Click **CUSTOM** and the **THEME DESIGNER** opens below the themes.

1. **START FROM**: pick a ready-made theme with **<** and **>**, then **COPY IT**. Your custom theme now has its colors.
2. Change any color with its three sliders: red, green and blue (0 to 255). The square next to the name shows the color.

| Color | Used for |
|---|---|
| **BACKGROUND** | Panels |
| **DARK** | Edges, bars, the code editor and the output |
| **HEADERS** | Panel titles and sections |
| **BUTTONS** | Buttons and fields |
| **HOVER** | A button under the mouse |
| **PRESSED** | A button held down |
| **ACCENT** | The selection and highlights |
| **TEXT** | Text |
| **DIM TEXT** | Hints and labels |
| **TEST** | The **TEST** button and *OK* messages |
| **DANGER** | Errors and deleting |

Tips:
- Keep **TEXT** far from **BACKGROUND** so everything stays easy to read.
- Text on colored buttons switches between white and black by itself, whichever reads better.
- On a light theme (a light **BACKGROUND**), the code editor uses deeper syntax colors.

Your custom colors are kept even when you switch to another theme, so **CUSTOM** brings them back.

## Testing

Under the themes:

| Setting | |
|---|---|
| **START TESTS IN FULLSCREEN** | Every TEST switches to fullscreen and back to the window when it ends. `F11` switches any time. |
| **SHOW TEST HINTS** | The key hints at the bottom of a test (ESC = EDITOR...). They show for the first seconds anyway; off = only while `Tab` is held. |

## Graphics

| Setting | |
|---|---|
| **HIGH QUALITY (BLOOM, REFLECTIONS, SOFT CORNERS)** | The camera effects from [Graphics](graphics.md). Off = faster on slow graphics cards; materials still work. |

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

`theme` is the name of a ready-made theme or `CUSTOM`; `playerName` is your name in [Multiplayer](multiplayer.md). Colors are written as `#RRGGBB`. You can edit the file by hand; a color that can't be read keeps its old value. Deleting the file brings back **SLC DARK**.

Themes only change the editor and the launcher. Your games look the same whatever theme you use.

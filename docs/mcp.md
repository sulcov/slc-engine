# Building with Claude (MCP)

SLC Engine has an **MCP server** built in. MCP (Model Context Protocol) is the open standard Claude uses to work with other programs. When it's connected, you can ask Claude to build in your game, for example:

- *"Open my project Crystal Run and build a tower of 10 jumping platforms with a goal at the top."*
- *"Add a score in the top-right corner and a coin that gives 10 points."*
- *"Make the crates unfrozen and test whether the player can push them."*
- *"Take a screenshot and tell me what could look better."*

Claude can then look at the scene, add and change objects, write SLC scripts, set up lighting, GUI and sounds, take pictures of the scene and **play-test** the game to check that its scripts work.

## Connecting

The MCP server runs on your computer, so you need the **Claude desktop app** (Windows or Mac) or **Claude Code**. (The claude.ai website and the phone app can't start programs on your computer.)

### Claude desktop app: one click

1. Install the Claude app from [claude.ai/download](https://claude.ai/download) if you don't have it yet.
2. Start SLC Engine and click **Claude (AI)** in the launcher's sidebar.
3. Click **Connect**. SLC Engine adds itself to Claude's settings file (`%APPDATA%\Claude\claude_desktop_config.json`) and keeps everything else in it. A backup of the old file is saved next to it as `.bak`.
4. **Quit Claude completely** (also from the tray icon next to the clock) and start it again.
5. In a new chat, Claude now has the SLC Engine tools. Ask it to build something.

If you move `SLCEngine.exe` to another folder, click **Connect again**. Updates keep the same file, so they don't need it.

### Claude Code

Run the command shown on the CLAUDE page (the **Copy** button copies it):

```
claude mcp add slc-engine -- "C:\Games\SLC Engine\SLCEngine.exe" --mcp
```

### By hand

Add this to `claude_desktop_config.json` (or any MCP client's configuration), with the real path of your exe. **Copy JSON** on the CLAUDE page copies it with the right path:

```json
{
  "mcpServers": {
    "slc-engine": {
      "command": "C:\\Games\\SLC Engine\\SLCEngine.exe",
      "args": ["--mcp"]
    }
  }
}
```

## How it works

`SLCEngine.exe --mcp` starts the engine without a window and talks to Claude through its standard input and output. It uses the same projects as the launcher (the list in `launcher.ini`) and starts with the **project you used last**. Claude can switch to another project, or create a new one.

- **The AI light shows the connection.** In the editor's top-right corner, **AI** is:
  - **green** when Claude is connected,
  - **pulsing green** while Claude is working on your project; a badge in the view and the status bar show what it is doing, for example *CLAUDE: added #16 Workspace/Tower*,
  - **red** when Claude isn't connected. If the connection is lost (Claude was closed, or something went wrong), the view also shows *CLAUDE DISCONNECTED* in red.
  
  If Claude works on another project, the badge says which. The launcher shows *AI CONNECTED* (green) or *AI NOT CONNECTED* (red) under the CLAUDE (AI) button.
- **Every change is saved at once.** If the project is open in the editor, the editor loads the change automatically. The status bar says *"UPDATED FROM DISK"*.
- **Ctrl+Z in the editor** undoes a change Claude made. Claude can also undo its own last change.
- **Your unsaved work is safe:** if you have unsaved changes when Claude changes the file, the editor doesn't load over them. It shows a warning instead. Save to keep yours, or click **Open** to load Claude's version.
- Play-tests run invisibly in the background. They never take over your mouse, and nothing is heard.

## The tools

These are the tools Claude sees (you don't need to call them yourself):

| Tool | What it does |
|---|---|
| `read_docs` | Reads this documentation (it is built into the engine), so Claude knows the SLC language and every property |
| `list_projects`, `open_project`, `create_project` | Your projects |
| `list_scenes`, `open_scene` | The scenes of the open project |
| `get_scene` | The scene tree with ids, names and the main properties |
| `get_object` | Every property of one object, and a Script's code |
| `add_object`, `set_properties`, `delete_object`, `clone_object` | Building. Property names are the same as in SLC scripts: `Position`, `Size`, `Color`, `Frozen`, `Text`, … Lighting and Workspace are changed with `set_properties` too. |
| `run_slc` | Runs SLC code once, like a command bar: good for building many things with a loop. If it fails, the scene stays as it was. `DataSave` works here too (the game's own save file). |
| `check_slc` | Checks code for syntax errors |
| `screenshot` | A picture of the scene: an overview, the player's view, or any camera position. GUI elements are drawn on top. |
| `play_test` | Plays the game for a few seconds (optionally holding keys and clicking buttons) and reports script output, errors, every message shown, sounds and where the player ended up, with a picture of what the player sees: the HUD included (GUI, messages, the speedometer in a car) |
| `undo` | Takes back the last change |
| `list_assets`, `import_asset` | The models, images and sounds in `assets`, and copying new files in |

Objects are named by **id** (`12`), by **path** (`"Workspace/Crates/Crate 1"`) or by a **name** that only one object has.

## Troubleshooting

| Problem | Try |
|---|---|
| Claude doesn't show the SLC Engine tools | Quit Claude completely (tray icon → Quit) and start it again. Check the CLAUDE page says CONNECTED. |
| "Could not connect" / the server fails | Claude's logs are in `%APPDATA%\Claude\logs` (`mcp-server-slc-engine.log`). Start `SLCEngine.exe --mcp` in a terminal: it should print *"MCP server ready"* and wait. |
| CONNECT says the settings file has an error | `claude_desktop_config.json` isn't valid JSON (maybe edited by hand). Fix it, or open it from Claude → Settings → Developer → Edit Config. |
| Claude works on the wrong project | Tell it which one: *"Open the project Obby Tower"*. |
| The editor doesn't show Claude's changes | It only reloads when you have no unsaved changes. Save or click OPEN. Also make sure Claude works on the same scene (`list_scenes`). |

# Sound

Games sound better with sound. SLC Engine plays **WAV**, **OGG** and **MP3** files through **Sound** objects: music, footsteps, a beep when you pick up a crystal, a fire crackling in a fireplace.

## Adding a sound

1. **Import the file.** Click **IMPORT** (`Ctrl+I`) or drag a `.wav`, `.ogg` or `.mp3` file into the editor window. It is copied into `assets/sounds/` and a **Sound** object is created for it.
2. **Or insert an empty Sound** with **SOUND** in the Insert panel and choose the file in Properties → **FILE** (the `<` `>` arrows go through every sound in `assets/`).
3. Click **> PREVIEW** to hear it in the editor. Click **STOP** to stop it. You can also right-click the Sound in the Explorer → **PLAY SOUND**.

If a Sound is selected when you import a file, the file goes into that Sound instead of a new one.

## 2D and 3D sound

Where you put the Sound decides how it is heard:

| Where | How it sounds |
|---|---|
| In **Workspace**, a **Folder**, or **GUI** | **2D**: the same volume everywhere, in both ears. Good for music and interface sounds. |
| Inside a **Part**, **MeshPart** or **Light** (also through a Model in between) | **3D**: it comes from that object. It is louder close by, gets quieter towards **Range**, and is silent beyond it. It is louder in the ear that faces it. |

To make a 3D sound, select a part before you click **SOUND** or import the file, or drag the Sound onto the part in the Explorer. Properties tells you which one it is ("3D SOUND: IT COMES FROM Campfire...").

Sounds in **GameStorage** don't play. A playing Sound that is moved out of Workspace / GUI stops.

## Properties

| Property | Panel | File key | Type | Default | Description |
|---|---|---|---|---|---|
| `SoundFile` | FILE | `audio` | text | none | Path of a `.wav` / `.ogg` / `.mp3` in `assets` |
| `Volume` | VOLUME | `volume` | number | 0.5 | 0 = silent, 1 = as recorded, up to 2 |
| `Pitch` | PITCH | `pitch` | number | 1 | Speed and pitch together: 2 = twice as fast and an octave higher, 0.5 = slower and deeper |
| `Looped` | LOOPED | `looped` | boolean | off | Starts again at the end (music, engines, wind) |
| `Autoplay` | AUTOPLAY | `autoplay` | boolean | off | Starts by itself when the game starts |
| `Range` | RANGE | `range` | number | 30 | 3D sounds only: the distance in meters where it fades out completely |
| `Playing` | — | — | boolean | | Scripts: is it playing now? Setting `true` resumes, `false` pauses. |
| `Paused` | — | — | boolean | | Scripts, read-only |
| `TimePosition` | — | — | number | | Scripts: seconds into the sound. Can be set to jump. |
| `TimeLength` | — | — | number | | Scripts, read-only: the length of the file in seconds |

## Scripts

| | |
|---|---|
| `sound:Play()` | Plays from the start (restarts if it is already playing) |
| `sound:Stop()` | Stops it |
| `sound:Pause()` / `sound:Resume()` | Pauses and continues |
| `sound.Ended` | Event: the sound reached its end (not fired for looped sounds or `:Stop()`) |

```lua
-- a coin sound when the player touches a coin
local coin = workspace.Coin
coin.Touched:Connect(function()
    workspace.CoinSound:Play()
    coin.Parent = game.GameStorage
end)
```

```lua
-- music that starts again from a different song when one ends
local songs = [workspace.Song1, workspace.Song2]
local current = 1
for s in songs do
    s.Ended:Connect(function()
        current = current % #songs + 1
        songs[current]:Play()
    end)
end
songs[1]:Play()
```

```lua
-- a sound made by code: a beep that gets higher with every crystal
local beep = new("Sound", workspace)
beep.SoundFile = "assets/sounds/beep.wav"
local pitch = 1
workspace.Crystals.Crystal.Touched:Connect(function()
    beep.Pitch = pitch
    beep:Play()
    pitch = pitch + 0.1
end)
```

To play the same sound many times at once (several explosions), `:Clone()` the Sound, put the clone in Workspace and play it.

## File formats

| Format | Supported |
|---|---|
| `.wav` | PCM 8, 16, 24 and 32-bit, 32-bit float. Mono or stereo. Any sample rate. |
| `.ogg` | Ogg **Vorbis**, mono or stereo, any sample rate. (Ogg Opus is not supported.) |
| `.mp3` | MPEG-1/2 Layer III, mono or stereo, any bit rate |

Other formats (M4A, FLAC, Opus) can be converted, for example with [Audacity](https://www.audacityteam.org/) (File → Export).

The whole file is loaded into memory. A 3-minute stereo song takes about 60 MB, which is fine, but keep it in mind for many long files.

## Good to know

- Sounds are mixed by the engine itself (up to 128 at the same time) and played through Windows' standard sound output. If no sound device is found, the engine works normally but silently.
- Everything stops when you press `Esc` to leave play mode.
- Very loud combinations are softly limited instead of crackling.

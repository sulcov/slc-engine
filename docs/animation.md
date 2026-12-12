# Animation

Make things move on their own: doors that open, lifts that go up and down, spinning blades, a whole machine with moving parts. You make animations in the **animator** inside the editor, or bring them in from **Blender**.

## The Animation object

An **Animation** sits inside the thing it moves:

- inside a **part**, it moves that part;
- inside a **Model**, it can move the Model's parts, each in its own way.

An Animation is a list of **keys**. A key says where an object is at one moment. Between keys the object moves by itself. Keys are stored as a change from where the object was placed (its **rest pose**), so you can still move the whole animated model anywhere in your world.

| Property | Meaning |
|---|---|
| **Length** | How long one play takes, in seconds |
| **Speed** | `1` = normal, `2` = twice as fast, `0.5` = half, negative = backwards |
| **Looped** | Starts over when it reaches the end |
| **Autoplay** | Starts by itself when the test starts |

## The animator

1. Select a part or a Model and click **ANIMATION** in the Insert panel (or right-click > **INSERT ANIMATION**). The Animation goes into the Model the selection is in, and the **animator** opens under the view.
2. Click or drag on the timeline to put the **playhead** (the blue line) at a moment.
3. Move, turn or scale objects with the tools or in Properties. **Each change becomes a key at the playhead.** The first key of an object also gets a key at 0 s for its rest pose, so it moves from where it was.
4. Press **> PLAY** to watch it. **|<** goes back to the start.

While the animator is open, moving objects makes keys. It doesn't change where they are placed. Close it with **X** and everything goes back to its rest pose. To open it again, select the Animation and click **EDIT IN ANIMATOR** (or right-click > **EDIT ANIMATION**).

| Button | What it does |
|---|---|
| **+ KEY** | Keys the selected objects at the playhead (all of them if nothing in the animation is selected) |
| **- KEY** | Removes every key at the playhead |
| **EASE** | How the keys at the playhead go to the next key: **SMOOTH** (slow start and end), **LINEAR** (steady), **JUMP** (stays, then jumps) |
| **LOOP** | The Animation's Looped |
| **LENGTH** | The Animation's Length |

The timeline has a row for all keys and one per moved object. Click an object's name to select it. While you scrub, the playhead snaps to keys and to 0.05 s steps. `Ctrl+Z` undoes keys like any other change.

## From Blender

Import a **glTF** file (`.glb` or `.gltf`) with **IMPORT** or by dragging it into the window. In Blender: *File > Export > glTF 2.0*. The **.glb** format is the easiest, because it is a single file.

You get:

- a **Model** named after the file;
- a **MeshPart** for every object with a mesh, with its position, rotation, size, material color and texture. Each keeps its own origin, so things turn around the same point as in Blender;
- an **Animation** for every animation (Blender *Action*). The first one has **Autoplay** and **Looped** on, so it plays as soon as you press TEST.

Object animation is baked into keys (up to 30 a second, fewer where the movement is steady), with parents and children worked out. Afterwards you can edit the keys in the animator like any others. The meshes are saved as `.obj` files in `assets/models/<file name>/`.

Not supported yet:

- **Bone (armature) animation**: the mesh comes in at its rest pose and the Output says so. In Blender, animate the objects themselves instead (Object mode).
- **Shape keys** (morph targets).

## Scripting

```slc
local door = script.Parent.Open        -- an Animation called "Open"

door:Play()                            -- from where it stopped (from the start if it had finished)
door:Pause()                           -- stays where it is
door:Resume()
door:Stop()                            -- back to the start

door.Speed = -1                        -- play it backwards (close the door)
door.Time = 0.5                        -- jump to 0.5 s
print(door.Playing, door.Length)

door.Finished:Connect(function()
    print("the door is open")
end)
```

| Name | Kind | Meaning |
|---|---|---|
| `Play()`, `Pause()`, `Resume()`, `Stop()` | method | Control it |
| `Playing` | yes/no | Is it playing? Setting it plays or pauses |
| `Time` | number | Where the playhead is, in seconds |
| `Length`, `Speed`, `Looped`, `Autoplay` | | As in Properties |
| `Finished` | event | It reached its end (not fired when looped) |

A door that opens when the player touches it:

```slc
local door = script.Parent
local open = door.Open
local isOpen = false

door.Touched:Connect(function()
    if not isOpen then
        isOpen = true
        open.Speed = 1
        open:Play()
    end
end)
```

Good to know:

- After a test, nothing an animation moved is offered by **KEEP CHANGES**.

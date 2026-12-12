# Assets: models, textures and sounds

You can bring your own **3D models** (`.obj`), **images** (PNG, JPG, BMP, TGA) and **sounds** (WAV, OGG, MP3) into a scene.

## Importing

There are two ways:

- Click **IMPORT** in the top bar (or press `Ctrl+I`) and choose one or more files.
- **Drag files** from Windows Explorer into the editor window.

What happens next depends on the file type:

| File | Result |
|---|---|
| `.obj` model | A new **MeshPart** is added in front of the camera (inside the selected Model or Folder, if any) |
| `.glb` / `.gltf` model | A new **Model** with a MeshPart per object and an **Animation** per animation: see [Animation](animation.md#from-blender) |
| Image | If Parts or MeshParts are selected, the image becomes their **Texture**. Otherwise it is added to the project and you can pick it later. |
| `.wav` / `.ogg` / `.mp3` | A new **Sound** that plays it (inside the selected part = 3D sound), or the selected Sound gets the file. See [Sound](sound.md). |

The file dialog and drag and drop are available on Windows.

## The assets folder

Imported files are **copied** into the `assets` folder of the project (next to the exe and your `.slc` files):

```
MyProject/
├── SLCEngine.exe
├── level1.slc
└── assets/
    ├── models/
    │   └── chair/            <- one folder per imported model
    │       ├── chair.obj
    │       ├── chair.mtl
    │       └── textures/wood.png
    ├── textures/
    │   └── bricks.png
    └── sounds/
        └── jump.wav
```

Scenes refer to assets with these relative paths (for example `assets/textures/bricks.png`). To share or back up a project, copy the whole project folder. Importing a file with the same name again replaces the earlier copy.

## Textures on Parts

Select a Part and use the **TEXTURE** arrows in Properties to cycle through every image in `assets`. **NONE** removes the texture.

Parts use **box mapping**: the image is projected onto the part from its three axes. This means:

- The texture keeps its size when you resize the part. A longer wall shows more repeats instead of a stretched image.
- **TILING** sets how many times the image repeats per meter. 1 = once per meter, 0.25 = once every 4 meters.
- The texture moves and rotates with the part.

The part's **Color** multiplies the texture. Keep it white to see the image's original colors, or tint it.

## Models (.obj)

### What is supported

| Feature | Supported |
|---|---|
| Vertices, faces, triangles, quads and polygons | Yes (polygons are split into triangles) |
| Texture coordinates (`vt`) | Yes |
| Normals (`vn`) | Yes. Without normals the model is flat-shaded. |
| Several objects / groups in one file | Yes, imported as one MeshPart |
| Materials (`.mtl`) | Diffuse color (`Kd`) and diffuse texture (`map_Kd`) |
| Several materials | Yes, each with its own color and texture |
| Specular, normal maps, transparency | Not yet |
| Animations | No (`.obj` doesn't store them) - use `.glb`, see [Animation](animation.md#from-blender) |

When a model is imported, its `.mtl` files and the textures they reference are copied too. Texture paths that pointed outside the model's folder are rewritten.

### Size and position

- The model is **centered** on its bounding box. Its Position is the center of the model.
- **SCALE** is a multiplier of the original size. Very large models (over 30 m) or very small ones (under 0.1 m) are scaled automatically on import to a usable size. You can change it afterwards.
- Collisions use the model's bounding box.

### Exporting from Blender

1. **File → Export → Wavefront (.obj)**.
2. Enable **Write Materials** and **UV Coordinates**.
3. Set **Path Mode** to **Copy** (or keep textures next to the `.obj`).
4. Import the `.obj` into SLC Engine. Its `.mtl` and textures are picked up automatically.

Blender uses Z-up by default. The exporter's **Forward −Z, Up Y** setting gives the right orientation for SLC Engine (Y is up).

## Troubleshooting

| Problem | Cause |
|---|---|
| Pink cube instead of the model | The `.obj` file is missing from `assets` (moved or deleted) |
| Model is black or untextured | The `.mtl` or texture wasn't found next to the `.obj` when importing. Re-export with *Copy* path mode. |
| Texture upside down | Some exporters flip V. Rotate the part 180°, or flip the image. |
| Status bar says "Unsupported file type" | Only `.obj`, `.png`, `.jpg`, `.jpeg`, `.bmp` and `.tga` can be imported |

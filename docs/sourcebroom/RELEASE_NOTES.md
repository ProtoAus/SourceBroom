SourceBroom is a native **Source 1 map (VMF) editor** for Windows and Linux, built on
[TrenchBroom](https://github.com/TrenchBroom/TrenchBroom). This is an **early alpha**:
work on copies of your maps and keep backups.

## What's new in 0.2.7

This release brings in 28 fixes from TrenchBroom.

**Protects your work**

- Autosave no longer deletes the wrong backups once a map has more than ten.
- Selecting several entities and clicking in and out of a value no longer writes
  the word `multi` to all of them.
- Renaming a key to one the entity already has no longer removes a different key.
- On Windows, **New**, **Open** and recent maps open in their own window instead of
  replacing your map without asking about unsaved changes.
- Moving brushes with texture lock on keeps each face's rotation number correct.
  Numbers that older versions already changed stay as they are.

**Fewer crashes and stuck states**

- Fixed crashes when editing vertices, when changing views during a drag, when
  revealing a material with no brush faces selected, and in the **Move Brushes to
  World** quick fix.
- Switching to another window during a mouse press no longer leaves the button held.

**Easier editing**

- Scaling and shearing vertices no longer drifts, and lasso selection picks the
  right vertices.
- Vertex edits, Subtract and Merge keep more of a brush's original plane numbers.
- Double-clicking a brush no longer selects the whole map, and dragging a material
  no longer picks it up from locked brushes.
- Choice lists in the entity inspector keep focus while you type and no longer
  write an extra value first. Press Enter on a default value to add it.
- The 3D grid stays visible further away.
- The material and entity browsers lay out correctly with fractional display scaling.
- New maps are saved to your documents folder by default, and long entity menus are
  split up.

Want to build it yourself? The
[README](https://github.com/ProtoAus/SourceBroom#build-it-yourself) now has short
steps for Windows and Linux.

## What was new in 0.2.6

- **Build one surf ramp from several brushes.** Shift+Alt+double-click the
  upright end of a ramp to select the connected faces on that plane, then open
  **Tools → Surf Ramp Builder…**. Turns, slopes and banks now span the full
  width. For example, two triangular ends can continue as a single wedge.
- **Resume the whole ramp.** The builder shows the number of selected end faces.
  If you undo a build, reselect the same faces in any order to recover your pieces
  while the map is open. The original brushes stay untouched.

Select up to 32 adjoining faces that face the same way and form one convex outline
without gaps or overlaps. The first join stays flush with the selected brushes.
Compile and ride it in game before relying on it.
[Ramp guide](https://github.com/ProtoAus/SourceBroom/blob/v0.2.6/docs/sourcebroom/SURF_RAMP_BUILDER.md).

## What was new in 0.2.5

- **Build surf ramps piece by piece.** Select the end face of a ramp and open
  **Tools → Surf Ramp Builder…**. Pick a direction, a size from 256 to 4096 units,
  a slope and a bank, then click **Add Piece**. The piece you are shaping glows in
  the 3D view, and your pieces are still there if you close the window by accident.
  Straights and 45° or 90° turns end on the grid when the ramp you start from is on
  it. This replaces the old segment length and rounding options.
- **Smoother ramp seams.** Brushes now overlap slightly below the surface where a
  ramp bends. In a simulation of Source's collision this removed nearly all dead
  stops at seams. It hasn't been ridden in game yet, so compile and test your ramp.
  [Ramp guide](https://github.com/ProtoAus/SourceBroom/blob/v0.2.5/docs/sourcebroom/SURF_RAMP_BUILDER.md).
- **See your decals.** An `infodecal` shows its image on the wall or floor it will
  print on. Click its `texture` key and press **Choose Decal…** to pick one by
  sight. The window lists decals only; untick **Decals only** for every material.
- **Place and rotate overlays.** `info_overlay` is a decal you can move, rotate,
  resize and flip with the normal tools. It sticks to walls, floors, ramps and
  displacements. To rotate an existing `infodecal`, change its class to
  `info_overlay`; it keeps its place and image. Overlays in a map no longer block
  brush edits, unless one is missing keys that say where it is.
  [Decal and overlay guide](https://github.com/ProtoAus/SourceBroom/blob/v0.2.5/docs/sourcebroom/SOURCE_TOOLS.md#decals).
- **Aim any direction in 3D.** Every key that your game's FGD declares as an angle,
  such as the direction of Momentum's `trigger_setspeed`, gets the arrow and rings.
  Rotating writes clean numbers instead of `359.99999`.
- **Find entity classes faster.** Typing `decal` in a `classname` field now finds
  `infodecal`. Any part of the name works.

## What was new in 0.2.4

- **Choose your skybox by sight.** Click **Skybox…** in the Entity inspector,
  search your mounted game materials and preview all six faces. Double-click a
  complete sky to apply it. To enter a name manually, remove it or change other
  world properties, open **Map → Skybox and world settings**. Unrelated unknown
  blocks no longer prevent changing or deleting `skyname`.
- **Add layers to existing VMFs.** Open **Map → Layers (VMF visgroups)**, name
  a layer and click **Add layer**. Use **Assign selection** to add objects.
  These are Hammer visgroups, so objects can belong to more than one layer.
- **Build a teleport in one step.** Select an ungrouped world brush and open
  **Map → Surf presets**. Create a linked teleport pair, numbered stage, fall
  reset or booster. Trigger presets convert the selected brush and replace its
  materials. Undo reverses the whole operation. Check exit clearance in-game.
  Checkpoint points are named destinations, not per-player progress tracking.
- **See where triggers lead.** Trigger outlines are colour-coded with brush
  entity bounds enabled. Teleport links work even without an FGD. The bundled
  definitions now include teleport and damage triggers, and the inspector
  suggests named destinations even for custom classes.
- **Check unfamiliar maps before editing.** **Map → VMF compatibility** reports
  protected data, omitted content and unresolved or ambiguous teleport names.
  It doesn't modify the map or guarantee that it will compile.

[Skybox, preset and compatibility guide](https://github.com/ProtoAus/SourceBroom/blob/v0.2.4/docs/sourcebroom/SOURCE_TOOLS.md#skybox-and-world-settings).

## What was new in 0.2.3

- **Find entities in your map.** Open **View → Entity Report** (Ctrl+Alt+E)
  or click **Report** in the Entity browser. Search classes, names, models,
  properties and outputs, or enter `#42` to find entity ID 42. Filter the list
  to show, for example, hidden entities or just those with outputs.
- **Jump to an entity without losing your selection.** Double-click a row to
  frame it in the editor, or turn on **Follow with camera** and step through
  the list with the arrow keys. Hidden entities stay hidden.
- **Inspect before editing.** Read properties and outputs, and orbit or zoom
  supported models from your installed game. To edit, highlight one or more
  rows and choose **Select in map** to open the normal Entity inspector.
  [Entity Report guide](https://github.com/ProtoAus/SourceBroom/blob/v0.2.3/docs/sourcebroom/SOURCE_TOOLS.md#entity-report-find-placed-entities).

## What was new in 0.2.2

- **Copy and paste between VMF maps.** Use Ctrl+C in one map, then Ctrl+V in
  another. Ctrl+Alt+V keeps the original coordinates. You can close the source
  map before pasting. Pasted objects get new IDs and keep supported Source data,
  including outputs, face settings and displacements.
- **Cut now works in VMFs.** Ctrl+X checks that the selection reached the
  clipboard before removing it. To undo a move between maps, undo Paste in the
  destination and Cut in the source.
- **Check visgroups and names after pasting.** Cross-map pastes and pastes after
  Cut omit map-specific visgroup membership. Names and output targets stay as written.

## What was new in 0.2.1

- **Copy and paste within a VMF map.** 0.2.1 introduced Ctrl+C and Ctrl+V
  for objects still present in the same map, preserving outputs, lightmap scales,
  smoothing groups and displacements. That release did not support Cut or paste
  between VMFs. Brushes and entities copied from a `.map` file pasted as new objects.

## What was new in 0.2.0

- **Pinstripe surf ramps.** Position a texture on the starting ramp, then turn on
  **Pinstripe — follow the bend** in the Surf Ramp Builder. For an existing ramp,
  select the face whose alignment you want to keep first, add the rest of one
  continuous strip, then choose **Pinstripe selected faces** in the material
  browser. Tight turns can stretch the pattern. See the
  [ramp guide](https://github.com/ProtoAus/SourceBroom/blob/v0.2.0/docs/sourcebroom/SURF_RAMP_BUILDER.md).
- **Cleaner ramp geometry.** The builder keeps each side's material by default,
  uses nodraw on hidden joins and combines consecutive straight sections.
- **Light previews.** Light sprites show their RGB colour. The sun is centred in
  its box, with the ambient colour on its shaded rim.
- **Player helpers.** Player starts, deathmatch starts and teleport destinations
  show a 32 × 32 × 62 surf standing hull. Player thumbnails face the same way,
  and the teleport floor ring blends without making the player transparent.
- **Simpler entity inspector.** Common light settings are easier to find. Fill
  missing surf light settings from the defaults menu without overwriting existing
  values. **Show default properties** and **Show Source Outputs** are off by
  default for Source maps; existing properties and connections are preserved.

## Download

| System | Download |
|---|---|
| Windows 10/11, 64-bit | `SourceBroom-Win64-AMD64-v0.2.7-alpha.zip` |
| Linux, x86_64 | `SourceBroom-Linux-x86_64-v0.2.7-alpha.zip` |

The `.md5` files next to them are checksums.

## Run it

**Windows:** extract the **whole** zip into a folder you can write to (for example
`Documents\SourceBroom`, not `Program Files`) and run `SourceBroom.exe`. Keep the EXE
next to its DLLs and folders. The build is not code-signed, so Windows SmartScreen may
warn the first time: choose **More info → Run anyway**.

**Linux:** extract the zip and run `SourceBroom.AppImage` (double-click it, or
`./SourceBroom.AppImage` in a terminal). If it doesn't start:

- `chmod +x SourceBroom.AppImage` if your archive tool dropped the executable bit;
- `./SourceBroom.AppImage --appimage-extract-and-run` if your system has no FUSE.

The Linux build needs glibc 2.35 or newer (for example Ubuntu 22.04, Debian 12 or
Fedora 36 and later) and runs on both Wayland and X11.

**You also need a Source game installed through Steam.** SourceBroom does not include,
download or install any game, game assets or compilers: it reads materials and models
from your installed game and compiles with that game's own VBSP/VVIS/VRAD. On first
start, choose your game profile. If your game isn't detected, set its **Game Path** in
Preferences to the folder that contains `gameinfo.txt` (for example
`.../Counter-Strike Source/cstrike`), not the Steam folder.

Not sure where to begin? Open `games/Source-common/starter.vmf` (a small sealed room)
and **Save As** your own map. See the
[quick start](https://github.com/ProtoAus/SourceBroom/blob/main/docs/sourcebroom/QUICKSTART.md).

## Updates

SourceBroom can update itself from this page. On first start it asks whether to
check for new releases automatically (you can change this under
**Preferences → Update**). When a newer release exists, **Update available** appears
in the status bar; click it to download, and the update installs when you quit
SourceBroom. Your settings and your own maps are kept. Self-update works for the
extracted Windows folder and for the Linux AppImage; it is off when SourceBroom runs
with `--portable`. If the Windows folder needs administrator rights, Windows asks
for them.

## What works in this alpha

- Open, edit and save native `.vmf` files. Unknown keys, IDs and the original number
  formatting are preserved; an edit that cannot be saved safely is **refused** rather
  than written incorrectly.
- Brushes: move, rotate, vertex/edge/face tools, clip, mirror, duplicate/delete,
  copy/cut/paste within and between maps, and CSG (convex merge, subtract,
  intersect, hollow), with undo/redo.
- Displacements: create, paint (raise/lower, smooth, alpha, XYZ offsets) and sew.
- Material and prop browsers with previews from your installed game's VPKs, entities
  from the game's FGD, direction arrows, outputs, visgroups and cordons.
- Decals and overlays with a preview on the surface.
- A Surf Ramp Builder for generated surf ramps.
- **Compile** (VBSP → VVIS → VRAD) with the game's own tools, and **Build & Play**.

Counter-Strike: Source and Momentum Mod are the most tested game profiles. Profiles
for Half-Life 2, Team Fortress 2, Portal, Portal 2, Left 4 Dead, Left 4 Dead 2, Black
Mesa and generic Source 1 are included but have had much less testing.

## Known limitations

- **Alpha software.** Open a copy of an important map; don't overwrite your only copy.
- Compiling has been checked end to end only with the stock CS:S and Momentum tools.
  Other games and custom compilers may need manual setup under **Advanced**.
- Compile refuses maps it cannot hand to the compilers safely, for example
  displacements whose power is outside 2–4.
- Some advanced edits on unusual data refuse instead of guessing (for example
  clipping or changing the power of terrain, or brushes with unknown cached data).
- On Linux, compiling has only been checked with Momentum's native Linux tools;
  CS:S ships Windows-only compilers.
- Sky previews show material images, not in-game HDR lighting. Some game materials
  cannot be previewed. Check custom skies and trigger behaviour in your target game.
- Decal and overlay previews have not been compared with Hammer or the game yet.
  Single overlay corners can't be dragged, `info_overlay_transition` is not supported,
  and an overlay stays behind when only its wall is moved, so select both.
- Large-map performance and broad manual testing on other PCs are still in progress.
- No macOS build.

Found a problem? Please open an
[issue](https://github.com/ProtoAus/SourceBroom/issues) with your SourceBroom version
(shown on the welcome screen), your game and what you did.

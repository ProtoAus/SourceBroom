# SourceBroom: edit and compile a Source map

## Linux starter and smoother Face-inspector dragging

New maps in **Counter-Strike: Source**, **Momentum Mod** and **Generic Source 1**
share the starter room. The raised player platform now uses
`concrete/concretefloor001a`; the grass floor is unchanged. A single
`light_environment` supplies warm sun (`255 250 235 500`), cool ambient
(`180 200 255 200`), yaw 45 and pitch -45, against `sky_day01_01`. HDR settings
inherit those LDR values by default. Sun direction and light settings are exposed
in the shipped entity definitions. Existing maps are not changed.

The Face inspector no longer rebuilds the full material browser for every brush
move/Shift-resize update. Live geometry preview remains; final native validation
still happens when the gesture commits. This was not per-mouse-move disk saving:
autosave is blocked during an active gesture (default interval is ten minutes).
Restart an already-open editor to pick up the rebuilt executable and new-map
resources.

A revised starter has compiled successfully on CachyOS through installed Momentum
Playtest's **native Linux** VBSP, VVIS and VRAD at Normal quality, producing BSP25.
Select the installed `momentum` directory as the game directory and inspect the
recommended tool paths in Build / Playtest. This is Momentum verification, not a
claim that a Windows CSS compiler can run natively on Linux. See SOURCE_BUILD.md.

## A5.83: anisotropic textures, lighter dragging and visible terrain controls

Smooth mipmapped textures now automatically use up to **16× anisotropic filtering**,
clamped to the active GPU's supported limit. Choose **Preferences > View > Texture
filter > Trilinear (smooth mipmaps)** if an older explicit nearest setting is still
active. Pixel-art modes remain available; unsupported GPUs receive no extension
parameters. This improves shallow-angle surfaces, not full Source shader fidelity.

Native drag previews no longer serialize the entire VMF on every nested movement.
Each command still checks its candidate; the outer gesture is certified before it
commits, and saving independently performs the full checks. Escape/cancel discards
the gesture. Discrete edits and the final release still pay certification costs.
A controlled painted-window test reduced Momentum updates from about31ms to5.6ms;
this is not a guarantee for every map, loading state, GPU or OS mouse gesture.

To make a displacement, select one quadrilateral face of an unchanged original or
freshly drawn direct-world brush: the Face inspector offers power2–4 and **Create**.
Selecting displacement faces brings the paint settings, as a row above the map views
(see below). In the Face inspector, drag the divider between the UV view and the
attributes to share the space, or drag it to the edge to fold one away.

The Windows package now includes the Qt ICO decoder needed for locally installed
CS:S and Momentum icons. No game artwork is copied into the editor. This product
ships only **Counter-Strike: Source**, **Momentum Mod** and **Generic Source 1** game
profiles (plus shared Source resources); game preferences also filter legacy games.
Upstream backends and regression fixtures remain in the development repository.

## A5.82: smoother textures and responsive material browsing

World textures now default to trilinear minification and linear magnification. If
an older explicit setting is still active, choose **Preferences > View > Texture
filter > Trilinear (smooth mipmaps)**. Nearest/pixel-art modes remain selectable.
Source cutouts retain their authored mip chain instead of forcing mipless nearest
sampling. Classic non-Source hard-cutout policy is unchanged. No anisotropic-filter
or complete Source shader-parity claim is made by this update.

Material thumbnails independently use smooth resampling. Stable square slots retain
scroll position while images load; wide/tall images fit without stretching and small
images scale to the chosen thumbnail size. The size slider still controls slot size.
Name-sorted/show-all browsing no longer rebuilds the full catalog after every brush
usage notification or loaded image. Usage sorting and Hide unused still refresh when
necessary. Cold disk/VPK decoding and genuinely unavailable images remain real costs.

Eleven abandoned random-name test folders were removed after exact ownership checks;
normal installs, source, game folders and user maps were preserved. New automated test
sandboxes use the OS temporary directory, not the dev folder. This does not remove
private diagnostic evidence or legitimate projects.

The measured editing gain is a bounded 20,000-material/one ordinary native brush
fixture, not a guarantee for arbitrary dense maps or a change to brush geometry math.

SourceBroom is the native Source 1 VMF fork of TrenchBroom. This is a Windows
**experimental alpha**, not a complete Hammer replacement. CSS and Momentum are
the first tested automatic-setup targets; other Source branches need manual
configuration. Source 2 / VMAP is not supported.

## A5.81: game material libraries and clearer previews

Open the **Material Browser settings** (gear), check the installed games whose
materials you want, then press **Apply game libraries**. Discovery runs in the background;
**Add game directory…** also accepts a folder containing `gameinfo.txt`. The first
checked library wins duplicate virtual material names; drag rows to change order.
Selections are remembered per game path; press Apply to mount the remembered choice
in a new document. The selection changes editor content, not entities, VMF bytes,
undo history or the runtime game's mounts. No game assets are copied or packed.
Game selectors use friendly names and local game icons when available.

More CS:S materials now preview using their available base image, including shader
fallbacks and the first image of supported animated/cubemap VTFs. This is an editor
approximation, not Source shader/animation parity. Loading remains demand-driven.
Pending tiles have a subdued checker; unavailable images have a magenta checker and
an explanatory tooltip instead of an unexplained black tile. Missing VTFs, malformed
materials and runtime render targets cannot be made into real images by the editor.

**Base game is not only entities:** it also supplies configuration/content defaults
and branch/build/runtime assumptions. Editor material libraries are selected separately.
A **VMF has no BSP20/BSP25 binary header**; the compiler creates that version. The same
VMF may compile with either branch, but entities/features/assets can still differ.

For a Momentum project using legacy Hammer++/Tools++ compilers, explicitly enable
**Allow Hammer++ / Tools++ BSP20 compatibility builds for Momentum** in the build
controls, then choose the compiler folder and verify the BSP20 target. The result is checked as BSP20, never relabelled BSP25. Leave the opt-in off
for matching Momentum BSP25 tools. Compatibility with a particular engine/map is not
guaranteed; editor preview assets are not automatically available to that engine.

## Everyday mapping and crash reports (retained A5.80 features)

- **Map tab:** Camera bookmarks, Compile region (cordon) and Visibility groups start
  collapsed. Expand only what you need; **Go to view** moves the viewport to a saved
  bookmark without changing the map. Source maps do not show Quake Mods/soft bounds.
- **Textures/props:** choose a **Content library**, enable browsing and optionally
  **Add game directory…**. Another game is a preview until you explicitly confirm
  **Use selected game's content for this map…**. This switches the document's active
  content root, not its game profile or VMF data. It survives unrelated preferences;
  reload/reopen uses profile preferences. It is not a persistent multi-game mount list.
  The eventual runtime must also have those assets mounted; no stock assets are copied.
- **Terrain:** select one flat four-corner brush face, open the **Face** inspector and
  use **Create displacement**, starting with power 2. Then select that displacement
  face and paint it with the settings that appear above the map views; see below.
  Unsupported faces retain their safety refusals; ordinary shift-drag is not terrain
  creation. Not every native brush transform is supported.
- **Build:** the runtime game folder is visible above Advanced. After changing it,
  click **Use the game folder below for this build**. Compiler presets, engine and
  BSP target refresh together. **Choose Hammer++ / Tools++ folder…** accepts the
  supplied `Hammer++ Compilers/tools++_windows` folder for BSP20. It cannot compile
  BSP25; choose matching Momentum stock tools for that target, or explicitly opt into
  legacy BSP20 as described above. Editor content
  and build runtime are deliberately separate. Full CompilePal is not integrated.
- **Starter:** newly created starter rooms are 5120×5120×2560 inside, with a grass floor,
  sky walls/ceiling and a high 512×512 platform near one edge. Existing maps are untouched.
- **Crash:** when reporting is reachable, diagnostics are saved locally and Source
  recovery uses `.vmf`. The dialog offers **Copy report** and **Open report folder**;
  review private paths before sharing. The issue link opens only on your click and
  does not upload the report/map. Severe OS/driver fast-fail/OOM may bypass reporting.
  A related refused-drag bug is fixed, but the exact original incident is unproven.

Custom-content ZIP export is still an explicitly reviewed operation. Automatic BSP
packing and persistent project content configuration are not implemented yet.

## Source props

Open **View > Source Prop Browser…**, or **Browse Source props…** in the Entity
inspector. It defaults to the map's content root. **Content library** and **Enable browsing**
select/enable another installed game, or **Add game directory…** adds a folder
containing `gameinfo.txt`. One clearly labelled game is shown at a time; independent
pack states remain available. Other games are **PREVIEW ONLY** until explicitly
confirmed with **Use selected game's content for this map…**: Place, Replace,
Apply appearance and Read selection are disabled while preview-only. Models/companions/materials
resolve within that game's own content, never the map's same-named files. Filter
model paths by folder/name, select one and drag/wheel its preview to orbit/zoom.
Mounted MDL discovery/path-folder preparation runs in the background.
**Cancel scan** discards the result; **Refresh list** or reopening retries. No partial
catalogue is used, and prop actions remain disabled while scanning/cancelled/failed.
Refresh bursts coalesce; filesystem/document changes stop/join the borrowed query
before replacing content. Cancellation can wait on OS calls/locks/sorts; final GUI
insertion/filtering is still synchronous. Browsing does not edit the map.

**Large texture and prop folders:** shared parent folders are indexed once rather
than repeatedly walked for every asset. This happens automatically—no new setting.
The folder tree still appears only when complete, restores the selected folder and
counts only enabled material collections. Cancellation, preview-only game contexts
and stale-action safety are unchanged. Other loading/sorting/layout costs remain;
this improvement is not a claim that every large-catalogue operation is instant.
Native brush validation also avoids a redundant temporary copy while preserving
selection, metadata and unsafe-edit refusals. It adds no setting or new supported
editing operation; broader native editing costs are still being improved.
When several brush faces change, native validation also avoids rescanning identical
attachment data for every face. Every edit still gets its own safety checks; this
adds no option or new permission and is not an overall editor-speed guarantee.
Edited plane text also avoids repeated formatter setup while keeping the same full
precision and locale-independent VMF spelling. There is nothing to enable.

**Replace selected prop model** changes only model on one selected
point prop, preserving the other native keys. For a new prop, choose its class
from the current FGD and press **Place new prop in viewport**; it uses the active
viewport/grid and one undo. No suitable FGD class means no new placement. Static/
physics compatibility is not guessed.

Placement normally uses the current FGD class box. **Use preview model bounds for
placement** is an explicit opt-in: selected-body, frame-zero rendered surface bounds
are passed to the viewport/grid position callback. Missing/unsupported/nonfinite or
degenerate bounds refuse, never fall back silently. This is not a collision/physics
hull, animation bounds, automatic ground/surface alignment or branch suitability.
Changing content during the callback invalidates the old action.

**Placement yaw** explicitly stages the new prop's heading (default0 degrees).
The preview geometry and placement box turn together; drag/wheel still only orbit/
zoom the camera. Place writes native angles in the same undo as model/appearance.
Yaw0 explicitly overrides a nonzero new-entity FGD default. Apply appearance and
Replace do not rotate existing props. This is not automatic ground/normal alignment.

Use **Read selected prop's model / appearance** to stage its current values without
editing. Choose **Skin family** and **Packed body**, then deliberately press
**Apply skin / body to selected prop**. This requires the same selected model and
ready supported data; it is one native undo. Packed body is Source's integer body
value; the displayed bases/counts explain `(body / base) % choices` (one-choice
parts are fixed). Use **Body part / Choice** for named selection instead of manual
arithmetic; the packed control stays synchronized. Only the chosen part changes,
other digits/residual values survive; aliases/carry/overflow refuse. Missing names
fall back to ordinals. One choice list is populated, not Cartesian variants.
Staged appearance is
included in new placement; model replacement still preserves other properties.
Unsupported raw values are preserved until an explicit admitted change; browsing,
previewing and closing do not edit the map. See PLAN_STATUS.md for remaining work.

**Ground support** is an explicit default-OFF alternative to legacy placement.
It supports upward original flat brushes, **freshly Drawn flat brushes**, bounded
rectangular native terrain heightfields, and **known original loaded horizontal
convex native quads**, powers**2/3/4**. For a fresh Draw brush,
use **Draw > Ground > Place** directly: no displacement Create or save/reopen is
needed while its full captured native geometry remains unchanged. Material/Valve
UV edits are allowed; moving or reshaping that mesh-free Draw brush is not this path.

For terrain, use **Draw > Create displacement > paint > Move/rotate about world Z >
Ground > Place** in one session. Terrain created on an original brush also works,
and loaded original native terrain can be painted, translated and rotated about
world Z before Ground. This same-session rotated-terrain path requires an originally
axis-aligned upward rectangular reference, one native displacement, complete known
metadata, unchanged typed scale and the whole native hull following the stored
in-plane transform.

**Saved/reopened terrain also works** when its known original loaded base is a
horizontal convex native quad, including an already world-Z-rotated save or a genuine
nonrectangular quad. The current relative frame must retain identity linear structure,
exact typed-scale parity and full native provenance; supported translation and native
Z painting/materialUV edits remain allowed. Further relative rotation on nonaxis or
nonrectangular loaded references is outside this new profile. Admission is automatic:
use the existing Ground control, no extra setting or proof UI. This proves the current
loaded native shape, not historically rectangular/unscaled geometry. Native Create/
save permissions are unchanged.

More provably exact boundary placements now work automatically, including previously
refused power-3 contacts; no extra setting is needed. Some decimal moves, model
yaws/bounds, non-dyadic boundary coincidences or other inexact cases conservatively
refuse instead of snapping or guessing. Tilt, scale, lateral deformation
and topology changes remain unsupported by Ground. Generic Add/copy/CSG/clip/vertex
outputs and unretained Draws do not gain support. A closer unsupported hit blocks
placement; it is never skipped in favor of terrain behind it. Ground never grants
new edit/save permission; ordinary Create/save keeps its separately admitted rigid
transforms.

Move the pointer over the supported surface in the active3D viewport, then return
to the browser and **Place**. The rotated FGD/model enclosing box is centered at
that last viewport XY; its bottom clears the highest actual triangle under the
**whole footprint**, including interior peaks and edge crossings. There is no grid
snapping or silent fallback. The entire footprint/support/world bounds must fit.
Missed, stale, hidden/locked, sloped bases/walls/ceilings, lateral deformation/folds,
unknown holes/masks, power5/6 and overhang refuse. Native distance/elevation/offset-Z
heights are used directly. Ground writes an exact absolute origin, overriding a
new-entity FGD origin default. This is bounds support, not physics/collision/
clearance or surface-normal alignment.

## Source materials

For Source maps, open **View > Source Material Browser…**, or use **Browse Source
materials…** in the Face inspector. Browse folders/search full material names,
select a thumbnail, then **Apply to N selected faces**. Both browsers list world
materials by default; **Show** adds model skins, decals and overlays, effects,
interface art, skybox faces, engine/editor materials and materials without a
preview. **Used** always lists what the map uses. A tile's tooltip says which
mounted game or archive it comes from. **Use for new brushes**
does not paint existing faces. Browsing/closing does not edit the map. Paths are
VMT material names, not VTF filenames. The map's own game is selected by default.
**Preview game** chooses another installed game; **Enable browsing** changes only
that pack's browser state, never unloads assets used by the map. **Add game directory…**
accepts a folder containing `gameinfo.txt`. One labelled game is shown at a time;
folder and space-separated search terms intersect within it. Other games have
independent gameinfo/include/texture resolution and are **PREVIEW ONLY**: Use/Apply
are disabled. Change the map game or configure its dependencies separately to
author against that content. Unsupported previews show explicit errors, not
substitute content. Selecting TF2 content does not enable TF2 compiling.
New Source brush scale defaults to0.25. The material window can remain open while
you work in the viewport. See [Source-first UX direction](SOURCE_UX_PLAN.md) for
remaining prop and displacement tools. For enabled **Current map**, **Refresh**
(or **Reload Material Collections**) now refreshes mounted Source material paths on
a joined background worker. Pending/error/cancel/stale rows cannot Apply or Use;
retry must produce a complete current catalogue. Old rendering resources stay
available without becoming fresh browsing authority. External preview selection
asks you to select Current map; it does not change mounts or reset pack state.
Root/mount reload still runs synchronously first; resource registration, folder/
thumbnail/tree publication and blocked OS/locks/joins are not all nonblocking.
Native shader/palette/WAD configs explicitly refuse this async path. Loaded-folder
preparation still yields in128-item GUI turns; this is separate from discovery.

## Choosing which games' content is listed

A game can mount other installed games: Momentum Mod brings in Team Fortress 2,
Counter-Strike: Source, CS:GO and Portal 2. In the Face inspector's material
settings, under the game libraries, **Games these also bring in** lists them. Untick
one and click **Apply game libraries** to leave its materials, models and sounds
out of the editor. The choice is remembered for the game and applies when a map is
opened. It changes nothing in the map or in the game.

## Source entities

The Entity inspector's browser lists point entities. For Source maps **Group** is on
by default and groups by kind, most used kinds first: player spawns and teleports,
lights and atmosphere, props, logic, effects, sound and so on, under a **Recently
used** group of the classes you placed last (remembered per game). **Name** or
**Usage** orders each group; **Used** lists only classes the map uses; the search box
filters by name. Turn Group off for one alphabetical list. Drag a tile into a view to
place the entity.

## Create a native displacement

Select exactly one original native quad face, or a quad on a freshly **Drawn**
direct-world brush, with its captured geometry unchanged. Prior material/Valve
UV-only changes are supported; actual Draw no longer needs save/reopen.
Face inspector > **Create displacement**, choose power**2**, **3** or **4**, then
**Create**. Full flat native data is created; numeric edits and the3D brush work
immediately. Create and painting are separate Undo steps, with full redo/cancel.
Current material/UV and unrelated admitted native bytes are preserved.

**Same-session workflow:** Create, paint, choose material/Valve UVs, move/properly
rotate and paint again without reopening. Each real action retains its ordinary
separate native undo/redo; an active brush owns its captured cancel/undo transaction.
Save/reopen geometry-modified brushes before Create, and created terrain before
nonrigid scale/copy/CSG under the existing native guards. For same-session **Ground**,
use an originally upward axis-aligned rectangular native heightfield. Z painting,
translation and supported world-Z rotation of registered terrain in this session
are supported; tilt, scale and offset-XY are not. The exact numerical solver may
conservatively refuse some decimal translations, body-bound/yaw or boundary cases
rather than snap or guess. After save/reopen, known original horizontal convex native
quads (including already-rotated saves) can use the separate loaded-original Ground
profile described above. This does not broaden private-created or native Create/save
permissions. Existing displacement replacement, re-powering, unsafe opaque/reference/group
or arbitrary generated geometry and missing-row repair still refuse.
Powers5/6 can be inspected/sculpted only under existing experimental loaded-native
limits, not created or compiler-certified here.

## Paint displacements

Select one or more displacement faces and the paint settings appear as a row between
the tool bar and the map views (which give up its height while it is there); dragging
on a selected displacement paints it. The row goes away when the selection is not
displacements.

- **Raise** / **Lower**: move the surface along its normals. Shift swaps them.
- **Level**: bring the surface to **Height** units above the displacement's face.
  Shift+drag levels to the height where the stroke starts instead.
- **Smooth**: even out bumps; the outer edge of each displacement stays put.
- **Blend**: paint toward the second texture of a blend material
  (WorldVertexTransition). Shift paints back.

**Radius**, **Strength** and **Height** are sliders: drag along one to set it, use the
mouse wheel to step it, or click it to type a value (which may go beyond the slider,
up to the limits; Enter applies, Escape cancels). **Radius** is the brush size in world
units, **Strength** what one dab does at its centre (units for Raise, Lower and Level; of 255 for Blend; 0 to 1 for Smooth),
with linear falloff to the edge. Drag on a selected displacement in the 3D view (or
Ctrl+Alt+drag). **Escape** cancels a stroke; one **Undo** restores it. What a stroke
does is fixed when it starts.

Vertices Hammer never moved (normal `0 0 0`, distance 0) take the face normal when
first moved; unmoved vertices on an edge that selected faces share take the mean of
those faces' normals, so the edge stays closed. Blend needs the displacement's saved
blend rows (Hammer always writes them, and Create does); the tool bar says when a
selected face has none.

The console and issues panel below the map views can be dragged all the way down to
fold it away, and back up. Painting changes only the native rows it paints. Single vertices are
not edited numerically, and offset painting was removed. Powers 5/6 are experimental
editor data, not accepted by the integrated compiler path.

A displacement's triangle wireframe is drawn only while it is selected; others show
their outline. **Wireframe** in the paint settings turns it off for selected ones
too, and is remembered. In the material browser a blend material's tile fades from its first
texture on the left to its second on the right.

## Retained A5.50 candidate

A5.50 adds cancellable native VMF reading/private scene work to the joined initial
content-loading stages. A failed or cancelled load does not publish a partial map.
Game picker items now expose their full accessible labels. Native member inspection
refreshes when its tab is shown; choose the Entity inspector if member inspection
is unnecessary. Painted controls still exceed a60FPS budget, especially discrete
edits with the native member pane visible. See [validation](VALIDATION.md) for the
bounded results and remaining operator/fidelity/session gates. Updates replace the
normal install in place; no rollback package or alternate release tree is made.

## First run

1. Install **Counter-Strike: Source** or **Momentum Mod** through Steam. The game's
   mapping tools/SDK must also be installed if they are supplied separately.
   SourceBroom does not include, download or install games, assets or compilers.
2. Extract the **whole** SourceBroom package and run **SourceBroom.exe**. Do not
   move the EXE away from its DLLs, plugins and resource folders.
3. Choose the matching game profile. CSS/Momentum content paths are detected in
   standard Steam libraries. If detection misses your installation, set its
   **Game Path** in Preferences to the folder containing `gameinfo.txt`: usually
   `.../Counter-Strike Source/cstrike` or `.../Momentum Mod Playtest/momentum`.
   It is **not** the parent Steam folder or the game's `bin` folder.
4. Open a **copy** of your `.vmf`, or the bundled
   `games/Source-common/starter.vmf` (a sealed room with a ramp, light and spawns).
   Choose CSS or Momentum if asked. Use **Save As** to your own `.vmf` filename;
   do not edit inside the installed package or overwrite your only map copy.

## Loading progress

Initial Source content indexing, entity definitions and the material catalogue show
progress while running in joined background stages. **Cancel**, **Escape** or the
progress window's close button requests cancellation; wait for its current operation
to stop. It leaves an existing document intact rather than opening a partial map.
You cannot close that existing map window during a modal open; close works again
when the open/cancel has finished. Native VMF parsing and some editor setup still
block briefly, so this is not a constant-frame-rate loading guarantee.

## Edit normally

Use **SourceBroom.exe**, **File → Open**, and the normal tools; no per-map launcher
or conversion step is needed. Choose the matching game profile when asked.
Select a brush and use **Edit → Tools → Vertex Tool**, Edge Tool or Face Tool.
Native vertex/edge/face drags can now split/add/remove facets, and vertex add/remove
uses native side identities and cache updates. Undo/redo and Save As operate on
the native VMF. Use a copy for important edits while the editor is experimental.

Moves carry recognized cache coordinates directly; material/UV-only edits preserve
them. Shape edits can use a complete unique shared-face incidence proof, with a
bounded quarter-gap fallback. Ambiguous/unknown cache data still refuses.

For ordinary brush objects, **Edit → CSG** now provides Convex Merge, Subtract,
Intersect and Hollow (A5.46). Exit handle/modal tools first. Hollow uses the grid
as wall thickness; reduce the grid if it would collapse a brush. Merge/intersect
require a common parent. Known caches, native lighting, IDs and undo/redo are
preserved; unsupported/opaque/reference/terrain cases refuse without changing
the map. Use smaller operations if an explicit input/fragment budget is reached.

Existing admitted world **displacement brushes** can also use normal Duplicate
and Delete (A5.44). Select the whole brush, not a terrain face/sample; the copy
keeps its native terrain data and gets independent IDs. Supported movement,
stored sample editing, Save As and undo/redo remain available. Terrain clipping,
mirror/nonuniform scaling, creation/power changes and group/entity ownership
are still guarded. This is not full arbitrary CSG or general terrain sculpting.
See the [current alpha scope](ALPHA.md).

## Compile

1. Edit and save the map as native `.vmf`.
2. Open **Run → Compile…**. The editor saves first, then configures the build
   for that document's game folder. Matching installed stock compilers, runtime,
   maps destination and an editor-cache staging folder are filled automatically.
3. Leave **Matching game tools (recommended)** selected for the stock SDK.
   **Fast visibility**, **Fast lighting** and **Final lighting** are clickable stock
   options; fast/final lighting are mutually exclusive. No command-line assembly
   is needed. Paths, custom arguments, runtime overrides and output contract are
   initially hidden under **Advanced**. Preview-game browsing never changes these
   settings. There are three stages (VBSP → VVIS → VRAD), not two executables.
4. If the status says **Ready to build**, click **Build**. It retains compiler
   output plus `build.log` in a new staging directory. Your source VMF is never
   handed directly to the compilers.
5. To also request a game launch, click **Build & Play** instead. Only a successful
   build is copied into the runtime maps folder, under a fresh unique name.
   Existing maps are never overwritten. The game may write its usual settings;
   close it yourself. A launch request is not proof the map loaded correctly.

### Compiler safety contract (A5.58)

Before any compiler starts, the bounded Build path requires standard quoted VMF
scalar keys/values and exactly one integer displacement power2..4. Selecting a
BSP25 target, Generic or custom/Tools++ binaries does not expand that contract.
Editor preservation/preview/edit permission is not compiler support. Both installed
CSS and Momentum VBSPs crashed on an owned power6 control; the editor now refuses
that input first. It never silently lowers power, invents rows or quotes/repairs
your file. Use the originating tool to review an SDK-style copy when syntax is
refused; custom extension content needs separately verified contracts/tools.

Four actual normal pipelines pass owned painted power2/4 controls(CSS BSP20 and
Momentum BSP25); this is not whole-map, custom-asset, Hammer or game acceptance.

## If setup is incomplete

- **Wrong game / installation?** The normal dialog follows the selected map game,
  not a global last-used game or browser preview choice. Fix that map's game setup
  first. An intentional **Compiler game directory** override is available under
  **Advanced**; it is still saved under the original document game's profile.
- **Missing VBSP/VVIS/VRAD?** Install that game's SDK/mapping tools, then reopen or
  use **Use stock game tools**. Discovery requires one complete matching trio;
  it will not substitute another game's tools. Manual custom paths are under
  **Advanced**, with no compatibility inferred from filenames.
- **Two toolsets per game?** Not necessarily. A complete **CS:S Tools++** trio is an
  explicit alternative when available, including a saved external installation.
  Momentum needs BSP25-compatible tools; classic Tools++ is unavailable as an
  automatic alternative there. TF2/unknown branches do not gain an automatic
  compiler contract by selecting content. Nothing is downloaded or run merely
  by choosing tools. Stock common controls are disabled for uncertified/manual
  families; their explicit custom options remain under Advanced.
- **Custom compiler args?** Enter **one argument per line** under **Advanced**,
  without shell quotes. Unknown tokens are retained when changing common options;
  duplicate/conflicting managed flags need explicit normalization. Per-family
  drafts survive normal switching in the open dialog. Tools++ defaults VRAD to
  `-cpu`; stock never inherits that default. Pipeline-owned game/map operands are
  not extra arguments.
- **Small screen?** Scroll the settings section; the log and Build/Play buttons
  remain outside it.
- **Build works, Play disabled?** Set the runtime executable, working directory,
  maps folder and launch arguments. CSS/Momentum defaults are filled when their
  runtime is installed. FTESurf is optional, not required.
- **Stale saved paths?** **Use stock game tools** restores matching stock paths.
  Deliberate Build/Play clicks save the active form under the selected document
  game directory. Opening, browsing, detecting or collapsing Advanced does not
  change preferences or map files.
- **Unknown Source branch?** Generic intentionally makes no compatibility guess.
  Select the correct game content, matching tools/runtime and output contract.
- **Read-only compatibility preview?** Compile/save are intentionally blocked.
  Repair the original in a suitable editor and reopen normally; copying unchanged
  bytes is not a preserving edit or repair.

Read [alpha limits](ALPHA.md) before trusting advanced edits on an important map.
Path readiness is not whole-map validation, complete shader fidelity or a guarantee
of SDK/Hammer/runtime compatibility. See [build details](SOURCE_BUILD.md) for
staging, diagnostics, safety and test evidence.

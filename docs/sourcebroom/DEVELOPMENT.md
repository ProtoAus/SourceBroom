# SourceBroom development

## Joined surf ramp ends — 2026-12-27

`surfRampSeed` accepts up to 32 same-facing, coplanar end faces. It splits edges at
T-junctions, cancels opposite segments and requires one convex perimeter after
removing collinear points. No convex hull is taken over missing geometry. The first
face supplies the approach slope and far cap; each outer strip uses its first
contributing brush. `overlapSurfRampSeams` skips the initial join for a composite
end because no single seed brush contains the full profile.

`SurfRampTool` requires a common parent, snapshots every source, checks each for
intersections and changes, and keys a draft by the set of native solid IDs and face
indices. Continued drafts reselect the complete end or refuse. Preview and build
still use the native VMF addition checks and one build transaction.

Linux Release: rebuilt `TrenchBroom` and the three affected test targets. Offscreen
CTest passed **832/832** (model 524, app 87, UI 221), including a split wedge versus
an unsplit turn, partial edges, hole and notch refusals, materials, draft recovery,
VMF reopen, undo/redo and the dialog. No game compile, ride or Windows check yet.

## Decals, FGD angle keys and the piece-based ramp builder — 2026-12-27

- **Decals:** `mdl/SourceDecal` computes the polygon an `infodecal` prints on a face:
  image size times `$decalscale`, upright on walls, top towards +Y on floors, and never
  affected by the entity's angles. The reach of 4 units (`SourceDecalDistance`) is from
  memory of the engine and was not measured. `EntityDecalRenderer` uses it for Source
  maps, requests the texture, and draws after opaque geometry because blended decals
  don't write depth. `MapRenderer` revisits entities when definitions change: only the
  definition says whether an entity has a decal. While a decal is visible, its entity
  draws an outline instead of a model or box, which would cover small decals.
- **Overlays:** `mdl/SourceOverlay` reads, writes, transforms and projects an
  `info_overlay`; `Map_SourceOverlays` finds its sides in a map. The reader is strict:
  only an overlay with every basis, corner and texture range key, each once, and a side
  list that is numeric or missing counts as understood. `VmfScene` admits those (`unsafeEntity`) and still refuses brush
  edits next to all others. The writer changes only values that differ. Side IDs that an
  overlay lists are reserved, so a new brush never slips under a stale entry. Stale IDs
  stay in the text: 9 of them exist in the 3,535 overlays of Valve's SDK maps, whose
  conventions for corners, axes and texture ranges this follows.
  `transformSelection` fixes overlays after everything else has moved. An overlay moves
  with a side it lists; otherwise it attaches to the nearest surface within 64 units,
  sliding along slopes, and keeps a side list that didn't cover the whole surface.
  `EntityNode::sourceOverlay()` caches the result for bounds, picking and drawing. The
  preview clips each half of the quad against listed sides within 128 units.
- **Material keys:** the FGD types `material`, `decal` and `*decal` become
  `PropertyValueTypes::Material`. `SmartMaterialEditor` previews the value and opens
  `EntityMaterialDialog`. **Decals only** matches names first, then reads VMTs in the
  background for `$decal` or `DecalModulate`, since games also keep decals next to
  world materials.
- **Angle keys:** the FGD type `angle` becomes `PropertyValueTypes::Angles`, and
  `sourceEntityDirectionKind()` accepts such keys. The key names with fixed meanings
  keep them. `rotateSourceEntityDirection()` writes at most three decimals, wraps yaw to
  [0, 360), and returns the original text if a rotation is below that precision.
- **Ramps:** `generateSurfRamp` places upright cross-sections on one fixed 64-sided
  polygon whose corners are fractions of 1024, and shears for slope. Each brush has to
  survive being rebuilt from its planes; a small backtracking search lifts inner
  stations of climbing turns by up to half a unit until it does. Of 68,992 sampled
  combinations, 21 were refused. `overlapSurfRampSeams` comes last, on textured brushes.
- **Ramp plans:** `SurfRampTool` keeps a draft per end face, by native solid ID and face
  index, until the document closes. The preview gives the last piece brushes of its own
  for the pulse; the build doesn't. TbAppLib has no Qt, so the dialog owns the timer.

Linux Release: all targets rebuilt; full offscreen CTest **1054/1054**. A scratch driver
drew the real 3D view on a headless display with installed Counter-Strike: Source
content and both that game's and Momentum's FGD (overlays with the former only). It
placed overlays by click and by drag on a wall, a floor and a ramp. In four of Valve's
SDK maps all 114 overlays were readable, and 175 of their 178 listed sides got a part of
the image; the other three stand at a right angle to their overlay. The seam figures in
`SURF_RAMP_BUILDER.md` come from a scratch simulation. That VBSP cuts overlapping
brushes for drawing and keeps their planes for collision is assumed, not verified. On
Windows, CI passed the automated tests (**1056/1056**); nobody has tried it there by hand.
Not compiled, ridden in game or compared with Hammer.

The ramp notes from 2026-11-22, 2026-11-25 and 2026-12-14 below describe the previous
generator.

## Visual sky selection and surf authoring — 2026-12-24

`SourceSkyboxPicker` enumerates mounted `materials/skybox` VMTs on demand,
groups face suffixes case-insensitively and requests only the current faces and
visible thumbnails. A single worker borrows the game filesystem; teardown and
mount/document changes cancel discovery and drain work before replacement.
VMT editor previews use the existing VTF loader (32 MiB decoded budget per
image) and CPU colour samples for S3TC. Six materials are required to apply;
image decoding, in-game HDR and availability to players are separate concerns.
`SourceWorldEditor` targets worldspawn independently of selection. The direct
scalar exception now covers chaptertitle, startdark, detailmaterial and
detailvbsp in addition to skyname and the editor definition.

`SourceSurfPresets` validates names against a serialized native snapshot on
creation, not during selection changes. This includes hidden and repeated keys
but may cost time on large maps. Brush conversion, tools material, entities and
selection share one undo transaction. The renderer caches trigger edges in the
brush-entity bounds pass; VMF teleport targets link even without definitions.
The link actions change entity link mode rather than face rendering.
`SourceCompatibility` combines load diagnostics with current protected nodes
and literal teleport targets, clearing stale results on document edits.

Linux Release: rebuilt TrenchBroom and four test targets. Offscreen CTest:
model 500/500, renderer 31/31, app 83/83 and UI 216/216. Owned synthetic tests
cover RGBA and DXT1/3/5 faces, incomplete sets, read-only/stale pickers, history,
rollback on protected solids, trigger edge/arrow data and diagnostics. Not a
real-game content, GPU appearance, Hammer, Windows or packaging check.

## Common VMF triggers and destinations — 2026-12-24

The fallback FGD declares teleport and damage brush entities, player/NPC/physics
trigger bits, exit angles and `target_source` names. `OnTrigger` is offered for
once/multiple rather than every trigger. The compact property model uses only
keyvalue declarations in the active definition; hints do not materialize keys.

VMF target completion and `EntityLinkManager` also recognize explicit
`targetname` values on projected entities missing an FGD. Empty names never form
links. VMF skips the generic missing-source removal suggestion: the keyvalue link
index cannot account for scripts or ordered Source outputs. Missing-destination
checks remain enabled. Other formats retain both validators.

Linux Release rebuilt TrenchBroom and all three test targets. Offscreen CTest:
model 498/498, app 83/83, UI 211/211. Fixtures exercised a newly tied teleport,
duplicate and unknown-class destinations, settings on class change, saved player
flags, undo/redo and reopening. Checked the staged FGD against the source file.
No original maps, game runtime, Hammer or Windows validation in this audit.

## Native layers and world skybox — 2026-12-24

`MapInspector` shows the lazy native visgroup panel in place of the generic
layer editor for VMFs. **Add layer** creates and selects one named visgroup via
`NativeVisgroupRequest`; assignment remains explicit. No `LayerNode` is added
and the single-default-layer save invariant is unchanged. Other formats keep
TrenchBroom layers.

`VmfScene::nodeEdits` accepts direct world `skyname` alongside `_tb_def`
without traversing opaque descendants for those scalar edits. Token replacement,
removal and append still require unambiguous native bindings. Same-named blocks,
duplicate scalars, unrelated edits on opaque owners and read-only previews
remain guarded.

Linux Release rebuilt TrenchBroom, TbMdlLibTest and TbUiLibTest. Offscreen CTest:
model 498/498, UI 208/208. Synthetic controls cover an empty visgroup tree,
creation beside existing records, brush assignment, sky replacement/removal,
byte preservation, Save As/reopen and undo/redo. No original maps or Hammer
were used.

## Placed VMF entity report — 2026-12-22

[Entity Report](SOURCE_TOOLS.md#entity-report-find-placed-entities) is a
modeless, per-window view of the live scene, not the FGD placement catalogue.
The Qt table holds value snapshots, paths and VMF bindings, not live nodes.
Search and sorting reuse those snapshots. Document/context changes invalidate
buttons before a coalesced refresh; actions resolve against the current map
and reject active transactions. Switching documents hides the report. Native
IDs and names are display data, not selection authority. Compatibility previews
retain metadata for omitted brush owners separately from the node tree, with
no fake point, selectable geometry or serializer change.

View containers now forward explicit nodes to the existing 2D/3D framing code.
The report can frame an entity without selecting it, writing a VMF camera or
creating a selection undo. Explicit selection validates every required node
before a single selection transaction. The side panel uses the existing
SourceModelPreview for supported MDLs and the scene's property projection
(first occurrence for repeated ordinary keys, all ordered outputs).

Linux Release: rebuilt TrenchBroom, TbMdlLibTest, TbAppLibTest and TbUiLibTest.
Offscreen CTest: model 497/497, app 83/83, UI 206/206. The two Entity Report
cases also passed with `SOURCEBROOM_PROP_RENDER_CONTROL=1`, including an
interior framebuffer check using synthetic MDL/VVD/VTX data. Tests exercise
both entry points, sorting/filtering, camera follow, guarded selection,
undo, live deletion, reload, read-only omissions and unchanged VMF bytes.
Installed artwork, desktop placement and interaction on real maps remain
[manual checks](../../lextest.md). No release or installation step.

## Surf authoring: entity previews and ramp materials — 2026-12-14

- Source-only definition loading applies −16 −16 0 to 16 16 62 hulls to
  `info_player_start`, `info_player_deathmatch` and `info_teleport_destination`.
  The thumbnail yaw is not part of entity transforms. Sprite-only light tints
  use per-draw uniforms, not modifications to shared materials; the sun uses the
  original midtones and a dark ambient rim without the editor brightness boost.
  Both teleport materials request additive blending; only meshes confined to the
  local floor receive it. The MDL material cache separates floor and figure even
  when they reference the same material.
- Native inspectors initially show stored values and common editable FGD hints.
  Focus changes don't author missing defaults. The surf preset is explicit,
  single-entity, case-insensitive for existing keys, missing-only and undoable.
  Output editing still uses the native ordered-connections path when shown.
- Straight sections coalesce before sampling and rounding. `SurfRampTexture`
  dresses a detached candidate, matches side materials by profile edges, and
  samples both ends of the seed edge and advances in the signed texel direction
  from its adjoining face. Quads propagate both actual exit UVs; triangle pairs
  share the diagonal. Existing-strip traversal fixes the first selected face and
  walks both directions using complete shared edges and opposite entry/exit. It
  edits selected faces via a single non-collatable native command. No private
  map, dependency manifest or external material is shipped by these changes.
- Linux Release: rebuilt TrenchBroom and model, app, render and UI test targets.
  268 focused offscreen CTest cases passed; the separate XCB OpenGL alpha test
  passed 3,864 assertions including sun midtones/rim, additive black and state restoration.
  Reopened synthetic banked and planar strips were checked at shared vertices,
  not just by comparing serialized text. Still manual: installed model/artwork
  appearance, compilation, runtime asset mounts and in-game movement.

## Native Make Structural, native Snap Vertices, ramp seam sampling — 2026-11-25

- **Unwrap (Make Structural / reparent to world):** `VmfScene::validateReparentImpl`
  resolves the destination's owner like `parentBinding()` (group → effective parent,
  layer → world). World destinations accept visible plain brushes whose current
  (operation) or projected original (replay) owner is a brush entity; the solid's
  attachments must pass `opaque()` with validated cache/displacement exemptions from
  `ownershipPolygonBlocks()`, and `checkGeometryReferences()` applies to originals.
  `serialize()` removes the old solid span unless its owner entity is itself removed,
  and appends `emitNode()` of the same solid to world. The emptied entity is removed
  by `reparentNodes()`' existing `AddRemoveNodesCommand`. Undoing that removal
  re-appends the entity, so `ReparentNodesCommand` replay compares child sets, not
  sibling order (native emission follows bindings and document order).
- **Snap Vertices:** on native maps `snapVertices()` swaps only changed brushes with
  `SwapNodeContentsCommand(..., nativeBrushEdit = true)`; non-native maps keep the
  upstream `applyAndSwap` path. Plane points are exact multiples of the snap size;
  displayed vertices are re-derived from planes and may carry ~1e-15 noise.
- **Surf ramp:** `generateSurfRamp` builds each section through a resamplable
  `buildSection(count)`. Straight sections use one cell. `vbspWouldSnap()` flags any
  face with `1e-12 < 1-|n_i| < 2e-5` (VBSP `NORMAL_EPSILON` 1e-5 plus margin),
  ignoring the fixed incoming cap; such sections retry with up to 16 more cells
  within the brush budget, else keep the base sampling. Default `maxSegmentLength`
  and the dialog default are 256.

New synthetic tests: native snap (fractional ramp at 1, twisted top that splits a
face at 1, same at 16); Make Structural for one and two solids, for Hammer++
`vertices_plus` and Strata `point_data` cached solids (partial and whole), and for
in-session added/duplicated solids, each with undo/redo/save/reopen; ramp straight
single cells and VBSP axis-window avoidance. Both editor bugs reproduced as failing
tests before the fix. Editor rebuilt; full offscreen CTest **991/991** pass. Not
claimed: native-window use, Hammer++ reopen, compile or in-game collision; the
ramp seam figures come from a scratch simulation, not from VBSP or the engine.

## Saved-VMF rebuild wording and readable compiler output — 2026-11-22

The reported “Your VMF is not changed. Failed compilation…” text was the generic
**pre-build BSP overwrite question**, not a changed-input detector or a failed-run
result. It now asks whether to **rebuild from the currently saved VMF**, explains
that the existing BSP stays unless the new build succeeds, and separately states
that compiling does not modify the VMF. Default-No consent, destination snapshots,
new private staging and atomic publication guards are unchanged. A synthetic
second build edits the saved VMF first and verifies the new retained staging copy
contains those exact bytes, while the source stays untouched by compilation.

Tools++ terminal colour/control metadata no longer prints as `[37m` / `[0m` in the
readout. A per-stdout/per-stderr incremental system-encoding decoder preserves
characters and control sequences split across process reads, strips ANSI CSI/OSC
metadata without interpreting terminal commands, and normalizes CR/CRLF into plain
log lines. State resets for every compiler process, malformed control strings
recover at newlines, and the existing diagnostic buffer stays bounded. Meaningful
warning/error text is retained; the displayed and retained `build.log` streams use
the same cleaned text. The log uses the system fixed-width font for table alignment.

Navigation now requires spatial/diagnostic context and excludes RGB/color tuples.
VRAD `Bounce … RGB(...)` statistics remain normal output instead of generating
spurious, duplicated **Go to** links; real entity/brush coordinates and sunlight
positions still navigate. Compiler indices remain distinct from native VMF IDs.

Rebuilt editor and UI test target; focused synthetic build/setup/publication
**8/8** and full offscreen UI **200/200** pass. Tests include every chunk width,
multibyte text, independent pipes, CR/CRLF, colour/OSC controls, malformed/reset
recovery across three actual fake-tool processes, warning retention, RGB rejection,
monospace selection, default-No consent and changed saved input on recompilation.
Fresh bounded source review found no issues; it did not independently run the tests.
No owner map or installed compiler/SDK/FGD was opened or modified, and no real-map
compile, native-window/owner visual acceptance, new compatibility support,
packaging or deployment is claimed. The actual compiler's FGD/static-prop/light
warnings are not repaired or hidden by this presentation fix.

## End-profile Surf Ramp Builder — 2026-11-22

- **Entry / UX:** Tools → Surf Ramp Builder… requires one visible/editable ordinary
  native Source brush end face (not a displacement or riding-face edge). Modeless
  `Qt::Tool` controls steer left/right, change incline and bank, with a 45° button
  preset and numeric custom/larger angles. Arc length, maximum segment length,
  angular step, optional integer rounding, material override and wireframe are
  independent controls. Next freezes the current section and appends a straight
  next section; Back removes the last and restores prior controls. Navigation,
  status and Build/Cancel have a fixed footer; secondary settings scroll.
- **Geometry:** pure `mdl/SurfRamp` builds a constant-speed arc/helix with parallel
  profile transport and separately eased bank. Combined turn/incline are curvature
  components, not independent final Euler targets. Canonical shared station arrays
  keep the original attachment fixed and round each generated vertex only once.
  Convex hull construction must reconstruct each full cap within **0.0001 units**;
  finite/bounds checks, closed caps, all-pair positive-volume overlap and seed-fold
  refusal are mandatory. Any late failure rejects the complete route. No silent
  skipped cells or seam-breaking independent snapping. Default budget 512 brushes;
  hard 1024, 64 sections and 32 profile vertices. No global minimum-brush optimizer.
- **Native / undo:** ghost nodes stay detached; preview uses existing read-only Scene
  admission without ID registration or history. Build repeats that unchanged native
  admission and registers one fresh native batch under the source's supported owner.
  `addNativeBrushesInTransaction` shares generic Add implementation but requires the
  exact owned top-level root and ordinary detached inherited-state brushes; it does
  not open/close another transaction or run visibility/lock wrappers. Generic Add
  behavior remains unchanged. Addition and selection are one undo step. Foreign
  scopes are not adopted or closed; a nested observer scope defers cancellation of
  only the builder's own parent until its owner finishes. Source content/native
  identity/owner/editability and transaction ownership are rechecked across mutations.
- **Lifetime:** map/game-filesystem/material WILL-change releases detached seed and
  ghost material references before old resources die, including during build. Seed
  or ancestor destruction invalidates immediately. Expected own selection/empty
  implicit-lock notifications do not invalidate a healthy seed. Finished popups stop
  both owned timers and disconnect tool callbacks; MapWindow clears identity before
  deactivation and ignores late callbacks from a retired instance. Rapid immediate
  reopen cannot inherit old queued settings/rejection. Modal queries include ramp;
  wireframe UI reads retained state. Camera controllers stay before render-only ramp
  controllers and ordinary edit shortcuts do not see `NoTool` while it is active.
- **Surfaces:** prefer a usable current non-tools picker material, otherwise an
  upward non-tools source skin, so a nodraw endcap need not paint all riding faces
  nodraw. Construction caps use `tools/toolsnodraw`; new lightmap scale is 16 and new
  UVs follow face defaults. Original source planes/UVs/opaque native text are not
  rewritten. Texture continuity is not established for every bend.

Validation: rebuilt `TrenchBroom`, `TbMdlLibTest`, `TbAppLibTest`, `TbUiLibTest` under
its existing build lock. Full App **81/81**, full offscreen UI **200/200**, extended
model Source/Vmf/CommandProcessor/EntityRotation/SurfRamp plus legacy `Map_*` and
`Transaction` slice **292/292** pass: **573/573**. The slice covers generic Add,
visibility/locking and normal transactions after the shared insertion refactor.
Kernel **8/8** includes tiny +/- steering, bank/curves, triangles, cap/rounding/fold
and bounded rejection. App **6/6** includes exact native save/reopen/one-step
undo/redo, preview/refusal purity, foreign scope completion-name tracing for both
owner endings, actual nonnull material pre-destruction usage counts, and a curved
integer triangular profile with nodraw attachment / retained riding skin. The UI
case uses the registered action, custom 22.5° and 135° previews, Next/Back, footer
visibility, wireframe/modal state, delayed old QObject with pending work across
immediate reopen, Build/undo/redo and reload with queued rebuild. Source and fresh
follow-up safety reviews found no remaining blockers after fixes. The offscreen
QWidget capture was inspected; this is **not viewport or native-window acceptance**.

Native Wayland/XWayland checks are **pending shared-GPU availability**; requests did
not obtain an affirmative quiet window, and no native GPU actor was launched.
No ASan, original owner-map replay, Hammer/compiler or in-game collision test was
performed for this feature. It creates a faceted brush approximation, not smooth
analytic collision and not a proof of no Source ramp bugs. No packaging, deployment,
owner visual acceptance or changes to original user maps. Usage and exact angle
semantics: `SURF_RAMP_BUILDER.md`.

## Default-valued direction selection crash fix — 2026-11-22

This supersedes the existing-property-only boundary in the direction-gizmo entry
below. An inspector direction row may represent a declared FGD default without
having a stored VMF key. Rejecting that row synchronously cleared the selection
intent from inside its own notifier, violating the notifier's non-reentrancy
contract. Tool synchronization is now timer-owned and deferred; map/transaction
generations and current eligibility are rechecked before activation or rejection.
Document retirement stops queued synchronization. The control page also follows
actual tool activation/deactivation rather than assuming immediate activation.

The four-key allowlist is unchanged. Stored values take precedence; absent keys
can borrow a valid, editable key-value definition default, never an inferred zero
or an input/output declaration. Missing/malformed defaults, malformed stored text,
read-only/ambiguous targets and foreign transactions still refuse safely. Merely
selecting a default row shows its arrow without inserting a native field or history.
A changed drag materializes only that key; undo restores its original absence.
Zero/full-turn returns preserve original absence and bytes. Drag binding tracks
property presence as well as text, so foreign same-text materialization is not
silently adopted.

Validation: a synthetic missing-`pushdir` brush-trigger regression reproduced the
original recursive-notifier assertion before the fix. Editor and test targets
rebuilt; App **75/75**, Source/native/transaction model slice **263/263**, and full
offscreen UI **199/199** pass. Direction controls pass **2/2 on native Wayland**
and **2/2 on XWayland**, including real inspector-row selection, default-valued
brush-trigger ring editing, exact-key-only data, undo/redo and reload with queued
activation. The default-trigger Wayland control also passes **10 consecutive**
stability repetitions. Native synthetic screenshots were inspected. Scripted
mouse tests isolate their gesture from unsolicited physical-pointer events.
Independent bounded production review found no issues; follow-up controls add
queued-reload and foreign property-presence coverage. The owner's exact map/session
was not replayed, and original maps/crash backups were not changed. No packaging,
deployment or owner visual acceptance is claimed.

## Selected Source direction gizmos and output popups — 2026-11-21

- Selecting an existing, unambiguous `angle`, `angles`, `pushdir`, or `movedir`
  property on one editable Source entity opts into a labelled cyan direction
  arrow and the existing 3D rotation-ring interaction. Inspector model resets or
  selection restoration do not arm it; explicitly selecting the row does.
- Scalar `angle` exposes yaw only. Its Up/Down values (`-1`/`-2`) use an explicit
  Direction/Up/Down control rather than misleading pitch/roll rings. Triplet
  `pushdir`/`movedir` recognize Source's `0 -1 0` and `0 -2 0` sentinels; ordinary
  `angles` remain full pitch/yaw/roll. Euler composition retains roll near poles.
- This is a **property-only** tool, not geometry rotation: dragging changes only
  the chosen field, preserving brush planes/UVs, origins, other direction keys,
  IDs and unrelated native VMF bytes. Point arrows pivot at entity origin; brush
  arrows use their bounds center. Malformed, ambiguous/case-aliased, hidden,
  locked and read-only targets are refused; there is no arbitrary numeric-key
  guessing or automatic insertion of an absent property.
- One completed drag is one undo step. Zero/full-turn returns preserve original
  spelling without history. Escape cancels the live preview; another Escape
  exits the mode. Tracker destruction, selection/mode changes and reload cancel
  safely. Foreign scopes are never borrowed/closed, deferred cleanup is released
  on document retirement, and retained late callbacks are inert after teardown.
- Source Outputs choice popups measure their longest string rather than using
  the narrow cell width. They remain on the current screen, do not elide text,
  and can scroll horizontally for screen-width overflow; compact/stretch table
  columns and editable custom values are retained.

Validation: production editor and affected test targets built; App **74/74**,
Source/native/transaction model slice **263/263**, and offscreen UI **198/198**
passed. Native XWayland direction/output cases passed **2/2**, including first
viewport-click delivery, scalar and all-axis ring picking, live yaw and Euler
pitch/roll/up-sentinel edits, exact-key-only bytes, undo/redo/Escape, unchanged
viewport size and wide-popup geometry. Synthetic fixtures only: native Wayland,
the owner's exact map/session and broader automatic/all-entity arrows are not
claimed. No package/deployment or original user-map changes.


## Entity model/output UX and lightmap fixes — 2026-11-21

- **Lightmap controls:** pressing the wand on/off also sets the density preference
  on/off. Editable combo popup focus loss is no longer interpreted as an edit
  commit. User text dirtiness plus actual popup visibility distinguish typing from
  selection; numeric auto-completion is disabled, so `6` cannot become `64`.
  The normal generation/native/batch guards remain.
- **Model-picker entry:** removed the Entity inspector Browse button, retaining the
  View-menu entry for new placement. Model key/value double-clicks and unmodified
  3D double-clicks on the selected eligible entity open/reuse the picker and stage
  that model, including while its catalogue is still preparing. Deferred requests
  bind document/transaction generation and selected native entity identity. The
  3D action is a controller before SelectionTool, not a bypass of connector input
  bookkeeping; camera/modal tools and surface painters keep priority, and dialogs
  are queued out of paintGL. Opening/staging changes no native data/history.
- **Non-prop slots:** existing classic `models/*.mdl` slots are eligible when a
  nonmutating FGD expression probe proves that changing `model` changes the model
  path. Fixed studio icons, sprite/material values, brush entities and unproven
  empty/unknown non-prop slots are not treated as replaceable MDL fields. Existing
  prop placement/class compatibility boundaries are unchanged.
- **Picker copy:** removed the long introductory prose, repeated ready/command
  explanations and per-bodypart arithmetic dump. Compact skin/bodypart counts and
  short status remain, with detailed semantics in relevant control tooltips.
- **Animation libraries:** a bounded MDL-only classifier validates supported IDST
  headers and body/model tables, including multi-variant bases, before proving
  that every variant has no meshes/vertices. Background catalogue work excludes
  those empty definitions; a visible alternate body variant is retained even when
  its default is blank. Filename suffixes are not a filter. Unknown/invalid body
  metadata remains discoverable for normal diagnostics. Empty definitions load
  without missing sidecars and use the existing blank-body representation to
  produce a non-null empty renderer rather than a substitute renderer-failure log.
  No owner/Valve model data was inspected to establish this synthetic control.
- **Source outputs:** all seven columns stretch to available width. Header and
  cell tooltips explain only their own column. Editable combo delegates offer
  emitter FGD outputs, named map targets/common special targets, and inputs from
  the named target's definition (not the emitter's). Parameter examples follow
  input types where known; unresolved runtime targets/custom fields remain free
  text. Delay/max-fires examples and explicit comma/ESC selection are retained.
  Native output mutation still uses the existing guarded API. Repeated events,
  row order, malformed read-only rows, unedited numeric spelling and exact undo
  are preserved; suggestions do not claim exhaustive engine/runtime validation.

Spawnflags are unchanged: the owner located the existing flag editor. A selected-
key direction arrow/rotation-ring gizmo was scouted, **not implemented**. It needs
explicit key/convention agreement (scalar yaw versus Euler angles versus a vector)
and must edit only that property, not rotate an entity/brush through geometry
transforms. This proposal is not a shipped capability.

Validation: built `TrenchBroom`, `TbAppLibTest`, `TbMdlLibTest`, `TbRenderLibTest` and
`TbUiLibTest`. Full offscreen affected suites pass **70/70 App**, **475/475 model**,
**29/29 renderer**, **197/197 UI** (**771/771**). New controls cover popup selection
and custom scale input, wand visuals off/on, output width/tooltips/destination-
metadata/custom editing/exact source undo, non-prop driven versus fixed/sprite
slots, pending catalogue selection intent, invalid body bases, visible alternate
variants and empty renderer construction without sidecars. Native XCB controls
pass **2/2**: lightmap input/grid/drag/history and property/viewport picker gestures
(including painter priority, single reused dialog and no native edits). Independent
bounded review identified malformed-base, empty-renderer and painter-priority
issues; corrected and rechecked with no remaining findings in that bounded pass.
Transient input traces were removed; MapViewBase/RenderView were restored exactly.
Native Wayland, owner visual acceptance, actual owner-map/crash reproduction,
external engine compilation, packaging and publication are not established.

## Live lightmap-scale visualization and painting — 2026-11-21

This supersedes the earlier preservation-only lightmap audit and the old Sew
placement. **Sew** is immediately before **Wireframe** in the existing displacement
Shape-row settings. Its press-time document/admission guards and native command
remain; the texture inspector no longer contains a second seam button.

Source View Options now contains **Show lightmap scale**. The face shader displays
shaded, world-units-per-luxel cells using each native side's scale, not texture UV
scale. The top-right ordering is **wand / scale / View Options**. Scale choices
include 8, 16 and 64, with validated custom integers in **1..1024**. A choice applies
to selected faces or all faces of selected brushes. Without a selection it only
sets the document-local paint value. Mixed/unknown fields are not presented as a
fabricated common value. The wand enables density visualization and paints newly
hit eligible faces immediately while dragging; each completed stroke is one undo.
Escape cancels a live stroke or, when idle, leaves painting mode. Displacement
height/alpha paint modes and lightmap painting are mutually exclusive.

`BrushFace` projects native `lightmapscale` with missing/default **16**, retaining
malformed/repeated-field distinctions. The typed bulk API validates bounds,
visibility/locking, native-side identity and the entire edit batch before swapping
node contents. Surgical native emission updates only a unique scalar, appends a
missing scalar only after an explicit edit, and refuses ambiguous duplicates.
No-op/refusal preserves source bytes/history; undo/redo restores native text.
Generated CSG caps project their already-admitted inherited lighting metadata into
the model too, avoiding an incorrect density display or a later phantom field
edit. Ambiguous/conflicting generated lighting metadata remains refused.

Painting re-picks the current scene rather than trusting cached node handles.
Stroke ownership is tied to document/map generation, native side identities and
its own transaction. Nested foreign scopes are neither committed nor cancelled;
pending cancellation drains at the owned boundary, with transaction-close
observers barred from opening a replacement scope while closure is being notified.
Reload and stale queued control events invalidate old intent. UI refresh is
widget-deferred, not a synchronous viewport resize during OpenGL composition.
An armed painter receives the viewport's activation click instead of silently
losing its first dab. Read-only/unsupported native preview admission is unchanged.

The brush stream's second texture coordinate now carries blend weight plus
lightmap scale/plane coordinates. Decal producers use the matching widened vertex
layout; decal/patch passes explicitly disable the density uniform. Existing
ordinary/selected/displacement-support rendering policies remain unchanged.

Validation used synthetic public VMFs, not owner maps. Built `TrenchBroom`,
`TbAppLibTest`, `TbMdlLibTest`, `TbRenderLibTest` and `TbUiLibTest`. Complete affected
CTest suites under `QT_QPA_PLATFORM=offscreen`: **70/70 App**, **474/474 model**,
**29/29 renderer**, **193/193 UI** (**766/766** total). An additional native XCB UI
control checks View Options checkbox wiring, bulk assignment, first-click paint,
visibly different **8/64** grid framebuffers, two-face **32** painting and framebuffer
change before mouse release, independent stroke undo, Escape exit and exact native
source/modification-count restoration. Synthetic 8/64 screenshots were inspected.
Native Wayland, actual owner interaction/crash reproduction, Hammer/VRAD compilation,
compiled-lightmap atlases, packaging and owner visual acceptance are not established.

## UV preview restoration and compact material controls — 2026-11-21

Owner clarification supersedes the splitter removal described below: only the
extra handle **between the UV mover and offset controls** was unwanted. The normal
outer inspector/material-browser splitter is restored; the Source upper pane is
noncollapsible, and the UV editor reserves 200 logical pixels so its GL view cannot
shrink to only the alignment button strip. Offsets remain immediately below it
without a draggable separator. At an ordinary 420-pixel inspector width both X/Y
offset/scale fields fit without a horizontal scrollbar; the compact material-name
label retains the full name in its tooltip.

Displacement / power / Create remains on the Shape row but is content-sized and
left-aligned. Create uses the same native tool-button family as the paint modes;
all existing native-side and press-time creation guards remain. The standalone
browser launcher is now **Browse**, in the embedded material browser's bottom
Name / Group / Used / Show row before a shrinkable search field. All five controls
use native text-only QToolButtons at a shared height. Name and Show are both instant
popup menus, with matching native dropdown arrows. Standalone browsers do not offer
a recursive Browse button; the embedded launcher remains Source-only.

The selected brush renderer now applies the same displacement-support-side veto
as unselected rendering. Selecting a brush or an ordinary support face does not
reintroduce support-face fills. Regular brush selection, including hidden-tagged
faces, retains its prior behavior; the explicit View option to show displacement
brush sides remains available. Selection marks/rendering do not change native VMF
bytes.

Validation: rebuilt `TrenchBroom`, `TbUiLibTest`, `TbRenderLibTest`; full offscreen UI
**192/192** and renderer **29/29** pass. Native XCB layout controls pass (**67**
assertions for the selected-face inspector and **29** for compact Create), with
synthetic screenshots inspected for UV mover visibility, X/Y field fit, compact
left alignment and consistent bottom-row controls. These native layout checks do
not rerun the owner's exact crash sequence or validate Wayland. No owner corpus,
compiled lightmaps, packaging, or user visual acceptance is claimed.

### Lightmap-scale audit boundary

At this earlier checkpoint only native VMF preservation/inheritance (default **16**)
was implemented; texture Scale and the editor grid were unrelated to luxel density.
The later **Live lightmap-scale visualization and painting** section above supersedes
that limitation with a separate typed native edit/history path and renderer mode.
It is not a baked-lighting viewer or a Source lightmap compiler.

## Displacement controls on the Shape row; repaint crash follow-up — 2026-11-21

This supersedes the separate paint row and collapsible Source texture-panel layout
recorded below. `DrawShapeToolPage` embeds `SourceDisplacementPaintBar` immediately
after the Shape label/icons. An eligible ordinary face shows **Displacement / power /
Create**; displacement-face selections show the existing paint modes and sliders.
Shape parameter pages relinquish their width while these controls are visible;
hidden shape pages no longer reserve their full width. No additional viewport row
is inserted, so selecting/deselecting a displacement does not resize the map view.
Creation retains its native-side binding, map/transaction generation and real-press
checks. Source's texture settings/UV/browser use a fixed layout with no draggable
splitters; other map formats retain their existing splitters. Sew stays in the face
inspector.

The two recent local editor dumps failed in Qt's QRhi backing-store composition,
with a dangling resource rather than a displacement-model stack. Viewport input is
dispatched within `RenderView::paintGL`; the previous bar synchronously showed/hid
itself on selection, resizing GL viewports while Qt could still reference their
framebuffer textures. Selection/document/command updates now invalidate Create
immediately but defer bar/layout refresh through widget-owned `SignalDelayer`.
Refused commands also schedule re-admission, so they cannot leave Create disabled.
An invalid document brush-mode enum is checked before indexing the mode-button
array and disables painting controls instead of reading out of bounds. No normal
user action producing that invalid enum was found.

Validation: rebuilt `TrenchBroom` and `TbUiLibTest`; full offscreen UI **191/191**
passes, including creation at powers 2/3/4, stale intents, refused-command recovery,
no texture splitters, shared-row geometry and invalid-mode refresh. Native XCB
composition control **260 assertions**, **30 selection/deselection cycles**, **92
frame swaps** passes with stable viewport size. It delivers selection changes from
Qt's `aboutToCompose` callback, not physical keyboard/mouse input. The equivalent
Wayland run could not expose its test window and is **not validated**. The dump and
reentrancy evidence motivate the fix, but are not a before/after reproduction of
the owner's exact input sequence. No corpus edits, packaging or owner visual
acceptance is claimed.

## Audit follow-up: material listing, mounts, models and displacement paint — 2026-11-20

An owner request (junk in the material picker, hundreds of console errors while
browsing, "why does Momentum list TF2 and CS:GO textures") plus three independent
read-only reviews of this month's uncommitted work. Full CTest after the change:
**928/928** under the offscreen platform. Not checked by eye in the running editor.

**Material picker.**
- `mdl::sourceMaterialCategory` classifies a material by its top-level folder (no VMT
  is opened): World, Model, Decal, Effect, Interface, Skybox, Internal. On the measured
  Momentum install 55,422 materials are mounted, 26,967 of them under `models/` and
  8,848 under `backpack/`. `MaterialBrowser` has a **Show** menu for Source maps; the
  default lists world materials only (9,115 there). The choice is stored in two
  preferences and applies to every open browser, including the Source Material Browser,
  whose folder tree offers only folders of listed kinds. **Used** lists what the map
  uses whatever its kind. Revealing a hidden material lists its kind in that browser
  without storing the choice. Other map formats are unchanged and have no menu.
- "Materials without a preview" (off by default): a material whose image fails to load
  is dropped from the list once a drawn tile shows that. Valve ships such materials
  (CS:S `cs_havana` has VMTs whose `$basetexture` names a file that does not exist;
  the engine draws them as a checkerboard), as well as engine-drawn screen effects.
- The tile tooltip says where a material is mounted from (`Material::mountPath`: the
  archive for packed files). Momentum's own `gameinfo.txt` mounts TF2, CS:S, CS:GO and
  Portal 2, so those materials are meant to be there.
- The window title names the game.

**Console.** `gl::ProcessContext::onDemandErrorHandler` receives the failures of
on-demand resources; `MapDocument::reportOnDemandResourceFailure` logs one only when
the map uses that material (as a warning). Eagerly loaded resources (other games,
models) report as before. The measured run printed 0 texture errors while browsing;
the owner's log of the same day had 394.

**Mounts.** A search path directory's `pak01_dir.vpk`, `pak02_dir.vpk`, ... are now
mounted without `gameinfo.txt` naming them, as the Left 4 Dead, Portal 2 and CS:GO
engine branches do (loose files override them, higher numbers override lower). Before
this those games mounted loose files only: `models/` did not exist in the virtual
file system for Portal 2 or L4D. Installed-model audit after the change (issues are
mostly animation-only `.mdl` files and missing skins):

| Game | Models | With issues |
| --- | --- | --- |
| Left 4 Dead | 2,981 | 60 |
| Left 4 Dead 2 | 5,547 | 203 |
| Portal 2 | 2,041 | 49 |
| CS:GO (legacy) | 11,806 | 690, then 418 once extra vertex data was accepted |
| CS:S | 3,562 | 66 |

**Models and materials (reader fixes found by review).**
- VTX: a strip with no primitive flag is a triangle list (L4D); version 49 files may
  have 33/35-byte strip group/strip records (Portal 2 branch), tried when the classic
  25/27-byte read fails.
- VVD: a nonfinite or huge normal or texture coordinate reads as 0 instead of refusing
  the model (CS:S `chair_office`); positions still refuse.
- VMT: a texture name's authored extension (`.psd`, `.tga`, `.vmt`, ...) names the
  `.vtf` beside it again (an earlier change this month appended `.vtf` to every dotted
  name, which broke shipped materials); other dots stay part of the name. A quote
  ends an unquoted token as in the engine. Previews read a file whose closing braces
  are missing, and treat `_rt_` names case-insensitively.
- `sprites/x.spr` (FGD defaults, many maps) resolves to `materials/sprites/x.vmt`.
- `Tokenizer::remainder()` returned a view that overran the buffer (upstream bug).
  FGD: a property named `report(...)`/`readonly(...)` is no longer eaten as a flag;
  nested parentheses in helper arguments no longer abort the file.

**Displacement paint.**
- A sample whose native normal is exactly `0 0 0` at distance 0 (what Hammer writes for
  every vertex it never moved; a reviewer counted 13,588 of 20,282 displacements in
  installed sample VMFs with at least one) now takes the face normal the first time a
  distance edit moves it (`canSculptDistances`). The save guard admits exactly that
  change to a normals row. A zero normal that carries a distance still refuses.
  `canEditDistances` keeps its meaning for the prop-ground code.
- With displacement brush sides hidden, picking prefers the faces that are drawn, so a
  hidden side no longer shields the surface of its own brush. A pick that misses the
  surface still hits the side (2D views, outline clicks).
- A double click paints a dab instead of reaching the selection tool. The paint bar
  writes only the edited field, cannot set radius 0, leaves keyboard focus with the map
  view for its button, mode list and slider, and says when the mode cannot paint the
  selection.
- Later the same day, the items first left open here:
  - Seams. Raise/Lower moves each sample along its own normal, so selected faces that
    meet at an angle pulled their common edge apart. Samples of that edge that have
    no distance yet now take one direction, the mean of the normals of the faces
    that share them (`sharedRestDirections` in `Map_Brushes.cpp`, passed to
    `SourceDisplacement::paintedDistances`). The save guard accordingly admits a
    changed normal for any sample whose saved distance is 0: such a normal moved
    nothing. Samples that were already moved keep their normals, so an edge that is
    already open, or whose two sides were moved along different normals, still
    needs Sew. Mixed-power edges share only every other sample. Smooth still does
    not move border samples.
  - A stroke no longer ends when a modifier key changes during the drag, and a dab
    the model refuses mid-stroke is skipped instead of rolling the stroke back. The
    footprint shows the direction the running stroke was started with.
  - The paint bar stays visible in a map that has displacements
    (`VmfScene::hasDisplacements`), so it no longer resizes the views when a face is
    selected. Maps without displacements have no bar.
  - A dab copies only the meshes it changes: the brushes have const forms
    (`paintedDistances`, `smoothedDistances`, `paintedAlphas`, `paintedOffsets`)
    that return nothing for a mesh the sphere does not reach.
- Still open: a stroke abandons its transaction if a foreign nested transaction is
  open when it ends (no interface path does that; a test pins it).

- VVD: MDL flag bit 26 (extra vertex data, CS:GO's second UV set appended after the
  tangents) no longer refuses a model; all 298 such CS:GO models, map props among
  them, have only that bit. Subdivision surfaces (bit 19) still refuse.

**Entity browser.** For Source maps the Group button now groups by kind of entity
(`mdl::sourceEntityCategory`: player spawns and teleports, lights and atmosphere,
props, logic, effects, sound, screen and cameras, items, decals, paths and physics,
NPCs, other) in that order, under a "Recently used" group of the last nine point
classes placed (stored per game in the preferences; undo/redo and moves do not count).
It is on by default for Source maps and shows whole class names; the sort choice
(Name, Usage) orders each group. Momentum's FGD lists 263 point classes, 65 of them
`env_`; 12 fall under Other. The table is by class name and prefix, written for
HL2-branch, CS:S and Momentum names; other games' classes it does not know go to
Other. Other map formats keep grouping by the name's first word.

The recent list is stored with a queued call, not inside `nodesWereAdded`: a
preference change notifies every panel, and doing that in the middle of the command
that adds the nodes crashed `EntityDefinitionCheckBoxList::refresh` (View panel) in
the `MapWindow` test, which replaces the definitions on the manager directly, so the
panel's check boxes were still those of the old definitions. Seen only in that test;
the editor announces a definition change before anything else can refresh. That
refresh now returns when its boxes do not match the definitions.

**Displacement paint, simplified (owner's request).** The Face inspector's
per-vertex controls (row/column, distance, alpha, XYZ offset, initialize buttons)
and its copy of the brush settings are gone; it keeps Create and Sew. Painting is on
the paint bar only: Raise, Lower, Level, Smooth, Blend, with Radius and Strength
(`SourceDisplacementBrushMode`; Offset painting removed from the editor). Set level is
`SourceDisplacement::leveledDistances` / `mdl::levelSourceDisplacementDistances`:
each sample moves toward the level by at most strength × falloff, never past it, and
shares seam directions with Raise/Lower; Shift uses the nearest sample's distance at
the stroke start (`distanceNearest`). The model's single-vertex and offset functions
remain (tested in TbMdlLib) but have no editor controls. The UV view and the
attributes of the Source face panel sit in a collapsible splitter
(`FaceAttribsEditor_SourceSplitter`, state saved). Inner triangle edges of a
displacement are flagged (`CachedEdge::displacementInterior`) and
`render::shouldRenderEdge` skips them under `RenderAll`, so only the selection filter
draws them. `MaterialBrowser.fragsh` crossfades a blend material's second texture
from left to right (`smoothstep(0.2, 0.8, s)`). The crossfade and panel changes were
checked in offscreen tests, not by eye in the running editor.

**Paint row, sliders, Issues crash (owner's requests, later still).**
`SourceDisplacementPaintBar` is a row above the map views again, but hidden unless
displacement faces are selected (it then takes its height from the views; a test
checks both). Radius, Strength and Height are `ui::SliderField`: a filled bar with the
label and value; drag sets the value under the cursor within the slider range, the
wheel steps, a click (no drag) opens an inline editor that accepts values up to the
limits, Enter or focus-out applies, Escape cancels, and focus returns to the widget
that had it. The info panel is collapsible in the vertical splitter. The Issues tab
crashed (`Node::issueHidden` from `IssueBrowserModel::data`): the model kept raw
`Issue*` that nodes free whenever they change, also outside commands (new materials
after a game path or library change) and when a document is reloaded, while the
view only rebuilt after a 500 ms delay and only on some notifications.
`IssueBrowserModel::forgetIssues` now marks them unusable at once on every such
notification (no model reset there, as these can come from the table's own selection
handling), and `data` and the actions read nothing until `setIssues`.
`tst_InfoPanel` reproduces the crash with the fix disabled (`M_PERTURB`).

**No buttons for displacements (owner's request, same evening).** The tool bar's
Displacements… button and the paint bar's on/off toggle are gone, with
`SourceDisplacementBrushSettings::enabled` and the inspectors'
`revealDisplacementControls`. Painting is on whenever the selection is displacement
faces. For a while `SourceDisplacementPaintBar` sat in the main tool bar; see above for
where it is now. **Wireframe** there is the preference `Map view/Show Source displacement
wireframe`: `MapRenderer` passes it to the selection renderer
(`BrushRenderer::setShowDisplacementTriangles`), and `shouldRenderEdge` drops inner
displacement edges when it is off. Creation stays in the Face inspector, shown when a
creatable face is selected.

**Crashes found in the editor the same evening, and what they showed about the tests.**

- Placing any entity crashed (`PreferenceManager::saveChanges`). The entity browser
  stored its recent list through a `Preference` built on the spot for the per-game
  key, and a pending value kept a reference to that object. Linux and Windows keep
  preference changes pending until saved; the UI test binaries save at once
  (`K(saveInstantly)`), so no test went through that code. `setPendingValue` now
  copies the preference. `tst_PreferenceManager` has the case (it fails on the old
  code), and `tst_EntityBrowser` has a test that runs with pending preferences.
  A new feature that writes preferences should be tested in that mode as well.
- "Apply game libraries" crashed in the next frame (`FaceRenderer::render` →
  `setAlphaFuncUniforms`). `Map::setSourceMaterialLibraries` replaces the materials
  and announces only a game file system change; `MapRenderer` dropped its borrowed
  materials only for a material collection change or a game path preference change.
  It now listens to `gameFileSystemWillChange/DidChange` too. The first version of
  the test passed without the fix: a catalogue rebuilt at the same size lands on the
  same addresses, where the stale pointers find the new materials. The test now uses
  libraries of different sizes and poisons freed memory (`mallopt(M_PERTURB)`), and
  crashes on the old code.

**Mounted games.** A gameinfo.txt `mount` block brings in other games by Steam app
ID; Momentum's mounts Team Fortress 2, Counter-Strike: Source, CS:GO and Portal 2,
which is where most of its 55,422 materials come from (29,623 without TF2, 7,211
with none of the four). `mdl::sourceMounts` lists them, `sourceSearchPaths` takes the
app IDs to leave out, and `Map::setSourceContent` / `setSourceDisabledMounts`
rebuild the content. The Materials settings show them as a second checklist under
the game libraries. The choice is stored per game
(`Games/<name>/Disabled Source mounts`, read by `MapDocument` and handed to the map
in `MapLoadContext::disabledSourceMounts`), so it applies when a map is opened; the
library checklist still needs Apply. HL2 content reaches Momentum as an ordinary
search path (`mount/hl2_dir.vpk`) and has no switch. The opt-in asset audit reports
a game's mounts and takes `SOURCEBROOM_AUDIT_DISABLED_MOUNTS` and
`SOURCEBROOM_AUDIT_COUNT`.

**Entity models the content lacks.** `EntityModelManager::model` returns nothing,
with a debug line, for a path the mounted content does not have; before, each was a
console error, and Momentum's FGD names six such files. A model that an entity of
the map names in its own `model` key gets one warning. "Source package not
installed" and "search path not present" are information lines now.

**Also.** A material whose value lacks its closing quote is read once more in editor
preview with quoted tokens ending at the line (CS:GO `ibeams_clean_color`).
`lightconenew(theta, phi, color)` of Black Mesa is drawn as a light cone with halved
angles, as its FGD describes them; its direction follows `lightcone` and was not
compared with Black Mesa's Hammer.

**Other.** `MaterialManager::findMaterialsByTextureResourceId` uses an index instead of
scanning the catalogue for every processed batch. Selected entities' `line()` helper
targets are found with one hashed lookup per entity and key instead of one comparison
per selected entity. `EntityBrowserView` rebuilds when the definition or model
manager revision changes, like the material browser. The ASCII name fold in the
browser sort is skipped in locales where `tolower` is not plain ASCII (Turkish).
`MaterialBrowser` compared a changed preference's path with the game path's value, so
it never reloaded on a game path change.

## Visgroup inspection deferral and exact VMF number fast path — 2026-11-20

Details are in [LINUX_PERFORMANCE.md](LINUX_PERFORMANCE.md). `NativeVisgroupEditor`
no longer inspects all native members while its window is being built; the collapsed
Visibility groups panel inspects when first shown (Momentum window build ~0.65 s →
~0.3–0.4 s on the measured map). `VmfScene.cpp` `numbers()` parses plain decimal
tokens with `std::from_chars` and falls back to the original classic-locale stream code
for every other input, so values, acceptance and refusal reasons are unchanged. This
corrects the earlier "~140 ms per edit" note: per-edit cost is the commit-time save
serialization (~23–25 ms here) and is the same on every inspector page while the panel
is collapsed; with the panel open, inspection adds ~23 ms per edit.

Time the model-level inspection with a real map (never committed):

```bash
SOURCEBROOM_PROFILE_VMF=<map.vmf> SOURCEBROOM_PROFILE_DUMP=<out.txt> \
  ../build/lib/TbMdlLib/test/TbMdlLibTest "Native visgroup view profiling opt-in"
```

## Linux installed-content profiling, browser crash and log isolation — 2026-11-20

Details and before/after numbers are in [LINUX_PERFORMANCE.md](LINUX_PERFORMANCE.md).
Summary: the owner's 19 Nov SIGSEGV was a material browser use-after-free (cells kept
pointers into a replaced catalogue); catalogue revisions are now process-unique and
cell views rebuild when the recorded revision changes. UI tests no longer write the
owner's log, and the log appends so a second writer cannot leave NUL holes. Momentum
map loading went from ~2.4 s to ~1.4 s on the measured map.

Profile with real content (no window under the offscreen platform):

```bash
QT_QPA_PLATFORM=offscreen SOURCEBROOM_PROFILE_GAME=<game dir with gameinfo.txt> \
  SOURCEBROOM_PROFILE_VMF=<map.vmf> \
  ../build/lib/TbUiLib/test/TbUiLibTest "Source installed-content frame profiling opt-in"
```

For a CPU profile without root, preload gperftools (`LD_PRELOAD=/usr/lib/libprofiler.so
CPUPROFILE=<file>`); sampling above ~1000 Hz drops samples, so compare shares, not
absolute counts. Keep profiles and map paths out of the repository.

## Installed FGD parse compatibility — 2026-11-20

The FGD parser now accepts syntax found in shipped game FGDs: `@mapsize`,
`@AutoVisGroup` and `@MaterialExclusion` metadata; `@NPCClass`/`@KeyFrameClass`/
`@MoveClass`/`@FilterClass`; `vector`/`color255`/`target_destination`/`script` I/O
parameters; the `report` keyvalue flag; extra `iconsprite(path, scale)` arguments;
flags with a description; a dangling `+` continuation; and (Source maps only) `\"`
inside strings. The opt-in `[.source-fgd-load]` test (`SOURCEBROOM_FGD_FILE`) parses
the installed Black Mesa (`bms.fgd`, `base.fgd`, `halflife2.fgd`), SDK 2013
`halflife2.fgd`, Portal 2 `portal2.fgd` and Momentum `momentum.fgd` with zero errors.
This is parse coverage, not in-editor entity authoring certification.

## Displacement paint bar, multi-face painting and hidden brush sides — 2026-11-20

- A paint bar sits directly above the map views (they are native windows, so nothing
  can float over them) whenever displacement faces are selected or paint mode is on:
  Paint toggle, mode, radius slider, per-mode strength or XYZ offset, and a status hint.
  It edits the same document-local settings as the Face inspector; both stay in sync.
- In paint mode a plain left drag on a selected displacement paints (Shift inverts);
  Ctrl+Alt+drag still works. One stroke paints every selected native displacement
  face, one undo step per stroke. A footprint circle (colour by mode, raise/lower
  arrow) follows the cursor. Strokes keep their face set; selection changes cancel.
- Brushes with a displacement face draw only their displacement faces, as the game
  compiles them (View > Brushes > "Show displacement brush sides" restores them). The
  sides stay selectable so further faces can still become displacements.
- Not done: no Hammer-style raise-to/flatten effects, no time-based airbrush (dabs
  follow pointer movement), no automatic sewing while painting across seams.

## Entity previews, Source assets and Hammer helpers — 2026-11-20

- Editor icons: FGD `iconsprite`/`sprite` paths resolve under `materials/` (with or
  without `.vmt`) and draw as camera-facing quads at Hammer's quarter scale, anchored by
  `$spriteorigin`. Momentum's `game+hammer` content supplies Hammer++ icons.
- Models: non-static (animated) MDLs and v45–47 draw in their reference pose; flexes are
  not applied and eyeballs are omitted. Unusable material names (`a:b`, traversal) fall
  back per material. Model materials fall back to the editor preview's base image.
- Materials: AXC with one entry per mip/frame/face (Momentum's animated
  `dev/water_normal`), BC7 (verified against Pillow on 65,536 random blocks),
  RGBA16161616F/RGBA16161616, `$hdrbasetexture`/`$hdrcompressedtexture` sky faces,
  normal/DuDv previews for refract/water, solid `$color` for untextured generic
  shaders, one leading `/` in texture paths, and dotted texture names.
- Hammer helpers: `sphere`, `line`, `lightcone` and `frustum` parse (inherited through
  base classes) and draw for selected entities. Other Hammer/Strata helpers parse
  quietly; identical re-included classes and routine Source FGD notes log at debug.
- Opt-in `[.source-asset-audit]` (`SOURCEBROOM_AUDIT_GAME`, `_FGD`, `_MODELS`,
  `_MATERIALS`, `_VERBOSE`) loads an installed game's FGD models and materials through
  the production loaders. Momentum: 198 FGD models, 6 missing files (stale FGD paths);
  55,422 materials, 1,115 remaining issues (missing content, engine-only shaders, CS:GO
  composites). Black Mesa: 291 FGD models, 6 missing; 14,423 materials, 316 remaining.
- Not done: models are not posed by sequence, a class shows one model even when Hammer
  draws an icon plus a helper model, and BC6H is refused. Sprite/helper drawing has not
  had operator visual review.

## Installed-game defaults, logos and compile-form wording — 2026-11-19

Ten installed-game editor/content profiles now ship: Momentum, CSS, Generic
Source, HL2, TF2, Black Mesa, Portal/Portal2 and L4D/L4D2. Game-path defaults follow
manifest-discovered matching installs, not a borrowed CSS root. Specific profiles
prefer their installed FGD (including bounded local-bin and separate SDK layouts);
Generic deliberately keeps bundled `source.fgd`. Explicit map FGD overrides remain
authoritative. Model resolution uses map/factory paths, not a global preference
singleton. Synthetic load coverage verifies included classes and an explicit
replacement definition. No installed FGD or game artwork is copied into the repo.

Generic now uses the same installed **HL2** icon as the material picker, not the
earlier bundled HL1 lambda. Local resource icons plus Steam shortcut/theme artwork
cover BMS, Portal2 and other missing icons; missing results are not cached forever.
Explicit custom logos still win. No game icon is enlarged and the Momentum cap
remains. The game-list `(experimental)` suffix is removed; profile metadata and
native/compiler/runtime admission gates remain unchanged.

The compile form uses `VMF Map File:`, short game/compiler labels and single-line
status, with detailed notes in tooltips/Advanced. Compatible discovered Tools++
is automatically selected only when no toolset/manual draft is configured.
Active tools say `Tools++ ready`; manual edits immediately restore the usable
`Use Tools++` action. Reselecting tools preserves per-family argument drafts.
Momentum still requires explicit BSP20 compatibility consent; no automatic
network download/consent bypass or new compiler/runtime branch support was added.

Verified: application/model/UI build; focused Source/VMF/Map_Assets/GameManager
model **248/248**, full offscreen UI **167/167**, Python packaging **6/6**, staged
Linux install **35 checks** (all10 profiles). Read-only installed-icon controls
pass **9/9**. Production resolver metadata opt-ins select actual Momentum's
`momentum.fgd` and Source SDK's `bin/source2009/bin/cstrike.fgd`, without reading
those FGD bodies or modifying games. No real-map build/gameplay, Windows runtime,
new AppImage or operator visual acceptance is claimed. Initial test include/
fixture-directory failures, global-prefs dependency refusal and superseded
no-auto-selection test expectations were corrected, not hidden.

The later owner follow-ups (incorrect unchanged-map warning, VMF browse control,
compact/hide ready state, Strata-on-CSS investigation, output-control ordering,
plain-language BSP label and stock SDK discovery) are tracked individually in the
top checklist of `BACKLOG.md`. The unchanged-map wording follow-up is superseded
by the verified 2026-11-22 entry above; the other unchecked items remain queued.

## Friendly compiled outputs and Generic Source logo — 2026-11-19

Build now publishes the successful BSP into the selected build/runtime game's
`maps` folder by default, or an explicit custom compiled-output directory. The
normal form shows the next exact BSP path, last current-attempt result and
**Open compiled folder**. Output choice is game-profile scoped and saved only
on deliberate Build/Play. An exclusive UUID directory still isolates each
compiler attempt, but the map basename is a sanitized lowercase saved-file stem,
without a UUID suffix (`testmap.vmf` -> `testmap.bsp`). Only the BSP is published;
the saved VMF is unchanged and compiler artifacts/logs remain in retained staging.
Build & Play also publishes to its runtime maps directory before requesting launch.

Existing destinations need default-No, one-attempt confirmation bound to the
pre-prompt canonical path, full SHA256 and opened file identity. Checks repeat
before compilation and publication. A cooperative destination lock, streamed
private sibling and no-direct-write publication avoid truncating an old output;
new destinations use no-replace publication. Changed/linked targets refuse, and
delivery failure retains the validated staged BSP with an actionable folder path.
This is not an atomic CAS guarantee against non-cooperating external writers.

Generic Source's explicit repository-provided lambda logo wins over an installed
CSS icon. Build/install rules include that existing artwork in Source-Generic,
without shipping a Half-Life profile or adding proprietary artwork. CSS icon size
and Momentum-only downscaling stay unchanged.

Application and test build passed; full offscreen UI **165/165**, Linux packaging
fixtures **6/6**, staged desktop/install **28 checks** passed. The staged Generic
logo/config were checked directly. Synthetic controls cover friendly names,
default/custom delivery, per-profile persistence, default-No refusal, file changes
during confirmation, late output conflicts, binary streaming, locks and retained
staging. Installed-tool opt-ins redirect compiled output into owned scratch; only
explicit Play can deliver into an installed runtime. No new actual game launch,
real user-map compilation, Windows runtime or AppImage publication is claimed.

## Native Ctrl+Shift and Linux workflow fixes — 2026-11-19

Native ordinary-brush Ctrl+Shift face dragging is now admitted, not sent through
unregistered generic MAP brush creation. Outward uses the existing typed CSG
registration/compound command with a private additive mode: retain original
solids/owners and their exact before data, adopt fresh source-attributed siblings,
include retained inputs in scoped metadata replay, and account one modification.
Default destructive CSG remains unchanged. Inward uses `ClipBrushesBothCommand`,
marks new caps as unbound and clones source-node metadata before typed admission.
Borrowed preview handles clear before rollback; zero, reversal and refused samples
preserve valid state. Displacements, unknown side payloads and other unsupported
CSG inputs still refuse the complete batch. No admission budget was raised.

Synthetic checks cover loaded cubes/wedges, world and brush-entity ownership,
texture-lock modes, UVs, IDs, repeated previews, cancel/commit, original/parked-data
tamper refusal and retry, redo disposal, saving/reopening, and actual 2D/3D
controller drags on freshly drawn native brushes. These are automated controls,
not Hammer/owner/native-window acceptance. Retained session registration budgets
also count discarded previews; very large repeated multi-brush drags can exhaust
capacity until save/reopen. Provisional reservation reuse/reclamation is a separate
follow-up, not a relaxed cap or a claimed fix here.

`gameListIcon` leaves original CSS32 rasters unchanged, downsizes Momentum64 to32,
preserves aspect/DPR and never enlarges a smaller raster. Only Source profiles use
this normalization; installed icons and non-Source game displays are unchanged.
Native Save As now configures Qt's default `.vmf` suffix before acceptance/overwrite
confirmation and rejects explicit wrong suffixes before a map write. Normal Save/Build on
older extensionless native paths asks for a new VMF path, without deleting/renaming
the old file. An unambiguous Source-only `Unknown` load uses the native reader even
without a suffix; explicit and multi-format loading are unchanged. The reported
private saved file was inspected only via a protected independent copy, which
passed the production VMF checker; it was not repaired or made a test fixture.

Tools++ setup now discovers native package layouts and a per-user cached complete
trio. The normal compiler chooser switches discovered families without a folder
picker; manual selection remains under Advanced. Optional Linux x86-64 download
requires explicit default-No publisher/terms consent, uses a compiled SHA256 pin,
HTTPS publisher/CDN allowlist, 8MiB compressed/32MiB expanded bounds, five redirects,
180-second timeout/cancel, strict checksummed gzip/tar paths/types/ELF layout and
exclusive private staging/atomic no-existing-target publication. No startup
networking, compiler execution during setup, binary bundling/mirroring, game-asset
download or permission-to-redistribute claim. Runtime changes refresh eligibility;
Momentum requires the existing explicit BSP20 opt-in. Only deliberate Build/Play
persists compiler settings. Offline fake replies cover errors, redirects, size,
timeout/cancel/restart and parent destruction; synthetic archives cover admission
and rollback, and the independently hash-verified official archive passed temporary
installation without execution. Downloaded compiler/game acceptance remains open.

Reproduction (from the workspace `sourcebroom` directory; build before testing):

```sh
wos-lock sourcebroom -- cmake --build build --target \
  TbMdlLibTest TbAppLibTest TbUiLibTest TrenchBroom SourceBroomVmfCheck --parallel 3
wos-lock sourcebroom -- env QT_QPA_PLATFORM=offscreen \
  ctest --test-dir build/lib/TbAppLib/test --output-on-failure
wos-lock sourcebroom -- env QT_QPA_PLATFORM=offscreen \
  ctest --test-dir build/lib/TbMdlLib/test --output-on-failure -R 'Vmf|Native'
wos-lock sourcebroom -- env QT_QPA_PLATFORM=offscreen \
  ctest --test-dir build/lib/TbUiLib/test --output-on-failure \
  -R 'Source [Bb]uild|SourceBuild|Source Tools|Game list icons|ImageListBox|MapWindow native Save As|Runtime game selection|Momentum can explicitly'
```

Current validation: rebuilt application/checker and model/App/UI test targets;
full App **59/59**, native model selection **228/228**, focused UI/setup **16/16**
(**303/303 CTests**) pass offscreen. The explicit pinned-package integration also
passes **4 assertions**, without compiler execution. Initial native split and
suffix/autodetect regressions were red before their fixes. The added two-command
metadata test initially exposed an intervening selection undo item in its fixture;
selection now belongs to the operation under test, and both grouped/entity cases
pass scoped parked-member replay and authored-metadata drift refusal/retry. Fresh
source-only reviews found no blocking issue; retained preview-capacity exhaustion
above remains an explicit nonblocking follow-up, not a claimed correction.

Earlier full-suite/package receipts below remain historical. This work does not
rebuild/publish an AppImage, launch a game or close the Source/owner acceptance gates.

## Local AppImage and Linux desktop validation — 2026-11-19

The local executable `../build/SourceBroom.AppImage` is built and checked, not installed
or published. **This host-built artifact requires GLIBC up to 2.43.** Other-distribution
release support needs the older supported build baseline and its own acceptance.
No new release/candidate version, default cap or editor/save contract is implied.

Linux deployment uses a custom `resources/linux/AppRun`: invoke the real
`usr/bin/trenchbroom`, not the root `AppRun.wrapped` symlink. Qt otherwise resolves
plugins/resources from the wrong base. Keep argv/CWD intact and let the outer
platform-theme hook preserve explicit overrides. CPack outputs must use its owned
`CPACK_TOPLEVEL_DIRECTORY` and declare `CPACK_EXTERNAL_BUILT_PACKAGES` in image-only
and default ZIP modes. `StartupWMClass=SourceBroom` matches the actual X11 class;
Wayland's desktop filename/app_id remains `sourcebroom`. No host association install.

With verified official linuxdeploy/Qt-plugin executables in the build directory:

```bash
# From SourceBroom checkout. Record deployment-tool/runtime provenance.
# No system installation or publishing; use already verified deployment tools.
cmake --build ../build --target TrenchBroom --parallel 2
# Local unstripped mode avoids the bundled old strip tool's host DT_RELR incompatibility.
# Do not disable dependency errors or silently change the CI distribution default.
APPIMAGE_EXTRACT_AND_RUN=1 NO_STRIP=1 cpack --config ../build/CPackConfig.cmake \
  -B ../build/local-appimage -D CPACK_SOURCEBROOM_APPIMAGE_ONLY=ON
python -B tools/test_linux_packaging.py -v
python -B tools/check_linux_install.py --build-dir ../build
python -B tools/check_linux_install.py --appimage ../build/local-appimage/SourceBroom.AppImage --qpa wayland
python -B tools/check_linux_install.py --appimage ../build/local-appimage/SourceBroom.AppImage --qpa xcb
```

The install checker only executes **trusted locally built** artifacts; it is not an
untrusted-AppImage sandbox. All staging/HOME/MIME-cache writes are owned scratch.
It audits the actual launcher, not just the binary inside the bundle. Exact QPA is
required for image checks: this package need not include offscreen, and no native
backend fallback is accepted. Current results: staged28checks, image39/backend,
mounted runtime6backend/theme combinations and6Python regressions pass.

Optional native runtime probe (separate build, never installed/in the editor):

```bash
cmake -S tools/linux-desktop-probe -B ../build/linux-desktop-probe -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build ../build/linux-desktop-probe --parallel 2
# Set CHECK_ROOT to the scratch directory printed by an AppImage checker above.
python -B tools/check_linux_desktop.py \
  --probe ../build/linux-desktop-probe/SourceBroomLinuxDesktopProbe \
  --appdir "$CHECK_ROOT/stage/squashfs-root" \
  --qpa xcb --qpa wayland --portal --output-parent ../build
```

This verifies8real Qt/GL backend/app-scale samples, measured DPR/framebuffers and
bundled Qt mappings. Split `/proc/<pid>/maps` into its five fixed fields plus the
whole pathname: whitespace/Unicode inside library paths must not be reported as host
Qt leakage. The review-found parser issue has a red/green test and real8/8 space-path
probe pass. Portal evidence is filtered to the probe's unique sender.
Its explicit Close of its sole owned request is **cleanup, not a physical Cancel
button test**; Qt 6.12 hide does not send Close. Dialog construction waits until the
event loop runs so asynchronous portal capability discovery does not choose a widget
helper early. Source quality43assertions×8 and synthetic bundled-runtime painted
edit/drag/undo100/backend pass; these do not substitute for operator acceptance.
XCB editor startup/normal owned close passes; Wayland startup only was observed before
controlled own-process termination. See [VALIDATION.md](VALIDATION.md) and
[lextest.md](../../lextest.md) for exact scope and remaining physical checks.
The standalone probe has its own compilation database; point clangd there rather
than treating main-editor fallback Qt-header diagnostics as actual probe errors.

## Linux cold-asset hardening — 2026-11-19

`VpkFileSystem` now checks its existing 256 MiB combined preload/body budget at the
start of the deferred payload closure, before split-chunk access. Do not move this
into indexing: the complete catalogue still includes oversized entries. Only their
payload demand refuses, with the budget diagnostic taking precedence over a missing
chunk. Archive range checks and zero-length/preload-only dispatch are unchanged;
there is no new cap, handle cache, retained token or ownership dependency.

The synthetic section `oversized metadata refuses before demanding a numbered chunk`
fails2/17 assertions on the old path and passes17/17 after, with admitted-size boundary
and exact ordinary-byte controls. Rebuilt app/checker/relevant test targets; focused
FS/Source6/6 and full headless873/873 pass. A fresh source-only review finds no issues.
This is unnecessary I/O avoidance for refused entries, not measured general cold-load
acceleration. See [VALIDATION.md](VALIDATION.md) for retained fixture corrections and
[LINUX_PERFORMANCE.md](LINUX_PERFORMANCE.md) for remaining profiling/cancellation work.

## Linux material CPU-cost continuation — 2026-11-19

`MaterialBrowserView` now keeps one optional full Name order plus per-collection Name
orders, not per-query layouts or owning material/resource references. It publishes an
order only when the existing gather → filter → sort path retained every source entry;
there is no cold full-catalogue pre-sort for a narrow query. It does not substitute
`MaterialManager::materials()`, which deduplicates names that the browser must retain.

Before reading cached pointers, validate map generation, manager identity, catalogue
revision and the enabled collection pointer sequence. Manager switches, disabling and
`clear()` purge both cache forms. Query/folder/ALL/ANY/Used-only filtering runs against
live names/counts. A filtered cached order is reused only when strictly increasing
under the unchanged natural case-insensitive comparator. Ties and disturbed in-place
names fall back to gathering original entries, then filtering and the original
unstable sort; do not introduce a tie-breaker or assume names cannot mutate. Usage sort
is always live. Caption/font/DPR/layout work is not cached by this change.

`Map::updateFaceTagsAfterResourcesWhereProcessed` also returns when the smart-tag
registry is empty. The skipped face method then has no matcher work; resolved embedded
defaults and other resource observers remain live. Do not extend this to tagged maps
without retaining the positive embedded-default/shared-resource controls.

New normal regressions compare complete pointer sequences with the original pipeline,
including grouped/shadowed/tied entries, live name/usage changes, catalogue lifetime,
enabled-path changes without revision changes and cold-sort item counts. The opt-in
`Material browser Name order profiling opt-in` verifies all query order checksums.
Three warm 20k/12-query samples: median **762.93→195.23 ms**, **12→0 Name sorts** with
12 actual layout rebuilds. This is CPU-side elapsed control time, not universal FPS.
The no-tag 8,192-brush / 100-notification control removes **819,200 brush visits**.

Current ordered gates: product app/checker build succeeds; full headless **873/873**;
a later completion-test-only focus/popup wait passes its headless case separately;
final native UI **152/152**, **18,378 assertions/backend**, plus actual-GL filter parity
**6,851** and thumbnail quality **42 assertions/backend** on Wayland/XCB. The old native
completion failure and initially incorrect append-based benchmark setup are retained.
See [LINUX_PERFORMANCE.md](LINUX_PERFORMANCE.md) and [VALIDATION.md](VALIDATION.md).
No new package, byte/residency budget, default cap or Windows validation is claimed.
Earlier development/validation notes below retain their original measured scope.

## Linux follow-up: event-loop readiness and texture-notification fast paths

UI tests must not assume one `processEvents()` dispatches all queued zero-shot
refreshes or nested layouts. Use bounded `QTest::qWaitFor` predicates on actual
readiness, keep direct model-capability checks and enabled/disabled transitions,
and retain visibility/preview/modal/undo assertions. Do not force focus or invoke a
private refresh to make the test pass. The three previously failing group/CSG/map-
inspector tests now pass on offscreen/Wayland/XCB without production UI changes.
Strict StringMakers fixtures include existing Source connection/face metadata.

`Map::updateFaceTagsAfterResourcesWhereProcessed` now returns before lookup for
empty IDs and before tree traversal when all matching materials have zero usage.
Face AssetReferences count usage synchronously; any positive usage preserves the
old update path, including shared texture IDs. Do not replace this with cached
usage/name authority or suppress embedded defaults for used materials. Regression
coverage sends the actual ResourceManager notifier, counts model visits and checks
embedded flags set/clear, mixed/duplicate/shared IDs and unchanged modification count.

Build `TbMdlLibTest`, then run `Map resource notification profiling opt-in` explicitly
for a synthetic8192-brush/100-notification CPU control. It does not time GL uploads,
large catalogue matching or arbitrary maps. Current default headless suite856/856;
Wayland/XCB default UI150/150each. Full results/limitations: LINUX_PERFORMANCE.md.

## Native Linux I/O, GPU controls and profiling

See [LINUX_PERFORMANCE.md](LINUX_PERFORMANCE.md) for workloads, timings, limitations
and remaining work. VMF destination comparison uses a sized bulk binary read, with
size/read/trailing-byte errors refusing publication. Both complete comparisons and
backups remain. POSIX replacement copies only ordinary access bits with fchmod on
the exclusively created temporary before fsync; new files stay private. No ACL,
ownership, concurrent-writer compare-and-swap or directory-fsync guarantee is added.
DiskFileSystem iterator-construction errors other than missing/non-directory roots
return an error and retain the previous complete cache, matching traversal failures.

Build first, then run `python tools/profile_source_linux.py --build-dir ../build`.
The helper generates 10k materials sharing a small authored VTF and 1,024 brushes,
uses unique retained build-directory scratch, and runs the production content/load/
cancel/byte-I/O profilers. `--paint` additionally opens a temporary native test window;
select `QT_QPA_PLATFORM=wayland` or `xcb` explicitly. No installed assets, global
cache dropping, profile mutation or original-map writes are required. Timings are
warm synthetic controls, not cold-VPK, high-resolution texture or OS-input guarantees.

The existing `Source smooth thumbnail GPU quality opt-in` and
`Source material actual GL view large filter parity control` admit Windows, Wayland
and XCB, not offscreen Qt. Invoke the latter with
`SOURCEBROOM_MATERIAL_FILTER_CONTROL=1`; keep all pixel/filter/aspect/mip/anisotropy
and action-safety assertions. Both native Linux backends pass these controls.
A full headless run passes851/855; the four failures and one GCC template warning
are recorded in LINUX_PERFORMANCE.md/VALIDATION.md, not hidden by the focused passes.

## Embedded material-browser drag invalidation

Keep the MaterialBrowser wrapper and its view consistent: an ordinary document
change must not invalidate the complete thumbnail layout. Update the selected
material and repaint; MaterialBrowserView already invalidates usage-sorted/hidden-
unused layouts on material-count changes. Material-collection replacement, filters,
sorting, icon size and document reload still rebuild the layout. The wrapper-level
regression exercises actual nested brush transforms, outer commit and undo, plus
positive usage/filter/catalogue controls; a standalone view test alone missed this
bottleneck. `layoutBuildCount()` provides a cheap completed-path profiling counter.

The opt-in painted profiler accepts `SOURCEBROOM_PROFILE_TOOL=move|resize|nested`
and `SOURCEBROOM_PROFILE_INSPECTOR=map|entity|face`. Move and resize exercise the
production tool lifecycle, including resize rollback. `SOURCEBROOM_PROFILE_LONG_DRAG`
selects 401 updates by default; `SOURCEBROOM_PROFILE_NO_PAINT` explicitly selects a
CPU-only control with zero frames, not a rendering benchmark. Visible controls use
dark mode. The older entity-inspector switch remains compatible. Preserve the
candidate authorizers, outer-commit certification, independent save guards and
exact undo checks. Autosave is separately gated on no active transaction; a new
zero-interval regression verifies both provisional and cancelled drags write no
backup and a committed edit can still back up normally.

## Linux path and deferred-inspector regression checks

Source texture paths must reject Windows drive-qualified paths (including `C:foo`)
and alternate-stream syntax on every host, not just Windows. Do not rely solely on
`std::filesystem::path::is_absolute()` or `has_root_name()` for this: POSIX treats a
Windows drive prefix as relative. The texture-path matrix covers all four material
modes, terrain layers/masks, tool textures and editor fallback blocks, retaining
positive relative-path normalization controls and absolute/UNC/traversal refusals.

Use host-native temporary absolute paths for SourceBuild command-array fixtures;
retain spaces in tool, game, staging and map paths and exact argument comparisons.
For the displacement inspector's first deferred refresh, wait on the required
control state with a bounded `QTest::qWaitFor`, not one `processEvents()` call. Qt's
GLib dispatcher need not deliver a newly queued zero timer in that single call.
Keep the subsequent intentionally unflushed stale-selection checks unchanged; do
not disable GLib or force synchronous production refreshes to satisfy the test.
The 2026-11-18 Linux follow-up passes 315 focused cases; see VALIDATION.md for scope.

## A5.83 interactive validation and product resource boundary

`Map::commitTransaction` treats nested transactions inside an outer LongRunning
scope as provisional previews. Per-command candidate authorizers are unchanged;
whole-scene VMF certification is required at the outer commit, and independent
serialization/save checks remain strict. A failed outer certification cancels the
entire gesture. Standalone Oneshot edits retain immediate certification. Do not
interpret an inner preview commit as a certified, independently published document.
Tests cover final save, exact undo/redo, cancel, immediate non-finite refusal and
unrelated invalid content refusing saves/final commits in both scope types.

The GL abstraction reports a conservative anisotropy cap (1 for unsupported/mock
backends). GlQt queries only with an active context, checks EXT/ARB availability and
caches the cap per wrapper. Smooth mipmapped sampling clamps to16; nearest, single-
level and legacy hard-cutout paths reset supported samplers to1. GlDebug forwards
the capability. Native GPU and bounded-cap CPU tests cover actual state and resets.

Windows packaging explicitly installs Qt6::QICOPlugin: linked-DLL deployment alone
does not discover runtime ICO readers. Isolated plugin-root tests reproduce the old
normal failure and decode both local game icons with the new package. No artwork is
bundled. CMake copies/installs only the three Source profiles plus Source-common;
upstream configurations stay in the repository as fixtures. When updating an old
installation, remove only unchanged, identified legacy game resources; CMake install
does not automatically delete old files. Do not erase user-modified/custom resources.
Mac/Linux resource rules are curated too, but this wave validates Windows only.

The toolbar only navigates to the existing displacement authoring controls, and
Source attributes gain a scroll area; neither path grants edit permission. Parent
inspection only, no independent-review or engine acceptance. Frozen code, eight
complete suites and retained strict compiler/object policies bind this candidate.

## A5.82 render/edit UX (installed and checked)

Material usage-count notification changes name-sorted/show-all border state, not layout;
repaint only. Usage-sort or Hide unused still invalidates. Fixed64px-scaled slots remove
full-catalog remeasurement after asynchronous image dimensions arrive; actual pixels
fit aspect at draw time. Browser sampling is independent from world-view pixel-art
preferences. No material/image decode is required to construct the fixed grid.
Source binary cutouts keep authored mips/honor the requested sampler; legacy cutouts
retain the old hard-edge policy. MAG filtering is normalized to valid non-mip enums.
World defaults are trilinear/linear; explicit user selections remain respected.
No anisotropy setting, new mesh cache or relaxed numeric/authorizer path was added.

Test-first old behavior fails48assertions/6failures for defaults/temp/layout and
120/3failures for cutout mip/filter handling. Final CPU render/edit controls2/180pass, including25%-300%size coverage;
30usage notifications0rebuilds,10translate/undo and10duplicate/undo0rebuilds with byte-
exact original VMF after undo. Paired A/B differs only in unconditional versus selective
usage relayout; about1.45s to1.65ms for30notifications,974ms to5.12ms for moves and
970ms to5.87ms for placement in20k-catalog/single ordinary brush fixture. Do not turn
these bounded/cache-dependent measurements into arbitrary-map, geometry or FPS claims.

Native GPU1/16 observes interpolated red/blue pixels despite nearest world prefs,
approximately aspect2 within integer-pixel crop tolerance, sampler9987/9729 and authored
max mip2. Alpha3855 remains passing. All755/1770789 plus18inspector,11native and53SDK gates pass. Initial quality fixture
needed explicit registration of its manually-created GPU resource; no production
loader workaround was added. A private frame-output directory was also missing in
one batch; rejected evidence remains. Exact installed strict checker and owned GUI
pass with system-only PATH, exit0, unchanged owned input/payload/shortcut and no forced
stop. Load7.359s is smoke, not a latency benchmark. Nine metadata paths close without
changing tested code/eight tests/two products/strict objects or adding binary copies.

Delete dev clutter only after exact TestEnvironment path/test-name/hash checks.
Cleanup manifest identifies11folders/7,810,439bytes, no junctions/reparse points or
user originals. Default test sandbox now lives under OS temp/SourceBroom-tests;
all tests retain Unicode/test-name coverage. No broad directory-name-only deletion.

## A5.81 material libraries and previews (installed and checked)

Source editor libraries are an optional ordered Map override. Build/validate a
replacement filesystem before publishing, preserve the outer filesystem address,
notify content users, and reload model/material bindings without VMF/history/profile
mutation. Refuse mid-transaction changes and invalid game roots. First checked root
wins duplicates; an explicit empty list differs from the default profile root.
Discovery owns its result, is polled on the GUI thread, and is stopped/joined before
panel destruction. Remembered checklists require Apply; they are not runtime mounts.

EditorPreview is a last-resort image approximation, separate from Strict and terrain
assessment. It does not execute proxies. First-frame/face VTF preview retains bounded
input/output checks; strict direct decoding still rejects animations/cubemaps by
default. The browser shader draws pending/error checkers even without a texture.
GPU controls exercise this branch and the production browser; red-image capture
explicitly excludes the new magenta placeholder to avoid false-positive acceptance.

Legacy Momentum compatibility requires an explicit bool and BSP20 output contract;
Tools++ is never labelled BSP25. Test coverage includes refusal by default and real
provided tools producing header20 with the Momentum game directory. Engine acceptance
is not established. Friendly labels changed an old basename assertion; unknown-shader
preview success is now tested alongside strict refusal and missing-image failure.

Frozen code/config 1,975 paths plus all-source/resource hashes bind ten targets,
eight suites753/1770604, 18 inspector, 11 native Windows and 53 SDK pipelines.
Old strict numeric policies/objects and same-source unaudited10refusals remain exact.
Initial resource failure was an owned clangd indexer using ~28GiB; only that session's
verified child was stopped, with no OS/paging/compiler-policy or user-process change.
Parent source inspection only, not a new independent-review sign-off. Installed strict
checker and owned GUI pass with system-only PATH, exit0, unchanged input/payload and
shortcut. Load6.69s is smoke evidence, not a latency benchmark. Whole editor performance,
all-shader/engine parity and whole roadmap
are not certified; warm/cold material-audit timings are not a UI speed benchmark.

## A5.80 bounded mapping usability and crash safety

ExtrudeTool clears borrowed preview faces before rollback can delete nodes; outward
split/stamp publish handles only after successful all-or-empty addNodes. Refused inward
content updates delete still-owned candidates; failed subsequent additions roll back
content/selection. Empty inward additions can still mean valid content-only work.
Native authorizers, provenance/IDs, creation/save gates and strict FP/Ground are unchanged.
Both snapping delegates return their initial handle at zero/near-zero movement rather
than normalizing zero. This guard is source-derived, not a physical gesture test.

The test-first native two-brush regression failed old code (76 assertions/10 failures);
expanded final resize/split/stamp × inward/outward × author/preview matrix passes
114 assertions. Inward stamping intentionally refuses before rollback and retains
original live handles; do not weaken production behavior to make tests pass. Exact
original WER c0000409/subcode7 cause is unknown without a usable stack. No exact-episode
fix claim, linked-group injection or exhaustive preview-then-refusal coverage.

CrashReporter retains SEH and adds CRT SIGABRT/std::terminate reporting, atomic reentry,
report-before-recovery, caught recovery exceptions and native `.vmf` extension. Mutable
document lookup and CrashDialog run only on the GUI thread; worker fatalities report
without GUI/map recovery. Copy/Open-folder/issue actions are explicit, no telemetry.
Final owned GUI SIGABRT test verifies a report and unchanged native recovery/original,
then expects abnormal subprocess exit; no user app is killed. Not arbitrary hard-fail,
OOM, deadlock, portable signal-safety or worker-recovery certification.

Source panels are collapsed by default, with nonmutating bookmark navigation and
finite-direction guards. Source-only preference filtering preserves explicit content
remounts on unrelated UI changes, while deliberate profile path changes still apply;
Quake behavior remains unchanged. Session remounts are not persisted through reload.
Runtime settings persist under the content scope but initialize compiler caches from
the loaded runtime, not that scope. Adopt recognizes CSS/Momentum contracts even with
no stock tools. Explicit Tools++ results set family 2 before draft storage/populate.
New tests cover cancellation/remount/native immutability, unrelated/relevant preference
notifications, both runtime override reopen directions and actual owned chooser callback
from Custom with 0↔2 draft restoration. Qt's internal folder validation is not tested.

Only bundled starter.vmf changes: strict scene 7/42/zero unprojected, exact grass VMT/VTF
indices verified read-only in installed HL2 mounts; stock CSS/Momentum and supplied
Tools++ compile controls pass. No user originals, global config, game runtime or stock
asset payloads are modified. No full CompilePal or automatic BSP embedding implementation.

Initial full-test/source-review blocks and owned test-dialog timeout are retained in
private mapping-usability evidence. Corrected tests preserve old scroll/history
assertions by expanding all three optional sections. Independent correction review
ACCEPTS source only. Parent ten targets/zero MSVC diagnostics; eight suites750/1770459,
18 inspector, four model, 11 native Windows, 48 stock + four extra compiler pipelines.
17 existing implementation paths + five docs/no new files; 2631/2653 protected paths
exact, cumulative223 dirty (214 prior + nine newly dirty; MapDocument was already dirty).
The initial private install scope guard stopped before payload writes because224 was a
wrong estimate; exact A579manifest214 ∪ implementation ∪ docs proves223. No allowed
path/code/test/permission widening. Installed strict checker and owned GUI pass with
system-only PATH, unchanged input/payload, exit0 and9.08s smoke load (not latency).
Exact nine-file metadata-only closure preserves frozen1975code, eight test binaries,
two products, strict objects, full payload bindings and the unchanged shortcut.

## Historical A5.79 one local stream per native plane, unchanged numeric policy

Private planeText replaces nine independent number() stream setups with one owned
ostringstream per plane. It explicitly sets the same classic locale and max_digits10;
defaultfloat/zero width/sign/exponent flags persist across double insertions and
separators. No arithmetic, narrowing, to_chars, normalization, global runtime locale,
retained stream/cache, callback, new API or setting. Every coordinate stays finite-
checked and retains invalid_argument("VMF non-finite edit"). Removed allocations and
grouped finite checks can change OOM/stream-failure/FP-trap sequencing; identical
failure ordering is not claimed. No exhaustive FE/environment certification.

number(), axisText(), polygon-cache formatting and all native caller/authority/ID/
registry/profile/save guards remain raw-byte exact. Only planeText changes in the
production file; replacing it with baseline recovers the complete original raw file.
Removing the added case and two includes recovers the entire original test file.
All 2,651 other baseline paths exact before five docs, 2,646 after; no new paths,
seven wave paths, cumulative 214 dirty files unchanged. No headers/FP/Ground/CMake/
UI/FS/worker change. Existing A578 per-call classification and A577 candidate work kept.

TEST-FIRST 1 case / 296 assertions passes old production, candidate and final build.
Five translations (zero, integral, fractional/negative, 1e-7 scientific scale, >1024)
under inherited-default versus comma/grouping C++ locales. Test-only locale guard
restores prior locale under unwinding; no settings or file writes. Independent legacy
nine-stream oracle builds expected plane tokens; complete VMF equals original document
with only these value edits. Stable native entry bindings, unchanged live brush/raw
bytes, exact reparsed plane points and restored original bytes. Original signed-zero/
exponent spelling preserved in unchanged case, not direct edited-negative-zero proof.
No NaN/inf/DBL_MAX/subnormal/all-FE/allocation/failed-stream injection. Document token
replacement is intentionally reused, not a second independent serializer.

All 15 benchmark runs kept: old3/new3/new-repeat3/old-reversal3/new-final3; first new
batch slower, unchanged clone/set control variable. Reversal plan declared before
reversal, old raw A578 and restored candidate hashes checked; entire profile file
identical across runs, no alternate binary copies. Each run: 1,000 public admissions
at 6/26/98 faces, 3,547 exact native/live/original-byte assertions. Combined six-old/
nine-new medians ms: 117.3775->106.51,505.7495->471.687,1982.565->1785.41
(9.26/6.74/9.94% lower). Strong batch variability, not paired/randomized/statistical
certification or reliable universal whole-path benefit. No isolated formatter timing,
allocation count, FPS/editor drag/save/startup/all-phase/engine claim.

Final ten Release targets: 73.42s, exit 0, zero MSVC diagnostics. Eight suites 746 /
1,770,216; 18 inspector, four model (1/296,2/384,4/5901,1/72), 11 native Windows and
48 stock SDK controls pass. Strict objects and old three compile policies exact A578/
A574; fresh unaudited same-source ten controls pass/scratch removed. Two independent
final source reviews ACCEPT, reviewers executed nothing; remaining coverage bounds
explicit. Latest LSP retains old style findings. No semantic/new-test failure.
Guarded single-normal update and exact installed strict checker/system-only PATH pass;
owned normal GUI profile/open/viewport action/close passes exit 0, load 7.67s (smoke,
not latency), no forced stop. Owned inputs/payload unchanged during controls. Existing
proven Windows/receipt/helper/normal-payload procedure reused with no packaging failure.
Only then exact nine-file metadata closure: four docs plus README/patch/receipts; fifth
Quickstart already final. Freeze 1,975 code/eight tests/two products/strict objects and
plain shortcut; other worktrees unchanged, no backups/new releases/commit/push. All
final guards rerun, process census 0. VALIDATION.md. Whole roadmap remains open.

## Historical A5.78 share immutable classification, never native edit permission

Brush nodeEdits previously called the same recursive opaque(document, solid,
displacementSides, polygonBlocks) classifier for polygon-cache edits and every changed
face. Both exemption sets finish preparation before a new lazy local optional<bool>;
the document and those sets remain fixed throughout the invocation. Reuse an engaged
false correctly; a true still triggers the original caller-specific refusal, and a
throw never publishes a value. No fields, API, persistent cache, borrowed async state,
worker, lock or setting. Reentrant calls get separate locals; concurrent scene mutation
is not newly supported. The classifier's const document reads have no mutation callback.

Topology's different nullptr displacement exemption remains a separate untouched call.
All geometry-reference, owner, prototype, side-state, native cache, mesh provenance,
creation/generated, clipping, version, visibility, ID and edit/save checks still execute.
No numeric format, general clone, Ground, FP, header, CMake, UI or filesystem change.
A whole-file RAW inverse removes only the local helper and two call substitutions to
recover exact old VmfScene bytes. Removing only the two added cases recovers the exact
old test-file bytes. All 2,651 other baseline paths are raw-byte exact before five docs
(2,646 after); no new paths, seven wave paths, cumulative 214 dirty files unchanged.

TEST-FIRST two cases / 384 assertions pass on unchanged A577 production, then candidate:
none/one/all material changes and translation, native cache present/absent, two
validate/apply/reparse/restore cycles, exact points/materials/original bytes. Unknown
last-source-side attachment or solid property/block still refuses even another face
alone changes; both hypothetical and serialization rejection, then valid restoration.
Unchanged opaque originals retain lossless read/serialize. Other-side distinction is
source-derived, not separately asserted. Existing malformed cache, mesh, topology,
provenance and Ground tests remain. No scan-count or allocation/mid-scan exception
injection, exact-error-string or exhaustive combined high-face/cache/mesh matrix claim.

Same complete test file before/after; existing public 1,000-call native validation
control at 6/26/98 faces, three serial runs each. Medians ms: 122.946 -> 121.556,
611.664 -> 501.701, 3497.6 -> 1912.3 (1.13 / 17.98 / 45.33% lower). Baseline 6-face
197.63ms outlier retained. Legacy clone/replace cost control and all 3,547 native
side/plane/live/original-byte assertions unchanged. Not paired/randomized/statistically
certified, isolated classifier timing, FPS/editor latency/drag/save/startup/all-phase/
universal or engine-physics evidence. Prior A577 construction improvement retained.

Final 10 targets: 76.66s, exit 0, zero MSVC diagnostics. Eight suites 745 / 1,769,920;
18 inspector, three final-binary model controls (2/384, 4/5901, 1/72), 11 native Windows,
48 stock SDK pipelines pass. Strict objects and old three compile policies exact A577/
A574; fresh same-source unaudited 10 controls pass, scratch removed. Two fresh final
source reviews ACCEPT, no execution by reviewers. Parent raw-byte check resolves the
reviewer's normalized-read caveat. Parent exact-edit/CP1252/raw-CRLF-marker failures
only affected external evidence preparation, not source or runtime; retained in notes.
Installed strict checker and owned normal GUI pass with a system-only PATH, exit 0,
load 7.36s (not a latency benchmark), no forced stop or owned-input/payload mutation.
Packaging preflight initially used the wrong Windows line-ending mode and stopped
before installation; original canonical check restored without changing source. After
successful product copy, a wrong receipt-helper name stopped finalization. Guarded
recovery used the existing save_receipts helper, changed only the two receipt files,
verified self-excluded payload hashes, and only then ran installed controls. No second
install/relink, source/runtime workaround, backup or suppressed guard. Full logs kept.
Final closure changes exactly four docs plus README/patch/receipts (nine metadata
files); fifth Quickstart already final. All 1,975 code paths, eight test binaries, two
products, strict objects and shortcut stay frozen. VALIDATION.md. Broader work open.

## Historical A5.77 one owned Brush candidate copy, exact legacy final state

BrushNode::cloneWithBrush(constBrush&) returns an owning detached snapshot: existing
constructor copies candidate once and clears faces, helper restores each selected
CANDIDATE index once, cloneLinkId then cloneAttributes. Source/candidate face counts
may differ. Node parent/selection/tags/transients not copied, just ordinary-clone
metadata; face native side positions/UV/surface/tags/precision/material references and
shared immutable displacement stay candidate data. General ctor/doClone bytes exact.
No member-layout/destruction-order change. unique_ptr protects all restoration/copy
exceptions; detached cache/issues start invalid, omitted replace notifications have
no live ancestor. No renderer-cache allocation or deep-displacement-copy claim.

VmfScene::validateContentsImpl only Brush variant uses helper; wrongtype refusal same.
Entity/Group keep old cloning/checks/returns. Executable audit compares whole Source
prefix, implementation guard prefix and entire downstream nodeEdits/emission/save
suffix byte-exact. No cached admission, new registry/ID/proof/native authorizer/profile/
save/Ground/FP/FS/UI/CMake changes. New C++ cloning helper is not authoring authority.

Tests compare exact legacyclone+setBrush plus independent metadata and none/one/multi/
all-selected cases across fewer/equal/morefaces, high indices/deselectiontozero, unchanged
source/candidate, distinctgeometry/resetrender marking, node/face tags, protected
precision and native side positions/UV/surface/materials. Usagecounts1->3->1 and
NodeContents-cleared inputs; displacement sharedptridentity/payload and base64/peak80,
legacy logical+physicalbounds. RegisteredBrushFaceEntry denies both old/new detached
hypotheticals and admits liveowner; wrongtype/duplicatebinding/hidden refusal intact.

TEST-FIRST public admission profiler file bytes identical before/after. Initial trig
fixture failed40plane-point oracle assumptions while admissions/live/nativebytes all
passed; final dyadicgrid fixture strengthensepsilon1e-9 toexact==, production numerical
policy unchanged. Firsthelper expectations wrongly treated Node.logicalBounds asbase
and hypothetical validation as livepermission; correctedTESTONLY via actual legacy
contract/literal64/80 and stronger realobserverchecks, no production mismatch found.
Rebuild exposes oldC4702 return0afterfatalFAIL; explicit->size_t/removeunreachableonly,
FAIL/alloldassertions retained, no suppression. All failure artifacts retained.

Samebinary component5alternatingpairedrounds/2000snapshots at6/26/98faces: medians
49.62%/42.65%/52.09%lower. Public native admission3serialruns/1000callsperfixture:
med131.905->128.818,656.01->647.864,3745.72->3628.56ms,1.2..3.1%small/noisy—not
statistically reliable whole-path gain; no FPS/drag/save/startup/allphase/universalclaim.
Full pipeline remains dominated by native guards/edits/emission; A576 browsing retained.

Five code/test paths only,2648others exact before5docs/2643after; no new paths. Old
BrushNode test suffix exact; oldScene suffix exact except fatalresolver cleanup. Source
1975/eighttests/twoproducts frozen;214-file cumulative dirty patch (3existing pathsnewly
modified). Initialheader dependency rebuild1079.76s0; final10targets631.84s0/zeroMSVCdiag,
8suites743/1769536+18inspector/2focusedmodel/11native/48SDK pass. Bothstrictobjects/
old3policies exactA576; fresh same-source unaudited10refusals/scratchremoved. Twofresh
independent final copy/lifetime and native-admission source reviews ACCEPT, allocation-
failure/cold-resource/warmed-cache injection not executed; those are source-derived.
Exact installed strictchecker and owned normalGUI SystemPATHonly checks pass0,7.36s
load(not latency benchmark), no forcedstop, ownedinput/payload exact. Closure updates
only4docs+README/patch/receipts; fifthQuickstart alreadyfinal.1975code/eighttests/two
products/strictobjects frozen,shortcut unchanged; no newworktrees/backups/releasecopies.
VALIDATION.md. Whole plan still open.

## Historical A5.76 catalogue ancestor reuse without cached authority

Only3small production UI edits: SourceMaterialBrowser::advanceFolders ends a pending
chain on duplicate folder; SourcePropCatalogueTask ends that entry's chain on duplicate
after existing stop+row-limit checks; MaterialBrowserView moves its unused local vector
into by-value filtering. No manager-owned storage/material ownership moves, retained
cache, new callback/worker API/settings/layout or filtering/natural-order change.

Closure argument is control-flow specific: pending material ancestry takes precedence
before another material is consumed. Each parent strictly shortens; a duplicate comes
from an earlier fully completed chain. Yielding retains that pending chain and resumes
it first. Restart/cancel/revision mismatch discard the complete FolderScan, so partial
chains are never borrowed across generations. All material counts/enabled filtering/
128-work budget/tree ordering/one atomic publication/selection restore/readiness/
pressed intent guards remain. Worker earlier entries likewise complete their chains;
all entries remain owned/in order. Stop/limit/final stop, exception containment/join/
release-acquire/once-only consumption/cancel-before-consumption semantics unchanged.

Two additive tests use independent full filesystem-parent traversal, never the new
shortcut. Full tree membership/unique rows/immediate parents/labels/enabled count/
disabled exclusion/case/prefix/root/direct-parent/shared-depth data/selection restore/
heartbeat/one publication/stale press/nativebytes/history checks. Every prepared prop
path/name/QString and index order checked for forward/reversed/rotated input. Material
sibling ordering follows unchanged ordered-set construction, not a direct new order
assertion. Existing cancel/reload/revision/owner and SinglePass32768 reveal controls
plus actual materialGL ALL/legacyANY ordered-layout parity remain and pass.

TESTS FIRST compiled against exactA575 production. First fixture omitted manager.clear
(setMaterialCollections appends), yielding32797 vs32794; TESTONLY fix keeps expected
exact count. Later all assertions passed then teardown aborted. A material-lifetime
hypothesis was not established; moving collection intent into original owned VMF did
not resolve it. OwnedLLDB abort trace exposed QtQSettings lock-removal warning on long
test-name-derived Unicode path; shortening only the new case name resolves it. This
is fixture cleanup, not a production lifetime repair. All failures/diagnostics retained;
no numerical/native admission guard weakened. Existing clangd TB_SOURCE_PROFILE_DIR
macro diagnostic is build-command indexing mismatch; actual current MSVC builds pass.

Baseline3/candidate3 WindowsQt controls each2/295264 pass, identical test source bytes.
32794entries/24folders shared depth16: material hidden-widget folder index/publication
median112.755->27.6597ms (candidate19.4334..70.7554); prop whole owned query/copy/path
preparation/folders median79.515->38.9551ms, pooled9samples across3orders per binary.
Serial same-machine, differing random case order, not interleaved A/B or statistical
universal claim. No painted latency/FPS/startup/allphase or separately timed vector gain.

Five code/test paths only/all2648others exact before5docs, then10changed/all2643others
exact. No new paths/old test bodies removed. Source1975/eighttests/twoproducts frozen;
Scene/native authorizers/serializer/Ground/math/geometry/CMake/headers/FS untouched.
Two independent frozen-source reviews ACCEPT. Full10targets97.11s0/zeroMSVCdiag,
8suites740/1767182+18inspector/11nativecontrols/48stockSDK pass. Both strict objects/
old3targetcompilepolicies exactA575; fresh same-source unaudited10refusals/scratchremoved.
Guarded normal update/strictchecker0/SystemPATHonly and ownedGUI25404acted/load7.468s/
exit0/no force pass. Exactownedinput/payload/plainshortcut, no portable config left.
Aftercontrols only4docbytes/README/patch/receipts refresh; Quickstart already final;
1975code/eighttests/twoproducts/strictobjects frozen. Five exactnewfailedfixture leaves
and emptyparents removed afteralltests; no other test/source/normal/binary touched.
VALIDATION.md records closure. Broader responsiveness/wholeplan remain open; no
physics/portableFP/OSphysicalinput/FPS claim.

## Historical A5.75 explicit known-loaded convex Ground profile

Only production mesh dispatch changes. After old successful solvers, independently
require real registered original document-side entry + known original displacement
surface + registeredTranslatedOriginalDisplacementGroundBinding + unchanged complete
Ground metadata. Combine with existing oriented authority, never broad legacyAuthority
or a NativeBinding substituted for a document entry. Same fresh validateContents,
bounded actual double native samples/canonical indices and unchanged strict kernel.

This explicitly admits known original LOADED horizontal convex quads with current
relative identity-linear/typed-scale parity/full native hull/row/opaque/reference
provenance, including already-yawed saved references and nonrectangular originals.
It does not infer historical rectangle/unit scale or expand old world-Z observers,
private-created/Draw/copy/CSG/clip permissions, native editing/save, IDs or state.
Inherited hull correspondence tolerance is retained, not universal exact-real hull
identity. Actual native coverage/exact delivered B/uncertainty refusal remain final.
Current double native mesh is authoritative, not GPU float/serialize-reconstruct or
engine collision identity. Strict Math/Geometry objects and three old target compile
policies remain byte-exact A574; fresh unaudited same-source10refusals/scratch removal.

Added model tests exercise fresh native save/reopen, genuine trapezoid/old-worldZ
observer false/legacy failure/new conjunction true, powers2/3/4+bothUVlocks. Every
native base/position is asserted against dyadic base formulas, plateau64.125 implies
literal origin72.125; oblique native hit differs from base-plane intersection.
Interior dyadic80.125 peak yields88.125, far higher y>=48 peak excluded independently.
Negative whole-quad footprint, relative edits, stale alpha/off-ray mesh and copied
proof remain explicit. Actual native current3D browser controls cover already-yawed
and trapezoid reopened terrain, ready model/defaultOFF/atomic absolute Place and
stale body/yaw/context/transaction/camera actions; not physical OS-input evidence.

Parent initial scope wrongly specified VMF101; unchanged native editing recognizes
100. Twelve positive setup failures plus one authority failure retained; TESTONLY
fixtures corrected100 and explicit101negative added. Initial and corrected-tag runs
also aborted on malformed alpha-row5: MapFixture::load contracts successful loading.
Isolated positive1/164220 passed; verbose negative localized loader refusal. Test now
asserts public Map::loadMap Result error/input exact for row5, not live Ground reach;
cache/offset-normal cases6/7 must still load and exercise Ground refusal. No loader or
native guard changed. Initial UI command wrongtag/no-tests exit2 retained; correct
opt-in tag+flag passes. Local UI namespace-shadow warning fixed TESTONLY; no suppression.

Both final independent geometry/oracle and native-authority/browser reviews ACCEPT
exact3SHA source epoch. Corrected focus2/164377, nativeUI1/2147; final10targets73.44s0/
zeroMSVCdiagnostics,8suites738/1764529+18inspector/10native/48SDK pass. Source1975/
eighttests/twoproducts/strictobjects frozen. Guarded normal install/strictchecker0/
SystemPATHonly and ownednormalGUI11124 acted/load9.047s/exit0/no force pass; owned
input/payload/shortcut unchanged. Parent private installer first preflight guessed
verification JSON field names and failed before any normal mutation; actual schema
read/corrected, all unchanged required guards pass. No production/source/binary repair.
Only4docbytes/README/patch/receipts change after installed controls; Quickstart was
already final before them. Metadata guard initially expected5changed docs and stopped;
actual9metadata-only files/products exact, partialmanifest pinned before guarded
metadata-only resume. No install/runtime/source-code rerun. VALIDATION.md records
closure. Whole plan open; no physics/portableFP/GPU/OSphysicalinput/FPS/latency claim.

## Historical A5.74 private exact product/quotient certificates

Only Mathcpp production changes: normalDyadic reads raw binary64 and rejects zero/
subnormal/nonfinite triples, strips trailing significand powers2, exponent int(E)-1075
+ctz. Unique signed odd-M*2^e representation proves exactProduct(x,y,z) by sign/e sum
and Mz%My==0 && Mz/My==Mx. No106bit product, FP recomputation, reciprocal/FMA/longdouble.
Scalar multiply uses(a,b,value), divide(value,b,a). Nonzero underflow never certifies;
true exact minnormal/maxfinite may remain singletons, inexact results rounded there
still refuse old bad neighbors. Same input/endpoint/all4corner/pre+postFP gates and
unaudited stubs; no production control writes/newCMake/globalFP/PCH/LTO assumptions.

Actual new AMD64COFF inspected: guardednormal exponent decode/hiddenbit, runtimeISA
TZCNT/BSF both nonzero, signed int exponent sums, allengagement/sign/exp guards before
singleuint64DIV withzeroRDX/remainder+quotient equality. Helper has no FP arithmetic;
normal MULSD/DIVSD correct args and old widen fallback. evaluate/TwoSum beforeafter
CSR+fegetround, independent six ADD/SUB/SUB/SUB/SUB/ADD. Geometryobject rawexact and
old3target CL policies exactA573. Same-source unauditedmacro omission10refusals passes,
scratchremoved; not othercompiler/platform execution or universal FP formal proof.

Independent Fraction synthetic candidate design24016attempts,64signed scalar literals,
compiled2046normalexponent/3mantissa/2sign sweep; Math1/74294 andGeometry6/1502 pass.
New exact candidate/edge/boxcornerbarycentric+area oracle17rows verifies originalp3
M3461/40, nearbycontrol, dyadic max80.125, thinnegative determinant2^-42/flatmax64.125,
and retained genuine1/5 correlation refusal. SameB/hit/native model, no inverse/
syntheticmesh/targetEPS/snapping/legacyfallback. Actual current native double mesh
support, NOT GPUfloat/serialize-reconstruct/engine collision identity.

InitialGeometry6obsolete negatives retained; TESTONLYrepairs independent. Initial
fullModel435/434pass1fail/2oldnativep3negatives retained; freshintegrationP1BLOCK.
Explicit4th existingTESTpath amendment proves ORIGINALray226+/-4[222230]x[190192]
withindependentliteralZbounds, nearby225.5+/-3.5[222229] asEXTRAcontrol. Firstamended
buildC4702oldreturnafterfatalFAIL removed ONEtestonlyunreachableline, no suppression.
Fresh followupaccepts4path epoch/Math+2testSHAunchanged/all2649other bytes exact.
Final10target138.47s0/zeroMSVCdiag,8suites735/1600147+18inspector/9native/48SDK pass.
Native asset screenshot firststopped78assertions1fail becauseparent-ownedframefolder
absent; actualimage/non-null/color77checks passed. Initial5logs/results archived,
createONLYownedfolder/resume5..9 SAMEbinary, no source/test weakening. Final native
UI137/15139, oriented1/323412; separatecontrolsNOTextrauniquecases. Inputs exact/
scratchremoved. Normalstrictchecker0/SystemPATHonly and ownedGUIacted/load7.531s/
exit0/noforce pass, inputs/payload/shortcut exact. Metadata-only5docs/patch/receipts
closure preserves source1975/eighttests/products/strictobjects frozen.
WholeplanOPEN, no native save/profile/GPU/physics/portableFP/OSinput/FPS/latency claim.

## Historical A5.73 native world-Z Ground observer/caller integration

Two additive const Scene observations admit loaded-original and registered private
original/Create or real Draw/Create terrain ONLY for immutable original axis-up
rectangles, finite stored nonidentity proper-worldZ structure, exact typed-scale
parity, passed live node/address/parent/native binding, full native rows/cache/opaque/
reference proof and unchanged old whole-hull correspondence. Private origins must
be nonnull/registered; native binding is NEVER a document entry. Loaded fallback
still needs real side+known original+unchanged completeGroundMetadata. No authorizer,
registration/state/IDs/budget/history/factory/serializer or native edit/save widening.
All82 old Scene method groups and old Map pure solvers/clipper/metadata/flat/Place
bodies remain raw exact. Production browser/view/FS/manager and all math/kernel/
CMake unchanged. Map mesh dispatch prefers old successful behavior; new authority
then fresh validateContents and bounded ACTUAL native sample copies feed strict
geometry. Actual native-hit XY/current local bounds/exact delivered target B, no
inverse/synthetic mesh/baseplane projection/target EPS/globalmax/legacy fallback.
Full copied support still catches stale alpha/off-ray changes with unchanged pose.

Originally-axis reference is part of this first profile; loading an already-rotated
baseline is not admitted yet. Typed native proper-rigid tolerance is not exact-real
rigidity. Public APIs prevent storing nonaffine/nonfinite frames; upstream refusal
and explicit unexercised defensive-branch residual retained, not fake observer tests.
Exact-B/uncertain clipping can refuse particular body yaw/hit/corner combinations.
No numerical guards weakened. Certified native contact excess <=2^-20 in admitted
new path, conditional on unchanged recorded MSVC FP assumptions, not engine physics.

Initial worker30minute timeout/recovery retained; operator approved retry, saved
session completed under60minute budget. Two initial SOURCE reviews BLOCK test
oracles (version fixture/knownpower3 coincidence/sibling/AABB). Parent TEST-ONLY
repairs plus explicit seventh existing inspector test amendment; production3SHA
unchanged. Two fresh follow-ups close all findings. Actual newModel5/1025426,
actualWindows current3D nativeBrowser1/323412, oldInspector1/3614 pass. Final10target/
zeroMSVCdiag/735cases1526247assertions+18inspector/9native/48SDK pass; strict objects
and old3target compile policies exactA572. All first failures retained, no blind retry.
Normal guarded install/strictchecker0/SystemPATHonly and ownedGUIacted/load8.359s/
exit0/noforce pass, inputs/payload/shortcut exact. Metadata-only docs/patch/receipts
closure keeps1975code/eighttest/twoproduct/strictobjects frozen; VALIDATION.md.
No performance/physics/portable FP/physical-input/all-phase/whole-plan claim.

## Historical A5.72 validated private geometry; integration still unimplemented

New SourcePropGroundGeometry.h/.cpp and test use the existing strict/non-LTO/PCH/
unity-excluded math object. No old C++/header changed, no app caller/native authority.
Recorded WindowsMSVCx64 admission only, readonly executing-thread pre/post controls;
no asynchronous FP-control mutation during query is an explicit assumption. Unsupported
platform/environment/range/uncertain predicate/excess budget returns refusal.

Coverage uses actual singleton native coordinates, complete canonical grid indices,
simple actual perimeter, all projected triangle signs and every inward halfplane.
Exact translated footprint B, not an outward shell. Separate bounded two48-entry
interval clip buffers retain true point/line contacts; no EPS, inverse/synthetic
mesh, skipped uncertain triangle or global-height fallback. Checked TwoSum ceiling
origin, exact bottom and width+origin-rounding gap prove <=2^-20 native-world-unit
contact excess on the SAME B, conditional on the arithmetic foundation. No physics
or ideal rotated-grid claim. Parent actual new COFF delegates arithmetic to unchanged
Math.obj; old3target compile policies and math compile item exact.

Parent repaired ONLY new test expectations/fixtures/RAII after initial BLOCK reviews:
original power3 (230,190) interval membership coincidence still refuses; narrower
xmax229 exact target retains global3461/40 maximum. Independent8Fraction SH fixture
rows +analyticglobal edge proof +bit/integer returned-certificate checker, independent
negative-predicate witnesses, actual native37.25/-23.5deg plateau inputs. New6/1460,
foundation444, full729/500699+18inspector/8native/48SDK pass; forced sameCPP unaudited
8checks/scratchremoved. Two fresh source follow-ups accept exact repaired epoch.
Normal installation remains A5.71 untouched; metadata-only source closure. No new
Scene observations/MapProps/browser/currentview/authoring/save permission; rotations
still unsupported. All initial failures/private harness errors retained externally.

## Historical A5.71 strict private arithmetic foundation only

SourcePropGroundMath.h/.cpp and its test are new private files. TbSourcePropGroundMath
is a one-source OBJECT target: C++20, no shared PCH/unity/IPO, local /fp:strict /GL-;
only exact WindowsMSVC19.50.35725.0 x64 receives the audited macro. Code independently
checks compiler/IEEE identity. All other builds retain refusal stubs. Header has
plain data/declarations, no inline numeric implementation. Existing model/test
ClCompile policies compare byte-exact with captured generated baseline; global
compiler/LTO/PCH and all old C++/headers are unchanged.

Every numerical export checks thread MXCSR control bits and fegetround before FP
work and on return. Require nearest, traps masked, FTZ/DAZ clear; ignore sticky status
bits, which operations can naturally change. Production never sets controls. No
asynchronous change-and-restore during a call is part of the explicit contract.
Bit category/neighbor logic handles signed zero and rejects nonfinite/subnormal
interval endpoints. Four product/quotient corners must all succeed before extrema;
denominators through zero refuse. Equal nonsingleton intervals are not correlated.
Checked six-operation TwoSum rejects unproved intermediate ranges; 1+2^-54 retains
residual2^-54. Bit-neighbor oracle can expose a subnormal, but intervals cannot use it.
No rounded round-trip exactness, clamps, EPS, CRT nextafter or vm arithmetic seam.

Parent actual primitive case1/444 passes; independent integer-rational audit confirms
all30 floor/ceil/outer fixtures and11 exact TwoSum decompositions. Six TEST-ONLY
MXCSR alterations restore before Catch reporting; traps never unmasked. Actual object
has separate addsd/subsd/subsd/subsd/subsd/addsd, mulsd/divsd, guarded entry/exit;
no FMA/reciprocal/control-write/x87 arithmetic found. Recorded fegetround API-set
import maps to inspected system UCRT read-only stmxcsr/integer mask/return seam.
Forced unaudited macro-absent compile of the SAME CPP passes10refusals on currentMSVC;
owned scratch removed. Other toolchains NOT executed or certified. Two independent
source reviews find no issues, conditional on parent gates, not oriented integration.

Full10top-level targets+mathobject/zero final MSVC diagnostics;8suites723/499239+
18inspector,8native controls and48stock CSS20/Momentum25 pipelines pass;1972code,
eight tests/two products+mathobject frozen. Inventory2647->2650 with only3new code
paths and2CMake changes before metadata docs; no old solver/Scene/SourceDispl/MapProps/
serializer/browser/FS/manager/native guard edits. No new state/ID/material retention.
No production caller: Ground rotations remain refused and all prior behavior stays.

Design decisions for later kernel: immutable original AXIS-native horizontal base,
proved stored in-plane frame/exact typed scale, exact-translated XY target(optionB)
else refusal, certified actual contact excess at most2^-20 Source units. No outward
containment EPS. Coverage and clipping code/native admission/caller are NOTimplemented.
No isolated primitive evidence establishes geometry, new save permission, physics,
latency, all-phase nonblocking or whole-plan acceptance. Installed status: VALIDATION.md.

## A5.70 invocation-local material query terms; no prop layout change

MaterialBrowserView.cpp extracts materialMatchesFilterTerms privately, with the old
matching body exact except removed split declaration. kdl::str_split returns owned
vector<string>, preserving escapes. Public wrapper signature stays unchanged;
filterMaterials prepares terms once and captures them only synchronously. Source
ALL splits space/tab/CR/LF; legacy ANY space ONLY. Folder/slash/case/empty/noop logic,
usage/natural sorting/GLlayout/selection/action guards and header are unchanged.

Initial constructor-only prop Batched128 candidate failed real native middle-row
reveal: row16384 selected/path correct, scroll0/32757, recttop491520, viewport354,
10s wait fails twice. TESTONLY SinglePass override on same32768 complete catalogue
passes1/66; parent rejects proposal, removes both production insertions AND all test
layout overrides/variant/temporary diagnostic flag. Entire SourcePropBrowser.cpp
is byte-identical A5.69. Final native control exercises current SinglePass directly,
no retries/extended timeout. Public geometry clock is not internal layout completion.

Three existing source files change (one production, two tests) versus2647 inventory;
2644 byte-identical. Actual native GL515 materials compares complete ordered layout
against independent token/name oracles; stale Apply/Use cannot mutate document or
current material. Native complete32768 metadata-path catalogue checks no prefixes,
first/middle/last reveal, independent folder/name intersection, resize/cancel/hide/
reopen/old-index/stale-four-actions/bytes/history. Metadata does not gain ready-model
permission; prior ready model and all Ground/current-view gates remain unchanged.

Source request steering interrupted initial review workflow; recovered replacement
review completed with native blocker, not acceptance. Exact diff captured and failure
reported, no CLI fallback. Fresh post-rejection independent review accepts current
source. Parent Catch2&& parentheses compile failure and diagnostic wrapper int/API
error retained, corrected before ALL final gates. Exact artifacts: VALIDATION.md.

10targets/zero final MSVC diagnostics;8suites722/498795 +18inspector;8native controls
including catalogue1/64/material1/6857/UI136/15019 and all prior Ground/Create/yaw/
Smooth/context controls;48stock CSS20/Momentum25 pipelines pass. All1969 code/eight
tests/two products frozen. No new files/worktrees/staging/commit/SDK-runtime writes.
Only supported cost claim: up toN query splits ->1 per filterMaterials invocation.
Full scans/sorts/font measurement/root-resource publication/GLlayout/reset cleanup/
joins/OS latency remain unbounded or unmeasured; no all-phase nonblocking/FPS claim.
Exact normal installed control status: VALIDATION.md. No new authoring permissions.

## A5.69 two additive known-surface Ground observers

knownDrawnFlatGroundBinding requires explicit generated+retained actual Draw origin,
passed live full member/native sides/owner/IDs/default-layer/reference proof via
existing displacementCreationBase, no mesh on ANY face, and exact identity whole
captured-hull correspondence. Its separate flat caller branch freshly validates
native contents before the unchanged flat solver. Binding is never a document entry.

registeredTranslatedOriginalDisplacementGroundBinding resolves a real registered
original face and immutable original face by native binding, excludes clip/private
origins and multiple meshes, and explicitly composes hasKnownOriginalDisplacement-
Surface (whole-solid row/cache/opaque/reference proof). Existing baseTransformFrom
already handles loaded meshes; use its returned frame, finite positive EXACT typed
scale parity and EXACT relative3x3 identity, then existing full-hull/native-plane
correspondence. Null origins/matching positions/no-op preservation are insufficient.
The real-entry caller still requires original metadata and known-original ownership.
No start/bounds-derived transform, reparsed scene, fake row/entry or new public API.

One77-line insertion preserves ALL old Scene bytes. SourceDisplacement.h/.cpp,
MapProps prefix through solvers/clipper/metadata, original-flat fallback, place and
production view/window are byte-identical. No retained state/assets/IDs/budget or
history changes. Eight of2647 baseline paths change; all1969 code hashes frozen.
Transient world/native checks remain potentially costly; latency is not measured.

Public tests cover fresh Draw before Create/exact Draw history/materialUV/all6normals,
all-face no-mesh/sibling-hull/foreign/alias/ref/hiddenlock/footprint boundaries, and
successful Draw with4097-char material beyond retention cap: nearest obstruction
refuses, exact Undo restores known support, query bytes/history unchanged. Loaded
powers2..4/both UV locks/plain+cache layouts retain native paint/alpha/materialUV,
integer/binary-fractional repeated moves, original-row lineage, independent native
peaks, fixed-ray/same192distance/same72placement full-mesh freshness and exact history.
Native actual Draw flat64.0005 ->absolute72.0005; truly loaded fixture with mesh
BEFORE any Create: painted80.1255 +translation7.125 ->87.2505 ->absolute95.2505.
Actual view/browser/ready model/nonzero FGD default/defaultOFF/atomic Place tested.

Two initial source reviews block three test defects: foreign comment did not change
row lineage; old zero-mesh Draw and Create-Undo oracles still refused valid flats.
Parent reproduces all, repairs ONLY tests, adds explicit equal-geometry+editsFrom
refusal and cap regression; both bounded follow-ups accept, production unchanged.
Parent cap test initially used wrong material API/Undo pointer comparison; failed
compile retained, corrected before final gates. Exact failures: VALIDATION.md.

10targets/zero final MSVC diagnostics, eight suites720/498714 +18inspector;
nativeWindowsUI134/14938/Create1/3878/Ground1/15980 and prior controls;48stock SDK
pipelines pass with exact inputs/removed scratch. Single MSBuild/CL_MPCount/tests.
No new worktrees, staging/commit/push, SDK/runtime/engine/Hammer writes/launch.
Exact installed status: VALIDATION.md. Loaded singlemesh translation, exact Draw
flat only; decimal/oriented/topology/rotation/scale/mask/physics limitations remain.

## A5.68 explicit current translated-created Ground proof

registeredTranslatedCreatedDisplacementGroundBinding composes editable/version,
actual live displacementCreationBase full native member/sides/owner/reference and
explicit validateCreatedDisplacement canonical/frame/typed-scale/whole-hull proof.
Resolve the same retained side/member/node/private-origin record, derive relative
baseTransformFrom(registered baseline), require exact3x3 identity without epsilon.
Original owners retain hasKnownOriginalDisplacementSurface whole-solid/cache/opaque
admission. Return actual native binding. No new registry/hull/material/ID/budget/
history state. Strict A5.67 Draw observer and every prior Scene body stay unchanged.

Mesh Ground queries current proof first for original/Create and Draw/Create, retains
strict original-entry/base/metadata fallback and freshvalidateContents. Flat remains
original-only. Complete copied mesh/frame proof +native binding, nearest actualhit,
view/browser revalidation/defaultOFF/ExactAbsolute/legacy/external controls unchanged.
The complete metadata/flat/heightfield solver/clipper region is byte-identical; no
fake numerical tolerance, oriented/domain reconstruction or inverse-frame workaround.
General rotations explicitly refuse even exact quarter-turn matrices. Typed scale
including nearunit still refuses via existing source-authoritative check.

Public tests cover both origins/all3powers/both UV locks/materialUV/paint/repeated
integer+binary-fractional translations, independent actualnative maximum before
Ground, full proof change after off-footprint paint/alpha, exact ordinary history,
source bytes/budget/idempotence. Fixed-ray flat plateau all nativeZ64 before/after
XY-only move1,-1 preserves distance192/hit/position32,32,72 but changes captured mesh
and support; exact Undo/redo restores both proofs/bytes. Native viewport uses public
translation16,-8,7.125; vertexZ80.1255->87.2505 checked BEFORE Ground, ready model
bottom-8 gives independently expected95.2505 and one atomic Place history. Existing
rotation/nativeSave/SDK/248retained budget and loaded-negative controls remain.

Authority source review accepts; geometry reviewer caught retained old original/
Create moved-refusal assertion(P1) and fixed-ray freshness coverage gap(P2). Parent
changes ONLY two test files: assert positive original origin32,32,96.125 +retained
Undo/hiddenlock and add independent plateau test. Follow-up source review accepts;
production unchanged. Initial UI6/4488onefail, corrected Model28/28164 andUI6/4489;
all frozen gates rerun. One test-only wrong ray helper spelling was caught by LSP
before compilation and corrected to explicit origin+direction*distance. Full logs
and initial blocked review retained under rigid-ground-workflow/FAILED-ATTEMPTS.md.

Final10targets/zero MSVC diagnostics,1969-code/eight tests/two products frozen,
8suites714/494829,18inspector, nativeWindows134/14901 +Create1/3842 Ground1/7322 and
prior controls;48stock pipelines unchanged inputs/scratch removed. MSBuild1/
CL_MPCount1/sequential tests. No new worktree/SDK/runtime/engine/Hammer write. Strict
axis-aligned exact solver may refuse some decimals. Current rotations/generallattice/
moved loaded/nonCreated/physics/whole-editor latency/ASan/whole-plan acceptance stay
open. Exact installed status and metadata-only closure: VALIDATION.md.

## A5.67 narrow registered Draw-created Ground adapter

registeredDrawnDisplacementGroundBinding is const: editable scene/version, actual
live passed member/full native side/owner/reference proof via displacementCreationBase,
exact retained Draw hull via identity createdDisplacementBaseFollows, then explicit
validateCreatedDisplacement for registered origin/frame/exact typed scale/single
mesh/canonical createdText. It returns face.lineNumber, not an entry ID. No new
registry, baseline/material retention, ID reservation, mesh budget or history command.
Unchanged/native/private validators and factory/serializer remain unchanged.

Ground handles mesh before original-entry refusal. Original support retains actual
optional document entry and all previous base/known-native/complete-metadata gates.
Draw-created support requires the new private-origin observer; generated bindings
NEVER index source metadata. Both still fresh validateContents then the unchanged
rectangular-XY/power2..4/full-footprint/every-triangle solver. Flat remains original-
only. SourcePropGroundSupport::nativeSideBinding replaces misleading VmfEntryId side;
full copied SourceDisplacement equality/view/browser routing/ExactAbsolute remain.

New public tests cover exact Draw/Create/Z-paint and undo/redo, all6 target normals,
material/ValveUV, off-footprint distance/alpha freshness, hostile full-sibling hull/
IDs/aliases/foreign/multiple/missing mesh/nonlive/hidden/locked/reference/copy/CSG,
repeat-query retained-budget idempotence and rigid/typed-scale refusals. Actual
inspector/controller and native viewport/browser compose all3powers/bothUVlocks.
Native placed origin88.1255 is independent of Groundhelper output; one Place undo/
redo preserves terrain bytes. GameInfo outlives Map; inspection selection transactions
close before queries; no private Map test calls or parked input selection.

One new adversary first required mesh-aware near-unit Brush.transform to succeed,
but production already refused it. Parent follows existing Scene hostile-fixture
pattern: strip only temporary candidate's mesh, transform bare hull, reattach its
uniformlyScaled mesh with typed scale before BOTH refusal checks. No production
change/no pass-on-earlier-failure. Initial/follow-up independent source reviews
accept; failed log and correct authored setup retained in drawn-ground-workflow.

Final1969-code/eight-test/two-product frozen gate:10targets/zero MSVC diagnostics,
8suites710/488531,18inspector, nativeWindows134/14803 plus Create1/3746 Ground1/2514
and prior yaw/Smooth/context controls;48stock compiler pipelines with immutable
inputs/removed scratch. No Source SDK geometry/physics scope change. CL_MPCount1,
MSBuild1/sequential tests remain. No additional worktree or binary backup; precise
installed status: VALIDATION.md. Full-current-rigid Ground, general lattices/slopes/
holes/masks/power5/6/physics/performance and independent whole-plan acceptance remain.

## A5.66 Draw provenance / explicit Ground surface authority

Only the actual createBrush friend can call private VmfScene::registerDrawnBrush.
A pre-Add transient geometry copy detects synchronous substitution; after Add
assigns bindings, capture retains the exact live member/native-solid/full-side map
and immutable hull. Direct default-layer owner, no prototype/attribute provenance,
unique IDs, references and full base correspondence are freshly checked. New
displacementCreationTargetBinding returns a binding, not a document entry;
registeredBrushFaceEntry keeps original-entry-only semantics. Inspector press/click
still revalidates real down state, power/member/side/map and transaction generation.
Fresh-side emission carries complete private createdText only after scene proof;
foreign/unregistered meshes refuse instead of disappearing from output.

Draw retention is independent of mesh reservations:1024 brushes,128 faces/brush,
8192 aggregate faces and4096 material-name bytes/face. A missed cap does not fail
ordinary Draw, only its optional Create authority. Parked Draw/created records
retain identity for exact ordinary undo/redo. Created records share detached Draw
hulls or alias immutable pre-binding original geometry. Clear all copied material
AssetReferences before publishing a const retained hull; material names/UV/native
geometry remain exact. Queries never retain another hull or assign/reserve IDs.

Ground's hasUnchangedOriginalBrushBase is observation, NOT editing permission.
No-op validateContents preserves unchanged raw content and intentionally returns
before mutation admission: it cannot prove known Ground metadata. A separate
hasKnownOriginalDisplacementSurface reuses ownership/editsFrom/private-created
proof, whole-solid opaque checks and reference/cache admission without altering
unchangedNativeBrush or authorizing edits. All three gates remain in the caller.
Canonical zero triangle tags/absent-or-canonical allowed verts, complete tables,
rectangular regular XY, exact alternating indices and finite native Z bound scope.
Full copied SourceDisplacement equality rejects any intervening mesh-table edit.

The pure solver clips every XYZ triangle against the whole centered, already-yaw-
enclosed XY footprint, maximizing clipped vertices with roundoff envelopes. Reject
rounded t==0/1 unless its clipping boundary equals the corresponding endpoint;
MSVC long double may equal double and tiny positive native heights cannot vanish.
No outward domain epsilon, grid snap or FGD-default-origin addition is allowed.
Generated Drawn Ground, general slope/fold/offset XY, unknown holes, power5/6 and
physics remain outside scope. SourcePropBrowser wording changes, not view routing.

Repaired source reviews accept; final10 targets/zero MSVC diagnostics,8 suites
707/480321,18 CTest, native Windows134/13059 plus explicit controls and48 actual
stock Fast SDK pipelines pass exact1969-file code/eight-test/two-product hashes.
No sanitizer/physical-input/Hammer/gameplay claim. All failed builds/test oracles
and initial findings remain in native-terrain-workflow/FAILED-ATTEMPTS.md. New test
selection commands are undoable: explicitly undo inspection transactions before
geometry, never select parked CSG inputs or use undo-until-success. Synthetic bound
materials check6 usages, not12, and clear/replace/teardown through public cache APIs.
CL_MPCount1/MSBuild1 and sequential suites keep the16GB host bounded. Installed
status/remaining gates: VALIDATION.md. No parser/native/compiler guard was relaxed.

## A5.65 created-frame proof / mounted material discovery

Created-displacement admission alone gains a separate native-base proof; global
unchangedNativeBrush equality is unchanged. Match unique original native side IDs,
not transient face order (rotated hull rebuilding sorts faces). Exact identity
points/boundaries/vertices or proper affine orthonormal frame + all original plane
points/full one-to-one hull correspondence are required. Exact stored-plane-change
parity with nonidentity frame rejects sub-tolerance mesh-only motion; tolerances
verify shared arithmetic only. Retained typed base scale must remain exact.
Private origin/owner/side registration, budgets, opaque/reference/surface-property
checks and surgical original material/Valve UV/plane emission remain. No generated
or geometry-modified Create, nonrigid scale, copy/CSG or re-power admission.

Source-only post-load discovery factors prepared paths from the existing loader;
legacy behavior remains. SourceMaterialCatalogueTask borrows const filesystem plus
copied config, never Map/widgets/materials/logger. Cancellation beats ready success;
one complete result is consumed once. GUI root reload uses ordinary lifetime will/
did joins before querying. GUI material/resource preparation precedes publication,
which consumes prepared collections without a second scan. A Map-owned validity/
epoch is revoked at accepted intent (even before a timer), invalid preparation,
reload/replacement; only successful current complete production certifies it.
Queued nested-barrier successors resume once; hidden cancelled borrowers still
poll/drain. A fresh pre-swap epoch check retains and rebinds the old manager if a
different nonthrowing nodes-will observer refreshes roots. No generic fallback.

All initial/repair source reviews and parent runtime failures remain in private
terrain-material-workflow evidence. Fixture GameInfo must outlive Map's borrowed
reference; TestEnvironment paths include case names and createFile does not make
parents. Resource pools may retain old lazy filesystem loaders: actual owned mount
retirement at document-will verifies join-before-destruction, not an immediate
filesystem-destruction assumption. No production guard was relaxed for fixtures.
Integration touches genuinely changed copied files (old worker header timestamps
can under-invalidate MSVC objects), never identical headers. MSBuild parallel1 AND
CL_MPCount1 cap this16GB host; full tests/CTest run sequentially. Final clean10-target
build,8 suites698/476794,18 CTest, native controls and24 stock Fast SDK pipelines
pass exact frozen hashes. Root reload/GUI work/blocked OS and universal allocation/
throwing-observer guarantees remain outside scope. Installed status: VALIDATION.md.

## A5.64 private created origins / strict view-bound Ground placement

SourceDisplacement's private factory creates canonical powers2..4 using the same
reader/corner ordering as loaded data. Its private immutable document/baseline
never exports local row IDs: only a complete dispinfo string reaches VmfScene.
Scene registration creates the mesh, binds its private origin to original live
member/side/base and reserves retained-history vertex budget. Normal absent-to-
present refusal is excepted only for that registered state. Failed first pre-swap
admission is refunded only with fresh proof of no mutation; parked history is not
refunded and after-mutation notifier failures retain existing propagation. No
universal OOM/observer exception guarantee. Validation/save/redo never re-charge.

Create is an explicit one-face Map_Brushes action on unchanged admitted original
world geometry, not generic setter authority. A noncollatable native swap keeps
Create/paint separate exact undo states. UI intent captures actual down state,
document/member/side/power/transaction generation; public queued pressed/clicked
signals alone cannot acquire new authority. CommandProcessor's new generation
getter only exposes existing state. VmfScene's original-face entry accessor is
const observation, not permission or physical-line matching. Save/reopen converts
a created mesh into ordinary loaded provenance; base/material/UV/copy/CSG remains
refused before that boundary. Unknown/reference problems are not relaxed.

Ground adds an optional callback without changing old position callers. MapView3D
records viewport-local input and freshly computes its camera ray; MapWindow also
checks live view and document generation. Model query requires original admitted
upward horizontal brush support, positive original local XY before yaw, centered
rotated AABB, complete convex footprint and whole world envelope. Copied identity/
geometry values are re-queried immediately before native place. Ground-only exact
absolute origin is an ordinary round-trip native property inside the existing
model/appearance/yaw transaction; legacy translated/corrected origin is unchanged.
Empty transaction cycles and queued disabled signals revoke new Ground intent.

Final10 targets/no MSVC diagnostics,8 suites680/470616+18 CTest cases, full native
UI122/7859 and explicit Create/Ground/yaw/Smooth/context GL controls pass. Twelve
stock CSS20/Momentum25 pipelines verify flat/painted production-created powers2/3/4
and exact BSP displacement lump dimensions. An initial SDK crash came from the
owned room-export helper appending walls to trailing editor metadata; fixed by
immutable world-entry end, preservation/count regression and all final reruns.
Production native/parser/compiler admission was not weakened. Retained failures,
source reviews, hashes and installed receipts: VALIDATION.md. Whole plan remains open.

## A5.63 staged native Smooth / shared placement-yaw rotation

SourceDisplacement::smoothDistances reads pre-dab world positions, keeps boundary
samples pinned and projects each four-neighbor mean delta onto the original native
direction using its squared length. Strength0..1 and spherical linear falloff scale
the scalar distance change. A staged copy rebuilds once before commit; transformed
flat roundoff uses coordinate-scaled machine epsilon, not a world-unit edit cutoff.
Complete bound native distance rows are required; other native tables are untouched.
Fresh Map_Brushes admission precedes even no-op acceptance and guarded applyAndSwap.
The existing stroke captures Smooth strength once, ignores initial Shift only for
Smooth, and retains map/member/side/scope freshness, one undo and full cancel.

sourcePropPlacementRotation centralizes bounded finite normalized yaw and exact
0/90/-90/180 matrices for both model preview and placement bounds. Model geometry
must be valid before rotation; no degenerate-box admission or fallback. Normalized
zero/plus-or-minus360 retains legacy FGD envelope behavior. SourcePropBrowser copies
yaw/bounds before the viewport callback and revalidates afterward. Native angles
share the existing place/model/appearance transaction; absent yaw retains old API
behavior, explicit0 overrides the new FGD default. Camera orbit is independent;
Apply appearance and Replace remain nonrotating. External contexts cannot author.

Final ten-target build has no MSVC diagnostics. Eight suites667/459189 and18
inspector CTest cases pass, with native Windows UI117/7490. Public Smooth GL1/1347
separates changed samples157/37/2 (powers2/4/6, stride8) from835 nonbackground
samples, with exact native undo/cancel. Yaw GL1/70 changes200 sampled pixels;
independent game contexts pass1/117. Four normal stock SDK builds verify painted
power2/4 CSS20/Momentum25 rooms;2 power6 controls refuse before children. No engine,
SDK modification, user map input or general latency/fidelity claim. Final reviews
accept; exact hashes, failed attempts and installed status: VALIDATION.md.

## A5.62 isolated game previews / selected-game compiler controls

SourceAssetPicker defaults to the actual document GameInfo/GamePath and borrows
its existing managers. Preview game plus Enable browsing retain independent pack
states; one clearly labelled context is shown at a time. Other installed or
explicit gameinfo directories own separate GameFileSystem dependency closures,
material/model managers and canonical installation identities. Equal virtual
paths never merge unrelated content. PreviewStorage owns copied game information,
logger and filesystem separately from managers; lazy loaders retain storage,
not the context owning their resources. Resources register on the GUI thread;
complete cancellable catalogue preparation publishes only into a current context.
Browser owners join borrowers before resetting/releasing contexts. Other games
are PREVIEW ONLY: they do not mount into the document, change VMF/history/current
material, infer a map branch, load extra FGD classes, or configure compilers.

Material filters signal only actual changes, preserving initial/current selection
and pressed intent through no-op folder refreshes. Genuine game/filter/enable
changes revoke intent. Same-document filesystem remounts preserve only staged
prop values/part during the active FS barrier, never authority; external drafts
cannot transfer into the document. Existing epoch/map generation/complete-only
publication and all native admission remain fresh. Unsupported previews stay
explicit errors, not substitute assets or a new TF2 authoring/compiler claim.

SourceBuildDialog receives the selected document directory, not the preview game.
Matching stock tools are recommended; a complete saved/discovered CSS Tools++ trio
is an explicit alternative. Classic Tools++ is unavailable automatically for
Momentum/TF2/unknown branches. Manual paths/arguments/runtime/BSP contract are
initially collapsed under Advanced. Stock checkboxes manage VVIS -fast and VRAD
-fast/-final, preserving unknown token order; conflicting managed flags remain
visible until explicit normalization. Session family drafts prevent -cpu leaking
into stock. Selected-document profile scope is recorded independently from an
Advanced compiler-game override, including the global legacy-fallback boundary.
Only deliberate Build/Play saves settings; staging/native preflight/output gates
and the quoted-scalar/power2..4 compiler contract are unchanged.

Ten targets build without compiler diagnostics; eight suites661/453216 and18
inspector CTest cases pass. Native Windows UI117/7463 plus independent-context
GL1/110 pass with public64x64 textures and source models: identical virtual paths
render document red43 versus external255, each with >1024 red-dominant pixels.
The test runner now mirrors production shared GL2.1 compatibility contexts;
production shader assertions were never weakened. Six production SourceBuild
sealed-room controls (normal/fast/final for CSS/Momentum) pass BSP20/BSP25 with
exact stage flags, source unchanged, scratch removed, no runtime copy or launch.
Both independent final reviews accept. Timeout/recovery, build/fixture failures,
settings/filter findings, remount regression and GL setup/pixel-control iterations
remain in private evidence. Final receipts: VALIDATION.md. Whole plan/human gates
remain incomplete; installed status is recorded only after the normal install.

## A5.61 offsets / folder model / call-local ownership / archive controls

SourceDisplacement::canPaintOffsets requires complete original native rows, not
session initialization. paintOffsets stages a copy, adds a finite bounded world-axis
vector times linear spherical falloff over pre-dab positions and rebuilds once.
Only offsets are authored. Map_Brushes applies through existing applyAndSwap/native
admission; no VmfScene save or geometric guard is weakened. Tool snapshots XYZ,
mode/radius and initial Shift sign, retaining stroke identity, freshness, one undo
and cancel. Face inspector provides separate XYZ controls; default Distance stays.

SourcePropFolderList is a reused combo-owned QAbstractListModel over moved owned
QString values prepared by the catalogue worker. One reset replaces per-folder
addItem/conversion; row0 remains translated all-folders/empty UserRole. Models,
textures and filesystem work are not demanded by data().100k-folder public model
controls are structural; reset observers/layout/filtering/old-data disposal remain
GUI costs. Existing generation/join/cancel/remount/draft rules remain intact.

VmfScene::visgroupContext reuses only successfully computed entity-root ownership
sets by pointer within that one synchronous observation. Failures are never cached;
row and ancestor opaque checks keep separate policy. Side/live/source/layout/save
checks stay fresh. Two-child512-observation control11.6294->9.6107ms is a microcontrol,
not whole-frame/native-map FPS evidence; no persistent live-admission cache exists.

ImageFileSystem's protected synchronous traversal hook lets public VPK/WAD tests
request cancellation during cached collection before filtering. Hook must not
reenter/mutate the FS under its tree lock; nonstoppable legacy/empty-token queries
omit instrumentation only, never select different error/cancellation semantics.

Eight suites656/452688,18 inspector CTest cases, selected native cases20/3078 and
4 power2/4 offset-painted SDK room pipelines pass (CSS20/Momentum25);2 power6 controls
refuse before children. Initial parallel C1060 compiler-heap failure was fixed with
lower concurrency, not code/admission changes. Exact failed-control/handoff/history
and package receipts: VALIDATION.md. Whole plan and human gates stay incomplete.

## A5.60 joined catalogue queries / placement box opt-in

SourcePropCatalogueTask owns one joined jthread and plain path/folder preparation.
Its production query captures only the borrowed FileSystem pointer, not Map,
MapDocument or widgets. Release/acquire completion plus join transfers owned values
back to the GUI; request-stop before consumption defeats even completed success.
The GUI coalesces reloads and requires current epoch/map generation/no content-change
scope before publication. Cancelled/failed/partial lists are never edit authority.

Map forwards synchronous gameFileSystemWill/DidChange barriers around root/cache/WAD
replacement/reload, including nested game-path/mod changes. MapDocument notifies
before old Map replacement or destruction; the browser stops/joins before mount or
logger invalidation. Live MapDocument moves are deleted because observer callbacks
require a stable address (factories move unique_ptrs). LoggingHub serializes target
detach/forwarding; Console only caches on workers and updates widgets on its timer.
Direct filesystem borrowers still need their own correct lifetime/mutation policy.

Explicit-token FileSystem find/queryPathInfo propagates query/indexing errors and
cancellation through cold lazy prechecks, cached traversal, disk/archive collection,
virtual merge/dedup and matcher loops. Legacy find retains its old tolerant lazy-error
fallback; explicit empty tokens still select strict semantics. Stop checks follow
blocking VFS/lazy snapshot lookup and absolute disk lookup. Test progress observers
are synchronous/non-reentrant and may run under locks. OS calls, lock waits and sorts
remain cooperative boundaries, not bounded-time cancellation. Final Qt folder/row
insertion and filtering remain GUI work; material catalogue discovery is separate.

Opt-in placement uses fresh selected-body frame-zero mesh bounds, not collision or
physics, with no fallback. Default FGD box and fresh backend native admission remain.
Bounds/class/model/appearance are copied before the viewport callback and compared
again against the current document afterward. Same-map automatic remount preserves
staged appearance/selected part, including a pending part across multiple remounts.

Ten targets build clean;8 suites649/441826,18 inspector CTest cases and selected
native Windows executions9/581 pass. Exact controls, failed iterations, code/source
receipts and cancellation/coverage limits: VALIDATION.md and PLAN_STATUS.md.

Native A5.2 authoring is exercised through the production model/command path,
not a MAP export. `VmfMap`/`VmfScene` cover fresh and native-template identities,
side-set/ownership admission, duplication/deletion, command history and preserving
save/reopen. The existing authored-room fixture may additionally opt into
`SOURCEBROOM_A52_AUTHORING=1` alongside its explicit `SOURCEBROOM_A4_INPUT` and
create-new `SOURCEBROOM_A4_OUTPUT`; it emits a production-saved room with a fresh
brush/point after duplicate/delete controls for external compiler checks.

A5.3 adds explicit immutable compatibility loading; strict admission remains the
default. Read-only commands/undo default-deny except selection-only operations,
native admissions reject before allocating identities, and serialization rejects
all native deltas. Normal save/export/build are not unchanged-copy operations.
The separately labelled copy uses create-new atomic native saving, does not
rebind history/path, and refuses an existing target. Scene omissions stay outside
the editable node hierarchy; diagnostics are samples, never proxy hulls.

Read [the ordered alpha roadmap](ROADMAP.md) and [alpha limits](ALPHA.md) first.
The existing CMake application target remains `TrenchBroom`; the Windows alpha
output, configuration namespace, and package identity are `SourceBroom`.
A normal upstream build is not evidence of VMF GUI support.

## A5.59 named parts, alpha brush, progressive loaded-folder preparation

SourceModelReader reads bodypart-relative and fixed model display names only from
validated bounded records, requiring printable bounded NUL-terminated text; invalid
names fall back, never become native identity or edit authority. Names pass through
classic model data/appearance options. SourcePropBrowser has part/choice combos,
one selected choice list, retaining the packed advanced control. Widened arithmetic
and a round-trip check of all digits reject alias/carry/overflow; no Cartesian model
variants. Labels update in place for ready-to-ready same-path remounts. Public257-
part controls cover high digits, fixed/base0, aliases, overflow, stale intents and
exact appearance/placement history. ASCII-only display names are a bounded limit.

SourceDisplacement::paintAlphas stages a copy, uses current world positions for
spherical linear falloff, clamps changed weights0..255 and rebuilds once. It requires
complete original native alpha rows, not missing/partial/session-initialized rows.
The native map command keeps existing applyAndSwap admission; Distance remains
default. Face controls capture mode/radius/strength/initial Shift into the same
scope/member/side/map-aware tracker. Alpha cannot change distances, normals,
offsets, base, power, topology or neighbors. Existing numeric initialization stays
separate; it is not implicit brush repair or proof of real blend shader fidelity.

SwapNodeContentsCommand records native outerLongRunningTransactionId only after
the first successful full do, retaining it through undo/redo/retry. Collation requires
matching capture state/ID. An initial all-outer-scope implementation broke original
one-shot keyboard offset/alpha collation; default full controls exposed it. Restricting
the query to the outermost LongRunning scope preserves those existing contracts,
including outer OneShot/inner LongRunning, while separating rapid gesture strokes.
Tests explicitly re-enable production collation because test fixtures disable it.
No admission guard was relaxed to fix history.

SourceMaterialBrowser stages owned names, indices and detached rows, not raw map/
material pointers. Enumeration/ancestor discovery/row construction share128-work
GUI turns; only the completed root is attached/expanded. Cancel/hide/reload and
collection/filter changes freeze actions and reset pressed intent. MaterialManager
catalogueRevision advances on structural clear/append (append semantics unchanged),
not texture readiness; scans/dispatch verify revision and map generation. Preference
observation compares gamePathPreference.path, not its value. Unnotified shrink and
same-size replacement discard stale indices/prefixes. Catch REQUIRE wraps bounded
qWaitFor, not QTRY macros that silently return in a Catch runner. Cleanup, enabled
collection sorting, final publication and upstream filesystem scans remain unbounded;
this is progressive loaded metadata, not a background filesystem task.

Seven full suites611/440556;18 parallel inspector CTest cases. Native executions
10/2625 and eight actual normal SDK painted-room pipelines pass; four power6
refusals launch no compiler. Extended real-map edits66.437–68.508ms, drags29.027–
29.425ms still miss60FPS. Reviewer fixes, failed build includes, fixture append/text
mode mistakes, an overbroad hidden opt-in filter and the initial collation regression
are retained in parallel-authoring evidence. See VALIDATION.md/PLAN_STATUS.md.

## Retained A5.58 Source authoring / explicit compiler admission

VmfDocument::decodedKey returns immutable source views for ordinary keys and owns
only escaped-key decoding. No views are stored, so default copy/move remains safe;
unknown escapes/case/repetition/BOM/raw serialization stay preserved. VmfScene uses
these views, a no-escape scalar-copy fast path and range equality for unchanged
face rings, avoiding temporary vertex vectors. Successful side-state checks are
reused only within the same nonmutating visgroupContext call, never across events.
Warm-proof malformed-side/projection tests retain fresh refusal/recovery.

SourcePropAppearanceOptions derives family/body counts only from ready supported
classic Source data. Explicit skin/packed-body changes require the same selected
model, idle native editing, admitted ranges and native scalar guards. Missing/
noncanonical default no-ops retain bytes/history. Both setters share one ordinary
transaction and a failed second setter rolls back the first. Placement optionally
includes appearance in its existing transaction; model replacement remains model-
only. Browser staging is nonmutating and generation-bound; read-selection is
explicit, reload clears drafts, metadata text caps at16 parts without limiting
validated packed-body semantics or constructing Cartesian combinations.

SourceDisplacement::paintDistances stages one spherical linear-falloff dab and
rebuilds once. Map_Brushes applies it to one selected visible/editable native
terrain face through existing applyAndSwap guards. No row repair or base/power/
alpha/offset/topology changes. SourceDisplacementBrushTool is ahead of camera/
material tools in the3D chain, claims only an explicit Face-inspector opt-in and
Ctrl+Alt+left gesture, captures Shift lowering/settings at start and keeps the
same opaque member/side throughout. Repicks at the same pixel are not extra paint;
world spacing is radius/8, one dab per processed pointer event, no time-driven
feedback. Leaving the face does not expand targets. Whole-stroke cancel/undo,
invalid input, selection drift, busy/read-only and bad native side state are covered.
MapDocument generations and outer transaction IDs/depth prevent scope/map ABA,
including empty external cancellation, replacement scopes and stale old picks.
The counter is not edit authority; native guards still decide each mutation.

SourceBuild supplies an explicit SourceCapabilityOptions compiler contract:
quoted scalar tokens and unique integer displacement power2..4. Default standalone
assessment remains noncertifying and does not invent a compiler contract. This is
not derived from Generic/CSS/Strata BSP target versions or editor preview bounds.
Both installed SDKs crashed on the owned power6 control. Normal preflight now
refuses it without a child or any rewrite; custom tools do not silently bypass
this bounded policy. Four actual normal pipelines pass SDK-style sealed controls
with editor-painted power2/4(CSS BSP20/Momentum BSP25), and two power6 inputs refuse.
No engine or Hammer acceptance follows from these compiler controls.

Nine Release targets build without compiler diagnostics; seven complete suites
pass604 cases /434903 assertions(UI100/5464, Model375/164516, App51/2876). Six selected
native Windows cases pass812 assertions;18 inspector CTest cases pass in parallel.
Both60-edit/901-drag real-map controls pass exact undo/unchanged inputs. Extended
visible edits69.35–70.70ms and drags~30.4ms still miss60FPS. Short controls and a
slow437ms snapshot-profile run are retained, not selectively excluded. See
VALIDATION.md and PLAN_STATUS.md for failed-control history and remaining work.

## Retained A5.57 coalesced visible native inspection

NativeVisgroupEditor::requestRefresh invalidates pressed generations and disables
all actions/name/parent/RGB drafts immediately, then schedules one QObject-owned
zero-shot without restarting an already queued turn. It retains only the previous
immutable display view, never live node pointers or admission. updateMemberActions,
showRows and pressed/released intent all respect m_refreshPending, independently of
timer activity. Filtering may still change the list, but cannot thaw stale actions.
setDown(false) cancels actual held Qt presses as well as explicit intent.

Before visibility there need not be an event loop, so initialization remains inline.
Hidden-ancestor notification handling keeps the prior refresh-on-show contract.
Document reload, an explicit successful inspector dispatch and showEvent stop any
old timer and synchronously rebind fresh opaque identities. Nested transactions
remain frozen; the25ms poll handles cancellation without a final modification
notification, and final commit queues an immediate turn instead of waiting out the
poll. Session visibility is included despite being non-modifying. Backend requests
still independently revalidate; native parsing/serialization/admission are unchanged.

Three new public cases test one reset per burst, immediate disable even across
row/filter/highlight changes and directly emitted signals, late releases, latest
membership/history/session observations, nested commit/cancel, empty cancellation,
hidden reload, same-numeric identities, read-only reload and destruction. Existing
UI tests now await the observable inspection completion rather than assuming undo
updates displayed cells synchronously; explicit direct actions remain synchronous.
Initial failing timing assumptions are retained, not guard relaxations. The profiling
opt-in now pumps each measured full refresh and asserts model-reset counts so a
queued notification can never be misreported as a completed zero-cost refresh.

Nine Release targets build without compiler diagnostics; seven suites pass594 cases
/433525 assertions, UI96/4950;18 inspector CTest cases pass in parallel. Four native
Windows controls pass259 assertions. The8192-member profile measures12 separated
refreshes280ms versus one22ms refresh for12 same-turn notifications. H++ command
return79.01 ->24.64ms, painted edit88.98 ->90.78ms: this defers CPU work, not a
frame-rate win. Both60-edit/901-drag controls pass2068 assertions and1084 swaps each,
exact native undo and unchanged inputs. Snapshot/transform CPU remains a priority;
see VALIDATION.md for retained runs and the exact installed verification scope.

## Retained A5.56 original index reuse / combined member observations

VmfScene had seven post-read validation paths still collecting the entire immutable
original tree into a local ordered index: content, duplication, additions, removal,
reparent, group closure and Both replay. They now borrow m_originalNodes, populated
once only after group projection/original cloning. This index contains no current
live pointers and is never edit authority. All current geometry, side state,
projection, owner and visibility checks remain; no positive admission is cached.
New move-assignment controls replace a different destination source index, cover
moves/takeWorld, malformed side identity and late native visibility changes.

visgroupContext has a private fresh-tree overload. visgroupView builds that tree
once, derives metadata with the same full context checks, then fills display-only
observations through reciprocal registered handle/binding/address checks. It avoids
the old per-member ordered observation index and repeated identity lookups. It
reserves output rows but never retains the live tree after return. An explicitly
foreign observed world keeps the legacy identity-checked recursive fallback.
Read-only refusal strings, inactive/unprojected unknowns and session/native values
are unchanged. An independent legacy snapshot/index/traversal reference compares
all member/record/refusal/revision and observation values across normal/preview,
wrapper/session/native visibility, foreign worlds, unmanaged-detach refusal,
registered parking/reactivation, move and external-world ownership.

The hidden VmfScene content admission profiling opt-in adds16,384 unrelated points,
validates a translated brush and changed point24 times each, and checks unchanged
native bytes. Baseline80.17/73.69ms, final11.68/6.73ms; earlier optimized brush10.17–
16.04ms and point6.70–10.23ms are retained. This measures admission CPU only.
Nine Release targets build without compiler diagnostics. Seven full suites pass
591 cases /433246 assertions, UI93/4671, Model370/163906;35 parallel scene CTest
cases and explicit model controls378 assertions/3 cases pass. The initial wildcard
ran an input-dependent installed opt-in without its environment; a subsequent
exclusion matched no tests. Named controls/default suites/CTest correct this.
New lifecycle test setup first used an unregistered detach and then reversed an
activation placement pair; both guard refusals are retained and setup corrected,
with no product guard relaxation.

Native member tools pass65 assertions/2 cases; three short painted runs pass90/
90/91. Both extended maps pass2068 assertions each,60 edits/undos +901 painted
steps and1087/1086 swaps, exact undo and unchanged inputs. Short visible edit-to-
frame95.81/90.24 ->98.19/87.72ms and hidden34.01 ->28.39ms. Final sustained visible
medians94.27/90.47ms, drag33.73/32.11ms. These are bounded~51-second controls, not
60FPS or arbitrary sessions. Initial index-only runs and timings remain separately
retained. Coalesced/idle inspection needs action invalidation/freshness tests before
adoption; displacement/prop authoring and operator/engine gates remain open.

## Retained A5.55 snapshot work and member filtering

NativeVisgroups validates contextual rows using temporary vectors indexed only
through its registered handle-to-row map. Scope/repeated/self/foreign checks precede
indexing. Iterative three-state ownership walking checks cycles and the exact
MaxDepth edge limit, including a previously completed shared suffix; partial-context
registered owners remain unbound terminals. The validated row vector is reused for
contextual snapshot projection. No admission result survives a call. VmfScene is a
friend that can borrow authored members synchronously for context building/source
masks/projection, avoiding an extra contextual snapshot. It does not expose this
borrow as public proof, and never mutates/retains it across registration or dispatch.

Tests cover exact128-edge admission/129-edge refusal in reverse processing order,
cycles, self/foreign/duplicate rows/owners, member budgets, empty/partial contexts,
nonmutation and200 deterministic mixed graphs against an independent ordered walk.
All existing lifecycle/parking/native protection/semantic history tests still run.
A broader rebuild exposed a prior inspector-lambda shadow warning; it is fixed.
An initial middle-wildcard test filter matched no cases; the corrected focused and
complete runs pass. Logs are retained, not treated as product test failures.

NativeVisgroupMemberModel stores a query split once into all terms and filters
only native IDs, owner IDs and direct visgroup references. It does not format cell
visibility text or query the live scene while filtering. Editor rebindMembers
shares snapshot-refresh/filter identity and scroll restoration. Filter changes
invalidate pressed intent even if a highlight survives; hidden highlights do not
resurrect. An accessible labeled clearable field and counts explain this list-only
operation. Member actions disable without highlights; backend full closures remain
independent. Tests cover all-term/owner/direct refs, reset/no-op/query persistence,
Return/nonmutation, filtered-out edits, stale presses, empty actions, undo/reload
and unfiltered Show/Hide closures.

Local 8,192-point control: baseline construction31/full311/observed363/admission276ms
for12 calls; optimized24/268/248/200ms, final35/301/261/248ms. New24-filter control
is3–5ms with exact counts and unchanged native bytes. CPU work only, not FPS.
Nine Release targets build without compiler diagnostics; seven suites pass offscreen
590 cases /432938 assertions, UI93/4671, Model369/163598. Fifteen CTest inspector
cases pass in parallel; native member controls65 assertions in2 cases.

The hidden painted profiler accepts bounded PROFILE_SAMPLES(1–120) and
PROFILE_DRAG_SAMPLES(1–1200), each prefixed SOURCEBROOM_. Defaults stay12/12 and
existing LONG_DRAG stays401; extended alternating steps keep geometry in-frame.
Both real-map controls pass60 edit/undo cycles plus901 painted drag steps, exact
native undo and unchanged originals, 2068 assertions and1086/1087 frame swaps each.
Sustained edit-to-frame medians96.719/95.737ms, drag33.835/35.516ms. These are about
53-second owned windows, not arbitrary long-session or60FPS acceptance; prior420-
frame failure is retained without an inferred root cause. Transform/snapshot and
huge-tree costs, focused authoring tools and operator/engine gates remain open.

## Retained A5.54 native member model

NativeVisgroupMemberModel is a read-only flat three-column model over an owned
shared immutable NativeVisgroupView. It indexes active rows and opaque member IDs;
owner, membership and own/effective/session/protection text is formatted on demand
for display, tooltip and accessibility. Missing/mismatched observations stay unknown.
It stores no Node or document pointers and grants no admission. NativeVisgroupEditor
shares the view and aliases its metadata for action bindings rather than copying
all member metadata on each visgroup row switch. Explicit presses still construct
an expected request snapshot; the backend validates independently.

Refresh invalidates action generations before any defer/reset. Selection/current
handles are captured before reset and restored only when fresh identity survives;
removed/recreated same-numeric IDs cannot retarget. The flat view uses uniform rows
and per-item scrolling, preserving its top opaque handle and horizontal offset
across edits/undo. Highlight/current changes invalidate a pending press; revision
is captured at press so the next deliberate action works without a full refresh.
Hidden-ancestor and long-transaction deferral remain in place.

Controls cover Qt model invariants, flat/read-only roles, owner/inherited/session/
protected text, incomplete/mismatched observations, inactive/removed/foreign indexes,
snapshot lifetime, same-numeric-ID reload, multi-row selection, scroll restoration,
stale highlight intent and exact history. The hidden NativeVisgroup refresh profiling
opt-in emits 12 owned document refreshes with 8,192 synthetic point members, checks
row counts/unchanged native bytes, and separately times snapshot work. Baseline:
construction201ms / refresh1176ms / snapshot432ms. Optimized warm:28/307/287ms;
earlier native rerun:43/502/484ms; final:31/318/303ms. These are local offscreen CPU controls,
not a worst-case/painted-FPS/initial-loading benchmark. A first focused run had two
incorrect display expectations (normalization/projection); its failure is retained.

Nine Release targets build without compiler diagnostics; seven full suites pass
offscreen (587 cases / 432221 assertions), UI92/4606. Fourteen focused CTest cases
pass in parallel. Native multi-selection/scrolling passes24 assertions; both retained real-map
Map-inspector controls pass90 each and one Entity-inspector control91, each with
51–52 frame swaps, sandbox edits, exact native undo and unchanged input. Observed
visible edit-to-frame medians86–102ms and drag31–38ms leave substantial work.

## Retained A5.53 prop catalogue filtering

SourcePropModelList owns one metadata entry per mounted path and a filtered vector
of row indices. Native paths, generic names and Qt labels are constructed once per
catalogue reload; query terms split once per filter. There are no per-row Qt items,
asset-file opens, pixels or preview loads in this list model. Folder boundaries and
ASCII case-insensitive all-term semantics match the existing Source material filter.
Reload still resolves the effective filesystem; no persistent filesystem cache or
worker lifetime is introduced. Its initial metadata scan remains synchronous.

SourcePropBrowser uses QListView with read-only, uniform rows. Programmatic and
keyboard selection share the visible list identity. Filters block reset-generated
selection signals, restore only a still-visible candidate and otherwise clear the
preview/actions; they do not reset the orbit of a surviving preview. All filter
changes invalidate pressed intent, even when the candidate survives. Direct staging
cannot bypass a filter. Reload clears candidates. Backend edit admission is unchanged.

Tests use QAbstractItemModelTester, path/role/flatness/foreign-index checks, existing
filter parity, persistent-index invalidation/reload and32,768 synthetic paths with
string-storage reuse. Browser controls exercise keyboard/Return nonmutation, a
surviving-filter stale press, hidden staging and refresh. The hidden Source prop
browser catalogue profiling opt-in creates8,192 owned metadata files plus three
normal fixtures, times construction and24 filter changes and checks every result
count/native bytes. Before117/6394ms, after70/33ms locally (construction/filter).
This is offscreen CPU work, not a cold/painted/engine performance claim.

Nine Release targets build without compiler diagnostics. Seven full suites pass
offscreen (584 cases /431948 assertions), UI89/4333; four parallel CTest prop cases
and one native synthetic preview control (48 assertions) pass. Installed status and
remaining responsiveness/authoring gates belong in VALIDATION.md and receipts.

## Retained A5.52 Source prop browser

Map exposes a const GameFileSystem view for asset tools. Map_SourceProps lists
models metadata through the effective filesystem, validates mounted relative MDL
paths and supported IDST headers, filters point-prop FGD classes and performs
model-only replacement or atomic place/model assignment with normal native commands.
Replacement is not a classname/skin/body rewrite. No direct VMF patch bypass exists.
No-op replacement avoids another history entry; failed placement cancels its own
transaction. Original bytes restore on undo, including custom properties/outputs.

SourcePropBrowser is per-document/modeless, with folder/path search and explicit
replacement/placement. It invalidates intent on selection/candidate/class/document
changes and revalidates at dispatch. Filter-hidden candidates cannot apply. Preview
uses EntityModelManager, RenderView and the existing alpha-tested model shader;
selected CPU data and textures load on demand, resource completion repaints, depth/
culling are explicit. Drag/wheel orbit and zoom only the tool, not map geometry.
Skin is preview-only; body comes from the selected prop. Placement uses the active
viewport's existing computePointEntityPosition and normal grid/FGD bounds rules.

Final seven complete suites pass offscreen (583 cases /431810 assertions), UI88/4195.
Source prop tests cover actual mounted lookup, native-byte undo/no-op, field/output
preservation, one-command placement/redo, unavailable/legacy/traversal inputs,
read-only/busy/invalid class/position refusal and stale UI intent. Shared synthetic
Source model bytes exercise real CPU loading. SOURCEBROOM_PROP_RENDER_CONTROL=1 on
`Source prop browser stages models and invalidates stale action intent` additionally
opens one owned native tool, checks actual frame swaps and non-background pixels;
26 assertions pass. It does not certify proprietary assets/engine animation/physics.
Initial include/setup and default-assets fixture failures are retained in local logs.

## Retained A5.51 Source-first material tool

See SOURCE_UX_PLAN.md for the approved workflow direction. SourceMaterialBrowser
is a nonmodal child of one document window, reused by menu and Face inspector.
It browses current enabled mounted materials, never loose-VTF substitutes. Folder
and query filters are independent; Source uses all-term search, legacy OR behavior
is retained. Only normal lazy preview demand loads pixels. No new shader support
is implied. Names, not cached material pointers, are the action identity.

Browsing and closing never issue edits. Explicit Apply uses setBrushFaceAttributes,
keeps native guards/undo and treats same-name application as a no-op. Use for new
brushes only sets currentMaterialName. Buttons require matching pressed/clicked
intent generation and revalidate format, asset, selection, read-only and transaction
state. Reload hides/resets the tool; collection changes re-resolve names. Legacy
non-Source inline toggling is retained, Source toggling is removed. Source profile
faceattribs defaults scale is 0.25; no loaded UVs or project content are rewritten.

Five new UI cases cover actual shipped profile parsing/defaults, filter boundaries,
mutation/undo/no-op, stale presses, transaction/unavailable asset refusal, owner reuse,
reload/read-only and legacy compatibility. Source profile faceattribs must include
required surfaceflags/contentflags arrays even when empty. An installed startup
check caught their initial omission; fixed profiles and the new regression pass.
Final seven complete suites pass (580 cases /431722 assertions), with offscreen
UI85/4107; earlier native Windows UI84/4098 passed. Routine reruns are offscreen. Actual operator/engine preview fidelity and
planned prop/sculpt tools are not certified by those tests.

## Retained A5.50 native-stage loading and painted instrumentation

The joined MapLoadContext also covers native input reading/parsing and suitable
private scene/geometry work before publishing the Map. VmfDocument's optional
stop token polls native scanning; pre/post-stage cancellation is checked as well.
The no-context/default token path remains inline. The executor must run exactly
once, join and propagate exceptions, never retain captured document/logger/UI
references, and never create worker widgets or perform GL work. Blocking OS calls
still have to return before a cooperative join can complete.

Native admission/refusal has a distinct path from content/worker failure and
MapLoadCancelled. Duplicate smart-tag configuration validation stays on the caller
thread to preserve its pre-existing exception contract. Phase cancellation, worker
failure, immutable/strict refusal and staged-resource ownership have regression
controls; a successful map clears the initial cancellation lifetime.

The native member inspector defers hidden-ancestor work only after invalidating
all action generations and disabling controls; showEvent synchronously refreshes.
Flat member rows may reuse Qt allocation, but every index, text, tooltip, current
item and selection is rebound from a fresh snapshot. No model admission proof is
cached or weakened. Custom-painted ImageListBox rows publish full accessible
names/descriptions via Qt roles, without changing DisplayRole or visual painting;
update/reload and actual QAccessible names have a regression control.

Opt into `Source painted editing profiling opt-in` with explicit
SOURCEBROOM_PROFILE_GAME and SOURCEBROOM_PROFILE_VMF. It uses an owned work copy,
real QOpenGLWidget frameSwapped signals, current production model commands and
native byte checks. SOURCEBROOM_PROFILE_ENTITY_INSPECTOR selects the entity tab;
otherwise the native member pane is deliberately visible. SOURCEBROOM_PROFILE_LONG_DRAG
runs401 alternating steps near the framed brush, then commits and verifies exact
undo. SOURCEBROOM_PROFILE_FRAME optionally writes an owned PNG. These are
programmatically driven rendered controls, not actual mouse-event/operator or
engine-fidelity acceptance. Frame timeouts include owned-window visibility,
minimization, activity, modal and GL validity diagnostics; preserve failed attempts.

## Retained A5.49 joined initial loading

`mdl::MapLoadContext` supplies an optional stop token and synchronous executor: call
its work exactly once, join before returning, and propagate failure. The empty
context remains inline for headless/legacy callers; a Map does not retain the UI
executor. `SourceLoadProgress` runs the initial game/FGD/catalogue stages on joined
workers and pumps events only on its UI owner thread. There are no detached tasks,
worker widgets, pixel decoding or GL uploads in those stages. Cancellation is
cooperative; a blocking OS operation must return before join.

The new Map's texture/model registrations are staged privately until all initial
work succeeds. Resource IDs allocate atomically while an existing document may
continue processing its own assets. Failed/cancelled maps publish nothing; successful
publication retires initial filesystem cancellation before future refreshes. Do not
reintroduce a cached UI callback/stop source into a live document. Reentrant opens/
new documents and even OS-close of an existing map window are guarded while a modal
open pumps events, keeping document/logger lifetimes valid.

Public controls cover cancellation/failure/identity/resource lifetime and a real UI
heartbeat. The hidden UI test `Source load progress installed-content profiling opt-in`
accepts `SOURCEBROOM_PROFILE_GAME` and `SOURCEBROOM_PROFILE_VMF` for read-only local
content profiling. Leave `SOURCEBROOM_PROFILE_CANCEL` unset for success; setting it
requests cancellation50ms into a stage. No proprietary map/assets/logs belong in the
source patch. Report maximum UI gaps as well as heartbeats; native parsing/private
editor setup still blocks and these are not painted3D FPS measurements.

## Retained A5.48 fixture gates and fix-forward packaging

The owner removed the old A5.40 application/ZIP rollback, byte-verified A4 package/
archive and obsolete A5.39 symbols, reclaiming423,299,706 file bytes, and requests
fix-forward updates without replacement rollback packages. Preserve the active source/build/maps
and native safe-save guards; historical rollback statements below are superseded.
Only small hashes/receipts/logs are needed for provenance, not binary release copies.

The preference reload tests used std::filesystem::rename to replace a Windows-watched
file. Six repeated old controls produce five passes and one AccessDenied failure.
They now model an external Qt writer with the application's QSaveFile atomic primitive,
explicitly disable direct-write fallback, flush before setting a distinct mtime and
check committed contents/mtime. All reload, own-save, unsaved-key precedence and
notification assertions remain. Twelve repeats pass92 assertions each. Production
preference code is unchanged; this is not a blanket OS-sharing-error cure.

The dummy compiler's100ms deadline can expire before it reaches main/writes calls.txt.
The new startup-timeout mode deliberately sleeps before logging, exposing two desired
fixture assertion failures. Timeout controls now require the timeout diagnostic, child
exit, exactly one stage launch and no promotion; calls may be zero or one. The deterministic
startup case requires zero. Other failure stages retain exact call-count controls.
No timeout is lengthened, failure ignored or compiler production behavior changed.
The fixture captures its mode in failures and no longer shadows the application name.

The normal A5.48 application now includes this work and the prior source-only
collection/lazy-mount/VPK improvements. Seven final suites pass; complete UI70/3870
passes twice. Installed strict/probe scenes and both normal native windows pass with
unchanged originals/payload. See VALIDATION.md and exact installed receipts. Earlier
source-only entries below are retained development history, not current installation
or fixture-failure declarations. Background/progressive loading and painted sessions
remain next; no runtime/Hammer acceptance is implied.

## Retained source-only continuation — lazy loose content and grouped VPK index work

Only gameinfo Source loose mounts use `fs::LazyDiskFileSystem`. It snapshots immediate
root names, then creates ordinary eager `DiskFileSystem` subtrees on first demand.
Flat root listing and inspecting a top-level directory do not trigger its scan.
An inspected subtree's positive/negative membership and initial failure are cached
until explicit reload. A previously uninspected subtree may see edits made after
construction; this is an intentional lazy snapshot, not the eager mount contract.
Non-Source, writable/default/additional-search-path mounts keep their existing policy.

Root snapshots are immutable shared generations; subtree insertion is serialized per
generation. Reload stages the new root and publishes only on complete success;
concurrent readers keep old generations alive. Failed subtrees cannot expose a partial
index. Error reporters run once outside the cache lock and may reenter the mount.
The callback is retained: the supplied logger must remain valid for all filesystem
queries, as documented on GameFileSystem. No detached tasks/cancellation lifecycle is
added. Case-colliding root names fall back to the eager whole-tree merger, preserving
case-sensitive-host behavior instead of silently losing a shard.

VPK insertion caches the last resolved parent only within a directory group and refreshes
it whenever the actual parent changes, including nonstandard names with separators.
Ancestor-vector reallocation must never leave that pointer in use. A protected
ImageFileSystem insertion overload shares the ordinary duplicate/replacement logic.
Numbered archive paths are immutable shared objects owned by file loaders, not references
to a parser-local map. Chunks/preload payloads are still read only on file demand.
All byte/path guards remain; `has_root_path()` also rejects Windows drive-relative and
root-relative entries, not merely fully absolute paths.

Public controls cover eager/lazy path/depth/case parity, explicit reloads, deferred errors,
no partial results, negative caching, reentrant reporting, symlinks/missing roots,
concurrent first demand/reload, virtual precedence, 128 grouped VPK parents, parent changes,
duplicates, shared chunk lifetime and path escapes. Source-level checks exercise deferred
unrelated failures plus material loading and freshness. All seven suites pass in the
initial run; final exact-build UI reruns retain Windows preference-rename and transient
SourceBuild calls-file fixture findings. Six final suites pass; SourceBuild/collection
controls pass isolated. See VALIDATION.md rather than treating the earlier green run
as resolving these findings. Still no async VPK indexing, painted FPS or human acceptance
claim.

## Earlier source-only continuation — material collection ordering

`Map_Assets.cpp` decorates each path with its narrow natural-sort key once per
query. Sorting/deduplication still uses the exact `ci::string_less_natural` total
order; original path values are moved back, not normalized/reconstructed. With no
`_tb_textures` property, every current collection is enabled,
so the disabled-list query can return empty without sorting two identical vectors.
An explicit empty property must NOT take that fast path. Partial selections still
use the existing total-order set difference. There is no persistent catalogue cache
or changed material loading/mount/native-save policy.

Public Map_Assets controls cover case-only and whitespace/zero-padding distinctions,
nesting, duplicates, unknown selections, explicit empty/all states and replaced/
empty catalogues. Hidden `Material collection selection profiling` uses 8,192
synthetic empty collections and eight all-enabled queries, without game data,
pixel decodes or timing assertions. Before/after timings are reported separately
from normal-window startup; no painted FPS claim is made. Full Model/UI and the
read-only installed-content signature/freshness checks pass; see VALIDATION.md.
This continuation is built in the adjacent build tree only. Do not call the normal
A5.47 installation updated, or create a new version/release receipt, until it is
actually packaged and verified.

## Interactive stalls and Source loading — A5.47

The owner reported that A5.46 works but normal opening and edits are extremely
slow. Correctness/model streams were not interactive UI qualification. Private,
owned primary-thread sampling with matching full PDBs identifies VPK/filesystem
and material-catalogue startup work, plus repeated NativeVisgroupEditor refresh.
A hidden opt-in `Source interactive full MapWindow latency opt-in` test loads an
operator-provided path, attaches all normal inspectors, times eight single edits
and sixteen steps in a real long-running transaction, and checks exact final
undo bytes. It does not ship the map, paint the window or measure rendered FPS.

`visgroupContext()` now uses the immutable original-node index and the existing
exact unchanged-original brush proofs. Live identity/side-state checks and closed
layouts still run; generated/changed geometry does not borrow original proofs.
The inspector freezes its actions and invalidates captured-row revisions while
an outer transaction is active, avoiding full-map rebuilds per mouse move. Final
commit/undo refresh synchronously. A25ms single-shot timer handles empty outer
cancellation without a final modification event. Deferred non-modifying session
visibility refresh completes at transaction end too; omitting that callback was
a genuine two-assertion UI regression, retained and then corrected, not skipped.

Archive entry lookup and directory creation walk path components without repeated
suffix/prefix path allocations. Image-file opens use entry-only lookup because
no reconstructed true-case path is needed. Directory/file collisions, casing,
trailing separators, missing paths and sibling-vector growth retain public
controls and the full filesystem suite. No opaque/reference/geometry tolerance
or save guard changes are involved. Current measured timings and remaining
startup/painted-interaction gates are in VALIDATION.md; do not call24ms CPU steps
60FPS or8–9s map-window opening instantaneous loading.

## Ordinary CSG and representative native history — A5.45/A5.46

A5.45 profiles the actual retained native edit stream. Cache only proofs about
private immutable original data: original node indexes, closed layouts and known
polygon caches. Borrow a freshly built live index only within its validation
scope; standalone checks must reconstruct their live authority. Keep current
addresses, binding kinds/owners, side sets, group scopes and metadata checks.
Unchanged native brush data can skip body diff construction only after those
checks; material/asset cache identity is not native geometry identity. Full
unsegmented vertex/edge/face streams cover both supplied map forms, not only the
previous independent128-brush segments. This is not an arbitrary-history or
whole-startup speed guarantee.

`NativeCsg` uses the production geometry kernel and a single modifying compound
command. Its zero-count child AddRemoveNodesCommands retain the existing scoped
native parking/activation/disposal witnesses. All input closures and prospective
empty-owner removals are admitted before tree changes. Fresh output objects and
ALL output sides are allocated as one staged batch; only known lightmapscale/
smoothing_groups templates are attributed from admitted input sides. Solid/editor
metadata follows each output's source owner. New hull surfaces have default
lighting. Ambiguous coplanar sources with conflicting lighting refuse instead of
silently dropping one setting. Merge/intersection require a common parent.

`Brush::createBrush` carries the first matching Source boundary's literal binding
when reconstructing subtraction fragments, alongside existing material/UV copies.
This fixes a real-map hollow refusal without broadening geometric tolerances or
recovering identity from almost-equal reconstructed planes. Later coplanar UV
copies do not replace geometric ownership. Quake/default calls keep their old
unbound behavior. Rotated distant synthetic cases check every producer binding
and per-face lighting distribution independently of native serialization.

`VmfScene::registerCsgReplacements` validates every candidate and exercises native
body/cache emission against temporary identities before publishing counters or
member rows. Unknown data, references, terrain, incomplete/mixed caches and bounds
remain guarded. Caps:256 inputs,65,536 input faces and4,096 intermediate/output
brushes, plus existing native identity/side-state limits. Save/reopen resets
session identity pressure; no LRU eviction of provenance or weakened ownership.

CSG snapshots native contents, owners and metadata for replay. Guarded failed
undo has a separate opt-in from redo. Transaction replay restores completed
prefixes/undone suffixes before returning a certified failure. Legacy uncertified
transaction failure keeps its existing invariant. Requeue before failure observers;
block recursive replay and defer destruction if an observer clears history,
including throwing observers. Do not claim fail-atomicity for arbitrary commands.

Public tests use only authored cubes/caches, fresh primitives, groups/entities,
lighting conflicts, late atomic refusal, parked/live tampering and save/reopen.
An optional diagnostic Logger constructor on MapFixture keeps default tests quiet
while opt-in qualification retains actual admission failures. Hidden test
`Vmf CSG installed ordinary save reopen scenario` requires explicit absolute
`SOURCEBROOM_CSG_INPUT`/`SOURCEBROOM_CSG_OUTPUT`, reads the original only and acts
on an owned copy. It retains eight genuine hollow edits, exercises merge/history,
and creates a native compiler input. Explicit installed SourceBuild button checks
then compile it with real matching tools; no custom launch script is a product
requirement. Public fixtures never contain private map data.

## Whole-world displacement ownership — A5.44

The existing native ownership closure now takes an explicit displacement-side
allowance only for whole-world-solid duplication/removal and generated emission.
It resolves current/generated faces back to immutable original sides, validates
side-state membership, known base caches and displacement payload provenance,
and checks every raw dispinfo field/table. Recognizing dispinfo is not approval
for arbitrary nested tags/allowed-vertex/offset-normal attachments. Group and
brush-entity ownership, clip/topology and existing unsupported transforms retain
their separate guards. Generated side-state validation admits a displacement
only on a registered original-backed side, never a newly invented cut face.

Classic allowed_verts uses ten32-bit words; the real Strata map uses five64-bit
words including UINT64_MAX. Validate signed/unsigned decimal words with
from_chars at the correct width and exact cardinality, not through double.
Keep raw spans untouched. Public mask cases cover both valid formats, signed/
unsigned extremes, overflow/underflow, unsupported row keys, extra/missing words,
fractions and exponent tokens. Duplicate layouts, unknown/nested fields and
malformed rows refuse atomically before mutating IDs or selection.

MaxMapVertices centralizes the existing1,048,576 admission ceiling. A scene
charges loaded plus session-retained generated displacement owners, including
parked history, and stages the counter with generated IDs/side-state additions.
Per-parent preflights cannot let a combined multi-parent addition exceed it.
A power6 batch test independently admits two124-owner lanes, rejects their
combined over-budget registration without rebinding any node, then admits a
small control with the first expected independent ID. Save/reopen resets the
session budget; clearing undo is not permission to evict registered provenance.

Public acting tests cover no-cache, point_data and vertices_plus; native and
previously authored alpha/distance/offset states; loaded/generated deletion;
clone movement and further independent sample edits; preserving save/reopen,
ID stability and exact undo/redo. Initial desired tests are RED before the
ownership fix; a second genuine RED catches Strata's64-bit mask layout before
its fix (69 controls pass,2 desired failures;85 mask assertions then pass).
The hidden Vmf installed displacement ownership save reopen history accepts an
explicit SOURCEBROOM_WORKFLOW_INPUT and optional create-new absolute
SOURCEBROOM_TERRAIN_OUTPUT. It tests every terrain owner in one retained history,
not a sample. Selection commands are undoable without advancing modification
count: record the exact real undo span, then replay it, instead of assuming two
commands per brush. Whole-file equality uses bool assertions to avoid dumping
private VMF bytes on failure. Initial faulty harness assumptions/logs remain.

Both supplied map forms pass all five81-sample owners,542assert each, with
original hashes unchanged. Both native exports retaining five moved duplicates
pass actual installed Momentum VBSP/VVIS/VRAD and BSP25 validation (15assert each),
without launching the game or copying into runtime maps. This is new compiler
evidence, not a re-dated A5.43 runtime or independent Hammer claim.

Final complete Model348/159975, App50/2622, GL21/2159, Render28/256542 and
offscreen UI67/3654 pass. Seven Release targets build with zero compiler
diagnostics. An extra windows-platform UI run retains two non-terrain failures
(synthetic cross-pressed visgroup controls and camera fixture-input open), with
cause not conclusively diagnosed; neither is fixed/skipped/hidden. A first build
could not discover UI tests without Qt DLLs on PATH; the proper Qt-PATH build
passes. Do not count that setup failure as a compiler defect or pass. All local
attempts are retained under SourceBroom-build-checks/a544-displacement-ownership.
The current normal installation is updated in place; no extra release ZIP/folder
or per-map launcher, and the existing A5.40 rollback is unchanged.

## Retained everyday native edits and real button/runtime acceptance — A5.43

An exhaustive operation audit found one ordinary brush missed by the movement
checks: complete `point_data` had a different cardinality from the convex hull.
Public authored fixtures genuinely fail rotate/scale/mirror/vertex/clip/ownership
operations before the fix. Strict schema parsing remains first. Only a complete,
uniform known derived-cache layout can use the intentional geometry-rebuild
recipe; registered target geometry, compiler planes, IDs and foreign fields are
not repaired. Exact translation retains its raw-coordinate carry. Whole-owner
identity operations may preserve complete redundant caches without certifying a
row/vertex association. Partial, mixed, unknown and malformed cases stay closed.

Native cached-group restrictions were also reproduced and replaced with the
same `ownershipPolygonBlocks` closure used by plain brush ownership. Projection
validates a loaded component against its exact brush/side layout; malformed or
foreign cached components remain unsupported. Creation, group clone/delete,
member ownership, native save/reopen, subsequent transforms and history have
public acting controls in both schemas, including a grouped entity destination.

The hidden `Vmf daily installed editing matrix` accepts explicit read-only
`SOURCEBROOM_WORKFLOW_INPUT`, an optional operation/native ID and optional
`SOURCEBROOM_WORKFLOW_BEGIN`/`END` half-open brush ranges. All original brush
indices are covered, not sampled. Three accumulated-history whole-process shape
runs reached their 600s supervisor limit; complete independent 128-brush segments
then pass vertex/edge/face/clip on all2,434 ordinary brushes in both forms, with
five explicit displacement guards and zero other refusals. Keep those timeout
logs: segmentation is not evidence of arbitrary long-history performance. A
supplemental exhaustive grouped-history stress also exceeds its bounds and is
cancelled rather than relabelled a group-coverage pass. Public group lifecycle
and retained real-map group scenarios remain passing.

`Vmf installed daily save reopen scenario` copies its explicit input into an
owned sandbox, retains move/rotate/nonuniform-scale/UV/group/clone edits, saves,
reopens, continues editing and repeats undo/redo back to original bytes. The
optional create-new `SOURCEBROOM_WORKFLOW_OUTPUT` exports a native-saved copy
with a new textured `func_detail`, source IDs, UVs and an entity property for the
external compiler/runtime check. Its platform must fit a clear volume connected
to the player start: an earlier merely unoccupied candidate was outside the
sealed playable world and was unsuitable as a runtime collision probe.

The hidden `SourceBuild installed ordinary button loop` clicks the production
Build / Build & Play controls, not a separate tool script. Explicit
`SOURCEBROOM_REAL_VMF`, `SOURCEBROOM_REAL_STAGING`, `SOURCEBROOM_REAL_TARGET` and
optional `SOURCEBROOM_REAL_PLAY=1` opt in. Preferences are isolated. Actual
Momentum VBSP/VVIS/VRAD pass each BSP25 gate and create an identical new runtime
copy. Safe source stems preserve mode prefixes in unique staged map names;
public prefix tests are genuinely RED before this naming fix.

Owned runtime verification uses only the newly launched instance. Stock Strata
has neither the attempted `wait` nor RCON commands, so those unsuccessful private
automation attempts are retained, not counted as play acceptance. A later actual
native-window capture shows the added platform and Surf mode; its stationary
HUD eye position is64.03 units above the known platform top. No unowned window
receives input and no process is killed by name/PID. This is a spot-check, not a
whole-map playthrough; missing custom materials and independent Hammer review
remain open. Full Model344/159095, App50/2622, GL21/2159 and Render28/256542 pass;
UI66/67 has one known unrelated preference rename AccessDenied (3651/3652).
Seven Release targets build without compiler diagnostics.

## Retained native correspondence, startup parenting and external tools — A5.42

A full read-only admission audit reproduced10 movement refusals among2,439
brushes, including the reported entry; the previous25-brush sample missed them.
`polygonCacheEdits` now validates known schemas/tuples/counts/indices first and
separates exact uniform translation from correspondence. Proved translations
carry coordinate tuples, preserving order, indices and unmodified lexical spans,
including extra collinear rows. Material/UV-only changes preserve the recognized
cache without geometry certification. For other operations, complete raw-coordinate
and projected-vertex face-incidence maps must form a unique bijection before they
can replace proximity matching. Per-face cardinality/cyclic checks still apply;
partial/ambiguous cases retain the quarter-gap fallback. Intentional shape edits
regenerate imprecise known caches even on geometrically unchanged kept faces, so
a saved edited brush does not acquire a stale-cache duplication trap. Unknown,
nonfinite, malformed, geometry/reference and displacement guards remain distinct.

Public synthetic controls include coherent offsets beyond the local bound,
incoherent shape refusals but exact carries, extra collinear rows, dense-index
errors, mixed/unknown fields and concatenated numeric tokens. Full installed
original/Hammer++ audits pass2,439 move/material admissions each, whole-map
move/save/undo/redo and input preservation. The reported brush's vertex/clip/
save/reopen/further-edit/ownership/history checks pass both forms. One installed
bounds assertion used exact double equality; it now uses1e-8 for projection
roundoff, not a widened cache admission threshold. Inputs remain read-only.

Native startup tracing identified unparented update indicators/native inspectors
and first QStackedLayout pages showing before adoption. Callers now parent them
before visibility, or attach the stack before adding its first page. The regression
observer has an acting unparented-show control and sees no top-level panel during
hidden native UI construction. Owned Win32/Qt traces then show only MapWindow;
no delay/masking filter ships. Large-map latency remains about14s on this host.

Tools++ selection is independent of game/runtime/target and uses a complete
single-directory trio, known neighboring roots or an explicit directory. No
selection-time processes, map writes or preference writes. Compiler flags reset,
with Tools++-specific CPU VRAD only. Native stock defaults stay unchanged.
Owned-profile/fake-tool tests cover switching, unchanged contract/runtime, no
partial mixing, persistence and Strata header rejection. Installed actual Tools++
CPU VBSP/VVIS/VRAD compile the authored sealed ramp to repeatedly validated BSP20,
without launching a game or overwriting any runtime map. Build settings scroll.

The old full-model save failure is now diagnosed: Windows error3, generated sibling
length261, valid shorter destination. `VmfFile` adds extended native paths where
needed for status/read/create/promote/cleanup, preserving existing namespace
prefixes and refusing to reinterpret trailing-dot/space aliases. CREATE_NEW,
no-replace move, source-byte checks, backups and failed-promotion recovery remain.
A new long-parent test fails first; after the fix creation/replacement/backup/
unchanged/external-change/missing-parent controls pass. Its cleanup also needs
extended syntax: the legacy test sandbox remove_all could not delete its long
backup and initially fast-failed after all assertions passed; this is retained
in local evidence. Full Model341/341 now passes instead of339/340. Diagnostic
messages retain native error codes/path lengths without publishing file names.

Earlier failed builds/tests and the known intermittent preference rename failure
remain logged. Final UI67/67 and App50/50 pass; no preference-system fix is claimed.
This is not arbitrary authoring, independent Hammer/visual, all-map shader or
whole-map runtime acceptance. Native policy changes are operation-specific proofs,
not blanket tolerance increases or repair of original files.

## Retained normal native handle editing and large-map preflight — A5.41

`NodeHandleCommand` marks typed brush edits. `registerBrushEdits` stages copies of
requested facets, maps attribution only to the current brush, retains one original
side identity per source and allocates distinct IDs for split facets. New facets
inherit engine lightmap/smoothing attributes (also through duplication/clip
siblings). Registration dry-runs the complete contents batch against scoped
metadata views before publishing bindings/counters; a late entity failure leaves
all live and command-owned bindings and ID budgets unchanged. Generic contents
swaps remain unable to acquire side IDs. Registered side sets support collated
handle drags and stable undo/redo; retry policy is restricted to admitted typed
native commands, not global history semantics.

Known polygon caches can be regenerated for changed incidence even when the side
set is unchanged. Cache matches use quarter of the face's shortest vertex gap,
plus uniqueness, count/index and cyclic-order checks; the arbitrary 1-unit cap
was blocking the real map. Plane/geometry tolerances are unchanged. Translation
carries the original cache shape; intentional shape changes rebuild known cache
rows from the edited plane geometry. Unknown/mixed cache data and displaced,
opaque, unbound or referenced owners retain their guard paths. Negative fixtures
now exceed the quarter-gap bound; one old test's unanchored coordinate search
actually altered an earlier plane, so its cache value is explicitly quoted.

Public synthetic tests cover vertex/edge/face drags, add/remove vertex, native
lighting inheritance, cache schemas, stable save/reopen/undo/redo, collated drags,
fresh brushes and late-batch ID/alias atomicity. The actual application VertexTool
suite now runs Standard and native SourceVMF. Read-only installed opt-in probes
edit owned copies of the operator map:25/25 sampled vertex edits/save/reopen/
undo/redo for both forms, and25/25 Strata clips, including the prior refusal.

A real edited copy initially could not start compiling: 15,072 repeated
point_data warnings exhausted maxDiagnostics. SourceCapabilities now coalesces
unknown-block warnings by name, with exact count and first source location,
while scanning the complete document. Tests prove a late structural error is not
hidden and distinct findings still exhaust the explicit limit. The real edited
map then passed installed Momentum VBSP/VVIS/VRAD and BSP25 validation. Neither
original changed; no game launched. Initial genuine handle/diagnostic REDs and
all failed build/test attempts remain in local evidence.

Five actual Release targets build without compiler warning/error lines. App
2622/50 passes. Earlier full UI3469/66 passes, but final UI65/66 (3455/3458
assertions) retains three known preference rename AccessDenied failures. Full
Model337/338 (156123/156124 assertions) twice retains a saveAs failure in the
untouched native-visgroup hidden/show/remove test; its isolated run passes.
Cause not diagnosed, no skip/suppression/retry-for-green or product fix claimed. Human visual/Hammer/game
acceptance and full CSG/displacement authoring are separate.

## Automatic build setup — A5.40

`SourceBuild` adapts the model's manifest-backed Steam discovery to Qt paths and
read-only readiness diagnostics. Windows additionally reads Steam's HKCU install
path. Known CSS/Momentum content folders select a complete same-directory stock
toolset (64-bit first, complete legacy fallback); partial trios never mix. Unknown
folders keep Generic with no guessed tools/runtime. No hardcoded developer paths
or Tools++ `-cpu` argument are applied to stock tools. Optional FTESurf lookup is
via PATH, otherwise manual. Path readiness is not compatibility certification.

MapWindow supplies its actual gamePath to SourceBuildDialog. Selecting an installed
game loads that content directory's profile; explicit Auto-detect replaces the
form without running/saving. Existing QSettings remain in SourceBroom/SourceBuild;
SHA-256 keys of normalized/canonical content paths isolate per-game profiles.
Legacy single profiles migrate only on matching game paths and retain Generic
when no target was saved. Opening/detecting is read-only; Build persists overrides.
Backend start and UI buttons share the same path checks; staging/preflight/fresh
BSP checks and all native save/edit admission policies remain intact.

New owned-INI/temporary-install tests cover Unicode/spaced Steam libraries,
complete/partial/fallback toolsets, Generic and missing inputs, legacy/profile
isolation, real MapWindow game-context routing and read-only UI detection, plus
an autodetected fake-trio build through the production staging pipeline. Final
focus838/3, full UI3469/66 and App2445/50 pass; four actual MSVC targets build with
zero compiler warning/error lines. Earlier full UI64/65 reproduced the existing
Unicode preference-rename AccessDenied issue; preserved, not fixed or suppressed.
Installed stock CSS20 and Momentum25 independently compile the authored starter
via the production backend. Input unchanged, output/logs only in owned staging;
no runtime launched and no game asset/compiler bundled. Human/Hammer acceptance
and all earlier editing/rendering limits remain separate.

## Imprecise polygon caches and entity hidden solids — A5.39

Measured (`a538_cache_deviation.py`, `a539_deviation_shape.py`): 6,993 of 41,245
corpus brushes have a cached vertex more than 1e-6 from every plane-derived
vertex; 99.4% keep the per-face vertex count and 99.2% deviate by less than a
quarter of the shortest vertex gap (median 0.08% of it). `polygonCacheEdits`
matches each row within `max(1e-6, min(1, gap / 4))` of the face's own
plane-derived ring, so no row can be near two vertices; count, bijection and
cyclic checks are unchanged. When in-place correspondence holds and every vertex
moved by one offset (within 1e-9), changed coordinates are written as cached
value + offset. Any other motion writes an imprecise row's whole plane vertex:
review found that keeping its unchanged axes raw could leave the row off a
rotated sloped plane (reproduced as a rotate test, then fixed). Exact rows keep
the old per-axis patch. Rewrites (clip, mirror) regenerate from the planes, and faces
they leave untouched keep their admitted rows.

`geometryProblem` treated any entity child block other than solid/editor/
connections as an unknown attachment, refusing geometry edits map-wide; four
owner maps hold 372 `hidden { solid }` blocks in brush entities. A hidden block
whose children are all solids is now accepted.

Tests: a cube with one cached corner 0.02 off its plane moves (the point is
carried to 68.02, not snapped to 68), rotates and clips, then reopens and edits
again; 0.9 and 1.5 unit offsets on a 64 cube and 0.4/0.6 on a 2-unit cube show
both bounds; an entity hidden solid no longer blocks a world move/clip, while
other hidden content still refuses. Five existing "invalid cache" fixtures used
a 1-unit offset (one, via an unanchored search, really a 0.01 offset); they now
use 9 units. The real-map probe now requires the brush to be selected and to
move: A5.38's "22 accepted a move" were hidden brushes that could not be
selected, so an empty selection had trivially "moved". One VMF run hit "Cannot
exclusively create VMF temporary file" in three unrelated save tests; they
passed when rerun and in the final runs.

VMF tests (120 cases, 24596 assertions) and full
Model335/App50/GL21/Render28 pass, UI64; seven targets build
with zero compiler diagnostics. Real maps: 724 clips on 33 of the owner's 38
maps saved, reopened and edited again (A5.38: 634 on 31); originals unchanged.

## Retained clip and mirror with rewritten polygon caches — A5.38

Strata `point_data` and Hammer++ `vertices_plus` were patchable only in place, so
any change to a cached brush's sides, incidence or winding refused. Measured on
the owner's 38 maps (261,351 sides, all cached): every ring winds like its plane
points, numpts is always the first point_data row, and 99.98% of point_data rings
start at plane point 0 (`artifacts/full-source/a538_cache_conventions.py`).

`polygonCacheEdits` takes an optional `PolygonCacheRewrite`. When in-place
correspondence fails because a side was added or removed (clip, Both) or the
winding reversed (mirror), the old rows are still validated against the old
geometry, then each surviving face whose ring or plane points changed has its
rows removed and regenerated by `polygonCacheRows` from that face: wound like the
written plane, rotated to plane point 0 when it is a vertex. Other incidence
changes keep the in-place refusal. A rewrite needs every side cached in one
schema; fresh cut sides then get a block of that schema in `freshSideText`.
`ownershipPolygonBlocks` validates in the same mode, and `validateClipOwner` now
computes the cache allowance for clipping and refuses partial or mixed sources
before any identity is allocated. The topology opaque check runs after cache
validation with that allowance; displacements still refuse.

Tests: a cube cached on every side in both schemas, clipped (axis and corner
cuts), Both-clipped, mirrored about x=0 and about its centre, then clipped again,
with every resulting cache checked independently against its face polygon,
winding, numpts position and start point; untouched faces keep their bytes;
save, strict reopen, a further edit, exact Undo/Redo. Partial and mixed caches
refuse clip, Both and mirror without changing history, bindings or the next
allocated IDs. The reproduce-first run refused all 8 operations on A5.37 code.
A mutant writing reversed rings passes reopen and re-edit (SourceBroom accepts
either winding) and fails only the winding-convention check, 116 times.

Review found that a centred mirror (the UI default) kept old rows on faces that
map onto themselves while their plane points were reordered, breaking the start
convention; reproduced (6 failures), fixed by also comparing plane points. It
also noted the rewrite applied to every content edit; it is now limited to the
two tested cases.

Real maps: hidden opt-in `VmfMap cached brush clipping installed opt-in`
(SOURCEBROOM_CLIP_INPUT) clips up to 25 world brushes through their centres,
checks caches, saves, reopens and moves them. 31 of 38 maps pass (634 clips);
three are the known strict-load refusals, one has no top-level cached brushes,
three refuse every sample (mostly unknown entity attachments, then hidden solids
and imprecise caches).
Of 153 sampled refusals, 85 were caches that do not match their planes within
1e-6; 63 of those 85 brushes also refused a plain move and 22 accepted one,
not yet explained (BACKLOG).

The VMF tests (117 cases, 24132 assertions) and full
Model332/App50/GL21/Render28 pass; UI 63/64 fails only the known
untouched QPreferenceStore rename. Seven targets build with zero compiler
diagnostics. On 31 of the owner's 38 maps, 634 real brushes were
clipped, saved, reopened and edited again; every original is unchanged.

## Retained mixed-power displacement position seams — A5.37

`planSewAcrossPowers` links two meshes of different power when a full base edge
of each matches: every sample of the finer edge is compared with the coarser
edge's base, linearly interpolated at the exact power-of-two ratio, within
TransformEpsilon in either orientation. A second matching edge pair is reported
as ambiguous. Equal powers still go through `planSew`; `planSew`, `sewWith` and
the two-mesh same-power delegation are unchanged, so the strict instance pair
API still refuses different powers.

`SewBatchPlan` replaces the fixed per-mesh stride with prefix offsets (`starts`)
so global sample IDs work for mixed grid sizes, and keeps each planned edge pair
in one orientation. Only coincident samples (every ratio-th fine sample) join
union-find groups. Fine-only samples join none, so the finiteness guard moved
from groups to every planned edge sample. The 64-mesh cap, one partner per face
edge, connectivity and the group base-diameter guard are unchanged.

`sewContactsAreSewn` then refuses T-junctions and partial edges. A selected
boundary sample lying on another selected mesh's straight base edge (within
TransformEpsilon) must be grouped with that mesh or be a finer-only sample of
their planned edge; otherwise the selection refuses if either side there could
move: the sample itself, or the knot it touches (both ends of the touched segment
when it falls between knots). Samples in a group or planned edge count as able to
move even when their group will not change, so the refusal is conservative
(BACKLOG).
Before this check a long power-3 face beside two power-2 faces was admitted and
the sew opened a 4-unit crack; a finer face along part of a coarser edge opened
a 1-unit crack. Both are now tests that failed on the unfixed planner.

The executor solves groups as in A5.36 (one sorted mean of original positions),
then places each fine-only sample with `sewEdgePosition` on the solved coarse
knots. All targets are collected before any offset is written; copies are staged
and rebuilt, then every target, every group and every full edge curve is checked
against the rebuilt positions before the nothrow assignments. A later world-bound
failure leaves all inputs unchanged (tested with a power-6 mesh whose box is too
small for the mean).

Tests: the old batch mixed-power refusal fixture became the positive red case
(12 assertions, 11 passed, against A5.36; green after). New cases cover analytic
edge curves for powers 2/3, 2/6 and 3/5 in both frames and selection orders with
a native save/reopen; three- and four-face 2/3/4/6 corners against an
independently computed position for every sample; and refusals after an acting
full-table control for partial and aliased power-3 offsets, ambiguous overlap,
disconnected, non-manifold and tolerance-chained input. Power-3 fixtures need
9-wide rows: a relabelled 5-wide fixture throws in `read` and never reaches sew.
A mutant that ignores a second mixed-power edge match fails only the pair-level
ambiguity check; the batch refusal beside it passes anyway (over-partnered edge).

Focused core (21 cases, 35537 assertions) and the native inspector (410
assertions) pass; full Model330/UI64/App50/GL21/Render28 pass. Seven targets
build with zero compiler diagnostics. All source hunks lie in the sew planner
(`planSewTogether`, new `sewContactsAreSewn`) and `sewTogether`; `read`,
`rebuild`, the transforms and `editsFrom` are untouched, so A5.36's proof that
those regions match A5.31, and the corpus evidence resting on it, carries without
a rerun.

## Retained connected displacement position-seam batches — A5.36

The existing facade now accepts a connected set of2..64 supported same-power
native displacement faces, retaining the two-face executor. The cap bounds UI
pair planning; it is not a Source branch limit or performance claim. Full BASE
edges still match all samples within TransformEpsilon, including reverse order.
A separate ambiguity result distinguishes an absent edge from overlapping
matches. Duplicate/null inputs, multiple selected partners per edge, disconnected
sets, mixed powers, protected data and a tolerance-chained wider corner refuse.

Equivalent boundary samples form groups before any edit. Each changed group uses
ONE mean of ORIGINAL world coordinates; sorted components make selection order
irrelevant, with std::midpoint for two-member groups. Only actual offset deltas
initialize absent tables. Copies rebuild and verify seam positions before all
nothrow assignments; the multi-face executor also checks the common target.
Later world-bound/numeric failure leaves every original
unchanged. Distance/alpha/directions, base UV/triangles/IDs and unknown data stay;
no normal weld, neighbor generation, mixed-power resampling or topology authoring.

Map preflights the whole batch through the existing content-swap path as one
non-collating command. The inspector keeps existing pressed-generation/backend/
selection invalidation and read-only guards. Save As/reopen uses the unchanged
native serializer, not a new export format. Object fields before public remain
identical to A5.31; only static members/methods are added.

Tests-only OLD-production runtime199 has198 acting controls and ONE desired
connected-three eligibility failure; build0. The EXACT SAME inspector test SHA
then passes281 before formatting; after whitespace-only array formatting, current
inspector281 still passes, including pair ACT/Undo, three/four junctions, one
command, stale eligible selection, Save As/reopen and read-only refusal. Original
red/green test bytes are retained. No compile/stale/silence credit.

Focused core2888/13 passes, including six new cases plus old pair controls:
selection order, no-op/unchanged mean member, lexical native reopen, rejected
seam graphs,64-mesh strip ACT/65-cap refusal, maximum65 grids and later THIRD
world-box failure. First core2644/2639pass/5fail were OWN bad new checks/fixture:
four expected a table for original8 already at mean8; one one-component vec was
not a uniform scale. Corrected independent expectations/explicitXYZ scale; product
unchanged, no feature-red credit. Earlier own shadow warning was renamed, not
suppressed; LSP caught own unsupported vec+= before compilation.

Current full Model322/App50/GL21/Render28 pass; UI63/64 only known untouched
QPreferenceStore Unicode rename AccessDenied, no skip/fix/retry. Seven actual
builds0 compiler diagnostics on six held fingerprints. Changed-range format,
explicit LSP and complete direct parent review are not independent/clean-LSP/tidy
or human/Hammer. Current LastTest records, not stale LastTestsFailed, classify it.
Whole VmfDocument/File/Scene plus SourceDisplacement read, derived rebuild and
transform/native-edit-serializer suffix match A5.31 after SOURCE checkout-EOL
comparison only; the whole displacement file DOES change. Retain corpus38/
strict35same3reasons/preview38 without rerun/re-date. Original hashes/installed
loader/whole-kit checks are separate fresh delivery boundaries. No new shader/
GPU layout; A5.35 RGB proof is retained. Full native Source work continues.

## Retained bounded static RGB material modulation — A5.35

$color/$color2 were admitted but OMITTED in preview. Known basic preview shaders
now parse three finite normalized literals (optional[]) or byte-scale{} triples,
componentwise multiply, default white. Strict/default/unknown shader guards stay
unchanged. Duplicate/empty/malformed/HDR and nonwhite per-pixel tint coupling refuse.
Scalar exactly1 preserves the legacy neutral base-image omission, not arbitrary
scalar/native semantic parity. Full regression caught that old contract; production
fixed without rewriting its untouched test. Source image paths/permissions unchanged.

RGB travels in Source hints, raw pixels/average/budget/alpha/geometry/layout/native
writes unchanged. Common host resets white for ordinary/Q2/raw/null/disabled hints.
Shared materialColor multiplies only RGB before brightness/overlays/grid decisions;
Face does so after layer mixing. RGB-only sampling before cutoff does NOT alter its
raw alpha; cutout/opacity/fade controls act. Six actual production callers use the
five known fragment configurations. Incomplete LSP background references were
supplemented with actual caller reads. No new vertex bytes or GPU resources.

Default-schema-only build0/runtime289:228 controls pass,60 desiredRGB failures plus
ONE own incorrect UnknownShader-accepted control. Corrected to existing refusal,
not an admission change; no credit for bad control. Parser/loader then pass focused
controls. With RGB metadata but OLD shared host/stages, GPU3847:3788 controls pass,
59 desired RGB pixel failures only. Final SAME test SHA3847/1pass, five configurations
and real holder/VBO/Face masked terrain (SYNTHETIC shared Vertex values, not actual
native mesh/cache). The five fragment arms separately use a fixture vertex stage/
client arrays, not five whole production pipelines. No inactive-uniform/compile/
silence/abort credit.

Initial full Model315/316 exposed only2 legacy scalar1 checks. After production
compatibility fix, A5.35 Model316/UI64/App50/GL21/Render28 match actual Passed
records/zeroFailed, seven builds0 compiler diagnostics on12 held code fingerprints.
GPU host/stages/test unchanged after parser-only compatibility fix, reuse3847 result
without rerun/re-date. Explicit LSP/direct parent review, not independent/tidy clean.
Native source/corpus evidence retained unchanged, original38SHA checked at delivery.
Public SDK headers consulted for behavior only; no implementation copied/bundled.
No full gamma/HDR/branch/shader/Hammer/new owner acceptance. Full Source continues.

## Retained standard terrain blend-modulation masks — A5.34

TerrainBlendPreview + WorldVertexTransition alone admits one scalar safe mounted
$blendmodulatetexture. Default/Strict/BaseTexturePreview stay strict. Existing final
Patch validation handles the field; empty/duplicate/block/path cases still refuse.
A mask also validates $selfillum and refuses enabled illumination rather than
pretending the different shader route is equivalent. Transforms/proxies/masked
blending remain guarded. No parser/save/edit authority or vertex layout changes.

Texture owns a flat loaded third data image only with Source hints and a secondary
color layer. Readiness/upload/drop/move include all three; mask opacity policy stays
opaque data even when color-layer alpha policy changes. Primary/secondary/mask share
the existing <=256MiB retained-byte ceiling. A failed third demand releases staged
loaded children; no new catalog scan, cache or authority is added.

Face-only binding validates linked mask uniforms before GL mutation, binds sampler2
only for a ready mask, then restores prior unit1/unit2 bindings and caller active
unit. Following ordinary/two-only/disabled paths reset flags. The Face fragment
remaps the clamped vertex weight with red half-width/green center and smooth Hermite
interpolation at shared UV0, including the grid decision sample. A zero-width
interval is a deterministic hard edge, lower at equality, not undefined smoothstep.
Public SDK behavior was consulted read-only; no SDK implementation was copied or
bundled. This is basic preview, not branch/DX/gamma/full-shader equivalence.

Actual tests-only parser baseline:26 assertions,23 acting controls,3 desired runtime
admission failures. With storage/loading but OLD helper/stages, the real GPU test
has3587 assertions:3459 controls pass,128 desired mask RGB/fade failures. Final
wiring passes the SAME compiled test SHA,3587/1, including spatial masks, B/alpha
independence, endpoint/interior/fade and following-state/unit cleanup. Full
Model315/UI64/App50/GL21/Render28 pass, seven actual target builds0 compiler
diagnostics, eleven held code fingerprints. Complete direct parent review and LSP
inspection are not independent/clean-LSP/tidy/human/Hammer acceptance.

Evidence correction: historical "native packed GPU" shorthand uses SYNTHETIC values
of the shared cache Vertex TYPE +actual production holder/VBO/Face shaders. It does
NOT obtain those values from an actual native mesh/cache instance. Separate native
CPU/cache/history and actual BrushRenderer upload141 controls remain separate.
VMF native source is unchanged A5.33 (existing checkout CRLF differs from Git LF);
retain its exact A5.31 normalized-source-body/corpus proof, not fresh corpus runs.
Never normalize original assets or evidence bytes to make a hash pass.

Own setup failures are retained, not product RED: --no-tests is a CTest option, not
Catch's; hidden GPU cases need their named direct entrypoint; Qt bin PATH is needed
for POSTBUILD discovery (0xc0000135 was not fixture-rm failure); the app target is
TbAppLibTest. Capture byte-valued logs as bytes, print ASCII summaries. Source image
paths are materials-relative, not automatically prefix-stripped. Fixture text writes
CRLF, so preservation compares ACTUAL pre-demand bytes. CTest leaves old
LastTestsFailed.log even after success: current LastTest has315/64/50/21/28 Passed
and zero Failed, not the stale earlier records. No skips/fixes/retries for green.
Small owner/matching-game comparison remains pending; full Source work continues.

## Retained bounded native displacement position seams — A5.33

Pure planner matches exactly one full same-power base edge, all corresponding
samples within existing TransformEpsilon1e-6, including reversed ordering. Native
offset edit/absent-init eligibility is mandatory; no nearest/disconnected guesses.
Sew stages both values, uses std::midpoint per component, updates only needed edge
offsets, initializes absent rows only after finding a changed seam, rebuilds once
each and verifies representability. Two assignments statically require nothrow.
Already-close seams are exact lexical/history no-ops, no new zero tables.

The Map facade filters native selected faces, preflights one non-collating content
swap, preserving unknown data/IDs and normal command/history/save contracts.
Source reader and preserving serializer bodies are byte-identical to A5.31;
new methods use the existing XYZ-offset representation, not new raw formats.
UI generation/pressed intent and synchronous notification protect deferred refresh;
new button starts disabled. Inspector construction does not initially refresh:
tests attach observers BEFORE selecting, exercising the real notification route.
Do not mislabel a missed test notification as a backend refusal or suppress it.

Tests-only missing-button runtime RED follows120 acting legacy/native movement/
height controls; consumers compile0. Final Model177/2 and actual inspector170/1,
full Model314/App50 pass. Earlier UI64 passed; latest full UI63/64 retains only
the known untouched preference245 Unicode-fixture rename. No skip/suppression or
fix. Current builds have zero compiler diagnostics on eight fingerprints. Own temporary vector += was corrected to vm value addition
before the first build; own test local-count shadow warning was renamed, not
suppressed. Raw failure logs retained. Default-disabled and real notification-order
checks replace an unsafe default-enabled assumption, not a hidden test toggle.
For failure classification, normalize CRCRLF empty records and inspect actual FAILED
source lines: a prefix search for Testing: QPreferenceStore also matches a different
successful case. Preserve raw logs; wrapper assertions are not feature evidence.

Direct parent review/format/diff-check is not independent or clean-LSP/tidy.
Retain A531corpus38/35same3/38 on exact unchanged bodies and A527GPU boundaries,
not new runs/equivalence. No performance, smooth-normal/neighbor metadata, general
sculpt/power, arbitrary compiler or human/Hammer/full Source acceptance. Owner
check remains pending in lextest.

## Retained active3D camera draft capture — A5.32

UI-only NativeCameraCapture carries owned eye/look values, no native IDs/scope.
The owning MapWindow uses currentMapViewBase's existing current/fallback policy,
requires perspective projection and converts eye/direction to double before a
64-unit absolute target addition. Inspector/MapInspector forward the optional
provider after QWidget parent, preserving current constructor call forms.

NativeCameraEditor reads only into draft/modified-field flags; no native dispatch,
viewport movement or active-camera change. Existing pure navigable admission and
row-revision checks reject invalid/stale provider results; press/read cancels old
pending write intent. Explicit Add/Apply retains existing scoped requests/history.
Absent-provider, 2D and guarded modes refuse without replacing fields. No FOV/roll import.

Tests-only Root UI RED follows35 acting camera/history/view/input assertions:
assertion36 fails on missing capture. Consumer build0, not a compile-failure RED.
Final native-camera UI175/3, full UI64/App50 pass. Actual Qt focus-route simulation
checks owned3D and2D providers, explicit Apply/Undo, draft-only/count/redo/view
preservation, pending-write cancellation and invalid/no-provider/guarded modes.
This is not a human focus/appearance or all-layout check. The preference rename
passed this run; its measured intermittent failure remains open, no fix claimed.
Nine compiled UI-only fingerprints, changed-range format and direct parent review
are not independent/clean-LSP/tidy/human/Hammer. Core reader/serializer, shader and
flags unchanged: retain A531 Model312/corpus38/35+same3/38 and A527 GPU boundaries,
not re-dated. Owner check pending in lextest; full Source support continues.

## Retained native displacement XYZ offsets — A5.31

SourceDisplacement owns finite native offsets and original vector-row bindings.
Complete rows authorize setters; absence is recorded separately from empty/partial
presence. Explicit zero initialization alone admits an absent table, stays bounded
at the existing65x65 maximum and is a separate production history boundary.
Private values/rebuild rollback, provenance/row equality and world bounds protect
surgery. Vector authoring composes with the existing admitted base frame without
loosening direction/offset-normal, affine, topology or geometry-ID policies.

Eye/metadata/camera paths are unchanged. Face inspector offset drafts are independent
of distance/alpha. Synchronous selection/backend notifications invalidate and disable
new actions before deferred refresh; pressed generation/row/XYZ/button identity
freeze. Production Map content swaps provide undo/redo/Save As/reopen, not a raw
entry-index edit. Preview, no selection/plain face, invalid indices/nonfinite or
out-of-world edits refuse; no-op/refusal retains pending redo and source bytes.

Tests-only actual inspector RED occurs after64 acting legacy assertions: the
assertion65 fails on the missing offset Apply; consumers compile0. Separate runtime alias
regressions expose unsafe alpha/offset typed authority for case-variant names.
Case aliases now preserve import/save and independent distance edits but deny
initialization/typed authoring. This is NOT general case-insensitive VMF support.

Own initial alpha+offset structural initialization tried two appends at one parent;
the production emitter correctly refused overlap. Accumulate both tables into one
append, preserving existing alpha-only output; do not weaken the emitter. Own UI
test later needed its direct Map_Brushes include; that compile failure is not RED
feature evidence. Failed raw logs are retained, no test switch or skip.

Offset Model449/3 and actual inspector116/1 pass; all six related model cases total
1153 assertions. Full Model312/App50 pass. UI63/64 retains the untouched known
QPreferenceStore Unicode-fixture rename, now observed at its existing379 site;
A530 isolated evidence is retained, not rerun/re-dated. Five current targets build0
without compiler diagnostics on nine fingerprints. Fresh production-checker
corpus38/35+same3 reasons/38, acting generic edit probes38/35/38 and all original
hashes pass. Direct parent review is not independent/clean-LSP/tidy/human/Hammer.
Existing renderer/GPU results remain retained A527 boundaries, not new equivalence.
Arbitrary deformation compiler validity and sculpt/sew/new/power/normal edits are
not established; owner check remains pending in lextest.

## Retained scoped LIVE native cameras — A5.30

NativeCameras is VmfScene-owned and independent of source-entry/geometry IDs.
Private owned scope/opaque handles, complete expected state+revision and an
internal controller incarnation guard requests/replay. Preflight is pure and
bounded: new handles stage locally, first publication owns the serial interval,
undo never reuses it, revision stays monotonic. Strong activation distinguishes
absent field, -1 and a retained camera handle. Selecting a newly created record
uses its published handle in a later command. No reordering; append only, with
explicit clear/retarget for a removed active record and ordinal remapping when
an earlier record is deleted. No-op/refusal/undo preserve exact source bytes.

Known controller/position/look shapes alone author; unknown/repeated/case-variant/
partial/malformed data protects all camera edits but not independent entity edits.
Reuse existing SourceEditorCamera::navigable admission (including finite squared
norm); do not silently claim all mathematical extreme/tiny vectors are supported.
Classic-locale max_digits10 fields, bounded records/scalars and pure value/tree
edits compose with cordons/generated roots without consuming geometry IDs.
Scene preview/version gates and normal production Map command/history/save remain.

The LIVE Map inspector freezes pressed scope/row/field intent, checks generation
on release and binds pending intent to its specific button. UI drafts do not edit
metadata until an explicit action. Preview/unsupported/non-native modes deny all
buttons; saved Source Tools stays saved/read-only. No automatic capture, viewport
motion or projection/FOV change. Existing unchanged bytes survive Save As/reopen/
repeat save; no-op/refusal preserves pending redo.

Actual protected read-only prototype consumers build0 with no diagnostics. Scene
8/9, production history6/7 and Root UI6/7 runtime RED follow acting legacy entity/
reader controls. The missing writer/panel is not a compile failure or test toggle;
prototype source/fingerprints retained. Final new Model262/live UI136 pass;
full Model309/App50 pass and UI63/64 retains the known untouched QPreferenceStore
Windows Unicode-fixture rename failure, also isolated. No skip or unrelated fix.
Actual five-target build0 has zero compiler warning/error lines. Fresh current
production checker document38/strict35+same3 reasons/preview38 has acting generic
value-edit probes38/35/38; all original SHA unchanged. This is not external-camera
CRUD/Hammer acceptance. Renderer/GPU evidence remains retained A5.27, not re-dated.

Own UI parser initially extracted into by-value vm.x/y/z; indexed references fix
that compile error. A later linker OOM was system commit pressure: only a freshly
verified current-host child auxiliary clangd was stopped, never peer/game/owner
processes, with no compiler flag weakening. For Windows orchestration capture
subprocess logs as BYTES and ASCII-escape console summaries: default cp1252 can
fail both stdout decoding and later diagnostic printing. Preserve raw CTest logs;
neither wrapper exception counts as feature RED or erases a real test failure.
Seventeen compiled fingerprints and complete direct parent review are not clean
LSP/tidy, independent, all-layout or new human/Hammer acceptance.

## Retained direct saved SourceTools access — A5.29

The Run menu's Source Tools (Saved VMF) entry requires a persistent native VMF,
not editable-scene authority. Controller repeats the guard and NEVER calls save,
build or launch. Add ONLY its exact action path to readOnlyVmfActionAllowed, not
the Run prefix: Compile/Launch remain denied. Reuse direct-child dialogs by their
immutable saved path; a different Save As path does not discard an old review.
Both this entry and SourceBuildDialog use the same typed MapWindow eye/pose
handlers; navigation has no new metadata/history/native-write authority.

SourceTools receives the existing saved build target (default Generic/unknown).
Its explicit local combo replaces duplicated stored target state. The same BSP
header/version validators apply. Changing target invalidates the immutable plan
and approval, invalid no-selection disables discovery, and no build settings are
saved. Metadata remains independent of optional BSP contract and pack consent.

Actual tests-only RED: Tools115/116 (new selector absent), corrected Root18/22
(four missing-action checks across normal/readonly and new native/non-native).
First native-new fixture lacked its required starter; an OWN binary starter fixes
only the oracle. Initial Qt PATH failure was Catch discovery0xc0000135, not RED.
First implemented Root53/54 exposed the missing exact readonly whitelist; only
that path was added. Tools132 and native Qt clicked-through Root75 now pass,
including unchanged unsaved scene/modification count/original binary bytes.

Final actual product/UI build has zero compiler warning/error lines; own test
path-shadow warning was renamed, not suppressed. Full regular UI61/61 passes.
This suite's EXISTING contract is QT_QPA_PLATFORM=offscreen with configured Qt bin
on PATH and source cwd. Omitting offscreen made the existing shown-visgroup test
try native shader lookup; its test target copies images, not shader resources,
so kdl::with_istream failed. Exact A5.28 working invocation was recovered; no
product fix or claim of intermittent preferences repair. Keep failed logs and
distinguish this from opt-in native GPU tests/whole-kit native smoke evidence.

Eight compiled code fingerprints, changed-range UTF8 format/diff and complete
direct parent review are not independent, clean-tidy, human/Hammer or all-layout
proof. App50 (A5.28), Model299/Render28/GL21/GPU2693 (A5.27) and native corpus
controls (A5.26) are retained unchanged-boundary evidence, not re-dated runs.
No full native camera authoring/persistence or complete Source support claim.

## Retained saved camera eye-and-look navigation — A5.28

New Go to camera view is separate from legacy eye-only navigation. Saved-file
SourceTools metadata emits eye+unit direction, forwarded through SourceBuildDialog
to MapWindow. Existing finite/nondegenerate snapshot and ±1e6 eye safety guard
remain. Scale/normalize the double delta before casting to float; nearby large
eyes or tiny valid look vectors cannot collapse from float-coordinate subtraction.
No metadata/model/history/native-file writes, active-camera/projection/FOV/zoom
import or read-only-preview compile authority.

Use the existing moveCameraToPosition chain with optional default-nullopt heading
through the five overrides. Only perspective orientation changes; orthographic
orientation and legacy calls keep their behavior. Perspective applies normalized
heading/world-up before the existing position tween, avoiding opposite-heading
interpolation through zero. Existing same-type animation replacement remains,
not a new animation framework or general cancellation-policy repair.

Actual default/proto-only UI controls: Tools78/80, two missing-new-button failures
while old eye navigation/forwarding act. Actual MapWindow19/22: eye moves but two
requested headings fail; the third failure was a WRONG original-file oracle:
TestEnvironment::createFile uses text-mode ostream, making CRLF on Windows while
the expected string was LF. Source verified; fixture now explicitly binary like
existing native tests. That was not native file corruption. Failed logs remain.

After wiring, Tools118 and actual MapWindow26 assertions pass, including safe/
unsafe/degenerate/nonfinite/large-close/tiny/vertical data, legacy eye behavior,
opposite/vertical camera, pending tween replacement and unchanged native/file
bytes/modification count. Qt dialog forwarding and concrete root API are tested
arms; the final simple MapWindow callback is direct-source reviewed, not a single
clicked-through full GUI/Hammer proof. Current full UI60/App50 pass; two actual
product/UI build targets have zero compiler warning/error lines, same18 code
fingerprints/UTF8 changed-range format/diff0 and complete direct parent review.
LSP returned another checkout's navigation location; current inspected source was
reread, not that path trusted/edited. No independent/clean-tidy/human claim.

A5.27 Model299/Render28/GL21/GPU2693 and A5.26 VMF38/35+same3/38 remain unchanged
boundaries, not rerun/re-dated. Existing preference issue remains unproven fixed.
Portable deployment and small owner 3D-view check are separate. Full native camera
authoring, camera persistence and complete Source support remain unimplemented.

## Retained explicit translucent material opacity — A5.27

Admit finite scalar `$alpha`0..1 only on supported basic preview shaders with
explicit translucency and no alpha test/terrain layers. Strict/default policy,
nontranslucent/cutout/terrain/block/proxy/duplicate/invalid refusals remain. Zero
is opacity, not alphatestreference0 or stored terrain weight. Public SDK constant
modulation blending was read as a behavioral reference; no SDK source copied.

Opacity defaults to1 in SourceMaterialInfo/SourceEmbeddedDefaults and travels
with demanded brush AND prop pixels/Patch inheritance. No catalog read/new image
bytes/budget/geometry/native-file permission. Existing common material uniforms
set it per draw, including null/plain reset; untextured Face/Patch draws disable
only this multiplier without changing legacy cutout rules. Shared fragment logic
multiplies it after the existing raw cutoff/mask rule and before editor fade.

Actual defaulted-schema-only partial build: Model64/81 (17 scalar-admission
failures while ordinary translucent controls act). Synthetic shared Vertex type ->
production holder -> VBO GL arm:2661/2693, precisely32 new red/blue pixel failures
for ignored0/.25, while factor1 and all prior controls pass. Source/parser/loader/
binding/shader semantics were withheld. First compile used a value adaptor that
copies move-only Texture; borrowing value()const& fixed only the test API, not
KdLib. Initial Qt offscreen plugin could not create GL context (1/2, process42):
infrastructure, NOT product RED. Native GPU requires QT_QPA_PLATFORM=windows and
QT_OPENGL=desktop here; CPU suites use offscreen. Failed attempts remain retained.

After wiring, material136, strengthened brush/prop10224 and the same packed real
GPU2693 pass. All13 C++/shader paths match compiled fingerprints and changed-range
UTF8/diff checks. Actual seven-target build has zero compiler warning/error lines;
full Model299/UI59/App50/Render28/GL21 pass. Complete direct parent review is not
independent review, a clean-tidy assertion or new human/Hammer acceptance. Existing
Windows preference issue is not established fixed. Standalone upload141 and A5.26
VMF document38/strict35+same3/preview38 are retained unchanged-boundary evidence,
not newly run/re-dated A5.27 claims; no VMF reader/save files changed. Current
checker relink bytes differ, so do not call that an identical binary.

Portable/current-source installation and owner view checks are separate. Keep the
whole A5.26 and owner-confirmed A5.25 recovery kits; full Source support continues.

## Retained explicit absent displacement alpha tables — A5.26

SourceDisplacement records immutable absence of the native `alphas` member and
separate explicit-initialization intent. Only an originally absent, unbound,
zero-valued table can initialize. Present empty/partial/unknown payload is not
repaired. The structural-emitter overload appends only this table beneath the
original dispinfo; value-only emission refuses to discard structural intent.
Original numeric/row provenance, frames, geometry and opaque/reference guards
remain. Reopened authored rows use the ordinary bound-value path.

Map/Qt expose an explicit Initialize action; distance and scalar alpha actions
stay independent. The existing same-node swap/transaction collation ignores
command labels, and MapFixture normally disables it while the real UI enables
it. A stored optional-default-true collatable flag now lets initialization opt
out in BOTH directions without global history/time/name policy. Acted controls
show distance -> init -> TWO normally collated scalar edits, then separate undo
and exact redo; the real UI also verifies the button returns after undo.

Partial native-sink wiring produced Core80 passes, Map54/55 and UI45/47. Wiring
the existing structural vector advanced Map72/73 and UI61/62. The latter UI failure
exposed real collation; the Map clone-positive oracle was invalid: existing
validateDuplication explicitly refuses displacement attachments. Its corrected
control proves ordinary native clone works and displacement clone refuses before
AND after initialization, with no authority widening. Initialization/translation/
save/reopen/history now pass. Failed green-named attempt logs remain failures.
An incorrect Core regex selected no tests; the wrapper caught it, then exact
source-read title plus --no-tests=error ran Core80. No pass is credited to silence.

Final focused Core80/Map124/UI64 pass, actual seven-target build has no compiler
warning/error lines, full Model298/UI59/App50/Render28/GL21 pass. All15 code paths
match compiled fingerprints/changed-range UTF8 format and complete direct parent
review; no independent-review/clean-tidy claim. A5.25 upload141/GPU2597 remain
unchanged-boundary evidence, not newly measured A5.26 results. Original/corpus
writes and displacement duplication/topology are not enabled. Package evidence
and owner/Hammer acceptance are separate; the new control is pending in lextest.

## Retained brush vertex producer/consumer boundary — A5.25

The owner observed an unusable scattered-vertex view in A5.24. The cache had
P3/N/UV0/UV1 (36bytes), but BrushVertexArray still used P3NT2 (32bytes), and
BrushRenderer's memcpy counted destination bytes. Thus each later vertex was
misaligned/truncated even though native geometry and the cache itself were valid.
The previous native GPU test used client arrays and did not exercise this copy/
holder/upload path; normal renderer tests mostly asserted draw commands.

BrushVertexArray now aliases BrushRendererBrushCache::Vertex, making holder
allocation and GL attribute stride share one definition. Production std::copy
replaces the unchecked raw memcpy, so incompatible future types fail to compile.
Existing array tests explicitly initialize ordinary terrain weight0. No parser,
source mutation, native edit/save capability, shader or tolerance change.

New production BrushRenderer checks capture actual vertex upload and pointer
stride, compare all24 cube vertices' position/normal/UV/weight, and require a draw.
A small extension of the existing native GPU case uses the real packed holder/
VboManager and checks extent/green blend at four pixels. Both actual pre-fix logs
show32==36 and corrupt attributes/missing pixels; they then hit a separate test
VBO-lifetime cleanup contract, so no clean RED counts are invented. Bounds probing
was made nonfatal/safe and pending VBOs explicitly freed after holder destruction.
After the production fix, upload141 and GPU2597 assertions pass with normal exit0.
The actual supplied VMF copy strictly loads; original/copy hashes remain unchanged.
The owner confirmed the A5.25 same-map geometry/edges view works. This actual
observation, not the automated controls, confirms that view only; other editing,
maps/performance and Hammer checks remain unconfirmed. Do not ship A5.24 as a
safe fallback.

## Retained basic WorldVertexTransition preview — A5.24

TerrainBlendPreview is a separate opt-in material mode. Only brush loadTexture
uses it: default Strict and BaseTexturePreview still reject WorldVertexTransition.
The final Patch-resolved material requires one safe base path per layer, preserving
existing block/feature/alpha validation. Missing/repeated/unsafe second images,
blend modulation, independent transforms and proxies remain unsupported. Optional
bump/detail/specular parameters are omitted by preview, not rendered.

Both VTFs share the caller's retained-byte allowance, capped at256MiB; the second
receives only the bytes left after the first. Texture privately owns at most one
loaded, unnested child through upload/drop, exposes only const observation, and
keeps Source render hints. Ready requires both images; neither image is a new
independent catalog resource. Ordinary single-image behavior remains covered.

The real brush VertexSpec adds a fixed-function UV1 scalar: ordinary vertices0,
native displacement alphas/255. Existing node invalidation refreshes a scalar edit,
undo and redo even with identical geometry. Face-only SourceBlendMaterialRenderFunc
checks linked uniforms before GL state, preserves the old non-null lazy-demand
activation, binds the second sampler, and pairs material activation/restores the
caller active unit plus unit1 binding. UV1 cleanup restores client unit0. Face and
Patch configs share the real Face vertex/fragment stages; only Face's callback
sets the new uniforms, leaving the other shader callers unchanged.

The Face shader interpolates both layers with shared UV0 before the existing
cutoff/opacity/fade/shading/tint/fog pipeline; grid shade choice uses the same blend.
No model, lightmap, bump/detail/specular, blend-mask or full Source shader parity.
Native frame/cache/provenance/world/ownership and preserving-save guards do not
change. The inspector now labels basic WorldVertexTransition/no-paint scope.

Actual CPU parser22/demand25, child-lifecycle76 and native cache/history117 controls
pass. Actual compiled PARTIAL GPU wiring has loader/child/VBO/helper/tests present
but old Face host/stages:2545 controls pass before the missing new uniform produces
two nested contract failures (observed process42). This is not a stub/compile RED;
an earlier missing test include and an overly narrow expected-exit1 wrapper check
are preserved separately, not credited as product failures. After real host/stage
wiring, the same native GPU case passes2580 assertions, including real vertex-stage
pixels,0/.5/1 blend, raw child alpha17, separate fade, following plain material and
server/unit1/client cleanup. No inactive-uniform guard was weakened.

All20 code files use explicit-UTF8 changed-range formatting and direct full parent
review, not independent review. Actual seven-target build has no warning/error
lines. Current full Model296/GL21/UI59/App50/Render28 pass. The prior intermittent
Windows preference rename failure remains unfixed despite this UI pass. Existing
modernize hints are not a clean clang-tidy claim. Portable/corpus receipts are
separate execution-boundary evidence; human/branch/Hammer checks in ../../lextest.md
remain pending. This is progress toward Source support, not overall completion.

## Retained stored displacement alpha samples — A5.23

The existing bounded row reader now owns alpha entry/text/numeric-span bindings.
Complete original rows are required; absent/partial tables are not authored.
The scalar getter/setter enforce current grid coordinates and finite values in
0..255. Alpha changes update only the weight vector: no geometry/normal/bounds
rebuild. The selected-face Map route uses existing applyAndSwap/native preflight,
exact one-face selection and normal history; same value adds no command.

editsFrom replaces ONLY blanket alpha-value equality with immutable original
alpha-row provenance, size/range/complete-binding checks and the existing surgical
numeric-span emitter. Base/frame/corner/elevation/vector/cache/opaque/world and
operation authorities are unchanged. Foreign same-value row text still refuses.
Height and alpha eligibility are independent. Both UI sample getters use the
current selected-mesh index guard; the explicit Alpha Apply/status does not claim
material blending, paint/smoothing or missing-row/topology creation.

Actual compiled PARTIAL-wiring RED retains API/row binding/local setter/Map route,
with the existing emitter refusal and missing UI: Model180 assertions/176 controls
pass/4 desired failures, UI24/23/1. It is not an all-code-withheld or stub RED.
After wiring, focused2Model/1UI pass. Full Model294/294; full UI58/59 with ONLY the
known unchanged Windows QPreferenceStore Unicode-fixture rename failure. No
preference fix or all-UI-green claim. Four actual client/checker/test targets
build0new diagnostics; all9 source changed ranges use explicit UTF8 formatting.
Complete669-line parent review and source/executable fingerprints identify this
cut. Refreshed ignored clang DB uses889 actual TUs/30 Release CL logs; modernize
hints remain, not a clang-tidy clean claim. App50/Render28 are retained A5.21.

Installed corpus/portable receipts are a separate real-boundary check. Owner
weight/control/Hammer observation is pending in ../../lextest.md. Stored alpha
editing is not full material blending or complete A6/Source support.

## Existing plain native brush affine scope — test/docs clarification

Do not generalize the displacement/cache guards to plain brushes. Inspection of
BrushFace::transform741–813 found its explicit policy applies only with native
displacement data; ordinary faces already use affine plane/UV handling and mirror
winding correction. On unchanged A5.22 production code, an added VmfMap section
acts scaleSelection(2,1.5,.5), transformSelection shear and flipSelection(X), each
with UV lock off/on. Independent transformed-plane and locked-texel checks,
Save As/reopen/stable save, native bindings, exact undo/redo and unchanged input
all pass through existing helpers. Actual Model build0newwarnings/one VmfMap case
pass. No implementation, new alpha/product patch, geometry guard or independent
Hammer claim; prior global wording was overbroad. Keep all cached/displacement/
opaque/prop restrictions. Human check remains pending in ../../lextest.md.

## Retained explicit own-record visgroup RGB — A5.22

NativeVisgroupRecord now owns optional parsed RGB plus a COLOR-ONLY refusal
reason. One explicit scoped loaded/draft target + three int channels extends the
existing request; the complete desired tree does not silently author color.
Exactly3 ASCII decimal components0..255 are parsed without token-sized allocation;
leading zeros/whitespace remain source text unless an actual value change is
requested. Digit accumulation is bounded at255 before the next multiply.

Unfamiliar/repeated scalar color preserves prior independent rename/tree/manual
behavior. Only RGB authoring refuses it; legacy malformed blocks/general record
protection stay unchanged. Existing complete-record equality covers expected
snapshots and VmfScene referenced-definition replay. No epoch/lifetime/retry
policy, visibility, member editor.color or geometry admission change.

Private original color entry provenance drives BOTH retained/global scalar edits
and moved-subtree-local emission. Absent fields append only on explicit intent;
new records without intent remain colorless. Same value is no-op, full undo exact,
and removal is intentionally not authored. UI RGB column/three bounded controls/
separate Set capture existing press-time intent; white for an absent field is a
labelled draft, not a stored/default claim. Name/reparent never applies it.

Actual compiled pre-wiring ModelRGB169 assertions/123controls/46desiredfails and
UI6/5/1 precede the implementation. New3Model/1UI cases then pass; A5.22 full
Model292/UI59 and actual4target client/checker/tests build pass0newMSVCdiagnostics.
Six-file full delta parent-reviewed; no independent RGB review claim. All6 files
match clang-format using explicit UTF8. A mixed Python cp1252 preview was corrected
in the preview only, not treated as source corruption. Existing tidy/self-test
limitations remain. A521 App50/Render28 are retained, not new RGB results.

Installed corpus/portable receipts are a separate dependency-boundary gate; owner
RGB/Hammer observation remains pending in ../../lextest.md. No material tint,
member-color propagation, automatic visibility or full Source claim.

## Retained live native manual visgroups — A5.21

NativeVisgroups owns separate scene-scoped record/member handles, request-local
creation keys, immutable contextual identity/admission and complete desired tree
state. Stage/emit uses a document-scoped session and the existing combined root
append. Retained siblings keep order; moved/new records append at the destination.
Ordered membership remove/re-add likewise persists the live append order while
untouched reference lexemes/unknown data survive. No-op/refusal/full undo retain
exact source. Do not substitute a name, native number, Node pointer or row index
for scoped authority; decimal source0002 and canonical2 are not a safe identity join.

Scene registration, parked activation, terminal removal/disposal and relevant
semantic replay use exact admitted bindings and pointer-free tombstones. Metadata
alone does not prove geometry eligibility. Map commands publish authored state,
native masks and selection together through existing history. Both clip captures
before/after relevant metadata expectations and validates Front operation admission
BEFORE any selection, Back removal or geometry mutation on replay. Failed undo/
redo policies are unchanged; no compound retry certificate was introduced.

Node's native wrapper/manual/automatic causes veto ordinary session visibility.
All typed selection/picking paths, aggregate closure and renderer showHidden paths
honor that veto. Session visibility is not authored VMF: serialization ignores its
state while operation=true clip/reparent geometry guards remain intact. Manual
Show/Hide acts on current supported descendant/owning closure; later assignment
never replays historical Hide. Missing flags use the declared no-veto preview
fallback, malformed/unknown data is protected rather than guessed.

The LIVE UNSAVED inspector uses one owning immutable binding frame and complete
press-time intent. Row/document/button mismatch refuses rather than retargeting.
Existing nonmodifying visibility notifications refresh ordinary session reasons.
Map observations/selection use the exact registered scoped member handle, with
active/projected checks; unproven rows retain unknown optional observations.
QScrollArea and bounded combo sizing keep the actual inspector reachable. The UI
test runner redirects BOTH Ini User/System QSettings paths before any QApplication
or settings construction; no owner/default registry is a fixture. Startup cannot
use fs::TestEnvironment before Catch result capture exists.

Before fixes, actual dispatch RED17/13controls/4fail, session-persistence ModelRED31/
22controls/9fail and scoped-ID join RED71/68controls/3fail were retained. Independent
whole-family review then found early-child reparent, stale Both replay and ordered
reference emission defects: compiled actual REDs9/7/2,64/46/18,10/8/2 respectively.
The surgical fixes passed focused re-review. Current full Model289/UI58/App50/
Render28 and BOTH real cache variants128 pass, actual product/checker0newwarnings,
corpus document38/strict35/partial38 and original hashes unchanged. Source-derived
review, runtime controls, corpus, package receipts and manual acceptance are separate.
Prior preference rename failures remain untouched despite a passing current UI;
clangd AST parsing is not a clean exit (feature self-tests still fail).

No automatic group predicates, RGB editing, wrapper/automatic flag authoring,
saved-Hammer checkbox truth, general Node lifetime/epoch framework, arbitrary
observer/OOM atomicity or widened cached/opaque geometry is promised. Human/Hammer
checks remain pending in ../../lextest.md; generic Source1 is not Source2 support.

## Retained validated ordinary polygon-cache ownership — A5.20

`polygonCacheEdits` has an explicit forced-unchanged validation mode; the default
content no-op fastpath remains, before any canonical Brush copy. Ownership uses
one pure complete-closure helper, exact direct-side block IDs and canonical
original/current source-side correspondence. Generated prototype normalization
must preserve a unique owned side bijection, not launder foreign/duplicate/stolen
bindings. Archived original children are checked as immutable source, never
against a later live registered-clip side state. Exact point_data/vertices_plus
keys outside actually validated direct-side blocks refuse even under editor data.
Default opaque/editor/parser policy and raw displacement ownership stay unchanged.

Allowances compose only existing duplication/removal/addition/emission and
NON-clipping generated-brush content/save checks, plus the existing entity-owner
publication scan. Complete source parents retain unknown siblings/ancestors and
references. Cached-member group current/target ancestry stays CLOSED; uncached
native groups and registered clipping retain prior behavior. Preflight runs before
identity allocation; invalid batches retain selection/history/count/bytes/next IDs.

Desired synthetic RED210/202 controls/eight ownership failures and actual RED49/
47 controls/two Ctrl-D/delete failures were compiled before guards. Parent review
required destination-group ANCESTORS, lazy unchanged normalization and separation
of raw-original/live side-state validation; all have bounded regression controls.
Final focus91/model260/BOTH actual128 and parent product/App50 pass with zero new
compiler warnings. Two actual variants resolve native identity rather than equal
entry offsets, then move/clone/move/reclone/delete/repeated save/reopen/further
ownership/history/exact restore. Corpus38/35/38 is load/metadata only. Human/Hammer
checks remain pending; no group/clip/reparent/topology/displacement ownership claim.

## Compose polygon cache with parsed displacement — A5.19

The entire production change moves existing before-face parsed displacementSides
collection ahead of polygonCacheEdits/preguard and passes that SAME set to opaque
instead of null. Later exact shared frame/proper similarity/base-mesh consistency/
every-plane/structure/editsFrom checks remain byte-for-byte unchanged. Unknown/raw
mesh still has no allowance. Topology path and other opaque/ref/root operation
admission unchanged; no SourceDisplacement API/header/policy/schema/tolerance change.

Desired positive BEFORE wiring: syntheticRED619/613controls/6preguard failures;
actual direct+MapRED13/11controls/2failures. Original/H++ terrain subjects must be
PRODUCTION-discovered parsed+cached brushes then SAME native-ID matched, not the
previous ordinary subject or same entry offset. Final BOTHactual61 assertions,
source restore/inputSHA unchanged; source retained by hash after test-only additions.

Final affected83/fullmodel252 after final source; actual compiler0/newwarnings0.
Synthetic separate/no-cache/both-cache translation/rotation/uniformscale verify
renderer positions/normals, exact frame, emitted normal/offset/offset_normal vectors,
raw translation preservation and ACTED reopened continuation. Existing exact shared
multi-mesh guard now runs with both caches. Negative tinyone-sidedpose/stalecache/
opaque/ref/malformedmesh/nonuniform/shear/reflection/unclassified operation and
invalid-batch Map state controls remain. Test-only compile/stalebinary/oracle errors
retained separately, not credited as runtime RED. Parent independent final3hash/
source review/product0/App50/corpus38/35/38 pass; human retry pending, not inferred.
Keep whole A5.18 recovery. Larger topology/visgroup/hidden gaps remain.

## Hammer++ polygons and strict inert roots — A5.18

polygonCacheEdits shares per-brush correspondence with thin row parsing: explicit
point_data indices versus implicit physical vertices_plus order. Raw xyz spans are
patched backwards, preserving unchanged lexemes/spacing. Opaque allowance now
identifies EXACT validated block IDs, not side IDs; duplicates/mixed same-side
caches refuse, so one schema cannot lend its side approval to another. No default
clone/remove/group/reparent/clip/ref/displacement guard change.

geometryProblem separately recognizes exact observed root schemas before isBlock,
catching malformed scalar known names and scalar+block duplicates. Exact named
fields reject color00/name00 aliases; singleton roots/fields and no unknown/nested
data. Numeric/RGB/count/toggle shapes are strict; LUT slots paired and strings
EMPTY ONLY, texlight EMPTY, bgimages EMPTY. bounced/supersample/cubemap admit
nonnegativeint32 count/level-shaped scalars without certifying boolean semantics.
No wildcard suffix, resource resolving, default insertion or metadata rewriting.

Desired H++ ACTED positive was compiled BEFORE wiring: RED32/31controls/1 side
opaque, then side-only ROOT-RED32/31controls/1 root failure, then both-positive.
Final original+H++ actual Map54 includes production native-ID lookup, save/reopen,
second ACTED reopened edit/undo/redo/exact restore and unchanged original hashes.
Public tests synthesize both cache schemas and root shapes; no private assets/paths/
IDs embedded. Earlier failed test compile followed by a stale-binary pass is not
RED. Final focus80/fullmodel249, actual parent app/checker/App build0/newwarnings0/
App50 and separate metadata/loadcorpus38/35/38 pass. Parent final read/hash review
found no focused blocker; owner/Hammer/compiler retry remains pending.

Known limitations remain same1e-6/incidence/winding, mixed caches, mirrors/topology/
other operations and nonempty/future root data. Coupled parsed displacement/base
motion is separately admitted in A5.19 above.
Keep whole A5.17 as recovery. Larger visgroup/hidden protocol is not implemented.

## Native side point_data — A5.17

The point_data branch of polygonCacheEdits in VmfScene.cpp is pure per-content staging. Default opaque remains strict;
only nodeEdits gets a validated-side allowance after count/index/finite/ring checks.
Its before brush is immutable original provenance at all current callers. Numeric
indices define polygon order, not repeated-row physical position. Count is bounded
by actual rows/ring before count-sized allocation. Existing displacement arithmetic
epsilon1e-6 matches authored xyz to original projected vertices; mismatches refuse.

Lazy per-brush ring/incidence maps are built ONCE, with finite double position keys,
unique whole-brush vertex identities, unchanged side/cardinality/incidence sets and
forward old/current ring correspondence. This preserves relative cache winding;
mirrors refuse rather than silently reindex. Every cached boundary is considered,
not just changed plane triples. Surgical backwards coordinate-span replacement
preserves unchanged index/coordinate lexemes and spacing inside changed rows.
Local edits are unpublished until complete validation; later refusal stays atomic.

Keep default clone/remove/group/reparent/clip/reference and parsed-displacement
guards. A5.17/18 conservatively refused coupled geometry at the cache preguard;
A5.19 passes the already-parsed side set there while retaining all later checks.
Vertices_plus is NOT point_data. Variant checks resolve native ID through production
bindings; entry offsets differ. Its ACTED negative control is not a positive pass.

Regression: synthetic predispatch RED62/57controls/5failures; final affected77,
fullmodel246, actual original+H++ Map42assertions, parent App50. Actual requested
brush moves/saves/reopens/undo/redoes; public fixture has a second reopened edit.
The scene oracle also performs a second ACTED transform: identical-brush requests
return before==after and cannot validate cached geometry. Parent review required
both this oracle and once-per-brush correspondence before final freeze.

Read-only real-map hidden opt-ins use SOURCEBROOM_NATIVE_EDIT_INPUT/ENTRY and
optional VARIANT. No map assets/private paths in public tests; all writes are
owned TestEnvironment outputs, original hashes unchanged. Earlier corpus probe-edit
is metadata-only, NOT evidence arbitrary brush edits work. Actual production app/
checker rebuild0/newwarnings0 and parent load/metadata corpus38/35/38 pass.
Standalone clangd --check lacked a VS compilation database; its fallback errors
are recorded, not represented as a clean LSP result. MSVC is the build gate.
Owner/Hammer/visual retry pending; keep whole A5.16 as recovery. No full Source claim.

## Live native cordons — A5.16

NativeCordons is VmfScene-owned authoritative state, not a mutable saved inspector.
Owning snapshots and typed full desired-state requests use strong scene-scoped
record/box handles, never VmfEntryId/row/name/native numeric identity. Pure prepare
validates all shapes, values, budgets and expected scope/revision before publish;
first-dispatch freshness is separate from semantic before/after undo/redo checks.
New accepted handles replay unchanged and are not recycled into unrelated records.
No-op/refused requests consume no native namespace or Map history/dirty count.

Immutable document/provenance drives surgical optional scalar/record/box patches;
unchanged spellings remain untouched, removed-parent children are suppressed and
new roots join existing native entity/group output in ONE AppendRoot. Repeated
save and undo after save don't rebase bindings or duplicate controllers. Legacy
singleton stays legacy; no implicit migration. Malformed/opaque inside refuses,
unknown outside remains independent. Preview/version and geometry guards remain.

Map_NativeCordons exposes owning live snapshots and Changed/Unchanged/Refused
requests; NativeCordonCommand uses existing modifying history/transaction behavior.
Existing document notifications refresh value-only changes while already dirty.
No node/selection/context/index/bounds/visibility mutation or retry exception.
NativeCordonEditor in MapInspector captures scope/revision/row identity at action
press; stale release refuses rather than reading another row/document. Only
explicitly changed text is parsed/encoded, with blocked refresh signals and
17-digit numeric display; absent flags/invalid native name bytes remain untouched.

The internal serializer is named emitEdits, NOT emit: Qt's macro collides when the
model header follows QWidget. This private three-site rename was verified against
frozen hashes and actual Qt callers. Retained MapWindow tests now use the existing
owned INI settings scope before all widgets; never run default owner settings as a
regression fixture or claim earlier unscoped passes establish profile isolation.

Runtime REDs for model/Map/UI retained positive controls and specific dispatch
failures. Full model243, post-rename focused24, scoped UI13 and parent App50 pass;
actual public callers rebuild0/zero new warnings, fresh review no findings. Local
state/name/text/batch boundaries checked; uint64 exhaustion not dynamically tested.
No viewport/region compiler guarantee, arbitrary observer/OOM atomicity or human
Hammer/visual acceptance. Further visgroup support needs a separate loaded
membership/hidden-cause protocol, not a fresh-only toggle.

## Ordinary native groups — A5.15

`Map_Groups` exposes pure `canGroupSelectedNodes`/`canUngroupSelectedNodes`; native
execution uses the dedicated compound `NativeGroupCommand`, not public add-then-
reparent transactions. Valid loaded groups project before the original snapshot.
Physical GroupNode ancestry is distinct from native lexical ownership: effective
parents skip only individually admitted group ancestors. Whole entities may be
members; GroupNodes are never placed inside an EntityNode.

VmfScene stages group IDs, bindings, membership deltas and limits as one closure.
Surgical editor/groupid/group-entry edits preserve repeated/unknown raw data.
Loaded/generated duplicate closures remap native identities atomically; internal
link/persistent identities are separate. Exact live sibling/order/selection restore
uses narrow indexed Node insertion with existing hooks/counts, not unrelated suffix
detachment. Reopen ordering is deterministic lexical, not a new VMF order field.

Command placement finishes before added notifications for nonoverlapping live roots,
so descendants are not indexed twice in detached and attached containers. Registered
parked containers use `validateRegisteredDetachedGroup` plus local `locked()` guard;
Unlocked is not confused with Locked. Pure and execution Ungroup reject the current
opened group/selected ancestor rather than detach the editing context. General
history failure policies and retry certificates remain unchanged.

SourceEditorMetadata retains normalized candidate group IDs for ambiguous members,
without physically resolving them. Candidate components and malformed property
shapes are withheld before mutation; unrelated objects are not globally locked.
The private `membershipOnlyGroupRecord` recognizes inert known raw metadata for
geometry-reference reasoning independently of projected authoring authority; opaque
attachments and actual geometry-reference guards remain intact. The saved-file
inspector remains a read-only consumer, never the authoring owner.

Runtime REDs cover projection, ambiguous/malformed membership, notification/index
lifetime, parked replay/context and independent brush isolation; original evidence
is retained. Final full model219/App50/affectedUI5 pass with actual public callers
rebuilt and zero new compiler warnings. Fresh focused correction reviews found no
remaining blockers. No arbitrary observer/OOM strong atomicity, universal budget
exhaustion, native visibility/layer/linked semantics or manual Hammer acceptance.

## Retained native ordinary clipping — A5.12–A5.14

Single-output `mdl::clipBrushes` uses actual BrushFace/Brush clipping and one
in-place SwapNodeContents command. A5.14 `mdl::clipBrushesBoth` uses one native-only
ClipBrushesBothCommand and one staged VmfScene whole-batch admission, never public
duplication + two clip transactions or the MAP delete/add path. Front keeps the
original node/solid; Back is a same-parent sibling with fully remapped native IDs.
Loaded/fresh/template/duplicated plain world/entity brushes are supported. No-op
subjects validate and remain selected in mixed batches, all-no-op returns false
without history/count/identity consumption. Undo parks exact siblings; replay
validates live originals AND detached siblings without temporary attachment or
new IDs. Only detached siblings are uniquely owned; tree edits reconcile each
sibling's actual parentage on unwind. Predictable refusals are mutation-free;
arbitrary OOM/notification strong atomicity is not claimed.

Validate live parent/owner and visibility, not only parsed source ownership.
Displacements, hidden and opaque/reference ambiguity remain refused.
Generated admission must retain exact accepted states, not use guessed plane
matches or make generic swaps an arbitrary-topology route.

Explicit clip admission stages an entire batch's identities, counters/budgets and
exact allowed side sets before publication. Reproduce Brush::clip to validate
survivor provenance/data, never match floating planes or allocate during saving.
Unchanged surviving source side subtrees remain authoritative, removed sides are
surgical removals and each new cut side is explicitly authored. Retained admitted
sets support repeated clips and undo/redo; generic content swaps must keep their
current complete side set. Generated cut sides must belong to that solid; other
solids' or alias/zero bindings cannot become an arbitrary topology bypass.

The native model commit must copy the same nearest-normal face material/UV
attributes as ClipTool's preview, with first-match tie behavior. A parent acted
control clipped to changed x bounds but committed __TB_empty/default UVs instead
of the preview's authored material/.25 scale; both checks failed before the fix.
Extract an owned face from the moved result before copying attributes: lvalue
Result::value exposes a const reference. App tests inspecting actual face values
need BrushFace.h, not only its forward declaration. Compiler diagnostics caught
both seams despite clean recorded clangd diagnostics; do not call LSP build proof.

Tests exercise real Map/ClipTool actions and unchanged-refusal controls. The App
fixture must forward readOnlyVmfPreview and tests require actual preview state
before claiming a preview refusal. TestEnvironment needs the PRIVATE
TbFsTestUtilsLib dependency for both its header and out-of-line implementation.
Resolve native integration targets by their authoritative IDs: reference/instance
controls append siblings and invalidate a helper's two-display-child assumption.
Do not weaken the helper/production guard to hide that oracle error. Native clip
model4/App3 focuses, fullModel191/App49 and actual app/checker/UI rebuild pass;
known untouched preference failure and manual/Hammer checks remain separate.

A5.13 ownership/current-state controls extend that evidence to fullModel194/App49
and core/native8+AppClipTool3. Actual app/checker/UI callers rebuild0 without new
warnings. A real hidden-owner redo control first reproduced two lost-history
failures. Only registered native clip pre-swap validation refusal certifies retry;
reset certification before every performDo, including read-only early exits.
Initial/post-swap/linked-group failures and transactions never inherit permission.
Repairing the owner then retries the SAME parked command/cut bytes/IDs, not a new
clip. Generic failed redo/undo disposal remains unchanged.

Before DoFailed observers, restoring sole ownership to the redo vector is unsafe:
a valid observer can clear history or execute a new edit while other observers
still borrow Command&. Independent review identified this; safe alive/destructor
markers reproduced15 failures without reading freed memory. A scoped local
unique_ptr now defers destruction when any of the three redo-clearing paths removes
that protected command. Existing kdl::set_temp guards reset borrowed pointers
before local destruction, including exception unwind. Visible history clears
immediately and never resurrects; recursive redo during this scope returns false.
Normal/throwing clear, execute/store, later observers, exactly-one destruction and
throw-without-clear followed by successful redo all pass. Independent follow-up
static review found no remaining blockers in this lifetime scope. This is not
whole-Source, compiler, packaging or owner/Hammer acceptance.

## A5.14 Both and actual preview controls

Parent Both runtime RED12 preceded production edits. Component Both9/retained8,
ClipTool4/670assert, parent fullModel201/App50 and real app/checker/UI builds0/
zero new warnings pass. Independent focused static review found no blockers.
ID-length/aggregate ID-byte refusals act after earlier candidate staging with a
valid allocator control. Production million-identity/membership caps are checked
but not dynamically exhausted; no stronger numeric claim is made.

Actual native preview skipped nearest-normal attribute copying while committed
cuts used it. Direct cache-face data assertions reproduced12 material/scalar-UV
mismatches (plus inheritedBoth12); repair and first-nearest-tie controls pass.
Earlier post-commit checks/prose alone were not preview evidence. A tiny private
read-only friend exposes existing preview data to tests, not a runtime channel.
Actual installed-boundary provenance belongs to the candidate receipt; manual/
Hammer acceptance remains separate. No global history/failure policy changed.

## Build

Use the existing [BUILD.md](../../BUILD.md), CMake dependency declarations, and
Catch2 test infrastructure. Do not create a separate parser implementation for
tests or bypass the production library.

Example for Windows with a suitable Visual Studio toolchain, Qt 6.10 kit,
CMake, Git, and Pandoc already installed (substitute local paths):

```powershell
cmake -S . -B ../build -G "Visual Studio 18 2026" -A x64 `
  -DCMAKE_PREFIX_PATH=C:/Qt/6.10.3/msvc2022_64 `
  -DCMAKE_CONFIGURATION_TYPES=Release
cmake --build ../build --config Release --target TrenchBroom SourceBroomVmfCheck TbFsLibTest TbGlLibTest TbMdlLibTest TbUiLibTest --parallel 1 -- /p:CL_MPCount=2
ctest --test-dir ../build/lib/TbMdlLib/test -C Release --output-on-failure
cmake --install ../build --config Release --prefix ../alpha
```

The pinned TinyXML2 dependency fails generation with multiple Visual Studio
configurations under CMake 4.3; selecting one configuration avoids that problem.
Upstream's Ninja/MSVC route is another supported option. The initial local
reconfigure also encountered an already-applied Assimp dependency patch. After
all pinned dependencies were fetched, `-DFETCHCONTENT_FULLY_DISCONNECTED=ON`
allowed reuse without rerunning population/patching. **Do not enable that option
on a fresh tree with missing dependencies.** No dependency source was hand-edited.

For this Visual Studio example, request low project/compiler concurrency with
`--parallel 1 -- /p:CL_MPCount=2`. A shared-header rebuild on the 16GB host hit a
420s tool timeout with the old invocation; the same existing build completed
with these requested settings, reusing valid objects. Generated projects enable
multiprocess compilation, but this setup's CL-command tlogs retain no `/MP`
switches: no measured worker cap, memory-root-cause or speedup is claimed.
Preserve valid objects/logs; do not clean/copy the whole build or keep repeating
the timed-out invocation. Other generators have different native arguments;
this MSBuild option is not a Ninja option.

Use the build's actual executable location (multi-config builds add `Release`):

```powershell
../build/app/SourceBroomVmfCheck/Release/SourceBroomVmfCheck.exe --probe-edit C:/path/to/maps
```

The checker reads inputs only. It parses every document, verifies unchanged
serialization, reports structure counts, and optionally proves an in-memory
value-token edit took effect without touching any file. `--scene` additionally
checks the production scene bridge and reports explicitly refused geometry.
The default +/-131072 preview envelope matches the GUI. Use, for example,
`--scene --world-bounds 65536` for a smaller-envelope control; the finite positive
extent is bounded by 1048576 and requires a scene mode. It is not an engine limit.
`--read-only-preview` explicitly checks immutable partial projection and reports
`unprojected_solids` plus omission locations/diagnostics. It never promotes the
scene to editable, repairs IDs/UVs, or declares absent geometry present. Strict
`--scene` remains the compatibility control; a partial-preview pass is not a
strict-scene pass. The checker does not invoke compilers, write a VMF, or
decompile BSPs.

After public C++ class/layout changes, verify that affected translation units
actually recompile. One measured MSVC incremental-build failure retained an old
Source connection test object whose tracking log omitted its direct MapFixture,
Map and VmfScene headers, causing three ABI-related crashes. Retiring only that
verified disposable object rebuilt it, restored all three tracked dependencies,
and passed the full model suite. Preserve the failure and inspect tracking or use
a supported clean target rebuild; do not change tests to hide a stale object.

## A5.1 content/startup checks

Normal model tests cover initial loose-material discovery followed by explicit
reload after file addition and removal. Initial Source loading skips only the
redundant rescan of its newly constructed filesystem; explicit reload and other
map formats keep their prior behavior. No cross-document cache is introduced.
Game filesystem mounting supplies a synchronous constructor-only error reporter,
so an initial disk-index traversal failure still has an actionable diagnostic
without a second successful-path scan.

For a read-only installed-content measurement, set `SOURCEBROOM_PROFILE_GAME`
to a game directory containing `gameinfo.txt`, then invoke the hidden Catch2 case
`Source content catalog profiling opt-in` in `TbMdlLibTest.exe`. It reports mount,
reload, catalog and equivalent linear/hashed membership timings, checks identical
ordered selection/name signatures, proves catalog registration did not decode
pixels, then explicitly requests a texture to prove the loader acts. Keep game
files/logs private and report the workload; this is not an end-to-end benchmark
or a substitute for visual acceptance.

## A5.7 authored cutout-reference contracts

Preview `$alphatestreference` is now validated after direct/Patch resolution:
one finite float in (0,1], full-token locale-independent parse, surrounding
whitespace/optional plus and decimal/exponent syntax. Explicit zero/-zero,
nonfinite/out-of-range/malformed/duplicate/block values refuse even if alpha test
is disabled. Zero-as-default/literal behavior is not certified across branches.
Strict material inspection still rejects this optional feature.

Carry the authored float in demanded SourceEmbeddedDefaults for both brush and
prop paths; keep VMT cache identity, no metadata-time I/O and Q2/default tagging.
Only Binary alpha derives this threshold; explicit setAlphaFunc wins. A reference
alone must not invent cutout/blending. Existing shader cutoff precedes editor
fade, so no shader rewrite is needed. Preserve the absent0.5 preview fallback
and existing combined-flag cutout precedence; do not call this universal Source
default parity or add scalar$alpha based on an ambiguous renderer reference.

Semantic reference: public MIT noclip.website commit
`e47a8cc8a9fe16e83adc0bf19153ff04c666ceca`, SourceEngine/Materials/Material_Generic.ts
cutoff branch. Its default is0.7 and lightmapped scalar-alpha behavior has TODOs;
VDC requests returned access-challenge HTML, not documentation. No SDK/reference
implementation was copied. The bounded nonzero editor policy is explicit.

The public metadata changed: all6 app/checker/test targets must rebuild and
actual affected compilation must be checked, regardless of possible padding.
The production transport matrix is252 arms (prior84 x absent/.25/.75). Shared
five-config GPU controls retain1994 assertions and add545/50 scenarios, including
an acted negative: forcing .5 makes a pixel leak that authored .75 rejects.

## A5.6 two-sided material / polygon-state contracts

Preview-only `$nocull` uses the existing bounded boolean policy after direct or
Patch resolution. Both demanded brush and prop loads carry the Source-only hint
in tagged `SourceEmbeddedDefaults`; Q2/default metadata and VMT cache identity
remain separate. `Material::culling()` is configured policy; `effectiveCulling()`
peeks without requesting loading and derives None only with configured Default.
Explicit overrides win. Do not eagerly inspect the catalog or cache by base-image
identity: two VMTs using the same image may have different draw hints.

A real culling override saves `GL_POLYGON_BIT` before blend/depth attributes and
pops in reverse order. Never guess that prior culling was enabled or GL_BACK.
None/Front/Both are scoped; Default/Back keep existing no-op behavior. Readiness
still gates activation/deactivation. The EmbeddedDefaults variant/API changed;
build all six affected product/test targets and inspect actual dependencies,
not an assumed equal size. The existing opt-in five-config GPU case now includes
160 acted pixel/state culling scenarios alongside the retained alpha/fade arms.

New tests need explicit MockGl disable/blend/depth callbacks, and the base
SyntheticProp has only one skin. Reuse the existing aggregate-budget multi-skin
fixture for same-image metadata isolation rather than assuming skin(1) exists.
Neither fixture correction weakens a product or pixel assertion.

## A5.5 Patch material contracts / measured pitfalls

`loadSourceMaterial` resolves only demanded scalar Patch chains through the
existing mounted filesystem. Keep canonical relative materials VMT paths, cycle
tracking, 1 MiB/file, 4 MiB combined text and 16-include guards, plus final shader/
alpha validation. Byte limits guard explicit reads, not arbitrary `openFile` work.
No global scan/cache, host-relative lookup or guessed missing-file fallback.
Insert adds/overwrites; replace touches existing scalars only. Nested/proxy,
empty/deletion and duplicate/overlapping operations intentionally refuse.

Read exact owned bytes with `Reader::read`: `readString(size)` silently truncates
at NUL and bypasses the parser's explicit rejection. Root and include controls
must keep the valid counterpart. Do not replace the generic Reader contract.
Use a resolver-local ordered index of inherited key positions/occurrence counts;
count/find per operation is quadratic even under text limits. Stable numeric
indices survive vector inserts; the 40k+40k control checks acted override, not a
performance promise. A5.5 did not require a public Material/Texture layout change.

Tests must create fixture parent directories and compare exact before/after
bytes, not LF literals with Windows text-mode files. Capture subprocess output
as bytes/to-file: a default cp1252 reader lost UTF8 preference-failure output.
Preserve native CTest LastTest/LastTestsFailed evidence if capture fails; never
repeat passed suites or keep retrying the unrelated preference flake for green.

## A5.4 rendering / collection contracts

Source VTX indices are already clockwise for the renderer. The authored prop
fixture has explicit outward normals; do not silently change winding based on a
synthetic fixture with unspecified normals. The opt-in `Source installed model
winding opt-in` case accepts `SOURCEBROOM_WINDING_GAME` and
`SOURCEBROOM_WINDING_MODEL` for one bounded read-only installed model. It compares
actual submitted triangle crosses with VVD outward normals, including fixups.
Use exact binary `Reader::read`, not `readString` (which stops at NUL).

`sourceMaterial` separates basic VMT opacity from raw VTF alpha; `sourceBaseTexture`
retains its existing path-only/strict interface. Deferred brush loading and prop
cache hits retain VMT identity. `setAlphaFuncUniforms` sets Source-only opacity
suppression for non-graduated VMTs, case-insensitively, AFTER raw alpha rejection.
Do not disable Source blending globally: that breaks editor transparent-tag fade.

The opt-in `Source alpha preview GPU controls opt-in` UI case uses an owned
compatibility context, all five shared alpha-test program configurations and real material
activation. It checks pixels plus draw blend/depth state for opaque/cutout/real
opacity, editor fade and non-Source controls; forcing mask suppression off is an
acted negative arm. It does not need game assets or owner-window interaction.
ShaderManager passes `shader/name` into its locator, not a bare filename. New
uniform/shader changes must ship together; a compiler-only pass is not GPU proof.
A linked uniform is inactive when its shared function is never used: the first
A5.4 app paint exposed this in material-browser/UV fragments despite Face/Entity
pixel controls passing. Cover every `setAlphaFuncUniforms` caller (Face, Patch,
Entity Model/browser, material browser and UV view), consume the policy in each
fragment, and keep the active-uniform assertion. Do not make setters silently
ignore missing uniforms to conceal an integration error.

Source collection grouping is presentation-only over existing material paths.
Never migrate/expand a saved partial subset on dialog creation. Only explicit
root enable/disable changes the saved choices; normal undo must restore them.
Non-Source folder behavior and read-only-preview command safety remain controls.

## Common integer VTF conversions

The bounded loader also accepts ABGR8888, ARGB8888, BGRX8888, RGB565, BGR565,
BGRX5551, BGRA4444, BGRA5551, I8, IA88, A8 and RGB/BGR888 bluescreen layouts.
These convert to retained RGBA8 mip buffers; the original four direct byte
layouts and BC1/BC2/BC3 retain their existing upload representations. X bits are
not opacity; intensity and alpha-only semantics and exact bluescreen keying are
explicit. This is not HDR, palette, normal-map, animation, cubemap or volume
support, and it does not establish a whole-map texture-load speedup.

Precompute both encoded-chain and retained-chain byte counts before allocating.
The retained-mip budget must include conversion expansion (for example I8 to
RGBA8), not just source bytes. Strata AXC inflates into the encoded representation
first, then uses the same conversion. Never pass a larger converted layout as
zlib's expected size. `loadVtfTexture` tests include independently authored literal
pixel/mip and compressed-stream oracles, direct-layout controls, exact and one-byte
under-budget checks, truncation, and explicit unsupported formats.

## Native displacement mesh and distance controls

`SourceDisplacement` is the bounded scene representation of an admitted side's
`dispinfo`, not a conversion to a Quake patch. Power2..6 grids use the Source
start-corner/alternating triangle layout, authored direction/distance/offset and
elevation, and undeformed base positions for UVs. Derived normals, triangles and
bounds feed the normal brush cache and picking. A document-wide 1,048,576-vertex
budget precedes allocation; numeric rows reject excess values while reading.
Immutable shared mesh data keeps plain face size and ordinary copies bounded.

The selected-face distance command is a normal preflight/content-swap operation.
It changes only existing distance-number spans, supports undo/redo and preserving
Save As/reopen, and refuses invalid indices/nonfinite/out-of-world edits before
mutation. Sparse/missing/zero-direction authoring data does not enable this tool.
The inspector's queued selection refresh may lag a row-change signal: always
check indices against the **current selected mesh**, not the old widget range.
A5.23 adds the separate stored-alpha route above; both getters share this guard,
and missing alpha rows do not disable independently valid height editing.

A5.9 adds pure native base translation through the existing brush/Map command.
Retain startposition scalar spans and translate the start, corners, derived mesh
and bounds before setting new face data. Directions/distances/offsets/elevation/
alpha/tags remain unchanged. All base defining points must share the mesh delta
(absolute1e-6 for arithmetic); **every mesh** must also agree on exact zero/nonzero
movement. Comparing only the first delta lets a later1e-8 mesh-only edit pass an
epsilon check. The two-mesh validateContents/save control reproduced that failure
before the per-mesh intent guard, then passed with genuine whole-base movement.
UV locked/unlocked behavior, undo/redo and continued saves after movement act.

Only parser-admitted displacement sides relax the opaque-attachment check;
misplaced/nested unparsed blocks remain opaque. Unknown fields, native geometry
references, scale/shear/flip, duplication, deletion and topology remain guarded.
This is not bit-exact floating geometry across arbitrary edit histories.

A5.10 adds proper rigid rotation with an explicit command policy: only the existing
`rotateSelection` path opts in; generic/scale/shear/flip still default-deny native
rotation. Proper finite affine/isometry checks (1e-12 arithmetic) are not operation
permission. Repeat retains policy. Prepare native data before publishing faces.
Track original corner/normal provenance and cumulative frame; all displacement
sides must share EXACT relative frames, including nonzero motions. Check every
base defining point within1e-6 and distinguish exact identity from changed bases.
Avoid noisy M*inverse(M) when stored frames are equal.

Bind authored normals/offsets/offset_normals numeric spans. Rotate start/corners as
points; face normal/directions/offsets/offset normals as vectors. Scalar distances/
elevation/alpha/tags/topology remain unchanged. Missing rows keep default semantics;
malformed previously ignored offset_normals retains no-op/translation coverage but
refuses rotation. Surgical scalar output retains unchanged spelling/rows/bytes.

Rebuild sample/base positions, then require actual input-matrix covariance before
returning transformed data. Large cancelling elevation/distance operands can leave
finite in-world points but lose requested movement; refuse, don't bake offsets.
Independently check every rotated vector finite, including metadata unused by
sample rebuild. Matching infinities may compare equal in vm::is_equal: check
finiteness explicitly in provenance and numeric output too. Reviewer P1 overflow
reproduced through actual Map and Core before finite guard; red357/2 then green
364/2, including unchanged history/count/serialization and large finite control.
Final focus4009/41 and model184/184 pass; separate native visual/Hammer gates remain.
The native grid owns its wire edges; adjacent ordinary faces retain their own
base boundary for selected-edge highlighting. Tests cover actual cache vertices,
UVs and triangle indices, raised ray/rtree hits, bounds, one-token save/undo and
real inspector Apply/undo plus the large-grid-to-small-grid queued-refresh case.
This foundation is not sculpt/create/power/sew, alpha-material blending, overlays,
instances or complete Source rendering. Build/test is not visual owner acceptance.

## Native VMF transaction path budget

Transaction siblings use a short directory-local PID/steady-clock/atomic-sequence
leaf, rather than appending a nonce to the complete destination filename. A valid
248-character Windows target previously could not create its longer temporary
path; a binary-input control reproduced the refusal before the naming change.
The same regression now checks create-new saving, replacement, exact original
backup bytes and stale-original refusal. Exclusive creation, no-replace promotion,
link/overwrite/expected-byte checks and failed-promotion recovery remain unchanged.
This is not unlimited Windows long-path support: the parent directory and actual
destination must still be usable. No Windows path-prefix bypass is introduced.

## Source fixed-literal model skins

`FgdParser` and `loadEntityDefinitions` have a default-off Source studio-skin
option, enabled only by production `MapFormat::SourceVMF` loading and inherited
by includes. Simple nonempty `studio("models/x.mdl")` / `studioprop(...)` string
literals gain the entity `skin` lookup already used by empty studio declarations.
Inspect unoptimized syntax; restore the tokenizer snapshot for other forms.
Other games, `model()`, sprites, explicit map/skin/frame operands and legacy or
dynamic expressions retain their existing behavior. Do not globally reinterpret
all string-valued `ModelDefinition`s or override explicit authored choices.
This is a bounded Source preview capability, not universal FGD/SDK certification.

Controls attach parsed definitions to entities and edit0->1->0, including default-
off/numeric/include/scale cases. The authored two-family MDL fixture proves actual
red/green/red canonical `materials/...vmt` identities and pixel bytes through
FGD/entity/model loading; a non-null renderer alone is insufficient. `kdl::overload`
is a factory function, not a braced aggregate. The integration compile and initial
noncanonical-name oracle failures were retained and corrected before the pass.

## Static Source model body selection

Supported static MDL/VVD/VTX readers retain every bodypart/model, blank choice,
base and surface membership. Check every model's VVD byte base and VTX tables;
aggregate allocation budgets and sidecar/version/checksum/index guards remain.
`ModelSpecification::body` is an independent bounded numeric selection, never an
animation-frame overload. Source studio declarations read entity body0 by default;
explicit operands and other-game/legacy forms keep their authored semantics.
Selected surface geometry must agree across renderers, bounds, ray picking,
entity refresh and caches. Normalize selection by actual bases/model counts,
including noncanonical bases, without enumerating Cartesian combinations.

Lazy composite frames reference immutable meshes. Their renderers share a weakly
cached `VertexArray` holder: locks create fresh draw-state wrappers, and only live
renderers own GPU buffers. The original VBO manager/deferred destruction lifetime
is unchanged. Four body selections over four authored meshes previously allocated
eight VBOs (sixteen after another skin); an acted MockGl regression now requires
four, release with model data alive requires zero, and rebuilding body0 gives two
then zero. This fixture count is not a whole-map VRAM/performance claim.
Entity-browser layout must query `frame(spec.frameIndex, spec.body)`, matching its
renderer. Fully blank Source choices are valid empty renderers/point bounds;
ordinary empty-renderer error behavior is not globally changed. Root-pose only,
not animation/controllers, game collision, full FGD or shader/branch parity.

## A5.3 texture progress controls

Resource-manager tests prove progress past a busy prefix, cursor survival across
removal/appending, and retirement of an unused on-demand catalog without decoding.
The browser tracks weak texture resources and only invalidates layout when a
tracked size changes; loading/failure/upload/unrelated events still repaint.
Root-mounted VFS lookup keeps original suffix spelling/case and explicit reload
freshness. New optional VMT parameters are enumerated and preview-only.

The existing opt-in catalog profiling case also accepts
`SOURCEBROOM_PROFILE_MATERIAL` for one explicit registered material name. It still
requires one actual decode and unchanged full-catalog signatures, never an empty
or skipped catalog. `SOURCEBROOM_RESOURCE_GC_COUNT` selects the bounded count for
the existing unused-catalog graphics test; its default is small. Timing is
reported, not a portable pass/fail deadline. See [validation](VALIDATION.md) for
both gains and the lack of a whole-startup improvement claim.

## A5 tool checks

Normal `SourceBuild` controls always use an acted synthetic helper; they do not
skip when installed compilers are absent. The separate hidden Catch2 case
`SourceBuild installed toolchain opt-in` requires `SOURCEBROOM_REAL_VMF` (an
absolute owned saved fixture), `SOURCEBROOM_REAL_STAGING` (an absolute owned
staging root), and `SOURCEBROOM_REAL_TARGET` (`css` or `momentum`). Invoke that
exact case in `TbUiLibTest.exe`. It uses the production backend with **no play**,
checks all stages and verifies the original input remains unchanged. Installed
compiler outputs/assets are local evidence, never public fixtures.

The shared saved-tools/compiler reader enforces 128 MiB, one million entries
before insertion, and the native nesting guard. It explicitly refuses excess;
it does not partially parse/compile a document. Metadata remains read-only and
custom dependency discovery remains incomplete. See [SOURCE_TOOLS.md](SOURCE_TOOLS.md)
and [VALIDATION.md](VALIDATION.md) for current controls and the known untouched
Windows preference replacement test failure.

## A1 document architecture

The core lives in `lib/TbMdlLib`, not a second map converter. The diagnostic app
uses that same production code.

- Retain original bytes and token offsets, including comments, BOM, line endings,
  high-bit bytes, and opaque extension data. Do not infer an encoding or reformat.
- Store entries in source order with explicit parent/child IDs. Repeated property
  names remain separate entries.
- Treat values as raw lexical tokens at this stage. Semantic escape decoding,
  geometry parsing, and typed entity values belong to later layers.
- Surgical edits replace an existing property value with exactly one explicitly
  supplied, quoted VMF token. Quotes prevent lexical merging with adjacent tokens
  or comments. Unedited bare tokens remain unchanged. Validate the replacement
  before producing output. A raw token API is deliberately not a user-facing
  text-field API.
- Never retain string_views into a movable source string. Accessors derive views
  from numeric spans when requested; callers must not outlive the document.
- Reject malformed quoting/braces/comments, NUL/binary input, UTF-16, and excessive
  nesting with a source location. Unknown well-formed blocks remain opaque.
- A1 has no file-saving API. Safe Save As/overwrite/backups are an A4 requirement.

The scene bridge keeps the native document and ID mapping alive;
regenerating a VMF solely from the existing Quake scene would lose information.
An edit that changes topology must update known references and invalidate or
block incompatible opaque attachments. Blindly carrying stale metadata through
an arbitrary transform is not a preservation guarantee.

## Pre-registered A1 checks

| Control / subject | Prediction | Falsifier |
|---|---|---|
| Synthetic nested document | Enumerated world/solid/side/connection entries and duplicate order match authored expectations | Missing/mis-parented entries or collapsed duplicate outputs |
| Unedited bytes | Serialization equals input byte-for-byte, including BOM/CRLF/comments/unknown blocks | Any byte difference |
| One selected value-token edit | Exact expected bytes differ only at that token and reparsing exposes the new token | No-op edit, wrong occurrence, dropped bytes, or changed structure |
| Invalid edit | Bad ID, block target, duplicate edit, or extra syntax is rejected | Any output accepted for invalid edit |
| Malformed input | Bad strings/braces/comments/NUL/UTF-16/depth are rejected with location | Accepted malformed input, crash, or hang |
| External corpus | Every original parses; counts show parser activity; no-edit and mutation checks pass; input hashes unchanged | Parse failure, mismatch, invisible mutation, or changed original hash |

A failed corpus input is a compatibility finding, not permission to skip the file
or silently relax grammar. Determine the actual syntax before changing the parser.

## Contribution boundaries

Keep user/third-party VMFs, installed assets, proprietary SDK files, machine paths,
and local logs out of public commits. Add synthetic tests for newly learned
syntax. No promise of whole-VMF semantic validation or target compatibility is
made by the document parser. Record verified outcomes and remaining limits in the
roadmap; do not mark GUI/compiler stages complete based on parser tests.

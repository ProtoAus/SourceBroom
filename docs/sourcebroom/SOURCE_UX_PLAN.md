# Source-first editing UX

## Native Linux responsiveness and integration follow-up

The Linux continuation retains Source-native authority and the interaction contracts
below. Thumbnail geometry is reused without sacrificing image separation, aspect,
authored mips or filtering; optional resource diagnostics and lifetime-safe admission
controls support further measurements. Admission remains experimental/default-off,
not a hard byte/residency budget or a replacement for scene/browser prioritization.

SourceBroom desktop/app_id/icon/VMF identity is aligned while existing executable,
resource and preference paths remain compatible. Native Wayland/XWayland controls
and a read-only installed-content check supplement synthetic fixtures; real input,
portals, fractional scaling and operator acceptance remain explicit gates. See
[LINUX_PERFORMANCE.md](LINUX_PERFORMANCE.md) and [PLAN_STATUS.md](PLAN_STATUS.md)
for measured scope and remaining work; no new packaged release is claimed.

## Direction approved by the owner

SourceBroom is a Source editor, not a Quake editor with VMF import. Keep TrenchBroom's
fast selection, navigation and direct geometry manipulation where they help. Change
or replace its tool presentation where Source workflows need it. Dedicated modeless
windows, focused dialogs and richer property tools are welcome; minimalism is not
an acceptance criterion. Familiar, obvious defaults and safe, explicit actions are.

### Defaults and safety rules

- Detect installed game content, gameinfo.txt search paths, VPKs and suitable FGDs;
  do not ask the user to recreate a Quake WAD/texture-pack setup for Source.
- Browse VMT **materials**, not loose VTF files. A VMF stores the material path;
  the shader can resolve multiple textures, Patch inheritance and branch features.
  Label unsupported/approximate preview behavior instead of implying engine parity.
- Default to all enabled mounted materials, name ordering, no used-only filter and
  an unrestricted folder. Preserve explicitly selected content subsets and user
  window geometry; do not silently rewrite old maps or reset their UVs.
- New Source brush UV scale defaults to 0.25 in the CSS, Momentum and generic
  profiles. Existing faces retain their authored scale and native material path.
- A floating tool belongs to one document, does not block viewport interaction and
  cannot accidentally target another map. Reopening reuses the same window.
- Browsing is not editing. Explicit Apply describes its selection scope. Unavailable
  assets, read-only previews, active transactions and stale button presses fail
  closed. All real changes go through existing native model guards and undo.
- Start at a useful size/position, focus search on opening, remember geometry and
  retain ordinary viewport shortcuts. Never open several unsolicited windows at
  startup or overwrite the user's established workspace arrangement.

## Same-session terrain / real mounted material Refresh (A5.65)

Create, paint, choose material/Valve UVs, move/properly rotate and paint again in one
session, with ordinary separate native undo/redo and brush cancel. Material/UV-only
original edits also precede Create. No opaque conversion, row repair or provenance
rebasing. New/geometry-modified brushes reopen before Create; created nonrigid scale/
copy/CSG still reopen. Re-powering/general topology/terrain seam workflow remain open.

Enabled Current-map material Refresh now performs actual recursive mounted discovery
on a joined worker; GUI complete publication does not rescan. Accepted intent
immediately revokes Map-owned old catalogue authority even before the first timer.
Cancel/error/hide/reopen/context A-B-A/tool reconstruction cannot re-certify it;
stale presses, nested barriers, queued successors, ready-success cancellation and
pre-swap different-notifier reentry are covered. Retain rendering resources on
failure, but require successful complete refresh before authoring from that catalogue.
External packs remain independent preview-only contexts, not implicit map mounts.
Root reload is synchronous/uncancellable and resources/Qt/OS waits remain bounded
engineering work, not an all-phase latency claim. Shader/palette/WAD configurations
refuse this async path explicitly. Native/UI/24 stock Fast SDK controls pass; whole
roadmap and independent physical-input/asset/Hammer/gameplay gates remain open.

## Native Create / strict Ground bounds support (A5.64)

Create is explicit for one unchanged original direct-world native quad, powers2/3/4.
Complete flat rows, private managed origins and retained sample budget preserve
native save/undo; painting works immediately. Real down-state/captured intent
rejects queued disabled signals and stale selections/power/empty transactions.
Save/reopen new/changed brushes before Create, and created base/material/UV/copy/CSG
before further structural work. No automatic conversion, replacement or row repair.

Ground support defaults OFF. It uses the last active3D viewport-local ray, centers
the rotated FGD/model bounds on an upward flat original brush face, with exact
bottom contact/no snap and fully contained footprint/world envelope. Real fresh
view/map/side/geometry revalidation prevents stale authoring; unsupported/no/2D/
terrain/overhang support refuses without legacy fallback. Only Ground gets exact
absolute native origin; appearance/Replace and old placement remain unchanged.
Not physics/collision/clearance or arbitrary normal alignment. External games remain
independent preview-only contexts. Native UI/GL,12 stock SDK pipelines and repaired
source reviews pass; independent operator/Hammer/gameplay gates remain open.

## Pinned-boundary Smooth / explicit placement yaw (A5.63)

The3D brush adds Smooth with strength0..1, default0.25. Interior samples soften
simultaneously along their original directions; boundaries and all other native
payloads remain fixed. Initial Shift is ignored, not sharpening. Complete native
rows, fresh guards, captured values, flat no-op history and one undo/cancel remain.
Event sampling still permits gaps; no creation/power/neighbor or row repair claim.

Placement yaw stages a new prop's orientation separately from camera orbit. The
preview and viewport placement box use the same exact-cardinal rotation; Place
writes angles atomically with model/appearance. Default0 explicitly overrides a
nonzero new FGD default. Appearance Apply and Replace never rotate existing props.
External games remain preview-only; no ground alignment or physics inference.

Public native GL/SDK controls and both final independent source reviews pass.
Actual physical-input/asset/Hammer/game acceptance and large-map latency remain
open: VALIDATION.md and PLAN_STATUS.md. The whole roadmap is not complete.

## Explicit world-axis offsets / demand-backed folders (A5.61)

The3D displacement brush now offers Offset XYZ beside default Distance and Alpha.
XYZ is an explicit world-axis delta per dab, not a normalized direction/face normal;
initial Shift reverses all components. Complete original native rows only, no repair
or neighbor/topology/power authoring, one undo/cancel and fresh native admission.
Settings UI changes do not edit native data and active strokes keep captured values.

Prop folders publish worker-prepared values through one demand-backed model reset,
not one Qt item/conversion per folder.100k-folder controls verify structure; popup/
reset/filter/cleanup costs remain. Same-call entity ownership reuse is not cached
admission across edits. Physical mouse/Escape, real assets/Hammer/engine and large-
map visible latency remain independent checks in PLAN_STATUS.md and VALIDATION.md.

## Retained joined prop discovery / optional placement box (A5.60)

Mounted prop discovery/path-folder preparation runs on one background worker.
Cancel discards all results; Refresh/reopen retries, bursts coalesce, actions freeze
until complete current publication. Synchronous root/document lifetime barriers
join before releasing mounts/loggers; worker data never edits the map. Same-map
staged skin/body/part survives remount, including pending metadata across remounts.
Placement defaults to the current FGD box; preview-model bounds are explicit opt-in
selected-body frame-zero surfaces, not collision/physics or auto-ground alignment.

Final GUI publication/filtering, material discovery, cleanup and OS/lock/sort waits
remain potential stalls. Existing visible whole-editor latency remains above60FPS
budgets. Current controls/limits: VALIDATION.md and PLAN_STATUS.md; actual operator,
real-asset/Hammer/engine acceptance remains independent.

## Retained coalesced inspection and remaining latency (A5.57)

Visible native member inspection now coalesces document/visibility notifications
within an event-loop turn. Actions and drafts disable immediately; row switches,
filters and highlights cannot revive stale actions, and pending work cannot target
a reloaded/read-only document. Direct explicit inspector actions, reload and show
remain synchronously fresh. Nested drags and non-modifying session visibility are
covered, including cancellation and widget/timer destruction. No backend edit/save
guard is weakened and no live admission is cached.

Local8192-member control:12 separated refreshes280ms;12 same-turn notifications
produce one22ms refresh. H++ command return79.01 ->24.64ms, but painted edit-to-frame
88.98 ->90.78ms. This defers/coalesces work, not a demonstrated viewport-FPS gain.
Both extended real-map controls pass60 edits/undos and901 drag steps with exact
native undo; sustained visible edits remain90.80–98.36ms. Reduce the underlying
snapshot/transform costs next. Huge-tree scans, displacement/prop authoring and
operator/custom-asset/Hammer/engine gates remain separate work.

## Retained edit latency work (A5.56)

Content/structural validators now reuse the immutable original-node index and
native inspection shares a fresh per-call context tree, without caching live
admission. A local16,384-unrelated-point control improves24 brush/point admissions
80.17/73.69ms to11.68/6.73ms. Whole-editor visible edits still88–98ms; this is not
60FPS. Next evaluate coalesced/idle inspection with immediate stale-action
invalidation and explicit freshness tests. Native member search/counts, selection
and full-closure safety from A5.55 remain. Displacement/prop authoring, huge-tree
scans and operator/custom-asset/Hammer/engine gates are still separate work.

## Retained member search and remaining snapshot work (A5.55)

Find native members filters by all terms across native ID, owner ID and direct
visgroup references, with live counts and a clear button. It is list-only: visible
highlights survive, hidden ones clear permanently, pressed actions invalidate, and
empty highlighted actions disable. It does not narrow Show/Hide or other native
closures. All operations remain subject to independent backend validation.

Ownership validation now uses temporary indexed rows/bounded graph walks and one
fewer authored-state copy, not cached admission. Local12 admission snapshots improve
276ms to200–248ms;24 member-filter changes take3–5ms with8,192 members. Both retained
real-map controls pass60 edit/undo cycles and901 painted drag steps, over1080 frames
and exact native undo; visible edits still89–102ms, not60FPS or arbitrary-session
acceptance. Transform/snapshot and huge-tree scanning remain high-priority work.

## Retained inspector responsiveness (A5.54)

The native visibility/member inspector now uses a read-only flat model over shared
immutable observations; it formats only requested cells rather than every member
after each edit. Selection and viewport position survive edit/undo by opaque member
identity. Highlight changes cancel pending actions. Backend validation remains
independent: an inspection snapshot never grants authority to edit a native object.
Local 8,192-member controls improve 12 refreshes from 1,176ms to 307–502ms; painted
real-map visible-inspector edits still cost about 86–102ms to a frame. Snapshot and
transform work, huge-tree scanning and longer sessions remain open, not 60FPS proof.

## Implemented first slice: Source Material Browser (A5.51)

Open **View > Source Material Browser…**, or **Browse Source materials…** at the top
of the Face inspector. The independent modeless window provides a folder tree,
existing lazy thumbnail renderer, name sorting, optional Used filtering, full VMT
path and case-insensitive all-term search. Folder boundaries are real directories,
not substring matches. Neither browsing nor closing paints the map.

**Apply to N selected faces** uses the current face/brush selection and normal
native commands. **Use for new brushes** changes only the current brush material.
Repeatedly choosing the same Source material no longer toggles it to empty; legacy
non-Source swatch behavior is unchanged. Reload hides/resets the tool, removed assets
are re-resolved by name, and old presses cannot cross a selection/material change.
This is a material picker, not a full VMT authoring tool or full shader interpreter.

## Current prop slice: Source Prop Browser (A5.59)

Open **View > Source Prop Browser…** or **Browse Source props…** in the Entity
inspector. It lists the effective mounted models tree without decoding every file,
including VPK assets. Folder boundaries and all-word search narrow native paths.
One selected model is demand loaded for orbit/zoom preview with bounds, a reset
view button, skin family and packed-body staging. **Read selected prop's model /
appearance** reads without editing; **Apply skin/body** explicitly changes one
matching selected model with native guards and one undo. Metadata text is bounded
to16 parts; all validated parts still participate in packed-body semantics, without
constructing Cartesian combinations. Named **Body part / Choice** controls now
expose every supported part and one choice list at a time, synchronized with the
packed control. Changing one digit preserves the others/residual value; aliases,
carry and overflow refuse. Invalid bounded names fall back to ordinals; same-path
ready-to-ready metadata refresh retains selected part and updates labels. Names
are display data, not edit identity. Animation/physics are not simulated.

**Replace selected prop model** changes only model on one selected point prop;
class, skin/body, transform, custom fields and outputs survive. **Place new prop in
viewport** uses a point prop class in the current FGD and existing viewport/grid
placement rules, staged skin/body and one undo. Existing prop class is reused for
the choice; if only one class is available it is selected, otherwise choice is
explicit, not an unverified prop_static/physics default. Path traversal, missing or
non-Source header assets, read-only/busy states and stale action presses fail closed.

Catalogue and preview reuse the current game's effective filesystem/model manager;
no external-file picker or eager decode of the model library. Per-document tools
are reused and reload hides/resets candidates. Supported studio headers are not an
engine compatibility certificate. Actual custom assets and engine parity remain
independent checks. The metadata catalogue scan is still synchronous when opened/refreshed;
huge/deferred loose trees need separate latency profiling. A5.53 replaces per-key
Qt-item reconstruction with a read-only flat list model, retained path strings and
once-per-query terms. The local8,195-path offscreen control improves24 search
changes from6,394ms to33ms with exact counts; this is not painted FPS or initial
mount/indexing speed. Keyboard selection stays synchronized; filters retain a
surviving preview's orbit, invalidate pressed actions and deny hidden staging.

## Remaining prop browser work

- Huge loose-tree metadata scans still need background/progressive lifetime,
  cancellation/error handling and painted latency controls; fast filtering is not
  nonblocking mounting/indexing.
- Richer pivot/ground/surface alignment. Named parts and advanced packed-body
  authoring are implemented; positioning still uses current FGD point
  bounds and the existing viewport/grid callback, not a general physics snap.
- Real model/material families, class/physics defaults and branch-specific assets
  need operator/Hammer/game acceptance. Do not guess a prop_static class or expose
  unadmitted backend mutations as polished actions.

## Current distance / alpha brush and remaining displacement work

A5.58 adds an explicit Face-inspector opt-in, radius/amount and3D Ctrl+Alt+left
click/drag distance brush on one selected native face. Shift at stroke start
lowers, Escape cancels, one undo restores the stroke. Existing bound distance
samples only, spherical linear falloff, event spacing, no automatic neighbor or
row repair. Native scopes/side/member/map generations are checked throughout.
A5.59 adds Alpha mode/strength for complete pre-existing native rows, clamped0..255,
with the same captured gesture/single-undo/cancel semantics and no geometry change.
Missing/partial/session-initialized rows refuse without repair. Separate rapid
strokes cannot collate, including Distance→Alpha; same-stroke dabs and native
one-shot keyboard history remain. It is not time-based smoothing, guaranteed gap-
free paint, vector paint or a real blend shader certificate. Compiler support is
a separate explicit power2..4/quoted-scalar contract; editor powers5/6 do not imply
SDK acceptance. See SOURCE_TOOLS.md and PLAN_STATUS.md.

- A fuller dedicated window/panel with viewport selection kept visible, clear target faces,
  surface/power information and explicit supported operations.
- Height/sculpt and alpha/blend paint should be interactive viewport tools, with
  obvious radius/strength, correct axes and one undo per stroke, not raw row numbers
  as the primary workflow. Retain numeric vertex controls as an advanced mode.
- Expose native distance/offset/alpha/seam functionality only within its actual
  admission rules. Creation, power changes, topology, mixed-power seams and
  unsupported native payloads need proper model implementations and tests first.
- Useful previews must not turn into destructive conversion, silently invented
  rows, unsupported displacement cloning or relaxed ownership/identity checks.

## Follow-on surface workflow

Provide Source-oriented face editing (UV alignment, fit/justify, lightmap scale,
surface flags where meaningful, material sampling/replacement and blend tools).
Keep single-click direct editing predictable and don't erase a material by clicking
its already-selected swatch. Hide Quake-only concepts from the primary Source path;
retain advanced mount diagnostics separately rather than adding setup chores.

## Validation gates

Use synthetic model/UI tests for explicit apply, no-op, undo, stale intent, reload,
missing assets and read-only/busy states. Test default window/folder/search choices,
keyboard and accessibility. Then verify real content and rendered previews on an
owned work copy, with exact original-file hashes and installed payload identity.
Source's custom assets, Hammer/engine fidelity, actual mouse workflows and operator
acceptance remain distinct gates; do not mark planned prop/sculpt tools implemented.

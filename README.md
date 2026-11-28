# SourceBroom

SourceBroom is an early-alpha fork of [TrenchBroom](https://github.com/TrenchBroom/TrenchBroom)
for **native Source 1 VMF editing across Source games**. Counter-Strike: Source
and Momentum Mod are the first game profiles; generic Source 1 paths are editable.
FTESurf is an additional compile/play verification target, not an editor dependency.

**Download:** get the latest Windows or Linux build from
[Releases](https://github.com/ProtoAus/SourceBroom/releases), extract it and run
`SourceBroom.exe` or `SourceBroom.AppImage`. It can update itself from new releases.
Maintainers: see [RELEASING.md](docs/sourcebroom/RELEASING.md).

**Start here:** [automatic setup and first compile](docs/sourcebroom/QUICKSTART.md).
Installed CSS/Momentum content is detected; Compile uses the current document's
game directory, discovers its matching tools/runtime and reports missing setup.
Games/SDKs must already be installed; no game assets or compilers are bundled.

**Status: Windows A5.61 — Offset XYZ brush / demand-backed prop folders.**
The existing displacement brush adds explicit world-axis XYZ offset painting,
requiring complete original native offset rows. Linear spherical falloff adds the
captured vector per dab; Shift reverses it. One undo/Escape scope, finite/world
bounds and native save guards remain. No automatic row repair, sewing, normals,
base/power/topology edits or engine suitability is inferred.

Prop folders now use one demand-backed list model over worker-prepared values,
not one Qt item/conversion per folder on publication. Native inspector observations
reuse only successful entity-root polygon ownership within the same call; this is
not persistent admission caching. Public VPK/WAD controls now interrupt inside the
cached traversal, not only filtering.

Eight full suites pass **656 cases /452688 assertions**,18 inspector CTest cases;
20 selected native Windows case executions/3078 assertions. Four offset-painted
power2/4 sealed-room SourceBuild pipelines pass: CSS BSP20 and Momentum BSP25.
Both power6 controls refuse before any compiler child. Actual mouse/Hammer/engine/
custom-asset acceptance and large-map60FPS remain open; GUI filtering/layout/cleanup
and OS/lock/sort cancellation boundaries remain costs. The whole plan is incomplete:
[PLAN_STATUS.md](docs/sourcebroom/PLAN_STATUS.md). No commits/pushes or binary backups.

## Retained A5.60 joined catalogue / preview placement bounds

**Windows A5.60 — joined background prop catalogue / opt-in preview bounds.**
Source model discovery and path/folder preparation now run on one cancellable
worker. Refresh bursts coalesce, partial/cancelled/stale results never publish,
and actions stay disabled until a complete current catalogue is ready. Filesystem
and document changes synchronously stop/join the borrower before releasing mounts
or loggers. Legacy filesystem search behavior is preserved.

New placement can explicitly use the selected body's frame-zero rendered bounds;
the default remains the current FGD box. This is not collision, physics, animation
bounds or automatic ground/surface alignment. Reentry and native-history guards
remain independent. Eight full suites pass **649 cases /441826 assertions**, plus
18 inspector CTest cases and selected native Windows controls9/581. Local8195-name
control: constructor2ms, background catalogue ready67ms,24 filters39ms. Final GUI
publication/filtering, OS calls/locks/sorts and whole-editor latency remain costs;
no bounded cancellation-time,60FPS or arbitrary-model/operator/engine claim.

The **whole plan is not complete**: see [PLAN_STATUS.md](docs/sourcebroom/PLAN_STATUS.md).
Exact installed-source/binary/checker/startup evidence is recorded separately in
the normal receipts. One in-place normal installation, no commits/pushes, rollback
folders, binary backups or release archives.

## Retained A5.59 named bodyparts / distance and alpha brush candidate

**Windows A5.59 — named bodyparts / distance and alpha brush candidate.**
Named part/choice staging synchronizes with packed prop body without Cartesian
variants or changing other digits; explicit apply/place retain native guards.
The opt-in3D displacement brush now offers Distance or Alpha, captured strength,
Ctrl+Alt+left gesture/Shift subtraction, whole-stroke cancellation and separate
rapid-stroke undo. Alpha needs complete existing native rows, no geometry/row repair.
Loaded material-folder preparation yields/cancels and publishes only complete
catalogues; it does not solve upstream filesystem indexing or all publication cost.

Seven full suites **611 cases /440556 assertions**,18 inspector CTest cases and
selected native authoring/freshness executions10/2625 pass. Eight normal SDK room
pipelines pass distance/alpha-painted powers2/4(CSS20/Momentum25); four power6
controls safely refuse before children. Extended real-map edits66–69ms and drags
~29ms still miss60FPS; exact undo/unchanged originals hold, no claimed speedup.

The **whole plan is not complete**: [PLAN_STATUS.md](docs/sourcebroom/PLAN_STATUS.md).
Remaining terrain/placement/scan/latency and operator/custom-asset/Hammer/engine
work stays explicit. Source-only isolated parallel workers and independent review
were used; one normal install in place, no commits/pushes or rollback/binary backups.

## Retained A5.58 bounded Source authoring / SDK-admission candidate

**Windows A5.58 — bounded Source authoring / SDK-admission candidate.**
The Source Prop Browser now explicitly reads/stages/applies skin and packed body;
placement includes appearance in one undo, while model replacement stays model-only.
The Face inspector adds an opt-in3D distance brush on one selected native terrain
face: Ctrl+Alt+left click/drag, Shift at stroke start lowers, Escape cancels, one
undo restores. No alpha/offset/base/power/topology/neighbors or native guards change.

Normal Build now requires quoted scalar tokens and one displacement power2..4,
independent of BSP target/editor preview. Both installed SDKs crash on the power6
control; it now refuses before any child without repair. Four actual normal
pipelines pass owned painted power2/4 controls(CSS BSP20/Momentum BSP25). Editor
powers5/6 remain experimental, not compiler support.

Seven full suites pass **604 cases /434903 assertions**, selected native Windows
controls6/812 and18 parallel inspector CTest cases. Both real-map extended controls
retain exact undo/unchanged originals; visible edits~69–71ms still miss60FPS.
Decoded immutable-key views, allocation-free face comparisons and per-call side
reuse reduce work without caching live admission. Slow/failed controls are retained.

The **whole plan is not complete**: see [PLAN_STATUS.md](docs/sourcebroom/PLAN_STATUS.md)
for remaining terrain/prop work, huge scans, responsiveness and actual operator/
custom-asset/Hammer/engine gates. Edit copies and Save As. One normal installation,
no rollback/version/binary-backup trees or release archives.

## Retained A5.56 native content/index-work candidate

**Windows A5.56 — native content/index-work candidate.**
Ordinary native brush/point admission and six related structural paths now reuse
the existing immutable original-node index rather than rebuilding it per call.
Visibility inspection reuses the fresh tree from its own context validation and
checks reciprocal handle/address identity, without retaining live authority.

With 16,384 unrelated points, a local control improves 24 brush admissions from
80.17ms to 11.68ms and 24 point admissions from73.69ms to6.73ms, unchanged native
bytes. These are admission CPU timings, not whole-editor speed or viewport FPS.
Seven full suites pass: **591 cases / 433,246 assertions**, UI93/4671,
Model370/163906. Both extended real-map controls again pass60 edits/undos and901
painted drag steps, over1080 frames and exact native undo. Visible-inspector edits
still take88–98ms in short controls; refresh/transform work remains substantial.

## Retained A5.55 native member search / snapshot work

**Windows A5.55 — native member search and snapshot-work candidate.**
The native visibility/member inspector now has **Find native members**: all search
terms match native ID, owner ID or direct visgroup reference, with live result
counts. Filtering is list-only, keeps surviving highlights, cancels pressed intent
and never resurrects hidden selections. Highlighted-member buttons disable when
nothing is selected. Show/Hide and other native actions keep their full closures.

Snapshot work removes a redundant authored-state copy and validates ownership with
temporary indexed arrays and a bounded graph walk, not per-member ordered sets.
No persistent admission cache or relaxed native guards are introduced. In local
8,192-member controls, 12 admission snapshots improve from 276ms to 200–248ms;
24 list-only filter changes take 3–5ms. This is not a painted FPS claim.

Seven full suites pass offscreen: **590 cases / 432,938 assertions**, UI93/4671.
Both owned real-map sustained controls pass 60 edit/undo cycles and 901 painted
drag steps, over 1,080 frames each, exact native undo and unchanged input. Visible
edits remain roughly 89–102ms to a frame; transform/snapshot work, huge-tree scans,
operator/Hammer/engine acceptance and the planned authoring tools remain open.

## Retained A5.54 demand-rendered member inspector

**Windows A5.54 — demand-rendered native member inspector candidate.**
The native visgroup member inspector now formats requested cells instead of
formatting/updating every Qt item after each edit. It shares immutable observations
with action bindings, restores selection by opaque member identity, and preserves
scrolled position across edits/undo. Highlight changes invalidate pressed actions.
The backend still independently checks native edit admission; display is not authority.

Local offscreen 8,192-member controls reduce 12 refreshes from 1,176ms to 307–502ms;
this is inspector CPU work, not viewport FPS. Seven full suites pass offscreen:
**587 cases / 432,221 assertions**, UI92/4606. Native scrolled-row and real-map
painted edit/undo/drag controls pass. Visible-inspector single edits still take about
86–102ms to a frame across these bounded runs; snapshot/transform costs and sustained
painted sessions remain open. Installed status and scope are in VALIDATION.md.

## Retained A5.53 responsive prop catalogue

**Windows A5.53 — responsive Source prop catalogue candidate.**
The prop browser now retains catalogue strings and filters row indices instead of
rebuilding thousands of Qt list items for every keystroke. A local offscreen
8,195-path control improves 24 search changes from 6,394ms to 33ms with identical
counts; this is not viewport FPS or a whole-loading benchmark. Keyboard selection
is synchronized, filtering retains a surviving preview's orbit, and every filter
change invalidates pending actions. Hidden candidates cannot be staged.
Seven complete suites pass offscreen: **584 cases /431,948 assertions**, UI89/4333;
a native synthetic preview control passes48 assertions. Huge-tree indexing,
long-session/painted responsiveness and operator/engine acceptance remain open.

## Retained A5.52 prop workflow

**Windows A5.52 — Source Prop Browser candidate.**
Open **View > Source Prop Browser…** or **Browse Source props…** in the Entity
inspector. Browse mounted MDL paths (including VPK content), filter folders/search,
orbit/zoom a demand-loaded model preview, replace one selected prop's model, or
place a new prop using an explicit current-FGD class and active viewport/grid.
Replacement preserves class, transform, skin/body and other native keys. Placement
is one undoable command. No Quake model-file dialog or guessed `prop_static` default.
Seven complete suites pass offscreen: **583 cases /431,810 assertions**, including
UI88/4195; one native synthetic preview control passes26 assertions and observes
presented frames/non-background geometry. Skin controls are preview-only; animation,
physics, full custom-asset fidelity and operator acceptance remain separate gates.
See [Source-first UX](docs/sourcebroom/SOURCE_UX_PLAN.md) for remaining work.

## Retained A5.51 material workflow

**Windows A5.51 — Source-first material workflow candidate.**
The owner has approved replacing Quake-oriented conventions with native Source UI.
The first slice is a dedicated, modeless **Source Material Browser**, available from
**View** or **Browse Source materials…** in the Face inspector: folder navigation,
lazy thumbnails, full VMT paths and all-term search. Browsing does not edit the map;
explicit Apply paints selected faces, while Use for new brushes only sets the
current material. Choosing the same Source material twice no longer clears it.
The three Source profiles now default new brush UV scale to **0.25**; existing
faces are not reset. Final seven complete suites pass, including offscreen
UI **85 cases / 4,107 assertions**; the earlier native Windows UI84/4098 also passed. Prop selection and focused displacement tools
are next, not implemented by this picker. See the
[Source-first UX plan](docs/sourcebroom/SOURCE_UX_PLAN.md).

## Retained A5.50 status

**Windows A5.50 candidate** extends joined, cancellable initial loading to
native VMF reading/parsing and suitable private editor-scene construction. Ordinary
callers keep the inline path; native refusal and content/cancellation failures stay
separate. Failed/cancelled loads never publish partial maps or assets.

All seven complete suites pass: **575 cases / 431,600 assertions**, including native
Windows and offscreen UI80/3985. Local full-content loads retain all55,861 names and
their exact signature. Real OpenGL-window controls now cover painted edits, undo,
transactional moves and401-step bounded strokes, preserving both originals and exact
native undo bytes. A hidden member inspector defers row work without granting stale
actions; flat member rows reuse storage while rebinding fresh snapshot data. Game
picker rows now expose full accessible names instead of blank list items.

**Not a60FPS or human-acceptance pass:** the latest local painted controls take
roughly34–38ms per transactional step; discrete edits with the native member pane
visible still take99–114ms. An earlier extended run stopped presenting frames;
its failed log is retained, with added state diagnostics and successful final
controls, not silently erased. See [validation](docs/sourcebroom/VALIDATION.md), the
[roadmap](docs/sourcebroom/ROADMAP.md) and the installed receipt for exact evidence,
remaining gates and installation identity. No rollback packages are produced.

## Retained A5.49 status

**Windows A5.49 candidate** adds background initial Source content
indexing, entity-definition parsing and material catalogue construction, with a
responsive progress dialog and cooperative Cancel/Escape/window-close. Workers join
before returning; incomplete maps/resources never replace the current document.
Texture decoding/upload is not moved into that worker. All55,861 material names and
exact signature are retained on both supplied forms; originals remain unchanged.

Seven complete suites pass, including native Windows and offscreen UI77/3940.
A native Windows visgroup cross-button stale-action bug and missing test graphics
resources are fixed. Final background-loading controls take5.68s/5.58s, with658–666
UI heartbeats; cancellation returns38ms after its request. Native parsing still
causes0.40–0.48s UI gaps: **this is not smooth-loading,60FPS or human acceptance**.
See [validation](docs/sourcebroom/VALIDATION.md) and the installed receipt for exact
build/install status. Painted interaction, longer sessions, remaining authoring and
independent Hammer/gameplay acceptance stay open. Fix forward in the existing normal
installation; do not create rollback/version folders, binary backups or release ZIPs.
Source/build and original maps are retained. The normal installation passes both
native strict/probe checks and owned GUI launches; actual loading-dialog close
cancels cleanly to the welcome window without an error or partial document.

**Retained Windows A5.47** addresses the reported interactive stalls. A native
visgroup inspector was rebuilding whole-map cache proofs on each edit and drag
step. It now reuses exact immutable-source proofs and defers inspection during
active transactions, freezing stale actions until commit/cancel. Sampled full-
MapWindow CPU single edits drop from937–998ms to90–97ms; drag steps are24–26ms.
These are unpainted UI/model timings, **not** rendered FPS or full visual acceptance.
Allocation-heavy archive-path traversal is also removed: local unsampled normal
map-window opening goes from14.72s to8.86s (other form8.00s). Loading is still
seconds and needs further work. Current Model362/UI69/FS20/App50/GL21/Render28
pass; both retained CSG maps compile through the current normal Build path to
BSP25. Original inputs are unchanged. See [validation](docs/sourcebroom/VALIDATION.md).
No native-data guard is relaxed; this remains experimental, not full Hammer parity.

**Retained Windows A5.46** enables the normal **Convex Merge, Subtract,
Intersect and Hollow** tools for admitted ordinary Source brushes, with native
IDs, lighting, known polygon caches, group/entity ownership and one undoable
history step. Both supplied map forms pass retained hollow/merge/save/reopen
checks; both edited copies compile through the normal **Build** button and all
three installed Momentum tools to validated BSP25. Original maps are unchanged.
A5.45 removes measured native validation/indexing bottlenecks; full, unsegmented
vertex/edge/face streams cover all 2,434 ordinary brushes in both forms. Five
terrain brushes remain protected from those topology tools. Model362/App50/GL21/
Render28 pass; UI67/68 retains the known Windows preference-rename failure, while
all eight new CSG UI variants pass. See [validation](docs/sourcebroom/VALIDATION.md).
Unknown/reference data, terrain CSG/topology/creation, custom-asset completeness,
independent Hammer comparison and full-map playthrough remain open. This is a
usable ordinary-brush milestone, not complete Source/Hammer parity. The normal
installation is updated in place; no custom launcher or conversion is required.

**Retained Windows A5.44** adds whole-world-brush displacement duplicate/delete
through the normal commands. Mesh samples, stored alpha/offset edits, native
metadata and independent object/side IDs survive preserving save/reopen and exact
undo/redo. Classic ten-word 32-bit and Strata five-word 64-bit terrain masks are
validated losslessly and preserved verbatim. Both supplied map forms pass all
five terrain owners through clone/move/delete/save/reopen/history (542 assertions
each); copies retaining all five moved duplicates compile through installed
Momentum VBSP/VVIS/VRAD to validated BSP25. Originals are unchanged.
Model348/App50/GL21/Render28 and offscreen UI67 pass. An extra Windows-platform
UI run retains two unrelated failures; see [validation](docs/sourcebroom/VALIDATION.md).
Terrain topology, mirror/nonuniform scaling, creation, group/entity ownership,
unknown attachments, arbitrary CSG, missing assets and independent Hammer/visual
acceptance remain open. The current executable is updated in place; no per-map
launcher or extra release package is needed.

Retained Windows **A5.43** extends the ordinary editing and compile/play loop.
Both supplied map forms pass all2,434 ordinary brushes through vertex/edge/face,
clip, mirror/scale, duplicate/delete and motion audits, not just samples. Complete
known redundant polygon caches can be rebuilt for intentional geometry edits;
cached native groups now use the same closed ownership checks as plain brushes.
Retained edits, native save/reopen, further edits and undo/redo pass. A new detail
platform in a production-saved real-map copy compiles through the normal
**Build & Play** button to BSP25, loads in Momentum Surf mode and supports the
player in a runtime spot-check. Unique build names retain safe map-mode prefixes.
Its five displacement ownership refusals are superseded by A5.44 above;
unsupported terrain, unknown data, arbitrary CSG, missing custom assets and full visual/Hammer
acceptance are not solved. Model344/App50/GL21/Render28 pass; UI66/67 retains one
known unrelated preference rename failure. See [validation](docs/sourcebroom/VALIDATION.md).

Retained Windows A5.42 fixes the reported cached-brush refusal, transient
startup windows and a Windows atomic-save path-length bug; adds an explicit
Hammer++ / Tools++ compiler choice and scrollable build settings. All 2,439
brushes in both supplied forms of the operator map pass movement/material
admission; a whole-map move saves and undoes/redoes, and the reported brush also
passes vertex/clip/save/reopen checks. Moves carry known cache coordinates without
guessing vertices; shape edits can use a complete shared-face incidence proof.
Unknown/malformed data remains guarded. Tools++ is external and defaults to CPU
VRAD; it does not replace Momentum's VBSP25 requirement. Large-map opening still
takes seconds. Retains A5.41 native vertex/edge/face editing and large-map compile
preflight and A5.40 automatic setup. Normal handle tools can now split,
add and remove facets with native IDs/caches, stable save/reopen and undo/redo.
Repeated extension warnings are summarized with counts instead of blocking large
maps at the diagnostic limit. An edited real Strata map compiled to BSP25 through
all three installed Momentum tools. This is not unrestricted CSG/terrain authoring.

Retained A5.39 cached-brush editing:
native VMF opening, starter/new plain-brush and point-entity creation,
supported duplication/deletion and brush-entity ownership, base-texture and
bounded static-prop preview, existing-brush/entity edits,
FGD-backed properties and ordered Source outputs, preserving saves, external
compile/play, capability preflight, read-only saved metadata, live native cordons,
manual visgroups/own-record RGB, stored terrain weights and an explicit
custom-content distribution ZIP. CSS and Momentum are the first tested profiles,
not the only configurable games. Independent Hammer++ and detailed authoring
acceptance remain pending; full A5, advanced native authoring and a general
release are not claimed.
Native authoring keeps stable independent object/side IDs and preserves original
VMF data without a MAP conversion; arbitrary topology and opaque-reference edits
remain gated. The retained usability fixes remove a redundant Source-content
scan and quadratic material-folder lookup, and accept larger finite Source
preview worlds without weakening geometry/save guards. A5.3 adds fair texture
queue progress, linear unused-resource cleanup and fewer full-browser relayouts.
Initial content indexing can still take seconds; a whole-startup speedup is not
established.

A5.4 fixes reversed Source prop triangles and separates VMT opacity from VTF
shader-mask alpha for both brushes and props, while retaining editor fades.
Source Material Collections settings now show a game/profile-named entry instead
of every nested folder. The complete catalog and saved partial folder selections
remain intact; choosing the entry explicitly enables/disables the whole mount.
The owner accepted the observed A5.4 visual retry; all-map/model/shader parity
and the separate Hammer/authoring checks are not implied.

A5.5 resolves bounded Source **Patch VMTs** on demand for brush and prop textures,
including scalar inheritance/insert/replace through existing mounted search paths.
No material-wide scan or persistent include cache is added. Unsupported nested,
proxy, deletion or ambiguous operations still refuse; file/chain limits and final
shader/alpha validation remain explicit.

Historical A5.39 (cache limits superseded by A5.41/A5.42) made brushes with
imprecise Strata/Hammer++ caches editable. About 17%
of the owner's brushes (6,993 of 41,245) store cached vertices 0.0001 to over
1 unit from the vertices their planes imply (Strata writes each plane through
a face's first three cached points; later points can sit off it), and every
edit used to need a 1e-6 match. A cached point now matches a vertex within a
quarter of the face's shortest vertex gap and at most 1 unit, with the same
uniqueness, count and order checks. A pure move carries each cached point by
the same offset, so precise shapes move rigidly; any other edit writes such a
point's plane-derived vertex. Brushes more than 1 unit off
or with a different vertex count (about 1%) still refuse. Brush entities that
hold `hidden { solid }` blocks no longer block geometry edits across their map.

VMF tests (120 cases, 24596 assertions) and full
Model335/App50/GL21/Render28 pass, UI64; seven targets build
with zero compiler diagnostics. Real maps: 724 clips on 33 of the owner's 38
maps saved, reopened and edited again (A5.38: 634 on 31); originals unchanged.
Still refused: hidden solids (not selectable), brushes owned by unsupported
group structures, vertex edits that add faces, and the three maps that refuse
strict loading. Use whole A5.39 on copies and keep whole
A5.38/A5.37/A5.25.

Retained A5.38 lets the normal **Clip** tool (front/back and Both) and **Flip** work on
brushes that carry Strata `point_data` or Hammer++ `vertices_plus` face caches,
which in the owner's 38 maps is every brush (all 261,351 sides). Each changed
face's cache is rewritten from its new shape the way those editors save it:
wound like its plane and, for point_data, starting at the plane's first point.
Untouched faces keep their bytes and new cut faces get a cache of the same kind.
Partly cached or mixed-kind brushes, displacements, hidden solids and brushes an
unknown entity may reference still refuse clipping.

The VMF tests (117 cases, 24132 assertions) and full
Model332/App50/GL21/Render28 pass; UI 63/64 fails only the known
untouched QPreferenceStore rename. Seven targets build with zero compiler
diagnostics. On 31 of the owner's 38 maps, 634 real brushes were
clipped, saved, reopened and edited again; every original is unchanged.
About 17% of the brushes in those maps (6,993 of 41,245) have cached vertices
0.0001 to over 1 unit from the vertices their planes imply. Those refuse
clipping, and in a real-map sample 63 of 85 also refused a plain move (22
accepted one, not yet explained). That is the next fix (BACKLOG). Use whole A5.38 on copies and keep
whole A5.37/A5.36/A5.25. Strata/Hammer++ reopening is pending.

Retained A5.37 lets **Sew selected displacement position seams** join native meshes of
**different powers** (2–6) within the same connected 2–64-face selection. Edges
must still match along their whole base length, with one selected partner each.
Grid samples both meshes have are averaged from their original positions, once
per junction, as in A5.36. Samples only the finer mesh has are moved onto the
straight segment between the solved coarser samples, so the seam closes; finer
detail along that edge is flattened on purpose. Same-power sewing is unchanged.
Powers, triangles, distances, alphas and normals are not edited; no neighbor
data or Hammer algorithm parity is claimed. A face that touches another selected
face without sharing a full edge with it (a T-junction) is refused, because
sewing would open a gap there.

Focused core (21 cases, 35537 assertions) and the native inspector (410
assertions) pass; full Model330/UI64/App50/GL21/Render28 pass. Seven targets
build with zero compiler diagnostics. Use whole A5.37 on copies and
keep whole A5.36/A5.35/A5.25. Human/Hammer/SDK acceptance remains pending.

Retained A5.36 extends **Sew selected displacement position seams** to a connected set
of **2–64 same-power native meshes**. Corresponding full base edges form one solve;
three/four-way corners average all original positions once, without sequential
pair bias. Only needed XYZ offsets change. Every changed mesh is staged/rebuilt
before the whole batch commits as one Undo/Redo command; already-close seams are
no-ops. Alpha, distance, topology, native IDs and unknown data remain independent.
This is position sewing, not normal welding, neighbor generation or mixed-power
resampling. Disconnected, ambiguous, non-manifold, partial and read-only inputs
remain protected.

The native inspector passes281 assertions after one desired three-face eligibility
failure with198 controls passing; focused model2888/13 and full Model322/App50/
GL21/Render28 pass. Current full UI63/64 has only the known untouched Unicode
preference-rename AccessDenied failure; no skip/suppression/retry for green.
Seven builds have zero compiler diagnostics on six held code fingerprints.
Reader/derived-mesh/serializer boundaries and object fields match A5.31; its
corpus evidence is retained, not rerun/re-dated. Use whole A5.36 on copies and keep
A5.35/A5.33/A5.25. Human/Hammer/SDK and complete Source acceptance remain pending.

Retained A5.35 restores bounded authored **`$color` / `$color2` RGB modulation** in known
basic material previews, including models, browsers, UV view and masked terrain.
Normalized literal triples (or byte-scale `{ ... }` triples) multiply together;
alpha/cutout/opacity/editor fade stay separate. Raw images, byte budgets, vertex
layout, geometry and native writes do not change. HDR, arbitrary scalar colors,
proxies and per-pixel tint coupling are not claimed; legacy scalar `1` remains a
neutral base-image omission, not proof of general native scalar semantics.

Same-test desktop GPU3847 passes after59 desired partial-wiring RGB pixel failures.
Full Model316/UI64/App50/GL21/Render28 pass; seven builds have zero compiler
diagnostics on twelve held code fingerprints. Five fragment arms use a fixture
vertex stage; the separate real holder/VBO/Face arm uses synthetic shared Vertex
values, not an actual native cache instance. Reader/
serializer corpus evidence is retained, not re-dated. No new human/Hammer/full
shader/gamma/SDK acceptance. Use whole A5.35 on copies, keep A5.34/A5.33/A5.25.
Full Source support continues.

Retained A5.34 adds standard **WorldVertexTransition blend-modulation masks** to demanded
brush previews. A mounted `$blendmodulatetexture` shapes the two terrain layers
using its red/green data and the stored vertex weight, sharing existing UVs.
Patterned masks, opacity/fade independence and following ordinary materials are
covered. Three images share the existing retained-byte budget; no catalog scan,
vertex-layout, geometry, native save or editing-authority change is introduced.
Transforms, proxies, masked-blending and enabled self-illumination remain refused.

The same real GPU test goes from 128 desired mask-pixel failures to all 3587
assertions passing. Full Model315/UI64/App50/GL21/Render28 pass; seven actual
targets build without compiler diagnostics on eleven held source fingerprints.
This GPU arm uses synthetic shared-cache Vertex values with the real production
holder/VBO/Face shaders, not an actual native mesh/cache instance. VMF reader and
serializer source is unchanged; the A5.31 corpus evidence remains retained, not
rerun/re-dated. No full shader/SDK/Hammer or new owner acceptance is claimed.
Use the whole A5.34 kit on copies and retain whole A5.33/A5.32/A5.25 recovery.
Full native Source support remains in progress.

Retained A5.33 adds **Sew selected displacement position seam** in the face inspector.
Select two compatible native displacement faces with one full shared base edge
and the same power. Sew averages corresponding edge positions using XYZ offsets;
other positions, distance/alpha, base UVs, triangles and IDs stay independent.
Absent offset rows initialize only for a changed seam. Ambiguous, disconnected,
partial/aliased, different-power and read-only data refuse. One Undo restores both;
Save As/reopen and an already-sewn no-op preserve native state/history.

Model177/2 and actual inspector170/1 pass; full Model314/App50 pass. Earlier
UI64 passed; the latest full UI63/64 retains only the untouched known Windows
preference rename failure. No skip/suppression or fix claimed. Current builds
have zero compiler diagnostics on eight fingerprints. The reader/serializer bodies
remain byte-identical to A5.31, whose corpus38/35+same3/38 is retained, not rerun.
No smooth-normal weld, general sculpt/power changes, SDK/compiler/Hammer or human
acceptance is claimed. Full Source support continues; use whole A5.33 on copies,
keep A5.32/A5.31/A5.25 recovery.

Retained A5.32 adds **Read current 3D view into draft** to LIVE native cameras. It reads
this window's active perspective eye and a look target64 units along its heading;
explicit Add/Apply is still required to write. Capture does not move the viewport,
create a record, change active choice, dirty the map or consume pending redo.
2D/invalid/no-provider and guarded modes cannot overwrite the draft or gain writes.
Projection/FOV/roll are not imported. Native-camera UI175/3, full UI64 and App50
pass on nine compiled UI-only fingerprints; the intermittent preference rename
passed THIS run, not a claimed fix. Model312/corpus38/35+same3/38 are retained A5.31
unchanged-core boundaries, not fresh runs. Full Source/human/Hammer acceptance
remains pending; use the whole A5.32 kit on copies and keep whole A5.31/A5.30/A5.25.

Retained A5.31 adds independent **Offset X/Y/Z** fields and **Apply XYZ offset** to the
selected displacement-vertex inspector. Complete native tables edit surgically;
genuinely absent tables need explicit **Initialize zero offset rows** first.
Distance, alpha, base UV positions and triangle layout stay independent. Geometry,
derived normals, bounds and picking follow the offset, with production undo/redo
and preserving Save As/reopen. Partial/empty/case-aliased tables stay protected.
Alpha authoring also now refuses case-aliased table names without guessing.

Offset model checks pass 449 assertions across three cases; the actual inspector
passes 116 including its retained legacy controls. Full Model312/App50 pass.
UI63/64 retains the untouched known Windows preference Unicode-rename failure;
its prior isolated failure remains retained evidence, not a fresh pass. Five
actual targets build without compiler diagnostics. Fresh corpus controls are
38 document /35 strict with the same three reasons /38 preview, with acting edit
probes and all original hashes unchanged. Nine compiled fingerprints and direct
parent review do not establish human/Hammer, full branch, sculpt/sew or GPU parity.
Use the whole A5.31 kit on copies; retain whole A5.30/A5.29 and owner-confirmed
A5.25 recovery. Full Source support remains in progress.

Retained A5.30 adds a **LIVE native cameras** panel beneath map properties in the Map
inspector. On an editable native VMF/copy it edits eye/look XYZ, appends/deletes
records, sets/removes the stored active-camera field and removes a supported
controller through normal undo/redo and Save As. Look is an absolute target, not
a direction. Deleting before the active record remaps its ordinal; deleting the
active record explicitly clears it. This is not capture-current-view, viewport
navigation or projection/FOV import. The saved Source Tools dialog stays read-only.

Historical A5.30 five-target builds have zero compiler warning/error lines. Its Model262
and live UI136 assertions pass; full Model309 and App50 pass. Full UI is63/64:
the untouched known Windows QPreferenceStore Unicode-fixture rename also fails
isolated, without a skip or suppression. Fresh production-checker corpus controls
are38 document /35 strict+same3 reasons /38 preview, with actual value-edit probes
and all38 original hashes unchanged. Seventeen compiled fingerprints and direct
parent review are not independent/Hammer/human or all-layout acceptance. Use the
whole A5.30 kit on copies; retain whole A5.29 and owner-confirmed A5.25 recovery.
Full Source support remains in progress.

Retained A5.29 adds **Run -> Source Tools (Saved VMF)...**, independent of Compile, for
saved native VMFs including explicitly read-only previews. It inspects the saved
snapshot without saving current drafts, creating a builder or enabling Compile /
Launch. Reopening the entry reuses that path's dialog and review state. New unsaved
and non-native maps are refused. The custom-package tab now exposes its local
Generic/unknown, CSS20 or Strata25 optional-BSP contract; changing it invalidates
plan approval, not global build settings. Existing rights/budget/header guards stay.

Historical A5.29 product/UI builds have zero compiler warning/error lines. Its
Tools132 and native Qt menu-to-dialog-to-root camera75 pass; the then offscreen
UI suite is61/61. Eight compiled code fingerprints and direct parent review do
not establish independent/Hammer, human, all-layout or performance acceptance.
App50 is retained A5.28 evidence; Model299/Render28/GL21/GPU2693 are retained
A5.27 boundaries, not new runs. Use the whole A5.29 kit on copies and retain whole
A5.28 and owner-confirmed A5.25 recovery. Full Source support remains in progress.

Retained A5.28 adds **Go to camera view** beside the unchanged **Go to camera eye** in
saved native metadata. It uses the saved eye and look direction without editing
camera records, active camera, geometry, history or file bytes. Projection/zoom
stay current; unsafe/missing/degenerate targets remain disabled. Direction is
normalized in double before float conversion, including close targets at large
eye coordinates. Opposite/vertical views and pending position animation act.

Historical A5.28 product/UI builds, Tools118/MapWindow26 and full UI60/App50
pass on18 compiled fingerprints. Its separate dialog/root arms did not establish
a single clicked-through GUI path; A5.29 above now covers that direct entry in
both editable and read-only modes. These are not human/Hammer acceptance.

Retained A5.27 previews finite scalar VMT `$alpha`0..1 on supported basic shaders
with explicit `$translucent 1` and no cutout/terrain layers. The multiplier travels
with demanded brush and prop pixels, including inherited Patch values; image
bytes/budgets and native geometry/save permissions stay unchanged. Strict mode,
missing translucency, cutout/terrain combinations, invalid/repeated/block values
and proxies still refuse. Zero really is invisible; this is not the unsupported
zero alpha-test-reference sentinel or terrain blend weight.

Actual seven-target build has no compiler warning/error lines; focused material136,
brush/prop10224 and shared-Vertex/production-VBO GPU2693 assertions pass. Full
Model299/UI59/App50/Render28/GL21 pass. Parent review is not independent/Hammer,
new human or full shader acceptance. Use the whole A5.27 kit on copies, keep
whole A5.26 and owner-confirmed A5.25 as recovery; full Source support is ongoing.

Retained A5.26 adds **Initialize zero alpha rows** for a supported displacement whose
native `alphas` table is entirely absent. This deliberate action enables normal
per-sample editing without moving terrain. Present empty/partial/unknown data
is not repaired. Initialization is a separate undo step from surrounding height
and alpha edits; Save As/reopen and exact history preserve geometry and source.
Displacement clone/topology/paint permissions are not widened. Actual seven-target
build has zero compiler warning/error lines; full Model298/UI59/App50/Render28/
GL21 pass. Prior intermittent preference failures remain unfixed. Parent review
is not independent/Hammer or human acceptance. Use whole A5.26 on copies; keep
the owner-confirmed whole A5.25 kit as recovery. Full Source support is ongoing.

Retained A5.25 fixes **scrambled brush geometry introduced by A5.24**: the cache gained a
terrain-weight component but the upload holder still used the old32-byte vertex.
The holder now uses the cache's full36-byte type, and typed copying makes future
producer/consumer mismatches a compile error. Actual production upload141 and real
packed-VBO GPU2597 checks pass. The owner's unusable A5.24 view is a confirmed
failed observation; **avoid A5.24**, keep A5.23 as recovery, and use copied VMFs.
The owner confirmed A5.25's requested same-map geometry/edges view works, not
other editing, maps/performance or Hammer behavior. Prior draw-count/shader checks
missed this byte-layout boundary. Native data/edit/save guards are unchanged.

Retained A5.24 adds **basic WorldVertexTransition terrain blending**. Mounted VMTs can
supply two VTF layers; native displacement alpha0..255 blends first-to-second
using the existing UVs, independently of image opacity and editor fade. The
selected-face alpha controls update that preview through normal undo/redo.
This is a bounded linear preview, not blend masks/transforms, bump/detail/specular
shading, paint/smoothing or full Source renderer parity. Strict material readers
remain strict and native geometry/save permissions are unchanged. Current full
Model296, GL21, UI59, App50 and Render28 pass; real GPU controls pass2580 assertions
and all seven build targets have zero warnings/errors. The prior intermittent
Windows preference failure is not established fixed. Parent review is not
independent visual/Hammer acceptance; use copies and keep the whole A5.23 kit.

Retained A5.23 adds **stored displacement alpha weights (0..255)** in the selected-face
inspector, independently of distance/height. Complete original rows only: one
explicit Apply supports no-op, native Save As/reopen and exact undo/redo without
changing terrain positions/normals/bounds/picking. Missing alpha does not disable
valid height editing. This is not full Source material blending, paint/smoothing,
missing-row creation or topology. Model294/294 and the inspector pass; full UI58/59
retains the known unchanged Windows preference rename failure. Actual client/
checker/test builds have zero new compiler diagnostics; parent review is not
independent Hammer/owner acceptance. Keep the whole A5.22 kit as recovery.

Retained A5.21/A5.22 add live native manual-visgroup tree/membership/Show/Hide and
explicit own-record RGB, not automatic/wrapper visibility or member object tint.
See [current alpha instructions](docs/sourcebroom/ALPHA.md),
[tool limits](docs/sourcebroom/SOURCE_TOOLS.md) and [pending human checks](lextest.md).
Complete Source support and a general release remain unclaimed.

Retained A5.20 enables **duplication and deletion of ordinary non-terrain brushes with
validated point_data or vertices_plus polygons**, including supported whole/partial
brush entities and safe brush additions to those entities. Copies retain stable
new native IDs and remain movable, duplicable and removable after Save As/reopen.
Both actual map variants passed the acted ownership/history path (128 assertions);
full model260/260, affected91 and App50 pass with zero new compiler warnings.
Unknown/malformed caches, displacement ownership, cached-member groups, reparenting,
clipping and topology remain guarded. Human/Hammer retry pending; keep whole A5.19
as recovery. This is not complete Source support.

Retained A5.19 lets already-parsed **displacement terrain and its native polygon cache**
move together: typed translation, proper rotation and positive uniform scaling.
Both actual map variants passed a production-discovered terrain-brush move/save/
reopen/further-edit/undo/redo path. Existing exact shared-frame, base/mesh, cache,
reference and opacity guards remain; no new mesh schema or tolerance is admitted.
Full model252/252, affected83, actual-map61 assertions and App50 pass with no new
compiler warnings. Human retry pending; keep whole A5.18 as recovery.

Retained A5.18 adds the corresponding **Hammer++ vertices_plus** content-edit path and
strictly admits the observed scalar preview-settings roots without rewriting them.
Both the original Strata map and its native-ID-matched Hammer++ counterpart passed
real Map move/save/reopen/further-edit/undo/redo checks. Polygon caches use exact
validated-block allowances, not a broad opaque whitelist. Full model249/249,
affected80, actual-map54 assertions and App50 pass; production builds have no new
warnings. Mixed caches, mirrors/topology and nonempty LUT/texlight/background
settings remain guarded. Owner/Hammer retry is pending; keep whole A5.17 as recovery.

Retained A5.17 fixes an actual Strata VMF brush-edit refusal caused by native **point_data**
face polygons. Supported movement, rotation, positive scaling, material/UV and
boundary edits keep those cached vertices synchronized without re-exporting VMF.
Only unchanged face/vertex incidence and winding are admitted; unknown/malformed
caches, mirrors, topology changes, and point-data clone/delete/group/clip remain
protected. Hammer++ **vertices_plus** is a different, still-unsupported schema.
The exact reported brush passed real Map move/Save As/reopen/undo/redo; full model
246/246, affected77 and App50 pass with zero new compiler warnings. Corpus load and
metadata-edit checks are NOT arbitrary brush-edit acceptance. Human retry is pending;
keep the whole A5.16 kit as recovery. Full Source support is not claimed.

Retained A5.16 adds a **live native cordon editor** beside map properties. Edit modern
loaded/new records, multiple boxes, names and optional activation; legacy bounds,
activation and removal stay in their original form. The editor shows UNSAVED state,
uses document-scoped handles, supports atomic Apply/Fit/undo/redo and preserves
untouched source text. It does **not** clip the viewport or guarantee external
compiler-region behavior. Preview/unsupported/ambiguous controllers remain guarded.
Full model243, post-helper-rename model24, full App50 and scoped affected UI13 pass;
actual app/checker/UI builds have no new compiler warnings and independent review
found no focused blockers. Owner/Hammer interpretation remains pending. Keep the
whole A5.15 kit as recovery, without merging DLLs.

Retained A5.15 adds native **Group/Ungroup** through the existing actions for supported
loaded, fresh and duplicated ordinary groups. Nested groups, plain world brushes
and whole ordinary entities retain native membership/IDs without changing VMF
lexical ownership. Undo/redo restores exact live nodes, sibling order and selection;
reopening follows deterministic native lexical order, not arbitrary selection order.
Native labels are derived as `Group <id>`; rename, visgroup/layer/hidden/linked
instance authoring remain unavailable. Ambiguous components stay preserved and
uneditable without blocking independent ordinary brushes; true opaque geometry
references remain guarded. Full model219/App50 and affected UI5 pass, actual app/
checker/UI builds have no new compiler warnings, and focused independent review
found no remaining blockers. Owner/Hammer acceptance remains pending. Keep the
whole A5.14 kit as recovery; never merge DLL sets.

The retained A5.14 candidate adds **BOTH-halves native clipping** for visible loaded,
fresh/template and duplicated plain brushes, world-owned or in supported plain
brush entities. Front keeps the original solid; Back is a new same-parent sibling
with stable remapped IDs. One batch admission/command preserves undo/redo, source
attributes and native save/reopen; no-op subjects remain untouched. Actual native
preview cut material/UV parity is now tested and repaired, including first-nearest
normal ties. Front/Back and its narrow retry certificate remain; generic failed
redo/undo/transaction policies do not change. Displacements, other CSG/arbitrary
topology and hidden/opaque/reference ambiguity remain guarded. Portable provenance
belongs to the candidate receipt; owner/Hammer acceptance remains pending.
Keep the whole A5.13 kit as recovery.

It retains A5.11's **positive uniform displacement scaling**, static Source
model **bodygroup selection**, and short safe-save transaction names for valid
Windows filenames near the path budget. Native movement/rotation, UV locks,
distance editing, undo and preserving saves remain available. Body choices agree
across rendering, picking, bounds and caches without duplicating GPU geometry for
every body/skin combination. Keep A5.10 as unmerged recovery.
Unsafe numeric overflow/precision loss refuses before mutation. Nonuniform scale,
shear/flip, sculpt/create/power/sew, blend materials, animation and full Source
support remain incomplete. See roadmap/validation and the package receipt for
source versus portable checks. Native appearance/Hammer acceptance and the known
untouched Windows preference-test failure remain pending/unfixed.

Strict editable loading still constructs **35/38** supplied maps. After explicit
permission, a clearly labelled **read-only compatibility preview** opens all
**38/38**, preserving duplicate IDs and original bytes while counting any solids
it cannot project. It does not repair data or pretend that omitted geometry is
present. Editing, normal save, export and compile are disabled in this mode;
**Save unchanged native copy** creates a new byte-identical file only. All
**38/38** remain lossless at the document level.

- [Try the Windows alpha and understand its limits](docs/sourcebroom/ALPHA.md)
- [Native authoring, properties, outputs, props, metadata and custom packages](docs/sourcebroom/SOURCE_TOOLS.md)
- [Measured validation and pending acceptance](docs/sourcebroom/VALIDATION.md)
- [Ordered alpha roadmap and acceptance gates](docs/sourcebroom/ROADMAP.md)
- [Development, build, and preservation contract](docs/sourcebroom/DEVELOPMENT.md)

VMF will remain the authoritative editable file, not an export through Quake MAP.
Valve assets, compiler executables, and user maps are not bundled. The upstream
GPL-3.0-or-later license and attribution are retained.

---

## Upstream TrenchBroom

[![TrenchBroom Icon](app/TrenchBroom/resources/graphics/images/AppIcon.png)](https://www.youtube.com/watch?v=shcAvnYp9ow)

TrenchBroom is a modern cross-platform level editor for Quake-engine based games.

- Trailer:   https://www.youtube.com/watch?v=shcAvnYp9ow
- Website:   https://github.com/TrenchBroom/TrenchBroom
- Discord:   https://discord.gg/WGf9uve
- Mastodon:  https://mastodon.gamedev.place/@trenchbroom
- Bluesky:   https://bsky.app/profile/trenchbroom.bsky.social
- Video Tutorial Series:  https://www.youtube.com/playlist?list=PLgDKRPte5Y0AZ_K_PZbWbgBAEt5xf74aE
- Manual:    https://trenchbroom.github.io/manual/latest

## Features
* **General**
  - Full support for editing in 3D and in up to three 2D views
  - High performance renderer with support for huge maps
  - Unlimited Undo and Redo
  - Macro-like command repetition
  - Issue browser with automatic quick fixes
  - Point file support
  - Automatic backups
  - .obj file export
  - Free and cross platform
* **Brush Editing**
  - Robust vertex editing with edge and face splitting and manipulating multiple vertices together
  - Clipping tool with two and three points
  - Scaling and shearing tools
  - CSG operations: merge, subtract, intersect
  - UV view for easy texture manipulations
  - Precise texture lock for all brush editing operations
  - Multiple material collections
* **Entity Editing**
  - Entity browser with drag and drop support
  - Support for FGD and DEF files for entity definitions
  - Mod support
  - Entity link visualization
  - Displays 3D models in the editor
  - Smart entity property editors
* **Supported Games**
  - Quake (Standard and Valve 220 file formats)
  - Quake 2
  - Quake 3 (partial, no patches or brush primitives yet)
  - Hexen 2
  - Daikatana
  - Generic (for custom engines)
  - More games can be supported with custom game configurations


## Releases

Binary builds are available from [releases](https://github.com/kduske/TrenchBroom/releases).

## Compiling

Read [BUILD.md](BUILD.md) for instructions.

# Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md) for more information.

# Credits
- [Qt](https://www.qt.io/)
- [FreeType](https://www.freetype.org/)
- [FreeImage](https://freeimage.sourceforge.io/)
- [TinyXML](http://www.grinninglizard.com/tinyxml/)
- miniz
- [Assimp](https://www.assimp.org/)
- [Catch2](https://github.com/catchorg/Catch2)
- [CMake](https://cmake.org/)
- [Pandoc](https://www.pandoc.org/)
- Quake icons by [Th3 ProphetMan](https://www.deviantart.com/th3-prophetman)
- Hexen 2 icon by [thedoctor45](https://www.deviantart.com/thedoctor45)
- [Source Sans Pro](https://fonts.google.com/specimen/Source+Sans+Pro) font

## Changes

See [releases](https://github.com/TrenchBroom/TrenchBroom/releases) for latest changes.

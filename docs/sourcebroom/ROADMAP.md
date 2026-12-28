# SourceBroom alpha roadmap

## Several faces, one ramp end — 2026-12-27

The [Surf Ramp Builder](SURF_RAMP_BUILDER.md) can continue adjoining coplanar faces
as one convex outline. Turns, slopes and banks use the full width. The first join
stays flush with the original brushes. Tested on Linux with synthetic VMFs and the
offscreen editor; [manual checks and riding the join](../../lextest.md) are pending.

## Decals, direction keys and a simpler ramp builder — 2026-12-27

- `infodecal` shows its image on the surfaces it touches, and its texture is
  [chosen by sight](SOURCE_TOOLS.md#decals). Brushes only, not displacements or models.
- `info_overlay` can be [placed, seen, moved, rotated and resized](SOURCE_TOOLS.md#overlays).
  Maps with overlays no longer refuse brush edits. Transitions between overlays and
  dragging single corners are still open.
- Every key that the FGD declares as an `angle`, such as `trigger_setspeed`'s, gets the
  3D direction arrows. Written angles are clean decimals.
- Searching for an entity class finds any part of its name.
- The [Surf Ramp Builder](SURF_RAMP_BUILDER.md) was rebuilt around pieces, sizes and
  levels, resumes where you left off, and uses a new generator. This replaces the
  segment length, resampling and rounding options described further down.

Automated tests passed on Linux (**1054/1054**) and in CI on Windows (**1056/1056**).
Decals, overlays, the decal picker and the ramp
preview were also inspected in a real 3D view with installed game content. Seam quality
is **simulated** only. [Checks in the editor and in game](../../lextest.md) are pending.

## Skybox picker, surf presets and VMF checks — 2026-12-24

[Browse mounted skyboxes](SOURCE_TOOLS.md#skybox-and-world-settings) by image
or name. [Surf presets](SOURCE_TOOLS.md#surf-presets-and-trigger-overlays) create
native teleport pairs, numbered stages, fall resets, named checkpoint points and
boosters. Trigger outlines follow visible solids. The on-demand VMF check reports
protected data, load warnings and literal teleport issues. Automated Linux tests
passed; [manual editor and game checks](../../lextest.md) remain pending.

## Common VMF triggers and destinations — 2026-12-24

The bundled Source definitions now include `trigger_teleport` and `trigger_hurt`.
The [compact inspector](SOURCE_TOOLS.md#entity-properties-and-ordered-outputs)
shows common trigger settings and the skybox even when their keys are absent.
VMF destination completion and keyvalue links recognize named custom entities.
Linux synthetic checks passed; game-specific trigger behavior remains unverified.

## VMF layers and world skybox — 2026-12-24

The [Layers panel](SOURCE_TOOLS.md#layers-vmf-visgroups) creates named Hammer
visgroups and assigns objects without converting the map.
These are overlapping memberships, not exclusive TrenchBroom layers. Editing or
removing worldspawn `skyname` no longer requires interpreting unrelated opaque
blocks. Linux synthetic save/reopen and history checks passed; real-map and
Hammer verification remain open.

## Placed VMF entities — 2026-12-22

[Entity Report](SOURCE_TOOLS.md#entity-report-find-placed-entities) lists placed
entities, including hidden objects, separately from the placement catalogue.
Search properties and outputs, inspect supported models, frame locations
without disturbing selection, or send eligible rows to the Entity inspector.
Linux synthetic UI and preview framebuffer checks passed; desktop and real-map
acceptance remain open. This does not broaden VMF editing or preview permissions.

## Surf authoring: entity previews and ramp materials — 2026-12-14

Native Source maps now show light RGB and a subdued sun ambient rim, use a
feet-anchored surf standing hull for the three player/destination helpers and
apply additive blending only to the teleport helper’s floor ring. The entity browser turns the two player thumbnails,
not placed entities. Basic FGD hints, an explicit missing-only surf light preset
and opt-in outputs simplify the [inspector](SOURCE_TOOLS.md).

The [Surf Ramp Builder](SURF_RAMP_BUILDER.md) extends each side's material,
nodraws new hidden caps, combines consecutive straight sections and can project
stripes through bends from the seed’s current placement. On an existing open
strip the first selected face anchors the texture, even in the middle.
Verified with synthetic native save/reopen, history, Qt and OpenGL tests; no
claim of perfect nonlinear UV warping, compiled gameplay or cross-game asset
availability. Check installed artwork and play-test the compiled ramp in game.

## First downloadable release and self-update — 2026-11-29

A7 packaging: SourceBroom now has its own semantic versions (`v0.1.0` tags; upstream
TrenchBroom tags are ignored) and a GitHub Actions pipeline on `main` and `v*` tags
that builds the Windows zip (now bundling the MSVC runtime) and the Linux AppImage
zip in the pinned Ubuntu 22.04 container, then creates a **draft** release with
[RELEASE_NOTES.md](RELEASE_NOTES.md) as its capability/limitation checklist. The
in-app updater is re-enabled and points at `ProtoAus/SourceBroom`. Process and update
contract: [RELEASING.md](RELEASING.md).

Verified locally: full offscreen CTest **991/991** after a full rebuild (it exposed and
fixed a stale `convertToString` expectation), version derivation in a scratch
repository, and the Linux replace-and-restart script with `unzip`, `bsdtar` and
`python3` extraction. **Not yet verified:** a clean Windows PC start, and a real
self-update, which first becomes possible with the release after the first published
one.

The first CI runs on the fork (the first Windows build since 17 Nov, and the first
GCC 13/Qt 6.10 and stdlib-hardened builds of the Linux-era work) found and fixed:
selecting a face whose stored texture axes project inside the face plane made the UV
view dereference a failed matrix inversion (undefined behaviour; now projects along
the normal); BSP publication could not commit on Windows, so Build never delivered
the map there; and Linux-written tests assumed text-mode files, an 8.3-free TEMP,
libstdc++ number parsing and null-pointer formatting. The AppImage no longer carries
a duplicate ~60 MB staging copy.

## Make Structural, Snap Vertices and surf-ramp seams — 2026-11-25

**Make Structural** now works on native VMF maps: selected plain solids of a brush
entity (for example `func_detail`) return to world with the same solid and side IDs,
editor/visgroup data and validated Hammer++/Strata polygon caches. An emptied owner
entity is removed through the ordinary removal admission; a partially emptied owner
keeps its remaining solids. Undo, redo, save and reopen are exact. Previously every
native reparent except wrapping into a *new* entity was refused, so the command
silently did nothing.

**Snap Vertices to Integer / Grid** now uses the native handle-edit admission, like
the vertex tool. Snapping that splits or merges faces allocates fresh native sides;
previously the generic swap refused any side change and nothing moved.

**Surf Ramp Builder seams:** straight sections are single brushes, the default
maximum segment length is 256 (curves are sampled by angle), and sections whose
cells would contain a plane inside VBSP's ~0.26° axis-snap window are resampled.
The rounding option is now documented as harmful for curved/inclined/banked ramps.
Evidence is a seam-collision **simulation** (VBSP plane emulation plus the
Quake/Source box trace), not compiler or in-game acceptance; see
`SURF_RAMP_BUILDER.md`. Editor rebuilt; full offscreen CTest **991/991** pass;
details in `DEVELOPMENT.md`. Owner checks are listed in `lextest.md`.

## Rebuild confirmation and Tools++ readout — verified 2026-11-22

The misleading unchanged-VMF/failed-compilation wording is replaced by an explicit
**rebuild from the saved VMF** overwrite question, with conditional old-BSP retention.
This was pre-build explanatory text, not an actual dirty-state/failure check. Fresh
saved-input staging, default-No consent and publication safeguards remain intact.
Compiler output now strips split ANSI terminal metadata per pipe/process, keeps
warnings readable, normalizes line endings and uses a fixed-width font. VRAD RGB
statistics no longer become false map-position links; real diagnostic navigation
remains supported. Editor rebuilt; focused synthetic tests **8/8**, full offscreen
UI **200/200** pass. No original map/SDK changes or installed-compiler/native-window
acceptance claimed; see `DEVELOPMENT.md`.

## End-profile Surf Ramp Builder — implemented / automated checks 2026-11-22

Select one editable ordinary Source brush **end face**, then open **Tools → Surf
Ramp Builder…**. The floating track-builder popup previews a solid profile sweep
with left/right, up/down and bank controls; editable angles include custom/larger
turns, not just 45°. Arc length, resolution, optional integer rounding, riding
material and wireframe are adjustable. Next/Back stage a multi-section route;
Build inserts the entire ghost as one undo step. Navigation and Build/Cancel stay
accessible in a fixed footer while secondary controls scroll.

Shared station vertices, reconstructed cap validation, convex-cell checks,
bounds/budget limits and positive-volume overlap refusal reject bad routes rather
than leaving gaps or dropping cells. Preview does not register native IDs or write
history. The source brush and existing native preservation/admission rules remain
unchanged. Content retirement, foreign nested transaction ownership and rapid
popup reopen have explicit regressions and reviewed lifetime guards.

Editor rebuilt; full App **81/81**, full offscreen UI **200/200**, and the extended
Source/native/transaction/legacy-Map model slice **292/292** pass (**573/573**).
The model slice includes **8** geometry cases; App includes **6** integration cases.
Independent geometry and integration reviews completed; discovered issues were
fixed, and fresh safety follow-up found no remaining issues. An offscreen widget
capture was inspected. **Native Wayland/XWayland viewport/window validation remains
pending** because an agreed shared-GPU window was unavailable; no native GPU test
was launched. ASan, owner-map replay/visual acceptance, Hammer/compiler and in-game
collision acceptance are not established. Output is faceted native brushes, not a
guarantee of analytically smooth collision or absence of Source ramp bugs. No
package/deployment or original user-map changes. See `SURF_RAMP_BUILDER.md` for use,
angle conventions and refusal boundaries.

## Default direction-row crash fix — verified 2026-11-22

Selecting an absent `pushdir` represented by its FGD default no longer rejects
intent recursively inside its notifier. Deferred, lifetime-owned synchronization
rechecks document/transaction freshness and current eligibility. All four allowed
direction keys may borrow a valid editable definition default without changing
native data; a changed drag materializes only that key and undo restores absence.
Missing/malformed defaults and read-only/ambiguous targets still refuse safely.
This supersedes the earlier existing-property-only boundary below.

The editor is rebuilt. App **75/75**, model/native slice **263/263**, offscreen UI
**199/199**, and native direction controls **2/2 Wayland + 2/2 XWayland** pass. The
default-trigger Wayland control passes another **10 consecutive** repetitions.
The original recursive-notifier assertion was reproduced by the regression before
the fix. Only synthetic interaction fixtures were used; owner maps/crash backups
remain untouched. Exact owner-session replay, packaging and visual acceptance
are not claimed. See `DEVELOPMENT.md` for semantics and validation boundaries.

## Selected direction-property arrows — verified 2026-11-21

Click an existing `angle`, `angles`, `pushdir`, or `movedir` row for a single
editable Source entity to show a labelled 3D aiming arrow and rotation rings.
Scalar yaw and Source Up/Down modes are explicit; full Euler rotation preserves
roll. Only that property changes, never brush geometry or other direction keys.
Completed drags undo separately; cancellation, no-ops, foreign scopes, reload and
document retirement are guarded. Model-driven row restoration is not user intent.

Source Outputs popups now fit their longest choice within the current monitor
without widening the compact columns; oversized choices remain scrollable rather
than ellipsized. Editor/affected targets built; App **74/74**, model/native slice
**263/263**, UI **198/198**, native XWayland direction/output controls **2/2** pass.
This is opt-in existing-property editing in 3D, not arbitrary-key detection,
2D gizmos, all-entity arrows, or a native Wayland/owner-map acceptance claim.


## Entity picker/output UX and lightmap follow-up — 2026-11-21

The lightmap wand now switches density visuals **off** when clicked again. The
editable scale popup stays open instead of committing on popup focus loss, and
custom numeric input is not silently completed into another scale.

The inspector's **Browse Source props** button is removed. Double-click either
cell of a selected entity's `model` property, or the selected model entity in 3D,
to open the existing picker on its model. Eligible non-prop classic-MDL slots are
recognized through the FGD model expression; fixed icons and sprite/material
slots are not guessed to be replaceable. The View-menu browser remains available
for discovery/new placement. Visible help/status text is condensed.

MDL header/body-table inspection excludes proven geometry-free animation libraries
from the catalogue, not names containing “gestures” or “postures”. Visible body
variants remain; invalid/unsupported body metadata is retained for diagnostics.
Known-empty loads use a valid empty renderer without demanding VTX/VVD sidecars.

Source output columns stretch across the inspector, have distinct explanatory
header/cell tooltips, and offer editable suggestions from emitter outputs, map
targetnames and the resolved target's FGD inputs. Arbitrary/custom values remain
supported; parameter examples are suggestions, not exhaustive runtime validation.
Native row order, duplicate events, untouched lexical fields and comma/ESC history
remain guarded. Spawnflags were found by the owner and are unchanged.

Validation: application/affected targets built; full App **70/70**, model
**475/475**, renderer **29/29**, offscreen UI **197/197** (**771/771**) pass. Two
additional native XCB controls pass real popup/custom input/wand toggling and
property/viewport picker gestures, painter priority, no-edit opening and undo.
Independent bounded review findings were corrected and rechecked. Owner assets,
Wayland and visual acceptance were not established. A selected-key direction
arrow/rotation-ring gizmo is **proposed, not implemented**; exact keys/conventions
await owner clarification.

## Live Source lightmap-scale controls and seam-button placement — 2026-11-21

**Sew** now sits immediately left of displacement **Wireframe** in the existing
Shape-row settings, rather than underneath the texture inspector. Native seam
admission and undo are retained.

Source **View Options → Show lightmap scale** displays a per-face shaded luxel grid,
independent of texture UV scale. The adjacent controls are **wand / scale / View
Options**. Choosing a scale applies it to selected faces, or all faces of selected
brushes; with no selection it changes only the document's paint setting. The wand
paints eligible 3D faces live during a drag, with one undo per stroke. Escape
cancels an in-progress stroke or exits the mode. This is density visualization,
not baked-lighting display or a lightmap compiler.

Native VMF scalar emission/history, unknown/repeated-field preservation, guarded
CSG metadata inheritance and renderer vertex bindings are covered by synthetic
controls. Built application and affected test targets; complete affected suites
pass: App **70/70**, model **474/474**, renderer **29/29**, offscreen UI **193/193**.
An additional native XCB control passes checkbox/bulk edits, first-click painting,
8/64 grid framebuffers, live two-face drag, Escape exit and undo restoration.
Wayland, owner visual acceptance and Hammer/VRAD compilation remain unverified.
See `DEVELOPMENT.md` for boundaries.

## Owner clarification: UV mover, compact Browse/Create, selected support sides — 2026-11-21

The UV visual mover is restored with a guaranteed preview height. Only its added
inner UV/offset splitter stays removed; the ordinary inspector/material-browser
splitter is restored. Source offset/scale columns now fit a narrow inspector.
Displacement Create is compact and left-aligned on Shape. **Browse** joins the
bottom Name / Group / Used / Show controls, with a smaller search field and unified
native text-button heights/popup arrows. Selected displacement brushes no longer
reveal support-face fills; ordinary selection/tag behavior is retained.

Built application/UI/renderer targets; offscreen UI **192/192**, renderer **29/29**,
and native XCB inspector/Create layout controls (**67 / 29** assertions) pass;
synthetic native screenshots visually inspected. Wayland/exact owner crash input
and owner visual acceptance remain unverified.

The lightmap-scale audit at this checkpoint found preservation/inheritance only.
The later lightmap-controls follow-up above supersedes that limitation; it was not
part of this earlier UV-panel correction. Details: `DEVELOPMENT.md`.

## Displacement Shape-row and texture-panel follow-up — 2026-11-21

Displacement Create (with power) and the selection's paint settings now occupy the
existing Shape row to the right of its label/icons, rather than the face inspector
or a new viewport row. Source texture settings/UV/material picker no longer have
draggable splitters. Native creation guards, document-local brush settings, Sew
and non-Source layouts are retained.

Selection-driven bar visibility is deferred out of OpenGL painting/composition;
recent dumps showed a dangling Qt QRhi resource, consistent with the old synchronous
viewport-resizing path. Invalid paint-mode settings fail closed. Full offscreen UI
**191/191** and native XCB composition **30 cycles / 92 frame swaps / 260 assertions**
pass. Wayland test-window exposure failed, so native Wayland and the owner's exact
crash sequence remain unverified. Details and boundaries: `DEVELOPMENT.md`.

## Installed Source profile and compiler-form follow-up — 2026-11-19

Momentum/CSS default to matching installed FGDs when available; Generic retains
bundled generic definitions and uses HL2's actual icon, superseding the earlier
HL1 lambda artwork. Native source/material choices share installed/Steam shortcut
icons; explicit custom art remains authoritative and icon size caps stay intact.
New HL2/TF2/BMS/Portal1/2/L4D1/2 editor/content profiles join the original three.
The selection suffix is gone, not the experimental backend metadata or admission
gates. Matching installed authoring definitions are preferred; missing ones retain
the generic fallback. This does not certify those games' compiler/runtime branches.

The compile form has shorter labels/status and hover details; empty unconfigured
setups select discovered compatible Tools++ automatically. Configured manual paths
and per-family argument drafts are preserved; stale ready state after path edits
is fixed. Momentum's BSP20 opt-in and download consent remain explicit. Model
**248/248**, UI **167/167**, packaging **6/6**, staged install **35 checks**, real
installed-icon read-only **9/9**, real Momentum/CSS FGD-path metadata **2/2** pass.
No real map writes, game launch, Windows runtime or visual acceptance is claimed.
Owner's subsequent compiler/save-state/layout/SDK requests are queued explicitly
in `BACKLOG.md`; see DEVELOPMENT.md and SOURCE_BUILD.md for boundaries.

## Linux compile-output UX follow-up — 2026-11-19

Generic Source uses the existing lambda logo, not the installed CSS icon; the
Source-only package includes the artwork. CSS stays its original size and
Momentum remains downscaled only. Build defaults to the selected build/runtime
game's `maps` folder, with an explicit custom-directory option, visible exact
next/last output paths and **Open compiled folder**. Public BSP basenames retain
the sanitized saved-map name without random suffixes; only internal compiler
attempt directories remain unique. Existing output needs one-attempt default-No
consent and unchanged path/content/file identity. Compiler failure preserves old
output; failed delivery retains the validated staged BSP. Build & Play publishes
its runtime copy before launch. No BSP permission/admission gate was relaxed.

Full offscreen UI **165/165**, packaging fixtures **6/6** and staged Linux install
**28 checks** pass. No fresh real-map/gameplay, Windows runtime, owner visual or
AppImage publication acceptance is claimed. See SOURCE_BUILD.md and DEVELOPMENT.md.

## Linux UX follow-up — native Ctrl+Shift, VMF names and compiler setup

Ctrl+Shift face dragging now creates adjoining native ordinary brushes outward,
using additive typed CSG admission without removing the originals. Inward dragging
uses the existing native Both-clip admission, retaining the original keeper and
adding a sibling. Generated solid/side identities, Valve UVs, owner/visgroup state,
preview reversal/zero/cancel and history remain native, not a MAP conversion.
Unsupported displacement/opaque topology still refuses as a batch. Synthetic
loaded cube/wedge and freshly drawn 2D/3D gesture controls cover these paths; this
is not arbitrary-map, Hammer or owner visual acceptance.

Source game icons retain the original CSS32 logical size; Momentum64 is halved,
not CSS enlarged. Non-Source icons and installed assets are untouched. Native
Save As supplies Qt's `.vmf` suffix before overwrite confirmation, refuses explicit
wrong extensions, and prompts older extensionless saves for a new VMF path before
Build. Source-only profiles route extensionless autodetection to the native reader;
explicit/multi-format dispatch and build/file-preservation guards remain intact.

A complete discovered Tools++ trio can be selected without a compiler file picker.
Linux x86-64 has an explicit default-No, direct-publisher download action with a
compiled SHA256 pin, bounded HTTPS/redirect/timeout/cancel handling and strict
private-temp archive installation. No startup download, bundled binaries/game
assets, compiler execution during setup or automatic Momentum BSP25 promise.
Momentum requires the existing explicit BSP20 compatibility opt-in. Offline fake
network/archive controls and the pinned official archive's temporary extraction
are checked; downloaded compiler/runtime acceptance is not claimed. See
[DEVELOPMENT.md](DEVELOPMENT.md) and [SOURCE_BUILD.md](SOURCE_BUILD.md).

## Linux follow-up — actual local AppImage and desktop controls

A runnable local `../build/SourceBroom.AppImage` is now built and checked, not installed
or published. Fixes include Qt's launcher/plugin/resource base, CPack-owned output
handoff and explicit observed X11 StartupWMClass. Image-only acceptance mode avoids
an extra release ZIP; default ZIP remains covered by fixture tests. Legacy profile,
resource, executable and VMF/MAP identity remain. No editor/save/admission change.

Staged28checks, actual image39/backend, mounted6backend/theme combinations and6Python
regressions pass. Bundled Qt/GL8app-scale samples record actual DPR/framebuffers;
Source quality43assertions×8 and synthetic edit/drag/undo100/backend pass. Real portal
OpenFile/Close is observed for the probe's own sender, but explicit cleanup is not
physical Cancel. XCB packaged-editor normal close passes; Wayland startup is observed
before controlled termination, not normal close. Physical input/picker/grouping,
monitor transitions, suspend/resume and broad operator acceptance remain.

This host build needsGLIBC2.43; **not cross-distribution release certification**.
Use an older supported baseline for release packaging. Earlier full873core results
remain historical; no unrelated core-suite rerun is claimed for packaging/tool changes.
Details/reproduction: [LINUX_PERFORMANCE.md](LINUX_PERFORMANCE.md),
[DEVELOPMENT.md](DEVELOPMENT.md), [VALIDATION.md](VALIDATION.md).

## Linux follow-up — early VPK payload refusal

The existing per-entry VPK combined preload/body budget is checked before numbered
chunk access, not after opening a chunk for an already-refused asset. Indexing remains
complete/deferred; valid byte ranges, preload-only reads, precedence and token lifetime
are unchanged. Missing intrinsically oversized chunks now report the existing budget
error. Synthetic regression2/17failed before,17/17passed after; focused FS/Source6/6,
full headless873/873, rebuilt app/checker and fresh source-only review pass. No new
memory/admission cap, handle cache, measured cold-load speedup, native-GPU rerun or
package is claimed. Further split-VPK profiling and intra-stage discovery cancellation
remain. Details: [LINUX_PERFORMANCE.md](LINUX_PERFORMANCE.md).

## Linux follow-up — Name-order reuse and tagless notifications

Name-sorted material browsing now reuses safe full-source orders across real query
layout rebuilds. Filters/usage remain live; equivalent names or disturbed live order
fall back to the original-input unstable sort. Manager/revision/map-generation and
collection-selection keys protect borrowed pointers, and cold narrow queries never
sort a whole catalogue only to fill a cache. Group and flat paths retain shadowed
entries. In the 20k-material / 12-query control, median elapsed layout work changes
**762.93→195.23 ms** with **12→0 Name sorts**; cell/title work still remains.

Maps without registered smart tags now avoid resource-driven tag traversal; other
observers still receive notifications. The 8,192-brush / 100-notification control
removes **819,200 brush visits**; registered embedded defaults/shared IDs still act.
No texture resolution/mip/filter, VMF/save/refusal, scene authority or admission default
was changed. Full headless **873/873**, followed by affected completion-fixture-only
headless validation; final native UI **152/152**, **18,378 assertions/backend**.
Actual-GL filter parity **6,851** and thumbnail quality **42 assertions/backend** pass
on both Wayland/XCB. An immediate native completion-popup assumption was replaced
with bounded focus/visibility readiness, preserving exact completion/no-launch checks.
Fresh source reviews find no blockers; no new packaged candidate is implied.
See [LINUX_PERFORMANCE.md](LINUX_PERFORMANCE.md) and [VALIDATION.md](VALIDATION.md).

## Earlier Linux follow-up — resource lifetimes, thumbnail reuse and desktop identity

Resource diagnostics now expose complete callback/CPU-upload/notification/context/
cleanup timings, known image-buffer estimates and explicit unknown payloads. Idle
resource ticks avoid unnecessary GL activation while honoring deferred VBO/font work;
context validity/current failures defer GL safely. Experimental per-manager count
admission holds leases across resource, queued/running callable and actual future
payload, with fair compaction-safe continuation. **Default remains unlimited**;
byte budgets, global scope, scene/browser priority and residency still need design.

Thumbnail views reuse one unit quad rather than rebuilding one per cell per paint,
with native pixel/aspect/mip/filter/aniso proof. Linux `.VPK` wildcard selection keeps
precedence/spelling/order. Desktop entry/icon/Qt desktop filename/Wayland app_id now
agree on `sourcebroom`; VMF+MAP declarations and isolated staged CLI/resource checks
pass without changing executable/resource/profile paths or desktop defaults. Actual
At that earlier stage AppImage build and explicit XDG migration were not completed;
the local AppImage follow-up above supersedes the former, not the migration gate.

The full headless gate passes **870/870**; subsequent test-only Show-observer changes
pass **4/4 affected headless cases**, adding one case (current discovery: 871). Native UI
passes **151/151**, **18,278 assertions** each on Wayland/XCB. Two retained XCB failures drove
actual-Show/lifetime-bound popup/modal probes; no production menu scheduling or
capability guard was relaxed. A read-only installed 5,293-material Source 1 catalogue
and owned 1,024-brush painted control supplement the generated controls; they are not
arbitrary-map/FPS or mixed-demand memory guarantees. See [LINUX_PERFORMANCE.md](LINUX_PERFORMANCE.md)
for exact scope, variability, reproducible commands and outstanding priorities.
No new packaged candidate, deployment or real profile/association change is implied.

## Earlier Linux follow-up — green default suite and unrelated-resource fast path

At that stage headless CTest passed**856/856**; native default UI passed**150/150**
on Wayland and XCB separately. Earlier group/CSG and inspector failures were single-
event-pump assumptions against deferred action/layout updates: bounded readiness
waits retain capability/modal/preview/undo/visibility checks, with no production
scheduling/layout relaxation. Strict diagnostic strings now reflect existing Source
metadata fields. The previous failed runs below remain historical evidence.

Production texture notifications now avoid world traversal for empty/foreign/unused
materials, retaining positive used/shared-ID embedded-tag updates. The8192-brush CPU
control removes819200brush visits per100unrelated notifications; unused-browser
median96.821→0.030655ms for that batch, not an overall FPS claim. The used-resource
positive control retains its full traversal. See [LINUX_PERFORMANCE.md](LINUX_PERFORMANCE.md)
for regression/benchmark scope, results and remaining budgets/desktop work.

## Initial native Linux performance audit — 2026-11-19 (historical baseline)

See [LINUX_PERFORMANCE.md](LINUX_PERFORMANCE.md) for the measured baseline and
prioritized Linux work. Bulk VMF comparison reads reduce the median ~32 MiB
unchanged check from 103 ms to 23 ms and changed save-with-backup from 227 ms to
60 ms in a three-sample warm Btrfs control; noisy writeback runs remain recorded.
POSIX replacement now retains ordinary destination access bits. Mount-root scan
errors no longer silently become an empty successful catalogue.

Generated 10k-material/1,024-brush controls exercise mount/catalogue/decode, async
load/cancel and painted editing without game assets. Existing GPU-quality/filter
controls now pass on native Wayland and XCB. Full headless CTest is **851/855**, not
all-green: one documented stale diagnostic-string test and three action/layout UI
findings remain. Resource upload budgets/residency, cold split-VPK work, mixed-case
mount enumeration, crash durability, desktop/MIME/XDG integration and real operator
acceptance are explicit next work; no arbitrary-map/FPS or new release claim.

## Linux interaction and starter follow-up — 2026-11-18

The prior Windows nested-transaction optimization is present on Linux. A separate
Face-inspector bottleneck remained: the embedded MaterialBrowser invalidated its
entire catalogue on every document change, defeating the view's stable-layout
optimization. Geometry changes now update the highlight and repaint; usage-dependent
layouts and actual catalogue changes retain their own invalidations. The real resize
tool plus painted Face inspector improved from 576 ms to 5.8 ms median on the same
large-map XWayland control; native Wayland passed at 6.5 ms. Both 401-update move and
resize controls passed with zero browser rebuilds and exact undo. These are scripted
production-tool/frame controls, not an OS-mouse latency guarantee.

All three Source profiles share the revised starter: concrete raised platform,
existing grass floor, one sun/ambient light with editable direction and HDR fallback.
The owned starter compiled through native Momentum VBSP/VVIS/VRAD to BSP25 on Linux;
no game launch or CSS compile is implied. **320/320** expanded focused tests passed,
including new embedded-browser and starter controls and a zero-interval autosave
check proving no backup is written inside an active drag. Existing safety and human
gates remain. See VALIDATION.md and SOURCE_BUILD.md.

## Linux validation follow-up — 2026-11-18

The existing CachyOS Release build now passes **315/315** focused Source/VMF/asset
CTest cases. Three material-path failures were fixed by rejecting Windows drive
and alternate-stream paths independently of host filesystem rules. The remaining
two failures were test portability assumptions: native temporary paths now replace
Windows-only build-command fixtures, and the displacement inspector test waits for
its initial deferred refresh without changing production scheduling or weakening
stale-selection checks. A new texture-path matrix supplies the additional case.
The inspector also passed ten default-dispatcher repeats and a native Wayland run;
the rebuilt normal editor displayed the textured starter in dark mode and exited
cleanly. This is Linux validation, not a new authoring capability, a Windows rerun,
a real SDK compile, or closure of the remaining human gates. See VALIDATION.md.

## A5.83 verified candidate: anisotropy, interactive previews and Source-only UI

Smooth mipmapped textures use hardware-bounded anisotropy up to16×, with unsupported
and nearest/legacy-cutout fallbacks. Native GPU sampling, reset and mip checks pass.
Nested long-running drag steps retain candidate authorizers but defer whole-scene
serialization to the final outer commit; saves remain independently strict. Native
painted-window controls show a substantial bounded drag improvement with exact undo.
One-shot edits/final certification, other rendering/loading costs and arbitrary-map
or operator/OS-gesture acceptance remain work, not completed performance guarantees.

A Displacements toolbar button reveals the existing creation/sculpting inspector;
Source attributes scroll instead of forcing terrain controls off-screen. ICO decoding
is explicitly packaged for installed game icons. Production game resources are now
Source-only; preferences exclude legacy profiles, while upstream fixtures/backends
remain for regression coverage. Eight suites758/1,771,401,18inspector, native GPU/UI/
icon controls and48stock SDK pipelines pass. Whole-roadmap/CompilePal/packing/project
mounts, shader/engine parity and general operator acceptance are still open.

## A5.82 render/edit UX (installed and checked)

Smooth/trilinear world defaults, authored Source cutout mips and independently smooth,
stable aspect-fitted material thumbnails are implemented. Name-sorted/show-all usage
notifications and image arrivals no longer rebuild the catalog; usage-sort/Hide unused
semantics remain tested. No geometry arithmetic, authorizer or compiler-policy change.
An isolated20k-catalog A/B measures10moves+undo about974ms to5.1ms and10duplicates+undo
970ms to5.9ms by removing20layouts; not a whole-editor/dense-map/FPS certification.
Native GPU verifies real interpolation, aspect2:1 and max mip2. No anisotropy claim.
Eleven positively identified abandoned test sandboxes (7,810,439bytes) are removed;
future sandboxes use OS temp. Legitimate source/maps/installations remain untouched.

Ten targets/zero MSVC diagnostics; eight suites755/1770789, 18inspector, retained
model/native Windows/GPU/icon/17kCSS and53SDK pipelines pass. Eight existing code/test
paths plus five docs, 2,640 protected A581 paths, no new source paths; cumulative dirty
234. Parent inspection only. Exact installed strict checker and owned GUI pass with
system-only PATH, exit0, unchanged owned input/payload/shortcut. Load7.359s is smoke,
not a latency benchmark. Nine-path metadata closure preserves tested products/code.
Cold VPK/image decoding,
686unavailable materials, engine/operator acceptance, CompilePal/packing/persistent
project mounts and whole-roadmap completion remain open. See VALIDATION.md.

## A5.81 material libraries and previews (installed and checked)

Material Browser settings now expose an asynchronous installed-game checklist,
explicit Apply and drag ordering, independent of entity/game configuration. Checked
roots are editor mounts, remembered per game path but not embedded in the VMF or
runtime. Friendly game labels/local CS:S and Momentum icons are supported.
Preview-only shader fallbacks, first-image VTF decoding and explicit pending/error
checkers recover 4,774 real catalogue images; strict material/compiler assessment is
not relaxed. The 17,696-entry CS:S audit loads 17,010; 686 missing/malformed/runtime
images remain reported, not fabricated. No full Source shader parity claim.
Momentum projects can explicitly opt into legacy Hammer++ BSP20; real three-stage
compilation verifies BSP20 output, not BSP25 or engine compatibility.

Ten targets/zero MSVC diagnostics, eight suites **753/1,770,604**, 18 inspector CTest,
four retained model controls, 11 native Windows controls, alpha/checker GPU tests,
installed icons and **53 real SDK pipelines** pass. Parent source inspection only;
no new independent-review acceptance is claimed. Exact installed strict checker and
owned GUI pass with system-only PATH, exit0 and unchanged input/payload/shortcut;
6.69s load is smoke evidence, not a performance benchmark.
25 existing implementation/test/resource paths plus five docs; no new source paths,
229 cumulative dirty files and 2,623 other baseline paths unchanged. Full CompilePal,
automatic BSP packing, persistent project mounts, shader/gameplay/operator acceptance
and the whole roadmap remain open. See QUICKSTART.md and VALIDATION.md.

## A5.80 mapping usability and local crash recovery — validated and installed

The everyday Source Map tab now starts with Camera bookmarks, Compile region and
Visibility groups collapsed. Quake Mods/soft bounds are hidden for Source maps;
Quake keeps them. Camera bookmarks can move the current view without editing the map.
Source material/prop browsers expose an explicitly confirmed **Use selected game's
content for this map** action. It remounts this document only, not its profile/VMF
or build runtime; unrelated preferences no longer reset it. Reload/reopen still
uses profile preferences. One content root is active; other libraries remain previews.

Build/runtime game selection is visible outside Advanced. Explicit adoption refreshes
its stock/external compiler choices and output target; saved runtime overrides reopen
against the correct game's compiler caches. CSS can use the provided Hammer++/Tools++
folder even without stock SDK compilers. These are CSS BSP20 tools, not Momentum BSP25.
The new bundled starter has a 5120×5120×2560 sky room, grass floor and 512×512 platform
near one edge, approximately two-thirds up. Existing user maps are not rewritten.

A confirmed refused split/stamp path could retain faces of deleted brushes. Lifetime,
rollback and zero-distance snapping guards are fixed without widening native edit
permissions. This is a related crash-capable defect, **not proof of the original
stackless Windows fast-fail's cause**. Best-effort local crash reports now include
native VMF recovery, Copy report/Open folder and an explicit SourceBroom issue link.
No automatic upload; arbitrary driver fast-fail, OOM and deadlock interception is not
promised. Broad non-crash error banners remain work, not a completed feature.

Ten Release targets/zero MSVC diagnostics; eight suites **750 / 1,770,459**; 18 inspector,
four retained model and 11 native Windows controls pass. 48 stock terrain pipelines
plus four starter/provided-Tools++ pipelines pass. Final owned SIGABRT produces a local
report/native recovery VMF. Initial review blocks were corrected and independently
re-reviewed; reviewers executed no tests. The single normal installation's exact strict
checker and owned GUI controls pass with system-only PATH, unchanged input/payload and
exit0; 9.08s load is smoke evidence, not a latency benchmark. Metadata-only closure
preserves frozen code/test/products/strict objects and the unchanged shortcut.

Full CompilePal integration, automatic BSP packing, persistent project content mounts,
operator/gameplay/Hammer acceptance and the complete roadmap remain open. Existing
reviewed custom-content ZIP packaging is retained, not automatic BSP embedding.

## Historical A5.79 plane formatting setup — validated and installed

Edited native planes now use one local formatting stream instead of nine. The same
classic locale, full double precision, spacing, parentheses and non-finite refusal
policy remain; no numeric conversion policy, native permission or setting changes.
One test-first case adds 296 assertions, comparing complete saved VMF bytes to the
legacy formatter across translations and hostile decimal-comma/grouping locale tests.

All 15 timing runs are retained, including a slower first candidate batch. An old/new
reversal confirms the measured code versions; combined six-old/nine-new medians are
about 7–10% lower on synthetic public validation calls, with substantial variability.
Not paired statistical certification, reliable universal latency or FPS/drag/save/
startup/all-phase improvement. Nine-to-one setup is source-derived, not allocation
instrumentation. Broader native costs remain open.

Two final source reviews ACCEPT. Ten Release targets, zero MSVC diagnostics, eight
suites (746 / 1,770,216), 18 inspector, four model, 11 native Windows and 48 SDK controls
pass. Only two existing code/test paths plus five docs; no new paths. The complete old
production/test bytes are recoverable by exact inverse checks. Cumulative dirty patch
remains 214 files. Exact installed strict checker and owned GUI pass with system-only
PATH, exit 0; 7.67s GUI load is smoke evidence, not a latency benchmark. Final exact
nine-file metadata closure preserves code/products/strict objects and the shortcut.
VALIDATION.md has all evidence and limits. Whole roadmap remains open.

## Historical A5.78 shared native attachment scan — validated and installed

Native brush validation now shares one immutable attachment classification across
changed faces within a single call, rather than rescanning the whole solid per face.
No result survives the call. Live ownership, provenance, geometry-reference checks,
IDs, clipping rules and native edit/save permissions remain unchanged. No setting.

An unchanged public validation benchmark (three serial runs, 1,000 calls each) showed
median reductions of approximately 1%, 18% and 45% at 6, 26 and 98 faces. This is a
synthetic CPU-path result, not paired statistical certification or an editor FPS,
drag, save, startup, all-phase or universal improvement claim.

Two test-first regression cases add 384 assertions; old tests and all other production
logic are preserved by complete raw-byte inverse checks. Two source reviews ACCEPT;
10 Release targets, zero MSVC diagnostics, eight suites (745 / 1,769,920), 18 inspector
checks, three focused model controls, 11 native Windows controls and 48 SDK pipelines
pass. Two existing code/test paths plus five docs; no new paths; cumulative dirty
patch remains 214 files. Installed strict checker and owned GUI checks pass with a
system-only PATH; GUI load 7.36s is smoke evidence, not a latency benchmark. Metadata-
only closure preserves frozen code/products and the unchanged shortcut. VALIDATION.md
records packaging recovery and exact evidence. Whole plan remains open.

## Historical A5.77 native candidate construction — validated and installed

Brush content validation no longer copies an old brush only to discard it when the
candidate is installed. One typed detached-clone helper copies the candidate once,
restores its face selection/count and preserves the old clone+replace metadata result.
Ordinary construction/cloning, live brush state, native permission/provenance guards,
registry/IDs/edit-save profiles and downstream emission remain unchanged. No settings.

Differential metadata/selection/geometry/material-lifetime/native-mesh/bounds tests
pass, including authoritative live-owner observer checks. Hypothetical validateContents
is not itself a live edit capability; old/new detached candidates may both validate,
but neither gains registered native authority. One old test resolver only drops an
unreachable return after fatalFAIL with explicit result type; assertions remain.

Five-round paired same-binary construction controls show43..52%lower component medians.
Actual public admission three-run median shifts1.2..3.1%are small/noisy, NOT reliable
whole-path/editor-latency improvement. Shared immutable terrain payload was never deep
copied. No FPS/drag/save/startup/allphase/universal claim.

Five code/test paths+five docs, no new paths;2648other baseline bytes exact beforedocs,
2643after. Cumulative214dirtyfiles adds3previouslyclean existingBrushNodepaths. Twofresh
source reviews ACCEPT; full10targets/zeroMSVCdiag,8suites743/1769536+18inspector,
2focusedmodel/11nativeWindows/48stockSDK controls pass. Exact installed strictchecker
and owned normalGUI SystemPATHonly controls pass0;7.36s load, not a latency benchmark.
Metadata-only closure preserves1975code/eighttests/twoproducts/strictobjects andshortcut.
VALIDATION.md. Broader responsiveness/terrain/whole plan remain open.

## Historical A5.76 catalogue folder work — validated and installed

Large mounted texture/prop catalogues no longer repeatedly walk ancestors of a
folder whose complete parent chain is already indexed. Material indexing retains
128-work GUI turns and atomic completed-tree publication; prop preparation retains
joined-worker/cancellation/limits/once-only publication. An unused local material
pointer vector is moved into existing owned filtering instead of copied. No new
settings, catalogue cache, worker API, UI/layout, source mount or asset authority.

Exact complete entries/folders/counts/parents/labels/selection/stale-action parity
passes. In three serial same-machine synthetic32794asset/24folder controls, median
hidden-widget material index/publication112.755->27.6597ms and whole owned prop
preparation79.515->38.9551ms. These are modest noninterleaved samples, not painted
latency/startup/FPS/allphase/universal gains; vector move is not separately timed.

Five existing code/test paths, no new paths/all2648others exact before5docs; native
Scene/authorizers/edit-save/serializer/Ground/FP/CMake/headers/FS unchanged. Old test
bodies retained and test bytes identical before/after optimization. Two independent
frozen-source reviews ACCEPT; full10targets/zeroMSVCdiag,8suites740/1767182,
18inspector/11nativeWindows controls/48stockSDK pass. Guarded single-normal update,
strictchecker0/SystemPATHonly and ownedGUIacted/load7.468s/exit0/no force pass. Inputs/
payload/plainshortcut exact; only metadata refreshed afterward: VALIDATION.md. Broad
publication/sort/layout/transform/texture-upload latency and whole plan remain open.
Prior Ground capabilities remain unchanged.

## Historical A5.75 known-loaded convex Ground — validated and installed

Ground now automatically recognizes known original loaded horizontal convex native
quads, including already world-Z-rotated saves and genuine nonrectangular quads.
Save/reopen no longer alone excludes those shapes. Powers2/3/4, complete native
metadata/ownership, current relative identity-linear frame and exact typed-scale
parity remain required. This is an explicit Ground-only profile, not proof of an
originally rectangular/unscaled history and not new native editing/save permission.

Old successful solvers remain first. A separate original-side/known-original/live
translated-binding/complete-metadata conjunction admits the unchanged strict kernel.
Actual native double triangles/hit/whole exact footprint, defaultOFF/current3D/ready
model bounds/full copied proof/exact absolute one-undo placement remain unchanged.
Created/private/generated paths do not gain this loaded-original permission; further
relative rotation, tilt, scale, lateral deformation, masks/holes and uncertainty
still refuse unless an existing separately admitted profile already applies.

Three existing code/test paths only, all2650other baseline paths exact before5docs;
Scene/authorizers/factory/serializer/browser/View/geometry/math/CMake unchanged.
Two fresh independent frozen-source reviews ACCEPT. Full10targets/zeroMSVCdiag,
8suites738cases1764529assertions+18inspector,10nativeQtGLcontrols and48stockSDK
geometry pipelines pass. Guarded single normal update/strictchecker0/SystemPATHonly
and ownednormalGUIacted/load9.047s/exit0/no force pass, inputs/payload/shortcut exact.
Metadata-only docs/patch/receipts closure preserves tested code/products: VALIDATION.md.
Whole plan open; no GPU/physics/portableFP/OSphysicalinput/FPS/latency completion claim.

## Historical A5.74 exact Ground arithmetic — validated and installed

Ground automatically retains provably exact normal binary64 products/quotients,
instead of manufacturing uncertainty around them. Integer-only sign/odd-significand/
exponent equality certifies the true product; division proves q*b=a EXACTLY, never
rounded q*b==a. Otherwise unchanged conservative widening/refusal. No extra control.
Original native power3[222230]x[190192] and exact dyadic boundary contacts now work;
non-dyadic correlation, inexact target/range, FP mode and unsupported shape refusals
remain. Same authorizers, actual mesh/hit/whole footprint/defaultOFF/absolute undo.
No native editing/save/profile or already-rotated loaded-baseline expansion here.

Four existing code/test paths only (Mathcpp+3tests), all2649other baseline bytes exact
before5docs. Header/geometry/kernel/Scene/Map/browser/View/FS/CMake unchanged; strict
Geometryobject exact, Mathobject newly audited, old3compilepolicies exact. Source/code
1975/eighttests/twoproducts frozen. Full10targets/zeroMSVCdiagnostics,8suites735cases/
1600147assertions+18inspector,9nativeQtGL controls and48stockSDK geometry pipelines
pass. Fresh math review+fourth-test native-oracle followup accept; initial BLOCK/
failures retained. Installed strictchecker0/SystemPATHonly and ownednormalGUIacted/
load7.531s/exit0/no force pass, inputs/payload/shortcut exact. Metadata-only docs/
patch/receipts closure preserves tested binaries/code: VALIDATION.md.
Whole plan open; no physics/portableformalFP/FPS/latency/OSinput completion claim.

## Historical A5.73 native world-Z Ground integration — bounded profile validated

Ground now automatically recognizes supported world-Z rotations of originally
axis-aligned horizontal native terrain in the current editing session: loaded
originals, original/Create and actual Draw/Create, powers2/3/4, both UV locks.
The existing default-OFF Ground control, current3D pointer, ready FGD/model bounds
and one absolute-placement undo remain unchanged. No extra setting/proof UI.
Two new const native observations require actual live ownership, immutable baseline,
exact stored in-plane structure/typed scale and whole native hull/metadata lineage;
the unchanged strict kernel covers actual rounded native triangles/whole footprint.
No new authoring/save permission or invented/synthetic mesh. Uncertain/inexact target,
unsupported frame/metadata/worldfit refuses; no snapping/look-through/fallback.
Loaded already-rotated reference shapes remain outside this first bounded slice.

Two fresh independent source follow-ups accept repaired seven-path epoch; initial
BLOCK/failures retained. Full10targets/zeroMSVCdiagnostics,8suites735/1526247 plus
18inspector,9native controls including actual3D oriented Ground1/323412,48stockSDK
geometry pipelines pass. Code1975/eighttests/twoproducts/math+geometry objects frozen.
Installed at C:/HammerDream/SourceBroom: exact strict checker and owned normal GUI
both exit0, document acted, load8.359s/no force; inputs/payload/shortcut unchanged.
Only source/docs/receipt metadata refreshed afterward: VALIDATION.md.
No universal FP/physics/OSinput/FPS/allphase latency/whole-plan completion claim.

## Historical A5.72 private geometry kernel validated — NO rotated Ground integration

Actual rounded native grid coverage, exact translated XY footprint B, certified
membership clipping, native-height upper bounds and checked contact/excess math now
exist in a separate private kernel. Maximum certified native contact excess is
2^-20 Source units, not a geometric containment EPS. Uncertainty refuses. No Scene,
MapProps or browser caller yet: installed normal remains A5.71, rotations REFUSE.

Two fresh follow-up source reviews close initial test-only findings. Actual kernel
6cases/1460assertions, unchanged foundation1/444; full10targets/zeroMSVCdiagnostics,
8suites729/500699 +18inspector/8native controls/48stock SDK pipelines pass. 1975code/
eighttests/two products/Geometry object frozen; all old C++/headers unchanged. Initial
power3 coincidence correctly refuses; explicit regression retained, independently
checked nearby target positive. All failures/provenance: VALIDATION.md.
Next: separately proved native original/private world-Z observations, caller and
actual browser placement/defaultOFF/current-view/full-copied-proof validation.
No new authoring/save, installed feature, portable FP/physics/latency/whole-plan claim.

## Historical A5.71 isolated arithmetic foundation — NO rotated Ground yet

Private binary64 interval primitives, checked TwoSum/exact-sum certificates and bit
neighbors now live in an isolated strict/non-LTO object. Exact recorded MSVC19.50.
35725.0 Windowsx64 admission plus read-only thread round/FTZ/DAZ/mask checks; other
platforms/unsupported modes/ranges refuse. No production caller, geometry kernel,
Scene observer, Ground dispatch, new authoring/save permission or retained state.
All existing C++/headers remain byte-identical; only two CMake insertions+three new
private math/header/test files. Existing model/test compile policies remain exact.

Both independent source reviews accept foundation only. Same production primitives
pass444assertions; parent independently regenerates30 Fraction bounds+11 exact
TwoSum rows, inspects actual strict compile command/native SSE2 lowering and recorded
read-only UCRT observation seam. Current-MSVC forced unaudited branch10checks passes,
owned scratch removed; this is NOT execution on other compilers/platforms or universal
formal FP certification. Full10top-level targets plus math object/8suites723/499239+
18inspector/8native controls/48stock SDK geometry pipelines pass. Exact installed/
pending/failure provenance: VALIDATION.md.

Ground rotations STILL REFUSE. Future separate kernel must prove actual-native
coverage/clipping/height and compose native ownership; exact-translated-footprint
optionB and at most2^-20 Source-unit certified excess are selected design limits,
NOT implemented placement support. No broader Source validator/global FP policy
change, physics/FPS/all-phase nonblocking or whole-plan claim.

## A5.70 material filter query reuse; prop batching rejected

MaterialBrowserView splits the search query once per filtering invocation instead
of once per candidate. Owned local terms preserve legacy ANY/space-only and Source
ALL/space-tab-CR-LF, escaped delimiters, folder boundaries and unchanged Apply/Use
intent. No cache/state/worker/permission/UI behavior change. This removes repeated
query work, NOT whole-editor latency or all-phase blocking.

Native32768-row evidence REJECTED the proposed prop QListView Batched128 setting:
selecting row16384 left scroll0 despite correct selected path, even after10s.
Same-view SinglePass control passed. The production prop browser is entirely
byte-identical to A5.69; no retries/guard weakening shipped. Native regression keeps
first/middle/last reveal, folder/name/zero-result filters, resize, cancel/hide/index
and stale action checks. Actual native GL515-material parity covers ordered layout,
selection/stale Apply/Use and unchanged document/history. One fresh final independent
source review accepts the exact three-file candidate after rejection.

Ten targets/zero final MSVC diagnostics; eight suites722/498795 +18inspector and
8native controls pass (large catalogue1/64, materialGL1/6857, fullUI136/15019 and all
prior Ground/Create/yaw/Smooth/asset-context controls);48stock SDK pipelines pass.
Exact installed/pending/failure details: VALIDATION.md. Root reload/resources/filter
scans/sorts/reset cleanup/material customGLlayout/joins/OS latency remain blocking
or unmeasured. No staged catalogue publication, batching speedup, physical-input,
physics or whole-plan claim. A5.69 Ground features and bounds below are unchanged.

## A5.69 Ground on fresh Draw flats and translated loaded terrain

Fresh actual Draw -> Ground -> Place works without Create or save/reopen on the
exact captured, mesh-free native hull. Loaded original native terrain can now be
painted/materialUV-edited/translated before Ground. A separate original observer
uses immutable native row lineage, typed frame and exact scale/identity-linear
checks plus complete original/current hull correspondence. A separate Draw-flat
observer requires retained Draw provenance and no mesh on ANY face. No registry,
budget, native IDs, edit permission or material retention added.

Closest actual hit remains authoritative: known closer Draw flat is valid support;
generic/unretained generated flat blocks rather than being skipped. Whole-footprint,
native Z, copied-mesh freshness, exact absolute placement, default OFF, legacy and
external preview-only behavior stay unchanged. All prior Scene bytes, displacement
code, solvers/clipper/metadata and original-flat fallback are byte-identical.

10targets/zero final MSVC diagnostics; eight suites720/498714 +18inspector pass.
NativeWindows UI134/14938, Create1/3878, Ground1/15980 and prior controls pass;
48stock CSS20/Momentum25 pipelines retain geometry evidence, not Ground physics.
Both independent source follow-ups accept three repaired test-contract defects and
a new successful-but-unretained actual Draw cap regression. Earlier failures remain
recorded. Exact installed/pending status: VALIDATION.md; workflow: QUICKSTART.md.

Loaded support is single original native displacement/powers2..4 with complete
canonical metadata, translation-only typed intent and the existing exact XY solver.
Some decimal moves still refuse. Draw-flat support is exact captured geometry only;
generic Add/copy/CSG/clip/vertex/foreign, moved Draw flats, rotation/scale/reflection/
shear, general oriented domains/slopes/holes/masks/power5/6/physics/normal alignment
and whole-plan acceptance remain open. This supersedes historical A5.68 loaded-move
and fresh Draw-flat refusals below, not broader authoring restrictions.

## A5.68 Ground follows translated registered-created terrain

Original/Create and actual Draw/Create -> paint -> translate -> Ground prop now
work before save/reopen. A separate current registered-created observer proves live
full native owner/sides/frame/canonical data, requires exact identity-linear relative
frame and keeps original ownership/cache/opaque admission. The strict A5.67 Draw
observer, original-entry/base APIs and ALL old Scene bytes remain unchanged. The
entire Ground solver/clipper/metadata/flat support region is byte-identical: no
axis/tolerance/snap/inverse-frame broadening. Some decimal translations may refuse.

Both origins/powers2/3/4/both UV locks retain native peaks, material/ValveUV, repeated
integer/binary-fractional movement, full copied-mesh freshness and exact history.
A fixed vertical ray over a translated flat plateau keeps native distance192 and
placement32,32,72 unchanged while full captured mesh proof changes. Native viewport
uses real Draw/inspector Create/paint/public move/browser with independent translated
native87.2505/absolute origin95.2505 and one atomic Place undo/redo.

10targets/zero MSVC diagnostics,8suites714/494829 +18inspector pass. NativeWindows
UI134/14901, Create1/3842, Ground1/7322 and prior yaw/Smooth/context controls pass;
48stock CSS20/Momentum25 pipelines retain geometry evidence, not Ground physics.
Independent authority review and repaired geometry/test review accept. A retained
translation-refusal oracle was corrected, not recovered by weakening permission.

DefaultOFF/legacy/external preview-only unchanged. Rotation/reflection/shear/typed
scale/topology/genericflat/copy/CSG/clip/foreign and moved loaded/nonCreated terrain
remain outside this adapter. General oriented domains/slopes/holes/masks/power5/6/
physics/normal alignment and whole-plan acceptance remain open. QUICKSTART.md has
the revised workflow; exact installed/failure status: VALIDATION.md.

## A5.67 same-session Draw/Create/paint/Ground

Actual Draw -> registered Create -> paint -> Ground prop now composes without
save/reopen on the exact captured Draw base. A const scene observer reuses the
retained full native member/side/hull proof and explicitly validates registered
private createdText/frame/typed scale; preservation-only no-op validation is not
permission. Original Ground's entry/metadata path stays strict. Native side bindings
are named as bindings, never used as original document indices. Full mesh-value,
nearest actual hit, every-triangle/whole-footprint and existing view freshness remain.
Default OFF/legacy placement/external preview-only behavior are unchanged.

Material/ValveUV and admitted native Z painting work. Post-Create base translation/
rotation, any typed scale, arbitrary generated-flat/copy/CSG/clip/vertex/foreign
origins refuse new Ground until an admitted exact restoration/reopen. Create/save's
separate rigid capability remains. Rectangular XY powers2/3/4, canonical metadata,
finite world fit and no physics/normal alignment remain intentional bounds. See
QUICKSTART.md for the simple workflow and VALIDATION.md for precise installed status.

10 targets/zero final MSVC diagnostics,8 suites710/488531 +18 inspector pass.
Native Windows UI134/14803, Create1/3746 and Ground1/2514 cover the composed inspector/
controller/viewport/browser/atomic-Place path with independent fractional native-Z
oracles, both UV locks and all3 powers.48 stock CSS20/Momentum25 compiler pipelines
still cover original+drawn flat/painted/materialUV-rigid rooms, not Ground physics.
Initial independent source review and test-scale-oracle follow-up accept. One
unmanaged adversary needed constructing after ordinary mesh-aware transform already
refused near-unit scaling; no production permission weakened. Whole plan stays open.

## A5.66 explicit Draw terrain / bounded heightfield Ground

A freshly drawn direct-world native brush can now Create displacement immediately,
without saving/reopening. Only the actual Draw command stamps scene-owned origin;
generic Add, copies and CSG/clip/vertex outputs do not acquire permission. Complete
native IDs/sides and the unchanged captured hull remain authoritative. Powers2/3/4,
material/ValveUV, same-session painting and proper rigid post-Create history retain
private canonical rows and exact save/undo/redo. Captured hulls detach material
assets before retention, so catalogue replacement does not leave borrowed pointers.
Draw provenance is separately bounded; over-budget ordinary Draw still succeeds.

Default-OFF Ground additionally supports a complete regular axis-aligned rectangular
native Z-heightfield on an unchanged ORIGINAL horizontal brush base, powers2/3/4.
It checks the full rotated FGD/model enclosing footprint by clipping every actual
native triangle, including interior peaks and edge crossings, with conservative
roundoff handling. Complete mesh-value revalidation catches painting away from the
ray or footprint. Fresh original identity/base, explicit ownership/opaque admission
and native content validation are separate gates. Nearest unsupported surfaces
refuse without looking behind them or falling back to legacy placement.

Generated/newly drawn terrain still saves/reopens before Ground in this slice.
Canonical metadata only; sloped bases, lateral deformation, folds, holes/unknown
masks, power5/6, partial footprints, physics/collision/clearance and surface-normal
alignment are not inferred. Flat Ground, legacy placement, default yaw and external
preview-only packs are unchanged. This extends, not replaces, the A5.64/65 bounds.

Ten targets/no final MSVC diagnostics;8 suites707/480321,18 inspector CTest and
native Windows UI134/13059 pass. Create1/2016 covers original AND Drawn branches;
Ground1/115 covers flat and heightfields.48 stock CSS20/Momentum25 Fast pipelines
cover flat/painted/materialUV-rigid workflow rooms for both origins, powers2/3/4
and both workflow UV locks, checking compiled displacement dimensions. Ground is
verified separately by native controls, not these compiler rooms. Inputs unchanged,
scratch removed; no engine/Hammer/SDK write. Repaired independent source reviews
accept. Exact installed status/failure history: VALIDATION.md. Whole plan stays open.

## A5.65 same-session terrain / mounted material refresh

Registered created terrain now accepts ordinary material/Valve UV edits and
whole-brush translation/proper rigid rotation without reopening. Original material/
UV-only edits also precede Create. Unique native side sets, full hull/plane/shared
frame and exact plane-motion/frame parity retain provenance; typed scale, topology,
copy/CSG and unregistered/generated origins remain refused. Newly drawn or geometry-
modified brushes still reopen before Create. Ordinary interleaved history/cancel
and private row namespaces remain authoritative; no raw document rebasing.

Enabled Current-map Source material Refresh and Reload Material Collections now
run recursive mounted-path discovery/preparation on a joined cancellable pure-FS
worker. GUI root reload precedes it; GUI resource/complete-manager publication does
not rescan. Map-owned provenance revokes at accepted intent, survives tool reopen/
destruction and failed/cancelled preparation, and restores only a current complete
commit. Ready-success cancellation, nested barriers/coalesced successor/drain,
stale actions and pre-swap reentrant epoch refusal are covered. Mount reload,
resource/Qt publication, OS/locks and cleanup are NOT all-phase nonblocking.
Shader/palette/WAD configs refuse this async path explicitly. External games stay
preview-only; select enabled Current map to refresh its mounted catalogue.

Ten targets/no final MSVC diagnostics,8 suites698/476794,18 inspector CTest and
native Windows UI132/10755 pass. Create1/894 covers actual material/UV/move/yaw90/
paint and exact separate history, powers2/3/4/both UV locks.24 stock CSS20/Momentum25
Fast pipelines cover flat/painted/workflow rooms with exact compiled displacement
counts, immutable inputs and removed scratch. No engine/Hammer/runtime/SDK write.
Independent repaired source reviews accept; failed iterations and exact installed
status are in VALIDATION.md. Whole roadmap and independent acceptance remain open.

## A5.64 bounded native Create / strict Ground support

Create displacement now admits one explicitly selected unchanged original native
quad in a direct-world brush, powers2/3/4, with complete canonical flat native data.
Scene-managed origins/private row documents prevent local IDs leaking into the
owner VMF. Existing native swap/history/save retain exact undo/redo and surgical
append; reserved samples include parked history. Same-session numeric/interactive
painting and cancel work. Queued disabled signal pairs, stale selections/power and
empty transaction cycles refuse. Unsafe opaque/reference/group/generated geometry
still refuses; this is not re-powering, repair or general topology authoring.
New/drawn/modified brushes must be saved/reopened before Create; session-created
base/material/UV transforms and duplication also require save/reopen in this bound.

Ground support is default-OFF and uses the last active3D viewport-local pointer.
It centers rotated FGD/model XY bounds and contacts the bottom with an upward flat
original brush face without snapping. Whole footprint/world bounds must fit. Fresh
view/map/ray/member/side/geometry revalidation prevents stale placement;2D, missing/
slope/wall/ceiling/displacement/overhang support refuses without legacy fallback.
Ground-only absolute origin avoids FGD-default addition/near-integer correction;
original local XY admission prevents oblique yaw turning a line into a valid box.
Legacy placement, appearance/Replace and preview-only external packs are unchanged.
No physics/collision/clearance or arbitrary surface-normal alignment is inferred.

Ten targets have no final MSVC diagnostics;8 suites680/470616,18 inspector CTest
cases and native Windows UI122/7859 pass. Native Create1/222, Ground1/48,
yaw1/70, Smooth1/1347 and isolated-context1/125 pass. Twelve real stock CSS20/
Momentum25 pipelines compile flat AND interactively painted actual-created rooms
at powers2/3/4, checking exact displacement vertex/triangle lump dimensions. Inputs
unchanged, scratch removed, no SDK write/runtime copy/engine or Hammer launch.
Both repaired independent source reviews accept; failed iterations and precise
installed status: VALIDATION.md. The whole roadmap remains open.

## A5.63 bounded Smooth brush / explicit new-prop yaw

The opt-in displacement brush adds Smooth with strength0..1 (default0.25).
Each dab projects the original four-neighbor world-position mean onto each native
sample direction, staging distances simultaneously. Boundary samples stay fixed;
other tables/base/power/topology/neighbors remain untouched. Initial Shift has no
reversing/sharpening effect. Native admission, captured stroke settings, exact undo/
cancel and genuine flat no-op history remain. No creation, re-powering or row repair.

Prop Placement yaw explicitly stages a new prop's orientation independently of
preview camera orbit. The same exact-cardinal rotation controls rendered surfaces,
FGD/model placement bounds and atomic native angles. Default yaw0 preserves legacy
placement; zero explicitly overrides a nonzero new-entity FGD default. Appearance
Apply and model replacement do not rotate existing props. External games remain
preview-only; surface alignment/physics/branch suitability are not inferred.

Ten Release targets build without final compiler diagnostics; eight full suites
667/459189,18 inspector CTest cases and full native Windows UI117/7490 pass.
Native Smooth GL1/1347 and yaw GL1/70 prove actual changed sampled pixels, exact
history and cancellation; independent-context GL1/117 also passes. Four owned
Smooth-painted power2/4 rooms compile normally to CSS20/Momentum25;2 power6 inputs
refuse before any compiler. Inputs unchanged, SDK scratch removed, no runtime copy
or engine launch. Both final independent source reviews accept the bounded scope.
Installed receipts and failure history: VALIDATION.md. Whole roadmap remains open.

## A5.62 game-isolated browsing / simple selected-game compiling

Material and prop browsers default to the map's game. Preview game and Enable
browsing select one installed or explicitly added content pack at a time, retaining
independent enabled states. Folder/name filtering stays local. Other games have
independent gameinfo dependencies and correct previews even for identical virtual
paths; they are explicitly PREVIEW ONLY and never change map mounts, native bytes,
history, FGD classes, compiler settings or the map's target game. TF2 content
selection does not certify its shaders/models or native compiling support.

Compile recommends the selected game's complete stock trio. CSS Tools++ is an
explicit complete-trio alternative; classic Tools++ is not advertised as Momentum
BSP25-compatible. Fast visibility/Fast lighting/Final lighting are clickable stock
options; paths, custom arguments/runtime and output contract start under Advanced.
Settings stay document-game scoped, including explicit compiler-directory overrides;
family drafts preserve custom arguments and keep Tools++ -cpu away from stock.

Ten targets, eight suites661/453216,18 inspector CTest cases, full native Windows
UI117/7463 and isolated texture/model GL1/110 pass. Six owned room production
pipelines verify normal/fast/final CSS20/Momentum25. No runtime/Hammer/TF2/custom
branch acceptance follows. Separate final reviews accept the repaired filter/scope/
remount seams. Precise failure history/provenance and installed status are in
VALIDATION.md; the rest of the roadmap remains incomplete in PLAN_STATUS.md.

## A5.61 explicit XYZ offsets / demand-backed folders / scoped ownership reuse

One selected native displacement can now paint complete original offset rows with
an explicit captured world-axis vector, spherical falloff, initial Shift reversal
and one undo/cancel. Native directions/distances/alpha/offset_normals, base/power/
topology stay unchanged; no repair, sewing or automatic normal/suitability inference.
Prop folder publication moves worker-prepared values into one demand-backed model
reset instead of per-folder Qt items. Native observation reuses successful entity
ownership only within the same call; fresh admission remains separate. Public
VPK/WAD controls now interrupt actual cached traversal and prove retry/payload parity.

Ten targets,8 suites656/452688,18 inspector CTest cases and selected native cases
20/3078 pass. Four owned offset-painted power2/4 rooms compile through SourceBuild:
CSS BSP20/Momentum BSP25;2 power6 controls refuse before compiler children. No engine
or Hammer acceptance follows.100k folders are model-structure evidence, not bounded
GUI publication. Snapshot microcontrol is not whole-editor/FPS evidence. Large GUI/
OS/lock/sort costs, terrain creation/power/sew/smooth, placement alignment/defaults
and independent physical-input/asset/Hammer/game gates remain: PLAN_STATUS.md.

## A5.60 joined prop catalogue / opt-in preview placement box

Mounted-model discovery and path/folder preparation now run on one cancellable
worker with coalesced reload and complete-only epoch/map-generation publication.
Synchronous filesystem/document lifetime barriers join before releasing mounts or
loggers; legacy filesystem behavior stays intact. Same-map staged appearance/part
survives automatic remounts, including repeated remount before CPU metadata loads.
Placement may explicitly use selected-body frame-zero rendered bounds instead of
the default FGD box; no collision/physics/default-suitability inference or fallback.

Ten targets,8 suites649/441826,18 inspector CTest cases and selected native Windows
controls9/581 pass. Local8195-name constructor2ms, background-ready67ms,24 filters39ms
is not cold huge-tree, bounded cancellation or viewport-FPS evidence. Final GUI
publication/filtering and material discovery remain work; OS/locks/sorts can delay
join. Direct lazy blocking schedules lack exact runtime controls. Further terrain,
placement alignment/defaults, latency and independent acceptance remain open in
PLAN_STATUS.md. No whole-roadmap completion, commits/pushes or backup/release copies.

SourceBroom is a GPL-3.0-or-later fork of [TrenchBroom](https://github.com/TrenchBroom/TrenchBroom)
for native Source 1 VMF editing across Source games. **Counter-Strike: Source and
Momentum Mod are the first supported game profiles.** FTESurf/WorldofSurf is an
additional verification target, never an editor dependency. Content mounts,
FGDs, compilers, launch settings, and branch limits are profile-configurable.
Source 2 / VMAP is out of scope; untested Source 1 branches are not presumed
compatible merely because they also use VMF.

## Current direction — A5.59 parallel native authoring wave

See PLAN_STATUS.md: the whole plan is still not complete. Two isolated source-only
feature workers, a read-only catalogue scout and independent review rounds were
supervised by the sole integration/shared-build/install owner. No commits/pushes
or binary/rollback/release packages.

Named bodypart/choice staging now complements packed-body editing. MDL display
names flow through bounded classic metadata, with ordinal fallback; all parts
remain reachable with one choice list, no Cartesian products. Digit changes retain
other parts/residual body values and refuse overflow/carry/alias changes. Same-path
ready-to-ready metadata replacement refreshes labels without moving the selection.

The opt-in3D displacement brush now has Distance/Alpha modes and separate strength.
Alpha edits complete pre-existing native rows only, clamps0..255 and preserves
geometry/other payloads. Missing/partial/session-initialized alpha rows refuse.
First-success native outer long-running scope identity separates rapid strokes,
including Distance→Alpha, while retaining same-stroke and legacy/native one-shot
keyboard collation. Failed first do and redo cannot borrow a different scope.

Loaded material-folder preparation now stages128 operations per GUI turn, yields,
cancels/restarts and publishes only a complete tree. Material catalogue structural
revision plus map generation protects queued indices and actions through notified
and unnotified shrink/same-size replacement. Pending/cancelled state disables old
intent. This does NOT fix filesystem discovery/cold recursive shards or bound all
cleanup/final tree publication/thumbnail layout costs; that work remains explicit.

Nine Release targets build without compiler diagnostics; seven full suites611
cases/440556 assertions, UI103/6148, Model378/164794, App52/7557, GL22/2171.
18 inspector CTest cases pass. Native authoring/freshness executions10/2625 include
both stroke modes powers2/4/6, exact undo/cancel and nonblank frames. Eight normal
SDK pipelines compile distance/alpha-painted power2/4 controls(CSS20/Momentum25);
four power6 controls refuse before any child, no source repair or engine launch.

Both extended real-map controls pass60 edits/undos +901 drag steps,2068 assertions
and1084 swaps each, exact native undo/unchanged inputs. H++ edit/drag medians68.508/
29.425ms, Strata66.437/29.027ms. No attributable speedup,60FPS or arbitrary-session
claim. Failed build/fixture/filter/collation iterations and review findings remain.
Terrain creation/power/general deformation, offset brush, richer placement, huge
scans, further latency and operator/custom-asset/Hammer/game gates remain open.

## Retained A5.58 bounded Source authoring / SDK admission

See [the live completion checklist](PLAN_STATUS.md): the whole plan is **not
complete**, and no whole-epic/operator/engine acceptance is asserted.

New: explicit prop skin/packed-body authoring with model-matched fresh intent,
atomic placement and exact history; model-only replacement remains model-only.
The Face inspector now enables a3D distance brush on one selected native terrain
face: Ctrl+Alt+left click/drag, Shift at stroke start lowers, radius/amount visible,
one undo/cancel. Only existing distance samples change, with one rebuild per dab.
Native alpha/offset/base/power/topology/neighbors remain unchanged. Scope IDs and
map generations prevent a late tracker from borrowing/cancelling a later scope.

Immutable VMF keys now borrow source views except escaped names; copies/moves keep
provenance. Face-ring proofs avoid copied vertex vectors and side-state work is
reused only within one synchronous observation. Native save/geometry guards remain.

Real compiler controls exposed a gap: installed CSS and Momentum VBSPs crash on
power6. Normal SourceBuild now explicitly requires quoted scalar tokens and a
unique power2..4, independent of BSP header target. It refuses before any child,
without rewriting native data. Editor powers5/6 remain experimental, not compiler
support. Four normal pipelines pass painted power2/4 controls(CSS20/Momentum25);
both power6 inputs refuse safely. SDK-style quoting, stock material and sealed-room
walls/entities are control setup, not additional brush behavior or real-map proof.

Nine targets build without compiler diagnostics. Seven suites pass604 cases /
434903 assertions; UI100/5464, Model375/164516, App51/2876. Native Windows controls:
authoring2 cases553 assertions, freshness4/259;18 parallel inspector CTest cases.
Both extended real-map controls pass60 edits/undos +901 drag steps,2068 assertions
and1084 swaps each, exact undo/unchanged inputs. Final extended visible edit
medians69.35–70.70ms, drag30.36–30.42ms; short controls vary68.18–101.57ms. No60FPS
or general-session claim.8192-member profile:12 full refreshes264ms, one21ms refresh
for12 same-turn notifications; an earlier437/32ms run is also retained.

Failed fixture/setup, SDK crashes and verification-driver attempts remain in the
local evidence; no guard is relaxed to pass them. Huge scans, further edit latency,
terrain creation/power/general deformation, richer prop/terrain workflow and
operator/custom-asset/Hammer/engine gates remain open. One normal installation,
no rollback/binary-backup trees or release ZIPs.

## Retained A5.57 coalesced native inspection

Visible native member inspection now queues one owned zero-shot per event-loop
turn instead of rebuilding synchronously for every document/visibility notification.
Actions and editable drafts freeze immediately; row/filter/highlight changes cannot
thaw old bindings, and old releases cannot become fresh presses. Direct inspector
actions, document reload and showing a deferred inspector still refresh synchronously.
Nested active transactions remain frozen; empty cancellation has a bounded poll.
No live admission result is cached and no native geometry/save guard changes.

Nine Release targets build without compiler diagnostics. Seven full offscreen
suites pass594 cases /433525 assertions (UI96/4950);18 parallel inspector CTest
cases and four native Windows freshness/scroll cases259 assertions pass. New
controls cover notification bursts, stale emitted signals, latest history/session
observations, nested commit/cancel, hidden/reloaded/read-only identities and timer
lifetime. Earlier synchronous-test assumptions were updated to wait for inspection;
the initial failing runs remain recorded.

Local8192-member control:12 separated refreshes280ms;12 same-turn notifications
produce exactly one refresh22ms, not twelve. Matched H++ command-return median
79.01 ->24.64ms, but painted edit-to-frame88.98 ->90.78ms: work is deferred, not
eliminated, and no viewport-FPS gain is claimed. Both60-edit/901-drag controls pass
2068 assertions and1084 frame swaps each, exact undo and unchanged originals.
Sustained visible medians98.36/90.80ms remain too slow; see VALIDATION.md for all
runs, including concurrent-load controls. Next reduce the snapshot/transform work
itself, then huge-tree scans, focused authoring and operator/Hammer/engine gates.
No rollback/version/binary copies or release archives.

## Retained A5.56 native content/index work

Seven validation paths (content, duplication, addition, removal, reparent, group
closure and Both replay) reuse the already-built immutable original-node index.
Live address/side/visibility/ownership/geometry checks still run. The combined
visgroup observation call reuses its own fresh context tree, checks reciprocal
handle/address identity and avoids a per-member ordered observation index. It
retains no live tree between calls; foreign-tree and read-only semantics remain.
Independent legacy traversal controls cover visibility, preview, foreign scope,
registered parking/reactivation and scene ownership moves.

Local16,384-unrelated-point control:24 brush admissions80.17ms ->11.68ms;
24 point admissions73.69ms ->6.73ms, native bytes unchanged. Nine Release targets
build without compiler diagnostics. Seven full suites pass591 cases /433246
assertions (UI93/4671, Model370/163906);35 parallel scene CTest cases, explicit
model controls378/3, native member tools65/2, three short and two extended painted
controls pass. Extended controls each60 edits/undos +901 painted drag steps,
1087/1086 frames, exact native undo and unchanged inputs.

This is not a whole-editor win: short visible edit-to-frame95.81/90.24ms before,
98.19/87.72ms after; hidden inspector34.01 ->28.39ms. Visible inspector refresh
remains a priority. Next evaluate coalesced/idle inspection with immediate action
invalidation and dedicated freshness tests; huge-tree scans, authoring tools and
operator/Hammer/engine acceptance remain open. Failed harness selections and new
lifecycle test setup attempts are retained; no guard was relaxed to make them pass.
No rollback/release copies. Exact installed scope is in VALIDATION.md/receipts.

## Retained A5.55 native member search / snapshot work

The member inspector gains an accessible all-term filter for native ID, owner ID
and direct visgroup references, with active/result counts. Filtering touches only
immutable display metadata, retains visible identities and scroll, clears hidden
highlights, invalidates pending presses and disables member actions when empty.
Full native action closures are not truncated by list filtering.

Native ownership validation now resolves handles to registered rows once and uses
temporary indexed arrays, memoized chain depths and a bounded graph walk. Scene-only
synchronous authored observation avoids an extra full snapshot copy. There is no
persistent admission cache: foreign/duplicate/self/cyclic/excess-depth/context and
native projection/geometry/side-state/history checks still run. New independent
walk tests cover 200 mixed ownership graphs and exact depth/partial/foreign cases.

Nine Release targets build without compiler diagnostics; seven full suites pass
(590 cases / 432938 assertions), UI93/4671, Model369/163598. Fifteen inspector CTest
cases pass in parallel. Local 8,192-member admission snapshots improve from276ms
to200–248ms per12 calls; full refresh268–301ms vs311ms, and24 list filters3–5ms.
Two longer native real-map controls pass60 edits/undos and901 painted drag steps,
1086/1087 frame swaps, exact native undo and unchanged inputs. Prior420-frame
failure remains retained; passing these bounded runs is not a root-cause/full-
session/60FPS claim. Visible edit-to-frame medians remain89–102ms.

Next: transform/snapshot costs and huge/deferred-tree scanning, then focused
displacement strokes and skin/body authoring, with operator/custom-asset/Hammer/
engine gates still open. No rollback/release copies. See exact installed receipts.

## Retained A5.54 demand-rendered native member inspector

Native visgroup member rows now use a flat read-only Qt model over shared immutable
observations. Full-row strings and per-row Qt-item updates no longer run for every
member on each document notification. Only requested cells are formatted. Current
and highlighted rows are restored by opaque identity after reset, and viewport
position is retained across edits/undo. Highlight changes invalidate pending presses.
Native edit/save/history checks remain independent and unchanged.

Local offscreen 8,192-member controls improve 12 refreshes from 1,176ms to
307–502ms (baseline snapshot work 432ms; final control 303ms snapshot / 318ms full).
Nine Release targets build without compiler diagnostics; seven full suites pass
(587 cases / 432221 assertions), UI92/4606. Fourteen parallel CTest inspector cases,
a native scrolled-row control and three real-map painted controls pass. The initial
focused failure was two incorrect test assumptions about normalized references and
projected group session state; it is retained, not suppressed.

Visible-inspector edits still cost roughly 86–102ms to a frame in the bounded real-map
controls; hidden-inspector edits 33–42ms and drag steps 31–38ms do not establish 60FPS.
Next: snapshot/transform work, huge/deferred-tree scans and sustained painted
sessions; displacement tools, prop skin/body authoring and operator/Hammer/engine
acceptance remain separate. No rollback/release copies.

## Retained A5.53 responsive prop catalogue

Prop search now filters cached metadata through a flat Qt list model, rather than
recreating per-path Qt items and parsing the query per model on each keystroke.
The local 8,195-path offscreen control retains exact result counts and improves
24 search changes from6,394ms to33ms. This is list/filter CPU work, not painted
viewport FPS or an initial mount/indexing benchmark. Keyboard selection stays in
sync, a surviving preview retains its orbit, and hidden candidates and pre-filter
pressed actions cannot apply. Native model/save/history guards are unchanged.

Nine Release targets build without compiler diagnostics; seven full suites pass
offscreen (584 cases /431948 assertions), UI89/4333. A32,768-path synthetic model
control, four parallel CTest prop cases and one native synthetic preview control
(48 assertions, actual frames/visible geometry) pass. See VALIDATION.md for scope.

Next: huge/deferred-tree catalogue scanning, remaining visible inspector/transform
costs and sustained painted sessions; focused displacement tools/strokes and prop
skin/body authoring remain separate planned features. No general operator, custom
asset or Hammer/engine acceptance is inferred. No rollback/release copies.

## Retained A5.52 Source prop workflow

Implemented a document-owned modeless Source Prop Browser: mounted MDL catalogue,
folder/all-term search, demand-loaded orbit/zoom preview and explicit replace/place.
Replacement is model-only and preserves native class/transform/skin/body/custom
keys/outputs. Placement uses a point prop class from the current FGD and normal
active-viewport/grid positioning, with one atomic undo. Reuse selected class (or a
single available class); otherwise ask rather than blindly guessing static/physics
compatibility. Mounted path and Source studio-header checks supplement normal
native edit admission. Busy/read-only, unavailable assets and stale actions refuse.

All seven full suites pass offscreen (583 cases /431810 assertions), UI88/4195.
One owned native synthetic preview passes26 assertions, including frame swaps,
non-background framebuffer pixels and unchanged native bytes after undo. No general
operator/animation/physics/custom-asset or full native-window-suite claim is made.
Preview skin is explicitly not applied; body is inherited for selected-prop preview.

Next: focused displacement tools/strokes; prop skin/body authoring and engine-aware
usage validation; larger-catalogue responsiveness and real custom-asset/Hammer/game
fidelity checks. Existing long-session/performance gates remain open. See
SOURCE_UX_PLAN.md. No rollback or release trees.

## Retained A5.51 direction — Source-first editing UX

The owner explicitly authorizes native Source workflow changes, including dedicated
windows where useful. Simplicity means obvious defaults and predictable behavior,
not a prohibition on tool windows. Follow [SOURCE_UX_PLAN.md](SOURCE_UX_PLAN.md).

Implemented first: a document-owned, modeless Source Material Browser with folder
navigation, supported lazy thumbnails, full VMT paths, all-term search and explicit
Apply versus Use for new brushes. Source material choices are idempotent, not
clear-on-second-click swatches. New Source brush UV defaults are 0.25 in all three
profiles; existing authored UVs are preserved. Tests cover no-op/undo, stale intent,
selection and asset changes, reload, read-only/busy states and single-window reuse.
Final seven full suites pass, with offscreen UI85/4107; earlier native UI84/4098 passed.
Actual shipped Source profiles are now parsed in regression tests: required empty
surface/content flag arrays accompany the new defaults.

Next UX priorities: mounted-content prop browser with 3D/skin previews and explicit
placement/replacement; focused displacement editing with viewport strokes rather
than numeric rows as the main workflow. These require real backend admission and
undo, not just rearranged controls. Existing performance, custom-asset/Hammer/game
and long-session/operator gates remain open. No rollback trees or archives.

## Retained A5.50 continuation — native loading and painted controls

Native VMF reading/parsing and eligible private scene construction now use the
joined load context as well as the initial content stages. Cancellation reaches
native scanning and loop boundaries. Native admission/refusal remains distinct
from worker/content failure and cancellation; smart-tag configuration validation
retains its legacy caller-thread exception behavior. No partially loaded document
or texture/model registrations become current on failure. Inline/headless loading
and strict/read-only native scene guards remain intact.

The painted-window opt-in controls measure actual frame swaps, not just model CPU.
Both supplied forms pass twelve-step edit/undo and transactional controls, plus
401-step bounded strokes on the final tested binary, with exact native restoration
and unchanged originals. Hidden native member inspection invalidates actions now
and refreshes on show; reused flat rows still rebind all fields and current scopes.
Profile picker labels are exposed through Qt accessibility roles. All seven complete
suites pass (575 cases /431,600 assertions); native Windows/offscreen UI80/3985.

**Next:** reduce the visible member-inspector/snapshot cost (latest discrete
edit-to-frame99–114ms), and the structural transform/render cost (roughly34–38ms
transactional steps, not60FPS). Diagnose any repeat of the retained extended-run
frame-presentation timeout using the new owned-window state diagnostics. Continue
longer controlled sessions, remaining bounded authoring, independent custom-asset
and Hammer/engine fidelity checks. Operator acceptance and the full A4/A5 exit
remain open. See VALIDATION.md and the installed receipt; make no rollback trees.

## Retained A5.49 continuation — background Source content loading

Initial Source game/VPK/loose indexing, FGD loading and material catalogue construction
now run in joined worker stages behind a modal progress dialog. Cancel, Escape and
window-close request a cooperative stop; neither partial maps nor global asset
resources are published. A successful map severs its old loading cancellation so
later refreshes remain usable. Non-UI/headless callers retain the inline default.
All seven complete suites pass; UI77/3940 passes with native Windows and offscreen
platforms. Local full-content controls preserve all55,861 names and exact signature
on both supplied forms, with658–666 UI heartbeats and38ms cancellation return.
Native parsing still produces0.40–0.48s gaps. See VALIDATION.md and the installed
receipt; this is not a constant-frame-rate or operator-acceptance pass.

The normal installed candidate passes strict/probe scenes, both owned normal GUI
launches and an actual loading-dialog window-close cancellation to the welcome
window. Inputs/payload and the plain shortcut remain unchanged; no rollback is made.

**Next:** profile and background suitable native parsing/private editor-graph work;
measure genuinely painted normal-window edits/drags and sustained sessions. Preserve
all scene/save/history/content guards. Continue remaining bounded authoring and
custom-asset/Hammer/runtime gates below. No rollback/version/archive packages.

## Retained A5.48 content loading and test gates

The earlier source-only collection-list/lazy-mount/VPK work is now included in the
normal installed A5.48 candidate. Complete content membership and native preservation
remain unchanged; both installed strict/probe scenes and owned normal GUI windows
pass with unchanged inputs/payload. All seven final suites pass, including UI70/3870
twice. Earlier source-only/not-installed/open-fixture entries below are retained history,
not the current installation/test state. Public fixture
updates now use QSaveFile atomic preference replacement without direct-write fallback,
and test compiler timeout before the child can emit a calls file. These fix the
observed test assumptions, not an unproved rewrite of production preference/compiler
policy. Current verification and exact installed status are in VALIDATION.md.

**Owner storage policy:** the A5.40 rollback folder/ZIP, the verified obsolete A4
folder/ZIP/checksum and old A5.39 symbol copy have been deleted at the owner's request
(423,299,706 file bytes reclaimed; about404MiB). Fix forward in the same normal
installation. Do not recreate rollback/version folders, binary copies or release ZIPs.
Retain the active source/build, maps and small provenance/test receipts. Historical
references below to retaining a rollback describe the old policy, not current instructions.
Native preserving-save/atomicity guards and the owner's original maps stay protected.

## Immediate continuation plan

1. **Delivered A5.47 measured UI stall fixes:** exact immutable geometry-proof
   reuse in native visgroup inspection, no whole-map inspector rebuild per active
   drag step, frozen stale actions and complete commit/cancel/session visibility
   refresh. Archive component traversal is allocation-light. The operator's
   performance complaint is not waved away by model-only correctness streams.
2. **Next performance gate:** A5.49 adds joined background game/FGD/catalogue work,
   cancellation and private resource staging on top of A5.48 indexing improvements.
   Normal opening still takes seconds; native parsing/private editor setup and late
   demands need profiling. Measure painted interaction and longer sessions. Local
   load heartbeats and24–26ms unpainted CPU drag steps are not60FPS or operator acceptance.
3. **Delivered A5.45 performance gate:** remove measured repeated indexing and
   immutable-proof work without caching mutable live admission. Both supplied
   forms pass complete unsegmented vertex/edge/face streams over all2,434 ordinary
   brushes; no brush skipping or weakened cache/history guards. This is the
   requested representative history gate, not an unlimited-session guarantee.
4. **Delivered A5.46 ordinary CSG:** normal merge/subtract/intersect/hollow with
   staged fresh identities, preserved native lighting/object metadata, known
   caches and closed native group/entity ownership. Public UI/history/refusal
   controls, retained real-map edits and normal-button BSP25 builds pass. A5.44
   whole-world terrain copy/delete remains available; terrain CSG is not enabled.
5. **Further authoring:** bounded terrain transforms/creation/power/sculpting and
   remaining topology/ownership cases, one capability at a time with provenance/
   reference guards and native save/reopen/history/compiler controls. Never turn
   an unproved data rewrite into a generic exemption.
6. **Completion gates:** custom-material/prop completeness, independent matching-
   Hammer comparison and broader runtime collision/playthrough acceptance. Keep
   automatic normal-app setup, update in place and fix forward; do not create
   rollback/release copies (owner storage policy above).

## Retained source-only continuation — lazy loose mounts and VPK indexing

Source gameinfo loose mounts now snapshot the root shallowly and index a top-level
subtree only when demanded. Queried subtrees and failures stay cached until explicit
reload; unqueried subtrees snapshot on first demand. Reload publishes a new generation,
retains the old one for in-flight queries, and never publishes a partially scanned
root/subtree. Deferred errors are visible and reported once per subtree/generation.
Case-colliding roots use the original whole-tree merger. Non-Source/writable mounts
remain eager; no worker threads or persistent asset caches are introduced.

VPK indexing reuses grouped directory lookups and owns each numbered archive path
once across file loaders. All path/byte bounds remain enforced; a new control also
caught and closed a Windows root-relative archive-entry path admission gap.

Local installed-content control: mount 4.68s before, 3.58s with lazy loose mounts,
2.75s with both changes. Catalogue work shifts from 1.63s to 2.06s because materials
are now demanded later; this is not free deferred work. All 7,676 collections/55,861
materials, exact name signature, and zero catalogue pixel decodes remain unchanged.
The initial full FS22/Model363/UI70/App50/GL21/Img4/Render28 run passes. Six final
suites pass; exact-build UI reruns retain known Windows preference-rename errors
and a transient SourceBuild calls-file fixture failure (SourceBuild/collection
controls pass isolated). These are retained, not declared fixed or hidden by the
earlier green run. Normal candidate GUI opens both native forms and exits cleanly
without writing the inputs. These remain source/build
changes, not an installed A5.48 release; the installed A5.47 app/rollback are unchanged.

**Next performance work:** VPK parsing and first demand of a large loose subtree are
still synchronous. Profile the remaining normal-window startup work, then background/
chunk it with explicit progress, cancellation/lifetime/error and full-catalogue controls.
Check painted editing/dragging and longer actual sessions before claiming the
responsiveness gate complete. Reproduce/resolve the retained UI test findings
before promoting this continuation to the normal installation. See VALIDATION.md and local
`SourceBroom-build-checks/lazy-content` (not committed).

## Earlier source-only continuation — collection selection startup work

`Map_Assets.cpp` now converts each collection path to its natural-sort string once,
rather than on every comparison. With no explicit enabled-folder property, the
disabled list returns empty directly instead of sorting/subtracting two identical
catalogues. Exact case/whitespace/zero-padding distinctions, partial/empty/unknown
selections and explicit-reload freshness remain covered; no content/native data
cache is introduced. The synthetic 8,192-folder/eight-query control improves from
1,293ms to222ms locally. Full Model362/UI70 pass; installed-content checks retain
all55,861 material registrations, the exact name signature and demand-only decoding.

This is built and smoke-tested **source/build-tree work, not an installed A5.48
release**. The normal installed A5.47 application and rollback are unchanged.
One sequential normal-window pair is not a causal loading benchmark, and initial
mounting still takes seconds. The later lazy-mount/VPK continuation above addresses
part of this gate, not all of it. Background/progressive loading still needs
precedence, errors, cancellation/lifetime, complete catalogue and reload freshness
controls before replacing the normal installation. Painted interaction, longer
sessions and human acceptance remain open. Evidence: VALIDATION.md and local
`SourceBroom-build-checks/continuation-catalog` (not committed).

## Current status

- **A5.47 interactive performance candidate:** owner A5.46 feedback establishes
  that native operation works but loading/editing responsiveness is not accepted.
  Whole-map inspector cache validation was repeated per edit; exact immutable
  proofs are now reused and inspection waits until an outer drag ends, with no
  stale-authority shortcut. CPU/full-unshown-window single moves improve about
  0.95s to0.094s; drag steps24–26ms. Archive path-allocation work is reduced and
  local normal opening improves14.72s to8.86s; loading/painted FPS remain gates.
  Current Model362/UI69/FS20/App50/GL21/Render28 pass and both retained CSG maps
  compile through the current Build path to BSP25. Earlier UI/qualifier failures
  remain recorded; no new human/runtime/Hammer acceptance is inferred.
- **A5.46 ordinary CSG candidate:** Convex Merge, Subtract, Intersect and Hollow
  act through the regular menus on native ordinary brushes. New object/side IDs
  and whole replacement batches are staged; lighting follows explicit kernel
  input-side provenance, not rediscovery with a widened plane tolerance. Known
  cached groups, brush-entity parents, empty-owner cleanup, native saves and exact
  history are covered. Merge/intersection require a common immediate parent;
  opaque/reference/displacement input and conflicting ambiguous lighting refuse.
  Interactive caps are256 inputs,65,536 input faces and4,096 intermediate/output
  brushes, not compiler-format limits. Both private forms retain eight hollowed
  owners each (2,439 to2,481 brushes), exercise merging and undo/redo, save/reopen,
  and compile through the normal Build button to BSP25. Originals are unchanged.
  Model362/162637, App50, GL21 and Render28 pass; UI67/68 retains the known unrelated
  Windows preference rename failure; the eight CSG UI variants pass.
- **A5.45 representative history performance:** immutable original indexes/layout/
  cache proofs are reused; live binding/ownership/side-state validation remains
  fresh. Full unsegmented vertex, edge and face command streams cover all2,434
  ordinary brushes in each form, with five terrain guards and no ordinary refusals.
  Longer arbitrary histories, whole-startup timing and unrestricted bulk CSG are
  not certified by those streams.
- **Retained A5.44 native terrain ownership candidate:** normal Duplicate/Delete on admitted
  whole world displacement brushes, including authored samples and generated
  copies, with independent IDs and exact history/native saves. Strict nested
  metadata checks include lossless Source32/Strata64 vertex-mask words. The
  1,048,576-sample limit covers retained session owners and is staged atomically
  across addition batches. Both supplied forms pass all five owners,542assert
  each; both retained moved-copy maps compile through installed Momentum's three
  tools to BSP25. Full Model348/159975, App50, GL21, Render28 and offscreen UI67
  pass; supplemental Windows UI has two retained non-terrain failures. No new
  runtime or Hammer acceptance is implied. Terrain group/entity ownership,
  topology, mirror/nonuniform scale, creation/power/general sculpting remain gated.
- Fork established from upstream `6e9185edd35e614f96864cd20a7abe4fed23e408`.
- **A0 complete:** repository and ordered plan.
- **A1 complete:** native, lossless VMF document foundation and read-only corpus
  checker. All 38 supplied maps pass byte-preservation and
  in-memory mutation checks with original SHA-256 hashes unchanged.
- **A2 implemented and verified:** native-backed VMF scene construction, stable
  bindings, Source UVs, explicit opaque-feature restrictions, and GUI opening.
  The 38-file supplied corpus remains byte-identical; the A5.1 larger finite
  preview envelope constructs 35 strict editable scenes. Three remain refused
  for editable loading. A5.3's separate, explicitly chosen read-only preview opens
  all 38 with original bytes/IDs intact and clearly counted unprojected solids;
  this is not editable repair or a complete-scene claim.
- **A3 implemented for the first alpha:** game-configurable loose/VPK content,
  bounded VTF/VMT base-texture preview, CSS/Momentum/generic Source 1 profiles,
  and demand-driven pixel loading. Actual CSS and Momentum GUI previews render
  and close cleanly. This is not full Source shader or MDL rendering.
- **A4 automated loop verified; manual acceptance pending:** bounded native-backed
  brush/entity edits, undo/redo, preserving Save As/backup transactions, and an
  external Compile / Compile & Play dialog. An authored ramp edit saves/reopens
  natively; classic Source and Strata compilers build BSPs that load in isolated
  FTESurf clients. Independent Hammer++ reopening/visual inspection is pending
  in [lextest.md](../../lextest.md), so the full A4 exit is not yet claimed.
- Windows packaging/install smoke passes. No public binary release is claimed.
- **Retained A5.43 everyday editing / compile-play candidate:** complete redundant native
  cache recipes and admitted cached-group ownership. All2,434 ordinary brushes in
  both supplied forms pass the vertex/edge/face/clip audits in complete independent
  segments, with zero ordinary-brush refusals; five displacement guards remain.
  Retained changes, cached-group clone/history, native save/reopen and subsequent
  edits pass. Actual production Build & Play compiles an edited real copy through
  Momentum's three tools, validates BSP25 and loads a uniquely named Surf map.
  A new textured platform is visible and supports the player in an owned runtime
  spot-check. Safe filename prefixes preserve mode inference. Missing custom
  materials, long-history performance, human Hammer/full-map playthrough,
  arbitrary CSG and terrain authoring remain separate. Full Model344/App50/GL21/
  Render28 pass; UI66/67 retains the known unrelated preference rename failure.
- **Retained A5.42 candidate:** exact cached-coordinate translation and material/UV-only
  preservation no longer need a spatial association. Complete shared-face
  incidence can prove shape correspondence beyond the local fallback. Both
  supplied forms pass all2,439 brush move/material admissions and whole-map
  move/save/history; the reported brush also passes vertex/clip/save/reopen.
  Stray startup controls are parented before visibility; an owned native trace
  shows only the document window. External Tools++ is an explicit coherent-trio
  choice with CPU VRAD and unchanged game/runtime/BSP contracts; a real CSS20
  control compiles. Windows long temporary/backup siblings use extended native
  I/O without relaxing atomic-save protections, fixing the prior full-suite
  save failure. Full Model341/UI67/App50 pass. Native loading still takes seconds;
  incomplete cache topology, arbitrary CSG/terrain, independent Hammer/visual and
  whole-map runtime acceptance are not certified.
- **Retained A5.41 candidate:** ordinary native vertex/edge/face handle edits can split,
  add and remove facets using typed source attribution, fresh side IDs and atomic
  admitted replay states. Known cache incidence rewrites follow edited geometry;
  correspondence is bounded by unique quarter-gap neighborhoods, not one world
  unit. Real Strata/Hammer++ map samples:25/25 vertex/save/reopen/undo/redo each;
  Strata clip25/25. An edited real map compiles through Momentum to BSP25.
  Repeated preflight extension warnings retain counts/first location without
  exhausting the default budget; later errors and distinct limits still refuse.
  App2622/50 passes. Earlier UI3469/66 passes; final UI65/66 retains the known
  preference rename failures. Final Model337/338 retains a save failure in the
  untouched native-visgroup test (isolated passes); no fix/suppression claimed.
  This is not unrestricted CSG/displacement/Hammer/runtime acceptance.
- **Retained A5.40 candidate:** document-scoped automatic compile setup. Steam libraries
  feed the detected-game selector; known CSS/Momentum layouts supply a coherent
  stock compiler trio, engine and paths. Read-only readiness checks give missing
  SDK/tool guidance; manual overrides persist per game directory. Legacy settings
  migrate only for matching content, retaining unknown contracts as Generic.
  Focus838/3, final full UI3469/66 and App2445/50 pass; real installed stock CSS20
  and Momentum25 starter compiles pass without changing the input. An earlier UI
  run reproduced the known preference rename failure; no fix/skip is claimed.
  Games/SDKs must already be installed. No broader native editing/runtime claim.
- **Retained A5.39 candidate:** imprecise Strata/Hammer++ caches (17% of the owner's
  brushes) editable within a quarter-gap, 1-unit vertex tolerance, pure moves
  carrying precise points; entity `hidden { solid }` no longer blocks a map.
  724 real-map clips on 33/38 maps. Hidden solids, unsupported group owners and
  face-adding vertex edits still refuse.
- **Retained A5.38 candidate:** Clip (front/back, Both) and Flip on brushes with Strata
  point_data or Hammer++ vertices_plus caches (every brush in the owner's maps);
  changed faces' caches rewritten to the corpus conventions, cut faces cached,
  untouched bytes kept. 634 real-map clips on 31/38 maps saved, reopened and
  re-edited. Partial/mixed caches, displacements, hidden solids and unknown
  entity references still refuse, as do brushes with imprecise caches (17% of
  corpus brushes; next). Strata/Hammer++ reopening pending.
- **Retained A5.37 candidate:** mixed-power (2–6) native displacement POSITION sewing in
  the same connected 2..64 selection: full shared base edges only, coincident
  samples averaged once per junction, finer-only edge samples moved onto the
  solved coarser edge; T-junctions refuse. Staged all-mesh commit, one
  Undo/Redo/Save As/reopen. Focused core 35537/21, inspector 410 and full
  Model330/UI64/App50/GL21/Render28
  pass; seven builds with zero compiler diagnostics. No re-powering, normal weld,
  neighbor data, SDK/Hammer parity or new human acceptance. Keep whole
  A5.36/A5.35/A5.25; full Source development continues.
- **Retained A5.36 candidate:** connected2..64 same-power native displacement POSITION
  sewing, full unique shared base edges and simultaneous original-position means
  at multi-face junctions. Staged all-mesh commit, one Undo/Redo/Save As/reopen;
  no unneeded offset table for an unchanged member. Inspector281 after desired
  connected3 red (198 controls), focused core2888/13 and full Model322/App50/
  GL21/Render28 pass. Current UI63/64 only known untouched Unicode preference
  rename failure, no skip/fix/retry. Seven builds0 compiler diagnostics/six held
  fingerprints/direct parent review. Read/derived-build/serializer boundaries and
  private object fields remain A531; corpus proof retained, not re-dated. No
  normal weld/neighbors/mixed-power/SDK/Hammer/new human/full Source acceptance.
  Keep whole A5.35/A5.33/A5.25 recovery; full Source development continues.
- **Retained A5.35 candidate:** static literal `$color`/`$color2` RGB factors in known basic
  previews, five fragment configurations +masked terrain, independent of raw alpha/
  opacity/fade. Same GPU3847 passes after59 desired RGB runtime failures; full
  Model316/UI64/App50/GL21/Render28 pass, seven builds0 compiler diagnostics,12 held
  fingerprints. Legacy scalar1 omission preserved after regression, not arbitrary
  scalar parity. HDR/proxies/per-pixel tint coupling/full gamma/branch semantics
  remain guarded/pending. No geometry/layout/native writes; corpus proof retained.
  Keep whole A5.34/A5.33/A5.25; human/Hammer and full Source support still pending.
- **Retained A5.34 candidate:** standard WorldVertexTransition modulation-mask preview on
  demanded brush materials: mounted scalar path, flat third data image, shared
  byte budget, red/green weight remap and sampler2 restoration. No layout/geometry/
  native-write widening. Same GPU3587 passes after128 desired runtime pixel RED;
  full Model315/UI64/App50/GL21/Render28 pass, seven builds0 compiler diagnostics.
  GPU values are synthetic shared-cache Vertex type through real holder/VBO/Face
  stages, not actual native cache construction. VMF/corpus boundaries retained,
  not rerun. Transforms/proxies/masked-blending/selfillum-enabled masks stay gated;
  no full shader/SDK/Hammer/new human acceptance. Keep A5.33/A5.32/A5.25 recovery.
- **Retained A5.33 candidate:** same-power single-shared-edge native displacement POSITION
  seams via staged XYZ offsets, one undo and preserving Save As/reopen. Partial,
  ambiguous/disconnected/power/readonly guards stay; no normals/neighbor/topology
  or general sculpt/sew claim. Model177/UI170 and full Model314/App50 pass.
  Earlier UI64 passed; latest63/64 only known untouched preference rename, no fix/
  skip/suppression. Zero compiler diagnostics on8fingerprints/direct parent review. Exact reader/
  serializer bodies unchanged: A531corpus retained, not re-dated. Human/Hammer/
  arbitrary compiler/full Source pending; keep A5.32/A5.31/A5.25 recovery.
- **Retained A5.32 candidate:** current3D-view eye/look capture into a LIVE camera draft,
  not an automatic native write or viewport/FOV/roll change. Owned provider and
  existing scoped Add/Apply/history; active2D/invalid/guarded modes refuse.
  UI175/3, full UI64/App50 pass on9compiled UI fingerprints; intermittent preference
  rename passed this run, not fixed. Retain unchanged A531 Model312/corpus and A527
  GPU boundaries, not re-dated. Human/Hammer/all-layout/full Source pending.
- **Retained A5.31 candidate:** native displacement per-vertex XYZ offsets and explicit
  absent-table initialization, production history/Save As and independent distance/
  alpha. Partial/empty/case-aliased data stays protected; alpha aliases also now deny
  typed authoring without flattening. Offset Model449/3 and actual UI116/1 pass;
  full Model312/App50 pass, UI63/64 only known untouched Windows preference rename.
  Five-target build0 without compiler diagnostics, nine fingerprints/direct parent
  review, fresh corpus38/35+same3 reasons/38 and original hashes. No full Source,
  sculpt/sew/new/power/normal authoring, arbitrary compiler or human/Hammer/GPU
  acceptance. Keep whole A5.30/A5.29/A5.25 recovery; pending small owner check.
- **Retained A5.30 candidate:** scoped LIVE native camera eye/look/record CRUD and stored
  active choice, production undo/redo/Save As, not generic raw-entry writes.
  Strong IDs/revisions/staged replay and protected unknown shapes; saved Tools
  remains saved/read-only. No viewport capture/motion or projection/FOV import.
  New Model262/live UI136, full Model309/App50 and fresh corpus38/35+same3/38 pass;
  original38 SHA unchanged. UI63/64 keeps the untouched known Windows preference
  Unicode-rename failure, also isolated; no skip/suppression. Actual five-target
  builds0 new warnings,17 fingerprints and direct parent review, not independent/
  Hammer/human/all-layout or full Source acceptance. Keep whole A5.29/A5.25 recovery.
- **Retained A5.29 candidate:** direct saved native Source Tools entry, including explicit
  read-only previews, without autosaving current drafts or creating/enabling a
  compiler/launcher. New/non-native documents remain refused; repeated entry
  preserves the same-path dialog/review. Local optional-BSP target changes clear
  approval without saving build settings; existing rights/header/budget gates
  remain. Tools132, native Qt menu-to-root75 and regular offscreen UI61/61 pass;
  product/UI builds have zero compiler warning/error lines on eight fingerprints.
  App50 and Model299/Render28/GL21/GPU2693 are retained prior boundaries, not new
  runs. Direct parent review only; owner/Hammer acceptance pending. No camera
  authoring/persistence or full Source claim. Keep whole A5.28/A5.25 recovery.
- **Retained A5.28 candidate:** separate saved camera eye+look navigation, retaining
  eye-only behavior and existing unsafe-target guards. Double-before-float
  direction, opposite/vertical heading, pending position animation, Qt forwarding
  and original map/file preservation act. Tools118/actual MapWindow26 and full
  UI60/App50 pass; actual product/UI builds have no compiler warning/error lines.
  Model299/Render28/GL21/GPU2693 remain A5.27 unchanged-boundary evidence. Parent
  review only; new human/Hammer pending. No camera/native-metadata authoring,
  active-camera persistence, build authority or full Hammer camera state import.
  Full Source support continues; keep whole A5.27/A5.26/A5.25 recovery.
- **Retained A5.27 candidate:** finite scalar VMT opacity0..1 only for explicit
  translucent, noncutout basic previews. Both brush/prop demanded metadata and
  Patch inheritance act; strict/nontranslucent/cutout/terrain/invalid/proxy paths
  remain refused. Native packed production GPU2693, material136 and brush/prop10224
  assertions pass. Seven-target build has no compiler warning/error lines; full
  Model299/UI59/App50/Render28/GL21 pass. Parent review only, new human/Hammer
  acceptance pending. No catalog decode, image-budget/native-geometry authority,
  full shader compatibility or performance claim. Keep whole A5.26/A5.25 recovery.
- **Retained A5.26 candidate:** explicit initialization of an entirely absent native
  displacement alpha table, then existing per-sample editing. No automatic
  repair of present partial/empty/unknown data or wider geometry authority.
  Initialization is a separate undo boundary; save/reopen, unchanged geometry,
  normal alpha collation and original bytes have acted controls. Actual full
  Model298/UI59/App50/Render28/GL21 and seven-target build pass without new
  compiler warnings. Parent review only; new control/Hammer checks pending.
  Keep whole A5.25 as recovery; full A6/Source support is not complete.
- **Retained A5.25 correction:** owner-confirmed A5.24 scrambled vertices traced to the
  real cache36-byte/upload-holder32-byte mismatch. Shared complete vertex type
  and typed production copy fix that boundary without changing native geometry,
  source bytes or edit/save authority. Production upload141 and packed real-GPU
  checks2597 pass. Previous shader/draw-count controls missed the upload seam.
  The owner confirmed the same-map geometry/edges view works. Other editing,
  performance/maps and Hammer acceptance were not confirmed. Avoid A5.24.
- **A5.24 known-broken candidate, superseded by A5.25:** basic WorldVertexTransition brush/terrain preview loads
  two mounted VTF layers under one retained-byte budget. Native alpha0..255 is a
  separate vertex blend weight; opacity and editor fade remain independent.
  Existing scalar Apply/undo/redo invalidates the real node cache, with no native
  geometry/save-authority change. Default strict/base-only material modes remain
  strict; masks, independent transforms and proxies still refuse. Bump/detail/
  specular rendering, paint/smoothing and full shader parity are not implemented.
  Current Model296/GL21/UI59/App50/Render28 and real GPU2580 assertions pass; seven
  targets build with zero warnings/errors. The old intermittent preference issue
  is not proven fixed. Parent review only; owner appearance/Hammer check pending.
- **Retained A5.23 candidate:** explicit per-sample stored displacement alpha0..255 through
  the face inspector and normal native Map preflight/history. Complete original
  alpha rows only; no-op/surgical save/reopen/exact undo/redo preserve source and
  geometry. Missing alpha does not disable valid height editing. This is not
  material blending, paint/smoothing, topology or missing-row creation. Full
  Model294/294 and the inspector pass; full UI58/59 retains the known unchanged
  Windows preference rename failure. Actual client/checker/test builds have0new
  diagnostics; parent review only, owner/Hammer weight acceptance pending.
- **Retained A5.22 candidate:** explicit own-record native visgroup RGB authoring through
  the existing scoped request/history. Three bounded channels and separate Set
  in the LIVE inspector; absent RGB is not an invented default, same-value is
  lexical no-op, and unsupported/repeated scalar color is color-only protection.
  Retained and moved-subtree emission, new drafts, save/reopen, exact undo/redo
  and stale-row refusal are covered. Actual preimplementation RGB REDs retained;
  A5.22 fullModel292/UI59 and product/checker builds0 new diagnostics. No
  member editor.color/tint/propagation/color removal or new geometry authority.
  Parent reviewed the six-file delta; owner/Hammer RGB acceptance pending.
- **Retained A5.21 candidate:** loaded/new manual-visgroup tree CRUD, ordered direct
  assignment/unassignment and explicit manual Show/Hide through owning scoped
  snapshots and the LIVE UNSAVED Map inspector. Native wrapper/manual/automatic
  causes remain independent of ordinary session visibility; native-hidden bodies
  are not picked, selected through aggregates or submitted through showHidden.
  Protected/unprojected rows remain explicit, hidden-member recovery uses metadata
  handles, and ordinary session hiding saves without changing native flags.
  Full Model289/UI58/App50/Render28 and actual cached-ownership128 assertions pass,
  zero new compiler warnings; corpus38/35/38 and every original hash unchanged.
  Whole-family review findings were reproduced and fixed; focused independent
  re-review reports no remaining blocker. Human/Hammer acceptance is pending.
  No automatic classification, RGB/wrapper/automatic authoring or reconstructed
  Hammer checkbox; unsupported geometry/cache ownership remains guarded.
- **Retained A5.20 candidate:** ordinary validated NON-displacement point_data/vertices_plus
  ownership: duplicate/delete, whole/partial plain brush entities and safe entity
  parent additions. Generated copies continue move/save/reopen/further ownership;
  no cache/ID stripping or global opaque allowance. Exact source closure, original
  side ownership and canonical unique generated prototypes are validated even for
  unchanged geometry. Both actual inputs128 assertions/focus91/model260/App50 and
  zero-new-warning product builds pass. Same corpus38/35/38/original hashes.
  Displacement ownership, cached-member groups/target ancestors, reparenting,
  clipping/topology and malformed/unknown payloads remain guarded. Owner/Hammer
  retry pending; full visgroup/hidden/advanced Source authoring remains outstanding.
- **Retained A5.19 candidate:** parsed displacement meshes and validated point_data OR
  vertices_plus now compose for typed whole-brush translation/proper rotation/
  positive uniform scale. No frame/schema/tolerance inference change: only the
  existing parsed-side allowance reaches cache staging before unchanged later
  shared-frame/base-mesh checks. Actual discovered same-ID terrain brushes in BOTH
  files pass61 assertions; focus83/model252/App50/productbuild0/newwarnings0 pass.
  Same load/metadata38/35/38/input hashes, separately scoped brush evidence. Unknown
  mesh/cache, stale/one-sided or inconsistent frames, nonuniform/shear/reflection/
  topology/other opaque operations remain guarded. Owner retry pending; larger
  native operation/visgroup/hidden authoring still outstanding.
- **Retained A5.18 candidate:** Hammer++ `vertices_plus` implicit-order polygons share the
  strict indexed `point_data` ring/incidence/winding correspondence and surgical
  xyz patcher. Exact block IDs prevent cross-schema admission; mixed caches refuse.
  Observed inert preview-root shapes are separately validated, not `*_plus`
  whitelisted. Both actual original and Hammer++ Map/save/reopen/further-edit/undo
  paths pass54 assertions; fullmodel249/focus80/App50 and real productbuild0/new
  warnings0 pass. Corpus load/metadata38/35/38 and original hashes unchanged, not
  universal brush acceptance. Nonempty LUT/texlight/backgrounds, future root fields,
  mirrors/topology and combined displacement/cache motion remain guarded. Owner
  retry pending. Larger native visgroup/hidden authoring still needs its protocol.
- **Retained A5.17 candidate:** native Strata `point_data` polygons no longer blanket-block
  supported brush-content edits. Strict indexed cache/ring matching, whole-brush
  vertex incidence and preserved relative winding admit same-combinatorics motion,
  positive scaling, bounded boundary edits and UV/material changes with surgical
  row updates. The exact owner brush passes actual Map move/save/reopen/undo/redo;
  the native-ID-matched Hammer++ `vertices_plus` variant correctly remains guarded.
  Model246/246, affected77, App50 and actual app/checker rebuild0/newwarnings0 pass;
  corpus load/metadata38/35/38 and original hashes unchanged, NOT universal brush
  acceptance. Mirrors/topology/point-data clone/delete/group/clip and combined
  displacement/base-cache motion remain restricted. Owner retry pending. Next
  separate schema increment: `vertices_plus`, before larger visgroup authoring.
- **Retained A5.16 candidate:** live native cordon editing now handles loaded modern and
  legacy ordinary controllers plus new modern records, multiple boxes, names and
  optional activation. Atomic Map history, scoped handles, exact no-op/raw save,
  stale-action refusal and live UNSAVED UI are separate from the read-only saved
  inspector. Fit copies valid selection bounds without changing selection or soft
  bounds. No viewport clipping, automatic legacy migration or compiler-region
  guarantee. Full model243, post-private-rename model24, App50 and affected UI13
  pass; real callers rebuilt0/no new warnings, independent focused review ready.
  Corpus38/35/38 and all38 originals unchanged. Human/Hammer acceptance pending;
  keep whole A5.15 as recovery. Visgroup/hidden authoring needs a larger loaded
  membership/visibility protocol, not a misleading fresh-only toggle.
- **Retained A5.15 candidate:** ordinary native Group/Ungroup actions now handle supported
  loaded/new/duplicated nested groups, plain world brushes and whole ordinary
  entities. Native group IDs/membership are staged together; physical editor groups
  do not change VMF lexical solid/entity ownership. Undo/redo restores exact live
  siblings/selection; native reopen uses deterministic lexical order. Derived
  `Group <id>` labels need no name prompt; rename and visgroup/layer/hidden/linked
  authoring stay guarded. Ambiguous references isolate their components, not
  independent plain brushes; opaque geometry-reference protection remains active.
  Review-found malformed membership, duplicate added-index notifications, parked
  replay and opened-context failures have acted regression controls. Full Model219,
  App50 and affected UI5 pass; actual app/checker/UI callers rebuilt with no new
  compiler warnings. Fresh focused review found no remaining blockers. Manual
  owner/Hammer acceptance is pending; keep whole A5.14 as recovery.
- **Retained A5.14 candidate:** ordinary native BOTH clipping now retains Front under its
  original identity and adds Back as a same-parent sibling with remapped stable
  IDs. Loaded/new/template/duplicated world and supported plain brush-entity
  routes use one staged whole-batch admission and command; no-op subjects remain
  untouched, mixed selections retain them, and undo parks exact siblings without
  leaking them into saves. Redo restores the same nodes/IDs and native source
  attributes. Actual preview cut material/UV mismatch was reproduced and repaired;
  first-nearest ties and both orientations are tested. Full Model201/App50, Both9,
  retained native8 and ClipTool4/670assert pass, actual app/checker/UI build0/zero
  new warnings. Focused independent review found no remaining blockers. Corpus
  remains38/35/38 with38 original hashes unchanged; final receipts record portable
  boundary evidence. Other CSG/topology and displacement/hidden/opaque/ref bypass
  remain guarded. Generic failure policies stay unchanged. Owner/Hammer checks
  remain pending; keep the whole A5.13 kit as recovery.
- **A5 bounded candidate implemented; full exit pending:** FGD-backed property
  hints and ordered/repeated Source outputs, bounded static MDL/VVD/VTX preview,
  saved-file metadata inspection/camera-eye navigation, native capability
  preflight, target BSP-header checks, leak/position diagnostics, and explicit
  custom-only distribution ZIPs. These are [bounded tools](SOURCE_TOOLS.md), not
  arbitrary metadata authoring, complete dependency discovery or all-branch support.
  A5.15 separately admits ordinary native groups; the saved-file inspector itself
  remains read-only.
  The A5.1 usability follow-up removes duplicate initial Source indexing and
  quadratic enabled-folder selection. A5.2 adds bounded native new-map/brush/point
  creation, plain-object duplication/deletion and brush-entity ownership, with
  side-identity admission, stable ID allocation and preserving undo/save.
  A5.3 adds an immutable partial compatibility preview with default-deny commands,
  no-delta/exclusive-copy safeguards, and persistent omission diagnostics. Texture
  work resumes fairly, dead catalog resources compact once, and the browser
  avoids unnecessary full relayouts; large initial mounts still take seconds.
  A5.4 corrects Source prop winding and VMT mask/opacity handling, preserving
  editor fades with actual GPU controls. Material settings show game-level roots
  without pruning the catalog or rewriting saved subsets on presentation.
  The owner accepted the observed A5.4 visual retry; detailed Hammer/authoring
  gates remain pending. A5.5 adds bounded, on-demand scalar Patch VMT inheritance
  for brush/prop textures through existing mounts, not full Patch/shader support.
  A5.6 adds demanded `$nocull` two-sided brush/prop previews and scoped restoration
  of prior polygon state, preserving explicit overrides and existing alpha/fade.
  This is not backface lighting or another winding/shader rewrite. The owner
  gave overall A5.6 visual approval; specific surface/Hammer gates stay pending.
  A5.7 honors explicit supported nonzero `$alphatestreference` through demanded
  brush/prop/Patch previews; absent0.5 remains an editor fallback, not certified
  branch defaults. That candidate did not admit scalar$alpha. A5.27's
  narrow explicit-translucent path above is separate; zero/sentinel cutoff
  semantics are still not guessed.
  [Validation](VALIDATION.md) records current Fs20/Gl21/Mdl175/Ui43 passes,
  focused Gl990/Mdl7654 and GPU2539 assertions. The earlier intermittent Windows
  preference rename failure remains unfixed despite the current passing run.
  Final receipts retain the source/binary/run distinctions and appearance gates.
- A5.8 starts A6 with native power2..6 displacement meshes, picking/bounds and
  selected-face distance editing; A5.9 adds **whole-base translation** and A5.10
  **proper rotation** through normal commands, UV policy, undo and preserving saves.
  Every displacement shares an exact motion frame; numeric overflow/cancellation
  refuses before world mutation, not merely after a finite-bounds check.
  A5.9 also adds bounded Source-only entity skins for simple fixed FGD studio
  paths, preserving other-game/explicit/legacy/dynamic declaration semantics.
  Common integer VTF formats retain bounded RGBA8 preview. Full A6/Source support
  is not claimed: displacement nonuniform scale/shear/flip, sculpt/create/power/sew, blend
  materials, overlays/instances and broader shader/model tools remain pending.
  All 184 model entries and native focus4,009 assertions/41 cases pass. Review
  overflow red->green364/2 acts through Core and Map; affected UI129/3 and existing
  GPU2,539 remain valid. Earlier
  Fs20/Gl21 remain valid; the known untouched Windows preference failure is
  preserved/unfixed, not all UI green. Native appearance/Hammer checks remain
  pending; A5.9 is recovery.
  The A5.11 candidate adds explicit **positive uniform scaling** of
  whole displacement brushes through both normal scale APIs, including numeric
  distance/elevation/offset handling, UV locks, continued rotation/movement/height
  edits, undo and native saves. Conservative exact input intent still denies
  nonuniform transforms. A short transaction-leaf fix also preserves saving valid
  Windows filenames whose old temporary names exceeded the path budget.
  Current source checks: model187/187, native5,257 assertions/39 cases and affected
  UI129/3; actual app/checker/UI callers rebuilt without new warnings. Fresh
  read-only source review found no blockers.
  A5.11 also adds static Source model **bodygroup selection** across
  multiple bodyparts/models and blank choices, with selected render geometry,
  bounds, picking, entity refresh and canonical caches. Source studio defaults
  honor `body`; explicit and non-Source declarations retain their semantics.
  Review-discovered duplicate GPU uploads and body-zero browser bounds were fixed
  and acted: four unique meshes retain four VBOs across body/skin renderers and
  release all buffers when renderers go away. Model187/187, GL21/21, body-focused
  2,748 assertions/6 cases, weak-holder63/1 and targeted UI129/3 pass; actual public
  callers rebuilt without new warnings. Fresh fix review found no remaining
  blockers in its inspected scope. Corpus remains document38/strict35/preview38
  with all38 originals unchanged. Root-pose/preview only, not animation or full
  shader/FGD parity. Clean pinned portable staging opened owned CSS and Momentum
  document windows with System-only PATH and normal exits0; final installed
  artifact/runtime provenance belongs in the candidate receipt. Independent
  native/browser/Hammer acceptance remains pending; retain A5.10 as recovery.
  No Source compiler, Valve content, or third-party/user map is bundled. See
  [alpha instructions](ALPHA.md) for the owner test path.

A stage is complete only when its exit criteria have evidence. Parsing is not
semantic validation; byte preservation is not Hammer compatibility; a build is
not a playable-map test. Keep those claims separate.

## Non-negotiable contract

1. VMF is the authoritative map source, not an export from Quake MAP.
2. Preserve ordered/repeated keys, IDs, references, unknown blocks, comments,
   line endings, original numeric text, and unedited bytes.
3. Native VMF is distinct from a compiler's output BSP version. Keep game/target
   profiles separate from compiler profiles.
4. Never silently discard an unsupported feature. Preserve it safely, restrict
   the affected operation, or refuse an unsafe save with an actionable reason.
5. Unedited surf planes and UV axes must not be rounded or reconstructed.
6. Use installed external compilers first; do not copy restricted SDK code into
   the GPL editor or redistribute compilers/assets without permission.
7. Keep source documents independently reopenable in Hammer. Do not make a
   SourceBroom sidecar authoritative for data VMF can represent.
8. No original corpus file is a write target. Use owned copies for future
   Hammer/compiler tests. Public fixtures must be newly authored or licensed.

## Implementation order

### A0 — Fork, ownership, and a reproducible starting point

- Preserve upstream history/license and record the pinned base.
- Keep Source-specific changes reviewable and avoid an early wholesale rename.
- Establish the existing CMake build on the development machine.

**Exit:** accessible fork, recorded upstream SHA, documented build entrypoints,
and an ordered plan. Full application rebranding is not required here.

### A1 — Lossless native document core

- Parse VMF's ordered KeyValues-like block/property structure.
- Retain source-token spans rather than rewriting every field through floats.
- Represent repeated outputs and opaque extension blocks without flattening.
- Support surgical replacement of existing value tokens; reject invalid edits.
- Add malformed-input diagnostics and explicit resource limits.
- Add a read-only diagnostic tool and run it on the supplied Momentum/Hammer
  corpus without committing those files.

**Exit:** focused tests prove syntax is actually parsed, no-edit serialization is
byte-identical, edits affect only the selected token, duplicate keys remain
ordered, malformed inputs fail, and the external corpus is unchanged by hash.

**Not claimed:** geometry semantics, viewport rendering, Hammer acceptance,
compiler acceptance, or safe filesystem save/overwrite transactions.

### A2 — VMF-to-scene bridge, initially read-only

- Map world/entities/solids/sides onto the existing scene and brush model.
- Parse planes and UV axes with checked double-precision conversions.
- Keep explicit native-document-to-scene and stable-ID mappings.
- Preserve hidden objects, visgroups, editor blocks, and unrepresented data.
- Recognize document/feature versions and report capabilities explicitly.
- Enable GUI opening only once unsupported features cannot masquerade as a
  complete editable map. Start with a clearly labelled read-only preview.

**Exit:** synthetic brushes and representative real maps appear with correct
bounds, winding, materials references, IDs, and UVs. Invalid geometry produces
specific diagnostics, not dropped faces. Unsupported objects remain intact.

### A3 — Source content and an honest viewport

- Discover Steam libraries and installed game paths; allow manual overrides.
- Resolve gameinfo search paths, loose files, VPKs, and mount precedence.
- Evaluate MIT-licensed sourcepp components before implementing formats anew.
- Load VTF and the common VMT shaders/parameters; display explicit fallbacks for
  unsupported materials. Evaluate Strata VTF 7.6 separately.
- Cache content indexes and thumbnails without blocking the editor thread.

**Exit:** known installed HL2/CSS/Momentum materials resolve with verified
precedence. Missing assets and unsupported shaders are distinguishable. No
Valve assets are copied into the repository or distributed with the editor.

### A4 — First complete brush-edit → compile → play loop

- Add reversible, native-backed brush/entity edits and undo/redo.
- Preserve IDs, face references, plane precision, UVs, and unrelated bytes.
- Restrict transforms that would invalidate opaque attached data.
- Implement Save As and transactional save/backups before enabling overwrite.
- Configure one known-working external toolchain/profile end-to-end.
- Provide a simple Build & Play action and useful compiler diagnostics.

**Exit:** edit a surf ramp, save a new VMF, reopen it in Hammer++, compile it,
and play the BSP in FTESurf. Check ramp joins/collision and inspect the compiler
logs. An owner visual/in-game check is valid evidence for what was observed;
it is not a substitute for preservation or numerical claims.

This is the first interactive alpha, **not** a claim of complete Source support.

### A5 — Everyday Source authoring

**Candidate boundary:** basic native brushes/points can be created, duplicated,
deleted and placed in supported plain brush-entity ownership, without a Quake
MAP round trip. Arbitrary topology and opaque-reference mutations remain gated.
Plain uncached non-displacement brushes already admit valid nonuniform scale,
shear and flip through normal commands; six actual Map/UV-lock controls on A5.22
verify existing behavior, not a newly implemented transform feature. Cache,
displacement, opaque-reference and prop restrictions are separate and unchanged.
Existing native entities have typed FGD hints and an ordered output table;
supported props have a static root/default-pose preview.
Ordinary native groups now have bounded scene Group/Ungroup authoring (A5.15).
The saved-file metadata inspector stays read-only. A5.16 separately admits live
ordinary cordon authoring in map properties. A5.21 separately adds manual-visgroup
hierarchy/direct membership and explicit manual visibility intent, without
wrapper/automatic flag authoring, automatic classification or a reconstructed
Hammer checkbox. A5.22 separately adds explicit own-record visgroup RGB only,
not member editor.color, object tint or color propagation. A5.30 adds scoped
LIVE camera record/active-choice authoring separately. The saved-file inspector
is still read-only; its distinct eye and A5.28 view-navigation actions preserve
or apply look direction respectively, without projection/FOV import. A5.29 makes
that saved inspection reachable directly on read-only previews, not editable.
Custom dependency discovery is incomplete and writes an explicitly reviewed
new distribution ZIP, not a BSP pak lump. Generic Source remains configurable
without certifying arbitrary branches. [Tool limits](SOURCE_TOOLS.md) and
[human gates](../../lextest.md) remain part of the full A5 exit.

- Basic native object creation, stable object/side IDs, duplication/deletion,
  limited brush-entity ownership and preserving command history/save.
- Entity FGD integration and Source input/output editing, including repeated
  outputs and both documented output separators.
- Source MDL/VVD/VTX props and branch-specific model variants.
- Visgroups, hidden objects, groups, cameras, cordons, and meaningful validation.
- Separate classic Source and Strata target/compiler capability profiles.
- Dependency packing with exclusions for stock/copyrighted content.
- Leak display, clickable errors, build presets, and repeatable launch settings.

**Exit:** representative brush/entity/prop maps survive edits, undo, save,
Hammer reopening, and the selected compiler. Unsupported branch features are
reported before a misleading successful build.

### A6 — Advanced native Source features

The current foundation admits bounded native meshes, distance samples, selected
proper similarity transforms and separately stored alpha samples (A5.23).
A5.26 adds explicit absent-alpha-table initialization; A5.31 adds independent
per-sample XYZ offsets and explicit absent-offset-table initialization. A5.33
adds bounded same-power position-seam sewing; A5.36 extends this to connected
2..64-mesh patches with simultaneous junction means, and A5.37 admits mixed powers
by moving finer-only edge samples onto the solved coarser edge. A5.44 separately
adds whole-world displacement duplicate/delete without changing mesh topology or
reinterpreting compiler masks. None claims smooth-normal welding, SDK neighbor
generation or general sew support. A5.27's
bounded scalar VMT opacity is distinct from displacement weights or shader parity. This foundation
does not complete A6: stored blend-weight editing is not full shader blending,
paint/smoothing or topology/power/sew, and independent native acceptance remains
pending. The remaining feature/exit requirements below still apply.

- Displacements: correct topology, normals, offsets, alpha blending, sculpting,
  sewing, transforms, undo, and serialization.
- Overlay corner editing, overlay transitions, and overlays that follow their brush.
- Instances and their fixups, with explicit flattening/export semantics if used.
- Branch extensions, prop scaling, and other supported target-specific data.

**Exit:** each feature has a preservation control, an actual edit, independent
Hammer/compiler verification, and a playable representative output. Preserving
a feature's bytes alone does not make it editable or supported.

### A7 — Easy setup, surf tools, performance, and packaging

- Project wizard with automatic content/toolchain detection and clear repairs.
- Surf-specific ramp/seam/alignment tools, based on real mapper feedback.
- Profile large maps on the same machine/content against existing editors.
- Improve load time, frame-time spikes, selection, undo cost, and memory based
  on measurements; do not advertise "faster than Hammer++" without evidence.
- Incremental rebranding, installers, crash reporting, and cross-platform builds.
- Publish alpha artifacts only with an explicit capability/limitation checklist.

UX/performance work is continuous, but must not displace the correctness gates.
Using the same compilers does not itself improve compile speed.

## Test corpus policy

Initial owner-provided corpus: 38 VMFs, 131,550,600 bytes, from the local Momentum
editor maps directory. This is a useful syntax/preservation sample, not evidence
of coverage of every Source branch or feature.

- Read originals in binary mode; compare SHA-256 before/after local validation.
- Report document and structure counts so an opaque pass-through cannot count as
  parser coverage. Exercise an in-memory token edit as the acted control.
- Keep original names/content and machine-specific result logs out of commits.
- Request additional maps when a specific upcoming feature needs coverage, not
  an indiscriminate collection of every available VMF.
- Before A4, ask for a quick owner check of a newly compiled test ramp rather
  than building a large visual automation framework.

## References and candidate reuse

- [TrenchBroom Source support](https://github.com/TrenchBroom/TrenchBroom/issues/1159)
- [Strata BSP support](https://wiki.stratasource.org/modding/overview/bspsupport)
- [Strata BSP v25](https://wiki.stratasource.org/modding/formats/bsp-v25)
- [Strata gameinfo](https://wiki.stratasource.org/modding/formats/gameinfo)
- [Strata VTF 7.6](https://wiki.stratasource.org/modding/formats/vtf-v76)
- [sourcepp](https://github.com/craftablescience/sourcepp) — evaluate component
  maturity and dependency licenses; filesystem/model support is not assumed complete.
- [WifeRadiant](https://github.com/erysdren/WifeRadiant) — implementation reference;
  do not copy code without checking its specific license/provenance.
- [Tools++](https://ficool2.github.io/HammerPlusPlus-Website/tools.html) — use local
  executables; redistribution requires a separate permission check.

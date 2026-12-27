# SourceBroom known findings

## Owner compiler follow-ups — status updated 2026-11-22

Individual status below; unchecked items remain queued from 2026-11-19:

- [x] **Incorrect unchanged-map complaint:** the reported text was the pre-build
  overwrite question, not dirty-state detection or a failed-run result. It now
  explicitly offers to rebuild the currently saved VMF and conditionally retain
  the old BSP on failure. Synthetic UI recompilation verifies newly edited saved
  bytes reach fresh staging; default-No consent/native/publication guards remain.
  Focused build tests 8/8 and full offscreen UI 200/200 pass. Exact owner-map replay
  and installed-compiler acceptance are not claimed; see DEVELOPMENT 2026-11-22.
- [ ] **VMF input browser:** put a right-hand **Choose… / Browse…** control beside
  **VMF Map File:** (owner described it as a choose-folder option). Make selection
  of the intended VMF/map location clear; do not silently change the open document,
  game profile, unsaved map or output folder.
- [ ] **Compact installed-tools state:** **Tools++ ready** should not occupy a
  full-width row. Prefer a small status or hide the setup action once installed
  and active, retaining an Advanced/manual recovery route and useful tooltip.
- [ ] **Strata compiler on CSS:** investigate compiler producer separately from
  destination/runtime format. Explain disabled choices. Verify whether the
  installed Strata toolset offers genuine CSS/BSP20-compatible output before
  exposing that combination; default Strata BSP25 is not CSS BSP20. Keep current
  header/format/launch admission gates until supported and tested.
- [ ] **Compile form order:** move compiled-map/output-location controls after
  the Advanced compiler options in the form's visual/tab order.
- [ ] **Plain-language format label:** replace or explain **Compiler output
  contract**, e.g. **BSP format / target game**, with brief compatibility help.
- [ ] **Stock Valve SDK compilers:** discover complete VBSP/VVIS/VRAD sets from
  installed Source SDK/game authoring tools and show clear availability/platform
  requirements. Distinguish SDK Base runtimes from authoring-tool installs;
  consider an explicit trusted Steam installation route. Do not mix trios,
  silently download/run proprietary executables or assume Windows tools run on
  Linux without a configured runner. Read-only local metadata confirms an
  existing complete Windows trio under `SourceSDK/bin/source2009/bin/`
  (`vbsp.exe`, `vvis.exe`, `vrad.exe`); none was executed by this task.

- **A5.61 Offset XYZ / demand-backed prop folders / same-call ownership reuse:**
  Existing-row viewport offsets add a captured world-axis vector with spherical
  linear falloff, Shift reversal, one undo/cancel and unchanged native/save guards.
  Missing/partial/session-initialized offsets refuse; no other native tables,
  topology/power/base or neighbor stitching are authored. Folder labels prepare on
  the joined worker; one demand-backed combo model reset replaces per-folder Qt
  items/conversion.100k-folder controls establish structure, not bounded latency.
  Entity-root ownership sets reuse successful results only within one observation;
  distinct row/owner opaque policy and all fresh identity/geometry checks remain.
  VPK/WAD public cancellation now stops within cached traversal and proves no
  partial matcher input, clean retry, casing/payload/reload and legacy parity.
  Ten targets,8 suites656/452688,18 inspector CTest cases, native cases20/3078 pass.
  Four offset-painted SDK rooms power2/4 pass CSS BSP20/Momentum BSP25;2 power6
  controls refuse before children. Initial compiler heap exhaustion and handoff
  encoding/baseline recovery are retained; lower-concurrency build passed cleanly.
  Two-child ownership microcontrol11.6294->9.6107ms/512 observations is not real-map
  visible latency or FPS evidence. GUI/OS/lock/sort waits, terrain creation/power/
  sew/smooth and independent acceptance remain open; whole plan not complete.

- **A5.60 joined background prop catalogue / opt-in preview placement bounds:**
  One worker discovers mounted MDLs and prepares owned paths/folders; coalesced
  refresh, cancellation, epoch/map-generation discard, hidden/teardown handling
  and synchronous filesystem/document lifetime barriers prevent partial/stale use.
  Legacy find remains tolerant; explicit-token queries propagate errors and check
  lazy/cache/disk/archive/virtual enumeration, filtering and merge cancellation.
  Same-map remounts preserve staged skin/body/part, including repeated remounts
  before CPU metadata is ready. Real deferred indexing errors reach the live
  document logging hub on the worker without touching widgets. Opt-in frame-zero
  selected-body surface bounds replace only the placement box; default FGD bounds,
  native admission/history and explicit class remain unchanged. Not collision or
  physics, ground/surface alignment, animation or arbitrary custom-model support.
  Ten targets,8 suites649/441826,18 inspector CTest cases, native executions9/581
  pass. Local8195 paths: constructor2ms/catalogue ready67ms/24 filters39ms. Final
  GUI insertion/filtering and OS/lock/sort cancellation latency remain unbounded;
  direct lazy lock-wait/absolute-OS schedules lack deterministic runtime controls.
  FS review fallback/cancellation and pending-part findings fixed. Build alias and
  fixture/verification-driver failures retained. Further terrain/placement/scan/
  latency and independent acceptance remain in PLAN_STATUS.md; no full-plan claim.

- **A5.59 named parts / alpha brush / progressive loaded folders:** named part/
  choice combos synchronize with packed body without changing other digits or
  constructing Cartesian variants; bounded display-name fallback and same-path
  metadata freshness covered. Face brush now Distance/Alpha, original alpha rows
  only, clamp0..255, no geometry/row repair. First-success outer long-running scope
  ID separates rapid strokes while native one-shot/legacy collation still works.
  Loaded material folders stage128 operations/GUI turn, cancel/restart and publish
  complete; revision/map-generation gates cover unnotified same-size replacement.
  Not cold filesystem discovery or bounded cleanup/final publish/thumbnail work.
  Seven suites611/440556,18 CTest inspector cases, native executions10/2625;
  eight normal distance/alpha SDK rooms pass2/4, four6 inputs refuse before children.
  Extended real-map edits66–69ms/drags~29ms still miss60FPS, exact undo/input hashes
  hold. Failed includes/fixtures/filter selection and too-broad scope collation
  iterations retained; native guards unchanged. Remaining create/power/vector/
  placement/huge-scan/latency and operator/Hammer/engine gates: PLAN_STATUS.md.
  Isolated source workers + read-only reviews, one normal in-place install, no
  commits/pushes or rollback/version/binary-backup/release archives.

- **A5.58 bounded native authoring / SDK admission:** explicit prop skin/packed-body
  read/stage/apply and atomic appearance placement; model replacement stays model-
  only. Opt-in3D distance brush on one selected native terrain face, Ctrl+Alt+left
  gesture, Shift-at-start lowering, visible radius/amount, whole-stroke undo/cancel.
  Existing distances only; no alpha/offset/base/power/topology/neighbor changes.
  Immutable key views/range comparisons/per-call side reuse retain native guards.
  Both installed SDKs crash on power6 controls; Build now refuses before any child
  unless scalars are quoted and a unique power2..4. No repair; BSP target/Generic/
  custom tools are not exceptions. Four normal painted-room pipelines pass CSS20/
  Momentum25, both power6 controls safely refuse. Seven suites604/434903, selected
  native Windows6/812,18 parallel inspector CTest cases. Both60-edit/901-drag real-
  map controls retain exact undo/unchanged originals. Extended visible edits69–71ms
  and drags~30ms still miss60FPS; slower short and failed controls are retained.
  Whole plan NOT complete: see docs/sourcebroom/PLAN_STATUS.md for remaining code,
  huge scans, terrain/prop workflow, responsiveness and human/Hammer/game gates.
  One normal installation, no rollback/version/binary-backup trees or release ZIPs.

- **A5.56 native content/index work:** seven validators reuse the existing immutable
  source index; combined member observations share a fresh per-call context tree,
  reciprocal identities and no cross-call live/admission cache. Independent legacy
  observation and index lifetime/late visibility controls pass. Local24 admissions
  with16,384 unrelated points: brush80.17 ->11.68ms, point73.69 ->6.73ms. Not whole-
  editor FPS: visible edits95.81/90.24 ->98.19/87.72ms, hidden34.01 ->28.39ms.
  Seven full suites591 cases /433246 assertions, UI93/4671, Model370/163906;35
  parallel scene cases and two901-step painted controls pass, exact native undo,
  over1080 frames and unchanged inputs. Failed harness/setup attempts retained.
  Visible refresh/coalesced idle work, huge-tree scanning, authoring tools and
  operator/Hammer/engine gates remain. No rollback/release copies; see receipts.

- **A5.55 native member search/snapshot work:** native ID/owner/direct-reference
  all-term filtering with counts, empty-action disabling and stale/hidden selection
  safety. Filtering never truncates native closures. Ownership validation uses
  temporary indexed rows/bounded graph walks, plus one fewer authored snapshot copy;
  no persistent admission cache or weaker guards. Local12 admission snapshots276ms
  before,200–248ms after;24 filters3–5ms. Seven full suites pass590 cases /432938
  assertions, UI93/4671, Model369/163598;15 parallel inspector CTest cases. Two
  native extended controls each pass60 edits/undos +901 drag steps,1086/1087 frames,
  exact undo and unchanged inputs. Earlier420-frame failure retained; this is not a
  root-cause/full-session/60FPS claim. Visible edits89–102ms still need work. Snapshot/
  transform costs, huge trees, displacement/prop authoring and operator/engine gates
  remain. No rollback/release copies. See installed exact source/binary receipts.

- **A5.54 demand-rendered native members:** a flat read-only model formats only
  requested cells, shares immutable snapshots and restores identity/selection/scroll
  after edit/undo. Highlight changes invalidate pressed actions; backend admission
  remains independent. Local 8,192-member / 12-refresh control:1176ms before,
  307–502ms after (final318ms full /303ms snapshot); snapshots still dominate. Seven full suites pass
  offscreen587 cases /432221 assertions, UI92/4606;14 parallel CTest inspector cases
  and native scroll plus three real-map painted controls pass. Visible edits still
  cost86–102ms to a frame; drag31–38ms is not60FPS. Initial test-assumption failure
  retained. Snapshot/transform costs, huge-tree scanning, long sessions, displacement
  tools and operator/Hammer/engine gates remain open. See exact installed receipts.

- **A5.53 responsive prop catalogue:** cached metadata/flat Qt rows replace item
  reconstruction per search keystroke. Local offscreen8,195-path/24-change control
  improves6,394ms to33ms with unchanged counts/native bytes. Not painted FPS or
  mount/indexing latency. Keyboard/filter identity, hidden staging and surviving-
  filter stale presses are covered. Seven complete suites pass offscreen584 cases /
  431948 assertions, UI89/4333; native synthetic preview48 assertions. Huge/deferred
  tree scans, visible inspector/transform costs, longer painted sessions, focused
  displacement tools and operator/custom-asset/Hammer/engine fidelity remain open.
  See VALIDATION.md and exact installed receipts; no rollback/release copies.

- **A5.52 Source Prop Browser:** mounted MDL list, folder/all-term search, lazy
  orbit/zoom preview, model-only replacement and atomic viewport/grid placement
  with a current-FGD point-prop class. Native keys/outputs/undo preserved. Seven
  complete suites pass offscreen (583 cases /431810 assertions), UI88/4195;
  one native synthetic preview passes26 assertions with visible geometry. Skin
  controls preview only; bodygroup/skin authoring, animation/physics/engine-aware
  usage, huge-tree indexing latency and real custom-asset/operator fidelity stay
  open. Focused displacement tools are next. See SOURCE_UX_PLAN.md and the exact
  installed receipt. No rollback, binary backups or release archives.

- **A5.50 continuation: native initial loading and painted controls.** Joined native
  reading/parsing/private scene work, cooperative native cancellation and typed
  failure handling preserve the current document and staged resources. Seven full
  suites pass (575 cases /431,600 assertions), Windows/offscreen UI80/3985. Hidden
  member inspection invalidates stale actions and refreshes on show; reused flat
  rows rebind fresh data. Profile picker rows have full accessible names. Final
  rendered edit/undo and401-step bounded stroke controls preserve both originals
  and exact native undo bytes. Latest local loading gaps55–63ms, not guaranteed.
  Visible-member discrete edits remain99–114ms; transaction frames34–38ms are not
  60FPS. A prior extended run stopped presenting after420 frames; failure retained,
  state diagnostics added and final controls pass, but no root cause/long-session
  acceptance is asserted. Continue visible-pane/snapshot and transform profiling,
  longer controlled sessions, authoring/custom assets and independent Hammer/game
  acceptance. No rollback or release trees. See VALIDATION.md and the installed
  receipt for exact build versus installation status. The normal installed strict
  checker, both owned opens/closes and actual progress-dialog close/cancel pass.
  The welcome title now says SourceBroom; actual Windows UIA reads the picker’s
  visible full row names and cancels without creating a map. A first probe assumed
  wrong/offscreen names and mishandled modal cleanup; its owned-process failure is
  retained, and the corrected installed actor exits0 with unchanged payload.

## Retained findings

- **A5.49 installed continuation: background initial Source content loading.** Joined game/FGD/
  catalogue workers, modal progress with cooperative cancellation and private model/
  texture registrations preserve the current document on cancel/error. Retired
  cancellation cannot poison successful-map refreshes. Seven complete suites pass;
  UI77/3940 passes on native Windows and offscreen. Native Windows cross-button
  visgroup action ordering is now fail-closed at the second press, with a deterministic
  regression; UI fixtures deploy their own graphics resources. Both real-map controls
  retain55,861 names/exact signature and unchanged originals, with658–666 UI heartbeats;
  cancellation returns38ms locally. Native parsing still causes0.40–0.48s UI gaps.
  Painted edit/drag latency, longer sessions, native parse/editor setup, custom assets,
  further authoring and independent Hammer/gameplay acceptance remain open. See
  VALIDATION.md and the installed receipt; no60FPS/full Source parity claim. Fix forward
  in the single normal installation; do not recreate rollback/release packages.
  Installed strict/probe scenes, both owned GUI launches and actual loading-dialog
  close/cancel pass unchanged. The welcome window still has an upstream TrenchBroom
  title; cosmetic branding remains a separate follow-up, not an editing/data failure.

- **A5.48 installed: fixture gate fixes and fix-forward storage policy.** Preference
  reload fixtures use atomic QSaveFile replacement (no direct-write fallback), retaining
  distinct mtime/content/reload/unsaved-key controls. Twelve repeats and first full
  UI70/3870 pass. Timeout fixtures explicitly cover a child killed before its calls
  file, while requiring timeout/exit/no promotion and no further compiler stage.
  All seven final suites and two full UI70/3870 runs pass; installed strict/probe
  scenes and normal GUI pass both native forms, unchanged originals/payload. See
  VALIDATION.md. Production preference/compiler policies are unchanged; no blanket
  OS-error cure is claimed. Owner removed A5.40 and verified old A4 copies plus old
  A5.39 symbols (about404MiB); do not recreate them. Source/build/maps remain intact.

- **Source-only continuation: lazy loose mounts and faster VPK indexing.** Source
  gameinfo mounts defer unused top-level loose subtrees; grouped VPK parents and
  immutable shared chunk paths avoid repeated index work. Initial seven-suite run
  passes; six final suites pass while UI reruns retain known Windows preference
  rename and transient SourceBuild calls-file fixture findings. Isolated SourceBuild/
  collection controls pass; findings remain open. Installed-content membership/signature/decodes
  remain exact; local mount control improves 4.68s to 2.75s, with some material work
  deferred to catalogue demand. A Windows root-relative VPK path guard gap is closed.
  Normal installed A5.47 is unchanged. VPK indexing/large first demand are still
  synchronous; painted interaction and longer sessions remain unverified. Details
  and retained failed attempts: docs/sourcebroom/VALIDATION.md.

- **Source-only continuation: collection-selection startup work reduced.** Natural
  sorting converts paths once, and the default all-enabled state avoids sorting
  identical catalogues for subtraction. The synthetic8,192-folder/eight-query
  control improves1,293ms to222ms; full Model362/UI70 and unchanged installed-content
  name/signature/demand-decode checks pass. Normal A5.47 installation is unchanged.
  Mounting remains several seconds; this is not background loading or painted
  responsiveness acceptance. See ROADMAP.md and VALIDATION.md for next gates.

- **A5.47 partially resolves the reported UI performance blocker.** Whole-map
  visgroup polygon validation ran at every observed drag step. Exact immutable
  proofs are reused and inspector refresh waits for the active edit boundary,
  freezing stale actions and handling commit, empty cancel and session-only
  visibility. Sampled CPU/UI single edits drop from937–998ms to90–97ms;
  drag steps24–26ms. Full Model/UI/FS/App/GL/Render pass. These are not painted
  real-game FPS and do not replace operator responsiveness acceptance.
- **Loading remains a performance finding.** Archive path-allocation work is
  reduced: local normal Strata map-window opening14.72s to8.86s; Hammer++8.00s.
  Game/VPK/material indexing still dominates, and background/lazy asset setup,
  painted drag latency and much longer normal sessions need qualification.
  Earlier A5.45 full-map model streams never established these UI gates.

- **Resolved A5.46: ordinary-brush CSG blanket refusal.** The regular merge,
  subtract, intersect and hollow tools now have closed native ownership, staged
  fresh identities/cache emission, native lighting attribution, exact history and
  save/reopen. Explicit kernel-side provenance fixes a real-map hollow refusal
  without relaxing geometric matching or unknown-data guards. Both supplied forms
  retain eight hollow edits and pass normal-button Momentum BSP25 builds. Terrain
  CSG, cross-parent merge/intersection, opaque/reference rewrites and general
  authoring remain protected. Input/fragment/session budgets remain explicit.
- **A5.46 validation:** full Model362/App50/GL21/Render28 pass; CSG UI8 variants
  pass. Full offscreen UI67/68 retains the known QPreferenceStore AccessDenied
  rename. An earlier dummy-tool fixture-start failure is retained; isolated
  SourceBuild passes. No preference fix, new runtime or human Hammer acceptance
  is inferred from the new editing/compiler checks.

- **Resolved A5.44: whole-world displacement duplicate/delete.** Closed ownership
  proof now covers original and registered side/payload provenance, unchanged or
  rebuilt known base caches, and every native displacement field/table. Ordinary
  Duplicate/Delete commands retain authored distance/alpha/offset state, unique
  IDs, save/reopen and exact history, including generated-owner deletion. Native
  Source ten-word32 and Strata five-word64 allowed-vertex masks are losslessly
  validated and preserved. A genuine Strata real-map refusal drove the extra
  public full-width mask RED/GREEN test, including overflow/count/fraction guards.
  Both real map forms pass all five owners (542assert each), and both moved-copy
  maps pass installed Momentum VBSP/VVIS/VRAD to BSP25. Originals unchanged.
  Session-retained native displacement owners share the existing1,048,576 sample
  ceiling; multi-parent batch overflow leaves bindings, IDs and bytes unchanged.
  Terrain group/entity ownership, clipping/topology, mirrors/nonuniform scale,
  creation/power/general sculpting, unknown data and independent Hammer acceptance
  remain open; this is not a blanket displacement ownership exemption.
- **A5.44 supplemental Windows-platform UI run:** full offscreen UI67/3654 passes,
  but an extra native-Windows run has two failures: synthetic cross-pressed
  visgroup controls and a fixture-input open in the camera inspector test. Neither
  is repaired, suppressed or claimed fixed. Windows GL21/Render28 and App50 pass;
  seven-target final build has no compiler diagnostics. Failed setup/platform
  attempts remain in the local A5.44 evidence, not credited as passing tests.

Later requested feature work belongs in [the roadmap](docs/sourcebroom/ROADMAP.md).
These are observed limitations/follow-ups, not a claim that all have a product fix.

- **Resolved A5.43: complete redundant caches and cached native groups.** The
  operation audit found one further ordinary-brush blocker: valid complete cache
  cardinality need not equal the compiler hull. Strictly recognized complete
  uniform caches now have an explicit intentional-edit rebuild recipe, not a
  guessed correspondence or plane repair. Cached group projection/ownership now
  uses the same closed layout/reference/side-state checks as ordinary ownership.
  All2,434 ordinary brushes in both forms pass complete segmented shape audits;
  five displacement brushes remain guarded for unsupported deformation/ownership.
- **First-open game selection and accessibility.** A raw VMF without a game
  header still asks for its Source profile (choose Momentum for the supplied
  Strata map); this is not a stalled load. The installed custom game-list items
  paint their titles but expose blank UI Automation names. The acting smoke
  verifies the three installed/sorted Source profiles before selecting Momentum.
  Improve accessible item names separately; do not call an unacted selector an
  application load failure or skip the choice by repairing the user's VMF.
- **Resolved representative A5.45 native history timeout.** Repeated original/
  live indexing and immutable-layout/cache proof work were measured and removed
  without caching mutable admission. Complete unsegmented vertex/edge/face
  streams pass all2,434 ordinary brushes in both forms, with five explicit terrain
  guards and no ordinary refusals. This supersedes the earlier600s timeout and
  segmented-only evidence for those exact streams, not arbitrary longer sessions
  or bulk CSG. Preserve native/session resource limits and fresh live authority.
- **Runtime asset completeness.** The edited real-map copy builds and loads in
  Momentum; a new textured platform is visible and collision-supports the player.
  The compiler still reports unavailable original custom materials, and parts of
  the runtime scene are dark. Do not call this complete visual parity or silently
  redistribute assets from another game. Independent Hammer/visual review and
  a full-map gameplay check remain open.
- **Resolved A5.42: full-model save failure — native visgroup test.** The new
  diagnostic identifies Windows error3 with a261-character temporary path, not a
  visgroup/serialization failure. The destination was valid but its generated
  sibling exceeded legacy MAX_PATH. Native I/O now extends long Windows paths
  consistently for creation, reading, promotion and cleanup; exclusive creation,
  external-change checks, no-replace publication and recovery backups remain.
  A dedicated long-parent test first fails, then passes creation/replacement/
  backup/unchanged/refusal controls. Full Model341/341 now passes. No save retry,
  skip or shortened/fuzzed assertion hides the old failure.
- **Native editing scope — `mdl/VmfScene.cpp`.** A5.41 enables typed convex brush
  vertex/edge/face topology edits with native side attribution/cache rewrites.
  It is not arbitrary CSG or displacement creation/sculpting. Derived cache
  handling in A5.42 separates exact tuple translation and material/UV-only
  preservation from shape correspondence. Shape edits can use a complete unique
  shared-face incidence graph, with cyclic checks; bounded quarter-gap matching
  remains the fallback, not a world-unit cap. All2,439 brushes in both supplied
  forms pass move/material admission and whole-map move/save/history. The reported
  brush also passes vertex/clip/save/reopen. Incomplete/different cache incidence
  can still refuse shape changes; A5.43 adds the complete uniform derived-cache
  rebuild recipe described above, not arbitrary CSG/terrain support. Brush
  geometry and unknown/reference-data safety still apply. The real runtime check
  is a platform spot-check, not human Hammer/full-map gameplay acceptance.
- **Automatic setup scope — `ui/SourceBuild.cpp`.** A5.40 discovers installed
  CSS/Momentum stock toolchains and keeps overrides per content directory. It
  does not install games/SDKs or infer arbitrary Source branch compatibility.
  Generic games and optional runtimes still need explicit matching paths.
  A5.42 adds an explicit external Hammer++ / Tools++ choice: complete single-folder
  trio, CPU VRAD default, no download, no implicit game/target/runtime change.
  Normally classic Tools++ cannot substitute for Strata25; mismatches refuse.
  Real CSS20 staged Tools++ control passes; the full private map was not compiled
  with Tools++ and no broader branch compatibility is certified.
  Steam discovery currently reports malformed metadata rather than silently
  claiming success; a manually chosen game directory remains usable. Readiness
  is path checking, not proof a game loads the resulting BSP. Further setup work
  should add tested per-game layouts, not borrow a different game's compiler.
- **Editable scene compatibility — `lib/TbMdlLib/src/VmfScene.cpp`.** Three of
  38 supplied external VMFs still refuse strict editable loading: duplicate IDs,
  invalid UV scale and an incomplete brush. A5.3 explicitly previews all 38 read-only,
  preserving native bytes and reporting unprojected solids without invented
  geometry. This is not a strict-loader fix or repair. All 38 pass lossless checks.
  Preserve diagnostics/input hashes and obtain a minimal licensed/authored
  reproducer before changing strict tolerances. Falsifier: production strict
  `SourceBroomVmfCheck --scene` accepts correct bounds/UVs with no silently dropped
  object; malformed controls still refuse. External names/content/logs stay private.
- **Initial Source content latency — `mdl/GameFileSystem.cpp`,
  `mdl/LoadMaterialCollections.cpp`.** A5.1 removes the redundant initial rescan
  and quadratic browser membership lookup, without dropping catalog entries.
  A5.3 fixes queue starvation, quadratic retirement and redundant browser relayouts;
  catalog enumeration measured about 3.14s instead of 3.89s for 66,741 registrations.
  A5.42 removes observed transient top-level startup panels, not this latency;
  the large native map still took about14s to show on the measured host.
  Initial mounting remained several seconds and was slower in those subject runs
  (about 6.51s vs 5.23s). Whole-startup improvement is not established. These are
  two fresh processes per arm on one host with OS caches unflushed, not a latency
  guarantee or Hammer++ comparison.
  Falsifier for further optimization: same complete catalog/name signature,
  zero metadata-triggered pixel decodes, explicit-reload add/remove freshness,
  and lower measured initial latency. Do not use a stale cache or prune content
  to manufacture an improvement.
- **Source alpha/shader fidelity — `mdl/SourceContent.cpp`, `shader/AlphaFunc.fragsh`.**
  A5.4 fixes shader-mask opacity and prop winding; its basic alpha hints do not
  implement arbitrary shader opacity, combined translucent/cutout blending,
  scalar `$alpha`, proxies or full shader effects. A5.5 resolves bounded scalar
  Patch inheritance; nested/conditional/proxy/deletion and overlapping operations
  remain unsupported rather than guessed. A5.6 adds basic `$nocull` and scoped
  polygon-state restoration, not backface lighting. A5.7 honors explicit finite
  `$alphatestreference` in (0,1] through both demanded loaders/Patch inheritance;
  absent0.5 is an editor fallback, not universal Source-default parity. Zero's
  literal/sentinel meaning remains uncertified and explicit zero refuses.
  Falsifier for expanding support: authored controls against the matching Source shader
  retain raw cutout ordering, actual opacity, editor fade, non-Source draw state
  and deferred loading without inventing unsupported effects.
- **Long-session texture residency — `gl/Resource.h`, `mdl/Map.cpp`.** Source
  catalogs no longer force pixel decoding for metadata. Pixels requested by
  scene references or viewport activation can still accumulate over a long
  session; broad browsing/cache eviction is not measured. Falsifier: an
  explicitly bounded repeated browse/open/close workload with real peak/resident
  measurements, correct release behavior and unchanged texture appearance.
  A successful small-room preview is not that evidence.
- **Alpha operation affordances — `ui/MapWindow.cpp`, `mdl/VmfScene.cpp`.**
  A5.2 enables basic native creation/duplication/deletion/brush-entity ownership
  and gates common unsupported clipboard/CSG/clip/content changes before mutation.
  A5.14 enables ordinary Front/Back/Both clipping for loaded/fresh/template and
  duplicated world/plain brush-entity solids. A5.15 adds ordinary native
  Group/Ungroup capability predicates/actions, guarded loaded projection and
  per-component membership isolation; native rename and opened-group removal stay
  unavailable. A5.16 adds live native cordon preflight/history/UI with strict
  controller/box/stale guards; it does not clip the viewport or certify compiler
  regions. Other CSG/topology and opaque/displacement/reference cases still refuse.
  Some upstream topology/hierarchy tools remain visible. Native Copy and Cut now
  carry standalone selections between maps. Portable paste omits map-local
  visgroup references; mapping those definitions between maps is still open.
  Follow-up: complete capability-specific affordances before full A5, not merely save-time
  refusal. Falsifier: each unsupported action is unavailable or explains refusal
  before mutation; supported authoring, transforms, selection and undo still work.
- **Native polygon-cache operation boundary — `mdl/VmfScene.cpp:polygonCacheEdits`.**
  A5.17 fixes indexed point_data content edits; A5.18 separately supports implicit
  vertices_plus and strict observed inert preview roots. A5.19 composes already
  parsed displacement/cache motion for typed proper similarities. A5.20 adds
  validated ordinary NON-displacement clone/delete and safe closed entity-parent
  additions, including generated/reopened continued authoring. Cached-member
  groups/current or target ancestors, reparenting, clipping, mirrors/topology,
  mixed/malformed caches and unsupported displacement transforms/ownership/payloads
  remain guarded. Nonempty LUT/texlight/backgrounds and future root fields
  need their own evidenced contract, not a wider opaque/root whitelist. Falsifier: independent
  accepted/refused indexed/ring controls plus actual source bindings, surgical
  save/reopen/further edit/undo and unchanged original hashes for each new arm.
- **Windows preference regression check — `test/src/tst_QPreferenceStore.cpp`,
  replacement/reload sections.** The A5 full UI run passed 41/42, with this
  untouched test throwing rename `Access is denied` in its task-owned Unicode
  fixture; one narrow rerun repeated it. Later A5.1/A5.3 full runs pass 42/42,
  but A5.3 also observed another full-run failure followed by an isolated pass.
  A5.4 again failed the first full run, then passed alone and full 43/43.
  A5.5 observed full 42/43 and an isolated failure; both were preserved rather
  than retried for green. A5.6's full UI run passed 43/43 with no preference-code
  change. These passes do not establish a fix. Earlier runs observed intermittent
  sharing failures. The host/watcher cause is not conclusively diagnosed and no
  unrelated product/test code was changed to conceal it. Falsifier: a bounded
  same-host control consistently performs both atomic replacements, observes
  the actual reload notifications/values, and preserves missing/malformed-file
  controls without weakening the test or touching owner preferences.
- **Non-Windows identity/packaging — application resources and CMake install.**
  Only Windows has a tested SourceBroom output/package. Check desktop launchers,
  associations, bundle names and runtime dependencies before offering Linux or
  macOS binaries. Falsifier: a clean installed package launches through the OS's
  normal entrypoint with correct identity and resources, not just a build-tree
  executable on a developer machine.
- **Displacement sew rounding — `SourceDisplacement::sewTogether`.** Found by the
  A5.37 review by reading, not observed. (1) A group member whose position differs
  from the computed mean only by rounding (for example Z values 0.1,
  0.15000000000000002, 0.2) still gets an exact-difference offset write, so a mesh
  that did not visibly move can gain an offsets table holding a ~1e-17 entry. This
  predates A5.37. (2) Suspected: a finer-only sample skipped because it lies
  within TransformEpsilon of its target could exceed epsilon against the rebuilt
  coarse curve, refusing a sew that `canSewTogether` admitted. A rotated, inexact
  A5.37 fixture did not show it. Falsifier: a fixture that reproduces either case,
  then a fix that leaves current exact no-op/no-table tests passing.
- **Displacement sew contact refusal is conservative.** A5.37 refuses a selection
  where a boundary touches another selected mesh without being sewn to it and
  either side belongs to a seam group, even when that group would not move.
  Falsifier for loosening it: the same T-junction tests still refuse, and a
  selection whose touching samples provably stay put sews.
- **Rewritten polygon caches — `polygonCacheEdits`/`polygonCacheRows` in VmfScene.cpp.**
  A5.38 rewrites a changed face's point_data/vertices_plus from its new polygon,
  wound like the written plane points and starting at plane point 0 when that point
  is a vertex (the owner's corpus does this on 99.98% of point_data sides). Not
  done: making ring[1..2] equal plane points 1..2, which the corpus also shows; a
  cut side's plane points are the user's clip points and need not be vertices. A
  review suspected Strata may depend on that and could not establish it; 32 corpus
  sides already break it. Rewritten rows also reformat values (`64.00` becomes `64`,
  computed values print 17 digits), leave whitespace-only lines where rows were
  removed and add LF lines to CRLF files. Falsifier: a matching Strata/Hammer++ load
  of an A5.38-clipped copy shows a wrong or rejected shape, or a check of that
  editor's loader shows it reads ring order beyond winding.
- **Vertex edits that change a brush's faces — VmfScene side bindings.** Moving a
  vertex usually splits or merges faces; the new faces have no native side binding,
  so the edit refuses for every brush, cached or not. A5.38 also keeps refusing
  cache rewrites for incidence changes other than a clip or mirror. Falsifier for a
  fix: a vertex edit that adds a face saves new sides with fresh IDs, UVs and (on a
  cached brush) a rewritten cache, and reopens and re-edits like a clip does.
- **Imprecise polygon caches (mostly fixed in A5.39) — `polygonCacheEdits`.** Every
  edit matches each cached row to a plane-derived vertex within 1e-6. Measured on
  the owner's 38 maps (`artifacts/full-source/a538_cache_deviation.py`): 83.05% of
  41,245 non-displacement brushes match exactly, but 6,993 (16.95%) have cached
  vertices 0.0001 to over 1 unit from what their planes imply (2.4% up to 0.01,
  9.7% up to 0.1, 4.2% up to 1, 0.4% beyond). 85 of 153 sampled real-map clip
  refusals were this; 63 of those 85 brushes also refused a plain move and 22
  accepted one; A5.39 found those 22 were hidden brushes that could not be
  selected, so the probe's move was of an empty selection. A5.39 admits offsets
  within a quarter vertex gap and 1 unit; about 1% of brushes (more than 1 unit
  off, or a different vertex count) still refuse. Likely the
  editors keep precise vertices while plane points are rounded. Falsifier for a
  fix: such brushes move, clip and mirror with caches kept consistent (moves
  carry each cached point by its vertex's motion, rewrites follow the planes),
  while ambiguous or far-off (stale) caches still refuse.
- **A5.39 cache tolerance follow-ups (review, calculated, not observed).** (1) A
  pure move is detected when every vertex delta agrees within 1e-9; on badly
  conditioned brushes far from the origin, plane-rebuilt vertices might differ by
  more, so the move would heal imprecise rows instead of carrying them (safe, but
  loses Strata's precise shape). A fractional move of a cube at ~3000 units carried
  correctly. (2) A rewritten face starts at plane point 0 only when that point is a
  vertex within 1e-6; on Strata-shaped imprecise faces it may not be, so the ring
  starts elsewhere. Falsifier: a real-map move that heals, or a Strata reload that
  depends on the start.
- **Hidden solids cannot be edited — VmfScene clip/selection ownership.** Solids in a
  `hidden` wrapper (Hammer's hide) are not selectable, so they refuse clips and
  moves; 37 of the A5.39 real-map samples. Editing them needs a native "unhide" that
  moves the solid out of its wrapper (and back on undo), which is not implemented.
  Falsifier: unhide/edit/re-hide round-trips byte-exactly and Hammer shows the same
  hidden set.
- **Unsupported group owners — `unsupported native group component geometry owner`.**
  22 A5.39 real-map samples (concentrated in three maps) refuse moves and clips
  because their group structure is outside the supported ownership shapes.
  Falsifier: identify the group shapes in those maps and admit them with ownership
  tests, without weakening the closed cached-group guards.
- **Overlay corners, transitions and following — rest of a request of 2026-12-27.**
  `info_overlay` can be placed, previewed and transformed. Still missing: dragging single
  corners (Hammer writes them to `uv0` to `uv3`), `info_overlay_transition`, and overlays
  that move along when only their brush moves. A brush split gives new side IDs, so half
  of the image disappears until **Cover Surface**. Falsifier: an overlay across a wall
  looks the same in Hammer and in game before and after that wall is moved and clipped.

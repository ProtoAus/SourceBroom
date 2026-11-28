# SourceBroom plan status — A5.83 anisotropy and interactive tools

## Linux follow-up — 2026-11-19 (local validation, not a release candidate)

- [x] Bulk VMF destination comparisons with unchanged preservation/refusal guards;
  measured warm ~32 MiB unchanged103→23ms and replacement227→60ms medians. Three
  samples only; writeback variability and later slower runs remain documented.
- [x] Preserve ordinary POSIX destination access bits; new maps remain private.
- [x] Report mount-root traversal errors and retain the prior complete generation.
  Root-error and permission-loss regressions fail before their respective fixes.
- [x] Owned synthetic Linux performance helper; actual Wayland/XCB thumbnail GPU,
  filter parity and painted controls pass without installed assets or original maps.
- [x] Latest full headless gate **873/873**, including completion-fixture readiness
  and early VPK refusal. Last measured native default UI (preceding batch):
  Wayland/XCB **152/152 each**, **18,378 assertions/backend**. Retained native failures
  led to bounded actual-Show/focus/popup readiness, not production scheduling changes.
  Strict Source diagnostics and all capability/content/undo/launch guards remain checked.
- [x] Irrelevant-resource traversal guard with real-notifier/embedded-tag/shared-ID
  regression. Synthetic8192brushes/100unused-browser notifications: median96.821→
  0.030655ms and819200→0brush visits; no overall FPS claim, used work retained.
- [x] Opt-in whole-callback/upload/notification/context/cleanup diagnostics; known
  image-buffer estimates and explicit unknown payloads, not actual driver VRAM.
  Validated idle/deferred-deletion guard and context/current failure handling.
- [x] Lifetime-safe experimental per-manager count admission; orphan queued/running/
  future payloads remain counted, fair continuation/compaction and sync/failure paths
  tested. Default unlimited; no byte budget, global pool or residency claim.
- [x] Persistent thumbnail unit quad: construction **6→46 before / 1→1 after** 20 repaints;
  native quality **42 assertions** and filter parity **6,851 assertions** per backend retained.
- [x] Safe Name-order reuse: 20k materials / 12 query layouts, median **762.93→195.23 ms**,
  **12→0 Name sorts**; exact old tie/subset order, live Usage/Used-only, shadowed entries,
  publication/lifetime keys and cold selective-sort costs remain controlled.
- [x] Empty-smart-tag notification guard: 100 used-texture notifications / 8,192 brushes
  remove **819,200 visits**; registered embedded-default/shared-ID tag behavior retained.
- [x] Existing VPK payload budget now refuses before numbered-chunk access, not
  during indexing: synthetic17/17 (old2fail), exact-boundary/normal-byte controls,
  focused FS/Source6/6 and fresh full headless873/873; no new cap or handle cache.
- [x] Case-insensitive `.VPK` wildcard selection, with spelling/order/payload exclusion.
- [x] Actual local `../build/SourceBroom.AppImage`: fixed Qt launcher base/CPack output
  ownership and explicit observed X11 class; staged28checks, image39/backend,
  mounted6backend/theme combinations,6Python regressions. No real install/default changes.
  Host build needsGLIBC2.43; **not a cross-distribution release**.
- [x] Bundled Qt/GL8native app-scale samples with measured DPR/framebuffers; actual
  portal OpenFile/owned-request Close per backend (not physical Cancel). Source
  quality43assertions×8 and synthetic painted edit/drag/undo100/backend pass.
  XCB editor normal owned close passes; Wayland startup only, then controlled SIGTERM.
- [x] Read-only installed Source 1 catalogue: 5,293 materials / 242 folders, zero initial
  decodes then 1; owned 1,024-brush painted control: 107 assertions, exact undo/input unchanged.
- [ ] Representative scene/browser admission tuning, hard aggregate byte/residency
  policy, registered-tag phase/index-aware used notifications, wide-result title/layout
  costs and large dormant-resource polling.
- [ ] Cold split-VPK/case/cancellation/handle work, full save crash-durability and
  external-writer policy, older-baseline/cross-distribution AppImage release checks,
  explicit XDG migration and physical picker/input/monitor-transition/suspend/taskbar/
  operator acceptance. Programmatic portal cleanup/app-scale tests do not close these gates.

See [LINUX_PERFORMANCE.md](LINUX_PERFORMANCE.md) for the initial failures, follow-up
resolution, measured scope, remaining work, reproducible controls and acceptance criteria. Existing A5.83 status below
is retained historical candidate evidence, not replaced by this Linux audit.

## Retained A5.83 candidate status

- [x] Hardware-bounded anisotropy up to16× for smooth mipmapped textures; native GPU
  state/reset proof and472 CPU assertions for supported/unsupported/mip/cutout modes.
- [x] Whole-scene certification once per outer interactive gesture, retaining candidate
  checks, strict saves/final commits, exact undo/redo/cancel and unsafe-content refusal.
  Controlled Momentum painted update30.81ms→5.58ms; CPU23.85ms→1.66ms. Not universal FPS.
- [x] Displacements toolbar navigation, creation guidance and scrollable Source attributes.
- [x] ICO runtime plugin packaging; isolated old-normal negative/new-package positive
  tests for both locally installed game icons. No bundled game artwork.
- [x] Source-only shipped game resources and game preferences, with legacy fixtures kept.
- [x] Ten final Release targets, zero MSVC diagnostics; eight suites758/1,771,401;
  all18inspector, native UI/GPU/icon controls and48stock SDK pipelines pass.
- [x] Exact installed-normal checker/owned GUI pass with system-only PATH, three Source
  profiles and the new toolbar button actually invoked. Both installed-only icon
  decoders pass; exit0, unchanged input/payload/shortcut, no forced stop.71unchanged
  shipped legacy resources removed. Frozen-code/product metadata closure verified.
- [ ] Broad geometry/picking/loading improvements, arbitrary-map/operator/OS-gesture
  acceptance, full shader/engine parity and whole-roadmap goals remain open.

## Historical A5.82 render/edit UX

- [x] Remove11confirmed abandoned test sandboxes; preserve maps/source/installations.
  New default sandboxes use OS temp, retaining Unicode/test-name coverage.
- [x] Trilinear/linear defaults and clearer filter preference; Source cutouts retain
  authored mips. Legacy hard-cutout/pixel-art behavior remains selectable/retained.
- [x] Independently smooth, stable square material slots with aspect-fitted images.
  No catalog re-sort/re-measure on image arrivals or name-sorted/show-all usage updates.
  Usage-sort/Hide unused still refresh. Cold decode/missing-image costs remain.
- [x] Bounded20k-catalog real brush translate/duplicate+undo A/B and native interpolation/
  aspect/mip proof. No geometry math/authorizer changes or arbitrary-map FPS promise.
- [x] Ten targets/zero MSVC diagnostics;755cases/1,770,789assertions;18inspector;
  11native Windows, alpha/quality GPU, retained model, icons/CSS audit and53SDK pass.
- [x] Exact installed-normal strict checker and owned GUI pass with system-only PATH,
  exit0, unchanged owned input/payload/shortcut and no forced stop. Load7.359s is smoke,
  not latency certification. Metadata-only closure preserves all frozen products/code.
- [ ] Anisotropy, broad mesh/picking/geometry optimization, all-image/shader/engine or
  operator acceptance and whole-roadmap/CompilePal/packing/project-mount goals remain open.

Eight existing implementation/test paths plus five docs; no new source paths. All
2,640 other A581 baseline paths unchanged; cumulative dirty234. Parent source inspection
only, no new independent-review acceptance. No user-original mutation, commit/push or
binary backup/version/staging/release copies.

## Historical A5.81 material libraries and previews

- [x] Material Browser game checklist, asynchronous discovery, explicit Apply and drag
  ordering; remembered editor-only roots without entity/VMF/history/runtime mutation.
- [x] Friendly game names and installed CS:S/Momentum icons; local icon decoding tested.
- [x] Preview-only material fallbacks and bounded first-image VTF decoding; pending/error
  checkers and tooltips. Real audit17,696:17,010loaded/686unavailable, 4,774 recovered.
  Missing/malformed/runtime-only images and full Source shader parity remain limits.
- [x] Explicit warned Hammer++/Tools++ BSP20 compatibility for Momentum. Real owned
  VMF compiles through all three provided tools; header20 verified. Not BSP25/engine proof.
- [x] Ten targets / zero MSVC diagnostics; eight suites753cases/1,770,604assertions;
  18 inspector, four retained model, 11 native Windows, alpha/checker GPU and 53 SDK
  pipelines pass. Parent source inspection; no new independent review claimed.
- [x] Exact installed-normal strict checker and owned GUI pass: system-only PATH,
  exit0, unchanged owned input/payload/shortcut, no forced stop. Load6.69s is smoke
  evidence, not a performance benchmark. Metadata-only closure preserves tested code,
  eight tests, two products and strict objects; one normal folder/no binary copies.
- [ ] Full CompilePal, automatic packing, persistent project mounts, universal material
  rendering/gameplay/operator acceptance and the whole roadmap remain open.

25 existing implementation/test/resource paths plus five docs; no new paths. All
2,623 other paths byte-exact against the 2,653-file A580 baseline; cumulative dirty
patch229. No original map/game config rewrite, commit/push or binary backup copies.

## Historical A5.80 mapping usability and crash recovery

- [x] Collapse optional Source camera/cordon/visibility sections; hide Quake-only
  Mods/soft bounds; bookmark Go to view is nonmutating.
- [x] Explicitly confirmed per-document content remount; survives unrelated preferences,
  preserves profile/native bytes/history. Other libraries stay preview-only until then.
- [x] Visible runtime selection; correct reopened compiler caches; CSS/no-stock adoption
  and explicit Tools++ family/draft ownership. No CSS20-to-Momentum25 promise.
- [x] Replace bundled starter only: 10× interior dimensions, grass/sky, high edge platform,
  three game spawns; strict scene projects all seven brushes/42 faces.
- [x] Refused split/stamp lifetime/rollback fixes and zero-delta snapping guard. Test-first
  old-code failure retained; final two-brush 12-combination matrix 114 assertions passes.
- [x] Best-effort local abort/terminate crash reports, native VMF recovery and explicit
  sharing controls; final owned SIGABRT report/recovery passes. Original incident cause
  remains unproven, not a universal Windows fast-fail guarantee.
- [x] Ten targets / zero MSVC diagnostics; eight suites 750 / 1,770,459; 18 inspector,
  four model, 11 native Windows, 48 stock plus four starter/provided-Tools++ pipelines.
  Initial source-review blocks corrected; independent correction review ACCEPT source only.
- [x] Guarded single-normal installation; exact installed checker and owned GUI pass,
  system-only PATH, exit0, unchanged input/payload and shortcut; metadata-only closure.
  Load9.08s is smoke evidence, not a performance benchmark.
- [ ] Full CompilePal, automatic BSP packing, persistent project mounts, general error
  banners, broader terrain/native edits and operator/Hammer/engine acceptance remain open.

17 existing implementation/test/resource paths plus five docs, no new paths. Cumulative
uncommitted dirty patch is 223 files; all 2,631 other baseline paths remain byte-exact.
No commit/push, user-original rewrite or binary backup/version/staging/release copies.

## Historical A5.79 plane formatting setup

- [x] Use one local plane-format stream instead of nine, retaining classic locale,
  max double precision and finite refusal; no new native permission/cache/setting.
- [x] Test-first full-VMF byte oracle, locale/fractional/scientific values, exact
  reparsing/restoration; 1 case / 296 assertions, all old source/tests preserved.
- [x] Retain adverse first timing batch and all 15 old/new/reversal runs. Combined
  medians about 7–10% lower, but no dependable FPS/global-latency performance claim.
- [x] Two source reviews ACCEPT; ten targets / zero MSVC diagnostics; eight suites
  746 / 1,770,216; 18 inspector, four model, 11 native Windows and 48 SDK controls.
- [x] Guarded single-normal installed strict checker / owned GUI pass with system-only
  PATH, exit 0 / 7.67s load (smoke, not latency); exact nine-file metadata closure,
  frozen code/test/products/strict objects and unchanged shortcut. No packaging failure.
- [ ] Broader native edit/transform/emission and real editor latency, terrain,
  custom assets, Hammer/engine and the complete roadmap remain open.

Two existing code/test paths plus five docs, no new files; cumulative dirty patch
remains 214 files. All 2,646 other paths exact against the 2,653-file A578 baseline.

## Historical A5.78 shared native attachment scan

- [x] Reuse immutable whole-solid attachment classification within one brush-validation
  call only; no retained/live-permission cache, new setting or authoring capability.
- [x] Preserve different clipping exemptions, all fresh native authority/reference
  checks and every old test; complete raw-byte inverse audits pass.
- [x] Test-first regression 2 cases / 384 assertions; public native validation medians
  about 1% / 18% / 45% lower for synthetic 6 / 26 / 98-face cases. No broad FPS claim.
- [x] Two source reviews ACCEPT; 10 targets / zero MSVC diagnostics, eight suites
  745 / 1,769,920, 18 inspector, three model, 11 native Windows, 48 SDK controls pass.
- [x] Guarded single-normal installed strict checker / owned GUI pass with system-only
  PATH, exit 0 / 7.36s load (smoke, not latency); exact nine-file metadata closure,
  frozen code/test/products/strict objects, unchanged shortcut and no extra releases.
  Packaging-helper recovery was receipt-only, before actual installed controls.
- [ ] Broader edit/transform/emission, real editor latency, custom assets, general
  terrain, Hammer/engine and whole roadmap remain open.

Two existing code/test paths plus five docs, no new files. Cumulative dirty patch
remains 214 files; 2,646 other paths byte-exact against the 2,653-file A577 baseline.

## Historical A5.77 native candidate construction

- [x] Remove redundant old-brush copy/bounds/discard in hypothetical native validation;
  one owned candidate copy, exact legacy metadata/candidate selection/count semantics.
- [x] General ctor/clone and native guard/emission bytes preserved; no registry/ID/
  edit-save/profile/authority expansion or new UI setting. New helper is not permission.
- [x] Differential metadata/material/nativebounds/selection/realobserver tests and
  same-profiler-file native controls; old fatalFAIL retained, unreachable fallback only
  cleaned. Paired component43..52%lower; no reliable total-native-validation gain claim.
- [x] Two final source reviews ACCEPT; full10targets/zeroMSVCdiag,8suites743/1769536,
  18inspector/2focusedmodel/11nativeWindows/48SDK; strictobjects/old3policies exactA576.
- [x] Guarded single-normal exact strictchecker/ownedGUI SystemPATHonly pass0/7.36s
  load(not latency benchmark), ownedinput/payload unchanged/no forcedstop;4docs+README/
  patch/receipt-only closure freezes1975code/eighttests/twoproducts/strictobjects.
  Plainshortcut unchanged/no newworktrees/backups/staging/version/releasecopies.
- [ ] Broader edit/transform/emit costs, editor latency/customasset/Hammer/engine/
  general terrain/whole plan remain open; no FPS/drag/save/allphase gain claim.

Five code/test paths+five docs; no new paths/no old assertions removed. Cumulative
214-fileuncommittedpatch, all2643other2653baseline paths exact. Prior features retained.

## Historical A5.76 catalogue folder work

- [x] Skip already-complete material/prop ancestor chains, preserving full entries,
  counts/folders/order/128-work GUI budget/atomic publication and joined cancellation.
- [x] Move unused local material pointer vector into existing owned filtering;
  no new settings/cache/API/authority or SinglePass/layout/filter semantics change.
- [x] Independent full-parent parity tests; test-first exactA575 production vs candidate
  with identical test source bytes. Six large controls each2/295264 pass; narrow median
  hidden-GUI folders112.755->27.6597ms, wholeprop preparation79.515->38.9551ms.
- [x] Two frozen-source reviews ACCEPT; full10targets/zeroMSVCdiag,8suites740/1767182,
  18inspector/11nativeWindows controls/48SDK; strictobjects/old3policies exactA575.
- [x] Guarded single-normal strictchecker0/SystemPATHonly and ownedGUIacted/load7.468s/
  exit0/no force; ownedinput/payload/shortcut exact. Metadata-only closure keeps tested
  code/eighttests/twoproducts/strictobjects frozen; no new worktrees/backup/releasecopy.
- [ ] Broad catalogue publication/sort/layout/resource upload, native transforms and
  whole-editor responsiveness remain open. No painted latency/FPS/allphase claim.

Five code/test paths+five docs; no new paths/no old test bodies removed. Prior native
Ground/edit-save/isolation/stale-action boundaries unchanged; whole plan not complete.

## Historical A5.75 known-loaded convex Ground

- [x] Explicit known-original LOADED horizontal convex native quad profile, including
  already-yawed reopened saves and genuine nonrectangular native quads, powers2/3/4.
- [x] Separate original native provenance conjunction after old solver success paths;
  strict actual-mesh/whole exact footprint/defaultOFF/current3D/absolute undo unchanged.
- [x] Two fresh frozen-source geometry/oracle and native/browser reviews ACCEPT;
  only3existing code/test paths, no new paths/all2650others exact before5docs.
- [x] Full10targets/zeroMSVCdiag,8suites738/1764529+18inspector,10nativeQtGLcontrols,
  48stockSDK geometry pipelines. Both strict objects and old3compile policies exactA574.
- [x] Guarded single-normal installed strictchecker0/SystemPATHonly and ownednormal
  GUIacted/load9.047s/exit0/no force; ownedinputs/payload/shortcut unchanged. Metadata
  docs/patch/receipts closure preserves tested code/products/objects: VALIDATION.md.
- [ ] General generated/private geometry, further loaded relative rotations beyond old
  admitted profiles, scale/tilt/lateral/topology/masks/holes/power5/6 Ground, performance,
  custom-asset/Hammer/engine fidelity and whole plan remain OPEN.

This Ground-only loaded-original policy proves current native provenance/shape, not
historical rectangle/unit scale or new editing/save permission. Uncertain cases refuse.
No GPU/physics/portableformalFP/OSphysicalinput/FPS/whole-editor latency claim.

## Historical A5.74 certified exact Ground arithmetic

- [x] Private integer exact product/quotient certification; no new setting, API,
  geometry/native authorizer or FP-policy change. Genuine uncertainty still refuses.
- [x] Original native power3 boundary + dyadic contacts and thin valid signs proven;
  same footprint, actual mesh/whole-footprint/absolute placement/copied-proof safety.
- [x] Fresh math implementation review + explicit fourth TEST-path followup accept.
  Four code/test paths only; headers/kernel/Scene/Map/browser/View/CMake unchanged.
- [x] Full10targets/zeroMSVCdiag,8suites735cases1600147assertions+18inspector,
  9nativeQtGLcontrols/48stockSDKgeometrypipelines; frozen code/eighttests/products.
- [x] Installed strictchecker0/SystemPATHonly and ownednormalGUIacted/load7.531s/
  exit0/no force, inputs/payload/shortcut exact; metadata-only closure preserves
  tested code/binaries/objects. Details VALIDATION.md.
- [ ] Already-rotated loaded references/broader shape profile and whole plan remain
  OPEN. Future convexloaded-native design is reviewed, NOT implemented in A574.

No native edit/save/GPU/physics/portableformalFP/OSinput/FPS/whole-editor latency claim.

## Historical A5.73 bounded native world-Z Ground

- [x] Two const live/native loaded-original and registered private world-Z Ground
  observations; immutable originally-axis reference/full-hull/row/typed-frame proof.
- [x] Old behavior first, bounded actual-native strict-kernel caller, unchanged
  defaultOFF/current3D/ready-bounds/absolute atomic placement/full-copied proof.
- [x] Two fresh source follow-ups accept repaired seven-path epoch. No native
  authoring/save/registry/ID/budget/history/production browser/view/FS/math changes.
- [x] Actual newModel5/1025426, native orientedBrowser1/323412, oldInspector1/3614;
  full10targets/zeroMSVCdiag,8suites735/1526247+18inspector/9native/48SDK pass.
- [x] Exact normal install/checker/ownedGUI passed; GUI acted/load8.359s/exit0/no
  force, strict checker0/SystemPATHonly, inputs/payload/shortcut unchanged. Metadata
  closure keeps tested binaries/code frozen; exact details VALIDATION.md.
- [ ] Broader loaded-already-oriented references/general domains, inexact-footprint
  cases/tilt/scale/lateral/folds/holes/power5/6, physics/performance/whole plan open.

Only supported cases are automatic. Unsupported/inexact geometry refuses instead of
snapping or silently using legacy placement. No universal FP/physics/FPS/latency claim.

## Historical A5.72 private kernel, NOT installed

- [x] Private actual-native grid coverage/exact-targetB/certified clipping/height and
  contact-excess kernel; all old C++/headers/native guards remain byte-identical.
- [x] Initial failing power3 required-positive repaired as retained uncertainty
  refusal plus independently proved nearby positive. P2 fixtures/RAII repaired,
  two fresh independent source follow-ups accept the exact frozen epoch.
- [x] Actual6kernelcases1460assertions/foundation444; full10targets/zero diagnostics,
  8suites729/500699+18inspector/8native/48SDK. Recorded3oldtarget compile policies,
  oldMath.obj exact/newGeometry COFF inspected/forced unaudited8checks pass.
- [ ] Ground rotation STILL unsupported. No native Scene authority/caller/browser
  integration yet. Normal installation remains A5.71, unchanged. Native original/
  private observations and actual current-view placement workflow are next.

No authoring/save permission or physics/portable FP/FPS/nonblocking/whole-plan claim.
1975code/eight tests/two products/new object frozen; exact evidence VALIDATION.md.

## Historical A5.71 status (foundation retained)

- [x] A5.71 private strict binary64 foundation only: isolated non-LTO/PCH/unity math
  object, exact recorded platform/read-only FP-environment gates, range refusal,
  checked TwoSum/exact-sum, outward intervals and bit-neighbor helpers. No app caller.
- [x] Two independent source reviews; actual primitive444assertions, independent
  30Fraction+11TwoSum literal audit, effective command/native lowering/old-target
  policy evidence. Forced unaudited branch on currentMSVC10checks/scratch removed.
- [ ] Ground rotation STILL unsupported. New geometry coverage/clipping/height kernel,
  native observations and caller/current-view workflow remain open. Selected exact
  footprintB/2^-20-unit excess are design contracts, not an enabled feature.

A5.71:10top-level targets+mathobject/zero final MSVC diagnostics;8suites723/499239+
18inspector/8native controls/48stock SDK pipelines pass. Code1972/eight tests/two
products+mathobject frozen;2647->2650 inventory,2existing CMake+3new private code files,
all old C++/headers byte-exact. Recorded WindowsMSVCx64 only, no universal/portable FP
certification, production integration, new Source authoring/save/physics/latency or
whole-plan claim. Exact installed/pending status and evidence: VALIDATION.md.

## Historical A5.70 status (material behavior retained)

- [x] A5.70 material search terms split once per actual filter pass, exact legacy ANY
  vs Source ALL/escaped delimiter/folder/no-op/action semantics, no cache/state.
- [x] Native realGL515-material independent complete ordered layout/filter/action
  parity; native32768 complete prop catalogue first/middle/last reveal/filter/resize/
  cancel/hide/index/stale actions/document purity. All prior Ground features retained.
- [x] Unsafe prop Batched128 candidate rejected after repeatable native reveal failure;
  complete production prop browser restored byte-identical A5.69, no retries shipped.
  Fresh independent final source review accepts exact three-file retained candidate.
- [ ] Broad catalogue/filter/layout/resource publication responsiveness remains OPEN;
  no all-phase nonblocking/FPS benefit inferred from small query-work optimization.

A5.70 gates:10targets/zero final MSVC diagnostics;8suites722/498795 +18inspector;
8native controls (catalogue1/64, material1/6857, UI136/15019 plus all prior controls);
48stock CSS20/Momentum25 geometry pipelines. Inputs exact/scratch removed, all1969
code/eight tests/two products frozen. Exact installed/pending/failure provenance:
VALIDATION.md. No new source paths/worktrees or commit/push. Broader plan remains open.

## Historical A5.69 status (Ground features retained)

- [x] A5.69 actual Draw mesh-free flat Ground before Create/reopen on exact captured
  hull; actual known closer Draw support vs generic/unretained obstruction retained.
- [x] A5.69 loaded original native single-displacement Ground after pure translation,
  materialUV/nativepaint, powers2..4/both UV locks/plain+native-cache layouts. Exact
  typed frame/scale/whole hull/native row lineage, original metadata and full copied
  support freshness; fixed-ray/same-placement and exact Undo/Redo controls.
- [x] Two independent source follow-ups accept all three repaired test-oracle defects
  and added public successful-but-unretained Draw cap refusal. Production unchanged
  during repair; all prior Scene/displacement/solver/metadata/flat/place bodies exact.
- [ ] General oriented domains/rotations/scale/topology/generic flat/copy/CSG/clip/
  vertex/foreign/slopes/lateral/folds/holes/masks/power5/6/physics/normal alignment,
  large-map latency/ASan/operator/gameplay and whole-plan acceptance remain open.

A5.69:10targets/zero final MSVC diagnostics,8suites720/498714 +18inspector;
nativeWindowsUI134/14938/Create1/3878/Ground1/15980 and prior controls;48stock
CSS20/Momentum25 geometry pipelines pass, inputs exact/scratch removed. See
VALIDATION.md for exact installed/pending/failure provenance. Supersedes historical
A5.68 loaded-move and fresh actual Draw-flat restrictions below only for these
bounded proofs. Existing Create/save restrictions and external preview-only remain.

## Historical A5.68 status (bounded subsets superseded above)

- [x] A5.68 translated registered-created Ground on original/Create or actual
  Draw/Create, powers2/3/4/bothUVlocks, materialUV/nativepaint/publicmove before
  reopen. Exact identity-linear relativeframe+complete native/private-origin proof;
  original metadata/cache/opaque guards and whole solver/clipper remain unchanged.
  Full mesh freshness including fixed-ray/same-distance/same-placement XY move.
- [ ] General rotation/oriented horizontal lattices and moved loaded/nonCreated,
  arbitrary topology/genericflat/copy/CSG/clip/scale/foreign/slopes/holes/masks/
  power5/6/physics/normal alignment remain outside new Ground support.

A5.68 gates:10targets/zeroMSVCdiagnostics,8suites714/494829 +18inspector; native
WindowsUI134/14901, Create1/3842, Ground1/7322 and prior yaw/Smooth/context controls;
48stock CSS20/Momentum25 Fast pipelines (geometry, not Ground physics), inputs exact
and scratch removed. Authority review +repaired geometry/test review accept. Exact
installed/failure provenance: VALIDATION.md. Whole roadmap and independent broader
acceptance remain open. A5.68 supersedes the old current-created translation
reopen restriction below, not general rotation/loaded movement restrictions.

- [x] A5.67 actual Draw -> registered Create -> paint -> Ground without reopen,
  exact captured Draw base only. Fresh full native member/sides/identity hull plus
  explicit private-created frame/typed-scale/canonical proof; real native binding,
  no fabricated document entry. Original loaded/private-original/flat path unchanged.
  Full-footprint/nativeZ/full-mesh freshness, default OFF and no fallback retained.
- [ ] Current-rigid/general terrain Ground, arbitrary new flat/generated/copy/CSG/
  clip/vertex topology, slope/fold/offsetXY/unknown masks/holes/power5/6/physics and
  surface-normal alignment remain outside scope. Whole roadmap remains incomplete.

A5.67 gates:10targets/zero final MSVC diagnostics,8suites710/488531 +18inspector;
nativeWindowsUI134/14803, Create1/3746, Ground1/2514, prior yaw/Smooth/context controls.
48stock CSS20/Momentum25 Fast pipelines retain original+drawn geometry/materialUV/
rigid evidence, not Ground physics. Source review and scale-test-oracle follow-up
accept; exact installed status/failure history: VALIDATION.md. A5.67 supersedes the
historical generated-Ground reopen limit below only for real unchanged Draw/Create.

- [x] A5.66 actual Draw -> Create native terrain without reopening: private
  scene-owned Draw intent, bounded detached immutable hull/native-side identity,
  original-entry vs creation-binding separation, complete private fresh-side rows.
  Powers2/3/4/materialUV/paint/rigid post-Create history and surgical append remain.
  Generic Add/copy/CSG/clip/vertex outputs and modified pre-Create bases refuse.
- [x] A5.66 default-OFF Ground over bounded original native rectangular XY
  Z-heightfields: all actual triangles/full rotated enclosing footprint, interior
  peaks/edge crossings, native elevation/offset Z, finite world envelope, explicit
  ownership/opaque admission independent of preservation-only no-op validation,
  complete mesh-value freshness and conservative clipping endpoint handling.
- [ ] Broader terrain Ground: generated/newly Drawn support before reopen,
  arbitrary horizontal parallelograms/sloped bases/lateral offsets/folds/holes,
  noncanonical masks, power5/6 and physics/normal alignment remain outside scope.
  Re-powering, repair, scale/topology authoring and independent acceptance stay open.

A5.66 frozen gates:10 targets/no MSVC diagnostics;8 suites707/480321 +18 inspector
CTest; native Windows UI134/13059 and Create1/2016, Ground1/115, yaw1/91,
Smooth1/1347, isolated-context1/125.48 stock CSS20/Momentum25 Fast pipelines cover
original AND drawn flat/painted/workflow rooms, powers2/3/4/both workflow UV locks,
exact BSP displacement dimensions, immutable inputs and removed scratch. Repaired
independent source reviews accept; final install/failure provenance: VALIDATION.md.
Earlier checked items below retain their historical bounds; A5.66 extends them.

The whole roadmap is **not complete**. This checklist distinguishes implemented
bounded features, remaining engineering and independent acceptance. Passing a
refusal test does not implement a missing authoring operation.

## Implemented / verified within native guards

- [x] A5.65 same-session created-terrain material/Valve UV, translation/proper rigid
  rotation and following paint; original material/UV-only edits also precede Create.
  Native side-set/full-hull/frame and exact stored-plane-motion parity, private
  origin/budgets/opaque guards and separate exact undo/redo/cancel remain intact.
- [x] A5.65 actual post-load Current-map Source material recursive discovery on a
  joined pure-FS worker, no rescan on GUI prepared complete commit. Model-owned
  validity survives error/cancel/reopen/reconstruction; accepted intent, ready
  success, stale actions, nested barriers/coalesced successors and pre-swap reentry
  fail closed. Root reload/resources/Qt still foreground; unsupported shader/
  palette/WAD configs refuse. External preview context does not become map content.
- [x] A5.65 ten clean targets,8 suites698/476794,18 inspector CTest, native Windows
  UI132/10755 and Create1/894 plus retained Ground/yaw/Smooth/context controls pass.
  24 stock CSS20/Momentum25 Fast flat/painted/materialUV+rigid-created pipelines,
  powers2/3/4 and both workflow UV locks, verify exact compiled displacement counts,
  immutable inputs and removed scratch. Exact installed status: VALIDATION.md.

- [x] A5.64 explicit Create on one unchanged original direct-world native quad,
  powers2/3/4, full flat schema, private origin/row namespace and retained-history
  budget. Surgical native append, same-session painting/cancel, exact noncollated
  Create/paint undo/redo. Queued disabled signals and stale/empty transaction cycles
  refuse. A5.65 extends the original material/UV/rigid workflow; new/geometry-modified
  brushes and created scale/copy/CSG still require save/reopen. Unsafe native/
  opaque/reference/group/generated cases remain refused.
- [x] A5.64 default-OFF strict Ground: last active3D viewport-local ray, upward
  flat original brush support, centered rotated FGD/model XY box, exact bottom
  contact without snap and full footprint/world envelope. Fresh view/map/side/
  geometry revalidation, Ground-only absolute origin and original-XY admission.
  No fallback on missed/unsupported/2D/slope/wall/ceiling/displacement/overhang.
  Legacy placement, external preview-only and atomic model/appearance/yaw retained.
- [x] A5.64 ten targets/no final MSVC diagnostics,8 suites680/470616,18 inspector
  CTest cases and native Windows UI122/7859 pass. Native Create1/222, Ground1/48,
  yaw1/70, Smooth1/1347 and isolated-context1/125 pass. Twelve stock CSS20/
  Momentum25 flat/painted actual-created power2/3/4 pipelines verify exact compiled
  displacement vertex/triangle counts, unchanged inputs and removed scratch.
  Repaired independent source reviews accept. Installed status: VALIDATION.md.
- [x] A5.64 exact installed strict scene/edit probe passes the owned created room,
  system-only PATH. One Popen-owned normal document opens7.843s/closes exit0, no
  forced stop. Input/payload/shortcut unchanged, final process census0. Both exact
  source-only feature worktrees and registrations removed, unrelated worktrees/
  owner data untouched. No alternate binary package or backup created.

- [x] A5.63 opt-in Smooth strength0..1, default0.25, simultaneous original-neighbor
  projection along native directions with fixed boundaries. Only complete existing
  distance rows change; no repair, sharpening or Shift reversal. Captured settings,
  fresh native admission, flat no-op history, one undo/cancel remain intact.
- [x] A5.63 explicit new-prop Placement yaw, matching preview/rendered and FGD/model
  bounds with exact cardinal rotations. Independent camera orbit; atomic angles,
  model and appearance placement, callback/stale intent revalidation. Existing
  props are not rotated by appearance Apply or model Replace. No physics alignment.
- [x] A5.63 ten targets,8 suites667/459189,18 inspector CTest cases and native
  Windows UI117/7490 pass. Native Smooth GL1/1347, yaw GL1/70 and isolated game
  context GL1/117 pass. Four Smooth-painted power2/4 SourceBuild rooms compile to
  CSS20/Momentum25;2 power6 controls refuse before children. Unchanged inputs and
  removed scratch, no runtime copy/engine launch. Final independent source reviews
  accept. Installed checker/startup and exact package status: VALIDATION.md.
- [x] A5.63 exact installed strict scene/edit probe passes the public Smooth room
  on system-only PATH. One Popen-owned normal document opens7.156s/closes exit0,
  no forced stop. Inputs/payload/plain shortcut unchanged, final process census0.
  Both source-only feature worktrees and Git registrations removed after full
  expected-hash admission; unrelated worktrees and owner data remain untouched.

- [x] A5.62 map-game-default material/model browsing, explicit per-pack enabled
  state, active Preview game, folder/name filters and add-gameinfo-directory.
  Other games have separate dependency closures and correct same-path previews;
  they are PREVIEW ONLY, never map mounts/VMF/history/current-material/FGD/compiler
  changes. Unknown/unsupported assets fail honestly; no TF2 branch certification.
- [x] A5.62 selected-document compiler tools and scoped persistence, recommended
  complete stock trio, optional complete CSS Tools++ trio, no automatic Momentum
  classic Tools++ or TF2 guess. Clickable stock Fast visibility, Fast lighting and
  Final lighting; initially collapsed Advanced paths/args/runtime/output contract.
  Custom tokens and family drafts survive normal switching; -cpu stays Tools++.
  New saved scope metadata closes global fallback bleed from Advanced overrides.
- [x] A5.62 no-op material filters retain staged selection/intent; real changes
  revoke it. Same-document remount retains appearance/part values, not authority.
  Enabled native prop actions cannot be replayed through external/queued signals.
  Joined FS/logger/resource ownership and current catalogue/epoch/map gates remain.
- [x] A5.62 ten targets, eight suites661/453216,18 inspector CTest cases, native
  Windows UI117/7463 and isolated texture/model GL1/110 pass. Six owned normal/fast/
  final SourceBuild rooms pass CSS BSP20/Momentum BSP25 with expected exact argv,
  unchanged input and removed scratch; no engine launch/runtime copy. Final
  independent source reviews accept. Exact installed status: VALIDATION.md.

- [x] Native Source1 VMF load/preservation and Save As, opaque native identity,
  reference/ownership checks and exact native history. No Quake conversion,
  invented hulls or silent repair of unsupported native payloads.
- [x] Source game/content/FGD setup, bounded VMT/VTF/static-model decoding,
  material/prop browsers, demand-loaded previews and admitted native editing/CSG.
- [x] Fresh/coalesced visgroup inspection, immediate stale-action disable,
  reload/hidden/transaction/lifetime controls and list-only filtering. Immutable
  decoded key views/range comparisons/per-call side reuse never cache edit authority.
- [x] Explicit prop skin/packed-body read/stage/apply and atomic appearance
  placement. Model-only replacement still preserves all other keys.
- [x] A5.59 named bodypart/choice controls, one choice list at a time, synchronized
  with the advanced packed integer. Other digits/residual value are preserved;
  aliases/carries/overflow refuse, fixed parts stay fixed. All supported parts are
  reachable, no Cartesian variants. Bounded printable MDL names are display data,
  invalid names fall back to ordinals. Ready-to-ready same-path names refresh
  without changing the selected part. Public257-part tests retain exact history.
- [x] Opt-in3D brush on one selected native displacement face, now **Distance or
  Alpha**. Ctrl+Alt+left click/drag; Shift at stroke start subtracts, Escape cancels,
  one undo per stroke. Mode/radius/strength are captured; same-pixel repicks do not
  paint again. Spherical linear falloff, event spacing; fast motion may leave gaps.
- [x] Alpha paint uses complete pre-existing native rows, clamps0..255, stages a
  copy and rebuilds once per changed dab. Missing/partial/session-initialized rows
  refuse, not repair. Distances/normals/offsets/base/power/topology/neighbors stay
  unchanged. Existing explicit numeric initialization is a separate operation.
- [x] A5.59 native swap history retains the first-success outer **long-running**
  scope identity: rapid strokes cannot merge, same-stroke dabs still coalesce,
  redo retains identity and failed first execution cannot bind an abandoned scope.
  Native one-shot keyboard collation and legacy collation remain unchanged.
- [x] A5.59 material-folder preparation yields after128 operations per GUI turn,
  stages private rows, publishes only a complete tree, and supports cancel/refresh.
  Pending/cancelled catalogues disable actions and invalidate prior presses; hide,
  reload/destruction/filter/remount and same-size replacement are guarded. A
  monotonic material catalogue revision protects retained indices and dispatch.
  This is loaded-folder preparation, NOT background filesystem discovery.
- [x] A5.61 explicit viewport Offset XYZ mode paints complete original native
  offset rows with a captured world-axis vector, spherical linear falloff and
  initial Shift reversal. Missing/partial/session-init rows refuse; other native
  tables/base/power/topology/neighbors remain unchanged. One stroke undo/cancel,
  freshness/history, world bounds and native save admission stay intact. Numeric
  initialization remains separate; no sewing or physical-input/engine claim.
- [x] A5.61 prop folders publish worker-prepared values through one reused demand
  model reset rather than per-folder Qt items/conversion.100k-folder controls prove
  model structure, not bounded GUI filtering/layout/reset/cleanup. Successful
  entity ownership sets reuse only within one observation, never persist live
  admission. Public VPK/WAD queries now test interruption inside cached traversal.
- [x] A5.61 ten Release targets pass after lowering build concurrency following
  compiler-heap exhaustion.8 suites656/452688,18 inspector CTest cases and20 selected
  native Windows case executions/3078 assertions pass. Four offset-painted sealed
  room SourceBuild pipelines pass CSS BSP20/Momentum BSP25 at powers2/4;2 power6
  controls refuse before compiler children. Originals unchanged, scratch removed.
- [x] A5.61 exact installed checker passes both originals and both retained CSG
  copies on system-only PATH. One Popen-owned normal document opens7.453s/closes
  exit0 without forced stop. Inputs/payload/plain shortcut unchanged, final normal
  process census0. Both A5.61 source-only temporary worktrees and handoff scratch
  removed after durable integration; unrelated worktrees untouched.
- [x] Retained A5.60 mounted prop discovery/path-folder preparation uses one joined worker,
  coalesced refresh and complete-only epoch/map-generation publication. Cancel,
  hide/reopen, filesystem/mod/WAD/root reload, document replacement/destruction and
  late success cannot publish partial/stale rows or admit old presses. Synchronous
  mutation/lifetime barriers join before mounts/logger release; no Map/widgets are
  captured by the worker. Legacy find fallback and stored-case/shadow behavior stay
  intact; explicit-token lookups propagate errors/cancellation. This is not all
  filesystem consumers, bounded OS/lock/sort latency or nonblocking Qt publication.
- [x] A5.60 optional placement box uses fresh selected-body frame-zero mesh bounds;
  unchecked default still uses the explicit FGD class box. Unsupported, nonfinite,
  point/line/out-of-envelope bounds refuse without fallback. Callback reentry is
  revalidated against the current map. This is not collision/physics or automatic
  ground/surface alignment. Same-map remounts preserve staged appearance/part,
  including a pending part across multiple remounts before CPU data is ready.
- [x] Compiler admission remains quoted scalar keys/values and unique integer
  displacement power2..4, independent of Generic/BSP target/custom tools. Power6
  refuses before a child; editor powers5/6 are experimental, not SDK acceptance.
- [x] A5.60 ten Release targets,8 full suites **649 cases /441826 assertions**,
  18 inspector CTest cases and selected native Windows executions9/581. Tests cover
  actual deferred-error logging, stale/cancelled result discard and lifetime gates.
  Placement controls run all sibling sections by default (no early-return discovery
  shortcut). Source review is not independent runtime/operator acceptance.
- [x] A5.60 exact installed strict checker passes both original maps and both
  retained CSG copies with system-only PATH. One Popen-owned normal document opens
  in7.984s/closes exit0 without forced stop. Inputs/payload/plain shortcut remain
  unchanged; final normal process census0. Both A5.60 source-only temporary
  worktrees are removed after durable source integration and evidence handoff.
- [x] Retained A5.59 native Windows authoring/freshness executions10/2625, including
  distance and alpha strokes powers2/4/6,65 swaps per stroke, exact undo/cancel and
  non-background pixels. This is not a full native-suite/operator pass.
- [x] Retained A5.59 eight actual normal SourceBuild pipelines pass owned distance/alpha-painted
  power2/4 sealed controls: CSS BSP20 and Momentum BSP25. Four power6 controls
  refuse without a child. Inputs unchanged, scratch/BSPs removed, no game launch.
- [x] Retained A5.59 exact installed strict checker passes both originals and both retained CSG
  copies with system-only PATH. One owned normal document opens7.093s/closes exit0,
  no forced stop. Payload/inputs/plain shortcut unchanged; final process census0.
  Both source-only temporary worktrees are removed after durable integration.

## Remaining implementation / performance

- [ ] Further snapshot/transform/refresh reductions. Latest extended visible edits
  ~66–69ms and drags~29ms still miss60FPS; no whole-session responsiveness gate.
- [ ] Huge catalogue responsiveness still needs bounds on OS/lock/sort waits,
  final GUI folder/row insertion, filtering and retained-data cleanup. Prop discovery
  now runs on a joined cancellable worker, but a Flat find can still index a cold
  recursive shard. A5.65 moves native mounted material recursive discovery off-GUI;
  synchronous root reload, resources/thumbnail layout and loaded-tree replacement
  remain separate foreground work. Exact direct-lazy lock-wait/absolute-OS cancellation schedules
  lack controlled runtime tests. VPK/WAD cached-walk public cancellation now has
  deterministic runtime coverage; this is not interruption inside blocking I/O.
- [ ] Broader displacement creation (generated/geometry-modified brushes without
  reopening), power changes, created nonrigid scale/copy/CSG, general deformation/
  topology and fuller terrain workflow. Material/Valve UV/rigid motion on registered
  created data are now implemented. Bounded original-quad Create
  powers2/3/4 is implemented. Alpha and Offset XYZ viewport painting now require
  complete original native rows; local pinned-boundary Smooth now changes only
  bound distance rows. No arbitrary missing-row repair, cross-face neighbor paint/
  smoothing, guaranteed gap-free strokes or full shader parity.
- [ ] Broader ground/terrain/arbitrary-surface alignment, class/physics and
  branch-specific defaults. Strict flat original-brush bounds support is implemented. Named controls are implemented; animation/physics
  simulation and arbitrary Source-model/material compatibility are not inferred.
- [ ] Remaining instance/branch/shader/asset cases need explicit native proofs
  and/or diagnostics, not a blanket arbitrary-Source-feature certificate.

## Independent acceptance still required

- [ ] Actual mouse/keyboard and longer normal authoring sessions on corpus COPIES.
- [ ] Independent Hammer reopen/comparison: IDs, outputs, UVs, terrain seams,
  blend weights, bodyparts and branch-specific native data.
- [ ] Real installed/custom model families and WorldVertexTransition assets:
  texture/body appearance, class/physics semantics and shader fidelity. Synthetic
  fallback pixels only prove nonblank rendering, not correct blend textures.
- [ ] In-game acceptance of new edits and whole-map gameplay. Synthetic compiler
  rooms and earlier bounded engine spot-checks do not close this gate.

## Delivery / safety

One closed normal install updated in place, unchanged plain shortcut; installed
checker/startup receipts are separate. No original is a test write target, no
rollback/version/binary-backup trees or release archives, no commits or pushes.
Parallel feature work used isolated source-only git worktrees and read-only review;
parent alone owns integration, shared builds and delivery. See VALIDATION.md and
SourceBroom-build-checks/terrain-surface-placement for current successes AND failed iterations;
older wave evidence remains retained.

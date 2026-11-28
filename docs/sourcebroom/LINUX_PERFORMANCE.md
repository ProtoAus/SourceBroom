# Native Linux performance and integration plan

## Follow-up — visgroup inspection and VMF number parsing (2026-11-20)

Same host, map and Momentum mount as the next section. **Correction:** that section
said the native visgroup inspector cost ~140 ms per edit while the Map page was
visible. Measuring edits directly shows that was wrong: the ~140 ms profile share was
the one-time member inspection during window construction. A nudge plus its undo costs
the same on the Map and Face pages (p50 ~23–25 ms each), because the Visibility groups
panel starts collapsed and the editor already deferred refreshes while hidden. That
per-edit time is the save guard serializing the change on commit, not visgroups.

| Same VMF | Before | After |
| --- | --- | --- |
| Window construction (wall, Momentum) | 0.65 s (0.58–0.67 s earlier) | 0.28–0.40 s (5 runs) |
| `VmfScene::read` of the map | 168–178 ms | 139–146 ms |
| First member inspection (`visgroupView`) | 246–253 ms, at window build | 190–198 ms, when the panel is first opened |
| Later inspections while the panel is open | ~23 ms | ~23 ms (unchanged) |
| Edit + undo, panel collapsed | p50 ~23–25 ms | p50 ~23–25 ms (unchanged) |

With the panel open, an edit plus undo takes p50 ~48–51 ms; opening the panel takes
~206–209 ms once. Map load in the UI measured 1.27–1.41 s, within the earlier noise.
All times are unprofiled wall clock with warm caches under the offscreen platform.

- `NativeVisgroupEditor` now defers its member inspection whenever it is not visible,
  including before its window is first shown, and inspects on its show event. It
  already did this for a hidden inspector tab; an explicitly hidden or standalone
  editor still refreshes synchronously. A UI regression fails with the old condition.
- `numbers()` in `VmfScene.cpp` tries an exact fast path first: it accepts only plain
  decimal tokens (`-?digits[.digits][e[+-]digits]`) followed by white space, a pattern
  character or the end, where `std::from_chars` and classic-locale stream extraction
  both round correctly and stop at the same character. Everything else, including
  `+` signs, out-of-range values, `1e-400` (the stream reads 0) and every refusal,
  uses the original stream code. A scratch fuzzer compared the two on 3 million
  generated inputs with no mismatch, all 75,693 numeric fields of the measured map take
  the fast path, and a regression covers accepted spellings and refusal reasons. The
  member inspection of all 2,932 members is byte-identical before and after.

Not changed: the remaining ~23 ms per inspection is the save guard's deliberate
per-observation checks (exact unchanged-brush comparison, live side state, opaque
attachments); its comments forbid carrying those results across observations.
Reproduce the model-level numbers with the opt-in `Native visgroup view profiling
opt-in` test (`SOURCEBROOM_PROFILE_VMF`, optional `SOURCEBROOM_PROFILE_DUMP` and
`SOURCEBROOM_PROFILE_ITERATIONS`) in `TbMdlLibTest`; the UI profile now also prints
`map_page_edits`, `face_page_edits`, `visgroups_open_ms` and `open_panel_edits`.

## Follow-up — installed-content profile, browser crash and log isolation (2026-11-20)

First measurements with **installed games** rather than synthetic fixtures: a 7.8 MB
real VMF (supplied through environment variables, never committed) mounted against
Momentum (**55,422** materials) and CS:S (**9,043**). Same host as below, Release/GCC 16,
warm caches, offscreen QPA rendering through the NVIDIA driver with `grabFramebuffer()`.
These are CPU/stage timings, not Wayland compositor or input-to-photon latency.

**Crash fixed (owner report, 2026-11-19 20:55).** The retained core dump matched the
build ID of a staged-install copy of that binary, so it could be symbolized:
`MaterialBrowserView::renderMaterials` → `gl::Material::activate` on an already freed
`Material` (its memory held unrelated model-file text). Layout cells borrowed Material
pointers from a catalogue that had been replaced before the view was invalidated. The
exact triggering sequence was not identified, so the fix covers every replacement path:
`MaterialManager` catalogue revisions are now process-unique (a replacement manager at
the same address no longer repeats a revision), and `CellView::validate()` rebuilds when
`doLayoutIsCurrent()` reports that the recorded revision changed. A regression fails
before (layout not rebuilt; cells point at freed Materials) and passes after.

**Log fixed.** Every UI test run truncated `~/.SourceBroom/SourceBroom.log` while an
editor could still be writing it; the owner's crash report therefore carried test
output and 2,264 NUL bytes instead of the session. The log now starts fresh and then
appends (`O_APPEND`), and the UI test runner redirects the user-data directory (log,
games, crash reports) through `SystemPaths::setUserDataDirectoryOverride`. A
regression reproduces 29 NUL bytes before the change and none after.

| Momentum, same VMF | Before | After | Change |
| --- | --- | --- | --- |
| Map load (unprofiled wall) | 2.40 s | 1.38–1.41 s | about 42% less |
| "Indexing game content" stage (wall) | ~600 ms | 440–470 ms | VPK plain-name fast path |
| Catalogue build, 1000 Hz CPU profile | 1,688 samples | 643 samples | lazy absolute paths, hashed grouping |
| Browser layout share of window build | ~10% of samples | ~4% | ASCII-folded sort, hidden resizes skip |
| Window construction (wall) | 0.64 s | 0.58–0.67 s | no clear wall change; GL/widget setup remains |

CS:S loads in ~0.38 s and builds its window in ~0.53–0.57 s (was ~0.63 s). Steady 3D
frames are ~2.7–3.2 ms and the browser repaints in ~0.5–0.7 ms in both games. Editor
startup to an idle welcome window uses ~30 ms CPU. Stage CPU time matches wall time,
so loading is CPU-bound on one thread, not waiting on I/O.

Changes, all preserving existing order/semantics (covered by new or existing tests):

- `Material::absolutePath()` resolves on request (only OBJ export uses it) instead of
  searching every mount for all 55k materials at each load and reload.
- Material collections group by exact name in a hash map, then natural-sort only the
  distinct names; the order is unchanged, including `Base 1`/`base1` ties.
- `MaterialBrowserView` folds pure-ASCII names once and sorts indices with an
  equivalent comparator, so `std::sort` keeps its exact permutation; names with other
  bytes keep `kdl::ci::string_less_natural` (GCC treats `tolower` as a builtin, so a
  locale probe would be optimised away).
- A hidden `CellView` no longer builds its layout on resize, including the paint that
  `QOpenGLWidget` issues synchronously on resize while hidden.
- `enabledMaterialCollections` skips sorting an already strictly ordered list.
- VPK indexing reuses the validated parent of a tree directory for plain file names;
  names with separators, `.`/`..` and first entries keep the full validation path, in
  the original check order.

Not changed: VFS find/merge across mounts (~0.3 s of the catalogue stage; see the P1
mount-correctness item), the native visgroup inspector refresh (~140 ms here; this
was later shown to be a one-time cost at window construction, not per edit; see the
correction above), and VMF parsing (~0.2 s). Reproduce with the opt-in `Source installed-content frame profiling
opt-in` UI test (`SOURCEBROOM_PROFILE_GAME`, `SOURCEBROOM_PROFILE_VMF`, optional
`SOURCEBROOM_PROFILE_FRAME`); under `QT_QPA_PLATFORM=offscreen` no window appears.

## Follow-up — actual local AppImage and desktop checks (2026-11-19)

An executable local x86-64 build is now available at `../build/SourceBroom.AppImage`
(relative to the checkout). It is **84.65 MiB**, not installed or published. Its bundled
libraries require up to **GLIBC 2.43**: this is a CachyOS validation build, **not a
cross-distribution release**. Build release artifacts on the older supported baseline
before claiming portability. No editor/render/save/admission policy changed.

Actual packaging exposed and fixed two launch/handoff problems: the generated
`AppRun.wrapped` symlink made Qt resolve plugins/resources from the AppDir root;
a custom launcher now executes the real `usr/bin/trenchbroom` with arguments/CWD
preserved. Output paths are now explicitly owned by CPack and declared through
`CPACK_EXTERNAL_BUILT_PACKAGES`. An opt-in `CPACK_SOURCEBROOM_APPIMAGE_ONLY=ON`
avoids an extra release ZIP; default ZIP behavior remains covered by a dummy-fixture
unit test. `StartupWMClass=SourceBroom` matches the observed X11 class. Legacy
executable names, profile/resource paths, VMF/MAP MIME and theme overrides remain.

Verified with authored fixtures and owned windows:

- Staged-install checker **28 checks**; actual AppImage checker **39 per native
  backend**. Both Wayland/XCB pass actual launcher version/help/portable-CLI smoke,
  metadata/resources/plugins and isolated MIME checks from an unrelated CWD.
- Actual mounted runtime **6/6** backend/theme combinations (portal/GTK3/qt6ct);
  Python packaging regressions **6/6**, including Unicode/space paths and both CPack
  output modes. Tool assets have recorded official-release SHA256 provenance.
- Bundled-runtime Qt/GL probe **8/8** backend/app-scale samples at requested
  1/1.25/1.5/2. Actual DPR and framebuffer dimensions are recorded, not inferred:
  Wayland's 1.25 base gives effective 1.25/1.5625/1.875/2.5; XCB gives 1/1.25/1.5/2.
  A review-found maps-path parser issue has a failing-before/passing-after regression;
  the final probe also passes8/8 from an actual space/Unicode AppDir.
- Real portal `FileChooser.OpenFile` and `Request.Close` observed per backend,
  filtered to the probe's own D-Bus sender. Qt 6.12's helper hide does not issue Close;
  the probe explicitly closes its sole owned request. **Not physical Cancel/file
  selection acceptance**, and no widget-dialog substitute counts as portal proof.
- Source thumbnail quality **43 assertions × 8** native app-scale samples, including
  framebuffer save; aspect/mips/filter/aniso/reset and quad reuse pass. Synthetic
  painted edit/drag/undo under bundled Qt passes **100 assertions/backend** with
  unchanged input/exact native undo. These are not manual full-editor sessions.
- Actual packaged-editor startup: XCB visible owned window/identity and normal
  WM_DELETE exit0; Wayland `sourcebroom` app_id plus surface buffer, then controlled
  own-process SIGTERM. **No normal Wayland-close or taskbar-grouping claim.**

The old embedded strip tool rejected host DT_RELR libraries. Local acceptance used
explicit `NO_STRIP=1` (retains symbols), not suppressed dependency failures or a CI
default change. Failed packaging/probe iterations remain retained. The earlier full
873/873 core gate was not redundantly rerun for packaging/tool-only changes.
Reproduction commands and optional probe scope are in [DEVELOPMENT.md](DEVELOPMENT.md).
Physical picker/input, monitor transitions, suspend/resume, dock grouping and broader
operator acceptance remain in [lextest.md](../../lextest.md); no owner corpus was used.

## Follow-up — reject oversized VPK metadata before chunk access (2026-11-19)

The existing **256 MiB combined preload/body per-entry safety check** now runs at
payload-demand entry, before opening a numbered chunk. This is the same existing
limit, not a new catalogue/admission cap. Directory indexing still succeeds and
retains oversized entries; only demanding their payload refuses. Intrinsically
oversized entries now report the budget error even when their chunk is absent.
Admitted-size missing/truncated chunks, byte ranges, preload concatenation, path
validation, precedence, cancellation retirement and deferred loading are unchanged.

An authored synthetic regression fails **2/17 assertions** before the move and
passes **17/17** after. It checks combined size one byte over budget, maximum encoded
length, absent/tiny chunks, exact-budget range checking and ordinary exact bytes.
Product app/checker and affected test binaries rebuild; focused filesystem/Source
checks pass **6/6**, full headless **873/873 in 52.58 s**. A fresh source-only review
finds no issues; no new native-GPU, latency, syscall-count or security-exploit claim.
Fixture compile/selection/expectation corrections and the actual red run remain
retained separately. No original user maps or installed game content was used.

Repeated admitted chunk-open costs still need profiling before any handle cache.
Further cancellation work includes gameinfo wildcard and Steam-library expansion,
which do not yet accept an intra-stage stop token; persistent asset loaders must
not inherit the retired initial-load token. No save policy or default cap changed.

## Follow-up — cached Name order and tagless notifications (2026-11-19)

Two additional default-on CPU optimizations are verified; texture quality, native
VMF authority, save/refusal guards and the unlimited admission default are unchanged.

- **Name-order reuse:** a view retains an order only when the original gather →
  filter → sort pipeline kept every source collection entry. Warm queries filter
  those borrowed pointers live, then require strictly increasing natural,
  case-insensitive names. Equivalent names or disturbed in-place names fall back
  to the original-input subset sort, preserving its unstable tie behavior. Shadowed
  entries are not deduplicated. Cold narrow queries sort only their matches;
  Usage sort and Used-only membership remain live, not cached snapshots.
- Cache lifetime keys cover document map generation, manager identity, catalogue
  revision and the enabled collection sequence. Keys are checked before borrowed
  pointer dereferences; manager switches, disable and clear purge the cache. Flat
  and grouped orders are separate. There is no per-query history or resource
  ownership: at most one flat and one per-collection order are retained. Cell/title
  construction still runs for actual rebuilds; this is not a full layout cache.
- **Measured 20k-material query rebuilds:** three warm samples of 12 real layout
  rebuilds change from median **762.93 ms / 12 Name sorts** to **195.23 ms / 0 Name
  sorts**: **74.4% less CPU-side elapsed time** in this control. Every query's ordered-name checksum
  matches the pre-cache reference; normal controls compare complete pointer sequences
  across filters, groups, ties, mutation, publication and live usage. These are CPU
  layout measurements, not FPS, GPU-residency or arbitrary-catalogue guarantees.
- **Empty-tag fast path:** maps with no registered smart tags skip the face-tag
  update, while redraw and other resource observers still run. An 8,192-brush /
  49,152-face control with 100 used-texture notifications changes **819,200→0 brush
  visits**; median total **222.27 ms→about 0.001 ms** (near timer floor, not a useful
  speed ratio). Registered embedded-default/shared-resource controls still update
  tags both ways. Used-resource indexing/phase invalidation with actual tags remains.

Regression-first controls fail on the old paths. The benchmark's first setup counted
20,008 entries because collection publication appends; explicit clear fixed the
fixture before the measured baseline. Retained failures were not relabelled as passes.

The full headless gate passes **873/873 in 52.58 s**. A later completion-test-only
readiness change passes the affected headless case separately; final native UI is
**152/152 / 18,378 assertions per backend** on Wayland and XCB. That change establishes
focus and waits for the actual visible completion popup, preserving exact completion
and no-launch assertions; the initial XCB failure and passing focused old execution
are retained, not called deterministic red. Production completion behavior is untouched.
Native actual-GL filter parity passes **6,851 assertions/backend** and thumbnail
quality passes **42/backend**, including quad **1→1**, aspect, mips and anisotropy/reset.
Fresh read-only reviews find no blockers; they do not substitute for parent runtime gates.

From the checkout root, additional owned controls are:

```bash
QT_QPA_PLATFORM=offscreen ../build/lib/TbUiLib/test/TbUiLibTest \
  'Material browser Name order profiling opt-in'
(cd ../build/lib/TbMdlLib/test && QT_QPA_PLATFORM=offscreen ./TbMdlLibTest \
  'Map resource notification profiling opt-in')
```

Remaining priorities are mixed scene/browser admission tuning and byte/residency,
registered-tag notification lookup/traversal, wide-result title/layout work and idle
polling scale, cold VPK/cancellation/handles, save durability/external writers,
actual AppImage packaging and native operator acceptance. No new package is claimed.

## Earlier follow-up — resource lifetimes, thumbnail reuse and desktop identity (2026-11-19)

This is still a source-tree continuation, **not a new packaged candidate**. Native VMF,
strict save/refusal/undo guards, mount precedence and rendering quality remain intact.

### Implemented and verified

- Opt-in resource snapshots distinguish phases, known CPU buffers/upload bytes,
  estimated resident texture bytes and unknown payloads. They deduplicate shared IDs
  and do not consume futures. Unknown dormant/future payloads are **not** reported as
  known zero allocations; resident estimates are **not actual driver VRAM**.
- Optional diagnostics time the complete resource callback and CPU-side upload,
  notifications, context activation/release and deferred cleanup. Normal callbacks
  do not allocate a full snapshot. Idle callbacks avoid `makeCurrent()` when resources,
  VBO deletion and font deletion all have no work; demand/retirement polling remains.
  Context/surface validity and `makeCurrent()` are checked before GL; failures defer
  work with one warning until recovery. The existing 20 ms budget is still checked
  between resources and cannot interrupt a single upload.
- Experimental **per-manager job/backlog count admission** is available through an
  explicit API and painted profiling opt-in. One shared lease spans resource,
  queued/running callable and actual future result until their final ownership ends;
  decoded-but-not-uploaded and orphaned results therefore remain counted. Collection,
  upload and drop continue while starts are capped. Last-grant continuation survives
  compaction; later requests cannot be starved by repeated low-index resets.
  First enable must precede this manager's async starts; disabling retains tracking,
  lowering does not evict. Direct/synchronous loads are outside this cap.
  **Production default remains unlimited**, with no admission ledger until opt-in.
  This is not a byte budget, process-wide pool, browser/scene priority or GPU eviction.
- Material thumbnails now reuse one unit quad per view, preserving per-cell transforms,
  winding/UVs, image separation, aspect, mip/filter and anisotropy/reset behavior.
  The construction counter changed **6→46 before / 1→1 after** over 20 extra repaints
  of a two-image control; native GPU checks pass **42 assertions per backend**.
  Actual-GL filter parity also passes **6,851 assertions per backend**. This is VBO
  reuse, not a claim that every draw or allocation in the browser is eliminated.
- Linux wildcard archive selection accepts `.VPK` case-insensitively, preserving
  spelling, sort and numbered-volume exclusion. The new regression tests selection;
  generic case-insensitive VFS enumeration/collisions remain separate work.
- Installed desktop/icon ID, Wayland `app_id` and Qt desktop filename now agree on
  **`sourcebroom`**. SourceBroom labels and VMF+MAP MIME declarations ship without
  renaming the `trenchbroom` executable, `share/TrenchBroom` resources or `.SourceBroom`
  preferences. The DESTDIR/private-HOME/XDG checker passes **27 checks**, including
  CLI help/version and unrelated-CWD resource discovery. A staged XCB window exposes
  the matching desktop properties; Wayland protocol records the matching `app_id`.
  A correct owned `WM_DELETE_WINDOW` close exits normally. No real install, launcher,
  preference or default association was changed. AppImage entry/icon selection is
  updated, but **no actual AppImage was built**: linuxdeploy/appimagetool are absent.

### Measured scope and ordered test gates

- Graphics tests: **36/36**, including eleven admission cases for pending/completed/
  decoded backlog, queued/running drop/move/reset, retained fulfilled promises,
  scheduler/future/loader failures, limit changes, shared registration, zero workers,
  fairness/compaction and manager destruction. Fresh source review finds no blockers;
  this is not sanitizer/race-detector evidence.
- Full default headless gate: **870/870 in 51.94 s**. A subsequent test-only widget-show
  helper adds one case; all **four affected headless cases pass**. Current discovery
  is 871; the earlier full gate was not silently relabelled as a fresh 871-test run.
- Native default UI: **151/151, 18,278 assertions on each of Wayland and XCB** after
  those test-only changes. Retained XCB failures exposed two pre-show zero-timer
  assumptions: a null popup stranded `QMenu::exec()`, and a null modal assertion led
  to a QWidget-unwind crash. Focused old-popup execution passed, so no deterministic
  red claim is made. Probes now observe actual typed widget `Show`, bind inspection
  to both lifetimes, check visibility/counts and retain all permission/root/content/
  undo assertions. No production menu/dialog scheduling or input policy was changed.
- Generated 10k-material/1,024-brush painted admission controls: **107 assertions per
  backend**, cap 1, peak 1, final active 0, one 65,536-byte upload, no context failures.
  Whole-callback maxima were **6.04/7.73 ms** (Wayland/XCB), CPU upload **0.45/0.13 ms**,
  notification **4.51/3.55 ms**. Dormant entries remain explicitly unknown, not decoded
  allocations. Three idle callbacks do not activate a context; deletion-only work wakes it.
- One locally installed Source 1 catalogue, read-only: **5,293 materials / 242 folders**;
  mount **63.90 ms**, reload **41.57 ms**, catalogue **98.81 ms**, zero decodes before
  demand then one successful image. Probe plus name sorting/signature work: **5.76 ms**,
  not isolated decoder time. Caches were not dropped; one sample is not cold-storage
  or tail-latency certification. No game assets are copied into repository fixtures.
- An owned generated 1,024-brush map referencing that verified installed material
  passes the Wayland painted control with exact undo/input preservation: one
  **174,776-byte authored-chain upload**, cap/peak 1, final active 0; callback maximum
  **4.31 ms**, nested-drag median CPU/frame **0.41/2.76 ms**, max frame **4.11 ms**.
  Recorded gameinfo hash and 32 gameinfo/root-archive identity/size/mtime authorities
  remain unchanged. No original map was used. This single-image scene does **not**
  justify a default cap or certify mixed browser/scene pressure.
- The helper's `--paint --load-limit 1` end-to-end path also passes all five stages
  with 1,001 generated materials / 1,024 brushes. Its later three-sample ~32 MiB I/O
  medians are **25.55 ms unchanged / 63.88 ms replacement**; previous variability below
  remains relevant. There is no new write-durability, arbitrary-map or FPS guarantee.

The next work is measured scene/browser prioritization and byte/residency policy,
used-resource notification cost, filter-order caching, cold VPK/cancellation/handles,
save durability/external-writer policy, actual packaging and native operator acceptance.

## Earlier follow-up — queued UI readiness and resource notifications (2026-11-19)

At the preceding stage headless CTest passed **856/856** in 54.46 s. Default UI tests also
pass independently under **Wayland150/150** (61.86 s) and **XCB150/150** (62.52 s).
The earlier four failures below are resolved, not skipped:

- The group/CSG actions use a queued zero-shot refresh. One `processEvents()` is
  not a guarantee that the refresh ran. Tests now wait at most one second for the
  actual QAction state, independently check model capability, and exercise
  enabled→disabled→enabled transitions without forcing focus or direct refresh.
  Preview/modal/unsupported refusals, actual action dispatch and exact undo remain.
- The inspector likewise needed its deferred layout to finish before scroll-range
  and viewport assertions. Wait for a nonzero outer scroll range; retain all inner/
  outer containment/edge checks and size limits. No production layout or scheduling
  change was required. Native QPA alone did not fix a test with no running event loop.
- Strict diagnostic expectations now include existing entity Source connections and
  face plane-precision/displacement fields. No formatter behavior/assertion was removed.

A production resource-notification fast path now skips catalogue lookup for empty
batches and skips the whole-world face traversal when every matching material is
unused (or no material matches). Counted face references guarantee that any actually
referenced material retains the existing update. This is a per-notification check,
not a retained cache/reverse index, upload budget or residency policy.

The new regression goes through ResourceManager's connected notifier, counts real
BrushNode visits, and verifies used/shared-ID embedded flags appearing/disappearing,
including mixed/duplicate IDs. It fails three assertions before the production fix
and passes all57 afterward; modification counts are unchanged. A synthetic CPU-only
control uses8,192 overlapping ordinary brushes/49,152 faces, two loaded tiny materials,
no smart-tag matchers, and100 notifications per sample, three samples per case:

| Notification batch | Median before / after (100 notifications) | Brush visits before / after |
| --- | --- | --- |
| Empty | 42.868 / 0.000639 ms | 819,200 / 0 |
| Foreign resource | 44.242 / 0.01187 ms | 819,200 / 0 |
| Unused browser material | 96.821 / 0.030655 ms | 819,200 / 0 |
| Used material (positive control) | 200.250 / 192.602 ms | 819,200 / 819,200 |

The positive-control timings are ordinary variation, not a claimed speedup. These
are notifier/traversal microbenchmarks with a two-material catalogue, not GPU work,
large-catalogue lookup, OS input latency or whole-editor FPS. The current material
lookup remains linear in catalogue size. No arbitrary map/shader capability changed.

Reproduce after building `TbMdlLibTest` (from its test directory):

```bash
./TbMdlLibTest 'Map resource notification profiling opt-in'
```

The existing generated1,024-brush native Wayland painted control still passes91
assertions, zero browser relayouts, exact undo and unchanged input. This follow-up
observed nested-drag median CPU0.458/frame3.823ms (max frame4.526); separate edit-step
frame median8.251/max10.598ms. Do not infer an FPS improvement from those12updates.
A fresh bounded source-only review found no blocking issues; runtime data remains
parent-run evidence. Actual app/checker/model/UI/test-helper builds pass; this
incremental follow-up build has no compiler warning/error lines, while existing
clangd hints and the initial audit's GCC warning remain recorded.

The remaining priorities below still apply, except the completed resource traversal
and test-readiness items. Default suite success is not installed-package, portal,
fractional-scale, real-input, GPU-CI or operator acceptance.

## Initial audit scope and verified status — 2026-11-19

Linux is a supported development/test platform, not a reason to replace the native
VMF architecture. Keep preservation, external-change refusal, mount precedence,
preview-only material policies and exact undo intact. Existing lazy mounts,
on-demand texture decoding, fair resource processing, stable thumbnail layout,
anisotropy, async load/cancellation and Wayland alpha/popup fixes are already present.
This is a focused audit of the restored working tree, not a new packaged release or
a claim that every Source map, shader or Linux desktop is certified.

Implemented in the initial audit:

- Bulk-read existing VMF bytes for save comparison instead of per-byte stream
  iteration/string growth. Complete equality checks remain; short reads, extra
  trailing bytes and stream errors refuse publication. Embedded NUL/CRLF controls
  retain byte-exact comparison. This does not make concurrent external writes safe.
- Preserve ordinary POSIX access bits when replacing an existing VMF, including
  explicitly approved Save As overwrites. New maps remain private. Ownership, ACLs
  and setuid/setgid/sticky bits are not copied.
- Propagate root-iterator permission/I/O/symlink-loop errors instead of reporting a
  successful empty mount. Failed refresh retains the previous complete generation;
  missing/non-directory roots keep the existing empty-mount behavior. A deterministic
  root symlink-loop test acts without relying on chmod or unprivileged execution.
- Permit the existing synthetic thumbnail GPU-quality and actual-GL filter controls
  on native Wayland and XCB, retaining Windows coverage and all pixel/state checks.
- Add `tools/profile_source_linux.py` and a hidden production VMF byte-I/O profiler.
  Fixtures and logs are owned/generated; installed games and user maps are not needed.

## Initial audit measurements (not acceptance guarantees)

CachyOS/Linux, Release/GCC 16, Qt 6.12, i9-9900K, RTX 2080 SUPER, NVIDIA 620.70.06,
Btrfs; caches were **not** dropped. The editor uses desktop compatibility OpenGL,
not software rendering on this host. Newly generated files are already cache-warm.
No NTFS/network-filesystem, installed-game, high-resolution texture residency or
large displacement/prop workload was timed in these initial controls.

| Control | Observed result | Important limit |
| --- | --- | --- |
| ~32 MiB unchanged-save comparison, 3 samples | Median 103.17 ms before / 23.19 ms after bulk reads | Complete byte I/O, not parse/serialize/UI latency |
| ~32 MiB changed save with backup, 3 samples | Median 226.89 ms before / 60.22 ms after | Includes temporary write/fsync, two comparisons and backup; not a universal speedup |
| Synthetic loose-root mount, 10,000 VMTs / 100 folders | 2.37–3.95 ms | Root snapshot only; cold subtree work moves to catalogue demand; no VPK timing |
| Catalogue construction for those 10,000 entries | 169.51–272.58 ms; zero decodes before explicit demand | Cached generated names, not all installed content |
| Batch decode audit, 10,000 successful VMT loads | 535.60–680.47 ms | All reference one shared 128×128 RGBA8 VTF; CPU loads, not GPU throughput |
| Async load, 1,024 ordinary brushes + 10,000 materials | 388.05–394.67 ms; max timer gap 9.45–10.56 ms | Headless Qt heartbeat, not painted input latency |
| Cancel-to-return for that generated load | 10.06–10.77 ms; input unchanged | Cooperative test; blocking OS calls/lock waits have no hard deadline |
| Native Wayland painted nested drag, 12 updates | Median CPU 0.454 ms / frame completion 3.039 ms; max frame 5.572 ms | 726×508 viewport; scripted updates, not OS mouse-to-photon |
| XCB/XWayland same painted control | Median CPU 0.329 ms / frame completion 3.280 ms; max frame 5.504 ms | Same small synthetic geometry/material workload |

Retain variability: the pre-change replacement samples were 220.89/226.89/**812.52**
ms. A later native-profile batch after the change had replacement samples
261.59/122.50/164.52 ms and creation samples 210.11/73.09/115.61 ms, although unchanged
comparisons stayed 23.66–24.65 ms. Do not discard those runs or attribute all wall time
to CPU reading. Three samples cannot establish p95/p99 or isolate Btrfs/writeback
behavior. The initial byte-I/O payload was 32 MiB + 2 bytes; the final helper uses
exactly 32 MiB. Neither run times parsing or strict scene serialization.

### Initial audit test outcome (superseded by follow-up above)

- Initial targeted Source/VMF/texture/filesystem/resource baseline: **328/328**;
  final expanded selection: **330/330** in 35.34 s.
- Old-code regressions: root traversal 3 failed assertions; POSIX permissions 2
  failed assertions. After fixes, DiskFileSystem + normal VmfFile focus **6/6**.
- Real native thumbnail GPU checks pass on **Wayland and XCB**: 19 assertions each,
  actual smooth pixels, aspect, mip level, sampler and anisotropy/reset checks.
- Actual-GL filter parity controls pass on both backends: **6,851 assertions each**.
- Native painted controls retain zero embedded-browser layout rebuilds, exact undo
  and unchanged generated input. No scene/render capability was widened.
- Full headless CTest: **851/855 pass**. Do not call the whole Linux suite green:
  `convertToString` has the documented stale expected diagnostic shape;
  `Native CSG ordinary MapWindow actions act and respect preview and modal tools`
  and `NativeGroup native action flow and capability safety` observe disabled
  actions; `NativeVisgroup UI actual MapWindow live inspector and history` observes
  clipped/nested scroll controls. These tests were not edited or suppressed by this
  follow-up. The three UI findings need diagnosis on native QPA as well as offscreen;
  their cause and relationship to baseline scheduling/layout remain unproven here.
- Actual application/checker/filesystem/graphics/model/UI targets build. Recompiling
  the pre-existing material-browser test exposes one GCC 16 `-Wmaybe-uninitialized`
  diagnostic through the existing Resource/Result/string template path. No warning-
  free whole-build, Windows rerun, installed package or engine acceptance is claimed.

## Prioritized additions to the project plan

### P1 — predictable interactive rendering, not only average FPS

1. **Implemented:** opt-in complete resource-callback and CPU upload/notification/
   context/cleanup timings, known buffer estimates and explicit unknown payloads.
   Still measure paint/event tails under representative mixed demand. The 20 ms
   processing budget cannot interrupt an individual texture/layer/mip-chain upload.
2. **Foundation implemented:** lifetime-safe opt-in per-manager admission count,
   default unlimited. Profile scene/browser priority before enabling a default;
   define weighted byte accounting, process-wide scope, residency and safe eviction.
   A per-material 256 MiB guard is not a global budget. Scrolling requests remain
   live for catalogue lifetime; browser demand still uses full-resolution images.
3. **Implemented:** skip face-tag work when there are no registered smart tags,
   and traversal for IDs with no used materials, with real-notifier/embedded-default/
   shared-ID controls. With registered tags, catalogue lookup is still linear and
   used work still traverses the world; profile before reverse/phase indexing.
4. **Implemented:** reusable thumbnail unit quad with per-cell transforms, measured
   construction counts and native pixel/state controls. Broader draw batching and
   browser/scene image residency are not implemented by this geometry cache.
5. **Implemented:** safe full-source Name-order reuse with live filtering and strict
   order/tie fallback. Cold selective queries do not pay for a whole-catalogue sort.
   Usage stays live; cell/title measurement still rebuilds matching layouts. Measure
   that remaining work before adding font/DPR/title or broader layout caching.
6. **Implemented:** idle context avoidance including deferred VBO/font work, with
   native idle/deletion-only controls. Polling still scans resources; measure it
   with 4k/55k/100k dormant entries before introducing an active work queue.

Acceptance: report actual QPA, GL vendor/renderer, DPR, viewport/refresh/workload,
CPU/RSS/VRAM, callback/upload counts and p50/p95/p99/max frame/event gaps during
camera motion, scroll/search and first-image arrivals. Use hundreds of samples;
12-update controls are smoke/profiling evidence, not tail-latency certification.
Test native Wayland and XWayland separately. Never issue GL calls from arbitrary
decode workers or remove the resource cursor/lifetime checks to win a benchmark.

### P1 — Linux mount correctness and bounded cold demand

- Make VFS enumeration deduplication agree with case-insensitive game lookup while
  retaining the winning mount's original spelling/order. Test mixed-case loose/VPK
  collisions, including parent names, before changing generic enumeration semantics.
- **Implemented:** `.VPK`/`.vpk` wildcard root selection with unchanged precedence,
  spelling, ordering and payload-volume exclusion. Still carry cancellation through
  gameinfo wildcard/Steam discovery and define complete mixed-case collision policy.
- Define symlink/cycle policy and independent-shard cold-index behavior. A lazy
  materials scan currently holds a shared generation mutex; a models query can wait
  behind it. Joined workers keep UI alive but do not make OS calls/lock waits bounded.
- Profile numbered-VPK open/stat/read counts before introducing a bounded, mount-
  generation-scoped archive-handle cache. Use offset-safe parallel reads and explicit
  replacement/reload/descriptor-lifetime tests, not an unbounded global payload cache.
- If live content refresh is added, use generation invalidation, debounce and watch-
  overflow recovery. Do not install one inotify watch per asset without a budget.

Acceptance: synthetic loose and split-VPK controls, first/warm lookup, root/cold
subtree/catalogue/reload separately; parallel reads, missing/error diagnostics,
case/shadow signatures, cancelled waiters, descriptor counts and original hashes.
Measure authorized scratch on the actual content filesystem; Linux installation
alone does not make content on an NTFS/network mount behave like native storage.

### P1 — save safety and visible failures

Ordinary POSIX mode loss is fixed. Remaining design work: directory/backup fsync
and post-publication error reporting for crash durability; ACL/ownership policy;
external-writer identity and descriptor-relative path handling. Existing compare-
then-rename is **not** atomic compare-and-swap against arbitrary concurrent writers.
Do not advertise power-loss durability or remove comparisons/backups/fsync to make
saves faster. Measure serialization, comparison, write, backup and sync separately;
consider a worker only after defining immutable snapshot/publication ownership.

### P1/P2 — native Linux desktop integration and usability

- The three full-suite UI findings are resolved as queued-readiness test assumptions,
  with all behavior/visibility guards retained. Continue operator checks of actions
  and visgroup reachability under real input and Linux font metrics/fractional scale.
- **Implemented:** aligned SourceBroom desktop/app_id/icon and VMF+MAP MIME declarations,
  with isolated install/image and native ID/XCB owned-close checks. Verify release-
  baseline AppImage portability beyond the local CachyOS build; retain portable,
  profile and resource compatibility. Never overwrite the owner's launcher or run `xdg-mime default` in tests.
- Define an explicit XDG config/data/cache migration from `.SourceBroom`, preserving
  existing preferences, game roots and portable mode; do not silently move/delete it.
- Native file dialogs/portals, Unicode/space paths, drag/drop `%F`, multiple monitors,
  100/125/150/200% scaling, popup positioning, mouse capture/release, wheel/trackpad,
  shortcuts and suspend/resume need operator checks on Wayland and XWayland.
- **Implemented:** offscreen context/surface/current validation, deferred work and
  warning-until-recovery. Broader context loss/suspend recovery still needs acceptance.
- **Implemented:** isolated staged-install and actual local AppImage checks; retain
  opt-in GPU CI on real display/GPU hosts. Headless CTest/clangd alone are not proof.

## Reproducing the owned synthetic controls

From the repository root (substitute the build directory):

```bash
cmake --build ../build --target TrenchBroom SourceBroomVmfCheck \
  TbFsLibTest TbGlLibTest TbMdlLibTest TbUiLibTest --parallel 2
python tools/profile_source_linux.py --build-dir ../build
QT_QPA_PLATFORM=wayland python tools/profile_source_linux.py --build-dir ../build --paint
QT_QPA_PLATFORM=xcb python tools/profile_source_linux.py --build-dir ../build --paint
# Experimental admission, applied only to the painted stage; omit for unlimited:
QT_QPA_PLATFORM=wayland python tools/profile_source_linux.py \
  --build-dir ../build --paint --load-limit 1
python tools/check_linux_install.py --build-dir ../build
```

The helper creates a unique directory **inside the build directory** by default,
so the byte-I/O workload uses that filesystem rather than Linux's often-tmpfs
`/tmp`. `--output-parent` selects a different explicitly owned scratch filesystem.
It retains generated game/map/image fixtures, logs and `report.json`; do not commit
those outputs or installed-asset logs. `--paint` opens a temporary test window;
keep it visible/active. A failed subprocess stops the run, retains its log and is
not retried or replaced with a different backend. No mount settings, global caches,
owner preferences, desktop associations or original game/map files are changed.

The dedicated byte-I/O case accepts `SOURCEBROOM_PROFILE_IO_MIB=1..128` (default32).
For direct invocation set `TMPDIR` to an existing owned directory on the intended
filesystem; TestEnvironment owns and removes only its generated per-test sandbox.
`--load-limit` accepts 1..64 and requires `--paint`; `paint_load_limit` is recorded
in the JSON workload. It is not applied to CPU audit or async-load stages and is not
a persisted editor setting. The install checker uses only a fresh retained DESTDIR,
private HOME/XDG directories and isolated MIME caches, not a real system install.
Use separate native GPU controls as documented in DEVELOPMENT.md. Do not treat the
shared small image or loose-only fixture as evidence of high-resolution texture,
split-VPK, full shader, arbitrary-map or engine performance.

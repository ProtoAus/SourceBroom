# SourceBroom validation — A5.83 anisotropy and interactive tools

## 2026-11-19 follow-up: actual local AppImage / native desktop controls

Local executable: `../build/SourceBroom.AppImage` from the checkout,88,766,968bytes
(~84.65MiB), SHA256 `3f151adea2034f616703ebc95ae45d408012ed753e80eaf6b0bd7a41223ebbc6`.
Not installed/published or promoted to a new release. Bundled libraries require up to
**GLIBC2.43**; older-distribution portability is **not certified**. Release artifacts
need the older supported build baseline and separate distribution acceptance.

Actual packaging failures are retained: old embedded strip rejects DT_RELR host
libraries (explicit localNO_STRIP=1 keeps symbols); relative output outside CPack's
owned tree fails the external handoff (fixed absolute output/declarations); direct
payload version passes while the old wrapped AppRun aborts/exits127 (gdb confirms Qt
plugin base at root). New custom AppRun execs real usr/bin/trenchbroom, preserving
argv/CWD/resource base. A temporary root qt.conf was diagnostic only, not the fix.
Explicit StartupWMClass matches observed SourceBroom X11 class; legacy Exec/profile/
resource/MIME identities and Wayland sourcebroom app_id remain. No core editor,
render-quality, save/refusal, authority or admission-default change.

Final owned controls:

- AppImage CPack build succeeds in explicit image-only mode; no real release ZIP.
  Default ZIP and image-only output handoff tested with authored dummy fixture.
- Install checker28checks; actual AppImage39/backend on XCB/Wayland. Real launcher
  version/help/portable-CLI smoke, plugins/resources/desktop/icons/MIME and unrelated
  CWD pass; no owner MIME defaults installed. Portable help is not profile-persistence
  acceptance. Earlier offscreen selection failed because package bundles native QPAs;
  checker now requires/preflights exact QPA, not a fallback or forced offscreen bundle.
- Actual mounted image6/6 backend/theme combinations (portal,GTK3,qt6ct), in addition
  to extract-and-run checks. Official tool assets verified by release SHA256; runtime
  commit/provenance and library requirements recorded privately.
- Python regressions6/6. Fresh read-only review reports no blockers and one P2 maps
  parser finding: split() lost spaces in loaded Qt paths. Extracted old behavior plus
  authored Unicode/space test fails1/6; fixed five-column split passes6/6. Final native
  probe rerun from a real space/Unicode AppDir passes8/8; no host-Qt substitution.
- Qt/GL probe8backend/app-scale samples: measured XCB DPR1/1.25/1.5/2; Wayland's
  1.25base gives1.25/1.5625/1.875/2.5. Frame dimensions match measured DPR. This is
  controlled app scaling, not changing/moving between physical monitor scales.
  Final delivered bundle's100runtime library/plugin files match the tested extraction.
- Real portal OpenFile and Request.Close per backend, filtered to own sender. The
  probe creates its dialog after the event loop starts; pre-exec construction had
  selected a widget helper and correctly failed portal proof. Qt6.12 hide sends no
  Close, so explicit sole-owned-request cleanup is used. **Not physical Cancel,
  selected-file usability, arbitrary portal or Qt programmatic-hide acceptance.**
- Native Source quality43assertions×8 backend/app-scale controls, including frame
  save; authored aspect/mip/filter/aniso/reset and quad reuse pass. Effective Source
  test DPR was not directly logged: do not substitute separate probe DPR values.
  Synthetic1001-material/64-brush painted edit/drag/undo under bundled Qt passes
  100assertions/backend, input unchanged/native undo exact. Not a manual packaged
  editing session, general FPS claim or GPU-residency accounting.
- Actual extracted packaged-editor startup: XCB one visible owned welcome window,
  PID/class verified, own WM_DELETE exit0. Wayland sourcebroom app_id and surface
  buffer observed then own SIGTERM(-15); **not normal Wayland close/grouping**.
  Initial private startup-check case assumption/absent class-key failures retained.

The first independent review runner failed on workstation Node/libsimdjson ABI36/37
mismatch. Work stopped for that lane; the operator's separate bot repaired it. Node
v26.13.1 exit0/ABI37 verified before a fresh review, with no provider/CLI fallback or
system-library repair by this workstream. Review was source-only, no independent
runtime reproduction; the P2 correction has parent red/green and live-path evidence.
Standalone probe compiles and explicit clangd check against its own compilation DB
reports0errors; the main editor's fallback DB is not the probe's configuration.
Earlier full873/873 core results remain historical; no unrelated rerun is claimed
for packaging/tool-only changes. See [DEVELOPMENT.md](DEVELOPMENT.md) for commands and
[lextest.md](../../lextest.md) for remaining physical/operator/cross-distro gates.

## 2026-11-19 follow-up: existing VPK budget before numbered-chunk access

The existing256MiB combined preload/body safety check moves to the start of the
payload-demand closure, before chunk dispatch/open. Directory admission stays deferred
and complete; preload-only dispatch, range/path checks and token lifetime stay unchanged.
Oversized missing chunks now give the known budget error rather than an open error.
This is not a new default cap, handle cache or measured ordinary-load speedup.

The final authored fixture fails **2/17 assertions** against unmodified production:
only the oversized missing-chunk diagnostics differ. After the move **17/17 pass**;
maximum encoded length, preload accounting, missing/tiny chunks, exact-budget archive
range error and exact ordinary concatenated bytes are checked. Initial protected-method
compile error, unescaped-comma no-test selection and incorrect range-error expectation
are retained separately and corrected before the actual red run; none counts as red.

App/checker plus filesystem/model/GL/UI test binaries rebuild. Focused **6/6** and full
headless **873/873 in52.58s** pass. A subsequent direct-include-only test cleanup is
rebuilt/rechecked separately. Fresh bounded source/preimage review finds no issues;
it performed no runtime reproduction. Native GPU/UI controls from the preceding batch
were not rerun for this payload-refusal-only change. No installed game assets/user maps,
new package, syscall-count, broad latency or exploit claim.

Commands from workspace `sourcebroom`:

```bash
cmake --build build --target TbFsLibTest TbMdlLibTest TbGlLibTest TbUiLibTest TrenchBroom SourceBroomVmfCheck --parallel 2
(cd build/lib/TbFsLib/test && ./TbFsLibTest 'VPK grouped insertion retains complete paths\, guards and archive lifetimes' --section 'oversized metadata refuses before demanding a numbered chunk')
QT_QPA_PLATFORM=offscreen ctest --test-dir build -R '[Vv][Pp][Kk]|^SourceContent|^GameFileSystem' --output-on-failure
QT_QPA_PLATFORM=offscreen ctest --test-dir build -j2 --output-on-failure
```

## 2026-11-19 follow-up: safe Name-order reuse / empty-tag notifications

New browser regression initially fails20/85 assertions on repeated Name sorts;
new no-smart-tags regression fails1/16 on a real brush visit. Complete reference
pointer sequences, old unstable tie/subset behavior, live Usage/Used-only, grouped
shadowed entries, in-place names, manager/revision/generation lifetime keys, enabled
paths and cold selective-sort item counts remain checked. The first profiler setup
counts20,008 rather than20,000 because collection publication appends; explicit clear
corrects the fixture before measured before/after runs. No product claim uses that run.

Three warm 20k-material / 12-query layout samples, each with identical old-reference
order checksums: before781.662/758.482/762.930ms and12Name sorts; after187.992/195.233/
210.579ms and0Name sorts, with12actual layouts each. Median **762.93→195.23 ms**
(**74.4% lower CPU-side elapsed**), not a general FPS guarantee. The 8,192-brush /
49,152-face / 100-used-notification no-tag control changes median222.271→0.000917ms
and819,200→0brush visits. The after duration is near timer floor; the removed work,
not a huge timing ratio, is the meaningful result. Positive registered/shared-ID
embedded-flag transitions still run; resource redraw/notifier delivery is not suppressed.

Product app/checker and relevant test targets build. Known GCC16 result/variant and
pre-existing style warnings remain; there is no fresh warning-free-build claim.
Focused production regressions **3/3** and full headless **873/873 in52.58s** pass.
The subsequent native XCB full run finds one immediate completion-popup assumption
(151/152passed); same old focused section/seed passes5assertions, not deterministic red.
A test-only explicit focus + bounded visible-popup wait retains Down/Return, exact
`${MAP_BASE_NAME}` and zero failed-launch checks. Its headless case passes separately;
no production completion/input/launch code is changed. Fresh narrow source reviews
find no blockers, without independent runtime reproduction.

Final native normal UI **152/152 / 18,378 assertions per backend** on Wayland/XCB;
actual-GL large-filter parity **6,851/backend** and thumbnail quality **42/backend**.
The latter retains distinct images, aspect2, authored mips/filter/aniso/reset and
quad1→1 over20repaints. All before/setup/native failure logs are retained privately.
No original user maps or installed game assets are used in these controls, no admission
default changes, no new package or
Windows/GPU-residency/operator-wide acceptance claim.

Representative commands from the workspace (sourcebroom) directory:

```bash
cmake --build build --target TrenchBroom SourceBroomVmfCheck TbUiLibTest TbMdlLibTest --parallel 2
QT_QPA_PLATFORM=offscreen ctest --test-dir build -j2 --output-on-failure
# Full873 gate precedes the final test-only completion-readiness edit:
QT_QPA_PLATFORM=offscreen ctest --test-dir build -R '^LaunchGameEngineDialog$' --output-on-failure
QT_QPA_PLATFORM=offscreen build/lib/TbUiLib/test/TbUiLibTest 'Material browser Name order profiling opt-in'
QT_QPA_PLATFORM=xcb build/lib/TbUiLib/test/TbUiLibTest --rng-seed 3283721873
QT_QPA_PLATFORM=wayland build/lib/TbUiLib/test/TbUiLibTest --rng-seed 3283721873
# Reproduce the GPU controls as documented in LINUX_PERFORMANCE.md / DEVELOPMENT.md.
```

## Earlier 2026-11-19 follow-up: default suite green / resource traversal

Initial offscreen and Wayland selections each reproduce all3MapWindow failures.
After bounded readiness waits (test-only), all3pass on offscreen/Wayland/XCB. Group
checks disabled→enabled and enabled→disabled; CSG independently checks real capability
and modal/preview transitions. Inspector retains exact inner/outer viewport/edge and
window-size checks. No production UI scheduling, layout or permission was changed.
Strict convertToString expected strings now include existing Source connection and
BrushFace precision/displacement fields; an initial entity-only fixture update still
failed the second assertion, retained and completed rather than weakened.

New real-notifier regression fails3assertions on old Map traversal and passes57
following the empty-ID/all-unused-material earlyouts. Used/shared IDs still update
embedded surface flags in both directions; mixed/duplicate/foreign batches and
unchanged modification counts remain checked. The initial test compile failed because
variadic Notifier cannot deduce bare braced arguments; explicit ResourceId vectors
fix it. All failed compile/test logs and preimages are retained privately.

Hidden `Map resource notification profiling opt-in`:8192overlapping brushes/49152faces,
2tiny loaded materials/no smart tags,100notifications×3samples per case. Median total
empty42.868→0.000639ms, foreign44.242→0.01187ms, gallery96.821→0.030655ms; each removes
819200brush visits. Used positive control retains819200visits (200.250→192.602ms,
ordinary variation, no speed claim). This is connected notification CPU work, not
GPU throughput, large-catalogue lookup or FPS. See LINUX_PERFORMANCE.md.

Actual app/checker/Model/UI/model-test-helper build succeeds with no compiler warning/
error lines in this incremental build. Fresh bounded read-only review reports no
blocking findings in the four owned source/test files, without reproducing runtime.
Commands (workspace directory) and results:

```bash
cmake --build build --target TrenchBroom SourceBroomVmfCheck TbUiLibTest \
  TbMdlLibTest TbMdlTestUtilsLibTest --parallel 2
QT_QPA_PLATFORM=offscreen ctest --test-dir build -j2 --output-on-failure
# 856/856,54.46s
QT_QPA_PLATFORM=wayland ctest --test-dir build/lib/TbUiLib/test -j1 --output-on-failure
# 150/150,61.86s
QT_QPA_PLATFORM=xcb ctest --test-dir build/lib/TbUiLib/test -j1 --output-on-failure
# 150/150,62.52s
```

Existing generated1,024-brush Wayland painted control91assertions passes: nested
CPUmedian0.458/frame3.823ms(max4.526), separate edit-step frame8.251/max10.598ms,
zero browser relayouts, exact undo and unchanged generated input.12updates cannot
establish whole-editor p95/FPS/input latency. No installed-package, owner-map,
Windows rerun, engine or full operator acceptance is inferred. Earlier failed runs
below remain historical evidence, not current unresolved suite status.

## 2026-11-19 native Linux performance audit

[LINUX_PERFORMANCE.md](LINUX_PERFORMANCE.md) records exact workload/timing scope and
remaining priorities. Built actual application/checker/Fs/Gl/Model/UI targets with
`cmake --build ../build --target TrenchBroom SourceBroomVmfCheck TbFsLibTest
TbGlLibTest TbMdlLibTest TbUiLibTest --parallel 2`. One GCC16 maybe-uninitialized
warning through an existing Resource/Result/string template remains; no warning-free
whole-build claim. A fresh bounded read-only review found no P1/P2 issues in the
parent-owned I/O/root-error/tests/profiler changes; it did not reproduce runtime data.

Initial focused Source/VMF/assets/filesystems/resources328/328pass; final expanded
selection330/330pass in35.34s. Before production fixes, the new root-loop regression fails3assertions and permission regression fails2;
post-fix normal Disk/Vmf focus6/6pass. The byte-I/O hidden case passes27assertions,
retaining complete original/backup/stale-refusal checks. ~32MiB warm Btrfs medians
unchanged103.17→23.19ms, replacement226.89→60.22ms; slow writeback runs are retained,
not discarded or generalized to UI/parse latency.

`tools/profile_source_linux.py` generates all content.10k-material catalogues remain
undecoded until demand; all10k small shared-image audit loads succeed. Async1,024-
brush load388–395ms/max heartbeat9.45–10.56ms, cancellation return10.06–10.77ms.
Painted12-update controls pass exact undo/input checks and zero browser layouts:
Wayland median CPU0.454/frame3.039ms(max5.572), XCB0.329/3.280ms(max5.504). These are
scripted small-scene controls, not OS mouse-to-photon or large-map tail guarantees.
Native thumbnail GPU1/19assertions and filter parity1/6851assertions pass independently
on BOTH Wayland and XCB. Full authored mips, sampling/reset and action guards remain.

Full `QT_QPA_PLATFORM=offscreen ctest --test-dir ../build -j2 --output-on-failure`
passes**851/855** in48.97s. Failures retained, not skipped or retried for green:
`convertToString` (documented stale diagnostic expectation),
`Native CSG ordinary MapWindow actions act and respect preview and modal tools`,
`NativeGroup native action flow and capability safety` (disabled action observations),
`NativeVisgroup UI actual MapWindow live inspector and history` (nested scroll/clipping).
The three UI causes/baseline relationship are not established. These untouched tests
need separate native-QPA/layout/scheduling diagnosis. No all-suite-green, installation,
engine/compiler, Windows rerun or whole-editor acceptance is inferred.

## 2026-11-18 Linux dragging, starter and native compile

The Windows distribution's source copies include the same nested-transaction
certification optimization as Linux; it was not lost in the port. The separately
reproduced slowdown was the Face inspector's embedded MaterialBrowser wrapper,
which rebuilt its entire catalogue layout on each document-change notification.
A new actual-wrapper regression failed six assertions before the fix and now
passes all 32, including usage-sort/hidden-unused and collection-refresh positives.
The previous standalone-view regression remains unchanged. Only highlight/repaint
is needed for ordinary geometry edits; final certification/save guards are intact.

Production tool lifecycle plus real painted window, same large-map fixture and
Momentum content, Face inspector open, XWayland: resize median input-update-to-frame
**575.6 ms before / 5.84 ms after** (12 samples). A native Wayland after-control
passed at **6.52 ms**, with 51 real frame swaps. Longer XWayland controls:

| Tool | Updates | CPU median | To-frame median | Max to-frame | Browser rebuilds |
| --- | ---: | ---: | ---: | ---: | ---: |
| Resize | 401 | 1.07 ms | 6.68 ms | 16.39 ms | 0 |
| Move | 401 | 0.77 ms | 7.53 ms | 17.75 ms | 0 |

Outer commits were 33.6/39.1 ms; both controls retained exact undo and unchanged
input. These drive the real tools, not physical mouse input; compositor/machine
latency is not guaranteed. Early native painted controls failed to receive further
frame swaps while their windows were inactive; those failures were retained, not
counted as passes. Later native Wayland/XWayland controls passed after explicit
window activation requests. One short XWayland control also showed long one-shot
paint settling despite fast drag updates; repeated long controls were stable.
CPU-only controls are explicitly marked `painted=0` and are not frame evidence.

Built `TbUiLibTest`, `TbMdlLibTest`, `TbAppLibTest` and `TrenchBroom`. Expanded
focused CTest command passed **320/320**, 26.94 seconds:

```sh
QT_QPA_PLATFORM=offscreen ctest --test-dir ../build -j3 --output-on-failure \
  -R 'Source|Vmf|VPK|Vpk|loadVtf|LoadMaterial|LoadEntityModel|^Autosaver$|^ExtrudeTool|^MoveObjectsTool'
```

The shipped-starter control passed 43 assertions: all three Source profiles point
to the shared native starter, its concrete platform retains geometry, exactly one
light_environment has the expected sun/ambient/direction/HDR fallback, and the
scene round-trips unchanged. The normal build copied the matching starter/FGD to
its game resources. The expanded Autosaver case passes with a **zero** interval:
no source rewrite or backup during provisional edits, backup allowed after outer
commit, no cancelled-edit backup, prior backup/source unchanged.

**Real Linux compile:** the installed Momentum Playtest native ELF64 `vbsp`, `vvis`
and `vrad` were discovered by production SourceBuild settings. The opt-in installed-
toolchain control compiled an owned revised starter at **Normal** quality through
all three stages, each exit 0, final **BSP25**, roughly 1.8 MB, with HDR light data
and two HDR worldlights. All 17 harness assertions passed; input was unchanged.
Compiler/Steam GTK warnings were retained; no fatal compiler error or leak was
reported. No BSP promotion, installed-game map replacement or game launch occurred.
This does not establish native CSS tooling, arbitrary user-map compatibility or
whole-roadmap closure. See SOURCE_BUILD.md for reproduction controls.

## 2026-11-18 CachyOS failure follow-up

On the existing GCC/Qt 6.12 Release/Ninja build, all five failures from the focused
Linux smoke check reproduced before changes. Three were material texture-path
validation bugs: Windows drive paths were interpreted as relative on POSIX. One
was a Windows-only SourceBuild test fixture; one was an initial zero-timer refresh
assumption in the displacement inspector test. The unchanged inspector test passed
with `QT_NO_GLIB=1`, confirming the dispatcher-dependent test timing; production
refresh scheduling was not changed.

Built `TbMdlLibTest`, `TbUiLibTest` and `TrenchBroom` before final validation:

```sh
cmake --build ../build --target TbMdlLibTest TbUiLibTest TrenchBroom --parallel 3
QT_QPA_PLATFORM=offscreen ctest --test-dir ../build -j3 --output-on-failure \
  -R 'Source|Vmf|VPK|Vpk|loadVtf|LoadMaterial|LoadEntityModel'
```

**315/315 passed**, 27.64 seconds. This includes all original 314 focused cases and
one new cross-platform texture-path case. Before the production fix, that new case
failed 40 assertions; it now passes with relative-path positive controls retained.
The six-case rerun (original five plus the new case) also passed. The inspector
passed ten consecutive default-GLib/offscreen runs, then native Wayland and
`QT_NO_GLIB=1` runs, **411 assertions** each, retaining stale-intent and undo checks.
An independent read-only review found no blockers in the four code/test deltas.

Installed HL2 audit after rebuilding: 5,293 catalogue entries, 4,996 images loaded,
297 unavailable, unchanged from the pre-fix result. The audit classifies unavailable
images; it does not establish complete material support. A normal executable smoke
with isolated configuration showed the textured starter in **dark mode**, exited
normally with code 0 and left the test map unchanged. Its bounded window automation
used XWayland; the inspector check separately exercised native Wayland. Existing
unrelated compiler warnings remain. No Windows/macOS run, real SDK compile, full
application suite, user-map asset-completeness claim or broader human gate closure
is implied by this focused Linux result.

## A5.83 frozen candidate and installed-normal closure (Windows)

Ten final Release targets build without MSVC diagnostics. Eight complete suites:
Base23/634,Model445/1479535,FS33/3450,UI148/18242,App54/10318,GL23/2648,
Image4/32,Render28/256542: **758 cases / 1,771,401 assertions**. All18inspector
CTest cases pass. Code/config hashes remain frozen throughout validation. Parent
source inspection only; no new independent-review or operator/engine acceptance.

New texture coverage472assertions checks caps1/2/8/16/64, normal/Source/legacy binary
textures, one/three mip levels, trilinear/nearest modes and GlDebug forwarding. Native
GPU quality20assertions confirms actual16× sampling on cap16, nearest reset to1,
authored max mip2, interpolation/aspect and no GL errors. Unsupported capability1
backends receive no extension enums. No shallow-angle visual preference, GPU-wide
performance or full Source shader-parity certification is inferred from sampler state.

Both installed game icons fail under the old normal-only plugin root (expected
negative controls), then pass with the newly packaged ICO plugin. Native displacement
navigation507assertions and full-layout material-filter6853assertions pass. Preferences
13assertions retain a genuine Quake fixture in the backend while showing only the
three Source profiles. CMake ships only Source-common/CSS/Generic/Momentum resources;
upstream fixtures are retained. Mac/Linux rule edits are not execution-certified here.

Native preview certification97assertions covers a32-step gesture, final preserving
save, exact undo/redo, cancellation, immediate non-finite refusal and unrelated illegal
live content blocking both save and outer commits in LongRunning/Oneshot scopes.
Nested interactive commits are provisional, not independent certification. Candidate
authorizers remain immediate; the full outer transaction must serialize successfully
before commit. The complete existing model suite also passes with this timing change.

Same owned input, painted726×510 viewport,12discrete edits and60interactive samples
per profile,99frame swaps; input unchanged and exact native undo in every run:
CSS drag CPU23.7036→1.6375ms median, update-to-frame27.4524→4.5492ms;
Momentum CPU23.8536→1.6565ms, update-to-frame30.8134→5.5798ms. Idle rendering and
final certification still cost time; discrete edits still require complete validation.
This controlled public-map-operation/paint harness is not direct OS mouse timing,
arbitrary dense maps, sustained-loading/FPS or general operator acceptance. Private
frames/paths remain local evidence, not distribution assets.

All48owned stock CSS20/Momentum25 SDK workflows rerun successfully with the current
test binary; source rooms unchanged and compiler scratch removed. Strict math/geometry
object hashes, three compile policies and UCRT match the previous audited baseline;
the same-source unaudited branch still passes10refusal checks. This does not reopen
numeric admission or create a new compiler/lowering/engine acceptance claim.

The one closed normal installation is updated; no alternate binary/staging/rollback
copy was created. Its exact installed checker and one Popen-owned GUI run with a
system-only PATH: owned room input/payload unchanged, exit0, no forced stop. UIA
observes exactly three Source profiles and invokes the actual Displacements toolbar
button.7.453s document load is a smoke observation, not latency certification. Both
icon controls also pass with image plugins restricted to the installed normal root.
71unchanged positively identified shipped legacy files are removed; Source resources,
user originals, repository fixtures and the normal shortcut are preserved. The updater
file list is regenerated from the final Source-only tree. A conservative old cumulative
patch-helper extension refusal interrupted metadata only; its retained public starter
VMF and browser shader were explicitly admitted, with exact partial-payload provenance
checked before resuming. No product/test assertion was waived.

Nineteen existing implementation/test paths and five docs change; no new source paths.
All2,629other baseline paths remain exact; cumulative dirty241. Metadata-only closure
updates docs/source receipts without changing frozen code, products, resources or tests.
No independent review, commit/push, user-original edits or engine launch is implied.

## A5.82 frozen candidate, installed-normal checks and metadata closure

Eight existing code/test paths plus five docs, no new source files. Of2,653 A581
paths,2,640 remain exact; cumulative dirty234. Scope is smooth sampler defaults,
Source cutout mip retention, stable fitted thumbnails, selective usage repaint and
OS-temp test sandboxes. No geometry arithmetic, authorizer, native edit permissions,
strict compile policy, game assets or user-map changes. Parent inspection only.

Ten Release targets/zero MSVC diagnostics. Eight complete suites: Base23/634,
Model444/1479438,FS33/3450,UI147/18199,App54/10318,GL22/2176,Image4/32,
Render28/256542: **755 cases / 1,770,789 assertions**. All18inspector, four retained
model controls,11native Windows (including fullUI), alpha1/3855, local icons,
17,696CSS audit17,010loaded/686failed and53realSDK pipelines pass. Frozen1975code/config
plus source/resource/product hashes bind gates. Same old strict math/geometry objects,
three compile policies/system UCRT and same-source unaudited10refusals remain exact.

Old-code regression48assertions/6failures covers temp/default/layout behavior;
Texture120/3failures exposes discarded Source cutout mips/forced nearest. These are
retained, not weakened. The invalid legacy mip-enum MAG expectation was corrected to
GL_NEAREST, since MAG cannot legally accept mip filters. Non-Source cutouts keep old
hard-edge behavior and tests. Final layout/control2/180pass, including25%-300%size coverage, meaningful
usage-sort/Hide unused invalidation, source immutability and exact VMF undo. Zoom
coverage passes without a further production fix; the test is retained.

Isolated A/B only changes unconditional versus selective usage notification relayout;
paired test bytes/othercode are identical.20,000material slots/one ordinary native brush:
30notifications30layouts/1450.84ms versus0/1.6512ms;10public translate+undo20layouts/
974.248ms versus0/5.1156ms;10duplicate+undo20layouts/970.059ms versus0/5.8732ms.
The final optimized repeat is frozen. This measures avoidable catalog overhead with
CPU layout validation, not OS mouse latency, arbitrary dense maps, geometry speed,
FPS or all-load/startup time. Cold VPK/image decoding remains; CSS full audit~110s.

Native quality1/16 uses actual production browser with world prefs deliberately nearest:
more than100purple interpolated pixels, approximately aspect2:1 (integer-pixel crop
range1.9-2.1, not stretched), GLmin9987/mag9729/maxmip2,
no GL error. A real uploaded Source cutout retains all three authored mip levels.
Initial fixture's manually-created resource was not registered; fixed test registration,
not production loading. Frame and logs retained. No anisotropy/all-shader/engine claim.
One native batch lacked its private frame-output directory; directory setup fixed and
all11rerun. No failed production assertion was waived.

Eleven random-name dev folders match exact TestEnvironment Unicode/test-name fixtures
and have no reparse nodes;7,810,439bytes removed with path/hash manifest. Source/install/
user maps and legitimate directories unchanged. Default sandbox uses OS temp and no
new dev clutter appears after full tests. Private evidence is not deleted.

Exact installed-normal strict checker and owned GUI pass with system-only PATH,
exit0, unchanged owned input/payload/shortcut and no forced stop. Load7.359s is smoke,
not a latency benchmark. Exactly nine metadata paths close after these controls:
four docs, README_NATIVE, source patch, source manifest and two receipts. Tested1975code,
eight tests, two products and strict objects stay frozen; no new source paths/worktrees,
commit/push or backup/version/staging/release binary copies. Cleanup remains clean.
Evidence lives under C:/HammerDream/SourceBroom-build-checks/render-edit-ux/, including
final-closure.json, render-results.json and cleanup-manifest.json. No new independent review,
all-material pixel parity, full Source rendering, geometry/whole-editor/FPS certification,
engine/Hammer/gameplay/operator acceptance, whole roadmap or CompilePal/packing/mount
completion is claimed.

## Historical A5.81 material libraries and previews

## A5.81 frozen candidate, installed-normal checks and metadata closure

Twenty-five existing implementation/test/resource paths plus five docs, no new source
paths. All 2,623 other paths remain exact against the 2,653-file A580 snapshot;
cumulative dirty patch229. This wave changes editor library selection, names/icons,
preview decoding/display and an explicit legacy BSP20 override. It does not widen
native authorizers, numeric policy, strict material assessment or runtime mounting.
No original user map or installed game configuration is edited.

Ten Release targets pass with zero MSVC compiler/linker diagnostics. Eight full suites:
Base23/634, Model444/1479438, FS33/3450, UI145/18019, App54/10318, GL22/2171,
Image4/32, Render28/256542: **753 cases / 1,770,604 assertions**. All18 inspector CTest
and retained model1/296,2/384,4/5901,1/72 pass. Frozen1975code/config and all-source
resource hashes bind products/tests. Parent source inspection and execution only;
no new independent adviser review or reviewer release acceptance is claimed.

Eleven native Windows controls pass, including full UI145/18019 and actual uploaded
same-name native/foreign texture/model colors. New unavailable-image assertion observes
magenta pixels in the production browser framebuffer; capture excludes magenta from
red-texture acceptance. Shader alpha/checker control1/3855 passes, including pending
and failed rendering with no bound texture. Native asset control1/134 passes with
frame artifacts. Installed CSS and Momentum icon controls each1/3pass.

Real CS:S catalogue preserves17,696names: before12,236loaded/5,460failed, final
17,010loaded/686failed (4,774 recovered). Remaining failures include missing VTFs,
invalid KeyValues, runtime render targets/no static image and unsupported data. CPU
loading audit is NOT pixel/shader parity for every real material. First final full
audit about102s; warm repeat about8.4s. Cache state differs, so no 12x/editor/startup
or fastest-possible claim. Browser loading remains demand-driven, not this full audit.
Friendly-label and unknown-shader-preview expectations were intentionally updated;
strict unknown-shader refusal and genuinely missing-image failure remain asserted.

48 stock CSS20/Momentum25 geometry pipelines pass on24ownedinputs, plus two stock
starter and two provided-Tools++ CSS20 pipelines. An additional owned VMF through real
provided vbsp++/vvis++/vrad++ with Momentum root and explicit legacy override produces
verified BSP20: **53 real pipelines /159 compiler children**. Default BSP25 refusal
remains tested. Tool/input bytes unchanged and scratch removed. This is not BSP25
from Hammer++, arbitrary branch compatibility, engine/Hammer/gameplay acceptance.
Old three compile policies, strict/gl-disabled/no-PCH sources, math/geometry objects
and system UCRT remain exact; same-source unaudited10refusals pass/scratch removed.

Initial link failures were resource exhaustion: a verified child clangd of this coding
session held nearly28GiB private memory. Only that auxiliary indexer was stopped;
no user application, OS paging/configuration or compiler flags were changed. A new
Windows fixture accidentally passed an absolute bin path to a relative-path helper;
only that fixture call was corrected. Rejected attempts/logs and owned temporary
fixture cleanup are retained under the private material-libraries evidence directory.
The guarded single-normal update passes exact installed strict checker and owned GUI
with system-only PATH, exit0, unchanged owned input/payload and no forced stop. Load
6.69s is smoke evidence, not a latency benchmark. First private automation attempt
could not match the profile; its owned app exited0 with unchanged input/payload. The
harness now waits for the named Momentum row and accepts its experimental suffix;
rejected logs/config remain private. No production change was needed for this retry.
Exactly nine metadata paths close after the checks: four docs, README, source patch,
manifest and two receipts. Tested1975code/eighttests/twoproducts/strictobjects and plain
shortcut remain frozen. No backup/version/staging/release binary copies, user-original
mutation, commit or push. Evidence: C:/HammerDream/SourceBroom-build-checks/material-libraries/
validation, native-results, additional-results, compiler-results, model-results,
compiler-isolation-audit, installed-checker.private, installed-gui.private and final-closure.
Full CompilePal/automatic packing/persistent project mounts/universal shader/whole-plan
acceptance remain open.

## Historical A5.80 mapping usability and crash recovery

## A5.80 frozen implementation and executed parent controls

Seventeen existing implementation/test/resource paths plus five docs, no new paths.
All 2631 other paths remain exact against the 2653-file A579 snapshot; cumulative dirty
patch223 (214 prior + nine newly dirty; MapDocument was already dirty). Native Mdl authorizers/FP/Ground/registry/IDs/edit-save policies are unchanged.
Changes are guarded drag failures, crash reporting, bounded Source UI/content/build
usability and the bundled starter. No original user map or installed game/config edit.

Test-first native two-brush old-code regression:76assertions/10FAIL; fixed expanded
12-combination resize/split/stamp/inward/outward/author/preview matrix114PASS. Original
WER c0000409/subcode7 lacks a usable stack, so no exact incident attribution. Zero-delta
snapping fix is source-derived; no physical gesture/driver-fastfail certification.
Existing generic ExtrudeTool coverage is retained. Final GUI-thread SIGABRT subprocess
actually executes the handler, emits SourceBroom report and native VMF recovery, keeps
its owned original unchanged and exits expected-abnormally3221226505. Test timer closes
only its own dialog; no clipboard/browser/upload actions. Worker fatal errors skip GUI
and mutable-map recovery. Best effort, not arbitrary crash/OOM/deadlock interception.

Initial reviews BLOCKED incorrect inward-stamp test expectations and content/compiler
issues. Production stamping remains unchanged; inward refusal retains original live
handles. Source session remount now survives unrelated preference notifications;
matching profile preference still resets to its configured value. Runtime overrides
reopen with B's label/stock/external caches even when saved under A. CSS/no-stock adoption
and explicit Tools++ family2/draft ownership have regressions. Independent correction
review ACCEPTS source only; no reviewer execution/release acceptance. All sixteen raw
first-epoch implementation hashes still matched the freeze when a reviewer reported line
number drift; that report did not establish live-source mutation. Epoch2 was made after
both reviews. First rejected full-suite logs and owned-dialog timeout/debug retained.

Parent final ten Release targets exit0, zero MSVC diagnostics. Eight complete suites:
Base23/634, Model443/1479388, FS33/3450, UI143/17924, App54/10318, GL22/2171,
Image4/32, Render28/256542 = **750 cases / 1,770,459 assertions**. 18 inspector CTest
controls and four retained model controls1/296,2/384,4/5901,1/72 pass. Eleven production
Windows Qt/GL controls pass, including full current native UI and public terrain/assets.
48 stock CSS20/Momentum25 pipelines pass on24ownednativeinputs; scratch removed, exact
compiled displacement dimensions verified. Two extra starter stock-Fast pipelines and
two provided-Tools++ CSS20 Normal pipelines (starter/Drawn power2) also pass, all three
children per pipeline, owned inputs/compiler-folder files unchanged, scratch removed.
Bundled starter strict scene:7brushes/42faces/zero unprojected; interior exactly
5120×5120×2560; platform512×512×16 atz1696..1712, spawnfeet1720. Grassfloor002a VMT/VTF
names verified in installed HL2 VPK directory indices, read-only/no stock extraction.
This proves mounted files and builds, not visual/gameplay/physics/Hammer acceptance.

Old three compile policies, actual strict/gl-disabled/no-PCH commands, math/geometry
object hashes and system UCRT remain exact; same-source unaudited branch10refusals pass,
owned scratch removed. No new numeric lowering or portable formal-FP claim. LSP retains
existing style/unused-include findings; not a tidy-clean claim. Final tested1975code and
product/test hashes are frozen. The guarded single normal update and installed strict
checker/owned GUI pass with system-only PATH, exit0, unchanged owned input/payload and
no forced stop. GUI load9.08s is smoke evidence, not a latency benchmark. The initial
private dirty-count guard stopped before payload mutation: the observed exact union
214prior ∪ implementation ∪ docs is223, because MapDocument was already dirty. Only
private estimates/docs corrected; no source/policy/test gate widened. Exact nine-file
metadata closure preserves frozen1975code, eight test binaries, two products, strict
objects and unchanged shortcut; no backup/version/staging/release copy was created.
Full CompilePal, automatic BSP packing, persistent project mounts, universal error
banners and whole-roadmap/operator acceptance remain open. Reviewed custom-content ZIP
is retained, not automatic BSP embedding or stock redistribution.

## Historical A5.79 frozen source/build/native/compiler and installed-normal verification

Closed A578 source/normal payload and guards reverified before changes. Exactly two
existing code/test paths change: VmfScene.cpp, only private planeText, and one new case
plus two includes in tst_VmfScene.cpp. Complete raw-byte inverses recover both old
files; all 2,651 other paths exact before five docs, 2,646 after. No new paths; cumulative
214-file dirty patch unchanged. One owned formatting stream versus nine; same classic
locale, max_digits10, defaultfloat, parentheses/spaces and double inserter. Every
coordinate finite-checked, identical invalid_argument text. number/axis/cache and all
native authority/caller/ID/profile/edit-save/FP/Ground/header/CMake/UI/FS code unchanged.
No numerical arithmetic, new operation, cache, user setting or runtime locale mutation.

TEST-FIRST one case / 296 assertions passes original production and candidate. Five
translations including unchanged, integral, negative/fractional, 1e-7 and >1024 values;
inherited-default versus decimal-comma/grouping C++ locale, test-only RAII restoration.
Independent legacy nine-stream oracle supplies replacement tokens to original native
document, then compares COMPLETE saved VMF bytes (no epsilon). Entry binding stable,
unchanged live brush/native bytes, exact reparsed points, exact restoration. Unchanged
signed-zero/exponent text preserved, not direct edited-negative-zero coverage. Reuses
production document token replacement deliberately, not independent serialization.
No injected NaN/inf/DBL_MAX/subnormal/all-FE/OOM/stream-failure proof; grouped checks and
fewer allocations may change failure priority/FP-trap sequence. No identical exception
ordering claim. The same formatter is used for fresh-side emission; existing creation/
SDK tests exercise that path, not an exhaustive numeric/creation combination matrix.

Two fresh independent frozen-source reviews ACCEPT, no reviewer execution or release
acceptance. Parent final ten Release targets exit 0 in 73.42s, zero MSVC diagnostics.
Eight suites: Base23/634,Model443/1479388,FS33/3450,UI140/17795,App53/10204,
GL22/2171,Image4/32,Render28/256542 =746 cases /1,770,216 assertions. 18 inspector
CTest controls pass; final tested Mdl controls1/296,2/384,4/5901,1/72 pass. Eleven native
Windows and 48 stock CSS BSP20/Momentum BSP25 geometry pipelines pass;24ownedinputs
unchanged/scratch removed. Strict math/geometry objects+old three compile policies
exact A578/A574; fresh same-source unaudited10pass/scratch removed. Not engine/physics/
portable formal-FP certification. LSP still has existing style findings, not tidy-clean.

Performance: all 15 runs and adverse evidence retained. Each run1000publicvalidateCalls
at6/26/98faces,3547exactnative/live/original-byte assertions, identical WHOLE testfile.
Order old3,new3,new-repeat3,predeclared old-reversal3,new-final3. First new batch slower;
unchanged clone/set cost control also variable. Old raw A578/candidate restoration
hashes verified; no alternate binary backup. Combined6old/9new medians(ms):117.3775
->106.51,505.7495->471.687,1982.565->1785.41;9.26/6.74/9.94%lower. Batch variability
remains substantial. Not paired/randomized/statistically certified, guaranteed whole-
path benefit or isolated formatter timing/allocation instrumentation. No FPS/editor
latency/drag/save/startup/all-phase/universal/engine gain claim. No semantic testfailure.

**Installed checks pass.** Guarded single-normal update starts from closed raw-byte
exact A578 manifest, using proven canonical Windows diff/index/regular-tree/no-config/
self-excluded receipt/product/shortcut/Qt-PATH/exclusive-log/owned-PDB procedure.
Existing save_receipts helper and normal-payload binding retained; no packaging failure.
Exact installed strict checker/system-only PATH passes the unchanged owned Drawn/Create
UV-locked power-2 sealed room. Owned normal GUI profile/open/viewport action/close
passes exit 0, load 7.67s (smoke evidence, not latency), no forced stop; owned input and
payload hashes unchanged during controls. Only then exact nine-file metadata closure:
four docs plus README/patch/manifests/receipts; fifth Quickstart already final. Allowlist
computed BEFORE copy; 1,975 code paths, eight tested binaries, two products, strict
objects and plain shortcut frozen. Sourcepatch reverse-apply, all 214 source SHA and
self-excluded payload hashes verified; process census 0. No new worktree/backup/version/
staging/release copy, original/user-config mutation, commit or push; SDK scratch removed,
no new failed filesystem fixture leaves. Whole roadmap remains open.

Evidence C:/HammerDream/SourceBroom-build-checks/native-plane-format/: baseline-source,
baseline-profiler-epoch/baseline-binary-epoch/frozen-epoch/implementation-epoch.json,
implementation-vs-baseline.diff,preservation-audit/raw-preservation-check.json,
benchmark-summary/reversal-plan.json, ALL baseline-admission/candidate-admission/
candidate-admission-repeat/baseline-reversal/candidate-final-1..3.log,
a579-format-policy-review/a579-native-evidence-review.md,review-acceptance.json,
validation/model-results/native-results/compiler-results/compiler-isolation-audit.json,
parent-recovery-notes.json, installed-checker.private/installed-gui.private/
expected-metadata-only-changes/wave-changes/worktree-cleanup/final-result.json.
Historical frozen pending flag is not final closure status.

## Historical A5.78 shared native attachment scan

## A5.78 frozen source/build/native/compiler and installed-normal verification

Closed A577 reverified before changes. Exactly two existing code/test paths change:
VmfScene.cpp (one lazy per-invocation optional classification, two call substitutions)
and tst_VmfScene.cpp (two new cases only). No new source paths; all 2,651 other raw
hashes exact before five docs, 2,646 after. Cumulative patch remains 214 dirty files.
A complete RAW inverse recovers old VmfScene and old test-file bytes, resolving the
second review's normalized read_text caveat. No assertion/refusal removed. Immutable
native document and finished exemption sets only; no live-permission cache or retained
state. Different topology/null-displacement call and all geometry-reference checks
remain. No registry/ID/profile/native operation, FP/Ground/CMake/header/UI change.

Two independent final source reviews ACCEPT; reviewers executed nothing and did not
approve runtime/release. Parent final ten Release targets exit 0 in 76.66s, zero MSVC
diagnostics. Latest LSP output contains existing style warnings/hints; no blanket
clang-tidy-clean claim. Eight suites: Base 23/634; Model 442/1479092; FS 33/3450;
UI 140/17795; App 53/10204; GL 22/2171; Image 4/32; Render 28/256542. Total
745 cases / 1,769,920 assertions. All 18 inspector CTest controls pass. Final tested
Mdl binary: new model 2/384, retained A577 4/5901 and opt-in construction 1/72 pass.
Eleven native Windows controls and 48 stock CSS BSP20/Momentum BSP25 geometry pipelines
pass; 24 owned SDK inputs unchanged, scratch removed. Strict math/geometry objects and
old three compile policies exact A577/A574; fresh same-source unaudited 10 controls
pass/scratch removed. Not gameplay/physics/portable formal-FP proof.

TEST-FIRST new cases pass 2/384 on old production before modification, then candidate.
Matrix: unchanged/one-material/all-material/translation, with/without vertices_plus,
two validate/apply/reparse/restore cycles, exact plane/material/original-byte checks.
Opaque last-source-side and solid property/block hazards reject even another face
alone is edited, both hypothetical and serialization paths; unchanged opaque originals
still round-trip and restoration validates. Other-side distinction is source-derived,
not separately asserted. Broader existing mesh/cache/topology/reference/provenance/
Ground tests unchanged and executed. No scan-count, injected allocation/mid-scan
failure, exact-message or exhaustive high-face/cache/created-mesh permutation proof.

Identical FULL test-file hash in baseline/candidate. Three serial runs of 1,000 public
native validateContents calls per 6/26/98-face grid fixture, old clone/replace timing
control and all 3,547 native side/plane/original-byte/live-brush assertions retained.
Medians ms: 122.946 -> 121.556, 611.664 -> 501.701, 3497.6 -> 1912.3; reductions
1.13 / 17.98 / 45.33%. The first 6-face baseline 197.63ms outlier is retained.
Not paired/randomized/statistically certified or isolated classifier timing. No FPS,
editor drag/save/startup/all-phase/universal/engine latency improvement claim.

No semantic/new-test failure. Retained parent preparation failures: exact edit match
changed no files; review artifact CP1252 decoding corrected with explicit UTF-8 and
partial-copy SHA verification; raw CRLF marker mismatch corrected using byte markers,
without normalizing source. Neither failure touched runtime/normal/config or changed
production behavior. Existing style findings not swept into this bounded patch.

**Installed controls pass.** Guarded in-place update starts from closed raw-byte exact
A577 normal; initial wrong core.autocrlf=false preflight flags prior CRLF source and
stops BEFORE install. Restore original Windows-canonical check, regular-tree/no-config,
self-excluded receipt/index-clean and Qt-PATH/exclusive-log/owned-PDB procedure; no
source rewrite or whitespace suppression. Actual product/docs/patch update succeeds,
then wrong parent source_receipt helper name stops receipt finalization. App remains
closed and products match tested SHA; stale Source receipt explicitly identified.
Recovery reruns all frozen guards, verifies shortcut/current products/214 manifest
paths, uses original save_receipts and changes ONLY Native/Source receipt files.
No second CMake install or relink; self-excluded hashes verified BEFORE installed tests.

Exact installed strict checker / system-only PATH then passes the unchanged owned
Drawn/Create UV-locked power-2 sealed room. Owned normal GUI profile/open/viewport
operation/close passes exit 0, 7.36s load (smoke, not latency), no forced stop. Owned
input/payload hashes unchanged during controls. Only then four-doc/README/patch/
manifest/receipt closure; fifth Quickstart already final. Exact nine-file metadata
allowlist computed before copying; 1,975 code paths, eight test binaries, two products,
strict objects and plain shortcut frozen. Patch reverse-apply and all 214 source/
payload hashes verified, process census 0. Other worktrees/originals/user config
unchanged; no backup/version/staging/release copy, new worktree, commit or push. New
failed regression cases created no filesystem fixture leaves; SDK scratch removed.
Whole roadmap remains open.

Evidence: C:/HammerDream/SourceBroom-build-checks/native-opaque-scan/: baseline-source,
baseline-profiler-epoch/baseline-binary-epoch/frozen-epoch/implementation-epoch.json,
implementation-vs-baseline.diff, preservation-audit/raw-preservation-check.json,
baseline-admission-1..3/candidate-admission-1..3.log, benchmark-summary.json,
a578-classification-review/a578-native-evidence-review.md, review-acceptance.json,
validation/model-results/native-results/compiler-results/compiler-isolation-audit.json,
parent-recovery-notes/partial-install-recovery.json, installed-checker.private/
installed-gui.private/expected-metadata-only-changes/wave-changes/worktree-cleanup/
final-result.json. Historical frozen epoch's pending flag is not current final status.

## Historical A5.77 native candidate construction

## A5.77 frozen source/build/native/compiler and installed-normal verification

Exactly5existing code/test paths differ from closedA5762653-file baseline: BrushNode.h/
cpp typedclone helper, VmfScene Brush hypothetical construction,2model testfiles. No new
paths/all2648others byte-exact before5docs/2643after,10wavepaths. Cumulative214-filedirty
patch is prior211+3previouslyclean existingBrushNodepaths, not new source files. Old
BrushNode testsuffix byteexact; oldScene testsuffix byteexact except explicitresolver
returntype/deleteunreachable0afterfatalFAIL. No old assertions removed. Constructor/
ordinaryclone exact; nativeguardprefix/whole downstreamnodeEdits+emit/save exact.

Helper copies candidate once, restores candidateface selection/count, cloneLinkId then
cloneAttributes. Detached/unselectednode/no extra parent/tags/transients, complete owned
facegeometry/metadata/material refs/sharednative mesh. No registry/native IDs/admission
capability/profile/edit-save/Ground/FP/CMake/FS/UI change. Hypothetical validation may
admit old/new detached copies; real registeredBrushFaceEntry denies both/admitsliveowner.
Test corrections do not conflate those roles. Source+candidate/nativebytes unchanged.

Twofresh finalindependent copy/metadata/lifetime and native-admission source reviews
ACCEPT exact5SHA; reviewers did not execute. Source-derived cache/issue/idempotentasset
request/RAII conclusions; no allocation-failure/coldresource/warmedcache injection. Parent
actual full10Release targets631.84s0/zeroMSVCdiagnostics (initialheader rebuild1079.76s0).
Eight suites Base23/634,Model440/1478708,FS33/3450,UI140/17795,App53/10204,GL22/2171,
Image4/32,Render28/256542 =743cases1769536assertions;18inspectorCTest pass. Finaltested
Mdl controls4/5901 and1/72 pass, distinct opt-in counts not extra default suite cases.
Eleven nativeWindows controls pass including currentUI/SinglePass32768/layout/materialGL/
existingnative creation/paint/rigid/ground plusA576folderparity.48stockCSSBSP20/Momentum
BSP25 geometry pipelines pass;24ownedinputs exact/scratchremoved, not physics/gameplay.
Bothstrictobjects+old3targetpolicies exactA576/A574; fresh unaudited same-source10refusals
pass/scratchremoved, no portable formalFP claim.

Baseline actualpublicadmission compiled BEFORE production changes. Final gridprofiler
file bytes identical before/after,3serialsame-machine runs/1000calls at6/26/98faces.
Legacyclone+setBrush construction remains fixed costcontrol in both binaries, admission
covers all native checks/edit preparation/emission. Public median131.905->128.818,
656.01->647.864,3745.72->3628.56ms;1.2..3.1%small/noisy, not statistically reliable
whole-path gain. Same-candidate/sideids/exactdyadicplane-point translation/originalbytes/
livebrush invariants pass. Separate samebinary5alternatingpairedrounds/2000construction
controls show49.62%/42.65%/52.09%lower componentmedian, NOT totalediting/drag/save/FPS/
startup/allphase/universal gain. Sharedimmutable displacement was never deep copied.

Newnormal3case matrix/resources/authority tests add2354assertions, focus4/5901 repeated3
passes includes publichiddenprofiler3547; hiddenpairedprofile1/72 separate. Candidate
fewer/equal/morefaces andnone/one/multi/all selections/highindex/deselectcountzero,
link/filepositions/native+sessionvisibility/lock/no node tags/node selection; face
sideids/tags/UV/surface/precision/material/sharedmesh/independentgeometry/resetmarking.
Usagecounts1->3->1, sanitizedNodeContents references cleared. Literalnative base64/
peak80 andlegacy logical+physicalbounds. Old/newdetached hypotheticals both validate,
realobserver neitherregisters; wrongtype/duplicatebinding/hidden refusal andfreshrestore.

Initialfailures preserved: trig64/126side fixture40indexedplane-point oracles at1e-9
failed while actualadmission andunchangedlive/nativebytes passed. Choose dyadicScalable
1/3+4sidefixtures, strengthen toexact==, no productiongeometry/numericalchange. Oldtest
C4702 exposed onrecompile: fatalFAIL kept, explicit->size_t anddeleteunreachablefallback
only/no suppression. Firstnewhelper tests expectednode.logicalbounds tobe base(bounds
actuallyalreadyinclude terrain80), anddetached hypotheticals torefuse; actuallegacy
contract corrected withliteralbase64/native80 andrealobserverchecks. No helper mismatch
found/no authorizer weakened. Failedexact-edit matches made no file change; alllogs/
source scope/diagnosticrecords retained. Header+dependent builds explain long duration,
not measured runtime regression. Earlier design-only acceptance precedes finalreviews.

**A5.77 installed controls pass0.** Guarded in-place single-normal update starts from
closed byteexactA576manifest. Exact installedstrictchecker/SystemPATHonly passes owned
production Drawn/Create UVlockedpower2 sealed workflow room; ownedinstalledGUI load,
profile/open/viewportaction/close passes0in7.36s(not latency benchmark), no forcedstop.
Ownedinput/payload exact duringcontrols, no product/helper/config change. Onlythen
4docs+README/patch/manifests/receipts refresh; fifthQuickstart alreadyfinal. Exactmetadata
set computed BEFOREcopy then asserted;1975code/eighttests/twoproducts/strictobjects
frozen. Sourcepatch214-file reverse-applychecked, payload receipts selfexcluded hashes
exact,2reviews stillaccepted, processcensus0. Plainshortcut unchanged, no backups/version/
staging/releasecopies/newworktrees/commit/push/originals/userconfig. No newfailed FS
fixtureleaves: newfailing cases were allinmemory; SDKscratch removed, priorworktreesexact.

Evidence: C:/HammerDream/SourceBroom-build-checks/native-candidate-clone/: frozen-epoch/
implementation-epoch/preservation-audit.json, production-vs-baseline.diff,baseline-source,
baseline-profiler-corrected-epoch/baseline-binary-epoch, benchmark-summary.json,
baseline-grid-admission-1..3/candidate-fixed-admission-1..3.log,candidate-construction-
profile.log,initial-profiler-failure/initial-helper-test-failure.json,review-acceptance/
a577-copy-lifetime-review/a577-native-admission-review,validation/model-results/native-
results/compiler-results/compiler-isolation-audit/expected-source-manifest-count.json,
installed-checker.private/installed-gui.private/expected-metadata-only-changes/
wave-changes/worktree-cleanup/final-result.json. Metadata-only closure reruns all frozen
source/test/product/control/object/registry/shortcut/normal-payload guards, no relink.
No engine/Hammer/ASan/portableformalFP/OSphysicalinput/FPS/wholeplan completion claim.

## Historical A5.76 frozen source/build/native/compiler and installed-normal verification

Exactly5existing code/test paths differ from closedA5752653-file baseline: UI material
folder indexing, prop folder preparation, local material-vector move and2additive tests.
No new source paths/all2648others byte-exact before5docs, all2643others after5docs;
10wavepaths/cumulative211-fileuncommittedpatch. Old test bodies unchanged, test source
bytes identical for baseline/candidate controls. Native Scene/authorizers/serializer/
Ground/math/geometry/CMake/headers/FS/refresh/worker API/SinglePass layout untouched.

Independent algorithm/parity/cancellation and UI/safety reviews ACCEPT exact5SHA frozen
source epoch, not execution/release approval. Parent actual full10Release targets97.11s0/
zeroMSVCdiagnostics. Eight suites Base23/634,Model437/1476354,FS33/3450,UI140/17795,
App53/10204,GL22/2171,Image4/32,Render28/256542 =740cases1767182assertions;
18inspectorCTest pass. Eleven Windows controls pass: retained10includingcurrentUI140/
17795, SinglePass32768 first/middle/last reveal/filter/resize and materialGL ordered
ALL/legacyANY layout1/6853, plus new shared-folder2/295264. Separate controls are not
additional unique suite cases. Forty-eight stockCSSBSP20/MomentumBSP25 geometry
pipelines pass;24owned sourceinputs unchanged, scratch removed. Not gameplay/physics.
Both strict objects+old3compilepolicies exactA575/A574; fresh current same-source
unauditedmacro-omission10refusals passes/scratchremoved, no portable formalFP claim.

Duplicate-ancestor admission uses no retained cache: prior chain must complete before
next material/entry, pending chains resume first across GUI yields, cancel/restart drops
whole staging. Every material still counted after enabled-collection filtering;128work
budget/limits/stops/complete publication/selection/cancel-before-take/stale intent stay.
Move transfers only locally owned pointer storage into existing by-value filter, not
manager-owned storage/material ownership. No UI/settings/context or authoring change.

Benchmark: TESTS FIRST against exactA575 production, then3production edits, same2test
SHAbytes. Three serial same-machine WindowsQt runs per binary, each2/295264 pass with
32794entries and24folders/shared depth16. Hidden-widget material index+atomic publication
baseline112.932,107.769,112.755ms (median112.755); candidate19.4334,70.7554,27.6597ms
(median27.6597),75.47% lower median in this control. Prop whole owned-query/copy/path
preparation+folder worker phase pooled9samples/3inputorders per binary:79.515->38.9551ms
median,51.01% lower. Random test-case order differs, not interleaved A/B; modest samples,
substantial candidate material spread. No painted latency/FPS/startup/allphase/statistical
universal gain; vector-copy elimination not separately timed. Default-size baseline
control2/2656 passes; final suite assertions are their actual dynamic counts, not inferred.

Expected tree independently walks every filesystem parent without shortcut; exact folder
set/unique items/parents/labels/enabled count/disabled exclusion/root/direct-parent/case/
prefix neighbors/restored selection/heartbeat/one publication/stale press/nativebytes/
undo checked. Worker every path/name/QString and index order for3permutations, once-only
take. Material sibling ordering follows unchanged construction, not new direct assertion.

Failure provenance: initial test fixture omitted MaterialManager.clear, whose setter
appends, giving32797 vs32794 then aborted; TESTONLY corrected, expected count retained.
Later all assertions pass then teardown abort3221226505. Initially suspected material
lifetime; loading collection intent before fake resources did NOT resolve it, hypothesis
not established/retracted. OwnedLLDB26672 caught abort/terminate after Qt warning unable
to remove its QSettings lock in long test-name-derived Unicode temp path; only short
new test name resolves baseline. Debugger-owned process killed, not reported as testpass.
No production lifetime repair or native/numerical suppression. All failed logs and
hypothesis/diagnostic records retained. clangd existingTB_SOURCE_PROFILE_DIR macro index
error does not occur in actual MSVC build. Transient pre-refresh clangd diagnostics
clear; three production files current LSP clean. No blind production retry.

**A5.76 installed** at `C:/HammerDream/SourceBroom`: guarded single-normal update,
unchanged plain shortcut/no backups/version/staging/releasecopies. SystemPATH-only
strictchecker0 on unchanged ownedDraw/Create input1eaf4274...; Popen-ownedGUI25404
acts on document/load7.468s/exit0/no force, input/payload exact. This is installed
open/close evidence, not installed painted/OSphysical-input latency. GUI SHA256
`4990dd56094e034389bef03977d3401840b29682d5dcb3ed62b965508467be22`;
checker `3746d90557a48e0449e37f2f25f9221959ff0bad3741c45de3356683b358de81`
is unchangedA575. Aftercontrols only4docbytes/README/patch/receipts refreshed;
Quickstart already final beforecontrols. Source1975/eighttests/twoproducts/strictobjects
stay frozen. Tenwavepaths, all2643otherbaselinebytes exact; cumulative211-filedirty
patch reverse-checks, no stage/commit/push/newworktrees/otherworktree mutation.
Five exactnewfailed long-case TestEnvironment leaves+emptyparents cleaned afterall
tests, no other fixture/original/source/normal/binary touched. Initial cleanup console
Unicode-print error and inline quoting parseerror performed no deletions; fixed private
cleanup records retain both, then scoped removal passes frozen/payload guards.
Finalcensus0/configabsent/source-worktree registrations/plainshortcut unchanged.

Evidence: C:/HammerDream/SourceBroom-build-checks/catalogue-folder-work/:
frozen-epoch/implementation-epoch/preservation-audit.json,implementation-vs-baseline.diff,
baseline-source,baseline-test-final-epoch/baseline-binary-epoch.json,benchmark-summary.json,
baseline-shared-folders-good-1..3/candidate-shared-folders-1..3.log,allfailedbaseline/
diagnosticLLDBlogs+baseline-teardown-debugger.json,review-acceptance/a576-algorithm-review/
a576-ui-safety-review,validation/native-results/compiler-results/compiler-isolation-audit.
No originals/userconfig/SDK-runtimewrites/commit/push/newworktrees/releaseZIPs, ASan/
engine/Hammer/portableformalFP/OSphysicalinput/FPS/wholeplan completion claim.

## Historical A5.75 frozen source/build/native/compiler and installed-normal verification

Exactly3existing code/test paths change from closedA5742653-file baseline: Map_SourceProps
mesh dispatch and additive VmfMap/SourcePropBrowser tests. All2650other baseline paths
byte-exact before5docs; all2645others exact afterdocs. No new source paths; old test
bodies unchanged. Cumulative211-fileuncommittedpatch,1975code/eighttestbinaries/two
products frozen. Scene/old observers/native authorizers/factory/serializer/browser/
View/FS/manager/geometry/math/CMake/globalFP/PCH/LTO unchanged.

After old successful solver, new original-only conjunction requires real original
side entry, known-original native surface, translated-original Ground binding and
complete Ground metadata. This explicitly admits known original LOADED horizontal
CONVEX native quads/currentrelativeidentitylinear+exacttypedscale/fullnativeprovenance,
including already-yawed saves/nonrectangular quads. Not historical rectangle/unscaled
proof; no native edit/save/private/generated permissions. Actual current double native
triangles/hit/whole exact footprint B/strict bounded contact/uncertainty refusal,
defaultOFF/current3D/readybounds/fullcopiedproof/absoluteoneundo remain unchanged.
Inherited hull correspondence tolerance is not universal exact-real hull identity.

Two independent final frozen-source reviews ACCEPT geometry/oracle and native/browser;
prior production-only review also accepts same unchanged production pin. Actual new
model2cases164377assertions; native current3D reopened-convex browser1/2147. Literal
native plateau64.125=>origin72.125 and interiorpeak80.125=>88.125 independently assert
all actual dyadic base/position values, far higher peak exclusion, oblique nativehit
vsdifferentbaseplane, overhang and stale alpha/offray/whole copied proof. Already-yawed
and genuine trapezoid saved inputs covered; powers2/3/4/bothUVlocks model matrix.
No GPUfloat/reconstruction/enginephysics identity or physical OS-input claim.

Final10Release targets73.44s0/zeroMSVCdiagnostics. Eight suites Base23/634,
Model437/1476354,FS33/3450,UI138/15142,App53/10204,GL22/2171,Image4/32,Render28/256542
=738cases1764529assertions;18inspector CTest pass. Ten actual native WindowsQtGL
controls pass: Create1/3998,Ground1/15980,yaw1/91,Smooth1/1347,contexts1/125,
UI138/15137,catalogue1/64,material1/6857,orientedGround1/323412,loadedConvex1/2147.
Separate native controls are not additional unique suite cases. 48stockCSS20/Momentum25
Fast original/drawn/create/paint/materialUV/rigid geometry pipelines pass; correct BSP
versions/dimensions, unchanged inputs/owned scratch removed, not gameplay/physics.
Both strict object bytes and old3targetcompilepolicies exactA574; fresh same-source
unauditedmacro-omission10refusals passes/scratchremoved. Reuses closedA574 detailed
native lowering review by exact object identity, not a new portable FP proof.

Failures retained: parent original scope erroneously requested format101 while native
editing recognizes100. Initialbuild106.2s0/oneUIlocal-source-shadow warning; initial
model12Create/paint preconditions+kind0authority failure, abort3221226505/no summary.
TESTONLY positives100 + explicit101negative/localnativeText rename; guard unchanged.
Corrected-format run again abort3221226505/no Catch failure. Isolated positive1/164220
passes; verbose negative identifies malformed alpharow5 load: MapFixture contract
requires successful loading. Test now explicitly asserts publicMap::loadMap Result
error/inputexact for kind5 (upstream refusal, not Ground branch), cache6/7 retain live
Ground refusal assertions. No production/API/loader/metadata/numerical guard change.
Corrected2/164377 pass. First UI command used modeltag/no tests/exit2; correct opt-in
native browser tag+flag passes1/2147, then full10native pass. Initial logs/source/
epoch preserved in initial-unsupported-version-fixtures; all subsequent diagnostics
and failed exact-edit match (no file change) retained. No hidden retry or suppression.

**A5.75 installed** at `C:/HammerDream/SourceBroom`. Guarded single closed normal
update, unchanged plain shortcut, no binarybackup/version/releasecopy. System-PATH-only
installed strictchecker0 on unchanged ownedDraw/Create room1eaf4274...; Popen-owned
GUI11124 acts on document/load9.047s/exit0/no force. Input/payload exact, portable owned
config parked outside install, no original/userconfig touched. Exact installed products;
Ground interaction evidence is separate nativeQtGL control, not installed OS-input/
physics. After installed controls only4docbytes/README/patch/receipts change; Quickstart
was already final before them. Source1975/eighttests/products/strictobjects stay frozen. Wave3code+5docs=8existingpaths,
all2645otherbaselinebytes exact; cumulative211-fileuncommittedpatch. Finalcensus0/
worktreeregistrations unchanged/no newworktrees/staging/commit/push.
Installed GUI SHA256 `c88d3903031f1be8a562dabcbff4cbf275ef1f20f508bdd20b4a0a6ee1c63186`;
checker `3746d90557a48e0449e37f2f25f9221959ff0bad3741c45de3356683b358de81`.
Parent private installer preflight initially guessed verification JSON schema and
raisedKeyError before any normal mutation; narrow diagnostic inspections also corrected
schema assumptions. Read actual closed installer/artifacts, bind testedcode/eighttests/
products/24SDKinputs/realpolicykeys and parent-observed fullbuild0/logSHA. All required
guards retained; closedA574payload verified exact before actual update. No source/
product/test change or failed runtime gate was bypassed. See private-adapter-preflight-
correction.json. OffscreenUI138/15142 and separatelynativeUI138/15137 are their actual
counts, not inferred by subtracting an assumed Render total. Finalmetadata exact-set
guard initially expected5changed docs; actualQuickstart unchanged, precisely9metadata
files changed/no products. Partialnormalmanifest pinned; corrected4doc expectation
and guarded metadata-only resume, no install/runtime/code rerun. Initial failure and
partial-metadata-closure.json retained.

Evidence: C:/HammerDream/SourceBroom-build-checks/known-original-convex-ground/:
frozen-epoch/preservation-audit/implementation-epoch, implementation-vs-baseline.diff,
validation/native-results/compiler-results/compiler-isolation-audit.json,initial-
unsupported-version-fixtures,version100-abort-diagnosis.json, all failure/diagnostic
logs, a575-frozen-geometry-review/a575-frozen-native-review.md. No originals/userconfig/
SDK-runtimewrite/backup/releasecopy/ZIP/worktrees/staging/commit/push, ASan/engine/
Hammer/portableformalFP/FPS/latency/wholeplan completion claim.

## Historical A5.74 frozen source/build/native/compiler and installed-normal verification

Exactly4existing code/test paths change from closedA5732653-file baseline: private
Mathcpp and Math/Geometry/VmfMap tests. All2649other baseline bytes exact before5docs;
all2644other bytes exact afterdocs. No new paths. Cumulative211-fileuncommittedpatch,
1975code/eighttestbinaries/twoproducts frozen. Headers/Geometrycpp/Scene/Map/browser/
View/FS/manager/factory/serializer/authorizers/CMake/globalFP/PCH/LTO unchanged.

normalDyadic integer sign/odd53bitM/exponent representation plus divisibility proves
true exact product; quotient checks q*b=a mathematically, not roundedrecompute.
True exact minnormal/maxfinite singletons admitted, interval endpoint domain remains
normal-or-zero. Inexact values rounded to those outputs still refuse old badneighbors.
All4corners/denominator/input/environmentbeforeafter gates unchanged. Parent independent
Fraction design predicate24016syntheticattempts matches;64signvariants literal scalar
oracle + compiled every2046normalexponents/3mantissas/2signs. Genuinelyinexactdeterminant
(1+u)(1-u)-1=-2^-104 remains uncertified. New nativeScalar helper/algorithm notportable
formal proof; same current WindowsMSVC19.50x64 strict conditions/control assumptions.

Fresh numerical implementation reviewerACCEPT; freshgeometry reviewinitialP1BLOCK
old nativep3negative, followed explicit4thTESTpath and native-oracle followupACCEPT.
Threeoriginal reviewedSHAunchanged. Independent exact candidate/nativevertex/edgebox/
boxcornerbarycentric+polygonarea oracle17rows (notproductionSH) proves originalp3
[222230]x[190192] M3461/40, origin3781/40, area16; nearby[222229] area14sameM isEXTRA.
ActualMapnativecaseasserts every native base/sample and realauthorizer beforemain
originalray/bounds query, actualXY/literaltrue-originceil+budgetfloor after. Original
native maxwitness222,191 notnativevertex/bodycorner. Puregeometry synthetic dyadic
contacts max80.125/origin88.125; thinfixtureallnegative/minabsdet2^-42/fullarea16/
flatmax64.125. Returnedcertificate
checked, no targetchange/geometryEPS/syntheticmesh/inverse/baseplane/globalpeakfallback.
Genuine diagonal(0,0)->(10,5), x2 =>t1/5,y1 stillrefuses correlationuncertainty; separate
margincontrol proves sameM3077/40. Existing native permission/profile/defaultOFF/current
3D/actualhit/fullcopiedproof/absoluteoneundo unchanged. Not alreadyrotatedloadedbaseline.

Final10Release targets138.47s0/zeroMSVCdiagnostics. Eight suites Base23/634,
Model435/1311977,FS33/3450,UI137/15137,App53/10204,GL22/2171,Image4/32,Render28/256542
=735cases/1600147assertions;18inspector CTest pass. Focused Math1/74294+Geometry6/1502.
NineactualnativeQtGL controls pass: Create1/3998,Ground1/15980,yaw1/91,Smooth1/1347,
contexts1/125,UI137/15139,catalogue1/64,material1/6857,orientedGround1/323412. Actual
current3D/browser/pointer/readybounds/Place/UndoRedo, NOT OSphysicalinput/FPS/latency.
Separate native controls are NOT extra unique cases. 48stockCSS20/Momentum25 Fast
original/drawn/paint/materialUV/rigid geometrypipelines pass; inputsexact/ownedSDKscratch
removed. CorrectBSPversions/displacementdimensions verified, NOT enginephysics/gameplay.

Actual new strict Mathobj AMD64COFF inspected integernormaldecode/nonnullhiddenM/
ISAguardTZCNTorBSF/nonzeroodd/sign/exponents/all3engagement beforeuint64DIV/zeroRDX/
quotient+remainder; no helperFParithmetic. ScalarMULSD/DIVSD argorder+old widenfallback,
evaluate andTwoSum CSR+fegetround beforeafter;6independent ADD/SUB/SUB/SUB/SUB/ADD.
No FMA/reciprocal/x87arithmetic/controlwrites; systemUCRTexact, old3targetcompilepolicies
and Mathsourceitem exact. Geometryobj SHA rawexactA573; Mathobj intentionallynew.
Same current MSVC/source with auditedmacroOMITTED10refusalchecks pass/scratchremoved;
NOT actual othercompiler/platform execution. No global permission/FPpolicy change.

Failuresretained: initialMathbuild25.19s0/Math74287pass; firstGeometry6cases3failed/
6obsolete negativeassertions1454pass/1460total. Targetedthinsignfailed nothugeorigin.
ParentTESTONLYindependentoracle repairs + real rationalrefusal, secondbuild16.41s0.
PreflightfullModel435/434pass1fail,1311967assertions2fail391.89s; freshreviewP1BLOCK
oldnativep3negative. ExplicitfourthTESTpath fixesoriginaltarget+extranearby. First
amendbuild55.61s0/oneC4702oldreturnafterFAIL; native1/2538pass precededone-linecleanup.
FatalFAILexplicitnoreturn verified; removeonlyunreachablefallbackreturn/no suppression.
Finalgates above are subsequentepoch; earlierfailedlogs/reportsremain valid, notpasses.
Firstnativeattempt first4passed thencontext1/78(77passed) failedQImage.save because
parent-ownedasset-final-frames didnotexist. ExistingPNGcaptures+nonnullredGLimage
provedcodec/renderokay. Archiveinitial5logs/results; createONLYownedfolder and resume
remaining5controls SAMEfrozenbinary/source. No production/test/expectation change.
ParentinitialprivateNativefilelookup/onehelperexactedit mismatch corrected by direct
read; not production failures, noRootpermissions/numerical guards suppressed.

**A5.74 installed** at `C:/HammerDream/SourceBroom`. Guarded single closed normal
update, unchanged plain shortcut, no binarybackup/version/releasecopy. System-PATH-only
installed strictchecker0 on unchanged ownedDraw/Create room1eaf4274...; Popen-owned
GUI1372 acts on document/load7.531s/exit0/no force. Ownedinput/payload exact, portable
ownedconfig parked outsideinstall, no userconfig/original touched. These are exact
frozen products; actual Ground interaction evidence is the separate preinstall native
QtGLcontrol, not installedOSinput/physics. Metadata-only5docs/patch/receipts closure
preserves1975code/eighttests/twoproducts/strictobjects. Wave4code+5docs=9existingpaths,
all2644otherbaselinebytes exact; cumulative211-fileuncommittedpatch. Finalcensus0/
worktreeregistrations unchanged/no newworktrees/staging/commit/push.
InstalledGUI SHA256 `1ba6918e7bc3f78857da9f9c19006ad08eb17e45edb78b31ea751253859f7099`;
checker `6c539f48bc7e336bd061874fba1c4d30342c788151fdbd7e63bf5f282849ec85`.
Source/runtime evidence C:/HammerDream/SourceBroom-build-checks/exact-ground-arithmetic/:
validation/native-results/compiler-results/compiler-isolation-audit.json,17rowgeometry-
exact-oracle-audit,64multiplicative-oracles/cpp-literal-audit,candidate-design-audit,
four-path-preservation/diff/epoch, TEST-SCOPE-AMENDMENT,initial-three-path-review-*,
four-path-integration-followup, initial-native-missing-output-dir, all failedlogs.
No original/userconfig/SDK-runtimewrite/backup/releasecopy/ZIP/worktrees/staging/commit/
push, ASan/engine/Hammer/portableformalFP/wholeplan completion claim.

## Historical A5.73 bounded native world-Z Ground

## A5.73 frozen integration and installed-normal verification

Exactly seven existing code/test paths changed from closedA572 baseline2653/1975:
3production (Sceneheader/two new const observations+Map mesh dispatcher/bounded adapter)
and4test files (explicit parent seventh inspector-oracle amendment). All2646other
original paths untouched before docs; all82 old Scene groups+Map metadata/flat/
heightfield/clipper/Place bodies exact; production browser/View/FS/manager/all math/
geometry/CMake/native authorizers/state/origins/IDs/budgets/history/factory/serializer
unchanged. Fresh recovered production3SHA never changed during test repairs.
Two independent fresh follow-ups accept exact seven-SHA epoch/no issues. Reviewers
read only; all execution evidence below is parent actual, not reviewer execution.

Final10Release targets40.39s0/zero final MSVC diagnostics. Eight suites Base23/634,
Model435/1238075,FS33/3450,UI137/15139,App53/10204,GL22/2171,Image4/32,Render28/256542
=735cases/1526247assertions;18inspector CTest pass. Actual new[SourcePropWorldZGround]
5cases/1025426assertions344.44s; repaired old inspector1/3614. Nine actual native
Qt/GL controls pass: UI137/15138,Create1/3998,Ground1/15980,yaw1/91,Smooth1/1347,
contexts1/125,catalogue1/64,materialGL1/6857,orientedGround1/323412. The last explicit
case/flag uses real MapWindow/MapView3D/current local pointer/ready model/browser
Place across loaded-original/originalCreate/actualDrawCreate, powers2..4/bothUVlocks/
37.25and-23.5deg/paintUV/FGDabsolute/currentyaw/view/model/context staleness/UndoRedo.
Standalone719.64s then repeated final9controls; not FPS, OSinput or whole-editor latency.
Separate native controls are NOT extra unique cases. 48stock CSS20/Momentum25 Fast
geometry pipelines pass; inputs exact/scratch removed. Not physics/gameplay/engine.
1975code/eight test binaries/two products and unchanged A572 strict Math+Geometry
objects frozen. Old3target CL policies exact. No global FP/control/native permission.

Actual geometry/native authority independently checked: all native dyadic vertices
asserted before publicMap queries; original power3[222230]x[190192] uncertainty stays
refusal, positive RayX225.5/local+-3.5 givesEXACT[222229], sameM3461/40. Powers2/4
M3653/40,3077/40; actual edge maximum not vertex/corner. Literal originceil/budgetfloor
match archived independent exact Fraction SH. Native roundedRz/plateau/interiorpeak/
oblique actual-hit/full copied proof different despite scalar unchanged pass. Genuine
AABB-inside/quad-outside negative explicitly checked, and sibling damage preserves
selected top plane points/vertices while moving lower hull. Obstructor proven nearest
actualpick withray ABOVEhull. Cardinal square ambiguity retains refusal; independently
specified8x3 target tests contact/alpha/offfoot/offset staleness, not production retry.
No invented mesh/inverse/projection/outwardtargetEPS/globalpeak/legacyfallback.
New native observations require originallyaxis/up immutable reference+exact stored
in-plane structure/typedscale/fullhull/rows and passed live address/parent. Original
loaded already-rotated reference out of scope. Native proper-rigid tolerance is not
exact real rigidity. Nonaffine/nonfinite stored-frame observer branches cannot be
installed through public APIs; upstream rejection/invariant evidence is explicit,
not fabricated defensive-branch coverage. No new native authoring/save permission.

Failures preserved: originalworker timedout1800000ms/partial6paths saved/no fallback,
operatorapprovedsame-session retry60minutes. Initialsource2reviewsBLOCK test fixtures;
firstMSVCbuild510.49s0/one localshadowwarning, focused5cases3failed183assertions
(1042524total):144obstructor rayINSIDEhull/36cardinal square ties/2knownp3ties/1missing
version100. Test-onlyrepairs retain explicit refusals/version101/sibling/AABB/nearest
pick; second36offfoot failures fixed by consistent8x3 PROBEINPUT, no production change.
Firstnative36nullwidget failures corrected existing productionwidget names; no UI
bypass. Fullsuite oldinspector eight obsolete90deg Ground negatives corrected via
explicit7thTESTscope and independent actualpeak-inside8x3 oracle; initial overbroad
squarepositive fourrefusals also retained. Final source/core never weakened.
Parent repeated private edge-audit string/name lookup errors corrected by directread,
no code/oraclevalues changed. Initial epochs/reports/logs remain, notretroactivepasses.

**A5.73 installed** at `C:/HammerDream/SourceBroom`. GUI SHA256
`8cbdb91c2da3ce9db0df03fe6c8bc0254f7639f66129a2b5205c407e9c149fdb`; checker
`1a4581cebf8c6ad1a85bdfea618ac8e2f712e8491cf1341c39d28165ca4192cb`.
System-PATH-only installed strict checker exits0 on unchanged owned Draw/Create room.
One Popen-owned normal GUI loads8.359s, acts on document, closes0 without force;
owned input/payload exact/shortcut unchanged/config parked outside install. No user
config or originals touched. Installed binaries are the exact tested products; actual
rotated-browser interaction evidence is the separate preinstall native QtGL control.
Metadata-only5source docs/patch/receipt closure preserves1975code/eighttests/two
products/strictobjects; cumulative211-fileuncommittedpatch includesallnewmath/geometry
files. This wave7code+5docs=12existingpaths/no new paths; allother2641baselinepaths
exact. No binarybackup/version/release/ZIP/worktrees/staging/commit/push/SDK-runtime
writes. Whole plan remains open; no physics/whole-editor performance claim.
Artifacts C:/HammerDream/SourceBroom-build-checks/oriented-ground-integration/:
validation/native-results/compiler-results/compiler-isolation-audit.json,
parent-native-edge-oracle-audit.json, integration-inventory/vs-baseline/preservation,
parent-test-repair.diff, botha573-repaired-*-followup.md, initial-recovered-*+failed
logs, timeout-*+receipt, final-result.json after installed metadata closure.
No universal FP/ASan/physics/OSinput/FPS/nonblocking/wholeplan completion claim.

## Historical A5.72 private geometry kernel, NOT installed

## A5.72 frozen source-kernel verification; no editor integration

New separate private actual-native geometry kernel and test, two additive CMake
changes. Inventory2650->2653,2648original paths byte-exact before metadata docs;
ALL old C++/headers/math primitives/Scene/MapProps/solvers/clipper/metadata/place/
factory/serializer/browser/FS/native authorizers unchanged. No production caller,
new native permission or state. Normal install remains CLOSED A5.71 and its complete
payload is unchanged. No A5.72 install/open-control/feature claim; rotations REFUSE.

Actual focused repaired Mdl build17.09s0/zeroMSVCdiagnostics;6kernelcases/1460assertions
and unchanged foundation1/444 pass. Ten top-level Release targets+math object build
81.64s0/zero final MSVCdiagnostics. Eight suites Base23/634,Model430/212647,FS33/3450,
UI136/15019,App53/10204,GL22/2171,Image4/32,Render28/256542 =729cases/500699assertions,
plus18inspector CTest. Native8 controls all pass: Create1/3878,Ground1/15980,yaw1/91,
Smooth1/1347,contexts1/125,UI136/15016,catalogue1/64,materialGL1/6857. Separate controls
are not extra unique cases. 48stock CSS20/Momentum25 geometry workflows pass, owned
scratch removed/inputs exact. No physics, physical-input, FPS or allphase latency claim.
1975code/eight test binaries/two build products/new Geometry.obj remain frozen.

Actual singleton native grid topology/winding+simple perimeter+all target inward
halfplanes establish actual coverage, not ideal rectangle/AABB/centre-only. Exact
translated XY footprint B, two checked48-occurrence interval clip buffers, certified
membership/true point witnesses/line contacts, genuine global clipped-height upper,
checkedTwoSumceil-origin and exact-bottom floor, interval-width+roundinggap <=2^-20
native Source units/worldfit. No EPS/outwardtarget shell/falsecandidate/globalpeak/
legacy fallback. Recorded strict current WindowsMSVCx64 only; unsupported stubs refuse.
No async FP-mode mutation during query is an assumption, not proved by pre/post reads.

Initial candidate MSVCbuild34.27s0 but6tests5pass1fail/1417assertions1415pass2fail.
Power3 at xmax230 gives exact clipped(230,190) whose Y interval straddles later plane:
[189.99999999999997,190.00000000000003]. Correct conservative refusal, not kernel bug.
Retained original refusal both translations; new xmax229/localmax3 positive keeps
same true global3461/40 maximum. Powers2/4 original positives retained3653/40,3077/40.
Parent independent8Fraction exact SH rows recompute all candidates/ceilheight/origin/
floorbudget; max222191 is neither a source vertex nor footprint corner. Bit/integer
checker validates returned excess certificate independently, not rounded subtraction.
Actual public native37.25/-23.5deg painted plateau grid positives all3powers. Initial
P2 off-footprint/near-degeneracy/crossing/overflow fixture names were misleading;
repaired one-file tests plus scoped TESTONLYMXCSR RAII, exact independent predicate
witnesses show intended gates reached. ALL production kernel bytes unchanged. Two
fresh independent follow-ups accept exact epoch, original BLOCK/failure retained.

Generated oldMdlLib/test/math3target CLpolicies+oldmath compile item exact; actual
newGeometry /fp:strict /GL-/auditedmacro/PCHoff. Native AMD64COFF entry+0010 admission,
+0032solve,+0037post admission gates publishing; arithmetic delegates to unchanged
A571Math.obj. No scalar/vector add/sub/mul/div/FMA/reciprocal/FPcontrolwrites/x87
arithmetic mnemonics found in new object. Same actual Geom+MathCPPs macro absent on
currentMSVC8refusal/controlchecks pass, own scratch removed. Not real otherplatform
execution or universal formal FP certification. Parent diagnostic-copy build initially
lacked VCINCLUDE then had cmd quoting failure; fixed private developer setup. XML
math-item whitespace-tail comparison false alarm corrected (policy unchanged).
Parent fullbuild wrapper mistakenly called a Path then iterated targetspec keys;
MSB1009 retained, corrected explicit targets/serial runner then ALL final gates rerun.
No production failure suppressed, source widening, retry workaround or install change.

Artifacts C:/HammerDream/SourceBroom-build-checks/oriented-ground-kernel/: validation/
native-results/compiler-results.json, repaired-kernel.log, parent-exact-oracle-audit/
parent-negative-fixture-audit/compiler-isolation-audit/fallback-audit.json, initial-*
failed epoch+logs, parent-test-repair.diff, a572-test-repair-reviews.task-1/2.md,
final-result.json. No worktrees/staging/commit/push/ownerconfig/SDK-runtime writes/
binarybackup/version/releasecopy/ZIP. Source-only metadata closure, native-scene/
current-view/browser placement integration STILL pending; entire plan remains open.

## Historical A5.71 frozen runtime verification

Ten Release top-level targets plus the new private math object build with zero
final MSVC warnings/errors. Eight suites:Base23/634,Model424/211187,FS33/3450,
UI136/15019,App53/10204,GL22/2171,Image4/32,Render28/256542 = **723 cases /
499239 assertions**, plus18inspector CTest. Native Windows controls all pass:
Create1/3878,Ground1/15980,yaw1/91,Smooth1/1347,contexts1/125,fullUI136/15019,
catalogue1/64,materialGL1/6857. Separate controls are not extra unique cases.
1972code/eight test/two product hashes and strict math object are frozen.

A571 is FOUNDATION ONLY: three new private math/header/test files, two additive
CMake insertions. Inventory2647->2650;2645 original paths byte-identical before
metadata docs. All existing C++/headers including Scene/SourceDispl/MapProps/old
solvers/embedded clipper/metadata/place/native validators/factory/serializer/browser/
FS/manager remain byte-identical. No production caller, retained state or feature
permission. Ground rotations STILL REFUSE. Coverage/height kernel/observers/caller
are not implemented. Exact footprintB/2^-20 Source-unit excess are later design limits.

New one-source OBJECT target has local strict FP/non-LTO, IPO/unity/PCH disabled,
exact WindowsMSVC19.50.35725.0 x64 admission, unsupported refusal stubs. Runtime entry
and exit read only current-thread controls: nearest/FTZ-DAZclear/all traps masked;
sticky flags may change. Explicit no asynchronous FP-mode mutation assumption.
Normal-or-zero finite ordered interval endpoints, overflow/underflow/subnormal/
invalid-corner/zero-denominator refusal, checked six-op TwoSum, exact-sum certificates
and bit-neighbor bounds. No clamp/geometry EPS/unproved rounded equality/cached state.

Two independent source reviews find no issues, accept source CONDITIONALLY, not
execution or integration. Parent focused actual same-production case1/444 passes,
including six safe altered MXCSR modes restored before Catch reporting. Independent
Python Fraction recomputation verifies30 exact floor/ceil/outer-bound fixtures and
11TwoSum sum/residual decompositions (not a second C++ arithmetic implementation).
Actual compile tlog contains /fp:strict /GL- and audited definition. Generated old
model/test ClCompile policy is byte-exact. Native AMD64 COFF disassembly verifies
separate addsd/subsd/subsd/subsd/subsd/addsd, ordinary mulsd/divsd, pre/post guards;
no FMA, reciprocal approximation, control-write or x87 arithmetic mnemonics found.
Recorded API-set fegetround import/system UCRT implementation uses stmxcsr/integer
masks/branches/returns, no control writes. DLL/object hashes retained. This is bounded
recorded-toolchain evidence, NOT universal formal FP proof or portable certification.

Parent compiles the SAME CPP with audited macro absent:10unsupported-entry checks
pass on currentMSVC; owned private build scratch removed. No claim of real Linux/
clang/other compiler execution. Initial parent audit incorrectly looked for raw
/fp:strict in generated XML, where MSBuild uses FloatingPointModel=Strict; corrected
to inspect XML property PLUS actual compiler tlog, no source change. A speculative
header edit oldText did not exist; atomic tool made no change, direct read confirms
plain structs already have no inline comparisons. No primitive/source regression
was hidden. Older scout design blockers are reconciled for foundation ONLY, not
oriented Ground. Full failures/epochs: oriented-ground-workflow/FAILED-ATTEMPTS.md.

48stock CSS20/Momentum25 original+Drawn/paint/materialUV-rigid powers2..4/both workflow
UVlocks Fast pipelines retain exact native BSP dimensions25/81/289 vertices and
32/128/512 triangles; inputs unchanged/owned scratch removed. NOT Ground physics.
No SDK/runtime writes/engine-Hammer launch/ASan/physical-input/gameplay/custom-assets/
whole-editor latency/allphase-nonblocking/whole-plan claim. No new worktrees/staging/
commit/push/binarybackup/version/releasecopy/ZIP. Exact old features remain bounded.

**A5.71 installed** at `C:/HammerDream/SourceBroom`. Exact GUI SHA256
`620d0a3fd01542c151f4dab14f575165e9ccbc0a18fae86afd2c9f72687a29a4`; checker
`89116d2a4c16909cd82356d7d155e3b080b78cb77c4b234dc8121f94ff91b6d0`.
System-PATH-only strict installed checker exits0 on the unchanged owned workflow VMF.
One Popen-owned normal GUI loads in6.953s, acts on document, closes0 without force;
inputs/payload exact, portable owned config parked outside install, shortcut unchanged.
Metadata-only docs/source patch/receipt closure keeps1972 code/eight tests/two products/
mathobject frozen, includes all3new source paths in the cumulative208-file patch.
No new worktrees/other registrations touched/staging/commit/push or binarybackup/
version/releasecopy/ZIP. Foundation only; Ground rotation remains unsupported.
Artifacts: C:/HammerDream/SourceBroom-build-checks/oriented-ground-workflow/.

## A5.70 frozen runtime verification

Ten Release targets build with zero final MSVC warnings/errors. Eight complete
suites:Base23/634,Model423/210743,FS33/3450,UI136/15019,App53/10204,GL22/2171,
Image4/32,Render28/256542 = **722 cases /498795 assertions**, plus18inspector
CTest. Eight nativeWindows controls: Create1/3878,Ground1/15980,yaw1/91,Smooth1/1347,
assetcontexts1/125,fullUI136/15019,completecatalogue1/64,actualGLmaterial1/6857.
Separate controls are not extra unique cases. Source1969/eight tests/two product
hashes frozen. Three existing source files change versus2647 A5.69 baseline; no
new/deleted source paths. One production file only: MaterialBrowserView.cpp.

Invocation-local owned query terms eliminate up toN repeated splits per actual
filterMaterials pass, with exact legacy ANY/space-only vsSource ALL/space-tab-CR-LF,
escaped separators/case/folder boundaries/empty/noop/selection/intent semantics.
Private helper body equals old matcher except removed split declaration. Public
header and all other view/sort/render/layout/interaction bodies exact. No cache,
worker/state/epoch/permission or mount/FGD/compiler/picker changes. SourcePropBrowser
is ENTIRELY byte-identical A5.69; all native Ground/create/save paths unchanged.

Native GL515-material layout/filter parity uses independently specified token/name
expectations and full ordered CellView layout traversal, current selection/stale
Apply/Use replay/document/history purity. Native32768 metadata paths use the actual
production prop browser and complete-model reset/no prefix insertion; first/middle/
last reveal, resize, independent folder/name/zero-result filtering, cancel/hide/
reopen/old index/four disabled stale action replays/document purity. Metadata paths
do not gain ready-model permission; existing real ready-model native controls stay.

The proposed prop QListView Batched128 candidate is **REJECTED**. Initial focused
UI build58s/zeroMSVCdiagnostics/prop8/414+material11/353 pass; preliminary realGL
material1/6857 pass. Native Batched row reveal FAIL1/22/1 after10s, reproduced with
failure diagnostics: row16384 selected/path correct butscroll0/32757, recttop491520,
viewportheight354. Same-view TESTONLY SinglePass override PASS1/66; native source
policy restored entirely, no retries/timeout/guard weakening. Final native current
SinglePass1/64 pass, report32768 rows/firstvisible3ms/lastreveal6ms/publicsettled40ms/
resize44ms/3postreset timer ticks/filter+independentoracle9ms/resetreturn3ms. Host-
specific public observations, fixed order/prior observer costs excluded; visualRect/
scrollTo may force work. NOT internal Qt completion, painted FPS or isolated latency.

Initial source-review workflow interrupted by steering; parent reports/stops lane,
captures exact partialdiff, tool's same-way recovered reviewer completes conditional
native-blocked report (not acceptance). Fresh post-rejection independent review finds
no issues and conditionally accepts exact current source; parent executes all final
gates afterward. No interactive/CLI fallback. Parent diagnostic wrapper erroneously
expected CompletedProcess rather than int AFTER recording native failure; Catch2
logical&& needed parentheses in test-only baseline flag; both failures retained and
corrected. Temporary flag/override/variantloop removed before final gates. Worker
inline edit SyntaxError and intermediate reconstruction were reported, not passes.
Artifacts: C:/HammerDream/SourceBroom-build-checks/catalogue-publication-workflow/.

48stock CSS20/Momentum25 original+Drawn/paint/materialUV-rigid power2..4/both UVlock
Fast geometry pipelines pass, exact BSP displacement dimensions25/81/289 vertices,
32/128/512 triangles; inputs unchanged/owned scratch removed. NOT Ground physics.
No SDK/runtime writes/engine-Hammer launch/ASan/physical-input/custom-assets/gameplay/
whole-editor latency/whole-plan claim. Root reload/resources/full scans/sorts/font
measurement/GLlayout/reset cleanup/joins/OS latency remain blocking or unmeasured.

**A5.70 installed** at `C:/HammerDream/SourceBroom`. Exact GUI SHA256
`6a986a30bdcb3ed28c6100f3dd4d5618417ef1e8a4b2b789cb1142f6da48756d`; unchanged checker
`41a6943242cd0f02011728ff27c29f8695cd13a71c883898e9cb147148600f1d`.
System-PATH-only installed strict checker exits0 on unchanged owned workflow VMF.
One Popen-owned normal GUI loads in7.187s, acts on document and exits0 without force;
inputs/payload exact, owned portable config parked outside install, shortcut unchanged.
Metadata-only docs/source patch/receipts closure preserves all1969 code/eight tests/
two product hashes. No new worktrees/other registrations touched/staging/commit/push
or binarybackup/version/releasecopy/ZIP. A5.69 Ground features/bounds unchanged.

## A5.69 frozen runtime verification

Ten Release targets build without final MSVC warnings/errors. Eight complete suites:
Base23/634, Model423/210743, FS33/3450, UI134/14938, App53/10204, GL22/2171,
Image4/32, Render28/256542 = **720 cases /498714 assertions**. All18 inspector
CTest pass. NativeWindowsUI134/14938; Create1/3878, Ground1/15980, yaw1/91,
Smooth1/1347 and isolatedcontexts1/125 pass. Separate controls are not extra unique
cases. Exact1969 code/eight test/two product hashes frozen. Eight approved existing
source files change versus2647-file A5.68 baseline; no new/deleted source paths.

Fresh actual Draw supports flat Ground before Create/reopen, only on the unchanged
captured full mesh-free native hull. Loaded original native single displacement
supports native paint/materialUV/pure translation before Ground with explicit real
original entry/full side/owner/row-cache-opaque-reference proof, exact typed scale
and identity-linear relative frame plus whole original/current hull correspondence.
Original metadata remains mandatory and native bindings never index document rows.
No preservation-only authority, frame inference, new registry/IDs/budget/history or
retained material refs. ALL old Scene bytes remain exact except one77-line insertion;
SourceDisplacement, pure solvers/clipper/metadata, original-flat fallback and placement
are byte-identical. No new authoring/native serializer/global guard permission.

Public powers2..4/both UV locks/plain+native cache layouts cover native peaks,
materialUV/paint/alpha/repeated integer+binary-fractional translations, exact bytes/
ordinary history and full copied mesh freshness. Loaded fixed ray over plateau64
keeps distance192/position32,32,72 afterXY1,-1 while copied mesh/support changes;
off-footprint paint/alpha also invalidates full proof without changing placement.
Native fresh Draw flat64.0005 ->absolute72.0005; truly loaded fixture has mesh
BEFORE any Create, native painted80.1255 +7.125 ->87.2505 ->absolute95.2505 for
modelbottom-8. Actual current3Dlocalray/ready model/browser/nonzero FGD default/
defaultOFF/atomic Place UndoRedo pass. Closer known Draw flat is valid support at
absolute168; old terrain proof stays stale. GenericAdd and actual Draw beyond its
4096-material-name retention cap remain nearest obstructions, never looked through.
Strict private-created observers remain negative on loaded/mesh-free states.

Both initial independent source reviews block THREE test-contract defects: outside-
row comment was not foreign provenance; zero-mesh Draw and exact native Create Undo
still expected refusal. Parent reproduces model13/16251:2cases/3assertfailures and
Create1/3458:6assertfailures. Repair changes ONLY tests, not production: quoted-row
whitespace/equal geometry/explicit editsFrom refusal, independent Flat positions40
and72/binding/noMesh, plus successful-but-unretained actual Draw cap regression.
Both follow-up reviews accept at source level. Initial cap-test build failed on a
nonexistent material accessor and Undo pointer/string comparison; corrected direct
accessor/checked dereference, subsequent focused build zeroMSVCdiagnostics and
model13/16378 +Create1/3494 pass before ALL final gates. A no-match diagnostic filter
ran zero tests and is not counted. Latest LSP also exposes existing tidy warnings;
compiler/runtime gates, not truncated LSP lists, establish final build acceptance.
All initial blocked reports/logs retained under known-surface-ground-workflow/.

48 actual stock CSS20/Momentum25 Fast pipelines retain original+Drawn Create/paint/
materialUV-rigid powers2..4/both workflowUVlocks geometry evidence. Exact native
BSP displacement vertices25/81/289 and triangles32/128/512; inputs unchanged and
owned scratch removed. This is NOT Ground physics. No owner/proprietary input,
SDK/runtime writes, engine/Hammer launch, ASan/OS-input/custom-asset/gameplay or
whole-editor latency/whole-plan acceptance. Single MSBuild/CL_MPCount/sequential
tests. No new worktrees/staging/commit/push or binary rollback package.

**A5.69 installed** in `C:/HammerDream/SourceBroom`. Exact SourceBroom.exe SHA256
`105aaa155ddf2304103628896d2ba18a14211281398eb80cd52bbc3365565c1e`; checker
`41a6943242cd0f02011728ff27c29f8695cd13a71c883898e9cb147148600f1d`.
System-PATH-only installed strict checker exits0 on the unchanged owned Drawn/Create
workflow room. One Popen-owned normal process loads it in7.656s, acts on the document
and closes exit0 without force. Synthetic inputs/payload exact, owned portable
config parked outside install, plain shortcut unchanged. No new worktrees; all
pre-existing registrations untouched. Metadata-only source/docs/receipt closure
keeps1969 code/eight tests/two product hashes frozen. No staging/commit/push,
owner map/config or SDK/runtime write, binarybackup/version/releasecopy/ZIP.
Runtime/source/final-result.json records:
C:/HammerDream/SourceBroom-build-checks/known-surface-ground-workflow/.

Loaded support remains single original native mesh/canonical metadata/translation
only; fresh Draw flat requires exact captured hull and existing retained provenance.
Generic Add/copy/CSG/clip/vertex/foreign/alias/opaque/ref/hiddenlock/typed scale/
rotation/reflection/shear, holes/masks/power5/6/general slopes/oriented domains/
physics/normal alignment remain outside these new admissions. Some decimal moves
refuse the unchanged exact XY solver. Legacy/default/external preview-only unchanged.
Historical A5.68 loaded-move/Draw-flat refusals below are superseded only by A5.69.

## A5.68 frozen runtime verification

Ten Release targets build without final MSVC warnings/errors. Eight complete suites:
Base23/634, Model417/206896, FS33/3450, UI134/14900, App53/10204, GL22/2171,
Image4/32, Render28/256542 = **714 cases /494829 assertions**. All18 inspector
CTest pass. NativeWindowsUI134/14901; Create1/3842, Ground1/7322, yaw1/91,
Smooth1/1347 and isolatedcontexts1/125 pass. Separate runs are not extra unique
cases. Exact1969 code/eight test/two product hashes frozen; initial2647-file parent
hash inventory shows eight allowed candidate changes/no new paths, then parent
repairs ONLY two test files. Immutable baseline, exact diffs and manifests retained.

Current original/Create and actual Draw/Create now support Ground after admitted
integer/binary-fractional/repeated translations before save/reopen, powers2/3/4 and
bothUVlocks. Explicit current live member/full native side/owner/reference proof,
registered private-created canonical frame/typed-scale/hull proof, SAME side/node/
origin record and exact identity-linear relativeframe remain required. Original
metadata/opaque/cache checks composed; native binding never indexes original rows.
No-op preservation is not authority. All old Scene bytes preserved except one43-line
observer insertion; whole metadata/flat/heightfield solver/clipper region byte-exact.
No epsilon/axis/XY/conditioning/snap/serializer/globalnative permission relaxation.

Independent native geometry checks precede Ground: public translation16,-8,7.125
moves plateau80.1255->87.2505; model bottom-8 independently gives absolute95.2505.
Actual Draw/inspector/Create/controller paint/currentviewport/ray/browser ready model,
nonzero FGD default origin, defaultOFF and one atomic Place Undo/redo pass. Original
Create+8Z expects32,32,96.125. Material/ValveUV and native paint queries preserve
budgets/IDs/history; off-footprint distance/alpha invalidate full copied support.
Fixed-ray plateau test BOTH origins/all3powers/bothUVlocks checks every nativeZ64
before/after XY-only1,-1, SAME ray/hit/distance192/position32,32,72, changed copied
mesh/support and exact Undo/Redo source/proof. Stale geometry cannot pass simply
because placement maximum or pointer stayed unchanged.

Original-loaded/nonCreated movement, generic flat/copy/CSG/clip/vertex/foreign/
missing/second mesh/nativeID/alias/detached/hiddenlock/unknown ownership and all
rotation (including exact quarter-turn), reflection/shear/typedscale/nearunit remain
negative. Existing proper-rigid Create/save, nativeSDK exports, all248 retained
sample-budget records and prior metadata/malformed/hole-mask controls remain.
Current exact axisaligned solver can conservatively refuse some decimal moves;
yaw/oriented domains/slopes/lateral/fold/hole masks/power5/6/physics/normal alignment
are not inferred. Original flat/loaded strict path, legacy/externalpreview remain.

48 actual stock CSS20/Momentum25 Fast SourceBuild pipelines cover original+drawn
flat, painted and materialUV/translated/yaw90 workflow rooms, powers2/3/4/both UV
locks. Exact BSP displacement vertices25/81/289 and triangles32/128/512 checked;
inputs exact/owned scratch removed. This is unchanged geometry evidence, not Ground
physics. No user/proprietary input, SDK/runtime write, engine/Hammer launch or
physical-input/custom-assets/gameplay/ASan/whole-editor-latency/whole-plan claim.

Authority independent review accepts. Initial geometry/test review blocked an old
translated-private-original refusal oracle(P1) and unchanged-ray coverage gap(P2).
Parent corrects test to positive96.125, retaining exact Undo/hiddenlock; adds full
fixed-ray plateau regression. Repaired independent review accepts. Diagnostic UI
6/4488 has exactly one old-oracle failure; repaired focused model28/28164 andUI6/4489
pass before all broader gates rerun. Parent LSP caught a test-only nonexistent ray
method before build; explicit vector arithmetic replaces it. Parent also cleans a
foreign-face shadow and six exactly representable int-to-float UV test literals;
a final focused independent review confirms no behavior/assertion/production change.
Earlier passing gate epoch/warnings are preserved, then fresh Mdl test compilation
and every full/native/compiler gate rerun on the final snapshot, zero diagnostics.
Worker helper regex/report failures and old review/logs retained, not hidden by
permissions. Earlier passing epoch has two more UI assertions; the unchanged UI
binary also reports14901 in nativeWindows versus14900 offscreen. Case counts and
all exits stay exact; final receipt records final-run counts, not earlier totals.
A pre-install count assertion caught the stale earlier total before any normal
write. MSBuild1/CL_MPCount1/sequential tests bound host. Machine evidence:
C:/HammerDream/SourceBroom-build-checks/rigid-ground-workflow/.

**A5.68 installed** in `C:/HammerDream/SourceBroom`. Exact SourceBroom.exe SHA256
`166f36c9b4f39ea9800f136ca61b054b5728eaa9723b6be1fbe6ad4a678b6a68`; checker
`af8343b082b7ed18a93ea0d02d9fda526fd08416388491198da30fe7ee16b184`.
System-PATH-only installed strict checker exits0 on unchanged owned Drawn/Create
workflow room. One Popen-owned normal process loads it in7.531s, acts on the room
and closes exit0 without force. Synthetic inputs/payload exact, owned portable
config parked outside install, plain shortcut unchanged. No new worktrees and all
pre-existing registrations unchanged. Metadata-only source/docs/receipt closure
leaves1969 code/eight tests/two product binaries frozen. No staging/commit/push,
owner map/config or SDK/runtime write, binarybackup/version/releasecopy/ZIP.
Final record: C:/HammerDream/SourceBroom-build-checks/rigid-ground-workflow/final-result.json.

## A5.67 frozen runtime verification

Ten Release targets build without final MSVC warnings/errors. Eight complete suites:
Base23/634, Model413/200695, FS33/3450, UI134/14803, App53/10204, GL22/2171,
Image4/32, Render28/256542 = **710 cases /488531 assertions**. All18 inspector
CTest pass. Native Windows UI134/14803; Create1/3746, Ground1/2514, yaw1/91,
Smooth1/1347 and isolated-context1/125 pass. Separate runs are not extra unique
cases. Exact1969-code/eight-test/two-product hashes are frozen. Candidate8-file
source audit against immutable A5.66 baseline; parent changes one test setup only.

Actual Draw -> inspector Create powers2/3/4 -> interactive controller paint ->
Ground works before save/reload on the captured Draw base, both UV locks. Public
model tests independently check peaks56.125/56.5, all6 native target normals,
known binding vs absent original entry, material/UV positives, full mesh-value edits
outside the footprint with unchanged maxima, repeated-query budget/id/byte/history
idempotence, and exact paint/Create/selection/Draw undo/redo. Native viewport uses
actual Draw/inspector Create/native paint/last3Dlocal pointer/browser, ready mounted
synthetic model, default OFF, yaw/model and nonzero FGD origin defaults. Independent
native plateau80.1255/placed absoluteZ88.1255, unchanged terrain bytes and one atomic
Place undo/redo pass. Nearer unsupported flat Draw refuses, never looks behind it;
projection/resize and stale full-mesh paint/alpha invalidate captured support.

The new const observer freshly proves live member/full native sides/owner/reference
admission, exact immutable Draw hull and explicit registered-created canonical
frame/typed-scale proof. No-op preservation is not metadata authority. Original
entry/base/known-native/complete-table gates remain unchanged, and both paths retain
fresh content validation and unchanged full-footprint/every-triangle numeric solver.
NativeSideBinding never becomes a fabricated entry or private-row ID. Generic flat/
copy/CSG/clip/vertex/foreign/alias/nativeID/second/missing mesh/hidden/locked/nonlive,
post-Create base movement/rotation, typed scale including near-unit, or changed
nonpicked sibling hull retain refusal. Exact native undo can restore geometry;
old browser press-generation authority remains separately stale.

48 actual stock SourceBuild Fast pipelines still cover original+drawn flat, painted
and material/ValveUV+translated/yaw90 rooms, powers2/3/4/both workflow UV locks with
CSS20/Momentum25. Exact displacement vertices25/81/289 and triangles32/128/512
checked; inputs unchanged, owned scratch removed. Compiler rooms are unchanged
geometry evidence, not Ground physics. No user/proprietary input, SDK/runtime write,
engine/Hammer launch or arbitrary shader/collision/gameplay acceptance.

Independent source review and a focused scale-adversary follow-up accept. Initial
build succeeded; one new negative-test setup incorrectly required mesh-aware tiny
scale to succeed before its Ground rejection. The real transform already refused.
Parent follows existing unmanaged Scene adversary: remove only temporary mesh,
transform bare candidate, reattach uniformlyScaled typed mesh BEFORE both refusal
checks. No permission/production change, no pass-on-earlier-failure shortcut. Corrected
focused model24/21963 and UI6/4392 pass; all broader gates rerun on frozen bytes.
Logs/reviews/source manifests: C:/HammerDream/SourceBroom-build-checks/drawn-ground-workflow.
No private Map test APIs, source rebasing, new baseline/material ownership, ID/budget/
history mutation, parser/global unchanged-comparator or native-validator relaxation.

Exact captured unchanged rectangular XY Draw bases only; general current-rigid
Ground, nonrect/sloped/lateral/fold/hole/mask/power5/6, collision/physics/normal alignment,
ASan/whole-editor latency/physical-input/custom-asset/Hammer/gameplay and whole-plan
acceptance remain open. Native version/visibility/editability/refusal guards remain.

**A5.67 is installed in the normal folder**, `C:/HammerDream/SourceBroom`.
Exact SourceBroom.exe SHA256
`ec37389daa7f499b10183640e8c23fd2f2003bec597264f5b49ed0d6c2845d47`; checker
`9babad670026433898a099566244f61cad7dbecff98addcce8ce94632a315a6b`.
System-PATH-only installed strict checker exits0 on the unchanged owned Drawn/Create
workflow room. One Popen-owned normal process loads that room in7.547s, acts on it
and closes exit0 without force. Synthetic inputs/payload unchanged; owned portable
config parked outside install, plain shortcut unchanged. No new worktrees created;
all pre-existing registrations remain exact. Metadata-only closure updates source/
docs/receipts, leaving1969 tested code/eight tests/two product binaries frozen.
No owner map/config/SDK/runtime write, binary backup/version/ZIP, staging/commit/push.
Final record: C:/HammerDream/SourceBroom-build-checks/drawn-ground-workflow/final-result.json.

## A5.66 frozen runtime verification

Ten Release targets build without final MSVC warnings/errors. Eight complete suites:
Base23/634, Model410/194229, FS33/3450, UI134/13059, App53/10204, GL22/2171,
Image4/32, Render28/256542 = **707 cases /480321 assertions**. All18 inspector
CTest pass. Native Windows UI134/13059; Create1/2016 (original AND drawn branches),
Ground1/115 (flat AND heightfields), yaw1/91, Smooth1/1347, isolated-context1/125
pass. Separate executions are not extra unique cases. Exact1969 code-file/eight
test/two-product hashes and final13 implementation/test deltas are frozen privately.

Terrain tests use real Draw registration, Create powers2/3/4/both UV locks, actual
interactive distance/alpha/offset/cancel, material/ValveUV/move/rotation, complete
canonical private data, exact native append, save/reopen and explicit command-boundary
undo/redo. Generic/copy/CSG/vertex/clip/owner/alias/reference/opaque/nonlive origins
retain refusal. The248 loaded power6 retained-budget scenario and failed-first-
pre-swap refunds remain. Bound synthetic materials verify6 references, not12, then
public live-cache unbind/catalogue clear/replacement/history restoration/teardown.
This is not ASan or full async material-refresh memory instrumentation.

Ground verifies axis-aligned rectangular native powers2/3/4, either row axis/start
corner, actual alternating triangles, distance/elevation/offset Z, interior and
edge-crossing maxima over the complete enclosing FGD/model footprint, yaw/offcenter
bounds, exact domain/world fit and unsafe geometry/metadata refusals. Complete mesh
value proof rejects edits outside footprint or with unchanged maximum. Native browser/
viewport routing, view/map/ray freshness and default-OFF/legacy/external behavior
remain. Preservation-only no-op validation deliberately accepts some unknown content;
explicit independent ownership/opaque admission refuses that content as support.
Subnormal rounded-endpoint clipping either stays conservative or refuses.
Generated/newly drawn Ground still saves/reopens; no arbitrary slope, lateral fold,
unknown holes/masks, power5/6, collision/physics or normal-alignment inference.

48 actual stock SourceBuild Fast pipelines use CSS20/Momentum25 trios: original AND
Drawn flat, interactive-painted and material/ValveUV+translated/yaw90 workflow rooms,
powers2/3/4 and both workflow UV locks. Exact BSP20/25 displacement vertices25/81/289
and triangles32/128/512 are checked. Ground is tested by native controls, not these
compiler rooms. Inputs unchanged, scratch removed, tools/tests/hashes retained.
No user/proprietary input, SDK write, runtime copy, engine/Hammer launch or arbitrary
shader/physics/gameplay acceptance. Final MSBuild1/CL_MPCount1 and sequential suites
bound the16GB host; LSP style notices are separate from the clean MSVC build.

Repaired independent source reviews accept the final bounded source; initial
blocking reviews remain preserved. All pre-acceptance attempts remain in
`C:/HammerDream/SourceBroom-build-checks/native-terrain-workflow/FAILED-ATTEMPTS.md`:
missing/complete/private test APIs; selection undo/parked CSG fixture errors; true
overlay versus unrelated entity-property schema; retained Material AssetReference
lifetime; no-op native ownership admission; and subnormal clipping endpoint repair.
Final source/code manifests, complete-suite/native/compiler logs and receipts stay
in that private directory. No production native/parser/compiler guard was relaxed.
Physical input, custom assets/Hammer/gameplay, whole-editor latency and whole-plan
acceptance remain open. No commit/push is implied.

**A5.66 installed in the normal folder.** Exact SourceBroom.exe SHA256
`7067b028cfd3097adbbf4bdcfd3e83c2d81081a8d164f0aeabc75db852e50c4c`; checker
`fa8137bde68ad39efd09fa364b21a4ef040fe18720e1bbf04b88806273a8953a`.
The system-PATH-only installed strict scene/edit checker exits0 on the unchanged
owned Drawn/Create UV-locked power2 workflow room. One Popen-owned normal process
loads that room in8.344s, acts on it and closes exit0 without force. Synthetic
inputs/payload stay exact; owned portable config is parked outside the install,
plain shortcut unchanged. Both exact2647-file source-only lanes and registrations
are removed; unrelated worktrees untouched. Finalization updates source/docs/receipt
metadata only, leaving1969 tested code/eight tests/two product binaries frozen.
No binary backup/release ZIP/original map or config write/commit/push. Final record:
`C:/HammerDream/SourceBroom-build-checks/native-terrain-workflow/final-result.json`.

## A5.65 frozen runtime verification

Ten Release targets build without final MSVC warnings/errors. Eight complete suites:
Base23/634, Model403/193006, FS33/3450, UI132/10755, App53/10204, GL22/2171,
Image4/32, Render28/256542 = **698 cases /476794 assertions**. All18 inspector
CTest pass. Full native Windows UI132/10755 and Create1/894, Ground1/48, yaw1/70,
Smooth1/1347, isolated-context1/125 pass. Separate executions are not extra unique
cases. Final code/eight test/two product SHA256 hashes are frozen in private receipts.

Terrain proofs cover material/Valve UV before/after native Create, sibling face
attributes, shared translations/noncardinal/proper rotations on flat/sloped quads,
all powers2/3/4 and both UV locks, complete private rows and exact interleaved history.
Exact stored-plane/frame parity refuses tiny mesh-only/base-only movement while
real tiny shared movement remains valid. Typed near-unit scale, mirror/shear/
unmanaged deformation/topology, aliases/foreign owners/generated/group/entity/
opaque/reference cases retain guards. Real controlled Qt/GL Create->paint->material/
UV->move->yaw90->paint plus refusal/undo/redo/cancel render native frames.

Mounted material tests cover pure disk overlay/stored-case/excludes and synthetic
VPK parity, one token-aware discovery/no commit rescan, actual lazy-root loose VMT
add/remove/replaced VTF refresh, off-GUI blocked-query heartbeat/cancel, join-before-
owned-mount retirement, exception/retry, current-only complete manager replacement,
exact retained resource identities/bindings/history/native/current material on
failure, Map-owned queued-intent validity through immediate cancel/hide/destruction,
A-B-A/reopen/reconstruction, nested barriers and rejected hidden predecessor drain.
A different nonthrowing nodes-will root refresh refuses before old-manager swap;
subsequent fresh retry succeeds. No general OOM/throwing-observer guarantee.

24 actual production SourceBuild Fast pipelines use complete stock CSS20/Momentum25
trios: flat, interactive-painted and material/ValveUV+translated/yaw90-created rooms,
powers2/3/4 and both workflow UV locks. BSP20/25 displacement vertices25/81/289 and
triangles32/128/512 are checked, not only magic/version. Inputs immutable, scratch
removed, tools/test binary hashes retained. No user/proprietary inputs, SDK write,
runtime copy, engine/Hammer launch or arbitrary shader/gameplay acceptance.

Repaired independent read-only source reviews accept; parent owns execution. Every
known source review/build/fixture/dependency iteration is retained under
`C:/HammerDream/SourceBroom-build-checks/terrain-material-workflow` and its
FAILED-ATTEMPTS.md. Key repairs: side-index vs native-ID proof, exact tiny-frame
parity, unchanged global equality, test pointer/complete-type/transaction oracles,
explicit test directories, canonical VPK case, live borrowed GameInfo ownership,
Windows test path/write checks and deterministic old-mount retirement instead of
assuming resource-pool filesystem destruction. Integration timestamps invalidate
changed headers, not identical copies; actual compiler CL_MPCount1 and sequential
full-suite/CTest processes bound16GB-host memory. No parser/native/compiler guard
was relaxed for a pass. Root reload/resources/Qt/OS/lock/cleanup waits and independent
physical-input/custom-asset/Hammer/gameplay/whole-editor-latency gates remain open.

**A5.65 installed in the normal folder.** Exact SourceBroom.exe SHA256
`8cedd70d75836c294504da5f43a1a1cf13a6b4ab6ad829c6d3ad73dcf389b59d` and
checker `dd935ad127a1c79df85c955b21dc89101301f2d86ac15e7438e4225361bf637a`.
The system-PATH-only strict scene/edit probe exits0. One Popen-owned normal process
loads the owned translated/UV-locked power2 workflow room in7.140s, acts on that
document and closes exit0 without force. Synthetic inputs and payload stay exact;
owned portable config is parked outside the install, plain shortcut unchanged.
Both admitted source-only lanes (2643/2647 files) and registrations are removed;
unrelated worktrees untouched. Finalization refreshes only source/docs/receipt
metadata with tested code/eight test/two product binaries frozen. No binary backup,
release copy/ZIP, original-map/config write or commit/push. Final exact record:
`C:/HammerDream/SourceBroom-build-checks/terrain-material-workflow/final-result.json`.

## A5.64 bounded verification

Ten Release targets build with no final MSVC warnings/errors. Eight full suites:
Base23/634, FS33/3450, Model395/189724, UI122/7859, App53/10204, GL22/2171,
Image4/32, Render28/256542 = **680 cases /470616 assertions**. All18 inspector
CTest cases pass. Full native Windows UI122/7859 also passes. Targeted native
controls: Create1/222, Ground1/48, yaw1/70, Smooth1/1347, isolated-context1/125.
Separate executions are not extra unique cases. Frozen code/build/test/product
hashes are retained. LSP has no errors; nonfatal brace/include/style notices remain
separate from the clean final MSVC build.

Terrain controls cover powers2/3/4, all six box faces and transformed/sloped quads,
private canonical origin/table dimensions, exact append preserving original CRLF/
editor metadata, same-session scalar and real interactive brush edits, cancellation,
separate Create/paint undo/redo, save/reopen, original-side observation, refused
foreign/generated/alias/hidden/locked/busy/invalid state and retained sample budget.
Parked creation A→undo A→failed pre-swap B→redo A preserves A's origin. Failed
first reservation refunds only with fresh proof of no swap; this is not universal
OOM/observer strong safety. Real Qt down-state/captured intent rejects direct and
queued disabled signal pairs, stale selection/power and empty transaction cycles.
Unsafe unknown roots keep their refusal; positive fixtures use recognized editor
metadata rather than weakening that native guard.

Native created-then-controller-painted powers2/3/4 change399/302/232 stride4
framebuffer samples respectively, with3060 nonbackground samples, plus exact undo/
redo and a cancelled following drag. Ground production MapWindow/View3D control
uses a real viewport-local Qt event (not OS/physical input), detects pointer/camera/
support-lock changes, places yaw90 with bottom on height64.0005 despite enabled
FGD origin16/24/32, changes347 stride4 samples with3162 nonbackground/7 swaps and
exact native history. Ground alone writes round-trip absolute origin; default
legacy translation/correction remains. Original local XY must be positive before
oblique yaw; true XY-planar bounds remain supported.2D/no/slope/wall/ceiling/
displacement/overhang support refuses with no fallback or physics/clearance claim.

Twelve production SourceBuild pipelines compile actual-created flat AND
interactively painted sealed rooms, powers2/3/4, through each complete stock CSS20/
Momentum25 trio. Every output has exact displacement vertex counts25/81/289 and
triangle counts32/128/512, not just valid BSP magic/version. All owned source hashes
stay unchanged, SDK scratch/BSPs removed, tool hashes retained. No user/proprietary
input, SDK write, runtime copy, engine or Hammer launch. This does not certify all
materials, branch/neighbor/physics behavior or gameplay.

Both repaired independent read-only source reviews accept; execution is parent-
owned. Failures retained: unsupported review output field (no child launched, one
same-tool corrected retry after source capture); late steering to an already
completed worker not assumed delivered; CRLF-only integration checker configuration;
missing forward declaration and const string_view lowercase mutation build errors;
vector component fixture assignment; helper expecting two brushes not one; unknown-
root positive fixture correctly refused; incorrect one-command modification-counter
assumption; shadowed test local. Initial SDK crash occurred because the owned shell
helper used the final document brace and put walls under trailing editor metadata.
It now uses the immutable world entry end, validates six appended WORLD solids,
preserves metadata, has a dedicated regression, and every final gate was rerun.
No production parser/native/compiler admission was relaxed to obtain passes.
Private precise evidence: `C:/HammerDream/SourceBroom-build-checks/terrain-surface-placement`,
including initial/final source reviews, hashes/patches, failed iterations, first-
proof results, all full/native/SDK logs and retained source handoffs.

**A5.64 normal installation:** updated in place at `C:/HammerDream/SourceBroom`
through the closed established CMake/receipt pipeline, unchanged plain shortcut.
Exact tested editor SHA256:
`3d324f835178141fe5bedc17a61c3d4198344cb8f687f30f677e22ed38bfb0e7`;
checker SHA256:
`bf7233e327e50d785742b67ee356db7ad16016ca9a24879747615d91a3c3599c`.
Installed strict scene/edit probe passes the owned actual-created power2 room on
system-only PATH. A Popen-owned normal window selects the named Momentum profile,
opens that room in7.843s and closes exit0 without forced stop. Input/payload hashes
stay unchanged during controls; only owned portable config is parked outside the
install. No owner window/config/user map is acted on. Later source/docs/receipt
refresh is metadata-only; exact tested binaries stay fixed. Both source-only
feature worktrees pass full2643-file expected-hash admission and are removed with
Git registrations, unrelated worktrees untouched. Final normal process census0.

This first creation scope needs save/reopen for newly generated/modified brushes
and created base/material/UV/copy/CSG work; no re-powering/repair/general topology.
Ground only supports flat original native brushes, not displacement terrain or
arbitrary slope rotation. Whole roadmap and physical-input/custom-asset/Hammer/
gameplay gates remain open. No commit/push, rollback/version/binary backup or
alternate release package.

## A5.63 bounded verification

Ten Release targets build with **no final MSVC warnings/errors**. Eight full suites:
Base23/634, FS33/3450, Model387/178666, UI117/7490, App53/10204, GL22/2171,
Image4/32, Render28/256542 = **667 cases /459189 assertions**. All18 inspector
CTest cases pass. Native Windows full UI117/7490 also passes. Separate native
controls pass Smooth GL1/1347, yaw/appearance GL1/70 and game-context GL1/117;
these are separate executions, not additional unique cases. Frozen code and test/
product binary hashes are retained. LSP reports no errors; nonfatal style/include
notices remain distinct from the clean final MSVC build.

Smooth core controls cover simultaneous native-direction projection, transformed
flat no-ops, genuine1e-9 edits near the world limit, nonuniform pinned boundaries
with original numeric spellings, opaque repeated payloads, save/reopen and exact
restoration. Sparse/partial tables and invalid settings refuse without mutation.
Positive flat click and normally committed drag retain the prior selection undo
entry, then Undo really removes that selection. Captured mode/strength, initial
Shift nonreversal, rapid stroke separation, target/map/scope freshness and cancel
remain tested. Other native tables/base/power/topology/neighbors never change.

Native Smooth trajectories paint60 processed updates plus the initial dab at
powers2/4/6, with66 frame swaps per trajectory and complete/partial-alpha fixtures.
Actual changed stride8 framebuffer samples are157/37/2 respectively;835 samples
are nonbackground, NOT changed pixels. An initial log mislabeled that835 counter;
parent corrected it, added separate changed-sample assertions and reran every
final gate. Median per-update-to-frame6.25–9.80ms on these small public fixtures is
not large-map/operator/60FPS acceptance. Exact native undo/redo/cancel passes.
Yaw turns an asymmetric real decoded model90 degrees with200 changed sampled
pixels; appearance changes107 samples, with6 frame swaps and exact native history.
Camera orbit is independent. Shared exact-cardinal bounds cover8192 world edges;
normalized plus/minus360 preserves legacy FGD behavior and original degenerate
model guards remain. Apply/Replace preserve existing native angles.

Four normal production SourceBuild controls compile owned Smooth-painted power2/4
sealed rooms to CSS BSP20 and Momentum BSP25. Each validates the actual complete
stock VBSP/VVIS/VRAD trio/output, unchanged source and scratch removal. Two power6
controls refuse before any child. No SDK write, proprietary/user map input, runtime
copy, engine or Hammer launch occurs. Compiler admission remains quoted scalars/
power2..4; editor powers5/6 remain experimental, not SDK certification.

Both independent final read-only reviewers accept the repaired scoped source;
parent owns all execution. Initial failures remain: missing test include, malformed
GL diagnostic string, invalid suffix bytes, cardinal-angle envelope rounding and
plus/minus360 FGD regression, sparse/partial-normal fixture setup and the flat
no-op test's incorrect assumption that selection creates no history. Production
native admission was never relaxed. Worker handoffs, original/final reviews,
first/final controls and precise history are retained privately at
`C:/HammerDream/SourceBroom-build-checks/smooth-prop-yaw`.

**A5.63 normal installation:** updated in place at `C:/HammerDream/SourceBroom`
through the closed established CMake/receipt pipeline; plain shortcut unchanged.
Exact tested editor SHA256:
`9ab8369eb94883859e7d1fc26a50425fd159108484a9e3910ac03658219aeb1e`;
checker SHA256:
`5381162bc73c33d91e829aa86936045762b5b799e8905d7dda92c43f035f4417`.
Installed strict scene/edit probing passes the owned Smooth-painted sealed room
on system-only PATH. A Popen-owned normal window selects the named Momentum
profile, opens that room in7.156s and closes exit0 without forced stop. Input/
payload hashes stay unchanged during both controls; only the owned portable
config is parked outside the install. No existing owner window/config/user map is
acted on. Subsequent refresh changes only source/docs/receipt metadata, not the
exact tested binaries. Both source-only feature worktrees pass full2643-file
expected-hash checks and are removed with Git registrations; unrelated worktrees
are untouched. Final normal process census0. No binary backup or release copy.

Whole roadmap and independent physical-input/custom-asset/Hammer/gameplay gates
remain open. No universal performance, physics or branch-compatibility claim.
Forced final-yaw-setter failure injection is not an executed control; ordinary
transaction rollback remains intact and preflight refusals are tested. No commits/
pushes, binary rollback/backup or alternate release package.

## A5.62 bounded verification

Ten Release targets build with **no final MSVC warnings/errors**. Eight full suites:
Base23/634, FS33/3450, Model382/174011, UI117/7463, App52/8913, GL22/2171,
Image4/32, Render28/256542 = **661 cases /453216 assertions**. All18 inspector
CTest cases pass. The full UI suite also passes native Windows:117 cases/7463
assertions. A separate native GL context-isolation control passes1 case/110
assertions. Counts describe separate executions, not additional unique test cases.
Code hashes match before final build, throughout testing and before installation.

Public synthetic CSS/TF2 contexts have colliding Patch VMT/VTF paths, different
texture pixels, gameinfo dependencies and differing source-model companion bounds.
The document defaults to its actual CSS/Momentum identity; invalid/malformed roots
and canonical aliases are controlled. External context loaders retain owned
FS/logger storage after picker destruction without a context/resource cycle.
Native selected props have all Place/Replace/Appearance actions initially enabled;
queued old presses and directly emitted external signals cannot mutate bytes,
history or invoke placement. External Read selection also refuses. Material
no-op filters preserve staged selection/intent, real changes revoke it. Existing
257-part same-document remount controls retain values/part, not action authority.

The native Windows GL control uses public64x64 RGBA textures and source models,
not metadata-only or placeholder success. Each capture requires >1024 red-dominant
pixels. The same virtual material/model paths render document red43 versus
external255; images/logs are private evidence. Test bootstrap mirrors production
GL2.1 compatibility/depth24/alpha0/MSAA4/shared contexts. A temporary diagnostic
identified missing test context sharing; it was removed exactly, production
shader code/assertions match their prior bytes, and no safety semantics changed.

Six normal production SourceBuild controls pass an owned illuminated sealed room:
Normal/Fast/Final for CSS BSP20 and Momentum BSP25. VVIS receives -fast only for
Fast; VRAD receives -fast for Fast or -final for Final. Exact bracketed argv tokens,
complete output headers, input hashes and cleanup are checked. No runtime copy,
engine/game/Hammer launch, proprietary/user map input or SDK modification occurs.
This does not certify TF2, arbitrary Tools++ versions, custom shaders/assets or
whole-map/branch acceptance. Native quoted-scalar/power2..4 admission is unchanged.

Independent final asset/compiler reviewers accept the scope/filter/family/remount
fixes. Both reviews are read-only source analysis; parent-owned execution above
supplies runtime evidence. Other games remain explicitly PREVIEW ONLY, one active
pack at a time, with separate gameinfo closures; browsing never changes document
mounts/current material/VMF/history/FGD/compiler target. Only the map's own context
can author. Global last-game fallback cannot steal profiles after an Advanced
compiler-directory override; a saved external CSS Tools++ trio remains selectable.
Classic Tools++ is not automatically offered as Momentum25/TF2-compatible.

Retained failed attempts include the asset worker's30-minute timeout and one
bounded retained-child recovery, its exact partial hashes/diff, an undeclared
shader-branch matcher build error, incorrect CMake target spelling, a synthetic
byte-cast warning, Windows long-path fixture naming, an SDK log-parser assertion,
the remount draft regression, GL sharing and a false-positive red selection-outline
pixel check. The first install script used GameInfo rather than games; its guarded
failure changed zero payload hashes or binaries, then the established CMake install
pipeline succeeded. The first owned GUI driver expected an exact profile label;
UIA exposed `Momentum Mod (experimental)`. Matching the named selectable item while
retaining owned-PID checks fixed the driver. Source-only worktree cleanup first
encountered38 checkout-EOL differences, then a Windows open-directory handle; source
files and Git registration are removed, an empty locked directory remains, and no
unidentified process was killed. Fixes retain or strengthen admission/assertions; none is a hidden
release mode, safety bypass or clean-pass replacement. Private evidence:
`C:/HammerDream/SourceBroom-build-checks/game-driven-assets` (source/final-build/
full-suite/SDK/native-GL/normal-install receipts, first failures and review outputs).
No commits/pushes, binary rollback/backup or new release package were created.

**A5.62 normal installation:** updated at `C:/HammerDream/SourceBroom` using the
established closed CMake install/receipt pipeline. The unchanged plain shortcut
still targets it. Exact tested editor SHA256 is
`275924af0273f55ef78fad44396903ac906575cc658b6288ac4172cfc38024d7`;
checker SHA256 is
`7d80ae6b4e37c75feb4ee8dd703d035f1ce760d48981999b8eb0341f11bc541b`.
Installed strict scene/edit probing passes the owned synthetic room under a
system-only PATH. A Popen-owned normal GUI selects the named Momentum profile,
opens that room in7.453s and closes with exit0, without forced stop. Input/payload
hashes remain unchanged during both controls; only the test-owned portable config
is parked outside the install. No existing owner window/config or user map is
acted on. Afterward only source/docs/receipt metadata is refreshed, not binaries.
The whole roadmap and independent physical-input/custom-asset/Hammer/gameplay
acceptance remain open in PLAN_STATUS.md. No universal latency/FPS claim follows.

## A5.61 bounded verification

Ten Release targets pass with no final MSVC diagnostics after the initial parallel
build exhausted compiler heap (C1060). Lowering build/CL concurrency, not changing
production code or admission, completed the build. Eight full suites:
Base23/634, FS33/3450, Model381/174007, UI113/6939, App52/8913, GL22/2171,
Image4/32, Render28/256542 = **656 cases /452688 assertions**.18 inspector CTest
cases pass. Native Windows case executions20/3078 include all prop controls,
ordinary brush settings and programmatic offset-render/undo/cancel trajectories.
These are not physical OS-input, independent operator or full native-suite proof.

Offset XYZ adds only weighted world-axis offsets over pre-dab positions, stages
all changes before one rebuild and retains backend applyAndSwap/native/save guards.
Complete original rows only: missing/partial/session-initialized refuse. Tests
cover powers2/4/6, finite/world bounds, partial/no-op failure, preserved other
native tables/spelling, capture of vector/radius/mode/initial Shift, stale identity,
read-only/busy/reload, exact stroke undo/redo/cancel and cross-mode history separation.
Default Distance/Alpha semantics remain. No topology/power/base/neighbor/normal
repair or automatic smoothing/sewing is inferred. Numeric initialization is separate.

The native offset control runs six61-dab trajectories (both alpha-row fixture
variants at powers2/4/6),390 frame swaps total, exact native undo/redo/cancel and
nonblank pixels479-480. Measured60-dab frame medians: power2 3.982-3.995ms,
power4 4.402-4.455ms, power6 12.327-12.399ms; maxima51.527-69.005ms miss60FPS.
These owned tiny synthetic controls are not large-map or real-shader performance.

Four offset-painted owned quoted/stock-material sealed rooms pass the unchanged
bounded production SourceBuild pipeline at powers2/4: CSS BSP20 (115796/179872B),
Momentum BSP25 (90616/97024B). Both power6 controls refuse before any compiler child.
SDKs execute only parent-owned tests; no engine/game/Hammer launch, game-map writes,
original VMF edits or compiler-policy relaxation. Inputs unchanged; scratch removed.
Static distance-provenance text belongs to the unchanged SDK control template;
this mode paints only offsets, not distances or alpha.

Folder labels are worker-prepared values, moved into a reused demand-backed model
with one reset. No per-folder addItem/string-conversion publication loop remains.
100k-folder model/reset/role/demand tests preserve all-folders/currentData/prefix
semantics, cancellation and existing lifetime/draft guards. This does NOT bound
reset observers, combo layout, filtering or old-vector cleanup. Owned8195-name
native control: constructor1ms/background ready56ms/24 filters33ms; no huge-tree
or cold arbitrary content claim. Material discovery/thumbnail costs remain separate.

Successful entity-root polygon ownership is shared only within one synchronous
visgroup observation; owner-versus-row opaque policy and all identity/geometry/
layout/save checks remain independent. Warmed observation tests invalidate one
child, preserve valid sibling authority, refuse save, restore, then validate/edit/
save/reopen; read-only preview stays refused. Source review finds no guard bypass.
One512-observation two-child microcontrol11.6294ms before/9.6107ms after is not a
statistical whole-editor result. Existing extended large-map66-69ms edits/~29ms
drags remain prior evidence, not a new speedup or60FPS claim.

Public VPK and source-generated16-entry WAD tests now request cancellation after
three cached-tree visits before the matcher runs. Cancelled-token retries error;
fresh/legacy/explicit-empty results, stored case, payload and reload agree. A
synchronous protected hook must not reenter/mutate the FS under its tree lock.
stop_possible omits optional instrumentation only; it does not select search/error
semantics. OS calls/locks/sorts remain cooperative boundaries; direct lazy blocking
schedules still lack exact runtime controls. No blanket bounded cancellation claim.

### A5.61 retained failures and delivery scope

Initial manifest-schema setup guard stopped before worktree creation. The folder
handoff script escaped incorrectly and removed baseline scratch prematurely;
recovery used parent-authorized exact originals verified against A5.60 SHA values.
Worker text patches then failed context application (including UTF-8 en-dash
corruption); byte-preserving diffs were regenerated from SHA-verified original and
changed files. New-file CRLF normalization was corrected only after CRLF-only
comparison. All20 worker source hashes matched before integration testing. Original
invalid diffs and repair evidence remain, not silent semantic reconstruction.
An early archive wildcard selected only the ordinary VPK fixture; final full FS
suite includes grouped-VPK cached-traversal controls. Compiler heap failure and
successful reduced-concurrency build logs remain. No assertions/guards were weakened.

Independent offset/folder/archive/ownership reviews find no scoped source blockers;
parent owns runtime/SDK/package validation. The exact installed checker passes
both originals and both retained CSG copies with system-only PATH. One Popen-owned
normal document opens7.453s/closes exit0, no forced stop. Inputs/payload/plain
shortcut unchanged, final normal process census0. These package/startup receipts
are not independent authoring/engine acceptance. Both A5.61 source-only temporary
worktrees and handoff scratch are removed after durable integration; unrelated
worktrees untouched. Evidence: SourceBroom-build-checks/offsets-prop-folders.
Single in-place normal installation, unchanged plain shortcut, no original writes,
commits/pushes, rollback/version trees, binary backups or release archives. Whole
roadmap and physical-input/custom-asset/Hammer/engine gates remain: PLAN_STATUS.md.

## Retained A5.60 catalogue / placement wave

## A5.60 verified joined queries, lifetime barriers and placement box

Ten Release targets build without MSVC diagnostics. Eight complete suites pass:
Base23/634, FS32/3418, Model378/164794, UI110/6678, App52/7557, GL22/2171,
Image4/32, Render28/256542: **649 cases /441826 assertions**.18 parallel inspector
CTest cases pass. Selected native Windows executions9/581 cover appearance/render,
all placement sections and catalogue/task lifecycle controls. These are bounded
controls, not a full native-suite or independent operator/custom-asset acceptance.

One catalogue jthread captures only the borrowed filesystem. Owned path/folder
preparation returns via release/acquire completion and join. Refresh bursts
coalesce; cancellation-before-consumption defeats completed success. Epoch/map
and nested content-change scopes gate complete publication. Synchronous Map and
MapDocument pre-change signals join before filesystem/root/cache/WAD replacement,
old-map destruction or logger release. Tests cover Cancel,20 refreshes, hide/show,
material rescan, game-path/map reload, document/browser destruction, worker throws,
GUI heartbeat while blocked and no native writes. A real Source lazy self-symlink
failure logs on the worker through the live document LoggingHub, leaves zero rows
and visibly fails. LoggingHub concurrent log/detach uses a thread-safe fake target;
source review confirms real Console only caches on workers and paints on its timer.

Filesystem controls cover cold lazy precheck/index cancellation and clean retry,
cache traversal, disk/archive filtering, VFS enumeration/duplicate/output merging,
stored casing/shadow results, legacy tolerant fallback versus explicit-empty-token
strict errors, and cancellation while waiting on a VFS lock emptied by unmount.
Post-blocking direct-lazy snapshot/absolute-path checks were reviewed, but their
exact blocking schedules lack runtime seams. Public archive cancellation covers
IdPak/DkPak/Zip filtering after collection; internal cached traversal is tested
separately. Public VPK/WAD mid-walk interruption is not claimed. OS calls/lock waits
must finish before cancellation is observed; sorts remain non-interruptible units.

Optional placement passes fresh selected-body frame-zero rendered surface bounds
to the viewport callback. Default FGD bounds remain unchanged. Missing/pending/
unsupported, nonfinite, point/line and out-of-envelope bounds refuse without
fallback; planar mesh bounds are admitted. Tests cover staged skin/body, explicit
class, exact one-step native undo/redo, option/hide/reload/busy/read-only stale
presses and callback reentry. No collision, physics, animation or automatic surface
alignment is inferred. Two remounts before CPU metadata loads preserve part256,
body3 and skin1. Browsing/preparation never writes native data.

Local8195-name owned control: constructor2ms, background-ready67ms,24 filters39ms.
This is not a cold huge-tree/viewport-FPS claim. Final GUI insertion/filtering and
cleanup remain synchronous. Last extended real-map results remain66–69ms visible
edits/~29ms drags from A5.59, not rerun as a new speedup claim. No new SDK/game/Hammer
acceptance is inferred from this placement/list wave. The exact installed strict
checker passes both originals and both retained CSG copies with system-only PATH.
One Popen-owned normal document opens7.984s/closes exit0, no forced stop. Inputs,
payload and plain shortcut stay unchanged; final normal process census0. These are
separate exact-normal package/startup receipts, not authoring/engine acceptance.
Both A5.60 source-only temporary worktrees are removed after durable integration.

### A5.60 retained failures / resolved findings

Independent review caught legacy VFS find losing healthy-mount fallback after lazy
index errors, missing post-lock cancellation (VFS and direct lazy lookup), and loss
of a pending selected part after repeated remounts. Concrete fixes and re-review
are retained. No filesystem/lifetime/logging or placement blocker remains in the
scoped source review. Cancellation and coverage limitations above remain explicit.

MSVC rejected an inherited protected enum re-export; a public type alias fixed the
test, not a wider production API. The synthetic gate initially blocked unrelated
legacy material-root scans and timed out; it now gates only explicit models
queries. A document replacement fixture incorrectly used Quake-profile create(VMF);
it now uses supported load(). The verification driver first assumed TrenchBroom.exe
rather than SourceBroom.exe; all suite logs passed but receipt writing failed, and
the entire verification run was repeated after correcting the path. Finally, early
returns inside the first placement SECTION suppressed later default discovery:
explicit controls exposed24 versus194 assertions. Returns were removed, preserving
all admission/history assertions, and complete suites/native controls rerun. Logs
from these iterations remain; no test was silently skipped or assertion weakened.

Evidence: SourceBroom-build-checks/catalogue-placement, including parent-owned build/
test logs, worker-only patches and independent review receipts. Source-only workers
never used shared builds/SDKs/installations. One in-place normal install, unchanged
plain shortcut, no original test writes, commits/pushes or rollback/binary backups.
The whole roadmap remains incomplete: PLAN_STATUS.md.

## Retained A5.59 parallel native authoring wave

## A5.59 verified source/build and controls

Nine Release targets build without compiler diagnostics. Seven complete suites:
FS24/3312, Model378/164794, UI103/6148, App52/7557, GL22/2171, Image4/32,
Render28/256542: **611 cases /440556 assertions**.18 parallel inspector CTest cases
pass. Independent source reviews cover names/parser/digit preservation, alpha
rollback/native guards, gesture collation and folder lifetime/remount freshness;
source review is not independent runtime/operator acceptance.

Native Windows authoring/freshness executions10/2625 pass: prop appearance/named
parts and material pending/cancel/reload/destruction4/527; distance control1/1131;
alpha control1/708; inspector freshness4/259. Repeated parameterized viewport cases
are case executions, not ten distinct new tests. Distance controls cover both
complete/incomplete-alpha inputs at powers2/4/6; alpha controls require complete
rows and cover those three powers. Each changed stroke has61 dabs/65 swaps,
exact one-undo/redo/cancel and non-background pixels. Alpha data survives normal
native serialization; fallback pixels do not certify WorldVertexTransition textures.
Distance median ranges5.04–15.30ms, maxima up to118.01ms; alpha5.48/6.00/13.89ms,
maxima83.65/78.83/80.21ms. Tiny synthetic geometry, not original-map latency or
actual hardware mouse/operator acceptance.

Eight actual normal SourceBuild pipelines succeed on owned SDK-style sealed
rooms with distance OR alpha-painted powers2/4, each CSS(BSP20) and Momentum(BSP25).
Four power6 controls refuse before any child, unchanged input, no generated BSP.
Standard quoting/room walls/spawns/light/stock debug material are explicit control
setup, not brush mutations or real blend material/real-map proof. Scope is compiler-
only: no engine launch or game-map install. Both original hashes hold and all SDK
scratch/BSPs are removed. Prior power6 crashes are not rerun or hidden.

Both current extended real-map controls pass60 edits/undos+901 drag steps,2068
assertions and1084 swaps each. H++ edit median68.5077/max81.666ms, drag29.4246/
40.3284ms; Strata66.4373/72.2704ms, drag29.0271/35.8756ms. Exact native undo and
original input hashes hold, bounded45.45/43.73-second runs. Earlier slower results
remain; no attributable optimization,60FPS or arbitrary-session claim.

### Retained failed iterations and resolved findings

Initial includes missing SelectionChange/TransactionScope, and an aggregate header
misclassified unused by clangd, caused compile failures; explicit includes/types
fixed them. Standalone child clangd lacked project dependencies; parent LSP also
reported stale preambles/missing build macro, not clean build evidence. Final actual
Release compilation is authoritative. A source-baseline helper initially assumed
all touched files were already dirty; guard failed before integration and was fixed.

Review caught ready-to-ready same-path bodypart label staleness, cross-stroke
collation, unnotified catalogue shrink/replace, fixture append-vs-replace, Qt Test
failure macros under Catch, and expansion before tree attachment. All have concrete
fixes/controls. An all-native-scope collation fix then broke existing offset/alpha
one-shot keyboard history: full model controls caught it. Restricting capture to
outer long-running identity preserves old contracts; legacy behavior and both
nesting directions pass. Fixtures explicitly enable production collation rather
than assuming the fixture default. No original admission/undo assertions weakened.

An overbroad focused VmfMap wildcard also ran hidden installed-corpus controls
without their required environment; those missing-input failures remain. Correct
complete default suites pass them only in their intended opt-in/default scope.
One full UI iteration failed a new reload comparison against LF literal after a
Windows text-mode fixture write; comparison now uses the actual original serialized
bytes. The failed suites/logs are retained, not silently overwritten or skipped.

Evidence: SourceBroom-build-checks/parallel-authoring; workflow/review receipts and
relative patches retained; both temporary source worktrees removed after handoff.
The closed normal install is verified with system-only PATH: exact installed
--probe-edit --scene checker passes both originals and both retained CSG copies.
One Popen-owned normal Source document opens7.093s/closes exit0 without forced
stop; inputs/payload and plain shortcut unchanged, final normal process census0.
This is package/startup, not authoring/operator/Hammer/engine acceptance.
PLAN_STATUS.md keeps further terrain/placement/scan/latency
and operator/Hammer/engine/custom-asset gates open. No whole-plan completion,
rollback/version/binary-backup trees, release archives, commits or pushes.

## Retained A5.58 Source authoring / SDK admission

## A5.58 verified build and bounded controls

Nine Release targets build without compiler diagnostics. Seven complete offscreen
suites pass FS24/3312, Model375/164516, UI100/5464, App51/2876, GL22/2161,
Image4/32, Render28/256542: **604 cases /434903 assertions**. Eighteen inspector
CTest cases pass in parallel. Selected native Windows authoring2 cases/553
assertions plus freshness4/259 pass:6 cases/812 assertions, not a full native suite.

New public checks cover immutable decoded-key ownership/copy/move/raw preservation,
per-observation live side authority, distance-dab falloff/strong rollback, outer
scope identity including empty lifetimes, packed prop appearance/placement atomic
history, native signal/reload freshness, bounded17-part metadata display, viewport
inspector settings and compiler syntax/power admission. Controller cases cover
powers2/6, lower/click/drag, repick dedup, void, cancellation/destruction, selection
changes, bad side authority, read-only/busy input and old tracker/scope/map reuse.

Native painted controls exercise the same controller with live picking/rendering
for powers2/4/6:60 updates plus the initial dab,65 swaps each, exact single outer
undo/redo and cancellation, with non-background pixels. Latest medians4.98/5.55/
13.47ms, maxima73.58/64.97/73.34ms. These are tiny synthetic meshes, not original-map
latency or actual OS mouse input. A staged skin1/body1 preview passes3 swaps/188
sampled changed pixels and an explicit native apply/undo; missing materials use
fallbacks, not custom skin-family/physics/engine parity.

Both extended original-map controls pass60 edits/undos +901 drag steps,2068
assertions and1084 swaps each. H++ edit/drag medians70.697/30.416ms, maxima84.253/
50.793ms; Strata69.354/30.365ms, maxima79.820/45.106ms. Exact native undo and original
hashes hold. These are bounded~53/46-second controls, not arbitrary sessions.
Matched initial H++ short baseline104.199ms -> first decoded-key68.184ms; final
short runs96.037/74.141ms, Strata101.569ms. Variance and slower runs are retained;
no uniform speedup or60FPS claim. Final8192-member profile12 full refreshes264ms,
12 same-turn notifications exactly one21ms refresh,12 observed/admission snapshots
221/203ms,24 filters2ms. Earlier437/32ms profile and all other controls remain.

### Actual compiler admission, not inferred branch support

Owned SDK-style sealed controls use the editor-painted mesh, stock material,
quoted scalars and generated room walls/spawns/light. These setup changes are not
brush features or a real-map compilation certificate. Four production SourceBuild
pipelines succeed with actual installed VBSP/VVIS/VRAD: CSS powers2/4 produce
validated BSP20; Momentum powers2/4 validated BSP25. Saved inputs and originals
remain unchanged. Both power6 controls now refuse in normal preflight, before any
compiler child, including Generic/target-independent unit controls. No native row
or power is silently repaired. Generated BSPs/scratch are removed; no runtime game
is launched or map installed by these new controls.

Initial unquoted parser fixtures produced ignored/empty SDK inputs and crashes;
adding defaults alone did not validate them. Canonical quoted controls exposed
actual power6 VBSP crashes on both installed profiles. SourceBuild now explicitly
requires quoted scalars and a unique power2..4, independent of BSP header version.
Powers5/6 remain editor-preservable/experimental, not admitted by this build path.
The retired direct-failure driver is disabled to prevent accidental repeats.
Failed SDK/control logs remain. One crashed-trial cleanup hit Python3.10 recursive
cleanup failure on an empty locked directory; all files were removed then and the
empty directory was removed after its lock released, without killing any process.

Other retained failed attempts: decoder view migration compile conversions, one
new test calling saveAs on the wrong owner, old synchronous SDK-prefix fixture,
normalization of an opt-in staging-path assertion, a dangling test Map reference
after reload, Windows text-mode VMF/binary fixture writes, many-part fixture base
arity/blank flags, tiny/wrong-winding/first-upload preview controls and a verification
aggregator's old build-log filename. Tests/setup were corrected without relaxing
native admission, rendering pixel/culling checks or failure atomicity. A first full
run before the17-part fixture fix failed; final full suites above pass.

Evidence: SourceBroom-build-checks/source-plan-completion. The closed in-place normal
update is verified with a system-only PATH: exact installed --probe-edit --scene
checker passes both originals and both retained CSG copies. One Popen-owned normal
Source document opens7.203s and closes normally(exit0), no forced stop. Source/input/
payload hashes and unchanged plain shortcut hold; final normal process census is
zero. This is package/startup proof, not operator/tool/Hammer/game acceptance.
See PLAN_STATUS.md: huge
scans, further responsiveness, remaining terrain/prop workflow, actual operator,
custom-asset, Hammer and in-game acceptance are still open. No rollback/version/
binary-backup trees or release archives; no whole-plan completion is asserted.

## Retained A5.57 verification

## A5.57 verified build

Nine Release targets build without compiler diagnostics. Seven full offscreen suites
pass: FS24/3312, Model370/163906, UI96/4950, App50/2622, GL22/2161, Image4/32,
Render28/256542: **594 cases /433525 assertions**. Eighteen inspector CTest cases
pass in parallel. Four explicit native Windows freshness/scroll cases pass259
assertions; this is not a full native-window-suite pass.

Three new cases exercise immediate action/draft invalidation, one reset per burst,
filter/row/highlight attempts to thaw stale state, directly emitted signals and old
releases, latest membership/history/session observations, nested commit/cancel,
empty cancellation, hidden/same-numeric-ID reload, read-only reload and destruction.
The desired preimplementation run fails48 assertions across all three new cases.
The first combined run also exposes33 old synchronous UI timing assumptions; tests
now wait for actual inspection completion, retaining native/history assertions.
No geometry/opaque/reference/save guard changes. Earlier failed logs are retained.

The owned8192-member control now pumps each full refresh and asserts reset counts:
12 separated refreshes280ms;12 same-turn notifications produce exactly one22ms
refresh. Snapshot/admission12-call controls225/200ms,24 list-only filters2ms.
No notification-only zero-time result is called a completed refresh.

Matched short H++ baseline: command-return79.008ms / edit-to-frame88.976ms.
First coalesced build23.629/88.818ms; final quiet control24.640/90.777ms,51 swaps,
90 assertions. Thus command return is shorter but painted latency is not improved:
the work is deferred, not eliminated. Two additional short controls run concurrently
with full suites retain Strata115.895/H++109.921ms edit-to-frame,90 assertions/51
swaps each; contention is recorded, not silently excluded. No60FPS claim.

Final extended Strata/H++ each pass60 edit/undo cycles and901 painted drag steps,
2068 assertions,1084 swaps, exact native undo and unchanged input. Visible edit
medians98.363/90.798ms, maxima108.247/150.094ms; drag34.914/34.555ms, maxima45.353/
46.666ms; commit93.824/89.606ms. Bounded~53/52-second owned windows, not arbitrary
sessions, actual mouse/operator or custom-asset/Hammer/engine acceptance.

Evidence is local under SourceBroom-build-checks/idle-visgroup-refresh. The single
normal installation is updated in place to A5.57. Exact installed system-only-PATH
--probe-edit --scene checks pass both originals and both retained CSG copies. One
owned installed Source document opens in7.625s and closes normally(exit0, no forced
stop). Original hashes, tested payload and unchanged plain shortcut are verified;
final process census is zero. Package/startup proof, not actual-tool/operator,
compiler/Hammer/engine, cold-loading or whole-editor performance acceptance.
Receipts contain exact source/binary/payload identities. No rollback/version/binary
copies or release ZIPs. Next reduce snapshot/transform CPU itself; huge-tree scanning
and remaining displacement/prop authoring and operator/engine gates stay open.

## Retained A5.56 verification

## A5.56 verified build

Nine Release targets build without compiler diagnostics. Seven complete offscreen
suites pass: FS24/3312, Model370/163906, UI93/4671, App50/2622, GL22/2161,
Image4/32, Render28/256542: **591 cases / 433,246 assertions**. Thirty-five scene
CTest cases pass in parallel. Explicit model controls378 assertions/3 cases and
native member controls65/2 pass. New coverage exercises original-index move/assignment,
late visibility/malformed sides and independent legacy observation equivalence for
normal/preview, session/native/wrapper visibility, foreign worlds, registered
parking/reactivation and world ownership. Unmanaged detaches still refuse.

Local16,384-unrelated-point admission control, unchanged native bytes:24 brush
admissions80.1739ms before,11.6773ms final;24 point admissions73.6892ms before,
6.7302ms final. Intermediate optimized10.17–16.04/6.70–10.23ms retained. Seven
paths reuse the existing immutable original index; no admission result/live tree
is cached. Combined member observations reuse only the current call's validated
live tree and keep reciprocal identity checks. CPU controls, not FPS/whole-editor,
cold-loading, worst-case input or arbitrary-session guarantees.

Three matched short real-map controls pass90/90/91 assertions,51 swaps each:
visible edit-to-frame Strata95.806 ->98.190ms, H++90.240 ->87.718ms; hidden H++
34.015 ->28.388ms. Visible inspection remains a major cost, not a demonstrated
whole-editor improvement. Short drag medians37.441/34.100/32.659 ->34.730/32.027/
28.365ms. Final extended Strata/H++ controls each pass60 edits/undos and901 painted
steps,2068 assertions and1087/1086 swaps, exact native undo and unchanged inputs.
Sustained edit medians94.275/90.465ms (max132.265/133.758ms); drag33.729/32.107ms
(max51.019/52.503ms), commit94.323/89.106ms. About51 seconds/owned window, not60FPS
or arbitrary long-session acceptance. Index-only intermediate runs/images remain
separately retained, including a180.832ms drag maximum. No cherry-picked FPS claim.

Initial harness attempts are retained: an overbroad wildcard invoked an installed
opt-in without its required input; a bad exclusion selected none. New lifecycle
reference setup tried an unmanaged detach and reversed an activation pair, both
properly refused; corrected ticket/order controls pass without relaxing guards.

Evidence is local under SourceBroom-build-checks/native-content-performance.
The single normal installation is updated in place to A5.56. Exact installed
system-only-PATH --probe-edit --scene checker passes both originals and both
retained CSG maps. One owned installed Source document opens in7.860s and closes
normally(exit0, no forced stop); original hashes, tested payload, unchanged plain
shortcut and final process census are verified. Package/startup proof only, not
actual-tool/operator/compiler/Hammer/engine, cold-load or whole-editor acceptance.
Installed receipts contain exact source/binary/payload identities. No rollback/
version/binary backups or release ZIPs. Coalesced inspection, huge-tree scanning,
displacement/prop authoring and operator/custom-asset/Hammer/engine gates remain.

## Retained A5.55 verification

## A5.55 verified build

Nine Release targets build without compiler diagnostics. Seven full offscreen
suites pass: FS24/3312, Model369/163598, UI93/4671, App50/2622, GL22/2161,
Image4/32, Render28/256542: **590 cases / 432,938 assertions**. Fifteen inspector
CTest cases pass in parallel. Focused model33/1768 and UI16/973 include new
ownership/filter controls; hidden controls are explicit, not part of suite totals.

New model controls validate exact128/129-edge boundaries, completed shared suffixes,
cycles/self/foreign/duplicate/budget/partial/empty contexts and200 mixed ownership
graphs against an independent walk, with unchanged state/serialization. Scene
projection/geometry/side-state checks and lifecycle/native/history guards still run.
No persistent admission cache or weaker edit authority is introduced. A broader
rebuild exposed a prior shadow warning, fixed; an initial wildcard selected no
cases, corrected. Initial logs are retained rather than counted as passing tests.

Member-filter controls verify owner/native/direct-reference all-term matching,
counts, no-op/reset/query persistence, visible identity/scroll and hidden selection
clearing, stale presses, empty actions, Return/nonmutation, undo/reload and full
native Show/Hide closures despite filtering. Two native member cases pass65 asserts.

Same owned8,192-member CPU harness,12 calls: before construction31/full311/observed-
snapshot363/admission276ms; optimized24/268/248/200ms; final35/301/261/248ms.
New24 list-only filters3–5ms, exact counts and unchanged native bytes. No per-key
live snapshot or visibility-cell formatting. These are local offscreen CPU controls,
not cold-load, whole-editor latency, worst-case input or viewport FPS guarantees.

Three short native real-map controls pass90/90/91 assertions and51–53 frame swaps.
Map-inspector edit-to-frame medians101.884/88.826ms (max119.129/93.188ms), hidden
Entity-inspector33.141ms. Two extended owned native controls, sandbox copies of
retained Strata/H++ maps, each pass60 edit/undo cycles and901 painted drag steps:
2068 assertions and1086/1087 frame swaps, exact native undo and unchanged input.
Sustained edit medians96.719/95.737ms (max132.018/118.143ms); drag33.835/35.516ms
(max50.207/57.480ms), commit87.814/101.820ms. About53 seconds per owned window.
Owned H++ framebuffer was inspected and contains scene geometry. Prior420-frame
failure remains retained; no inferred root-cause fix, arbitrary long-session,
shader/custom-asset/Hammer/engine, operator or60FPS acceptance claim.

Evidence is local under SourceBroom-build-checks/native-snapshot-performance.
The single normal installation is updated in place to A5.55. Its exact system-only-
PATH strict --probe-edit --scene checker passes both originals and both retained CSG
maps. One owned installed Source document opens in7.000s and closes normally(exit0,
no forced stop), original hashes/payload/unchanged plain shortcut verified, final
process census. Package/startup proof only: not actual-tool/operator, compiler,
Hammer/engine, cold-loading or whole-editor acceptance. Exact source/binary/payload
identities are in installed receipts. No rollback/version/binary backups or release
ZIPs. Transform/snapshot work, huge-tree scans and authoring tools remain.

## Retained A5.54 verification

## A5.54 verified build

Nine Release targets build without compiler diagnostics. Seven full suites pass
offscreen: FS24/3312, Model367/162946, UI92/4606, App50/2622, GL22/2161,
Image4/32, Render28/256542: **587 cases / 432,221 assertions**. Fourteen focused
inspector CTest cases pass in parallel. New Qt-model controls cover read-only flat
roles, owners/native/session/protection text, incomplete/misaligned observations,
foreign/inactive/removed indexes, snapshot lifetime, same-numeric-ID reload and
nonmutation. Inspector controls cover identity/selection restoration, stale member
highlight presses, native/backend refusal, exact history and scroll preservation.
The first focused run failed two incorrect test expectations about normalized
reference text and projected group state; the log is retained, expectations fixed.

The same owned offscreen harness uses 8,192 point members and checks every row
count plus native-byte nonmutation across 12 refresh notifications. Baseline:
construction201ms / full refresh1176ms / snapshot-only432ms. Optimized warm:
28/307/287ms; earlier native rerun:43/502/484ms; final:31/318/303ms. Text is now demand-formatted,
not rebuilt/updated for every Qt row; immutable snapshot storage is shared with
bindings. These are local synchronous CPU controls, not a cold/painted-FPS/whole-
loading/worst-case-typing guarantee. Snapshot work remains synchronous and dominates.

Native multi-selection/scrolled-member control passes24 assertions. Three owned
native painted controls use sandbox copies of the retained Strata and H++ maps, no
original edits: Map-inspector Strata90 assertions, H++90, Entity-inspector H++91,
51–52 frame swaps each, framebuffer geometry, exact native undo and unchanged input.
Final Map-inspector edit-to-frame medians101.952/99.879ms, maxima112.137/141.651ms;
hidden-inspector H++33.430ms. Drag medians36.896/36.316/32.675ms, commit93.545/
107.158/31.650ms. Earlier controls observed visible86–96ms and hidden42ms; all
runs are retained. Only12 samples/control, not60FPS or sustained-session acceptance.
One owned H++ framebuffer was inspected and shows actual scene geometry.

Evidence is local under SourceBroom-build-checks/native-member-performance.
The single normal installation is updated in place to A5.54. Its exact system-only-
PATH strict --probe-edit --scene checker passes both originals and both retained CSG
maps. One owned installed Source document opens in7.969s and closes normally(exit0,
no forced stop), with original hashes/payload/unchanged plain shortcut verified and
a final process census. Package/startup proof only, not actual tool/operator,
Hammer/engine, cold-loading or whole-editor performance acceptance. Exact source,
binary and payload identities are in installed receipts. No rollback, version/binary
backups or release ZIPs.

## Retained A5.53 verification

## A5.53 verified build

Nine Release targets build without compiler diagnostics. Seven complete suites pass
offscreen: FS24/3312, Model367/162946, UI89/4333, App50/2622, GL22/2161,
Image4/32, Render28/256542: **584 cases /431,948 assertions**. Complete UI89/4333
also passes separately. Four focused prop CTest cases pass in parallel. One owned
native synthetic preview rerun passes48 assertions, actual frame swaps and visible
non-background geometry; no full native-window suite or operator claim is made.

The same owned offscreen browser profiling harness uses8,195 mounted metadata
paths, no selected model/pixel decoding, and checks exact result counts after24
search changes and unchanged native serialization. Before: construction117ms,
filter changes6394ms; after:70ms/33ms (first optimized34ms). This measures synchronous
list/filter CPU work only, not initial filesystem mounting, preview readiness,
painted frame latency, worst-case typing, engine fidelity or sustained sessions.
The old implementation recreated matching Qt items and converted/split paths/query
per row; the new flat model retains strings and filters only row indices.

Public controls cover32,768 synthetic paths, shared string storage across filtering,
read-only flat rows/full accessible path roles, exact existing folder/all-term
filter semantics, foreign indexes and reload/removal/index invalidation. Browser
controls verify keyboard/Return nonmutation, synchronized selection, stale intent
even when a filter retains the candidate, hidden-candidate staging refusal and
refresh clearing. Native edit/save/history admission is unchanged. Catalogue scans
on huge/deferred loose trees remain synchronous and need separate profiling.

Evidence is retained locally under SourceBroom-build-checks/prop-list-performance.
The single normal installation is updated in place to A5.53. Its exact system-only-
PATH strict --probe-edit --scene checker passes both originals and both retained CSG
maps. One owned plain installed Source document opens in7.969s and closes normally
(exit0, no forced stop). Input hashes, tested payload and the unchanged plain shortcut
are verified; a final process census finds no editor running from the installation.
This is package/startup verification, not whole-editor speed, custom-asset fidelity,
actual prop-tool operator acceptance or a new compiler/gameplay/Hammer check.
Exact source/binary/payload identities are in the installed receipts. No rollback,
version folders, binary backups or release ZIPs are created.

## Retained A5.52 verified build

Nine Release targets build without compiler diagnostics. Final seven full suites
pass offscreen: FS24/3312, Model367/162946, UI88/4195, App50/2622, GL22/2161,
Image4/32, Render28/256542: **583 cases /431,810 assertions**. Offscreen UI is also
repeated separately. Routine validation does not open a fleet of desktop windows.

Three new cases (88 assertions) cover Source mounted model paths, FGD point-class
choice, model-only replacement preserving custom/native fields and outputs, no-op,
byte-exact undo, atomic placement/redo, traversal/non-MDL/legacy/missing assets,
invalid class/position, read-only/busy refusal and stale action/filter invalidation.
One native-only rerun of the UI case with SOURCEBROOM_PROP_RENDER_CONTROL=1 passes
26 assertions, real QOpenGLWidget frame swaps and >20 non-background framebuffer
pixels on the synthetic Source model, then closes. This is geometry/render plumbing
proof, not full shader/custom-asset/operator/engine parity. Failed initial include
and fixture-mount assumptions are retained, corrected before these complete runs.

New Source Prop Browser is modeless/document-owned, uses mounted MDL metadata and
lazy previews, and explicit replace/place. Skin controls are preview-only, body is
inherited for existing-prop preview, placement uses default skin/body, class comes
from current FGD and viewport/grid position uses existing editor rules. No implicit
physics/static suitability is claimed. Large loose-tree catalogue latency,
interactive skin/body authoring, animation and engine compatibility remain open.
The exact normal installed checker passes system-only-PATH strict --probe-edit
--scene on both originals and both retained CSG maps, input hashes/payload unchanged.
One owned plain installed Source document opens in6.937s and closes exit0, without
forced termination or writing the original. This is startup/package verification,
not actual prop-tool operator acceptance. Provenance and payload identities are in
the current installed receipt. No rollback, binary backups or release ZIPs.

## Retained A5.51 Source material workflow

## A5.51 tested build

Nine Release targets build with no compiler diagnostics. Seven complete suites pass:
FS24/3312, Model367/162946, UI85/4107, App50/2622, GL22/2161, Image4/32,
Render28/256542: **580 cases /431,722 assertions**. The final complete UI suite
passes offscreen; the prior native Windows full UI84/4098 run also passed. Native tests deliberately open transient tool
windows; a post-suite census found no remaining SourceBroom/TrenchBroom/UI-test
processes. This is not an editor window-spawning loop.

New controls cover actual folder boundaries/all-term Source search (legacy OR
preserved), nonmutating browsing, explicit native material Apply, no-op/undo,
Use for new brushes, stale selection/material presses, active transactions,
missing/cleared assets, one-window owner reuse, reload/read-only refusal, and
idempotent Source versus legacy toggle behavior. The synthetic cube initially had
incorrect VMF winding and an initial compile used an obsolete BrushFace API; both
were corrected before the full passing runs, with failed logs retained.

Source CSS/Momentum/generic configs explicitly use default UV scale0.25; native
loaded faces are unchanged. An installed startup check caught missing required
surfaceflags/contentflags arrays in the initial new-defaults section. Those were
fixed, and the added regression parses all three actual shipped profiles and
checks their UV defaults. That failed startup log is retained. New UI uses the existing supported lazy thumbnail
renderer, not a new VMT interpreter. Prop selection, sculpt strokes, complete
shader fidelity and operator acceptance remain planned/open. See SOURCE_UX_PLAN.md.
Installed verification and identities belong in the current installed receipt;
A5.50 performance measurements below remain historical, not remeasured claims.

## Retained A5.50 native loading and painted controls

This is a native Source 1 VMF editor fork with configurable game/content/tool
paths. CSS and Momentum/Strata are the first tested profiles; FTESurf is an
optional runtime. Implemented, automated, packaged and manually accepted are
separate states. Full A4/A5 exit and a general release are **not** claimed.

## A5.50 candidate — native stages and actual presented frames

The normal Source load path now includes native VMF reading/parsing and eligible
private editor-scene work in the joined context. Native scanning/loops poll the
stop token; each stage checks cancellation before and after. Inline/headless
behavior, strict/native read-only refusal and failure classification remain
separate. Cancel/error publishes no partial document or texture/model registration.
Smart-tag configuration validation remains on the caller thread, preserving the
legacy exception contract. No worker Qt widgets, pixel decode or GL upload is added.

Final nine-target Release build is diagnostic-free. All seven complete suites pass:
FS24/3312, Model367/162946, UI80/3985, App50/2622, GL22/2161, Image4/32,
Render28/256542: **575 cases /431,600 assertions**. The complete UI suite also
passes offscreen. New controls cover native phase cancellation, typed failure
classification, hidden-pane stale actions, member-row fresh rebinding/storage
reuse, and full accessibility names/descriptions through QAccessible. Existing
source/save/identity/history guards are not relaxed.

The final opt-in UI binary is SHA256
`2178d2e46a49b46d8258efa8ab39a166dd6ff0c4b7ea4d48fe9bef3a7b1102a5`.
Explicit installed-content runs on the two supplied native forms retain55,861
material names and FNV64 `15376663169428975478`; original SHA256s are unchanged.
Loads take5526/5618ms, with1091/1112 UI heartbeats and63/55ms maximum gaps.
Requested cancellation returns10ms later, without publishing a document/resources.
These are local samples, not cold-start or worst-case latency guarantees.
The independent fourteen-assertion catalogue control retains7676 collections/
55,861 registrations, decodes none for catalogue construction and one demanded
probe. All content stays present; no shader/texture availability or fidelity pass
is inferred from names alone.

Painted opt-in controls use an owned work copy, production selection/translation
and transaction commands, real QOpenGLWidget frameSwapped signals, and a726x510
3D viewport in an1100x760 native window. Each twelve-step run records51 swaps.
It verifies exact original native serialization after undo and never saves to the
supplied input. These are programmatic rendered controls, not mouse-driven drags:

| Inspector/layout | Strata median ms | H++ median ms |
| --- | ---: | ---: |
| Discrete edit to presented frame, native member pane visible | 114 | 99 |
| Transactional step to frame, member pane visible | 38 | 35 |
| Discrete edit to frame, Entity tab/member pane hidden | 36 | 35 |
| Transactional step to frame, Entity tab | 36 | 34 |

The hidden member pane immediately invalidates actions/disables controls and
refreshes synchronously when shown. Reused flat Qt rows rebind all data and scopes;
this is not a cached/weakened model admission. Visible-pane snapshot/rebuild and
structural transform costs remain substantial. Different layouts are not a strict
before/after performance experiment. Earlier repeats vary; none justify60FPS.

The final binary also passes401 alternating rendered transaction steps on each
form,440 swaps per run,869 assertions each, exact commit/undo restoration and
unchanged originals. Median step-to-frame is34/33ms, maxima55/48ms. This is a
bounded stroke, not an hours-long session or leak/fidelity certification. An earlier
Strata extended attempt timed out after420 swaps; the failed log and its binary
identity are retained. An isolated recheck and both final controls pass. Owned
window visibility/minimized/activity/modal/GL diagnostics were added; do not assume
the timeout was fixed, external occlusion, or harmless without further evidence.
Longer controlled sessions and any repeat investigation remain open.

The exact normal installed candidate passes system-only-PATH strict
`--probe-edit --scene` on both originals and both retained native CSG maps. Owned
plain installed GUI launches open/close cleanly on both originals (document-window
times7.656/7.671s, exit0, no forced stop). Actual loading-dialog WM_CLOSE returns
to the welcome window in16ms, without an error/partial document, then exits0.
The welcome window now says SourceBroom. A real installed Windows UIA picker probe
checks seven currently visible, nonblank full row labels (including the actual
experimental CSS name); cancelling creates no document and exits0. It does not
assert names of virtual/offscreen rows or screen-reader/operator acceptance.

The first UIA actor incorrectly presumed three unsuffixed profile names and all
offscreen rows, then mishandled modal-first cleanup; only that owned no-map process
was force-stopped. Its failed evidence is retained. The corrected visible-row and
modal-lifecycle probe exits normally. Inputs and installed payload stay unchanged
through the successful installed checks, and the plain shortcut is unchanged.
Exact executable/source/payload identities are in LOCAL-NATIVE-EDIT-RECEIPT.json
and SOURCE-RECEIPT.json. No rollback/version tree, binary backup or ZIP is made.

## Retained A5.49 — joined background loading and cancellation

- The normal Source open path stages game/VPK/loose indexing, entity-definition
  parsing and material catalogue construction in joined workers. The modal progress
  dialog pumps the UI; Cancel, Escape, reject and window-close request a stop rather
  than abandoning a worker. Filesystem/index/catalogue loops poll cancellation;
  blocking OS operations finish before the join. There are no detached threads or
  worker-side Qt widgets, texture pixel decoding or GL uploads.
- A load-scoped context retains an inline default for headless/legacy callers. Its
  executor must invoke once and return only after completion. Worker failures return
  a content-loading error, not a native-geometry refusal/repair invitation. Explicit
  cancellation is quiet in the application. Reentrant opens/new documents are guarded
  while the modal stage pumps events. An existing MapWindow rejects even OS-close
  during a modal open, preserving its document/logger lifetime; fresh close works
  after the cancelled open unwinds. A real selector/close-event regression passes.
- Both model and texture resource registrations stay private until the complete map
  succeeds on the caller thread. The global resource counter is atomic. Cancelled
  candidates do not mutate the current document or register partial assets; a successful
  map retires its constructor's cancellation before publication, so later content
  refreshes do not inherit a dead progress token. Native preserving-save, path/byte,
  compile failure and unsupported ownership guards are unchanged.
- New public controls cover inline/background execution, exactly-once invocation,
  standard/unknown exceptions, before/during/after-work cancellation, staged model
  and64 texture resources, unloaded texture state, explicit refresh after retired
  cancellation, stop-aware disk/lazy/VPK indexing and mid-catalogue polling. Qt controls
  require real event-loop heartbeats, non-UI worker identity, joined completion and all
  four cancellation routes. Non-UI progress callers fail before touching widgets.
  A cancelled fully built catalogue leaves an existing document/resources unchanged;
  a subsequent successful load and refresh still work.
- Native Windows testing reproduced the retained visgroup cross-press finding:
  some Qt styles/focus transitions suppress the first button's clicked signal. The
  second press now invalidates both action identities immediately. A deterministic
  signal-order regression and fresh valid-click control pass. UI tests now deploy
  their own shaders/fonts; a hidden MapWindow can still initialize/render a GL context
  and must not depend on an owner's installed resource directory. LF/CRLF fixture
  mismatches were corrected with binary-authored VMFs, not weaker preservation checks.
- Final nine-target Release build has no compiler warning/error diagnostics. All
  seven complete suites pass: FS24/3312, Model365/162801, UI77/3940, App50/2622,
  GL22/2161, Img4/32 and Render28/256542. Full UI77/3940 also passes offscreen;
  native Windows full UI passes repeatedly. Earlier setup, fixture and cross-press
  failures remain in local evidence; they are not erased by a passing rerun.
- Read-only normal-document/progress controls on both supplied originals retain all
  55,861 materials and exact sorted-name FNV64 15376663169428975478, and serialize
  the unchanged native scene exactly. Final exact-build load5,683ms/5,577ms;
  658/666 UI timer beats; maximum gaps475/401ms. A cancellation control returns38ms
  after its UI request,
  publishes zero resources and leaves the input unchanged. These are visible progress
  over an unshown document with complete content metadata, not painted3D FPS,
  cold-cache guarantees, all-assets-ready or human acceptance. Native parsing/private
  editor setup remains synchronous and is the next measured loading gate.
- Final complete-content/demand control passes14 assertions:7,676 collections,
  55,861 registrations/names, exact FNV64, zero catalogue pixel decodes, then one
  explicitly requested probe. Mount2,716ms/reload2,687ms/catalogue2,157ms; these are
  sequential local controls, not cold-cache or painted-response guarantees.
- The single normal installation is updated IN PLACE. Exact installed strict
  `--probe-edit --scene` passes both originals and both retained ordinary-CSG maps.
  System-only-PATH owned GUI launches open/act/close0 on both supplied forms, with
  unchanged inputs/payload and no forced stop. Document-window times7.625s/8.531s
  are launch smokes, not a loading-speed or all-assets-ready improvement guarantee.
  Actual loading-dialog WM_CLOSE cancels back to the welcome window in47ms, without
  an error or partial document; that owned application then exits0. The plain
  shortcut is unchanged. Source patch/reverse-apply/full manifest and exact binaries
  identify the dirty source/build; no commit/push, rollback or release archive.
- Exact build/source hashes, failed attempts and private local profiling receipts are
  under `SourceBroom-build-checks/async-content` (not committed). Installed status and
  strict/probe/owned normal-window results are recorded separately in the normal
  `LOCAL-NATIVE-EDIT-RECEIPT.json`. Update only that normal installation in place;
  no rollback/version/archive copies. Original maps and active source/build are retained.

## Retained A5.48 candidate — fixture gates and no-rollback policy

- At the owner's request, deleted only `SourceBroom-alpha-a5.40` and its ZIP:
  153,562,381 file bytes reclaimed. Active installed executable is unchanged at that
  cleanup boundary; active source/build/maps are retained. No replacement rollback,
  release folder or archive is created. Small local receipt: `rollback-removal.json`.
- Reproduced the preference reload fixture's intermittent Windows rename AccessDenied:
  five successful repeated old runs, then one failed case with two rename assertions.
  The fixture now uses the application's atomic QSaveFile replacement primitive,
  direct-write fallback explicitly disabled, with flush/distinct-mtime/content controls.
  Twelve repeated controls pass92 assertions each. Existing reload/unsaved-key/
  notification checks remain; production preference behavior is not changed.
- New synthetic startup-timeout compiler mode sleeps before its calls file is written.
  The old timeout assertion produces two desired failures with654 controls passing.
  The corrected fixture requires timeout text, actual child exit, exactly one stage
  launch, no BSP promotion, and zero-or-one complete logged calls; the new startup
  case requires zero. Other failure modes still require exact stage counts. The100ms
  deadline and production compiler logic are unchanged; failures capture their mode.
- Both complete corrected UI runs pass70 cases/3870 assertions, including the prior
  failing seed. Final nine-target Release build (product, checker, seven suites) has
  zero compiler warning/error diagnostics. All seven final complete suites pass:
  FS22/3292, Model363/162665, UI70/3870, App50/2622, GL21/2159, Img4/32 and
  Render28/256542. No production preference/compiler policy or native-data guard change
  is inferred from these fixture corrections.
- Normal installation updated IN PLACE; no rollback/version/archive package created.
  Exact installed strict `--probe-edit --scene` checker passes both native originals.
  System-only-PATH owned normal GUI opens/acts/closes0 for both, unchanged inputs and
  tested payload, no forced stop. Local document-window times8.125s/6.844s include a
  selector where required, not cold/all-assets-ready/painted-response measurements.
  Existing plain shortcut is unchanged. Source-code/product/checker hashes, full
  dirty-source patch, reverse-apply check and installed receipts identify the exact
  source/build; no commit/push is inferred. Initial packaging guard rejected CRLF as
  whitespace under the wrong Git normalization; the native-line-ending check passes.
  That guard failed before installed files were changed.
- Final installed-content control passes14 assertions:7,676 collections,55,861
  materials/registrations, exact FNV64 15376663169428975478, zero catalogue pixel
  decodes and one explicitly demanded probe. Local mount2,738ms/reload2,602ms/
  catalogue2,041ms; prior4.68s to2.75s result remains a narrow sequential control.
- Additional worktree cleanup verifies all351 old A4 folder files against its exact
  original archive SHA/content before deleting that folder, archive/checksum and the
  obsolete A5.39 symbol copy. Total423,299,706 file bytes (about404MiB) reclaimed.
  Active installed executable/current build symbols are hash-unchanged across cleanup.
  Source/build/maps and the small prototype-source archive/history are retained.
- Earlier failed attempts, baseline runs and exact small receipts remain under
  `SourceBroom-build-checks/fix-forward` and `rollback-removal.json`. No runtime,
  independent Hammer, advanced authoring or painted long-session acceptance claim.

## Retained source-only continuation — lazy content mounts and grouped VPK indexing

- Source gameinfo loose directories now use a shallow root snapshot and on-demand
  top-level DiskFileSystem subtrees. Ordinary non-Source/writable mounts are unchanged.
  No assets are dropped, material directories pruned, or native-map guards changed.
  There are no detached/background tasks or persistent cache files.
- Public LazyDiskFileSystem controls cover complete eager path/depth/true-case parity,
  root/queried-subtree explicit refresh, unqueried first-demand semantics, missing roots,
  symlinks, root-case collision fallback, virtual precedence, reentrant deferred error
  reporting, cached failures without partial publication and concurrent demand/reload.
  The case-sensitive-host collision fallback is present but that specific branch is not
  exercised on this ordinary case-insensitive Windows volume.
- VPK indexing reuses grouped parents and shares immutable numbered archive paths
  across loaders. Synthetic 128-parent/mixed-nested-name/duplicate controls check every
  demanded payload. Separate chunks are deliberately created only after indexing, proving
  no early chunk demand and that parser-local path-map lifetimes are not borrowed.
- New VPK path controls initially pass 1,290 assertions with one desired Windows failure:
  `/outside` was root-relative, neither fully absolute nor root-named. Rejecting any root
  path closes that existing gap; parent traversal and all existing byte budgets remain.
  A preceding test-fixture compile failure used a zero-argument path-info callback;
  corrected to the required path argument. Both attempts remain in local evidence.
- Initial complete offscreen FS22/3292, Model363/162665, UI70/3800, App50/2622,
  GL21/2159, Img4/32 and Render28/256542 pass. A compiler warning then identifies the
  Reader's unsigned return type narrowing to a 16-bit archive-path map key; the key now
  matches the return type. Final eight-target Release build has no compiler warning/error
  diagnostics. All changed C++ files have no clangd diagnostics.
- Six final exact-build suites pass with the same totals. Final UI70/3793 retains one
  QPreferenceStore rename AccessDenied failure. Same-seed full retry UI70/3803 retains
  that error plus a transient SourceBuild missing calls-file fixture failure (3 assertions
  across2 cases). Isolated same-seed SourceBuild and MaterialCollectionEditor pass;
  QPreferenceStore still fails. All runs remain recorded; the earlier green UI run is not
  treated as fixing these findings. Focused Source Patch/precedence, VPK/lazy indexing
  and explicit material freshness controls pass. Do not promote as a fully green build.
- Read-only installed Momentum content profiling retains 7,676 collections, 55,861
  registrations/materials and exact sorted-name FNV64 15376663169428975478 throughout.
  Catalogue metadata causes zero pixel decodes; one explicitly demanded probe decodes.
  Local before/lazy-only/lazy-plus-VPK mount times are 4,676/3,585/2,746ms; explicit
  reload 3,540/3,328/2,637ms. Catalogue time changes from 1,626 to 2,057ms because loose
  material indexing is deferred, not eliminated. These sequential local controls are
  not cold-cache guarantees or full application responsiveness measurements.
- Owned normal build-tree GUI smokes open both untouched native forms with system-only
  PATH and plain game selection as needed. Final Strata document window 8.594s; Hammer++
  6.906s. Both act, exit cleanly without forced stop, and retain the input SHA.
  These are launch smokes, not painted editing, all-assets-ready, independent Hammer
  comparison, gameplay or human acceptance.
- Evidence is local under `SourceBroom-build-checks/lazy-content`; no private inputs,
  generated asset copies or logs are committed. This is **source/build-tree only**:
  installed A5.47, its receipts, plain shortcut and single rollback stay unchanged.
  Large first-demand subtrees and VPK indexing remain synchronous; background/progress/
  cancellation, painted interaction and longer sessions are the next performance gates.

## Earlier source-only continuation — material collection selection startup cost

- Continued the roadmap's performance work in `Map_Assets.cpp`: one narrow-string
  conversion per path before natural sorting; no identical catalogue subtraction
  when the enabled-folder property is absent. No VMF/geometry guards, content
  membership, native bytes or persistent asset-cache policy change.
- Added public controls for exact case/whitespace/zero-padding names, nesting,
  duplicate/unknown selections, explicit empty versus absent/all properties, and
  current catalogue replacement/emptying. These functional controls already pass
  before the optimization; the motivation is measured work, not a functional RED.
- A synthetic opt-in control with8,192 folders and eight enabled/disabled-list
  query pairs measures1,293.49ms before versus222.334ms after on this host.
  Timing is output only, never a flaky pass/fail threshold. Focused Map_Assets,
  timing and explicit loose-file reload freshness:133 assertions/3 cases pass.
- Complete offscreen Model362/162650 and UI70/3800 pass. Product, model-test and
  UI-test Release targets build without compiler warning/error diagnostics;
  clangd reports no diagnostics in the two changed C++ files. Earlier intermittent
  preference rename failures are not thereby declared fixed. GL/Render/App/FS
  suites were not rerun for this model-only collection-selection change.
- The existing installed-content profiling test passes14 assertions both before
  and after:7,676 collections,55,861 registrations/materials, identical sorted-name
  FNV64 signature15376663169428975478, zero metadata/catalogue pixel decodes and
  one successful explicitly demanded texture decode. Initial mounting remains
  about4.4–4.6s; this patch does not solve mounting or implement background loading.
- One sequential unsampled GUI pair opens the same native original through the
  owned normal game selector/document window: installed A5.47 baseline11.422s,
  build-tree candidate9.125s. Both exit cleanly and retain the input SHA. Unequal
  selector/startup overhead and warm caches prevent attributing that difference
  solely to this patch; it is a launch smoke, not a cold-loading benchmark, painted
  latency measurement, Hammer comparison or human acceptance.
- Evidence stays local under `SourceBroom-build-checks/continuation-catalog`.
  No original map is written and no private asset/log is committed. **Only source
  and the adjacent build tree are updated**; the normal installed A5.47 executable,
  installed documentation/receipts, shortcut and single rollback are unchanged.
  Background/lazy mounting, painted interaction and longer sessions remain next.

## A5.47 — reported UI stalls and loading costs

- Owner A5.46 feedback: native editing works, but map loading and editing are
  extremely laggy. The earlier full-map model correctness streams did not test
  full-window interactive responsiveness. No human performance acceptance is
  inferred from them or from this implementation.
- Owned-process primary-thread samples, resolved against matching full PDBs,
  identify repeated whole-map native-visgroup polygon validation, VPK/index
  allocation, material catalogue lookup and inspector construction. No existing
  user window, system-wide trace, original-map write or screenshot is required.
- Visgroup inspection shares the existing exact unchanged-original geometry
  proofs and original-node index. Live identity, side-state, layouts and opaque
  checks remain fresh. Changed/generated geometry never borrows original proofs.
  Active drag transactions invalidate/freeze stale inspector actions but defer
  the expensive rebuild to the final boundary. A timer covers empty cancellation;
  non-modifying session visibility also refreshes synchronously at transaction end.
- Real native inputs, full unshown MapWindow and event delivery: eight single
  moves on Strata previously937–998ms each (median943ms); current Strata93–95ms
  (median94.43ms), Hammer++90–97ms (median93.98ms). Sixteen long-running drag
  steps per form take24–26ms (median24.16/24.17ms), with a93–95ms final commit.
  Native parse without game assets is about0.37–0.38s. Both14-assertion workflows
  return exact original native bytes after undo and retain unchanged input hashes.
  These use a test asset configuration and do **not** paint: not real-game
  rendered FPS, all-brush edit coverage, a cold-start test or unlimited-history proof.
- Archive component lookup/creation avoids repeated temporary suffix/prefix
  paths; archive opens avoid true-path reconstruction when only an entry is used.
  Normal unsampled, system-only-path GUI checks reach the same Strata document
  window in14.72s before vs8.86s after; Hammer++ after8.00s. Timings include the
  owned game selector when present. They are local sequential runs, not a cold
  storage benchmark or proof that every material/prop is ready. **Loading remains
  several seconds**; background/lazy game/catalogue work and painted latency
  remain performance gates.
- Current full Model362/162637, UI69/3775, FS20/1820, App50/2622,
  native-Windows GL21/2159 and Render28/256542 all pass. Public new UI controls
  prove no member-tree reset during intermediate drag steps, stale actions are
  disabled, and commit/cancel refresh correctly. Existing session visibility
  assertions stay intact. Filesystem controls preserve casing, trailing paths,
  file/directory collisions, payloads and indexes after512 sibling insertions.
  Earlier UI preference-rename intermittency is not declared repaired merely
  because this final run passes.
- Both retained A5.46 CSG VMFs pass the **current** ordinary Build-button path
  through installed Momentum VBSP/VVIS/VRAD to validated BSP25,21 assertions per
  form; no game launch or new gameplay/Hammer acceptance. A5.46 six complete
  vertex/edge/face history streams remain historical evidence, not re-dated here.
- The new deferred refresh initially broke two existing session-hidden display
  assertions. Both are fixed by the non-modifying final-boundary callback; the
  failed full run is retained. Profiler/tool setup failures are retained too.
  Local evidence: `a547-interactive-performance`; no private map/content/log is
  committed or bundled. The normal install is updated in place with one unchanged
  rollback and no new release folder/archive. Operator recheck is still required.

## Retained A5.45/A5.46 — native history and ordinary CSG

- The normal Convex Merge/Subtract/Intersect/Hollow commands now act on admitted
  ordinary brushes, not a converted MAP or replacement scene. Fresh identities,
  known cache reconstruction, Source lighting/object metadata, native groups and
  brush-entity ownership, empty-owner cleanup, save/reopen and exact undo/redo
  have public acting controls. Fresh primitives and later generations stay
  editable; clearing history disposes parked owners without invalidating live
  geometry. Every operation is one modifying history step.
- Genuine initial CSG RED:12 desired failures with72 controls still passing.
  Real-map qualification then exposed loss of input-side provenance on a hollow
  fragment. Source kernel reconstruction now retains literal matched-side
  bindings; no numeric tolerance/cache/ref guard is relaxed. Synthetic distant
  rotated geometry checks producer bindings and distinct native lighting counts.
- Partial/unknown caches, opaque fields, terrain, references, foreign input sides,
  ambiguous conflicting lighting and malformed/over-budget output stay guarded.
  A late-batch refusal leaves detached bindings and identity counters unchanged;
  the next successful operation matches a fresh control byte-for-byte.
- Replay checks exact native data before acting, including parked outputs.
  A separate fail-atomic Undo opt-in preserves retry history. Transaction replay
  restores any completed prefix/undone suffix; failure observers see restored
  history and cannot destroy an executing command or recursively replay it.
  Clearing/throwing observers and legacy default behavior have acting controls.
- Both supplied map forms retain **eight actual hollow edits** each, exercise
  merge/undo/redo and native save/reopen, with2,439 to2,481 brushes (**70 assertions
  each**). These are samples of CSG geometry, not an all-brush CSG certification.
  Both original input hashes remain unchanged.
- Both resulting native VMFs pass the normal **Build** button path using actual
  installed **Momentum VBSP → VVIS → VRAD**, with independently validated new
  **BSP25** outputs (**21 assertions each**). No game launch or new Hammer/runtime
  acceptance is claimed; unavailable original custom-material warnings remain.
- A5.45 removes measured repeated indexing/immutable-proof work while retaining
  current live ownership/admission checks. Complete **unsegmented** vertex/edge/
  face streams pass all **2,434 ordinary brushes in BOTH forms**, with five
  displacement guards and zero ordinary refusals. This is stronger than the
  earlier128-brush segments, not a claim about all possible long sessions.
  The final model binary repeats all six streams successfully:9,763 assertions
  each,132–274seconds per whole-map stream with at most two model processes.
  Inputs are SHA-unchanged. These are model-workflow timings, not measured GUI
  frame/drag latency or whole-startup timings.
- Current full **Model362/162637**, **App50/2622**, **GL21/2159** and
  **Render28/256542** pass; GL/Render use the native Windows platform. The new
  ordinary CSG UI test passes all eight normal/preview variants (**88 assertions**),
  including modal-tool gating, real QAction activation, byte-exact history and
  disabled preview actions. Full offscreen UI is **67/68,3734/3735 assertions**:
  the retained Windows QPreferenceStore AccessDenied rename remains unrelated
  and is not repaired/suppressed. An earlier full run also retained an intermittent
  dummy-tool fixture-input failure; isolated SourceBuild passes629 assertions.
- Development failures remain in local evidence: the initial unconditional CSG
  refusals, the genuine private hollow refusal, obsolete pre-feature refusal
  expectations (replaced by actual opaque-input guards, not skipped), an incorrect
  new-hull-material test assumption, and diagnostic-fixture/compiler setup
  attempts. These are not credited as passing runs.
- Local ignored evidence is under `a545-native-performance` and `a546-native-csg`.
  No private VMFs, derived maps or compiler logs are committed or bundled. The
  existing installation is updated in place and retains one rollback, not another
  release archive or per-map launcher.
- **Still open:** terrain CSG/topology/creation/power/group/entity cases and
  unsupported transforms; arbitrary/reference/opaque rewrites; missing custom
  assets, independent matching-Hammer comparison and full-map playthrough.
  Ordinary merge/intersection require a common immediate parent; interactive
  ceilings are256 inputs,65,536 input faces and4,096 fragments/outputs. They are
  explicit editor resource bounds, not Source compiler-format limits.

## Retained A5.44 — whole-world displacement duplicate/delete

- Whole displacement world brushes now use ordinary Duplicate/Delete, including
  native-template and generated owners, authored alpha/distance/offset data,
  known point_data/vertices_plus caches, unique IDs and exact command history.
  The closed proof validates raw nested metadata as well as projected geometry
  and original/generated side provenance; it is not an opaque-data bypass.
- Public desired ownership tests genuinely fail on the old implementation
  (25 desired failures;124 controls pass), then pass. Further independent sample
  edits on a moved copy, preserving save/reopen, original isolation, loaded and
  generated deletion and stable history are covered. Unknown/nested/duplicate/
  malformed metadata refusals act through the model commands and preserve
  geometry, selection, IDs and original input bytes.
- Real-map qualification exposed Strata's five64-bit allowed-vertex words. Classic
  Source's ten32-bit and Strata's five64-bit masks are validated losslessly and
  copied verbatim, including UINT64_MAX. Public unchanged13-format mask cases
  produce69 controls and2 desired failures before the fix, then all85assert pass.
  Overflow, underflow, fractions/exponents, counts, unknown row keys stay closed.
- The existing1,048,576 sample ceiling also covers session-retained generated
  terrain owners. Two individually admissible124-owner power6 lanes exceed the
  combined budget; batch failure leaves all node bindings and source bytes
  unchanged, and a later valid copy receives the first expected fresh ID.
- Both supplied Strata and Hammer++ versions: **all five terrain brushes**, not
  a sample, pass clone/move/delete/retained history/save/reopen and exact undo/redo
  (**542 assertions each**). Both original SHA-256 hashes are unchanged. Each
  export retains the five originals plus five independently moved terrain copies.
- Both such exports pass actual installed **Momentum VBSP → VVIS → VRAD** and
  validation of the new **BSP25** (**15 assertions each**). Owned staging only;
  no user/runtime map overwrite, no game launch, no new Hammer acceptance.
- Seven actual Release targets build with **zero compiler warning/error lines**.
  Final complete **Model348/159975**, **App50/2622**, **GL21/2159**,
  **Render28/256542** and **offscreen UI67/3654** pass. Desktop GL/Render tests use
  the Windows platform, not an offscreen software-render substitution.
- An additional full **native-Windows UI run remains65/67** (3621/3626assert):
  cross-pressed synthetic visgroup buttons and camera-inspector fixture-input
  open. These non-terrain failures are retained, not repaired, suppressed or
  relabelled a pass; their cause is not conclusively diagnosed. The separate
  complete offscreen UI run passes. Earlier known preference-rename failures are
  likewise not claimed fixed because they do not reproduce in this pass.
- Failed development/setup attempts remain: first wrong-shaped negative fixture;
  UI discovery without Qt DLL PATH; a broad tag run that accidentally included
  opt-in tests without their environment; and the first private-map harness's
  incorrect fixed undo-command count. The corrected harness records the exact
  actual selection/edit history span and still requires exact original bytes.
  Strata's original real mask refusal is retained as genuine product RED.
- Local proof: C:/HammerDream/SourceBroom-build-checks/a544-displacement-ownership.
  Private VMFs/logs are not committed or bundled. The normal installation is
  updated in place with current source/binary manifests and all receipts;
  existing A5.40 rollback remains unchanged. No new release archive or launcher.
- **Not completed:** terrain clipping/CSG/topology, mirror/nonuniform scale,
  creation/power/general sculpting, group/brush-entity ownership, unknown/ref
  rewriting, custom-asset completeness, long-history performance, independent
  matching-Hammer/visual or full-map runtime acceptance. See the prioritized
  [continuation plan](ROADMAP.md#immediate-continuation-plan).

## Retained A5.43 — complete ordinary-brush audit and actual normal-button runtime loop

- Genuine RED: the daily operation audit still refuses one ordinary brush after
  A5.42 movement passes. Public complete redundant-cache fixtures fail normal
  shape/ownership operations before the recipe fix. A complete known uniform
  cache can be rebuilt from validated target geometry for an intentional edit;
  exact carries and no-geometry-change preservation remain separate. Malformed
  formats, bad counts/indices, unknown fields, partial/mixed layouts, references,
  side-state registration and geometry bounds are not relaxed.
- Cached native group creation and ownership previously refuse. Closed layout
  admission now covers these caches in projection, group creation/clone/removal,
  grouped members and a grouped entity destination. Both schemas have public
  save/reopen/further-transform/history controls and acting malformed/foreign
  component refusals. Native groups are not flattened and unsupported components
  remain protected.
- Both supplied map forms: move/rotate/uniform scale pass2,439 brushes each;
  nonuniform scale/mirror/duplicate/delete pass2,434 ordinary brushes with five
  explicit displacement guards. Complete128-brush segments cover every original
  index for vertex/edge/face/clip:2,434 successful edits, five displacement guards,
  zero other refusals per operation/form. The all-history vertex/edge/face runs
  reached their600s supervisor bound; those attempts remain logged. Segmentation
  proves coverage, not long-session performance. Supplemental exhaustive group
  history stress also hits its bounds and is cancelled, not counted as passing
  all-brush group coverage; public group lifecycle and retained real-map group
  scenarios pass. Each completed command is undone and the original brush/
  modification state is checked; original inputs are unchanged.
- Both forms pass retained move/rotate/nonuniform-scale/UV/group/clone changes,
  preserving save, native reopen, continued grouped editing, repeated undo/redo
  back to original bytes and fresh brush/material/UV/entity authoring. Private
  input data is not a public fixture. Output is create-new and never an original.
- The actual production Build & Play button compiles the native-saved edited
  real-map copy through installed Momentum VBSP/VVIS/VRAD. Each stage is version
  checked; the runtime receives an identical new BSP25 without replacing a map.
  A genuine safe-name RED precedes preservation of sanitized map-mode prefixes.
  The runtime HUD confirms Surf mode for the unique `surf_` build.
- Native-window spot-check: the newly authored textured platform is visible;
  two stationary captures show an eye position64.03 units above its known top,
  rather than the previous lower floor. The tested window is tied to the unique
  executable/command line; only that window is closed normally. No global keys,
  process-name/PID kills or unowned window inputs. Earlier unsupported wait/RCON
  automation, native-separator test assertion and an outside-seal probe placement
  are retained, not counted as runtime passes. Compiler warnings for unavailable
  custom materials remain; dark original surfaces and full-map visual/gameplay
  acceptance are open. This is not an independent human/Hammer signoff.
- Installed normal EXE, system-only PATH: the raw VMF first opens the expected
  Source game selector. An initial wait-only45s smoke and90s investigation did
  not act that modal dialog and were stopped via original Popen handles. The
  corrected acting test selects Momentum through owned UI Automation, then the
  document acts in13.3s and exits0; the Hammer++ form acts in11.5s and exits0.
  Inputs and the complete installed payload remain unchanged. This is no claim
  that waiting/retrying fixed loading; first-open profile choice is still needed.
- Seven final Release targets build with no compiler diagnostics. Full Model
  344/344 (159095 assertions), App50/50 (2622), GL21/21 (2159), Render28/28
  (256542) pass. UI66/67 (3651/3652) retains the known QPreferenceStore native
  rename AccessDenied failure; no retry, skip or unrelated preference fix.

## Retained A5.42 — exact motion, incidence proof, stable startup and Windows save fix

- Genuine RED: full private-map movement audit refuses10 of2,439 brushes on
  A5.41; coherent synthetic cached-corner offsets beyond the local bound refuse
  vertex/clip edits. Exact movement is now separate from association; a complete
  shared-face incidence bijection can prove shape correspondence. Quarter-gap,
  cyclic/order, format/count/index, unknown/reference and geometry controls remain.
- Both supplied forms: all2,439 brush moves and material admissions pass; a full
  move saves/reparses/undoes/redoes. The exact reported brush passes vertex/clip,
  save/reopen, continued edit and ownership/history checks in both forms.
  Originals are byte-identical. This is not all possible topology operations.
- Hidden-parent UI construction has an acting unparented-show observer control
  and no unexpected top-level show. Owned native startup traces before the fix
  show multiple transient controls; after caller/stack parenting only MapWindow
  shows. No artificial wait/filter ships. Large-map opening still takes seconds.
- Complete same-folder external Tools++ discovery, Unicode/spaced paths, no
  partial mixing, unchanged game/runtime/target, per-game persistence, CPU-only
  family defaults and version mismatch refusal pass. An actual installed Tools++
  CPU compile of the authored sealed ramp passes all3 stages and each BSP20
  header check (17 assertions), source unchanged, no game launch/runtime promotion.
  The private map was not certified for classic Tools++; Strata25 stays enforced.
- The full-model save failure is not a visgroup defect: new diagnostics show
  Windows error3, temp length261. A dedicated long-parent save fails before the
  native extended-path fix. Atomic-save controls then pass including create,
  replace, recoverable backup, unchanged save, external-change/missing-parent
  refusals and no abandoned temp. The test's legacy cleanup initially could not
  delete its long backup; an explicit extended-path cleanup fixes the test itself.
  Full Model341/341,157182 assertions passes; no skip/retry/save-policy weakening.
- Final UI67/67,3612 assertions and App50/50,2622 assertions pass. Earlier known
  preference rename AccessDenied failures and all failed development attempts
  are retained, not fixed/suppressed. Independent Hammer/visual/runtime acceptance,
  unsupported native features and initial content latency remain separate.

## Retained A5.41 — normal native handle editing and real-map compilation

- Genuine pre-wiring RED: native vertex, edge, add/remove vertex operations refuse
  topology changes in both known cache schemas. Application VertexTool now runs
  both Standard and native VMF through real drag/remove/undo/redo operations.
- Typed registration preserves source ownership, allocates unique split side IDs,
  inherits lighting properties and stages complete-batch validation before any
  binding/ID publication. Late invalid entity contents leave the earlier brush
  and command-owned facets untouched; the next valid edit receives control IDs.
  Collated drags, repeated undo/redo, duplication and fresh brushes are tested.
- Cache correspondence uses disjoint quarter-gap neighborhoods, not an absolute
  unit cap. Multi-unit stale caches carry their shape on translation; intentional
  shape edits regenerate known caches. Bounds, unknown/mixed payloads, malformed
  counts/indices, noncyclic/ambiguous matches and geometry-reference guards remain.
  Negative fixtures exceed this actual local boundary rather than an old one-unit
  threshold; an earlier unanchored negative fixture changed a plane, not a cache,
  and is now anchored to the quoted cache value.
- Installed actual VMF inputs remain read-only. Both forms of the operator map
  pass25 sampled world-brush vertex/save/reopen/undo/redo checks (234 assertions
  each); the Strata clipping sample passes25/25 (5539 assertions), including its
  old refusal. These are samples, not unrestricted all-map/Hammer acceptance.
- An edited native copy first fails production preflight from repeated extension
  warnings exhausting maxDiagnostics. The regression test reproduces with2048
  blocks. Coalescing keeps exact counts/first source location, scans all entries,
  catches a later world error and still refuses distinct diagnostic overflow.
  The edited real map then compiles through actual installed Momentum VBSP, VVIS,
  VRAD to a validated BSP25 (15 assertions), original inputs unchanged; no game
  launched. Warnings remain visible and no source assets enter the public repo.
- Five real Release targets build without compiler warnings/errors. App2622/50
  passes. Earlier UI3469/66 passes; final UI65/66 retains three known preference
  rename AccessDenied failures. Full Model337/338 retains a save failure in the
  untouched native-visgroup test (isolated pass). No skip, suppression, retries
  for green or unrelated save-system fix is claimed. All failures remain logged.
- Full CSG, displacement creation/sculpting, human visual/Hammer and runtime
  collision acceptance remain separate. This delivery improves the default
  program; per-map launch scripts and source conversion are not prerequisites.

## Historical A5.39 — imprecise caches and entity hidden solids

- Red on A5.38 code: an imprecise cube refused move, rotate and clip in both
  schemas; in-tolerance offsets (0.9, 0.4) refused; an entity hidden solid
  blocked a world move and clip.
- Green: all pass; a move carries the precise point (68.02); out-of-tolerance
  offsets (1.5 on 64 units, 0.6 on 2 units) and non-solid hidden content refuse.
- Real maps: refusals for cache precision fell from 85 to 2 sampled brushes and
  for entity attachments from 40 to 2; 724 clips on 33 of 38 maps.
- VMF tests (120 cases, 24596 assertions) and full
Model335/App50/GL21/Render28 pass, UI64; seven targets build
with zero compiler diagnostics. Real maps: 724 clips on 33 of the owner's 38
maps saved, reopened and edited again (A5.38: 634 on 31); originals unchanged.
- One independent review: the kept-axis defect was reproduced and fixed; two
  calculated risks are in BACKLOG. An intermittent "Cannot exclusively create VMF
  temporary file" hit three unrelated save tests once; they passed on rerun.

## Retained A5.38 — clip and mirror Strata/Hammer++ cached brushes

- Red: on A5.37 code a cube cached on every side refused clip, corner clip,
  Both and mirror in both schemas (8 of 8) after an acting move control.
- Green: the same cases plus a centred mirror and a second clip pass, with each
  cache checked independently (polygon, winding, numpts first, start at plane
  point 0), untouched faces byte-identical, save/strict reopen/further edit and
  exact Undo/Redo. Partial and mixed caches refuse atomically, next IDs unchanged.
- Discrimination: a reversed-ring mutant passes reopen and re-edit and fails only
  the winding check (116 assertions); the centred-mirror review defect failed 6
  start checks before its fix.
- Real maps: 634 clips on 31 of 38 owner maps verified after save and reopen;
  originals unchanged. Refusal reasons are recorded in DEVELOPMENT.md.
- Full Model332/App50/GL21/Render28 pass; UI 63/64 only the known
  QPreferenceStore rename (not retried); VMF 117 cases/24132 assertions;
  seven targets build with zero compiler diagnostics. One independent review.

Not claimed: Strata/Hammer++ reopening of a clipped copy, vertex edits that
add faces, or brushes whose caches are imprecise (17% of corpus brushes).

## Retained A5.37 — mixed-power displacement position seams

- Red: against A5.36 production the promoted fixture (two power-2 tiles and a
  power-3 tile) failed only its eligibility assertion (12 assertions, 11 passed),
  after the same-power pair acted and the strict pair API refused the mixed pair.
  The same test case passes after the change.
- Focused core: all 21 SourceDisplacement cases pass (35537 assertions): analytic
  curves (powers 2/3, 2/6, 3/5, both frames and selection orders, native
  save/reopen), 2/3/4/6 three- and four-face corners against independently
  computed positions, protected-data refusals after an acting control, and a late
  world-bound failure that leaves every input unchanged; T-junction refusals, a
  change of finer-only samples alone, and a rotated inexact pair closed within
  1e-9.
- Review: one independent read-only review (predicate, control flow, saved
  data). Its T-junction finding was reproduced first: the unfixed planner
  admitted both layouts and the sew opened cracks of 4.0 and 1.0 units. The
  refusal makes both tests pass. Two calculated rounding quirks are in BACKLOG,
  not fixed.
- Discrimination: a mutant ignoring a second mixed-power edge match fails exactly
  the pair-level ambiguity assertion (77 assertions, 1 failed).
- Native inspector: 410 assertions pass, including a 2/3/4/6 four-tile corner
  through the button (64 + mean(4,8,12,16) = 74; fine-only samples at 69, 71.5,
  72.75 and 71.5), one command, no-op repeat, Undo/Redo, stale intent, Save As and
  strict/read-only-preview reopen.
- Full suites: Model330/UI64/App50/GL21/Render28 pass. The intermittent
  QPreferenceStore Unicode rename failure recorded at A5.36 did not occur in this
  run; it was not fixed or retried. Seven targets build with zero compiler
  diagnostics.
- Boundaries: all source hunks are in the sew planner and executor; reader, rebuild,
  transforms and serializer are untouched, so the A5.31 corpus evidence carries
  without a rerun.

Position sewing only. No re-powering, normal welding, neighbor generation, SDK or
Hammer parity, or human acceptance.

## Retained A5.36 — connected displacement position-seam batches

- Actual tests-only native inspector build0/runtime199:198 controls pass, ONE
  desired connected-three eligibility failure in OLD exactly-two production.
  Pair sewing ACTS/Undo restores bytes before that assertion. The EXACT SAME
  inspector SHA then passes281/1; current whitespace-only-formatted version also
  passes281, including three/four corners, one command, Undo/Redo/idempotence,
  stale eligible selection, Save As strict/preview reopen and read-only refusal.
  Original red/green bytes/logs retained; no compile/stale/silence credit.
- Focused core2888/13 passes: old pair behavior, independent common means and
  selection order, interiors/alpha/distance/topology/base preservation, native
  lexical roundtrip, no-op and original-at-mean member without new offset rows.
  Positive sewing precedes invalid/alias/partial/mixed-power/disconnected/
  non-manifold/tolerance-chain guards.64-mesh strip acts,65 cap refuses; maximum65
  grids sew and a later THIRD world-box failure leaves ALL originals unchanged.
- Initial core2644/2639pass/5fail were OWN new-test errors, not feature failures:
  four table expectations for original8 already at mean8, one nonuniform fixture
  from one-component vec initialization. Corrected expectations/explicitXYZ scale;
  product unchanged. Own C4456 shadow warning renamed, not suppressed; no runtime
  credit before warning correction. LSP caught own vec+= before compiling.
- CURRENT actual full Model322/App50/GL21/Render28 pass; full UI63/64 only the known
  untouched QPreferenceStore Unicode rename AccessDenied. Native inspector281
  passes in that full run. No skip/fix/retry for green. Fresh LastTest records
  classified; stale LastTestsFailed files are not current failures or deleted.
- Seven actual builds0 compiler diagnostics/six held code fingerprints. Complete
  direct parent review, changed-range format/UTF8/diffcheck and explicit LSP are
  not independent/clean-LSP/tidy/human/Hammer. Whole VmfDocument/File/Scene and
  SourceDisplacement read/derived-rebuild/transform+native-serializer suffix, plus
  private object fields, match A531. SOURCE checkout-EOL comparison only, never
  original/asset/evidence normalization. The whole displacement file DOES change.
  Retain corpus document38/strict35same3reasons/preview38, not fresh/re-dated;
  original38SHA, installed authored strict probe and portable checks stay separate.

Connected supported same-power2..64 POSITION seams only, one selected partner per
full base edge. No normal weld, neighbor generation, mixed-power resampling,
sculpt/create/power/topology or SDK/Hammer/compiler certification. No vertex layout
or shader change; retained A535 RGB evidence is not a new GPU claim. Keep whole
A5.35/A5.33/A5.25 recovery; complete native Source work continues.

## Retained A5.35 — bounded static material RGB modulation

- Schema-only actual build0/runtime289:228 acting controls,60 desired RGB parse/
  demand failures and ONE own wrong unknown-shader fallback assumption. Corrected
  control to existing refusal, no admission widening or credit for that failure.
- Parser/loader focused cases pass with literal RGB, byte-scale/color*color2/Patch,
  alpha/raw-buffer/budget/preservation and invalid/strict/unknown/coupled guards.
- With RGB metadata but OLD shared host/stages, actual desktop GPU3847 has3788
  controls pass/59 desired RGB failures at only3 channel assertions. Final SAME
  compiled test SHA3847/1 passes across five configurations +masked terrain;
  raw cutout/opacity/editor fades and ordinary/Q2/raw/null/disabled resets act.
  Five fragment arms use a fixture vertex stage/client arrays; separately, masked
  Face uses synthetic shared-cache Vertex values +REAL production holder/VBO.
  Neither is an actual native mesh/cache instance. No new vertex bytes.
- Full Model315/316 initially caught2 untouched scalar1 base-image checks; product
  now preserves that neutral omission, old test unchanged. At A5.35 delivery,
  Model316/UI64/App50/GL21/Render28 pass with matching actual Passed/zeroFailed.
  Seven builds0 compiler diagnostics,12 held code fingerprints. Shader/host/GPUtest
  unchanged by parser compatibility fix; retain3847 without gratuitous rerun.
- Changed-range format/UTF8/diffcheck, explicit LSP/direct parent review; not
  independent/clean-LSP/tidy/human/Hammer. Native source files remain unchanged;
  A5.31 body/corpus38/35same3reasons/38 proof retained, not rerun/re-dated. Fresh
  original38SHA/installed authored probe/whole-kit checks are separate boundaries.

Normalized static RGB only. Scalar exactly1 is legacy neutral omission, not general
scalar semantics. HDR/proxies/per-pixel tint coupling/complete gamma/shader/branch
parity remain unclaimed/guarded. Raw pixels/alpha/budget/geometry/layout/native-save
permissions unchanged. Keep whole A5.34/A5.33/A5.25 recovery. Source work continues.

## Retained A5.34 — bounded standard terrain blend-modulation masks

- Actual tests-only parser build0/runtime26:23 acting plain/two-layer/strict/refusal
  controls pass,3 desired mask admissions fail. No compile/input-error credit.
- Mask path/schema/storage/loading with OLD helper/Face stages builds0. Actual
  Windows/desktop GL has3587 assertions:3459 pass,128 failures solely the desired
  remapped RGB/fade checks. Normal Catch summary, not inactive uniforms or abort.
- Final helper/Face wiring passes the SAME test SHA,3587/1: uniform/spatial masks,
  R/G remap, B/alpha independence, zero-width stability, fade, following ordinary/
  two-only/disabled paths, unit1/unit2 binding and active/client cleanup. Five
  existing fragment configurations still act. These are SYNTHETIC shared cache
  Vertex values +actual production holder/VBO/Face stages, NOT an actual native
  mesh/cache instance; older "native GPU" shorthand is clarified on that basis.
  Separate native CPU/history/cache and BrushRenderer upload141 are not this arm.
- Literal three-VTF demand/Patch/budget controls act, including exact12-byte
  allowance and0/3/4/7/8/11 refusals, missing/broken masks, original fixture bytes
  unchanged. Lifecycle covers3 uploads/deletes, move/readiness/no-op and flat/data
  guards. Strict/base-only APIs, bad/duplicate/block paths, transforms, proxies,
  masked blending and enabled self-illumination stay refused.
- Full Model315/UI64/App50/GL21/Render28 pass, seven actual target builds0 compiler
  diagnostics; eleven code fingerprints held. Current LastTest has matching Passed
  records and ZERO Failed. CTest's old LastTestsFailed files survive success and
  were classified stale by timestamp, not counted as current failures or removed.
  Earlier preference245 rename failure remains historical, not fixed/suppressed.
- Complete direct parent review, changed-range format/diff-check and LSP inspected;
  not independent/clean-LSP/tidy/all-layout/human/Hammer. Own input/discovery/Qt PATH/
  guessed-target/CRLF-fixture/console-encoding failures remain recorded, not credit.
- Native VMF source files remain unchanged A5.33; its A5.31 reader/preserving-writer
  source-body proof and corpus38/35+same3 reasons/38 stay RETAINED, not rerun/re-dated.
  Existing checkout CRLF is not raw Git LF; no original/evidence bytes normalized.
  Fresh installed-loader/owned-probe/whole-kit checks are separate delivery gates.

No full shader/branch/DX/compiler/gamma, performance or new owner acceptance. A
zero-width interval chooses lower exactly at threshold; it is not a native-DX bit
parity claim. No vertex layout, map geometry, stored weight or authoring authority
change. Full Source support continues; whole A5.33/A5.32/A5.25 remains recovery.

## Retained A5.33 — same-power single-edge position seams

- Tests-only actual inspector build0 and runtime missing-button RED after120
  acting legacy/native base movement/height controls. No compile-failure credit.
- Model177/2 passes: same/reversed unique edge, absent offset initialization,
  unchanged interiors/distance/alpha/baseUV/triangles, lexical save/reopen, no-op,
  ambiguous/disconnected/partial/aliased/self/power refusal, maximum65x65 and
  atomic later bounds failure. Planner admission is not SDK neighbor/topology proof.
- Actual inspector170/1 includes one-command edge averaging, idempotence, Undo/
  Redo, stale selection before queued refresh, Save As/reopen/repeat save and
  actual readonly UI/backend refusal. New button starts disabled until valid
  selection notification/deferred refresh; tests connect before selection.
- Full Model314/App50 pass on eight held compiled fingerprints. Earlier UI64
  passed; latest full UI63/64 only has untouched known QPreferenceStore245 Unicode
  rename AccessDenied. No skip/suppression/fix or new isolated claim; seam170 still
  passes in that actual full run. Current targets build without compiler diagnostics. Own test-shadow warning renamed,
  not suppressed; failure/default-state/setup logs retained. Changed-range format,
  diff-check/direct parent review are not independent/clean-LSP/tidy/human/Hammer.
- Reader and serializer function bodies match A5.31 exactly; retain corpus
  document38/strict35+same3 reasons/preview38, not fresh runs. New batch seam
  writes use its existing offsets and structural emitter; loader proof is separate.
  A527 renderer/GPU results remain retained boundaries, not new equivalence.

No smooth-normal weld, neighbor generation, general sculpt/power/topology editing,
performance/compiler or full Source claim. Owner check pending in lextest.md.

## Retained A5.32 — read-only capture into a live camera draft

- Tests-only Root UI build0 and missing-capture runtime RED after35 acting native
  camera/history/view/input assertions; no compile failure or test toggle.
- Native-camera UI175/3 and full UI64/App50 pass. Actual owned-window focus routing
  is simulated through Qt's signal; active3D captures eye+absolute64-unit look,
  active2D refuses. Capture fills the draft only; map count/redo/native bytes and
  view stay unchanged until explicit Apply acts; Undo restores. Invalid/no-provider and guarded modes deny
  fields/writes; capture cancels older pressed write intent. No FOV/roll import.
- Nine UI-only compiled fingerprints, zero compiler diagnostics, changed-range
  format/diff-check and direct parent review; no independent/clean-LSP/tidy or
  human/all-layout/Hammer claim. The known preference rename passed THIS full run,
  not a fix; retained failures stay open. Core/reader/serializer/shader/flags are
  unchanged: retain A531 Model312 and corpus38/35+same3 reasons/38, not fresh runs.
- Whole portable/native smoke and clean installed-loader evidence are separate
  delivery records. No original data or old profiles/kits are overwritten.

Full Source remains incomplete; see pending small owner check in lextest.md.

## Retained A5.31 — independent per-vertex XYZ offsets

- Tests-only actual inspector compiles0/no diagnostics and runtime RED follows64
  acting legacy distance/alpha/init/history assertions: missing offset Apply.
  Separate alias regressions show unsafe typed alpha/offset authority. No missing
  C++ API/compile failure, test toggle or suppression counts as the falsifier.
- Final offset Model449 across3 cases passes: one-vector lexical surgery, exact
  parsed no-op/revert, immutable original, derived geometry/normals/bounds/picking,
  independent distance/alpha/baseUV/triangles, invalid atomic rollback, row provenance,
  explicit absent-only initialization, full65x65 budget and protected empty/partial/
  aliased/malformed data. Alpha alias regression is included among six related
  model cases totaling1153 assertions. Independent admitted base motion composes.
- Production history includes absent and original complete tables: edit/init undo/
  redo, collation boundary, Save As/reopen/repeat save and later base movement.
  No-op/refusal retains redo; no/plain selection and read-only preview refuse.
  Both newly initialized alpha and offset tables share ONE parent append; original
  input and unknown tokens/IDs remain unchanged. No SDK/Hammer claim from self-read.
- Actual inspector116 includes partial protection, independent field drafts,
  frozen pressed XYZ, stale row/backend and selection refresh before queued widget
  refresh, cross-button releases, initialization and undo/redo. It does not stand
  in for an owner visual check or all-layout/read-only-UI matrix.
- Full Model312/App50 pass. UI63/64 has only untouched known QPreferenceStore Windows
  Unicode-fixture rename (existing379 site). Prior A530 isolation remains retained;
  no fresh isolated pass/fail, skip/suppression or64/64 claim. Five targets build0
  with zero compiler diagnostics on nine fingerprints; changed-range format,
  diff-check and complete direct parent review are not independent/clean-LSP/tidy.
- Fresh current production checker corpus: document38/strict35+same3 refusal set
  AND reasons/preview38; acting generic value-edit probes38/35/38. All38 original
  hashes unchanged. Clean installed binary/loader proof is recorded separately at
  delivery; no external offset authoring, original writes or new GPU equivalence.

Own combined-table overlap was fixed in the displacement structural seam, not by
weakening the preserving emitter. Own missing direct UI test include was fixed,
not counted as runtime RED. Full Source, arbitrary-deformation compiler validity,
sculpt/sew/new/power/normal edits and matching Hammer/human remain unproven.
Keep whole A5.30/A5.29/A5.25 recovery; see lextest.md.

## Retained A5.30 — scoped LIVE camera records and active-camera persistence

- Actual13-file protected read-only prototype builds0, zero diagnostics; source/
  fingerprints retained. Runtime scene8/9, history6/7 and RootUI6/7 expose the
  missing writer/panel after existing entity edit/undo and camera-reader controls
  act. No compile failure, test toggle or raw-index bypass counts as RED.
- Final new Model262/10 and LIVE RootUI136/3 assertions pass: pose/record CRUD,
  absent/-1/selected activation, delete-before-active remapping, explicit clear,
  pure creation/deletion/recreation, exact lexical no-op/refusal/undo, staged
  non-consumption, stale/foreign/duplicate/reordered/bad-later requests, scope-preserving
  move/replay, generated entity ID independence and camera/cordon/root composition.
  Production history Save As/reopen/repeat save retains original input; refused/
  no-op calls preserve redo. Preview/version/non-native authoring remains denied.
- Actual UI freezes pressed scope/row AND field intent and pending-button identity.
  Stale row/backend refresh and cross-button release cannot retarget a request;
  invalid drafts/no-op do not write. Eye/heading of the actual perspective view
  remain unchanged during metadata authoring. Saved Tools remains saved/read-only.
- Current full Model309/App50 pass. Regular offscreen UI is63/64, NOT64/64: untouched
  known QPreferenceStore Windows Unicode-fixture rename fails, also isolated.
  No test skip/suppression or unrelated repair. All new camera UI cases pass.
  Five actual build targets have zero compiler warning/error lines on17 compiled
  fingerprints. Direct parent review is not independent or clean-LSP/tidy proof.
- Fresh current production-checker, system-only PATH: document38/strict35+same3
  refusal set AND reasons/preview38; actual generic value-edit probes38/35/38.
  Original38 SHA unchanged. This proves the changed Scene constructor/serializer
  boundary, not every external camera mutation, Hammer or shader equivalence.
- Own by-value-vector-accessor compile error was fixed, not counted as runtime RED.
  Link OOM was environmental commit pressure; only proven current-host auxiliary
  ownership was stopped, peers/game untouched and flags unchanged. cp1252 capture/
  console exceptions were corrected at the bytes/ASCII-summary seam; raw actual
  CTest failure logs retained. No fabricated suite pass or preference fix.

No capture-current-view, viewport motion, projection/FOV or arbitrary unknown camera
fields; no full Source/branch/Hammer/human/all-layout acceptance. Renderer/GPU are
retained A5.27 boundaries. Whole-kit/native smoke and pending owner checks remain
separate evidence; see lextest.md.

## Retained A5.29 — direct saved tools without compile or autosave authority

- Actual tests-only Tools115/116 reaches real rights/discovery/approval before
  failing the absent target selector. Corrected Root18/22 has four missing-action
  failures across saved editable/readonly and new native/non-native documents.
  The first new-native fixture lacked the required profile starter; adding an
  owned binary starter fixes the fixture, not the product. Failed logs remain.
- First implementation Tools132 passes; Root53/54 exposes the genuine exact-path
  readonly filter omission. Whitelist ONLY Source Tools, not Run/Compile/Launch.
  Final native Qt QAction -> SourceTools -> root camera75 assertions pass: saved
  eye and view act, repeat entry reuses the dialog, readonly build commands stay
  denied, new/non-native guard works even on direct controller calls. Unsaved
  live serialization/modification count and original binary file stay unchanged.
- Target changes clear plan approval, invalid target blocks discovery, existing
  Generic/CSS20/Strata25 validators remain and global build settings stay unchanged.
  Metadata reading does not need compiler/launch or rights consent.
- Final product/UI build has zero compiler warning/error lines. The own shadowed
  test variable was renamed without suppression. Full regular offscreen UI61/61
  passes on eight compiled code fingerprints and complete direct parent review.
  Initial Catch discovery without Qt PATH and empty-hunk formatter range errors
  were infrastructure, not feature RED. Omitting the prior offscreen UI contract
  caused the existing shown-visgroup test to lack native shader resources; the
  supported invocation was recovered and restored. This was NOT established as
  intermittent preference IO; old failures remain, no unrelated product repair.
- No new metadata/activecamera/native-authoring, geometry, rendering/performance,
  full-Hammer or all-layout acceptance. Prior App50 (A5.28), Model299/Render28/GL21/
  GPU2693 (A5.27) and native38/35+same3/38 controls (A5.26) remain retained, not new
  or re-dated measurements. Existing preference rename issue is not proven fixed.

Whole-kit native smoke, exact source/artifact receipt and small owner direct-menu
check are separate boundaries; see lextest.md. Full Source support is not complete.

## Retained A5.28 — readonly saved camera view navigation

- Actual proto/default-only Tools78/80: old eye/control forwarding acts; new
  buttons absent. Concrete MapWindow19/22: actual eye position moves but two
  requested headings remain unchanged. The third failure is a fixture oracle,
  not product corruption: text-mode TestEnvironment creates CRLF while expected
  source was LF. Binary native fixture fixes only that mismatch; logs retained.
- After wiring, Tools118 and actual MapWindow26 assertions pass. Known eye+look
  direction is normalized in double before float conversion. Safe oblique,
  vertical, close-at-large-eye and tiny valid targets act; invalid/out-of-range/
  missing/degenerate/nonfinite targets do not emit. Legacy eye-only stays separate.
- Concrete camera checks cover opposite/vertical heading, existing world-up
  fallback, pending position-animation replacement, zoom preservation, legacy
  calls and unchanged map modification count/native serialization/file bytes.
  Qt dialog forwarding and root API are separate actual arms, not a claimed
  single clicked-through GUI/whole-Hammer camera-state acceptance.
- Two actual product/UI consumers build with zero compiler warning/error lines.
  Full UI60/60 and App50/50 pass on18 matching code fingerprints. UTF8 changed-range
  format/diff checks and complete direct parent review are not independent review,
  clean clang-tidy or new human/Hammer acceptance. Preference issue remains open.
- This writes no camera metadata, active-camera field or native model/history.
  Projection/FOV are not imported. Compile/read-only/source budgets remain as
  before. No new native-authoring, rendering/performance or all-map claim.

A5.27 Model299/Render28/GL21/GPU2693 and A5.26 VMF38/35+same3/38 remain retained
unchanged-boundary evidence, not new/re-dated A5.28 runs. Current portable proof
and optional owner view check are separate; full Source support is not complete.

## Retained A5.27 — bounded scalar opacity in demanded material rendering

- Before semantics, only defaulted schema fields/tests: actual Model64/81,17
  expected scalar-admission failures with ordinary translucency/raw-image controls
  acting. Desktop synthetic shared-Vertex/production-holder/VBO GPU2661/2693: exactly32
  new red/blue failures for ignored0/.25; factor1 and prior controls pass. This is
  not client-array/stub proof. First test API copy error and offscreen-plugin GL
  creation failure are retained infrastructure attempts, NOT product RED.
- After wiring, material136, brush/prop10224 (flags, Patch, skin, no-cull, reference
  and opacity permutations), and shared-Vertex desktop GPU2693 assertions pass. Pixels
  exercise0/.25/1 with alpha255/128; blend/depth-mask restoration and null/plain
  following-state reset act. Existing five fragment programs and real packed
  production Face path remain covered; not full native prop vertex-stage proof.
- All13 C++/shader fingerprints match tested source. Seven-target actual build
  has zero compiler warning/error lines. Full Model299/UI59/App50/Render28/GL21
  pass. Prior intermittent Windows preference failure remains unfixed. UTF8
  changed-range format/diff checks and complete direct parent review are not
  independent review, clean clang-tidy or human/Hammer acceptance.
- Explicit translucent basic preview only; strict/nontranslucent/cutout/terrain/
  malformed/repeated/block/proxy policies remain. Scalar0 is not cutoff sentinel0
  or terrain blend weight. Raw decoded bytes and image budgets remain unchanged;
  no catalog decode, native geometry/save authority or performance claim.

Standalone upload141 and A5.26 VMF38/35+same3/38 original-preservation evidence
remain unchanged-boundary controls, not new/re-dated A5.27 measurements. The current
checker relink differs in bytes; no identical-binary assertion. Current portable
installation and new owner view/Hammer observations are separate real boundaries.
Full Source support remains in progress; pending human checks are in lextest.md.

## Retained A5.26 — explicit table creation without geometry widening

- Actual partial wiring: Core80 passes; Map54/55 and UI45/47 fail at explicit
  initialization while distance controls act. Passing the existing structural
  sink advances Map72/73 and UI61/62. The UI exposes same-node command collation;
  the Map clone-positive oracle incorrectly assumed existing displacement clone
  support. Source/documented clone guards were inspected and kept unchanged.
- A stored default-true collation option lets only initialization opt out in
  both directions. Normal scalar edits still collate. The corrected clone arm
  proves a plain native clone acts and displacement clone refuses before/after.
  No native identity/geometry/opaque/reference authority was relaxed.
- Final actual focused **Core80 / Map124 / UI64 assertions** pass. A wrong Core
  regex previously selected no tests and was caught; only the corrected exact
  title with --no-tests=error counts. Failed green-named logs are not green proof.
- Actual seven-target product/checker/test build has zero compiler warning/error
  lines. Full **Model298/298, UI59/59, App50/50, Render28/28, GL21/21** pass on
  the same15-code-file fingerprints. Prior intermittent preference rename failure
  remains unfixed/not erased. Full direct parent review and changed-range UTF8
  format/diff checks are not independent review or a clean clang-tidy claim.
- Absent power2..6 tables initialize; complete/present empty/partial/unknown data
  does not. Source bytes, fractional weight, Save As/reopen, separate undo/redo,
  original inputs, positions/base positions/normals/indices/bounds/picking and
  subsequent native translation have acted controls. Read-only, ordinary/multiple
  faces and stale selection stay guarded. No painting/sculpt/topology/duplication.

A5.25 upload141/GPU2597 remain valid unchanged-boundary evidence, not new A5.26
runs. Installed package/corpus/portable checks are separate real-boundary records.
The owner confirmed A5.25's same-map view; A5.26 controls and Hammer semantics
remain pending in ../../lextest.md. Full Source support is not complete.

## Retained A5.25 — actual packed vertex upload

Owner observation: A5.24 scattered vertices and the map was not usable. Root
cause is verified at the production boundary: cached vertices36bytes, holder/
copy/GL stride32bytes. Prior shader/client-array controls were insufficient.

Actual pre-fix runs show the size mismatch, corrupt uploaded attributes and wrong
packed-VBO pixels. Both then suffered a separate test teardown contract, so their
abnormal exit is preserved, not presented as a clean counted RED. After correcting
only test cleanup and sharing the complete cache type/typed production copy,
**141 production-upload assertions** and **2597 real-GPU assertions** pass with
exit0, including actual position/normal/UV/weight bytes and four geometry/blend
pixels. Four affected product/checker/test build targets have zero warning/error
lines. Full affected Render28/28 and UI59/59 pass; the old intermittent preference
issue is not proven fixed. Model296/GL21/App50 are retained unchanged-source
coverage, not newly measured A5.25 runs. Native source/geometry/edit/save guards
remain unchanged. A hash-verified
copy of the supplied map loads strictly; the original and copy are unchanged.

The owner confirmed the requested A5.25 same-map geometry/edges view in
../../lextest.md. That observation does not confirm other editing, performance,
maps or Hammer behavior. A5.24 stays a failed candidate, not a fallback.

## Retained A5.24 — bounded two-layer terrain preview (known broken upload)

- Actual compiled PARTIAL wiring contains the parser/dual demand budget/private
  child lifecycle/VBO/production binding helper and tests; Face host/stages are
  still old. **2545 GPU controls pass**, including old five-shader alpha/culling
  checks and the real Face vertex/primary pixel, before one missing new uniform
  yields **two nested contract failures**, observed exit42. A missing test include
  and the original expected-exit1 wrapper mismatch are preserved separately, not
  called product RED. No uniform guard or failure policy was weakened.
- After wiring the real Face host and both stages, the same native-context GPU
  case passes **2580 assertions**. First/intermediate/second RGB, raw child alpha17
  not becoming terrain weight/opacity, separate editor fade, following plain
  reset, saved unit1 binding, active server unit and client-unit0 cleanup act.
- Parser22/demand25 controls verify explicit opt-in, default/base-only rejection,
  safe complete second paths, Patch inheritance, both image bytes, one remaining
  retained-byte budget and unchanged VMT input. Child76 controls verify single
  image parity, loaded/unnested ownership, ready/upload/drop and metadata guards.
  Native cache/history117 verifies ordinary0 and terrain0/128/255 plus scalar
  update/undo/redo without geometry or preserving-save permission changes.
- Actual final seven-target client/checker/test build has **zero warning/error
  lines**. Full **Model296/296, GL21/21, UI59/59, App50/50, Render28/28** pass on
  the formatted20-code-file cut. This current UI pass does NOT establish that
  the known intermittent Windows preference rename failure is fixed.
- Complete20-file direct parent review/source fingerprints and explicit-UTF8
  changed-range formatting identify the cut. Existing LSP modernize hints remain;
  no independent-review or clean clang-tidy claim. Installed package/corpus receipts
  are separate real-boundary evidence, not inferred from source tests.

Only the brush demand path opts into basic WorldVertexTransition. Shared UV linear
blend is not modulation/independent transforms/proxies, bump/detail/specular,
lightmap/model parity, paint/smoothing, row creation or topology. Default strict
material modes and all native geometry/save guards remain. Human appearance and
matching-Hammer checks remain pending in ../../lextest.md; Source support is not
complete.

## Retained A5.23 — stored alpha without geometry or permission widening

- Actual compiled PARTIAL-wiring RED has API, owning row bindings, local setter
  and Map route present; the existing emitter refusal/missing UI remain. Model
  **180 assertions /176 controls pass /4 desired failures**, UI **24/23/1**. Old
  distance and local alpha controls act. This is not an all-code-withheld/stub RED.
- After the bounded emitter/UI changes, focused **2Model/1UI** pass. Actual final
  four-target client/checker/test build has zero new compiler diagnostics; full
  **Model294/294** passes. Full **UI58/59**: ONLY the unchanged Windows
  QPreferenceStore Unicode-fixture rename AccessDenied fails. The current log
  was inspected; this known prior failure is preserved/unfixed, not waived or
  repeatedly rerun to claim59/59. The new inspector case passes.
- Nine source files match explicit-UTF8 changed-range formatting; final source/
  four-executable hashes and complete **669-line parent review** identify the
  cut. No independent alpha review claim. Actual-source clang DB refreshed from
  **889 TUs/30 Release CL logs** after bounding compiler concurrency. Core has
  modernize hints, not C++ errors; this is not a clean clang-tidy/self-test claim.
- A fractional alpha changes ONLY its bound original numeric token. Stable
  Save As/reopen, no-op, exact undo/redo and untouched original bytes act through
  Core and Map. Positions/base positions/normals/indices/bounds and raised ray
  picking remain unchanged; a subsequent supported translation still works.
- Missing/partial rows refuse alpha creation while acted distance editing remains
  available. Same-value foreign alpha row text, invalid coordinates/range,
  ordinary/multiple-face selection and stale queued UI indices remain guarded.
  Actual Qt Apply, no extra no-op history, undo/redo and65-to-5 selection refresh
  pass. Existing frame/corner/elevation/vector/cache/world/opaque/topology checks
  are not relaxed. No material/shader blending or paint/smoothing implementation.

App50/Render28 remain retained A5.21 evidence, not new alpha results. Installed
corpus/portable receipts are refreshed only at the real new-reader boundary;
source checks alone do not claim installation. Owner control/weight/Hammer checks
in ../../lextest.md remain pending. Full A6/Source support is not complete.

## Retained A5.22 — own-record RGB without implicit defaults

- API/tests compiled BEFORE product wiring, zero new compiler diagnostics. Actual
  ModelRGB **169 assertions / 123 controls pass / 46 desired failures** and actual
  UI **6 / 5 / 1** retained: existing rename/save/undo acted before desired RGB.
- First wired3Model+1UI cases pass. A5.22 full **Model292/292**, **UI59/59** and
  actual client/checker/test4target build pass with0new compiler diagnostics.
  A5.21 **App50/Render28** are retained history, not rerun/current RGB claims.
- Tested6-file source/executable fingerprints and complete721-line parent review
  delta identify the cut. This was direct parent review, not independent review.
  All6 sources match clang-format with explicit UTF8; the earlier mixed cp1252
  preview changed no source. Fresh LSP has no C++ errors; prior tidy/self-test
  limitations are not a clean-LSP claim.
- Controls exercise parsed noncanonical no-op, known/absent/new-draft color,
  own/moved-root/retained-child emission, stable save/reopen and exact undo/redo.
  Malformed/repeated scalar color blocks ONLY RGB while acted rename preserves
  raw bytes and an independent sibling accepts RGB. Invalid channels, foreign/
  deleted target and forged expected state refuse before publish.
- Actual UI verifies current RGB, separate explicit Set, name edits not applying
  draft values, missing field not silently becoming white, one-command history,
  Save As/reopen and press-time stale-row refusal. No member editor.color,
  visibility, geometry ownership, automatic classification or policy widening.

Portable/installed corpus receipts are separate from source validation; refresh
at that real boundary. Original corpus remains read-only. Owner/Hammer checks in
../../lextest.md are pending; RGB authoring is not object tint/full Source support.

### Existing plain-brush affine clarification — no product change

A separate VmfMap section on unchanged A5.22 production code runs actual
scaleSelection(2,1.5,.5), shear transformSelection and X flipSelection, each with
UV lock off/on. All six arms act changed geometry, independently verify plane
covariance and locked texel mapping, preserve native bindings, Save As/reopen/
stable bytes, exact undo/redo and original input. Actual Model target build0new
compiler warnings and the existing VmfMap case pass. Only tests/docs changed;
no new alpha, transform implementation or repeated full-suite claim. Global
nonuniform/shear/flip wording is narrowed to the displacement/cache/opaque/prop
restrictions it actually describes. This is not arbitrary topology/world-bound
permission or independent Hammer/visual acceptance.

## Retained A5.21 — manual visgroups, native visibility and replay

Current final post-review production:

- Full **Model289/289**, **UI58/58**, **App50/50**, **Render28/28** pass. Existing
  product/checker/API targets build with zero new MSVC diagnostics. Source and
  executable hashes identify the tested cut; later installation is a separate gate.
- Four serial model/projection/Map/UI leases were individually parent-reviewed.
  A fresh whole-family code review blocked on two P1s and one P2. Actual compiled
  pre-fix controls reproduced them: early-child UI reparent9 assertions/7controls/
  2fail; Both stale metadata replay64/46/18; ordered-reference save10/8/2. Parent
  fixed the request order, operational+semantic replay preflight, and reference
  emission order. Focused independent post-fix review found no remaining blocker.
- Source0002/canonical2 and numeric-duplicate rows resolve by registered scoped
  handles, not numeric aliases. Actual selection assignment, live observations,
  protected duplicates and raw original ID spelling are covered. Press/release
  document/row/button changes refuse, hidden-member metadata recovery is explicit,
  and the actual MapWindow's scroll/bounded-name controls act at normal bounds.
- Native wrapper/manual/automatic and inherited causes remain separate from
  ordinary session visibility. Actual session Hide/save/Undo updates the UI and
  preserves source/native revision. Three obsolete legacy save-throw expectations
  were corrected ONLY to exact-byte persistence; native-wrapper and operational
  clip/opaque/provenance negatives remain. No default failure-policy waiver.
- Terminal removal, parked activation, stale/foreign handles, semantic replay,
  true no-op, unknown/protected branch locality, native selected/showHidden vetoes,
  tree append order, membership8,7 roundtrip and exact full undo have acting controls.
- Both original point_data and Hammer++ vertices_plus cached ownership chains
  pass **128 assertions** on current production (move/clone/further move/reclone/
  delete/save/reopen/undo/redo). All original input hashes remain unchanged.
- Current read-only corpus: **38/38 document**, **35/38 strict scene** (identical
  three refusals), **38/38 explicitly partial preview**. The in-memory surgical
  value-edit control acts; all38 original SHA256 values remain unchanged. This is
  load/metadata evidence, NOT universal geometry/Hammer/branch acceptance.

Historical intermediate failures remain evidence, not final passes: the first
whole Model286/287 exposed two obsolete session-save generator expectations;
UI source gates included composed runs and one known untouched QPreferenceStore
Windows rename AccessDenied failure. The current full58 pass does NOT establish
that preference bug is fixed. Clangd parses current ASTs without source errors,
but its feature self-tests exit nonzero; this is not a clean-LSP claim. Test-only
parked-Back lifetime and hidden-ancestor layout oracle mistakes were corrected,
not converted into product RED or policy exceptions.

RGB/wrapper/automatic flag authoring, automatic classification and reconstructed
Hammer-checkbox semantics remain unsupported. Protected/opaque/cache geometry
guards are not widened. Owner/Hammer appearance, real-map authoring feel and
independent compiler behavior remain pending in ../../lextest.md. Source/build,
commit/push, installed receipt and manual observation must be recorded separately.

## Retained A5.20 — closed ordinary polygon-cache ownership

Ordinary NON-displacement point_data/vertices_plus duplication/removal and safe
whole/partial brush-entity/addition paths use forced unchanged cache validation,
canonical source-owned side prototypes and exact operation-local block allowances.
Generated content/save and the entity-parent publication scan consume the SAME
closed-owner allowance; clipping=true retains default opacity. No global whitelist,
header, parser/schema/tolerance, displacement ownership or ID-policy change.

- Desired compiled synthetic RED210/202 controls/eight ownership failures and
  BOTH actual RED49/47 controls/two ownership refusals retained before wiring.
- Final focus **91/91**, ONE fullmodel **260/260**, final BOTH actual **128
  assertions** pass: production native-ID binding, acted move/clone/move/reclone/
  delete/repeated save/reopen/further ownership/undo/redo/exact source restore.
  Both original hashes unchanged; writes owned, no installed-original edits.
- Synthetic both-schema/no-cache and already-edited controls cover full/partial
  two-brush entities, child removal/owner clone/delete, fresh entity-parent adds,
  actual save/reopen/second edit/removal/history/cache counts and stable IDs.
  Invalid later batch retains nodes/selection/history/count/dirty/bytes; nextID12
  and reserved unprojected IDs600/700 -> objects601..603/sides701..713 are checked.
- Unchanged malformed/mixed/misplaced/unknown caches; foreign/stolen/missing/
  duplicate generated side provenance; reference/root policy; hidden native-ID
  routes; current/destination group ancestry; displacement and actual clipping/
  registerClips remain refused. Plain uncached group/registered-clip controls ACT.
- Parent independently read the whole final production/test diff and matched all
  three frozen hashes. Intermediate findings (destination-group ancestors, no-op
  before Brush copy, all current prototypes covered/no live state on archived
  originals) are resolved with regressions; no focused blockers remain.
- Actual app/checker/App build0/zero new compiler warnings, App **50/50**. Rebuilt
  production corpus document38/strict35/preview38 retains EXACT three strict
  refusals/all38 original hashes. This is load/metadata, not arbitrary ownership
  or complete-map acceptance. No UI-source changes or fresh full-UI claim.

LSP has modernization hints and inherited later-test warnings, not a blanket clean
claim; actual compiler is the zero-new-warning gate. Human editor/Hammer/compiler
acceptance remains pending. Cached group/reparent/clip/topology and displacement
ownership remain guarded. Final receipt records installed provenance separately.

## Retained A5.19 — parsed terrain and validated polygon-cache composition

Production change is ONLY relocating existing immutable-before parsed displacement
side collection before the polygon preguard and passing that same set instead of
null. Later exact shared proper-similarity frame, base/mesh agreement, every plane,
structure and editsFrom validation are unchanged. No raw/unparsed mesh allowance,
new schema/tolerance/policy, matrix inference or other-operation relaxation.

- Compilable synthetic desired positive RED619/613 acted controls/six preguard
  failures; actual installed-input desired RED13/11 controls/two failures covered
  direct admission and real Map motion. All evidence retained before wiring.
- Early BOTH actual terrain-input GREEN **61 assertions**: production discovery
  requires parsed displacement AND native polygon, same native ID resolves H++;
  move/save/reopen/second ACTED move/undo/redo/exact source restore. No ordinary
  brush ID or equal-entry assumption. Original hashes unchanged, writes test-owned.
- Final affected **83/83** and ONE fullmodel **252/252** after final source, actual
  compiler0/zero new warnings. Separate/no-cache and both cache-schema controls
  cover typed translation/proper rotation/positive uniform scale, renderer position/
  normal, exact mesh frame and raw emitted normals/offsets/offset_normals rows,
  polygon motion, topology/alphas retained and acted reopened continuation.
- Tiny base-only/mesh-only pose, stale cache, unknown/raw/misplaced mesh, extra
  opaque/ref/root data, inconsistent exact multi-displacement frames, nonuniform/
  shear/reflection/unclassified transforms/topology remain refused. Invalid Map
  batches preserve independent entity/brush/selection/native IDs/history/dirty/
  counts/bytes. Only previously unsupported legitimate coupled positives changed.
- Parent independently read final three-file diff and checked frozen raw hashes:
  no focused blocker. Actual app/checker/App build0/newwarnings0 and App50 pass.
  Production load/metadata corpus38/35/38, same three strict refusals/all38 original
  hashes unchanged. These metadata checks are NOT arbitrary brush acceptance.

Test-only pointer/setter compile failure, stale-binary focus and two test-oracle
faults are preserved and NOT runtime RED evidence. Corrected cache-relative fault
injection and local brush lookup did not weaken production checks. LSP hints and
inherited later-test warnings remain; actual MSVC is the zero-new-warning gate.
Human terrain/visual/Hammer/compiler acceptance pending. Source/build evidence is
not a deployed artifact; final candidate receipt records clean installed provenance.

## Retained A5.18 — Hammer++ cache and inert-root admission

Thin schema-specific row parsing now supports implicit-order `vertices_plus` and
indexed `point_data` using one per-brush correspondence. Only EXACT validated
native block IDs enter the per-content opaque allowance; duplicate/mixed/malformed
blocks cannot borrow a side's approval. Default other-operation/ref/displacement
checks remain. No global transform guess, cache deletion or loader-authority change.

- Compilable early desired H++ positive RED32:31 acted controls including the
  original positive, one opaque-side failure. Side-only wiring then produced the
  expected ROOT-RED32/31 controls/one unknown-root refusal, both retained.
- Approved strict root wiring produced early BOTH-positive46 assertions; final
  actual Map opt-in **54 assertions** passes for original and native-ID-resolved
  H++ counterpart, including Save As/reopen/second ACTED edit/undo/redo/exact source
  restore. Both original input SHA-256 hashes unchanged, writes test-owned only.
- Final focused **80/80**, ONE fullmodel **249/249** after final code. Synthetic
  cache/no-cache translate/rotate/positive-scale/boundary/UV/material, surgical
  spelling, actual reopened edit and exact restore; malformed/nonfinite/noncyclic/
  duplicate/misplaced/mixed cache, cardinality, reference, mirror and other-operation
  refusals. Point-data behavior retained across shared tests.
- Safe-root/no-cache motion acts. Unknown/future/nested/duplicate/malformed fields,
  scalar known-root aliases, scalar+block root duplicates, color00/name00 slot
  aliases, nonempty LUT/texlight/backgrounds refuse. Map later-invalid batches keep
  brush, second entity, selection, native ID, history, dirty count and bytes.
- Roots admitted only by exact scalar schema: integer RGB0..255; nonnegative
  int32 sample/count-shaped values (ambiguous bounced/supersample/cubemap NOT claimed
  booleans); explicit toggles0/1; finite other scalars; paired LUT slots with EMPTY
  names; EMPTY texlight and EMPTY bgimages. All original root text stays raw.
- Parent independently reviewed final three source files and raw hashes; no focused
  blockers. Actual app/checker/App targets build0/zero new warnings and App50 passes.
  Production load/metadata corpus38/35/38 retains exact same three strict refusals
  and all38 input hashes. This corpus is NOT arbitrary brush-edit evidence.

An early test-only compile failure/stale-binary42-assertion run is NOT RED evidence;
fixed compilable desired subject and two runtime REDs above are the valid gates.
No UI-source change/full-UI claim; LSP observations remain hints/inherited warnings,
not a blanket clean claim. Same1e-6/cache-incidence/winding limits remain. Mixed
caches, mirrors/topology/clone/remove/group/reparent/clip, combined displacement/base
cache motion and unobserved root/resource shapes remain guarded. Owner/Hammer/
visual/compiler retry and full Source support pending. Final receipt records the
installed source/artifact/runtime hashes separately.

## Retained A5.17 — strict indexed face-polygon content edits

An owner reported a loaded VMF refusing brush-content edits. Actual production
VmfDocument/VmfScene entry lookup reproduced it after a real transform: nine
assertions, eight positive controls passed and the intended opaque refusal. Schema
was side `point_data` with `numpts` and repeated indexed xyz rows. The previous
corpus probe changed metadata, NOT brush geometry; its pass was insufficient for
this acceptance question. That distinction is now explicit.

- Synthetic predispatch RED:62 assertions,57 controls passed/five opaque failures.
  Final focused model **77/77**, one full model **246/246** at the final cut and
  actual original/Hammer++ combined Map opt-in **42 assertions** pass.
- Original requested brush: acted Map move, modification count, Save As, reopen,
  undo/redo/exact source restore. Variant resolved by production native ID, not
  equal entry number: different `vertices_plus` schema has an ACTED negative
  transform, unchanged brush/selection/history/count/native bytes/input controls.
  Both originals retain their SHA-256 hashes; only test-owned outputs are written.
- Independent cube/ramp controls cover cache/no-cache movement, proper rotation,
  positive nonuniform scale, material/UV and boundary changes with unchanged plane
  but changed polygon. A second ACTED reopened transform validates saved cache
  consistency; identical-brush validation would bypass the helper and is not proof.
- Strict count/index/finite/cyclic-bijection validation; malformed, duplicate,
  missing, out-of-range, nonfinite, noncyclic, unknown/nested/misplaced and
  mismatched inputs refuse. Mirror/topology/clone/remove/clip and combined
  displacement/cache base motion remain guarded. Later-invalid Map batch is
  mutation-free; exact unedited source and lexemes survive accepted edits/undo.
- Whole-brush rings/incidence/orientation mappings are computed once lazily and
  reused across cached faces; no numerical performance improvement is claimed.
  Full model was rerun only when parent-required production/test corrections
  invalidated the prior cut. Build/filter/test-oracle failures remain preserved.
- Parent independently reviewed the final three-file cut and verified raw hashes
  against the frozen worker report; no focused blockers remain. Actual app/checker/
  App targets rebuild0/zero new compiler warnings and full App **50/50** passes.
  No UI-source change or fresh full-UI claim. Standalone clangd fallback had no
  compilation database; actual MSVC gates, not that fallback, are authoritative.
- Rebuilt production checker remains document38/strict35/preview38, exact same
  three strict refusals/all38 original hashes unchanged. These are load/metadata
  checks only; brush evidence above is separately scoped to actual actions.

Known boundary: existing 1e-6 arithmetic cache/ring tolerance, unchanged whole-brush
face/vertex incidence and relative winding. No global opaque relaxation, stale
cache, loader-authority switch, branch/profile hardcoding or native ID allocation.
Hammer++ `vertices_plus` needs its own contract, not the point-data allowance.
Human editor/Hammer/visual acceptance and full Source support remain pending.
Installed package provenance belongs in the final candidate receipt.

## Retained A5.16 — live native cordon state, history and UI

VmfScene owns bounded cordon state with strict local admission, owning snapshots,
strong scene-scoped record/box handles, pure complete staging and semantic-state
replay. Original document/bindings stay immutable; surgical emission shares the
single generated-root append with new native entities/groups. Map requests never
use saved snapshots or row/name lookup as authoring authority.

- MODEL runtime RED: compilable live staging acted; 16 controls passed and three
  intended serialized deltas failed before dispatch. Final model focus14/371
  assertions and preservation/group gate59 pass.
- MAP/HISTORY runtime RED: nine controls passed/seven intended live/history/save
  failures. Final history10/229 assertions and one full model **243/243** pass.
  Changed/Unchanged/Refused results, semantic no-op, Save As/reopen/further edits,
  same handles on replay, stale/foreign tokens, native namespace and real open-group
  selection/context/index/bounds/visibility invariants are covered.
- UI runtime RED: 18 controls passed/six intended live/history/save failures.
  Final scoped UI **13/13**, 492 assertions, includes six cordon cases/174 assertions
  and seven retained inspector/window/action/group controls. Actual clicks/typing/
  press-release stale row/delete/undo/document replacement act, not only API calls.
- Optional fields and untouched invalid name bytes/noncanonical finite numbers are
  preserved; changed fields round-trip double precision. Multi-record/multi-box,
  legacy in-place restrictions, empty/final removal, later-invalid atomic refusal,
  new-controller plus new-native-entity root composition and local budgets pass.
- Private serializer helper was renamed `emitEdits` at three sites for Qt macro
  compatibility, not a macro/include-order workaround. Actual model rebuilt and
  focused **24/24**, 600 assertions, pass after rename; unchanged full243 was not
  rerun. Two retained window tests now reuse existing owned INI settings scope.
  Earlier unscoped pass results are not proof of settings isolation.
- Parent verified all20 code hashes against the final reviewed snapshot. Actual
  app/checker/App/UI targets rebuild with zero new compiler warnings; full App
  **50/50** passes. Final scoped UI13 is reused by exact source identity. Fresh
  independent review found no issues in the focused implementation.
- Rebuilt production checker: document38/strict35/preview38, same three strict
  refusal inputs and all38 original SHA-256 hashes unchanged. Probes act in memory.

No native object/side/group ID, scene node, selection, visibility, index or soft
bounds is changed by cordon editing. Unknown inside/duplicate/mixed/malformed
controllers refuse; unrelated outside data and original bytes remain. Preview
immutability and legacy geometry guards remain. No viewport clipping, compiler
region execution, automatic legacy migration, arbitrary observer/OOM atomicity,
full UI pass or universal Source compatibility claim. Human/Hammer/visual checks
remain pending. Portable installed provenance is recorded by the final receipt.

## Retained A5.15 — ordinary native group membership and safe replay

Supported loaded/new/duplicated nested groups, world brushes and whole ordinary
entities now act through the existing native Group/Ungroup model and UI actions.
Surgical membership/group-entry edits preserve VMF lexical ownership, repeated and
unknown fields, numeric spellings and unrelated bytes. Exact live undo/redo ordering
is distinct from deterministic lexical reopen ordering; no new member-order field
or TrenchBroom link ID becomes native authority.

Executed controls and review corrections:

- Runtime projection RED retained 18 acted property/edit/undo/raw controls before
  the missing loaded-group projection failed. Native group action gates then
  passed with stable IDs, nested membership, undo/replay and preserving saves.
- Ambiguous repeated membership retains every normalized candidate reference for
  component isolation. Block-form/mixed malformed group/visgroup/visibility fields
  refuse before publication; rejected operations do not consume identities/history.
- Added notifications cover nonoverlapping live subtree roots exactly once after
  placement, independent of parent addresses; property-index removal/lifetime and
  actual notification controls cover the previous duplicate-index risk.
- Registered parked replay validates native binding/link/support/visibility plus
  command-local lock state; Locked refuses while ordinary Inherited and explicitly
  Unlocked controls act. Current opened-group/ancestor Ungroup refuses pre-mutation.
- A later RED reproduced six unrelated-brush failures beside an ambiguous group
  with 266 other assertions passing. The private raw-record recognition fix leaves
  unsupported components withheld but permits independent GROUP, transform and
  Front/Back/Both; true opaque geometry-reference negatives still refuse. Raw bytes,
  allocator state, selection/count/history, undo/replay and reopen are checked.
- Final full model **219/219**, full App **50/50**, affected UI **5/5** pass. Actual
  app/checker/App/UI callers rebuilt with zero new compiler warnings. Fresh focused
  follow-up review found no remaining blockers. Earlier unrelated Fs/GL evidence is
  retained, not rerun or relabelled as a new A5.15 measurement.
- Rebuilt production checker: document38/strict35/preview38, exactly the same three
  strict refusals and all38 original SHA-256 hashes unchanged. Probe edits act only
  in memory; originals are never write targets.

Original runtime failures and correction handoffs remain in owned evidence. A valid
known empty group deliberately changed from an obsolete negative expectation to an
acted positive with its input unchanged; genuine foreign-input controls were not
removed. Budget ceilings remain checked, not dynamically exhausted. General
failed redo/undo/transaction policy and arbitrary observer/OOM atomicity are not
expanded. Owner/Hammer/appearance and complete Source compatibility remain pending;
portable boundary provenance belongs to the final candidate receipt.

## Retained A5.14 — native BOTH, one admission and actual preview parity

One compound command and staged scene admission split proper ordinary brushes:
Front keeps original identity, Back is a same-parent sibling with remapped stable
IDs and preserved native prototypes. Loaded/fresh/template/duplicate world and
plain-entity origins act. No-op/tangent subjects retain identity; mixed selections
retain unchanged subjects. Undo parks exact siblings, restores original selection
and excludes them from save. Redo validates live originals AND parked payloads and
restores the same nodes/IDs. Deterministic preserving save/reparse, continued
edits, multi-parent and refusal controls pass. Invalid mixed/hidden/opaque/ref/
displacement/owner/budget input refuses before predictable mutation. Actual object/
side ID-length and aggregate ID-byte refusal have allocator controls; million-entry
ceilings are checked, not dynamically exhausted. Arbitrary OOM/notification strong
atomicity is not claimed; local ownership reconciles attachment/removal unwind.

Parent preproduction Both RED12 and actual native preview RED24 (12 material/UV
mismatches + inheritedBoth12) are retained. Actual preview-vs-commit assertions
cover both orientations and first-nearest-normal ties, not just saved cut faces.
These repair an earlier evidence gap: post-commit checks alone did not establish
preview parity. Admitted default surface data is checked; arbitrary nondefault
SurfaceAttributes are not newly supported.

Both **9/9**, retained native/core **8/8**, ClipTool **4/4** (670 assertions), parent
full model **201/201**, full App **50/50**, and real app/checker/UI caller builds
pass with zero new warnings. Independent focused review found no remaining static
blockers. The unchanged private corpus remains38/35/38 with38 original hashes;
final installed portable/checker/archive evidence belongs to the candidate receipt.
Manual/Hammer and the untouched full-UI preference failure remain pending/unfixed.
Global failed redo/undo/transaction policies are unchanged; Both is not certified
retryable by inheriting single-output clip permission. Keep A5.13 as recovery.

## Retained A5.13 — fresh/duplicated/entity one-output clips and bounded retry lifetime

Visible fresh/template and duplicated plain brushes, world-owned or within a
supported plain brush entity, now use the same native Front/Back in-place command
before first save. Loaded-world controls remain. Acted native/tool tests check
geometry, live owner/visibility, solid/side identities, surviving source subtrees,
registered cut states, undo/redo, deterministic preserving saves and reopen.
Hidden/unsupported owners, opaque attachments/global references, displacement,
invalid mixed batches, arbitrary topology and BOTH halves remain refused.

A hidden-owner redo regression first reproduced two lost-history checks. A narrow
default-false command hook certifies only an already-registered native clip's
pre-swap validation refusal, reset before each attempt. The SAME parked command
then succeeds after owner repair with exact prior cut bytes/IDs and modification
count. Other failed redo/undo and transaction disposal remain unchanged.

Independent ownership review found no remaining blockers in that scope. The new
shared-core review then found a concrete notification-lifetime issue: a history-
clearing observer could destroy the restored command before later observers.
Safe shared destructor markers reproduced **15 failures** before production repair;
no freed command was read. A scoped local unique owner now retains only that
notified command until dispatch ends/unwinds, while all three clear routes remove
visible history immediately without resurrection. Recursive redo during dispatch
refuses. Normal/throwing clear/execute/store, later observer access, exactly-one
destruction and throwing-without-clear followed by real successful retry pass.
Focused independent follow-up review found no remaining scoped static blockers,
including actual ownership/guard analysis, not merely inference from test results.

Actual model/App rebuilds, core/native **8/8**, App ClipTool **3/3**, full model
**194/194**, full App **49/49**, and actual app/checker/UI caller builds pass with
zero new compiler warnings. The source-level private corpus remains38/35/38 with
all38 original hashes unchanged; final installed checks/hashes/portable windows/
archive provenance belong separately to the candidate receipt. Unchanged graphics
and earlier toolchain evidence remain retained, not rerun or re-dated. The known
untouched full-UI preference failure remains unfixed. Owner/Hammer acceptance is
pending; no full Source support or general release is claimed.

## Retained A5.12 — native ordinary one-output clip

Loaded visible ordinary world brushes use the real Map/ClipTool Front/Back path
in place, not delete/add replacements. Surviving native side bytes/IDs, original
solid ID, exact cut-side allocation, surgical removal/append, repeated clipping,
undo/redo, saving and reopen have acted geometry/serialization controls. Whole-
batch later-invalid/no-op/identity guards, opaque/global references, displacement,
wrong ownership and generic-swap/direct-save bypass controls remain enforced.
BOTH, generated/duplicated solids and brush entities remain deferred, not supported.

Independent static review found preview setup omitted a load argument and the new
App test lacked its filesystem test-utility link. Both seams were corrected before
parent compilation. Real model/App targets then built0 with zero new warnings;
first focused run exposed two test-helper child-count failures in reference/instance
arms. Native-ID target resolution corrected only that oracle, not production guards.
Corrected native model focus **4/4**, retained/native App ClipTool **3/3**, full model
**191/191**, full App **49/49** pass. Actual app/checker/UI callers rebuilt0 without
new warnings. The private38-file corpus remains document38/strict35/preview38,
same3 strict refusals and all38 original SHA256 unchanged. Existing graphics/body
shader evidence is retained, not a new clip visual or performance measurement.

Before the next candidate, a parent regression also reproduced **two** intended
preview/commit material and UV mismatches after an actual changed-bounds clip.
Copying the same nearest-normal attributes before clipping makes that control and
real ClipTool Front/Back attribute checks pass. Full model191/App49 and actual
app/checker rebuild remain green with zero new warnings; identity/guard logic did
not change. Compiler const-result/incomplete-face-header failures were preserved
and corrected; this is not a claim that LSP diagnostics alone proved compilation.

This is bounded candidate/source evidence, not an all-UI-green claim or owner/
Hammer acceptance. Final installed hashes/portable windows/corpus/ZIP provenance
belong separately to the candidate receipt. The known untouched full-UI preference failure
remains unfixed. The small copied-plain-brush human check remains pending in lextest.

## A5.11 uniform scale / bodygroups / transaction-path controls

Typed command intent admits only positive uniform native terrain scale through
both real Map APIs. Changed distance/elevation/offsets, retained direction magnitude,
sparse/default row spelling, shared similarity frames, numeric sample covariance,
UV cache/normals/indices, picking/bounds, undo, continued rotation/move/height edits
and native save/reopen have acted controls. Tiny nonuniform/general/shear/flip,
opaque references and unsafe numeric motion still refuse. A test stale face index
after oblique rotation was corrected by resolving the actual native side and
checking its original binding; this was an oracle fix, not a production pass.

Full-context native saves exposed Windows transaction names exceeding the path
budget. A valid248-character binary-input control passed its input checks then
refused temporary creation before the fix. Short PID/clock/sequence sibling leaves
now pass existing/fresh saves, exact backup preservation, stale-original refusal
and locked-promotion recovery. No safety checks were relaxed; this is not general
unlimited Windows path support. Native focus: **5,257 assertions/39 cases**.

Static body selection retains decoded bases/counts and all model memberships,
including blanks, without Cartesian geometry copies. Selected renderers, bounds,
picking, entity refresh and canonical caches agree. The original independent
review found duplicate GPU holders and default-body browser bounds. Parent
reproduced VBO8/16 versus expected4 in **14 assertions/1 case**, then weak shared
holders preserved four buffers across bodies/skins, released all with model data
still alive and rebuilt body0 to two then zero. Browser bounds now query the same
body as the renderer. Fresh focused fix review found no remaining blockers in
that scope. Body focus **2,748/6**, weak-array **63/1**; these are not an SDK-wide
memory/performance measurement or visual/browser acceptance.

Current normal suites: model **187/187**, graphics **21/21**. Actual affected app,
checker and UI ABI/callers rebuilt with zero new warnings; affected UI **129/3**.
Corpus remains document38/38, strict35/38 and explicit read-only38/38, all38
original SHA256 unchanged. Clean pinned portable staging independently opened
owned CSS and Momentum document windows with System-only PATH and normal exits0;
final installed hashes/runtime/ZIP provenance are recorded separately in the
candidate receipt. No desktop capture, foreground changes or owner/peer-window
manipulation were used; only the Popen-owned document HWND received normal WM_CLOSE.
Manual/native/Hammer/Source runtime observations remain pending in lextest.
The untouched full-UI preference rename failure remains unfixed, not all UI green.

## Retained A5.10 native rigid rotation / finite preservation controls

Actual Map controls rotate a native raised quad by quarter/oblique angles around
a pivot with both UV locks, then pick, undo/redo, translate, distance edit, Save As,
reopen and save again. Cache controls inspect submitted positions/normals/base-UVs
and retained indices. Two-displacement controls admit one whole frame but refuse
later-only or different nonzero frames, including tiny motions; mesh-only/base-only,
opaque attachments/native references and generic/scale/shear/flip remain guarded.

Rotated start/corners are points, authored vectors are vectors, scalar fields and
sparse/unchanged numeric spelling remain retained. Malformed previously ignored
offset-normal rows still load/translate unchanged but refuse rotation. Parent
reproduced finite cancellation that deformed samples and added pre-publication
matrix covariance. Independent review then found unused offset-normal overflow:
actual Core/Map red **357 assertions/2 cases**, then finite vector/provenance/output
checks yield **364/2 green**, unchanged world/history/count/serialization. Large
finite vectors remain supported, not clamped. This is a resolved finding, not a
second independent re-review or universal numerical/SDK certification.

Final native focus **4,009 assertions/41 cases**, normal model **184/184**, actual
app/checker/UI rebuilds and zero new compiler warnings pass. Earlier affected UI
**129/3** and Windows GPU **2,539** remain valid (only new rigid-precision/overflow
failure branches changed later, not inspector/material ABI). Prior full UI42/43
preference rename failure remains untouched/unfixed; no all-UI-green claim.
Built corpus retains document38/38, strict35/38 and read-only38/38, all38 original
hashes unchanged. Installed boundary is recorded separately in candidate receipt.
Native appearance/rotation feel, matching Hammer and compiler/game acceptance are
pending. A5.9 is recovery; full Source support is not complete.

## Retained A5.9 native translation / fixed-studio skin controls

Pure displacement translation now uses existing brush/Map movement, including
start-coordinate token preservation, raised mesh bounds/picking, undo/redo,
locked/unlocked UVs, Save As/reopen and subsequent distance edits/repeated saves.
All base planes and every displacement must share movement intent; arithmetic
epsilon is not permission for an unchanged/moved mismatch. Independent review
found that a later tiny mesh-only shift passed the original first-delta-only
check. The new two-mesh control reproduced two missing refusals, then passed
**16 assertions** after the minimum exact per-side zero-status correction.
Unknown attachments/references, topology and nontranslation transforms stay gated.

SourceVMF definition loading now opts into default-off fixed-literal studio skin
normalization, including definitions from includes. Other-game, model()/sprite,
explicit skin/frame, legacy and dynamic declaration controls retain behavior.
Entity `0 -> 1 -> 0` resolves actual red/green/red canonical material identities and
one-pixel bytes through the existing two-family model fixture. This does not
establish external universal FGD/SDK, animation or bodygroup parity.

Actual Release model/app/checker/UI builds pass without new compiler warnings.
The final normal model suite passes **181/181**; affected UI passes **129/3**,
native scene/UV case **233/1** and existing Windows GPU controls **2,539**.
The earlier full UI 42/43 preference rename failure is untouched, preserved and
unfixed; it was not rerun into green. Earlier Fs20/Gl21 evidence remains valid.
The new code retains strict35/38 and explicit preview38/38 corpus results with
all 38 original hashes unchanged; package receipts record the final installed
boundary separately. Native appearance, movement feel and Hammer/game acceptance
remain pending. A5.8 is recovery, not replaced in place.

## Retained A5.8 native mesh / integer VTF controls

The A5.8 candidate adds bounded native displacement geometry and existing
vertex-distance editing; A5.7 remains recovery. Mesh triangles,
base-position UVs, raised ray/rtree hits and bounds, surgical token save/reopen,
undo/redo, malformed meshes, misplaced attachments and ordinary-face shared-edge
ownership have acted synthetic controls. The real inspector test switches
power6 row64 to power2 without draining its queued refresh, then applies a centre
distance change and undoes it: 21 assertions pass. Native/VTF focus passes 3,182
assertions in 37 cases; the exact integer VTF loader case passes 276 assertions.

The normal baseline is Fs20/20, Gl21/21, Mdl178/178 and Ui42/43. The untouched
QPreferenceStore Windows `Access denied` replacement failure occurred again and
remains preserved/unfixed, not an all-green claim. Added guard/inspector cases
pass separately. The unchanged five-configuration Source alpha GPU control still
passes 2,539 assertions; this is not a new displacement visual/Hammer acceptance.
All 38 corpus originals keep their SHA256: document38/38, strict35/38 and explicit
read-only38/38, with the same three strict refusals and no new loader regression.

Displacement creation, sculpt/power/sew, native scale/shear/flip,
alpha-material blending, overlay/instance authoring and full shader/model parity
remain missing; A5.10 adds proper rotation, not arbitrary affine transforms.
The integer-format work does not add HDR/palette/normal/animated/cubemap/volume
support or claim a startup/whole-map speed gain. Independent review's two guard
findings and the adjacent-edge selection defect were fixed with acted controls;
manual native mesh appearance and independent Hammer checks remain pending.

## Current implementation boundary

| Area | Implemented and checked | Not implied |
| --- | --- | --- |
| Native document | Ordered/repeated keys, comments, unknown blocks, numeric text, byte-exact no-edit serialization; surgical token edits and entry/nesting bounds | All VMF branch semantics or independent Hammer acceptance |
| Scene/edit/save | Stable bindings; native starter/new plain brushes and point entities; supported duplication/deletion and brush-entity ownership; bounded ordinary groups and Front/Back/Both clips; strict geometry/UV/side-identity admission; undo/redo and transactional preserving save/Save As | Other CSG/arbitrary topology, layers, displacement ownership, overlays or instances |
| Compatibility preview | Explicit opt-in immutable partial reader; duplicate IDs/bytes unchanged; omitted-solid counts and labelled plane samples; selection-only commands; create-new unchanged copy | Editable repair, complete geometry, proxy hulls, normal save/export/build or relaxed syntax/resource limits |
| Entity tools | FGD property hints, choices/flags and I/O metadata; ordered/repeated outputs; unknown data retained, definition defaults not blindly inserted | FGD completeness or correctness for every game; malformed data silently repaired |
| Props/materials | Bounded static MDL44/48/49 with matching VVD/VTX, root/default pose, installed loose/VPK materials; Source fixed-studio entity skins and static body selection; explicit fallbacks | Animation, physics/full shader parity or every model variant |
| Native terrain | Bounded native meshes/picking; existing distance and stored alpha samples; admitted whole-base translation/rotation/positive uniform scale, including validated coupled cache motion; native history/save | Missing-row creation, paint/smoothing, topology/power/sew, nonuniform/shear/flip, full material blending or independent native acceptance |
| Native metadata | Saved-file read-only inspection/camera eye; live bounded cordons and manual visgroup tree/membership/Show/Hide/own-record RGB; known-reference diagnostics | Automatic/wrapper flag authoring, automatic group predicates, arbitrary metadata or compiler clipping behavior |
| Build tools | Actual staged-byte preflight; bounded reader; CSS20/Strata25 per-stage BSP-header contracts; leak/coordinate diagnostics; fresh staging and stop-on-failure | Whole-BSP validation, every Source branch, successful runtime load from process creation alone |
| Custom packages | Explicit custom-only root/rights acknowledgement, bounded discovery, reviewed immutable snapshots, separate approval, create-new distribution ZIP | Automatic stock/VPK redistribution, complete discovery, licence certification or BSP embedding |

See [SOURCE_TOOLS.md](SOURCE_TOOLS.md) and [SOURCE_BUILD.md](SOURCE_BUILD.md)
for the precise user-facing contracts.

## Current automated evidence

Windows x64 MSVC/Qt Release build of the actual application and test targets:
zero compiler warnings/errors in the final feature builds. Static analysis is
not substituted for compilation or runtime checks.

| Check | Actual result |
| --- | --- |
| Current A5.23 product/checker/model/UI build | Four actual Release targets, zero new compiler diagnostics; source/executable fingerprinted cut |
| Current A5.23 full model / normal UI suites | **294/294 + 58/59**; new alpha inspector passes, known unchanged QPreferenceStore Windows rename failure preserved |
| Retained earlier filesystem / graphics / model / UI suites | **20/20 + 21/21 + 175/175 + 43/43 passed** (259 historical entries), not rerun A5.23 results |
| Retained A5.21 App / renderer suites | **50/50 + 28/28**, not new alpha results |
| Preference history | Prior full42/43 and isolated Windows rename failures remain preserved/unfixed; A5.23 full UI58/59 contains that same known failure. No preference-code fix or all-runs-green claim |
| Focused cutout/two-sided/Patch/rendering controls | Graphics **990 assertions /2 cases**, model **7654 /7 cases** and expanded shared-alpha GPU **2539 /1 case** passed |
| Focused accepted-fix UI controls | **4/4 passed**: property/I/O namespace controls, production build backend and metadata/package tools |
| Lossless supplied corpus | **38/38 passed**, no-edit plus acted in-memory mutation; original SHA-256 unchanged |
| Scene supplied corpus | Strict **35/38 constructed**, same three ID/geometry/UV refusals; explicit read-only preview **38/38**, counting/reporting unprojected solids with original hashes unchanged. Shared +/-131072 policy; retained smaller-envelope strict control was 32/38 |
| Native edited ramp/entity/output save | Production native map save/reopen control changes actual ramp bounds, property data and one repeated-output delay; original/copy separation maintained |
| Retained A5.2 installed CSS/Momentum pipeline | Production-saved room includes a fresh transformed brush and point after duplicate/delete controls; actual VBSP/VVIS/VRAD completes for CSS20 and Strata25, inputs unchanged; no game launched by this check |
| Retained A5.3 runtime-stage GUI smoke | Authored invalid-UV copy first refuses strict loading; explicit preview choice observed, READ ONLY title with one omitted solid, open/close exit zero and input unchanged. Title readiness is not visual/owner acceptance; final package receipt pins any installed rerun |
| Build-tree A5.1 GUI smoke | Actual Momentum prop fixture and two external copied maps opened and closed with exit zero; inputs unchanged. Title readiness is not visual or owner acceptance |
| Historical A5 installed GUI smoke | CSS/Momentum starter fixtures opened; the installed-prop description was overbroad because an unsupported input environment variable was ignored. Build-tree prop evidence is separate; installed A5.1 coverage belongs to its receipt |
| Packaging implementation | Authored custom files and optional short-name synthetic BSP written to new ZIP; independent reader extracts exact bytes; no-overwrite/approval/snapshot/path/budget refusals exercised |

The 38-file syntax, strict and explicit-preview checks were rerun for A5.3 with
all original hashes unchanged. Older envelope/compiler observations below are
retained A5.1/A5.2 evidence; the current package receipt distinguishes its actual
installed-candidate reruns from retained checks. This sample is useful evidence,
not all-map/all-game coverage. External map names, content and raw private logs
are not public fixtures.

### A5.7 authored cutout-reference controls

- Existing UnlitGeneric/LightmappedGeneric/VertexLitGeneric preview now validates
  an explicit finite `$alphatestreference` in (0,1] after direct/Patch resolution.
  Duplicate/case-variant/block/empty/vector/junk/nonfinite/out-of-range/zero/-zero
  inputs refuse, even without active alpha test. Strict optional-feature, scalar
  `$alpha` and WorldVertexTransition refusals remain. Missing threshold retains
  the existing0.5 preview fallback, not certified Source branch defaults.
- Direct controls cover all3 admitted shaders and decimal/exponent/whitespace
  syntax; Patch controls prove inherited .25, override .75 and invalid/zero final
  refusal. Demanded brush/prop transport matrix expands84 to252 arms by absent,
  .25 and .75, preserving acted2x2base/1x1override/32fallback and same-image VMT
  isolation. Raw/Q2/default metadata and deferred-loading controls remain.
- Binary textures derive the Source threshold; Opaque/Graduated do not invent
  cutoff. Explicit material alpha-function overrides win. No shader, winding,
  geometry, catalog-loader or GL-scope rewrite was needed.
- The real5-config GPU case retains1994 assertions and adds545 across50 authored
  cutoff scenarios: low threshold survives, high rejects, equality at1 survives,
  disabled alpha test ignores reference, explicit override reverses rejection,
  and raw cutoff precedes editor fade. Forcing a high-cutoff pixel's uniform to
  .5 makes it visibly leak; restoring .75 removes it. All5 acted negative arms
  fire. Real blend/depth and `$nocull` polygon restoration are checked.
- All6 product/checker/test targets built with zero compiler warnings/errors;
  normal CTest259 entries and focused counts above pass. Final receipt identifies
  clean committed binaries, installed evidence and source-identical test reuse.
- Research used a pinned public MIT renderer as semantic evidence only; no code
  copied. Its default0.7/lightmapped-alpha TODOs differ from an engine-wide proof.
  VDC pages returned access challenges, not evidence. Nonzero interval is an
  explicit bounded editor admission policy; scalar/zero semantics remain refused.
- After A5.6 delivery the owner said "looks dope! please continue!": overall
  observed visual approval only. Detailed A5.7 material/game/Hammer appearance
  remains pending in lextest.md; no performance/all-shader claim is made.

### A5.6 two-sided material controls (retained)

- Preview-only `$nocull` flags survive direct and Patch resolution into both
  demanded brush textures and static-prop materials via tagged Source metadata.
  Absent/false/true, malformed/duplicate/block, spelling and inherited
  enable/override-disable controls act; strict material inspection still refuses.
- The production brush/prop matrix now covers 84 raw-VTF/alpha/Patch/no-cull
  combinations, with 2x2 inherited base versus 1x1 override versus 32x32 fallback.
  A second VMT sharing the same base image retains ordinary culling; raw VTF and
  Q2/default metadata remain controls. Metadata peeks do not request loading.
- Configured culling remains separate from the effective Source hint; explicit
  overrides win. None/Front/Both save polygon attributes before blend/depth and
  pop in reverse order. Default/Back preserve their existing no-op GL behavior.
- The existing actual GPU case retains 394 alpha/cutout/fade/non-Source assertions
  and adds 160 culling draws /1600 assertions across all five configurations.
  A deliberately back-facing quad is culled blue with flag0 and visible red with
  flag1. Disabled/FRONT/BOTH entry state, explicit Front override, opaque and
  graduated opacity check pixels and actual cull enable/mode/front-face, blend
  and depth restoration. This is not Source backface-lighting/whole-viewport proof.
- A fresh independent read-only source review found no issues. Supplied tests
  were inspected, not independently rerun; async readiness was reviewed against
  production resource publication and existing deferred controls. The parent
  rebuilt all six affected app/checker/test targets and passed the 258 CTest
  entries with zero compiler warnings/errors after the public variant/API change.
- Two early fixture failures were preserved: new MockGl paths required explicit
  callbacks, and the basic synthetic prop has only one skin. The latter now
  reuses the passing aggregate-budget multi-skin fixture. No product guard or
  pixel/state assertion was weakened. Original assets/maps remain read-only.
- Final receipts identify the clean committed binary and installed checks.
  Appearance confirmation remains pending; no geometry/winding/shader rewrite,
  eager catalog scan, startup/FPS or full Source shader claim is made.

### A5.5 on-demand scalar Patch materials (retained)

- Both brush and static-prop texture paths resolve bounded Patch includes using
  existing mounted lookup priority. Scalar insert adds/overwrites, replace only
  changes present keys. Final supported-shader/base-texture/alpha validation is
  retained; pure-text inspection without a filesystem still refuses Patch.
- Authored inherited/overridden/domain controls use actual production loaders:
  a 2x2 base, 1x1 replacement and 32x32 fallback distinguish acted resolution from
  placeholder success for 42 raw-VTF/domain combinations. Mount override, chained
  inheritance, scalar rules and exact original-before/after bytes are checked.
- Cycles, normalized path/parent/absolute/drive refusals, 16-vs-17 includes,
  1 MiB-file and 4 MiB-total bounds have successful controls as well as refusals.
  Guarding explicit text reads does not constrain filesystem open internals.
  Nested/proxy/empty/deletion/duplicate/overlapping operations remain unsupported.
- Initial fresh review found NUL truncation through `Reader::readString` and
  quadratic repeated inherited-key searches. Both were accepted and fixed:
  length-sized owned exact reads retain NUL rejection, and a resolver-local
  ordered key/index/count map replaces full-vector searches. Root/include NUL
  negatives have valid counterparts; 40,000 inherited plus 40,000 inserted keys
  still apply the actual override. No timing/speedup claim or global cache.
  Fresh localized closure review accepts both fixes; not independent execution.
- Early test setup failures (macro precedence, missing parent directory and
  Windows LF/CRLF literal comparison) were preserved and corrected in fixtures,
  not product contracts. A Python cp1252 capture failure during the known UI
  failure was repaired by preserving native CTest logs and binary capture; no
  passing suites were repeated or evidence dates changed to hide it.
- Final package receipt, not this source-level evidence, identifies the clean
  committed executable, installed checks and archive hashes. Original content
  remains read-only. No initial-index/FPS/full-shader improvement is claimed.

### A5.4 orientation / material-root controls (retained)

- The owner previously reported one newly opening map looked inside out,
  including props. After A5.4 delivery, the owner confirmed on 2026-10-25 that the
  retry **looks good**. This is observed visual acceptance, not every detailed
  authoring/Hammer/model/shader or performance gate.
- A referenced real prop's triangle-cross/outward-normal control acts: the old
  importer produces 0 clockwise / 10,876 counterclockwise triangles; keeping VTX
  winding produces 10,876 / 0. Authored asymmetric list/strip and ownership/fixup
  controls pass. Native box/ramp renderer-cache vertices remain outward clockwise,
  with 12 actual triangles per brush and unchanged serialized native bytes.
  No global culling, coordinate or UV reflection was used.
- Authored VTF flag/VMT alpha matrices exercise actual brush collection and prop
  loaders. Basic opaque, cutout and translucent hints override shader-mask flags;
  direct VTF behavior remains. Unknown/repeated alpha flags refuse explicitly.
- Fresh review found a fade regression in an initial `.vmt` blend-disable approach.
  That approach was removed. A Source-only shader uniform now suppresses reserved
  alpha **after** raw cutout rejection, preserving editor fades and ambient draw
  state. Separate actual offscreen GPU controls compile all five shared alpha-test
  configurations (Face, Patch, Entity Model, material browser and UV view),
  activate real materials, query blend/depth state and read back pixels
  for lower/upper-case VMT and non-Source paths. The reserved-alpha negative arm
  acts; opaque, below/above-cutout, true opacity and 0.4 editor fade pass (394
  assertions). Bounded independent closure accepts the fix. This is not an entire
  viewport screenshot, every shader or owner acceptance.
- The first actual A5.4 app smoke caught an introduced active-uniform assertion
  in material-browser painting: including the shared alpha file alone did not
  keep the new unused uniform active. Material-browser and UV fragments now apply
  the same post-cutout policy. The existing GPU case was extended to every caller;
  the same corrected staging app opens/closes normally. The failed executable and
  crash evidence were preserved; the shader assertion was not weakened, a fresh
  candidate name was not used to bypass it, and no ZIP was promoted on failure.
- Actual Qt Source/non-Source collection-list controls prove one game-labelled
  browsing entry versus ordinary folders, a nonempty complete catalog, unchanged
  saved partial state on presentation, explicit all/none selection and undo/redo.
  Read-only previews disable saved-choice actions. No catalog pruning or new
  game-specific mount implementation was used.
- Tooling controls preserved: a binary probe initially used text `readString`
  (truncates at NUL), then matched production exact reads; the first GPU locator
  missed ShaderManager's `shader/name` prefix. Neither failure was product proof.
  Existing entrypoints were corrected, not bypassed with a wrapper chain.
- The unchanged preference rename test failed in the first full UI run, passed
  alone, then passed in the reviewed full 43/43 run. No preference product/test
  code was changed or flake claimed fixed. Final package receipt identifies the
  clean source/binaries and actual installed smoke separately from these checks.

### A5.3 compatibility and texture controls (retained)

- Synthetic valid/duplicate-ID/invalid-UV/incomplete/unlocated/all-invalid-brush-entity
  cases preserve native bytes in preview; strict controls act/refuse appropriately.
  No all-failed brush entity becomes a point. Native property/geometry/topology
  deltas, non-modifying mutation commands and overwrite/export attempts refuse;
  exclusive unchanged-copy and selection undo/redo controls act.
- Actual Qt drag-enter/leave and raw QMenu regressions have editable positive
  controls. Review found that a rejected entity drop stranded a long transaction
  and raw context creation stayed enabled. Both were reproduced and fixed:
  preview gestures stop before tools, menus/leaf actions disable, undo/history
  and exact native serialization survive. All 56 assertions pass. Independent
  bounded closure review accepts both fixes with no remaining issue.
- An introduced GUI error-message lifetime error was caught by actual strict
  refusal/preview prompting: `result.error()` returns a variant by value, so a
  retained member reference dangled. The owning message copy fixes the prompt;
  the runtime-stage positive result is separate from backend-only checks.
- A busy queue-prefix red control proves the previous tail resource never acted;
  resumable processing now reaches it. For 40,000 unused on-demand resources,
  two runs of per-entry erase took 600.9/592.1ms; one-pass compaction took
  7.86/8.41ms, with zero decodes and an empty retired catalog. This targeted
  teardown microbenchmark is not whole-editor latency or a frame-time guarantee.
- Two fresh-process catalog runs per arm preserve complete name/order signatures,
  CSS 17,696 and Momentum 66,741 registrations, no metadata-triggered pixel decode,
  and one explicitly loaded texture. Mean catalog time was about 587->452ms CSS
  and 3889->3144ms Momentum. Mount time was slower in the subject runs, about
  451->503ms and 5230->6515ms respectively. OS caches were not flushed; no
  whole-startup speedup is established. Broad browsing/long-session memory and
  owner-perceived texture responsiveness remain unaccepted.
- Browser weak-resource dimension tracking avoids layout invalidation on
  loading/failure/upload/unrelated notifications while retaining repaint and
  true dimension-change relayout. VFS controls preserve original path case and
  reload add/remove freshness. New optional VMT metadata is preview-only, not a
  shader-support claim. One explicitly selected real material previously rejected
  for optional roughness metadata now decodes through the production catalog path
  (one request/one decode); that sample is not broad material acceptance.
  Independent performance review found no issue.
- A public-layout change exposed one stale MSVC test object whose direct header
  dependencies were missing from its tracking log. Only that verified disposable
  object was rebuilt; tracking was restored and all model tests passed. No
  connection product/test code was changed to hide ABI crashes. The unchanged
  preference replacement test also failed once, then passed in isolation and
  later full 42/42; its host cause remains unresolved.

### Native authoring controls (retained and regression-covered)

- Production model controls act on fresh brushes/points, native-template and
  fresh duplicates, transforms, deletion, ownership and save/reopen. Original
  inputs and untouched native fragments remain unchanged; no MAP re-export is used.
- Native IDs reserve large decimal and leading-zero object/group/side IDs without
  narrowing. Undo/redo and repeated saves preserve bindings and issued IDs are
  not reused. Fresh duplicates receive independently owned complete side sets.
- Native starter creation clears saved-file association before the first save.
  Whole/partial plain brush-entity duplication preserves ownership. Deleting an
  implicit owner after a descendant edit removes only the highest original
  source span; undo restores exact original bytes.
- Unsupported clipboard/CSG/clip/topology/opaque-reference paths are refused
  before mutation, with transaction serialization as a backstop. Acted controls
  check selection, modification count, bindings, command history and save bytes.
- Independent review found a fresh-brush repeated/missing side-identity hole
  and a repeated-classname load regression. Both were reproduced, fixed and
  regression-tested. A bounded fresh closure review found no remaining issue
  in those fixes or native same-parent normalization. The later opt-in
  authored-room export is a test-only extension, not an independently reviewed
  production change. The review itself is not desktop, Hammer++, compiler or
  all-branch certification.

### Retained A5.1 usability controls and measured limits

- A closed authored box translated far beyond the old preview envelope has the
  expected six faces/eight vertices and exact bounds in the new envelope; its
  preserving save/reopen is byte-identical. The old envelope refuses it. An open
  authored brush still refuses even at +/-1048576; no missing face is repaired.
- The three remaining strict editable refusals are duplicate native IDs, invalid
  UV scale and an incomplete brush. Larger bounds alone do not conceal them;
  A5.3's separate read-only partial mode is not a strict-admission repair.
- A smaller +/-32768 diagnostic arm reproduces the reported `entry 938` error on
  one supplied map; its owned copy opens in the A5.1 GUI. This does not establish
  which executable/configuration produced the owner's original observation.
- On one installed Momentum workload, **10,488 collections / 66,741 material
  registrations** retain the same complete catalog/name signature. Equivalent
  ordered membership selection measures about **2545 ms linear / 12.6 ms hashed**,
  including hash-set construction. This is a targeted microbenchmark, not a
  claimed whole-editor speedup or a Hammer++ comparison.
- That workload still needs about **5593 ms** for its first mount/index and
  **3841 ms** for catalog construction. Skipping a redundant initial rescan saves
  repeated work; no stale cross-map cache or pruning is used. Metadata registration
  requests zero pixel decodes; an explicitly requested texture subsequently loads.
- Initial disk-index traversal errors are surfaced during mounting. An authored
  self-referential symlink control proves the constructor error callback acts,
  no partial cache is published, and removing the fault allows explicit reload
  recovery. A healthy constructor is silent; the callback is not retained.
- A normal map-level regression proves an initial loose material is registered,
  a newly added file is absent before explicit reload and present afterward, and
  removal is reflected after the next reload. Non-Source callers still rescan.

Initial content latency, broad browsing and long-session residency remain limits
in [BACKLOG.md](../../BACKLOG.md); no universal startup-time promise is made.

### Acted controls and review closure

- Numeric skin/frame indices are finite, nonnegative and below the exact
  exclusive `2^long-digits` boundary **before** conversion. Tests include valid
  fractional/boundary values and invalid/nonfinite values; the FGD `studio()`
  path preserves the raw original skin property. No sanitizer run is claimed.
- I/O-only FGD declarations do not fabricate ordinary property rows/completions;
  real native keys and an ordinary keyvalue sharing an I/O name remain editable.
- Native legacy/modern parenthesized cordons and bare compatibility tuples are
  interpreted; camera square syntax stays distinct. Delimiter/component/extent
  negatives refuse interpretation without repairing or changing the document.
- Capability locations agree across LF, CRLF and lone CR. Invalid preflight
  refuses before compiler execution: the real `calls.txt` helper marker and
  production command output are absent, paired with a positive helper that acts.
- Complete `maps/<filename>` paths are validated in package planning. Pure policy
  tests accept 240 bytes and reject 241 before filesystem access. A physical
  235-character-filename ZIP round trip is **not** claimed: an initial authored
  fixture attempt encountered the host Windows MAX_PATH limit. The separate
  short-name BSP ZIP round trip is the actual writer/extraction control.
- Fresh independent review covered native core/I-O/models, packaging policy and
  metadata/preflight/build integration. All accepted findings were fixed and
  revalidated; a fresh bounded closure review found no remaining blocker. Parent
  pre/post SHA-256 attestation proved the exact reviewed code stayed unchanged.

The preference replacement failure predates this follow-up; implementation and
fixture code remain untouched. It recurred in current full 42/43 and isolated runs;
earlier passes did not fix it. A watcher/sharing or host cause is not conclusively
diagnosed. It remains recorded, not hidden by weakening a test or rerun campaign.
See [BACKLOG.md](../../BACKLOG.md).

## Retained A4 evidence and manual gates

The earlier A4 committed candidate passed all **231** Fs20/Gl21/Mdl150/Ui40 CTest
entries. It demonstrated an actual native ramp edit, undo/redo, save/reopen,
classic Source and Strata compiler acceptance, and isolated FTESurf load of
control/edited BSP20 and edited BSP25, with owned processes exited and original
inputs unchanged. It did not measure numerical collision/prediction equivalence.
These are historical A4 results, not a claim that those exact totals were rerun
for the current A5 candidate.

Independent Hammer++ reopen and owner ramp join/collision/editor feel remain
**pending**, as do the new A5 output/property/prop/tool observations in
[lextest.md](../../lextest.md). Automated screenshots cannot fill those boxes.
Compiler acceptance and a visible mesh do not prove runtime I/O or collision.

Package-local `SOURCE-RECEIPT.json` records the exact source commit, file hashes
and actual installed-executable smoke for that package. Do not infer an installed
pass from a build-tree executable or combine receipts/DLLs across versions. No
Valve content, Source compilers, external maps, player data or private raw logs
belong in the editor package.

## Evidence handling and limits

- Original maps/assets/configs are read-only inputs; mutation/compile/GUI tests
  use task-owned authored fixtures/copies. Failed pipelines never promote output.
- The optional real-compiler test requires explicit owned VMF/staging environment
  and does not launch a runtime. Normal synthetic build tests run independently.
- Initial wrapper/path/link failures and a host commit-exhaustion VRAD failure
  were preserved separately, not counted as feature progress or successful BSPs.
- Distribution ZIP discovery remains deliberately incomplete; scripts/runtime
  lookups/branch-specific dependencies require manual review. Stock exclusion is
  not proof of redistribution rights.
- No whole-branch, large-map, broad performance, all-shader or all-model claim is
  made. Remaining measured findings are in [BACKLOG.md](../../BACKLOG.md);
  unbuilt advanced features remain on the [roadmap](ROADMAP.md).

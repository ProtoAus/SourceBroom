# Source build / launch seam (A5.62 selected-game controls)

## Short form, installed definitions and discovered tools — 2026-11-19

The normal form uses **VMF Map File:**, short game/compiler labels and a brief
status. Saved-versus-unsaved details, complete setup problems and compatibility
notes remain in tooltips/Advanced; download consent and BSP admission checks are
not hidden or bypassed. A compatible complete discovered Tools++ set is selected
automatically only for an unconfigured toolset. Existing or partially entered
manual paths are not silently replaced. An active trio says **Tools++ ready**;
a manual path change immediately offers **Use Tools++** again. Returning through
that action restores the family's argument draft and binds the discovered paths.
Momentum's explicit BSP20 compatibility checkbox remains required for Tools++.

Ten profiles ship for editing/content: Momentum, CSS, Generic, HL2, TF2, BMS,
Portal1/2 and L4D1/2. Matching installed game FGDs are defaults when available,
including bounded SDK/bin layouts; Generic keeps `Source-common/source.fgd`.
Explicit map FGD choices still win. These definitions/artwork are used from local
installs, never bundled from games. Generic's logo now comes from installed HL2
(or its local Steam icon), matching the material browser rather than the earlier
HL1 logo. Profile names no longer show `(experimental)`, but native format/save
and compiler gates remain unchanged. Additional profiles do not establish support
for arbitrary BSP21/BSP25 production or runtime compatibility.

Current validation is recorded in DEVELOPMENT.md. The owner's later requests are
**pending** in BACKLOG.md: unchanged-map warning, right-hand VMF picker, compact or
hidden ready state, Strata/CSS compatibility investigation, output-after-Advanced
ordering, clearer BSP-format wording and stock SDK compiler discovery.

## Compiled map location and readable names — 2026-11-19

**Build** now delivers its successful BSP to the selected build/runtime game's
`maps` directory by default. **Compiled output → Custom folder…** selects another
directory; the exact next output path is visible before compilation. The choice
is saved for this document/game profile only when starting Build/Play. A map
saved as `testmap.vmf` produces `testmap.bsp`, not a UUID filename. Unsafe filename
characters are normalized to lowercase ASCII letters/digits/underscores, the
stem is bounded to 52 characters and reserved device names are avoided. Internal
compiler-attempt directories remain exclusive and unpredictable.

**Open compiled folder** opens the folder of the last current-attempt published
BSP, or its retained validated staging copy if delivery failed. Reopening the
form also recognizes a valid BSP at the planned output path. No file manager is
opened automatically. Only the BSP is delivered; VMF and intermediate/log files
remain in staging. **Build & Play** additionally delivers to its runtime maps
folder, if different, before requesting the engine launch.

Replacing an existing output requires a default-No confirmation of the exact
resolved destination. One-attempt consent captures full content and opened file
identity before the question and rechecks both before compile and publication.
A changed, linked or unreadable destination refuses. Publication streams through
a private sibling, without truncating the old BSP or using a direct-write
fallback; new destinations refuse replacement even if a competing file appears.
The destination lock coordinates cooperating publishers; checks plus atomic
publication are not hostile-writer CAS. If a later runtime delivery fails, an
already published custom result and the original staged BSP are retained; no
engine is launched. Compiler failure never replaces the approved old output.

Synthetic controls and staged Linux packaging checks are recorded in
DEVELOPMENT.md. Installed-tool opt-in controls now choose owned compiled-output
scratch explicitly; earlier staging-only/no-promotion receipts below are
historical, not the current default Build behavior. No new actual game launch or
Windows runtime acceptance is claimed.

## Linux compiler setup and VMF filenames — 2026-11-19

Save As supplies `.vmf` when the typed filename has no extension. An explicit wrong
extension is refused before a map write. Building an older extensionless native
save first asks for a new `.vmf` path; the old file is not renamed or deleted.
Source-only profiles can reopen an extensionless native file via Autodetect.
The build backend still requires a saved VMF and retains all admission/BSP guards.

**Run → Compile… → Compiler tools** switches complete discovered stock/Tools++
families without choosing compiler files. On Linux x86-64, **Download native
Tools++…** is available for CSS, or Momentum with the existing explicit BSP20
compatibility opt-in. Review the publisher terms/default-No confirmation; only an
affirmative action downloads the pinned official package into per-user application
data. Successful setup selects the complete trio. Advanced retains manual folder
selection. No networking starts merely by opening the dialog/selecting a family,
no compiler runs during setup, and only Build/Play saves preferences.

The downloader uses ficool2's official GitHub release, a compiled SHA256 pin and
bounded HTTPS/approved redirects; it checks gzip/tar/ELF structure before exclusive
private staging and atomic publication. Hash/size/format/network failure or cancel
keeps current tools and settings. An existing destination is never overwritten.
It does not mirror/bundle tools or download games, SDK assets or Hammer++ editor.
Publisher redistribution restrictions still apply; this is not permission to
redistribute a downloaded package. Native Tools++ is separate from Hammer++ editor.
The current pin was independently fetched/hashed and its temporary installation
checked without execution; arbitrary downloaded compiler/runtime compatibility is
not certified. See [DEVELOPMENT.md](DEVELOPMENT.md) for offline regression commands.

## Linux Momentum toolchain verification — 2026-11-18

The installed Momentum Playtest includes native ELF64 `bin/linux64/vbsp`, `vvis`
and `vrad`. Production discovery/settings and the normal SourceBuild stage runner
compiled an owned copy of the revised shared starter on CachyOS, **Normal** quality,
all three stages exit 0, final **BSP25** with HDR lighting. The source VMF stayed
unchanged; staged output was retained without promotion into a game or launching
one. This verifies Momentum's installed toolchain only, not native CSS support or
arbitrary map/assets.

Reproduction uses the existing opt-in test and production code; build
`TbUiLibTest` first, then run from its build test directory. Supply owned writable
VMF/staging paths, never the original corpus:

```sh
QT_QPA_PLATFORM=offscreen \
SOURCEBROOM_REAL_VMF="$OWNED/starter.vmf" \
SOURCEBROOM_REAL_STAGING="$OWNED/staging" \
SOURCEBROOM_REAL_TARGET=momentum \
SOURCEBROOM_REAL_QUALITY=normal \
./TbUiLibTest 'SourceBuild installed toolchain opt-in'
```

No shell wrapper, Wine, compiler source download or alternate build path was used.
Native compiler/Steam GTK warnings remain in the private run log; the pipeline
checked stage exits and the final BSP version and passed all 17 assertions. The
existing setup, compiler-conformance, staging/provenance and promotion guards below
remain authoritative.

## A5.62 simple stock options and explicit compatibility

The normal dialog follows its explicit selected-document game directory. Matching
stock tools are recommended; no last-game cache or browser Preview game selects
compilers. Common stock controls manage VVIS `-fast`, VRAD `-fast`, and VRAD `-final`
(fast/final lighting are mutually exclusive). Pure parse/merge helpers preserve
unmanaged token order, expose duplicate/conflicting managed tokens, and normalize
only on deliberate interaction. Manual/Tools++ common options remain uncertified
and use Advanced. No HDR/GPU/other branch-wide flag compatibility is invented.

Manual compiler paths/launch arguments and the BSP compatibility contract start in
collapsed Advanced. Build/runtime game and compiled-output choice are visible in
the normal form. Session family drafts preserve normal switching, including a
saved complete CSS Tools++ installation outside discovery roots; output-contract
changes do not silently transfer draft ownership. Only deliberate Build/Play saves
settings. New global records store the selected-document scope independently of
an Advanced compiler-game override, preventing fallback bleed into another game's
unsaved profile. Genuinely legacy matching-directory records remain readable.

Six actual production SourceBuild pipelines on an owned illuminated sealed room
verify Normal/Fast/Final options in both installed stock SDKs: CSS BSP20 and
Momentum BSP25, with exact stage flags, unchanged input and removed scratch/BSPs.
No engine was launched or map copied into a runtime. Path/flag/BSP evidence is not
Hammer, TF2, arbitrary Tools++ version or custom-asset compatibility. The bounded
quoted-scalar/power2..4 admission remains unchanged. Current receipts: VALIDATION.md.

## Retained A5.59 distance/alpha controls

A5.59 re-verifies the unchanged bounded quoted-scalar/power2..4 contract with both
brush modes: eight actual normal pipelines compile owned distance OR alpha-painted
power2/4 controls, each CSS(BSP20) and Momentum(BSP25). Four power6 controls refuse
before any child; no repairs. Saved alpha changes use complete pre-existing native
rows and leave geometry intact. Generated SDK-style quoting, room walls/spawns/
light and stock debug material are control setup, not brush behavior or actual
WorldVertexTransition/real-map proof. Inputs remain unchanged, scratch/BSPs removed,
no engine launch. PLAN_STATUS.md keeps operator/custom-asset/Hammer/game gates open.


This is an external compiler seam, not by itself evidence that A4 is complete.
Native save/application integration and automated compile/runtime checks have
been exercised; independent Hammer reopening and owner visual/in-game acceptance
remain pending. See [current validation](VALIDATION.md). No compiler or game
asset is bundled.

## A5.58 explicit stock SDK contract and painted controls

Normal SourceBuild supplies an explicit compiler policy: standard quoted VMF
scalar keys and values, plus exactly one integer displacement power2..4. This is
independent of Generic/CSS/Strata BSP header selection and of editor preview/edit
limits. Custom/Tools++ selection does not bypass it. Refusal occurs before any
compiler child; original and staged bytes are not repaired, power is not lowered
and rows are not invented. Standalone SourceCapabilities assessment without an
explicit caller contract remains noncertifying; it is not a Build permission.

Owned controls exposed actual installed CSS and Momentum VBSP crashes on power6.
Powers5/6 may be preserved/experimentally edited, but are not admitted by this
bounded pipeline. Unquoted parser fixtures also failed SDK controls; use standard
SDK-style copies from the originating tool, not automatic rewriting of a user's
file. Generic/header version is not evidence that an extension feature is safe.
Unknown external instances, shaders and other semantics still need separate checks.

Four actual normal SourceBuild pipelines now succeed on editor-painted power2/4
meshes in owned sealed rooms using stock materials: CSS VBSP/VVIS/VRAD -> validated
BSP20 and Momentum -> BSP25. Both power6 controls refuse before any child and keep
their input unchanged. Quoting, room walls/spawns/light/material are explicit
control setup, not brush features or real-map acceptance. Generated scratch/BSPs
are removed; no runtime is launched or map installed by these new controls.
Failed SDK and harness attempts are retained. Operator/custom-asset/Hammer/game
acceptance and the rest of the plan remain open; see PLAN_STATUS.md/VALIDATION.md.

## Retained A5.46 native CSG compiler check

Two native copies retaining eight real-map hollow edits each, with merge/history
and preserving save/reopen controls, pass the production **Build** button path
using automatically discovered installed Momentum tools. VBSP, VVIS and VRAD all
succeed and produce validated BSP25; each button check passes21 assertions and
leaves the saved input unchanged. These are edited VMFs from the normal model,
not MAP exports or private compiler wrappers. Missing original custom-material
warnings remain visible. The test redirects settings/staging into owned folders;
no game is launched and no operator compiler profile or runtime map is replaced.
New runtime/Hammer/full-map gameplay acceptance is not inferred.

## Retained A5.43 real button loop and mode-preserving names

The production Build & Play controls now have an explicit installed-tool opt-in
check on a native-saved edited real map. Actual Momentum VBSP/VVIS/VRAD pass all
three BSP25 gates; the unique runtime copy is byte-identical to the staged BSP.
The engine loads it in Surf mode and a newly authored textured detail platform
supports the player in a native-window spot-check. This is not a whole-map
playthrough, independent Hammer review or an asset-availability guarantee.
Unavailable custom-material warnings remain in the compiler log.

That historical check used a unique VMF/BSP suffix. The current basename is the
sanitized saved-map stem (up to52 characters), preserving `surf_`/`bhop_` prefixes
without a random suffix. Exclusive attempt directories still prevent stale BSP
reuse; replacing the friendly final name now needs explicit one-attempt consent.

## Read-only compatibility previews are not build inputs

A5.3 can explicitly open an immutable, possibly partial compatibility preview
after strict editable loading refuses. That document's normal save, export,
compile, rerun and launch actions are disabled. **Save unchanged native copy**
is not a repair or a successful preserving edit; it only writes original loaded
bytes to a new filename. Repair in a suitable source editor and reopen normally
before using this integrated build workflow. The standalone backend still
preflights its actual input bytes; previewing a file does not certify it.

## Integration API

`ui/SourceBuildDialog.h` exports:

```cpp
SourceBuildDialog* showSourceBuildDialog(
  QWidget* parent,
  const QString& savedVmf,
  bool initialPlay = false,
  const QString& gameDirectory = {});
```

Call after the native document has successfully saved to a VMF, using the saved
path and the current document's game/content directory. Unsaved edits are **not**
exported or compiled. `initialPlay` chooses the
default button; neither showing the dialog nor selecting a preset starts a build.
The dialog owns its backend and uses delete-on-close. Build and Build & Play
buttons require a deliberate click. It cannot close while a compiler is running.
`MapWindow` routes native VMF compilation here after a successful save; it does
not send the native document through the upstream Quake MAP export runner.

`ui/SourceBuild.h` also exports a standalone asynchronous `SourceBuild` QObject:

- `start(savedVmf, settings, play)` validates, stages, and starts the pipeline.
- `output(QString)` streams both compiler channels and backend diagnostics.
- `finished(bool success, QString bspPath)` reports success only after all three
  compilers exit normally with code zero and each successful stage leaves a
  complete minimum Source BSP header matching the explicitly selected target.
  Generic header acceptance does not certify a particular branch. On any
  failure the signal has an empty path. `compiledBspPath()` supplies a validated
  current-attempt BSP, including retained staging on delivery failure;
  `retainedBuildDirectory()` identifies its diagnostic scratch directory. A failed
  runtime launch logs the published result path for manual recovery.
- Calling start on a running backend returns false without disturbing that run.
  Other immediate failures emit finished synchronously; connect signals first.
- Keep the backend alive until finished. Its child QProcess belongs to the build,
  never to an existing game. The default per-tool timeout is five minutes.

## External Hammer++ / Tools++ choice (A5.62 UX, retained A5.42 pipeline proof)

The compiler-family selector is separate from the game/runtime/BSP contract.
The automatic **CS:S Tools++** alternative requires a complete single-directory
`vbsp++`, `vvis++`, `vrad++` trio. Known neighbors and valid saved external paths
are considered; partial toolsets are never mixed. If unavailable, explicit manual
paths remain under Advanced. Nothing is downloaded, installed, run or saved merely
on selection. Momentum/TF2/unknown branches do not receive an automatic classic
Tools++ choice; in particular BSP20 Tools++ is not advertised as Strata25-compatible.

First selection starts with compiler-family defaults; subsequent normal switches
retain separate session drafts, preserving custom tokens. Tools++ VRAD defaults to
`-cpu` (the installed GPU probe previously stalled), never inherited by stock.
Game/runtime/output contract remain independent. Every staged header is checked;
synthetic pipeline tests retain BSP20/Strata25 mismatch refusal. The retained actual
Tools++ CPU compile of an authored sealed ramp passed all three BSP20 stages with
unchanged input, no runtime promotion/launch; it does not certify arbitrary
installed versions, Momentum, private maps or full branch compatibility.

Settings scroll separately from log/buttons. `SOURCEBROOM_REAL_TOOLS_PLUS_PLUS`
still selects an explicit directory in the opt-in installed-toolchain control.
`SOURCEBROOM_REAL_QUALITY=normal|fast|final` exercises production stock option merge;
legacy `SOURCEBROOM_REAL_FAST=1` remains supported by that owned test fixture.

## Settings and profiles

CSS and Momentum are the first automatically configured Windows targets. The
build dialog receives the current document's content directory, discovers a
complete stock compiler trio and runtime in that installation. Cross-game
installations/presets are not offered in the normal compile form. **Use stock game
tools** restores its matching stock tool paths. CSS prefers `bin/x64`, Momentum
`bin/win64`; a complete legacy `bin` trio is a fallback. It never assembles a mixed toolset or borrows another game's tools.
Unknown game folders stay Generic, with tools/runtime left for manual selection.
Games and their required content/SDK assets must already be installed; none are
downloaded. The separate explicit native Tools++ action above is the only managed
compiler download; stock discovery remains read-only.

`sourceBuildSettingsForGameDirectory`, `discoverSourceBuildSettings` (optional
explicit Steam roots for tests), and `sourceBuildSetupProblems` are read-only APIs:
no processes, directories, map writes or preference saves. Build and Build & Play
are enabled separately when their required paths are available. Missing SDKs/tools
get actionable diagnostics. **Ready** checks paths, not branch/feature compatibility,
write permissions, compiler acceptance or successful runtime map loading.

FTESurf remains an optional lower-level runtime setup helper, not a normal-dialog
cross-game preset or editor dependency. Its executable is found on PATH or chosen
manually, never assumed at a developer's absolute install path. All executable, content, staging, runtime cwd, and runtime
maps paths remain user-editable. Compiler and launch args are **one argument per
line**; no shell quoting, expansion, or combined commands. Compiler cwd is the
owned stage directory; executable/input/game paths are absolute. Stock compiler
extra args default empty. The explicit Tools++ choice defaults its own VRAD to
`-cpu`; manual extra arguments remain editable. It is not an argument for stock
VRAD.

Starting a build persists the form in the editor's QSettings
`SourceBroom/SourceBuild` group and a per-content-directory profile below it.
Opening, choosing tools/options or detecting does not save. Normalized canonical
selected-document path hashes isolate overrides so a CSS document cannot inherit
the last Momentum build (or vice versa). The global record also stores that scope,
separately from any Advanced compiler-game override. Only genuinely legacy records
infer their fallback scope from gameDirectory; a legacy profile with no output
contract remains Generic. This changes no
game config or upstream CompilationProfiles.cfg file.

The existing CompilationRunner pattern (Qt child process, sequential tasks,
streamed output, stop on failure) is followed. Direct reuse of its Map/camera
context and CompilationExportMap is intentionally avoided: that context exports
Quake maps and cannot safely stage an authoritative saved native VMF.

## Filesystem safety and runtime contract

Each start exclusively creates a new `sourcebroom_<uuid>` directory below the
chosen staging root. The input VMF is copied there and never passed directly to a
compiler. A fresh run cannot see an old BSP; freshness does not rely on timestamp
resolution. Compilers receive the staged VMF/BSP and `-game` content directory.
No output is copied to a runtime until VBSP, VVIS, and VRAD all succeed. Each step
checks a staged BSP's 1036-byte minimum Source header and `VBSP` magic, plus
BSP20 for CSS or BSP25 for Strata when that target is selected. Generic checks
do not infer a version contract. None of these is whole-BSP semantic validation
or a promise of branch/runtime compatibility.
Relative instance/include dependencies are not copied to staging; this first seam
is checked for self-contained brush fixtures, not A6 instance compilation.

Before the first child process, capability preflight parses the **actual staged
VMF snapshot** through the bounded saved-document reader (128 MiB, one million
entries, native nesting guard). Native syntax/structure or budget failures stop
the pipeline; preview-only/unassessed features remain intact with diagnostics.
Warnings do not certify compiler/game support. The generic profile never claims
all Source branches are compatible.

The dialog can load a bounded native leak file for display and navigate to a
finite compiler diagnostic coordinate. Compiler entity/brush indices are not
VMF IDs. Navigation is not proof of a repaired leak or selection of a native
object. **Native metadata / Custom package…** opens the separate saved-file
[metadata/package tools](SOURCE_TOOLS.md); opening them does not compile or launch.

Staged VMF/BSP/compiler artifacts and `build.log` are retained. Compile output
may include copyrighted content packed by the installed compiler. These local
artifacts must **not** be committed or redistributed as public fixtures.

Build publishes the successful BSP to its selected game/default or custom folder.
Build & Play also publishes to the selected runtime maps directory under the same
friendly name. Existing leaves require the explicit, state-bound approval above;
no in-place overwrite/copy fallback is used. Files are never automatically deleted
while a game might be using them. Users may remove owned stage/runtime files later.
The runtime is detached and is never killed by this seam. Successful process
creation means **launch requested**, not that the map loaded or plays correctly.

Launch arguments substitute `{map}` (friendly basename, no `.bsp`) and `{game}`
(compiler content directory) within individual argument-array elements:

- Source defaults: `-game`, `{game}`, `+map`, `{map}`. Choose the game's executable,
  runtime cwd, and maps directory for the same content/branch being compiled.
- FTESurf: `+cfg_save_auto`, `0`, `+map`, `{map}`; cwd is its install root and maps
  destination is its `ftesurf/maps`. The config guard precedes map loading.
  FTESurf can be paired with the CSS compiler preset by retaining the CSS tools
  and game directory and changing only runtime settings/args. Actual authored
  CSS v20 and Momentum v25 outputs have loaded in isolated FTESurf clients;
  that is not a guarantee for arbitrary branch output or maps.

Owner permission is required for runtime testing: engines may read/write normal
runtime data even with the FTESurf auto-config guard. Parent integration used
owned isolated rigs with no owner config/player data and did not modify canonical
installs. Owner should still inspect the compiled map in the selected engine, ramp
joins/collision, materials, and compiler logs; no owner maps or game configs need
replacement.

## A5.41 large-map preflight correction

Previously, one warning per unknown cache block exhausted the default 1,024
finding limit on a real map with 15,072 point_data blocks, refusing before VBSP.
Warnings for the same unassessed block name now retain a first-location
representative and exact occurrence count. Every entry is still scanned. Distinct
findings can still exhaust the explicit budget; a later structural error still
refuses compilation. No unknown data is certified, removed or rewritten by this
preflight change. Tests include2,048 repeats, a late second-world error and many
distinct unknown names. An actually vertex-edited real Strata VMF then compiled
through installed Momentum VBSP/VVIS/VRAD with BSP25 validation; source inputs
unchanged and no runtime launch. Compiler warnings remain visible.

## Historical A5.40 automatic setup evidence

- Final focused tests: 838 assertions in 3 cases, including the actual MapWindow
  compile action and an automatically detected test-toolchain staged build.
- Final full UI suite: 3469 assertions / 66 cases; App: 2445 / 50, passing. An
  earlier full UI run reproduced the known preference rename AccessDenied issue
  (64/65); no skip, suppression or preference-system fix is claimed.
- Real automatically selected **stock** CSS x64 and Momentum win64 trios compiled
  the authored `games/Source-common/starter.vmf` through all three stages, yielding
  validated BSP20 and BSP25 respectively. Original input unchanged; artifacts
  retained only in owned staging. No runtime launched for these checks.
- This does not certify arbitrary maps, branch extensions, SDK discovery on every
  OS, a complete native authoring workflow, or owner visual/Hammer acceptance.

## Initial independent backend evidence (before parent integration)

- Focused CMake/Catch2 lane build compiled the actual backend and dialog against
  Qt 6; Catch2 ran the production backend against a synthetic compiler executable.
  Paths/spaces/argument arrays, success, repeat-run freshness, nonzero exit after
  writing output, missing/invalid BSP, stale sibling BSP, timeout, untouched VMF,
  no runtime promotion on failures at each compiler step, and missing paths are
  covered (190 assertions in one sectioned/generated Catch2 case).
- `test/fixture/sourcebuild/sealed-ramp.vmf` is newly authored public synthetic
  geometry: six sealing slabs, one slope, spawn entities, and a light. Only this
  textual authored fixture is tracked, not generated BSPs or asset data.
- The production backend ran installed Tools++ VBSP/VVIS/VRAD with CSS content on
  that control and a separately authored changed-slope subject (ramp high vertex
  128 to 160). All three compiler exits were zero on each final run. A separate
  Momentum preset control also passed all three compilers. The inspected CSS
  outputs were BSP v20; Momentum output was BSP v25. Source VMF hashes were
  unchanged. These are compiler acceptance checks, **not editor edit/save tests**.
- Two bounded negative real-compiler observations correctly stopped the pipeline:
  an initial all-nodraw control produced VVIS exit 1, and default Tools++ VRAD GPU
  probing timed out. Neither was promoted. The drawable fixture and `-cpu` default
  are the final successful CSS control/subject configuration.
- Installed CSS content emitted missing optional language-VPK and GameData-key
  warnings. They were not suppressed or interpreted as full content validation.
- Subsequent A4 parent integration built the full application and passed all 40
  TbUiLib CTest entries. A production native-authored ramp edit was compiled
  with both CSS and Momentum toolchains and all three control/edited BSPs loaded
  in isolated FTESurf clients. Native-edited compile/load is now evidenced, not
  just the separately authored backend subject. Independent Hammer++ and owner
  feel/collision acceptance remain pending; no full A4 completion is claimed.
- The A5 production backend adds acted synthetic controls for preflight refusal
  before child launch, real helper-call markers, per-stage target checks, leak
  bounds and diagnostic navigation. Its installed-toolchain opt-in test runs
  the same backend with an explicit owned VMF/staging root and **never play**.
  Current totals, real CSS/Momentum checks and the unrelated Windows preference
  watcher test failure are recorded in [VALIDATION.md](VALIDATION.md).

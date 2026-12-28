# Human acceptance — SourceBroom alpha candidates

## 2026-12-27 — Ramp builder, decals, overlays and angles (pending)

Use a copy of a map. Ramp seams were only tested in a simulation, so the ride matters most.

- [ ] **Several end faces.** Shift+Alt+double-click a ramp end split across brushes.
  Check the face count and a single full-width preview as you turn and bank. Close and
  resume, build, undo, redo and reopen. Compile and ride across the flush first join
  on both sides of the old split. Try an incomplete outline: no gap should be filled.
- [ ] **Ride a built ramp.** From the end of a ramp, build a straight, a 90° turn, a
  climbing 45° turn, a drop and a bank, in one go. Compile and ride both sides, low and
  high, slow and fast. Note where anything stops or slows you: which piece, and whether
  the ramp was climbing, dropping or banked there. Look for flickering at the seams too.
- [ ] **Is it easy now?** Build a ramp without reading the guide. Does the glowing piece
  help or distract? Are the five sizes and the slope and bank notches the right ones?
- [ ] **Resume.** Close the builder halfway, click around, open it again. Then change
  something in the map while it is open and use **Continue Ramp**. Build, undo, select
  the same end and open it once more.
- [ ] **Decals.** Place an `infodecal` on a wall, a floor and a ceiling. Compile and
  compare position, size and orientation with the editor. Move one 3, 4 and 5 units away
  from the wall: the editor stops showing it beyond 4. Does the game agree?
- [ ] **Overlays.** Place an `info_overlay` on a wall, a floor, a ceiling and a surf ramp.
  Rotate one, stretch one, flip one, and put one across two brushes. Save, open the map
  in Hammer and compile it. Is each one in the same place, the same way up and just as
  large in all three? Then move and clip the wall under one and compile again.
- [ ] **Decal window.** Choose a decal for one of them, with and without **Decals only**.
- [ ] **Angles.** Select a `trigger_setspeed`, click its direction key and aim it in the
  3D view. Check that the written numbers are clean, and the direction in game.
- [ ] **Entity search.** Type `deca` in a `classname` field: `infodecal` should appear.

## 2026-12-24 — VMF skies and surf tools (pending)

Use a disposable VMF and **Save As**. Check in Hammer and your target game.

1. With a brush selected, open **Entity → Skybox…**, filter mounted skies and
   compare the six images. Cancel once, then apply one and verify only the world
   sky changes. Try **Map → Skybox and world settings** to remove or change it.
2. In **Map → Surf presets**, convert a test brush into a teleport pair. Move
   its selected exit to a safe landing, verify the link and cyan outline, then
   check undo/redo. Test a stage, a checkpoint plus fall reset, and a booster.
3. Run **Map → VMF compatibility** before and after breaking one target name.
   Confirm the report clears on edits and identifies the unresolved target.
4. Reopen the saved copy and check visgroup assignments, sky, brush materials,
   trigger flags and destination names. Compile and play to verify sky rendering,
   clearance and trigger behaviour. Report the game branch and any differences.

## Entity Report — 2026-12-22

- [ ] On a VMF copy, open **View → Entity Report…** (Ctrl+Alt+E), then
  **Report…** in the Entity browser. Confirm one resizable window, readable
  columns and smooth search on a busy map. Try a duplicate targetname, `#ID`
  (substitute a number), and the name of a target used by multiple outputs.
- [ ] Select a mounted prop in the list. Orbit and zoom the preview. Try a
  missing model, a trigger and a hidden entity; no old picture should linger.
  Double-click or use **Follow with camera** and the arrow keys. Check 2D and
  3D views, unchanged selection and no modified indicator from browsing.
- [ ] Select multiple visible rows with Ctrl/Shift, **Select in map**, then undo.
  Check the normal inspector and selection, including a brush with several
  solids. Edit a name and undo while the report is open. Verify hidden or
  closed-group rows never cause a partial selection.

## Copy and paste in VMF maps — 2026-12-21

Synthetic tests cover same-map and cross-map paste, Cut, history, save/reopen and refusals.

- [ ] In a COPY of a map, select a few brushes, a brush entity's brush and a
  trigger with outputs. **Ctrl+C**, move the camera, **Ctrl+V**: the copies appear
  at the cursor and stay selected. **Ctrl+Alt+V** pastes at the original position.
- [ ] Save, reopen in Hammer++: the pasted objects have new IDs, the trigger keeps
  its outputs and pasted faces keep their lightmap scale and smoothing groups.
- [ ] Copy a displacement and paste it; save, compile and look at it in game.
- [ ] Copy a group and an entity in one VMF. Close that map, open a different
  VMF and paste twice. Save and reopen. Check the group, outputs, new IDs and
  that no unrelated destination visgroup picked up the pasted members.
- [ ] **Ctrl+X** a brush in a disposable VMF. Paste in the same map; undo twice
  to restore the original, then redo twice. Repeat across two open maps, undoing
  Paste in the destination and Cut in the source. Check that a refused Cut leaves
  the selection in place.

## Make Structural, Snap Vertices and ramp seams — 2026-11-25

Automated synthetic tests pass (see `docs/sourcebroom/DEVELOPMENT.md`). Ramp seam
changes are backed by a collision simulation, not by a compile or play test.

- [ ] In a COPY of a map, select the brushes of a `func_detail` (or other brush
  entity) and use **Make Structural**. They should turn into world brushes; with all
  brushes selected the entity disappears. Undo/redo, save, reopen in Hammer++.
- [ ] Select a few off-grid brushes and use **Edit → Snap Vertices to Integer** and
  **to Grid**. Vertices should move; undo/redo; save and reopen.
- [ ] *(Replaced by "Ride a built ramp" above; the builder no longer has these options.)*
  Rebuild an existing problem ramp with the Surf Ramp Builder using the new
  defaults (segment length 256, rounding OFF). Compile and ride every seam in game
  at speed, low and high on the face. Note any seam that still stops you, with its
  approximate heading and incline.
- [ ] *(No longer possible.)* The same ramp with **Round generated vertices** ON; the
  simulation predicts more stops on curves.

## Linux local AppImage — 2026-11-19

Local artifact: `../build/SourceBroom.AppImage` (from checkout), not a published release.
This CachyOS build needsGLIBC2.43; older-distribution release support is not certified.
All automated fixtures below are authored/owned, not original maps or game assets.

- [x] Actual image launcher/metadata/resources/MIME/plugins39checks per Wayland/XCB;
  staged28checks; mounted6backend/theme combinations;6packaging regressions.
- [x] Bundled Qt/GL8backend/app-scale samples with measured DPR/framebuffers;
  Source quality43assertions×8 and synthetic edit/drag/undo100/backend.
- [x] Real portal OpenFile and explicit Close of the probe's sole owned request per
  backend. This is **not** a physical Cancel/file-selection test or widget fallback.
- [x] XCB packaged-editor visible owned window/class and normal WM_DELETE exit0.
  Wayland app_id/buffer startup observed, then controlled own-process SIGTERM;
  **normal Wayland close and taskbar grouping remain unproven**.
- [ ] Launch normally on your desktop; check dock/taskbar icon/grouping, menus and
  keyboard shortcuts. Close normally on Wayland without a forced stop.
- [ ] In owned copies only, use the actual native picker to select a Unicode/space
  path and physically Cancel another request. Check Save As and safe refusal paths;
  do not infer these from programmatic request cleanup or command-line help.
- [ ] Move between real differently scaled monitors, resize/minimize/restore and
  suspend/resume; check picking, text, preview sharpness and GL recovery. Controlled
  QT_SCALE_FACTOR tests do not prove compositor/physical-input transitions.
- [ ] Brief real editing/save/reopen session on owned copies; original/unsupported
  data and refusal guards must remain intact. Keep broader Hammer/game gates below.
- [ ] Build/test releases on the older supported Linux baseline and representative
  target distributions; local GLIBC2.43 packaging is not universal portability.

## A5.61 follow-ups — operator acceptance remains open

Automated8 suites656/452688,18 inspector CTest cases, selected native cases20/3078
and4 offset-painted SDK rooms pass. These are not physical input/Hammer/game gates.

- [ ] In a COPY, select one displacement face with complete ORIGINAL offset rows.
  Enable3D brush, choose **Offset XYZ**, set world-axis X/Y/Z delta per dab, then
  Ctrl+Alt+LMB drag. Initial Shift reverses the whole vector, not the face normal.
  Check changed appearance/bounds, one undo/redo and actual Escape restoration.
- [ ] Change radius/vector/mode during a stroke; the active stroke must keep its
  captured settings. New Distance/Alpha/Offset strokes must not merge histories.
  Missing/partial/session-initialized offset rows must refuse rather than repair;
  explicit numeric initialization stays separate (save/reload before brush use).
- [ ] Browse a large folder set and filter by current folder. Judge popup/layout,
  filtering and cleanup separately from removal of per-folder Qt item creation.
- [ ] Continue existing terrain, long-session, real asset, Hammer and engine checks.
  Powers5/6 remain experimental editor support, not compiler/engine acceptance.

## Retained A5.60 follow-ups — operator acceptance remains open

Eight automated suites649/441826,18 inspector CTest cases and selected native
Windows controls9/581 pass. These are not owner/custom-asset/Hammer/engine acceptance.

- [ ] In a COPY, open Source Prop Browser on large installed/VPK/loose content.
  Observe background scanning, Cancel scan, rapid Refresh list, hide/reopen and
  game-path/document reload. No partial list or stale press may apply. Judge final
  publication/filter stalls separately; cancellation may wait on OS/locks/sorts.
- [ ] Stage a nonzero named part/skin/body. Remount repeatedly before new model
  metadata loads; confirm the staged selection survives without any native edit.
  Confirm unsupported/missing data stays non-actionable and errors are visible.
- [ ] Compare default FGD placement against opt-in **Use preview model bounds for
  placement** for the selected body. The box is static rendered geometry, not a
  collision/physics hull, animation bounds or automatic ground/surface alignment.
  Check explicit class, viewport/grid, one undo/redo and real engine suitability.
- [ ] Continue the terrain/long-session/Hammer/game checks below. Whole-editor
  visible latency remains above60FPS budgets; this wave makes no new speedup claim.

See PLAN_STATUS.md and exact installed receipts. Originals are not write targets;
no rollback/version/binary-backup/release archives and no whole-plan completion.

## Retained A5.59 follow-ups — operator acceptance remains open

Seven automated suites611/440556, native authoring/freshness executions10/2625,
eight CSS/Momentum painted-room builds and four safe6 refusals pass. These are
not owner observations, real shader fidelity or whole-plan acceptance.

- [ ] In a COPY, stage named Body part / Choice and packed integer. Check other
  digits survive, fixed/alias/overflow states, model remount label freshness, then
  explicit matching-prop apply/place and exact one undo/redo. Check real models.
- [ ] Paint Alpha on a selected face with complete native rows. Check Ctrl+Alt+
  left, captured Shift subtraction, clamp0..255, Escape and separate rapid undo
  including Distance→Alpha. No distance/normal/offset/base/power/topology/neighbor
  change, no missing-row repair. Reopen in Hammer and compare actual blend assets.
- [ ] Open a large material catalogue; observe progress, cancel and refresh. Old
  rows must stay disabled until complete, and stale press/hide/remount/reload must
  not apply. Judge final-publication and cold filesystem stalls separately.
- [ ] Longer ordinary sessions on corpus COPIES, matching-SDK compile and actual
  game/Hammer review. Current extended scripts still66–69ms visible edits/~29ms
  drags, not60FPS or all-session responsiveness. Record remaining stalls/errors.

See docs/sourcebroom/PLAN_STATUS.md. No original writes or rollback/version/binary
backups/release archives. The whole roadmap is not complete.

## Retained A5.58 new authoring — operator acceptance remains open

Automated604 cases/434903 assertions, selected native rendering/freshness and
actual CSS/Momentum power2/4 compiler controls pass. These are not owner observations
or complete-plan acceptance. Read docs/sourcebroom/PLAN_STATUS.md first.

- [ ] Edit a COPY. Select an actual supported prop, read its model/appearance in
  Source Prop Browser, stage skin and packed body without changing the map, then
  Apply to the matching prop. Check one Undo/Redo, native custom keys and outputs.
- [ ] Replace only model and confirm other appearance fields survive. Place with
  explicit current-FGD class and staged appearance; check one undo and viewport/
  grid position. Compare real material families/bodyparts against Hammer/engine;
  synthetic fallback triangles do not prove skin textures, physics or class safety.
- [ ] Select one real native displacement face, Face inspector > enable3D distance
  brush; set radius/amount, Ctrl+Alt+left click/drag. Shift at stroke start lowers.
  Check normal mouse behavior, event gaps/voids, visual native-normal direction,
  whole-stroke Escape and one Undo/Redo. Disable opt-in and check material copying.
- [ ] Check unchanged alpha/offset/base/power/topology/neighbors, saved seam data,
  IDs/UV/cache metadata and exact reopen in independent Hammer. No row repair.
- [ ] Compile only supported quoted power2..4 inputs through matching SDK tools;
  inspect warnings and play a new unique map. Power5/6 must refuse before any child,
  not lower power or repair data. Editor preservation/preview is not SDK support.
- [ ] Judge huge scan responsiveness, visible-inspector discrete edits and a longer
  ordinary session. Record stalls; extended scripts still show69–71ms edits/~30ms
  drags and short runs vary, so no60FPS/general-session promise.

No original is a write target, no whole plan is complete and no operator/Hammer/
engine/custom-asset acceptance is inferred. Update the one normal install in place;
no rollback/version/binary backups or release archives.

## Retained A5.52 props — operator acceptance remains open

- [ ] On a work copy, open Source Prop Browser from View or the Entity inspector.
  Check mounted/VPK models, search/folders, orbit/zoom and missing-preview errors.
- [ ] Replace one selected prop model; confirm transform, classname, custom keys,
  outputs, skin/body survive and Undo restores the native map exactly.
- [ ] Choose a suitable current-FGD prop class and place using the active viewport/
  grid. Verify one-step Undo/Redo. Check actual engine usage, not just the preview.
- [ ] Preview skin is NOT applied. Animation/physics aren't simulated. Bodygroup/
  skin authoring and custom-asset/Hammer/engine fidelity still need further work.

Synthetic native rendering and automated guards are not operator observations.

## A5.50 native-loading/painted check — operator acceptance still pending

Native VMF parsing and eligible private scene work now join the cancellable loading
stages. All seven suites, real rendered edit/undo controls and final401-step bounded
strokes pass locally. These do not establish human acceptance,60FPS, custom-asset
fidelity or hours-long stability. Latest transaction frames are roughly34–38ms;
visible-member discrete edits remain99–114ms. An earlier extended frame timeout
is retained and not declared root-caused by successful final rechecks.

- [ ] Open only a COPY. Judge native-loading progress; cancel/reject another open
  and confirm existing unsaved work remains intact before a fresh successful open.
- [ ] Compare repeated edits/drags/undo with the Map member pane and Entity tab.
  Record any stalls, disappearing frames, minimized/occluded window or modal dialog.
- [ ] Inspect actual custom materials/props against Hammer/engine, then work a longer
  normal session and Save As to a new filename. Reopen independently.
- [ ] Check profile-picker names with the preferred accessibility client; automated
  QAccessible names are checked, but operator/screen-reader acceptance is not.

No owner observation is inferred. Fix forward in the normal installation; never
write to original corpus maps or recreate rollback/version trees.

## Retained A5.49 background-loading check — operator acceptance still pending

The new initial Source content stages show progress and support Cancel, Escape and
window-close without publishing an incomplete map. Automated controls preserve both
supplied originals and full material membership; they do not establish painted FPS.
Native parsing still causes roughly0.4second UI gaps locally.

- [ ] Open a COPY normally and judge the progress/cancellation behavior; cancelling
  another open must leave an existing document and unsaved work intact.
- [ ] Reopen successfully, inspect actual custom materials/props, then judge repeated
  painted edits/drags, undo/redo and a longer normal working session.

No new operator observation is inferred. Historical instructions below to keep old
builds are superseded: the owner requires fix-forward operation without rollback/
version folders, binary backups or release ZIPs. Keep original maps protected.

## Owner observation on A5.46; A5.47 performance recheck pending

The owner reports that it works, but map loading is incredibly slow and edits
are extremely laggy. This confirms basic native operation, **not** acceptable
performance or full visual/Hammer parity. A5.47 changes the measured inspector/
archive bottlenecks; local CPU samples and map-window opening improve, but painted
responsiveness and further owner acceptance are not inferred. Loading still
measures8–9seconds locally. Recheck a COPY using the ordinary application.

## Current A5.47 ordinary-editing / CSG checks — still pending operator review

Automated checks are not human acceptance. Use the normal `SourceBroom.exe`, a
COPY of the map and the matching installed Source profile/SDK; no CMD launcher
or MAP conversion. Both supplied forms have automated native editing/save/reopen
and normal-button compiler evidence, but the boxes below remain unchecked.

- [ ] Open the copied map normally; judge selection and repeated vertex/edge/face
  editing responsiveness, including later undo/redo in a normal working session.
- [ ] On spare ordinary brushes, exit handle tools and use Edit → CSG merge,
  subtract, intersect and hollow. Check intended shape/materials/wall thickness
  and exact undo/redo. Hollow thickness follows the grid; a collapsing brush
  should refuse unchanged. Do not use the five terrain brushes as CSG operands.
- [ ] Save As to a NEW VMF, reopen, make another edit and compile through the
  normal Build dialog with the matching SDK. Inspect diagnostics; missing custom
  assets are not a successful visual-parity check.
- [ ] Open that NEW native VMF in matching Hammer/Hammer++ and compare geometry,
  lighting/material data, groups/entities and untouched terrain. No acceptance
  is inferred just because a parser/compiler can read it.
- [ ] Inspect the new BSP in the matching game for the intended CSG collision and
  visual changes, then do the broader map playthrough. Existing A5.43 platform
  runtime evidence is not a new CSG/full-map runtime approval.

Remaining terrain topology/creation/power/group/entity and unsupported transform
cases stay guarded. Earlier Windows preference-rename intermittency is not
presumed fixed by one passing UI run; custom assets remain incomplete. Full Source/Hammer parity is
not claimed.

Only the owner observations explicitly recorded below are confirmed. Do not turn
an automated build/screenshot or a general visual approval into unrelated passes.
Use newly authored maps/copies; never overwrite an original user/corpus VMF.

## A5.39 imprecise cached brushes — pending small owner check

No new owner observation. Whole A5.39 on a COPY; keep whole A5.38/A5.37/A5.25.

- [ ] On a copy of a map where some brushes refused to move in A5.38, move and
  clip one of them, then Save As a NEW file.
- [ ] Open that file in the Hammer that saved the map; the brush should look right.

## A5.38 clip and mirror cached brushes — pending small owner check

No new owner observation. Whole A5.38 on a COPY; keep whole A5.37/A5.36/A5.25.

- [ ] On a copy of one of your maps, clip an ordinary brush (front/back), clip
  another with Both, Undo/Redo, then Save As a NEW file.
- [ ] Open that new file in Strata Hammer or Hammer++ (whichever saved the map)
  and check the clipped brushes look right. Never overwrite an original.

Pending only. If a brush refuses, the log line names the reason; brushes with
imprecise caches (about 17%) still refuse clipping, which is the next fix.

## A5.37 mixed-power displacement seams — pending small owner check

No new owner observation. Whole A5.37 on a COPY; keep whole A5.36/A5.35/A5.25.
Automated tests are not human/Hammer/SDK acceptance.

- [ ] Only if the usual copied map already has neighbouring terrain faces of
  different power: select them, Sew selected displacement position seams, look
  along the seam for a gap, then Undo. No hunt or original-file save.
- [ ] Optional: Save As a NEW copy and open it in matching Hammer; the seam should
  stay closed and the other displacement records unchanged.

Pending only. Mixed-power POSITION seams flatten finer edge detail between coarse
samples; not normal welding, neighbor data or complete Source acceptance.

## A5.36 connected displacement position seams — pending small owner check

No new owner observation. Whole A5.36 on a COPY; keep whole A5.35/A5.33/A5.25.
Inspector281/core2888, full Model322/App50/GL21/Render28 and current UI63/64 known
untouched preference rename are automated, not human/Hammer/SDK acceptance.

- [ ] Only if the usual copied map already has three/four same-power terrain faces
  meeting at a corner: select those faces, Sew selected displacement position
  seams, then Undo. They should meet and return. No hunt or original-file save.
- [ ] Optional separate Save As a NEW copy/reopen in matching Hammer; compare that
  corner and unchanged distance/alpha/other records. Never overwrite an original.

Pending only. Connected2..64 POSITION seams, not normal welding, neighbor data,
mixed-power sewing, arbitrary compiler validity or complete Source acceptance.

## A5.35 static material RGB — pending small owner check

No new owner observation. Whole A5.35 on copies, keep A5.34/A5.33/A5.25.
Automated GPU3847/Model316/UI64/App50/GL21/Render28 is not human/matching-game
shader acceptance; synthetic shared Vertex +real holder/VBO, not native cache.

- [ ] If the usual copied map already has a known `$color`/`$color2` tint, check
  that color only. No search, editing or saving is needed; otherwise leave pending.
- [ ] Optional separate matching-game/Hammer view, not full gamma/HDR/branch
  or general shader equivalence. Scalar1 remains legacy neutral omission only.

## A5.34 terrain blend-modulation masks — pending small owner check

No new owner observation. Whole A5.34 on COPY only; keep whole A5.33/A5.32/A5.25
recovery. GPU3587 and Model315/UI64/App50/GL21/Render28 are automated, not human or
matching-game/Hammer shader acceptance. GPU geometry is synthetic shared Vertex
values through the actual production holder/VBO, not an actual native mesh/cache.

- [ ] If a usual copied map already has WorldVertexTransition terrain with a
  blend-modulation mask, check the visible transition pattern. No editing/saving
  or search for a special map is needed. If none is available, leave pending.
- [ ] Optional separate matching-game/Hammer view of that material. No general
  shader, branch/DX/gamma, performance or full Source compatibility confirmation.

Pending only. Transforms/proxies/masked-blending/selfillum-enabled masks stay
unsupported; stable zero-width threshold behavior is not native-DX bit parity.

## A5.33 displacement position seams — pending small owner check

No new owner observation. Whole A5.33 on COPY only; keep A5.32/A5.31/A5.25 recovery.
Model177/inspector170, full Model314/App50, current UI63/64 known unrelated
preference rename (earlier64pass retained) and old corpus are not human/Hammer proof.

- [ ] Select two same-power native displacement faces with one shared base edge
  but differing edge heights. Sew selected displacement position seam, then Undo:
  positions should meet and return, without changing stored distance/alpha.
- [ ] Optional separate Save As a NEW copy and matching-Hammer check. No smooth
  normal weld, neighbor metadata or guaranteed compiler validity is claimed.

Pending only; no general sculpt, all-layout/full-branch or performance acceptance.

## A5.32 current3D camera draft — pending small owner check

No new owner observation. Whole A5.32 on copies; retain A5.31/A5.30/A5.25 recovery.
Native UI175, full UI64/App50 and retained core/corpus results are not human or
matching-Hammer acceptance. No FOV/projection/roll import.

- [ ] Aim an active3D view on a COPY, then Map inspector -> LIVE native cameras ->
  Read current3D view into draft. Eye/look should fill without moving the viewport
  or dirtying the map. Explicit Apply should write; Undo should restore metadata.

Pending only; no general layout, SDK/branch, performance or full Source acceptance.

## A5.31 displacement XYZ offsets — pending small owner check

Whole A5.31 on a COPY; keep whole A5.30/A5.29 and owner-confirmed A5.25 recovery.
No new owner observation received. Automated offset449/inspector116, Model312/App50,
UI63/64 known unrelated preference rename and corpus controls are not human/Hammer
or measured performance acceptance.

- [ ] On a copied native displacement, select one base face and grid sample. If
  missing, explicitly Initialize zero offset rows. Add1 to Offset Z, Apply, then
  Undo: the vertex should move and return, with stored distance/alpha unchanged.
- [ ] Optional separate check: Save As a NEW copy and reopen in matching Hammer;
  compare the offset sample and unchanged other records. Never overwrite original.

Pending only. Not sculpt/sew/create/re-power or native normal/offset-normal editing,
arbitrary compiler validity, all-layout/full-branch or new GPU acceptance.

## A5.30 LIVE native cameras — pending small owner check

Use whole A5.30 on a COPY; keep whole A5.29 and owner-confirmed A5.25 recovery.
No A5.30 owner observation received. New Model262/live UI136 and Model309/App50,
fresh corpus controls and UI63/64 (known unrelated Windows preference rename)
are not human or matching-Hammer acceptance.

- [ ] On a copied editable VMF with a valid camera, open the Map inspector's LIVE
  native cameras panel below map properties. Change one eye coordinate, Apply,
  then Undo: the record should return and the current viewport should not move.
- [ ] Optional separate check: Add from displayed eye/look, choose the stored
  active record, Save As a NEW copy and reopen. Compare native camera records /
  active selection in matching Hammer, without overwriting the original.

Pending only. This is manual XYZ metadata authoring, not capture-current-view,
projection/FOV import, full-branch/all-layout or measured performance acceptance.

## A5.29 direct saved Source tools — pending small owner check

Use whole A5.29 on a COPY; keep whole A5.28 and owner-confirmed A5.25 recovery.
No A5.29 owner observation received. Tools132, native Qt menu-to-root75 and
regular offscreen UI61/61 are not human or matching-Hammer acceptance.

- [ ] On a saved copied VMF, choose **Run -> Source Tools (Saved VMF)...** and
  confirm the tools open without a save/compile step. If that map offers explicit
  read-only preview, this entry should still open while Compile/Launch stay
  disabled. No edit/save or hunt for a special map is needed.
- [ ] If it already has a valid saved camera, the A5.28 eye-versus-view comparison
  below can use this direct entry. This does not author cameras or import FOV.

All pending; no all-map/layout/branch or measured performance claim.

## A5.28 saved camera view navigation — pending small 3D owner check

Use whole A5.28 on a COPY; keep whole A5.27/A5.26 and owner-confirmed A5.25
recovery. No A5.28 owner observation received. Tools118, actual MapWindow26 and
full UI60/App50 are not human/full-Hammer-camera-state acceptance.

- [ ] If the copied map has a saved camera, open **Run -> Compile -> Native
  metadata / Custom package…**. In3D compare **Go to camera eye** (heading stays)
  with **Go to camera view** (also faces its saved look target). No edit/save or
  hunting for a case is needed. Reload the saved snapshot only when appropriate.
- [ ] If convenient, compare that saved eye/look in matching Hammer. Current
  projection/FOV/zoom are deliberately not imported; camera records/active-camera
  and map history remain read-only. Unsafe/degenerate targets stay disabled.

All pending. Does not enable camera authoring, compile a read-only preview, certify
all layouts/maps/branches or establish performance/new render acceptance.

## A5.27 translucent scalar material opacity — pending small owner view check

Use whole A5.27 on a COPY; keep whole A5.26 and owner-confirmed A5.25 as recovery.
No A5.27 owner observation has been received. Automated material136, brush/prop
metadata10224, synthetic shared-Vertex GPU2693 and full Model299/UI59/App50/Render28/GL21
are not human/Hammer/full-shader acceptance.

- [ ] If a known copied map uses a basic VMT with explicit `$translucent 1` and
  scalar `$alpha`, open it and report whether the brush/prop surface looks sensible
  rather than falling back. No edit/save is needed; no need to hunt for a case.
- [ ] If convenient, compare that same material in matching Hammer/the game.
  Do not strip unsupported parameters, alter original VMTs or overwrite originals
  just to force eligibility. Cutout/terrain/proxy combinations remain unsupported.

All pending. Zero means invisible in this bounded scalar path, not the separately
unsupported alpha-test-reference sentinel0 or terrain weight. No measured speed,
all-map/branch or full native prop GPU-pipeline claim.

## A5.26 explicit missing terrain alpha — pending control/Hammer check

Use the whole A5.26 kit on a COPY; keep whole owner-confirmed A5.25 as recovery.
Automated Core80/Map124/UI64 and full Model298/UI59/App50/Render28/GL21 do not
confirm layout/feel or native Hammer interpretation. No A5.26 owner observation
has been received.

- [ ] On one copied terrain face that offers **Initialize zero alpha rows**, press
  it, set one sample Alpha128, then undo alpha and initialization separately.
  Confirm the controls distinguish table creation from height/alpha changes.
- [ ] If convenient, Save As a NEW file, reopen and inspect that weight in the
  matching Hammer++ branch. Never replace an original or strip present partial
  native data to force eligibility. Existing duplication/topology guards remain.

All pending. This is not painting, measured performance or all-map/shader/branch
acceptance. A5.25's confirmed view is not a manual pass for these new controls.

## A5.25 brush vertex upload — owner-confirmed same-map view

A5.24 owner observation is FAILED: loading the supplied large VMF scattered
vertices and made the view unusable. A5.25 fixes the actual36/32-byte cache/upload
mismatch; automated production-upload141 and packed-GPU2597 checks do not replace
this human check. Use the whole A5.25 kit and a COPY; A5.23 is fallback, not A5.24.

- [x] Reopen the same copied VMF and confirm brush geometry and edges stay in place
  and the viewport is usable. The owner replied “yep, works” to the A5.25 same-map
  geometry/edges check. This confirms the observed view, not unrelated editing.
- [ ] If convenient, check one supported terrain alpha change/undo separately.

The owner confirmed the requested A5.25 view check and asked to continue
development. Terrain alpha/undo, saving, performance, other maps and Hammer/compiler
acceptance were not separately confirmed. Original VMFs must not be changed for
these checks; no broader pass is implied.

## A5.24 basic terrain blend preview — FAILED owner load, superseded

Use the whole A5.24 kit and a COPY with a basic WorldVertexTransition displacement.
Keep the whole A5.23 kit as unmerged recovery. Automated real GPU2580 and full
Model296/GL21/UI59/App50/Render28 do not confirm these human observations. The prior
intermittent preference-fixture failure is not proven fixed. The owner subsequently reported scattered vertices/an unusable VMF view;
that failure is confirmed, not acceptance. Do not use this kit for the checks below.

- [ ] Select one supported terrain face and one native grid sample in
  **Displacement vertex**. Try **Alpha0** then **Alpha255** with **Apply alpha**;
  confirm its neighboring triangles change between the two material layers
  without moving terrain. Undo/redo and check controls at normal window size.
- [ ] Save As a NEW VMF, reopen and confirm the stored weight and local blend.
  Compare that weight in matching Hammer++/Source branch if convenient. Record
  the actual material/branch observed; bump/detail/specular/masks and full Source
  shader parity are not promised by this linear preview.

The planned blend checks below were not confirmed; the A5.24 load failed first.
No original VMF writes, painting, missing-row creation or permission
bypass is part of this check. Visual approval is not measured performance or
universal shader/map/native-compiler acceptance.

## A5.23 stored displacement alpha — pending owner/Hammer check

Use the whole A5.23 kit and a copied VMF with a supported native displacement.
Keep the whole A5.22 kit as unmerged recovery. Automated Model294/current alpha
inspector and source-preservation checks do not confirm these observations.
Full UI58/59 retains the known unchanged Windows preference-fixture failure.
No A5.23 owner observation has been received.

- [ ] Select one terrain face, choose a native grid row/column in **Displacement
  vertex**, set a fractional **Alpha (0..255)** and press **Apply alpha**. Undo/redo
  and confirm the controls are clear at normal window size without moving terrain.
  Distance is a separate action; stored weight does not promise shader blending.
- [ ] Save As a NEW VMF, reopen and compare its stored terrain alpha in matching
  Hammer++/Source branch if available. Record only the actual observed control,
  weight and branch; paint/smoothing/material parity are not implied.
- [ ] If a map lacks complete alpha rows, alpha controls should stay unavailable
  without disabling otherwise valid distance editing. Do not add/strip native
  blocks or overwrite an original to force the check.

All pending. Visual approval is not numerical performance or all-map/native-
compiler acceptance; no new material-blending or complete Source claim.

## A5.22 explicit visgroup RGB — pending owner/Hammer check

Use the whole A5.22 kit and a copied VMF; keep the whole A5.21 kit as recovery.
Automated Model292/UI59 and source/build checks do not confirm these observations.
No A5.22 owner observation has been received.

- [ ] Select a supported record in **Map → LIVE native manual visgroups**. Change
  R/G/B to17/128/255, press **Set RGB on this visgroup only**, then undo/redo.
  Confirm the RGB column/controls and record identity remain understandable.
- [ ] Save As a NEW VMF, reopen and inspect that record's RGB in matching Hammer++.
  This is own-record metadata, not promised member/object tint or propagation.
- [ ] If testing a new/colorless record, confirm **not stored** remains true until
  explicit Set; white controls are a draft, and name/reparent must not store it.
  Unsupported/repeated scalar color should preserve bytes/refuse only RGB, with
  general protected-record restrictions still explicit. Do not overwrite originals.

All pending. Visual approval confirms only the actual observed case, not full
Source branch/renderer/performance compatibility or data-integrity measurements.

## Existing A5.22 plain-brush affine behavior — pending owner/Hammer check

- [ ] On a copied VMF with a plain uncached non-displacement brush, try unequal
  axis scaling, shear and mirror/flip, undo/redo and Save As/reopen in Hammer++.
  Check both UV-lock modes only if useful. This capability already existed; the
  six-arm automated proof corrects broad docs, not a new product feature. Cached,
  opaque, displacement and prop restrictions remain separate. No observation
  received; never use original files or infer all-map acceptance from this case.

## A5.21 live manual visgroups — pending owner/Hammer check

Use a **copied editable** CSS/Momentum VMF in the whole A5.21 kit. Keep the whole
A5.20 kit as recovery; never overwrite an original or merge DLL sets. Automated
Model289/UI58/App50/Render28, actual cache128 and preservation checks do not check
these boxes. No new A5.21 owner observation has been received.

- [ ] In **Map**, scroll to **LIVE native manual visgroups**. Create a root/child,
  rename it and move an early child to Root while another root exists. Confirm
  the panel remains usable at normal window size and the destination order is clear.
- [ ] Assign one ordinary selected object; Hide members then Show members and
  undo/redo. Inspect own/effective native versus ordinary session causes. If useful,
  assign a highlighted hidden unassigned member row to a group then Show it.
  This must not make protected/unsupported geometry pickable. Automatic/wrapper
  causes are displayed but not authored by these controls.
- [ ] Save As a NEW VMF, reopen and inspect the intended hierarchy/membership in
  matching Hammer++. Report the actual tool/branch/diagnostic if it differs.
  Do not infer a complete Hammer checkbox or automatic-visibility implementation.
- [ ] Retry the previously reported ordinary cached brush on a COPY: move/duplicate,
  undo/redo, Save As and reopen. Report any remaining refusal with the exact gesture;
  cached group/clip/reparent/topology and terrain ownership remain separate guards.

All are pending. A visual approval only confirms what was actually observed, not
numerical performance, all-map compatibility or source-preservation measurements.

## Retained A4 independent acceptance

- [ ] **A4 independent Hammer++ reopening.** Open the native-edited authored room
  copy in the appropriate Hammer++ branch (no save needed). Confirm the room,
  ramp and brick texture orientation load without a parse/geometry error.
  Automated native reopen plus CSS/Strata compilation already passed; this is
  the independent editor/visual gate. Record the actual observation and branch.
- [ ] **A4 ramp joins/collision and editor feel.** In the Windows SourceBroom
  candidate, open a copy of the supplied starter, move its existing plain ramp
  one small grid step, undo/redo, Save As, and compile/play with an installed
  matching toolchain. Walk up/along the ramp and inspect the join/UVs. Report
  visible gaps, unexpected collision or surprising controls. Existing automated
  FTESurf compile/load/body logs do not prove this manual feel check.

## A5 owner feedback — observed, limited scope

The owner reports that **some** supplied Momentum Hammer VMFs load, while many
show `Native VMF load refused: VMF entry 938: invalid or unbounded Source solid`.
They describe program startup, map loading and opening the materials window as
very slow. This is actual qualitative owner evidence, not measured latency/FPS,
all-map compatibility or approval of prop/shader/I/O/collision correctness.
The compatibility/performance follow-up is active; the specific checks below
remain pending until actually observed and confirmed.

## A5.1 usability retry — pending owner observation

- [ ] Retry the map that produced entry 938, using the new candidate executable
  and a copied VMF. Report the profile and exact diagnostic if it still refuses.
- [ ] Open the material browser, scroll briefly and select a familiar material.
  Report whether startup/map opening and browser responsiveness feel improved;
  this observation does not establish a measured speedup or visual parity.

## Rendering/material feedback after A5.3 delivery — observed, limited

The owner reports that one previously refused supplied map now loads, but geometry
and prop models appear inside out. They also report an excessive per-folder list
in material settings and request game-named material-root entries. This confirms
that opening observation only: exact binary/profile hashes, complete geometry,
correct rendering and improved texture latency were not independently confirmed.
External map names/content stay out of public notes.

## A5.7 authored cutout appearance — pending

- [ ] Open a **copied** familiar map with a fence/grate using an explicit
  supported alpha-test threshold and compare holes/edges to the matching game.
  Do not change installed VMTs/original maps for this check. Supported thresholds
  are finite and above0 through1; absent uses the prior0.5 preview fallback,
  explicit zero remains unsupported. Report fallback/edge differences. This is
  not scalar opacity, every shader, arbitrary game defaults or performance proof.

## A5.6 material retry — overall visual approval confirmed

After the A5.6 delivery, the owner replied: **"looks dope! please continue!"**
This is qualitative approval of the result they observed. Exact map/profile,
individual two-sided surfaces, full shader/backface-lighting parity, independent
Hammer reopening and numerical performance were not specified or measured.
The detailed comparison below remains pending, not retrospectively passed:

- [ ] In a **copied** map with matching content, look at a familiar two-sided
  fence, foliage or thin prop from both sides and compare the game. Do not edit
  installed VMTs or the original map. Report a remaining fallback or unexpected
  transparency; this is an appearance check, not full backface lighting, all
  models/shaders or numerical performance acceptance. The continuation request
  after A5.5 did not itself confirm A5.5 or A5.6 appearance.

## A5.5 inherited Patch material appearance — pending

- [ ] If a familiar brush/prop uses a Source Patch VMT, open a **copied** map
  with matching content. Confirm the inherited/replaced base image appears where
  a fallback did previously and compare the actual game. Keep original materials
  and maps unchanged. Report a remaining diagnostic, not a full shader/branch
  verdict. This feature does not add displacement geometry or new map editing.

## A5.4 rendering/material retry — overall visual acceptance confirmed

On 2026-10-25, after the A5.4 delivery and requested orientation/material-root
retry, the owner replied: **"Epic! looks good! continue!"** This accepts the
observed visual result. It does not independently attest every detailed action
below, matching Hammer reopening, all models/shaders, complete geometry or any
numerical performance improvement. Unreported detailed subchecks remain explicit:

- [ ] Open a **copy** of the reported map in the new candidate with matching
  content configured. Look at a brush exterior and a familiar prop from outside.
  Confirm faces no longer appear inside out or unexpectedly see-through; report
  any remaining case. Do not infer all-model, lighting or complete-map parity.
- [ ] Inspect Material Collections: confirm the game/profile-named root entry
  replaces the long folder list and familiar materials remain selectable. Existing
  partial selections should not change just by opening settings. On an editable
  copy, optional enable/disable/undo should restore the previous selection.

## A5.3 compatibility and texture feedback — still partly pending

The owner again reports that many maps do not load and textures feel very slow.
This is qualitative prior-build feedback, not A5.3 acceptance or measured timing.

- [ ] On a **copy** of one previously refused VMF, choose the correct game profile,
  accept **Open read-only preview**, and confirm the persistent READ ONLY warning,
  missing-solid/unlocated counts, camera movement and selection/undo. Some geometry
  may intentionally be absent. Confirm entity dragging/creation is unavailable.
  If desired, save an unchanged native copy under a **new** name; do not overwrite
  the input. Report an exact diagnostic if it still refuses.
- [ ] Open a familiar normally editable CSS or Momentum map, browse/scroll a small
  set of materials and select one. Report whether textures progress and interaction
  feels less stuck. Do not turn this into numerical startup/FPS, shader-parity or
  long-session residency evidence.

## A5.2 basic native authoring — pending

- [ ] Create a new CSS or Momentum map from its native starter (or use a copy).
  Draw a small closed brush, move it, duplicate it, delete the duplicate and
  undo/redo. Add a simple point entity from the configured game's definitions.
  Save As a new `.vmf`, reopen in SourceBroom and matching Hammer++, and confirm
  both objects, placement and texture orientation. Do not overwrite an original.
- [ ] On a copy, make a plain brush entity such as `func_detail`, duplicate the
  whole entity and then one selected brush within it. Delete/undo a last brush.
  Confirm native ownership and unrelated metadata survive independent reopening.
  Refusal for opaque/unsupported data is intentional; report the exact action
  and message rather than attempting a MAP export to bypass it.

## A5 authoring-tools candidate — also pending

- [ ] **Ordered native outputs and property hints.** On an owned copy of a CSS or
  Momentum map, select an existing entity with repeated outputs. Change one
  delay, undo/redo, Save As, then reopen in matching Hammer++. Confirm row order,
  repeated events, parameter text and the changed value. Unknown original data
  must remain present. FGD input/output declarations must not appear as invented
  ordinary properties; real stored same-name keys remain real keys.
- [ ] **Familiar prop preview.** With matching installed content configured, open
  one prop-containing copy for CSS and one for Momentum. Report whether the
  expected static mesh/material appears or which diagnostic fallback is shown.
  Do not infer animation, game collision or all-model support from one mesh.
- [ ] **Saved metadata/camera tools.** Save a copy, open Run -> Compile -> Native
  metadata / Custom package, inspect a known group/visgroup/hidden/cordon/camera,
  then try Go to camera eye. Confirm the read-only interpretation and eye-only
  navigation are understandable; no visibility/clipping authoring is promised.
- [ ] **Custom distribution workflow.** With authored/custom-only content you
  have rights to distribute, discover/review a plan, separately approve it, and
  write a new ZIP. Inspect exclusions/unresolved items and extract to an owned
  folder. Confirm no installed stock content or original BSP was changed. This
  visual/manual check is not licence or complete-dependency certification.

## A5.8 native displacements — pending owner check

- [ ] Open a **copy** of a CSS or Momentum VMF with a raised displacement.
  Confirm the terrain is raised (not its old flat base) and face selection lands
  on the visible surface. This is a quick appearance check, not shader parity.
- [ ] Select one displacement face. In **Displacement vertex**, choose a row and
  column with editable source data, apply a small distance change, then undo/redo.
  Save As a new VMF and open the copy in matching Hammer++ to compare that vertex.
  No original map is a write target. Creation, sculpt/power/sew and arbitrary base
  transforms remain unsupported in this foundation; disabled/refused actions are
  not permission to convert through MAP or overwrite the original.

## A5.9 translation / fixed-studio skins — pending owner check

- [ ] On a **copied** VMF, select one whole raised displacement brush in object
  mode. Move it a small grid step, confirm base/raised surface stay together,
  undo/redo and Save As a new file. Compare its position in matching Hammer++.
  Rotation/scale/shear/flip and sculpt/topology remain unsupported.
- [ ] If using a Source FGD with a simple fixed studio/studioprop model path and
  matching multi-skin assets, change the entity skin0->1->0 and compare the preview
  with matching Hammer++. Explicit/legacy/dynamic declarations are separate
  preserved forms, not newly certified. No asset or original VMF is a write target.

## A5.10 native rotation — pending owner/Hammer check

- [ ] On a **copied** VMF, select one whole raised displacement brush in object
  mode, rotate it a small angle, undo/redo, and Save As a new file. Compare its
  position, shading and UVs in matching Hammer++; confirm later distance editing
  still works. Scaling/shear/flip/sculpt/topology remain unsupported. Untyped
  vector metadata and unsafe numeric motion must refuse, not flatten/drop data.
  No original map is a write target; automation does not check this box.

## A5.11 uniform scale / static bodygroups — pending owner check

The question about when VMFs become editable did not confirm an editing or saving
observation. Basic editable VMFs already exist; preview-only windows still refuse
editing. These checks are for the new candidate, not retrospectively passed:

- [ ] On a **copied** editable VMF, select one whole raised displacement brush,
  scale uniformly by2, undo/redo, and Save As a new VMF. Compare terrain position,
  height and UVs in matching Hammer++. Nonuniform/shear/flip and sculpt/topology
  remain guarded; report a refusal rather than bypassing preservation checks.
- [ ] With matching owned/installed content and a known bodygroup prop, change its
  body value and skin separately. Compare visible parts, selection bounds and
  a relevant entity-browser thumbnail with Hammer++/the game. A blank model choice
  should hide that part. No asset/original VMF is a write target; static preview
  does not certify animation, collision, all models or measured GPU memory.

## A5.12 native ordinary clip — pending owner/Hammer check

The candidate receipt identifies the final portable binary. This new human check
is pending, not inferred from source/model/tool/runtime checks:

- [ ] On a **copy** of an editable VMF, select one loaded ordinary world brush
  (no displacement). Clip with Front or Back, undo/redo and Save As a new VMF.
  Compare the shape, cut material/UVs and remaining brush faces in matching
  Hammer++. No original map is a write target. BOTH, generated/duplicated solids,
  brush entities and opaque/reference cases remain guarded in this first slice;
  report a refusal rather than bypassing it through MAP export.

## A5.13 fresh/duplicated/entity clipping — pending owner/Hammer check

- [ ] In a **new editable** CSS/Momentum map or owned copy, draw and duplicate one
  plain closed brush. Clip one with Front or Back before its first save, undo/redo
  and Save As a new VMF. Compare shape, cut material/UVs and surviving faces in
  matching Hammer++. If convenient repeat within a plain `func_detail` entity.
  No original map is a write target. BOTH, displacements and hidden/opaque/reference
  ambiguity remain guarded; report exact refusals rather than bypassing native
  preservation through MAP export. Test counts/review are not this observation.

## A5.20 ordinary polygon-cache ownership — pending owner retry

- [ ] In the whole A5.20 kit, open a COPY of either original/Hammer++ map. Select
  an ordinary NON-terrain brush, duplicate it and move the copy one grid step.
  Undo/redo, Save As a NEW file and reopen. Duplicate/delete the reopened copy
  and undo. Report exact tool/diagnostic on refusal; never strip native blocks.
- [ ] If convenient, inspect that saved copy in matching Hammer++ for intact
  copies/materials/geometry. This is independent editor observation, not inferred
  from SourceBroom's native reopen or automated test counts.

Pending. BOTHactual128/focus91/model260/App50 are automated evidence, NOT a human
pass. Displacement ownership, cached-member groups/target ancestry, reparenting,
clipping/topology and unknown/malformed payloads remain guarded. Existing A5.19
terrain motion remains available. Keep whole A5.19 as recovery without merging DLLs.

## A5.19 native terrain movement — pending owner retry

- [ ] In the whole A5.19 kit, open a COPY of either map. Select a terrain brush,
  move one grid step, undo/redo, Save As a new file and reopen.
- [ ] If useful, try a proper rotation or positive UNIFORM scale and check terrain
  shape/normals in the editor or matching Hammer tools. State the exact tool and
  diagnostic if it refuses; don't strip native payloads or overwrite originals.

Pending. Both actual terrain Map61/focus83/model252/App50 are automated evidence,
NOT human visual/Hammer/compiler passes. Nonuniform/shear/reflection/topology and
unknown/stale/unmatched payloads remain guarded. Keep whole A5.18 as recovery.

## A5.18 original and Hammer++ edits — pending owner retry

- [ ] In the whole A5.18 kit, open a COPY of the original VMF OR its `_h++`
  counterpart. Move the previously refused brush, undo/redo, Save As a new file
  and reopen; report the exact tool and diagnostic if anything still refuses.
- [ ] Optionally inspect the saved copy in matching Strata/Hammer++ for intact
  brush shape/cached vertices/preview settings. No original is a write target.

Pending, not inferred from automated actual-map54/focus80/model249/App50 passes.
Only same-incidence/winding content changes; mixed caches/mirrors/topology/other
opaque operations/combined displacement-base motion stay guarded. Nonempty LUT/
texlight/backgrounds or future root data still refuse. Keep whole A5.17 recovery.

## A5.17 native point-data brush edits — pending owner retry

Reported negative in A5.16: owner could load a Strata map but a native brush-content
edit refused with an opaque attachment error. Tool/gesture was not specified.
Automated reproduction identified side point_data. This is NOT an A5.17 human pass.

- [ ] Open a COPY of the ORIGINAL VMF in the whole A5.17 kit. Select the brush
  that refused, move one grid step, undo/redo, then Save As a new file and reopen.
- [ ] Confirm the exact previously failing tool now works; if it was face/vertex
  editing or clipping rather than movement, state which action and new diagnostic.
- [ ] If useful, inspect the saved copy in matching Hammer/Strata tools for intact
  brush shape/cache data; no automatic compiler/Hammer interpretation claim.

All pending. Same-incidence/winding movement/rotation/positive-scale/content edits
only; topology/mirrors/point-data clone/delete/group/clip and combined displacement
base motion remain guarded. `_h++` uses vertices_plus and was unsupported in
A5.17; A5.18 separately admits the bounded case above. Never strip blocks/overwrite originals as a workaround. Keep the
whole A5.16 kit as recovery. Automated Map42/focus77/model246 are not human passes.

## A5.16 live native cordons — pending owner/Hammer check

Use a **copy**, retaining the whole A5.15 kit as recovery.

- [ ] In map properties find Live native cordons. Add an inactive modern record,
  edit its bounds/flags/name, add a second box, Apply and undo/redo. Confirm the
  panel shows UNSAVED changes and is readable/useful.
- [ ] Fit from an ordinary selected brush; confirm selection and soft-map bounds
  stay unchanged. Apply without changes should not add history or dirty state.
- [ ] Save As a new VMF and open it in matching Hammer++: intended cordon records,
  boxes and flags retained, unrelated map data unchanged.
- [ ] If available, edit a loaded legacy cordon's bounds/active then undo and
  reopen without conversion. Do not overwrite an original to test refusal.

All are pending. This is native metadata authoring, not viewport clipping or a
promise that a compiler applies a region. Any actual selected SDK/cordon compile
behavior needs its own owner observation. Automated UI/model tests are not these
human/Hammer/appearance passes; A5.15 grouping checks below also remain pending.

## A5.15 ordinary native groups — pending owner/Hammer check

Use a **copy** in the whole A5.15 kit, retaining whole A5.14 as recovery.

- [ ] Group two plain brushes with the existing action: no native name prompt;
  label derives from the group ID. Open it, edit a member, undo/redo, close and
  ungroup.
- [ ] Save As a new VMF and reopen in matching Hammer++: same objects, IDs and
  membership, native entity solid ownership, and no lost repeated/unknown data.
- [ ] If convenient, include a point entity and a nested group; Ungroup dissolves
  only the selected immediate container. Reopen member order is native lexical
  order, not a promised arbitrary selection-created sequence.
- [ ] Check grouped ordinary creation/duplication and Front/Back/Both visually if
  useful. Hidden/visgroup/layer/linked/opaque operations must not become an authoring
  workaround; never write the original just to test a refusal.

All observations above are **pending**. Runtime/model/UI checks and static review
are separate evidence, not a human/Hammer pass or complete Source compatibility.

## A5.14 BOTH clipping / actual preview — pending owner/Hammer check

- [ ] On a copied or fresh plain brush, place a plane through it and choose Both.
  Confirm two closed halves are selected; undo restores the original, redo restores
  the halves. Save As a new VMF and compare shape/cut texture placement in matching
  Hammer++. If convenient repeat in a plain brush entity. A missing/tangent plane
  should not delete an untouched brush. No originals are write targets; automated
  data/identity/preview checks do not substitute for this observation.

Pending is not failed, but neither is it complete acceptance. Once confirmed,
record only what was observed; do not infer measured performance, preservation
or support for other Source branches from a visual check.

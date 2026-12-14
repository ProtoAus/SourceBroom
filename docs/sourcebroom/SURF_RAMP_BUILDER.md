# Surf Ramp Builder

The builder sweeps a selected **end face / cross-section** into a solid native
Source VMF ramp. It does not extend the riding face from an edge, generate a
hollow tunnel, or author displacements. The construction controls are arranged
like a track builder: steer, change incline, bank, preview another section, then
build the complete route.

## Use

1. Open a writable Source VMF and select **one ordinary brush end face**. A
   triangular surf-ramp end profile is supported, as are other convex planar
   profiles with 3–32 vertices. Hidden/locked or displacement faces refuse.
2. Choose **Tools → Surf Ramp Builder…**. The floating, nonmodal popup leaves the
   map views available for camera movement. A detached ghost previews the ramp
   without changing map data, consuming native IDs, or adding undo history.
3. Set the **section arc length** and the **button angle**. The button angle starts
   at 45°, but accepts other values, including larger turns. Left/right, up/down,
   and bank buttons set the corresponding change for the current section. The
   numeric turn, incline, and bank fields can also be edited independently.
4. **Add next section** keeps the section being previewed and appends a straight
   next section of the same length. Adjust that new section as needed. **Back /
   remove last section** removes the current last section and restores the prior
   section's controls. These are preview operations, not document undo commands.
5. Adjust resolution, rounding, material and wireframe if needed. A rejected
   combination displays a reason and disables Build; it never silently omits a
   failed section. All sections currently in the ghost are part of the build.
6. **Build Ramp** inserts the complete route and closes the popup. The insertion
   and selection are **one normal undo step**. Ctrl+Z restores the original map;
   redo restores the same created native identities. Cancel/close does not build.

The source brush is not replaced or edited. Generated brushes use its native
owner when that owner passes the existing native addition admission rules.
Unsupported native owners refuse rather than moving geometry to a different owner.

## Angle conventions

- Angles are **relative changes**, not absolute target angles. Zero bank change
  carries the incoming cross-section's orientation; it does not flatten the ramp.
- Positive turn bends left about world up. Positive incline bends upward about
  the current horizontal right axis (with a stable fallback for vertical travel).
- A pure turn or incline follows a circular arc; an inclined turn can be a helix.
  With both turn and incline nonzero, they are components of one curvature vector,
  **not two independent final Euler heading/pitch targets**. Use the ghost to check
  the combined shape. Steering around a direction parallel to world up naturally
  cannot change that travel direction.
- Bank changes twist the profile around travel, eased at both ends. Profile
  transport avoids adding unintended tangent-axis spin from the curve itself.
- Larger/custom angles are allowed only when the resulting ramp remains valid.
  A tight bend or return into the source can fail even though its numeric angle is
  within the controls' range. Increase arc length to increase bend radius.

## Resolution, rounding and seams

**Maximum segment length** (default **256** units) and **maximum angular step**
(default 5°) control sampling of curved sections. Consecutive sections with no
turn, incline or bank are combined into **one straight brush** before rounding
and brush budgeting. Back still removes one planned section at a time. Smaller values create a
closer curve approximation with more brushes, and therefore more seams. Coplanar
hull faces are merged by brush construction; this is not a global minimum-brush
optimizer. The status reports the actual brush count. The default budget is 512
brushes for one build; there are hard bounds of 1024 brushes and 64 planned sections.

**Seams and compiled collision.** Every seam between two cells is a place where a
Source-style player trace can snag. When the player box is within 1/32 unit of the
riding face and moving slightly into it (gravity does this every tick), the engine's
box trace can report the *next* cell's leading cap or edge bevel as the hit plane.
Hitting a seam bevel costs speed; hitting the cap, which faces the player, is a dead
stop. The builder therefore:

- emits straight sections as single brushes and samples curves by angle by default;
- never emits a face that VBSP would rotate onto a world axis. VBSP's `SnapVector`
  replaces any plane normal within about 0.26° of an axis by the axis itself; at a
  seam cap that moves the cap off the riding faces that meet it. A section whose
  cells would contain such a plane is resampled with up to 16 more cells.

These rules come from a seam simulation (VBSP float32 plane parsing, `SnapPlane`,
plane merging and `AddBrushBevels`, then a 32×32×72 box swept across each seam
with the Quake/Source `CM_ClipBoxToBrush` algorithm). Over the same 19 straight,
turn, downhill, helix and bank routes at ordinary and +40000 coordinates, the old
defaults produced 845 seams, 164 snagging seams and 2 routes with a dead stop; the
new defaults produce 177 seams, 31 snagging seams and no dead stop. Banked sections
still snag mildly at most seams. This is a model, **not** an in-game result.

**Round generated vertices to whole units** quantizes each new shared vertex once;
it never rounds the original attachment independently. **It is not recommended
for curved, inclined or banked ramps:** each vertex moves by up to about 0.9 units
on its own, neighbouring cells meet at uneven angles, and in the simulation rounded
curves had dead stops at a third or more of their seams. Unrounded vertices are
written to the VMF with full precision and compiled without that damage. Rounding
can also warp a cap, collapse a small feature, or invert a tight cell; such results
refuse. The same applies to **Edit → Snap Vertices to Integer/Grid** on a finished
curved ramp: it now works on native brushes, but it rounds every vertex independently.

The output is a **faceted convex-brush approximation**, not an analytically smooth
surface. Adjacent segments come from the same canonical station vertex arrays and
each cell's reconstructed caps are compared with the shared station profile
(geometry tolerance **0.0001 world units**). Closed/fully specified caps, world
bounds, folds, degeneracy and positive-volume overlap are validated. A late failure
rejects the complete preview instead of leaving a gap or a partial route. None of
this proves the compiled map has no ramp bugs: compile and play-test with the
intended engine/compiler. No Hammer, compiler, or in-game owner acceptance is
implied by the editor preview.

## Materials and lifetime

**Keep each side’s original material** is on by default. Each edge of the selected
profile extends the adjacent side's material and lightmap scale, including both
triangles of a twisted panel. The far end uses the selected end's material. New
attachment and internal caps use `tools/toolsnodraw`. The existing brush, including
its end cap, is not changed. To use one material on all exposed faces instead,
uncheck Keep and type the VMT name, or click **Use current material**.

**Pinstripe — follow the bend** continues each adjoining face’s texture. Position
and rotate your stripes on the original ramp first, then select its end cap to
build. Both ends of each attachment edge use the original texel coordinates.
Offsets, mirrored scales, rotated axes and skew carry into the bend instead of
restarting the pattern at zero. The material override changes the image, not the
reference placement; use the same image dimensions to keep the same repeat size.
Each side is independent. A twisted pair of triangles shares its diagonal UVs.
A flat quad still has one affine projection: the two rails of a tight turn can
stretch differently. If a seed side has an edge-on, collapsed projection, only
the first texel can be used as a starting point. Use a repeating material and
smaller angular steps for tight bends.

**Already built?** Select the riding face whose placement you want to keep
**first**. Add the rest of one continuous strip, choose a texture in the Source
material browser and click **Pinstripe selected faces**. Alternatively, **Tools →
Pinstripe Selected Faces** uses the current material. The first face retains its
exact UVs, even in the middle of a strip. The tool follows shared edges in both
directions; the remaining selection order doesn’t matter. Include one quad or both
triangles of each panel per brush, across at least two brushes. Leave out the
sides, caps and any displacements. Branches, loops, gaps, unmatched triangles and
degenerate projections refuse the whole edit. This is a single undoable material/UV
edit; it neither rebuilds brushes nor merges existing geometry.

Changing the source, selection, native owner, map or transaction context invalidates
the ghost. Content/material replacement retires detached material references before
the old assets are destroyed. Close the builder and select the current end face
again after invalidation. The tool will not adopt an unrelated active transaction.
If an observer opens a nested foreign scope during insertion, only that scope's
owner may close it; the builder defers cancellation of its own parent rather than
committing/cancelling whichever scope happens to be on top.

Popup completion retires timers and tool callbacks, independently of delayed QObject
destruction. A rapidly reopened popup is a new session; queued work from the old one
cannot overwrite or close it. The fixed footer and scrollable controls keep Next,
Back, Build, Cancel and validation messages accessible on smaller displays.

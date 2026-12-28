# Surf Ramp Builder

Continues a surf ramp from its end, one piece at a time, like laying track. You
pick shapes and levels; the builder keeps the ramp on the grid where it can and
takes care of the seams. The result is ordinary world brushes in your VMF.

## Use

1. Select **the upright end of a ramp**, not the surface you ride on. **Shift+click**
   a face, then **Ctrl+Shift+click** to add others. Or **Shift+Alt+double-click**
   to select the whole connected surface on that plane.
2. Open **Tools → Surf Ramp Builder…**. The map stays usable, so you can fly around
   while the window is open. The piece you are shaping glows and fades slowly.
3. Shape it:
   - **Direction:** five picture buttons, from 90° left over straight ahead to 90° right.
   - **Size:** 256, 512, 1024, 2048 or 4096 units. This is the length of a straight piece,
     or the radius of a turn.
   - **Slope:** from 45° down to 45° up in nine notches, with **Level** in the middle.
   - **Bank:** 15°, 30° or 45° to either side, with **Upright** in the middle.
4. **Add Piece** (or Enter) keeps the piece and starts the next one. **Remove Piece**
   goes back to the one before.
5. **Build Ramp** turns the whole preview into brushes, as one undo step.

**One end, several brushes?** Select up to 32 adjoining faces that face the same way
on the same plane, under the same parent (layer, group or entity). The title shows
how many faces you picked. Only their outside outline continues: two triangles can
become one wedge, for example. They can share part of an edge, but touching at a
corner isn't enough. The outline must be convex, with at most 32 corners, no gaps,
holes or overlaps. The builder won't fill in a notch. It leaves the originals alone.

Slope and bank say how the ramp is **at the end of the piece**, not how much they
change. To level out, set **Level**; you never have to undo earlier angles by hand.

**Closed it by accident?** Pieces are kept until you close the map, separately for
every ramp end. Open the builder again to go on, even with nothing selected. If the
map or the selection changes underneath, choose **Continue Ramp**, which then takes the
place of **Add Piece**. After undoing a built ramp, select the same set of end faces
again to get its pieces back. **Start Over** throws
the pieces away. They are not written to the VMF.

Under **Look**, choose whether to continue the ramp's own materials, pick one material
for all sides instead, bend textures along with the ramp, or hide the brush edges.

## Grid

Straight pieces and turns of 45° and 90° end on whole units if the end face is on the
grid, at a multiple of 45°, and upright. Slopes raise the profile straight up instead
of tilting it, so its width stays on the grid too. Points in the middle of a turn can't
all be on the grid: rounding them is what causes ramp bugs. Banked ends aren't on the
grid either, but the ramp returns to it when it is upright again.

An end face at another heading works as well. The ramp keeps that heading and is just
as smooth, but can't follow the grid.

A turn that is too tight for a wide ramp gets a larger radius, and the window says so.
If a combination can't be made without a broken brush, the window says so and **Build
Ramp** is disabled; nothing is left out silently.

## Seams

A Source player can snag where one brush ends and the next begins. The builder:

- makes straight runs one brush, across pieces;
- bends in even steps, on a fixed 64-sided circle, so there are no creases of almost
  zero degrees and no faces that VBSP would turn onto a world axis;
- lets each brush reach up to 4 units back into the one before it, below its surface,
  wherever the ramp bends towards the player. The hidden end that could stop you is
  then behind you before you touch the new surface. Visible faces keep their exact
  corners, and the hidden ones are `tools/toolsnodraw`.

The first join onto **several** selected brushes stays flush: the builder doesn't
extend into those brushes. Later joins work as usual. Brushes that overlap by a few
units are therefore intended. Don't snap the vertices of a finished curve to the grid.

These choices come from a **simulation** of VBSP's planes and Source's box trace, not
from a game. Rides over seams that ended in a dead stop:

| Ramp | Old builder | This builder |
| --- | --- | --- |
| Wedge | 0.70% | 0.01% |
| Right triangle | 2.73% | 0.06% |
| Tent | 0.75% | 0.01% |

It is still a ramp of flat brushes, and the simulation is not the engine. Compile and
ride a ramp before you rely on it.

## Textures

New sides continue the material and lightmap scale of the side they grow from. If
several brushes contribute to one straight edge, the **first selected** of those
brushes supplies its material and texture alignment. The first selected end sets the
starting slope and the far end's material. Hidden faces get `tools/toolsnodraw`.

**Bend textures along with the ramp** keeps stripes parallel to the edges. Position the
texture on the first ramp, then select its end and build. Its offset, scale, rotation
and skew carry on without starting over. A flat face has only one projection, so the two
rails of a tight turn can stretch differently. If the first ramp shows its texture
edge-on, only the starting point carries over.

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

## Limits

- Up to 64 pieces and 1024 brushes at a time. To go on, build, then select the new end.
- Hidden, locked and displacement faces are refused, and so is an owner that
  SourceBroom can't add brushes to safely.
- Quarter pipes, hollow tubes, loops and displacements are not supported.

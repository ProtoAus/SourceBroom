#pragma once

#include "base/Result.h"
#include "mdl/Brush.h"
#include "mdl/SurfaceAttributes.h"
#include "mdl/UvAttributes.h"

#include "kd/reflection_decl.h"

#include "vm/bbox.h"
#include "vm/vec.h"

#include <cstddef>
#include <string>
#include <vector>

namespace tb::mdl
{
enum class MapFormat;

/**
 * One piece of a surf ramp. Pieces are chosen from a few shapes instead of measured, so
 * that every one of them ends on the grid if the ramp began there.
 */
struct SurfRampPiece
{
  static constexpr int maxTurn = 2;
  static constexpr int maxSlope = 4;
  static constexpr int maxBank = 3;

  // The length of a straight piece, or the radius of a turn: 256 to 4096, doubling.
  int size = 1024;
  // Steps of 45 degrees. Positive turns left.
  int turn = 0;
  // The slope and bank reached at the end of the piece, as levels. They are absolute:
  // zero is level, and as upright as the face the ramp began at. Positive climbs and
  // leans right.
  int slope = 0;
  int bank = 0;

  kdl_reflect_decl(SurfRampPiece, size, turn, slope, bank);
};

// Rise over run of a slope level: 1/8, 1/4, 1/2 and 1.
double surfRampSlope(int level);
int nearestSurfRampSlopeLevel(double slope);
// 15, 30 and 45 degrees.
double surfRampBank(int level);

struct SurfRampOptions
{
  static constexpr size_t maxEndFaces = 32;
  static constexpr size_t maxProfileVertices = 32;
  static constexpr size_t maxPieces = 64;
  static constexpr size_t maxBrushes = 1024;
  // Cap correspondence and overlap refusal use the same world-unit tolerance.
  static constexpr double geometryEpsilon = 0.0001;

  // Used when dressing the validated geometry for the native builder preview.
  bool keepProfileMaterials = true;
  bool pinstripe = false;
  // Gives the last piece brushes of its own, so that a preview can highlight it. This can
  // add a seam that the ramp does not need; leave it off for the brushes to be built.
  bool separateLastPiece = false;
  // Whether to call overlapSurfRampSeams for the brushes to be built.
  bool overlapSeams = true;

  kdl_reflect_decl(
    SurfRampOptions, keepProfileMaterials, pinstripe, separateLastPiece, overlapSeams);
};

/** One selected end face. Borrowed only while reading the profile or materials. */
struct SurfRampSource
{
  const Brush& brush;
  size_t faceIndex;
};

/** Where a ramp continues from: one convex cross-section. */
struct SurfRampSeed
{
  std::vector<vm::vec3d> profile;
  vm::vec3d normal;
  // Rise over run of the brush where it meets the end face.
  double slope = 0.0;
};

// Refuses faces that are no end of a ramp, such as its top.
Result<SurfRampSeed> surfRampSeed(const Brush& brush, size_t faceIndex);

// Remove shared edges, never fill gaps or notches. The first face sets the approach.
Result<SurfRampSeed> surfRampSeed(const std::vector<SurfRampSource>& ends);

struct SurfRampGeometry
{
  std::vector<Brush> brushes;
  // The cross-sections between the brushes, beginning with the profile of the seed.
  std::vector<std::vector<vm::vec3d>> stations;
  // The first brush of the last piece. Exact only with separateLastPiece.
  size_t lastPiece = 0;
  // Whether a turn was too tight for the profile and got a larger radius.
  bool widened = false;
};

/**
 * Continues an end face as a chain of convex brushes that share their full
 * cross-sections.
 *
 * The cross-sections stand upright on the sides of one fixed 64-sided polygon. Its
 * corners are fractions of 1024, so turns of 45 and 90 degrees end on the grid, and the
 * sides of neighbouring cells meet at even angles: Source snags players at creases of
 * almost, but not quite, zero degrees. Slopes shear the cross-section upwards instead of
 * tilting it. Changes of slope and bank are spread evenly over a piece, and straight runs
 * become one brush, across pieces too.
 *
 * An end face that does not stand at a multiple of 45 degrees keeps its direction. The
 * ramp is then as smooth, but cannot follow the grid.
 *
 * The sides of a climbing turn are folded along a diagonal. Within the turn, heights give
 * way by up to half a unit where a fold would be too flat to survive saving the brush
 * as planes.
 *
 * Folds, overlaps and brushes outside of the world bounds refuse the entire result. No
 * nodes, native IDs or document state are borrowed.
 */
Result<SurfRampGeometry> generateSurfRamp(
  const SurfRampSeed& seed,
  const std::vector<SurfRampPiece>& pieces,
  const SurfRampOptions& options,
  MapFormat mapFormat,
  const vm::bbox3d& worldBounds,
  const std::string& materialName,
  const UvAttributes& uvAttributes = {},
  const SurfaceAttributes& surfaceAttributes = {});

/**
 * Extends brushes back into the one before them, by a few units and below its surface,
 * wherever the ramp bends towards the player. Pass null for a composite end: no single
 * brush is known to contain an overlap across the full width of the first join.
 *
 * Source keeps players 1/32 of a unit away from what they slide on, but not always: a
 * move that ends closer than that is not corrected. The next brush then stops the player
 * at its end, which is only hidden, not absent. With an overlap that end is passed before
 * the surfaces meet. A compiler cuts the overlap away again for everything but collision.
 *
 * Call this last, on textured brushes: neighbours no longer share their cross-sections.
 */
void overlapSurfRampSeams(
  SurfRampGeometry& geometry, const Brush* seed, const vm::bbox3d& worldBounds);
} // namespace tb::mdl

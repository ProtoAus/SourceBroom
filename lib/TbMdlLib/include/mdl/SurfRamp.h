#pragma once

#include "base/Result.h"
#include "mdl/Brush.h"
#include "mdl/SurfaceAttributes.h"
#include "mdl/UvAttributes.h"

#include "vm/bbox.h"
#include "vm/vec.h"

#include <string>
#include <vector>

namespace tb::mdl
{
enum class MapFormat;

struct SurfRampSection
{
  double length = 512.0;
  double yaw = 0.0;
  double pitch = 0.0;
  double bank = 0.0;
};

struct SurfRampOptions
{
  static constexpr size_t maxProfileVertices = 32;
  static constexpr size_t maxSections = 64;
  static constexpr size_t hardMaxBrushes = 1024;
  // Cap correspondence and overlap refusal use the same world-unit tolerance.
  static constexpr double geometryEpsilon = 0.0001;

  // Off by default: independent rounding makes neighbouring cells meet at uneven
  // angles, which snags Source player collision at the seams of curved ramps.
  bool snapToIntegers = false;
  // Long enough that curves are normally sampled by maxAngle; extra cells only add
  // seams. Straight sections are always a single cell.
  double maxSegmentLength = 256.0;
  double maxAngle = 5.0;
  size_t maxBrushes = 512;
  // Used when dressing the validated geometry for the native builder preview.
  bool keepProfileMaterials = true;
  bool pinstripe = false;
};

struct SurfRampGeometry
{
  std::vector<Brush> brushes;
  std::vector<std::vector<vm::vec3d>> stations;
  std::vector<vm::vec3d> tangents;
  // Adjacent straight sections share the end of their coalesced run.
  std::vector<size_t> sectionEndStations;
};

/**
 * Detached, faceted convex brush approximation of an ordered convex planar end face.
 * Angles are relative degrees; length is centerline arc length. Positive yaw is about
 * world Z; positive pitch is about cross(travel, world Z), falling back to a profile
 * edge at a pole. Combined steering uses the sum of these rotation vectors, held
 * constant within each section (a circular arc or helix). Profiles are parallel
 * transported, with independent smoothstep bank about travel. Sections accumulate.
 * Station zero is copied exactly, including in integer mode; subsequent vertices
 * are rounded once. A run without yaw, pitch or bank is a single cell. A curved
 * section whose cells would contain a plane inside VBSP's axis-snap window is
 * resampled with up to 16 more cells. Unsafe folds, altered hull caps, overlap and
 * rounding damage refuse the entire result. No nodes, native IDs or document state
 * are borrowed.
 */
Result<SurfRampGeometry> generateSurfRamp(
  const std::vector<vm::vec3d>& profile,
  const vm::vec3d& outwardNormal,
  const std::vector<SurfRampSection>& sections,
  const SurfRampOptions& options,
  MapFormat mapFormat,
  const vm::bbox3d& worldBounds,
  const std::string& materialName,
  const UvAttributes& uvAttributes = {},
  const SurfaceAttributes& surfaceAttributes = {});
} // namespace tb::mdl

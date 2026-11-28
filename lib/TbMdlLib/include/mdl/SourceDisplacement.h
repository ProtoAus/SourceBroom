/*
SPDX-License-Identifier: GPL-3.0-or-later
*/
#pragma once

#include "mdl/VmfDocument.h"

#include "vm/bbox.h"
#include "vm/mat.h"
#include "vm/ray.h"
#include "vm/vec.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iosfwd>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace tb::mdl
{
/** Native displacement samples and their exact document-row provenance. */
class SourceDisplacement
{
private:
  friend class VmfScene;
  struct CreatedOrigin
  {
    VmfDocument document;
    std::shared_ptr<const SourceDisplacement> baseline;
  };
  std::shared_ptr<const CreatedOrigin> m_createdOrigin;
  static SourceDisplacement create(
    const std::vector<vm::vec3d>& corners,
    const vm::vec3d& faceNormal,
    const vm::bbox3d& worldBounds,
    size_t power);
  std::string createdText() const;
  std::vector<VmfValueEdit> localEditsFrom(
    const SourceDisplacement& before, std::vector<VmfStructuralEdit>& structure) const;

  struct NumberSpan
  {
    size_t begin;
    size_t end;
    bool operator==(const NumberSpan&) const = default;
  };
  struct Row
  {
    std::optional<VmfEntryId> entry;
    std::string text;
    std::vector<NumberSpan> spans;
    bool operator==(const Row&) const = default;
  };

  VmfEntryId m_entry = 0;
  size_t m_power = 2;
  size_t m_size = 5;
  vm::vec3d m_start;
  Row m_startRow;
  double m_elevation = 0;
  Row m_elevationRow;
  std::array<vm::vec3d, 4> m_corners;
  std::array<vm::vec3d, 4> m_originalCorners;
  vm::vec3d m_originalFaceNormal;
  vm::mat4x4d m_baseTransform = vm::mat4x4d::identity();
  // Keep accepted scale independent of approximate rotation-matrix arithmetic.
  double m_baseScale = 1;
  vm::vec3d m_faceNormal;
  vm::bbox3d m_worldBounds;
  std::vector<vm::vec3d> m_directions;
  std::vector<double> m_distances;
  std::vector<vm::vec3d> m_offsets;
  std::vector<vm::vec3d> m_offsetNormals;
  std::vector<double> m_alphas;
  std::vector<Row> m_directionRows;
  std::vector<Row> m_distanceRows;
  std::vector<Row> m_alphaRows;
  std::vector<Row> m_offsetRows;
  std::vector<Row> m_offsetNormalRows;
  bool m_normalsBound = false;
  bool m_rotationSupported = true;
  bool m_alphaTableMissing = false;
  bool m_alphaRowsInitialized = false;
  bool m_alphaAuthoringSupported = true;
  bool m_offsetTableMissing = false;
  bool m_offsetRowsInitialized = false;
  bool m_offsetAuthoringSupported = true;
  std::vector<vm::vec3d> m_positions;
  std::vector<vm::vec3d> m_basePositions;
  std::vector<vm::vec3d> m_normals;
  std::vector<uint32_t> m_indices;
  vm::bbox3d m_bounds;

  bool hasUnboundAlphaRows() const;
  bool hasUnboundOffsetRows() const;
  void rebuild();
  // The distance paint shared by paintedDistances and leveledDistances: next gives a
  // sample's new distance from its current one and its falloff weight (0..1].
  std::optional<SourceDisplacement> paintedDistancesBy(
    const vm::vec3d& center,
    double radius,
    const std::vector<std::pair<size_t, vm::vec3d>>& restDirections,
    const std::function<double(double distance, double weight)>& next) const;
  SourceDisplacement similarityTransformed(
    const vm::mat4x4d& transform, double scale) const;
  void validateTransformedSamples(
    const SourceDisplacement& before, const vm::mat4x4d& transform) const;

public:
  static constexpr size_t MaxPower = 6;
  static constexpr size_t MaxMapVertices = 1048576;
  static constexpr double TranslationEpsilon = 0.000001;
  static constexpr double TransformEpsilon = TranslationEpsilon;
  static constexpr size_t MaxSewMeshes = 64;

  /** Corners are the underlying BrushFace's counter-clockwise vertex positions. */
  static std::optional<SourceDisplacement> read(
    const VmfDocument& document,
    VmfEntryId side,
    const std::vector<vm::vec3d>& corners,
    const vm::vec3d& faceNormal,
    const vm::bbox3d& worldBounds,
    size_t maxVertices = MaxMapVertices);

  size_t power() const { return m_power; }
  size_t size() const { return m_size; }
  const std::vector<vm::vec3d>& positions() const { return m_positions; }
  const std::vector<vm::vec3d>& basePositions() const { return m_basePositions; }
  const std::vector<vm::vec3d>& normals() const { return m_normals; }
  const std::vector<uint32_t>& indices() const { return m_indices; }
  const std::vector<double>& alphas() const { return m_alphas; }
  const std::vector<vm::vec3d>& offsets() const { return m_offsets; }
  const vm::bbox3d& bounds() const { return m_bounds; }
  double distance(size_t row, size_t column) const;
  double alpha(size_t row, size_t column) const;
  vm::vec3d offset(size_t row, size_t column) const;
  bool canEditOffsets() const;
  bool canPaintOffsets() const;
  // Original native rows only; WORLD-AXIS vector per dab, not a direction/normal.
  // Staged spherical linear falloff over pre-dab positions, one rebuild.
  bool paintOffsets(const vm::vec3d& center, double radius, const vm::vec3d& vector);
  // The brushes as functions: the edited mesh, or nothing when the dab changes
  // nothing. A stroke over many selected faces copies only the meshes it changes.
  std::optional<SourceDisplacement> paintedOffsets(
    const vm::vec3d& center, double radius, const vm::vec3d& vector) const;
  bool canInitializeOffsets() const;
  void initializeOffsets();
  void setOffset(size_t row, size_t column, const vm::vec3d& offset);
  bool canSewWith(const SourceDisplacement& other) const;
  /** Same-power, unique full base edge only. Stages both meshes; false is a no-op. */
  bool sewWith(SourceDisplacement& other);
  /** Connected full-edge batch; finer boundary samples follow the solved coarse edge. */
  static bool canSewTogether(const std::vector<const SourceDisplacement*>& meshes);
  static bool sewTogether(const std::vector<SourceDisplacement*>& meshes);
  // Every sample has a bound, usable native normal and a bound distance.
  bool canEditDistances() const;
  // What setDistance and the distance brushes accept. Like canEditDistances(), except
  // that a sample whose native normal is exactly 0 0 0 at distance 0 is admitted too:
  // Hammer writes that for every vertex it never moved, so most shipped terrain has
  // some. The first edit that moves such a sample gives it the face normal, as
  // Hammer's own paint tool does. A zero normal with a nonzero distance stays refused.
  bool canSculptDistances() const;
  bool canEditAlphas() const;
  bool canPaintAlphas() const;
  bool canInitializeAlphas() const;
  void initializeAlphas();
  void setDistance(size_t row, size_t column, double distance);
  // One world-space spherical dab, linear falloff, along each native normal (the face
  // normal for a sample that had none; see canSculptDistances).
  // Stages all distance samples and rebuilds once; strong exception guarantee.
  // No row initialization, repair, base/power/alpha/offset or topology changes.
  // restDirections: unit directions for samples (by index) that have no distance yet
  // and so may take one; used to keep an edge that faces share closed.
  using SampleDirections = std::vector<std::pair<size_t, vm::vec3d>>;
  bool paintDistances(
    const vm::vec3d& center,
    double radius,
    double amount,
    const SampleDirections& restDirections = {});
  std::optional<SourceDisplacement> paintedDistances(
    const vm::vec3d& center,
    double radius,
    double amount,
    const SampleDirections& restDirections = {}) const;
  // Moves samples toward the given distance along their normals (the face normal for
  // one that had none): at most strength units per dab at the centre, linear falloff,
  // never past the level. Same preconditions and guarantees as paintDistances.
  bool levelDistances(
    const vm::vec3d& center,
    double radius,
    double level,
    double strength,
    const SampleDirections& restDirections = {});
  std::optional<SourceDisplacement> leveledDistances(
    const vm::vec3d& center,
    double radius,
    double level,
    double strength,
    const SampleDirections& restDirections = {}) const;
  // The stored distance of the sample nearest to a point.
  double distanceNearest(const vm::vec3d& point) const;
  // Interior-only Jacobi smoothing of pre-dab world positions along native directions.
  // Boundary samples stay fixed; strength 0..1; no sewing or row creation.
  bool smoothDistances(const vm::vec3d& center, double radius, double strength);
  std::optional<SourceDisplacement> smoothedDistances(
    const vm::vec3d& center, double radius, double strength) const;
  // Existing native alpha rows only; staged, clamped 0..255, one rebuild per dab.
  bool paintAlphas(const vm::vec3d& center, double radius, double amount);
  std::optional<SourceDisplacement> paintedAlphas(
    const vm::vec3d& center, double radius, double amount) const;
  // Whether a brush sphere contains any point of the displaced samples' bounds.
  bool brushReaches(const vm::vec3d& center, double radius) const;
  // The base face's unit normal in the current frame.
  const vm::vec3d& faceNormal() const { return m_faceNormal; }
  void setAlpha(size_t row, size_t column, double alpha);
  SourceDisplacement translated(const vm::vec3d& delta) const;
  /** Explicit rotation path only; not permission for generic affine commands. */
  SourceDisplacement rigidlyTransformed(const vm::mat4x4d& transform) const;
  /** Explicit positive uniform scale path; the linear matrix must be exactly s*I. */
  SourceDisplacement uniformlyScaled(const vm::mat4x4d& transform) const;
  std::optional<vm::mat4x4d> baseTransformFrom(const SourceDisplacement& before) const;
  /** Only a uniform base translation, within plane-intersection roundoff. */
  std::optional<vm::vec3d> baseTranslationFrom(const SourceDisplacement& before) const;
  std::optional<double> intersect(const vm::ray3d& ray) const;

  /** Changed samples replace only their numeric tokens, not untouched row spelling. */
  std::vector<VmfValueEdit> editsFrom(const SourceDisplacement& before) const;
  std::vector<VmfValueEdit> editsFrom(
    const SourceDisplacement& before, std::vector<VmfStructuralEdit>& structure) const;
  bool operator==(const SourceDisplacement&) const = default;
  friend std::ostream& operator<<(std::ostream&, const SourceDisplacement&);
};
} // namespace tb::mdl

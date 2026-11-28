/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "base/Result.h"
#include "mdl/NativeVisgroups.h"
#include "mdl/SourceDisplacement.h"

#include "vm/bbox.h"
#include "vm/mat.h"
#include "vm/ray.h"
#include "vm/vec.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <stop_token>
#include <string>
#include <vector>
namespace tb::fs
{
class FileSystem;
}
namespace tb::mdl
{
class Map;
class EntityNode;
class EntityModelManager;
// Metadata-only listing of the effective mounted models/ tree, including archives.
Result<std::vector<std::filesystem::path>> sourceModelPaths(const Map& map);
// Filesystem-only query for joined catalogue workers. Caller checks Source format
// on the GUI thread and joins before the filesystem/logger lifetime changes.
Result<std::vector<std::filesystem::path>> sourceModelPaths(
  const fs::FileSystem& fileSystem, std::stop_token stopToken);
bool isSourceModelPath(const std::filesystem::path& path);
std::vector<std::string> sourcePropClasses(const Map& map);
const EntityNode* selectedSourceProp(const Map& map);
// Normal native commands, no direct VMF patching. Replacement changes only model.
bool replaceSelectedSourcePropModel(Map& map, const std::filesystem::path& model);
struct SourcePropAppearance
{
  uint32_t skin = 0;
  uint32_t body = 0;
};
struct SourcePropBodyPart
{
  uint32_t base;
  size_t choices;
  std::string name;
  std::vector<std::string> choiceNames;
};
struct SourcePropAppearanceOptions
{
  size_t skins;
  std::vector<SourcePropBodyPart> bodyParts;
};
// Metadata from the asynchronously validated classic Source model data, not a
// signature-only guess. Pending/failed/unsupported data refuses appearance edits.
Result<SourcePropAppearanceOptions> sourcePropAppearanceOptions(
  const Map& map, const std::filesystem::path& model);
// Preview-only metadata seam; does not validate or authorize a map edit.
Result<SourcePropAppearanceOptions> sourcePropAppearanceOptions(
  const EntityModelManager& manager, const std::filesystem::path& model);
// Expected model protects a staged appearance from targeting a different asset.
// One ordinary native command; no-op preserves raw/default tokens and history.
bool setSelectedSourcePropAppearance(
  Map& map, const std::filesystem::path& expectedModel, SourcePropAppearance appearance);
// Shared preview/bounds transform. Finite [-360, 360] degrees only; throws for
// invalid input. Canonical cardinal rotations use exact signed permutations.
vm::mat4x4d sourcePropPlacementRotation(double yaw);
// Default uses the explicit FGD class bounds. Opt-in uses the ready selected-body
// preview surface union, never engine collision or physics.
// Planar meshes are admitted; empty, point/line and out-of-envelope bounds refuse.
Result<vm::bbox3d> sourcePropPlacementBounds(
  const Map& map,
  const std::string& classname,
  const std::filesystem::path& model,
  bool useModelBounds = false,
  uint32_t body = 0,
  double yaw = 0.0);
// Ground additionally requires positive original local XY extent before yaw can
// expand an enclosing AABB. Does not tighten the default legacy FGD admission.
Result<vm::bbox3d> sourcePropGroundPlacementBounds(
  const Map& map,
  const std::string& classname,
  const std::filesystem::path& model,
  bool useModelBounds = false,
  uint32_t body = 0,
  double yaw = 0.0);
// Strict XY bounding-box support, not collision/clearance or terrain support.
// Plane height/edge containment tolerance: 1e-7 world units. Unit-normal
// component tolerance: 1e-7. World containment is strict; no grid snapping.
std::optional<vm::vec3d> sourcePropGroundPosition(
  const vm::bbox3d& bounds,
  const vm::bbox3d& worldBounds,
  const vm::ray3d& ray,
  const vm::vec3d& normal,
  const std::vector<vm::vec3d>& polygon,
  double distance);
// Bounded powers 2..4, complete upward axis-aligned XY lattice (either axis
// direction/start corner). Uses native positions, including elevation/offset Z.
// Clips every production triangle to the entire already-yaw-rotated XY AABB.
// Native support admission additionally requires complete zero triangle tags,
// absent or all--1 allowed-vertex masks, and no unknown surface flags.
std::optional<vm::vec3d> sourcePropHeightfieldGroundPosition(
  const vm::bbox3d& bounds,
  const vm::bbox3d& worldBounds,
  const vm::ray3d& ray,
  const SourceDisplacement& mesh,
  double distance);
enum class SourcePropGroundSurface
{
  Flat,
  Heightfield
};
struct SourcePropGroundSupport
{
  NativeVisgroupMemberId member;
  size_t nativeSideBinding;
  vm::vec3d rayOrigin;
  vm::vec3d rayDirection;
  vm::vec3d normal;
  std::vector<vm::vec3d> polygon;
  double distance;
  vm::vec3d position;
  SourcePropGroundSurface surface = SourcePropGroundSurface::Flat;
  // Full value equality includes native rows, tables and private created origin.
  std::optional<SourceDisplacement> displacement = std::nullopt;
  bool operator==(const SourcePropGroundSupport&) const = default;
};
// Fresh native pick and immutable copied proof: never retain a face handle.
std::optional<SourcePropGroundSupport> sourcePropGroundSupport(
  Map& map, const vm::ray3d& ray, const vm::bbox3d& bounds);
enum class SourcePropPlacementOrigin
{
  LegacyTranslated,
  ExactAbsolute
};
// Explicit yaw is finite in [-360, 360], normalized to [-180, 180).
// Positive degrees turn around Source world +Z; absent yaw retains FGD defaults.
// Ground uses ExactAbsolute: write the absolute round-trip origin as an ordinary
// native property inside this transaction, without FGD-origin addition/correction.
EntityNode* placeSourceProp(
  Map& map,
  const std::string& classname,
  const std::filesystem::path& model,
  const vm::vec3d& position,
  std::optional<SourcePropAppearance> appearance = std::nullopt,
  std::optional<double> yaw = std::nullopt,
  SourcePropPlacementOrigin originMode = SourcePropPlacementOrigin::LegacyTranslated);
} // namespace tb::mdl

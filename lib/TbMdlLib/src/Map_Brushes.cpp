/*
 Copyright (C) 2025 Kristian Duske

 This file is part of TrenchBroom.

 TrenchBroom is free software: you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation, either version 3 of the License, or
 (at your option) any later version.

 TrenchBroom is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.

 You should have received a copy of the GNU General Public License
 along with TrenchBroom. If not, see <http://www.gnu.org/licenses/>.
 */

#include "mdl/Map_Brushes.h"

#include "base/Logger.h"
#include "mdl/ApplyAndSwap.h"
#include "mdl/BrushBuilder.h"
#include "mdl/BrushFace.h"
#include "mdl/BrushNode.h"
#include "mdl/CommandProcessor.h"
#include "mdl/EditorContext.h"
#include "mdl/GameConfig.h"
#include "mdl/GameInfo.h"
#include "mdl/Map.h"
#include "mdl/Map_Nodes.h"
#include "mdl/Map_Selection.h"
#include "mdl/SourceDisplacement.h"
#include "mdl/SwapNodeContentsCommand.h"
#include "mdl/Transaction.h"
#include "mdl/UpdateBrushFaceAttributes.h"
#include "mdl/UvAlignment.h"
#include "mdl/UvUtils.h"
#include "mdl/VmfScene.h"
#include "mdl/WorldNode.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace tb::mdl
{
namespace
{

auto invertHorizontalAxis(
  const mdl::UvAxis horizontalUvAxis,
  const vm::vec3f& uAxis,
  const vm::vec3f& vAxis,
  const vm::vec3f& rightAxis)
{
  switch (horizontalUvAxis)
  {
  case mdl::UvAxis::u:
    return vm::dot(uAxis, rightAxis) >= 0.0f;
  case mdl::UvAxis::v:
    return vm::dot(vAxis, rightAxis) >= 0.0f;
    switchDefault();
  }
}

auto invertVerticalAxis(
  const mdl::UvAxis horizontalUvAxis,
  const vm::vec3f& uAxis,
  const vm::vec3f& vAxis,
  const vm::vec3f& upAxis)
{
  switch (horizontalUvAxis)
  {
  case mdl::UvAxis::u:
    return vm::dot(vAxis, upAxis) >= 0.0f;
  case mdl::UvAxis::v:
    return vm::dot(uAxis, upAxis) >= 0.0f;
    switchDefault();
  }
}

auto getDirectionAxes(
  const vm::vec3f& uAxis,
  const vm::vec3f& vAxis,
  const vm::vec3f& upAxis,
  const vm::vec3f& rightAxis)
{
  // Which UV axis corresponds is horizontal?
  const auto [horizontalUvAxis, verticalUvAxis] =
    vm::abs(vm::dot(uAxis, rightAxis)) >= vm::abs(vm::dot(vAxis, rightAxis))
      ? std::tuple{mdl::UvAxis::u, mdl::UvAxis::v}
      : std::tuple{mdl::UvAxis::v, mdl::UvAxis::u};

  const auto invertH = invertHorizontalAxis(horizontalUvAxis, uAxis, vAxis, rightAxis);
  const auto invertV = invertVerticalAxis(horizontalUvAxis, uAxis, vAxis, upAxis);

  return std::tuple{horizontalUvAxis, verticalUvAxis, invertH, invertV};
}

std::tuple<mdl::UvAxis, mdl::UvSign> convertJustifyDirection(
  const BrushFace& brushFace, const UvJustifyDirection uvJustifyDirection)
{
  const auto [cameraUp, cameraRight] = computeCameraAxesForFaceNormal(brushFace.normal());

  const auto uAxis = vm::vec3f{brushFace.uAxis()};
  const auto vAxis = vm::vec3f{brushFace.vAxis()};

  const auto [horizontalUvAxis, verticalUvAxis, invertH, invertV] =
    getDirectionAxes(uAxis, vAxis, vm::vec3f{cameraUp}, vm::vec3f{cameraRight});

  switch (uvJustifyDirection)
  {
  case UvJustifyDirection::Left:
    return std::tuple{horizontalUvAxis, invertH ? mdl::UvSign::minus : mdl::UvSign::plus};
  case UvJustifyDirection::Right:
    return std::tuple{horizontalUvAxis, invertH ? mdl::UvSign::plus : mdl::UvSign::minus};
  case UvJustifyDirection::Up:
    return std::tuple{verticalUvAxis, invertV ? mdl::UvSign::minus : mdl::UvSign::plus};
  case UvJustifyDirection::Down:
    return std::tuple{verticalUvAxis, invertV ? mdl::UvSign::plus : mdl::UvSign::minus};
    switchDefault();
  }
}

std::tuple<mdl::UvAxis, mdl::UvSign> convertFitDirection(
  const BrushFace& brushFace, const UvFitDirection fitDirection)
{
  const auto [cameraUp, cameraRight] = computeCameraAxesForFaceNormal(brushFace.normal());

  const auto uAxis = vm::vec3f{brushFace.uAxis()};
  const auto vAxis = vm::vec3f{brushFace.vAxis()};

  const auto [horizontalUvAxis, verticalUvAxis, invertH, invertV] =
    getDirectionAxes(uAxis, vAxis, vm::vec3f{cameraUp}, vm::vec3f{cameraRight});

  switch (fitDirection)
  {
  case UvFitDirection::Horizontal:
    return std::tuple{horizontalUvAxis, invertH ? mdl::UvSign::minus : mdl::UvSign::plus};
  case UvFitDirection::Vertical:
    return std::tuple{verticalUvAxis, invertV ? mdl::UvSign::minus : mdl::UvSign::plus};
    switchDefault();
  }
}

template <typename F>
void compensateOffset(
  BrushFace& brushFace, const std::optional<vm::vec3d>& vertex, const F& f)
{
  if (vertex)
  {
    const auto previousUvCoords = vm::vec2f{
      brushFace.toUvCoordSystemMatrix(
        brushFace.uvAttributes().offset, brushFace.uvAttributes().scale)
      * *vertex};

    f();

    const auto newUvCoords = vm::vec2f{
      brushFace.toUvCoordSystemMatrix(
        brushFace.uvAttributes().offset, brushFace.uvAttributes().scale)
      * *vertex};
    const auto delta = previousUvCoords - newUvCoords;

    // cannot fail: only compensates the offset of an already-valid face
    evaluate(
      UpdateBrushFaceAttributes{
        .xOffset = mdl::AddValue{delta.x()},
        .yOffset = mdl::AddValue{delta.y()},
      },
      brushFace)
      | kdl::ignore();
  }
  else
  {
    f();
  }
}

} // namespace

bool createBrush(Map& map, const std::vector<vm::vec3d>& points)
{
  const auto builder = BrushBuilder{
    map.worldNode().mapFormat(),
    map.worldBounds(),
    map.gameInfo().gameConfig.faceAttribsConfig.defaultUvAttributes,
    map.gameInfo().gameConfig.faceAttribsConfig.defaultSurfaceAttributes};

  return builder.createBrush(points, map.currentMaterialName())
         | kdl::and_then([&](auto b) -> Result<void> {
             if (map.vmfScene())
               for (auto& face : b.faces())
                 face.setSourceLightmapScale(16);
             const auto drawnGeometry =
               map.vmfScene() ? std::optional<Brush>{b} : std::nullopt;
             auto* brushNode = new BrushNode{std::move(b)};

             auto transaction = Transaction{map, "Create Brush"};
             deselectAll(map);
             if (addNodes(map, {{&parentForNodes(map), {brushNode}}}).empty())
             {
               transaction.cancel();
               return Error{"Could not add brush to document"};
             }
             if (drawnGeometry)
               map.vmfScene()->registerDrawnBrush(*brushNode, *drawnGeometry);
             selectNodes(map, {brushNode});
             if (!transaction.commit())
             {
               return Error{"Could not add brush to document"};
             }

             return kdl::void_success;
           })
         | kdl::if_error(
           [&](auto e) { map.logger().error() << "Could not create brush: " << e.msg; })
         | kdl::is_success();
}

bool setBrushFaceAttributes(Map& map, const UpdateBrushFaceAttributes& update)
{
  return applyAndSwap(
    map, "Change Face Attributes", map.selection().allBrushFaces(), [&](auto& brushFace) {
      return evaluate(update, brushFace) | kdl::if_error([&](auto e) {
               map.logger().error() << "Could not set face attributes: " << e.msg;
             })
             | kdl::is_success();
    });
}

bool canSetSourceLightmapScale(
  const Map& map, const std::vector<BrushFaceHandle>& faces, const int scale)
{
  if (
    !map.vmfScene() || map.isReadOnlyVmfPreview()
    || !map.isCurrentDocumentStateObservable() || faces.empty() || scale < 1
    || scale > 1024)
    return false;
  try
  {
    auto copies = std::map<BrushNode*, Brush>{};
    for (const auto& face : faces)
    {
      const auto* root = static_cast<const Node*>(&face.node());
      while (root->parent())
        root = root->parent();
      if (
        root != &map.worldNode() || face.faceIndex() >= face.node().brush().faceCount()
        || !map.editorContext().visible(face.node(), face.face())
        || !map.editorContext().editable(face.node(), face.face()))
        return false;
      auto [it, inserted] = copies.try_emplace(&face.node(), face.node().brush());
      it->second.face(face.faceIndex()).setSourceLightmapScale(scale);
    }
    for (const auto& [node, brush] : copies)
      map.vmfScene()->validateContents(*node, NodeContents{brush}, map.worldBounds());
    return true;
  }
  catch (const std::exception&)
  {
    return false;
  }
}

bool setSourceLightmapScale(
  Map& map, const std::vector<BrushFaceHandle>& faces, const int scale)
{
  if (!canSetSourceLightmapScale(map, faces, scale))
    return false;
  auto changed = std::vector<BrushFaceHandle>{};
  for (const auto& face : faces)
    if (
      face.face().sourceLightmapScale() != scale
      && std::ranges::find(changed, face) == changed.end())
      changed.push_back(face);
  if (changed.empty())
    return true;
  return applyAndSwap(map, "Set Lightmap Scale", changed, [&](auto& face) {
    face.setSourceLightmapScale(scale);
    return true;
  });
}

bool canCreateSourceDisplacement(const Map& map, const size_t power)
{
  if (
    !map.vmfScene() || map.isReadOnlyVmfPreview()
    || !map.isCurrentDocumentStateObservable()
    || map.commandProcessor().isTransactionActive() || !map.selection().nodes.empty()
    || map.selection().brushFaces.size() != 1)
    return false;
  const auto& face = map.selection().brushFaces.front();
  if (
    !map.editorContext().visible(face.node(), face.face())
    || !map.editorContext().editable(face.node(), face.face()))
    return false;
  try
  {
    const auto side =
      map.vmfScene()->displacementCreationTargetBinding(face.node(), face.faceIndex());
    if (!side)
      return false;
    map.vmfScene()->validateDisplacementCreation(
      face.node(), *side, power, map.worldBounds());
    return true;
  }
  catch (const std::exception&)
  {
    return false;
  }
}

bool createSourceDisplacement(Map& map, const size_t power)
{
  if (!canCreateSourceDisplacement(map, power))
    return false;
  const auto face = map.selection().brushFaces.front();
  auto nodes = std::vector<std::pair<Node*, NodeContents>>{};
  nodes.emplace_back(&face.node(), NodeContents{face.node().brush()});
  return map.executeAndStore(
    std::make_unique<SwapNodeContentsCommand>(
      "Create Displacement",
      std::move(nodes),
      false,
      false,
      false,
      std::pair{face.face().lineNumber(), power}));
}

bool setSourceDisplacementDistance(
  Map& map, const size_t row, const size_t column, const double distance)
{
  const auto faces = map.selection().allBrushFaces();
  if (!map.vmfScene() || faces.size() != 1 || !faces[0].face().sourceDisplacement())
  {
    return false;
  }
  const auto& displacement = *faces[0].face().sourceDisplacement();
  if (row >= displacement.size() || column >= displacement.size())
  {
    return false;
  }
  if (displacement.distance(row, column) == distance)
  {
    return true;
  }
  return applyAndSwap(map, "Change Displacement Distance", faces, [&](auto& face) {
    try
    {
      auto displacement = *face.sourceDisplacement();
      displacement.setDistance(row, column, distance);
      face.setSourceDisplacement(std::move(displacement));
      return true;
    }
    catch (const std::exception& error)
    {
      map.logger().error() << "Could not change displacement: " << error.what();
      return false;
    }
  });
}

namespace
{
// Viewport brushes edit every selected face, as in Hammer; all of them must be visible,
// editable native displacements. The bound keeps one dab's work interactive.
constexpr auto MaxPaintedDisplacements = size_t{256};

std::optional<std::vector<BrushFaceHandle>> paintableDisplacements(
  const Map& map, const bool requireRegisteredMembers)
{
  auto faces = map.selection().allBrushFaces();
  if (
    !map.vmfScene() || map.isReadOnlyVmfPreview() || faces.empty()
    || faces.size() > MaxPaintedDisplacements)
  {
    return std::nullopt;
  }
  for (const auto& face : faces)
  {
    if (
      !face.face().sourceDisplacement()
      || !map.editorContext().visible(face.node(), face.face())
      || !map.editorContext().editable(face.node(), face.face())
      || (requireRegisteredMembers
          && !map.vmfScene()->registeredVisgroupMember(face.node())))
    {
      return std::nullopt;
    }
  }
  return faces;
}

// Applies one dab to each face's mesh; only meshes it changed are swapped, together in
// one command (one undo step per stroke once the transaction commits). The edit gets
// the face's index and its mesh and returns the edited mesh, if the dab changed it.
// Every mesh is still checked by its brush, but only a changed one is copied: with
// many faces selected, copying them all for each dab dominated a stroke.
template <typename Edit>
bool paintDisplacements(
  Map& map,
  const std::string& commandName,
  const std::vector<BrushFaceHandle>& faces,
  const Edit& edit)
{
  auto changedFaces = std::vector<BrushFaceHandle>{};
  auto edited = std::vector<SourceDisplacement>{};
  for (size_t i = 0; i < faces.size(); ++i)
  {
    if (auto displacement = edit(i, faces[i], *faces[i].face().sourceDisplacement()))
    {
      changedFaces.push_back(faces[i]);
      edited.push_back(std::move(*displacement));
    }
  }
  if (changedFaces.empty())
  {
    return true;
  }
  // applyAndSwap visits the faces once each, in order.
  auto next = size_t{0};
  return applyAndSwap(map, commandName, changedFaces, [&](auto& face) {
    face.setSourceDisplacement(std::move(edited[next++]));
    return true;
  });
}
// Raise/Lower moves each sample along its own stored normal, so two selected faces
// that meet at an angle would pull the samples of their common edge apart. While such
// samples have no distance yet, their normals carry nothing and they can all take one
// direction: the mean of the normals of the faces that share them. Samples that were
// already moved keep their normals; faces sewn in Hammer share those anyway.
// Result: for each face, the directions for its samples (see paintedDistances).
std::vector<SourceDisplacement::SampleDirections> sharedRestDirections(
  const std::vector<BrushFaceHandle>& faces, const vm::vec3d& center, const double radius)
{
  struct Sample
  {
    size_t face;
    size_t index;
    bool atRest;
  };
  // Samples of different faces coincide only on mesh borders. Positions that are equal
  // up to rounding (two faces interpolate a common edge from opposite ends) share a key.
  using Key = std::array<long long, 3>;
  const auto key = [](const vm::vec3d& position) {
    return Key{
      std::llround(position.x() * 1024.0),
      std::llround(position.y() * 1024.0),
      std::llround(position.z() * 1024.0)};
  };
  auto samples = std::map<Key, std::vector<Sample>>{};
  for (size_t f = 0; f < faces.size(); ++f)
  {
    const auto& mesh = *faces[f].face().sourceDisplacement();
    if (!mesh.brushReaches(center, radius))
    {
      continue;
    }
    const auto size = mesh.size();
    for (size_t row = 0; row < size; ++row)
    {
      // Border columns only, except on the first and last row.
      const auto step =
        row == 0 || row + 1 == size ? size_t{1} : std::max(size_t{1}, size - 1);
      for (size_t column = 0; column < size; column += step)
      {
        const auto index = row * size + column;
        samples[key(mesh.positions()[index])].push_back(
          {f, index, mesh.distance(row, column) == 0});
      }
    }
  }
  auto result = std::vector<SourceDisplacement::SampleDirections>(faces.size());
  for (const auto& [position, shared] : samples)
  {
    if (shared.size() < 2 || !std::ranges::all_of(shared, [](const auto& sample) {
          return sample.atRest;
        }))
    {
      continue;
    }
    auto sum = vm::vec3d{};
    auto counted = std::vector<size_t>{};
    for (const auto& sample : shared)
    {
      if (std::ranges::find(counted, sample.face) == counted.end())
      {
        counted.push_back(sample.face);
        sum = sum + faces[sample.face].face().sourceDisplacement()->faceNormal();
      }
    }
    const auto length = vm::length(sum);
    if (counted.size() < 2 || !std::isfinite(length) || length < 1e-6)
    {
      continue; // One face, or faces back to back: no common direction.
    }
    const auto direction = sum / length;
    for (const auto& sample : shared)
    {
      result[sample.face].emplace_back(sample.index, direction);
    }
  }
  return result;
}
} // namespace

bool paintSourceDisplacementDistances(
  Map& map, const vm::vec3d& center, const double radius, const double amount)
{
  const auto faces = paintableDisplacements(map, false);
  if (!faces)
  {
    return false;
  }
  try
  {
    // An invalid centre or radius is refused by the brush below, mesh by mesh.
    const auto restDirections =
      vm::is_finite(center) && std::isfinite(radius) && radius > 0 && radius <= 1048576
        ? sharedRestDirections(*faces, center, radius)
        : std::vector<SourceDisplacement::SampleDirections>(faces->size());
    return paintDisplacements(
      map,
      "Paint Displacement Distances",
      *faces,
      [&](const size_t index, const auto&, const SourceDisplacement& displacement) {
        return displacement.paintedDistances(
          center, radius, amount, restDirections[index]);
      });
  }
  catch (const std::exception& error)
  {
    map.logger().error() << "Could not paint displacement distances: " << error.what();
    return false;
  }
}
bool levelSourceDisplacementDistances(
  Map& map,
  const vm::vec3d& center,
  const double radius,
  const double level,
  const double strength)
{
  const auto faces = paintableDisplacements(map, false);
  if (!faces)
  {
    return false;
  }
  try
  {
    const auto restDirections =
      vm::is_finite(center) && std::isfinite(radius) && radius > 0 && radius <= 1048576
        ? sharedRestDirections(*faces, center, radius)
        : std::vector<SourceDisplacement::SampleDirections>(faces->size());
    return paintDisplacements(
      map,
      "Level Displacement Distances",
      *faces,
      [&](const size_t index, const auto&, const SourceDisplacement& displacement) {
        return displacement.leveledDistances(
          center, radius, level, strength, restDirections[index]);
      });
  }
  catch (const std::exception& error)
  {
    map.logger().error() << "Could not level displacement distances: " << error.what();
    return false;
  }
}
bool smoothSourceDisplacementDistances(
  Map& map, const vm::vec3d& center, const double radius, const double strength)
{
  const auto faces = paintableDisplacements(map, true);
  if (!faces)
  {
    return false;
  }
  try
  {
    return paintDisplacements(
      map,
      "Smooth Displacement Distances",
      *faces,
      [&](const size_t, const auto& face, const SourceDisplacement& displacement) {
        map.vmfScene()->validateContents(
          face.node(), NodeContents{face.node().brush()}, map.worldBounds());
        return displacement.smoothedDistances(center, radius, strength);
      });
  }
  catch (const std::exception& error)
  {
    map.logger().error() << "Could not smooth displacement distances: " << error.what();
    return false;
  }
}
bool paintSourceDisplacementAlphas(
  Map& map, const vm::vec3d& center, const double radius, const double amount)
{
  const auto faces = paintableDisplacements(map, false);
  if (!faces)
  {
    return false;
  }
  try
  {
    return paintDisplacements(
      map,
      "Paint Displacement Alphas",
      *faces,
      [&](const size_t, const auto&, const SourceDisplacement& displacement) {
        return displacement.paintedAlphas(center, radius, amount);
      });
  }
  catch (const std::exception& error)
  {
    map.logger().error() << "Could not paint displacement alphas: " << error.what();
    return false;
  }
}
bool paintSourceDisplacementOffsets(
  Map& map, const vm::vec3d& center, const double radius, const vm::vec3d& vector)
{
  const auto faces = paintableDisplacements(map, false);
  if (!faces)
  {
    return false;
  }
  try
  {
    return paintDisplacements(
      map,
      "Paint Displacement Offsets",
      *faces,
      [&](const size_t, const auto&, const SourceDisplacement& displacement) {
        return displacement.paintedOffsets(center, radius, vector);
      });
  }
  catch (const std::exception& error)
  {
    map.logger().error() << "Could not paint displacement offsets: " << error.what();
    return false;
  }
}
bool setSourceDisplacementOffset(
  Map& map, const size_t row, const size_t column, const vm::vec3d& offset)
{
  const auto faces = map.selection().allBrushFaces();
  if (
    !map.vmfScene() || map.isReadOnlyVmfPreview() || faces.size() != 1
    || !faces[0].face().sourceDisplacement())
  {
    return false;
  }
  const auto& displacement = *faces[0].face().sourceDisplacement();
  if (
    !displacement.canEditOffsets() || row >= displacement.size()
    || column >= displacement.size())
  {
    return false;
  }
  if (displacement.offset(row, column) == offset)
  {
    return true;
  }
  return applyAndSwap(map, "Change Displacement Offset", faces, [&](auto& face) {
    try
    {
      auto edited = *face.sourceDisplacement();
      edited.setOffset(row, column, offset);
      face.setSourceDisplacement(std::move(edited));
      return true;
    }
    catch (const std::exception& error)
    {
      map.logger().error() << "Could not change displacement offset: " << error.what();
      return false;
    }
  });
}

bool initializeSourceDisplacementOffsets(Map& map)
{
  const auto faces = map.selection().allBrushFaces();
  if (
    !map.vmfScene() || map.isReadOnlyVmfPreview() || faces.size() != 1
    || !faces[0].face().sourceDisplacement()
    || !faces[0].face().sourceDisplacement()->canInitializeOffsets())
  {
    return false;
  }
  return applyAndSwap(
    map,
    "Initialize Displacement Offsets",
    faces,
    [&](auto& face) {
      try
      {
        auto edited = *face.sourceDisplacement();
        edited.initializeOffsets();
        face.setSourceDisplacement(std::move(edited));
        return true;
      }
      catch (const std::exception& error)
      {
        map.logger().error() << "Could not initialize displacement offsets: "
                             << error.what();
        return false;
      }
    },
    false); // Explicit table creation is its own undo boundary.
}

namespace
{
std::vector<BrushFaceHandle> selectedDisplacementFaces(const Map& map)
{
  auto result = std::vector<BrushFaceHandle>{};
  for (const auto& face : map.selection().allBrushFaces())
  {
    if (face.face().sourceDisplacement())
    {
      result.push_back(face);
    }
  }
  return result;
}
} // namespace
bool canSewSourceDisplacements(const Map& map)
{
  if (!map.vmfScene() || map.isReadOnlyVmfPreview())
  {
    return false;
  }
  const auto faces = selectedDisplacementFaces(map);
  auto meshes = std::vector<const SourceDisplacement*>{};
  for (const auto& face : faces)
  {
    meshes.push_back(&*face.face().sourceDisplacement());
  }
  return SourceDisplacement::canSewTogether(meshes);
}
bool sewSourceDisplacements(Map& map)
{
  if (!canSewSourceDisplacements(map))
  {
    return false;
  }
  const auto faces = selectedDisplacementFaces(map);
  auto before = std::vector<SourceDisplacement>{};
  for (const auto& face : faces)
  {
    before.push_back(*face.face().sourceDisplacement());
  }
  auto after = before;
  auto meshes = std::vector<SourceDisplacement*>{};
  for (auto& mesh : after)
  {
    meshes.push_back(&mesh);
  }
  try
  {
    if (!SourceDisplacement::sewTogether(meshes))
    {
      return true; // No new tables, command or pending-redo loss for existing seams.
    }
    return applyAndSwap(
      map,
      "Sew Displacement Position Seams",
      faces,
      [&](auto& face) {
        for (size_t i = 0; i < before.size(); ++i)
        {
          if (*face.sourceDisplacement() == before[i])
          {
            face.setSourceDisplacement(after[i]);
            return true;
          }
        }
        return false;
      },
      false);
  }
  catch (const std::exception& error)
  {
    map.logger().error() << "Could not sew displacement seam: " << error.what();
    return false;
  }
}

bool initializeSourceDisplacementAlphas(Map& map)
{
  const auto faces = map.selection().allBrushFaces();
  if (!map.vmfScene() || faces.size() != 1 || !faces[0].face().sourceDisplacement())
  {
    return false;
  }
  if (!faces[0].face().sourceDisplacement()->canInitializeAlphas())
  {
    return false;
  }
  return applyAndSwap(
    map,
    "Initialize Displacement Alpha",
    faces,
    [&](auto& face) {
      try
      {
        auto mesh = *face.sourceDisplacement();
        mesh.initializeAlphas();
        face.setSourceDisplacement(std::move(mesh));
        return true;
      }
      catch (const std::exception& error)
      {
        map.logger().error() << "Could not initialize displacement alpha: "
                             << error.what();
        return false;
      }
    },
    false); // Keep explicit row creation separate from surrounding scalar edits.
}

bool setSourceDisplacementAlpha(
  Map& map, const size_t row, const size_t column, const double alpha)
{
  const auto faces = map.selection().allBrushFaces();
  if (!map.vmfScene() || faces.size() != 1 || !faces[0].face().sourceDisplacement())
  {
    return false;
  }
  const auto& displacement = *faces[0].face().sourceDisplacement();
  if (row >= displacement.size() || column >= displacement.size())
  {
    return false;
  }
  if (displacement.alpha(row, column) == alpha)
  {
    return true;
  }
  return applyAndSwap(map, "Change Displacement Alpha", faces, [&](auto& face) {
    try
    {
      auto edited = *face.sourceDisplacement();
      edited.setAlpha(row, column, alpha);
      face.setSourceDisplacement(std::move(edited));
      return true;
    }
    catch (const std::exception& error)
    {
      map.logger().error() << "Could not change displacement alpha: " << error.what();
      return false;
    }
  });
}

bool copyUv(
  Map& map,
  const UvCoordSystemSnapshot& coordSystemSnapshot,
  const UvAttributes& uvAttributes,
  const vm::plane3d& sourceFacePlane,
  const WrapStyle wrapStyle)
{
  return applyAndSwap(
    map, "Copy UV Alignment", map.selection().allBrushFaces(), [&](auto& face) {
      face.copyUvCoordSystemFromFace(
        coordSystemSnapshot, uvAttributes, sourceFacePlane, wrapStyle);
      return true;
    });
}

bool translateUv(
  Map& map,
  const vm::vec3f& cameraUp,
  const vm::vec3f& cameraRight,
  const vm::vec2f& delta)
{
  return applyAndSwap(
    map, "Translate UV", map.selection().allBrushFaces(), [&](auto& face) {
      face.translateUv(vm::vec3d{cameraUp}, vm::vec3d{cameraRight}, delta);
      return true;
    });
}

bool rotateUv(Map& map, const float angle)
{
  return applyAndSwap(map, "Rotate UV", map.selection().allBrushFaces(), [&](auto& face) {
    return face.rotateUv(angle) | kdl::if_error([&](auto e) {
             map.logger().error() << "Could not rotate UV: " << e.msg;
           })
           | kdl::is_success();
  });
}

bool shearUv(Map& map, const vm::vec2f& factors)
{
  return applyAndSwap(map, "Shear UV", map.selection().allBrushFaces(), [&](auto& face) {
    face.shearUv(factors);
    return true;
  });
}

bool flipUv(
  Map& map,
  const vm::vec3f& cameraUp,
  const vm::vec3f& cameraRight,
  const vm::direction cameraRelativeFlipDirection)
{
  const bool isHFlip =
    (cameraRelativeFlipDirection == vm::direction::left
     || cameraRelativeFlipDirection == vm::direction::right);
  return applyAndSwap(
    map,
    isHFlip ? "Flip UV Horizontally" : "Flip UV Vertically",
    map.selection().allBrushFaces(),
    [&](auto& face) {
      face.flipUv(
        vm::vec3d{cameraUp}, vm::vec3d{cameraRight}, cameraRelativeFlipDirection);
      return true;
    });
}

void alignUv(Map& map, const UvPolicy uvPolicy)
{
  applyAndSwap(
    map, "Align Texture", map.selection().allBrushFaces(), [&](auto& brushFace) {
      // cannot fail: only adjusts the offset of an already-valid face
      evaluate(mdl::align(brushFace, uvPolicy), brushFace) | kdl::ignore();
      return true;
    });
}

void justifyUv(
  Map& map, const UvJustifyDirection uvJustifyDirection, const UvPolicy uvPolicy)
{
  applyAndSwap(
    map, "Justify Texture", map.selection().allBrushFaces(), [&](auto& brushFace) {
      const auto [uvAxis, uvSign] =
        convertJustifyDirection(brushFace, uvJustifyDirection);

      // cannot fail: only adjusts the offset of an already-valid face
      evaluate(mdl::justify(brushFace, uvAxis, uvSign, uvPolicy), brushFace)
        | kdl::ignore();
      return true;
    });
}

void fitUv(
  Map& map,
  const UvFitDirection uvFitDirection,
  const UvPolicy uvPolicy,
  const UvFitMode uvFitMode)
{
  applyAndSwap(map, "Fit Texture", map.selection().allBrushFaces(), [&](auto& brushFace) {
    const auto [uvAxis, uvSign] = convertFitDirection(brushFace, uvFitDirection);

    const auto invariantVertex = anchorVertex(brushFace, uvAxis, uvSign);
    compensateOffset(brushFace, invariantVertex, [&] {
      // cannot fail: only adjusts the scale/offset of an already-valid face
      evaluate(mdl::fit(brushFace, uvAxis, uvPolicy, uvFitMode), brushFace)
        | kdl::ignore();
    });
    return true;
  });
}

void autoFitUv(Map& map)
{
  applyAndSwap(
    map, "Auto Fit Texture", map.selection().allBrushFaces(), [&](auto& brushFace) {
      // cannot fail: these calls only adjust the scale/offset of an already-valid face
      evaluate(mdl::align(brushFace, UvPolicy::best), brushFace) | kdl::ignore();

      evaluate(
        mdl::justify(brushFace, UvAxis::u, UvSign::plus, UvPolicy::best), brushFace)
        | kdl::ignore();
      evaluate(
        mdl::justify(brushFace, UvAxis::v, UvSign::plus, UvPolicy::best), brushFace)
        | kdl::ignore();

      const auto invariantUVertex = anchorVertex(brushFace, UvAxis::u, UvSign::plus);
      compensateOffset(brushFace, invariantUVertex, [&] {
        evaluate(
          mdl::fit(brushFace, UvAxis::u, UvPolicy::best, UvFitMode::fitToFace), brushFace)
          | kdl::ignore();
      });

      const auto invariantVVertex = anchorVertex(brushFace, UvAxis::v, UvSign::plus);
      compensateOffset(brushFace, invariantVVertex, [&] {
        evaluate(
          mdl::fit(brushFace, UvAxis::v, UvPolicy::best, UvFitMode::fitToFace), brushFace)
          | kdl::ignore();
      });

      return true;
    });
}

} // namespace tb::mdl

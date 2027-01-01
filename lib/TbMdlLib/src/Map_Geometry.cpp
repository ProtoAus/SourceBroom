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

#include "mdl/Map_Geometry.h"

#include "base/Logger.h"
#include "base/Uuid.h"
#include "mdl/AddRemoveNodesCommand.h"
#include "mdl/ApplyAndSwap.h"
#include "mdl/BrushBuilder.h"
#include "mdl/BrushFace.h"
#include "mdl/BrushNode.h"
#include "mdl/BrushVertexCommands.h"
#include "mdl/ClipBrushesBothCommand.h"
#include "mdl/EditorContext.h"
#include "mdl/EntityNode.h"
#include "mdl/GameConfig.h"
#include "mdl/GameInfo.h"
#include "mdl/Grid.h"
#include "mdl/GroupNode.h"
#include "mdl/LayerNode.h"
#include "mdl/LinkedGroupUtils.h"
#include "mdl/Map.h"
#include "mdl/Map_Groups.h"
#include "mdl/Map_Nodes.h"
#include "mdl/Map_Selection.h"
#include "mdl/Map_SourceOverlays.h"
#include "mdl/ModelUtils.h"
#include "mdl/NativeCsg.h"
#include "mdl/Node.h"
#include "mdl/NodeHandles.h"
#include "mdl/PatchNode.h"
#include "mdl/Polyhedron3.h"
#include "mdl/SetLinkIdsCommand.h"
#include "mdl/SwapNodeContentsCommand.h"
#include "mdl/Transaction.h"
#include "mdl/UpdateLinkedGroupsHelper.h"
#include "mdl/VmfScene.h"
#include "mdl/WorldNode.h"

#include "kd/flat_map.h"
#include "kd/overload.h"
#include "kd/ranges/as_rvalue_view.h"
#include "kd/ranges/to.h"
#include "kd/reflection_impl.h"
#include "kd/result_fold.h"
#include "kd/string_format.h"
#include "kd/task_manager.h"
#include "kd/vector_utils.h"

#include <algorithm>
#include <cmath>
#include <ranges>
#include <set>

namespace tb::mdl
{

kdl_reflect_impl(TransformVerticesResult);

bool clipBrushes(
  Map& map,
  const std::vector<BrushNode*>& brushes,
  const std::array<vm::vec3d, 3>& points)
{
  if (!map.vmfScene() || brushes.empty())
  {
    return false;
  }
  auto candidates = std::vector<std::pair<Node*, NodeContents>>{};
  for (auto* node : brushes)
  {
    if (!node || !map.editorContext().visible(*node))
    {
      return false;
    }
    auto face = BrushFace::create(
      points[0],
      points[1],
      points[2],
      map.currentMaterialName(),
      UvAttributes{},
      SurfaceAttributes{},
      map.worldNode().mapFormat());
    if (!face.is_success())
    {
      return false;
    }
    const auto& sourceFaces = node->brush().faces();
    if (sourceFaces.empty())
    {
      return false;
    }
    auto cut = std::move(face).value();
    // Match ClipTool's nearest-normal preview, including first-match ties.
    const auto closest =
      std::ranges::min_element(sourceFaces, {}, [&](const auto& source) {
        return vm::squared_length(source.boundary().normal - cut.boundary().normal);
      });
    cut.copyAttributes(*closest);
    auto brush = node->brush();
    if (!brush.clip(map.worldBounds(), std::move(cut)).is_success())
    {
      return false;
    }
    candidates.emplace_back(node, NodeContents{std::move(brush)});
  }
  return map.executeAndStore(
    std::make_unique<SwapNodeContentsCommand>(
      "Clip Brushes", std::move(candidates), true));
}

bool clipBrushesBoth(
  Map& map,
  const std::vector<BrushNode*>& brushes,
  const std::array<vm::vec3d, 3>& points)
{
  if (!map.vmfScene() || brushes.empty())
  {
    return false;
  }
  for (const auto& point : points)
  {
    for (size_t i = 0; i < 3; ++i)
    {
      if (!std::isfinite(point[i]))
      {
        return false;
      }
    }
  }
  auto keepers = std::vector<std::pair<Node*, NodeContents>>{};
  auto siblings = std::vector<std::unique_ptr<BrushNode>>{};
  auto seen = std::set<BrushNode*>{};
  for (auto* node : brushes)
  {
    if (
      !node || !seen.insert(node).second || !map.editorContext().visible(*node)
      || node->hasChildren() || node->brush().faces().empty())
    {
      return false;
    }
    const auto cutFace = [&](const bool back) -> Result<BrushFace> {
      auto result = BrushFace::create(
        points[0],
        points[back ? 2 : 1],
        points[back ? 1 : 2],
        map.currentMaterialName(),
        UvAttributes{},
        SurfaceAttributes{},
        map.worldNode().mapFormat());
      if (!result.is_success())
      {
        return result;
      }
      auto cut = std::move(result).value();
      const auto& sourceFaces = node->brush().faces();
      const auto closest =
        std::ranges::min_element(sourceFaces, {}, [&](const auto& source) {
          return vm::squared_length(source.boundary().normal - cut.boundary().normal);
        });
      cut.copyAttributes(*closest);
      return cut;
    };
    auto frontFace = cutFace(false);
    if (!frontFace.is_success())
    {
      return false;
    }
    auto below = false;
    auto above = false;
    for (const auto& vertex : node->brush().vertexPositions())
    {
      const auto status = frontFace.value().boundary().point_status(vertex);
      below = below || status == vm::plane_status::below;
      above = above || status == vm::plane_status::above;
    }
    if (!below || !above)
    {
      continue;
    }
    auto backFace = cutFace(true);
    if (!backFace.is_success())
    {
      return false;
    }
    auto front = node->brush();
    auto back = node->brush();
    if (
      !front.clip(map.worldBounds(), std::move(frontFace).value()).is_success()
      || !back.clip(map.worldBounds(), std::move(backFace).value()).is_success())
    {
      return false;
    }
    auto sibling =
      std::unique_ptr<BrushNode>{static_cast<BrushNode*>(node->clone(map.worldBounds()))};
    sibling->setLinkId(generateUuid());
    sibling->setBrush(std::move(back));
    keepers.emplace_back(node, NodeContents{std::move(front)});
    siblings.push_back(std::move(sibling));
  }
  if (keepers.empty())
  {
    try
    {
      map.vmfScene()->validateBothClipReplay(brushes, {}, {}, map.worldBounds());
    }
    catch (const std::exception& e)
    {
      map.logger().error() << "Native VMF Both clip refused: " << e.what();
    }
    return false;
  }
  return map.executeAndStore(
    std::make_unique<ClipBrushesBothCommand>(
      brushes, std::move(keepers), std::move(siblings)));
}

static bool transformSelectionWithSourcePolicy(
  Map& map,
  const std::string& commandName,
  const vm::mat4x4d& transformation,
  const SourceTransformPolicy sourcePolicy)
{
  if (map.nodeHandles().anyHandleSelected<VertexHandle>())
  {
    const auto selectedVertexPositions =
      VertexHandle::getPositions(map.nodeHandles().selectedHandles<VertexHandle>());
    const auto isMoved = [&](const auto& position) {
      return !vm::is_equal(transformation * position, position, vm::Cd::almost_zero());
    };
    if (!std::ranges::any_of(selectedVertexPositions, isMoved))
    {
      return true;
    }
    return transformVertices(map, selectedVertexPositions, transformation).success;
  }

  auto nodesToTransform = std::vector<Node*>{};
  auto entitiesToTransform = std::unordered_map<EntityNodeBase*, size_t>{};

  for (auto* node : map.selection().nodes)
  {
    node->accept(
      kdl::overload(
        [&](auto&& thisLambda, WorldNode& worldNode) {
          worldNode.visitChildren(thisLambda);
        },
        [&](auto&& thisLambda, LayerNode& layerNode) {
          layerNode.visitChildren(thisLambda);
        },
        [&](auto&& thisLambda, GroupNode& groupNode) {
          nodesToTransform.push_back(&groupNode);
          groupNode.visitChildren(thisLambda);
        },
        [&](auto&& thisLambda, EntityNode& entityNode) {
          if (!entityNode.hasChildren())
          {
            nodesToTransform.push_back(&entityNode);
          }
          else
          {
            entityNode.visitChildren(thisLambda);
          }
        },
        [&](BrushNode& brushNode) {
          nodesToTransform.push_back(&brushNode);
          entitiesToTransform[brushNode.entity()]++;
        },
        [&](PatchNode& patchNode) {
          nodesToTransform.push_back(&patchNode);
          entitiesToTransform[patchNode.entity()]++;
        }));
  }

  // add entities if all of their children are transformed
  for (const auto& [entityNode, transformedChildCount] : entitiesToTransform)
  {
    if (
      transformedChildCount == entityNode->childCount()
      && !isWorldspawn(entityNode->entity().classname()))
    {
      nodesToTransform.push_back(entityNode);
    }
  }

  using TransformResult = Result<std::pair<Node*, NodeContents>>;

  const auto alignmentLock = map.editorContext().alignmentLock();
  const auto updateAngleProperty =
    map.worldNode().entityPropertyConfig().updateAnglePropertyAfterTransform;

  auto tasks =
    nodesToTransform | std::views::transform([&](auto& node) {
      return std::function{[&]() {
        return node->accept(
          kdl::overload(
            [&](WorldNode&) -> TransformResult { contract_assert(false); },
            [&](LayerNode&) -> TransformResult { contract_assert(false); },
            [&](GroupNode& groupNode) -> TransformResult {
              auto group = groupNode.group();
              group.transform(transformation);
              return std::make_pair(&groupNode, NodeContents{std::move(group)});
            },
            [&](EntityNode& entityNode) -> TransformResult {
              auto entity = entityNode.entity();
              entity.transform(transformation, updateAngleProperty);
              return std::make_pair(&entityNode, NodeContents{std::move(entity)});
            },
            [&](BrushNode& brushNode) -> TransformResult {
              const auto* containingGroup = brushNode.containingGroup();
              const bool lockAlignment =
            alignmentLock
            || (containingGroup && containingGroup->closed() && collectLinkedNodes({&map.worldNode()}, brushNode).size() > 1);

              auto brush = brushNode.brush();
              return brush.transform(
                       map.worldBounds(), transformation, lockAlignment, sourcePolicy)
                     | kdl::and_then([&]() -> TransformResult {
                         return std::make_pair(
                           &brushNode, NodeContents{std::move(brush)});
                       });
            },
            [&](PatchNode& patchNode) -> TransformResult {
              auto patch = patchNode.patch();
              patch.transform(transformation);
              return std::make_pair(&patchNode, NodeContents{std::move(patch)});
            }));
      }};
    });

  const auto success = map.taskManager().run_tasks_and_wait(tasks) | kdl::fold
                       | kdl::transform([&](auto nodesToUpdate) {
                           transformSourceOverlays(map, transformation, nodesToUpdate);
                           return updateNodeContents(
                             map,
                             commandName,
                             std::move(nodesToUpdate),
                             collectContainingGroups(map.selection().nodes));
                         })
                       | kdl::value_or(false);

  if (success)
  {
    map.pushRepeatableCommand([&, commandName, transformation, sourcePolicy]() {
      transformSelectionWithSourcePolicy(map, commandName, transformation, sourcePolicy);
    });
  }

  return success;
}

bool transformSelection(
  Map& map, const std::string& commandName, const vm::mat4x4d& transformation)
{
  return transformSelectionWithSourcePolicy(
    map, commandName, transformation, SourceTransformPolicy::TranslationOnly);
}

bool translateSelection(mdl::Map& map, const vm::vec3d& delta)
{
  return transformSelection(map, "Translate Objects", vm::translation_matrix(delta));
}

bool rotateSelection(
  mdl::Map& map, const vm::vec3d& center, const vm::vec3d& axis, double angle)
{
  const auto transformation = vm::translation_matrix(center)
                              * vm::rotation_matrix(axis, angle)
                              * vm::translation_matrix(-center);
  return transformSelectionWithSourcePolicy(
    map, "Rotate Objects", transformation, SourceTransformPolicy::ProperRotation);
}

bool scaleSelection(mdl::Map& map, const vm::bbox3d& oldBBox, const vm::bbox3d& newBBox)
{
  const auto factors = newBBox.size() / oldBBox.size();
  const auto uniform = vm::is_finite(factors) && factors.x() > 0
                       && factors.x() == factors.y() && factors.x() == factors.z();
  const auto transformation = vm::scale_bbox_matrix(oldBBox, newBBox);
  return transformSelectionWithSourcePolicy(
    map,
    "Scale Objects",
    transformation,
    uniform ? SourceTransformPolicy::PositiveUniformScale
            : SourceTransformPolicy::TranslationOnly);
}

bool scaleSelection(mdl::Map& map, const vm::vec3d& center, const vm::vec3d& scaleFactors)
{
  const auto uniform = vm::is_finite(scaleFactors) && scaleFactors.x() > 0
                       && scaleFactors.x() == scaleFactors.y()
                       && scaleFactors.x() == scaleFactors.z();
  const auto transformation = vm::translation_matrix(center)
                              * vm::scaling_matrix(scaleFactors)
                              * vm::translation_matrix(-center);
  return transformSelectionWithSourcePolicy(
    map,
    "Scale Objects",
    transformation,
    uniform ? SourceTransformPolicy::PositiveUniformScale
            : SourceTransformPolicy::TranslationOnly);
}

bool shearSelection(
  mdl::Map& map,
  const vm::bbox3d& box,
  const vm::vec3d& sideToShear,
  const vm::vec3d& delta)
{
  const auto transformation = vm::shear_bbox_matrix(box, sideToShear, delta);
  return transformSelection(map, "Scale Objects", transformation);
}

bool flipSelection(mdl::Map& map, const vm::vec3d& center, const vm::axis::type axis)
{
  const auto transformation = vm::translation_matrix(center)
                              * vm::mirror_matrix<double>(axis)
                              * vm::translation_matrix(-center);
  return transformSelection(map, "Flip Objects", transformation);
}

std::optional<vm::bbox3d> transformationBounds(const Map& map)
{
  const auto& selectionBounds = map.selectionBounds();
  if (!selectionBounds || !map.nodeHandles().anyHandleSelected<VertexHandle>())
  {
    return selectionBounds;
  }

  const auto vertexPositions =
    VertexHandle::getPositions(map.nodeHandles().selectedHandles<VertexHandle>());
  auto bounds = *vm::bbox3d::build(vertexPositions);

  const auto containsSelectedVertex = [&](const BrushNode* brushNode) {
    return std::ranges::any_of(vertexPositions, [&](const auto& position) {
      return brushNode->brush().hasVertex(position);
    });
  };
  const auto brushBounds =
    vm::bbox3d::build(
      map.selection().brushes | std::views::filter(containsSelectedVertex)
      | std::views::transform(&BrushNode::logicalBounds))
      .value_or(*selectionBounds);

  for (size_t i = 0; i < 3; ++i)
  {
    if (vm::is_zero(bounds.size()[i], vm::Cd::almost_zero()))
    {
      if (bounds.min[i] - brushBounds.min[i] >= brushBounds.max[i] - bounds.max[i])
      {
        bounds.min[i] = brushBounds.min[i];
      }
      else
      {
        bounds.max[i] = brushBounds.max[i];
      }
    }
  }

  return bounds;
}


TransformVerticesResult transformVertices(
  Map& map, const std::vector<vm::vec3d>& vertexPositions, const vm::mat4x4d& transform)
{
  auto newVertexPositions = std::vector<vm::vec3d>{};
  auto newNodes = applyToNodeContents(
    map.selection().nodes,
    kdl::overload(
      [](Layer&) { return true; },
      [](Group&) { return true; },
      [](Entity&) { return true; },
      [&](Brush& brush) {
        const auto verticesToMove = vertexPositions
                                    | std::views::filter([&](const auto& vertex) {
                                        return brush.hasVertex(vertex);
                                      })
                                    | kdl::ranges::to<std::vector>();
        if (verticesToMove.empty())
        {
          return true;
        }

        if (!brush.canTransformVertices(map.worldBounds(), verticesToMove, transform))
        {
          return false;
        }

        return brush.transformVertices(
                 map.worldBounds(),
                 verticesToMove,
                 transform,
                 map.editorContext().uvLock())
               | kdl::transform([&]() {
                   auto newPositions =
                     brush.findClosestVertexPositions(transform * verticesToMove);
                   kdl::vec_append(newVertexPositions, std::move(newPositions));
                 })
               | kdl::if_error([&](auto e) {
                   map.logger().error() << "Could not move brush vertices: " << e.msg;
                 })
               | kdl::is_success();
      },
      [](BezierPatch&) { return true; }));

  if (!newNodes)
  {
    return TransformVerticesResult{false, false};
  }

  kdl::vec_sort_and_remove_duplicates(newVertexPositions);
  const auto hasRemainingVertices = !newVertexPositions.empty();

  auto commandName =
    kdl::str_plural(vertexPositions.size(), "Move Brush Vertex", "Move Brush Vertices");
  auto transaction = Transaction{map, commandName};

  const auto changedLinkedGroups = collectContainingGroups(
    *newNodes | std::views::keys | kdl::ranges::to<std::vector>());

  auto command = std::make_unique<BrushVertexCommand>(
    std::move(commandName), std::move(*newNodes), vertexPositions, newVertexPositions);

  if (!map.executeAndStore(std::move(command)))
  {
    transaction.cancel();
    return TransformVerticesResult{false, false};
  }

  setHasPendingChanges(changedLinkedGroups, true);

  if (!transaction.commit())
  {
    return TransformVerticesResult{false, false};
  }

  return {true, hasRemainingVertices};
}

bool transformEdges(
  Map& map, const std::vector<vm::segment3d>& edgePositions, const vm::mat4x4d& transform)
{
  auto newEdgePositions = std::vector<vm::segment3d>{};
  auto newNodes = applyToNodeContents(
    map.selection().nodes,
    kdl::overload(
      [](Layer&) { return true; },
      [](Group&) { return true; },
      [](Entity&) { return true; },
      [&](Brush& brush) {
        const auto edgesToMove =
          edgePositions
          | std::views::filter([&](const auto& edge) { return brush.hasEdge(edge); })
          | kdl::ranges::to<std::vector>();
        if (edgesToMove.empty())
        {
          return true;
        }

        if (!brush.canTransformEdges(map.worldBounds(), edgesToMove, transform))
        {
          return false;
        }

        return brush.transformEdges(
                 map.worldBounds(), edgesToMove, transform, map.editorContext().uvLock())
               | kdl::transform([&]() {
                   auto newPositions = brush.findClosestEdgePositions(
                     edgesToMove | std::views::transform([&](const auto& edge) {
                       return edge.transform(transform);
                     })
                     | kdl::ranges::to<std::vector>());
                   kdl::vec_append(newEdgePositions, std::move(newPositions));
                 })
               | kdl::if_error([&](auto e) {
                   map.logger().error() << "Could not move brush edges: " << e.msg;
                 })
               | kdl::is_success();
      },
      [](BezierPatch&) { return true; }));

  if (newNodes)
  {
    kdl::vec_sort_and_remove_duplicates(newEdgePositions);

    const auto commandName =
      kdl::str_plural(edgePositions.size(), "Move Brush Edge", "Move Brush Edges");
    auto transaction = Transaction{map, commandName};

    const auto changedLinkedGroups = collectContainingGroups(
      *newNodes | std::views::keys | kdl::ranges::to<std::vector>());

    const auto result = map.executeAndStore(
      std::make_unique<BrushEdgeCommand>(
        commandName, std::move(*newNodes), edgePositions, newEdgePositions));

    if (!result)
    {
      transaction.cancel();
      return false;
    }

    setHasPendingChanges(changedLinkedGroups, true);
    return transaction.commit();
  }

  return false;
}

bool transformFaces(
  Map& map, const std::vector<vm::polygon3d>& facePositions, const vm::mat4x4d& transform)
{
  auto newFacePositions = std::vector<vm::polygon3d>{};
  auto newNodes = applyToNodeContents(
    map.selection().nodes,
    kdl::overload(
      [](Layer&) { return true; },
      [](Group&) { return true; },
      [](Entity&) { return true; },
      [&](Brush& brush) {
        const auto facesToMove =
          facePositions
          | std::views::filter([&](const auto& face) { return brush.hasFace(face); })
          | kdl::ranges::to<std::vector>();
        if (facesToMove.empty())
        {
          return true;
        }

        if (!brush.canTransformFaces(map.worldBounds(), facesToMove, transform))
        {
          return false;
        }

        return brush.transformFaces(
                 map.worldBounds(), facesToMove, transform, map.editorContext().uvLock())
               | kdl::transform([&]() {
                   auto newPositions = brush.findClosestFacePositions(
                     facesToMove | std::views::transform([&](const auto& face) {
                       return face.transform(transform);
                     })
                     | kdl::ranges::to<std::vector>());
                   kdl::vec_append(newFacePositions, std::move(newPositions));
                 })
               | kdl::if_error([&](auto e) {
                   map.logger().error() << "Could not move brush faces: " << e.msg;
                 })
               | kdl::is_success();
      },
      [](BezierPatch&) { return true; }));

  if (newNodes)
  {
    kdl::vec_sort_and_remove_duplicates(newFacePositions);

    const auto commandName =
      kdl::str_plural(facePositions.size(), "Move Brush Face", "Move Brush Faces");
    auto transaction = Transaction{map, commandName};

    auto changedLinkedGroups = collectContainingGroups(
      *newNodes | std::views::keys | kdl::ranges::to<std::vector>());

    const auto result = map.executeAndStore(
      std::make_unique<BrushFaceCommand>(
        commandName, std::move(*newNodes), facePositions, newFacePositions));

    if (!result)
    {
      transaction.cancel();
      return false;
    }

    setHasPendingChanges(changedLinkedGroups, true);
    return transaction.commit();
  }

  return false;
}

bool addVertex(Map& map, const vm::vec3d& vertexPosition)
{
  auto newNodes = applyToNodeContents(
    map.selection().nodes,
    kdl::overload(
      [](Layer&) { return true; },
      [](Group&) { return true; },
      [](Entity&) { return true; },
      [&](Brush& brush) {
        if (!brush.canAddVertex(map.worldBounds(), vertexPosition))
        {
          return false;
        }

        return brush.addVertex(map.worldBounds(), vertexPosition)
               | kdl::if_error([&](auto e) {
                   map.logger().error() << "Could not add brush vertex: " << e.msg;
                 })
               | kdl::is_success();
      },
      [](BezierPatch&) { return true; }));

  if (newNodes)
  {
    const auto commandName = "Add Brush Vertex";
    auto transaction = Transaction{map, commandName};

    const auto changedLinkedGroups = collectContainingGroups(
      *newNodes | std::views::keys | kdl::ranges::to<std::vector>());

    const auto result = map.executeAndStore(
      std::make_unique<BrushVertexCommand>(
        commandName,
        std::move(*newNodes),
        std::vector<vm::vec3d>{},
        std::vector<vm::vec3d>{vertexPosition}));

    if (!result)
    {
      transaction.cancel();
      return false;
    }

    setHasPendingChanges(changedLinkedGroups, true);
    return transaction.commit();
  }

  return false;
}

bool removeVertices(
  Map& map, const std::string& commandName, std::vector<vm::vec3d> vertexPositions)
{
  auto newNodes = applyToNodeContents(
    map.selection().nodes,
    kdl::overload(
      [](Layer&) { return true; },
      [](Group&) { return true; },
      [](Entity&) { return true; },
      [&](Brush& brush) {
        const auto verticesToRemove = vertexPositions
                                      | std::views::filter([&](const auto& vertex) {
                                          return brush.hasVertex(vertex);
                                        })
                                      | kdl::ranges::to<std::vector>();
        if (verticesToRemove.empty())
        {
          return true;
        }

        if (!brush.canRemoveVertices(map.worldBounds(), verticesToRemove))
        {
          return false;
        }

        return brush.removeVertices(map.worldBounds(), verticesToRemove)
               | kdl::if_error([&](auto e) {
                   map.logger().error() << "Could not remove brush vertices: " << e.msg;
                 })
               | kdl::is_success();
      },
      [](BezierPatch&) { return true; }));

  if (newNodes)
  {
    auto transaction = Transaction{map, commandName};

    auto changedLinkedGroups = collectContainingGroups(
      *newNodes | std::views::keys | kdl::ranges::to<std::vector>());

    const auto result = map.executeAndStore(
      std::make_unique<BrushVertexCommand>(
        commandName, std::move(*newNodes), vertexPositions, std::vector<vm::vec3d>{}));

    if (!result)
    {
      transaction.cancel();
      return false;
    }

    setHasPendingChanges(changedLinkedGroups, true);
    return transaction.commit();
  }

  return false;
}

bool snapVertices(Map& map, const double snapTo)
{
  size_t succeededBrushCount = 0;
  size_t failedBrushCount = 0;

  const auto allSelectedBrushes = map.selection().allBrushes();
  const auto snap = [&](Brush& originalBrush) {
    if (originalBrush.canSnapVertices(map.worldBounds(), snapTo))
    {
      originalBrush.snapVertices(map.worldBounds(), snapTo, map.editorContext().uvLock())
        | kdl::transform([&]() { succeededBrushCount += 1; })
        | kdl::transform_error([&](auto e) {
            map.logger().error() << "Could not snap vertices: " << e.msg;
            failedBrushCount += 1;
          });
    }
    else
    {
      failedBrushCount += 1;
    }
    return true;
  };

  auto applyAndSwapSuccess = false;
  if (map.vmfScene())
  {
    // Snapping splits and merges faces exactly like a vertex move, so native VMF
    // brushes need the handle-edit admission that allocates fresh side identities.
    // The generic swap refuses any side change, which silently snapped nothing.
    auto nodes = std::vector<std::pair<Node*, NodeContents>>{};
    for (auto* brushNode : allSelectedBrushes)
    {
      auto brush = brushNode->brush();
      snap(brush);
      if (brush != brushNode->brush())
      {
        nodes.emplace_back(brushNode, NodeContents{std::move(brush)});
      }
    }
    if (nodes.empty())
    {
      applyAndSwapSuccess = true;
    }
    else
    {
      const auto changedLinkedGroups = collectContainingGroups(
        nodes | std::views::keys | kdl::ranges::to<std::vector>());
      if (!checkLinkedGroupsToUpdate(changedLinkedGroups))
      {
        return false;
      }
      auto transaction = Transaction{map, "Snap Brush Vertices"};
      if (!map.executeAndStore(
            std::make_unique<SwapNodeContentsCommand>(
              "Snap Brush Vertices", std::move(nodes), false, true, true)))
      {
        transaction.cancel();
        return false;
      }
      setHasPendingChanges(changedLinkedGroups, true);
      applyAndSwapSuccess = transaction.commit();
    }
  }
  else
  {
    applyAndSwapSuccess = applyAndSwap(
      map,
      "Snap Brush Vertices",
      allSelectedBrushes,
      collectContainingGroups(kdl::vec_static_cast<Node*>(allSelectedBrushes)),
      kdl::overload(
        [](Layer&) { return true; },
        [](Group&) { return true; },
        [](Entity&) { return true; },
        [&](Brush& brush) { return snap(brush); },
        [](BezierPatch&) { return true; }));
  }

  if (!applyAndSwapSuccess)
  {
    return false;
  }
  if (succeededBrushCount > 0)
  {
    map.logger().info() << fmt::format(
      "Snapped vertices of {} {}",
      succeededBrushCount,
      kdl::str_plural(succeededBrushCount, "brush", "brushes"));
  }
  if (failedBrushCount > 0)
  {
    map.logger().info() << fmt::format(
      "Failed to snap vertices of {} {}",
      failedBrushCount,
      kdl::str_plural(failedBrushCount, "brush", "brushes"));
  }

  return true;
}

bool csgConvexMerge(Map& map)
{
  if (map.vmfScene())
  {
    return nativeCsg(map, NativeCsgOperation::Merge);
  }
  if (!map.selection().hasBrushFaces() && !map.selection().hasOnlyBrushes())
  {
    return false;
  }

  auto points = std::vector<vm::vec3d>{};
  auto sourceBrushes = std::vector<const Brush*>{};

  if (map.selection().hasBrushFaces())
  {
    for (const auto& handle : map.selection().brushFaces)
    {
      for (const auto* vertex : handle.face().vertices())
      {
        points.push_back(vertex->position());
      }
      sourceBrushes.push_back(&handle.node().brush());
    }
  }
  else if (map.selection().hasOnlyBrushes())
  {
    for (const auto* brushNode : map.selection().brushes)
    {
      for (const auto* vertex : brushNode->brush().vertices())
      {
        points.push_back(vertex->position());
      }
      sourceBrushes.push_back(&brushNode->brush());
    }
  }

  auto polyhedron = Polyhedron3{std::move(points)};
  if (!polyhedron.polyhedron() || !polyhedron.closed())
  {
    return false;
  }

  const auto builder = BrushBuilder{
    map.worldNode().mapFormat(),
    map.worldBounds(),
    map.gameInfo().gameConfig.faceAttribsConfig.defaultUvAttributes,
    map.gameInfo().gameConfig.faceAttribsConfig.defaultSurfaceAttributes};
  return builder.createBrush(polyhedron, map.currentMaterialName(), sourceBrushes)
         | kdl::and_then([&](auto b) -> Result<void> {
             b.cloneFaceAttributesFrom(
               map.selection().brushes | std::views::transform([](const auto* brushNode) {
                 return &brushNode->brush();
               })
               | kdl::ranges::to<std::vector>());

             // The nodelist is either empty or contains only brushes.
             const auto toRemove = map.selection().nodes;

             // We could be merging brushes that have different parents; use the parent
             // of the first brush.
             auto& parentNode = !map.selection().brushes.empty()
                                  ? *map.selection().brushes.front()->parent()
                                : !map.selection().brushFaces.empty()
                                  ? *map.selection().brushFaces.front().node().parent()
                                  : parentForNodes(map);

             auto* brushNode = new BrushNode{std::move(b)};

             auto transaction = Transaction{map, "CSG Convex Merge"};
             deselectAll(map);
             if (addNodes(map, {{&parentNode, {brushNode}}}).empty())
             {
               transaction.cancel();
               return Error{"Could not add merged brush"};
             }
             if (!removeNodes(map, toRemove))
             {
               transaction.cancel();
               return Error{"Could not remove merged source brushes"};
             }
             selectNodes(map, {brushNode});
             if (!transaction.commit())
             {
               return Error{"Could not commit merged brush"};
             }
             return {};
           })
         | kdl::if_error(
           [&](auto e) { map.logger().error() << "Could not create brush: " << e.msg; })
         | kdl::is_success();
}

bool csgSubtract(Map& map)
{
  if (map.vmfScene())
  {
    return nativeCsg(map, NativeCsgOperation::Subtract);
  }
  const auto subtrahendNodes = std::vector<BrushNode*>{map.selection().brushes};
  if (subtrahendNodes.empty())
  {
    return false;
  }

  auto transaction = Transaction{map, "CSG Subtract"};
  // Select touching, but don't delete the subtrahends yet
  selectTouchingNodes(map, false);

  const auto minuendNodes = std::vector<BrushNode*>{map.selection().brushes};
  const auto subtrahends = subtrahendNodes
                           | std::views::transform([](const auto* subtrahendNode) {
                               return &subtrahendNode->brush();
                             })
                           | kdl::ranges::to<std::vector>();

  auto toAdd = kdl::flat_map<Node*, std::vector<Node*>>{};
  auto toRemove =
    std::vector<Node*>{std::begin(subtrahendNodes), std::end(subtrahendNodes)};

  return minuendNodes | std::views::transform([&](auto* minuendNode) {
           const auto& minuend = minuendNode->brush();
           auto currentSubtractionResults = minuend.subtract(
             map.worldNode().mapFormat(),
             map.worldBounds(),
             map.currentMaterialName(),
             subtrahends);

           return currentSubtractionResults
                  | std::views::filter([](const auto r) { return r | kdl::is_success(); })
                  | kdl::views::as_rvalue | kdl::fold
                  | kdl::transform([&](auto currentBrushes) {
                      if (!currentBrushes.empty())
                      {
                        auto resultNodes = currentBrushes | kdl::views::as_rvalue
                                           | std::views::transform([&](auto b) {
                                               return new BrushNode{std::move(b)};
                                             })
                                           | kdl::ranges::to<std::vector>();
                        auto& toAddForParent = toAdd[minuendNode->parent()];
                        kdl::vec_append(toAddForParent, std::move(resultNodes));
                      }

                      toRemove.push_back(minuendNode);
                    });
         })
         | kdl::fold | kdl::transform([&]() {
             deselectAll(map);
             const auto added = addNodes(map, toAdd);
             if ((!toAdd.empty() && added.empty()) || !removeNodes(map, toRemove))
             {
               transaction.cancel();
               return false;
             }
             selectNodes(map, added);

             return transaction.commit();
           })
         | kdl::transform_error([&](const auto& e) {
             map.logger().error() << "Could not subtract brushes: " << e;
             transaction.cancel();
             return false;
           })
         | kdl::value();
}

bool csgIntersect(Map& map)
{
  if (map.vmfScene())
  {
    return nativeCsg(map, NativeCsgOperation::Intersect);
  }
  const auto brushes = map.selection().brushes;
  if (brushes.size() < 2u)
  {
    return false;
  }

  auto intersection = brushes.front()->brush();

  bool valid = true;
  for (auto it = std::next(std::begin(brushes)), end = std::end(brushes);
       it != end && valid;
       ++it)
  {
    auto* brushNode = *it;
    const auto& brush = brushNode->brush();
    valid = intersection.intersect(map.worldBounds(), brush) | kdl::if_error([&](auto e) {
              map.logger().error() << "Could not intersect brushes: " << e.msg;
            })
            | kdl::is_success();
  }

  const auto toRemove = std::vector<Node*>{std::begin(brushes), std::end(brushes)};

  auto transaction = Transaction{map, "CSG Intersect"};
  deselectNodes(map, toRemove);

  if (valid)
  {
    auto* intersectionNode = new BrushNode{std::move(intersection)};
    if (addNodes(map, {{&parentForNodes(map, toRemove), {intersectionNode}}}).empty())
    {
      transaction.cancel();
      return false;
    }
    if (!removeNodes(map, toRemove))
    {
      transaction.cancel();
      return false;
    }
    selectNodes(map, {intersectionNode});
  }
  else if (!removeNodes(map, toRemove))
  {
    transaction.cancel();
    return false;
  }

  return transaction.commit();
}

bool csgHollow(Map& map)
{
  if (map.vmfScene())
  {
    return nativeCsg(map, NativeCsgOperation::Hollow);
  }
  const auto brushNodes = map.selection().brushes;
  if (brushNodes.empty())
  {
    return false;
  }

  bool didHollowAnything = false;
  auto toAdd = kdl::flat_map<Node*, std::vector<Node*>>{};
  auto toRemove = std::vector<Node*>{};

  for (auto* brushNode : brushNodes)
  {
    const auto& originalBrush = brushNode->brush();

    auto shrunkenBrush = originalBrush;
    shrunkenBrush.expand(map.worldBounds(), -double(map.grid().actualSize()), true)
      | kdl::and_then([&]() {
          didHollowAnything = true;

          return originalBrush.subtract(
                   map.worldNode().mapFormat(),
                   map.worldBounds(),
                   map.currentMaterialName(),
                   shrunkenBrush)
                 | kdl::fold | kdl::transform([&](auto fragments) {
                     auto fragmentNodes =
                       fragments | kdl::views::as_rvalue
                       | std::views::transform([](auto&& b) {
                           return new BrushNode{std::forward<decltype(b)>(b)};
                         })
                       | kdl::ranges::to<std::vector>();

                     auto& toAddForParent = toAdd[brushNode->parent()];
                     kdl::vec_append(toAddForParent, fragmentNodes);
                     toRemove.push_back(brushNode);
                   });
        })
      | kdl::transform_error(
        [&](const auto& e) { map.logger().error() << "Could not hollow brush: " << e; });
  }

  if (!didHollowAnything)
  {
    return false;
  }

  auto transaction = Transaction{map, "CSG Hollow"};
  deselectAll(map);
  const auto added = addNodes(map, toAdd);
  if (added.empty())
  {
    transaction.cancel();
    return false;
  }
  if (!removeNodes(map, toRemove))
  {
    transaction.cancel();
    return false;
  }
  selectNodes(map, added);

  return transaction.commit();
}

bool extrudeBrushes(
  Map& map, const std::vector<vm::polygon3d>& faces, const vm::vec3d& delta)
{
  const auto nodes = map.selection().nodes;
  return applyAndSwap(
    map,
    "Resize Brushes",
    nodes,
    collectContainingGroups(nodes),
    kdl::overload(
      [](Layer&) { return true; },
      [](Group&) { return true; },
      [](Entity&) { return true; },
      [&](Brush& brush) {
        const auto faceIndex = brush.findFace(faces);
        if (!faceIndex)
        {
          // we allow resizing only some of the brushes
          return true;
        }

        return brush.moveBoundary(
                 map.worldBounds(),
                 *faceIndex,
                 delta,
                 map.editorContext().alignmentLock())
               | kdl::transform(
                 [&]() { return map.worldBounds().contains(brush.bounds()); })
               | kdl::transform_error([&](auto e) {
                   map.logger().error() << "Could not resize brush: " << e.msg;
                   return false;
                 })
               | kdl::value();
      },
      [](BezierPatch&) { return true; }));
}

} // namespace tb::mdl

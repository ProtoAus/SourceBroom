/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "mdl/NativeCsg.h"

#include "base/Logger.h"
#include "base/Uuid.h"
#include "mdl/AddRemoveNodesCommand.h"
#include "mdl/BrushBuilder.h"
#include "mdl/BrushFace.h"
#include "mdl/BrushNode.h"
#include "mdl/EditorContext.h"
#include "mdl/EntityNode.h"
#include "mdl/GameConfig.h"
#include "mdl/GameInfo.h"
#include "mdl/Grid.h"
#include "mdl/GroupNode.h"
#include "mdl/Map.h"
#include "mdl/Map_Groups.h"
#include "mdl/ModelUtils.h"
#include "mdl/NodeContents.h"
#include "mdl/Polyhedron3.h"
#include "mdl/SelectionCommand.h"
#include "mdl/Transaction.h"
#include "mdl/UndoableCommand.h"
#include "mdl/VmfScene.h"
#include "mdl/WorldNode.h"

#include "kd/flat_map.h"

#include <algorithm>
#include <memory>
#include <set>
#include <stdexcept>
#include <utility>
#include <vector>

namespace tb::mdl
{
namespace
{
using ParentMap = kdl::flat_map<Node*, std::vector<Node*>>;

bool sameBrush(const Brush& left, const Brush& right)
{
  if (left.faceCount() != right.faceCount())
  {
    return false;
  }
  for (size_t i = 0; i < left.faceCount(); ++i)
  {
    const auto& a = left.face(i);
    const auto& b = right.face(i);
    if (
      a.lineNumber() != b.lineNumber() || a.points() != b.points()
      || a.materialName() != b.materialName() || a.uvAttributes() != b.uvAttributes()
      || a.surfaceAttributes() != b.surfaceAttributes()
      || a.sourceLightmapScale() != b.sourceLightmapScale()
      || a.takeUvCoordSystemSnapshot() != b.takeUvCoordSystemSnapshot()
      || a.preservesPlanePrecision() != b.preservesPlanePrecision()
      || a.sourceDisplacement() || b.sourceDisplacement())
    {
      return false;
    }
  }
  return true;
}

// Reuse the native lifecycle commands (including scoped parking/activation
// witnesses) but account for one modification and expose one history entry.
class NativeCsgCommand : public UndoableCommand
{
  VmfScene* m_scene = nullptr;
  std::vector<BrushNode*> m_inputs;
  std::vector<VmfCsgReplacement> m_replacements;
  std::vector<std::pair<BrushNode*, Brush>> m_beforeBrushes;
  std::vector<std::pair<BrushNode*, Brush>> m_afterBrushes;
  std::vector<std::pair<EntityNode*, Entity>> m_entities;
  std::vector<std::pair<GroupNode*, Group>> m_groups;
  std::vector<std::pair<Node*, Node*>> m_inputParents;
  std::vector<std::pair<Node*, Node*>> m_outputParents;
  std::vector<Node*> m_roots;
  std::vector<size_t> m_beforeBindings;
  std::vector<size_t> m_afterBindings;
  std::optional<NativeVisgroupSnapshot> m_beforeMetadata;
  std::optional<NativeVisgroupSnapshot> m_afterMetadata;
  std::unique_ptr<AddRemoveNodesCommand> m_add;
  std::unique_ptr<AddRemoveNodesCommand> m_remove;
  std::unique_ptr<SelectionCommand> m_deselect;
  std::unique_ptr<SelectionCommand> m_select;
  bool m_registered = false;
  bool m_keepInputs = false;

  void validateData() const
  {
    for (const auto& [node, brush] : m_beforeBrushes)
    {
      if (!sameBrush(node->brush(), brush))
      {
        throw std::invalid_argument{"native CSG original brush changed"};
      }
    }
    for (const auto& [node, entity] : m_entities)
    {
      if (node->entity().properties() != entity.properties())
      {
        throw std::invalid_argument{"native CSG entity owner changed"};
      }
    }
    for (const auto& [node, group] : m_groups)
    {
      if (node->group() != group)
      {
        throw std::invalid_argument{"native CSG group contents changed"};
      }
    }
    if (m_registered)
    {
      for (const auto& [node, brush] : m_afterBrushes)
      {
        if (!sameBrush(node->brush(), brush))
        {
          throw std::invalid_argument{"native CSG replacement brush changed"};
        }
      }
    }
  }
  static void requireRollback(const bool success)
  {
    if (!success)
    {
      throw std::runtime_error{
        "native CSG rollback could not restore its admitted owners"};
    }
  }

public:
  NativeCsgCommand(
    std::string name,
    std::vector<BrushNode*> inputs,
    std::vector<std::unique_ptr<BrushNode>> owners,
    std::vector<VmfCsgReplacement> replacements,
    std::vector<Node*> roots,
    const bool keepInputs = false)
    : UndoableCommand{std::move(name), true}
    , m_inputs{std::move(inputs)}
    , m_replacements{std::move(replacements)}
    , m_roots{std::move(roots)}
    , m_deselect{SelectionCommand::deselectAll()}
    , m_keepInputs{keepInputs}
  {
    auto toAdd = ParentMap{};
    auto selected = std::vector<Node*>{};
    for (const auto& replacement : m_replacements)
    {
      auto* parent = replacement.source->parent();
      toAdd[parent].push_back(replacement.output);
      m_outputParents.emplace_back(replacement.output, parent);
      m_afterBrushes.emplace_back(replacement.output, replacement.output->brush());
      selected.push_back(replacement.output);
    }
    for (auto* input : m_inputs)
    {
      m_beforeBrushes.emplace_back(input, input->brush());
      m_inputParents.emplace_back(input, input->parent());
      m_beforeBindings.push_back(input->lineNumber());
    }
    // Retained entity parents matter too: class/origin/property changes outside
    // the command must not silently change the meaning of historical geometry.
    auto captured = std::set<Node*>{};
    const auto capture = [&](auto&& self, Node& node) -> void {
      if (!captured.insert(&node).second)
      {
        return;
      }
      if (auto* entity = dynamic_cast<EntityNode*>(&node))
      {
        m_entities.emplace_back(entity, entity->entity());
      }
      if (auto* group = dynamic_cast<GroupNode*>(&node))
      {
        m_groups.emplace_back(group, group->group());
      }
      for (auto* child : node.children())
      {
        self(self, *child);
      }
    };
    auto toRemove = ParentMap{};
    for (auto* root : m_roots)
    {
      toRemove[root->parent()].push_back(root);
      capture(capture, *root);
    }
    for (auto* input : m_inputs)
    {
      if (
        auto* entity = dynamic_cast<EntityNode*>(input->parent());
        entity && captured.insert(entity).second)
      {
        m_entities.emplace_back(entity, entity->entity());
      }
    }
    if (m_keepInputs)
    {
      // Additive extrusion retains source owners. Capture their group/entity data
      // without recursively snapshotting unrelated siblings or the whole world.
      for (auto* input : m_inputs)
      {
        for (auto* owner = input->parent(); owner; owner = owner->parent())
        {
          if (!captured.insert(owner).second)
            continue;
          if (auto* entity = dynamic_cast<EntityNode*>(owner))
            m_entities.emplace_back(entity, entity->entity());
          if (auto* group = dynamic_cast<GroupNode*>(owner))
            m_groups.emplace_back(group, group->group());
        }
      }
    }
    if (!selected.empty())
    {
      m_select = SelectionCommand::select(std::move(selected));
      m_add = AddRemoveNodesCommand::add(toAdd, false);
      // The child now owns every detached output, even if later setup throws.
      for (auto& owner : owners)
      {
        owner.release();
      }
    }
    if (!m_keepInputs)
      m_remove = AddRemoveNodesCommand::remove(toRemove, false);
    m_afterBindings.resize(
      m_replacements.size() + (m_keepInputs ? m_beforeBindings.size() : 0));
    if (m_keepInputs)
      std::ranges::copy(
        m_beforeBindings,
        m_afterBindings.begin() + std::ptrdiff_t(m_replacements.size()));
  }

  bool canRetryFailedRedo() const override { return true; }
  bool canRetryFailedUndo() const override { return true; }

private:
  bool doPerformDo(Map& map) override
  {
    try
    {
      auto* scene = map.vmfScene();
      if (!scene || (m_registered && scene != m_scene))
      {
        throw std::invalid_argument{"native CSG replay scene changed"};
      }
      validateData();
      for (const auto& [node, parent] : m_inputParents)
      {
        if (node->parent() != parent)
        {
          throw std::invalid_argument{"native CSG input ownership changed"};
        }
      }
      scene->validateCsgInputs(m_inputs, map.worldBounds());
      if (!m_keepInputs)
        scene->validateRemoval(m_roots);
      if (!m_registered)
      {
        m_beforeMetadata = scene->visgroups();
        scene->registerCsgReplacements(m_inputs, m_replacements, map.worldBounds());
        for (size_t i = 0; i < m_afterBrushes.size(); ++i)
        {
          auto& [node, expected] = m_afterBrushes[i];
          for (size_t j = 0; j < expected.faceCount(); ++j)
          {
            expected.face(j).setFilePosition(node->brush().face(j).lineNumber(), 1);
            expected.face(j).setSourceLightmapScale(
              node->brush().face(j).sourceLightmapScale());
          }
          m_afterBindings[i] = node->lineNumber();
        }
        m_scene = scene;
        m_registered = true;
      }
      else
      {
        scene->validateVisgroupReplay(*m_beforeMetadata, m_beforeBindings);
      }
    }
    catch (const std::exception& e)
    {
      map.logger().error() << "Native VMF CSG admission refused: " << e.what();
      return false;
    }
    if (!m_deselect->performDo(map))
    {
      return false;
    }
    if (m_add && !m_add->performDo(map))
    {
      requireRollback(m_deselect->performUndo(map));
      return false;
    }
    if (m_remove && !m_remove->performDo(map))
    {
      if (m_add)
      {
        requireRollback(m_add->performUndo(map));
      }
      requireRollback(m_deselect->performUndo(map));
      return false;
    }
    if (!m_afterMetadata)
    {
      m_afterMetadata = m_scene->visgroups();
    }
    if (m_select)
    {
      requireRollback(m_select->performDo(map));
    }
    return true;
  }

  bool doPerformUndo(Map& map) override
  {
    try
    {
      if (!m_registered || map.vmfScene() != m_scene || !m_afterMetadata)
      {
        throw std::invalid_argument{"native CSG undo scene changed"};
      }
      validateData();
      if (m_keepInputs)
      {
        for (const auto& [node, parent] : m_inputParents)
          if (node->parent() != parent)
            throw std::invalid_argument{"native extrusion input ownership changed"};
        m_scene->validateCsgInputs(m_inputs, map.worldBounds());
      }
      m_scene->validateVisgroupReplay(*m_afterMetadata, m_afterBindings);
      for (const auto& [node, parent] : m_outputParents)
      {
        if (node->parent() != parent)
        {
          throw std::invalid_argument{"native CSG replacement ownership changed"};
        }
        m_scene->validateContents(
          *node, NodeContents{static_cast<BrushNode*>(node)->brush()}, map.worldBounds());
      }
    }
    catch (const std::exception& e)
    {
      map.logger().error() << "Native VMF CSG undo refused: " << e.what();
      return false;
    }
    if (m_select)
    {
      requireRollback(m_select->performUndo(map));
    }
    if (m_remove && !m_remove->performUndo(map))
    {
      if (m_select)
      {
        requireRollback(m_select->performDo(map));
      }
      return false;
    }
    if (m_add && !m_add->performUndo(map))
    {
      if (m_remove)
        requireRollback(m_remove->performDo(map));
      if (m_select)
      {
        requireRollback(m_select->performDo(map));
      }
      return false;
    }
    requireRollback(m_deselect->performUndo(map));
    return true;
  }
};

std::vector<size_t> faceSources(
  const BrushFace& face,
  const Brush& source,
  const std::vector<const Brush*>& origins,
  const NativeCsgOperation operation)
{
  // Difference/intersection producers retain a literal admitted input binding.
  // Do not rediscover that identity from numerically reconstructed face planes.
  if (face.lineNumber())
  {
    for (const auto* origin : origins)
    {
      if (std::ranges::any_of(origin->faces(), [&](const auto& other) {
            return other.lineNumber() == face.lineNumber();
          }))
      {
        return {face.lineNumber()};
      }
    }
    throw std::invalid_argument{
      "native CSG producer returned a foreign input-side binding"};
  }
  auto candidates = std::vector<size_t>{};
  auto materialCandidates = std::vector<size_t>{};
  auto exactCandidates = std::vector<size_t>{};
  for (const auto* origin : origins)
  {
    for (const auto& other : origin->faces())
    {
      if (
        vm::is_equal(face.boundary(), other.boundary(), 1e-8)
        || vm::is_equal(face.boundary(), other.boundary().flip(), 1e-8))
      {
        candidates.push_back(other.lineNumber());
        if (face.materialName() == other.materialName())
        {
          materialCandidates.push_back(other.lineNumber());
          if (
            face.uvAttributes() == other.uvAttributes()
            && face.takeUvCoordSystemSnapshot() == other.takeUvCoordSystemSnapshot())
          {
            exactCandidates.push_back(other.lineNumber());
          }
        }
      }
    }
  }
  if (
    operation == NativeCsgOperation::Subtract || operation == NativeCsgOperation::Hollow)
  {
    const auto exterior = std::ranges::find_if(source.faces(), [&](const auto& other) {
      return vm::is_equal(face.boundary(), other.boundary(), 1e-8);
    });
    if (exterior != source.faces().end())
    {
      return {exterior->lineNumber()};
    }
  }
  if (!exactCandidates.empty())
  {
    return exactCandidates;
  }
  return materialCandidates.empty() ? candidates : materialCandidates;
}

std::vector<Brush> subtractBounded(
  Map& map, const Brush& source, const std::vector<const Brush*>& cutters)
{
  auto fragments = std::vector<Brush>{source};
  for (const auto* cutter : cutters)
  {
    auto next = std::vector<Brush>{};
    for (const auto& fragment : fragments)
    {
      if (next.size() >= VmfScene::MaxCsgOutputs)
      {
        throw std::invalid_argument{"native CSG intermediate fragment budget exhausted"};
      }
      if (!fragment.bounds().intersects(cutter->bounds()))
      {
        next.push_back(fragment);
        continue;
      }
      // A single convex cut can contribute at most one fragment per cutter
      // face. Refuse before materializing an unbounded intermediate batch.
      if (cutter->faceCount() > VmfScene::MaxCsgOutputs - next.size())
      {
        throw std::invalid_argument{
          "native CSG fragment budget exhausted; use a smaller operation"};
      }
      for (auto& part : fragment.subtract(
             map.worldNode().mapFormat(),
             map.worldBounds(),
             map.currentMaterialName(),
             *cutter))
      {
        if (!part.is_success())
        {
          throw std::invalid_argument{"native CSG produced an invalid fragment"};
        }
        next.push_back(std::move(part).value());
      }
    }
    fragments = std::move(next);
  }
  return fragments;
}

std::vector<Node*> removalRoots(
  const std::vector<BrushNode*>& inputs,
  const std::vector<VmfCsgReplacement>& replacements)
{
  auto removed = std::set<Node*>{inputs.begin(), inputs.end()};
  bool changed = true;
  while (changed)
  {
    changed = false;
    auto parents = std::set<Node*>{};
    for (auto* node : removed)
    {
      if (auto* parent = node->parent(); parent && parent->removeIfEmpty())
      {
        parents.insert(parent);
      }
    }
    for (auto* parent : parents)
    {
      const auto hasOutput =
        std::ranges::any_of(replacements, [parent](const auto& replacement) {
          return replacement.source->parent() == parent;
        });
      if (!hasOutput && std::ranges::all_of(parent->children(), [&](auto* child) {
            return removed.contains(child);
          }))
      {
        changed |= removed.insert(parent).second;
      }
    }
  }
  auto result = std::vector<Node*>{};
  for (auto* node : removed)
  {
    if (!removed.contains(node->parent()))
    {
      result.push_back(node);
    }
  }
  return result;
}
} // namespace

std::vector<BrushNode*> nativeExtrudeBrushesOutward(
  Map& map, std::vector<std::pair<BrushNode*, Brush>> candidates)
{
  auto* scene = map.vmfScene();
  if (!scene || candidates.empty() || candidates.size() > VmfScene::MaxCsgInputs)
    return {};
  try
  {
    auto inputs = std::vector<BrushNode*>{};
    for (const auto& [source, brush] : candidates)
      inputs.push_back(source);
    scene->validateCsgInputs(inputs, map.worldBounds());
    auto owners = std::vector<std::unique_ptr<BrushNode>>{};
    auto replacements = std::vector<VmfCsgReplacement>{};
    auto outputs = std::vector<BrushNode*>{};
    for (auto& [source, brush] : candidates)
    {
      auto attribution = std::vector<std::vector<size_t>>{};
      for (const auto& face : brush.faces())
      {
        if (
          !face.lineNumber()
          || std::ranges::none_of(source->brush().faces(), [&](const auto& original) {
               return original.lineNumber() == face.lineNumber();
             }))
          throw std::invalid_argument{
            "native extrusion face lacks literal source provenance"};
        attribution.push_back({face.lineNumber()});
      }
      auto output = std::unique_ptr<BrushNode>{
        static_cast<BrushNode*>(source->clone(map.worldBounds()))};
      output->setBrush(std::move(brush));
      output->setLinkId(generateUuid());
      replacements.push_back({source, output.get(), std::move(attribution)});
      outputs.push_back(output.get());
      owners.push_back(std::move(output));
    }
    auto command = std::make_unique<NativeCsgCommand>(
      "Extrude Brushes",
      std::move(inputs),
      std::move(owners),
      std::move(replacements),
      std::vector<Node*>{},
      true);
    if (!map.executeAndStore(std::move(command)))
      return {};
    return outputs;
  }
  catch (const std::exception& e)
  {
    map.logger().error() << "Native VMF outward extrusion refused: " << e.what();
    return {};
  }
}

bool nativeCsg(Map& map, const NativeCsgOperation operation)
{
  auto* scene = map.vmfScene();
  if (!scene || !map.selection().hasOnlyBrushes())
  {
    return false;
  }
  try
  {
    const auto selected = map.selection().brushes;
    if (selected.empty()
        || ((operation == NativeCsgOperation::Merge || operation == NativeCsgOperation::Intersect)
          && selected.size() < 2))
    {
      return false;
    }
    auto inputs = selected;
    auto targets = selected;
    if (operation == NativeCsgOperation::Subtract)
    {
      targets.clear();
      for (auto* node : collectTouchingNodes({&map.worldNode()}, selected))
      {
        if (
          auto* brush = dynamic_cast<BrushNode*>(node);
          brush && std::ranges::find(selected, brush) == selected.end()
          && map.editorContext().selectable(*brush))
        {
          targets.push_back(brush);
          inputs.push_back(brush);
        }
      }
    }
    scene->validateCsgInputs(inputs, map.worldBounds());
    if (
      operation == NativeCsgOperation::Merge
      || operation == NativeCsgOperation::Intersect)
    {
      if (!std::ranges::all_of(selected, [&](const auto* node) {
            return node->parent() == selected.front()->parent();
          }))
      {
        throw std::invalid_argument{
          "native CSG merge/intersection requires one common parent"};
      }
    }
    auto owners = std::vector<std::unique_ptr<BrushNode>>{};
    auto replacements = std::vector<VmfCsgReplacement>{};
    const auto append =
      [&](BrushNode& source, Brush brush, const std::vector<const Brush*>& origins) {
        if (owners.size() >= VmfScene::MaxCsgOutputs)
        {
          throw std::invalid_argument{"native CSG output budget exhausted"};
        }
        auto output = std::unique_ptr<BrushNode>{
          static_cast<BrushNode*>(source.clone(map.worldBounds()))};
        output->setBrush(std::move(brush));
        output->setLinkId(generateUuid());
        auto attribution = std::vector<std::vector<size_t>>{};
        for (const auto& face : output->brush().faces())
        {
          auto candidates = faceSources(face, source.brush(), origins, operation);
          if (operation != NativeCsgOperation::Merge && candidates.empty())
          {
            throw std::invalid_argument{
              "native CSG cut face lacks proved input-plane lighting attribution"};
          }
          attribution.push_back(std::move(candidates));
        }
        replacements.push_back({&source, output.get(), std::move(attribution)});
        owners.push_back(std::move(output));
      };
    const auto origins = [&]() {
      auto result = std::vector<const Brush*>{};
      for (const auto* input : inputs)
      {
        result.push_back(&input->brush());
      }
      return result;
    }();
    std::string name;
    if (operation == NativeCsgOperation::Merge)
    {
      name = "CSG Convex Merge";
      auto points = std::vector<vm::vec3d>{};
      for (const auto* input : selected)
      {
        const auto vertices = input->brush().vertexPositions();
        points.insert(points.end(), vertices.begin(), vertices.end());
      }
      const auto hull = Polyhedron3{std::move(points)};
      if (!hull.polyhedron() || !hull.closed())
      {
        throw std::invalid_argument{"native CSG could not create a closed convex hull"};
      }
      const auto builder = BrushBuilder{
        map.worldNode().mapFormat(),
        map.worldBounds(),
        map.gameInfo().gameConfig.faceAttribsConfig.defaultUvAttributes,
        map.gameInfo().gameConfig.faceAttribsConfig.defaultSurfaceAttributes};
      // Don't pass the origins: with their plane points, merging a hollowed brush
      // restores the exact original planes, and the save check then refuses its cached
      // polygons.
      auto result = builder.createBrush(hull, map.currentMaterialName());
      if (!result.is_success())
      {
        throw std::invalid_argument{"native CSG could not create the merged brush"};
      }
      auto brush = std::move(result).value();
      brush.cloneFaceAttributesFrom(origins);
      append(*selected.front(), std::move(brush), origins);
    }
    else if (operation == NativeCsgOperation::Intersect)
    {
      name = "CSG Intersect";
      auto brush = selected.front()->brush();
      bool empty = false;
      for (size_t i = 1; i < selected.size(); ++i)
      {
        const auto volume = Polyhedron3{brush.vertexPositions()}.intersect(
          Polyhedron3{selected[i]->brush().vertexPositions()});
        if (!volume.polyhedron())
        {
          empty = true;
          break;
        }
        if (
          !volume.closed()
          || !brush.intersect(map.worldBounds(), selected[i]->brush()).is_success())
        {
          throw std::invalid_argument{
            "native CSG could not reconstruct a nonempty intersection"};
        }
      }
      if (!empty)
      {
        append(*selected.front(), std::move(brush), origins);
      }
    }
    else if (operation == NativeCsgOperation::Hollow)
    {
      name = "CSG Hollow";
      for (auto* input : selected)
      {
        auto inner = input->brush();
        if (!inner.expand(map.worldBounds(), -double(map.grid().actualSize()), true)
               .is_success())
        {
          throw std::invalid_argument{
            "native CSG hollow would collapse a selected brush; use a smaller grid"};
        }
        const auto shellOrigins = std::vector<const Brush*>{&input->brush(), &inner};
        for (auto& part : subtractBounded(map, input->brush(), {&inner}))
        {
          append(*input, std::move(part), shellOrigins);
        }
      }
    }
    else
    {
      name = "CSG Subtract";
      auto cutters = std::vector<const Brush*>{};
      for (const auto* input : selected)
      {
        cutters.push_back(&input->brush());
      }
      for (auto* target : targets)
      {
        auto targetOrigins = cutters;
        targetOrigins.insert(targetOrigins.begin(), &target->brush());
        for (auto& part : subtractBounded(map, target->brush(), cutters))
        {
          append(*target, std::move(part), targetOrigins);
        }
      }
    }
    auto roots = removalRoots(inputs, replacements);
    scene->validateRemoval(roots);
    auto command = std::make_unique<NativeCsgCommand>(
      name, inputs, std::move(owners), std::move(replacements), roots);
    auto transaction = Transaction{map, name};
    while (auto* group = map.editorContext().currentGroup())
    {
      if (std::ranges::none_of(roots, [group](const auto* root) {
            return root == group || root->isAncestorOf(*group);
          }))
      {
        break;
      }
      closeGroup(map);
    }
    if (!map.executeAndStore(std::move(command)))
    {
      transaction.cancel();
      return false;
    }
    return transaction.commit();
  }
  catch (const std::exception& e)
  {
    map.logger().error() << "Native VMF CSG refused: " << e.what();
    return false;
  }
}
} // namespace tb::mdl

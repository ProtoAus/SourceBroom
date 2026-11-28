/*
 Copyright (C) 2010 Kristian Duske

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

#include "mdl/SwapNodeContentsCommand.h"

#include "base/Logger.h"
#include "base/Notifier.h"
#include "mdl/BrushFace.h"
#include "mdl/CommandProcessor.h"
#include "mdl/EditorContext.h"
#include "mdl/GameInfo.h"
#include "mdl/LayerNode.h"
#include "mdl/Map.h"
#include "mdl/Map_Assets.h"
#include "mdl/Map_World.h"
#include "mdl/Node.h"
#include "mdl/NodeQueries.h"
#include "mdl/SwapNodeContentsUtils.h"
#include "mdl/VmfScene.h"

#include "kd/ranges/to.h"

#include <ranges>
#include <stdexcept>

namespace tb::mdl
{
namespace
{

auto notifySpecialWorldProperties(
  const std::vector<std::pair<Node*, NodeContents>>& nodesToSwap)
{
  for (const auto& [node, contents] : nodesToSwap)
  {
    if (const auto* worldNode = dynamic_cast<const WorldNode*>(node))
    {
      const auto& oldEntity = worldNode->entity();
      const auto& newEntity = std::get<Entity>(contents.get());

      const auto* oldWads = oldEntity.property(EntityPropertyKeys::Wad);
      const auto* newWads = newEntity.property(EntityPropertyKeys::Wad);

      const bool notifyWadsChange =
        (oldWads == nullptr) != (newWads == nullptr)
        || (oldWads != nullptr && newWads != nullptr && *oldWads != *newWads);

      const auto oldEntityDefinitionSpec = entityDefinitionFile(oldEntity);
      const auto newEntityDefinitionSpec = entityDefinitionFile(newEntity);
      const bool notifyEntityDefinitionsChange =
        oldEntityDefinitionSpec != newEntityDefinitionSpec;

      const auto oldMods = enabledMods(oldEntity);
      const auto newMods = enabledMods(newEntity);
      const bool notifyModsChange = oldMods != newMods;

      return std::tuple{
        notifyWadsChange, notifyEntityDefinitionsChange, notifyModsChange};
    }
  }

  return std::tuple{false, false, false};
}

} // namespace

void swapNodeContentsAndNotify(
  std::vector<std::pair<Node*, NodeContents>>& nodesToSwap, Map& map, bool* swapStarted)
{
  const auto nodes = nodesToSwap | std::views::keys | kdl::ranges::to<std::vector>();

  auto notifyNodes =
    NotifyBeforeAndAfter{map.nodesWillChangeNotifier, map.nodesDidChangeNotifier, nodes};

  const auto [notifyWadsChange, notifyEntityDefinitionsChange, notifyModsChange] =
    notifySpecialWorldProperties(nodesToSwap);
  auto notifyWads = NotifyBeforeAndAfter{
    notifyWadsChange,
    map.materialCollectionsWillChangeNotifier,
    map.materialCollectionsDidChangeNotifier};
  auto notifyEntityDefinitions = NotifyBeforeAndAfter{
    notifyEntityDefinitionsChange,
    map.entityDefinitionsWillChangeNotifier,
    map.entityDefinitionsDidChangeNotifier};
  auto notifyMods = NotifyBeforeAndAfter{
    notifyModsChange, map.modsWillChangeNotifier, map.modsDidChangeNotifier};

  for (auto& pair : nodesToSwap)
  {
    if (swapStarted)
      *swapStarted = true;
    auto* node = pair.first;
    auto& contents = pair.second.get();

    pair.second = node->accept(
      kdl::overload(
        [&](WorldNode& worldNode) {
          return NodeContents{worldNode.setEntity(std::get<Entity>(std::move(contents)))};
        },
        [&](LayerNode& layerNode) {
          return NodeContents(layerNode.setLayer(std::get<Layer>(std::move(contents))));
        },
        [&](GroupNode& groupNode) {
          return NodeContents{groupNode.setGroup(std::get<Group>(std::move(contents)))};
        },
        [&](EntityNode& entityNode) {
          return NodeContents{
            entityNode.setEntity(std::get<Entity>(std::move(contents)))};
        },
        [&](BrushNode& brushNode) {
          return NodeContents{brushNode.setBrush(std::get<Brush>(std::move(contents)))};
        },
        [&](PatchNode& patchNode) {
          return NodeContents{
            patchNode.setPatch(std::get<BezierPatch>(std::move(contents)))};
        }));
  }
}

void swapNodeContentsAndNotify(
  std::vector<std::pair<Node*, NodeContents>>& nodesToSwap, Map& map)
{
  swapNodeContentsAndNotify(nodesToSwap, map, nullptr);
}

SwapNodeContentsCommand::SwapNodeContentsCommand(
  std::string name,
  std::vector<std::pair<Node*, NodeContents>> nodes,
  const bool nativeClip,
  const bool collatable,
  const bool nativeBrushEdit,
  const std::optional<std::pair<size_t, size_t>> displacementCreation)
  : UpdateLinkedGroupsCommandBase{std::move(name), true}
  , m_nodes{std::move(nodes)}
  , m_displacementCreation{displacementCreation}
  , m_nativeClip{nativeClip}
  , m_collatable{collatable}
  , m_nativeBrushEdit{nativeBrushEdit}
{
}

SwapNodeContentsCommand::~SwapNodeContentsCommand() = default;

bool SwapNodeContentsCommand::performDo(Map& map)
{
  m_retryableClipRefusal = false;
  const auto native = map.vmfScene() != nullptr;
  const auto outerTransactionId = map.commandProcessor().outerLongRunningTransactionId();
  const auto success = UpdateLinkedGroupsCommandBase::performDo(map);
  if (success && native && !m_nativeScopeCaptured)
  {
    m_nativeOuterTransactionId = outerTransactionId;
    m_nativeScopeCaptured = true;
  }
  return success;
}

bool SwapNodeContentsCommand::canRetryFailedRedo() const
{
  return ((m_nativeClip && m_clipRegistered)
          || (m_nativeBrushEdit && m_brushEditRegistered))
         && m_retryableClipRefusal;
}

bool SwapNodeContentsCommand::doPerformDo(Map& map)
{
  const auto firstCreation = m_displacementCreation && !m_displacementCreationRegistered;
  if (auto* scene = map.vmfScene())
  {
    try
    {
      if (m_nativeClip || m_nativeBrushEdit)
      {
        for (const auto& [node, contents] : m_nodes)
        {
          if (!node || !map.editorContext().visible(*node))
          {
            throw std::invalid_argument{"native clip target is not visible"};
          }
        }
      }
      if (m_displacementCreation && !m_displacementCreationRegistered)
      {
        if (
          m_nodes.size() != 1 || !m_nodes.front().first
          || !map.editorContext().visible(*m_nodes.front().first)
          || !map.editorContext().editable(*m_nodes.front().first))
          throw std::invalid_argument{"creation target is not visible/editable"};
        scene->registerDisplacementCreation(
          m_nodes,
          m_displacementCreation->first,
          m_displacementCreation->second,
          map.worldBounds());
        m_displacementCreationRegistered = true;
      }
      else if (m_nativeClip && !m_clipRegistered)
      {
        scene->registerClips(m_nodes, map.worldBounds());
        m_clipRegistered = true;
      }
      else if (m_nativeBrushEdit && !m_brushEditRegistered)
      {
        scene->registerBrushEdits(m_nodes, map.worldBounds());
        m_brushEditRegistered = true;
      }
      else
      {
        for (const auto& [node, contents] : m_nodes)
        {
          if (m_nativeBrushEdit)
          {
            scene->validateBrushEditContents(*node, contents, map.worldBounds());
          }
          else if (m_nativeClip)
          {
            scene->validateClipContents(*node, contents, map.worldBounds());
          }
          else
          {
            scene->validateContents(*node, contents, map.worldBounds());
          }
        }
      }
    }
    catch (const std::exception& e)
    {
      // Only this pre-swap validation refusal certifies unchanged replay contents.
      m_retryableClipRefusal = (m_nativeClip && m_clipRegistered)
                               || (m_nativeBrushEdit && m_brushEditRegistered);
      map.logger().error() << "Native VMF content edit refused: " << e.what();
      return false;
    }
  }
  auto createdMesh = std::shared_ptr<const SourceDisplacement>{};
  if (firstCreation && m_displacementCreationRegistered)
    for (const auto& face : std::get<Brush>(m_nodes.front().second.get()).faces())
      if (face.lineNumber() == m_displacementCreation->first)
        createdMesh = face.sourceDisplacement();
  auto swapStarted = false;
  try
  {
    swapNodeContentsAndNotify(m_nodes, map, &swapStarted);
  }
  catch (...)
  {
    if (
      createdMesh && !swapStarted
      && map.vmfScene()->discardUnexecutedDisplacementCreation(
        m_nodes.front().first, m_displacementCreation->first, *createdMesh))
      m_displacementCreationRegistered = false;
    throw; // Never reinterpret a notifier/allocator exception as normal refusal.
  }
  return true;
}

bool SwapNodeContentsCommand::doPerformUndo(Map& map)
{
  swapNodeContentsAndNotify(m_nodes, map);
  return true;
}

bool SwapNodeContentsCommand::doCollateWith(UndoableCommand& command)
{
  if (m_nativeClip || m_displacementCreation || !m_collatable)
  {
    return false;
  }
  if (auto* other = dynamic_cast<SwapNodeContentsCommand*>(&command))
  {
    if (
      other->m_nativeClip || other->m_displacementCreation || !other->m_collatable
      || m_nativeBrushEdit != other->m_nativeBrushEdit
      || m_nativeScopeCaptured != other->m_nativeScopeCaptured
      || m_nativeOuterTransactionId != other->m_nativeOuterTransactionId)
    {
      return false;
    }
    auto myNodes = m_nodes | std::views::keys | kdl::ranges::to<std::vector>();
    auto theirNodes = other->m_nodes | std::views::keys | kdl::ranges::to<std::vector>();

    std::ranges::sort(myNodes);
    std::ranges::sort(theirNodes);

    return myNodes == theirNodes;
  }

  return false;
}

} // namespace tb::mdl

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

#include "mdl/Map_Nodes.h"

#include "base/Logger.h"
#include "base/Uuid.h"
#include "mdl/AddRemoveNodesCommand.h"
#include "mdl/BrushNode.h"
#include "mdl/CommandProcessor.h"
#include "mdl/EditorContext.h"
#include "mdl/EntityModelManager.h"
#include "mdl/EntityNode.h"
#include "mdl/GroupNode.h"
#include "mdl/LayerNode.h"
#include "mdl/LinkedGroupUtils.h"
#include "mdl/Map.h"
#include "mdl/Map_Groups.h"
#include "mdl/Map_NodeLocking.h"
#include "mdl/Map_NodeVisibility.h"
#include "mdl/Map_Selection.h"
#include "mdl/ModelUtils.h"
#include "mdl/Node.h"
#include "mdl/NodeQueries.h"
#include "mdl/PatchNode.h"
#include "mdl/ReparentNodesCommand.h"
#include "mdl/SetLinkIdsCommand.h"
#include "mdl/SwapNodeContentsCommand.h"
#include "mdl/Tag.h"
#include "mdl/TagManager.h"
#include "mdl/Transaction.h"
#include "mdl/VisualEffect.h"
#include "mdl/VmfScene.h"
#include "mdl/WorldNode.h"

#include "kd/contracts.h"
#include "kd/flat_map.h"
#include "kd/overload.h"
#include "kd/ranges/concat_view.h"
#include "kd/ranges/to.h"
#include "kd/string_format.h"

#include <algorithm>
#include <optional>
#include <ranges>
#include <set>

namespace tb::mdl
{
namespace
{
std::vector<GroupNode*> collectGroupsOrContainers(const std::vector<Node*>& nodes)
{
  auto result = std::vector<GroupNode*>{};
  Node::visitAll(
    nodes,
    kdl::overload(
      [](const WorldNode&) {},
      [](const LayerNode&) {},
      [&](GroupNode& groupNode) { result.push_back(&groupNode); },
      [&](EntityNode& entityNode) {
        if (auto* containingGroup = entityNode.containingGroup())
        {
          result.push_back(containingGroup);
        }
      },
      [&](BrushNode& brushNode) {
        if (auto* containingGroup = brushNode.containingGroup())
        {
          result.push_back(containingGroup);
        }
      },
      [&](PatchNode& patchNode) {
        if (auto* containingGroup = patchNode.containingGroup())
        {
          result.push_back(containingGroup);
        }
      }));
  return kdl::vec_sort_and_remove_duplicates(std::move(result));
}

void copyAndSetLinkIds(
  const kdl::flat_map<Node*, std::vector<Node*>>& nodesToAdd,
  WorldNode& worldNode,
  Logger& logger)
{
  const auto errors = copyAndSetLinkIdsBeforeAddingNodes(nodesToAdd, worldNode);
  for (const auto& error : errors)
  {
    logger.warn() << "Could not paste linked groups: " + error.msg;
  }
}

/**
 * Returns whether, for UI reasons, duplicating the given node should also cause its
 * parent to be duplicated.
 *
 * Applies when duplicating a brush inside a brush entity.
 */
bool shouldCloneParentWhenCloningNode(const Node* node)
{
  return node->parent()->accept(
    kdl::overload(
      [](const WorldNode&) { return false; },
      [](const LayerNode&) { return false; },
      [](const GroupNode&) { return false; },
      [&](const EntityNode&) { return true; },
      [](const BrushNode&) { return false; },
      [](const PatchNode&) { return false; }));
}

void resetLinkIdsOfNonGroupedNodes(const kdl::flat_map<Node*, std::vector<Node*>>& nodes)
{
  for (const auto& [parent, children] : nodes)
  {
    Node::visitAll(
      children,
      kdl::overload(
        [](const WorldNode&) {},
        [](const LayerNode&) {},
        [](const GroupNode&) {},
        [](auto&& thisLambda, EntityNode& entityNode) {
          entityNode.setLinkId(generateUuid());
          entityNode.visitChildren(thisLambda);
        },
        [](BrushNode& brushNode) { brushNode.setLinkId(generateUuid()); },
        [](PatchNode& patchNode) { patchNode.setLinkId(generateUuid()); }));
  }
}

bool checkReparenting(const kdl::flat_map<Node*, std::vector<Node*>>& nodesToAdd)
{
  for (const auto& [newParent, children] : nodesToAdd)
  {
    if (!newParent->canAddChildren(std::begin(children), std::end(children)))
    {
      return false;
    }
  }
  return true;
}

auto setLinkIdsForReparentingNodes(
  const kdl::flat_map<Node*, std::vector<Node*>>& nodesToReparent)
{
  auto result = std::vector<std::tuple<Node*, std::string>>{};
  for (const auto& [newParent_, nodes] : nodesToReparent)
  {
    Node::visitAll(
      nodes,
      kdl::overload(
        [](const WorldNode&) {},
        [](const LayerNode&) {},
        [](const GroupNode&) {
          // group nodes can keep their ID because they should remain in their link set
        },
        [&, newParent = newParent_](auto&& thisLambda, EntityNode& entityNode) {
          if (newParent->isAncestorOf(*entityNode.parent()))
          {
            result.emplace_back(&entityNode, generateUuid());
            entityNode.visitChildren(thisLambda);
          }
        },
        [&, newParent = newParent_](BrushNode& brushNode) {
          if (newParent->isAncestorOf(*brushNode.parent()))
          {
            result.emplace_back(&brushNode, generateUuid());
          }
        },
        [&, newParent = newParent_](PatchNode& patchNode) {
          if (newParent->isAncestorOf(*patchNode.parent()))
          {
            result.emplace_back(&patchNode, generateUuid());
          }
        }));
  }
  return result;
}

std::vector<Node*> removeImplicitelyRemovedNodes(std::vector<Node*> nodes)
{
  if (nodes.empty())
  {
    return nodes;
  }

  nodes = kdl::vec_sort(std::move(nodes), [](const auto* lhs, const auto* rhs) {
    return lhs->isAncestorOf(*rhs);
  });

  auto result = std::vector<Node*>{};
  result.reserve(nodes.size());
  result.push_back(nodes.front());

  for (size_t i = 1; i < nodes.size(); ++i)
  {
    auto* node = nodes[i];
    if (!node->isDescendantOf(result))
    {
      result.push_back(node);
    }
  }

  return result;
}

void closeRemovedGroups(
  Map& map, const kdl::flat_map<Node*, std::vector<Node*>>& toRemove)
{
  const auto& editorContext = map.editorContext();
  for (const auto& [parent, nodes] : toRemove)
  {
    for (const Node* node : nodes)
    {
      if (node == editorContext.currentGroup())
      {
        closeGroup(map);
        closeRemovedGroups(map, toRemove);
        return;
      }
    }
  }
}

auto collectRemovableParents(const kdl::flat_map<Node*, std::vector<Node*>>& nodes)
{
  auto result = kdl::flat_map<Node*, std::vector<Node*>>{};
  for (const auto& [node, children] : nodes)
  {
    if (node->removeIfEmpty() && !node->hasChildren())
    {
      auto* parent = node->parent();
      contract_assert(parent != nullptr);

      result[parent].push_back(node);
    }
  }
  return result;
}

bool admitNativeRemoval(Map& map, const std::vector<Node*>& nodes)
{
  if (auto* scene = map.vmfScene())
  {
    // Simulate the same complete closure as the command loop, before deselection
    // or child removal makes an opaque empty owner disappear from consideration.
    auto closure = std::set<Node*>{};
    const auto include = [&](auto&& self, Node& node) -> void {
      if (closure.insert(&node).second)
      {
        for (auto* child : node.children())
        {
          self(self, *child);
        }
      }
    };
    for (auto* node : nodes)
    {
      include(include, *node);
    }
    auto changed = true;
    while (changed)
    {
      changed = false;
      for (auto* node : closure)
      {
        auto* parent = node->parent();
        if (
          parent && parent->removeIfEmpty()
          && std::ranges::all_of(
            parent->children(), [&](auto* child) { return closure.contains(child); }))
        {
          changed = closure.insert(parent).second || changed;
        }
      }
    }
    try
    {
      scene->validateRemoval(std::vector<Node*>{closure.begin(), closure.end()});
    }
    catch (const std::exception& e)
    {
      map.logger().error() << "Native VMF removal refused: " << e.what();
      return false;
    }
  }
  return true;
}

bool isGeometryNode(const Node& node)
{
  return node.accept(
    kdl::overload(
      [](const WorldNode&) { return false; },
      [](const LayerNode&) { return false; },
      [](const GroupNode&) { return false; },
      [](const EntityNode&) { return false; },
      [](const BrushNode&) { return true; },
      [](const PatchNode&) { return true; }));
}

bool isStructural(const Map& map, const Node& node)
{
  return node.accept(
    kdl::overload(
      [](const WorldNode&) { return false; },
      [](const LayerNode&) { return false; },
      [](const GroupNode&) { return false; },
      [](const EntityNode&) { return false; },
      [&](const BrushNode& brushNode) {
        return brushNode.entity() == &map.worldNode() && !brushNode.hasAnyTag()
               && !brushNode.anyFaceHasAnyTag();
      },
      [&](const PatchNode& patchNode) {
        return patchNode.entity() == &map.worldNode() && !patchNode.hasAnyTag();
      }));
}

} // namespace

Node& parentForNodes(const Map& map, const std::vector<Node*>& nodes)
{
  if (nodes.empty())
  {
    // No reference nodes, so return either the current group (if open) or current layer
    if (auto* currentGroup = map.editorContext().currentGroup())
    {
      return *currentGroup;
    }

    auto* currentLayer = map.editorContext().currentLayer();
    contract_post(currentLayer != nullptr);

    return *currentLayer;
  }

  if (auto* parentGroup = findContainingGroup(*nodes.at(0)))
  {
    return *parentGroup;
  }

  auto* parentLayer = findContainingLayer(*nodes.at(0));
  contract_post(parentLayer != nullptr);

  return *parentLayer;
}

namespace
{
void deleteDetachedAdditions(const kdl::flat_map<Node*, std::vector<Node*>>& nodes)
{
  auto detached = std::set<Node*>{};
  for (const auto& [parent, children] : nodes)
  {
    for (auto* child : children)
    {
      if (child && !child->parent())
      {
        detached.insert(child);
      }
    }
  }
  for (auto* child : detached)
  {
    delete child;
  }
}

std::vector<Node*> addRegisteredNodes(
  Map& map,
  const kdl::flat_map<Node*, std::vector<Node*>>& nodes,
  std::optional<uint64_t> ownedRoot);

std::vector<Node*> addNodesImpl(
  Map& map,
  const kdl::flat_map<Node*, std::vector<Node*>>& nodes,
  const bool nativeDuplication,
  const std::optional<uint64_t> ownedRoot = std::nullopt)
{
  contract_assert(std::ranges::all_of(nodes, [&](const auto& parentAndChildren) {
    const auto& [parent, children] = parentAndChildren;
    return parent == &map.worldNode() || parent->isDescendantOf(map.worldNode());
  }));

  if (auto* scene = map.vmfScene())
  {
    try
    {
      for (const auto& [parent, children] : nodes)
      {
        scene->validateAdditions(*parent, children, nativeDuplication);
      }
      auto additions = std::vector<std::pair<const Node*, std::vector<Node*>>>{};
      for (const auto& [parent, children] : nodes)
      {
        additions.emplace_back(parent, children);
      }
      scene->registerAdditionBatch(additions, nativeDuplication);
    }
    catch (const std::exception& e)
    {
      map.logger().error() << "Native VMF addition refused: " << e.what();
      // addNodes takes detached-root ownership even when admission fails. Do not
      // destroy an already-parented object if an invalid caller supplied one.
      deleteDetachedAdditions(nodes);
      return {};
    }
  }

  return addRegisteredNodes(map, nodes, ownedRoot);
}

std::vector<Node*> addRegisteredNodes(
  Map& map,
  const kdl::flat_map<Node*, std::vector<Node*>>& nodes,
  const std::optional<uint64_t> ownedRoot)
{
  auto transaction = std::optional<Transaction>{};
  if (!ownedRoot)
  {
    transaction.emplace(map, "Add Objects");
  }
  if (!map.executeAndStore(AddRemoveNodesCommand::add(nodes)))
  {
    if (transaction)
    {
      transaction->cancel();
    }
    return {};
  }

  setHasPendingChanges(
    collectGroupsOrContainers(nodes | std::views::keys | kdl::ranges::to<std::vector>()),
    true);

  const auto addedNodes =
    nodes | std::views::values | std::views::join | kdl::ranges::to<std::vector>();
  // The owned native path admitted only inherited fresh brush state under a
  // visible/unlocked owner. No visibility/lock wrappers or nested transaction
  // may close a scope installed by an observer during AddRemoveNodesCommand.
  if (ownedRoot)
  {
    return addedNodes;
  }
  ensureNodesVisible(map, addedNodes);
  ensureNodesUnlocked(map, addedNodes);
  if (!transaction->commit())
  {
    return {};
  }

  return addedNodes;
}
} // namespace

std::vector<Node*> addNodes(
  Map& map, const kdl::flat_map<Node*, std::vector<Node*>>& nodes)
{
  return addNodesImpl(map, nodes, false);
}

std::vector<Node*> addNativeBrushesInTransaction(
  Map& map,
  const kdl::flat_map<Node*, std::vector<Node*>>& nodes,
  const uint64_t outerTransactionId)
{
  const auto valid =
    map.vmfScene() && !nodes.empty() && map.commandProcessor().transactionDepth() == 1
    && map.commandProcessor().outerTransactionId() == outerTransactionId
    && std::ranges::all_of(nodes, [](const auto& entry) {
         const auto& [parent, children] = entry;
         return parent && parent->visible() && parent->editable() && !children.empty()
                && std::ranges::all_of(children, [](const auto* child) {
                     return child && dynamic_cast<const BrushNode*>(child)
                            && !child->parent()
                            && child->visibilityState() == VisibilityState::Inherited
                            && child->lockState() == LockState::Inherited;
                   });
       });
  if (!valid)
  {
    deleteDetachedAdditions(nodes);
    return {};
  }
  return addNodesImpl(map, nodes, false, outerTransactionId);
}

std::vector<Node*> addDuplicatedNodes(
  Map& map, const kdl::flat_map<Node*, std::vector<Node*>>& nodes)
{
  return addNodesImpl(map, nodes, true);
}

std::vector<Node*> addNativeClipboardNodes(Map& map, std::string text)
{
  contract_pre(map.vmfScene() != nullptr);
  auto& parent = parentForNodes(map);
  auto nodes = kdl::flat_map<Node*, std::vector<Node*>>{};
  try
  {
    nodes[&parent] =
      map.vmfScene()->registerClipboard(parent, std::move(text), map.worldBounds());
  }
  catch (const std::exception& e)
  {
    map.logger().error() << "Native VMF paste refused: " << e.what();
    return {};
  }
  return addRegisteredNodes(map, nodes, std::nullopt);
}

void duplicateSelectedNodes(Map& map)
{
  if (auto* scene = map.vmfScene())
  {
    auto toValidate = std::vector<Node*>{};
    for (auto* node : map.selection().nodes)
    {
      toValidate.push_back(
        node->parent() && shouldCloneParentWhenCloningNode(node) ? node->parent() : node);
    }
    try
    {
      scene->validateDuplication(toValidate);
    }
    catch (const std::exception& e)
    {
      map.logger().error() << "Native VMF duplication refused: " << e.what();
      return;
    }
  }
  auto nodesToAdd = kdl::flat_map<Node*, std::vector<Node*>>{};
  auto nodesToSelect = std::vector<Node*>{};
  auto newParentMap = std::map<Node*, Node*>{};

  for (auto* original : map.selection().nodes)
  {
    auto& suggestedParent = parentForNodes(map, {original});
    auto* clone = original->cloneRecursively(map.worldBounds());

    if (shouldCloneParentWhenCloningNode(original))
    {
      // e.g. original is a brush in a brush entity, so we need to clone the entity
      // (parent) see if the parent was already cloned and if not, clone it and store it
      auto* originalParent = original->parent();
      auto* newParent = static_cast<Node*>(nullptr);
      if (const auto it = newParentMap.find(originalParent); it != std::end(newParentMap))
      {
        // parent was already cloned
        newParent = it->second;
      }
      else
      {
        // parent was not cloned yet
        newParent = originalParent->clone(map.worldBounds());
        newParentMap.emplace(originalParent, newParent);
        nodesToAdd[&suggestedParent].push_back(newParent);
      }

      // hierarchy will look like (parent -> child): suggestedParent -> newParent -> clone
      newParent->addChild(clone);
    }
    else
    {
      nodesToAdd[&suggestedParent].push_back(clone);
    }

    nodesToSelect.push_back(clone);
  }

  if (!map.vmfScene())
  {
    resetLinkIdsOfNonGroupedNodes(nodesToAdd);
    copyAndSetLinkIds(nodesToAdd, map.worldNode(), map.logger());
  }

  {
    auto transaction = Transaction{map, "Duplicate Objects"};
    deselectAll(map);

    if (addNodesImpl(map, nodesToAdd, true).empty())
    {
      transaction.cancel();
      return;
    }

    selectNodes(map, nodesToSelect);
    if (!transaction.commit())
    {
      return;
    }
  }

  map.triggerVisualEffectNotifier(VisualEffect::FlashSelection);

  map.pushRepeatableCommand([&]() { duplicateSelectedNodes(map); });
}

bool reparentNodes(Map& map, const kdl::flat_map<Node*, std::vector<Node*>>& nodesToAdd)
{
  if (auto* scene = map.vmfScene())
  {
    // A selected child re-added to its current parent must not be detached:
    // the generic reparent notification path assumes an actual parent change.
    auto changes = kdl::flat_map<Node*, std::vector<Node*>>{};
    auto hasNoOp = false;
    for (const auto& [parent, children] : nodesToAdd)
    {
      for (auto* child : children)
      {
        if (child->parent() == parent)
        {
          hasNoOp = true;
        }
        else
        {
          changes[parent].push_back(child);
        }
      }
    }
    if (hasNoOp)
    {
      return changes.empty() || reparentNodes(map, changes);
    }
    try
    {
      for (const auto& [parent, children] : nodesToAdd)
      {
        scene->validateReparent(*parent, children);
      }
    }
    catch (const std::exception& e)
    {
      map.logger().error() << "Native VMF reparenting refused: " << e.what();
      return false;
    }
  }
  if (!checkReparenting(nodesToAdd))
  {
    return false;
  }

  const auto nodesToRemove = parentChildrenMap(
    nodesToAdd | std::views::values | std::views::join | kdl::ranges::to<std::vector>());

  const auto changedLinkedGroups = collectGroupsOrContainers(
    kdl::views::concat(nodesToAdd | std::views::keys, nodesToRemove | std::views::keys)
    | kdl::ranges::to<std::vector>());

  if (!checkLinkedGroupsToUpdate(changedLinkedGroups))
  {
    return false;
  }

  if (auto* scene = map.vmfScene())
  {
    auto parents = std::vector<std::pair<Node*, Node*>>{};
    for (const auto& [parent, children] : nodesToAdd)
    {
      for (auto* child : children)
      {
        parents.emplace_back(child, parent);
      }
    }
    try
    {
      scene->registerGroupChanges(nullptr, parents);
    }
    catch (const std::exception& e)
    {
      map.logger().error() << "Native VMF membership admission refused: " << e.what();
      return false;
    }
  }
  auto transaction = mdl::Transaction{map, "Reparent Objects"};

  // This handles two main cases:
  // - creating brushes in a hidden layer, and then grouping / ungrouping them keeps
  //   them visible
  // - creating brushes in a hidden layer, then moving them to a hidden layer, should
  //   downgrade them to inherited and hide them
  for (const auto& [newParent, nodes] : nodesToAdd)
  {
    auto* newParentLayer = mdl::findContainingLayer(*newParent);

    const auto nodesToDowngrade = mdl::collectNodesAndDescendants(
      nodes,
      [&](const mdl::Object& node) { return node.containingLayer() != newParentLayer; });

    downgradeUnlockedToInherit(map, nodesToDowngrade);
    downgradeShownToInherit(map, nodesToDowngrade);
  }

  // Reset link IDs of nodes being reparented, but don't recurse into nested groups
  map.executeAndStore(
    std::make_unique<mdl::SetLinkIdsCommand>(
      "Set Link ID", setLinkIdsForReparentingNodes(nodesToAdd)));

  if (!map.executeAndStore(ReparentNodesCommand::reparent(nodesToAdd, nodesToRemove)))
  {
    transaction.cancel();
    return false;
  }

  setHasPendingChanges(changedLinkedGroups, true);

  auto removableNodes = collectRemovableParents(nodesToRemove);
  while (!removableNodes.empty())
  {
    setHasPendingChanges(
      collectContainingGroups(
        removableNodes.values() | std::views::join | kdl::ranges::to<std::vector>()),
      true);

    closeRemovedGroups(map, removableNodes);
    map.executeAndStore(mdl::AddRemoveNodesCommand::remove(removableNodes));

    removableNodes = collectRemovableParents(removableNodes);
  }

  return transaction.commit();
}

bool canMakeStructural(const Map& map, const std::vector<Node*>& nodes)
{
  return !nodes.empty() && std::ranges::all_of(nodes, [](const Node* node) {
    return isGeometryNode(*node);
  }) && std::ranges::any_of(nodes, [&](const Node* node) {
    return !isStructural(map, *node);
  });
}

bool makeStructural(
  Map& map, const std::vector<Node*>& nodes, TagMatcherCallback& callback)
{
  const auto geometryNodes =
    nodes | std::views::filter([](const Node* node) { return isGeometryNode(*node); })
    | kdl::ranges::to<std::vector>();

  if (geometryNodes.empty())
  {
    return false;
  }

  const auto toReparent = geometryNodes | std::views::filter([&](const Node* node) {
                            return findContainingEntity(*node) != &map.worldNode();
                          })
                          | kdl::ranges::to<std::vector>();

  auto transaction = Transaction{map, "Make Structural"};

  // Deselect before reparenting: reparenting toReparent's nodes out of their owning
  // entities can delete those entities if they become empty, and deleting a node that
  // is still selected desyncs the parent chain's child/descendant selection counts.
  // (Reselecting geometryNodes below also ensures SmartTag::disable, which operates on
  // the map's current selection rather than on a node passed explicitly, sees the right
  // set for the tag checks that follow.)
  deselectAll(map);

  if (!toReparent.empty())
  {
    if (!reparentNodes(map, {{&parentForNodes(map, toReparent), toReparent}}))
    {
      transaction.cancel();
      return false;
    }
  }

  selectNodes(map, geometryNodes);

  const auto hasTag = [&](const Node* node, const SmartTag& tag) {
    return node->accept(
      kdl::overload(
        [](const WorldNode&) { return false; },
        [](const LayerNode&) { return false; },
        [](const GroupNode&) { return false; },
        [](const EntityNode&) { return false; },
        [&](const BrushNode& brushNode) {
          return brushNode.hasTag(tag) || brushNode.anyFacesHaveAnyTagInMask(tag.type());
        },
        [&](const PatchNode& patchNode) { return patchNode.hasTag(tag); }));
  };

  auto anyTagDisabled = false;
  for (const auto& tag : map.tagManager().smartTags())
  {
    if (std::ranges::any_of(geometryNodes, [&](const Node* node) {
          return hasTag(node, tag);
        }))
    {
      anyTagDisabled = true;
      tag.disable(callback, map);
    }
  }

  if (!anyTagDisabled && toReparent.empty())
  {
    transaction.cancel();
    return false;
  }

  return transaction.commit();
}

bool moveToEntity(Map& map, const std::vector<Node*>& nodes, Node& newParent)
{
  const auto nodesToMove =
    nodes | std::views::filter([](const Node* node) { return isGeometryNode(*node); })
    | std::views::filter([&](const Node* node) {
        return &newParent != node && &newParent != node->parent();
      })
    | kdl::ranges::to<std::vector>();

  if (nodesToMove.empty())
  {
    return false;
  }

  auto transaction =
    Transaction{map, "Move " + kdl::str_plural(nodesToMove.size(), "Object", "Objects")};

  deselectAll(map);
  if (!reparentNodes(map, {{&newParent, nodesToMove}}))
  {
    transaction.cancel();
    return false;
  }

  selectNodes(map, nodesToMove);
  return transaction.commit();
}

bool removeNodes(Map& map, const std::vector<Node*>& nodes)
{
  if (!admitNativeRemoval(map, nodes))
  {
    return false;
  }
  auto removableNodes = parentChildrenMap(removeImplicitelyRemovedNodes(nodes));

  auto transaction = Transaction{map, "Remove Objects"};
  while (!removableNodes.empty())
  {
    setHasPendingChanges(
      collectGroupsOrContainers(removableNodes.keys() | kdl::ranges::to<std::vector>()),
      true);

    closeRemovedGroups(map, removableNodes);
    if (!map.executeAndStore(AddRemoveNodesCommand::remove(removableNodes)))
    {
      transaction.cancel();
      return false;
    }

    removableNodes = collectRemovableParents(removableNodes);
  }

  return transaction.commit();
}

bool removeSelectedNodes(Map& map)
{
  const auto nodes = map.selection().nodes;
  if (!admitNativeRemoval(map, nodes))
  {
    return false;
  }

  auto transaction = Transaction{map, "Delete Objects"};
  deselectAll(map);
  if (!removeNodes(map, nodes))
  {
    transaction.cancel();
    return false;
  }
  return transaction.commit();
}

bool updateNodeContents(
  Map& map,
  const std::string& commandName,
  std::vector<std::pair<Node*, NodeContents>> nodesToSwap,
  std::vector<GroupNode*> changedLinkedGroups,
  const bool collatable)
{

  if (!checkLinkedGroupsToUpdate(changedLinkedGroups))
  {
    return false;
  }

  auto transaction = Transaction{map};
  if (!map.executeAndStore(
        std::make_unique<SwapNodeContentsCommand>(
          commandName, std::move(nodesToSwap), false, collatable)))
  {
    transaction.cancel();
    return false;
  }

  setHasPendingChanges(changedLinkedGroups, true);
  return transaction.commit();
}

bool updateNodeContents(
  Map& map,
  const std::string& commandName,
  std::vector<std::pair<Node*, NodeContents>> nodesToSwap)
{
  auto changedLinkedGroups = collectContainingGroups(
    nodesToSwap | std::views::elements<0> | kdl::ranges::to<std::vector>());

  return updateNodeContents(
    map, commandName, std::move(nodesToSwap), std::move(changedLinkedGroups));
}

} // namespace tb::mdl

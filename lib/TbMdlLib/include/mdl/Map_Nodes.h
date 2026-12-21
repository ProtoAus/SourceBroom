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

#pragma once

#include "mdl/NodeContents.h"

#include "kd/flat_map.h"

#include <cstdint>
#include <string>
#include <vector>

namespace tb::mdl
{
class GroupNode;
class Map;
class Node;
class TagMatcherCallback;

/**
 * Suggests a parent to use for new nodes.
 *
 * If reference nodes are given, return the parent (either a group, if there is one,
 * otherwise the layer) of the first node in the given vector.
 *
 * Otherwise, returns the current group if one is open, otherwise the current layer.
 */
Node& parentForNodes(const Map& map, const std::vector<Node*>& nodes = {});

std::vector<Node*> addNodes(
  Map& map, const kdl::flat_map<Node*, std::vector<Node*>>& nodes);

/** Fresh native brushes in an existing owned outer root. Takes detached-node
 * ownership like addNodes, repeats identical native admission, but never opens
 * or closes a transaction. Caller must recheck ownership after notifications and
 * commit or defer cancellation of its own root. Other formats/state refuse. */
std::vector<Node*> addNativeBrushesInTransaction(
  Map& map,
  const kdl::flat_map<Node*, std::vector<Node*>>& nodes,
  uint64_t outerTransactionId);

/** Adds detached clones of this map's objects, taking ownership like addNodes. A
 * native VMF map admits them as Duplicate does: new IDs, with the source objects'
 * native data. Their sources must still be live in this map. */
std::vector<Node*> addDuplicatedNodes(
  Map& map, const kdl::flat_map<Node*, std::vector<Node*>>& nodes);

/** Paste a standalone, validated native VMF selection with new destination IDs. */
std::vector<Node*> addNativeClipboardNodes(Map& map, std::string text);

void duplicateSelectedNodes(Map& map);

bool reparentNodes(Map& map, const kdl::flat_map<Node*, std::vector<Node*>>& nodesToAdd);

/**
 * Returns whether nodes is non-empty, consists solely of geometry nodes (brush or
 * patch nodes), and at least one of them is not structural (see makeStructural).
 */
bool canMakeStructural(const Map& map, const std::vector<Node*>& nodes);

/**
 * Makes every geometry node (brush or patch node) in nodes structural: moves it out of
 * any owning entity node (to the group/layer that would otherwise contain it, via
 * parentForNodes), and disables every smart tag currently matching it (and, for
 * brushes, matching any of its faces).
 *
 * Non-geometry nodes in nodes are ignored, not rejected.
 *
 * Returns false without committing a transaction if nodes contains no geometry nodes,
 * or if none of them needed any change.
 */
bool makeStructural(
  Map& map, const std::vector<Node*>& nodes, TagMatcherCallback& callback);

/**
 * Moves every geometry node (brush or patch node) in nodes to become a child of
 * newParent. Nodes already parented under newParent are skipped. Non-geometry nodes in
 * nodes are ignored.
 *
 * Deselects all nodes beforehand and selects the moved nodes on success.
 *
 * Returns false without committing a transaction if no node ended up being moved.
 */
bool moveToEntity(Map& map, const std::vector<Node*>& nodes, Node& newParent);

/** Includes implicit empty-parent removal. Refusal leaves selection/history intact. */
bool removeNodes(Map& map, const std::vector<Node*>& nodes);
bool removeSelectedNodes(Map& map);

bool updateNodeContents(
  Map& map,
  const std::string& commandName,
  std::vector<std::pair<Node*, NodeContents>> nodesToSwap,
  std::vector<GroupNode*> changedLinkedGroups,
  bool collatable = true);
bool updateNodeContents(
  Map& map,
  const std::string& commandName,
  std::vector<std::pair<Node*, NodeContents>> nodesToSwap);

} // namespace tb::mdl

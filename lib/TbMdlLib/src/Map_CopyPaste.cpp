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

#include "mdl/Map_CopyPaste.h"

#include "base/Logger.h"
#include "base/SimpleParserStatus.h"
#include "base/Uuid.h"
#include "mdl/BrushFace.h"
#include "mdl/BrushFaceHandle.h"
#include "mdl/BrushFaceReader.h"
#include "mdl/BrushNode.h"
#include "mdl/EntityNode.h"
#include "mdl/GroupNode.h"
#include "mdl/LayerNode.h"
#include "mdl/LinkedGroupUtils.h"
#include "mdl/Map.h"
#include "mdl/Map_Brushes.h"
#include "mdl/Map_Nodes.h"
#include "mdl/Map_Selection.h"
#include "mdl/Map_SourceOverlays.h"
#include "mdl/ModelUtils.h"
#include "mdl/NodeReader.h"
#include "mdl/NodeWriter.h"
#include "mdl/PasteType.h"
#include "mdl/PatchNode.h"
#include "mdl/Transaction.h"
#include "mdl/UpdateBrushFaceAttributes.h"
#include "mdl/VmfScene.h"
#include "mdl/WorldNode.h"

#include "kd/contracts.h"
#include "kd/flat_map.h"
#include "kd/flat_set.h"
#include "kd/ranges/to.h"
#include "kd/vector_utils.h"

#include <algorithm>
#include <charconv>
#include <map>
#include <memory>
#include <optional>
#include <ranges>
#include <sstream>
#include <stdexcept>
#include <string_view>

namespace tb::mdl
{
namespace
{

auto extractNodesToPaste(const std::vector<Node*>& nodes, Node& parent)
{
  auto nodesToDetach = std::vector<Node*>{};
  auto nodesToDelete = std::vector<Node*>{};
  auto nodesToAdd = kdl::flat_map<Node*, std::vector<Node*>>{};

  for (auto* node : nodes)
  {
    node->accept(
      kdl::overload(
        [&](auto&& thisLambda, WorldNode& worldNode) {
          worldNode.visitChildren(thisLambda);
          nodesToDelete.push_back(&worldNode);
        },
        [&](auto&& thisLambda, LayerNode& layerNode) {
          layerNode.visitChildren(thisLambda);
          nodesToDetach.push_back(&layerNode);
          nodesToDelete.push_back(&layerNode);
        },
        [&](GroupNode& groupNode) {
          nodesToDetach.push_back(&groupNode);
          nodesToAdd[&parent].push_back(&groupNode);
        },
        [&](auto&& thisLambda, EntityNode& entityNode) {
          if (isWorldspawn(entityNode.entity().classname()))
          {
            entityNode.visitChildren(thisLambda);
            nodesToDetach.push_back(&entityNode);
            nodesToDelete.push_back(&entityNode);
          }
          else
          {
            nodesToDetach.push_back(&entityNode);
            nodesToAdd[&parent].push_back(&entityNode);
          }
        },
        [&](BrushNode& brushNode) {
          nodesToDetach.push_back(&brushNode);
          nodesToAdd[&parent].push_back(&brushNode);
        },
        [&](PatchNode& patchNode) {
          nodesToDetach.push_back(&patchNode);
          nodesToAdd[&parent].push_back(&patchNode);
        }));
  }

  for (auto* node : nodesToDetach)
  {
    if (auto* nodeParent = node->parent())
    {
      nodeParent->removeChild(node);
    }
  }
  kdl::vec_clear_and_delete(nodesToDelete);

  return nodesToAdd;
}

std::vector<IdType> allPersistentGroupIds(const Node& root)
{
  auto result = std::vector<IdType>{};
  root.accept(
    kdl::overload(
      [](auto&& thisLambda, const WorldNode& worldNode) {
        worldNode.visitChildren(thisLambda);
      },
      [](auto&& thisLambda, const LayerNode& layerNode) {
        layerNode.visitChildren(thisLambda);
      },
      [&](auto&& thisLambda, const GroupNode& groupNode) {
        if (const auto persistentId = groupNode.persistentId())
        {
          result.push_back(*persistentId);
        }
        groupNode.visitChildren(thisLambda);
      },
      [](const EntityNode&) {},
      [](const BrushNode&) {},
      [](const PatchNode&) {}));
  return result;
}

void fixRedundantPersistentIds(
  const kdl::flat_map<Node*, std::vector<Node*>>& nodesToAdd,
  const std::vector<IdType>& existingPersistentGroupIds)
{
  // parentheses (not braces) are required to select the container constructor instead of
  // the initializer_list constructor, which takes priority for braced argument lists
  auto persistentGroupIds = kdl::flat_set(existingPersistentGroupIds);
  for (const auto& [newParent, nodesToAddToParent] : nodesToAdd)
  {
    for (auto* node : nodesToAddToParent)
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
            if (const auto persistentGroupId = groupNode.persistentId())
            {
              if (!persistentGroupIds.insert(*persistentGroupId).second)
              {
                // a group with this ID is already in the map or being pasted
                groupNode.resetPersistentId();
              }
            }
            groupNode.visitChildren(thisLambda);
          },
          [](EntityNode&) {},
          [](BrushNode&) {},
          [](PatchNode&) {}));
    }
  }
}

void fixRecursiveLinkedGroups(
  const kdl::flat_map<Node*, std::vector<Node*>>& nodesToAdd, Logger& logger)
{
  for (const auto& [newParent, nodesToAddToParent] : nodesToAdd)
  {
    const auto linkedGroupIds = kdl::vec_sort(collectParentLinkedGroupIds(*newParent));
    for (auto* node : nodesToAddToParent)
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
            const auto& linkId = groupNode.linkId();
            if (std::ranges::binary_search(linkedGroupIds, linkId))
            {
              logger.warn() << "Unlinking recursive linked group with ID '" << linkId
                            << "'";

              auto group = groupNode.group();
              group.setTransformation(vm::mat4x4d::identity());
              groupNode.setGroup(std::move(group));
              groupNode.setLinkId(generateUuid());
            }
            groupNode.visitChildren(thisLambda);
          },
          [](EntityNode&) {},
          [](BrushNode&) {},
          [](PatchNode&) {}));
    }
  }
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

void clearFilePositions(const Node& node)
{
  node.setFilePosition(0, 0);
  if (const auto* brushNode = dynamic_cast<const BrushNode*>(&node))
  {
    for (const auto& face : brushNode->brush().faces())
    {
      face.setFilePosition(0, 0);
    }
  }
  for (const auto* child : node.children())
  {
    clearFilePositions(*child);
  }
}

void clearFilePositions(const kdl::flat_map<Node*, std::vector<Node*>>& nodesToAdd)
{
  for (const auto& [parent, children] : nodesToAdd)
  {
    for (const auto* child : children)
    {
      clearFilePositions(*child);
    }
  }
}

bool pasteNodes(Map& map, const std::vector<Node*>& nodes)
{
  const auto nodesToAdd = extractNodesToPaste(nodes, parentForNodes(map));
  if (map.vmfScene())
  {
    // Text without a native copy marker names no VMF object: its line numbers are
    // clipboard positions, not bindings. Native creation admits it as new objects,
    // or refuses what it cannot write (groups, patches, Quake surface data).
    clearFilePositions(nodesToAdd);
  }
  else
  {
    fixRedundantPersistentIds(nodesToAdd, allPersistentGroupIds(map.worldNode()));
    fixRecursiveLinkedGroups(nodesToAdd, map.logger());
    copyAndSetLinkIds(nodesToAdd, map.worldNode(), map.logger());
  }

  auto transaction = Transaction{map, "Paste Nodes"};

  const auto addedNodes = addNodes(map, nodesToAdd);
  if (addedNodes.empty())
  {
    transaction.cancel();
    return false;
  }

  deselectAll(map);
  selectNodes(map, collectSelectableNodes(addedNodes, map.editorContext()));
  repairSelectedSourceOverlays(map);
  transaction.commit();

  return true;
}

bool pasteBrushFaces(Map& map, const std::vector<BrushFace>& faces)
{
  contract_pre(!faces.empty());

  const auto update = copyAllExceptContentFlags(faces.back());
  return setBrushFaceAttributes(map, update);
}

constexpr auto NativeVmfCopyMarker = std::string_view{"// SourceBroom native VMF copy"};

std::string serializeNodes(Map& map, const std::string& nativeCopyToken)
{
  auto stream = std::stringstream{};
  if (map.vmfScene())
  {
    stream << NativeVmfCopyMarker;
    if (!nativeCopyToken.empty())
    {
      stream << " " << nativeCopyToken;
    }
    stream << "\n";
  }
  auto writer = NodeWriter{map.worldNode(), stream};
  writer.writeNodes(map.selection().nodes, map.taskManager());
  return stream.str();
}

/** The token of a marked native copy, empty if the marker names none. */
std::optional<std::string> nativeVmfCopyToken(const std::string_view str)
{
  const auto line = str.substr(0, str.find_first_of("\r\n"));
  if (!line.starts_with(NativeVmfCopyMarker))
  {
    return std::nullopt;
  }
  auto token = line.substr(NativeVmfCopyMarker.size());
  const auto first = token.find_first_not_of(" \t");
  return first == std::string_view::npos ? std::string{}
                                         : std::string{token.substr(first)};
}

/** Clones the selection as Duplicate does: selected brushes of one brush entity
 * share a single clone of that entity. */
std::vector<std::unique_ptr<Node>> cloneSelectedNodes(const Map& map)
{
  auto roots = std::vector<std::unique_ptr<Node>>{};
  auto entityClones = std::map<const Node*, Node*>{};
  for (const auto* original : map.selection().nodes)
  {
    auto clone = std::unique_ptr<Node>{original->cloneRecursively(map.worldBounds())};
    const auto* parent = original->parent();
    if (dynamic_cast<const EntityNode*>(parent))
    {
      auto [entityClone, inserted] = entityClones.try_emplace(parent, nullptr);
      if (inserted)
      {
        entityClone->second = roots.emplace_back(parent->clone(map.worldBounds())).get();
      }
      entityClone->second->addChild(clone.release());
    }
    else
    {
      roots.push_back(std::move(clone));
    }
  }
  return roots;
}

// One ASCII comment survives clipboard newline and character-set conversions.
// The MAP body remains useful to other editors but is never a native fallback.
std::string encodeClipboard(const std::string& text)
{
  constexpr auto digits = std::string_view{"0123456789abcdef"};
  auto result = "v1 " + generateUuid() + " " + std::to_string(text.size()) + ":";
  result.reserve(result.size() + 2 * text.size());
  for (const auto byte : text)
  {
    const auto c = static_cast<unsigned char>(byte);
    result += digits[c >> 4];
    result += digits[c & 15];
  }
  return result;
}

std::optional<std::string> decodeClipboard(std::string_view header)
{
  if (!header.starts_with("v1 "))
  {
    return std::nullopt;
  }
  const auto space = header.find(' ', 3);
  const auto colon = header.find(':', space);
  if (space == 3 || colon == std::string_view::npos)
  {
    return std::nullopt;
  }
  size_t length = 0;
  const auto [end, error] =
    std::from_chars(header.data() + space + 1, header.data() + colon, length);
  header.remove_prefix(colon + 1);
  if (
    error != std::errc{} || end != header.data() - 1 || length == 0
    || length > VmfScene::MaxClipboardBytes || header.size() != length * 2)
  {
    return std::nullopt;
  }
  auto result = std::string(length, '\0');
  for (auto& c : result)
  {
    unsigned char value = 0;
    const auto [next, ec] = std::from_chars(header.data(), header.data() + 2, value, 16);
    if (ec != std::errc{} || next != header.data() + 2)
    {
      return std::nullopt;
    }
    c = static_cast<char>(value);
    header.remove_prefix(2);
  }
  return result;
}

bool pasteNativeVmfCopy(Map& map, const std::string& token)
{
  const auto* copy = map.nativeVmfCopy();
  auto local = copy && copy->token == token;
  if (local)
  {
    auto roots = std::vector<Node*>{};
    for (const auto& root : copy->roots)
    {
      roots.push_back(root.get());
    }
    try
    {
      map.vmfScene()->validateDuplication(roots);
    }
    catch (const std::invalid_argument&)
    {
      // A Cut or a later deletion parked the originals. Import the snapshot
      // instead of granting detached bindings authority in this document.
      local = false;
    }
  }
  auto transaction = Transaction{map, "Paste Nodes"};
  auto addedNodes = std::vector<Node*>{};
  if (local)
  {
    auto nodesToAdd = kdl::flat_map<Node*, std::vector<Node*>>{};
    auto& parent = parentForNodes(map);
    for (const auto& root : copy->roots)
    {
      nodesToAdd[&parent].push_back(root->cloneRecursively(map.worldBounds()));
    }
    addedNodes = addDuplicatedNodes(map, nodesToAdd);
  }
  else if (auto text = decodeClipboard(token))
  {
    addedNodes = addNativeClipboardNodes(map, std::move(*text));
  }
  else
  {
    map.logger().error()
      << "Missing or damaged native VMF clipboard data. Copy the objects again.";
  }
  if (addedNodes.empty())
  {
    transaction.cancel();
    return false;
  }
  deselectAll(map);
  selectNodes(map, collectSelectableNodes(addedNodes, map.editorContext()));
  if (!repairSelectedSourceOverlays(map))
  {
    transaction.cancel();
    return false;
  }
  return transaction.commit();
}

} // namespace

std::string serializeSelectedNodes(Map& map)
{
  return serializeNodes(map, {});
}

std::string copySelectedNodes(Map& map)
{
  if (!map.vmfScene())
  {
    return serializeSelectedNodes(map);
  }

  try
  {
    auto copy = std::make_unique<NativeVmfCopy>();
    copy->roots = cloneSelectedNodes(map);
    auto roots = std::vector<Node*>{};
    for (const auto& root : copy->roots)
    {
      roots.push_back(root.get());
    }
    copy->token =
      encodeClipboard(map.vmfScene()->clipboardText(roots, map.worldBounds()));
    auto str = serializeNodes(map, copy->token);
    map.setNativeVmfCopy(std::move(copy));
    return str;
  }
  catch (const std::exception& e)
  {
    map.logger().error() << "Native VMF copy refused: " << e.what();
    return {};
  }
}

std::string serializeSelectedBrushFaces(Map& map)
{
  auto stream = std::stringstream{};
  auto writer = NodeWriter{map.worldNode(), stream};
  writer.writeBrushFaces(
    map.selection().brushFaces | std::views::transform([](const auto& h) {
      return h.face();
    }) | kdl::ranges::to<std::vector>(),
    map.taskManager());
  return stream.str();
}

PasteType paste(Map& map, const std::string& str)
{
  if (map.vmfScene())
  {
    if (const auto token = nativeVmfCopyToken(str))
    {
      return pasteNativeVmfCopy(map, *token) ? PasteType::Node : PasteType::Failed;
    }
  }

  auto parserStatus = SimpleParserStatus{map.logger()};

  // Try parsing as entities, then as brushes, in all compatible formats
  return NodeReader::read(
           str,
           map.worldNode().mapFormat(),
           map.worldBounds(),
           map.worldNode().entityPropertyConfig(),
           parserStatus,
           map.taskManager())
         | kdl::transform([&](auto nodes) {
             return pasteNodes(map, nodes) ? PasteType::Node : PasteType::Failed;
           })
         | kdl::or_else([&](const auto& nodeError) {
             // Try parsing as brush faces
             auto reader = BrushFaceReader{str, map.worldNode().mapFormat()};
             return reader.read(map.worldBounds(), parserStatus)
                    | kdl::transform([&](const auto& faces) {
                        return !faces.empty() && pasteBrushFaces(map, faces)
                                 ? PasteType::BrushFace
                                 : PasteType::Failed;
                      })
                    | kdl::transform_error([&](const auto& faceError) {
                        map.logger().error()
                          << "Could not parse clipboard contents as nodes: "
                          << nodeError.msg;
                        map.logger().error()
                          << "Could not parse clipboard contents as faces: "
                          << faceError.msg;
                        return PasteType::Failed;
                      });
           })
         | kdl::value();
}

} // namespace tb::mdl

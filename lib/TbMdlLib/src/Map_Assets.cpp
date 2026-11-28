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

#include "mdl/Map_Assets.h"

#include "base/Logger.h"
#include "gl/MaterialManager.h"
#include "mdl/EntityModelManager.h"
#include "mdl/GameConfig.h"
#include "mdl/GameInfo.h"
#include "mdl/Map.h"
#include "mdl/Map_Entities.h"
#include "mdl/Map_Nodes.h"
#include "mdl/Map_Selection.h"
#include "mdl/Map_World.h"
#include "mdl/PushSelection.h"
#include "mdl/SourceContent.h"
#include "mdl/Transaction.h"
#include "mdl/WorldNode.h" // IWYU pragma: keep

#include "kd/optional_utils.h"
#include "kd/ranges/to.h"
#include "kd/string_compare_natural.h"
#include "kd/string_utils.h"
#include "kd/vector_utils.h"

#include <fmt/format.h>
#include <fmt/std.h>

#include <algorithm>
#include <ranges>
#include <string>
#include <vector>

namespace tb::mdl
{
namespace
{

struct PathLessNatural
{
  bool operator()(
    const std::filesystem::path& lhs, const std::filesystem::path& rhs) const
  {
    return kdl::ci::string_less_natural{}(lhs.string(), rhs.string());
  }
};

std::vector<std::filesystem::path> sortMaterialCollectionPaths(
  std::vector<std::filesystem::path> paths)
{
  // Source mounts can contain thousands of folders. Converting both paths to narrow
  // strings in every sort comparison repeats Windows encoding/allocation work O(n log n)
  // times. Keep exactly the same total natural order, with one conversion per path.
  struct NamedPath
  {
    std::string name;
    std::filesystem::path path;
  };
  auto namedPaths = std::vector<NamedPath>{};
  namedPaths.reserve(paths.size());
  for (auto& path : paths)
  {
    namedPaths.push_back({path.string(), std::move(path)});
  }
  const auto less = [](const auto& lhs, const auto& rhs) {
    return kdl::ci::string_less_natural{}(lhs.name, rhs.name);
  };
  // The catalogue publishes its collections in this order already. Confirming that
  // costs n-1 comparisons instead of a full sort on every browser/editor refresh; a
  // strictly increasing sequence is unchanged by sorting and removing duplicates.
  if (
    std::ranges::adjacent_find(
      namedPaths, [&](const auto& lhs, const auto& rhs) { return !less(lhs, rhs); })
    != namedPaths.end())
  {
    kdl::vec_sort_and_remove_duplicates(namedPaths, less);
  }
  paths.clear();
  for (auto& namedPath : namedPaths)
  {
    paths.push_back(std::move(namedPath.path));
  }
  return paths;
}

std::optional<EntityDefinitionFileSpec> defaultEntityDefinitionFile(const Map& map)
{
  if (map.worldNode().mapFormat() == MapFormat::SourceVMF)
  {
    if (
      const auto installed =
        sourceGameDefinitionFile(map.gameInfo().gameConfig.name, map.gamePath());
      installed)
    {
      return EntityDefinitionFileSpec::makeExternal(*installed);
    }
    if (
      const auto installed = sourceGameDefinitionFile(
        map.gameInfo().gameConfig.name, map.gameInfo().gamePathPreference.defaultValue);
      installed)
    {
      return EntityDefinitionFileSpec::makeExternal(*installed);
    }
  }
  if (const auto paths = map.gameInfo().gameConfig.entityConfig.defFilePaths;
      !paths.empty())
  {
    return mdl::EntityDefinitionFileSpec::makeBuiltin(paths.front());
  }

  return std::nullopt;
}

} // namespace

std::optional<EntityDefinitionFileSpec> entityDefinitionFile(const Entity& entity)
{
  if (const auto* defValue = entity.property(EntityPropertyKeys::TbEntityDefinitions))
  {
    return EntityDefinitionFileSpec::parse(*defValue);
  }

  return std::nullopt;
}

std::optional<EntityDefinitionFileSpec> entityDefinitionFile(const Map& map)
{
  return entityDefinitionFile(map.worldNode().entity())
         | kdl::optional_or_else([&]() { return defaultEntityDefinitionFile(map); });
}

void setEntityDefinitionFile(Map& map, const EntityDefinitionFileSpec& spec)
{
  auto entity = map.worldNode().entity();
  entity.addOrUpdateProperty(EntityPropertyKeys::TbEntityDefinitions, spec.asString());
  updateNodeContents(
    map,
    "Set Entity Definitions",
    {{&map.worldNode(), NodeContents{std::move(entity)}}},
    {});
}

std::vector<std::filesystem::path> enabledMaterialCollections(const Map& map)
{
  if (
    const auto* materialCollectionStr =
      map.worldNode().entity().property(EntityPropertyKeys::TbEnabledMaterialCollections))
  {
    const auto strs = kdl::str_split(*materialCollectionStr, ";");
    return sortMaterialCollectionPaths(
      strs
      | std::views::transform([](const auto& str) { return std::filesystem::path{str}; })
      | kdl::ranges::to<std::vector>());
  }

  // Otherwise, enable all material collections
  return sortMaterialCollectionPaths(
    map.materialManager().collections()
    | std::views::transform([](const auto& collection) { return collection.path(); })
    | kdl::ranges::to<std::vector>());
}

std::vector<std::filesystem::path> disabledMaterialCollections(const Map& map)
{
  // An absent property means all current collections are enabled. There is no need
  // to build and sort two identical whole-catalogue vectors to subtract them.
  if (!map.worldNode().entity().property(
        EntityPropertyKeys::TbEnabledMaterialCollections))
  {
    return {};
  }

  auto materialCollections = sortMaterialCollectionPaths(
    map.materialManager().collections()
    | std::views::transform([](const auto& collection) { return collection.path(); })
    | kdl::ranges::to<std::vector>());

  return kdl::set_difference(
    materialCollections, enabledMaterialCollections(map), PathLessNatural{});
}

void setEnabledMaterialCollections(
  Map& map, const std::vector<std::filesystem::path>& enabledMaterialCollections)
{
  auto transaction = Transaction{map, "Set enabled material collections"};

  const auto pushSelection = PushSelection{map};
  deselectAll(map);

  const auto enabledMaterialCollectionStr = kdl::str_join(
    sortMaterialCollectionPaths(enabledMaterialCollections)
      | std::views::transform([](const auto& path) { return path.string(); })
      | kdl::ranges::to<std::vector>(),
    ";");

  auto success = setEntityProperty(
    map, EntityPropertyKeys::TbEnabledMaterialCollections, enabledMaterialCollectionStr);

  if (disabledMaterialCollections(map).empty())
  {
    success = removeEntityProperty(map, EntityPropertyKeys::TbEnabledMaterialCollections);
  }

  transaction.finish(success);
}

void reloadMaterialCollections(Map& map)
{
  const auto nodes = std::vector<Node*>{&map.worldNode()};
  const auto notifyNodes =
    NotifyBeforeAndAfter{map.nodesWillChangeNotifier, map.nodesDidChangeNotifier, nodes};
  const auto notifyMaterialCollections = NotifyBeforeAndAfter{
    map.materialCollectionsWillChangeNotifier, map.materialCollectionsDidChangeNotifier};

  map.logger().info() << "Reloading material collections";
  // materialCollectionsDidChange will load the collections again
}

void reloadEntityDefinitions(Map& map)
{
  const auto nodes = std::vector<Node*>{&map.worldNode()};
  const auto notifyNodes =
    NotifyBeforeAndAfter{map.nodesWillChangeNotifier, map.nodesDidChangeNotifier, nodes};
  const auto notifyEntityDefinitions = NotifyBeforeAndAfter{
    map.entityDefinitionsWillChangeNotifier, map.entityDefinitionsDidChangeNotifier};

  map.logger().info() << "Reloading entity definitions";
}

} // namespace tb::mdl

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

#include "mdl/LoadEntityDefinitions.h"

#include "el/Expression.h"
#include "el/Value.h"
#include "fs/DiskIO.h"
#include "mdl/DefParser.h"
#include "mdl/EntParser.h"
#include "mdl/FgdParser.h"

#include "kd/path_utils.h"
#include "kd/string_compare.h"

namespace tb::mdl
{
namespace
{

void normalizeSourcePointPreview(EntityDefinition& definition)
{
  auto& point = definition.pointEntityDefinition;
  if (!point)
  {
    return;
  }
  const auto& name = definition.name;
  if (
    kdl::ci::str_is_equal(name, "info_player_start")
    || kdl::ci::str_is_equal(name, "info_player_deathmatch")
    || kdl::ci::str_is_equal(name, "info_teleport_destination"))
  {
    // The standing hull starts at the feet, not the centre of the editor model.
    point->bounds = vm::bbox3d{{-16, -16, 0}, {16, 16, 62}};
  }
  else if (
    kdl::ci::str_is_equal(name, "light_spot")
    && point->modelDefinition == ModelDefinition{})
  {
    // Some FGDs specify only Hammer's lightprop helper. Fall back to the bulb
    // after inheritance so that an explicit or inherited preview always wins.
    point->modelDefinition = ModelDefinition{
      el::ExpressionNode{el::LiteralExpression{el::Value{"editor/light.vmt"}}}};
  }
}

template <typename Parser, typename... Args>
Result<std::vector<EntityDefinition>> loadEntityDefinitions(
  const std::filesystem::path& path, ParserStatus& status, Args&&... parserArgs)
{
  return fs::Disk::openFile(path) | kdl::and_then([&](auto file) {
           auto reader = file->reader().buffer();
           auto parser = Parser{reader.stringView(), std::forward<Args>(parserArgs)...};
           return parser.parseDefinitions(status);
         });
}

} // namespace

Result<std::vector<EntityDefinition>> loadEntityDefinitions(
  const std::filesystem::path& path,
  const Color& defaultColor,
  ParserStatus& status,
  const bool normalizeSourceStudioProperties)
{
  const auto extension = kdl::path_to_lower(path.extension());
  if (extension == ".fgd")
  {
    return loadEntityDefinitions<FgdParser>(
             path, status, defaultColor, path, normalizeSourceStudioProperties)
           | kdl::transform([&](auto definitions) {
               if (normalizeSourceStudioProperties)
               {
                 for (auto& definition : definitions)
                 {
                   normalizeSourcePointPreview(definition);
                 }
               }
               return definitions;
             });
  }
  if (extension == ".def")
  {
    return loadEntityDefinitions<DefParser>(path, status, defaultColor);
  }
  if (extension == ".ent")
  {
    return loadEntityDefinitions<EntParser>(path, status, defaultColor);
  }

  return Error{fmt::format("Unknown entity definition format: {}", path)};
}

} // namespace tb::mdl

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

#pragma once

#include "base/Result.h"
#include "gl/TextureResource.h"
#include "mdl/GameConfig.h"
#include "mdl/Palette.h"
#include "mdl/Quake3Shader.h"

#include <filesystem>
#include <optional>
#include <stop_token>
#include <vector>

namespace kdl
{
class task_manager;
}

namespace tb
{
class Logger;

namespace gl
{
class Material;
class MaterialCollection;
} // namespace gl

namespace fs
{
class FileSystem;
} // namespace fs

namespace mdl
{
// Owned, unregistered input for the bounded native Source refresh path. Generic
// palettes/shaders/WAD loading remains on loadMaterialCollections.
struct PreparedSourceMaterialPaths
{
  MaterialConfig config;
  std::vector<std::filesystem::path> paths;
};

Result<PreparedSourceMaterialPaths> discoverSourceMaterialPaths(
  const fs::FileSystem& fs, const MaterialConfig& config, std::stop_token stopToken);
Result<std::vector<gl::MaterialCollection>> loadPreparedSourceMaterialCollections(
  const fs::FileSystem& fs,
  const PreparedSourceMaterialPaths& prepared,
  const gl::CreateTextureResource& createResource);

Result<gl::Material> loadMaterial(
  const fs::FileSystem& fs,
  const MaterialConfig& materialConfig,
  const std::filesystem::path& materialPath,
  const gl::CreateTextureResource& createResource,
  const std::vector<Quake3Shader>& shaders,
  const std::optional<Palette>& palette);

// Preview catalogues opt into error-propagating, cancellable FS queries. The
// default preserves legacy authoring catalogue traversal/error tolerance.
Result<std::vector<gl::MaterialCollection>> loadMaterialCollections(
  const fs::FileSystem& fs,
  const MaterialConfig& materialConfig,
  const gl::CreateTextureResource& createResource,
  kdl::task_manager& taskManager,
  Logger& logger,
  std::stop_token stopToken = {},
  bool cancellableQueries = false);

} // namespace mdl
} // namespace tb

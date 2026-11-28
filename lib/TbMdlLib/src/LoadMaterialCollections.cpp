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

#include "mdl/LoadMaterialCollections.h"

#include "base/Logger.h"
#include "fs/FileSystem.h"
#include "fs/PathInfo.h"
#include "fs/PathMatcher.h"
#include "fs/TraversalMode.h"
#include "gl/MaterialCollection.h"
#include "gl/Resource.h"
#include "gl/Texture.h"
#include "gl/TextureResource.h"
#include "mdl/GameConfig.h"
#include "mdl/LoadImageTexture.h"
#include "mdl/LoadMipTexture.h"
#include "mdl/LoadShaders.h"
#include "mdl/LoadTexture.h"
#include "mdl/MaterialUtils.h"
#include "mdl/Palette.h"
#include "mdl/Quake3Shader.h"

#include "kd/contracts.h"
#include "kd/functional.h"
#include "kd/path_hash.h"
#include "kd/path_utils.h"
#include "kd/ranges/as_rvalue_view.h"
#include "kd/ranges/contains.h"
#include "kd/ranges/to.h"
#include "kd/result.h"
#include "kd/result_fold.h"
#include "kd/string_compare.h"
#include "kd/string_compare_natural.h"
#include "kd/vector_utils.h"

#include <fmt/format.h>
#include <fmt/std.h>

#include <algorithm>
#include <ranges>
#include <string>
#include <unordered_map>
#include <vector>

namespace tb::mdl
{

namespace
{

Result<std::optional<Palette>> loadPalette(
  const fs::FileSystem& fs, const MaterialConfig& materialConfig)
{
  if (materialConfig.palette.empty())
  {
    return Result<std::optional<Palette>>{std::nullopt};
  }

  return fs.openFile(materialConfig.palette) | kdl::and_then([&](auto file) {
           return mdl::loadPalette(*file, materialConfig.palette);
         })
         | kdl::transform([](auto palette) { return std::optional{std::move(palette)}; });
}

bool shouldExclude(
  const std::string& materialName, const std::vector<std::string>& patterns)
{
  return std::ranges::any_of(patterns, [&](const auto& pattern) {
    return kdl::ci::str_matches_glob(materialName, pattern);
  });
}

Result<std::vector<std::filesystem::path>> findTexturePaths(
  const fs::FileSystem& fs,
  const MaterialConfig& materialConfig,
  const std::stop_token stopToken)
{
  const auto matcher = fs::makeExtensionPathMatcher(materialConfig.extensions);
  return (stopToken.stop_possible()
            ? fs.find(
                materialConfig.root, fs::TraversalMode::Recursive, matcher, stopToken)
            : fs.find(materialConfig.root, fs::TraversalMode::Recursive, matcher))
         | kdl::and_then([&](auto paths) -> Result<std::vector<std::filesystem::path>> {
             auto filtered = std::vector<std::filesystem::path>{};
             for (auto& path : paths)
             {
               if (stopToken.stop_requested())
               {
                 return Error{"Material catalogue indexing cancelled"};
               }
               if (!shouldExclude(path.stem().string(), materialConfig.excludes))
               {
                 filtered.push_back(std::move(path));
               }
             }
             return filtered;
           });
}

Result<std::vector<std::filesystem::path>> findAllMaterialPaths(
  const fs::FileSystem& fs,
  const MaterialConfig& materialConfig,
  const std::vector<Quake3Shader>& shaders,
  const std::stop_token stopToken)
{
  return findTexturePaths(fs, materialConfig, stopToken)
         | kdl::and_then(
           [&](const auto& texturePaths) -> Result<std::vector<std::filesystem::path>> {
             auto pathStemToPath = std::unordered_map<
               std::filesystem::path,
               std::filesystem::path,
               kdl::path_hash>{};
             for (const auto& texturePath : texturePaths)
             {
               if (stopToken.stop_requested())
               {
                 return Error{"Material catalogue indexing cancelled"};
               }
               pathStemToPath[kdl::path_remove_extension(texturePath)] = texturePath;
             }
             for (const auto& shader : shaders)
             {
               if (stopToken.stop_requested())
               {
                 return Error{"Material catalogue indexing cancelled"};
               }
               pathStemToPath[shader.shaderPath] = shader.shaderPath;
             }
             auto sorted = kdl::vec_sort(
               pathStemToPath | std::views::values | kdl::ranges::to<std::vector>());
             if (stopToken.stop_requested())
             {
               return Error{"Material catalogue indexing cancelled"};
             }
             return sorted;
           });
}

Result<std::filesystem::path> findShaderTexture(
  const std::filesystem::path& texturePath,
  const fs::FileSystem& fs,
  const MaterialConfig& materialConfig)
{
  if (texturePath.empty())
  {
    return Error{"Empty texture path"};
  }

  if (
    kdl::ranges::contains(
      materialConfig.extensions, kdl::path_to_lower(texturePath.extension()))
    && fs.pathInfo(texturePath) == fs::PathInfo::File)
  {
    return texturePath;
  }

  const auto directoryPath = texturePath.parent_path();
  const auto basename = texturePath.stem().string();
  return fs.find(
           texturePath.parent_path(),
           fs::TraversalMode::Flat,
           kdl::logical_and(
             fs::makeFilenamePathMatcher(basename + ".*"),
             fs::makeExtensionPathMatcher(materialConfig.extensions)))
         | kdl::and_then([&](auto candidates) -> Result<std::filesystem::path> {
             if (!candidates.empty())
             {
               return candidates.front();
             }
             return Error{fmt::format("File not found: {}", texturePath)};
           });
}

Result<std::filesystem::path> findShaderTexture(
  const std::vector<Quake3ShaderStage>& stages,
  const fs::FileSystem& fs,
  const MaterialConfig& materialConfig)
{
  auto path = stages | kdl::first([&](const auto& stage) {
                return findShaderTexture(stage.map, fs, materialConfig);
              });
  if (path)
  {
    return std::move(*path);
  }
  return Error{"Could not find texture file"};
}

Result<std::filesystem::path> findShaderTexture(
  const Quake3Shader& shader,
  const fs::FileSystem& fs,
  const MaterialConfig& materialConfig)
{
  return findShaderTexture(shader.editorImage, fs, materialConfig)
         | kdl::or_else(
           [&](auto) { return findShaderTexture(shader.shaderPath, fs, materialConfig); })
         | kdl::or_else(
           [&](auto) { return findShaderTexture(shader.lightImage, fs, materialConfig); })
         | kdl::or_else(
           [&](auto) { return findShaderTexture(shader.stages, fs, materialConfig); })
         | kdl::transform_error([&](auto) { return DefaultTexturePath; });
}

Result<gl::Material> loadShaderMaterial(
  const Quake3Shader& shader,
  const fs::FileSystem& fs,
  const MaterialConfig& materialConfig,
  const gl::CreateTextureResource& createResource)
{
  return findShaderTexture(shader, fs, materialConfig) | kdl::transform([&](auto path_) {
           return [&, path = std::move(path_)]() {
             return fs.openFile(path) | kdl::and_then([&](auto file) {
                      auto reader = file->reader().buffer();
                      return loadImageTexture(reader);
                    });
           };
         })
         | kdl::transform([&](auto textureLoader) {
             const auto prefixLength = kdl::path_length(materialConfig.root);
             auto shaderName =
               getMaterialNameFromPathSuffix(shader.shaderPath, prefixLength);

             auto textureResource = createResource(std::move(textureLoader));
             auto material =
               gl::Material{std::move(shaderName), std::move(textureResource)};
             material.setSurfaceParms(shader.surfaceParms);

             // Note that Quake 3 has a different understanding of front and back, so we
             // need to invert them.
             switch (shader.culling)
             {
             case Quake3Shader::Culling::Front:
               material.setCulling(gl::MaterialCulling::Back);
               break;
             case Quake3Shader::Culling::Back:
               material.setCulling(gl::MaterialCulling::Front);
               break;
             case Quake3Shader::Culling::None:
               material.setCulling(gl::MaterialCulling::None);
               break;
             }

             if (!shader.stages.empty())
             {
               const auto& stage = shader.stages.front();
               if (stage.blendFunc.enable())
               {
                 material.setBlendFunc(
                   gl::getEnum(stage.blendFunc.srcFactor),
                   gl::getEnum(stage.blendFunc.destFactor));
               }
               else
               {
                 material.disableBlend();
               }
             }

             const auto& alphaFunc =
               !shader.stages.empty() && shader.stages.front().alphaFunc
                 ? shader.stages.front().alphaFunc
                 : shader.qerAlphaFunc;
             if (alphaFunc)
             {
               material.setAlphaFunc(alphaFunc->compare, alphaFunc->threshold);
             }

             return material;
           });
}

Result<gl::Texture> findAndLoadTexture(
  const std::filesystem::path& path,
  const std::string& name,
  const std::vector<std::filesystem::path>& extensions,
  const fs::FileSystem& fs,
  const std::optional<Palette>& palette)
{
  return findMaterialFile(fs, path, extensions)
    .and_then([&](const auto& actualPath) -> Result<gl::Texture> {
      return loadTexture(actualPath, name, fs, palette);
    });
}

gl::ResourceLoader<gl::Texture> makeTextureResourceLoader(
  const std::filesystem::path& path,
  const std::string& name,
  const std::vector<std::filesystem::path>& extensions,
  const fs::FileSystem& fs,
  const std::optional<Palette>& palette)
{
  return [&, path, name, extensions, palette]() -> Result<gl::Texture> {
    return findAndLoadTexture(path, name, extensions, fs, palette)
           | kdl::or_else([&](auto e) -> Result<gl::Texture> {
               return Error{fmt::format("Could not load texture '{}': {}", path, e.msg)};
             });
  };
}

Result<gl::Material> loadTextureMaterial(
  const std::filesystem::path& texturePath,
  const fs::FileSystem& fs,
  const MaterialConfig& materialConfig,
  const gl::CreateTextureResource& createResource,
  const std::optional<Palette>& palette)
{
  const auto prefixLength = kdl::path_length(materialConfig.root);
  const auto pathMatcher = !materialConfig.extensions.empty()
                             ? fs::makeExtensionPathMatcher(materialConfig.extensions)
                             : fs::matchAnyPath;
  auto name = getMaterialNameFromPathSuffix(texturePath, prefixLength);

  auto textureLoader =
    makeTextureResourceLoader(texturePath, name, materialConfig.extensions, fs, palette);
  auto textureResource = createResource(std::move(textureLoader));

  // For the classic id-tech miptex formats, the `{`-prefixed fence-texture naming
  // convention is known from the name alone, so the alpha-test decision can be set here
  // rather than waiting for the (lazily loaded) texture to become ready.
  const auto isMasked = isMipTexture(texturePath) && isMaskedTextureName(name);

  auto material = gl::Material{std::move(name), std::move(textureResource)};
  if (isMasked)
  {
    material.setAlphaFunc(gl::MaterialAlphaFunc::Compare::GreaterEqual, 0.5f);
  }
  return material;
}

std::string materialCollectionName(
  const fs::FileSystem& fs,
  const MaterialConfig& materialConfig,
  const std::filesystem::path& materialPath)
{
  const auto prefixLength = kdl::path_length(materialConfig.root);
  if (
    const auto collectionPath = kdl::path_clip(materialPath, prefixLength).parent_path();
    !collectionPath.empty())
  {
    // If the file was loaded from a subdirectory of the root, use the parent path.
    return materialPath.parent_path().generic_string();
  }

  if (
    const auto* metadata =
      fs.metadata(materialPath, fs::FileSystemMetadataKeys::ImageFilePath);
    metadata && std::holds_alternative<std::filesystem::path>(*metadata))
  {
    if (
      const auto imageFileName = std::get<std::filesystem::path>(*metadata).filename();
      kdl::path_has_extension(kdl::path_to_lower(imageFileName), ".wad"))
    {
      // If the texture was loaded from a WAD file, use the WAD file name as the
      // collection name.
      return imageFileName.filename().generic_string();
    }
  }

  // Otherwise, just use the root directory name.
  return materialConfig.root.generic_string();
}

std::vector<gl::MaterialCollection> groupMaterialsIntoCollections(
  std::vector<gl::Material> materials)
{
  // Group by exact collection name, then order only the distinct names. Sorting every
  // Material object by natural, case-folding comparison dominated catalogue building
  // for large Source games (tens of thousands of materials in a few thousand folders).
  auto indicesByName = std::unordered_map<std::string, std::vector<size_t>>{};
  for (size_t i = 0; i < materials.size(); ++i)
  {
    indicesByName[materials[i].collectionName()].push_back(i);
  }

  auto names = std::vector<std::string>{};
  names.reserve(indicesByName.size());
  for (const auto& [name, indices] : indicesByName)
  {
    names.push_back(name);
  }
  // Natural comparison folds case, so distinct names such as "Base1.wad" and
  // "base1.wad" compare equal. string_less_natural breaks such ties by exact name, so
  // every distinct name keeps its own collection.
  std::ranges::sort(names, kdl::ci::string_less_natural{});

  auto result = std::vector<gl::MaterialCollection>{};
  result.reserve(names.size());
  for (auto& name : names)
  {
    auto& indices = indicesByName.at(name);
    std::ranges::stable_sort(indices, [&](const auto lhs, const auto rhs) {
      return materials[lhs].relativePath() < materials[rhs].relativePath();
    });
    auto materialsForCollection = std::vector<gl::Material>{};
    materialsForCollection.reserve(indices.size());
    for (const auto index : indices)
    {
      materialsForCollection.push_back(std::move(materials[index]));
    }
    result.emplace_back(std::move(name), std::move(materialsForCollection));
  }
  return result;
}

} // namespace


Result<gl::Material> loadMaterial(
  const fs::FileSystem& fs,
  const MaterialConfig& materialConfig,
  const std::filesystem::path& materialPath,
  const gl::CreateTextureResource& createResource,
  const std::vector<Quake3Shader>& shaders,
  const std::optional<Palette>& palette)
{
  const auto materialPathStem = kdl::path_remove_extension(materialPath);
  const auto iShader = std::ranges::find_if(
    shaders, [&](const auto& shader) { return shader.shaderPath == materialPathStem; });

  return (iShader != shaders.end()
            ? loadShaderMaterial(*iShader, fs, materialConfig, createResource)
            : loadTextureMaterial(
                materialPath, fs, materialConfig, createResource, palette))
         | kdl::transform([&](auto material) {
             // Like the texture loader, the resolver relies on the file system outliving
             // the catalogue.
             material.setAbsolutePathResolver([&fs, materialPath](const bool mount) {
               if (mount)
               {
                 // A packed file reports the archive that holds it.
                 const auto* archive =
                   fs.metadata(materialPath, fs::FileSystemMetadataKeys::ImageFilePath);
                 if (archive && std::holds_alternative<std::filesystem::path>(*archive))
                 {
                   return std::get<std::filesystem::path>(*archive);
                 }
               }
               return fs.makeAbsolute(materialPath)
                      | kdl::value_or(std::filesystem::path{});
             });
             material.setRelativePath(materialPath);
             material.setCollectionName(
               materialCollectionName(fs, materialConfig, materialPath));
             return material;
           });
}

Result<PreparedSourceMaterialPaths> discoverSourceMaterialPaths(
  const fs::FileSystem& fs, const MaterialConfig& config, const std::stop_token stopToken)
{
  if (!config.shaderSearchPath.empty() || !config.palette.empty())
  {
    return Error{"Background Source refresh does not support shaders or palettes"};
  }
  if (stopToken.stop_requested())
  {
    return Error{"Material catalogue indexing cancelled"};
  }
  // Supplying a live token opts into error-propagating queries, even when the
  // caller has no cancellation source (e.g. a synchronous parity test).
  auto source = std::stop_source{};
  const auto token = stopToken.stop_possible() ? stopToken : source.get_token();
  return findAllMaterialPaths(fs, config, {}, token) | kdl::transform([&](auto paths) {
           return PreparedSourceMaterialPaths{config, std::move(paths)};
         });
}

Result<std::vector<gl::MaterialCollection>> loadPreparedSourceMaterialCollections(
  const fs::FileSystem& fs,
  const PreparedSourceMaterialPaths& prepared,
  const gl::CreateTextureResource& createResource)
{
  if (!prepared.config.shaderSearchPath.empty() || !prepared.config.palette.empty())
  {
    return Error{"Background Source refresh does not support shaders or palettes"};
  }
  return prepared.paths | std::views::transform([&](const auto& path) {
           return loadMaterial(
             fs, prepared.config, path, createResource, {}, std::nullopt);
         })
         | kdl::fold | kdl::transform([](auto materials) {
             return groupMaterialsIntoCollections(std::move(materials));
           });
}

Result<std::vector<gl::MaterialCollection>> loadMaterialCollections(
  const fs::FileSystem& fs,
  const MaterialConfig& materialConfig,
  const gl::CreateTextureResource& createResource,
  kdl::task_manager& taskManager,
  Logger& logger,
  std::stop_token stopToken,
  const bool cancellableQueries)
{
  if (stopToken.stop_requested())
  {
    return Error{"Material catalogue indexing cancelled"};
  }
  return loadShaders(fs, materialConfig, taskManager, logger)
         | kdl::transform([&](auto shaders) {
             return shaders | std::views::filter([&](const auto& shader) {
                      return kdl::path_has_prefix(shader.shaderPath, materialConfig.root);
                    })
                    | kdl::views::as_rvalue | kdl::ranges::to<std::vector>();
           })
         | kdl::join(loadPalette(fs, materialConfig))
         | kdl::and_then([&](auto shaders, auto palette) {
             return findAllMaterialPaths(
                      fs,
                      materialConfig,
                      shaders,
                      cancellableQueries ? stopToken : std::stop_token{})
                    | kdl::and_then([&](const auto& materialPaths) {
                        return materialPaths
                               | std::views::transform(
                                 [&](const auto& materialPath) -> Result<gl::Material> {
                                   if (stopToken.stop_requested())
                                   {
                                     return Error{
                                       "Material catalogue indexing cancelled"};
                                   }
                                   return loadMaterial(
                                     fs,
                                     materialConfig,
                                     materialPath,
                                     createResource,
                                     shaders,
                                     palette);
                                 })
                               | kdl::fold;
                      });
           })
         | kdl::transform([&](auto materials) {
             return groupMaterialsIntoCollections(std::move(materials));
           });
}

} // namespace tb::mdl

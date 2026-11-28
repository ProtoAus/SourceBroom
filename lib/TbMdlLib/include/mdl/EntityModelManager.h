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
#include "gl/ResourceId.h"
#include "mdl/EntityModel.h"
#include "mdl/ModelSpecification.h"

#include "kd/path_hash.h"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace kdl
{
class task_manager;
}

namespace tb
{
class Logger;

namespace fs
{
class FileSystem;
}

namespace gl
{
class Gl;
class MaterialRenderer;
class VboManager;
} // namespace gl

namespace mdl
{
class EntityModelFrame;
class EntityNode;
class Quake3Shader;

enum class Orientation;

struct GameInfo;

class EntityModelManager
{
private:
  const GameInfo& m_gameInfo;
  const fs::FileSystem& m_gameFileSystem;

  CreateEntityModelDataResource m_createResource;
  Logger& m_logger;
  // External Source previews must report unsupported studio versions, not fall
  // through to unrelated model loaders with borrowed manager callbacks.
  bool m_sourcePreviewOnly;

  // Cache Quake 3 shaders to use when loading models
  std::vector<Quake3Shader> m_shaders;

  mutable std::unordered_map<std::filesystem::path, EntityModel, kdl::path_hash> m_models;
  mutable std::unordered_map<ModelSpecification, std::unique_ptr<gl::MaterialRenderer>>
    m_renderers;
  mutable std::unordered_set<ModelSpecification> m_rendererMismatches;

  mutable std::vector<gl::MaterialRenderer*> m_unpreparedRenderers;
  // Paths that were asked for and are not in the mounted content, and those of them
  // already reported. A game's definitions name editor models and icons that an
  // install does not always have (Momentum's name six); that is nobody's error.
  mutable std::unordered_set<std::filesystem::path, kdl::path_hash> m_missingModels;
  mutable std::unordered_set<std::filesystem::path, kdl::path_hash> m_reportedMissing;
  uint64_t m_revision;

public:
  EntityModelManager(
    const GameInfo& gameInfo,
    const fs::FileSystem& gameFilesystem,
    CreateEntityModelDataResource createResource,
    Logger& logger,
    bool sourcePreviewOnly = false);
  ~EntityModelManager();

  void clear();
  // Changes whenever clear() destroys the models and renderers this manager handed out,
  // and is unique across all managers in the process (see nextCatalogueRevision).
  uint64_t revision() const;
  void reloadShaders(kdl::task_manager& taskManager);

  gl::MaterialRenderer* renderer(const ModelSpecification& spec) const;

  const EntityModelFrame* frame(const ModelSpecification& spec) const;
  const EntityModel* model(const std::filesystem::path& path) const;
  // Whether model() was asked for this path and the mounted content does not have it.
  bool missing(const std::filesystem::path& path) const;
  // One warning per path: for a model that an entity of the map names itself, which
  // its author can do something about, unlike a default model of the definitions.
  void warnMissing(const std::filesystem::path& path) const;

  const std::vector<const EntityModel*> findEntityModelsByTextureResourceId(
    const std::vector<gl::ResourceId>& resourceIds) const;

private:
  Result<EntityModel> loadModel(const std::filesystem::path& path) const;

public:
  void prepare(gl::Gl& gl, gl::VboManager& vboManager);

private:
  void prepareRenderers(gl::Gl& gl, gl::VboManager& vboManager);
};

} // namespace mdl
} // namespace tb

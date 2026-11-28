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

#include "mdl/EntityModelManager.h"

#include "base/Logger.h"
#include "gl/CreateResource.h"
#include "gl/MaterialIndexRangeRenderer.h"
#include "mdl/CatalogueRevision.h"
#include "mdl/EntityModel.h"
#include "mdl/GameConfig.h"
#include "mdl/GameInfo.h"
#include "mdl/LoadEntityModel.h"
#include "mdl/LoadMaterialCollections.h"
#include "mdl/LoadShaders.h"
#include "mdl/MaterialUtils.h"
#include "mdl/Quake3Shader.h"

#include "kd/contracts.h"
#include "kd/ranges/to.h"
#include "kd/result.h"

namespace tb::mdl
{
EntityModelManager::EntityModelManager(
  const GameInfo& gameInfo,
  const fs::FileSystem& gameFileSystem,
  CreateEntityModelDataResource createResource,
  Logger& logger,
  const bool sourcePreviewOnly)
  : m_gameInfo{gameInfo}
  , m_gameFileSystem{gameFileSystem}
  , m_createResource{std::move(createResource)}
  , m_logger{logger}
  , m_sourcePreviewOnly{sourcePreviewOnly}
  , m_revision{nextCatalogueRevision()}
{
}

EntityModelManager::~EntityModelManager()
{
  clear();
}

void EntityModelManager::clear()
{
  m_revision = nextCatalogueRevision();
  m_renderers.clear();
  m_models.clear();
  m_rendererMismatches.clear();
  m_missingModels.clear();
  m_reportedMissing.clear();

  m_unpreparedRenderers.clear();

  // Remove logging because it might fail when the document is already destroyed.
}

uint64_t EntityModelManager::revision() const
{
  return m_revision;
}

void EntityModelManager::reloadShaders(kdl::task_manager& taskManager)
{
  m_shaders.clear();

  m_shaders =
    loadShaders(
      m_gameFileSystem, m_gameInfo.gameConfig.materialConfig, taskManager, m_logger)
    | kdl::if_error(
      [&](const auto& e) { m_logger.error() << "Failed to reload shaders: " << e.msg; })
    | kdl::value_or(std::vector<Quake3Shader>{});
}

gl::MaterialRenderer* EntityModelManager::renderer(const ModelSpecification& spec) const
{
  if (auto* entityModel = model(spec.path))
  {
    const auto* data = entityModel->data();
    if (!data)
    {
      return nullptr;
    }
    // Intern selected model membership, so equivalent packed inputs share a
    // renderer without changing the public specification or animation frame.
    auto cacheSpec = spec;
    cacheSpec.body = static_cast<uint32_t>(data->bodySelectionIndex(spec.body));
    auto it = m_renderers.find(cacheSpec);
    if (it != std::end(m_renderers))
    {
      return it->second.get();
    }

    if (!m_rendererMismatches.contains(cacheSpec))
    {
      if (const auto* entityModelData = entityModel->data())
      {
        if (
          auto renderer =
            entityModelData->buildRenderer(spec.skinIndex, spec.frameIndex, spec.body))
        {
          const auto [pos, success] = m_renderers.emplace(cacheSpec, std::move(renderer));
          contract_assert(success);

          auto* result = pos->second.get();
          m_unpreparedRenderers.push_back(result);
          m_logger.debug() << "Constructed entity model renderer for " << spec;
          return result;
        }

        m_rendererMismatches.insert(cacheSpec);
        m_logger.error() << "Failed to construct entity model renderer for " << spec
                         << ", check the skin and frame indices";
      }
    }
  }

  return nullptr;
}

const EntityModelFrame* EntityModelManager::frame(const ModelSpecification& spec) const
{
  if (auto* entityModel = model(spec.path))
  {
    if (const auto* entityModelData = entityModel->data())
    {
      return entityModelData->frame(spec.frameIndex, spec.body);
    }
  }

  return nullptr;
}

const EntityModel* EntityModelManager::model(const std::filesystem::path& path) const
{
  if (!path.empty())
  {
    auto it = m_models.find(path);
    if (it != std::end(m_models))
    {
      return &it->second;
    }
    if (m_missingModels.contains(path))
    {
      return nullptr;
    }
    // External previews are asked for one named file and report why it failed.
    if (!m_sourcePreviewOnly && !entityModelFileExists(m_gameFileSystem, path))
    {
      m_missingModels.insert(path);
      m_logger.debug() << "Entity model is not in the mounted game content: " << path;
      return nullptr;
    }

    return loadModel(path) | kdl::transform([&](auto model) {
             const auto [pos, success] = m_models.emplace(path, std::move(model));
             contract_assert(success);

             m_logger.debug() << "Loading entity model " << path;
             return &(pos->second);
           })
           | kdl::transform_error([&](auto e) {
               m_logger.error() << e.msg;
               return nullptr;
             })
           | kdl::value();
  }

  return nullptr;
}

bool EntityModelManager::missing(const std::filesystem::path& path) const
{
  return m_missingModels.contains(path);
}

void EntityModelManager::warnMissing(const std::filesystem::path& path) const
{
  if (m_reportedMissing.insert(path).second)
  {
    m_logger.warn() << "Model not found in the mounted game content: "
                    << path.generic_string() << " (named by an entity in this map)";
  }
}

const std::vector<const EntityModel*> EntityModelManager::
  findEntityModelsByTextureResourceId(
    const std::vector<gl::ResourceId>& resourceIds) const
{
  using namespace std::ranges;

  const auto filterByResourceId =
    [resourceIdSet = std::unordered_set<gl::ResourceId>{
       resourceIds.begin(), resourceIds.end()}](const auto& model) {
      return resourceIdSet.contains(model.dataResource().id());
    };

  const auto toPointer = [](const auto& model) { return &model; };

  return m_models | views::values | views::filter(filterByResourceId)
         | views::transform(toPointer) | kdl::ranges::to<std::vector>();
}

Result<EntityModel> EntityModelManager::loadModel(
  const std::filesystem::path& modelPath) const
{
  const auto& materialConfig = m_gameInfo.gameConfig.materialConfig;

  const auto createResource = [](auto resourceLoader) {
    return gl::createResourceSync(std::move(resourceLoader));
  };

  const auto loadMaterial = [&](const auto& materialPath) {
    return mdl::loadMaterial(
             m_gameFileSystem,
             materialConfig,
             materialPath,
             createResource,
             m_shaders,
             std::nullopt)
           | kdl::or_else(makeReadMaterialErrorHandler(m_gameFileSystem, m_logger))
           | kdl::value();
  };

  return mdl::loadEntityModelAsync(
    m_gameFileSystem,
    materialConfig,
    modelPath,
    loadMaterial,
    m_createResource,
    m_logger,
    m_sourcePreviewOnly);
}

void EntityModelManager::prepare(gl::Gl& gl, gl::VboManager& vboManager)
{
  prepareRenderers(gl, vboManager);
}

void EntityModelManager::prepareRenderers(gl::Gl& gl, gl::VboManager& vboManager)
{
  for (auto* renderer : m_unpreparedRenderers)
  {
    renderer->prepare(gl, vboManager);
  }
  m_unpreparedRenderers.clear();
}
} // namespace tb::mdl

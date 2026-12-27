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

#include "ui/MapDocument.h"

#include "base/LoggingHub.h"
#include "base/PreferenceManager.h"
#include "gl/Material.h"
#include "gl/MaterialManager.h"
#include "gl/ResourceManager.h"
#include "mdl/Autosaver.h"
#include "mdl/CommandProcessor.h"
#include "mdl/EditorContext.h"
#include "mdl/EntityModelManager.h"
#include "mdl/EntityNodeBase.h"
#include "mdl/GameInfo.h"
#include "mdl/Grid.h"
#include "mdl/LinkedGroupUtils.h"
#include "mdl/LoadMaterialCollections.h"
#include "mdl/Map.h"
#include "mdl/NodeReader.h"
#include "mdl/NodeWriter.h"
#include "mdl/PortalFile.h"
#include "mdl/PushSelection.h"
#include "mdl/Selection.h"
#include "mdl/SourceEntityDirection.h"
#include "mdl/Transaction.h"
#include "mdl/UpdateLinkedGroupsHelper.h"
#include "mdl/WorldReader.h"
#include "prefs/Preferences.h"
#include "render/MapRenderer.h"

#include "kd/contracts.h"
#include "kd/filesystem_utils.h"
#include "kd/result.h"
#include "kd/string_utils.h"
#include "kd/task_manager.h"

#include "vm/polygon.h"

#include <fmt/format.h>
#include <fmt/std.h>

#include <algorithm>
#include <cstdlib>
#include <limits>
#include <string>
#include <type_traits>
#include <vector>


namespace tb::ui
{

const vm::bbox3d MapDocument::DefaultWorldBounds(-32768.0, 32768.0);

MapDocument::MapDocument(
  kdl::task_manager& taskManager, gl::ResourceManager& resourceManager)
  : m_taskManager{&taskManager}
  , m_resourceManager{&resourceManager}
  , m_loggingHub{std::make_unique<LoggingHub>()}
{
  connectObservers();
}

Result<std::unique_ptr<MapDocument>> MapDocument::createDocument(
  const mdl::EnvironmentConfig& environmentConfig,
  const mdl::GameInfo& gameInfo,
  mdl::MapFormat mapFormat,
  const vm::bbox3d& worldBounds,
  kdl::task_manager& taskManager,
  gl::ResourceManager& resourceManager)
{
  auto document = std::make_unique<MapDocument>(taskManager, resourceManager);
  return document->create(environmentConfig, gameInfo, mapFormat, worldBounds)
         | kdl::transform([&]() { return std::move(document); });
}

Result<std::unique_ptr<MapDocument>> MapDocument::loadDocument(
  const mdl::EnvironmentConfig& environmentConfig,
  const mdl::GameInfo& gameInfo,
  mdl::MapFormat mapFormat,
  const vm::bbox3d& worldBounds,
  std::filesystem::path path,
  kdl::task_manager& taskManager,
  gl::ResourceManager& resourceManager,
  const bool readOnlyVmfPreview,
  const mdl::MapLoadContext& loadContext)
{
  auto document = std::make_unique<MapDocument>(taskManager, resourceManager);
  return document->load(
           environmentConfig,
           gameInfo,
           mapFormat,
           worldBounds,
           std::move(path),
           readOnlyVmfPreview,
           loadContext)
         | kdl::transform([&]() { return std::move(document); });
}

MapDocument::~MapDocument()
{
  if (m_map)
  {
    documentWillChangeMapNotifier();
  }
  if (isPointFileLoaded())
  {
    unloadPointFile();
  }
  if (isPortalFileLoaded())
  {
    unloadPortalFile();
  }
}

Result<void> MapDocument::create(
  const mdl::EnvironmentConfig& environmentConfig,
  const mdl::GameInfo& gameInfo,
  mdl::MapFormat mapFormat,
  const vm::bbox3d& worldBounds)
{
  auto loadContext = mdl::MapLoadContext{};
  loadContext.disabledSourceMounts = storedSourceDisabledMounts(gameInfo);
  return mdl::Map::createMap(
           environmentConfig,
           gameInfo,
           pref(gameInfo.gamePathPreference),
           mapFormat,
           worldBounds,
           *m_taskManager,
           *m_resourceManager,
           logger(),
           loadContext)
         | kdl::transform([&](auto map) {
             setMap(std::move(map));
             documentWasLoadedNotifier();
           });
}

Result<void> MapDocument::load(
  const mdl::EnvironmentConfig& environmentConfig,
  const mdl::GameInfo& gameInfo,
  mdl::MapFormat mapFormat,
  const vm::bbox3d& worldBounds,
  std::filesystem::path path,
  const bool readOnlyVmfPreview,
  const mdl::MapLoadContext& givenContext)
{
  auto loadContext = givenContext;
  loadContext.disabledSourceMounts = storedSourceDisabledMounts(gameInfo);
  return mdl::Map::loadMap(
           environmentConfig,
           gameInfo,
           pref(gameInfo.gamePathPreference),
           mapFormat,
           worldBounds,
           std::move(path),
           *m_taskManager,
           *m_resourceManager,
           logger(),
           readOnlyVmfPreview,
           loadContext)
         | kdl::transform([&](auto map) {
             setMap(std::move(map));
             documentWasLoadedNotifier();
           });
}

Result<void> MapDocument::reload()
{
  return m_map->reload() | kdl::transform([&](auto map) {
           setMap(std::move(map));
           documentWasLoadedNotifier();
         });
}

void MapDocument::triggerAutosave()
{
  m_autosaver->triggerAutosave();
}

void MapDocument::setMap(std::unique_ptr<mdl::Map> map)
{
  if (m_map)
  {
    documentWillChangeMapNotifier();
  }
  contract_pre(m_mapGeneration < std::numeric_limits<uint64_t>::max());
  ++m_mapGeneration;
  m_displacementBrush = {};
  m_lightmapScale = 16;
  m_lightmapPainterActive = false;
  m_entityDirectionProperty.clear();
  entityDirectionPropertyDidChangeNotifier();
  lightmapBrushDidChangeNotifier();
  m_map = std::move(map);
  m_mapRenderer = std::make_unique<render::MapRenderer>(*m_map);
  m_autosaver = std::make_unique<mdl::Autosaver>(*m_map);

  m_map->setGamePath(pref(m_map->gameInfo().gamePathPreference));
  updateMapFromPreferences();
  connectMapObservers();
}

void MapDocument::updateMapFromPreferences()
{
  m_map->editorContext().setShowPointEntities(pref(Preferences::ShowPointEntities));
  m_map->editorContext().setShowBrushes(pref(Preferences::ShowBrushes));
  m_map->editorContext().setShowPatches(pref(Preferences::ShowPatches));
  m_map->editorContext().setShowDisplacementBrushSides(
    pref(Preferences::ShowDisplacementBrushSides));
  m_map->editorContext().setAlignmentLock(pref(Preferences::AlignmentLock));
  m_map->editorContext().setUvLock(pref(Preferences::UvLock));
}

mdl::Map& MapDocument::map()
{
  return *m_map;
}

const mdl::Map& MapDocument::map() const
{
  return *m_map;
}

uint64_t MapDocument::mapGeneration() const
{
  return m_mapGeneration;
}

void MapDocument::setLightmapScale(const int scale)
{
  if (scale >= 1 && scale <= 1024 && m_lightmapScale != scale)
  {
    m_lightmapScale = scale;
    lightmapBrushDidChangeNotifier();
  }
}

void MapDocument::setLightmapPainterActive(const bool active)
{
  if (active)
  {
    setEntityDirectionProperty({});
  }
  if (m_lightmapPainterActive != active)
  {
    m_lightmapPainterActive = active;
    lightmapBrushDidChangeNotifier();
  }
}

void MapDocument::setEntityDirectionProperty(std::string key)
{
  // Any other key needs a definition that declares it as an angle, e.g. the
  // HorizontalSpeedAngle of a trigger_setspeed.
  const auto entities =
    key.empty() ? std::vector<mdl::EntityNodeBase*>{} : map().selection().allEntities();
  if (!mdl::sourceEntityDirectionKind(key, mdl::selectEntityDefinition(entities)))
  {
    key.clear();
  }
  if (!key.empty())
  {
    setLightmapPainterActive(false);
  }
  if (m_entityDirectionProperty != key)
  {
    m_entityDirectionProperty = std::move(key);
    entityDirectionPropertyDidChangeNotifier();
  }
}

SourceDisplacementBrushSettings& MapDocument::displacementBrush()
{
  return m_displacementBrush;
}
const SourceDisplacementBrushSettings& MapDocument::displacementBrush() const
{
  return m_displacementBrush;
}

render::MapRenderer& MapDocument::mapRenderer()
{
  return *m_mapRenderer;
}

const render::MapRenderer& MapDocument::mapRenderer() const
{
  return *m_mapRenderer;
}

Logger& MapDocument::logger()
{
  return *m_loggingHub;
}

void MapDocument::reportOnDemandResourceFailure(
  const gl::ResourceId& resourceId, const std::string& error)
{
  const auto materials =
    map().materialManager().findMaterialsByTextureResourceId({resourceId});
  if (std::ranges::any_of(materials, [](const auto* material) {
        return material->usageCount() > 0;
      }))
  {
    logger().warn() << error << " (used by this map)";
  }
}

namespace
{
Preference<std::string> sourceDisabledMountsPreference(const mdl::GameInfo& gameInfo)
{
  return Preference<std::string>{
    std::filesystem::path{"Games"} / gameInfo.gameConfig.name / "Disabled Source mounts",
    ""};
}
} // namespace

std::vector<std::string> MapDocument::storedSourceDisabledMounts(
  const mdl::GameInfo& gameInfo)
{
  // Copied at once: an unset preference returns a reference into the temporary.
  const auto stored = std::string{pref(sourceDisabledMountsPreference(gameInfo))};
  auto appIds = kdl::str_split(stored, " ");
  // Whatever the file holds, only app IDs reach the content resolver.
  std::erase_if(appIds, [](const auto& appId) {
    return appId.empty() || !std::ranges::all_of(appId, [](const unsigned char c) {
             return c >= '0' && c <= '9';
           });
  });
  return appIds;
}

void MapDocument::storeSourceDisabledMounts(
  const mdl::GameInfo& gameInfo, const std::vector<std::string>& appIds)
{
  auto& prefs = PreferenceManager::instance();
  prefs.set(sourceDisabledMountsPreference(gameInfo), kdl::str_join(appIds, " "));
  prefs.saveChanges();
}

void MapDocument::setTargetLogger(Logger* targetLogger)
{
  m_loggingHub->setTargetLogger(targetLogger);
}

mdl::PointTrace* MapDocument::pointTrace()
{
  return m_pointFile ? &m_pointFile->trace : nullptr;
}

const std::vector<vm::polygon3f>* MapDocument::portals() const
{
  return m_portalFile ? &m_portalFile->portals : nullptr;
}

void MapDocument::loadPointFile(std::filesystem::path path)
{
  static_assert(
    !std::is_reference_v<decltype(path)>,
    "path must be passed by value because reloadPointFile() passes m_pointFilePath");

  if (isPointFileLoaded())
  {
    unloadPointFile();
  }

  kdl::with_istream(path, [&](auto& stream) {
    return mdl::loadPointFile(stream) | kdl::transform([&](auto trace) {
             logger().info() << "Loaded point file " << path;
             m_pointFile = PointFile{std::move(trace), std::move(path)};
             pointFileWasLoadedNotifier();
           });
  }) | kdl::transform_error([&](auto e) {
    logger().error() << "Couldn't load portal file " << path << ": " << e.msg;
    m_pointFile = {};
  });
}

bool MapDocument::isPointFileLoaded() const
{
  return m_pointFile != std::nullopt;
}

bool MapDocument::canReloadPointFile() const
{
  return isPointFileLoaded();
}

void MapDocument::reloadPointFile()
{
  contract_pre(isPointFileLoaded());

  loadPointFile(m_pointFile->path);
}

void MapDocument::unloadPointFile()
{
  contract_pre(isPointFileLoaded());

  m_pointFile = std::nullopt;

  logger().info() << "Unloaded point file";
  pointFileWasUnloadedNotifier();
}

void MapDocument::loadPortalFile(std::filesystem::path path)
{
  static_assert(
    !std::is_reference_v<decltype(path)>,
    "path must be passed by value because reloadPortalFile() passes m_portalFilePath");

  if (!mdl::canLoadPortalFile(path))
  {
    return;
  }

  if (isPortalFileLoaded())
  {
    unloadPortalFile();
  }

  kdl::with_istream(path, [&](auto& stream) {
    return mdl::loadPortalFile(stream) | kdl::transform([&](auto portalFile) {
             logger().info() << "Loaded portal file " << path;
             m_portalFile = {std::move(portalFile), std::move(path)};
             portalFileWasLoadedNotifier();
           });
  }) | kdl::transform_error([&](auto e) {
    logger().error() << "Couldn't load portal file " << path << ": " << e.msg;
    m_portalFile = std::nullopt;
  });
}

bool MapDocument::isPortalFileLoaded() const
{
  return m_portalFile != std::nullopt;
}

bool MapDocument::canReloadPortalFile() const
{
  return m_portalFile && mdl::canLoadPortalFile(m_portalFile->path);
}

void MapDocument::reloadPortalFile()
{
  contract_pre(isPortalFileLoaded());

  loadPortalFile(m_portalFile->path);
}

void MapDocument::unloadPortalFile()
{
  contract_pre(isPortalFileLoaded());

  m_portalFile = std::nullopt;

  logger().info() << "Unloaded portal file";
  portalFileWasUnloadedNotifier();
}

void MapDocument::connectObservers()
{
  m_notifierConnection += m_resourceManager->resourcesWereProcessedNotifier.connect(
    resourcesWereProcessedNotifier);

  m_notifierConnection +=
    documentWasLoadedNotifier.connect(this, &MapDocument::documentWasLoaded);

  m_notifierConnection +=
    transactionDoneNotifier.connect(this, &MapDocument::transactionDone);
  m_notifierConnection +=
    transactionUndoneNotifier.connect(this, &MapDocument::transactionUndone);

  auto& prefs = PreferenceManager::instance();
  m_notifierConnection +=
    prefs.preferenceDidChangeNotifier.connect(this, &MapDocument::preferenceDidChange);
}

void MapDocument::connectMapObservers()
{
  contract_assert(m_map != nullptr);

  m_notifierConnection += m_map->mapWasSavedNotifier.connect(documentWasSavedNotifier);
  m_notifierConnection +=
    m_map->modificationStateDidChangeNotifier.connect(modificationStateDidChangeNotifier);
  m_notifierConnection +=
    m_map->editorContextDidChangeNotifier.connect(editorContextDidChangeNotifier);
  m_notifierConnection +=
    m_map->currentLayerDidChangeNotifier.connect(currentLayerDidChangeNotifier);
  m_notifierConnection += m_map->currentMaterialNameDidChangeNotifier.connect(
    currentMaterialNameDidChangeNotifier);
  m_notifierConnection +=
    m_map->selectionWillChangeNotifier.connect(selectionWillChangeNotifier);
  m_notifierConnection +=
    m_map->selectionDidChangeNotifier.connect(selectionDidChangeNotifier);
  m_notifierConnection += m_map->nodesWereAddedNotifier.connect(nodesWereAddedNotifier);
  m_notifierConnection +=
    m_map->nodesWillBeRemovedNotifier.connect(nodesWillBeRemovedNotifier);
  m_notifierConnection +=
    m_map->nodesWereRemovedNotifier.connect(nodesWereRemovedNotifier);
  m_notifierConnection += m_map->nodesWillChangeNotifier.connect(nodesWillChangeNotifier);
  m_notifierConnection += m_map->nodesDidChangeNotifier.connect(nodesDidChangeNotifier);
  m_notifierConnection +=
    m_map->nodeVisibilityDidChangeNotifier.connect(nodeVisibilityDidChangeNotifier);
  m_notifierConnection +=
    m_map->nodeLockingDidChangeNotifier.connect(nodeLockingDidChangeNotifier);
  m_notifierConnection += m_map->groupWasOpenedNotifier.connect(groupWasOpenedNotifier);
  m_notifierConnection += m_map->groupWasClosedNotifier.connect(groupWasClosedNotifier);
  m_notifierConnection += m_map->materialCollectionsWillChangeNotifier.connect(
    materialCollectionsWillChangeNotifier);
  m_notifierConnection += m_map->materialCollectionsDidChangeNotifier.connect(
    materialCollectionsDidChangeNotifier);
  m_notifierConnection += m_map->materialUsageCountsDidChangeNotifier.connect(
    materialUsageCountsDidChangeNotifier);
  m_notifierConnection += m_map->entityDefinitionsWillChangeNotifier.connect(
    entityDefinitionsWillChangeNotifier);
  m_notifierConnection +=
    m_map->entityDefinitionsDidChangeNotifier.connect(entityDefinitionsDidChangeNotifier);
  m_notifierConnection +=
    m_map->gameFileSystemWillChangeNotifier.connect(gameFileSystemWillChangeNotifier);
  m_notifierConnection +=
    m_map->gameFileSystemDidChangeNotifier.connect(gameFileSystemDidChangeNotifier);
  m_notifierConnection += m_map->modsWillChangeNotifier.connect(modsWillChangeNotifier);
  m_notifierConnection += m_map->modsDidChangeNotifier.connect(modsDidChangeNotifier);
  m_notifierConnection +=
    m_map->triggerVisualEffectNotifier.connect(triggerVisualEffectNotifier);

  auto& grid = m_map->grid();
  m_notifierConnection += grid.gridDidChangeNotifier.connect(gridDidChangeNotifier);

  auto& commandProcessor = m_map->commandProcessor();
  m_notifierConnection += commandProcessor.commandDoNotifier.connect(commandDoNotifier);
  m_notifierConnection +=
    commandProcessor.commandDoneNotifier.connect(commandDoneNotifier);
  m_notifierConnection +=
    commandProcessor.commandDoFailedNotifier.connect(commandDoFailedNotifier);
  m_notifierConnection +=
    commandProcessor.commandUndoNotifier.connect(commandUndoNotifier);
  m_notifierConnection +=
    commandProcessor.commandUndoneNotifier.connect(commandUndoneNotifier);
  m_notifierConnection +=
    commandProcessor.commandUndoFailedNotifier.connect(commandUndoFailedNotifier);
  m_notifierConnection +=
    commandProcessor.transactionDoneNotifier.connect(transactionDoneNotifier);
  m_notifierConnection +=
    commandProcessor.transactionUndoneNotifier.connect(transactionUndoneNotifier);
}

void MapDocument::transactionDone(
  const std::string&, const bool observable, const bool isModification)
{
  if (observable && isModification)
  {
    documentDidChangeNotifier();
  }
}

void MapDocument::transactionUndone(
  const std::string&, const bool observable, const bool isModification)
{
  if (observable && isModification)
  {
    documentDidChangeNotifier();
  }
}

void MapDocument::documentWasLoaded()
{
  m_mapRenderer = std::make_unique<render::MapRenderer>(*m_map);
}

void MapDocument::preferenceDidChange(const std::filesystem::path& path)
{
  // A document's explicit content remount must survive unrelated UI preferences.
  // Deliberate edits of this profile's game path still replace its content root.
  if (
    m_map->worldNode().mapFormat() != mdl::MapFormat::SourceVMF
    || path == m_map->gameInfo().gamePathPreference.path)
  {
    m_map->setGamePath(pref(m_map->gameInfo().gamePathPreference));
  }
  updateMapFromPreferences();
}

} // namespace tb::ui

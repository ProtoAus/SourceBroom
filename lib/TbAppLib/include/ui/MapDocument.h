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

#include "base/Notifier.h"
#include "base/NotifierConnection.h"
#include "mdl/MapLoadContext.h"
#include "mdl/PointTrace.h"

#include "vm/bbox.h"
#include "vm/polygon.h"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace kdl
{
class task_manager;
} // namespace kdl

namespace tb
{
class Logger;
class LoggingHub;

namespace gl
{
class ResourceId;
class ResourceManager;
} // namespace gl

namespace mdl
{
class Autosaver;
class Command;
class Map;
class Node;
class PickResult;
class UndoableCommand;

enum class MapFormat;
enum class VisualEffect;

struct EnvironmentConfig;
struct GameInfo;
struct SelectionChange;
} // namespace mdl

namespace render
{
class MapRenderer;
}

namespace ui
{
class AsyncTaskRunner;
class CachingLogger;

struct PointFile
{
  mdl::PointTrace trace;
  std::filesystem::path path;
};

struct PortalFile
{
  std::vector<vm::polygon3f> portals;
  std::filesystem::path path;
};

// What a displacement paint stroke does. Shift at the start of a stroke swaps Raise
// and Lower, removes blend instead of adding it, and makes Level use the height
// where the stroke starts.
enum class SourceDisplacementBrushMode
{
  Raise,
  Lower,
  Level,
  Smooth,
  Blend
};

// Painting is on whenever the selection is displacement faces; these are its settings.
struct SourceDisplacementBrushSettings
{
  double radius = 64;
  // Units per dab at the brush centre, for Raise, Lower and Level.
  double amount = 4;
  SourceDisplacementBrushMode mode = SourceDisplacementBrushMode::Raise;
  // Blend added or removed per dab at the centre, 0-255.
  double alphaAmount = 16;
  // Fraction of the way to the neighbour average per dab, 0-1.
  double smoothStrength = 0.25;
  // Height above the base face that Level brings the surface to.
  double level = 0;
};

class MapDocument
{
public:
  static const vm::bbox3d DefaultWorldBounds;

  // Synchronous lifetime boundary, before replacing/destroying Map and its logger.
  Notifier<> documentWillChangeMapNotifier;
  Notifier<> documentWasLoadedNotifier;
  Notifier<> documentWasSavedNotifier;
  Notifier<> documentDidChangeNotifier;

  Notifier<> modificationStateDidChangeNotifier;

  Notifier<> editorContextDidChangeNotifier;
  Notifier<> currentLayerDidChangeNotifier;
  Notifier<> currentMaterialNameDidChangeNotifier;

  Notifier<> selectionWillChangeNotifier;
  Notifier<const mdl::SelectionChange&> selectionDidChangeNotifier;

  Notifier<const std::vector<mdl::Node*>&> nodesWereAddedNotifier;
  Notifier<const std::vector<mdl::Node*>&> nodesWillBeRemovedNotifier;
  Notifier<const std::vector<mdl::Node*>&> nodesWereRemovedNotifier;
  Notifier<const std::vector<mdl::Node*>&> nodesWillChangeNotifier;
  Notifier<const std::vector<mdl::Node*>&> nodesDidChangeNotifier;

  Notifier<const std::vector<mdl::Node*>&> nodeVisibilityDidChangeNotifier;
  Notifier<const std::vector<mdl::Node*>&> nodeLockingDidChangeNotifier;

  Notifier<> groupWasOpenedNotifier;
  Notifier<> groupWasClosedNotifier;

  Notifier<const std::vector<gl::ResourceId>&> resourcesWereProcessedNotifier;

  Notifier<> materialCollectionsWillChangeNotifier;
  Notifier<> materialCollectionsDidChangeNotifier;

  Notifier<> materialUsageCountsDidChangeNotifier;

  Notifier<> entityDefinitionsWillChangeNotifier;
  Notifier<> entityDefinitionsDidChangeNotifier;

  Notifier<> gameFileSystemWillChangeNotifier;
  Notifier<> gameFileSystemDidChangeNotifier;
  Notifier<> modsWillChangeNotifier;
  Notifier<> modsDidChangeNotifier;

  Notifier<mdl::VisualEffect> triggerVisualEffectNotifier;

  Notifier<> gridDidChangeNotifier;
  // Viewport displacement brush settings changed (inspector or paint bar).
  Notifier<> displacementBrushDidChangeNotifier;
  Notifier<> lightmapBrushDidChangeNotifier;
  Notifier<> entityDirectionPropertyDidChangeNotifier;

  Notifier<mdl::Command&> commandDoNotifier;
  Notifier<mdl::Command&> commandDoneNotifier;
  Notifier<mdl::Command&> commandDoFailedNotifier;
  Notifier<mdl::UndoableCommand&> commandUndoNotifier;
  Notifier<mdl::UndoableCommand&> commandUndoneNotifier;
  Notifier<mdl::UndoableCommand&> commandUndoFailedNotifier;
  Notifier<const std::string&, bool, bool> transactionDoneNotifier;
  Notifier<const std::string&, bool, bool> transactionUndoneNotifier;

  Notifier<> pointFileWasLoadedNotifier;
  Notifier<> pointFileWasUnloadedNotifier;

  Notifier<> portalFileWasLoadedNotifier;
  Notifier<> portalFileWasUnloadedNotifier;

private:
  // pointer so that MapDocument can be moveable
  kdl::task_manager* m_taskManager;
  gl::ResourceManager* m_resourceManager;
  std::unique_ptr<LoggingHub> m_loggingHub;

  std::unique_ptr<mdl::Map> m_map;
  SourceDisplacementBrushSettings m_displacementBrush;
  uint64_t m_mapGeneration = 0;
  int m_lightmapScale = 16;
  bool m_lightmapPainterActive = false;
  std::string m_entityDirectionProperty;
  std::unique_ptr<mdl::Autosaver> m_autosaver;

  std::optional<PointFile> m_pointFile;
  std::optional<PortalFile> m_portalFile;

  std::unique_ptr<render::MapRenderer> m_mapRenderer;

  NotifierConnection m_notifierConnection;

public:
  explicit MapDocument(
    kdl::task_manager& taskManager, gl::ResourceManager& resourceManager);

  // Observers and joined borrowers refer to a stable document address. Factories
  // move unique_ptr<MapDocument>, never a live document and its captured callbacks.
  MapDocument(MapDocument&&) = delete;
  MapDocument& operator=(MapDocument&&) = delete;

  static Result<std::unique_ptr<MapDocument>> createDocument(
    const mdl::EnvironmentConfig& environmentConfig,
    const mdl::GameInfo& gameInfo,
    mdl::MapFormat mapFormat,
    const vm::bbox3d& worldBounds,
    kdl::task_manager& taskManager,
    gl::ResourceManager& resourceManager);

  static Result<std::unique_ptr<MapDocument>> loadDocument(
    const mdl::EnvironmentConfig& environmentConfig,
    const mdl::GameInfo& gameInfo,
    mdl::MapFormat mapFormat,
    const vm::bbox3d& worldBounds,
    std::filesystem::path path,
    kdl::task_manager& taskManager,
    gl::ResourceManager& resourceManager,
    bool readOnlyVmfPreview = false,
    const mdl::MapLoadContext& loadContext = {});

  ~MapDocument();

  Result<void> create(
    const mdl::EnvironmentConfig& environmentConfig,
    const mdl::GameInfo& gameInfo,
    mdl::MapFormat mapFormat,
    const vm::bbox3d& worldBounds);

  Result<void> load(
    const mdl::EnvironmentConfig& environmentConfig,
    const mdl::GameInfo& gameInfo,
    mdl::MapFormat mapFormat,
    const vm::bbox3d& worldBounds,
    std::filesystem::path path,
    bool readOnlyVmfPreview = false,
    const mdl::MapLoadContext& loadContext = {});

  Result<void> reload();

  void triggerAutosave();

private:
  void setMap(std::unique_ptr<mdl::Map>);

  void updateMapFromPreferences();

public: // accessors and such
  mdl::Map& map();
  const mdl::Map& map() const;
  uint64_t mapGeneration() const;

  // Transient per-document UI settings, never native edit/save authority.
  int lightmapScale() const { return m_lightmapScale; }
  bool lightmapPainterActive() const { return m_lightmapPainterActive; }
  const std::string& entityDirectionProperty() const { return m_entityDirectionProperty; }
  void setEntityDirectionProperty(std::string key);
  void setLightmapScale(int scale);
  void setLightmapPainterActive(bool active);
  SourceDisplacementBrushSettings& displacementBrush();
  const SourceDisplacementBrushSettings& displacementBrush() const;

  render::MapRenderer& mapRenderer();
  const render::MapRenderer& mapRenderer() const;

  Logger& logger();
  void setTargetLogger(Logger* parentLogger);
  // An on-demand resource failed to load (gl::ProcessContext::onDemandErrorHandler).
  // Catalogue images are loaded for a face that uses them or for a picker tile. The
  // tile presents its own failure, so only what this map uses is logged.
  void reportOnDemandResourceFailure(
    const gl::ResourceId& resourceId, const std::string& error);

  // Steam app IDs of the gameinfo.txt mounts the user switched off for a game, kept
  // with its other preferences and applied whenever one of its maps is opened.
  static std::vector<std::string> storedSourceDisabledMounts(
    const mdl::GameInfo& gameInfo);
  static void storeSourceDisabledMounts(
    const mdl::GameInfo& gameInfo, const std::vector<std::string>& appIds);

public: // point file management
  mdl::PointTrace* pointTrace();
  void loadPointFile(std::filesystem::path path);
  bool isPointFileLoaded() const;
  bool canReloadPointFile() const;
  void reloadPointFile();
  void unloadPointFile();

public: // portal file management
  const std::vector<vm::polygon3f>* portals() const;
  void loadPortalFile(std::filesystem::path path);
  bool isPortalFileLoaded() const;
  bool canReloadPortalFile() const;
  void reloadPortalFile();
  void unloadPortalFile();

private: // observers
  void connectObservers();
  void connectMapObservers();

  void transactionDone(const std::string& name, bool observable, bool isModification);
  void transactionUndone(const std::string& name, bool observable, bool isModification);
  void documentWasLoaded();
  void documentWasCleared();
  void preferenceDidChange(const std::filesystem::path& preferencePath);
};

} // namespace ui
} // namespace tb

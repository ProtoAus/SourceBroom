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

#include "fs/VirtualFileSystem.h"

#include <atomic>
#include <filesystem>
#include <memory>
#include <stop_token>
#include <vector>

namespace tb
{
class Logger;

namespace mdl
{
struct EnvironmentConfig;
struct GameConfig;

class GameFileSystem : public fs::VirtualFileSystem
{
private:
  std::vector<fs::VirtualMountPointId> m_wadMountPoints;
  // Steam app IDs of gameinfo.txt mounts to leave out (see sourceSearchPaths).
  std::vector<std::string> m_disabledSourceMounts;
  std::shared_ptr<std::atomic_bool> m_initialLoadFinished =
    std::make_shared<std::atomic_bool>(false);

public:
  // Called only after initial worker jobs join, before publishing a successful Map.
  // This severs cancellation from the constructor's UI without retaining a callback.
  void finishInitialLoad()
  {
    m_initialLoadFinished->store(true, std::memory_order_release);
  }

  // Takes effect with the next initialize call; the mounted content is not touched.
  void setDisabledSourceMounts(std::vector<std::string> appIds)
  {
    m_disabledSourceMounts = std::move(appIds);
  }
  const std::vector<std::string>& disabledSourceMounts() const
  {
    return m_disabledSourceMounts;
  }

  // Source loose mounts retain a deferred-error reporter: logger must remain valid
  // for all filesystem queries, not only during these initialization calls.
  void initialize(
    const EnvironmentConfig& environmentConfig,
    const GameConfig& config,
    const std::filesystem::path& gamePath,
    const std::vector<std::filesystem::path>& additionalSearchPaths,
    Logger& logger,
    std::stop_token stopToken = {});
  // Explicit game directory is the manual override; no install is modified.
  Result<void> initializeSource(
    const std::filesystem::path& gameDirectory,
    Logger& logger,
    std::stop_token stopToken = {});
  // Explicit editor library order: first directory wins duplicate virtual paths.
  Result<void> initializeSourceLibraries(
    const std::vector<std::filesystem::path>& directories,
    Logger& logger,
    std::stop_token stopToken = {});
  void reloadWads(
    const std::filesystem::path& rootPath,
    const std::vector<std::filesystem::path>& wadSearchPaths,
    const std::vector<std::filesystem::path>& wadPaths,
    Logger& logger);

private:
  Result<void> addSourceFileSystems(
    const std::filesystem::path& gameDirectory,
    Logger& logger,
    std::stop_token stopToken);
  void addDefaultAssetPaths(
    const EnvironmentConfig& environmentConfig, const GameConfig& config, Logger& logger);
  void addGameFileSystems(
    const GameConfig& config,
    const std::filesystem::path& gamePath,
    const std::vector<std::filesystem::path>& additionalSearchPaths,
    Logger& logger);
  void addSearchPath(
    const GameConfig& config,
    const std::filesystem::path& gamePath,
    const std::filesystem::path& searchPath,
    Logger& logger,
    std::stop_token stopToken = {});
  void addFileSystemPath(
    const std::filesystem::path& path, Logger& logger, std::stop_token stopToken = {});
  void addFileSystemPackages(
    const GameConfig& config,
    const std::filesystem::path& searchPath,
    Logger& logger,
    std::stop_token stopToken = {});

  void mountWads(
    const std::filesystem::path& rootPath,
    const std::vector<std::filesystem::path>& wadSearchPaths,
    const std::vector<std::filesystem::path>& wadPaths,
    Logger& logger);
  void unmountWads();
};

} // namespace mdl
} // namespace tb

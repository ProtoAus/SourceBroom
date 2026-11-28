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

#include "mdl/GameFileSystem.h"

#include "base/Logger.h"
#include "fs/DiskFileSystem.h"
#include "fs/DiskIO.h"
#include "fs/DkPakFileSystem.h"
#include "fs/IdPakFileSystem.h"
#include "fs/LazyDiskFileSystem.h"
#include "fs/PathInfo.h"
#include "fs/TraversalMode.h"
#include "fs/VpkFileSystem.h"
#include "fs/WadFileSystem.h"
#include "fs/ZipFileSystem.h"
#include "mdl/EnvironmentConfig.h"
#include "mdl/GameConfig.h"
#include "mdl/SourceContent.h"

#include "kd/ranges/as_rvalue_view.h"
#include "kd/result_fold.h"
#include "kd/string_compare.h"
#include "kd/string_compare_natural.h"

#include <fmt/format.h>

#include <memory>
#include <ranges>

namespace tb::mdl
{

void GameFileSystem::initialize(
  const EnvironmentConfig& environmentConfig,
  const GameConfig& gameConfig,
  const std::filesystem::path& gamePath,
  const std::vector<std::filesystem::path>& additionalSearchPaths,
  Logger& logger,
  std::stop_token stopToken)
{
  unmountAll();
  m_initialLoadFinished = std::make_shared<std::atomic_bool>(false);
  if (stopToken.stop_requested())
  {
    return;
  }

  if (kdl::ci::str_is_equal(gameConfig.fileSystemConfig.packageFormat.format, "vpk"))
  {
    addDefaultAssetPaths(environmentConfig, gameConfig, logger);
    addSourceFileSystems(
      gamePath / gameConfig.fileSystemConfig.searchPath, logger, stopToken)
      | kdl::transform_error([&](auto e) {
          if (!stopToken.stop_requested())
          {
            logger.error() << "Could not mount Source content: " << e.msg;
          }
        });
    for (const auto& path : additionalSearchPaths)
    {
      if (stopToken.stop_requested())
      {
        return;
      }
      addSearchPath(gameConfig, gamePath, path, logger, stopToken);
    }
    return;
  }

  addDefaultAssetPaths(environmentConfig, gameConfig, logger);

  if (!gamePath.empty() && fs::Disk::pathInfo(gamePath) == fs::PathInfo::Directory)
  {
    addGameFileSystems(gameConfig, gamePath, additionalSearchPaths, logger);
  }
}

Result<void> GameFileSystem::initializeSource(
  const std::filesystem::path& gameDirectory, Logger& logger, std::stop_token stopToken)
{
  return initializeSourceLibraries({gameDirectory}, logger, stopToken);
}

Result<void> GameFileSystem::initializeSourceLibraries(
  const std::vector<std::filesystem::path>& directories,
  Logger& logger,
  const std::stop_token stopToken)
{
  unmountAll();
  m_initialLoadFinished = std::make_shared<std::atomic_bool>(false);
  for (auto it = directories.rbegin(); it != directories.rend(); ++it)
  {
    auto mounted = addSourceFileSystems(*it, logger, stopToken);
    if (mounted.is_error())
    {
      unmountAll();
      return mounted;
    }
  }
  return stopToken.stop_requested()
           ? Result<void>{Error{"Source content indexing cancelled"}}
           : kdl::void_success;
}

Result<void> GameFileSystem::addSourceFileSystems(
  const std::filesystem::path& gameDirectory, Logger& logger, std::stop_token stopToken)
{
  if (stopToken.stop_requested())
  {
    return Error{"Source content indexing cancelled"};
  }
  return fs::Disk::openFile(gameDirectory / "gameinfo.txt")
         | kdl::and_then([&](auto file) {
             auto reader = file->reader().buffer();
             return sourceSearchPaths(
               reader.readString(reader.size()),
               gameDirectory,
               {},
               m_disabledSourceMounts);
           })
         | kdl::and_then([&](auto paths) -> Result<void> {
             const auto mountPackage = [&](const std::filesystem::path& path) {
               return fs::Disk::openFile(path) | kdl::and_then([&](auto file) {
                        return fs::createImageFileSystem<fs::VpkFileSystem>(
                          std::move(file), path, stopToken);
                      })
                      | kdl::transform([&](auto image) {
                          image->setMetadata(fs::makeImageFileSystemMetadata(path));
                          mount("", std::move(image));
                        });
             };
             // VirtualFileSystem searches the most recently mounted filesystem first.
             for (auto it = paths.rbegin(); it != paths.rend(); ++it)
             {
               if (stopToken.stop_requested())
               {
                 return Error{"Source content indexing cancelled"};
               }
               auto path = *it;
               if (kdl::ci::str_is_equal(path.extension().string(), ".vpk"))
               {
                 if (fs::Disk::pathInfo(path) != fs::PathInfo::File)
                 {
                   path = path.parent_path() / (path.stem().string() + "_dir.vpk");
                 }
                 if (fs::Disk::pathInfo(path) != fs::PathInfo::File)
                 {
                   // gameinfo.txt lists packages an install need not have, a
                   // language pack for one; the engine skips them without a word.
                   logger.info() << "Source package not installed: " << path;
                   continue;
                 }
                 if (auto mounted = mountPackage(path); mounted.is_error())
                 {
                   return mounted;
                 }
               }
               else if (fs::Disk::pathInfo(path) == fs::PathInfo::Directory)
               {
                 // The Left 4 Dead, Portal 2 and CS:GO engine branches keep a search
                 // path's content in pak01_dir.vpk, pak02_dir.vpk, ... inside the
                 // directory and mount them without gameinfo.txt naming them. A higher
                 // number overrides a lower one, and the loose files override them all.
                 for (auto number = 1; number < 100; ++number)
                 {
                   if (stopToken.stop_requested())
                   {
                     return Error{"Source content indexing cancelled"};
                   }
                   const auto package = path / fmt::format("pak{:02}_dir.vpk", number);
                   if (fs::Disk::pathInfo(package) != fs::PathInfo::File)
                   {
                     break;
                   }
                   if (auto mounted = mountPackage(package); mounted.is_error())
                   {
                     return mounted;
                   }
                 }
                 // Only Source loose mounts are lazy. Snapshot root membership now;
                 // index a top-level subtree on demand, with ordinary DiskFileSystem
                 // case handling and explicit-reload freshness. Mount order is unchanged.
                 mount(
                   "",
                   std::make_unique<fs::LazyDiskFileSystem>(
                     path,
                     [&logger](const Error& error) {
                       logger.error() << "Could not index Source content: " << error.msg;
                     },
                     stopToken,
                     m_initialLoadFinished));
               }
               else
               {
                 logger.info() << "Source search path not present: " << path;
               }
             }
             return kdl::void_success;
           });
}

void GameFileSystem::reloadWads(
  const std::filesystem::path& rootPath,
  const std::vector<std::filesystem::path>& wadSearchPaths,
  const std::vector<std::filesystem::path>& wadPaths,
  Logger& logger)
{
  unmountWads();
  mountWads(rootPath, wadSearchPaths, wadPaths, logger);
}

void GameFileSystem::addDefaultAssetPaths(
  const EnvironmentConfig& environmentConfig, const GameConfig& config, Logger& logger)
{
  // There are two ways of providing default assets: The 'defaults/assets' folder in
  // TrenchBroom's resources folder, and the 'assets' folder in the game configuration
  // folders. We add filesystems for both types here.

  auto defaultFolderPaths = environmentConfig.defaultAssetFolderPaths;
  if (!config.path.empty())
  {
    defaultFolderPaths.push_back(config.path.parent_path());
  }

  for (const auto& defaultFolderPath : defaultFolderPaths)
  {
    const auto defaultAssetsPath = defaultFolderPath / std::filesystem::path("assets");
    if (fs::Disk::pathInfo(defaultAssetsPath) == fs::PathInfo::Directory)
    {
      addFileSystemPath(defaultAssetsPath, logger);
    }
  }
}

void GameFileSystem::addGameFileSystems(
  const GameConfig& config,
  const std::filesystem::path& gamePath,
  const std::vector<std::filesystem::path>& additionalSearchPaths,
  Logger& logger)
{
  const auto& fileSystemConfig = config.fileSystemConfig;
  addSearchPath(config, gamePath, fileSystemConfig.searchPath, logger);

  for (const auto& searchPath : additionalSearchPaths)
  {
    addSearchPath(config, gamePath, searchPath, logger);
  }
}

void GameFileSystem::addSearchPath(
  const GameConfig& config,
  const std::filesystem::path& gamePath,
  const std::filesystem::path& searchPath,
  Logger& logger,
  std::stop_token stopToken)
{
  const auto fixedPath = fs::Disk::fixPath(gamePath / searchPath);
  addFileSystemPath(fixedPath, logger, stopToken);
  if (!stopToken.stop_requested())
  {
    addFileSystemPackages(config, fixedPath, logger, stopToken);
  }
}

void GameFileSystem::addFileSystemPath(
  const std::filesystem::path& path, Logger& logger, std::stop_token stopToken)
{
  logger.info() << "Adding file system path " << path;
  mount(
    "",
    std::make_unique<fs::DiskFileSystem>(
      path,
      [&](const Error& error) {
        if (!stopToken.stop_requested())
        {
          logger.error() << "Could not index game file system: " << error.msg;
        }
      },
      stopToken));
}

namespace
{
Result<std::unique_ptr<fs::FileSystem>> createImageFileSystem(
  const std::string& packageFormat,
  const std::filesystem::path& path,
  std::stop_token stopToken)
{
  const auto setMetadataAndCast = [&](auto fs) {
    fs->setMetadata(fs::makeImageFileSystemMetadata(path));
    return std::unique_ptr<fs::FileSystem>{std::move(fs)};
  };

  if (kdl::ci::str_is_equal(packageFormat, "vpk"))
  {
    return fs::Disk::openFile(path) | kdl::and_then([&](auto file) {
             return fs::createImageFileSystem<fs::VpkFileSystem>(
               std::move(file), path, stopToken);
           })
           | kdl::transform(setMetadataAndCast);
  }
  if (kdl::ci::str_is_equal(packageFormat, "idpak"))
  {
    return fs::Disk::openFile(path) | kdl::and_then([&](auto file) {
             return fs::createImageFileSystem<fs::IdPakFileSystem>(std::move(file));
           })
           | kdl::transform(setMetadataAndCast);
  }
  else if (kdl::ci::str_is_equal(packageFormat, "dkpak"))
  {
    return fs::Disk::openFile(path) | kdl::and_then([&](auto file) {
             return fs::createImageFileSystem<fs::DkPakFileSystem>(std::move(file));
           })
           | kdl::transform(setMetadataAndCast);
  }
  else if (kdl::ci::str_is_equal(packageFormat, "zip"))
  {
    return fs::Disk::openFile(path) | kdl::and_then([&](auto file) {
             return fs::createImageFileSystem<fs::ZipFileSystem>(std::move(file));
           })
           | kdl::transform(setMetadataAndCast);
  }
  return Error{"Unknown package format: " + packageFormat};
}
} // namespace

void GameFileSystem::addFileSystemPackages(
  const GameConfig& config,
  const std::filesystem::path& searchPath,
  Logger& logger,
  std::stop_token stopToken)
{
  const auto& fileSystemConfig = config.fileSystemConfig;
  const auto& packageFormatConfig = fileSystemConfig.packageFormat;

  const auto& packageExtensions = packageFormatConfig.extensions;
  const auto& packageFormat = packageFormatConfig.format;

  if (fs::Disk::pathInfo(searchPath) == fs::PathInfo::Directory)
  {
    fs::Disk::find(
      searchPath,
      fs::TraversalMode::Flat,
      fs::makeExtensionPathMatcher(packageExtensions))
      | kdl::and_then([&](auto packagePaths) {
          if (kdl::ci::str_is_equal(packageFormat, "vpk"))
          {
            std::erase_if(packagePaths, [](const auto& path) {
              const auto stem = path.stem().string();
              return stem.size() >= 4 && stem[stem.size() - 4] == '_'
                     && std::ranges::all_of(
                       stem.substr(stem.size() - 3),
                       [](unsigned char c) { return c >= '0' && c <= '9'; });
            });
          }
          std::ranges::sort(
            packagePaths, kdl::ci::string_less_natural{}, [](const auto& p) {
              return p.string();
            });
          return packagePaths | kdl::views::as_rvalue
                 | std::views::transform([&](auto absPackagePath) -> Result<void> {
                     if (stopToken.stop_requested())
                     {
                       return Error{"Package indexing cancelled"};
                     }
                     return createImageFileSystem(
                              packageFormat, absPackagePath, stopToken)
                            | kdl::transform([&](auto fs) {
                                logger.info()
                                  << "Adding file system package "
                                  << absPackagePath.lexically_relative(searchPath);
                                mount("", std::move(fs));
                              });
                   })
                 | kdl::fold;
        })
      | kdl::transform_error([&](auto e) {
          if (!stopToken.stop_requested())
          {
            logger.error() << "Could not add file system packages: " << e.msg;
          }
        });
  }
}

void GameFileSystem::mountWads(
  const std::filesystem::path& rootPath,
  const std::vector<std::filesystem::path>& wadSearchPaths,
  const std::vector<std::filesystem::path>& wadPaths,
  Logger& logger)
{
  for (const auto& wadPath : wadPaths)
  {
    const auto resolvedWadPath = fs::Disk::resolvePath(wadSearchPaths, wadPath);
    fs::Disk::openFile(resolvedWadPath) | kdl::and_then([](auto file) {
      return fs::createImageFileSystem<fs::WadFileSystem>(std::move(file));
    }) | kdl::transform([&](auto fs) {
      fs->setMetadata(fs::makeImageFileSystemMetadata(resolvedWadPath));
      m_wadMountPoints.push_back(mount(rootPath, std::move(fs)));
    }) | kdl::transform_error([&](auto e) {
      logger.error() << "Could not load wad file at '" << wadPath << "': " << e.msg;
    });
  }
}

void GameFileSystem::unmountWads()
{
  for (const auto& id : m_wadMountPoints)
  {
    unmount(id);
  }
  m_wadMountPoints.clear();
}

} // namespace tb::mdl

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

#include "fs/FileSystem.h"

#include "fs/PathInfo.h"

#include "kd/path_utils.h"
#include "kd/ranges/as_rvalue_view.h"
#include "kd/ranges/to.h"
#include "kd/result.h"

#include <fmt/format.h>
#include <fmt/std.h>

#include <optional>
#include <ranges>
#include <string>
#include <vector>

namespace tb::fs
{

FileSystem::~FileSystem() = default;

Result<PathInfo> FileSystem::queryPathInfo(
  const std::filesystem::path& path, const std::stop_token stopToken) const
{
  if (stopToken.stop_requested())
  {
    return Error{"File system query cancelled"};
  }
  const auto info = pathInfo(path);
  if (stopToken.stop_requested())
  {
    return Error{"File system query cancelled"};
  }
  return info;
}

Result<std::vector<std::filesystem::path>> FileSystem::doFind(
  const std::filesystem::path& path,
  const TraversalMode& traversalMode,
  const std::stop_token) const
{
  return doFind(path, traversalMode);
}

Result<std::vector<std::filesystem::path>> FileSystem::find(
  const std::filesystem::path& path,
  const TraversalMode& traversalMode,
  const PathMatcher& pathMatcher) const
{
  if (path.is_absolute())
  {
    return Error{fmt::format("Path {} is absolute", path)};
  }

  if (pathInfo(path) != PathInfo::Directory)
  {
    return Error{fmt::format("Path {} does not denote a directory", path)};
  }

  return doFind(path, traversalMode) | kdl::transform([&](auto paths) {
           return paths | std::views::filter([&](const auto& p) {
                    return pathMatcher(p, [&](const auto& x) { return pathInfo(x); });
                  })
                  | kdl::views::as_rvalue | kdl::ranges::to<std::vector>();
         });
}

Result<std::vector<std::filesystem::path>> FileSystem::find(
  const std::filesystem::path& path,
  const TraversalMode& traversalMode,
  const PathMatcher& pathMatcher,
  const std::stop_token stopToken) const
{
  if (stopToken.stop_requested())
  {
    return Error{"File system query cancelled"};
  }
  if (path.is_absolute())
  {
    return Error{fmt::format("Path {} is absolute", path)};
  }
  return queryPathInfo(path, stopToken)
         | kdl::and_then(
           [&](const auto info) -> Result<std::vector<std::filesystem::path>> {
             if (info != PathInfo::Directory)
             {
               return Error{fmt::format("Path {} does not denote a directory", path)};
             }
             return doFind(path, traversalMode, stopToken)
                    | kdl::and_then(
                      [&](auto paths) -> Result<std::vector<std::filesystem::path>> {
                        auto result = std::vector<std::filesystem::path>{};
                        for (auto& p : paths)
                        {
                          if (stopToken.stop_requested())
                          {
                            return Error{"File system query cancelled"};
                          }
                          auto lookupError = std::optional<Error>{};
                          const auto matches = pathMatcher(p, [&](const auto& x) {
                            auto lookup = queryPathInfo(x, stopToken);
                            if (lookup.is_error())
                            {
                              lookupError = std::get<Error>(lookup.error());
                              return PathInfo::Unknown;
                            }
                            return lookup | kdl::value();
                          });
                          if (lookupError)
                          {
                            return *lookupError;
                          }
                          if (matches)
                          {
                            result.push_back(std::move(p));
                          }
                        }
                        if (stopToken.stop_requested())
                        {
                          return Error{"File system query cancelled"};
                        }
                        return result;
                      });
           });
}

Result<std::shared_ptr<File>> FileSystem::openFile(
  const std::filesystem::path& path) const
{
  if (path.is_absolute())
  {
    return Error{fmt::format("Path {} is absolute", path)};
  }

  if (pathInfo(path) != PathInfo::File)
  {
    return Error{fmt::format("{} not found", path)};
  }

  return doOpenFile(path);
}

WritableFileSystem::~WritableFileSystem() = default;

Result<void> WritableFileSystem::createFileAtomic(
  const std::filesystem::path& path, const std::string& contents)
{
  if (path.is_absolute())
  {
    return Error{fmt::format("Path {} is absolute", path)};
  }

  const auto tmpPath = kdl::path_add_extension(path, "tmp");
  return doCreateFile(tmpPath, contents)
         | kdl::and_then([&]() { return doMoveFile(tmpPath, path); });
}

Result<void> WritableFileSystem::createFile(
  const std::filesystem::path& path, const std::string& contents)
{
  if (path.is_absolute())
  {
    return Error{fmt::format("Path {} is absolute", path)};
  }
  return doCreateFile(path, contents);
}

Result<bool> WritableFileSystem::createDirectory(const std::filesystem::path& path)
{
  if (path.is_absolute())
  {
    return Error{fmt::format("Path {} is absolute", path)};
  }
  return doCreateDirectory(path);
}

Result<bool> WritableFileSystem::deleteFile(const std::filesystem::path& path)
{
  if (path.is_absolute())
  {
    return Error{fmt::format("Path {} is absolute", path)};
  }
  return doDeleteFile(path);
}

Result<void> WritableFileSystem::copyFile(
  const std::filesystem::path& sourcePath, const std::filesystem::path& destPath)
{
  if (sourcePath.is_absolute())
  {
    return Error{fmt::format("Path {} is absolute", sourcePath)};
  }
  if (destPath.is_absolute())
  {
    return Error{fmt::format("Path {} is absolute", destPath)};
  }
  return doCopyFile(sourcePath, destPath);
}

Result<void> WritableFileSystem::moveFile(
  const std::filesystem::path& sourcePath, const std::filesystem::path& destPath)
{
  if (sourcePath.is_absolute())
  {
    return Error{fmt::format("Path {} is absolute", sourcePath)};
  }
  if (destPath.is_absolute())
  {
    return Error{fmt::format("Path {} is absolute", destPath)};
  }
  return doMoveFile(sourcePath, destPath);
}

Result<void> WritableFileSystem::renameDirectory(
  const std::filesystem::path& sourcePath, const std::filesystem::path& destPath)
{
  if (sourcePath.is_absolute())
  {
    return Error{fmt::format("Path {} is absolute", sourcePath)};
  }
  if (destPath.is_absolute())
  {
    return Error{fmt::format("Path {} is absolute", destPath)};
  }
  return doRenameDirectory(sourcePath, destPath);
}

} // namespace tb::fs

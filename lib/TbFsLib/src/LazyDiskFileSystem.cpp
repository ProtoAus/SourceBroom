/*
 Copyright (C) 2026 SourceBroom contributors

 This file is part of TrenchBroom.

 TrenchBroom is free software: you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation, either version 3 of the License, or
 (at your option) any later version.

 TrenchBroom is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 GNU General Public License for more details.

 You should have received a copy of the GNU General Public License
 along with TrenchBroom. If not, see <http://www.gnu.org/licenses/>.
 */

#include "fs/LazyDiskFileSystem.h"

#include "fs/CachedFileTree.h"
#include "fs/DiskFileSystem.h"
#include "fs/DiskIO.h"
#include "fs/File.h"
#include "fs/PathInfo.h"
#include "fs/TraversalMode.h"

#include "kd/path_hash.h"
#include "kd/path_utils.h"
#include "kd/result.h"

#include <fmt/format.h>
#include <fmt/std.h>

#include <mutex>
#include <optional>
#include <unordered_map>

namespace tb::fs
{
namespace
{
std::filesystem::path normalizedPath(const std::filesystem::path& path)
{
  const auto normalized = path.lexically_normal();
  return normalized == "." ? std::filesystem::path{} : normalized;
}
} // namespace

struct LazyDiskFileSystem::State
{
  struct Subtree
  {
    std::shared_ptr<DiskFileSystem> fs;
    std::optional<Error> error;
  };

  // The root entries are immutable after publication; only the subtree map changes.
  DiskEntry root = DiskDirectoryEntry{{}, {}, {}};
  // Case-sensitive hosts can contain root names that collide under game lookup rules.
  // Such roots must use the original whole-tree merger, not independent shards.
  bool ambiguousNames = false;
  std::mutex mutex;
  std::unordered_map<std::filesystem::path, Subtree, kdl::path_hash> subtrees;
};

LazyDiskFileSystem::LazyDiskFileSystem(
  const std::filesystem::path& root,
  std::function<void(const Error&)> logError,
  std::stop_token stopToken,
  std::shared_ptr<const std::atomic_bool> initialLoadFinished,
  std::function<void()> indexingProgress)
  : m_root{root.lexically_normal()}
  , m_logError{std::move(logError)}
  , m_stopToken{std::move(stopToken)}
  , m_indexingProgress{std::move(indexingProgress)}
  , m_initialLoadFinished{std::move(initialLoadFinished)}
{
  std::ignore = reload() | kdl::transform_error([&](const auto& error) {
                  if (m_logError)
                  {
                    m_logError(error);
                  }
                });
}

LazyDiskFileSystem::~LazyDiskFileSystem() = default;

std::stop_token LazyDiskFileSystem::initialStopToken() const
{
  // A completed document must not inherit cancellation from its former progress UI.
  if (m_initialLoadFinished && m_initialLoadFinished->load(std::memory_order_acquire))
  {
    return {};
  }
  return m_stopToken;
}

std::shared_ptr<LazyDiskFileSystem::State> LazyDiskFileSystem::snapshot() const
{
  const auto lock = std::shared_lock{m_mutex};
  return m_state;
}

Result<std::filesystem::path> LazyDiskFileSystem::makeAbsolute(
  const std::filesystem::path& path) const
{
  const auto normalized = path.lexically_normal();
  if (kdl::path_front(normalized) == "..")
  {
    return Error{fmt::format("Failed to make absolute path of {}", path)};
  }
  return normalized.empty() ? m_root : m_root / normalized;
}

Result<void> LazyDiskFileSystem::reload()
{
  const auto stopToken = initialStopToken();
  if (stopToken.stop_requested())
  {
    return Error{"Loose content indexing cancelled"};
  }
  auto error = std::error_code{};
  auto it = std::filesystem::directory_iterator{m_root, error};
  if (
    error && error != std::errc::no_such_file_or_directory
    && error != std::errc::not_a_directory)
  {
    return Error{fmt::format("Failed to reload {}: {}", m_root, error.message())};
  }
  auto state = std::shared_ptr<State>{};
  if (!error)
  {
    state = std::make_shared<State>();
    auto& root = std::get<DiskDirectoryEntry>(state->root);
    try
    {
      for (const auto end = std::filesystem::directory_iterator{}; it != end; ++it)
      {
        if (stopToken.stop_requested())
        {
          return Error{"Loose content indexing cancelled"};
        }
        const auto name = it->path().filename();
        if (findChildEntry(root, kdl::path_to_lower(name)) != root.entries.end())
        {
          state->ambiguousNames = true;
        }
        if (it->is_directory())
        {
          addCachedEntry(root, DiskDirectoryEntry{it->path().filename(), {}, {}});
        }
        else if (it->is_regular_file())
        {
          addCachedEntry(root, DiskFileEntry{it->path().filename(), {}});
        }
      }
    }
    catch (const std::filesystem::filesystem_error& e)
    {
      // Keep the previous generation, never a partial new root.
      return Error{fmt::format("Failed to reload {}: {}", m_root, e.what())};
    }
  }

  const auto lock = std::unique_lock{m_mutex};
  m_state = std::move(state);
  return kdl::void_success;
}

Result<std::shared_ptr<DiskFileSystem>> LazyDiskFileSystem::subtree(
  const std::shared_ptr<State>& state,
  const std::filesystem::path& name,
  const std::stop_token stopToken) const
{
  auto combined = std::stop_source{};
  const auto cancel = [&] { combined.request_stop(); };
  const auto initial = std::stop_callback{initialStopToken(), cancel};
  const auto query = std::stop_callback{stopToken, cancel};
  auto error = std::optional<Error>{};
  auto fs = std::shared_ptr<DiskFileSystem>{};
  {
    const auto lock = std::lock_guard{state->mutex};
    if (stopToken.stop_requested())
    {
      return Error{"File system query cancelled"};
    }
    const auto key = kdl::path_to_lower(name);
    if (const auto it = state->subtrees.find(key); it != state->subtrees.end())
    {
      return it->second.error ? Result<std::shared_ptr<DiskFileSystem>>{*it->second.error}
                              : Result<std::shared_ptr<DiskFileSystem>>{it->second.fs};
    }
    if (combined.stop_requested())
    {
      return Error{"File system query cancelled"};
    }
    fs = std::make_shared<DiskFileSystem>(
      m_root / name,
      [&](const Error& e) { error = e; },
      combined.get_token(),
      m_indexingProgress);
    // A cancelled construction has no complete cache. Never remember it as a
    // stable empty subtree or a permanent deferred error.
    if (combined.stop_requested())
    {
      return Error{"File system query cancelled"};
    }
    state->subtrees.emplace(key, State::Subtree{fs, error});
  }
  // A reporter may reenter the filesystem. Never invoke it while holding a cache lock.
  if (error)
  {
    if (m_logError)
    {
      m_logError(*error);
    }
    return *error;
  }
  return fs;
}

PathInfo LazyDiskFileSystem::pathInfo(const std::filesystem::path& path) const
{
  return queryPathInfo(path, {}) | kdl::value_or(PathInfo::Unknown);
}

Result<PathInfo> LazyDiskFileSystem::queryPathInfo(
  const std::filesystem::path& path, const std::stop_token stopToken) const
{
  if (stopToken.stop_requested())
  {
    return Error{"File system query cancelled"};
  }
  const auto normalized = normalizedPath(path);
  if (normalized.is_absolute())
  {
    const auto info = Disk::pathInfo(normalized);
    if (stopToken.stop_requested())
    {
      return Error{"File system query cancelled"};
    }
    return info;
  }
  if (kdl::path_front(normalized) == "..")
  {
    return PathInfo::Unknown;
  }
  const auto state = snapshot();
  if (stopToken.stop_requested())
  {
    return Error{"File system query cancelled"};
  }
  if (!state)
  {
    return PathInfo::Unknown;
  }
  if (state->ambiguousNames)
  {
    return subtree(state, {}, stopToken) | kdl::and_then([&](const auto& fs) {
             return fs->queryPathInfo(normalized, stopToken);
           });
  }
  if (normalized.empty())
  {
    return PathInfo::Directory;
  }
  const auto* entry =
    findCachedEntry(kdl::path_to_lower(kdl::path_front(normalized)), state->root);
  if (!entry)
  {
    return PathInfo::Unknown;
  }
  const auto suffix = kdl::path_pop_front(normalized);
  if (suffix.empty())
  {
    return isDirectoryEntry(*entry) ? PathInfo::Directory : PathInfo::File;
  }
  if (!isDirectoryEntry(*entry))
  {
    return PathInfo::Unknown;
  }
  return subtree(state, getEntryName(*entry), stopToken)
         | kdl::and_then(
           [&](const auto& fs) { return fs->queryPathInfo(suffix, stopToken); });
}

const FileSystemMetadata* LazyDiskFileSystem::metadata(
  const std::filesystem::path&, const std::string&) const
{
  return nullptr;
}

Result<std::vector<std::filesystem::path>> LazyDiskFileSystem::doFind(
  const std::filesystem::path& path, const TraversalMode& traversalMode) const
{
  return doFind(path, traversalMode, {});
}

Result<std::vector<std::filesystem::path>> LazyDiskFileSystem::doFind(
  const std::filesystem::path& path,
  const TraversalMode& traversalMode,
  const std::stop_token stopToken) const
{
  const auto state = snapshot();
  auto result = std::vector<std::filesystem::path>{};
  if (!state)
  {
    return result;
  }
  if (state->ambiguousNames)
  {
    return subtree(state, {}, stopToken) | kdl::and_then([&](const auto& fs) {
             return fs->find(path, traversalMode, matchAnyPath, stopToken);
           });
  }
  const auto findBelow = [&](
                           const DiskEntry& entry, const auto& suffix, const auto& mode) {
    return subtree(state, getEntryName(entry), stopToken)
           | kdl::and_then([&](const auto& fs) {
               return fs->find(suffix, mode, matchAnyPath, stopToken);
             })
           | kdl::and_then([&](auto paths) -> Result<std::vector<std::filesystem::path>> {
               for (auto& p : paths)
               {
                 if (stopToken.stop_requested())
                 {
                   return Error{"File system query cancelled"};
                 }
                 p = getEntryName(entry) / p;
               }
               return paths;
             });
  };
  const auto normalized = normalizedPath(path);
  if (!normalized.empty())
  {
    const auto* entry =
      findCachedEntry(kdl::path_to_lower(kdl::path_front(normalized)), state->root);
    if (entry && isDirectoryEntry(*entry))
    {
      return findBelow(*entry, kdl::path_pop_front(normalized), traversalMode);
    }
    return result;
  }

  for (const auto& entry : std::get<DiskDirectoryEntry>(state->root).entries)
  {
    if (stopToken.stop_requested())
    {
      return Error{"File system query cancelled"};
    }
    result.push_back(getEntryName(entry));
    if (
      const auto nested = traversalMode.reduceDepth(1); nested && isDirectoryEntry(entry))
    {
      auto found = findBelow(entry, std::filesystem::path{}, *nested);
      if (found.is_error())
      {
        return std::get<Error>(found.error());
      }
      for (auto& p : std::move(found) | kdl::value())
      {
        if (stopToken.stop_requested())
        {
          return Error{"File system query cancelled"};
        }
        result.push_back(std::move(p));
      }
    }
  }
  return result;
}

Result<std::shared_ptr<File>> LazyDiskFileSystem::doOpenFile(
  const std::filesystem::path& path) const
{
  const auto state = snapshot();
  const auto normalized = normalizedPath(path);
  if (state && state->ambiguousNames)
  {
    return subtree(state, {})
           | kdl::and_then([&](const auto& fs) { return fs->openFile(normalized); });
  }
  const auto* entry =
    state ? findCachedEntry(kdl::path_to_lower(kdl::path_front(normalized)), state->root)
          : nullptr;
  if (!entry)
  {
    return Error{fmt::format("{} not found", path)};
  }
  if (isDirectoryEntry(*entry))
  {
    return subtree(state, getEntryName(*entry)) | kdl::and_then([&](const auto& fs) {
             return fs->openFile(kdl::path_pop_front(normalized));
           });
  }
  if (!kdl::path_pop_front(normalized).empty())
  {
    return Error{fmt::format("{} not found", path)};
  }
  return Disk::openFile(m_root / getEntryName(*entry))
         | kdl::transform([](auto file) { return std::static_pointer_cast<File>(file); });
}
} // namespace tb::fs

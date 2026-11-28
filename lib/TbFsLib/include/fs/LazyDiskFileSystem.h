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

#pragma once

#include "fs/FileSystem.h"

#include <atomic>
#include <filesystem>
#include <functional>
#include <memory>
#include <shared_mutex>
#include <stop_token>

namespace tb::fs
{
class DiskFileSystem;

/**
 * Read-only loose-content mount. Snapshots the immediate root on reload, then indexes
 * each top-level directory with the ordinary DiskFileSystem only when demanded.
 * Inspected subtrees (including failures) are stable until explicit reload. Uninspected
 * subtrees are snapshotted on first demand, not at construction time. Roots with
 * case-colliding names fall back to the ordinary whole-tree merger on first demand.
 *
 * Reload publishes a fresh generation atomically; in-flight readers retain their old
 * generation. No tasks outlive a query and no partially indexed subtree is published.
 * The error callback IS retained and must remain valid for this object's lifetime.
 * Deferred errors are reported once per subtree/generation, outside the cache lock.
 */
class LazyDiskFileSystem : public FileSystem
{
private:
  struct State;
  std::filesystem::path m_root;
  std::function<void(const Error&)> m_logError;
  const std::stop_token m_stopToken;
  // Runs synchronously during cold indexing under the subtree lock; must not reenter.
  std::function<void()> m_indexingProgress;
  std::shared_ptr<const std::atomic_bool> m_initialLoadFinished;
  mutable std::shared_mutex m_mutex;
  std::shared_ptr<State> m_state;

public:
  explicit LazyDiskFileSystem(
    const std::filesystem::path& root,
    std::function<void(const Error&)> logError = {},
    std::stop_token stopToken = {},
    std::shared_ptr<const std::atomic_bool> initialLoadFinished = {},
    std::function<void()> indexingProgress = {});
  ~LazyDiskFileSystem() override;

  Result<std::filesystem::path> makeAbsolute(
    const std::filesystem::path& path) const override;
  Result<void> reload() override;
  PathInfo pathInfo(const std::filesystem::path& path) const override;
  Result<PathInfo> queryPathInfo(
    const std::filesystem::path& path, std::stop_token stopToken) const override;
  const FileSystemMetadata* metadata(
    const std::filesystem::path& path, const std::string& key) const override;

private:
  std::stop_token initialStopToken() const;
  std::shared_ptr<State> snapshot() const;
  Result<std::shared_ptr<DiskFileSystem>> subtree(
    const std::shared_ptr<State>& state,
    const std::filesystem::path& name,
    std::stop_token stopToken = {}) const;
  Result<std::vector<std::filesystem::path>> doFind(
    const std::filesystem::path& path,
    const TraversalMode& traversalMode,
    std::stop_token stopToken) const override;
  Result<std::vector<std::filesystem::path>> doFind(
    const std::filesystem::path& path, const TraversalMode& traversalMode) const override;
  Result<std::shared_ptr<File>> doOpenFile(
    const std::filesystem::path& path) const override;
};
} // namespace tb::fs

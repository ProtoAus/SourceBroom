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

#include "fs/ImageFileSystem.h"

#include "fs/File.h"
#include "fs/PathInfo.h"
#include "fs/TraversalMode.h"

#include "kd/path_utils.h"

#include <fmt/format.h>
#include <fmt/std.h>

#include <cassert>
#include <memory>
#include <mutex>
#include <shared_mutex>

namespace tb::fs
{

ImageFileSystemBase::ImageFileSystemBase()
  : m_root{ImageDirectoryEntry{{}, {}, {}}}
{
}

ImageFileSystemBase::ImageFileSystemBase(ImageFileSystemBase&& other) noexcept
  : m_root{std::move(other.m_root)}
  , m_metadata{std::move(other.m_metadata)}
  , m_mutex{std::move(other.m_mutex)}
{
  // leave other in the same usable state a default-constructed instance would be in,
  // rather than with a null m_mutex that would make any locked method on it UB
  other.m_mutex = std::make_unique<std::shared_mutex>();
}

ImageFileSystemBase& ImageFileSystemBase::operator=(ImageFileSystemBase&& other) noexcept
{
  m_root = std::move(other.m_root);
  m_metadata = std::move(other.m_metadata);
  m_mutex = std::move(other.m_mutex);
  other.m_mutex = std::make_unique<std::shared_mutex>();
  return *this;
}

ImageFileSystemBase::~ImageFileSystemBase() = default;

Result<std::filesystem::path> ImageFileSystemBase::makeAbsolute(
  const std::filesystem::path& path) const
{
  return Result<std::filesystem::path>{"/" / path};
}

Result<void> ImageFileSystemBase::reload()
{
  const auto lock = std::unique_lock{*m_mutex};
  m_root = ImageDirectoryEntry{{}, {}, {}};
  return doReadDirectory();
}

void ImageFileSystemBase::setMetadata(
  std::unordered_map<std::string, FileSystemMetadata> metadata)
{
  m_metadata = std::move(metadata);
}

void ImageFileSystemBase::addFile(const std::filesystem::path& path, GetImageFile getFile)
{
  auto& directoryEntry = findOrCreateCachedDirectory(
    path.parent_path(), std::get<ImageDirectoryEntry>(m_root));

  addFile(directoryEntry, path.filename(), std::move(getFile));
}

void ImageFileSystemBase::addFile(
  ImageDirectoryEntry& directoryEntry,
  const std::filesystem::path& filename,
  GetImageFile getFile)
{
  auto name = filename;
  auto nameLC = kdl::path_to_lower(name);
  if (
    const auto entryIt = findChildEntry(directoryEntry, nameLC);
    entryIt != directoryEntry.entries.end())
  {
    *entryIt = ImageFileEntry{std::move(name), std::move(getFile)};
  }
  else
  {
    addCachedEntry(directoryEntry, ImageFileEntry{std::move(name), std::move(getFile)});
  }
}

PathInfo ImageFileSystemBase::pathInfo(const std::filesystem::path& path) const
{
  const auto lock = std::shared_lock{*m_mutex};
  const auto* entry = findCachedEntry(kdl::path_to_lower(path), m_root);
  return entry ? isDirectoryEntry(*entry) ? PathInfo::Directory : PathInfo::File
               : PathInfo::Unknown;
}

const FileSystemMetadata* ImageFileSystemBase::metadata(
  const std::filesystem::path& path, const std::string& key) const
{
  const auto lock = std::shared_lock{*m_mutex};
  if (findCachedEntry(kdl::path_to_lower(path), m_root))
  {
    if (const auto it = m_metadata.find(key); it != m_metadata.end())
    {
      return &it->second;
    }
  }
  return nullptr;
}

Result<std::vector<std::filesystem::path>> ImageFileSystemBase::doFind(
  const std::filesystem::path& path, const TraversalMode& traversalMode) const
{
  return doFind(path, traversalMode, {});
}

Result<std::vector<std::filesystem::path>> ImageFileSystemBase::doFind(
  const std::filesystem::path& path,
  const TraversalMode& traversalMode,
  const std::stop_token stopToken) const
{
  const auto lock = std::shared_lock{*m_mutex};
  auto result = std::vector<std::filesystem::path>{};
  const auto progress = stopToken.stop_possible()
                          ? std::function<void()>{[this] { queryTraversalProgress(); }}
                          : std::function<void()>{};
  withCachedEntry(
    kdl::path_to_lower(path),
    m_root,
    {},
    [&](const ImageEntry& entry, const std::filesystem::path& entryPath) {
      collectCachedEntries(
        entry, entryPath, 0, traversalMode, result, stopToken, progress);
    });
  if (stopToken.stop_requested())
  {
    return Error{"File system query cancelled"};
  }
  return result;
}

Result<std::shared_ptr<File>> ImageFileSystemBase::doOpenFile(
  const std::filesystem::path& path) const
{
  const auto lock = std::shared_lock{*m_mutex};
  const auto* entry = findCachedEntry(kdl::path_to_lower(path), m_root);
  if (!entry)
  {
    return Error{fmt::format("{} not found", path)};
  }
  if (const auto* fileEntry = std::get_if<ImageFileEntry>(entry))
  {
    return fileEntry->payload();
  }
  return Error{fmt::format("Cannot open directory entry at {}", path)};
}

std::unordered_map<std::string, FileSystemMetadata> makeImageFileSystemMetadata(
  std::filesystem::path imageFilePath)
{
  return {
    {FileSystemMetadataKeys::ImageFilePath, FileSystemMetadata{imageFilePath}},
  };
}

} // namespace tb::fs

/*
 Copyright (C) 2026 SourceBroom contributors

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

#include "fs/VpkFileSystem.h"

#include "fs/DiskIO.h"
#include "fs/File.h"
#include "fs/ReaderException.h"

#include "kd/string_format.h"

#include <fmt/format.h>

#include <algorithm>
#include <filesystem>
#include <optional>
#include <string>
#include <unordered_map>

namespace tb::fs
{
VpkFileSystem::VpkFileSystem(
  std::shared_ptr<File> file, std::filesystem::path path, std::stop_token stopToken)
  : ImageFileSystem{std::move(file)}
  , m_path{std::move(path)}
  , m_stopToken{std::move(stopToken)}
{
}

Result<void> VpkFileSystem::doReadDirectory()
{
  try
  {
    if (m_stopToken.stop_requested())
    {
      return Error{"VPK indexing cancelled"};
    }
    auto reader = m_file->reader();
    if (reader.readUnsignedInt<uint32_t>() != 0x55aa1234)
    {
      return Error{"Invalid VPK signature"};
    }
    const auto version = reader.readUnsignedInt<uint32_t>();
    if (version != 1 && version != 2)
    {
      return Error{"Unsupported VPK version"};
    }
    const auto treeSize = reader.readSize<uint32_t>();
    const auto headerSize = version == 1 ? 12u : 28u;
    if (treeSize > 64 * 1024 * 1024)
    {
      return Error{"VPK directory exceeds 64 MiB limit"};
    }
    if (headerSize > reader.size() || treeSize > reader.size() - headerSize)
    {
      return Error{"VPK directory exceeds archive"};
    }
    auto tree = reader.subReaderFromBegin(headerSize, treeSize).buffer();
    const auto embeddedSize =
      version == 2 ? reader.readSize<uint32_t>() : reader.size() - headerSize - treeSize;
    if (embeddedSize > reader.size() - headerSize - treeSize)
    {
      return Error{"VPK embedded data exceeds archive"};
    }
    const auto string = [&]() {
      if (m_stopToken.stop_requested())
      {
        throw ReaderException{"VPK indexing cancelled"};
      }
      auto s = std::string{};
      while (const auto c = tree.readChar<char>())
      {
        if ((s.size() & 255u) == 0 && m_stopToken.stop_requested())
        {
          throw ReaderException{"VPK indexing cancelled"};
        }
        s += c;
      }
      return s;
    };
    // Many thousands of entries share the same numbered archive. Own its path once,
    // rather than formatting/converting and allocating it in every file closure.
    auto archives =
      std::unordered_map<unsigned int, std::shared_ptr<const std::filesystem::path>>{};
    const auto archiveStem = m_path.stem().string();
    const auto archiveParent = m_path.parent_path();
    for (auto ext = string(); !ext.empty(); ext = string())
    {
      for (auto dir = string(); !dir.empty(); dir = string())
      {
        auto* directory = static_cast<ImageDirectoryEntry*>(nullptr);
        auto previousParent = std::filesystem::path{};
        // Directory entry validated and resolved for this tree directory by its first
        // plain file name. Later plain names share its parent and checks, so they skip
        // building, splitting and validating a whole path (most of indexing's cost).
        auto* plainDirectory = static_cast<ImageDirectoryEntry*>(nullptr);
        for (auto name = string(); !name.empty(); name = string())
        {
          tree.readUnsignedInt<uint32_t>(); // CRC is not an authenticity check.
          const auto preloadSize = tree.readSize<uint16_t>();
          const auto archive = tree.readUnsignedInt<uint16_t>();
          const auto offset = tree.readSize<uint32_t>();
          const auto length = tree.readSize<uint32_t>();
          if (
            archive == 0x7fff
            && (offset > embeddedSize || length > embeddedSize - offset))
          {
            return Error{"VPK entry exceeds embedded data section"};
          }
          if (tree.readUnsignedInt<uint16_t>() != 0xffff)
          {
            return Error{"Invalid VPK entry terminator"};
          }
          auto preload = std::string(preloadSize, '\0');
          tree.read(preload.data(), preloadSize);
          auto fileName = kdl::str_to_lower(name + (ext == " " ? "" : "." + ext));
          // A colon can make a name a root name on Windows ("c:name"), which the
          // full validation below refuses.
          const auto plainName = fileName != "." && fileName != ".."
                                 && fileName.find_first_of("/\\:") == std::string::npos;
          auto filename = std::filesystem::path{};
          auto parent = std::optional<std::filesystem::path>{};
          if (plainName && plainDirectory)
          {
            filename = std::move(fileName);
          }
          else
          {
            const auto path = std::filesystem::path{kdl::str_to_lower(
              (dir == " " ? "" : dir + "/") + name + (ext == " " ? "" : "." + ext))};
            if (path.has_root_path())
            {
              return Error{"Absolute VPK entry path"};
            }
            for (const auto& part : path)
            {
              if (part == "..")
              {
                return Error{"Parent traversal in VPK entry"};
              }
            }
            parent = path.parent_path();
            filename = path.filename();
          }
          auto archivePath = std::shared_ptr<const std::filesystem::path>{};
          if (archive != 0x7fff && length)
          {
            if (!archiveStem.ends_with("_dir"))
            {
              return Error{"VPK requires a _dir archive path"};
            }
            const auto [it, inserted] = archives.try_emplace(archive);
            if (inserted)
            {
              it->second = std::make_shared<const std::filesystem::path>(
                archiveParent
                / fmt::format(
                  "{}_{:03}.vpk",
                  archiveStem.substr(0, archiveStem.size() - 4),
                  archive));
            }
            archivePath = it->second;
          }
          if (parent)
          {
            // Resolve the grouped parent once. A nonstandard name containing separators
            // still works: refresh before changing parents, since ancestor vectors can
            // move.
            if (!directory || *parent != previousParent)
            {
              directory = &findOrCreateCachedDirectory(
                *parent, std::get<ImageDirectoryEntry>(m_root));
              previousParent = *parent;
              // Creating directories can move sibling entries; only this one is current.
              plainDirectory = nullptr;
            }
            if (plainName)
            {
              plainDirectory = directory;
            }
          }
          else
          {
            directory = plainDirectory;
          }
          const auto start = archive == 0x7fff ? headerSize + treeSize + offset : offset;
          addFile(
            *directory,
            filename,
            [file = m_file,
             archivePath,
             archive,
             start,
             length,
             preload = std::move(preload)]() -> Result<std::shared_ptr<File>> {
              // Metadata alone can refuse this asset; do not demand its chunk first.
              // Keep admission deferred until file demand, not directory indexing.
              constexpr size_t MaxAssetBytes = 256 * 1024 * 1024;
              if (length > MaxAssetBytes - preload.size())
              {
                return Error{"VPK asset exceeds 256 MiB budget"};
              }
              const auto read =
                [&](std::shared_ptr<File> source) -> Result<std::shared_ptr<File>> {
                try
                {
                  if (
                    length && (start > source->size() || length > source->size() - start))
                  {
                    return Error{"VPK entry exceeds archive data"};
                  }
                  auto data =
                    source->reader().subReaderFromBegin(length ? start : 0, length);
                  auto buffer = std::make_unique<char[]>(preload.size() + length);
                  std::ranges::copy(preload, buffer.get());
                  data.read(buffer.get() + preload.size(), length);
                  return std::static_pointer_cast<File>(
                    std::make_shared<OwningBufferFile>(
                      std::move(buffer), preload.size() + length));
                }
                catch (const ReaderException& e)
                {
                  return Error{e.what()};
                }
              };
              if (archive == 0x7fff || !length)
              {
                return read(file);
              }
              return Disk::openFile(*archivePath) | kdl::and_then(read);
            });
        }
      }
    }
    if (!tree.eof())
    {
      return Error{"Trailing VPK directory bytes"};
    }
    m_stopToken = {};
    return kdl::void_success;
  }
  catch (const ReaderException& e)
  {
    return Error{e.what()};
  }
}
} // namespace tb::fs

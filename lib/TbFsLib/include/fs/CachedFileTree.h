/*
 Copyright (C) 2026 Kristian Duske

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

#include "fs/TraversalMode.h"

#include "kd/overload.h"
#include "kd/path_hash.h"
#include "kd/path_utils.h"

#include <filesystem>
#include <functional>
#include <stop_token>
#include <type_traits>
#include <unordered_map>
#include <variant>
#include <vector>

namespace tb::fs
{

/** A cached, case-insensitively-searchable directory tree, shared by all FileSystem
 * implementations that build their whole directory structure once (on construction or
 * reload()) and answer queries from that cache instead of the backing storage. `Payload`
 * is whatever a leaf (file) entry needs to carry to answer an open request later - e.g.
 * a lazy loader for archive-backed file systems, or nothing at all
 * (`std::monostate`) for file systems that just reconstruct a real path and reopen it.
 */
template <typename Payload>
struct CachedFileEntry
{
  std::filesystem::path name;
  Payload payload;
};

template <typename Payload>
struct CachedDirectoryEntry;

template <typename Payload>
using CachedEntry = std::variant<CachedDirectoryEntry<Payload>, CachedFileEntry<Payload>>;

template <typename Payload>
struct CachedDirectoryEntry
{
  std::filesystem::path name;
  std::vector<CachedEntry<Payload>> entries;
  std::unordered_map<std::filesystem::path, size_t, kdl::path_hash> entryMapLC;
};

template <typename Payload>
const std::filesystem::path& getEntryName(const CachedEntry<Payload>& entry)
{
  return std::visit(
    [](const auto& x) -> const std::filesystem::path& { return x.name; }, entry);
}

template <typename Payload>
bool isDirectoryEntry(const CachedEntry<Payload>& entry)
{
  return std::visit(
    kdl::overload(
      [](const CachedDirectoryEntry<Payload>&) { return true; },
      [](const CachedFileEntry<Payload>&) { return false; }),
    entry);
}

template <typename Payload>
CachedEntry<Payload>& addCachedEntry(
  CachedDirectoryEntry<Payload>& parent,
  std::type_identity_t<CachedEntry<Payload>>&& entry)
{
  parent.entryMapLC[kdl::path_to_lower(getEntryName(entry))] = parent.entries.size();
  parent.entries.push_back(std::move(entry));
  return parent.entries.back();
}

template <typename DirEntry>
auto findChildEntry(DirEntry& directoryEntry, const std::filesystem::path& nameLC)
{
  using difftype =
    typename std::decay_t<decltype(directoryEntry.entries)>::difference_type;

  const auto entryIndexIt = directoryEntry.entryMapLC.find(nameLC);
  return entryIndexIt != directoryEntry.entryMapLC.end()
           ? std::next(directoryEntry.entries.begin(), difftype(entryIndexIt->second))
           : directoryEntry.entries.end();
}

template <typename Payload, typename F>
auto withCachedEntry(
  const std::filesystem::path& searchPathLC,
  const CachedEntry<Payload>& currentEntry,
  const std::filesystem::path& currentPath,
  const F& f,
  decltype(f(
    std::declval<const CachedEntry<Payload>&>(),
    std::declval<const std::filesystem::path&>())) defaultResult)
{
  if (searchPathLC.empty())
  {
    return f(currentEntry, currentPath);
  }

  return std::visit(
    kdl::overload(
      [&](const CachedDirectoryEntry<Payload>& directoryEntry) {
        const auto nameLC = kdl::path_front(searchPathLC);
        const auto entryIt = findChildEntry(directoryEntry, nameLC);

        return entryIt != directoryEntry.entries.end()
                 ? withCachedEntry(
                     kdl::path_pop_front(searchPathLC),
                     *entryIt,
                     currentPath / getEntryName(*entryIt),
                     f,
                     defaultResult)
                 : defaultResult;
      },
      [&](const CachedFileEntry<Payload>&) { return defaultResult; }),
    currentEntry);
}

template <typename Payload, typename F>
void withCachedEntry(
  const std::filesystem::path& searchPathLC,
  const CachedEntry<Payload>& currentEntry,
  const std::filesystem::path& currentPath,
  const F& f)
{
  if (searchPathLC.empty())
  {
    f(currentEntry, currentPath);
  }
  else
  {
    std::visit(
      kdl::overload(
        [&](const CachedDirectoryEntry<Payload>& directoryEntry) {
          const auto nameLC = kdl::path_front(searchPathLC);
          const auto entryIt = findChildEntry(directoryEntry, nameLC);

          if (entryIt != directoryEntry.entries.end())
          {
            withCachedEntry(
              kdl::path_pop_front(searchPathLC),
              *entryIt,
              currentPath / getEntryName(*entryIt),
              f);
          }
        },
        [&](const CachedFileEntry<Payload>&) {}),
      currentEntry);
  }
}

template <typename Payload>
const CachedEntry<Payload>* findCachedEntry(
  const std::filesystem::path& pathLC, const CachedEntry<Payload>& parent)
{
  // The caller needs the entry, not its reconstructed true-cased path. Walking
  // components directly avoids allocating every remaining suffix and prefix for
  // every VPK/material lookup.
  auto* current = &parent;
  for (const auto& nameLC : pathLC)
  {
    if (nameLC.empty())
    {
      continue;
    }
    const auto* directory = std::get_if<CachedDirectoryEntry<Payload>>(current);
    if (!directory)
    {
      return nullptr;
    }
    const auto entry = findChildEntry(*directory, nameLC);
    if (entry == directory->entries.end())
    {
      return nullptr;
    }
    current = &*entry;
  }
  return current;
}

template <typename Payload>
CachedDirectoryEntry<Payload>& findOrCreateCachedDirectory(
  const std::filesystem::path& path, CachedDirectoryEntry<Payload>& parent)
{
  auto* current = &parent;
  for (const auto& name : path)
  {
    if (name.empty())
    {
      continue;
    }
    const auto nameLC = kdl::path_to_lower(name);
    const auto entry = findChildEntry(*current, nameLC);
    if (entry == current->entries.end())
    {
      current = &std::get<CachedDirectoryEntry<Payload>>(
        addCachedEntry(*current, CachedDirectoryEntry<Payload>{name, {}, {}}));
    }
    else
    {
      if (!isDirectoryEntry(*entry))
      {
        *entry = CachedDirectoryEntry<Payload>{name, {}, {}};
      }
      current = &std::get<CachedDirectoryEntry<Payload>>(*entry);
    }
  }
  return *current;
}

template <typename Payload>
void collectCachedEntries(
  const CachedEntry<Payload>& entry,
  const std::filesystem::path& entryPath,
  const size_t depth,
  const TraversalMode& traversalMode,
  std::vector<std::filesystem::path>& result,
  const std::stop_token stopToken = {},
  const std::function<void()>& traversalProgress = {})
{
  if (stopToken.stop_requested())
  {
    return;
  }
  if (!traversalMode.depth || depth <= *traversalMode.depth)
  {
    std::visit(
      kdl::overload(
        [&](const CachedDirectoryEntry<Payload>& directoryEntry) {
          for (const auto& childEntry : directoryEntry.entries)
          {
            if (stopToken.stop_requested())
            {
              return;
            }
            // Optional synchronous observer for deterministic traversal controls.
            // The caller still owns any tree lock; the observer must not mutate or
            // reenter.
            if (traversalProgress)
            {
              traversalProgress();
            }
            if (stopToken.stop_requested())
            {
              return;
            }
            const auto childPath = entryPath / getEntryName(childEntry);
            result.push_back(childPath);
            collectCachedEntries(
              childEntry,
              childPath,
              depth + 1,
              traversalMode,
              result,
              stopToken,
              traversalProgress);
          }
        },
        [](const CachedFileEntry<Payload>&) {}),
      entry);
  }
}

} // namespace tb::fs

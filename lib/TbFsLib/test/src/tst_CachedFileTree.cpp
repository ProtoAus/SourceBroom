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

#include "fs/CachedFileTree.h"
#include "fs/TraversalMode.h"

#include "kd/path_utils.h"

#include <filesystem>
#include <optional>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers.hpp>
#include <catch2/matchers/catch_matchers_vector.hpp>

namespace tb::fs
{
namespace
{

using TestFileEntry = CachedFileEntry<int>;
using TestDirectoryEntry = CachedDirectoryEntry<int>;
using TestEntry = CachedEntry<int>;

TestEntry makeRoot()
{
  return TestDirectoryEntry{{}, {}, {}};
}

void insertFile(TestEntry& root, const std::filesystem::path& path, const int payload)
{
  auto& directoryEntry =
    findOrCreateCachedDirectory(path.parent_path(), std::get<TestDirectoryEntry>(root));
  addCachedEntry(directoryEntry, TestFileEntry{path.filename(), payload});
}

} // namespace

TEST_CASE("CachedFileTree")
{
  SECTION("cancelled cached traversal leaves the warm tree reusable")
  {
    auto root = makeRoot();
    insertFile(root, "Dir/File.txt", 1);
    auto stop = std::stop_source{};
    stop.request_stop();
    auto result = std::vector<std::filesystem::path>{};
    collectCachedEntries(root, {}, 0, TraversalMode::Recursive, result, stop.get_token());
    CHECK(result.empty());
    collectCachedEntries(root, {}, 0, TraversalMode::Recursive, result);
    CHECK(result.size() == 2);
  }

  SECTION("cached traversal observes a mid-walk stop before visiting the remainder")
  {
    auto root = makeRoot();
    insertFile(root, "Dir/First.txt", 1);
    insertFile(root, "Dir/Second.txt", 2);
    insertFile(root, "Other.txt", 3);
    auto stop = std::stop_source{};
    auto visited = size_t{0};
    auto result = std::vector<std::filesystem::path>{};
    collectCachedEntries(
      root, {}, 0, TraversalMode::Recursive, result, stop.get_token(), [&] {
        if (++visited == 3)
        {
          stop.request_stop();
        }
      });
    CHECK(stop.stop_requested());
    CHECK(visited == 3);
    CHECK((result == std::vector<std::filesystem::path>{"Dir", "Dir/First.txt"}));
    result.clear();
    collectCachedEntries(root, {}, 0, TraversalMode::Recursive, result);
    CHECK(result.size() == 4);
  }

  SECTION("findOrCreateCachedDirectory")
  {
    SECTION("builds intermediate directories")
    {
      auto root = makeRoot();
      auto& dir =
        findOrCreateCachedDirectory("a/b/c", std::get<TestDirectoryEntry>(root));
      CHECK(dir.name == "c");

      const auto* aEntry = findCachedEntry(kdl::path_to_lower("a"), root);
      REQUIRE(aEntry != nullptr);
      CHECK(isDirectoryEntry(*aEntry));

      const auto* bEntry = findCachedEntry(kdl::path_to_lower("a/b"), root);
      REQUIRE(bEntry != nullptr);
      CHECK(isDirectoryEntry(*bEntry));

      const auto* cEntry = findCachedEntry(kdl::path_to_lower("a/b/c"), root);
      REQUIRE(cEntry != nullptr);
      CHECK(isDirectoryEntry(*cEntry));
    }

    SECTION("is idempotent")
    {
      auto root = makeRoot();
      findOrCreateCachedDirectory("a/b", std::get<TestDirectoryEntry>(root));
      findOrCreateCachedDirectory("a/b", std::get<TestDirectoryEntry>(root));

      const auto& rootDir = std::get<TestDirectoryEntry>(root);
      REQUIRE(rootDir.entries.size() == 1);

      const auto& aDir = std::get<TestDirectoryEntry>(rootDir.entries.front());
      CHECK(aDir.entries.size() == 1);
    }

    SECTION("replaces a file entry that collides with a directory path")
    {
      auto root = makeRoot();
      insertFile(root, "a", 1);

      const auto* fileEntry = findCachedEntry(kdl::path_to_lower("a"), root);
      REQUIRE(fileEntry != nullptr);
      CHECK(!isDirectoryEntry(*fileEntry));

      findOrCreateCachedDirectory("a/b", std::get<TestDirectoryEntry>(root));

      const auto* dirEntry = findCachedEntry(kdl::path_to_lower("a"), root);
      REQUIRE(dirEntry != nullptr);
      CHECK(isDirectoryEntry(*dirEntry));

      const auto* bEntry = findCachedEntry(kdl::path_to_lower("a/b"), root);
      REQUIRE(bEntry != nullptr);
      CHECK(isDirectoryEntry(*bEntry));
    }
  }

  SECTION("findCachedEntry")
  {
    auto root = makeRoot();
    insertFile(root, "SomeDir/File.txt", 1);

    const auto* entry = findCachedEntry(kdl::path_to_lower("somedir/file.txt"), root);
    REQUIRE(entry != nullptr);
    CHECK(getEntryName(*entry) == "File.txt");

    CHECK(findCachedEntry(kdl::path_to_lower("somedir/missing.txt"), root) == nullptr);
  }

  SECTION("entry-only lookup agrees with true-path traversal")
  {
    auto root = makeRoot();
    insertFile(root, "Mixed/Deep/File.txt", 42);
    findOrCreateCachedDirectory("Empty/", std::get<TestDirectoryEntry>(root));
    for (const auto* name :
         {"",
          "Mixed",
          "mixed/",
          "MIXED/DEEP",
          "mixed/deep/FILE.TXT",
          "mixed/deep/file.txt/",
          "mixed/deep/file.txt/child",
          "mixed/missing",
          "Empty",
          "empty/",
          "/mixed",
          "./mixed",
          "mixed/../Empty"})
    {
      const auto path = kdl::path_to_lower(name);
      const auto* expected = withCachedEntry(
        path,
        root,
        {},
        [](const TestEntry& entry, const std::filesystem::path&) { return &entry; },
        static_cast<const TestEntry*>(nullptr));
      CAPTURE(name);
      CHECK(findCachedEntry(path, root) == expected);
    }
  }

  SECTION("directory growth preserves case, payloads and collision indexes")
  {
    auto root = makeRoot();
    auto& rootDir = std::get<TestDirectoryEntry>(root);
    for (int i = 0; i < 512; ++i)
    {
      insertFile(root, "Materials/Pack" + std::to_string(i) + "/Sub/File.txt", i);
    }
    for (int i = 0; i < 512; ++i)
    {
      const auto path =
        std::filesystem::path{"materials/pack" + std::to_string(i) + "/sub/file.txt"};
      const auto* file = findCachedEntry(path, root);
      REQUIRE(file);
      CHECK(std::get<TestFileEntry>(*file).payload == i);
    }
    auto& directory =
      findOrCreateCachedDirectory("MATERIALS/pack0/sub/file.txt/", rootDir);
    CHECK(directory.name == "file.txt");
    CHECK(isDirectoryEntry(*findCachedEntry("materials/pack0/sub/file.txt", root)));
    CHECK(getEntryName(*findCachedEntry("materials", root)) == "Materials");
  }

  SECTION("findChildEntry")
  {
    auto root = makeRoot();
    insertFile(root, "File.txt", 1);

    auto& rootDir = std::get<TestDirectoryEntry>(root);
    const auto entryIt = findChildEntry(rootDir, std::filesystem::path{"file.txt"});
    REQUIRE(entryIt != rootDir.entries.end());
    CHECK(getEntryName(*entryIt) == "File.txt");

    CHECK(
      findChildEntry(rootDir, std::filesystem::path{"missing.txt"})
      == rootDir.entries.end());
  }

  SECTION("withCacheEntry")
  {
    SECTION("locates an entry and reports its payload")
    {
      auto root = makeRoot();
      insertFile(root, "a/File.txt", 42);

      const auto payload = withCachedEntry(
        kdl::path_to_lower("a/file.txt"),
        root,
        std::filesystem::path{},
        [](const TestEntry& entry, const std::filesystem::path&) {
          return std::get<TestFileEntry>(entry).payload;
        },
        -1);

      CHECK(payload == 42);
    }

    SECTION("accumulates the true stored case")
    {
      auto root = makeRoot();
      insertFile(root, "SomeDir/File.txt", 1);

      const auto path = withCachedEntry(
        kdl::path_to_lower("somedir/file.txt"),
        root,
        std::filesystem::path{},
        [](
          const TestEntry&, const std::filesystem::path& entryPath) { return entryPath; },
        std::filesystem::path{});

      CHECK(path == "SomeDir/File.txt");
    }

    SECTION("yields the default result for a missing path")
    {
      auto root = makeRoot();
      insertFile(root, "a/file.txt", 1);

      const auto payload = withCachedEntry(
        kdl::path_to_lower("a/missing.txt"),
        root,
        std::filesystem::path{},
        [](const TestEntry& entry, const std::filesystem::path&) {
          return std::get<TestFileEntry>(entry).payload;
        },
        -1);

      CHECK(payload == -1);
    }

    SECTION("invokes the callback for a case-mismatched path with the true stored case")
    {
      auto root = makeRoot();
      insertFile(root, "SomeDir/File.txt", 1);

      auto calledPath = std::optional<std::filesystem::path>{};
      withCachedEntry(
        kdl::path_to_lower("SOMEDIR/FILE.TXT"),
        root,
        std::filesystem::path{},
        [&](const TestEntry&, const std::filesystem::path& entryPath) {
          calledPath = entryPath;
        });

      REQUIRE(calledPath.has_value());
      CHECK(*calledPath == "SomeDir/File.txt");
    }

    SECTION("does not invoke the callback for a missing path")
    {
      auto root = makeRoot();
      insertFile(root, "a/file.txt", 1);

      auto called = false;
      withCachedEntry(
        kdl::path_to_lower("a/missing.txt"),
        root,
        std::filesystem::path{},
        [&](const TestEntry&, const std::filesystem::path&) { called = true; });

      CHECK(!called);
    }
  }

  SECTION("collectCachedEntries")
  {
    SECTION("recursively enumerates with true-cased paths")
    {
      auto root = makeRoot();
      insertFile(root, "SomeDir/File1.txt", 1);
      insertFile(root, "SomeDir/NestedDir/File2.txt", 2);
      insertFile(root, "OtherFile.txt", 3);

      auto result = std::vector<std::filesystem::path>{};
      collectCachedEntries(root, {}, 0, TraversalMode::Recursive, result);

      CHECK_THAT(
        result,
        Catch::Matchers::UnorderedEquals(
          std::vector<std::filesystem::path>{
            "SomeDir",
            "SomeDir/File1.txt",
            "SomeDir/NestedDir",
            "SomeDir/NestedDir/File2.txt",
            "OtherFile.txt",
          }));
    }

    SECTION("respects TraversalMode::Flat / depth limits")
    {
      auto root = makeRoot();
      insertFile(root, "SomeDir/File1.txt", 1);
      insertFile(root, "SomeDir/NestedDir/File2.txt", 2);
      insertFile(root, "OtherFile.txt", 3);

      auto result = std::vector<std::filesystem::path>{};
      collectCachedEntries(root, {}, 0, TraversalMode::Flat, result);

      CHECK_THAT(
        result,
        Catch::Matchers::UnorderedEquals(
          std::vector<std::filesystem::path>{
            "SomeDir",
            "OtherFile.txt",
          }));
    }
  }
}

} // namespace tb::fs

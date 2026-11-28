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

/* Newly authored VPK fixtures; no game content. */
#include "fs/File.h"
#include "fs/FileSystem.h"
#include "fs/PathInfo.h"
#include "fs/TestEnvironment.h"
#include "fs/TraversalMode.h"
#include "fs/VpkFileSystem.h"

#include "kd/result.h"

#include <chrono>
#include <cstring>
#include <fstream>
#include <functional>
#include <map>
#include <stop_token>
#include <string>

#include <catch2/catch_test_macros.hpp>
namespace tb::fs
{
namespace
{
class ObservedVpkFileSystem : public VpkFileSystem
{
public:
  using VpkFileSystem::VpkFileSystem;
  std::function<void()> onTraversal;

protected:
  void queryTraversalProgress() const override
  {
    if (onTraversal)
    {
      onTraversal();
    }
  }
};
} // namespace
TEST_CASE("VpkFileSystem")
{
  std::string tree;
  const auto word = [&](uint32_t value, size_t bytes) {
    for (size_t i = 0; i < bytes; ++i)
    {
      tree += static_cast<char>(value >> (i * 8));
    }
  };
  tree.append("txt\0 \0control\0", 14);
  word(0, 4);
  word(3, 2);
  word(0x7fff, 2);
  word(0, 4);
  word(4, 4);
  word(0xffff, 2);
  tree.append("A\0B", 3);
  tree.append(3, '\0');
  auto data = std::string{};
  const auto header = [&](uint32_t value) {
    for (size_t i = 0; i < 4; ++i)
    {
      data += static_cast<char>(value >> (i * 8));
    }
  };
  header(0x55aa1234);
  header(1);
  header(static_cast<uint32_t>(tree.size()));
  data += tree;
  data += "body";
  const auto open = [&](std::filesystem::path archivePath = {}) {
    auto bytes = std::make_unique<char[]>(data.size());
    std::memcpy(bytes.get(), data.data(), data.size());
    return createImageFileSystem<VpkFileSystem>(
      std::make_shared<OwningBufferFile>(std::move(bytes), data.size()),
      std::move(archivePath));
  };
  SECTION("embedded data and binary preload concatenate exactly")
  {
    auto image = open() | kdl::value();
    const auto file = image->openFile("control.txt") | kdl::value();
    REQUIRE(file->size() == 7);
    auto bytes = std::string(7, '\0');
    file->reader().read(bytes.data(), bytes.size());
    CHECK(bytes == std::string("A\0Bbody", 7));
  }
  SECTION("numbered archive plus preload and missing archive diagnostic")
  {
    const auto root = std::filesystem::temp_directory_path() /
      ("sourcebroom-vpk-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    struct Cleanup
    {
      std::filesystem::path path;
      ~Cleanup()
      {
        std::error_code ec;
        std::filesystem::remove_all(path, ec);
      }
    } cleanup{root};
    std::filesystem::create_directories(root);
    data[32] = 0;
    data[33] = 0;
    std::ofstream{root / "test_000.vpk", std::ios::binary} << "body";
    auto image = open(root / "test_dir.vpk") | kdl::value();
    auto file = image->openFile("control.txt") | kdl::value();
    auto contents = std::string(7, '\0');
    file->reader().read(contents.data(), contents.size());
    CHECK(contents == std::string("A\0Bbody", 7));
    file.reset();
    std::ofstream{root / "test_000.vpk", std::ios::binary} << "bo";
    CHECK(image->openFile("control.txt").is_error());
    std::filesystem::remove(root / "test_000.vpk");
    CHECK(image->openFile("control.txt").is_error());
    std::ofstream{root / "test_000.vpk", std::ios::binary} << "body";
    for (size_t i = 38; i < 42; ++i)
    {
      data[i] = static_cast<char>(0xff);
    }
    auto oversized = open(root / "test_dir.vpk") | kdl::value();
    CHECK(oversized->openFile("control.txt").is_error());
    data[38] = 4;
    data[39] = 0;
    data[40] = 0;
    data[41] = 0;
    for (size_t i = 34; i < 38; ++i)
    {
      data[i] = static_cast<char>(0xff);
    }
    auto badOffset = open(root / "test_dir.vpk") | kdl::value();
    CHECK(badOffset->openFile("control.txt").is_error());
  }
  SECTION("v2 directory header")
  {
    data[4] = 2;
    data.insert(12, 16, '\0');
    data[12] = 4;
    CHECK(open().is_success());
    data[12] = 3;
    CHECK(open().is_error());
  }
  SECTION("buffer-backed tree length must be checked before making a subreader")
  {
    data.resize(12);
    data[8] = 0;
    data[9] = 0;
    data[10] = 1;
    data[11] = 0;
    CHECK(open().is_error());
    data[4] = 2;
    CHECK(open().is_error());
  }
  SECTION("bad headers and truncation are errors")
  {
    data[0] = 0;
    CHECK(open().is_error());
    data[0] = 0x34;
    data[4] = 54;
    CHECK(open().is_error());
    data[4] = 1;
    data.resize(15);
    CHECK(open().is_error());
  }
}
TEST_CASE("VPK grouped insertion retains complete paths, guards and archive lifetimes")
{
  struct Entry
  {
    std::string name;
    std::string preload;
    uint16_t archive = 0x7fff;
    uint32_t length = 0;
  };
  struct Group
  {
    std::string directory;
    std::vector<Entry> entries;
  };
  const auto pack = [](const std::vector<Group>& groups) {
    auto tree = std::string{};
    const auto number = [&](uint32_t n, size_t bytes) {
      for (size_t b = 0; b < bytes; ++b)
      {
        tree += static_cast<char>(n >> (b * 8));
      }
    };
    for (const auto& group : groups)
    {
      tree.append("txt\0", 4);
      tree += group.directory;
      tree += '\0';
      for (const auto& entry : group.entries)
      {
        tree += entry.name;
        tree += '\0';
        number(0, 4);
        number(static_cast<uint32_t>(entry.preload.size()), 2);
        number(entry.archive, 2);
        number(0, 4);
        number(entry.length, 4);
        number(0xffff, 2);
        tree += entry.preload;
      }
      tree.append(2, '\0');
    }
    tree += '\0';
    auto bytes = std::string{};
    for (const auto n : {uint32_t{0x55aa1234}, uint32_t{1}, uint32_t(tree.size())})
    {
      for (size_t b = 0; b < 4; ++b)
      {
        bytes += static_cast<char>(n >> (b * 8));
      }
    }
    return bytes + tree;
  };
  const auto open = [&](
                      const std::vector<Group>& groups,
                      std::filesystem::path path = {},
                      std::stop_token stopToken = {}) {
    const auto data = pack(groups);
    auto bytes = std::make_unique<char[]>(data.size());
    std::memcpy(bytes.get(), data.data(), data.size());
    return createImageFileSystem<ObservedVpkFileSystem>(
      std::make_shared<OwningBufferFile>(std::move(bytes), data.size()),
      std::move(path),
      stopToken);
  };
  const auto read = [](const auto& image, const auto& path) {
    const auto file = image->openFile(path) | kdl::value();
    return file->reader().readString(file->size());
  };

  SECTION(
    "many parent reallocations, changed parents within a group, and exact duplicates")
  {
    auto groups = std::vector<Group>{};
    auto expected = std::map<std::string, std::string>{};
    for (auto i = 0; i < 128; ++i)
    {
      const auto directory = "materials/folder" + std::to_string(i);
      const auto entries = std::vector<Entry>{
        {"a", "first"},
        {"b", "second"},
        {"nested/c", "third"},
        {"d", "fourth"},
        {"nested/e", "fifth"}};
      groups.push_back({directory, entries});
      for (const auto& entry : entries)
      {
        expected[directory + "/" + entry.name + ".txt"] = entry.preload;
      }
    }
    groups.push_back({"MATERIALS/FOLDER0", {{"A", "last duplicate wins"}}});
    groups.push_back({" ", {{"root", "root bytes"}}});
    expected["materials/folder0/a.txt"] = "last duplicate wins";
    expected["root.txt"] = "root bytes";
    const auto image = open(groups) | kdl::value();
    const auto files =
      image->find(
        "",
        TraversalMode::Recursive,
        [](const auto& path, const auto& info) { return info(path) == PathInfo::File; })
      | kdl::value();
    REQUIRE(files.size() == expected.size());
    for (const auto& path : files)
    {
      REQUIRE(expected.contains(path.generic_string()));
      CHECK(read(image, path) == expected.at(path.generic_string()));
    }
    CHECK(read(image, "MATERIALS/FOLDER0/A.TXT") == "last duplicate wins");
  }
  SECTION(
    "owned shared chunk paths survive indexing and retain independent archive indices")
  {
    auto env = TestEnvironment{};
    const auto image =
      open(
        {{"materials",
          {{"one", "1:", 0, 4}, {"two", "2:", 0, 4}, {"three", "3:", 1, 5}}}},
        env.dir() / "test_dir.vpk")
      | kdl::value();
    // Indexing must not demand chunks; they deliberately do not exist until now.
    env.createFile("test_000.vpk", "body");
    env.createFile("test_001.vpk", "other");
    CHECK(read(image, "materials/one.txt") == "1:body");
    CHECK(read(image, "materials/two.txt") == "2:body");
    CHECK(read(image, "materials/three.txt") == "3:other");
  }
  SECTION("oversized metadata refuses before demanding a numbered chunk")
  {
    constexpr uint32_t MaxAssetBytes = 256u * 1024u * 1024u;
    auto env = TestEnvironment{};
    const auto image = open(
                         {{"materials",
                           {{"oversized", "pre", 0, MaxAssetBytes - 2},
                            {"huge", "", 0, 0xffffffffu},
                            {"boundary", "pre", 0, MaxAssetBytes - 3},
                            {"valid", "pre", 0, 4}}}},
                         env.dir() / "test_dir.vpk")
                       | kdl::value();
    // Admission stays deferred: even refused assets remain in the complete index.
    const auto& fileSystem = static_cast<const FileSystem&>(*image);
    REQUIRE(fileSystem.pathInfo("materials/oversized.txt") == PathInfo::File);
    REQUIRE(fileSystem.pathInfo("materials/huge.txt") == PathInfo::File);
    const auto budgetError = std::string{"VPK asset exceeds 256 MiB budget"};
    for (const auto chunkPresent : {false, true})
    {
      INFO("chunk present: " << chunkPresent);
      if (chunkPresent)
      {
        env.createFile("test_000.vpk", "body");
      }
      for (const auto* path : {"materials/oversized.txt", "materials/huge.txt"})
      {
        const auto result = image->openFile(path);
        REQUIRE(result.is_error());
        CHECK(std::get<Error>(result.error()).msg == budgetError);
      }
      // Exactly at the existing combined preload/body budget is not oversized.
      // This tiny fixture must still fail missing-chunk or archive-range checks.
      const auto boundary = image->openFile("materials/boundary.txt");
      REQUIRE(boundary.is_error());
      CHECK(std::get<Error>(boundary.error()).msg != budgetError);
      if (chunkPresent)
      {
        CHECK(std::get<Error>(boundary.error()).msg == "VPK entry exceeds archive data");
        CHECK(read(image, "materials/valid.txt") == "prebody");
      }
      else
      {
        CHECK(image->openFile("materials/valid.txt").is_error());
      }
    }
  }
  SECTION("public cancellable traversal interrupts inside the cached VPK tree")
  {
    const auto image =
      open(
        {{"models/props",
          {{"a", "a"}, {"b", "b"}, {"c", "c"}, {"nested/d", "d"}, {"nested/e", "e"}}}})
      | kdl::value();
    const auto expected = image->find("MODELS", TraversalMode::Recursive);
    REQUIRE(expected.is_success());
    auto stop = std::stop_source{};
    auto visited = size_t{0};
    auto matched = size_t{0};
    image->onTraversal = [&] {
      if (++visited == 3)
      {
        stop.request_stop();
      }
    };
    const auto cancelled = image->find(
      "MODELS",
      TraversalMode::Recursive,
      [&](const auto&, const auto&) {
        ++matched;
        return true;
      },
      stop.get_token());
    REQUIRE(cancelled.is_error());
    CHECK(std::get<Error>(cancelled.error()).msg.find("cancelled") != std::string::npos);
    CHECK(visited == 3);
    CHECK(matched == 0); // No partially collected vector reaches the matcher.
    CHECK(image->find("MODELS", TraversalMode::Recursive, matchAnyPath, stop.get_token())
            .is_error());
    CHECK(visited == 3);
    auto fresh = std::stop_source{};
    visited = 0;
    image->onTraversal = [&] { ++visited; };
    CHECK(
      image->find("MODELS", TraversalMode::Recursive, matchAnyPath, fresh.get_token())
      == expected);
    CHECK(visited == expected.value().size());
    visited = 0;
    CHECK(image->find("MODELS", TraversalMode::Recursive) == expected);
    CHECK(visited == 0); // Legacy traversal is unchanged and has no observer callback.
    CHECK(
      image->find("MODELS", TraversalMode::Recursive, matchAnyPath, std::stop_token{})
      == expected);
    CHECK(visited == 0);
    CHECK(read(image, "MODELS/PROPS/NESTED/D.TXT") == "d");
    REQUIRE(image->reload().is_success());
    CHECK(
      image->find("MODELS", TraversalMode::Recursive, matchAnyPath, fresh.get_token())
      == expected);
  }
  SECTION("initial cancellation is not published or retained after successful indexing")
  {
    const auto groups = std::vector<Group>{{"materials", {{"one", "payload"}}}};
    auto stop = std::stop_source{};
    stop.request_stop();
    const auto cancelled = open(groups, {}, stop.get_token());
    REQUIRE(cancelled.is_error());
    CHECK(std::get<Error>(cancelled.error()).msg.find("cancelled") != std::string::npos);
    auto fresh = std::stop_source{};
    auto image = open(groups, {}, fresh.get_token()) | kdl::value();
    fresh.request_stop();
    REQUIRE(image->reload().is_success());
    CHECK(read(image, "materials/one.txt") == "payload");
  }
  SECTION("path validation is never bypassed by a reused grouped parent")
  {
    for (const auto* name : {"../escape", "nested/../../escape"})
    {
      CHECK(open({{"materials", {{"safe", "safe"}, {name, "bad"}}}}).is_error());
    }
    CHECK(open({{"../outside", {{"bad", "bad"}}}}).is_error());
    CHECK(open({{"/outside", {{"bad", "bad"}}}}).is_error());
    // Names without a separator reuse the directory that the first one resolved, so
    // these are the entries that skip the full path validation.
#ifdef _WIN32
    // "c:name" has a root name on Windows only; there it must refuse like a first entry.
    CHECK(open({{" ", {{"safe", "safe"}, {"c:escape", "bad"}}}}).is_error());
#else
    CHECK(open({{" ", {{"safe", "safe"}, {"c:plain", "ok"}}}}).is_success());
#endif
  }
  SECTION("plain names keep their directory around names that carry their own")
  {
    // "nested/c" re-resolves the parent; "d" and "e" must land back in the group's own
    // directory, not in the one the previous entry resolved.
    const auto image =
      open(
        {{"models/props", {{"a", "a"}, {"nested/c", "c"}, {"d", "d"}, {"e", "e"}}},
         {"materials", {{"x", "x"}, {"y", "y"}}}})
      | kdl::value();
    CHECK(read(image, "models/props/a.txt") == "a");
    CHECK(read(image, "models/props/nested/c.txt") == "c");
    CHECK(read(image, "models/props/d.txt") == "d");
    CHECK(read(image, "models/props/e.txt") == "e");
    CHECK(read(image, "materials/x.txt") == "x");
    CHECK(read(image, "materials/y.txt") == "y");
    CHECK(image->openFile("models/props/nested/d.txt").is_error());
    CHECK(image->openFile("models/props/x.txt").is_error());
  }
}
} // namespace tb::fs

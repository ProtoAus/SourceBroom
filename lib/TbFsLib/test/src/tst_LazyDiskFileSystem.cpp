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

#include "fs/DiskFileSystem.h"
#include "fs/File.h"
#include "fs/LazyDiskFileSystem.h"
#include "fs/PathInfo.h"
#include "fs/TestEnvironment.h"
#include "fs/TraversalMode.h"
#include "fs/VirtualFileSystem.h"

#include "kd/result.h"

#include <algorithm>
#include <atomic>
#include <thread>

#include <catch2/catch_test_macros.hpp>

namespace tb::fs
{
namespace
{
std::string contents(const FileSystem& fs, const std::filesystem::path& path)
{
  const auto result = fs.openFile(path);
  REQUIRE(result.is_success());
  const auto file = result | kdl::value();
  return file->reader().readString(file->size());
}
} // namespace

TEST_CASE("LazyDiskFileSystem")
{
  auto env = TestEnvironment{};
  env.createFile("Root.txt", "root");
  env.createDirectory("Materials/Sub");
  env.createFile("Materials/Sub/Wall.vmt", "wall");
  env.createFile("Materials/Floor.vmt", "floor");
  env.createDirectory("Empty");

  SECTION("same complete paths, true casing, depths and payloads as the eager mount")
  {
    const auto eager = DiskFileSystem{env.dir()};
    const auto lazy = LazyDiskFileSystem{env.dir()};
    for (const auto* path :
         {"", ".", "materials", "MATERIALS/sub", "Materials/../Materials"})
    {
      for (const auto& mode :
           {TraversalMode::Flat, TraversalMode{1}, TraversalMode::Recursive})
      {
        auto expected = eager.find(path, mode) | kdl::value();
        auto actual = lazy.find(path, mode) | kdl::value();
        std::ranges::sort(expected);
        std::ranges::sort(actual);
        CHECK(actual == expected);
      }
    }
    for (const auto* path :
         {"",
          ".",
          "Empty",
          "materials/",
          "materials/sub/",
          "Root.txt",
          "ROOT.TXT/child",
          "missing",
          "materials/../Root.txt",
          "../Root.txt",
          "materials/../../Root.txt"})
    {
      CAPTURE(path);
      CHECK(lazy.pathInfo(path) == eager.pathInfo(path));
      CHECK(lazy.makeAbsolute(path) == eager.makeAbsolute(path));
    }
    CHECK(contents(lazy, "ROOT.TXT") == "root");
    CHECK(contents(lazy, "materials/SUB/WALL.VMT") == "wall");
    CHECK(lazy.openFile("Materials").is_error());
    CHECK(lazy.openFile("../Root.txt").is_error());
    CHECK(lazy.openFile(env.dir() / "Root.txt").is_error());
    CHECK(lazy.find(env.dir(), TraversalMode::Recursive).is_error());
    CHECK(lazy.metadata("Materials/Sub/Wall.vmt", "any") == nullptr);
  }

  SECTION("case-colliding root names retain the eager merger on case-sensitive hosts")
  {
    env.createDirectory("materials");
    env.createFile("materials/other.vmt", "other");
    const auto eager = DiskFileSystem{env.dir()};
    const auto lazy = LazyDiskFileSystem{env.dir()};
    auto expected = eager.find("", TraversalMode::Recursive) | kdl::value();
    auto actual = lazy.find("", TraversalMode::Recursive) | kdl::value();
    std::ranges::sort(expected);
    std::ranges::sort(actual);
    CHECK(actual == expected);
    CHECK(lazy.pathInfo("MATERIALS/other.vmt") == PathInfo::File);
    CHECK(lazy.pathInfo("materials/sub/wall.vmt") == PathInfo::File);
  }

  SECTION("directory symlinks and broken links match ordinary disk mounts")
  {
    env.createSymLink("Materials", "Linked");
    env.createSymLink("Absent", "Broken");
    const auto lazy = LazyDiskFileSystem{env.dir()};
    CHECK(lazy.pathInfo("Broken") == PathInfo::Unknown);
    CHECK(lazy.pathInfo("Linked") == PathInfo::Directory);
    CHECK(contents(lazy, "linked/sub/wall.vmt") == "wall");
    const auto eager = DiskFileSystem{env.dir()};
    CHECK(
      lazy.find("linked", TraversalMode::Recursive)
      == eager.find("linked", TraversalMode::Recursive));
  }

  SECTION("root and inspected subtree membership stays stable until reload")
  {
    auto fs = LazyDiskFileSystem{env.dir()};
    CHECK(fs.pathInfo("Materials/Floor.vmt") == PathInfo::File);
    CHECK(fs.pathInfo("Materials/new.vmt") == PathInfo::Unknown);
    env.createFile("Materials/new.vmt", "new");
    env.createDirectory("NewRoot");
    env.createFile("NewRoot/new.txt", "new root");
    REQUIRE(env.remove("Materials/Floor.vmt"));
    CHECK(fs.pathInfo("Materials/new.vmt") == PathInfo::Unknown);
    CHECK(fs.pathInfo("Materials/Floor.vmt") == PathInfo::File);
    CHECK(fs.pathInfo("NewRoot/new.txt") == PathInfo::Unknown);
    REQUIRE(fs.reload().is_success());
    CHECK(fs.pathInfo("Materials/Floor.vmt") == PathInfo::Unknown);
    CHECK(contents(fs, "Materials/new.vmt") == "new");
    CHECK(contents(fs, "NewRoot/new.txt") == "new root");
  }

  SECTION(
    "unused subtrees are deferred, including errors; failures never publish partial data")
  {
    env.createDirectory("Unused");
    env.createFile("Unused/partial.txt", "must not leak a partial index");
    env.createSymLink("Unused/loop", "Unused/loop");
    auto errors = std::vector<std::string>{};
    auto reentered = false;
    auto* instance = static_cast<LazyDiskFileSystem*>(nullptr);
    auto fs = LazyDiskFileSystem{env.dir(), [&](const Error& error) {
                                   errors.push_back(error.msg);
                                   if (instance)
                                   {
                                     reentered =
                                       instance->pathInfo("Root.txt") == PathInfo::File;
                                   }
                                 }};
    instance = &fs;
    CHECK(errors.empty());
    CHECK(fs.pathInfo("Unused") == PathInfo::Directory);
    CHECK(fs.find("", TraversalMode::Flat).is_success());
    CHECK(contents(fs, "Materials/Sub/Wall.vmt") == "wall");
    CHECK(errors.empty());
    CHECK(fs.find("Unused", TraversalMode::Recursive).is_error());
    REQUIRE(errors.size() == 1);
    CHECK(reentered);
    CHECK(fs.pathInfo("Unused/partial.txt") == PathInfo::Unknown);
    CHECK(fs.find("", TraversalMode::Recursive).is_error());
    CHECK(errors.size() == 1);
    REQUIRE(env.remove("Unused/loop"));
    // Failure is a cached result, not a repeated synchronous scan on each query.
    CHECK(fs.pathInfo("Unused/partial.txt") == PathInfo::Unknown);
    REQUIRE(fs.reload().is_success());
    CHECK(contents(fs, "Unused/partial.txt") == "must not leak a partial index");
    CHECK(errors.size() == 1);
  }

  SECTION("uninspected subtrees snapshot on first demand, not at construction")
  {
    auto fs = LazyDiskFileSystem{env.dir()};
    CHECK(fs.pathInfo("Materials") == PathInfo::Directory);
    env.createFile("Materials/late.vmt", "late");
    CHECK(contents(fs, "Materials/late.vmt") == "late");
    env.createFile("Materials/later.vmt", "later");
    CHECK(fs.pathInfo("Materials/later.vmt") == PathInfo::Unknown);
    REQUIRE(fs.reload().is_success());
    CHECK(contents(fs, "Materials/later.vmt") == "later");
  }

  SECTION("failed root reload retains the prior generation and reports initial errors")
  {
    auto fs = LazyDiskFileSystem{env.dir()};
    CHECK(contents(fs, "Materials/Sub/Wall.vmt") == "wall");
    env.createSymLink("loop", "loop");
    env.createFile("new.txt", "new");
    CHECK(fs.reload().is_error());
    CHECK(fs.pathInfo("new.txt") == PathInfo::Unknown);
    CHECK(contents(fs, "Materials/Sub/Wall.vmt") == "wall");
    auto errors = std::vector<std::string>{};
    auto failed =
      LazyDiskFileSystem{env.dir(), [&](const Error& e) { errors.push_back(e.msg); }};
    REQUIRE(errors.size() == 1);
    CHECK(failed.pathInfo("") == PathInfo::Unknown);
    REQUIRE(env.remove("loop"));
    REQUIRE(failed.reload().is_success());
    CHECK(contents(failed, "new.txt") == "new");
  }

  SECTION("missing root is refreshed explicitly")
  {
    auto fs = LazyDiskFileSystem{env.dir() / "NotYet"};
    CHECK(fs.pathInfo("") == PathInfo::Unknown);
    env.createDirectory("NotYet");
    env.createFile("NotYet/file.txt", "new");
    CHECK(fs.pathInfo("file.txt") == PathInfo::Unknown);
    REQUIRE(fs.reload().is_success());
    CHECK(contents(fs, "file.txt") == "new");
  }

  SECTION("virtual mounts keep last-mounted precedence and fallback")
  {
    auto override = TestEnvironment{};
    override.createDirectory("Materials");
    override.createFile("Materials/Floor.vmt", "override");
    auto fs = VirtualFileSystem{};
    fs.mount("", std::make_unique<LazyDiskFileSystem>(env.dir()));
    const auto id = fs.mount("", std::make_unique<LazyDiskFileSystem>(override.dir()));
    CHECK(contents(fs, "materials/floor.vmt") == "override");
    CHECK(contents(fs, "materials/sub/wall.vmt") == "wall");
    auto found = fs.find("materials", TraversalMode::Recursive) | kdl::value();
    std::ranges::sort(found);
    CHECK(
      found
      == std::vector<std::filesystem::path>{
        "Materials/Floor.vmt", "Materials/Sub", "Materials/Sub/Wall.vmt"});
    REQUIRE(fs.unmount(id));
    CHECK(contents(fs, "materials/floor.vmt") == "floor");
  }

  SECTION("concurrent first demand and reload use complete retained generations")
  {
    auto fs = LazyDiskFileSystem{env.dir()};
    auto healthy = std::atomic_bool{true};
    auto readers = std::vector<std::thread>{};
    for (auto i = 0; i < 4; ++i)
    {
      readers.emplace_back([&] {
        for (auto n = 0; n < 64; ++n)
        {
          const auto file = fs.openFile("materials/sub/wall.vmt");
          const auto found = fs.find("Materials", TraversalMode::Recursive);
          if (file.is_error() || found.is_error() || (found | kdl::value()).size() != 3)
          {
            healthy = false;
          }
        }
      });
    }
    for (auto n = 0; n < 64; ++n)
    {
      REQUIRE(fs.reload().is_success());
    }
    for (auto& reader : readers)
    {
      reader.join();
    }
    CHECK(healthy.load());
  }
}
TEST_CASE(
  "Lazy initial indexing cancellation retains old generation and can retire its token")
{
  auto env = TestEnvironment{};
  env.createDirectory("materials");
  env.createFile("materials/probe.vmt", "original");
  auto stop = std::stop_source{};
  auto completed = std::make_shared<std::atomic_bool>(false);
  auto errors = std::vector<std::string>{};
  auto fs = LazyDiskFileSystem{
    env.dir(),
    [&](const Error& error) { errors.push_back(error.msg); },
    stop.get_token(),
    completed};
  REQUIRE(fs.pathInfo("materials/probe.vmt") == PathInfo::File);
  env.createFile("new.txt", "new");
  stop.request_stop();
  CHECK(fs.reload().is_error());
  CHECK(fs.pathInfo("materials/probe.vmt") == PathInfo::File);
  CHECK(fs.pathInfo("new.txt") == PathInfo::Unknown);
  completed->store(true);
  REQUIRE(fs.reload().is_success());
  CHECK(contents(fs, "new.txt") == "new");
  CHECK(contents(fs, "materials/probe.vmt") == "original");
  CHECK(errors.empty());
}

TEST_CASE("LazyDiskFileSystem cooperative find cancellation")
{
  auto env = TestEnvironment{};
  env.createDirectory("Materials/Sub");
  env.createFile("Materials/Sub/Wall.vmt", "wall");
  env.createFile("Materials/Sub/Floor.vmt", "floor");
  env.createFile("Materials/Root.vmt", "root");
  auto stop = std::stop_source{};
  auto visited = size_t{0};
  auto errors = std::vector<std::string>{};
  auto cancelDuringIndex = true;
  auto fs = LazyDiskFileSystem{
    env.dir(),
    [&](const Error& error) { errors.push_back(error.msg); },
    {},
    {},
    [&] {
      ++visited;
      if (cancelDuringIndex && visited == 2)
      {
        stop.request_stop();
      }
    }};

  SECTION("pre-cancelled deep lookup does not start indexing")
  {
    stop.request_stop();
    const auto found =
      fs.find("materials/sub", TraversalMode::Recursive, matchAnyPath, stop.get_token());
    REQUIRE(found.is_error());
    CHECK(std::get<Error>(found.error()).msg.find("cancelled") != std::string::npos);
    CHECK(visited == 0);
  }
  SECTION("deep directory precheck is cancellable and a cancelled cache is retriable")
  {
    const auto found =
      fs.find("materials/sub", TraversalMode::Recursive, matchAnyPath, stop.get_token());
    REQUIRE(found.is_error());
    CHECK(std::get<Error>(found.error()).msg.find("cancelled") != std::string::npos);
    CHECK(visited == 2);
    CHECK(errors.empty());
    cancelDuringIndex = false;
    const auto retry = fs.find("MATERIALS/sub", TraversalMode::Recursive);
    REQUIRE(retry.is_success());
    const auto eager = DiskFileSystem{env.dir()};
    CHECK(
      (retry | kdl::value())
      == (eager.find("materials/sub", TraversalMode::Recursive) | kdl::value()));
    CHECK(visited > 2);
    CHECK(errors.empty());
  }
  SECTION("warm filtering cancellation never returns a prefix or empty success")
  {
    cancelDuringIndex = false;
    REQUIRE(fs.find("", TraversalMode::Recursive).is_success());
    const auto coldVisits = visited;
    auto matched = size_t{0};
    const auto found = fs.find(
      "materials",
      TraversalMode::Recursive,
      [&](const auto&, const auto& getInfo) {
        ++matched;
        stop.request_stop();
        // Cancellation in a matcher's lookup cannot be swallowed as Unknown.
        CHECK(getInfo("materials/sub") == PathInfo::Unknown);
        return true;
      },
      stop.get_token());
    REQUIRE(found.is_error());
    CHECK(std::get<Error>(found.error()).msg.find("cancelled") != std::string::npos);
    CHECK(matched == 1);
    CHECK(visited == coldVisits);
    CHECK(fs.find("materials", TraversalMode::Recursive).is_success());
  }
  SECTION("deferred disk errors remain errors and are reported once, not cancellation")
  {
    cancelDuringIndex = false;
    env.createSymLink("Materials/loop", "Materials/loop");
    const auto found =
      fs.find("materials/sub", TraversalMode::Recursive, matchAnyPath, stop.get_token());
    REQUIRE(found.is_error());
    CHECK(std::get<Error>(found.error()).msg.find("cancelled") == std::string::npos);
    REQUIRE(errors.size() == 1);
    CHECK(errors.front().find("cancelled") == std::string::npos);
    const auto visitsAfterFailure = visited;
    CHECK(
      fs.find("materials/sub", TraversalMode::Recursive, matchAnyPath, stop.get_token())
        .is_error());
    CHECK(visited == visitsAfterFailure);
    CHECK(errors.size() == 1);
  }
  SECTION("ordinary lookup errors are not cancellation")
  {
    cancelDuringIndex = false;
    const auto found = fs.find(
      "materials/missing", TraversalMode::Recursive, matchAnyPath, stop.get_token());
    REQUIRE(found.is_error());
    CHECK(std::get<Error>(found.error()).msg.find("cancelled") == std::string::npos);
    CHECK(errors.empty());
  }
}

TEST_CASE("VirtualFileSystem propagates cooperative find cancellation to lazy mounts")
{
  auto env = TestEnvironment{};
  env.createDirectory("Earlier/Materials/Sub");
  env.createFile("Earlier/Materials/Sub/Wall.vmt", "shadowed");
  env.createFile("Earlier/Materials/Sub/Floor.vmt", "floor");
  env.createDirectory("Later/Materials/Sub");
  env.createFile("Later/Materials/Sub/Wall.vmt", "wall");
  env.createFile("Later/Materials/Sub/Floor.vmt", "floor");
  auto stop = std::stop_source{};
  auto visited = size_t{0};
  auto fs = VirtualFileSystem{};
  fs.mount("", std::make_unique<DiskFileSystem>(env.dir() / "Earlier"));
  fs.mount(
    "",
    std::make_unique<LazyDiskFileSystem>(
      env.dir() / "Later",
      std::function<void(const Error&)>{},
      std::stop_token{},
      std::shared_ptr<const std::atomic_bool>{},
      [&] {
        if (++visited == 2)
        {
          stop.request_stop();
        }
      }));
  const auto found =
    fs.find("materials/sub", TraversalMode::Recursive, matchAnyPath, stop.get_token());
  REQUIRE(found.is_error());
  CHECK(std::get<Error>(found.error()).msg.find("cancelled") != std::string::npos);
  CHECK(visited == 2);
  const auto retry = fs.find("materials/sub", TraversalMode::Recursive);
  REQUIRE(retry.is_success());
  const auto eager = DiskFileSystem{env.dir() / "Later"};
  // Same-case duplicates still collapse to the last mount; returned casing is stored
  // casing even when both the search and the mounted lookup use another case.
  CHECK(
    (retry | kdl::value())
    == (eager.find("materials/sub", TraversalMode::Recursive) | kdl::value()));
  CHECK(contents(fs, "MATERIALS/SUB/WALL.VMT") == "wall");
  const auto warmVisits = visited;
  CHECK(fs.find("materials/sub", TraversalMode::Recursive, matchAnyPath, stop.get_token())
          .is_error());
  CHECK(visited == warmVisits);
}

TEST_CASE(
  "LazyDiskFileSystem initial and query stops share cold indexing without poisoning")
{
  auto env = TestEnvironment{};
  env.createDirectory("Models/Sub");
  env.createFile("Models/Sub/Prop.mdl", "prop");
  auto initial = std::stop_source{};
  auto query = std::stop_source{};
  auto completed = std::make_shared<std::atomic_bool>(false);
  auto visits = size_t{0};
  auto fs = LazyDiskFileSystem{env.dir(), {}, initial.get_token(), completed, [&] {
                                 if (++visits == 1)
                                 {
                                   initial.request_stop();
                                 }
                               }};
  const auto found =
    fs.find("models/sub", TraversalMode::Recursive, matchAnyPath, query.get_token());
  REQUIRE(found.is_error());
  CHECK(std::get<Error>(found.error()).msg.find("cancelled") != std::string::npos);
  CHECK_FALSE(query.stop_requested());
  completed->store(true);
  const auto retry = fs.find("models/sub", TraversalMode::Recursive);
  REQUIRE(retry.is_success());
  CHECK(
    (retry | kdl::value()) == std::vector<std::filesystem::path>{"Models/Sub/Prop.mdl"});
}

} // namespace tb::fs

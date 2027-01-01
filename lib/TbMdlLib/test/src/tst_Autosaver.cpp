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

#include "fs/DiskFileSystem.h"
#include "fs/TestEnvironment.h"
#include "mdl/Autosaver.h"
#include "mdl/BrushNode.h" // IWYU pragma: keep
#include "mdl/CatchConfig.h"
#include "mdl/EditorContext.h"
#include "mdl/EntityNode.h"
#include "mdl/LayerNode.h" // IWYU pragma: keep
#include "mdl/Map.h"
#include "mdl/MapFixture.h"
#include "mdl/MapFormat.h"
#include "mdl/Map_Entities.h"
#include "mdl/Map_Nodes.h"
#include "mdl/TestFactory.h"
#include "mdl/Transaction.h"
#include "mdl/TransactionScope.h"
#include "mdl/WorldNode.h"
#include "version/Version.h"

#include "kd/vector_utils.h"

#include <fmt/format.h>

#include <chrono>
#include <filesystem>
#include <ranges>
#include <thread>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_range_equals.hpp>

namespace tb::mdl
{
using namespace Catch::Matchers;

namespace
{

fs::TestEnvironment makeTestEnvironment()
{
  return fs::TestEnvironment{[](auto& env) {
    env.createDirectory("dir");

    env.createFile("test.1.map", "some content");
    env.createFile("test.2.map", "some content");
    env.createFile("test.20.map", "some content");
  }};
}

} // namespace

TEST_CASE("makeBackupPathMatcher")
{
  const auto env = makeTestEnvironment();
  auto fs = fs::DiskFileSystem{env.dir()};

  const auto matcher = makeBackupPathMatcher("test");
  const auto getPathInfo = [&](const auto& p) { return fs.pathInfo(p); };

  CHECK(matcher("test.1.map", getPathInfo));
  CHECK(matcher("test.2.map", getPathInfo));
  CHECK(matcher("test.20.map", getPathInfo));
  CHECK(!matcher("dir", getPathInfo));
  CHECK(!matcher("test.map", getPathInfo));
  CHECK(!matcher("test.1-crash.map", getPathInfo));
  CHECK(!matcher("test.2-crash.map", getPathInfo));
}

TEST_CASE("Autosaver")
{
  using namespace std::chrono_literals;

  auto fixture = MapFixture{};
  auto& map = fixture.create();

  auto env = fs::TestEnvironment{};

  const auto loadFile = [&](const auto& path) { return env.loadFile(path); };

  SECTION("Don't trigger autosave before the save interval expires")
  {
    REQUIRE(map.saveAs(env.dir() / "test.map"));
    REQUIRE(env.fileExists("test.map"));

    auto autosaver = Autosaver{map, 10s};

    // modify the map
    addNodes(
      map,
      {{map.editorContext().currentLayer(), {createBrushNode(map, "some_material")}}});

    autosaver.triggerAutosave();

    CHECK(!env.fileExists("autosave/test.1.map"));
    CHECK(!env.directoryExists("autosave"));
  }

  SECTION("Trigger a save when the interval expires")
  {
    REQUIRE(map.saveAs(env.dir() / "test.map"));
    REQUIRE(env.fileExists("test.map"));

    auto autosaver = Autosaver{map, 100ms};

    // modify the map
    addNodes(
      map,
      {{map.editorContext().currentLayer(), {createBrushNode(map, "some_material")}}});

    std::this_thread::sleep_for(100ms);
    autosaver.triggerAutosave();

    CHECK(env.fileExists("autosave/test.1.map"));
    CHECK(env.directoryExists("autosave"));
  }

  SECTION("Don't trigger autosave while a transaction is active")
  {
    REQUIRE(map.saveAs(env.dir() / "test.map"));
    REQUIRE(env.fileExists("test.map"));

    auto autosaver = Autosaver{map, 100ms};

    auto transaction = Transaction{map};

    // modify the map
    addNodes(
      map,
      {{map.editorContext().currentLayer(), {createBrushNode(map, "some_material")}}});

    std::this_thread::sleep_for(100ms);
    autosaver.triggerAutosave();

    CHECK(!env.fileExists("autosave/test.1.map"));
    CHECK(!env.directoryExists("autosave"));

    transaction.commit();

    autosaver.triggerAutosave();

    CHECK(env.fileExists("autosave/test.1.map"));
    CHECK(env.directoryExists("autosave"));
  }

  SECTION("Trigger another save when the interval expires again and the map is changed")
  {
    REQUIRE(map.saveAs(env.dir() / "test.map"));
    REQUIRE(env.fileExists("test.map"));

    auto autosaver = Autosaver{map, 100ms};

    // modify the map
    addNodes(
      map,
      {{map.editorContext().currentLayer(), {createBrushNode(map, "some_material")}}});

    std::this_thread::sleep_for(100ms);

    autosaver.triggerAutosave();

    CHECK(env.fileExists("autosave/test.1.map"));
    CHECK(env.directoryExists("autosave"));

    // Wait for 2 seconds.
    using namespace std::chrono_literals;
    std::this_thread::sleep_for(100ms);

    autosaver.triggerAutosave();
    CHECK(!env.fileExists("autosave/test.2.map"));

    // modify the map
    addNodes(
      map,
      {{map.editorContext().currentLayer(), {createBrushNode(map, "some_material")}}});

    autosaver.triggerAutosave();
    CHECK(env.fileExists("autosave/test.2.map"));
  }

  SECTION("Don't save unchanged maps")
  {
    REQUIRE(map.saveAs(env.dir() / "test.map"));
    REQUIRE(env.fileExists("test.map"));

    auto autosaver = Autosaver{map, 0s};
    autosaver.triggerAutosave();

    CHECK(!env.fileExists("autosave/test.1.map"));
    CHECK(!env.directoryExists("autosave"));
  }

  SECTION("Autosave works when crash files are present")
  {
    // https://github.com/TrenchBroom/TrenchBroom/issues/2544

    env.createDirectory("autosave");
    env.createFile("autosave/test.1.map", "some content");
    env.createFile("autosave/test.1-crash.map", "some content again");

    REQUIRE(map.saveAs(env.dir() / "test.map"));
    REQUIRE(env.fileExists("test.map"));

    auto autosaver = Autosaver{map, 0s};

    // modify the map
    addNodes(
      map,
      {{map.editorContext().currentLayer(), {createBrushNode(map, "some_material")}}});

    autosaver.triggerAutosave();

    CHECK(env.fileExists("autosave/test.2.map"));
  }

  SECTION("Native VMF autosave waits for the outer drag transaction")
  {
    const auto source = std::string{R"(versioninfo { "formatversion" "100" }
world { "id" "1" "classname" "worldspawn" "message" "original" })"};
    env.createFile("drag.vmf", source);
    auto nativeFixture = MapFixture{};
    auto& nativeMap = nativeFixture.load(env.dir() / "drag.vmf");
    auto autosaver = Autosaver{nativeMap, 0s};
    nativeMap.startTransaction("Native drag", TransactionScope::LongRunning);
    for (auto step = 1; step <= 4; ++step)
    {
      REQUIRE(setEntityProperty(nativeMap, "message", std::to_string(step)));
      autosaver.triggerAutosave();
      CHECK_FALSE(env.directoryExists("autosave"));
      CHECK(env.loadFile("drag.vmf") == source);
    }
    REQUIRE(nativeMap.commitTransaction());
    autosaver.triggerAutosave();
    REQUIRE(env.fileExists("autosave/drag.1.vmf"));
    const auto committed = env.loadFile("autosave/drag.1.vmf");
    CHECK(committed.find("\"4\"") != std::string::npos);
    CHECK(env.loadFile("drag.vmf") == source);
    nativeMap.startTransaction("Cancelled drag", TransactionScope::LongRunning);
    REQUIRE(setEntityProperty(nativeMap, "message", "cancelled"));
    autosaver.triggerAutosave();
    CHECK_FALSE(env.fileExists("autosave/drag.2.vmf"));
    nativeMap.cancelTransaction();
    autosaver.triggerAutosave();
    CHECK_FALSE(env.fileExists("autosave/drag.2.vmf"));
    CHECK(env.loadFile("autosave/drag.1.vmf") == committed);
    CHECK(env.loadFile("drag.vmf") == source);
  }

  SECTION("Native VMF backups rotate as VMF and reopen without changing the source")
  {
    const auto source = std::string{R"(versioninfo { "formatversion" "100" }
world { "id" "1" "classname" "worldspawn" "message" "original" })"};
    env.createFile("native.vmf", source);
    env.createDirectory("autosave");
    env.createFile("autosave/native.1.map", "unrelated format; retain");
    auto nativeFixture = MapFixture{};
    auto& nativeMap = nativeFixture.load(env.dir() / "native.vmf");
    REQUIRE(nativeMap.worldNode().mapFormat() == MapFormat::SourceVMF);
    auto nativeAutosaver = Autosaver{nativeMap, 0s, 2};
    for (auto i = 1; i <= 4; ++i)
    {
      REQUIRE(setEntityProperty(nativeMap, "message", std::to_string(i)));
      nativeAutosaver.triggerAutosave();
    }
    REQUIRE(env.fileExists("autosave/native.1.vmf"));
    REQUIRE(env.fileExists("autosave/native.2.vmf"));
    CHECK_FALSE(env.fileExists("autosave/native.3.vmf"));
    CHECK(env.loadFile("autosave/native.1.map") == "unrelated format; retain");
    CHECK(env.loadFile("native.vmf") == source);
    CHECK(nativeMap.modified());
    CHECK(nativeMap.path() == env.dir() / "native.vmf");
    for (auto i = 1; i <= 2; ++i)
    {
      auto recovered = MapFixture{};
      auto& reopened =
        recovered.load(env.dir() / fmt::format("autosave/native.{}.vmf", i));
      CHECK(reopened.worldNode().mapFormat() == MapFormat::SourceVMF);
      const auto* message = reopened.worldNode().entity().property("message");
      REQUIRE(message);
      CHECK(*message == std::to_string(i + 2));
    }
  }

  SECTION("Native VMF backups stay in order once there are more than nine")
  {
    env.createFile("many.vmf", R"(versioninfo { "formatversion" "100" }
world { "id" "1" "classname" "worldspawn" "message" "original" })");
    auto nativeFixture = MapFixture{};
    auto& nativeMap = nativeFixture.load(env.dir() / "many.vmf");
    auto nativeAutosaver = Autosaver{nativeMap, 0s};
    for (auto i = 1; i <= 12; ++i)
    {
      REQUIRE(setEntityProperty(nativeMap, "message", fmt::format("edit {}", i)));
      nativeAutosaver.triggerAutosave();
    }
    for (auto i = 1; i <= 12; ++i)
    {
      CAPTURE(i);
      const auto path = fmt::format("autosave/many.{}.vmf", i);
      REQUIRE(env.fileExists(path));
      CHECK(
        env.loadFile(path).find(fmt::format("\"edit {}\"", i)) != std::string::npos);
    }
  }

  SECTION("Cleanup")
  {
    constexpr auto maxBackups = 3u;
    env.createDirectory("autosave");

    const auto mapHeader = fmt::format(
      R"(// Game: Test
// Format: Standard
// Generator: TrenchBroom {} (Build {})
)",
      VERSION_STR,
      BUILD_ID_STR);

    const auto savedMapWithOneEntity = mapHeader + R"(// entity 0
{
"classname" "worldspawn"
}
// entity 1
{
}
)";

    const auto savedMapWithTwoEntities = mapHeader + R"(// entity 0
{
"classname" "worldspawn"
}
// entity 1
{
}
// entity 2
{
}
)";

    SECTION("Files are rotated")
    {
      const auto initialPaths = std::vector<std::filesystem::path>{
        "autosave/test.1.map",
        "autosave/test.2.map",
      };

      for (const auto& path : initialPaths)
      {
        env.createFile(path, path.string());
      }

      REQUIRE(env.directoryContents("autosave") == initialPaths);
      REQUIRE_THAT(
        initialPaths | std::views::transform(loadFile),
        RangeEquals(
          std::vector{
            "autosave/test.1.map",
            "autosave/test.2.map",
          }));

      REQUIRE(map.saveAs(env.dir() / "test.map"));
      REQUIRE(env.fileExists("test.map"));

      auto autosaver = Autosaver{map, 100ms, maxBackups};

      // modify the map
      auto* entity = new EntityNode{{}};
      addNodes(map, {{map.editorContext().currentLayer(), {entity}}});

      std::this_thread::sleep_for(100ms);
      autosaver.triggerAutosave();

      const auto allPaths = kdl::vec_push_back(initialPaths, "autosave/test.3.map");

      CHECK(env.directoryContents("autosave") == allPaths);
      CHECK_THAT(
        allPaths | std::views::transform(loadFile),
        RangeEquals(
          std::vector<std::string>{
            "autosave/test.1.map",
            "autosave/test.2.map",
            savedMapWithOneEntity,
          }));

      // modify the map again
      addNodes(map, {{map.editorContext().currentLayer(), {new EntityNode{{}}}}});

      std::this_thread::sleep_for(100ms);
      autosaver.triggerAutosave();

      CHECK(env.directoryContents("autosave") == allPaths);
      CHECK_THAT(
        allPaths | std::views::transform(loadFile),
        RangeEquals(
          std::vector<std::string>{
            "autosave/test.2.map",
            savedMapWithOneEntity,
            savedMapWithTwoEntities,
          }));
    }

    SECTION("Gaps are compacted")
    {
      const auto initialPaths = std::vector<std::filesystem::path>{
        "autosave/test.1.map",
        "autosave/test.3.map",
      };

      for (const auto& path : initialPaths)
      {
        env.createFile(path, path.string());
      }

      REQUIRE(env.directoryContents("autosave") == initialPaths);
      REQUIRE_THAT(
        initialPaths | std::views::transform(loadFile),
        RangeEquals(
          std::vector{
            "autosave/test.1.map",
            "autosave/test.3.map",
          }));

      REQUIRE(map.saveAs(env.dir() / "test.map"));
      REQUIRE(env.fileExists("test.map"));

      auto autosaver = Autosaver{map, 100ms, maxBackups};

      // modify the map
      addNodes(map, {{map.editorContext().currentLayer(), {new EntityNode{{}}}}});

      std::this_thread::sleep_for(100ms);
      autosaver.triggerAutosave();

      const auto allPaths = std::vector<std::filesystem::path>{
        "autosave/test.1.map",
        "autosave/test.2.map",
        "autosave/test.3.map",
      };

      CHECK(env.directoryContents("autosave") == allPaths);
      CHECK_THAT(
        allPaths | std::views::transform(loadFile),
        RangeEquals(
          std::vector<std::string>{
            "autosave/test.1.map",
            "autosave/test.3.map",
            savedMapWithOneEntity,
          }));
    }

    SECTION("1 extra backup is deleted")
    {
      const auto initialPaths = std::vector<std::filesystem::path>{
        "autosave/test.1.map",
        "autosave/test.2.map",
        "autosave/test.3.map",
        "autosave/test.4.map",
      };

      for (const auto& path : initialPaths)
      {
        env.createFile(path, path.string());
      }

      REQUIRE(env.directoryContents("autosave") == initialPaths);

      REQUIRE(map.saveAs(env.dir() / "test.map"));
      REQUIRE(env.fileExists("test.map"));

      auto autosaver = Autosaver{map, 100ms, maxBackups};

      // modify the map
      addNodes(map, {{map.editorContext().currentLayer(), {new EntityNode{{}}}}});

      std::this_thread::sleep_for(100ms);
      autosaver.triggerAutosave();

      // the two oldest backups (test.1, test.2) must be deleted so that the total
      // number of backups doesn't exceed maxBackups
      const auto allPaths = std::vector<std::filesystem::path>{
        "autosave/test.1.map",
        "autosave/test.2.map",
        "autosave/test.3.map",
      };

      CHECK(env.directoryContents("autosave") == allPaths);
      CHECK_THAT(
        allPaths | std::views::transform(loadFile),
        RangeEquals(
          std::vector<std::string>{
            "autosave/test.3.map",
            "autosave/test.4.map",
            savedMapWithOneEntity,
          }));
    }

    SECTION("2 extra backups are deleted")
    {
      const auto initialPaths = std::vector<std::filesystem::path>{
        "autosave/test.1.map",
        "autosave/test.2.map",
        "autosave/test.3.map",
        "autosave/test.4.map",
        "autosave/test.5.map",
      };

      for (const auto& path : initialPaths)
      {
        env.createFile(path, path.string());
      }

      REQUIRE(env.directoryContents("autosave") == initialPaths);

      REQUIRE(map.saveAs(env.dir() / "test.map"));
      REQUIRE(env.fileExists("test.map"));

      auto autosaver = Autosaver{map, 100ms, maxBackups};

      // modify the map
      addNodes(map, {{map.editorContext().currentLayer(), {new EntityNode{{}}}}});

      std::this_thread::sleep_for(100ms);
      autosaver.triggerAutosave();

      // the three oldest backups (test.1, test.2, test.3) must be deleted so that
      // the total number of backups doesn't exceed maxBackups
      const auto allPaths = std::vector<std::filesystem::path>{
        "autosave/test.1.map",
        "autosave/test.2.map",
        "autosave/test.3.map",
      };

      CHECK(env.directoryContents("autosave") == allPaths);
      CHECK_THAT(
        allPaths | std::views::transform(loadFile),
        RangeEquals(
          std::vector<std::string>{
            "autosave/test.4.map",
            "autosave/test.5.map",
            savedMapWithOneEntity,
          }));
    }

    SECTION("Backups with multi-digit numbers are not overwritten")
    {
      // https://github.com/TrenchBroom/TrenchBroom/issues/5579

      const auto initialPaths = std::vector<std::filesystem::path>{
        "autosave/test.1.map",
        "autosave/test.2.map",
        "autosave/test.3.map",
        "autosave/test.4.map",
        "autosave/test.5.map",
        "autosave/test.6.map",
        "autosave/test.7.map",
        "autosave/test.8.map",
        "autosave/test.9.map",
        "autosave/test.10.map",
      };

      for (const auto& path : initialPaths)
      {
        env.createFile(path, path.string());
      }

      REQUIRE(map.saveAs(env.dir() / "test.map"));
      REQUIRE(env.fileExists("test.map"));

      auto autosaver = Autosaver{map, 100ms};

      // modify the map
      addNodes(map, {{map.editorContext().currentLayer(), {new EntityNode{Entity{}}}}});

      std::this_thread::sleep_for(100ms);
      autosaver.triggerAutosave();

      const auto allPaths = kdl::vec_push_back(initialPaths, "autosave/test.11.map");

      CHECK_THAT(env.directoryContents("autosave"), UnorderedRangeEquals(allPaths));
      CHECK_THAT(
        allPaths | std::views::transform(loadFile),
        RangeEquals(std::vector<std::string>{
          "autosave/test.1.map",
          "autosave/test.2.map",
          "autosave/test.3.map",
          "autosave/test.4.map",
          "autosave/test.5.map",
          "autosave/test.6.map",
          "autosave/test.7.map",
          "autosave/test.8.map",
          "autosave/test.9.map",
          "autosave/test.10.map",
          savedMapWithOneEntity,
        }));
    }

    SECTION("Backups with the lowest numbers are deleted")
    {
      // https://github.com/TrenchBroom/TrenchBroom/issues/5579

      const auto initialPaths = std::vector<std::filesystem::path>{
        "autosave/test.8.map",
        "autosave/test.9.map",
        "autosave/test.10.map",
        "autosave/test.11.map",
      };

      for (const auto& path : initialPaths)
      {
        env.createFile(path, path.string());
      }

      REQUIRE(map.saveAs(env.dir() / "test.map"));
      REQUIRE(env.fileExists("test.map"));

      auto autosaver = Autosaver{map, 100ms, maxBackups};

      // modify the map
      addNodes(map, {{map.editorContext().currentLayer(), {new EntityNode{Entity{}}}}});

      std::this_thread::sleep_for(100ms);
      autosaver.triggerAutosave();

      // the two oldest backups (test.8, test.9) must be deleted
      const auto allPaths = std::vector<std::filesystem::path>{
        "autosave/test.1.map",
        "autosave/test.2.map",
        "autosave/test.3.map",
      };

      CHECK(env.directoryContents("autosave") == allPaths);
      CHECK_THAT(
        allPaths | std::views::transform(loadFile),
        RangeEquals(std::vector<std::string>{
          "autosave/test.10.map",
          "autosave/test.11.map",
          savedMapWithOneEntity,
        }));
    }
  }
}

} // namespace tb::mdl

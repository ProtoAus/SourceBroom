/*
 Copyright (C) 2025 Kristian Duske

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

#include "Observer.h"
#include "fs/TestEnvironment.h"
#include "gl/MaterialCollection.h"
#include "gl/MaterialManager.h"
#include "mdl/BrushFace.h" // IWYU pragma: keep
#include "mdl/BrushNode.h"
#include "mdl/CatchConfig.h"
#include "mdl/EntityDefinitionManager.h"
#include "mdl/GameConfigFixture.h"
#include "mdl/LayerNode.h"
#include "mdl/Map.h"
#include "mdl/MapFixture.h"
#include "mdl/Map_Assets.h"
#include "mdl/Map_Entities.h"
#include "mdl/TestUtils.h"
#include "mdl/VmfScene.h"
#include "mdl/WorldNode.h"

#include "kd/path_utils.h"
#include "kd/string_compare_natural.h"

#include <algorithm>
#include <chrono>
#include <iostream>
#include <optional>
#include <ranges>
#include <string>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_range_equals.hpp>

namespace tb::mdl
{
using namespace Catch::Matchers;

TEST_CASE(
  "Source map defaults use installed profile FGD but preserve explicit map overrides")
{
  auto env = fs::TestEnvironment{};
  env.createDirectory("momentum");
  env.createFile(
    "momentum/gameinfo.txt",
    "GameInfo { FileSystem { SearchPaths { Game |gameinfo_path|. } } }");
  env.createFile(
    "momentum/base.fgd", "@PointClass = included_fixture : \"Owned include\" [ ]\n");
  env.createFile(
    "momentum/momentum.fgd",
    "@mapsize(-65536, 65536)\n@include \"base.fgd\"\n"
    "@AutoVisGroup = \"Auto\" [ \"Owned\" [ \"momentum_fixture\" ] ]\n"
    "@PointClass = momentum_fixture : \"Owned default\" [ ]\n");
  env.createFile("manual.fgd", "@PointClass = manual_fixture : \"Owned override\" [ ]\n");
  const auto source = std::string{
    "world { \"id\" \"1\" \"classname\" \"worldspawn\" "
    "opaque_payload { \"raw\" \"keep exactly\" } }\n"};
  env.createFile("testmap.vmf", source);
  auto config = MapFixtureConfig{};
  config.mapFormat = MapFormat::SourceVMF;
  config.gameInfo.gameConfig.name = "Momentum Mod";
  config.gameInfo.gameConfig.fileSystemConfig.packageFormat.format = "vpk";
  config.gameInfo.gameConfig.entityConfig.setDefaultProperties = false;
  config.gameInfo.gamePathPreference.defaultValue = env.dir() / "momentum";
  auto fixture = MapFixture{};
  auto& map = fixture.load(env.dir() / "testmap.vmf", config);
  CHECK(
    entityDefinitionFile(map)
    == EntityDefinitionFileSpec::makeExternal(env.dir() / "momentum/momentum.fgd"));
  REQUIRE(map.entityDefinitionManager().definition("momentum_fixture"));
  REQUIRE(map.entityDefinitionManager().definition("included_fixture"));
  REQUIRE(map.vmfScene());
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  const auto manual = EntityDefinitionFileSpec::makeExternal(env.dir() / "manual.fgd");
  setEntityDefinitionFile(map, manual);
  CHECK(entityDefinitionFile(map) == manual);
  CHECK(map.entityDefinitionManager().definition("manual_fixture"));
  CHECK_FALSE(map.entityDefinitionManager().definition("momentum_fixture"));
  const auto saved = map.vmfScene()->serialize(map.worldNode());
  CHECK(saved.find("opaque_payload { \"raw\" \"keep exactly\" }") != std::string::npos);
  CHECK(saved.find("_tb_def") != std::string::npos);
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  CHECK(map.entityDefinitionManager().definition("momentum_fixture"));
  map.redoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == saved);
  CHECK(entityDefinitionFile(map) == manual);
}

TEST_CASE("Map_Assets")
{
  auto fixture = MapFixture{};

  SECTION("entityDefinitionFile")
  {
    using T = std::tuple<std::optional<std::string>, EntityDefinitionFileSpec>;

    const auto [entityProperty, expectedEntityDefinitionFileSpec] = GENERATE(values<T>({
      {std::nullopt, EntityDefinitionFileSpec::makeBuiltin("Quake.def")},
      {"", EntityDefinitionFileSpec::makeBuiltin("Quake.def")},
      {"asdf", EntityDefinitionFileSpec::makeBuiltin("Quake.def")},
      {"builtin:ad.fgd", EntityDefinitionFileSpec::makeBuiltin("ad.fgd")},
      {"builtin:Quake.def", EntityDefinitionFileSpec::makeBuiltin("Quake.def")},
      {"external:/Applications/Quake/Quake.fgd",
       EntityDefinitionFileSpec::makeExternal("/Applications/Quake/Quake.fgd")},
      {"external:\\Applications\\Quake\\Quake.fgd",
       EntityDefinitionFileSpec::makeExternal("/Applications/Quake/Quake.fgd")},
    }));

    CAPTURE(entityProperty);

    auto fixtureConfig = MapFixtureConfig{};
    fixtureConfig.gameInfo.gameConfig.entityConfig.defFilePaths =
      std::vector<std::filesystem::path>{
        "Quake.def",
        "ad.fgd",
        "Quoth.fgd",
    };

    auto& map = fixture.create(fixtureConfig);

    if (entityProperty)
    {
      setEntityProperty(map, EntityPropertyKeys::TbEntityDefinitions, *entityProperty);
    }

    CHECK(entityDefinitionFile(map) == expectedEntityDefinitionFileSpec);
  }

  SECTION("setEntityDefinitionFile")
  {
    using T = std::tuple<EntityDefinitionFileSpec, std::string>;

    const auto [entityDefinitionFileSpec, expectedPropertyValue] = GENERATE(values<T>({
      {EntityDefinitionFileSpec::makeBuiltin("Quake.def"), "builtin:Quake.def"},
      {EntityDefinitionFileSpec::makeBuiltin("ad.fgd"), "builtin:ad.fgd"},
      {
        EntityDefinitionFileSpec::makeExternal("/Applications/Quake/Quake.fgd"),
        "external:/Applications/Quake/Quake.fgd",
      },
      {
        EntityDefinitionFileSpec::makeExternal(
          kdl::parse_path(std::string{R"(Applications\Quake\Quake.fgd)"})),
        "external:Applications/Quake/Quake.fgd",
      },
    }));

    CAPTURE(entityDefinitionFileSpec);

    auto fixtureConfig = MapFixtureConfig{};
    fixtureConfig.gameInfo.gameConfig.entityConfig.defFilePaths =
      std::vector<std::filesystem::path>{
        "Quake.def",
        "ad.fgd",
        "Quoth.fgd",
    };

    auto& map = fixture.create(fixtureConfig);

    auto entityDefinitionsWillChange =
      Observer<>{map.entityDefinitionsWillChangeNotifier};
    auto entityDefinitionsDidChange = Observer<>{map.entityDefinitionsDidChangeNotifier};

    setEntityDefinitionFile(map, entityDefinitionFileSpec);

    CHECK(entityDefinitionsWillChange.notifications == std::vector<std::tuple<>>{{}});
    CHECK(entityDefinitionsDidChange.notifications == std::vector<std::tuple<>>{{}});

    const auto& worldNode = map.worldNode();
    const auto& entity = worldNode.entity();
    const auto* propertyValue = entity.property(EntityPropertyKeys::TbEntityDefinitions);

    REQUIRE(propertyValue);
    CHECK(*propertyValue == expectedPropertyValue);
  }

  SECTION("enabledMaterialCollections")
  {
    auto& map = fixture.create(Quake2FixtureConfig);

    REQUIRE(map.materialManager().collections().size() == 3);

    const auto& worldNode = map.worldNode();

    SECTION("When no material collections are explicitly enabled")
    {
      REQUIRE(
        worldNode.entity().property(EntityPropertyKeys::TbEnabledMaterialCollections)
        == nullptr);

      CHECK(
        enabledMaterialCollections(map)
        == std::vector<std::filesystem::path>{
          "textures",
          "textures/e1m1",
          "textures/e1m1/f1",
        });
    }

    SECTION("When a material collection is explicitly enabled")
    {
      setEntityProperty(
        map,
        EntityPropertyKeys::TbEnabledMaterialCollections,
        "textures/e1m1;textures/e1m1/f1");

      CHECK(
        enabledMaterialCollections(map)
        == std::vector<std::filesystem::path>{
          "textures/e1m1",
          "textures/e1m1/f1",
        });
    }

    SECTION("Enabled material collections are sorted and unique")
    {
      setEntityProperty(
        map,
        EntityPropertyKeys::TbEnabledMaterialCollections,
        "textures/e1m1/f1;textures/e1m1;textures/e1m1");

      CHECK(
        enabledMaterialCollections(map)
        == std::vector<std::filesystem::path>{
          "textures/e1m1",
          "textures/e1m1/f1",
        });
    }

    SECTION("Unknown material collections are returned")
    {
      setEntityProperty(
        map,
        EntityPropertyKeys::TbEnabledMaterialCollections,
        "textures/unknown;textures/e1m1");

      CHECK(
        enabledMaterialCollections(map)
        == std::vector<std::filesystem::path>{
          "textures/e1m1",
          "textures/unknown",
        });
    }
  }

  SECTION("disabledMaterialCollections")
  {
    auto& map = fixture.create(Quake2FixtureConfig);

    REQUIRE(map.materialManager().collections().size() == 3);

    const auto& worldNode = map.worldNode();

    SECTION("When no material collections are explicitly enabled")
    {
      REQUIRE(
        worldNode.entity().property(EntityPropertyKeys::TbEnabledMaterialCollections)
        == nullptr);

      CHECK(disabledMaterialCollections(map) == std::vector<std::filesystem::path>{});
    }

    SECTION("When a material collection is explicitly enabled")
    {
      setEntityProperty(
        map, EntityPropertyKeys::TbEnabledMaterialCollections, "textures/e1m1");

      CHECK(
        disabledMaterialCollections(map)
        == std::vector<std::filesystem::path>{"textures", "textures/e1m1/f1"});
    }
  }

  SECTION("Material collections are ordered naturally")
  {
    auto env = fs::TestEnvironment{};
    env.createDirectory("textures");
    for (const auto* name : {"tex10", "tex9", "tex2"})
    {
      env.createDirectory("textures/" + std::string{name});
      env.createFile("textures/" + std::string{name} + "/a.png", "a");
    }

    auto gameConfig = DefaultGameInfo.gameConfig;
    gameConfig.materialConfig.extensions = {".png"};
    gameConfig.materialConfig.palette = std::filesystem::path{};

    auto fixtureConfig = MapFixtureConfig{};
    fixtureConfig.gameInfo = detail::makeGameInfoFixture(gameConfig, env.dir());

    auto& map = fixture.create(fixtureConfig);

    REQUIRE(map.materialManager().collections().size() == 3);

    // A plain lexicographic sort would order these as tex10, tex2, tex9.
    CHECK(
      enabledMaterialCollections(map)
      == std::vector<std::filesystem::path>{
        "textures/tex2",
        "textures/tex9",
        "textures/tex10",
      });

    setEntityProperty(
      map, EntityPropertyKeys::TbEnabledMaterialCollections, "textures/tex9");

    CHECK(
      disabledMaterialCollections(map)
      == std::vector<std::filesystem::path>{
        "textures/tex2",
        "textures/tex10",
      });
  }

  SECTION("Nested material collections are ordered naturally")
  {
    // A digit run can never straddle a path separator, so natural order still compares
    // "tex2" against "tex10" directly even though they are followed by differently
    // numbered subfolders - nesting depth does not throw off the comparison.
    auto env = fs::TestEnvironment{};
    env.createDirectory("textures");
    for (const auto* name : {"tex10", "tex9", "tex2"})
    {
      env.createDirectory("textures/" + std::string{name});
      env.createFile("textures/" + std::string{name} + "/a.png", "a");
    }
    env.createDirectory("textures/tex10/folder2");
    env.createFile("textures/tex10/folder2/a.png", "a");
    env.createDirectory("textures/tex2/folder10");
    env.createFile("textures/tex2/folder10/a.png", "a");

    auto gameConfig = DefaultGameInfo.gameConfig;
    gameConfig.materialConfig.extensions = {".png"};
    gameConfig.materialConfig.palette = std::filesystem::path{};

    auto fixtureConfig = MapFixtureConfig{};
    fixtureConfig.gameInfo = detail::makeGameInfoFixture(gameConfig, env.dir());

    auto& map = fixture.create(fixtureConfig);

    REQUIRE(map.materialManager().collections().size() == 5);

    CHECK(
      enabledMaterialCollections(map)
      == std::vector<std::filesystem::path>{
        "textures/tex2",
        "textures/tex2/folder10",
        "textures/tex9",
        "textures/tex10",
        "textures/tex10/folder2",
      });
  }

  SECTION("setEnabledMaterialCollections")
  {
    auto& map = fixture.create(Quake2FixtureConfig);

    const auto collectionPaths =
      map.materialManager().collections()
      | std::views::transform([](const auto& collection) { return collection.path(); })
      | kdl::ranges::to<std::vector>();

    REQUIRE(collectionPaths.size() == 3);

    const auto& worldNode = map.worldNode();

    const auto getEnabledMaterialCollections = [&] {
      return worldNode.entity().property(
        EntityPropertyKeys::TbEnabledMaterialCollections);
    };

    REQUIRE(!getEnabledMaterialCollections());

    SECTION("Enabling all collections resets the property")
    {
      setEnabledMaterialCollections(map, collectionPaths);
      REQUIRE(getEnabledMaterialCollections() == nullptr);
    }

    SECTION("Disabling all collections sets the property to an empty string")
    {
      setEnabledMaterialCollections(map, {});
      REQUIRE(getEnabledMaterialCollections() != nullptr);
      CHECK(*getEnabledMaterialCollections() == "");
    }

    SECTION("Setting a non-empty vector sets the property")
    {
      setEnabledMaterialCollections(map, {collectionPaths.front()});
      REQUIRE(getEnabledMaterialCollections());
      CHECK(*getEnabledMaterialCollections() == collectionPaths.front());
    }

    SECTION("Enabled material collections are sorted and unique")
    {
      setEnabledMaterialCollections(
        map, {"textures/e1m1/f1", "textures/e1m1", "textures/e1m1"});
      REQUIRE(getEnabledMaterialCollections());
      CHECK(*getEnabledMaterialCollections() == "textures/e1m1;textures/e1m1/f1");
    }
  }

  SECTION("Collection ordering retains exact names and current catalogue state")
  {
    auto& map = fixture.create();
    auto names = std::vector<std::string>{
      "textures/base10",
      "textures/base2",
      "textures/Base1",
      "textures/base1",
      "textures/base01",
      "textures/base 1",
      "textures/base1/nested10",
      "textures/base1/nested2"};
    const auto replaceCatalogue = [&](const std::vector<std::string>& paths) {
      auto collections = std::vector<gl::MaterialCollection>{};
      for (const auto& path : paths)
      {
        collections.emplace_back(path, std::vector<gl::Material>{});
      }
      map.materialManager().clear();
      map.materialManager().setMaterialCollections(std::move(collections));
    };
    replaceCatalogue(names);
    std::ranges::sort(names, kdl::ci::string_less_natural{});
    const auto paths = [](const std::vector<std::string>& strings) {
      return strings | std::views::transform([](const auto& str) {
               return std::filesystem::path{str};
             })
             | kdl::ranges::to<std::vector>();
    };
    CHECK(enabledMaterialCollections(map) == paths(names));
    CHECK(disabledMaterialCollections(map).empty());

    const auto selected = std::vector<std::filesystem::path>{
      "textures/base1", "textures/Base1", "textures/base1", "textures/unknown"};
    setEnabledMaterialCollections(map, selected);
    const auto expectedProperty =
      std::string{"textures/Base1;textures/base1;textures/unknown"};
    REQUIRE(map.worldNode().entity().property(
      EntityPropertyKeys::TbEnabledMaterialCollections));
    CHECK(
      *map.worldNode().entity().property(EntityPropertyKeys::TbEnabledMaterialCollections)
      == expectedProperty);
    CHECK(
      enabledMaterialCollections(map)
      == std::vector<std::filesystem::path>{
        "textures/Base1", "textures/base1", "textures/unknown"});
    auto disabledNames = names;
    std::erase(disabledNames, "textures/Base1");
    std::erase(disabledNames, "textures/base1");
    CHECK(disabledMaterialCollections(map) == paths(disabledNames));

    replaceCatalogue({"textures/new10", "textures/new2"});
    CHECK(
      disabledMaterialCollections(map)
      == std::vector<std::filesystem::path>{"textures/new2", "textures/new10"});
    setEnabledMaterialCollections(map, {});
    CHECK(enabledMaterialCollections(map).empty());
    CHECK(disabledMaterialCollections(map).size() == 2);
    setEnabledMaterialCollections(map, {"textures/new10", "textures/new2"});
    CHECK_FALSE(map.worldNode().entity().property(
      EntityPropertyKeys::TbEnabledMaterialCollections));
    CHECK(disabledMaterialCollections(map).empty());
    replaceCatalogue({});
    CHECK(enabledMaterialCollections(map).empty());
    CHECK(disabledMaterialCollections(map).empty());
  }

  SECTION("setting wad property reloads collections from wad paths")
  {
    using T = std::tuple<std::string, std::vector<std::filesystem::path>>;

    const auto [wadPropertyValue, expectedMaterialCollections] = GENERATE(values<T>({
      {"cr8_czg.wad", {"cr8_czg.wad"}},
      {
        "cr8_czg.wad;folder/cr8_a_excerpt.wad",
        {"cr8_a_excerpt.wad", "cr8_czg.wad"},
      },
    }));

    CAPTURE(wadPropertyValue);

    auto& map = fixture.load("test/mdl/Map/emptyValveMap.map", QuakeFixtureConfig);

    CHECK(setEntityProperty(map, EntityPropertyKeys::Wad, wadPropertyValue));

    CHECK_THAT(
      map.materialManager().collections()
        | std::views::transform([](const auto& collection) { return collection.path(); }),
      RangeEquals(expectedMaterialCollections));
  }

  SECTION("reloadMaterialCollections")
  {
    auto& map =
      fixture.load("test/mdl/Map/reloadMaterialCollectionsQ2.map", Quake2FixtureConfig);

    auto materialCollectionsWillChange =
      Observer<>{map.materialCollectionsWillChangeNotifier};
    auto materialCollectionsDidChange =
      Observer<>{map.materialCollectionsDidChangeNotifier};

    const auto faces = map.worldNode().defaultLayer()->children()
                       | std::views::transform([&](const auto* node) {
                           const auto* brushNode =
                             dynamic_cast<const mdl::BrushNode*>(node);
                           REQUIRE(brushNode);
                           return &brushNode->brush().faces().front();
                         })
                       | kdl::ranges::to<std::vector>();

    REQUIRE(faces.size() == 4);
    REQUIRE_THAT(
      faces
        | std::views::transform([](const auto* face) { return face->materialName(); }),
      RangeEquals(std::vector<std::string>{
        "b_pv_v1a1", "e1m1/b_pv_v1a2", "e1m1/f1/b_rc_v4", "lavatest"}));

    REQUIRE(std::ranges::none_of(
      faces, [](const auto* face) { return face->material() == nullptr; }));

    reloadMaterialCollections(map);
    CHECK(materialCollectionsWillChange.notifications == std::vector<std::tuple<>>{{}});
    CHECK(materialCollectionsDidChange.notifications == std::vector<std::tuple<>>{{}});

    CHECK(std::ranges::none_of(
      faces, [](const auto* face) { return face->material() == nullptr; }));
  }

  SECTION("reloadMaterialCollections picks up materials added to disk")
  {
    auto env = fs::TestEnvironment{};
    env.createDirectory("textures");
    env.createFile("textures/tex1.png", "tex1");

    auto gameConfig = DefaultGameInfo.gameConfig;
    gameConfig.materialConfig.extensions = {".png"};
    gameConfig.materialConfig.palette = std::filesystem::path{};

    auto fixtureConfig = MapFixtureConfig{};
    fixtureConfig.gameInfo = detail::makeGameInfoFixture(gameConfig, env.dir());

    auto& map = fixture.create(fixtureConfig);

    REQUIRE(map.materialManager().collections().size() == 1);
    REQUIRE(map.materialManager().collections().front().materials().size() == 1);

    env.createFile("textures/tex2.png", "tex2");
    reloadMaterialCollections(map);

    REQUIRE(map.materialManager().collections().size() == 1);
    CHECK(map.materialManager().collections().front().materials().size() == 2);
  }

  SECTION("reloadEntityDefinitions")
  {
    const auto fgdFilename = "Test.fgd";

    auto env = fs::TestEnvironment{};
    env.createFile(fgdFilename, R"x(
@SolidClass = worldspawn : "World entity"
[
  message(string) : "Text on entering the world"
]
    )x");

    auto& map = fixture.create();

    auto entityDefinitionsWillChange =
      Observer<>{map.entityDefinitionsWillChangeNotifier};
    auto entityDefinitionsDidChange = Observer<>{map.entityDefinitionsDidChangeNotifier};

    setEntityDefinitionFile(
      map, EntityDefinitionFileSpec::makeExternal(env.dir() / fgdFilename));

    REQUIRE(entityDefinitionsWillChange.notifications == std::vector<std::tuple<>>{{}});
    REQUIRE(entityDefinitionsDidChange.notifications == std::vector<std::tuple<>>{{}});

    entityDefinitionsWillChange.reset();
    entityDefinitionsDidChange.reset();

    REQUIRE(
      entityDefinitionFile(map)
      == EntityDefinitionFileSpec::makeExternal(env.dir() / fgdFilename));

    reloadEntityDefinitions(map);

    CHECK(entityDefinitionsWillChange.notifications == std::vector<std::tuple<>>{{}});
    CHECK(entityDefinitionsDidChange.notifications == std::vector<std::tuple<>>{{}});
  }
}

// Synthetic, opt-in timing control; no game assets, decoding or timing assertions.
TEST_CASE("Material collection selection profiling", "[.][profiling]")
{
  auto fixture = MapFixture{};
  auto& map = fixture.create();
  auto collections = std::vector<gl::MaterialCollection>{};
  for (auto i = 8192; i > 0; --i)
  {
    collections.emplace_back(
      "materials/folder" + std::to_string(i), std::vector<gl::Material>{});
  }
  map.materialManager().clear();
  map.materialManager().setMaterialCollections(std::move(collections));
  const auto start = std::chrono::steady_clock::now();
  for (auto i = 0; i < 8; ++i)
  {
    const auto enabled = enabledMaterialCollections(map);
    CHECK(enabled.size() == 8192);
    CHECK(enabled.front() == std::filesystem::path{"materials/folder1"});
    CHECK(enabled.back() == std::filesystem::path{"materials/folder8192"});
    CHECK(disabledMaterialCollections(map).empty());
  }
  std::cout << "COLLECTION_SELECTION all_enabled_ms="
            << std::chrono::duration<double, std::milli>(
                 std::chrono::steady_clock::now() - start)
                 .count()
            << '\n';
}

} // namespace tb::mdl

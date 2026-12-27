/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "TestPreferenceStore.h"
#include "base/PreferenceManager.h"
#include "fs/TestEnvironment.h"
#include "gl/Material.h"
#include "gl/MaterialCollection.h"
#include "gl/MaterialManager.h"
#include "gl/Texture.h"
#include "gl/TextureResource.h"
#include "mdl/EntityDefinitionFileSpec.h"
#include "mdl/EntityNode.h"
#include "mdl/LayerNode.h"
#include "mdl/Map.h"
#include "mdl/MapFixture.h"
#include "mdl/MapFormat.h"
#include "mdl/Map_Assets.h"
#include "mdl/Map_Entities.h"
#include "mdl/Map_Geometry.h"
#include "mdl/Map_Nodes.h"
#include "mdl/Map_Selection.h"
#include "mdl/WorldNode.h"
#include "render/EntityDecalRenderer.h"
#include "render/MapRenderer.h"

#include "kd/result.h"

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

namespace tb::render
{
struct DecalRendererTest
{
  static EntityDecalRenderer& decals(MapRenderer& renderer)
  {
    return *renderer.m_entityDecalRenderer;
  }
};

namespace
{
constexpr auto fgd = R"(
@SolidClass = worldspawn : "World" []
@PointClass decal() = infodecal : "Decal" [ texture(decal) : "Texture" ]
)";

// A floor whose surface is at a height of 0, and a decal two units above it.
constexpr auto vmf = R"vmf(world { "id" "1" "classname" "worldspawn" solid { "id" "2"
side { "id" "3" "plane" "(-64 64 0) (64 64 0) (64 -64 0)" "material" "floor" "uaxis" "[1 0 0 0] 1" "vaxis" "[0 -1 0 0] 1" "rotation" "0" "lightmapscale" "16" }
side { "id" "4" "plane" "(-64 -64 -16) (64 -64 -16) (64 64 -16)" "material" "floor" "uaxis" "[1 0 0 0] 1" "vaxis" "[0 -1 0 0] 1" "rotation" "0" "lightmapscale" "16" }
side { "id" "5" "plane" "(-64 64 0) (-64 -64 0) (-64 -64 -16)" "material" "floor" "uaxis" "[0 1 0 0] 1" "vaxis" "[0 0 -1 0] 1" "rotation" "0" "lightmapscale" "16" }
side { "id" "6" "plane" "(64 64 -16) (64 -64 -16) (64 -64 0)" "material" "floor" "uaxis" "[0 1 0 0] 1" "vaxis" "[0 0 -1 0] 1" "rotation" "0" "lightmapscale" "16" }
side { "id" "7" "plane" "(64 64 0) (-64 64 0) (-64 64 -16)" "material" "floor" "uaxis" "[1 0 0 0] 1" "vaxis" "[0 0 -1 0] 1" "rotation" "0" "lightmapscale" "16" }
side { "id" "8" "plane" "(64 -64 -16) (-64 -64 -16) (-64 -64 0)" "material" "floor" "uaxis" "[1 0 0 0] 1" "vaxis" "[0 0 -1 0] 1" "rotation" "0" "lightmapscale" "16" }
} }
)vmf";

constexpr auto decalEntity =
  R"(entity { "id" "9" "classname" "infodecal" "origin" "0 0 2" "texture" "decals/a" })";

constexpr auto overlayEntity =
  R"(entity { "id" "9" "classname" "info_overlay" "material" "decals/a"
"StartU" "0" "EndU" "1" "StartV" "1" "EndV" "0" "BasisOrigin" "0 0 0"
"BasisU" "1 0 0" "BasisV" "0 1 0" "BasisNormal" "0 0 1"
"uv0" "-8 -8 0" "uv1" "-8 8 0" "uv2" "8 8 0" "uv3" "8 -8 0" "sides" "3" "origin" "0 0 0" })";

struct TestPreferences
{
  TestPreferences()
  {
    PreferenceManager::createInstance(std::make_unique<TestPreferenceStore>(), true);
  }
  ~TestPreferences() { PreferenceManager::destroyInstance(); }
};

struct DecalFixture
{
  TestPreferences preferences; // Outlives the map.
  fs::TestEnvironment env;
  mdl::MapFixture fixture;
  mdl::Map& map;
  mdl::EntityNode* decal;
  std::shared_ptr<gl::TextureResource> pending;

  explicit DecalFixture(const std::string& entity = decalEntity)
    : map{load(entity)}
    , decal{dynamic_cast<mdl::EntityNode*>(
        map.worldNode().defaultLayer()->children().back())}
    , pending{std::make_shared<gl::TextureResource>(gl::ResourceLoader<gl::Texture>{
        [] { return Result<gl::Texture>{Error{"not in this test"}}; }})}
  {
    REQUIRE(decal);

    auto materials = std::vector<gl::Material>{};
    materials.emplace_back("decals/a", gl::createTextureResource(gl::Texture{16, 16}));
    pending->setLoadingPolicy(gl::ResourceLoadingPolicy::OnDemand);
    materials.emplace_back("decals/pending", pending);
    auto collections = std::vector<gl::MaterialCollection>{};
    collections.emplace_back(std::move(materials));
    map.materialManager().setMaterialCollections(std::move(collections));
  }

  mdl::Map& load(const std::string& entity)
  {
    env.createFile("decal.fgd", fgd);
    env.createFile("map.vmf", vmf + entity);
    return fixture.load(env.dir() / "map.vmf", {.mapFormat = mdl::MapFormat::SourceVMF});
  }

  void loadDefinitions()
  {
    mdl::setEntityDefinitionFile(
      map, mdl::EntityDefinitionFileSpec::makeExternal(env.dir() / "decal.fgd"));
  }

  void set(const std::string& key, const std::string& value)
  {
    mdl::deselectAll(map);
    mdl::selectNodes(map, {decal});
    mdl::setEntityProperty(map, key, value);
    mdl::deselectAll(map);
  }
};
} // namespace

TEST_CASE("EntityDecalRenderer follows the definitions of a map that is already open")
{
  auto fixture = DecalFixture{};
  auto renderer = MapRenderer{fixture.map};
  auto& decals = DecalRendererTest::decals(renderer);
  CHECK_FALSE(decals.validate());
  CHECK_FALSE(decals.showsDecal(*fixture.decal));

  fixture.loadDefinitions();
  CHECK(decals.validate());
  CHECK(decals.showsDecal(*fixture.decal));
  CHECK_FALSE(decals.validate()); // Nothing has changed since.

  fixture.env.createFile("other.fgd", "@PointClass = infodecal : \"No decal\" []");
  mdl::setEntityDefinitionFile(
    fixture.map,
    mdl::EntityDefinitionFileSpec::makeExternal(fixture.env.dir() / "other.fgd"));
  CHECK_NOTHROW(decals.validate());
  CHECK_FALSE(decals.showsDecal(*fixture.decal));
}

TEST_CASE("EntityDecalRenderer reports which decals are visible")
{
  auto fixture = DecalFixture{};
  auto& map = fixture.map;
  auto renderer = MapRenderer{map};
  auto& decals = DecalRendererTest::decals(renderer);
  fixture.loadDefinitions();
  REQUIRE(decals.validate());
  REQUIRE(decals.showsDecal(*fixture.decal));

  SECTION("not away from a surface")
  {
    fixture.set("origin", "0 0 8");
    CHECK(decals.validate());
    CHECK_FALSE(decals.showsDecal(*fixture.decal));

    fixture.set("origin", "0 0 3");
    CHECK(decals.validate());
    CHECK(decals.showsDecal(*fixture.decal));
  }

  SECTION("not without a material")
  {
    fixture.set("texture", "decals/missing");
    CHECK(decals.validate());
    CHECK_FALSE(decals.showsDecal(*fixture.decal));
  }

  SECTION("not before its texture is loaded, which it asks for")
  {
    fixture.set("texture", "decals/pending");
    CHECK_FALSE(fixture.pending->needsProcessing());
    CHECK(decals.validate());
    CHECK_FALSE(decals.showsDecal(*fixture.decal));
    CHECK(fixture.pending->needsProcessing());
  }

  SECTION("not after it was removed")
  {
    mdl::selectNodes(map, {fixture.decal});
    mdl::removeSelectedNodes(map);
    CHECK_FALSE(decals.showsDecal(*fixture.decal));
    map.undoCommand();
    decals.validate();
    CHECK(decals.showsDecal(*fixture.decal));
  }
}

TEST_CASE("EntityDecalRenderer shows an info_overlay on the sides it lists")
{
  auto fixture = DecalFixture{overlayEntity};
  auto& map = fixture.map;
  auto renderer = MapRenderer{map};
  auto& decals = DecalRendererTest::decals(renderer);

  // Whatever the definitions say.
  CHECK(decals.validate());
  REQUIRE(decals.showsDecal(*fixture.decal));

  SECTION("not on others")
  {
    fixture.set("sides", "4 5");
    CHECK(decals.validate());
    CHECK_FALSE(decals.showsDecal(*fixture.decal));
    fixture.set("sides", "5 3");
    CHECK(decals.validate());
    CHECK(decals.showsDecal(*fixture.decal));
  }

  SECTION("follows a move to nowhere and back")
  {
    mdl::selectNodes(map, {fixture.decal});
    mdl::translateSelection(map, {0, 0, 512});
    CHECK(decals.validate());
    CHECK_FALSE(decals.showsDecal(*fixture.decal));
    mdl::translateSelection(map, {16, 0, -512});
    CHECK(decals.validate());
    CHECK(decals.showsDecal(*fixture.decal));
  }

  SECTION("not without an image")
  {
    fixture.set("material", "");
    decals.validate();
    CHECK_FALSE(decals.showsDecal(*fixture.decal));
    fixture.set("material", "decals/a");
    CHECK(decals.validate());
    CHECK(decals.showsDecal(*fixture.decal));
  }

  SECTION("goes with the brush")
  {
    auto* brush = map.worldNode().defaultLayer()->children().front();
    mdl::selectNodes(map, {brush});
    REQUIRE(mdl::removeSelectedNodes(map));
    CHECK(decals.validate());
    CHECK_FALSE(decals.showsDecal(*fixture.decal));
    map.undoCommand();
    CHECK(decals.validate());
    CHECK(decals.showsDecal(*fixture.decal));
  }
}
} // namespace tb::render

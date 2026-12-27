/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "mdl/Brush.h"
#include "mdl/BrushBuilder.h"
#include "mdl/BrushFace.h"
#include "mdl/CatchConfig.h"
#include "mdl/EntityDefinition.h"
#include "mdl/Grid.h"
#include "mdl/MapFormat.h"
#include "mdl/PropertyDefinition.h"
#include "mdl/SourceDecal.h"

#include "kd/result.h"

#include <algorithm>
#include <string>

#include <catch2/catch_test_macros.hpp>

namespace tb::mdl
{
namespace
{
const auto WorldBounds = vm::bbox3d{8192.0};

Brush cuboid(const vm::bbox3d& bounds, const std::string& material = "brick/wall")
{
  return BrushBuilder{MapFormat::SourceVMF, WorldBounds}.createCuboid(bounds, material)
         | kdl::value();
}

const BrushFace& faceWithNormal(const Brush& brush, const vm::vec3d& normal)
{
  return *std::ranges::find_if(brush.faces(), [&](const auto& face) {
    return vm::is_equal(face.boundary().normal, normal, 1e-9);
  });
}

vm::bbox3d boundsOf(const std::vector<SourceDecalVertex>& polygon)
{
  return vm::bbox3d::merge_all(
    polygon.begin(), polygon.end(), [](const auto& vertex) { return vertex.position; });
}

vm::vec2f uvAt(const std::vector<SourceDecalVertex>& polygon, const vm::vec3d& position)
{
  const auto it = std::ranges::find_if(polygon, [&](const auto& vertex) {
    return vm::is_equal(vertex.position, position, 1e-6);
  });
  REQUIRE(it != polygon.end());
  return it->uv;
}
} // namespace

TEST_CASE("sourceDecalPolygon")
{
  const auto brush = cuboid(vm::bbox3d{{0, 0, 0}, {256, 256, 256}});

  SECTION("a floor decal has its top towards +Y and s along +X")
  {
    const auto& top = faceWithNormal(brush, {0, 0, 1});
    const auto polygon = sourceDecalPolygon(brush, top, {128, 128, 256}, {64, 32});

    REQUIRE(polygon.size() == 4);
    CHECK(boundsOf(polygon) == vm::bbox3d{{96, 112, 256}, {160, 144, 256}});
    CHECK(uvAt(polygon, {96, 144, 256}) == vm::vec2f{0, 0});
    CHECK(uvAt(polygon, {160, 144, 256}) == vm::vec2f{1, 0});
    CHECK(uvAt(polygon, {96, 112, 256}) == vm::vec2f{0, 1});

    // Same winding as the face it covers.
    const auto plane =
      vm::from_points(polygon[0].position, polygon[1].position, polygon[2].position);
    REQUIRE(plane);
    CHECK(vm::is_equal(plane->normal, top.boundary().normal, 1e-9));
  }

  SECTION("a wall decal is upright and readable from the front")
  {
    // Looking along -X at this face, +Y is to the right.
    const auto& wall = faceWithNormal(brush, {1, 0, 0});
    const auto polygon = sourceDecalPolygon(brush, wall, {258, 128, 128}, {64, 32});

    REQUIRE(polygon.size() == 4);
    CHECK(uvAt(polygon, {256, 96, 144}) == vm::vec2f{0, 0});
    CHECK(uvAt(polygon, {256, 160, 144}) == vm::vec2f{1, 0});
    CHECK(uvAt(polygon, {256, 96, 112}) == vm::vec2f{0, 1});
  }

  SECTION("the decal ends at the edges of the face")
  {
    const auto& top = faceWithNormal(brush, {0, 0, 1});
    const auto polygon = sourceDecalPolygon(brush, top, {0, 128, 256}, {64, 64});

    REQUIRE(polygon.size() == 4);
    CHECK(boundsOf(polygon) == vm::bbox3d{{0, 96, 256}, {32, 160, 256}});
    CHECK(uvAt(polygon, {0, 160, 256}) == vm::vec2f{0.5f, 0});
    CHECK(sourceDecalPolygon(brush, top, {-64, 128, 256}, {64, 64}).empty());
  }

  SECTION("only surfaces within reach of the origin are printed on")
  {
    const auto& top = faceWithNormal(brush, {0, 0, 1});
    CHECK_FALSE(sourceDecalPolygon(brush, top, {128, 128, 260}, {64, 64}).empty());
    CHECK_FALSE(sourceDecalPolygon(brush, top, {128, 128, 252}, {64, 64}).empty());
    CHECK(sourceDecalPolygon(brush, top, {128, 128, 264}, {64, 64}).empty());
    CHECK(sourceDecalPolygon(brush, top, {128, 128, 256}, {0, 64}).empty());
  }

  SECTION("surfaces that the game does not draw stay empty")
  {
    const auto isEmpty = [](const std::string& material) {
      const auto tool = cuboid(vm::bbox3d{{0, 0, 0}, {256, 256, 256}}, material);
      return sourceDecalPolygon(
               tool, faceWithNormal(tool, {0, 0, 1}), {128, 128, 256}, {64, 64})
        .empty();
    };
    CHECK(isEmpty("tools/toolsnodraw"));
    CHECK(isEmpty("TOOLS/TOOLSTRIGGER"));
    CHECK_FALSE(isEmpty("tools/toolsblack"));
  }
}

TEST_CASE("sourceDecalBounds")
{
  // Half of the 100 unit diagonal plus the reach of a decal.
  CHECK(
    sourceDecalBounds({10, 20, 30}, {60, 80})
    == vm::bbox3d{{-44, -34, -24}, {64, 74, 84}});
}

TEST_CASE("sourceDecalOrigin")
{
  const auto grid = Grid{4}; // 16 units
  const auto down = vm::ray3d{{100, 41, 500}, {0, 0, -1}};

  SECTION("a surface off the grid is still met exactly")
  {
    CHECK(
      sourceDecalOrigin(grid, vm::plane3d{{0, 0, 13}, {0, 0, 1}}, down)
      == vm::vec3d{96, 48, 13});
  }

  SECTION("a slope is met on the slope")
  {
    const auto slope = vm::plane3d{{0, 0, 0}, vm::normalize(vm::vec3d{-1, 0, 2})};
    const auto origin = sourceDecalOrigin(grid, slope, down);
    REQUIRE(origin);
    CHECK(vm::is_equal(*origin, vm::vec3d{96, 48, 48}, 1e-9));
  }

  SECTION("a ray along the surface has no origin")
  {
    CHECK_FALSE(sourceDecalOrigin(
      grid, vm::plane3d{{0, 0, 0}, {0, 0, 1}}, vm::ray3d{{0, 0, 8}, {1, 0, 0}}));
  }
}

TEST_CASE("isDecalMaterialKey")
{
  const auto definition = [](const std::string& name, PropertyValueType type) {
    auto result = EntityDefinition{name, {}, {}, {{"texture", std::move(type), "", ""}}};
    result.pointEntityDefinition = PointEntityDefinition{vm::bbox3d{8.0}, {}, {}};
    return result;
  };
  using Material = PropertyValueTypes::Material;

  CHECK(isDecalMaterialKey(definition("any", Material{{}, true}), "texture"));
  CHECK(isDecalMaterialKey(definition("info_overlay", Material{}), "texture"));
  CHECK_FALSE(isDecalMaterialKey(definition("env_smokestack", Material{}), "texture"));
  CHECK_FALSE(isDecalMaterialKey(definition("any", Material{{}, true}), "material"));
  CHECK_FALSE(isDecalMaterialKey(
    definition("info_overlay", PropertyValueTypes::String{}), "texture"));

  auto infodecal = definition("infodecal", Material{});
  CHECK_FALSE(isDecalEntity(infodecal));
  infodecal.pointEntityDefinition->decalDefinition =
    DecalDefinition{el::ExpressionNode{el::VariableExpression{"texture"}}};
  CHECK(isDecalEntity(infodecal));
  CHECK(isDecalMaterialKey(infodecal, "texture"));
}

TEST_CASE("isDecalMaterialName")
{
  CHECK(isDecalMaterialName("decals/sitea"));
  CHECK(isDecalMaterialName("overlays/stain"));
  CHECK(isDecalMaterialName("de_chateau/{arrow"));
  CHECK(isDecalMaterialName("DE_TRAIN/TRAIN_LOGO_DECAL_01"));
  CHECK_FALSE(isDecalMaterialName("brick/wall"));
  CHECK_FALSE(isDecalMaterialName("editor/translucentflatdecal"));
}

TEST_CASE("isDecalMaterialText")
{
  CHECK(isDecalMaterialText("LightmappedGeneric\n{\n\t\"$decal\" \"1\"\n}"));
  CHECK(isDecalMaterialText("LightmappedGeneric { $Decal 1 }"));
  CHECK(isDecalMaterialText("\"DecalModulate\"\n{\n\t\"$basetexture\" \"a\"\n}"));
  CHECK_FALSE(isDecalMaterialText("LightmappedGeneric { \"$decal\" \"0\" }"));
  CHECK_FALSE(isDecalMaterialText("LightmappedGeneric { \"$decalscale\" \"1\" }"));
  CHECK_FALSE(isDecalMaterialText("LightmappedGeneric { \"$nodecal\" \"1\" }"));
  CHECK_FALSE(isDecalMaterialText(""));
}
} // namespace tb::mdl

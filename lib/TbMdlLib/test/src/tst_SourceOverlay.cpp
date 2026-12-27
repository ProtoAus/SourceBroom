/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "mdl/Brush.h"
#include "mdl/BrushBuilder.h"
#include "mdl/BrushFace.h"
#include "mdl/CatchConfig.h"
#include "mdl/Entity.h"
#include "mdl/EntityDefinition.h"
#include "mdl/MapFormat.h"
#include "mdl/PropertyDefinition.h"
#include "mdl/SourceOverlay.h"

#include "kd/result.h"

#include "vm/mat_ext.h"

#include <algorithm>
#include <string>
#include <vector>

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

// As Hammer writes it, but with text that we would format differently.
std::vector<EntityProperty> hammerOverlay()
{
  return {
    {"classname", "info_overlay"},
    {"material", "overlays/arrow"},
    {"StartU", "0"},
    {"EndU", "1.0"},
    {"StartV", "0"},
    {"EndV", "1"},
    {"BasisOrigin", "100.50 -0 64"},
    {"BasisU", "1 0 0"},
    {"BasisV", "0 0 -1"},
    {"BasisNormal", "0 1 0"},
    {"uv0", "-32 -16 0"},
    {"uv1", "-32 16 0"},
    {"uv2", "32 16 0"},
    {"uv3", "32 -16 0"},
    {"sides", "12 7  300"},
    {"origin", "100.50 0 64"},
    {"targetname", "sign"}};
}

Entity with(
  std::vector<EntityProperty> properties,
  const std::string& key,
  const std::string& value)
{
  auto entity = Entity{std::move(properties)};
  entity.addOrUpdateProperty(key, value);
  return entity;
}

vm::vec2f uvAt(
  const std::vector<std::vector<SourceDecalVertex>>& polygons, const vm::vec3d& position)
{
  for (const auto& polygon : polygons)
  {
    for (const auto& vertex : polygon)
    {
      if (vm::is_equal(vertex.position, position, 1e-6))
      {
        return vertex.uv;
      }
    }
  }
  FAIL("no vertex there");
  return {};
}

vm::bbox3d boundsOf(const std::vector<std::vector<SourceDecalVertex>>& polygons)
{
  auto positions = std::vector<vm::vec3d>{};
  for (const auto& polygon : polygons)
  {
    for (const auto& vertex : polygon)
    {
      positions.push_back(vertex.position);
    }
  }
  REQUIRE(!positions.empty());
  return vm::bbox3d::merge_all(positions.begin(), positions.end());
}

// Where in the world each corner of the image is.
vm::vec3d imagePosition(const SourceOverlay& overlay, const vm::vec2d& uv)
{
  const auto positions = overlay.positions();
  const auto s = (uv.x() - overlay.start.x()) / (overlay.end.x() - overlay.start.x());
  const auto t = (uv.y() - overlay.start.y()) / (overlay.end.y() - overlay.start.y());
  return positions[0] + (positions[3] - positions[0]) * s
         + (positions[1] - positions[0]) * t;
}
} // namespace

TEST_CASE("readSourceOverlay")
{
  SECTION("reads what Hammer writes")
  {
    const auto overlay = readSourceOverlay(Entity{hammerOverlay()});
    REQUIRE(overlay);
    CHECK(overlay->origin == vm::vec3d{100.5, 0, 64});
    CHECK(overlay->u == vm::vec3d{1, 0, 0});
    CHECK(overlay->v == vm::vec3d{0, 0, -1});
    CHECK(overlay->normal == vm::vec3d{0, 1, 0});
    CHECK(overlay->corners[1] == vm::vec2d{-32, 16});
    CHECK(overlay->start == vm::vec2d{0, 0});
    CHECK(overlay->end == vm::vec2d{1, 1});
    CHECK(overlay->sides == std::vector<std::string>{"12", "7", "300"});
    CHECK(overlay->size() == vm::vec2d{64, 32});
    CHECK(overlay->bounds() == vm::bbox3d{{68.5, 0, 48}, {132.5, 4, 80}});
  }

  SECTION("ignores the case of keys like Source does")
  {
    auto properties = hammerOverlay();
    for (auto& property : properties)
    {
      auto key = property.key();
      std::ranges::transform(
        key, key.begin(), [](const unsigned char c) { return char(std::tolower(c)); });
      property.setKey(key);
    }
    CHECK(
      readSourceOverlay(Entity{std::move(properties)})
      == readSourceOverlay(Entity{hammerOverlay()}));
  }

  SECTION("accepts an overlay on no sides")
  {
    CHECK(readSourceOverlay(with(hammerOverlay(), "sides", ""))->sides.empty());

    auto entity = Entity{hammerOverlay()};
    entity.removeProperty("sides");
    REQUIRE(readSourceOverlay(entity));
    CHECK(readSourceOverlay(entity)->sides.empty());
    writeSourceOverlay(entity, *readSourceOverlay(entity));
    CHECK_FALSE(entity.hasProperty("sides"));
  }

  SECTION("refuses what it cannot be sure about")
  {
    CHECK_FALSE(readSourceOverlay(with(hammerOverlay(), "classname", "infodecal")));
    CHECK_FALSE(readSourceOverlay(with(hammerOverlay(), "BasisU", "1 0")));
    CHECK_FALSE(readSourceOverlay(with(hammerOverlay(), "BasisU", "1 0 0 0")));
    CHECK_FALSE(readSourceOverlay(with(hammerOverlay(), "BasisU", "1 0 nan")));
    CHECK_FALSE(readSourceOverlay(with(hammerOverlay(), "BasisOrigin", "1 0 0x")));
    CHECK_FALSE(readSourceOverlay(with(hammerOverlay(), "StartU", "")));
    CHECK_FALSE(readSourceOverlay(with(hammerOverlay(), "sides", "12 x")));
    // Which of the two counts?
    CHECK_FALSE(readSourceOverlay(with(hammerOverlay(), "startu", "0.5")));
    CHECK_FALSE(readSourceOverlay(Entity{{{"classname", "info_overlay"}}}));
    CHECK_FALSE(
      readSourceOverlay(Entity{{{"classname", "info_overlay"}, {"sides", "8"}}}));
  }
}

TEST_CASE("writeSourceOverlay")
{
  SECTION("keeps the text of everything that did not change")
  {
    auto entity = Entity{hammerOverlay()};
    auto overlay = *readSourceOverlay(entity);
    writeSourceOverlay(entity, overlay);
    CHECK(entity == Entity{hammerOverlay()});

    overlay.corners[2] = {40, 16};
    writeSourceOverlay(entity, overlay);
    CHECK(entity == with(hammerOverlay(), "uv2", "40 16 0"));
  }

  SECTION("takes the origin of the entity along")
  {
    auto entity = Entity{hammerOverlay()};
    auto overlay = *readSourceOverlay(entity);
    overlay.origin = {36.5, 0, 64.123456};
    writeSourceOverlay(entity, overlay);
    CHECK(*entity.property("BasisOrigin") == "36.5 0 64.1235");
    CHECK(*entity.property("origin") == "36.5 0 64.1235");
  }

  SECTION("writes a new overlay completely and with the keys of the game")
  {
    auto definition = EntityDefinition{"info_overlay", {}, {}, {}};
    definition.propertyDefinitions.push_back(
      {"basisorigin", PropertyValueTypes::String{}, "", ""});

    auto entity = Entity{{{"classname", "info_overlay"}}};
    const auto overlay = makeSourceOverlay({1, 2, 3}, {0, 0, 1}, {64, 32});
    writeSourceOverlay(entity, overlay, &definition);

    CHECK(readSourceOverlay(entity) == overlay);
    CHECK(*entity.property("basisorigin") == "1 2 3");
    CHECK(*entity.property("BasisNormal") == "0 0 1");
    CHECK(*entity.property("uv0") == "-32 -16 0");
    CHECK(*entity.property("StartV") == "1");
    CHECK(*entity.property("sides") == "");
    CHECK(*entity.property("origin") == "1 2 3");
  }
}

TEST_CASE("sourceOverlayPolygons")
{
  const auto brush = cuboid(vm::bbox3d{{0, 0, 0}, {256, 256, 256}});

  SECTION("a new overlay is upright on a wall")
  {
    // Seen from outside, +X is to the right on this wall.
    const auto& wall = faceWithNormal(brush, {0, -1, 0});
    const auto overlay = makeSourceOverlay({128, 0, 128}, {0, -1, 0}, {64, 32});
    const auto polygons = sourceOverlayPolygons(overlay, brush, wall);

    CHECK(boundsOf(polygons) == vm::bbox3d{{96, 0, 112}, {160, 0, 144}});
    CHECK(uvAt(polygons, {96, 0, 144}) == vm::vec2f{0, 0});
    CHECK(uvAt(polygons, {160, 0, 144}) == vm::vec2f{1, 0});
    CHECK(uvAt(polygons, {96, 0, 112}) == vm::vec2f{0, 1});
    CHECK(uvAt(polygons, {160, 0, 112}) == vm::vec2f{1, 1});
  }

  SECTION("faces the player like a decal does")
  {
    const auto facing = [](const auto& polygon, const vm::vec3d& normal) {
      const auto plane =
        vm::from_points(polygon[0].position, polygon[1].position, polygon[2].position);
      return plane && vm::is_equal(plane->normal, normal, 1e-6);
    };
    for (const auto& face : brush.faces())
    {
      const auto& normal = face.boundary().normal;
      const auto origin = face.boundsCenter();
      REQUIRE(facing(sourceDecalPolygon(brush, face, origin, {64, 32}), normal));

      auto overlay = makeSourceOverlay(origin, normal, {64, 32});
      const auto polygons = sourceOverlayPolygons(overlay, brush, face);
      REQUIRE(polygons.size() == 2);
      CHECK(facing(polygons[0], normal));
      CHECK(facing(polygons[1], normal));

      std::swap(overlay.corners[0], overlay.corners[3]);
      std::swap(overlay.corners[1], overlay.corners[2]);
      for (const auto& polygon : sourceOverlayPolygons(overlay, brush, face))
      {
        CHECK(facing(polygon, normal));
      }
    }
  }

  SECTION("stops at the edges of a face")
  {
    const auto& top = faceWithNormal(brush, {0, 0, 1});
    const auto overlay = makeSourceOverlay({256, 128, 256}, {0, 0, 1}, {64, 64});
    const auto polygons = sourceOverlayPolygons(overlay, brush, top);

    CHECK(
      vm::is_equal(
        boundsOf(polygons), vm::bbox3d{{224, 96, 256}, {256, 160, 256}}, 1e-6));
    CHECK(uvAt(polygons, {256, 160, 256}) == vm::vec2f{0.5f, 0});
  }

  SECTION("reaches a face at another height and around a gentle corner")
  {
    const auto& top = faceWithNormal(brush, {0, 0, 1});
    auto overlay = makeSourceOverlay({128, 128, 200}, {0, 0, 1}, {64, 64});
    CHECK(
      boundsOf(sourceOverlayPolygons(overlay, brush, top))
      == vm::bbox3d{{96, 96, 256}, {160, 160, 256}});
  }

  SECTION("misses other faces and faces that are not there in game")
  {
    const auto overlay = makeSourceOverlay({128, 128, 256}, {0, 0, 1}, {64, 64});
    CHECK(
      sourceOverlayPolygons(overlay, brush, faceWithNormal(brush, {0, 0, -1})).empty());
    CHECK(
      sourceOverlayPolygons(overlay, brush, faceWithNormal(brush, {1, 0, 0})).empty());
    const auto away = makeSourceOverlay({512, 128, 256}, {0, 0, 1}, {64, 64});
    CHECK(sourceOverlayPolygons(away, brush, faceWithNormal(brush, {0, 0, 1})).empty());

    const auto nodraw =
      cuboid(vm::bbox3d{{0, 0, 0}, {256, 256, 256}}, "tools/toolsnodraw");
    CHECK(
      sourceOverlayPolygons(overlay, nodraw, faceWithNormal(nodraw, {0, 0, 1})).empty());
  }

  SECTION("a dragged corner distorts the image")
  {
    const auto& top = faceWithNormal(brush, {0, 0, 1});
    auto overlay = makeSourceOverlay({128, 128, 256}, {0, 0, 1}, {64, 64});
    overlay.corners[2] = {64, 48};
    const auto polygons = sourceOverlayPolygons(overlay, brush, top);
    CHECK(uvAt(polygons, {192, 176, 256}) == vm::vec2f{1, 0});
    CHECK(uvAt(polygons, {96, 96, 256}) == vm::vec2f{0, 1});
  }
}

TEST_CASE("transformSourceOverlay")
{
  const auto overlay = makeSourceOverlay({128, 64, 0}, {0, 0, 1}, {64, 32});

  SECTION("moves")
  {
    auto expected = overlay;
    expected.origin = {128, 80, 16};
    CHECK(
      transformSourceOverlay(overlay, vm::translation_matrix(vm::vec3d{0, 16, 16}))
      == expected);
  }

  SECTION("turns with the image")
  {
    const auto turn = vm::rotation_matrix(vm::vec3d{0, 0, 1}, vm::to_radians(90.0));
    const auto turned = transformSourceOverlay(overlay, turn);
    REQUIRE(turned);
    CHECK(vm::is_equal(turned->origin, vm::vec3d{-64, 128, 0}, 1e-6));
    CHECK(vm::is_equal(turned->u, vm::vec3d{0, 1, 0}, 1e-6));
    CHECK(vm::is_equal(turned->v, vm::vec3d{-1, 0, 0}, 1e-6));
    CHECK(vm::is_equal(turned->corners[0], overlay.corners[0], 1e-6));
    CHECK(turned->start == overlay.start);
  }

  SECTION("stretches")
  {
    const auto scaled =
      transformSourceOverlay(overlay, vm::scaling_matrix(vm::vec3d{2, 1, 1}));
    REQUIRE(scaled);
    CHECK(scaled->size() == vm::vec2d{128, 32});
    CHECK(scaled->u == overlay.u);
  }

  SECTION("mirrors the image but stays right-handed")
  {
    const auto mirror = vm::mirror_matrix<double>(vm::axis::x);
    const auto mirrored = transformSourceOverlay(overlay, mirror);
    REQUIRE(mirrored);
    CHECK(vm::is_equal(vm::cross(mirrored->u, mirrored->v), mirrored->normal, 1e-6));
    CHECK(mirrored->normal == vm::vec3d{0, 0, 1});
    for (const auto& uv :
         {vm::vec2d{0, 0}, vm::vec2d{1, 0}, vm::vec2d{0, 1}, vm::vec2d{1, 1}})
    {
      CHECK(
        vm::is_equal(
          imagePosition(*mirrored, uv), mirror * imagePosition(overlay, uv), 1e-6));
    }
    // Still clockwise from the lower left.
    CHECK(mirrored->corners == overlay.corners);
    CHECK(transformSourceOverlay(*mirrored, mirror) == overlay);
  }

  SECTION("refuses to flatten the image to nothing")
  {
    CHECK_FALSE(transformSourceOverlay(overlay, vm::scaling_matrix(vm::vec3d{0, 1, 1})));
  }
}

TEST_CASE("alignSourceOverlay keeps the angle to the upright position")
{
  const auto brush = cuboid(vm::bbox3d{{0, 0, 0}, {256, 256, 256}});
  const auto& south = faceWithNormal(brush, {0, -1, 0});
  const auto& east = faceWithNormal(brush, {1, 0, 0});

  const auto upright = makeSourceOverlay({128, -3, 128}, {0, -1, 0}, {64, 32});
  CHECK(alignSourceOverlay(upright, south).origin == vm::vec3d{128, 0, 128});
  const auto onEast = alignSourceOverlay(upright, east);
  CHECK(vm::is_equal(onEast.v, vm::vec3d{0, 0, 1}, 1e-6));
  CHECK(onEast.normal == vm::vec3d{1, 0, 0});
  CHECK(onEast.origin == vm::vec3d{256, -3, 128});

  // An image on its side stays on its side.
  auto onItsSide = upright;
  onItsSide.u = {0, 0, 1};
  onItsSide.v = {-1, 0, 0};
  const auto turned = alignSourceOverlay(onItsSide, east);
  CHECK(vm::is_equal(turned.u, vm::vec3d{0, 0, 1}, 1e-6));
  CHECK(vm::is_equal(vm::cross(turned.u, turned.v), turned.normal, 1e-6));
}

TEST_CASE("coveredSourceOverlaySides")
{
  const auto left = cuboid(vm::bbox3d{{-256, 0, 0}, {0, 256, 16}});
  const auto right = cuboid(vm::bbox3d{{0, 0, 0}, {256, 256, 16}});
  const auto lower = cuboid(vm::bbox3d{{0, -256, 0}, {256, 0, 8}});
  const auto up = vm::vec3d{0, 0, 1};
  const auto surfaces = std::vector<SourceOverlaySurface>{
    {&right, &faceWithNormal(right, up), "10"},
    {&left, &faceWithNormal(left, up), "9"},
    {&lower, &faceWithNormal(lower, up), "8"},
    {&right, &faceWithNormal(right, {0, 0, -1}), "7"}};

  const auto overlay = makeSourceOverlay({0, 16, 17}, up, {64, 64});
  const auto* surface = findSourceOverlaySurface(overlay, surfaces);
  REQUIRE(surface);
  CHECK((surface->side == "9" || surface->side == "10"));
  // Not the lower brush, although the overlay reaches over it.
  CHECK(
    coveredSourceOverlaySides(overlay, *surface, surfaces)
    == std::vector<std::string>{"9", "10"});

  CHECK_FALSE(
    findSourceOverlaySurface(makeSourceOverlay({128, 128, 100}, up, {64, 64}), surfaces));
}
} // namespace tb::mdl

/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "fs/TestEnvironment.h"
#include "gl/Material.h"
#include "gl/MaterialCollection.h"
#include "gl/MaterialManager.h"
#include "gl/Texture.h"
#include "gl/TextureResource.h"
#include "mdl/Brush.h"
#include "mdl/BrushBuilder.h"
#include "mdl/BrushFace.h"
#include "mdl/BrushNode.h"
#include "mdl/CatchConfig.h"
#include "mdl/EditorContext.h"
#include "mdl/EntityDefinition.h"
#include "mdl/EntityNode.h"
#include "mdl/LayerNode.h"
#include "mdl/Map.h"
#include "mdl/MapFixture.h"
#include "mdl/MapFormat.h"
#include "mdl/Map_CopyPaste.h"
#include "mdl/Map_Entities.h"
#include "mdl/Map_Geometry.h"
#include "mdl/Map_Nodes.h"
#include "mdl/Map_Selection.h"
#include "mdl/Map_SourceOverlays.h"
#include "mdl/PasteType.h"
#include "mdl/PickResult.h"
#include "mdl/SourceOverlay.h"
#include "mdl/VmfScene.h"
#include "mdl/WorldNode.h"

#include "kd/result.h"

#include "vm/mat_ext.h"

#include <fmt/format.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

namespace tb::mdl
{
namespace
{
using Sides = std::vector<std::string>;

/**
 * A box with the solid ID id. Its sides are id + 1 (top), + 2 (bottom), + 3 (-X), + 4
 * (+X), + 5 (+Y) and + 6 (-Y). The top can go down towards +X.
 */
std::string box(
  const int id, const vm::vec3i& min, const vm::vec3i& max, const int drop = 0)
{
  const auto side = [&](const int offset, const std::string& plane) {
    const auto wall = offset > 2;
    const auto acrossY = offset == 3 || offset == 4;
    return fmt::format(
      R"(side {{ "id" "{}" "plane" "{}" "material" "wall" "uaxis" "[{} 0] 1" "vaxis" "[{} 0] 1" "rotation" "0" "lightmapscale" "16" }}
)",
      id + offset,
      plane,
      acrossY ? "0 1 0" : "1 0 0",
      wall ? "0 0 -1" : "0 -1 0");
  };
  const auto points = [](const vm::vec3i& a, const vm::vec3i& b, const vm::vec3i& c) {
    return fmt::format(
      "({} {} {}) ({} {} {}) ({} {} {})",
      a.x(),
      a.y(),
      a.z(),
      b.x(),
      b.y(),
      b.z(),
      c.x(),
      c.y(),
      c.z());
  };
  const auto [x0, y0, z0] = std::tuple{min.x(), min.y(), min.z()};
  const auto [x1, y1, z1] = std::tuple{max.x(), max.y(), max.z()};
  return fmt::format("solid {{ \"id\" \"{}\"\n", id)
         + side(1, points({x0, y1, z1}, {x1, y1, z1 - drop}, {x1, y0, z1 - drop}))
         + side(2, points({x0, y0, z0}, {x1, y0, z0}, {x1, y1, z0}))
         + side(3, points({x0, y1, z1}, {x0, y0, z1}, {x0, y0, z0}))
         + side(4, points({x1, y1, z0}, {x1, y0, z0}, {x1, y0, z1}))
         + side(5, points({x1, y1, z1}, {x0, y1, z1}, {x0, y1, z0}))
         + side(6, points({x1, y0, z0}, {x0, y0, z0}, {x0, y0, z1})) + "}\n";
}

// A floor in two halves that meet at X = 0, with a wall along its +Y edge.
std::string room(const int first = 10)
{
  return box(first, {-128, -128, -16}, {0, 128, 0})
         + box(first + 10, {0, -128, -16}, {128, 128, 0})
         + box(first + 20, {-128, 128, 0}, {128, 144, 128});
}

std::string overlayText(const std::string& sides, const std::string& basis = R"(
"StartU" "0" "EndU" "1" "StartV" "1" "EndV" "0" "BasisOrigin" "0 0 0"
"BasisU" "1 0 0" "BasisV" "0 1 0" "BasisNormal" "0 0 1"
"uv0" "-32 -32 0" "uv1" "-32 32 0" "uv2" "32 32 0" "uv3" "32 -32 0")")
{
  return R"(entity { "id" "90" "classname" "info_overlay" "material" "overlays/old" )"
         + basis + " \"sides\" \"" + sides + "\" \"origin\" \"0 0 0\" }\n";
}

struct OverlayFixture
{
  fs::TestEnvironment env;
  MapFixture fixture;
  Map& map;
  EntityDefinition definition{"info_overlay", {}, {}, {}};

  explicit OverlayFixture(
    const std::string& entities = "", const std::string& solids = room())
    : map{load(entities, solids)}
  {
    definition.pointEntityDefinition = PointEntityDefinition{vm::bbox3d{8.0}, {}, {}};
  }

  Map& load(const std::string& entities, const std::string& solids)
  {
    env.createFile(
      "map.vmf",
      "world { \"id\" \"1\" \"classname\" \"worldspawn\"\n" + solids + "}\n" + entities);
    return fixture.load(env.dir() / "map.vmf", {.mapFormat = MapFormat::SourceVMF});
  }

  const std::vector<Node*>& nodes() { return map.worldNode().defaultLayer()->children(); }

  EntityNode* overlayNode()
  {
    auto* node = dynamic_cast<EntityNode*>(nodes().back());
    REQUIRE(node);
    return node;
  }

  SourceOverlay overlay()
  {
    const auto* overlay = overlayNode()->sourceOverlay();
    REQUIRE(overlay);
    return *overlay;
  }

  void select(const std::vector<Node*>& selected)
  {
    deselectAll(map);
    selectNodes(map, selected);
  }

  std::string saved()
  {
    REQUIRE(map.save());
    return env.loadFile("map.vmf");
  }

  void addMaterials()
  {
    auto materials = std::vector<gl::Material>{};
    materials.emplace_back(
      "overlays/wide", gl::createTextureResource(gl::Texture{256, 128}));
    materials.emplace_back(
      "overlays/tall", gl::createTextureResource(gl::Texture{64, 256}));
    auto collections = std::vector<gl::MaterialCollection>{};
    collections.emplace_back(std::move(materials));
    map.materialManager().setMaterialCollections(std::move(collections));
  }
};
} // namespace

TEST_CASE("A new info_overlay lies on the surface where it is placed")
{
  auto fixture = OverlayFixture{};
  auto& map = fixture.map;

  SECTION("on every brush of a floor that it covers")
  {
    REQUIRE(createPointEntity(map, fixture.definition, {0, 16, 0}));
    const auto overlay = fixture.overlay();
    CHECK(overlay.origin == vm::vec3d{0, 16, 0});
    CHECK(overlay.normal == vm::vec3d{0, 0, 1});
    CHECK(overlay.size() == vm::vec2d{64, 64});
    CHECK(overlay.sides == Sides{"11", "21"});
    CHECK(
      fixture.overlayNode()->logicalBounds() == vm::bbox3d{{-32, -16, 0}, {32, 48, 4}});
  }

  SECTION("upright on a wall")
  {
    REQUIRE(createPointEntity(map, fixture.definition, {0, 128, 64}));
    const auto overlay = fixture.overlay();
    CHECK(overlay.sides == Sides{"36"});
    CHECK(vm::is_equal(overlay.normal, vm::vec3d{0, -1, 0}, 1e-6));
    CHECK(vm::is_equal(overlay.u, vm::vec3d{1, 0, 0}, 1e-6));
    CHECK(vm::is_equal(overlay.v, vm::vec3d{0, 0, 1}, 1e-6));
  }

  SECTION("and survives saving and loading")
  {
    REQUIRE(createPointEntity(map, fixture.definition, {0, 128, 64}));
    const auto before = fixture.overlay();
    const auto text = fixture.saved();
    CHECK(text.find("\"sides\" \"36\"") != std::string::npos);
    CHECK(text.find("\"BasisOrigin\" \"0 128 64\"") != std::string::npos);

    auto reloaded = MapFixture{};
    auto& map2 =
      reloaded.load(fixture.env.dir() / "map.vmf", {.mapFormat = MapFormat::SourceVMF});
    const auto* overlayNode =
      dynamic_cast<const EntityNode*>(map2.worldNode().defaultLayer()->children().back());
    REQUIRE(overlayNode);
    REQUIRE(overlayNode->sourceOverlay());
    CHECK(*overlayNode->sourceOverlay() == before);
  }

  SECTION("or nowhere, where it can still be seen and saved")
  {
    REQUIRE(createPointEntity(map, fixture.definition, {0, 0, 1000}));
    CHECK(fixture.overlay().sides.empty());
    CHECK(fixture.overlay().origin == vm::vec3d{0, 0, 1000});
    CHECK(fixture.saved().find("info_overlay") != std::string::npos);
  }
}

TEST_CASE(
  "A new info_overlay takes its image from the current material or the last overlay")
{
  auto fixture = OverlayFixture{overlayText("11")};
  auto& map = fixture.map;
  fixture.addMaterials();

  SECTION("last overlay")
  {
    map.setCurrentMaterialName("wall");
    const auto* entityNode = createPointEntity(map, fixture.definition, {64, 0, 0});
    REQUIRE(entityNode);
    CHECK(*entityNode->entity().property("material") == "overlays/old");
    CHECK(fixture.overlay().size() == vm::vec2d{64, 64});
  }

  SECTION("current material")
  {
    map.setCurrentMaterialName("overlays/wide");
    const auto* entityNode = createPointEntity(map, fixture.definition, {64, 0, 0});
    REQUIRE(entityNode);
    CHECK(*entityNode->entity().property("material") == "overlays/wide");
    CHECK(fixture.overlay().size() == vm::vec2d{64, 32});
  }

  SECTION("another image brings its own size unless the user has set one")
  {
    fixture.select({fixture.overlayNode()});
    REQUIRE(setSourceOverlayMaterial(map, "material", "overlays/wide"));
    CHECK(fixture.overlay().size() == vm::vec2d{64, 32});
    REQUIRE(setSourceOverlayMaterial(map, "material", "overlays/tall"));
    CHECK(fixture.overlay().size() == vm::vec2d{16, 64});

    REQUIRE(scaleSelection(map, vm::vec3d{0, 0, 0}, vm::vec3d{2, 2, 1}));
    CHECK(fixture.overlay().size() == vm::vec2d{32, 128});
    REQUIRE(setSourceOverlayMaterial(map, "material", "overlays/wide"));
    CHECK(fixture.overlay().size() == vm::vec2d{32, 128});
    REQUIRE(resetSelectedSourceOverlaySizes(map));
    CHECK(fixture.overlay().size() == vm::vec2d{64, 32});
    CHECK(*fixture.overlayNode()->entity().property("material") == "overlays/wide");
  }
}

TEST_CASE("Moving an info_overlay keeps it on a surface")
{
  auto fixture = OverlayFixture{overlayText("11 21")};
  auto& map = fixture.map;
  fixture.select({fixture.overlayNode()});

  SECTION("follows the brushes of the surface")
  {
    REQUIRE(translateSelection(map, {-64, 0, 0}));
    CHECK(fixture.overlay().origin == vm::vec3d{-64, 0, 0});
    CHECK(fixture.overlay().sides == Sides{"11"});
    REQUIRE(translateSelection(map, {128, 0, 0}));
    CHECK(fixture.overlay().sides == Sides{"21"});
    map.undoCommand();
    map.undoCommand();
    CHECK(fixture.overlay().sides == Sides{"11", "21"});
  }

  SECTION("leaves the surface and finds another")
  {
    REQUIRE(translateSelection(map, {0, 0, 500}));
    CHECK(fixture.overlay().sides.empty());
    REQUIRE(translateSelection(map, {0, 120, -436}));
    CHECK(fixture.overlay().sides == Sides{"36"});
    CHECK(fixture.overlay().origin == vm::vec3d{0, 128, 64});
  }

  SECTION("turns on the surface")
  {
    REQUIRE(
      rotateSelection(map, vm::vec3d{0, 0, 0}, vm::vec3d{0, 0, 1}, vm::to_radians(90.0)));
    CHECK(vm::is_equal(fixture.overlay().u, vm::vec3d{0, 1, 0}, 1e-6));
    CHECK(fixture.overlay().sides == Sides{"11", "21"});
    CHECK(*fixture.overlayNode()->entity().property("BasisU") == "0 1 0");
    CHECK(*fixture.overlayNode()->entity().property("uv0") == "-32 -32 0");
  }

  SECTION("stays visible when it is mirrored through its surface")
  {
    REQUIRE(transformSelection(map, "Flip", vm::mirror_matrix<double>(vm::axis::z)));
    CHECK(fixture.overlay().normal == vm::vec3d{0, 0, 1});
    CHECK(fixture.overlay().sides == Sides{"11", "21"});
    CHECK(fixture.overlay().start == vm::vec2d{0, 1});
  }
}

TEST_CASE("Moving an info_overlay leaves sides that the user picked alone")
{
  auto fixture = OverlayFixture{overlayText("11")};
  fixture.select({fixture.overlayNode()});
  REQUIRE(translateSelection(fixture.map, {0, 16, 0}));
  CHECK(fixture.overlay().sides == Sides{"11"});
  REQUIRE(coverSurfaceWithSelectedSourceOverlays(fixture.map));
  CHECK(fixture.overlay().sides == Sides{"11", "21"});
}

TEST_CASE("An info_overlay slides along a slope")
{
  auto fixture = OverlayFixture{"", box(10, {0, -128, 0}, {256, 128, 256}, 128)};
  auto& map = fixture.map;
  REQUIRE(createPointEntity(map, fixture.definition, {64, 0, 224}));
  CHECK(fixture.overlay().sides == Sides{"11"});

  REQUIRE(translateSelection(map, {32, 0, 0}));
  CHECK(vm::is_equal(fixture.overlay().origin, vm::vec3d{96, 0, 208}, 1e-3));
  REQUIRE(translateSelection(map, {0, 0, 16}));
  CHECK(vm::is_equal(fixture.overlay().origin, vm::vec3d{64, 0, 224}, 1e-3));
}

TEST_CASE("An info_overlay follows the shape of a displacement")
{
  // The first floor half becomes a displacement that is 8 units higher than its brush.
  auto normals = std::string{"normals { "};
  auto distances = std::string{"distances { "};
  for (int row = 0; row < 5; ++row)
  {
    normals += fmt::format("\"row{}\" \"0 0 1 0 0 1 0 0 1 0 0 1 0 0 1\" ", row);
    distances += fmt::format("\"row{}\" \"8 8 8 8 8\" ", row);
  }
  auto solids = room();
  solids.insert(
    solids.find('}'),
    R"(dispinfo { "power" "2" "startposition" "[-128 -128 0]" "elevation" "0" "subdiv" "0" )"
      + normals + "} " + distances + "} } ");

  auto fixture = OverlayFixture{"", solids};
  const auto* brushNode = dynamic_cast<const BrushNode*>(fixture.nodes().front());
  REQUIRE(brushNode);
  const auto top = brushNode->brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(top);
  const auto& face = brushNode->brush().face(*top);
  REQUIRE(face.sourceDisplacement());

  REQUIRE(createPointEntity(fixture.map, fixture.definition, {-64, 0, 0}));
  const auto overlay = fixture.overlay();
  CHECK(overlay.sides == Sides{"11"});

  auto area = 0.0;
  for (const auto& polygon : sourceOverlayPolygons(overlay, brushNode->brush(), face))
  {
    for (size_t i = 0; i < polygon.size(); ++i)
    {
      CHECK(std::abs(polygon[i].position.z() - 8.0) < 1e-3);
      if (i > 1)
      {
        // Clockwise seen from above.
        const auto twice = vm::cross(
          polygon[i].position - polygon[0].position,
          polygon[i - 1].position - polygon[0].position);
        CHECK(twice.z() > -1e-6);
        area += twice.z() / 2.0;
      }
    }
  }
  CHECK(std::abs(area - 64.0 * 64.0) < 0.1);

  // Compilers drop the other sides of that brush.
  for (const auto& other : brushNode->brush().faces())
  {
    if (&other != &face)
    {
      const auto onOther =
        makeSourceOverlay(other.boundsCenter(), other.boundary().normal, {8, 8});
      CHECK(sourceOverlayPolygons(onOther, brushNode->brush(), other).empty());
    }
  }
}

TEST_CASE("An info_overlay moves together with its brushes")
{
  auto fixture = OverlayFixture{overlayText("11 21")};
  auto& map = fixture.map;
  auto* overlayNode = fixture.overlayNode();
  const auto floor = std::vector<Node*>{fixture.nodes()[0], fixture.nodes()[1]};

  SECTION("selected together")
  {
    fixture.select({floor[0], floor[1], overlayNode});
    REQUIRE(translateSelection(map, {0, 0, 512}));
    CHECK(fixture.overlay().origin == vm::vec3d{0, 0, 512});
    CHECK(fixture.overlay().sides == Sides{"11", "21"});
  }

  SECTION("duplicated together")
  {
    fixture.select({floor[0], floor[1], overlayNode});
    duplicateSelectedNodes(map);
    REQUIRE(translateSelection(map, {0, 0, 512}));
    REQUIRE(map.selection().entities.size() == 1);
    const auto* copy = map.selection().entities.front();
    REQUIRE(copy != overlayNode);
    REQUIRE(copy->sourceOverlay());
    CHECK(copy->sourceOverlay()->origin == vm::vec3d{0, 0, 512});

    auto expected = Sides{};
    for (const auto* brushNode : map.selection().brushes)
    {
      const auto& faces = brushNode->brush().faces();
      const auto top = std::ranges::find_if(
        faces, [](const auto& face) { return face.boundary().normal.z() > 0.9; });
      expected.push_back(map.vmfScene()->nativeSideId(*top));
    }
    auto sides = copy->sourceOverlay()->sides;
    std::ranges::sort(sides);
    std::ranges::sort(expected);
    CHECK(sides == expected);
    CHECK(sides != Sides{"11", "21"});
    CHECK(overlayNode->sourceOverlay()->sides == Sides{"11", "21"});
  }
}

TEST_CASE("An infodecal becomes an info_overlay with the same image")
{
  auto fixture = OverlayFixture{
    R"(entity { "id" "90" "classname" "infodecal" "texture" "overlays/wide" "origin" "0 126 64" })"};
  fixture.addMaterials();
  fixture.select({fixture.overlayNode()});
  REQUIRE(setEntityProperty(fixture.map, "classname", "info_overlay"));
  const auto overlay = fixture.overlay();
  CHECK(overlay.sides == Sides{"36"});
  CHECK(overlay.origin == vm::vec3d{0, 128, 64});
  CHECK(overlay.size() == vm::vec2d{64, 32});
  const auto& entity = fixture.overlayNode()->entity();
  CHECK(*entity.property("material") == "overlays/wide");
  CHECK_FALSE(entity.hasProperty("texture"));
  CHECK(fixture.saved().find("\"classname\" \"info_overlay\"") != std::string::npos);
  fixture.map.undoCommand();
  CHECK_FALSE(fixture.overlayNode()->sourceOverlay());
}

TEST_CASE("Pasting an info_overlay finds the sides of the other map")
{
  auto source = OverlayFixture{overlayText("61 71"), room(60)};

  SECTION("alone")
  {
    source.select({source.overlayNode()});
    const auto text = copySelectedNodes(source.map);
    auto target = OverlayFixture{};
    REQUIRE(paste(target.map, text) == PasteType::Node);
    CHECK(target.overlay().sides == Sides{"11", "21"});
    target.map.undoCommand();
    CHECK(target.nodes().size() == 3);
  }

  SECTION("with its brushes")
  {
    selectAllNodes(source.map);
    const auto text = copySelectedNodes(source.map);
    auto target = OverlayFixture{"", box(10, {1024, 0, 0}, {1088, 64, 64})};
    REQUIRE(paste(target.map, text) == PasteType::Node);
    REQUIRE(target.nodes().size() == 5);
    const auto* overlay = target.map.selection().entities.front()->sourceOverlay();
    REQUIRE(overlay);
    CHECK(overlay->sides.size() == 2);
    CHECK(overlay->sides != Sides{"61", "71"});
    CHECK(target.saved().find("info_overlay") != std::string::npos);
  }
}

TEST_CASE("Brushes can change in a map with an info_overlay")
{
  SECTION("if the overlay is complete")
  {
    auto fixture = OverlayFixture{overlayText("11 21 4000")};
    auto& map = fixture.map;
    fixture.select({fixture.nodes()[0]});
    CHECK(translateSelection(map, {0, 0, -16}));
    fixture.select({fixture.nodes()[2]});
    CHECK(removeSelectedNodes(map));

    // A new side must not get an ID that the overlay already lists.
    auto* added = new BrushNode{
      BrushBuilder{MapFormat::SourceVMF, map.worldBounds()}.createCube(64.0, "wall")
      | kdl::value()};
    REQUIRE(!addNodes(map, {{map.worldNode().defaultLayer(), {added}}}).empty());
    for (const auto& face : added->brush().faces())
    {
      CHECK(std::stoi(map.vmfScene()->nativeSideId(face)) > 4000);
    }
    // The overlay itself is still what it was.
    CHECK(fixture.saved().find("\"sides\" \"11 21 4000\"") != std::string::npos);
  }

  SECTION("but not if it cannot be read")
  {
    auto fixture = OverlayFixture{overlayText("11 21", R"("BasisOrigin" "0 0 0")")};
    fixture.select({fixture.nodes()[0]});
    CHECK_FALSE(translateSelection(fixture.map, {0, 0, -16}));
  }

  SECTION("and the overlay cannot lose what it needs")
  {
    auto fixture = OverlayFixture{overlayText("11 21")};
    fixture.select({fixture.overlayNode()});
    CHECK_FALSE(setEntityProperty(fixture.map, "BasisU", "sideways"));
    CHECK(fixture.overlayNode()->sourceOverlay());
    CHECK(setEntityProperty(fixture.map, "BasisU", "0 1 0"));
  }
}

TEST_CASE("An info_overlay is picked by its image")
{
  auto fixture = OverlayFixture{overlayText("11 21")};
  auto* overlayNode = fixture.overlayNode();
  fixture.select({overlayNode});
  REQUIRE(rotateSelection(
    fixture.map, vm::vec3d{0, 0, 0}, vm::vec3d{0, 0, 1}, vm::to_radians(45.0)));

  const auto picks = [&](const vm::ray3d& ray) {
    auto result = PickResult{};
    static_cast<Node*>(overlayNode)->pick(fixture.map.editorContext(), ray, result);
    return !result.empty();
  };
  CHECK(picks({{0, 0, 100}, {0, 0, -1}}));
  CHECK(picks({{44, 0, 100}, {0, 0, -1}}));
  // Inside of the box around it, but not on the image.
  CHECK_FALSE(picks({{40, 40, 100}, {0, 0, -1}}));
  CHECK(picks({{0, -100, 1}, {0, 1, 0}}));
}
} // namespace tb::mdl

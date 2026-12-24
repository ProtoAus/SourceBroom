/*
 Copyright (C) 2026 ProtoAus
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "TestPreferenceStore.h"
#include "base/Logger.h"
#include "base/PreferenceManager.h"
#include "gl/ResourceManager.h"
#include "gl/Vertex.h"
#include "mdl/BrushBuilder.h"
#include "mdl/BrushNode.h"
#include "mdl/EditorContext.h"
#include "mdl/EntityNode.h"
#include "mdl/GroupNode.h"
#include "mdl/LayerNode.h"
#include "mdl/Map.h"
#include "mdl/MapFixture.h"
#include "mdl/MapFormat.h"
#include "mdl/Map_Nodes.h"
#include "mdl/Map_Selection.h"
#include "mdl/TestUtils.h"
#include "mdl/WorldNode.h"
#include "prefs/Preferences.h"
#include "render/EntityLinkRenderer.h"
#include "render/EntityModelRenderer.h"
#include "render/EntityRenderer.h"
#include "render/MapRenderer.h"

#include "kd/result.h"

#include <algorithm>

#include <catch2/catch_test_macros.hpp>

namespace tb::render
{
struct NativeVisibilityRendererTest
{
  static auto brushBounds(const EntityRenderer& renderer, const mdl::EntityNode& node)
  {
    auto vertices = std::vector<gl::VertexTypes::P3C4::Vertex>{};
    renderer.appendBrushEntityBounds(node, vertices);
    return vertices;
  }
  static int desired(mdl::Node& node)
  {
    return MapRenderer::determineDesiredRenderers(node);
  }
  static int tracked(MapRenderer& renderer, mdl::Node& node)
  {
    return renderer.m_trackedNodes.at(&node);
  }
  static void changed(MapRenderer& renderer, const std::vector<mdl::Node*>& nodes)
  {
    renderer.nodeVisibilityDidChange(nodes);
  }
  static bool visible(const EntityRenderer& renderer, const mdl::EntityNode& node)
  {
    return renderer.visible(node);
  }
  static bool visible(const EntityModelRenderer& renderer, const mdl::EntityNode& node)
  {
    return renderer.visible(node);
  }
};
TEST_CASE("MapRenderer native visibility selected showHidden and closure", "[visgroups]")
{
  PreferenceManager::createInstance(std::make_unique<TestPreferenceStore>(), true);
  struct Cleanup
  {
    ~Cleanup() { PreferenceManager::destroyInstance(); }
  } cleanup;
  auto fixture = mdl::MapFixture{};
  auto& map = fixture.create();
  auto* owner = new mdl::EntityNode{mdl::Entity{{{"classname", "func_detail"}}}};
  auto builder = mdl::BrushBuilder{map.worldNode().mapFormat(), map.worldBounds()};
  auto* brush =
    new mdl::BrushNode{builder.createCube(32, "synthetic/grid") | kdl::value()};
  owner->addChild(brush);
  auto* control = new mdl::EntityNode{mdl::Entity{{{"classname", "info_target"}}}};
  mdl::addNodes(map, {{map.worldNode().defaultLayer(), {owner, control}}});
  brush->select();
  control->select();
  auto renderer = MapRenderer{map};
  auto entities =
    EntityRenderer{map.logger(), map.entityModelManager(), map.editorContext()};
  auto models =
    EntityModelRenderer{map.logger(), map.entityModelManager(), map.editorContext()};
  entities.setShowHiddenEntities(true);
  models.setShowHiddenEntities(true);
  CHECK(NativeVisibilityRendererTest::desired(*brush) != 0);
  CHECK(NativeVisibilityRendererTest::visible(entities, *control));
  CHECK(NativeVisibilityRendererTest::visible(models, *control));
  owner->setNativeVisibility({false, true, false});
  NativeVisibilityRendererTest::changed(renderer, {owner});
  CHECK(NativeVisibilityRendererTest::desired(*brush) == 0);
  CHECK(NativeVisibilityRendererTest::tracked(renderer, *brush) == 0);
  CHECK(NativeVisibilityRendererTest::tracked(renderer, *control) != 0);
  CHECK_FALSE(NativeVisibilityRendererTest::visible(entities, *owner));
  CHECK_FALSE(NativeVisibilityRendererTest::visible(models, *owner));
  owner->setNativeVisibility({});
  brush->setNativeVisibility({false, false, true});
  NativeVisibilityRendererTest::changed(renderer, {brush});
  CHECK(NativeVisibilityRendererTest::tracked(renderer, *brush) == 0);
  CHECK(NativeVisibilityRendererTest::tracked(renderer, *owner) != 0);
  brush->setNativeVisibility({});
  NativeVisibilityRendererTest::changed(renderer, {brush});
  CHECK(NativeVisibilityRendererTest::tracked(renderer, *brush) != 0);
  control->setVisibilityState(mdl::VisibilityState::Hidden);
  CHECK(NativeVisibilityRendererTest::visible(entities, *control));
  CHECK(NativeVisibilityRendererTest::visible(models, *control));
  control->setNativeVisibility({true, false, false});
  CHECK_FALSE(NativeVisibilityRendererTest::visible(entities, *control));
  CHECK_FALSE(NativeVisibilityRendererTest::visible(models, *control));
}

TEST_CASE("MapRenderer Source trigger volumes and destination links", "[vmf]")
{
  PreferenceManager::createInstance(std::make_unique<TestPreferenceStore>(), true);
  struct Cleanup
  {
    ~Cleanup() { PreferenceManager::destroyInstance(); }
  } cleanup;
  auto tasks = createTestTaskManager();
  auto resources = gl::ResourceManager{};
  auto logger = NullLogger{};
  auto world = std::make_unique<mdl::WorldNode>(
    mdl::EntityPropertyConfig{}, mdl::Entity{}, mdl::MapFormat::SourceVMF);
  auto* trigger = new mdl::EntityNode{
    mdl::Entity{{{"classname", "trigger_teleport"}, {"target", "landing"}}}};
  auto* destination = new mdl::EntityNode{mdl::Entity{
    {{"classname", "info_teleport_destination"},
     {"targetname", "landing"},
     {"origin", "256 0 0"}}}};
  const auto bounds = vm::bbox3d{8192.0};
  const auto builder = mdl::BrushBuilder{world->mapFormat(), bounds};
  const auto points =
    std::vector<vm::vec3d>{{0, 0, 0}, {64, 0, 0}, {0, 64, 0}, {0, 0, 64}};
  auto* tetrahedron =
    new mdl::BrushNode{builder.createBrush(points, "synthetic/trigger") | kdl::value()};
  auto* cube =
    new mdl::BrushNode{builder.createCube(32, "synthetic/trigger") | kdl::value()};
  trigger->addChild(tetrahedron);
  trigger->addChild(cube);
  world->defaultLayer()->addChild(trigger);
  world->defaultLayer()->addChild(destination);
  const auto config = mdl::MapFixtureConfig{};
  auto map = mdl::Map{
    config.environmentConfig,
    config.gameInfo,
    config.gameInfo.gamePathPreference.defaultValue,
    std::move(world),
    bounds,
    *tasks,
    resources,
    logger};

  SECTION("Outlines follow individual visible solids rather than the entity box")
  {
    auto renderer =
      EntityRenderer{map.logger(), map.entityModelManager(), map.editorContext()};
    const auto outline = [&] {
      return NativeVisibilityRendererTest::brushBounds(renderer, *trigger);
    };
    CHECK(outline().size() == 2 * (6 + 12));
    cube->setNativeVisibility({false, true, false});
    const auto vertices = outline();
    REQUIRE(vertices.size() == 2 * 6);
    for (const auto& vertex : vertices)
    {
      const auto position = vm::vec3d{gl::getVertexComponent<0>(vertex)};
      CHECK(std::ranges::any_of(points, [&](const auto& point) {
        return vm::is_equal(position, point, 0.0001);
      }));
    }

    auto colors = std::vector<vm::vec4f>{gl::getVertexComponent<1>(vertices.front())};
    for (const auto* name :
         {"trigger_hurt",
          "trigger_push",
          "trigger_once",
          "trigger_multiple",
          "trigger_custom"})
    {
      CAPTURE(name);
      trigger->setEntity(mdl::Entity{{{"classname", name}}});
      const auto edges = outline();
      REQUIRE(edges.size() == vertices.size());
      const auto color = gl::getVertexComponent<1>(edges.front());
      CHECK(std::ranges::find(colors, color) == colors.end());
      colors.push_back(color);
    }
    auto quake = mdl::WorldNode{{}, {}, mdl::MapFormat::Standard};
    auto* other = new mdl::EntityNode{mdl::Entity{{{"classname", "trigger_teleport"}}}};
    other->addChild(new mdl::BrushNode{tetrahedron->brush()});
    quake.defaultLayer()->addChild(other);
    CHECK(NativeVisibilityRendererTest::brushBounds(renderer, *other).size() == 2 * 12);
    map.editorContext().setShowBrushes(false);
    CHECK(outline().empty());
  }

  SECTION("Destination arrows need no FGD and obey link mode, selection and visibility")
  {
    auto renderer = EntityLinkRenderer{map};
    const auto selectionColor = RgbaF{0.25f, 0.75f, 1.0f, 1.0f};
    renderer.setSelectedColor(selectionColor);
    setPref(Preferences::EntityLinkMode, std::string{Preferences::EntityLinkModeAll});
    const auto links = renderer.getLinks();
    REQUIRE(links.size() == 2);
    CHECK(
      gl::getVertexComponent<0>(links[0])
      == vm::vec3f{trigger->logicalBounds().center()});
    CHECK(gl::getVertexComponent<0>(links[1]) == vm::vec3f{256, 0, 0});
    for (const auto* mode :
         {Preferences::EntityLinkModeDirect, Preferences::EntityLinkModeTransitive})
    {
      setPref(Preferences::EntityLinkMode, std::string{mode});
      CHECK(renderer.getLinks().empty());
      mdl::selectNodes(map, {tetrahedron, cube});
      const auto selected = renderer.getLinks();
      REQUIRE(selected.size() == 2);
      CHECK(gl::getVertexComponent<1>(selected.front()) == selectionColor.toVec());
      destination->setNativeVisibility({true, false, false});
      CHECK(renderer.getLinks().empty());
      destination->setNativeVisibility({});
      trigger->setNativeVisibility({false, true, false});
      CHECK(renderer.getLinks().empty());
      trigger->setNativeVisibility({});
      mdl::deselectAll(map);
    }
    mdl::selectNodes(map, {destination});
    CHECK(renderer.getLinks().size() == 2);
    setPref(Preferences::EntityLinkMode, std::string{Preferences::EntityLinkModeNone});
    CHECK(renderer.getLinks().empty());

    destination->setEntity(
      mdl::Entity{
        {{"classname", "info_teleport_destination"},
         {"targetname", "landing"},
         {"origin", "24 24 24"}}});
    REQUIRE(
      vm::vec3f{destination->linkTargetAnchor()}
      == vm::vec3f{trigger->linkSourceAnchor()});
    setPref(Preferences::EntityLinkMode, std::string{Preferences::EntityLinkModeAll});
    CHECK(renderer.getLinks().empty());
  }
}
} // namespace tb::render

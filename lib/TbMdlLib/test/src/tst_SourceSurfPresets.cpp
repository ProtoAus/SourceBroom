/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "fs/TestEnvironment.h"
#include "mdl/BrushFace.h"
#include "mdl/BrushNode.h"
#include "mdl/CommandProcessor.h"
#include "mdl/EntityNode.h"
#include "mdl/LayerNode.h"
#include "mdl/Map.h"
#include "mdl/MapFixture.h"
#include "mdl/Map_Brushes.h"
#include "mdl/Map_Selection.h"
#include "mdl/SourceDisplacementFixture.h"
#include "mdl/SourceSurfPresets.h"
#include "mdl/Transaction.h"
#include "mdl/VmfScene.h"

#include <limits>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

namespace tb::mdl
{
TEST_CASE("SourceSurfPresets native creation and history", "[vmf]")
{
  using Preset = SourceSurfPreset;
  auto env = fs::TestEnvironment{};
  const auto marker = std::string{
    "entity { id 9 classname info_target targetname other targetname SURF_EXIT_1 "
    "origin \"0 0 8.00\" connections { OnUser1 \"surf_exit_2,Enable,,0,-1\" } }\n"};
  const auto original = test::displacementCreationFixture() + marker;
  env.createFile("surf.vmf", original);
  auto fixture = MapFixture{};
  auto& map = fixture.load(env.dir() / "surf.vmf", {.mapFormat = MapFormat::SourceVMF});
  auto* layer = map.worldNode().defaultLayer();
  auto* brush = dynamic_cast<BrushNode*>(layer->children().front());
  REQUIRE(brush);
  selectNodes(map, {brush});
  const auto bytes = [&] { return map.vmfScene()->serialize(map.worldNode()); };
  auto before = original;
  auto brushId = std::string{"2"};

  SECTION("a pair converts the existing solid and selects its new exit")
  {
    const auto result = createSourceSurfPreset(map);
    REQUIRE(result.is_success());
    CHECK(result.value() == "surf_exit_3");
    REQUIRE(map.selection().entities.size() == 1);
    const auto& exit = map.selection().entities.front()->entity();
    CHECK(exit.classname() == "info_teleport_destination");
    CHECK(exit.hasProperty("targetname", result.value()));
    CHECK(exit.origin() == vm::vec3d{192, 32, 80});
    const auto& trigger = dynamic_cast<EntityNode&>(*brush->parent()).entity();
    CHECK(trigger.classname() == "trigger_teleport");
    CHECK(trigger.hasProperty("target", result.value()));
    CHECK(bytes().find("[1 0 0 +0.00] 1.00") != std::string::npos);
  }

  SECTION("a checkpoint is only a named point; fall reset reuses it")
  {
    const auto checkpoint = createSourceSurfPreset(map, {.preset = Preset::Checkpoint});
    REQUIRE(checkpoint.is_success());
    CHECK(checkpoint.value() == "surf_checkpoint_1");
    CHECK(brush->parent() == layer);
    CHECK(layer->childCount() == 3);
    before = bytes();
    deselectAll(map);
    selectNodes(map, {brush});
    REQUIRE(createSourceSurfPreset(
              map, {.preset = Preset::FallReset, .destination = "SURF_CHECKPOINT_1"})
              .is_success());
    CHECK(layer->childCount() == 3);
    CHECK(
      dynamic_cast<EntityNode&>(*brush->parent())
        .entity()
        .hasProperty("target", checkpoint.value()));
  }

  SECTION("a freshly drawn brush can become a stage teleport without reopening")
  {
    REQUIRE(createBrush(
      map,
      {{128, 0, 0},
       {192, 0, 0},
       {128, 64, 0},
       {192, 64, 0},
       {128, 0, 64},
       {192, 0, 64},
       {128, 64, 64},
       {192, 64, 64}}));
    REQUIRE(map.selection().brushes.size() == 1);
    CHECK(brush->parent() == layer);
    brush = map.selection().brushes.front();
    brushId = map.vmfScene()->nativeId(*brush);
    before = bytes();
    REQUIRE(createSourceSurfPreset(map, {.preset = Preset::StageTeleport}).is_success());
    CHECK(
      dynamic_cast<EntityNode&>(*brush->parent())
        .entity()
        .hasProperty("target", "surf_stage_1"));
  }

  SECTION("player booster writes Source angles and speed")
  {
    REQUIRE(createSourceSurfPreset(
              map, {.preset = Preset::Booster, .pushAngles = {-15, 90, 0}, .speed = 875})
              .is_success());
    const auto& trigger = dynamic_cast<EntityNode&>(*brush->parent()).entity();
    CHECK(trigger.classname() == "trigger_push");
    CHECK(trigger.hasProperty("pushdir", "-15 90 0"));
    CHECK(trigger.hasProperty("speed", "875"));
    CHECK_FALSE(createSourceSurfPreset(map).is_success());
  }

  CHECK(map.vmfScene()->nativeId(*brush) == brushId);
  CHECK(
    dynamic_cast<EntityNode&>(*brush->parent()).entity().hasProperty("spawnflags", "1"));
  for (const auto& face : brush->brush().faces())
    CHECK(face.materialName() == "tools/toolstrigger");
  const auto created = bytes();
  CHECK(created.find(marker) != std::string::npos);
  auto reopened = VmfScene::read(created, map.worldBounds());
  CHECK(reopened.serialize(reopened.world()) == created);
  REQUIRE(map.canUndoCommand());
  map.undoCommand();
  CHECK(bytes() == before);
  CHECK(brush->parent() == layer);
  REQUIRE(map.selection().brushes.size() == 1);
  CHECK(map.selection().brushes.front() == brush);
  REQUIRE(map.canRedoCommand());
  map.redoCommand();
  CHECK(bytes() == created);
}

TEST_CASE(
  "SourceSurfPresets refuses unsafe edits and rolls back native additions", "[vmf]")
{
  using Preset = SourceSurfPreset;
  auto env = fs::TestEnvironment{};
  const auto kind = GENERATE(
    std::string{"plain"},
    std::string{"opaque"},
    std::string{"displaced"},
    std::string{"preview"});
  CAPTURE(kind);
  auto original = kind == "displaced" ? test::displacementBrushFixture()
                                      : test::displacementCreationFixture();
  if (kind == "opaque")
    original.insert(original.find("solid {") + 7, "foreign { key value } ");
  original +=
    "entity { id 9 classname info_teleport_destination targetname a origin \"8 8 8\" }\n"
    "entity { id 10 classname info_target targetname A }\n";
  env.createFile("refuse.vmf", original);
  auto fixture = MapFixture{};
  auto& map = fixture.load(
    env.dir() / "refuse.vmf",
    {.mapFormat = MapFormat::SourceVMF, .readOnlyVmfPreview = kind == "preview"});
  REQUIRE_FALSE(createSourceSurfPreset(map).is_success());
  auto* layer = map.worldNode().defaultLayer();
  auto* brush = dynamic_cast<BrushNode*>(layer->children().front());
  REQUIRE(brush);
  selectNodes(map, {brush});
  const auto history = map.undoCommandName();
  if (kind == "plain")
  {
    CHECK_FALSE(createSourceSurfPreset(map, {.destination = "a"}).is_success());
    CHECK_FALSE(createSourceSurfPreset(map, {.destination = "bad*"}).is_success());
    CHECK_FALSE(
      createSourceSurfPreset(map, {.preset = Preset::FallReset, .destination = "a"})
        .is_success());
    CHECK_FALSE(
      createSourceSurfPreset(map, {.preset = Preset::FallReset, .destination = "missing"})
        .is_success());
    CHECK_FALSE(createSourceSurfPreset(map, {.exitPosition = vm::vec3d{999999, 0, 0}})
                  .is_success());
    CHECK_FALSE(
      createSourceSurfPreset(
        map, {.exitPosition = vm::vec3d{0, std::numeric_limits<double>::quiet_NaN(), 0}})
        .is_success());
    CHECK_FALSE(
      createSourceSurfPreset(map, {.preset = Preset::Booster, .speed = 0}).is_success());
    auto foreign = Transaction{map, "Unrelated edit"};
    CHECK_FALSE(createSourceSurfPreset(map).is_success());
    CHECK(map.commandProcessor().transactionDepth() == 1);
    foreign.cancel();
  }
  else
  {
    auto additions = size_t{0};
    auto connection = map.nodesWereAddedNotifier.connect(
      [&](const auto& nodes) { additions += nodes.size(); });
    CHECK_FALSE(createSourceSurfPreset(map).is_success());
    if (kind == "opaque")
      CHECK(additions == 2);
  }
  CHECK_FALSE(map.commandProcessor().isTransactionActive());
  CHECK(map.undoCommandName() == history);
  CHECK(layer->childCount() == 3);
  CHECK(brush->parent() == layer);
  CHECK(brush->selected());
  if (kind != "preview")
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
}
} // namespace tb::mdl

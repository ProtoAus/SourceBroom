/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "fs/TestEnvironment.h"
#include "mdl/CommandProcessor.h"
#include "mdl/EntityNode.h"
#include "mdl/EntityDefinition.h"
#include "mdl/EntityDefinitionManager.h"
#include "mdl/LayerNode.h"
#include "mdl/LockState.h"
#include "mdl/Map.h"
#include "mdl/MapFixture.h"
#include "mdl/Map_NodeVisibility.h"
#include "mdl/Map_Entities.h"
#include "mdl/Map_Selection.h"
#include "mdl/Selection.h"
#include "mdl/SourceDisplacementFixture.h"
#include "mdl/TransactionScope.h"
#include "mdl/VmfScene.h"
#include "mdl/WorldNode.h"
#include "ui/MapDocument.h"
#include "ui/MapDocumentFixture.h"
#include "ui/SourceEntityDirectionTool.h"

#include <fstream>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

namespace tb::ui
{
namespace
{
const auto config = mdl::MapFixtureConfig{.mapFormat = mdl::MapFormat::SourceVMF};
std::string directionFixture(const bool brush)
{
  const auto fields = std::string{
    "\"angles\" \"+012.5000 034.2500 056.7500\"\n"
    "\"angle\" \"+012.5000\"\n\"pushdir\" \"15 30 0\"\n\"movedir\" \"0 -1 0\"\n"
    "mystery first mystery second\nconnections { OnUser1 \"door,Open,,0.50,-1\" }\n"};
  if (!brush)
  {
    return "// Native scalar-only history control\nworld { id 1 classname worldspawn "
           "}\nentity { id 20 classname info_target origin \"12 34 56\"\n"
           + fields + "}\n";
  }
  auto text = mdl::test::displacementCreationFixture();
  const auto prefix =
    std::string{"world { \"id\" \"1\" \"classname\" \"worldspawn\"\r\n"};
  text.replace(
    text.find(prefix),
    prefix.size(),
    "world { id 1 classname worldspawn }\r\nentity { id 20 classname trigger_push\r\n"
      + fields);
  return text;
}
void writeMap(const std::filesystem::path& path, const std::string& text)
{
  auto file = std::ofstream{path, std::ios::binary};
  file << text;
  REQUIRE(file.good());
}
std::string bytes(mdl::Map& map)
{
  return map.vmfScene()->serialize(map.worldNode());
}
mdl::EntityNode& entity(mdl::Map& map)
{
  return dynamic_cast<mdl::EntityNode&>(
    *map.worldNode().defaultLayer()->children().front());
}
} // namespace

TEST_CASE("Source entity direction rings change only the selected native scalar")
{
  const auto brush = GENERATE(false, true);
  auto env = fs::TestEnvironment{};
  const auto original = directionFixture(brush);
  writeMap(env.dir() / "direction.vmf", original);
  auto fixture = MapDocumentFixture{};
  auto& document = fixture.load(env.dir() / "direction.vmf", config);
  auto& map = document.map();
  auto& node = entity(map);
  mdl::selectNodes(map, {&node});
  const auto bounds = node.logicalBounds();
  auto tool = SourceEntityDirectionTool{document};
  document.setEntityDirectionProperty("angles");
  REQUIRE(tool.canEdit());
  REQUIRE(tool.activate());
  CHECK(bytes(map) == original);
  CHECK(map.modificationCount() == 0);
  for (const auto key : {"angle", "angles", "pushdir", "movedir"})
  {
    document.setEntityDirectionProperty(key);
    REQUIRE(tool.canEdit());
    const auto value = *node.entity().property(key);
    const auto axis =
      key == std::string_view{"movedir"} ? vm::vec3d{0, 1, 0} : vm::vec3d{0, 0, 1};
    const auto rotated =
      mdl::rotateSourceEntityDirection(key, value, axis, vm::to_radians(90.0));
    REQUIRE(rotated);
    auto drag = tool.beginRingDrag();
    drag->apply(bounds.center(), axis, vm::to_radians(15.0));
    drag->apply(bounds.center(), axis, vm::to_radians(90.0));
    auto expected = original;
    const auto token = '"' + value + '"';
    expected.replace(expected.find(token), token.size(), '"' + *rotated + '"');
    CHECK(
      bytes(map) == expected); // Includes all brush planes/UVs, IDs and opaque metadata.
    CHECK(node.logicalBounds() == bounds);
    drag->end();
    CHECK_FALSE(map.commandProcessor().isTransactionActive());
    CHECK(map.modificationCount() > 0);
    map.undoCommand();
    CHECK(bytes(map) == original);
    CHECK(map.modificationCount() == 0);
    map.redoCommand();
    CHECK(bytes(map) == expected);
    map.undoCommand();
    CHECK(bytes(map) == original);
  }
}

TEST_CASE("Source entity direction gesture ownership cancellation and no-ops")
{
  auto env = fs::TestEnvironment{};
  const auto original = directionFixture(false);
  writeMap(env.dir() / "direction.vmf", original);
  auto fixture = MapDocumentFixture{};
  auto& document = fixture.load(env.dir() / "direction.vmf", config);
  auto& map = document.map();
  mdl::selectNodes(map, {&entity(map)});
  auto tool = SourceEntityDirectionTool{document};
  document.setEntityDirectionProperty("angles");
  REQUIRE(tool.activate());
  const auto z = vm::vec3d{0, 0, 1};
  SECTION("zero and full turns create no history and preserve original spelling")
  {
    const auto undo = *map.commandProcessor().undoCommandName();
    for (const auto angle : {0.0, vm::constants<double>::two_pi()})
    {
      auto drag = tool.beginRingDrag();
      drag->apply({}, z, .1); // Return to zero/full turn after a real live preview.
      drag->apply({}, z, angle);
      drag->end();
      CHECK(bytes(map) == original);
      CHECK(map.modificationCount() == 0);
      CHECK(*map.commandProcessor().undoCommandName() == undo);
    }
  }
  SECTION("successive completed drags are separate undo steps")
  {
    auto a = tool.beginRingDrag();
    a->apply({}, z, .2);
    a->end();
    const auto first = bytes(map);
    auto b = tool.beginRingDrag();
    b->apply({}, z, .3);
    b->end();
    CHECK(bytes(map) != first);
    map.undoCommand();
    CHECK(bytes(map) == first);
    map.undoCommand();
    CHECK(bytes(map) == original);
  }
  SECTION("Escape mode change tool exit and tracker destruction cancel previews")
  {
    const auto exit = GENERATE(0, 1, 2, 3);
    auto drag = tool.beginRingDrag();
    drag->apply({}, z, .7);
    CHECK(bytes(map) != original);
    if (exit == 0)
    {
      drag->cancel();
    }
    if (exit == 1)
    {
      document.setEntityDirectionProperty({});
    }
    if (exit == 2)
    {
      tool.deactivate();
    }
    drag.reset();
    CHECK(bytes(map) == original);
    CHECK_FALSE(map.commandProcessor().isTransactionActive());
    CHECK(map.modificationCount() == 0);
  }
  SECTION("foreign roots cannot be borrowed finished or cancelled")
  {
    map.startTransaction("Foreign", mdl::TransactionScope::LongRunning);
    const auto owner = map.commandProcessor().outerTransactionId();
    auto drag = tool.beginRingDrag();
    drag->apply({}, z, .7);
    drag->end();
    drag.reset();
    CHECK(map.commandProcessor().outerTransactionId() == owner);
    CHECK(bytes(map) == original);
    map.cancelTransaction();
  }
  SECTION("nested foreign scope defers cancellation after tracker destruction")
  {
    auto drag = tool.beginRingDrag();
    drag->apply({}, z, .7);
    const auto owner = map.commandProcessor().outerTransactionId();
    map.startTransaction("Foreign child", mdl::TransactionScope::LongRunning);
    drag->apply({}, z, .8);
    drag.reset();
    CHECK(map.commandProcessor().outerTransactionId() == owner);
    CHECK(map.commandProcessor().transactionDepth() == 2);
    REQUIRE(map.commitTransaction());
    CHECK_FALSE(map.commandProcessor().isTransactionActive());
    CHECK(bytes(map) == original);
  }
  SECTION("visibility commands safely cancel at the owned boundary")
  {
    auto drag = tool.beginRingDrag();
    drag->apply({}, z, .7);
    mdl::hideNodes(map, {&entity(map)});
    drag->end();
    CHECK_FALSE(map.commandProcessor().isTransactionActive());
    CHECK(bytes(map) == original);
  }
  SECTION("late callbacks cannot touch a replacement map or transaction")
  {
    auto drag = tool.beginRingDrag();
    drag->apply({}, z, .7);
    REQUIRE(document
              .load(
                config.environmentConfig,
                config.gameInfo,
                *config.mapFormat,
                vm::bbox3d{8192},
                env.dir() / "direction.vmf")
              .is_success());
    CHECK(document.entityDirectionProperty().empty());
    auto& fresh = document.map();
    fresh.startTransaction("Fresh", mdl::TransactionScope::LongRunning);
    const auto owner = fresh.commandProcessor().outerTransactionId();
    drag->apply({}, z, .8);
    drag->end();
    drag.reset();
    CHECK(fresh.commandProcessor().outerTransactionId() == owner);
    CHECK(bytes(fresh) == original);
    fresh.cancelTransaction();
  }
  SECTION("scalar vertical modes and ordinary negative yaw remain explicit")
  {
    document.setEntityDirectionProperty("angle");
    REQUIRE(tool.setValue("-1"));
    CHECK(tool.target()->direction.vertical);
    REQUIRE(tool.setValue("-2"));
    CHECK(tool.target()->direction.angles.x() == 90);
    REQUIRE(tool.setValue("-90"));
    CHECK_FALSE(tool.target()->direction.vertical);
    auto drag = tool.beginRingDrag();
    drag->apply({}, z, vm::to_radians(90.0));
    drag->end();
    CHECK(std::abs(tool.target()->direction.angles.y()) < 1e-12);
  }
}

TEST_CASE("Source entity direction refuses ambiguous malformed and locked properties")
{
  const auto invalid = GENERATE(0, 1, 2, 3, 4, 5);
  auto original = directionFixture(false);
  const auto token = std::string{"\"angles\" \"+012.5000 034.2500 056.7500\""};
  if (invalid == 0)
  {
    original.replace(original.find(token), token.size(), "angles \"0 0\"");
  }
  if (invalid == 1)
  {
    original.replace(
      original.find(token), token.size(), "angles \"0 0 0\" angles \"1 2 3\"");
  }
  if (invalid == 2)
  {
    original.replace(
      original.find(token), token.size(), "angles \"0 0 0\" Angles \"1 2 3\"");
  }
  if (invalid == 4)
  {
    original.replace(
      original.find(token),
      token.size(),
      "angles \"12.345 67.89 23.456\" angles \"1 2 3\"");
  }
  if (invalid == 5)
  {
    const auto scalar = std::string{"\"angle\" \"+012.5000\""};
    original.replace(
      original.find(scalar), scalar.size(), "angle \"123.456789\" angle \"0\"");
  }
  auto env = fs::TestEnvironment{};
  writeMap(env.dir() / "bad.vmf", original);
  auto fixture = MapDocumentFixture{};
  auto& document = fixture.load(env.dir() / "bad.vmf", config);
  auto& map = document.map();
  mdl::selectNodes(map, {&entity(map)});
  if (invalid == 3)
  {
    entity(map).setLockState(mdl::LockState::Locked);
  }
  document.setEntityDirectionProperty(invalid == 5 ? "angle" : "angles");
  auto tool = SourceEntityDirectionTool{document};
  CHECK_FALSE(tool.canEdit());
  CHECK_FALSE(tool.activate());
  CHECK(bytes(map) == original);
  CHECK(map.modificationCount() == 0);
}

TEST_CASE("Source entity direction retained callbacks are inert after document teardown")
{
  const auto child = GENERATE(false, true);
  const auto retainTracker = GENERATE(false, true);
  auto env = fs::TestEnvironment{};
  const auto original = directionFixture(false);
  writeMap(env.dir() / "retire.vmf", original);
  auto tool = std::unique_ptr<SourceEntityDirectionTool>{};
  auto drag = std::unique_ptr<RingDragTracker>{};
  {
    auto fixture = MapDocumentFixture{};
    auto& document = fixture.load(env.dir() / "retire.vmf", config);
    auto& map = document.map();
    mdl::selectNodes(map, {&entity(map)});
    document.setEntityDirectionProperty("angles");
    tool = std::make_unique<SourceEntityDirectionTool>(document);
    REQUIRE(tool->activate());
    drag = tool->beginRingDrag();
    drag->apply({}, {0, 0, 1}, .3);
    if (child)
    {
      map.startTransaction("Foreign child", mdl::TransactionScope::LongRunning);
    }
    if (!retainTracker)
    {
      drag.reset();
    }
    // Document teardown must invalidate even a self-retained deferred cleanup.
  }
  auto freshFixture = MapDocumentFixture{};
  auto& fresh = freshFixture.load(env.dir() / "retire.vmf", config).map();
  fresh.startTransaction("Fresh foreign root", mdl::TransactionScope::LongRunning);
  const auto owner = fresh.commandProcessor().outerTransactionId();
  if (drag)
  {
    drag->apply({}, {0, 0, 1}, .8);
    drag->end();
    drag->cancel();
    drag.reset();
  }
  tool.reset(); // A late tool destructor must not follow a stale document either.
  CHECK(fresh.commandProcessor().outerTransactionId() == owner);
  CHECK(bytes(fresh) == original);
  fresh.cancelTransaction();
}
TEST_CASE("Source direction definition defaults preserve absent fields until changed")
{
  const auto brush = GENERATE(false, true);
  const auto key = std::string{GENERATE("angle", "angles", "pushdir", "movedir")};
  auto original = directionFixture(brush);
  const auto start = original.find('"' + key + '"');
  REQUIRE(start != std::string::npos);
  original.erase(start, original.find('\n', start) - start + 1);
  auto env = fs::TestEnvironment{};
  writeMap(env.dir() / "default.vmf", original);
  auto fixture = MapDocumentFixture{};
  auto& document = fixture.load(env.dir() / "default.vmf", config);
  auto& map = document.map();
  auto& node = entity(map);
  const auto value = key == "angle" ? "+012.5000" : key == "movedir" ? "0 -1 0" : "0 0 0";
  auto definition = mdl::EntityDefinition{};
  definition.name = node.entity().classname();
  definition.propertyDefinitions = {
    {key, mdl::PropertyValueTypes::Unknown{value}, "Default direction", "", false}};
  map.entityDefinitionsWillChangeNotifier();
  map.entityDefinitionManager().setDefinitions({std::move(definition)});
  // TestGame's did-change handler reloads its own fixture catalogue. Bind this
  // explicit test catalogue directly instead of requesting that reload.
  node.setDefinition(map.entityDefinitionManager().definition(node));
  mdl::selectNodes(map, {&node});
  const auto bounds = node.logicalBounds();
  document.setEntityDirectionProperty(key);
  auto tool = SourceEntityDirectionTool{document};
  REQUIRE(tool.activate());
  REQUIRE(tool.target());
  CHECK_FALSE(tool.target()->propertyPresent);
  CHECK(tool.target()->value == value);
  CHECK_FALSE(node.entity().property(key));
  CHECK(bytes(map) == original);
  CHECK(map.modificationCount() == 0);
  const auto axis = key == "movedir" ? vm::vec3d{0, 1, 0} : vm::vec3d{0, 0, 1};
  SECTION("zero and full-turn returns remove temporary materialization without history")
  {
    const auto undo = *map.commandProcessor().undoCommandName();
    for (const auto delta : {0.0, vm::constants<double>::two_pi()})
    {
      auto drag = tool.beginRingDrag();
      drag->apply(bounds.center(), axis, .2);
      REQUIRE(node.entity().property(key));
      CHECK(tool.target()->propertyPresent);
      drag->apply(bounds.center(), axis, delta);
      drag->end();
      CHECK_FALSE(node.entity().property(key));
      CHECK(bytes(map) == original);
      CHECK(map.modificationCount() == 0);
      CHECK(*map.commandProcessor().undoCommandName() == undo);
    }
  }
  SECTION("changed default materializes once and undo restores absence byte-for-byte")
  {
    auto drag = tool.beginRingDrag();
    drag->apply(bounds.center(), axis, .2);
    REQUIRE(node.entity().property(key));
    drag->end();
    const auto edited = bytes(map);
    CHECK(edited != original);
    CHECK(node.logicalBounds() == bounds);
    CHECK_FALSE(map.commandProcessor().isTransactionActive());
    map.undoCommand();
    CHECK(bytes(map) == original);
    CHECK_FALSE(node.entity().property(key));
    CHECK_FALSE(tool.target()->propertyPresent);
    map.redoCommand();
    CHECK(bytes(map) == edited);
    map.undoCommand();
    CHECK(bytes(map) == original);
  }
  SECTION("cancellation beneath a foreign child restores the absent key")
  {
    auto drag = tool.beginRingDrag();
    drag->apply(bounds.center(), axis, .2);
    REQUIRE(node.entity().property(key));
    map.startTransaction("Foreign child", mdl::TransactionScope::LongRunning);
    drag->cancel();
    drag.reset();
    CHECK(map.commandProcessor().transactionDepth() == 2);
    REQUIRE(map.commitTransaction());
    CHECK_FALSE(map.commandProcessor().isTransactionActive());
    CHECK_FALSE(node.entity().property(key));
    CHECK(bytes(map) == original);
  }
  SECTION("same-text materialization by a foreign child is never adopted")
  {
    auto drag = tool.beginRingDrag();
    map.startTransaction("Foreign materialization", mdl::TransactionScope::LongRunning);
    REQUIRE(mdl::setEntityProperty(map, key, value));
    REQUIRE(node.entity().property(key));
    REQUIRE(map.commitTransaction());
    CHECK_FALSE(map.commandProcessor().isTransactionActive());
    CHECK_FALSE(node.entity().property(key));
    CHECK(bytes(map) == original);
    drag->apply(bounds.center(), axis, .2);
    drag->end();
    CHECK(bytes(map) == original);
  }
  SECTION("no declared default means no inference or native insertion")
  {
    map.entityDefinitionsWillChangeNotifier();
    map.entityDefinitionManager().setDefinitions({});
    node.setDefinition(nullptr);
    CHECK_FALSE(tool.canEdit());
    CHECK_FALSE(tool.target());
    CHECK_FALSE(node.entity().property(key));
    CHECK(bytes(map) == original);
  }
}

TEST_CASE("Source direction rings edit any key that its definition declares as an angle")
{
  auto env = fs::TestEnvironment{};
  writeMap(
    env.dir() / "speed.vmf",
    "world { id 1 classname worldspawn }\nentity { id 20 classname trigger_setspeed "
    "origin \"12 34 56\"\n\"HorizontalSpeedAngle\" \"0 0 0\"\n\"speed\" \"0 0 0\"\n}\n");
  auto fixture = MapDocumentFixture{};
  auto& document = fixture.load(env.dir() / "speed.vmf", config);
  auto& map = document.map();
  auto& node = entity(map);
  mdl::selectNodes(map, {&node});
  auto tool = SourceEntityDirectionTool{document};

  // Without a definition the key could mean anything.
  document.setEntityDirectionProperty("HorizontalSpeedAngle");
  CHECK_FALSE(tool.canEdit());

  auto definition = mdl::EntityDefinition{};
  definition.name = "trigger_setspeed";
  definition.propertyDefinitions = {
    {"HorizontalSpeedAngle", mdl::PropertyValueTypes::Angles{}, "Direction", "", false},
    {"speed", mdl::PropertyValueTypes::String{}, "Speed", "", false}};
  map.entityDefinitionsWillChangeNotifier();
  map.entityDefinitionManager().setDefinitions({std::move(definition)});
  node.setDefinition(map.entityDefinitionManager().definition(node));

  document.setEntityDirectionProperty("speed");
  CHECK_FALSE(tool.canEdit());
  document.setEntityDirectionProperty("HorizontalSpeedAngle");
  REQUIRE(tool.canEdit());
  REQUIRE(tool.activate());
  REQUIRE(tool.target());
  CHECK(tool.target()->key == "HorizontalSpeedAngle");

  auto drag = tool.beginRingDrag();
  drag->apply(node.logicalBounds().center(), vm::vec3d{0, 0, 1}, vm::to_radians(-90.0));
  drag->end();
  CHECK(*node.entity().property("HorizontalSpeedAngle") == "0 270 0");
  CHECK(*node.entity().property("speed") == "0 0 0");
}
} // namespace tb::ui

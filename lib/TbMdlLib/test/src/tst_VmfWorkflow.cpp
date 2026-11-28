/*
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "fs/TestEnvironment.h"
#include "mdl/Brush.h"
#include "mdl/BrushFace.h"
#include "mdl/BrushNode.h"
#include "mdl/EntityDefinition.h"
#include "mdl/EntityNode.h"
#include "mdl/GroupNode.h"
#include "mdl/LayerNode.h"
#include "mdl/Map.h"
#include "mdl/MapFixture.h"
#include "mdl/MapFormat.h"
#include "mdl/Map_Brushes.h"
#include "mdl/Map_Entities.h"
#include "mdl/Map_Geometry.h"
#include "mdl/Map_Groups.h"
#include "mdl/Map_Nodes.h"
#include "mdl/Map_Selection.h"
#include "mdl/Node.h"
#include "mdl/UpdateBrushFaceAttributes.h"
#include "mdl/VmfScene.h"
#include "mdl/WorldNode.h"

#include "vm/mat_ext.h"
#include "vm/polygon.h"
#include "vm/segment.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <optional>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

namespace tb::mdl
{
// Explicit opt-in only. Private inputs remain read-only and are never fixtures.
TEST_CASE("Vmf daily installed editing matrix", "[.][vmf][installed][workflow]")
{
  const auto* input = std::getenv("SOURCEBROOM_WORKFLOW_INPUT");
  const auto* requested = std::getenv("SOURCEBROOM_WORKFLOW_OPERATION");
  const auto* requestedId = std::getenv("SOURCEBROOM_WORKFLOW_NATIVE_ID");
  const auto* begin = std::getenv("SOURCEBROOM_WORKFLOW_BEGIN");
  const auto* end = std::getenv("SOURCEBROOM_WORKFLOW_END");
  const auto first = begin ? std::stoull(begin) : size_t{0};
  const auto last = end ? std::stoull(end) : std::numeric_limits<size_t>::max();
  REQUIRE(input);
  const auto read = [](const std::filesystem::path& path) {
    auto stream = std::ifstream{path, std::ios::binary};
    REQUIRE(stream);
    return std::string{std::istreambuf_iterator<char>{stream}, {}};
  };
  const auto original = read(input);
  auto env = fs::TestEnvironment{};
  const auto owned = env.dir() / "input.vmf";
  {
    auto stream = std::ofstream{owned, std::ios::binary};
    stream.write(original.data(), static_cast<std::streamsize>(original.size()));
    REQUIRE(stream.good());
  }
  for (const auto& operation : std::vector<std::string>{
         "move",
         "rotate",
         "uniform-scale",
         "nonuniform-scale",
         "mirror",
         "vertex",
         "edge",
         "face",
         "clip",
         "duplicate",
         "delete",
         "group",
         "material",
         "uv"})
  {
    if (requested && operation != requested)
    {
      continue;
    }
    CAPTURE(operation);
    auto fixture = MapFixture{};
    auto& map = fixture.load(
      owned,
      MapFixtureConfig{
        .mapFormat = MapFormat::SourceVMF,
        .worldBounds = vm::bbox3d{VmfScene::PreviewWorldExtent}});
    auto brushes = std::vector<BrushNode*>{};
    const auto collect = [&](auto&& self, Node& node) -> void {
      if (auto* brush = dynamic_cast<BrushNode*>(&node))
      {
        brushes.push_back(brush);
      }
      for (auto* child : node.children())
      {
        self(self, *child);
      }
    };
    collect(collect, map.worldNode());
    auto refused = size_t{0};
    auto invalidGeometry = size_t{0};
    auto guarded = size_t{0};
    auto changed = size_t{0};
    std::cout << "WORKFLOW starting " << operation << " " << brushes.size() << std::endl;
    const auto timing = std::getenv("SOURCEBROOM_WORKFLOW_TIMING") != nullptr;
    using Clock = std::chrono::steady_clock;
    const auto started = Clock::now();
    auto eligibilitySeconds = double{0};
    auto commandSeconds = double{0};
    auto undoSeconds = double{0};
    auto selectionSeconds = double{0};
    auto index = size_t{0};
    for (auto* node : brushes)
    {
      const auto current = index++;
      if (current < first || current >= last)
      {
        continue;
      }
      if (current % 128 == 0)
      {
        std::cout << "WORKFLOW progress " << operation << ' ' << current << std::endl;
      }
      if (requestedId && map.vmfScene()->nativeId(*node) != requestedId)
      {
        continue;
      }
      const auto before = node->brush();
      const auto count = map.modificationCount();
      const auto box = before.bounds();
      const auto center = box.center();
      const auto step =
        std::min(0.125, std::min({box.size().x(), box.size().y(), box.size().z()}) / 100);
      REQUIRE(step > 0);
      const auto delta = vm::vec3d{step, step / 2, step / 4};
      const auto transform = vm::translation_matrix(delta);
      const auto selectionStarted = Clock::now();
      deselectAll(map);
      selectNodes(map, {node});
      REQUIRE(map.selection().nodes.size() == 1);
      selectionSeconds +=
        std::chrono::duration<double>(Clock::now() - selectionStarted).count();
      auto eligibilityTime = double{0};
      const auto eligible = [&](auto&& check) {
        const auto began = Clock::now();
        const auto result = check();
        eligibilityTime += std::chrono::duration<double>(Clock::now() - began).count();
        return result;
      };
      const auto commandStarted = Clock::now();
      auto success = false;
      auto valid = true;
      if (operation == "move")
      {
        success = translateSelection(map, {16, 8, 4});
      }
      else if (operation == "rotate")
      {
        success = rotateSelection(map, center, {0, 0, 1}, vm::to_radians(5.0));
      }
      else if (operation == "uniform-scale")
      {
        success = scaleSelection(map, center, {1.125, 1.125, 1.125});
      }
      else if (operation == "nonuniform-scale")
      {
        success = scaleSelection(map, center, {1.125, 1, 1});
      }
      else if (operation == "mirror")
      {
        success = flipSelection(map, center, vm::axis::x);
      }
      else if (operation == "vertex")
      {
        const auto positions = std::vector<vm::vec3d>{before.vertexPositions().front()};
        valid = eligible([&] {
          return before.canTransformVertices(map.worldBounds(), positions, transform);
        });
        if (valid)
        {
          success = transformVertices(map, positions, transform).success;
        }
      }
      else if (operation == "edge")
      {
        const auto positions =
          std::vector<vm::segment3d>{before.edges().front()->segment()};
        valid = eligible([&] {
          return before.canTransformEdges(map.worldBounds(), positions, transform);
        });
        if (valid)
        {
          success = transformEdges(map, positions, transform);
        }
      }
      else if (operation == "face")
      {
        const auto positions =
          std::vector<vm::polygon3d>{vm::polygon3d{before.face(0).vertexPositions()}};
        valid = eligible([&] {
          return before.canTransformFaces(map.worldBounds(), positions, transform);
        });
        if (valid)
        {
          success = transformFaces(map, positions, transform);
        }
      }
      else if (operation == "clip")
      {
        success = clipBrushes(
          map,
          {node},
          {{{center.x(), box.min.y(), box.min.z()},
            {center.x(), box.max.y(), box.min.z()},
            {center.x(), box.min.y(), box.max.z()}}});
      }
      else if (operation == "duplicate")
      {
        duplicateSelectedNodes(map);
        success = map.modificationCount() != count;
      }
      else if (operation == "delete")
      {
        removeNodes(map, {node});
        success = map.modificationCount() != count;
      }
      else if (operation == "group")
      {
        success = groupSelectedNodes(map, "Workflow group") != nullptr;
      }
      else if (operation == "material")
      {
        success = setBrushFaceAttributes(
          map,
          UpdateBrushFaceAttributes{
            .materialName = before.face(0).materialName() + "_sourcebroom_audit"});
      }
      else if (operation == "uv")
      {
        success = setBrushFaceAttributes(
          map,
          UpdateBrushFaceAttributes{.xOffset = AddValue{1}, .yOffset = AddValue{0.5f}});
      }
      const auto commandTime =
        std::chrono::duration<double>(Clock::now() - commandStarted).count()
        - eligibilityTime;
      eligibilitySeconds += eligibilityTime;
      commandSeconds += commandTime;
      auto undoTime = double{0};
      if (!valid)
      {
        ++invalidGeometry;
      }
      else if (!success)
      {
        const auto displacement = std::ranges::any_of(
          before.faces(),
          [](const auto& face) { return bool(face.sourceDisplacement()); });
        const auto unsupportedDisplacement =
          operation == "nonuniform-scale" || operation == "mirror"
          || operation == "vertex" || operation == "edge" || operation == "face"
          || operation == "clip" || operation == "group";
        if (displacement && unsupportedDisplacement)
        {
          // These are explicit terrain capability guards, not ordinary-brush bugs.
          // Record them separately and still prove complete atomic refusal.
          ++guarded;
        }
        else
        {
          ++refused;
          if (refused <= 16)
          {
            std::cout << "WORKFLOW refused " << operation << " native "
                      << map.vmfScene()->nativeId(*node) << " entry "
                      << node->lineNumber() - 1 << std::endl;
          }
        }
        CHECK(map.modificationCount() == count);
        CHECK(node->brush() == before);
      }
      else
      {
        ++changed;
        const auto undoStarted = Clock::now();
        map.undoCommand();
        undoTime = std::chrono::duration<double>(Clock::now() - undoStarted).count();
        undoSeconds += undoTime;
        REQUIRE(map.modificationCount() == count);
        REQUIRE(node->brush() == before);
      }
      if (
        timing
        && (current % 128 == 127 || commandTime + eligibilityTime + undoTime > 0.1))
      {
        std::cout << "TIMING brush=" << current << " faces=" << before.faceCount()
                  << " eligible=" << eligibilityTime << " command=" << commandTime
                  << " undo=" << undoTime << " total="
                  << std::chrono::duration<double>(Clock::now() - started).count()
                  << " cumulative=" << eligibilitySeconds << ',' << commandSeconds << ','
                  << undoSeconds << ',' << selectionSeconds << std::endl;
      }
    }
    if (timing)
    {
      std::cout << "TIMING complete eligible=" << eligibilitySeconds
                << " commands=" << commandSeconds << " undo=" << undoSeconds
                << " selection=" << selectionSeconds << std::endl;
    }
    std::cout << "WORKFLOW result " << operation << " changed=" << changed
              << " geometry/selection-ineligible=" << invalidGeometry
              << " displacement-guarded=" << guarded << " refused=" << refused
              << std::endl;
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    CHECK(read(input) == original);
    CHECK(refused == 0);
  }
}
// Retained edits, history, save/reopen and a harmless new detail platform for the
// real compiler/runtime test. No coordinates or private input bytes are fixtures.
TEST_CASE("Vmf installed daily save reopen scenario", "[.][vmf][installed][workflow]")
{
  const auto* input = std::getenv("SOURCEBROOM_WORKFLOW_INPUT");
  const auto* output = std::getenv("SOURCEBROOM_WORKFLOW_OUTPUT");
  REQUIRE(input);
  REQUIRE(output);
  REQUIRE(std::filesystem::path{output}.is_absolute());
  REQUIRE_FALSE(std::filesystem::exists(output));
  const auto read = [](const std::filesystem::path& path) {
    auto stream = std::ifstream{path, std::ios::binary};
    REQUIRE(stream);
    return std::string{std::istreambuf_iterator<char>{stream}, {}};
  };
  const auto original = read(input);
  auto env = fs::TestEnvironment{};
  const auto owned = env.dir() / "daily input.vmf";
  {
    auto stream = std::ofstream{owned, std::ios::binary};
    stream.write(original.data(), static_cast<std::streamsize>(original.size()));
    REQUIRE(stream.good());
  }
  auto fixture = MapFixture{};
  auto& map = fixture.load(
    owned,
    MapFixtureConfig{
      .mapFormat = MapFormat::SourceVMF,
      .worldBounds = vm::bbox3d{VmfScene::PreviewWorldExtent}});
  auto* subject = static_cast<BrushNode*>(nullptr);
  auto solids = std::vector<BrushNode*>{};
  auto spawn = std::optional<vm::vec3d>{};
  const auto find = [&](auto&& self, Node& node) -> void {
    if (auto* brush = dynamic_cast<BrushNode*>(&node))
    {
      auto solid = true;
      for (auto* parent = node.parent(); parent; parent = parent->parent())
      {
        if (const auto* entity = dynamic_cast<const EntityNode*>(parent))
        {
          const auto& name = entity->entity().classname();
          solid = !name.starts_with("trigger_") && name != "func_illusionary";
        }
      }
      if (solid)
      {
        solids.push_back(brush);
      }
    }
    if (
      auto* brush = dynamic_cast<BrushNode*>(&node);
      brush && !subject && brush->parent() == map.worldNode().defaultLayer()
      && brush->visible()
      && std::ranges::none_of(brush->brush().faces(), [](const auto& face) {
           return bool(face.sourceDisplacement());
         }))
    {
      subject = brush;
    }
    if (
      const auto* entity = dynamic_cast<const EntityNode*>(&node);
      entity && entity->entity().classname() == "info_player_start" && !spawn)
    {
      spawn = entity->entity().origin();
    }
    for (auto* child : node.children())
    {
      self(self, *child);
    }
  };
  find(find, map.worldNode());
  REQUIRE(subject);
  REQUIRE(spawn);
  const auto subjectId = map.vmfScene()->nativeId(*subject);
  const auto baseline = subject->brush();
  auto commands = size_t{0};
  const auto retained = [&](const auto& edit) {
    const auto count = map.modificationCount();
    REQUIRE(edit());
    REQUIRE(map.modificationCount() != count);
    ++commands;
  };
  selectNodes(map, {subject});
  retained([&] { return translateSelection(map, {8, 4, 2}); });
  retained([&] {
    return rotateSelection(
      map, subject->brush().bounds().center(), {0, 0, 1}, vm::to_radians(5.0));
  });
  retained([&] {
    return scaleSelection(map, subject->brush().bounds().center(), {1.05, 1.025, 1.01});
  });
  retained([&] {
    return setBrushFaceAttributes(
      map, UpdateBrushFaceAttributes{.xOffset = AddValue{8}, .yOffset = AddValue{4}});
  });
  retained([&] { return groupSelectedNodes(map, "Daily history check") != nullptr; });
  retained([&] {
    duplicateSelectedNodes(map);
    return true;
  });
  const auto edited = map.vmfScene()->serialize(map.worldNode());
  REQUIRE(edited != original);
  const auto temporary = env.dir() / "retained changes.vmf";
  REQUIRE(map.saveAs(temporary).is_success());
  CHECK(read(temporary) == edited);
  {
    auto reopenedFixture = MapFixture{};
    auto& reopened = reopenedFixture.load(
      temporary,
      MapFixtureConfig{
        .mapFormat = MapFormat::SourceVMF,
        .worldBounds = vm::bbox3d{VmfScene::PreviewWorldExtent}});
    CHECK(reopened.vmfScene()->serialize(reopened.worldNode()) == edited);
    auto* group = static_cast<GroupNode*>(nullptr);
    for (auto* child : reopened.worldNode().defaultLayer()->children())
    {
      if (auto* candidate = dynamic_cast<GroupNode*>(child))
      {
        group = candidate;
        break;
      }
    }
    REQUIRE(group);
    selectNodes(reopened, {group});
    REQUIRE(translateSelection(reopened, {1, 2, 3}));
    const auto moved = reopened.vmfScene()->serialize(reopened.worldNode());
    REQUIRE(moved != edited);
    reopened.undoCommand();
    CHECK(reopened.vmfScene()->serialize(reopened.worldNode()) == edited);
    reopened.redoCommand();
    CHECK(reopened.vmfScene()->serialize(reopened.worldNode()) == moved);
  }
  for (size_t i = 0; i < commands; ++i)
  {
    map.undoCommand();
  }
  CHECK(subject->brush() == baseline);
  CHECK(map.vmfScene()->nativeId(*subject) == subjectId);
  REQUIRE(map.vmfScene()->serialize(map.worldNode()) == original);
  for (size_t i = 0; i < commands; ++i)
  {
    map.redoCommand();
  }
  CHECK(map.vmfScene()->serialize(map.worldNode()) == edited);
  for (size_t i = 0; i < commands; ++i)
  {
    map.undoCommand();
  }
  REQUIRE(map.vmfScene()->serialize(map.worldNode()) == original);

  // Leave existing map geometry intact in the exported runtime probe. This new
  // func_detail tests brush creation, materials/UV, entity properties and actual
  // engine collision without changing a seal or overwriting any user's map.
  deselectAll(map);
  auto freeFloor = std::optional<vm::vec3d>{};
  for (const auto height : {0.0, 32.0, -32.0, 64.0, -64.0, 128.0, 224.0})
  {
    for (const auto& offset : std::vector<vm::vec3d>{
           {0, 0, height},
           {512, 0, height},
           {-512, 0, height},
           {0, 512, height},
           {0, -512, height},
           {1024, 0, height},
           {-1024, 0, height},
           {0, 1024, height},
           {0, -1024, height}})
    {
      const auto candidate = *spawn + offset;
      const auto clearance = vm::bbox3d{
        candidate - vm::vec3d{136, 136, 40}, candidate + vm::vec3d{136, 136, 160}};
      const auto start = *spawn + vm::vec3d{0, 0, 40};
      const auto finish = candidate + vm::vec3d{0, 0, 72};
      const auto corridor = vm::bbox3d{
        vm::vec3d{
          std::min(start.x(), finish.x()),
          std::min(start.y(), finish.y()),
          std::min(start.z(), finish.z())}
          - vm::vec3d{8, 8, 8},
        vm::vec3d{
          std::max(start.x(), finish.x()),
          std::max(start.y(), finish.y()),
          std::max(start.z(), finish.z())}
          + vm::vec3d{8, 8, 8}};
      if (
        map.worldBounds().contains(clearance)
        && std::ranges::none_of(solids, [&](const auto* brush) {
             return brush->brush().intersects(clearance)
                    || brush->brush().intersects(corridor);
           }))
      {
        freeFloor = candidate;
        break;
      }
    }
    if (freeFloor)
    {
      break;
    }
  }
  REQUIRE(freeFloor);
  const auto floor = *freeFloor;
  auto points = std::vector<vm::vec3d>{};
  for (size_t i = 0; i < 8; ++i)
  {
    points.push_back(
      floor
      + vm::vec3d{i & 1 ? 128.0 : -128.0, i & 2 ? 128.0 : -128.0, i & 4 ? 0.0 : -32.0});
  }
  REQUIRE(createBrush(map, points));
  REQUIRE(setBrushFaceAttributes(
    map,
    UpdateBrushFaceAttributes{
      .materialName = "dev/dev_measuregeneric01",
      .xOffset = AddValue{8},
      .yOffset = AddValue{4}}));
  auto* detail = createBrushEntity(map, EntityDefinition{.name = "func_detail"});
  REQUIRE(detail);
  REQUIRE(setEntityProperty(map, "targetname", "sourcebroom_daily_check"));
  REQUIRE(map.saveAs(output).is_success());
  const auto final = read(output);
  REQUIRE(final != original);
  {
    auto reopenedFixture = MapFixture{};
    auto& reopened = reopenedFixture.load(
      output,
      MapFixtureConfig{
        .mapFormat = MapFormat::SourceVMF,
        .worldBounds = vm::bbox3d{VmfScene::PreviewWorldExtent}});
    REQUIRE(reopened.vmfScene()->serialize(reopened.worldNode()) == final);
  }
  CHECK(read(input) == original);
  auto receipt = std::ofstream{std::string{output} + ".receipt.json", std::ios::binary};
  REQUIRE(receipt);
  receipt.precision(17);
  receipt << "{\"floor\":[" << floor.x() << ',' << floor.y() << ',' << floor.z()
          << "],\"drop\":[" << floor.x() << ',' << floor.y() << ',' << floor.z() + 72
          << "],\"detail_id\":\"" << map.vmfScene()->nativeId(*detail) << "\"}\n";
  receipt.close();
  REQUIRE_FALSE(receipt.fail());
  std::cout << "WORKFLOW retained/save/reopen/history/export passed" << std::endl;
}
} // namespace tb::mdl

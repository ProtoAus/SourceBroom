/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "fs/TestEnvironment.h"
#include "gl/PerspectiveCamera.h"
#include "mdl/BrushFace.h"
#include "mdl/BrushFaceHandle.h"
#include "mdl/BrushNode.h"
#include "mdl/CommandProcessor.h"
#include "mdl/EditorContext.h"
#include "mdl/LayerNode.h"
#include "mdl/LockState.h"
#include "mdl/Map.h"
#include "mdl/MapFixture.h"
#include "mdl/Map_Brushes.h"
#include "mdl/Map_NodeVisibility.h"
#include "mdl/Map_Picking.h"
#include "mdl/PickResult.h"
#include "mdl/Selection.h"
#include "mdl/SourceDisplacementFixture.h"
#include "mdl/TransactionScope.h"
#include "mdl/VmfScene.h"
#include "mdl/WorldNode.h"
#include "ui/GestureTracker.h"
#include "ui/InputState.h"
#include "ui/MapDocument.h"
#include "ui/MapDocumentFixture.h"
#include "ui/PickRequest.h"
#include "ui/SourceLightmapBrushTool.h"

#include <fstream>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

namespace tb::ui
{
namespace
{
const auto config = mdl::MapFixtureConfig{.mapFormat = mdl::MapFormat::SourceVMF};
void writeMap(const std::filesystem::path& path, const std::string& text)
{
  auto stream = std::ofstream{path, std::ios::binary};
  stream.write(text.data(), std::streamsize(text.size()));
  REQUIRE(stream.good());
}
mdl::BrushNode& brush(mdl::Map& map)
{
  REQUIRE(map.worldNode().defaultLayer()->children().size() == 1);
  return static_cast<mdl::BrushNode&>(
    *map.worldNode().defaultLayer()->children().front());
}
InputState inputAt(mdl::Map& map, const bool side = false)
{
  auto input = InputState{32, 32};
  input.mouseDown(MouseButtons::Left);
  input.setModifierKeys(ModifierKeys::None);
  static auto camera = gl::PerspectiveCamera{};
  const auto ray =
    side ? vm::ray3d{{-200, 32, 32}, {1, 0, 0}} : vm::ray3d{{32, 32, 200}, {0, 0, -1}};
  input.setPickRequest(PickRequest{ray, camera});
  auto picks = mdl::PickResult::byDistance();
  mdl::pick(map, ray, picks);
  input.setPickResult(std::move(picks));
  return input;
}
} // namespace
TEST_CASE("Source lightmap scale native bulk edits preserve exact history and metadata")
{
  auto env = fs::TestEnvironment{};
  const auto original = mdl::test::displacementCreationFixture();
  writeMap(env.dir() / "scale.vmf", original);
  auto fixture = MapDocumentFixture{};
  auto& document = fixture.load(env.dir() / "scale.vmf", config);
  auto& map = document.map();
  auto& node = brush(map);
  auto faces = std::vector<mdl::BrushFaceHandle>{};
  for (size_t i = 0; i < node.brush().faceCount(); ++i)
  {
    CHECK(node.brush().face(i).sourceLightmapScale() == 16);
    faces.emplace_back(node, i);
  }
  REQUIRE(mdl::setSourceLightmapScale(map, faces, 8));
  auto expected = original;
  const auto from = std::string{"\"lightmapscale\" \"16\""};
  const auto to = std::string{"\"lightmapscale\" \"8\""};
  for (auto pos = expected.find(from); pos != std::string::npos;
       pos = expected.find(from, pos + to.size()))
  {
    expected.replace(pos, from.size(), to);
  }
  CHECK(map.vmfScene()->serialize(map.worldNode()) == expected);
  const auto count = map.modificationCount();
  REQUIRE(mdl::setSourceLightmapScale(map, faces, 8));
  CHECK(map.modificationCount() == count);
  for (const auto scale : {-1, 0, 1025})
  {
    CHECK_FALSE(mdl::setSourceLightmapScale(map, faces, scale));
  }
  CHECK(map.vmfScene()->serialize(map.worldNode()) == expected);
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  CHECK(brush(map).brush().face(0).sourceLightmapScale() == 16);
  map.redoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == expected);
  auto reopened = mdl::VmfScene::read(expected, vm::bbox3d{8192});
  const auto& reopenedBrush =
    static_cast<mdl::BrushNode&>(*reopened.world().defaultLayer()->children().front());
  for (const auto& face : reopenedBrush.brush().faces())
  {
    CHECK(face.sourceLightmapScale() == 8);
  }
}
TEST_CASE(
  "Source lightmap missing malformed and repeated fields preserve native admission")
{
  const auto kind = GENERATE(0, 1, 2);
  auto original = mdl::test::displacementCreationFixture();
  const auto key = std::string{"\"lightmapscale\" \"16\""};
  const auto replacement = kind == 0   ? std::string{}
                           : kind == 1 ? std::string{"\"lightmapscale\" \"bogus\""}
                                       : key + " " + key;
  for (auto pos = original.find(key); pos != std::string::npos;
       pos = original.find(key, pos + replacement.size()))
  {
    original.replace(pos, key.size(), replacement);
  }
  auto env = fs::TestEnvironment{};
  writeMap(env.dir() / "metadata.vmf", original);
  auto fixture = MapDocumentFixture{};
  auto& document = fixture.load(env.dir() / "metadata.vmf", config);
  auto& map = document.map();
  auto& node = brush(map);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  const auto faces = mdl::toHandles(node);
  if (kind == 2)
  {
    CHECK_FALSE(mdl::setSourceLightmapScale(map, faces, 8));
    CHECK(map.modificationCount() == 0);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  }
  else
  {
    REQUIRE(mdl::setSourceLightmapScale(map, faces, 8));
    const auto saved = map.vmfScene()->serialize(map.worldNode());
    CHECK(saved.find("\"lightmapscale\" \"8\"") != std::string::npos);
    auto parsed = mdl::VmfScene::read(saved, vm::bbox3d{8192});
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    map.redoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == saved);
  }
}

TEST_CASE(
  "Source lightmap painting is opt-in real-time atomic per stroke and cancellable")
{
  auto env = fs::TestEnvironment{};
  const auto original = mdl::test::displacementCreationFixture();
  writeMap(env.dir() / "paint.vmf", original);
  auto fixture = MapDocumentFixture{};
  auto& document = fixture.load(env.dir() / "paint.vmf", config);
  auto& map = document.map();
  auto tool = SourceLightmapBrushTool{document};
  auto& controller = static_cast<ToolController&>(tool);
  auto input = inputAt(map);
  CHECK_FALSE(controller.mouseClick(input));
  CHECK(map.selection().brushFaces.empty());
  document.setLightmapScale(64);
  document.setLightmapPainterActive(true);
  SECTION("drag changes two hovered faces immediately without selecting them")
  {
    auto drag = controller.acceptMouseDrag(input);
    REQUIRE(drag);
    CHECK(map.vmfScene()->serialize(map.worldNode()) != original);
    input = inputAt(map, true);
    REQUIRE(drag->update(input));
    drag->end(input);
    CHECK_FALSE(map.commandProcessor().isTransactionActive());
    auto count = 0;
    for (const auto& face : brush(map).brush().faces())
    {
      count += face.sourceLightmapScale() == 64 ? 1 : 0;
    }
    CHECK(count == 2);
    CHECK(map.selection().brushFaces.empty());
    const auto after = map.vmfScene()->serialize(map.worldNode());
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    map.redoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == after);
  }
  SECTION("cancel rolls back and Escape exits the wand")
  {
    auto drag = controller.acceptMouseDrag(input);
    REQUIRE(drag);
    drag->cancel();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    CHECK(map.modificationCount() == 0);
    CHECK(controller.cancel());
    CHECK_FALSE(document.lightmapPainterActive());
  }
  SECTION("turning the wand off cancels its active stroke immediately")
  {
    auto drag = controller.acceptMouseDrag(input);
    REQUIRE(drag);
    document.setLightmapPainterActive(false);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    CHECK_FALSE(drag->update(input));
    drag->end(input);
    CHECK_FALSE(map.commandProcessor().isTransactionActive());
  }
  SECTION("locked faces refuse without history")
  {
    brush(map).setLockState(mdl::LockState::Locked);
    CHECK(controller.mouseClick(input));
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    CHECK(map.modificationCount() == 0);
  }
  SECTION("nested empty cancellation waits for the child, even after tracker destruction")
  {
    auto drag = controller.acceptMouseDrag(input);
    REQUIRE(drag);
    const auto owner = map.commandProcessor().outerTransactionId();
    map.startTransaction("Temporary child", mdl::TransactionScope::LongRunning);
    drag->cancel();
    drag.reset();
    CHECK(map.commandProcessor().transactionDepth() == 2);
    CHECK(map.commandProcessor().outerTransactionId() == owner);
    map.commitTransaction();
    CHECK_FALSE(map.commandProcessor().isTransactionActive());
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  }
  SECTION("nested visibility commands safely cancel when their scope finishes")
  {
    auto drag = controller.acceptMouseDrag(input);
    REQUIRE(drag);
    mdl::hideNodes(map, {&brush(map)});
    CHECK_FALSE(map.commandProcessor().isTransactionActive());
    drag->end(input);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    CHECK(map.modificationCount() == 0);
  }
  SECTION("cached stale hits are ignored in favor of a fresh current-scene pick")
  {
    auto drag = controller.acceptMouseDrag(input);
    REQUIRE(drag);
    // Keep the cached top-face hit, but give the ray for a different side.
    auto sideInput = inputAt(map, true);
    sideInput.setPickResult(input.pickResult());
    REQUIRE(drag->update(sideInput));
    drag->end(sideInput);
    auto painted = 0;
    for (const auto& face : brush(map).brush().faces())
    {
      painted += face.sourceLightmapScale() == 64;
    }
    CHECK(painted == 2);
  }
  SECTION("a foreign transaction cannot be borrowed or cancelled")
  {
    map.startTransaction("Foreign", mdl::TransactionScope::LongRunning);
    const auto owner = map.commandProcessor().outerTransactionId();
    CHECK(controller.mouseClick(input));
    CHECK(map.commandProcessor().outerTransactionId() == owner);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    map.cancelTransaction();
  }
  SECTION("late trackers cannot touch a replacement document or its scope")
  {
    auto drag = controller.acceptMouseDrag(input);
    REQUIRE(drag);
    REQUIRE(document
              .load(
                config.environmentConfig,
                config.gameInfo,
                *config.mapFormat,
                vm::bbox3d{8192},
                env.dir() / "paint.vmf")
              .is_success());
    auto& fresh = document.map();
    CHECK_FALSE(document.lightmapPainterActive());
    fresh.startTransaction("New document", mdl::TransactionScope::LongRunning);
    const auto owner = fresh.commandProcessor().outerTransactionId();
    CHECK_FALSE(drag->update(input));
    drag->end(input);
    drag.reset();
    CHECK(fresh.commandProcessor().outerTransactionId() == owner);
    CHECK(fresh.vmfScene()->serialize(fresh.worldNode()) == original);
    fresh.cancelTransaction();
  }
}
TEST_CASE("Source displacement lightmap edits retain mesh bytes and support undo")
{
  auto env = fs::TestEnvironment{};
  const auto original = mdl::test::displacementBrushFixture(2);
  writeMap(env.dir() / "mesh.vmf", original);
  auto fixture = MapDocumentFixture{};
  auto& document = fixture.load(env.dir() / "mesh.vmf", config);
  auto& map = document.map();
  auto& node = brush(map);
  const auto top = node.brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(top);
  REQUIRE(mdl::setSourceLightmapScale(map, {{node, *top}}, 32));
  const auto edited = map.vmfScene()->serialize(map.worldNode());
  const auto syntax = mdl::VmfDocument::parse(original);
  auto found = false;
  for (const auto& entry : syntax.entries())
  {
    if (entry.isBlock() && syntax.tokenContents(entry.key) == "dispinfo")
    {
      found = true;
      CHECK(
        edited.find(original.substr(entry.key.offset, entry.end - entry.key.offset))
        != std::string::npos);
    }
  }
  REQUIRE(found);
  CHECK(edited.find("\"lightmapscale\" \"32\"") != std::string::npos);
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
}
} // namespace tb::ui

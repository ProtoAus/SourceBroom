/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "fs/TestEnvironment.h"
#include "mdl/BrushFace.h"
#include "mdl/BrushFaceHandle.h"
#include "mdl/BrushNode.h"
#include "mdl/CommandProcessor.h"
#include "mdl/Hit.h"
#include "mdl/HitAdapter.h"
#include "mdl/HitFilter.h"
#include "mdl/LayerNode.h"
#include "mdl/LockState.h"
#include "mdl/Map.h"
#include "mdl/MapFixture.h"
#include "mdl/Map_Brushes.h"
#include "mdl/Map_Picking.h"
#include "mdl/Map_Selection.h"
#include "mdl/PickResult.h"
#include "mdl/Selection.h"
#include "mdl/SourceDisplacement.h"
#include "mdl/SourceDisplacementFixture.h"
#include "mdl/TransactionScope.h"
#include "mdl/VisibilityState.h"
#include "mdl/VmfDocument.h"
#include "mdl/VmfScene.h"
#include "mdl/WorldNode.h"
#include "mdl/EditorContext.h"
#include "render/BrushRenderer.h"
#include "ui/GestureTracker.h"
#include "ui/InputState.h"
#include "ui/MapDocument.h"
#include "ui/MapDocumentFixture.h"
#include "ui/SourceDisplacementBrushTool.h"
#include "ui/ToolController.h"

#include <array>
#include <fstream>
#include <limits>
#include <optional>
#include <string>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

namespace tb::ui
{
namespace
{
const auto config = mdl::MapFixtureConfig{.mapFormat = mdl::MapFormat::SourceVMF};
void write(const std::filesystem::path& path, const std::string& text)
{
  auto stream = std::ofstream{path, std::ios::binary};
  stream.write(text.data(), std::streamsize(text.size()));
  REQUIRE(stream.good());
}
mdl::PickResult pickAt(mdl::Map& map, const double x, const double y)
{
  auto result = mdl::PickResult::byDistance();
  mdl::pick(map, vm::ray3d{{x, y, 1000}, {0, 0, -1}}, result);
  return result;
}
} // namespace

TEST_CASE("SourceDisplacementBrushTool lowers and levels the surface")
{
  auto env = fs::TestEnvironment{};
  const auto source = mdl::test::displacementBrushFixture(2);
  write(env.dir() / "level.vmf", source);
  auto fixture = MapDocumentFixture{};
  auto& document = fixture.load(env.dir() / "level.vmf", config);
  auto& map = document.map();
  auto* node =
    dynamic_cast<mdl::BrushNode*>(map.worldNode().defaultLayer()->children().front());
  REQUIRE(node);
  const auto face = node->brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(face);
  mdl::selectBrushFaces(map, {mdl::BrushFaceHandle{*node, *face}});
  const auto mesh = [&]() -> const mdl::SourceDisplacement& {
    return *node->brush().face(*face).sourceDisplacement();
  };
  const auto middle = mesh().size() / 2;
  const auto centre = [&] { return mesh().distance(middle, middle); };
  const auto beside = [&] { return mesh().distance(middle, middle + 1); };
  const auto corner = [&] { return mesh().distance(0, 0); };
  REQUIRE(centre() == 0);
  auto tool = SourceDisplacementBrushTool{document};
  auto& controller = static_cast<ToolController&>(tool);
  document.displacementBrush() = {24, 4};
  const auto click = [&](const bool shift) {
    auto input = InputState{32, 32};
    input.mouseDown(MouseButtons::Left);
    input.setModifierKeys(shift ? ModifierKeys::Shift : ModifierKeys::None);
    input.setPickResult(pickAt(map, 32, 32));
    REQUIRE(controller.mouseClick(input));
  };

  SECTION("Lower lowers, and Shift raises")
  {
    document.displacementBrush().mode = SourceDisplacementBrushMode::Lower;
    click(false);
    CHECK(centre() == -4);
    CHECK(*map.commandProcessor().undoCommandName() == "Lower Displacement");
    map.undoCommand();
    click(true);
    CHECK(centre() == 4);
    CHECK(*map.commandProcessor().undoCommandName() == "Raise Displacement");
  }

  SECTION("Set level moves toward the level by the strength and stops there")
  {
    document.displacementBrush().mode = SourceDisplacementBrushMode::Level;
    document.displacementBrush().level = 10;
    click(false);
    CHECK(centre() == 4);
    CHECK(beside() > 0);
    CHECK(beside() < 4); // Less at the side of the brush.
    click(false);
    CHECK(centre() == 8);
    click(false);
    CHECK(centre() == 10);
    // Vertices nearer the edge of the brush move less per dab and get there later.
    for (auto i = 0; i < 20 && beside() < 10; ++i)
    {
      click(false);
      CHECK(centre() == 10); // Never past the level.
    }
    REQUIRE(beside() == 10);
    const auto modifications = map.modificationCount();
    click(false); // Everything in reach is level: nothing to do, and no command.
    CHECK(map.modificationCount() == modifications);
    CHECK(corner() == 0); // Outside the brush.
    CHECK(*map.commandProcessor().undoCommandName() == "Level Displacement");

    // Down to a level below works the same way.
    document.displacementBrush().level = -2;
    click(false);
    CHECK(centre() == 6);
    CHECK(map.modificationCount() > modifications);
  }

  SECTION("Shift+Set level uses the height where the stroke starts")
  {
    document.displacementBrush().mode = SourceDisplacementBrushMode::Raise;
    click(false);
    click(false);
    click(false);
    REQUIRE(centre() == 12);
    const auto lowerBeside = beside();
    REQUIRE(lowerBeside < 12);
    document.displacementBrush().mode = SourceDisplacementBrushMode::Level;
    document.displacementBrush().level = -100; // Not used with Shift.
    click(true);
    CHECK(centre() == 12);
    CHECK(beside() > lowerBeside);
    CHECK(beside() <= 12);
    CHECK(corner() == 0);
  }
}

TEST_CASE("SourceDisplacementBrushTool positive Smooth flat commit has no history")
{
  const auto power = GENERATE(size_t{2}, size_t{4}, size_t{6});
  auto env = fs::TestEnvironment{};
  const auto source = mdl::test::displacementBrushFixture(power);
  write(env.dir() / "flat.vmf", source);
  auto fixture = MapDocumentFixture{};
  auto& document = fixture.load(env.dir() / "flat.vmf", config);
  auto& map = document.map();
  auto* node =
    dynamic_cast<mdl::BrushNode*>(map.worldNode().defaultLayer()->children().front());
  REQUIRE(node);
  const auto face = node->brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(face);
  mdl::selectBrushFaces(map, {mdl::BrushFaceHandle{*node, *face}});
  auto input = InputState{32, 32};
  input.mouseDown(MouseButtons::Left);
  input.setModifierKeys(ModifierKeys::CtrlCmd | ModifierKeys::Alt);
  input.setPickResult(pickAt(map, 32, 32));
  document.displacementBrush() = {24, 4};
  document.displacementBrush().mode = SourceDisplacementBrushMode::Smooth;
  document.displacementBrush().smoothStrength = 0.25;
  auto tool = SourceDisplacementBrushTool{document};
  auto& controller = static_cast<ToolController&>(tool);
  // Selection itself is undoable in this fixture. Retain that exact history
  // entry; a positive-strength no-op must not insert a Smooth command above it.
  REQUIRE(map.commandProcessor().canUndo());
  const auto selectionUndoName = *map.commandProcessor().undoCommandName();
  REQUIRE(controller.mouseClick(input));
  CHECK(map.modificationCount() == 0);
  REQUIRE(map.commandProcessor().canUndo());
  CHECK(*map.commandProcessor().undoCommandName() == selectionUndoName);
  auto drag = controller.acceptMouseDrag(input);
  REQUIRE(drag);
  input.mouseMove(48, 32, 16, 0);
  input.setPickResult(pickAt(map, 48, 32));
  REQUIRE(drag->update(input));
  drag->end(input);
  CHECK_FALSE(map.commandProcessor().isTransactionActive());
  REQUIRE(map.commandProcessor().canUndo());
  CHECK(*map.commandProcessor().undoCommandName() == selectionUndoName);
  CHECK(map.modificationCount() == 0);
  map.undoCommand();
  CHECK(map.selection().brushFaces.empty());
  CHECK(map.modificationCount() == 0);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
}

TEST_CASE(
  "SourceDisplacementBrushTool native click drag cancellation and target freshness")
{
  const auto power = GENERATE(size_t{2}, size_t{4}, size_t{6});
  const auto mode = GENERATE(
    SourceDisplacementBrushMode::Raise,
    SourceDisplacementBrushMode::Blend,
    SourceDisplacementBrushMode::Smooth);
  const auto alpha = mode == SourceDisplacementBrushMode::Blend;
  const auto smooth = mode == SourceDisplacementBrushMode::Smooth;
  auto env = fs::TestEnvironment{};
  const auto source = mdl::test::displacementBrushFixture(power, smooth);
  write(env.dir() / "brush.vmf", source);
  auto fixture = MapDocumentFixture{};
  auto& document = fixture.load(env.dir() / "brush.vmf", config);
  auto& map = document.map();
  map.setIsCommandCollationEnabled(true); // Fixture default differs from the application.
  REQUIRE(map.commandProcessor().isCollationEnabled());
  auto* node =
    dynamic_cast<mdl::BrushNode*>(map.worldNode().defaultLayer()->children().front());
  REQUIRE(node);
  const auto face = node->brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(face);
  mdl::selectBrushFaces(map, {mdl::BrushFaceHandle{*node, *face}});
  const auto original = *node->brush().face(*face).sourceDisplacement();
  const auto mesh = [&]() -> const mdl::SourceDisplacement& {
    return *node->brush().face(*face).sourceDisplacement();
  };
  auto input = InputState{32, 32};
  input.mouseDown(MouseButtons::Left);
  input.setModifierKeys(ModifierKeys::CtrlCmd | ModifierKeys::Alt);
  input.setPickResult(pickAt(map, 32, 32));
  auto tool = SourceDisplacementBrushTool{document};
  auto& controller = static_cast<ToolController&>(tool);
  // Painting is on while displacement faces are selected, and only then.
  mdl::deselectAll(map);
  CHECK_FALSE(controller.mouseClick(input));
  CHECK_FALSE(controller.acceptMouseDrag(input));
  mdl::selectBrushFaces(map, {mdl::BrushFaceHandle{*node, *face}});
  document.displacementBrush() = {24, 4};
  document.displacementBrush().mode = mode;
  document.displacementBrush().alphaAmount = 4;
  SECTION("click is one command and Shift reverses the captured native channel")
  {
    REQUIRE(controller.mouseClick(input));
    CHECK(
      (alpha ? mesh().alpha(mesh().size() / 2, mesh().size() / 2) - 128
             : mesh().distance(mesh().size() / 2, mesh().size() / 2))
      == (smooth ? 12 : 4));
    const auto saved = map.vmfScene()->serialize(map.worldNode());
    CHECK(saved != source);
    if (alpha)
    {
      auto expected = original;
      for (size_t row = 0; row < expected.size(); ++row)
      {
        for (size_t column = 0; column < expected.size(); ++column)
        {
          const auto distance = vm::length(
            original.positions()[row * expected.size() + column] - vm::vec3d{32, 32, 64});
          expected.setAlpha(
            row, column, 128 + (distance < 24 ? 4 * (1 - distance / 24) : 0));
        }
      }
      CHECK(
        saved == mdl::VmfDocument::parse(source).serialize(expected.editsFrom(original)));
    }
    CHECK(mesh().basePositions() == original.basePositions());
    if (alpha)
    {
      CHECK(mesh().positions() == original.positions());
      CHECK(mesh().normals() == original.normals());
      for (size_t row = 0; row < mesh().size(); ++row)
      {
        for (size_t column = 0; column < mesh().size(); ++column)
        {
          CHECK(mesh().distance(row, column) == original.distance(row, column));
        }
      }
    }
    else
    {
      CHECK(mesh().alphas() == original.alphas());
    }
    CHECK(mesh().offsets() == original.offsets());
    CHECK(mesh().indices() == original.indices());
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
    map.redoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == saved);
    map.undoCommand();
    input.setModifierKeys(
      ModifierKeys::CtrlCmd | ModifierKeys::Alt | ModifierKeys::Shift);
    input.setPickResult(pickAt(map, 32, 32));
    REQUIRE(controller.mouseClick(input));
    CHECK(
      (alpha ? mesh().alpha(mesh().size() / 2, mesh().size() / 2) - 128
             : mesh().distance(mesh().size() / 2, mesh().size() / 2))
      == (smooth ? 12 : -4));
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  }
  SECTION("drag repicks the fixed face, deduplicates synthetic events and commits once")
  {
    auto drag = controller.acceptMouseDrag(input);
    REQUIRE(drag);
    REQUIRE(map.commandProcessor().isTransactionActive());
    const auto first = mesh();
    input.setPickResult(pickAt(map, 32, 32));
    REQUIRE(drag->update(input));
    CHECK(mesh() == first); // Repicking raised geometry at the same pixel is not paint.
    input.mouseMove(48, 32, 16, 0);
    input.setPickResult(pickAt(map, 48, 32));
    REQUIRE(drag->update(input));
    const auto saved = map.vmfScene()->serialize(map.worldNode());
    CHECK(mesh() != first);
    input.mouseMove(100, 100, 52, 68);
    input.setPickResult(pickAt(map, 100, 100));
    REQUIRE(drag->update(input));
    CHECK(
      map.vmfScene()->serialize(map.worldNode())
      == saved); // Void does not expand targets.
    drag->end(input);
    CHECK_FALSE(map.commandProcessor().isTransactionActive());
    REQUIRE(map.saveAs(env.dir() / "painted.vmf").is_success());
    const auto reopened = mdl::VmfScene::read(saved, map.worldBounds());
    CHECK(reopened.serialize(reopened.world()) == saved);
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
    map.redoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == saved);
  }
  SECTION("rapid default-collation strokes have separate undo boundaries")
  {
    auto firstStroke = controller.acceptMouseDrag(input);
    REQUIRE(firstStroke);
    const auto firstDab = map.vmfScene()->serialize(map.worldNode());
    input.mouseMove(48, 32, 16, 0);
    input.setPickResult(pickAt(map, 48, 32));
    REQUIRE(firstStroke->update(input));
    const auto firstStrokeBytes = map.vmfScene()->serialize(map.worldNode());
    REQUIRE(firstStrokeBytes != firstDab);
    firstStroke->end(input);
    REQUIRE_FALSE(map.commandProcessor().isTransactionActive());
    // Both Blend->Blend and Raise->Blend run without a time delay or a
    // collation-policy override. The two-dab first stroke must still undo once.
    document.displacementBrush().mode =
      smooth ? SourceDisplacementBrushMode::Smooth : SourceDisplacementBrushMode::Blend;
    input.setPickResult(pickAt(map, 48, 32));
    REQUIRE(controller.mouseClick(input));
    const auto secondStrokeBytes = map.vmfScene()->serialize(map.worldNode());
    REQUIRE(secondStrokeBytes != firstStrokeBytes);
    document.displacementBrush().mode = SourceDisplacementBrushMode::Lower;
    input.setPickResult(pickAt(map, 48, 32));
    REQUIRE(controller.mouseClick(input));
    const auto thirdStrokeBytes = map.vmfScene()->serialize(map.worldNode());
    REQUIRE(thirdStrokeBytes != secondStrokeBytes);
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == secondStrokeBytes);
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == firstStrokeBytes);
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
    map.redoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == firstStrokeBytes);
    map.redoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == secondStrokeBytes);
    map.redoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == thirdStrokeBytes);
  }
  SECTION("stroke captures mode strength radius and initial subtract intent")
  {
    input.setModifierKeys(
      ModifierKeys::CtrlCmd | ModifierKeys::Alt | ModifierKeys::Shift);
    auto drag = controller.acceptMouseDrag(input);
    REQUIRE(drag);
    auto expected = original;
    const auto paint = [&](const vm::vec3d& point) {
      if (smooth)
        expected.smoothDistances(point, 24, 0.25);
      else if (alpha)
        expected.paintAlphas(point, 24, -4);
      else
        expected.paintDistances(point, 24, -4);
    };
    paint({32, 32, smooth ? 80.0 : 64.0});
    document.displacementBrush().mode =
      alpha ? SourceDisplacementBrushMode::Raise : SourceDisplacementBrushMode::Blend;
    document.displacementBrush().amount = 123;
    document.displacementBrush().alphaAmount = 200;
    document.displacementBrush().smoothStrength = 0.9;
    document.displacementBrush().radius = 100;
    document.displacementBrush().level = 99;
    input.setModifierKeys(ModifierKeys::CtrlCmd | ModifierKeys::Alt);
    input.mouseMove(48, 32, 16, 0);
    input.setPickResult(pickAt(map, 48, 32));
    const auto point = input.pickResult()
                         .first(mdl::HitFilters::type(mdl::BrushNode::BrushHitType))
                         .hitPoint();
    paint(point);
    REQUIRE(drag->update(input));
    CHECK(mesh() == expected);
    drag->end(input);
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  }
  SECTION("escape, ownership destruction and selection changes cancel the whole stroke")
  {
    auto drag = controller.acceptMouseDrag(input);
    REQUIRE(drag);
    REQUIRE(mesh() != original);
    SECTION("explicit cancellation")
    {
      drag->cancel();
    }
    SECTION("tracker destruction")
    {
      drag.reset();
    }
    SECTION("selection becomes stale")
    {
      mdl::deselectAll(map);
      CHECK_FALSE(drag->update(input));
      drag->end(input); // Dispatcher ends a false update: it still must not commit.
    }
    CHECK_FALSE(map.commandProcessor().isTransactionActive());
    CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
    CHECK(map.modificationCount() == 0);
  }
  SECTION("idle preconditions reject without touching an existing transaction")
  {
    document.displacementBrush().radius = std::numeric_limits<double>::quiet_NaN();
    CHECK(
      controller.mouseClick(input)); // Consume refused sculpt intent, not copy materials.
    CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
    document.displacementBrush().radius = 24;
    map.startTransaction("Existing interaction", mdl::TransactionScope::LongRunning);
    auto drag = controller.acceptMouseDrag(input);
    REQUIRE(drag);
    CHECK_FALSE(drag->update(input));
    drag->end(input);
    CHECK(map.commandProcessor().isTransactionActive());
    map.cancelTransaction();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  }
  SECTION("hidden or locked selected face refuses without history")
  {
    SECTION("hidden")
    {
      node->setVisibilityState(mdl::VisibilityState::Hidden);
    }
    SECTION("locked")
    {
      node->setLockState(mdl::LockState::Locked);
    }
    CHECK(controller.mouseClick(input));
    CHECK_FALSE(mdl::smoothSourceDisplacementDistances(map, {32, 32, 80}, 24, 0.25));
    CHECK_FALSE(map.commandProcessor().isTransactionActive());
    CHECK(map.modificationCount() == 0);
    CHECK(mesh() == original);
  }
  SECTION("reentrant presses cannot borrow an active stroke")
  {
    auto drag = controller.acceptMouseDrag(input);
    REQUIRE(drag);
    const auto owner = map.commandProcessor().outerTransactionId();
    const auto first = map.vmfScene()->serialize(map.worldNode());
    CHECK(controller.mouseClick(input));
    auto reentrant = controller.acceptMouseDrag(input);
    REQUIRE(reentrant);
    CHECK_FALSE(reentrant->update(input));
    reentrant->end(input);
    CHECK(map.commandProcessor().outerTransactionId() == owner);
    CHECK(map.commandProcessor().transactionDepth() == 1);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == first);
    drag->end(input);
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  }
  SECTION("nested foreign scope interrupts without cancelling its owner")
  {
    auto drag = controller.acceptMouseDrag(input);
    REQUIRE(drag);
    map.startTransaction("Foreign nested scope", mdl::TransactionScope::LongRunning);
    CHECK_FALSE(drag->update(input));
    drag->end(input);
    CHECK(map.commandProcessor().transactionDepth() == 2);
    map.cancelTransaction();
    map.cancelTransaction();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  }
  SECTION("Smooth invalid strength and admitted noops do not create commands")
  {
    if (smooth)
    {
      for (const auto strength :
           {0.0,
            -0.1,
            1.01,
            std::numeric_limits<double>::quiet_NaN(),
            std::numeric_limits<double>::infinity()})
      {
        document.displacementBrush().smoothStrength = strength;
        CHECK(controller.mouseClick(input));
        CHECK_FALSE(map.commandProcessor().isTransactionActive());
        CHECK(map.modificationCount() == 0);
        CHECK(mesh() == original);
      }
      CHECK(mdl::smoothSourceDisplacementDistances(map, {32, 32, 80}, 24, 0));
      CHECK(mdl::smoothSourceDisplacementDistances(map, {1000, 1000, 1000}, 1, 0.25));
      CHECK(map.modificationCount() == 0);
      CHECK(mesh() == original);
    }
  }
  SECTION("invalid mode and level refuse without commands")
  {
    document.displacementBrush().mode = static_cast<SourceDisplacementBrushMode>(99);
    CHECK(controller.mouseClick(input));
    CHECK_FALSE(map.commandProcessor().isTransactionActive());
    CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
    document.displacementBrush().mode = SourceDisplacementBrushMode::Level;
    for (const auto level : {1048577.0, std::numeric_limits<double>::infinity()})
    {
      document.displacementBrush().level = level;
      CHECK(controller.mouseClick(input));
      CHECK_FALSE(map.commandProcessor().isTransactionActive());
      CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
      CHECK(map.modificationCount() == 0);
    }
  }
  SECTION("external empty or nonempty scope replacement cannot be borrowed or cancelled")
  {
    const auto empty = GENERATE(false, true);
    if (empty)
    {
      document.displacementBrush().radius = 0.001;
      input.mouseMove(31.25f, 32, -0.75f, 0);
      input.setPickResult(pickAt(map, 31.25, 32));
    }
    auto drag = controller.acceptMouseDrag(input);
    REQUIRE(drag);
    REQUIRE(map.commandProcessor().isTransactionActive());
    map.cancelTransaction();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
    map.startTransaction("Replacement scope", mdl::TransactionScope::LongRunning);
    const auto owner = map.commandProcessor().outerTransactionId();
    CHECK_FALSE(drag->update(input));
    drag->end(input);
    drag.reset();
    CHECK(map.commandProcessor().outerTransactionId() == owner);
    CHECK(map.commandProcessor().transactionDepth() == 1);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
    map.cancelTransaction();
  }
  SECTION("model refusal rolls back all dabs without granting cached side authority")
  {
    auto drag = controller.acceptMouseDrag(input);
    REQUIRE(drag);
    const auto count = map.modificationCount();
    mdl::deselectAll(map); // The stroke ends with the displacement selection.
    CHECK_FALSE(drag->update(input));
    drag->end(input);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
    CHECK(map.modificationCount() <= count);
    mdl::selectBrushFaces(map, {mdl::BrushFaceHandle{*node, *face}});
    auto bad = node->brush();
    const auto valid = bad;
    bad.face(*face).setFilePosition(std::numeric_limits<size_t>::max(), 1);
    node->setBrush(bad);
    CHECK(controller.mouseClick(input));
    CHECK_FALSE(mdl::paintSourceDisplacementOffsets(map, {32, 32, 64}, 24, {2, -3, 4}));
    CHECK_FALSE(mdl::smoothSourceDisplacementDistances(map, {32, 32, 64}, 24, 0));
    CHECK(mesh() == original);
    CHECK(map.modificationCount() == 0);
    node->setBrush(valid);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  }
  SECTION("a late old tracker cannot act on or cancel a later document scope")
  {
    auto drag = controller.acceptMouseDrag(input);
    REQUIRE(drag);
    map.cancelTransaction();
    const auto generation = document.mapGeneration();
    for (auto i = 0; i < 2; ++i)
    {
      REQUIRE(document
                .load(
                  config.environmentConfig,
                  config.gameInfo,
                  *config.mapFormat,
                  vm::bbox3d{8192},
                  env.dir() / "brush.vmf")
                .is_success());
    }
    CHECK(document.mapGeneration() > generation);
    auto& fresh = document.map();
    auto* newNode =
      dynamic_cast<mdl::BrushNode*>(fresh.worldNode().defaultLayer()->children().front());
    REQUIRE(newNode);
    mdl::selectBrushFaces(fresh, {mdl::BrushFaceHandle{*newNode, *face}});
    fresh.startTransaction(
      "New document interaction", mdl::TransactionScope::LongRunning);
    const auto scope = fresh.commandProcessor().outerTransactionId();
    CHECK_FALSE(drag->update(input)); // The old pick result also contains dead pointers.
    drag->end(input);
    drag.reset();
    CHECK(fresh.commandProcessor().outerTransactionId() == scope);
    CHECK(fresh.commandProcessor().transactionDepth() == 1);
    CHECK(fresh.vmfScene()->serialize(fresh.worldNode()) == source);
    fresh.cancelTransaction();
  }
  SECTION("document replacement clears old queued authority")
  {
    REQUIRE(document
              .load(
                config.environmentConfig,
                config.gameInfo,
                *config.mapFormat,
                vm::bbox3d{8192},
                env.dir() / "brush.vmf",
                true)
              .is_success());
    auto& preview = document.map();
    auto* reloaded = dynamic_cast<mdl::BrushNode*>(
      preview.worldNode().defaultLayer()->children().front());
    REQUIRE(reloaded);
    mdl::selectBrushFaces(preview, {mdl::BrushFaceHandle{*reloaded, *face}});
    // Selected displacements of a read-only preview are not painted.
    input.setPickResult(pickAt(preview, 32, 32));
    CHECK(controller.mouseClick(input));
    CHECK(preview.vmfScene()->serialize(preview.worldNode()) == source);
  }
}
TEST_CASE(
  "SourceDisplacementBrushTool blend and smooth refuse incomplete rows without native "
  "repair")
{
  const auto missing = GENERATE(false, true);
  const auto mode =
    GENERATE(SourceDisplacementBrushMode::Blend, SourceDisplacementBrushMode::Smooth);
  const auto smooth = mode == SourceDisplacementBrushMode::Smooth;
  const auto table = smooth ? "distances {" : "alphas {";
  auto source = mdl::test::displacementBrushFixture();
  if (missing)
  {
    const auto begin = source.find(table);
    const auto end = source.find("}", begin);
    REQUIRE(begin != std::string::npos);
    REQUIRE(end != std::string::npos);
    source.erase(begin, end + 1 - begin);
  }
  else
  {
    const auto row = source.find("row0", source.find(table));
    REQUIRE(row != std::string::npos);
    source.erase(row, source.find('\n', row) + 1 - row);
  }
  auto env = fs::TestEnvironment{};
  write(env.dir() / "brush.vmf", source);
  auto fixture = MapDocumentFixture{};
  auto& document = fixture.load(env.dir() / "brush.vmf", config);
  auto& map = document.map();
  auto* node =
    dynamic_cast<mdl::BrushNode*>(map.worldNode().defaultLayer()->children().front());
  REQUIRE(node);
  const auto face = node->brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(face);
  mdl::selectBrushFaces(map, {mdl::BrushFaceHandle{*node, *face}});
  CHECK(node->brush().face(*face).sourceDisplacement()->canEditDistances() == !smooth);
  if (smooth)
  {
    CHECK_FALSE(mdl::smoothSourceDisplacementDistances(map, {32, 32, 64}, 24, 0.25));
  }
  else
  {
    REQUIRE_FALSE(node->brush().face(*face).sourceDisplacement()->canPaintAlphas());
    CHECK_FALSE(mdl::paintSourceDisplacementAlphas(map, {32, 32, 64}, 24, 16));
  }
  CHECK(map.modificationCount() == 0);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  document.displacementBrush() = {24, 4, mode, 16};
  auto input = InputState{32, 32};
  input.mouseDown(MouseButtons::Left);
  input.setModifierKeys(ModifierKeys::CtrlCmd | ModifierKeys::Alt);
  input.setPickResult(pickAt(map, 32, 32));
  auto tool = SourceDisplacementBrushTool{document};
  CHECK(static_cast<ToolController&>(tool).mouseClick(input));
  CHECK_FALSE(map.commandProcessor().isTransactionActive());
  CHECK(map.modificationCount() == 0);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  if (smooth)
    CHECK(mdl::paintSourceDisplacementAlphas(map, {32, 32, 64}, 24, 4));
  else
    CHECK(mdl::paintSourceDisplacementDistances(map, {32, 32, 64}, 24, 4));
  CHECK(map.vmfScene()->serialize(map.worldNode()) != source);
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
}

namespace
{
// The single-brush fixture plus a copy shifted 64 units along X (new ids), so the two
// top displacements share the edge x = 64.
std::string twoDisplacementFixture()
{
  const auto single = mdl::test::displacementBrushFixture();
  const auto begin = single.find("solid {");
  REQUIRE(begin != std::string::npos);
  const auto first = single.substr(begin, single.size() - 2 - begin);
  auto second = first;
  const auto replace = [&](const std::string& from, const std::string& to) {
    const auto at = second.find(from);
    REQUIRE(at != std::string::npos);
    second.replace(at, from.size(), to);
  };
  replace("solid { id 2", "solid { id 20");
  for (size_t id = 3; id <= 8; ++id)
  {
    replace("side { id " + std::to_string(id) + " ", "side { id " + std::to_string(id + 20) + " ");
  }
  replace("(0 0 0) (0 64 0) (0 0 64)", "(64 0 0) (64 64 0) (64 0 64)");
  replace("(64 0 0) (64 0 64) (64 64 0)", "(128 0 0) (128 0 64) (128 64 0)");
  replace("(0 0 0) (0 0 64) (64 0 0)", "(64 0 0) (64 0 64) (128 0 0)");
  replace("(0 64 0) (64 64 0) (0 64 64)", "(64 64 0) (128 64 0) (64 64 64)");
  replace("(0 0 0) (64 0 0) (0 64 0)", "(64 0 0) (128 0 0) (64 64 0)");
  replace("(0 0 64) (0 64 64) (64 0 64)", "(64 0 64) (64 64 64) (128 0 64)");
  replace("startposition \"[0 0 64]\"", "startposition \"[64 0 64]\"");
  return single.substr(0, begin) + first + second + "}\n";
}
double distanceAt(const mdl::SourceDisplacement& mesh, const vm::vec3d& position)
{
  for (size_t i = 0; i < mesh.positions().size(); ++i)
  {
    if (vm::length(mesh.basePositions()[i] - position) < 0.001)
    {
      return mesh.distance(i / mesh.size(), i % mesh.size());
    }
  }
  FAIL("no displacement vertex at the requested position");
  return 0;
}
} // namespace

TEST_CASE("SourceDisplacementBrushTool paint mode paints every selected displacement")
{
  auto env = fs::TestEnvironment{};
  const auto source = twoDisplacementFixture();
  write(env.dir() / "pair.vmf", source);
  auto fixture = MapDocumentFixture{};
  auto& document = fixture.load(env.dir() / "pair.vmf", config);
  auto& map = document.map();
  const auto& children = map.worldNode().defaultLayer()->children();
  REQUIRE(children.size() == 2);
  auto faces = std::vector<mdl::BrushFaceHandle>{};
  for (auto* child : children)
  {
    auto* node = dynamic_cast<mdl::BrushNode*>(child);
    REQUIRE(node);
    const auto top = node->brush().findFace(vm::vec3d{0, 0, 1});
    REQUIRE(top);
    REQUIRE(node->brush().face(*top).sourceDisplacement());
    faces.emplace_back(*node, *top);
  }
  mdl::selectBrushFaces(map, faces);
  const auto mesh = [&](const size_t i) -> const mdl::SourceDisplacement& {
    return *faces[i].face().sourceDisplacement();
  };

  // A plain click on the shared edge, which is a vertex of both meshes.
  auto input = InputState{64, 32};
  input.mouseDown(MouseButtons::Left);
  input.setModifierKeys(ModifierKeys::None);
  input.setPickResult(pickAt(map, 64, 32));
  auto tool = SourceDisplacementBrushTool{document};
  auto& controller = static_cast<ToolController&>(tool);
  // With displacement faces selected, a plain click paints; nothing to switch on.
  document.displacementBrush() = {24, 4};
  REQUIRE(controller.mouseClick(input));
  CHECK(distanceAt(mesh(0), {64, 32, 64}) == 4);
  CHECK(distanceAt(mesh(1), {64, 32, 64}) == 4);
  CHECK(distanceAt(mesh(0), {48, 32, 64}) == Catch::Approx(4.0 * (1.0 - 16.0 / 24.0)));
  CHECK(distanceAt(mesh(1), {80, 32, 64}) == Catch::Approx(4.0 * (1.0 - 16.0 / 24.0)));
  CHECK(distanceAt(mesh(0), {32, 32, 64}) == 0); // Outside the radius.
  const auto saved = map.vmfScene()->serialize(map.worldNode());
  CHECK(saved != source);
  map.undoCommand(); // One step restores both meshes.
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  map.redoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == saved);
  map.undoCommand();

  // Shift lowers; plain clicks away from the selected displacements fall through.
  input.setModifierKeys(ModifierKeys::Shift);
  REQUIRE(controller.mouseClick(input));
  CHECK(distanceAt(mesh(1), {64, 32, 64}) == -4);
  map.undoCommand();
  input.setModifierKeys(ModifierKeys::None);
  input.setPickResult(pickAt(map, 500, 500));
  CHECK_FALSE(controller.mouseClick(input));
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);

  // A non-displacement face in the selection disables the brush entirely.
  const auto side = faces[0].node().brush().findFace(vm::vec3d{-1, 0, 0});
  REQUIRE(side);
  mdl::selectBrushFaces(map, {faces[0], mdl::BrushFaceHandle{faces[0].node(), *side}});
  input.setPickResult(pickAt(map, 64, 32));
  CHECK_FALSE(controller.mouseClick(input));
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
}

TEST_CASE("Displacement brush sides are hidden from rendering like in game")
{
  struct VisibilityProbe : render::BrushRenderer::DefaultFilter
  {
    explicit VisibilityProbe(const mdl::EditorContext& context)
      : DefaultFilter{context}
    {
    }
    using DefaultFilter::visible;
    RenderSettings markFaces(const mdl::BrushNode&) const override
    {
      return renderNothing();
    }
  };
  auto env = fs::TestEnvironment{};
  write(env.dir() / "brush.vmf", mdl::test::displacementBrushFixture());
  auto fixture = MapDocumentFixture{};
  auto& map = fixture.load(env.dir() / "brush.vmf", config).map();
  auto* node =
    dynamic_cast<mdl::BrushNode*>(map.worldNode().defaultLayer()->children().front());
  REQUIRE(node);
  const auto& brush = node->brush();
  const auto top = brush.findFace(vm::vec3d{0, 0, 1});
  const auto side = brush.findFace(vm::vec3d{-1, 0, 0});
  REQUIRE(top);
  REQUIRE(side);
  auto& context = map.editorContext();
  const auto probe = VisibilityProbe{context};
  context.setShowDisplacementBrushSides(false);
  CHECK(probe.visible(*node, brush.face(*top)));
  CHECK_FALSE(probe.visible(*node, brush.face(*side)));
  CHECK(context.visible(*node, brush.face(*side))); // Still selectable.
  context.setShowDisplacementBrushSides(true);
  CHECK(probe.visible(*node, brush.face(*side)));
}

TEST_CASE("Hidden displacement brush sides do not shield the surface from the cursor")
{
  auto env = fs::TestEnvironment{};
  write(env.dir() / "valley.vmf", mdl::test::displacementBrushFixture());
  auto fixture = MapDocumentFixture{};
  auto& map = fixture.load(env.dir() / "valley.vmf", config).map();
  auto* node =
    dynamic_cast<mdl::BrushNode*>(map.worldNode().defaultLayer()->children().front());
  REQUIRE(node);
  const auto top = node->brush().findFace(vm::vec3d{0, 0, 1});
  const auto side = node->brush().findFace(vm::vec3d{-1, 0, 0});
  REQUIRE(top);
  REQUIRE(side);
  // A valley: the surface dips inside the brush box, behind its side wall.
  mdl::selectBrushFaces(map, {mdl::BrushFaceHandle{*node, *top}});
  REQUIRE(mdl::setSourceDisplacementDistance(map, 2, 2, -40));
  mdl::deselectAll(map);
  const auto pickedFace = [&](const vm::ray3d& ray) -> std::optional<size_t> {
    auto result = mdl::PickResult::byDistance();
    mdl::pick(map, ray, result);
    const auto& hit = result.first(mdl::HitFilters::type(mdl::BrushNode::BrushHitType));
    const auto handle = mdl::hitToFaceHandle(hit);
    return handle ? std::optional{handle->faceIndex()} : std::nullopt;
  };
  // From the side at z=48 the ray crosses the wall at x=0, then the valley slope.
  const auto throughWall = vm::ray3d{{-64, 32, 48}, {1, 0, 0}};
  // Below the valley floor (z=24) it only ever meets the wall.
  const auto underSurface = vm::ray3d{{-64, 32, 8}, {1, 0, 0}};
  auto& context = map.editorContext();

  context.setShowDisplacementBrushSides(true);
  CHECK(pickedFace(throughWall) == *side);
  CHECK(pickedFace(underSurface) == *side);

  context.setShowDisplacementBrushSides(false);
  CHECK(pickedFace(throughWall) == *top);
  // A pick that misses the surface still selects the brush by its side.
  CHECK(pickedFace(underSurface) == *side);

  // A selected brush draws all its sides, and they are picked like any face.
  mdl::selectNodes(map, {node});
  CHECK(pickedFace(throughWall) == *side);
  mdl::deselectAll(map);
  // So is a selected side of an unselected brush.
  mdl::selectBrushFaces(map, {mdl::BrushFaceHandle{*node, *side}});
  CHECK(pickedFace(throughWall) == *side);
}

TEST_CASE("SourceDisplacementBrushTool paints Hammer's unset normals and double clicks")
{
  auto env = fs::TestEnvironment{};
  // "0 0 0" normals at distance 0, as Hammer writes for vertices it never moved.
  auto source = mdl::test::displacementBrushFixture(2);
  for (auto at = source.find("0 0 1 "); at != std::string::npos;
       at = source.find("0 0 1 ", at))
  {
    source.replace(at, 6, "0 0 0 ");
  }
  write(env.dir() / "hammer.vmf", source);
  auto fixture = MapDocumentFixture{};
  auto& document = fixture.load(env.dir() / "hammer.vmf", config);
  auto& map = document.map();
  auto* node =
    dynamic_cast<mdl::BrushNode*>(map.worldNode().defaultLayer()->children().front());
  REQUIRE(node);
  const auto face = node->brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(face);
  const auto selection = std::vector{mdl::BrushFaceHandle{*node, *face}};
  mdl::selectBrushFaces(map, selection);
  const auto center = [&] {
    return node->brush().face(*face).sourceDisplacement()->positions()[12];
  };
  REQUIRE(center() == vm::vec3d{32, 32, 64});
  REQUIRE_FALSE(node->brush().face(*face).sourceDisplacement()->canEditDistances());

  document.displacementBrush() = {20, 8};
  auto tool = SourceDisplacementBrushTool{document};
  auto& controller = static_cast<ToolController&>(tool);
  auto input = InputState{32, 32};
  input.mouseDown(MouseButtons::Left);
  input.setPickResult(pickAt(map, 32, 32));

  REQUIRE(controller.mouseClick(input));
  CHECK(center() == vm::vec3d{32, 32, 72});
  CHECK(map.selection().brushFaces == selection);

  // The second of two quick dabs is a double click. It paints too, and must not reach
  // the selection tool, which would select the whole layer instead.
  input.setPickResult(pickAt(map, 32, 32));
  REQUIRE(controller.mouseDoubleClick(input));
  CHECK(center() == vm::vec3d{32, 32, 80});
  CHECK(map.selection().brushFaces == selection);
  CHECK(map.selection().nodes.empty());

  // The touched samples now carry the face normal; the rest are untouched bytes.
  const auto saved = map.vmfScene()->serialize(map.worldNode());
  // (Radius 20 reaches the centre and its four neighbours, 16 units away.)
  CHECK(saved.find("row1 \"0 0 0 0 0 0 0 0 1 0 0 0 0 0 0 \"") != std::string::npos);
  CHECK(saved.find("row2 \"0 0 0 0 0 1 0 0 1 0 0 1 0 0 0 \"") != std::string::npos);
  CHECK(saved.find("row0 \"0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 \"") != std::string::npos);
  auto reopened = mdl::VmfScene::read(saved, vm::bbox3d{8192});
  auto* reopenedNode =
    dynamic_cast<mdl::BrushNode*>(reopened.world().defaultLayer()->children().front());
  REQUIRE(reopenedNode);
  const auto reopenedFace = reopenedNode->brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(reopenedFace);
  CHECK(
    reopenedNode->brush().face(*reopenedFace).sourceDisplacement()->positions()
    == node->brush().face(*face).sourceDisplacement()->positions());

  // Each dab is its own undo step, back to the original bytes.
  map.undoCommand();
  CHECK(center() == vm::vec3d{32, 32, 72});
  map.undoCommand();
  CHECK(center() == vm::vec3d{32, 32, 64});
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);

  // Outside the selected surface a double click is left to the other tools.
  input.setPickResult(pickAt(map, 1000, 1000));
  CHECK_FALSE(controller.mouseDoubleClick(input));
}
TEST_CASE("SourceDisplacementBrushTool keeps an edge that selected faces share closed")
{
  // The top and a side of one box, both displacements. Each sample moves along its own
  // normal, so the common edge used to tear open under Raise.
  // Both as Hammer leaves untouched terrain: "0 0 0" normals at distance 0.
  const auto planes = std::array<std::string, 6>{
    "(0 0 0) (0 64 0) (0 0 64)",
    "(64 0 0) (64 0 64) (64 64 0)",
    "(0 0 0) (0 0 64) (64 0 0)",
    "(0 64 0) (64 64 0) (0 64 64)",
    "(0 0 0) (64 0 0) (0 64 0)",
    "(0 0 64) (0 64 64) (64 0 64)"};
  auto text = std::string{"world { id 1 classname worldspawn\nsolid { id 2\n"};
  for (size_t face = 0; face < planes.size(); ++face)
  {
    text += "side { id " + std::to_string(face + 3) + " plane \"" + planes[face]
            + "\" material \"synthetic/missing\" uaxis \"[1 0 0 0] 1\""
              " vaxis \"[0 -1 0 0] 1\" rotation 0\n";
    if (face == 1 || face == 5)
    {
      text += std::string{"dispinfo { power 2 startposition \""}
              + (face == 1 ? "[64 0 0]" : "[0 0 64]") + "\"\n";
      for (const auto& [name, sample] :
           {std::pair{"normals", "0 0 0 "}, std::pair{"distances", "0 "}})
      {
        text += std::string{name} + " {\n";
        for (size_t row = 0; row < 5; ++row)
        {
          text += "row" + std::to_string(row) + " \"";
          for (size_t column = 0; column < 5; ++column)
          {
            text += sample;
          }
          text += "\"\n";
        }
        text += "}\n";
      }
      text += "}\n";
    }
    text += "}\n";
  }
  text += "}\n}\n";
  auto env = fs::TestEnvironment{};
  write(env.dir() / "box.vmf", text);
  auto fixture = MapDocumentFixture{};
  auto& document = fixture.load(env.dir() / "box.vmf", config);
  auto& map = document.map();
  auto* node =
    dynamic_cast<mdl::BrushNode*>(map.worldNode().defaultLayer()->children().front());
  REQUIRE(node);
  const auto top = node->brush().findFace(vm::vec3d{0, 0, 1});
  const auto side = node->brush().findFace(vm::vec3d{1, 0, 0});
  REQUIRE(top);
  REQUIRE(side);
  REQUIRE(node->brush().face(*top).sourceDisplacement());
  REQUIRE(node->brush().face(*side).sourceDisplacement());
  mdl::selectBrushFaces(
    map, {mdl::BrushFaceHandle{*node, *top}, mdl::BrushFaceHandle{*node, *side}});
  const auto created = map.vmfScene()->serialize(map.worldNode());
  const auto mesh = [&](const size_t face) -> const mdl::SourceDisplacement& {
    return *node->brush().face(face).sourceDisplacement();
  };
  // Samples of both meshes on the edge x=64, z=64, paired by their rest position.
  const auto edge = [&] {
    auto pairs = std::vector<std::pair<vm::vec3d, vm::vec3d>>{};
    for (size_t i = 0; i < mesh(*top).positions().size(); ++i)
    {
      const auto& rest = mesh(*top).basePositions()[i];
      if (rest.x() != 64 || rest.z() != 64)
      {
        continue;
      }
      for (size_t j = 0; j < mesh(*side).positions().size(); ++j)
      {
        if (mesh(*side).basePositions()[j] == rest)
        {
          pairs.emplace_back(mesh(*top).positions()[i], mesh(*side).positions()[j]);
        }
      }
    }
    return pairs;
  };
  REQUIRE(edge().size() == 5);

  document.displacementBrush() = {24, 8};
  auto tool = SourceDisplacementBrushTool{document};
  auto& controller = static_cast<ToolController&>(tool);
  auto input = InputState{60, 32};
  input.mouseDown(MouseButtons::Left);
  input.setPickResult(pickAt(map, 60, 32));
  auto drag = controller.acceptMouseDrag(input);
  REQUIRE(drag);
  // A modifier pressed during the drag does not end the stroke.
  input.setModifierKeys(ModifierKeys::CtrlCmd);
  input.mouseMove(60, 16, 0, -16);
  input.setPickResult(pickAt(map, 60, 16));
  REQUIRE(drag->update(input));
  input.setModifierKeys(ModifierKeys::None);
  drag->end(input);
  CHECK_FALSE(map.commandProcessor().isTransactionActive());

  auto moved = size_t{0};
  const auto bisector = vm::normalize(vm::vec3d{1, 0, 1});
  for (const auto& [onTop, onSide] : edge())
  {
    CHECK(vm::is_equal(onTop, onSide, 1e-9));
    const auto delta = onTop - vm::vec3d{64, onTop.y(), 64};
    if (vm::length(delta) > 1e-9)
    {
      ++moved;
      // Along the mean of the two face normals, outwards.
      CHECK(vm::is_equal(vm::normalize(delta), bisector, 1e-9));
    }
  }
  CHECK(moved >= 3);
  // Samples that only one face owns still move along that face's normal.
  const auto& topMesh = mesh(*top);
  for (size_t i = 0; i < topMesh.positions().size(); ++i)
  {
    if (topMesh.basePositions()[i].x() != 64)
    {
      CHECK(topMesh.positions()[i].x() == topMesh.basePositions()[i].x());
      CHECK(topMesh.positions()[i].y() == topMesh.basePositions()[i].y());
    }
  }

  // The directions the edge took are saved and read back.
  const auto saved = map.vmfScene()->serialize(map.worldNode());
  auto reopened = mdl::VmfScene::read(saved, vm::bbox3d{8192});
  auto* reopenedNode =
    dynamic_cast<mdl::BrushNode*>(reopened.world().defaultLayer()->children().front());
  REQUIRE(reopenedNode);
  for (const auto face : {*top, *side})
  {
    const auto normal = node->brush().face(face).boundary().normal;
    const auto reopenedFace = reopenedNode->brush().findFace(normal);
    REQUIRE(reopenedFace);
    const auto& expected = mesh(face).positions();
    const auto& actual =
      reopenedNode->brush().face(*reopenedFace).sourceDisplacement()->positions();
    REQUIRE(actual.size() == expected.size());
    for (size_t i = 0; i < expected.size(); ++i)
    {
      CHECK(vm::is_equal(actual[i], expected[i], 1e-6));
    }
  }

  // One undo step for the whole stroke.
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == created);
}

TEST_CASE("SourceDisplacementBrushTool keeps what a stroke painted before a refused dab")
{
  auto env = fs::TestEnvironment{};
  const auto source = mdl::test::displacementBrushFixture(2);
  write(env.dir() / "tall.vmf", source);
  auto fixture = MapDocumentFixture{};
  auto& document = fixture.load(env.dir() / "tall.vmf", config);
  auto& map = document.map();
  auto* node =
    dynamic_cast<mdl::BrushNode*>(map.worldNode().defaultLayer()->children().front());
  REQUIRE(node);
  const auto face = node->brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(face);
  mdl::selectBrushFaces(map, {mdl::BrushFaceHandle{*node, *face}});
  const auto center = [&] {
    return node->brush().face(*face).sourceDisplacement()->positions()[12];
  };
  // One dab nearly reaches the top of the world; a second one there would leave it.
  const auto amount = (map.worldBounds().max.z() - 64) * 0.75;
  document.displacementBrush() = {20, amount};
  auto tool = SourceDisplacementBrushTool{document};
  auto& controller = static_cast<ToolController&>(tool);
  auto input = InputState{32, 32};
  input.mouseDown(MouseButtons::Left);
  input.setPickResult(pickAt(map, 32, 32));
  auto drag = controller.acceptMouseDrag(input);
  REQUIRE(drag);
  const auto raised = center();
  REQUIRE(raised.z() == 64 + amount);
  const auto afterFirst = map.vmfScene()->serialize(map.worldNode());

  input.mouseMove(36, 32, 4, 0);
  input.setPickResult(pickAt(map, 36, 32));
  CHECK(drag->update(input)); // Refused by the model, skipped by the stroke.
  CHECK(center() == raised);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == afterFirst);
  drag->end(input);
  CHECK_FALSE(map.commandProcessor().isTransactionActive());
  CHECK(center() == raised);
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);

  // A stroke whose first dab is refused paints nothing and leaves no history.
  document.displacementBrush() = {20, map.worldBounds().max.z() * 4};
  input = InputState{32, 32};
  input.mouseDown(MouseButtons::Left);
  input.setPickResult(pickAt(map, 32, 32));
  const auto undoName = map.commandProcessor().undoCommandName();
  auto refused = controller.acceptMouseDrag(input);
  REQUIRE(refused);
  CHECK_FALSE(refused->update(input));
  refused->end(input);
  CHECK_FALSE(map.commandProcessor().isTransactionActive());
  CHECK(map.commandProcessor().undoCommandName() == undoName);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
}

} // namespace tb::ui

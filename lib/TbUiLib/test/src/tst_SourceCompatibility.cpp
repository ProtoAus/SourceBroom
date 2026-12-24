/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <QPlainTextEdit>
#include <QPushButton>

#include "fs/TestEnvironment.h"
#include "mdl/LayerNode.h"
#include "mdl/Map.h"
#include "mdl/Map_Entities.h"
#include "mdl/Map_Selection.h"
#include "mdl/SourceDisplacementFixture.h"
#include "mdl/TransactionScope.h"
#include "mdl/VmfScene.h"
#include "ui/MapDocument.h"
#include "ui/MapDocumentFixture.h"
#include "ui/SourceCompatibility.h"

#include <catch2/catch_test_macros.hpp>

namespace tb::ui
{
TEST_CASE("SourceCompatibility checks live native data only on request", "[vmf]")
{
  auto env = fs::TestEnvironment{};
  auto source = mdl::test::displacementCreationFixture();
  source.insert(source.find("side {") + 6, "customScalar 123 ");
  source += R"(
entity { id 10 classname info_target targetname end }
hidden { entity { id 11 classname info_teleport_destination targetname END } }
entity { id 12 classname trigger_teleport target end }
entity { id 13 classname trigger_teleport target "<b>missing</b>" }
entity { id 14 classname info_target customBlock { note kept } }
entity { id 15 classname trigger_teleport target "!activator" }
)";
  env.createFile("check.vmf", source);
  auto fixture = MapDocumentFixture{};
  auto& document =
    fixture.load(env.dir() / "check.vmf", {.mapFormat = mdl::MapFormat::SourceVMF});
  auto& map = document.map();
  auto widget = SourceCompatibility{document};
  auto* run = widget.findChild<QPushButton*>();
  auto* results = widget.findChild<QPlainTextEdit*>();
  REQUIRE(run);
  REQUIRE(results);
  CHECK(results->isReadOnly());
  CHECK(results->toPlainText().isEmpty());
  CHECK(widget.minimumSizeHint().width() <= 300);
  run->click();
  const auto report = results->toPlainText();
  CHECK(report.contains("unknown entity attachment"));
  CHECK(report.contains("solid #2: opaque"));
  CHECK(report.contains("info_target #14: opaque"));
  CHECK(report.contains("customBlock"));
  CHECK(report.contains("trigger_teleport #12: ambiguous"));
  CHECK(report.contains("no targetname matches <b>missing</b>"));
  CHECK_FALSE(report.contains("trigger_teleport #15"));
  CHECK(map.modificationCount() == 0);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);

  mdl::selectNodes(map, {map.worldNode().defaultLayer()->children().at(1)});
  REQUIRE(mdl::setEntityProperty(map, "targetname", "<b>missing</b>"));
  CHECK(results->toPlainText().isEmpty());
  run->click();
  CHECK(results->toPlainText().contains("0 teleport issues"));
  map.undoCommand();
  CHECK(results->toPlainText().isEmpty());
  map.startTransaction("In progress", mdl::TransactionScope::LongRunning);
  run->click();
  CHECK(results->toPlainText().contains("Finish the current edit"));
  map.cancelTransaction();
  run->click();
  CHECK(results->toPlainText() == report);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  REQUIRE(document.reload().is_success());
  CHECK(results->toPlainText().isEmpty());
}

TEST_CASE("SourceCompatibility reports read-only VMF omissions and IDs", "[vmf]")
{
  auto env = fs::TestEnvironment{};
  const auto source = std::string{R"(world { id 1 classname worldspawn }
entity { id 3 classname trigger_teleport target dest }
entity { id 3 classname trigger_once targetname dest solid { id 17 } }
)"};
  env.createFile("preview.vmf", source);
  auto fixture = MapDocumentFixture{};
  auto& document = fixture.load(
    env.dir() / "preview.vmf",
    {.mapFormat = mdl::MapFormat::SourceVMF, .readOnlyVmfPreview = true});
  auto widget = SourceCompatibility{document};
  auto* run = widget.findChild<QPushButton*>();
  auto* results = widget.findChild<QPlainTextEdit*>();
  REQUIRE(run);
  REQUIRE(results);
  run->click();
  const auto report = results->toPlainText();
  CHECK(report.contains("Read-only preview"));
  CHECK(report.contains("Duplicate native ID"));
  CHECK(report.contains("(solid #17): Native solid not projected"));
  CHECK(report.contains("(entity #3): Brush entity not projected"));
  CHECK(report.contains("0 teleport issues"));
  const auto& map = document.map();
  CHECK(map.modificationCount() == 0);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
}
} // namespace tb::ui

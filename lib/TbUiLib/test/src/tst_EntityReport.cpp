/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTableView>
#include <QTest>

#include "../../../TbMdlLib/test/src/SourceModelFixture.h"
#include "fs/TestEnvironment.h"
#include "gl/GlManager.h"
#include "gl/PerspectiveCamera.h"
#include "mdl/EntityModel.h"
#include "mdl/EntityModelManager.h"
#include "mdl/EnvironmentConfig.h"
#include "mdl/GameConfigFixture.h"
#include "mdl/LayerNode.h"
#include "mdl/Map.h"
#include "mdl/Map_Entities.h"
#include "mdl/Map_Nodes.h"
#include "mdl/Map_Selection.h"
#include "mdl/SourceDisplacementFixture.h"
#include "mdl/TransactionScope.h"
#include "mdl/VmfScene.h"
#include "mdl/WorldNode.h"
#include "ui/AppControllerFixture.h"
#include "ui/EntityReport.h"
#include "ui/MapDocument.h"
#include "ui/MapWindow.h"
#include "ui/SourceModelPreview.h"
#include "ui/SwitchableMapViewContainer.h"

#include "kd/result.h"

#include <catch2/catch_test_macros.hpp>

namespace tb::ui
{
TEST_CASE(
  "Entity Report browses live VMF instances without changing native data", "[vmf]")
{
  auto env = fs::TestEnvironment{};
  const auto model = mdl::test::SyntheticProp{};
  env.createDirectory("assets/models/props");
  env.createFile("assets/models/props/test.mdl", model.mdl);
  env.createFile("assets/models/props/test.vvd", model.vvd);
  env.createFile("assets/models/props/test.dx90.vtx", model.vtx);
  const auto brush = mdl::test::displacementCreationFixture();
  const auto source = std::string{R"(world { id 1 classname worldspawn }
entity { id 3 classname info_target targetname marker origin "0 32 128" }
entity { id 10 classname prop_dynamic targetname marker origin "768 256 0"
model models/props/test.mdl custom "Keep this" connections {
OnUser1 "gate,Enable,,0,-1" OnUser1 "gate,Disable,,1,-1" } }
hidden { entity { id 12 classname logic_relay targetname gate } }
entity { id 14 classname trigger_multiple targetname entry
)"} + brush.substr(brush.find("solid {"));
  env.createFile("entities.vmf", source);
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto environment = app.environmentConfig();
  environment.defaultAssetFolderPaths.push_back(env.dir());
  auto loaded = MapDocument::loadDocument(
    environment,
    mdl::QuakeGameInfo,
    mdl::MapFormat::SourceVMF,
    vm::bbox3d{8192},
    env.dir() / "entities.vmf",
    app.taskManager(),
    app.glManager().resourceManager());
  REQUIRE(loaded.is_success());
  auto window = MapWindow{app, std::move(loaded) | kdl::value()};
  auto& map = window.document().map();
  const auto& children = map.worldNode().defaultLayer()->children();
  REQUIRE(children.size() == 4);
  auto* marker = children[0];
  auto* prop = children[1];
  auto* trigger = children[3];
  mdl::selectNodes(map, {marker});
  const auto original = map.vmfScene()->serialize(map.worldNode());
  auto* action = window.findAction("Menu/View/Entity Report...");
  REQUIRE(action);
  REQUIRE(action->isEnabled());
  action->trigger();
  REQUIRE(window.findChild<EntityReport*>());
  auto* open = window.findChild<QPushButton*>("openEntityReport");
  REQUIRE(open);
  REQUIRE_FALSE(open->isHidden());
  open->click();
  REQUIRE(window.findChildren<EntityReport*>().size() == 1);
  auto* report = window.findChild<EntityReport*>();
  auto* table = report->findChild<QTableView*>();
  auto* search = report->findChild<QLineEdit*>();
  auto* filter = report->findChild<QComboBox*>();
  auto* details = report->findChild<QPlainTextEdit*>();
  auto* goTo = report->findChild<QPushButton*>("entityReportGoTo");
  auto* select = report->findChild<QPushButton*>("entityReportSelect");
  auto* preview = report->findChild<SourceModelPreview*>();
  REQUIRE(table);
  REQUIRE(search);
  REQUIRE(filter);
  REQUIRE(details);
  REQUIRE(goTo);
  REQUIRE(select);
  REQUIRE(preview);
  const auto rows = [&] { return table->model()->rowCount(); };
  const auto cell = [&](int column) {
    return table->currentIndex().siblingAtColumn(column).data().toString();
  };
  REQUIRE(rows() == 5);
  CHECK(cell(3) == "3");
  CHECK(details->isReadOnly());

  SECTION("search across duplicate names, model, custom keys and repeated outputs")
  {
    search->setText("#3");
    REQUIRE(rows() == 1);
    CHECK(cell(3) == "3");
    search->setText("MARKER");
    REQUIRE(rows() == 2);
    table->sortByColumn(3, Qt::DescendingOrder);
    CHECK(table->model()->index(0, 3).data().toString() == "10");
    search->setText("test.mdl CUSTOM keep");
    REQUIRE(rows() == 1);
    CHECK(cell(3) == "10");
    CHECK(details->toPlainText().count("OnUser1") == 2);
    REQUIRE(preview->isVisible());
    const auto* asset = map.entityModelManager().model("models/props/test.mdl");
    REQUIRE(asset);
    const_cast<mdl::EntityModelDataResource&>(asset->dataResource()).loadSync();
    REQUIRE(preview->ready());
    if (qEnvironmentVariableIsSet("SOURCEBROOM_PROP_RENDER_CONTROL"))
    {
      REQUIRE(
        QTest::qWaitFor(
          [&] {
            const auto image = preview->grabFramebuffer();
            if (image.isNull())
            {
              return false;
            }
            // Exclude focus borders. A valid GL context alone is not a painted model.
            const auto background = image.pixel(5, 5);
            auto painted = 0;
            for (int y = 6; y < image.height() - 6; ++y)
            {
              for (int x = 6; x < image.width() - 6; ++x)
              {
                if (image.pixel(x, y) != background && ++painted > 20)
                {
                  return true;
                }
              }
            }
            return false;
          },
          5000));
    }
    search->setText("gate");
    CHECK(rows() == 2);
    filter->setCurrentText("With outputs");
    CHECK(rows() == 1);
    CHECK(cell(3) == "10");
    filter->setCurrentText("Hidden");
    CHECK(rows() == 1);
    CHECK(cell(3) == "12");
    CHECK_FALSE(select->isEnabled());
    CHECK_FALSE(preview->isVisible());
    search->setText("absent");
    CHECK(rows() == 0);
    CHECK_FALSE(goTo->isEnabled());
    CHECK_FALSE(select->isEnabled());
    CHECK(map.selection().nodes == std::vector<mdl::Node*>{marker});
  }

  SECTION("world properties and a mixed hidden selection cannot replace the selection")
  {
    search->setText("worldspawn");
    REQUIRE(rows() == 1);
    CHECK_FALSE(goTo->isEnabled());
    CHECK_FALSE(select->isEnabled());
    search->setText("gate");
    table->selectAll();
    CHECK_FALSE(select->isEnabled());
    CHECK(map.selection().nodes == std::vector<mdl::Node*>{marker});
  }

  SECTION("camera frames the inspected entity without disturbing the map selection")
  {
    auto* views = window.findChild<SwitchableMapViewContainer*>();
    REQUIRE(views);
    const auto& camera = views->perspectiveCamera();
    const auto before = camera.position();
    search->setText("prop_dynamic");
    REQUIRE(goTo->isEnabled());
    goTo->click();
    REQUIRE(QTest::qWaitFor([&] { return camera.position() != before; }));
    REQUIRE(QTest::qWaitFor([&] {
      const auto toTarget = vm::normalize(vm::vec3f{768, 256, 0} - camera.position());
      return vm::dot(toTarget, camera.direction()) > 0.9999f;
    }));
    auto* follow = report->findChild<QCheckBox*>();
    REQUIRE(follow);
    follow->setChecked(true);
    search->clear();
    table->selectRow(0);
    REQUIRE(cell(3) == "3");
    REQUIRE(QTest::qWaitFor([&] {
      const auto toMarker = vm::normalize(vm::vec3f{0, 32, 128} - camera.position());
      return vm::dot(toMarker, camera.direction()) > 0.9999f;
    }));
    CHECK(map.selection().nodes == std::vector<mdl::Node*>{marker});
  }

  SECTION("brush selection uses child solids and selection undo restores the old set")
  {
    filter->setCurrentText("Brush entities");
    REQUIRE(rows() == 1);
    CHECK(cell(4) == "32 32 32");
    REQUIRE(select->isEnabled());
    select->click();
    CHECK(map.selection().nodes == trigger->children());
    map.undoCommand();
    CHECK(map.selection().nodes == std::vector<mdl::Node*>{marker});
    filter->setCurrentText("Selected in map");
    CHECK(rows() == 1);
    CHECK(cell(3) == "3");
    mdl::deselectAll(map);
    mdl::selectNodes(map, {prop});
    REQUIRE(QTest::qWaitFor([&] { return cell(3) == "10"; }));
  }

  SECTION("multi-select is explicit and never bypasses a running edit")
  {
    search->setText("marker");
    table->selectAll();
    map.startTransaction("Unrelated edit", mdl::TransactionScope::LongRunning);
    select->click();
    CHECK(map.selection().nodes == std::vector<mdl::Node*>{marker});
    map.cancelTransaction();
    select->click();
    CHECK(map.selection().nodes == std::vector<mdl::Node*>{marker, prop});
    REQUIRE(QTest::qWaitFor([&] { return select->isEnabled(); }));
    CHECK(table->selectionModel()->selectedRows().size() == 2);
  }

  SECTION("live edits and deletion invalidate actions and undo restores matching rows")
  {
    search->setText("info_target");
    REQUIRE(mdl::setEntityProperty(map, "targetname", "renamed"));
    REQUIRE(QTest::qWaitFor([&] { return cell(1) == "renamed"; }));
    map.undoCommand();
    REQUIRE(QTest::qWaitFor([&] { return cell(1) == "marker"; }));
    REQUIRE(mdl::removeSelectedNodes(map));
    CHECK_FALSE(select->isEnabled());
    CHECK_FALSE(goTo->isEnabled());
    REQUIRE(QTest::qWaitFor([&] { return rows() == 0; }));
    map.undoCommand();
    REQUIRE(QTest::qWaitFor([&] { return rows() == 1; }));
    CHECK(cell(3) == "3");
  }
  CHECK(map.modificationCount() == 0);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
}

TEST_CASE("Entity Report retains unprojected VMF brushes as read-only metadata", "[vmf]")
{
  auto env = fs::TestEnvironment{};
  const auto source = std::string{R"(world { id 1 classname worldspawn }
entity { id 3 classname info_target targetname marker origin "0 32 128" }
entity { id 3 classname trigger_once targetname missing solid { id 10 } }
)"};
  env.createFile("preview.vmf", source);
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto loaded = MapDocument::loadDocument(
    app.environmentConfig(),
    mdl::QuakeGameInfo,
    mdl::MapFormat::SourceVMF,
    vm::bbox3d{8192},
    env.dir() / "preview.vmf",
    app.taskManager(),
    app.glManager().resourceManager(),
    true);
  REQUIRE(loaded.is_success());
  auto window = MapWindow{app, std::move(loaded) | kdl::value()};
  auto& map = window.document().map();
  REQUIRE(map.isReadOnlyVmfPreview());
  REQUIRE(map.worldNode().defaultLayer()->childCount() == 1);
  REQUIRE(map.vmfScene()->unprojectedEntities().size() == 1);
  CHECK_FALSE(map.vmfScene()->unprojectedEntities().front().entity.pointEntity());
  auto* action = window.findAction("Menu/View/Entity Report...");
  REQUIRE(action);
  REQUIRE(action->isEnabled());
  action->trigger();
  auto* report = window.findChild<EntityReport*>();
  REQUIRE(report);
  auto* table = report->findChild<QTableView*>();
  auto* search = report->findChild<QLineEdit*>();
  auto* goTo = report->findChild<QPushButton*>("entityReportGoTo");
  auto* select = report->findChild<QPushButton*>("entityReportSelect");
  REQUIRE(table);
  REQUIRE(search);
  REQUIRE(goTo);
  REQUIRE(select);
  CHECK(table->model()->rowCount() == 3);
  search->setText("missing");
  REQUIRE(table->model()->rowCount() == 1);
  CHECK(table->currentIndex().data().toString() == "trigger_once");
  CHECK(table->model()->index(0, 4).data().toString().isEmpty());
  CHECK_FALSE(goTo->isEnabled());
  CHECK_FALSE(select->isEnabled());
  search->setText("marker");
  CHECK(goTo->isEnabled());
  CHECK_FALSE(select->isEnabled());
  CHECK(map.modificationCount() == 0);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  // Replacing the document must not retain a usable selection from the old scene.
  REQUIRE(window.document().reload().is_success());
  CHECK_FALSE(report->isVisible());
  CHECK_FALSE(goTo->isEnabled());
  CHECK_FALSE(select->isEnabled());
  window.showEntityReport();
  CHECK(goTo->isEnabled());
  CHECK_FALSE(select->isEnabled());
}
} // namespace tb::ui

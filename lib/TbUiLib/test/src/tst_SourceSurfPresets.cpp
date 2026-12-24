/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>

#include "fs/TestEnvironment.h"
#include "gl/GlManager.h"
#include "mdl/BrushNode.h"
#include "mdl/EntityNode.h"
#include "mdl/GameConfigFixture.h"
#include "mdl/LayerNode.h"
#include "mdl/Map.h"
#include "mdl/Map_Selection.h"
#include "mdl/SourceDisplacementFixture.h"
#include "mdl/VmfScene.h"
#include "ui/AppController.h"
#include "ui/AppControllerFixture.h"
#include "ui/MapDocument.h"
#include "ui/SourceSurfPresets.h"

#include <catch2/catch_test_macros.hpp>

namespace tb::ui
{
TEST_CASE(
  "SourceSurfPresets inspector creates a pair in one click and accepts stage coordinates")
{
  auto env = fs::TestEnvironment{};
  const auto original = mdl::test::displacementCreationFixture();
  env.createFile("inspector.vmf", original);
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto document = MapDocument::loadDocument(
                    app.environmentConfig(),
                    mdl::QuakeGameInfo,
                    mdl::MapFormat::SourceVMF,
                    vm::bbox3d{8192},
                    env.dir() / "inspector.vmf",
                    app.taskManager(),
                    app.glManager().resourceManager())
                  | kdl::value();
  auto& map = document->map();
  auto panel = SourceSurfPresets{*document};
  panel.setAttribute(Qt::WA_DontShowOnScreen);
  panel.resize(300, 240);
  panel.show();
  auto* create = panel.findChild<QPushButton*>("sourceSurfCreate");
  auto* preset = panel.findChild<QComboBox*>("sourceSurfPreset");
  auto* position = panel.findChild<QLineEdit*>("sourceSurfExit");
  auto* status = panel.findChild<QLabel*>("sourceSurfStatus");
  REQUIRE(create);
  REQUIRE(preset);
  REQUIRE(position);
  REQUIRE(status);
  CHECK_FALSE(create->isEnabled());
  auto* brush =
    dynamic_cast<mdl::BrushNode*>(map.worldNode().defaultLayer()->children().front());
  REQUIRE(brush);
  mdl::selectNodes(map, {brush});
  REQUIRE(create->isEnabled());
  CHECK(panel.minimumSizeHint().width() <= 300);
  create->click();
  REQUIRE(map.selection().entities.size() == 1);
  CHECK(
    map.selection().entities.front()->entity().hasProperty("targetname", "surf_exit_1"));
  CHECK(status->text().contains("surf_exit_1"));
  CHECK_FALSE(create->isEnabled());
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  REQUIRE(create->isEnabled());
  preset->setCurrentText("Stage teleport");
  position->setText("1 2 3 extra");
  create->click();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  position->setText("-120 128.25 96");
  create->click();
  REQUIRE(map.selection().entities.size() == 1);
  const auto& exit = map.selection().entities.front()->entity();
  CHECK(exit.hasProperty("targetname", "surf_stage_1"));
  CHECK(exit.origin() == vm::vec3d{-120, 128.25, 96});
  CHECK(
    dynamic_cast<mdl::EntityNode&>(*brush->parent())
      .entity()
      .hasProperty("target", "surf_stage_1"));
}
} // namespace tb::ui

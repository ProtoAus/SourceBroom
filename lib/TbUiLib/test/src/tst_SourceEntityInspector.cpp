/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <QApplication>
#include <QAbstractItemView>
#include <QScreen>
#include <QComboBox>
#include <QHeaderView>
#include <QPushButton>
#include <QScopeGuard>
#include <QSettings>
#include <QTableWidget>
#include <QTest>

#include "fs/TestEnvironment.h"
#include "gl/GlManager.h"
#include "mdl/EntityDefinitionManager.h"
#include "mdl/EntityNode.h"
#include "mdl/EnvironmentConfig.h"
#include "mdl/GameConfigFixture.h"
#include "mdl/LayerNode.h"
#include "mdl/Map.h"
#include "mdl/Map_Selection.h"
#include "mdl/PropertyDefinition.h"
#include "mdl/VmfScene.h"
#include "mdl/WorldNode.h"
#include "ui/AppControllerFixture.h"
#include "ui/EntityInspector.h"
#include "ui/MapDocument.h"

#include <cmath>
#include <memory>

#include <catch2/catch_test_macros.hpp>

namespace tb::ui
{
TEST_CASE(
  "Source output editor stretches columns and offers destination-aware editable choices")
{
  auto env = fs::TestEnvironment{};
  const auto previous = QSettings::defaultFormat();
  const auto restore = qScopeGuard([&] { QSettings::setDefaultFormat(previous); });
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(
    QSettings::IniFormat,
    QSettings::UserScope,
    QString::fromStdString(env.dir().string()));
  const auto original = std::string{R"(world { id 1 classname worldspawn }
entity { id 2 classname trigger_once targetname sender connections {
OnStartTouch "door,Enable,,0.000,01"
} }
entity { id 3 classname func_door targetname door }
)"};
  env.createFile("outputs.vmf", original);
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto environment = app.environmentConfig();
  environment.defaultAssetFolderPaths.push_back(env.dir());
  auto document = MapDocument::loadDocument(
                    environment,
                    mdl::QuakeGameInfo,
                    mdl::MapFormat::SourceVMF,
                    vm::bbox3d{8192},
                    env.dir() / "outputs.vmf",
                    app.taskManager(),
                    app.glManager().resourceManager())
                  | kdl::value();
  auto& map = document->map();
  map.setIsCommandCollationEnabled(false);
  using namespace mdl::PropertyValueTypes;
  map.entityDefinitionManager().setDefinitions(
    {mdl::EntityDefinition{
       .name = "trigger_once",
       .propertyDefinitions =
         {{"OnStartTouch", Output{IOParameterType::Void}, "An entity entered"},
          {"OnEndTouch", Output{IOParameterType::Void}, "An entity left"},
          {"EmitterOnly", Input{IOParameterType::Void}, "Not an input of the door"}},
       .pointEntityDefinition = mdl::PointEntityDefinition{.bounds = vm::bbox3d{8}}},
     mdl::EntityDefinition{
       .name = "func_door",
       .propertyDefinitions =
         {{"Enable", Input{IOParameterType::Boolean}, "Enable the door"},
          {"Open", Input{IOParameterType::Void}, "Open the door"},
          {"EnableDoorWithANameMuchLongerThanTheTableColumn",
           Input{IOParameterType::Void},
           "Wide popup control"}},

       .pointEntityDefinition = mdl::PointEntityDefinition{.bounds = vm::bbox3d{8}}}});
  map.entityDefinitionsDidChangeNotifier();
  auto* emitter =
    dynamic_cast<mdl::EntityNode*>(map.worldNode().defaultLayer()->children().front());
  REQUIRE(emitter);
  mdl::selectNodes(map, {emitter});
  auto inspector = EntityInspector{app, *document};
  inspector.resize(1200, 700);
  inspector.setAttribute(Qt::WA_DontShowOnScreen);
  inspector.show();
  auto* table = inspector.findChild<QTableWidget*>("sourceOutputs");
  REQUIRE(table);
  REQUIRE(table->rowCount() == 1);
  REQUIRE_FALSE(inspector.findChild<QPushButton*>("sourceBrowseProps"));
  QApplication::processEvents();
  CHECK(std::abs(table->horizontalHeader()->length() - table->viewport()->width()) <= 1);
  auto descriptions = QStringList{};
  for (auto col = 0; col < 7; ++col)
  {
    CHECK(table->horizontalHeader()->sectionResizeMode(col) == QHeaderView::Stretch);
    const auto tooltip = table->horizontalHeaderItem(col)->toolTip();
    CHECK_FALSE(tooltip.isEmpty());
    CHECK(table->item(0, col)->toolTip() == tooltip);
    descriptions.push_back(tooltip);
  }
  descriptions.removeDuplicates();
  CHECK(descriptions.size() == 7);
  const auto editor = [&](const int column) {
    const auto index = table->model()->index(0, column);
    auto* delegate = table->itemDelegateForIndex(index);
    auto widget = std::unique_ptr<QWidget>{delegate->createEditor(&inspector, {}, index)};
    delegate->setEditorData(widget.get(), index);
    REQUIRE(qobject_cast<QComboBox*>(widget.get()));
    return widget;
  };
  {
    auto event = editor(0);
    auto* combo = qobject_cast<QComboBox*>(event.get());
    CHECK(combo->findText("OnStartTouch") >= 0);
    CHECK(combo->findText("OnEndTouch") >= 0);
    CHECK(combo->findText("EmitterOnly") < 0);
    CHECK(combo->isEditable());
  }
  {
    auto target = editor(1);
    auto* combo = qobject_cast<QComboBox*>(target.get());
    CHECK(combo->findText("door") >= 0);
    CHECK(combo->findText("!activator") >= 0);
    CHECK(combo->isEditable());
  }
  {
    auto input = editor(2);
    auto* combo = qobject_cast<QComboBox*>(input.get());
    CHECK(combo->findText("Enable") >= 0);
    CHECK(combo->findText("Open") >= 0);
    CHECK(combo->findText("EmitterOnly") < 0);
    const auto longName = QString{"EnableDoorWithANameMuchLongerThanTheTableColumn"};
    REQUIRE(combo->findText(longName) >= 0);
    const auto columnWidth = table->columnWidth(2);
    combo->resize(48, 26);
    combo->show();
    combo->showPopup();
    QApplication::processEvents();
    CHECK(combo->view()->textElideMode() == Qt::ElideNone);
    CHECK(
      combo->view()->viewport()->width()
      >= combo->fontMetrics().horizontalAdvance(longName));
    CHECK(combo->view()->window()->width() > combo->width() + 100);
    const auto available = combo->screen()->availableGeometry();
    CHECK(combo->view()->window()->geometry().left() >= available.left());
    CHECK(combo->view()->window()->geometry().right() <= available.right());
    CHECK(table->columnWidth(2) == columnWidth);
    combo->hidePopup();
  }
  {
    auto delimiter = editor(6);
    auto* combo = qobject_cast<QComboBox*>(delimiter.get());
    CHECK(combo->findText(",") >= 0);
    CHECK(combo->findText("ESC") >= 0);
    CHECK_FALSE(combo->isEditable());
  }
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  auto parameter = editor(3);
  auto* combo = qobject_cast<QComboBox*>(parameter.get());
  CHECK(combo->findText("0") >= 0);
  CHECK(combo->findText("1") >= 0);
  combo->setEditText("1");
  const auto index = table->model()->index(0, 3);
  table->itemDelegateForIndex(index)->setModelData(combo, table->model(), index);
  REQUIRE(emitter->entity().sourceConnections().size() == 1);
  CHECK(emitter->entity().sourceConnections().front().value == "door,Enable,1,0.000,01");
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  CHECK(map.modificationCount() == 0);
}
} // namespace tb::ui

/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QHeaderView>
#include <QMenu>
#include <QPushButton>
#include <QScopeGuard>
#include <QScreen>
#include <QScrollBar>
#include <QSettings>
#include <QTableWidget>
#include <QTest>

#include "TestEnvironment.h"
#include "fs/TestEnvironment.h"
#include "gl/GlManager.h"
#include "mdl/EntityDefinitionManager.h"
#include "mdl/EntityLinkManager.h"
#include "mdl/EntityNode.h"
#include "mdl/EnvironmentConfig.h"
#include "mdl/GameConfigFixture.h"
#include "mdl/LayerNode.h"
#include "mdl/Map.h"
#include "mdl/Map_Brushes.h"
#include "mdl/Map_Entities.h"
#include "mdl/Map_Nodes.h"
#include "mdl/Map_Selection.h"
#include "mdl/PropertyDefinition.h"
#include "mdl/Validator.h"
#include "mdl/VmfScene.h"
#include "mdl/WorldNode.h"
#include "ui/AppControllerFixture.h"
#include "ui/EntityInspector.h"
#include "ui/EntityPropertyGrid.h"
#include "ui/EntityPropertyModel.h"
#include "ui/MapDocument.h"
#include "ui/MapDocumentFixture.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <utility>
#include <vector>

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
  const auto original = std::string{
    "world { id 1 classname worldspawn }\n"
    "entity { id 2 classname trigger_once targetname sender connections {\n"
    "\"OnStartTouch\" \"door,Enable,,0.000,01\"\n"
    "\"OnStartTouch\" \"door\033Open\033x,y\0330.25\033-1\"\n"
    "} }\n"
    "entity { id 3 classname func_door targetname door }\n"};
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
  auto* toggle = inspector.findChild<QCheckBox*>("showSourceOutputs");
  REQUIRE(toggle);
  CHECK(toggle->isVisible());
  CHECK_FALSE(toggle->isChecked());
  CHECK_FALSE(table->isVisible());
  CHECK(table->rowCount() == 0);
  toggle->click();
  REQUIRE(table->isVisible());
  REQUIRE(table->rowCount() == 2);
  CHECK(table->item(1, 3)->text() == "x,y");
  CHECK(table->item(1, 6)->text() == "ESC");
  toggle->click();
  CHECK_FALSE(table->isVisible());
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  CHECK(map.modificationCount() == 0);
  toggle->click();
  REQUIRE(table->rowCount() == 2);
  REQUIRE_FALSE(inspector.findChild<QPushButton*>("sourceBrowseProps"));
  // The header can already fit the old viewport while the splitter still has a
  // queued resize. Give both rows room, then wait for the actual viewport to
  // catch up so a late vertical scrollbar can't change the popup's baseline.
  const auto rowsHeight = table->rowHeight(0) + table->rowHeight(1);
  table->setMinimumHeight(
    rowsHeight + table->horizontalHeader()->height() + 2 * table->frameWidth() + 16);
  REQUIRE(QTest::qWaitFor([&] {
    return table->viewport()->height() >= rowsHeight
           && !table->verticalScrollBar()->isVisible()
           && std::abs(table->horizontalHeader()->length() - table->viewport()->width())
                <= 1;
  }));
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
  REQUIRE(emitter->entity().sourceConnections().size() == 2);
  CHECK(emitter->entity().sourceConnections().front().value == "door,Enable,1,0.000,01");
  toggle->click();
  auto edited = original;
  const auto oldValue = std::string{"door,Enable,,0.000,01"};
  edited.replace(edited.find(oldValue), oldValue.size(), "door,Enable,1,0.000,01");
  CHECK(map.vmfScene()->serialize(map.worldNode()) == edited);
  map.undoCommand();
  CHECK_FALSE(table->isVisible());
  toggle->click();
  REQUIRE(table->rowCount() == 2);
  CHECK(table->item(0, 3)->text().isEmpty());
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  CHECK(map.modificationCount() == 0);
}

namespace
{
mdl::MapFixtureConfig sourceFallbackConfig()
{
  auto config = mdl::MapFixtureConfig{.mapFormat = mdl::MapFormat::SourceVMF};
  config.gameInfo.gameConfig.entityConfig.defFilePaths = {
    getFixtureRoot() / "games/Source-common/source.fgd"};
  return config;
}
} // namespace

TEST_CASE("Source inspector offers reversible sky edits without adding default keys")
{
  auto env = fs::TestEnvironment{};
  const auto source =
    std::string{"world { id 1 classname worldspawn future_block { skyname nested } }\n"};
  env.createFile("sky.vmf", source);
  auto fixture = MapDocumentFixture{};
  auto& document = fixture.load(env.dir() / "sky.vmf", sourceFallbackConfig());
  auto& map = document.map();
  auto model = EntityPropertyModel{document};
  model.updateFromMap();
  REQUIRE_FALSE(model.showDefaultRows());
  const auto sky = model.rowIndexForPropertyKey("skyname");
  REQUIRE(sky >= 0);
  CHECK_FALSE(model.canRemove(sky));
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  REQUIRE(model.setData(
    model.index(sky, EntityPropertyModel::ColumnValue), "surf_sky", Qt::EditRole));
  model.updateFromMap();
  CHECK(model.canRemove(model.rowIndexForPropertyKey("skyname")));
  CHECK(map.worldNode().entity().hasProperty("skyname", "surf_sky"));
  REQUIRE(mdl::removeEntityProperty(map, "skyname"));
  model.updateFromMap();
  CHECK(model.rowIndexForPropertyKey("skyname") >= 0);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
}

TEST_CASE("Source inspector wires a brush teleport with the shipped fallback FGD")
{
  auto env = fs::TestEnvironment{};
  env.createFile(
    "start.vmf",
    "world { id 1 classname worldspawn }\n"
    "entity { id 2 classname info_teleport_destination targetname stage2 "
    "origin \"64 0 0\" }\n"
    "entity { id 3 classname custom_point targetname custom_exit origin \"0 0 0\" }\n"
    "entity { id 4 classname info_target targetname stage2 origin \"64 64 0\" }\n"
    "entity { id 5 classname info_target targetname \"\" origin \"128 0 0\" }\n");
  auto fixture = MapDocumentFixture{};
  auto& document = fixture.load(env.dir() / "start.vmf", sourceFallbackConfig());
  auto& map = document.map();
  const auto* teleport = map.entityDefinitionManager().definition("trigger_teleport");
  REQUIRE(teleport);
  REQUIRE(mdl::getType(*teleport) == mdl::EntityDefinitionType::Brush);
  const auto* dest = dynamic_cast<const mdl::EntityNode*>(
    map.worldNode().defaultLayer()->children().front());
  REQUIRE(dest);
  REQUIRE(dest->entity().hasProperty("targetname", "stage2"));
  const auto* custom = dynamic_cast<const mdl::EntityNode*>(
    map.worldNode().defaultLayer()->children().at(1));
  REQUIRE(custom);
  REQUIRE_FALSE(custom->entity().definition());
  REQUIRE(
    mdl::createBrush(
      map,
      {{0, 0, 0},
       {64, 0, 0},
       {0, 64, 0},
       {64, 64, 0},
       {0, 0, 64},
       {64, 0, 64},
       {0, 64, 64},
       {64, 64, 64}}));
  auto* trigger = mdl::createBrushEntity(map, *teleport);
  REQUIRE(trigger);
  const auto unconfigured = map.vmfScene()->serialize(map.worldNode());
  auto model = EntityPropertyModel{document};
  model.updateFromMap();
  for (const auto* key :
       {"target", "landmark", "spawnflags", "filtername", "StartDisabled"})
  {
    REQUIRE(model.rowIndexForPropertyKey(key) >= 0);
  }
  CHECK(model.rowIndexForPropertyKey("OnStartTouch") == -1);
  CHECK(model.rowIndexForPropertyKey("speed") == -1);
  const auto target =
    model.index(model.rowIndexForPropertyKey("target"), EntityPropertyModel::ColumnValue);
  const auto choices = model.getCompletions(target);
  CHECK(choices.count("stage2") == 1);
  CHECK(choices.contains("custom_exit"));
  CHECK_FALSE(choices.contains(""));
  CHECK(map.vmfScene()->serialize(map.worldNode()) == unconfigured);
  SECTION("unknown destination classes still resolve; empty names never link")
  {
    REQUIRE(model.setData(target, "custom_exit", Qt::EditRole));
    CHECK(map.entityLinkManager().hasLink(*trigger, *custom, "target", "targetname"));
    REQUIRE(mdl::setEntityProperty(map, "target", ""));
    CHECK(map.entityLinkManager().linksFrom(*trigger, "target").empty());
    CHECK_FALSE(map.entityLinkManager().hasMissingTarget(*trigger, "target"));
    REQUIRE(mdl::setEntityProperty(map, "target", "missing_exit"));
    CHECK(map.entityLinkManager().hasMissingTarget(*trigger, "target"));
  }
  SECTION("save, reopen and undo/redo a configured player trigger")
  {
    REQUIRE(model.setData(target, "stage2", Qt::EditRole));
    CHECK(map.entityLinkManager().hasLink(*trigger, *dest, "target", "targetname"));
    REQUIRE(mdl::updateEntitySpawnflag(map, "spawnflags", 0, true));
    CHECK(trigger->entity().hasProperty("spawnflags", "1"));
    const auto configured = map.vmfScene()->serialize(map.worldNode());
    REQUIRE(map.saveAs(env.dir() / "saved.vmf").is_success());
    auto reopenedFixture = MapDocumentFixture{};
    auto& reopened =
      reopenedFixture.load(env.dir() / "saved.vmf", sourceFallbackConfig()).map();
    CHECK(reopened.vmfScene()->serialize(reopened.worldNode()) == configured);
    map.undoCommand();
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == unconfigured);
    map.redoCommand();
    map.redoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == configured);
  }
  SECTION("compact fields follow the active brush class")
  {
    for (const auto& [name, key] :
         {std::pair{"trigger_push", "speed"},
          std::pair{"trigger_hurt", "damage"},
          std::pair{"trigger_multiple", "wait"}})
    {
      CAPTURE(name, key);
      REQUIRE(mdl::setEntityProperty(map, "classname", name));
      model.updateFromMap();
      CHECK(model.rowIndexForPropertyKey(key) >= 0);
      CHECK(model.rowIndexForPropertyKey("landmark") == -1);
      CHECK_FALSE(trigger->entity().hasProperty(key));
    }
  }
}

TEST_CASE("Source names used by outputs are not candidates for unused-link removal")
{
  auto env = fs::TestEnvironment{};
  env.createFile(
    "io.vmf",
    "world { id 1 classname worldspawn }\n"
    "entity { id 2 classname logic_auto "
    "connections { OnMapSpawn \"go,Trigger,,0,1\" } }\n"
    "entity { id 3 classname logic_relay targetname go }\n");
  auto fixture = MapDocumentFixture{};
  const auto& map = fixture.load(env.dir() / "io.vmf", sourceFallbackConfig()).map();
  const auto validators = map.worldNode().registeredValidators();
  CHECK(std::ranges::none_of(validators, [](const auto* validator) {
    return validator->description() == "Missing entity link source";
  }));
  CHECK(std::ranges::any_of(validators, [](const auto* validator) {
    return validator->description() == "Missing entity link target";
  }));
  auto quake = MapDocumentFixture{};
  CHECK(
    std::ranges::any_of(
      quake.create().map().worldNode().registeredValidators(), [](const auto* validator) {
        return validator->description() == "Missing entity link source";
      }));
}

TEST_CASE("Source light basics remain editable FGD hints with default rows hidden")
{
  auto env = fs::TestEnvironment{};
  const auto original = std::string{R"(world { id 1 classname worldspawn }
entity { id 2 classname light }
entity { id 3 classname light_spot _light "001 002 003 450.00" }
entity { id 4 classname light_environment }
)"};
  env.createFile("lights.vmf", original);
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto document = MapDocument::loadDocument(
                    app.environmentConfig(),
                    mdl::QuakeGameInfo,
                    mdl::MapFormat::SourceVMF,
                    vm::bbox3d{8192},
                    env.dir() / "lights.vmf",
                    app.taskManager(),
                    app.glManager().resourceManager())
                  | kdl::value();
  auto& map = document->map();
  using namespace mdl::PropertyValueTypes;
  auto definitions = std::vector<mdl::EntityDefinition>{};
  for (const auto* name : {"light", "light_spot", "light_environment"})
  {
    definitions.push_back(
      mdl::EntityDefinition{
        .name = name,
        .propertyDefinitions =
          {{"_light", String{"40 50 60 700"}, "Custom brightness"},
           {"style", Integer{2}},
           {"_fifty_percent_distance", String{"256"}},
           {"_zero_percent_distance", Output{}},
           {"_ambient", String{"10 20 30 40"}},
           {"pitch", Integer{-75}},
           {"_cone", Integer{40}},
           {"advanced", Integer{123}}},
        .pointEntityDefinition = mdl::PointEntityDefinition{.bounds = vm::bbox3d{8}}});
  }
  map.entityDefinitionsWillChangeNotifier();
  map.entityDefinitionManager().setDefinitions(std::move(definitions));
  map.entityDefinitionsDidChangeNotifier();
  const auto& entities = map.worldNode().defaultLayer()->children();
  REQUIRE(entities.size() == 3);
  mdl::selectNodes(map, {entities[0]});
  auto model = EntityPropertyModel{*document};
  REQUIRE_FALSE(model.showDefaultRows());
  CHECK(model.rowIndexForPropertyKey("advanced") == -1);
  model.setShowDefaultRows(true);
  REQUIRE(model.rowIndexForPropertyKey("advanced") >= 0);
  model.setShowDefaultRows(false);
  const auto value = [&](const std::string& key) {
    const auto index =
      model.index(model.rowIndexForPropertyKey(key), EntityPropertyModel::ColumnValue);
    REQUIRE(index.isValid());
    CHECK(model.flags(index).testFlag(Qt::ItemIsEditable));
    return index;
  };
  CHECK(model.rowIndexForPropertyKey("advanced") == -1);
  CHECK(model.rowIndexForPropertyKey("_ambient") == -1);
  CHECK(model.rowIndexForPropertyKey("_zero_percent_distance") == -1);
  CHECK(value("style").data().toString() == "2");
  CHECK(value("_fifty_percent_distance").data().toString() == "256");
  const auto light = value("_light");
  CHECK(light.data().toString() == "40 50 60 700");
  CHECK(light.data(Qt::ToolTipRole).toString() == "Custom brightness");
  CHECK(model.rowForModelIndex(light)->valueState == ValueState::Unset);
  CHECK_FALSE(model.canRemove(light.row()));
  REQUIRE(model.setData(light, light.data(Qt::EditRole), Qt::EditRole));
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  CHECK(map.modificationCount() == 0);
  REQUIRE(model.setData(light, "30 40 50 600", Qt::EditRole));
  model.updateFromMap();
  CHECK(value("_light").data().toString() == "30 40 50 600");
  CHECK(model.rowForModelIndex(value("_light"))->valueState == ValueState::SingleValue);
  CHECK(model.rowForModelIndex(value("style"))->valueState == ValueState::Unset);
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);

  mdl::deselectAll(map);
  mdl::selectNodes(map, {entities[1]});
  model.updateFromMap();
  CHECK(value("_light").data().toString() == "001 002 003 450.00");
  CHECK(value("_cone").data().toString() == "40");
  CHECK(value("pitch").data().toString() == "-75");
  CHECK(model.rowIndexForPropertyKey("_ambient") == -1);
  auto grid = EntityPropertyGrid{*document};
  auto* preset = grid.findChild<QAction*>("fillMissingSurfLight");
  REQUIRE(preset);
  auto* menu = qobject_cast<QMenu*>(preset->parent());
  REQUIRE(menu);
  menu->aboutToShow();
  REQUIRE(preset->isVisible());
  preset->trigger();
  model.updateFromMap();
  CHECK(value("_light").data().toString() == "001 002 003 450.00");
  CHECK(value("_fifty_percent_distance").data().toString() == "800");
  CHECK(value("style").data().toString() == "0");
  preset->trigger(); // no second command when all settings exist
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);

  mdl::deselectAll(map);
  mdl::selectNodes(map, {entities[2]});
  model.updateFromMap();
  CHECK(value("_ambient").data().toString() == "10 20 30 40");
  preset->trigger();
  model.updateFromMap();
  CHECK(value("_ambient").data().toString() == "191 230 255 120");
  CHECK(value("pitch").data().toString() == "-53");
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  CHECK(model.rowIndexForPropertyKey("_fifty_percent_distance") == -1);
  CHECK(model.rowIndexForPropertyKey("style") == -1);
  CHECK(model.rowIndexForPropertyKey("_cone") == -1);
  mdl::selectNodes(map, {entities[0]});
  model.updateFromMap();
  CHECK(model.rowIndexForPropertyKey("_ambient") == -1);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  CHECK(map.modificationCount() == 0);
}

TEST_CASE("Non-Source light inspectors have no output toggle or extra defaults")
{
  auto fixture = MapDocumentFixture{};
  auto& document = fixture.create();
  auto& map = document.map();
  map.entityDefinitionManager().setDefinitions({
    {"light", {}, {}, {{"style", mdl::PropertyValueTypes::Integer{0}}}},
  });
  auto* light = new mdl::EntityNode{mdl::Entity{{{"classname", "light"}}}};
  mdl::addNodes(map, {{&mdl::parentForNodes(map), {light}}});
  mdl::selectNodes(map, {light});
  auto grid = EntityPropertyGrid{document};
  auto* toggle = grid.findChild<QCheckBox*>("showSourceOutputs");
  REQUIRE(toggle);
  CHECK(toggle->isHidden());
  auto* model = grid.findChild<EntityPropertyModel*>();
  REQUIRE(model);
  REQUIRE(model->rowIndexForPropertyKey("style") >= 0);
  model->setShowDefaultRows(false);
  CHECK(model->rowIndexForPropertyKey("style") == -1);
}
} // namespace tb::ui

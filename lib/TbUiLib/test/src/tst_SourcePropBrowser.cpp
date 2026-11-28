/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <QAbstractButton>
#include <QAbstractItemView>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QHideEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPushButton>
#include <QSettings>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QSpinBox>
#include <QTest>

#include "../../../TbMdlLib/test/src/SourceModelFixture.h"
#include "fs/TestEnvironment.h"
#include "gl/GlManager.h"
#include "gl/MaterialIndexRangeRenderer.h"
#include "gl/PerspectiveCamera.h"
#include "mdl/BrushFace.h"
#include "mdl/BrushFaceHandle.h"
#include "mdl/BrushNode.h"
#include "mdl/CommandProcessor.h"
#include "mdl/EditorContext.h"
#include "mdl/EntityDefinitionManager.h"
#include "mdl/EntityModel.h"
#include "mdl/EntityModelManager.h"
#include "mdl/EntityNode.h"
#include "mdl/EntityProperties.h"
#include "mdl/EnvironmentConfig.h"
#include "mdl/GameConfigFixture.h"
#include "mdl/LayerNode.h"
#include "mdl/Map.h"
#include "mdl/Map_Entities.h"
#include "mdl/Map_Picking.h"
#include "mdl/HitAdapter.h"
#include "mdl/HitFilter.h"
#include "mdl/PickResult.h"
#include "el/ParseExpression.h"
#include "mdl/Map_Brushes.h"
#include "mdl/Map_Geometry.h"
#include "mdl/Map_NodeLocking.h"
#include "mdl/Map_NodeVisibility.h"
#include "mdl/Map_Nodes.h"
#include "mdl/Map_Selection.h"
#include "mdl/Map_SourceProps.h"
#include "mdl/NodeContents.h"
#include "mdl/SourceDisplacementFixture.h"
#include "mdl/Transaction.h"
#include "mdl/TransactionScope.h"
#include "mdl/UpdateBrushFaceAttributes.h"
#include "mdl/VmfScene.h"
#include "mdl/WorldNode.h"
#include "ui/AppControllerFixture.h"
#include "ui/FaceAttribsEditor.h"
#include "ui/EntityPropertyTable.h"
#include "ui/MapDocument.h"
#include "ui/MapView.h"
#include "ui/MapView3D.h"
#include "ui/MapWindow.h"
#include "ui/SourceModelPreview.h"
#include "ui/SourcePropBrowser.h"

#include "vm/vec_io.h"

#include <array>
#include <bit>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <string_view>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
namespace tb::ui
{
namespace
{
const auto source = std::string{R"(world { id 1 classname worldspawn }
entity { id 2 classname prop_dynamic model models/props/old.mdl origin "16 32 48"
angles "0 45 0" skin 0 body 0 custom "keep" connections { OnUser1 "!self,Use,,0,-1" } }
)"};
struct Settings
{
  QSettings::Format previous = QSettings::defaultFormat();
  explicit Settings(const std::filesystem::path& path)
  {
    QSettings::setDefaultFormat(QSettings::IniFormat);
    for (auto scope : {QSettings::UserScope, QSettings::SystemScope})
    {
      QSettings::setPath(
        QSettings::IniFormat, scope, QString::fromStdString(path.string()));
    }
  }
  ~Settings() { QSettings::setDefaultFormat(previous); }
};
void content(fs::TestEnvironment& env)
{
  env.createDirectory("assets/models/props");
  const auto prop = mdl::test::SyntheticProp{};
  for (const auto* name : {"old", "new"})
  {
    const auto base = std::string{"assets/models/props/"} + name;
    env.createFile(base + ".mdl", prop.mdl);
    env.createFile(base + ".vvd", prop.vvd);
    env.createFile(base + ".dx90.vtx", prop.vtx);
  }
  env.createFile("assets/models/props/not_source.mdl", "IDPOlegacy");
  env.createFile("source.vmf", source);
}
mdl::test::SyntheticBodyProp appearanceModel()
{
  auto model = mdl::test::SyntheticBodyProp{};
  // Body-selection parser fixtures use tiny triangles spread far apart. Give
  // painted controls visible quads without weakening their pixel assertions.
  for (size_t i = 0; i < 15; ++i)
  {
    // Each choice has one unused vertex before its four mesh-local vertices.
    const auto corner = i % 5 == 0 ? 0 : i % 5 - 1;
    // Match the Source fixture's clockwise strip winding, not a generic CCW quad.
    const auto x = float((i / 5) * 48 + (corner >= 2 ? 32 : 0));
    const auto y = corner % 2 ? 32.0f : 0.0f;
    mdl::test::put(model.vvd, 64 + i * 48 + 16, std::bit_cast<uint32_t>(x));
    mdl::test::put(model.vvd, 64 + i * 48 + 20, std::bit_cast<uint32_t>(y));
  }
  return model;
}
void writeNative(
  fs::TestEnvironment& env, const std::string& name, const std::string& bytes)
{
  const auto path = env.dir() / name;
  std::filesystem::create_directories(path.parent_path());
  auto stream = std::ofstream{path, std::ios::binary};
  stream.write(bytes.data(), std::streamsize(bytes.size()));
  REQUIRE(stream.good());
  stream.close();
  REQUIRE_FALSE(stream.fail());
  auto input = std::ifstream{path, std::ios::binary};
  REQUIRE(input.good());
  const auto actual =
    std::string{std::istreambuf_iterator<char>{input}, std::istreambuf_iterator<char>{}};
  REQUIRE(actual == bytes);
}
void definitions(mdl::Map& map)
{
  auto values = std::vector<mdl::EntityDefinition>{};
  values.push_back(
    mdl::EntityDefinition{
      .name = "prop_dynamic",
      .pointEntityDefinition = mdl::PointEntityDefinition{.bounds = vm::bbox3d{8}}});
  values.push_back(
    mdl::EntityDefinition{
      .name = "prop_static",
      .pointEntityDefinition = mdl::PointEntityDefinition{.bounds = vm::bbox3d{8}}});
  values.push_back(
    mdl::EntityDefinition{
      .name = "info_target",
      .pointEntityDefinition = mdl::PointEntityDefinition{.bounds = vm::bbox3d{8}}});
  values.push_back(mdl::EntityDefinition{.name = "prop_brush"});
  map.entityDefinitionManager().setDefinitions(std::move(values));
}
template <class T>
T* widget(QWidget& root, const char* name)
{
  auto* result = root.findChild<T*>(name);
  REQUIRE(result);
  return result;
}
void loadSync(mdl::Map& map, const std::filesystem::path& path)
{
  const auto* model = map.entityModelManager().model(path);
  REQUIRE(model);
  // Headless tests load CPU data only: no GL upload or hidden pixel/renderer bypass.
  const_cast<mdl::EntityModelDataResource&>(model->dataResource()).loadSync();
  REQUIRE(model->data());
}
void waitForCatalogue(SourcePropBrowser& browser)
{
  REQUIRE(QTest::qWaitFor([&] { return browser.catalogueReady(); }, 10000));
}
} // namespace
TEST_CASE("Source prop catalogue excludes animation libraries, not visible model names")
{
  auto env = fs::TestEnvironment{};
  auto settings = Settings{env.dir()};
  content(env);
  auto empty = mdl::test::SyntheticProp{};
  mdl::test::put(empty.mdl, 232, 0);
  mdl::test::put(empty.mdl, 236, 0);
  env.createFile("assets/models/props/animations.mdl", empty.mdl);
  env.createFile(
    "assets/models/props/all_blank.mdl",
    mdl::test::SyntheticBodyProp({{true, true}}, {1}).mdl);
  env.createFile(
    "assets/models/props/visible_postures.mdl",
    mdl::test::SyntheticBodyProp({{true, false}}, {1}).mdl);
  env.createFile("assets/models/props/broken_gestures.mdl", "IDST");
  env.createFile(
    "assets/models/props/badbase_gestures.mdl",
    mdl::test::SyntheticBodyProp({{true, true}}, {0}).mdl);
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto environment = app.environmentConfig();
  environment.defaultAssetFolderPaths.push_back(env.dir());
  auto document = MapDocument::loadDocument(
                    environment,
                    mdl::QuakeGameInfo,
                    mdl::MapFormat::SourceVMF,
                    vm::bbox3d{8192},
                    env.dir() / "source.vmf",
                    app.taskManager(),
                    app.glManager().resourceManager())
                  | kdl::value();
  auto& map = document->map();
  const auto paths = mdl::sourceModelPaths(map) | kdl::value();
  CHECK(paths.size() == 6);
  CHECK(std::ranges::find(paths, "models/props/animations.mdl") == paths.end());
  CHECK(std::ranges::find(paths, "models/props/all_blank.mdl") == paths.end());
  CHECK(std::ranges::find(paths, "models/props/visible_postures.mdl") != paths.end());
  CHECK(std::ranges::find(paths, "models/props/broken_gestures.mdl") != paths.end());
  CHECK(std::ranges::find(paths, "models/props/badbase_gestures.mdl") != paths.end());
  loadSync(map, "models/props/animations.mdl"); // No VVD or VTX exists.
  const auto* data =
    map.entityModelManager().model("models/props/animations.mdl")->data();
  CHECK(data->surfaceCount() == 0);
  CHECK(data->buildRenderer(0, 0) != nullptr);
}

TEST_CASE(
  "Source prop selection-open intent survives catalogue preparation without mutation")
{
  auto env = fs::TestEnvironment{};
  auto settings = Settings{env.dir()};
  content(env);
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto environment = app.environmentConfig();
  environment.defaultAssetFolderPaths.push_back(env.dir());
  auto document = MapDocument::loadDocument(
                    environment,
                    mdl::QuakeGameInfo,
                    mdl::MapFormat::SourceVMF,
                    vm::bbox3d{8192},
                    env.dir() / "source.vmf",
                    app.taskManager(),
                    app.glManager().resourceManager())
                  | kdl::value();
  auto& map = document->map();
  definitions(map);
  auto* prop = map.worldNode().defaultLayer()->children().front();
  mdl::selectNodes(map, {prop});
  loadSync(map, "models/props/old.mdl");
  const auto original = map.vmfScene()->serialize(map.worldNode());
  auto owner = QWidget{};
  auto browser = SourcePropBrowser{app, *document, {}, &owner};
  browser.requestReadSelection();
  waitForCatalogue(browser);
  CHECK(widget<QLineEdit>(browser, "sourcePropPath")->text() == "models/props/old.mdl");
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  CHECK(map.modificationCount() == 0);
}

TEST_CASE(
  "Source model property and viewport double clicks open one picker without edits")
{
  const auto column = GENERATE(1, 2); // Both the model key and its value.
  auto env = fs::TestEnvironment{};
  auto settings = Settings{env.dir()};
  content(env);
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto environment = app.environmentConfig();
  environment.defaultAssetFolderPaths.push_back(env.dir());
  auto document = MapDocument::loadDocument(
                    environment,
                    mdl::QuakeGameInfo,
                    mdl::MapFormat::SourceVMF,
                    vm::bbox3d{8192},
                    env.dir() / "source.vmf",
                    app.taskManager(),
                    app.glManager().resourceManager())
                  | kdl::value();
  auto& map = document->map();
  definitions(map);
  map.entityDefinitionsDidChangeNotifier();
  auto* prop =
    dynamic_cast<mdl::EntityNode*>(map.worldNode().defaultLayer()->children().front());
  REQUIRE(prop);
  mdl::selectNodes(map, {prop});
  const auto original = map.vmfScene()->serialize(map.worldNode());
  auto window = MapWindow{app, std::move(document)};
  window.setAttribute(Qt::WA_DeleteOnClose, false);
  const auto native = std::getenv("SOURCEBROOM_ENTITY_NATIVE_CONTROL") != nullptr;
  if (!native)
  {
    window.setAttribute(Qt::WA_DontShowOnScreen);
  }
  window.resize(1600, 900);
  window.show();
  const auto close = qScopeGuard([&] {
    window.document().setLightmapPainterActive(false);
    window.close();
  });
  auto* table = window.findChild<EntityPropertyTable*>();
  REQUIRE(table);
  REQUIRE(QTest::qWaitFor([&] { return table->model()->rowCount() > 0; }));
  auto index = QModelIndex{};
  for (auto row = 0; row < table->model()->rowCount(); ++row)
  {
    if (table->model()->index(row, 1).data().toString() == "model")
    {
      index = table->model()->index(row, column);
    }
  }
  REQUIRE(index.isValid());
  table->scrollTo(index);
  QTest::mouseDClick(
    table->viewport(), Qt::LeftButton, Qt::NoModifier, table->visualRect(index).center());
  REQUIRE(
    QTest::qWaitFor([&] { return window.findChild<SourcePropBrowser*>() != nullptr; }));
  auto* browser = window.findChild<SourcePropBrowser*>();
  REQUIRE(browser);
  waitForCatalogue(*browser);
  CHECK(widget<QLineEdit>(*browser, "sourcePropPath")->text() == "models/props/old.mdl");
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  CHECK(map.modificationCount() == 0);
  if (native)
  {
    browser->close();
    window.activateWindow();
    auto* view = static_cast<MapView3D*>(nullptr);
    for (auto* candidate : window.findChildren<MapView3D*>())
    {
      if (candidate->isVisibleTo(&window))
      {
        view = candidate;
        break;
      }
    }
    REQUIRE(view);
    view->setFocus();
    view->update();
    QTest::qWait(400); // Finish initial camera animation before assigning a test pose.
    auto& camera = static_cast<MapViewBase*>(view)->camera();
    camera.moveTo(vm::vec3f{prop->entity().origin()} + vm::vec3f{0, -128, 64});
    camera.setDirection(vm::normalize(vm::vec3f{0, 128, -64}), {0, 0, 1});
    view->update();
    QTest::qWait(100);
    const auto point = view->rect().center();
    auto picks = mdl::PickResult::byDistance();
    mdl::pick(map, vm::ray3d{camera.pickRay(float(point.x()), float(point.y()))}, picks);
    INFO(
      "selection=" << map.selection().nodes.size()
                   << " blocked=" << map.editorContext().blockSelection()
                   << " ready=" << map.isCurrentDocumentStateObservable()
                   << " chosen=" << (mdl::selectedSourceProp(map) == prop));
    REQUIRE(mdl::hitToNode(picks.first(mdl::HitFilters::any())) == prop);
    auto move = QMouseEvent{
      QEvent::MouseMove,
      QPointF{point},
      QPointF{view->mapTo(view->window(), point)},
      QPointF{view->mapToGlobal(point)},
      Qt::NoButton,
      Qt::NoButton,
      Qt::NoModifier};
    QApplication::sendEvent(view, &move); // Seed the connector's real pointer/ray state.
    view->update();
    QTest::qWait(30);
    window.document().setLightmapPainterActive(true);
    QTest::mouseDClick(view, Qt::LeftButton, Qt::NoModifier, point);
    QTest::mouseRelease(view, Qt::LeftButton, Qt::NoModifier, point);
    view->update();
    QTest::qWait(100);
    CHECK_FALSE(browser->isVisible()); // The active painter owns its gesture.
    window.document().setLightmapPainterActive(false);
    QTest::mouseDClick(view, Qt::LeftButton, Qt::NoModifier, point);
    QTest::mouseRelease(view, Qt::LeftButton, Qt::NoModifier, point);
    REQUIRE(QTest::qWaitFor([&] {
      view->update();
      return browser->isVisible();
    }));
    CHECK(window.findChildren<SourcePropBrowser*>().size() == 1);
    CHECK(map.selection().nodes.size() == 1);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    CHECK(map.modificationCount() == 0);
  }
  browser->close();
}

TEST_CASE("Source prop model paths reject traversal, non-MDL and absolute inputs")
{
  CHECK(mdl::isSourceModelPath("models/props/a.mdl"));
  CHECK(mdl::isSourceModelPath("Models/props/A.MDL"));
  CHECK(mdl::isSourceModelPath(std::filesystem::path{"models/a.mdl"}.make_preferred()));
  for (const auto* bad :
       {"",
        "a.mdl",
        "models/a.vvd",
        "models/../a.mdl",
        "models/./a.mdl",
        "/models/a.mdl",
        "C:/models/a.mdl",
        "models/a\n.mdl"})
  {
    CAPTURE(bad);
    CHECK_FALSE(mdl::isSourceModelPath(bad));
  }
}
TEST_CASE("Source prop helpers retain native bytes and make one guarded placement")
{
  auto env = fs::TestEnvironment{};
  auto settings = Settings{env.dir()};
  content(env);
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto environment = app.environmentConfig();
  environment.defaultAssetFolderPaths.push_back(env.dir());
  auto document = MapDocument::loadDocument(
                    environment,
                    mdl::QuakeGameInfo,
                    mdl::MapFormat::SourceVMF,
                    vm::bbox3d{8192},
                    env.dir() / "source.vmf",
                    app.taskManager(),
                    app.glManager().resourceManager())
                  | kdl::value();
  auto& map = document->map();
  map.setIsCommandCollationEnabled(false);
  definitions(map);
  auto* prop =
    dynamic_cast<mdl::EntityNode*>(map.worldNode().defaultLayer()->children().front());
  REQUIRE(prop);
  const auto original = map.vmfScene()->serialize(map.worldNode());
  const auto paths = mdl::sourceModelPaths(map);
  REQUIRE(paths.is_success());
  CHECK(paths.value().size() == 3);
  CHECK(
    mdl::sourcePropClasses(map)
    == std::vector<std::string>{"prop_dynamic", "prop_static"});
  CHECK_FALSE(mdl::replaceSelectedSourcePropModel(map, "models/props/new.mdl"));
  mdl::selectNodes(map, {prop});
  REQUIRE(mdl::selectedSourceProp(map) == prop);
  SECTION("non-prop FGD-driven model slots are editable, fixed icons are not")
  {
    REQUIRE(mdl::setEntityProperty(map, "classname", "npc_preview"));
    const auto setModelDefinition = [&](const char* expression) {
      map.entityDefinitionManager().setDefinitions({mdl::EntityDefinition{
        .name = "npc_preview",
        .pointEntityDefinition = mdl::PointEntityDefinition{
          .bounds = vm::bbox3d{8},
          .modelDefinition = mdl::ModelDefinition{
            el::parseExpression(el::ParseMode::Strict, expression).value()}}}});
      map.entityDefinitionsDidChangeNotifier();
    };
    setModelDefinition("{ \"path\": model }");
    REQUIRE(mdl::selectedSourceProp(map) == prop);
    const auto before = map.vmfScene()->serialize(map.worldNode());
    REQUIRE(mdl::replaceSelectedSourcePropModel(map, "models/props/new.mdl"));
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == before);
    setModelDefinition("{ \"path\": \"models/props/old.mdl\" }");
    CHECK_FALSE(mdl::selectedSourceProp(map));
    CHECK_FALSE(mdl::replaceSelectedSourcePropModel(map, "models/props/new.mdl"));
    setModelDefinition("{ \"path\": model }");
    REQUIRE(mdl::setEntityProperty(map, "model", "sprites/glow.vmt"));
    CHECK_FALSE(mdl::selectedSourceProp(map));
    CHECK_FALSE(mdl::replaceSelectedSourcePropModel(map, "models/props/new.mdl"));
  }
  SECTION("replace touches only model; no-op and undo preserve exact native bytes")
  {
    CHECK(mdl::replaceSelectedSourcePropModel(map, "models/props/new.mdl"));
    CHECK(*prop->entity().property("model") == "models/props/new.mdl");
    CHECK(*prop->entity().property("angles") == "0 45 0");
    CHECK(*prop->entity().property("custom") == "keep");
    CHECK(*prop->entity().property("origin") == "16 32 48");
    CHECK(prop->entity().sourceConnections().size() == 1);
    const auto count = map.modificationCount();
    CHECK(mdl::replaceSelectedSourcePropModel(map, "models/props/new.mdl"));
    CHECK(map.modificationCount() == count);
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  }
  SECTION("placement is one atomic undoable command, using an explicit FGD point class")
  {
    auto* added =
      mdl::placeSourceProp(map, "prop_dynamic", "models/props/new.mdl", {64, 96, 32});
    REQUIRE(added);
    CHECK(added->entity().classname() == "prop_dynamic");
    CHECK(*added->entity().property("model") == "models/props/new.mdl");
    CHECK(added->entity().origin() == vm::vec3d{64, 96, 32});
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    map.redoCommand();
    CHECK(map.worldNode().defaultLayer()->children().size() == 2);
  }
  SECTION("explicit zero overrides nonzero FGD angles while legacy calls retain defaults")
  {
    map.worldNode().entityPropertyConfig().setDefaultProperties = true;
    map.entityDefinitionManager().setDefinitions({mdl::EntityDefinition{
      .name = "prop_dynamic",
      .propertyDefinitions = {mdl::PropertyDefinition{
        .key = "angles",
        .valueType = mdl::PropertyValueTypes::String{.defaultValue = "0 45 0"}}},
      .pointEntityDefinition = mdl::PointEntityDefinition{.bounds = vm::bbox3d{8}}}});
    auto* legacy =
      mdl::placeSourceProp(map, "prop_dynamic", "models/props/new.mdl", {64, 96, 32});
    REQUIRE(legacy);
    REQUIRE(legacy->entity().property("angles"));
    CHECK(*legacy->entity().property("angles") == "0 45 0");
    map.undoCommand();
    auto* explicitZero = mdl::placeSourceProp(
      map, "prop_dynamic", "models/props/new.mdl", {64, 96, 32}, std::nullopt, 0.0);
    REQUIRE(explicitZero);
    REQUIRE(explicitZero->entity().property("angles"));
    CHECK(*explicitZero->entity().property("angles") == "0 0 0");
    const auto placed = map.vmfScene()->serialize(map.worldNode());
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    map.redoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == placed);
  }
  SECTION("explicit yaw normalizes native angles with exact atomic history")
  {
    for (const auto yaw : {0.0, 90.0, -90.0, 37.25, 360.0, -360.0})
    {
      auto* added = mdl::placeSourceProp(
        map, "prop_dynamic", "models/props/new.mdl", {64, 96, 32}, std::nullopt, yaw);
      REQUIRE(added);
      const auto* angles = added->entity().property("angles");
      if (yaw == 0.0 || std::abs(yaw) == 360.0)
      {
        CHECK((!angles || *angles == "0 0 0"));
      }
      else
      {
        REQUIRE(angles);
        CHECK(vm::parse<double, 3>(*angles).value() == vm::vec3d{0, yaw, 0});
      }
      const auto placed = map.vmfScene()->serialize(map.worldNode());
      if (yaw == 37.25)
      {
        writeNative(env, "yaw-reopen.vmf", placed);
        auto reopened = MapDocument::loadDocument(
                          environment,
                          mdl::QuakeGameInfo,
                          mdl::MapFormat::SourceVMF,
                          vm::bbox3d{8192},
                          env.dir() / "yaw-reopen.vmf",
                          app.taskManager(),
                          app.glManager().resourceManager())
                        | kdl::value();
        CHECK(
          reopened->map().vmfScene()->serialize(reopened->map().worldNode()) == placed);
        const auto& nodes = reopened->map().worldNode().defaultLayer()->children();
        REQUIRE(nodes.size() == 2);
        const auto* reopenedProp = dynamic_cast<const mdl::EntityNode*>(nodes.back());
        REQUIRE(reopenedProp);
        REQUIRE(reopenedProp->entity().property("angles"));
        CHECK(*reopenedProp->entity().property("angles") == "0 37.25 0");
      }
      map.undoCommand();
      CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
      map.redoCommand();
      CHECK(map.vmfScene()->serialize(map.worldNode()) == placed);
      map.undoCommand();
    }
    for (const auto yaw :
         {std::numeric_limits<double>::quiet_NaN(),
          std::numeric_limits<double>::infinity(),
          360.01,
          -360.01})
    {
      CHECK_FALSE(
        mdl::placeSourceProp(
          map, "prop_dynamic", "models/props/new.mdl", {0, 0, 0}, std::nullopt, yaw));
      CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
      CHECK(map.selection().nodes == std::vector<mdl::Node*>{prop});
    }
  }
  SECTION("read-only native previews refuse otherwise valid prop edits")
  {
    REQUIRE(document
              ->load(
                environment,
                mdl::QuakeGameInfo,
                mdl::MapFormat::SourceVMF,
                vm::bbox3d{8192},
                env.dir() / "source.vmf",
                true)
              .is_success());
    auto& previewMap = document->map();
    definitions(previewMap);
    mdl::selectNodes(previewMap, previewMap.worldNode().defaultLayer()->children());
    REQUIRE(previewMap.isReadOnlyVmfPreview());
    CHECK_FALSE(mdl::replaceSelectedSourcePropModel(previewMap, "models/props/new.mdl"));
    CHECK(
      mdl::placeSourceProp(previewMap, "prop_dynamic", "models/props/new.mdl", {0, 0, 0})
      == nullptr);
    CHECK(previewMap.vmfScene()->serialize(previewMap.worldNode()) == original);
  }
  SECTION("missing, legacy, invalid class and busy edits do not partially mutate")
  {
    for (const auto* path :
         {"models/missing.mdl", "models/props/not_source.mdl", "models/../escape.mdl"})
    {
      CHECK_FALSE(mdl::replaceSelectedSourcePropModel(map, path));
      CHECK(mdl::placeSourceProp(map, "prop_dynamic", path, {0, 0, 0}) == nullptr);
    }
    for (const auto* name : {"prop_missing", "info_target", "prop_brush"})
    {
      CHECK(
        mdl::placeSourceProp(map, name, "models/props/new.mdl", {0, 0, 0}) == nullptr);
    }
    CHECK(
      mdl::placeSourceProp(map, "prop_dynamic", "models/props/new.mdl", {9000, 0, 0})
      == nullptr);
    CHECK(
      mdl::placeSourceProp(
        map,
        "prop_dynamic",
        "models/props/new.mdl",
        {std::numeric_limits<double>::infinity(), 0, 0})
      == nullptr);
    map.startTransaction("Other edit", mdl::TransactionScope::LongRunning);
    CHECK_FALSE(mdl::replaceSelectedSourcePropModel(map, "models/props/new.mdl"));
    CHECK(
      mdl::placeSourceProp(map, "prop_dynamic", "models/props/new.mdl", {0, 0, 0})
      == nullptr);
    map.cancelTransaction();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  }
}
TEST_CASE("Source prop browser stages models and invalidates stale action intent")
{
  auto env = fs::TestEnvironment{};
  auto settings = Settings{env.dir()};
  content(env);
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto environment = app.environmentConfig();
  environment.defaultAssetFolderPaths.push_back(env.dir());
  auto document = MapDocument::loadDocument(
                    environment,
                    mdl::QuakeGameInfo,
                    mdl::MapFormat::SourceVMF,
                    vm::bbox3d{8192},
                    env.dir() / "source.vmf",
                    app.taskManager(),
                    app.glManager().resourceManager())
                  | kdl::value();
  auto& map = document->map();
  definitions(map);
  map.setIsCommandCollationEnabled(false);
  auto* prop = map.worldNode().defaultLayer()->children().front();
  mdl::selectNodes(map, {prop});
  loadSync(map, "models/props/new.mdl");
  const auto original = map.vmfScene()->serialize(map.worldNode());
  auto owner = QWidget{};
  auto browser = SourcePropBrowser{
    app, *document, [](const auto&) { return vm::vec3d{64, 0, 0}; }, &owner};
  CHECK_FALSE(browser.isModal());
  waitForCatalogue(browser);
  browser.selectModelPath("models/props/new.mdl");
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  auto* replace = widget<QPushButton>(browser, "sourcePropReplace");
  REQUIRE(replace->isEnabled());
  CHECK(widget<QLineEdit>(browser, "sourcePropPath")->text() == "models/props/new.mdl");
  CHECK(
    widget<QComboBox>(browser, "sourcePropClass")->currentData().toString()
    == "prop_dynamic");
  replace->pressed();
  mdl::deselectAll(map);
  replace->clicked();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  mdl::selectNodes(map, {prop});
  replace->click();
  CHECK(map.vmfScene()->serialize(map.worldNode()) != original);
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  auto* search = widget<QLineEdit>(browser, "sourcePropSearch");
  auto* list = widget<QAbstractItemView>(browser, "sourcePropModels");
  CHECK(list->currentIndex().data().toString() == "models/props/new.mdl");
  QTest::keyClick(list, Qt::Key_End);
  CHECK(widget<QLineEdit>(browser, "sourcePropPath")->text() == "models/props/old.mdl");
  QTest::keyClick(list, Qt::Key_Home);
  CHECK(widget<QLineEdit>(browser, "sourcePropPath")->text() == "models/props/new.mdl");
  QTest::keyClick(search, Qt::Key_Return);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);

  // Even a filter that retains the candidate must invalidate a prior press.
  replace->pressed();
  search->setText("PROPS new");
  CHECK(list->model()->rowCount() == 1);
  CHECK(list->currentIndex().data().toString() == "models/props/new.mdl");
  replace->clicked();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  replace->click();
  CHECK(map.vmfScene()->serialize(map.worldNode()) != original);
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);

  search->setText("missing model words");
  CHECK(list->model()->rowCount() == 0);
  CHECK_FALSE(list->currentIndex().isValid());
  CHECK_FALSE(replace->isEnabled());
  CHECK_FALSE(widget<QPushButton>(browser, "sourcePropPlace")->isEnabled());
  browser.selectModelPath("models/props/new.mdl");
  CHECK(widget<QLineEdit>(browser, "sourcePropPath")->text().isEmpty());
  CHECK_FALSE(replace->isEnabled());
  search->clear();
  CHECK_FALSE(list->currentIndex().isValid());
  CHECK_FALSE(replace->isEnabled());

  browser.selectModelPath("models/props/new.mdl");
  REQUIRE(replace->isEnabled());
  replace->pressed();
  widget<QPushButton>(browser, "sourcePropRefresh")->click();
  replace->clicked();
  CHECK_FALSE(list->currentIndex().isValid());
  CHECK_FALSE(replace->isEnabled());
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  if (std::getenv("SOURCEBROOM_PROP_RENDER_CONTROL"))
  {
    waitForCatalogue(browser);
    widget<QLineEdit>(browser, "sourcePropSearch")->clear();
    browser.selectModelPath("models/props/new.mdl");
    auto* preview = widget<SourceModelPreview>(browser, "sourceModelPreview");
    auto swaps = QSignalSpy{preview, &QOpenGLWidget::frameSwapped};
    browser.show();
    auto elapsed = QElapsedTimer{};
    elapsed.start();
    while (swaps.isEmpty() && elapsed.elapsed() < 8000)
    {
      preview->update();
      QTest::qWait(20);
    }
    REQUIRE(preview->isValid());
    REQUIRE_FALSE(swaps.isEmpty());
    const auto image = preview->grabFramebuffer();
    REQUIRE_FALSE(image.isNull());
    const auto background = image.pixel(0, 0);
    auto different = 0;
    for (auto y = 0; y < image.height(); ++y)
    {
      for (auto x = 0; x < image.width(); ++x)
      {
        if (image.pixel(x, y) != background)
        {
          ++different;
        }
      }
    }
    REQUIRE(different > 20);
    browser.close();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  }
}
TEST_CASE("Source prop appearance uses supported model data and exact native history")
{
  auto env = fs::TestEnvironment{};
  auto settings = Settings{env.dir()};
  content(env);
  writeNative(env, "source.vmf", source);
  const auto variants = appearanceModel();
  writeNative(env, "assets/models/props/variants.mdl", variants.mdl);
  writeNative(env, "assets/models/props/variants.vvd", variants.vvd);
  writeNative(env, "assets/models/props/variants.dx90.vtx", variants.vtx);
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto environment = app.environmentConfig();
  environment.defaultAssetFolderPaths.push_back(env.dir());
  auto document = MapDocument::loadDocument(
                    environment,
                    mdl::QuakeGameInfo,
                    mdl::MapFormat::SourceVMF,
                    vm::bbox3d{8192},
                    env.dir() / "source.vmf",
                    app.taskManager(),
                    app.glManager().resourceManager())
                  | kdl::value();
  auto& map = document->map();
  map.setIsCommandCollationEnabled(false);
  definitions(map);
  auto* prop =
    dynamic_cast<mdl::EntityNode*>(map.worldNode().defaultLayer()->children().front());
  REQUIRE(prop);
  mdl::selectNodes(map, {prop});
  REQUIRE(mdl::replaceSelectedSourcePropModel(map, "models/props/variants.mdl"));
  loadSync(map, "models/props/variants.mdl");
  const auto original = map.vmfScene()->serialize(map.worldNode());
  const auto count = map.modificationCount();
  const auto options = mdl::sourcePropAppearanceOptions(map, "models/props/variants.mdl");
  REQUIRE(options.is_success());
  CHECK(options.value().skins == 2);
  REQUIRE(options.value().bodyParts.size() == 2);
  CHECK(options.value().bodyParts[0].base == 1);
  CHECK(options.value().bodyParts[1].base == 2);
  CHECK(options.value().bodyParts[0].choices == 2);
  CHECK(options.value().bodyParts[1].choices == 2);
  SECTION("both values are one command, no-op is byte-exact and redo is complete")
  {
    REQUIRE(
      mdl::setSelectedSourcePropAppearance(map, "models/props/variants.mdl", {1, 3}));
    const auto saved = map.vmfScene()->serialize(map.worldNode());
    CHECK(*prop->entity().property("skin") == "1");
    CHECK(*prop->entity().property("body") == "3");
    CHECK(*prop->entity().property("angles") == "0 45 0");
    CHECK(*prop->entity().property("custom") == "keep");
    CHECK(*prop->entity().property("origin") == "16 32 48");
    CHECK(prop->entity().sourceConnections().size() == 1);
    const auto changedCount = map.modificationCount();
    REQUIRE(
      mdl::setSelectedSourcePropAppearance(map, "models/props/variants.mdl", {1, 3}));
    CHECK(map.modificationCount() == changedCount);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == saved);
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    map.redoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == saved);
    REQUIRE(map.saveAs(env.dir() / "appearance.vmf").is_success());
    const auto reopened = mdl::VmfScene::read(saved, vm::bbox3d{8192});
    CHECK(reopened.serialize(reopened.world()) == saved);
  }
  SECTION("placement includes appearance in the same atomic native command")
  {
    auto* added = mdl::placeSourceProp(
      map,
      "prop_static",
      "models/props/variants.mdl",
      {64, 96, 32},
      mdl::SourcePropAppearance{1, 3});
    REQUIRE(added);
    CHECK(*added->entity().property("skin") == "1");
    CHECK(*added->entity().property("body") == "3");
    const auto saved = map.vmfScene()->serialize(map.worldNode());
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    map.redoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == saved);
  }
  SECTION("unsupported range, asset mismatch, selection, preview and busy states refuse")
  {
    for (const auto value :
         {mdl::SourcePropAppearance{2, 0},
          mdl::SourcePropAppearance{0, std::numeric_limits<uint32_t>::max()}})
    {
      CHECK_FALSE(
        mdl::setSelectedSourcePropAppearance(map, "models/props/variants.mdl", value));
      CHECK(
        mdl::placeSourceProp(
          map, "prop_static", "models/props/variants.mdl", {0, 0, 0}, value)
        == nullptr);
    }
    CHECK_FALSE(
      mdl::setSelectedSourcePropAppearance(map, "models/props/old.mdl", {0, 0}));
    CHECK(
      mdl::sourcePropAppearanceOptions(map, "models/props/not_source.mdl").is_error());
    mdl::deselectAll(map);
    CHECK_FALSE(
      mdl::setSelectedSourcePropAppearance(map, "models/props/variants.mdl", {1, 3}));
    mdl::selectNodes(map, {prop});
    map.startTransaction("Another command", mdl::TransactionScope::LongRunning);
    CHECK_FALSE(
      mdl::setSelectedSourcePropAppearance(map, "models/props/variants.mdl", {1, 3}));
    map.cancelTransaction();
    CHECK(map.modificationCount() == count);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    REQUIRE(document
              ->load(
                environment,
                mdl::QuakeGameInfo,
                mdl::MapFormat::SourceVMF,
                vm::bbox3d{8192},
                env.dir() / "source.vmf",
                true)
              .is_success());
    auto& preview = document->map();
    mdl::selectNodes(preview, preview.worldNode().defaultLayer()->children());
    CHECK_FALSE(
      mdl::setSelectedSourcePropAppearance(preview, "models/props/old.mdl", {1, 3}));
    CHECK(preview.vmfScene()->serialize(preview.worldNode()) == source);
  }
  SECTION("a duplicate body key rolls back an already staged skin change")
  {
    auto duplicate = original;
    duplicate.replace(duplicate.find("body 0"), 6, "body 0 body 1");
    writeNative(env, "duplicate.vmf", duplicate);
    REQUIRE(document
              ->load(
                environment,
                mdl::QuakeGameInfo,
                mdl::MapFormat::SourceVMF,
                vm::bbox3d{8192},
                env.dir() / "duplicate.vmf")
              .is_success());
    auto& reloaded = document->map();
    mdl::selectNodes(reloaded, reloaded.worldNode().defaultLayer()->children());
    loadSync(reloaded, "models/props/variants.mdl");
    const auto before = reloaded.modificationCount();
    CHECK_FALSE(
      mdl::setSelectedSourcePropAppearance(
        reloaded, "models/props/variants.mdl", {1, 3}));
    CHECK(reloaded.modificationCount() == before);
    CHECK(reloaded.vmfScene()->serialize(reloaded.worldNode()) == duplicate);
    CHECK(*mdl::selectedSourceProp(reloaded)->entity().property("skin") == "0");
  }
  SECTION("default and noncanonical numeric no-ops retain raw native tokens")
  {
    auto raw = original;
    raw.replace(raw.find("skin 0 body 0"), 13, "skin 00 body 000");
    writeNative(env, "raw.vmf", raw);
    REQUIRE(document
              ->load(
                environment,
                mdl::QuakeGameInfo,
                mdl::MapFormat::SourceVMF,
                vm::bbox3d{8192},
                env.dir() / "raw.vmf")
              .is_success());
    auto& reloaded = document->map();
    mdl::selectNodes(reloaded, reloaded.worldNode().defaultLayer()->children());
    loadSync(reloaded, "models/props/variants.mdl");
    const auto before = reloaded.modificationCount();
    CHECK(
      mdl::setSelectedSourcePropAppearance(
        reloaded, "models/props/variants.mdl", {0, 0}));
    CHECK(reloaded.modificationCount() == before);
    CHECK(reloaded.vmfScene()->serialize(reloaded.worldNode()) == raw);
  }
}

TEST_CASE("Source prop browser appearance staging is nonmutating and generation-bound")
{
  auto env = fs::TestEnvironment{};
  auto settings = Settings{env.dir()};
  content(env);
  writeNative(env, "source.vmf", source);
  const auto manyParts = mdl::test::SyntheticBodyProp{
    std::vector<std::vector<bool>>(17, std::vector<bool>{false}),
    std::vector<uint32_t>(17, 0)};
  writeNative(env, "assets/models/props/many.mdl", manyParts.mdl);
  writeNative(env, "assets/models/props/many.vvd", manyParts.vvd);
  writeNative(env, "assets/models/props/many.dx90.vtx", manyParts.vtx);
  const auto variants = appearanceModel();
  writeNative(env, "assets/models/props/variants.mdl", variants.mdl);
  writeNative(env, "assets/models/props/variants.vvd", variants.vvd);
  writeNative(env, "assets/models/props/variants.dx90.vtx", variants.vtx);
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto environment = app.environmentConfig();
  environment.defaultAssetFolderPaths.push_back(env.dir());
  auto document = MapDocument::loadDocument(
                    environment,
                    mdl::QuakeGameInfo,
                    mdl::MapFormat::SourceVMF,
                    vm::bbox3d{8192},
                    env.dir() / "source.vmf",
                    app.taskManager(),
                    app.glManager().resourceManager())
                  | kdl::value();
  auto& map = document->map();
  definitions(map);
  map.setIsCommandCollationEnabled(false);
  auto* prop = map.worldNode().defaultLayer()->children().front();
  mdl::selectNodes(map, {prop});
  REQUIRE(mdl::replaceSelectedSourcePropModel(map, "models/props/variants.mdl"));
  loadSync(map, "models/props/variants.mdl");
  loadSync(map, "models/props/new.mdl");
  const auto original = map.vmfScene()->serialize(map.worldNode());
  auto owner = QWidget{};
  auto browser = SourcePropBrowser{
    app, *document, [](const auto&) { return vm::vec3d{64, 0, 0}; }, &owner};
  waitForCatalogue(browser);
  auto* read = widget<QPushButton>(browser, "sourcePropReadSelection");
  auto* apply = widget<QPushButton>(browser, "sourcePropAppearance");
  auto* skin = widget<QSpinBox>(browser, "sourcePropPreviewSkin");
  auto* body = widget<QSpinBox>(browser, "sourcePropBody");
  read->click();
  REQUIRE(apply->isEnabled());
  skin->setValue(1);
  body->setValue(3);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  apply->pressed();
  body->setValue(2);
  apply->clicked();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  body->setValue(3);
  apply->pressed();
  mdl::deselectAll(map);
  apply->clicked();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  mdl::selectNodes(map, {prop});
  apply->click();
  REQUIRE(*mdl::selectedSourceProp(map)->entity().property("skin") == "1");
  REQUIRE(*mdl::selectedSourceProp(map)->entity().property("body") == "3");
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  read->click();
  CHECK(skin->value() == 0);
  CHECK(body->value() == 0);
  skin->setValue(2);
  CHECK_FALSE(apply->isEnabled());
  CHECK_FALSE(widget<QPushButton>(browser, "sourcePropPlace")->isEnabled());
  apply->pressed();
  apply->clicked();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  skin->setValue(1);
  body->setValue(3);
  widget<QPushButton>(browser, "sourcePropPlace")->click();
  REQUIRE(map.worldNode().defaultLayer()->children().size() == 2);
  CHECK(*mdl::selectedSourceProp(map)->entity().property("skin") == "1");
  CHECK(*mdl::selectedSourceProp(map)->entity().property("body") == "3");
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  mdl::selectNodes(map, {prop});
  browser.selectModelPath("models/props/new.mdl");
  CHECK_FALSE(apply->isEnabled()); // A different staged asset cannot recolor this prop.
  widget<QPushButton>(browser, "sourcePropReplace")->click();
  REQUIRE(
    *mdl::selectedSourceProp(map)->entity().property("model") == "models/props/new.mdl");
  CHECK(*mdl::selectedSourceProp(map)->entity().property("skin") == "0");
  CHECK(*mdl::selectedSourceProp(map)->entity().property("body") == "0");
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  if (std::getenv("SOURCEBROOM_PROP_APPEARANCE_CONTROL"))
  {
    read->click();
    skin->setValue(1);
    body->setValue(1);
    auto* preview = widget<QOpenGLWidget>(browser, "sourceModelPreview");
    auto swaps = QSignalSpy{preview, &QOpenGLWidget::frameSwapped};
    browser.show();
    REQUIRE(
      QTest::qWaitFor(
        [&] {
          preview->update(); // Exercise prepared frames, not only the first upload paint.
          return preview->isValid() && swaps.count() >= 3;
        },
        10000));
    const auto image = preview->grabFramebuffer();
    REQUIRE_FALSE(image.isNull());
    auto changed = size_t{0};
    const auto background = image.pixelColor(0, 0);
    for (auto y = 0; y < image.height(); y += 4)
    {
      for (auto x = 0; x < image.width(); x += 4)
      {
        changed += image.pixelColor(x, y) != background;
      }
    }
    CHECK(changed > 20);
    if (const auto* frame = std::getenv("SOURCEBROOM_PROP_APPEARANCE_FRAME"))
    {
      REQUIRE(image.save(QString::fromLocal8Bit(frame)));
    }
    auto* yaw = widget<QDoubleSpinBox>(browser, "sourcePropPlacementYaw");
    const auto beforeYaw = swaps.count();
    yaw->setValue(90.0);
    REQUIRE(
      QTest::qWaitFor(
        [&] {
          preview->update();
          return swaps.count() >= beforeYaw + 3;
        },
        10000));
    const auto turned = preview->grabFramebuffer();
    REQUIRE(turned.size() == image.size());
    auto yawPixels = size_t{0};
    for (auto y = 0; y < image.height(); y += 4)
    {
      for (auto x = 0; x < image.width(); x += 4)
      {
        yawPixels += image.pixelColor(x, y) != turned.pixelColor(x, y);
      }
    }
    CHECK(yawPixels > 20);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    CHECK(*mdl::selectedSourceProp(map)->entity().property("angles") == "0 45 0");
    if (const auto* frame = std::getenv("SOURCEBROOM_PROP_YAW_FRAME"))
    {
      REQUIRE(turned.save(QString::fromLocal8Bit(frame)));
    }
    std::cout << "PROP_YAW changed_pixels=" << yawPixels << " yaw=90\n";
    apply->click();
    CHECK(*mdl::selectedSourceProp(map)->entity().property("skin") == "1");
    CHECK(*mdl::selectedSourceProp(map)->entity().property("body") == "1");
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    std::cout << "PROP_APPEARANCE swaps=" << swaps.count()
              << " changed_pixels=" << changed << " skin=1 body=1 native_undo_exact=1\n";
    browser.hide();
  }
  loadSync(map, "models/props/many.mdl");
  browser.selectModelPath("models/props/many.mdl");
  const auto info = widget<QLabel>(browser, "sourcePropAppearanceInfo")->text();
  CHECK(info.contains("17 body parts"));
  CHECK_FALSE(info.contains("body / base"));
  CHECK(info.size() < 512);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  read->click();
  apply->pressed();
  REQUIRE(document
            ->load(
              environment,
              mdl::QuakeGameInfo,
              mdl::MapFormat::SourceVMF,
              vm::bbox3d{8192},
              env.dir() / "source.vmf",
              true)
            .is_success());
  apply->clicked();
  CHECK_FALSE(apply->isEnabled());
  CHECK(skin->value() == 0);
  CHECK(body->value() == 0);
  CHECK(widget<QDoubleSpinBox>(browser, "sourcePropPlacementYaw")->value() == 0.0);
  CHECK(widget<QLineEdit>(browser, "sourcePropPath")->text().isEmpty());
  const auto& previewMap = document->map();
  CHECK(previewMap.vmfScene()->serialize(previewMap.worldNode()) == source);
}

TEST_CASE(
  "Source prop browser named body parts preserve packed digits and native history")
{
  auto env = fs::TestEnvironment{};
  auto settings = Settings{env.dir()};
  content(env);
  auto parts = std::vector<std::vector<bool>>(257, {false});
  auto bases = std::vector<uint32_t>(257, 0);
  parts.front() = {false, true};
  parts.back() = {false, true};
  bases.front() = 1;
  bases.back() = 2;
  const auto store =
    [&](const std::string& name, const mdl::test::SyntheticBodyProp& model) {
      const auto base = "assets/models/props/" + name;
      writeNative(env, base + ".mdl", model.mdl);
      writeNative(env, base + ".vvd", model.vvd);
      writeNative(env, base + ".dx90.vtx", model.vtx);
    };
  store("large", mdl::test::SyntheticBodyProp{parts, bases});
  store("alias", mdl::test::SyntheticBodyProp{{{false, true}, {false, true}}, {1, 1}});
  store("carry", mdl::test::SyntheticBodyProp{{{false, true}, {false, true}}, {2, 3}});
  store(
    "overflow",
    mdl::test::SyntheticBodyProp{
      {{false}, {false, true}}, {0, uint32_t(std::numeric_limits<int>::max())}});
  auto unnamed = mdl::test::SyntheticBodyProp{};
  mdl::test::put(unnamed.mdl, unnamed.bodies[0], std::numeric_limits<uint32_t>::max());
  unnamed.mdl.replace(unnamed.models[0][0], 64, std::string(64, 'x'));
  store("unnamed", unnamed);
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto environment = app.environmentConfig();
  environment.defaultAssetFolderPaths.push_back(env.dir());
  auto document = MapDocument::loadDocument(
                    environment,
                    mdl::QuakeGameInfo,
                    mdl::MapFormat::SourceVMF,
                    vm::bbox3d{8192},
                    env.dir() / "source.vmf",
                    app.taskManager(),
                    app.glManager().resourceManager())
                  | kdl::value();
  auto& map = document->map();
  definitions(map);
  map.setIsCommandCollationEnabled(false);
  auto* prop = map.worldNode().defaultLayer()->children().front();
  mdl::selectNodes(map, {prop});
  for (const auto* name : {"large", "alias", "carry", "overflow", "unnamed"})
  {
    loadSync(map, std::string{"models/props/"} + name + ".mdl");
  }
  const auto original = map.vmfScene()->serialize(map.worldNode());
  const auto count = map.modificationCount();
  auto owner = QWidget{};
  auto browser = SourcePropBrowser{
    app, *document, [](const auto&) { return vm::vec3d{64, 0, 0}; }, &owner};
  waitForCatalogue(browser);
  auto* part = widget<QComboBox>(browser, "sourcePropBodyPart");
  auto* choice = widget<QComboBox>(browser, "sourcePropBodyChoice");
  auto* body = widget<QSpinBox>(browser, "sourcePropBody");
  auto* apply = widget<QPushButton>(browser, "sourcePropAppearance");
  browser.selectModelPath("models/props/large.mdl");
  SECTION(
    "all parts are reachable, fixed base-zero parts preserve both high and low digits")
  {
    REQUIRE(part->count() == 257);
    CHECK(part->maxVisibleItems() <= 16);
    CHECK(choice->maxVisibleItems() <= 16);
    CHECK(part->itemText(256).contains("Part 256"));
    body->setValue(3);
    part->setCurrentIndex(128);
    REQUIRE(choice->count() == 1);
    CHECK_FALSE(choice->isEnabled());
    CHECK(body->value() == 3);
    part->setCurrentIndex(256);
    CHECK(choice->currentIndex() == 1);
    CHECK(choice->currentText().contains("Blank"));
    choice->setCurrentIndex(0);
    CHECK(body->value() == 1);
    part->setCurrentIndex(0);
    CHECK(choice->currentIndex() == 1);
    choice->setCurrentIndex(0);
    CHECK(body->value() == 0);
    body->setValue(7); // Preserve the unrepresented high quotient too.
    choice->setCurrentIndex(0);
    CHECK(body->value() == 6);
    part->setCurrentIndex(256);
    CHECK(choice->currentIndex() == 1);
    choice->setCurrentIndex(0);
    CHECK(body->value() == 4);
  }
  SECTION(
    "same-path ready-to-ready remount refreshes names without changing selected part")
  {
    part->setCurrentIndex(256);
    body->setValue(3);
    REQUIRE(part->currentIndex() == 256);
    REQUIRE(part->currentText().contains("Part 256"));
    REQUIRE(choice->currentText().contains("Blank"));
    auto renamed = mdl::test::SyntheticBodyProp{parts, bases};
    // Fixed-width substitutions keep all tables, part counts and body digits identical.
    const auto oldName = renamed.mdl.find("Part 256");
    REQUIRE(oldName != std::string::npos);
    renamed.mdl.replace(oldName, 8, "New tail");
    renamed.mdl.replace(renamed.models[256][1], 5, "Empty");
    store("large", renamed);
    env.createDirectory("remounted");
    map.setGamePath(env.dir() / "remounted");
    loadSync(map, "models/props/large.mdl");
    const auto fresh = mdl::sourcePropAppearanceOptions(map, "models/props/large.mdl");
    REQUIRE(fresh.is_success());
    REQUIRE(fresh.value().bodyParts.size() == 257);
    REQUIRE(fresh.value().bodyParts[256].name == "New tail");
    REQUIRE(fresh.value().bodyParts[256].choiceNames[1] == "Empty");
    REQUIRE(part->currentIndex() == 256);
    REQUIRE(part->currentText().contains("Part 256"));
    // CPU metadata is already ready before the replacement catalogue publishes.
    // Automatic same-map remount preserves the staged values/selected part, but
    // keeps all actions frozen until the new complete catalogue is consumed.
    CHECK_FALSE(browser.catalogueReady());
    CHECK_FALSE(apply->isEnabled());
    waitForCatalogue(browser);
    browser.selectModelPath("models/props/large.mdl");
    CHECK(part->currentIndex() == 256);
    CHECK(part->currentText().contains("New tail"));
    CHECK_FALSE(part->currentText().contains("Part 256"));
    CHECK(choice->currentIndex() == 1);
    CHECK(choice->currentText().contains("Empty"));
    CHECK(body->value() == 3);
  }
  SECTION("successive remounts preserve the selected part before CPU metadata is ready")
  {
    part->setCurrentIndex(256);
    body->setValue(3);
    widget<QSpinBox>(browser, "sourcePropPreviewSkin")->setValue(1);
    for (const auto* folder : {"remount-one", "remount-two"})
    {
      env.createDirectory(folder);
      map.setGamePath(env.dir() / folder);
      waitForCatalogue(browser);
      REQUIRE(mdl::sourcePropAppearanceOptions(map, "models/props/large.mdl").is_error());
      CHECK(part->currentIndex() == -1);
      CHECK_FALSE(apply->isEnabled());
    }
    loadSync(map, "models/props/large.mdl");
    browser.selectModelPath("models/props/large.mdl");
    CHECK(part->currentIndex() == 256);
    CHECK(choice->currentIndex() == 1);
    CHECK(body->value() == 3);
    CHECK(widget<QSpinBox>(browser, "sourcePropPreviewSkin")->value() == 1);
  }
  SECTION("aliases and noncanonical carries refuse rather than altering another digit")
  {
    for (const auto* name : {"alias", "carry"})
    {
      browser.selectModelPath(std::string{"models/props/"} + name + ".mdl");
      body->setValue(3);
      part->setCurrentIndex(0);
      REQUIRE(choice->currentIndex() == 1);
      choice->setCurrentIndex(0); // Programmatic signals must also revalidate.
      CHECK(body->value() == 3);
      CHECK(choice->currentIndex() == 1);
    }
  }
  SECTION("overflow refuses, while a representable boundary value stays synchronized")
  {
    browser.selectModelPath("models/props/overflow.mdl");
    body->setValue(1);
    part->setCurrentIndex(1);
    choice->setCurrentIndex(1);
    CHECK(body->value() == 1);
    CHECK(choice->currentIndex() == 0);
    body->setValue(0);
    choice->setCurrentIndex(1);
    CHECK(body->value() == std::numeric_limits<int>::max());
    CHECK(choice->currentIndex() == 1);
  }
  SECTION("malformed display names fall back to ordinals through production transport")
  {
    browser.selectModelPath("models/props/unnamed.mdl");
    CHECK(part->itemText(0) == "Part 1");
    CHECK(choice->itemText(0) == "Choice 0");
    CHECK(choice->itemText(1).contains("Choice 1"));
    const auto options = mdl::sourcePropAppearanceOptions(map, "models/props/large.mdl");
    REQUIRE(options.is_success());
    CHECK(options.value().bodyParts[256].name == "Part 256");
    CHECK(
      options.value().bodyParts[0].choiceNames
      == std::vector<std::string>{"Choice 0", "Blank"});
  }
  SECTION(
    "named staging invalidates pressed apply, then explicit apply and place undo exactly")
  {
    REQUIRE(mdl::replaceSelectedSourcePropModel(map, "models/props/large.mdl"));
    const auto before = map.vmfScene()->serialize(map.worldNode());
    const auto beforeCount = map.modificationCount();
    widget<QPushButton>(browser, "sourcePropReadSelection")->click();
    REQUIRE(apply->isEnabled());
    apply->click(); // Existing default no-op keeps exact bytes/history.
    CHECK(map.modificationCount() == beforeCount);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == before);
    apply->pressed();
    choice->setCurrentIndex(1);
    apply->clicked();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == before);
    apply->click();
    CHECK(*mdl::selectedSourceProp(map)->entity().property("body") == "1");
    const auto applied = map.vmfScene()->serialize(map.worldNode());
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == before);
    map.redoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == applied);
    map.undoCommand();
    widget<QPushButton>(browser, "sourcePropPlace")->click();
    CHECK(*mdl::selectedSourceProp(map)->entity().property("body") == "1");
    const auto placed = map.vmfScene()->serialize(map.worldNode());
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == before);
    map.redoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == placed);
    map.undoCommand();
    map.undoCommand(); // Model replacement.
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    return;
  }
  SECTION("part navigation, hide and read-only reload invalidate pressed placement")
  {
    auto* place = widget<QPushButton>(browser, "sourcePropPlace");
    REQUIRE(place->isEnabled());
    place->pressed();
    part->setCurrentIndex(256);
    place->clicked();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    place->pressed();
    auto hidden = QHideEvent{};
    QCoreApplication::sendEvent(&browser, &hidden);
    place->clicked();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    place->pressed();
    REQUIRE(document
              ->load(
                environment,
                mdl::QuakeGameInfo,
                mdl::MapFormat::SourceVMF,
                vm::bbox3d{8192},
                env.dir() / "source.vmf",
                true)
              .is_success());
    place->clicked();
    CHECK_FALSE(place->isEnabled());
    CHECK(part->count() == 0);
    CHECK(choice->count() == 0);
    CHECK(body->value() == 0);
    CHECK(document->map().isReadOnlyVmfPreview());
    CHECK(document->map().vmfScene()->serialize(document->map().worldNode()) == original);
    return;
  }
  SECTION(
    "busy, missing and unsupported assets retain the map; refresh clears old controls")
  {
    map.startTransaction("Busy", mdl::TransactionScope::LongRunning);
    choice->setCurrentIndex(1);
    widget<QPushButton>(browser, "sourcePropPlace")->click();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    map.cancelTransaction();
    for (const auto* path : {"models/missing.mdl", "models/props/not_source.mdl"})
    {
      browser.selectModelPath(path);
      CHECK(part->count() == 0);
      CHECK(choice->count() == 0);
      CHECK_FALSE(choice->isEnabled());
      CHECK_FALSE(widget<QPushButton>(browser, "sourcePropPlace")->isEnabled());
    }
    browser.selectModelPath("models/props/large.mdl");
    auto* place = widget<QPushButton>(browser, "sourcePropPlace");
    REQUIRE(place->isEnabled());
    place->pressed();
    widget<QPushButton>(browser, "sourcePropRefresh")->click();
    place->clicked();
    CHECK(part->count() == 0);
    CHECK(choice->count() == 0);
    CHECK(body->value() == 0);
  }
  CHECK(map.modificationCount() == count);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
}

TEST_CASE("Source prop browser catalogue profiling opt-in", "[.][SourcePropProfile]")
{
  auto env = fs::TestEnvironment{};
  auto settings = Settings{env.dir()};
  content(env);
  constexpr auto count = 8192;
  for (auto i = 0; i < count; ++i)
  {
    const auto folder = "assets/models/profile/folder_" + std::to_string(i % 64);
    env.createDirectory(folder);
    env.createFile(folder + "/model_" + std::to_string(i) + ".mdl", "metadata only");
  }
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto environment = app.environmentConfig();
  environment.defaultAssetFolderPaths.push_back(env.dir());
  auto document = MapDocument::loadDocument(
                    environment,
                    mdl::QuakeGameInfo,
                    mdl::MapFormat::SourceVMF,
                    vm::bbox3d{8192},
                    env.dir() / "source.vmf",
                    app.taskManager(),
                    app.glManager().resourceManager())
                  | kdl::value();
  const auto original =
    document->map().vmfScene()->serialize(document->map().worldNode());
  auto owner = QWidget{};
  auto elapsed = QElapsedTimer{};
  elapsed.start();
  auto browser = SourcePropBrowser{app, *document, {}, &owner};
  const auto constructionMs = elapsed.elapsed();
  waitForCatalogue(browser);
  const auto readyMs = elapsed.elapsed();
  auto* search = widget<QLineEdit>(browser, "sourcePropSearch");
  auto* list = widget<QAbstractItemView>(browser, "sourcePropModels");
  REQUIRE(list->model()->rowCount() == count + 3);
  elapsed.restart();
  for (auto i = 0; i < 8; ++i)
  {
    search->setText("PROFILE model_");
    CHECK(list->model()->rowCount() == count);
    search->setText("model_1234");
    CHECK(list->model()->rowCount() == 1);
    search->clear();
    CHECK(list->model()->rowCount() == count + 3);
  }
  const auto filterMs = elapsed.elapsed();
  CHECK(document->map().vmfScene()->serialize(document->map().worldNode()) == original);
  std::cout << "Source prop catalogue: " << count + 3 << " names, construction "
            << constructionMs << "ms, async catalogue ready " << readyMs
            << "ms, 24 filter changes " << filterMs << "ms\n";
}

TEST_CASE("Source prop placement bounds are explicit fresh preview geometry only")
{
  auto env = fs::TestEnvironment{};
  auto settings = Settings{env.dir()};
  content(env);
  writeNative(env, "source.vmf", source);
  const auto variants = appearanceModel();
  writeNative(env, "assets/models/props/variants.mdl", variants.mdl);
  writeNative(env, "assets/models/props/variants.vvd", variants.vvd);
  writeNative(env, "assets/models/props/variants.dx90.vtx", variants.vtx);
  for (const auto* name : {"point", "line", "outside", "nonfinite"})
  {
    auto invalid = mdl::test::SyntheticProp{};
    for (size_t i = 0; i < 4; ++i)
    {
      const auto x = std::string_view{name} == "point" ? 0.0f : float(i);
      const auto y = std::string_view{name} == "outside" ? 9000.0f + float(i % 2)
                     : std::string_view{name} == "nonfinite"
                       ? std::numeric_limits<float>::infinity()
                       : 0.0f;
      mdl::test::put(invalid.vvd, 64 + i * 48 + 16, std::bit_cast<uint32_t>(x));
      mdl::test::put(invalid.vvd, 64 + i * 48 + 20, std::bit_cast<uint32_t>(y));
    }
    const auto base = std::string{"assets/models/props/"} + name;
    writeNative(env, base + ".mdl", invalid.mdl);
    writeNative(env, base + ".vvd", invalid.vvd);
    writeNative(env, base + ".dx90.vtx", invalid.vtx);
  }
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto environment = app.environmentConfig();
  environment.defaultAssetFolderPaths.push_back(env.dir());
  auto document = MapDocument::loadDocument(
                    environment,
                    mdl::QuakeGameInfo,
                    mdl::MapFormat::SourceVMF,
                    vm::bbox3d{8192},
                    env.dir() / "source.vmf",
                    app.taskManager(),
                    app.glManager().resourceManager())
                  | kdl::value();
  auto& map = document->map();
  definitions(map);
  map.setIsCommandCollationEnabled(false);
  const auto original = map.vmfScene()->serialize(map.worldNode());
  const auto count = map.modificationCount();
  const auto model = std::filesystem::path{"models/props/variants.mdl"};
  SECTION("yaw rotates an asymmetric off-origin FGD box around the entity origin")
  {
    auto values = std::vector<mdl::EntityDefinition>{mdl::EntityDefinition{
      .name = "prop_static",
      .pointEntityDefinition =
        mdl::PointEntityDefinition{.bounds = vm::bbox3d{{10, 20, -2}, {30, 60, 6}}}}};
    map.entityDefinitionManager().setDefinitions(std::move(values));
    const auto zero = mdl::sourcePropPlacementBounds(map, "prop_static", model);
    REQUIRE(zero.is_success());
    CHECK(zero.value() == vm::bbox3d{{10, 20, -2}, {30, 60, 6}});
    for (const auto yaw : {90.0, -90.0, 37.25, -180.0, 360.0})
    {
      const auto result =
        mdl::sourcePropPlacementBounds(map, "prop_static", model, false, 0, yaw);
      REQUIRE(result.is_success());
      const auto radians = yaw * std::acos(-1.0) / 180.0;
      auto minX = std::numeric_limits<double>::infinity();
      auto minY = minX;
      auto maxX = -minX;
      auto maxY = -minY;
      for (const auto x : {10.0, 30.0})
      {
        for (const auto y : {20.0, 60.0})
        {
          const auto rx = x * std::cos(radians) - y * std::sin(radians);
          const auto ry = x * std::sin(radians) + y * std::cos(radians);
          minX = std::min(minX, rx);
          minY = std::min(minY, ry);
          maxX = std::max(maxX, rx);
          maxY = std::max(maxY, ry);
        }
      }
      CHECK(std::abs(result.value().min.x() - minX) < 1e-9);
      CHECK(std::abs(result.value().min.y() - minY) < 1e-9);
      CHECK(std::abs(result.value().max.x() - maxX) < 1e-9);
      CHECK(std::abs(result.value().max.y() - maxY) < 1e-9);
      CHECK(result.value().min.z() == -2);
      CHECK(result.value().max.z() == 6);
    }
    for (const auto yaw :
         {std::numeric_limits<double>::quiet_NaN(),
          std::numeric_limits<double>::infinity(),
          361.0,
          -361.0})
    {
      CHECK(
        mdl::sourcePropPlacementBounds(map, "prop_static", model, false, 0, yaw)
          .is_error());
    }
    return;
  }
  SECTION("missing pending and unsupported opt-in bounds never fall back")
  {
    for (const auto& path :
         {model,
          std::filesystem::path{"models/missing.mdl"},
          std::filesystem::path{"models/props/not_source.mdl"}})
    {
      CHECK(
        mdl::sourcePropPlacementBounds(map, "prop_static", path).value()
        == vm::bbox3d{8});
      CHECK(mdl::sourcePropPlacementBounds(map, "prop_static", path, true).is_error());
    }
    CHECK(map.modificationCount() == count);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  }
  SECTION("point line nonfinite and outside-envelope preview bounds refuse")
  {
    for (const auto* name : {"point", "line", "outside", "nonfinite"})
    {
      const auto path =
        std::filesystem::path{std::string{"models/props/"} + name + ".mdl"};
      const auto* resource = map.entityModelManager().model(path);
      REQUIRE(resource);
      const_cast<mdl::EntityModelDataResource&>(resource->dataResource()).loadSync();
      CHECK(mdl::sourcePropPlacementBounds(map, "prop_dynamic", path, true).is_error());
    }
    CHECK(map.modificationCount() == count);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  }
  SECTION("cardinal yaw stays exact at the preview envelope and wraps to identity")
  {
    const auto edgeBounds = vm::bbox3d{{-8192, -8192, -1}, {8192, 8192, 1}};
    map.entityDefinitionManager().setDefinitions({mdl::EntityDefinition{
      .name = "prop_static",
      .pointEntityDefinition = mdl::PointEntityDefinition{.bounds = edgeBounds}}});
    for (const auto yaw : {-360.0, -270.0, -180.0, -90.0, 0.0, 90.0, 180.0, 270.0, 360.0})
    {
      const auto result =
        mdl::sourcePropPlacementBounds(map, "prop_static", model, false, 0, yaw);
      REQUIRE(result.is_success());
      CHECK(result.value() == edgeBounds);
    }
    CHECK(
      mdl::sourcePropPlacementRotation(90.0) * vm::vec3d{10, 20, 3}
      == vm::vec3d{-20, 10, 3});
    CHECK(
      mdl::sourcePropPlacementRotation(-90.0) * vm::vec3d{10, 20, 3}
      == vm::vec3d{20, -10, 3});
    CHECK(
      mdl::sourcePropPlacementRotation(180.0) * vm::vec3d{10, 20, 3}
      == vm::vec3d{-10, -20, 3});
    const auto farBounds = vm::bbox3d{{9000, 0, -2}, {9008, 8, 2}};
    map.entityDefinitionManager().setDefinitions({mdl::EntityDefinition{
      .name = "prop_static",
      .pointEntityDefinition = mdl::PointEntityDefinition{.bounds = farBounds}}});
    for (const auto yaw : {-360.0, 0.0, 360.0})
    {
      const auto result =
        mdl::sourcePropPlacementBounds(map, "prop_static", model, false, 0, yaw);
      REQUIRE(result.is_success());
      CHECK(result.value() == farBounds);
    }
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    return;
  }
  SECTION("cardinal model bounds retain exact envelope admission")
  {
    auto edge = mdl::test::SyntheticProp{};
    const auto points = std::array<vm::vec3f, 4>{
      vm::vec3f{-8192, -8192, 0}, {8192, -8192, 0}, {8192, 8192, 0}, {-8192, 8192, 0}};
    for (size_t i = 0; i < points.size(); ++i)
    {
      for (size_t axis = 0; axis < 3; ++axis)
      {
        mdl::test::put(
          edge.vvd,
          64 + i * 48 + 16 + axis * 4,
          std::bit_cast<uint32_t>(points[i][axis]));
      }
    }
    writeNative(env, "assets/models/props/edge.mdl", edge.mdl);
    writeNative(env, "assets/models/props/edge.vvd", edge.vvd);
    writeNative(env, "assets/models/props/edge.dx90.vtx", edge.vtx);
    const auto path = std::filesystem::path{"models/props/edge.mdl"};
    loadSync(map, path);
    const auto expected = vm::bbox3d{{-8192, -8192, 0}, {8192, 8192, 0}};
    for (const auto yaw : {-180.0, -90.0, 0.0, 90.0, 180.0})
    {
      const auto result =
        mdl::sourcePropPlacementBounds(map, "prop_static", path, true, 0, yaw);
      REQUIRE(result.is_success());
      CHECK(result.value() == expected);
    }
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    return;
  }
  loadSync(map, model);
  auto received = std::optional<vm::bbox3d>{};
  auto calls = 0;
  auto duringPosition = std::function<void()>{};
  auto owner = QWidget{};
  auto browser = SourcePropBrowser{
    app,
    *document,
    [&](const auto& bounds) {
      received = bounds;
      ++calls;
      if (duringPosition)
      {
        duringPosition();
      }
      return vm::vec3d{64, 96, 32};
    },
    &owner};
  waitForCatalogue(browser);
  browser.selectModelPath(model);
  auto* useBounds = widget<QCheckBox>(browser, "sourcePropModelBounds");
  auto* place = widget<QPushButton>(browser, "sourcePropPlace");
  auto* classes = widget<QComboBox>(browser, "sourcePropClass");
  classes->setCurrentIndex(classes->findData("prop_static"));
  widget<QSpinBox>(browser, "sourcePropPreviewSkin")->setValue(1);
  widget<QSpinBox>(browser, "sourcePropBody")->setValue(3);
  REQUIRE(place->isEnabled());
  CHECK_FALSE(useBounds->isChecked());
  SECTION("Ground without a callback refuses rather than using legacy placement")
  {
    auto* ground = widget<QCheckBox>(browser, "sourcePropGroundSupport");
    CHECK_FALSE(ground->isChecked());
    place->pressed();
    ground->setChecked(true);
    place->clicked();
    CHECK_FALSE(place->isEnabled());
    CHECK(calls == 0);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    ground->setChecked(false);
    CHECK(place->isEnabled());
  }
  SECTION("selected-body off-origin surface bounds rotate without recentering")
  {
    const auto originalBounds =
      mdl::sourcePropPlacementBounds(map, "prop_static", model, true, 3).value();
    CHECK(originalBounds.min.x() > 0.0);
    const auto plus =
      mdl::sourcePropPlacementBounds(map, "prop_static", model, true, 3, 90.0).value();
    const auto minus =
      mdl::sourcePropPlacementBounds(map, "prop_static", model, true, 3, -90.0).value();
    CHECK(std::abs(plus.min.x() + originalBounds.max.y()) < 1e-9);
    CHECK(std::abs(plus.max.x() + originalBounds.min.y()) < 1e-9);
    CHECK(std::abs(plus.min.y() - originalBounds.min.x()) < 1e-9);
    CHECK(std::abs(plus.max.y() - originalBounds.max.x()) < 1e-9);
    CHECK(std::abs(minus.min.x() - originalBounds.min.y()) < 1e-9);
    CHECK(std::abs(minus.max.x() - originalBounds.max.y()) < 1e-9);
    CHECK(std::abs(minus.min.y() + originalBounds.max.x()) < 1e-9);
    CHECK(std::abs(minus.max.y() + originalBounds.min.x()) < 1e-9);
    CHECK(
      mdl::sourcePropPlacementBounds(map, "prop_static", model, true, 3, 360.0).value()
      == originalBounds);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  }
  SECTION("yaw staging turns only the preview and rejects stale presses and reentry")
  {
    auto* yaw = widget<QDoubleSpinBox>(browser, "sourcePropPlacementYaw");
    auto* preview = widget<SourceModelPreview>(browser, "sourceModelPreview");
    CHECK(yaw->value() == 0.0);
    place->pressed();
    yaw->setValue(90.0);
    CHECK(preview->placementYaw() == 90.0);
    preview->resetView();
    CHECK(preview->placementYaw() == 90.0);
    place->clicked();
    CHECK(calls == 0);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    useBounds->setChecked(true);
    duringPosition = [&] { yaw->setValue(-90.0); };
    place->click();
    CHECK(calls == 1);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    duringPosition = {};
    place->click();
    REQUIRE(received);
    CHECK(
      *received
      == mdl::sourcePropPlacementBounds(map, "prop_static", model, true, 3, -90.0)
           .value());
    const auto* added = mdl::selectedSourceProp(map);
    REQUIRE(added);
    REQUIRE(added->entity().property("angles"));
    CHECK(*added->entity().property("angles") == "0 -90 0");
    map.undoCommand();
  }
  SECTION("default class bounds and opt-in selected-body union keep exact native history")
  {
    for (const auto optIn : {false, true})
    {
      useBounds->setChecked(optIn);
      place->click();
      REQUIRE(received);
      const auto expected =
        mdl::sourcePropPlacementBounds(map, "prop_static", model, optIn, 3);
      REQUIRE(expected.is_success());
      CHECK(*received == expected.value());
      if (optIn)
      {
        const auto* data = map.entityModelManager().model(model)->data();
        CHECK(*received == vm::bbox3d{data->frame(0, 3)->bounds()});
        CHECK(*received != vm::bbox3d{8});
        CHECK(
          received->size().z() == 0); // Legitimate planar surface union, not collision.
      }
      const auto* added = mdl::selectedSourceProp(map);
      REQUIRE(added);
      CHECK(added->entity().classname() == "prop_static");
      CHECK(*added->entity().property("origin") == "64 96 32");
      CHECK(*added->entity().property("skin") == "1");
      CHECK(*added->entity().property("body") == "3");
      const auto placed = map.vmfScene()->serialize(map.worldNode());
      map.undoCommand();
      CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
      CHECK(map.modificationCount() == count);
      map.redoCommand();
      CHECK(map.vmfScene()->serialize(map.worldNode()) == placed);
      map.undoCommand();
    }
    CHECK(useBounds->toolTip().contains("not engine"));
    CHECK(useBounds->toolTip().contains("Conservative"));
  }
  SECTION("option changes hide reload and callback reentry invalidate pressed placement")
  {
    place->pressed();
    useBounds->setChecked(true);
    place->clicked();
    CHECK(calls == 0);
    place->pressed();
    auto hidden = QHideEvent{};
    QCoreApplication::sendEvent(&browser, &hidden);
    place->clicked();
    CHECK(calls == 0);
    duringPosition = [&] { useBounds->setChecked(false); };
    place->click();
    CHECK(calls == 1);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    place->pressed();
    widget<QPushButton>(browser, "sourcePropRefresh")->click();
    place->clicked();
    CHECK(calls == 1);
  }
  SECTION("busy and read-only reload refuse before callback or mutation")
  {
    useBounds->setChecked(true);
    place->pressed();
    map.startTransaction("Busy", mdl::TransactionScope::LongRunning);
    place->clicked();
    CHECK(calls == 0);
    map.cancelTransaction();
    browser.selectModelPath(model);
    place->pressed();
    REQUIRE(document
              ->load(
                environment,
                mdl::QuakeGameInfo,
                mdl::MapFormat::SourceVMF,
                vm::bbox3d{8192},
                env.dir() / "source.vmf",
                true)
              .is_success());
    place->clicked();
    CHECK(calls == 0);
    CHECK(document->map().isReadOnlyVmfPreview());
    CHECK(document->map().vmfScene()->serialize(document->map().worldNode()) == original);
    return;
  }
  CHECK(map.modificationCount() == count);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
}

TEST_CASE("Source prop Ground support centers strict bounds without grid snapping")
{
  const auto world = vm::bbox3d{8192};
  const auto polygon = std::vector<vm::vec3d>{
    {-100, 0, 0.125}, {0, -100, 0.125}, {100, 0, 0.125}, {0, 100, 0.125}};
  const auto ray = vm::ray3d{{7.25, -3.5, 100.125}, {0, 0, -1}};
  const auto normal = vm::vec3d{0, 0, 1};
  const auto local = vm::bbox3d{{10, 20, -2}, {30, 60, 6}};
  SECTION("asymmetric yaw boxes retain exact bottom contact and centered XY")
  {
    for (const auto yaw : {0.0, 90.0, -90.0, 180.0, 37.25})
    {
      const auto bounds = local.transform(mdl::sourcePropPlacementRotation(yaw));
      const auto position =
        mdl::sourcePropGroundPosition(bounds, world, ray, normal, polygon, 100);
      REQUIRE(position);
      CHECK(std::abs((bounds.center() + *position).x() - 7.25) < 1e-10);
      CHECK(std::abs((bounds.center() + *position).y() + 3.5) < 1e-10);
      CHECK(bounds.min.z() + position->z() == 0.125);
    }
    REQUIRE(
      mdl::sourcePropGroundPosition(
        vm::bbox3d{{10, 20, 3}, {30, 60, 3}}, world, ray, normal, polygon, 100));
  }
  SECTION("invalid model face ray overhang and whole world escape refuse")
  {
    for (const auto bounds :
         {vm::bbox3d{{0, 0, 0}, {0, 0, 0}},
          vm::bbox3d{{0, 0, 0}, {1, 0, 1}},
          vm::bbox3d{{-100, -100, 0}, {100, 100, 1}},
          vm::bbox3d{{0, 0, 0}, {1, 1, 9000}}})
      CHECK_FALSE(
        mdl::sourcePropGroundPosition(bounds, world, ray, normal, polygon, 100));
    for (const auto n :
         {vm::vec3d{1, 0, 0}, vm::vec3d{0, 0, -1}, vm::vec3d{0, 0.1, 0.99}})
      CHECK_FALSE(mdl::sourcePropGroundPosition(local, world, ray, n, polygon, 100));
    for (const auto distance :
         {-1.0,
          std::numeric_limits<double>::infinity(),
          std::numeric_limits<double>::quiet_NaN(),
          99.0})
      CHECK_FALSE(
        mdl::sourcePropGroundPosition(local, world, ray, normal, polygon, distance));
    CHECK_FALSE(
      mdl::sourcePropGroundPosition(
        local, world, vm::ray3d{{0, 0, 1}, {0, 0, 0}}, normal, polygon, 0));
    CHECK_FALSE(mdl::sourcePropGroundPosition(local, world, ray, normal, {}, 100));
    CHECK_FALSE(
      mdl::sourcePropGroundPosition(
        local, world, ray, normal, {{0, 0, 0.125}, {1, 0, 0.125}, {2, 0, 0.125}}, 100));
    auto malformed = polygon;
    malformed[2][2] = 1;
    CHECK_FALSE(mdl::sourcePropGroundPosition(local, world, ray, normal, malformed, 100));
    auto invalid = local;
    invalid.min[0] = std::numeric_limits<double>::quiet_NaN();
    CHECK_FALSE(mdl::sourcePropGroundPosition(invalid, world, ray, normal, polygon, 100));
    invalid = local;
    invalid.min[0] = invalid.max[0] + 1;
    CHECK_FALSE(mdl::sourcePropGroundPosition(invalid, world, ray, normal, polygon, 100));
  }
}

TEST_CASE("Source prop heightfield clips native triangles over the entire footprint")
{
  const auto world = vm::bbox3d{8192};
  auto corners =
    std::vector<vm::vec3d>{{0, 0, 64}, {64, 0, 64}, {64, 64, 64}, {0, 64, 64}};
  const auto read = [&](std::string text) -> mdl::SourceDisplacement {
    const auto doc = mdl::VmfDocument::parse(std::move(text));
    for (size_t i = 0; i < doc.entries().size(); ++i)
      if (doc.decodedKey(i) == "dispinfo")
      {
        const auto mesh = mdl::SourceDisplacement::read(
          doc, *doc.entries()[i].parent, corners, {0, 0, 1}, world);
        REQUIRE(mesh);
        return *mesh;
      }
    throw std::runtime_error{"Missing synthetic displacement"};
  };
  const auto solve = [&](
                       const mdl::SourceDisplacement& mesh,
                       const vm::bbox3d& bounds,
                       const double x = 32,
                       const double y = 32) {
    const auto ray = vm::ray3d{{x, y, 512}, {0, 0, -1}};
    const auto distance = mesh.intersect(ray);
    REQUIRE(distance);
    return mdl::sourcePropHeightfieldGroundPosition(bounds, world, ray, mesh, *distance);
  };
  SECTION(
    "powers and all native start corners retain native Z and rotated asymmetric bounds")
  {
    for (const auto power : {2u, 3u, 4u})
      for (const auto start : {"[0 0 64]", "[64 0 64]", "[64 64 64]", "[0 64 64]"})
      {
        auto text = mdl::test::displacementBrushFixture(power);
        text.replace(text.find("[0 0 64]"), 8, start);
        text.insert(text.find("startposition"), "elevation 1.125 ");
        auto mesh = read(text);
        for (size_t row = 0; row < mesh.size(); ++row)
          for (size_t col = 0; col < mesh.size(); ++col)
          {
            mesh.setDistance(row, col, 2.25);
            mesh.setOffset(row, col, {0, 0, 0.375});
          }
        for (const auto yaw : {0.0, 90.0, -90.0, 180.0, 37.25})
        {
          const auto bounds = vm::bbox3d{{1, 2, -3}, {9, 14, 7}}.transform(
            mdl::sourcePropPlacementRotation(yaw));
          const auto position = solve(mesh, bounds);
          REQUIRE(position);
          CHECK(std::abs((bounds.center() + *position).x() - 32) < 1e-12);
          CHECK(std::abs((bounds.center() + *position).y() - 32) < 1e-12);
          CHECK(bounds.min.z() + position->z() == 67.75);
        }
        CHECK(solve(mesh, vm::bbox3d{{-32, -32, 0}, {32, 32, 1}}));
        CHECK_FALSE(solve(mesh, vm::bbox3d{{-32.001, -32, 0}, {32.001, 32, 1}}));
      }
  }
  SECTION("interior peak is neither cursor nor footprint corner")
  {
    auto mesh = read(mdl::test::displacementBrushFixture());
    mesh.setDistance(2, 2, 16.125);
    const auto position = solve(mesh, vm::bbox3d{{-14, -14, -2}, {14, 14, 6}}, 24, 24);
    REQUIRE(position);
    CHECK(position->z() >= 82.125);
    CHECK(std::abs(position->z() - 82.125) < 1e-10);
  }
  SECTION("edge crossing maximum is not a footprint corner or global mesh maximum")
  {
    auto mesh = read(mdl::test::displacementBrushFixture());
    mesh.setDistance(2, 2, 16);
    // Peak at (32,32) is outside x=[34,38]. Max is edge crossing (34,32).
    const auto position = solve(mesh, vm::bbox3d{{-2, -6, 0}, {2, 6, 1}}, 36, 32);
    REQUIRE(position);
    CHECK(position->z() >= 78);
    CHECK(std::abs(position->z() - 78) < 1e-10);
  }
  SECTION("alternating diagonal saddle uses production indices")
  {
    auto mesh = read(mdl::test::displacementBrushFixture());
    // Odd cell (1,0): high TR and BL share its actual diagonal.
    mesh.setDistance(0, 2, 16);
    mesh.setDistance(1, 1, 16);
    const auto position = solve(mesh, vm::bbox3d{{-0.5, -0.5, 0}, {0.5, 0.5, 1}}, 24, 8);
    REQUIRE(position);
    CHECK(position->z() >= 80);
    CHECK(std::abs(position->z() - 80) < 1e-10);
  }
  SECTION("rounded clipping endpoint ratios cannot lower the support envelope")
  {
    auto mesh = read(mdl::test::displacementBrushFixture());
    for (size_t row = 0; row < mesh.size(); ++row)
      for (size_t col = 0; col < mesh.size(); ++col)
        mesh.setDistance(row, col, col == 0 ? -64 : 8128);
    const auto d = std::numeric_limits<double>::denorm_min();
    const auto ray = vm::ray3d{{d, 32, 512}, {0, 0, -1}};
    const auto distance = mesh.intersect(ray);
    REQUIRE(distance);
    const auto bounds = vm::bbox3d{{0, -32, 0}, {2 * d, 32, 1}};
    const auto position =
      mdl::sourcePropHeightfieldGroundPosition(bounds, world, ray, mesh, *distance);
    if (position)
      CHECK(bounds.min.z() + position->z() >= 1024 * d);
  }
  SECTION("skew sloped degenerate and numerically unresolved base projections refuse")
  {
    const auto fixtureText = mdl::test::displacementBrushFixture();
    const auto ray = vm::ray3d{{32, 32, 512}, {0, 0, -1}};
    const auto originalCorners = corners;
    for (const auto badCorner :
         {vm::vec3d{72, 64, 64}, vm::vec3d{64, 64, 65}, vm::vec3d{0, 64, 64}})
    {
      corners = originalCorners;
      corners[2] = badCorner;
      const auto mesh = read(fixtureText);
      CHECK_FALSE(
        mdl::sourcePropHeightfieldGroundPosition(vm::bbox3d{4}, world, ray, mesh, 448));
    }
    corners = {{0, 0, 64}, {1e-10, 0, 64}, {1e-10, 64, 64}, {0, 64, 64}};
    CHECK_FALSE(
      mdl::sourcePropHeightfieldGroundPosition(
        vm::bbox3d{4}, world, ray, read(fixtureText), 448));
  }
  SECTION("invalid numeric bounds rays and incomplete native rows refuse")
  {
    const auto mesh = read(mdl::test::displacementBrushFixture());
    const auto ray = vm::ray3d{{32, 32, 512}, {0, 0, -1}};
    auto invalid = vm::bbox3d{4};
    invalid.min[0] = std::numeric_limits<double>::quiet_NaN();
    CHECK_FALSE(mdl::sourcePropHeightfieldGroundPosition(invalid, world, ray, mesh, 448));
    CHECK_FALSE(
      mdl::sourcePropHeightfieldGroundPosition(
        vm::bbox3d{4}, world, vm::ray3d{{32, 32, 512}, {0, 0, 0}}, mesh, 448));
    CHECK_FALSE(
      mdl::sourcePropHeightfieldGroundPosition(
        vm::bbox3d{4}, world, ray, mesh, std::numeric_limits<double>::infinity()));
    CHECK_FALSE(
      mdl::sourcePropHeightfieldGroundPosition(
        vm::bbox3d{4},
        world,
        vm::ray3d{{32, 32, 512}, {std::numeric_limits<double>::max(), 0, -1}},
        mesh,
        448));
    auto missing = mdl::test::displacementBrushFixture();
    const auto row = missing.find("row0", missing.find("distances"));
    missing.erase(row, missing.find('\n', row) - row + 1);
    CHECK_FALSE(solve(read(missing), vm::bbox3d{4}));
    for (const auto value : {"nan", "inf", "1e999"})
    {
      auto malformed = mdl::test::displacementBrushFixture();
      malformed.replace(malformed.find("0.00", malformed.find("distances")), 4, value);
      CHECK_THROWS(read(malformed));
    }
  }
  SECTION("lateral deformation world overflow and experimental powers refuse")
  {
    auto mesh = read(mdl::test::displacementBrushFixture());
    mesh.setOffset(0, 0, {0.001, 0, 0});
    CHECK_FALSE(solve(mesh, vm::bbox3d{4}));
    CHECK_FALSE(solve(read(mdl::test::displacementBrushFixture(5)), vm::bbox3d{4}));
    CHECK_FALSE(solve(
      read(mdl::test::displacementBrushFixture()),
      vm::bbox3d{{-1, -1, 0}, {1, 1, 8192}}));
  }
}

TEST_CASE("Source prop Ground terrain")
{
  auto env = fs::TestEnvironment{};
  auto settings = Settings{env.dir()};
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  const auto gameInfo =
    mdl::QuakeGameInfo; // Map borrows this through document destruction.
  auto environment = app.environmentConfig();
  const auto ray = vm::ray3d{{32, 32, 256}, {0, 0, -1}};
  const auto bounds = vm::bbox3d{8};
  const auto load = [&](const std::string& bytes) {
    writeNative(env, "t.vmf", bytes);
    return MapDocument::loadDocument(
             environment,
             gameInfo,
             mdl::MapFormat::SourceVMF,
             vm::bbox3d{8192},
             env.dir() / "t.vmf",
             app.taskManager(),
             app.glManager().resourceManager())
           | kdl::value();
  };
  SECTION("loaded powers native tables and every-sample freshness")
  {
    for (const auto power : {2u, 3u, 4u})
    {
      auto document = load(mdl::test::displacementBrushFixture(power, true));
      auto& map = document->map();
      map.setIsCommandCollationEnabled(false);
      const auto captured = mdl::sourcePropGroundSupport(map, ray, bounds);
      REQUIRE(captured);
      REQUIRE(captured->displacement);
      auto* brush =
        dynamic_cast<mdl::BrushNode*>(map.worldNode().defaultLayer()->children().front());
      REQUIRE(brush);
      const auto top = brush->brush().findFace(vm::vec3d{0, 0, 1});
      REQUIRE(top);
      mdl::selectBrushFaces(map, {mdl::BrushFaceHandle{*brush, *top}});
      REQUIRE(mdl::setSourceDisplacementDistance(map, 0, 0, 0.125));
      const auto changed = mdl::sourcePropGroundSupport(map, ray, bounds);
      REQUIRE(changed);
      CHECK(changed->position == captured->position);
      CHECK(*changed != *captured);
      map.undoCommand();
      CHECK(mdl::sourcePropGroundSupport(map, ray, bounds) == captured);
      map.redoCommand();
      CHECK(mdl::sourcePropGroundSupport(map, ray, bounds) == changed);
      mdl::deselectAll(map);
      mdl::selectNodes(map, {brush});
      mdl::duplicateSelectedNodes(map);
      REQUIRE(mdl::translateSelection(map, {0, 0, 96}));
      CHECK_FALSE(mdl::sourcePropGroundSupport(map, ray, bounds));
    }
  }
  SECTION("unchanged loaded ownership validation is read-only and repeatable")
  {
    auto document = load(mdl::test::displacementBrushFixture());
    auto& map = document->map();
    auto* brush =
      dynamic_cast<mdl::BrushNode*>(map.worldNode().defaultLayer()->children().front());
    REQUIRE(brush);
    const auto top = brush->brush().findFace(vm::vec3d{0, 0, 1});
    REQUIRE(top);
    const auto original = map.vmfScene()->serialize(map.worldNode());
    const auto count = map.modificationCount();
    const auto captured = mdl::sourcePropGroundSupport(map, ray, bounds);
    REQUIRE(captured);
    for (size_t query = 0; query < 3; ++query)
    {
      CHECK(map.vmfScene()->hasKnownOriginalDisplacementSurface(*brush, *top));
      CHECK(mdl::sourcePropGroundSupport(map, ray, bounds) == captured);
      CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
      CHECK(map.modificationCount() == count);
    }
  }
  SECTION(
    "unchanged loaded duplicate fields preserved malformed rows and owner opacity refuse")
  {
    const auto fixtureText = mdl::test::displacementBrushFixture();
    auto bad = std::vector<std::string>{};
    auto repeated = fixtureText;
    repeated.insert(repeated.find("startposition"), "flags 0 flags 0 ");
    bad.push_back(repeated);
    // offset_normals is deliberately preserved by the reader even when it
    // cannot bind numeric rows. Supply every row so count-only checks pass.
    auto malformed = fixtureText;
    malformed.insert(
      malformed.find("startposition"),
      "offset_normals { row0 \"bad\" row1 \"bad\" row2 \"bad\" row3 \"bad\" row4 \"bad\" "
      "} ");
    bad.push_back(malformed);
    auto opaqueOwner = fixtureText;
    opaqueOwner.insert(opaqueOwner.find("side {"), "future { opaque yes } ");
    bad.push_back(opaqueOwner);
    auto opaqueOtherSide = fixtureText;
    opaqueOtherSide.insert(opaqueOtherSide.find("material"), "future { opaque yes } ");
    bad.push_back(opaqueOtherSide);
    for (const auto& text : bad)
    {
      auto document = load(text);
      auto& map = document->map();
      auto* brush =
        dynamic_cast<mdl::BrushNode*>(map.worldNode().defaultLayer()->children().front());
      REQUIRE(brush);
      const auto top = brush->brush().findFace(vm::vec3d{0, 0, 1});
      REQUIRE(top);
      REQUIRE(brush->brush().face(*top).sourceDisplacement());
      const auto original = map.vmfScene()->serialize(map.worldNode());
      const auto count = map.modificationCount();
      // This genuine no-op remains legal for preservation, not Ground admission.
      CHECK_NOTHROW(map.vmfScene()->validateContents(
        *brush, mdl::NodeContents{brush->brush()}, map.worldBounds()));
      for (size_t query = 0; query < 3; ++query)
      {
        CHECK_FALSE(map.vmfScene()->hasKnownOriginalDisplacementSurface(*brush, *top));
        CHECK_FALSE(mdl::sourcePropGroundSupport(map, ray, bounds));
        CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
        CHECK(map.modificationCount() == count);
      }
    }
  }
  SECTION(
    "unknown surface flags holes constrained vertices and opaque attachments refuse")
  {
    const auto fixtureText = mdl::test::displacementBrushFixture();
    auto bad = std::vector<std::string>{};
    for (const auto field :
         {"flags 1 ",
          "subdiv 1 ",
          "future { opaque yes } ",
          "allowed_verts { 10 \"0 -1 -1 -1 -1 -1 -1 -1 -1 -1\" } "})
    {
      auto text = fixtureText;
      text.insert(text.find("startposition"), field);
      bad.push_back(std::move(text));
    }
    auto grouped = fixtureText;
    grouped.insert(grouped.find("solid"), "group { id 19\n");
    grouped.insert(grouped.find_last_of('}'), "}\n");
    bad.push_back(grouped);
    auto entity = fixtureText;
    const auto worldHeader = std::string{"world { id 1 classname worldspawn"};
    entity.replace(
      entity.find(worldHeader),
      worldHeader.size(),
      "world { id 1 classname worldspawn } entity { id 21 classname func_detail");
    bad.push_back(entity);
    auto tags = fixtureText;
    tags.replace(tags.find("row0 \"0 ", tags.find("triangle_tags")) + 6, 1, "1");
    bad.push_back(tags);
    auto missing = fixtureText;
    const auto row = missing.find("row0", missing.find("triangle_tags"));
    missing.erase(row, missing.find('\n', row) - row + 1);
    bad.push_back(missing);
    for (const auto& text : bad)
    {
      auto document = load(text);
      CHECK_FALSE(mdl::sourcePropGroundSupport(document->map(), ray, bounds));
    }
    auto complete = fixtureText;
    complete.insert(
      complete.find("startposition"),
      "flags 0 subdiv 0 allowed_verts { 10 \"-1 -1 -1 -1 -1 -1 -1 -1 -1 -1\" } ");
    auto document = load(complete);
    CHECK(mdl::sourcePropGroundSupport(document->map(), ray, bounds));
  }
}

TEST_CASE("Source prop Ground native")
{
  const auto gameInfo = mdl::QuakeGameInfo; // Outlives Map's borrowed reference.
  auto env = fs::TestEnvironment{};
  auto settings = Settings{env.dir()};
  content(env);
  const auto variants = appearanceModel();
  writeNative(env, "assets/models/props/variants.mdl", variants.mdl);
  writeNative(env, "assets/models/props/variants.vvd", variants.vvd);
  writeNative(env, "assets/models/props/variants.dx90.vtx", variants.vtx);
  const auto planes = std::array<std::string, 6>{
    "(0 0 0) (0 64 0) (0 0 64)",
    "(64 0 0) (64 0 64) (64 64 0)",
    "(0 0 0) (0 0 64) (64 0 0)",
    "(0 64 0) (64 64 0) (0 64 64)",
    "(0 0 0) (64 0 0) (0 64 0)",
    "(0 0 64) (0 64 64) (64 0 64)"};
  auto room = std::string{"world { id 1 classname worldspawn solid { id 2\n"};
  for (size_t i = 0; i < planes.size(); ++i)
    room += "side { id " + std::to_string(i + 3) + " plane \"" + planes[i]
            + "\" material \"synthetic/missing\" uaxis \"[1 0 0 0] 1\" "
              "vaxis \"[0 -1 0 0] 1\" rotation 0 }\n";
  room += "} }\n";
  writeNative(env, "source.vmf", room);
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto environment = app.environmentConfig();
  environment.defaultAssetFolderPaths.push_back(env.dir());
  auto document = MapDocument::loadDocument(
                    environment,
                    gameInfo,
                    mdl::MapFormat::SourceVMF,
                    vm::bbox3d{8192},
                    env.dir() / "source.vmf",
                    app.taskManager(),
                    app.glManager().resourceManager())
                  | kdl::value();
  auto& map = document->map();
  definitions(map);
  map.setIsCommandCollationEnabled(false);
  const auto model = std::filesystem::path{"models/props/variants.mdl"};
  loadSync(map, model);
  const auto ray = vm::ray3d{{32, 32, 256}, {0, 0, -1}};
  const auto bounds = vm::bbox3d{8};
  const auto proof = mdl::sourcePropGroundSupport(map, ray, bounds);
  REQUIRE(proof);
  CHECK(proof->position == vm::vec3d{32, 32, 72});
  auto* support = map.worldNode().defaultLayer()->children().front();
  REQUIRE(dynamic_cast<mdl::BrushNode*>(support));
  const auto* originalBrush = static_cast<const mdl::BrushNode*>(support);
  const auto originalTop = originalBrush->brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(originalTop);
  CHECK(
    proof->nativeSideBinding == originalBrush->brush().face(*originalTop).lineNumber());
  SECTION("miss wall ceiling and invalid ray refuse; loaded terrain supports")
  {
    CHECK_FALSE(
      mdl::sourcePropGroundSupport(map, vm::ray3d{{100, 100, 256}, {0, 0, -1}}, bounds));
    CHECK_FALSE(
      mdl::sourcePropGroundSupport(map, vm::ray3d{{128, 32, 32}, {-1, 0, 0}}, bounds));
    CHECK_FALSE(
      mdl::sourcePropGroundSupport(map, vm::ray3d{{32, 32, -100}, {0, 0, 1}}, bounds));
    CHECK_FALSE(
      mdl::sourcePropGroundSupport(map, vm::ray3d{{32, 32, 256}, {0, 0, 0}}, bounds));
    CHECK_FALSE(
      mdl::sourcePropGroundSupport(
        map,
        vm::ray3d{{std::numeric_limits<double>::infinity(), 32, 256}, {0, 0, -1}},
        bounds));
    writeNative(env, "terrain.vmf", mdl::test::displacementBrushFixture());
    auto terrain = MapDocument::loadDocument(
                     environment,
                     gameInfo,
                     mdl::MapFormat::SourceVMF,
                     vm::bbox3d{8192},
                     env.dir() / "terrain.vmf",
                     app.taskManager(),
                     app.glManager().resourceManager())
                   | kdl::value();
    const auto terrainProof = mdl::sourcePropGroundSupport(terrain->map(), ray, bounds);
    REQUIRE(terrainProof);
    CHECK(terrainProof->surface == mdl::SourcePropGroundSurface::Heightfield);
    REQUIRE(terrainProof->displacement);
    CHECK(terrainProof->position == vm::vec3d{32, 32, 72});
  }
  SECTION("registered created terrain captures every sample and exact history")
  {
    auto* brush = dynamic_cast<mdl::BrushNode*>(support);
    REQUIRE(brush);
    size_t top = 0;
    while (top < brush->brush().faceCount()
           && brush->brush().face(top).boundary().normal != vm::vec3d{0, 0, 1})
      ++top;
    REQUIRE(top < brush->brush().faceCount());
    mdl::selectBrushFaces(map, {mdl::BrushFaceHandle{*brush, top}});
    REQUIRE(mdl::createSourceDisplacement(map, 2));
    const auto flat = mdl::sourcePropGroundSupport(map, ray, bounds);
    REQUIRE(flat);
    REQUIRE(flat->displacement);
    CHECK(flat->surface == mdl::SourcePropGroundSurface::Heightfield);
    REQUIRE(mdl::setSourceDisplacementDistance(map, 2, 2, 16.125));
    const auto peak = mdl::sourcePropGroundSupport(map, ray, bounds);
    REQUIRE(peak);
    CHECK(peak->position.z() >= 88.125);
    CHECK(std::abs(peak->position.z() - 88.125) < 1e-10);
    CHECK(*peak != *flat);
    // Outside footprint, away from ray, below the unchanged maximum.
    REQUIRE(mdl::setSourceDisplacementDistance(map, 0, 0, 1.25));
    const auto outside = mdl::sourcePropGroundSupport(map, ray, bounds);
    REQUIRE(outside);
    CHECK(outside->position == peak->position);
    CHECK(*outside != *peak);
    map.undoCommand();
    CHECK(mdl::sourcePropGroundSupport(map, ray, bounds) == peak);
    map.redoCommand();
    CHECK(mdl::sourcePropGroundSupport(map, ray, bounds) == outside);
    REQUIRE(mdl::setSourceDisplacementAlpha(map, 0, 0, 1));
    CHECK(mdl::sourcePropGroundSupport(map, ray, bounds) != outside);
    map.undoCommand();
    mdl::deselectAll(map);
    mdl::selectNodes(map, {support});
    REQUIRE(mdl::translateSelection(map, {0, 0, 8}));
    const auto translated = mdl::sourcePropGroundSupport(map, ray, bounds);
    REQUIRE(translated);
    CHECK(translated->position == vm::vec3d{32, 32, 96.125});
    map.undoCommand();
    CHECK(mdl::sourcePropGroundSupport(map, ray, bounds) == outside);
    mdl::hideNodes(map, {support});
    CHECK_FALSE(mdl::sourcePropGroundSupport(map, ray, bounds));
    map.undoCommand();
    mdl::lockNodes(map, {support});
    CHECK_FALSE(mdl::sourcePropGroundSupport(map, ray, bounds));
  }
  SECTION("hidden and locked supports refuse and restore")
  {
    mdl::hideNodes(map, {support});
    CHECK_FALSE(mdl::sourcePropGroundSupport(map, ray, bounds));
    map.undoCommand();
    CHECK(mdl::sourcePropGroundSupport(map, ray, bounds) == proof);
    mdl::lockNodes(map, {support});
    CHECK_FALSE(mdl::sourcePropGroundSupport(map, ray, bounds));
    map.undoCommand();
    CHECK(mdl::sourcePropGroundSupport(map, ray, bounds) == proof);
  }
  SECTION("move deletion and occlusion never reuse copied proof")
  {
    mdl::selectNodes(map, {support});
    REQUIRE(mdl::translateSelection(map, vm::vec3d{0, 0, 8}));
    const auto moved = mdl::sourcePropGroundSupport(map, ray, bounds);
    CHECK((!moved || *moved != *proof));
    map.undoCommand();
    REQUIRE(mdl::removeNodes(map, {support}));
    CHECK_FALSE(mdl::sourcePropGroundSupport(map, ray, bounds));
    map.undoCommand();
    mdl::deselectAll(map);
    mdl::selectNodes(map, {support});
    mdl::duplicateSelectedNodes(map);
    REQUIRE(mdl::translateSelection(map, vm::vec3d{0, 0, 96}));
    const auto occluded = mdl::sourcePropGroundSupport(map, ray, bounds);
    CHECK((!occluded || *occluded != *proof));
  }
  SECTION("Ground checks original local XY before oblique yaw expands a line")
  {
    const auto setBounds = [&](const vm::bbox3d& local) {
      map.entityDefinitionManager().setDefinitions({mdl::EntityDefinition{
        .name = "prop_static",
        .pointEntityDefinition = mdl::PointEntityDefinition{.bounds = local}}});
    };
    setBounds(vm::bbox3d{{-8, 0, 0}, {8, 0, 0}});
    REQUIRE(
      mdl::sourcePropPlacementBounds(map, "prop_static", model, false, 3, 45)
        .is_success());
    CHECK(
      mdl::sourcePropGroundPlacementBounds(map, "prop_static", model, false, 3, 45)
        .is_error());
    CHECK(
      mdl::sourcePropGroundPlacementBounds(map, "prop_static", model, false, 3, 0)
        .is_error());
    setBounds(vm::bbox3d{{-8, -4, 2}, {8, 4, 2}});
    const auto planar =
      mdl::sourcePropGroundPlacementBounds(map, "prop_static", model, false, 3, 45);
    REQUIRE(planar.is_success());
    CHECK(mdl::sourcePropGroundSupport(map, ray, planar.value()));
    CHECK(map.modificationCount() == 0);
  }
  SECTION("exact absolute origin skips correction and FGD default translation")
  {
    map.worldNode().entityPropertyConfig().setDefaultProperties = true;
    map.entityDefinitionManager().setDefinitions({mdl::EntityDefinition{
      .name = "prop_static",
      .propertyDefinitions = {mdl::PropertyDefinition{
        .key = "origin",
        .valueType = mdl::PropertyValueTypes::String{.defaultValue = "16 24 32"}}},
      .pointEntityDefinition = mdl::PointEntityDefinition{.bounds = vm::bbox3d{8}}}});
    const auto original = map.vmfScene()->serialize(map.worldNode());
    const auto count = map.modificationCount();
    const auto absolute = vm::vec3d{32.0005, 31.9995, 72.0005};
    auto* legacy = mdl::placeSourceProp(map, "prop_static", model, absolute);
    REQUIRE(legacy);
    CHECK(legacy->entity().origin() != absolute);
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    auto* exact = mdl::placeSourceProp(
      map,
      "prop_static",
      model,
      absolute,
      mdl::SourcePropAppearance{1, 3},
      90,
      mdl::SourcePropPlacementOrigin::ExactAbsolute);
    REQUIRE(exact);
    CHECK(exact->entity().origin() == absolute);
    REQUIRE(exact->entity().property("origin"));
    CHECK(vm::parse<double, 3>(*exact->entity().property("origin")) == absolute);
    REQUIRE(exact->entity().property("angles"));
    CHECK(*exact->entity().property("angles") == "0 90 0");
    const auto placed = map.vmfScene()->serialize(map.worldNode());
    // One outer Undo, but the counter legitimately counts its native subcommands.
    CHECK(map.modificationCount() > count);
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    CHECK(map.modificationCount() == count);
    map.redoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == placed);
    const auto* redone = mdl::selectedSourceProp(map);
    REQUIRE(redone);
    CHECK(redone->entity().origin() == absolute);
  }
  SECTION("browser Ground is opt-in uses real fresh support and one native history step")
  {
    auto heightfield = false;
    SECTION("flat original") {}
    SECTION("registered created painted heightfield")
    {
      auto* brush = dynamic_cast<mdl::BrushNode*>(support);
      REQUIRE(brush);
      const auto top = brush->brush().findFace(vm::vec3d{0, 0, 1});
      REQUIRE(top);
      mdl::selectBrushFaces(map, {mdl::BrushFaceHandle{*brush, *top}});
      REQUIRE(mdl::createSourceDisplacement(map, 2));
      REQUIRE(mdl::setSourceDisplacementDistance(map, 2, 2, 16.125));
      heightfield = true;
    }
    const auto original = map.vmfScene()->serialize(map.worldNode());
    const auto count = map.modificationCount();
    auto legacyCalls = 0;
    auto groundCalls = 0;
    auto duringQuery = std::function<void()>{};
    auto duringValidation = std::function<void()>{};
    auto owner = QWidget{};
    auto browser = SourcePropBrowser{
      app,
      *document,
      [&](const auto&) {
        ++legacyCalls;
        return vm::vec3d{1, 2, 3};
      },
      &owner,
      [&](const vm::bbox3d& box) -> std::optional<SourcePropGroundPlacement> {
        ++groundCalls;
        const auto candidate = mdl::sourcePropGroundSupport(map, ray, box);
        if (duringQuery)
          duringQuery();
        if (!candidate)
          return std::nullopt;
        return SourcePropGroundPlacement{candidate->position, [&, candidate, box] {
                                           if (duringValidation)
                                             duringValidation();
                                           const auto fresh =
                                             mdl::sourcePropGroundSupport(map, ray, box);
                                           return fresh && *fresh == *candidate;
                                         }};
      }};
    waitForCatalogue(browser);
    browser.selectModelPath(model);
    auto* ground = widget<QCheckBox>(browser, "sourcePropGroundSupport");
    auto* place = widget<QPushButton>(browser, "sourcePropPlace");
    auto* classes = widget<QComboBox>(browser, "sourcePropClass");
    classes->setCurrentIndex(classes->findData("prop_static"));
    widget<QSpinBox>(browser, "sourcePropPreviewSkin")->setValue(1);
    widget<QSpinBox>(browser, "sourcePropBody")->setValue(3);
    widget<QCheckBox>(browser, "sourcePropModelBounds")->setChecked(heightfield);
    CHECK_FALSE(ground->isChecked());
    place->pressed();
    ground->setChecked(true);
    place->clicked();
    CHECK(groundCalls == 0);
    CHECK(legacyCalls == 0);
    // A signal pair queued while disabled cannot acquire a fresh Ground intent
    // simply because class selection enables Place before queued delivery.
    classes->setCurrentIndex(-1);
    REQUIRE_FALSE(place->isEnabled());
    REQUIRE(QMetaObject::invokeMethod(place, "pressed", Qt::QueuedConnection));
    REQUIRE(QMetaObject::invokeMethod(place, "clicked", Qt::QueuedConnection));
    classes->setCurrentIndex(classes->findData("prop_static"));
    REQUIRE(place->isEnabled());
    QApplication::processEvents();
    CHECK(groundCalls == 0);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    CHECK(map.modificationCount() == count);
    const auto groundPointerEvent = [&](const QEvent::Type type) {
      const auto point = place->rect().center();
      auto event = QMouseEvent{
        type,
        QPointF{point},
        QPointF{place->mapToGlobal(point)},
        Qt::LeftButton,
        type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton,
        Qt::NoModifier};
      QApplication::sendEvent(place, &event);
    };
    // An empty transaction changes no native bytes and may emit no document
    // change. Ground intent must still be revoked, including during callbacks.
    const auto emptyTransaction = [&](const bool commit) {
      map.startTransaction("Empty Ground intent control", mdl::TransactionScope::Oneshot);
      if (commit)
      {
        REQUIRE(map.commitTransaction());
      }
      else
      {
        map.cancelTransaction();
      }
    };
    for (const auto commit : {false, true})
    {
      groundPointerEvent(QEvent::MouseButtonPress);
      REQUIRE(place->isDown());
      emptyTransaction(commit);
      groundPointerEvent(QEvent::MouseButtonRelease);
      REQUIRE_FALSE(place->isDown());
      CHECK(groundCalls == 0);
      CHECK(legacyCalls == 0);
      CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
      CHECK(map.modificationCount() == count);
    }
    for (const auto duringFinalValidation : {false, true})
    {
      if (duringFinalValidation)
      {
        duringValidation = [&] { emptyTransaction(false); };
      }
      else
      {
        duringQuery = [&] { emptyTransaction(true); };
      }
      place->click();
      CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
      CHECK(map.modificationCount() == count);
      CHECK_FALSE(mdl::selectedSourceProp(map));
      duringQuery = {};
      duringValidation = {};
    }
    duringQuery = [&] { ground->setChecked(false); };
    place->click();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    CHECK(legacyCalls == 0);
    duringQuery = {};
    ground->setChecked(true);
    duringValidation = [&] { mdl::lockNodes(map, {support}); };
    place->click();
    CHECK_FALSE(mdl::selectedSourceProp(map));
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    duringValidation = {};
    for (const auto changeYaw : {false, true})
    {
      duringQuery = [&] {
        if (changeYaw)
          widget<QDoubleSpinBox>(browser, "sourcePropPlacementYaw")->setValue(45);
        else
          widget<QSpinBox>(browser, "sourcePropBody")->setValue(4);
      };
      place->click();
      CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
      CHECK(map.modificationCount() == count);
      widget<QSpinBox>(browser, "sourcePropBody")->setValue(3);
    }
    duringQuery = {};
    widget<QDoubleSpinBox>(browser, "sourcePropPlacementYaw")->setValue(90);
    if (heightfield)
    {
      for (const auto finalStage : {false, true})
      {
        const auto changeMesh = [&] {
          auto* brush = dynamic_cast<mdl::BrushNode*>(support);
          REQUIRE(brush);
          const auto top = brush->brush().findFace(vm::vec3d{0, 0, 1});
          REQUIRE(top);
          mdl::selectBrushFaces(map, {mdl::BrushFaceHandle{*brush, *top}});
          REQUIRE(mdl::setSourceDisplacementDistance(map, 0, 0, 1.25));
        };
        if (finalStage)
          duringValidation = changeMesh;
        else
          duringQuery = changeMesh;
        place->click();
        CHECK_FALSE(mdl::selectedSourceProp(map));
        map.undoCommand();
        CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
        duringQuery = {};
        duringValidation = {};
      }
    }
    const auto expectedBounds =
      mdl::sourcePropGroundPlacementBounds(map, "prop_static", model, heightfield, 3, 90);
    REQUIRE(expectedBounds.is_success());
    const auto expectedGround =
      mdl::sourcePropGroundSupport(map, ray, expectedBounds.value());
    REQUIRE(expectedGround);
    place->click();
    const auto* added = mdl::selectedSourceProp(map);
    REQUIRE(added);
    REQUIRE(added->entity().property("origin"));
    CHECK(
      vm::parse<double, 3>(*added->entity().property("origin"))
      == expectedGround->position);
    CHECK(*added->entity().property("angles") == "0 90 0");
    REQUIRE(added->entity().property("skin"));
    CHECK(*added->entity().property("skin") == "1");
    REQUIRE(added->entity().property("body"));
    CHECK(*added->entity().property("body") == "3");
    const auto placed = map.vmfScene()->serialize(map.worldNode());
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    CHECK(map.modificationCount() == count);
    map.redoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == placed);
    CHECK(legacyCalls == 0);
  }
}

TEST_CASE("Source prop Ground viewport")
{
  if (!std::getenv("SOURCEBROOM_GROUND_RENDER_CONTROL"))
  {
    SUCCEED("Opt-in native Windows viewport control");
    return;
  }
  // Original flat/Create, fresh Draw flat/Create, and real loaded native mesh.
  const auto flow = GENERATE(0, 1, 2, 3, 4);
  const auto power = GENERATE(size_t{2}, size_t{3}, size_t{4});
  const auto lockUv = GENERATE(false, true);
  CAPTURE(flow, power, lockUv);
  const auto gameInfo = mdl::QuakeGameInfo; // Outlives Map's borrowed reference.
  auto env = fs::TestEnvironment{};
  auto settings = Settings{env.dir()};
  content(env);
  const auto planes = std::array<std::string, 6>{
    "(0 0 0) (0 64 0) (0 0 64)",
    "(64 0 0) (64 0 64) (64 64 0)",
    "(0 0 0) (0 0 64) (64 0 0)",
    "(0 64 0) (64 64 0) (0 64 64)",
    "(0 0 0) (64 0 0) (0 64 0)",
    "(0 0 64.0005) (0 64 64.0005) (64 0 64.0005)"};
  auto room = std::string{"world { id 1 classname worldspawn solid { id 2\n"};
  for (size_t i = 0; i < planes.size(); ++i)
  {
    room += "side { id " + std::to_string(i + 3) + " plane \"" + planes[i]
            + "\" material \"synthetic/missing\" uaxis \"[1 0 0 0] 1\" "
              "vaxis \"[0 -1 0 0] 1\" rotation 0 }\n";
  }
  room += "} }\n";
  if (flow == 4)
  {
    room = mdl::test::displacementBrushFixture(power);
    for (const auto& originalPoint :
         {std::string{"(0 0 64)"}, std::string{"(0 64 64)"}, std::string{"(64 0 64)"}})
    {
      auto replacement = originalPoint;
      replacement.replace(replacement.size() - 3, 2, "64.0005");
      size_t at = 0;
      while ((at = room.find(originalPoint, at)) != std::string::npos)
      {
        room.replace(at, originalPoint.size(), replacement);
        at += replacement.size();
      }
    }
    const auto startPosition = room.find("[0 0 64]");
    REQUIRE(startPosition != std::string::npos);
    room.replace(startPosition, 8, "[0 0 64.0005]");
  }
  writeNative(env, "source.vmf", room);
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto environment = app.environmentConfig();
  environment.defaultAssetFolderPaths.push_back(env.dir());
  auto document = MapDocument::loadDocument(
                    environment,
                    gameInfo,
                    mdl::MapFormat::SourceVMF,
                    vm::bbox3d{8192},
                    env.dir() / "source.vmf",
                    app.taskManager(),
                    app.glManager().resourceManager())
                  | kdl::value();
  auto* doc = document.get();
  auto& map = doc->map();
  map.worldNode().entityPropertyConfig().setDefaultProperties = true;
  map.entityDefinitionManager().setDefinitions({mdl::EntityDefinition{
    .name = "prop_static",
    .propertyDefinitions = {mdl::PropertyDefinition{
      .key = "origin",
      .valueType = mdl::PropertyValueTypes::String{.defaultValue = "16 24 32"}}},
    .pointEntityDefinition = mdl::PointEntityDefinition{.bounds = vm::bbox3d{8}}}});
  map.setIsCommandCollationEnabled(false);
  const auto model = std::filesystem::path{"models/props/new.mdl"};
  loadSync(map, model);
  auto window = MapWindow{app, std::move(document)};
  window.resize(1100, 760);
  window.show();
  MapView3D* view = nullptr;
  for (auto* candidate : window.findChildren<MapView3D*>())
  {
    if (candidate->isVisible())
    {
      view = candidate;
      break;
    }
  }
  REQUIRE(view);
  static_cast<MapView*>(view)->moveCameraToPosition(
    {32, -128, 224}, false, vm::vec3f{0, 1, -1});
  REQUIRE(QTest::qWaitFor([&] { return view->isValid(); }, 5000));
  view->setFocus(Qt::OtherFocusReason);
  window.focusChange(nullptr, view);
  REQUIRE(window.currentMapViewBase() == view);
  auto swaps = QSignalSpy{view, &QOpenGLWidget::frameSwapped};
  const auto paint = [&] {
    const auto previous = swaps.count();
    view->update();
    REQUIRE(QTest::qWaitFor([&] { return swaps.count() > previous; }, 5000));
  };
  paint();
  const auto cursor = view->rect().center();
  const auto deliverPointer = [&](const QPoint& point) {
    // Real QWidget event path, not OS input/global browser cursor motion.
    auto event = QMouseEvent{
      QEvent::MouseMove,
      QPointF{point},
      QPointF{view->mapToGlobal(point)},
      Qt::NoButton,
      Qt::NoButton,
      Qt::NoModifier};
    QApplication::sendEvent(view, &event);
  };
  deliverPointer(cursor);
  const auto bounds = vm::bbox3d{8};
  const auto support = static_cast<MapViewBase*>(view)->querySourcePropGround(bounds);
  REQUIRE(support);
  REQUIRE(support->revalidate);
  REQUIRE(support->revalidate());
  CHECK(std::abs(support->position.z() - 72.0005) < 1e-9);
  CHECK(support->position.x() >= 8);
  CHECK(support->position.x() <= 56);
  CHECK(support->position.y() >= 8);
  CHECK(support->position.y() <= 56);
  deliverPointer(cursor + QPoint{1, 0});
  CHECK_FALSE(support->revalidate());
  deliverPointer(cursor);
  auto* brush = map.worldNode().defaultLayer()->children().front();
  mdl::lockNodes(map, {brush});
  CHECK_FALSE(support->revalidate());
  map.undoCommand();
  REQUIRE(static_cast<MapViewBase*>(view)->querySourcePropGround(bounds));
  static_cast<MapView*>(view)->moveCameraToPosition(
    {33, -128, 224}, false, vm::vec3f{0, 1, -1});
  CHECK_FALSE(support->revalidate());
  static_cast<MapView*>(view)->moveCameraToPosition(
    {32, -128, 224}, false, vm::vec3f{0, 1, -1});
  deliverPointer(cursor);
  auto heightfield = false;
  auto drawnHeightfield = false;
  std::optional<vm::vec3d> independentOrigin;
  if (flow == 1)
  {
    auto* node = dynamic_cast<mdl::BrushNode*>(brush);
    REQUIRE(node);
    const auto top = node->brush().findFace(vm::vec3d{0, 0, 1});
    REQUIRE(top);
    mdl::selectBrushFaces(map, {mdl::BrushFaceHandle{*node, *top}});
    REQUIRE(mdl::createSourceDisplacement(map, 2));
    heightfield = true;
    const auto flatMesh = static_cast<MapViewBase*>(view)->querySourcePropGround(bounds);
    REQUIRE(flatMesh);
    REQUIRE(mdl::setSourceDisplacementDistance(map, 2, 2, 16.125));
    CHECK_FALSE(flatMesh->revalidate());
    const auto captured = static_cast<MapViewBase*>(view)->querySourcePropGround(bounds);
    REQUIRE(captured);
    REQUIRE(captured->revalidate());
    REQUIRE(mdl::setSourceDisplacementDistance(map, 0, 0, 1.25));
    CHECK_FALSE(captured->revalidate());
    map.undoCommand();
    REQUIRE(captured->revalidate());
    auto& camera =
      dynamic_cast<gl::PerspectiveCamera&>(static_cast<MapViewBase*>(view)->camera());
    const auto fov = camera.fov();
    camera.setFov(fov + 1);
    CHECK_FALSE(captured->revalidate());
    camera.setFov(fov);
    const auto oldSize = window.size();
    window.resize(oldSize + QSize{40, 20});
    QApplication::processEvents();
    CHECK_FALSE(captured->revalidate());
    window.resize(oldSize);
    QApplication::processEvents();
    deliverPointer(cursor);
  }
  if (flow == 2)
  {
    map.editorContext().setAlignmentLock(lockUv);
    REQUIRE(mdl::removeNodes(map, {brush}));
    REQUIRE(
      mdl::createBrush(
        map,
        {{0, 0, 0},
         {64, 0, 0},
         {0, 64, 0},
         {64, 64, 0},
         {0, 0, 64.0005},
         {64, 0, 64.0005},
         {0, 64, 64.0005},
         {64, 64, 64.0005}}));
    const auto& node = *map.selection().brushes.front();
    const auto top = node.brush().findFace(vm::vec3d{0, 0, 1});
    REQUIRE(top);
    CHECK(
      map.vmfScene()->knownDrawnFlatGroundBinding(node, *top)
      == node.brush().face(*top).lineNumber());
    for (const auto& face : node.brush().faces())
      CHECK_FALSE(face.sourceDisplacement());
    const auto nativeRay = vm::ray3d{static_cast<MapViewBase*>(view)->camera().pickRay(
      float(cursor.x()), float(cursor.y()))};
    const auto distance = (64.0005 - nativeRay.origin.z()) / nativeRay.direction.z();
    const auto nativeHit = nativeRay.origin + nativeRay.direction * distance;
    independentOrigin = vm::vec3d{nativeHit.x(), nativeHit.y(), 72.0005};
    const auto freshFlat = static_cast<MapViewBase*>(view)->querySourcePropGround(bounds);
    REQUIRE(freshFlat);
    REQUIRE(freshFlat->revalidate());
    CHECK(vm::length(freshFlat->position - *independentOrigin) < 1e-9);
  }
  if (flow == 3 || flow == 4)
  {
    const auto translated = GENERATE(false, true);
    map.editorContext().setAlignmentLock(lockUv);
    if (flow == 3)
    {
      REQUIRE(mdl::removeNodes(map, {brush}));
      REQUIRE(
        mdl::createBrush(
          map,
          {{0, 0, 0},
           {64, 0, 0},
           {0, 64, 0},
           {64, 64, 0},
           {0, 0, 64.0005},
           {64, 0, 64.0005},
           {0, 64, 64.0005},
           {64, 64, 64.0005}}));
      REQUIRE(map.selection().brushes.size() == 1);
      auto& node = *map.selection().brushes.front();
      const auto top = node.brush().findFace(vm::vec3d{0, 0, 1});
      REQUIRE(top);
      REQUIRE(static_cast<MapViewBase*>(view)->querySourcePropGround(bounds));
      {
        auto transaction = mdl::Transaction{map, "Select viewport Draw terrain"};
        mdl::deselectAll(map);
        mdl::selectBrushFaces(map, {mdl::BrushFaceHandle{node, *top}});
        REQUIRE(transaction.commit());
      }
      QApplication::processEvents();
      auto* editor = window.findChild<FaceAttribsEditor*>();
      REQUIRE(editor);
      auto* create = window.findChild<QAbstractButton*>("sourceDisplacementCreate");
      auto* powerControl = window.findChild<QComboBox*>("sourceDisplacementCreatePower");
      REQUIRE(create);
      REQUIRE(powerControl);
      powerControl->setCurrentIndex(int(power) - 2);
      QApplication::processEvents();
      REQUIRE(create->isEnabled());
      create->click(); // Real inspector admission, not a generated marker fixture.
      REQUIRE(node.brush().face(*top).sourceDisplacement());
    }
    auto& node =
      *dynamic_cast<mdl::BrushNode*>(map.worldNode().defaultLayer()->children().front());
    const auto top = node.brush().findFace(vm::vec3d{0, 0, 1});
    REQUIRE(top);
    if (flow == 4)
    {
      REQUIRE(node.brush().face(*top).sourceDisplacement());
      CHECK_FALSE(
        map.vmfScene()->registeredTranslatedCreatedDisplacementGroundBinding(node, *top));
      REQUIRE(map.vmfScene()->registeredTranslatedOriginalDisplacementGroundBinding(
        node, *top));
      auto transaction = mdl::Transaction{map, "Select loaded viewport paint"};
      mdl::deselectAll(map);
      mdl::selectBrushFaces(map, {mdl::BrushFaceHandle{node, *top}});
      REQUIRE(transaction.commit());
    }
    const auto flat = static_cast<MapViewBase*>(view)->querySourcePropGround(bounds);
    REQUIRE(flat);
    const auto size = (size_t{1} << power) + 1;
    {
      auto transaction = mdl::Transaction{map, "Paint viewport Draw plateau"};
      auto update = mdl::UpdateBrushFaceAttributes{};
      update.materialName = "tools/toolsnodraw";
      update.xOffset = mdl::SetValue{13.0f};
      update.yOffset = mdl::SetValue{-7.0f};
      REQUIRE(mdl::setBrushFaceAttributes(map, update));
      REQUIRE(mdl::setSourceDisplacementAlpha(map, 0, 0, 17));
      for (size_t row = 0; row < size; ++row)
        for (size_t col = 0; col < size; ++col)
          REQUIRE(mdl::setSourceDisplacementDistance(map, row, col, 16.125));
      REQUIRE(transaction.commit());
    }
    CHECK_FALSE(flat->revalidate());
    heightfield = true;
    drawnHeightfield = flow == 3;
    if (translated)
    {
      const auto beforeMove =
        static_cast<MapViewBase*>(view)->querySourcePropGround(bounds);
      REQUIRE(beforeMove);
      const auto proofRay = vm::ray3d{{32, 32, 256}, {0, 0, -1}};
      const auto beforeProof = mdl::sourcePropGroundSupport(map, proofRay, bounds);
      REQUIRE(beforeProof);
      const auto beforeBytes = map.vmfScene()->serialize(map.worldNode());
      {
        auto transaction = mdl::Transaction{map, "Select viewport terrain translation"};
        mdl::deselectAll(map);
        mdl::selectNodes(map, {&node});
        REQUIRE(transaction.commit());
      }
      REQUIRE(mdl::translateSelection(map, {16, -8, 7.125}));
      CHECK_FALSE(beforeMove->revalidate());
      CHECK_FALSE(map.vmfScene()->registeredDrawnDisplacementGroundBinding(node, *top));
      if (flow == 4)
      {
        CHECK_FALSE(map.vmfScene()->registeredTranslatedCreatedDisplacementGroundBinding(
          node, *top));
        REQUIRE(map.vmfScene()->registeredTranslatedOriginalDisplacementGroundBinding(
          node, *top));
      }
      else
        REQUIRE(map.vmfScene()->registeredTranslatedCreatedDisplacementGroundBinding(
          node, *top));
      const auto movedBytes = map.vmfScene()->serialize(map.worldNode());
      const auto movedMesh = node.brush().face(*top).sourceDisplacement();
      REQUIRE(movedMesh);
      for (const auto& position : movedMesh->positions())
        CHECK(std::abs(position.z() - 87.2505) < 1e-10);
      const auto movedProofRay = vm::ray3d{{48, 24, 263.125}, {0, 0, -1}};
      const auto movedProof = mdl::sourcePropGroundSupport(map, movedProofRay, bounds);
      REQUIRE(movedProof);
      CHECK(*movedProof != *beforeProof);
      map.undoCommand(); // Exactly translation, not selection or paint.
      CHECK(mdl::sourcePropGroundSupport(map, proofRay, bounds) == beforeProof);
      CHECK(map.vmfScene()->serialize(map.worldNode()) == beforeBytes);
      map.redoCommand();
      CHECK(mdl::sourcePropGroundSupport(map, movedProofRay, bounds) == movedProof);
      CHECK(map.vmfScene()->serialize(map.worldNode()) == movedBytes);
      CHECK(node.brush().face(*top).sourceDisplacement() == movedMesh);
      static_cast<MapView*>(view)->moveCameraToPosition(
        {48, -136, 231.125f}, false, vm::vec3f{0, 1, -1});
      deliverPointer(cursor);
      {
        auto transaction =
          mdl::Transaction{map, "Select translated viewport terrain paint"};
        mdl::deselectAll(map);
        mdl::selectBrushFaces(map, {mdl::BrushFaceHandle{node, *top}});
        auto update = mdl::UpdateBrushFaceAttributes{};
        update.xOffset = mdl::SetValue{-7.0f};
        update.yOffset = mdl::SetValue{13.0f};
        REQUIRE(mdl::setBrushFaceAttributes(map, update));
        REQUIRE(transaction.commit());
      }
    }
    // Verify the actual current native surface BEFORE asking Ground for a result.
    for (const auto& position : node.brush().face(*top).sourceDisplacement()->positions())
      CHECK(std::abs(position.z() - (translated ? 87.2505 : 80.1255)) < 1e-10);
    const auto captured = static_cast<MapViewBase*>(view)->querySourcePropGround(bounds);
    REQUIRE(captured);
    REQUIRE(captured->revalidate());
    // Off-ray/outside-footprint edit changes the full proof, not the maximum.
    REQUIRE(mdl::setSourceDisplacementDistance(map, 0, 0, 1.25));
    const auto changed = static_cast<MapViewBase*>(view)->querySourcePropGround(bounds);
    REQUIRE(changed);
    CHECK(changed->position == captured->position);
    CHECK_FALSE(captured->revalidate());
    map.undoCommand();
    REQUIRE(captured->revalidate());
    REQUIRE(mdl::setSourceDisplacementAlpha(map, 0, 0, 123));
    CHECK_FALSE(captured->revalidate());
    map.undoCommand();
    REQUIRE(captured->revalidate());
    const auto& mesh = *node.brush().face(*top).sourceDisplacement();
    // Independent native oracle: every actual triangle is at this fractional Z.
    // Native intersection supplies XY; no Ground helper computes this expected origin.
    for (const auto& position : mesh.positions())
      CHECK(std::abs(position.z() - (translated ? 87.2505 : 80.1255)) < 1e-10);
    const auto nativeRay = vm::ray3d{static_cast<MapViewBase*>(view)->camera().pickRay(
      float(cursor.x()), float(cursor.y()))};
    const auto distance = mesh.intersect(nativeRay);
    REQUIRE(distance);
    const auto nativeHit = nativeRay.origin + *distance * nativeRay.direction;
    independentOrigin =
      vm::vec3d{nativeHit.x(), nativeHit.y(), translated ? 95.2505 : 88.1255};
    CHECK(vm::length(captured->position - *independentOrigin) < 1e-9);
    REQUIRE(
      mdl::createBrush(
        map,
        {{0, -128, 128},
         {64, -128, 128},
         {0, 64, 128},
         {64, 64, 128},
         {0, -128, 160},
         {64, -128, 160},
         {0, 64, 160},
         {64, 64, 160}}));
    CHECK_FALSE(captured->revalidate());
    const auto closerFlat =
      static_cast<MapViewBase*>(view)->querySourcePropGround(bounds);
    REQUIRE(closerFlat);
    REQUIRE(closerFlat->revalidate());
    CHECK(closerFlat->position.z() == 168);
    REQUIRE(map.undoCommandName());
    REQUIRE(*map.undoCommandName() == "Create Brush");
    map.undoCommand(); // Exactly the nearer known actual Draw flat surface.
    CHECK_FALSE(closerFlat->revalidate());
    REQUIRE(captured->revalidate());
    const auto beforeQuery = map.vmfScene()->serialize(map.worldNode());
    const auto beforeCount = map.modificationCount();
    const auto beforeUndo = map.undoCommandName();
    for (size_t repeat = 0; repeat < 3; ++repeat)
    {
      REQUIRE(captured->revalidate());
      CHECK(map.vmfScene()->serialize(map.worldNode()) == beforeQuery);
      CHECK(map.modificationCount() == beforeCount);
      CHECK(map.undoCommandName() == beforeUndo);
    }
    auto& camera =
      dynamic_cast<gl::PerspectiveCamera&>(static_cast<MapViewBase*>(view)->camera());
    const auto fov = camera.fov();
    camera.setFov(fov + 1);
    CHECK_FALSE(captured->revalidate());
    camera.setFov(fov);
    const auto oldSize = window.size();
    window.resize(oldSize + QSize{40, 20});
    QApplication::processEvents();
    CHECK_FALSE(captured->revalidate());
    window.resize(oldSize);
    QApplication::processEvents();
    deliverPointer(cursor);
  }
  window.browseSourceProps();
  auto* browser = window.findChild<SourcePropBrowser*>();
  REQUIRE(browser);
  waitForCatalogue(*browser);
  browser->selectModelPath(model);
  auto* classes = widget<QComboBox>(*browser, "sourcePropClass");
  classes->setCurrentIndex(classes->findData("prop_static"));
  widget<QDoubleSpinBox>(*browser, "sourcePropPlacementYaw")->setValue(90);
  CHECK_FALSE(widget<QCheckBox>(*browser, "sourcePropGroundSupport")->isChecked());
  widget<QCheckBox>(*browser, "sourcePropGroundSupport")->setChecked(true);
  auto* place = widget<QPushButton>(*browser, "sourcePropPlace");
  REQUIRE(QTest::qWaitFor([&] { return place->isEnabled(); }, 5000));
  const auto expected = static_cast<MapViewBase*>(view)->querySourcePropGround(bounds);
  REQUIRE(expected);
  paint();
  const auto beforeImage = view->grabFramebuffer();
  REQUIRE_FALSE(beforeImage.isNull());
  const auto original = map.vmfScene()->serialize(map.worldNode());
  const auto* geometryNode = dynamic_cast<const mdl::BrushNode*>(
    map.worldNode().defaultLayer()->children().front());
  REQUIRE(geometryNode);
  const auto geometry = geometryNode->brush();
  const auto count = map.modificationCount();
  place->click();
  REQUIRE(geometryNode->brush().faceCount() == geometry.faceCount());
  for (size_t i = 0; i < geometry.faceCount(); ++i)
  {
    const auto& before = geometry.face(i);
    const auto& after = geometryNode->brush().face(i);
    CHECK(after.lineNumber() == before.lineNumber());
    CHECK(after.points() == before.points());
    CHECK(after.vertexPositions() == before.vertexPositions());
    REQUIRE(bool(after.sourceDisplacement()) == bool(before.sourceDisplacement()));
    if (before.sourceDisplacement())
      CHECK(*after.sourceDisplacement() == *before.sourceDisplacement());
  }
  const auto* added = mdl::selectedSourceProp(map);
  REQUIRE(added);
  CHECK(vm::length(added->entity().origin() - expected->position) < 1e-9);
  if (independentOrigin)
    CHECK(vm::length(added->entity().origin() - *independentOrigin) < 1e-9);
  REQUIRE(added->entity().property("angles"));
  CHECK(*added->entity().property("angles") == "0 90 0");
  REQUIRE(added->entity().property("model"));
  CHECK(*added->entity().property("model") == model.generic_string());
  CHECK(map.modificationCount() > count);
  const auto placed = map.vmfScene()->serialize(map.worldNode());
  for (size_t i = 0; i < 3; ++i)
  {
    paint();
  }
  const auto image = view->grabFramebuffer();
  REQUIRE(image.size() == beforeImage.size());
  auto changedSamples = size_t{0};
  auto nonbackgroundSamples = size_t{0};
  const auto background = image.pixelColor(0, 0);
  for (auto y = 0; y < image.height(); y += 4)
  {
    for (auto x = 0; x < image.width(); x += 4)
    {
      changedSamples += image.pixelColor(x, y) != beforeImage.pixelColor(x, y);
      nonbackgroundSamples += image.pixelColor(x, y) != background;
    }
  }
  CHECK(changedSamples > 0);
  CHECK(nonbackgroundSamples > 20);
  if (const auto* frame = std::getenv("SOURCEBROOM_GROUND_FRAME"))
  {
    REQUIRE(image.save(QString::fromUtf8(frame)));
  }
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  CHECK(map.modificationCount() == count);
  map.redoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == placed);
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  CHECK(map.modificationCount() == count);
  browser->hide();
  window.hide();
  std::cout << "GROUND_VIEWPORT changed_samples=" << changedSamples
            << " nonbackground_samples=" << nonbackgroundSamples
            << " swaps=" << swaps.count()
            << " yaw=90 support_height=" << expected->position.z() + bounds.min.z()
            << " heightfield=" << heightfield << " drawn=" << drawnHeightfield
            << " fgd_origin_override=1"
            << " full_bounds_supported=1 native_undo_exact=1 no_os_input=1\n";
}

TEST_CASE(
  "SourcePropBrowser loaded convex Ground uses fresh reopened current 3D terrain",
  "[source-prop-ground-loaded-convex-native]")
{
  const auto* control = std::getenv("SOURCEBROOM_GROUND_LOADED_CONVEX_CONTROL");
  if (!control || std::string{control} != "1")
    return;
  const auto trapezoid = GENERATE(false, true);
  CAPTURE(trapezoid);
  auto env = fs::TestEnvironment{};
  auto settings = Settings{env.dir() / "settings"};
  content(env);
  auto model = mdl::test::SyntheticProp{};
  const auto vertices = std::array<std::array<float, 3>, 4>{
    {{-8, -8, -8}, {-8, 8, -8}, {8, -8, 16}, {8, 8, 16}}};
  for (size_t i = 0; i < vertices.size(); ++i)
    for (size_t j = 0; j < 3; ++j)
      mdl::test::put(
        model.vvd, 64 + i * 48 + 16 + j * 4, std::bit_cast<uint32_t>(vertices[i][j]));
  env.createFile("assets/models/props/new.mdl", model.mdl);
  env.createFile("assets/models/props/new.vvd", model.vvd);
  env.createFile("assets/models/props/new.dx90.vtx", model.vtx);
  auto nativeText = std::string{"versioninfo { formatversion 100 }\n"}
                    + mdl::test::displacementCreationFixture();
  if (trapezoid)
  {
    const auto plane = std::string{"(64 0 0) (64 0 64) (64 64 0)"};
    const auto at = nativeText.find(plane);
    REQUIRE(at != std::string::npos);
    nativeText.replace(at, plane.size(), "(64 0 0) (64 0 64) (96 64 0)");
  }
  writeNative(env, "convex-input.vmf", nativeText);
  const auto gameInfo = mdl::QuakeGameInfo;
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto environment = app.environmentConfig();
  environment.defaultAssetFolderPaths.push_back(env.dir());
  const auto load = [&](const std::filesystem::path& path) {
    return MapDocument::loadDocument(
             environment,
             gameInfo,
             mdl::MapFormat::SourceVMF,
             vm::bbox3d{8192},
             path,
             app.taskManager(),
             app.glManager().resourceManager())
           | kdl::value();
  };
  auto prepared = load(env.dir() / "convex-input.vmf");
  {
    auto& map = prepared->map();
    map.setIsCommandCollationEnabled(false);
    auto* node =
      dynamic_cast<mdl::BrushNode*>(map.worldNode().defaultLayer()->children().front());
    REQUIRE(node);
    const auto top = node->brush().findFace(vm::vec3d{0, 0, 1});
    REQUIRE(top);
    mdl::selectBrushFaces(map, {mdl::BrushFaceHandle{*node, *top}});
    REQUIRE(mdl::createSourceDisplacement(map, 2));
    {
      auto transaction = mdl::Transaction{map, "Paint saved convex browser plateau"};
      for (size_t y = 0; y < 5; ++y)
        for (size_t x = 0; x < 5; ++x)
          REQUIRE(mdl::setSourceDisplacementDistance(map, y, x, 0.125));
      REQUIRE(mdl::setSourceDisplacementAlpha(map, 0, 0, 17));
      mdl::deselectAll(map);
      mdl::selectNodes(map, {node});
      REQUIRE(transaction.commit());
    }
    if (!trapezoid)
      REQUIRE(mdl::rotateSelection(map, {32, 32, 0}, {0, 0, 1}, vm::to_radians(37.25)));
    REQUIRE(map.saveAs(env.dir() / "convex-reopened.vmf").is_success());
  }
  prepared.reset();
  auto reopened = load(env.dir() / "convex-reopened.vmf");
  auto& map = reopened->map();
  auto window = MapWindow{app, std::move(reopened)};
  map.setIsCommandCollationEnabled(false);
  map.worldNode().entityPropertyConfig().setDefaultProperties = true;
  map.entityDefinitionManager().setDefinitions({mdl::EntityDefinition{
    .name = "prop_static",
    .propertyDefinitions = {mdl::PropertyDefinition{
      .key = "origin",
      .valueType = mdl::PropertyValueTypes::String{.defaultValue = "16 24 32"}}},
    .pointEntityDefinition = mdl::PointEntityDefinition{.bounds = vm::bbox3d{8}}}});
  auto* terrain =
    dynamic_cast<mdl::BrushNode*>(map.worldNode().defaultLayer()->children().front());
  REQUIRE(terrain);
  const auto top = terrain->brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(top);
  REQUIRE(map.vmfScene()->registeredBrushFaceEntry(*terrain, *top));
  REQUIRE(map.vmfScene()->hasKnownOriginalDisplacementSurface(*terrain, *top));
  REQUIRE(map.vmfScene()->registeredTranslatedOriginalDisplacementGroundBinding(
    *terrain, *top));
  REQUIRE_FALSE(
    map.vmfScene()->registeredWorldZOriginalDisplacementGroundBinding(*terrain, *top));
  const auto& mesh = *terrain->brush().face(*top).sourceDisplacement();
  for (const auto& p : mesh.positions())
    REQUIRE(p.z() == 64.125);
  REQUIRE(mesh.alpha(0, 0) == 17);
  if (trapezoid)
    REQUIRE(
      mesh.basePositions().back()
      != mesh.basePositions()[4] + mesh.basePositions()[20] - mesh.basePositions()[0]);
  window.resize(1200, 850);
  window.show();
  REQUIRE(QTest::qWaitForWindowExposed(&window));
  window.browseSourceProps();
  auto* browser = window.findChild<SourcePropBrowser*>();
  REQUIRE(browser);
  waitForCatalogue(*browser);
  widget<QComboBox>(*browser, "sourcePropClass")->setCurrentText("prop_static");
  widget<QLineEdit>(*browser, "sourcePropSearch")->setText("new");
  auto* list = widget<QAbstractItemView>(*browser, "sourcePropModels");
  REQUIRE(QTest::qWaitFor([&] { return list->model()->rowCount() == 1; }, 5000));
  list->setCurrentIndex(list->model()->index(0, 0));
  auto* ground = widget<QCheckBox>(*browser, "sourcePropGroundSupport");
  CHECK_FALSE(ground->isChecked());
  ground->setChecked(true);
  widget<QCheckBox>(*browser, "sourcePropModelBounds")->setChecked(true);
  auto* place = widget<QPushButton>(*browser, "sourcePropPlace");
  REQUIRE(QTest::qWaitFor([&] { return place->isEnabled(); }, 5000));
  const auto bounds = mdl::sourcePropGroundPlacementBounds(
    map, "prop_static", "models/props/new.mdl", true, 0, 0);
  REQUIRE(bounds.is_success());
  REQUIRE(bounds.value() == vm::bbox3d{{-8, -8, -8}, {8, 8, 16}});
  MapView3D* view = nullptr;
  for (auto* candidate : window.findChildren<MapView3D*>())
    if (candidate->isVisible())
    {
      view = candidate;
      break;
    }
  REQUIRE(view);
  REQUIRE(QTest::qWaitFor([&] { return view->isValid(); }, 5000));
  static_cast<MapView*>(view)->moveCameraToPosition(
    {32, 32, 192.125f}, false, vm::vec3f{0, 0, -1});
  view->setFocus(Qt::OtherFocusReason);
  window.focusChange(nullptr, view);
  REQUIRE(window.currentMapViewBase() == view);
  auto swaps = QSignalSpy{view, &QOpenGLWidget::frameSwapped};
  view->update();
  REQUIRE(QTest::qWaitFor([&] { return !swaps.empty(); }, 5000));
  const auto point = QPointF{view->width() / 2.0, view->height() / 2.0};
  const auto send = [&](const QPointF& local) {
    auto event = QMouseEvent{
      QEvent::MouseMove,
      local,
      QPointF{view->mapToGlobal(local.toPoint())},
      Qt::NoButton,
      Qt::NoButton,
      Qt::NoModifier};
    QApplication::sendEvent(view, &event);
  };
  send(point);
  const auto& camera = static_cast<MapViewBase*>(view)->camera();
  const auto ray = vm::ray3d{camera.pickRay(float(point.x()), float(point.y()))};
  REQUIRE(mesh.intersect(ray) == std::optional{128.0});
  REQUIRE(ray.origin + ray.direction * 128.0 == vm::vec3d{32, 32, 64.125});
  const auto expected = mdl::sourcePropGroundSupport(map, ray, bounds.value());
  REQUIRE(expected);
  REQUIRE(expected->position == vm::vec3d{32, 32, 72.125});
  const auto proposal =
    static_cast<const MapViewBase*>(view)->querySourcePropGround(bounds.value());
  REQUIRE(proposal);
  REQUIRE(proposal->revalidate());
  const auto bytes = map.vmfScene()->serialize(map.worldNode());
  const auto count = map.modificationCount();
  const auto undo = map.undoCommandName();
  SECTION("fresh reopened absolute Place is one atomic undo redo")
  {
    QTest::mouseClick(place, Qt::LeftButton);
    const auto* added = mdl::selectedSourceProp(map);
    REQUIRE(added);
    REQUIRE(added->entity().property("origin"));
    CHECK(
      vm::parse<double, 3>(*added->entity().property("origin"))
      == std::optional{vm::vec3d{32, 32, 72.125}});
    const auto placed = map.vmfScene()->serialize(map.worldNode());
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == bytes);
    CHECK(map.modificationCount() == count);
    map.redoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == placed);
  }
  SECTION("same scalar native rows revoke full copied viewport proof")
  {
    const auto alpha = GENERATE(false, true);
    QTest::mousePress(place, Qt::LeftButton);
    mdl::selectBrushFaces(map, {mdl::BrushFaceHandle{*terrain, *top}});
    if (alpha)
      REQUIRE(mdl::setSourceDisplacementAlpha(map, 0, 0, 123));
    else
      REQUIRE(mdl::setSourceDisplacementDistance(map, 0, 0, -0.875));
    const auto fresh = mdl::sourcePropGroundSupport(map, ray, bounds.value());
    REQUIRE(fresh);
    CHECK(fresh->position == expected->position);
    CHECK(fresh->distance == expected->distance);
    CHECK(*fresh != *expected);
    CHECK_FALSE(proposal->revalidate());
    const auto edited = map.vmfScene()->serialize(map.worldNode());
    const auto editedCount = map.modificationCount();
    const auto editedUndo = map.undoCommandName();
    QTest::mouseRelease(place, Qt::LeftButton);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == edited);
    CHECK(map.modificationCount() == editedCount);
    CHECK(map.undoCommandName() == editedUndo);
    map.undoCommand();
    CHECK(proposal->revalidate());
    map.redoCommand();
    CHECK_FALSE(proposal->revalidate());
  }
  SECTION("current local pointer and camera revoke viewport proof without mutation")
  {
    const auto moveCamera = GENERATE(false, true);
    if (moveCamera)
      static_cast<MapView*>(view)->moveCameraToPosition(
        {33, 32, 192.125f}, false, vm::vec3f{0, 0, -1});
    else
      send(point + QPointF{1, 0});
    CHECK_FALSE(proposal->revalidate());
    CHECK(map.vmfScene()->serialize(map.worldNode()) == bytes);
    CHECK(map.modificationCount() == count);
    CHECK(map.undoCommandName() == undo);
  }
  SECTION("stale model bounds context and transaction button intent cannot place")
  {
    const auto kind = GENERATE(0, 1, 2, 3, 4, 5);
    QTest::mousePress(place, Qt::LeftButton);
    if (kind == 0)
      list->setCurrentIndex(QModelIndex{});
    if (kind == 1)
      widget<QCheckBox>(*browser, "sourcePropModelBounds")->setChecked(false);
    if (kind == 2)
    {
      auto transaction = mdl::Transaction{map, "Cancelled loaded convex Ground"};
      transaction.cancel();
    }
    if (kind == 3)
      browser->hide();
    if (kind == 4)
    {
      env.createDirectory("changed-context");
      map.setGamePath(env.dir() / "changed-context");
    }
    if (kind == 5)
      widget<QDoubleSpinBox>(*browser, "sourcePropPlacementYaw")->setValue(90);
    QTest::mouseRelease(place, Qt::LeftButton);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == bytes);
    CHECK(map.modificationCount() == count);
    CHECK(map.undoCommandName() == undo);
  }
}

TEST_CASE(
  "SourcePropBrowser native oriented Ground uses current 3D terrain",
  "[source-prop-ground-oriented-native]")
{
  const auto* control = std::getenv("SOURCEBROOM_GROUND_ORIENTED_CONTROL");
  if (!control || std::string{control} != "1")
    return;
  const auto flow = GENERATE(0, 1, 2);
  const auto power = GENERATE(size_t{2}, size_t{3}, size_t{4});
  const auto lockUv = GENERATE(false, true);
  const auto degrees = GENERATE(37.25, -23.5);
  CAPTURE(flow, power, lockUv, degrees);
  auto env = fs::TestEnvironment{};
  auto settings = Settings{env.dir() / "settings"};
  content(env);
  // A real ready CPU model with symmetric dyadic XY enclosing bounds.
  // No custom Ground provider, renderer, or placement callback.
  auto model = mdl::test::SyntheticProp{};
  const auto vertices = std::array<std::array<float, 3>, 4>{
    {{-8, -8, -8}, {-8, 8, -8}, {8, -8, 16}, {8, 8, 16}}};
  for (size_t i = 0; i < vertices.size(); ++i)
    for (size_t j = 0; j < 3; ++j)
      mdl::test::put(
        model.vvd, 64 + i * 48 + 16 + j * 4, std::bit_cast<uint32_t>(vertices[i][j]));
  env.createFile("assets/models/props/new.mdl", model.mdl);
  env.createFile("assets/models/props/new.vvd", model.vvd);
  env.createFile("assets/models/props/new.dx90.vtx", model.vtx);
  auto vmfSource = flow == 0 ? mdl::test::displacementBrushFixture(power)
                             : mdl::test::displacementCreationFixture();
  for (size_t at = 0; (at = vmfSource.find("64", at)) != std::string::npos; at += 2)
    vmfSource.replace(at, 2, "96");
  writeNative(env, "oriented.vmf", vmfSource);
  const auto gameInfo = mdl::QuakeGameInfo; // Outlives Map's borrowed reference.
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto environment = app.environmentConfig();
  environment.defaultAssetFolderPaths.push_back(env.dir());
  auto loaded = MapDocument::loadDocument(
                  environment,
                  gameInfo,
                  mdl::MapFormat::SourceVMF,
                  vm::bbox3d{8192},
                  env.dir() / "oriented.vmf",
                  app.taskManager(),
                  app.glManager().resourceManager())
                | kdl::value();
  auto& map = loaded->map();
  auto window = MapWindow{app, std::move(loaded)};
  map.setIsCommandCollationEnabled(false);
  map.editorContext().setAlignmentLock(lockUv);
  map.worldNode().entityPropertyConfig().setDefaultProperties = true;
  map.entityDefinitionManager().setDefinitions({mdl::EntityDefinition{
    .name = "prop_static",
    .propertyDefinitions = {mdl::PropertyDefinition{
      .key = "origin",
      .valueType = mdl::PropertyValueTypes::String{.defaultValue = "16 24 32"}}},
    .pointEntityDefinition =
      mdl::PointEntityDefinition{.bounds = vm::bbox3d{{-4, -6, -12}, {12, 10, 20}}}}});
  if (flow == 2)
  {
    REQUIRE(mdl::removeNodes(map, {map.worldNode().defaultLayer()->children().front()}));
    REQUIRE(
      mdl::createBrush(
        map,
        {{0, 0, 0},
         {96, 0, 0},
         {0, 96, 0},
         {96, 96, 0},
         {0, 0, 96},
         {96, 0, 96},
         {0, 96, 96},
         {96, 96, 96}}));
  }
  auto* terrain =
    dynamic_cast<mdl::BrushNode*>(map.worldNode().defaultLayer()->children().front());
  REQUIRE(terrain);
  auto top = terrain->brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(top);
  const auto binding = terrain->brush().face(*top).lineNumber();
  mdl::deselectAll(map);
  mdl::selectBrushFaces(map, {mdl::BrushFaceHandle{*terrain, *top}});
  if (flow != 0)
    REQUIRE(mdl::createSourceDisplacement(map, power));
  const auto size = (size_t{1} << power) + 1;
  {
    auto transaction = mdl::Transaction{map, "Paint oriented native browser plateau"};
    for (size_t y = 0; y < size; ++y)
      for (size_t x = 0; x < size; ++x)
        REQUIRE(mdl::setSourceDisplacementDistance(map, y, x, -15.875));
    auto attributes = mdl::UpdateBrushFaceAttributes{};
    attributes.materialName = "tools/toolsnodraw";
    attributes.xOffset = mdl::SetValue{13.0f};
    REQUIRE(mdl::setBrushFaceAttributes(map, attributes));
    REQUIRE(mdl::setSourceDisplacementAlpha(map, 0, 0, 17));
    mdl::deselectAll(map);
    mdl::selectNodes(map, {terrain});
    REQUIRE(transaction.commit());
  }
  REQUIRE(mdl::translateSelection(map, {-48, -48, 0.5}));
  REQUIRE(mdl::rotateSelection(map, {0, 0, 0}, {0, 0, 1}, vm::to_radians(degrees)));
  top = terrain->brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(top);
  REQUIRE(terrain->brush().face(*top).lineNumber() == binding);
  REQUIRE(
    (flow == 0
       ? map.vmfScene()->registeredWorldZOriginalDisplacementGroundBinding(*terrain, *top)
       : map.vmfScene()->registeredWorldZCreatedDisplacementGroundBinding(
           *terrain, *top)));
  const auto& terrainMesh = *terrain->brush().face(*top).sourceDisplacement();
  for (const auto& p : terrainMesh.positions())
    REQUIRE(p.z() == 80.625);
  for (size_t y = 0; y < size; ++y)
    for (size_t x = 0; x < size; ++x)
      REQUIRE(terrainMesh.distance(y, x) == -15.875);
  REQUIRE(terrainMesh.alpha(0, 0) == 17);
  mdl::deselectAll(map);
  window.resize(1200, 850);
  window.show();
  REQUIRE(QTest::qWaitForWindowExposed(&window));
  window.browseSourceProps();
  auto* browser = window.findChild<SourcePropBrowser*>();
  REQUIRE(browser);
  waitForCatalogue(*browser);
  widget<QComboBox>(*browser, "sourcePropClass")->setCurrentText("prop_static");
  widget<QLineEdit>(*browser, "sourcePropSearch")->setText("new");
  auto* list = widget<QAbstractItemView>(*browser, "sourcePropModels");
  REQUIRE(QTest::qWaitFor([&] { return list->model()->rowCount() == 1; }, 5000));
  list->setCurrentIndex(list->model()->index(0, 0));
  auto* ground = widget<QCheckBox>(*browser, "sourcePropGroundSupport");
  CHECK_FALSE(ground->isChecked());
  ground->setChecked(true);
  widget<QCheckBox>(*browser, "sourcePropModelBounds")->setChecked(true);
  auto* yaw = widget<QDoubleSpinBox>(*browser, "sourcePropPlacementYaw");
  yaw->setValue(0);
  auto* place = widget<QPushButton>(*browser, "sourcePropPlace");
  REQUIRE(QTest::qWaitFor([&] { return place->isEnabled(); }, 5000));
  const auto bounds = mdl::sourcePropGroundPlacementBounds(
    map, "prop_static", "models/props/new.mdl", true, 0, 0);
  REQUIRE(bounds.is_success());
  REQUIRE(bounds.value() == vm::bbox3d{{-8, -8, -8}, {8, 8, 16}});
  MapView3D* view = nullptr;
  for (auto* candidate : window.findChildren<MapView3D*>())
    if (candidate->isVisible())
    {
      view = candidate;
      break;
    }
  REQUIRE(view);
  REQUIRE(QTest::qWaitFor([&] { return view->isValid(); }, 5000));
  view->setFocus(Qt::OtherFocusReason);
  window.focusChange(nullptr, view);
  REQUIRE(window.currentMapViewBase() == view);
  auto& camera = const_cast<gl::PerspectiveCamera&>(
    static_cast<const gl::PerspectiveCamera&>(static_cast<MapViewBase*>(view)->camera()));
  // The real camera starts exactly 128 above the verified native plateau,
  // preserving actual hit distance under the fixed-ray repeated-rotation test.
  camera.moveTo({0, 0, 208.625f});
  camera.lookAt({0, 0, 80.625f}, {0, 1, 0});
  auto swaps = QSignalSpy{view, &QOpenGLWidget::frameSwapped};
  view->update();
  REQUIRE(QTest::qWaitFor([&] { return !swaps.empty(); }, 5000));
  const auto point = QPointF{view->width() / 2.0, view->height() / 2.0};
  const auto send = [&](const QPointF& local) {
    auto event = QMouseEvent{
      QEvent::MouseMove,
      local,
      QPointF{view->mapToGlobal(local.toPoint())},
      Qt::NoButton,
      Qt::NoButton,
      Qt::NoModifier};
    QApplication::sendEvent(view, &event);
  };
  send(point);
  const auto ray = vm::ray3d{camera.pickRay(float(point.x()), float(point.y()))};
  REQUIRE(ray.origin.x() == 0);
  REQUIRE(ray.origin.y() == 0);
  REQUIRE(ray.direction.x() == 0);
  REQUIRE(ray.direction.y() == 0);
  const auto nativeDistance =
    terrain->brush().face(*top).sourceDisplacement()->intersect(ray);
  REQUIRE(nativeDistance);
  REQUIRE(*nativeDistance == 128);
  const auto nativeHit = ray.origin + ray.direction * *nativeDistance;
  REQUIRE(nativeHit.x() == 0);
  REQUIRE(nativeHit.y() == 0);
  const auto expected = mdl::sourcePropGroundSupport(map, ray, bounds.value());
  REQUIRE(expected);
  REQUIRE(expected->distance == *nativeDistance);
  REQUIRE(expected->position == vm::vec3d{0, 0, 88.625});
  const auto proposal =
    static_cast<const MapViewBase&>(*view).querySourcePropGround(bounds.value());
  REQUIRE(proposal);
  REQUIRE(proposal->revalidate());
  const auto bytes = map.vmfScene()->serialize(map.worldNode());
  const auto worldText = [](const std::string& text) {
    const auto native = mdl::VmfDocument::parse(text);
    for (const auto root : native.roots())
      if (native.decodedKey(root) == "world")
      {
        const auto& entry = native.entries()[root];
        return text.substr(entry.key.offset, entry.end - entry.key.offset);
      }
    FAIL("Native world entry disappeared");
    return std::string{};
  };
  const auto terrainBytes = worldText(bytes);
  const auto count = map.modificationCount();
  const auto undo = map.undoCommandName();
  SECTION("default opt in exact absolute atomic Place and one Undo Redo")
  {
    QTest::mouseClick(place, Qt::LeftButton);
    const auto* added = mdl::selectedSourceProp(map);
    REQUIRE(added);
    REQUIRE(added->entity().property("origin"));
    CHECK(
      vm::parse<double, 3>(*added->entity().property("origin"))
      == std::optional{expected->position});
    const auto placed = map.vmfScene()->serialize(map.worldNode());
    CHECK(placed.find("models/props/new.mdl") != std::string::npos);
    CHECK(worldText(placed) == terrainBytes);
    CHECK(map.modificationCount() > count);
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == bytes);
    CHECK(map.modificationCount() == count);
    map.redoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == placed);
  }
  SECTION("current enclosing ready model yaw bounds and absolute FGD origin")
  {
    const auto placementYaw = GENERATE(37.25, 90.0);
    yaw->setValue(placementYaw);
    const auto currentBounds = mdl::sourcePropGroundPlacementBounds(
      map, "prop_static", "models/props/new.mdl", true, 0, placementYaw);
    REQUIRE(currentBounds.is_success());
    REQUIRE(currentBounds.value().center().x() == 0);
    REQUIRE(currentBounds.value().center().y() == 0);
    const auto supported = mdl::sourcePropGroundSupport(map, ray, currentBounds.value());
    REQUIRE(supported);
    REQUIRE(supported->position == vm::vec3d{0, 0, 88.625});
    QTest::mouseClick(place, Qt::LeftButton);
    const auto* added = mdl::selectedSourceProp(map);
    REQUIRE(added);
    REQUIRE(added->entity().property("origin"));
    CHECK(
      vm::parse<double, 3>(*added->entity().property("origin"))
      == std::optional{supported->position});
    REQUIRE(added->entity().property("angles"));
    CHECK(
      vm::parse<double, 3>(*added->entity().property("angles"))
      == std::optional{vm::vec3d{0, placementYaw, 0}});
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == bytes);
  }
  SECTION("asymmetric current FGD bounds ignore the nonzero default origin")
  {
    widget<QCheckBox>(*browser, "sourcePropModelBounds")->setChecked(false);
    const auto currentBounds = mdl::sourcePropGroundPlacementBounds(
      map, "prop_static", "models/props/new.mdl", false, 0, 0);
    REQUIRE(currentBounds.is_success());
    REQUIRE(currentBounds.value() == vm::bbox3d{{-4, -6, -12}, {12, 10, 20}});
    const auto supported = mdl::sourcePropGroundSupport(map, ray, currentBounds.value());
    REQUIRE(supported);
    REQUIRE(supported->position == vm::vec3d{-4, -2, 92.625});
    QTest::mouseClick(place, Qt::LeftButton);
    const auto* added = mdl::selectedSourceProp(map);
    REQUIRE(added);
    REQUIRE(added->entity().property("origin"));
    CHECK(
      vm::parse<double, 3>(*added->entity().property("origin"))
      == std::optional{supported->position});
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == bytes);
  }
  SECTION("fixed ray repeated rotation changes full proof and old pressed epoch")
  {
    QTest::mousePress(place, Qt::LeftButton);
    {
      auto transaction = mdl::Transaction{map, "Select repeated native world Z rotation"};
      mdl::deselectAll(map);
      mdl::selectNodes(map, {terrain});
      REQUIRE(transaction.commit());
    }
    REQUIRE(mdl::rotateSelection(map, {0, 0, 0}, {0, 0, 1}, vm::to_radians(11.5)));
    const auto fresh = mdl::sourcePropGroundSupport(map, ray, bounds.value());
    REQUIRE(fresh);
    REQUIRE(fresh->position == expected->position);
    REQUIRE(fresh->distance == expected->distance);
    REQUIRE(*fresh != *expected);
    CHECK_FALSE(proposal->revalidate());
    const auto rotatedBytes = map.vmfScene()->serialize(map.worldNode());
    QTest::mouseRelease(place, Qt::LeftButton);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == rotatedBytes);
    const auto captured =
      static_cast<const MapViewBase&>(*view).querySourcePropGround(bounds.value());
    REQUIRE(captured);
    REQUIRE(captured->revalidate());
    QTest::mouseClick(place, Qt::LeftButton);
    const auto* added = mdl::selectedSourceProp(map);
    REQUIRE(added);
    CHECK(
      vm::parse<double, 3>(*added->entity().property("origin"))
      == std::optional{fresh->position});
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == rotatedBytes);
    map.undoCommand();
    CHECK(proposal->revalidate());
    // Exact geometry restoration does not resurrect the button's pressed epoch.
    QTest::mouseRelease(place, Qt::LeftButton);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == bytes);
  }
  SECTION("current local ray camera and viewport invalidate real production proof")
  {
    const auto kind = GENERATE(0, 1, 2, 3);
    if (kind == 0)
      send(point + QPointF{1, 0});
    if (kind == 1)
      camera.moveBy({0.125f, 0, 0});
    if (kind == 2)
    {
      window.resize(1198, 848);
      QApplication::processEvents();
    }
    if (kind == 3)
      camera.setFov(camera.fov() + 1);
    CHECK_FALSE(proposal->revalidate());
    CHECK(map.vmfScene()->serialize(map.worldNode()) == bytes);
    CHECK(map.modificationCount() == count);
    CHECK(map.undoCommandName() == undo);
  }
  SECTION("same scalar off-footprint native rows invalidate full copied proof")
  {
    {
      auto transaction = mdl::Transaction{map, "Inspect native oriented browser samples"};
      mdl::selectBrushFaces(map, {mdl::BrushFaceHandle{*terrain, *top}});
      REQUIRE(transaction.commit());
    }
    const auto alpha = GENERATE(false, true);
    if (alpha)
      REQUIRE(mdl::setSourceDisplacementAlpha(map, 0, 0, 123));
    else
      REQUIRE(mdl::setSourceDisplacementDistance(map, 0, 0, -16.875));
    const auto current = mdl::sourcePropGroundSupport(map, ray, bounds.value());
    REQUIRE(current);
    CHECK(current->position == expected->position);
    CHECK(current->distance == expected->distance);
    CHECK(*current != *expected);
    CHECK_FALSE(proposal->revalidate());
    map.undoCommand();
    CHECK(proposal->revalidate());
    map.redoCommand();
    CHECK_FALSE(proposal->revalidate());
  }
  SECTION("pressed native transaction history yaw and model bounds intent refuse")
  {
    const auto kind = GENERATE(0, 1, 2, 3, 4, 5, 6, 7, 8);
    QTest::mousePress(place, Qt::LeftButton);
    if (kind == 0)
      yaw->setValue(90);
    if (kind == 1)
      widget<QCheckBox>(*browser, "sourcePropModelBounds")->setChecked(false);
    if (kind == 2)
    {
      auto transaction = mdl::Transaction{map, "Cancelled native Ground intent"};
      transaction.cancel();
    }
    if (kind == 3)
    {
      mdl::lockNodes(map, {terrain});
      map.undoCommand();
    }
    if (kind == 4)
    {
      mdl::hideNodes(map, {terrain});
      map.undoCommand();
    }
    if (kind == 5)
      ground->setChecked(false);
    if (kind == 6)
      browser->hide();
    if (kind == 7)
    {
      env.createDirectory("changed-context");
      map.setGamePath(env.dir() / "changed-context");
    }
    if (kind == 8)
      list->setCurrentIndex(QModelIndex{});
    QTest::mouseRelease(place, Qt::LeftButton);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == bytes);
    CHECK(map.modificationCount() == count);
    CHECK(map.undoCommandName() == undo);
  }
}
} // namespace tb::ui

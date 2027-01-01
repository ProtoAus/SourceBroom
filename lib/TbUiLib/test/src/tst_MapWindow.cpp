/*
 Copyright (C) 2026 Kristian Duske

 This file is part of TrenchBroom.

 TrenchBroom is free software: you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation, either version 3 of the License, or
 (at your option) any later version.

 TrenchBroom is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.

 You should have received a copy of the GNU General Public License
 along with TrenchBroom. If not, see <http://www.gnu.org/licenses/>.
 */

#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QEvent>
#include <QFileDialog>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMimeData>
#include <QObject>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>
#include <QOpenGLFunctions_2_1>
#include <QOpenGLVersionFunctionsFactory>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSettings>
#include <QSpinBox>
#include <QTest>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>

#include "TestEnvironment.h"
#include "base/Result.h"
#include "gl/ActiveShader.h"
#include "gl/GlManager.h"
#include "gl/Material.h"
#include "gl/MaterialCollection.h"
#include "gl/MaterialManager.h"
#include "gl/MaterialRenderFunc.h"
#include "gl/PerspectiveCamera.h"
#include "gl/Resource.h"
#include "gl/ResourceManager.h"
#include "gl/ShaderManager.h"
#include "gl/Shaders.h"
#include "gl/TestGl.h"
#include "gl/TestUtils.h"
#include "gl/Texture.h"
#include "gl/TextureResource.h"
#include "gl/VboManager.h"
#include "gl/VertexAttributeType.h"
#include "mdl/BrushBuilder.h"
#include "mdl/BrushFace.h"
#include "mdl/BrushFaceHandle.h"
#include "mdl/BrushNode.h"
#include "mdl/BrushRendererBrushCache.h"
#include "mdl/EditorContext.h"
#include "mdl/EntityDefinition.h"
#include "mdl/EntityDefinitionManager.h"
#include "mdl/EnvironmentConfig.h"
#include "mdl/EntityNode.h"
#include "mdl/GameConfigFixture.h"
#include "mdl/Grid.h"
#include "mdl/GroupNode.h"
#include "mdl/LayerNode.h"
#include "mdl/Map.h"
#include "mdl/MapFormat.h"
#include "mdl/Map_Assets.h"
#include "mdl/Map_Brushes.h"
#include "mdl/Map_Entities.h"
#include "mdl/Map_Geometry.h"
#include "mdl/Map_Groups.h"
#include "mdl/Map_NativeCameras.h"
#include "mdl/Map_NativeVisgroups.h"
#include "mdl/Map_Nodes.h"
#include "mdl/Map_Selection.h"
#include "mdl/SourceEditorMetadata.h"
#include "mdl/TransactionScope.h"
#include "mdl/VmfScene.h"
#include "mdl/TestFactory.h"
#include "mdl/WorldNode.h"
#include "render/BrushRendererArrays.h"
#include "ui/AppControllerFixture.h"
#include "ui/CatchConfig.h"
#include "ui/DisableNativeDialogs.h"
#include "ui/CollapsibleTitledPanel.h"
#include "ui/CrashDialog.h"
#include "ui/CrashReporter.h"
#include "ui/FaceAttribsEditor.h"
#include "ui/GlQt.h"
#include "ui/LayerEditor.h"
#include "ui/MapDocument.h"
#include "ui/MapDocumentFixture.h"
#include "ui/MapViewBase.h"
#include "ui/MapViewToolBox.h"
#include "ui/MapWindow.h"
#include "ui/MapWindowManager.h"
#include "ui/MaterialCollectionEditor.h"
#include "ui/NativeCameraEditor.h"
#include "ui/NativeVisgroupEditor.h"
#include "ui/QPathUtils.h"
#include "ui/SourceBuild.h"
#include "ui/SourceBuildDialog.h"
#include "ui/SourceDisplacementPaintBar.h"
#include "ui/SourceToolsDialog.h"
#include "ui/SwitchableMapViewContainer.h"
#include "ui/TabBook.h"
#include "ui/WidgetShowObserver.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

namespace tb::ui
{

// Keep even default-constructed QSettings used by MapWindow inside the owned fixture.
class NativeGroupSettingsScope
{
  QSettings::Format m_previous = QSettings::defaultFormat();

public:
  explicit NativeGroupSettingsScope(const std::filesystem::path& path)
  {
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(
      QSettings::IniFormat, QSettings::UserScope, QString::fromStdString(path.string()));
    QSettings::setPath(
      QSettings::IniFormat,
      QSettings::SystemScope,
      QString::fromStdString(path.string()));
  }
  ~NativeGroupSettingsScope() { QSettings::setDefaultFormat(m_previous); }
};

TEST_CASE("MapWindow native Cut checks the clipboard before removal", "[vmf]")
{
  // Never replace a developer's desktop clipboard when running the regular suite.
  if (QApplication::platformName() != "offscreen")
  {
    SKIP("Requires an isolated offscreen clipboard");
  }
  const auto supported = GENERATE(true, false);
  auto env = fs::TestEnvironment{};
  auto settings = NativeGroupSettingsScope{env.dir()};
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  const auto path = env.dir() / "cut.vmf";
  const auto original = std::string{"world { id 1 classname worldspawn }\n"}
                        + "entity { id 2 classname info_target targetname marker "
                        + (supported ? "" : "opaque { unknown data } ") + "}\n";
  {
    auto stream = std::ofstream{path, std::ios::binary};
    stream << original;
    REQUIRE(stream);
  }
  auto loaded = MapDocument::loadDocument(
    app.environmentConfig(),
    mdl::QuakeGameInfo,
    mdl::MapFormat::SourceVMF,
    vm::bbox3d{8192},
    path,
    app.taskManager(),
    app.glManager().resourceManager());
  REQUIRE(loaded.is_success());
  auto window = MapWindow{app, std::move(loaded) | kdl::value()};
  window.setAttribute(Qt::WA_DontShowOnScreen);
  window.show();
  QApplication::setActiveWindow(&window);
  auto* view = window.currentMapViewBase();
  REQUIRE(view);
  view->setFocus();
  view->setIsCurrent(true);
  auto& map = window.document().map();
  auto* layer = map.worldNode().defaultLayer();
  REQUIRE(layer->childCount() == 1);
  mdl::selectNodes(map, {layer->children().front()});
  auto* clipboard = QApplication::clipboard();
  clipboard->setText("previous contents");
  REQUIRE(window.canCutSelection());
  window.cutSelection();
  if (!supported)
  {
    CHECK(clipboard->text() == "previous contents");
    CHECK(layer->childCount() == 1);
    CHECK(map.selection().hasNodes());
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    return;
  }
  REQUIRE(layer->childCount() == 0);
  REQUIRE(clipboard->text().startsWith("// SourceBroom native VMF copy "));
  REQUIRE(window.canPaste());
  window.pasteAtOriginalPosition();
  REQUIRE(layer->childCount() == 1);
  CHECK(
    map.vmfScene()->serialize(map.worldNode()).find("targetname marker")
    != std::string::npos);
  window.undo();
  CHECK(layer->childCount() == 0);
  window.undo();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  CHECK(map.selection().hasNodes());
}

TEST_CASE("MapWindow native Save As appends VMF and recovers legacy build paths")
{
  struct WidgetDialogs
  {
    bool previous = QApplication::testAttribute(Qt::AA_DontUseNativeDialogs);
    WidgetDialogs() { QApplication::setAttribute(Qt::AA_DontUseNativeDialogs, true); }
    ~WidgetDialogs()
    {
      QApplication::setAttribute(Qt::AA_DontUseNativeDialogs, previous);
    }
  } widgetDialogs;
  const auto build = GENERATE(false, true);
  auto env = fs::TestEnvironment{};
  auto settings = NativeGroupSettingsScope{env.dir()};
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  const auto source = std::string{"world { id 1 classname worldspawn }\n"};
  const auto original = env.dir() / (build ? "legacy" : "original.vmf");
  {
    auto stream = std::ofstream{original, std::ios::binary};
    stream << source;
    REQUIRE(stream);
  }
  auto loaded = MapDocument::loadDocument(
    app.environmentConfig(),
    mdl::QuakeGameInfo,
    mdl::MapFormat::SourceVMF,
    vm::bbox3d{8192},
    original,
    app.taskManager(),
    app.glManager().resourceManager());
  REQUIRE(loaded.is_success());
  auto window = MapWindow{app, std::move(loaded) | kdl::value()};
  const auto target = env.dir() / "typed map";
  auto seenSuffix = QString{};
  auto accepted = false;
  auto saveDialog = WidgetShowObserver<QFileDialog>{[&](QFileDialog& dialog) {
    seenSuffix = dialog.defaultSuffix();
    dialog.selectFile(pathAsQPath(target));
    accepted = QMetaObject::invokeMethod(&dialog, "accept", Qt::DirectConnection);
    QTimer::singleShot(1000, &dialog, &QDialog::reject);
  }};
  if (build)
    window.showCompileDialog();
  else
    CHECK(window.saveDocumentAs());
  QCoreApplication::processEvents();
  REQUIRE(saveDialog.observed());
  CHECK(accepted);
  CHECK(seenSuffix == "vmf");
  CHECK(
    window.document().map().path() == std::filesystem::path{target.string() + ".vmf"});
  CHECK(std::filesystem::is_regular_file(target.string() + ".vmf"));
  CHECK_FALSE(std::filesystem::exists(target));
  auto input = std::ifstream{original, std::ios::binary};
  CHECK(std::string{std::istreambuf_iterator<char>{input}, {}} == source);
  auto* dialog = window.findChild<SourceBuildDialog*>();
  CHECK((dialog != nullptr) == build);
  if (dialog)
    dialog->close(); // Never start a compiler or mutate a real profile.
}

TEST_CASE("MapWindow suggests the documents folder and .vmf for a new native map")
{
  const auto disableNativeDialogs = DisableNativeDialogs{};
  auto env = fs::TestEnvironment{};
  auto settings = NativeGroupSettingsScope{env.dir()};
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  {
    auto stream = std::ofstream{env.dir() / "starter.vmf", std::ios::binary};
    stream << "world { id 1 classname worldspawn }\n";
    REQUIRE(stream);
  }
  // The map keeps a reference to the game info, so it must outlive the window.
  auto gameInfo = mdl::QuakeGameInfo;
  gameInfo.gameConfig.path = env.dir() / "GameConfig.cfg";
  gameInfo.gameConfig.fileFormats = {
    {.format = "Source VMF", .initialMap = "starter.vmf"}};
  auto created = MapDocument::createDocument(
    app.environmentConfig(),
    gameInfo,
    mdl::MapFormat::SourceVMF,
    vm::bbox3d{8192},
    app.taskManager(),
    app.glManager().resourceManager());
  REQUIRE(created.is_success());
  auto window = MapWindow{app, std::move(created) | kdl::value()};
  auto suggested = std::filesystem::path{};
  auto saveDialog = WidgetShowObserver<QFileDialog>{[&](QFileDialog& dialog) {
    suggested = pathFromQString(dialog.selectedFiles().value(0));
    QTimer::singleShot(0, &dialog, &QDialog::reject);
  }};
  CHECK_FALSE(window.saveDocumentAs());
  REQUIRE(saveDialog.observed());
  CHECK(suggested.filename() == "unnamed.vmf");
  // Windows can spell the same folder with a short name, such as RUNNER~1.
  CHECK(
    std::filesystem::equivalent(
      suggested.parent_path(), app.environmentConfig().documentsFolderPath));
}

TEST_CASE("NativeCamera UI actual MapWindow live authoring and history")
{
  auto env = fs::TestEnvironment{};
  auto settings = NativeGroupSettingsScope{env.dir()};
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  const auto source = std::string{
    "world { id 1 classname worldspawn }\r\n"
    "cameras { activecamera 0 camera { position \"[1 2 3]\" look \"[1 3 3]\" } }\r\n"};
  const auto path = env.dir() / "camera-live.vmf";
  {
    auto stream = std::ofstream{path, std::ios::binary};
    stream << source;
    REQUIRE(stream);
  }
  auto loaded = MapDocument::loadDocument(
    app.environmentConfig(),
    mdl::QuakeGameInfo,
    mdl::MapFormat::SourceVMF,
    vm::bbox3d{8192},
    path,
    app.taskManager(),
    app.glManager().resourceManager());
  REQUIRE(loaded.is_success());
  auto window = MapWindow{app, std::move(loaded) | kdl::value()};
  auto& map = window.document().map();
  REQUIRE(
    mdl::SourceEditorMetadata::read(map.vmfScene()->document()).cameras.size() == 1);
  REQUIRE(mdl::setEntityProperty(map, "camera_ui_control", "acted"));
  CHECK(
    map.vmfScene()->serialize(map.worldNode()).find("camera_ui_control")
    != std::string::npos);
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  auto* views = window.findChild<SwitchableMapViewContainer*>();
  REQUIRE(views);
  const auto viewPositionBefore = views->perspectiveCamera().position();
  const auto viewDirectionBefore = views->perspectiveCamera().direction();
  auto* panel = window.findChild<QWidget*>("nativeCameraEditor");
  REQUIRE(panel);
  auto* eye = panel->findChild<QLineEdit*>("nativeCameraEye");
  auto* apply = panel->findChild<QPushButton*>("nativeCameraApply");
  REQUIRE(eye);
  REQUIRE(apply);
  REQUIRE(apply->isEnabled());
  eye->setText("10 20 30");
  eye->setModified(true);
  apply->click();
  CHECK(map.vmfScene()->cameras().records[0].eye == vm::vec3d{10, 20, 30});
  CHECK(map.modified());
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  map.redoCommand();
  CHECK(map.vmfScene()->cameras().records[0].eye == vm::vec3d{10, 20, 30});
  auto* records = panel->findChild<QComboBox*>("nativeCameraRecords");
  auto* active = panel->findChild<QComboBox*>("nativeCameraActive");
  auto* activeApply = panel->findChild<QPushButton*>("nativeCameraApplyActive");
  auto* add = panel->findChild<QPushButton*>("nativeCameraAdd");
  auto* remove = panel->findChild<QPushButton*>("nativeCameraDelete");
  auto* clear = panel->findChild<QPushButton*>("nativeCameraRemove");
  REQUIRE(records);
  REQUIRE(active);
  REQUIRE(activeApply);
  REQUIRE(add);
  REQUIRE(remove);
  REQUIRE(clear);
  active->setCurrentIndex(0);
  activeApply->click();
  CHECK(map.vmfScene()->cameras().active.kind == mdl::NativeCameraActiveKind::Absent);
  active->setCurrentIndex(1);
  activeApply->click();
  CHECK(map.vmfScene()->cameras().active.kind == mdl::NativeCameraActiveKind::None);
  add->click();
  REQUIRE(records->count() == 2);
  const auto retained = map.vmfScene()->cameras().records[1].id;
  active->setCurrentIndex(3);
  activeApply->click();
  CHECK(map.vmfScene()->cameras().active.camera == retained);
  records->setCurrentIndex(0);
  remove->click();
  REQUIRE(records->count() == 1);
  CHECK(map.vmfScene()->cameras().active.camera == retained);
  CHECK(map.vmfScene()->cameras().records[0].id == retained);
  clear->click();
  CHECK_FALSE(map.vmfScene()->cameras().present);
  map.undoCommand();
  CHECK(map.vmfScene()->cameras().present);
  REQUIRE(map.vmfScene()->cameras().records.size() == 1);
  CHECK(map.vmfScene()->cameras().records[0].id == retained);
  CHECK(views->perspectiveCamera().position() == viewPositionBefore);
  CHECK(views->perspectiveCamera().direction() == viewDirectionBefore);
  auto original = std::ifstream{path, std::ios::binary};
  CHECK(
    std::string{
      std::istreambuf_iterator<char>{original}, std::istreambuf_iterator<char>{}}
    == source);
  auto* capture = panel->findChild<QPushButton*>("nativeCameraCapture");
  REQUIRE(capture); // Acting native-camera/history controls precede missing workflow.
  REQUIRE(capture->isEnabled());
  auto* perspectiveView = static_cast<MapViewBase*>(nullptr);
  auto* orthographicView = static_cast<MapViewBase*>(nullptr);
  for (auto* view : window.findChildren<MapViewBase*>())
  {
    if (view->camera().perspectiveProjection())
    {
      perspectiveView = view;
    }
    else
    {
      orthographicView = view;
    }
  }
  REQUIRE(perspectiveView);
  auto& camera = perspectiveView->camera();
  camera.moveTo({11, 22, 33});
  camera.setDirection({0, 1, 0}, {0, 0, 1});
  qApp->focusChanged(
    nullptr, perspectiveView); // Exercise the owning window's focus route.
  const auto bytesBeforeCapture = map.vmfScene()->serialize(map.worldNode());
  const auto countBeforeCapture = map.modificationCount();
  const auto redoBeforeCapture = map.redoCommandName();
  auto* look = panel->findChild<QLineEdit*>("nativeCameraLook");
  REQUIRE(look);
  capture->click();
  CHECK(eye->text() == "11 22 33");
  CHECK(look->text() == "11 86 33"); // Absolute target64 units along the active view.
  CHECK(eye->isModified());
  CHECK(look->isModified());
  CHECK(map.modificationCount() == countBeforeCapture);
  CHECK(map.redoCommandName() == redoBeforeCapture);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == bytesBeforeCapture);
  CHECK(camera.position() == vm::vec3f{11, 22, 33});
  CHECK(camera.direction() == vm::vec3f{0, 1, 0});
  apply->click(); // Draft capture is not itself a native write; this explicit action is.
  CHECK(map.vmfScene()->cameras().records[0].eye == vm::vec3d{11, 22, 33});
  CHECK(map.vmfScene()->cameras().records[0].look == vm::vec3d{11, 86, 33});
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == bytesBeforeCapture);
  eye->setText("77 88 99");
  eye->setModified(true);
  REQUIRE(QMetaObject::invokeMethod(apply, "pressed"));
  capture->click(); // Reading a new draft cancels an older pressed write intent.
  REQUIRE(QMetaObject::invokeMethod(apply, "clicked"));
  CHECK(map.modificationCount() == countBeforeCapture);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == bytesBeforeCapture);
  REQUIRE(orthographicView);
  qApp->focusChanged(nullptr, orthographicView);
  eye->setText("8 8 8");
  capture->click();
  CHECK(eye->text() == "8 8 8"); // Do not guess another pane when2D is active.
  CHECK(map.modificationCount() == countBeforeCapture);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == bytesBeforeCapture);
  qApp->focusChanged(nullptr, perspectiveView);
  {
    auto standalone = NativeCameraEditor{window.document()};
    auto* disabled = standalone.findChild<QPushButton*>("nativeCameraCapture");
    REQUIRE(disabled);
    CHECK_FALSE(disabled->isEnabled());
  }
  {
    auto invalid = NativeCameraEditor{
      window.document(), nullptr, [] {
        return std::optional<NativeCameraDraft>{NativeCameraDraft{{1, 2, 3}, {1, 2, 3}}};
      }};
    auto* invalidEye = invalid.findChild<QLineEdit*>("nativeCameraEye");
    auto* invalidCapture = invalid.findChild<QPushButton*>("nativeCameraCapture");
    REQUIRE(invalidEye);
    REQUIRE(invalidCapture);
    const auto unchangedDraft = invalidEye->text();
    invalidCapture->click();
    CHECK(invalidEye->text() == unchangedDraft);
    CHECK(map.modificationCount() == countBeforeCapture);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == bytesBeforeCapture);
  }
  for (const auto* name :
       {"sourceMapCamerasSection",
        "sourceMapCordonsSection",
        "sourceMapVisgroupsSection"})
  {
    auto* section = window.findChild<CollapsibleTitledPanel*>(name);
    REQUIRE(section);
    CHECK_FALSE(section->expanded());
  }
  auto* go = panel->findChild<QPushButton*>("cameraGoToView");
  REQUIRE(go);
  eye->setText("16 32 64");
  look->setText("80 32 64");
  go->click();
  CHECK(camera.position() == vm::vec3f{16, 32, 64});
  CHECK(camera.direction() == vm::vec3f{1, 0, 0});
  CHECK(map.modificationCount() == countBeforeCapture);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == bytesBeforeCapture);
  look->setText("16 32 64");
  go->click();
  CHECK(camera.position() == vm::vec3f{16, 32, 64});
  CHECK(map.vmfScene()->serialize(map.worldNode()) == bytesBeforeCapture);
}

TEST_CASE("Local crash probe", "[.CrashReportProbe]")
{
  const auto directory = qEnvironmentVariable("SOURCEBROOM_OWNED_CRASH_PROBE");
  if (directory.isEmpty())
  {
    SKIP("Only run as an owned subprocess with an explicit diagnostic directory");
  }
  const auto root = std::filesystem::path{directory.toStdString()};
  REQUIRE(std::filesystem::is_directory(root));
  auto settings = NativeGroupSettingsScope{root};
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  const auto source = root / "owned-probe.vmf";
  REQUIRE_FALSE(std::filesystem::exists(source));
  {
    auto out = std::ofstream{source};
    out << "world { id 1 classname worldspawn }\n";
    REQUIRE(out);
  }
  REQUIRE(app.mapWindowManager()
            .loadDocument(
              mdl::QuakeGameInfo, mdl::MapFormat::SourceVMF, vm::bbox3d{8192}, source)
            .is_success());
  auto reporter = CrashReporter{app};
  QTimer::singleShot(0, [] {
    for (auto* widget : QApplication::topLevelWidgets())
    {
      if (auto* dialog = dynamic_cast<CrashDialog*>(widget))
      {
        dialog->reject();
        return;
      }
    }
  });
  std::raise(SIGABRT); // Expected subprocess exit; never run in the full suite.
  FAIL("Abort unexpectedly returned");
}

TEST_CASE("Crash dialog makes local diagnostics explicit", "[MappingUsability]")
{
  auto dialog = CrashDialog{"synthetic refusal", "owned/report.txt", {}, {}};
  CHECK(dialog.windowTitle().contains("SourceBroom"));
  const auto labels = dialog.findChildren<QLabel*>();
  CHECK(std::ranges::any_of(labels, [](const auto* label) {
    return label->text().contains("Nothing is uploaded automatically");
  }));
  const auto buttons = dialog.findChildren<QPushButton*>();
  for (const auto& text : {"Copy report", "Open report folder", "Open bug report…"})
  {
    CHECK(std::ranges::any_of(buttons, [&](const auto* button) {
      return button->text() == text;
    }));
  }
}

TEST_CASE("NativeCamera UI freezes field intent and rejects stale row releases")
{
  auto env = fs::TestEnvironment{};
  auto settings = NativeGroupSettingsScope{env.dir()};
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  const auto source = std::string{
    "world { id 1 classname worldspawn }\n"
    "cameras { activecamera 0 camera { position \"[1 2 3]\" look \"[1 3 3]\" }"
    " camera { position \"[4 5 6]\" look \"[4 6 6]\" } }\n"};
  const auto path = env.dir() / "camera-stale.vmf";
  {
    auto stream = std::ofstream{path, std::ios::binary};
    stream << source;
    REQUIRE(stream);
  }
  auto loaded = MapDocument::loadDocument(
    app.environmentConfig(),
    mdl::QuakeGameInfo,
    mdl::MapFormat::SourceVMF,
    vm::bbox3d{8192},
    path,
    app.taskManager(),
    app.glManager().resourceManager());
  REQUIRE(loaded.is_success());
  auto window = MapWindow{app, std::move(loaded) | kdl::value()};
  auto& map = window.document().map();
  auto* panel = window.findChild<QWidget*>("nativeCameraEditor");
  REQUIRE(panel);
  auto* records = panel->findChild<QComboBox*>("nativeCameraRecords");
  auto* eye = panel->findChild<QLineEdit*>("nativeCameraEye");
  auto* apply = panel->findChild<QPushButton*>("nativeCameraApply");
  auto* add = panel->findChild<QPushButton*>("nativeCameraAdd");
  auto* status = panel->findChild<QLabel*>("nativeCameraStatus");
  REQUIRE(records);
  REQUIRE(eye);
  REQUIRE(apply);
  REQUIRE(add);
  REQUIRE(status);
  const auto press = [](QPushButton* button) {
    REQUIRE(QMetaObject::invokeMethod(button, "pressed", Qt::DirectConnection));
  };
  const auto release = [](QPushButton* button) {
    REQUIRE(
      QMetaObject::invokeMethod(
        button, "clicked", Qt::DirectConnection, Q_ARG(bool, false)));
  };
  eye->setText("50 60 70");
  eye->setModified(true);
  press(apply);
  eye->setText("80 90 100");
  eye->setModified(true);
  release(apply);
  CHECK(map.vmfScene()->cameras().records[0].eye == vm::vec3d{50, 60, 70});
  eye->setText("11 12 13");
  eye->setModified(true);
  press(apply);
  const auto count = map.modificationCount();
  records->setCurrentIndex(1);
  release(apply);
  CHECK(map.modificationCount() == count);
  CHECK(status->text().contains("Stale"));
  CHECK(map.vmfScene()->cameras().records[1].eye == vm::vec3d{4, 5, 6});
  records->setCurrentIndex(0);
  eye->setText("14 15 16");
  eye->setModified(true);
  press(apply);
  auto changed = mdl::NativeCameraRequest{mdl::nativeCameras(map)};
  changed.records[1].look = {7, 8, 9};
  REQUIRE(
    mdl::applyNativeCameras(map, changed).status
    == mdl::NativeCameraApplyStatus::Changed);
  const auto after = map.modificationCount();
  release(apply);
  CHECK(map.modificationCount() == after);
  CHECK(status->text().contains("Stale"));
  CHECK(map.vmfScene()->cameras().records[0].eye == vm::vec3d{50, 60, 70});
  eye->setText("20 30 40");
  eye->setModified(true);
  press(apply);
  press(add);
  release(apply);
  CHECK(map.modificationCount() == after);
  release(add);
  CHECK(map.vmfScene()->cameras().records.size() == 3);
  CHECK(map.modificationCount() == after + 1);
  const auto bytes = map.vmfScene()->serialize(map.worldNode());
  const auto unchanged = map.modificationCount();
  eye->setText("invalid");
  eye->setModified(true);
  apply->click();
  CHECK(map.modificationCount() == unchanged);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == bytes);
}
TEST_CASE("NativeCamera UI readonly unsupported and nonnative modes deny authoring")
{
  const auto kind = GENERATE(0, 1, 2, 3);
  auto env = fs::TestEnvironment{};
  auto settings = NativeGroupSettingsScope{env.dir()};
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto source = std::string{
    "world { id 1 classname worldspawn }\n"
    "cameras { activecamera 0 camera { position \"[1 2 3]\" look \"[1 3 3]\" } }\n"};
  if (kind == 1)
  {
    source = "versioninfo { formatversion 999 }\n" + source;
  }
  if (kind == 2)
  {
    source += "cameras {}\n";
  }
  if (kind == 3)
  {
    source = "{\n\"classname\" \"worldspawn\"\n}\n";
  }
  const auto path = env.dir() / (kind == 3 ? "other.map" : "restricted.vmf");
  {
    auto stream = std::ofstream{path, std::ios::binary};
    stream << source;
    REQUIRE(stream);
  }
  auto loaded = MapDocument::loadDocument(
    app.environmentConfig(),
    mdl::QuakeGameInfo,
    kind == 3 ? mdl::MapFormat::Standard : mdl::MapFormat::SourceVMF,
    vm::bbox3d{8192},
    path,
    app.taskManager(),
    app.glManager().resourceManager(),
    kind == 0);
  REQUIRE(loaded.is_success());
  auto window = MapWindow{app, std::move(loaded) | kdl::value()};
  auto& map = window.document().map();
  auto* panel = window.findChild<QWidget*>("nativeCameraEditor");
  REQUIRE(panel);
  if (kind == 3)
  {
    CHECK(panel->isHidden());
  }
  for (const auto* name :
       {"nativeCameraCapture",
        "nativeCameraAdd",
        "nativeCameraApply",
        "nativeCameraDelete",
        "nativeCameraApplyActive",
        "nativeCameraRemove"})
  {
    auto* button = panel->findChild<QPushButton*>(name);
    REQUIRE(button);
    CHECK_FALSE(button->isEnabled());
    button->click();
  }
  CHECK_FALSE(map.modified());
  CHECK_FALSE(map.undoCommandName());
  if (kind != 3)
  {
    CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
    auto* inspect = window.findAction("Menu/Run/Source Tools...");
    REQUIRE(inspect);
    CHECK(inspect->isEnabled());
  }
}

TEST_CASE(
  "Source compile dialog uses the document content directory", "[SourceBuildSetup]")
{
  auto env = fs::TestEnvironment{};
  auto settings = NativeGroupSettingsScope{env.dir()};
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  const auto path = env.dir() / "compile-context.vmf";
  const auto gamePath = env.dir() / "Other Steam library" / "CSS" / "cstrike";
  std::filesystem::create_directories(gamePath);
  const auto source = std::string{"world { id 1 classname worldspawn }\n"};
  {
    auto stream = std::ofstream{path, std::ios::binary};
    stream << source;
    REQUIRE(stream);
  }
  auto loaded = MapDocument::loadDocument(
    app.environmentConfig(),
    mdl::QuakeGameInfo,
    mdl::MapFormat::SourceVMF,
    vm::bbox3d{8192},
    path,
    app.taskManager(),
    app.glManager().resourceManager());
  REQUIRE(loaded.is_success());
  auto document = std::move(loaded) | kdl::value();
  document->map().setGamePath(gamePath);
  auto window = MapWindow{app, std::move(document)};
  window.showCompileDialog();
  auto* dialog = window.findChild<SourceBuildDialog*>();
  REQUIRE(dialog);
  auto* game = dialog->findChild<QLineEdit*>("sourceBuildGameDirectory");
  REQUIRE(game);
  CHECK(game->text() == pathAsQPath(gamePath));
  auto* build = dialog->findChild<SourceBuild*>();
  REQUIRE(build);
  CHECK_FALSE(build->running());
  CHECK_FALSE(window.document().map().modified());
  CHECK(
    window.document().map().vmfScene()->serialize(window.document().map().worldNode())
    == source);
}

TEST_CASE("Source tools direct saved action is safe for read-only and unsaved maps")
{
  auto env = fs::TestEnvironment{};
  auto settings = NativeGroupSettingsScope{env.dir()};
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  SECTION("saved native snapshots work in editable and explicit read-only modes")
  {
    const auto preview = GENERATE(false, true);
    INFO("read-only snapshot preview: " << preview);
    const auto source = std::string{
      "world { id 1 classname worldspawn }\n"
      "cameras { activecamera 0 camera { position \"[40 50 60]\" look \"[40 60 60]\" } "
      "}\n"};
    const auto path = env.dir() / "source-tools.vmf";
    {
      auto stream = std::ofstream{path, std::ios::binary};
      stream << source;
      REQUIRE(stream);
    }
    auto loaded = MapDocument::loadDocument(
      app.environmentConfig(),
      mdl::QuakeGameInfo,
      mdl::MapFormat::SourceVMF,
      vm::bbox3d{8192},
      path,
      app.taskManager(),
      app.glManager().resourceManager(),
      preview);
    REQUIRE(loaded.is_success());
    auto window = MapWindow{app, std::move(loaded) | kdl::value()};
    auto& map = window.document().map();
    REQUIRE(map.isReadOnlyVmfPreview() == preview);
    if (!preview)
    {
      REQUIRE(mdl::setEntityProperty(map, "unsaved_tools_probe", "draft"));
    }
    const auto modifications = map.modificationCount();
    const auto before = map.vmfScene()->serialize(map.worldNode());
    if (preview)
    {
      for (const auto* actionPath : {"Menu/Run/Compile...", "Menu/Run/Launch..."})
      {
        auto* blocked = window.findAction(actionPath);
        REQUIRE(blocked);
        CHECK_FALSE(blocked->isEnabled());
      }
      window.showCompileDialog();
      CHECK_FALSE(window.findChild<SourceBuildDialog*>());
      CHECK_FALSE(window.findChild<SourceBuild*>());
    }
    auto legacy =
      SourceToolsDialog{nullptr, pathAsQString(path), SourceBspTarget::Generic};
    auto* oldEye = legacy.findChild<QPushButton*>("sourceMetadataGoCamera");
    REQUIRE(oldEye);
    REQUIRE(oldEye->isEnabled());
    auto* action = window.findAction("Menu/Run/Source Tools...");
    CHECK(action);
    if (action)
    {
      REQUIRE(action->isEnabled());
      action->trigger();
      QApplication::processEvents();
      auto* tools = window.findChild<SourceToolsDialog*>();
      REQUIRE(tools);
      CHECK(window.findChildren<SourceToolsDialog*>().size() == 1);
      action->trigger();
      QApplication::processEvents();
      CHECK(window.findChild<SourceToolsDialog*>() == tools);
      CHECK(window.findChildren<SourceToolsDialog*>().size() == 1);
      CHECK_FALSE(window.findChild<SourceBuildDialog*>());
      CHECK_FALSE(window.findChild<SourceBuild*>());
      auto* target = tools->findChild<QComboBox*>("sourcePackTarget");
      REQUIRE(target);
      CHECK(
        target->currentIndex() == static_cast<int>(loadSourceBuildSettings().bspTarget));
      auto* views = window.findChild<SwitchableMapViewContainer*>();
      REQUIRE(views);
      views->moveCameraToPosition(vm::vec3f{}, false, vm::vec3f{-1, 0, 0});
      auto* eye = tools->findChild<QPushButton*>("sourceMetadataGoCamera");
      auto* view = tools->findChild<QPushButton*>("sourceMetadataGoCameraView");
      REQUIRE(eye);
      REQUIRE(view);
      eye->click();
      QTest::qWait(MapViewBase::DefaultCameraAnimationDuration + 80);
      CHECK(
        vm::length(views->perspectiveCamera().position() - vm::vec3f{40, 50, 60})
        < 0.0001f);
      CHECK(views->perspectiveCamera().direction() == vm::vec3f{-1, 0, 0});
      view->click();
      QTest::qWait(MapViewBase::DefaultCameraAnimationDuration + 80);
      CHECK(
        vm::length(views->perspectiveCamera().direction() - vm::vec3f{0, 1, 0})
        < 0.00001f);
      CHECK(map.modificationCount() == modifications);
      CHECK(map.vmfScene()->serialize(map.worldNode()) == before);
      auto original = std::ifstream{path, std::ios::binary};
      CHECK(
        std::string{
          std::istreambuf_iterator<char>{original}, std::istreambuf_iterator<char>{}}
        == source);
    }
  }
  SECTION("unsaved native and non-native documents have no saved-tools entry authority")
  {
    const auto format = GENERATE(mdl::MapFormat::SourceVMF, mdl::MapFormat::Standard);
    auto gameInfo = mdl::QuakeGameInfo;
    if (format == mdl::MapFormat::SourceVMF)
    {
      const auto starter = env.dir() / "starter.vmf";
      auto stream = std::ofstream{starter, std::ios::binary};
      stream << "world { id 1 classname worldspawn }";
      REQUIRE(stream);
      stream.close();
      gameInfo.gameConfig.fileFormats = {{"Source VMF", starter}};
    }
    auto created = MapDocument::createDocument(
      app.environmentConfig(),
      gameInfo,
      format,
      vm::bbox3d{8192},
      app.taskManager(),
      app.glManager().resourceManager());
    REQUIRE(created.is_success());
    auto window = MapWindow{app, std::move(created) | kdl::value()};
    CHECK_FALSE(window.document().map().persistent());
    auto* action = window.findAction("Menu/Run/Source Tools...");
    CHECK(action);
    if (action)
    {
      CHECK_FALSE(action->isEnabled());
      action->trigger();
      window.showSourceToolsDialog();
      QApplication::processEvents();
      CHECK_FALSE(window.findChild<SourceToolsDialog*>());
      CHECK_FALSE(window.findChild<SourceBuild*>());
    }
  }
  SECTION("saved non-native maps are refused by menu and controller")
  {
    const auto path = env.dir() / "other.map";
    {
      auto stream = std::ofstream{path, std::ios::binary};
      stream << "{\n\"classname\" \"worldspawn\"\n}\n";
      REQUIRE(stream);
    }
    auto loaded = MapDocument::loadDocument(
      app.environmentConfig(),
      mdl::QuakeGameInfo,
      mdl::MapFormat::Standard,
      vm::bbox3d{8192},
      path,
      app.taskManager(),
      app.glManager().resourceManager());
    REQUIRE(loaded.is_success());
    auto window = MapWindow{app, std::move(loaded) | kdl::value()};
    REQUIRE(window.document().map().persistent());
    auto* action = window.findAction("Menu/Run/Source Tools...");
    REQUIRE(action);
    CHECK_FALSE(action->isEnabled());
    action->trigger();
    window.showSourceToolsDialog();
    QApplication::processEvents();
    CHECK_FALSE(window.findChild<SourceToolsDialog*>());
    CHECK_FALSE(window.findChild<SourceBuild*>());
  }
}

TEST_CASE("Source camera view actual MapWindow moves eye and heading without map edits")
{
  auto env = fs::TestEnvironment{};
  auto settings = NativeGroupSettingsScope{env.dir()};
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  const auto source = std::string{
    "world { id 1 classname worldspawn }\n"
    "cameras { activecamera 0 camera { position \"[8 16 24]\" look \"[32 32 32]\" } }\n"};
  {
    auto stream = std::ofstream{env.dir() / "camera-view.vmf", std::ios::binary};
    stream << source;
    REQUIRE(stream);
  }
  auto loaded = MapDocument::loadDocument(
    app.environmentConfig(),
    mdl::QuakeGameInfo,
    mdl::MapFormat::SourceVMF,
    vm::bbox3d{8192},
    env.dir() / "camera-view.vmf",
    app.taskManager(),
    app.glManager().resourceManager());
  REQUIRE(loaded.is_success());
  auto window = MapWindow{app, std::move(loaded) | kdl::value()};
  auto& map = window.document().map();
  auto* views = window.findChild<SwitchableMapViewContainer*>();
  REQUIRE(views);
  const auto& camera = views->perspectiveCamera();
  const auto oldDirection = camera.direction();
  const auto oldZoom = camera.zoom();
  const auto modifications = map.modificationCount();
  const auto before = map.vmfScene()->serialize(map.worldNode());
  views->moveCameraToPosition(vm::vec3f{8, 16, 24}, false);
  CHECK(camera.position() == vm::vec3f{8, 16, 24});
  CHECK(camera.direction() == oldDirection);
  auto step = 1.0f;
  for (const auto& direction : {-oldDirection, vm::vec3f{0, 0, 1}})
  {
    const auto position = vm::vec3f{32, 64, 96} * step;
    views->moveCameraToPosition(position, false, direction);
    CHECK(camera.position() == position);
    CHECK(vm::length(camera.direction() - direction) < 0.00001f);
    CHECK(std::isfinite(camera.up().x()));
    CHECK(std::isfinite(camera.up().y()));
    CHECK(std::isfinite(camera.up().z()));
    CHECK(std::abs(vm::length(camera.up()) - 1.0f) < 0.00001f);
    CHECK(camera.zoom() == oldZoom);
    step += 1.0f;
  }
  views->moveCameraToPosition(vm::vec3f{512, -512, 256}, true);
  const auto destination = vm::vec3f{128, 64, 32};
  const auto requestedHeading = vm::vec3f{-1, 0, 0};
  views->moveCameraToPosition(destination, true, requestedHeading);
  QTest::qWait(MapViewBase::DefaultCameraAnimationDuration + 80);
  CHECK(vm::length(camera.position() - destination) < 0.0001f);
  CHECK(vm::length(camera.direction() - requestedHeading) < 0.00001f);
  CHECK(camera.zoom() == oldZoom);
  const auto heading = camera.direction();
  views->moveCameraToPosition(vm::vec3f{24, 16, 8}, false);
  CHECK(camera.direction() == heading);
  CHECK(map.modificationCount() == modifications);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == before);
  auto original = std::ifstream{env.dir() / "camera-view.vmf", std::ios::binary};
  CHECK(
    std::string{
      std::istreambuf_iterator<char>{original}, std::istreambuf_iterator<char>{}}
    == source);
}

TEST_CASE("MapWindow cannot close a document during a modal open", "[vmf][loading]")
{
  auto env = fs::TestEnvironment{};
  env.createFile("old.vmf", "world { id 1 classname worldspawn }\n");
  env.createFile("new.map", "{\n\"classname\" \"worldspawn\"\n}\n");
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  const auto& game = mdl::QuakeGameInfo;
  auto loaded = MapDocument::loadDocument(
    app.environmentConfig(),
    game,
    mdl::MapFormat::SourceVMF,
    MapDocument::DefaultWorldBounds,
    env.dir() / "old.vmf",
    app.taskManager(),
    app.glManager().resourceManager());
  REQUIRE(loaded.is_success());
  auto window = MapWindow{app, std::move(loaded) | kdl::value()};
  window.setAttribute(Qt::WA_DeleteOnClose, false);
  const auto* original = &window.document().map();
  auto actor = QObject{};
  auto ran = false;
  auto opening = false;
  auto accepted = true;
  QTimer::singleShot(0, &actor, [&] {
    ran = true;
    opening = app.isOpeningDocument();
    accepted = window.close();
    if (auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget()))
    {
      dialog->reject();
    }
  });
  CHECK_FALSE(app.openDocument(env.dir() / "new.map"));
  CHECK(ran);
  CHECK(opening);
  CHECK_FALSE(accepted);
  CHECK_FALSE(app.isOpeningDocument());
  CHECK(&window.document().map() == original);
  CHECK(window.close()); // Fresh close works after the cancelled open has unwound.
}

TEST_CASE(
  "NativeVisgroup UI inspects members only once its panel is shown", "[vmf][visgroups]")
{
  // The panel starts collapsed. Opening the window must not pay for a full member
  // inspection, which is a large part of window construction on big maps.
  auto env = fs::TestEnvironment{};
  auto settings = NativeGroupSettingsScope{env.dir()};
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  {
    auto stream = std::ofstream{env.dir() / "deferred.vmf", std::ios::binary};
    stream << "visgroups { visgroup { name Loaded visgroupid 7 color \"1 2 3\" } }\n"
              "world { id 1 classname worldspawn }\n"
              "entity { id 2 classname info_target editor { visgroupid 7 } }\n";
    REQUIRE(stream);
  }
  auto loaded = MapDocument::loadDocument(
    app.environmentConfig(),
    mdl::QuakeGameInfo,
    mdl::MapFormat::SourceVMF,
    vm::bbox3d{8192},
    env.dir() / "deferred.vmf",
    app.taskManager(),
    app.glManager().resourceManager());
  REQUIRE(loaded.is_success());
  auto window = MapWindow{app, std::move(loaded) | kdl::value()};
  auto* editor = window.findChild<NativeVisgroupEditor*>();
  REQUIRE(editor);
  auto* tree = editor->findChild<QTreeWidget*>("visgroupTree");
  auto* create = editor->findChild<QPushButton*>("visgroupCreate");
  auto* section = window.findChild<CollapsibleTitledPanel*>("sourceMapVisgroupsSection");
  REQUIRE(tree);
  REQUIRE(create);
  REQUIRE(section);
  CHECK(tree->topLevelItemCount() == 0);
  CHECK_FALSE(create->isEnabled());

  window.findChild<TabBook*>("Inspector_TabBook")->switchToPage(0);
  window.setAttribute(Qt::WA_DontShowOnScreen);
  window.show();
  QApplication::processEvents();
  REQUIRE_FALSE(section->expanded());
  auto* genericLayers = window.findChild<LayerEditor*>();
  REQUIRE(genericLayers);
  CHECK_FALSE(genericLayers->isVisible());
  CHECK(section->isVisible());
  CHECK(tree->topLevelItemCount() == 0);
  CHECK_FALSE(create->isEnabled());

  section->setExpanded(true);
  QApplication::processEvents();
  REQUIRE(editor->isVisible());
  REQUIRE(tree->topLevelItemCount() == 1);
  CHECK(tree->topLevelItem(0)->text(0) == "Loaded");
  REQUIRE(create->isEnabled());
  auto* name = editor->findChild<QLineEdit*>("visgroupNewName");
  REQUIRE(name);
  CHECK(name->visibleRegion().contains(name->rect().center()));
  CHECK(create->visibleRegion().contains(create->rect().center()));
  QTest::keyClicks(name, "Ramps");
  QTest::mouseClick(create, Qt::LeftButton);
  REQUIRE(tree->topLevelItemCount() == 2);
  CHECK(tree->currentItem() == tree->topLevelItem(1));
  CHECK(tree->currentItem()->text(0) == "Ramps");
  CHECK(name->text().isEmpty());
  auto& map = window.document().map();
  CHECK(map.worldNode().customLayers().empty());
  CHECK(mdl::nativeVisgroups(map).records.back().name == "Ramps");
  map.undoCommand();
  CHECK(mdl::nativeVisgroups(map).records.size() == 1);
}

TEST_CASE(
  "NativeVisgroup UI actual MapWindow live inspector and history", "[vmf][visgroups]")
{
  auto env = fs::TestEnvironment{};
  auto settings = NativeGroupSettingsScope{env.dir()};
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  const auto source = std::string{
    "visgroups { visgroup { name Loaded visgroupid 7 color \"1 2 3\" } }\n"
    "world { id 1 classname worldspawn }\n"
    "entity { id 2 classname info_target editor { visgroupid 7 } }\n"};
  {
    auto stream = std::ofstream{env.dir() / "inspector.vmf", std::ios::binary};
    stream << source;
    REQUIRE(stream);
  }
  auto loaded = MapDocument::loadDocument(
    app.environmentConfig(),
    mdl::QuakeGameInfo,
    mdl::MapFormat::SourceVMF,
    vm::bbox3d{8192},
    env.dir() / "inspector.vmf",
    app.taskManager(),
    app.glManager().resourceManager());
  REQUIRE(loaded.is_success());
  auto window = MapWindow{app, std::move(loaded) | kdl::value()};
  auto& map = window.document().map();
  auto* editor = window.findChild<NativeVisgroupEditor*>();
  REQUIRE(editor);
  auto* field = editor->findChild<QLineEdit*>("visgroupName");
  auto* apply = editor->findChild<QPushButton*>("visgroupApply");
  auto* hide = editor->findChild<QPushButton*>("visgroupHide");
  REQUIRE(field);
  REQUIRE(apply);
  REQUIRE(hide);
  auto* inspectorBook = window.findChild<TabBook*>("Inspector_TabBook");
  REQUIRE(inspectorBook);
  inspectorBook->switchToPage(0);
  window.resize(1000, 700);
  CHECK(window.minimumSizeHint().height() <= 700);
  CHECK(window.minimumSizeHint().width() <= 1000);
  auto* inspectorScroll = window.findChild<QScrollArea*>("mapInspectorScroll");
  REQUIRE(inspectorScroll);
  // The optional panel now starts collapsed; exercise its real expanded layout.
  auto* section = window.findChild<CollapsibleTitledPanel*>("sourceMapVisgroupsSection");
  REQUIRE(section);
  CHECK_FALSE(section->expanded());
  section->setExpanded(true);
  for (const auto* name :
       {"sourceMapCamerasSection",
        "sourceMapCordonsSection",
        "sourceMapWorldSection",
        "sourceMapPresetsSection",
        "sourceMapCompatibilitySection"})
  {
    auto* optional = window.findChild<CollapsibleTitledPanel*>(name);
    REQUIRE(optional);
    CHECK_FALSE(optional->expanded());
    optional->expand();
  }
  // Process the real window layout without putting a test window on the desktop.
  window.setAttribute(Qt::WA_DontShowOnScreen);
  window.show();
  QApplication::processEvents();
  CHECK(window.height() <= 700);
  CHECK(window.width() <= 1000);
  REQUIRE(QTest::qWaitFor(
    [&] { return inspectorScroll->verticalScrollBar()->maximum() > 0; }, 1000));
  inspectorScroll->ensureWidgetVisible(editor);
  auto* editorScroll = editor->findChild<QScrollArea*>();
  REQUIRE(editorScroll);
  editorScroll->ensureWidgetVisible(hide);
  inspectorScroll->ensureWidgetVisible(hide, 0, 0);
  const auto inside =
    QRect{hide->mapTo(editorScroll->viewport(), QPoint{}), hide->size()};
  const auto outside =
    QRect{hide->mapTo(inspectorScroll->viewport(), QPoint{}), hide->size()};
  INFO(
    "inner viewport " << editorScroll->viewport()->width() << ","
                      << editorScroll->viewport()->height() << " target " << inside.x()
                      << "," << inside.y() << "," << inside.width() << ","
                      << inside.height());
  INFO(
    "outer viewport " << inspectorScroll->viewport()->width() << ","
                      << inspectorScroll->viewport()->height() << " target "
                      << outside.x() << "," << outside.y() << "," << outside.width()
                      << "," << outside.height());
  auto geometry = QString{};
  for (auto* widget = static_cast<QWidget*>(hide); widget;
       widget = widget->parentWidget())
  {
    geometry += QString{"%1 (%2) actual=%3x%4 min=%5x%6 hint=%7x%8 minHint=%9x%10\n"}
                  .arg(widget->metaObject()->className())
                  .arg(widget->objectName())
                  .arg(widget->width())
                  .arg(widget->height())
                  .arg(widget->minimumWidth())
                  .arg(widget->minimumHeight())
                  .arg(widget->sizeHint().width())
                  .arg(widget->sizeHint().height())
                  .arg(widget->minimumSizeHint().width())
                  .arg(widget->minimumSizeHint().height());
  }
  INFO(geometry.toStdString());
  CHECK(editorScroll->viewport()->rect().contains(inside.center()));
  CHECK(inspectorScroll->viewport()->rect().contains(outside.center()));
  CHECK(inside.top() >= 0);
  CHECK(inside.bottom() < editorScroll->viewport()->height());
  CHECK(outside.top() >= 0);
  CHECK(outside.bottom() < inspectorScroll->viewport()->height());
  auto* parentCombo = editor->findChild<QComboBox*>("visgroupParent");
  REQUIRE(parentCombo);
  CHECK(
    parentCombo->sizeAdjustPolicy() == QComboBox::AdjustToMinimumContentsLengthWithIcon);
  const auto widthBefore = parentCombo->sizeHint().width();
  parentCombo->addItem(QString(1024, 'x'));
  CHECK(parentCombo->sizeHint().width() == widthBefore);
  parentCombo->removeItem(parentCombo->count() - 1);
  field->selectAll();
  QTest::keyClicks(field, "Unsaved inspector");
  apply->click();
  CHECK(mdl::nativeVisgroups(map).records[0].name == "Unsaved inspector");
  CHECK(
    map.vmfScene()->serialize(map.worldNode()).find("Unsaved inspector")
    != std::string::npos);
  auto bytesOnDisk = std::ifstream{env.dir() / "inspector.vmf", std::ios::binary};
  CHECK(std::string{std::istreambuf_iterator<char>{bytesOnDisk}, {}} == source);
  map.undoCommand();
  CHECK_FALSE(apply->isEnabled());
  REQUIRE(QTest::qWaitFor([&] { return apply->isEnabled(); }, 1000));
  CHECK(field->text() == "Loaded");
  map.redoCommand();
  REQUIRE(QTest::qWaitFor([&] { return apply->isEnabled(); }, 1000));
  CHECK(field->text() == "Unsaved inspector");
  auto* point = map.worldNode().defaultLayer()->children().front();
  REQUIRE(point->visible());
  mdl::selectNodes(map, {point});
  hide->click();
  CHECK_FALSE(point->visible());
  CHECK(map.selection().nodes.empty());
  map.undoCommand();
  CHECK(point->visible());
  CHECK(map.selection().nodes == std::vector<mdl::Node*>{point});
  REQUIRE(QTest::qWaitFor([&] { return apply->isEnabled(); }, 1000));
  REQUIRE(map.saveAs(env.dir() / "saved.vmf").is_success());
  field->selectAll();
  QTest::keyClicks(field, "Continued inspector");
  apply->click();
  CHECK(mdl::nativeVisgroups(map).records[0].name == "Continued inspector");
  map.undoCommand();
  REQUIRE(QTest::qWaitFor([&] { return apply->isEnabled(); }, 1000));
  CHECK(field->text() == "Unsaved inspector");
  REQUIRE(window.document()
            .load(
              app.environmentConfig(),
              mdl::QuakeGameInfo,
              mdl::MapFormat::SourceVMF,
              vm::bbox3d{8192},
              env.dir() / "inspector.vmf",
              true)
            .is_success());
  CHECK_FALSE(editor->findChild<QPushButton*>("visgroupCreate")->isEnabled());
  CHECK_FALSE(hide->isEnabled());
}

TEST_CASE(
  "Native CSG ordinary MapWindow actions act and respect preview and modal tools",
  "[vmf][csg]")
{
  const auto preview = GENERATE(false, true);
  const auto operation = GENERATE(
    std::string{"Convex Merge"},
    std::string{"Subtract"},
    std::string{"Intersect"},
    std::string{"Hollow"});
  CAPTURE(preview, operation);
  auto env = fs::TestEnvironment{};
  auto settings = NativeGroupSettingsScope{env.dir()};
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  const auto cube = [](const int x, const int id) {
    const auto p = [x](const int dx, const int y, const int z) {
      return "(" + std::to_string(x + dx) + " " + std::to_string(y) + " "
             + std::to_string(z) + ")";
    };
    const auto planes = std::vector<std::string>{
      p(0, 0, 0) + p(0, 64, 0) + p(0, 0, 64),
      p(64, 0, 0) + p(64, 0, 64) + p(64, 64, 0),
      p(0, 0, 0) + p(0, 0, 64) + p(64, 0, 0),
      p(0, 64, 0) + p(64, 64, 0) + p(0, 64, 64),
      p(0, 0, 0) + p(64, 0, 0) + p(0, 64, 0),
      p(0, 0, 64) + p(0, 64, 64) + p(64, 0, 64)};
    auto result = "solid { id " + std::to_string(id) + "\n";
    for (size_t i = 0; i < planes.size(); ++i)
    {
      result += "side { id " + std::to_string(id + int(i) + 1) + " plane \"" + planes[i]
        + "\" material synthetic/ui_csg uaxis \"[1 0 0 0] 0.25\" vaxis \"[0 -1 0 0] 0.25\" rotation 0 lightmapscale 16 smoothing_groups 0 }\n";
    }
    return result + "}\n";
  };
  const auto source =
    "world { id 1 classname worldspawn\n" + cube(0, 10) + cube(32, 30) + "}\n";
  const auto path = env.dir() / "csg.vmf";
  {
    auto stream = std::ofstream{path, std::ios::binary};
    stream << source;
    REQUIRE(stream);
  }
  auto loaded = MapDocument::loadDocument(
    app.environmentConfig(),
    mdl::QuakeGameInfo,
    mdl::MapFormat::SourceVMF,
    vm::bbox3d{8192},
    path,
    app.taskManager(),
    app.glManager().resourceManager(),
    preview);
  REQUIRE(loaded.is_success());
  auto window = MapWindow{app, std::move(loaded) | kdl::value()};
  auto& map = window.document().map();
  const auto children = map.worldNode().defaultLayer()->children();
  REQUIRE(children.size() == 2);
  window.setGridSize(3);
  mdl::selectNodes(
    map,
    operation == "Hollow" || operation == "Subtract"
      ? std::vector<mdl::Node*>{children.front()}
      : children);
  const auto capable = [&] {
    if (operation == "Convex Merge")
    {
      return window.canDoCsgConvexMerge();
    }
    if (operation == "Subtract")
    {
      return window.canDoCsgSubtract();
    }
    if (operation == "Intersect")
    {
      return window.canDoCsgIntersect();
    }
    return window.canDoCsgHollow();
  };
  auto* action = window.findAction("Menu/Edit/CSG/" + operation);
  REQUIRE(action);
  CHECK(capable() == !preview);
  // QAction presentation is timer-deferred; one processEvents call need not
  // dispatch the queued refresh. Wait for agreement, not a fixed sleep/focus fix.
  REQUIRE(QTest::qWaitFor([&] { return action->isEnabled() == !preview; }, 1000));
  const auto count = map.modificationCount();
  window.toolBox().toggleVertexTool();
  REQUIRE(window.toolBox().vertexToolActive());
  CHECK_FALSE(capable());
  REQUIRE(QTest::qWaitFor([&] { return !action->isEnabled(); }, 1000));
  window.toolBox().deactivateAllTools();
  CHECK(capable() == !preview);
  REQUIRE(QTest::qWaitFor([&] { return action->isEnabled() == !preview; }, 1000));
  action->trigger();
  if (preview)
  {
    CHECK(map.modificationCount() == count);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  }
  else
  {
    CHECK(map.modificationCount() == count + 1);
    const auto saved = map.vmfScene()->serialize(map.worldNode());
    CHECK(saved != source);
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
    map.redoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == saved);
  }
}

TEST_CASE("Source interactive full MapWindow latency opt-in", "[.][source][performance]")
{
  const auto* input = std::getenv("SOURCEBROOM_INTERACTIVE_INPUT");
  REQUIRE(input);
  using Clock = std::chrono::steady_clock;
  const auto elapsed = [](const auto start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
  };
  const auto phase = [](const char* name, const double ms) {
    std::cout << "SOURCE_INTERACTIVE " << name << " " << ms << " ms" << std::endl;
  };
  auto env = fs::TestEnvironment{};
  auto settings = NativeGroupSettingsScope{env.dir()};
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto start = Clock::now();
  auto loaded = MapDocument::loadDocument(
    app.environmentConfig(),
    mdl::QuakeGameInfo,
    mdl::MapFormat::SourceVMF,
    vm::bbox3d{mdl::VmfScene::PreviewWorldExtent},
    std::filesystem::path{input},
    app.taskManager(),
    app.glManager().resourceManager());
  REQUIRE(loaded.is_success());
  phase("native_load_without_game_assets", elapsed(start));
  start = Clock::now();
  auto window = MapWindow{app, std::move(loaded) | kdl::value()};
  QApplication::processEvents();
  phase("window_and_initial_events", elapsed(start));
  auto& map = window.document().map();
  map.setIsCommandCollationEnabled(false);
  const auto original = map.vmfScene()->serialize(map.worldNode());
  auto brushes = std::vector<mdl::BrushNode*>{};
  const auto collect = [&](const auto& self, mdl::Node& node) -> void {
    if (
      auto* brush = dynamic_cast<mdl::BrushNode*>(&node);
      brush && std::ranges::none_of(brush->brush().faces(), [](const auto& f) {
        return bool(f.sourceDisplacement());
      }))
    {
      brushes.push_back(brush);
    }
    for (auto* child : node.children())
    {
      self(self, *child);
    }
  };
  collect(collect, map.worldNode());
  REQUIRE(brushes.size() >= 8);
  for (size_t i = 0; i < 8; ++i)
  {
    mdl::deselectAll(map);
    start = Clock::now();
    mdl::selectNodes(map, {brushes[i]});
    QApplication::processEvents();
    phase("selection_and_events", elapsed(start));
    start = Clock::now();
    REQUIRE(mdl::translateSelection(map, {1, 0, 0}));
    phase("translate_with_synchronous_ui", elapsed(start));
    start = Clock::now();
    QApplication::processEvents();
    phase("post_edit_events", elapsed(start));
  }
  mdl::deselectAll(map);
  mdl::selectNodes(map, {brushes.front()});
  map.startTransaction("Interactive drag benchmark", mdl::TransactionScope::LongRunning);
  auto dragSucceeded = true;
  for (size_t i = 0; i < 16; ++i)
  {
    start = Clock::now();
    dragSucceeded = mdl::translateSelection(map, {1, 0, 0}) && dragSucceeded;
    QApplication::processEvents();
    phase("drag_step_and_events", elapsed(start));
  }
  if (!dragSucceeded)
  {
    map.cancelTransaction();
    FAIL("A native drag step was refused");
  }
  start = Clock::now();
  REQUIRE(map.commitTransaction());
  QApplication::processEvents();
  phase("drag_commit_and_events", elapsed(start));
  for (size_t i = 0; i < 32 && map.undoCommandName(); ++i)
  {
    start = Clock::now();
    map.undoCommand();
    QApplication::processEvents();
    phase("undo_and_events", elapsed(start));
  }
  CHECK(map.modificationCount() == 0);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
}

TEST_CASE("NativeGroup native action flow and capability safety")
{
  const auto preview = GENERATE(false, true);
  const auto unsupported = GENERATE(false, true);
  CAPTURE(preview, unsupported);
  auto env = fs::TestEnvironment{};
  auto settings = NativeGroupSettingsScope{env.dir()};
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  const auto source =
    std::string{
      "world { id 1 classname worldspawn group { id 10 } "
      "group { id 11 editor { groupid 10 } } }\n"
      "entity { id 20 classname info_target editor { groupid 11 } }\n"
      "entity { id 21 classname info_target "}
    + (unsupported ? "editor { groupid 999 }" : "") + " }\n";
  {
    auto stream = std::ofstream{env.dir() / "groups.vmf", std::ios::binary};
    stream << source;
    REQUIRE(stream);
  }
  auto loaded = MapDocument::loadDocument(
    app.environmentConfig(),
    mdl::QuakeGameInfo,
    mdl::MapFormat::SourceVMF,
    vm::bbox3d{8192},
    env.dir() / "groups.vmf",
    app.taskManager(),
    app.glManager().resourceManager(),
    preview);
  REQUIRE(loaded.is_success());
  auto window = MapWindow{app, std::move(loaded) | kdl::value()};
  auto& map = window.document().map();
  REQUIRE(map.isReadOnlyVmfPreview() == preview);
  auto* layer = map.worldNode().defaultLayer();
  REQUIRE(layer->childCount() == 2);
  const auto groupIt = std::ranges::find_if(
    layer->children(), [](auto* node) { return dynamic_cast<mdl::GroupNode*>(node); });
  REQUIRE(groupIt != layer->children().end());
  auto* outer = static_cast<mdl::GroupNode*>(*groupIt);
  auto* inner = dynamic_cast<mdl::GroupNode*>(outer->children()[0]);
  REQUIRE(inner);
  auto* point = *std::ranges::find_if(
    layer->children(), [outer](auto* node) { return node != outer; });
  mdl::selectNodes(map, {outer, point});
  CHECK(window.canGroupSelectedObjects() == (!preview && !unsupported));
  auto* groupAction = window.findAction("Menu/Edit/Group");
  REQUIRE(groupAction);
  REQUIRE(QTest::qWaitFor(
    [&] { return groupAction->isEnabled() == (!preview && !unsupported); }, 1000));
  if (!preview && !unsupported)
  {
    // Exercise both deferred transitions without forcing a focus refresh or
    // invoking MapWindow::updateActionState directly.
    mdl::deselectAll(map);
    CHECK_FALSE(window.canGroupSelectedObjects());
    REQUIRE(QTest::qWaitFor([&] { return !groupAction->isEnabled(); }, 1000));
    mdl::selectNodes(map, {outer, point});
    REQUIRE(window.canGroupSelectedObjects());
    REQUIRE(QTest::qWaitFor([&] { return groupAction->isEnabled(); }, 1000));
  }
  CHECK(!groupAction->shortcut().isEmpty());
  auto modalObserved = false;
  auto watchdog = QTimer{};
  QObject::connect(&watchdog, &QTimer::timeout, [&]() {
    if (auto* dialog = qobject_cast<QInputDialog*>(QApplication::activeModalWidget()))
    {
      modalObserved = true;
      dialog->reject();
    }
  });
  watchdog.start(1);
  const auto count = map.modificationCount();
  groupAction->trigger();
  if (preview || unsupported)
  {
    window.groupSelectedObjects(); // The action entry point also refuses directly.
  }
  CHECK_FALSE(modalObserved);
  if (preview || unsupported)
  {
    CHECK(map.modificationCount() == count);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  }
  else
  {
    REQUIRE(map.selection().hasOnlyGroups());
    REQUIRE(map.selection().groups.size() == 1);
    auto* created = map.selection().groups.front();
    REQUIRE(created != outer);
    CHECK(created->name().starts_with("Group "));
    CHECK(created->children() == std::vector<mdl::Node*>{outer, point});
    CHECK(map.vmfScene()->serialize(map.worldNode()) != source);
    CHECK(map.modificationCount() == count + 1);
    CHECK_FALSE(window.canRenameSelectedGroups());
    window.renameSelectedGroups();
    CHECK_FALSE(modalObserved);
    CHECK_FALSE(mdl::canCreateLinkedDuplicate(map));
    CHECK_FALSE(mdl::canExtractLinkedGroups(map));
    QApplication::processEvents();
    for (const auto* path :
         {"Menu/Edit/Rename Groups",
          "Menu/Edit/Create Linked Duplicate",
          "Menu/Edit/Separate Linked Groups",
          "Menu/Edit/Extract Linked Groups"})
    {
      auto* action = window.findAction(path);
      REQUIRE(action);
      CHECK_FALSE(action->isEnabled());
    }
    auto mergeObserved = false;
    auto mergeObserver = WidgetShowObserver<QMenu>{[&](QMenu& popup) {
      CHECK(popup.isVisible());
      for (auto* action : popup.actions())
      {
        if (action->text().startsWith("Merge Groups"))
        {
          mergeObserved = true;
          CHECK_FALSE(action->isEnabled());
        }
      }
      popup.close();
    }};
    window.currentMapViewBase()->showPopupMenuLater();
    CHECK(mergeObserved);
    mdl::openGroup(map, *created);
    CHECK(map.editorContext().currentGroup() == created);
    mdl::selectNodes(map, {point});
    CHECK(window.canGroupSelectedObjects());
    window.toolBox().toggleRotateTool();
    REQUIRE(window.toolBox().anyModalToolActive());
    CHECK_FALSE(window.canGroupSelectedObjects());
    CHECK_FALSE(window.canUngroupSelectedObjects());
    window.toolBox().deactivateAllTools();
    window.groupSelectedObjects();
    REQUIRE(map.selection().hasOnlyGroups());
    auto* nested = map.selection().groups.front();
    REQUIRE(nested != created);
    CHECK(nested->parent() == created);
    CHECK(nested->children() == std::vector<mdl::Node*>{point});
    window.ungroupSelectedObjects();
    CHECK(point->parent() == created);
    mdl::closeGroup(map);
    mdl::selectNodes(map, {created});
    REQUIRE(window.canUngroupSelectedObjects());
    auto* ungroupAction = window.findAction("Menu/Edit/Ungroup");
    REQUIRE(ungroupAction);
    REQUIRE(QTest::qWaitFor([&] { return ungroupAction->isEnabled(); }, 1000));
    ungroupAction->trigger();
    CHECK(map.selection().nodes == std::vector<mdl::Node*>{outer, point});
    CHECK(inner->parent() == outer);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
    map.undoCommand();
    CHECK(map.selection().groups == std::vector<mdl::GroupNode*>{created});
    map.redoCommand();
    CHECK(map.selection().nodes == std::vector<mdl::Node*>{outer, point});
  }
  mdl::deselectAll(map);
  mdl::selectNodes(map, {outer});
  CHECK_FALSE(window.canRenameSelectedGroups());
  window.renameSelectedGroups();
  CHECK_FALSE(modalObserved);
  CHECK(window.canUngroupSelectedObjects() == !preview);
  if (preview)
  {
    window.ungroupSelectedObjects();
    CHECK(outer->parent() == layer);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  }
  watchdog.stop();
}

TEST_CASE("NativeGroup nonnative name prompt and retained group controls")
{
  auto env = fs::TestEnvironment{};
  auto settings = NativeGroupSettingsScope{env.dir()};
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto document = MapDocument::createDocument(
                    app.environmentConfig(),
                    mdl::QuakeGameInfo,
                    mdl::MapFormat::Valve,
                    vm::bbox3d{8192},
                    app.taskManager(),
                    app.glManager().resourceManager())
                  | kdl::value();
  auto window = MapWindow{app, std::move(document)};
  auto& map = window.document().map();
  auto builder = mdl::BrushBuilder{map.worldNode().mapFormat(), map.worldBounds()};
  auto* brush = new mdl::BrushNode{builder.createCube(64, "test") | kdl::value()};
  mdl::addNodes(map, {{map.worldNode().defaultLayer(), {brush}}});
  const auto nodes = map.worldNode().defaultLayer()->children();
  REQUIRE(!nodes.empty());
  mdl::selectNodes(map, nodes);
  REQUIRE(window.canGroupSelectedObjects());
  auto prompts = 0;
  auto watchdog = QTimer{};
  QObject::connect(&watchdog, &QTimer::timeout, [&]() {
    if (auto* dialog = qobject_cast<QInputDialog*>(QApplication::activeModalWidget()))
    {
      dialog->setTextValue(prompts++ == 0 ? "Control group" : "Renamed control");
      dialog->accept();
    }
  });
  watchdog.start(1);
  window.groupSelectedObjects();
  REQUIRE(prompts == 1);
  REQUIRE(map.selection().hasOnlyGroups());
  CHECK(map.selection().groups.front()->name() == "Control group");
  REQUIRE(window.canRenameSelectedGroups());
  window.renameSelectedGroups();
  CHECK(prompts == 2);
  CHECK(map.selection().groups.front()->name() == "Renamed control");
  window.toolBox().toggleRotateTool();
  REQUIRE(window.toolBox().anyModalToolActive());
  CHECK_FALSE(window.canGroupSelectedObjects());
  CHECK_FALSE(window.canUngroupSelectedObjects());
  window.toolBox().deactivateAllTools();
  REQUIRE(window.canUngroupSelectedObjects());
  window.ungroupSelectedObjects();
  CHECK(map.selection().nodes == nodes);
  watchdog.stop();
}

// Simple resource type for testing resource processing
struct TestResource
{
  void upload(gl::Gl&) const {}
  void drop(gl::Gl&) const {}
};

TEST_CASE("MapWindow")
{
  auto settingsEnvironment = fs::TestEnvironment{};
  auto settings = NativeGroupSettingsScope{settingsEnvironment.dir()};
  auto appControllerFixture = AppControllerFixture{};
  auto& appController = appControllerFixture.appController();

  auto document = MapDocument::createDocument(
                    appController.environmentConfig(),
                    mdl::QuakeGameInfo,
                    mdl::MapFormat::Valve,
                    vm::bbox3d{8192.0},
                    appController.taskManager(),
                    appController.glManager().resourceManager())
                  | kdl::value();

  auto window = MapWindow{appController, std::move(document)};

  SECTION("load resets grid size dropdown")
  {
    auto* gridChoice = window.findChild<QComboBox*>("MapWindow_GridChoice");
    REQUIRE(gridChoice != nullptr);

    const auto changedGridSize = 5;
    const auto changedGridIndex = changedGridSize - mdl::Grid::MinSize;
    const auto path = getFixtureRoot() / "test/ui/MapDocument/emptyValveMap.map";

    window.setGridSize(changedGridSize);
    QApplication::processEvents();

    REQUIRE(window.document().map().grid().size() == changedGridSize);
    REQUIRE(gridChoice->currentIndex() == changedGridIndex);

    REQUIRE(window.document().load(
      appController.environmentConfig(),
      mdl::QuakeGameInfo,
      mdl::MapFormat::Unknown,
      vm::bbox3d{8192.0},
      path));

    QApplication::processEvents();

    const auto loadedGridSize = window.document().map().grid().size();
    const auto loadedGridIndex = loadedGridSize - mdl::Grid::MinSize;

    CHECK(loadedGridSize != changedGridSize);
    CHECK(gridChoice->currentIndex() == loadedGridIndex);
    CHECK(gridChoice->currentData().toInt() == loadedGridSize);
  }

  SECTION("native preview rejects creation gestures without stranding selection history")
  {
    const auto preview = GENERATE(false, true);
    INFO("read-only preview: " << preview);
    auto env = fs::TestEnvironment{};
    auto source = std::string{
      "versioninfo { \"formatversion\" \"100\" }\n"
      "world { \"id\" \"1\" \"classname\" \"worldspawn\" solid { \"id\" \"2\"\n"};
    const auto planes = {
      "(0 0 0) (0 64 0) (0 0 64)",
      "(64 0 0) (64 0 64) (64 64 0)",
      "(0 0 0) (0 0 64) (64 0 0)",
      "(0 64 0) (64 64 0) (0 64 64)",
      "(0 0 0) (64 0 0) (0 64 0)",
      "(0 0 64) (0 64 64) (64 0 64)"};
    auto id = 3;
    for (const auto* plane : planes)
    {
      source += "side { \"id\" \"" + std::to_string(id++) + "\" \"plane\" \"" + plane
                + "\" \"material\" \"test/preview\" \"uaxis\" \"[1 0 0 0] 1\" "
                  "\"vaxis\" \"[0 -1 0 0] 1\" \"rotation\" \"0\" \"lightmapscale\" \"16\" }\n";
    }
    source += "} }\n";
    {
      auto stream = std::ofstream{env.dir() / "preview.vmf", std::ios::binary};
      REQUIRE(stream);
      stream.write(source.data(), std::streamsize(source.size()));
      REQUIRE(stream);
    }
    static const auto DefinitionFreeGame = []() {
      auto game = mdl::QuakeGameInfo;
      game.gameConfig.entityConfig.defFilePaths.clear();
      return game;
    }();
    const auto loaded = window.document().load(
      appController.environmentConfig(),
      DefinitionFreeGame,
      mdl::MapFormat::SourceVMF,
      vm::bbox3d{8192.0},
      env.dir() / "preview.vmf",
      preview);
    if (loaded.is_error())
    {
      INFO(std::get<Error>(loaded.error()).msg);
      REQUIRE(loaded.is_success());
    }
    auto& map = window.document().map();
    REQUIRE(map.entityDefinitionManager().definitions().empty());
    map.entityDefinitionManager().setDefinitions({
      mdl::EntityDefinition{
        .name = "test_point",
        .pointEntityDefinition = mdl::PointEntityDefinition{.bounds = vm::bbox3d{8.0}}},
      mdl::EntityDefinition{.name = "test_brush"},
    });
    REQUIRE(map.entityDefinitionManager().definition("test_point"));
    REQUIRE(map.entityDefinitionManager().definition("test_brush"));
    auto* brush =
      dynamic_cast<mdl::BrushNode*>(map.worldNode().defaultLayer()->children().front());
    REQUIRE(brush);
    mdl::selectNodes(map, {brush});
    REQUIRE(map.canUndoCommand());
    auto* view = window.currentMapViewBase();
    REQUIRE(view);
    const auto originalCount = map.worldNode().defaultLayer()->childCount();
    auto mime = QMimeData{};
    mime.setText("entity:test_point");
    auto enter = QDragEnterEvent{
      QPoint{16, 16}, Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier};
    QApplication::sendEvent(view, &enter);
    if (preview)
    {
      CHECK_FALSE(enter.isAccepted());
      CHECK(map.canUndoCommand());
      CHECK(map.worldNode().defaultLayer()->childCount() == originalCount);
    }
    else
    {
      REQUIRE(enter.isAccepted());
      CHECK_FALSE(map.canUndoCommand());
      CHECK(map.worldNode().defaultLayer()->childCount() == originalCount + 1);
    }
    auto leave = QDragLeaveEvent{};
    QApplication::sendEvent(view, &leave);
    const auto historyRecovered = map.canUndoCommand();
    CHECK(historyRecovered);
    if (!historyRecovered)
    {
      // Clean up the broken control's stranded transaction after recording red.
      map.cancelTransaction();
    }
    REQUIRE(map.canUndoCommand());
    CHECK(map.worldNode().defaultLayer()->childCount() == originalCount);
    map.undoCommand();
    CHECK_FALSE(brush->selected());
    map.redoCommand();
    REQUIRE(brush->selected());
    CHECK(map.vmfScene()->serialize(map.worldNode()) == source);

    // Inspect the actual raw context menus, not the main Action allowlist.
    auto creationMenus = 0;
    auto creationActions = 0;
    // Inspect only after Show, not an early timer that can strand QMenu::exec().
    auto observer = WidgetShowObserver<QMenu>{[&](QMenu& popup) {
      CHECK(popup.isVisible());
      for (auto* action : popup.actions())
      {
        auto* menu = action->menu();
        if (
          menu
          && (menu->title() == "Create Point Entity" || menu->title() == "Create Brush Entity"))
        {
          ++creationMenus;
          CHECK(menu->menuAction()->isEnabled() == !preview);
          for (auto* group : menu->actions())
          {
            auto* groupMenu = group->menu();
            CHECK(groupMenu != nullptr);
            if (groupMenu)
            {
              for (auto* creation : groupMenu->actions())
              {
                ++creationActions;
                CHECK(creation->isEnabled() == !preview);
              }
            }
          }
        }
      }
      popup.close();
    }};
    view->showPopupMenuLater();
    CHECK(creationMenus == 2);
    CHECK(creationActions == 2);
    CHECK(map.canUndoCommand());
    CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  }

  SECTION("canReloadMaterialCollections returns false when resources need processing")
  {
    using TestResourceT = gl::Resource<TestResource>;

    // Verify initial state: no resources pending processing
    REQUIRE(!appController.glManager().resourceManager().needsProcessing());
    CHECK(window.canReloadMaterialCollections());

    // Add a resource that needs processing
    auto testResource = std::make_shared<TestResourceT>(
      []() { return Result<TestResource>{TestResource{}}; });
    appController.glManager().resourceManager().addResource(testResource);

    REQUIRE(appController.glManager().resourceManager().needsProcessing());
    CHECK(!window.canReloadMaterialCollections());

    // Process all resources synchronously
    auto testGl = gl::TestGl{};
    const auto processContext = gl::ProcessContext{testGl, [](auto, auto) {}};
    gl::processResourcesSync(appController.glManager().resourceManager(), processContext);

    REQUIRE(!appController.glManager().resourceManager().needsProcessing());
    CHECK(window.canReloadMaterialCollections());
  }

  SECTION("canReloadEntityDefinitions returns false when resources need processing")
  {
    using TestResourceT = gl::Resource<TestResource>;

    // Verify initial state: no resources pending processing
    REQUIRE(!appController.glManager().resourceManager().needsProcessing());
    CHECK(window.canReloadEntityDefinitions());

    // Add a resource that needs processing
    auto testResource = std::make_shared<TestResourceT>(
      []() { return Result<TestResource>{TestResource{}}; });
    appController.glManager().resourceManager().addResource(testResource);

    REQUIRE(appController.glManager().resourceManager().needsProcessing());
    CHECK(!window.canReloadEntityDefinitions());

    // Process all resources synchronously
    auto testGl = gl::TestGl{};
    const auto processContext = gl::ProcessContext{testGl, [](auto, auto) {}};
    gl::processResourcesSync(appController.glManager().resourceManager(), processContext);

    REQUIRE(!appController.glManager().resourceManager().needsProcessing());
    CHECK(window.canReloadEntityDefinitions());
  }

  SECTION("canRevealMaterial")
  {
    auto& map = window.document().map();

    auto materials = std::vector<gl::Material>{};
    materials.emplace_back(
      "material_1", gl::createTextureResource(gl::Texture{16, 16}));
    materials.emplace_back(
      "material_2", gl::createTextureResource(gl::Texture{16, 16}));
    auto collections = std::vector<gl::MaterialCollection>{};
    collections.emplace_back(std::move(materials));
    map.materialManager().setMaterialCollections(std::move(collections));

    auto* brushNode1 = mdl::createBrushNode(map, "material_1");
    auto* brushNode2 = mdl::createBrushNode(map, "material_2");
    auto* entityNode = new mdl::EntityNode{mdl::Entity{}};
    mdl::addNodes(
      map, {{&mdl::parentForNodes(map), {brushNode1, brushNode2, entityNode}}});

    SECTION("nothing is selected")
    {
      CHECK(!window.canRevealMaterial());
    }

    SECTION("a point entity is selected")
    {
      mdl::selectNodes(map, {entityNode});
      CHECK(!window.canRevealMaterial());
    }

    SECTION("a brush is selected")
    {
      mdl::selectNodes(map, {brushNode1});
      CHECK(window.canRevealMaterial());
    }

    SECTION("brushes with different materials are selected")
    {
      mdl::selectNodes(map, {brushNode1, brushNode2});
      CHECK(!window.canRevealMaterial());
    }
  }
}

TEST_CASE("Source displacement inspector sews seams of moved displacements", "[source]")
{
  auto env = fs::TestEnvironment{};
  auto settings = NativeGroupSettingsScope{env.dir()};
  auto fixture = AppControllerFixture{};
  auto& appController = fixture.appController();
  const auto solid = [](
                       const size_t id,
                       const size_t power,
                       const bool withAlphas,
                       const bool partial = false,
                       const size_t offsetRows = 0) {
    const auto planes = std::array<std::string, 6>{
      "(0 0 0) (0 64 0) (0 0 64)",
      "(64 0 0) (64 0 64) (64 64 0)",
      "(0 0 0) (0 0 64) (64 0 0)",
      "(0 64 0) (64 64 0) (0 64 64)",
      "(0 0 0) (64 0 0) (0 64 0)",
      "(0 0 64) (0 64 64) (64 0 64)"};
    auto text = "solid { id " + std::to_string(id) + "\n";
    for (size_t face = 0; face < planes.size(); ++face)
    {
      text += "side { id " + std::to_string(id + face + 1) + " plane \"" + planes[face]
        + "\" material \"synthetic/missing\" uaxis \"[1 0 0 0] 1\" vaxis \"[0 -1 0 0] 1\" rotation 0\n";
      if (face == 5)
      {
        const auto size = (size_t{1} << power) + 1;
        text += "dispinfo { power " + std::to_string(power)
                + " startposition \"[0 0 64]\" normals {\n";
        for (size_t row = 0; row < size; ++row)
        {
          text += "row" + std::to_string(row) + " \"";
          for (size_t column = 0; column < size; ++column)
          {
            text += "0 0 1 ";
          }
          text += "\"\n";
        }
        text += "} distances {\n";
        for (size_t row = 0; row < size; ++row)
        {
          text += "row" + std::to_string(row) + " \"";
          for (size_t column = 0; column < size; ++column)
          {
            text += (row == size / 2 && column == size / 2) ? "16 " : "0 ";
          }
          text += "\"\n";
        }
        text += "}\n";
        if (withAlphas)
        {
          text += "alphas {\n";
          for (size_t row = 0; row < (partial ? size_t{1} : size); ++row)
          {
            text += "row" + std::to_string(row) + " \"";
            for (size_t column = 0; column < size; ++column)
            {
              text += "128.00 ";
            }
            text += "\"\n";
          }
          text += "}\n";
        }
        if (offsetRows != 0)
        {
          text += "offsets {\n";
          for (size_t row = 0; row < offsetRows; ++row)
          {
            text += "row" + std::to_string(row) + " \"";
            for (size_t column = 0; column < size; ++column)
            {
              text += "0.00 +0 -0 ";
            }
            text += "\"\n";
          }
          text += "}\n";
        }
        text += "}\n";
      }
      text += "}\n";
    }
    return text + "}\n";
  };
  env.createFile(
    "displacement.vmf",
    "world { id 1 classname worldspawn\n" + solid(2, 6, true)
      + solid(20, 2, true, false, 5) + solid(40, 2, false) + solid(60, 2, true, true, 1)
      + "}\n");
  auto loaded = MapDocument::loadDocument(
    appController.environmentConfig(),
    mdl::QuakeGameInfo,
    mdl::MapFormat::SourceVMF,
    vm::bbox3d{8192.0},
    env.dir() / "displacement.vmf",
    appController.taskManager(),
    appController.glManager().resourceManager());
  REQUIRE(loaded.is_success());
  auto document = std::move(loaded) | kdl::value();
  auto editor = SourceDisplacementPaintBar{*document};
  auto& map = document->map();
  const auto nodes = map.worldNode().defaultLayer()->children();
  REQUIRE(nodes.size() == 4);
  auto* large = dynamic_cast<mdl::BrushNode*>(nodes[0]);
  auto* small = dynamic_cast<mdl::BrushNode*>(nodes[1]);
  auto* sparse = dynamic_cast<mdl::BrushNode*>(nodes[2]);
  auto* partial = dynamic_cast<mdl::BrushNode*>(nodes[3]);
  REQUIRE(partial);
  REQUIRE(large);
  REQUIRE(small);
  REQUIRE(sparse);
  const auto largeFace = large->brush().findFace(vm::vec3d{0, 0, 1});
  const auto smallFace = small->brush().findFace(vm::vec3d{0, 0, 1});
  const auto sparseFace = sparse->brush().findFace(vm::vec3d{0, 0, 1});
  const auto partialFace = partial->brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(partialFace);
  REQUIRE(largeFace);
  REQUIRE(smallFace);
  REQUIRE(sparseFace);
  // Single vertices are no longer edited in the inspector; the model calls below set
  // up the sparse mesh with an offset table, as Hammer writes it, for the seam test.
  mdl::selectBrushFaces(map, {mdl::BrushFaceHandle{*sparse, *sparseFace}});
  REQUIRE(sparse->brush().face(*sparseFace).sourceDisplacement()->canInitializeOffsets());
  REQUIRE(mdl::initializeSourceDisplacementOffsets(map));
  REQUIRE(mdl::setSourceDisplacementOffset(map, 2, 2, vm::vec3d{0, 0, 2}));
  CHECK(
    sparse->brush().face(*sparseFace).sourceDisplacement()->offset(2, 2)
    == vm::vec3d{0, 0, 2});
  mdl::deselectAll(map);
  mdl::selectNodes(map, {sparse});
  REQUIRE(
    mdl::transformSelection(
      map,
      "Move adjacent displacement control",
      vm::translation_matrix(vm::vec3d{64, 0, 0})));
  mdl::deselectAll(map);
  mdl::selectBrushFaces(map, {mdl::BrushFaceHandle{*small, *smallFace}});
  const auto& smallMesh = *small->brush().face(*smallFace).sourceDisplacement();
  const auto edge = std::find(
    smallMesh.basePositions().begin(),
    smallMesh.basePositions().end(),
    vm::vec3d{64, 32, 64});
  REQUIRE(edge != smallMesh.basePositions().end());
  const auto edgeIndex = size_t(edge - smallMesh.basePositions().begin());
  REQUIRE(
    mdl::setSourceDisplacementDistance(
      map, edgeIndex / smallMesh.size(), edgeIndex % smallMesh.size(), 16));
  CHECK(
    small->brush().face(*smallFace).sourceDisplacement()->positions()[edgeIndex].z()
    == 80);
  mdl::deselectAll(map);
  mdl::selectBrushFaces(
    map,
    {mdl::BrushFaceHandle{*small, *smallFace},
     mdl::BrushFaceHandle{*sparse, *sparseFace}});
  QApplication::processEvents();
  auto* sew = editor.findChild<QToolButton*>("sourceDisplacementSew");
  REQUIRE(sew); // Actual native base/height controls act before missing seam workflow.
  REQUIRE(mdl::canSewSourceDisplacements(map));
  // The inspector refreshes on a zero timer; one processEvents() need not reach it.
  REQUIRE(QTest::qWaitFor([&] { return sew->isEnabled(); }, 1000));
  const auto smallBeforeSew = *small->brush().face(*smallFace).sourceDisplacement();
  const auto sparseBeforeSew = *sparse->brush().face(*sparseFace).sourceDisplacement();
  const auto otherEdge = std::find(
    sparseBeforeSew.basePositions().begin(),
    sparseBeforeSew.basePositions().end(),
    vm::vec3d{64, 32, 64});
  REQUIRE(otherEdge != sparseBeforeSew.basePositions().end());
  const auto otherIndex = size_t(otherEdge - sparseBeforeSew.basePositions().begin());
  const auto beforeSew = map.vmfScene()->serialize(map.worldNode());
  const auto sewCount = map.modificationCount();
  sew->click();
  CHECK(map.modificationCount() == sewCount + 1);
  CHECK(
    small->brush().face(*smallFace).sourceDisplacement()->positions()[edgeIndex].z()
    == 72);
  CHECK(
    sparse->brush().face(*sparseFace).sourceDisplacement()->positions()[otherIndex].z()
    == 72);
  CHECK(
    small->brush().face(*smallFace).sourceDisplacement()->basePositions()
    == smallBeforeSew.basePositions());
  CHECK(
    small->brush().face(*smallFace).sourceDisplacement()->alphas()
    == smallBeforeSew.alphas());
  CHECK(
    sparse->brush().face(*sparseFace).sourceDisplacement()->positions()[12]
    == sparseBeforeSew.positions()[12]);
  const auto sewn = map.vmfScene()->serialize(map.worldNode());
  REQUIRE(sewn != beforeSew);
  sew->click();
  CHECK(map.modificationCount() == sewCount + 1); // Idempotent; no extra table/history.
  map.undoCommand();
  QApplication::processEvents();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == beforeSew);
  CHECK(*small->brush().face(*smallFace).sourceDisplacement() == smallBeforeSew);
  CHECK(*sparse->brush().face(*sparseFace).sourceDisplacement() == sparseBeforeSew);
  map.redoCommand();
  QApplication::processEvents();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == sewn);
  REQUIRE(QMetaObject::invokeMethod(sew, "pressed"));
  mdl::deselectAll(map);
  mdl::selectBrushFaces(map, {mdl::BrushFaceHandle{*small, *smallFace}});
  CHECK_FALSE(sew->isEnabled()); // Before queued refresh, never retarget a pending sew.
  REQUIRE(QMetaObject::invokeMethod(sew, "clicked"));
  CHECK(map.modificationCount() == sewCount + 1);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == sewn);
  const auto savePath = env.dir() / "sewn-copy.vmf";
  REQUIRE(map.saveAs(savePath).is_success());
  for (const auto preview : {false, true})
  {
    auto reopenedResult = MapDocument::loadDocument(
      appController.environmentConfig(),
      mdl::QuakeGameInfo,
      mdl::MapFormat::SourceVMF,
      vm::bbox3d{8192.0},
      savePath,
      appController.taskManager(),
      appController.glManager().resourceManager(),
      preview);
    REQUIRE(reopenedResult.is_success());
    auto reopened = std::move(reopenedResult) | kdl::value();
    auto& reopenedMap = reopened->map();
    const auto reopenedNodes = reopenedMap.worldNode().defaultLayer()->children();
    auto* reopenedSmall = dynamic_cast<mdl::BrushNode*>(reopenedNodes[1]);
    auto* reopenedSparse = dynamic_cast<mdl::BrushNode*>(reopenedNodes[2]);
    REQUIRE(reopenedSmall);
    REQUIRE(reopenedSparse);
    const auto f = reopenedSmall->brush().findFace(vm::vec3d{0, 0, 1});
    const auto g = reopenedSparse->brush().findFace(vm::vec3d{0, 0, 1});
    REQUIRE(f);
    REQUIRE(g);
    CHECK(
      reopenedSmall->brush().face(*f).sourceDisplacement()->positions()[edgeIndex].z()
      == 72);
    CHECK(
      reopenedSparse->brush().face(*g).sourceDisplacement()->positions()[otherIndex].z()
      == 72);
    auto reopenedEditor = SourceDisplacementPaintBar{*reopened};
    mdl::selectBrushFaces(
      reopenedMap,
      {mdl::BrushFaceHandle{*reopenedSmall, *f},
       mdl::BrushFaceHandle{*reopenedSparse, *g}});
    auto* reopenedSew = reopenedEditor.findChild<QToolButton*>("sourceDisplacementSew");
    REQUIRE(reopenedSew);
    CHECK_FALSE(reopenedSew->isEnabled());
    QApplication::processEvents();
    CHECK(reopenedSew->isEnabled() == !preview);
    CHECK(mdl::canSewSourceDisplacements(reopenedMap) == !preview);
    const auto reopenedCount = reopenedMap.modificationCount();
    CHECK(mdl::sewSourceDisplacements(reopenedMap) == !preview);
    CHECK(reopenedMap.modificationCount() == reopenedCount);
    CHECK(reopenedMap.vmfScene()->serialize(reopenedMap.worldNode()) == sewn);
    if (!preview)
    {
      REQUIRE(reopenedMap.saveAs(savePath).is_success());
    }
  }
  env.createFile(
    "batch-displacement.vmf",
    "world { id 1 classname worldspawn\n" + solid(2, 2, false) + solid(20, 2, false)
      + solid(40, 2, false) + solid(60, 2, false) + "}\n");
  auto batchResult = MapDocument::loadDocument(
    appController.environmentConfig(),
    mdl::QuakeGameInfo,
    mdl::MapFormat::SourceVMF,
    vm::bbox3d{8192.0},
    env.dir() / "batch-displacement.vmf",
    appController.taskManager(),
    appController.glManager().resourceManager());
  REQUIRE(batchResult.is_success());
  auto batchDocument = std::move(batchResult) | kdl::value();
  auto& batchMap = batchDocument->map();
  batchMap.setIsCommandCollationEnabled(false);
  auto batchEditor = SourceDisplacementPaintBar{*batchDocument};
  const auto batchNodes = batchMap.worldNode().defaultLayer()->children();
  REQUIRE(batchNodes.size() == 4);
  const auto shifts =
    std::array<vm::vec3d, 4>{vm::vec3d{0, 0, 0}, {64, 0, 0}, {0, 64, 0}, {64, 64, 0}};
  auto batchFaces = std::vector<mdl::BrushFaceHandle>{};
  auto cornerIndices = std::vector<size_t>{};
  auto beforeMeshes = std::vector<mdl::SourceDisplacement>{};
  for (size_t i = 0; i < batchNodes.size(); ++i)
  {
    auto* brush = dynamic_cast<mdl::BrushNode*>(batchNodes[i]);
    REQUIRE(brush);
    if (i != 0)
    {
      mdl::deselectAll(batchMap);
      mdl::selectNodes(batchMap, {brush});
      REQUIRE(
        mdl::transformSelection(
          batchMap, "Place authored batch tile", vm::translation_matrix(shifts[i])));
    }
    const auto face = brush->brush().findFace(vm::vec3d{0, 0, 1});
    REQUIRE(face);
    batchFaces.emplace_back(*brush, *face);
    mdl::deselectAll(batchMap);
    mdl::selectBrushFaces(batchMap, {batchFaces.back()});
    const auto& mesh = *batchFaces.back().face().sourceDisplacement();
    const auto corner = std::find(
      mesh.basePositions().begin(), mesh.basePositions().end(), vm::vec3d{64, 64, 64});
    REQUIRE(corner != mesh.basePositions().end());
    const auto index = size_t(corner - mesh.basePositions().begin());
    cornerIndices.push_back(index);
    REQUIRE(
      mdl::setSourceDisplacementDistance(
        batchMap, index / mesh.size(), index % mesh.size(), 4.0 * double(i + 1)));
    beforeMeshes.push_back(*batchFaces.back().face().sourceDisplacement());
  }
  const auto height = [&](const size_t i) {
    return batchFaces[i].face().sourceDisplacement()->positions()[cornerIndices[i]].z();
  };
  auto* batchSew = batchEditor.findChild<QToolButton*>("sourceDisplacementSew");
  REQUIRE(batchSew);
  const auto beforeBatch = batchMap.vmfScene()->serialize(batchMap.worldNode());
  mdl::deselectAll(batchMap);
  mdl::selectBrushFaces(batchMap, {batchFaces[0], batchFaces[1]});
  QApplication::processEvents();
  REQUIRE(batchSew->isEnabled());
  batchSew->click();
  REQUIRE(height(0) == 70); // Legacy pair ACTS: base64 + mean(4,8).
  REQUIRE(height(1) == 70);
  CHECK(height(2) == 76);
  CHECK(height(3) == 80);
  batchMap.undoCommand();
  QApplication::processEvents();
  REQUIRE(batchMap.vmfScene()->serialize(batchMap.worldNode()) == beforeBatch);
  mdl::deselectAll(batchMap);
  mdl::selectBrushFaces(batchMap, {batchFaces[0], batchFaces[1], batchFaces[2]});
  QApplication::processEvents();
  REQUIRE(mdl::canSewSourceDisplacements(batchMap)); // Old exactly-two guard is RED.
  REQUIRE(batchSew->isEnabled());
  const auto threeCount = batchMap.modificationCount();
  batchSew->click();
  CHECK(batchMap.modificationCount() == threeCount + 1);
  CHECK(height(0) == 72); // One common mean(4,8,12), not sequential pair bias.
  CHECK(height(1) == 72);
  CHECK(height(2) == 72);
  CHECK(height(3) == 80);
  batchMap.undoCommand();
  QApplication::processEvents();
  CHECK(batchMap.vmfScene()->serialize(batchMap.worldNode()) == beforeBatch);
  batchMap.redoCommand();
  CHECK(height(2) == 72);
  batchMap.undoCommand();
  mdl::deselectAll(batchMap);
  mdl::selectBrushFaces(
    batchMap, {batchFaces[2], batchFaces[0], batchFaces[3], batchFaces[1]});
  QApplication::processEvents();
  REQUIRE(batchSew->isEnabled());
  const auto fourCount = batchMap.modificationCount();
  batchSew->click();
  CHECK(batchMap.modificationCount() == fourCount + 1);
  for (size_t i = 0; i < 4; ++i)
  {
    const auto& mesh = *batchFaces[i].face().sourceDisplacement();
    CHECK(height(i) == 74); // Simultaneous mean(4,8,12,16), independent of order.
    CHECK(mesh.basePositions() == beforeMeshes[i].basePositions());
    CHECK(mesh.indices() == beforeMeshes[i].indices());
    CHECK(mesh.alphas() == beforeMeshes[i].alphas());
    CHECK(mesh.positions()[12] == beforeMeshes[i].positions()[12]);
    CHECK(
      mesh.distance(cornerIndices[i] / mesh.size(), cornerIndices[i] % mesh.size())
      == 4.0 * double(i + 1));
  }
  const auto batchSaved = batchMap.vmfScene()->serialize(batchMap.worldNode());
  REQUIRE(batchSaved != beforeBatch);
  batchSew->click();
  CHECK(batchMap.modificationCount() == fourCount + 1);
  CHECK(batchMap.vmfScene()->serialize(batchMap.worldNode()) == batchSaved);
  batchMap.undoCommand();
  QApplication::processEvents();
  CHECK(batchMap.vmfScene()->serialize(batchMap.worldNode()) == beforeBatch);
  batchMap.redoCommand();
  QApplication::processEvents();
  CHECK(batchMap.vmfScene()->serialize(batchMap.worldNode()) == batchSaved);
  REQUIRE(QMetaObject::invokeMethod(batchSew, "pressed"));
  mdl::deselectAll(batchMap);
  mdl::selectBrushFaces(batchMap, {batchFaces[0], batchFaces[1], batchFaces[2]});
  CHECK_FALSE(batchSew->isEnabled()); // Even another eligible set cancels stale intent.
  REQUIRE(QMetaObject::invokeMethod(batchSew, "clicked"));
  CHECK(batchMap.modificationCount() == fourCount + 1);
  CHECK(batchMap.vmfScene()->serialize(batchMap.worldNode()) == batchSaved);
  QApplication::processEvents();
  REQUIRE(batchSew->isEnabled());
  const auto batchPath = env.dir() / "batch-sewn-copy.vmf";
  REQUIRE(batchMap.saveAs(batchPath).is_success());
  for (const auto preview : {false, true})
  {
    auto result = MapDocument::loadDocument(
      appController.environmentConfig(),
      mdl::QuakeGameInfo,
      mdl::MapFormat::SourceVMF,
      vm::bbox3d{8192.0},
      batchPath,
      appController.taskManager(),
      appController.glManager().resourceManager(),
      preview);
    REQUIRE(result.is_success());
    auto reopened = std::move(result) | kdl::value();
    auto& reopenedMap = reopened->map();
    const auto children = reopenedMap.worldNode().defaultLayer()->children();
    REQUIRE(children.size() == 4);
    auto handles = std::vector<mdl::BrushFaceHandle>{};
    for (size_t i = 0; i < children.size(); ++i)
    {
      auto* brush = dynamic_cast<mdl::BrushNode*>(children[i]);
      REQUIRE(brush);
      const auto face = brush->brush().findFace(vm::vec3d{0, 0, 1});
      REQUIRE(face);
      handles.emplace_back(*brush, *face);
      CHECK(
        handles.back().face().sourceDisplacement()->positions()[cornerIndices[i]].z()
        == 74);
    }
    mdl::selectBrushFaces(reopenedMap, handles);
    CHECK(mdl::canSewSourceDisplacements(reopenedMap) == !preview);
    const auto batchReopenCount = reopenedMap.modificationCount();
    CHECK(mdl::sewSourceDisplacements(reopenedMap) == !preview);
    CHECK(reopenedMap.modificationCount() == batchReopenCount);
    CHECK(reopenedMap.vmfScene()->serialize(reopenedMap.worldNode()) == batchSaved);
  }
  env.createFile(
    "mixed-displacement.vmf",
    "world { id 1 classname worldspawn\n" + solid(2, 2, false) + solid(20, 3, false)
      + solid(40, 4, false) + solid(60, 6, false) + "}\n");
  auto mixedResult = MapDocument::loadDocument(
    appController.environmentConfig(),
    mdl::QuakeGameInfo,
    mdl::MapFormat::SourceVMF,
    vm::bbox3d{8192.0},
    env.dir() / "mixed-displacement.vmf",
    appController.taskManager(),
    appController.glManager().resourceManager());
  REQUIRE(mixedResult.is_success());
  auto mixedDocument = std::move(mixedResult) | kdl::value();
  auto& mixedMap = mixedDocument->map();
  mixedMap.setIsCommandCollationEnabled(false);
  auto mixedEditor = SourceDisplacementPaintBar{*mixedDocument};
  const auto mixedNodes = mixedMap.worldNode().defaultLayer()->children();
  REQUIRE(mixedNodes.size() == 4);
  const auto mixedPowers = std::array<size_t, 4>{2, 3, 4, 6};
  auto mixedFaces = std::vector<mdl::BrushFaceHandle>{};
  for (size_t i = 0; i < mixedNodes.size(); ++i)
  {
    auto* brush = dynamic_cast<mdl::BrushNode*>(mixedNodes[i]);
    REQUIRE(brush);
    if (i != 0)
    {
      mdl::deselectAll(mixedMap);
      mdl::selectNodes(mixedMap, {brush});
      REQUIRE(
        mdl::transformSelection(
          mixedMap, "Place mixed-power tile", vm::translation_matrix(shifts[i])));
    }
    const auto face = brush->brush().findFace(vm::vec3d{0, 0, 1});
    REQUIRE(face);
    mixedFaces.emplace_back(*brush, *face);
    mdl::deselectAll(mixedMap);
    mdl::selectBrushFaces(mixedMap, {mixedFaces.back()});
    const auto& mesh = *mixedFaces.back().face().sourceDisplacement();
    REQUIRE(mesh.power() == mixedPowers[i]);
    const auto corner = std::find(
      mesh.basePositions().begin(), mesh.basePositions().end(), vm::vec3d{64, 64, 64});
    REQUIRE(corner != mesh.basePositions().end());
    const auto index = size_t(corner - mesh.basePositions().begin());
    REQUIRE(
      mdl::setSourceDisplacementDistance(
        mixedMap, index / mesh.size(), index % mesh.size(), 4.0 * double(i + 1)));
  }
  const auto mixedHeight = [&](const size_t i, const vm::vec3d& base) {
    const auto& mesh = *mixedFaces[i].face().sourceDisplacement();
    const auto it =
      std::find(mesh.basePositions().begin(), mesh.basePositions().end(), base);
    REQUIRE(it != mesh.basePositions().end());
    return mesh.positions()[size_t(it - mesh.basePositions().begin())].z();
  };
  const auto mixedBefore = mixedMap.vmfScene()->serialize(mixedMap.worldNode());
  auto* mixedSew = mixedEditor.findChild<QToolButton*>("sourceDisplacementSew");
  REQUIRE(mixedSew);
  mdl::deselectAll(mixedMap);
  mdl::selectBrushFaces(mixedMap, {mixedFaces[0], mixedFaces[1]});
  QApplication::processEvents();
  REQUIRE(mixedSew->isEnabled()); // Power 2 beside power 3 was refused before A5.37.
  mixedSew->click();
  CHECK(mixedHeight(0, {64, 64, 64}) == 70);
  CHECK(mixedHeight(1, {64, 64, 64}) == 70);
  CHECK(mixedHeight(1, {64, 56, 64}) == 67); // Fine-only sample on the coarse edge.
  mixedMap.undoCommand();
  QApplication::processEvents();
  REQUIRE(mixedMap.vmfScene()->serialize(mixedMap.worldNode()) == mixedBefore);
  mdl::deselectAll(mixedMap);
  mdl::selectBrushFaces(
    mixedMap, {mixedFaces[2], mixedFaces[0], mixedFaces[3], mixedFaces[1]});
  QApplication::processEvents();
  REQUIRE(mixedSew->isEnabled());
  const auto mixedCount = mixedMap.modificationCount();
  mixedSew->click();
  CHECK(mixedMap.modificationCount() == mixedCount + 1);
  const auto checkMixedSewn = [&](const auto& height) {
    for (size_t i = 0; i < 4; ++i)
    {
      CHECK(height(i, {64, 64, 64}) == 74); // 64 + mean(4,8,12,16).
    }
    CHECK(height(1, {64, 56, 64}) == 69);    // Power 3 against power 2's 16 spacing.
    CHECK(height(2, {60, 64, 64}) == 71.5);  // Power 4 against power 2.
    CHECK(height(3, {65, 64, 64}) == 72.75); // Power 6 against power 3's 8 spacing.
    CHECK(height(3, {64, 65, 64}) == 71.5);  // Power 6 against power 4's 4 spacing.
    CHECK(height(3, {66, 66, 64}) == 64);    // Interior untouched.
  };
  checkMixedSewn(mixedHeight);
  const auto mixedSaved = mixedMap.vmfScene()->serialize(mixedMap.worldNode());
  REQUIRE(mixedSaved != mixedBefore);
  mixedSew->click();
  CHECK(mixedMap.modificationCount() == mixedCount + 1);
  CHECK(mixedMap.vmfScene()->serialize(mixedMap.worldNode()) == mixedSaved);
  mixedMap.undoCommand();
  QApplication::processEvents();
  CHECK(mixedMap.vmfScene()->serialize(mixedMap.worldNode()) == mixedBefore);
  mixedMap.redoCommand();
  QApplication::processEvents();
  CHECK(mixedMap.vmfScene()->serialize(mixedMap.worldNode()) == mixedSaved);
  REQUIRE(QMetaObject::invokeMethod(mixedSew, "pressed"));
  mdl::deselectAll(mixedMap);
  mdl::selectBrushFaces(mixedMap, {mixedFaces[0], mixedFaces[1], mixedFaces[2]});
  CHECK_FALSE(mixedSew->isEnabled());
  REQUIRE(QMetaObject::invokeMethod(mixedSew, "clicked"));
  CHECK(mixedMap.modificationCount() == mixedCount + 1);
  CHECK(mixedMap.vmfScene()->serialize(mixedMap.worldNode()) == mixedSaved);
  const auto mixedPath = env.dir() / "mixed-sewn-copy.vmf";
  REQUIRE(mixedMap.saveAs(mixedPath).is_success());
  for (const auto preview : {false, true})
  {
    auto result = MapDocument::loadDocument(
      appController.environmentConfig(),
      mdl::QuakeGameInfo,
      mdl::MapFormat::SourceVMF,
      vm::bbox3d{8192.0},
      mixedPath,
      appController.taskManager(),
      appController.glManager().resourceManager(),
      preview);
    REQUIRE(result.is_success());
    auto reopened = std::move(result) | kdl::value();
    auto& reopenedMap = reopened->map();
    const auto children = reopenedMap.worldNode().defaultLayer()->children();
    REQUIRE(children.size() == 4);
    auto handles = std::vector<mdl::BrushFaceHandle>{};
    for (auto* child : children)
    {
      auto* brush = dynamic_cast<mdl::BrushNode*>(child);
      REQUIRE(brush);
      const auto face = brush->brush().findFace(vm::vec3d{0, 0, 1});
      REQUIRE(face);
      handles.emplace_back(*brush, *face);
    }
    checkMixedSewn([&](const size_t i, const vm::vec3d& base) {
      const auto& mesh = *handles[i].face().sourceDisplacement();
      const auto it =
        std::find(mesh.basePositions().begin(), mesh.basePositions().end(), base);
      REQUIRE(it != mesh.basePositions().end());
      return mesh.positions()[size_t(it - mesh.basePositions().begin())].z();
    });
    mdl::selectBrushFaces(reopenedMap, handles);
    CHECK(mdl::canSewSourceDisplacements(reopenedMap) == !preview);
    const auto mixedReopenCount = reopenedMap.modificationCount();
    CHECK(mdl::sewSourceDisplacements(reopenedMap) == !preview);
    CHECK(reopenedMap.modificationCount() == mixedReopenCount);
    CHECK(reopenedMap.vmfScene()->serialize(reopenedMap.worldNode()) == mixedSaved);
  }
}

TEST_CASE("Source material settings group game mounts without changing the catalog")
{
  const auto source = GENERATE(false, true);
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto document = MapDocument::createDocument(
                    app.environmentConfig(),
                    mdl::QuakeGameInfo,
                    mdl::MapFormat::Valve,
                    vm::bbox3d{8192},
                    app.taskManager(),
                    app.glManager().resourceManager())
                  | kdl::value();
  auto env = fs::TestEnvironment{};
  if (source)
  {
    env.createFile("source.vmf", "world { id 1 classname worldspawn }\n");
    const auto loaded = document->load(
      app.environmentConfig(),
      mdl::QuakeGameInfo,
      mdl::MapFormat::SourceVMF,
      vm::bbox3d{8192},
      env.dir() / "source.vmf");
    if (loaded.is_error())
    {
      INFO(std::get<Error>(loaded.error()).msg);
    }
    REQUIRE(loaded.is_success());
  }
  auto& map = document->map();
  map.setIsCommandCollationEnabled(false);
  auto collections = std::vector<gl::MaterialCollection>{};
  for (const auto* path :
       {"materials/brick", "materials/brick/nested", "materials/tools"})
  {
    auto materials = std::vector<gl::Material>{};
    materials.emplace_back(
      std::string{path} + "/control", gl::createTextureResource(gl::Texture{1, 1}));
    collections.emplace_back(path, std::move(materials));
  }
  map.materialManager().setMaterialCollections(std::move(collections));
  REQUIRE(map.materialManager().materials().size() == 3);
  mdl::setEnabledMaterialCollections(map, {"materials/brick"});
  const auto before = source ? map.vmfScene()->serialize(map.worldNode()) : std::string{};
  auto editor = MaterialCollectionEditor{*document};
  auto* available = editor.findChild<QListWidget*>("MaterialCollections_Available");
  auto* enabled = editor.findChild<QListWidget*>("MaterialCollections_Enabled");
  REQUIRE(available);
  REQUIRE(enabled);
  REQUIRE(enabled->count() == 1);
  CHECK(available->count() == (source ? 1 : 2));
  if (source)
  {
    CHECK(enabled->item(0)->text().toStdString() == mdl::QuakeGameInfo.gameConfig.name);
    CHECK(enabled->item(0)->toolTip().contains("Material root:"));
    CHECK(map.vmfScene()->serialize(map.worldNode()) == before);
  }
  CHECK(
    mdl::enabledMaterialCollections(map)
    == std::vector<std::filesystem::path>{"materials/brick"});
  available->setCurrentRow(0, QItemSelectionModel::ClearAndSelect);
  available->itemDoubleClicked(available->item(0));
  CHECK(mdl::enabledMaterialCollections(map).size() == (source ? 3 : 2));
  CHECK(enabled->count() == (source ? 1 : 2));
  CHECK(map.materialManager().materials().size() == 3);
  map.undoCommand();
  CHECK(
    mdl::enabledMaterialCollections(map)
    == std::vector<std::filesystem::path>{"materials/brick"});
  if (source)
  {
    CHECK(map.vmfScene()->serialize(map.worldNode()) == before);
  }
  map.redoCommand();
  enabled->setCurrentRow(0, QItemSelectionModel::ClearAndSelect);
  enabled->itemDoubleClicked(enabled->item(0));
  CHECK(mdl::enabledMaterialCollections(map).size() == (source ? 0 : 1));
  CHECK(map.materialManager().materials().size() == 3);
  map.undoCommand();
  CHECK(mdl::enabledMaterialCollections(map).size() == (source ? 3 : 2));
  CHECK(map.materialManager().collections().size() == 3);
}

TEST_CASE("Source alpha preview GPU controls opt-in", "[.][source][render]")
{
  auto fixture = AppControllerFixture{};
  auto format = QSurfaceFormat{};
  format.setVersion(2, 1);
  format.setProfile(QSurfaceFormat::CompatibilityProfile);
  auto surface = QOffscreenSurface{};
  surface.setFormat(format);
  surface.create();
  REQUIRE(surface.isValid());
  auto context = QOpenGLContext{};
  context.setFormat(surface.format());
  REQUIRE(context.create());
  REQUIRE(context.makeCurrent(&surface));
  auto* functions = QOpenGLVersionFunctionsFactory::get<QOpenGLFunctions_2_1>(&context);
  REQUIRE(functions);
  REQUIRE(functions->initializeOpenGLFunctions());
  auto gl = GlQt{*functions};
  auto target = QOpenGLFramebufferObject{8, 8};
  REQUIRE(target.isValid());
  REQUIRE(target.bind());
  gl.viewport(0, 0, 8, 8);
  const auto positions = std::array<float, 12>{-1, -1, 0, 1, -1, 0, -1, 1, 0, 1, 1, 0};
  gl.enableClientState(GL_VERTEX_ARRAY);
  gl.vertexPointer(3, GL_FLOAT, 0, positions.data());
  auto env = fs::TestEnvironment{};
  env.createFile("alpha-preview.vertsh", R"(#version 120
varying vec4 modelCoordinates;
varying vec3 modelNormal;
varying vec4 faceColor;
varying vec3 viewVector;
varying vec4 worldCoordinates;
varying float sourceBlendWeight;
varying float sourceLightmapScale;
varying vec2 sourceLightmapCoordinates;
void main() {
  gl_Position = gl_Vertex;
  gl_TexCoord[0] = vec4(0.5, 0.5, 0.0, 1.0);
  modelCoordinates = worldCoordinates = vec4(0.0, 0.0, 0.0, 1.0);
  modelNormal = viewVector = vec3(0.0, 0.0, 1.0);
  faceColor = vec4(1.0);
  sourceBlendWeight = 0.0;
  sourceLightmapScale = 16.0;
  sourceLightmapCoordinates = vec2(0.0);
}
)");
  const auto shaderDir =
    pathFromQString(QCoreApplication::applicationDirPath()) / "shader";
  REQUIRE(std::filesystem::is_regular_file(shaderDir / "Face.fragsh"));
  auto manager = gl::ShaderManager{[&](const auto& path) {
    const auto name = path.filename();
    return name == "alpha-preview.vertsh" ? env.dir() / name : shaderDir / name;
  }};
  struct Scenario
  {
    img::ImageAlphaDomain domain;
    uint8_t alpha;
    float fade;
  };
  const auto scenarios = std::array<Scenario, 6>{
    {{img::ImageAlphaDomain::Opaque, 51, 1.0f},
     {img::ImageAlphaDomain::Opaque, 51, 0.4f},
     {img::ImageAlphaDomain::Binary, 51, 0.4f},
     {img::ImageAlphaDomain::Binary, 204, 0.4f},
     {img::ImageAlphaDomain::Graduated, 51, 1.0f},
     {img::ImageAlphaDomain::Graduated, 204, 0.4f}}};
  for (auto config :
       {gl::Shaders::FaceShader,
        gl::Shaders::PatchShader,
        gl::Shaders::EntityModelShader,
        gl::Shaders::MaterialBrowserShader,
        gl::Shaders::UvViewShader})
  {
    const auto face = config.name == gl::Shaders::FaceShader.name
                      || config.name == gl::Shaders::PatchShader.name;
    const auto uv = config.name == gl::Shaders::UvViewShader.name;
    config.vertexShaders = {"alpha-preview.vertsh"};
    const auto loaded = manager.loadProgram(gl, config);
    if (loaded.is_error())
    {
      FAIL(std::get<Error>(loaded.error()).msg);
    }
    REQUIRE(loaded.is_success());
    auto shader = gl::ActiveShader{gl, manager, config};
    shader.set("Brightness", 1.0f);
    shader.set("Material", 0);
    if (face || uv)
    {
      shader.set("ApplyMaterial", true);
    }
    for (const auto* extension : {".vmt", ".VMT", ".png"})
    {
      for (const auto scenario : scenarios)
      {
        CAPTURE(config.name, extension, scenario.alpha, scenario.fade);
        auto pixels = gl::TextureBuffer{4};
        const auto rgba = std::array<uint8_t, 4>{255, 0, 0, scenario.alpha};
        std::copy(rgba.begin(), rgba.end(), pixels.data());
        auto texture = gl::Texture{
          1,
          1,
          Color{RgbaF{1, 0, 0, 1}},
          GL_RGBA,
          gl::NoEmbeddedDefaults{},
          std::move(pixels)};
        texture.setAlphaDomain(scenario.domain);
        auto resource = gl::createTextureResource(std::move(texture));
        resource->uploadSync(gl);
        auto material = gl::Material{"authored alpha control", resource};
        material.setRelativePath(std::string{"control"} + extension);
        const auto graduated = scenario.domain == img::ImageAlphaDomain::Graduated;
        const auto editorFade = face && !graduated ? scenario.fade : 1.0f;
        if (face)
        {
          shader.set("Alpha", editorFade);
        }
        gl::setAlphaFuncUniforms(shader, &material);
        gl.clearColor(0, 0, 1, 1);
        gl.clear(GL_COLOR_BUFFER_BIT);
        gl.enable(GL_BLEND);
        gl.blendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        gl.depthMask(editorFade < 1.0f ? GL_FALSE : GL_TRUE);
        material.activate(gl, GL_NEAREST, GL_NEAREST);
        CHECK(functions->glIsEnabled(GL_BLEND) == GL_TRUE);
        auto depth = GLboolean{};
        gl.getBooleanv(GL_DEPTH_WRITEMASK, &depth);
        CHECK(depth == (graduated || editorFade < 1.0f ? GL_FALSE : GL_TRUE));
        if (
          scenario.domain == img::ImageAlphaDomain::Opaque
          && std::string_view{extension} != ".png")
        {
          // Acted red arm: leaking the reserved texture alpha really changes pixels.
          shader.set("IgnoreTextureAlpha", false);
          gl.drawArrays(GL_TRIANGLE_STRIP, 0, 4);
          auto rawPixel = std::array<uint8_t, 4>{};
          functions->glReadPixels(4, 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, rawPixel.data());
          const auto rawRed = static_cast<int>(std::lround(scenario.alpha * editorFade));
          CHECK(std::abs(int(rawPixel[0]) - rawRed) <= 2);
          gl.clear(GL_COLOR_BUFFER_BIT);
          gl::setAlphaFuncUniforms(shader, &material);
        }
        gl.drawArrays(GL_TRIANGLE_STRIP, 0, 4);
        auto pixel = std::array<uint8_t, 4>{};
        functions->glReadPixels(4, 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
        const auto discard =
          scenario.domain == img::ImageAlphaDomain::Binary && scenario.alpha < 128;
        const auto sourceMask = std::string_view{extension} != ".png" && !graduated;
        const auto opacity = discard      ? 0.0f
                             : sourceMask ? editorFade
                                          : scenario.alpha / 255.0f * editorFade;
        const auto red = static_cast<int>(std::lround(255.0f * opacity));
        CHECK(std::abs(int(pixel[0]) - red) <= 2);
        CHECK(std::abs(int(pixel[2]) - (255 - red)) <= 2);
        material.deactivate(gl);
        resource->dropSync(gl);
      }
    }
    if (config.name == gl::Shaders::EntityModelShader.name)
    {
      // A black texel should carry the ambient rim on a sun sprite, but contribute
      // nothing on the additive teleport hologram. Non-lights must not inherit RGB.
      const auto draw = [&](const uint8_t shade, const bool additive) {
        auto pixels = gl::TextureBuffer{4};
        const auto rgba = std::array<uint8_t, 4>{shade, shade, shade, 255};
        std::copy(rgba.begin(), rgba.end(), pixels.data());
        auto texture = gl::Texture{
          1, 1, RgbaF{}, GL_RGBA, gl::NoEmbeddedDefaults{}, std::move(pixels)};
        texture.setAlphaDomain(img::ImageAlphaDomain::Graduated);
        auto resource = gl::createTextureResource(std::move(texture));
        resource->uploadSync(gl);
        auto material = gl::Material{"helper", resource};
        material.setRelativePath("helper.vmt");
        if (additive)
        {
          material.setBlendFunc(GL_SRC_ALPHA, GL_ONE);
        }
        gl::setAlphaFuncUniforms(shader, &material);
        gl.clearColor(0, 0, 1, 1);
        gl.clear(GL_COLOR_BUFFER_BIT);
        gl.enable(GL_BLEND);
        gl.blendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        material.activate(gl, GL_NEAREST, GL_NEAREST);
        gl.drawArrays(GL_TRIANGLE_STRIP, 0, 4);
        auto pixel = std::array<uint8_t, 4>{};
        functions->glReadPixels(4, 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
        material.deactivate(gl);
        resource->dropSync(gl);
        return pixel;
      };
      shader.set("SourceLightColor", vm::vec4f{1, 0, 0, 1});
      shader.set("SourceAmbientColor", vm::vec4f{0, 1, 0, 1});
      CHECK(draw(255, false) == std::array<uint8_t, 4>{255, 0, 0, 255});
      const auto rim = draw(0, false);
      CHECK(rim[0] == 0);
      CHECK(std::abs(int(rim[1]) - 56) <= 2);
      CHECK(rim[2] == 0);
      shader.set("Brightness", 1.4f); // Default editor exposure, not a sun tint.
      const auto mid = draw(128, false);
      CHECK(std::abs(int(mid[0]) - 128) <= 2);
      CHECK(mid[1] == 0);
      shader.set("SourceAmbientColor", vm::vec4f{0, 0, 0, 0});
      CHECK(std::abs(int(draw(128, false)[0]) - 179) <= 2); // Other light sprites.
      shader.set("Brightness", 1.0f);
      shader.set("SourceLightColor", vm::vec4f{0, 0, 0, 0});
      CHECK(draw(0, true) == std::array<uint8_t, 4>{0, 0, 255, 255});
      CHECK(draw(0, false) == std::array<uint8_t, 4>{0, 0, 0, 255});
      shader.set("SourceAmbientColor", vm::vec4f{0, 0, 0, 0});
    }
    if (config.name == gl::Shaders::MaterialBrowserShader.name)
    {
      // Pending and failed tiles must remain visible even with no bound texture.
      // This test vertex shader samples (0.5, 0.5): the dark checker cell is 0.16.
      gl.bindTexture(GL_TEXTURE_2D, 0);
      gl.disable(GL_BLEND);
      for (const auto state : {1, 2})
      {
        CAPTURE(state);
        shader.set("PreviewState", state);
        gl.clearColor(0, 0, 0, 0);
        gl.clear(GL_COLOR_BUFFER_BIT);
        gl.drawArrays(GL_TRIANGLE_STRIP, 0, 4);
        auto pixel = std::array<uint8_t, 4>{};
        functions->glReadPixels(4, 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
        for (size_t channel = 0; channel < 3; ++channel)
        {
          CHECK(std::abs(int(pixel[channel]) - 41) <= 2);
        }
        CHECK(pixel[3] == 255);
      }
      shader.set("PreviewState", 0);
    }
    struct CullState
    {
      bool enabled;
      GLenum mode;
      GLenum frontFace;
    };
    gl.pushAttrib(GL_POLYGON_BIT);
    for (const auto state :
         {CullState{true, GL_BACK, GL_CW},
          CullState{false, GL_FRONT, GL_CW},
          CullState{true, GL_FRONT, GL_CCW},
          CullState{true, GL_FRONT_AND_BACK, GL_CW}})
    {
      for (const auto noCull : {false, true})
      {
        for (const auto overrideFront : {false, true})
        {
          for (const auto graduated : {false, true})
          {
            CAPTURE(
              config.name,
              state.enabled,
              state.mode,
              state.frontFace,
              noCull,
              overrideFront,
              graduated);
            auto pixels = gl::TextureBuffer{4};
            const auto rgba = std::array<uint8_t, 4>{
              255, 0, 0, static_cast<uint8_t>(graduated ? 128 : 255)};
            std::copy(rgba.begin(), rgba.end(), pixels.data());
            auto texture = gl::Texture{
              1,
              1,
              Color{RgbaF{1, 0, 0, 1}},
              GL_RGBA,
              gl::SourceEmbeddedDefaults{noCull},
              std::move(pixels)};
            texture.setAlphaDomain(
              graduated ? img::ImageAlphaDomain::Graduated
                        : img::ImageAlphaDomain::Opaque);
            auto resource = gl::createTextureResource(std::move(texture));
            resource->uploadSync(gl);
            auto material = gl::Material{"authored culling control", resource};
            material.setRelativePath("control.vmt");
            if (overrideFront)
            {
              material.setCulling(gl::MaterialCulling::Front);
            }
            if (face)
            {
              shader.set("Alpha", 1.0f);
            }
            gl::setAlphaFuncUniforms(shader, &material);
            if (state.enabled)
            {
              gl.enable(GL_CULL_FACE);
            }
            else
            {
              gl.disable(GL_CULL_FACE);
            }
            gl.cullFace(state.mode);
            functions->glFrontFace(state.frontFace);
            gl.enable(GL_BLEND);
            gl.blendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            gl.depthMask(GL_TRUE);
            gl.clearColor(0, 0, 1, 1);
            gl.clear(GL_COLOR_BUFFER_BIT);
            material.activate(gl, GL_NEAREST, GL_NEAREST);
            const auto activeCull = state.enabled && (overrideFront || !noCull);
            const auto activeMode = overrideFront ? GLenum{GL_FRONT} : state.mode;
            CHECK(
              functions->glIsEnabled(GL_CULL_FACE) == (activeCull ? GL_TRUE : GL_FALSE));
            auto mode = GLint{};
            functions->glGetIntegerv(GL_CULL_FACE_MODE, &mode);
            CHECK(mode == static_cast<GLint>(activeMode));
            auto depth = GLboolean{};
            gl.getBooleanv(GL_DEPTH_WRITEMASK, &depth);
            CHECK(depth == (graduated ? GL_FALSE : GL_TRUE));
            gl.drawArrays(GL_TRIANGLE_STRIP, 0, 4);
            auto pixel = std::array<uint8_t, 4>{};
            functions->glReadPixels(4, 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
            const auto front = state.frontFace == GL_CCW;
            const auto visible =
              !activeCull
              || (activeMode != GL_FRONT_AND_BACK && !(activeMode == GL_FRONT && front) && !(activeMode == GL_BACK && !front));
            const auto red = visible ? (graduated ? 128 : 255) : 0;
            CHECK(std::abs(int(pixel[0]) - red) <= 2);
            CHECK(std::abs(int(pixel[2]) - (255 - red)) <= 2);
            material.deactivate(gl);
            CHECK(
              functions->glIsEnabled(GL_CULL_FACE)
              == (state.enabled ? GL_TRUE : GL_FALSE));
            functions->glGetIntegerv(GL_CULL_FACE_MODE, &mode);
            CHECK(mode == static_cast<GLint>(state.mode));
            functions->glGetIntegerv(GL_FRONT_FACE, &mode);
            CHECK(mode == static_cast<GLint>(state.frontFace));
            CHECK(functions->glIsEnabled(GL_BLEND) == GL_TRUE);
            gl.getBooleanv(GL_DEPTH_WRITEMASK, &depth);
            CHECK(depth == GL_TRUE);
            resource->dropSync(gl);
          }
        }
      }
    }
    gl.popAttrib();

    struct CutoutScenario
    {
      float reference;
      uint8_t alpha;
      float fade;
      bool alphaTest;
      bool overrideReference;
    };
    auto actedDefaultCutoff = false;
    gl.pushAttrib(GL_POLYGON_BIT | GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    for (const auto scenario :
         {CutoutScenario{0.25f, 102, 1.0f, true, false},
          CutoutScenario{0.75f, 153, 1.0f, true, false},
          CutoutScenario{0.75f, 204, 0.4f, true, false},
          CutoutScenario{0.25f, 102, 0.4f, true, false},
          CutoutScenario{1.0f, 255, 1.0f, true, false},
          CutoutScenario{1.0f, 254, 1.0f, true, false},
          CutoutScenario{0.75f, 153, 1.0f, true, true},
          CutoutScenario{0.75f, 51, 1.0f, false, false},
          CutoutScenario{0.75f, 51, 0.4f, false, false},
          CutoutScenario{0.75f, 0, 1.0f, false, false}})
    {
      CAPTURE(
        config.name,
        scenario.reference,
        scenario.alpha,
        scenario.fade,
        scenario.alphaTest,
        scenario.overrideReference);
      auto pixels = gl::TextureBuffer{4};
      const auto rgba = std::array<uint8_t, 4>{255, 0, 0, scenario.alpha};
      std::copy(rgba.begin(), rgba.end(), pixels.data());
      auto texture = gl::Texture{
        1,
        1,
        Color{RgbaF{1, 0, 0, 1}},
        GL_RGBA,
        gl::SourceEmbeddedDefaults{true, scenario.reference},
        std::move(pixels)};
      texture.setAlphaDomain(
        scenario.alphaTest ? img::ImageAlphaDomain::Binary
                           : img::ImageAlphaDomain::Opaque);
      auto resource = gl::createTextureResource(std::move(texture));
      resource->uploadSync(gl);
      auto material = gl::Material{"authored cutoff control", resource};
      material.setRelativePath("control.vmt");
      if (scenario.overrideReference)
      {
        material.setAlphaFunc(gl::MaterialAlphaFunc::Compare::GreaterEqual, 0.25f);
      }
      const auto cutoff = material.effectiveAlphaFunc();
      CHECK(cutoff.has_value() == scenario.alphaTest);
      if (cutoff)
      {
        CHECK(
          cutoff->threshold == (scenario.overrideReference ? 0.25f : scenario.reference));
      }
      const auto editorFade = face ? scenario.fade : 1.0f;
      if (face)
      {
        shader.set("Alpha", editorFade);
      }
      gl::setAlphaFuncUniforms(shader, &material);
      gl.enable(GL_CULL_FACE);
      gl.cullFace(GL_FRONT_AND_BACK);
      gl.enable(GL_BLEND);
      gl.blendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
      gl.depthMask(editorFade < 1.0f ? GL_FALSE : GL_TRUE);
      gl.clearColor(0, 0, 1, 1);
      gl.clear(GL_COLOR_BUFFER_BIT);
      material.activate(gl, GL_NEAREST, GL_NEAREST);
      CHECK(functions->glIsEnabled(GL_CULL_FACE) == GL_FALSE);
      CHECK(functions->glIsEnabled(GL_BLEND) == GL_TRUE);
      auto depth = GLboolean{};
      gl.getBooleanv(GL_DEPTH_WRITEMASK, &depth);
      CHECK(depth == (editorFade < 1.0f ? GL_FALSE : GL_TRUE));
      if (
        cutoff && cutoff->threshold > 0.5f && scenario.alpha >= 128
        && scenario.alpha < 192)
      {
        // Acted negative arm: an ignored authored high cutoff visibly leaks this pixel.
        shader.set("AlphaFuncThreshold", 0.5f);
        gl.drawArrays(GL_TRIANGLE_STRIP, 0, 4);
        auto leaked = std::array<uint8_t, 4>{};
        functions->glReadPixels(4, 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, leaked.data());
        CHECK(
          std::abs(int(leaked[0]) - static_cast<int>(std::lround(255.0f * editorFade)))
          <= 2);
        gl.clear(GL_COLOR_BUFFER_BIT);
        gl::setAlphaFuncUniforms(shader, &material);
        actedDefaultCutoff = true;
      }
      gl.drawArrays(GL_TRIANGLE_STRIP, 0, 4);
      auto pixel = std::array<uint8_t, 4>{};
      functions->glReadPixels(4, 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
      const auto kept = !cutoff || scenario.alpha / 255.0f >= cutoff->threshold;
      const auto red = kept ? static_cast<int>(std::lround(255.0f * editorFade)) : 0;
      CHECK(std::abs(int(pixel[0]) - red) <= 2);
      CHECK(std::abs(int(pixel[2]) - (255 - red)) <= 2);
      material.deactivate(gl);
      CHECK(functions->glIsEnabled(GL_CULL_FACE) == GL_TRUE);
      auto mode = GLint{};
      functions->glGetIntegerv(GL_CULL_FACE_MODE, &mode);
      CHECK(mode == GL_FRONT_AND_BACK);
      CHECK(functions->glIsEnabled(GL_BLEND) == GL_TRUE);
      gl.getBooleanv(GL_DEPTH_WRITEMASK, &depth);
      CHECK(depth == (editorFade < 1.0f ? GL_FALSE : GL_TRUE));
      resource->dropSync(gl);
    }
    CHECK(actedDefaultCutoff);
    gl.popAttrib();
    {
      gl.pushAttrib(GL_POLYGON_BIT | GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
      const auto tinted = [](const float opacity = 1.0f) {
        auto hints = gl::SourceEmbeddedDefaults{};
        hints.opacity = opacity;
        hints.colorModulation = {0.5f, 0.25f, 0.75f};
        return gl::EmbeddedDefaults{hints};
      };
      const auto drawColor = [&](
                               gl::EmbeddedDefaults hints,
                               const img::ImageAlphaDomain domain,
                               const uint8_t alpha,
                               const char* extension,
                               const bool applySource,
                               const bool nullHints,
                               const float fade,
                               const std::array<float, 3> expectedColor,
                               const float expectedAlpha) {
        CAPTURE(
          config.name, alpha, extension, applySource, nullHints, fade, expectedColor);
        auto pixels = gl::TextureBuffer{4};
        const auto rgba = std::array<uint8_t, 4>{128, 192, 224, alpha};
        std::copy(rgba.begin(), rgba.end(), pixels.data());
        auto texture = gl::Texture{
          1, 1, Color{RgbaF{1, 1, 1, 1}}, GL_RGBA, std::move(hints), std::move(pixels)};
        texture.setAlphaDomain(domain);
        auto resource = gl::createTextureResource(std::move(texture));
        resource->uploadSync(gl);
        REQUIRE(resource->get());
        REQUIRE(resource->get()->isReady());
        auto material = gl::Material{"RGB data control", resource};
        material.setRelativePath(std::string{"rgb-control"} + extension);
        if (face)
        {
          shader.set("Alpha", fade);
        }
        gl::setAlphaFuncUniforms(shader, nullHints ? nullptr : &material, applySource);
        gl.disable(GL_CULL_FACE);
        gl.disable(GL_DEPTH_TEST);
        gl.clearColor(0, 0, 0, 1);
        gl.clear(GL_COLOR_BUFFER_BIT);
        material.activate(gl, GL_NEAREST, GL_NEAREST);
        gl.enable(GL_BLEND);
        gl.blendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        gl.drawArrays(GL_TRIANGLE_STRIP, 0, 4);
        auto pixel = std::array<uint8_t, 4>{};
        functions->glReadPixels(4, 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
        for (size_t channel = 0; channel < expectedColor.size(); ++channel)
        {
          const auto expected = static_cast<int>(
            std::lround(rgba[channel] * expectedColor[channel] * expectedAlpha));
          CHECK(std::abs(int(pixel[channel]) - expected) <= 2);
        }
        material.deactivate(gl);
        resource->dropSync(gl);
      };
      const auto rgb = std::array{0.5f, 0.25f, 0.75f};
      const auto white = std::array{1.0f, 1.0f, 1.0f};
      drawColor(
        tinted(),
        img::ImageAlphaDomain::Opaque,
        128,
        ".vmt",
        true,
        false,
        1.0f,
        rgb,
        1.0f);
      drawColor(
        tinted(0.25f),
        img::ImageAlphaDomain::Graduated,
        128,
        ".vmt",
        true,
        false,
        1.0f,
        rgb,
        (128.0f / 255.0f) * 0.25f);
      drawColor(
        tinted(),
        img::ImageAlphaDomain::Binary,
        192,
        ".vmt",
        true,
        false,
        1.0f,
        rgb,
        1.0f);
      drawColor(
        tinted(),
        img::ImageAlphaDomain::Binary,
        64,
        ".vmt",
        true,
        false,
        1.0f,
        rgb,
        0.0f);
      drawColor(
        tinted(),
        img::ImageAlphaDomain::Opaque,
        128,
        ".vmt",
        false,
        false,
        1.0f,
        white,
        1.0f);
      drawColor(
        gl::NoEmbeddedDefaults{},
        img::ImageAlphaDomain::Opaque,
        128,
        ".vmt",
        true,
        false,
        1.0f,
        white,
        1.0f);
      drawColor(
        gl::Q2EmbeddedDefaults{0, 0, 0},
        img::ImageAlphaDomain::Graduated,
        128,
        ".png",
        true,
        false,
        1.0f,
        white,
        128.0f / 255.0f);
      drawColor(
        gl::NoEmbeddedDefaults{},
        img::ImageAlphaDomain::Graduated,
        128,
        ".png",
        true,
        false,
        1.0f,
        white,
        128.0f / 255.0f);
      drawColor(
        tinted(0.25f),
        img::ImageAlphaDomain::Graduated,
        128,
        ".vmt",
        true,
        true,
        1.0f,
        white,
        128.0f / 255.0f);
      if (face)
      {
        drawColor(
          tinted(),
          img::ImageAlphaDomain::Opaque,
          128,
          ".vmt",
          true,
          false,
          0.4f,
          rgb,
          0.4f);
      }
      gl.popAttrib();
    }
  }
  {
    gl.pushAttrib(GL_ALL_ATTRIB_BITS);
    const auto image = [](const std::array<uint8_t, 4>& rgba) {
      auto pixels = gl::TextureBuffer{4};
      std::copy(rgba.begin(), rgba.end(), pixels.data());
      auto texture = gl::Texture{
        1,
        1,
        Color{RgbaF{1, 1, 1, 1}},
        GL_RGBA,
        gl::SourceEmbeddedDefaults{},
        std::move(pixels)};
      texture.setAlphaDomain(img::ImageAlphaDomain::Opaque);
      return texture;
    };
    auto texture = image({255, 0, 0, 255});
    texture.setSourceBlendTexture(image({0, 255, 0, 17}));
    auto resource = gl::createTextureResource(std::move(texture));
    resource->uploadSync(gl);
    REQUIRE(resource->get());
    REQUIRE(resource->get()->sourceBlendTexture());
    REQUIRE(resource->get()->sourceBlendTexture()->isReady());
    auto material = gl::Material{"terrain layers", resource};
    material.setRelativePath("terrain.vmt");
    auto plainResource = gl::createTextureResource(image({255, 0, 0, 255}));
    plainResource->uploadSync(gl);
    auto plain = gl::Material{"ordinary following terrain", plainResource};
    plain.setRelativePath("plain.vmt");
    // Unlike the five legacy fragment controls, link the REAL production vertex stage.
    auto config = gl::Shaders::FaceShader;
    config.name += "-source-terrain-real-vertex";
    const auto loaded = manager.loadProgram(gl, config);
    INFO((loaded.is_error() ? std::get<Error>(loaded.error()).msg : "success"));
    REQUIRE(loaded.is_success());
    auto shader = gl::ActiveShader{gl, manager, config};
    shader.set("Brightness", 1.0f);
    shader.set("Material", 0);
    shader.set("ApplyMaterial", true);
    shader.set("Alpha", 1.0f);
    gl::setAlphaFuncUniforms(shader, &material);
    gl.activeTexture(GL_TEXTURE0);
    gl.disable(GL_CULL_FACE);
    gl.disable(GL_BLEND);
    functions->glMatrixMode(GL_PROJECTION);
    functions->glLoadIdentity();
    functions->glMatrixMode(GL_MODELVIEW);
    functions->glLoadIdentity();
    const auto readPixel = [&] {
      auto pixel = std::array<uint8_t, 4>{};
      functions->glReadPixels(4, 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
      return pixel;
    };
    // Old primary rendering actually acts before the new Face-only uniform path.
    gl.clearColor(0, 0, 1, 1);
    gl.clear(GL_COLOR_BUFFER_BIT);
    material.activate(gl, GL_NEAREST, GL_NEAREST);
    gl.drawArrays(GL_TRIANGLE_STRIP, 0, 4);
    const auto primary = readPixel();
    CHECK(primary[0] >= 253);
    CHECK(primary[1] <= 2);
    CHECK(primary[2] <= 2);
    material.deactivate(gl);
    auto sentinel = GLuint{};
    functions->glGenTextures(1, &sentinel);
    gl.activeTexture(GL_TEXTURE1);
    gl.bindTexture(GL_TEXTURE_2D, sentinel);
    gl.activeTexture(GL_TEXTURE0 + 2);
    auto blend = gl::SourceBlendMaterialRenderFunc{shader, true, GL_NEAREST, GL_NEAREST};
    auto weights = std::array<float, 4>{};
    gl::VertexAttributeTypes::Uv11::setup(
      gl, shader.program(), 0, sizeof(float), reinterpret_cast<size_t>(weights.data()));
    const auto draw =
      [&](const gl::Material& subject, const float weight, const float fade) {
        weights.fill(weight);
        shader.set("Alpha", fade);
        gl::setAlphaFuncUniforms(shader, &subject);
        REQUIRE_NOTHROW(blend.before(gl, &subject));
        if (fade < 1.0f)
        {
          gl.enable(GL_BLEND);
          gl.blendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        }
        gl.clearColor(0, 0, 1, 1);
        gl.clear(GL_COLOR_BUFFER_BIT);
        gl.drawArrays(GL_TRIANGLE_STRIP, 0, 4);
        const auto pixel = readPixel();
        blend.after(gl, &subject);
        auto active = GLint{};
        gl.getIntegerv(GL_ACTIVE_TEXTURE, &active);
        CHECK(active == GL_TEXTURE0 + 2);
        gl.activeTexture(GL_TEXTURE1);
        auto binding = GLint{};
        gl.getIntegerv(GL_TEXTURE_BINDING_2D, &binding);
        CHECK(binding == static_cast<GLint>(sentinel));
        gl.activeTexture(GL_TEXTURE0 + 2);
        return pixel;
      };
    for (const auto weight : {0.0f, 0.5f, 1.0f})
    {
      const auto pixel = draw(material, weight, 1.0f);
      CHECK(std::abs(int(pixel[0]) - int(std::lround(255 * (1 - weight)))) <= 2);
      CHECK(std::abs(int(pixel[1]) - int(std::lround(255 * weight))) <= 2);
      CHECK(pixel[2] <= 2);
      CHECK(pixel[3] >= 253); // Child alpha17 is not terrain weight or Source opacity.
    }
    const auto faded = draw(material, 0.5f, 0.5f);
    CHECK(std::abs(int(faded[0]) - 64) <= 2);
    CHECK(std::abs(int(faded[1]) - 64) <= 2);
    CHECK(std::abs(int(faded[2]) - 128) <= 2);
    const auto following = draw(plain, 1.0f, 1.0f);
    CHECK(following[0] >= 253);
    CHECK(following[1] <= 2);
    CHECK(following[2] <= 2);
    gl::VertexAttributeTypes::Uv11::cleanup(gl, shader.program(), 0);
    auto client = GLint{};
    gl.getIntegerv(GL_CLIENT_ACTIVE_TEXTURE, &client);
    CHECK(client == GL_TEXTURE0);
    gl.activeTexture(GL_TEXTURE1);
    gl.bindTexture(GL_TEXTURE_2D, 0);
    functions->glDeleteTextures(1, &sentinel);
    gl.activeTexture(GL_TEXTURE0);
    {
      // Exercise the packed cache -> production holder -> real VBO path, not client
      // arrays.
      using Vertex = mdl::BrushRendererBrushCache::Vertex;
      const auto packed = std::array<Vertex, 4>{
        Vertex{
          vm::vec3f{-1, -1, 0},
          vm::vec3f{0, 0, 1},
          vm::vec2f{0.5f, 0.5f},
          vm::vec4f{1, 16, 0, 0}},
        Vertex{
          vm::vec3f{1, -1, 0},
          vm::vec3f{0, 0, 1},
          vm::vec2f{0.5f, 0.5f},
          vm::vec4f{1, 16, 0, 0}},
        Vertex{
          vm::vec3f{-1, 1, 0},
          vm::vec3f{0, 0, 1},
          vm::vec2f{0.5f, 0.5f},
          vm::vec4f{1, 16, 0, 0}},
        Vertex{
          vm::vec3f{1, 1, 0},
          vm::vec3f{0, 0, 1},
          vm::vec2f{0.5f, 0.5f},
          vm::vec4f{1, 16, 0, 0}}};
      auto vboManager = gl::VboManager{};
      {
        auto vertices = render::BrushVertexArray{};
        const auto [allocation, destination] =
          vertices.getPointerToInsertVerticesAt(packed.size());
        REQUIRE(allocation);
        CHECK(sizeof(*destination) == sizeof(packed.front()));
        std::memcpy(destination, packed.data(), packed.size() * sizeof(*destination));
        vertices.prepare(gl, vboManager);
        REQUIRE(vertices.prepared());
        REQUIRE(vertices.setup(gl, shader.program()));
        shader.set("Alpha", 1.0f);
        gl::setAlphaFuncUniforms(shader, &material);
        blend.before(gl, &material);
        gl.clearColor(0, 0, 1, 1);
        gl.clear(GL_COLOR_BUFFER_BIT);
        gl.drawArrays(GL_TRIANGLE_STRIP, static_cast<GLint>(allocation->pos), 4);
        for (const auto point :
             {vm::vec2i{2, 2}, vm::vec2i{5, 2}, vm::vec2i{2, 5}, vm::vec2i{5, 5}})
        {
          auto pixel = std::array<uint8_t, 4>{};
          functions->glReadPixels(
            point.x(), point.y(), 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
          CHECK(pixel[0] <= 2);
          CHECK(pixel[1] >= 253);
          CHECK(pixel[2] <= 2);
        }
        blend.after(gl, &material);
        // Scalar opacity must act through this same REAL packed production upload.
        gl.pushAttrib(GL_POLYGON_BIT | GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        gl.disable(GL_DEPTH_TEST);
        for (const auto alpha : {uint8_t{255}, uint8_t{128}})
        {
          for (const auto opacity : {1.0f, 0.25f, 0.0f})
          {
            CAPTURE(alpha, opacity);
            auto buffer = gl::TextureBuffer{4};
            const auto rgba = std::array<uint8_t, 4>{255, 0, 0, alpha};
            std::copy(rgba.begin(), rgba.end(), buffer.data());
            auto translucent = gl::Texture{
              1,
              1,
              Color{RgbaF{1, 0, 0, 1}},
              GL_RGBA,
              gl::SourceEmbeddedDefaults{true, 0.5f, opacity},
              std::move(buffer)};
            translucent.setAlphaDomain(img::ImageAlphaDomain::Graduated);
            auto pixels = gl::createTextureResource(std::move(translucent));
            pixels->uploadSync(gl);
            auto subject = gl::Material{"scalar opacity", pixels};
            subject.setRelativePath("scalar.vmt");
            shader.set("Alpha", 1.0f);
            gl::setAlphaFuncUniforms(shader, &subject);
            gl.enable(GL_BLEND);
            gl.blendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            gl.depthMask(GL_TRUE);
            blend.before(gl, &subject);
            auto depth = GLboolean{};
            gl.getBooleanv(GL_DEPTH_WRITEMASK, &depth);
            CHECK(depth == GL_FALSE);
            gl.clearColor(0, 0, 1, 1);
            gl.clear(GL_COLOR_BUFFER_BIT);
            gl.drawArrays(GL_TRIANGLE_STRIP, static_cast<GLint>(allocation->pos), 4);
            const auto expected = static_cast<int>(std::lround(alpha * opacity));
            for (const auto point :
                 {vm::vec2i{2, 2}, vm::vec2i{5, 2}, vm::vec2i{2, 5}, vm::vec2i{5, 5}})
            {
              auto pixel = std::array<uint8_t, 4>{};
              functions->glReadPixels(
                point.x(), point.y(), 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
              CHECK(std::abs(int(pixel[0]) - expected) <= 2);
              CHECK(pixel[1] <= 2);
              CHECK(std::abs(int(pixel[2]) - (255 - expected)) <= 2);
            }
            blend.after(gl, &subject);
            gl.getBooleanv(GL_DEPTH_WRITEMASK, &depth);
            CHECK(depth == GL_TRUE);
            CHECK(functions->glIsEnabled(GL_BLEND) == GL_TRUE);
            pixels->dropSync(gl);
          }
        }
        // The last scalar was zero: both null and ordinary following bindings reset it.
        for (const auto useNull : {true, false})
        {
          gl::setAlphaFuncUniforms(shader, useNull ? nullptr : &plain);
          blend.before(gl, &plain);
          gl.clearColor(0, 0, 1, 1);
          gl.clear(GL_COLOR_BUFFER_BIT);
          gl.drawArrays(GL_TRIANGLE_STRIP, static_cast<GLint>(allocation->pos), 4);
          const auto pixel = readPixel();
          CHECK(pixel[0] >= 253);
          CHECK(pixel[1] <= 2);
          CHECK(pixel[2] <= 2);
          blend.after(gl, &plain);
        }
        gl.popAttrib();
        vertices.cleanup(gl, shader.program());
        auto clientUnit = GLint{};
        gl.getIntegerv(GL_CLIENT_ACTIVE_TEXTURE, &clientUnit);
        CHECK(clientUnit == GL_TEXTURE0);
      }
      vboManager.destroyPendingVbos(gl);
    }
    {
      // Synthetic shared Vertex TYPE, actual production holder/VBO and Face stages.
      // Native cache construction is a separate CPU/upload control, not this arm.
      using Vertex = mdl::BrushRendererBrushCache::Vertex;
      using MaskPixel = std::array<uint8_t, 4>;
      using MaskPixels = std::array<MaskPixel, 4>;
      const auto uniformMask = [](const MaskPixel rgba) {
        return MaskPixels{rgba, rgba, rgba, rgba};
      };
      const auto masks = std::array{
        uniformMask({64, 128, 241, 7}),
        uniformMask({64, 128, 0, 255}),
        uniformMask({0, 128, 17, 7}),
        uniformMask({0, 0, 0, 255}),
        MaskPixels{
          MaskPixel{64, 128, 255, 0},
          MaskPixel{64, 192, 0, 255},
          MaskPixel{32, 64, 0, 17},
          MaskPixel{0, 0, 255, 0}}};
      auto sentinels = std::array<GLuint, 2>{};
      functions->glGenTextures(2, sentinels.data());
      auto maskVbos = gl::VboManager{};
      const auto drawPacked = [&](
                                const gl::Material& subject,
                                const float weight,
                                const float fade,
                                const bool applyBlend = true) {
        auto samples = MaskPixels{};
        {
          const auto quad = std::array{
            Vertex{
              vm::vec3f{-1, -1, 0},
              vm::vec3f{0, 0, 1},
              vm::vec2f{0, 0},
              vm::vec4f{weight, 16, 0, 0}},
            Vertex{
              vm::vec3f{1, -1, 0},
              vm::vec3f{0, 0, 1},
              vm::vec2f{1, 0},
              vm::vec4f{weight, 16, 0, 0}},
            Vertex{
              vm::vec3f{-1, 1, 0},
              vm::vec3f{0, 0, 1},
              vm::vec2f{0, 1},
              vm::vec4f{weight, 16, 0, 0}},
            Vertex{
              vm::vec3f{1, 1, 0},
              vm::vec3f{0, 0, 1},
              vm::vec2f{1, 1},
              vm::vec4f{weight, 16, 0, 0}}};
          auto uploaded = render::BrushVertexArray{};
          const auto [allocation, destination] =
            uploaded.getPointerToInsertVerticesAt(quad.size());
          REQUIRE(allocation);
          CHECK(sizeof(*destination) == sizeof(quad.front()));
          std::copy(quad.begin(), quad.end(), destination);
          uploaded.prepare(gl, maskVbos);
          REQUIRE(uploaded.setup(gl, shader.program()));
          shader.set("Alpha", fade);
          gl::setAlphaFuncUniforms(shader, &subject);
          gl.activeTexture(GL_TEXTURE1);
          gl.bindTexture(GL_TEXTURE_2D, sentinels[0]);
          gl.activeTexture(GL_TEXTURE0 + 2);
          gl.bindTexture(GL_TEXTURE_2D, sentinels[1]);
          gl.activeTexture(GL_TEXTURE0 + 3);
          auto scoped =
            gl::SourceBlendMaterialRenderFunc{shader, applyBlend, GL_NEAREST, GL_NEAREST};
          scoped.before(gl, &subject);
          gl.disable(GL_DEPTH_TEST);
          gl.disable(GL_CULL_FACE);
          if (fade < 1.0f)
          {
            gl.enable(GL_BLEND);
            gl.blendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
          }
          else
          {
            gl.disable(GL_BLEND);
          }
          gl.clearColor(0, 0, 1, 1);
          gl.clear(GL_COLOR_BUFFER_BIT);
          gl.drawArrays(GL_TRIANGLE_STRIP, static_cast<GLint>(allocation->pos), 4);
          const auto points = std::array{
            vm::vec2i{2, 2}, vm::vec2i{5, 2}, vm::vec2i{2, 5}, vm::vec2i{5, 5}};
          for (size_t i = 0; i < points.size(); ++i)
          {
            functions->glReadPixels(
              points[i].x(),
              points[i].y(),
              1,
              1,
              GL_RGBA,
              GL_UNSIGNED_BYTE,
              samples[i].data());
          }
          scoped.after(gl, &subject);
          auto activeUnit = GLint{};
          gl.getIntegerv(GL_ACTIVE_TEXTURE, &activeUnit);
          CHECK(activeUnit == GL_TEXTURE0 + 3);
          for (size_t i = 0; i < sentinels.size(); ++i)
          {
            gl.activeTexture(static_cast<GLenum>(GL_TEXTURE1 + i));
            auto binding = GLint{};
            gl.getIntegerv(GL_TEXTURE_BINDING_2D, &binding);
            CHECK(binding == static_cast<GLint>(sentinels[i]));
          }
          gl.activeTexture(GL_TEXTURE0 + 3);
          uploaded.cleanup(gl, shader.program());
          auto clientUnit = GLint{};
          gl.getIntegerv(GL_CLIENT_ACTIVE_TEXTURE, &clientUnit);
          CHECK(clientUnit == GL_TEXTURE0);
        }
        maskVbos.destroyPendingVbos(gl);
        return samples;
      };
      const auto remapped = [](const MaskPixel mask, const float weight) {
        const auto lower = std::max(0.0f, (int(mask[1]) - int(mask[0])) / 255.0f);
        const auto upper = std::min(1.0f, (int(mask[1]) + int(mask[0])) / 255.0f);
        const auto t = lower == upper
                         ? (weight > lower ? 1.0f : 0.0f)
                         : std::clamp((weight - lower) / (upper - lower), 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
      };
      for (const auto& maskPixels : masks)
      {
        gl.activeTexture(GL_TEXTURE0);
        auto maskBuffer = gl::TextureBuffer{16};
        for (size_t i = 0; i < maskPixels.size(); ++i)
        {
          std::copy(
            maskPixels[i].begin(), maskPixels[i].end(), maskBuffer.data() + 4 * i);
        }
        auto maskedTexture = image({255, 0, 0, 255});
        maskedTexture.setSourceBlendTexture(image({0, 255, 0, 17}));
        maskedTexture.setSourceBlendMaskTexture(
          gl::Texture{
            2, 2, RgbaF{}, GL_RGBA, gl::NoEmbeddedDefaults{}, std::move(maskBuffer)});
        auto maskedResource = gl::createTextureResource(std::move(maskedTexture));
        maskedResource->uploadSync(gl);
        REQUIRE(maskedResource->get());
        REQUIRE(maskedResource->get()->sourceBlendMaskTexture());
        REQUIRE(maskedResource->get()->sourceBlendMaskTexture()->isReady());
        auto maskedMaterial = gl::Material{"modulated terrain", maskedResource};
        maskedMaterial.setRelativePath("masked.vmt");
        for (const auto weight : {0.0f, 0.25f, 0.375f, 0.75f, 1.0f})
        {
          CAPTURE(maskPixels, weight);
          const auto samples = drawPacked(maskedMaterial, weight, 1.0f);
          for (size_t i = 0; i < samples.size(); ++i)
          {
            const auto expected =
              static_cast<int>(std::lround(255 * remapped(maskPixels[i], weight)));
            CHECK(std::abs(int(samples[i][0]) - (255 - expected)) <= 2);
            CHECK(std::abs(int(samples[i][1]) - expected) <= 2);
            CHECK(samples[i][2] <= 2);
            CHECK(samples[i][3] >= 253);
          }
        }
        if (maskPixels == masks.front())
        {
          const auto fadedMask = drawPacked(maskedMaterial, 0.375f, 0.5f);
          const auto expected = remapped(maskPixels.front(), 0.375f);
          for (const auto& pixel : fadedMask)
          {
            CHECK(
              std::abs(int(pixel[0]) - int(std::lround(127.5f * (1 - expected)))) <= 2);
            CHECK(std::abs(int(pixel[1]) - int(std::lround(127.5f * expected))) <= 2);
            CHECK(std::abs(int(pixel[2]) - 128) <= 2);
          }
        }
        for (const auto& pixel : drawPacked(material, 0.375f, 1.0f))
        {
          CHECK(std::abs(int(pixel[0]) - 159) <= 2);
          CHECK(std::abs(int(pixel[1]) - 96) <= 2);
          CHECK(pixel[2] <= 2);
        }
        for (const auto& pixel : drawPacked(plain, 1.0f, 1.0f))
        {
          CHECK(pixel[0] >= 253);
          CHECK(pixel[1] <= 2);
          CHECK(pixel[2] <= 2);
        }
        for (const auto& pixel : drawPacked(maskedMaterial, 1.0f, 1.0f, false))
        {
          CHECK(pixel[0] >= 253);
          CHECK(pixel[1] <= 2);
          CHECK(pixel[2] <= 2);
        }
        gl.activeTexture(GL_TEXTURE0);
        maskedResource->dropSync(gl);
      }
      {
        gl.activeTexture(GL_TEXTURE0);
        auto tintedTexture = image({255, 0, 0, 255});
        auto hints = gl::SourceEmbeddedDefaults{};
        hints.colorModulation = {0.5f, 0.25f, 1.0f};
        tintedTexture.setEmbeddedDefaults(hints);
        tintedTexture.setSourceBlendTexture(image({0, 255, 0, 17}));
        tintedTexture.setSourceBlendMaskTexture(image({64, 128, 0, 255}));
        auto tintedResource = gl::createTextureResource(std::move(tintedTexture));
        tintedResource->uploadSync(gl);
        REQUIRE(tintedResource->get());
        REQUIRE(tintedResource->get()->isReady());
        auto tintedMaterial = gl::Material{"tinted masked terrain", tintedResource};
        tintedMaterial.setRelativePath("tinted-mask.vmt");
        const auto blendWeight = remapped(MaskPixel{64, 128, 0, 255}, 0.375f);
        for (const auto& pixel : drawPacked(tintedMaterial, 0.375f, 1.0f))
        {
          CHECK(
            std::abs(int(pixel[0]) - int(std::lround(255 * (1 - blendWeight) * 0.5f)))
            <= 2);
          CHECK(
            std::abs(int(pixel[1]) - int(std::lround(255 * blendWeight * 0.25f))) <= 2);
          CHECK(pixel[2] <= 2);
          CHECK(pixel[3] >= 253);
        }
        gl.activeTexture(GL_TEXTURE0);
        tintedResource->dropSync(gl);
      }
      for (size_t i = 0; i < sentinels.size(); ++i)
      {
        gl.activeTexture(static_cast<GLenum>(GL_TEXTURE1 + i));
        gl.bindTexture(GL_TEXTURE_2D, 0);
      }
      functions->glDeleteTextures(2, sentinels.data());
      gl.activeTexture(GL_TEXTURE0);
    }
    resource->dropSync(gl);
    plainResource->dropSync(gl);
    gl.popAttrib();
  }
  CHECK(gl.getError() == GL_NO_ERROR);
}

} // namespace tb::ui
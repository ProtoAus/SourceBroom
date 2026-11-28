/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <QElapsedTimer>
#include <QOpenGLWidget>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QStyleHints>
#include <QTest>
#include <QTextEdit>

#include "base/PreferenceManager.h"
#include "fs/TestEnvironment.h"
#include "gl/GlManager.h"
#include "gl/FontManager.h"
#include "gl/ResourceManager.h"
#include "gl/Vbo.h"
#include "gl/VboManager.h"
#include "gl/Material.h"
#include "gl/MaterialCollection.h"
#include "gl/MaterialManager.h"
#include "gl/Texture.h"
#include "mdl/Brush.h"
#include "mdl/BrushFace.h"
#include "mdl/BrushNode.h"
#include "mdl/EntityNode.h"
#include "mdl/GameConfig.h"
#include "mdl/GameInfo.h"
#include "mdl/LayerNode.h"
#include "mdl/Map.h"
#include "mdl/MapFormat.h"
#include "mdl/Map_Geometry.h"
#include "mdl/Map_Selection.h"
#include "mdl/ParseGameConfig.h"
#include "mdl/TransactionScope.h"
#include "mdl/VmfScene.h"
#include "mdl/WorldNode.h"
#include "ui/AppControllerFixture.h"
#include "ui/CollapsibleTitledPanel.h"
#include "ui/ExtrudeTool.h"
#include "ui/GlFunctions.h"
#include "ui/GlQt.h"
#include "ui/InputState.h"
#include "ui/MapDocument.h"
#include "ui/MapWindow.h"
#include "ui/MaterialBrowser.h"
#include "ui/MaterialBrowserView.h"
#include "ui/MoveObjectsTool.h"
#include "ui/SourceLoadProgress.h"
#include "ui/TabBook.h"

#include "kd/result.h"

#include <algorithm>
#include <charconv>
#include <vector>
#include <string>
#include <chrono>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string_view>
#include <tuple>

#include <catch2/catch_test_macros.hpp>

namespace tb::ui
{
TEST_CASE("Source shipped starter has a concrete platform and daylight")
{
  const auto root = std::filesystem::path{TB_SOURCE_PROFILE_DIR};
  for (const auto* folder : {"Source-CSS", "Source-Momentum", "Source-Generic"})
  {
    const auto path = root / folder / "GameConfig.cfg";
    auto file = std::ifstream{path};
    REQUIRE(file);
    const auto text = std::string{std::istreambuf_iterator<char>{file}, {}};
    const auto parsed = mdl::parseGameConfig(text, path);
    REQUIRE(parsed.is_success());
    const auto& formats = parsed.value().fileFormats;
    REQUIRE(formats.size() == 1);
    CHECK(formats.front().format == "Source VMF");
    CHECK(formats.front().initialMap == "../Source-common/starter.vmf");
  }
  auto file = std::ifstream{root / "Source-common/starter.vmf"};
  REQUIRE(file);
  const auto bytes = std::string{std::istreambuf_iterator<char>{file}, {}};
  auto sandbox = fs::TestEnvironment{};
  sandbox.createFile("starter.vmf", bytes);
  auto config = mdl::GameConfig{};
  config.name = "Source starter control";
  auto game = mdl::makeGameInfo(std::move(config));
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto loaded = MapDocument::loadDocument(
    app.environmentConfig(),
    game,
    mdl::MapFormat::SourceVMF,
    vm::bbox3d{8192},
    sandbox.dir() / "starter.vmf",
    app.taskManager(),
    app.glManager().resourceManager());
  REQUIRE(loaded.is_success());
  auto document = std::move(loaded) | kdl::value();
  const auto& map = document->map();
  REQUIRE(map.vmfScene());
  CHECK(map.vmfScene()->serialize(map.worldNode()) == bytes);
  REQUIRE(map.worldNode().entity().property("skyname"));
  CHECK(*map.worldNode().entity().property("skyname") == "sky_day01_01");
  auto platforms = 0;
  auto suns = 0;
  for (const auto* node : map.worldNode().defaultLayer()->children())
  {
    if (
      const auto* brush = dynamic_cast<const mdl::BrushNode*>(node);
      brush && map.vmfScene()->nativeId(*brush) == "44")
    {
      ++platforms;
      CHECK(brush->brush().bounds().size() == vm::vec3d{512, 512, 16});
      REQUIRE(brush->brush().faceCount() == 6);
      for (const auto& face : brush->brush().faces())
      {
        CHECK(face.materialName() == "concrete/concretefloor001a");
      }
    }
    if (
      const auto* entity = dynamic_cast<const mdl::EntityNode*>(node);
      entity && entity->entity().classname() == "light_environment")
    {
      ++suns;
      for (const auto& [key, expected] :
           {std::pair{"angles", "0 45 0"},
            {"pitch", "-45"},
            {"_light", "255 250 235 500"},
            {"_ambient", "180 200 255 200"},
            {"_lightHDR", "-1 -1 -1 1"},
            {"_ambientHDR", "-1 -1 -1 1"}})
      {
        CAPTURE(key);
        const auto* value = entity->entity().property(key);
        REQUIRE(value);
        CHECK(*value == expected);
      }
    }
  }
  CHECK(platforms == 1);
  CHECK(suns == 1);
}

TEST_CASE("Source embedded material browser retains its layout during brush drags")
{
  auto file = std::ifstream{
    std::filesystem::path{TB_SOURCE_PROFILE_DIR} / "Source-common/starter.vmf"};
  REQUIRE(file);
  const auto bytes = std::string{std::istreambuf_iterator<char>{file}, {}};
  auto sandbox = fs::TestEnvironment{};
  sandbox.createFile("starter.vmf", bytes);
  auto config = mdl::GameConfig{};
  config.name = "Source embedded material control";
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto loaded = MapDocument::loadDocument(
    app.environmentConfig(),
    mdl::makeGameInfo(std::move(config)),
    mdl::MapFormat::SourceVMF,
    vm::bbox3d{8192},
    sandbox.dir() / "starter.vmf",
    app.taskManager(),
    app.glManager().resourceManager());
  REQUIRE(loaded.is_success());
  auto document = std::move(loaded) | kdl::value();
  auto& map = document->map();
  auto materials = std::vector<gl::Material>{};
  for (const auto* name : {"concrete/concretefloor001a", "nature/grassfloor001a"})
  {
    materials.emplace_back(name, gl::createTextureResource(gl::Texture{64, 64}));
  }
  auto collections = std::vector<gl::MaterialCollection>{};
  collections.emplace_back("materials", std::move(materials));
  map.materialManager().setMaterialCollections(std::move(collections));
  auto browser = MaterialBrowser{app, *document};
  auto* view = browser.findChild<MaterialBrowserView*>();
  REQUIRE(view);
  const auto validate = [&] {
    auto cells = size_t{0};
    view->scrollToCell([&](const auto&) {
      ++cells;
      return false;
    });
    return cells;
  };
  REQUIRE(validate() == 2);
  const auto initial = view->layoutBuildCount();
  auto* platform = static_cast<mdl::BrushNode*>(nullptr);
  for (auto* node : map.worldNode().defaultLayer()->children())
  {
    if (map.vmfScene()->nativeId(*node) == "44")
    {
      platform = dynamic_cast<mdl::BrushNode*>(node);
    }
  }
  REQUIRE(platform);
  mdl::selectNodes(map, {platform});
  map.startTransaction("Browser drag regression", mdl::TransactionScope::LongRunning);
  for (auto step = 0; step < 4; ++step)
  {
    REQUIRE(mdl::translateSelection(map, vm::vec3d{1, 0, 0}));
    REQUIRE(validate() == 2);
    CHECK(view->layoutBuildCount() == initial);
  }
  REQUIRE(map.commitTransaction());
  REQUIRE(validate() == 2);
  CHECK(view->layoutBuildCount() == initial);
  map.undoCommand();
  REQUIRE(validate() == 2);
  CHECK(view->layoutBuildCount() == initial);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == bytes);
  browser.setSortOrder(MaterialSortOrder::Usage);
  REQUIRE(validate() == 2);
  const auto usage = view->layoutBuildCount();
  document->materialUsageCountsDidChangeNotifier();
  REQUIRE(validate() == 2);
  CHECK(view->layoutBuildCount() == usage + 1);
  browser.setSortOrder(MaterialSortOrder::Name);
  browser.setHideUnused(true);
  validate();
  const auto hidden = view->layoutBuildCount();
  document->materialUsageCountsDidChangeNotifier();
  validate();
  CHECK(view->layoutBuildCount() == hidden + 1);
  browser.setHideUnused(false);
  browser.setMaterialFolder("concrete");
  REQUIRE(validate() == 1);
  const auto refreshed = view->layoutBuildCount();
  document->materialCollectionsDidChangeNotifier();
  REQUIRE(validate() == 1);
  CHECK(view->layoutBuildCount() == refreshed + 1);
  CHECK(browser.acceptsMaterialName("concrete/concretefloor001a"));
  CHECK_FALSE(browser.acceptsMaterialName("nature/grassfloor001a"));
}

TEST_CASE("Source painted editing profiling opt-in", "[.][profiling][paint]")
{
  const auto* input = std::getenv("SOURCEBROOM_PROFILE_VMF");
  const auto* gamePath = std::getenv("SOURCEBROOM_PROFILE_GAME");
  if (!input || !gamePath)
  {
    SUCCEED("Opt-in paths absent");
    return;
  }
  const auto readCount = [](const char* name, const int fallback, const int maximum) {
    auto result = fallback;
    if (const auto* value = std::getenv(name))
    {
      const auto text = std::string_view{value};
      const auto [end, error] =
        std::from_chars(text.data(), text.data() + text.size(), result);
      REQUIRE(error == std::errc{});
      REQUIRE(end == text.data() + text.size());
      REQUIRE(result >= 1);
      REQUIRE(result <= maximum);
    }
    return result;
  };
  const auto samples = readCount("SOURCEBROOM_PROFILE_SAMPLES", 12, 120);
  const auto path = std::filesystem::path{input};
  const auto read = [&] {
    auto stream = std::ifstream{path, std::ios::binary};
    REQUIRE(stream);
    return std::string{std::istreambuf_iterator<char>{stream}, {}};
  };
  const auto original = read();
  // Even failure/destructor autosaves stay inside an owned temporary working copy.
  auto sandbox = fs::TestEnvironment{};
  const auto workingPath = sandbox.dir() / "paint.vmf";
  {
    auto stream = std::ofstream{workingPath, std::ios::binary};
    stream << original;
    REQUIRE(stream);
  }
  auto config = mdl::GameConfig{};
  config.name = "Source painted editing profile";
  config.fileSystemConfig.packageFormat.format = "vpk";
  config.materialConfig.root = "materials";
  config.materialConfig.extensions = {".vmt"};
  auto game = mdl::makeGameInfo(std::move(config));
  const auto previousPath = pref(game.gamePathPreference);
  auto restore = qScopeGuard([&] { setPref(game.gamePathPreference, previousPath); });
  setPref(game.gamePathPreference, std::filesystem::path{gamePath});
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  app.setResourceProfilingEnabled(true);
  const auto loadLimit = readCount("SOURCEBROOM_PROFILE_LOAD_LIMIT", 0, 64);
  if (loadLimit > 0)
  {
    REQUIRE(app.glManager().resourceManager().setLoadLimit(size_t(loadLimit)));
  }
  auto progress = SourceLoadProgress{};
  auto loaded = MapDocument::loadDocument(
    app.environmentConfig(),
    game,
    mdl::MapFormat::SourceVMF,
    vm::bbox3d{-mdl::VmfScene::PreviewWorldExtent, mdl::VmfScene::PreviewWorldExtent},
    workingPath,
    app.taskManager(),
    app.glManager().resourceManager(),
    false,
    progress.context());
  progress.finish();
  REQUIRE(loaded.is_success());
  auto document = std::move(loaded) | kdl::value();
  auto& liveDocument = *document;
  auto& map = liveDocument.map();
  REQUIRE(map.vmfScene()->serialize(map.worldNode()) == original);
  auto candidates = std::vector<mdl::Node*>{};
  auto pending = std::vector<mdl::Node*>{&map.worldNode()};
  while (!pending.empty())
  {
    auto* node = pending.back();
    pending.pop_back();
    if (auto* brush = dynamic_cast<mdl::BrushNode*>(node))
    {
      if (std::ranges::none_of(brush->brush().faces(), [](const auto& face) {
            return bool(face.sourceDisplacement());
          }))
      {
        candidates.push_back(brush);
      }
    }
    for (auto* child : node->children())
    {
      pending.push_back(child);
    }
  }
  auto selected = false;
  for (auto* node : candidates)
  {
    mdl::deselectAll(map);
    mdl::selectNodes(map, {node});
    if (mdl::translateSelection(map, vm::vec3d{1, 0, 0}))
    {
      map.undoCommand();
      selected = true;
      break;
    }
  }
  REQUIRE(selected);
  REQUIRE(map.vmfScene()->serialize(map.worldNode()) == original);
  const auto previousScheme = QGuiApplication::styleHints()->colorScheme();
  QGuiApplication::styleHints()->setColorScheme(Qt::ColorScheme::Dark);
  auto restoreScheme =
    qScopeGuard([&] { QGuiApplication::styleHints()->setColorScheme(previousScheme); });
  auto window = MapWindow{app, std::move(document)};
  window.setAttribute(Qt::WA_DeleteOnClose, false);
  auto close = qScopeGuard([&] {
    // Destruction owns/discards only the sandbox copy; do not prompt to save.
    window.hide();
  });
  auto* inspector = window.findChild<TabBook*>("Inspector_TabBook");
  REQUIRE(inspector);
  const auto* requestedInspector = std::getenv("SOURCEBROOM_PROFILE_INSPECTOR");
  const auto inspectorMode = std::string_view{
    requestedInspector                                    ? requestedInspector
    : std::getenv("SOURCEBROOM_PROFILE_ENTITY_INSPECTOR") ? "entity"
                                                          : "map"};
  REQUIRE(
    (inspectorMode == "map" || inspectorMode == "entity" || inspectorMode == "face"));
  const auto entityInspector = inspectorMode == "entity";
  inspector->switchToPage(entityInspector ? 1 : inspectorMode == "face" ? 2 : 0);
  const auto painted = std::getenv("SOURCEBROOM_PROFILE_NO_PAINT") == nullptr;
  window.resize(1100, 760);
  if (painted)
  {
    window.show();
    window.raise();
    window.activateWindow();
  }
  window.focusCameraOnSelection();
  if (painted)
  {
    QTest::qWait(3000);
  }
  auto nativeMembersVisible = false;
  for (auto* widget : window.findChildren<QWidget*>())
  {
    if (
      QString::fromLatin1(widget->metaObject()->className())
        .endsWith("NativeVisgroupEditor"))
    {
      nativeMembersVisible = widget->isVisible();
    }
  }
  if (entityInspector)
  {
    CHECK_FALSE(nativeMembersVisible);
  }
  QOpenGLWidget* view = nullptr;
  for (auto* candidate : window.findChildren<QOpenGLWidget*>())
  {
    if (
      (candidate->isVisible() || !painted)
      && QString::fromLatin1(candidate->metaObject()->className()).contains("MapView3D"))
    {
      view = candidate;
      break;
    }
  }
  REQUIRE(view);
  if (painted)
  {
    REQUIRE(view->isValid());
  }
  auto swaps = QSignalSpy{view, &QOpenGLWidget::frameSwapped};
  const auto paint = [&] {
    if (!painted)
    {
      return;
    }
    const auto previous = swaps.count();
    view->update();
    auto deadline = QElapsedTimer{};
    deadline.start();
    while (swaps.count() == previous && deadline.elapsed() < 10000)
    {
      QTest::qWait(1);
    }
    INFO(
      "owned window visible=" << window.isVisible()
                              << " minimized=" << window.isMinimized()
                              << " active=" << window.isActiveWindow()
                              << " viewport_visible=" << view->isVisible()
                              << " gl_valid=" << view->isValid() << " modal="
                              << (QApplication::activeModalWidget() != nullptr));
    REQUIRE(swaps.count() > previous);
  };
  paint();
  auto elapsed = QElapsedTimer{};
  auto edit = std::vector<double>{};
  auto undo = std::vector<double>{};
  auto editCpu = std::vector<double>{};
  for (auto step = 0; step < samples; ++step)
  {
    elapsed.start();
    REQUIRE(mdl::translateSelection(map, vm::vec3d{1, 0, 0}));
    editCpu.push_back(double(elapsed.nsecsElapsed()) / 1000000.0);
    paint();
    edit.push_back(double(elapsed.nsecsElapsed()) / 1000000.0);
    elapsed.restart();
    map.undoCommand();
    paint();
    undo.push_back(double(elapsed.nsecsElapsed()) / 1000000.0);
  }
  auto idle = std::vector<double>{};
  auto drag = std::vector<double>{};
  auto dragCpu = std::vector<double>{};
  for (auto step = 0; step < samples; ++step)
  {
    elapsed.restart();
    paint();
    idle.push_back(double(elapsed.nsecsElapsed()) / 1000000.0);
  }
  const auto* requestedTool = std::getenv("SOURCEBROOM_PROFILE_TOOL");
  const auto toolMode = std::string_view{requestedTool ? requestedTool : "nested"};
  REQUIRE((toolMode == "nested" || toolMode == "move" || toolMode == "resize"));
  auto moveTool = MoveObjectsTool{liveDocument};
  auto resizeTool = ExtrudeTool{liveDocument};
  auto inputState = InputState{0.0f, 0.0f};
  auto resizeNormal = vm::vec3d{};
  auto resizeState = ExtrudeDragState{};
  if (toolMode == "resize")
  {
    REQUIRE(map.selection().brushes.size() == 1);
    auto& brush = *map.selection().brushes.front();
    const auto face = brush.brush().findFace(vm::vec3d{0, 0, 1}).value_or(0);
    resizeNormal = brush.brush().face(face).normal();
    auto handles = std::vector<ExtrudeDragHandle>{
      ExtrudeDragHandle{mdl::BrushFaceHandle{brush, face}}};
    resizeState = ExtrudeDragState{
      handles, ExtrudeTool::getDragFaces(handles), false, vm::vec3d{0, 0, 0}};
  }
  auto transaction = false;
  auto cancel = qScopeGuard([&] {
    if (transaction)
    {
      if (toolMode == "move")
      {
        moveTool.cancelMove();
      }
      else if (toolMode == "resize")
      {
        resizeTool.cancel();
      }
      else
      {
        map.cancelTransaction();
      }
    }
  });
  if (toolMode == "move")
  {
    REQUIRE(moveTool.startMove(inputState));
  }
  else if (toolMode == "resize")
  {
    resizeTool.beginExtrude();
  }
  else
  {
    map.startTransaction("Painted drag profile", mdl::TransactionScope::LongRunning);
  }
  transaction = true;
  const auto extended = std::getenv("SOURCEBROOM_PROFILE_LONG_DRAG") != nullptr;
  const auto dragSamples =
    readCount("SOURCEBROOM_PROFILE_DRAG_SAMPLES", extended ? 401 : 12, 1200);
  const auto longDrag = extended || dragSamples > 12;
  const auto browserBuilds = [&] {
    auto builds = size_t{0};
    for (const auto* browser : window.findChildren<MaterialBrowserView*>())
    {
      builds += browser->layoutBuildCount();
    }
    return builds;
  };
  const auto initialBuilds = browserBuilds();
  for (auto step = 0; step < dragSamples; ++step)
  {
    elapsed.restart();
    // Keep the ordinary brush in the framed view during the longer control.
    const auto direction = longDrag && step % 2 ? -1.0 : 1.0;
    if (toolMode == "move")
    {
      REQUIRE(
        moveTool.move(inputState, vm::vec3d{direction, 0, 0})
        == MoveObjectsTool::MoveResult::Continue);
    }
    else if (toolMode == "resize")
    {
      const auto distance = longDrag ? 1.0 + double(step % 2) : double(step + 1);
      const auto delta = resizeNormal * distance;
      REQUIRE(resizeTool.extrude(delta, resizeState));
      REQUIRE(resizeState.totalDelta == delta);
    }
    else
    {
      REQUIRE(mdl::translateSelection(map, vm::vec3d{direction, 0, 0}));
    }
    dragCpu.push_back(double(elapsed.nsecsElapsed()) / 1000000.0);
    paint();
    drag.push_back(double(elapsed.nsecsElapsed()) / 1000000.0);
  }
  elapsed.restart();
  if (toolMode == "move")
  {
    moveTool.endMove(inputState);
  }
  else if (toolMode == "resize")
  {
    resizeTool.commit(resizeState);
  }
  else
  {
    REQUIRE(map.commitTransaction());
  }
  transaction = false;
  paint();
  const auto commit = double(elapsed.nsecsElapsed()) / 1000000.0;
  elapsed.restart();
  map.undoCommand();
  paint();
  const auto dragUndo = double(elapsed.nsecsElapsed()) / 1000000.0;
  if (painted)
  {
    const auto image = view->grabFramebuffer();
    REQUIRE_FALSE(image.isNull());
    if (const auto* output = std::getenv("SOURCEBROOM_PROFILE_FRAME"))
    {
      REQUIRE(image.save(QString::fromUtf8(output)));
    }
  }
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  CHECK(read() == original);
  std::ranges::sort(edit);
  std::ranges::sort(undo);
  std::ranges::sort(editCpu);
  std::ranges::sort(idle);
  std::ranges::sort(drag);
  std::ranges::sort(dragCpu);
  if (painted)
  {
    // Freeze only this owned test window so idle callbacks cannot acquire new
    // work from a subsequent frame. The timer still polls new demand/retirement.
    window.setUpdatesEnabled(false);
    const auto restoreUpdates = qScopeGuard([&] { window.setUpdatesEnabled(true); });
    auto& manager = app.glManager();
    REQUIRE(QTest::qWaitFor([&] {
      return !manager.resourceManager().needsProcessing()
             && !manager.vboManager().hasPendingDestruction()
             && !manager.fontManager().hasPendingDestruction();
    }, 2000));
    const auto before = app.resourceDiagnostics();
    REQUIRE(QTest::qWaitFor([&] {
      return app.resourceDiagnostics().callbacks >= before.callbacks + 3;
    }, 2000));
    CHECK(app.resourceDiagnostics().contextActivations == before.contextActivations);
    CHECK(app.resourceDiagnostics().idleCallbacks >= before.idleCallbacks + 3);

    // Pending VBO deletion alone must wake GL work even without resource demand.
    view->makeCurrent();
    auto gl = GlQt{getGlFunctions("resource idle control", view->context())};
    auto temporary = manager.vboManager().allocateVbo(gl, gl::VboType::ArrayBuffer, 16);
    manager.vboManager().destroyVbo(std::move(temporary));
    view->doneCurrent();
    REQUIRE(manager.vboManager().hasPendingDestruction());
    REQUIRE(QTest::qWaitFor([&] {
      return !manager.vboManager().hasPendingDestruction();
    }, 2000));
    CHECK(app.resourceDiagnostics().contextActivations > before.contextActivations);
    CHECK(app.resourceDiagnostics().contextFailures == 0);
  }
  const auto& resources = app.resourceDiagnostics();
  const auto ms = [](const auto duration) {
    return std::chrono::duration<double, std::milli>(duration).count();
  };
  const auto memory = app.glManager().resourceManager().snapshot();
  std::cout << "RESOURCE_CALLBACK callbacks=" << resources.callbacks
            << " idle=" << resources.idleCallbacks
            << " activations=" << resources.contextActivations
            << " failures=" << resources.contextFailures
            << " uploads=" << resources.uploads
            << " upload_bytes=" << resources.uploadBytes
            << " last_ms=" << ms(resources.lastElapsed)
            << " max_ms=" << ms(resources.maxElapsed)
            << " max_upload_ms=" << ms(resources.maxUploadElapsed)
            << " max_notify_ms=" << ms(resources.maxNotificationElapsed)
            << " max_context_ms=" << ms(resources.maxContextElapsed)
            << " max_cleanup_ms=" << ms(resources.maxCleanupElapsed)
            << " cpu_buffer_bytes=" << memory.cpuBufferBytes
            << " pending_upload_bytes=" << memory.pendingUploadBytes
            << " resident_bytes_estimate=" << memory.residentBytesEstimate
            << " unknown_payload_resources=" << memory.unknownPayloadResources
            << " admission_tracking=" << memory.loadAdmissionTracking
            << " load_limit=" << memory.loadLimit.value_or(0)
            << " active_load_leases=" << memory.activeLoadLeases
            << " peak_load_leases=" << memory.peakLoadLeases
            << " denied_load_starts=" << memory.deniedLoadStarts << '\n';
  if (loadLimit > 0)
  {
    CHECK(memory.peakLoadLeases > 0);
    CHECK(memory.peakLoadLeases <= size_t(loadLimit));
    CHECK(memory.activeLoadLeases == 0);
  }
  std::cout << "PAINTED_SOURCE painted=" << painted << " inspector=" << inspectorMode
            << " native_members_visible=" << nativeMembersVisible
            << " samples=" << edit.size() << " frame_swaps=" << swaps.count()
            << " viewport=" << view->width() << "x" << view->height()
            << " edit_cpu_median_ms=" << editCpu[editCpu.size() / 2]
            << " edit_median_ms=" << edit[edit.size() / 2]
            << " edit_max_ms=" << edit.back()
            << " undo_median_ms=" << undo[undo.size() / 2]
            << " undo_max_ms=" << undo.back()
            << " input_unchanged=1 native_undo_exact=1\n";
  std::cout << "PAINTED_DRAG tool=" << toolMode << " samples=" << drag.size()
            << " idle_median_ms=" << idle[idle.size() / 2]
            << " idle_max_ms=" << idle.back()
            << " browser_layout_builds=" << browserBuilds() - initialBuilds
            << " cpu_median_ms=" << dragCpu[dragCpu.size() / 2]
            << " cpu_max_ms=" << dragCpu.back()
            << " to_frame_median_ms=" << drag[drag.size() / 2]
            << " to_frame_max_ms=" << drag.back() << " commit_ms=" << commit
            << " undo_to_frame_ms=" << dragUndo
            << " input_unchanged=1 native_undo_exact=1\n";
}
TEST_CASE("Source installed-content frame profiling opt-in", "[.][profiling][paint]")
{
  // Times what an owner waits for with real content: load, window, first 3D frame,
  // texture streaming, steady frames and the material browser. Works under the
  // offscreen QPA (no window on the desktop) by rendering with grabFramebuffer().
  const auto* input = std::getenv("SOURCEBROOM_PROFILE_VMF");
  const auto* gamePath = std::getenv("SOURCEBROOM_PROFILE_GAME");
  if (!input || !gamePath)
  {
    SUCCEED("Opt-in paths absent");
    return;
  }
  using Clock = std::chrono::steady_clock;
  const auto ms = [](const auto duration) {
    return std::chrono::duration<double, std::milli>(duration).count();
  };
  const auto summary = [](std::vector<double> values) {
    std::ranges::sort(values);
    const auto at = [&](const double q) {
      return values.empty()
               ? 0.0
               : values[std::min(values.size() - 1, size_t(q * double(values.size())))];
    };
    return "n=" + std::to_string(values.size()) + " p50=" + std::to_string(at(0.5))
           + " p95=" + std::to_string(at(0.95))
           + " max=" + std::to_string(values.empty() ? 0.0 : values.back());
  };

  const auto path = std::filesystem::path{input};
  auto sandbox = fs::TestEnvironment{};
  const auto workingPath = sandbox.dir() / "profile.vmf";
  std::filesystem::copy_file(path, workingPath);

  auto config = mdl::GameConfig{};
  config.name = "Source installed-content frame profile";
  config.fileSystemConfig.packageFormat.format = "vpk";
  config.materialConfig.root = "materials";
  config.materialConfig.extensions = {".vmt"};
  auto game = mdl::makeGameInfo(std::move(config));
  const auto previousPath = pref(game.gamePathPreference);
  auto restore = qScopeGuard([&] { setPref(game.gamePathPreference, previousPath); });
  setPref(game.gamePathPreference, std::filesystem::path{gamePath});

  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto& resources = app.glManager().resourceManager();

  auto start = Clock::now();
  auto progress = SourceLoadProgress{};
  // Process CPU (all threads) beside wall time separates CPU work from waiting.
  const auto cpuStart = std::clock();
  const auto cpuMs = [&] {
    return 1000.0 * double(std::clock() - cpuStart) / double(CLOCKS_PER_SEC);
  };
  auto stages = std::vector<std::tuple<std::string, double, double>>{};
  QObject::connect(
    &progress, &SourceLoadProgress::stageStarted, &progress, [&](const QString& label) {
      stages.emplace_back(label.toStdString(), ms(Clock::now() - start), cpuMs());
    });
  auto loaded = MapDocument::loadDocument(
    app.environmentConfig(),
    game,
    mdl::MapFormat::SourceVMF,
    vm::bbox3d{-mdl::VmfScene::PreviewWorldExtent, mdl::VmfScene::PreviewWorldExtent},
    workingPath,
    app.taskManager(),
    resources,
    false,
    progress.context());
  progress.finish();
  REQUIRE(loaded.is_success());
  const auto loadMs = ms(Clock::now() - start);
  stages.emplace_back("(loaded)", loadMs, cpuMs());
  const auto materialCount = (*loaded.value()).map().materialManager().materials().size();

  start = Clock::now();
  auto window = MapWindow{app, std::move(loaded) | kdl::value()};
  window.setAttribute(Qt::WA_DeleteOnClose, false);
  auto close = qScopeGuard([&] { window.hide(); });
  window.resize(1600, 900);
  window.show();
  QCoreApplication::processEvents();
  const auto windowMs = ms(Clock::now() - start);
  {
    // Frame the whole map, as an owner would see it after zooming out.
    auto& map = window.document().map();
    mdl::selectAllNodes(map);
    window.focusCameraOnSelection();
    mdl::deselectAll(map);
  }

  QOpenGLWidget* view = nullptr;
  for (auto* candidate : window.findChildren<QOpenGLWidget*>())
  {
    if (QString::fromLatin1(candidate->metaObject()->className()).contains("MapView3D"))
    {
      view = candidate;
      break;
    }
  }
  REQUIRE(view);
  const auto frame = [&] {
    const auto frameStart = Clock::now();
    const auto image = view->grabFramebuffer();
    REQUIRE_FALSE(image.isNull());
    return ms(Clock::now() - frameStart);
  };

  const auto firstFrameMs = frame();
  auto renderer = std::string{"unknown"};
  if (view->context())
  {
    view->makeCurrent();
    auto gl = GlQt{getGlFunctions("profile renderer", view->context())};
    if (const auto* name = gl.getString(GL_RENDERER))
    {
      renderer = reinterpret_cast<const char*>(name);
    }
    view->doneCurrent();
  }

  // Stream textures the way the event loop does, painting between batches.
  auto streaming = std::vector<double>{};
  auto pumps = std::vector<double>{};
  start = Clock::now();
  while (resources.needsProcessing() && ms(Clock::now() - start) < 60000)
  {
    const auto pumpStart = Clock::now();
    QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
    pumps.push_back(ms(Clock::now() - pumpStart));
    streaming.push_back(frame());
  }
  const auto settleMs = ms(Clock::now() - start);
  const auto settled = !resources.needsProcessing();

  auto steady = std::vector<double>{};
  for (auto i = 0; i < 60; ++i)
  {
    steady.push_back(frame());
  }
  if (const auto* output = std::getenv("SOURCEBROOM_PROFILE_FRAME"))
  {
    REQUIRE(view->grabFramebuffer().save(QString::fromUtf8(output)));
  }
  auto idle = std::vector<double>{};
  for (auto i = 0; i < 200; ++i)
  {
    const auto idleStart = Clock::now();
    QCoreApplication::processEvents(QEventLoop::AllEvents, 1);
    idle.push_back(ms(Clock::now() - idleStart));
  }

  // The material browser lives in the Face inspector.
  auto* inspector = window.findChild<TabBook*>("Inspector_TabBook");
  REQUIRE(inspector);
  inspector->switchToPage(2);
  QCoreApplication::processEvents();
  auto browserFirstMs = 0.0;
  auto browserSteady = std::vector<double>{};
  auto browserBuilds = size_t{0};
  for (auto* browser : window.findChildren<MaterialBrowserView*>())
  {
    if (!browser->isVisible())
    {
      continue;
    }
    const auto before = browser->layoutBuildCount();
    browser->invalidate();
    const auto browserStart = Clock::now();
    REQUIRE_FALSE(browser->grabFramebuffer().isNull());
    browserFirstMs = ms(Clock::now() - browserStart);
    for (auto i = 0; i < 30; ++i)
    {
      const auto paintStart = Clock::now();
      REQUIRE_FALSE(browser->grabFramebuffer().isNull());
      browserSteady.push_back(ms(Clock::now() - paintStart));
    }
    browserBuilds = browser->layoutBuildCount() - before;
    break;
  }

  // What the picker lists by default, and a folder Valve shipped full of broken
  // materials (CS:S cs_havana): its tiles drop out as their previews fail, quietly.
  auto listing = std::string{"(no visible browser)"};
  for (auto* materialBrowser : window.findChildren<MaterialBrowser*>())
  {
    auto* browserView = materialBrowser->findChild<MaterialBrowserView*>();
    if (!browserView || !browserView->isVisible())
    {
      continue;
    }
    const auto pump = [&] {
      auto stable = 0;
      auto last = browserView->listedMaterialCount();
      const auto pumpStart = Clock::now();
      while (stable < 20 && ms(Clock::now() - pumpStart) < 20000)
      {
        REQUIRE_FALSE(browserView->grabFramebuffer().isNull());
        QTest::qWait(10);
        const auto now = browserView->listedMaterialCount();
        stable = now == last && !resources.needsProcessing() ? stable + 1 : 0;
        last = now;
      }
    };
    pump();
    const auto listedByDefault = browserView->listedMaterialCount();
    const auto catalogue = browserView->catalogueMaterialCount();
    if (const auto* output = std::getenv("SOURCEBROOM_PROFILE_BROWSER_FRAME"))
    {
      REQUIRE(browserView->grabFramebuffer().save(QString::fromUtf8(output)));
    }
    const auto* filter = std::getenv("SOURCEBROOM_PROFILE_BROWSER_FILTER");
    materialBrowser->setFilterText(filter ? filter : "cs_havana");
    const auto builds = browserView->layoutBuildCount();
    REQUIRE_FALSE(browserView->grabFramebuffer().isNull());
    const auto matched = browserView->listedMaterialCount();
    const auto filterStart = Clock::now();
    pump();
    const auto filterMs = ms(Clock::now() - filterStart);
    auto consoleLines = size_t{0};
    auto consoleTextureLines = size_t{0};
    for (auto* edit : window.findChildren<QTextEdit*>())
    {
      const auto text = edit->toPlainText();
      consoleLines += size_t(text.count('\n'));
      consoleTextureLines += size_t(text.count("Could not load texture"));
    }
    listing =
      "listed=" + std::to_string(listedByDefault) + " of " + std::to_string(catalogue)
      + " filter_matched=" + std::to_string(matched)
      + " filter_listed_after=" + std::to_string(browserView->listedMaterialCount())
      + " filter_relayouts=" + std::to_string(browserView->layoutBuildCount() - builds)
      + " filter_ms=" + std::to_string(filterMs)
      + " console_lines=" + std::to_string(consoleLines)
      + " console_texture_errors=" + std::to_string(consoleTextureLines);
    materialBrowser->setFilterText("");
    QCoreApplication::processEvents();
    break;
  }

  // One nudge and its undo of a world brush, with the event turn that refreshes
  // the inspector, on the Map page (visgroup editor visible) and the Face page.
  const auto editTimes = [&](const int page) {
    inspector->switchToPage(page);
    QCoreApplication::processEvents();
    auto& map = window.document().map();
    auto* brush = static_cast<mdl::BrushNode*>(nullptr);
    for (auto* child : map.worldNode().defaultLayer()->children())
    {
      if ((brush = dynamic_cast<mdl::BrushNode*>(child)))
      {
        break;
      }
    }
    REQUIRE(brush);
    mdl::selectNodes(map, {brush});
    QCoreApplication::processEvents();
    auto times = std::vector<double>{};
    for (auto i = 0; i < 10; ++i)
    {
      auto editStart = Clock::now();
      REQUIRE(mdl::translateSelection(map, vm::vec3d{16, 0, 0}));
      QCoreApplication::processEvents();
      times.push_back(ms(Clock::now() - editStart));
      editStart = Clock::now();
      map.undoCommand();
      QCoreApplication::processEvents();
      times.push_back(ms(Clock::now() - editStart));
    }
    mdl::deselectAll(map);
    QCoreApplication::processEvents();
    return times;
  };
  const auto mapPageEdits = editTimes(0);
  const auto facePageEdits = editTimes(2);
  // The collapsed visgroup panel inspects members when first opened, then after
  // each edit while it stays open.
  auto* visgroups =
    window.findChild<CollapsibleTitledPanel*>("sourceMapVisgroupsSection");
  REQUIRE(visgroups);
  inspector->switchToPage(0);
  QCoreApplication::processEvents();
  const auto openStart = Clock::now();
  visgroups->setExpanded(true);
  QCoreApplication::processEvents();
  const auto visgroupsOpenMs = ms(Clock::now() - openStart);
  const auto openPanelEdits = editTimes(0);
  visgroups->setExpanded(false);

  for (const auto& [label, at, cpu] : stages)
  {
    std::cout << "REAL_CONTENT stage_at_ms=" << at << " cpu_ms=" << cpu << " \"" << label
              << "\"\n";
  }
  std::cout << "REAL_CONTENT renderer=\"" << renderer
            << "\" qpa=" << QGuiApplication::platformName().toStdString()
            << " materials=" << materialCount
            << " resources=" << resources.resources().size() << "\n"
            << "REAL_CONTENT load_ms=" << loadMs << " window_ms=" << windowMs
            << " first_frame_ms=" << firstFrameMs << " settle_ms=" << settleMs
            << " settled=" << settled << "\n"
            << "REAL_CONTENT streaming_frames " << summary(streaming) << "\n"
            << "REAL_CONTENT streaming_event_pumps " << summary(pumps) << "\n"
            << "REAL_CONTENT steady_frames " << summary(steady) << "\n"
            << "REAL_CONTENT idle_event_pumps " << summary(idle) << "\n"
            << "REAL_CONTENT browser_first_ms=" << browserFirstMs
            << " browser_layout_builds=" << browserBuilds << " browser_frames "
            << summary(browserSteady) << "\n"
            << "REAL_CONTENT browser_listing " << listing << "\n"
            << "REAL_CONTENT title \"" << window.windowTitle().toStdString() << "\"\n"
            << "REAL_CONTENT map_page_edits " << summary(mapPageEdits) << "\n"
            << "REAL_CONTENT face_page_edits " << summary(facePageEdits) << "\n"
            << "REAL_CONTENT visgroups_open_ms=" << visgroupsOpenMs
            << " open_panel_edits " << summary(openPanelEdits) << "\n";
}

} // namespace tb::ui

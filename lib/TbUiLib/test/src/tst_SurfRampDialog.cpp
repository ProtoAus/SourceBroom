#include <QAbstractButton>
#include <QAbstractSpinBox>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QSignalSpy>
#include <QSlider>
#include <QTest>
#include <QtCore/qscopeguard.h>

#include "fs/TestEnvironment.h"
#include "gl/GlManager.h"
#include "mdl/BrushBuilder.h"
#include "mdl/BrushFaceHandle.h"
#include "mdl/BrushNode.h"
#include "mdl/CommandProcessor.h"
#include "mdl/GameConfigFixture.h"
#include "mdl/GameInfo.h"
#include "mdl/LayerNode.h"
#include "mdl/Map.h"
#include "mdl/Map_Nodes.h"
#include "mdl/Map_Selection.h"
#include "mdl/SourceDisplacementFixture.h"
#include "mdl/VmfScene.h"
#include "mdl/WorldNode.h"
#include "ui/ActionContext.h"
#include "ui/AppController.h"
#include "ui/AppControllerFixture.h"
#include "ui/MapDocument.h"
#include "ui/MapView3D.h"
#include "ui/MapViewToolBox.h"
#include "ui/MapWindow.h"
#include "ui/SurfRampDialog.h"
#include "ui/SurfRampTool.h"

#include <cstdlib>
#include <string>

#include <catch2/catch_test_macros.hpp>

namespace tb::ui
{
TEST_CASE("SurfRampDialog pieces preview resume build and reload")
{
  auto env = fs::TestEnvironment{};
  const auto original = mdl::test::displacementCreationFixture();
  env.createFile("ramp.vmf", original);
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto loaded = MapDocument::loadDocument(
    app.environmentConfig(),
    mdl::QuakeGameInfo,
    mdl::MapFormat::SourceVMF,
    vm::bbox3d{8192},
    env.dir() / "ramp.vmf",
    app.taskManager(),
    app.glManager().resourceManager());
  REQUIRE(loaded.is_success());
  auto owned = std::move(loaded).value();
  auto* document = owned.get();
  auto window = MapWindow{app, std::move(owned)};
  window.setAttribute(Qt::WA_DeleteOnClose, false);
  const auto* native = std::getenv("SOURCEBROOM_SURF_RAMP_NATIVE_CONTROL");
  window.setAttribute(Qt::WA_DontShowOnScreen, !native);
  window.resize(1600, 900);
  window.show();
  auto cleanup = qScopeGuard([&] {
    window.toolBox().deactivateCurrentTool();
    auto& current = document->map();
    if (current.commandProcessor().isTransactionActive())
    {
      current.cancelTransaction();
    }
    for (auto i = 0; i < 100 && current.canUndoCommand(); ++i)
    {
      current.undoCommand();
    }
    window.close();
  });
  const auto bytes = [&] {
    return document->map().vmfScene()->serialize(document->map().worldNode());
  };
  CHECK_FALSE(window.canBuildSurfRamp());
  auto& map = document->map();
  auto* seed =
    dynamic_cast<mdl::BrushNode*>(map.worldNode().defaultLayer()->children().front());
  REQUIRE(seed);
  mdl::selectBrushFaces(
    map, {mdl::BrushFaceHandle{*seed, *seed->brush().findFace(vm::vec3d{1, 0, 0})}});
  REQUIRE(window.canBuildSurfRamp());
  QAction* action = nullptr;
  QAction* pinstripe = nullptr;
  QAction* noTool = nullptr;
  for (auto* menu : window.findChildren<QMenu*>())
  {
    for (auto* candidate : menu->actions())
    {
      if (candidate->text() == "Surf Ramp Builder...")
      {
        action = candidate;
      }
      if (candidate->text() == "Pinstripe Selected Faces")
      {
        pinstripe = candidate;
      }
      if (candidate->text() == "Deactivate Current Tool")
      {
        noTool = candidate;
      }
    }
  }
  REQUIRE(action);
  REQUIRE(pinstripe);
  REQUIRE(noTool);
  REQUIRE(QTest::qWaitFor([&] { return action->isEnabled(); }));
  action->trigger();
  auto* dialog = window.findChild<SurfRampDialog*>();
  REQUIRE(dialog);
  window.showSurfRampBuilder();
  CHECK(window.findChildren<SurfRampDialog*>().size() == 1);
  CHECK(window.toolBox().surfRampToolActive());
  CHECK(window.toolBox().anyModalToolActive());
  REQUIRE(QTest::qWaitFor([&] { return !noTool->isChecked(); }));
  const auto button = [&](const char* name) {
    auto* p = dialog->findChild<QAbstractButton*>(name);
    REQUIRE(p);
    return p;
  };
  const auto slider = [&](const char* name) {
    auto* p = dialog->findChild<QSlider*>(name);
    REQUIRE(p);
    return p;
  };
  const auto& tool = window.toolBox().surfRampTool();
  const auto settle = [] { QCoreApplication::processEvents(); };
  // There is nothing to type.
  CHECK(dialog->findChildren<QAbstractSpinBox*>().empty());
  CHECK(dialog->findChildren<QLineEdit*>().empty());
  auto* build = button("surfRampBuild");
  auto* add = button("surfRampNext");
  auto* remove = button("surfRampBack");
  CHECK(build->isEnabled());
  CHECK_FALSE(remove->isEnabled());
  CHECK(button("surfRampTurn0")->isChecked());
  CHECK(button("surfRampSize1024")->isChecked());

  // Every button does what it shows, and no text moves the window.
  const auto size = dialog->size();
  for (const auto turn : {2, 1, 0, -1, -2})
  {
    CAPTURE(turn);
    auto* choice = button(("surfRampTurn" + std::to_string(turn)).c_str());
    choice->click();
    settle();
    CHECK(tool.plan().pieces.back().turn == turn);
    CHECK(choice->isChecked());
    CHECK(dialog->size() == size);
  }
  for (const auto length : {256, 512, 1024, 2048, 4096})
  {
    CAPTURE(length);
    auto* choice = button(("surfRampSize" + std::to_string(length)).c_str());
    choice->click();
    settle();
    CHECK(tool.plan().pieces.back().size == length);
    CHECK(choice->isChecked());
    CHECK(dialog->size() == size);
  }
  for (const auto* name : {"surfRampSlope", "surfRampBank"})
  {
    auto* levels = slider(name);
    for (int level = levels->minimum(); level <= levels->maximum(); ++level)
    {
      CAPTURE(name, level, tool.error());
      levels->setValue(level);
      settle();
      CHECK(dialog->size() == size);
    }
    levels->setValue(0);
  }

  button("surfRampTurn1")->click();
  button("surfRampSize512")->click();
  slider("surfRampSlope")->setValue(-2);
  slider("surfRampBank")->setValue(1);
  settle();
  CHECK(tool.plan().pieces == std::vector<mdl::SurfRampPiece>{{512, 1, -2, 1}});
  CHECK(dialog->findChild<QLabel*>("surfRampSlopeText")->text() == "Down 14°");
  CHECK(dialog->findChild<QLabel*>("surfRampBankText")->text() == "Right 15°");
  CHECK(build->isEnabled());
  CHECK(bytes() == original);
  CHECK_FALSE(map.commandProcessor().isTransactionActive());

  // The next piece goes on like the last, but straight ahead.
  add->click();
  settle();
  CHECK(
    tool.plan().pieces
    == std::vector<mdl::SurfRampPiece>{{512, 1, -2, 1}, {512, 0, -2, 1}});
  CHECK(button("surfRampTurn0")->isChecked());
  CHECK(remove->isEnabled());
  remove->click();
  settle();
  CHECK(tool.plan().pieces == std::vector<mdl::SurfRampPiece>{{512, 1, -2, 1}});
  CHECK(button("surfRampTurn1")->isChecked());
  CHECK_FALSE(remove->isEnabled());
  CHECK(bytes() == original);

  auto* view = window.findChild<MapView3D*>();
  REQUIRE(view);
  CHECK((view->actionContext() & ActionContext::SurfRampTool) != 0);
  CHECK((view->actionContext() & ActionContext::NoTool) == 0);
  CHECK_FALSE(actionContextMatches(
    view->actionContext(),
    ActionContext::View3D | ActionContext::NoTool | ActionContext::SelectionOwnedByTool));
  // Keep the retiring QObject alive to model delayed DeferredDelete delivery.
  // Neither its queued updates nor its queued rejection may affect a new popup.
  dialog->setAttribute(Qt::WA_DeleteOnClose, false);
  auto* wire = dialog->findChild<QCheckBox*>("surfRampWireframe");
  REQUIRE(wire);
  wire->setChecked(false);
  CHECK_FALSE(tool.wireframe());
  const auto left = tool.plan();
  auto* retired = dialog;
  dialog->reject();
  REQUIRE_FALSE(window.toolBox().surfRampToolActive());
  // Go on although the end face is not selected anymore.
  mdl::deselectAll(map);
  REQUIRE(window.canBuildSurfRamp());
  window.showSurfRampBuilder(); // Reopen before the old QObject is destroyed.
  REQUIRE(window.toolBox().surfRampToolActive());
  QTest::qWait(110);
  CHECK(window.toolBox().surfRampToolActive());
  delete retired;
  dialog = window.findChild<SurfRampDialog*>();
  REQUIRE(dialog);
  CHECK(tool.plan() == left);
  CHECK(button("surfRampTurn1")->isChecked());
  CHECK(button("surfRampSize512")->isChecked());
  CHECK(slider("surfRampSlope")->value() == -2);
  CHECK(slider("surfRampBank")->value() == 1);
  wire = dialog->findChild<QCheckBox*>("surfRampWireframe");
  REQUIRE(wire);
  CHECK_FALSE(wire->isChecked());
  wire->setChecked(true);
  CHECK(tool.wireframe());
  CHECK(window.findChildren<SurfRampDialog*>().size() == 1);
  CHECK(bytes() == original);

  // Something else changes the map while the builder is open.
  build = button("surfRampBuild");
  auto* resume = button("surfRampContinue");
  CHECK_FALSE(resume->isVisible());
  mdl::deselectAll(map);
  REQUIRE(QTest::qWaitFor([&] { return resume->isVisible(); }));
  CHECK_FALSE(build->isEnabled());
  settle();
  CHECK(dialog->size() == size);
  resume->click();
  REQUIRE(QTest::qWaitFor([&] { return build->isEnabled(); }));
  CHECK_FALSE(resume->isVisible());
  CHECK(tool.plan() == left);

  button("surfRampStartOver")->click();
  settle();
  CHECK(tool.plan().pieces == std::vector<mdl::SurfRampPiece>{{}});
  CHECK(slider("surfRampSlope")->value() == 0);

  auto* keep = dialog->findChild<QCheckBox*>("surfRampKeepMaterials");
  auto* follow = dialog->findChild<QCheckBox*>("surfRampPinstripe");
  REQUIRE(keep);
  REQUIRE(follow);
  CHECK(keep->isChecked());
  CHECK_FALSE(button("surfRampMaterial")->isEnabled());
  CHECK_FALSE(follow->isChecked());
  follow->click();
  CHECK(tool.plan().options.pinstripe);
  button("surfRampTurn-1")->click();
  button("surfRampNext")->click();
  slider("surfRampSlope")->setValue(1);
  settle();
  REQUIRE(build->isEnabled());
  if (const auto* capture = std::getenv("SOURCEBROOM_SURF_RAMP_DIALOG_CAPTURE"))
  {
    // Pure QWidget capture also works offscreen, without opening a GPU window.
    REQUIRE(dialog->grab().save(QString::fromLocal8Bit(capture)));
  }
  if (native)
  {
    REQUIRE(QTest::qWaitForWindowExposed(&window));
    dialog->move(window.mapToGlobal(QPoint{window.width() - dialog->width() - 10, 30}));
    static_cast<MapView*>(view)->moveCameraToPosition(
      vm::vec3f{1000, -700, 700}, false, vm::vec3f{-650, 1000, -600});
    auto swaps = QSignalSpy{view, &QOpenGLWidget::frameSwapped};
    view->update();
    REQUIRE(QTest::qWaitFor([&] { return !swaps.empty(); }));
    const auto prefix = QString::fromLocal8Bit(native);
    REQUIRE(view->grabFramebuffer().save(prefix + "-preview.png"));
    REQUIRE(dialog->grab().save(prefix + "-dialog.png"));
  }
  build->click();
  REQUIRE(QTest::qWaitFor([&] { return !window.toolBox().surfRampToolActive(); }));
  const auto built = bytes();
  CHECK(built != original);
  CHECK_FALSE(map.commandProcessor().isTransactionActive());
  map.undoCommand();
  CHECK(bytes() == original);
  map.redoCommand();
  CHECK(bytes() == built);
  map.undoCommand();
  QApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
  window.showSurfRampBuilder();
  dialog = window.findChild<SurfRampDialog*>();
  REQUIRE(dialog);
  CHECK(tool.plan().pieces.size() == 2); // Building was undone, so go on with it.
  button("surfRampTurn2")->click();      // Leave a queued update across retirement.
  REQUIRE(document
            ->load(
              app.environmentConfig(),
              mdl::QuakeGameInfo,
              mdl::MapFormat::SourceVMF,
              vm::bbox3d{8192},
              env.dir() / "ramp.vmf")
            .is_success());
  QApplication::processEvents();
  CHECK_FALSE(window.toolBox().surfRampToolActive());
  CHECK_FALSE(window.canBuildSurfRamp()); // The pieces belonged to the old document.
  CHECK(bytes() == original);

  // Two adjoining end faces share the same controls and build one straight brush.
  QApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
  auto& current = document->map();
  auto& layer = *current.worldNode().defaultLayer();
  auto& first = *static_cast<mdl::BrushNode*>(layer.children().front());
  const auto builder =
    mdl::BrushBuilder{mdl::MapFormat::SourceVMF, current.worldBounds()};
  auto box = builder.createCuboid(vm::bbox3d{{0, 64, 0}, {64, 128, 64}}, "dev/second");
  REQUIRE(box.is_success());
  auto* second = new mdl::BrushNode{std::move(box).value()};
  REQUIRE(mdl::addNodes(current, {{&layer, {second}}}).size() == 1);
  const auto end = [](mdl::BrushNode& node) {
    return mdl::BrushFaceHandle{node, *node.brush().findFace(vm::vec3d{1, 0, 0})};
  };
  mdl::selectBrushFaces(current, {end(first), end(*second)});
  REQUIRE(window.canBuildSurfRamp());
  window.showSurfRampBuilder();
  dialog = window.findChild<SurfRampDialog*>();
  REQUIRE(dialog);
  CHECK(dialog->findChild<QLabel*>("surfRampTitle")->text().contains("2 end faces"));
  REQUIRE(button("surfRampBuild")->isEnabled());
  button("surfRampBuild")->click();
  REQUIRE(QTest::qWaitFor([&] { return !window.toolBox().surfRampToolActive(); }));
  CHECK(layer.children().size() == 3);
}
} // namespace tb::ui

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QSignalSpy>
#include <QTest>
#include <QtCore/qscopeguard.h>

#include "fs/TestEnvironment.h"
#include "gl/GlManager.h"
#include "mdl/BrushFaceHandle.h"
#include "mdl/BrushNode.h"
#include "mdl/CommandProcessor.h"
#include "mdl/GameConfigFixture.h"
#include "mdl/GameInfo.h"
#include "mdl/LayerNode.h"
#include "mdl/Map.h"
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

#include <catch2/catch_test_macros.hpp>

namespace tb::ui
{
TEST_CASE("SurfRampDialog native profile route preview back build and reload")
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
  const auto spin = [&](const char* name) {
    auto* p = dialog->findChild<QDoubleSpinBox*>(name);
    REQUIRE(p);
    return p;
  };
  const auto button = [&](const char* name) {
    auto* p = dialog->findChild<QPushButton*>(name);
    REQUIRE(p);
    return p;
  };
  auto* build = button("surfRampBuild");
  auto* next = button("surfRampNext");
  auto* back = button("surfRampBack");
  auto* integer = dialog->findChild<QCheckBox*>("surfRampInteger");
  REQUIRE(integer);
  integer->setChecked(true);
  REQUIRE(QTest::qWaitFor([&] { return build->isEnabled(); }));
  CHECK_FALSE(next->visibleRegion().isEmpty());
  CHECK_FALSE(back->visibleRegion().isEmpty());
  integer->setChecked(false);
  spin("surfRampAngleStep")->setValue(22.5);
  button("surfRampLeft")->click();
  button("surfRampBankRight")->click();
  CHECK(spin("surfRampYaw")->value() == 22.5);
  CHECK(spin("surfRampBank")->value() == 22.5);
  REQUIRE(QTest::qWaitFor([&] { return build->isEnabled(); }));
  CHECK(bytes() == original);
  CHECK_FALSE(map.commandProcessor().isTransactionActive());
  next->click();
  REQUIRE(QTest::qWaitFor([&] { return build->isEnabled() && back->isEnabled(); }));
  CHECK(bytes() == original);
  back->click();
  CHECK(spin("surfRampYaw")->value() == 22.5);
  CHECK(spin("surfRampBank")->value() == 22.5);
  spin("surfRampYaw")->setValue(135);
  spin("surfRampLength")->setValue(1024);
  spin("surfRampBank")->setValue(0);
  REQUIRE(QTest::qWaitFor([&] { return build->isEnabled(); }));
  CHECK(bytes() == original);
  auto* view = window.findChild<MapView3D*>();
  REQUIRE(view);
  CHECK((view->actionContext() & ActionContext::SurfRampTool) != 0);
  CHECK((view->actionContext() & ActionContext::NoTool) == 0);
  CHECK_FALSE(actionContextMatches(
    view->actionContext(),
    ActionContext::View3D | ActionContext::NoTool | ActionContext::SelectionOwnedByTool));
  // Keep the retiring QObject alive to model delayed DeferredDelete delivery.
  // Neither its queued rebuild nor its queued rejection may affect a new popup.
  dialog->setAttribute(Qt::WA_DeleteOnClose, false);
  auto* wire = dialog->findChild<QCheckBox*>("surfRampWireframe");
  REQUIRE(wire);
  wire->setChecked(false);
  CHECK_FALSE(window.toolBox().surfRampTool().wireframe());
  spin("surfRampYaw")->setValue(-90); // Leave the old preview timer pending.
  auto* retired = dialog;
  dialog->reject();
  REQUIRE_FALSE(window.toolBox().surfRampToolActive());
  window.showSurfRampBuilder(); // Reopen before the old QObject is destroyed.
  REQUIRE(window.toolBox().surfRampToolActive());
  QTest::qWait(110);
  CHECK(window.toolBox().surfRampToolActive());
  delete retired;
  dialog = window.findChild<SurfRampDialog*>();
  REQUIRE(dialog);
  CHECK(spin("surfRampYaw")->value() == 0);
  wire = dialog->findChild<QCheckBox*>("surfRampWireframe");
  REQUIRE(wire);
  CHECK_FALSE(wire->isChecked());
  CHECK_FALSE(window.toolBox().surfRampTool().wireframe());
  wire->setChecked(true);
  CHECK(window.findChildren<SurfRampDialog*>().size() == 1);
  CHECK(bytes() == original);
  build = button("surfRampBuild");
  auto* keep = dialog->findChild<QCheckBox*>("surfRampKeepMaterials");
  auto* follow = dialog->findChild<QCheckBox*>("surfRampPinstripe");
  REQUIRE(keep);
  REQUIRE(follow);
  CHECK(keep->isChecked());
  CHECK_FALSE(follow->isChecked());
  follow->click();
  spin("surfRampYaw")->setValue(90);
  spin("surfRampLength")->setValue(1024);
  REQUIRE(QTest::qWaitFor([&] { return build->isEnabled(); }));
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
  spin("surfRampYaw")->setValue(45); // Leave a queued rebuild across retirement.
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
  CHECK(bytes() == original);
}
} // namespace tb::ui

/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <QAbstractButton>
#include <QAbstractItemView>
#include <QCheckBox>
#include <QComboBox>
#include <QImage>
#include <QLineEdit>
#include <QMouseEvent>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTest>
#include <QToolButton>

#include "base/PreferenceManager.h"
#include "fs/TestEnvironment.h"
#include "gl/GlManager.h"
#include "mdl/BrushFace.h"
#include "mdl/BrushFaceHandle.h"
#include "mdl/BrushNode.h"
#include "mdl/CommandProcessor.h"
#include "mdl/GameConfigFixture.h"
#include "mdl/LayerNode.h"
#include "mdl/Map.h"
#include "mdl/Map_Selection.h"
#include "mdl/SourceDisplacementFixture.h"
#include "mdl/VmfScene.h"
#include "mdl/WorldNode.h"
#include "prefs/Preferences.h"
#include "ui/AppController.h"
#include "ui/AppControllerFixture.h"
#include "ui/MapDocument.h"
#include "ui/MapView.h"
#include "ui/MapView3D.h"
#include "ui/MapWindow.h"
#include "ui/SourceDisplacementPaintBar.h"
#include "ui/ViewEditor.h"

#include <cstdlib>
#include <fstream>

#include <catch2/catch_test_macros.hpp>

namespace tb::ui
{
TEST_CASE("Source lightmap controls apply selection scales and native viewport wand")
{
  auto env = fs::TestEnvironment{};
  const auto original = mdl::test::displacementCreationFixture();
  const auto path = env.dir() / "lightmap.vmf";
  {
    auto stream = std::ofstream{path, std::ios::binary};
    stream << original;
    REQUIRE(stream.good());
  }
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto loaded = MapDocument::loadDocument(
    app.environmentConfig(),
    mdl::QuakeGameInfo,
    mdl::MapFormat::SourceVMF,
    vm::bbox3d{8192},
    path,
    app.taskManager(),
    app.glManager().resourceManager());
  REQUIRE(loaded.is_success());
  auto owned = std::move(loaded).value();
  auto* doc = owned.get();
  auto window = MapWindow{app, std::move(owned)};
  window.setAttribute(Qt::WA_DeleteOnClose, false);
  const auto* native = std::getenv("SOURCEBROOM_LIGHTMAP_NATIVE_CONTROL");
  window.setAttribute(Qt::WA_DontShowOnScreen, native == nullptr);
  window.resize(1600, 900);
  window.show();
  const auto close = qScopeGuard([&] {
    doc->setLightmapPainterActive(false);
    auto& cleanup = doc->map();
    if (cleanup.commandProcessor().isTransactionActive())
    {
      cleanup.cancelTransaction();
    }
    for (auto i = 0; i < 100 && cleanup.canUndoCommand(); ++i)
    {
      cleanup.undoCommand();
    }
    window.close();
  });
  auto& map = doc->map();
  auto* node =
    static_cast<mdl::BrushNode*>(map.worldNode().defaultLayer()->children().front());
  const auto top = node->brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(top);
  const auto side = (*top + 1) % node->brush().faceCount();
  auto* scale = window.findChild<QComboBox*>("sourceLightmapScale");
  auto* wand = window.findChild<QToolButton*>("sourceLightmapPainter");
  auto* options = window.findChild<QWidget*>("viewOptionsControl");

  REQUIRE(scale);
  REQUIRE(wand);
  REQUIRE(options);
  REQUIRE(window.findChild<QCheckBox*>("showSourceLightmapScale"));
  REQUIRE(QTest::qWaitFor([&] { return scale->isEnabled(); }));
  CHECK(wand->mapTo(&window, QPoint{}).x() < scale->mapTo(&window, QPoint{}).x());
  CHECK(scale->mapTo(&window, QPoint{}).x() < options->mapTo(&window, QPoint{}).x());
  CHECK(map.modificationCount() == 0);
  const auto previousGrid = pref(Preferences::ShowSourceLightmapScale);
  const auto restore =
    qScopeGuard([&] { setPref(Preferences::ShowSourceLightmapScale, previousGrid); });
  const auto toggleDensity = [&] {
    // Entity-definition loading rebuilds ViewEditor's children asynchronously.
    QApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    auto* density = options->findChild<QCheckBox*>("showSourceLightmapScale");
    REQUIRE(density);
    REQUIRE(density->isEnabled());
    CHECK(density->isChecked() == pref(Preferences::ShowSourceLightmapScale));
    density->click();
  };
  toggleDensity();
  CHECK(pref(Preferences::ShowSourceLightmapScale) == !previousGrid);
  CHECK(map.modificationCount() == 0);
  toggleDensity();
  CHECK(pref(Preferences::ShowSourceLightmapScale) == previousGrid);
  mdl::selectBrushFaces(map, {{*node, *top}, {*node, side}});
  REQUIRE(
    QTest::qWaitFor([&] { return scale->isEnabled() && scale->currentText() == "16"; }));
  const auto choose = [&](const int value) {
    REQUIRE(QTest::qWaitFor([&] { return scale->isEnabled(); }));
    const auto index = scale->findText(QString::number(value));
    REQUIRE(index >= 0);
    scale->setCurrentIndex(index);
    REQUIRE(
      QMetaObject::invokeMethod(
        scale, "activated", Qt::DirectConnection, Q_ARG(int, index)));
    QApplication::processEvents();
  };
  // Exercise the real arrow/popup route, not just a synthesized activated signal.
  QTest::mouseClick(
    scale,
    Qt::LeftButton,
    Qt::NoModifier,
    QPoint{scale->width() - 8, scale->height() / 2});
  QApplication::processEvents();
  REQUIRE(scale->view()->isVisible());
  const auto row = scale->model()->index(scale->findText("8"), 0);
  scale->view()->scrollTo(row);
  scale->view()->setCurrentIndex(row);
  QTest::keyClick(scale->view(), Qt::Key_Return);
  REQUIRE(
    QTest::qWaitFor([&] { return node->brush().face(*top).sourceLightmapScale() == 8; }));
  CHECK(node->brush().face(*top).sourceLightmapScale() == 8);
  CHECK(node->brush().face(side).sourceLightmapScale() == 8);
  for (size_t i = 0; i < node->brush().faceCount(); ++i)
  {
    if (i != *top && i != side)
    {
      CHECK(node->brush().face(i).sourceLightmapScale() == 16);
    }
  }
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  mdl::deselectAll(map);
  REQUIRE(QTest::qWaitFor([&] { return scale->isEnabled(); }));
  scale->setFocus();
  scale->lineEdit()->selectAll();
  QTest::keyClicks(scale->lineEdit(), "6");
  QTest::keyClick(scale->lineEdit(), Qt::Key_Return);
  REQUIRE(QTest::qWaitFor([&] { return doc->lightmapScale() == 6; }));
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  choose(8); // No selection: choose a brush scale, not a map edit.
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  REQUIRE(QTest::qWaitFor([&] { return wand->isEnabled(); }));
  wand->click();
  REQUIRE(QTest::qWaitFor([&] { return doc->lightmapPainterActive(); }));
  CHECK(pref(Preferences::ShowSourceLightmapScale));
  REQUIRE(QTest::qWaitFor([&] { return wand->isEnabled(); }));
  wand->click();
  REQUIRE(QTest::qWaitFor([&] { return !doc->lightmapPainterActive(); }));
  CHECK_FALSE(pref(Preferences::ShowSourceLightmapScale));
  REQUIRE(QTest::qWaitFor([&] { return wand->isEnabled(); }));
  wand->click();
  REQUIRE(QTest::qWaitFor([&] { return doc->lightmapPainterActive(); }));
  CHECK(pref(Preferences::ShowSourceLightmapScale));
  if (native)
  {
    MapView3D* view = nullptr;
    for (auto* candidate : window.findChildren<MapView3D*>())
    {
      if (candidate->isVisibleTo(&window))
      {
        view = candidate;
        break;
      }
    }
    REQUIRE(view);
    static_cast<MapView*>(view)->moveCameraToPosition(
      {32, -128, 224}, false, vm::vec3f{0, 1, -1});
    window.raise();
    window.activateWindow();
    REQUIRE(QTest::qWaitForWindowExposed(&window, 5000));
    REQUIRE(QTest::qWaitFor([&] { return view->isValid(); }, 5000));
    auto swaps = QSignalSpy{view, &QOpenGLWidget::frameSwapped};
    const auto frame = [&] {
      const auto old = swaps.count();
      view->update();
      REQUIRE(QTest::qWaitFor([&] { return swaps.count() > old; }, 5000));
    };
    const auto paint = [&] {
      const auto point = view->rect().center();
      auto move = QMouseEvent{
        QEvent::MouseMove,
        QPointF{point},
        QPointF{view->mapTo(view->window(), point)},
        QPointF{view->mapToGlobal(point)},
        Qt::NoButton,
        Qt::NoButton,
        Qt::NoModifier};
      QApplication::sendEvent(view, &move);
      frame();
      for (const auto type : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease})
      {
        auto event = QMouseEvent{
          type,
          QPointF{point},
          QPointF{view->mapTo(view->window(), point)},
          QPointF{view->mapToGlobal(point)},
          Qt::LeftButton,
          type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton,
          Qt::NoModifier};
        QApplication::sendEvent(view, &event);
        frame();
      }
      frame();
    };
    frame();
    REQUIRE(QTest::qWaitFor([&] { return view->hasFocus(); }));
    paint();
    INFO(
      "mode=" << doc->lightmapPainterActive() << " preferred=" << doc->lightmapScale()
              << " depth=" << map.commandProcessor().transactionDepth()
              << " modified=" << map.modificationCount()
              << " modifiers=" << int(QGuiApplication::queryKeyboardModifiers()));
    REQUIRE(window.grab().save(QString::fromLocal8Bit(native) + "-first.png"));
    REQUIRE(node->brush().face(*top).sourceLightmapScale() == 8);
    CHECK(map.selection().brushFaces.empty());
    const auto fine = view->grabFramebuffer();
    choose(64);
    REQUIRE(QTest::qWaitFor([&] { return scale->isEnabled() && view->hasFocus(); }));
    paint();
    REQUIRE(node->brush().face(*top).sourceLightmapScale() == 64);
    const auto coarse = view->grabFramebuffer();
    REQUIRE_FALSE(fine.isNull());
    REQUIRE_FALSE(coarse.isNull());
    CHECK(fine != coarse); // Real GPU per-face grid/color changed; same camera/selection.
    const auto prefix = QString::fromLocal8Bit(native);
    REQUIRE(fine.save(prefix + "-8.png"));
    REQUIRE(coarse.save(prefix + "-64.png"));
    REQUIRE(window.grab().save(prefix + "-window.png"));
    choose(32);
    REQUIRE(QTest::qWaitFor([&] { return scale->isEnabled() && view->hasFocus(); }));
    const auto start = view->rect().center();
    const auto finish = QPoint{start.x(), int(view->height() * 0.62)};
    const auto sendMouse = [&](
                             const QEvent::Type type,
                             const QPoint point,
                             const Qt::MouseButton button,
                             const Qt::MouseButtons buttons) {
      auto event = QMouseEvent{
        type,
        QPointF{point},
        QPointF{view->mapTo(view->window(), point)},
        QPointF{view->mapToGlobal(point)},
        button,
        buttons,
        Qt::NoModifier};
      QApplication::sendEvent(view, &event);
      frame();
    };
    sendMouse(QEvent::MouseMove, start, Qt::NoButton, Qt::NoButton);
    sendMouse(QEvent::MouseButtonPress, start, Qt::LeftButton, Qt::LeftButton);
    sendMouse(QEvent::MouseMove, finish, Qt::NoButton, Qt::LeftButton);
    const auto front = node->brush().findFace(vm::vec3d{0, -1, 0});
    REQUIRE(front);
    REQUIRE(node->brush().face(*top).sourceLightmapScale() == 32);
    REQUIRE(node->brush().face(*front).sourceLightmapScale() == 32);
    CHECK(map.commandProcessor().isTransactionActive());
    CHECK(view->grabFramebuffer() != coarse); // Changed before releasing the mouse.
    QTest::qWait(120); // Do not trigger the recorder's accidental-drag cancellation.
    sendMouse(QEvent::MouseButtonRelease, finish, Qt::LeftButton, Qt::NoButton);
    CHECK_FALSE(map.commandProcessor().isTransactionActive());
    map.undoCommand();
    CHECK(node->brush().face(*top).sourceLightmapScale() == 64);
    CHECK(node->brush().face(*front).sourceLightmapScale() == 16);
    map.undoCommand();
    CHECK(node->brush().face(*top).sourceLightmapScale() == 8);
    frame();
    CHECK(view->grabFramebuffer() == fine);
    QTest::keyClick(view, Qt::Key_Escape);
    REQUIRE(QTest::qWaitFor([&] { return !doc->lightmapPainterActive(); }));
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    CHECK(map.modificationCount() == 0);
  }
  doc->setLightmapPainterActive(false);
  CHECK_FALSE(doc->lightmapPainterActive());
}
} // namespace tb::ui

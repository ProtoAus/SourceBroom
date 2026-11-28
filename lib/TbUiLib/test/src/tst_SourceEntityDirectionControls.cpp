/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <QAbstractItemView>
#include <QComboBox>
#include <QMouseEvent>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTest>

#include "base/PreferenceManager.h"
#include "fs/TestEnvironment.h"
#include "gl/Camera.h"
#include "gl/GlManager.h"
#include "mdl/CommandProcessor.h"
#include "mdl/EntityNode.h"
#include "mdl/EntityDefinition.h"
#include "mdl/EntityDefinitionManager.h"
#include "mdl/SourceDisplacementFixture.h"
#include "mdl/GameConfigFixture.h"
#include "mdl/Grid.h"
#include "mdl/LayerNode.h"
#include "mdl/Map.h"
#include "mdl/Map_Selection.h"
#include "mdl/TransactionScope.h"
#include "mdl/VmfScene.h"
#include "mdl/WorldNode.h"
#include "prefs/Preferences.h"
#include "ui/AppController.h"
#include "ui/AppControllerFixture.h"
#include "ui/EntityPropertyGrid.h"
#include "ui/EntityPropertyModel.h"
#include "ui/EntityPropertyTable.h"
#include "ui/Inspector.h"
#include "ui/MapDocument.h"
#include "ui/MapView.h"
#include "ui/MapView3D.h"
#include "ui/MapViewToolBox.h"
#include "ui/MapWindow.h"
#include "ui/SourceEntityDirectionTool.h"

#include <cmath>
#include <cstdlib>
#include <functional>
#include <sstream>

#include <catch2/catch_test_macros.hpp>

namespace tb::ui
{
TEST_CASE("Source direction property selection modes and native viewport rings")
{
  auto env = fs::TestEnvironment{};
  const auto original = std::string{R"(// Public original property-only aiming control
world { id 1 classname worldspawn }
entity { id 2 classname info_target origin "0 0 0" angles "0 0 17" angle "+012.5000" pushdir "0 -1 0" movedir "10 20 0" }
)"};
  env.createFile("aim.vmf", original);
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto loaded = MapDocument::loadDocument(
    app.environmentConfig(),
    mdl::QuakeGameInfo,
    mdl::MapFormat::SourceVMF,
    vm::bbox3d{8192},
    env.dir() / "aim.vmf",
    app.taskManager(),
    app.glManager().resourceManager());
  REQUIRE(loaded.is_success());
  auto owned = std::move(loaded).value();
  auto* document = owned.get();
  auto window = MapWindow{app, std::move(owned)};
  window.setAttribute(Qt::WA_DeleteOnClose, false);
  const auto* native = std::getenv("SOURCEBROOM_DIRECTION_NATIVE_CONTROL");
  window.setAttribute(Qt::WA_DontShowOnScreen, native == nullptr);
  window.resize(1600, 900);
  window.show();
  const auto cleanup = qScopeGuard([&] {
    document->setEntityDirectionProperty({});
    auto& map = document->map();
    if (map.commandProcessor().isTransactionActive())
    {
      map.cancelTransaction();
    }
    for (auto i = 0; i < 100 && map.canUndoCommand(); ++i)
    {
      map.undoCommand();
    }
    window.close();
  });
  auto& map = document->map();
  auto* node =
    dynamic_cast<mdl::EntityNode*>(map.worldNode().defaultLayer()->children().front());
  REQUIRE(node);
  mdl::selectNodes(map, {node});
  window.switchToInspectorPage(InspectorPage::Entity);
  auto* grid = window.findChild<EntityPropertyGrid*>();
  REQUIRE(grid);
  auto* table = grid->findChild<EntityPropertyTable*>();
  REQUIRE(table);
  auto* mode = window.findChild<QComboBox*>("sourceEntityDirectionMode");
  REQUIRE(mode);
  const auto serialized = [&] { return map.vmfScene()->serialize(map.worldNode()); };
  const auto indexFor = [&](const QString& key) {
    for (auto row = 0; row < table->model()->rowCount(); ++row)
    {
      if (
        table->model()->index(row, EntityPropertyModel::ColumnKey).data().toString()
        == key)
      {
        return table->model()->index(row, EntityPropertyModel::ColumnKey);
      }
    }
    return QModelIndex{};
  };
  REQUIRE(QTest::qWaitFor([&] { return indexFor("angles").isValid(); }));
  CHECK(document->entityDirectionProperty().empty());
  table->setCurrentIndex(indexFor("angles"));
  QApplication::processEvents();
  CHECK(document->entityDirectionProperty().empty()); // Reset/restore is not user intent.
  // Queued old intent cannot arm across even an empty foreign transaction.
  REQUIRE(
    QMetaObject::invokeMethod(grid, "propertySelectionRequested", Qt::DirectConnection));
  map.startTransaction("Foreign", mdl::TransactionScope::LongRunning);
  const auto foreign = map.commandProcessor().outerTransactionId();
  QApplication::processEvents();
  CHECK(document->entityDirectionProperty().empty());
  CHECK(map.commandProcessor().outerTransactionId() == foreign);
  map.cancelTransaction();
  const auto choose = [&](const QString& key) {
    REQUIRE(QTest::qWaitFor([&] { return indexFor(key).isValid(); }));
    const auto index = indexFor(key);
    table->clearSelection();
    table->scrollTo(index);
    QTest::mouseClick(
      table->viewport(),
      Qt::LeftButton,
      Qt::NoModifier,
      table->visualRect(index).center());
    REQUIRE(QTest::qWaitFor([&] {
      return document->entityDirectionProperty() == key.toStdString()
             && window.toolBox().entityDirectionToolActive();
    }));
    REQUIRE(window.toolBox().entityDirectionToolActive());
    // The toolbar deliberately refreshes on a separate event turn, not in paintGL.
    QApplication::processEvents();
  };
  for (const auto key : {"angle", "angles", "pushdir", "movedir"})
  {
    choose(key);
    CHECK(serialized() == original);
    CHECK(map.modificationCount() == 0);
  }
  choose("angle");
  const auto blank = table->viewport()->rect().bottomRight() - QPoint{2, 2};
  REQUIRE_FALSE(table->indexAt(blank).isValid());
  QTest::mouseClick(table->viewport(), Qt::LeftButton, Qt::NoModifier, blank);
  REQUIRE(QTest::qWaitFor([&] { return document->entityDirectionProperty().empty(); }));
  choose("angle");
  REQUIRE(
    QTest::qWaitFor([&] { return mode->isEnabled() && mode->isVisibleTo(&window); }));
  const auto chooseMode = [&](const int value) {
    REQUIRE(QTest::qWaitFor([&] { return mode->isEnabled(); }));
    mode->setCurrentIndex(value);
    REQUIRE(
      QMetaObject::invokeMethod(
        mode, "activated", Qt::DirectConnection, Q_ARG(int, value)));
    QApplication::processEvents();
  };
  chooseMode(1);
  CHECK(*node->entity().property("angle") == "-1");
  chooseMode(2);
  CHECK(*node->entity().property("angle") == "-2");
  chooseMode(0);
  CHECK(*node->entity().property("angle") == "0");
  for (auto i = 0; i < 3; ++i)
  {
    map.undoCommand();
  }
  CHECK(serialized() == original);
  map.startTransaction("Foreign mode scope", mdl::TransactionScope::LongRunning);
  const auto owner = map.commandProcessor().outerTransactionId();
  REQUIRE(
    QMetaObject::invokeMethod(mode, "activated", Qt::DirectConnection, Q_ARG(int, 1)));
  QApplication::processEvents();
  CHECK_FALSE(mode->isEnabled());
  CHECK(serialized() == original);
  CHECK(map.commandProcessor().outerTransactionId() == owner);
  map.cancelTransaction();
  REQUIRE(QTest::qWaitFor([&] { return mode->isEnabled(); }));
  window.toolBox().toggleRotateTool();
  CHECK(document->entityDirectionProperty().empty());
  CHECK_FALSE(window.toolBox().entityDirectionToolActive());
  CHECK(window.toolBox().rotateToolActive());
  choose("angle");
  CHECK_FALSE(window.toolBox().rotateToolActive());
  // An ordinary row exits the property tool; selecting the same field re-arms it.
  const auto origin = indexFor("origin");
  REQUIRE(origin.isValid());
  table->clearSelection();
  table->scrollTo(origin);
  QTest::mouseClick(
    table->viewport(),
    Qt::LeftButton,
    Qt::NoModifier,
    table->visualRect(origin).center());
  REQUIRE(QTest::qWaitFor([&] { return document->entityDirectionProperty().empty(); }));
  choose("angle");
  CHECK(serialized() == original);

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
      {160, -220, 160}, false, vm::vec3f{-160, 220, -160});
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
    if (!map.grid().snap())
    {
      map.grid().toggleSnap();
    }
    frame();
    const auto before = view->grabFramebuffer();
    REQUIRE_FALSE(before.isNull());
    auto& tool = window.toolBox().entityDirectionTool();
    tool.updateHandle();
    auto& camera = static_cast<MapViewBase*>(view)->camera();
    const auto radius = double(pref(Preferences::RotateHandleRadius))
                        * double(camera.perspectiveScalingFactor({0, 0, 0}));
    const auto pointAt = [&](const double degrees) {
      const auto radians = vm::to_radians(degrees);
      const auto projected = camera.project(
        vm::vec3f{
          float(radius * std::cos(radians)), float(radius * std::sin(radians)), 0});
      return QPoint{
        int(std::round(projected.x())),
        int(std::round(float(camera.viewport().height) - projected.y()))};
    };
    const auto start = pointAt(-45);
    const auto finish = pointAt(-15);
    REQUIRE(view->rect().contains(start));
    REQUIRE(view->rect().contains(finish));
    const auto hit = tool.handle().pick3D(
      vm::ray3d{camera.pickRay(float(start.x()), float(start.y()))}, camera);
    REQUIRE(hit.isMatch());
    REQUIRE(hit.target<RotateHandle::HitArea>() == RotateHandle::HitArea::ZAxis);
    const auto centerRay = vm::ray3d{camera.pickRay(vm::vec3f{0, 0, 0})};
    CHECK_FALSE(tool.handle().pick3D(centerRay, camera).isMatch());
    auto legacy = RotateHandle{};
    legacy.setPosition({0, 0, 0});
    const auto legacyCenter = legacy.pick3D(centerRay, camera);
    REQUIRE(legacyCenter.isMatch());
    CHECK(legacyCenter.target<RotateHandle::HitArea>() == RotateHandle::HitArea::Center);
    const auto mouse = [&](
                         QEvent::Type type,
                         QPoint point,
                         Qt::MouseButton button,
                         Qt::MouseButtons buttons) {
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
    table->setFocus();
    REQUIRE_FALSE(view->hasFocus());
    mouse(QEvent::MouseMove, start, Qt::NoButton, Qt::NoButton);
    mouse(QEvent::MouseButtonPress, start, Qt::LeftButton, Qt::LeftButton);
    mouse(QEvent::MouseMove, finish, Qt::NoButton, Qt::LeftButton);
    REQUIRE(map.commandProcessor().isTransactionActive());
    REQUIRE(*node->entity().property("angle") != "+012.5000");
    CHECK(*node->entity().property("angles") == "0 0 17");
    CHECK(*node->entity().property("origin") == "0 0 0");
    CHECK(view->grabFramebuffer() != before);
    QTest::qWait(120);
    mouse(QEvent::MouseButtonRelease, finish, Qt::LeftButton, Qt::NoButton);
    CHECK_FALSE(map.commandProcessor().isTransactionActive());
    const auto after = serialized();
    REQUIRE(after != original);
    const auto prefix = QString::fromLocal8Bit(native);
    REQUIRE(view->grabFramebuffer().save(prefix + "-yaw.png"));
    REQUIRE(window.grab().save(prefix + "-window.png"));
    map.undoCommand();
    CHECK(serialized() == original);
    map.redoCommand();
    CHECK(serialized() == after);
    map.undoCommand();
    frame();
    // Second real drag: Escape rolls back the preview, then exits the mode.
    mouse(QEvent::MouseMove, start, Qt::NoButton, Qt::NoButton);
    mouse(QEvent::MouseButtonPress, start, Qt::LeftButton, Qt::LeftButton);
    mouse(QEvent::MouseMove, finish, Qt::NoButton, Qt::LeftButton);
    REQUIRE(map.commandProcessor().isTransactionActive());
    QTest::keyClick(view, Qt::Key_Escape);
    frame();
    CHECK(serialized() == original);
    CHECK_FALSE(map.commandProcessor().isTransactionActive());
    mouse(QEvent::MouseButtonRelease, finish, Qt::LeftButton, Qt::NoButton);
    QTest::keyClick(view, Qt::Key_Escape);
    frame();
    CHECK(document->entityDirectionProperty().empty());

    // Exercise all three real rings, then pitch a full orientation and a Source
    // up-sentinel direction. Only their selected raw field may change.
    const auto viewSize = view->size();
    for (const auto key : {"angles", "pushdir"})
    {
      choose(key);
      frame();
      CHECK(view->size() == viewSize);
      const auto ringPoint = [&](RotateHandle::HitArea area, const double degrees) {
        const auto a = vm::to_radians(degrees);
        const auto c = float(radius * std::cos(a));
        const auto s = float(radius * std::sin(a));
        const auto world = area == RotateHandle::HitArea::XAxis   ? vm::vec3f{0, -c, s}
                           : area == RotateHandle::HitArea::YAxis ? vm::vec3f{c, 0, s}
                                                                  : vm::vec3f{c, -s, 0};
        const auto p = camera.project(world);
        return QPoint{
          int(std::round(p.x())),
          int(std::round(float(camera.viewport().height) - p.y()))};
      };
      for (const auto axis :
           {RotateHandle::HitArea::XAxis,
            RotateHandle::HitArea::YAxis,
            RotateHandle::HitArea::ZAxis})
      {
        const auto p = ringPoint(axis, 45);
        const auto picked = tool.handle().pick3D(
          vm::ray3d{camera.pickRay(float(p.x()), float(p.y()))}, camera);
        REQUIRE(picked.isMatch());
        CHECK(picked.target<RotateHandle::HitArea>() == axis);
      }
      const auto begin = ringPoint(RotateHandle::HitArea::YAxis, 45);
      const auto end = ringPoint(RotateHandle::HitArea::YAxis, 15);
      const auto oldValue = *node->entity().property(key);
      mouse(QEvent::MouseMove, begin, Qt::NoButton, Qt::NoButton);
      mouse(QEvent::MouseButtonPress, begin, Qt::LeftButton, Qt::LeftButton);
      mouse(QEvent::MouseMove, end, Qt::NoButton, Qt::LeftButton);
      REQUIRE(map.commandProcessor().isTransactionActive());
      const auto newValue = *node->entity().property(key);
      REQUIRE(newValue != oldValue);
      const auto parsed = mdl::parseSourceEntityDirection(key, newValue);
      REQUIRE(parsed);
      CHECK(
        std::abs(parsed->angles.x() - (std::string_view{key} == "angles" ? 30.0 : -60.0))
        < 1e-10);
      if (std::string_view{key} == "angles")
      {
        CHECK(std::abs(parsed->angles.z() - 17.0) < 1e-10);
      }
      auto expected = original;
      const auto token = '"' + oldValue + '"';
      expected.replace(expected.find(token), token.size(), '"' + newValue + '"');
      CHECK(serialized() == expected);
      QTest::qWait(120);
      mouse(QEvent::MouseButtonRelease, end, Qt::LeftButton, Qt::NoButton);
      CHECK_FALSE(map.commandProcessor().isTransactionActive());
      REQUIRE(view->grabFramebuffer().save(prefix + "-" + key + ".png"));
      map.undoCommand();
      CHECK(serialized() == original);
      frame();
    }
  }
}
TEST_CASE("Source trigger_push default direction and rejected UI requests are safe")
{
  auto env = fs::TestEnvironment{};
  auto original = mdl::test::displacementCreationFixture();
  const auto world = std::string{"world { \"id\" \"1\" \"classname\" \"worldspawn\"\r\n"};
  original.replace(
    original.find(world),
    world.size(),
    "world { id 1 classname worldspawn }\r\nentity { id 20 classname trigger_push\r\n");
  env.createFile("default-push.vmf", original);
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto loaded = MapDocument::loadDocument(
    app.environmentConfig(),
    mdl::QuakeGameInfo,
    mdl::MapFormat::SourceVMF,
    vm::bbox3d{8192},
    env.dir() / "default-push.vmf",
    app.taskManager(),
    app.glManager().resourceManager());
  REQUIRE(loaded.is_success());
  auto owned = std::move(loaded).value();
  auto* document = owned.get();
  auto window = MapWindow{app, std::move(owned)};
  const auto* native = std::getenv("SOURCEBROOM_TRIGGER_PUSH_NATIVE_CONTROL");
  window.setAttribute(Qt::WA_DeleteOnClose, false);
  window.setAttribute(Qt::WA_DontShowOnScreen, native == nullptr);
  window.resize(1600, 900);
  window.show();
  auto& map = document->map();
  const auto cleanup = qScopeGuard([&] {
    document->setEntityDirectionProperty({});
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
  auto definition = mdl::EntityDefinition{};
  definition.name = "trigger_push";
  definition.propertyDefinitions = {
    {"pushdir", mdl::PropertyValueTypes::String{"0 0 0"}, "Push direction", "", false},
    {"angle",
     mdl::PropertyValueTypes::Unknown{"not an angle"},
     "Malformed default",
     "",
     false},
    {"movedir", mdl::PropertyValueTypes::Unknown{"0 0 0"}, "Read-only", "", true}};
  map.entityDefinitionsWillChangeNotifier();
  map.entityDefinitionManager().setDefinitions({std::move(definition)});
  map.entityDefinitionsDidChangeNotifier();
  auto* entity =
    dynamic_cast<mdl::EntityNode*>(map.worldNode().defaultLayer()->children().front());
  REQUIRE(entity);
  REQUIRE_FALSE(entity->entity().property("pushdir"));
  mdl::selectNodes(map, {entity});
  const auto bytes = [&] { return map.vmfScene()->serialize(map.worldNode()); };
  auto& tool = window.toolBox().entityDirectionTool();
  // Regression for the owner's missing stored key / displayed FGD default.
  REQUIRE_NOTHROW(document->setEntityDirectionProperty("pushdir"));
  REQUIRE(QTest::qWaitFor([&] { return tool.active(); }));
  CHECK(bytes() == original);
  CHECK_FALSE(entity->entity().property("pushdir"));
  CHECK(map.modificationCount() == 0);
  document->setEntityDirectionProperty({});
  REQUIRE(QTest::qWaitFor([&] { return !tool.active(); }));
  // Rejected intent must not recursively publish the same Notifier or leak mode.
  for (const auto key : {"angle", "movedir", "angles"})
  {
    REQUIRE_NOTHROW(document->setEntityDirectionProperty(key));
    REQUIRE(QTest::qWaitFor([&] { return document->entityDirectionProperty().empty(); }));
    CHECK_FALSE(tool.active());
    CHECK(bytes() == original);
  }
  map.startTransaction("Foreign root", mdl::TransactionScope::LongRunning);
  const auto owner = map.commandProcessor().outerTransactionId();
  REQUIRE_NOTHROW(document->setEntityDirectionProperty("pushdir"));
  REQUIRE(QTest::qWaitFor([&] { return document->entityDirectionProperty().empty(); }));
  CHECK(map.commandProcessor().outerTransactionId() == owner);
  CHECK(bytes() == original);
  map.cancelTransaction();
  // Even an empty foreign scope must invalidate queued arming, not just writes.
  document->setEntityDirectionProperty("pushdir");
  map.startTransaction("Transient foreign root", mdl::TransactionScope::LongRunning);
  map.cancelTransaction();
  REQUIRE(QTest::qWaitFor([&] { return document->entityDirectionProperty().empty(); }));
  CHECK_FALSE(tool.active());

  window.switchToInspectorPage(InspectorPage::Entity);
  auto* grid = window.findChild<EntityPropertyGrid*>();
  REQUIRE(grid);
  auto* table = grid->findChild<EntityPropertyTable*>();
  REQUIRE(table);
  auto index = QModelIndex{};
  REQUIRE(QTest::qWaitFor([&] {
    for (auto row = 0; row < table->model()->rowCount(); ++row)
    {
      if (
        table->model()->index(row, EntityPropertyModel::ColumnKey).data().toString()
        == "pushdir")
      {
        index = table->model()->index(row, EntityPropertyModel::ColumnKey);
      }
    }
    return index.isValid();
  }));
  table->clearSelection();
  table->scrollTo(index);
  QTest::mouseClick(
    table->viewport(), Qt::LeftButton, Qt::NoModifier, table->visualRect(index).center());
  REQUIRE(QTest::qWaitFor([&] {
    return tool.active() && document->entityDirectionProperty() == "pushdir";
  }));
  CHECK_FALSE(entity->entity().property("pushdir"));
  CHECK(bytes() == original);
  const auto bounds = entity->logicalBounds();
  auto inputTrace = std::string{};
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
    const auto center = vm::vec3f{bounds.center()};
    static_cast<MapView*>(view)->moveCameraToPosition(
      center + vm::vec3f{160, -220, 160}, false, vm::vec3f{-160, 220, -160});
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
    if (!map.grid().snap())
    {
      map.grid().toggleSnap();
    }
    frame();
    tool.updateHandle();
    auto& camera = static_cast<MapViewBase*>(view)->camera();
    auto scriptedDrag = false;
    struct MouseProbe : QObject
    {
      std::function<bool(const QMouseEvent&)> record;
      bool eventFilter(QObject*, QEvent* event) override
      {
        if (
          event->type() == QEvent::MouseMove || event->type() == QEvent::MouseButtonPress
          || event->type() == QEvent::MouseButtonRelease)
        {
          return record(*static_cast<QMouseEvent*>(event));
        }
        return false;
      }
    } probe;
    probe.record = [&](const QMouseEvent& event) {
      const auto local =
        event.scenePosition() - QPointF{view->mapTo(view->window(), QPoint{0, 0})};
      const auto c = tool.handleCenter();
      const auto ray = camera.pickRay(float(local.x()), float(local.y()));
      auto polar = 0.0;
      if (std::abs(ray.direction.z()) > 1e-12)
      {
        const auto hit =
          vm::vec3d{ray.origin}
          + vm::vec3d{ray.direction}
              * ((c.z() - double(ray.origin.z())) / double(ray.direction.z()));
        polar = vm::to_degrees(std::atan2(hit.y() - c.y(), hit.x() - c.x()));
      }
      auto s = std::ostringstream{};
      s << "type=" << event.type() << " spontaneous=" << event.spontaneous()
        << " pos=" << local.x() << ',' << local.y() << " polar=" << polar
        << " vp=" << camera.viewport().width << ',' << camera.viewport().height
        << " center=" << c.x() << ',' << c.y() << ',' << c.z() << '\n';
      inputTrace += s.str();
      // sendEvent() does not press the compositor's physical mouse button.
      // Don't mix unsolicited real pointer events into this scripted gesture.
      return scriptedDrag && event.spontaneous();
    };
    view->installEventFilter(&probe);
    const auto radius = float(pref(Preferences::RotateHandleRadius))
                        * camera.perspectiveScalingFactor(center);
    const auto pointAt = [&](const double degrees) {
      const auto r = vm::to_radians(degrees);
      const auto p = camera.project(
        center + vm::vec3f{radius * float(std::cos(r)), radius * float(std::sin(r)), 0});
      return QPoint{
        int(std::round(p.x())), int(std::round(float(camera.viewport().height) - p.y()))};
    };
    const auto mouse =
      [&](QEvent::Type type, QPoint p, Qt::MouseButton button, Qt::MouseButtons buttons) {
        if (type == QEvent::MouseButtonPress)
        {
          scriptedDrag = true;
        }
        auto event = QMouseEvent{
          type,
          QPointF{p},
          QPointF{view->mapTo(view->window(), p)},
          QPointF{view->mapToGlobal(p)},
          button,
          buttons,
          Qt::NoModifier};
        QApplication::sendEvent(view, &event);
        frame();
        if (type == QEvent::MouseButtonRelease)
        {
          scriptedDrag = false;
        }
      };
    const auto start = pointAt(-45);
    const auto finish = pointAt(-15);
    const auto hit = tool.handle().pick3D(
      vm::ray3d{camera.pickRay(float(start.x()), float(start.y()))}, camera);
    REQUIRE(hit.isMatch());
    REQUIRE(hit.target<RotateHandle::HitArea>() == RotateHandle::HitArea::ZAxis);
    REQUIRE(
      view->grabFramebuffer().save(QString::fromLocal8Bit(native) + "-default.png"));
    table->setFocus();
    mouse(QEvent::MouseMove, start, Qt::NoButton, Qt::NoButton);
    mouse(QEvent::MouseButtonPress, start, Qt::LeftButton, Qt::LeftButton);
    mouse(QEvent::MouseMove, finish, Qt::NoButton, Qt::LeftButton);
    REQUIRE(map.commandProcessor().isTransactionActive());
    REQUIRE(entity->entity().property("pushdir"));
    QTest::qWait(120);
    mouse(QEvent::MouseButtonRelease, finish, Qt::LeftButton, Qt::NoButton);
    REQUIRE(view->grabFramebuffer().save(QString::fromLocal8Bit(native) + "-edited.png"));
  }
  else
  {
    auto drag = tool.beginRingDrag();
    drag->apply(bounds.center(), {0, 0, 1}, vm::to_radians(30.0));
    drag->end();
  }
  REQUIRE(entity->entity().property("pushdir"));
  const auto parsed =
    mdl::parseSourceEntityDirection("pushdir", *entity->entity().property("pushdir"));
  REQUIRE(parsed);
  INFO(inputTrace);
  CHECK(std::abs(parsed->angles.y() - 30.0) < 1e-10);
  CHECK(entity->logicalBounds() == bounds);
  CHECK_FALSE(map.commandProcessor().isTransactionActive());
  const auto edited = bytes();
  REQUIRE(edited != original);
  map.undoCommand();
  CHECK(bytes() == original);
  CHECK_FALSE(entity->entity().property("pushdir"));
  map.redoCommand();
  CHECK(bytes() == edited);
  map.undoCommand();
  CHECK(bytes() == original);

  document->setEntityDirectionProperty({});
  REQUIRE(QTest::qWaitFor([&] { return !tool.active(); }));
  document->setEntityDirectionProperty("pushdir"); // Activation is still queued.
  const auto generation = document->mapGeneration();
  REQUIRE(document
            ->load(
              app.environmentConfig(),
              mdl::QuakeGameInfo,
              mdl::MapFormat::SourceVMF,
              vm::bbox3d{8192},
              env.dir() / "default-push.vmf")
            .is_success());
  QApplication::processEvents();
  CHECK(document->mapGeneration() != generation);
  CHECK(document->entityDirectionProperty().empty());
  CHECK_FALSE(tool.active());
  CHECK(document->map().vmfScene()->serialize(document->map().worldNode()) == original);
}
} // namespace tb::ui

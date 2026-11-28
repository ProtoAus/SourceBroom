/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <QAbstractButton>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QImage>
#include <QLabel>
#include <QMouseEvent>
#include <QPushButton>
#include <QScopeGuard>
#include <QSettings>
#include <QSignalSpy>
#include <QSplitter>
#include <QTest>
#include <QToolButton>

#include "../../../TbMdlLib/src/SourcePropGroundMath.h"
#include "base/PreferenceManager.h"
#include "fs/TestEnvironment.h"
#include "gl/GlManager.h"
#include "mdl/BrushFace.h"
#include "mdl/BrushFaceHandle.h"
#include "mdl/BrushNode.h"
#include "mdl/CommandProcessor.h"
#include "mdl/EditorContext.h"
#include "mdl/GameConfigFixture.h"
#include "mdl/LayerNode.h"
#include "mdl/Map.h"
#include "mdl/Map_Brushes.h"
#include "mdl/Map_Geometry.h"
#include "mdl/Map_Picking.h"
#include "mdl/Map_Selection.h"
#include "mdl/Map_SourceProps.h"
#include "mdl/PickResult.h"
#include "mdl/SourceDisplacementFixture.h"
#include "mdl/TransactionScope.h"
#include "mdl/UpdateBrushFaceAttributes.h"
#include "mdl/VmfDocument.h"
#include "mdl/VmfScene.h"
#include "mdl/WorldNode.h"
#include "prefs/Preferences.h"
#include "ui/AppController.h"
#include "ui/AppControllerFixture.h"
#include "ui/FaceAttribsEditor.h"
#include "ui/GestureTracker.h"
#include "ui/InputState.h"
#include "ui/MapDocument.h"
#include "ui/MapView.h"
#include "ui/MapView3D.h"
#include "ui/MapWindow.h"
#include "ui/SliderField.h"
#include "ui/SourceDisplacementBrushTool.h"
#include "ui/SourceDisplacementPaintBar.h"
#include "ui/ToolController.h"
#include "ui/UvEditor.h"
#include "ui/UvView.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <limits>
#include <sstream>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

namespace tb::ui
{
namespace
{
std::string sdkFixture(const std::string& source)
{
  // Our parser-unit fixtures intentionally exercise unquoted KeyValues scalars.
  // Use standard quoted SDK-style scalars in the OWNED compiler control,
  // not a user's document and not the brush's native save path.
  const auto document = mdl::VmfDocument::parse(source);
  auto values = std::vector<mdl::VmfValueEdit>{};
  auto keys = std::vector<mdl::VmfStructuralEdit>{};
  const auto quote = [](const std::string_view text) {
    auto stream = std::ostringstream{};
    stream << std::quoted(std::string{text});
    return stream.str();
  };
  for (size_t id = 0; id < document.entries().size(); ++id)
  {
    const auto& entry = document.entries()[id];
    if (entry.value)
    {
      if (!entry.key.quoted)
      {
        keys.push_back(
          {mdl::VmfStructuralEdit::Type::Key, id, quote(document.decodedKey(id))});
      }
      if (!entry.value->quoted)
      {
        values.push_back({id, quote(document.tokenContents(*entry.value))});
      }
    }
  }
  return document.serialize(values, keys);
}
std::string sealedSmoothRoom(std::string painted)
{
  // Public synthetic shell surrounds the controller-painted original solid.
  // Added only to the owned compiler export, never to an owner's loaded VMF.
  auto scene = mdl::VmfScene::read(painted, vm::bbox3d{8192});
  const auto* floor =
    dynamic_cast<const mdl::BrushNode*>(scene.world().defaultLayer()->children().front());
  REQUIRE(floor);
  const auto bounds = floor->brush().bounds();
  const auto x0 = bounds.min.x() - 128;
  const auto y0 = bounds.min.y() - 128;
  const auto x1 = bounds.max.x() + 128;
  const auto y1 = bounds.max.y() + 128;
  const auto z0 = bounds.min.z();
  const auto z1 = bounds.max.z() + 192;
  auto walls = std::string{};
  auto id = size_t{1000};
  for (const auto& box : std::array<std::array<double, 6>, 6>{
         {{x0 - 16, y0 - 16, z0 - 16, x1 + 16, y1 + 16, z0},
          {x0 - 16, y0 - 16, z1, x1 + 16, y1 + 16, z1 + 16},
          {x0 - 16, y0 - 16, z0, x0, y1 + 16, z1},
          {x1, y0 - 16, z0, x1 + 16, y1 + 16, z1},
          {x0, y0 - 16, z0, x1, y0, z1},
          {x0, y1, z0, x1, y1 + 16, z1}}})
  {
    const auto point = [&](const size_t x, const size_t y, const size_t z) {
      return "(" + std::to_string(box[x]) + " " + std::to_string(box[y]) + " "
             + std::to_string(box[z]) + ")";
    };
    const auto planes = std::array<std::string, 6>{
      point(0, 1, 2) + " " + point(0, 4, 2) + " " + point(0, 1, 5),
      point(3, 1, 2) + " " + point(3, 1, 5) + " " + point(3, 4, 2),
      point(0, 1, 2) + " " + point(0, 1, 5) + " " + point(3, 1, 2),
      point(0, 4, 2) + " " + point(3, 4, 2) + " " + point(0, 4, 5),
      point(0, 1, 2) + " " + point(3, 1, 2) + " " + point(0, 4, 2),
      point(0, 1, 5) + " " + point(0, 4, 5) + " " + point(3, 1, 5)};
    walls += "solid { id " + std::to_string(id++) + "\n";
    for (const auto& plane : planes)
    {
      walls += "side { id " + std::to_string(id++) + " plane \"" + plane
               + "\" material \"tools/toolsnodraw\" uaxis \"[1 0 0 0] 1\" "
                 "vaxis \"[0 -1 0 0] 1\" rotation 0 }\n";
    }
    walls += "}\n";
  }
  const auto original = mdl::VmfDocument::parse(painted);
  auto world = std::optional<mdl::VmfEntryId>{};
  auto originalSolids = size_t{0};
  for (const auto root : original.roots())
  {
    if (original.decodedKey(root) == "world")
    {
      REQUIRE_FALSE(world);
      world = root;
    }
  }
  REQUIRE(world);
  for (const auto child : original.entries()[*world].children)
  {
    originalSolids += original.decodedKey(child) == "solid";
  }
  const auto worldEnd = original.entries()[*world].end - 1;
  REQUIRE(painted.at(worldEnd) == '}');
  painted.insert(worldEnd, walls);
  const auto center = bounds.center();
  const auto origin = [&](const double y, const double z) {
    return std::to_string(center.x()) + " " + std::to_string(y) + " " + std::to_string(z);
  };
  painted += "\nentity { id 2000 classname info_player_start origin \""
             + origin(center.y() - 96, z0 + 96) + "\" }\n"
             + "entity { id 2001 classname light origin \"" + origin(center.y(), z1 - 32)
             + "\" _light \"255 255 255 200\" }\n";
  const auto exported = mdl::VmfDocument::parse(painted);
  auto exportedSolids = size_t{0};
  for (const auto root : exported.roots())
  {
    if (exported.decodedKey(root) == "world")
    {
      for (const auto child : exported.entries()[root].children)
      {
        exportedSolids += exported.decodedKey(child) == "solid";
      }
    }
  }
  REQUIRE(exportedSolids == originalSolids + 6);
  return painted;
}
struct Settings
{
  QSettings::Format previous = QSettings::defaultFormat();
  explicit Settings(const std::filesystem::path& path)
  {
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(
      QSettings::IniFormat, QSettings::UserScope, QString::fromStdString(path.string()));
  }
  ~Settings() { QSettings::setDefaultFormat(previous); }
};
} // namespace
TEST_CASE("Source displacement viewport brush inspector settings are document-local")
{
  const auto power = GENERATE(size_t{2}, size_t{4}, size_t{6});
  auto env = fs::TestEnvironment{};
  auto settings = Settings{env.dir()};
  const auto completeAlphas = GENERATE(false, true);
  const auto smoothControl = std::getenv("SOURCEBROOM_SMOOTH_RENDER_CONTROL") != nullptr;
  const auto* smoothRoomPrefix = std::getenv("SOURCEBROOM_SMOOTH_ROOM_PREFIX");
  auto source =
    mdl::test::displacementBrushFixture(power, smoothControl || smoothRoomPrefix);
  if (!completeAlphas)
  {
    const auto row = source.find("row0", source.find("alphas {"));
    REQUIRE(row != std::string::npos);
    source.erase(row, source.find('\n', row) + 1 - row);
  }
  const auto path = env.dir() / "displacement.vmf";
  {
    auto file = std::ofstream{path, std::ios::binary};
    file.write(source.data(), std::streamsize(source.size()));
    REQUIRE(file.good());
  }
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto document = MapDocument::loadDocument(
    app.environmentConfig(),
    mdl::QuakeGameInfo,
    mdl::MapFormat::SourceVMF,
    vm::bbox3d{8192},
    path,
    app.taskManager(),
    app.glManager().resourceManager());
  REQUIRE(document.is_success());
  auto owned = std::move(document).value();
  auto* doc = owned.get();
  auto window = MapWindow{app, std::move(owned)};
  window.setAttribute(Qt::WA_DeleteOnClose, false);
  auto& map = doc->map();
  auto* node =
    dynamic_cast<mdl::BrushNode*>(map.worldNode().defaultLayer()->children().front());
  REQUIRE(node);
  const auto face = node->brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(face);
  mdl::selectBrushFaces(map, {mdl::BrushFaceHandle{*node, *face}});
  QApplication::processEvents();
  auto* editor = window.findChild<FaceAttribsEditor*>();
  REQUIRE(editor);
  // Creation and painting share the Shape row; no navigation toggle is needed.
  CHECK_FALSE(window.findChild<QWidget*>("sourceDisplacementsToolButton"));
  REQUIRE(editor->findChild<QWidget*>("sourceFaceAttributesScroll"));
  CHECK(map.modificationCount() == 0);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  // The face panel keeps sewing, but creation and painting live only on the Shape row.
  for (const auto* removed :
       {"sourceDisplacementRow",
        "sourceDisplacementApply",
        "sourceDisplacementAlphaApply",
        "sourceDisplacementOffsetApply",
        "sourceDisplacementBrush",
        "sourceDisplacementBrushRadius"})
  {
    CAPTURE(removed);
    CHECK_FALSE(editor->findChild<QWidget*>(removed));
  }
  auto* bar = window.findChild<SourceDisplacementPaintBar*>();
  REQUIRE(bar);
  CHECK_FALSE(bar->findChild<QWidget*>("sourceDisplacementPaintToggle"));
  REQUIRE(QTest::qWaitFor([&] { return bar->wanted(); }));
  CHECK(bar->isEnabled());
  auto* radius = bar->findChild<SliderField*>("sourceDisplacementPaintRadius");
  auto* strength = bar->findChild<SliderField*>("sourceDisplacementPaintStrength");
  auto* level = bar->findChild<SliderField*>("sourceDisplacementPaintLevel");
  REQUIRE(radius);
  REQUIRE(strength);
  REQUIRE(level);
  const auto modeButton = [&](const char* name) {
    auto* button = bar->findChild<QToolButton*>(name);
    REQUIRE(button);
    return button;
  };
  REQUIRE(radius->isEnabled());
  CHECK(radius->value() == 64);
  CHECK(modeButton("sourceDisplacementPaintRaise")->isChecked());
  radius->setValue(24);
  CHECK(doc->displacementBrush().radius == 24);
  CHECK(strength->value() == 4);
  strength->setValue(1);
  CHECK(doc->displacementBrush().amount == 1);
  CHECK_FALSE(level->isVisibleTo(bar));
  CHECK(map.modificationCount() == 0);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  modeButton("sourceDisplacementPaintBlend")->click();
  CHECK(doc->displacementBrush().mode == SourceDisplacementBrushMode::Blend);
  CHECK(strength->maximum() == 255);
  CHECK(strength->value() == 16);
  strength->setValue(32);
  CHECK(doc->displacementBrush().alphaAmount == 32);
  CHECK(doc->displacementBrush().amount == 1);
  modeButton("sourceDisplacementPaintLevel")->click();
  CHECK(doc->displacementBrush().mode == SourceDisplacementBrushMode::Level);
  CHECK(level->isVisibleTo(bar));
  CHECK(strength->value() == 1);
  level->setValue(12);
  CHECK(doc->displacementBrush().level == 12);
  modeButton("sourceDisplacementPaintSmooth")->click();
  CHECK(doc->displacementBrush().mode == SourceDisplacementBrushMode::Smooth);
  CHECK(strength->maximum() == 1);
  CHECK(strength->value() == 0.25);
  strength->setValue(0.5);
  CHECK(doc->displacementBrush().smoothStrength == 0.5);
  CHECK(doc->displacementBrush().amount == 1);
  modeButton("sourceDisplacementPaintLower")->click();
  CHECK(doc->displacementBrush().mode == SourceDisplacementBrushMode::Lower);
  CHECK(strength->value() == 1);
  CHECK(map.modificationCount() == 0);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  modeButton("sourceDisplacementPaintRaise")->click();
  if (smoothRoomPrefix && completeAlphas)
  {
    modeButton("sourceDisplacementPaintSmooth")->click();
    strength->setValue(0.25);
    auto input = InputState{32, 32};
    input.setModifierKeys(
      ModifierKeys::CtrlCmd | ModifierKeys::Alt | ModifierKeys::Shift);
    input.mouseDown(MouseButtons::Left);
    auto picked = mdl::PickResult::byDistance();
    mdl::pick(map, vm::ray3d{{32, 32, 1000}, {0, 0, -1}}, picked);
    input.setPickResult(std::move(picked));
    auto tool = SourceDisplacementBrushTool{*doc};
    REQUIRE(static_cast<ToolController&>(tool).mouseClick(input));
    const auto painted = map.vmfScene()->serialize(map.worldNode());
    REQUIRE(painted != source);
    const auto exported = sdkFixture(sealedSmoothRoom(painted));
    const auto reopened = mdl::VmfScene::read(exported, map.worldBounds());
    REQUIRE(reopened.serialize(reopened.world()) == exported);
    auto file = std::ofstream{
      std::string{smoothRoomPrefix} + std::to_string(power) + ".vmf", std::ios::binary};
    file.write(exported.data(), std::streamsize(exported.size()));
    REQUIRE(file.good());
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
    map.redoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == painted);
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
    modeButton("sourceDisplacementPaintRaise")->click();
  }
  const auto alphaControl = std::getenv("SOURCEBROOM_ALPHA_RENDER_CONTROL") != nullptr;
  if (
    std::getenv("SOURCEBROOM_DISPLACEMENT_RENDER_CONTROL")
    || (alphaControl && completeAlphas) || smoothControl)
  {
    if (alphaControl)
    {
      modeButton("sourceDisplacementPaintBlend")->click();
      strength->setValue(1);
      REQUIRE(doc->displacementBrush().mode == SourceDisplacementBrushMode::Blend);
    }
    if (smoothControl)
    {
      modeButton("sourceDisplacementPaintSmooth")->click();
      strength->setValue(0.25);
    }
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
    auto swaps = QSignalSpy{view, &QOpenGLWidget::frameSwapped};
    const auto paint = [&] {
      const auto previous = swaps.count();
      view->update();
      REQUIRE(QTest::qWaitFor([&] { return swaps.count() > previous; }, 5000));
    };
    const auto pick = [&](const double x) {
      auto result = mdl::PickResult::byDistance();
      mdl::pick(map, vm::ray3d{{x, 32, 1000}, {0, 0, -1}}, result);
      return result;
    };
    paint();
    const auto beforeImage = view->grabFramebuffer();
    auto input = InputState{32, 32};
    input.setModifierKeys(ModifierKeys::CtrlCmd | ModifierKeys::Alt);
    input.mouseDown(MouseButtons::Left);
    input.setPickResult(pick(32));
    auto tool = SourceDisplacementBrushTool{*doc};
    auto& controller = static_cast<ToolController&>(tool);
    auto drag = controller.acceptMouseDrag(input);
    REQUIRE(drag);
    REQUIRE(map.commandProcessor().isTransactionActive());
    auto elapsed = QElapsedTimer{};
    auto times = std::vector<double>{};
    for (auto i = 0; i < 60; ++i)
    {
      const auto x = double(16 + (i % 3) * 16);
      input.mouseMove(float(i + 100), 32, 1, 0);
      input.setPickResult(pick(x));
      elapsed.start();
      REQUIRE(drag->update(input));
      paint();
      times.push_back(double(elapsed.nsecsElapsed()) / 1000000);
    }
    drag->end(input);
    CHECK_FALSE(map.commandProcessor().isTransactionActive());
    CHECK(map.modificationCount() == 61); // 61 dabs, still one outer undo command.
    const auto saved = map.vmfScene()->serialize(map.worldNode());
    CHECK(saved != source);
    if (const auto* prefix = std::getenv("SOURCEBROOM_DISPLACEMENT_SAVE_PREFIX"))
    {
      auto file = std::ofstream{
        std::string{prefix} + std::to_string(power) + ".vmf", std::ios::binary};
      const auto sdk = sdkFixture(saved);
      file.write(sdk.data(), std::streamsize(sdk.size()));
      REQUIRE(file.good()); // Owned synthetic fixture only, never a corpus input.
    }
    const auto image = view->grabFramebuffer();
    REQUIRE_FALSE(image.isNull());
    REQUIRE(image.size() == beforeImage.size());
    if (smoothControl)
    {
      CHECK(image != beforeImage);
    }
    auto pixels = size_t{0};
    auto changedSamples = size_t{0};
    const auto background = image.pixelColor(0, 0);
    for (auto y = 0; y < image.height(); y += 8)
    {
      for (auto x = 0; x < image.width(); x += 8)
      {
        pixels += image.pixelColor(x, y) != background;
        changedSamples += image.pixelColor(x, y) != beforeImage.pixelColor(x, y);
      }
    }
    CHECK(pixels > 20);
    if (smoothControl)
    {
      CHECK(changedSamples > 0);
    }
    if (const auto* prefix = std::getenv("SOURCEBROOM_DISPLACEMENT_FRAME_PREFIX"))
    {
      REQUIRE(image.save(
        QString::fromStdString(
          std::string{prefix} + std::to_string(power) + ".private.png")));
    }
    map.undoCommand();
    paint();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
    map.redoCommand();
    paint();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == saved);
    map.undoCommand();
    paint();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
    input.setPickResult(pick(32));
    auto cancel = controller.acceptMouseDrag(input);
    REQUIRE(cancel);
    paint();
    cancel->cancel();
    paint();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
    CHECK(map.modificationCount() == 0);
    std::ranges::sort(times);
    std::cout
      << (smoothControl  ? "SMOOTH_STROKE power="
          : alphaControl ? "ALPHA_STROKE power="
                         : "DISPLACEMENT_STROKE power=")
      << power << " samples=60 frame_swaps=" << swaps.count()
      << " to_frame_median_ms=" << times[times.size() / 2] << " max_ms=" << times.back()
      << " changed_samples=" << changedSamples << " nonbackground_samples=" << pixels
      << " native_undo_exact=1 cancellation_exact=1\n";
    window.hide();
  }
  REQUIRE(doc
            ->load(
              app.environmentConfig(),
              mdl::QuakeGameInfo,
              mdl::MapFormat::SourceVMF,
              vm::bbox3d{8192},
              path,
              true)
            .is_success());
  QApplication::processEvents();
  CHECK(modeButton("sourceDisplacementPaintRaise")->isChecked());
  CHECK(doc->displacementBrush().alphaAmount == 16);
  auto& preview = doc->map();
  auto* fresh =
    dynamic_cast<mdl::BrushNode*>(preview.worldNode().defaultLayer()->children().front());
  REQUIRE(fresh);
  mdl::selectBrushFaces(preview, {mdl::BrushFaceHandle{*fresh, *face}});
  QApplication::processEvents();
  // A read-only preview shows the settings, greyed out, and says why.
  CHECK(bar->wanted());
  CHECK_FALSE(radius->isEnabled());
  CHECK(
    bar->findChild<QLabel*>("sourceDisplacementPaintStatus")->text()
    == "Read-only preview");
  CHECK(preview.vmfScene()->serialize(preview.worldNode()) == source);
}
} // namespace tb::ui

namespace tb::ui
{
TEST_CASE("Source displacement compiler room shell preserves trailing editor metadata")
{
  const auto original = mdl::test::displacementCreationFixture();
  const auto before = mdl::VmfDocument::parse(original);
  REQUIRE(before.roots().size() == 2);
  REQUIRE(before.decodedKey(before.roots().back()) == "viewsettings");
  const auto room = sealedSmoothRoom(original);
  const auto after = mdl::VmfDocument::parse(room);
  REQUIRE(after.roots().size() == 4);
  CHECK(
    after.serializeEntry(after.roots()[1]) == before.serializeEntry(before.roots()[1]));
  CHECK(after.decodedKey(after.roots()[2]) == "entity");
  CHECK(after.decodedKey(after.roots()[3]) == "entity");
}

TEST_CASE(
  "Source displacement Create inspector production action and captured intent",
  "[terrain-create]")
{
  const auto power = GENERATE(size_t{2}, size_t{3}, size_t{4});
  const auto lockUv = GENERATE(false, true);
  const auto drawn = GENERATE(false, true);
  CAPTURE(power, lockUv, drawn);
  const auto gameInfo = mdl::QuakeGameInfo; // Outlives Map's borrowed reference.
  auto env = fs::TestEnvironment{};
  auto settings = Settings{env.dir()};
  auto source = mdl::test::displacementCreationFixture();
  if (drawn)
  {
    const auto document = mdl::VmfDocument::parse(source);
    auto edits = std::vector<mdl::VmfStructuralEdit>{};
    for (size_t id = 0; id < document.entries().size(); ++id)
      if (document.decodedKey(id) == "solid")
        edits.push_back({mdl::VmfStructuralEdit::Type::Remove, id, {}});
    source = document.serialize({}, edits);
  }
  const auto path = env.dir() / "create.vmf";
  std::filesystem::create_directories(path.parent_path());
  {
    auto file = std::ofstream{path, std::ios::binary};
    file << source;
    file.close();
    REQUIRE(file.good());
  }
  {
    auto file = std::ifstream{path, std::ios::binary};
    REQUIRE(file.good());
    CHECK(std::string{std::istreambuf_iterator<char>{file}, {}} == source);
  }
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto document = MapDocument::loadDocument(
    app.environmentConfig(),
    gameInfo,
    mdl::MapFormat::SourceVMF,
    vm::bbox3d{8192},
    path,
    app.taskManager(),
    app.glManager().resourceManager());
  REQUIRE(document.is_success());
  auto owned = std::move(document).value();
  auto* doc = owned.get();
  auto window = MapWindow{app, std::move(owned)};
  window.setAttribute(Qt::WA_DeleteOnClose, false);
  auto& map = doc->map();
  map.editorContext().setAlignmentLock(lockUv);
  if (drawn)
  {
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
    REQUIRE(map.selection().brushes.size() == 1);
    auto& drawnNode = *map.selection().brushes.front();
    const auto drawnFace = drawnNode.brush().findFace(vm::vec3d{0, 0, 1});
    REQUIRE(drawnFace);
    const auto drawnBytes = map.vmfScene()->serialize(map.worldNode());
    CHECK(map.vmfScene()->displacementCreationTargetBinding(drawnNode, *drawnFace));
    // Undo Draw before the independent selection/stale-intent history below.
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
    CHECK_FALSE(map.vmfScene()->displacementCreationTargetBinding(drawnNode, *drawnFace));
    map.redoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == drawnBytes);
    CHECK(map.vmfScene()->displacementCreationTargetBinding(drawnNode, *drawnFace));
    mdl::deselectAll(map);
  }
  const auto beforeCreate = map.vmfScene()->serialize(map.worldNode());
  auto* node =
    dynamic_cast<mdl::BrushNode*>(map.worldNode().defaultLayer()->children().front());
  REQUIRE(node);
  const auto face = node->brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(face);
  const auto handle = mdl::BrushFaceHandle{*node, *face};
  mdl::selectBrushFaces(map, {handle});
  QApplication::processEvents();
  auto* editor = window.findChild<FaceAttribsEditor*>();
  REQUIRE(editor);
  CHECK_FALSE(editor->findChild<QWidget*>("sourceDisplacementCreate"));
  auto* create = window.findChild<QAbstractButton*>("sourceDisplacementCreate");
  auto* combo = window.findChild<QComboBox*>("sourceDisplacementCreatePower");
  auto* paintBar = window.findChild<SourceDisplacementPaintBar*>();
  REQUIRE(paintBar);
  REQUIRE(create);
  REQUIRE(combo);
  const auto pointerEvent = [&](const QEvent::Type type) {
    const auto point = create->rect().center();
    auto event = QMouseEvent{
      type,
      QPointF{point},
      QPointF{create->mapToGlobal(point)},
      Qt::LeftButton,
      type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton,
      Qt::NoModifier};
    QApplication::sendEvent(create, &event);
  };
  const auto press = [&] {
    pointerEvent(QEvent::MouseButtonPress);
    REQUIRE(create->isDown());
  };
  const auto release = [&] {
    pointerEvent(QEvent::MouseButtonRelease);
    REQUIRE_FALSE(create->isDown());
  };
  combo->setCurrentIndex(int(power) - 2);
  QApplication::processEvents();
  REQUIRE(create->isEnabled());
  CHECK_FALSE(handle.face().sourceDisplacement());
  // A refused command still invalidates a held click, but must not leave Create
  // permanently disabled when no documentDidChange notification follows.
  press();
  auto refused = mdl::UpdateBrushFaceAttributes{};
  refused.surfaceValue = mdl::SetValue{13.0f};
  REQUIRE_FALSE(mdl::setBrushFaceAttributes(map, refused));
  CHECK_FALSE(create->isEnabled());
  release();
  REQUIRE(QTest::qWaitFor([&] { return create->isEnabled(); }));
  CHECK_FALSE(handle.face().sourceDisplacement());
  // Signals queued while disabled must not acquire delivery-time authority on
  // a newly eligible face, even when a direct power update enables the button.
  mdl::deselectAll(map);
  QApplication::processEvents();
  REQUIRE_FALSE(create->isEnabled());
  REQUIRE(QMetaObject::invokeMethod(create, "pressed", Qt::QueuedConnection));
  REQUIRE(QMetaObject::invokeMethod(create, "clicked", Qt::QueuedConnection));
  mdl::selectBrushFaces(map, {handle});
  combo->setCurrentIndex((int(power) - 1) % 3);
  REQUIRE(create->isEnabled());
  const auto countBeforeQueued = map.modificationCount();
  REQUIRE(map.commandProcessor().canUndo());
  const auto undoBeforeQueued = *map.commandProcessor().undoCommandName();
  const auto redoBeforeQueued = map.commandProcessor().canRedo();
  QApplication::processEvents();
  CHECK_FALSE(handle.face().sourceDisplacement());
  CHECK(map.vmfScene()->serialize(map.worldNode()) == beforeCreate);
  CHECK(map.modificationCount() == countBeforeQueued);
  REQUIRE(map.commandProcessor().canUndo());
  CHECK(*map.commandProcessor().undoCommandName() == undoBeforeQueued);
  CHECK(map.commandProcessor().canRedo() == redoBeforeQueued);
  combo->setCurrentIndex(int(power) - 2);
  QApplication::processEvents();
  // A raw direct pair also has no genuine down gesture.
  REQUIRE(QMetaObject::invokeMethod(create, "pressed", Qt::DirectConnection));
  REQUIRE(QMetaObject::invokeMethod(create, "clicked", Qt::DirectConnection));
  CHECK_FALSE(handle.face().sourceDisplacement());
  press();
  combo->setCurrentIndex((int(power) - 1) % 3);
  release();
  REQUIRE(QMetaObject::invokeMethod(create, "clicked", Qt::DirectConnection));
  CHECK_FALSE(handle.face().sourceDisplacement());
  combo->setCurrentIndex(int(power) - 2);
  QApplication::processEvents();
  press();
  mdl::deselectAll(map);
  mdl::selectBrushFaces(map, {handle});
  QApplication::processEvents();
  release();
  REQUIRE(QMetaObject::invokeMethod(create, "clicked", Qt::DirectConnection));
  CHECK_FALSE(handle.face().sourceDisplacement());
  REQUIRE(create->isEnabled());
  for (const auto commit : {false, true})
  {
    press();
    map.startTransaction("empty stale Create", mdl::TransactionScope::LongRunning);
    if (commit)
    {
      REQUIRE(map.commitTransaction());
    }
    else
    {
      map.cancelTransaction();
    }
    release();
    REQUIRE(QMetaObject::invokeMethod(create, "clicked", Qt::DirectConnection));
    CHECK_FALSE(handle.face().sourceDisplacement());
    QApplication::processEvents();
  }
  create->click(); // Production pressed -> fresh model admission -> native history.
  QApplication::processEvents();
  REQUIRE(handle.face().sourceDisplacement());
  CHECK(handle.face().sourceDisplacement()->power() == power);
  CHECK(paintBar->wanted()); // The new displacement is selected, so it can be painted.
  CHECK_FALSE(create->isEnabled());
  const auto created = map.vmfScene()->serialize(map.worldNode());
  const auto groundRay = vm::ray3d{{32, 32, 1000}, {0, 0, -1}};
  const auto groundBounds = vm::bbox3d{8};
  const auto createdGround = mdl::sourcePropGroundSupport(map, groundRay, groundBounds);
  REQUIRE(createdGround);
  CHECK(createdGround->nativeSideBinding == handle.face().lineNumber());
  CHECK(createdGround->position == vm::vec3d{32, 32, 72});

  if (
    const auto* prefix = std::getenv(
      drawn ? "SOURCEBROOM_DRAWN_CREATE_ROOM_PREFIX" : "SOURCEBROOM_CREATE_ROOM_PREFIX"))
  {
    // Own synthetic room produced by the inspector Create; keep editor metadata.
    const auto room = sdkFixture(sealedSmoothRoom(created));
    const auto output = std::string{prefix} + (drawn ? "-flat-power" : "-power")
                        + std::to_string(power) + ".vmf";
    const auto parent = std::filesystem::path{output}.parent_path();
    if (!parent.empty())
      std::filesystem::create_directories(parent);
    auto file = std::ofstream{output, std::ios::binary};
    file << room;
    file.close();
    REQUIRE(file.good());
  }
  doc->displacementBrush() = {16, 8};
  const auto renderControl = std::getenv("SOURCEBROOM_CREATE_RENDER_CONTROL") != nullptr;
  MapView3D* view = nullptr;
  auto beforeImage = QImage{};
  if (renderControl)
  {
    window.resize(1100, 760);
    window.show();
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
    auto swaps = QSignalSpy{view, &QOpenGLWidget::frameSwapped};
    const auto initial = swaps.count();
    view->update();
    REQUIRE(QTest::qWaitFor([&] { return swaps.count() > initial; }, 5000));
    beforeImage = view->grabFramebuffer();
    REQUIRE_FALSE(beforeImage.isNull());
  }
  // Use the actual interactive brush controller against the session-created
  // native side, not merely a direct numeric/model setter.
  auto tool = SourceDisplacementBrushTool{*doc};
  auto input = InputState{32, 32};
  input.mouseDown(MouseButtons::Left);
  input.setModifierKeys(ModifierKeys::CtrlCmd | ModifierKeys::Alt);
  const auto pick = [&] {
    auto result = mdl::PickResult::byDistance();
    mdl::pick(map, vm::ray3d{{32, 32, 1000}, {0, 0, -1}}, result);
    return result;
  };
  input.setPickResult(pick());
  auto& controller = static_cast<ToolController&>(tool);
  REQUIRE(controller.mouseClick(input));
  const auto painted = map.vmfScene()->serialize(map.worldNode());
  CHECK(painted != created);
  const auto paintedGround = mdl::sourcePropGroundSupport(map, groundRay, groundBounds);
  REQUIRE(paintedGround);
  CHECK(*paintedGround != *createdGround);
  const auto& nativePositions = handle.face().sourceDisplacement()->positions();
  const auto& centre = nativePositions.at(
    handle.face().sourceDisplacement()->size() / 2
      * handle.face().sourceDisplacement()->size()
    + handle.face().sourceDisplacement()->size() / 2);
  CHECK(centre.x() == 32);
  CHECK(centre.y() == 32);
  const auto nativeCentreHeight = centre.z();
  for (const auto& position : nativePositions)
    CHECK(position.z() <= centre.z());
  // The interior native maximum lies inside the entire enclosing prop footprint;
  // every actual triangle is affine and cannot exceed its native vertices.
  CHECK(std::abs(paintedGround->position.z() - (centre.z() + 8)) < 1e-10);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == painted);

  if (
    const auto* prefix = std::getenv(
      drawn ? "SOURCEBROOM_DRAWN_CREATE_ROOM_PREFIX" : "SOURCEBROOM_CREATE_ROOM_PREFIX"))
  {
    const auto room = sdkFixture(sealedSmoothRoom(painted));
    const auto output = std::filesystem::path{
      std::string{prefix} + "-painted-power" + std::to_string(power) + ".vmf"};
    if (!output.parent_path().empty())
      std::filesystem::create_directories(output.parent_path());
    auto file = std::ofstream{output, std::ios::binary};
    file << room;
    file.close();
    REQUIRE(file.good());
  }
  if (renderControl)
  {
    auto swaps = QSignalSpy{view, &QOpenGLWidget::frameSwapped};
    for (size_t i = 0; i < 3; ++i)
    {
      const auto previous = swaps.count();
      view->update();
      REQUIRE(QTest::qWaitFor([&] { return swaps.count() > previous; }, 5000));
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
    if (const auto* prefix = std::getenv("SOURCEBROOM_CREATE_FRAME_PREFIX"))
    {
      REQUIRE(image.save(
        QString::fromStdString(
          std::string{prefix} + std::to_string(power) + ".private.png")));
    }
    std::cout << "CREATE_VIEWPORT power=" << power
              << " changed_samples=" << changedSamples
              << " nonbackground_samples=" << nonbackgroundSamples
              << " interactive_paint=1 private_rows=1\n";
  }
  input.setPickResult(pick());
  auto drag = controller.acceptMouseDrag(input);
  REQUIRE(drag);
  drag->cancel();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == painted);
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == created);
  CHECK(mdl::sourcePropGroundSupport(map, groundRay, groundBounds) == createdGround);
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == beforeCreate);
  if (drawn)
  {
    const auto flat = mdl::sourcePropGroundSupport(map, groundRay, groundBounds);
    REQUIRE(flat);
    CHECK(flat->surface == mdl::SourcePropGroundSurface::Flat);
    CHECK_FALSE(flat->displacement);
    CHECK(flat->nativeSideBinding == node->brush().face(*face).lineNumber());
    CHECK(flat->position == vm::vec3d{32, 32, 72});
    CHECK_FALSE(map.vmfScene()->registeredDrawnDisplacementGroundBinding(*node, *face));
    CHECK_FALSE(
      map.vmfScene()->registeredTranslatedCreatedDisplacementGroundBinding(*node, *face));
  }
  map.redoCommand();
  map.redoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == painted);

  // Continue the genuine inspector-created/interactive-painted mesh through
  // ordinary native attribute and typed transform commands, without reopening.
  auto workflowBytes = std::vector<std::string>{painted};
  auto workflowCounts = std::vector<size_t>{map.modificationCount()};
  const auto step = [&](
                      const std::string& name,
                      const auto& operation,
                      const bool operationOwnsTransaction = false) {
    CAPTURE(name, power, lockUv, workflowBytes.size());
    const auto count = map.modificationCount();
    if (!operationOwnsTransaction)
    {
      map.startTransaction(name, mdl::TransactionScope::LongRunning);
    }
    operation();
    if (!operationOwnsTransaction)
    {
      REQUIRE(map.commitTransaction());
    }
    REQUIRE_FALSE(map.commandProcessor().isTransactionActive());
    REQUIRE(map.modificationCount() > count);
    workflowBytes.push_back(map.vmfScene()->serialize(map.worldNode()));
    workflowCounts.push_back(map.modificationCount());
    REQUIRE(workflowBytes.back() != workflowBytes[workflowBytes.size() - 2]);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == workflowBytes.back());
    CHECK(map.vmfScene()->document().source() == source);
  };
  step("Created terrain material", [&] {
    auto update = mdl::UpdateBrushFaceAttributes{};
    update.materialName = "dev/dev_measuregeneric01";
    REQUIRE(mdl::setBrushFaceAttributes(map, update));
  });
  step("Created terrain Valve UV", [&] {
    auto update = mdl::UpdateBrushFaceAttributes{};
    update.xOffset = mdl::SetValue{13};
    update.yOffset = mdl::SetValue{-7};
    update.xScale = mdl::SetValue{0.5f};
    update.yScale = mdl::SetValue{0.75f};
    update.rotation = mdl::SetValue{90};
    REQUIRE(mdl::setBrushFaceAttributes(map, update));
  });
  const auto move = [&](const auto& operation) {
    mdl::deselectAll(map);
    mdl::selectNodes(map, {node});
    operation();
    mdl::deselectAll(map);
    mdl::selectBrushFaces(map, {handle});
  };
  step("Created terrain translation", [&] {
    move([&] { REQUIRE(mdl::translateSelection(map, {48, 16, 8})); });
  });
  const auto translatedTop = node->brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(translatedTop);
  REQUIRE(map.vmfScene()->registeredTranslatedCreatedDisplacementGroundBinding(
    *node, *translatedTop));
  CHECK_FALSE(
    map.vmfScene()->registeredDrawnDisplacementGroundBinding(*node, *translatedTop));
  auto actualPeak = -std::numeric_limits<double>::infinity();
  for (const auto& position :
       node->brush().face(*translatedTop).sourceDisplacement()->positions())
    actualPeak = std::max(actualPeak, position.z());
  CHECK(std::abs(actualPeak - (nativeCentreHeight + 8)) < 1e-10);
  const auto translatedGround = mdl::sourcePropGroundSupport(
    map, vm::ray3d{{80, 48, 1000}, {0, 0, -1}}, groundBounds);
  REQUIRE(translatedGround);
  CHECK(std::abs(translatedGround->position.z() - (nativeCentreHeight + 16)) < 1e-10);
  CHECK(*translatedGround != *paintedGround);
  step("Created terrain proper yaw", [&] {
    move([&] {
      REQUIRE(
        mdl::rotateSelection(
          map, node->brush().bounds().center(), {0, 0, 1}, vm::to_radians(90.0)));
    });
  });
  const auto yawTop = node->brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(yawTop);
  CHECK_FALSE(map.vmfScene()->registeredTranslatedCreatedDisplacementGroundBinding(
    *node, *yawTop)); // The old translation-only observation is still strict.
  // A separately specified rectangle avoids cardinal square/diagonal clipping
  // coincidences; unchanged strict membership is allowed to refuse those ties.
  const auto yawBounds = vm::bbox3d{{-8, -3, -8}, {8, 3, 8}};
  const auto yawGround = mdl::sourcePropGroundSupport(
    map, vm::ray3d{{80, 48, 1000}, {0, 0, -1}}, yawBounds);
  if (mdl::source_prop_ground_math::compiledForAuditedPlatform())
  {
    REQUIRE(map.vmfScene()->registeredWorldZCreatedDisplacementGroundBinding(
      *node, *yawTop));
    REQUIRE(yawGround);
    const auto& positions = node->brush().face(*yawTop).sourceDisplacement()->positions();
    auto currentPeak = -std::numeric_limits<double>::infinity();
    for (const auto& p : positions)
      currentPeak = std::max(currentPeak, p.z());
    REQUIRE(currentPeak == actualPeak); // Public world-Z rotation preserves all Z.
    auto peakInside = false;
    for (const auto& p : positions)
      peakInside |= p.z() == currentPeak && p.x() >= 72 && p.x() <= 88
                    && p.y() >= 45 && p.y() <= 51;
    REQUIRE(peakInside); // Global native-vertex maximum is inside this target.
    CHECK(yawGround->position.x() == 80);
    CHECK(yawGround->position.y() == 48);
    CHECK(yawGround->position.z() >= currentPeak + 8);
    CHECK(yawGround->position.z() <= currentPeak + 8 + 0x1p-20);
    CHECK(*yawGround != *translatedGround);
  }
  else
  {
    CHECK_FALSE(yawGround);
  }
  const auto movedPick = [&] {
    auto result = mdl::PickResult::byDistance();
    mdl::pick(map, vm::ray3d{{80, 48, 1000}, {0, 0, -1}}, result);
    return result;
  };
  // Loaded terrain's uniform-scale permission must not leak into this origin.
  const auto beforeRefusals = map.vmfScene()->serialize(map.worldNode());
  const auto countBeforeRefusals = map.modificationCount();
  map.startTransaction(
    "Refused created terrain scale", mdl::TransactionScope::LongRunning);
  move([&] {
    CHECK_FALSE(mdl::scaleSelection(map, node->brush().bounds().center(), {2, 2, 2}));
  });
  map.cancelTransaction();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == beforeRefusals);
  CHECK(map.modificationCount() == countBeforeRefusals);
  step(
    "Created terrain moved interactive paint",
    [&] {
      input.setPickResult(movedPick());
      REQUIRE(controller.mouseClick(input));
    },
    true); // The real brush controller owns its captured native transaction.
  if (drawn)
  {
    for (const auto mode :
         {SourceDisplacementBrushMode::Blend, SourceDisplacementBrushMode::Level})
    {
      const auto blend = mode == SourceDisplacementBrushMode::Blend;
      auto* button = paintBar->findChild<QToolButton*>(
        blend ? "sourceDisplacementPaintBlend" : "sourceDisplacementPaintLevel");
      REQUIRE(button);
      button->click();
      QApplication::processEvents();
      REQUIRE(doc->displacementBrush().mode == mode);
      step(
        blend ? "Drawn terrain blend brush" : "Drawn terrain level brush",
        [&] {
          input.setPickResult(movedPick());
          REQUIRE(controller.mouseClick(input));
        },
        true);
      input.setPickResult(movedPick());
      auto cancelled = controller.acceptMouseDrag(input);
      REQUIRE(cancelled);
      cancelled->cancel();
      CHECK(map.vmfScene()->serialize(map.worldNode()) == workflowBytes.back());
      CHECK(map.modificationCount() == workflowCounts.back());
    }
  }
  if (renderControl)
  {
    auto swaps = QSignalSpy{view, &QOpenGLWidget::frameSwapped};
    const auto previous = swaps.count();
    view->update();
    REQUIRE(QTest::qWaitFor([&] { return swaps.count() > previous; }, 5000));
    const auto image = view->grabFramebuffer();
    REQUIRE(image.size() == beforeImage.size());
    auto changed = size_t{0};
    for (auto y = 0; y < image.height(); y += 4)
      for (auto x = 0; x < image.width(); x += 4)
        changed += image.pixelColor(x, y) != beforeImage.pixelColor(x, y);
    CHECK(changed > 0);
    std::cout << "CREATED_WORKFLOW_VIEWPORT power=" << power << " uv_lock=" << lockUv
              << " changed_samples=" << changed
              << " native_attributes=1 translated=1 yaw90=1 interactive_paint=1\n";
  }
  input.setPickResult(movedPick());
  auto movedDrag = controller.acceptMouseDrag(input);
  REQUIRE(movedDrag);
  movedDrag->cancel();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == workflowBytes.back());
  CHECK(map.modificationCount() == workflowCounts.back());
  if (
    const auto* prefix = std::getenv(
      drawn ? "SOURCEBROOM_DRAWN_CREATE_ROOM_PREFIX"
            : "SOURCEBROOM_CREATED_WORKFLOW_ROOM_PREFIX"))
  {
    const auto output = std::filesystem::path{
      std::string{prefix} + "-workflow-power" + std::to_string(power)
      + (lockUv ? "-uvlocked.vmf" : "-uvunlocked.vmf")};
    if (!output.parent_path().empty())
      std::filesystem::create_directories(output.parent_path());
    auto file = std::ofstream{output, std::ios::binary};
    file << sdkFixture(sealedSmoothRoom(workflowBytes.back()));
    file.close();
    REQUIRE(file.good());
  }
  for (size_t i = workflowBytes.size() - 1; i > 0; --i)
  {
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == workflowBytes[i - 1]);
    CHECK(map.modificationCount() == workflowCounts[i - 1]);
  }
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == created);
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == beforeCreate);
  // Draw's own exact undo/redo was checked before independent selection history.
  map.redoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == created);
  map.redoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == painted);
  for (size_t i = 1; i < workflowBytes.size(); ++i)
  {
    map.redoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == workflowBytes[i]);
    CHECK(map.modificationCount() == workflowCounts[i]);
  }
}

TEST_CASE("Source face panel keeps a visible UV mover without a divider above offsets")
{
  auto env = fs::TestEnvironment{};
  const auto source = mdl::test::displacementBrushFixture(2);
  const auto path = env.dir() / "displacement.vmf";
  {
    auto file = std::ofstream{path, std::ios::binary};
    file.write(source.data(), std::streamsize(source.size()));
    REQUIRE(file.good());
  }
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto document = MapDocument::loadDocument(
                    app.environmentConfig(),
                    mdl::QuakeGameInfo,
                    mdl::MapFormat::SourceVMF,
                    vm::bbox3d{8192},
                    path,
                    app.taskManager(),
                    app.glManager().resourceManager())
                  | kdl::value();
  auto editor = FaceAttribsEditor{app, *document};
  CHECK_FALSE(editor.findChild<QSplitter*>());
  auto* attributes = editor.findChild<QWidget*>("sourceFaceAttributesScroll");
  REQUIRE(attributes);
  editor.setAttribute(Qt::WA_DontShowOnScreen);
  editor.resize(400, 800);
  editor.show();
  const auto hide = qScopeGuard([&] { editor.hide(); });
  QApplication::processEvents(); // Laid out; an offscreen window is never exposed.

  CHECK(attributes->isVisibleTo(&editor));
  CHECK(attributes->height() >= 128);
  auto* uv = editor.findChild<UvEditor*>();
  REQUIRE(uv);
  auto* preview = uv->findChild<UvView*>();
  REQUIRE(preview);
  CHECK(uv->height() >= 200);
  CHECK(preview->isVisibleTo(&editor));
  CHECK(preview->height() >= 128);
}

TEST_CASE("Source displacement paint settings share the Shape row without resizing views")
{
  auto env = fs::TestEnvironment{};
  const auto source = mdl::test::displacementBrushFixture(2);
  const auto path = env.dir() / "displacement.vmf";
  {
    auto file = std::ofstream{path, std::ios::binary};
    file.write(source.data(), std::streamsize(source.size()));
    REQUIRE(file.good());
  }
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto document = MapDocument::loadDocument(
    app.environmentConfig(),
    mdl::QuakeGameInfo,
    mdl::MapFormat::SourceVMF,
    vm::bbox3d{8192},
    path,
    app.taskManager(),
    app.glManager().resourceManager());
  REQUIRE(document.is_success());
  auto owned = std::move(document).value();
  auto* doc = owned.get();
  auto window = MapWindow{app, std::move(owned)};
  window.setAttribute(Qt::WA_DeleteOnClose, false);
  auto& map = doc->map();

  auto* bar = window.findChild<SourceDisplacementPaintBar*>();
  REQUIRE(bar);
  const auto nativeSelection =
    std::getenv("SOURCEBROOM_DISPLACEMENT_SELECTION_CONTROL") != nullptr;
  window.setAttribute(Qt::WA_DontShowOnScreen, !nativeSelection);
  window.resize(1400, 900);
  window.show();
  const auto hide = qScopeGuard([&] { window.hide(); });
  QApplication::processEvents();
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
  const auto viewSize = view->size();
  CHECK_FALSE(bar->wanted());
  CHECK_FALSE(bar->isVisibleTo(&window)); // Nothing selected.

  auto* node =
    dynamic_cast<mdl::BrushNode*>(map.worldNode().defaultLayer()->children().front());
  REQUIRE(node);
  const auto face = node->brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(face);
  mdl::selectBrushFaces(map, {mdl::BrushFaceHandle{*node, *face}});
  // Selection may be dispatched within paintGL: never change the layout inline.
  CHECK_FALSE(bar->wanted());
  CHECK(QTest::qWaitFor([&] { return bar->wanted() && bar->isVisibleTo(&window); }));
  QApplication::processEvents();
  CHECK(bar->wanted());
  CHECK(bar->isVisibleTo(&window));
  const auto* shape = window.findChild<QWidget*>("drawShapeToolPage");
  const auto* label = window.findChild<QLabel*>("drawShapeLabel");
  REQUIRE(shape);
  REQUIRE(label);
  CHECK(shape->isAncestorOf(bar));
  CHECK(
    bar->mapTo(&window, QPoint{}).x()
    > label->mapTo(&window, QPoint{}).x() + label->width());
  CHECK(bar->mapTo(shape, QPoint{}).y() >= 0);
  CHECK(bar->mapTo(shape, QPoint{}).y() + bar->height() <= shape->height());
  CHECK(view->size() == viewSize);
  // Everything fits in the row of a 1400 wide window, also with the Level height.
  bar->findChild<QAbstractButton*>("sourceDisplacementPaintLevel")->click();
  QApplication::processEvents();
  auto geometry = std::string{};
  for (auto* widget = static_cast<QWidget*>(bar); widget; widget = widget->parentWidget())
  {
    geometry += std::string{widget->metaObject()->className()} + ":"
                + std::to_string(widget->width())
                + " hint=" + std::to_string(widget->sizeHint().width()) + " ";
  }
  INFO(geometry);
  CHECK(bar->sizeHint().width() <= bar->width());
  if (const auto* frames = std::getenv("SOURCEBROOM_PAINT_BAR_FRAME"))
  {
    bar->grab().save(QString{frames} + "/paint-bar.png");
  }
  bar->findChild<QAbstractButton*>("sourceDisplacementPaintRaise")->click();

  auto* raise = bar->findChild<QAbstractButton*>("sourceDisplacementPaintRaise");
  auto* blend = bar->findChild<QAbstractButton*>("sourceDisplacementPaintBlend");
  auto* smooth = bar->findChild<QAbstractButton*>("sourceDisplacementPaintSmooth");
  auto* wireframe = bar->findChild<QAbstractButton*>("sourceDisplacementPaintWireframe");
  auto* radius = bar->findChild<SliderField*>("sourceDisplacementPaintRadius");
  auto* strength = bar->findChild<SliderField*>("sourceDisplacementPaintStrength");
  auto* status = bar->findChild<QLabel*>("sourceDisplacementPaintStatus");
  REQUIRE(raise);
  REQUIRE(blend);
  REQUIRE(smooth);
  REQUIRE(wireframe);
  REQUIRE(radius);
  REQUIRE(strength);
  REQUIRE(status);
  CHECK(raise->isChecked());
  CHECK_FALSE(status->isVisibleTo(bar)); // Nothing to report.
  radius->setValue(40);
  strength->setValue(2);
  CHECK(doc->displacementBrush().radius == 40);
  CHECK(doc->displacementBrush().amount == 2);
  // A change made elsewhere reaches the bar.
  doc->displacementBrush().radius = 12;
  doc->displacementBrushDidChangeNotifier();
  CHECK(radius->value() == 12);

  // Each mode edits its own strength field.
  blend->click();
  CHECK(doc->displacementBrush().mode == SourceDisplacementBrushMode::Blend);
  CHECK(blend->isChecked());
  CHECK_FALSE(raise->isChecked());
  CHECK(strength->value() == doc->displacementBrush().alphaAmount);
  strength->setValue(32);
  CHECK(doc->displacementBrush().alphaAmount == 32);
  CHECK(doc->displacementBrush().amount == 2);
  smooth->click();
  CHECK(strength->maximum() == 1);
  CHECK(strength->value() == doc->displacementBrush().smoothStrength);

  // The wireframe of selected displacements is a remembered preference.
  auto& prefs = PreferenceManager::instance();
  const auto restore = qScopeGuard([&] {
    prefs.set(Preferences::ShowSourceDisplacementWireframe, true);
    prefs.saveChanges();
  });
  CHECK(wireframe->isChecked());
  wireframe->click();
  CHECK_FALSE(pref(Preferences::ShowSourceDisplacementWireframe));
  prefs.set(Preferences::ShowSourceDisplacementWireframe, true);
  prefs.saveChanges();
  CHECK(wireframe->isChecked());

  mdl::deselectAll(map);
  QApplication::processEvents();
  CHECK_FALSE(bar->isVisibleTo(&window));
  CHECK(view->size() == viewSize); // No extra row was inserted or removed.
  if (nativeSelection)
  {
    static_cast<MapView*>(view)->moveCameraToPosition(
      {32, -128, 224}, false, vm::vec3f{0, 1, -1});
    REQUIRE(QTest::qWaitFor([&] { return view->isValid(); }, 5000));
    auto swaps = QSignalSpy{view, &QOpenGLWidget::frameSwapped};
    const auto paint = [&] {
      const auto previous = swaps.count();
      view->update();
      REQUIRE(QTest::qWaitFor([&] { return swaps.count() > previous; }, 5000));
    };
    window.raise();
    window.activateWindow();
    REQUIRE(QTest::qWaitForWindowExposed(&window, 5000));
    paint();
    // Deliver selection changes inside Qt's native composition callback, when GL
    // textures must remain alive until the composition has returned. This covers
    // the reentrant layout hazard without injecting global keyboard state.
    auto selectDuringCompose = false;
    const auto composition =
      QObject::connect(view, &QOpenGLWidget::aboutToCompose, &window, [&] {
        if (std::exchange(selectDuringCompose, false))
        {
          mdl::selectBrushFaces(map, {mdl::BrushFaceHandle{*node, *face}});
          CHECK_FALSE(bar->wanted());
        }
      });
    const auto disconnect = qScopeGuard([&] { QObject::disconnect(composition); });
    for (auto i = 0; i < 30; ++i)
    {
      CAPTURE(i);
      selectDuringCompose = true;
      paint();
      REQUIRE_FALSE(selectDuringCompose);
      REQUIRE(QTest::qWaitFor([&] { return bar->wanted(); }));
      CHECK(view->size() == viewSize);
      mdl::deselectAll(map);
      REQUIRE(QTest::qWaitFor([&] { return !bar->wanted(); }));
      paint();
    }
    std::cout << "DISPLACEMENT_SELECTION frames=" << swaps.count()
              << " cycles=30 viewport_size_stable=1\n";
  }
  CHECK(map.modificationCount() == 0);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
}

TEST_CASE("Source displacement paint settings stay away from other selections")
{
  auto env = fs::TestEnvironment{};
  const auto source = mdl::test::displacementCreationFixture();
  const auto path = env.dir() / "plain.vmf";
  {
    auto file = std::ofstream{path, std::ios::binary};
    file.write(source.data(), std::streamsize(source.size()));
    REQUIRE(file.good());
  }
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto document = MapDocument::loadDocument(
    app.environmentConfig(),
    mdl::QuakeGameInfo,
    mdl::MapFormat::SourceVMF,
    vm::bbox3d{8192},
    path,
    app.taskManager(),
    app.glManager().resourceManager());
  REQUIRE(document.is_success());
  auto owned = std::move(document).value();
  auto* doc = owned.get();
  auto window = MapWindow{app, std::move(owned)};
  window.setAttribute(Qt::WA_DeleteOnClose, false);
  auto& map = doc->map();
  const auto* screenshot = std::getenv("SOURCEBROOM_DISPLACEMENT_LAYOUT_SCREENSHOT");
  window.setAttribute(Qt::WA_DontShowOnScreen, screenshot == nullptr);
  window.resize(1600, 900);
  window.show();
  const auto hide = qScopeGuard([&] { window.hide(); });
  QApplication::processEvents();
  auto* bar = window.findChild<QWidget*>("sourceDisplacementPaintBar");
  REQUIRE(bar);
  CHECK_FALSE(bar->isVisibleTo(&window));

  // An ordinary creatable face shows Create on the same Shape row.
  auto* node =
    dynamic_cast<mdl::BrushNode*>(map.worldNode().defaultLayer()->children().front());
  REQUIRE(node);
  const auto face = node->brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(face);
  mdl::selectBrushFaces(map, {mdl::BrushFaceHandle{*node, *face}});
  QApplication::processEvents();
  CHECK(bar->isVisibleTo(&window));

  auto* create = bar->findChild<QAbstractButton*>("sourceDisplacementCreate");
  REQUIRE(create);
  CHECK(create->isVisibleTo(&window));
  CHECK(create->isEnabled());
  CHECK_FALSE(bar->findChild<QWidget*>("sourceDisplacementPaintRaise")->isVisibleTo(bar));
  auto* inspectorSplit = window.findChild<QSplitter*>("FaceInspector_Splitter");
  REQUIRE(inspectorSplit);
  CHECK(inspectorSplit->count() == 2);
  CHECK_FALSE(inspectorSplit->isCollapsible(0));
  auto* uv = window.findChild<UvEditor*>();
  REQUIRE(uv);
  CHECK(uv->height() >= 200);
  REQUIRE(uv->findChild<UvView*>());
  CHECK(uv->findChild<UvView*>()->height() >= 128);
  CHECK_FALSE(uv->parentWidget()->findChild<QSplitter*>());
  auto* power = bar->findChild<QComboBox*>("sourceDisplacementCreatePower");
  REQUIRE(power);
  CHECK(power->width() <= 70);
  CHECK(create->width() <= 100);
  CHECK(create->mapTo(bar, QPoint{}).x() + create->width() <= 260);
  CHECK(bar->width() > create->mapTo(bar, QPoint{}).x() + create->width() + 100);
  if (screenshot)
  {
    REQUIRE(QTest::qWaitForWindowExposed(&window, 5000));
    REQUIRE(window.grab().save(QString::fromLocal8Bit(screenshot)));
  }

  // A displacement made from the selected face is selected, and so can be painted;
  // with nothing selected the settings go away again.
  REQUIRE(mdl::createSourceDisplacement(map, 2));
  QApplication::processEvents();
  CHECK(bar->isVisibleTo(&window));
  mdl::deselectAll(map);
  QApplication::processEvents();
  CHECK_FALSE(bar->isVisibleTo(&window));
}

TEST_CASE("Source displacement paint bar keeps finer settings and explains refusals")
{
  auto env = fs::TestEnvironment{};
  // Hammer's unmoved vertices: "0 0 0" normals at distance 0, and no alpha rows.
  auto source = mdl::test::displacementBrushFixture(2);
  for (auto at = source.find("0 0 1 "); at != std::string::npos;
       at = source.find("0 0 1 ", at))
  {
    source.replace(at, 6, "0 0 0 ");
  }
  const auto alphas = source.find("alphas {");
  REQUIRE(alphas != std::string::npos);
  source.erase(alphas, source.find("offsets {") - alphas);
  const auto path = env.dir() / "displacement.vmf";
  {
    auto file = std::ofstream{path, std::ios::binary};
    file.write(source.data(), std::streamsize(source.size()));
    REQUIRE(file.good());
  }
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto document = MapDocument::loadDocument(
    app.environmentConfig(),
    mdl::QuakeGameInfo,
    mdl::MapFormat::SourceVMF,
    vm::bbox3d{8192},
    path,
    app.taskManager(),
    app.glManager().resourceManager());
  REQUIRE(document.is_success());
  auto owned = std::move(document).value();
  auto* doc = owned.get();
  auto window = MapWindow{app, std::move(owned)};
  window.setAttribute(Qt::WA_DeleteOnClose, false);
  auto& map = doc->map();
  auto* node =
    dynamic_cast<mdl::BrushNode*>(map.worldNode().defaultLayer()->children().front());
  REQUIRE(node);
  const auto face = node->brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(face);
  mdl::selectBrushFaces(map, {mdl::BrushFaceHandle{*node, *face}});
  QApplication::processEvents();

  auto* bar = window.findChild<QWidget*>("sourceDisplacementPaintBar");
  REQUIRE(bar);
  auto* radius = bar->findChild<SliderField*>("sourceDisplacementPaintRadius");
  auto* strength = bar->findChild<SliderField*>("sourceDisplacementPaintStrength");
  auto* level = bar->findChild<SliderField*>("sourceDisplacementPaintLevel");
  auto* status = bar->findChild<QLabel*>("sourceDisplacementPaintStatus");
  REQUIRE(radius);
  REQUIRE(strength);
  REQUIRE(level);
  REQUIRE(status);
  const auto modeButton = [&](const char* name) {
    auto* button = bar->findChild<QAbstractButton*>(name);
    REQUIRE(button);
    return button;
  };

  // Clicking these must leave keyboard focus, and so activation, with the map view.
  CHECK(
    bar->findChild<QAbstractButton*>("sourceDisplacementPaintWireframe")->focusPolicy()
    == Qt::NoFocus);
  for (const auto* name :
       {"sourceDisplacementPaintRaise",
        "sourceDisplacementPaintLower",
        "sourceDisplacementPaintLevel",
        "sourceDisplacementPaintSmooth",
        "sourceDisplacementPaintBlend"})
  {
    CAPTURE(name);
    CHECK(modeButton(name)->focusPolicy() == Qt::NoFocus);
  }

  // Settings kept at a finer precision survive edits of other fields on the bar.
  doc->displacementBrush().radius = 12.345;
  doc->displacementBrush().amount = 2.125;
  doc->displacementBrush().level = 0.004;
  doc->displacementBrushDidChangeNotifier();
  modeButton("sourceDisplacementPaintSmooth")->click();
  modeButton("sourceDisplacementPaintLevel")->click();
  CHECK(doc->displacementBrush().radius == 12.345);
  CHECK(doc->displacementBrush().amount == 2.125);
  CHECK(doc->displacementBrush().level == 0.004);
  level->setValue(3);
  CHECK(doc->displacementBrush().level == 3);
  CHECK(doc->displacementBrush().radius == 12.345);
  CHECK(doc->displacementBrush().amount == 2.125);

  // The radius cannot be stepped or typed down to a value the brush refuses.
  CHECK(radius->minimum() > 0);
  radius->setValue(0);
  CHECK(doc->displacementBrush().radius == radius->minimum());
  radius->setValue(300);
  CHECK(doc->displacementBrush().radius == 300);

  // Unset native normals at distance 0 can be raised, levelled and smoothed.
  modeButton("sourceDisplacementPaintRaise")->click();
  CHECK(status->text().isEmpty());
  strength->setValue(6);
  CHECK(doc->displacementBrush().amount == 6);
  modeButton("sourceDisplacementPaintSmooth")->click();
  CHECK(status->text().isEmpty());
  // Without blend rows a stroke would do nothing; the bar says so beforehand.
  modeButton("sourceDisplacementPaintBlend")->click();
  CHECK(status->text().contains("1 of 1 selected have no blend data"));
  modeButton("sourceDisplacementPaintRaise")->click();
  CHECK_FALSE(status->text().contains("no blend data"));

  // Mutable document settings cannot turn a refresh into an out-of-bounds access.
  for (const auto invalid : {-1, 99})
  {
    doc->displacementBrush().mode = static_cast<SourceDisplacementBrushMode>(invalid);
    doc->displacementBrushDidChangeNotifier();
    CHECK_FALSE(modeButton("sourceDisplacementPaintRaise")->isEnabled());
    CHECK(status->text() == "Unsupported paint mode");
  }
  doc->displacementBrush().mode = SourceDisplacementBrushMode::Raise;
  doc->displacementBrushDidChangeNotifier();
  CHECK(modeButton("sourceDisplacementPaintRaise")->isEnabled());
  CHECK(status->text().isEmpty());

  CHECK(map.modificationCount() == 0);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
}
} // namespace tb::ui

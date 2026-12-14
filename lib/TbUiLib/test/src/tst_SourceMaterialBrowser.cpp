/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <QAction>
#include <QApplication>
#include <QElapsedTimer>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QOpenGLContext>
#include <QOpenGLFunctions_2_1>
#include <QOpenGLVersionFunctionsFactory>
#include <QPointer>
#include <QPushButton>
#include <QScopeGuard>
#include <QScrollArea>
#include <QScrollBar>
#include <QSettings>
#include <QSignalSpy>
#include <QTest>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>

#include "base/PreferenceManager.h"
#include "fs/TestEnvironment.h"
#include "gl/GlManager.h"
#include "gl/Material.h"
#include "gl/MaterialCollection.h"
#include "gl/MaterialManager.h"
#include "gl/ResourceManager.h"
#include "gl/Texture.h"
#include "mdl/BrushFace.h"
#include "mdl/BrushFaceHandle.h"
#include "mdl/BrushNode.h"
#include "mdl/GameConfigFixture.h"
#include "mdl/LayerNode.h"
#include "mdl/LoadMaterialCollections.h"
#include "mdl/Map.h"
#include "mdl/Map_Assets.h"
#include "mdl/Map_Geometry.h"
#include "mdl/Map_Nodes.h"
#include "mdl/Map_Selection.h"
#include "mdl/ParseGameConfig.h"
#include "mdl/SelectionChange.h"
#include "mdl/SourceContent.h"
#include "mdl/TransactionScope.h"
#include "mdl/VmfScene.h"
#include "mdl/WorldNode.h"
#include "prefs/Preferences.h"
#include "ui/AppControllerFixture.h"
#include "ui/FaceInspector.h"
#include "ui/GameListBox.h"
#include "ui/GamesPreferencePane.h"
#include "ui/GlQt.h"
#include "ui/MapDocument.h"
#include "ui/MaterialBrowser.h"
#include "ui/MaterialBrowserView.h"
#include "ui/SourceMaterialBrowser.h"
#include "ui/UvEditor.h"
#include "ui/UvView.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <set>
#include <string>
#include <thread>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

namespace tb::ui
{
namespace
{
class PickerSettings
{
  QSettings::Format m_previous = QSettings::defaultFormat();

public:
  explicit PickerSettings(const std::filesystem::path& path)
  {
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(
      QSettings::IniFormat, QSettings::UserScope, QString::fromStdString(path.string()));
    QSettings::setPath(
      QSettings::IniFormat,
      QSettings::SystemScope,
      QString::fromStdString(path.string()));
  }
  ~PickerSettings() { QSettings::setDefaultFormat(m_previous); }
};
std::string cube()
{
  auto text = std::string{"world { id 1 classname worldspawn solid { id 2\n"};
  // VMF winding and face-plane axes follow the authored Source starter fixture.
  const auto planes = std::array{
    "(0 0 0) (0 64 0) (0 64 64)",
    "(64 64 0) (64 0 0) (64 0 64)",
    "(64 0 0) (0 0 0) (0 0 64)",
    "(0 64 0) (64 64 0) (64 64 64)",
    "(0 0 0) (64 0 0) (64 64 0)",
    "(0 0 64) (0 64 64) (64 64 64)"};
  auto id = 3;
  for (const auto* plane : planes)
  {
    const auto axes = id < 5   ? "uaxis \"[0 1 0 0] 0.25\" vaxis \"[0 0 -1 0] 0.25\""
                      : id < 7 ? "uaxis \"[1 0 0 0] 0.25\" vaxis \"[0 0 -1 0] 0.25\""
                               : "uaxis \"[1 0 0 0] 0.25\" vaxis \"[0 -1 0 0] 0.25\"";
    text += "side { id " + std::to_string(id++) + " plane \"" + plane
            + "\" material brick/base " + axes
            + " rotation 0 lightmapscale 16 smoothing_groups 0 }\n";
  }
  return text + "} }\n";
}
const mdl::GameInfo& syntheticMaterialGameInfo()
{
  // Map borrows this immutable configuration, including across document reloads.
  static const auto info = [] {
    auto result = mdl::QuakeGameInfo;
    result.gameConfig.materialConfig.palette.clear();
    result.gameConfig.materialConfig.shaderSearchPath.clear();
    result.gameConfig.materialConfig.extensions = {".vmt"};
    return result;
  }();
  return info;
}
void certifySyntheticCatalogue(mdl::Map& map)
{
  // Valve swatch and preservation-only fixtures are intentionally not Source
  // authoring contexts. Never weaken the production commit guards to seed them.
  if (
    map.worldNode().mapFormat() != mdl::MapFormat::SourceVMF
    || map.isReadOnlyVmfPreview())
  {
    return;
  }
  if (!map.sourceMaterialCatalogueCurrent())
  {
    // Test-owned catalogues enter via a successful complete production replacement,
    // not by treating folder/did notifications as discovery certificates.
    const auto committed = map.commitSourceMaterialCatalogue(
      mdl::PreparedSourceMaterialPaths{map.gameInfo().gameConfig.materialConfig, {}},
      map.materialManager().catalogueRevision());
    INFO(
      "Synthetic certification result: "
      << (committed.is_success() ? std::string{"success"}
                                 : std::get<Error>(committed.error()).msg));
    REQUIRE(committed.is_success());
  }
}
void materials(mdl::Map& map)
{
  certifySyntheticCatalogue(map);
  auto values = std::vector<gl::Material>{};
  for (const auto* name : {"brick/base", "brick/nested/red_wall", "tools/toolsnodraw"})
  {
    values.emplace_back(name, gl::createTextureResource(gl::Texture{1, 1}));
  }
  auto collections = std::vector<gl::MaterialCollection>{};
  collections.emplace_back("materials", std::move(values));
  map.materialManager().setMaterialCollections(std::move(collections));
}
void manyMaterials(
  mdl::Map& map, const std::size_t count, const std::string& prefix = "bulk")
{
  certifySyntheticCatalogue(map);
  map.materialManager().clear();
  auto values = std::vector<gl::Material>{};
  values.reserve(count);
  for (auto i = std::size_t{0}; i < count; ++i)
  {
    values.emplace_back(
      prefix + "/folder" + std::to_string(i) + "/leaf",
      gl::createTextureResource(gl::Texture{1, 1}));
  }
  auto collections = std::vector<gl::MaterialCollection>{};
  collections.emplace_back("materials", std::move(values));
  map.materialManager().setMaterialCollections(std::move(collections));
}
template <typename T>
T* child(QWidget& widget, const char* name)
{
  auto* result = widget.findChild<T*>(name);
  REQUIRE(result);
  return result;
}
} // namespace

TEST_CASE(
  "Source shared folders",
  "[source-catalogue-folders]")
{
  const auto* control = std::getenv("SOURCEBROOM_FOLDER_INDEX_CONTROL");
  const auto profiling = control && std::string{control} == "1";
  const auto count = profiling ? size_t{32768} : size_t{256};
  auto deep = std::string{"shared"};
  for (auto i = 0; i < 16; ++i)
  {
    deep += "/level" + std::to_string(i);
  }
  auto names = std::vector<std::string>{
    "root_surface",
    "brick/base",
    deep + "/seed",
    deep + "/child/leaf",
    "shared/direct",
    "shared/prefix/leaf",
    "shared/prefix2/leaf",
    "shared2/neighbor",
    "SHARED/Upper/leaf"};
  for (auto parent = std::filesystem::path{deep}; !parent.empty();
       parent = parent.parent_path())
  {
    names.push_back(parent.generic_string() + "/direct_surface");
  }
  for (auto i = size_t{0}; i < count; ++i)
  {
    names.push_back(deep + "/texture_" + std::to_string(i));
  }
  auto expected = std::set<std::string>{};
  for (const auto& name : names)
  {
    // Independent full parent traversal: deliberately never stops at duplicates.
    for (auto parent = std::filesystem::path{name}.parent_path(); !parent.empty();
         parent = parent.parent_path())
    {
      expected.insert(parent.generic_string());
    }
  }
  REQUIRE(std::set<std::string>{names.begin(), names.end()}.size() == names.size());
  auto env = fs::TestEnvironment{};
  auto settings = PickerSettings{env.dir()};
  auto nativeText = cube();
  const auto solid = nativeText.find(" solid {");
  REQUIRE(solid != std::string::npos);
  // Load collection intent before installing synthetic resources. Changing that
  // property afterward binds live faces to the old manager's material objects.
  nativeText.insert(solid, " _tb_textures \"materials/enabled\" ");
  env.createFile("shared-folders.vmf", nativeText);
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto document = MapDocument::loadDocument(
                    app.environmentConfig(),
                    syntheticMaterialGameInfo(),
                    mdl::MapFormat::SourceVMF,
                    vm::bbox3d{8192},
                    env.dir() / "shared-folders.vmf",
                    app.taskManager(),
                    app.glManager().resourceManager())
                  | kdl::value();
  auto& map = document->map();
  map.setIsCommandCollationEnabled(false);
  certifySyntheticCatalogue(map);
  const auto replace = [&](const std::vector<std::string>& enabled) {
    map.materialManager().clear();
    auto values = std::vector<gl::Material>{};
    values.reserve(enabled.size());
    for (const auto& name : enabled)
    {
      values.emplace_back(name, gl::createTextureResource(gl::Texture{1, 1}));
    }
    auto disabled = std::vector<gl::Material>{};
    disabled.emplace_back(
      "disabled/must/not/appear", gl::createTextureResource(gl::Texture{1, 1}));
    auto collections = std::vector<gl::MaterialCollection>{};
    collections.emplace_back("materials/enabled", std::move(values));
    collections.emplace_back("materials/disabled", std::move(disabled));
    map.materialManager().setMaterialCollections(std::move(collections));
  };
  replace({"brick/base", deep + "/seed", "root_surface"});
  REQUIRE(
    mdl::enabledMaterialCollections(map)
    == std::vector<std::filesystem::path>{"materials/enabled"});
  mdl::selectNodes(map, map.worldNode().defaultLayer()->children());
  const auto before = map.vmfScene()->serialize(map.worldNode());
  const auto undoBefore = map.canUndoCommand();
  auto owner = QWidget{};
  auto picker = SourceMaterialBrowser{app, *document, &owner};
  picker.selectMaterialName("brick/base");
  auto* folders = child<QTreeWidget>(picker, "sourceMaterialFolders");
  auto* cancel = child<QPushButton>(picker, "sourceMaterialCatalogueCancel");
  auto* apply = child<QPushButton>(picker, "sourceMaterialApply");
  auto* use = child<QPushButton>(picker, "sourceMaterialUse");
  REQUIRE_FALSE(cancel->isEnabled());
  auto* selected = static_cast<QTreeWidgetItem*>(nullptr);
  const auto find = [&](auto&& self, QTreeWidgetItem* parent) -> void {
    if (parent->data(0, Qt::UserRole).toString() == QString::fromStdString(deep))
    {
      selected = parent;
    }
    for (auto i = 0; i < parent->childCount(); ++i)
    {
      self(self, parent->child(i));
    }
  };
  REQUIRE(folders->topLevelItemCount() == 1);
  find(find, folders->topLevelItem(0));
  REQUIRE(selected);
  folders->setCurrentItem(selected);
  picker.selectMaterialName(deep + "/seed");
  REQUIRE(apply->isEnabled());
  apply->pressed();
  document->materialCollectionsWillChangeNotifier();
  replace(names);
  auto published = QSignalSpy{folders->model(), &QAbstractItemModel::rowsInserted};
  auto heartbeat = QTimer{};
  auto ticks = size_t{0};
  auto heartbeatWhilePending = false;
  QObject::connect(&heartbeat, &QTimer::timeout, &picker, [&] {
    ++ticks;
    heartbeatWhilePending = heartbeatWhilePending || cancel->isEnabled();
  });
  heartbeat.start(0);
  auto elapsed = QElapsedTimer{};
  elapsed.start();
  document->materialCollectionsDidChangeNotifier();
  REQUIRE(cancel->isEnabled());
  CHECK_FALSE(folders->isEnabled());
  CHECK_FALSE(apply->isEnabled());
  CHECK_FALSE(use->isEnabled());
  CHECK(published.count() == 0);
  CHECK(folders->topLevelItem(0)->text(0) == "All materials (3)");
  while (cancel->isEnabled() && elapsed.elapsed() < 30000)
  {
    QApplication::processEvents(QEventLoop::AllEvents, 1);
  }
  const auto milliseconds = double(elapsed.nsecsElapsed()) / 1e6;
  heartbeat.stop();
  REQUIRE_FALSE(cancel->isEnabled());
  CHECK(heartbeatWhilePending);
  CHECK(published.count() == 1);
  REQUIRE(folders->topLevelItemCount() == 1);
  auto* root = folders->topLevelItem(0);
  CHECK(root->text(0) == QString{"All materials (%1)"}.arg(qulonglong(names.size())));
  auto actual = std::set<std::string>{};
  const auto collect = [&](auto&& self, QTreeWidgetItem* parent) -> void {
    for (auto i = 0; i < parent->childCount(); ++i)
    {
      auto* item = parent->child(i);
      const auto name = item->data(0, Qt::UserRole).toString().toStdString();
      CHECK(actual.insert(name).second);
      const auto path = std::filesystem::path{name};
      CHECK(
        path.parent_path().generic_string()
        == parent->data(0, Qt::UserRole).toString().toStdString());
      CHECK(item->text(0) == QString::fromStdString(path.filename().generic_string()));
      self(self, item);
    }
  };
  collect(collect, root);
  CHECK(actual == expected);
  REQUIRE(folders->currentItem());
  CHECK(
    folders->currentItem()->data(0, Qt::UserRole).toString()
    == QString::fromStdString(deep));
  apply->clicked(); // The old pre-refresh press must not revive after publication.
  CHECK(map.vmfScene()->serialize(map.worldNode()) == before);
  CHECK(map.canUndoCommand() == undoBefore);
  if (profiling)
  {
    std::cout << "A576_MATERIAL_FOLDERS materials=" << names.size()
              << " folders=" << actual.size() << " phase_ms=" << milliseconds
              << " heartbeat_ticks=" << ticks
              << " complete_parity=1 disabled_excluded=1 selection_restored=1 "
                 "stale_no_action=1\n";
  }
}

TEST_CASE("Source game preferences exclude legacy game profiles")
{
  auto fixture = AppControllerFixture{[](const WriteGameConfig& write) {
    for (const auto* name : {"Source-CSS", "Source-Momentum", "Source-Generic", "Quake"})
    {
      const auto path =
        std::filesystem::path{TB_SOURCE_PROFILE_DIR} / name / "GameConfig.cfg";
      auto file = std::ifstream{path};
      REQUIRE(file.good());
      const auto text = std::string{std::istreambuf_iterator<char>{file}, {}};
      write(name, text, std::nullopt, std::nullopt);
    }
  }};
  auto& app = fixture.appController();
  auto complete = GameListBox{app};
  REQUIRE(complete.count() == 4); // The legacy fixture is genuinely available.
  auto preferences = GamesPreferencePane{app, nullptr};
  auto* list = preferences.findChild<GameListBox*>();
  REQUIRE(list);
  REQUIRE(list->count() == 3);
  for (auto row = 0; row < list->count(); ++row)
  {
    list->selectGame(size_t(row));
    const auto* info = list->selectedGameInfo();
    REQUIRE(info);
    CHECK(std::ranges::any_of(info->gameConfig.fileFormats, [](const auto& format) {
      return format.format == "Source VMF";
    }));
  }
}

TEST_CASE("Shipped Source profiles parse with native new-brush UV defaults")
{
  for (const auto& profile : mdl::sourceGameProfiles())
  {
    const auto path = std::filesystem::path{TB_SOURCE_PROFILE_DIR}
                      / profile.configDirectory / "GameConfig.cfg";
    auto file = std::ifstream{path};
    REQUIRE(file.good());
    const auto text = std::string{std::istreambuf_iterator<char>{file}, {}};
    const auto result = mdl::parseGameConfig(text, path);
    REQUIRE(result.is_success());
    CHECK((result | kdl::value()).name == profile.name);
    CHECK(
      (result | kdl::value()).faceAttribsConfig.defaultUvAttributes.scale
      == vm::vec2f{0.25f, 0.25f});
  }
}

TEST_CASE("Source material search combines a real folder boundary with all search terms")
{
  CHECK(materialMatchesFilter("Brick/Red_Wall", "brick", "RED wall", true));
  CHECK(materialMatchesFilter("brick/nested/red_wall", "brick/", "wall\tred", true));
  CHECK_FALSE(materialMatchesFilter("brickish/red_wall", "brick", "", true));
  CHECK_FALSE(materialMatchesFilter("brick", "brick", "", true));
  CHECK_FALSE(materialMatchesFilter("brick/red_floor", "brick", "red wall", true));
  CHECK(
    materialMatchesFilter("brick/red_floor", "", "red wall", false)); // Legacy OR search.
  CHECK(materialMatchesFilter("tools/toolsnodraw", "", " \t ", true));
  CHECK_FALSE(materialMatchesFilter("tools/toolsnodraw", "brick", "", true));
  CHECK(materialMatchesFilter("brick/nested/red_wall", "brick/nested", "", true));
  CHECK(materialMatchesFilter(
    "brick/nested/red_wall", "BRICK/NESTED/", " red\r\nwall\tred ", true));
  CHECK(materialMatchesFilter("brick/nested/red_wall", "", "", false));
  CHECK(materialMatchesFilter("brick/nested/red_wall", "", "   ", false));
  CHECK_FALSE(materialMatchesFilter("brick/nested/red_wall", "", "\t\r\n", false));
  CHECK_FALSE(materialMatchesFilter("brick/nested/red_wall", "", "red\twall", false));
  CHECK_FALSE(materialMatchesFilter("brick/nested/red_wall", "", "red\rwall", false));
  CHECK_FALSE(materialMatchesFilter("brick/nested/red_wall", "", "red\nwall", false));
  CHECK_FALSE(materialMatchesFilter("brick/nested/red_wall", "", "red unknown", true));
  CHECK(materialMatchesFilter("brick/nested/red_wall", "", "unknown red", false));
  CHECK_FALSE(materialMatchesFilter("brick/nested/red_wall", "brick/nest", "", true));
  // kdl preserves escaped delimiters in tokens; extraction must not unescape them.
  CHECK_FALSE(materialMatchesFilter("brick/red_wall", "", "red\\ wall", true));
}

TEST_CASE("Source material picker stages names and applies only explicit fresh intent")
{
  auto env = fs::TestEnvironment{};
  auto settings = PickerSettings{env.dir()};
  env.createFile("cube.vmf", cube());
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto document = MapDocument::loadDocument(
                    app.environmentConfig(),
                    syntheticMaterialGameInfo(),
                    mdl::MapFormat::SourceVMF,
                    vm::bbox3d{8192},
                    env.dir() / "cube.vmf",
                    app.taskManager(),
                    app.glManager().resourceManager())
                  | kdl::value();
  auto& map = document->map();
  map.setIsCommandCollationEnabled(false);
  materials(map);
  auto* brush =
    dynamic_cast<mdl::BrushNode*>(map.worldNode().defaultLayer()->children().front());
  REQUIRE(brush);
  mdl::selectNodes(map, {brush});
  const auto original = map.vmfScene()->serialize(map.worldNode());
  map.setCurrentMaterialName("brick/base");
  auto owner = QWidget{};
  auto picker = SourceMaterialBrowser{app, *document, &owner};
  auto* apply = child<QPushButton>(picker, "sourceMaterialApply");
  auto* use = child<QPushButton>(picker, "sourceMaterialUse");
  CHECK(child<QLineEdit>(picker, "sourceMaterialPath")->text() == "brick/base");
  picker.selectMaterialName("brick/nested/red_wall");
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  CHECK(
    child<QLineEdit>(picker, "sourceMaterialPath")->text() == "brick/nested/red_wall");
  auto* folders = child<QTreeWidget>(picker, "sourceMaterialFolders");
  REQUIRE(folders->topLevelItemCount() == 1);
  CHECK(folders->topLevelItem(0)->text(0) == "All materials (3)");
  CHECK(folders->topLevelItem(0)->childCount() == 2);
  REQUIRE(apply->isEnabled());
  SECTION(
    "pinstripe requires explicit fresh faces and rejects a whole brush or two sides")
  {
    auto* pinstripe = child<QPushButton>(picker, "sourceMaterialPinstripe");
    CHECK_FALSE(pinstripe->isEnabled());
    mdl::deselectAll(map);
    mdl::selectBrushFaces(map, {{*brush, 0}, {*brush, 1}});
    picker.selectMaterialName("brick/nested/red_wall");
    REQUIRE(pinstripe->isEnabled());
    pinstripe->pressed();
    picker.selectMaterialName("tools/toolsnodraw");
    pinstripe->clicked();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    pinstripe->click();
    CHECK(child<QLabel>(picker, "sourceMaterialStatus")->text().contains("open strip"));
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  }
  SECTION("explicit apply is undoable and repeated apply never clears material")
  {
    apply->click();
    for (const auto& face : brush->brush().faces())
    {
      CHECK(face.materialName() == "brick/nested/red_wall");
    }
    const auto after = map.vmfScene()->serialize(map.worldNode());
    apply->click();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == after);
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  }
  SECTION("use for new brushes does not paint selected faces")
  {
    use->click();
    CHECK(map.currentMaterialName() == "brick/nested/red_wall");
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  }
  SECTION("a changed selection or staged name invalidates an earlier press")
  {
    apply->pressed();
    mdl::deselectAll(map);
    apply->clicked();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    CHECK_FALSE(apply->isEnabled());
    mdl::selectNodes(map, {brush});
    apply->pressed();
    picker.selectMaterialName("tools/toolsnodraw");
    apply->clicked();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    apply->click();
    CHECK(brush->brush().face(0).materialName() == "tools/toolsnodraw");
    map.undoCommand();
  }
  SECTION("no-op filters retain selection and intent while real changes invalidate")
  {
    auto* browser = picker.findChild<MaterialBrowser*>();
    REQUIRE(browser);
    auto changed = QSignalSpy{browser, &MaterialBrowser::filterChanged};
    apply->pressed();
    browser->setFilterText("");
    browser->setMaterialFolder("");
    CHECK(changed.isEmpty());
    CHECK(apply->isEnabled());
    CHECK(
      child<QLineEdit>(picker, "sourceMaterialPath")->text() == "brick/nested/red_wall");
    apply->clicked();
    CHECK(brush->brush().face(0).materialName() == "brick/nested/red_wall");
    map.undoCommand();
    apply->pressed();
    browser->setFilterText("red");
    CHECK(changed.size() == 1);
    apply->clicked();
    CHECK_FALSE(apply->isEnabled());
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  }
  SECTION("no mutation inside another transaction or with an unavailable material")
  {
    apply->pressed();
    map.startTransaction("Other edit", mdl::TransactionScope::LongRunning);
    apply->clicked();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    map.cancelTransaction();
    picker.selectMaterialName("missing/not_loaded");
    CHECK_FALSE(apply->isEnabled());
    CHECK_FALSE(use->isEnabled());
  }
  SECTION("content invalidation does not retain an asset pointer")
  {
    map.materialManager().clear();
    document->materialCollectionsDidChangeNotifier();
    CHECK_FALSE(apply->isEnabled());
    CHECK_FALSE(use->isEnabled());
    CHECK(folders->topLevelItem(0)->text(0) == "All materials (0)");
  }
}

TEST_CASE("Source material window reuses one document owner and closes on reload")
{
  auto env = fs::TestEnvironment{};
  auto settings = PickerSettings{env.dir()};
  env.createFile("cube.vmf", cube());
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto document = MapDocument::loadDocument(
                    app.environmentConfig(),
                    syntheticMaterialGameInfo(),
                    mdl::MapFormat::SourceVMF,
                    vm::bbox3d{8192},
                    env.dir() / "cube.vmf",
                    app.taskManager(),
                    app.glManager().resourceManager())
                  | kdl::value();
  materials(document->map());
  auto owner = QWidget{};
  auto* picker = showSourceMaterialBrowser(app, *document, &owner);
  REQUIRE(picker);
  CHECK_FALSE(picker->isModal());
  CHECK(showSourceMaterialBrowser(app, *document, &owner) == picker);
  picker->close();
  CHECK(showSourceMaterialBrowser(app, *document, &owner) == picker);
  REQUIRE(document
            ->load(
              app.environmentConfig(),
              syntheticMaterialGameInfo(),
              mdl::MapFormat::SourceVMF,
              vm::bbox3d{8192},
              env.dir() / "cube.vmf",
              true)
            .is_success());
  CHECK_FALSE(picker->isVisible());
  REQUIRE(document->map().isReadOnlyVmfPreview());
  materials(document->map());
  document->materialCollectionsDidChangeNotifier();
  picker->selectMaterialName("brick/base");
  mdl::selectNodes(
    document->map(), document->map().worldNode().defaultLayer()->children());
  CHECK_FALSE(child<QPushButton>(*picker, "sourceMaterialApply")->isEnabled());
  CHECK_FALSE(child<QPushButton>(*picker, "sourceMaterialUse")->isEnabled());
  REQUIRE(document
            ->create(
              app.environmentConfig(),
              syntheticMaterialGameInfo(),
              mdl::MapFormat::Valve,
              vm::bbox3d{8192})
            .is_success());
  CHECK(showSourceMaterialBrowser(app, *document, &owner) == nullptr);
  CHECK_FALSE(picker->isVisible());
}

TEST_CASE("Source material folders yield and publish only complete fresh catalogues")
{
  auto env = fs::TestEnvironment{};
  auto settings = PickerSettings{env.dir()};
  env.createFile("cube.vmf", cube());
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto document = MapDocument::loadDocument(
                    app.environmentConfig(),
                    syntheticMaterialGameInfo(),
                    mdl::MapFormat::SourceVMF,
                    vm::bbox3d{8192},
                    env.dir() / "cube.vmf",
                    app.taskManager(),
                    app.glManager().resourceManager())
                  | kdl::value();
  document->map().setIsCommandCollationEnabled(false);
  materials(document->map());
  mdl::selectNodes(
    document->map(), document->map().worldNode().defaultLayer()->children());
  const auto before = document->map().vmfScene()->serialize(document->map().worldNode());
  auto owner = QWidget{};
  auto picker = SourceMaterialBrowser{app, *document, &owner};
  picker.selectMaterialName("brick/base");
  auto* apply = child<QPushButton>(picker, "sourceMaterialApply");
  auto* use = child<QPushButton>(picker, "sourceMaterialUse");
  auto* cancel = child<QPushButton>(picker, "sourceMaterialCatalogueCancel");
  auto* restart = child<QPushButton>(picker, "sourceMaterialCatalogueRefresh");
  auto* folders = child<QTreeWidget>(picker, "sourceMaterialFolders");
  REQUIRE(apply->isEnabled());
  apply->pressed();
  document->materialCollectionsWillChangeNotifier();
  manyMaterials(document->map(), 4096);
  auto published = QSignalSpy{folders->model(), &QAbstractItemModel::rowsInserted};
  document->materialCollectionsDidChangeNotifier();
  picker.selectMaterialName("bulk/folder0/leaf");
  REQUIRE(cancel->isEnabled());
  CHECK_FALSE(restart->isEnabled());
  CHECK_FALSE(folders->isEnabled());
  CHECK_FALSE(apply->isEnabled());
  CHECK_FALSE(use->isEnabled());
  CHECK(folders->topLevelItem(0)->text(0) == "All materials (3)");
  CHECK(published.count() == 0);
  apply->clicked();
  CHECK(document->map().vmfScene()->serialize(document->map().worldNode()) == before);

  SECTION("heartbeat runs before complete atomic publication and old press never thaws")
  {
    auto heartbeatWhilePending = false;
    QTimer::singleShot(0, &picker, [&] { heartbeatWhilePending = cancel->isEnabled(); });
    REQUIRE(QTest::qWaitFor([&] { return !cancel->isEnabled(); }, 10000));
    CHECK(heartbeatWhilePending);
    CHECK(published.count() == 1);
    CHECK(folders->isEnabled());
    REQUIRE(folders->topLevelItemCount() == 1);
    auto* root = folders->topLevelItem(0);
    CHECK(root->text(0) == "All materials (4096)");
    CHECK(root->isExpanded());
    REQUIRE(root->childCount() == 1);
    CHECK(root->child(0)->text(0) == "bulk");
    CHECK(root->child(0)->childCount() == 4096);
    REQUIRE(apply->isEnabled());
    apply->clicked();
    CHECK(document->map().vmfScene()->serialize(document->map().worldNode()) == before);
    apply->click();
    CHECK(document->map().vmfScene()->serialize(document->map().worldNode()) != before);
    document->map().undoCommand();
    CHECK(document->map().vmfScene()->serialize(document->map().worldNode()) == before);
  }
  SECTION("cancel cannot publish a prefix or be thawed by unrelated refresh")
  {
    cancel->click();
    document->documentDidChangeNotifier();
    document->selectionDidChangeNotifier(mdl::SelectionChange{});
    QTest::qWait(1);
    CHECK(published.count() == 0);
    CHECK(folders->topLevelItem(0)->text(0) == "All materials (3)");
    CHECK_FALSE(folders->isEnabled());
    CHECK_FALSE(apply->isEnabled());
    CHECK_FALSE(use->isEnabled());
    REQUIRE(restart->isEnabled());
    // Reopening restages the retained loaded catalogue. Refresh catalogue is now
    // genuine mounted discovery, not this inherited folder-only operation.
    picker.show();
    REQUIRE(cancel->isEnabled());
    REQUIRE(QTest::qWaitFor([&] { return !cancel->isEnabled(); }, 10000));
    CHECK(published.count() == 1);
    CHECK(folders->topLevelItem(0)->text(0) == "All materials (4096)");
    CHECK(use->isEnabled());
  }
  SECTION("reload discards old indices and native identity before queued work")
  {
    REQUIRE(document
              ->load(
                app.environmentConfig(),
                syntheticMaterialGameInfo(),
                mdl::MapFormat::SourceVMF,
                vm::bbox3d{8192},
                env.dir() / "cube.vmf")
              .is_success());
    materials(document->map());
    document->materialCollectionsDidChangeNotifier();
    QTest::qWait(1);
    CHECK_FALSE(cancel->isEnabled());
    CHECK(folders->topLevelItem(0)->text(0) == "All materials (3)");
    CHECK(document->map().vmfScene()->serialize(document->map().worldNode()) == before);
  }
  SECTION("unnotified shrink discards the old index before another GUI turn")
  {
    document->map().materialManager().clear();
    materials(document->map());
    picker.selectMaterialName("brick/base");
    CHECK_FALSE(apply->isEnabled());
    REQUIRE(QTest::qWaitFor([&] { return !cancel->isEnabled(); }, 10000));
    CHECK(published.count() == 1);
    CHECK(folders->topLevelItem(0)->text(0) == "All materials (3)");
    CHECK(document->map().vmfScene()->serialize(document->map().worldNode()) == before);
  }
  SECTION("same-size unnotified replacement never publishes a mixed catalogue")
  {
    manyMaterials(document->map(), 4096, "replacement");
    picker.selectMaterialName("replacement/folder0/leaf");
    CHECK_FALSE(apply->isEnabled());
    REQUIRE(QTest::qWaitFor([&] { return !cancel->isEnabled(); }, 10000));
    CHECK(published.count() == 1);
    auto* root = folders->topLevelItem(0);
    CHECK(root->text(0) == "All materials (4096)");
    REQUIRE(root->childCount() == 1);
    CHECK(root->child(0)->text(0) == "replacement");
    CHECK(root->child(0)->childCount() == 4096);
    CHECK(document->map().vmfScene()->serialize(document->map().worldNode()) == before);
  }
  SECTION("destroyed owner cancels queued preparation without publication")
  {
    auto temporaryOwner = std::make_unique<QWidget>();
    auto* temporary = new SourceMaterialBrowser{app, *document, temporaryOwner.get()};
    auto guarded = QPointer<SourceMaterialBrowser>{temporary};
    auto* temporaryFolders = child<QTreeWidget>(*temporary, "sourceMaterialFolders");
    auto temporaryPublished =
      QSignalSpy{temporaryFolders->model(), &QAbstractItemModel::rowsInserted};
    REQUIRE(child<QPushButton>(*temporary, "sourceMaterialCatalogueCancel")->isEnabled());
    temporaryOwner.reset();
    CHECK(guarded.isNull());
    QTest::qWait(1);
    CHECK(temporaryPublished.count() == 0);
    CHECK(document->map().vmfScene()->serialize(document->map().worldNode()) == before);
  }
}

TEST_CASE("Source material hide invalidates a pressed action before reopening")
{
  auto env = fs::TestEnvironment{};
  auto settings = PickerSettings{env.dir()};
  env.createFile("cube.vmf", cube());
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto document = MapDocument::loadDocument(
                    app.environmentConfig(),
                    syntheticMaterialGameInfo(),
                    mdl::MapFormat::SourceVMF,
                    vm::bbox3d{8192},
                    env.dir() / "cube.vmf",
                    app.taskManager(),
                    app.glManager().resourceManager())
                  | kdl::value();
  materials(document->map());
  mdl::selectNodes(
    document->map(), document->map().worldNode().defaultLayer()->children());
  const auto before = document->map().vmfScene()->serialize(document->map().worldNode());
  auto owner = QWidget{};
  auto picker = SourceMaterialBrowser{app, *document, &owner};
  picker.show();
  picker.selectMaterialName("brick/nested/red_wall");
  auto* apply = child<QPushButton>(picker, "sourceMaterialApply");
  REQUIRE(apply->isEnabled());
  apply->pressed();
  picker.hide();
  picker.show();
  apply->clicked();
  CHECK(document->map().vmfScene()->serialize(document->map().worldNode()) == before);
}

TEST_CASE(
  "Source inline material choice is idempotent while legacy swatches still toggle")
{
  const auto source = GENERATE(false, true);
  auto env = fs::TestEnvironment{};
  auto settings = PickerSettings{env.dir()};
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto document = MapDocument::createDocument(
                    app.environmentConfig(),
                    syntheticMaterialGameInfo(),
                    mdl::MapFormat::Valve,
                    vm::bbox3d{8192},
                    app.taskManager(),
                    app.glManager().resourceManager())
                  | kdl::value();
  if (source)
  {
    env.createFile("cube.vmf", cube());
    REQUIRE(document
              ->load(
                app.environmentConfig(),
                syntheticMaterialGameInfo(),
                mdl::MapFormat::SourceVMF,
                vm::bbox3d{8192},
                env.dir() / "cube.vmf")
              .is_success());
  }
  auto& map = document->map();
  materials(map);
  auto editor = FaceInspector{app, *document};
  auto* browser = editor.findChild<MaterialBrowser*>();
  REQUIRE(browser);
  const auto* material = map.materialManager().material("brick/base");
  REQUIRE(material);
  browser->materialSelected(material);
  CHECK(map.currentMaterialName() == "brick/base");
  browser->materialSelected(material);
  CHECK(
    map.currentMaterialName()
    == (source ? "brick/base" : mdl::BrushFace::NoMaterialName));
  if (source)
  {
    mdl::selectNodes(map, map.worldNode().defaultLayer()->children());
    browser->materialSelected(material);
    browser->materialSelected(material);
    for (const auto& face : map.selection().allBrushFaces())
    {
      CHECK(face.face().materialName() == "brick/base");
    }
  }
}
TEST_CASE(
  "Source prepared material commit keeps registration notifier and face bindings "
  "consistent")
{
  auto env = fs::TestEnvironment{};
  env.createFile("cube.vmf", cube());
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto info = mdl::QuakeGameInfo;
  info.gameConfig.materialConfig.root = "materials";
  info.gameConfig.materialConfig.palette.clear();
  info.gameConfig.materialConfig.shaderSearchPath.clear();
  info.gameConfig.materialConfig.extensions = {".vmt"};
  auto document = MapDocument::loadDocument(
                    app.environmentConfig(),
                    info,
                    mdl::MapFormat::SourceVMF,
                    vm::bbox3d{8192},
                    env.dir() / "cube.vmf",
                    app.taskManager(),
                    app.glManager().resourceManager())
                  | kdl::value();
  auto& map = document->map();
  // Bind the initial catalogue through the same public production notification
  // path, without exposing Map's private asset-management setup methods.
  REQUIRE(map
            .commitSourceMaterialCatalogue(
              mdl::PreparedSourceMaterialPaths{
                info.gameConfig.materialConfig, {"materials/brick/base.vmt"}},
              map.materialManager().catalogueRevision())
            .is_success());
  const auto revision = map.materialManager().catalogueRevision();
  const auto count = map.modificationCount();
  const auto name = map.currentMaterialName();
  const auto original = map.vmfScene()->serialize(map.worldNode());
  auto prepared = mdl::PreparedSourceMaterialPaths{
    info.gameConfig.materialConfig, {"materials/brick/base.vmt"}};
  SECTION("reject wrong revision without mutation")
  {
    CHECK_FALSE(map.commitSourceMaterialCatalogue(prepared, revision + 1).is_success());
    CHECK(map.materialManager().catalogueRevision() == revision);
  }
  SECTION("reject captured config mismatch without mutation")
  {
    prepared.config.excludes.push_back("changed");
    CHECK_FALSE(map.commitSourceMaterialCatalogue(prepared, revision).is_success());
    CHECK(map.materialManager().catalogueRevision() == revision);
  }
  SECTION("complete commit unbinds rebinds and notifies exactly once")
  {
    auto wills = 0;
    auto dids = 0;
    auto consistent = true;
    const auto guiThread = std::this_thread::get_id();
    auto before = document->materialCollectionsWillChangeNotifier.connect([&] {
      ++wills;
      consistent = consistent && map.materialManager().catalogueRevision() == revision;
    });
    auto after = document->materialCollectionsDidChangeNotifier.connect([&] {
      ++dids;
      consistent = consistent && std::this_thread::get_id() == guiThread;
      const auto* current = map.materialManager().material("brick/base");
      consistent = consistent && current != nullptr;
      const auto resources = map.resourceManager().resources();
      consistent =
        consistent && std::ranges::any_of(resources, [&](const auto* resource) {
          return current && resource->id() == current->textureResource().id();
        });
      for (const auto* node : map.worldNode().defaultLayer()->children())
      {
        if (const auto* brush = dynamic_cast<const mdl::BrushNode*>(node))
        {
          for (const auto& face : brush->brush().faces())
          {
            consistent = consistent && face.material() == current;
          }
        }
      }
    });
    REQUIRE(map.commitSourceMaterialCatalogue(prepared, revision).is_success());
    CHECK(wills == 1);
    CHECK(dids == 1);
    CHECK(consistent);
    CHECK(map.materialManager().catalogueRevision() != revision);
  }
  CHECK(map.modificationCount() == count);
  CHECK(map.currentMaterialName() == name);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
}

TEST_CASE(
  "Material thumbnail bounds preserve aspect at every source size", "[RenderEditUx]")
{
  const auto slot = LayoutBounds{10, 20, 64, 64};
  struct Sample
  {
    vm::vec2f size;
    LayoutBounds expected;
  };
  for (const auto& sample : std::vector<Sample>{
         {{512, 256}, {10, 36, 64, 32}},
         {{256, 512}, {26, 20, 32, 64}},
         {{1, 1}, {10, 20, 64, 64}},
         {{8192, 8192}, {10, 20, 64, 64}},
         {{0, 64}, slot},
         {{-1, 64}, slot}})
  {
    const auto fitted = materialPreviewBounds(slot, sample.size);
    CHECK(fitted.x == sample.expected.x);
    CHECK(fitted.y == sample.expected.y);
    CHECK(fitted.width == sample.expected.width);
    CHECK(fitted.height == sample.expected.height);
  }
}

TEST_CASE(
  "Source material stable thumbnails avoid edit and load relayouts", "[RenderEditUx]")
{
  class CountingBrowser : public MaterialBrowserView
  {
  public:
    using MaterialBrowserView::MaterialBrowserView;
    size_t builds = 0;

  protected:
    void doReloadLayout(Layout& layout) override
    {
      ++builds;
      MaterialBrowserView::doReloadLayout(layout);
    }
  };
  auto env = fs::TestEnvironment{};
  const auto relative =
    env.dir().lexically_relative(std::filesystem::temp_directory_path());
  CHECK_FALSE(relative.empty());
  CHECK(*relative.begin() != "..");
  CHECK(Preferences::TextureMinFilter.defaultValue == GL_LINEAR_MIPMAP_LINEAR);
  CHECK(Preferences::TextureMagFilter.defaultValue == GL_LINEAR);
  env.createFile("cube.vmf", cube());
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto document = MapDocument::loadDocument(
                    app.environmentConfig(),
                    syntheticMaterialGameInfo(),
                    mdl::MapFormat::SourceVMF,
                    vm::bbox3d{8192},
                    env.dir() / "cube.vmf",
                    app.taskManager(),
                    app.glManager().resourceManager())
                  | kdl::value();
  auto& map = document->map();
  certifySyntheticCatalogue(map);
  auto image = std::make_shared<gl::TextureResource>(
    []() -> Result<gl::Texture> { return gl::Texture{512, 256}; });
  image->setLoadingPolicy(gl::ResourceLoadingPolicy::OnDemand);
  auto values = std::vector<gl::Material>{};
  values.emplace_back("bench/m100000", image);
  for (auto i = 1; i < 20000; ++i)
  {
    values.emplace_back(
      "bench/m" + std::to_string(100000 + i),
      gl::createTextureResource(gl::Texture{64, 64}));
  }
  auto collections = std::vector<gl::MaterialCollection>{};
  collections.emplace_back("materials", std::move(values));
  map.materialManager().setMaterialCollections(std::move(collections));
  const auto original = map.vmfScene()->serialize(map.worldNode());
  const auto count = map.modificationCount();
  auto browser = CountingBrowser{app, nullptr, *document};
  browser.resize(1000, 700);
  const auto validate = [&] {
    auto cells = size_t{0};
    browser.scrollToCell([&](const LayoutCell&) {
      ++cells;
      return false;
    });
    return cells;
  };
  REQUIRE(validate() == 20000);
  const auto initial = browser.builds;
  auto clock = QElapsedTimer{};
  clock.start();
  for (auto i = 0; i < 30; ++i)
  {
    document->materialUsageCountsDidChangeNotifier();
    REQUIRE(validate() == 20000);
  }
  std::cout << "MATERIAL_EDIT_LAYOUT_PROFILE materials=20000 notifications=30 builds="
            << browser.builds - initial << " ms=" << clock.nsecsElapsed() / 1000000.0
            << '\n';
  CHECK(browser.builds == initial);
  REQUIRE_FALSE(image->needsProcessing());
  image->loadSync();
  document->resourcesWereProcessedNotifier(std::vector<gl::ResourceId>{image->id()});
  REQUIRE(validate() == 20000);
  CHECK(browser.builds == initial);
  browser.scrollToCell([&](const LayoutCell& cell) {
    CHECK(cell.itemBounds().width == 64);
    CHECK(cell.itemBounds().height == 64);
    return true;
  });
  browser.setSortOrder(MaterialSortOrder::Usage);
  REQUIRE(validate() == 20000);
  const auto usage = browser.builds;
  document->materialUsageCountsDidChangeNotifier();
  REQUIRE(validate() == 20000);
  CHECK(browser.builds == usage + 1);
  browser.setSortOrder(MaterialSortOrder::Name);
  browser.setHideUnused(true);
  validate();
  const auto hidden = browser.builds;
  document->materialUsageCountsDidChangeNotifier();
  validate();
  CHECK(browser.builds == hidden + 1);
  CHECK(map.modificationCount() == count);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  const auto previousSize = pref(Preferences::MaterialBrowserIconSize);
  auto restoreSize =
    qScopeGuard([&] { setPref(Preferences::MaterialBrowserIconSize, previousSize); });
  for (const auto scale : {0.25f, 0.5f, 1.0f, 2.0f, 3.0f})
  {
    CAPTURE(scale);
    setPref(Preferences::MaterialBrowserIconSize, scale);
    auto scaled = CountingBrowser{app, nullptr, *document};
    scaled.resize(1000, 700);
    auto visited = false;
    scaled.scrollToCell([&](const LayoutCell& cell) {
      visited = true;
      CHECK(cell.itemBounds().width == 64 * scale);
      CHECK(cell.itemBounds().height == 64 * scale);
      return true;
    });
    CHECK(visited);
  }
  setPref(Preferences::MaterialBrowserIconSize, previousSize);
  browser.setHideUnused(false);
  REQUIRE(validate() == 20000);
  mdl::selectNodes(map, map.worldNode().defaultLayer()->children());
  const auto beforeMoves = browser.builds;
  clock.restart();
  for (auto i = 0; i < 10; ++i)
  {
    REQUIRE(mdl::translateSelection(map, {8, 0, 0}));
    REQUIRE(validate() == 20000);
    map.undoCommand();
    REQUIRE(validate() == 20000);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  }
  std::cout << "MATERIAL_BRUSH_EDIT_PROFILE materials=20000 moves=10 undos=10 builds="
            << browser.builds - beforeMoves << " ms=" << clock.nsecsElapsed() / 1000000.0
            << '\n';
  CHECK(browser.builds == beforeMoves);
  const auto beforePlacement = browser.builds;
  const auto children = map.worldNode().defaultLayer()->children().size();
  clock.restart();
  for (auto i = 0; i < 10; ++i)
  {
    mdl::duplicateSelectedNodes(map);
    REQUIRE(map.worldNode().defaultLayer()->children().size() == children + 1);
    REQUIRE(validate() == 20000);
    map.undoCommand();
    REQUIRE(validate() == 20000);
    CHECK(map.worldNode().defaultLayer()->children().size() == children);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  }
  std::cout
    << "MATERIAL_BRUSH_PLACEMENT_PROFILE materials=20000 duplicates=10 undos=10 builds="
    << browser.builds - beforePlacement << " ms=" << clock.nsecsElapsed() / 1000000.0
    << '\n';
  CHECK(browser.builds == beforePlacement);
}

TEST_CASE("Source smooth thumbnail GPU quality opt-in", "[.][RenderEditGpu]")
{
  const auto platform = QApplication::platformName();
  CAPTURE(platform.toStdString());
  REQUIRE((platform == "windows" || platform == "wayland" || platform == "xcb"));
  const auto oldMin = pref(Preferences::TextureMinFilter);
  const auto oldMag = pref(Preferences::TextureMagFilter);
  auto restore = qScopeGuard([&] {
    setPref(Preferences::TextureMinFilter, oldMin);
    setPref(Preferences::TextureMagFilter, oldMag);
  });
  setPref(Preferences::TextureMinFilter, GL_NEAREST_MIPMAP_NEAREST);
  setPref(Preferences::TextureMagFilter, GL_NEAREST);
  auto env = fs::TestEnvironment{};
  env.createFile("cube.vmf", cube());
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto document = MapDocument::loadDocument(
                    app.environmentConfig(),
                    syntheticMaterialGameInfo(),
                    mdl::MapFormat::SourceVMF,
                    vm::bbox3d{8192},
                    env.dir() / "cube.vmf",
                    app.taskManager(),
                    app.glManager().resourceManager())
                  | kdl::value();
  certifySyntheticCatalogue(document->map());
  auto buffers = gl::TextureBufferList{};
  gl::setMipBufferSize(buffers, 3, 4, 2, GL_RGBA);
  for (auto level = size_t{0}; level < buffers.size(); ++level)
  {
    const auto width = gl::sizeAtMipLevel(4, 2, level).x();
    for (auto i = size_t{0}; i < buffers[level].size(); i += 4)
    {
      const auto red = (i / 4) % width < width / 2;
      buffers[level].data()[i] = red ? 255 : 0;
      buffers[level].data()[i + 1] = 0;
      buffers[level].data()[i + 2] = red ? 0 : 255;
      buffers[level].data()[i + 3] = 255;
    }
  }
  auto texture =
    gl::Texture{4, 2, RgbaF{}, GL_RGBA, gl::SourceEmbeddedDefaults{}, std::move(buffers)};
  texture.setAlphaDomain(img::ImageAlphaDomain::Binary);
  auto image = gl::createTextureResource(std::move(texture));
  app.glManager().resourceManager().addResource(image);
  auto values = std::vector<gl::Material>{};
  values.emplace_back("quality/red_blue", image);
  auto greenPixels = gl::TextureBuffer{64};
  for (auto i = size_t{0}; i < greenPixels.size(); i += 4)
  {
    greenPixels.data()[i] = 0;
    greenPixels.data()[i + 1] = 255;
    greenPixels.data()[i + 2] = 0;
    greenPixels.data()[i + 3] = 255;
  }
  auto greenImage = gl::createTextureResource(gl::Texture{
    4, 4, RgbaF{}, GL_RGBA, gl::SourceEmbeddedDefaults{}, std::move(greenPixels)});
  app.glManager().resourceManager().addResource(greenImage);
  values.emplace_back("quality/green", greenImage);
  auto collections = std::vector<gl::MaterialCollection>{};
  collections.emplace_back("materials", std::move(values));
  document->map().materialManager().setMaterialCollections(std::move(collections));
  auto owner = QWidget{};
  auto picker = SourceMaterialBrowser{app, *document, &owner};
  auto* view = picker.findChild<MaterialBrowserView*>();
  REQUIRE(view);
  picker.resize(1000, 600);
  picker.show();
  REQUIRE(QTest::qWaitForWindowExposed(&picker));
  view->setSelectedMaterial(nullptr);
  auto frame = QImage{};
  auto purple = size_t{0};
  auto green = size_t{0};
  auto greenRight = 0;
  auto left = 0;
  auto right = 0;
  auto top = 0;
  auto bottom = 0;
  const auto captured = QTest::qWaitFor(
    [&] {
      view->update();
      frame = view->grabFramebuffer();
      purple = 0;
      green = 0;
      greenRight = 0;
      left = frame.width();
      right = 0;
      top = frame.height();
      bottom = 0;
      for (auto y = 0; y < frame.height(); ++y)
      {
        for (auto x = 0; x < frame.width(); ++x)
        {
          const auto pixel = frame.pixelColor(x, y);
          if (pixel.green() > 80 && pixel.red() < 10 && pixel.blue() < 10)
          {
            ++green;
            greenRight = std::max(greenRight, x);
          }
          if (pixel.green() < 10 && (pixel.red() > 40 || pixel.blue() > 40))
          {
            left = std::min(left, x);
            right = std::max(right, x);
            top = std::min(top, y);
            bottom = std::max(bottom, y);
            if (pixel.red() > 40 && pixel.blue() > 40)
            {
              ++purple;
            }
          }
        }
      }
      return view->isValid() && purple > 100 && green > 100;
    },
    10000);
  if (!captured)
  {
    frame.save(qEnvironmentVariable("SOURCEBROOM_RENDER_QUALITY_FRAME"));
    std::cout << "MATERIAL_GPU_DIAGNOSTIC purple=" << purple
              << " state=" << image->state().index() << " valid=" << view->isValid()
              << " image=" << frame.width() << 'x' << frame.height() << " registered="
              << bool(document->map().materialManager().material("quality/red_blue"))
              << '\n';
  }
  REQUIRE(captured);
  const auto ratio = double(right - left + 1) / double(bottom - top + 1);
  CHECK(ratio > 1.9);
  CHECK(ratio < 2.1);
  CHECK(greenRight < left);
  // Repainting must not allocate/upload a fresh quad for every cell/frame.
  const auto beforeRepaint = view->thumbnailQuadBuildCount();
  for (auto i = 0; i < 20; ++i)
  {
    view->update();
    REQUIRE_FALSE(view->grabFramebuffer().isNull());
  }
  std::cout << "THUMBNAIL_QUADS before=" << beforeRepaint
            << " after=" << view->thumbnailQuadBuildCount() << " repaints=20\n";
  CHECK(view->thumbnailQuadBuildCount() == beforeRepaint);
  CHECK(view->thumbnailQuadBuildCount() == 1);
  view->makeCurrent();
  auto* functions =
    QOpenGLVersionFunctionsFactory::get<QOpenGLFunctions_2_1>(view->context());
  REQUIRE(functions);
  REQUIRE(functions->initializeOpenGLFunctions());
  auto gl = GlQt{*functions};
  REQUIRE(image->get());
  REQUIRE(image->get()->activate(gl, GL_LINEAR_MIPMAP_LINEAR, GL_LINEAR));
  auto minFilter = GLint{};
  auto magFilter = GLint{};
  auto maxLevel = GLint{};
  functions->glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, &minFilter);
  functions->glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, &magFilter);
  functions->glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, &maxLevel);
  CHECK(minFilter == GL_LINEAR_MIPMAP_LINEAR);
  CHECK(magFilter == GL_LINEAR);
  CHECK(maxLevel == 2);
  const auto anisotropyCap = gl.maxTextureAnisotropy();
  auto anisotropy = GLfloat{1.0f};
  if (anisotropyCap > 1.0f)
  {
    functions->glGetTexParameterfv(GL_TEXTURE_2D, 0x84FE, &anisotropy);
    CHECK(anisotropy == std::min(16.0f, anisotropyCap));
    // Changing back to pixel filtering must reset an already configured texture.
    REQUIRE(image->get()->activate(gl, GL_NEAREST_MIPMAP_NEAREST, GL_NEAREST));
    functions->glGetTexParameterfv(GL_TEXTURE_2D, 0x84FE, &anisotropy);
    CHECK(anisotropy == 1.0f);
    REQUIRE(image->get()->activate(gl, GL_LINEAR_MIPMAP_LINEAR, GL_LINEAR));
    functions->glGetTexParameterfv(GL_TEXTURE_2D, 0x84FE, &anisotropy);
  }
  CHECK(functions->glGetError() == GL_NO_ERROR);
  image->get()->deactivate(gl);
  view->doneCurrent();
  const auto output = qEnvironmentVariable("SOURCEBROOM_RENDER_QUALITY_FRAME");
  if (!output.isEmpty())
  {
    REQUIRE(frame.save(output));
  }
  std::cout << "MATERIAL_GPU_QUALITY purple_pixels=" << purple << " aspect=" << ratio
            << " min=" << minFilter << " mag=" << magFilter << " max_level=" << maxLevel
            << " anisotropy=" << anisotropy << " hardware_cap=" << anisotropyCap << '\n';
  picker.hide();
}

TEST_CASE("Source material actual GL view large filter parity control")
{
  if (!qEnvironmentVariableIsSet("SOURCEBROOM_MATERIAL_FILTER_CONTROL"))
  {
    SUCCEED("Opt in with SOURCEBROOM_MATERIAL_FILTER_CONTROL on native desktop Qt");
    return;
  }
  const auto platform = QApplication::platformName();
  CAPTURE(platform.toStdString());
  REQUIRE((platform == "windows" || platform == "wayland" || platform == "xcb"));
  auto env = fs::TestEnvironment{};
  auto settings = PickerSettings{env.dir()};
  env.createFile("cube.vmf", cube());
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto document = MapDocument::loadDocument(
                    app.environmentConfig(),
                    syntheticMaterialGameInfo(),
                    mdl::MapFormat::SourceVMF,
                    vm::bbox3d{8192},
                    env.dir() / "cube.vmf",
                    app.taskManager(),
                    app.glManager().resourceManager())
                  | kdl::value();
  auto& map = document->map();
  certifySyntheticCatalogue(map);
  auto names = std::vector<std::string>{"brick", "brickish/red_wall", "tools/nodraw"};
  for (auto i = 0; i < 512; ++i)
  {
    // Fixed-width digits make independent lexical and natural order agree.
    names.push_back(
      "brick/nested/m" + std::to_string(1000 + i)
      + (i % 2 == 0 ? "_red_wall" : "_blue_floor"));
  }
  std::sort(names.begin(), names.end());
  auto values = std::vector<gl::Material>{};
  for (const auto& name : names)
  {
    values.emplace_back(name, gl::createTextureResource(gl::Texture{1, 1}));
  }
  auto collections = std::vector<gl::MaterialCollection>{};
  collections.emplace_back("materials", std::move(values));
  map.materialManager().setMaterialCollections(std::move(collections));
  mdl::selectNodes(map, map.worldNode().defaultLayer()->children());
  const auto original = map.vmfScene()->serialize(map.worldNode());
  const auto count = map.modificationCount();
  auto owner = QWidget{};
  auto picker = SourceMaterialBrowser{app, *document, &owner};
  const auto currentMaterial = map.currentMaterialName();
  auto* browser = picker.findChild<MaterialBrowser*>();
  auto* view = picker.findChild<MaterialBrowserView*>();
  REQUIRE(browser);
  REQUIRE(view);
  picker.resize(1000, 700);
  picker.show();
  REQUIRE(QTest::qWaitForWindowExposed(&picker));
  REQUIRE(
    QTest::qWaitFor(
      [&] { return view->isValid() && !view->grabFramebuffer().isNull(); }, 10000));
  REQUIRE(
    QTest::qWaitFor(
      [&] { return child<QTreeWidget>(picker, "sourceMaterialFolders")->isEnabled(); },
      10000));
  struct Query
  {
    std::string text;
    bool all;
    std::string folder;
    // Explicit independently specified tokens, not kdl or the public matcher.
    std::vector<std::string> terms;
  };
  const auto queries = std::vector<Query>{
    {"", true, "", {}},
    {" \t\r\n ", true, "brick", {}},
    {" \t\r\n ", false, "", {"\t\r\n"}},
    {"   ", false, "", {}},
    {"RED\twall\r\nnested", true, "BRICK/nested", {"red", "wall", "nested"}},
    {"red\twall", false, "brick", {"red\twall"}},
    {"red\rwall", false, "brick", {"red\rwall"}},
    {"red\nwall", false, "brick", {"red\nwall"}},
    {"red unknown", false, "brick/", {"red", "unknown"}},
    {"red unknown", true, "brick/", {"red", "unknown"}},
    {"red red wall", true, "brick/nested/", {"red", "red", "wall"}},
    {"wall", true, "brick/nest", {"wall"}},
    {"blue floor", true, "brick/nested", {"blue", "floor"}}};
  for (const auto& query : queries)
  {
    INFO("query=" << query.text << " all=" << query.all << " folder=" << query.folder);
    browser->setFilterText("");
    browser->setMaterialFolder("");
    view->setMatchAllTerms(query.all);
    picker.selectMaterialName("brick/nested/m1000_red_wall");
    REQUIRE(view->selectedMaterial());
    auto* apply = child<QPushButton>(picker, "sourceMaterialApply");
    auto* use = child<QPushButton>(picker, "sourceMaterialUse");
    REQUIRE(apply->isEnabled());
    Q_EMIT apply->pressed();
    browser->setMaterialFolder(query.folder);
    browser->setFilterText(query.text);
    const auto lower = [](std::string text) {
      for (auto& c : text)
      {
        if (c >= 'A' && c <= 'Z')
        {
          c = char(c - 'A' + 'a');
        }
      }
      return text;
    };
    const auto folder = lower(query.folder);
    auto expected = std::vector<std::string>{};
    for (const auto& name : names)
    {
      const auto prefix = folder.empty() || folder.back() == '/' ? folder : folder + "/";
      if (!name.starts_with(prefix))
      {
        continue;
      }
      auto matches = query.terms.empty() || query.all;
      for (const auto& term : query.terms)
      {
        const auto contains = name.find(term) != std::string::npos;
        matches = query.all ? matches && contains : matches || contains;
      }
      if (matches)
      {
        expected.push_back(name);
      }
    }
    auto actual = std::vector<std::string>{};
    // Public CellView visitor validates and visits the REAL complete layout;
    // always false enumerates without scrolling or exposing a private helper.
    view->scrollToCell([&](const LayoutCell& cell) {
      actual.push_back(cell.itemAs<const gl::Material*>()->name());
      return false;
    });
    CHECK(actual == expected);
    for (const auto& name : names)
    {
      CHECK(
        view->acceptsMaterialName(name)
        == std::binary_search(expected.begin(), expected.end(), name));
    }
    if (!query.text.empty() || !query.folder.empty())
    {
      CHECK_FALSE(view->selectedMaterial());
      CHECK_FALSE(apply->isEnabled());
      CHECK_FALSE(use->isEnabled());
      Q_EMIT apply->clicked();
      Q_EMIT use->pressed();
      Q_EMIT use->clicked();
    }
    else
    {
      REQUIRE(view->selectedMaterial());
      CHECK(view->selectedMaterial()->name() == "brick/nested/m1000_red_wall");
    }
    CHECK(map.currentMaterialName() == currentMaterial);
    CHECK(map.modificationCount() == count);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  }
  picker.hide();
}

TEST_CASE("Source material folders offer only the kinds of material that are listed")
{
  auto env = fs::TestEnvironment{};
  auto settings = PickerSettings{env.dir()};
  auto& prefs = PreferenceManager::instance();
  const auto restore = qScopeGuard([&] {
    prefs.resetToDefault(Preferences::SourceMaterialBrowserHiddenCategories);
    prefs.resetToDefault(Preferences::SourceMaterialBrowserHideUnavailable);
  });
  prefs.resetToDefault(Preferences::SourceMaterialBrowserHiddenCategories);
  prefs.resetToDefault(Preferences::SourceMaterialBrowserHideUnavailable);
  env.createFile("cube.vmf", cube());
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto document = MapDocument::loadDocument(
                    app.environmentConfig(),
                    syntheticMaterialGameInfo(),
                    mdl::MapFormat::SourceVMF,
                    vm::bbox3d{8192},
                    env.dir() / "cube.vmf",
                    app.taskManager(),
                    app.glManager().resourceManager())
                  | kdl::value();
  auto& map = document->map();
  certifySyntheticCatalogue(map);
  auto values = std::vector<gl::Material>{};
  for (const auto* name :
       {"brick/base",
        "brick/nested/red_wall",
        "tools/toolsnodraw",
        "models/props/crate",
        "models/weapons/v_pistol",
        "vgui/hud/icon",
        "decals/blood1"})
  {
    values.emplace_back(name, gl::createTextureResource(gl::Texture{1, 1}));
  }
  auto collections = std::vector<gl::MaterialCollection>{};
  collections.emplace_back("materials", std::move(values));
  map.materialManager().setMaterialCollections(std::move(collections));

  auto owner = QWidget{};
  auto picker = SourceMaterialBrowser{app, *document, &owner};
  auto* folders = child<QTreeWidget>(picker, "sourceMaterialFolders");
  auto* models = picker.findChild<QAction*>("materialBrowserShowModels");
  REQUIRE(models);
  const auto folderNames = [&] {
    auto result = std::set<std::string>{};
    const auto collect = [&](auto&& self, QTreeWidgetItem* parent) -> void {
      for (auto i = 0; i < parent->childCount(); ++i)
      {
        result.insert(parent->child(i)->data(0, Qt::UserRole).toString().toStdString());
        self(self, parent->child(i));
      }
    };
    REQUIRE(folders->topLevelItemCount() == 1);
    collect(collect, folders->topLevelItem(0));
    return result;
  };
  const auto ready = [&] {
    return QTest::qWaitFor([&] { return picker.catalogueReady(); }, 5000);
  };
  REQUIRE(ready());
  CHECK(folders->topLevelItem(0)->text(0) == "All materials (3)");
  CHECK(folderNames() == std::set<std::string>{"brick", "brick/nested", "tools"});
  // A name of a kind that is not listed is not a pick the tool offers.
  picker.selectMaterialName("models/props/crate");
  CHECK(child<QLineEdit>(picker, "sourceMaterialPath")->text().isEmpty());

  models->trigger();
  REQUIRE(ready());
  CHECK(folders->topLevelItem(0)->text(0) == "All materials (5)");
  CHECK(
    folderNames()
    == std::set<std::string>{
      "brick", "brick/nested", "tools", "models", "models/props", "models/weapons"});
  picker.selectMaterialName("models/props/crate");
  CHECK(child<QLineEdit>(picker, "sourceMaterialPath")->text() == "models/props/crate");

  // Leaving the kind out again also leaves a folder of that kind.
  auto* modelProps = static_cast<QTreeWidgetItem*>(nullptr);
  const auto find = [&](auto&& self, QTreeWidgetItem* parent) -> void {
    if (parent->data(0, Qt::UserRole).toString() == "models/props")
    {
      modelProps = parent;
    }
    for (auto i = 0; i < parent->childCount(); ++i)
    {
      self(self, parent->child(i));
    }
  };
  find(find, folders->topLevelItem(0));
  REQUIRE(modelProps);
  folders->setCurrentItem(modelProps);
  models->trigger();
  REQUIRE(ready());
  CHECK(folderNames() == std::set<std::string>{"brick", "brick/nested", "tools"});
  CHECK(folders->currentItem() == folders->topLevelItem(0));
  CHECK(child<QLineEdit>(picker, "sourceMaterialPath")->text().isEmpty());
  picker.hide();
}
TEST_CASE("Source inspector keeps UV preview and a compact unified bottom material row")
{
  auto env = fs::TestEnvironment{};
  auto settings = PickerSettings{env.dir()};
  env.createFile("layout.vmf", cube());
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto document = MapDocument::loadDocument(
                    app.environmentConfig(),
                    syntheticMaterialGameInfo(),
                    mdl::MapFormat::SourceVMF,
                    vm::bbox3d{8192},
                    env.dir() / "layout.vmf",
                    app.taskManager(),
                    app.glManager().resourceManager())
                  | kdl::value();
  auto& map = document->map();
  materials(map);
  const auto before = map.vmfScene()->serialize(map.worldNode());
  REQUIRE(map.worldNode().defaultLayer()->children().size() == 1);
  auto* node =
    static_cast<mdl::BrushNode*>(map.worldNode().defaultLayer()->children().front());
  const auto face = node->brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(face);
  auto inspector = FaceInspector{app, *document};
  const auto* screenshot = std::getenv("SOURCEBROOM_INSPECTOR_LAYOUT_SCREENSHOT");
  inspector.setAttribute(Qt::WA_DontShowOnScreen, screenshot == nullptr);
  inspector.resize(420, 900);
  inspector.show();
  const auto hide = qScopeGuard([&] { inspector.hide(); });
  mdl::selectBrushFaces(map, {mdl::BrushFaceHandle{*node, *face}});
  REQUIRE(map.selection().brushFaces.size() == 1);
  QApplication::processEvents();
  auto* uv = inspector.findChild<UvEditor*>();
  REQUIRE(uv);
  REQUIRE(uv->findChild<UvView*>());
  CHECK(uv->height() >= 200);
  CHECK(uv->findChild<UvView*>()->height() >= 128);
  auto* attributes = child<QScrollArea>(inspector, "sourceFaceAttributesScroll");
  REQUIRE(
    QTest::qWaitFor([&] { return attributes->horizontalScrollBar()->maximum() == 0; }));
  auto* browser = inspector.findChild<MaterialBrowser*>();
  REQUIRE(browser);
  CHECK(browser->height() >= 200);
  auto* browse = child<QToolButton>(inspector, "sourceBrowseMaterials");
  CHECK(browse->text() == "Browse");
  CHECK(browser->isAncestorOf(browse));
  auto* sort = child<QToolButton>(inspector, "materialBrowserSort");
  auto* show = child<QToolButton>(inspector, "materialBrowserShow");
  auto* group = child<QToolButton>(inspector, "materialBrowserGroup");
  auto* used = child<QToolButton>(inspector, "materialBrowserUsed");
  auto* search = child<QLineEdit>(inspector, "materialBrowserSearch");
  const auto rowY = sort->mapTo(&inspector, QPoint{}).y();
  for (auto* button : {sort, group, used, show, browse})
  {
    CHECK(button->isVisibleTo(&inspector));
    CHECK(button->mapTo(&inspector, QPoint{}).y() == rowY);
    CHECK(button->height() == sort->height());
    CHECK_FALSE(button->autoRaise());
    CHECK(button->toolButtonStyle() == Qt::ToolButtonTextOnly);
  }
  CHECK(sort->popupMode() == QToolButton::InstantPopup);
  CHECK(show->popupMode() == sort->popupMode());
  CHECK(search->height() == sort->height());
  CHECK(search->width() >= 60);
  CHECK(search->width() < 180);
  CHECK(search->mapTo(&inspector, QPoint{}).x() + search->width() <= inspector.width());
  CHECK(browse->mapTo(&inspector, QPoint{}).y() > uv->mapTo(&inspector, QPoint{}).y());
  REQUIRE(sort->menu());
  REQUIRE(sort->menu()->actions().size() == 2);
  sort->menu()->actions()[1]->trigger();
  CHECK(sort->text() == "Usage");
  CHECK(sort->menu()->actions()[1]->isChecked());
  CHECK_FALSE(sort->menu()->actions()[0]->isChecked());
  browser->setSortOrder(MaterialSortOrder::Name);
  CHECK(sort->text() == "Name");
  CHECK(sort->menu()->actions()[0]->isChecked());
  CHECK_FALSE(sort->menu()->actions()[1]->isChecked());
  auto standalone = MaterialBrowser{app, *document};
  CHECK_FALSE(
    child<QToolButton>(standalone, "sourceBrowseMaterials")->isVisibleTo(&standalone));
  CHECK(map.vmfScene()->serialize(map.worldNode()) == before);
  CHECK(map.modificationCount() == 0);
  if (screenshot)
  {
    REQUIRE(QTest::qWaitForWindowExposed(&inspector, 5000));
    REQUIRE(QTest::qWaitFor([&] { return uv->findChild<UvView*>()->isValid(); }, 5000));
    REQUIRE(inspector.grab().save(QString::fromLocal8Bit(screenshot)));
  }
}

} // namespace tb::ui

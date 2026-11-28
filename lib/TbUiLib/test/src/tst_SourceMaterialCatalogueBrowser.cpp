/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QObject>
#include <QPushButton>
#include <QTest>
#include <QTimer>

#include "base/Preference.h"
#include "fs/FileSystem.h"
#include "fs/PathInfo.h"
#include "fs/TestEnvironment.h"
#include "gl/GlManager.h"
#include "gl/Material.h"
#include "gl/MaterialManager.h"
#include "gl/Texture.h"
#include "mdl/BrushFace.h"
#include "mdl/BrushNode.h"
#include "mdl/EntityProperties.h"
#include "mdl/GameConfigFixture.h"
#include "mdl/GameFileSystem.h"
#include "mdl/GameInfo.h"
#include "mdl/LayerNode.h"
#include "mdl/LoadMaterialCollections.h"
#include "mdl/LoadTexture.h"
#include "mdl/Map.h"
#include "mdl/Map_Assets.h"
#include "mdl/Map_Selection.h"
#include "mdl/VmfScene.h"
#include "mdl/WorldNode.h"
#include "ui/AppControllerFixture.h"
#include "ui/MapDocument.h"
#include "ui/SourceAssetPicker.h"
#include "ui/SourceMaterialBrowser.h"

#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <stdexcept>
#include <string_view>
#include <thread>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

namespace tb::ui
{
namespace
{
struct MaterialScanState
{
  std::mutex mutex;
  std::condition_variable changed;
  int permits = 0;
  std::atomic_int calls{0}, active{0}, stops{0}, reloads{0};
  std::atomic_bool onGui{false}, unsafeRelease{false}, destroyed{false};
  std::atomic_bool throwQuery{false}, failReload{false}, timedOut{false};
  const std::thread::id gui = std::this_thread::get_id();
  void release()
  {
    const auto lock = std::lock_guard{mutex};
    ++permits;
    changed.notify_all();
  }
};
class MaterialScanFileSystem : public fs::FileSystem
{
  std::shared_ptr<MaterialScanState> m_state;

public:
  explicit MaterialScanFileSystem(std::shared_ptr<MaterialScanState> state)
    : m_state{std::move(state)}
  {
  }
  ~MaterialScanFileSystem() override
  {
    m_state->unsafeRelease = m_state->active.load() != 0;
    m_state->destroyed = true;
  }
  Result<void> reload() override
  {
    ++m_state->reloads;
    m_state->unsafeRelease = m_state->active.load() != 0;
    if (m_state->failReload)
    {
      return Error{"synthetic root reload failure"};
    }
    return kdl::void_success;
  }
  fs::PathInfo pathInfo(const std::filesystem::path& path) const override
  {
    return path.empty() || path == "materials" ? fs::PathInfo::Directory
           : path == "materials/first.vmt" || path == "materials/latest.vmt"
             ? fs::PathInfo::File
             : fs::PathInfo::Unknown;
  }
  Result<std::filesystem::path> makeAbsolute(const std::filesystem::path&) const override
  {
    return Error{"synthetic material mount"};
  }
  const fs::FileSystemMetadata* metadata(
    const std::filesystem::path&, const std::string&) const override
  {
    return nullptr;
  }

private:
  Result<std::vector<std::filesystem::path>> doFind(
    const std::filesystem::path&, const fs::TraversalMode&) const override
  {
    return std::vector<std::filesystem::path>{};
  }
  Result<std::vector<std::filesystem::path>> doFind(
    const std::filesystem::path& path,
    const fs::TraversalMode&,
    std::stop_token token) const override
  {
    if (path != "materials")
    {
      return std::vector<std::filesystem::path>{};
    }
    const auto state = m_state;
    ++state->active;
    state->onGui = std::this_thread::get_id() == state->gui;
    const auto call = ++state->calls;
    const auto stop = std::stop_callback{token, [&] {
                                           ++state->stops;
                                           state->release();
                                         }};
    {
      auto lock = std::unique_lock{state->mutex};
      if (!state->changed.wait_for(
            lock, std::chrono::seconds{10}, [&] { return state->permits > 0; }))
      {
        state->timedOut = true;
      }
      else
      {
        --state->permits;
      }
    }
    --state->active;
    if (state->throwQuery)
    {
      throw std::runtime_error{"synthetic material query failure"};
    }
    // Deliberately successful after cancellation. No prefix may be committed.
    return std::vector<std::filesystem::path>{
      call == 1 ? "materials/first.vmt" : "materials/latest.vmt"};
  }
  Result<std::shared_ptr<fs::File>> doOpenFile(
    const std::filesystem::path&) const override
  {
    return Error{"synthetic preview not available"};
  }
};
mdl::GameInfo materialGameInfo(const std::filesystem::path& directory)
{
  auto info = mdl::QuakeGameInfo;
  info.gameConfig.name = "A565 synthetic Source";
  info.gameConfig.fileSystemConfig.searchPath.clear();
  info.gameConfig.fileSystemConfig.packageFormat = {{".vpk"}, "vpk"};
  info.gameConfig.materialConfig.root = "materials";
  info.gameConfig.materialConfig.extensions = {".vmt"};
  info.gameConfig.materialConfig.palette.clear();
  info.gameConfig.materialConfig.shaderSearchPath.clear();
  info.gameConfig.entityConfig.defFilePaths.clear();
  info.gamePathPreference = Preference<std::filesystem::path>{
    std::filesystem::path{"Tests/A565"}
      / directory.lexically_relative(directory.root_path()),
    directory};
  return info;
}
std::string materialPixel(const unsigned char red)
{
  // Synthetic VTF 7.2 RGBA8888, one 64x64 mip and no low-resolution image.
  auto bytes = std::string(80 + 64 * 64 * 4, '\0');
  const auto put = [&](size_t offset, uint32_t value, size_t count = 4) {
    for (size_t i = 0; i < count; ++i)
    {
      bytes[offset + i] = static_cast<char>(value >> (8 * i));
    }
  };
  put(0, 0x00465456);
  put(4, 7);
  put(8, 2);
  put(12, 80);
  put(16, 64, 2);
  put(18, 64, 2);
  put(20, 0x2000);
  put(24, 1, 2);
  put(52, 0);
  put(56, 1, 1);
  put(63, 1, 2);
  for (size_t offset = 80; offset < bytes.size(); offset += 4)
  {
    bytes[offset] = static_cast<char>(red);
    bytes[offset + 3] = static_cast<char>(255);
  }
  return bytes;
}
unsigned char materialRed(const fs::FileSystem& fileSystem)
{
  auto loaded = mdl::loadTexture("materials/old.vmt", "old", fileSystem);
  REQUIRE(loaded.is_success());
  auto texture = std::move(loaded).value();
  REQUIRE_FALSE(texture.buffersIfLoaded().empty());
  return texture.buffersIfLoaded()[0].data()[0];
}
std::string materialCube()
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
    text += "side { id " + std::to_string(id++) + " plane \"" + plane + "\" material old "
            + axes + " rotation 0 lightmapscale 16 smoothing_groups 0 }\n";
  }
  return text + "} }\n";
}
void writeMaterialFixture(
  fs::TestEnvironment& env, const std::filesystem::path& path, std::string_view data)
{
  INFO("Material fixture write: " << env.dir() / path);
  env.createFile(path, data);
  REQUIRE(env.fileExists(path));
  REQUIRE(env.loadFile(path) == std::string{data});
}

void materialInstallation(fs::TestEnvironment& env)
{
  // createFile does not create parent directories or report stream failures.
  env.createDirectory("game/materials");
  writeMaterialFixture(
    env,
    "game/gameinfo.txt",
    "GameInfo { FileSystem { SearchPaths { Game |gameinfo_path|. } } }");
  writeMaterialFixture(
    env, "game/materials/old.vmt", "UnlitGeneric { $basetexture old }");
  writeMaterialFixture(env, "game/materials/old.vtf", materialPixel(31));
  writeMaterialFixture(env, "map.vmf", "world { id 1 classname worldspawn }\n");
  REQUIRE(env.fileExists("game/gameinfo.txt"));
  REQUIRE(env.fileExists("game/materials/old.vmt"));
  REQUIRE(env.fileExists("game/materials/old.vtf"));
}
template <typename T>
T* materialControl(QWidget& browser, const char* name)
{
  auto* control = browser.findChild<T*>(name);
  REQUIRE(control);
  return control;
}
void requireMaterialQuery(
  SourceMaterialBrowser& browser,
  MapDocument& document,
  const MaterialScanState& state,
  const int expectedCalls)
{
  auto* picker = browser.findChild<SourceAssetPicker*>();
  REQUIRE(picker);
  auto rootWills = 0;
  auto rootDids = 0;
  auto modWills = 0;
  auto materialWills = 0;
  auto contextWills = 0;
  REQUIRE(
    document.map().gameInfo().gameConfig.materialConfig.root
    == std::filesystem::path{"materials"});
  const auto generation = document.mapGeneration();
  const auto revision = document.map().materialManager().catalogueRevision();
  auto fsWill = document.gameFileSystemWillChangeNotifier.connect([&] { ++rootWills; });
  auto fsDid = document.gameFileSystemDidChangeNotifier.connect([&] { ++rootDids; });
  auto mods = document.modsWillChangeNotifier.connect([&] { ++modWills; });
  auto materials =
    document.materialCollectionsWillChangeNotifier.connect([&] { ++materialWills; });
  const auto context = QObject::connect(
    picker, &SourceAssetPicker::contextWillChange, &browser, [&] { ++contextWills; });
  const auto observed =
    QTest::qWaitFor([&] { return state.calls == expectedCalls; }, 10000);
  QObject::disconnect(context);
  const auto& map = document.map();
  const auto& config = map.gameInfo().gameConfig.materialConfig;
  const auto* wad = map.worldNode().entity().property(mdl::EntityPropertyKeys::Wad);
  INFO(
    "Query expected=" << expectedCalls << " observed=" << state.calls.load()
                      << " reloads=" << state.reloads.load() << " active="
                      << state.active.load() << " stops=" << state.stops.load()
                      << " timeout=" << state.timedOut.load());
  INFO(
    "Browser status: " << materialControl<QLabel>(
                            browser, "sourceMaterialCatalogueStatus")
                            ->text()
                            .toStdString());
  INFO(
    "Browser pending=" << browser.catalogueRefreshPending() << " ready="
                       << browser.catalogueReady() << " visible=" << browser.isVisible()
                       << " picker.available=" << picker->available()
                       << " picker.document=" << picker->documentContext()
                       << " map.current=" << map.sourceMaterialCatalogueCurrent());
  INFO(
    "Notifications root will/did=" << rootWills << "/" << rootDids << " modWill="
                                   << modWills << " materialWill=" << materialWills
                                   << " contextWill=" << contextWills);
  INFO(
    "Generation before/after=" << generation << "/" << document.mapGeneration()
                               << " revision before/after=" << revision << "/"
                               << map.materialManager().catalogueRevision());
  INFO(
    "Preparation config root=" << config.root << " palette=" << config.palette
                               << " shaders=" << config.shaderSearchPath
                               << " wad=" << (wad ? *wad : "<absent>"));
  REQUIRE(observed);
}

} // namespace

TEST_CASE("Source mounted catalogue refresh and stale guards")
{
  auto env = fs::TestEnvironment{};
  materialInstallation(env);
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  // Map borrows GameInfo; this owner must outlive the document and its tools.
  const auto gameInfo = materialGameInfo(env.dir() / "game");
  auto document = MapDocument::loadDocument(
                    app.environmentConfig(),
                    gameInfo,
                    mdl::MapFormat::SourceVMF,
                    vm::bbox3d{8192},
                    env.dir() / "map.vmf",
                    app.taskManager(),
                    app.glManager().resourceManager())
                  | kdl::value();
  auto& map = document->map();
  REQUIRE(&map.gameInfo() == &gameInfo);
  REQUIRE(
    map.gameInfo().gameConfig.materialConfig.root == std::filesystem::path{"materials"});
  const auto oldRevision = map.materialManager().catalogueRevision();
  const auto modificationCount = map.modificationCount();
  const auto currentMaterial = map.currentMaterialName();
  REQUIRE(map.materialManager().material("old"));
  auto state = std::make_shared<MaterialScanState>();
  const auto mount = const_cast<mdl::GameFileSystem&>(map.gameFileSystem())
                       .mount({}, std::make_unique<MaterialScanFileSystem>(state));
  auto owner = QWidget{};
  auto browser = std::make_unique<SourceMaterialBrowser>(app, *document, &owner);
  browser->show();
  browser->selectMaterialName("old");
  auto* capturedUse = materialControl<QPushButton>(*browser, "sourceMaterialUse");
  REQUIRE(QTest::qWaitFor([&] { return capturedUse->isEnabled(); }, 10000));
  Q_EMIT capturedUse->pressed();
  browser->refreshMountedCatalogue();
  Q_EMIT capturedUse->clicked();
  CHECK(map.currentMaterialName() == currentMaterial);
  requireMaterialQuery(*browser, *document, *state, 1);
  CHECK_FALSE(state->onGui);
  auto heartbeat = false;
  QTimer::singleShot(0, browser.get(), [&] { heartbeat = state->active == 1; });
  REQUIRE(QTest::qWaitFor([&] { return heartbeat; }, 10000));
  CHECK(map.materialManager().catalogueRevision() == oldRevision);
  for (auto* name : {"sourceMaterialApply", "sourceMaterialUse"})
  {
    auto* button = materialControl<QPushButton>(*browser, name);
    CHECK_FALSE(button->isEnabled());
    Q_EMIT button->pressed();
    Q_EMIT button->clicked();
  }
  auto published = 0;
  auto onGui = true;
  auto connection = document->materialCollectionsDidChangeNotifier.connect([&] {
    ++published;
    onGui = onGui && std::this_thread::get_id() == state->gui;
  });
  SECTION("complete current success commits without a second scan or reload")
  {
    state->release();
    REQUIRE(QTest::qWaitFor([&] { return !browser->catalogueRefreshPending(); }, 10000));
    CHECK(published == 1);
    CHECK(onGui);
    CHECK(state->calls == 1);
    CHECK(state->reloads == 1);
    REQUIRE(map.materialManager().material("first"));
    CHECK(map.materialManager().material("old")); // Other mounted source remains present.
  }
  SECTION("cancel wins successful result and retry is a new complete scan")
  {
    materialControl<QPushButton>(*browser, "sourceMaterialCatalogueCancel")->click();
    REQUIRE(QTest::qWaitFor([&] { return !browser->catalogueRefreshPending(); }, 10000));
    CHECK(published == 0);
    CHECK(map.materialManager().catalogueRevision() == oldRevision);
    browser->refreshMountedCatalogue();
    requireMaterialQuery(*browser, *document, *state, 2);
    state->release();
    REQUIRE(QTest::qWaitFor([&] { return !browser->catalogueRefreshPending(); }, 10000));
    CHECK(published == 1);
    CHECK_FALSE(map.materialManager().material("first"));
    CHECK(map.materialManager().material("latest"));
  }
  SECTION("repeated refresh coalesces while the stopped borrower drains")
  {
    browser->refreshMountedCatalogue();
    browser->refreshMountedCatalogue();
    requireMaterialQuery(*browser, *document, *state, 2);
    state->release();
    REQUIRE(QTest::qWaitFor([&] { return !browser->catalogueRefreshPending(); }, 10000));
    CHECK(state->calls == 2);
    CHECK(published == 1);
    CHECK_FALSE(map.materialManager().material("first"));
  }
  SECTION("task exception retains manager and explicit retry succeeds")
  {
    state->throwQuery = true;
    state->release();
    REQUIRE(QTest::qWaitFor([&] { return !browser->catalogueRefreshPending(); }, 10000));
    CHECK(published == 0);
    CHECK(map.materialManager().catalogueRevision() == oldRevision);
    CHECK(
      materialControl<QLabel>(*browser, "sourceMaterialCatalogueStatus")
        ->text()
        .contains("failed"));
    state->throwQuery = false;
    browser->refreshMountedCatalogue();
    requireMaterialQuery(*browser, *document, *state, 2);
    state->release();
    REQUIRE(QTest::qWaitFor([&] { return !browser->catalogueRefreshPending(); }, 10000));
    CHECK(published == 1);
  }
  SECTION("context A B A cannot publish the previous A success")
  {
    env.createDirectory("external/materials");
    writeMaterialFixture(
      env,
      "external/gameinfo.txt",
      "GameInfo { FileSystem { SearchPaths { Game |gameinfo_path|. } } }");
    writeMaterialFixture(
      env, "external/materials/other.vmt", "UnlitGeneric { $basetexture other }");
    auto* picker = browser->findChild<SourceAssetPicker*>();
    REQUIRE(picker);
    REQUIRE(picker->addGameDirectory(env.dir() / "external"));
    auto* choices = materialControl<QComboBox>(*browser, "sourceAssetGame");
    choices->setCurrentIndex(1);
    CHECK(state->active == 0);
    choices->setCurrentIndex(0);
    CHECK_FALSE(browser->catalogueRefreshPending());
    CHECK(published == 0);
    CHECK(map.materialManager().catalogueRevision() == oldRevision);
  }
  SECTION("actual document replacement joins before the old mounts are destroyed")
  {
    // The app resource pool may retain the old filesystem's lazy loaders after
    // replacement. Retire this owned mount at the actual will-change boundary,
    // after the browser's earlier-registered borrowing barrier has joined it.
    auto retired = false;
    auto retireOldMount = document->documentWillChangeMapNotifier.connect([&] {
      REQUIRE(state->active == 0);
      const_cast<mdl::GameFileSystem&>(map.gameFileSystem()).unmount(mount);
      retired = true;
      CHECK(state->destroyed);
      CHECK_FALSE(state->unsafeRelease);
    });
    REQUIRE(document->reload().is_success());
    CHECK(retired);
    CHECK(state->active == 0);
    CHECK_FALSE(browser->catalogueRefreshPending());
  }
  SECTION("enable off and on revokes old epoch and joins before context changes")
  {
    auto* enabled = materialControl<QCheckBox>(*browser, "sourceAssetGameEnabled");
    enabled->setChecked(false);
    CHECK(state->active == 0);
    CHECK_FALSE(browser->catalogueRefreshPending());
    enabled->setChecked(true);
    CHECK(published == 0);
    CHECK(map.materialManager().catalogueRevision() == oldRevision);
  }
  SECTION("ready success becomes stale when manager revision changes")
  {
    map.materialManager().clear();
    state->release();
    REQUIRE(QTest::qWaitFor([&] { return !browser->catalogueRefreshPending(); }, 10000));
    CHECK(published == 0);
    CHECK_FALSE(map.materialManager().material("first"));
  }
  SECTION("mount reload failure is explicit and does not launch another query")
  {
    materialControl<QPushButton>(*browser, "sourceMaterialCatalogueCancel")->click();
    REQUIRE(QTest::qWaitFor([&] { return !browser->catalogueRefreshPending(); }, 10000));
    state->failReload = true;
    browser->refreshMountedCatalogue();
    REQUIRE(QTest::qWaitFor([&] { return !browser->catalogueRefreshPending(); }, 10000));
    CHECK(state->calls == 1);
    CHECK(published == 0);
    CHECK(map.materialManager().catalogueRevision() == oldRevision);
    CHECK(
      materialControl<QLabel>(*browser, "sourceMaterialCatalogueStatus")
        ->text()
        .contains("root reload failure"));
  }
  SECTION("hide drains without publication")
  {
    browser->hide();
    REQUIRE(QTest::qWaitFor([&] { return !browser->catalogueRefreshPending(); }, 10000));
    CHECK(published == 0);
    browser->show();
  }
  SECTION("hidden successor rejection still drains the stopped predecessor")
  {
    browser->hide();
    // No polling turn between hide and the rejected hidden successor. Even an
    // already finished predecessor remains owned until its result is consumed.
    browser->refreshMountedCatalogue();
    CHECK(browser->catalogueRefreshPending());
    CHECK(state->calls == 1);
    browser->show();
    REQUIRE(QTest::qWaitFor([&] { return !browser->catalogueRefreshPending(); }, 10000));
    CHECK(state->calls == 1);
    CHECK(state->reloads == 1);
    CHECK(state->active == 0);
    CHECK(published == 0);
    CHECK(map.materialManager().catalogueRevision() == oldRevision);
    CHECK_FALSE(map.sourceMaterialCatalogueCurrent());
    CHECK_FALSE(browser->catalogueReady());
    CHECK_FALSE(materialControl<QPushButton>(*browser, "sourceMaterialUse")->isEnabled());
    CHECK_FALSE(
      materialControl<QPushButton>(*browser, "sourceMaterialApply")->isEnabled());
  }
  SECTION("nested filesystem and mod barriers join before unmount")
  {
    document->gameFileSystemWillChangeNotifier();
    document->modsWillChangeNotifier();
    CHECK(state->active == 0);
    CHECK_FALSE(browser->catalogueRefreshPending());
    const_cast<mdl::GameFileSystem&>(map.gameFileSystem()).unmount(mount);
    CHECK(state->destroyed);
    document->gameFileSystemDidChangeNotifier();
    CHECK_FALSE(materialControl<QPushButton>(*browser, "sourceMaterialUse")->isEnabled());
    document->modsDidChangeNotifier();
    CHECK(published == 0);
  }
  SECTION(
    "only a successful ordinary full replacement can independently recertify the map")
  {
    materialControl<QPushButton>(*browser, "sourceMaterialCatalogueCancel")->click();
    REQUIRE(QTest::qWaitFor([&] { return !browser->catalogueRefreshPending(); }, 10000));
    CHECK_FALSE(map.sourceMaterialCatalogueCurrent());
    document->materialCollectionsDidChangeNotifier();
    browser->hide();
    browser->show();
    CHECK_FALSE(map.sourceMaterialCatalogueCurrent());
    CHECK_FALSE(browser->catalogueReady());
    state->failReload = true;
    mdl::reloadMaterialCollections(map);
    CHECK_FALSE(map.sourceMaterialCatalogueCurrent());
    CHECK_FALSE(browser->catalogueReady());
    state->failReload = false;
    mdl::reloadMaterialCollections(map);
    CHECK(map.sourceMaterialCatalogueCurrent());
    REQUIRE(QTest::qWaitFor([&] { return browser->catalogueReady(); }, 10000));
    browser->selectMaterialName("old");
    CHECK(materialControl<QPushButton>(*browser, "sourceMaterialUse")->isEnabled());
    CHECK(state->calls == 1); // This control deliberately uses the legacy loader path.
  }
  SECTION("refresh requested inside nested barriers starts only one outermost successor")
  {
    document->gameFileSystemWillChangeNotifier();
    browser->refreshMountedCatalogue();
    document->modsWillChangeNotifier();
    CHECK(browser->catalogueRefreshPending());
    document->gameFileSystemDidChangeNotifier();
    auto turn = false;
    QTimer::singleShot(0, browser.get(), [&] { turn = true; });
    REQUIRE(QTest::qWaitFor([&] { return turn; }, 10000));
    CHECK(state->calls == 1);
    CHECK(state->active == 0);
    document->modsDidChangeNotifier();
    requireMaterialQuery(*browser, *document, *state, 2);
    state->release();
    REQUIRE(QTest::qWaitFor([&] { return !browser->catalogueRefreshPending(); }, 10000));
    CHECK(state->calls == 2);
    CHECK(published == 1);
    CHECK(browser->catalogueReady());
  }
  SECTION(
    "one successor requested from preparation did drains after rejected predecessor")
  {
    materialControl<QPushButton>(*browser, "sourceMaterialCatalogueCancel")->click();
    REQUIRE(QTest::qWaitFor([&] { return !browser->catalogueRefreshPending(); }, 10000));
    const auto failedPreparation = GENERATE(false, true);
    state->failReload = failedPreparation;
    auto requested = false;
    auto reentrant = document->gameFileSystemDidChangeNotifier.connect([&] {
      if (!requested)
      {
        requested = true;
        state->failReload = false;
        browser->refreshMountedCatalogue();
      }
    });
    browser->refreshMountedCatalogue();
    requireMaterialQuery(*browser, *document, *state, 2);
    CHECK(requested);
    CHECK(state->reloads == 3); // Initial, rejected preparation, queued successor.
    CHECK(published == 0);
    state->release();
    REQUIRE(QTest::qWaitFor([&] { return !browser->catalogueRefreshPending(); }, 10000));
    CHECK(state->calls == 2);
    CHECK(published == 1);
    CHECK(browser->catalogueReady());
  }
  SECTION("document replacement barrier and browser destruction join borrowed FS")
  {
    document->documentWillChangeMapNotifier();
    CHECK(state->active == 0);
    browser.reset();
    const_cast<mdl::GameFileSystem&>(map.gameFileSystem()).unmount(mount);
    CHECK(state->destroyed);
    CHECK(published == 0);
  }
  if (browser)
  {
    browser.reset();
  }
  CHECK_FALSE(state->unsafeRelease);
  CHECK_FALSE(state->timedOut);
  CHECK(document->map().modificationCount() == modificationCount);
  CHECK(document->map().currentMaterialName() == currentMaterial);
}

TEST_CASE("Source loose catalogue cache refresh")
{
  auto env = fs::TestEnvironment{};
  materialInstallation(env);
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  // Map borrows GameInfo; this owner must outlive the document and its tools.
  const auto gameInfo = materialGameInfo(env.dir() / "game");
  auto document = MapDocument::loadDocument(
                    app.environmentConfig(),
                    gameInfo,
                    mdl::MapFormat::SourceVMF,
                    vm::bbox3d{8192},
                    env.dir() / "map.vmf",
                    app.taskManager(),
                    app.glManager().resourceManager())
                  | kdl::value();
  auto& map = document->map();
  REQUIRE(&map.gameInfo() == &gameInfo);
  REQUIRE(
    map.gameInfo().gameConfig.materialConfig.root == std::filesystem::path{"materials"});
  REQUIRE(map.materialManager().material("old"));
  CHECK(materialRed(map.gameFileSystem()) == 31);
  const auto oldResource = map.materialManager().material("old")->textureResource().id();
  env.createDirectory("game/materials/new");
  writeMaterialFixture(
    env, "game/materials/new/deep.vmt", "UnlitGeneric { $basetexture replacement }");
  writeMaterialFixture(
    env, "game/materials/old.vmt", "UnlitGeneric { $basetexture changed_same_path }");
  writeMaterialFixture(env, "game/materials/changed_same_path.vtf", materialPixel(99));
  auto owner = QWidget{};
  auto browser = SourceMaterialBrowser{app, *document, &owner};
  browser.show();
  browser.refreshMountedCatalogue();
  REQUIRE(QTest::qWaitFor([&] { return !browser.catalogueRefreshPending(); }, 10000));
  REQUIRE(map.materialManager().material("new/deep"));
  REQUIRE(map.materialManager().material("old"));
  CHECK(map.materialManager().material("old")->textureResource().id() != oldResource);
  CHECK(materialRed(map.gameFileSystem()) == 99);
  std::filesystem::remove(env.dir() / "game/materials/old.vmt");
  browser.refreshMountedCatalogue();
  REQUIRE(QTest::qWaitFor([&] { return !browser.catalogueRefreshPending(); }, 10000));
  CHECK_FALSE(map.materialManager().material("old"));
  CHECK(map.materialManager().material("new/deep"));
}
TEST_CASE("Source invalid catalogue authority stays revoked")
{
  const auto failure = GENERATE(0, 1, 2); // cancellation, query error, root reload error
  const auto transition = GENERATE(0, 1, 2, 3, 4, 5);
  auto env = fs::TestEnvironment{};
  materialInstallation(env);
  writeMaterialFixture(env, "map.vmf", materialCube());
  writeMaterialFixture(
    env, "game/materials/alternate.vmt", "UnlitGeneric { $basetexture alternate }");
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  // Map borrows GameInfo; this owner must outlive the document and its tools.
  const auto gameInfo = materialGameInfo(env.dir() / "game");
  auto document = MapDocument::loadDocument(
                    app.environmentConfig(),
                    gameInfo,
                    mdl::MapFormat::SourceVMF,
                    vm::bbox3d{8192},
                    env.dir() / "map.vmf",
                    app.taskManager(),
                    app.glManager().resourceManager())
                  | kdl::value();
  auto& map = document->map();
  REQUIRE(&map.gameInfo() == &gameInfo);
  REQUIRE(
    map.gameInfo().gameConfig.materialConfig.root == std::filesystem::path{"materials"});
  INFO("Fixture game path: " << map.gamePath());
  REQUIRE(map.materialManager().material("old"));
  REQUIRE(map.materialManager().material("alternate"));
  REQUIRE(map.sourceMaterialCatalogueCurrent());
  REQUIRE_FALSE(map.isReadOnlyVmfPreview());
  REQUIRE(map.isCurrentDocumentStateObservable());
  mdl::selectNodes(map, map.worldNode().defaultLayer()->children());
  const auto currentMaterial = map.currentMaterialName();
  const auto changes = map.modificationCount();
  const auto original = map.vmfScene()->serialize(map.worldNode());
  const auto revision = map.materialManager().catalogueRevision();
  auto state = std::make_shared<MaterialScanState>();
  const_cast<mdl::GameFileSystem&>(map.gameFileSystem())
    .mount({}, std::make_unique<MaterialScanFileSystem>(state));
  auto owner = QWidget{};
  auto browser = std::make_unique<SourceMaterialBrowser>(app, *document, &owner);
  browser->show();
  browser->selectMaterialName("alternate");
  auto* use = materialControl<QPushButton>(*browser, "sourceMaterialUse");
  auto* apply = materialControl<QPushButton>(*browser, "sourceMaterialApply");
  REQUIRE(QTest::qWaitFor([&] { return use->isEnabled() && apply->isEnabled(); }, 10000));
  CHECK(browser->catalogueReady());
  // A captured old press may not be reused, even after restaging the retained names.
  Q_EMIT use->pressed();
  Q_EMIT apply->pressed();
  state->failReload = failure == 2;
  browser->refreshMountedCatalogue();
  if (failure != 2)
  {
    requireMaterialQuery(*browser, *document, *state, 1);
    if (failure == 0)
    {
      materialControl<QPushButton>(*browser, "sourceMaterialCatalogueCancel")->click();
    }
    else
    {
      state->throwQuery = true;
      state->release();
    }
  }
  REQUIRE(QTest::qWaitFor([&] { return !browser->catalogueRefreshPending(); }, 10000));
  const auto checkRejected = [&] {
    CHECK_FALSE(browser->catalogueReady());
    CHECK_FALSE(map.sourceMaterialCatalogueCurrent());
    CHECK_FALSE(use->isEnabled());
    CHECK_FALSE(apply->isEnabled());
    Q_EMIT use->clicked();
    Q_EMIT apply->clicked();
    Q_EMIT use->pressed();
    Q_EMIT use->clicked();
    Q_EMIT apply->pressed();
    Q_EMIT apply->clicked();
    CHECK(map.currentMaterialName() == currentMaterial);
    CHECK(map.modificationCount() == changes);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    CHECK(map.materialManager().catalogueRevision() == revision);
    CHECK(map.materialManager().material("old"));
  };
  checkRejected();
  if (transition == 0)
  {
    browser->hide();
    browser->show();
  }
  else if (transition == 1)
  {
    browser->close();
    CHECK(showSourceMaterialBrowser(app, *document, &owner) == browser.get());
  }
  else if (transition == 2)
  {
    auto* enabled = materialControl<QCheckBox>(*browser, "sourceAssetGameEnabled");
    enabled->setChecked(false);
    enabled->setChecked(true);
  }
  else if (transition == 3)
  {
    env.createDirectory("external/materials");
    writeMaterialFixture(
      env,
      "external/gameinfo.txt",
      "GameInfo { FileSystem { SearchPaths { Game |gameinfo_path|. } } }");
    writeMaterialFixture(
      env, "external/materials/preview.vmt", "UnlitGeneric { $basetexture preview }");
    auto* picker = browser->findChild<SourceAssetPicker*>();
    REQUIRE(picker);
    REQUIRE(picker->addGameDirectory(env.dir() / "external"));
    auto* contexts = materialControl<QComboBox>(*browser, "sourceAssetGame");
    contexts->setCurrentIndex(1);
    REQUIRE(
      QTest::qWaitFor(
        [&] { return picker->available() && browser->catalogueReady(); }, 10000));
    CHECK_FALSE(
      use->isEnabled()); // Independent external folder authority is preview only.
    CHECK_FALSE(apply->isEnabled());
    contexts->setCurrentIndex(0);
  }
  else if (transition == 4)
  {
    browser.reset();
    browser = std::make_unique<SourceMaterialBrowser>(app, *document, &owner);
    browser->show();
    use = materialControl<QPushButton>(*browser, "sourceMaterialUse");
    apply = materialControl<QPushButton>(*browser, "sourceMaterialApply");
    CHECK_FALSE(map.sourceMaterialCatalogueCurrent());
  }
  else
  {
    // A failed preparation retry must neither reset the validity latch nor wedge intent.
    state->failReload = true;
    browser->refreshMountedCatalogue();
    REQUIRE(QTest::qWaitFor([&] { return !browser->catalogueRefreshPending(); }, 10000));
  }
  browser->selectMaterialName("alternate");
  checkRejected();
  browser->hide();
  browser->show();
  checkRejected();
  state->failReload = false;
  state->throwQuery = false;
  const auto expectedCalls = state->calls.load() + 1;
  browser->refreshMountedCatalogue();
  requireMaterialQuery(*browser, *document, *state, expectedCalls);
  state->release();
  REQUIRE(
    QTest::qWaitFor(
      [&] { return !browser->catalogueRefreshPending() && browser->catalogueReady(); },
      10000));
  browser->selectMaterialName("old");
  CHECK(use->isEnabled());
  CHECK(apply->isEnabled());
  CHECK(map.modificationCount() == changes);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  browser.reset();
  CHECK_FALSE(state->unsafeRelease);
  CHECK_FALSE(state->timedOut);
}

TEST_CASE("Source queued intent revokes retained Map")
{
  const auto hideInsteadOfCancel = GENERATE(false, true);
  const auto insideBarrier = GENERATE(false, true);
  auto env = fs::TestEnvironment{};
  materialInstallation(env);
  writeMaterialFixture(env, "map.vmf", materialCube());
  writeMaterialFixture(
    env, "game/materials/alternate.vmt", "UnlitGeneric { $basetexture alternate }");
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  // Map borrows GameInfo; this owner must outlive the document and its tools.
  const auto gameInfo = materialGameInfo(env.dir() / "game");
  auto document = MapDocument::loadDocument(
                    app.environmentConfig(),
                    gameInfo,
                    mdl::MapFormat::SourceVMF,
                    vm::bbox3d{8192},
                    env.dir() / "map.vmf",
                    app.taskManager(),
                    app.glManager().resourceManager())
                  | kdl::value();
  auto& map = document->map();
  REQUIRE(&map.gameInfo() == &gameInfo);
  REQUIRE(
    map.gameInfo().gameConfig.materialConfig.root == std::filesystem::path{"materials"});
  mdl::selectNodes(map, map.worldNode().defaultLayer()->children());
  const auto changes = map.modificationCount();
  const auto native = map.vmfScene()->serialize(map.worldNode());
  const auto currentMaterial = map.currentMaterialName();
  const auto revision = map.materialManager().catalogueRevision();
  const auto undoName = map.undoCommandName() ? *map.undoCommandName() : std::string{};
  const auto redoName = map.redoCommandName() ? *map.redoCommandName() : std::string{};
  auto state = std::make_shared<MaterialScanState>();
  const_cast<mdl::GameFileSystem&>(map.gameFileSystem())
    .mount({}, std::make_unique<MaterialScanFileSystem>(state));
  auto owner = QWidget{};
  auto browser = std::make_unique<SourceMaterialBrowser>(app, *document, &owner);
  browser->show();
  browser->selectMaterialName("alternate");
  REQUIRE(browser->catalogueReady());
  auto* use = materialControl<QPushButton>(*browser, "sourceMaterialUse");
  auto* apply = materialControl<QPushButton>(*browser, "sourceMaterialApply");
  REQUIRE(use->isEnabled());
  REQUIRE(apply->isEnabled());
  Q_EMIT use->pressed();
  Q_EMIT apply->pressed();
  if (insideBarrier)
  {
    document->gameFileSystemWillChangeNotifier();
  }
  browser->refreshMountedCatalogue();
  CHECK_FALSE(map.sourceMaterialCatalogueCurrent());
  // No event pumping between accepting intent and destroying its owner.
  if (hideInsteadOfCancel)
  {
    browser->hide();
  }
  else
  {
    materialControl<QPushButton>(*browser, "sourceMaterialCatalogueCancel")->click();
  }
  Q_EMIT use->clicked();
  Q_EMIT apply->clicked();
  browser.reset();
  if (insideBarrier)
  {
    document->gameFileSystemDidChangeNotifier();
  }
  CHECK(state->calls == 0);
  CHECK(state->reloads == 0);
  browser = std::make_unique<SourceMaterialBrowser>(app, *document, &owner);
  browser->show();
  browser->selectMaterialName("alternate");
  use = materialControl<QPushButton>(*browser, "sourceMaterialUse");
  apply = materialControl<QPushButton>(*browser, "sourceMaterialApply");
  CHECK_FALSE(browser->catalogueReady());
  CHECK_FALSE(map.sourceMaterialCatalogueCurrent());
  CHECK_FALSE(use->isEnabled());
  CHECK_FALSE(apply->isEnabled());
  Q_EMIT use->pressed();
  Q_EMIT use->clicked();
  Q_EMIT apply->pressed();
  Q_EMIT apply->clicked();
  CHECK(state->calls == 0);
  CHECK(state->reloads == 0);
  CHECK(map.materialManager().catalogueRevision() == revision);
  CHECK(map.currentMaterialName() == currentMaterial);
  CHECK(map.modificationCount() == changes);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == native);
  CHECK((map.undoCommandName() ? *map.undoCommandName() : std::string{}) == undoName);
  CHECK((map.redoCommandName() ? *map.redoCommandName() : std::string{}) == redoName);
  browser->refreshMountedCatalogue();
  requireMaterialQuery(*browser, *document, *state, 1);
  state->release();
  REQUIRE(
    QTest::qWaitFor(
      [&] { return !browser->catalogueRefreshPending() && browser->catalogueReady(); },
      10000));
  browser->selectMaterialName("alternate");
  CHECK(map.sourceMaterialCatalogueCurrent());
  CHECK(use->isEnabled());
  CHECK(apply->isEnabled());
  CHECK(map.currentMaterialName() == currentMaterial);
  CHECK(map.modificationCount() == changes);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == native);
  CHECK((map.undoCommandName() ? *map.undoCommandName() : std::string{}) == undoName);
  CHECK((map.redoCommandName() ? *map.redoCommandName() : std::string{}) == redoName);
  browser.reset();
  CHECK_FALSE(state->unsafeRelease);
  CHECK_FALSE(state->timedOut);
}

TEST_CASE("Source prepared swap rejects nodes-will epoch change")
{
  auto env = fs::TestEnvironment{};
  materialInstallation(env);
  writeMaterialFixture(env, "map.vmf", materialCube());
  writeMaterialFixture(
    env, "game/materials/removed.vmt", "UnlitGeneric { $basetexture removed }");
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  // Map borrows GameInfo; this owner must outlive the document and its tools.
  const auto gameInfo = materialGameInfo(env.dir() / "game");
  auto document = MapDocument::loadDocument(
                    app.environmentConfig(),
                    gameInfo,
                    mdl::MapFormat::SourceVMF,
                    vm::bbox3d{8192},
                    env.dir() / "map.vmf",
                    app.taskManager(),
                    app.glManager().resourceManager())
                  | kdl::value();
  auto& map = document->map();
  REQUIRE(&map.gameInfo() == &gameInfo);
  REQUIRE(
    map.gameInfo().gameConfig.materialConfig.root == std::filesystem::path{"materials"});
  mdl::selectNodes(map, map.worldNode().defaultLayer()->children());
  const auto changes = map.modificationCount();
  const auto native = map.vmfScene()->serialize(map.worldNode());
  const auto currentMaterial = map.currentMaterialName();
  const auto undoName = map.undoCommandName() ? *map.undoCommandName() : std::string{};
  const auto redoName = map.redoCommandName() ? *map.redoCommandName() : std::string{};
  const auto revision = map.materialManager().catalogueRevision();
  const auto* old = map.materialManager().material("old");
  const auto* removed = map.materialManager().material("removed");
  REQUIRE(old);
  REQUIRE(removed);
  const auto oldResource = old->textureResource().id();
  const auto removedResource = removed->textureResource().id();
  REQUIRE(map.prepareSourceMaterialRefresh().is_success());
  auto discovered = mdl::discoverSourceMaterialPaths(
    map.gameFileSystem(), map.gameInfo().gameConfig.materialConfig, {});
  INFO(
    "discovered result: "
    << (discovered.is_success() ? std::string{"success"}
                                : std::get<Error>(discovered.error()).msg));
  REQUIRE(discovered.is_success());
  auto prepared = std::move(discovered).value();
  auto reloaded = false;
  auto refreshSucceeded = false;
  auto rootWills = 0;
  auto rootDids = 0;
  auto deliveries = 0;
  auto fsWill = document->gameFileSystemWillChangeNotifier.connect([&] { ++rootWills; });
  auto fsDid = document->gameFileSystemDidChangeNotifier.connect([&] { ++rootDids; });
  const auto checkRetained = [&] {
    CHECK(map.materialManager().catalogueRevision() == revision);
    const auto* currentOld = map.materialManager().material("old");
    const auto* currentRemoved = map.materialManager().material("removed");
    CHECK(currentOld == old);
    CHECK(currentRemoved == removed);
    if (currentOld)
    {
      CHECK(currentOld->textureResource().id() == oldResource);
    }
    if (currentRemoved)
    {
      CHECK(currentRemoved->textureResource().id() == removedResource);
    }
    CHECK_FALSE(map.materialManager().material("added"));
    for (const auto* node : map.worldNode().defaultLayer()->children())
    {
      const auto* brush = dynamic_cast<const mdl::BrushNode*>(node);
      CHECK(brush);
      if (brush)
      {
        for (const auto& face : brush->brush().faces())
        {
          CHECK(face.material() == old);
        }
      }
    }
  };
  auto nodesWill = document->nodesWillChangeNotifier.connect([&](const auto&) {
    if (!reloaded)
    {
      reloaded = true;
      std::filesystem::remove(env.dir() / "game/materials/removed.vmt");
      writeMaterialFixture(
        env, "game/materials/added.vmt", "UnlitGeneric { $basetexture added }");
      // A distinct, nonthrowing notification path, not same-notifier recursion.
      refreshSucceeded = map.prepareSourceMaterialRefresh().is_success();
    }
  });
  auto materialDid = document->materialCollectionsDidChangeNotifier.connect([&] {
    if (++deliveries == 1)
    {
      checkRetained();
    }
  });
  CHECK_FALSE(map.commitSourceMaterialCatalogue(prepared, revision).is_success());
  CHECK(reloaded);
  CHECK(refreshSucceeded);
  CHECK(rootWills == 1);
  CHECK(rootDids == 1);
  CHECK(
    deliveries
    == 1); // A paired notification with retained, rebound state, not stale data.
  checkRetained();
  CHECK_FALSE(map.sourceMaterialCatalogueCurrent());
  CHECK(map.currentMaterialName() == currentMaterial);
  CHECK(map.modificationCount() == changes);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == native);
  CHECK((map.undoCommandName() ? *map.undoCommandName() : std::string{}) == undoName);
  CHECK((map.redoCommandName() ? *map.redoCommandName() : std::string{}) == redoName);
  REQUIRE(map.prepareSourceMaterialRefresh().is_success());
  auto retry = mdl::discoverSourceMaterialPaths(
    map.gameFileSystem(), map.gameInfo().gameConfig.materialConfig, {});
  INFO(
    "retry result: "
    << (retry.is_success() ? std::string{"success"}
                           : std::get<Error>(retry.error()).msg));
  REQUIRE(retry.is_success());
  REQUIRE(map.commitSourceMaterialCatalogue(retry.value(), revision).is_success());
  CHECK(map.sourceMaterialCatalogueCurrent());
  CHECK(map.materialManager().material("added"));
  CHECK_FALSE(map.materialManager().material("removed"));
  CHECK(deliveries == 2);
  CHECK(map.currentMaterialName() == currentMaterial);
  CHECK(map.modificationCount() == changes);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == native);
  CHECK((map.undoCommandName() ? *map.undoCommandName() : std::string{}) == undoName);
  CHECK((map.redoCommandName() ? *map.redoCommandName() : std::string{}) == redoName);
}

} // namespace tb::ui

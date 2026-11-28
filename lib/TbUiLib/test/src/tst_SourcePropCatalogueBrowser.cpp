/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <QAbstractItemView>
#include <QApplication>
#include <QComboBox>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHideEvent>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QPersistentModelIndex>
#include <QPushButton>
#include <QScrollBar>
#include <QShowEvent>
#include <QSignalSpy>
#include <QStringList>
#include <QTest>
#include <QTimer>

#include "base/Logger.h"
#include "fs/FileSystem.h"
#include "fs/PathInfo.h"
#include "fs/TestEnvironment.h"
#include "gl/GlManager.h"
#include "mdl/EnvironmentConfig.h"
#include "mdl/GameConfigFixture.h"
#include "mdl/GameFileSystem.h"
#include "mdl/Map.h"
#include "mdl/Map_Assets.h"
#include "mdl/VmfScene.h"
#include "mdl/WorldNode.h"
#include "ui/AppControllerFixture.h"
#include "ui/MapDocument.h"
#include "ui/SourcePropBrowser.h"

#include <atomic>
#include <chrono>
#include <memory>
#include <semaphore>
#include <set>
#include <stdexcept>
#include <thread>

#include <catch2/catch_test_macros.hpp>

namespace tb::ui
{
namespace
{
struct ScanState
{
  const std::thread::id ownerThread = std::this_thread::get_id();
  std::binary_semaphore release{0};
  std::atomic_int calls{0};
  std::atomic_int active{0};
  std::atomic_int stops{0};
  std::atomic_int reloads{0};
  std::atomic_bool onOwnerThread{false};
  std::atomic_bool invalidatedWhileActive{false};
  std::atomic_bool destroyed{false};
  std::atomic_bool timedOut{false};
  std::atomic_bool throwQuery{false};
  // Immutable before mounting; metadata only, never a ready model asset.
  std::vector<std::filesystem::path> paths;
};
class GatedCatalogueFileSystem : public fs::FileSystem
{
  std::shared_ptr<ScanState> m_state;

public:
  explicit GatedCatalogueFileSystem(std::shared_ptr<ScanState> state)
    : m_state{std::move(state)}
  {
  }
  ~GatedCatalogueFileSystem() override
  {
    if (m_state->active.load() != 0)
    {
      m_state->invalidatedWhileActive.store(true);
    }
    m_state->destroyed.store(true);
  }
  Result<std::filesystem::path> makeAbsolute(const std::filesystem::path&) const override
  {
    return Error{"Synthetic catalogue has no absolute files"};
  }
  fs::PathInfo pathInfo(const std::filesystem::path& path) const override
  {
    return path.empty() || path == "models" ? fs::PathInfo::Directory
           : path.extension() == ".mdl"     ? fs::PathInfo::File
                                            : fs::PathInfo::Unknown;
  }
  Result<void> reload() override
  {
    if (m_state->active.load() != 0)
    {
      m_state->invalidatedWhileActive.store(true);
    }
    ++m_state->reloads;
    return kdl::void_success;
  }
  const fs::FileSystemMetadata* metadata(
    const std::filesystem::path&, const std::string&) const override
  {
    return nullptr;
  }

protected:
  Result<std::vector<std::filesystem::path>> doFind(
    const std::filesystem::path&, const fs::TraversalMode&) const override
  {
    // Unrelated legacy material-root scans are not the gated catalogue query.
    return std::vector<std::filesystem::path>{};
  }
  Result<std::vector<std::filesystem::path>> doFind(
    const std::filesystem::path& path,
    const fs::TraversalMode&,
    const std::stop_token token) const override
  {
    if (path != "models")
    {
      return std::vector<std::filesystem::path>{};
    }
    const auto state = m_state;
    ++state->active;
    state->onOwnerThread.store(std::this_thread::get_id() == state->ownerThread);
    const auto call = ++state->calls;
    auto stop = std::stop_callback{token, [&] {
                                     ++state->stops;
                                     state->release.release();
                                   }};
    const auto released = state->release.try_acquire_for(std::chrono::seconds{10});
    --state->active;
    if (!released)
    {
      state->timedOut.store(true);
      return Error{"Synthetic scan timed out"};
    }
    if (state->throwQuery.load())
    {
      throw std::runtime_error{"synthetic catalogue exception"};
    }
    if (!state->paths.empty())
    {
      return state->paths;
    }
    // Intentionally return success after stop: the public query/task must discard it.
    return std::vector<std::filesystem::path>{
      call == 1 ? "models/stale.mdl" : "models/latest.mdl"};
  }
  Result<std::shared_ptr<fs::File>> doOpenFile(
    const std::filesystem::path&) const override
  {
    return Error{"Synthetic catalogue files are not preview assets"};
  }
};
template <typename T>
T* control(SourcePropBrowser& browser, const char* name)
{
  auto* result = browser.findChild<T*>(name);
  REQUIRE(result);
  return result;
}
} // namespace

TEST_CASE("Source prop catalogue browser cancels coalesces and joins lifetime boundaries")
{
  auto env = fs::TestEnvironment{};
  env.createDirectory("assets/models");
  env.createFile("assets/models/real.mdl", "metadata-only catalogue control");
  env.createFile("source.vmf", "world { id 1 classname worldspawn }\n");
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
  const auto count = document->map().modificationCount();
  auto state = std::make_shared<ScanState>();
  // Controlled test mount, installed before the browser can start any query.
  const_cast<mdl::GameFileSystem&>(document->map().gameFileSystem())
    .mount({}, std::make_unique<GatedCatalogueFileSystem>(state));
  auto owner = QWidget{};
  auto browser =
    std::make_unique<SourcePropBrowser>(app, *document, SourcePropPosition{}, &owner);
  auto* list = control<QListView>(*browser, "sourcePropModels");
  CHECK(list->layoutMode() == QListView::SinglePass);
  CHECK(list->uniformItemSizes());
  auto* folder = control<QComboBox>(*browser, "sourcePropFolder");
  auto* const folderModel = folder->model();
  auto folderResets = QSignalSpy{folderModel, &QAbstractItemModel::modelReset};
  auto folderInsertions = QSignalSpy{folderModel, &QAbstractItemModel::rowsInserted};
  CHECK(folder->count() == 0);
  CHECK_FALSE(folder->isEnabled());
  auto* cancel = control<QPushButton>(*browser, "sourcePropCatalogueCancel");
  auto* refresh = control<QPushButton>(*browser, "sourcePropRefresh");
  REQUIRE(QTest::qWaitFor([&] { return state->calls.load() == 1; }, 10000));
  CHECK_FALSE(state->onOwnerThread.load());
  CHECK(browser->catalogueBusy());
  CHECK_FALSE(browser->catalogueReady());
  CHECK(list->model()->rowCount() == 0);
  for (const auto* name :
       {"sourcePropPlace",
        "sourcePropReplace",
        "sourcePropAppearance",
        "sourcePropReadSelection"})
  {
    auto* action = control<QPushButton>(*browser, name);
    CHECK_FALSE(action->isEnabled());
    Q_EMIT action->pressed();
    Q_EMIT action->clicked();
  }
  auto heartbeat = false;
  QTimer::singleShot(0, browser.get(), [&] { heartbeat = state->active.load() == 1; });
  REQUIRE(QTest::qWaitFor([&] { return heartbeat; }, 10000));
  browser->selectModelPath("models/stale.mdl");
  CHECK(document->map().vmfScene()->serialize(document->map().worldNode()) == original);

  SECTION("cancel drains without publishing a partial or successful stale result")
  {
    cancel->click();
    REQUIRE(QTest::qWaitFor([&] { return !browser->catalogueBusy(); }, 10000));
    CHECK(state->stops.load() == 1);
    CHECK(folder->count() == 0);
    CHECK_FALSE(folder->isEnabled());
    CHECK(folder->model() == folderModel);
    CHECK_FALSE(browser->catalogueReady());
    CHECK(list->model()->rowCount() == 0);
    CHECK(
      control<QLabel>(*browser, "sourcePropCatalogueStatus")
        ->text()
        .contains("cancelled"));
  }
  SECTION("same-turn refresh bursts keep one worker and only publish the newest epoch")
  {
    for (auto i = 0; i < 20; ++i)
    {
      refresh->click();
    }
    REQUIRE(QTest::qWaitFor([&] { return state->calls.load() == 2; }, 10000));
    CHECK(state->active.load() == 1);
    CHECK_FALSE(browser->catalogueReady());
    CHECK(list->model()->rowCount() == 0);
    state->release.release();
    REQUIRE(QTest::qWaitFor([&] { return browser->catalogueReady(); }, 10000));
    CHECK(state->calls.load() == 2);
    auto paths = QStringList{};
    for (auto row = 0; row < list->model()->rowCount(); ++row)
    {
      paths.push_back(list->model()->index(row, 0).data().toString());
    }
    CHECK(paths.contains("models/latest.mdl"));
    CHECK_FALSE(paths.contains("models/stale.mdl"));
    CHECK(paths.contains("models/real.mdl"));
    CHECK(folder->model() == folderModel);
    CHECK(folder->isEnabled());
    REQUIRE(folder->count() == 2);
    CHECK(folder->itemText(0) == "All model folders (2)");
    CHECK(folder->itemData(0).toString().isEmpty());
    CHECK(folder->itemText(1) == "models");
    CHECK(folder->itemData(1).toString() == "models");
    CHECK(folderInsertions.isEmpty());
    const auto oldFolder = QPersistentModelIndex{folderModel->index(1, 0)};
    folder->setCurrentIndex(1);
    CHECK(list->model()->rowCount() == 2);
    mdl::reloadMaterialCollections(document->map());
    CHECK_FALSE(oldFolder.isValid());
    CHECK(folder->count() == 0);
    CHECK_FALSE(folder->isEnabled());
    CHECK_FALSE(browser->catalogueReady());
    REQUIRE(QTest::qWaitFor([&] { return state->calls.load() == 3; }, 10000));
    state->release.release();
    REQUIRE(QTest::qWaitFor([&] { return browser->catalogueReady(); }, 10000));
    CHECK(folder->model() == folderModel);
    CHECK(folder->currentIndex() == 0);
    CHECK(folderResets.count() >= 3);
    CHECK(folderInsertions.isEmpty());
  }
  SECTION("hide cancels and reopen retries without resurrecting the old prefix")
  {
    auto hide = QHideEvent{};
    QCoreApplication::sendEvent(browser.get(), &hide);
    REQUIRE(QTest::qWaitFor([&] { return !browser->catalogueBusy(); }, 10000));
    CHECK_FALSE(browser->catalogueReady());
    auto show = QShowEvent{};
    QCoreApplication::sendEvent(browser.get(), &show);
    REQUIRE(QTest::qWaitFor([&] { return state->calls.load() == 2; }, 10000));
    state->release.release();
    REQUIRE(QTest::qWaitFor([&] { return browser->catalogueReady(); }, 10000));
    CHECK(list->model()->index(0, 0).data().toString() == "models/latest.mdl");
  }
  SECTION("query exceptions become visible failure, never a successful empty catalogue")
  {
    state->throwQuery.store(true);
    state->release.release();
    REQUIRE(QTest::qWaitFor([&] { return !browser->catalogueBusy(); }, 10000));
    CHECK_FALSE(browser->catalogueReady());
    CHECK(list->model()->rowCount() == 0);
    CHECK(
      control<QLabel>(*browser, "sourcePropCatalogueStatus")
        ->text()
        .contains("synthetic catalogue exception"));
  }
  SECTION("filesystem rescan joins before child reload")
  {
    mdl::reloadMaterialCollections(document->map());
    CHECK(state->stops.load() == 1);
    CHECK(state->active.load() == 0);
    CHECK(state->reloads.load() > 0);
    CHECK_FALSE(state->invalidatedWhileActive.load());
    CHECK_FALSE(browser->catalogueReady());
  }
  SECTION("gamepath replacement joins before old mount destruction")
  {
    env.createDirectory("other-game");
    document->map().setGamePath(env.dir() / "other-game");
    CHECK(state->destroyed.load());
    CHECK(state->stops.load() == 1);
    CHECK_FALSE(state->invalidatedWhileActive.load());
  }
  SECTION("map replacement joins old filesystem before document generation changes")
  {
    const auto generation = document->mapGeneration();
    REQUIRE(document
              ->load(
                environment,
                mdl::QuakeGameInfo,
                mdl::MapFormat::SourceVMF,
                vm::bbox3d{8192},
                env.dir() / "source.vmf")
              .is_success());
    CHECK(document->mapGeneration() > generation);
    CHECK(state->destroyed.load());
    CHECK(state->stops.load() == 1);
    CHECK_FALSE(state->invalidatedWhileActive.load());
    REQUIRE(QTest::qWaitFor([&] { return browser->catalogueReady(); }, 10000));
    for (auto row = 0; row < list->model()->rowCount(); ++row)
    {
      CHECK(list->model()->index(row, 0).data().toString() != "models/stale.mdl");
    }
    browser.reset();
  }
  SECTION("document teardown joins even when the browser has not yet been destroyed")
  {
    document.reset();
    CHECK(state->destroyed.load());
    CHECK(state->active.load() == 0);
    CHECK(state->stops.load() == 1);
    CHECK_FALSE(state->invalidatedWhileActive.load());
    CHECK_FALSE(browser->catalogueReady());
    browser.reset();
  }
  SECTION("browser teardown joins before releasing its borrowed query")
  {
    browser.reset();
    CHECK(state->active.load() == 0);
    CHECK(state->stops.load() == 1);
  }
  CHECK_FALSE(state->timedOut.load());
  if (document)
  {
    CHECK(document->map().modificationCount() == count);
    CHECK(document->map().vmfScene()->serialize(document->map().worldNode()) == original);
  }
}
TEST_CASE(
  "Source prop catalogue deferred indexing errors use the live document logging hub")
{
  class CaptureLogger : public Logger
  {
    const std::thread::id m_owner = std::this_thread::get_id();

  public:
    std::atomic_bool workerIndexError{false};

  private:
    void doLog(const LogLevel level, const std::string_view message) override
    {
      if (
        level == LogLevel::Error
        && message.find("Could not index Source content") != std::string_view::npos
        && std::this_thread::get_id() != m_owner)
      {
        workerIndexError.store(true);
      }
    }
  };
  auto env = fs::TestEnvironment{};
  env.createDirectory("game/models");
  env.createFile("game/gameinfo.txt", R"(
    "GameInfo" { "FileSystem" { "SearchPaths" { "Game" "|gameinfo_path|." } } }
  )");
  env.createSymLink("game/models/loop", "game/models/loop");
  env.createFile("source.vmf", "world { id 1 classname worldspawn }\n");
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto logger = CaptureLogger{}; // Outlives the document even if a REQUIRE fails.
  auto environment = app.environmentConfig();
  auto document = MapDocument::loadDocument(
                    environment,
                    mdl::QuakeGameInfo,
                    mdl::MapFormat::SourceVMF,
                    vm::bbox3d{8192},
                    env.dir() / "source.vmf",
                    app.taskManager(),
                    app.glManager().resourceManager())
                  | kdl::value();
  document->setTargetLogger(&logger);
  // Install the production Source loose mount before constructing the browser.
  auto& fileSystem = const_cast<mdl::GameFileSystem&>(document->map().gameFileSystem());
  REQUIRE(fileSystem.initializeSource(env.dir() / "game", document->map().logger())
            .is_success());
  const auto original =
    document->map().vmfScene()->serialize(document->map().worldNode());
  auto owner = QWidget{};
  auto browser = SourcePropBrowser{app, *document, {}, &owner};
  REQUIRE(QTest::qWaitFor([&] { return !browser.catalogueBusy(); }, 10000));
  CHECK(logger.workerIndexError.load());
  CHECK_FALSE(browser.catalogueReady());
  CHECK(
    control<QAbstractItemView>(browser, "sourcePropModels")->model()->rowCount() == 0);
  CHECK(
    control<QLabel>(browser, "sourcePropCatalogueStatus")
      ->text()
      .contains("could not be read"));
  CHECK(document->map().vmfScene()->serialize(document->map().worldNode()) == original);
  document->setTargetLogger(nullptr);
}
TEST_CASE("Source prop catalogue complete large actual view filtering and layout control")
{
  const auto native = qEnvironmentVariableIsSet("SOURCEBROOM_CATALOGUE_LAYOUT_CONTROL");
  if (native)
  {
    REQUIRE(QApplication::platformName() == "windows");
  }
  auto reports = QJsonArray{};
  // Preserve the production SinglePass behavior: a Batched candidate failed
  // middle-row reveal under this control. Public settling is not internal proof.
  {
    auto env = fs::TestEnvironment{};
    env.createFile("source.vmf", "world { id 1 classname worldspawn }\n");
    auto fixture = AppControllerFixture{};
    auto& app = fixture.appController();
    const auto gameInfo = mdl::QuakeGameInfo; // Outlives Map and browser workers.
    auto document = MapDocument::loadDocument(
                      app.environmentConfig(),
                      gameInfo,
                      mdl::MapFormat::SourceVMF,
                      vm::bbox3d{8192},
                      env.dir() / "source.vmf",
                      app.taskManager(),
                      app.glManager().resourceManager())
                    | kdl::value();
    auto& map = document->map();
    const auto original = map.vmfScene()->serialize(map.worldNode());
    const auto count = map.modificationCount();
    auto state = std::make_shared<ScanState>();
    constexpr auto catalogueSize = 32768;
    for (auto i = 0; i < catalogueSize; ++i)
    {
      state->paths.emplace_back(
        "models/bulk/" + std::string{i % 2 == 0 ? "even/" : "odd/"} + "model"
        + std::to_string(i) + ".mdl");
    }
    const_cast<mdl::GameFileSystem&>(map.gameFileSystem())
      .mount({}, std::make_unique<GatedCatalogueFileSystem>(state));
    auto owner = QWidget{};
    auto browser = SourcePropBrowser{app, *document, {}, &owner};
    auto* list = control<QListView>(browser, "sourcePropModels");
    CHECK(list->layoutMode() == QListView::SinglePass);
    CHECK(list->uniformItemSizes());
    if (native)
    {
      browser.resize(1100, 700);
      browser.show();
      REQUIRE(QTest::qWaitForWindowExposed(&browser));
    }
    REQUIRE(QTest::qWaitFor([&] { return state->active.load() == 1; }, 10000));
    auto* model = list->model();
    auto resets = QSignalSpy{model, &QAbstractItemModel::modelReset};
    auto insertions = QSignalSpy{model, &QAbstractItemModel::rowsInserted};
    CHECK(model->rowCount() == 0);
    auto phaseClock = QElapsedTimer{};
    auto phaseTicks = 0;
    auto heartbeat = QTimer{};
    // Disconnect before captured locals unwind, including a failing REQUIRE.
    auto phaseContext = QObject{};
    QObject::connect(&heartbeat, &QTimer::timeout, &phaseContext, [&] {
      if (phaseClock.isValid())
      {
        ++phaseTicks;
      }
    });
    const auto phaseConnection =
      QObject::connect(model, &QAbstractItemModel::modelReset, &phaseContext, [&] {
        if (model->rowCount() == catalogueSize)
        {
          phaseClock.start();
        }
      });
    heartbeat.start(0);
    state->release.release();
    REQUIRE(QTest::qWaitFor([&] { return browser.catalogueReady(); }, 10000));
    REQUIRE(model->rowCount() == catalogueSize);
    CHECK(resets.count() == 1);
    CHECK(insertions.isEmpty());
    REQUIRE(phaseClock.isValid());
    auto report = QJsonObject{};
    report["mode"] = "SinglePass-current-production";
    report["rows"] = catalogueSize;
    if (native)
    {
      REQUIRE(
        QTest::qWaitFor(
          [&] {
            return list->visualRect(model->index(0, 0))
              .intersects(list->viewport()->rect());
          },
          10000));
      report["firstVisibleMs"] = double(phaseClock.elapsed());
    }
    for (const auto row : {0, catalogueSize / 2, catalogueSize - 1})
    {
      const auto index = model->index(row, 0);
      list->setCurrentIndex(index);
      list->scrollTo(index, QAbstractItemView::PositionAtCenter);
      CHECK(list->currentIndex() == index);
      CHECK(
        control<QLineEdit>(browser, "sourcePropPath")->text() == index.data().toString());
      if (native)
      {
        const auto revealed = QTest::qWaitFor(
          [&] { return list->visualRect(index).intersects(list->viewport()->rect()); },
          10000);
        INFO("layout mode=" << int(list->layoutMode()) << ", requested row=" << row);
        INFO("scroll=" << list->verticalScrollBar()->value() << "/"
                       << list->verticalScrollBar()->maximum());
        INFO("row top=" << list->visualRect(index).top()
                        << ", viewport height=" << list->viewport()->height());
        REQUIRE(revealed);
      }
    }
    if (native)
    {
      report["lastRowRevealMs"] = double(phaseClock.elapsed());
      auto stableTurns = 0;
      auto previousMaximum = -1;
      auto previousRect = QRect{};
      REQUIRE(
        QTest::qWaitFor(
          [&] {
            const auto maximum = list->verticalScrollBar()->maximum();
            const auto rect = list->visualRect(model->index(catalogueSize - 1, 0));
            stableTurns =
              maximum == previousMaximum && rect == previousRect ? stableTurns + 1 : 0;
            previousMaximum = maximum;
            previousRect = rect;
            return stableTurns >= 3 && rect.intersects(list->viewport()->rect());
          },
          10000));
      report["observedScrollSettledMs"] = double(phaseClock.elapsed());
      report["viewPhaseTimerTicks"] = phaseTicks;
      report["internalLayoutCompletionObservable"] = false;
      browser.resize(900, 600);
      list->scrollTo(model->index(catalogueSize - 1, 0));
      REQUIRE(
        QTest::qWaitFor(
          [&] {
            return list->visualRect(model->index(catalogueSize - 1, 0))
              .intersects(list->viewport()->rect());
          },
          10000));
      report["resizeRevealMs"] = double(phaseClock.elapsed());
    }
    heartbeat.stop();
    QObject::disconnect(phaseConnection);
    // Independent path-set oracle, not the production matching helper.
    auto expected = std::set<std::string>{};
    for (const auto& path : state->paths)
    {
      expected.insert(path.generic_string());
    }
    auto actual = std::set<std::string>{};
    for (auto row = 0; row < catalogueSize; ++row)
    {
      actual.insert(model->index(row, 0).data().toString().toStdString());
    }
    CHECK(actual == expected);
    auto* folders = control<QComboBox>(browser, "sourcePropFolder");
    const auto evenFolder = folders->findData("models/bulk/even");
    REQUIRE(evenFolder >= 0);
    folders->setCurrentIndex(evenFolder);
    CHECK(model->rowCount() == catalogueSize / 2);
    auto* search = control<QLineEdit>(browser, "sourcePropSearch");
    auto filterClock = QElapsedTimer{};
    filterClock.start();
    search->setText("BULK model12");
    auto filtered = std::set<std::string>{};
    for (auto i = 0; i < catalogueSize; i += 2)
    {
      if (std::to_string(i).starts_with("12"))
      {
        filtered.insert("models/bulk/even/model" + std::to_string(i) + ".mdl");
      }
    }
    actual.clear();
    for (auto row = 0; row < model->rowCount(); ++row)
    {
      actual.insert(model->index(row, 0).data().toString().toStdString());
    }
    CHECK(actual == filtered);
    report["filterAndOracleMs"] = double(filterClock.elapsed());
    if (native)
    {
      REQUIRE(model->rowCount() > 0);
      const auto lastFiltered = model->index(model->rowCount() - 1, 0);
      list->setCurrentIndex(lastFiltered);
      list->scrollTo(lastFiltered);
      REQUIRE(
        QTest::qWaitFor(
          [&] {
            return list->visualRect(lastFiltered).intersects(list->viewport()->rect());
          },
          10000));
      report["filteredRevealAndOracleMs"] = double(filterClock.elapsed());
    }
    search->setText("no-such-model");
    CHECK(model->rowCount() == 0);
    search->clear();
    folders->setCurrentIndex(0);
    REQUIRE(model->rowCount() == catalogueSize);
    const auto old = QPersistentModelIndex{model->index(catalogueSize - 1, 0)};
    auto resetClock = QElapsedTimer{};
    resetClock.start();
    control<QPushButton>(browser, "sourcePropRefresh")->click();
    CHECK_FALSE(old.isValid());
    report["oldModelResetReturnMs"] = double(resetClock.elapsed());
    REQUIRE(QTest::qWaitFor([&] { return state->active.load() == 1; }, 10000));
    CHECK(model->rowCount() == 0);
    for (const auto* name :
         {"sourcePropPlace",
          "sourcePropReplace",
          "sourcePropAppearance",
          "sourcePropReadSelection"})
    {
      auto* action = control<QPushButton>(browser, name);
      CHECK_FALSE(action->isEnabled());
      Q_EMIT action->pressed();
      Q_EMIT action->clicked();
    }
    control<QPushButton>(browser, "sourcePropCatalogueCancel")->click();
    REQUIRE(QTest::qWaitFor([&] { return !browser.catalogueBusy(); }, 10000));
    CHECK_FALSE(browser.catalogueReady());
    CHECK(model->rowCount() == 0);
    // Only a newly requested complete result may repopulate the view.
    auto hide = QHideEvent{};
    QCoreApplication::sendEvent(&browser, &hide);
    auto show = QShowEvent{};
    QCoreApplication::sendEvent(&browser, &show);
    REQUIRE(QTest::qWaitFor([&] { return state->active.load() == 1; }, 10000));
    state->release.release();
    REQUIRE(QTest::qWaitFor([&] { return browser.catalogueReady(); }, 10000));
    CHECK(model->rowCount() == catalogueSize);
    CHECK(insertions.isEmpty());
    CHECK_FALSE(state->timedOut.load());
    CHECK_FALSE(state->invalidatedWhileActive.load());
    CHECK(map.modificationCount() == count);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    browser.hide();
    reports.push_back(report);
  }
  if (native)
  {
    const auto path = qEnvironmentVariable("SOURCEBROOM_CATALOGUE_LAYOUT_REPORT");
    REQUIRE(QFileInfo{path}.isAbsolute());
    auto file = QFile{path};
    REQUIRE(file.open(QIODevice::WriteOnly | QIODevice::NewOnly));
    const auto json = QJsonDocument{reports}.toJson();
    REQUIRE(file.write(json) == json.size());
  }
}
} // namespace tb::ui

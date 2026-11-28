/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QObject>
#include <QSignalSpy>
#include <QTest>
#include <QTimer>

#include "ui/SourcePropCatalogueTask.h"

#include "kd/result.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <semaphore>
#include <set>
#include <stdexcept>
#include <thread>

#include <catch2/catch_test_macros.hpp>

namespace tb::ui
{
TEST_CASE(
  "Source prop shared ancestors preserve every prepared entry and exact folders",
  "[source-catalogue-folders]")
{
  const auto* control = std::getenv("SOURCEBROOM_FOLDER_INDEX_CONTROL");
  const auto profiling = control && std::string{control} == "1";
  const auto count = profiling ? size_t{32768} : size_t{256};
  auto deep = std::string{"models/shared"};
  for (auto i = 0; i < 16; ++i)
  {
    deep += "/level" + std::to_string(i);
  }
  auto paths = std::vector<std::filesystem::path>{
    "root.mdl",
    "models/root.mdl",
    "models/shared/direct.mdl",
    "models/shared/prefix/a.mdl",
    "models/shared/prefix2/b.mdl",
    "models/shared2/neighbor.mdl",
    "models/SHARED/Upper/c.mdl",
    deep + "/child/leaf.mdl"};
  for (auto parent = std::filesystem::path{deep}; !parent.empty();
       parent = parent.parent_path())
  {
    paths.push_back(parent / "direct.mdl");
  }
  for (auto i = size_t{0}; i < count; ++i)
  {
    paths.emplace_back(deep + "/model_" + std::to_string(i) + ".mdl");
  }
  auto folders = std::set<std::string>{};
  for (const auto& path : paths)
  {
    // Independent reference walks every parent even when already encountered.
    for (auto parent = path.parent_path(); !parent.empty(); parent = parent.parent_path())
    {
      folders.insert(parent.generic_string());
    }
  }
  auto expected = SourcePropFolderList::PreparedFolders{};
  for (const auto& folder : folders)
  {
    expected.push_back(QString::fromStdString(folder));
  }
  for (auto order = 0; order < 3; ++order)
  {
    CAPTURE(order);
    if (order == 1)
    {
      std::reverse(paths.begin(), paths.end());
    }
    else if (order == 2)
    {
      std::rotate(paths.begin(), paths.begin() + paths.size() / 2, paths.end());
    }
    auto elapsed = QElapsedTimer{};
    elapsed.start();
    auto task = SourcePropCatalogueTask{
      [owned = paths](std::stop_token) -> Result<std::vector<std::filesystem::path>> {
        return owned;
      }};
    while (!task.finished() && elapsed.elapsed() < 30000)
    {
      QCoreApplication::processEvents(QEventLoop::AllEvents, 1);
      std::this_thread::yield();
    }
    const auto milliseconds = double(elapsed.nsecsElapsed()) / 1e6;
    REQUIRE(task.finished());
    auto result = task.takeResult();
    REQUIRE(result);
    REQUIRE(result->is_success());
    auto catalogue = std::move(*result) | kdl::value();
    CHECK_FALSE(task.takeResult());
    CHECK(catalogue.folders == expected);
    REQUIRE(catalogue.entries.size() == paths.size());
    for (auto i = size_t{0}; i < paths.size(); ++i)
    {
      CHECK(catalogue.entries[i].path == paths[i]);
      CHECK(catalogue.entries[i].name == paths[i].generic_string());
      CHECK(
        catalogue.entries[i].label == QString::fromStdString(paths[i].generic_string()));
    }
    if (profiling)
    {
      std::cout
        << "A576_PROP_PREPARE paths=" << paths.size()
        << " folders=" << catalogue.folders.size() << " order=" << order
        << " phase_ms=" << milliseconds
        << " complete_entries_and_folders=1 query_path_prepare_and_folders_included=1\n";
    }
  }
}

TEST_CASE("Source prop catalogue prepares owned values off-thread before one publication")
{
  const auto ownerThread = std::this_thread::get_id();
  auto workerThread = std::thread::id{};
  auto keepAlive = std::make_shared<int>(7);
  auto pinnedValue = std::atomic_int{0};
  auto task = SourcePropCatalogueTask{
    [&, pin = keepAlive](std::stop_token) -> Result<std::vector<std::filesystem::path>> {
      workerThread = std::this_thread::get_id();
      pinnedValue.store(*pin);
      return std::vector<std::filesystem::path>{
        "models/props/chair.mdl", "models/props/nested/table.mdl"};
    }};
  REQUIRE(QTest::qWaitFor([&] { return task.finished(); }, 10000));
  auto result = task.takeResult();
  REQUIRE(result);
  REQUIRE(result->is_success());
  CHECK(workerThread != ownerThread);
  CHECK(pinnedValue.load() == 7);
  CHECK(keepAlive.use_count() == 1);
  CHECK_FALSE(task.takeResult());
  auto catalogue = std::move(*result) | kdl::value();
  CHECK(
    catalogue.folders
    == SourcePropFolderList::PreparedFolders{
      "models", "models/props", "models/props/nested"});
  auto model = SourcePropModelList{};
  auto resets = QSignalSpy{&model, &QAbstractItemModel::modelReset};
  CHECK(model.rowCount() == 0);
  CHECK(resets.isEmpty());
  model.setPreparedPaths(std::move(catalogue.entries));
  REQUIRE(model.rowCount() == 2);
  CHECK(resets.count() == 1);
  CHECK(model.path(model.index(1, 0)) == "models/props/nested/table.mdl");
  CHECK(model.data(model.index(1, 0)).toString() == "models/props/nested/table.mdl");
}

TEST_CASE("Source prop catalogue prepares 100000 synthetic leaf folders without files")
{
  auto task = SourcePropCatalogueTask{
    [](std::stop_token) -> Result<std::vector<std::filesystem::path>> {
      auto paths = std::vector<std::filesystem::path>{};
      paths.reserve(100000);
      for (auto i = 0; i < 100000; ++i)
      {
        paths.emplace_back("models/folder_" + std::to_string(i) + "/sample.mdl");
      }
      return paths;
    }};
  REQUIRE(QTest::qWaitFor([&] { return task.finished(); }, 30000));
  auto result = task.takeResult();
  REQUIRE(result);
  REQUIRE(result->is_success());
  auto catalogue = std::move(*result) | kdl::value();
  CHECK(catalogue.entries.size() == 100000);
  REQUIRE(catalogue.folders.size() == 100001);
  CHECK(catalogue.folders.front() == "models");
  CHECK(catalogue.folders.back() == "models/folder_99999");
  auto model = SourcePropFolderList{};
  auto resets = QSignalSpy{&model, &QAbstractItemModel::modelReset};
  auto insertions = QSignalSpy{&model, &QAbstractItemModel::rowsInserted};
  model.setFolders(std::move(catalogue.folders), "All model folders (100000)");
  CHECK(model.rowCount() == 100002);
  CHECK(resets.count() == 1);
  CHECK(insertions.isEmpty());
  CHECK(model.index(100001, 0).data(Qt::UserRole).toString() == "models/folder_99999");
}

TEST_CASE("Source prop catalogue cancellation keeps GUI events live and discards success")
{
  auto entered = std::binary_semaphore{0};
  auto release = std::binary_semaphore{0};
  auto task = SourcePropCatalogueTask{
    [&](const std::stop_token stop) -> Result<std::vector<std::filesystem::path>> {
      auto unblock = std::stop_callback{stop, [&] { release.release(); }};
      entered.release();
      release.acquire();
      // Deliberately simulate an underlying operation that returns success after
      // cancellation: no caller may publish it or its prepared prefix.
      return std::vector<std::filesystem::path>{"models/never_publish.mdl"};
    }};
  REQUIRE(entered.try_acquire_for(std::chrono::seconds{10}));
  auto context = QObject{};
  auto heartbeat = false;
  QTimer::singleShot(0, &context, [&] {
    heartbeat = !task.finished();
    task.requestStop();
  });
  REQUIRE(QTest::qWaitFor([&] { return task.finished(); }, 10000));
  CHECK(heartbeat);
  auto result = task.takeResult();
  REQUIRE(result);
  CHECK(result->is_error());
  CHECK_FALSE(task.takeResult());
}

TEST_CASE("Source prop catalogue cancellation before consumption beats ready results")
{
  auto task = SourcePropCatalogueTask{
    [](std::stop_token) -> Result<std::vector<std::filesystem::path>> {
      return std::vector<std::filesystem::path>{"models/old.mdl"};
    }};
  REQUIRE(QTest::qWaitFor([&] { return task.finished(); }, 10000));
  task.requestStop();
  auto result = task.takeResult();
  REQUIRE(result);
  CHECK(result->is_error());
}

TEST_CASE(
  "Source prop catalogue joins before owner teardown and contains query exceptions")
{
  SECTION("destruction requests stop and joins before releasing borrowed state")
  {
    auto entered = std::binary_semaphore{0};
    auto release = std::binary_semaphore{0};
    auto exited = std::atomic_bool{false};
    {
      auto task = SourcePropCatalogueTask{
        [&](const std::stop_token stop) -> Result<std::vector<std::filesystem::path>> {
          auto unblock = std::stop_callback{stop, [&] { release.release(); }};
          entered.release();
          release.acquire();
          exited.store(true);
          return Error{"stopped"};
        }};
      REQUIRE(entered.try_acquire_for(std::chrono::seconds{10}));
      CHECK_FALSE(exited.load());
    }
    CHECK(exited.load());
  }
  SECTION("standard exceptions are explicit errors, not successful empty lists")
  {
    auto task = SourcePropCatalogueTask{
      [](std::stop_token) -> Result<std::vector<std::filesystem::path>> {
        throw std::runtime_error{"catalogue test exception"};
      }};
    REQUIRE(QTest::qWaitFor([&] { return task.finished(); }, 10000));
    auto result = task.takeResult();
    REQUIRE(result);
    CHECK(result->is_error());
  }
  SECTION("unknown exceptions stay contained in the worker")
  {
    auto task = SourcePropCatalogueTask{
      [](std::stop_token) -> Result<std::vector<std::filesystem::path>> { throw 42; }};
    REQUIRE(QTest::qWaitFor([&] { return task.finished(); }, 10000));
    auto result = task.takeResult();
    REQUIRE(result);
    CHECK(result->is_error());
  }
}
} // namespace tb::ui

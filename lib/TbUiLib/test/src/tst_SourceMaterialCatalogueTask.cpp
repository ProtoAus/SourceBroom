/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <QObject>
#include <QTest>
#include <QTimer>

#include "ui/SourceMaterialCatalogueTask.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <stdexcept>
#include <thread>

#include <catch2/catch_test_macros.hpp>

namespace tb::ui
{
namespace
{
struct MaterialQueryGate
{
  std::mutex mutex;
  std::condition_variable changed;
  bool entered = false;
  bool released = false;
  bool exited = false;
  bool timedOut = false;
  std::thread::id thread;

  Result<mdl::PreparedSourceMaterialPaths> query(std::stop_token token)
  {
    const auto stop = std::stop_callback{token, [&] { release(); }};
    auto lock = std::unique_lock{mutex};
    thread = std::this_thread::get_id();
    entered = true;
    changed.notify_all();
    timedOut =
      !changed.wait_for(lock, std::chrono::seconds{10}, [&] { return released; });
    exited = true;
    return mdl::PreparedSourceMaterialPaths{{}, {"materials/never_partial.vmt"}};
  }
  void release()
  {
    const auto lock = std::lock_guard{mutex};
    released = true;
    changed.notify_all();
  }
  bool hasEntered()
  {
    const auto lock = std::lock_guard{mutex};
    return entered;
  }
};
} // namespace

TEST_CASE("Source material task runs off GUI while heartbeat cancels a blocked query")
{
  auto gate = MaterialQueryGate{};
  auto task = SourceMaterialCatalogueTask{[&](auto token) { return gate.query(token); }};
  REQUIRE(QTest::qWaitFor([&] { return gate.hasEntered(); }, 10000));
  auto context = QObject{};
  auto heartbeat = false;
  QTimer::singleShot(0, &context, [&] {
    heartbeat = !task.finished();
    task.requestStop();
  });
  REQUIRE(QTest::qWaitFor([&] { return task.finished(); }, 10000));
  auto result = task.takeResult();
  REQUIRE(result);
  CHECK_FALSE(result->is_success()); // Query deliberately returned success after stop.
  CHECK(heartbeat);
  CHECK(gate.thread != std::this_thread::get_id());
  CHECK(gate.exited);
  CHECK_FALSE(gate.timedOut);
  CHECK_FALSE(task.takeResult());
}

TEST_CASE("Source material task ready success cannot outrun cancellation")
{
  auto task =
    SourceMaterialCatalogueTask{[](auto) -> Result<mdl::PreparedSourceMaterialPaths> {
      return mdl::PreparedSourceMaterialPaths{{}, {"materials/ready.vmt"}};
    }};
  REQUIRE(QTest::qWaitFor([&] { return task.finished(); }, 10000));
  task.requestStop();
  auto result = task.takeResult();
  REQUIRE(result);
  CHECK_FALSE(result->is_success());
  CHECK_FALSE(task.takeResult());
}

TEST_CASE("Source material task joins borrowers before destruction or explicit drain")
{
  auto gate = MaterialQueryGate{};
  {
    auto task =
      SourceMaterialCatalogueTask{[&](auto token) { return gate.query(token); }};
    REQUIRE(QTest::qWaitFor([&] { return gate.hasEntered(); }, 10000));
    SECTION("destructor joins") {}
    SECTION("explicit lifetime barrier joins")
    {
      task.cancelAndWait();
      CHECK(gate.exited);
      CHECK_FALSE(task.takeResult());
    }
  }
  CHECK(gate.exited);
  CHECK_FALSE(gate.timedOut);
}

TEST_CASE("Source material task contains exceptions and allows a fresh retry")
{
  auto failed =
    SourceMaterialCatalogueTask{[](auto) -> Result<mdl::PreparedSourceMaterialPaths> {
      throw std::runtime_error{"synthetic material failure"};
    }};
  REQUIRE(QTest::qWaitFor([&] { return failed.finished(); }, 10000));
  auto failure = failed.takeResult();
  REQUIRE(failure);
  CHECK_FALSE(failure->is_success());
  auto retry =
    SourceMaterialCatalogueTask{[](auto) -> Result<mdl::PreparedSourceMaterialPaths> {
      return mdl::PreparedSourceMaterialPaths{{}, {"materials/retry.vmt"}};
    }};
  REQUIRE(QTest::qWaitFor([&] { return retry.finished(); }, 10000));
  auto success = retry.takeResult();
  REQUIRE(success);
  REQUIRE(success->is_success());
  CHECK(
    success->value().paths == std::vector<std::filesystem::path>{"materials/retry.vmt"});
}
} // namespace tb::ui

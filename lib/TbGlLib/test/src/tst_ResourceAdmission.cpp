/*
 SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "base/Result.h"
#include "gl/MockTaskRunner.h"
#include "gl/ResourceManager.h"
#include "gl/TestGl.h"

#include "kd/reflection_decl.h"

#include <future>
#include <memory>
#include <stdexcept>
#include <thread>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

namespace tb::gl
{
namespace
{
struct AdmissionPayload
{
  std::shared_ptr<size_t> drops;
  std::shared_ptr<void> lifetime;
  void upload(Gl&) {}
  void drop(Gl&)
  {
    if (drops)
    {
      ++*drops;
    }
  }
  kdl_reflect_inline_empty(AdmissionPayload);
};
using AdmissionResource = Resource<AdmissionPayload>;

struct AdmissionFixture
{
  TestGl gl;
  MockTaskRunner runner;
  ResourceManager manager;
  std::vector<std::string> errors;
  ProcessContext context{
    gl, [&](const auto&, const auto& error) { errors.push_back(error); }};
  ResourceProcessMetrics metrics;

  std::shared_ptr<AdmissionResource> add(
    ResourceLoader<AdmissionPayload> loader = []() -> Result<AdmissionPayload> {
      return AdmissionPayload{};
    })
  {
    auto resource = std::make_shared<AdmissionResource>(std::move(loader));
    manager.addResource(resource);
    return resource;
  }
  void tick()
  {
    manager.process(
      [&](auto task) { return runner.run(std::move(task)); },
      context,
      std::nullopt,
      &metrics);
  }
};

struct ReleaseWorker
{
  std::promise<void>& release;
  ~ReleaseWorker()
  {
    try
    {
      release.set_value();
    }
    catch (const std::future_error&)
    {
      // The successful path already released it; failure must also unblock join.
    }
  }
};
} // namespace

TEST_CASE("Resource admission bounds queued and decoded backlog and resumes fairly")
{
  auto f = AdmissionFixture{};
  REQUIRE(f.manager.setLoadLimit(1));
  auto first = f.add();
  auto second = f.add();
  auto third = f.add();
  f.tick();
  REQUIRE(f.runner.tasks.size() == 1);
  CHECK(f.manager.activeLoadLeases() == 1);
  CHECK(f.metrics.loadsStarted == 1);
  CHECK(f.metrics.deniedLoadStarts == 2);
  CHECK(second->phase() == ResourcePhase::Unloaded);
  f.runner.resolveNextPromise();
  CHECK(f.manager.activeLoadLeases() == 1); // Completed but not collected.
  f.tick();
  REQUIRE(first->phase() == ResourcePhase::Loaded);
  CHECK(f.manager.activeLoadLeases() == 1); // Decoded but not uploaded.
  CHECK(second->phase() == ResourcePhase::Unloaded);
  first->uploadSync(f.gl);
  CHECK(f.manager.activeLoadLeases() == 0);

  // A fresh low-index request cannot steal the next grant from later entries.
  *first =
    AdmissionResource{[]() -> Result<AdmissionPayload> { return AdmissionPayload{}; }};
  f.tick();
  CHECK(second->phase() == ResourcePhase::Loading);
  CHECK(first->phase() == ResourcePhase::Unloaded);
  CHECK(third->phase() == ResourcePhase::Unloaded);
  CHECK(f.manager.snapshot().loadLimit == std::optional<size_t>{1});
  CHECK(f.manager.snapshot().activeLoadLeases == 1);
  CHECK(f.manager.snapshot().peakLoadLeases == 1);
  CHECK(f.manager.snapshot().loadAdmissionTracking);
  CHECK(f.manager.snapshot().deniedLoadStarts >= 2);
}

TEST_CASE("Resource admission retains orphaned queued tasks and fulfilled promises")
{
  auto f = AdmissionFixture{};
  REQUIRE(f.manager.setLoadLimit(1));
  auto first = f.add();
  auto second = f.add();
  SECTION("discarding a resource does not release queued work")
  {
    f.tick();
    first->drop();
    first.reset();
    f.tick();
    CHECK(f.manager.activeLoadLeases() == 1);
    CHECK(second->phase() == ResourcePhase::Unloaded);
    f.runner.tasks.clear();
    CHECK(f.manager.activeLoadLeases() == 0);
    f.tick();
    CHECK(second->phase() == ResourcePhase::Loading);
  }
  SECTION("a promise can retain a result after the resource future is discarded")
  {
    auto promise = std::make_shared<std::promise<std::unique_ptr<TaskResult>>>();
    auto saved = Task{};
    f.manager.process(
      [&](Task task) {
        saved = std::move(task);
        return promise->get_future();
      },
      f.context);
    promise->set_value(saved());
    saved = {};
    first->drop();
    first.reset();
    f.tick();
    CHECK(f.manager.activeLoadLeases() == 1);
    CHECK(second->phase() == ResourcePhase::Unloaded);
    promise.reset();
    CHECK(f.manager.activeLoadLeases() == 0);
    f.tick();
    CHECK(second->phase() == ResourcePhase::Loading);
  }
}

TEST_CASE("Resource admission retains running work after resource retirement")
{
  const auto replace = GENERATE(false, true);
  CAPTURE(replace);
  auto begun = std::promise<void>{};
  auto release = std::promise<void>{};
  auto released = release.get_future().share();
  auto worker = std::jthread{};
  const auto unblock = ReleaseWorker{release};
  auto f = AdmissionFixture{};
  REQUIRE(f.manager.setLoadLimit(1));
  auto first = f.add([&]() -> Result<AdmissionPayload> {
    begun.set_value();
    released.wait();
    return AdmissionPayload{};
  });
  auto second = f.add();
  f.manager.process(
    [&](Task task) {
      auto promise = std::promise<std::unique_ptr<TaskResult>>{};
      auto future = promise.get_future();
      worker =
        std::jthread{[task = std::move(task), promise = std::move(promise)]() mutable {
          promise.set_value(task());
        }};
      return future;
    },
    f.context);
  REQUIRE(
    begun.get_future().wait_for(std::chrono::seconds{2}) == std::future_status::ready);
  if (replace)
  {
    *first =
      AdmissionResource{[]() -> Result<AdmissionPayload> { return AdmissionPayload{}; }};
  }
  else
  {
    first->drop();
    first.reset();
  }
  f.tick();
  CHECK(f.manager.activeLoadLeases() == 1);
  CHECK(second->phase() == ResourcePhase::Unloaded);
  release.set_value();
  worker.join();
  CHECK(f.manager.activeLoadLeases() == 0);
  f.tick();
  CHECK(second->phase() == ResourcePhase::Loading);
}

TEST_CASE("Resource admission retains queued work across resource move assignment")
{
  const auto loaded = GENERATE(false, true);
  CAPTURE(loaded);
  auto f = AdmissionFixture{};
  REQUIRE(f.manager.setLoadLimit(1));
  auto first = f.add();
  auto second = f.add();
  f.tick();
  if (loaded)
  {
    *first = AdmissionResource{AdmissionPayload{}}; // Out-of-band synchronous data.
  }
  else
  {
    *first =
      AdmissionResource{[]() -> Result<AdmissionPayload> { return AdmissionPayload{}; }};
  }
  f.tick();
  CHECK(f.manager.activeLoadLeases() == 1);
  CHECK(second->phase() == ResourcePhase::Unloaded);
  if (loaded)
  {
    CHECK(first->phase() == ResourcePhase::Ready); // Upload not blocked by the cap.
  }
  f.runner.tasks.clear();
  CHECK(f.manager.activeLoadLeases() == 0);
  f.tick();
  CHECK(second->phase() == ResourcePhase::Loading);
}

TEST_CASE("Resource admission handles scheduler failures and invalid results")
{
  const auto fault = GENERATE(0, 1, 2, 3, 4);
  CAPTURE(fault);
  auto f = AdmissionFixture{};
  REQUIRE(f.manager.setLoadLimit(1));
  auto resource = f.add();
  f.manager.process(
    [&](Task) -> std::future<std::unique_ptr<TaskResult>> {
      if (fault == 0)
      {
        throw std::runtime_error{"scheduler rejected work"};
      }
      if (fault == 1)
      {
        throw 42;
      }
      if (fault == 2)
      {
        return {}; // Invalid future.
      }
      auto promise = std::promise<std::unique_ptr<TaskResult>>{};
      auto future = promise.get_future();
      if (fault == 4)
      {
        promise.set_value(nullptr);
      } // Otherwise a broken promise.
      return future;
    },
    f.context);
  f.tick();
  CHECK(resource->phase() == ResourcePhase::Failed);
  CHECK(f.manager.activeLoadLeases() == 0);
  REQUIRE(f.errors.size() == 1);
  CHECK_FALSE(f.errors.front().empty());
  f.tick();
  CHECK(f.errors.size() == 1);
}

TEST_CASE("Resource admission counts work retained by a throwing scheduler")
{
  auto f = AdmissionFixture{};
  REQUIRE(f.manager.setLoadLimit(1));
  auto first = f.add();
  auto second = f.add();
  auto saved = Task{};
  f.manager.process(
    [&](Task task) -> std::future<std::unique_ptr<TaskResult>> {
      saved = std::move(task);
      throw std::runtime_error{"accepted then failed to return a future"};
    },
    f.context);
  REQUIRE(first->phase() == ResourcePhase::Failed);
  CHECK(f.manager.activeLoadLeases() == 1);
  f.tick();
  CHECK(second->phase() == ResourcePhase::Unloaded);
  auto result = std::exchange(saved, {})();
  CHECK(f.manager.activeLoadLeases() == 1);
  result.reset();
  CHECK(f.manager.activeLoadLeases() == 0);
  f.tick();
  CHECK(second->phase() == ResourcePhase::Loading);
}

TEST_CASE("Resource admission releases failed loaders and synchronous retirement")
{
  const auto mode = GENERATE(0, 1, 2, 3);
  CAPTURE(mode);
  auto f = AdmissionFixture{};
  REQUIRE(f.manager.setLoadLimit(1));
  auto first = f.add([&]() -> Result<AdmissionPayload> {
    if (mode == 0)
    {
      return Error{"normal decode failure"};
    }
    if (mode == 1)
    {
      throw std::runtime_error{"decode exception"};
    }
    return AdmissionPayload{};
  });
  auto second = f.add();
  f.tick();
  f.runner.resolveNextPromise();
  f.tick();
  if (mode <= 1)
  {
    CHECK(first->phase() == ResourcePhase::Failed);
    CHECK(f.errors.size() == 1);
  }
  else
  {
    REQUIRE(first->phase() == ResourcePhase::Loaded);
    CHECK(f.manager.activeLoadLeases() == 1);
    if (mode == 2)
    {
      first->dropSync(f.gl);
    }
    else
    {
      first->drop();
    }
  }
  CHECK(f.manager.activeLoadLeases() == 0);
  f.tick();
  CHECK(second->phase() == ResourcePhase::Loading);
}

TEST_CASE("Resource admission remaps continuation during retirement compaction")
{
  auto f = AdmissionFixture{};
  REQUIRE(f.manager.setLoadLimit(1));
  auto drops = std::make_shared<size_t>(0);
  auto retired = std::make_shared<AdmissionResource>(AdmissionPayload{drops, {}});
  retired->uploadSync(f.gl);
  f.manager.addResource(retired);
  auto first = f.add();
  auto second = f.add();
  retired.reset();
  f.tick();
  CHECK(*drops == 1);
  CHECK(f.manager.resources().size() == 2);
  CHECK(f.manager.activeLoadLeases() == 1);
  f.runner.resolveNextPromise();
  f.tick();
  first->uploadSync(f.gl);
  *first =
    AdmissionResource{[]() -> Result<AdmissionPayload> { return AdmissionPayload{}; }};
  f.tick();
  CHECK(second->phase() == ResourcePhase::Loading);
  CHECK(first->phase() == ResourcePhase::Unloaded);
}

TEST_CASE("Resource admission configuration is opt-in and survives limit changes")
{
  auto f = AdmissionFixture{};
  REQUIRE_FALSE(f.manager.setLoadLimit(0));
  CHECK_FALSE(f.manager.loadLimit());
  CHECK_FALSE(f.manager.snapshot().loadAdmissionTracking);
  SECTION("late first enable refuses untracked earlier manager jobs")
  {
    auto first = f.add();
    auto second = f.add();
    f.tick();
    CHECK(f.runner.tasks.size() == 2);
    REQUIRE_FALSE(f.manager.setLoadLimit(1));
    CHECK_FALSE(f.manager.loadLimit());
  }
  SECTION("lowering never evicts existing jobs; disabling retains accounting")
  {
    REQUIRE(f.manager.setLoadLimit(2));
    auto first = f.add();
    auto second = f.add();
    auto third = f.add();
    f.tick();
    CHECK(f.manager.activeLoadLeases() == 2);
    REQUIRE(f.manager.setLoadLimit(1));
    f.tick();
    CHECK(third->phase() == ResourcePhase::Unloaded);
    REQUIRE(f.manager.setLoadLimit(std::nullopt));
    f.tick();
    CHECK(third->phase() == ResourcePhase::Loading);
    CHECK(f.manager.activeLoadLeases() == 3);
    CHECK(f.manager.peakLoadLeases() == 3);
    CHECK(f.manager.snapshot().loadAdmissionTracking);
    REQUIRE(f.manager.setLoadLimit(1));
    auto fourth = f.add();
    f.tick();
    CHECK(fourth->phase() == ResourcePhase::Unloaded);
    while (!f.runner.tasks.empty())
    {
      f.runner.resolveNextPromise();
    }
    for (auto i = 0; i < 4; ++i)
    {
      f.tick();
    }
    CHECK(first->phase() == ResourcePhase::Ready);
    CHECK(second->phase() == ResourcePhase::Ready);
    CHECK(third->phase() == ResourcePhase::Ready);
    CHECK(fourth->phase() == ResourcePhase::Loading);
    CHECK(f.manager.activeLoadLeases() == 1);
  }
}

TEST_CASE("Resource admission allows zero-worker progress and shared registration")
{
  auto f = AdmissionFixture{};
  REQUIRE(f.manager.setLoadLimit(1));
  auto first = f.add();
  auto second = f.add();
  auto third = f.add();
  f.manager.addResource(first);
  for (auto i = 0; i < 12; ++i)
  {
    f.manager.process(
      [](Task task) {
        auto promise = std::promise<std::unique_ptr<TaskResult>>{};
        auto future = promise.get_future();
        promise.set_value(task());
        return future;
      },
      f.context);
    CHECK(f.manager.activeLoadLeases() <= 1);
  }
  CHECK(first->phase() == ResourcePhase::Ready);
  CHECK(second->phase() == ResourcePhase::Ready);
  CHECK(third->phase() == ResourcePhase::Ready);
  CHECK(f.manager.activeLoadLeases() == 0);
}

TEST_CASE("Resource admission ledger outlives its manager for queued result disposal")
{
  auto runner = MockTaskRunner{};
  auto gl = TestGl{};
  auto context = ProcessContext{gl, [](const auto&, const auto&) {}};
  auto destroyed = std::make_shared<size_t>(0);
  struct Probe
  {
    std::shared_ptr<size_t> count;
    ~Probe() { ++*count; }
  };
  auto resource = std::make_shared<AdmissionResource>([&]() -> Result<AdmissionPayload> {
    auto probe = std::make_shared<Probe>(destroyed);
    return AdmissionPayload{{}, std::move(probe)};
  });
  {
    auto manager = ResourceManager{};
    REQUIRE(manager.setLoadLimit(1));
    manager.addResource(resource);
    manager.process([&](auto task) { return runner.run(std::move(task)); }, context);
    CHECK(manager.activeLoadLeases() == 1);
    resource.reset();
  }
  REQUIRE(runner.tasks.size() == 1);
  runner.resolveNextPromise(); // No resource/future/manager remains to own the result.
  CHECK(*destroyed == 1);
}

} // namespace tb::gl

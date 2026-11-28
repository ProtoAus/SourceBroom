/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <QApplication>
#include <QPushButton>
#include <QScopeGuard>
#include <QTest>
#include <QThread>
#include <QTimer>

#include "base/PreferenceManager.h"
#include "fs/TestEnvironment.h"
#include "gl/Material.h"
#include "gl/MaterialManager.h"
#include "gl/ResourceManager.h"
#include "mdl/EnvironmentConfig.h"
#include "mdl/GameConfig.h"
#include "mdl/GameInfo.h"
#include "mdl/Map.h"
#include "mdl/MapFormat.h"
#include "mdl/Map_Assets.h"
#include "mdl/VmfScene.h"
#include "mdl/WorldNode.h"
#include "ui/MapDocument.h"
#include "ui/SourceLoadProgress.h"

#include "kd/result.h"
#include "kd/task_manager.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <fstream>
#include <iostream>
#include <iterator>
#include <thread>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

namespace tb::ui
{
using namespace std::chrono_literals;
namespace
{
auto sourceGame(const char* name)
{
  auto config = mdl::GameConfig{};
  config.name = name;
  config.fileSystemConfig.packageFormat.format = "vpk";
  config.materialConfig.root = "materials";
  config.materialConfig.extensions = {".vmt"};
  return mdl::makeGameInfo(std::move(config));
}
std::string bytes(const std::filesystem::path& path)
{
  auto stream = std::ifstream{path, std::ios::binary};
  REQUIRE(stream.is_open());
  return {std::istreambuf_iterator<char>{stream}, {}};
}
} // namespace

TEST_CASE("SourceLoadProgress pumps UI while work runs elsewhere and joins")
{
  auto progress = SourceLoadProgress{};
  auto context = progress.context();
  auto beats = std::atomic_int{0};
  auto exited = std::atomic_bool{false};
  auto timedOut = false;
  auto workerId = std::thread::id{};
  auto timer = QTimer{};
  QObject::connect(&timer, &QTimer::timeout, &progress, [&] { ++beats; });
  timer.start(1);
  context.perform("responsive control", [&] {
    workerId = std::this_thread::get_id();
    const auto deadline = std::chrono::steady_clock::now() + 3s;
    while (beats.load() < 3 && std::chrono::steady_clock::now() < deadline)
    {
      std::this_thread::sleep_for(1ms);
    }
    timedOut = beats.load() < 3;
    exited = true;
  });
  timer.stop();
  CHECK(exited.load());
  CHECK_FALSE(timedOut);
  CHECK(beats.load() >= 3);
  CHECK(workerId != std::this_thread::get_id());
  CHECK(progress.isVisible());
  CHECK_FALSE(progress.cancelled());
  progress.finish();
  CHECK_FALSE(progress.isVisible());
}

TEST_CASE("SourceLoadProgress cancellation controls stop and join without hiding early")
{
  const auto mode = GENERATE(0, 1, 2, 3);
  CAPTURE(mode);
  auto progress = SourceLoadProgress{};
  auto context = progress.context();
  auto entered = std::atomic_bool{false};
  auto exited = std::atomic_bool{false};
  auto visibleWhileCancelling = false;
  auto timer = QTimer{};
  QObject::connect(&timer, &QTimer::timeout, &progress, [&] {
    if (!entered.load())
    {
      return;
    }
    timer.stop();
    if (mode == 0)
    {
      progress.cancelLoading();
    }
    if (mode == 1)
    {
      progress.reject();
    }
    if (mode == 2)
    {
      QTest::keyClick(&progress, Qt::Key_Escape);
    }
    if (mode == 3)
    {
      progress.close();
    }
    visibleWhileCancelling = progress.isVisible();
  });
  timer.start(1);
  CHECK_THROWS_AS(
    context.perform(
      "cancel control",
      [&] {
        entered = true;
        const auto deadline = std::chrono::steady_clock::now() + 3s;
        while (!context.stopToken.stop_requested()
               && std::chrono::steady_clock::now() < deadline)
        {
          std::this_thread::sleep_for(1ms);
        }
        exited = true;
      }),
    mdl::MapLoadCancelled);
  CHECK(entered.load());
  CHECK(exited.load());
  CHECK(progress.cancelled());
  CHECK(visibleWhileCancelling);
  REQUIRE(progress.findChild<QPushButton*>());
  CHECK_FALSE(progress.findChild<QPushButton*>()->isEnabled());
  progress.finish();
}

TEST_CASE("SourceLoadProgress worker failure is rethrown on the caller after joining")
{
  auto progress = SourceLoadProgress{};
  auto exited = std::atomic_bool{false};
  CHECK_THROWS_AS(
    progress.context().perform(
      "failure control",
      [&] {
        exited = true;
        throw std::runtime_error{"worker probe"};
      }),
    mdl::MapLoadWorkError);
  CHECK(exited.load());
  CHECK_FALSE(progress.cancelled());
  progress.finish();
}

TEST_CASE("SourceLoadProgress rejects non-UI callers before accessing widgets")
{
  auto progress = SourceLoadProgress{};
  auto error = std::exception_ptr{};
  auto worker = std::jthread{[&] {
    try
    {
      progress.context().perform("wrong-thread control", [] {});
    }
    catch (...)
    {
      error = std::current_exception();
    }
  }};
  worker.join();
  REQUIRE(error);
  CHECK_THROWS_AS(std::rethrow_exception(error), mdl::MapLoadWorkError);
  CHECK_FALSE(progress.isVisible());
  progress.finish();
}

TEST_CASE("Source progress cancelled candidate preserves existing document and resources")
{
  auto env = fs::TestEnvironment{};
  env.createFile(
    "gameinfo.txt", "GameInfo { FileSystem { SearchPaths { game |gameinfo_path|. } } }");
  env.createDirectory("materials");
  for (auto i = 0; i < 32; ++i)
  {
    env.createFile(
      "materials/wall" + std::to_string(i) + ".vmt",
      "UnlitGeneric { $basetexture wall }");
  }
  const auto oldBytes = std::string{"world { id 1 classname worldspawn message old }\n"};
  const auto newBytes = std::string{
    "world { id 1 classname worldspawn message new }\nunknown { raw keep }\n"};
  for (const auto& [name, content] : std::vector<std::pair<std::string, std::string>>{
         {"old.vmf", oldBytes}, {"new.vmf", newBytes}})
  {
    auto stream = std::ofstream{env.dir() / name, std::ios::binary};
    stream << content;
    REQUIRE(stream);
  }
  auto game = sourceGame("Source progress transaction control");
  const auto previousPath = pref(game.gamePathPreference);
  auto restore = qScopeGuard([&] { setPref(game.gamePathPreference, previousPath); });
  setPref(game.gamePathPreference, env.dir());
  auto environment = mdl::EnvironmentConfig{};
  auto tasks = kdl::task_manager{2};
  auto resources = gl::ResourceManager{};
  auto document = MapDocument{tasks, resources};
  REQUIRE(document
            .load(
              environment,
              game,
              mdl::MapFormat::SourceVMF,
              vm::bbox3d{65536},
              env.dir() / "old.vmf")
            .is_success());
  auto* originalMap = &document.map();
  const auto registered = resources.resources().size();
  REQUIRE(registered == 32);

  auto progress = SourceLoadProgress{};
  auto context = progress.context();
  auto ready = std::atomic_bool{false};
  auto sawPrivateCatalogue = false;
  const auto executor = context.execute;
  context.execute = [&](const auto label, const auto& work) {
    executor(label, [&] {
      work();
      if (label == "Building material catalogue")
      {
        ready = true;
        const auto deadline = std::chrono::steady_clock::now() + 3s;
        while (!context.stopToken.stop_requested()
               && std::chrono::steady_clock::now() < deadline)
        {
          std::this_thread::sleep_for(1ms);
        }
      }
    });
  };
  auto cancel = QTimer{};
  QObject::connect(&cancel, &QTimer::timeout, &progress, [&] {
    if (ready.load())
    {
      sawPrivateCatalogue = resources.resources().size() == registered;
      progress.cancelLoading();
      cancel.stop();
    }
  });
  cancel.start(1);
  const auto loaded = document.load(
    environment,
    game,
    mdl::MapFormat::SourceVMF,
    vm::bbox3d{65536},
    env.dir() / "new.vmf",
    false,
    context);
  progress.finish();
  REQUIRE(loaded.is_error());
  CHECK(std::get<Error>(loaded.error()).msg == mdl::MapLoadCancelledMessage);
  CHECK(sawPrivateCatalogue);
  CHECK(&document.map() == originalMap);
  CHECK(document.map().path() == env.dir() / "old.vmf");
  CHECK(document.map().vmfScene()->serialize(document.map().worldNode()) == oldBytes);
  CHECK(resources.resources().size() == registered);
  CHECK(env.loadFile("new.vmf") == newBytes);

  auto success = SourceLoadProgress{};
  REQUIRE(document
            .load(
              environment,
              game,
              mdl::MapFormat::SourceVMF,
              vm::bbox3d{65536},
              env.dir() / "new.vmf",
              false,
              success.context())
            .is_success());
  success.finish();
  CHECK(document.map().vmfScene()->serialize(document.map().worldNode()) == newBytes);
  success
    .cancelLoading(); // A retired progress object's token cannot poison future refreshes.
  env.createFile("materials/new.vmt", "UnlitGeneric { $basetexture new }");
  mdl::reloadMaterialCollections(document.map());
  CHECK(document.map().materialManager().materials().size() == 33);
}

TEST_CASE("Source load progress installed-content profiling opt-in", "[.][profiling]")
{
  const auto* gamePath = std::getenv("SOURCEBROOM_PROFILE_GAME");
  const auto* vmfPath = std::getenv("SOURCEBROOM_PROFILE_VMF");
  if (!gamePath || !vmfPath)
  {
    SUCCEED("Opt-in game and VMF paths absent");
    return;
  }
  const auto path = std::filesystem::path{vmfPath};
  const auto original = bytes(path);
  auto game = sourceGame("Source progress installed-content profile");
  const auto previousPath = pref(game.gamePathPreference);
  auto restore = qScopeGuard([&] { setPref(game.gamePathPreference, previousPath); });
  setPref(game.gamePathPreference, std::filesystem::path{gamePath});
  auto environment = mdl::EnvironmentConfig{};
  auto tasks = kdl::task_manager{2};
  auto resources = gl::ResourceManager{};
  auto document = MapDocument{tasks, resources};
  auto progress = SourceLoadProgress{};
  auto beats = size_t{0};
  const auto start = std::chrono::steady_clock::now();
  auto previous = start;
  auto largestGap = 0.0;
  auto cancelStarted = start;
  const auto cancelRequested = std::getenv("SOURCEBROOM_PROFILE_CANCEL") != nullptr;
  auto cancelSent = false;
  QObject::connect(
    &progress, &SourceLoadProgress::stageStarted, &progress, [&](const auto&) {
      if (cancelRequested && !cancelSent)
      {
        cancelSent = true;
        QTimer::singleShot(50, &progress, [&] {
          cancelStarted = std::chrono::steady_clock::now();
          progress.cancelLoading();
        });
      }
    });
  auto timer = QTimer{};
  QObject::connect(&timer, &QTimer::timeout, &progress, [&] {
    const auto now = std::chrono::steady_clock::now();
    largestGap = std::max(
      largestGap, std::chrono::duration<double, std::milli>(now - previous).count());
    previous = now;
    ++beats;
  });
  timer.start(5);
  const auto result = document.load(
    environment,
    game,
    mdl::MapFormat::SourceVMF,
    vm::bbox3d{-mdl::VmfScene::PreviewWorldExtent, mdl::VmfScene::PreviewWorldExtent},
    path,
    false,
    progress.context());
  const auto end = std::chrono::steady_clock::now();
  // Include the final main-thread tail even when no later timer event fires.
  largestGap = std::max(
    largestGap, std::chrono::duration<double, std::milli>(end - previous).count());
  timer.stop();
  progress.finish();
  auto signature = uint64_t{14695981039346656037ULL};
  auto count = size_t{0};
  if (cancelRequested)
  {
    REQUIRE(result.is_error());
    CHECK(std::get<Error>(result.error()).msg == mdl::MapLoadCancelledMessage);
    CHECK(resources.resources().empty());
  }
  else
  {
    REQUIRE(result.is_success());
    CHECK(document.map().vmfScene()->serialize(document.map().worldNode()) == original);
    auto names = std::vector<std::string>{};
    for (const auto* material : document.map().materialManager().materials())
    {
      names.push_back(material->name());
    }
    std::ranges::sort(names);
    count = names.size();
    REQUIRE(count > 1000);
    for (const auto& name : names)
    {
      for (const auto c : name)
      {
        signature = (signature ^ static_cast<unsigned char>(c)) * 1099511628211ULL;
      }
      signature *= 1099511628211ULL;
    }
  }
  CHECK(beats > 0);
  CHECK(bytes(path) == original);
  std::cout << "ASYNC_SOURCE load_ms="
            << std::chrono::duration<double, std::milli>(end - start).count()
            << " ui_beats=" << beats << " max_ui_gap_ms=" << largestGap
            << " materials=" << count << " names_fnv64=" << signature
            << " cancelled=" << cancelRequested << " cancel_return_ms="
            << (cancelRequested
                  ? std::chrono::duration<double, std::milli>(end - cancelStarted).count()
                  : 0.0)
            << " input_unchanged=1\n";
}
} // namespace tb::ui

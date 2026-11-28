/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "base/Logger.h"
#include "fs/TestEnvironment.h"
#include "gl/Material.h"
#include "gl/MaterialManager.h"
#include "gl/Resource.h"
#include "gl/ResourceManager.h"
#include "gl/Texture.h"
#include "mdl/EnvironmentConfig.h"
#include "mdl/GameConfig.h"
#include "mdl/GameFileSystem.h"
#include "mdl/GameInfo.h"
#include "mdl/LoadMaterialCollections.h"
#include "mdl/Map.h"
#include "mdl/MapFormat.h"
#include "mdl/MapLoadContext.h"
#include "mdl/Map_Assets.h"
#include "mdl/VmfScene.h"
#include "mdl/WorldNode.h"

#include "kd/result.h"
#include "kd/task_manager.h"

#include <exception>
#include <fstream>
#include <limits>
#include <stop_token>
#include <thread>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

namespace tb::mdl
{
TEST_CASE("MapLoadContext execution, errors and cancellation")
{
  auto source = std::stop_source{};
  auto context = MapLoadContext{source.get_token(), {}};
  auto ran = false;
  SECTION("default inline work")
  {
    context.perform("control", [&] { ran = true; });
    CHECK(ran);
  }
  SECTION("cancel before work")
  {
    source.request_stop();
    CHECK_THROWS_AS(context.perform("control", [&] { ran = true; }), MapLoadCancelled);
    CHECK_FALSE(ran);
  }
  SECTION("cancel during work")
  {
    CHECK_THROWS_AS(
      context.perform(
        "control",
        [&] {
          ran = true;
          source.request_stop();
        }),
      MapLoadCancelled);
    CHECK(ran);
  }
  SECTION("worker failure is not native geometry refusal")
  {
    CHECK_THROWS_AS(
      context.perform("control", [] { throw std::runtime_error{"probe"}; }),
      MapLoadWorkError);
  }
  SECTION("unknown worker failure is contained")
  {
    CHECK_THROWS_AS(context.perform("control", [] { throw 17; }), MapLoadWorkError);
  }
  SECTION("executor must actually perform the work")
  {
    context.execute = [](auto, const auto&) {};
    CHECK_THROWS_AS(context.perform("control", [&] { ran = true; }), MapLoadWorkError);
    CHECK_FALSE(ran);
  }
  SECTION("executor must invoke exactly once")
  {
    context.execute = [](auto, const auto& work) {
      work();
      work();
    };
    CHECK_THROWS_AS(context.perform("control", [&] { ran = true; }), MapLoadWorkError);
  }
}

TEST_CASE("Source Map constructor stages resources, cancellation and reload lifetime")
{
  auto env = fs::TestEnvironment{};
  env.createDirectory("materials");
  env.createDirectory("models");
  env.createFile("models/probe.mdl", "deliberately not decoded while loading the map");
  env.createFile("defs.fgd", R"(@PointClass studio("models/probe.mdl") = probe [])");
  env.createFile(
    "gameinfo.txt", "GameInfo { FileSystem { SearchPaths { game |gameinfo_path|. } } }");
  const auto original =
    std::string{R"(world { "id" "1" "classname" "worldspawn" "_tb_def" "external:)"}
    + (env.dir() / "defs.fgd").generic_string() + R"(" }
entity { "id" "2" "classname" "probe" "origin" "0 0 0" }
unknown { "payload" "preserve me" }
)";
  {
    auto stream = std::ofstream{env.dir() / "map.vmf", std::ios::binary};
    stream << original;
    REQUIRE(stream);
  }
  for (auto i = 0; i < 64; ++i)
  {
    env.createFile(
      "materials/wall" + std::to_string(i) + ".vmt",
      "UnlitGeneric { $basetexture wall }");
  }
  auto config = GameConfig{};
  config.name = "Source background constructor control";
  config.fileSystemConfig.packageFormat.format = "vpk";
  config.materialConfig.root = "materials";
  config.materialConfig.extensions = {".vmt"};
  auto gameInfo = makeGameInfo(std::move(config));
  auto environment = EnvironmentConfig{};
  auto tasks = kdl::task_manager{2};
  auto resources = gl::ResourceManager{};
  auto logger = NullLogger{};
  auto stop = std::stop_source{};
  auto context = MapLoadContext{stop.get_token(), {}};
  const auto load = [&] {
    return Map::loadMap(
      environment,
      gameInfo,
      env.dir(),
      MapFormat::SourceVMF,
      vm::bbox3d{65536},
      env.dir() / "map.vmf",
      tasks,
      resources,
      logger,
      false,
      context);
  };
  SECTION("background jobs keep models and textures private until successful publication")
  {
    auto labels = std::vector<std::string>{};
    const auto caller = std::this_thread::get_id();
    context.execute = [&](auto label, const auto& work) {
      CHECK(resources.resources().empty());
      auto workerId = std::thread::id{};
      auto error = std::exception_ptr{};
      auto worker = std::jthread{[&] {
        workerId = std::this_thread::get_id();
        try
        {
          work();
        }
        catch (...)
        {
          error = std::current_exception();
        }
      }};
      worker.join();
      CHECK(workerId != caller);
      CHECK(resources.resources().empty());
      labels.emplace_back(label);
      if (error)
      {
        std::rethrow_exception(error);
      }
    };
    auto result = load();
    REQUIRE(result.is_success());
    auto map = std::move(result) | kdl::value();
    CHECK(
      labels
      == std::vector<std::string>{
        "Reading native VMF",
        "Indexing game content",
        "Loading entity definitions",
        "Building material catalogue",
        "Binding face materials",
        "Preparing editor scene"});
    REQUIRE(map->materialManager().materials().size() == 64);
    // Includes a staged model resource, not only catalogue texture placeholders.
    CHECK(resources.resources().size() > 64);
    for (const auto* material : map->materialManager().materials())
    {
      CHECK(
        std::holds_alternative<gl::ResourceUnloaded<gl::Texture>>(
          material->textureResource().state()));
    }
    CHECK(map->vmfScene()->serialize(map->worldNode()) == original);
    // Neither the executor nor its old stop source may govern a published map.
    context.execute = [](auto, const auto&) { FAIL("Constructor executor retained"); };
    stop.request_stop();
    env.createFile("materials/new.vmt", "UnlitGeneric { $basetexture new }");
    reloadMaterialCollections(*map);
    CHECK(map->materialManager().materials().size() == 65);
    CHECK(map->vmfScene()->serialize(map->worldNode()) == original);
  }
  SECTION("cancellation before publication never registers partial resources")
  {
    const auto phase = GENERATE(0, 1, 2, 3, 4, 5);
    const auto after = GENERATE(false, true);
    CAPTURE(phase, after);
    auto calls = 0;
    context.execute = [&](auto, const auto& work) {
      const auto current = calls++;
      if (phase == current && !after)
      {
        stop.request_stop();
      }
      work();
      CHECK(resources.resources().empty());
      if (phase == current && after)
      {
        stop.request_stop();
      }
    };
    const auto result = load();
    REQUIRE(result.is_error());
    CHECK(std::get<Error>(result.error()).msg == MapLoadCancelledMessage);
    CHECK(resources.resources().empty());
    CHECK(calls == phase + 1);
  }
  SECTION("catalogue cancellation is polled between material registrations")
  {
    auto fs = GameFileSystem{};
    REQUIRE(fs.initializeSource(env.dir(), logger).is_success());
    auto created = 0;
    const auto result = loadMaterialCollections(
      fs,
      gameInfo.gameConfig.materialConfig,
      [&](gl::ResourceLoader<gl::Texture> loader) {
        ++created;
        if (created == 4)
        {
          stop.request_stop();
        }
        return std::make_shared<gl::TextureResource>(std::move(loader));
      },
      tasks,
      logger,
      stop.get_token());
    REQUIRE(result.is_error());
    CHECK(std::get<Error>(result.error()).msg.find("cancelled") != std::string::npos);
    CHECK(created == 4);
    CHECK(resources.resources().empty());
  }
  SECTION("worker errors are returned without offering geometry repair/preview")
  {
    const auto failedStage = GENERATE(
      "Reading native VMF",
      "Indexing game content",
      "Loading entity definitions",
      "Building material catalogue",
      "Binding face materials",
      "Preparing editor scene");
    context.execute = [&](auto label, const auto& work) {
      work();
      if (label == failedStage)
      {
        throw std::runtime_error{"worker probe"};
      }
    };
    const auto result = load();
    REQUIRE(result.is_error());
    const auto message = std::get<Error>(result.error()).msg;
    CHECK(message.starts_with("Source content loading failed"));
    CHECK(message.find("worker probe") != std::string::npos);
    CHECK_FALSE(message.starts_with("Native VMF load refused"));
    CHECK(resources.resources().empty());
  }
  CHECK(env.loadFile("map.vmf") == original);
}
TEST_CASE("Native lexical and scene cancellation stays typed and preserves bytes")
{
  auto stop = std::stop_source{};
  stop.request_stop();
  const auto source = GENERATE(
    std::string{"world { id 1 classname worldspawn }"},
    std::string{"world {"},
    std::string{"world { long \""} + std::string(65536, 'x'));
  const auto original = source;
  CHECK_THROWS_AS(
    VmfDocument::parse(source, std::numeric_limits<size_t>::max(), stop.get_token()),
    MapLoadCancelled);
  CHECK_THROWS_AS(
    VmfScene::read(source, vm::bbox3d{65536}, {}, stop.get_token()), MapLoadCancelled);
  CHECK_THROWS_AS(
    VmfScene::readReadOnlyPreview(source, vm::bbox3d{65536}, {}, stop.get_token()),
    MapLoadCancelled);
  CHECK(source == original);
  CHECK(VmfDocument::parse("world { id 1 classname worldspawn }").entries().size() == 3);
}

TEST_CASE(
  "Native background parsing distinguishes refusal, file errors and explicit preview")
{
  auto env = fs::TestEnvironment{};
  env.createFile(
    "bad.vmf", "world { id 1 classname worldspawn } entity { id 1 classname probe }");
  auto config = GameConfig{};
  config.name = "Native background classification control";
  config.fileSystemConfig.packageFormat.format = "vpk";
  auto game = makeGameInfo(std::move(config));
  auto environment = EnvironmentConfig{};
  auto tasks = kdl::task_manager{2};
  auto resources = gl::ResourceManager{};
  auto logger = NullLogger{};
  auto context = MapLoadContext{};
  context.execute = [](auto, const auto& work) {
    auto error = std::exception_ptr{};
    auto worker = std::jthread{[&] {
      try
      {
        work();
      }
      catch (...)
      {
        error = std::current_exception();
      }
    }};
    worker.join();
    if (error)
    {
      std::rethrow_exception(error);
    }
  };
  const auto load = [&](const char* file, const bool preview) {
    return Map::loadMap(
      environment,
      game,
      env.dir(),
      MapFormat::SourceVMF,
      vm::bbox3d{65536},
      env.dir() / file,
      tasks,
      resources,
      logger,
      preview,
      context);
  };
  const auto missing = load("missing.vmf", false);
  REQUIRE(missing.is_error());
  CHECK_FALSE(
    std::get<Error>(missing.error()).msg.starts_with("Native VMF load refused"));
  const auto refused = load("bad.vmf", false);
  REQUIRE(refused.is_error());
  CHECK(std::get<Error>(refused.error()).msg.starts_with("Native VMF load refused"));
  CHECK(resources.resources().empty());
  auto preview = load("bad.vmf", true);
  REQUIRE(preview.is_success());
  auto map = std::move(preview) | kdl::value();
  CHECK(map->isReadOnlyVmfPreview());
  CHECK(map->vmfScene()->serialize(map->worldNode()) == env.loadFile("bad.vmf"));
}
} // namespace tb::mdl

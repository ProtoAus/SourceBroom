/*
 Copyright (C) 2026 Kristian Duske

 This file is part of TrenchBroom.

 TrenchBroom is free software: you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation, either version 3 of the License, or
 (at your option) any later version.

 TrenchBroom is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.

 You should have received a copy of the GNU General Public License
 along with TrenchBroom. If not, see <http://www.gnu.org/licenses/>.
 */

#include "TestEnvironment.h"
#include "base/Logger.h"
#include "fs/DiskFileSystem.h"
#include "gl/CreateResource.h"
#include "mdl/EntityModel.h"
#include "mdl/EntityModelManager.h"
#include "mdl/GameConfig.h"
#include "mdl/GameInfo.h"
#include "mdl/ModelSpecification.h"

#include <algorithm>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_vector.hpp>

namespace tb::mdl
{
namespace
{

// Keeps what would reach the console; debug lines do not in a release build.
struct RecordingLogger : Logger
{
  std::vector<std::pair<LogLevel, std::string>> lines;

  size_t count(const LogLevel level) const
  {
    return size_t(std::ranges::count_if(lines, [&](const auto& line) {
      return line.first == level;
    }));
  }

private:
  void doLog(const LogLevel level, const std::string_view message) override
  {
    lines.emplace_back(level, std::string{message});
  }
};

GameInfo makeTestGameInfo()
{
  return makeGameInfo(GameConfig{
    .name = "Test",
    .path = {},
    .icon = {},
    .fileFormats = {},
    .fileSystemConfig = {},
    .materialConfig = MaterialConfig{"", {}, "palette.lmp", {}, "", {}},
    .entityConfig = {},
    .faceAttribsConfig = {},
    .smartTags = {},
    .softMapBounds = {},
    .compilationTools = {},
  });
}

} // namespace

TEST_CASE("EntityModelManager")
{
  auto logger = NullLogger{};
  auto fileSystem = fs::DiskFileSystem{getFixtureRoot() / "test/mdl/LoadMdlModel"};
  const auto gameInfo = makeTestGameInfo();

  auto manager = EntityModelManager{
    gameInfo,
    fileSystem,
    [](auto resourceLoader) { return gl::createResourceSync(std::move(resourceLoader)); },
    logger};

  SECTION("model")
  {
    SECTION("returns nullptr for an empty path")
    {
      CHECK(manager.model({}) == nullptr);
    }

    SECTION("loads a valid model")
    {
      const auto* model = manager.model("armor.mdl");
      REQUIRE(model != nullptr);
      CHECK(model->data() != nullptr);
    }

    SECTION("returns the same model instance on subsequent calls")
    {
      const auto* model1 = manager.model("armor.mdl");
      const auto* model2 = manager.model("armor.mdl");
      CHECK(model1 == model2);
    }

    SECTION("has no model for a file the content does not have")
    {
      CHECK_FALSE(manager.missing("does_not_exist.mdl"));
      CHECK(manager.model("does_not_exist.mdl") == nullptr);
      CHECK(manager.missing("does_not_exist.mdl"));
      CHECK_FALSE(manager.missing("armor.mdl"));
    }
  }

  SECTION("a model the content lacks is not an error")
  {
    // A game's definitions name editor models and icons an install may not have.
    // Browsing the entity list asks for every one of them.
    auto recorder = RecordingLogger{};
    auto quiet = EntityModelManager{
      gameInfo,
      fileSystem,
      [](auto resourceLoader) {
        return gl::createResourceSync(std::move(resourceLoader));
      },
      recorder};
    CHECK(quiet.model("models/weapons/absent.mdl") == nullptr);
    CHECK(quiet.frame({"models/weapons/absent.mdl", 0, 0}) == nullptr);
    CHECK(quiet.renderer({"editor/absent.vmt", 0, 0}) == nullptr);
    CHECK(recorder.count(LogLevel::Error) == 0);
    CHECK(recorder.count(LogLevel::Warn) == 0);
    CHECK(recorder.count(LogLevel::Info) == 0);

    // A model an entity of the map names itself is worth one line, once.
    quiet.warnMissing("models/weapons/absent.mdl");
    quiet.warnMissing("models/weapons/absent.mdl");
    REQUIRE(recorder.count(LogLevel::Warn) == 1);
    CHECK(recorder.count(LogLevel::Error) == 0);

    // New content may have it: nothing is remembered across clear().
    quiet.clear();
    CHECK_FALSE(quiet.missing("models/weapons/absent.mdl"));
    quiet.warnMissing("models/weapons/absent.mdl");
    CHECK(recorder.count(LogLevel::Warn) == 2);
  }

  SECTION("frame")
  {
    SECTION("returns nullptr for a model that does not exist")
    {
      CHECK(manager.frame({"does_not_exist.mdl", 0, 0}) == nullptr);
    }

    SECTION("returns the frame for a valid model")
    {
      CHECK(manager.frame({"armor.mdl", 0, 0}) != nullptr);
    }

    SECTION("returns nullptr for an invalid frame index")
    {
      CHECK(manager.frame({"armor.mdl", 0, 99}) == nullptr);
    }
  }

  SECTION("renderer")
  {
    const auto spec = ModelSpecification{"armor.mdl", 0, 0};

    SECTION("returns nullptr for a model that does not exist")
    {
      CHECK(manager.renderer(ModelSpecification{"does_not_exist.mdl", 0, 0}) == nullptr);
    }

    SECTION("builds a renderer for a valid model")
    {
      CHECK(manager.renderer(spec) != nullptr);
    }

    SECTION("returns the same renderer instance on subsequent calls")
    {
      auto* renderer1 = manager.renderer(spec);
      auto* renderer2 = manager.renderer(spec);
      CHECK(renderer1 == renderer2);
    }

    SECTION("falls back to skin 0 for an out-of-range skin index")
    {
      // armor.mdl has 3 skins; an out-of-range index is not an error, it just falls
      // back to skin 0 (see EntityModelData::buildRenderer).
      CHECK(manager.renderer(ModelSpecification{"armor.mdl", 99, 0}) != nullptr);
    }

    SECTION("returns nullptr for an invalid frame index and caches the failure")
    {
      // armor.mdl has only 1 frame.
      const auto badSpec = ModelSpecification{"armor.mdl", 0, 99};
      CHECK(manager.renderer(badSpec) == nullptr);

      // second call takes the cached-mismatch path instead of trying to build again
      CHECK(manager.renderer(badSpec) == nullptr);
    }
  }

  SECTION("non-Source models ignore body without changing frame or skin controls")
  {
    const auto spec = ModelSpecification{"armor.mdl", 1, 0, 0};
    const auto bodySpec = ModelSpecification{"armor.mdl", 1, 0, 3};
    REQUIRE(manager.frame(spec) != nullptr);
    CHECK(manager.frame(bodySpec) == manager.frame(spec));
    REQUIRE(manager.renderer(spec) != nullptr);
    CHECK(manager.renderer(bodySpec) == manager.renderer(spec));
    CHECK(manager.frame({"armor.mdl", 1, 99, 3}) == nullptr);
    CHECK(manager.renderer({"armor.mdl", 1, 99, 3}) == nullptr);
  }

  SECTION("clear allows a model to be reloaded")
  {
    const auto* modelBeforeClear = manager.model("armor.mdl");
    REQUIRE(modelBeforeClear != nullptr);
    REQUIRE(modelBeforeClear->data() != nullptr);

    const auto revisionBeforeClear = manager.revision();
    manager.clear();
    // Renderers and models handed out before are gone; borrowers compare revisions.
    CHECK(manager.revision() != revisionBeforeClear);

    const auto* modelAfterClear = manager.model("armor.mdl");
    CHECK(modelAfterClear != nullptr);
    CHECK(modelAfterClear->data() != nullptr);
    CHECK(manager.revision() != revisionBeforeClear);
  }

  SECTION("findEntityModelsByTextureResourceId")
  {
    const auto* model = manager.model("armor.mdl");
    REQUIRE(model != nullptr);
    const auto id = model->dataResource().id();

    CHECK_THAT(
      manager.findEntityModelsByTextureResourceId({id}),
      Catch::Matchers::Equals(std::vector<const EntityModel*>{model}));
    CHECK(manager.findEntityModelsByTextureResourceId({}).empty());
  }
}

} // namespace tb::mdl

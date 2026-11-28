/*
 Copyright (C) 2024 Kristian Duske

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
#include "fs/File.h"
#include "fs/LazyDiskFileSystem.h"
#include "fs/TestEnvironment.h"
#include "fs/TestUtils.h"
#include "fs/VirtualFileSystem.h"
#include "fs/VpkFileSystem.h"
#include "fs/WadFileSystem.h"
#include "gl/Material.h"
#include "gl/MaterialCollection.h"
#include "gl/Resource.h"
#include "gl/Texture.h"
#include "mdl/CatchConfig.h"
#include "mdl/GameConfig.h"
#include "mdl/LoadMaterialCollections.h"
#include "mdl/TestUtils.h"

#include "kd/ranges/to.h"
#include "kd/reflection_impl.h"
#include "kd/task_manager.h"

#include <cstdint>
#include <cstring>
#include <memory>
#include <ranges>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers.hpp>

namespace tb::mdl
{

namespace
{

struct MaterialInfo
{
  std::string name;
  size_t width;
  size_t height;

  kdl_reflect_inline(MaterialInfo, name, width, height);
};

struct MaterialCollectionInfo
{
  std::filesystem::path path;
  std::vector<std::optional<MaterialInfo>> materials;

  kdl_reflect_inline(MaterialCollectionInfo, path, materials);
};

MaterialCollectionInfo makeMaterialCollectionInfo(
  const gl::MaterialCollection& materialCollection)
{
  const auto toMaterialInfo = [](const auto& material) -> std::optional<MaterialInfo> {
    if (const auto* texture = material.texture())
    {
      return MaterialInfo{
        material.name(),
        material.texture()->width(),
        material.texture()->height(),
      };
    }
    return std::nullopt;
  };

  return MaterialCollectionInfo{
    materialCollection.path(),
    materialCollection.materials() | std::views::transform(toMaterialInfo)
      | kdl::ranges::to<std::vector>()};
}

class MaterialCollectionsMatcher
  : public Catch::Matchers::MatcherBase<Result<std::vector<gl::MaterialCollection>>>
{
private:
  std::vector<MaterialCollectionInfo> m_expected;

public:
  explicit MaterialCollectionsMatcher(std::vector<MaterialCollectionInfo> expected)
    : m_expected{std::move(expected)}
  {
  }

  bool match(const Result<std::vector<gl::MaterialCollection>>& result) const override
  {
    return result | kdl::transform([&](const auto& materialCollections) {
             return std::ranges::equal(
               materialCollections | std::views::transform(makeMaterialCollectionInfo),
               m_expected);
           })
           | kdl::transform_error([](auto) { return false; }) | kdl::value();
  }

  std::string describe() const override
  {
    auto str = std::stringstream{};
    str << "\nmatches\n" << kdl::make_streamable(m_expected);
    return str.str();
  }
};

auto MatchesMaterialCollections(std::vector<MaterialCollectionInfo> expected)
{
  return MaterialCollectionsMatcher{std::move(expected)};
}

auto createResource(gl::ResourceLoader<gl::Texture> resourceLoader)
{
  auto resource = std::make_shared<gl::TextureResource>(std::move(resourceLoader));
  resource->loadSync();
  return resource;
}

} // namespace

TEST_CASE("LoadMaterialCollections")
{
  SECTION("loadMaterial")
  {
    auto fs = fs::VirtualFileSystem{};
    auto logger = NullLogger{};

    const auto fixtureRoot = getFixtureRoot();

    auto taskManager = kdl::task_manager{};

    const auto testDir = fixtureRoot / "test/io/LoadMaterial/files";
    fs.mount("", std::make_unique<fs::DiskFileSystem>(testDir));

    const auto materialConfig = mdl::MaterialConfig{
      "textures",
      {".png", ".jpg"},
      "",
      std::nullopt,
      "scripts",
      {},
    };

    CHECK(
      loadMaterial(fs, materialConfig, "material.jpg", createResource, {}, std::nullopt));

    SECTION("find alternative file extensions")
    {
      CHECK(loadMaterial(
        fs, materialConfig, "material.png", createResource, {}, std::nullopt));
    }

    SECTION(
      "a `{`-prefixed name on a MIP texture extension eagerly sets "
      "Material::effectiveAlphaFunc, without resolving the texture resource")
    {
      const auto mipMaterialConfig = mdl::MaterialConfig{
        "textures",
        {".D"},
        "",
        std::nullopt,
        "scripts",
        {},
      };

      auto lazyCreateResource = [](gl::ResourceLoader<gl::Texture> resourceLoader) {
        return std::make_shared<gl::TextureResource>(std::move(resourceLoader));
      };

      const auto material = loadMaterial(
                              fs,
                              mipMaterialConfig,
                              "textures/{fence.D",
                              lazyCreateResource,
                              {},
                              std::nullopt)
                            | kdl::value();

      // the resource must still be unresolved, or the check below could also be
      // satisfied by Material::effectiveAlphaFunc()'s ImageAlphaDomain fallback
      CHECK(material.textureResource().get() == nullptr);
      CHECK(
        material.effectiveAlphaFunc()
        == gl::MaterialAlphaFunc{gl::MaterialAlphaFunc::Compare::GreaterEqual, 0.5f});
    }

    SECTION("a `{`-prefixed name on a non-MIP texture extension is not masked")
    {
      auto lazyCreateResource = [](gl::ResourceLoader<gl::Texture> resourceLoader) {
        return std::make_shared<gl::TextureResource>(std::move(resourceLoader));
      };

      const auto material = loadMaterial(
                              fs,
                              materialConfig,
                              "textures/{material.jpg",
                              lazyCreateResource,
                              {},
                              std::nullopt)
                            | kdl::value();

      CHECK(!material.effectiveAlphaFunc());
    }

    SECTION("a Quake 3 shader stage's alphaFunc sets Material::effectiveAlphaFunc")
    {
      auto shader = Quake3Shader{};
      shader.shaderPath = "material";
      shader.editorImage = "material";
      shader.addStage().alphaFunc =
        gl::MaterialAlphaFunc{gl::MaterialAlphaFunc::Compare::Greater, 0.0f};

      const auto material =
        loadMaterial(
          fs, materialConfig, "material", createResource, {shader}, std::nullopt)
        | kdl::value();
      CHECK(
        material.effectiveAlphaFunc()
        == gl::MaterialAlphaFunc{gl::MaterialAlphaFunc::Compare::Greater, 0.0f});
    }

    SECTION("a Quake 3 shader's qer_alphaFunc alone sets Material::effectiveAlphaFunc")
    {
      auto shader = Quake3Shader{};
      shader.shaderPath = "material";
      shader.editorImage = "material";
      shader.qerAlphaFunc =
        gl::MaterialAlphaFunc{gl::MaterialAlphaFunc::Compare::GreaterEqual, 0.25f};

      const auto material =
        loadMaterial(
          fs, materialConfig, "material", createResource, {shader}, std::nullopt)
        | kdl::value();
      CHECK(
        material.effectiveAlphaFunc()
        == gl::MaterialAlphaFunc{gl::MaterialAlphaFunc::Compare::GreaterEqual, 0.25f});
    }

    SECTION("a stage's alphaFunc wins over the shader's qer_alphaFunc")
    {
      auto shader = Quake3Shader{};
      shader.shaderPath = "material";
      shader.editorImage = "material";
      shader.qerAlphaFunc =
        gl::MaterialAlphaFunc{gl::MaterialAlphaFunc::Compare::GreaterEqual, 0.25f};
      shader.addStage().alphaFunc =
        gl::MaterialAlphaFunc{gl::MaterialAlphaFunc::Compare::Less, 0.5f};

      const auto material =
        loadMaterial(
          fs, materialConfig, "material", createResource, {shader}, std::nullopt)
        | kdl::value();
      CHECK(
        material.effectiveAlphaFunc()
        == gl::MaterialAlphaFunc{gl::MaterialAlphaFunc::Compare::Less, 0.5f});
    }
  }

  SECTION("loadMaterialCollections")
  {
    auto fs = fs::VirtualFileSystem{};
    auto logger = NullLogger{};

    const auto fixtureRoot = getFixtureRoot();

    auto taskManager = kdl::task_manager{};

    SECTION("WAD file")
    {
      const auto wadPath =
        fixtureRoot / "test/mdl/LoadMaterialCollections/wads/cr8_czg.wad";
      fs.mount(
        "", std::make_unique<fs::DiskFileSystem>(fixtureRoot)); // to find the palette
      fs.mount("textures", fs::openFS<fs::WadFileSystem>(wadPath));

      const auto materialConfig = mdl::MaterialConfig{
        "textures",
        {".D"},
        "test/mdl/LoadMaterialCollections/palette.lmp",
        "wad",
        "",
        {},
      };

      CHECK_THAT(
        loadMaterialCollections(fs, materialConfig, createResource, taskManager, logger),
        MatchesMaterialCollections({
          {
            "cr8_czg.wad",
            {
              MaterialInfo{"blowjob_machine", 128, 128},
              MaterialInfo{"bongs2", 128, 128},
              MaterialInfo{"can-o-jam", 64, 64},
              MaterialInfo{"cap4can-o-jam", 64, 64},
              MaterialInfo{"coffin1", 128, 128},
              MaterialInfo{"coffin2", 128, 128},
              MaterialInfo{"cr8_czg_1", 64, 64},
              MaterialInfo{"cr8_czg_2", 64, 64},
              MaterialInfo{"cr8_czg_3", 64, 128},
              MaterialInfo{"cr8_czg_4", 64, 128},
              MaterialInfo{"cr8_czg_5", 64, 128},
              MaterialInfo{"crackpipes", 128, 128},
              MaterialInfo{"czg_backhole", 128, 128},
              MaterialInfo{"czg_fronthole", 128, 128},
              MaterialInfo{"dex_5", 128, 128},
              MaterialInfo{"eat_me", 64, 64},
              MaterialInfo{"for_sux-m-ass", 64, 64},
              MaterialInfo{"lasthopeofhuman", 128, 128},
              MaterialInfo{"polished_turd", 64, 64},
              MaterialInfo{"speedM_1", 128, 128},
              MaterialInfo{"u_get_this", 64, 64},
            },
          },
        }));

      SECTION("Multiple WAD files with name conflicts")
      {
        const auto additionalWadPath =
          fixtureRoot / "test/mdl/LoadMaterialCollections/wads/cr8_a_excerpt.wad";
        fs.mount("textures", fs::openFS<fs::WadFileSystem>(additionalWadPath));

        // Overriding is determined by load order: Wads that are loaded later override
        // materials from other wads that were loaded before. But the material collections
        // are sorted by name and not by load order!
        CHECK_THAT(
          loadMaterialCollections(
            fs, materialConfig, createResource, taskManager, logger),
          MatchesMaterialCollections({
            {
              "cr8_a_excerpt.wad", // sorting does not depend on load order
              {
                MaterialInfo{"added", 128, 128},
                // overrides material from cr8_czg.wad
                MaterialInfo{"cr8_czg_1", 64, 128},
              },
            },
            {
              "cr8_czg.wad",
              {
                MaterialInfo{"blowjob_machine", 128, 128},
                MaterialInfo{"bongs2", 128, 128},
                MaterialInfo{"can-o-jam", 64, 64},
                MaterialInfo{"cap4can-o-jam", 64, 64},
                MaterialInfo{"coffin1", 128, 128},
                MaterialInfo{"coffin2", 128, 128},
                // overridden from cr8_a_excerpt.wad
                // MaterialInfo{"cr8_czg_1", 64, 64},
                MaterialInfo{"cr8_czg_2", 64, 64},
                MaterialInfo{"cr8_czg_3", 64, 128},
                MaterialInfo{"cr8_czg_4", 64, 128},
                MaterialInfo{"cr8_czg_5", 64, 128},
                MaterialInfo{"crackpipes", 128, 128},
                MaterialInfo{"czg_backhole", 128, 128},
                MaterialInfo{"czg_fronthole", 128, 128},
                MaterialInfo{"dex_5", 128, 128},
                MaterialInfo{"eat_me", 64, 64},
                MaterialInfo{"for_sux-m-ass", 64, 64},
                MaterialInfo{"lasthopeofhuman", 128, 128},
                MaterialInfo{"polished_turd", 64, 64},
                MaterialInfo{"speedM_1", 128, 128},
                MaterialInfo{"u_get_this", 64, 64},
              },
            },
          }));
      }
    }

    SECTION("Quake 3 shaders")
    {
      SECTION("Linking shaders with images")
      {
        SECTION("Shader with image")
        {
          const auto testDir =
            fixtureRoot / "test/mdl/LoadMaterialCollections/shaders/shader_with_image";
          fs.mount("", std::make_unique<fs::DiskFileSystem>(testDir));

          const auto materialConfig = mdl::MaterialConfig{
            "textures",
            {".tga", ".png", ".jpg", ".jpeg"},
            "",
            std::nullopt,
            "scripts",
            {},
          };

          CHECK_THAT(
            loadMaterialCollections(
              fs, materialConfig, createResource, taskManager, logger),
            MatchesMaterialCollections({
              {
                "textures/test",
                {
                  MaterialInfo{"test/editor_image", 128, 128}, // generated for image file
                  MaterialInfo{"test/some_shader", 128, 128},  // loaded from shader file
                },
              },
            }));
        }

        SECTION("Shader overrides image of same name")
        {
          const auto testDir =
          fixtureRoot
          / "test/mdl/LoadMaterialCollections/shaders/"
            "shader_with_image_same_name";
          fs.mount("", std::make_unique<fs::DiskFileSystem>(testDir));

          const auto materialConfig = mdl::MaterialConfig{
            "textures",
            {".tga", ".png", ".jpg", ".jpeg"},
            "",
            std::nullopt,
            "scripts",
            {},
          };

          CHECK_THAT(
            loadMaterialCollections(
              fs, materialConfig, createResource, taskManager, logger),
            MatchesMaterialCollections({
              {
                "textures/test",
                {
                  MaterialInfo{"test/editor_image", 128, 128}, // generated for image file
                  MaterialInfo{"test/image_exists_with_editor_image", 128, 128},
                  MaterialInfo{"test/image_exists_without_editor_image", 64, 64},
                },
              },
            }));
        }

        SECTION("Shader with missing image file")
        {
          const auto testDir =
            fixtureRoot
            / "test/mdl/LoadMaterialCollections/shaders/shader_with_missing_image";
          const auto fallbackDir = testDir / "fallback";

          // We need to mount the fallback dir so that we can find "__TB_empty.png" which
          // is automatically used when no texture can be found for a shader.
          fs.mount("", std::make_unique<fs::DiskFileSystem>(fallbackDir));
          fs.mount("", std::make_unique<fs::DiskFileSystem>(testDir));

          const auto materialConfig = mdl::MaterialConfig{
            "textures",
            {".tga", ".png", ".jpg", ".jpeg"},
            "",
            std::nullopt,
            "scripts",
            {},
          };

          CHECK_THAT(
            loadMaterialCollections(
              fs, materialConfig, createResource, taskManager, logger),
            MatchesMaterialCollections({
              {
                "textures",
                {
                  MaterialInfo{"__TB_empty", 32, 32}, // generated for fallback image
                },
              },
              {
                "textures/test",
                {
                  MaterialInfo{"test/some_shader", 32, 32}, // loaded from shader file
                },
              },
            }));
        }
      }

      SECTION("Skip malformed shader files")
      {
        const auto testDir =
          fixtureRoot / "test/mdl/LoadMaterialCollections/shaders/malformed_shader";
        fs.mount("", std::make_unique<fs::DiskFileSystem>(testDir));

        const auto materialConfig = mdl::MaterialConfig{
          "textures",
          {".tga", ".png", ".jpg", ".jpeg"},
          "",
          std::nullopt,
          "scripts",
          {},
        };

        CHECK_THAT(
          loadMaterialCollections(
            fs, materialConfig, createResource, taskManager, logger),
          MatchesMaterialCollections({
            {
              "textures/test",
              {
                MaterialInfo{"test/editor_image", 128, 128}, // generated for image file
                MaterialInfo{"test/some_shader", 128, 128},  // loaded from shader file
              },
            },
          }));
      }

      SECTION("Find shader image")
      {
        const auto testDir =
          fixtureRoot / "test/mdl/LoadMaterialCollections/shaders/find_shader_image";
        const auto fallbackDir = testDir / "fallback";

        // We need to mount the fallback dir so that we can find "__TB_empty.png" which is
        // automatically used when no texture can be found for a shader.
        fs.mount("", std::make_unique<fs::DiskFileSystem>(fallbackDir));
        fs.mount("", std::make_unique<fs::DiskFileSystem>(testDir));

        const auto materialConfig = mdl::MaterialConfig{
          "textures",
          {".tga", ".png", ".jpg", ".jpeg"},
          "",
          std::nullopt,
          "scripts",
          {},
        };

        CHECK_THAT(
          loadMaterialCollections(
            fs, materialConfig, createResource, taskManager, logger),
          MatchesMaterialCollections({
            {
              "textures",
              {
                MaterialInfo{"__TB_empty", 32, 32}, // generated for fallback image
              },
            },
            {
              "textures/test",
              {
                MaterialInfo{"test/different_extension", 128, 128},
                MaterialInfo{"test/editor_image", 128, 128},
                MaterialInfo{"test/light_image", 128, 64},
                MaterialInfo{"test/missing_extension", 128, 128},
                MaterialInfo{"test/no_corresponding_image", 32, 32},
                MaterialInfo{"test/stage_map", 64, 128},
                MaterialInfo{"test/with_editor_image", 128, 128},
                MaterialInfo{"test/with_light_image", 128, 64},
                MaterialInfo{"test/with_shader_path", 64, 64},
                MaterialInfo{"test/with_stage_map", 64, 128},
              },
            },
          }));
      }
    }
  }
}

TEST_CASE(
  "Prepared Source material paths preserve loader parity case exclusions and mount "
  "precedence")
{
  auto env = fs::TestEnvironment{};
  env.createDirectory("low/materials/Brick");
  env.createDirectory("high/materials/Brick");
  env.createDirectory("high/materials/Nested/Deep");
  env.createFile("low/materials/Brick/Wall.vmt", "UnlitGeneric { $basetexture low }");
  env.createFile("low/materials/Brick/SkipMe.vmt", "UnlitGeneric { $basetexture skip }");
  env.createFile("high/materials/Brick/Wall.vmt", "UnlitGeneric { $basetexture high }");
  env.createFile(
    "high/materials/Nested/Deep/Test.vmt", "UnlitGeneric { $basetexture test }");
  REQUIRE(env.fileExists("low/materials/Brick/Wall.vmt"));
  REQUIRE(env.fileExists("low/materials/Brick/SkipMe.vmt"));
  REQUIRE(env.fileExists("high/materials/Brick/Wall.vmt"));
  REQUIRE(env.fileExists("high/materials/Nested/Deep/Test.vmt"));
  auto fileSystem = fs::VirtualFileSystem{};
  fileSystem.mount({}, std::make_unique<fs::LazyDiskFileSystem>(env.dir() / "low"));
  fileSystem.mount({}, std::make_unique<fs::LazyDiskFileSystem>(env.dir() / "high"));
  auto config = MaterialConfig{"materials", {".vmt"}, {}, std::nullopt, {}, {"skip*"}};
  auto source = std::stop_source{};
  auto discovered = discoverSourceMaterialPaths(fileSystem, config, source.get_token());
  INFO(
    "discovered result: "
    << (discovered.is_success() ? std::string{"success"}
                                : std::get<Error>(discovered.error()).msg));
  REQUIRE(discovered.is_success());
  auto prepared = std::move(discovered).value();
  CHECK(
    prepared.paths
    == std::vector<std::filesystem::path>{
      "materials/Brick/Wall.vmt", "materials/Nested/Deep/Test.vmt"});
  auto create = [](gl::ResourceLoader<gl::Texture> loader) {
    return std::make_shared<gl::TextureResource>(std::move(loader));
  };
  auto logger = NullLogger{};
  auto tasks = kdl::task_manager{};
  auto legacy = loadMaterialCollections(fileSystem, config, create, tasks, logger);
  auto split = loadPreparedSourceMaterialCollections(fileSystem, prepared, create);
  INFO(
    "legacy result: "
    << (legacy.is_success() ? std::string{"success"}
                            : std::get<Error>(legacy.error()).msg));
  REQUIRE(legacy.is_success());
  INFO(
    "split result: "
    << (split.is_success() ? std::string{"success"}
                           : std::get<Error>(split.error()).msg));
  REQUIRE(split.is_success());
  REQUIRE(legacy.value().size() == split.value().size());
  for (size_t c = 0; c < legacy.value().size(); ++c)
  {
    const auto& a = legacy.value()[c];
    const auto& b = split.value()[c];
    CHECK(a.path() == b.path());
    REQUIRE(a.materials().size() == b.materials().size());
    for (size_t m = 0; m < a.materials().size(); ++m)
    {
      CHECK(a.materials()[m].name() == b.materials()[m].name());
      CHECK(a.materials()[m].relativePath() == b.materials()[m].relativePath());
      CHECK(a.materials()[m].absolutePath() == b.materials()[m].absolutePath());
    }
  }
  CHECK(
    split.value()[0].materials()[0].absolutePath()
    == env.dir() / "high/materials/Brick/Wall.vmt");
  source.request_stop();
  CHECK_FALSE(
    discoverSourceMaterialPaths(fileSystem, config, source.get_token()).is_success());
  auto retry = discoverSourceMaterialPaths(fileSystem, config, {});
  INFO(
    "retry result: "
    << (retry.is_success() ? std::string{"success"}
                           : std::get<Error>(retry.error()).msg));
  REQUIRE(retry.is_success());
  CHECK(retry.value().paths == prepared.paths);
  SECTION("shader config explicitly refuses bounded async seam")
  {
    config.shaderSearchPath = "scripts";
    CHECK_FALSE(discoverSourceMaterialPaths(fileSystem, config, {}).is_success());
  }
  SECTION("palette config explicitly refuses bounded async seam")
  {
    config.palette = "palette.lmp";
    CHECK_FALSE(discoverSourceMaterialPaths(fileSystem, config, {}).is_success());
  }
}

TEST_CASE(
  "Prepared Source material paths use the same synthetic VPK entries as the legacy "
  "loader")
{
  // Public synthetic embedded VPK v1; no Valve or user data.
  const auto payload = std::string{"UnlitGeneric { $basetexture synthetic }"};
  auto tree = std::string{};
  const auto number = [](std::string& bytes, uint32_t value, size_t count) {
    for (size_t i = 0; i < count; ++i)
    {
      bytes += static_cast<char>(value >> (i * 8));
    }
  };
  for (const auto* text : {"vmt", "materials/Archive", "Packed"})
  {
    tree += text;
    tree += '\0';
  }
  number(tree, 0, 4);      // CRC
  number(tree, 0, 2);      // preload
  number(tree, 0x7fff, 2); // embedded payload
  number(tree, 0, 4);
  number(tree, uint32_t(payload.size()), 4);
  number(tree, 0xffff, 2);
  tree.append(3, '\0');
  auto data = std::string{};
  number(data, 0x55aa1234, 4);
  number(data, 1, 4);
  number(data, uint32_t(tree.size()), 4);
  data += tree;
  data += payload;
  auto bytes = std::make_unique<char[]>(data.size());
  std::memcpy(bytes.get(), data.data(), data.size());
  auto image = fs::createImageFileSystem<fs::VpkFileSystem>(
    std::make_shared<fs::OwningBufferFile>(std::move(bytes), data.size()),
    std::filesystem::path{"synthetic_dir.vpk"});
  REQUIRE(image.is_success());
  auto fileSystem = fs::VirtualFileSystem{};
  // As a game mount does, so a material can say which archive it came from.
  const auto archivePath = std::filesystem::path{"games/tf/synthetic_dir.vpk"};
  auto mounted = std::move(image).value();
  mounted->setMetadata(fs::makeImageFileSystemMetadata(archivePath));
  fileSystem.mount({}, std::move(mounted));
  auto config = MaterialConfig{"materials", {".vmt"}, {}, std::nullopt, {}, {}};
  auto discovered = discoverSourceMaterialPaths(fileSystem, config, {});
  INFO(
    "discovered result: "
    << (discovered.is_success() ? std::string{"success"}
                                : std::get<Error>(discovered.error()).msg));
  REQUIRE(discovered.is_success());
  // VPK's existing canonicalization lowercases archive names; unlike loose disk
  // case preservation, both production loader routes must expose that spelling.
  CHECK(
    discovered.value().paths
    == std::vector<std::filesystem::path>{"materials/archive/packed.vmt"});
  auto create = [](gl::ResourceLoader<gl::Texture> loader) {
    return std::make_shared<gl::TextureResource>(std::move(loader));
  };
  auto logger = NullLogger{};
  auto tasks = kdl::task_manager{};
  auto legacy = loadMaterialCollections(fileSystem, config, create, tasks, logger);
  auto split =
    loadPreparedSourceMaterialCollections(fileSystem, discovered.value(), create);
  INFO(
    "legacy result: "
    << (legacy.is_success() ? std::string{"success"}
                            : std::get<Error>(legacy.error()).msg));
  REQUIRE(legacy.is_success());
  INFO(
    "split result: "
    << (split.is_success() ? std::string{"success"}
                           : std::get<Error>(split.error()).msg));
  REQUIRE(split.is_success());
  REQUIRE(legacy.value().size() == 1);
  REQUIRE(split.value().size() == 1);
  CHECK(legacy.value()[0].path() == split.value()[0].path());
  REQUIRE(split.value()[0].materials().size() == 1);
  REQUIRE(legacy.value()[0].materials().size() == 1);
  CHECK(split.value()[0].materials()[0].name() == "archive/packed");
  CHECK(
    split.value()[0].materials()[0].name() == legacy.value()[0].materials()[0].name());
  CHECK(
    split.value()[0].materials()[0].relativePath()
    == legacy.value()[0].materials()[0].relativePath());
  // A packed material is mounted from its archive, whichever loader built it.
  CHECK(legacy.value()[0].materials()[0].mountPath() == archivePath);
  CHECK(split.value()[0].materials()[0].mountPath() == archivePath);
}

TEST_CASE("Material collections whose names differ only by case stay separate")
{
  // Two mounts, since a case-insensitive disk cannot hold both folders in one place.
  auto env = fs::TestEnvironment{};
  for (const auto& [mount, folder] : std::vector<std::pair<std::string, std::string>>{
         {"one", "base1"}, {"two", "Base1"}, {"one", "base2"}, {"two", "alpha"}})
  {
    env.createDirectory(std::filesystem::path{mount} / "materials" / folder);
    env.createFile(
      std::filesystem::path{mount} / "materials" / folder / (mount + ".vmt"),
      "UnlitGeneric { $basetexture x }");
  }
  auto fileSystem = fs::VirtualFileSystem{};
  fileSystem.mount({}, std::make_unique<fs::LazyDiskFileSystem>(env.dir() / "one"));
  fileSystem.mount({}, std::make_unique<fs::LazyDiskFileSystem>(env.dir() / "two"));
  auto config = MaterialConfig{"materials", {".vmt"}, {}, std::nullopt, {}, {}};
  auto create = [](gl::ResourceLoader<gl::Texture> loader) {
    return std::make_shared<gl::TextureResource>(std::move(loader));
  };
  auto logger = NullLogger{};
  auto tasks = kdl::task_manager{};
  auto result = loadMaterialCollections(fileSystem, config, create, tasks, logger);
  REQUIRE(result.is_success());

  auto collections = std::vector<std::string>{};
  for (const auto& collection : result.value())
  {
    collections.push_back(collection.path().generic_string());
    REQUIRE(collection.materials().size() == 1);
    CHECK(
      collection.materials()[0].collectionName() == collection.path().generic_string());
  }
  // "Base1" and "base1" compare equal naturally; the exact name orders them.
  CHECK(
    collections
    == std::vector<std::string>{
      "materials/alpha", "materials/Base1", "materials/base1", "materials/base2"});
}

TEST_CASE("Material collections are grouped by exact folder in natural order")
{
  auto env = fs::TestEnvironment{};
  for (const auto* folder : {"base10", "Base 1", "base1", "base2", "Alpha"})
  {
    env.createDirectory(std::filesystem::path{"materials"} / folder);
    for (const auto* name : {"z", "a", "m"})
    {
      env.createFile(
        std::filesystem::path{"materials"} / folder / (std::string{name} + ".vmt"),
        "UnlitGeneric { $basetexture x }");
    }
  }
  auto fileSystem = fs::VirtualFileSystem{};
  fileSystem.mount({}, std::make_unique<fs::LazyDiskFileSystem>(env.dir()));
  auto config = MaterialConfig{"materials", {".vmt"}, {}, std::nullopt, {}, {}};
  auto create = [](gl::ResourceLoader<gl::Texture> loader) {
    return std::make_shared<gl::TextureResource>(std::move(loader));
  };
  auto logger = NullLogger{};
  auto tasks = kdl::task_manager{};
  auto result = loadMaterialCollections(fileSystem, config, create, tasks, logger);
  REQUIRE(result.is_success());

  auto collections = std::vector<std::string>{};
  for (const auto& collection : result.value())
  {
    collections.push_back(collection.path().generic_string());
    auto names = std::vector<std::string>{};
    for (const auto& material : collection.materials())
    {
      names.push_back(material.relativePath().filename().string());
      CHECK(material.collectionName() == collection.path().generic_string());
    }
    CHECK(names == std::vector<std::string>{"a.vmt", "m.vmt", "z.vmt"});
  }
  // Natural, case-folding order. White space is significant, so "Base 1" sorts before
  // "base1"; the case-only tie is covered separately below.
  CHECK(
    collections
    == std::vector<std::string>{
      "materials/Alpha",
      "materials/Base 1",
      "materials/base1",
      "materials/base2",
      "materials/base10"});

  SECTION("absolute paths are resolved on request")
  {
    const auto& material = result.value()[0].materials()[0];
    CHECK(material.absolutePath() == env.dir() / "materials/Alpha/a.vmt");
    // A loose file is its own mount.
    CHECK(material.mountPath() == env.dir() / "materials/Alpha/a.vmt");
  }
}

} // namespace tb::mdl

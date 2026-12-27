/*
 Copyright (C) 2026 SourceBroom contributors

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

/* Synthetic Source content controls; no installed assets are redistributed. */
#include "base/Logger.h"
#include "fs/File.h"
#include "fs/PathInfo.h"
#include "fs/TestEnvironment.h"
#include "fs/TraversalMode.h"
#include "gl/Material.h"
#include "gl/MaterialCollection.h"
#include "gl/MaterialManager.h"
#include "gl/Resource.h"
#include "gl/ResourceManager.h"
#include "gl/Texture.h"
#include "mdl/EnvironmentConfig.h"
#include "mdl/GameConfig.h"
#include "mdl/GameFileSystem.h"
#include "mdl/GameInfo.h"
#include "mdl/LoadMaterialCollections.h"
#include "mdl/LoadTexture.h"
#include "mdl/Map.h"
#include "mdl/MapFormat.h"
#include "mdl/Map_Assets.h"
#include "mdl/SourceContent.h"

#include "kd/result.h"
#include "kd/task_manager.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>
#include <mutex>
#include <string>
#include <unordered_set>

#include <catch2/catch_test_macros.hpp>

namespace tb::mdl
{
TEST_CASE("Installed Source profile FGD path opt-in", "[.source-fgd]")
{
  const auto* directory = std::getenv("SOURCEBROOM_PROFILE_GAME");
  const auto* name = std::getenv("SOURCEBROOM_PROFILE_NAME");
  REQUIRE(directory);
  REQUIRE(name);
  const auto* profile = sourceGameProfile(name);
  REQUIRE(profile);
  const auto resolved = sourceGameDefinitionFile(name, directory);
  REQUIRE(resolved);
  CHECK(resolved->filename() == profile->fgd);
  CHECK(std::filesystem::is_regular_file(*resolved));
  std::cout << "SOURCE_FGD " << name << ": " << resolved->string() << '\n';
}

TEST_CASE("Source profiles identify installed games and their own FGD")
{
  CHECK(sourceGameProfiles().size() == 10);
  CHECK(sourceGameProfile("Unknown game") == nullptr);
  CHECK(sourceGameProfileForDirectory("/owned/PORTAL2")->name == "Portal 2");
  CHECK(sourceGameProfile("Source 1 (Generic)")->fgd.empty());
  auto env = fs::TestEnvironment{};
  const auto steam = env.dir() / "Steam";
  for (const auto& profile : sourceGameProfiles())
  {
    const auto game =
      steam / "steamapps/common" / profile.configDirectory / profile.directory;
    env.createDirectory(std::filesystem::relative(game, env.dir()));
    if (!profile.fgd.empty())
    {
      const auto fgd = game / profile.fgd;
      env.createFile(std::filesystem::relative(fgd, env.dir()), "// owned synthetic FGD");
      CHECK(sourceGameDefinitionFile(profile.name, game, {steam}) == fgd);
    }
    else
    {
      env.createFile(
        std::filesystem::relative(game / "halflife2.fgd", env.dir()),
        "// not the generic default");
      CHECK_FALSE(sourceGameDefinitionFile(profile.name, game, {steam}));
    }
  }
}

TEST_CASE(
  "Source FGD defaults resolve bin and separate SDK layouts without borrowing another "
  "game")
{
  auto env = fs::TestEnvironment{};
  const auto steam = env.dir() / "Steam";
  const auto common = steam / "steamapps/common";
  const auto game = common / "CSS/cstrike";
  env.createDirectory(std::filesystem::relative(game, env.dir()));
  CHECK_FALSE(sourceGameDefinitionFile("Counter-Strike: Source", game, {steam}));
  const auto sdk = common / "SourceSDK/bin/source2009/bin/cstrike.fgd";
  env.createDirectory(std::filesystem::relative(sdk.parent_path(), env.dir()));
  env.createFile(std::filesystem::relative(sdk, env.dir()), "// owned SDK fixture");
  CHECK(sourceGameDefinitionFile("Counter-Strike: Source", game, {steam}) == sdk);
  const auto local = game.parent_path() / "bin/cstrike.fgd";
  env.createDirectory(std::filesystem::relative(local.parent_path(), env.dir()));
  env.createFile(std::filesystem::relative(local, env.dir()), "// preferred local SDK");
  CHECK(sourceGameDefinitionFile("Counter-Strike: Source", game, {steam}) == local);
  CHECK_FALSE(sourceGameDefinitionFile("Momentum Mod", game, {steam}));
  CHECK_FALSE(sourceGameDefinitionFile("Source 1 (Generic)", game, {steam}));
  CHECK_FALSE(sourceGameDefinitionFile("Counter-Strike: Source", {}, {steam}));
}

TEST_CASE(
  "Source editor images survive unsupported effects without relaxing strict readers")
{
  for (const auto* shader :
       {"LightmappedGeneric", "Sprite", "Refract", "Sky", "WorldTwoTextureBlend"})
  {
    const auto text =
      std::string{shader} + R"( { $basetexture brick/wall $basealphaenvmapmask 1 $decal 1
           $basetexturetransform "center .5 .5 scale 2 2 rotate 0 translate 0 0"
           Proxies { AnimatedTexture { animatedtexturevar $basetexture } } })";
    CAPTURE(shader);
    CHECK(sourceMaterial(text).is_error());
    const auto preview = sourceMaterial(text, SourceMaterialMode::EditorPreview);
    REQUIRE(preview.is_success());
    CHECK((preview | kdl::value()).baseTexture == "materials/brick/wall.vtf");
    CHECK((preview | kdl::value()).alphaDomain == img::ImageAlphaDomain::Opaque);
  }
  const auto conditional = sourceMaterial(
    R"(UnlitGeneric { /* desktop selection */ $basetexture x360/image [$X360]
      $basetexture desktop/image [!$X360] })",
    SourceMaterialMode::EditorPreview);
  REQUIRE(conditional.is_success());
  CHECK((conditional | kdl::value()).baseTexture == "materials/desktop/image.vtf");
  const auto tool = sourceMaterial(
    "Water { %tooltexture tools/toolswater }", SourceMaterialMode::EditorPreview);
  REQUIRE(tool.is_success());
  CHECK((tool | kdl::value()).baseTexture == "materials/tools/toolswater.vtf");
  for (const auto* invalid :
       {"Sprite { $basetexture ../secret }",
        "Water {}",
        "Sky { /* unterminated",
        "Sprite { $basetexture C:/private }"})
  {
    CHECK(sourceMaterial(invalid, SourceMaterialMode::EditorPreview).is_error());
  }

  // Generic shaders without an image are a flat $color, like Hammer's helper models.
  const auto solid = sourceMaterial(
    R"(VertexLitGeneric { "$color" "{255 51 0}" })", SourceMaterialMode::EditorPreview);
  REQUIRE(solid.is_success());
  CHECK((solid | kdl::value()).baseTexture.empty());
  CHECK((solid | kdl::value()).colorModulation[0] == 1.0f);
  CHECK((solid | kdl::value()).colorModulation[1] == 0.2f);
  CHECK((solid | kdl::value()).colorModulation[2] == 0.0f);
  CHECK(sourceMaterial("VertexLitGeneric {}").is_error());
  // ...even when they carry a bump map; other shaders show their HDR, normal or DuDv
  // image like Hammer (sky faces, glass, water).
  CHECK(
    (sourceMaterial("VertexLitGeneric { $bumpmap a/b }", SourceMaterialMode::EditorPreview)
     | kdl::value())
      .baseTexture.empty());
  for (const auto& [text, expected] : std::vector<std::pair<std::string, std::string>>{
         {"Sky { $hdrbasetexture skybox/day }", "materials/skybox/day.vtf"},
         {"Sky { $hdrcompressedtexture skybox/c $hdrbasetexture skybox/h }",
          "materials/skybox/c.vtf"},
         {"Refract { $normalmap glass/n $refracttexture _rt_WaterRefraction }",
          "materials/glass/n.vtf"},
         {"Water { $basetexture _rt_x $dudvmap water/d }", "materials/water/d.vtf"}})
  {
    CAPTURE(text);
    const auto result = sourceMaterial(text, SourceMaterialMode::EditorPreview);
    REQUIRE(result.is_success());
    CHECK((result | kdl::value()).baseTexture == expected);
  }

  // Render target names are case-insensitive; a tool texture stands in for them.
  const auto monitor = sourceMaterial(
    "UnlitGeneric { $basetexture _rt_Camera %tooltexture dev/dev_monitor }",
    SourceMaterialMode::EditorPreview);
  REQUIRE(monitor.is_success());
  CHECK((monitor | kdl::value()).baseTexture == "materials/dev/dev_monitor.vtf");
  CHECK(sourceMaterial(
          "Water { $basetexture _RT_WaterReflection }", SourceMaterialMode::EditorPreview)
          .is_error());

  // A quote ends an unquoted key, as in the engine (L4D's props_industrial/pallet01).
  const auto adjacent = sourceMaterial(
    "VertexLitGeneric { $basetexture \"models/props/wood_pallet_01\" "
    "$detailblendfactor\".7\" $detailblendmode 0 }",
    SourceMaterialMode::EditorPreview);
  REQUIRE(adjacent.is_success());
  CHECK(
    (adjacent | kdl::value()).baseTexture == "materials/models/props/wood_pallet_01.vtf");
  CHECK(
    (sourceMaterial(
       "LightmappedGeneric { $basetexture\"brick/wall\" }", SourceMaterialMode::Strict)
     | kdl::value())
      .baseTexture
    == "materials/brick/wall.vtf");

  // The engine reads a file whose closing braces are missing; so does a preview.
  const auto unclosed = std::string{
    R"(UnlitTwoTexture { $basetexture dev/water
         Proxies { AnimatedTexture { animatedtexturevar $basetexture }
       })"};
  CHECK(sourceMaterial(unclosed).is_error());
  const auto unclosedPreview =
    sourceMaterial(unclosed, SourceMaterialMode::EditorPreview);
  REQUIRE(unclosedPreview.is_success());
  {
    // A value without its closing quote (as in a CS:GO de_vertigo material): the
    // preview keeps the lines after it; strict readers refuse.
    const auto unquoted = std::string{
      "\"VertexlitGeneric\"\r\n{\r\n\t\"$basetexture\" \"models\\props\\beam\"\r\n"
      "\t\"$phongBoost\" \"6\r\n\t\"$phongExponent\" \"60\"\r\n"
      "\t\"$phongTint\" \"{196 232 253}\" \r\n}\r\n"};
    CHECK(sourceMaterial(unquoted).is_error());
    const auto preview = sourceMaterial(unquoted, SourceMaterialMode::EditorPreview);
    REQUIRE(preview.is_success());
    CHECK(preview.value().baseTexture == "materials/models/props/beam.vtf");
    // A quoted value that does span lines and is closed reads as before.
    const auto spanning = sourceMaterial(
      "UnlitGeneric { $basetexture brick/wall \"$note\" \"two\nlines\" }",
      SourceMaterialMode::EditorPreview);
    REQUIRE(spanning.is_success());
    CHECK(spanning.value().baseTexture == "materials/brick/wall.vtf");
  }
  CHECK((unclosedPreview | kdl::value()).baseTexture == "materials/dev/water.vtf");
  CHECK(sourceMaterial(
          "UnlitGeneric { $basetexture dev/water", SourceMaterialMode::EditorPreview)
          .is_success());

  // Decals carry their world scale; DecalModulate also multiplies the surface.
  const auto decal = sourceMaterial(
    "LightmappedGeneric { $basetexture decals/sitea $decal 1 $decalscale .25 }",
    SourceMaterialMode::EditorPreview);
  REQUIRE(decal.is_success());
  CHECK((decal | kdl::value()).decalScale == 0.25f);
  CHECK_FALSE((decal | kdl::value()).decalModulate);
  const auto modulate = sourceMaterial(
    "DecalModulate { $basetexture decals/burn $decalscale -1 }",
    SourceMaterialMode::EditorPreview);
  REQUIRE(modulate.is_success());
  CHECK((modulate | kdl::value()).decalScale == 1.0f);
  CHECK((modulate | kdl::value()).decalModulate);

  // Sprite anchors are kept for editor sprites; invalid anchors fall back to centred.
  const auto sprite = sourceMaterial(
    R"(Sprite { $basetexture editor/probe $spriteorigin "[.5 1]" })",
    SourceMaterialMode::EditorPreview);
  REQUIRE(sprite.is_success());
  CHECK((sprite | kdl::value()).spriteOrigin == std::array{0.5f, 1.0f});
  const auto badAnchor = sourceMaterial(
    R"(Sprite { $basetexture editor/probe $spriteorigin "[2 x]" })",
    SourceMaterialMode::EditorPreview);
  REQUIRE(badAnchor.is_success());
  CHECK_FALSE((badAnchor | kdl::value()).spriteOrigin.has_value());
}

TEST_CASE("Source material texture paths stay relative on every host")
{
  const auto checkPath = [](const std::string& path, const bool valid) {
    CAPTURE(path, valid);
    const auto quoted = '"' + path + '"';
    for (const auto mode :
         {SourceMaterialMode::Strict,
          SourceMaterialMode::BaseTexturePreview,
          SourceMaterialMode::TerrainBlendPreview,
          SourceMaterialMode::EditorPreview})
    {
      CAPTURE(static_cast<int>(mode));
      const auto result =
        sourceMaterial("LightmappedGeneric { $basetexture " + quoted + " }", mode);
      CHECK(result.is_success() == valid);
      if (valid)
      {
        REQUIRE(result.is_success());
        CHECK(result.value().baseTexture == "materials/brick/wall.vtf");
      }
    }
    for (const auto* parameter :
         {"$basetexture", "$basetexture2", "$blendmodulatetexture"})
    {
      CAPTURE(parameter);
      auto material = std::string{"WorldVertexTransition { "};
      for (const auto* key : {"$basetexture", "$basetexture2", "$blendmodulatetexture"})
      {
        material += std::string{key} + " "
                    + (std::string_view{key} == parameter ? quoted : "brick/wall") + " ";
      }
      material += "}";
      CHECK(
        sourceMaterial(material, SourceMaterialMode::TerrainBlendPreview).is_success()
        == valid);
    }
    for (const auto* key : {"%tooltexture", "$tooltexture"})
    {
      CAPTURE(key);
      CHECK(
        sourceMaterial(
          "Water { " + std::string{key} + " " + quoted + " }",
          SourceMaterialMode::EditorPreview)
          .is_success()
        == valid);
    }
    CHECK(
      sourceMaterial(
        "Water { LightmappedGeneric { $basetexture " + quoted + " } }",
        SourceMaterialMode::EditorPreview)
        .is_success()
      == valid);
  };
  // The engine ignores one leading separator, e.g. TF2's "/models/player/items/...".
  for (const auto* path :
       {"brick/wall", "brick/wall.vtf", R"(BRICK\WALL.VTF)", "/brick/wall", R"(\brick\wall)"})
  {
    checkPath(path, true);
  }
  // A quoted KeyValues "\\" unescapes to one backslash, so R"(\\server\share)" reads as
  // a single leading separator; the unescaped forward-slash UNC form still refuses.
  for (const auto* path :
       {"C:/private",
        R"(C:\private)",
        "C:private",
        "brick/wall:stream",
        "//server/share/private",
        "../private",
        "brick/../../private"})
  {
    checkPath(path, false);
  }
  // A dot that is part of the name keeps its tail (HL2's "face_1.0_c")...
  const auto texture = [](const std::string& name) {
    return sourceMaterial("LightmappedGeneric { $basetexture \"" + name + "\" }")
      .value()
      .baseTexture.generic_string();
  };
  CHECK(texture("brick/wall.v2") == "materials/brick/wall.v2.vtf");
  CHECK(texture("models/head/face_1.0_c") == "materials/models/head/face_1.0_c.vtf");
  // ...while the extension of the file a texture was authored from names the .vtf
  // beside it (TF2 "c_frontierjustice_xmas.psd", Black Mesa "standby.vmt").
  CHECK(texture("models/weapons/c_xmas.psd") == "materials/models/weapons/c_xmas.vtf");
  CHECK(texture("vgui/screens/standby.vmt") == "materials/vgui/screens/standby.vtf");
  CHECK(texture("Brick/Wall.TGA") == "materials/brick/wall.vtf");
  CHECK(texture("brick/wall.v2.tga") == "materials/brick/wall.v2.vtf");
}

TEST_CASE("Source translucent opacity is explicit bounded and demanded")
{
  SECTION("only deliberate basic translucent previews admit a scalar opacity")
  {
    for (const auto* shader : {"LightmappedGeneric", "UnlitGeneric", "VertexLitGeneric"})
    {
      const auto parse = [&](const std::string& flags) {
        return sourceMaterial(
          std::string{shader} + " { $basetexture test/pixel " + flags + " }",
          SourceMaterialMode::BaseTexturePreview);
      };
      const auto ordinary = parse("$translucent 1");
      REQUIRE(ordinary.is_success());
      CHECK((ordinary | kdl::value()).opacity == 1.0f);
      CHECK((ordinary | kdl::value()).alphaDomain == img::ImageAlphaDomain::Graduated);
      for (const auto* token : {"0", "0.25", "1", "+0.375", "1e-1"})
      {
        CAPTURE(shader, token);
        const auto result =
          parse(std::string{"$translucent 1 $alpha \" "} + token + " \"");
        CHECK(result.is_success());
        if (result.is_success())
        {
          const auto info = result | kdl::value();
          CHECK(info.opacity == std::stof(token));
          CHECK(info.alphaDomain == img::ImageAlphaDomain::Graduated);
          CHECK_FALSE(info.secondaryBaseTexture);
        }
      }
      for (const auto* invalid :
           {"-0.1",
            "1.01",
            "nan",
            "inf",
            "1e999",
            "nope",
            "\"\"",
            "\"0.25 trailing\"",
            "\"[0.25]\"",
            "{}",
            "0.25 $Alpha 0.75"})
      {
        CAPTURE(shader, invalid);
        CHECK(parse(std::string{"$translucent 1 $alpha "} + invalid).is_error());
      }
      CHECK(parse("$alpha 0.25").is_error());
      CHECK(parse("$translucent 0 $alpha 0.25").is_error());
      CHECK(parse("$translucent 1 $alphatest 1 $alpha 0.25").is_error());
      CHECK(parse("$translucent 1 $alpha 0.25 Proxies {}").is_error());
      CHECK(
        sourceMaterial(
          std::string{shader} + " { $basetexture test/pixel $translucent 1 $alpha 0.25 }",
          SourceMaterialMode::Strict)
          .is_error());
    }
    CHECK(sourceMaterial(
            "WorldVertexTransition { $basetexture a $basetexture2 b $translucent 1 "
            "$alpha 0.25 }",
            SourceMaterialMode::TerrainBlendPreview)
            .is_error());
  }
  SECTION(
    "Patch inheritance reaches demanded pixels without changing image bytes or budget")
  {
    auto env = fs::TestEnvironment{};
    env.createDirectory("materials/test");
    env.createFile(
      "gameinfo.txt",
      "GameInfo { FileSystem { SearchPaths { Game |gameinfo_path|. } } }");
    auto data = std::string(84, '\0');
    const auto put =
      [&](const size_t offset, const uint32_t value, const size_t bytes = 4) {
        for (size_t i = 0; i < bytes; ++i)
        {
          data[offset + i] = static_cast<char>(value >> (i * 8));
        }
      };
    put(0, 0x00465456);
    put(4, 7);
    put(8, 2);
    put(12, 80);
    put(16, 1, 2);
    put(18, 1, 2);
    put(24, 1, 2);
    put(52, 0);
    put(56, 1, 1);
    put(63, 1, 2);
    data[80] = static_cast<char>(255);
    data[83] = static_cast<char>(128);
    env.createFile("materials/test/pixel.vtf", data);
    const auto vmt = std::string{
      "LightmappedGeneric { $basetexture test/pixel $translucent 1 $alpha 0.25 }"};
    env.createFile("materials/test/base.vmt", vmt);
    env.createFile(
      "materials/test/patch.vmt",
      "Patch { include materials/test/base.vmt replace { $alpha 0.5 } }");
    const auto rgbSource = std::string{
      R"(LightmappedGeneric { $basetexture test/pixel $translucent 1 $alpha 0.25 $color "[0.5 0.25 1]" })"};
    env.createFile("materials/test/rgb.vmt", rgbSource);
    env.createFile(
      "materials/test/rgb-patch.vmt",
      R"(Patch { include materials/test/rgb.vmt replace { $color "[0.25 0.5 0]" } })");
    auto fs = GameFileSystem{};
    auto logger = NullLogger{};
    REQUIRE(fs.initializeSource(env.dir(), logger).is_success());
    const auto control =
      loadTexture("materials/test/pixel.vtf", "raw", fs, std::nullopt, 4);
    REQUIRE(control.is_success());
    CHECK(control.value().buffersIfLoaded()[0].data()[3] == 128);
    for (const auto* material : {"base", "patch"})
    {
      const auto result = loadTexture(
        std::string{"materials/test/"} + material + ".vmt",
        material,
        fs,
        std::nullopt,
        4);
      CHECK(result.is_success());
      if (result.is_success())
      {
        const auto& texture = result.value();
        CHECK(texture.alphaDomain() == img::ImageAlphaDomain::Graduated);
        CHECK(texture.buffersIfLoaded()[0].size() == 4);
        CHECK(texture.buffersIfLoaded()[0].data()[3] == 128);
        const auto* hints =
          std::get_if<gl::SourceEmbeddedDefaults>(&texture.embeddedDefaults());
        REQUIRE(hints);
        CHECK(hints->opacity == (std::string_view{material} == "base" ? 0.25f : 0.5f));
      }
      CHECK(loadTexture(
              std::string{"materials/test/"} + material + ".vmt",
              material,
              fs,
              std::nullopt,
              3)
              .is_error());
    }
    for (const auto* material : {"rgb", "rgb-patch"})
    {
      CAPTURE(material);
      const auto result = loadTexture(
        std::string{"materials/test/"} + material + ".vmt",
        material,
        fs,
        std::nullopt,
        4);
      REQUIRE(result.is_success());
      const auto& texture = result.value();
      REQUIRE(texture.buffersIfLoaded().size() == 1);
      CHECK(texture.buffersIfLoaded().front().size() == 4);
      CHECK(texture.buffersIfLoaded().front().data()[0] == 255);
      CHECK(texture.buffersIfLoaded().front().data()[3] == 128);
      CHECK(texture.alphaDomain() == img::ImageAlphaDomain::Graduated);
      const auto* hints =
        std::get_if<gl::SourceEmbeddedDefaults>(&texture.embeddedDefaults());
      REQUIRE(hints);
      CHECK(hints->opacity == 0.25f);
      const auto expected = std::string_view{material} == "rgb"
                              ? std::array{0.5f, 0.25f, 1.0f}
                              : std::array{0.25f, 0.5f, 0.0f};
      CHECK(hints->colorModulation == expected);
      CHECK(loadTexture(
              std::string{"materials/test/"} + material + ".vmt",
              material,
              fs,
              std::nullopt,
              3)
              .is_error());
    }
    const auto rgbUnchanged = fs.openFile("materials/test/rgb.vmt") | kdl::value();
    CHECK(rgbUnchanged->reader().readString(rgbUnchanged->size()) == rgbSource);
    const auto unchanged = fs.openFile("materials/test/base.vmt") | kdl::value();
    CHECK(unchanged->reader().readString(unchanged->size()) == vmt);
  }
}

TEST_CASE("Source static RGB modulation is bounded preview data")
{
  const auto white = std::array{1.0f, 1.0f, 1.0f};
  struct ColorCase
  {
    const char* parameters;
    std::array<float, 3> expected;
  };
  const auto values = std::array{
    ColorCase{R"($color "[0.5 0.25 1]")", {0.5f, 0.25f, 1.0f}},
    ColorCase{R"($COLOR2 "{128 64 255}")", {128.0f / 255.0f, 64.0f / 255.0f, 1.0f}},
    ColorCase{R"($color "0.5 0.25 1")", {0.5f, 0.25f, 1.0f}},
    ColorCase{R"($color "[0.5 1 0.25]" $color2 "[0.5 0.25 1]")", {0.25f, 0.25f, 0.25f}},
    ColorCase{R"($color2 "[0 0 0]")", {0.0f, 0.0f, 0.0f}},
    ColorCase{"$color 1 $color2 1", {1.0f, 1.0f, 1.0f}}};
  for (const auto* shader : {"LightmappedGeneric", "UnlitGeneric", "VertexLitGeneric"})
  {
    const auto prefix = std::string{shader} + " { $basetexture test/pixel ";
    const auto control =
      sourceMaterial(prefix + "}", SourceMaterialMode::BaseTexturePreview);
    REQUIRE(control.is_success());
    CHECK(control.value().colorModulation == white);
    CHECK(control.value().opacity == 1.0f);
    for (const auto& value : values)
    {
      CAPTURE(shader, value.parameters);
      const auto text = prefix + value.parameters + " $translucent 1 $alpha 0.5 }";
      CHECK(sourceMaterial(text, SourceMaterialMode::Strict).is_error());
      const auto parsed = sourceMaterial(text, SourceMaterialMode::BaseTexturePreview);
      REQUIRE(parsed.is_success());
      CHECK(parsed.value().colorModulation == value.expected);
      CHECK(parsed.value().opacity == 0.5f);
      CHECK(parsed.value().alphaDomain == img::ImageAlphaDomain::Graduated);
    }
    for (const auto* invalid :
         {R"($color "")",
          R"($color "[0.5 0.25]")",
          R"($color "[0.5 0.25 1 1]")",
          R"($color "[-0.1 0 1]")",
          R"($color2 "[1.01 0 1]")",
          R"($color "{256 0 0}")",
          R"($color "[nan 0 1]")",
          R"($color "[1 inf 1]")",
          R"($color "[0.5,0.25,1]")",
          R"($color "[0.5 0.25 1] trailing")",
          R"($color { nested vector })",
          R"($color "[1 1 1]" $COLOR "[0 0 0]")",
          R"($color "[0.5 1 1]" $blendtintbybasealpha 1)",
          R"($color "[0.5 1 1]" $tintmasktexture tint/mask)",
          R"($color2 "[0.5 1 1]" $notint 1)"})
    {
      CAPTURE(shader, invalid);
      CHECK(
        sourceMaterial(prefix + invalid + " }", SourceMaterialMode::BaseTexturePreview)
          .is_error());
    }
  }
  const auto terrain = sourceMaterial(
    R"(WorldVertexTransition { $basetexture a $basetexture2 b $color "[0.5 1 0.25]" })",
    SourceMaterialMode::TerrainBlendPreview);
  REQUIRE(terrain.is_success());
  CHECK(terrain.value().colorModulation == (std::array{0.5f, 1.0f, 0.25f}));
  const auto unknown = sourceMaterial(
    R"(UnknownShader { $basetexture a $color "not a literal" })",
    SourceMaterialMode::BaseTexturePreview);
  CHECK(unknown.is_error());
}

TEST_CASE("Source terrain modulation masks require explicit bounded preview")
{
  const auto plain = sourceMaterial("LightmappedGeneric { $basetexture ground/low }");
  REQUIRE(plain.is_success());
  CHECK((plain | kdl::value()).baseTexture == "materials/ground/low.vtf");
  const auto prefix = std::string{
    "WorldVertexTransition { $basetexture ground/low $basetexture2 ground/high "};
  const auto basic =
    sourceMaterial(prefix + "}", SourceMaterialMode::TerrainBlendPreview);
  REQUIRE(basic.is_success());
  CHECK((basic | kdl::value()).secondaryBaseTexture == "materials/ground/high.vtf");
  for (const auto* mask :
       {"$blendmodulatetexture ground/mask",
        "$BLENDMODULATETEXTURE \"ground/mask.vtf\" $selfillum 0",
        "$blendmodulatetexture ground/mask $selfillum 0 $nocull 1"})
  {
    CAPTURE(mask);
    const auto text = prefix + mask + " }";
    CHECK(sourceMaterial(text, SourceMaterialMode::Strict).is_error());
    CHECK(sourceMaterial(text, SourceMaterialMode::BaseTexturePreview).is_error());
    const auto result = sourceMaterial(text, SourceMaterialMode::TerrainBlendPreview);
    REQUIRE(result.is_success());
    const auto info = result | kdl::value();
    CHECK(info.blendModulateTexture == "materials/ground/mask.vtf");
    CHECK(info.secondaryBaseTexture == "materials/ground/high.vtf");
  }
  for (const auto* invalid :
       {"$blendmodulatetexture \"\"",
        "$blendmodulatetexture ../mask",
        "$blendmodulatetexture C:/mask",
        "$blendmodulatetexture { nested mask }",
        "$blendmodulatetexture a $blendmodulatetexture b",
        "$blendmodulatetexture ground/mask $selfillum 1",
        "$blendmodulatetexture ground/mask $selfillum invalid",
        "$blendmodulatetexture ground/mask $blendmasktransform \"center 0 0\"",
        "$blendmodulatetexture ground/mask $maskedblending 1",
        "$blendmodulatetexture ground/mask Proxies {}"})
  {
    CAPTURE(invalid);
    CHECK(sourceMaterial(prefix + invalid + " }", SourceMaterialMode::TerrainBlendPreview)
            .is_error());
  }
  for (const auto* shader : {"LightmappedGeneric", "UnlitGeneric", "VertexLitGeneric"})
  {
    CHECK(sourceMaterial(
            std::string{shader}
              + " { $basetexture ground/low $blendmodulatetexture ground/mask }",
            SourceMaterialMode::TerrainBlendPreview)
            .is_error());
  }
}

TEST_CASE("Source terrain material requires an explicit bounded blend preview mode")
{
  const auto ordinary = sourceMaterial(
    R"(LightmappedGeneric { $basetexture ground/low $nocull 1 })",
    SourceMaterialMode::BaseTexturePreview);
  REQUIRE(ordinary.is_success());
  const auto one = ordinary | kdl::value();
  CHECK(one.baseTexture == "materials/ground/low.vtf");
  CHECK(one.noCull);
  CHECK_FALSE(one.secondaryBaseTexture.has_value());
  CHECK_FALSE(one.blendModulateTexture.has_value());
  const auto text = std::string{
    R"(WorldVertexTransition { $basetexture ground/low $basetexture2 ground/high })"};
  CHECK(sourceMaterial(text, SourceMaterialMode::Strict).is_error());
  CHECK(sourceMaterial(text, SourceMaterialMode::BaseTexturePreview).is_error());
  const auto result = sourceMaterial(text, SourceMaterialMode::TerrainBlendPreview);
  REQUIRE(result.is_success());
  const auto info = result | kdl::value();
  CHECK(info.baseTexture == "materials/ground/low.vtf");
  REQUIRE(info.secondaryBaseTexture.has_value());
  CHECK(*info.secondaryBaseTexture == "materials/ground/high.vtf");
  CHECK(info.alphaDomain == img::ImageAlphaDomain::Opaque);
  CHECK_FALSE(info.blendModulateTexture.has_value());
  CHECK(sourceMaterial(
          R"(LightmappedGeneric { $basetexture ground/low $nocull 1 })",
          SourceMaterialMode::TerrainBlendPreview)
          .is_success());
  for (
    const auto* invalid :
    {R"(WorldVertexTransition { $basetexture ground/low })",
     R"(WorldVertexTransition { $basetexture ground/low $basetexture2 "" })",
     R"(WorldVertexTransition { $basetexture ground/low $basetexture2 a $basetexture2 b })",
     R"(WorldVertexTransition { $basetexture ground/low $basetexture2 ../outside })",
     R"(WorldVertexTransition { $basetexture ground/low $basetexture2 C:/outside })",
     R"(WorldVertexTransition { $basetexture ground/low $basetexture2 { nested yes } })",
     R"(WorldVertexTransition { $basetexture ground/low $basetexture2 a $basetexturetransform2 "center 0 0" })",
     R"(WorldVertexTransition { $basetexture ground/low $basetexture2 a Proxies {} })",
     R"(LightmappedGeneric { $basetexture ground/low $basetexture2 a })"})
  {
    CAPTURE(invalid);
    CHECK(sourceMaterial(invalid, SourceMaterialMode::TerrainBlendPreview).is_error());
  }
}

TEST_CASE("Source terrain demand owns bounded color layers and modulation mask")
{
  auto env = fs::TestEnvironment{};
  env.createDirectory("materials/ground");
  env.createFile(
    "gameinfo.txt", "GameInfo { FileSystem { SearchPaths { Game |gameinfo_path|. } } }");
  const auto vtf = [](
                     const unsigned char r,
                     const unsigned char g,
                     const unsigned char b,
                     const unsigned char a) {
    auto data = std::string(84, '\0');
    const auto put =
      [&](const size_t offset, const uint32_t value, const size_t bytes = 4) {
        for (size_t i = 0; i < bytes; ++i)
        {
          data[offset + i] = static_cast<char>(value >> (i * 8));
        }
      };
    put(0, 0x00465456);
    put(4, 7);
    put(8, 2);
    put(12, 80);
    put(16, 1, 2);
    put(18, 1, 2);
    put(20, 0x2000);
    put(24, 1, 2);
    put(52, 0);
    put(56, 1, 1);
    put(63, 1, 2);
    data[80] = static_cast<char>(r);
    data[81] = static_cast<char>(g);
    data[82] = static_cast<char>(b);
    data[83] = static_cast<char>(a);
    return data;
  };
  env.createFile("materials/ground/low.vtf", vtf(255, 0, 0, 255));
  env.createFile("materials/ground/high.vtf", vtf(0, 255, 0, 17));
  env.createFile(
    "materials/ordinary.vmt", "LightmappedGeneric { $basetexture ground/low }");
  const auto source = std::string{R"(WorldVertexTransition {
    $basetexture ground/low $basetexture2 ground/high $surfaceprop2 dirt
  })"};
  env.createFile("materials/terrain.vmt", source);
  env.createFile("materials/patch.vmt", R"(Patch {
    include materials/terrain.vmt replace { $basetexture2 ground/low }
  })");
  env.createFile("materials/ground/mask.vtf", vtf(64, 128, 241, 7));
  const auto maskedSource = std::string{R"(WorldVertexTransition {
    $basetexture ground/low $basetexture2 ground/high
    $blendmodulatetexture ground/mask
  })"};
  const auto maskedPatch = std::string{R"(Patch {
    include materials/terrain.vmt insert { $blendmodulatetexture ground/mask }
  })"};
  env.createFile("materials/masked.vmt", maskedSource);
  env.createFile("materials/masked-patch.vmt", maskedPatch);
  env.createFile("materials/missing-mask.vmt", R"(WorldVertexTransition {
    $basetexture ground/low $basetexture2 ground/high
    $blendmodulatetexture ground/missing
  })");
  env.createFile("materials/ground/broken.vtf", "not an image");
  env.createFile("materials/broken-mask.vmt", R"(WorldVertexTransition {
    $basetexture ground/low $basetexture2 ground/high
    $blendmodulatetexture ground/broken
  })");
  auto fs = GameFileSystem{};
  auto logger = NullLogger{};
  REQUIRE(fs.initializeSource(env.dir(), logger).is_success());
  const auto exactBytes = [&](const char* path) {
    const auto file = fs.openFile(path) | kdl::value();
    auto reader = file->reader();
    auto bytes = std::string(file->size(), '\0');
    reader.read(bytes.data(), bytes.size());
    return bytes;
  };
  const auto maskedBefore = exactBytes("materials/masked.vmt");
  const auto patchBefore = exactBytes("materials/masked-patch.vmt");
  const auto beforeFile = fs.openFile("materials/terrain.vmt") | kdl::value();
  const auto before = beforeFile->reader().readString(beforeFile->size());
  auto single = loadTexture("materials/ordinary.vmt", "ordinary", fs, std::nullopt, 4);
  REQUIRE(single.is_success());
  const auto one = std::move(single) | kdl::value();
  CHECK(one.buffersIfLoaded()[0].data()[0] == 255);
  CHECK(one.sourceBlendTexture() == nullptr);
  CHECK(one.sourceBlendMaskTexture() == nullptr);
  auto raw = loadTexture("materials/ground/high.vtf", "high", fs, std::nullopt, 4);
  REQUIRE(raw.is_success());
  const auto rawTexture = std::move(raw) | kdl::value();
  CHECK(rawTexture.alphaDomain() == img::ImageAlphaDomain::Graduated);
  auto result = loadTexture("materials/terrain.vmt", "terrain", fs, std::nullopt, 8);
  INFO((result.is_error() ? std::get<Error>(result.error()).msg : "success"));
  REQUIRE(result.is_success());
  const auto texture = std::move(result) | kdl::value();
  REQUIRE(texture.sourceBlendTexture());
  REQUIRE(texture.buffersIfLoaded().size() == 1);
  REQUIRE(texture.sourceBlendTexture()->buffersIfLoaded().size() == 1);
  CHECK(texture.buffersIfLoaded()[0].size() == 4);
  CHECK(texture.sourceBlendTexture()->buffersIfLoaded()[0].size() == 4);
  CHECK(texture.buffersIfLoaded()[0].data()[0] == 255);
  CHECK(texture.sourceBlendTexture()->buffersIfLoaded()[0].data()[1] == 255);
  CHECK(texture.sourceBlendTexture()->buffersIfLoaded()[0].data()[3] == 17);
  CHECK(texture.alphaDomain() == img::ImageAlphaDomain::Opaque);
  CHECK(texture.sourceBlendTexture()->alphaDomain() == img::ImageAlphaDomain::Opaque);
  CHECK(texture.sourceBlendMaskTexture() == nullptr);
  for (const auto budget : {4u, 7u})
  {
    const auto rejected =
      loadTexture("materials/terrain.vmt", "terrain", fs, std::nullopt, budget);
    REQUIRE(rejected.is_error());
    CHECK(
      std::get<Error>(rejected.error()).msg
      == "VTF exceeds remaining decoded image budget");
  }
  auto inherited = loadTexture("materials/patch.vmt", "patch", fs, std::nullopt, 8);
  REQUIRE(inherited.is_success());
  const auto patched = std::move(inherited) | kdl::value();
  REQUIRE(patched.sourceBlendTexture());
  CHECK(patched.sourceBlendTexture()->buffersIfLoaded()[0].data()[0] == 255);
  CHECK(patched.sourceBlendMaskTexture() == nullptr);
  auto rawMask =
    loadTexture("materials/ground/mask.vtf", "raw mask", fs, std::nullopt, 4);
  REQUIRE(rawMask.is_success());
  CHECK(rawMask.value().alphaDomain() == img::ImageAlphaDomain::Graduated);
  for (const auto* path : {"materials/masked.vmt", "materials/masked-patch.vmt"})
  {
    CAPTURE(path);
    auto masked = loadTexture(path, "masked terrain", fs, std::nullopt, 12);
    REQUIRE(masked.is_success());
    const auto& loaded = masked.value();
    REQUIRE(loaded.sourceBlendTexture());
    REQUIRE(loaded.sourceBlendMaskTexture());
    CHECK(loaded.buffersIfLoaded().size() == 1);
    CHECK(loaded.sourceBlendTexture()->buffersIfLoaded().size() == 1);
    const auto& mask = *loaded.sourceBlendMaskTexture();
    REQUIRE(mask.buffersIfLoaded().size() == 1);
    const auto& buffer = mask.buffersIfLoaded().front();
    REQUIRE(buffer.size() == 4);
    CHECK(buffer.data()[0] == 64);
    CHECK(buffer.data()[1] == 128);
    CHECK(buffer.data()[2] == 241);
    CHECK(buffer.data()[3] == 7);
    CHECK(loaded.buffersIfLoaded().front().data()[0] == 255);
    CHECK(loaded.sourceBlendTexture()->buffersIfLoaded().front().data()[1] == 255);
    CHECK(mask.alphaDomain() == img::ImageAlphaDomain::Opaque);
    CHECK(mask.sourceBlendTexture() == nullptr);
    CHECK(mask.sourceBlendMaskTexture() == nullptr);
    for (const auto budget : {0u, 3u, 4u, 7u, 8u, 11u})
    {
      CAPTURE(budget);
      CHECK(loadTexture(path, "masked terrain", fs, std::nullopt, budget).is_error());
    }
  }
  for (const auto* path : {"materials/missing-mask.vmt", "materials/broken-mask.vmt"})
  {
    CHECK(loadTexture(path, "bad mask", fs, std::nullopt, 12).is_error());
  }
  CHECK(exactBytes("materials/ground/low.vtf") == vtf(255, 0, 0, 255));
  CHECK(exactBytes("materials/ground/high.vtf") == vtf(0, 255, 0, 17));
  CHECK(exactBytes("materials/ground/mask.vtf") == vtf(64, 128, 241, 7));
  CHECK(exactBytes("materials/ground/broken.vtf") == "not an image");
  CHECK(exactBytes("materials/masked.vmt") == maskedBefore);
  CHECK(exactBytes("materials/masked-patch.vmt") == patchBefore);
  const auto original = fs.openFile("materials/terrain.vmt") | kdl::value();
  CHECK(original->reader().readString(original->size()) == before);
}

// Explicit opt-in uses installed content read-only, never a public asset fixture.
TEST_CASE("Source content catalog profiling opt-in", "[.][source][profiling]")
{
  const auto* directory = std::getenv("SOURCEBROOM_PROFILE_GAME");
  REQUIRE(directory);
  const auto start = std::chrono::steady_clock::now();
  auto fs = GameFileSystem{};
  auto logger = NullLogger{};
  REQUIRE(fs.initializeSource(directory, logger).is_success());
  const auto mounted = std::chrono::steady_clock::now();
  REQUIRE(fs.reload().is_success());
  const auto reloaded = std::chrono::steady_clock::now();
  auto config = MaterialConfig{};
  config.root = "materials";
  config.extensions = {".vmt"};
  auto taskManager = kdl::task_manager{4};
  auto resources = std::vector<std::shared_ptr<gl::TextureResource>>{};
  auto mutex = std::mutex{};
  auto decodes = std::atomic_size_t{0};
  const auto create = [&](gl::ResourceLoader<gl::Texture> loader) {
    auto resource =
      std::make_shared<gl::TextureResource>([&, loader = std::move(loader)]() {
        ++decodes;
        return loader();
      });
    resource->setLoadingPolicy(gl::ResourceLoadingPolicy::OnDemand);
    const auto lock = std::lock_guard{mutex};
    resources.push_back(resource);
    return resource;
  };
  const auto collections =
    loadMaterialCollections(fs, config, create, taskManager, logger) | kdl::value();
  const auto catalogued = std::chrono::steady_clock::now();
  auto enabledPaths = std::vector<std::filesystem::path>{};
  for (const auto& collection : collections)
  {
    enabledPaths.push_back(collection.path());
  }
  const auto selectionStart = std::chrono::steady_clock::now();
  auto linear = std::vector<std::filesystem::path>{};
  for (const auto& collection : collections)
  {
    if (std::ranges::find(enabledPaths, collection.path()) != enabledPaths.end())
    {
      linear.push_back(collection.path());
    }
  }
  const auto linearSelected = std::chrono::steady_clock::now();
  const auto enabledSet =
    std::unordered_set<std::filesystem::path>{enabledPaths.begin(), enabledPaths.end()};
  auto hashed = std::vector<std::filesystem::path>{};
  for (const auto& collection : collections)
  {
    if (enabledSet.contains(collection.path()))
    {
      hashed.push_back(collection.path());
    }
  }
  const auto hashedSelected = std::chrono::steady_clock::now();
  CHECK(linear == hashed);
  CHECK(hashed == enabledPaths);
  auto names = std::vector<std::string>{};
  const auto* requestedProbe = std::getenv("SOURCEBROOM_PROFILE_MATERIAL");
  const auto probeName =
    std::string{requestedProbe ? requestedProbe : "brick/brickwall001a"};
  auto probeId = std::optional<gl::ResourceId>{};
  for (const auto& collection : collections)
  {
    for (const auto& material : collection.materials())
    {
      names.push_back(material.name());
      if (material.name() == probeName)
      {
        probeId = material.textureResource().id();
      }
    }
  }
  std::ranges::sort(names);
  auto signature = uint64_t{14695981039346656037ULL};
  for (const auto& name : names)
  {
    for (const auto c : name)
    {
      signature = (signature ^ static_cast<unsigned char>(c)) * 1099511628211ULL;
    }
    signature *= 1099511628211ULL;
  }
  REQUIRE(names.size() > 1000);
  CHECK(resources.size() == names.size());
  CHECK(decodes == 0);
  REQUIRE(probeId.has_value());
  const auto probe = std::ranges::find_if(
    resources, [&](const auto& resource) { return resource->id() == *probeId; });
  REQUIRE(probe != resources.end());
  (*probe)->loadSync();
  CHECK(decodes == 1);
  REQUIRE((*probe)->get());
  CHECK((*probe)->get()->width() > 0);
  CHECK((*probe)->get()->height() > 0);
  const auto probed = std::chrono::steady_clock::now();
  const auto ms = [](const auto a, const auto b) {
    return std::chrono::duration<double, std::milli>(b - a).count();
  };
  std::cout << "SOURCE_PROFILE mount_ms=" << ms(start, mounted)
            << " reload_ms=" << ms(mounted, reloaded)
            << " catalog_ms=" << ms(reloaded, catalogued)
            << " linear_selection_ms=" << ms(selectionStart, linearSelected)
            << " hashed_selection_ms=" << ms(linearSelected, hashedSelected)
            << " probe_ms=" << ms(hashedSelected, probed)
            << " collections=" << collections.size() << " materials=" << names.size()
            << " registrations=" << resources.size() << " decoded=" << decodes
            << " names_fnv64=" << signature << '\n';
  if (std::getenv("SOURCEBROOM_AUDIT_ALL_MATERIALS"))
  {
    const auto auditStart = std::chrono::steady_clock::now();
    auto errors = std::map<std::string, std::pair<size_t, std::string>>{};
    auto loaded = size_t{0};
    for (const auto& collection : collections)
    {
      for (const auto& material : collection.materials())
      {
        const auto image = loadTexture(material.relativePath(), material.name(), fs);
        if (image.is_success())
        {
          ++loaded;
        }
        else
        {
          auto& row = errors[std::get<Error>(image.error()).msg];
          ++row.first;
          if (row.second.empty())
            row.second = material.name();
        }
      }
    }
    auto failed = size_t{0};
    for (const auto& [error, row] : errors)
    {
      failed += row.first;
      std::cout << "SOURCE_AUDIT_ERROR count=" << row.first << " sample=" << row.second
                << " reason=" << error << '\n';
    }
    CHECK(loaded + failed == names.size());
    std::cout << "SOURCE_AUDIT total=" << names.size() << " loaded=" << loaded
              << " failed=" << failed
              << " ms=" << ms(auditStart, std::chrono::steady_clock::now()) << '\n';
  }
}

TEST_CASE("Source map initial catalog and explicit reload retain loose-file freshness")
{
  auto env = fs::TestEnvironment{};
  env.createFile(
    "gameinfo.txt", "GameInfo { FileSystem { SearchPaths { Game |gameinfo_path|. } } }");
  env.createFile("map.vmf", "world { id 1 classname worldspawn }");
  env.createDirectory("materials");
  env.createFile("materials/one.vmt", "LightmappedGeneric { $basetexture one }");
  REQUIRE(env.fileExists("materials/one.vmt"));
  auto config = GameConfig{};
  config.name = "Source fresh catalog control";
  config.fileSystemConfig.packageFormat.format = "vpk";
  config.materialConfig.root = "materials";
  config.materialConfig.extensions = {".vmt"};
  auto gameInfo = makeGameInfo(std::move(config));
  auto taskManager = kdl::task_manager{2};
  auto resourceManager = gl::ResourceManager{};
  auto logger = NullLogger{};
  auto map = Map::loadMap(
               EnvironmentConfig{},
               gameInfo,
               env.dir(),
               MapFormat::SourceVMF,
               vm::bbox3d{65536},
               env.dir() / "map.vmf",
               taskManager,
               resourceManager,
               logger)
             | kdl::value();
  REQUIRE(map->materialManager().materials().size() == 1);
  CHECK(map->materialManager().materials()[0]->name() == "one");
  env.createFile("materials/two.vmt", "LightmappedGeneric { $basetexture two }");
  CHECK(map->materialManager().materials().size() == 1);
  reloadMaterialCollections(*map);
  REQUIRE(map->materialManager().materials().size() == 2);
  REQUIRE(env.remove("materials/one.vmt"));
  reloadMaterialCollections(*map);
  REQUIRE(map->materialManager().materials().size() == 1);
  CHECK(map->materialManager().materials()[0]->name() == "two");
}

TEST_CASE("Source material Patch resolution")
{
  auto env = fs::TestEnvironment{};
  env.createDirectory("materials");
  env.createFile("gameinfo.txt", R"(GameInfo { FileSystem { SearchPaths {
    game "|gameinfo_path|."
  } } })");
  env.createFile("materials/base.vmt", R"(VertexLitGeneric {
    $basetexture wrong $translucent 1 $nocull 1 $alphatestreference 0.25
  })");
  env.createFile("materials/middle.vmt", R"(Patch {
    include "materials/base.vmt" replace { $basetexture brick/wall }
  })");
  const auto patch = R"(pAtCh {
    include "MATERIALS\\middle.VMT"
    insert { $translucent 0 $alphatest 1 $surfaceprop brick $nocull 0 $alphatestreference 0.75 }
  })";
  env.createFile("materials/derived.vmt", patch);
  env.createFile("materials/bad-threshold.vmt", R"(Patch {
    include "materials/derived.vmt" replace { $alphatestreference nan }
  })");
  env.createFile("materials/zero-threshold.vmt", R"(Patch {
    include "materials/derived.vmt" replace { $alphatestreference 0 }
  })");
  REQUIRE(env.fileExists("materials/derived.vmt"));
  auto fs = GameFileSystem{};
  auto logger = NullLogger{};
  REQUIRE(fs.initializeSource(env.dir(), logger).is_success());
  const auto beforeFile = fs.openFile("materials/derived.vmt") | kdl::value();
  const auto before = beforeFile->reader().readString(beforeFile->size());
  CHECK(sourceMaterial(patch, SourceMaterialMode::BaseTexturePreview).is_error());
  const auto result = loadSourceMaterial(
    "materials/derived.vmt", fs, SourceMaterialMode::BaseTexturePreview);
  INFO((result.is_error() ? std::get<Error>(result.error()).msg : "success"));
  REQUIRE(result.is_success());
  const auto info = result | kdl::value();
  CHECK(info.baseTexture == "materials/brick/wall.vtf");
  CHECK(info.alphaDomain == img::ImageAlphaDomain::Binary);
  CHECK_FALSE(info.noCull);
  CHECK(info.alphaTestReference == 0.75f);
  const auto inherited = loadSourceMaterial(
    "materials/middle.vmt", fs, SourceMaterialMode::BaseTexturePreview);
  REQUIRE(inherited.is_success());
  CHECK((inherited | kdl::value()).noCull);
  CHECK((inherited | kdl::value()).alphaTestReference == 0.25f);
  CHECK(loadSourceMaterial(
          "materials/bad-threshold.vmt", fs, SourceMaterialMode::BaseTexturePreview)
          .is_error());
  CHECK(loadSourceMaterial(
          "materials/zero-threshold.vmt", fs, SourceMaterialMode::BaseTexturePreview)
          .is_error());
  CHECK(loadSourceMaterial("materials/derived.vmt", fs).is_error());
  const auto original = fs.openFile("materials/derived.vmt") | kdl::value();
  CHECK(original->reader().readString(original->size()) == before);
}

TEST_CASE("Source material Patch safety and mounted precedence")
{
  auto env = fs::TestEnvironment{};
  env.createDirectory("materials");
  env.createFile("gameinfo.txt", R"(GameInfo { FileSystem { SearchPaths {
    game "|gameinfo_path|."
  } } })");
  const auto base = std::string{"LightmappedGeneric { $basetexture root/base }"};
  env.createFile("materials/base.vmt", base);
  REQUIRE(env.fileExists("materials/base.vmt"));
  const auto attempt = [&](const std::string& text) -> Result<SourceMaterialInfo> {
    env.createFile("materials/patch.vmt", text);
    REQUIRE(env.fileExists("materials/patch.vmt"));
    auto fs = GameFileSystem{};
    auto logger = NullLogger{};
    REQUIRE(fs.initializeSource(env.dir(), logger).is_success());
    return loadSourceMaterial(
      "materials/patch.vmt", fs, SourceMaterialMode::BaseTexturePreview);
  };
  SECTION("scalar operations act and missing replacement is not insertion")
  {
    for (const auto* operation : {"insert", "replace"})
    {
      const auto result = attempt(
        "Patch { include materials/base.vmt " + std::string{operation}
        + " { $basetexture new/path } }");
      REQUIRE(result.is_success());
      CHECK((result | kdl::value()).baseTexture == "materials/new/path.vtf");
    }
    const auto missing =
      attempt("Patch { include materials/base.vmt replace { $alphatest 1 $unknown 1 } }");
    REQUIRE(missing.is_success());
    CHECK((missing | kdl::value()).alphaDomain == img::ImageAlphaDomain::Opaque);
    const auto inserted =
      attempt("Patch { include materials/base.vmt insert { $alphatest 1 } }");
    REQUIRE(inserted.is_success());
    CHECK((inserted | kdl::value()).alphaDomain == img::ImageAlphaDomain::Binary);
  }
  SECTION("unsupported and ambiguous patch structures refuse")
  {
    env.createFile("materials/water.vmt", "Water { $basetexture water/a }");
    env.createFile("materials/proxy.vmt", "UnlitGeneric { $basetexture a Proxies {} }");
    env.createFile(
      "materials/ambiguous.vmt", "UnlitGeneric { $basetexture a $basetexture b }");
    for (const auto* text :
         {"Patch {}",
          "Patch { include materials/missing.vmt }",
          "Patch { include materials/water.vmt }",
          "Patch { include materials/proxy.vmt }",
          "Patch { include materials/base.vmt include materials/base.vmt }",
          "Patch { include {} }",
          "Patch { include materials/base.vmt insert 1 }",
          "Patch { include materials/base.vmt insert {} insert {} }",
          "Patch { include materials/base.vmt insert { $basetexture a $BaseTexture b } }",
          "Patch { include materials/base.vmt replace { $basetexture a } insert { "
          "$basetexture b } }",
          "Patch { include materials/base.vmt insert { $basetexture \"\" } }",
          "Patch { include materials/base.vmt insert { Proxies {} } }",
          "Patch { include materials/base.vmt insert { $unknown 1 } }",
          "Patch { include materials/base.vmt remove {} }",
          "Patch { include materials/ambiguous.vmt replace { $basetexture x } }",
          "Patch { include \"/materials/base.vmt\" }",
          "Patch { include \"C:/materials/base.vmt\" }",
          "Patch { include \"materials/../base.vmt\" }",
          "Patch { include \"../materials/base.vmt\" }",
          "Patch { include \"models/base.vmt\" }",
          "Patch { include \"materials/base\" }"})
    {
      CAPTURE(text);
      CHECK(attempt(text).is_error());
    }
    const auto normalized = attempt("Patch { include materials/./base.vmt }");
    REQUIRE(normalized.is_success());
    CHECK((normalized | kdl::value()).baseTexture == "materials/root/base.vtf");
  }
  SECTION("cycle and exact sixteen-include boundary")
  {
    env.createFile("materials/cycle.vmt", "Patch { include materials/./CYCLE.vmt }");
    const auto cycle = attempt("Patch { include materials/cycle.vmt }");
    REQUIRE(cycle.is_error());
    CHECK(std::get<Error>(cycle.error()).msg.find("cycle") != std::string::npos);
    for (size_t i = 0; i <= 16; ++i)
    {
      env.createFile(
        "materials/depth" + std::to_string(i) + ".vmt",
        i == 16 ? base
                : "Patch { include materials/depth" + std::to_string(i + 1) + ".vmt }");
    }
    CHECK(attempt("Patch { include materials/depth0.vmt }").is_error());
    env.createFile("materials/depth15.vmt", base);
    const auto bounded = attempt("Patch { include materials/depth0.vmt }");
    REQUIRE(bounded.is_success());
    CHECK((bounded | kdl::value()).baseTexture == "materials/root/base.vtf");
  }
  SECTION("file and aggregate text limits have successful boundary controls")
  {
    constexpr size_t fileLimit = 1024u * 1024u;
    auto large = base;
    large.resize(fileLimit, ' ');
    env.createFile("materials/large.vmt", large);
    CHECK(attempt("Patch { include materials/large.vmt }").is_success());
    large.push_back(' ');
    env.createFile("materials/large.vmt", large);
    CHECK(attempt("Patch { include materials/large.vmt }").is_error());
    CHECK(attempt(large).is_error());
    for (size_t i = 0; i < 4; ++i)
    {
      auto text = i == 3
                    ? base
                    : "Patch { include materials/bulk" + std::to_string(i + 1) + ".vmt }";
      text.resize(fileLimit, ' ');
      env.createFile("materials/bulk" + std::to_string(i) + ".vmt", text);
    }
    CHECK(attempt("Patch { include materials/bulk0.vmt }").is_error());
    large = base;
    large.resize(fileLimit, ' ');
    env.createFile("materials/bulk2.vmt", large);
    const auto bounded = attempt("Patch { include materials/bulk0.vmt }");
    REQUIRE(bounded.is_success());
    CHECK((bounded | kdl::value()).baseTexture == "materials/root/base.vtf");
  }
  SECTION("NUL bytes cannot hide trailing unsupported data in root or includes")
  {
    auto text = base;
    text.push_back('\0');
    text += "unparsed trailing bytes";
    CHECK(sourceMaterial(text, SourceMaterialMode::BaseTexturePreview).is_error());
    CHECK(attempt(text).is_error());
    env.createFile("materials/nul.vmt", text);
    CHECK(attempt("Patch { include materials/nul.vmt }").is_error());
    CHECK(attempt(base).is_success());
    CHECK(attempt("Patch { include materials/base.vmt }").is_success());
  }
  SECTION("many-key scalar patches use bounded indexed lookup")
  {
    auto manyBase = std::string{"LightmappedGeneric { $basetexture many/base "};
    auto manyPatch = std::string{"Patch { include materials/many.vmt insert { "};
    for (size_t i = 0; i < 40000; ++i)
    {
      manyBase += "%base" + std::to_string(i) + " 1 ";
      manyPatch += "%patch" + std::to_string(i) + " 1 ";
    }
    manyBase += "}";
    manyPatch += "$basetexture many/changed } }";
    env.createFile("materials/many.vmt", manyBase);
    const auto result = attempt(manyPatch);
    REQUIRE(result.is_success());
    CHECK((result | kdl::value()).baseTexture == "materials/many/changed.vtf");
  }
  SECTION("included base follows existing mount order not root host-relative lookup")
  {
    env.createDirectory("override");
    env.createDirectory("override/materials");
    env.createFile(
      "override/materials/base.vmt", "UnlitGeneric { $basetexture priority/winner }");
    REQUIRE(env.fileExists("override/materials/base.vmt"));
    env.createFile("gameinfo.txt", R"(GameInfo { FileSystem { SearchPaths {
      game "|gameinfo_path|override" game "|gameinfo_path|."
    } } })");
    const auto result = attempt("Patch { include materials/base.vmt }");
    REQUIRE(result.is_success());
    CHECK((result | kdl::value()).baseTexture == "materials/priority/winner.vtf");
    CHECK(env.loadFile("materials/base.vmt") == base);
  }
}

TEST_CASE("Source VMT cutout reference policy")
{
  const auto parse = [](const std::string& shader, const std::string& flags) {
    return sourceMaterial(
      shader + " { $basetexture test/pixel " + flags + " }",
      SourceMaterialMode::BaseTexturePreview);
  };
  for (const auto* shader : {"UnlitGeneric", "VertexLitGeneric", "LightmappedGeneric"})
  {
    const auto absent = parse(shader, "$alphatest 1");
    REQUIRE(absent.is_success());
    CHECK((absent | kdl::value()).alphaTestReference == 0.5f);
    for (const auto& [text, threshold] :
         {std::pair{"0.25", 0.25f},
          std::pair{".75", 0.75f},
          std::pair{"1", 1.0f},
          std::pair{"+2.5e-1", 0.25f},
          std::pair{"\" 0.75 \"", 0.75f}})
    {
      for (const auto* flags :
           {"",
            "$alphatest 0",
            "$alphatest 1",
            "$translucent 1",
            "$alphatest 1 $translucent 1"})
      {
        CAPTURE(shader, text, flags);
        const auto result =
          parse(shader, std::string{flags} + " $AlphaTestReference " + text);
        REQUIRE(result.is_success());
        CHECK((result | kdl::value()).alphaTestReference == threshold);
        const auto domain = (result | kdl::value()).alphaDomain;
        CHECK(domain == (std::string_view{flags}.find("$alphatest 1") != std::string_view::npos
          ? img::ImageAlphaDomain::Binary
          : std::string_view{flags}.find("$translucent 1") != std::string_view::npos
            ? img::ImageAlphaDomain::Graduated : img::ImageAlphaDomain::Opaque));
      }
    }
    for (const auto* flags :
         {"$alphatestreference 0",
          "$alphatestreference -0",
          "$alphatestreference -0.1",
          "$alphatestreference 1.01",
          "$alphatestreference nan",
          "$alphatestreference inf",
          "$alphatestreference 1e999",
          "$alphatestreference nope",
          "$alphatestreference \"\"",
          "$alphatestreference \"0.25 trailing\"",
          "$alphatestreference \"[0.25]\"",
          "$alphatestreference {}",
          "$alphatestreference 0.25 $AlphaTestReference 0.75"})
    {
      CAPTURE(shader, flags);
      CHECK(parse(shader, flags).is_error());
      CHECK(parse(shader, std::string{"$alphatest 1 "} + flags).is_error());
    }
    CHECK(sourceMaterial(
            std::string{shader} + " { $basetexture test/pixel $alphatestreference 0.25 }")
            .is_error());
    CHECK(parse(shader, "$alpha 0.5").is_error());
  }
  CHECK(parse("WorldVertexTransition", "$alphatestreference 0.25").is_error());
}

TEST_CASE("Source VMT no-cull policy")
{
  const auto parse = [](const std::string& flags) {
    return sourceMaterial(
      "UnlitGeneric { $basetexture test/pixel " + flags + " }",
      SourceMaterialMode::BaseTexturePreview);
  };
  for (const auto* flags : {"", "$nocull 0", "$nocull false", "$NoCull 0.0"})
  {
    const auto result = parse(flags);
    REQUIRE(result.is_success());
    CHECK_FALSE((result | kdl::value()).noCull);
    CHECK((result | kdl::value()).alphaDomain == img::ImageAlphaDomain::Opaque);
  }
  for (const auto* flags : {"$nocull 1", "$nocull true", "$NoCull 1.0"})
  {
    const auto result = parse(flags);
    REQUIRE(result.is_success());
    CHECK((result | kdl::value()).noCull);
    CHECK((result | kdl::value()).alphaDomain == img::ImageAlphaDomain::Opaque);
  }
  for (const auto* flags :
       {"$nocull 2", "$nocull nan", "$nocull nope", "$nocull {}", "$nocull 0 $NoCull 1"})
  {
    CAPTURE(flags);
    CHECK(parse(flags).is_error());
  }
  CHECK(sourceMaterial("UnlitGeneric { $basetexture test/pixel $nocull 1 }").is_error());
}

TEST_CASE("Source wildcard roots retain mixed-case VPKs but exclude payload volumes")
{
  auto env = fs::TestEnvironment{};
  env.createDirectory("custom/folder");
  for (const auto* name :
       {"one.vpk", "TWO.VPK", "three.VpK", "payload_000.VPK", "payload_001.vpk", "ignored.txt"})
  {
    env.createFile(std::filesystem::path{"custom"} / name, "root selection only");
  }
  const auto paths = sourceSearchPaths(
                       R"(GameInfo { FileSystem { SearchPaths {
                         Game "|gameinfo_path|custom/*"
                       } } })",
                       env.dir())
                     | kdl::value();
  auto expected = std::vector<std::filesystem::path>{};
  for (const auto* name : {"folder", "one.vpk", "TWO.VPK", "three.VpK"})
  {
    expected.push_back(env.dir() / "custom" / name);
  }
  std::ranges::sort(expected);
  CHECK(paths == expected);
  CHECK(std::ranges::none_of(paths, [](const auto& path) {
    return path.stem().string().starts_with("payload_");
  }));
}

TEST_CASE("SourceContent")
{
  SECTION("gameinfo search order and tokens")
  {
    const auto paths = sourceSearchPaths(
                         R"(
      GameInfo { FileSystem { SearchPaths {
        Game+Mod "|gameinfo_path|custom"
        game "|all_source_engine_paths|hl2/hl2_textures.vpk"
        game "cstrike" platform "platform"
      } } })",
                         "/games/css/cstrike")
                       | kdl::value();
    REQUIRE(paths.size() == 3);
    CHECK(paths[0] == std::filesystem::path{"/games/css/cstrike/custom"});
    CHECK(paths[1] == std::filesystem::path{"/games/css/hl2/hl2_textures.vpk"});
    CHECK(paths[2] == std::filesystem::path{"/games/css/cstrike"});
    CHECK(sourceSearchPaths("GameInfo {", "/game").is_error());
    CHECK(sourceSearchPaths("GameInfo {}", "/game").is_error());
  }
  SECTION("trailing mod directories preserve token engine and mount fallback roots")
  {
    auto env = fs::TestEnvironment{};
    env.createDirectory("steamapps");
    env.createFile("steamapps/libraryfolders.vdf", "libraryfolders {}");
    const auto gameInfo = R"(GameInfo {
      FileSystem { SearchPaths {
        game "|gameinfo_path|custom" game "|all_source_engine_paths|hl2" game "cstrike"
      } }
      mount { "999999999" { fallback "fallback_mod" } }
    })";
    const auto expected =
      sourceSearchPaths(gameInfo, "/games/css/cstrike", {env.dir()}) | kdl::value();
    const auto trailing =
      sourceSearchPaths(
        gameInfo, std::filesystem::path{"/games/css/cstrike"} / "", {env.dir()})
      | kdl::value();
    REQUIRE(expected.size() == 4);
    CHECK(trailing == expected);
    CHECK(trailing[0] == std::filesystem::path{"/games/css/cstrike/custom"});
    CHECK(trailing[1] == std::filesystem::path{"/games/css/hl2"});
    CHECK(trailing[2] == std::filesystem::path{"/games/css/cstrike"});
    CHECK(trailing[3] == std::filesystem::path{"/games/css/fallback_mod"});
  }
  SECTION("common shader base textures and explicit unsupported fallbacks")
  {
    CHECK(
      (sourceBaseTexture(R"(LightmappedGeneric { "$baseTexture" "BRICK/wall" })")
       | kdl::value())
      == std::filesystem::path{"materials/brick/wall.vtf"});
    CHECK(sourceBaseTexture(R"(Water { "$basetexture" "water/test" })").is_error());
    CHECK(sourceBaseTexture(R"(Patch { include "a" })").is_error());
    CHECK(sourceBaseTexture(R"(UnlitGeneric { "$basetexture" "../escape" })").is_error());
    CHECK(
      sourceBaseTexture(R"(UnlitGeneric { "$basetexture" "x" Proxies {} })").is_error());
    CHECK(sourceBaseTexture(R"(VertexLitGeneric {})").is_error());
  }
  SECTION("explicit base-texture preview omits only enumerated optional effects")
  {
    const auto material = R"(LightmappedGeneric {
      "$basetexture" "brick/wall" "$bumpmap" "brick/normal"
      "$detail" "detail/noise" "$detailscale" "4" "$surfaceprop" "brick"
      "$envmap" "env_cubemap" "$alphatest" "1"
    })";
    CHECK(sourceBaseTexture(material).is_error());
    CHECK(
      (sourceBaseTexture(material, SourceMaterialMode::BaseTexturePreview) | kdl::value())
      == std::filesystem::path{"materials/brick/wall.vtf"});
    for (
      const auto* unresolved :
      {R"(Patch { include "x" })",
       R"(Water { "$basetexture" "x" })",
       R"(UnlitGeneric { "$basetexture" "x" Proxies {} })",
       R"(LightmappedGeneric { "$basetexture" "x" "$basetexturetransform" "scale 2 2" })",
       R"(LightmappedGeneric { "$basetexture" "x" "$bumptransform" "scale 2 2" })",
       R"(LightmappedGeneric { "$basetexture" "x" "$basetexture2" "y" })",
       R"(LightmappedGeneric { "$basetexture" "x" "$unknown" "1" })"})
    {
      CHECK(
        sourceBaseTexture(unresolved, SourceMaterialMode::BaseTexturePreview).is_error());
    }
  }
  SECTION("preview alpha flags are explicit and ambiguous flags refuse")
  {
    for (const auto* flag : {"$alphatest", "$translucent"})
    {
      for (const auto* value :
           {"0", "1", "0.0", "1.0", "0.000000", "1.000000", "false", "true"})
      {
        const auto text =
          std::string{"VertexLitGeneric { $basetexture x "} + flag + " " + value + " }";
        CHECK(sourceMaterial(text).is_error());
        const auto info = sourceMaterial(text, SourceMaterialMode::BaseTexturePreview);
        REQUIRE(info.is_success());
        const auto enabled =
          std::string_view{value}.starts_with('1') || std::string_view{value} == "true";
        CHECK((info | kdl::value()).alphaDomain
          == (!enabled ? img::ImageAlphaDomain::Opaque
              : std::string_view{flag} == "$alphatest" ? img::ImageAlphaDomain::Binary
                                                       : img::ImageAlphaDomain::Graduated));
      }
      for (const auto* suffix :
           {" $variable", " -1", " nan", " 1 $alphatest 0 $translucent 0"})
      {
        const auto text =
          std::string{"VertexLitGeneric { $basetexture x "} + flag + suffix + " }";
        CHECK(sourceMaterial(text, SourceMaterialMode::BaseTexturePreview).is_error());
      }
    }
  }
  SECTION("base-image preview accepts enumerated optional PBR and tint metadata")
  {
    for (const auto* parameter :
         {"$roughnessmap",
          "$ambientocclusionmap",
          "$notint",
          "$treesway",
          "$tintmasktexture",
          "$blendtintbybasealpha",
          "$envmaplightscale",
          "$color",
          "$color2"})
    {
      const auto material =
        std::string{"VertexLitGeneric { $basetexture brick/wall "} + parameter + " 1 }";
      CHECK(sourceBaseTexture(material).is_error());
      CHECK(
        (sourceBaseTexture(material, SourceMaterialMode::BaseTexturePreview)
         | kdl::value())
        == std::filesystem::path{"materials/brick/wall.vtf"});
    }
  }
  SECTION("manual Steam root discovery and loose mount precedence")
  {
    auto env = fs::TestEnvironment{};
    const auto root = env.dir();
    std::filesystem::create_directories(root / "steamapps/common/test/mod/custom/a");
    std::filesystem::create_directories(root / "steamapps/common/test/base");
    const auto write = [&](const auto& path, const auto& text) {
      std::ofstream{root / path} << text;
    };
    write("steamapps/libraryfolders.vdf", "libraryfolders {}");
    write("steamapps/appmanifest_1.acf", "AppState { installdir test }");
    write(
      "steamapps/common/test/mod/gameinfo.txt", R"(GameInfo { FileSystem { SearchPaths {
      game "|gameinfo_path|custom/*" game "|gameinfo_path|." game base
    } } })");
    write("steamapps/common/test/mod/custom/a/control.txt", "custom");
    write("steamapps/common/test/mod/control.txt", "mod");
    write("steamapps/common/test/base/control.txt", "base");
    const auto libraries = sourceSteamLibraries({root}) | kdl::value();
    REQUIRE(libraries.size() == 1);
    CHECK(libraries[0] == root);
    const auto games = sourceInstalledGames({root}) | kdl::value();
    REQUIRE(games.size() == 1);
    CHECK(games[0] == root / "steamapps/common/test/mod");
    auto fs = GameFileSystem{};
    auto logger = NullLogger{};
    REQUIRE(fs.initializeSource(games[0], logger).is_success());
    const auto file = fs.openFile("control.txt") | kdl::value();
    CHECK(file->reader().readString(file->size()) == "custom");

    auto tree = std::string{"txt\0 \0control\0", 14};
    const auto word = [](std::string& data, uint32_t value, size_t bytes) {
      for (size_t i = 0; i < bytes; ++i)
      {
        data += static_cast<char>(value >> (8 * i));
      }
    };
    word(tree, 0, 4);
    word(tree, 0, 2);
    word(tree, 0x7fff, 2);
    word(tree, 0, 4);
    word(tree, 7, 4);
    word(tree, 0xffff, 2);
    tree.append(3, '\0');
    auto package = std::string{};
    word(package, 0x55aa1234, 4);
    word(package, 1, 4);
    word(package, static_cast<uint32_t>(tree.size()), 4);
    package += tree;
    package += "package";
    {
      auto stream =
        std::ofstream{root / "steamapps/common/test/mod/pak_dir.vpk", std::ios::binary};
      stream.write(package.data(), static_cast<std::streamsize>(package.size()));
    }
    write(
      "steamapps/common/test/mod/gameinfo.txt", R"(GameInfo { FileSystem { SearchPaths {
      game "|gameinfo_path|pak.vpk" game "|gameinfo_path|custom/*"
    } } })");
    REQUIRE(fs.initializeSource(games[0], logger).is_success());
    const auto packed = fs.openFile("control.txt") | kdl::value();
    CHECK(packed->reader().readString(packed->size()) == "package");
    write(
      "steamapps/common/test/mod/gameinfo.txt", R"(GameInfo { FileSystem { SearchPaths {
      game "|gameinfo_path|custom/*" game "|gameinfo_path|pak.vpk"
    } } })");
    REQUIRE(fs.initializeSource(games[0], logger).is_success());
    const auto loose = fs.openFile("control.txt") | kdl::value();
    CHECK(loose->reader().readString(loose->size()) == "custom");
    auto config = GameConfig{};
    config.fileSystemConfig.packageFormat.format = "vpk";
    config.fileSystemConfig.searchPath = "mod";
    fs.initialize(EnvironmentConfig{}, config, games[0].parent_path(), {}, logger);
    const auto integrated = fs.openFile("control.txt") | kdl::value();
    CHECK(integrated->reader().readString(integrated->size()) == "custom");

    const auto mounted = sourceSearchPaths(
                           R"(GameInfo {
      mount { 1 { test { vpk content dir downloads } } 999 { fallback "mount/fallback.vpk" } }
      FileSystem { SearchPaths { game "|gameinfo_path|." } }
    })",
                           games[0],
                           {root})
                         | kdl::value();
    REQUIRE(mounted.size() == 4);
    CHECK(mounted[1] == root / "steamapps/common/test/test/content.vpk");
    CHECK(mounted[2] == root / "steamapps/common/test/test/downloads");
    CHECK(mounted[3] == root / "steamapps/common/test/mount/fallback.vpk");

    // The mounted games are listed by name, and can be left out one by one.
    write(
      "steamapps/appmanifest_1.acf", R"(AppState { installdir test name "Test Game" })");
    const auto mounting = std::string{R"(GameInfo {
      mount {
        1 { test { vpk content dir downloads } }
        999 { fallback "mount/fallback.vpk" }
        440 { tf { vpk tf2_misc_dir } }
        31337 { somegame { vpk pak01 } }
      }
      FileSystem { SearchPaths { game "|gameinfo_path|." } }
    })"};
    CHECK(
      (sourceMounts(mounting, {root}) | kdl::value())
      == std::vector<SourceMount>{
        {"1", "Test Game", true},
        {"999", "Steam app 999", false},
        {"440", "Team Fortress 2", false},
        {"31337", "somegame (Steam app 31337)", false}});
    CHECK((sourceMounts("GameInfo { FileSystem { } }", {root}) | kdl::value()).empty());
    CHECK(sourceMounts("GameInfo { mount { tf { } } }", {root}).is_error());

    const auto all = sourceSearchPaths(mounting, games[0], {root}) | kdl::value();
    REQUIRE(all.size() == 4); // The uninstalled games without a placeholder add nothing.
    const auto withoutPlaceholder =
      sourceSearchPaths(mounting, games[0], {root}, {"999"}) | kdl::value();
    CHECK(
      withoutPlaceholder == std::vector<std::filesystem::path>{all[0], all[1], all[2]});
    const auto own =
      sourceSearchPaths(mounting, games[0], {root}, {"440", "1", "999"}) | kdl::value();
    CHECK(own == std::vector<std::filesystem::path>{all[0]});
  }
}
TEST_CASE(
  "Source loose mounts defer unrelated subtrees and explicitly refresh demanded content")
{
  auto env = fs::TestEnvironment{};
  env.createFile("gameinfo.txt", R"(GameInfo { FileSystem { SearchPaths {
    game "|gameinfo_path|."
  } } })");
  env.createDirectory("Materials/Sub");
  const auto original = std::string{"UnlitGeneric { $basetexture brick/original }"};
  env.createFile("Materials/Sub/Wall.vmt", original);
  env.createDirectory("Sound");
  env.createFile("Sound/partial.txt", "never expose a partial subtree");
  env.createSymLink("Sound/loop", "Sound/loop");
  auto logger = NullLogger{};
  auto fs = GameFileSystem{};
  REQUIRE(fs.initializeSource(env.dir(), logger).is_success());
  CHECK(fs.pathInfo("Sound") == fs::PathInfo::Directory);
  auto info = loadSourceMaterial(
    "materials/sub/wall.vmt", fs, SourceMaterialMode::BaseTexturePreview);
  REQUIRE(info.is_success());
  CHECK((info | kdl::value()).baseTexture == "materials/brick/original.vtf");
  const auto files = fs.find("materials", fs::TraversalMode::Recursive);
  REQUIRE(files.is_success());
  CHECK((files | kdl::value()).size() == 2);
  CHECK(fs.find("Sound", fs::TraversalMode::Recursive).is_error());
  CHECK(fs.pathInfo("Sound/partial.txt") == fs::PathInfo::Unknown);
  CHECK(fs.find("materials", fs::TraversalMode::Recursive) == files);

  env.createFile("Materials/Sub/New.vmt", "UnlitGeneric { $basetexture brick/new }");
  CHECK(fs.pathInfo("materials/sub/new.vmt") == fs::PathInfo::Unknown);
  REQUIRE(env.remove("Sound/loop"));
  REQUIRE(fs.reload().is_success());
  CHECK(fs.pathInfo("materials/sub/new.vmt") == fs::PathInfo::File);
  CHECK(fs.pathInfo("sound/partial.txt") == fs::PathInfo::File);
  const auto file = fs.openFile("materials/sub/wall.vmt") | kdl::value();
  CHECK(file->reader().readString(file->size()) == original);
}

TEST_CASE(
  "Source installed game discovery cancellation does not inspect default installations")
{
  auto stop = std::stop_source{};
  stop.request_stop();
  CHECK(sourceInstalledGames({}, stop.get_token()).is_error());
  auto env = fs::TestEnvironment{};
  env.createDirectory("steamapps/common/public/tf");
  env.createFile("steamapps/appmanifest_1.acf", "AppState { installdir public }");
  env.createFile("steamapps/common/public/tf/gameinfo.txt", "GameInfo {}");
  auto complete = sourceInstalledGames({env.dir()}, std::stop_token{});
  REQUIRE(complete.is_success());
  CHECK(
    (complete | kdl::value())
    == std::vector<std::filesystem::path>{env.dir() / "steamapps/common/public/tf"});
  CHECK(sourceInstalledGames({env.dir()}, stop.get_token()).is_error());
}

TEST_CASE("Source search path directories mount their implicit pak archives")
{
  // Left 4 Dead, Portal 2 and CS:GO name only directories in gameinfo.txt; the engine
  // mounts each directory's pak01_dir.vpk, pak02_dir.vpk, ... by itself.
  const auto package = [](const std::string& name, const std::string& contents) {
    const auto word = [](std::string& data, const uint32_t value, const size_t bytes) {
      for (size_t i = 0; i < bytes; ++i)
      {
        data += static_cast<char>(value >> (8 * i));
      }
    };
    auto tree = std::string{"txt"} + '\0' + " " + '\0' + name + '\0';
    word(tree, 0, 4);                                      // CRC
    word(tree, 0, 2);                                      // preload bytes
    word(tree, 0x7fff, 2);                                 // stored in this file
    word(tree, 0, 4);                                      // offset
    word(tree, static_cast<uint32_t>(contents.size()), 4); // length
    word(tree, 0xffff, 2);
    tree.append(3, '\0');
    auto result = std::string{};
    word(result, 0x55aa1234, 4);
    word(result, 1, 4);
    word(result, static_cast<uint32_t>(tree.size()), 4);
    return result + tree + contents;
  };
  auto env = fs::TestEnvironment{};
  env.createFile(
    "gameinfo.txt", "GameInfo { FileSystem { SearchPaths { Game |gameinfo_path|. } } }");
  const auto read = [&](const char* path) -> std::string {
    auto fs = GameFileSystem{};
    auto logger = NullLogger{};
    REQUIRE(fs.initializeSource(env.dir(), logger).is_success());
    fs.finishInitialLoad();
    auto file = fs.openFile(path);
    if (file.is_error())
    {
      return "(missing)";
    }
    const auto opened = std::move(file) | kdl::value();
    return opened->reader().readString(opened->size());
  };

  CHECK(read("which.txt") == "(missing)");
  env.createFile("pak01_dir.vpk", package("which", "pak01"));
  CHECK(read("which.txt") == "pak01");

  // A higher number overrides a lower one, and both stay mounted.
  env.createFile("pak01_dir.vpk", package("only01", "first"));
  env.createFile("pak02_dir.vpk", package("which", "pak02"));
  CHECK(read("which.txt") == "pak02");
  CHECK(read("only01.txt") == "first");

  // The numbering has no gaps: pak04 is not looked for without pak03.
  env.createFile("pak04_dir.vpk", package("only04", "fourth"));
  CHECK(read("only04.txt") == "(missing)");

  // Loose files in the directory override its archives.
  env.createFile("which.txt", "loose");
  CHECK(read("which.txt") == "loose");
  CHECK(read("only01.txt") == "first");
}

} // namespace tb::mdl

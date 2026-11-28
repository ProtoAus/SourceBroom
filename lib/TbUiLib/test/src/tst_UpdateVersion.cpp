/*
 Copyright (C) 2025 Kristian Duske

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

#include <QList>
#include <QtSystemDetection>

#include "ui/CatchConfig.h"
#include "ui/UpdateVersion.h"

#include <array>
#include <optional>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

namespace tb::ui
{

TEST_CASE("UpdateVersion")
{
  constexpr static auto _ = std::nullopt;

  CHECK(
    !(UpdateVersion{SemanticVersion{1, 2, 3, _}}
      < UpdateVersion{SemanticVersion{1, 2, 3, _}}));
  CHECK(
    !(UpdateVersion{SemanticVersion{1, 2, 3, _}}
      < UpdateVersion{SemanticVersion{1, 2, 2, _}}));
  CHECK(
    UpdateVersion{SemanticVersion{1, 2, 2, _}}
    < UpdateVersion{SemanticVersion{1, 2, 3, _}});

  CHECK(
    !(UpdateVersion{SemanticVersion{1, 2, 3, 1}}
      < UpdateVersion{SemanticVersion{1, 2, 3, 1}}));
  CHECK(
    UpdateVersion{SemanticVersion{1, 2, 3, 1}}
    < UpdateVersion{SemanticVersion{1, 2, 3, 2}});

  CHECK(
    UpdateVersion{SemanticVersion{1, 2, 3, 1}}
    < UpdateVersion{SemanticVersion{1, 2, 3, _}});
  CHECK(
    !(UpdateVersion{SemanticVersion{1, 2, 3, _}}
      < UpdateVersion{SemanticVersion{1, 2, 3, 2}}));

  CHECK(
    !(UpdateVersion{TemporalVersion{2022, 2, _}}
      < UpdateVersion{TemporalVersion{2022, 2, _}}));
  CHECK(
    !(UpdateVersion{TemporalVersion{2022, 2, _}}
      < UpdateVersion{TemporalVersion{2022, 1, _}}));
  CHECK(
    !(UpdateVersion{TemporalVersion{2022, 2, _}}
      < UpdateVersion{TemporalVersion{2021, 2, _}}));
  CHECK(
    UpdateVersion{TemporalVersion{2022, 2, _}}
    < UpdateVersion{TemporalVersion{2022, 3, _}});
  CHECK(
    UpdateVersion{TemporalVersion{2022, 2, _}}
    < UpdateVersion{TemporalVersion{2023, 1, _}});

  CHECK(
    !(UpdateVersion{TemporalVersion{2022, 2, 1}}
      < UpdateVersion{TemporalVersion{2022, 2, 1}}));
  CHECK(
    UpdateVersion{TemporalVersion{2022, 2, 1}}
    < UpdateVersion{TemporalVersion{2022, 2, 2}});

  CHECK(
    UpdateVersion{TemporalVersion{2022, 2, 1}}
    < UpdateVersion{TemporalVersion{2022, 2, _}});
  CHECK(
    !(UpdateVersion{TemporalVersion{2022, 2, _}}
      < UpdateVersion{TemporalVersion{2022, 2, 1}}));

  CHECK(
    UpdateVersion{SemanticVersion{1, 2, 3, _}}
    < UpdateVersion{TemporalVersion{2022, 2, _}});
  CHECK(
    !(UpdateVersion{TemporalVersion{2022, 2, _}}
      < UpdateVersion{SemanticVersion{1, 2, 3, _}}));
}

TEST_CASE("Update version free functions")
{
  SECTION("parseUpdateVersion")
  {
    using T = std::tuple<QString, std::optional<UpdateVersion>>;

    // clang-format off
    const auto
    [str,           expectedVersion] = GENERATE(values<T>({
    {"",            std::nullopt},
    {"asdf",        std::nullopt},
    {"v2025.1a",    std::nullopt},
    {"v3.2.x",      std::nullopt},
    {"v3.2.1",      SemanticVersion{3, 2, 1}},
    {"v0.1.0",      SemanticVersion{0, 1, 0}},
    {"v0.2.0-RC1",  SemanticVersion{0, 2, 0, 1}},
    {"v2025.1",     TemporalVersion{2025, 1}},
    {"v2025.1-RC2", TemporalVersion{2025, 1, 2}},
    }));
    // clang-format on

    CAPTURE(str);

    CHECK(parseUpdateVersion(str) == expectedVersion);
  }

  SECTION("chooseAsset")
  {
    const auto expectAsset = [](const QList<upd::Asset>& assets, const auto& names) {
#if defined(Q_OS_WIN)
      const auto& expectedName = names[0];
#elif defined(Q_OS_MACOS)
#if defined(__arm64__)
      const auto& expectedName = names[1];
#else
      const auto& expectedName = names[2];
#endif
#else
      const auto& expectedName = names[3];
#endif
      const auto chosen = chooseAsset(assets);
      REQUIRE(chosen != std::nullopt);
      CHECK(chosen->name == expectedName);
    };

    const auto makeAssets = [](const auto& names) {
      // Checksums and upstream TrenchBroom archives come first: they must never be
      // chosen over the SourceBroom archive for this platform.
      auto assets = QList<upd::Asset>{
        {"TrenchBroom-Win64-AMD64-v2025.3-Release.zip", QUrl{}, 0},
        {"TrenchBroom-Linux-x86_64-v2025.3-Release.zip", QUrl{}, 0},
      };
      for (const auto& name : names)
      {
        assets.push_back({name + ".md5", QUrl{}, 0});
      }
      for (const auto& name : names)
      {
        assets.push_back({name, QUrl{}, 0});
      }
      return assets;
    };

    SECTION("with release candidates")
    {
      const auto names = std::array<QString, 4>{
        "SourceBroom-Win64-AMD64-v0.2.0-RC1-alpha.zip",
        "SourceBroom-macOS-arm64-v0.2.0-RC1-alpha.zip",
        "SourceBroom-macOS-x86_64-v0.2.0-RC1-alpha.zip",
        "SourceBroom-Linux-x86_64-v0.2.0-RC1-alpha.zip",
      };
      expectAsset(makeAssets(names), names);
    }

    SECTION("with release versions")
    {
      const auto names = std::array<QString, 4>{
        "SourceBroom-Win64-AMD64-v0.1.0-alpha.zip",
        "SourceBroom-macOS-arm64-v0.1.0-alpha.zip",
        "SourceBroom-macOS-x86_64-v0.1.0-alpha.zip",
        "SourceBroom-Linux-x86_64-v0.1.0-alpha.zip",
      };
      expectAsset(makeAssets(names), names);
    }

    SECTION("without an alpha suffix")
    {
      const auto names = std::array<QString, 4>{
        "SourceBroom-Win64-AMD64-v1.0.0.zip",
        "SourceBroom-macOS-arm64-v1.0.0.zip",
        "SourceBroom-macOS-x86_64-v1.0.0.zip",
        "SourceBroom-Linux-x86_64-v1.0.0.zip",
      };
      expectAsset(makeAssets(names), names);
    }

    SECTION("ignores upstream TrenchBroom archives and checksums")
    {
      const auto assets = QList<upd::Asset>{
        {"TrenchBroom-Win64-AMD64-v2025.3-Release.zip", QUrl{}, 0},
        {"TrenchBroom-macOS-arm64-v2025.3-Release.zip", QUrl{}, 0},
        {"TrenchBroom-macOS-x86_64-v2025.3-Release.zip", QUrl{}, 0},
        {"TrenchBroom-Linux-x86_64-v2025.3-Release.zip", QUrl{}, 0},
        {"SourceBroom-Win64-AMD64-v0.1.0-alpha.zip.md5", QUrl{}, 0},
        {"SourceBroom-Linux-x86_64-v0.1.0-alpha.zip.md5", QUrl{}, 0},
      };
      CHECK(chooseAsset(assets) == std::nullopt);
    }
  }
}

} // namespace tb::ui

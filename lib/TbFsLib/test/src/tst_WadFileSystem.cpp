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

#include "Matchers.h"
#include "TestEnvironment.h"
#include "fs/DiskIO.h"
#include "fs/File.h"
#include "fs/TestEnvironment.h"
#include "fs/TestUtils.h"
#include "fs/TraversalMode.h"
#include "fs/WadFileSystem.h"

#include "kd/result.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <stop_token>
#include <system_error>

#include <catch2/catch_test_macros.hpp>

namespace tb::fs
{
namespace
{

class ObservedWadFileSystem : public WadFileSystem
{
public:
  using WadFileSystem::WadFileSystem;
  std::function<void()> onTraversal;

protected:
  void queryTraversalProgress() const override
  {
    if (onTraversal)
    {
      onTraversal();
    }
  }
};

bool openWadFails(const std::filesystem::path& path)
{
  const auto file = Disk::openFile(path) | kdl::value();
  return createImageFileSystem<WadFileSystem>(file).is_error();
}

} // namespace

TEST_CASE("WadFileSystem")
{
  SECTION("doReadDirectory")
  {
    const auto fsTestPath = getFixtureRoot() / "test/fs/Wad/";

    SECTION("returns an error if the file is smaller than the header size")
    {
      CHECK(openWadFails(fsTestPath / "too_small.wad"));
    }

    SECTION("returns an error for an unrecognized magic")
    {
      CHECK(openWadFails(fsTestPath / "bad_magic.wad"));
    }

    SECTION("returns an error if the declared entry count exceeds the file size")
    {
      CHECK(openWadFails(fsTestPath / "entry_count_too_large.wad"));
    }

    SECTION("returns an error if the directory is out of bounds")
    {
      CHECK(openWadFails(fsTestPath / "directory_out_of_bounds.wad"));
    }

    SECTION("returns an error if an entry is out of bounds")
    {
      CHECK(openWadFails(fsTestPath / "entry_out_of_bounds.wad"));
    }

    SECTION("accepts the wad3 magic")
    {
      // cr8_czg.wad already covers the "wad2" magic; this covers "wad3"
      // independently, since both are valid and the check short-circuits on the
      // first match
      CHECK(!openWadFails(fsTestPath / "wad3_empty.wad"));
    }

    SECTION("skips an entry with an empty name and continues with the next entry")
    {
      const auto fs = openFS<WadFileSystem>(fsTestPath / "skips_empty_entry_name.wad");
      CHECK_THAT(fs->find("", TraversalMode::Flat), MatchesPathsResult({"real.D"}));
    }

    SECTION("reads an entry whose name is not valid UTF-8")
    {
      // https://github.com/TrenchBroom/TrenchBroom/issues/5494
      const auto fs = openFS<WadFileSystem>(fsTestPath / "non_utf8_entry_name.wad");

#ifdef _WIN32
      const auto expectedPath = std::filesystem::path{L"fen\u00EAtreopaque.D"};
#else
      const auto expectedPath = std::filesystem::path{"fen\xEAtreopaque.D"};
#endif
      CHECK_THAT(fs->find("", TraversalMode::Flat), MatchesPathsResult({expectedPath}));
    }
  }

  SECTION("file can be replaced while wad file system exists")
  {
    const auto wadPath = getFixtureRoot() / "test/fs/Wad/cr8_czg.wad";
    const auto copyPath = getFixtureRoot() / "test/fs/Wad/cr8_czg_2.wad";

    REQUIRE_FALSE(std::filesystem::is_regular_file(copyPath));
    REQUIRE_NOTHROW(std::filesystem::copy(wadPath, copyPath));
    REQUIRE(std::filesystem::is_regular_file(copyPath));

    {
      const auto fs = openFS<WadFileSystem>(copyPath);

      auto errorCode = std::error_code{};
      CHECK(std::filesystem::remove(copyPath, errorCode));
      CHECK(errorCode == std::error_code{});
    }

    if (std::filesystem::is_regular_file(copyPath))
    {
      REQUIRE(std::filesystem::remove(copyPath));
    }
  }
}

TEST_CASE("WadFileSystem public cancellation interrupts cached traversal and retries")
{
  constexpr auto count = uint32_t{16};
  auto bytes = std::string{"WAD2"};
  const auto word = [&](const uint32_t value) {
    for (auto shift = 0u; shift < 32; shift += 8)
    {
      bytes += static_cast<char>(value >> shift);
    }
  };
  word(count);
  word(12 + count);
  for (auto index = 0u; index < count; ++index)
  {
    bytes += static_cast<char>('A' + index);
  }
  for (auto index = 0u; index < count; ++index)
  {
    word(12 + index);
    word(1);
    word(1);
    bytes += 'D';
    bytes.append(3, '\0');
    const auto name = "Tex_" + std::to_string(index);
    bytes += name;
    bytes.append(16 - name.size(), '\0');
  }
  auto env = TestEnvironment{};
  env.createFile("owned.wad", bytes);
  const auto file = Disk::openFile(env.dir() / "owned.wad") | kdl::value();
  const auto image = createImageFileSystem<ObservedWadFileSystem>(file) | kdl::value();
  const auto expected = image->find({}, TraversalMode::Recursive);
  REQUIRE(expected.is_success());
  REQUIRE(expected.value().size() == count);
  auto stop = std::stop_source{};
  auto visited = size_t{0};
  auto matched = size_t{0};
  image->onTraversal = [&] {
    if (++visited == 3)
    {
      stop.request_stop();
    }
  };
  const auto cancelled = image->find(
    {},
    TraversalMode::Recursive,
    [&](const auto&, const auto&) {
      ++matched;
      return true;
    },
    stop.get_token());
  REQUIRE(cancelled.is_error());
  CHECK(std::get<Error>(cancelled.error()).msg.find("cancelled") != std::string::npos);
  CHECK(visited == 3);
  CHECK(matched == 0);
  CHECK(
    image->find({}, TraversalMode::Recursive, matchAnyPath, stop.get_token()).is_error());
  CHECK(visited == 3);
  visited = 0;
  auto fresh = std::stop_source{};
  image->onTraversal = [&] { ++visited; };
  CHECK(
    image->find({}, TraversalMode::Recursive, matchAnyPath, fresh.get_token())
    == expected);
  CHECK(visited == count);
  visited = 0;
  CHECK(image->find({}, TraversalMode::Recursive) == expected);
  CHECK(
    image->find({}, TraversalMode::Recursive, matchAnyPath, std::stop_token{})
    == expected);
  CHECK(visited == 0);
  const auto payload = image->openFile("TEX_7.d") | kdl::value();
  CHECK(payload->reader().readString(1) == "H");
  REQUIRE(image->reload().is_success());
  CHECK(
    image->find({}, TraversalMode::Recursive, matchAnyPath, fresh.get_token())
    == expected);
}
} // namespace tb::fs

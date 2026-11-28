/*
 Copyright (C) 2026 ProtoAus
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "fs/TestEnvironment.h"
#include "mdl/VmfFile.h"

#include <charconv>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <variant>

#include <catch2/catch_test_macros.hpp>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace tb::mdl
{
namespace
{
std::string loadBytes(const std::filesystem::path& path)
{
  auto input = std::ifstream{path, std::ios::binary};
  return {std::istreambuf_iterator<char>{input}, std::istreambuf_iterator<char>{}};
}
} // namespace
TEST_CASE("VmfFile atomic saves preserve originals and backups", "[vmf]")
{
  auto env = fs::TestEnvironment{};
  const auto path = env.dir() / "test ramp.vmf";
  const auto original = std::string{"\xef\xbb\xbfworld { \"id\" \"1\" }\r\n"};
  const auto changed = std::string{"world { \"id\" \"2\" }\n"};
  REQUIRE(saveVmfFile(path, original));
  REQUIRE(loadBytes(path) == original);
  CHECK_FALSE(saveVmfFile(path, changed));
  CHECK(loadBytes(path) == original);

  const auto saved = saveVmfFile(path, changed, original);
  REQUIRE(saved);
  REQUIRE(saved.value().backupPath);
  CHECK(loadBytes(path) == changed);
  CHECK(loadBytes(*saved.value().backupPath) == original);
  CHECK_FALSE(saveVmfFile(path, "wrong", original));
  CHECK(loadBytes(path) == changed);
  CHECK(loadBytes(*saved.value().backupPath) == original);

  const auto again = saveVmfFile(path, original, changed);
  REQUIRE(again);
  REQUIRE(again.value().backupPath);
  CHECK(again.value().backupPath != saved.value().backupPath);
  CHECK(loadBytes(*again.value().backupPath) == changed);
  CHECK(loadBytes(*saved.value().backupPath) == original);
}

TEST_CASE("VmfFile refuses unsafe destinations and external changes", "[vmf]")
{
  auto env = fs::TestEnvironment{};
  const auto path = env.dir() / "external.vmf";
  env.createFile(path, "original");
  env.createFile(path, "external edit");
  CHECK_FALSE(saveVmfFile(path, "editor edit", "original"));
  CHECK(env.loadFile(path) == "external edit");
  CHECK_FALSE(saveVmfFile("relative.vmf", "anything"));
  CHECK_FALSE(saveVmfFile(env.dir(), "anything", std::nullopt, true));
  CHECK_FALSE(saveVmfFile(env.dir() / "missing" / "file.vmf", "anything"));
  CHECK_FALSE(saveVmfFile(env.dir() / "deleted.vmf", "anything", "original"));
  CHECK(env.directoryContents(env.dir()).size() == 1);
}

#ifndef _WIN32
TEST_CASE("VmfFile replacement retains ordinary POSIX permissions", "[vmf]")
{
  auto env = fs::TestEnvironment{};
  const auto path = env.dir() / "shared.vmf";
  const auto original = std::string{"world { id 1 }\n"};
  const auto changed = std::string{"world { id 2 }\n"};
  env.createFile(path, original);
  const auto mode = std::filesystem::perms::owner_read
                    | std::filesystem::perms::owner_write
                    | std::filesystem::perms::group_read;
  std::filesystem::permissions(path, mode);
  const auto saved = saveVmfFile(path, changed, original);
  REQUIRE(saved);
  REQUIRE(saved.value().backupPath);
  CHECK(std::filesystem::status(path).permissions() == mode);
  CHECK(loadBytes(path) == changed);
  CHECK(loadBytes(*saved.value().backupPath) == original);

  // Explicit Save As overwrite must retain the destination's mode as well.
  REQUIRE(saveVmfFile(path, original, std::nullopt, true));
  CHECK(std::filesystem::status(path).permissions() == mode);
  const auto fresh = env.dir() / "private.vmf";
  REQUIRE(saveVmfFile(fresh, original));
  CHECK(
    (std::filesystem::status(fresh).permissions()
     & (std::filesystem::perms::group_all | std::filesystem::perms::others_all))
    == std::filesystem::perms::none);
}
#endif

TEST_CASE("VmfFile binary destination comparison retains every byte", "[vmf]")
{
  auto env = fs::TestEnvironment{};
  const auto path = env.dir() / "binary.vmf";
  const auto original = std::string{"before\0after\r\n", 14};
  auto changed = original;
  changed.back() = '!';
  REQUIRE(saveVmfFile(path, original));
  REQUIRE(saveVmfFile(path, changed, original));
  CHECK(loadBytes(path) == changed);
  CHECK_FALSE(saveVmfFile(path, original, original));
  CHECK(loadBytes(path) == changed);
}

// Synthetic byte-I/O only: does not claim VMF parse/render or cold disk latency.
// Set TMPDIR to an owned directory on the filesystem being measured.
TEST_CASE("VmfFile disk I/O profiling opt-in", "[.][vmf][profiling]")
{
  auto mib = size_t{32};
  if (const auto* value = std::getenv("SOURCEBROOM_PROFILE_IO_MIB"))
  {
    const auto text = std::string_view{value};
    const auto [end, error] =
      std::from_chars(text.data(), text.data() + text.size(), mib);
    REQUIRE(error == std::errc{});
    REQUIRE(end == text.data() + text.size());
    REQUIRE(mib >= 1);
    REQUIRE(mib <= 128);
  }
  auto env = fs::TestEnvironment{};
  auto original = std::string(mib * 1024 * 1024, 'x');
  const auto prefix = std::string_view{"world { id 1 }\n// synthetic IO "};
  original.replace(0, prefix.size(), prefix);
  auto changed = original;
  changed.back() = 'y';
  const auto ms = [](const auto begin, const auto end) {
    return std::chrono::duration<double, std::milli>(end - begin).count();
  };
  for (auto sample = 0; sample < 3; ++sample)
  {
    const auto path = env.dir() / ("sample" + std::to_string(sample) + ".vmf");
    const auto start = std::chrono::steady_clock::now();
    REQUIRE(saveVmfFile(path, original));
    const auto created = std::chrono::steady_clock::now();
    const auto unchanged = saveVmfFile(path, original, original);
    REQUIRE(unchanged);
    CHECK_FALSE(unchanged.value().backupPath);
    const auto compared = std::chrono::steady_clock::now();
    const auto saved = saveVmfFile(path, changed, original);
    REQUIRE(saved);
    REQUIRE(saved.value().backupPath);
    const auto replaced = std::chrono::steady_clock::now();
    CHECK(loadBytes(path) == changed);
    CHECK(loadBytes(*saved.value().backupPath) == original);
    CHECK_FALSE(saveVmfFile(path, original, original));
    CHECK(loadBytes(path) == changed);
    std::cout << "VMF_IO bytes=" << original.size() << " sample=" << sample
              << " create_ms=" << ms(start, created)
              << " unchanged_ms=" << ms(created, compared)
              << " replace_ms=" << ms(compared, replaced) << '\n';
  }
}

TEST_CASE("VmfFile unchanged save does not create backups", "[vmf]")
{
  auto env = fs::TestEnvironment{};
  const auto path = env.dir() / "same.vmf";
  env.createFile(path, "same bytes");
  const auto saved = saveVmfFile(path, "same bytes", "same bytes");
  REQUIRE(saved);
  CHECK_FALSE(saved.value().backupPath);
  CHECK(env.directoryContents(env.dir()).size() == 1);
}

#ifdef _WIN32
TEST_CASE("VmfFile long leaf saves", "[vmf]")
{
  auto env = fs::TestEnvironment{};
  const auto parentSize = env.dir().native().size();
  REQUIRE(parentSize < 180);
  const auto stemSize = size_t{248} - parentSize - 1 - 4;
  const auto path = env.dir() / (std::string(stemSize, 'm') + ".vmf");
  const auto freshPath = env.dir() / (std::string(stemSize, 'n') + ".vmf");
  REQUIRE(path.native().size() == 248);
  const auto original = std::string{"world { id 1 }\r\n"};
  const auto changed = std::string{"world { id 2 }\n"};
  {
    auto stream = std::ofstream{path, std::ios::binary};
    stream << original;
  }
  REQUIRE(loadBytes(path) == original);
  const auto saved = saveVmfFile(path, changed, original);
  INFO((saved ? std::string{} : std::get<Error>(saved.error()).msg));
  REQUIRE(saved);
  REQUIRE(saved.value().backupPath);
  CHECK(saved.value().backupPath->parent_path() == env.dir());
  CHECK(loadBytes(path) == changed);
  CHECK(loadBytes(*saved.value().backupPath) == original);
  REQUIRE(saveVmfFile(freshPath, original));
  CHECK(loadBytes(freshPath) == original);
  CHECK(loadBytes(path) == changed);
  CHECK_FALSE(saveVmfFile(path, "unapproved", original));
  CHECK(loadBytes(path) == changed);
  CHECK(loadBytes(*saved.value().backupPath) == original);
}

TEST_CASE("VmfFile long parent saves", "[vmf]")
{
  auto env = fs::TestEnvironment{};
  auto parent = env.dir();
  while (parent.native().size() < 232)
  {
    parent /= "deep";
  }
  REQUIRE(std::filesystem::create_directories(parent));
  const auto extendedParent = std::filesystem::path{L"\\\\?\\" + parent.native()};
  const auto cleanup = kdl::invoke_later{[&]() {
    // TestEnvironment's legacy remove_all cannot remove an over-limit backup.
    auto ec = std::error_code{};
    std::filesystem::remove_all(extendedParent, ec);
  }};
  const auto path = parent / "new.vmf";
  REQUIRE(path.native().size() < MAX_PATH); // The destination itself is valid.
  const auto original = std::string{"world { id 1 }\r\n"};
  const auto changed = std::string{"world { id 2 }\n"};
  const auto fresh = saveVmfFile(path, original);
  INFO((fresh ? std::string{} : std::get<Error>(fresh.error()).msg));
  REQUIRE(fresh); // Its generated temporary sibling is longer than MAX_PATH.
  CHECK(loadBytes(path) == original);
  CHECK_FALSE(saveVmfFile(path, "unapproved"));
  CHECK_FALSE(saveVmfFile(path, "stale", "not the original"));
  const auto saved = saveVmfFile(path, changed, original);
  INFO((saved ? std::string{} : std::get<Error>(saved.error()).msg));
  REQUIRE(saved);
  REQUIRE(saved.value().backupPath);
  CHECK(saved.value().backupPath->parent_path() == parent);
  const auto backup = std::filesystem::path{L"\\\\?\\" + saved.value().backupPath->native()};
  CHECK(loadBytes(backup) == original);
  CHECK(loadBytes(path) == changed);
  const auto unchanged = saveVmfFile(path, changed, changed);
  REQUIRE(unchanged);
  CHECK_FALSE(unchanged.value().backupPath);
  const auto missingParent = parent / "missing" / "no.vmf";
  CHECK_FALSE(saveVmfFile(missingParent, original));
  CHECK_FALSE(std::filesystem::exists(missingParent.parent_path()));
  for (const auto& child : std::filesystem::directory_iterator{parent})
  {
    CHECK(child.path().extension() != ".tmp");
  }
}

TEST_CASE("VmfFile failed atomic promotion retains original and recovery file", "[vmf]")
{
  auto env = fs::TestEnvironment{};
  const auto path = env.dir() / "locked.vmf";
  env.createFile(path, "original");
  const auto handle = CreateFileW(
    path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
  REQUIRE(handle != INVALID_HANDLE_VALUE);
  const auto close = kdl::invoke_later{[&]() { CloseHandle(handle); }};
  const auto saved = saveVmfFile(path, "changed", "original");
  CHECK_FALSE(saved);
  CHECK(env.loadFile(path) == "original");
  CHECK(env.directoryContents(env.dir()).size() >= 2);
}
#endif
} // namespace tb::mdl

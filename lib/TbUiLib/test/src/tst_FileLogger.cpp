/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <QDir>
#include <QTemporaryDir>

#include "base/Logger.h"
#include "ui/FileLogger.h"
#include "ui/QPathUtils.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include <catch2/catch_test_macros.hpp>

namespace tb::ui
{
namespace
{
// Raw bytes, so that NUL holes show, without the carriage returns that a text-mode
// log has on Windows.
std::string readFile(const std::filesystem::path& path)
{
  auto stream = std::ifstream{path, std::ios::binary};
  auto contents =
    std::string{std::istreambuf_iterator<char>{stream}, std::istreambuf_iterator<char>{}};
  std::erase(contents, '\r');
  return contents;
}
} // namespace

TEST_CASE("FileLogger")
{
  auto directory = QTemporaryDir{QDir::currentPath() + "/owned-log-XXXXXX"};
  REQUIRE(directory.isValid());
  const auto path = pathFromQString(directory.path()) / "nested" / "SourceBroom.log";

  SECTION("starts a fresh log")
  {
    std::filesystem::create_directories(path.parent_path());
    {
      auto previous = std::ofstream{path};
      previous << "previous session\n";
    }
    auto logger = FileLogger{path};
    logger.log(LogLevel::Info, "this session");
    CHECK(readFile(path) == "this session\n");
  }

  SECTION("a second writer appends instead of leaving a hole")
  {
    // Seen on Linux: a test run truncated the log while the editor kept writing at
    // its old offset, filling the crash report's copy with NUL bytes.
    auto first = FileLogger{path};
    first.log(LogLevel::Info, "a long line from the first instance");
    auto second = FileLogger{path};
    second.log(LogLevel::Info, "second");
    first.log(LogLevel::Info, "first again");

    const auto contents = readFile(path);
    CHECK(std::ranges::count(contents, '\0') == 0);
    CHECK(contents == "second\nfirst again\n");
  }
}

} // namespace tb::ui

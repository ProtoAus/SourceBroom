/*
 Copyright (C) 2020 Kristian Duske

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


#include "ui/CatchConfig.h"
#include "ui/SystemPaths.h"

#include <catch2/catch_test_macros.hpp>

namespace tb::ui
{

TEST_CASE("SystemPaths")
{
  SECTION("Portable flag begins false")
  {
    CHECK(SystemPaths::isPortable() == false);
  }

  SECTION("Portable flag is changed by setPortable")
  {
    CHECK(SystemPaths::isPortable() == false);
    SystemPaths::setPortable();
    CHECK(SystemPaths::isPortable() == true);
    // cleanup
    SystemPaths::setPortable(false);
  }

  SECTION("userDataDirectory is changed by setPortable")
  {
    auto initialDataDir = SystemPaths::userDataDirectory().string();
    SystemPaths::setPortable();
    CHECK(SystemPaths::userDataDirectory() != initialDataDir);
    // cleanup
    SystemPaths::setPortable(false);
  }

  SECTION("an override redirects the log and games but not portable mode")
  {
    const auto runnerDirectory = SystemPaths::userDataDirectory();
    // The test runner itself must not use the owner's directory.
    CHECK(runnerDirectory.filename() == "user-data");

    const auto overridden = std::filesystem::path{"owned"} / "data";
    SystemPaths::setUserDataDirectoryOverride(overridden);
    CHECK(SystemPaths::userDataDirectory() == overridden);
    CHECK(SystemPaths::logFilePath() == overridden / "SourceBroom.log");
    CHECK(SystemPaths::userGamesDirectory() == overridden / "games");
    SystemPaths::setPortable();
    CHECK(SystemPaths::userDataDirectory() != overridden);
    SystemPaths::setPortable(false);

    SystemPaths::setUserDataDirectoryOverride(runnerDirectory);
    CHECK(SystemPaths::userDataDirectory() == runnerDirectory);
  }
}

} // namespace tb::ui

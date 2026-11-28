/*
 Copyright (C) 2010 Kristian Duske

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

#define CATCH_CONFIG_RUNNER

#include <QApplication>
#include <QDir>
#include <QSettings>
#include <QSurfaceFormat>
#include <QTemporaryDir>

#include "TestPreferenceStore.h"
#include "base/PreferenceManager.h"
#include "ui/FileLogger.h"
#include "ui/QPathUtils.h"
#include "ui/SystemPaths.h"

#include "kd/contracts.h"
#include "kd/k.h"

#include <catch2/catch_session.hpp>
#include <catch2/catch_test_macros.hpp>

namespace
{
// for release builds, ensure generates a crash report
void contractViolated(
  const std::string_view file,
  const int line,
  const std::string_view type,
  const std::string_view condition)
{
  const auto reason =
    fmt::format("{} line {}: {} '{}' failed", file, line, type, condition);
  FAIL(reason);
}

} // namespace

int main(int argc, char** argv)
{
  kd::set_contract_violation_handler(contractViolated);

  // Default QSettings (including RecentDocuments) must never use owner preferences.
  // Keep the owned directory alive until QApplication and all tests are destroyed.
  auto settingsDirectory = QTemporaryDir{QDir::currentPath() + "/owned-ui-XXXXXX"};
  if (!settingsDirectory.isValid())
  {
    return 2;
  }
  struct RestoreSettingsFormat
  {
    QSettings::Format previous = QSettings::defaultFormat();
    ~RestoreSettingsFormat() { QSettings::setDefaultFormat(previous); }
  } restoreSettingsFormat;
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(
    QSettings::IniFormat, QSettings::UserScope, settingsDirectory.path() + "/user");
  QSettings::setPath(
    QSettings::IniFormat, QSettings::SystemScope, settingsDirectory.path() + "/system");

  // Needs to be set for the QSettings instance used by RecentDocuments
  QApplication::setApplicationName("TrenchBroom");
  QApplication::setOrganizationName("");
  QApplication::setOrganizationDomain("io.github.trenchbroom");

  // Nor may tests write the owner's log, crash reports or read their game configs.
  tb::ui::SystemPaths::setUserDataDirectoryOverride(
    tb::ui::pathFromQString(settingsDirectory.path()) / "user-data");

  tb::PreferenceManager::createInstance(
    std::make_unique<tb::TestPreferenceStore>(), K(saveInstantly));

  // Match the production entry point: browser dialogs in distinct top-level
  // windows must share the ShaderManager's programs and uploaded resources.
  auto format = QSurfaceFormat{};
  format.setRenderableType(QSurfaceFormat::OpenGL);
  format.setVersion(2, 1);
  format.setProfile(QSurfaceFormat::CompatibilityProfile);
  format.setDepthBufferSize(24);
  format.setAlphaBufferSize(0);
  format.setSamples(4);
  QSurfaceFormat::setDefaultFormat(format);
  QApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
  auto app = QApplication{argc, argv};

  const auto result = Catch::Session().run(argc, argv);
  // The redirected log lives in settingsDirectory, which is removed when main returns
  // while the logger itself lives longer. Windows cannot remove an open file.
  tb::ui::FileLogger::closeInstance();
  return result;
}

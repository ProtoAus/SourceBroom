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

#include "ui/UpdateConfig.h"

#include <QDir>                      // IWYU pragma: keep
#include <QFile>                     // IWYU pragma: keep
#include <QFileInfo>                 // IWYU pragma: keep
#include <QNtfsPermissionCheckGuard> // IWYU pragma: keep
#include <QProcess>
#include <QtSystemDetection>

#include "base/Macros.h" // IWYU pragma: keep
#include "base/PreferenceManager.h"
#include "prefs/Preferences.h"
#include "ui/GetVersion.h"
#include "ui/QPathUtils.h"
#include "ui/SystemPaths.h"
#include "ui/UpdateVersion.h"
#include "update/InstallUpdate.h"
#include "update/Unzip.h"
#include "update/UpdateController.h" // IWYU pragma: keep

#include <cstdlib>
#include <filesystem>
#include <string_view> // IWYU pragma: keep

namespace tb::ui
{
namespace
{

// Only packaged SourceBroom builds update themselves, and only from SourceBroom's own
// GitHub releases (see makeUpdateConfig): never from upstream TrenchBroom.
bool shouldEnableUpdating()
{
  if (SystemPaths::isPortable())
  {
    return false;
  }

#if defined(Q_OS_WIN)
  return SystemPaths::appFile().filename() == "SourceBroom.exe";
#elif defined(Q_OS_MACOS)
  return SystemPaths::appFile().filename() == "SourceBroom";
#else
  return SystemPaths::appImageFile() != std::nullopt;
#endif
}

auto getScriptPath()
{
#if defined(Q_OS_WIN)
  return SystemPaths::findResourceFile(
    std::filesystem::path{"update/install_update.bat"});
#else
  return SystemPaths::findResourceFile(std::filesystem::path{"update/install_update.sh"});
#endif
}

std::optional<std::filesystem::path> getAppFolderPath()
{
#if defined(Q_OS_WIN)
  return SystemPaths::appDirectory();
#elif defined(Q_OS_MACOS)
  return SystemPaths::appDirectory().parent_path().parent_path();
#else
  return SystemPaths::appImageFile();
#endif
}

[[maybe_unused]] bool checkPathWritable(const std::filesystem::path& path)
{
  auto info = QFileInfo{path};
  if (info.exists() && !info.isWritable())
  {
    return false;
  }

  auto dir = info.dir();
  do
  {
    auto dirInfo = QFileInfo{};
    if (dirInfo.exists() && !dirInfo.isWritable())
    {
      return false;
    }
  } while (dir.cdUp());

  return true;
}

bool getRequiresAdminPrivileges([[maybe_unused]] const std::filesystem::path& targetPath)
{
#if defined(Q_OS_WIN)
  // enable NTFS permission checks:
  const auto permissionGuard = QNtfsPermissionCheckGuard{};
  Q_ASSERT(qAreNtfsPermissionChecksEnabled());

  return !checkPathWritable(targetPath);
#else
  return false;
#endif
}

auto getRelativeAppPath()
{
#if defined(Q_OS_WIN)
  return std::filesystem::path{"SourceBroom.exe"};
#elif defined(Q_OS_MACOS)
  return std::filesystem::path{"Contents/MacOS/SourceBroom"};
#else
  return std::filesystem::path{};
#endif
}

auto getWorkDirPath()
{
  return SystemPaths::tempDirectory() / "SourceBroom-update";
}

auto getLogFilePath()
{
  return SystemPaths::userDataDirectory() / "SourceBroom-update.log";
}

auto makeCheckForUpdates(const UpdateVersion& currentVersion)
{
  return [currentVersion](auto& updateController) {
    updateController.template checkForUpdates<UpdateVersion>(
      currentVersion,
      pref(Preferences::IncludePreReleaseUpdates),
      pref(Preferences::IncludeDraftReleaseUpdates),
      parseUpdateVersion,
      describeUpdateVersion,
      chooseAsset);
  };
}

auto prepareUpdate(
  const QString& downloadedUpdatePath, const upd::UpdateConfig& updateConfig)
{
#if defined(Q_OS_WIN)
  return upd::unzip(
           downloadedUpdatePath,
           updateConfig.workDirPath + "/SourceBroom",
           updateConfig.logFilePath)
           ? std::optional{updateConfig.workDirPath + "/SourceBroom"}
           : std::nullopt;
#elif defined(Q_OS_MACOS)
  return upd::unzip(
           downloadedUpdatePath, updateConfig.workDirPath, updateConfig.logFilePath)
           ? std::optional{updateConfig.workDirPath + "/SourceBroom.app"}
           : std::nullopt;
#elif defined(Q_OS_LINUX)
  if (!upd::unzip(
        downloadedUpdatePath, updateConfig.workDirPath, updateConfig.logFilePath))
  {
    return std::optional<QString>{};
  }

  // The replacement AppImage is moved over the running one and then started, so it
  // must be executable even if the extraction tool dropped the archive's mode bits.
  const auto appImagePath = updateConfig.workDirPath + "/SourceBroom.AppImage";
  auto appImage = QFile{appImagePath};
  if (
    !appImage.exists()
    || !appImage.setPermissions(
      appImage.permissions() | QFileDevice::ExeOwner | QFileDevice::ExeGroup
      | QFileDevice::ExeOther))
  {
    return std::optional<QString>{};
  }
  return std::optional{appImagePath};
#endif
}

auto installUpdate(
  const QString& preparedUpdatePath,
  const upd::UpdateConfig& updateConfig,
  const bool restartApp)
{
  return upd::installUpdate(
    updateConfig.updateScriptPath,
    updateConfig.appFolderPath,
    preparedUpdatePath,
    updateConfig.relativeAppPath,
    updateConfig.workDirPath,
    updateConfig.logFilePath,
    updateConfig.requiresAdminPrivileges,
    restartApp);
}

} // namespace

std::optional<upd::UpdateConfig> makeUpdateConfig()
{
  if (!shouldEnableUpdating())
  {
    return std::nullopt;
  }

  // Builds without a SourceBroom release tag in their history report version 0.0.0 and
  // cannot tell whether a release is newer.
  const auto currentVersion = parseUpdateVersion(QString{"v%1"}.arg(getBuildVersion()));
  if (!currentVersion || *currentVersion == UpdateVersion{SemanticVersion{0, 0, 0}})
  {
    return std::nullopt;
  }

  const auto appFolderPath = getAppFolderPath();
  if (!appFolderPath)
  {
    return std::nullopt;
  }

  auto checkForUpdates = makeCheckForUpdates(*currentVersion);

  const auto scriptPath = getScriptPath();
  const auto relativeAppPath = getRelativeAppPath();
  const auto workDirPath = getWorkDirPath();
  const auto logFilePath = getLogFilePath();

  const auto requiresAdminPrivileges = getRequiresAdminPrivileges(*appFolderPath);

  return upd::UpdateConfig{
    std::move(checkForUpdates),
    std::move(prepareUpdate),
    std::move(installUpdate),

    "ProtoAus",
    "SourceBroom",
    pathAsQPath(scriptPath),
    pathAsQPath(*appFolderPath),
    requiresAdminPrivileges,
    pathAsQPath(relativeAppPath),
    pathAsQPath(workDirPath),
    pathAsQPath(logFilePath),
  };
}

} // namespace tb::ui

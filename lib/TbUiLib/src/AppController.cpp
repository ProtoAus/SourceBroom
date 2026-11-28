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

#include "ui/AppController.h"

#include <QDesktopServices>
#include <QFileDialog>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLFunctions_2_1>
#include <QPushButton>
#include <QScopeGuard>
#include <QScopedValueRollback>
#include <QSurfaceFormat>
#include <QTimer>

#include "base/Logger.h"
#include "base/PreferenceManager.h"
#include "fs/DiskIO.h"
#include "fs/PathInfo.h"
#include "gl/FontManager.h"
#include "gl/GlManager.h"
#include "gl/ResourceManager.h"
#include "gl/VboManager.h"
#include "mdl/EnvironmentConfig.h"
#include "mdl/GameManager.h"
#include "mdl/MapHeader.h"
#include "mdl/MapLoadContext.h"
#include "mdl/VmfScene.h"
#include "prefs/Preferences.h"
#include "ui/AboutDialog.h"
#include "ui/ActionManager.h"
#include "ui/CrashDialog.h"
#include "ui/FileDialogDefaultDir.h"
#include "ui/GameDialog.h"
#include "ui/GlFunctions.h"
#include "ui/GlQt.h"
#include "ui/MapDocument.h"
#include "ui/MapWindow.h"
#include "ui/MapWindowManager.h"
#include "ui/PreferenceDialog.h"
#include "ui/QPathUtils.h"
#include "ui/RecentDocuments.h"
#include "ui/SystemPaths.h"
#include "ui/UpdateConfig.h"
#include "ui/WelcomeWindow.h"
#include "update/QtHttpClient.h"
#include "update/Updater.h"

#include "kd/const_overload.h"
#include "kd/contracts.h"
#include "kd/filesystem_utils.h"
#include "kd/path_utils.h"
#include "kd/ranges/contains.h"
#include "kd/ranges/join_with_view.h"
#include "kd/ranges/to.h"
#include "kd/task_manager.h"
#include "kd/unpack.h"

#include <fmt/format.h>
#include <fmt/ostream.h>
#include <fmt/std.h>

#include <chrono>

namespace tb::ui
{
namespace
{

auto createEnvironmentConfig()
{
  return std::make_unique<mdl::EnvironmentConfig>(mdl::EnvironmentConfig{
    .appFolderPath = SystemPaths::appDirectory(),
    .userDataFolderPath = SystemPaths::userDataDirectory(),
    .tempFolderPath = SystemPaths::tempDirectory(),
    .defaultAssetFolderPaths =
      SystemPaths::findResourceDirectories(std::filesystem::path{"defaults"}),
  });
}

auto createGameManager()
{
  using namespace std::string_literals;

  return mdl::initializeGameManager(
           ui::SystemPaths::findResourceDirectories("games"),
           ui::SystemPaths::userGamesDirectory())
         | kdl::transform([](auto gameManager, const auto& warnings) {
             if (!warnings.empty())
             {
               const auto body =
                 warnings
                 | std::views::transform(
                   kdl::unpack([](const auto& path, const auto& warning) {
                     return fmt::format("<b>{}</b><br>{}", path.string(), warning);
                   }))
                 | kdl::views::join_with("<br><br>"s) | kdl::ranges::to<std::string>();

               auto messageBox = QMessageBox{};
               messageBox.setIcon(QMessageBox::Warning);
               messageBox.setStandardButtons(QMessageBox::Ok);
               messageBox.setWindowTitle("TrenchBroom");
               messageBox.setText("Some game configurations could not be loaded.");
               messageBox.setInformativeText(QString::fromStdString(body));

               messageBox.exec();
             }

             return std::make_unique<mdl::GameManager>(std::move(gameManager));
           });
}

auto createMapWindowManager(AppController& appController)
{
  return new MapWindowManager{appController, AppController::useSDI};
}

auto createRecentDocuments(QObject* parent)
{
  auto checkRecentDocument = [](const auto& path) {
    auto ec = std::error_code{};
    return std::filesystem::is_regular_file(path, ec) && !ec;
  };

  return new RecentDocuments{10, std::move(checkRecentDocument), parent};
}

std::optional<std::tuple<std::string, mdl::MapFormat>> detectOrQueryGameAndFormat(
  AppController& appController, const std::filesystem::path& path)
{
  return kdl::with_istream(path, mdl::readMapHeader)
         | kdl::transform(
           kdl::unpack(
             [&](auto gameName, auto mapFormat)
               -> std::optional<std::tuple<std::string, mdl::MapFormat>> {
               if (kdl::path_to_lower(path.extension()) == ".vmf")
               {
                 mapFormat = mdl::MapFormat::SourceVMF;
               }
               const auto& gameManager = appController.gameManager();
               const auto gameList = gameManager.gameInfos()
                                     | std::views::transform([](const auto& gameInfo) {
                                         return gameInfo.gameConfig.name;
                                       })
                                     | kdl::ranges::to<std::vector>();

               if (
                 gameName == std::nullopt || !kdl::ranges::contains(gameList, *gameName)
                 || mapFormat == mdl::MapFormat::Unknown)
               {
                 auto queriedGameNameAndMapFormat = GameDialog::showOpenDocumentDialog(
                   appController, nullptr, mapFormat == mdl::MapFormat::SourceVMF);
                 if (!queriedGameNameAndMapFormat)
                 {
                   return std::nullopt;
                 }

                 std::tie(gameName, mapFormat) = *queriedGameNameAndMapFormat;
               }

               return std::tuple{std::move(*gameName), mapFormat};
             }))
         | kdl::transform_error([](const auto&) { return std::nullopt; }) | kdl::value();
}

} // namespace

AppController::AppController(
  std::unique_ptr<kdl::task_manager> taskManager,
  std::unique_ptr<mdl::EnvironmentConfig> environmentConfig,
  std::unique_ptr<mdl::GameManager> gameManager)
  : m_taskManager{std::move(taskManager)}
  , m_environmentConfig{std::move(environmentConfig)}
  , m_gameManager{std::move(gameManager)}
  , m_glManager{std::make_unique<gl::GlManager>(
      [](const auto& path) { return SystemPaths::findResourceFile(path); })}
  , m_networkManager{new QNetworkAccessManager{this}}
  , m_reloadRecentDocumentsTimer{new QTimer{this}}
  , m_processResourcesTimer{new QTimer{this}}
  , m_httpClient{new upd::QtHttpClient{*m_networkManager}}
  , m_updater{new upd::Updater{*m_httpClient, makeUpdateConfig(), this}}
  , m_mapWindowManager{createMapWindowManager(*this)}
  , m_recentDocuments{createRecentDocuments(this)}
  , m_actionManager{std::make_unique<ActionManager>()}
  , m_welcomeWindow{std::make_unique<WelcomeWindow>(*this)}
  , m_aboutDialog{std::make_unique<AboutDialog>(*this)}
{
  using namespace std::chrono_literals;

  connectObservers();

  m_reloadRecentDocumentsTimer->start(1s);
  m_processResourcesTimer->start(20ms);
}

Result<std::unique_ptr<AppController>> AppController::create()
{
  return createGameManager() | kdl::transform([&](auto gameManager) {
           auto taskManager =
             std::make_unique<kdl::task_manager>(std::thread::hardware_concurrency());
           auto environmentConfig = createEnvironmentConfig();

           return std::make_unique<AppController>(
             std::move(taskManager),
             std::move(environmentConfig),
             std::move(gameManager));
         });
}

AppController::~AppController()
{
  processGlResources();
}

kdl::task_manager& AppController::taskManager()
{
  return *m_taskManager;
}

gl::GlManager& AppController::glManager()
{
  return *m_glManager;
}

const mdl::EnvironmentConfig& AppController::environmentConfig() const
{
  return *m_environmentConfig;
}

mdl::GameManager& AppController::gameManager()
{
  return *m_gameManager;
}

upd::Updater& AppController::updater()
{
  return *m_updater;
}

MapWindowManager& AppController::mapWindowManager()
{
  return *m_mapWindowManager;
}

const RecentDocuments& AppController::recentDocuments() const
{
  return *m_recentDocuments;
}

RecentDocuments& AppController::recentDocuments()
{
  return KDL_CONST_OVERLOAD(recentDocuments());
}

ActionManager& AppController::actionManager()
{
  return *m_actionManager;
}

void AppController::askForAutoUpdates()
{
  // Only release packages update themselves from SourceBroom's GitHub releases (see
  // makeUpdateConfig); development and portable builds are never asked.
  if (!pref(Preferences::AskForAutoUpdates) || !makeUpdateConfig())
  {
    return;
  }

  auto& prefs = PreferenceManager::instance();

  const auto enableAutoCheck =
    QMessageBox::question(
      nullptr,
      "SourceBroom",
      tr(
        R"(SourceBroom can check GitHub for new releases when it starts. Would you like to enable this now?)"),
      QMessageBox::Yes | QMessageBox::No)
    == QMessageBox::Yes;

  prefs.set(Preferences::AutoCheckForUpdates, enableAutoCheck);
  prefs.set(Preferences::AskForAutoUpdates, false);
  prefs.saveChanges();
}

void AppController::triggerAutoUpdateCheck()
{
  if (pref(Preferences::AutoCheckForUpdates))
  {
    m_updater->checkForUpdates();
  }
}

bool AppController::newDocument()
{
  if (m_openingDocument)
  {
    return false;
  }
  const auto gameNameAndMapFormat = GameDialog::showNewDocumentDialog(*this);
  if (!gameNameAndMapFormat)
  {
    return false;
  }

  const auto [gameName, mapFormat] = *gameNameAndMapFormat;
  const auto* gameInfo = gameManager().gameInfo(gameName);
  contract_assert(gameInfo != nullptr);

  return m_mapWindowManager->createDocument(
           *gameInfo,
           mapFormat,
           mapFormat == mdl::MapFormat::SourceVMF
             ? vm::
                 bbox3d{-mdl::VmfScene::PreviewWorldExtent, mdl::VmfScene::PreviewWorldExtent}
             : MapDocument::DefaultWorldBounds)
         | kdl::transform([&]() {
             m_welcomeWindow->close();
             return true;
           })
         | kdl::transform_error([&](const auto& e) {
             QMessageBox::critical(
               nullptr, "TrenchBroom", e.msg.c_str(), QMessageBox::Ok);
             return false;
           })
         | kdl::value();
}

void AppController::openDocument()
{
  const auto pathStr = QFileDialog::getOpenFileName(
    nullptr,
    tr("Open Map"),
    fileDialogDefaultDirectory(FileDialogDir::Map),
    "Map files (*.vmf *.map);;Any files (*.*)");

  if (const auto path = pathFromQString(pathStr); !path.empty())
  {
    updateFileDialogDefaultDirectoryWithFilename(FileDialogDir::Map, pathStr);
    openDocument(path);
  }
}

bool AppController::openDocument(const std::filesystem::path& path)
{
  // Source loading pumps events for existing documents. Reject recursive OS file
  // opens rather than publishing a second candidate while the first is unfinished.
  if (m_openingDocument)
  {
    return false;
  }
  const auto opening = QScopedValueRollback<bool>{m_openingDocument, true};
  // if std::filesystem::absolute fails, the file won't be found and we'll log it later
  auto ec = std::error_code{};
  auto absPath =
    path.is_absolute() ? path : std::filesystem::absolute(path, ec).lexically_normal();

  const auto checkFileExists = [&]() {
    return fs::Disk::pathInfo(absPath) == fs::PathInfo::File
             ? Result<void>{}
             : Result<void>{Error{fmt::format("{} not found", path)}};
  };

  return checkFileExists() | kdl::or_else([&](const auto& e) {
           m_recentDocuments->removePath(absPath);
           return Result<void>{e};
         })
         | kdl::and_then([&]() {
             const auto gameNameAndMapFormat = detectOrQueryGameAndFormat(*this, absPath);
             if (!gameNameAndMapFormat)
             {
               return Result<bool>{false};
             }

             const auto [gameName, mapFormat] = *gameNameAndMapFormat;
             const auto* gameInfo = gameManager().gameInfo(gameName);
             contract_assert(gameInfo != nullptr);

             const auto nativeVmf = mapFormat == mdl::MapFormat::SourceVMF
                                    || kdl::path_to_lower(absPath.extension()) == ".vmf";
             const auto bounds =
               nativeVmf
                 ? vm::
                     bbox3d{-mdl::VmfScene::PreviewWorldExtent, mdl::VmfScene::PreviewWorldExtent}
                 : MapDocument::DefaultWorldBounds;
             auto loaded =
               m_mapWindowManager->loadDocument(*gameInfo, mapFormat, bounds, absPath);
             if (nativeVmf && loaded.is_error())
             {
               // error() returns a variant by value; retain an owning message copy.
               const auto reason = std::get<Error>(loaded.error()).msg;
               if (reason.starts_with("Native VMF load refused:"))
               {
                 auto prompt = QMessageBox{
                   QMessageBox::Warning,
                   tr("Native VMF compatibility preview"),
                   QString::fromStdString(reason)
                     + tr(
                       "\n\nOpen a READ-ONLY, possibly partial compatibility preview?\n"
                       "Native IDs, UVs and geometry will NOT be repaired. Failed solids "
                       "may be absent and will be counted and labelled.\n\n"
                       "Editing, normal saving, exporting and compiling are disabled. "
                       "Only an unchanged native copy to a new file is permitted."),
                   QMessageBox::Cancel,
                   m_mapWindowManager->topMapWindow()};
                 auto* previewButton = prompt.addButton(
                   tr("Open read-only preview"), QMessageBox::AcceptRole);
                 prompt.setDefaultButton(QMessageBox::Cancel);
                 prompt.setEscapeButton(QMessageBox::Cancel);
                 prompt.exec();
                 if (prompt.clickedButton() != previewButton)
                 {
                   return Result<bool>{false};
                 }
                 loaded = m_mapWindowManager->loadDocument(
                   *gameInfo, mapFormat, bounds, absPath, true);
               }
             }
             if (loaded.is_error()
                 && std::get<Error>(loaded.error()).msg == mdl::MapLoadCancelledMessage)
             {
               return Result<bool>{false};
             }
             return loaded | kdl::transform([&]() {
                      m_welcomeWindow->close();
                      return true;
                    });
           })
         | kdl::transform_error([&](const auto& e) {
             QMessageBox::critical(
               nullptr, "TrenchBroom", e.msg.c_str(), QMessageBox::Ok);
             return false;
           })
         | kdl::value();
}

void AppController::showWelcomeWindow()
{
  m_welcomeWindow->show();
  m_welcomeWindow->raise();
}

void AppController::showManual()
{
  const auto manualPath = SystemPaths::findResourceFile("manual/index.html");
  const auto manualPathUrl = QUrl::fromLocalFile(pathAsQString(manualPath));
  QDesktopServices::openUrl(manualPathUrl);
}

void AppController::showPreferences()
{
  auto* topMapWindow = mapWindowManager().topMapWindow();
  auto* topDocument = topMapWindow ? &topMapWindow->document() : nullptr;

  auto dialog = PreferenceDialog{*this, topDocument};
  dialog.exec();
}

void AppController::showAboutDialog()
{
  m_aboutDialog->show();
  m_aboutDialog->raise();
}

void AppController::debugShowCrashReportDialog()
{
  const auto reportPath = ui::SystemPaths::userDataDirectory() / "crashreport.txt";
  const auto mapPath = ui::SystemPaths::userDataDirectory() / "crashreport.map";
  const auto logPath = ui::SystemPaths::userDataDirectory() / "crashreport.log";

  auto dialog = CrashDialog{"Debug crash", reportPath, mapPath, logPath};
  dialog.exec();
}

void AppController::connectObservers()
{
  connect(
    m_recentDocuments,
    &RecentDocuments::loadDocument,
    this,
    [this](const std::filesystem::path& path) { openDocument(path); });
  connect(
    m_reloadRecentDocumentsTimer,
    &QTimer::timeout,
    m_recentDocuments,
    &RecentDocuments::reload);
  connect(
    m_processResourcesTimer, &QTimer::timeout, this, &AppController::processGlResources);
}

void AppController::processGlResources()
{
  using namespace std::chrono_literals;
  const auto start = m_profileGlResources ? std::chrono::steady_clock::now()
                                          : std::chrono::steady_clock::time_point{};
  if (m_profileGlResources)
  {
    ++m_glResourceDiagnostics.callbacks;
    m_glResourceDiagnostics.lastProcess = {};
    m_glResourceDiagnostics.lastContextElapsed = {};
    m_glResourceDiagnostics.lastCleanupElapsed = {};
  }
  const auto finishProfile = qScopeGuard([&] {
    if (m_profileGlResources)
    {
      m_glResourceDiagnostics.uploads += m_glResourceDiagnostics.lastProcess.uploads;
      m_glResourceDiagnostics.uploadBytes +=
        m_glResourceDiagnostics.lastProcess.uploadBytes;
      m_glResourceDiagnostics.lastElapsed = std::chrono::steady_clock::now() - start;
      m_glResourceDiagnostics.maxElapsed =
        std::max(m_glResourceDiagnostics.maxElapsed, m_glResourceDiagnostics.lastElapsed);
      m_glResourceDiagnostics.maxUploadElapsed = std::max(
        m_glResourceDiagnostics.maxUploadElapsed,
        m_glResourceDiagnostics.lastProcess.maxUploadElapsed);
      m_glResourceDiagnostics.maxNotificationElapsed = std::max(
        m_glResourceDiagnostics.maxNotificationElapsed,
        m_glResourceDiagnostics.lastProcess.notificationElapsed);
      m_glResourceDiagnostics.maxContextElapsed = std::max(
        m_glResourceDiagnostics.maxContextElapsed,
        m_glResourceDiagnostics.lastContextElapsed);
      m_glResourceDiagnostics.maxCleanupElapsed = std::max(
        m_glResourceDiagnostics.maxCleanupElapsed,
        m_glResourceDiagnostics.lastCleanupElapsed);
    }
  });
  if (!m_glManager->initialized())
  {
    return;
  }
  // Keep polling atomic demand and ownership retirement, but do not activate a
  // context unless resources or either deferred destruction queue need work.
  if (
    !m_glManager->resourceManager().needsProcessing()
    && !m_glManager->vboManager().hasPendingDestruction()
    && !m_glManager->fontManager().hasPendingDestruction())
  {
    if (m_profileGlResources)
    {
      ++m_glResourceDiagnostics.idleCallbacks;
    }
    return;
  }
  auto taskRunner = [&](auto task) { return taskManager().run_task(std::move(task)); };
  auto errorHandler = [&](const auto&, const auto& error) {
    if (auto* topWindow = mapWindowManager().topMapWindow())
    {
      topWindow->logger().error() << error;
    }
  };
  // Browsing tens of thousands of mounted materials requests many previews that
  // cannot exist (broken or engine-drawn materials). Their tiles show that.
  auto onDemandErrorHandler = [&](const auto& resourceId, const auto& error) {
    if (auto* topWindow = mapWindowManager().topMapWindow())
    {
      topWindow->document().reportOnDemandResourceFailure(resourceId, error);
    }
  };
  const auto contextStart = m_profileGlResources
                              ? std::chrono::steady_clock::now()
                              : std::chrono::steady_clock::time_point{};
  const auto* shareContext = QOpenGLContext::globalShareContext();
  const auto offscreenFormat =
    shareContext != nullptr ? shareContext->format() : QSurfaceFormat::defaultFormat();
  if (!m_offscreenSurface)
  {
    m_offscreenSurface = new QOffscreenSurface{nullptr, this};
    m_offscreenSurface->setFormat(offscreenFormat);
    m_offscreenSurface->create();
  }
  if (!m_glContext)
  {
    m_glContext = new QOpenGLContext{this};
    m_glContext->setFormat(offscreenFormat);
    m_glContext->setShareContext(QOpenGLContext::globalShareContext());
    m_glContext->create();
  }
  if (
    !m_offscreenSurface->isValid() || !m_glContext->isValid()
    || !m_glContext->makeCurrent(m_offscreenSurface))
  {
    if (m_profileGlResources)
    {
      ++m_glResourceDiagnostics.contextFailures;
    }
    if (!m_glResourceErrorReported)
    {
      qWarning(
        "SourceBroom: offscreen OpenGL context unavailable; resource work deferred");
      m_glResourceErrorReported = true;
    }
    return;
  }
  m_glResourceErrorReported = false;
  if (m_profileGlResources)
  {
    ++m_glResourceDiagnostics.contextActivations;
    m_glResourceDiagnostics.lastContextElapsed =
      std::chrono::steady_clock::now() - contextStart;
  }
  const auto releaseContext = qScopeGuard([&] {
    const auto releaseStart = m_profileGlResources
                                ? std::chrono::steady_clock::now()
                                : std::chrono::steady_clock::time_point{};
    m_glContext->doneCurrent();
    if (m_profileGlResources)
    {
      m_glResourceDiagnostics.lastContextElapsed +=
        std::chrono::steady_clock::now() - releaseStart;
    }
  });
  auto& glFunctions = getGlFunctions("AppController::processGlResources", m_glContext);
  auto gl = GlQt{glFunctions};
  auto processContext = gl::ProcessContext{gl, errorHandler, {}, onDemandErrorHandler};
  m_glManager->resourceManager().process(
    taskRunner,
    processContext,
    20ms,
    m_profileGlResources ? &m_glResourceDiagnostics.lastProcess : nullptr);
  const auto cleanupStart = m_profileGlResources
                              ? std::chrono::steady_clock::now()
                              : std::chrono::steady_clock::time_point{};
  m_glManager->vboManager().destroyPendingVbos(gl);
  m_glManager->fontManager().destroyPendingFonts(gl);
  if (m_profileGlResources)
  {
    m_glResourceDiagnostics.lastCleanupElapsed =
      std::chrono::steady_clock::now() - cleanupStart;
  }
}

} // namespace tb::ui

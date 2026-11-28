/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "ui/SourceAssetPicker.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStandardPaths>
#include <QTimer>
#include <QVBoxLayout>

#include "base/Logger.h"
#include "gl/MaterialManager.h"
#include "gl/ResourceManager.h"
#include "mdl/EntityModelManager.h"
#include "mdl/GameFileSystem.h"
#include "mdl/GameInfo.h"
#include "mdl/LoadMaterialCollections.h"
#include "mdl/Map.h"
#include "mdl/SourceContent.h"
#include "ui/MapDocument.h"
#include "ui/QPathUtils.h"

#include "kd/result.h"

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cwctype>
#include <functional>
#include <mutex>
#include <thread>
#include <utility>

namespace tb::ui
{
QIcon sourceAssetGameIcon(const std::filesystem::path& directory)
{
  const auto root = pathAsQString(directory);
  const auto parent = pathAsQString(directory.parent_path());
  const auto leaf = pathAsQString(directory.filename());
  for (const auto& candidate :
       {root + "/resource/game.ico",
        root + "/game.ico",
        root + "/resource/game.png",
        root + "/resource/game.icns",
        parent + "/" + leaf + ".ico"})
  {
    if (QFileInfo::exists(candidate))
    {
      const auto icon = QIcon{candidate};
      if (!icon.pixmap(32, 32).isNull())
      {
        return icon;
      }
    }
  }
  // Steam supplies local shortcut artwork for games without resource/game.ico.
  // Never fetch or bundle installed game artwork, and do not cache misses.
  if (const auto* profile = mdl::sourceGameProfileForDirectory(directory))
  {
    const auto name =
      "steam_icon_"
      + QString::fromUtf8(
        profile->steamAppId.data(), qsizetype(profile->steamAppId.size()));
    if (const auto themed = QIcon::fromTheme(name); !themed.pixmap(32, 32).isNull())
    {
      return themed;
    }
    for (const auto* size : {"32x32", "48x48", "64x64", "128x128", "256x256", "16x16"})
    {
      const auto candidate = QStandardPaths::locate(
        QStandardPaths::GenericDataLocation,
        QString{"icons/hicolor/%1/apps/%2.png"}.arg(size, name));
      if (!candidate.isEmpty())
      {
        const auto icon = QIcon{candidate};
        if (!icon.pixmap(32, 32).isNull())
        {
          return icon;
        }
      }
    }
  }
  return {};
}

QString sourceAssetGameName(const std::filesystem::path& directory)
{
  if (const auto* profile = mdl::sourceGameProfileForDirectory(directory))
  {
    return QString::fromUtf8(profile->name.data(), qsizetype(profile->name.size()));
  }
  return pathAsQString(directory.filename());
}

std::filesystem::path sourceAssetDirectoryIdentity(const std::filesystem::path& directory)
{
  auto error = std::error_code{};
  auto path = std::filesystem::weakly_canonical(directory, error);
  if (error)
  {
    path = std::filesystem::absolute(directory, error).lexically_normal();
  }
#ifdef _WIN32
  auto native = path.native();
  std::ranges::transform(
    native, native.begin(), [](wchar_t c) { return wchar_t(std::towlower(c)); });
  path = std::move(native);
#endif
  return path;
}

namespace
{
class PreviewLogger : public Logger
{
  mutable std::mutex m_mutex;
  std::string m_diagnostic;

public:
  std::string diagnostic() const
  {
    const auto lock = std::lock_guard{m_mutex};
    return m_diagnostic;
  }

private:
  void doLog(const LogLevel level, const std::string_view message) override
  {
    if (level == LogLevel::Warn || level == LogLevel::Error)
    {
      const auto lock = std::lock_guard{m_mutex};
      m_diagnostic = message;
    }
  }
};
// Loaders retain only this storage, never its managers or resource registrations,
// so a pending/dropped loader cannot form a context -> resource -> context cycle.
struct PreviewStorage
{
  PreviewLogger logger;
  mdl::GameInfo gameInfo;
  mdl::GameFileSystem fileSystem;
  explicit PreviewStorage(mdl::GameInfo info)
    : gameInfo{std::move(info)}
  {
  }
};
struct PreviewContext
{
  std::shared_ptr<PreviewStorage> storage;
  std::unique_ptr<gl::MaterialManager> materials;
  std::unique_ptr<mdl::EntityModelManager> models;
};
struct PreparedContext
{
  std::shared_ptr<PreviewStorage> storage;
  std::vector<gl::MaterialCollection> collections;
  std::vector<std::function<void(gl::ResourceManager&)>> registrations;
  std::vector<std::pair<std::filesystem::path, std::filesystem::path>> installations;
  std::string error;
};
struct GameRow
{
  std::filesystem::path directory;
  std::filesystem::path identity;
  bool enabled = true;
  std::unique_ptr<PreviewContext> preview;
};
} // namespace

struct SourceAssetPicker::State
{
  bool materials;
  std::vector<std::filesystem::path> steamRoots;
  bool stopping = false;
  std::vector<GameRow> games;
  std::jthread worker;
  std::atomic_bool finished{false};
  std::unique_ptr<PreparedContext> prepared;
  uint64_t mapGeneration = 0;
  int taskRow = -1;
  void join()
  {
    worker.request_stop();
    if (worker.joinable())
    {
      worker.join();
    }
    finished.store(false, std::memory_order_relaxed);
    prepared.reset();
  }
};

SourceAssetPicker::SourceAssetPicker(
  MapDocument& document,
  const bool materials,
  QWidget* parent,
  std::vector<std::filesystem::path> steamRoots)
  : QWidget{parent}
  , m_state{std::make_unique<State>()}
  , m_document{document}
{
  m_state->materials = materials;
  m_state->steamRoots = std::move(steamRoots);
  auto* layout = new QVBoxLayout{this};
  layout->setContentsMargins(0, 0, 0, 0);
  auto* row = new QHBoxLayout{};
  row->addWidget(new QLabel{tr("Content library"), this});
  m_games = new QComboBox{this};
  m_games->setObjectName("sourceAssetGame");
  m_games->setAccessibleName(tr("Active asset preview game"));
  row->addWidget(m_games, 1);
  m_enabled = new QCheckBox{tr("Enable browsing"), this};
  m_enabled->setObjectName("sourceAssetGameEnabled");
  row->addWidget(m_enabled);
  auto* add = new QPushButton{tr("Add game directory…"), this};
  add->setAutoDefault(false);
  row->addWidget(add);
  layout->addLayout(row);
  auto* useForMap =
    new QPushButton{tr("Use selected game's content for this map…"), this};
  useForMap->setObjectName("sourceAssetUseForMap");
  useForMap->setAutoDefault(false);
  useForMap->setToolTip(tr(
    "Reload this document's materials/models from the selected game. "
    "Does not change the VMF, entity profile or runtime game; stock assets "
    "must still be mounted by the game you compile/play for."));
  layout->addWidget(useForMap);
  connect(useForMap, &QPushButton::clicked, this, [this] {
    const auto row = m_games->currentIndex();
    if (row <= 0 || row >= int(m_state->games.size()))
    {
      m_status->setText(
        tr("Choose another content library first, or Add game directory…"));
      return;
    }
    const auto directory = m_state->games.at(size_t(row)).directory;
    if (
      QMessageBox::question(
        this,
        tr("Change this map's content library?"),
        tr(
          "Reload materials and models from %1?\n\n"
          "This is a document-session content choice, not a new map format or engine. "
          "Existing material names stay unchanged. Choose the runtime/compiler "
          "separately "
          "when building. Stock assets only work in games that mount them; nothing is "
          "automatically copied, packed or uploaded.")
          .arg(pathAsQString(directory)))
      != QMessageBox::Yes)
    {
      return;
    }
    // Copy the path before the synchronous filesystem-change notifier resets rows.
    m_document.map().setGamePath(directory);
  });
  m_status = new QLabel{this};
  m_status->setObjectName("sourceAssetContextStatus");
  m_status->setWordWrap(true);
  layout->addWidget(m_status);
  m_timer = new QTimer{this};
  connect(m_timer, &QTimer::timeout, this, &SourceAssetPicker::poll);
  connect(m_games, &QComboBox::currentIndexChanged, this, &SourceAssetPicker::activate);
  connect(m_enabled, &QCheckBox::toggled, this, [this](bool enabled) {
    const auto index = m_games->currentIndex();
    if (index >= 0)
    {
      m_state->games.at(size_t(index)).enabled = enabled;
    }
    activate();
  });
  connect(add, &QPushButton::clicked, this, &SourceAssetPicker::addDirectory);
  m_connections += document.documentWillChangeMapNotifier.connect([this] { stop(); });
  m_connections += document.documentWasLoadedNotifier.connect([this] { reset(); });
  m_connections += document.gameFileSystemDidChangeNotifier.connect([this] {
    if (
      !m_state->games.empty()
      && m_state->games.front().identity
           != sourceAssetDirectoryIdentity(m_document.map().gamePath()))
    {
      reset();
    }
  });
  reset();
}
SourceAssetPicker::~SourceAssetPicker()
{
  // Browser owners must disconnect their views before destroying this child.
  m_state->join();
}
void SourceAssetPicker::stop()
{
  emit contextWillChange();
  m_state->stopping = true;
  m_timer->stop();
  m_state->join();
  m_state->games.clear();
}
void SourceAssetPicker::reset()
{
  stop();
  m_state->stopping = false;
  m_state->mapGeneration = m_document.mapGeneration();
  const auto directory = m_document.map().gamePath();
  m_state->games.push_back(
    {directory, sourceAssetDirectoryIdentity(directory), true, {}});
  {
    const auto blocker = QSignalBlocker{m_games};
    m_games->clear();
    const auto libraries = m_document.map().sourceMaterialLibraries();
    auto names = QStringList{};
    auto paths = QStringList{};
    for (const auto& library : libraries)
    {
      names.push_back(sourceAssetGameName(library));
      paths.push_back(pathAsQString(library));
    }
    m_games->addItem(
      sourceAssetGameIcon(libraries.size() == 1 ? libraries.front() : directory),
      tr("Map content (%1 profile): %2")
        .arg(QString::fromStdString(m_document.map().gameInfo().gameConfig.name))
        .arg(names.isEmpty() ? tr("no enabled game libraries") : names.join(", ")));
    m_games->setItemData(0, paths.join('\n'), Qt::ToolTipRole);
    m_games->setCurrentIndex(0);
  }
  activate();
}
bool SourceAssetPicker::documentContext() const
{
  return available() && m_games->currentIndex() == 0;
}
bool SourceAssetPicker::available() const
{
  const auto index = m_games->currentIndex();
  return !m_state->stopping && index >= 0 && size_t(index) < m_state->games.size()
         && m_state->games[size_t(index)].enabled
         && (index == 0 || bool(m_state->games[size_t(index)].preview));
}
gl::MaterialManager& SourceAssetPicker::materialManager() const
{
  return m_games->currentIndex() == 0 || !available()
           ? m_document.map().materialManager()
           : *m_state->games[size_t(m_games->currentIndex())].preview->materials;
}
mdl::EntityModelManager& SourceAssetPicker::modelManager() const
{
  return m_games->currentIndex() == 0 || !available()
           ? m_document.map().entityModelManager()
           : *m_state->games[size_t(m_games->currentIndex())].preview->models;
}
const fs::FileSystem& SourceAssetPicker::fileSystem() const
{
  return m_games->currentIndex() == 0 || !available()
           ? static_cast<const fs::FileSystem&>(m_document.map().gameFileSystem())
           : m_state->games[size_t(m_games->currentIndex())].preview->storage->fileSystem;
}
void SourceAssetPicker::activate()
{
  emit contextWillChange();
  m_timer->stop();
  m_state->join();
  const auto index = m_games->currentIndex();
  if (m_state->stopping || index < 0)
  {
    return;
  }
  auto& game = m_state->games.at(size_t(index));
  {
    const auto blocker = QSignalBlocker{m_enabled};
    m_enabled->setChecked(game.enabled);
  }
  m_status->setText(
    !game.enabled ? tr("Browsing disabled for this game.")
    : index == 0
      ? tr("Current map game. Ordinary authoring guards apply.")
      : tr(
          "PREVIEW ONLY. To author these assets, switch the map game or configure its "
          "dependencies separately. Unsupported models/shaders may not preview."));
  emit contextChanged();
  if ((!game.enabled && index != 0) || game.preview)
  {
    if (game.enabled && game.preview)
    {
      m_timer->start(100);
    }
    return;
  }
  // Initial discovery and external mounting are joined work. Capture only values,
  // a task-manager service and owned storage: never Map/MapDocument/widgets.
  m_state->taskRow = index;
  auto info = m_document.map().gameInfo();
  auto* taskManager = &m_document.map().taskManager();
  const auto directory = game.directory;
  const auto materials = m_state->materials;
  const auto steamRoots = m_state->steamRoots;
  auto* state = m_state.get();
  try
  {
    state->worker = std::jthread{[state,
                                  info = std::move(info),
                                  taskManager,
                                  directory,
                                  materials,
                                  steamRoots,
                                  index](std::stop_token token) mutable {
      auto prepared = std::make_unique<PreparedContext>();
      try
      {
        if (index == 0)
        {
          mdl::sourceInstalledGames(steamRoots, token) | kdl::transform([&](auto paths) {
            for (auto& path : paths)
            {
              if (token.stop_requested())
              {
                break;
              }
              auto identity = sourceAssetDirectoryIdentity(path);
              prepared->installations.emplace_back(std::move(path), std::move(identity));
            }
          }) | kdl::transform_error([&](auto error) { prepared->error = error.msg; });
        }
        else
        {
          prepared->storage = std::make_shared<PreviewStorage>(std::move(info));
          auto storage = prepared->storage;
          storage->fileSystem.initializeSource(directory, storage->logger, token)
            | kdl::transform_error([&](auto error) { prepared->error = error.msg; });
          if (prepared->error.empty() && !token.stop_requested() && materials)
          {
            mdl::loadMaterialCollections(
              storage->fileSystem,
              storage->gameInfo.gameConfig.materialConfig,
              [storage, &prepared](auto loader) {
                auto resource = std::make_shared<gl::TextureResource>(
                  [storage, loader = std::move(loader)] {
                    (void)storage;
                    return loader();
                  });
                resource->setLoadingPolicy(gl::ResourceLoadingPolicy::OnDemand);
                prepared->registrations.emplace_back(
                  [resource](gl::ResourceManager& manager) {
                    manager.addResource(resource);
                  });
                return resource;
              },
              *taskManager,
              storage->logger,
              token,
              true)
              | kdl::transform(
                [&](auto collections) { prepared->collections = std::move(collections); })
              | kdl::transform_error([&](auto error) { prepared->error = error.msg; });
          }
          if (!token.stop_requested())
          {
            storage->fileSystem.finishInitialLoad();
          }
        }
      }
      catch (const std::exception& error)
      {
        prepared->error = error.what();
      }
      catch (...)
      {
        prepared->error = "Asset discovery failed";
      }
      if (token.stop_requested())
      {
        prepared->error = "Asset discovery cancelled";
      }
      state->prepared = std::move(prepared);
      state->finished.store(true, std::memory_order_release);
    }};
    m_timer->start(15);
  }
  catch (const std::exception& error)
  {
    m_status->setText(
      tr("Could not start asset discovery: %1").arg(QString::fromUtf8(error.what())));
  }
}
void SourceAssetPicker::poll()
{
  if (available() && !documentContext())
  {
    const auto& context = m_state->games[size_t(m_games->currentIndex())].preview;
    const auto diagnostic = context->storage->logger.diagnostic();
    if (!diagnostic.empty())
    {
      m_status->setText(tr(
                          "PREVIEW ONLY. Preview diagnostics: %1. Switch the map game or "
                          "configure its dependencies separately to author assets.")
                          .arg(QString::fromStdString(diagnostic)));
    }
  }
  if (!m_state->finished.load(std::memory_order_acquire))
  {
    return;
  }
  m_timer->stop();
  const auto cancelled = m_state->worker.get_stop_token().stop_requested();
  m_state->worker.join();
  auto prepared = std::move(m_state->prepared);
  m_state->finished.store(false, std::memory_order_relaxed);
  if (
    cancelled || m_state->stopping || m_state->mapGeneration != m_document.mapGeneration()
    || m_state->taskRow != m_games->currentIndex())
  {
    return;
  }
  if (!prepared->error.empty())
  {
    m_status->setText(
      tr("Asset discovery unavailable: %1").arg(QString::fromStdString(prepared->error)));
    return;
  }
  if (m_state->taskRow == 0)
  {
    const auto blocker = QSignalBlocker{m_games};
    for (const auto& [directory, identity] : prepared->installations)
    {
      if (std::ranges::any_of(m_state->games, [&](const auto& row) {
            return row.identity == identity;
          }))
      {
        continue;
      }
      m_state->games.push_back({directory, identity, true, {}});
      m_games->addItem(sourceAssetGameIcon(directory), sourceAssetGameName(directory));
      m_games->setItemData(
        m_games->count() - 1, pathAsQString(directory), Qt::ToolTipRole);
    }
    return;
  }
  auto context = std::make_unique<PreviewContext>();
  context->storage = std::move(prepared->storage);
  const auto storage = context->storage;
  context->materials = std::make_unique<gl::MaterialManager>(storage->logger);
  context->materials->setMaterialCollections(std::move(prepared->collections));
  auto* resources = &m_document.map().resourceManager();
  context->models = std::make_unique<mdl::EntityModelManager>(
    storage->gameInfo,
    storage->fileSystem,
    [storage, resources](auto loader) {
      auto resource = std::make_shared<mdl::EntityModelDataResource>(
        [storage, loader = std::move(loader)] {
          (void)storage;
          return loader();
        });
      resources->addResource(resource); // Manager requests are GUI-only.
      return resource;
    },
    storage->logger,
    true);
  for (auto& registration : prepared->registrations)
  {
    registration(*resources);
  }
  emit contextWillChange();
  m_state->games[size_t(m_state->taskRow)].preview = std::move(context);
  emit contextChanged();
  m_timer->start(100); // Owned logger diagnostics include unsupported prop materials.
}
void SourceAssetPicker::addDirectory()
{
  const auto directory = QFileDialog::getExistingDirectory(
    this, tr("Choose a directory containing gameinfo.txt (preview only)"));
  if (directory.isEmpty())
  {
    return;
  }
  addGameDirectory(pathFromQString(directory));
}
bool SourceAssetPicker::addGameDirectory(const std::filesystem::path& path)
{
  auto error = std::error_code{};
  if (!std::filesystem::is_regular_file(path / "gameinfo.txt", error))
  {
    m_status->setText(tr("No gameinfo.txt in this directory. No context was added."));
    return false;
  }
  const auto identity = sourceAssetDirectoryIdentity(path);
  for (size_t i = 0; i < m_state->games.size(); ++i)
  {
    if (m_state->games[i].identity == identity)
    {
      m_games->setCurrentIndex(int(i));
      return true;
    }
  }
  m_state->games.push_back({path, identity, true, {}});
  m_games->addItem(sourceAssetGameIcon(path), sourceAssetGameName(path));
  m_games->setItemData(m_games->count() - 1, pathAsQString(path), Qt::ToolTipRole);
  m_games->setCurrentIndex(int(m_state->games.size() - 1));
  return true;
}
} // namespace tb::ui

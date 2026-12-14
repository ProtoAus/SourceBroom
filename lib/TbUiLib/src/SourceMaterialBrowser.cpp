/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "ui/SourceMaterialBrowser.h"

#include <QHBoxLayout>
#include <QHideEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QSplitter>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>

#include "base/PreferenceManager.h"
#include "gl/Material.h"
#include "gl/MaterialCollection.h"
#include "gl/MaterialManager.h"
#include "mdl/BrushFace.h"
#include "mdl/CommandProcessor.h"
#include "mdl/EntityProperties.h"
#include "mdl/GameInfo.h"
#include "mdl/LoadMaterialCollections.h"
#include "mdl/Map.h"
#include "mdl/Map_Assets.h"
#include "mdl/Map_Brushes.h"
#include "mdl/SourceMaterialCategory.h"
#include "mdl/SurfRampTexture.h"
#include "mdl/UpdateBrushFaceAttributes.h"
#include "mdl/WorldNode.h"
#include "ui/MapDocument.h"
#include "ui/MaterialBrowser.h"
#include "ui/SourceAssetPicker.h"
#include "ui/SourceMaterialCatalogueTask.h"
#include "ui/WidgetState.h"

#include <algorithm>
#include <exception>
#include <map>
#include <set>
#include <utility>

namespace tb::ui
{
namespace
{
std::optional<std::string> enabledCollectionsToken(const mdl::Map& map)
{
  const auto* token = map.worldNode().entity().property(
    mdl::EntityPropertyKeys::TbEnabledMaterialCollections);
  return token ? std::optional{*token} : std::nullopt;
}
} // namespace

// Only owned names and collection/material indices survive between GUI turns.
// This prepares the already-loaded catalogue, not the upstream filesystem index.
struct SourceMaterialBrowser::FolderScan
{
  std::set<std::filesystem::path> enabled;
  // Kinds of material the browser leaves out; their folders are left out too.
  mdl::SourceMaterialCategoryMask hidden = 0;
  uint64_t mapGeneration = 0;
  uint64_t catalogueRevision = 0;
  std::size_t collection = 0;
  std::size_t material = 0;
  std::size_t count = 0;
  std::string pendingParent;
  std::set<std::string> folders;
  std::set<std::string>::const_iterator next;
  bool building = false;
  std::string oldFolder;
  std::unique_ptr<QTreeWidgetItem> root = std::make_unique<QTreeWidgetItem>();
  std::map<std::string, QTreeWidgetItem*> rows{{"", root.get()}};
};

SourceMaterialBrowser::SourceMaterialBrowser(
  AppController& appController, MapDocument& document, QWidget* parent)
  : QDialog{parent}
  , m_document{document}
{
  setObjectName("SourceMaterialBrowser");
  setWindowTitle(tr("Source Material Browser"));
  setModal(false);
  resize(1000, 680);
  setMinimumSize(680, 420);
  auto* layout = new QVBoxLayout{this};
  auto* help = new QLabel{
    tr(
      "Browse materials from mounted game content. Select a preview, then Apply. "
      "VMF uses the VMT material path, not the underlying VTF texture filename. "
      "Previews use supported shader features."),
    this};
  help->setWordWrap(true);
  layout->addWidget(help);
  m_games = new SourceAssetPicker{document, true, this};
  layout->addWidget(m_games);
  auto* folderActivity = new QHBoxLayout{};
  m_folderStatus = new QLabel{this};
  m_folderStatus->setObjectName("sourceMaterialCatalogueStatus");
  m_folderStatus->setWordWrap(true);
  folderActivity->addWidget(m_folderStatus, 1);
  m_refreshFolders = new QPushButton{tr("Refresh catalogue"), this};
  m_refreshFolders->setObjectName("sourceMaterialCatalogueRefresh");
  m_cancelFolders = new QPushButton{tr("Cancel refresh"), this};
  m_cancelFolders->setObjectName("sourceMaterialCatalogueCancel");
  for (auto* button : {m_refreshFolders, m_cancelFolders})
  {
    button->setAutoDefault(false);
    folderActivity->addWidget(button);
  }
  layout->addLayout(folderActivity);
  m_discoveryTimer = new QTimer{this};
  connect(
    m_discoveryTimer, &QTimer::timeout, this, &SourceMaterialBrowser::pollDiscovery);
  m_folderTimer = new QTimer{this};
  connect(m_folderTimer, &QTimer::timeout, this, &SourceMaterialBrowser::advanceFolders);
  connect(
    m_refreshFolders,
    &QPushButton::clicked,
    this,
    &SourceMaterialBrowser::refreshMountedCatalogue);
  connect(
    m_cancelFolders, &QPushButton::clicked, this, &SourceMaterialBrowser::cancelRefresh);
  auto* splitter = new QSplitter{Qt::Horizontal, this};
  m_folders = new QTreeWidget{splitter};
  m_folders->setObjectName("sourceMaterialFolders");
  m_folders->setHeaderLabel(tr("Material folders"));
  m_folders->setAccessibleName(tr("Source material folders"));
  m_folders->setUniformRowHeights(true);
  m_browser = new MaterialBrowser{appController, document, splitter};
  m_browser->setFollowCurrentMaterial(false);
  m_browser->setMatchAllTerms(true);
  m_browser->setGroup(false);
  m_browser->setHideUnused(false);
  splitter->setStretchFactor(0, 0);
  splitter->setStretchFactor(1, 1);
  splitter->setSizes({220, 760});
  layout->addWidget(splitter, 1);
  auto* pathRow = new QHBoxLayout{};
  pathRow->addWidget(new QLabel{tr("VMF material"), this});
  m_path = new QLineEdit{this};
  m_path->setObjectName("sourceMaterialPath");
  m_path->setAccessibleName(tr("Selected VMT material path"));
  m_path->setReadOnly(true);
  pathRow->addWidget(m_path, 1);
  layout->addLayout(pathRow);
  m_status = new QLabel{this};
  m_status->setObjectName("sourceMaterialStatus");
  m_status->setWordWrap(true);
  layout->addWidget(m_status);
  auto* buttons = new QHBoxLayout{};
  m_use = new QPushButton{tr("Use for new brushes"), this};
  m_use->setObjectName("sourceMaterialUse");
  m_apply = new QPushButton{tr("Apply to selected faces"), this};
  m_apply->setObjectName("sourceMaterialApply");
  m_pinstripe = new QPushButton{tr("Pinstripe selected faces"), this};
  m_pinstripe->setObjectName("sourceMaterialPinstripe");
  m_pinstripe->setToolTip(tr(
    "Select the face whose texture placement you want to keep first, then the "
    "rest of the strip. Include both triangles on split panels."));
  auto* close = new QPushButton{tr("Close"), this};
  for (auto* button : {m_use, m_apply, m_pinstripe, close})
  {
    button->setAutoDefault(false);
  }
  buttons->addWidget(m_use);
  buttons->addWidget(m_apply);
  buttons->addWidget(m_pinstripe);
  buttons->addStretch();
  buttons->addWidget(close);
  layout->addLayout(buttons);
  connect(close, &QPushButton::clicked, this, &QDialog::close);
  connect(m_folders, &QTreeWidget::currentItemChanged, this, [this] {
    const auto* item = m_folders->currentItem();
    m_browser->setMaterialFolder(
      item ? item->data(0, Qt::UserRole).toString().toStdString() : "");
  });
  connect(
    m_browser, &MaterialBrowser::materialSelected, this, [this](const auto* material) {
      if (material)
      {
        selectMaterialName(material->name());
      }
    });
  for (auto* button : {m_use, m_apply, m_pinstripe})
  {
    connect(button, &QPushButton::pressed, this, [this, button] {
      m_intent = button->isEnabled() ? std::optional<Intent>{{m_generation, button}}
                                     : std::nullopt;
    });
    connect(button, &QPushButton::clicked, this, [this, button] { apply(button); });
  }
  connect(m_games, &SourceAssetPicker::contextWillChange, this, [this] {
    invalidateDiscovery(true);
    cancelFolders();
    m_materialName.clear();
    m_path->clear();
    m_browser->setMaterialManager(nullptr);
    m_browser->setBrowsingEnabled(false);
  });
  connect(m_games, &SourceAssetPicker::contextChanged, this, [this] {
    m_browser->setMaterialManager(
      m_games->documentContext() ? nullptr : &m_games->materialManager());
    m_browser->setBrowsingEnabled(m_games->available());
    m_browsingSuspended = false;
    m_browser->setMaterialFolder("");
    rebuildFolders();
  });
  connect(m_browser, &MaterialBrowser::filterChanged, this, [this] {
    m_materialName.clear();
    m_path->clear();
    m_browser->setSelectedMaterial(nullptr);
    refreshActions();
  });
  // The folder tree offers only folders of the kinds the browser lists.
  connect(m_browser, &MaterialBrowser::sourceListingChanged, this, [this] {
    rebuildFolders();
    refreshActions();
  });
  m_connections += document.documentWillChangeMapNotifier.connect([this] {
    invalidateDiscovery(true);
    cancelFolders();
    m_browser->setSelectedMaterial(nullptr);
  });
  m_connections += document.selectionDidChangeNotifier.connect(
    [this](const auto&) { refreshActions(); });
  m_connections +=
    document.documentDidChangeNotifier.connect([this] { documentChanged(); });
  m_connections +=
    document.documentWasLoadedNotifier.connect([this] { documentLoaded(); });
  m_connections += document.materialCollectionsWillChangeNotifier.connect([this] {
    if (!m_committingRefresh)
    {
      invalidateDiscovery(true);
    }
    cancelFolders();
    m_browser->setSelectedMaterial(nullptr);
  });
  m_connections += document.materialCollectionsDidChangeNotifier.connect([this] {
    if (m_committingRefresh)
    {
      m_committedRevision = m_document.map().materialManager().catalogueRevision();
    }
    m_browser->setSelectedMaterial(nullptr);
    rebuildFolders();
    if (!m_committingRefresh && documentDiscoveryValid())
    {
      selectMaterialName(m_materialName);
    }
  });
  m_connections += document.gameFileSystemWillChangeNotifier.connect(
    [this] { beforeFileSystemChange(); });
  m_connections +=
    document.gameFileSystemDidChangeNotifier.connect([this] { afterFileSystemChange(); });
  m_connections +=
    document.modsWillChangeNotifier.connect([this] { beforeFileSystemChange(); });
  m_connections +=
    document.modsDidChangeNotifier.connect([this] { afterFileSystemChange(); });
  m_connections += PreferenceManager::instance().preferenceDidChangeNotifier.connect(
    [this](const auto& path) {
      if (path == m_document.map().gameInfo().gamePathPreference.path)
      {
        m_browser->setSelectedMaterial(nullptr);
        rebuildFolders();
        selectMaterialName(m_materialName);
      }
    });
  m_connections += document.transactionDoneNotifier.connect(
    [this](const auto&, bool, bool) { refreshActions(); });
  m_connections += document.transactionUndoneNotifier.connect(
    [this](const auto&, bool, bool) { refreshActions(); });
  rebuildFolders();
  selectMaterialName(document.map().currentMaterialName());
  if (const auto* material = document.map().materialManager().material(m_materialName))
  {
    m_browser->revealMaterial(material);
  }
  restoreWidgetGeometry(this);
}

SourceMaterialBrowser::~SourceMaterialBrowser()
{
  invalidateDiscovery(true);
  m_games->stop();
  m_folderTimer->stop();
  m_folderScan.reset();
  saveWidgetGeometry(this);
}

void SourceMaterialBrowser::hideEvent(QHideEvent* event)
{
  if (catalogueRefreshPending())
  {
    cancelRefresh();
  }
  else if (m_folderScan)
  {
    cancelFolders();
  }
  refreshActions(); // A press made before hiding is never reusable after reopening.
  QDialog::hideEvent(event);
}

void SourceMaterialBrowser::showEvent(QShowEvent* event)
{
  QDialog::showEvent(event);
  if (!m_catalogueReady && !m_folderScan)
  {
    rebuildFolders();
  }
}

void SourceMaterialBrowser::focusSearch()
{
  m_browser->focusSearch();
}

void SourceMaterialBrowser::selectMaterialName(const std::string& name)
{
  // Copy first: callers may pass m_materialName itself or a currently loaded asset.
  m_materialName = m_browser->acceptsMaterialName(name) ? name : std::string{};
  m_path->setText(QString::fromStdString(m_materialName));
  m_browser->setSelectedMaterial(
    m_games->available() ? m_games->materialManager().material(m_materialName) : nullptr);
  auto status = m_games->documentContext()
                  ? tr(
                      "Browsing does not change the map. Apply affects the current "
                      "face/brush selection.")
                  : tr(
                      "PREVIEW ONLY. Switch the map game or configure its dependencies "
                      "separately to author these assets.");
  if (m_games->available())
  {
    if (const auto* material = m_games->materialManager().material(m_materialName))
    {
      if (
        const auto* failed =
          std::get_if<gl::ResourceFailed>(&material->textureResource().state()))
      {
        status +=
          tr(" Preview unavailable: %1").arg(QString::fromStdString(failed->error));
      }
    }
  }
  m_status->setText(status);
  refreshActions();
}

bool SourceMaterialBrowser::catalogueRefreshPending() const
{
  return bool(m_discoveryTask) || m_refreshQueued || m_preparingRefresh
         || m_committingRefresh;
}

bool SourceMaterialBrowser::documentDiscoveryValid() const
{
  return m_document.map().sourceMaterialCatalogueCurrent()
    && (m_invalidDiscoveryMapGeneration != m_document.mapGeneration()
        || m_invalidDiscoveryRevision != m_document.map().materialManager().catalogueRevision());
}

bool SourceMaterialBrowser::catalogueReady() const
{
  return m_catalogueReady && m_games->available() && !catalogueRefreshPending()
         && m_fileSystemChanges == 0
         && (!m_games->documentContext() || documentDiscoveryValid());
}

void SourceMaterialBrowser::scheduleQueuedRefresh()
{
  if (!m_refreshQueued)
  {
    return;
  }
  if (!m_games->documentContext() || !isVisible())
  {
    m_refreshQueued = false;
    // Rejecting a successor must not strand its stopped predecessor. Keep the
    // completion-consumption path alive until that borrower has drained.
    if (m_discoveryTask)
    {
      m_discoveryTimer->start(15);
    }
    else
    {
      m_discoveryTimer->stop();
    }
    m_cancelFolders->setEnabled(false);
    refreshActions();
    return;
  }
  m_cancelFolders->setEnabled(true);
  if (m_fileSystemChanges == 0 && !m_preparingRefresh)
  {
    m_discoveryTimer->start(m_discoveryTask ? 15 : 0);
  }
}

void SourceMaterialBrowser::invalidateDiscovery(const bool wait)
{
  ++m_discoveryEpoch;
  m_refreshQueued = false;
  m_discoveryTimer->stop();
  if (m_discoveryTask)
  {
    m_discoveryTask->requestStop();
    if (wait)
    {
      m_discoveryTask->cancelAndWait();
      m_discoveryTask.reset();
    }
    else
    {
      m_discoveryTimer->start(15);
    }
  }
  cancelFolders();
  m_browsingSuspended = true;
  m_browser->setBrowsingEnabled(false);
}

void SourceMaterialBrowser::beforeFileSystemChange()
{
  const auto queuedInsideBarrier = m_fileSystemChanges != 0 && m_refreshQueued;
  ++m_fileSystemChanges;
  m_invalidDiscoveryMapGeneration = m_document.mapGeneration();
  m_invalidDiscoveryRevision = m_document.map().materialManager().catalogueRevision();
  invalidateDiscovery(true);
  m_refreshQueued = queuedInsideBarrier;
  m_folderStatus->setText(tr("Game content is changing; material actions are disabled."));
}

void SourceMaterialBrowser::afterFileSystemChange()
{
  if (m_fileSystemChanges > 0)
  {
    --m_fileSystemChanges;
  }
  if (m_fileSystemChanges == 0 && !m_preparingRefresh && isVisible())
  {
    if (m_refreshQueued)
    {
      scheduleQueuedRefresh();
    }
    else
    {
      rebuildFolders();
    }
  }
}

void SourceMaterialBrowser::cancelRefresh()
{
  invalidateDiscovery(false);
  m_cancelFolders->setEnabled(false);
  m_folderStatus->setText(tr(
    "Material refresh cancelled. The previous document catalogue is retained; no partial "
    "discovery is committed."));
}

void SourceMaterialBrowser::refreshMountedCatalogue()
{
  // Other games keep their independent preview-only picker/catalogue path.
  if (!m_games->documentContext())
  {
    rebuildFolders();
    m_folderStatus->setText(tr(
      "PREVIEW ONLY: refreshing loaded folders only. Select the enabled current-map "
      "context for mounted document discovery."));
    return;
  }
  m_document.map().invalidateSourceMaterialCatalogue();
  m_invalidDiscoveryMapGeneration = m_document.mapGeneration();
  m_invalidDiscoveryRevision = m_document.map().materialManager().catalogueRevision();
  invalidateDiscovery(false);
  m_refreshQueued = true; // One successor, even when Refresh is clicked repeatedly.
  m_cancelFolders->setEnabled(true);
  m_folderStatus->setText(tr(
    "Material refresh pending. Mount/root reload runs on the UI thread; recursive "
    "discovery then runs in the background."));
  scheduleQueuedRefresh();
}

void SourceMaterialBrowser::pollDiscovery()
{
  if (m_discoveryTask)
  {
    if (!m_discoveryTask->finished())
    {
      return;
    }
    auto result = m_discoveryTask->takeResult();
    m_discoveryTask.reset();
    const auto current =
      m_taskEpoch == m_discoveryEpoch && m_taskMapGeneration == m_document.mapGeneration()
      && m_games->documentContext() && m_games->available()
      && m_taskRevision == m_document.map().materialManager().catalogueRevision()
      && !m_refreshQueued && m_fileSystemChanges == 0 && isVisible();
    if (current && result)
    {
      m_discoveryTimer->stop();
      m_cancelFolders->setEnabled(false);
      if (result->is_success())
      {
        // No worker remains when will/did observers run. Existing model rebinding,
        // tag updates and browser notifications all stay on the GUI thread.
        m_committedRevision.reset();
        m_committingRefresh = true;
        auto committed =
          m_document.map().commitSourceMaterialCatalogue(result->value(), m_taskRevision);
        m_committingRefresh = false;
        if (committed.is_success())
        {
          if (
            m_taskEpoch == m_discoveryEpoch
            && m_taskMapGeneration == m_document.mapGeneration()
            && m_committedRevision
                 == m_document.map().materialManager().catalogueRevision()
            && !m_refreshQueued && m_fileSystemChanges == 0 && m_games->documentContext()
            && isVisible())
          {
            m_invalidDiscoveryMapGeneration.reset();
            rebuildFolders();
            selectMaterialName(m_materialName);
          }
          scheduleQueuedRefresh();
          return;
        }
        m_folderStatus->setText(
          tr("Material refresh could not commit: %1")
            .arg(QString::fromStdString(std::get<Error>(committed.error()).msg)));
      }
      else
      {
        m_folderStatus->setText(
          tr(
            "Material discovery failed: %1. Previous catalogue retained; Refresh to "
            "retry.")
            .arg(QString::fromStdString(std::get<Error>(result->error()).msg)));
      }
      refreshActions();
      return;
    }
    if (!m_refreshQueued)
    {
      m_cancelFolders->setEnabled(false);
      refreshActions();
      m_folderStatus->setText(tr(
        "Material refresh discarded: cancelled or stale context. Previous catalogue "
        "retained."));
    }
  }
  if (
    !m_refreshQueued || m_fileSystemChanges != 0 || !m_games->documentContext()
    || !isVisible())
  {
    m_discoveryTimer->stop();
    return;
  }
  m_discoveryTimer->stop();
  m_refreshQueued = false;
  const auto generation = m_document.mapGeneration();
  // The single expected invalidation is our own FS will/did pair. A nested
  // remount/mod/context transition must not silently acquire the new context.
  const auto preparedEpoch = m_discoveryEpoch + 1;
  m_preparingRefresh = true;
  auto prepared = m_document.map().prepareSourceMaterialRefresh();
  m_preparingRefresh = false;
  if (!prepared.is_success())
  {
    m_discoveryTimer->stop();
    if (m_refreshQueued)
    {
      scheduleQueuedRefresh();
      return;
    }
    m_cancelFolders->setEnabled(false);
    m_folderStatus->setText(
      tr("Material refresh unavailable: %1. Previous catalogue retained.")
        .arg(QString::fromStdString(std::get<Error>(prepared.error()).msg)));
    refreshActions();
    return;
  }
  if (
    generation != m_document.mapGeneration() || m_discoveryEpoch != preparedEpoch
    || !m_games->documentContext() || m_fileSystemChanges != 0 || !isVisible())
  {
    m_discoveryTimer->stop();
    if (m_refreshQueued)
    {
      scheduleQueuedRefresh();
      return;
    }
    m_cancelFolders->setEnabled(false);
    m_folderStatus->setText(
      tr("Material refresh discarded: content changed during mount reload."));
    refreshActions();
    return;
  }
  m_taskEpoch = m_discoveryEpoch;
  m_taskMapGeneration = generation;
  m_taskRevision = m_document.map().materialManager().catalogueRevision();
  const auto* fileSystem = &m_games->fileSystem();
  const auto config = m_document.map().gameInfo().gameConfig.materialConfig;
  try
  {
    // Borrowed const FS + copied config only. All lifetime boundaries join before
    // mounts (including their retained logger callbacks) can be released.
    m_discoveryTask = std::make_unique<SourceMaterialCatalogueTask>(
      [fileSystem, config](const std::stop_token token) {
        return mdl::discoverSourceMaterialPaths(*fileSystem, config, token);
      });
    m_folderStatus->setText(
      tr("Discovering mounted Source material paths in the background..."));
    m_cancelFolders->setEnabled(true);
    m_discoveryTimer->start(15);
  }
  catch (const std::exception& error)
  {
    m_discoveryTimer->stop();
    m_cancelFolders->setEnabled(false);
    m_folderStatus->setText(
      tr("Could not start material discovery: %1").arg(QString::fromUtf8(error.what())));
  }
  refreshActions();
}

void SourceMaterialBrowser::rebuildFolders()
{
  if (catalogueRefreshPending() || m_fileSystemChanges != 0)
  {
    return;
  }
  m_folderTimer->stop();
  if (!m_games->available())
  {
    cancelFolders();
    m_folders->clear();
    m_folderStatus->setText(
      tr("No active game catalogue. Enable browsing or wait for discovery."));
    return;
  }
  if (m_games->documentContext() && !documentDiscoveryValid())
  {
    cancelFolders();
    m_browsingSuspended = true;
    m_browser->setBrowsingEnabled(false);
    m_folderStatus->setText(tr(
      "Previous document catalogue retained but not certified current. Refresh catalogue "
      "to retry discovery."));
    return;
  }
  if (m_browsingSuspended)
  {
    m_browser->setBrowsingEnabled(true);
    m_browsingSuspended = false;
  }
  m_folderScan = std::make_unique<FolderScan>();
  auto& scan = *m_folderScan;
  if (const auto* item = m_folders->currentItem())
  {
    scan.oldFolder = item->data(0, Qt::UserRole).toString().toStdString();
  }
  scan.hidden = m_browser->hiddenSourceCategories();
  scan.mapGeneration = m_document.mapGeneration();
  m_catalogueMapGeneration = scan.mapGeneration;
  scan.catalogueRevision = m_games->materialManager().catalogueRevision();
  m_catalogueRevision = scan.catalogueRevision;
  m_enabledCollectionsToken = enabledCollectionsToken(m_document.map());
  if (m_games->documentContext())
  {
    const auto enabled = mdl::enabledMaterialCollections(m_document.map());
    scan.enabled = std::set<std::filesystem::path>{enabled.begin(), enabled.end()};
  }
  else
  {
    for (const auto& collection : m_games->materialManager().collections())
    {
      scan.enabled.insert(collection.path());
    }
  }
  m_catalogueReady = false;
  m_folders->setEnabled(false);
  m_refreshFolders->setEnabled(false);
  m_cancelFolders->setEnabled(true);
  refreshActions();
  // Small catalogues still finish immediately; large ones yield at the same budget
  // as every subsequent turn. No map, material or cache pointers enter the queue.
  advanceFolders();
  if (m_folderScan)
  {
    m_folderTimer->start(0);
  }
}

void SourceMaterialBrowser::advanceFolders()
{
  if (!m_folderScan)
  {
    return;
  }
  auto& scan = *m_folderScan;
  if (scan.mapGeneration != m_document.mapGeneration())
  {
    cancelFolders();
    return;
  }
  const auto& manager = m_games->materialManager();
  if (scan.catalogueRevision != manager.catalogueRevision())
  {
    rebuildFolders(); // Includes same-address/same-size remounts without notifications.
    return;
  }
  const auto& collections = manager.collections();
  constexpr auto workPerTurn = std::size_t{128};
  for (auto work = std::size_t{0}; work < workPerTurn; ++work)
  {
    if (!scan.building)
    {
      if (!scan.pendingParent.empty())
      {
        // Each chain finishes before another material is consumed. An existing
        // folder therefore already has every ancestor, even across timer yields.
        if (!scan.folders.insert(scan.pendingParent).second)
        {
          scan.pendingParent.clear();
        }
        else
        {
          const auto slash = scan.pendingParent.rfind('/');
          scan.pendingParent.resize(slash == std::string::npos ? 0 : slash);
        }
      }
      else if (scan.collection < collections.size())
      {
        const auto& collection = collections[scan.collection];
        if (
          !scan.enabled.contains(collection.path())
          || scan.material >= collection.materials().size())
        {
          ++scan.collection;
          scan.material = 0;
        }
        else
        {
          const auto& name = collection.materials()[scan.material++].name();
          if (
            (scan.hidden
             & mdl::sourceMaterialCategoryBit(mdl::sourceMaterialCategory(name)))
            == 0)
          {
            ++scan.count;
            const auto slash = name.rfind('/');
            scan.pendingParent = slash == std::string::npos ? "" : name.substr(0, slash);
          }
        }
      }
      else
      {
        scan.building = true;
        scan.next = scan.folders.begin();
      }
    }
    else if (scan.next != scan.folders.end())
    {
      const auto& folder = *scan.next++;
      const auto slash = folder.rfind('/');
      const auto parent =
        slash == std::string::npos ? std::string{} : folder.substr(0, slash);
      auto* item = new QTreeWidgetItem{
        scan.rows.at(parent),
        QStringList{QString::fromStdString(
          slash == std::string::npos ? folder : folder.substr(slash + 1))}};
      item->setData(0, Qt::UserRole, QString::fromStdString(folder));
      item->setToolTip(0, QString::fromStdString("materials/" + folder));
      scan.rows.emplace(folder, item);
    }
    else
    {
      m_folderTimer->stop();
      auto complete = std::move(m_folderScan);
      auto* all = complete->root.get();
      all->setText(0, tr("All materials (%1)").arg(qulonglong(complete->count)));
      all->setData(0, Qt::UserRole, QString{});
      const auto found = complete->rows.find(complete->oldFolder);
      {
        const auto blocker = QSignalBlocker{m_folders};
        m_folders->clear();
        m_folders->addTopLevelItem(complete->root.release());
        all->setExpanded(true);
        m_folders->setCurrentItem(found == complete->rows.end() ? all : found->second);
      }
      m_browser->setMaterialFolder(
        found == complete->rows.end() ? "" : complete->oldFolder);
      m_catalogueReady = true;
      m_folders->setEnabled(true);
      m_cancelFolders->setEnabled(false);
      m_refreshFolders->setEnabled(true);
      m_folderStatus->setText(
        tr("Material folders ready (%1 materials).").arg(qulonglong(complete->count)));
      refreshActions();
      return;
    }
  }
  m_folderStatus->setText(
    tr("Preparing material folders... %1 names observed; browsing does not edit the map.")
      .arg(qulonglong(scan.count)));
}

void SourceMaterialBrowser::cancelFolders()
{
  m_folderTimer->stop();
  m_folderScan.reset(); // Detached staged rows never become a partial visible catalogue.
  m_catalogueReady = false;
  m_folders->setEnabled(false);
  m_cancelFolders->setEnabled(false);
  m_refreshFolders->setEnabled(true);
  m_folderStatus->setText(
    tr("Folder refresh cancelled. Refresh folders to use this catalogue."));
  refreshActions();
}

void SourceMaterialBrowser::documentChanged()
{
  if (
    m_catalogueMapGeneration != m_document.mapGeneration()
    || m_enabledCollectionsToken != enabledCollectionsToken(m_document.map())
    || m_catalogueRevision != m_games->materialManager().catalogueRevision())
  {
    rebuildFolders();
  }
  else
  {
    refreshActions();
  }
}

void SourceMaterialBrowser::refreshActions()
{
  ++m_generation;
  m_intent.reset();
  m_apply->setDown(false);
  m_pinstripe->setDown(false);
  m_use->setDown(false);
  const auto& map = m_document.map();
  const auto ready =
    m_games->documentContext() && catalogueReady() && !m_folderScan
    && !catalogueRefreshPending() && m_fileSystemChanges == 0
    && m_catalogueMapGeneration == m_document.mapGeneration()
    && m_catalogueRevision == map.materialManager().catalogueRevision()
    && map.worldNode().mapFormat() == mdl::MapFormat::SourceVMF
    && !map.isReadOnlyVmfPreview() && map.isCurrentDocumentStateObservable()
    && !map.commandProcessor().isTransactionActive() && !m_materialName.empty()
    && m_browser->acceptsMaterialName(m_materialName)
    && map.materialManager().material(m_materialName);
  const auto count = map.selection().allBrushFaces().size();
  m_apply->setText(
    count ? tr("Apply to %1 selected faces").arg(qulonglong(count))
          : tr("Select faces or brushes to apply"));
  m_apply->setEnabled(ready && count > 0);
  m_pinstripe->setEnabled(ready && mdl::canPinstripeSelectedFaces(map));
  m_use->setEnabled(ready);
}

void SourceMaterialBrowser::apply(QPushButton* button)
{
  const auto intent = std::exchange(m_intent, std::nullopt);
  if (!intent || intent->generation != m_generation || intent->button != button)
  {
    m_status->setText(tr("The selection or material changed. Click the action again."));
    return;
  }
  auto& map = m_document.map();
  const auto name = m_materialName;
  const auto* material = map.materialManager().material(name);
  if (
    !m_games->documentContext() || !catalogueReady() || m_folderScan
    || catalogueRefreshPending() || m_fileSystemChanges != 0
    || m_catalogueMapGeneration != m_document.mapGeneration()
    || m_catalogueRevision != map.materialManager().catalogueRevision() || !material
    || !m_browser->acceptsMaterialName(name)
    || map.worldNode().mapFormat() != mdl::MapFormat::SourceVMF
    || map.isReadOnlyVmfPreview() || !map.isCurrentDocumentStateObservable()
    || map.commandProcessor().isTransactionActive())
  {
    refreshActions();
    return;
  }
  if (button == m_pinstripe)
  {
    const auto result = mdl::pinstripeSelectedFaces(map, name);
    if (result.is_error())
    {
      m_status->setText(QString::fromStdString(std::get<Error>(result.error()).msg));
      refreshActions();
      return;
    }
  }
  else if (button == m_apply)
  {
    const auto faces = map.selection().allBrushFaces();
    if (faces.empty())
    {
      refreshActions();
      return;
    }
    const auto alreadyApplied = std::ranges::all_of(
      faces, [&](const auto& face) { return face.face().materialName() == name; });
    if (
      !alreadyApplied
      && !mdl::setBrushFaceAttributes(
        map, mdl::UpdateBrushFaceAttributes{.materialName = name}))
    {
      m_status->setText(tr(
        "Material was not applied. The Source geometry/selection guard refused this "
        "edit; see the console."));
      refreshActions();
      return;
    }
  }
  map.setCurrentMaterialName(name);
  m_status->setText(
    button != m_use
      ? tr("Material applied. Undo is available for changed faces.")
      : tr("Material selected for new brushes. Existing faces were not changed."));
  refreshActions();
}

void SourceMaterialBrowser::documentLoaded()
{
  hide();
  m_browser->setSelectedMaterial(nullptr);
  m_browser->setFilterText("");
  rebuildFolders();
  selectMaterialName(m_document.map().currentMaterialName());
}

SourceMaterialBrowser* showSourceMaterialBrowser(
  AppController& appController, MapDocument& document, QWidget* owner)
{
  if (!owner || document.map().worldNode().mapFormat() != mdl::MapFormat::SourceVMF)
  {
    return nullptr;
  }
  auto dialogs =
    owner->findChildren<SourceMaterialBrowser*>(QString{}, Qt::FindDirectChildrenOnly);
  auto* dialog = dialogs.empty()
                   ? new SourceMaterialBrowser{appController, document, owner}
                   : dialogs.front();
  dialog->show();
  dialog->raise();
  dialog->activateWindow();
  dialog->focusSearch();
  return dialog;
}
} // namespace tb::ui

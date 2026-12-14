/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include <QDialog>

#include "base/NotifierConnection.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>

class QLabel;
class QLineEdit;
class QPushButton;
class QTimer;
class QTreeWidget;

namespace tb::ui
{
class AppController;
class MapDocument;
class MaterialBrowser;
class SourceAssetPicker;
class SourceMaterialCatalogueTask;

// Modeless, document-owned tool. Browsing is never a map command; explicit actions
// resolve a material name against the current document and use normal model guards.
class SourceMaterialBrowser : public QDialog
{
  Q_OBJECT
private:
  MapDocument& m_document;
  MaterialBrowser* m_browser = nullptr;
  SourceAssetPicker* m_games = nullptr;
  QTreeWidget* m_folders = nullptr;
  QLineEdit* m_path = nullptr;
  QLabel* m_status = nullptr;
  QPushButton* m_apply = nullptr;
  QPushButton* m_pinstripe = nullptr;
  QPushButton* m_use = nullptr;
  QLabel* m_folderStatus = nullptr;
  QPushButton* m_cancelFolders = nullptr;
  QPushButton* m_refreshFolders = nullptr;
  QTimer* m_folderTimer = nullptr;
  struct FolderScan;
  std::unique_ptr<FolderScan> m_folderScan;
  QTimer* m_discoveryTimer = nullptr;
  std::unique_ptr<SourceMaterialCatalogueTask> m_discoveryTask;
  uint64_t m_discoveryEpoch = 0;
  uint64_t m_taskEpoch = 0;
  uint64_t m_taskMapGeneration = 0;
  uint64_t m_taskRevision = 0;
  std::size_t m_fileSystemChanges = 0;
  bool m_refreshQueued = false;
  bool m_preparingRefresh = false;
  bool m_committingRefresh = false;
  std::optional<uint64_t> m_committedRevision;
  bool m_browsingSuspended = false;
  // Revoked intent survives folder rebuilds and picker A-B-A. Authority also
  // requires Map-owned provenance, including across destruction of this tool.
  std::optional<uint64_t> m_invalidDiscoveryMapGeneration;
  uint64_t m_invalidDiscoveryRevision = 0;
  bool m_catalogueReady = false;
  uint64_t m_catalogueRevision = 0;
  uint64_t m_catalogueMapGeneration = 0;
  std::optional<std::string> m_enabledCollectionsToken;
  std::string m_materialName;
  std::size_t m_generation = 0;
  struct Intent
  {
    std::size_t generation;
    QPushButton* button;
  };
  std::optional<Intent> m_intent;
  NotifierConnection m_connections;

public:
  SourceMaterialBrowser(
    AppController& appController, MapDocument& document, QWidget* parent);
  ~SourceMaterialBrowser() override;

  void selectMaterialName(const std::string& name);
  void focusSearch();
  // User-triggered mounted document refresh, not the loaded-folder staging pass.
  void refreshMountedCatalogue();
  bool catalogueRefreshPending() const;
  bool catalogueReady() const;

protected:
  void hideEvent(QHideEvent* event) override;
  void showEvent(QShowEvent* event) override;

private:
  bool documentDiscoveryValid() const;
  void scheduleQueuedRefresh();
  void invalidateDiscovery(bool wait);
  void beforeFileSystemChange();
  void afterFileSystemChange();
  void pollDiscovery();
  void cancelRefresh();
  void rebuildFolders();
  void advanceFolders();
  void cancelFolders();
  void documentChanged();
  void refreshActions();
  void apply(QPushButton* button);
  void documentLoaded();
};

// One independent tool per owning document window, accessible from menu or inspector.
SourceMaterialBrowser* showSourceMaterialBrowser(
  AppController& appController, MapDocument& document, QWidget* owner);
} // namespace tb::ui

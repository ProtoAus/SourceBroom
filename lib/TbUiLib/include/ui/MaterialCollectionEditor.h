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

#pragma once

#include <QWidget>

#include "base/NotifierConnection.h"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

class QListWidget;
class QAbstractButton;
class QLabel;
class QTimer;

namespace tb::ui
{
class MapDocument;

class MaterialCollectionEditor : public QWidget
{
  Q_OBJECT
private:
  MapDocument& m_document;

  QListWidget* m_availableCollectionsList = nullptr;
  QListWidget* m_enabledCollectionsList = nullptr;

  QAbstractButton* m_addCollectionsButton = nullptr;
  QAbstractButton* m_removeCollectionsButton = nullptr;
  QAbstractButton* m_reloadCollectionsButton = nullptr;

  NotifierConnection m_notifierConnection;
  std::optional<std::string> m_enabledProperty;
  bool m_catalogueDirty = true;
  struct SourceLibraryState;
  std::unique_ptr<SourceLibraryState> m_sourceLibraryState;
  QWidget* m_sourceLibrariesPanel = nullptr;
  QListWidget* m_sourceGames = nullptr;
  // Games that the libraries' gameinfo.txt files mount by Steam app ID, each with a
  // check box; the panel is hidden when there are none.
  QWidget* m_sourceMountsPanel = nullptr;
  QListWidget* m_sourceMounts = nullptr;
  QLabel* m_sourceLibraryStatus = nullptr;
  QTimer* m_sourceLibraryTimer = nullptr;
  std::filesystem::path m_sourceLibraryGamePath;
  uint64_t m_sourceLibraryGeneration = 0;
  QString m_sourceLibrarySettingsKey;

public:
  explicit MaterialCollectionEditor(MapDocument& document, QWidget* parent = nullptr);
  ~MaterialCollectionEditor() override;
  bool addSourceLibrary(const std::filesystem::path& directory, bool checked = false);

private:
  void addSelectedMaterialCollections();
  void removeSelectedMaterialCollections();
  void reloadMaterialCollections();
  void availableMaterialCollectionSelectionChanged();
  void enabledMaterialCollectionSelectionChanged();

  bool canAddMaterialCollections() const;
  bool canRemoveMaterialCollections() const;
  bool canReloadMaterialCollections() const;

private:
  void createGui();
  void updateSourceLibraries();
  void updateSourceMounts();
  void pollSourceLibraries();
  void applySourceLibraries();
  void updateButtons();

  void connectObservers();

  void updateUi();

  void updateAllMaterialCollections();
  void updateAvailableMaterialCollections();
  void updateEnabledMaterialCollections();

  std::vector<std::filesystem::path> availableMaterialCollections() const;
  std::vector<std::filesystem::path> enabledMaterialCollections() const;
};

} // namespace tb::ui

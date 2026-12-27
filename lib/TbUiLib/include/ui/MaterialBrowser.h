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
#include <functional>
#include <string>
#include <utility>
#include <vector>

class QAction;
class QLineEdit;
class QScrollBar;
class QToolButton;

namespace tb
{
namespace gl
{
class Material;
class MaterialManager;
} // namespace gl

namespace ui
{
class AppController;
class MapDocument;
class MaterialBrowserView;
enum class MaterialSortOrder;

class MaterialBrowser : public QWidget
{
  Q_OBJECT
private:
  MapDocument& m_document;
  QToolButton* m_sortOrderChoice = nullptr;
  QToolButton* m_groupButton = nullptr;
  QToolButton* m_usedButton = nullptr;
  QToolButton* m_browseButton = nullptr;
  bool m_showBrowseButton = false;
  // Source maps only: which kinds of mounted material are listed. Checked is shown.
  QToolButton* m_showButton = nullptr;
  std::vector<std::pair<uint32_t, QAction*>> m_categoryActions;
  QAction* m_unavailableAction = nullptr;
  QLineEdit* m_filterBox = nullptr;
  QScrollBar* m_scrollBar = nullptr;
  MaterialBrowserView* m_view = nullptr;
  bool m_followCurrentMaterial = true;
  bool m_picksAnyMaterial = false;

  NotifierConnection m_notifierConnection;

public:
  MaterialBrowser(
    AppController& appController, MapDocument& document, QWidget* parent = nullptr);

  const gl::Material* selectedMaterial() const;
  void setSelectedMaterial(const gl::Material* selectedMaterial);
  void revealMaterial(const gl::Material* material);

  // Borrowed alternate manager; detach synchronously before releasing it.
  void setMaterialManager(gl::MaterialManager* manager);
  void setBrowsingEnabled(bool enabled);
  bool acceptsMaterialName(const std::string& name) const;

  void setSortOrder(MaterialSortOrder sortOrder);
  void setGroup(bool group);
  void setHideUnused(bool hideUnused);
  void setFilterText(const std::string& filterText);
  void setMaterialFolder(const std::string& folder);
  // Bit set of mdl::SourceMaterialCategory values this browser leaves out.
  uint32_t hiddenSourceCategories() const;
  void setMatchAllTerms(bool matchAll);
  void setFollowCurrentMaterial(bool follow);
  // For choosing a material for something other than a brush face: every kind is listed
  // unless the filter rejects it, and the Show menu and its stored choices don't apply.
  void pickAnyMaterial(std::function<bool(const gl::Material&)> filter);
  void focusSearch();
  // Only embedded inspectors offer the standalone Source browser, not the browser itself.
  void setShowBrowseButton(bool show);
signals:
  void browseRequested();
  void filterChanged();
  // The kinds of Source material listed here changed (Show menu or a reveal).
  void sourceListingChanged();
  void materialSelected(const gl::Material* material);

private:
  void createGui(AppController& appController);
  void bindEvents();

  void connectObservers();

  void reload();
  void updateSelectedMaterial();
  bool listsSourceMaterials() const;
  void createShowMenu();
  // Apply the stored Source listing choices, or none for other map formats.
  void applySourceListing();
  void updateShowButton();
};

} // namespace ui
} // namespace tb

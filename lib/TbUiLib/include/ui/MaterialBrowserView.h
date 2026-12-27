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

#include "base/NotifierConnection.h"
#include "gl/FontDescriptor.h"
#include "mdl/SourceMaterialCategory.h"
#include "ui/CellView.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

class QScrollBar;

namespace tb
{
namespace gl
{
class Material;
class MaterialManager;
class MaterialCollection;
class VertexArray;
} // namespace gl
namespace render
{
class Transformation;
} // namespace render

namespace ui
{
class AppController;
class MapDocument;

using MaterialGroupData = std::string;

// Folder is a materials-relative directory, not a substring or a VTF filename.
bool materialMatchesFilter(
  std::string_view name, std::string_view folder, std::string_view query, bool matchAll);

// Fit an image into a stable thumbnail slot without changing its aspect ratio.
LayoutBounds materialPreviewBounds(LayoutBounds bounds, const vm::vec2f& imageSize);

enum class MaterialSortOrder
{
  Name,
  Usage
};

class MaterialBrowserView : public CellView
{
  Q_OBJECT
private:
  MapDocument& m_document;
  gl::MaterialManager* m_alternateManager = nullptr;
  bool m_browsingEnabled = true;
  std::size_t m_contextGeneration = 0;
  std::size_t m_layoutBuildCount = 0;
  mutable std::size_t m_nameSortCount = 0;
  mutable std::size_t m_nameSortMaterialCount = 0;

  using CachedNameOrder = std::optional<std::vector<const gl::Material*>>;
  mutable const gl::MaterialManager* m_nameOrderManager = nullptr;
  mutable uint64_t m_nameOrderRevision = 0;
  mutable uint64_t m_nameOrderMapGeneration = 0;
  mutable std::vector<const gl::MaterialCollection*> m_nameOrderCollections;
  mutable CachedNameOrder m_flatNameOrder;
  mutable std::unordered_map<const gl::MaterialCollection*, CachedNameOrder>
    m_collectionNameOrders;
  std::size_t m_thumbnailQuadBuildCount = 0;
  // Catalogue revision whose Material pointers the current layout cells borrow.
  std::optional<uint64_t> m_layoutCatalogueRevision;
  bool m_group = false;
  bool m_hideUnused = false;
  MaterialSortOrder m_sortOrder = MaterialSortOrder::Name;
  std::string m_filterText;
  std::string m_materialFolder;
  bool m_matchAllTerms = false;
  // Source catalogues only. Categories a brush-face picker leaves out, and whether a
  // material whose preview failed to load is left out once that is known. Neither
  // applies while only used materials are listed: what a map uses is always relevant.
  mdl::SourceMaterialCategoryMask m_hiddenCategories = 0;
  bool m_hideUnavailable = false;
  std::function<bool(const gl::Material&)> m_materialFilter;
  bool m_unavailableRelayoutQueued = false;
  std::size_t m_listedMaterialCount = 0;
  std::size_t m_listedGroupCount = 0;
  std::size_t m_catalogueMaterialCount = 0;

  const gl::Material* m_selectedMaterial = nullptr;
  std::unique_ptr<gl::VertexArray> m_materialQuad;
  NotifierConnection m_notifierConnection;

public:
  MaterialBrowserView(
    AppController& appController, QScrollBar* scrollBar, MapDocument& document);
  ~MaterialBrowserView() override;

  void setMaterialManager(gl::MaterialManager* manager);
  void setBrowsingEnabled(bool enabled);
  bool acceptsMaterialName(const std::string& name) const;

  void setSortOrder(MaterialSortOrder sortOrder);
  void setGroup(bool group);
  void setHideUnused(bool hideUnused);
  bool setFilterText(const std::string& filterText);
  bool setMaterialFolder(const std::string& folder);
  void setMatchAllTerms(bool matchAll);
  // Opening a folder of a hidden category still lists it: that is an explicit request.
  void setHiddenSourceCategories(mdl::SourceMaterialCategoryMask hidden);
  mdl::SourceMaterialCategoryMask hiddenSourceCategories() const
  {
    return m_hiddenCategories;
  }
  void setHideUnavailable(bool hideUnavailable);
  // Lists only what the filter accepts, whether or not it is in use.
  void setMaterialFilter(std::function<bool(const gl::Material&)> filter);
  bool hidesUnavailable() const { return m_hideUnavailable; }
  // The category that keeps this material name out of the list, if one does.
  std::optional<mdl::SourceMaterialCategory> hidingCategory(
    std::string_view materialName) const;
  // Materials in the last layout, and in the collections it was built from.
  std::size_t listedMaterialCount() const { return m_listedMaterialCount; }
  // Collection headings in the last layout; none unless grouping is on.
  std::size_t listedGroupCount() const { return m_listedGroupCount; }
  std::size_t catalogueMaterialCount() const { return m_catalogueMaterialCount; }

  const gl::Material* selectedMaterial() const;
  void setSelectedMaterial(const gl::Material* selectedMaterial);

  void revealMaterial(const gl::Material* material);

  // Completed catalogue layout builds, for profiling edit-time invalidations.
  std::size_t layoutBuildCount() const;
  std::size_t nameSortCount() const { return m_nameSortCount; }
  std::size_t nameSortMaterialCount() const { return m_nameSortMaterialCount; }
  std::size_t thumbnailQuadBuildCount() const { return m_thumbnailQuadBuildCount; }

private:
  void reloadMaterials();

protected:
  void doInitLayout(Layout& layout) override;
  void doReloadLayout(Layout& layout) override;
  bool doLayoutIsCurrent() const override;

private:
  void addMaterialsToLayout(
    Layout& layout,
    const std::vector<const gl::Material*>& materials,
    const gl::FontDescriptor& font);
  void addMaterialToLayout(
    Layout& layout, const gl::Material& material, const gl::FontDescriptor& font);

  const gl::MaterialManager& currentManager() const;
  std::vector<const gl::MaterialCollection*> getCollections() const;
  void clearNameOrderCache() const;
  void prepareNameOrderCache(
    const std::vector<const gl::MaterialCollection*>& collections) const;
  CachedNameOrder filteredNameOrder(const CachedNameOrder& cached) const;
  std::vector<const gl::Material*> filterSortAndCache(
    std::vector<const gl::Material*> materials, CachedNameOrder* cached) const;
  std::vector<const gl::Material*> getMaterials(
    const gl::MaterialCollection& collection) const;
  std::vector<const gl::Material*> getMaterials(
    const std::vector<const gl::MaterialCollection*>& collections) const;

  std::vector<const gl::Material*> filterMaterials(
    std::vector<const gl::Material*> materials) const;
  std::vector<const gl::Material*> sortMaterials(
    std::vector<const gl::Material*> materials) const;

  void doClear() override;
  void doRender(gl::Gl& gl, Layout& layout, float y, float height) override;
  bool shouldRenderFocusIndicator() const override;
  const Color& getBackgroundColor() override;

  void renderBounds(gl::Gl& gl, Layout& layout, float y, float height);
  const Color& materialColor(const gl::Material& material) const;
  void renderMaterials(
    gl::Gl& gl,
    Layout& layout,
    float y,
    float height,
    render::Transformation& transformation);

  void doLeftClick(Layout& layout, float x, float y) override;
  QString tooltip(const Cell& cell) override;
  void doContextMenu(Layout& layout, float x, float y, QContextMenuEvent* event) override;

  const gl::Material& cellData(const Cell& cell) const;
signals:
  void materialSelected(const gl::Material* material);
  // Emitted after each layout build; see listedMaterialCount().
  void listedMaterialsChanged();
};

} // namespace ui
} // namespace tb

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

#include "ui/MaterialBrowserView.h"

#include <QApplication>
#include <QClipboard>
#include <QMenu>
#include <QScopeGuard>
#include <QTextStream>
#include <QTimer>

#include "base/PreferenceManager.h"
#include "gl/ActiveShader.h"
#include "gl/FontManager.h"
#include "gl/Material.h"
#include "gl/MaterialCollection.h"
#include "gl/MaterialManager.h"
#include "gl/MaterialRenderFunc.h"
#include "gl/PrimType.h"
#include "gl/Shaders.h"
#include "gl/Texture.h"
#include "gl/TextureFont.h"
#include "gl/VertexArray.h"
#include "gl/VertexType.h"
#include "mdl/Map.h"
#include "mdl/Map_Assets.h"
#include "mdl/Map_Selection.h"
#include "mdl/SourceMaterialCategory.h"
#include "prefs/Preferences.h"
#include "render/Transformation.h"
#include "ui/MapDocument.h"
#include "ui/QPathUtils.h"

#include "kd/contracts.h"
#include "kd/ranges/to.h"
#include "kd/string_compare.h"
#include "kd/string_compare_detail.h"
#include "kd/string_compare_natural.h"
#include "kd/string_utils.h"
#include "kd/vector_utils.h"

#include "vm/mat.h"
#include "vm/mat_ext.h"
#include "vm/vec.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <functional>
#include <numeric>
#include <optional>
#include <ranges>
#include <string>
#include <unordered_set>
#include <variant>
#include <vector>

namespace tb::ui
{

namespace
{
bool materialMatchesFilterTerms(
  const std::string_view name,
  const std::string_view folder,
  const std::vector<std::string>& terms,
  const bool matchAll)
{
  if (!folder.empty()
      && (!kdl::ci::str_is_prefix(name, folder)
          || (folder.back() != '/'
              && (name.size() <= folder.size() || name[folder.size()] != '/'))))
  {
    return false;
  }
  const auto matches = [&](const auto& term) {
    return kdl::ci::str_contains(name, term);
  };
  return terms.empty()
         || (matchAll ? std::ranges::all_of(terms, matches) : std::ranges::any_of(terms, matches));
}

// Whether std::tolower, which kdl::ci::char_less folds with, maps ASCII as A-Z to a-z
// in the current locale. It does not in Turkish and Azeri locales ('I' stays 'I'), and
// then every pair must use the original comparator or the order is inconsistent.
bool localeFoldsAsciiPlainly()
{
  // Called through a volatile pointer: GCC otherwise evaluates tolower as a builtin
  // with "C" locale semantics and removes the probe.
  int (*volatile lower)(int) = std::tolower;
  for (auto c = 0; c < 128; ++c)
  {
    if (lower(c) != (c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c))
    {
      return false;
    }
  }
  return true;
}

std::optional<std::string> foldedMaterialName(const std::string_view name)
{
  // In a locale that passes localeFoldsAsciiPlainly, plain comparison of an ASCII
  // name folded like this orders like kdl::ci::char_less. A name with any
  // other byte returns nothing and keeps the original comparator, since tolower treats
  // those bytes differently from a signed char comparison.
  auto result = std::string{name};
  for (auto& c : result)
  {
    const auto byte = static_cast<unsigned char>(c);
    if (byte >= 0x80)
    {
      return std::nullopt;
    }
    if (byte >= 'A' && byte <= 'Z')
    {
      c = static_cast<char>(byte - 'A' + 'a');
    }
  }
  return result;
}

} // namespace

bool materialMatchesFilter(
  const std::string_view name,
  const std::string_view folder,
  const std::string_view query,
  const bool matchAll)
{
  return materialMatchesFilterTerms(
    name, folder, kdl::str_split(query, matchAll ? " \t\r\n" : " "), matchAll);
}

LayoutBounds materialPreviewBounds(LayoutBounds bounds, const vm::vec2f& imageSize)
{
  if (
    !std::isfinite(imageSize.x()) || !std::isfinite(imageSize.y()) || imageSize.x() <= 0
    || imageSize.y() <= 0)
  {
    return bounds;
  }
  const auto scale =
    std::min(bounds.width / imageSize.x(), bounds.height / imageSize.y());
  const auto width = scale * imageSize.x();
  const auto height = scale * imageSize.y();
  if (!std::isfinite(width) || !std::isfinite(height))
  {
    return bounds;
  }
  return {
    bounds.x + (bounds.width - width) / 2,
    bounds.y + (bounds.height - height) / 2,
    width,
    height};
}

MaterialBrowserView::MaterialBrowserView(
  AppController& appController, QScrollBar* scrollBar, MapDocument& document)
  : CellView{appController, scrollBar}
  , m_document{document}
{
  m_notifierConnection += m_document.materialUsageCountsDidChangeNotifier.connect([this] {
    if (m_hideUnused || m_sortOrder == MaterialSortOrder::Usage)
    {
      reloadMaterials();
    }
    else
    {
      // Counts change border colors, not name order or thumbnail geometry.
      update();
    }
  });
  m_notifierConnection +=
    m_document.resourcesWereProcessedNotifier.connect([this](const auto&) {
      // Stable slots retain scroll position as images arrive. Fit aspect at draw time.
      update();
    });
}

MaterialBrowserView::~MaterialBrowserView()
{
  clear();
}

void MaterialBrowserView::setMaterialManager(gl::MaterialManager* manager)
{
  m_selectedMaterial = nullptr;
  clearNameOrderCache();
  m_alternateManager = manager;
  ++m_contextGeneration;
  reloadMaterials();
}

void MaterialBrowserView::setBrowsingEnabled(const bool enabled)
{
  m_browsingEnabled = enabled;
  if (!enabled)
  {
    clearNameOrderCache();
  }
  ++m_contextGeneration;
  m_selectedMaterial = nullptr;
  reloadMaterials();
}

bool MaterialBrowserView::acceptsMaterialName(const std::string& name) const
{
  return m_browsingEnabled && !hidingCategory(name)
         && materialMatchesFilter(name, m_materialFolder, m_filterText, m_matchAllTerms);
}

void MaterialBrowserView::setSortOrder(const MaterialSortOrder sortOrder)
{
  if (sortOrder != m_sortOrder)
  {
    m_sortOrder = sortOrder;
    reloadMaterials();
  }
}

void MaterialBrowserView::setGroup(const bool group)
{
  if (group != m_group)
  {
    m_group = group;
    reloadMaterials();
  }
}

void MaterialBrowserView::setHideUnused(const bool hideUnused)
{
  if (hideUnused != m_hideUnused)
  {
    m_hideUnused = hideUnused;
    reloadMaterials();
  }
}

bool MaterialBrowserView::setFilterText(const std::string& filterText)
{
  if (filterText == m_filterText)
  {
    return false;
  }
  m_filterText = filterText;
  ++m_contextGeneration;
  reloadMaterials();
  return true;
}

bool MaterialBrowserView::setMaterialFolder(const std::string& folder)
{
  if (m_materialFolder == folder)
  {
    return false;
  }
  m_materialFolder = folder;
  ++m_contextGeneration;
  reloadMaterials();
  return true;
}

void MaterialBrowserView::setMatchAllTerms(const bool matchAll)
{
  if (m_matchAllTerms != matchAll)
  {
    m_matchAllTerms = matchAll;
    ++m_contextGeneration;
    reloadMaterials();
  }
}

void MaterialBrowserView::setHiddenSourceCategories(
  const mdl::SourceMaterialCategoryMask hidden)
{
  // World materials are what the browser is for; they cannot be hidden.
  const auto mask = hidden & mdl::NonWorldSourceMaterialCategories;
  if (m_hiddenCategories != mask)
  {
    m_hiddenCategories = mask;
    ++m_contextGeneration;
    reloadMaterials();
  }
}

void MaterialBrowserView::setHideUnavailable(const bool hideUnavailable)
{
  if (m_hideUnavailable != hideUnavailable)
  {
    m_hideUnavailable = hideUnavailable;
    reloadMaterials();
  }
}

void MaterialBrowserView::setMaterialFilter(
  std::function<bool(const gl::Material&)> filter)
{
  m_materialFilter = std::move(filter);
  ++m_contextGeneration;
  reloadMaterials();
}

std::optional<mdl::SourceMaterialCategory> MaterialBrowserView::hidingCategory(
  const std::string_view materialName) const
{
  if (m_hiddenCategories == 0 || m_hideUnused)
  {
    return std::nullopt;
  }
  const auto category = mdl::sourceMaterialCategory(materialName);
  const auto folderCategory = mdl::sourceMaterialFolderCategory(m_materialFolder);
  return (m_hiddenCategories & mdl::sourceMaterialCategoryBit(category)) != 0
             && category != folderCategory
           ? std::optional{category}
           : std::nullopt;
}

const gl::Material* MaterialBrowserView::selectedMaterial() const
{
  return m_selectedMaterial;
}

void MaterialBrowserView::setSelectedMaterial(const gl::Material* selectedMaterial)
{
  if (m_selectedMaterial != selectedMaterial)
  {
    m_selectedMaterial = selectedMaterial;
    update();
  }
}

void MaterialBrowserView::revealMaterial(const gl::Material* material)
{
  scrollToCell([&](const Cell& cell) {
    const auto& cellMaterial = cellData(cell);
    return &cellMaterial == material;
  });
}

std::size_t MaterialBrowserView::layoutBuildCount() const
{
  return m_layoutBuildCount;
}

void MaterialBrowserView::reloadMaterials()
{
  invalidate();
  update();
}

void MaterialBrowserView::doInitLayout(Layout& layout)
{
  const auto scaleFactor = pref(Preferences::MaterialBrowserIconSize);

  layout.setOuterMargin(5.0f);
  layout.setGroupMargin(5.0f);
  layout.setRowMargin(15.0f);
  layout.setCellMargin(10.0f);
  layout.setTitleMargin(2.0f);
  layout.setCellWidth(scaleFactor * 64.0f, scaleFactor * 64.0f);
  layout.setCellHeight(scaleFactor * 64.0f, scaleFactor * 64.0f);
}

void MaterialBrowserView::doReloadLayout(Layout& layout)
{
  ++m_layoutBuildCount;
  m_layoutCatalogueRevision.reset();
  if (!m_browsingEnabled)
  {
    clearNameOrderCache();
    m_catalogueMaterialCount = 0;
    m_listedMaterialCount = 0;
    m_listedGroupCount = 0;
    emit listedMaterialsChanged();
    return;
  }
  m_layoutCatalogueRevision = currentManager().catalogueRevision();
  const auto collections = getCollections();
  prepareNameOrderCache(collections);
  const auto& fontPath = pref(Preferences::RendererFontPath);
  const auto fontSize = pref(Preferences::BrowserFontSize);
  contract_assert(fontSize > 0);

  const auto font = gl::FontDescriptor{fontPath, size_t(fontSize)};

  m_catalogueMaterialCount = 0;
  m_listedMaterialCount = 0;
  m_listedGroupCount = 0;
  for (const auto* collection : collections)
  {
    m_catalogueMaterialCount += collection->materials().size();
  }
  if (m_group)
  {
    for (const auto* collection : collections)
    {
      auto materials = getMaterials(*collection);
      if (materials.empty() && (m_hiddenCategories != 0 || m_hideUnavailable))
      {
        // No empty heading for each of the thousands of model and icon folders.
        continue;
      }
      m_listedMaterialCount += materials.size();
      ++m_listedGroupCount;
      layout.addGroup(collection->path().string(), float(fontSize) + 2.0f);
      addMaterialsToLayout(layout, materials, font);
    }
  }
  else
  {
    const auto materials = getMaterials(collections);
    m_listedMaterialCount = materials.size();
    addMaterialsToLayout(layout, materials, font);
  }
  emit listedMaterialsChanged();
}

bool MaterialBrowserView::doLayoutIsCurrent() const
{
  // A catalogue can be replaced (reload, game/content change, another map) before the
  // collection notification reaches this view; its cells would then point at freed
  // Materials. Revisions are process-unique, so this also catches a replaced manager.
  return !m_layoutCatalogueRevision
         || *m_layoutCatalogueRevision == currentManager().catalogueRevision();
}

const gl::MaterialManager& MaterialBrowserView::currentManager() const
{
  return m_alternateManager ? *m_alternateManager : m_document.map().materialManager();
}

void MaterialBrowserView::addMaterialsToLayout(
  Layout& layout,
  const std::vector<const gl::Material*>& materials,
  const gl::FontDescriptor& font)
{
  for (const auto* material : materials)
  {
    addMaterialToLayout(layout, *material, font);
  }
}

void MaterialBrowserView::addMaterialToLayout(
  Layout& layout, const gl::Material& material, const gl::FontDescriptor& font)
{
  const auto maxCellWidth = layout.maxCellWidth();

  const auto materialName = std::filesystem::path{material.name()}.filename().string();
  const auto titleHeight = fontManager().font(font).measure(materialName).y();

  const auto slotSize = pref(Preferences::MaterialBrowserIconSize) * 64.0f;

  layout.addItem(
    &material, materialName, slotSize, slotSize, maxCellWidth, titleHeight + 4.0f);
}

std::vector<const gl::MaterialCollection*> MaterialBrowserView::getCollections() const
{
  if (!m_browsingEnabled)
  {
    return {};
  }
  if (m_alternateManager)
  {
    auto result = std::vector<const gl::MaterialCollection*>{};
    for (const auto& collection : m_alternateManager->collections())
    {
      result.push_back(&collection);
    }
    return result;
  }
  const auto& map = m_document.map();
  const auto enabledPaths = mdl::enabledMaterialCollections(map);
  const auto enabledMaterialCollections =
    std::unordered_set<std::filesystem::path>{enabledPaths.begin(), enabledPaths.end()};

  auto result = std::vector<const gl::MaterialCollection*>{};
  for (const auto& collection : map.materialManager().collections())
  {
    if (enabledMaterialCollections.contains(collection.path()))
    {
      result.push_back(&collection);
    }
  }
  return result;
}

void MaterialBrowserView::clearNameOrderCache() const
{
  m_nameOrderManager = nullptr;
  m_nameOrderRevision = 0;
  m_nameOrderMapGeneration = 0;
  m_nameOrderCollections.clear();
  m_flatNameOrder.reset();
  m_collectionNameOrders.clear();
}

void MaterialBrowserView::prepareNameOrderCache(
  const std::vector<const gl::MaterialCollection*>& collections) const
{
  const auto* manager = &currentManager();
  const auto generation = m_document.mapGeneration();
  const auto revision = manager->catalogueRevision();
  // Check publication/lifetime keys before ever dereferencing borrowed cache entries.
  // Enabled paths may change without publishing a different material catalogue.
  if (
    m_nameOrderMapGeneration != generation || m_nameOrderManager != manager
    || m_nameOrderRevision != revision || m_nameOrderCollections != collections)
  {
    clearNameOrderCache();
    m_nameOrderManager = manager;
    m_nameOrderRevision = revision;
    m_nameOrderMapGeneration = generation;
    m_nameOrderCollections = collections;
  }
}

MaterialBrowserView::CachedNameOrder MaterialBrowserView::filteredNameOrder(
  const CachedNameOrder& cached) const
{
  if (!cached)
  {
    return std::nullopt;
  }
  auto materials = filterMaterials(*cached);
  // A strict remaining order has a unique result under the original comparator.
  // Equivalent names MUST use the original input/subset std::sort, whose tie order
  // is unstable. This also detects live in-place name changes that disturb order.
  if (
    std::ranges::adjacent_find(
      materials,
      [](const auto* lhs, const auto* rhs) {
        return !kdl::ci::string_less_natural{}(lhs->name(), rhs->name());
      })
    != materials.end())
  {
    return std::nullopt;
  }
  return materials;
}

std::vector<const gl::Material*> MaterialBrowserView::filterSortAndCache(
  std::vector<const gl::Material*> materials, CachedNameOrder* cached) const
{
  const auto count = materials.size();
  materials = sortMaterials(filterMaterials(std::move(materials)));
  // Only retain a full source order. A cold narrow query still sorts only its
  // matches, never the entire catalogue merely to populate a cache.
  if (cached && materials.size() == count)
  {
    *cached = materials;
  }
  return materials;
}

std::vector<const gl::Material*> MaterialBrowserView::getMaterials(
  const gl::MaterialCollection& collection) const
{
  auto* cached = m_sortOrder == MaterialSortOrder::Name
                   ? &m_collectionNameOrders[&collection]
                   : nullptr;
  if (cached)
  {
    if (auto materials = filteredNameOrder(*cached))
    {
      return std::move(*materials);
    }
  }
  return filterSortAndCache(
    collection.materials() | std::views::transform([](const auto& t) { return &t; })
      | kdl::ranges::to<std::vector>(),
    cached);
}

std::vector<const gl::Material*> MaterialBrowserView::getMaterials(
  const std::vector<const gl::MaterialCollection*>& collections) const
{
  auto* cached = m_sortOrder == MaterialSortOrder::Name ? &m_flatNameOrder : nullptr;
  if (cached)
  {
    if (auto materials = filteredNameOrder(*cached))
    {
      return std::move(*materials);
    }
  }
  auto materials = std::vector<const gl::Material*>{};
  for (const auto* collection : collections)
  {
    for (const auto& material : collection->materials())
    {
      materials.push_back(&material);
    }
  }
  return filterSortAndCache(std::move(materials), cached);
}

std::vector<const gl::Material*> MaterialBrowserView::filterMaterials(
  std::vector<const gl::Material*> materials) const
{
  if (m_hideUnused)
  {
    std::erase_if(
      materials, [](const auto* material) { return material->usageCount() == 0; });
  }
  else
  {
    // An opened folder of a hidden category is listed anyway; see hidingCategory().
    const auto hidden = m_hiddenCategories
                        & ~mdl::sourceMaterialCategoryBit(
                          mdl::sourceMaterialFolderCategory(m_materialFolder));
    if (hidden != 0 || m_hideUnavailable)
    {
      std::erase_if(materials, [&](const auto* material) {
        return (hidden
                & mdl::sourceMaterialCategoryBit(
                  mdl::sourceMaterialCategory(material->name())))
                 != 0
               || (m_hideUnavailable
                   && std::holds_alternative<gl::ResourceFailed>(
                     material->textureResource().state()));
      });
    }
  }
  if (m_materialFilter)
  {
    std::erase_if(
      materials, [&](const auto* material) { return !m_materialFilter(*material); });
  }
  const auto terms = kdl::str_split(m_filterText, m_matchAllTerms ? " \t\r\n" : " ");
  std::erase_if(materials, [&](const auto* material) {
    return !materialMatchesFilterTerms(
      material->name(), m_materialFolder, terms, m_matchAllTerms);
  });
  return materials;
}

std::vector<const gl::Material*> MaterialBrowserView::sortMaterials(
  std::vector<const gl::Material*> materials) const
{
  // Fold each name once instead of calling tolower for every character of every
  // comparison, which dominated the first layout of a large catalogue. Sorting indices
  // with an equivalent comparator keeps std::sort's exact permutation, ties included.
  const auto plainFold = localeFoldsAsciiPlainly();
  const auto folded =
    materials | std::views::transform([&](const auto* material) {
      return plainFold ? foldedMaterialName(material->name()) : std::nullopt;
    })
    | kdl::ranges::to<std::vector>();
  const auto compareNames = [&](const size_t lhs, const size_t rhs) {
    const auto& lhsName = materials[lhs]->name();
    const auto& rhsName = materials[rhs]->name();
    if (folded[lhs] && folded[rhs])
    {
      const auto result =
        kdl::str_compare_natural(*folded[lhs], *folded[rhs], std::less<char>{});
      return result != 0 ? result < 0 : lhsName < rhsName;
    }
    return kdl::ci::string_less_natural{}(lhsName, rhsName);
  };

  auto order = std::vector<size_t>(materials.size());
  std::iota(order.begin(), order.end(), size_t{0});
  switch (m_sortOrder)
  {
  case MaterialSortOrder::Name:
    ++m_nameSortCount;
    m_nameSortMaterialCount += materials.size();
    std::sort(order.begin(), order.end(), compareNames);
    break;
  case MaterialSortOrder::Usage:
    std::sort(order.begin(), order.end(), [&](const size_t lhs, const size_t rhs) {
      const auto lhsCount = materials[lhs]->usageCount();
      const auto rhsCount = materials[rhs]->usageCount();
      return lhsCount < rhsCount   ? false
             : lhsCount > rhsCount ? true
                                   : compareNames(lhs, rhs);
    });
    break;
    switchDefault();
  }
  return order | std::views::transform([&](const auto index) { return materials[index]; })
         | kdl::ranges::to<std::vector>();
}

void MaterialBrowserView::doClear()
{
  m_layoutCatalogueRevision.reset();
  clearNameOrderCache();
}

void MaterialBrowserView::doRender(
  gl::Gl& gl, Layout& layout, const float y, const float height)
{
  const auto viewLeft = float(0);
  const auto viewTop = float(size().height());
  const auto viewRight = float(size().width());
  const auto viewBottom = float(0);

  auto transformation = render::Transformation{
    gl,
    vm::ortho_matrix(-1.0f, 1.0f, viewLeft, viewTop, viewRight, viewBottom),
    vm::view_matrix(vm::vec3f{0, 0, -1}, vm::vec3f{0, 1, 0})
      * vm::translation_matrix(vm::vec3f{0.0f, 0.0f, 0.1f})};

  renderBounds(gl, layout, y, height);
  renderMaterials(gl, layout, y, height, transformation);
}

bool MaterialBrowserView::shouldRenderFocusIndicator() const
{
  return false;
}

const Color& MaterialBrowserView::getBackgroundColor()
{
  return pref(Preferences::BrowserBackgroundColor);
}

void MaterialBrowserView::renderBounds(
  gl::Gl& gl, Layout& layout, const float y, const float height)
{
  using BoundsVertex = gl::VertexTypes::P2C4::Vertex;
  auto vertices = std::vector<BoundsVertex>{};

  for (const auto& group : layout.groups())
  {
    if (group.intersectsY(y, height))
    {
      for (const auto& row : group.rows())
      {
        if (row.intersectsY(y, height))
        {
          for (const auto& cell : row.cells())
          {
            const auto& bounds = cell.itemBounds();
            const auto& material = cellData(cell);
            const auto& color = materialColor(material);
            vertices.emplace_back(
              vm::vec2f{bounds.left() - 2.0f, height - (bounds.top() - 2.0f - y)},
              color.to<RgbaF>().toVec());
            vertices.emplace_back(
              vm::vec2f{bounds.left() - 2.0f, height - (bounds.bottom() + 2.0f - y)},
              color.to<RgbaF>().toVec());
            vertices.emplace_back(
              vm::vec2f{bounds.right() + 2.0f, height - (bounds.bottom() + 2.0f - y)},
              color.to<RgbaF>().toVec());
            vertices.emplace_back(
              vm::vec2f{bounds.right() + 2.0f, height - (bounds.top() - 2.0f - y)},
              color.to<RgbaF>().toVec());
          }
        }
      }
    }
  }

  auto vertexArray = gl::VertexArray::move(std::move(vertices));
  auto shader =
    gl::ActiveShader{gl, shaderManager(), gl::Shaders::MaterialBrowserBorderShader};

  vertexArray.prepare(gl, vboManager());

  if (vertexArray.setup(gl, shader.program()))
  {
    vertexArray.render(gl, gl::PrimType::Quads);
    vertexArray.cleanup(gl, shader.program());
  }
}

const Color& MaterialBrowserView::materialColor(const gl::Material& material) const
{
  if (&material == m_selectedMaterial)
  {
    return pref(Preferences::MaterialBrowserSelectedColor);
  }
  if (material.usageCount() > 0)
  {
    return pref(Preferences::MaterialBrowserUsedColor);
  }
  return pref(Preferences::MaterialBrowserDefaultColor);
}

void MaterialBrowserView::renderMaterials(
  gl::Gl& gl,
  Layout& layout,
  const float y,
  const float height,
  render::Transformation& transformation)
{
  using Vertex = gl::VertexTypes::P2Uv2::Vertex;

  auto shader = gl::ActiveShader{gl, shaderManager(), gl::Shaders::MaterialBrowserShader};
  shader.set("ApplyTinting", false);
  shader.set("Material", 0);
  shader.set("SourceBlendMaterial", 1);
  shader.set("ApplySourceBlend", false);
  shader.set("Brightness", pref(Preferences::Brightness));
  if (!m_materialQuad)
  {
    m_materialQuad = std::make_unique<gl::VertexArray>(gl::VertexArray::move(
      std::vector<Vertex>{
        Vertex{{0, 0}, {0, 0}},
        Vertex{{0, 1}, {0, 1}},
        Vertex{{1, 1}, {1, 1}},
        Vertex{{1, 0}, {1, 0}}}));
    ++m_thumbnailQuadBuildCount;
  }
  auto& quad = *m_materialQuad;
  quad.prepare(gl, vboManager());
  if (!quad.setup(gl, shader.program()))
  {
    return;
  }
  const auto cleanupQuad = qScopeGuard([&] { quad.cleanup(gl, shader.program()); });
  auto unavailableListed = false;

  for (const auto& group : layout.groups())
  {
    if (group.intersectsY(y, height))
    {
      for (const auto& row : group.rows())
      {
        if (row.intersectsY(y, height))
        {
          for (const auto& cell : row.cells())
          {
            const auto& material = cellData(cell);
            const auto* texture = material.texture();
            const auto bounds =
              texture ? materialPreviewBounds(cell.itemBounds(), texture->sizef())
                      : cell.itemBounds();

            // One persistent unit quad; only its model transform changes per
            // cell. RAII restores the browser transform for subsequent cells.
            const auto cellTransform = render::MultiplyModelMatrix{
              transformation,
              vm::translation_matrix(
                vm::vec3f{bounds.left(), height - (bounds.top() - y), 0})
                * vm::scaling_matrix(vm::vec3f{bounds.width, -bounds.height, 1})};

            gl::setAlphaFuncUniforms(shader, &material);
            // Thumbnail resampling is independent of a pixel-art world-view choice.
            material.activate(gl, GL_LINEAR_MIPMAP_LINEAR, GL_LINEAR);
            const auto failed = std::holds_alternative<gl::ResourceFailed>(
              material.textureResource().state());
            shader.set(
              "PreviewState",
              texture && texture->isReady() ? 0
              : failed                      ? 2
                                            : 1);
            unavailableListed = unavailableListed || failed;
            // A blend material shows its second texture too (the face renderer
            // weights the two by the displacement's painted blend instead).
            const auto* second =
              texture && texture->isReady() ? texture->sourceBlendTexture() : nullptr;
            auto blended = false;
            if (second)
            {
              gl.activeTexture(GL_TEXTURE1);
              blended = second->activate(gl, GL_LINEAR_MIPMAP_LINEAR, GL_LINEAR);
              gl.activeTexture(GL_TEXTURE0);
              shader.set("ApplySourceBlend", blended);
            }

            quad.render(gl, gl::PrimType::Quads);

            if (blended)
            {
              gl.activeTexture(GL_TEXTURE1);
              second->deactivate(gl);
              gl.activeTexture(GL_TEXTURE0);
              shader.set("ApplySourceBlend", false);
            }
            material.deactivate(gl);
            shader.set("PreviewState", 0); // This shader is shared with face previews.
          }
        }
      }
    }
  }
  if (
    unavailableListed && m_hideUnavailable && !m_hideUnused
    && !m_unavailableRelayoutQueued)
  {
    // A preview is only requested, and so only known to be unavailable, once its tile
    // is drawn. Rebuild after this paint; the filter then leaves the material out.
    m_unavailableRelayoutQueued = true;
    QTimer::singleShot(0, this, [this] {
      m_unavailableRelayoutQueued = false;
      reloadMaterials();
    });
  }
}

void MaterialBrowserView::doLeftClick(Layout& layout, const float x, const float y)
{
  if (const auto* cell = layout.cellAt(x, y))
  {
    const auto& material = cellData(*cell);
    setSelectedMaterial(&material);
    emit materialSelected(&material);

    update();
  }
}

QString MaterialBrowserView::tooltip(const Cell& cell)
{
  const auto& material = cellData(cell);

  auto tooltip = QString{};
  auto ss = QTextStream{&tooltip};
  ss << QString::fromStdString(material.name()) << "\n";

  if (const auto* texture = material.texture())
  {
    ss << texture->width() << "x" << texture->height();
    if (material.relativePath().extension() == ".vmt")
    {
      ss << tr(
        "\nStatic editor image; Source shader effects/proxies may be approximated.");
    }
  }
  else if (
    const auto* failed =
      std::get_if<gl::ResourceFailed>(&material.textureResource().state()))
  {
    ss << tr("Preview unavailable: %1").arg(QString::fromStdString(failed->error));
  }
  else
  {
    ss << tr("Loading supported preview...");
  }
  if (material.relativePath().extension() == ".vmt")
  {
    // Several games can be mounted at once; say which one this material is from.
    if (const auto mount = material.mountPath(); !mount.empty())
    {
      ss << tr("\nFrom %1").arg(pathAsQString(mount));
    }
  }
  return tooltip;
}

void MaterialBrowserView::doContextMenu(
  Layout& layout, float x, float y, QContextMenuEvent* event)
{
  if (const auto* cell = layout.cellAt(x, y))
  {
    auto menu = QMenu{this};
    const auto name = cellData(*cell).name();
    const auto contextGeneration = m_contextGeneration;
    if (!m_alternateManager)
    {
      menu.addAction(tr("Select Faces"), this, [this, name, contextGeneration]() {
        if (contextGeneration != m_contextGeneration || !m_browsingEnabled)
        {
          return;
        }
        selectBrushFacesWithMaterial(m_document.map(), name);
      });
      menu.addAction(tr("Select Brushes"), this, [this, name, contextGeneration]() {
        if (contextGeneration != m_contextGeneration || !m_browsingEnabled)
        {
          return;
        }
        selectBrushesWithMaterial(m_document.map(), name);
      });
      menu.addSeparator();
    }
    menu.addAction(tr("Copy Name"), this, [name]() {
      QApplication::clipboard()->setText(QString::fromStdString(name));
    });

    menu.exec(event->globalPos());
  }
}

const gl::Material& MaterialBrowserView::cellData(const Cell& cell) const
{
  return *cell.itemAs<const gl::Material*>();
}

} // namespace tb::ui

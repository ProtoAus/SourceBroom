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
#include "el/Expression.h"
#include "gl/FontDescriptor.h"
#include "gl/VertexType.h"
#include "ui/CellView.h"

#include "kd/flat_map.h"

#include "vm/bbox.h"
#include "vm/quat.h" // IWYU pragma: keep

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace tb
{
class Logger;

namespace gl
{
class MaterialRenderer;
class ResourceId;
} // namespace gl

namespace mdl
{
enum class EntityDefinitionSortOrder;
enum class MapFormat;
enum class Orientation;

struct EntityDefinition;
} // namespace mdl

namespace render
{
class FontDescriptor;
class Transformation;
} // namespace render

namespace ui
{
class AppController;
class MapDocument;

vm::quatf entityBrowserModelRotation(
  mdl::MapFormat format,
  std::string_view classname,
  mdl::Orientation orientation,
  const vm::quatf& rotation);

using EntityGroupData = std::string;

struct EntityCellData
{
  using EntityRenderer = gl::MaterialRenderer;
  const mdl::EntityDefinition& entityDefinition;
  EntityRenderer* modelRenderer;
  mdl::Orientation modelOrientation;
  gl::FontDescriptor fontDescriptor;
  vm::bbox3f bounds;
  vm::mat4x4f transform;
  vm::vec3f modelScale;
};

class EntityBrowserView : public CellView
{
  Q_OBJECT
private:
  using EntityRenderer = gl::MaterialRenderer;

  using TextVertex = gl::VertexTypes::P2Uv2C4::Vertex;
  using StringMap = kdl::flat_map<gl::FontDescriptor, std::vector<TextVertex>>;

  static constexpr auto CameraPosition = vm::vec3f{256.0f, 0.0f, 0.0f};
  static constexpr auto CameraDirection = vm::vec3f{-1, 0, 0};
  static constexpr auto CameraUp = vm::vec3f{0, 0, 1};

  MapDocument& m_document;
  std::optional<el::ExpressionNode> m_defaultScaleModelExpression;
  vm::quatf m_rotation;

  bool m_group = false;
  // Source maps: groups are kinds of entity in order of use (mdl::SourceEntityCategory)
  // under a group of the classes placed most recently, not the name's first word.
  bool m_groupByKind = false;
  std::vector<std::string> m_recentClassnames;
  bool m_hideUnused = false;
  mdl::EntityDefinitionSortOrder m_sortOrder;
  std::string m_filterText;
  // Definition and model revisions whose pointers the current layout cells borrow.
  std::optional<std::pair<uint64_t, uint64_t>> m_layoutRevisions;

  std::vector<std::string> m_groupTitles;

  NotifierConnection m_notifierConnection;

public:
  EntityBrowserView(
    AppController& appController, QScrollBar* scrollBar, MapDocument& document);
  ~EntityBrowserView() override;

public:
  void setDefaultModelScaleExpression(
    std::optional<el::ExpressionNode> defaultModelScaleExpression);

  void setSortOrder(mdl::EntityDefinitionSortOrder sortOrder);
  void setGroup(bool group);
  void setGroupByKind(bool groupByKind);
  // Most recent first. Shown as the first group when grouping by kind.
  void setRecentClassnames(std::vector<std::string> classnames);
  // The headings of the last layout, in order; empty when not grouped.
  const std::vector<std::string>& groupTitles() const { return m_groupTitles; }
  void setHideUnused(bool hideUnused);
  void setFilterText(const std::string& filterText);

private:
  void doInitLayout(Layout& layout) override;
  void doReloadLayout(Layout& layout) override;
  bool doLayoutIsCurrent() const override;

  bool dndEnabled() override;
  QString dndData(const Cell& cell) override;

  void resourcesWereProcessed(const std::vector<gl::ResourceId>& resources);

  // Whether the Used and search filters let the definition through.
  bool lists(const mdl::EntityDefinition& definition) const;
  void addEntitiesToLayout(
    Layout& layout,
    const std::vector<const mdl::EntityDefinition*>& definitions,
    const gl::FontDescriptor& font);
  void addEntityToLayout(
    Layout& layout,
    const mdl::EntityDefinition& definition,
    const gl::FontDescriptor& font);

  void doClear() override;
  void doRender(gl::Gl& gl, Layout& layout, float y, float height) override;
  bool shouldRenderFocusIndicator() const override;
  const Color& getBackgroundColor() override;

  void renderBounds(gl::Gl& gl, Layout& layout, float y, float height);

  class MeshFunc;
  void renderModels(
    gl::Gl& gl,
    Layout& layout,
    float y,
    float height,
    render::Transformation& transformation);

  vm::mat4x4f itemTransformation(const Cell& cell, float y, float height) const;

  QString tooltip(const Cell& cell) override;

  const EntityCellData& cellData(const Cell& cell) const;
};

} // namespace ui
} // namespace tb

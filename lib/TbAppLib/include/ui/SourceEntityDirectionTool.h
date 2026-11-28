/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include "base/NotifierConnection.h"
#include "mdl/SourceEntityDirection.h"
#include "ui/RotateHandle.h"
#include "ui/RotateHandleController.h"
#include "ui/Tool.h"

#include <memory>
#include <optional>
#include <string>

namespace tb::mdl
{
class EntityNode;
}
namespace tb::ui
{
class MapDocument;
class ToolController;
class SourceDirectionDragState;

struct SourceEntityDirectionTarget
{
  mdl::EntityNode* node;
  std::string nativeId;
  std::string key;
  std::string value;
  bool propertyPresent;
  mdl::SourceEntityDirection direction;
  vm::vec3d center;
};

// An opt-in, property-only Source tool. Never delegates to geometry rotation.
class SourceEntityDirectionTool : public Tool, public RotateHandleDelegate
{
private:
  MapDocument& m_document;
  RotateHandle m_handle;
  std::weak_ptr<SourceDirectionDragState> m_drag;
  NotifierConnection m_connection;

public:
  explicit SourceEntityDirectionTool(MapDocument& document);
  ~SourceEntityDirectionTool() override;
  std::optional<SourceEntityDirectionTarget> target() const;
  bool canEdit() const;
  bool setValue(const std::string& value);
  void updateHandle();
  void renderArrow(render::RenderContext& context, render::RenderBatch& batch) const;

  Tool& tool() override;
  const Tool& tool() const override;
  const RotateHandle& handle() const;
  RotateHandle& handle() override;
  const mdl::Grid& grid() const override;
  double handleSnapAngle() const override;
  vm::vec3d handleCenter() const override;
  void setHandleCenter(const vm::vec3d&) override;
  std::unique_ptr<RingDragTracker> beginRingDrag() override;

private:
  bool doActivate() override;
  bool doDeactivate() override;
  void cancelDrag();
};

std::unique_ptr<ToolController> createSourceEntityDirectionToolController(
  SourceEntityDirectionTool& tool);
} // namespace tb::ui

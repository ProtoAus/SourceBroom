/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include "ui/Tool.h"
#include "ui/ToolController.h"

namespace tb::ui
{
class MapDocument;
// Opt-in 3D surface painter. It never changes the face/object selection.
class SourceLightmapBrushTool : public ToolController, public Tool
{
  MapDocument& m_document;

public:
  explicit SourceLightmapBrushTool(MapDocument& document);

private:
  Tool& tool() override;
  const Tool& tool() const override;
  bool mouseClick(const InputState& input) override;
  bool mouseDoubleClick(const InputState& input) override;
  std::unique_ptr<GestureTracker> doAcceptMouseDrag(const InputState& input) override;
  bool cancel() override;
};
} // namespace tb::ui

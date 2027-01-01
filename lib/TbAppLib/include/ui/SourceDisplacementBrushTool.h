/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include "ui/Tool.h"
#include "ui/ToolController.h"

#include <memory>
#include <optional>

namespace tb::ui
{
class MapDocument;
// Explicit opt-in paint mode (viewport paint bar or Face inspector). While enabled, a
// left click/drag on a selected displacement paints every selected native displacement
// face; Shift lowers. Ctrl+Alt+left click/drag also paints. Never arbitrary hovered
// faces. The brush footprint is drawn under the cursor.
class SourceDisplacementBrushTool : public ToolController, public Tool
{
  MapDocument& m_document;
  // Set by a running stroke to whether it lowers; see the footprint in render().
  std::shared_ptr<std::optional<bool>> m_strokeLowers =
    std::make_shared<std::optional<bool>>();

public:
  explicit SourceDisplacementBrushTool(MapDocument& document);

private:
  Tool& tool() override;
  const Tool& tool() const override;
  bool mouseClick(const InputState& inputState) override;
  bool mouseDoubleClick(const InputState& inputState) override;
  std::unique_ptr<GestureTracker> doAcceptMouseDrag(
    const InputState& inputState) override;
  void render(
    const InputState& inputState,
    render::RenderContext& renderContext,
    render::RenderBatch& renderBatch) override;
  bool cancel() override;
};
} // namespace tb::ui

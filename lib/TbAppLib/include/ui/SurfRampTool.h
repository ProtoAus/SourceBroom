#pragma once

#include "base/Notifier.h"
#include "base/NotifierConnection.h"
#include "mdl/SurfRamp.h"
#include "ui/Tool.h"

#include <memory>
#include <string>
#include <vector>

namespace tb
{
namespace mdl
{
class BrushNode;
}
namespace render
{
class BrushRenderer;
class RenderBatch;
class RenderContext;
} // namespace render
namespace ui
{
class MapDocument;
class ToolController;

/** Detached native-brush preview. Only build() changes the document. */
class SurfRampTool : public Tool
{
  struct Seed;
  MapDocument& m_document;
  std::unique_ptr<Seed> m_seed;
  std::unique_ptr<render::BrushRenderer> m_renderer;
  std::vector<std::unique_ptr<mdl::BrushNode>> m_brushes;
  std::vector<mdl::SurfRampSection> m_sections;
  mdl::SurfRampOptions m_options;
  std::string m_material;
  std::string m_error;
  bool m_building = false;
  bool m_wireframe = true;
  NotifierConnection m_connection;

public:
  Notifier<> previewDidChangeNotifier;
  explicit SurfRampTool(MapDocument& document);
  ~SurfRampTool() override;
  bool canStart() const;
  bool fresh() const;
  bool canBuild() const;
  size_t brushCount() const;
  std::string error() const;
  const std::string& material() const;
  bool setPlan(
    std::vector<mdl::SurfRampSection> sections,
    const mdl::SurfRampOptions& options,
    std::string material);
  bool wireframe() const;
  void setWireframe(bool enabled);
  bool build();
  bool ownsSelection() const override;
  void render(render::RenderContext& context, render::RenderBatch& batch) const;

private:
  bool doActivate() override;
  bool doDeactivate() override;
  bool rebuild();
  bool sourceIntact() const;
  void clearPreview();
  void invalidate();
};
std::unique_ptr<ToolController> createSurfRampToolController(SurfRampTool& tool);
} // namespace ui
} // namespace tb

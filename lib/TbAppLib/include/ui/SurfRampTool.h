#pragma once

#include "base/Notifier.h"
#include "base/NotifierConnection.h"
#include "mdl/SurfRamp.h"
#include "ui/Tool.h"

#include "kd/reflection_decl.h"

#include "vm/vec.h"

#include <memory>
#include <string>
#include <vector>

namespace tb
{
namespace mdl
{
class BrushFaceHandle;
class BrushNode;
} // namespace mdl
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

/**
 * Continues a ramp from one or more adjoining end faces, piece by piece.
 *
 * Everything shown is a detached preview. Only build() changes the document. The pieces
 * of every ramp are kept until the document is closed, so that building can go on after
 * the tool was closed or interrupted.
 */
class SurfRampTool : public Tool
{
public:
  struct Plan
  {
    std::vector<mdl::SurfRampPiece> pieces;
    mdl::SurfRampOptions options;
    std::string material;

    kdl_reflect_decl(Plan, pieces, options, material);
  };

private:
  struct Seed;
  // Refer to each end face by its solid ID: nodes come and go with undo.
  struct EndFace
  {
    std::string nativeId;
    size_t faceIndex;
    vm::vec3d normal;
  };
  struct Draft
  {
    std::vector<EndFace> faces;
    Plan plan;
    // Then only go on with it if its end face is selected again, such as after an undo.
    bool built = false;

    bool matches(const std::vector<EndFace>& selection) const;
  };

  MapDocument& m_document;
  std::unique_ptr<Seed> m_seed;
  std::unique_ptr<render::BrushRenderer> m_renderer;
  std::unique_ptr<render::BrushRenderer> m_lastPieceRenderer;
  std::vector<std::unique_ptr<mdl::BrushNode>> m_brushes;
  Draft m_current;
  Plan m_newPlan;
  std::vector<Draft> m_drafts; // The latest is the last.
  std::string m_error;
  bool m_widened = false;
  bool m_resumed = false;
  bool m_building = false;
  bool m_wireframe = true;
  float m_glow = 0.5f;
  NotifierConnection m_connection;

public:
  Notifier<> previewDidChangeNotifier;
  explicit SurfRampTool(MapDocument& document);
  ~SurfRampTool() override;

  /** Whether an end face is selected, or there is a ramp to go on with. */
  bool canStart() const;
  bool fresh() const;
  bool canBuild() const;
  size_t brushCount() const;
  size_t endFaceCount() const;
  std::string error() const;

  const Plan& plan() const;
  bool setPlan(Plan plan);
  /** Whether the tool went on with an earlier plan when it was activated. */
  bool resumed() const;
  /** Reselects all the end faces after the preview was lost, and goes on from there. */
  bool resume();
  bool startOver();

  /** Whether a turn did not fit the ramp and got a larger radius. */
  bool widened() const;

  bool wireframe() const;
  void setWireframe(bool enabled);
  /** How brightly to show the last piece, from 0 to 1. */
  void setGlow(float glow);

  bool build();
  bool ownsSelection() const override;
  void render(render::RenderContext& context, render::RenderBatch& batch) const;

private:
  bool doActivate() override;
  bool doDeactivate() override;
  std::vector<mdl::BrushFaceHandle> findEndFaces(const Draft& draft) const;
  bool begin();
  void keepDraft();
  bool rebuild();
  bool generate(bool preview);
  bool sourceIntact() const;
  void clearPreview();
  void invalidate();
};
std::unique_ptr<ToolController> createSurfRampToolController(SurfRampTool& tool);
} // namespace ui
} // namespace tb

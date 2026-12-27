#include "ui/SurfRampTool.h"

#include "gl/MaterialManager.h"
#include "mdl/BrushFace.h"
#include "mdl/BrushFaceHandle.h"
#include "mdl/BrushNode.h"
#include "mdl/CommandProcessor.h"
#include "mdl/EditorContext.h"
#include "mdl/GameConfig.h"
#include "mdl/GameInfo.h"
#include "mdl/Map.h"
#include "mdl/MapFormat.h"
#include "mdl/Map_Nodes.h"
#include "mdl/Map_Selection.h"
#include "mdl/NodeQueries.h"
#include "mdl/Selection.h"
#include "mdl/SurfRampTexture.h"
#include "mdl/TransactionScope.h"
#include "mdl/VmfScene.h"
#include "mdl/WorldNode.h"
#include "render/BrushRenderer.h"
#include "render/RenderContext.h"
#include "ui/MapDocument.h"
#include "ui/ToolController.h"

#include "kd/reflection_impl.h"
#include "kd/result.h"

#include <algorithm>
#include <cstdint>
#include <exception>
#include <optional>

namespace tb::ui
{
kdl_reflect_impl(SurfRampTool::Plan);

namespace
{
bool canEdit(const mdl::Map& map)
{
  return map.worldNode().mapFormat() == mdl::MapFormat::SourceVMF && map.vmfScene()
         && !map.isReadOnlyVmfPreview() && !map.commandProcessor().isTransactionActive();
}

bool usableEndFace(const mdl::Map& map, const mdl::BrushFaceHandle& handle)
{
  const auto& face = handle.face();
  if (
    !handle.node().parent() || face.sourceDisplacement()
    || !map.editorContext().visible(handle.node(), face)
    || !map.editorContext().editable(handle.node(), face)
    || !handle.node().brush().closed() || !handle.node().brush().fullySpecified()
    || face.vertexCount() < 3
    || face.vertexCount() > mdl::SurfRampOptions::maxProfileVertices)
  {
    return false;
  }
  try
  {
    return !map.vmfScene()->nativeId(handle.node()).empty();
  }
  catch (const std::exception&)
  {
    return false;
  }
}

std::optional<mdl::BrushFaceHandle> selectedEndFace(const MapDocument& document)
{
  const auto& map = document.map();
  if (!canEdit(map) || map.selection().brushFaces.size() != 1)
  {
    return std::nullopt;
  }
  const auto handle = map.selection().brushFaces.front();
  return usableEndFace(map, handle) ? std::optional{handle} : std::nullopt;
}

bool usableMaterial(const std::string& name)
{
  return !name.empty() && name != mdl::BrushFace::NoMaterialName
         && !name.starts_with("tools/") && !name.starts_with("TOOLS/");
}

// A short owned root, with deferred cancellation if a foreign observer opens a
// child. Never commit/cancel the current top merely because this object created
// an earlier root. Map's scope-close notifier handles nested boundary delivery.
class RampTransaction : public std::enable_shared_from_this<RampTransaction>
{
  MapDocument& m_document;
  mdl::Map* m_map;
  uint64_t m_generation;
  std::optional<uint64_t> m_id;
  bool m_running = false;
  bool m_pending = false;
  NotifierConnection m_connection;
  std::shared_ptr<RampTransaction> m_deferred;

public:
  explicit RampTransaction(MapDocument& document)
    : m_document{document}
    , m_map{&document.map()}
    , m_generation{document.mapGeneration()}
  {
  }
  static std::shared_ptr<RampTransaction> begin(MapDocument& document)
  {
    auto state = std::make_shared<RampTransaction>(document);
    state->m_map->startTransaction("Build Surf Ramp", mdl::TransactionScope::Oneshot);
    state->m_id = state->m_map->commandProcessor().outerTransactionId();
    state->m_running = true;
    const auto weak = std::weak_ptr{state};
    state->m_connection += document.documentWillChangeMapNotifier.connect([weak] {
      if (const auto s = weak.lock())
      {
        s->m_running = false;
        s->m_map = nullptr;
        s->m_deferred.reset();
      }
    });
    state->m_connection += state->m_map->transactionScopeDidCloseNotifier.connect([weak] {
      if (const auto s = weak.lock(); s && s->m_pending)
      {
        s->cancel();
      }
    });
    return state;
  }
  ~RampTransaction() { cancel(); }
  bool owns() const
  {
    return m_running && m_map && m_document.mapGeneration() == m_generation
           && &m_document.map() == m_map
           && m_map->commandProcessor().outerTransactionId() == m_id
           && m_map->commandProcessor().transactionDepth() == 1;
  }
  void cancel()
  {
    if (!m_running || !m_map)
    {
      return;
    }
    if (
      m_document.mapGeneration() != m_generation
      || m_map->commandProcessor().outerTransactionId() != m_id)
    {
      m_running = false;
      m_deferred.reset();
      return;
    }
    if (!owns())
    {
      m_pending = true;
      m_deferred = shared_from_this();
      return;
    }
    m_running = false;
    m_pending = false;
    m_map->cancelTransaction();
    m_deferred.reset();
  }
  uint64_t id() const { return *m_id; }
  bool commit()
  {
    if (!owns())
    {
      cancel();
      return false;
    }
    const auto success = m_map->commitTransaction();
    m_running = false;
    return success;
  }
};
} // namespace

struct SurfRampTool::Seed
{
  mdl::Map* map;
  uint64_t generation;
  uint64_t transactionGeneration;
  mdl::BrushNode* node;
  mdl::Node* parent;
  size_t faceIndex;
  std::string nativeId;
  mdl::Brush brush;
  Result<mdl::SurfRampSeed> ramp;
};

SurfRampTool::SurfRampTool(MapDocument& document)
  : Tool{false}
  , m_document{document}
  , m_renderer{std::make_unique<render::BrushRenderer>()}
  , m_lastPieceRenderer{std::make_unique<render::BrushRenderer>()}
{
  const auto changed = [this](auto&&...) {
    if (!m_building && m_seed)
    {
      invalidate();
    }
  };
  const auto retire = [this] {
    if (m_seed)
    {
      invalidate();
    }
  };
  m_connection += document.documentWillChangeMapNotifier.connect([this, retire] {
    retire();
    m_drafts.clear();
    m_current = {};
  });
  // Resource retirement must not be suppressed even inside a build observer.
  // Release BOTH detached source-copy and ghost references before destruction.
  m_connection += document.gameFileSystemWillChangeNotifier.connect(retire);
  m_connection += document.materialCollectionsWillChangeNotifier.connect(retire);
  m_connection += document.selectionWillChangeNotifier.connect(changed);
  m_connection += document.nodesWillBeRemovedNotifier.connect([this](const auto& nodes) {
    if (m_seed && std::any_of(nodes.begin(), nodes.end(), [this](const auto* node) {
          return node == m_seed->node || m_seed->node->isDescendantOf(*node);
        }))
    {
      invalidate();
    }
  });
  // During our build compare actual contents after each mutation. Destruction
  // and resource retirement still invalidate immediately. Selection emits even
  // empty implicit-lock notifications, which must not retire a healthy seed.
  m_connection += document.nodesWillChangeNotifier.connect(changed);
  const auto contextChanged = [this](const auto&) {
    if (m_seed && (!m_building || !sourceIntact()))
    {
      invalidate();
    }
  };
  m_connection += document.nodeVisibilityDidChangeNotifier.connect(contextChanged);
  m_connection += document.nodeLockingDidChangeNotifier.connect(contextChanged);
  // Context changes are checked by fresh(); activating this tool itself changes
  // the context's selection block, so that notification is not an invalidator.
}
SurfRampTool::~SurfRampTool()
{
  clearPreview();
}
bool SurfRampTool::canStart() const
{
  const auto unfinished = [](const auto& draft) { return !draft.built; };
  return selectedEndFace(m_document)
         || (std::ranges::any_of(m_drafts, unfinished) && canEdit(m_document.map()));
}
bool SurfRampTool::fresh() const
{
  if (
    !m_seed || m_document.mapGeneration() != m_seed->generation
    || &m_document.map() != m_seed->map
    || m_document.map().commandProcessor().transactionGeneration()
         != m_seed->transactionGeneration)
  {
    return false;
  }
  const auto handle = selectedEndFace(m_document);
  return handle && &handle->node() == m_seed->node
         && handle->faceIndex() == m_seed->faceIndex && sourceIntact();
}
bool SurfRampTool::sourceIntact() const
{
  if (
    !m_seed || m_document.mapGeneration() != m_seed->generation
    || &m_document.map() != m_seed->map || m_seed->node->parent() != m_seed->parent
    || m_seed->node->brush() != m_seed->brush)
  {
    return false;
  }
  const auto& map = m_document.map();
  const auto& face = m_seed->node->brush().face(m_seed->faceIndex);
  if (
    !map.editorContext().visible(*m_seed->node, face)
    || !map.editorContext().editable(*m_seed->node, face))
  {
    return false;
  }
  try
  {
    return map.vmfScene()->nativeId(*m_seed->node) == m_seed->nativeId;
  }
  catch (const std::exception&)
  {
    return false;
  }
}
bool SurfRampTool::canBuild() const
{
  return active() && fresh() && m_error.empty() && !m_brushes.empty();
}
size_t SurfRampTool::brushCount() const
{
  return fresh() ? m_brushes.size() : 0;
}
std::string SurfRampTool::error() const
{
  return fresh() ? m_error
                 : "Something else changed in the map. Your pieces are still here.";
}
const SurfRampTool::Plan& SurfRampTool::plan() const
{
  return m_current.plan;
}
bool SurfRampTool::resumed() const
{
  return m_resumed;
}
bool SurfRampTool::widened() const
{
  return m_widened;
}
bool SurfRampTool::ownsSelection() const
{
  return true;
}

bool SurfRampTool::doActivate()
{
  m_resumed = false;
  if (const auto handle = selectedEndFace(m_document))
  {
    return begin(*handle);
  }
  for (auto i = m_drafts.size(); i > 0 && canEdit(m_document.map()); --i)
  {
    if (!m_drafts[i - 1].built)
    {
      m_current = m_drafts[i - 1];
      if (resume())
      {
        return true;
      }
      m_drafts.erase(m_drafts.begin() + std::ptrdiff_t(i - 1)); // Its ramp is gone.
    }
  }
  return false;
}
bool SurfRampTool::resume()
{
  const auto handle = findEndFace(m_current);
  if (!handle)
  {
    return false;
  }
  if (m_seed)
  {
    invalidate();
  }
  auto& map = m_document.map();
  mdl::deselectAll(map);
  mdl::selectBrushFaces(map, {*handle});
  const auto selected = selectedEndFace(m_document);
  return selected && *selected == *handle && begin(*handle);
}
std::optional<mdl::BrushFaceHandle> SurfRampTool::findEndFace(const Draft& draft) const
{
  auto& map = m_document.map();
  if (draft.nativeId.empty() || !canEdit(map))
  {
    return std::nullopt;
  }
  const auto isSource = [&](const mdl::BrushNode& node) {
    try
    {
      return map.vmfScene()->nativeId(node) == draft.nativeId;
    }
    catch (const std::exception&)
    {
      return false;
    }
  };
  for (auto* node : mdl::collectNodesAndDescendants({&map.worldNode()}, isSource))
  {
    auto& brushNode = static_cast<mdl::BrushNode&>(*node);
    const auto& brush = brushNode.brush();
    if (
      draft.faceIndex < brush.faceCount()
      && vm::dot(brush.face(draft.faceIndex).normal(), draft.normal) > 0.9)
    {
      const auto handle = mdl::BrushFaceHandle{brushNode, draft.faceIndex};
      return usableEndFace(map, handle) ? std::optional{handle} : std::nullopt;
    }
  }
  return std::nullopt;
}
bool SurfRampTool::begin(const mdl::BrushFaceHandle& handle)
{
  auto& map = m_document.map();
  const auto& brush = handle.node().brush();
  m_seed = std::make_unique<Seed>(Seed{
    &map,
    m_document.mapGeneration(),
    map.commandProcessor().transactionGeneration(),
    &handle.node(),
    handle.node().parent(),
    handle.faceIndex(),
    map.vmfScene()->nativeId(handle.node()),
    brush,
    mdl::surfRampSeed(brush, handle.faceIndex())});

  m_newPlan = {{mdl::SurfRampPiece{}}, {}, map.currentMaterialName()};
  m_newPlan.pieces.front().slope =
    m_seed->ramp.is_success() ? mdl::nearestSurfRampSlopeLevel(m_seed->ramp.value().slope)
                              : 0;
  if (!usableMaterial(m_newPlan.material))
  {
    const mdl::BrushFace* best = nullptr;
    for (const auto& face : brush.faces())
    {
      if (
        usableMaterial(face.materialName())
        && (!best || face.normal().z() > best->normal().z()))
      {
        best = &face;
      }
    }
    m_newPlan.material = best ? best->materialName() : handle.face().materialName();
  }

  const auto draft = std::ranges::find_if(m_drafts, [&](const auto& candidate) {
    return candidate.nativeId == m_seed->nativeId
           && candidate.faceIndex == m_seed->faceIndex;
  });
  m_resumed = draft != m_drafts.end();
  m_current = {
    m_seed->nativeId,
    m_seed->faceIndex,
    handle.face().normal(),
    m_resumed ? draft->plan : m_newPlan,
    m_resumed && draft->built};
  rebuild(); // A plan that does not fit still opens the controls for correction.
  return true;
}
void SurfRampTool::keepDraft()
{
  std::erase_if(m_drafts, [&](const auto& draft) {
    return draft.nativeId == m_current.nativeId && draft.faceIndex == m_current.faceIndex;
  });
  if (m_current.plan != m_newPlan)
  {
    m_drafts.push_back(m_current);
  }
}
bool SurfRampTool::doDeactivate()
{
  clearPreview();
  m_seed.reset();
  m_error.clear();
  previewDidChangeNotifier();
  refreshViews();
  return true;
}
void SurfRampTool::clearPreview()
{
  m_renderer->clear();
  m_lastPieceRenderer->clear();
  m_brushes.clear();
  m_widened = false;
}
void SurfRampTool::invalidate()
{
  clearPreview();
  m_seed.reset();
  previewDidChangeNotifier();
  refreshViews();
}
bool SurfRampTool::setPlan(Plan plan)
{
  if (!m_seed)
  {
    return false;
  }
  m_current.plan = std::move(plan);
  m_current.built = false;
  m_resumed = false;
  keepDraft();
  return rebuild();
}
bool SurfRampTool::startOver()
{
  return setPlan(m_newPlan);
}
bool SurfRampTool::wireframe() const
{
  return m_wireframe;
}
void SurfRampTool::setWireframe(const bool enabled)
{
  m_wireframe = enabled;
  refreshViews();
}
void SurfRampTool::setGlow(const float glow)
{
  m_glow = glow;
  if (!m_brushes.empty())
  {
    refreshViews();
  }
}
bool SurfRampTool::rebuild()
{
  const auto result = generate(true);
  previewDidChangeNotifier();
  refreshViews();
  return result;
}
bool SurfRampTool::generate(const bool preview)
{
  clearPreview();
  if (!fresh())
  {
    return false;
  }
  m_error.clear();
  auto& map = m_document.map();
  auto options = m_current.plan.options;
  options.separateLastPiece = preview;
  try
  {
    if (!options.keepProfileMaterials && m_current.plan.material.empty())
    {
      m_error = "Choose a surface material.";
      return false;
    }
    auto generated =
      m_seed->ramp | kdl::and_then([&](const auto& ramp) {
        return mdl::generateSurfRamp(
          ramp,
          m_current.plan.pieces,
          options,
          mdl::MapFormat::SourceVMF,
          map.worldBounds(),
          m_current.plan.material,
          map.gameInfo().gameConfig.faceAttribsConfig.defaultUvAttributes,
          map.gameInfo().gameConfig.faceAttribsConfig.defaultSurfaceAttributes);
      });
    if (generated.is_error())
    {
      m_error = std::get<Error>(generated.error()).msg;
      return false;
    }
    auto geometry = std::move(generated).value();
    const auto textured =
      mdl::textureSurfRamp(geometry, m_seed->brush, m_seed->faceIndex, options);
    if (textured.is_error())
    {
      m_error = std::get<Error>(textured.error()).msg;
      return false;
    }
    for (const auto& brush : geometry.brushes)
    {
      // Touching the seed cap is expected; a valid positive-volume intersection
      // is not. Test on a detached copy, never on native source contents.
      if (brush.bounds().intersects(m_seed->brush.bounds()))
      {
        auto intersection = m_seed->brush;
        if (intersection.intersect(map.worldBounds(), brush).is_success())
        {
          m_error = "The ramp runs back into its beginning here.";
          return false;
        }
      }
    }
    if (!preview && options.overlapSeams)
    {
      mdl::overlapSurfRampSeams(geometry, m_seed->brush, map.worldBounds());
    }
    auto candidates = std::vector<std::unique_ptr<mdl::BrushNode>>{};
    auto raw = std::vector<mdl::Node*>{};
    for (auto& brush : geometry.brushes)
    {
      for (auto& face : brush.faces())
      {
        face.setMaterial(map.materialManager().material(face.materialName()));
      }
      candidates.push_back(std::make_unique<mdl::BrushNode>(std::move(brush)));
      raw.push_back(candidates.back().get());
    }
    // Read-only native preflight: never register additions or consume IDs for a
    // ghost. The unchanged generic Add path repeats admission during build.
    map.vmfScene()->validateAdditions(*m_seed->parent, raw, false);
    m_brushes = std::move(candidates);
    m_widened = geometry.widened;
    if (preview)
    {
      for (size_t i = 0; i < m_brushes.size(); ++i)
      {
        auto& renderer = i < geometry.lastPiece ? *m_renderer : *m_lastPieceRenderer;
        renderer.addBrush(*m_brushes[i]);
      }
    }
    return true;
  }
  catch (const std::exception& e)
  {
    m_error = e.what();
    return false;
  }
}

bool SurfRampTool::build()
{
  if (!canBuild())
  {
    return false;
  }
  if (!generate(false))
  {
    previewDidChangeNotifier();
    refreshViews();
    return false;
  }
  auto& map = m_document.map();
  auto tx = std::shared_ptr<RampTransaction>{};
  m_building = true;
  try
  {
    auto raw = std::vector<mdl::Node*>{};
    for (const auto& node : m_brushes)
    {
      raw.push_back(node.get());
    }
    tx = RampTransaction::begin(m_document);
    for (auto& node : m_brushes)
    {
      node.release();
    }
    m_brushes.clear();
    const auto added =
      mdl::addNativeBrushesInTransaction(map, {{m_seed->parent, raw}}, tx->id());
    if (added.size() != raw.size() || !tx->owns() || !sourceIntact())
    {
      tx->cancel();
      m_building = false;
      invalidate();
      return false;
    }
    mdl::deselectAll(map);
    if (!tx->owns() || !sourceIntact())
    {
      tx->cancel();
      m_building = false;
      invalidate();
      return false;
    }
    mdl::selectNodes(map, added);
    if (!sourceIntact())
    {
      tx->cancel();
      m_building = false;
      invalidate();
      return false;
    }
    if (!tx->commit())
    {
      m_building = false;
      invalidate();
      return false;
    }
    m_building = false;
    for (auto& draft : m_drafts)
    {
      draft.built |=
        draft.nativeId == m_current.nativeId && draft.faceIndex == m_current.faceIndex;
    }
    invalidate();
    return true;
  }
  catch (const std::exception& e)
  {
    if (tx)
    {
      tx->cancel();
    }
    m_building = false;
    invalidate();
    m_error = e.what();
    return false;
  }
}

void SurfRampTool::render(
  render::RenderContext& context, render::RenderBatch& batch) const
{
  if (!fresh() || m_brushes.empty())
  {
    return;
  }
  const auto show = [&](auto& renderer, const float glow) {
    renderer.setFaceColor(RgbaF{0.15f, 0.85f, 0.75f, 0.35f});
    renderer.setTint(true);
    renderer.setTintColor(
      RgbaF{
        0.1f + 0.35f * glow,
        0.75f + 0.25f * glow,
        0.65f + 0.2f * glow,
        0.3f + 0.5f * glow});
    renderer.setShowEdges(m_wireframe);
    renderer.setEdgeColor(
      RgbaF{0.2f + 0.8f * glow, 0.85f + 0.15f * glow, 0.75f + 0.25f * glow, 1.0f});
    renderer.setShowOccludedEdges(m_wireframe);
    renderer.setOccludedEdgeColor(RgbaF{0.2f, 1.0f, 0.85f, 0.15f + 0.25f * glow});
    renderer.render(context, batch);
  };
  show(*m_renderer, 0.0f);
  show(*m_lastPieceRenderer, m_glow);
}

namespace
{
class SurfRampController : public ToolController
{
  SurfRampTool& m_tool;

public:
  explicit SurfRampController(SurfRampTool& tool)
    : m_tool{tool}
  {
  }

private:
  Tool& tool() override { return m_tool; }
  const Tool& tool() const override { return m_tool; }
  void render(
    const InputState&,
    render::RenderContext& context,
    render::RenderBatch& batch) override
  {
    m_tool.render(context, batch);
  }
  bool cancel() override { return false; }
};
} // namespace
std::unique_ptr<ToolController> createSurfRampToolController(SurfRampTool& tool)
{
  return std::make_unique<SurfRampController>(tool);
}
} // namespace tb::ui

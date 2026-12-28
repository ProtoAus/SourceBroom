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

bool usableEndFaces(const mdl::Map& map)
{
  const auto& faces = map.selection().brushFaces;
  return canEdit(map) && !faces.empty()
         && faces.size() <= mdl::SurfRampOptions::maxEndFaces
         && std::ranges::all_of(faces, [&](const auto& handle) {
              return handle.node().parent() == faces.front().node().parent()
                     && usableEndFace(map, handle);
            });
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
  mdl::Node* parent;
  struct Source
  {
    mdl::BrushFaceHandle handle;
    std::string nativeId;
    mdl::Brush brush;
  };
  std::vector<Source> sources;
  Result<mdl::SurfRampSeed> ramp;

  auto ends() const
  {
    auto result = std::vector<mdl::SurfRampSource>{};
    for (const auto& source : sources)
    {
      result.push_back({source.brush, source.handle.faceIndex()});
    }
    return result;
  }
};

bool SurfRampTool::Draft::matches(const std::vector<EndFace>& selection) const
{
  return std::ranges::is_permutation(faces, selection, [](const auto& a, const auto& b) {
    return a.nativeId == b.nativeId && a.faceIndex == b.faceIndex;
  });
}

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
    if (m_seed && std::ranges::any_of(m_seed->sources, [&](const auto& source) {
          const auto& brush = source.handle.node();
          return std::ranges::find(nodes, &brush) != nodes.end()
                 || brush.isDescendantOf(nodes);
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
  const auto& map = m_document.map();
  return map.selection().hasBrushFaces()
           ? usableEndFaces(map)
           : canEdit(map) && std::ranges::any_of(m_drafts, unfinished);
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
  const auto& map = m_document.map();
  return canEdit(map)
         && std::ranges::equal(
           map.selection().brushFaces,
           m_seed->sources,
           {},
           std::identity{},
           &Seed::Source::handle)
         && sourceIntact();
}
bool SurfRampTool::sourceIntact() const
{
  if (
    !m_seed || m_document.mapGeneration() != m_seed->generation
    || &m_document.map() != m_seed->map)
  {
    return false;
  }
  const auto& map = m_document.map();
  try
  {
    return std::ranges::all_of(m_seed->sources, [&](const auto& source) {
      const auto& node = source.handle.node();
      return node.parent() == m_seed->parent && node.brush() == source.brush
             && map.editorContext().visible(node, source.handle.face())
             && map.editorContext().editable(node, source.handle.face())
             && map.vmfScene()->nativeId(node) == source.nativeId;
    });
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
size_t SurfRampTool::endFaceCount() const
{
  return m_current.faces.size();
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
  if (m_document.map().selection().hasBrushFaces())
  {
    return usableEndFaces(m_document.map()) && begin();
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
  const auto handles = findEndFaces(m_current);
  if (handles.empty())
  {
    return false;
  }
  if (m_seed)
  {
    invalidate();
  }
  auto& map = m_document.map();
  mdl::deselectAll(map);
  mdl::selectBrushFaces(map, handles);
  return map.selection().brushFaces == handles && usableEndFaces(map) && begin();
}
std::vector<mdl::BrushFaceHandle> SurfRampTool::findEndFaces(const Draft& draft) const
{
  auto& map = m_document.map();
  if (draft.faces.empty() || !canEdit(map))
  {
    return {};
  }
  const auto isSource = [&](const mdl::BrushNode& node) {
    try
    {
      const auto id = map.vmfScene()->nativeId(node);
      return std::ranges::find(draft.faces, id, &EndFace::nativeId) != draft.faces.end();
    }
    catch (const std::exception&)
    {
      return false;
    }
  };
  const auto nodes = mdl::collectNodesAndDescendants({&map.worldNode()}, isSource);
  auto handles = std::vector<mdl::BrushFaceHandle>{};
  for (const auto& face : draft.faces)
  {
    const auto it = std::ranges::find_if(nodes, [&](const auto* node) {
      return map.vmfScene()->nativeId(*node) == face.nativeId;
    });
    if (it == nodes.end())
    {
      return {};
    }
    auto& node = static_cast<mdl::BrushNode&>(**it);
    if (
      face.faceIndex >= node.brush().faceCount()
      || (!handles.empty() && node.parent() != handles.front().node().parent()))
    {
      return {};
    }
    const auto handle = mdl::BrushFaceHandle{node, face.faceIndex};
    if (
      !usableEndFace(map, handle) || vm::dot(handle.face().normal(), face.normal) <= 0.9)
    {
      return {};
    }
    handles.push_back(handle);
  }
  return handles;
}
bool SurfRampTool::begin()
{
  auto& map = m_document.map();
  const auto& handles = map.selection().brushFaces;
  auto faces = std::vector<EndFace>{};
  auto sources = std::vector<Seed::Source>{};
  for (const auto& handle : handles)
  {
    const auto id = map.vmfScene()->nativeId(handle.node());
    faces.push_back({id, handle.faceIndex(), handle.face().normal()});
    sources.push_back({handle, id, handle.node().brush()});
  }
  m_seed = std::make_unique<Seed>(Seed{
    &map,
    m_document.mapGeneration(),
    map.commandProcessor().transactionGeneration(),
    handles.front().node().parent(),
    std::move(sources),
    Error{}});
  m_seed->ramp = mdl::surfRampSeed(m_seed->ends());

  m_newPlan = {{mdl::SurfRampPiece{}}, {}, map.currentMaterialName()};
  m_newPlan.pieces.front().slope =
    m_seed->ramp.is_success() ? mdl::nearestSurfRampSlopeLevel(m_seed->ramp.value().slope)
                              : 0;
  if (!usableMaterial(m_newPlan.material))
  {
    const mdl::BrushFace* best = nullptr;
    for (const auto& source : m_seed->sources)
    {
      for (const auto& face : source.brush.faces())
      {
        if (
          usableMaterial(face.materialName())
          && (!best || face.normal().z() > best->normal().z()))
        {
          best = &face;
        }
      }
    }
    m_newPlan.material =
      best ? best->materialName() : handles.front().face().materialName();
  }

  const auto draft = std::ranges::find_if(
    m_drafts, [&](const auto& candidate) { return candidate.matches(faces); });
  m_resumed = draft != m_drafts.end();
  m_current = {
    std::move(faces), m_resumed ? draft->plan : m_newPlan, m_resumed && draft->built};
  rebuild(); // A plan that does not fit still opens the controls for correction.
  return true;
}
void SurfRampTool::keepDraft()
{
  std::erase_if(
    m_drafts, [&](const auto& draft) { return draft.matches(m_current.faces); });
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
    const auto textured = mdl::textureSurfRamp(geometry, m_seed->ends(), options);
    if (textured.is_error())
    {
      m_error = std::get<Error>(textured.error()).msg;
      return false;
    }
    for (const auto& brush : geometry.brushes)
    {
      // Touching the seed cap is expected; a valid positive-volume intersection
      // is not. Test on a detached copy, never on native source contents.
      for (const auto& source : m_seed->sources)
      {
        if (!brush.bounds().intersects(source.brush.bounds()))
        {
          continue;
        }
        auto intersection = source.brush;
        if (intersection.intersect(map.worldBounds(), brush).is_success())
        {
          m_error = "The ramp runs back into its beginning here.";
          return false;
        }
      }
    }
    if (!preview && options.overlapSeams)
    {
      const auto* prior =
        m_seed->sources.size() == 1 ? &m_seed->sources.front().brush : nullptr;
      mdl::overlapSurfRampSeams(geometry, prior, map.worldBounds());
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
      draft.built |= draft.matches(m_current.faces);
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

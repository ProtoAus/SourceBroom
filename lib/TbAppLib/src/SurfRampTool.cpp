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
#include "mdl/Selection.h"
#include "mdl/TransactionScope.h"
#include "mdl/VmfScene.h"
#include "mdl/WorldNode.h"
#include "render/BrushRenderer.h"
#include "render/RenderContext.h"
#include "ui/MapDocument.h"
#include "ui/ToolController.h"

#include <algorithm>
#include <cstdint>
#include <exception>
#include <optional>

namespace tb::ui
{
namespace
{
std::optional<mdl::BrushFaceHandle> selectedEndFace(const MapDocument& document)
{
  const auto& map = document.map();
  if (
    map.worldNode().mapFormat() != mdl::MapFormat::SourceVMF || !map.vmfScene()
    || map.isReadOnlyVmfPreview() || map.commandProcessor().isTransactionActive()
    || map.selection().brushFaces.size() != 1)
  {
    return std::nullopt;
  }
  const auto handle = map.selection().brushFaces.front();
  const auto& face = handle.face();
  if (
    !handle.node().parent() || face.sourceDisplacement()
    || !map.editorContext().visible(handle.node(), face)
    || !map.editorContext().editable(handle.node(), face)
    || !handle.node().brush().closed() || !handle.node().brush().fullySpecified()
    || face.vertexCount() < 3
    || face.vertexCount() > mdl::SurfRampOptions::maxProfileVertices)
  {
    return std::nullopt;
  }
  try
  {
    if (map.vmfScene()->nativeId(handle.node()).empty())
    {
      return std::nullopt;
    }
  }
  catch (const std::exception&)
  {
    return std::nullopt;
  }
  return handle;
}

bool isCap(const mdl::BrushFace& face, const std::vector<vm::vec3d>& points)
{
  const auto polygon = face.polygon().vertices();
  if (polygon.size() != points.size())
  {
    return false;
  }
  return std::all_of(polygon.begin(), polygon.end(), [&](const auto& p) {
    return std::any_of(points.begin(), points.end(), [&](const auto& q) {
      return vm::is_equal(p, q, mdl::SurfRampOptions::geometryEpsilon);
    });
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
  mdl::BrushNode* node;
  mdl::Node* parent;
  size_t faceIndex;
  std::string nativeId;
  mdl::Brush brush;
  std::vector<vm::vec3d> profile;
  vm::vec3d normal;
};

SurfRampTool::SurfRampTool(MapDocument& document)
  : Tool{false}
  , m_document{document}
  , m_renderer{std::make_unique<render::BrushRenderer>()}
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
  m_connection += document.documentWillChangeMapNotifier.connect(retire);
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
  return selectedEndFace(m_document).has_value();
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
                 : "The source or document changed. Close the builder and select its end "
                   "face again.";
}
const std::string& SurfRampTool::material() const
{
  return m_material;
}
bool SurfRampTool::ownsSelection() const
{
  return true;
}

bool SurfRampTool::doActivate()
{
  const auto handle = selectedEndFace(m_document);
  if (!handle)
  {
    return false;
  }
  auto& map = m_document.map();
  m_seed = std::make_unique<Seed>(Seed{
    &map,
    m_document.mapGeneration(),
    map.commandProcessor().transactionGeneration(),
    &handle->node(),
    handle->node().parent(),
    handle->faceIndex(),
    map.vmfScene()->nativeId(handle->node()),
    handle->node().brush(),
    handle->face().polygon().vertices(),
    handle->face().normal()});
  m_material = map.currentMaterialName();
  if (!usableMaterial(m_material))
  {
    const mdl::BrushFace* best = nullptr;
    for (const auto& face : m_seed->brush.faces())
    {
      if (
        usableMaterial(face.materialName())
        && (!best || face.normal().z() > best->normal().z()))
      {
        best = &face;
      }
    }
    m_material = best ? best->materialName() : handle->face().materialName();
  }
  m_sections = {mdl::SurfRampSection{}};
  m_options = {};
  rebuild(); // An invalid default length still opens the controls for correction.
  return true;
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
  m_brushes.clear();
}
void SurfRampTool::invalidate()
{
  clearPreview();
  m_seed.reset();
  m_error = "Source changed; reopen the builder.";
  previewDidChangeNotifier();
  refreshViews();
}
bool SurfRampTool::setPlan(
  std::vector<mdl::SurfRampSection> sections,
  const mdl::SurfRampOptions& options,
  std::string material)
{
  m_sections = std::move(sections);
  m_options = options;
  m_material = std::move(material);
  return rebuild();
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
bool SurfRampTool::rebuild()
{
  clearPreview();
  const auto publish = [this](const bool ok) {
    previewDidChangeNotifier();
    refreshViews();
    return ok;
  };
  if (!fresh())
  {
    return publish(false);
  }
  m_error.clear();
  auto& map = m_document.map();
  try
  {
    if (m_material.empty())
    {
      m_error = "Choose a surface material.";
      return publish(false);
    }
    auto generated = mdl::generateSurfRamp(
      m_seed->profile,
      m_seed->normal,
      m_sections,
      m_options,
      mdl::MapFormat::SourceVMF,
      map.worldBounds(),
      m_material,
      map.gameInfo().gameConfig.faceAttribsConfig.defaultUvAttributes,
      map.gameInfo().gameConfig.faceAttribsConfig.defaultSurfaceAttributes);
    if (generated.is_error())
    {
      m_error = std::get<Error>(generated.error()).msg;
      return publish(false);
    }
    auto geometry = std::move(generated).value();
    auto candidates = std::vector<std::unique_ptr<mdl::BrushNode>>{};
    auto raw = std::vector<mdl::Node*>{};
    for (size_t i = 0; i < geometry.brushes.size(); ++i)
    {
      auto& brush = geometry.brushes[i];
      // Touching the seed cap is expected; a valid positive-volume intersection
      // is not. Test on a detached copy, never on native source contents.
      if (brush.bounds().intersects(m_seed->brush.bounds()))
      {
        auto intersection = m_seed->brush;
        if (intersection.intersect(map.worldBounds(), brush).is_success())
        {
          m_error =
            "The ramp folds into its source brush. Increase length or reduce the bend.";
          return publish(false);
        }
      }
      for (auto& face : brush.faces())
      {
        // Internal and terminal cross-sections are construction caps, not the
        // riding skin. They remain available as end profiles for later builds.
        if (isCap(face, geometry.stations[i]) || isCap(face, geometry.stations[i + 1]))
        {
          face.setMaterialName("tools/toolsnodraw");
        }
        face.setSourceLightmapScale(16);
        face.setMaterial(map.materialManager().material(face.materialName()));
      }
      candidates.push_back(std::make_unique<mdl::BrushNode>(std::move(brush)));
      raw.push_back(candidates.back().get());
    }
    // Read-only native preflight: never register additions or consume IDs for a
    // ghost. The unchanged generic Add path repeats admission during build.
    map.vmfScene()->validateAdditions(*m_seed->parent, raw, false);
    m_brushes = std::move(candidates);
    for (auto& node : m_brushes)
    {
      m_renderer->addBrush(*node);
    }
    return publish(true);
  }
  catch (const std::exception& e)
  {
    m_error = e.what();
    return publish(false);
  }
}

bool SurfRampTool::build()
{
  if (!canBuild())
  {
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
    map.vmfScene()->validateAdditions(*m_seed->parent, raw, false);
    tx = RampTransaction::begin(m_document);
    m_renderer->clear();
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
  m_renderer->setFaceColor(RgbaF{0.15f, 0.85f, 0.75f, 0.35f});
  m_renderer->setTint(true);
  m_renderer->setTintColor(RgbaF{0.1f, 0.85f, 0.75f, 0.45f});
  m_renderer->setShowEdges(m_wireframe);
  m_renderer->setEdgeColor(RgbaF{0.2f, 1.0f, 0.85f, 1.0f});
  m_renderer->setShowOccludedEdges(m_wireframe);
  m_renderer->setOccludedEdgeColor(RgbaF{0.2f, 1.0f, 0.85f, 0.2f});
  m_renderer->render(context, batch);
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

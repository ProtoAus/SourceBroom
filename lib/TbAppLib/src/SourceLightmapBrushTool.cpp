/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "ui/SourceLightmapBrushTool.h"

#include "base/Notifier.h"
#include "mdl/BrushFace.h"
#include "mdl/BrushFaceHandle.h"
#include "mdl/BrushNode.h"
#include "mdl/CommandProcessor.h"
#include "mdl/HitAdapter.h"
#include "mdl/HitFilter.h"
#include "mdl/Map.h"
#include "mdl/Map_Brushes.h"
#include "mdl/Map_Picking.h"
#include "mdl/PickResult.h"
#include "mdl/TransactionScope.h"
#include "ui/GestureTracker.h"
#include "ui/InputState.h"
#include "ui/MapDocument.h"

#include <memory>
#include <optional>
#include <set>
#include <utility>

namespace tb::ui
{
namespace
{
bool claims(const MapDocument& document, const InputState& input)
{
  return document.lightmapPainterActive() && document.map().vmfScene()
         && input.mouseButtonsPressed(MouseButtons::Left)
         && (input.modifierKeys() == ModifierKeys::None || input.modifierKeys() == ModifierKeys::Shift);
}
class StrokeState : public std::enable_shared_from_this<StrokeState>
{
  MapDocument& m_document;
  mdl::Map* m_map;
  uint64_t m_generation;
  int m_scale;
  bool m_running = false;
  bool m_cancelPending = false;
  std::shared_ptr<StrokeState> m_deferredCleanup;
  std::optional<uint64_t> m_transaction;
  std::set<std::pair<const mdl::BrushNode*, size_t>> m_visited;
  NotifierConnection m_connection;

public:
  explicit StrokeState(MapDocument& document)
    : m_document{document}
    , m_map{&document.map()}
    , m_generation{document.mapGeneration()}
    , m_scale{document.lightmapScale()}
  {
  }
  ~StrokeState() { cancel(); }
  bool ownsScope() const
  {
    // Generation must be checked before dereferencing a potentially destroyed map.
    return m_running && m_document.mapGeneration() == m_generation
           && &m_document.map() == m_map
           && m_map->commandProcessor().outerTransactionId() == m_transaction
           && m_map->commandProcessor().transactionDepth() == 1;
  }
  void begin(const InputState& input)
  {
    if (
      !m_document.lightmapPainterActive() || m_map->isReadOnlyVmfPreview()
      || !m_map->isCurrentDocumentStateObservable()
      || m_map->commandProcessor().isTransactionActive())
    {
      return;
    }
    m_map->startTransaction("Paint Lightmap Scale", mdl::TransactionScope::LongRunning);
    m_transaction = m_map->commandProcessor().outerTransactionId();
    m_running = true;
    const auto weak = weak_from_this();
    const auto cancelStroke = [weak](const auto&...) {
      if (auto state = weak.lock())
      {
        state->cancel();
      }
    };
    m_connection += m_document.documentWillChangeMapNotifier.connect([weak] {
      if (auto state = weak.lock())
      {
        state->cancel();
        // An obscuring foreign scope belongs to a map that is about to die.
        state->m_running = false;
        state->m_cancelPending = false;
        state->m_deferredCleanup.reset();
      }
    });
    m_connection += m_map->transactionScopeDidCloseNotifier.connect([weak] {
      if (auto state = weak.lock(); state && state->m_cancelPending)
      {
        state->cancel();
      }
    });
    m_connection += m_document.editorContextDidChangeNotifier.connect(cancelStroke);
    m_connection += m_document.nodeVisibilityDidChangeNotifier.connect(cancelStroke);
    m_connection += m_document.nodeLockingDidChangeNotifier.connect(cancelStroke);
    m_connection += m_document.lightmapBrushDidChangeNotifier.connect([weak] {
      if (auto state = weak.lock(); state && !state->m_document.lightmapPainterActive())
      {
        state->cancel();
      }
    });
    update(input);
  }
  bool update(const InputState& input)
  {
    if (m_cancelPending || !ownsScope() || !m_document.lightmapPainterActive())
    {
      cancel();
      return false;
    }
    // Queued input may still carry a hit on a removed or reshaped node. Re-pick
    // the current scene from the value-owned ray before touching any face handle.
    auto picks = mdl::PickResult::byDistance();
    mdl::pick(*m_map, input.pickRay(), picks);
    const auto& hit = picks.first(mdl::HitFilters::type(mdl::BrushNode::BrushHitType));
    const auto face = mdl::hitToFaceHandle(hit);
    if (!face)
    {
      return true; // A claimed wand gesture never falls through to selection.
    }
    const auto identity = std::pair{
      static_cast<const mdl::BrushNode*>(&face->node()), face->face().lineNumber()};
    if (!m_visited.insert(identity).second)
    {
      return true;
    }
    // The model revalidates membership, native bindings, visibility and editability.
    mdl::setSourceLightmapScale(*m_map, {*face}, m_scale);
    return true;
  }
  void end()
  {
    if (ownsScope() && !m_cancelPending)
    {
      m_running = false;
      m_map->commitTransaction();
    }
    else
    {
      cancel();
    }
  }
  void cancel()
  {
    if (!m_running)
    {
      return;
    }
    const auto sameMap =
      m_document.mapGeneration() == m_generation && &m_document.map() == m_map;
    if (
      sameMap && m_map->commandProcessor().outerTransactionId() == m_transaction
      && m_map->commandProcessor().transactionDepth() > 1)
    {
      // Never cancel a foreign child scope. Retain cleanup until its scope closes,
      // even if the gesture tracker itself is destroyed first.
      m_cancelPending = true;
      m_deferredCleanup = shared_from_this();
      return;
    }
    const auto owned = ownsScope();
    m_running = false;
    m_cancelPending = false;
    const auto keepAlive = std::exchange(m_deferredCleanup, {});
    if (owned)
    {
      m_map->cancelTransaction();
    }
  }
};
class LightmapStroke : public GestureTracker
{
  std::shared_ptr<StrokeState> m_state;

public:
  LightmapStroke(MapDocument& document, const InputState& input)
    : m_state{std::make_shared<StrokeState>(document)}
  {
    m_state->begin(input);
  }
  ~LightmapStroke() override { m_state->cancel(); }
  bool update(const InputState& input) override { return m_state->update(input); }
  void end(const InputState&) override { m_state->end(); }
  void cancel() override { m_state->cancel(); }
};
} // namespace
SourceLightmapBrushTool::SourceLightmapBrushTool(MapDocument& document)
  : ToolController{}
  , Tool{true}
  , m_document{document}
{
}
Tool& SourceLightmapBrushTool::tool()
{
  return *this;
}
const Tool& SourceLightmapBrushTool::tool() const
{
  return *this;
}
bool SourceLightmapBrushTool::mouseClick(const InputState& input)
{
  if (!claims(m_document, input))
  {
    return false;
  }
  auto stroke = LightmapStroke{m_document, input};
  stroke.end(input);
  return true;
}
bool SourceLightmapBrushTool::mouseDoubleClick(const InputState& input)
{
  return mouseClick(input);
}
std::unique_ptr<GestureTracker> SourceLightmapBrushTool::doAcceptMouseDrag(
  const InputState& input)
{
  return claims(m_document, input) ? std::make_unique<LightmapStroke>(m_document, input)
                                   : nullptr;
}
bool SourceLightmapBrushTool::cancel()
{
  if (!m_document.lightmapPainterActive())
  {
    return false;
  }
  m_document.setLightmapPainterActive(false);
  return true;
}
} // namespace tb::ui

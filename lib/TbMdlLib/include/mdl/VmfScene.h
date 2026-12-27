/*
 Copyright (C) 2026 ProtoAus
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include "mdl/Entity.h"
#include "mdl/NativeCameras.h"
#include "mdl/NativeCordons.h"
#include "mdl/NativeVisgroups.h"
#include "mdl/NativeVisibility.h"
#include "mdl/VmfDocument.h"
#include "mdl/WorldNode.h"

#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <vector>

namespace tb::mdl
{
class Map;
class NodeContents;
class Brush;
class SourceDisplacement;
class BrushFace;
class BrushNode;
class GroupNode;
struct NativeVisgroupView;
class PreparedVmfRemoval
{
private:
  struct Data;
  std::shared_ptr<Data> m_data;
  explicit PreparedVmfRemoval(std::shared_ptr<Data> data)
    : m_data{std::move(data)}
  {
  }
  friend class VmfScene;
};

/** Detached, command-owned CSG output. Per-face candidates name current admitted
 * input sides, not native IDs or arbitrary document entries. Empty means a new
 * surface with default lighting; ambiguous native lighting must agree. */
struct VmfCsgReplacement
{
  BrushNode* source;
  BrushNode* output;
  std::vector<std::vector<size_t>> faceSources;
};

/** Report-only metadata for a brush entity with no projectable solids in a
 * compatibility preview. Never a point entity, a scene node or edit authority. */
struct VmfUnprojectedEntity
{
  VmfEntryId entry;
  std::string nativeId;
  Entity entity;
  bool wrapperHidden;
};

struct VmfSceneDiagnostic
{
  VmfEntryId entry;
  std::string message;
  // A labelled source-plane sample, never a proxy hull or an editable node.
  std::optional<vm::vec3d> planeSample = std::nullopt;
  bool unprojectedSolid = false;
  bool informational = false;
};

/** Native-backed preview and restricted existing-object editing. No filesystem writes.
 * filePosition is reserved for native entry bindings, not physical source lines.
 * Keep this state alive when transferring the world to a MapDocument.
 */
class VmfScene
{
private:
  friend class SwapNodeContentsCommand;
  friend bool createBrush(Map& map, const std::vector<vm::vec3d>& points);
  // Actual Draw path only, after addition assigned generated face bindings.
  // Refused/over-budget capture leaves ordinary Draw unchanged and ineligible.
  bool registerDrawnBrush(const BrushNode& node, const Brush& drawnGeometry);
  bool discardUnexecutedDisplacementCreation(
    const Node* owner, size_t side, const SourceDisplacement& mesh);
  VmfDocument m_document;
  NativeCameras m_cameras;
  NativeCordons m_cordons;
  NativeVisgroups m_visgroups;
  std::shared_ptr<const void> m_lifecycleScope = std::make_shared<int>(0);
  // Pointer-free committed deletion evidence survives history disposal.
  std::map<size_t, NativeVisgroupMember> m_removals;
  std::map<size_t, std::shared_ptr<PreparedVmfRemoval::Data>> m_parkedTickets;
  std::map<size_t, NativeVisgroupMemberId> m_memberIds;
  std::map<uint64_t, size_t> m_memberBindings;
  // Compare addresses only against a freshly traversed live tree; never dereference.
  std::map<size_t, const Node*> m_memberNodes;
  mutable NativeVisgroupContext m_lastVisgroupContext;
  mutable std::set<size_t> m_pendingMembers;
  NativeVisgroupContext visgroupContext() const;
  NativeVisgroupContext visgroupContext(const std::map<size_t, const Node*>& live) const;
  void projectVisgroups();
  NativeVisibility memberVisibility(const NativeVisgroupMember& member) const;
  // Visibility only for known, unambiguous source ancestry withheld from projection.
  std::map<size_t, NativeVisibility> m_sourceNativeMasks;
  void validateVisgroupProjection(const Node& node) const;
  void registerVisgroupMembers(
    const std::vector<std::tuple<Node*, size_t, std::string>>& members, bool copy);
  std::unique_ptr<WorldNode> m_world;
  std::unique_ptr<WorldNode> m_original;
  // The index includes immutable clipboard baselines, never live bindings.
  std::vector<std::unique_ptr<WorldNode>> m_clipboardWorlds;
  std::map<size_t, const Node*> m_originalNodes;
  // Positive geometry/table proofs of immutable originals only. Live authority,
  // raw layout, opaque attachments, owners and visibility are never cached.
  mutable std::map<size_t, std::pair<std::set<VmfEntryId>, std::set<VmfEntryId>>>
    m_originalBrushProofs;
  struct ValidationIndex
  {
    const WorldNode* world;
    const std::map<size_t, const Node*>* nodes;
  };
  // Borrowed only during one synchronous serialization. Never cache live nodes
  // across commands: unmanaged detach/replacement must be detected every time.
  mutable const ValidationIndex* m_validationIndex = nullptr;
  // Retains ancestry authority after takeWorld transfers ownership to Map.
  const WorldNode* m_activeWorld = nullptr;
  std::vector<VmfSceneDiagnostic> m_diagnostics;
  bool m_readOnlyPreview = false;
  size_t m_unprojectedSolidCount = 0;
  std::vector<VmfUnprojectedEntity> m_unprojectedEntities;
  // Loaded and generated displacement samples, including parked history owners.
  // Never evict an undoable owner to admit another duplicate.
  size_t m_displacementVertices = 0;

  struct CreatedDisplacement
  {
    size_t member;
    const BrushNode* node;
    std::shared_ptr<const SourceDisplacement> baseline;
    std::shared_ptr<const Brush> brushBaseline;
  };
  std::map<size_t, std::vector<CreatedDisplacement>> m_createdDisplacements;
  struct DrawnBrush
  {
    const BrushNode* node;
    std::string nativeId;
    std::map<size_t, std::string> sideIds;
    std::shared_ptr<const Brush> baseline;
  };
  // Retained with parked bindings, independently bounded from mesh samples.
  std::map<size_t, DrawnBrush> m_drawnBrushes;
  size_t m_drawnBrushFaces = 0;
  const Brush& displacementCreationBase(const BrushNode& node) const;
  Brush prepareDisplacementCreation(
    const BrushNode& node,
    size_t side,
    size_t power,
    const vm::bbox3d& worldBounds) const;
  void validateCreatedDisplacement(
    const BrushNode& node,
    const Brush& brush,
    size_t side,
    const SourceDisplacement& mesh) const;

  enum class GeneratedKind
  {
    Entity,
    Group,
    Solid,
    Side
  };
  struct GeneratedBinding
  {
    GeneratedKind kind;
    std::string nativeId;
    std::optional<VmfEntryId> prototype;
    size_t owner = 0;
    // Engine lighting attributes inherited by a newly split vertex-tool facet.
    // Not a geometry prototype: it must receive a distinct side identity/cache.
    std::optional<VmfEntryId> attributes = std::nullopt;
  };
  std::map<size_t, GeneratedBinding> m_generated;
  std::set<size_t> m_nativeGroups;
  std::map<size_t, const GroupNode*> m_groupNodes;
  std::map<size_t, std::string> m_groupLinks;
  std::map<size_t, std::set<size_t>> m_groupStates;
  std::set<size_t> m_unsupportedGroupObjects;
  const Node* effectiveParent(const Node& node) const;
  size_t parentBinding(const Node& node) const;
  void projectGroups();
  void validateRegisteredGroup(const GroupNode& group) const;
  void membershipEdits(
    VmfEntryId source,
    const Node& node,
    const NativeVisgroupEmissionSession& session,
    std::vector<VmfValueEdit>& values,
    std::vector<VmfStructuralEdit>& structure,
    std::map<VmfEntryId, std::string>& appended) const;
  // Exact operation-admitted side sets, including parked undo/redo states.
  std::map<size_t, std::vector<std::set<size_t>>> m_clipStates;
  // Counts generated initial sets and retained clip states; source baselines
  // are derived from the immutable document. Never evict undoable states.
  size_t m_sideStateMemberships = 0;
  size_t m_nextBinding = 0;
  size_t m_generatedIdBytes = 0;
  std::optional<std::string> m_geometryReferenceProblem;
  std::string m_nextObjectId = "1";
  std::string m_nextSideId = "1";

  explicit VmfScene(VmfDocument document, std::stop_token stopToken);
  static VmfScene readImpl(
    std::string source,
    const vm::bbox3d& worldBounds,
    EntityPropertyConfig config,
    bool readOnlyPreview,
    std::stop_token stopToken);
  void requireEditing() const;
  void validateAdditionParent(const Node& parent, const std::vector<Node*>& nodes) const;
  enum class Addition
  {
    Fresh,
    Duplicate,
    Clipboard
  };
  void registerAdditionBatchImpl(
    const std::vector<std::pair<const Node*, std::vector<Node*>>>& additions,
    Addition mode);
  std::optional<VmfEntryId> prototype(size_t binding) const;
  void checkGeometryReferences(VmfEntryId object) const;
  void validateSideState(const BrushNode& node) const;
  void validateReparentImpl(
    const Node& parent, const std::vector<Node*>& nodes, bool operation) const;
  void validateClipOwner(
    const BrushNode& node, bool clipping = true, bool operation = true) const;
  void validateContentsImpl(
    const Node& node, const NodeContents& contents, const vm::bbox3d& worldBounds) const;
  void nodeEdits(
    const Node& before,
    const Node& after,
    std::vector<VmfValueEdit>& values,
    std::vector<VmfStructuralEdit>& structure,
    std::map<VmfEntryId, std::string>& appended,
    bool protectExistingGeometry) const;
  std::string emitNode(
    const Node& node,
    const std::map<size_t, const Node*>& original,
    const NativeVisgroupEmissionSession& session) const;

public:
  // Finite editor preview envelope, not an engine/branch compatibility claim.
  static constexpr double PreviewWorldExtent = 131072.0;

  VmfScene(VmfScene&&) noexcept;
  VmfScene& operator=(VmfScene&&) noexcept;
  ~VmfScene();

  /** Throws std::invalid_argument for invalid geometry/unsupported numeric values.
   * Never returns a scene with silently dropped solids or sides.
   */
  static VmfScene read(
    std::string source,
    const vm::bbox3d& worldBounds,
    EntityPropertyConfig config = {},
    std::stop_token stopToken = {});

  /** Explicit partial, immutable preview. Duplicate native IDs stay unchanged;
   * invalid solids are reported and not projected. Never an editable fallback. */
  static VmfScene readReadOnlyPreview(
    std::string source,
    const vm::bbox3d& worldBounds,
    EntityPropertyConfig config = {},
    std::stop_token stopToken = {});
  void validateDisplacementCreation(
    const BrushNode& node,
    size_t side,
    size_t power,
    const vm::bbox3d& worldBounds) const;
  // Command-only operation: creates its own canonical mesh, never admits a supplied mesh.
  void registerDisplacementCreation(
    std::vector<std::pair<Node*, NodeContents>>& nodes,
    size_t side,
    size_t power,
    const vm::bbox3d& worldBounds);

  bool isReadOnlyPreview() const { return m_readOnlyPreview; }
  // Whether the document has, or had during this session, any displacement samples.
  // An observation for the interface only (keeping displacement tools in place).
  bool hasDisplacements() const { return m_displacementVertices > 0; }
  size_t unprojectedSolidCount() const { return m_unprojectedSolidCount; }
  const std::vector<VmfUnprojectedEntity>& unprojectedEntities() const
  {
    return m_unprojectedEntities;
  }

  WorldNode& world();
  const WorldNode& world() const;
  std::unique_ptr<WorldNode> takeWorld();
  const VmfDocument& document() const;
  const std::vector<VmfSceneDiagnostic>& diagnostics() const;
  // Inspector observations only; absence of a problem is not edit permission.
  const std::optional<std::string>& geometryReferenceProblem() const
  {
    return m_geometryReferenceProblem;
  }
  std::optional<std::string> attachmentProblem(const Node& node) const;
  std::string nativeId(const Node& node) const;
  /** The native ID of a side, or an empty string if the face has none yet. */
  std::string nativeSideId(const BrushFace& face) const;
  std::optional<VmfEntryId> registeredBrushFaceEntry(
    const BrushNode& node, size_t faceIndex) const;

  // Observations only, not authoring permission. Bindings are not document entries.
  std::optional<size_t> displacementCreationTargetBinding(
    const BrushNode& node, size_t faceIndex) const;
  bool hasUnchangedOriginalBrushBase(const BrushNode& node) const;
  // Read-only support provenance on an original brush, including registered
  // privately created meshes. Not displacement creation/editing permission.
  bool hasKnownOriginalDisplacementSurface(const BrushNode& node, size_t faceIndex) const;
  // Exact captured Draw base plus registered canonical created mesh.
  // Returns a live native side binding, never a document entry.
  std::optional<size_t> registeredDrawnDisplacementGroundBinding(
    const BrushNode& node, size_t faceIndex) const;

  // Registered private Create on an original or Draw owner, with exact identity
  // relative linear frame (translation only). Returns a native binding, not an entry.
  std::optional<size_t> registeredTranslatedCreatedDisplacementGroundBinding(
    const BrushNode& node, size_t faceIndex) const;

  // Mesh-free actual Draw on its exact captured hull. Support provenance only.
  std::optional<size_t> knownDrawnFlatGroundBinding(
    const BrushNode& node, size_t faceIndex) const;
  // Loaded original rows and whole hull following the original typed translation.
  // Returns a native binding, not an entry or permission to edit.
  std::optional<size_t> registeredTranslatedOriginalDisplacementGroundBinding(
    const BrushNode& node, size_t faceIndex) const;

  // Nonidentity stored world-Z rotation on an immutable axis-aligned native base.
  // Ground observations only: neither bindings nor success grant edit/save permission.
  std::optional<size_t> registeredWorldZOriginalDisplacementGroundBinding(
    const BrushNode& node, size_t faceIndex) const;
  std::optional<size_t> registeredWorldZCreatedDisplacementGroundBinding(
    const BrushNode& node, size_t faceIndex) const;

  NativeVisgroupSnapshot visgroups() const;
  // Share one fresh tree traversal with context validation, never across commands.
  NativeVisgroupView visgroupView(const WorldNode& observedWorld) const;
  std::optional<PreparedNativeVisgroupChange> prepareVisgroupChange(
    const NativeVisgroupRequest& request) const;
  std::vector<std::pair<Node*, NativeVisibility>> visgroupVisibility(
    const PreparedNativeVisgroupChange& change, NativeVisgroupDirection direction) const;
  // Complete projected visibility invalidation closure; no geometry changes.
  std::vector<Node*> applyVisgroupChange(
    PreparedNativeVisgroupChange& change, NativeVisgroupDirection direction);

  NativeCameraSnapshot cameras() const;
  std::optional<PreparedNativeCameraChange> prepareCameraChange(
    const NativeCameraRequest& request) const;
  void applyCameraChange(
    PreparedNativeCameraChange& change, NativeCameraDirection direction);

  NativeCordonSnapshot cordons() const;
  std::optional<PreparedNativeCordonChange> prepareCordonChange(
    const NativeCordonRequest& request) const;
  void applyCordonChange(
    PreparedNativeCordonChange& change, NativeCordonDirection direction);

  /** Admission precedes command mutation. Generated bindings/IDs survive undo,
   * redo and repeated saves; serialization never allocates identities. */
  void validateAdditions(
    const Node& parent, const std::vector<Node*>& nodes, bool duplication) const;
  void registerAdditions(
    const std::vector<Node*>& nodes, bool duplication, const Node* parent = nullptr);
  void validateDuplication(const std::vector<Node*>& nodes) const;
  /** Standalone native selection. Imported templates are never live source IDs. */
  static constexpr size_t MaxClipboardBytes = 16 * 1024 * 1024;
  std::string clipboardText(
    const std::vector<Node*>& roots, const vm::bbox3d& bounds) const;
  std::vector<Node*> registerClipboard(
    const Node& parent, std::string text, const vm::bbox3d& bounds);
  void registerAdditionBatch(
    const std::vector<std::pair<const Node*, std::vector<Node*>>>& additions,
    bool duplication);
  void validateGroupClosure(const std::vector<Node*>& nodes, bool creation = false) const;
  /** Container admission only for a registered loaded/generated group with no
   * parent. The caller must own its lifetime and validate its parked closure.
   * Never admits binding-zero staging nodes or makes detached nodes live.
   * Throws std::invalid_argument without mutation on invalid admission.
   */
  void validateRegisteredDetachedGroup(const GroupNode& group) const;
  void registerGroupChanges(
    Node* created, const std::vector<std::pair<Node*, Node*>>& parents);
  void validateRemoval(const std::vector<Node*>& removalClosure) const;
  PreparedVmfRemoval prepareRemoval(const std::vector<Node*>& roots) const;
  PreparedVmfRemoval prepareGroupRemoval(const std::vector<Node*>& groups) const;
  void validateVisgroupReplay(
    const NativeVisgroupSnapshot& expected, const std::vector<size_t>& bindings) const;
  bool hasVisgroupMember(const Node& node) const;
  // Exact registered node identity, not a numeric native-ID lookup.
  std::optional<NativeVisgroupMemberId> registeredVisgroupMember(const Node& node) const;
  // Explicit command-owned detach boundary; preflight alone publishes nothing.
  void publishRemoval(
    const PreparedVmfRemoval& proof, const std::vector<Node*>& parkedRoots);
  void validateActivation(
    const PreparedVmfRemoval& proof,
    const std::vector<std::pair<Node*, Node*>>& placements) const;
  void activateRemoval(
    const PreparedVmfRemoval& proof, const std::vector<Node*>& restoredRoots);
  void disposeRemoval(const PreparedVmfRemoval& proof);
  void validateReparent(const Node& parent, const std::vector<Node*>& nodes) const;
  void validateContents(
    const Node& node, const NodeContents& contents, const vm::bbox3d& worldBounds) const;

  /** Typed vertex/edge/face tool output. Facets must originate in this brush;
   * splits get fresh IDs and registered replay states. Complete preflight precedes
   * publication; generic contents swaps still cannot acquire side identities. */
  void registerBrushEdits(
    std::vector<std::pair<Node*, NodeContents>>& nodes, const vm::bbox3d& worldBounds);

  // Interactive resource bounds, not Source compiler/branch limits.
  static constexpr size_t MaxCsgInputs = 256;
  static constexpr size_t MaxCsgOutputs = 4096;
  void validateCsgInputs(
    const std::vector<BrushNode*>& inputs, const vm::bbox3d& worldBounds) const;
  /** Allocates all replacement objects/sides in one staged admission. Original
   * objects remain live; the owning compound command parks their complete roots. */
  void registerCsgReplacements(
    const std::vector<BrushNode*>& inputs,
    const std::vector<VmfCsgReplacement>& replacements,
    const vm::bbox3d& worldBounds);
  void validateBrushEditContents(
    const Node& node, const NodeContents& contents, const vm::bbox3d& worldBounds) const;

  /** Command-owned ordinary, one-output clips only. Validates the complete batch
   * before assigning any cut-side identity. Never called by serialization. */
  void registerClips(
    std::vector<std::pair<Node*, NodeContents>>& nodes, const vm::bbox3d& worldBounds);
  void validateClipContents(
    const Node& node, const NodeContents& contents, const vm::bbox3d& worldBounds) const;

  /** One publication for both outputs; siblings are detached and correspond to keepers.
   * Subjects includes unchanged brushes, which must pass the same live admission. */
  void registerBothClips(
    const std::vector<BrushNode*>& subjects,
    std::vector<std::pair<Node*, NodeContents>>& keepers,
    const std::vector<BrushNode*>& siblings,
    const vm::bbox3d& worldBounds);
  void validateBothClipReplay(
    const std::vector<BrushNode*>& subjects,
    const std::vector<std::pair<Node*, NodeContents>>& keepers,
    const std::vector<BrushNode*>& siblings,
    const vm::bbox3d& worldBounds) const;

  /** Immutable-source delta of the authoritative registered live scene, not a
   * detached clone that merely reuses source IDs. Plain native additions/deletions
   * and brush-entity wrapping retain unrelated bytes and opaque payloads. Unsupported
   * edits fail closed with std::invalid_argument; no MAP re-export or filesystem writes.
   */
  std::string serialize(const WorldNode& world) const;
};
} // namespace tb::mdl

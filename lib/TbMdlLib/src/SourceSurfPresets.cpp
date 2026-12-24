/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "mdl/SourceSurfPresets.h"

#include "mdl/BrushFace.h"
#include "mdl/BrushNode.h"
#include "mdl/CommandProcessor.h"
#include "mdl/EditorContext.h"
#include "mdl/EntityNode.h"
#include "mdl/LayerNode.h"
#include "mdl/Map.h"
#include "mdl/Map_Nodes.h"
#include "mdl/Map_Selection.h"
#include "mdl/Transaction.h"
#include "mdl/VmfScene.h"

#include "kd/string_compare.h"
#include "kd/string_format.h"

#include "vm/vec_io.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <limits>
#include <locale>
#include <memory>
#include <set>
#include <sstream>

namespace tb::mdl
{
namespace
{
using Preset = SourceSurfPreset;

BrushNode* selectedWorldBrush(const Map& map)
{
  const auto& selection = map.selection();
  if (
    selection.nodes.size() != 1 || selection.brushes.size() != 1
    || selection.hasBrushFaces())
    return nullptr;
  auto* brush = selection.brushes.front();
  if (
    brush->parent() != map.worldNode().defaultLayer() || !brush->visible()
    || !map.editorContext().selectable(*brush)
    || std::ranges::any_of(brush->brush().faces(), [](const auto& face) {
         return bool(face.sourceDisplacement());
       }))
    return nullptr;
  return brush;
}

bool finite(const vm::vec3d& value)
{
  return std::isfinite(value.x()) && std::isfinite(value.y()) && std::isfinite(value.z());
}

std::string vectorText(const vm::vec3d& value)
{
  auto stream = std::ostringstream{};
  stream.imbue(std::locale::classic());
  stream << std::setprecision(std::numeric_limits<double>::max_digits10) << value;
  return stream.str();
}

Result<std::string> destinationName(
  const Map& map, const SourceSurfPresetOptions& options)
{
  const auto& name = options.destination;
  const auto reset = options.preset == Preset::FallReset;
  if (
    (reset && name.empty()) || name.size() > 63
    || name.find_first_not_of(
         "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")
         != std::string::npos)
    return Error{
      "Use a destination name of 1–63 letters, digits, underscores or hyphens."};

  // A scene entity projects only the first occurrence of a repeated key. Inspect
  // current native bytes once on Apply, including hidden and pasted entities.
  const auto doc = VmfDocument::parse(map.vmfScene()->serialize(map.worldNode()));
  auto reserved = std::set<std::string>{};
  auto destination = std::string{};
  for (size_t i = 0; i < doc.entries().size(); ++i)
  {
    const auto& entry = doc.entry(i);
    if (!entry.value || !entry.parent)
      continue;
    const auto key = doc.decodedKey(i);
    const auto value = doc.tokenContents(*entry.value);
    if (
      kdl::ci::str_is_equal(key, "target")
      || kdl::ci::str_is_equal(doc.decodedKey(*entry.parent), "connections"))
      reserved.insert(kdl::str_to_lower(value.substr(0, value.find_first_of(",\033"))));
    if (!kdl::ci::str_is_equal(key, "targetname"))
      continue;
    reserved.insert(kdl::str_to_lower(value));
    if (!reset || !kdl::ci::str_is_equal(name, value))
      continue;
    if (!destination.empty())
      return Error{"More than one entity uses that destination name."};
    const auto parent = *entry.parent;
    auto names = size_t{0};
    auto classes = size_t{0};
    const auto wrapper = doc.entry(parent).parent;
    auto point =
      kdl::ci::str_is_equal(doc.decodedKey(parent), "entity")
      && (!wrapper || (!doc.entry(*wrapper).parent && doc.decodedKey(*wrapper) == "hidden"));
    for (const auto child : doc.entry(parent).children)
    {
      const auto field = doc.decodedKey(child);
      if (kdl::ci::str_is_equal(field, "targetname"))
        ++names;
      if (kdl::ci::str_is_equal(field, "classname"))
      {
        ++classes;
        const auto token = doc.entry(child).value;
        point = point && token
                && kdl::ci::str_is_equal(
                  doc.tokenContents(*token), "info_teleport_destination");
      }
      if (kdl::ci::str_is_equal(field, "solid"))
        point = false;
    }
    if (!point || names != 1 || classes != 1)
      return Error{"Name one existing, unambiguous info_teleport_destination."};
    destination = value;
  }
  if (reset)
  {
    if (destination.empty())
      return Error{"Name one existing, unambiguous info_teleport_destination."};
    return destination;
  }
  if (!name.empty())
  {
    if (reserved.contains(kdl::str_to_lower(name)))
      return Error{
        "That destination name is already used. Clear it for an automatic name."};
    return name;
  }
  const auto prefix = options.preset == Preset::StageTeleport ? "surf_stage_"
                      : options.preset == Preset::Checkpoint  ? "surf_checkpoint_"
                                                              : "surf_exit_";
  for (size_t n = 1;; ++n)
  {
    auto candidate = prefix + std::to_string(n);
    if (!reserved.contains(candidate))
      return candidate;
  }
}
} // namespace

std::optional<vm::vec3d> defaultSourceSurfExit(const Map& map, const Preset preset)
{
  const auto* brush = selectedWorldBrush(map);
  if (!brush)
    return std::nullopt;
  const auto& bounds = brush->brush().bounds();
  // Keep a paired exit outside its own trigger. This is not a clearance test.
  return vm::vec3d{
    preset == Preset::Checkpoint ? bounds.center().x() : bounds.max.x() + 128,
    bounds.center().y(),
    bounds.max.z() + 16};
}

Result<std::string> createSourceSurfPreset(
  Map& map, const SourceSurfPresetOptions& options)
{
  auto* layer = map.worldNode().defaultLayer();
  const auto& context = map.editorContext();
  if (
    !map.vmfScene() || map.isReadOnlyVmfPreview()
    || map.commandProcessor().isTransactionActive() || !context.canChangeSelection()
    || context.currentGroup() || !layer->editable() || !layer->visible())
    return Error{"Use an editable VMF, close groups and finish any active edit first."};

  const auto preset = options.preset;
  const auto booster = preset == Preset::Booster;
  const auto checkpoint = preset == Preset::Checkpoint;
  auto* brush = selectedWorldBrush(map);
  if (!checkpoint && !brush)
    return Error{"Select one editable, ungrouped world brush without displacements."};
  if (booster && (options.speed < 1 || !finite(options.pushAngles)))
    return Error{"Enter a positive speed and finite push angles."};

  auto name = std::string{};
  if (!booster)
  {
    try
    {
      const auto result = destinationName(map, options);
      if (result.is_error())
        return result;
      name = result.value();
    }
    catch (const std::exception&)
    {
      return Error{"Cannot verify destination names in the current VMF."};
    }
  }

  auto exit = std::unique_ptr<EntityNode>{};
  if (!booster && preset != Preset::FallReset)
  {
    const auto position =
      options.exitPosition ? options.exitPosition : defaultSourceSurfExit(map, preset);
    if (!position || !finite(*position) || !map.worldBounds().contains(*position))
      return Error{"Enter an exit X Y Z within the map bounds."};
    exit = std::make_unique<EntityNode>(Entity{
      {{"classname", "info_teleport_destination"},
       {"targetname", name},
       {"origin", vectorText(*position)},
       {"angles", "0 0 0"}}});
  }

  auto trigger = std::unique_ptr<EntityNode>{};
  if (!checkpoint)
  {
    auto entity = Entity{
      {{"classname", booster ? "trigger_push" : "trigger_teleport"},
       {"spawnflags", "1"}}};
    if (booster)
    {
      entity.addOrUpdateProperty("speed", std::to_string(options.speed));
      entity.addOrUpdateProperty("pushdir", vectorText(options.pushAngles));
    }
    else
      entity.addOrUpdateProperty("target", name);
    trigger = std::make_unique<EntityNode>(std::move(entity));
  }

  auto transaction = Transaction{
    map,
    checkpoint ? "Create Surf Checkpoint"
    : booster  ? "Create Surf Booster"
               : "Create Surf Teleport"};
  deselectAll(map);
  auto* owner = trigger.get();
  auto* destination = exit.get();
  auto nodes = std::vector<Node*>{};
  if (owner)
    nodes.push_back(trigger.release());
  if (destination)
    nodes.push_back(exit.release());
  if (
    addNodes(map, {{layer, nodes}}).empty()
    || (owner && !reparentNodes(map, {{owner, {brush}}})))
  {
    transaction.cancel();
    return Error{"VMF refused the new entities or brush ownership. See the console."};
  }
  if (owner)
  {
    auto material = brush->brush();
    for (auto& face : material.faces())
      face.setMaterialName("tools/toolstrigger");
    auto changes = std::vector<std::pair<Node*, NodeContents>>{};
    changes.emplace_back(brush, NodeContents{std::move(material)});
    if (!updateNodeContents(map, "Set Trigger Material", std::move(changes)))
    {
      transaction.cancel();
      return Error{"Cannot safely apply the trigger material to this brush."};
    }
  }
  if (destination)
    selectNodes(map, {destination});
  else
    selectNodes(map, {brush});
  if (!transaction.commit())
    return Error{"VMF refused the preset. See the console."};
  return name;
}
} // namespace tb::mdl

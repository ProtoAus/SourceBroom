/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "base/PreferenceManager.h"
#include "fs/TestEnvironment.h"
#include "gl/OrthographicCamera.h"
#include "gl/PerspectiveCamera.h"
#include "mdl/BrushFace.h"
#include "mdl/BrushFaceHandle.h"
#include "mdl/BrushNode.h"
#include "mdl/Grid.h"
#include "mdl/GroupNode.h"
#include "mdl/Map.h"
#include "mdl/Map_Brushes.h"
#include "mdl/Map_Groups.h"
#include "mdl/Map_Picking.h"
#include "mdl/Map_Selection.h"
#include "mdl/VmfDocument.h"
#include "mdl/VmfScene.h"
#include "mdl/WorldNode.h"
#include "prefs/Preferences.h"
#include "ui/ExtrudeTool.h"
#include "ui/ExtrudeToolController.h"
#include "ui/GestureTracker.h"
#include "ui/InputState.h"
#include "ui/MapDocument.h"
#include "ui/MapDocumentFixture.h"
#include "ui/PickRequest.h"
#include "ui/ToolController.h"

#include "vm/mat_ext.h"

#include <array>
#include <ranges>
#include <set>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

namespace tb::ui
{
namespace
{
// Independently authored controls, never a user map or engine asset.
std::string extensionCube(const int id, const int x, const bool wedge)
{
  const auto point = [=](int a, int b, int c) {
    if (wedge && c == 64)
    {
      c += (a - x) / 4;
    }
    return "(" + std::to_string(a) + " " + std::to_string(b) + " " + std::to_string(c)
           + ")";
  };
  const auto planes = std::array<std::string, 6>{
    point(x, 0, 0) + point(x, 64, 0) + point(x, 0, 64),
    point(x + 64, 0, 0) + point(x + 64, 0, 64) + point(x + 64, 64, 0),
    point(x, 0, 0) + point(x, 0, 64) + point(x + 64, 0, 0),
    point(x, 64, 0) + point(x + 64, 64, 0) + point(x, 64, 64),
    point(x, 0, 0) + point(x + 64, 0, 0) + point(x, 64, 0),
    point(x, 0, 64) + point(x, 64, 64) + point(x + 64, 0, 64)};
  auto result = "solid { id " + std::to_string(id) + "\n";
  for (size_t i = 0; i < planes.size(); ++i)
  {
    result += "side { id " + std::to_string(id + 1 + int(i)) + " plane \"" + planes[i]
      + "\" material synthetic/grid uaxis \"[1 0 0 4] 0.5\" vaxis \"[0 -1 0 -8] 0.25\" "
        "rotation 13 lightmapscale 24 smoothing_groups 7 }\n";
  }
  return result + "editor { color \"12 34 56\" } }";
}
std::vector<mdl::BrushNode*> extensionBrushes(mdl::Map& map)
{
  auto result = std::vector<mdl::BrushNode*>{};
  const auto visit = [&](auto&& self, mdl::Node& node) -> void {
    if (auto* brush = dynamic_cast<mdl::BrushNode*>(&node))
    {
      result.push_back(brush);
    }
    for (auto* child : node.children())
    {
      self(self, *child);
    }
  };
  visit(visit, map.worldNode());
  return result;
}
void checkIds(const std::string& bytes, const size_t count)
{
  const auto document = mdl::VmfDocument::parse(bytes);
  auto solids = std::set<std::string>{};
  auto sides = std::set<std::string>{};
  for (const auto& entry : document.entries())
  {
    const auto kind = document.tokenContents(entry.key);
    if (!entry.isBlock() || (kind != "solid" && kind != "side"))
    {
      continue;
    }
    for (const auto child : entry.children)
    {
      const auto& field = document.entries()[child];
      if (!field.isBlock() && document.tokenContents(field.key) == "id")
      {
        const auto id = std::string{document.tokenContents(*field.value)};
        CHECK((kind == "solid" ? solids : sides).insert(id).second);
      }
    }
  }
  CHECK(solids.size() == count);
  CHECK(sides.size() == count * 6);
}
} // namespace

TEST_CASE(
  "Native Ctrl Shift extension previews IDs UVs history and save reopen",
  "[NativeExtrudeSafety]")
{
  const auto inward = GENERATE(false, true);
  const auto wedge = GENERATE(false, true);
  const auto entity = GENERATE(false, true);
  const auto alignment = GENERATE(false, true);
  CAPTURE(inward, wedge, entity, alignment);
  const auto oldAlignment = pref(Preferences::AlignmentLock);
  struct RestoreAlignment
  {
    bool value;
    ~RestoreAlignment() { setPref(Preferences::AlignmentLock, value); }
  } restore{oldAlignment};
  setPref(Preferences::AlignmentLock, alignment);
  const auto cube1 = extensionCube(10, 0, wedge);
  const auto cube2 = extensionCube(30, 128, wedge);
  const auto unrelated = std::string{
    "\nentity { id 90 classname info_target origin \"300.000 4.00 5.0\" "
    "connections { OnUser1 \"a,Enable,,0,-1\" OnUser1 \"b,Disable,,1,-1\" } }\n"};
  const auto source =
    std::string{
      "// independent native extrusion control\nworld { id 1 classname worldspawn "}
    + (entity ? "} entity { id 2 classname func_detail " : "") + cube1 + cube2 + "}"
    + unrelated;
  auto env = fs::TestEnvironment{};
  env.createFile("extension.vmf", source);
  auto fixture = MapDocumentFixture{};
  auto& document = fixture.load(
    env.dir() / "extension.vmf",
    {.mapFormat = mdl::MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  auto& map = document.map();
  const auto originals = extensionBrushes(map);
  REQUIRE(originals.size() == 2);
  mdl::selectNodes(map, {originals.begin(), originals.end()});
  const auto baseline = map.modificationCount();
  const auto normal = vm::normalize(vm::vec3d{wedge ? -0.25 : 0, 0, 1});
  auto handles = std::vector<ExtrudeDragHandle>{};
  for (auto* original : originals)
  {
    const auto top = original->brush().findFace(normal);
    REQUIRE(top);
    handles.emplace_back(mdl::BrushFaceHandle{*original, *top});
  }
  const auto assertLive = [&](const ExtrudeDragState& state) {
    const auto live = extensionBrushes(map);
    for (const auto& face : state.currentDragFaces)
    {
      REQUIRE(std::ranges::find(live, &face.node()) != live.end());
      CHECK(face.faceIndex() < face.node().brush().faceCount());
    }
  };
  auto state =
    ExtrudeDragState{handles, ExtrudeTool::getDragFaces(handles), true, {0, 0, 0}};
  auto tool = ExtrudeTool{document};
  tool.beginExtrude();
  // Each update rolls back the prior preview, including a direction reversal.
  for (const auto z : {8.0, 24.0, 0.0, -8.0, inward ? -16.0 : 16.0})
  {
    REQUIRE(tool.extrude({0, 0, z}, state));
    CHECK(state.totalDelta == vm::vec3d{0, 0, z});
    assertLive(state);
    CHECK(extensionBrushes(map).size() == (z == 0 ? 2u : 4u));
    if (z == 0)
    {
      CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
    }
  }
  const auto admitted = map.vmfScene()->serialize(map.worldNode());
  const auto oldDelta = state.totalDelta;
  REQUIRE(
    tool.extrude({0, 0, -256}, state)); // Beyond full depth: retain last good preview.
  CHECK(state.totalDelta == oldDelta);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == admitted);
  assertLive(state);
  REQUIRE(state.currentDragFaces.size() == 2);
  if (!inward)
  {
    CHECK(admitted.find(cube1) != std::string::npos);
    CHECK(admitted.find(cube2) != std::string::npos);
  }
  CHECK(admitted.find(unrelated) != std::string::npos);
  checkIds(admitted, 4);
  for (size_t i = 0; i < 2; ++i)
  {
    const auto& newNode = state.currentDragFaces[i].node();
    CHECK(newNode.parent() == originals[i]->parent());
    CHECK(newNode.lineNumber() != originals[i]->lineNumber());
    for (const auto& face : newNode.brush().faces())
    {
      for (const auto& originalFace : handles[i].brushAtDragStart.faces())
      {
        CHECK(face.lineNumber() != originalFace.lineNumber());
      }
    }
    auto expected = handles[i].brushAtDragStart.face(handles[i].faceHandle.faceIndex());
    REQUIRE(expected.transform(vm::translation_matrix(oldDelta), alignment).is_success());
    const auto& actual = state.currentDragFaces[i].face();
    CHECK(actual.uvAttributes() == expected.uvAttributes());
    CHECK(
      actual.takeUvCoordSystemSnapshot()->uAxis
      == expected.takeUvCoordSystemSnapshot()->uAxis);
    CHECK(
      actual.takeUvCoordSystemSnapshot()->vAxis
      == expected.takeUvCoordSystemSnapshot()->vAxis);
  }
  tool.commit(state);
  CHECK(map.modificationCount() == baseline + 1);
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  CHECK(map.modificationCount() == baseline);
  CHECK(map.selection().brushes.size() == 2);
  map.redoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == admitted);
  const auto output = env.dir() / "extended.vmf";
  REQUIRE(map.saveAs(output).is_success());
  auto reopened = MapDocumentFixture{};
  auto& reloaded = reopened.load(
    output, {.mapFormat = mdl::MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  CHECK(reloaded.map().vmfScene()->serialize(reloaded.map().worldNode()) == admitted);
  CHECK(extensionBrushes(reloaded.map()).size() == 4);
}

TEST_CASE(
  "Native Ctrl Shift mixed eligibility refuses the entire batch", "[NativeExtrudeSafety]")
{
  const auto inward = GENERATE(false, true);
  auto second = extensionCube(30, 128, false);
  second.insert(second.find("material"), "unsupported_payload \"preserve me\" ");
  const auto source =
    "world { id 1 classname worldspawn " + extensionCube(10, 0, false) + second + "}";
  auto env = fs::TestEnvironment{};
  env.createFile("refuse.vmf", source);
  auto fixture = MapDocumentFixture{};
  auto& document = fixture.load(
    env.dir() / "refuse.vmf",
    {.mapFormat = mdl::MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  auto& map = document.map();
  auto nodes = extensionBrushes(map);
  REQUIRE(nodes.size() == 2);
  mdl::selectNodes(map, {nodes.begin(), nodes.end()});
  const auto baseline = map.modificationCount();
  auto handles = std::vector<ExtrudeDragHandle>{};
  for (auto* node : nodes)
  {
    handles.emplace_back(
      mdl::BrushFaceHandle{*node, *node->brush().findFace(vm::vec3d{0, 0, 1})});
  }
  auto state =
    ExtrudeDragState{handles, ExtrudeTool::getDragFaces(handles), true, {0, 0, 0}};
  auto tool = ExtrudeTool{document};
  tool.beginExtrude();
  REQUIRE(tool.extrude({0, 0, inward ? -16.0 : 16.0}, state));
  CHECK(state.totalDelta == vm::vec3d{0, 0, 0});
  CHECK(state.currentDragFaces.empty());
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  CHECK(map.modificationCount() == baseline);
  CHECK(map.selection().brushes.size() == 2);
  tool.cancel();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
}
TEST_CASE(
  "Native Ctrl Shift additive replay rejects tampered live and parked data",
  "[NativeExtrudeSafety]")
{
  const auto source =
    "world { id 1 classname worldspawn " + extensionCube(10, 0, false) + "}";
  auto env = fs::TestEnvironment{};
  env.createFile("replay.vmf", source);
  auto fixture = MapDocumentFixture{};
  auto& document = fixture.load(
    env.dir() / "replay.vmf",
    {.mapFormat = mdl::MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  auto& map = document.map();
  auto* original = extensionBrushes(map).front();
  mdl::selectNodes(map, {original});
  auto handles = std::vector<ExtrudeDragHandle>{ExtrudeDragHandle{
    mdl::BrushFaceHandle{*original, *original->brush().findFace(vm::vec3d{0, 0, 1})}}};
  auto state =
    ExtrudeDragState{handles, ExtrudeTool::getDragFaces(handles), true, {0, 0, 0}};
  auto tool = ExtrudeTool{document};
  tool.beginExtrude();
  REQUIRE(tool.extrude({0, 0, 16}, state));
  REQUIRE(state.currentDragFaces.size() == 1);
  auto* output = &state.currentDragFaces.front().node();
  const auto admitted = map.vmfScene()->serialize(map.worldNode());
  tool.commit(state);
  const auto count = map.modificationCount();
  const auto beforeBrush = original->brush();
  auto tampered = beforeBrush;
  REQUIRE(
    tampered
      .transform(map.worldBounds(), vm::translation_matrix(vm::vec3d{1, 0, 0}), false)
      .is_success());
  original->setBrush(std::move(tampered));
  map.undoCommand(); // Refuse before changing selection, ownership or history position.
  CHECK(map.modificationCount() == count);
  CHECK(extensionBrushes(map).size() == 2);
  CHECK(map.selection().brushes == std::vector<mdl::BrushNode*>{output});
  original->setBrush(beforeBrush);
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  const auto outputBrush =
    output->brush(); // Undo owns, but does not delete, this output.
  tampered = outputBrush;
  REQUIRE(
    tampered
      .transform(map.worldBounds(), vm::translation_matrix(vm::vec3d{1, 0, 0}), false)
      .is_success());
  output->setBrush(std::move(tampered));
  map.redoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  CHECK(map.modificationCount() == count - 1);
  output->setBrush(outputBrush);
  map.redoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == admitted);
  CHECK(map.modificationCount() == count);
  map.undoCommand();
  state.currentDragFaces.clear();
  // A new modifying edit disposes the parked output/redo branch safely.
  REQUIRE(
    mdl::createBrush(
      map,
      {{128, 0, 0},
       {144, 0, 0},
       {128, 16, 0},
       {144, 16, 0},
       {128, 0, 16},
       {144, 0, 16},
       {128, 16, 16},
       {144, 16, 16}}));
  CHECK_FALSE(map.canRedoCommand());
  CHECK(extensionBrushes(map).size() == 2);
  CHECK(
    map.vmfScene()->serialize(map.worldNode()).find(extensionCube(10, 0, false))
    != std::string::npos);
}

TEST_CASE(
  "Native Ctrl Shift grouped memberships and unrelated parked outputs replay",
  "[NativeExtrudeSafety]")
{
  const auto entity = GENERATE(false, true);
  auto cube = extensionCube(10, 0, false);
  cube.insert(
    cube.find("color"), entity ? "visgroupid 700 " : "groupid 300 visgroupid 700 ");
  auto source = std::string{
    "visgroups { visgroup { name \"Extension controls\" visgroupid 700 color \"11 22 "
    "33\" } }\n"
    "world { id 1 classname worldspawn "};
  source += entity ? "} entity { id 90 classname func_detail targetname retain_owner "
                   : "group { id 300 editor { color \"44 55 66\" } } ";
  source += cube + "}";
  auto env = fs::TestEnvironment{};
  env.createFile("metadata.vmf", source);
  auto fixture = MapDocumentFixture{};
  auto& document = fixture.load(
    env.dir() / "metadata.vmf",
    {.mapFormat = mdl::MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  auto& map = document.map();
  auto* scene = map.vmfScene();
  auto* original = extensionBrushes(map).front();
  auto* parent = original->parent();
  if (auto* group = dynamic_cast<mdl::GroupNode*>(parent))
  {
    mdl::openGroup(map, *group);
  }
  const auto assertMemberships = [&] {
    const auto metadata = scene->visgroups();
    for (auto* brush : extensionBrushes(map))
    {
      const auto id = scene->registeredVisgroupMember(*brush);
      REQUIRE(id);
      const auto found =
        std::ranges::find(metadata.members, *id, &mdl::NativeVisgroupMember::id);
      REQUIRE(found != metadata.members.end());
      CHECK(found->memberships == std::vector<std::string>{"700"});
      CHECK(brush->parent() == parent);
    }
  };
  const auto extend = [&](const double distance) {
    const auto top = original->brush().findFace(vm::vec3d{0, 0, 1});
    REQUIRE(top);
    auto handles = std::vector<ExtrudeDragHandle>{
      ExtrudeDragHandle{mdl::BrushFaceHandle{*original, *top}}};
    auto state =
      ExtrudeDragState{handles, ExtrudeTool::getDragFaces(handles), true, {0, 0, 0}};
    auto tool = ExtrudeTool{document};
    tool.beginExtrude();
    // Include explicit re-selection in this operation, not a separate undo item.
    mdl::selectNodes(map, {original});
    REQUIRE(tool.extrude({0, 0, distance}, state));
    REQUIRE(state.currentDragFaces.size() == 1);
    tool.commit(state);
    assertMemberships();
  };
  extend(16);
  const auto first = scene->serialize(map.worldNode());
  // Out-of-history authored metadata drift must refuse undo, then permit retry
  // once restored, without deselecting or detaching either side of the extrusion.
  const auto snapshot = scene->visgroups();
  auto request = mdl::NativeVisgroupRequest{snapshot};
  request.memberships.push_back(
    {{*scene->registeredVisgroupMember(*original)}, snapshot.records.front().id, false});
  auto change = scene->prepareVisgroupChange(request);
  REQUIRE(change);
  scene->applyVisgroupChange(*change, mdl::NativeVisgroupDirection::Forward);
  const auto drifted = scene->serialize(map.worldNode());
  const auto count = map.modificationCount();
  map.undoCommand();
  CHECK(map.modificationCount() == count);
  CHECK(extensionBrushes(map).size() == 2);
  CHECK(scene->serialize(map.worldNode()) == drifted);
  scene->applyVisgroupChange(*change, mdl::NativeVisgroupDirection::Backward);
  map.undoCommand();
  CHECK(scene->serialize(map.worldNode()) == source);
  map.redoCommand();
  CHECK(scene->serialize(map.worldNode()) == first);
  extend(32);
  const auto second = scene->serialize(map.worldNode());
  CHECK(extensionBrushes(map).size() == 3);
  map.undoCommand();
  CHECK(scene->serialize(map.worldNode()) == first);
  map.undoCommand(); // The other command's output remains parked, not live.
  CHECK(scene->serialize(map.worldNode()) == source);
  assertMemberships();
  map.redoCommand();
  CHECK(scene->serialize(map.worldNode()) == first);
  assertMemberships();
  map.redoCommand();
  CHECK(scene->serialize(map.worldNode()) == second);
  assertMemberships();
  const auto output = env.dir() / "metadata-saved.vmf";
  REQUIRE(map.saveAs(output).is_success());
  auto reopened = MapDocumentFixture{};
  auto& loaded = reopened.load(
    output, {.mapFormat = mdl::MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  CHECK(loaded.map().vmfScene()->serialize(loaded.map().worldNode()) == second);
  CHECK(extensionBrushes(loaded.map()).size() == 3);
}

TEST_CASE(
  "Native Ctrl Shift actual 2D and 3D drags extend freshly drawn brushes",
  "[NativeExtrudeSafety]")
{
  const auto orthographic = GENERATE(false, true);
  const auto inward = GENERATE(false, true);
  const auto cancel = GENERATE(false, true);
  CAPTURE(orthographic, inward, cancel);
  auto env = fs::TestEnvironment{};
  env.createFile("draw.vmf", "world { id 1 classname worldspawn }\n");
  auto fixture = MapDocumentFixture{};
  auto& document = fixture.load(
    env.dir() / "draw.vmf",
    {.mapFormat = mdl::MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  auto& map = document.map();
  REQUIRE(
    mdl::createBrush(
      map,
      {{-16, -16, -16},
       {16, -16, -16},
       {-16, 16, -16},
       {16, 16, -16},
       {-16, -16, 16},
       {16, -16, 16},
       {-16, 16, 16},
       {16, 16, 16}}));
  REQUIRE(map.selection().brushes.size() == 1);
  auto* original = map.selection().brushes.front();
  const auto originalBounds = original->logicalBounds();
  const auto before = map.vmfScene()->serialize(map.worldNode());
  const auto baseline = map.modificationCount();
  map.grid().toggleSnap();
  auto tool = ExtrudeTool{document};
  auto controller2d = ExtrudeToolController2D{tool};
  auto controller3d = ExtrudeToolController3D{tool};
  auto& controller = orthographic ? static_cast<ToolController&>(controller2d)
                                  : static_cast<ToolController&>(controller3d);
  const auto origin = orthographic ? vm::vec3d{64, 0, 20} : vm::vec3d{64, 0, 64};
  const auto direction =
    orthographic ? vm::vec3d{-1, 0, 0} : vm::normalize(vm::vec3d{-64, 0, -48});
  const auto viewport = gl::Camera::Viewport{0, 0, 1920, 1080};
  const auto perspective = gl::PerspectiveCamera{
    90, 1, 8000, viewport, vm::vec3f{origin}, vm::vec3f{direction}, {0, 1, 0}};
  const auto ortho = gl::OrthographicCamera{
    1, 8000, viewport, vm::vec3f{origin}, vm::vec3f{direction}, {0, 0, 1}};
  const auto& camera = orthographic ? static_cast<const gl::Camera&>(ortho)
                                    : static_cast<const gl::Camera&>(perspective);
  const auto input = [&](const vm::ray3d& ray) {
    auto state = InputState{0, 0};
    state.setPickRequest(PickRequest{ray, camera});
    auto result = mdl::PickResult{};
    mdl::pick(map, ray, result);
    state.setModifierKeys(ModifierKeys::Shift | ModifierKeys::CtrlCmd);
    controller.pick(state, result);
    state.setPickResult(std::move(result));
    state.mouseDown(MouseButtons::Left);
    return state;
  };
  auto start = input({origin, direction});
  auto tracker = controller.acceptMouseDrag(start);
  REQUIRE(tracker);
  REQUIRE(tool.proposedDragHandles().size() == 1);
  const auto delta = inward ? -8.0 : 8.0;
  auto drag = input(
    orthographic ? vm::ray3d{origin + vm::vec3d{0, 0, delta}, direction}
                 : vm::ray3d{origin, vm::normalize(vm::vec3d{-64, 0, -48 + delta})});
  REQUIRE(tracker->update(drag));
  REQUIRE(extensionBrushes(map).size() == 2);
  if (cancel)
  {
    tracker->cancel();
    CHECK(extensionBrushes(map).size() == 1);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == before);
    CHECK(map.modificationCount() == baseline);
    return;
  }
  tracker->end(drag);
  const auto brushes = extensionBrushes(map);
  REQUIRE(brushes.size() == 2);
  auto* output = brushes[0] == original ? brushes[1] : brushes[0];
  const auto min = inward ? vm::vec3d{-16, -16, -16} : vm::vec3d{-16, -16, 16};
  const auto max = inward ? vm::vec3d{16, 16, 8} : vm::vec3d{16, 16, 24};
  CHECK(vm::is_equal(output->logicalBounds().min, min, 1e-6));
  CHECK(vm::is_equal(output->logicalBounds().max, max, 1e-6));
  if (!inward)
  {
    CHECK(original->logicalBounds() == originalBounds);
  }
  const auto after = map.vmfScene()->serialize(map.worldNode());
  CHECK(map.modificationCount() == baseline + 1);
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == before);
  map.redoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == after);
}
} // namespace tb::ui

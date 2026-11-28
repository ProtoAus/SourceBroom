/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "SourceDisplacementFixture.h"
#include "base/Logger.h"
#include "fs/TestEnvironment.h"
#include "mdl/BrushFace.h"
#include "mdl/BrushFaceHandle.h"
#include "mdl/BrushNode.h"
#include "mdl/CommandProcessor.h"
#include "mdl/Grid.h"
#include "mdl/GroupNode.h"
#include "mdl/LayerNode.h"
#include "mdl/Map.h"
#include "mdl/MapFixture.h"
#include "mdl/MapFormat.h"
#include "mdl/Map_Brushes.h"
#include "mdl/Map_Geometry.h"
#include "mdl/Map_Groups.h"
#include "mdl/Map_Selection.h"
#include "mdl/Transaction.h"
#include "mdl/VmfDocument.h"
#include "mdl/VmfScene.h"
#include "mdl/WorldNode.h"

#include "vm/mat_ext.h"

#include <array>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

namespace tb::mdl
{
namespace
{
class CsgErrorLogger : public Logger
{
private:
  void doLog(const LogLevel level, const std::string_view message) override
  {
    if (level == LogLevel::Error)
    {
      std::cout << "CSG LOG " << message << std::endl;
    }
  }
};

// Independently authored cubes. No user VMF or MAP-format conversion.
std::string csgCube(const int id, const int x, const std::string& cache)
{
  const auto point = [x](const int dx, const int y, const int z) {
    return std::to_string(x + dx) + " " + std::to_string(y) + " " + std::to_string(z);
  };
  const auto rings = std::array<std::array<std::string, 4>, 6>{
    {{point(0, 0, 0), point(0, 64, 0), point(0, 64, 64), point(0, 0, 64)},
     {point(64, 0, 0), point(64, 0, 64), point(64, 64, 64), point(64, 64, 0)},
     {point(0, 0, 0), point(0, 0, 64), point(64, 0, 64), point(64, 0, 0)},
     {point(0, 64, 0), point(64, 64, 0), point(64, 64, 64), point(0, 64, 64)},
     {point(0, 0, 0), point(64, 0, 0), point(64, 64, 0), point(0, 64, 0)},
     {point(0, 0, 64), point(0, 64, 64), point(64, 64, 64), point(64, 0, 64)}}};
  auto result = "solid { id " + std::to_string(id) + "\n";
  for (size_t i = 0; i < rings.size(); ++i)
  {
    const auto& ring = rings[i];
    result += "side { id " + std::to_string(id + int(i) + 1) + " plane \"("
      + ring[0] + ") (" + ring[1] + ") (" + ring[3]
      + ")\" material synthetic/csg uaxis \"[1 0 0 0] 0.25\""
        " vaxis \"[0 -1 0 0] 0.25\" rotation 0 lightmapscale 24 smoothing_groups 7\n";
    if (!cache.empty())
    {
      result += cache + " {\n";
      if (cache == "point_data")
      {
        result += "numpts 4\n";
      }
      for (size_t j = 0; j < ring.size(); ++j)
      {
        result += cache == "point_data" ? "point \"" + std::to_string(j) + " " : "v \"";
        result += ring[j] + "\"\n";
      }
      result += "}\n";
    }
    result += "}\n";
  }
  return result + "editor { color \"12 34 56\" } }\n";
}
std::string csgSource(const std::string& cache)
{
  return "// authored CSG preservation control\nversioninfo { formatversion 100 }\n"
    "world { id 1 classname worldspawn\n"
    + csgCube(10, 0, cache) + csgCube(30, 32, cache)
    + "}\nentity { id 80 classname info_target origin \"300.000 4.00 5.0\"\n"
      "connections { OnUser1 \"a,Enable,,0,-1\" OnUser1 \"b,Disable,,1,-1\" } }\n";
}
void csgWrite(const std::filesystem::path& path, const std::string& source)
{
  auto file = std::ofstream{path, std::ios::binary};
  REQUIRE(file.is_open());
  file << source;
  file.close();
  REQUIRE_FALSE(file.fail());
}
std::string csgRead(const std::filesystem::path& path)
{
  auto file = std::ifstream{path, std::ios::binary};
  REQUIRE(file.is_open());
  return {std::istreambuf_iterator<char>{file}, {}};
}
std::vector<BrushNode*> csgBrushes(Map& map)
{
  auto result = std::vector<BrushNode*>{};
  const auto visit = [&](auto&& self, Node& node) -> void {
    if (auto* brush = dynamic_cast<BrushNode*>(&node))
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
bool csgPerform(Map& map, const std::string& operation)
{
  if (operation == "merge")
  {
    return csgConvexMerge(map);
  }
  if (operation == "subtract")
  {
    return csgSubtract(map);
  }
  if (operation == "intersect")
  {
    return csgIntersect(map);
  }
  return csgHollow(map);
}
void checkCsgSides(
  const std::string& saved, const std::string& cache, const size_t expected)
{
  const auto document = VmfDocument::parse(saved);
  auto ids = std::set<std::string>{};
  size_t sides = 0;
  for (const auto& entry : document.entries())
  {
    if (!entry.isBlock() || document.tokenContents(entry.key) != "side")
    {
      continue;
    }
    ++sides;
    size_t caches = 0;
    bool lighting = false;
    bool smoothing = false;
    for (const auto child : entry.children)
    {
      const auto& property = document.entries()[child];
      const auto name = document.tokenContents(property.key);
      if (property.isBlock())
      {
        if (name == cache)
        {
          ++caches;
        }
        continue;
      }
      if (name == "id")
      {
        CHECK(ids.insert(std::string{document.tokenContents(*property.value)}).second);
      }
      if (name == "lightmapscale")
      {
        CHECK(document.tokenContents(*property.value) == "24");
        lighting = true;
      }
      if (name == "smoothing_groups")
      {
        CHECK(document.tokenContents(*property.value) == "7");
        smoothing = true;
      }
    }
    CHECK(lighting);
    CHECK(smoothing);
    CHECK(caches == (cache.empty() ? 0u : 1u));
  }
  CHECK(sides == expected);
  CHECK(ids.size() == sides);
}
} // namespace

TEST_CASE("Vmf CSG ordinary tools native history and save reopen", "[vmf][csg]")
{
  const auto cache =
    GENERATE(std::string{}, std::string{"point_data"}, std::string{"vertices_plus"});
  const auto operation = GENERATE(
    std::string{"merge"},
    std::string{"subtract"},
    std::string{"intersect"},
    std::string{"hollow"});
  CAPTURE(cache, operation);
  const auto source = csgSource(cache);
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "csg-input.vmf";
  const auto output = env.dir() / "csg-saved.vmf";
  csgWrite(input, source);
  const auto config =
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}};
  auto fixture = MapFixture{};
  auto& map = fixture.load(input, config);
  auto originals = csgBrushes(map);
  REQUIRE(originals.size() == 2);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  // Existing native movement acts before the desired topology assertion.
  selectNodes(map, {originals.front()});
  REQUIRE(translateSelection(map, {1, 2, 3}));
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  deselectAll(map);
  selectNodes(
    map,
    operation == "hollow" || operation == "subtract"
      ? std::vector<Node*>{originals.front()}
      : std::vector<Node*>{originals.begin(), originals.end()});
  const auto count = map.modificationCount();
  const auto perform = [&]() {
    if (operation == "merge")
    {
      return csgConvexMerge(map);
    }
    if (operation == "subtract")
    {
      return csgSubtract(map);
    }
    if (operation == "intersect")
    {
      return csgIntersect(map);
    }
    return csgHollow(map);
  };
  REQUIRE(perform());
  CHECK(map.modificationCount() == count + 1);
  auto results = csgBrushes(map);
  CHECK(results.size() == (operation == "hollow" ? 7u : 1u));
  const auto saved = map.vmfScene()->serialize(map.worldNode());
  size_t expectedSides = 0;
  for (const auto* result : results)
  {
    expectedSides += result->brush().faceCount();
  }
  checkCsgSides(saved, cache, expectedSides);
  CHECK(saved != source);
  CHECK(saved.find("300.000 4.00 5.0") != std::string::npos);
  CHECK(
    saved.find("OnUser1 \"a,Enable,,0,-1\" OnUser1 \"b,Disable,,1,-1\"")
    != std::string::npos);
  REQUIRE(map.saveAs(output).is_success());
  CHECK(csgRead(output) == saved);
  auto reopen = MapFixture{};
  auto& loaded = reopen.load(output, config);
  CHECK(csgBrushes(loaded).size() == results.size());
  deselectAll(loaded);
  selectNodes(loaded, {csgBrushes(loaded).front()});
  REQUIRE(translateSelection(loaded, {1, 0, 0}));
  map.undoCommand();
  CHECK(map.modificationCount() == count);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  map.redoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == saved);
  CHECK(csgRead(input) == source);
}

TEST_CASE(
  "Vmf CSG guarded inputs leave bytes history selection and IDs unchanged", "[vmf][csg]")
{
  const auto reason = GENERATE(
    std::string{"partial-cache"},
    std::string{"terrain"},
    std::string{"reference"},
    std::string{"opaque"});
  const auto operation = GENERATE(
    std::string{"merge"},
    std::string{"subtract"},
    std::string{"intersect"},
    std::string{"hollow"});
  CAPTURE(reason, operation);
  auto source = csgSource("");
  const auto side = source.find("side { id 16");
  REQUIRE(side != std::string::npos);
  const auto position = source.find("material", side);
  REQUIRE(position != std::string::npos);
  if (reason == "partial-cache")
  {
    source.insert(
      position,
      "vertices_plus { v \"0 0 64\" v \"0 64 64\" v \"64 64 64\" v \"64 0 64\" } ");
  }
  else if (reason == "terrain")
  {
    source.insert(position, test::displacementBlock());
  }
  else if (reason == "opaque")
  {
    source.insert(position, "future_side_payload { opaque retained } ");
  }
  else
  {
    source += "entity { id 90 classname info_overlay sides \"11\" origin \"4 5 6\" }\n";
  }
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "guarded.vmf";
  csgWrite(input, source);
  auto fixture = MapFixture{};
  auto& map = fixture.load(
    input, {.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  const auto brushes = csgBrushes(map);
  REQUIRE(brushes.size() == 2);
  selectNodes(
    map,
    operation == "subtract" || operation == "hollow"
      ? std::vector<Node*>{brushes.front()}
      : std::vector<Node*>{brushes.begin(), brushes.end()});
  const auto selection = map.selection().nodes;
  const auto count = map.modificationCount();
  const auto history = map.undoCommandName();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  CHECK_FALSE(csgPerform(map, operation));
  CHECK(map.modificationCount() == count);
  CHECK(map.undoCommandName() == history);
  CHECK(map.selection().nodes == selection);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  CHECK(csgRead(input) == source);
}

TEST_CASE("Vmf CSG native group and brush entity ownership round trips", "[vmf][csg]")
{
  const auto entity = GENERATE(false, true);
  const auto operation = GENERATE(
    std::string{"merge"},
    std::string{"subtract"},
    std::string{"intersect"},
    std::string{"hollow"});
  CAPTURE(entity, operation);
  const auto solids = csgCube(10, 0, "point_data") + csgCube(30, 32, "point_data");
  auto source = std::string{"world { id 1 classname worldspawn\n"};
  if (entity)
  {
    source += "}\nentity { id 90 classname func_detail targetname detail_controls\n"
              + solids + "}\n";
  }
  else
  {
    auto grouped = solids;
    size_t position = 0;
    while ((position = grouped.find("editor { color", position)) != std::string::npos)
    {
      grouped.insert(position + 9, "groupid 90 ");
      position += 20;
    }
    source += "group { id 90 editor { color \"4 5 6\" } }\n" + grouped + "}\n";
  }
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "owned.vmf";
  csgWrite(input, source);
  auto fixture = MapFixture{};
  auto& map = fixture.load(
    input, {.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  auto* parent = map.worldNode().defaultLayer()->children().front();
  if (auto* group = dynamic_cast<GroupNode*>(parent))
  {
    openGroup(map, *group);
  }
  auto brushes = csgBrushes(map);
  REQUIRE(brushes.size() == 2);
  selectNodes(
    map,
    operation == "subtract" || operation == "hollow"
      ? std::vector<Node*>{brushes.front()}
      : std::vector<Node*>{brushes.begin(), brushes.end()});
  REQUIRE(csgPerform(map, operation));
  for (const auto* brush : csgBrushes(map))
  {
    CHECK(brush->parent() == parent);
  }
  const auto saved = map.vmfScene()->serialize(map.worldNode());
  CHECK(
    saved.find(entity ? "targetname detail_controls" : "color \"4 5 6\"")
    != std::string::npos);
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  map.redoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == saved);
}

TEST_CASE(
  "Vmf CSG empty intersection removes and restores native ownership roots", "[vmf][csg]")
{
  const auto grouped = GENERATE(false, true);
  auto solids = csgCube(10, 0, "vertices_plus") + csgCube(30, 128, "vertices_plus");
  auto source = std::string{"world { id 1 classname worldspawn\n"};
  if (grouped)
  {
    size_t position = 0;
    while ((position = solids.find("editor { color", position)) != std::string::npos)
    {
      solids.insert(position + 9, "groupid 90 ");
      position += 20;
    }
    source += "group { id 90 editor { color \"4 5 6\" } }\n" + solids + "}\n";
  }
  else
  {
    source += "}\nentity { id 90 classname func_detail\n" + solids + "}\n";
  }
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "empty.vmf";
  csgWrite(input, source);
  auto fixture = MapFixture{};
  auto& map = fixture.load(
    input, {.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  if (
    auto* group =
      dynamic_cast<GroupNode*>(map.worldNode().defaultLayer()->children().front()))
  {
    openGroup(map, *group);
  }
  const auto originals = csgBrushes(map);
  selectNodes(map, {originals.begin(), originals.end()});
  REQUIRE(csgIntersect(map));
  CHECK(csgBrushes(map).empty());
  CHECK(map.worldNode().defaultLayer()->children().empty());
  const auto saved = map.vmfScene()->serialize(map.worldNode());
  CHECK(saved.find("solid") == std::string::npos);
  CHECK(saved.find("func_detail") == std::string::npos);
  map.undoCommand();
  CHECK(csgBrushes(map).size() == 2);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  map.redoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == saved);
}

TEST_CASE(
  "Vmf CSG replay refuses changed live or parked replacement data and retries",
  "[vmf][csg]")
{
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "replay.vmf";
  const auto source = csgSource("point_data");
  csgWrite(input, source);
  auto fixture = MapFixture{};
  auto& map = fixture.load(
    input, {.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  const auto originals = csgBrushes(map);
  selectNodes(map, {originals.begin(), originals.end()});
  REQUIRE(csgConvexMerge(map));
  auto* output = csgBrushes(map).front();
  const auto expected = output->brush();
  const auto saved = map.vmfScene()->serialize(map.worldNode());
  auto changed = expected;
  if (GENERATE(false, true))
  {
    changed.face(0).setSourceLightmapScale(64);
  }
  else
  {
    auto uv = changed.face(0).uvAttributes();
    uv.offset[0] += 7;
    REQUIRE(changed.face(0).setUvAttributes(uv).is_success());
  }
  output->setBrush(changed);
  const auto count = map.modificationCount();
  const auto selection = map.selection().nodes;
  const auto history = map.undoCommandName();
  map.undoCommand();
  CHECK(map.modificationCount() == count);
  CHECK(map.undoCommandName() == history);
  CHECK(map.selection().nodes == selection);
  CHECK(csgBrushes(map).size() == 1);
  output->setBrush(expected);
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  const auto redo = map.redoCommandName();
  output->setBrush(changed);
  map.redoCommand();
  CHECK(map.redoCommandName() == redo);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  output->setBrush(expected);
  map.redoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == saved);
}

TEST_CASE(
  "Vmf CSG staged late refusal does not consume identities or bindings", "[vmf][csg]")
{
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "late.vmf";
  const auto source = csgSource("point_data");
  csgWrite(input, source);
  const auto config =
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}};
  auto fixture = MapFixture{};
  auto& map = fixture.load(input, config);
  const auto inputs = csgBrushes(map);
  auto first = std::unique_ptr<BrushNode>{
    static_cast<BrushNode*>(inputs[0]->clone(map.worldBounds()))};
  auto last = std::unique_ptr<BrushNode>{
    static_cast<BrushNode*>(inputs[1]->clone(map.worldBounds()))};
  auto brush = last->brush();
  REQUIRE(
    brush.transform(vm::bbox3d{8192}, vm::translation_matrix(vm::vec3d{4096, 0, 0}), true)
      .is_success());
  last->setBrush(std::move(brush));
  auto firstOrigins = std::vector<std::vector<size_t>>{};
  auto lastOrigins = std::vector<std::vector<size_t>>{};
  for (const auto& face : inputs[0]->brush().faces())
  {
    firstOrigins.push_back({face.lineNumber()});
  }
  for (const auto& face : inputs[1]->brush().faces())
  {
    lastOrigins.push_back({face.lineNumber()});
  }
  const auto binding = first->lineNumber();
  const auto sideBinding = first->brush().face(0).lineNumber();
  REQUIRE_THROWS_AS(
    map.vmfScene()->registerCsgReplacements(
      inputs,
      {{inputs[0], first.get(), firstOrigins}, {inputs[1], last.get(), lastOrigins}},
      map.worldBounds()),
    std::invalid_argument);
  CHECK(first->lineNumber() == binding);
  CHECK(first->brush().face(0).lineNumber() == sideBinding);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  selectNodes(map, {inputs.begin(), inputs.end()});
  REQUIRE(csgConvexMerge(map));
  const auto actual = map.vmfScene()->serialize(map.worldNode());
  auto controlFixture = MapFixture{};
  auto& control = controlFixture.load(input, config);
  const auto controlInputs = csgBrushes(control);
  selectNodes(control, {controlInputs.begin(), controlInputs.end()});
  REQUIRE(csgConvexMerge(control));
  CHECK(actual == control.vmfScene()->serialize(control.worldNode()));
}

TEST_CASE(
  "Vmf CSG generated shells remain editable mergeable and disposable", "[vmf][csg]")
{
  const auto cache =
    GENERATE(std::string{}, std::string{"point_data"}, std::string{"vertices_plus"});
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "generations.vmf";
  const auto source = csgSource(cache);
  csgWrite(input, source);
  auto fixture = MapFixture{};
  auto& map = fixture.load(
    input, {.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  const auto original = csgBrushes(map).front();
  const auto bounds = original->brush().bounds();
  map.grid().setSize(3);
  selectNodes(map, {original});
  REQUIRE(csgHollow(map));
  const auto shell = map.vmfScene()->serialize(map.worldNode());
  REQUIRE(map.selection().brushes.size() == 6);
  REQUIRE(csgConvexMerge(map));
  REQUIRE(map.selection().brushes.size() == 1);
  CHECK(map.selection().brushes.front()->brush().bounds() == bounds);
  const auto merged = map.vmfScene()->serialize(map.worldNode());
  checkCsgSides(merged, cache, 12);
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == shell);
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  map.redoCommand();
  map.redoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == merged);
  map.commandProcessor().clear();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == merged);
  REQUIRE(translateSelection(map, {4, 2, 1}));
}

TEST_CASE(
  "Vmf CSG preserves distinct target and cutter lighting or refuses ambiguous merge",
  "[vmf][csg]")
{
  auto source = csgSource("point_data");
  auto position = source.find("solid { id 30");
  REQUIRE(position != std::string::npos);
  while ((position = source.find("lightmapscale 24", position)) != std::string::npos)
  {
    source.replace(position, std::string{"lightmapscale 24"}.size(), "lightmapscale 32");
    position += 16;
  }
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "lighting.vmf";
  csgWrite(input, source);
  auto fixture = MapFixture{};
  auto& map = fixture.load(
    input, {.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  const auto brushes = csgBrushes(map);
  selectNodes(map, {brushes.begin(), brushes.end()});
  const auto count = map.modificationCount();
  const auto history = map.undoCommandName();
  CHECK_FALSE(csgConvexMerge(map));
  CHECK(map.modificationCount() == count);
  CHECK(map.undoCommandName() == history);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  deselectAll(map);
  selectNodes(map, {brushes.front()});
  REQUIRE(csgSubtract(map));
  const auto saved = map.vmfScene()->serialize(map.worldNode());
  const auto document = VmfDocument::parse(saved);
  size_t target = 0;
  size_t cutter = 0;
  for (const auto& entry : document.entries())
  {
    if (document.tokenContents(entry.key) == "lightmapscale")
    {
      const auto value = document.tokenContents(*entry.value);
      CHECK((value == "24" || value == "32"));
      target += value == "32";
      cutter += value == "24";
    }
  }
  CHECK(target == 5);
  CHECK(cutter == 1);
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
}

TEST_CASE("Vmf CSG uses live lightmap scales rather than original metadata", "[vmf][csg]")
{
  const auto converged = GENERATE(false, true);
  auto source = csgSource("point_data");
  auto env = fs::TestEnvironment{};
  const auto path = env.dir() / "live-lightmap.vmf";
  csgWrite(path, source);
  auto fixture = MapFixture{};
  auto& map = fixture.load(
    path, {.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  const auto inputs = csgBrushes(map);
  REQUIRE(inputs.size() >= 2);
  for (size_t i = 0; i < inputs.size(); ++i)
  {
    auto brush = inputs[i]->brush();
    for (auto& face : brush.faces())
      face.setSourceLightmapScale(converged || i == 0 ? 64 : 8);
    inputs[i]->setBrush(std::move(brush));
  }
  selectNodes(map, {inputs.begin(), inputs.end()});
  const auto before = map.vmfScene()->serialize(map.worldNode());
  const auto count = map.modificationCount();
  if (!converged)
  {
    CHECK_FALSE(csgConvexMerge(map));
    CHECK(map.modificationCount() == count);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == before);
  }
  else
  {
    REQUIRE(csgConvexMerge(map));
    REQUIRE(csgBrushes(map).size() == 1);
    for (const auto& face : csgBrushes(map).front()->brush().faces())
      CHECK(face.sourceLightmapScale() == 64);
    const auto saved = map.vmfScene()->serialize(map.worldNode());
    const auto document = VmfDocument::parse(saved);
    for (const auto& entry : document.entries())
      if (document.tokenContents(entry.key) == "lightmapscale")
        CHECK(document.tokenContents(*entry.value) == "64");
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == before);
    map.redoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == saved);
  }
}

TEST_CASE("Vmf CSG resolves attributed missing lightmap projections", "[vmf][csg]")
{
  auto env = fs::TestEnvironment{};
  const auto path = env.dir() / "projection.vmf";
  csgWrite(path, csgSource("point_data"));
  auto fixture = MapFixture{};
  auto& map = fixture.load(
    path, {.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  auto* input = csgBrushes(map).front();
  auto brush = input->brush();
  for (auto& face : brush.faces())
    face.setSourceLightmapScale(64);
  input->setBrush(std::move(brush));
  auto output =
    std::unique_ptr<BrushNode>{static_cast<BrushNode*>(input->clone(map.worldBounds()))};
  auto projected = output->brush();
  auto origins = std::vector<std::vector<size_t>>{};
  for (auto& face : projected.faces())
  {
    origins.push_back({face.lineNumber()});
    face.setSourceLightmapScale(std::nullopt);
  }
  output->setBrush(std::move(projected));
  REQUIRE_NOTHROW(map.vmfScene()->registerCsgReplacements(
    {input}, {{input, output.get(), origins}}, map.worldBounds()));
  for (const auto& face : output->brush().faces())
    CHECK(face.sourceLightmapScale() == 64);
}

TEST_CASE(
  "Vmf CSG new hull facets keep source materials and default lighting", "[vmf][csg]")
{
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "bridge.vmf";
  csgWrite(input, csgSource("vertices_plus"));
  auto fixture = MapFixture{};
  auto& map = fixture.load(
    input, {.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  const auto inputs = csgBrushes(map);
  selectNodes(map, {inputs.back()});
  REQUIRE(translateSelection(map, {0, 32, 16}));
  const auto before = map.vmfScene()->serialize(map.worldNode());
  deselectAll(map);
  selectNodes(map, {inputs.begin(), inputs.end()});
  map.setCurrentMaterialName("synthetic/new_bridge");
  REQUIRE(csgConvexMerge(map));
  REQUIRE(csgBrushes(map).size() == 1);
  const auto saved = map.vmfScene()->serialize(map.worldNode());
  CHECK(csgBrushes(map).front()->brush().faceCount() > 6);
  for (const auto& face : csgBrushes(map).front()->brush().faces())
  {
    CHECK(face.materialName() == "synthetic/csg");
  }
  CHECK(saved.find("\"lightmapscale\" \"16\"") != std::string::npos);
  CHECK(
    std::ranges::any_of(csgBrushes(map).front()->brush().faces(), [](const auto& face) {
      return face.sourceLightmapScale() == 16;
    }));
  CHECK(saved.find("\"smoothing_groups\" \"0\"") != std::string::npos);
  const auto output = env.dir() / "bridge-saved.vmf";
  REQUIRE(map.saveAs(output).is_success());
  auto reopened = MapFixture{};
  auto& loaded = reopened.load(
    output, {.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  selectNodes(loaded, {csgBrushes(loaded).front()});
  REQUIRE(translateSelection(loaded, {1, 0, 0}));
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == before);
  map.redoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == saved);
}

TEST_CASE(
  "Vmf CSG rotated distant geometry keeps literal input-side provenance", "[vmf][csg]")
{
  const auto angle = GENERATE(0.123, 17.123, 71.234, 137.345);
  const auto cache = GENERATE(std::string{"point_data"}, std::string{"vertices_plus"});
  CAPTURE(angle, cache);
  auto source = csgSource(cache);
  size_t position = 0;
  for (size_t i = 0; i < 6; ++i)
  {
    position = source.find("lightmapscale 24", position);
    REQUIRE(position != std::string::npos);
    const auto replacement = "lightmapscale " + std::to_string(24 + 8 * i);
    source.replace(position, std::string{"lightmapscale 24"}.size(), replacement);
    position += replacement.size();
  }
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "distant.vmf";
  csgWrite(input, source);
  auto fixture = MapFixture{};
  auto& map = fixture.load(
    input,
    {.mapFormat = MapFormat::SourceVMF,
     .worldBounds = vm::bbox3d{VmfScene::PreviewWorldExtent}});
  auto* node = csgBrushes(map).front();
  selectNodes(map, {node});
  REQUIRE(translateSelection(map, {120000, 100000, 90000}));
  REQUIRE(rotateSelection(
    map,
    node->brush().bounds().center(),
    vm::normalize(vm::vec3d{0.123, 0.456, 0.789}),
    vm::to_radians(angle)));
  auto inner = node->brush();
  REQUIRE(inner.expand(map.worldBounds(), -1, true).is_success());
  auto bindings = std::set<size_t>{};
  for (const auto& face : node->brush().faces())
  {
    bindings.insert(face.lineNumber());
  }
  for (const auto& piece : node->brush().subtract(
         MapFormat::SourceVMF, map.worldBounds(), "synthetic/default", inner))
  {
    REQUIRE(piece.is_success());
    for (const auto& face : piece.value().faces())
    {
      CHECK(bindings.contains(face.lineNumber()));
    }
  }
  map.grid().setSize(0);
  const auto before = map.vmfScene()->serialize(map.worldNode());
  REQUIRE(csgHollow(map));
  const auto saved = map.vmfScene()->serialize(map.worldNode());
  const auto document = VmfDocument::parse(saved);
  auto counts = std::map<std::string, size_t>{};
  for (const auto& entry : document.entries())
  {
    if (document.tokenContents(entry.key) == "lightmapscale")
    {
      ++counts[std::string{document.tokenContents(*entry.value)}];
    }
  }
  CHECK(counts.size() == 6);
  for (size_t i = 0; i < 6; ++i)
  {
    CHECK(counts[std::to_string(24 + 8 * i)] == (i == 0 ? 12u : 6u));
  }
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == before);
  map.redoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == saved);
}

TEST_CASE(
  "Vmf CSG freshly drawn native primitives retain later history and saving", "[vmf][csg]")
{
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "fresh.vmf";
  csgWrite(input, "world { id 1 classname worldspawn }\n");
  auto fixture = MapFixture{};
  auto& map = fixture.load(
    input, {.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  map.setCurrentMaterialName("synthetic/fresh_csg");
  for (const auto x : {0.0, 32.0})
  {
    const auto vertices = vm::bbox3d{{x, 0, 0}, {x + 64, 64, 64}}.vertices();
    REQUIRE(createBrush(map, {vertices.begin(), vertices.end()}));
  }
  const auto inputs = csgBrushes(map);
  REQUIRE(inputs.size() == 2);
  deselectAll(map);
  selectNodes(map, {inputs.begin(), inputs.end()});
  const auto before = map.vmfScene()->serialize(map.worldNode());
  REQUIRE(csgConvexMerge(map));
  CHECK(csgBrushes(map).size() == 1);
  const auto saved = map.vmfScene()->serialize(map.worldNode());
  auto* output = csgBrushes(map).front();
  {
    auto transaction = Transaction{map, "Inspect CSG terrain refusal"};
    deselectAll(map);
    selectBrushFaces(map, {BrushFaceHandle{*output, 0}});
    REQUIRE(transaction.commit());
  }
  CHECK_FALSE(canCreateSourceDisplacement(map, 2));
  map.undoCommand(); // Independent inspection selection, not CSG.
  CHECK(map.vmfScene()->serialize(map.worldNode()) == saved);
  map.undoCommand(); // CSG restores both original drawn members.
  CHECK(map.vmfScene()->serialize(map.worldNode()) == before);
  for (const auto* inputNode : inputs)
    CHECK(map.vmfScene()->displacementCreationTargetBinding(*inputNode, 0));
  // The const observations must not replace the retained CSG redo command.
  map.redoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == saved);
  REQUIRE(map.saveAs(env.dir() / "fresh-merged.vmf").is_success());
}

// Private input is read-only, never a public fixture. Explicit opt-in retains
// actual CSG geometry for the separately owned installed-compiler qualification.
TEST_CASE("Vmf CSG installed ordinary save reopen scenario", "[.][vmf][installed][csg]")
{
  const auto* input = std::getenv("SOURCEBROOM_CSG_INPUT");
  const auto* output = std::getenv("SOURCEBROOM_CSG_OUTPUT");
  REQUIRE(input);
  REQUIRE(output);
  std::error_code error;
  REQUIRE_FALSE(std::filesystem::equivalent(input, output, error));
  const auto original = csgRead(input);
  auto env = fs::TestEnvironment{};
  const auto owned = env.dir() / "native-input.vmf";
  csgWrite(owned, original);
  const auto config = MapFixtureConfig{
    .mapFormat = MapFormat::SourceVMF,
    .worldBounds = vm::bbox3d{VmfScene::PreviewWorldExtent}};
  auto fixture = MapFixture{std::make_unique<CsgErrorLogger>()};
  auto& map = fixture.load(owned, config);
  map.grid().setSize(0);
  const auto inputs = csgBrushes(map);
  size_t changed = 0;
  size_t guarded = 0;
  size_t ineligible = 0;
  for (auto* node : inputs)
  {
    bool terrain = false;
    for (const auto& face : node->brush().faces())
    {
      terrain |= bool(face.sourceDisplacement());
    }
    if (terrain)
    {
      ++guarded;
      continue;
    }
    auto inner = node->brush();
    if (!inner.expand(map.worldBounds(), -1, true).is_success())
    {
      ++ineligible;
      continue;
    }
    CAPTURE(changed, node->lineNumber(), map.vmfScene()->nativeId(*node));
    REQUIRE_NOTHROW(map.vmfScene()->validateCsgInputs({node}, map.worldBounds()));
    deselectAll(map);
    selectNodes(map, {node});
    const auto before = map.vmfScene()->serialize(map.worldNode());
    REQUIRE(csgHollow(map));
    const auto hollow = map.vmfScene()->serialize(map.worldNode());
    REQUIRE(hollow != before);
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == before);
    map.redoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == hollow);
    REQUIRE(csgConvexMerge(map));
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == hollow);
    ++changed;
    if (changed == 8)
    {
      break;
    }
  }
  REQUIRE(changed == 8);
  const auto saved = map.vmfScene()->serialize(map.worldNode());
  REQUIRE(map.saveAs(output).is_success());
  CHECK(csgRead(output) == saved);
  auto reopened = MapFixture{};
  auto& loaded = reopened.load(output, config);
  CHECK(csgBrushes(loaded).size() == csgBrushes(map).size());
  CHECK(loaded.vmfScene()->serialize(loaded.worldNode()) == saved);
  CHECK(csgRead(input) == original);
  std::cout << "CSG SCENARIO changed=" << changed << " terrain-guarded=" << guarded
            << " geometry-ineligible=" << ineligible << " before=" << inputs.size()
            << " after=" << csgBrushes(loaded).size() << std::endl;
}
} // namespace tb::mdl

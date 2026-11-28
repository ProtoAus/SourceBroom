/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "SourceDisplacementFixture.h"
#include "fs/TestEnvironment.h"
#include "mdl/BrushFace.h"
#include "mdl/BrushFaceHandle.h"
#include "mdl/BrushNode.h"
#include "mdl/CommandProcessor.h"
#include "mdl/LayerNode.h"
#include "mdl/Map.h"
#include "mdl/MapFixture.h"
#include "mdl/MapFormat.h"
#include "mdl/Map_Brushes.h"
#include "mdl/Map_Geometry.h"
#include "mdl/Map_Nodes.h"
#include "mdl/Map_Selection.h"
#include "mdl/SourceDisplacement.h"
#include "mdl/VmfScene.h"
#include "mdl/WorldNode.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

namespace tb::mdl
{
namespace
{
std::string ownershipFixture(
  const int schema = 0, std::string mesh = test::displacementBlock())
{
  const auto planes = std::array<std::string, 6>{
    "(0 0 64) (0 64 64) (64 64 64)",
    "(0 0 0) (64 0 0) (64 64 0)",
    "(0 0 0) (0 64 0) (0 64 64)",
    "(64 0 0) (64 0 64) (64 64 64)",
    "(0 0 0) (0 0 64) (64 0 64)",
    "(0 64 0) (64 64 0) (64 64 64)"};
  auto bytes = std::string{
    "versioninfo { formatversion 100 }\nworld { id 1 classname worldspawn\nsolid { id "
    "2\n"};
  for (size_t i = 0; i < planes.size(); ++i)
  {
    bytes += "side { id " + std::to_string(i + 3) + " plane \"" + planes[i]
      + "\" material \"TOOLS/TOOLSNODRAW\" uaxis \"[1 0 0 0] 0.25\" vaxis \"[0 -1 0 0] 0.25\" rotation 0 lightmapscale 16 smoothing_groups 0\n";
    if (i == 0)
    {
      bytes += mesh;
      if (schema == 1)
      {
        bytes +=
          "point_data { numpts 4 point \"0 0 0 64\" point \"1 0 64 64\" point \"2 64 64 "
          "64\" point \"3 64 0 64\" }\n";
      }
      else if (schema == 2)
      {
        bytes +=
          "vertices_plus { v \"0 0 64\" v \"0 64 64\" v \"64 64 64\" v \"64 0 64\" }\n";
      }
    }
    bytes += "}\n";
  }
  return bytes + "editor { color \"17 23 42\" }\n}\n}\nentity { id 50 classname info_target targetname untouched origin \"512 512 512\" }\n// untouched tail\ncameras { activecamera -1 }\n";
}
void writeOwnershipFile(const std::filesystem::path& path, const std::string& bytes)
{
  auto stream = std::ofstream{path, std::ios::binary};
  REQUIRE(stream);
  stream.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
  REQUIRE(stream.good());
}
std::string readOwnershipFile(const std::filesystem::path& path)
{
  auto stream = std::ifstream{path, std::ios::binary};
  REQUIRE(stream);
  return {std::istreambuf_iterator<char>{stream}, {}};
}
BrushNode& ownershipBrush(WorldNode& world)
{
  auto* node = dynamic_cast<BrushNode*>(world.defaultLayer()->children().front());
  REQUIRE(node);
  return *node;
}
const SourceDisplacement& ownershipMesh(const BrushNode& node)
{
  for (const auto& face : node.brush().faces())
  {
    if (face.sourceDisplacement())
    {
      return *face.sourceDisplacement();
    }
  }
  FAIL("missing displacement");
  throw std::logic_error{"missing displacement"};
}
} // namespace

TEST_CASE("Vmf displacement ownership duplicate delete and native history", "[vmf]")
{
  const auto schema = GENERATE(0, 1, 2);
  const auto authored = GENERATE(false, true);
  CAPTURE(schema, authored);
  const auto bytes = ownershipFixture(schema);
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "original.vmf";
  const auto output = env.dir() / "copy.vmf";
  writeOwnershipFile(input, bytes);
  const auto config =
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}};
  auto fixture = MapFixture{};
  auto& map = fixture.load(input, config);
  auto& original = ownershipBrush(map.worldNode());
  const auto originalId = map.vmfScene()->nativeId(original);
  selectNodes(map, {&original});
  if (authored)
  {
    const auto face = original.brush().findFace(vm::vec3d{0, 0, 1});
    REQUIRE(face);
    selectBrushFaces(map, {BrushFaceHandle{original, *face}});
    REQUIRE(initializeSourceDisplacementOffsets(map));
    REQUIRE(setSourceDisplacementOffset(map, 2, 2, {1, 2, 3}));
    REQUIRE(setSourceDisplacementAlpha(map, 2, 2, 17.5));
    REQUIRE(setSourceDisplacementDistance(map, 2, 2, 24));
    deselectAll(map);
    selectNodes(map, {&original});
  }
  const auto before = map.vmfScene()->serialize(map.worldNode());
  const auto originalMesh = ownershipMesh(original);
  const auto count = map.modificationCount();

  SECTION("whole brush clone remains independently editable and deletable")
  {
    CHECK_NOTHROW(map.vmfScene()->validateDuplication({&original}));
    duplicateSelectedNodes(map);
    REQUIRE(map.modificationCount() == count + 1);
    REQUIRE(map.selection().brushes.size() == 1);
    auto* clone = map.selection().brushes.front();
    REQUIRE(clone != &original);
    const auto cloneId = map.vmfScene()->nativeId(*clone);
    REQUIRE(cloneId != originalId);
    CHECK(ownershipMesh(*clone) == originalMesh);
    const auto duplicated = map.vmfScene()->serialize(map.worldNode());
    CHECK(duplicated.find("// untouched tail") != std::string::npos);
    CHECK(
      duplicated.find("// untouched spellings and spacing are intentional")
      != std::string::npos);
    CHECK(duplicated.find("17 23 42") != std::string::npos);
    REQUIRE(map.saveAs(output).is_success());
    CHECK(readOwnershipFile(input) == bytes);
    auto reopenedFixture = MapFixture{};
    auto& reopened = reopenedFixture.load(output, config);
    CHECK(reopened.vmfScene()->serialize(reopened.worldNode()) == duplicated);
    auto meshes = size_t{0};
    for (auto* node : reopened.worldNode().defaultLayer()->children())
    {
      if (const auto* brush = dynamic_cast<const BrushNode*>(node))
      {
        ++meshes;
        CHECK(ownershipMesh(*brush).positions() == originalMesh.positions());
        CHECK(ownershipMesh(*brush).alphas() == originalMesh.alphas());
        CHECK(ownershipMesh(*brush).offsets() == originalMesh.offsets());
      }
    }
    REQUIRE(meshes == 2);
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == before);
    map.redoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == duplicated);
    CHECK(map.vmfScene()->nativeId(*clone) == cloneId);
    REQUIRE(translateSelection(map, {96, 8, 4}));
    CHECK(
      ownershipMesh(*clone).positions()[12]
      == originalMesh.positions()[12] + vm::vec3d{96, 8, 4});
    CHECK(ownershipMesh(original) == originalMesh);
    const auto moved = map.vmfScene()->serialize(map.worldNode());
    CHECK(moved != duplicated);
    REQUIRE(map.saveAs(output).is_success());
    auto movedFixture = MapFixture{};
    auto& movedMap = movedFixture.load(output, config);
    CHECK(movedMap.vmfScene()->serialize(movedMap.worldNode()) == moved);
    const auto cloneFace = clone->brush().findFace(vm::vec3d{0, 0, 1});
    REQUIRE(cloneFace);
    deselectAll(map);
    selectBrushFaces(map, {BrushFaceHandle{*clone, *cloneFace}});
    if (ownershipMesh(*clone).canInitializeOffsets())
    {
      REQUIRE(initializeSourceDisplacementOffsets(map));
    }
    REQUIRE(setSourceDisplacementOffset(map, 2, 2, {-2, 3, 4}));
    REQUIRE(setSourceDisplacementAlpha(map, 2, 2, 99.25));
    REQUIRE(setSourceDisplacementDistance(map, 2, 2, 31.25));
    CHECK(ownershipMesh(original) == originalMesh);
    const auto mutated = map.vmfScene()->serialize(map.worldNode());
    REQUIRE(mutated != moved);
    REQUIRE(map.saveAs(output).is_success());
    auto mutatedFixture = MapFixture{};
    auto& mutatedMap = mutatedFixture.load(output, config);
    CHECK(mutatedMap.vmfScene()->serialize(mutatedMap.worldNode()) == mutated);
    auto foundMutated = false;
    for (const auto* node : mutatedMap.worldNode().defaultLayer()->children())
    {
      if (
        const auto* brush = dynamic_cast<const BrushNode*>(node);
        brush && mutatedMap.vmfScene()->nativeId(*brush) == cloneId)
      {
        foundMutated = true;
        CHECK(ownershipMesh(*brush).alpha(2, 2) == 99.25);
        CHECK(ownershipMesh(*brush).offset(2, 2) == vm::vec3d{-2, 3, 4});
        CHECK(ownershipMesh(*brush).distance(2, 2) == 31.25);
      }
    }
    REQUIRE(foundMutated);
    removeNodes(map, {clone});
    CHECK(map.vmfScene()->serialize(map.worldNode()) == before);
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == mutated);
    CHECK(map.vmfScene()->nativeId(*clone) == cloneId);
    map.redoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == before);
  }
  SECTION("loaded whole brush deletion saves and reverses exactly")
  {
    CHECK_NOTHROW(map.vmfScene()->validateRemoval({&original}));
    removeNodes(map, {&original});
    REQUIRE(map.modificationCount() == count + 1);
    const auto removed = map.vmfScene()->serialize(map.worldNode());
    CHECK(removed.find("dispinfo") == std::string::npos);
    CHECK(removed.find("targetname untouched") != std::string::npos);
    REQUIRE(map.saveAs(output).is_success());
    auto reopenedFixture = MapFixture{};
    auto& reopened = reopenedFixture.load(output, config);
    CHECK(reopened.vmfScene()->serialize(reopened.worldNode()) == removed);
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == before);
    CHECK(map.vmfScene()->nativeId(original) == originalId);
    CHECK(ownershipMesh(original) == originalMesh);
    map.redoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == removed);
    map.commandProcessor().clear();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == removed);
    CHECK(readOwnershipFile(input) == bytes);
  }
}

TEST_CASE("Vmf displacement ownership refuses opaque nested rows atomically", "[vmf]")
{
  const auto fault = GENERATE(0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10);
  auto mesh = test::displacementBlock();
  switch (fault)
  {
  case 0:
    mesh.insert(mesh.size() - 2, "extension { sides 3 }\n");
    break;
  case 1:
    mesh.insert(mesh.find("triangle_tags {") + 15, "\nunknown { sides 3 }\n");
    break;
  case 2:
    mesh.insert(mesh.find("allowed_verts {") + 15, "\nother \"3\"\n");
    break;
  case 3:
    mesh.insert(mesh.size() - 2, "offset_normals { extension { sides 3 } }\n");
    break;
  case 4:
    mesh.insert(mesh.size() - 2, "flags { sides 3 }\n");
    break;
  case 5:
    mesh.insert(mesh.size() - 2, "triangle_tags { row0 \"0 0 0 0 0 0 0 0\" }\n");
    break;
  case 6:
    mesh.replace(mesh.find("0 0 0 0 0 0 0 0"), 15, "0 0 0.5 0 0 0 0 0");
    break;
  case 7:
    mesh.replace(mesh.find("-1 -1"), 5, "sides 3");
    break;
  case 8:
    mesh.insert(mesh.size() - 2, "ALPHAS { row0 \"0 0 0 0 0\" }\n");
    break;
  case 9:
    mesh.insert(mesh.size() - 2, "flags \"1\" flags \"2\"\n");
    break;
  case 10:
    mesh.insert(mesh.find("triangle_tags {") + 15, "row4 \"0 0 0 0 0 0 0 0\"\n");
    break;
  }
  CAPTURE(fault);
  const auto bytes = ownershipFixture(0, mesh);
  auto scene = VmfScene::read(bytes, vm::bbox3d{4096});
  auto& node = ownershipBrush(scene.world());
  CHECK_THROWS_AS(scene.validateDuplication({&node}), std::invalid_argument);
  CHECK_THROWS_AS(scene.validateRemoval({&node}), std::invalid_argument);
  CHECK(scene.serialize(scene.world()) == bytes);
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "protected.vmf";
  writeOwnershipFile(input, bytes);
  auto fixture = MapFixture{};
  auto& map = fixture.load(
    input,
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  auto& protectedNode = ownershipBrush(map.worldNode());
  selectNodes(map, {&protectedNode});
  const auto count = map.modificationCount();
  const auto selection = map.selection().nodes;
  const auto brush = protectedNode.brush();
  duplicateSelectedNodes(map);
  removeNodes(map, {&protectedNode});
  CHECK(map.modificationCount() == count);
  CHECK(map.selection().nodes == selection);
  CHECK(protectedNode.brush() == brush);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == bytes);
  CHECK(readOwnershipFile(input) == bytes);
}

TEST_CASE("Vmf displacement ownership retained vertex budget is batch atomic", "[vmf]")
{
  const auto bounds = vm::bbox3d{4096};
  const auto bytes =
    ownershipFixture(0, "dispinfo { power 6 startposition \"[0 0 64]\" }\n");
  auto scene = VmfScene::read(bytes, bounds);
  auto& original = ownershipBrush(scene.world());
  auto clones = std::vector<std::unique_ptr<Node>>{};
  auto first = std::vector<Node*>{};
  auto second = std::vector<Node*>{};
  for (size_t i = 0; i < 248; ++i)
  {
    clones.emplace_back(original.cloneRecursively(bounds));
    (i < 124 ? first : second).push_back(clones.back().get());
  }
  auto* parent = scene.world().defaultLayer();
  // Individually valid lanes exceed 1,048,576 samples together, including the
  // immutable loaded owner. No partially rebound node or consumed identity.
  REQUIRE_NOTHROW(scene.validateAdditions(*parent, first, true));
  REQUIRE_NOTHROW(scene.validateAdditions(*parent, second, true));
  CHECK_THROWS_AS(
    scene.registerAdditionBatch({{parent, first}, {parent, second}}, true),
    std::invalid_argument);
  for (const auto& clone : clones)
  {
    CHECK(clone->lineNumber() == original.lineNumber());
  }
  CHECK(scene.serialize(scene.world()) == bytes);
  scene.registerAdditionBatch({{parent, {clones.front().get()}}}, true);
  auto* admitted = clones.front().release();
  parent->addChild(admitted);
  CHECK(scene.nativeId(*admitted) == "51");
  CHECK_NOTHROW(scene.serialize(scene.world()));
}

TEST_CASE("Vmf displacement ownership full width branch vertex masks", "[vmf]")
{
  const auto format = GENERATE(0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12);
  const auto rows = std::array<std::string, 13>{
    "10 \"-1 -1 -1 -1 -1 -1 -1 -1 -1 -1\"",
    "5 \"18446744073709551615 18446744073709551615 18446744073709551615 "
    "18446744073709551615 8589934591\"",
    "10 \"4294967295 2147483648 -2147483648 +1 0 0 0 0 0 0\"",
    "5 \"-9223372036854775808 -1 +18446744073709551615 0 1\"",
    "5 \"18446744073709551616 0 0 0 0\"",
    "5 \"-9223372036854775809 0 0 0 0\"",
    "10 \"4294967296 0 0 0 0 0 0 0 0 0\"",
    "10 \"-2147483649 0 0 0 0 0 0 0 0 0\"",
    "5 \"1 2 3 4\"",
    "5 \"1 2 3 4 5 6\"",
    "7 \"1 2 3 4 5 6 7\"",
    "5 \"1 2 3e0 4 5\"",
    "5 \"1 2 3 4 5.0\""};
  CAPTURE(format);
  auto mesh = test::displacementBlock();
  const auto originalRow = std::string{"10 \"-1 -1 -1 -1 -1 -1 -1 -1 -1 -1\""};
  mesh.replace(mesh.find(originalRow), originalRow.size(), rows[format]);
  const auto bytes = ownershipFixture(0, mesh);
  const auto bounds = vm::bbox3d{4096};
  auto scene = VmfScene::read(bytes, bounds);
  auto& node = ownershipBrush(scene.world());
  if (format < 4)
  {
    REQUIRE_NOTHROW(scene.validateDuplication({&node}));
    REQUIRE_NOTHROW(scene.validateRemoval({&node}));
    auto clone = std::unique_ptr<Node>{node.cloneRecursively(bounds)};
    auto* parent = scene.world().defaultLayer();
    scene.registerAdditions({clone.get()}, true, parent);
    parent->addChild(clone.release());
    const auto saved = scene.serialize(scene.world());
    const auto first = saved.find(rows[format]);
    REQUIRE(first != std::string::npos);
    CHECK(saved.find(rows[format], first + rows[format].size()) != std::string::npos);
    auto reopened = VmfScene::read(saved, bounds);
    CHECK(reopened.serialize(reopened.world()) == saved);
  }
  else
  {
    CHECK_THROWS_AS(scene.validateDuplication({&node}), std::invalid_argument);
    CHECK_THROWS_AS(scene.validateRemoval({&node}), std::invalid_argument);
    CHECK(scene.serialize(scene.world()) == bytes);
  }
}

// Opt-in local map qualification only: no private coordinates or VMF bytes are
// fixtures. One retained edit history covers every projected terrain owner.
TEST_CASE(
  "Vmf installed displacement ownership save reopen history",
  "[.][vmf][installed][terrain]")
{
  const auto* input = std::getenv("SOURCEBROOM_WORKFLOW_INPUT");
  const auto* output = std::getenv("SOURCEBROOM_TERRAIN_OUTPUT");
  REQUIRE(input);
  const auto bytes = readOwnershipFile(input);
  auto env = fs::TestEnvironment{};
  const auto owned = env.dir() / "input.vmf";
  const auto duplicatedPath = env.dir() / "duplicates.vmf";
  const auto deletedPath = env.dir() / "deleted.vmf";
  writeOwnershipFile(owned, bytes);
  const auto config = MapFixtureConfig{
    .mapFormat = MapFormat::SourceVMF,
    .worldBounds = vm::bbox3d{VmfScene::PreviewWorldExtent}};
  auto fixture = MapFixture{};
  auto& map = fixture.load(owned, config);
  auto terrains = std::vector<BrushNode*>{};
  const auto collect = [&](auto&& self, Node& node) -> void {
    if (
      auto* brush = dynamic_cast<BrushNode*>(&node);
      brush && std::ranges::any_of(brush->brush().faces(), [](const auto& face) {
        return bool(face.sourceDisplacement());
      }))
    {
      terrains.push_back(brush);
    }
    for (auto* child : node.children())
    {
      self(self, *child);
    }
  };
  collect(collect, map.worldNode());
  REQUIRE_FALSE(terrains.empty());
  REQUIRE(bool(map.vmfScene()->serialize(map.worldNode()) == bytes));
  const auto baselineCount = map.modificationCount();
  auto copies = std::map<std::string, SourceDisplacement>{};
  for (auto* node : terrains)
  {
    const auto id = map.vmfScene()->nativeId(*node);
    CAPTURE(id);
    REQUIRE(node->parent() == map.worldNode().defaultLayer());
    const auto before = ownershipMesh(*node);
    deselectAll(map);
    selectNodes(map, {node});
    const auto count = map.modificationCount();
    REQUIRE_NOTHROW(map.vmfScene()->validateDuplication({node}));
    duplicateSelectedNodes(map);
    REQUIRE(map.modificationCount() == count + 1);
    REQUIRE(map.selection().brushes.size() == 1);
    auto* clone = map.selection().brushes.front();
    REQUIRE(clone != node);
    CHECK(ownershipMesh(*clone) == before);
    REQUIRE(translateSelection(map, {16, 8, 4}));
    CHECK(ownershipMesh(*node) == before);
    CHECK(
      vm::is_equal(
        ownershipMesh(*clone).positions()[0],
        before.positions()[0] + vm::vec3d{16, 8, 4},
        0.000001));
    copies.emplace(map.vmfScene()->nativeId(*clone), ownershipMesh(*clone));
    std::cout << "TERRAIN copy/move native " << id << " vertices "
              << before.positions().size() << std::endl;
  }
  const auto duplicated = map.vmfScene()->serialize(map.worldNode());
  REQUIRE(map.saveAs(duplicatedPath).is_success());
  {
    auto reopenedFixture = MapFixture{};
    auto& reopened = reopenedFixture.load(duplicatedPath, config);
    CHECK(bool(reopened.vmfScene()->serialize(reopened.worldNode()) == duplicated));
    auto found = size_t{0};
    for (auto* node : reopened.worldNode().defaultLayer()->children())
    {
      if (const auto* brush = dynamic_cast<const BrushNode*>(node))
      {
        const auto id = reopened.vmfScene()->nativeId(*brush);
        if (const auto expected = copies.find(id); expected != copies.end())
        {
          ++found;
          const auto& mesh = ownershipMesh(*brush);
          REQUIRE(mesh.positions().size() == expected->second.positions().size());
          for (size_t i = 0; i < mesh.positions().size(); ++i)
          {
            CHECK(
              vm::is_equal(
                mesh.positions()[i], expected->second.positions()[i], 0.00001));
          }
          CHECK(mesh.alphas() == expected->second.alphas());
          CHECK(mesh.offsets() == expected->second.offsets());
        }
      }
    }
    CHECK(found == copies.size());
  }
  if (output)
  {
    REQUIRE(std::filesystem::path{output}.is_absolute());
    REQUIRE_FALSE(std::filesystem::exists(output));
    REQUIRE(map.saveAs(output).is_success());
  }
  auto removal = std::vector<Node*>{terrains.begin(), terrains.end()};
  const auto count = map.modificationCount();
  removeNodes(map, removal);
  REQUIRE(map.modificationCount() == count + 1);
  const auto deleted = map.vmfScene()->serialize(map.worldNode());
  REQUIRE(bool(deleted != duplicated));
  REQUIRE(map.saveAs(deletedPath).is_success());
  {
    auto reopenedFixture = MapFixture{};
    auto& reopened = reopenedFixture.load(deletedPath, config);
    CHECK(bool(reopened.vmfScene()->serialize(reopened.worldNode()) == deleted));
  }
  map.undoCommand();
  REQUIRE(bool(map.vmfScene()->serialize(map.worldNode()) == duplicated));
  map.redoCommand();
  REQUIRE(bool(map.vmfScene()->serialize(map.worldNode()) == deleted));
  map.undoCommand();
  // Selection changes are undoable too, but do not advance modificationCount.
  // Record the exact real undo span instead of assuming two commands per brush.
  auto steps = size_t{0};
  while (map.modificationCount() != baselineCount)
  {
    REQUIRE(map.canUndoCommand());
    REQUIRE(steps++ < 1024);
    map.undoCommand();
  }
  REQUIRE(bool(map.vmfScene()->serialize(map.worldNode()) == bytes));
  for (size_t i = 0; i < steps; ++i)
  {
    REQUIRE(map.canRedoCommand());
    map.redoCommand();
  }
  REQUIRE(bool(map.vmfScene()->serialize(map.worldNode()) == duplicated));
  for (size_t i = 0; i < steps; ++i)
  {
    map.undoCommand();
  }
  map.commandProcessor().clear();
  CHECK(bool(map.vmfScene()->serialize(map.worldNode()) == bytes));
  CHECK(bool(readOwnershipFile(input) == bytes));
  std::cout << "TERRAIN all " << terrains.size()
            << " owners duplicate/move/delete/save/reopen/history passed" << std::endl;
}
} // namespace tb::mdl

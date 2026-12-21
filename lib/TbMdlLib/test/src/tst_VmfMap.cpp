/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "../../src/SourcePropGroundMath.h"
#include "SourceDisplacementFixture.h"
#include "base/NotifierConnection.h"
#include "fs/TestEnvironment.h"
#include "gl/Material.h"
#include "gl/MaterialCollection.h"
#include "gl/MaterialManager.h"
#include "gl/Texture.h"
#include "gl/TextureResource.h"
#include "mdl/AddRemoveNodesCommand.h"
#include "mdl/Brush.h"
#include "mdl/BrushFace.h"
#include "mdl/BrushNode.h"
#include "mdl/BrushRendererBrushCache.h"
#include "mdl/CatchConfig.h"
#include "mdl/CommandProcessor.h"
#include "mdl/EditorContext.h"
#include "mdl/EntityDefinition.h"
#include "mdl/EntityNode.h"
#include "mdl/ExportOptions.h"
#include "mdl/GameConfig.h"
#include "mdl/GroupNode.h"
#include "mdl/Hit.h"
#include "mdl/HitAdapter.h"
#include "mdl/HitFilter.h"
#include "mdl/LayerNode.h"
#include "mdl/Map.h"
#include "mdl/MapFixture.h"
#include "mdl/MapFormat.h"
#include "mdl/Map_Brushes.h"
#include "mdl/Map_CopyPaste.h"
#include "mdl/Map_Entities.h"
#include "mdl/Map_Geometry.h"
#include "mdl/Map_Groups.h"
#include "mdl/Map_NodeLocking.h"
#include "mdl/Map_NodeVisibility.h"
#include "mdl/Map_Nodes.h"
#include "mdl/Map_Picking.h"
#include "mdl/Map_Selection.h"
#include "mdl/Map_SourceProps.h"
#include "mdl/Node.h"
#include "mdl/NodeContents.h"
#include "mdl/PasteType.h"
#include "mdl/PickResult.h"
#include "mdl/SelectionChange.h"
#include "mdl/SourceDisplacementFixture.h"
#include "mdl/SourceEditorMetadata.h"
#include "mdl/SourceTransformPolicy.h"
#include "mdl/SwapNodeContentsCommand.h"
#include "mdl/TagMatcher.h"
#include "mdl/Transaction.h"
#include "mdl/TransactionScope.h"
#include "mdl/UndoableCommand.h"
#include "mdl/UpdateBrushFaceAttributes.h"
#include "mdl/VmfDocument.h"
#include "mdl/VmfScene.h"
#include "mdl/WorldNode.h"

#include "vm/mat.h"
#include "vm/mat_ext.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

namespace tb::mdl
{
namespace
{
// Newly authored native ramp, not a user map or a Quake MAP conversion. Repeated
// outputs and opaque bytes make an accidental scene-only re-export observable.
std::string nativeRamp(const bool fractional, const bool globalExtension = false)
{
  const auto planes = std::array<std::string, 6>{
    "(0 0 0) (0 64 0) (0 0 64)",
    "(64 0 0) (64 0 64) (64 64 0)",
    "(0 0 0) (0 0 64) (64 0 0)",
    "(0 64 0) (64 64 0) (0 64 64)",
    "(0 0 0) (64 0 0) (0 64 0)",
    fractional ? "(0 0 32.0001) (0 64 32.0001) (64 0 64.0001)"
               : "(0 0 32) (0 64 32) (64 0 64)"};
  auto bytes = std::string{
    "\xEF\xBB\xBF// authored Map integration ramp; retain CRLF and decimals\r\n"
    "versioninfo { \"formatversion\" \"100\" }\r\n"
    "world { \"id\" \"1\" \"classname\" \"worldspawn\"\r\n"
    "solid { \"id\" \"2\"\r\n"};
  for (size_t i = 0; i < planes.size(); ++i)
  {
    bytes += "side { \"id\" \"" + std::to_string(i + 3) + "\" \"plane\" \""
      + planes[i]
      + "\" \"material\" \"synthetic/map_ramp\""
        " \"uaxis\" \"[1 0 0 0.1250] 0.2500\""
        " \"vaxis\" \"[0 -1 0 -0.5000] 0.2500\""
        " \"rotation\" \"0\" \"lightmapscale\" \"16\""
        " \"smoothing_groups\" \"0\" }\r\n";
  }
  bytes +=
    "}\r\neditor { \"color\" \"0 128 255\" } }\r\n"
    "entity { \"id\" \"9\" \"classname\" \"info_target\""
    " \"targetname\" \"untouched_marker\" \"origin\" \"8.000 16.00 24.0\"\r\n"
    "connections { \"OnUser1\" \"marker,Enable,,0,-1\""
    " \"OnUser1\" \"marker,Disable,,1,-1\" } }\r\n";
  if (globalExtension)
  {
    bytes += "sourcebroom_test_extension { \"opaque\" \"untouched bytes\" }\r\n";
  }
  return bytes;
}

std::string nativeGroupedRamp()
{
  auto source = nativeRamp(false);
  const auto end = source.find("}\r\neditor { ");
  REQUIRE(end != std::string::npos);
  source.insert(end, "editor { groupid 11 color \"9 8 7\" note first note second }\r\n");
  source.insert(
    source.find("editor { \"color\""),
    "group { id 10 note 007 note 0008 editor { color \"1 2 3\" } }\r\n"
    "group { id 11 editor { groupid 10 } }\r\n");
  return source;
}

std::string nativeDisplacementRoom(const std::string& attachment = {})
{
  auto original = nativeRamp(false);
  const auto plane = std::string{"(0 0 32) (0 64 32) (64 0 64)"};
  const auto topPlane = original.find(plane);
  REQUIRE(topPlane != std::string::npos);
  original.replace(topPlane, plane.size(), "(0 0 64) (0 64 64) (64 0 64)");
  const auto topSide = original.find("\"id\" \"8\"");
  REQUIRE(topSide != std::string::npos);
  const auto field = original.find("\"smoothing_groups\" \"0\"", topSide);
  REQUIRE(field != std::string::npos);
  original.insert(field, test::displacementBlock() + attachment);
  return original;
}

// TestEnvironment owns cleanup, but its text-mode createFile/loadFile translate
// CRLF on Windows. Preservation assertions must exercise binary disk I/O.
void writeBinary(const std::filesystem::path& path, const std::string_view bytes)
{
  auto stream = std::ofstream{path, std::ios::binary | std::ios::trunc};
  REQUIRE(stream.is_open());
  stream.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
  stream.close();
  REQUIRE_FALSE(stream.fail());
}

std::string readBinary(const std::filesystem::path& path)
{
  auto stream = std::ifstream{path, std::ios::binary};
  REQUIRE(stream.is_open());
  auto bytes = std::string{std::istreambuf_iterator<char>{stream}, {}};
  REQUIRE_FALSE(stream.bad());
  return bytes;
}

BrushNode& ramp(Map& map)
{
  auto* layer = map.worldNode().defaultLayer();
  REQUIRE(layer->childCount() == 2u);
  for (auto* child : layer->children())
  {
    if (auto* brush = dynamic_cast<BrushNode*>(child))
    {
      return *brush;
    }
  }
  throw std::logic_error{"Native ramp brush is absent"};
}

using BindingPosition = std::array<size_t, 4>;
void collectFilePositions(const Node& node, std::vector<BindingPosition>& positions)
{
  positions.push_back(
    {0,
     node.lineNumber(),
     node.lineCount(),
     node.parent() ? node.parent()->lineNumber() : 0});
  if (const auto* brush = dynamic_cast<const BrushNode*>(&node))
  {
    for (const auto& face : brush->brush().faces())
    {
      positions.push_back({1, face.lineNumber(), 0, node.lineNumber()});
    }
  }
  for (const auto* child : node.children())
  {
    collectFilePositions(*child, positions);
  }
}

std::vector<BindingPosition> filePositions(const Map& map)
{
  auto positions = std::vector<BindingPosition>{};
  collectFilePositions(map.worldNode(), positions);
  // Undo may reinsert siblings in a different display order. Native identity,
  // parentage and binding positions, not display traversal order, are the contract.
  std::ranges::sort(positions);
  return positions;
}

// Compare native state rather than material-reference identity across independent
// MapFixtures, whose resource managers may own different fallback materials.
void checkReopenedBrush(
  const Brush& actual, const Brush& expected, const bool bindings = true)
{
  REQUIRE(actual.faceCount() == expected.faceCount());
  CHECK(actual.vertexCount() == expected.vertexCount());
  for (size_t axis = 0; axis < 3; ++axis)
  {
    CHECK(
      actual.bounds().min[axis]
      == Catch::Approx(expected.bounds().min[axis]).margin(1e-9));
    CHECK(
      actual.bounds().max[axis]
      == Catch::Approx(expected.bounds().max[axis]).margin(1e-9));
  }
  for (size_t i = 0; i < expected.faceCount(); ++i)
  {
    const auto& face = actual.face(i);
    const auto& before = expected.face(i);
    CHECK(face.points() == before.points());
    CHECK(face.materialName() == before.materialName());
    CHECK(face.surfaceAttributes() == before.surfaceAttributes());
    CHECK(face.uvAttributes() == before.uvAttributes());
    CHECK(face.takeUvCoordSystemSnapshot() == before.takeUvCoordSystemSnapshot());
    if (bindings)
    {
      CHECK(face.lineNumber() == before.lineNumber());
    }
    CHECK(face.preservesPlanePrecision() == before.preservesPlanePrecision());
  }
}

Node& nativeNode(Map& map, const std::string& id)
{
  auto* found = static_cast<Node*>(nullptr);
  const auto visit = [&](auto&& self, Node& node) -> void {
    if (
      node.lineNumber() && !dynamic_cast<LayerNode*>(&node)
      && map.vmfScene()->nativeId(node) == id)
    {
      found = &node;
    }
    for (auto* child : node.children())
    {
      self(self, *child);
    }
  };
  visit(visit, map.worldNode());
  REQUIRE(found);
  return *found;
}

std::string nativeFragment(const std::string& source, const std::string& id)
{
  const auto document = VmfDocument::parse(source);
  for (size_t i = 0; i < document.entries().size(); ++i)
  {
    const auto& entry = document.entries()[i];
    if (entry.isBlock() && document.tokenContents(entry.key) != "side")
    {
      for (const auto child : entry.children)
      {
        const auto& property = document.entries()[child];
        if (
          property.value && document.tokenContents(property.key) == "id"
          && document.tokenContents(*property.value) == id)
        {
          return source.substr(entry.key.offset, entry.end - entry.key.offset);
        }
      }
    }
  }
  throw std::logic_error{"Native fragment is absent: " + id};
}

std::string sideFragment(const std::string& source, const std::string& id)
{
  const auto document = VmfDocument::parse(source);
  for (const auto& entry : document.entries())
  {
    if (entry.isBlock() && document.tokenContents(entry.key) == "side")
    {
      for (const auto child : entry.children)
      {
        const auto& property = document.entries()[child];
        if (
          property.value && document.tokenContents(property.key) == "id"
          && document.tokenContents(*property.value) == id)
        {
          return source.substr(entry.key.offset, entry.end - entry.key.offset);
        }
      }
    }
  }
  throw std::logic_error{"Native side is absent: " + id};
}

std::string nativePolygonRoom(const std::string& polygon)
{
  auto source = nativeDisplacementRoom(polygon);
  const auto displacement = test::displacementBlock();
  source.erase(source.find(displacement), displacement.size());
  return source;
}

std::string nativePolygonEntity(const std::string& polygon)
{
  auto source = nativePolygonRoom(polygon);
  const auto solid = nativeFragment(source, "2");
  source.erase(source.find(solid), solid.size());
  const auto document = VmfDocument::parse(solid);
  auto edits = std::vector<VmfValueEdit>{};
  for (size_t i = 0; i < document.entries().size(); ++i)
  {
    const auto& entry = document.entries()[i];
    if (entry.value && document.tokenContents(entry.key) == "id")
    {
      const auto id = std::stoull(std::string{document.tokenContents(*entry.value)});
      edits.push_back({i, '"' + std::to_string(id == 2 ? 11 : id + 9) + '"'});
    }
  }
  return source + R"(entity { id 10 classname func_detail origin "0.00 0 0" )" + solid
         + document.serialize(edits) + " }";
}

// Every side carries a cache, as in Strata (point_data) and Hammer++ (vertices_plus)
// saves; rings wind like the plane points and start at the first one.
// One cached row moved off its vertex, as in about 17% of the owner's brushes.
struct CacheOffset
{
  size_t side; // Plane order 0..5.
  size_t row;
  vm::vec3d delta;
};

std::string nativeCachedCube(
  const bool indexed,
  const double size = 64,
  const std::optional<CacheOffset>& offset = std::nullopt,
  const vm::vec3d& shift = {})
{
  auto source = nativeRamp(false);
  const auto slope = std::string{"(0 0 32) (0 64 32) (64 0 64)"};
  source.replace(source.find(slope), slope.size(), "(0 0 64) (0 64 64) (64 0 64)");
  const auto document = VmfDocument::parse(source);
  const auto decimal = [](const double v) {
    // Shortest round-trip text (64.02, 1088.145): exact, as editors write decimals.
    auto buffer = std::array<char, 32>{};
    const auto end = std::to_chars(buffer.data(), buffer.data() + buffer.size(), v).ptr;
    return std::string{buffer.data(), end};
  };
  const auto xyz = [&](const vm::vec3d& p) {
    return decimal(p.x()) + " " + decimal(p.y()) + " " + decimal(p.z());
  };
  auto planes = std::vector<VmfValueEdit>{};
  auto append = std::vector<VmfStructuralEdit>{};
  auto side = size_t{0};
  for (size_t i = 0; i < document.entries().size(); ++i)
  {
    const auto& entry = document.entries()[i];
    if (!entry.value || document.tokenContents(entry.key) != "plane")
    {
      continue;
    }
    auto text = std::string{document.tokenContents(*entry.value)};
    std::ranges::replace(text, '(', ' ');
    std::ranges::replace(text, ')', ' ');
    auto input = std::istringstream{text};
    auto p = std::array<vm::vec3d, 3>{};
    for (auto& point : p)
    {
      input >> point[0] >> point[1] >> point[2];
      point = point * (size / 64) + shift;
    }
    if (size != 64 || shift != vm::vec3d{})
    {
      planes.push_back(
        {i, "\"(" + xyz(p[0]) + ") (" + xyz(p[1]) + ") (" + xyz(p[2]) + ")\""});
    }
    auto ring = std::array<vm::vec3d, 4>{p[0], p[1], p[1] + p[2] - p[0], p[2]};
    if (offset && offset->side == side)
    {
      ring[offset->row] = ring[offset->row] + offset->delta;
    }
    ++side;
    auto block =
      std::string{indexed ? R"(point_data { "numpts" "4" )" : "vertices_plus { "};
    for (size_t k = 0; k < ring.size(); ++k)
    {
      block += indexed ? "\"point\" \"" + std::to_string(k) + " " + xyz(ring[k]) + "\" "
                       : "\"v\" \"" + xyz(ring[k]) + "\" ";
    }
    append.push_back({VmfStructuralEdit::Type::Append, *entry.parent, block + "}"});
  }
  REQUIRE(append.size() == 6);
  return document.serialize(planes, append);
}

// Independent of the writer: each side's cache is its face polygon, wound like the
// plane points and (point_data, as in the owner's corpus) starting at plane point 0.
void checkRegeneratedCaches(
  const std::string& saved,
  const bool indexed,
  const size_t solids,
  const std::set<std::string>* only = nullptr,
  const vm::bbox3d& bounds = vm::bbox3d{4096},
  const std::string* original = nullptr,
  const bool requirePlaneStart = true)
{
  const auto scene = VmfScene::read(saved, bounds);
  const auto& document = scene.document();
  // Blocks an edit left byte-identical may keep the owner's admitted imprecision.
  const auto blocksById = [](const VmfDocument& source, const std::string& text) {
    auto result = std::map<std::string, std::string>{};
    for (const auto& entry : source.entries())
    {
      if (!entry.isBlock() || source.tokenContents(entry.key) != "side")
      {
        continue;
      }
      auto id = std::string{};
      auto block = std::string{};
      for (const auto child : entry.children)
      {
        const auto& field = source.entries()[child];
        const auto name = source.tokenContents(field.key);
        if (field.value && name == "id")
        {
          id = std::string{source.tokenContents(*field.value)};
        }
        if (field.isBlock() && (name == "point_data" || name == "vertices_plus"))
        {
          block = text.substr(field.key.offset, field.end - field.key.offset);
        }
      }
      result.emplace(id, block);
    }
    return result;
  };
  const auto untouched = original ? blocksById(VmfDocument::parse(*original), *original)
                                  : std::map<std::string, std::string>{};
  const auto current = blocksById(document, saved);
  auto brushes = std::vector<const BrushNode*>{};
  const auto visit = [&](auto&& self, const Node& node) -> void {
    if (
      const auto* brush = dynamic_cast<const BrushNode*>(&node);
      brush && (!only || only->contains(scene.nativeId(*brush))))
    {
      brushes.push_back(brush);
    }
    for (const auto* child : node.children())
    {
      self(self, *child);
    }
  };
  visit(visit, scene.world());
  REQUIRE(brushes.size() == solids);
  for (const auto* brush : brushes)
  {
    for (const auto& face : brush->brush().faces())
    {
      auto rows = std::map<size_t, vm::vec3d>{};
      auto numpts = std::optional<size_t>{};
      auto blocks = 0;
      for (const auto child : document.entries()[face.lineNumber() - 1].children)
      {
        const auto name = document.tokenContents(document.entries()[child].key);
        if (name != "point_data" && name != "vertices_plus")
        {
          continue;
        }
        ++blocks;
        CHECK(name == (indexed ? "point_data" : "vertices_plus"));
        if (indexed)
        {
          const auto& first =
            document.entries()[document.entries()[child].children.at(0)];
          CHECK(document.tokenContents(first.key) == "numpts");
        }
        for (const auto row : document.entries()[child].children)
        {
          const auto& entry = document.entries()[row];
          REQUIRE(entry.value);
          auto input =
            std::istringstream{std::string{document.tokenContents(*entry.value)}};
          if (document.tokenContents(entry.key) == "numpts")
          {
            numpts.emplace();
            input >> *numpts;
            continue;
          }
          auto index = rows.size();
          if (indexed)
          {
            input >> index;
          }
          auto point = vm::vec3d{};
          input >> point[0] >> point[1] >> point[2];
          REQUIRE(rows.emplace(index, point).second);
        }
      }
      REQUIRE(blocks == 1);
      const auto polygon = face.vertexPositions();
      REQUIRE(rows.size() == polygon.size());
      auto sideId = std::string{};
      for (const auto child : document.entries()[face.lineNumber() - 1].children)
      {
        const auto& field = document.entries()[child];
        if (field.value && document.tokenContents(field.key) == "id")
        {
          sideId = std::string{document.tokenContents(*field.value)};
        }
      }
      const auto kept =
        untouched.contains(sideId) && untouched.at(sideId) == current.at(sideId);
      auto gap = std::numeric_limits<double>::max();
      for (size_t i = 0; i < polygon.size(); ++i)
      {
        for (size_t j = i + 1; j < polygon.size(); ++j)
        {
          gap = std::min(gap, vm::length(polygon[i] - polygon[j]));
        }
      }
      const auto tolerance = kept ? gap / 4 : 1e-6;
      REQUIRE(rows.rbegin()->first == rows.size() - 1);
      if (indexed)
      {
        CHECK(numpts == rows.size());
      }
      auto ring = std::vector<size_t>{};
      auto normal = vm::vec3d{};
      for (const auto& [index, point] : rows)
      {
        const auto match = std::ranges::find_if(polygon, [&](const auto& vertex) {
          return vm::length(vertex - point) <= tolerance;
        });
        REQUIRE(match != polygon.end());
        ring.push_back(size_t(match - polygon.begin()));
        normal = normal + vm::cross(point, rows.at((index + 1) % rows.size()));
      }
      const auto step = (ring[1] + ring.size() - ring[0]) % ring.size();
      CHECK((step == 1 || step == ring.size() - 1));
      for (size_t i = 0; i < ring.size(); ++i)
      {
        CHECK(ring[(i + 1) % ring.size()] == (ring[i] + step) % ring.size());
      }
      const auto& p = face.points();
      CHECK(vm::dot(normal, vm::cross(p[1] - p[0], p[2] - p[0])) > 0);
      if (
        indexed && requirePlaneStart && !kept
        && std::ranges::any_of(
          polygon, [&](const auto& vertex) { return vm::is_equal(vertex, p[0], 1e-6); }))
      {
        CHECK(vm::is_equal(rows.at(0), p[0], 1e-6));
      }
    }
  }
}

std::vector<vm::vec3d> nativeCubePoints()
{
  return {
    {-32, -32, -32},
    {32, -32, -32},
    {-32, 32, -32},
    {32, 32, -32},
    {-32, -32, 32},
    {32, -32, 32},
    {-32, 32, 32},
    {32, 32, 32}};
}

void checkOnlyPlaneTokensChanged(const std::string& original, const std::string& saved)
{
  const auto before = VmfDocument::parse(original);
  const auto after = VmfDocument::parse(saved);
  REQUIRE(before.entries().size() == after.entries().size());
  auto edits = std::vector<VmfValueEdit>{};
  for (size_t i = 0; i < before.entries().size(); ++i)
  {
    const auto& entry = before.entries()[i];
    if (entry.value && before.tokenContents(entry.key) == "plane")
    {
      REQUIRE(after.entries()[i].value);
      edits.push_back({i, std::string{after.tokenText(*after.entries()[i].value)}});
    }
  }
  REQUIRE(edits.size() == 6u);
  CHECK(before.serialize(edits) == saved);
}
} // namespace

TEST_CASE("VmfMap Source-only autodetect uses native reader without a suffix", "[vmf]")
{
  auto env = fs::TestEnvironment{};
  const auto path = env.dir() / "saved without extension";
  const auto source = nativeRamp(false);
  writeBinary(path, source);
  auto gameInfo = DefaultGameInfo;
  gameInfo.gameConfig.fileFormats = {{"Source VMF", {}}};
  auto fixture = MapFixture{};
  auto& context = fixture.create();
  auto loaded = Map::loadMap(
    {},
    gameInfo,
    {},
    MapFormat::Unknown,
    vm::bbox3d{4096},
    path,
    context.taskManager(),
    context.resourceManager(),
    context.logger());
  REQUIRE(loaded.is_success());
  auto map = std::move(loaded) | kdl::value();
  REQUIRE(map->vmfScene());
  CHECK(map->worldNode().mapFormat() == MapFormat::SourceVMF);
  CHECK(map->vmfScene()->serialize(map->worldNode()) == source);
  CHECK(readBinary(path) == source);
}

TEST_CASE("VmfMap interactive previews retain strict final certification", "[vmf]")
{
  auto env = fs::TestEnvironment{};
  const auto source = nativeRamp(false);
  const auto input = env.dir() / "interactive.vmf";
  const auto output = env.dir() / "certified.vmf";
  writeBinary(input, source);
  auto fixture = MapFixture{};
  auto& map = fixture.load(
    input,
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  auto& brush = ramp(map);
  selectNodes(map, {&brush});
  const auto bounds = brush.brush().bounds();
  const auto beforeCount = map.modificationCount();

  SECTION("one final gesture has exact undo redo and preserving save")
  {
    map.startTransaction("Interactive native move", TransactionScope::LongRunning);
    for (auto sample = 0; sample < 32; ++sample)
    {
      REQUIRE(translateSelection(map, vm::vec3d{1, 0, 0}));
    }
    REQUIRE(map.commitTransaction());
    const auto moved = map.vmfScene()->serialize(map.worldNode());
    CHECK(moved != source);
    REQUIRE(map.saveAs(output).is_success());
    CHECK(readBinary(output) == moved);
    map.undoCommand();
    CHECK(brush.brush().bounds() == bounds);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
    map.redoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == moved);
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  }
  SECTION("cancel discards every provisional movement")
  {
    map.startTransaction("Canceled native move", TransactionScope::LongRunning);
    REQUIRE(translateSelection(map, vm::vec3d{8, 0, 0}));
    REQUIRE(translateSelection(map, vm::vec3d{8, 0, 0}));
    map.cancelTransaction();
    CHECK(brush.brush().bounds() == bounds);
    CHECK(map.modificationCount() == beforeCount);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  }
  SECTION("non-finite candidates still refuse immediately during previews")
  {
    map.startTransaction("Unsafe native move", TransactionScope::LongRunning);
    CHECK_FALSE(
      translateSelection(map, vm::vec3d{std::numeric_limits<double>::infinity(), 0, 0}));
    CHECK(map.modificationCount() == beforeCount);
    CHECK(brush.brush().bounds() == bounds);
    map.cancelTransaction();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  }
  SECTION("outer commits and saves reject uncertifiable unrelated live content")
  {
    const auto scope = GENERATE(TransactionScope::LongRunning, TransactionScope::Oneshot);
    map.startTransaction("Must certify native move", scope);
    REQUIRE(translateSelection(map, vm::vec3d{8, 0, 0}));
    auto originalEntity = map.worldNode().entity();
    auto invalidEntity = originalEntity;
    invalidEntity.addOrUpdateProperty("id", "999999");
    map.worldNode().setEntity(std::move(invalidEntity));
    REQUIRE_THROWS(map.vmfScene()->serialize(map.worldNode()));
    CHECK(map.saveAs(output).is_error());
    CHECK_FALSE(map.commitTransaction());
    CHECK_FALSE(map.commandProcessor().isTransactionActive());
    CHECK(brush.brush().bounds() == bounds);
    CHECK(map.modificationCount() == beforeCount);
    map.worldNode().setEntity(std::move(originalEntity));
    CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  }
  CHECK(readBinary(input) == source);
}

TEST_CASE("VmfMap polygon caches history save and atomic refusal", "[vmf]")
{
  const auto invalid = GENERATE(false, true);
  const auto indexed = GENERATE(false, true);
  auto source = nativeRamp(false);
  // Independently authored ramp polygon: explicit indices vs physical row order.
  const auto polygon = indexed
    ? std::string{
        "point_data { \"numpts\" \"4\" \"point\" \"2 64 64 64\" "
        "\"point\" \"0 0.00 0 32\" \"point\" \"3 64 0 64\" "
        "\"point\" \"1 0 64 32\" }"}
    : std::string{
        "vertices_plus { \"v\" \"64 64 64\" \"v\" \"64 0 64\" "
        "\"v\" \"0.00 0 32\" \"v\" \"0 64 32\" }"};
  const auto document = VmfDocument::parse(source);
  auto append = std::vector<VmfStructuralEdit>{};
  for (size_t i = 0; i < document.entries().size(); ++i)
  {
    const auto& entry = document.entries()[i];
    if (
      entry.value && document.tokenContents(entry.key) == "id"
      && document.tokenContents(*entry.value) == "8")
    {
      append.push_back({VmfStructuralEdit::Type::Append, *entry.parent, polygon});
    }
  }
  REQUIRE(append.size() == 1);
  source = document.serialize({}, append);
  if (invalid)
  {
    // Anchor a cache VALUE, not a coordinate substring in an earlier plane.
    // Exceed the quarter-gap bound so correspondence is genuinely unsafe.
    const auto row = indexed ? std::string{"\"1 0 64 32\""} : std::string{"\"0 64 32\""};
    source.replace(
      source.find(row), row.size(), indexed ? "\"1 33 64 32\"" : "\"33 64 32\"");
  }
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "point-data.vmf";
  const auto output = env.dir() / "saved.vmf";
  writeBinary(input, source);
  auto fixture = MapFixture{};
  const auto config =
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}};
  auto& map = fixture.load(input, config);
  auto& node = ramp(map);
  selectNodes(map, {&node});
  const auto beforeCount = map.modificationCount();
  if (invalid)
  {
    // An ordinary point entity is a second, otherwise valid acted batch subject.
    selectNodes(map, {map.worldNode().defaultLayer()->children().back()});
    const auto beforeHistory = map.undoCommandName();
    CHECK_FALSE(transformSelection(
      map, "Unsafe cache reshape", vm::scaling_matrix(vm::vec3d{2, 1, 1})));
    CHECK(map.modificationCount() == beforeCount);
    CHECK(map.undoCommandName() == beforeHistory);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  }
  else
  {
    REQUIRE(translateSelection(map, {16, 8, 4}));
    CHECK(map.modificationCount() == beforeCount + 1);
    const auto saved = map.vmfScene()->serialize(map.worldNode());
    CHECK(saved.find("16 8 36") != std::string::npos);
    CHECK(saved.find("80 72 68") != std::string::npos);
    REQUIRE(map.saveAs(output).is_success());
    CHECK(readBinary(output) == saved);
    auto reopened = MapFixture{};
    auto& loaded = reopened.load(output, config);
    CHECK(ramp(loaded).brush().bounds() == node.brush().bounds());
    selectNodes(loaded, {&ramp(loaded)});
    REQUIRE(translateSelection(loaded, {1, 2, 3}));
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
    map.redoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == saved);
    CHECK_FALSE(flipSelection(map, {0, 0, 0}, vm::axis::x));
    CHECK(map.vmfScene()->serialize(map.worldNode()) == saved);
  }
  CHECK(readBinary(input) == source);
}

TEST_CASE("VmfMap cached brushes clip and mirror with regenerated caches", "[vmf]")
{
  const auto indexed = GENERATE(false, true);
  const auto operation = GENERATE(
    std::string{"clip"},
    std::string{"corner clip"},
    std::string{"both"},
    std::string{"mirror"},
    std::string{"centred mirror"});
  CAPTURE(indexed, operation);
  const auto config =
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}};
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "cached cube.vmf";
  const auto original = nativeCachedCube(indexed);
  writeBinary(input, original);
  auto fixture = MapFixture{};
  auto& map = fixture.load(input, config);
  auto& node = ramp(map);
  selectNodes(map, {&node});
  REQUIRE(translateSelection(map, {8, 0, 0})); // Control: these caches are valid input.
  map.undoCommand();
  REQUIRE(map.vmfScene()->serialize(map.worldNode()) == original);
  const auto axisCut = std::array<vm::vec3d, 3>{{{32, 0, 0}, {32, 0, 64}, {32, 64, 0}}};
  // Three faces become pentagons, so cached vertex counts change, not just coordinates.
  const auto cornerCut = std::array<vm::vec3d, 3>{{{32, 0, 0}, {0, 32, 0}, {0, 0, 32}}};
  const auto count = map.modificationCount();
  if (operation == "mirror" || operation == "centred mirror")
  {
    // The UI flips about the selection centre, mapping four faces onto themselves.
    const auto x = operation == "mirror" ? 0.0 : 32.0;
    REQUIRE(flipSelection(map, {x, 32, 32}, vm::axis::x));
  }
  else if (operation == "both")
  {
    REQUIRE(clipBrushesBoth(map, {&node}, axisCut));
  }
  else
  {
    REQUIRE(clipBrushes(map, {&node}, operation == "clip" ? axisCut : cornerCut));
  }
  CHECK(map.modificationCount() == count + 1);
  const auto once = map.vmfScene()->serialize(map.worldNode());
  REQUIRE(once != original);
  checkRegeneratedCaches(once, indexed, operation == "both" ? 2 : 1);
  if (operation == "clip")
  {
    CHECK(sideFragment(once, "3") == sideFragment(original, "3")); // x=0 face untouched.
  }
  // A second cut on the already-rewritten brush, before any save.
  REQUIRE(clipBrushes(map, {&node}, {{{0, 64, 40}, {24, 64, 64}, {0, 40, 64}}}));
  const auto saved = map.vmfScene()->serialize(map.worldNode());
  REQUIRE(saved != once);
  checkRegeneratedCaches(saved, indexed, operation == "both" ? 2 : 1);
  const auto output = env.dir() / "regenerated.vmf";
  REQUIRE(map.saveAs(output).is_success());
  CHECK(readBinary(output) == saved);
  auto reopened = MapFixture{};
  auto& loaded = reopened.load(output, config);
  auto brushes = std::vector<Node*>{};
  for (auto* child : loaded.worldNode().defaultLayer()->children())
  {
    if (dynamic_cast<BrushNode*>(child))
    {
      brushes.push_back(child);
    }
  }
  REQUIRE(brushes.size() == (operation == "both" ? 2u : 1u));
  selectNodes(loaded, brushes);
  // A further edit revalidates every saved cache row against the reopened geometry.
  REQUIRE(translateSelection(loaded, {1, 2, 3}));
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == once);
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  map.redoCommand();
  map.redoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == saved);
  CHECK(readBinary(input) == original);
}

TEST_CASE("VmfMap native vertex edge and face tools preserve topology edits", "[vmf]")
{
  const auto indexed = GENERATE(false, true);
  const auto operation = GENERATE(
    std::string{"vertex"},
    std::string{"edge"},
    std::string{"face"},
    std::string{"add vertex"},
    std::string{"remove vertex"});
  CAPTURE(indexed, operation);
  auto original = nativeCachedCube(indexed);
  // Split facets inherit native lighting metadata, not fresh-side defaults.
  for (const auto& [from, to] :
       {std::pair{
          std::string{"\"lightmapscale\" \"16\""},
          std::string{"\"lightmapscale\" \"64\""}},
        std::pair{
          std::string{"\"smoothing_groups\" \"0\""},
          std::string{"\"smoothing_groups\" \"32\""}}})
  {
    for (auto at = original.find(from); at != std::string::npos;
         at = original.find(from, at + to.size()))
    {
      original.replace(at, from.size(), to);
    }
  }
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "native handle input.vmf";
  writeBinary(input, original);
  const auto config = MapFixtureConfig{.mapFormat = MapFormat::SourceVMF};
  auto fixture = MapFixture{};
  auto& map = fixture.load(input, config);
  auto& node = ramp(map);
  selectNodes(map, {&node});
  const auto delta = vm::translation_matrix(vm::vec3d{-8, -4, -8});
  if (operation == "vertex")
  {
    REQUIRE(transformVertices(map, {{64, 64, 64}}, delta).success);
  }
  else if (operation == "edge")
  {
    REQUIRE(transformEdges(map, {vm::segment3d{{64, 0, 64}, {64, 64, 64}}}, delta));
  }
  else if (operation == "face")
  {
    const auto& top = node.brush().face(*node.brush().findFace(vm::vec3d{0, 0, 1}));
    REQUIRE(transformFaces(map, {vm::polygon3d{top.vertexPositions()}}, delta));
  }
  else if (operation == "add vertex")
  {
    REQUIRE(addVertex(map, {32, 32, 80}));
  }
  else
  {
    REQUIRE(removeVertices(map, "Remove Brush Vertex", {{64, 64, 64}}));
  }
  const auto edited = map.vmfScene()->serialize(map.worldNode());
  REQUIRE(edited != original);
  CHECK(edited == map.vmfScene()->serialize(map.worldNode()));
  CHECK(nativeFragment(edited, "9") == nativeFragment(original, "9"));
  auto bindings = std::set<size_t>{};
  for (const auto& face : node.brush().faces())
  {
    CHECK(face.lineNumber() != 0);
    CHECK(bindings.insert(face.lineNumber()).second);
  }
  // In-place face motion may retain a valid original cyclic row start.
  checkRegeneratedCaches(
    edited, indexed, 1, nullptr, vm::bbox3d{4096}, nullptr, operation != "face");
  const auto document = VmfDocument::parse(edited);
  for (const auto& entry : document.entries())
  {
    if (!entry.value)
    {
      continue;
    }
    const auto name = document.tokenContents(entry.key);
    if (name == "lightmapscale" || name == "smoothing_groups")
    {
      CHECK(
        document.tokenContents(*entry.value) == (name == "lightmapscale" ? "64" : "32"));
    }
  }
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  map.redoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == edited);
  const auto output = env.dir() / "native handle edited.vmf";
  REQUIRE(map.saveAs(output).is_success());
  auto reopenedFixture = MapFixture{};
  auto& reopened = reopenedFixture.load(output, config);
  selectNodes(reopened, {&ramp(reopened)});
  REQUIRE(translateSelection(reopened, {1, 2, 3}));
  CHECK(readBinary(input) == original);
}

TEST_CASE(
  "VmfMap uniquely matched multi-unit editor cache offsets remain editable", "[vmf]")
{
  const auto indexed = GENERATE(false, true);
  const auto error = GENERATE(2.25, 9.0);
  CAPTURE(indexed, error);
  const auto original = nativeCachedCube(indexed, 64, CacheOffset{5, 2, {0, 0, error}});
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "stale editor cache.vmf";
  writeBinary(input, original);
  auto fixture = MapFixture{};
  auto& map = fixture.load(input, MapFixtureConfig{.mapFormat = MapFormat::SourceVMF});
  selectNodes(map, {&ramp(map)});
  REQUIRE(translateSelection(map, {4, 5, 6}));
  const auto moved = VmfDocument::parse(map.vmfScene()->serialize(map.worldNode()));
  auto carried = false;
  for (const auto& entry : moved.entries())
  {
    const auto name = moved.tokenContents(entry.key);
    if (entry.value && (name == "point" || name == "v"))
    {
      auto row = std::istringstream{std::string{moved.tokenContents(*entry.value)}};
      auto values = std::vector<double>{};
      for (auto value = 0.0; row >> value;)
      {
        values.push_back(value);
      }
      const auto off = values.size() - 3;
      carried = carried
                || vm::is_equal(
                  vm::vec3d{values[off], values[off + 1], values[off + 2]},
                  vm::vec3d{68, 69, 70 + error},
                  1e-9);
    }
  }
  CHECK(carried); // A move must not silently flatten the stored cache shape.
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  REQUIRE(addVertex(map, {32, 32, 80}));
  const auto edited = map.vmfScene()->serialize(map.worldNode());
  checkRegeneratedCaches(edited, indexed, 1); // A deliberate shape edit rebuilds it.
  CHECK_NOTHROW(VmfScene::read(edited, map.worldBounds()));
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  CHECK(readBinary(input) == original);
}

TEST_CASE(
  "VmfMap cached vertex incidence proves correspondence beyond proximity", "[vmf]")
{
  const auto indexed = GENERATE(false, true);
  const auto coherent = GENERATE(false, true);
  const auto operation =
    GENERATE(std::string{"move"}, std::string{"vertex"}, std::string{"clip"});
  CAPTURE(indexed, coherent, operation);
  const auto document = VmfDocument::parse(nativeCachedCube(indexed));
  auto values = std::vector<VmfValueEdit>{};
  for (size_t i = 0; i < document.entries().size(); ++i)
  {
    const auto& entry = document.entries()[i];
    const auto name = document.tokenContents(entry.key);
    if (!entry.value || (name != "point" && name != "v"))
    {
      continue;
    }
    auto stream = std::istringstream{std::string{document.tokenContents(*entry.value)}};
    auto index = std::string{};
    if (indexed)
    {
      stream >> index;
    }
    auto point = vm::vec3d{};
    stream >> point[0] >> point[1] >> point[2];
    if (point == vm::vec3d{64, 64, 64} && (coherent || values.empty()))
    {
      values.push_back({i, '\"' + (indexed ? index + " " : "") + "88 64 64\""});
    }
  }
  REQUIRE(values.size() == (coherent ? 3 : 1));
  const auto original = document.serialize(values);
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "native incidence.vmf";
  writeBinary(input, original);
  auto fixture = MapFixture{};
  auto& map = fixture.load(input, MapFixtureConfig{.mapFormat = MapFormat::SourceVMF});
  auto& node = ramp(map);
  selectNodes(map, {&node});
  if (!coherent)
  {
    // An exact carry needs no association; a shape edit must not guess one.
    REQUIRE(translateSelection(map, {16, 8, 4}));
    CHECK(
      map.vmfScene()->serialize(map.worldNode()).find("104 72 68") != std::string::npos);
    map.undoCommand();
    CHECK_FALSE(addVertex(map, {32, 32, 80}));
    CHECK_FALSE(clipBrushes(map, {&node}, {{{32, 0, 0}, {32, 64, 0}, {32, 0, 64}}}));
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    return;
  }
  if (operation == "move")
  {
    REQUIRE(translateSelection(map, {16, 8, 4}));
  }
  else if (operation == "vertex")
  {
    REQUIRE(addVertex(map, {32, 32, 80}));
  }
  else
  {
    REQUIRE(clipBrushes(map, {&node}, {{{32, 0, 0}, {32, 64, 0}, {32, 0, 64}}}));
  }
  const auto edited = map.vmfScene()->serialize(map.worldNode());
  if (operation == "move")
  {
    CHECK(edited.find("104 72 68") != std::string::npos); // Carry, never flatten.
  }
  else
  {
    checkRegeneratedCaches(edited, indexed, 1);
  }
  const auto output = env.dir() / "native incidence edited.vmf";
  REQUIRE(map.saveAs(output).is_success());
  auto reopenedFixture = MapFixture{};
  auto& reopened =
    reopenedFixture.load(output, MapFixtureConfig{.mapFormat = MapFormat::SourceVMF});
  selectNodes(reopened, {&ramp(reopened)});
  REQUIRE(translateSelection(reopened, {1, 2, 3})); // No stale unchanged-face trap.
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  map.redoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == edited);
  CHECK(readBinary(input) == original);
}

TEST_CASE(
  "VmfMap exact cache carry accepts redundant rows but not malformed schemas", "[vmf]")
{
  const auto indexed = GENERATE(false, true);
  const auto fault = GENERATE(0, 1, 2, 3, 4, 5);
  CAPTURE(indexed, fault);
  const auto document = VmfDocument::parse(nativeCachedCube(indexed));
  auto cache = std::optional<VmfEntryId>{};
  for (size_t i = 0; i < document.entries().size(); ++i)
  {
    if (
      document.entries()[i].isBlock()
      && document.tokenContents(document.entries()[i].key)
           == (indexed ? "point_data" : "vertices_plus"))
    {
      cache = i;
      break;
    }
  }
  REQUIRE(cache);
  auto values = std::vector<VmfValueEdit>{};
  auto structure = std::vector<VmfStructuralEdit>{};
  auto row = std::string{};
  if (fault == 2)
  {
    structure.push_back({VmfStructuralEdit::Type::Append, *cache, "future_field 7"});
  }
  else if (fault == 5)
  {
    const auto& entry = document.entries()[*cache];
    structure.push_back(
      {VmfStructuralEdit::Type::Append,
       *entry.parent,
       document.source().substr(entry.key.offset, entry.end - entry.key.offset)});
  }
  else
  {
    if (indexed)
    {
      for (const auto child : document.entries()[*cache].children)
      {
        if (document.tokenContents(document.entries()[child].key) == "numpts")
        {
          values.push_back({child, "\"5\""});
        }
      }
    }
    // 0: real collinear row; 1: duplicate index / short tuple; 3: nonfinite;
    // 4: concatenated numbers parse as doubles but are not separate fields.
    const auto point = fault == 1   ? (indexed ? "0 0 0 32" : "0 0")
                       : fault == 3 ? (indexed ? "4 nan 0 32" : "nan 0 32")
                       : fault == 4 ? (indexed ? "4 0+0+32" : "0+0+32")
                                    : (indexed ? "4 0 0 32" : "0 0 32");
    row = std::string{indexed ? "point \"" : "v \""} + point + "\"";
    structure.push_back({VmfStructuralEdit::Type::Append, *cache, row});
  }
  const auto original = document.serialize(values, structure);
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "native carry schema.vmf";
  writeBinary(input, original);
  auto fixture = MapFixture{};
  auto& map = fixture.load(input, MapFixtureConfig{.mapFormat = MapFormat::SourceVMF});
  auto& node = ramp(map);
  selectNodes(map, {&node, map.worldNode().defaultLayer()->children().back()});
  const auto before = map.modificationCount();
  const auto history = map.undoCommandName();
  if (fault != 0)
  {
    CHECK_FALSE(translateSelection(map, {16, 8, 4}));
    CHECK(map.modificationCount() == before);
    CHECK(map.undoCommandName() == history);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  }
  else
  {
    REQUIRE(translateSelection(map, {16, 8, 4}));
    const auto moved = map.vmfScene()->serialize(map.worldNode());
    CHECK(moved.find(indexed ? "4 16 8 36" : "16 8 36") != std::string::npos);
    REQUIRE(map.saveAs(env.dir() / "carried native.vmf").is_success());
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    map.redoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == moved);
  }
  CHECK(readBinary(input) == original);
}

TEST_CASE("VmfMap complete redundant caches support daily brush operations", "[vmf]")
{
  const auto indexed = GENERATE(false, true);
  const auto operation = GENERATE(
    std::string{"rotate"},
    std::string{"scale"},
    std::string{"mirror"},
    std::string{"vertex"},
    std::string{"clip"},
    std::string{"duplicate"},
    std::string{"delete"},
    std::string{"group"});
  CAPTURE(indexed, operation);
  const auto document = VmfDocument::parse(nativeCachedCube(indexed));
  auto values = std::vector<VmfValueEdit>{};
  auto structure = std::vector<VmfStructuralEdit>{};
  for (size_t i = 0; i < document.entries().size(); ++i)
  {
    const auto& entry = document.entries()[i];
    if (
      !entry.isBlock()
      || document.tokenContents(entry.key) != (indexed ? "point_data" : "vertices_plus"))
    {
      continue;
    }
    if (indexed)
    {
      for (const auto child : entry.children)
      {
        if (document.tokenContents(document.entries()[child].key) == "numpts")
        {
          values.push_back({child, "\"5\""});
        }
      }
    }
    structure.push_back(
      {VmfStructuralEdit::Type::Append,
       i,
       indexed ? "point \"4 0 0 32\"" : "v \"0 0 32\""});
    break;
  }
  REQUIRE(structure.size() == 1);
  const auto original = document.serialize(values, structure);
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "redundant cached brush.vmf";
  writeBinary(input, original);
  auto fixture = MapFixture{};
  auto& map = fixture.load(input, MapFixtureConfig{.mapFormat = MapFormat::SourceVMF});
  auto& node = ramp(map);
  selectNodes(map, {&node});
  if (operation == "rotate")
  {
    REQUIRE(rotateSelection(map, {32, 32, 32}, {0, 0, 1}, vm::to_radians(5.0)));
  }
  else if (operation == "scale")
  {
    REQUIRE(scaleSelection(map, {32, 32, 32}, {1.125, 1, 1}));
  }
  else if (operation == "mirror")
  {
    REQUIRE(flipSelection(map, {32, 32, 32}, vm::axis::x));
  }
  else if (operation == "vertex")
  {
    REQUIRE(addVertex(map, {32, 32, 80}));
  }
  else if (operation == "clip")
  {
    REQUIRE(clipBrushes(map, {&node}, {{{32, 0, 0}, {32, 64, 0}, {32, 0, 64}}}));
  }
  else if (operation == "duplicate")
  {
    duplicateSelectedNodes(map);
  }
  else if (operation == "delete")
  {
    removeNodes(map, {&node});
  }
  else
  {
    REQUIRE(canGroupSelectedNodes(map));
    REQUIRE(groupSelectedNodes(map, "Redundant cache"));
  }
  REQUIRE(map.modified());
  const auto edited = map.vmfScene()->serialize(map.worldNode());
  REQUIRE(edited != original);
  REQUIRE(map.saveAs(env.dir() / "daily edited.vmf").is_success());
  CHECK_NOTHROW(VmfScene::read(edited, map.worldBounds()));
  if (
    operation == "rotate" || operation == "scale" || operation == "mirror"
    || operation == "vertex" || operation == "clip")
  {
    checkRegeneratedCaches(edited, indexed, 1);
  }
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  map.redoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == edited);
  CHECK(readBinary(input) == original);
}

TEST_CASE("VmfMap cached brush group lifecycle round trips", "[vmf]")
{
  const auto indexed = GENERATE(false, true);
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "cached group input.vmf";
  const auto original = nativeCachedCube(indexed);
  writeBinary(input, original);
  auto fixture = MapFixture{};
  auto& map = fixture.load(input, MapFixtureConfig{.mapFormat = MapFormat::SourceVMF});
  selectNodes(map, {&ramp(map)});
  REQUIRE(canGroupSelectedNodes(map));
  auto* group = groupSelectedNodes(map, "Cached brush");
  REQUIRE(group);
  const auto grouped = map.vmfScene()->serialize(map.worldNode());
  REQUIRE(grouped != original);
  duplicateSelectedNodes(map);
  const auto duplicated = map.vmfScene()->serialize(map.worldNode());
  REQUIRE(duplicated != grouped);
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == grouped);
  map.redoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == duplicated);
  map.undoCommand();
  deselectAll(map);
  selectNodes(map, {group});
  removeNodes(map, {group});
  REQUIRE(map.vmfScene()->serialize(map.worldNode()) != grouped);
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == grouped);
  const auto saved = env.dir() / "cached grouped.vmf";
  REQUIRE(map.saveAs(saved).is_success());
  auto reopenedFixture = MapFixture{};
  auto& reopened =
    reopenedFixture.load(saved, MapFixtureConfig{.mapFormat = MapFormat::SourceVMF});
  CHECK(reopened.vmfScene()->serialize(reopened.worldNode()) == grouped);
  auto* reopenedGroup = static_cast<GroupNode*>(nullptr);
  for (auto* child : reopened.worldNode().defaultLayer()->children())
  {
    if (auto* candidate = dynamic_cast<GroupNode*>(child))
    {
      REQUIRE_FALSE(reopenedGroup);
      reopenedGroup = candidate;
    }
  }
  REQUIRE(reopenedGroup);
  REQUIRE(reopenedGroup->childCount() == 1);
  selectNodes(reopened, {reopenedGroup});
  REQUIRE(translateSelection(reopened, {8, 4, 2}));
  const auto moved = reopened.vmfScene()->serialize(reopened.worldNode());
  REQUIRE(moved != grouped);
  reopened.undoCommand();
  CHECK(reopened.vmfScene()->serialize(reopened.worldNode()) == grouped);
  reopened.redoCommand();
  CHECK(reopened.vmfScene()->serialize(reopened.worldNode()) == moved);
  reopened.undoCommand();
  duplicateSelectedNodes(reopened);
  REQUIRE(reopened.vmfScene()->serialize(reopened.worldNode()) != grouped);
  reopened.undoCommand();
  CHECK(reopened.vmfScene()->serialize(reopened.worldNode()) == grouped);
  CHECK(readBinary(input) == original);
}

TEST_CASE("VmfMap native handle registration is atomic and replayable", "[vmf]")
{
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "handle batch.vmf";
  const auto original = nativeCachedCube(true);
  writeBinary(input, original);
  const auto config = MapFixtureConfig{.mapFormat = MapFormat::SourceVMF};
  auto fixture = MapFixture{};
  auto& map = fixture.load(input, config);
  auto& node = ramp(map);
  selectNodes(map, {&node});
  SECTION("late invalid contents consume no identities and change no target bindings")
  {
    auto candidate = node.brush();
    REQUIRE(candidate.addVertex(map.worldBounds(), {32, 32, 80}).is_success());
    auto& marker = static_cast<EntityNode&>(nativeNode(map, "9"));
    auto invalid = marker.entity();
    invalid.addOrUpdateProperty("id", "9999");
    auto batch = std::vector<std::pair<Node*, NodeContents>>{
      {&node, NodeContents{candidate}}, {&marker, NodeContents{invalid}}};
    auto beforeBindings = std::vector<size_t>{};
    for (const auto& face : std::get<Brush>(batch[0].second.get()).faces())
    {
      beforeBindings.push_back(face.lineNumber());
    }
    const auto positions = filePositions(map);
    CHECK_THROWS_AS(
      map.vmfScene()->registerBrushEdits(batch, map.worldBounds()),
      std::invalid_argument);
    auto afterBindings = std::vector<size_t>{};
    for (const auto& face : std::get<Brush>(batch[0].second.get()).faces())
    {
      afterBindings.push_back(face.lineNumber());
    }
    CHECK(beforeBindings == afterBindings);
    CHECK(filePositions(map) == positions);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    REQUIRE(addVertex(map, {32, 32, 80}));
    const auto edited = map.vmfScene()->serialize(map.worldNode());
    auto controlFixture = MapFixture{};
    auto& control = controlFixture.load(input, config);
    selectNodes(control, {&ramp(control)});
    REQUIRE(addVertex(control, {32, 32, 80}));
    CHECK(edited == control.vmfScene()->serialize(control.worldNode()));
  }
  SECTION("a collated drag undoes and redoes every split with stable identities")
  {
    auto transaction = Transaction{map, "Drag native vertex"};
    REQUIRE(transformVertices(
              map, {{64, 64, 64}}, vm::translation_matrix(vm::vec3d{-8, -4, -8}))
              .success);
    REQUIRE(transformVertices(
              map, {{56, 60, 56}}, vm::translation_matrix(vm::vec3d{-4, -2, -4}))
              .success);
    REQUIRE(transaction.commit());
    const auto edited = map.vmfScene()->serialize(map.worldNode());
    for (size_t i = 0; i < 3; ++i)
    {
      map.undoCommand();
      CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
      map.redoCommand();
      CHECK(map.vmfScene()->serialize(map.worldNode()) == edited);
    }
    duplicateSelectedNodes(map);
    const auto duplicated = map.vmfScene()->serialize(map.worldNode());
    CHECK_NOTHROW(VmfScene::read(duplicated, map.worldBounds()));
    CHECK(map.worldNode().defaultLayer()->childCount() == 3);
  }
  SECTION("fresh native brushes also support the regular handle tools")
  {
    REQUIRE(createBrush(map, nativeCubePoints()));
    REQUIRE(addVertex(map, {0, 0, 64}));
    auto* fresh = map.selection().brushes.front();
    CHECK(fresh->brush().faceCount() > 6);
    const auto edited = map.vmfScene()->serialize(map.worldNode());
    CHECK_NOTHROW(VmfScene::read(edited, map.worldBounds()));
    map.undoCommand();
    CHECK(fresh->brush().faceCount() == 6);
    map.redoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == edited);
  }
}

// Exhaustive read-only admission audit plus one full Map command/save/undo/redo.
TEST_CASE("VmfMap full installed brush translation audit", "[.][vmf][installed]")
{
  const auto* input = std::getenv("SOURCEBROOM_AUDIT_INPUT");
  REQUIRE(input);
  const auto original = readBinary(input);
  auto env = fs::TestEnvironment{};
  const auto owned = env.dir() / "complete native audit.vmf";
  writeBinary(owned, original);
  auto fixture = MapFixture{};
  auto& map = fixture.load(
    owned,
    MapFixtureConfig{
      .mapFormat = MapFormat::SourceVMF,
      .worldBounds = vm::bbox3d{VmfScene::PreviewWorldExtent}});
  auto brushes = std::vector<BrushNode*>{};
  const auto visit = [&](auto&& self, Node& node) -> void {
    if (auto* brush = dynamic_cast<BrushNode*>(&node))
    {
      brushes.push_back(brush);
    }
    for (auto* child : node.children())
    {
      self(self, *child);
    }
  };
  visit(visit, map.worldNode());
  auto refused = size_t{0};
  auto paintRefused = size_t{0};
  for (auto* node : brushes)
  {
    auto candidate = node->brush();
    REQUIRE(
      candidate
        .transform(map.worldBounds(), vm::translation_matrix(vm::vec3d{16, 8, 4}), true)
        .is_success());
    try
    {
      map.vmfScene()->validateContents(*node, NodeContents{candidate}, map.worldBounds());
    }
    catch (const std::exception& error)
    {
      ++refused;
      WARN(
        "brush " << map.vmfScene()->nativeId(*node) << " binding " << node->lineNumber()
                 << ": " << error.what());
    }
  }
  for (auto* node : brushes)
  {
    auto painted = node->brush();
    painted.face(0).setMaterialName("tools/toolsnodraw");
    try
    {
      map.vmfScene()->validateContents(*node, NodeContents{painted}, map.worldBounds());
    }
    catch (const std::exception& error)
    {
      ++paintRefused;
      WARN("paint brush " << map.vmfScene()->nativeId(*node) << ": " << error.what());
    }
  }
  WARN(
    brushes.size() << " complete-map brush translations, " << refused << " refused; "
                   << paintRefused << " material edits refused");
  REQUIRE(refused == 0);
  REQUIRE(paintRefused == 0);
  auto selection = std::vector<Node*>{brushes.begin(), brushes.end()};
  selectNodes(map, selection);
  REQUIRE(map.selection().nodes.size() == brushes.size());
  REQUIRE(translateSelection(map, {16, 8, 4}));
  const auto moved = map.vmfScene()->serialize(map.worldNode());
  CHECK(moved != original);
  CHECK_NOTHROW(VmfScene::read(moved, map.worldBounds()));
  const auto output = env.dir() / "complete audit moved.vmf";
  REQUIRE(map.saveAs(output).is_success());
  CHECK(readBinary(output) == moved);
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  map.redoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == moved);
  CHECK(readBinary(input) == original);
}

TEST_CASE("VmfMap reported installed cache shape edits", "[.][vmf][installed]")
{
  const auto* input = std::getenv("SOURCEBROOM_NATIVE_EDIT_INPUT");
  const auto* entry = std::getenv("SOURCEBROOM_NATIVE_EDIT_ENTRY");
  const auto* variant = std::getenv("SOURCEBROOM_NATIVE_EDIT_VARIANT");
  REQUIRE(input);
  REQUIRE(entry);
  const auto operation = GENERATE(std::string{"vertex"}, std::string{"clip"});
  const auto bounds = vm::bbox3d{VmfScene::PreviewWorldExtent};
  auto discovery = VmfScene::read(readBinary(input), bounds);
  auto nativeId = std::string{};
  const auto discover = [&](auto&& self, const Node& node) -> void {
    if (node.lineNumber() == std::stoull(entry) + 1)
    {
      REQUIRE(dynamic_cast<const BrushNode*>(&node));
      nativeId = discovery.nativeId(node);
    }
    for (const auto* child : node.children())
    {
      self(self, *child);
    }
  };
  discover(discover, discovery.world());
  REQUIRE_FALSE(nativeId.empty());
  auto inputs = std::vector<std::filesystem::path>{input};
  if (variant)
  {
    inputs.emplace_back(variant);
  }
  auto env = fs::TestEnvironment{};
  for (size_t i = 0; i < inputs.size(); ++i)
  {
    CAPTURE(i, operation, nativeId);
    const auto original = readBinary(inputs[i]);
    const auto owned = env.dir() / ("shape input " + std::to_string(i) + ".vmf");
    writeBinary(owned, original);
    auto fixture = MapFixture{};
    const auto config =
      MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = bounds};
    auto& map = fixture.load(owned, config);
    const auto find = [&](auto&& self, Node& node, VmfScene& scene) -> BrushNode* {
      if (
        auto* brush = dynamic_cast<BrushNode*>(&node);
        brush && scene.nativeId(node) == nativeId)
      {
        return brush;
      }
      for (auto* child : node.children())
      {
        if (auto* found = self(self, *child, scene))
        {
          return found;
        }
      }
      return nullptr;
    };
    auto* subject = find(find, map.worldNode(), *map.vmfScene());
    REQUIRE(subject);
    const auto box = subject->brush().bounds();
    selectNodes(map, {subject});
    if (operation == "vertex")
    {
      REQUIRE(addVertex(map, {box.center().x(), box.center().y(), box.max.z() + 16}));
    }
    else
    {
      const auto x = box.center().x();
      REQUIRE(clipBrushes(
        map,
        {subject},
        {{{x, box.min.y(), box.min.z()},
          {x, box.max.y(), box.min.z()},
          {x, box.min.y(), box.max.z()}}}));
    }
    const auto edited = map.vmfScene()->serialize(map.worldNode());
    CHECK(edited != original);
    const auto output = env.dir() / ("shape saved " + std::to_string(i) + ".vmf");
    REQUIRE(map.saveAs(output).is_success());
    auto reopenedFixture = MapFixture{};
    auto& reopened = reopenedFixture.load(output, config);
    auto* next = find(find, reopened.worldNode(), *reopened.vmfScene());
    REQUIRE(next);
    CHECK_NOTHROW(reopened.vmfScene()->validateDuplication({next}));
    selectNodes(reopened, {next});
    REQUIRE(translateSelection(reopened, {1, 2, 3}));
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    map.redoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == edited);
    CHECK(readBinary(inputs[i]) == original);
  }
}

// Explicit installed input stays read-only; edits and saves use owned copies.
TEST_CASE("VmfMap native handle editing installed opt-in", "[.][vmf][installed]")
{
  const auto* input = std::getenv("SOURCEBROOM_HANDLE_INPUT");
  REQUIRE(input);
  const auto original = readBinary(input);
  auto env = fs::TestEnvironment{};
  const auto owned = env.dir() / "handle input.vmf";
  writeBinary(owned, original);
  const auto config = MapFixtureConfig{
    .mapFormat = MapFormat::SourceVMF,
    .worldBounds = vm::bbox3d{VmfScene::PreviewWorldExtent}};
  auto fixture = MapFixture{};
  auto& map = fixture.load(owned, config);
  auto candidates = std::vector<BrushNode*>{};
  for (auto* child : map.worldNode().defaultLayer()->children())
  {
    auto* brush = dynamic_cast<BrushNode*>(child);
    if (!brush || !map.editorContext().visible(*brush))
    {
      continue;
    }
    auto cached = false;
    auto displaced = false;
    for (const auto& face : brush->brush().faces())
    {
      displaced = displaced || bool(face.sourceDisplacement());
      for (const auto entry :
           map.vmfScene()->document().entries()[face.lineNumber() - 1].children)
      {
        const auto name = map.vmfScene()->document().tokenContents(
          map.vmfScene()->document().entries()[entry].key);
        cached = cached || name == "point_data" || name == "vertices_plus";
      }
    }
    if (cached && !displaced)
    {
      candidates.push_back(brush);
    }
  }
  const auto limit = std::min(size_t{25}, candidates.size());
  auto editedCount = size_t{0};
  for (size_t i = 0; i < limit; ++i)
  {
    auto* node = candidates[i * candidates.size() / limit];
    const auto vertex = node->brush().vertexPositions().front();
    const auto transform = vm::translation_matrix(vm::vec3d{1, 2, 3});
    if (!node->brush().canTransformVertices(map.worldBounds(), {vertex}, transform))
    {
      continue;
    }
    CAPTURE(i, map.vmfScene()->nativeId(*node), node->lineNumber());
    deselectAll(map);
    selectNodes(map, {node});
    REQUIRE(transformVertices(map, {vertex}, transform).success);
    const auto edited = map.vmfScene()->serialize(map.worldNode());
    REQUIRE(edited != original);
    CHECK_NOTHROW(VmfScene::read(edited, map.worldBounds()));
    REQUIRE(map.saveAs(env.dir() / "handle edited.vmf").is_success());
    CHECK(readBinary(env.dir() / "handle edited.vmf") == edited);
    if (i == 0)
    {
      if (const auto* requested = std::getenv("SOURCEBROOM_HANDLE_OUTPUT"))
      {
        const auto output = std::filesystem::path{requested};
        REQUIRE(output.is_absolute());
        REQUIRE_FALSE(std::filesystem::exists(output));
        REQUIRE(map.saveAs(output).is_success());
        CHECK(readBinary(output) == edited);
      }
    }
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    map.redoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == edited);
    map.undoCommand();
    ++editedCount;
  }
  WARN(
    candidates.size() << " candidate world brushes, " << editedCount
                      << " native vertex edits/save/reopen/undo/redo");
  REQUIRE(editedCount > 0);
  CHECK(readBinary(input) == original);
}

// Real maps stay outside the repository: SOURCEBROOM_CLIP_INPUT names one read-only VMF.
TEST_CASE("VmfMap cached brush clipping installed opt-in", "[.][vmf][installed]")
{
  const auto* input = std::getenv("SOURCEBROOM_CLIP_INPUT");
  REQUIRE(input);
  const auto inputBytes = readBinary(input);
  const auto bounds = vm::bbox3d{VmfScene::PreviewWorldExtent};
  const auto config =
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = bounds};
  auto fixture = MapFixture{};
  auto& map = fixture.load(input, config);
  const auto& document = map.vmfScene()->document();
  auto candidates = std::vector<BrushNode*>{};
  auto indexed = std::optional<bool>{};
  for (auto* child : map.worldNode().defaultLayer()->children())
  {
    auto* brush = dynamic_cast<BrushNode*>(child);
    if (!brush)
    {
      continue;
    }
    auto schemas = std::set<std::string>{};
    auto cached = size_t{0};
    for (const auto& face : brush->brush().faces())
    {
      if (face.sourceDisplacement())
      {
        cached = 0;
        break;
      }
      for (const auto field : document.entries()[face.lineNumber() - 1].children)
      {
        const auto name = document.tokenContents(document.entries()[field].key);
        if (name == "point_data" || name == "vertices_plus")
        {
          schemas.emplace(name);
          ++cached;
        }
      }
    }
    if (cached == brush->brush().faceCount() && schemas.size() == 1)
    {
      candidates.push_back(brush);
      const auto brushIndexed = *schemas.begin() == "point_data";
      REQUIRE(indexed.value_or(brushIndexed) == brushIndexed); // One schema per map.
      indexed = brushIndexed;
    }
  }
  const auto samples = std::min(candidates.size(), size_t{25});
  REQUIRE(samples > 0);
  auto clipped = std::set<std::string>{};
  auto refused = size_t{0};
  auto reasons = std::map<std::string, size_t>{};
  for (size_t i = 0; i < samples; ++i)
  {
    auto* brush = candidates[i * candidates.size() / samples];
    const auto c = brush->brush().bounds().center();
    const auto e = brush->brush().bounds().size();
    deselectAll(map);
    selectNodes(map, {brush});
    if (
      clipBrushes(
        map,
        {brush},
        {{{c.x(), c.y(), c.z()},
          {c.x(), c.y(), c.z() + e.z()},
          {c.x(), c.y() + e.y(), c.z()}}}))
    {
      clipped.insert(map.vmfScene()->nativeId(*brush));
    }
    else
    {
      ++refused;
      // The owner gate is const; content-path refusals report "admitted by owner gate".
      try
      {
        map.vmfScene()->validateClipContents(
          *brush, NodeContents{brush->brush()}, bounds);
        ++reasons["admitted by owner gate"];
      }
      catch (const std::exception& error)
      {
        WARN(
          "refused native brush " << map.vmfScene()->nativeId(*brush) << " at binding "
                                  << brush->lineNumber() << ": " << error.what());
        auto reason = std::string{error.what()};
        const auto colon = reason.find(": ");
        reason = colon == std::string::npos ? reason : reason.substr(colon + 2);
        // Does the same brush accept a plain move? It must really be selected and
        // really move; an empty selection "moves" trivially. Undone afterwards.
        const auto start = brush->brush().bounds().min;
        if (map.selection().brushes != std::vector<BrushNode*>{brush})
        {
          ++reasons[reason + " | not selectable"];
        }
        else if (translateSelection(map, {1, 0, 0}))
        {
          const auto moved = brush->brush().bounds().min == start + vm::vec3d{1, 0, 0};
          ++reasons
            [reason + (moved ? " | move acts" : " | move reports success, no motion")];
          map.undoCommand();
        }
        else
        {
          ++reasons[reason + " | move refuses"];
        }
      }
    }
  }
  for (const auto& [reason, count] : reasons)
  {
    WARN("refusal " << count << " x " << reason);
  }
  INFO(
    candidates.size() << " uniformly cached world brushes, " << clipped.size()
                      << " clipped, " << refused << " refused");
  REQUIRE_FALSE(clipped.empty());
  const auto saved = map.vmfScene()->serialize(map.worldNode());
  checkRegeneratedCaches(saved, *indexed, clipped.size(), &clipped, bounds, &inputBytes);
  auto env = fs::TestEnvironment{};
  const auto output = env.dir() / "clipped copy.vmf";
  REQUIRE(map.saveAs(output).is_success());
  auto reopened = MapFixture{};
  auto& loaded = reopened.load(output, config);
  auto again = std::vector<Node*>{};
  for (auto* child : loaded.worldNode().defaultLayer()->children())
  {
    if (
      dynamic_cast<BrushNode*>(child)
      && clipped.contains(loaded.vmfScene()->nativeId(*child)))
    {
      again.push_back(child);
    }
  }
  REQUIRE(again.size() == clipped.size());
  selectNodes(loaded, again);
  REQUIRE(translateSelection(loaded, {1, 2, 3}));
  CHECK(readBinary(input) == inputBytes);
  WARN(
    candidates.size() << " cached world brushes, " << clipped.size() << " clipped, "
                      << refused << " refused");
}

TEST_CASE(
  "VmfMap imprecise caches move clip and rotate within a vertex tolerance", "[vmf]")
{
  const auto indexed = GENERATE(false, true);
  const auto operation = GENERATE(
    std::string{"move"},
    std::string{"far move"},
    std::string{"rotate"},
    std::string{"clip"});
  CAPTURE(indexed, operation);
  // Top face (plane 5), row 2 is corner (64,64,64): 0.02 off its plane, like the corpus.
  // "far move" puts the cube at fractional coordinates far from the origin first.
  const auto shift =
    operation == "far move" ? vm::vec3d{3001.5, -2777.25, 1024.125} : vm::vec3d{};
  const auto original =
    nativeCachedCube(indexed, 64, CacheOffset{5, 2, {0, 0, 0.02}}, shift);
  const auto corner = vm::vec3d{64, 64, 64} + shift;
  const auto config =
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}};
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "imprecise cube.vmf";
  writeBinary(input, original);
  auto fixture = MapFixture{};
  auto& map = fixture.load(input, config);
  auto& node = ramp(map);
  selectNodes(map, {&node});
  REQUIRE(map.selection().brushes == std::vector<BrushNode*>{&node});
  const auto before = node.brush().bounds();
  const auto delta =
    operation == "far move" ? vm::vec3d{0.37, -1.11, 2.5} : vm::vec3d{16, 8, 4};
  if (operation == "move" || operation == "far move")
  {
    REQUIRE(translateSelection(map, delta));
    CHECK(vm::is_equal(node.brush().bounds().min, before.min + delta, 1e-9));
  }
  else if (operation == "rotate")
  {
    REQUIRE(rotateSelection(map, {32, 32, 32}, {0, 0, 1}, vm::to_radians(90.0)));
  }
  else
  {
    REQUIRE(clipBrushes(map, {&node}, {{{32, 0, 0}, {32, 0, 64}, {32, 64, 0}}}));
  }
  const auto saved = map.vmfScene()->serialize(map.worldNode());
  REQUIRE(saved != original);
  // Rows of the top face; the imprecise one started at corner + (0, 0, 0.02).
  const auto topRows = [&] {
    const auto top = VmfDocument::parse(sideFragment(saved, "8"));
    auto rows = std::vector<vm::vec3d>{};
    for (const auto& entry : top.entries())
    {
      const auto name = top.tokenContents(entry.key);
      if (entry.value && (name == "point" || name == "v"))
      {
        auto row = std::istringstream{std::string{top.tokenContents(*entry.value)}};
        auto values = std::vector<double>{};
        for (auto value = 0.0; row >> value;)
        {
          values.push_back(value);
        }
        rows.emplace_back(
          values[values.size() - 3], values[values.size() - 2], values.back());
      }
    }
    return rows;
  };
  if (operation == "move" || operation == "far move")
  {
    // A pure move carries the precise point (z + 0.02), not the plane vertex.
    const auto target = corner + delta + vm::vec3d{0, 0, 0.02};
    CHECK(std::ranges::any_of(topRows(), [&](const auto& row) {
      return vm::is_equal(row, target, 1e-9);
    }));
  }
  if (operation == "rotate")
  {
    // Any other motion writes the plane vertex on every axis: no row keeps an old error.
    const auto& face = node.brush().face(*node.brush().findFace(vm::vec3d{0, 0, 1}));
    const auto polygon = face.vertexPositions();
    for (const auto& row : topRows())
    {
      CHECK(std::ranges::any_of(polygon, [&](const auto& vertex) {
        return vm::is_equal(row, vertex, 1e-9);
      }));
    }
  }
  if (operation == "move")
  {
    const auto top = VmfDocument::parse(sideFragment(saved, "8"));
    auto carried = false;
    for (const auto& entry : top.entries())
    {
      const auto name = top.tokenContents(entry.key);
      if (entry.value && (name == "point" || name == "v"))
      {
        auto row = std::istringstream{std::string{top.tokenContents(*entry.value)}};
        auto values = std::vector<double>{};
        for (auto value = 0.0; row >> value;)
        {
          values.push_back(value);
        }
        const auto* xyz = values.data() + values.size() - 3;
        carried =
          carried || (xyz[0] == 80 && xyz[1] == 72 && std::abs(xyz[2] - 68.02) < 1e-9);
      }
    }
    CHECK(carried);
  }
  else if (operation == "clip")
  {
    checkRegeneratedCaches(saved, indexed, 1);
  }
  const auto output = env.dir() / "imprecise edited.vmf";
  REQUIRE(map.saveAs(output).is_success());
  auto reopened = MapFixture{};
  auto& loaded = reopened.load(output, config);
  selectNodes(loaded, {&ramp(loaded)});
  REQUIRE(translateSelection(loaded, {1, 2, 3})); // Revalidates every cached row.
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  CHECK(readBinary(input) == original);
}

TEST_CASE("VmfMap unmatched caches carry exactly but refuse guessed shape edits", "[vmf]")
{
  const auto size = GENERATE(64.0, 2.0);
  CAPTURE(size);
  // The same scale-local boundary applies to large and small brushes.
  const auto accepted = size / 4 - 0.1;
  const auto refused = size / 4 + 0.1;
  const auto config =
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}};
  auto env = fs::TestEnvironment{};
  for (const auto deviation : {accepted, refused})
  {
    CAPTURE(deviation);
    const auto original =
      nativeCachedCube(true, size, CacheOffset{5, 2, {0, 0, deviation}});
    const auto input = env.dir() / ("deviation " + std::to_string(deviation) + ".vmf");
    writeBinary(input, original);
    auto fixture = MapFixture{};
    auto& map = fixture.load(input, config);
    auto& node = ramp(map);
    selectNodes(map, {&node});
    REQUIRE(map.selection().brushes == std::vector<BrushNode*>{&node});
    REQUIRE(translateSelection(map, {1, 0, 0}));
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    const auto count = map.modificationCount();
    CHECK(addVertex(map, {size / 2, size / 2, size + 16}) == (deviation == accepted));
    CHECK(map.modificationCount() == count + (deviation == accepted ? 1 : 0));
    if (deviation == refused)
    {
      CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    }
  }
}

TEST_CASE("VmfMap entity hidden solids do not block world geometry edits", "[vmf]")
{
  const auto withEntity = [](const std::string& hidden) {
    auto source = nativeCachedCube(true);
    // Brush entity holding a hidden solid, as in four of the owner's maps.
    return source + "entity { \"id\" \"300\" \"classname\" \"func_detail\" hidden { "
           + hidden + " } editor { \"color\" \"0 180 0\" } }\r\n";
  };
  const auto cube = nativeCachedCube(true);
  const auto solid = VmfDocument::parse(nativeFragment(cube, "2"));
  auto ids = std::vector<VmfValueEdit>{};
  for (size_t i = 0; i < solid.entries().size(); ++i)
  {
    const auto& entry = solid.entries()[i];
    if (entry.value && solid.tokenContents(entry.key) == "id")
    {
      const auto id = std::stoull(std::string{solid.tokenContents(*entry.value)});
      ids.push_back({i, '"' + std::to_string(id + 100) + '"'});
    }
  }
  const auto original = withEntity(solid.serialize(ids));
  const auto config =
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}};
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "entity hidden.vmf";
  writeBinary(input, original);
  auto fixture = MapFixture{};
  auto& map = fixture.load(input, config);
  auto* node = dynamic_cast<BrushNode*>(&nativeNode(map, "2"));
  REQUIRE(node);
  selectNodes(map, {node});
  REQUIRE(map.selection().brushes == std::vector<BrushNode*>{node});
  REQUIRE(translateSelection(map, {8, 0, 0}));
  REQUIRE(clipBrushes(map, {node}, {{{32, 0, 0}, {32, 0, 64}, {32, 64, 0}}}));
  const auto saved = map.vmfScene()->serialize(map.worldNode());
  CHECK(nativeFragment(saved, "300") == nativeFragment(original, "300"));
  map.undoCommand();
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);

  // Anything else in that hidden block stays an unknown attachment (or unloadable).
  const auto foreign = withEntity("foreign { key value }");
  const auto refuses = [&] {
    try
    {
      auto scene = VmfScene::read(foreign, vm::bbox3d{4096});
      for (auto* child : scene.world().defaultLayer()->children())
      {
        if (
          auto* brush = dynamic_cast<BrushNode*>(child);
          brush && scene.nativeId(*brush) == "2")
        {
          auto moved = brush->brush();
          REQUIRE(moved
                    .transform(
                      vm::bbox3d{4096}, vm::translation_matrix(vm::vec3d{8, 0, 0}), true)
                    .is_success());
          scene.validateContents(
            *brush, NodeContents{std::move(moved)}, vm::bbox3d{4096});
          return false;
        }
      }
      return false;
    }
    catch (const std::invalid_argument&)
    {
      return true;
    }
  };
  CHECK(refuses());
}

TEST_CASE("VmfMap partial or mixed caches refuse clip and mirror atomically", "[vmf]")
{
  const auto kind = GENERATE(std::string{"partial"}, std::string{"mixed"});
  CAPTURE(kind);
  auto original = nativeCachedCube(true);
  const auto side = sideFragment(original, "3");
  const auto start = side.find("point_data");
  REQUIRE(start != std::string::npos);
  auto changed = side;
  if (kind == "partial")
  {
    changed.erase(start, side.rfind('}', side.size() - 2) - start + 1);
  }
  else
  {
    changed.replace(
      start,
      side.rfind('}', side.size() - 2) - start + 1,
      R"(vertices_plus { "v" "0 0 0" "v" "0 64 0" "v" "0 64 64" "v" "0 0 64" })");
  }
  original.replace(original.find(side), side.size(), changed);
  const auto config =
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}};
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "uneven cube.vmf";
  writeBinary(input, original);
  const auto withAttempts = [&](const bool attempt) {
    auto fixture = MapFixture{};
    auto& map = fixture.load(input, config);
    auto& node = ramp(map);
    selectNodes(map, {&node});
    REQUIRE(translateSelection(map, {8, 0, 0})); // Control: the caches are valid input.
    map.undoCommand();
    if (attempt)
    {
      const auto count = map.modificationCount();
      const auto positions = filePositions(map);
      CHECK_FALSE(clipBrushes(map, {&node}, {{{32, 0, 0}, {32, 0, 64}, {32, 64, 0}}}));
      CHECK_FALSE(
        clipBrushesBoth(map, {&node}, {{{32, 0, 0}, {32, 0, 64}, {32, 64, 0}}}));
      CHECK_FALSE(flipSelection(map, {32, 32, 32}, vm::axis::x));
      CHECK(map.modificationCount() == count);
      CHECK(filePositions(map) == positions);
      CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    }
    deselectAll(map);
    REQUIRE(createBrush(map, nativeCubePoints())); // Allocates object and side IDs.
    return map.vmfScene()->serialize(map.worldNode());
  };
  CHECK(withAttempts(true) == withAttempts(false));
  CHECK(readBinary(input) == original);
}

TEST_CASE("VmfMap Hammer++ root settings acted atomic controls", "[vmf]")
{
  const auto fault = GENERATE(-1, 0, 1, 2, 3);
  auto settings = std::string{R"(palette_plus { color0 "0 128 255" }
colorcorrection_plus { name0 "" weight0 "+0.2500" }
bgimages_plus { })"};
  if (fault == 0)
  {
    settings += "unknown_plus {}";
  }
  if (fault == 1)
  {
    settings += "light_plus { future_field 0 }";
  }
  if (fault == 2)
  {
    settings += R"(light_plus { texlight "synthetic/light" })";
  }
  if (fault == 3)
  {
    settings += "palette_plus 0";
  }
  const auto source = nativeRamp(false) + settings;
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "settings.vmf";
  writeBinary(input, source);
  auto fixture = MapFixture{};
  const auto config =
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}};
  auto& map = fixture.load(input, config);
  auto& node = ramp(map);
  const auto oldBrush = node.brush();
  auto* second = map.worldNode().defaultLayer()->children().back();
  REQUIRE(second != &node);
  REQUIRE(dynamic_cast<EntityNode*>(second));
  const auto oldSecond = static_cast<EntityNode*>(second)->entity();
  const auto nativeId = map.vmfScene()->nativeId(node);
  selectNodes(map, {&node, second});
  const auto selection = map.selection().nodes;
  const auto history = map.undoCommandName();
  const auto count = map.modificationCount();
  REQUIRE(map.vmfScene()->serialize(map.worldNode()) == source);
  if (fault < 0)
  {
    REQUIRE(translateSelection(map, {16, 8, 4}));
    CHECK(node.brush() != oldBrush);
    CHECK(static_cast<EntityNode*>(second)->entity() != oldSecond);
    CHECK(map.modificationCount() == count + 1);
    const auto saved = map.vmfScene()->serialize(map.worldNode());
    CHECK(saved.ends_with(settings));
    REQUIRE(map.saveAs(env.dir() / "saved.vmf").is_success());
    auto reopened = MapFixture{};
    auto& loaded = reopened.load(env.dir() / "saved.vmf", config);
    selectNodes(loaded, {&ramp(loaded)});
    REQUIRE(translateSelection(loaded, {1, 2, 3}));
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
    map.redoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == saved);
  }
  else
  {
    CHECK_FALSE(translateSelection(map, {16, 8, 4}));
    CHECK(node.brush() == oldBrush);
    CHECK(static_cast<EntityNode*>(second)->entity() == oldSecond);
    CHECK(map.modificationCount() == count);
    CHECK(map.undoCommandName() == history);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  }
  CHECK(map.selection().nodes == selection);
  CHECK(map.vmfScene()->nativeId(node) == nativeId);
  CHECK(readBinary(input) == source);
}

TEST_CASE("VmfMap point_data installed history opt-in", "[.][vmf][installed]")
{
  const auto* input = std::getenv("SOURCEBROOM_NATIVE_EDIT_INPUT");
  const auto* requestedEntry = std::getenv("SOURCEBROOM_NATIVE_EDIT_ENTRY");
  const auto* variant = std::getenv("SOURCEBROOM_NATIVE_EDIT_VARIANT");
  REQUIRE(input);
  REQUIRE(requestedEntry);
  const auto bounds = vm::bbox3d{VmfScene::PreviewWorldExtent};
  const auto original = readBinary(input);
  auto identityScene = VmfScene::read(original, bounds);
  auto nativeId = std::string{};
  const auto identity = [&](const auto& self, const Node& node) -> void {
    if (node.lineNumber() == std::stoull(requestedEntry) + 1)
    {
      REQUIRE(dynamic_cast<const BrushNode*>(&node));
      nativeId = identityScene.nativeId(node);
    }
    for (const auto* child : node.children())
    {
      self(self, *child);
    }
  };
  identity(identity, identityScene.world());
  REQUIRE_FALSE(nativeId.empty());
  auto inputs = std::vector<std::filesystem::path>{input};
  if (variant)
  {
    inputs.emplace_back(variant);
  }
  auto env = fs::TestEnvironment{};
  for (size_t i = 0; i < inputs.size(); ++i)
  {
    const auto bytes = readBinary(inputs[i]);
    auto fixture = MapFixture{};
    const auto config =
      MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = bounds};
    auto& map = fixture.load(inputs[i], config);
    auto* selected = static_cast<BrushNode*>(nullptr);
    const auto find = [&](const auto& self, Node& node) -> void {
      if (
        const auto* brush = dynamic_cast<const BrushNode*>(&node);
        brush && map.vmfScene()->nativeId(*brush) == nativeId)
      {
        REQUIRE_FALSE(selected);
        selected = dynamic_cast<BrushNode*>(&node);
      }
      for (auto* child : node.children())
      {
        self(self, *child);
      }
    };
    find(find, map.worldNode());
    INFO("Input variant index " << i << "; native solid " << nativeId);
    REQUIRE(selected);
    auto diagnostic = selected->brush();
    REQUIRE(
      diagnostic.transform(bounds, vm::translation_matrix(vm::vec3d{16, 8, 4}), true)
        .is_success());
    auto rootSchema = std::string{};
    if (i != 0)
    {
      const auto& document = map.vmfScene()->document();
      for (const auto root : document.roots())
      {
        const auto name =
          std::string{document.tokenContents(document.entries()[root].key)};
        if (name.ends_with("_plus"))
        {
          rootSchema += name + '\n';
          for (const auto field : document.entries()[root].children)
          {
            const auto& entry = document.entries()[field];
            rootSchema += "  " + std::string{document.tokenContents(entry.key)};
            if (entry.value)
            {
              auto scalarInput =
                std::istringstream{std::string{document.tokenContents(*entry.value)}};
              auto n = double{};
              auto count = size_t{};
              while (scalarInput >> n)
              {
                ++count;
              }
              rootSchema +=
                " scalar numeric-components=" + std::to_string(count)
                + (document.tokenContents(*entry.value).empty() ? " empty" : " nonempty");
            }
            else
            {
              rootSchema += " BLOCK";
            }
            rootSchema += '\n';
          }
        }
      }
    }
    INFO("Root schema:" << '\n' << rootSchema);
    REQUIRE_NOTHROW(
      map.vmfScene()->validateContents(*selected, NodeContents{diagnostic}, bounds));
    const auto oldBounds = selected->brush().bounds();
    selectNodes(map, {selected});
    const auto count = map.modificationCount();
    REQUIRE(translateSelection(map, {16, 8, 4}));
    CHECK(
      vm::is_equal(
        selected->brush().bounds().min, oldBounds.min + vm::vec3d{16, 8, 4}, 1e-8));
    CHECK(map.modificationCount() == count + 1);
    const auto saved = map.vmfScene()->serialize(map.worldNode());
    REQUIRE(saved != bytes);
    const auto output = env.dir() / ("saved-" + std::to_string(i) + ".vmf");
    REQUIRE(map.saveAs(output).is_success());
    CHECK(readBinary(output) == saved);
    auto reopened = MapFixture{};
    auto& loaded = reopened.load(output, config);
    CHECK(loaded.vmfScene()->serialize(loaded.worldNode()) == saved);
    auto* reopenedSubject = static_cast<BrushNode*>(nullptr);
    const auto findReopened = [&](const auto& self, Node& node) -> void {
      if (
        auto* candidate = dynamic_cast<BrushNode*>(&node);
        candidate && loaded.vmfScene()->nativeId(*candidate) == nativeId)
      {
        REQUIRE_FALSE(reopenedSubject);
        reopenedSubject = candidate;
      }
      for (auto* child : node.children())
      {
        self(self, *child);
      }
    };
    findReopened(findReopened, loaded.worldNode());
    REQUIRE(reopenedSubject);
    const auto reopenedBefore = reopenedSubject->brush();
    selectNodes(loaded, {reopenedSubject});
    REQUIRE(translateSelection(loaded, {1, 2, 3}));
    REQUIRE(reopenedSubject->brush() != reopenedBefore);
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == bytes);
    map.redoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == saved);
    CHECK(readBinary(inputs[i]) == bytes);
  }
}

TEST_CASE("VmfMap coupled polygon displacement history and atomic refusal", "[vmf]")
{
  const auto indexed = GENERATE(false, true);
  const auto polygon =
    indexed
      ? std::
          string{R"(point_data { numpts 4 point "2 64.00 64 64" point "0 0.00 0 64" point "3 64 0 64" point "1 0 64 64" })"}
      : std::string{
          R"(vertices_plus { v "64.00 64 64" v "64 0 64" v "0.00 0 64" v "0 64 64" })"};
  const auto config =
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}};
  SECTION("proper similarity saves and continues with an acted reopened edit")
  {
    const auto operation = GENERATE(0, 1, 2);
    const auto source = nativeDisplacementRoom(polygon);
    auto env = fs::TestEnvironment{};
    const auto input = env.dir() / "coupled.vmf";
    const auto output = env.dir() / "saved.vmf";
    writeBinary(input, source);
    auto fixture = MapFixture{};
    auto& map = fixture.load(input, config);
    auto& node = ramp(map);
    auto* second =
      dynamic_cast<EntityNode*>(map.worldNode().defaultLayer()->children().back());
    REQUIRE(second);
    const auto before = node.brush();
    const auto oldEntity = second->entity();
    const auto nativeId = map.vmfScene()->nativeId(node);
    selectNodes(map, {&node, second});
    const auto selection = map.selection().nodes;
    const auto count = map.modificationCount();
    const auto transform = operation == 0 ? vm::translation_matrix(vm::vec3d{16, 8, 4})
                           : operation == 1
                             ? vm::rotation_matrix(vm::vec3d{1, 0, 0}, 0.37)
                             : vm::scaling_matrix(vm::vec3d{2, 2, 2});
    if (operation == 0)
    {
      REQUIRE(translateSelection(map, {16, 8, 4}));
    }
    else if (operation == 1)
    {
      REQUIRE(rotateSelection(map, {0, 0, 0}, {1, 0, 0}, 0.37));
    }
    else
    {
      REQUIRE(scaleSelection(map, {0, 0, 0}, {2, 2, 2}));
    }
    REQUIRE(node.brush() != before);
    REQUIRE(second->entity() != oldEntity);
    const auto& oldMesh =
      *before.face(*before.findFace(vm::vec3d{0, 0, 1})).sourceDisplacement();
    auto meshes = size_t{0};
    for (const auto& face : node.brush().faces())
    {
      if (const auto& mesh = face.sourceDisplacement())
      {
        ++meshes;
        REQUIRE(mesh->baseTransformFrom(oldMesh));
        CHECK(*mesh->baseTransformFrom(oldMesh) == transform);
        for (size_t i = 0; i < oldMesh.positions().size(); ++i)
        {
          CHECK(
            vm::is_equal(
              mesh->positions()[i], transform * oldMesh.positions()[i], 0.000001));
        }
      }
    }
    CHECK(meshes == 1);
    CHECK(map.modificationCount() == count + 1);
    CHECK(map.modified());
    const auto saved = map.vmfScene()->serialize(map.worldNode());
    REQUIRE(saved != source);
    const auto ids = [](const std::string& bytes) {
      const auto document = VmfDocument::parse(bytes);
      auto result = std::vector<std::string>{};
      for (const auto& entry : document.entries())
      {
        if (entry.value && document.tokenContents(entry.key) == "id")
        {
          result.emplace_back(document.tokenContents(*entry.value));
        }
      }
      return result;
    };
    CHECK(ids(saved) == ids(source));
    REQUIRE(map.saveAs(output).is_success());
    CHECK_FALSE(map.modified());
    CHECK(readBinary(output) == saved);
    auto reopened = MapFixture{};
    auto& loaded = reopened.load(output, config);
    auto& next = ramp(loaded);
    CHECK(loaded.vmfScene()->nativeId(next) == nativeId);
    const auto nextBefore = next.brush();
    selectNodes(loaded, {&next});
    REQUIRE(translateSelection(loaded, {1, 2, 3}));
    REQUIRE(next.brush() != nextBefore);
    CHECK(loaded.vmfScene()->serialize(loaded.worldNode()) != saved);
    const auto history = map.undoCommandName();
    const auto afterCount = map.modificationCount();
    const auto dirty = map.modified();
    auto shear = vm::mat4x4d::identity();
    shear[1][0] = 0.25;
    CHECK_FALSE(scaleSelection(map, {0, 0, 0}, {2, 1, 1}));
    CHECK_FALSE(flipSelection(map, {0, 0, 0}, vm::axis::x));
    CHECK_FALSE(transformSelection(map, "Coupled shear refusal", shear));
    CHECK_FALSE(transformSelection(
      map,
      "Unclassified coupled rotation",
      vm::rotation_matrix(vm::vec3d{0, 0, 1}, 0.37)));
    CHECK(map.modificationCount() == afterCount);
    CHECK(map.modified() == dirty);
    CHECK(map.undoCommandName() == history);
    CHECK(map.selection().nodes == selection);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == saved);
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
    CHECK(node.brush() == before);
    CHECK(second->entity() == oldEntity);
    map.redoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == saved);
    CHECK(map.selection().nodes == selection);
    CHECK(map.vmfScene()->nativeId(node) == nativeId);
    CHECK(readBinary(input) == source);
  }
  SECTION("invalid batch preserves an independent entity and all history state")
  {
    const auto fault = GENERATE(0, 1, 2);
    auto source = nativeDisplacementRoom(polygon);
    if (fault == 0)
    {
      const auto cacheStart = source.find(polygon);
      REQUIRE(cacheStart != std::string::npos);
      // A genuinely malformed tuple must still refuse a pure translation.
      // A merely stale coordinate can be carried exactly without association.
      const auto row =
        indexed ? std::string{"\"1 0 64 64\""} : std::string{"\"0 64 64\""};
      source.replace(
        source.find(row, cacheStart),
        row.size(),
        indexed ? "\"1 nan 64 64\"" : "\"nan 64 64\"");
    }
    if (fault == 1)
    {
      source += "future_root { value opaque }";
    }
    if (fault == 2)
    {
      source += R"(entity { id 20 classname info_overlay sides "8" })";
    }
    auto env = fs::TestEnvironment{};
    const auto input = env.dir() / "refusal.vmf";
    writeBinary(input, source);
    auto fixture = MapFixture{};
    auto& map = fixture.load(input, config);
    auto* subject =
      dynamic_cast<BrushNode*>(map.worldNode().defaultLayer()->children().front());
    REQUIRE(subject);
    auto& node = *subject;
    auto* second = static_cast<EntityNode*>(nullptr);
    for (auto* child : map.worldNode().defaultLayer()->children())
    {
      if (
        auto* entity = dynamic_cast<EntityNode*>(child);
        entity && map.vmfScene()->nativeId(*entity) == "9")
      {
        second = entity;
      }
    }
    REQUIRE(second);
    const auto before = node.brush();
    const auto oldEntity = second->entity();
    const auto nativeId = map.vmfScene()->nativeId(node);
    selectNodes(map, {second, &node});
    const auto selection = map.selection().nodes;
    const auto count = map.modificationCount();
    const auto history = map.undoCommandName();
    const auto dirty = map.modified();
    CHECK_FALSE(translateSelection(map, {16, 8, 4}));
    CHECK(node.brush() == before);
    CHECK(second->entity() == oldEntity);
    CHECK(map.modificationCount() == count);
    CHECK(map.modified() == dirty);
    CHECK(map.undoCommandName() == history);
    CHECK(map.selection().nodes == selection);
    CHECK(map.vmfScene()->nativeId(node) == nativeId);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
    CHECK(readBinary(input) == source);
  }
}

TEST_CASE("VmfMap polygon cache ordinary ownership lifecycle", "[vmf]")
{
  const auto schema = GENERATE(0, 1, 2);
  const auto moved = GENERATE(false, true);
  const auto polygon =
    schema == 0 ? std::string{}
    : schema == 1
      ? std::
          string{R"(point_data { numpts 4 point "2 64.00 64 64" point "0 0.00 0 64" point "3 64 0 64" point "1 0 64 64" })"}
      : std::string{
          R"(vertices_plus { v "64.00 64 64" v "64 0 64" v "0.00 0 64" v "0 64 64" })"};
  auto source = nativeDisplacementRoom(polygon);
  const auto displacement = test::displacementBlock();
  source.erase(source.find(displacement), displacement.size());
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "ownership.vmf";
  const auto output = env.dir() / "saved.vmf";
  writeBinary(input, source);
  auto fixture = MapFixture{};
  const auto config =
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}};
  auto& map = fixture.load(input, config);
  auto& original = ramp(map);
  deselectAll(map);
  selectNodes(map, {&original});
  if (moved)
  {
    REQUIRE(translateSelection(map, {16, 8, 4}));
  }
  const auto beforeOwnership = map.vmfScene()->serialize(map.worldNode());
  SECTION("duplicate clone move repeated duplicate delete save reopen and history")
  {
    const auto count = map.worldNode().defaultLayer()->childCount();
    duplicateSelectedNodes(map);
    REQUIRE(map.worldNode().defaultLayer()->childCount() == count + 1);
    REQUIRE(map.selection().brushes.size() == 1);
    auto* clone = map.selection().brushes.front();
    REQUIRE(clone != &original);
    const auto cloneId = map.vmfScene()->nativeId(*clone);
    CHECK(cloneId != map.vmfScene()->nativeId(original));
    REQUIRE(translateSelection(map, {8, 4, 2}));
    duplicateSelectedNodes(map);
    REQUIRE(map.worldNode().defaultLayer()->childCount() == count + 2);
    REQUIRE(map.selection().brushes.front() != clone);
    CHECK(map.vmfScene()->nativeId(*map.selection().brushes.front()) != cloneId);
    REQUIRE(removeSelectedNodes(map));
    CHECK(map.worldNode().defaultLayer()->childCount() == count + 1);
    const auto saved = map.vmfScene()->serialize(map.worldNode());
    REQUIRE(saved != beforeOwnership);
    REQUIRE(map.saveAs(output).is_success());
    REQUIRE(map.saveAs(env.dir() / "again.vmf").is_success());
    CHECK(readBinary(output) == readBinary(env.dir() / "again.vmf"));
    if (schema != 0)
    {
      CHECK(
        nativeFragment(saved, "2").find(moved ? "80 72 68" : "64.00 64 64")
        != std::string::npos);
    }
    auto reopened = MapFixture{};
    auto& loaded = reopened.load(output, config);
    auto& subject = nativeNode(loaded, cloneId);
    deselectAll(loaded);
    selectNodes(loaded, {&subject});
    duplicateSelectedNodes(loaded);
    REQUIRE(loaded.worldNode().defaultLayer()->childCount() == count + 2);
    REQUIRE(removeSelectedNodes(loaded));
    CHECK(loaded.vmfScene()->serialize(loaded.worldNode()) == saved);
    deselectAll(map);
    selectNodes(map, {clone});
    REQUIRE(removeSelectedNodes(map));
    CHECK(map.vmfScene()->serialize(map.worldNode()) == beforeOwnership);
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == saved);
    map.redoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == beforeOwnership);
  }
  SECTION("delete original and undo redo preserve exact source ownership")
  {
    REQUIRE(removeSelectedNodes(map));
    CHECK(map.worldNode().defaultLayer()->childCount() == 1);
    const auto deleted = map.vmfScene()->serialize(map.worldNode());
    REQUIRE(deleted != beforeOwnership);
    REQUIRE(map.saveAs(output).is_success());
    auto reopened = MapFixture{};
    auto& loaded = reopened.load(output, config);
    CHECK(loaded.worldNode().defaultLayer()->childCount() == 1);
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == beforeOwnership);
    map.redoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == deleted);
  }
  while (map.canUndoCommand())
  {
    map.undoCommand();
  }
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  CHECK(readBinary(input) == source);
}

TEST_CASE("VmfMap polygon cache closed brush entity ownership", "[vmf]")
{
  const auto indexed = GENERATE(false, true);
  const auto reduced = GENERATE(false, true);
  const auto polygon =
    indexed
      ? std::
          string{R"(point_data { numpts 4 point "2 64.00 64 64" point "0 0.00 0 64" point "3 64 0 64" point "1 0 64 64" })"}
      : std::string{
          R"(vertices_plus { v "64.00 64 64" v "64 0 64" v "0.00 0 64" v "0 64 64" })"};
  const auto source = nativePolygonEntity(polygon);
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "owner.vmf";
  const auto output = env.dir() / "saved.vmf";
  writeBinary(input, source);
  auto fixture = MapFixture{};
  const auto config =
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}};
  auto& map = fixture.load(input, config);
  auto& owner = nativeNode(map, "10");
  REQUIRE(owner.childCount() == 2);
  deselectAll(map);
  selectNodes(map, {&owner});
  REQUIRE(translateSelection(map, {16, 8, 4}));
  if (reduced)
  {
    deselectAll(map);
    selectNodes(map, {owner.children().back()});
    REQUIRE(removeSelectedNodes(map));
    REQUIRE(owner.childCount() == 1);
  }
  const auto beforeOwnership = map.vmfScene()->serialize(map.worldNode());
  // A selected child duplicates into a partial copy of its ordinary owner.
  deselectAll(map);
  selectNodes(map, {owner.children().front()});
  duplicateSelectedNodes(map);
  REQUIRE(owner.childCount() == (reduced ? 1u : 2u));
  REQUIRE(map.worldNode().defaultLayer()->childCount() == 3);
  REQUIRE(map.selection().nodes.front()->parent() != &owner);
  REQUIRE(removeSelectedNodes(map));
  CHECK(map.vmfScene()->serialize(map.worldNode()) == beforeOwnership);
  auto fresh = std::make_unique<BrushNode>(
    static_cast<BrushNode*>(owner.children().front())->brush());
  for (const auto& face : fresh->brush().faces())
  {
    face.setFilePosition(0, 0);
  }
  REQUIRE_NOTHROW(map.vmfScene()->validateAdditions(owner, {fresh.get()}, false));
  const auto added = addNodes(map, {{&owner, {fresh.release()}}});
  REQUIRE(added.size() == 1);
  REQUIRE(owner.childCount() == (reduced ? 2u : 3u));
  const auto freshId = map.vmfScene()->nativeId(*added.front());
  const auto withFresh = map.vmfScene()->serialize(map.worldNode());
  CHECK(nativeFragment(withFresh, freshId).find("point_data") == std::string::npos);
  CHECK(nativeFragment(withFresh, freshId).find("vertices_plus") == std::string::npos);
  const auto withFreshDocument = VmfDocument::parse(withFresh);
  CHECK(
    std::count_if(
      withFreshDocument.entries().begin(),
      withFreshDocument.entries().end(),
      [&](const auto& entry) {
        const auto name = withFreshDocument.tokenContents(entry.key);
        return entry.isBlock() && (name == "point_data" || name == "vertices_plus");
      })
    == (reduced ? 1 : 2));
  const auto freshOutput = env.dir() / "fresh-parent.vmf";
  REQUIRE(map.saveAs(freshOutput).is_success());
  auto freshReopened = MapFixture{};
  auto& freshLoaded = freshReopened.load(freshOutput, config);
  auto& freshSubject = nativeNode(freshLoaded, freshId);
  selectNodes(freshLoaded, {&freshSubject});
  REQUIRE(translateSelection(freshLoaded, {1, 2, 3}));
  const auto continuedFresh = freshLoaded.vmfScene()->serialize(freshLoaded.worldNode());
  REQUIRE(removeSelectedNodes(freshLoaded));
  const auto removedFresh = freshLoaded.vmfScene()->serialize(freshLoaded.worldNode());
  CHECK(nativeFragment(removedFresh, "2") == nativeFragment(beforeOwnership, "2"));
  freshLoaded.undoCommand();
  CHECK(freshLoaded.vmfScene()->serialize(freshLoaded.worldNode()) == continuedFresh);
  freshLoaded.undoCommand();
  CHECK(freshLoaded.vmfScene()->serialize(freshLoaded.worldNode()) == withFresh);
  freshLoaded.redoCommand();
  freshLoaded.redoCommand();
  CHECK(freshLoaded.vmfScene()->serialize(freshLoaded.worldNode()) == removedFresh);
  deselectAll(map);
  selectNodes(map, added);
  REQUIRE(translateSelection(map, {1, 2, 3}));
  const auto movedFresh = map.vmfScene()->serialize(map.worldNode());
  REQUIRE(movedFresh != withFresh);
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == withFresh);
  map.redoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == movedFresh);
  REQUIRE(removeSelectedNodes(map));
  CHECK(map.vmfScene()->serialize(map.worldNode()) == beforeOwnership);
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == movedFresh);
  map.redoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == beforeOwnership);
  deselectAll(map);
  selectNodes(map, {&owner});
  duplicateSelectedNodes(map);
  REQUIRE(map.worldNode().defaultLayer()->childCount() == 3);
  auto* clone = map.selection().nodes.front();
  if (dynamic_cast<BrushNode*>(clone))
  {
    clone = clone->parent();
  }
  REQUIRE(dynamic_cast<EntityNode*>(clone));
  REQUIRE(clone != &owner);
  REQUIRE(clone->childCount() == owner.childCount());
  const auto cloneId = map.vmfScene()->nativeId(*clone);
  REQUIRE(translateSelection(map, {8, 4, 2}));
  duplicateSelectedNodes(map);
  REQUIRE(map.worldNode().defaultLayer()->childCount() == 4);
  REQUIRE(removeSelectedNodes(map));
  const auto saved = map.vmfScene()->serialize(map.worldNode());
  REQUIRE(map.saveAs(output).is_success());
  REQUIRE(map.saveAs(env.dir() / "again.vmf").is_success());
  CHECK(readBinary(output) == readBinary(env.dir() / "again.vmf"));
  auto reopened = MapFixture{};
  auto& loaded = reopened.load(output, config);
  auto& next = nativeNode(loaded, cloneId);
  deselectAll(loaded);
  selectNodes(loaded, {&next});
  REQUIRE(translateSelection(loaded, {1, 2, 3}));
  duplicateSelectedNodes(loaded);
  REQUIRE(loaded.worldNode().defaultLayer()->childCount() == 4);
  REQUIRE(removeSelectedNodes(loaded));
  deselectAll(loaded);
  selectNodes(loaded, {&next});
  REQUIRE(removeSelectedNodes(loaded));
  deselectAll(map);
  selectNodes(map, {clone});
  REQUIRE(removeSelectedNodes(map));
  CHECK(map.vmfScene()->serialize(map.worldNode()) == beforeOwnership);
  deselectAll(map);
  selectNodes(map, {&owner});
  REQUIRE(removeSelectedNodes(map));
  REQUIRE(map.worldNode().defaultLayer()->childCount() == 1);
  const auto deleted = map.vmfScene()->serialize(map.worldNode());
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == beforeOwnership);
  map.redoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == deleted);
  while (map.canUndoCommand())
  {
    map.undoCommand();
  }
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  CHECK(readBinary(input) == source);
}

TEST_CASE("VmfMap polygon cache closed owner invalid batch is atomic", "[vmf]")
{
  const auto indexed = GENERATE(false, true);
  const auto fault = GENERATE(0, 1, 2, 3, 4, 5, 6, 7);
  auto polygon =
    indexed
      ? std::
          string{R"(point_data { numpts 4 point "2 64 64 64" point "0 0 0 64" point "3 64 0 64" point "1 0 64 64" })"}
      : std::string{
          R"(vertices_plus { v "64 64 64" v "64 0 64" v "0 0 64" v "0 64 64" })"};
  if (fault == 2)
  {
    polygon += test::displacementBlock();
  }
  if (fault == 4)
  {
    // Beyond the quarter-gap correspondence bound.
    polygon.replace(polygon.find("0 64 64"), 7, "33 64 64");
  }
  auto source = nativePolygonEntity(polygon);
  if (fault == 0)
  {
    source.insert(source.rfind('}'), "future_owner_payload {} ");
  }
  if (fault == 1)
  {
    const auto at = source.find("smoothing_groups", source.find("entity { id 10"));
    source.insert(at, "future_side_payload {} ");
  }
  if (fault == 3)
  {
    source.replace(source.find("func_detail"), 11, "func_instance");
  }
  const auto cacheName =
    indexed ? std::string{"point_data"} : std::string{"vertices_plus"};
  if (fault == 5)
  {
    source.insert(source.rfind('}'), cacheName + " invalid ");
  }
  if (fault == 6)
  {
    source.insert(source.rfind('}'), "editor { " + polygon + " } ");
  }
  if (fault == 7)
  {
    const auto at = source.find("side {", source.find("entity { id 10"));
    source.insert(at, cacheName + " invalid ");
  }
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "invalid-owner.vmf";
  writeBinary(input, source);
  auto fixture = MapFixture{};
  const auto config =
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}};
  auto& map = fixture.load(input, config);
  auto& owner = nativeNode(map, "10");
  auto& marker = nativeNode(map, "9");
  deselectAll(map);
  selectNodes(map, {&marker, &owner});
  const auto selection = map.selection().nodes;
  const auto positions = filePositions(map);
  const auto count = map.modificationCount();
  const auto history = map.undoCommandName();
  const auto dirty = map.modified();
  duplicateSelectedNodes(map);
  CHECK(map.worldNode().defaultLayer()->childCount() == 2);
  CHECK_FALSE(removeSelectedNodes(map));
  auto fresh = std::make_unique<BrushNode>(
    static_cast<BrushNode*>(owner.children().front())->brush());
  for (const auto& face : fresh->brush().faces())
  {
    face.setFilePosition(0, 0);
  }
  CHECK(addNodes(map, {{&owner, {fresh.release()}}}).empty());
  CHECK(map.selection().nodes == selection);
  CHECK(filePositions(map) == positions);
  CHECK(map.modificationCount() == count);
  CHECK(map.undoCommandName() == history);
  CHECK(map.modified() == dirty);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  deselectAll(map);
  selectNodes(map, {&marker});
  duplicateSelectedNodes(map);
  REQUIRE(map.selection().nodes.front() != &marker);
  CHECK(map.vmfScene()->nativeId(*map.selection().nodes.front()) == "12");
  CHECK(readBinary(input) == source);
}

TEST_CASE("VmfMap polygon ownership retains matched plain reference policy", "[vmf]")
{
  const auto schema = GENERATE(0, 1, 2);
  const auto root = GENERATE(false, true);
  const auto polygon =
    schema == 0 ? std::string{}
    : schema == 1
      ? std::
          string{R"(point_data { numpts 4 point "2 64 64 64" point "0 0 0 64" point "3 64 0 64" point "1 0 64 64" })"}
      : std::string{
          R"(vertices_plus { v "64 64 64" v "64 0 64" v "0 0 64" v "0 64 64" })"};
  auto source = nativePolygonRoom(polygon);
  source +=
    root ? "future_root {}" : R"(entity { id 20 classname info_overlay sides "8" })";
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "references.vmf";
  writeBinary(input, source);
  auto fixture = MapFixture{};
  const auto config =
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}};
  auto& map = fixture.load(input, config);
  auto& original = nativeNode(map, "2");
  deselectAll(map);
  selectNodes(map, {&original});
  const auto count = map.worldNode().defaultLayer()->childCount();
  duplicateSelectedNodes(map);
  REQUIRE(map.worldNode().defaultLayer()->childCount() == count + 1);
  REQUIRE(removeSelectedNodes(map));
  deselectAll(map);
  selectNodes(map, {&original});
  const auto selection = map.selection().nodes;
  const auto history = map.undoCommandName();
  const auto changes = map.modificationCount();
  CHECK_FALSE(removeSelectedNodes(map));
  CHECK(map.selection().nodes == selection);
  CHECK(map.undoCommandName() == history);
  CHECK(map.modificationCount() == changes);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
}

TEST_CASE("VmfMap plain clipped entity ownership remains supported", "[vmf]")
{
  const auto source = nativePolygonEntity("");
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "plain-clipped.vmf";
  writeBinary(input, source);
  auto fixture = MapFixture{};
  const auto config =
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}};
  auto& map = fixture.load(input, config);
  auto& owner = nativeNode(map, "10");
  auto& child = static_cast<BrushNode&>(nativeNode(map, "2"));
  const auto before = child.brush();
  REQUIRE(clipBrushes(map, {&child}, {{{32, 0, 0}, {32, 0, 64}, {32, 64, 0}}}));
  REQUIRE(child.brush() != before);
  const auto clipped = map.vmfScene()->serialize(map.worldNode());
  selectNodes(map, {&owner});
  duplicateSelectedNodes(map);
  REQUIRE(map.worldNode().defaultLayer()->childCount() == 3);
  REQUIRE(removeSelectedNodes(map));
  CHECK(map.vmfScene()->serialize(map.worldNode()) == clipped);
  deselectAll(map);
  selectNodes(map, {&child});
  REQUIRE(removeSelectedNodes(map));
  REQUIRE(owner.childCount() == 1);
  const auto reduced = map.vmfScene()->serialize(map.worldNode());
  auto fresh = std::make_unique<BrushNode>(
    static_cast<BrushNode*>(owner.children().front())->brush());
  for (const auto& face : fresh->brush().faces())
  {
    face.setFilePosition(0, 0);
  }
  const auto added = addNodes(map, {{&owner, {fresh.release()}}});
  REQUIRE(added.size() == 1);
  deselectAll(map);
  selectNodes(map, added);
  REQUIRE(removeSelectedNodes(map));
  CHECK(map.vmfScene()->serialize(map.worldNode()) == reduced);
  deselectAll(map);
  selectNodes(map, {&owner});
  duplicateSelectedNodes(map);
  REQUIRE(map.worldNode().defaultLayer()->childCount() == 3);
  REQUIRE(removeSelectedNodes(map));
  CHECK(map.vmfScene()->serialize(map.worldNode()) == reduced);
  const auto output = env.dir() / "saved.vmf";
  REQUIRE(map.saveAs(output).is_success());
  auto reopened = MapFixture{};
  auto& loaded = reopened.load(output, config);
  CHECK(loaded.vmfScene()->serialize(loaded.worldNode()) == reduced);
  while (map.canUndoCommand())
  {
    map.undoCommand();
  }
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
}

TEST_CASE("VmfMap polygon cache installed ownership opt-in", "[.][vmf][installed]")
{
  const auto* input = std::getenv("SOURCEBROOM_NATIVE_EDIT_INPUT");
  const auto* variant = std::getenv("SOURCEBROOM_NATIVE_EDIT_VARIANT");
  const auto* entry = std::getenv("SOURCEBROOM_NATIVE_EDIT_ENTRY");
  REQUIRE(input);
  REQUIRE(variant);
  REQUIRE(entry);
  const auto operation = GENERATE(0, 1);
  const auto bounds = vm::bbox3d{VmfScene::PreviewWorldExtent};
  auto identity = VmfScene::read(readBinary(input), bounds);
  auto nativeId = std::string{};
  const auto findEntry = [&](const auto& self, const Node& node) -> void {
    if (node.lineNumber() == std::stoull(entry) + 1)
    {
      const auto* brush = dynamic_cast<const BrushNode*>(&node);
      REQUIRE(brush);
      for (const auto& face : brush->brush().faces())
      {
        REQUIRE_FALSE(face.sourceDisplacement());
      }
      nativeId = identity.nativeId(node);
    }
    for (const auto* child : node.children())
    {
      self(self, *child);
    }
  };
  findEntry(findEntry, identity.world());
  REQUIRE_FALSE(nativeId.empty());
  INFO("Native ordinary subject " << nativeId);
  auto env = fs::TestEnvironment{};
  const auto inputs = std::array<std::filesystem::path, 2>{input, variant};
  for (size_t i = 0; i < inputs.size(); ++i)
  {
    INFO("Variant index " << i << "; operation " << operation);
    const auto bytes = readBinary(inputs[i]);
    auto fixture = MapFixture{};
    const auto config =
      MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = bounds};
    auto& map = fixture.load(inputs[i], config);
    const auto find =
      [&](const auto& self, Node& node, VmfScene& scene, const std::string& id) -> Node* {
      if (dynamic_cast<BrushNode*>(&node) && scene.nativeId(node) == id)
      {
        return &node;
      }
      for (auto* child : node.children())
      {
        if (auto* result = self(self, *child, scene, id))
        {
          return result;
        }
      }
      return nullptr;
    };
    auto* subject =
      dynamic_cast<BrushNode*>(find(find, map.worldNode(), *map.vmfScene(), nativeId));
    REQUIRE(subject);
    auto caches = size_t{0};
    for (const auto& face : subject->brush().faces())
    {
      REQUIRE_FALSE(face.sourceDisplacement());
      for (const auto child :
           map.vmfScene()->document().entries()[face.lineNumber() - 1].children)
      {
        const auto name = map.vmfScene()->document().tokenContents(
          map.vmfScene()->document().entries()[child].key);
        if (name == "point_data" || name == "vertices_plus")
        {
          ++caches;
        }
      }
    }
    REQUIRE(caches > 0);
    deselectAll(map);
    selectNodes(map, {subject});
    if (operation == 0)
    {
      REQUIRE(translateSelection(map, {16, 8, 4}));
      const auto parentCount = subject->parent()->childCount();
      duplicateSelectedNodes(map);
      REQUIRE(subject->parent()->childCount() == parentCount + 1);
      auto* clone = map.selection().brushes.front();
      REQUIRE(clone != subject);
      const auto cloneId = map.vmfScene()->nativeId(*clone);
      REQUIRE(translateSelection(map, {8, 4, 2}));
      duplicateSelectedNodes(map);
      REQUIRE(subject->parent()->childCount() == parentCount + 2);
      REQUIRE(removeSelectedNodes(map));
      const auto saved = map.vmfScene()->serialize(map.worldNode());
      const auto output = env.dir() / ("clone-" + std::to_string(i) + ".vmf");
      REQUIRE(map.saveAs(output).is_success());
      REQUIRE(
        map.saveAs(env.dir() / ("again-" + std::to_string(i) + ".vmf")).is_success());
      CHECK(readBinary(output) == saved);
      auto reopened = MapFixture{};
      auto& loaded = reopened.load(output, config);
      auto* next = find(find, loaded.worldNode(), *loaded.vmfScene(), cloneId);
      REQUIRE(next);
      deselectAll(loaded);
      selectNodes(loaded, {next});
      duplicateSelectedNodes(loaded);
      REQUIRE(loaded.selection().nodes.front() != next);
      REQUIRE(removeSelectedNodes(loaded));
      CHECK(loaded.vmfScene()->serialize(loaded.worldNode()) == saved);
      deselectAll(map);
      selectNodes(map, {clone});
      REQUIRE(removeSelectedNodes(map));
      const auto deleted = map.vmfScene()->serialize(map.worldNode());
      map.undoCommand();
      CHECK(map.vmfScene()->serialize(map.worldNode()) == saved);
      map.redoCommand();
      CHECK(map.vmfScene()->serialize(map.worldNode()) == deleted);
    }
    else
    {
      REQUIRE(removeSelectedNodes(map));
      const auto deleted = map.vmfScene()->serialize(map.worldNode());
      const auto output = env.dir() / ("deleted-" + std::to_string(i) + ".vmf");
      REQUIRE(map.saveAs(output).is_success());
      auto reopened = MapFixture{};
      auto& loaded = reopened.load(output, config);
      CHECK(loaded.vmfScene()->serialize(loaded.worldNode()) == deleted);
      map.undoCommand();
      CHECK(map.vmfScene()->serialize(map.worldNode()) == bytes);
      map.redoCommand();
      CHECK(map.vmfScene()->serialize(map.worldNode()) == deleted);
    }
    while (map.canUndoCommand())
    {
      map.undoCommand();
    }
    CHECK(map.vmfScene()->serialize(map.worldNode()) == bytes);
    CHECK(readBinary(inputs[i]) == bytes);
  }
}

TEST_CASE("VmfMap coupled polygon displacement installed opt-in", "[.][vmf][installed]")
{
  const auto* input = std::getenv("SOURCEBROOM_NATIVE_EDIT_INPUT");
  const auto* variant = std::getenv("SOURCEBROOM_NATIVE_EDIT_VARIANT");
  REQUIRE(input);
  REQUIRE(variant);
  const auto bounds = vm::bbox3d{VmfScene::PreviewWorldExtent};
  const auto original = readBinary(input);
  auto discovery = VmfScene::read(original, bounds);
  auto nativeId = std::string{};
  const auto coupled = [](const VmfScene& scene, const BrushNode& node) {
    auto parsed = false;
    auto polygon = false;
    const auto& document = scene.document();
    for (const auto& face : node.brush().faces())
    {
      parsed = parsed || bool(face.sourceDisplacement());
      for (const auto child : document.entries()[face.lineNumber() - 1].children)
      {
        const auto name = document.tokenContents(document.entries()[child].key);
        polygon = polygon || name == "point_data" || name == "vertices_plus";
      }
    }
    return parsed && polygon;
  };
  const auto discover = [&](const auto& self, const Node& node) -> void {
    if (nativeId.empty())
    {
      if (
        const auto* brush = dynamic_cast<const BrushNode*>(&node);
        brush && coupled(discovery, *brush))
      {
        nativeId = discovery.nativeId(node);
      }
      for (const auto* child : node.children())
      {
        self(self, *child);
      }
    }
  };
  discover(discover, discovery.world());
  INFO("Discovered coupled native solid " << nativeId);
  REQUIRE_FALSE(nativeId.empty());
  const auto inputs = std::array<std::filesystem::path, 2>{input, variant};
  auto env = fs::TestEnvironment{};
  for (size_t i = 0; i < inputs.size(); ++i)
  {
    INFO("Input variant index " << i);
    const auto bytes = readBinary(inputs[i]);
    auto fixture = MapFixture{};
    const auto config =
      MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = bounds};
    auto& map = fixture.load(inputs[i], config);
    const auto find = [&](const auto& self, Node& node, VmfScene& scene) -> BrushNode* {
      if (
        auto* brush = dynamic_cast<BrushNode*>(&node);
        brush && scene.nativeId(node) == nativeId)
      {
        return brush;
      }
      for (auto* child : node.children())
      {
        if (auto* found = self(self, *child, scene))
        {
          return found;
        }
      }
      return nullptr;
    };
    auto* selected = find(find, map.worldNode(), *map.vmfScene());
    REQUIRE(selected);
    REQUIRE(coupled(*map.vmfScene(), *selected));
    const auto before = selected->brush();
    auto candidate = before;
    REQUIRE(candidate
              .transform(
                bounds,
                vm::translation_matrix(vm::vec3d{16, 8, 4}),
                true,
                SourceTransformPolicy::TranslationOnly)
              .is_success());
    REQUIRE(candidate != before);
    CHECK_NOTHROW(
      map.vmfScene()->validateContents(*selected, NodeContents{candidate}, bounds));
    selectNodes(map, {selected});
    const auto selection = map.selection().nodes;
    const auto count = map.modificationCount();
    REQUIRE(translateSelection(map, {16, 8, 4}));
    REQUIRE(selected->brush() != before);
    CHECK(map.modificationCount() == count + 1);
    CHECK(map.selection().nodes == selection);
    CHECK(map.vmfScene()->nativeId(*selected) == nativeId);
    const auto saved = map.vmfScene()->serialize(map.worldNode());
    REQUIRE(saved != bytes);
    const auto output = env.dir() / ("coupled-" + std::to_string(i) + ".vmf");
    REQUIRE(map.saveAs(output).is_success());
    CHECK(readBinary(output) == saved);
    auto reopened = MapFixture{};
    auto& loaded = reopened.load(output, config);
    CHECK(loaded.vmfScene()->serialize(loaded.worldNode()) == saved);
    auto* next = find(find, loaded.worldNode(), *loaded.vmfScene());
    REQUIRE(next);
    REQUIRE(coupled(*loaded.vmfScene(), *next));
    const auto reopenedBefore = next->brush();
    selectNodes(loaded, {next});
    REQUIRE(translateSelection(loaded, {1, 2, 3}));
    REQUIRE(next->brush() != reopenedBefore);
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == bytes);
    map.redoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == saved);
    CHECK(map.selection().nodes == selection);
    CHECK(readBinary(inputs[i]) == bytes);
  }
}

TEST_CASE("VmfMap read-only compatibility safety", "[vmf]")
{
  // A false modification flag must not grant access to map data.
  class Probe : public UndoableCommand
  {
    int& m_calls;

  public:
    explicit Probe(int& calls)
      : UndoableCommand{"read-only probe", false}
      , m_calls{calls}
    {
    }
    bool doPerformDo(Map& map) override
    {
      ++m_calls;
      auto entity = map.worldNode().entity();
      entity.addOrUpdateProperty("readonly_probe", "must_not_act");
      map.worldNode().setEntity(std::move(entity));
      return true;
    }
    bool doPerformUndo(Map&) override
    {
      ++m_calls;
      return true;
    }
  };
  const auto duplicateIds = GENERATE(false, true);
  auto original = nativeRamp(false);
  if (duplicateIds)
  {
    const auto at = original.find("\"id\" \"9\"");
    REQUIRE(at != std::string::npos);
    original.replace(at, std::string{"\"id\" \"9\""}.size(), "\"id\" \"0002\"");
  }
  auto env = fs::TestEnvironment{};
  const auto path = env.dir() / "read-only source.vmf";
  writeBinary(path, original);
  auto fixture = MapFixture{};
  auto& map = fixture.load(
    path,
    MapFixtureConfig{
      .mapFormat = MapFormat::SourceVMF,
      .worldBounds = vm::bbox3d{4096},
      .readOnlyVmfPreview = true,
    });
  REQUIRE(map.isReadOnlyVmfPreview());
  REQUIRE(map.vmfScene());
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  CHECK_FALSE(map.modified());
  auto& node = ramp(map);
  const auto before = node.brush();
  const auto positions = filePositions(map);
  selectNodes(map, {&node});
  REQUIRE(node.selected());
  REQUIRE(map.canUndoCommand());
  map.undoCommand();
  CHECK_FALSE(node.selected());
  map.redoCommand();
  REQUIRE(node.selected());
  CHECK_FALSE(map.modified());
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  const auto history = *map.undoCommandName();
  const auto count = map.modificationCount();
  auto calls = 0;
  Probe direct{calls};
  CHECK_FALSE(direct.isModification());
  CHECK_FALSE(direct.performDo(map));
  CHECK_FALSE(direct.performUndo(map));
  CHECK_FALSE(map.executeAndStore(std::make_unique<Probe>(calls)));
  CHECK(calls == 0);
  CHECK_FALSE(map.worldNode().entity().hasProperty("readonly_probe"));
  CHECK_FALSE(setEntityProperty(map, "targetname", "not_allowed"));
  CHECK_FALSE(transformSelection(
    map, "Preview transform", vm::translation_matrix(vm::vec3d{16, 8, 4})));
  hideNodes(map, {&node});
  CHECK(node.visibilityState() == VisibilityState::Inherited);
  checkReopenedBrush(node.brush(), before);
  CHECK(filePositions(map) == positions);
  CHECK(map.modificationCount() == count);
  REQUIRE(map.undoCommandName());
  CHECK(*map.undoCommandName() == history);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);

  const auto copy = env.dir() / "unchanged native copy.vmf";
  CHECK(map.save().is_error());
  CHECK(map.saveAs(copy).is_error());
  CHECK(map.saveTo(copy).is_error());
  CHECK_FALSE(std::filesystem::exists(copy));
  CHECK(
    map.exportAs(MapExportOptions{env.dir() / "partial.map", false, {}, {}}).is_error());
  CHECK(
    map
      .exportAs(
        ObjExportOptions{env.dir() / "partial.obj", ObjMtlPathMode::RelativeToExportPath})
      .is_error());
  CHECK_FALSE(std::filesystem::exists(env.dir() / "partial.map"));
  CHECK_FALSE(std::filesystem::exists(env.dir() / "partial.obj"));
  CHECK(map.saveOriginalVmfCopy(path).is_error());
  REQUIRE(map.saveOriginalVmfCopy(copy).is_success());
  CHECK(readBinary(copy) == original);
  CHECK(readBinary(path) == original);
  CHECK(map.path() == path);
  CHECK(map.vmfScene()->document().source() == original);
  CHECK(map.modificationCount() == count);
  CHECK_FALSE(map.modified());
  CHECK(map.saveOriginalVmfCopy(copy).is_error());
  CHECK(readBinary(copy) == original);
  auto reloaded = map.reload() | kdl::value();
  REQUIRE(reloaded->isReadOnlyVmfPreview());
  CHECK(reloaded->vmfScene()->serialize(reloaded->worldNode()) == original);
  CHECK(reloaded->save().is_error());

  // A low-level caller bypassing command admission still cannot save a delta.
  auto changed = map.worldNode().entity();
  changed.addOrUpdateProperty("bypass_probe", "must_not_save");
  map.worldNode().setEntity(std::move(changed));
  const auto forbidden = env.dir() / "must not exist.vmf";
  CHECK(map.saveOriginalVmfCopy(forbidden).is_error());
  CHECK_FALSE(std::filesystem::exists(forbidden));
  CHECK(readBinary(path) == original);

  auto controlFixture = MapFixture{};
  auto& control = controlFixture.create();
  Probe acted{calls};
  REQUIRE(acted.performDo(control));
  CHECK(calls == 1);
  CHECK(control.worldNode().entity().hasProperty("readonly_probe"));
  REQUIRE(acted.performUndo(control));
  CHECK(calls == 2);
}

TEST_CASE("VmfMap displacement rotation undo and continued saving", "[vmf]")
{
  const auto lockUv = GENERATE(false, true);
  const auto angle = GENERATE(vm::constants<double>::half_pi(), 0.37);
  auto env = fs::TestEnvironment{};
  const auto originalPath = env.dir() / "displacement.vmf";
  const auto outputPath = env.dir() / "rotated displacement.vmf";
  const auto original = nativeDisplacementRoom();
  writeBinary(originalPath, original);
  const auto config =
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}};
  auto fixture = MapFixture{};
  auto& map = fixture.load(originalPath, config);
  map.editorContext().setAlignmentLock(lockUv);
  auto& node = ramp(map);
  const auto before = node.brush();
  const auto oldFace = before.findFace(vm::vec3d{0, 0, 1});
  REQUIRE(oldFace);
  const auto& oldMesh = *before.face(*oldFace).sourceDisplacement();
  REQUIRE(oldMesh.positions()[12] == vm::vec3d{32, 32, 80});
  const auto center = vm::vec3d{8, 16, 24};
  const auto axis = vm::vec3d{1, 0, 0};
  const auto transform = vm::translation_matrix(center) * vm::rotation_matrix(axis, angle)
                         * vm::translation_matrix(-center);
  auto control = before;
  control.face(*oldFace).setSourceDisplacement(std::nullopt);
  REQUIRE(control.transform(map.worldBounds(), transform, lockUv).is_success());
  selectNodes(map, {&node});
  const auto count = map.modificationCount();
  REQUIRE(rotateSelection(map, center, axis, angle));
  CHECK(map.modificationCount() == count + 1);
  const auto meshFace = [](const Brush& brush) {
    for (size_t i = 0; i < brush.faceCount(); ++i)
    {
      if (brush.face(i).sourceDisplacement())
      {
        return i;
      }
    }
    throw std::logic_error{"Rotated mesh disappeared"};
  };
  const auto faceIndex = meshFace(node.brush());
  const auto& mesh = *node.brush().face(faceIndex).sourceDisplacement();
  for (size_t i = 0; i < oldMesh.positions().size(); ++i)
  {
    CHECK(
      vm::is_equal(mesh.positions()[i], transform * oldMesh.positions()[i], 0.000001));
    CHECK(
      vm::is_equal(
        mesh.basePositions()[i], transform * oldMesh.basePositions()[i], 0.000001));
  }
  CHECK(node.physicalBounds().contains(mesh.bounds()));
  CHECK(mesh.indices() == oldMesh.indices());
  CHECK(mesh.alphas() == oldMesh.alphas());
  const auto base = mesh.basePositions()[12];
  CHECK(
    vm::is_equal(
      node.brush().face(faceIndex).uvCoords(base),
      control.face(faceIndex).uvCoords(base),
      0.0001f));
  auto hits = PickResult{};
  pick(
    map,
    vm::ray3d{
      transform * vm::vec3d{32, 32, 128},
      vm::slice<3, 3>(transform, 0, 0) * vm::vec3d{0, 0, -1}},
    hits);
  REQUIRE_FALSE(hits.empty());
  CHECK(hits.all()[0].distance() == Catch::Approx(48).margin(0.000001));
  CHECK(
    vm::is_equal(
      hits.all()[0].hitPoint(), transform * oldMesh.positions()[12], 0.000001));
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  map.redoCommand();
  const auto delta = vm::vec3d{16, 8, 4};
  REQUIRE(translateSelection(map, delta));
  deselectAll(map);
  selectBrushFaces(map, {BrushFaceHandle{node, faceIndex}});
  REQUIRE(setSourceDisplacementDistance(map, 2, 2, 24));
  const auto expected = transform * vm::vec3d{32, 32, 88} + delta;
  CHECK(
    vm::is_equal(
      node.brush().face(faceIndex).sourceDisplacement()->positions()[12],
      expected,
      0.000001));
  REQUIRE(map.saveAs(outputPath).is_success());
  const auto saved = readBinary(outputPath);
  CHECK(saved != original);
  CHECK(nativeFragment(saved, "9") == nativeFragment(original, "9"));
  CHECK(readBinary(originalPath) == original);
  auto reopened = MapFixture{};
  auto& loaded = reopened.load(outputPath, config);
  CHECK(
    vm::is_equal(
      ramp(loaded)
        .brush()
        .face(meshFace(ramp(loaded).brush()))
        .sourceDisplacement()
        ->positions()[12],
      expected,
      0.000001));
  deselectAll(map);
  selectNodes(map, {&node});
  const auto beforeCount = map.modificationCount();
  const auto beforeHistory = map.undoCommandName();
  CHECK_FALSE(rotateSelection(map, center, {2, 0, 0}, 0.37));
  CHECK_FALSE(scaleSelection(map, {0, 0, 0}, {1.0000000000001, 1, 1}));
  CHECK_FALSE(scaleSelection(map, {0, 0, 0}, {2, 1, 1}));
  CHECK_FALSE(flipSelection(map, {0, 0, 0}, vm::axis::x));
  CHECK(map.modificationCount() == beforeCount);
  CHECK(map.undoCommandName() == beforeHistory);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == saved);
  deselectAll(map);
  selectBrushFaces(map, {BrushFaceHandle{node, faceIndex}});
  REQUIRE(setSourceDisplacementDistance(map, 2, 2, 32));
  REQUIRE(map.save().is_success());
  CHECK(readBinary(outputPath) != saved);
  map.undoCommand();
  REQUIRE(map.save().is_success());
  CHECK(readBinary(outputPath) == saved);
  CHECK(readBinary(originalPath) == original);
}

TEST_CASE(
  "VmfMap displacement uniform scaling through both APIs undo and continued saving",
  "[vmf]")
{
  const auto lockUv = GENERATE(false, true);
  const auto factor = GENERATE(2.0, 0.5);
  const auto boundingBoxApi = GENERATE(false, true);
  auto env = fs::TestEnvironment{};
  const auto originalPath = env.dir() / "displacement.vmf";
  const auto outputPath = env.dir() / "rotated displacement.vmf";
  auto original = nativeDisplacementRoom();
  const auto elevation = original.find("elevation 0");
  REQUIRE(elevation != std::string::npos);
  original.replace(
    elevation,
    std::string{"elevation 0"}.size(),
    "elevation 2 offsets { row2 \"0 0 0 0 0 0 1 2 3 0 0 0 0 0 0\" } "
    "offset_normals { row2 \"0 0 0 0 0 0 4 5 6 0 0 0 0 0 0\" }");
  writeBinary(originalPath, original);
  const auto config =
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}};
  auto fixture = MapFixture{};
  auto& map = fixture.load(originalPath, config);
  map.editorContext().setAlignmentLock(lockUv);
  auto& node = ramp(map);
  const auto before = node.brush();
  const auto oldFace = before.findFace(vm::vec3d{0, 0, 1});
  REQUIRE(oldFace);
  const auto& oldMesh = *before.face(*oldFace).sourceDisplacement();
  REQUIRE(oldMesh.positions()[12] == vm::vec3d{33, 34, 85});
  const auto center = vm::vec3d{8, 16, 24};
  const auto transform = vm::translation_matrix(center)
                         * vm::scaling_matrix(vm::vec3d{factor, factor, factor})
                         * vm::translation_matrix(-center);
  auto control = before;
  control.face(*oldFace).setSourceDisplacement(std::nullopt);
  REQUIRE(control.transform(map.worldBounds(), transform, lockUv).is_success());
  selectNodes(map, {&node});
  const auto count = map.modificationCount();
  if (boundingBoxApi)
  {
    const auto box = node.brush().bounds();
    REQUIRE(
      scaleSelection(map, box, vm::bbox3d{transform * box.min, transform * box.max}));
  }
  else
  {
    REQUIRE(scaleSelection(map, center, {factor, factor, factor}));
  }
  CHECK(map.modificationCount() == count + 1);
  const auto meshFace = [](const Brush& brush) {
    for (size_t i = 0; i < brush.faceCount(); ++i)
    {
      if (brush.face(i).sourceDisplacement())
      {
        return i;
      }
    }
    throw std::logic_error{"Rotated mesh disappeared"};
  };
  const auto faceIndex = meshFace(node.brush());
  const auto& mesh = *node.brush().face(faceIndex).sourceDisplacement();
  for (size_t i = 0; i < oldMesh.positions().size(); ++i)
  {
    CHECK(
      vm::is_equal(mesh.positions()[i], transform * oldMesh.positions()[i], 0.000001));
    CHECK(
      vm::is_equal(
        mesh.basePositions()[i], transform * oldMesh.basePositions()[i], 0.000001));
  }
  CHECK(node.physicalBounds().contains(mesh.bounds()));
  CHECK(mesh.indices() == oldMesh.indices());
  CHECK(mesh.alphas() == oldMesh.alphas());
  const auto base = mesh.basePositions()[12];
  CHECK(
    vm::is_equal(
      node.brush().face(faceIndex).uvCoords(base),
      control.face(faceIndex).uvCoords(base),
      0.0001f));
  auto hits = PickResult{};
  pick(map, vm::ray3d{transform * vm::vec3d{33, 34, 128}, vm::vec3d{0, 0, -1}}, hits);
  REQUIRE_FALSE(hits.empty());
  CHECK(hits.all()[0].distance() == Catch::Approx(43 * factor).margin(0.000001));
  CHECK(
    vm::is_equal(
      hits.all()[0].hitPoint(), transform * oldMesh.positions()[12], 0.000001));
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  map.redoCommand();
  const auto rotation = vm::rotation_matrix(vm::vec3d{1, 0, 0}, 0.37);
  REQUIRE(rotateSelection(map, {0, 0, 0}, {1, 0, 0}, 0.37));
  const auto delta = vm::vec3d{16, 8, 4};
  REQUIRE(translateSelection(map, delta));
  deselectAll(map);
  const auto continuedFace = meshFace(node.brush());
  REQUIRE(node.brush().face(continuedFace).sourceDisplacement());
  CHECK(
    node.brush().face(continuedFace).lineNumber() == before.face(*oldFace).lineNumber());
  selectBrushFaces(map, {BrushFaceHandle{node, continuedFace}});
  REQUIRE(setSourceDisplacementDistance(map, 2, 2, 24 * factor));
  const auto expected = rotation * (transform * vm::vec3d{33, 34, 93}) + delta;
  CHECK(
    vm::is_equal(
      node.brush().face(continuedFace).sourceDisplacement()->positions()[12],
      expected,
      0.000001));
  CAPTURE(lockUv, factor, boundingBoxApi);
  const auto saveResult = map.saveAs(outputPath);
  auto saveError = std::string{};
  saveResult | kdl::if_error([&](const auto& error) { saveError = error.msg; })
    | kdl::ignore();
  INFO(saveError);
  REQUIRE(saveResult.is_success());
  const auto saved = readBinary(outputPath);
  CHECK(saved != original);
  CHECK(nativeFragment(saved, "9") == nativeFragment(original, "9"));
  CHECK(readBinary(originalPath) == original);
  auto reopened = MapFixture{};
  auto& loaded = reopened.load(outputPath, config);
  CHECK(
    vm::is_equal(
      ramp(loaded)
        .brush()
        .face(meshFace(ramp(loaded).brush()))
        .sourceDisplacement()
        ->positions()[12],
      expected,
      0.000001));
  deselectAll(map);
  selectNodes(map, {&node});
  const auto beforeCount = map.modificationCount();
  const auto beforeHistory = map.undoCommandName();
  CHECK_FALSE(rotateSelection(map, center, {2, 0, 0}, 0.37));
  CHECK_FALSE(scaleSelection(map, {0, 0, 0}, {1.0000000000001, 1, 1}));
  CHECK_FALSE(scaleSelection(map, {0, 0, 0}, {2, 1, 1}));
  CHECK_FALSE(scaleSelection(map, {0, 0, 0}, {-1, -1, -1}));
  CHECK_FALSE(scaleSelection(map, {0, 0, 0}, {0, 0, 0}));
  CHECK_FALSE(
    scaleSelection(map, {0, 0, 0}, {std::numeric_limits<double>::quiet_NaN(), 1, 1}));
  CHECK_FALSE(transformSelection(
    map, "Unclassified uniform scale", vm::scaling_matrix(vm::vec3d{2, 2, 2})));
  const auto box = node.brush().bounds();
  CHECK_FALSE(scaleSelection(
    map,
    box,
    vm::bbox3d{box.min, box.min + box.size() * vm::vec3d{1.0000000000001, 1, 1}}));
  CHECK_FALSE(flipSelection(map, {0, 0, 0}, vm::axis::x));
  CHECK(map.modificationCount() == beforeCount);
  CHECK(map.undoCommandName() == beforeHistory);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == saved);
  deselectAll(map);
  selectBrushFaces(map, {BrushFaceHandle{node, continuedFace}});
  REQUIRE(setSourceDisplacementDistance(map, 2, 2, 32 * factor));
  REQUIRE(map.save().is_success());
  CHECK(readBinary(outputPath) != saved);
  map.undoCommand();
  REQUIRE(map.save().is_success());
  CHECK(readBinary(outputPath) == saved);
  CHECK(readBinary(originalPath) == original);
  deselectAll(map);
  selectNodes(map, {&node});
  // Continue scaling an already obliquely rotated, moved and height-edited frame.
  if (boundingBoxApi)
  {
    const auto continuedBox = node.brush().bounds();
    REQUIRE(scaleSelection(
      map, continuedBox, vm::bbox3d{continuedBox.min * 0.5, continuedBox.max * 0.5}));
  }
  else
  {
    REQUIRE(scaleSelection(map, {0, 0, 0}, {0.5, 0.5, 0.5}));
  }
  CHECK(
    vm::is_equal(
      node.brush().face(meshFace(node.brush())).sourceDisplacement()->positions()[12],
      expected * 0.5,
      0.000001));
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == saved);
}

TEST_CASE(
  "VmfMap native scale overflow and cancellation refuse before history changes", "[vmf]")
{
  const auto boundingBoxApi = GENERATE(false, true);
  const auto overflow = GENERATE(false, true);
  const auto factor = overflow ? 2.0 : 0.5;
  const auto center = overflow ? vm::vec3d{} : vm::vec3d{0, 0, 2};
  const auto transform = vm::translation_matrix(center)
                         * vm::scaling_matrix(vm::vec3d{factor, factor, factor})
                         * vm::translation_matrix(-center);
  auto original = nativeDisplacementRoom();
  const auto elevation = original.find("elevation 0");
  REQUIRE(elevation != std::string::npos);
  original.replace(elevation, std::string{"elevation 0"}.size(), "elevation 1e308");
  for (const auto row : {"0.00 +0  0  0 0", "0.00 +0  16  0 0"})
  {
    while (original.find(row) != std::string::npos)
    {
      original.replace(
        original.find(row),
        std::string{row}.size(),
        "-1e308 -1e308 -1e308 -1e308 -1e308");
    }
  }
  auto env = fs::TestEnvironment{};
  const auto path = env.dir() / "finite cancelled displacement.vmf";
  writeBinary(path, original);
  auto fixture = MapFixture{};
  auto& map = fixture.load(
    path,
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  auto& node = ramp(map);
  selectNodes(map, {&node});
  const auto count = map.modificationCount();
  const auto history = map.undoCommandName();
  if (boundingBoxApi)
  {
    const auto box = node.brush().bounds();
    CHECK_FALSE(
      scaleSelection(map, box, vm::bbox3d{transform * box.min, transform * box.max}));
  }
  else
  {
    CHECK_FALSE(scaleSelection(map, center, {factor, factor, factor}));
  }
  CHECK(map.modificationCount() == count);
  CHECK(map.undoCommandName() == history);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  CHECK(readBinary(path) == original);
}

TEST_CASE("VmfMap untyped or overflowing native vectors refuse rotation", "[vmf]")
{
  const auto overflow = GENERATE(false, true);
  const auto row = overflow ? std::string{"1.7e308 -1.7e308 0 0 0 0 0 0 0 0 0 0 0 0 0"}
                            : std::string{"unbound"};
  auto original = nativeDisplacementRoom();
  const auto owner = std::string{"dispinfo {"};
  const auto at = original.find(owner);
  REQUIRE(at != std::string::npos);
  original.insert(at + owner.size(), " offset_normals { row0 \"" + row + "\" } ");
  auto env = fs::TestEnvironment{};
  const auto originalPath = env.dir() / "untyped displacement.vmf";
  writeBinary(originalPath, original);
  auto fixture = MapFixture{};
  auto& map = fixture.load(
    originalPath,
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  auto& node = ramp(map);
  selectNodes(map, {&node});
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  REQUIRE(translateSelection(map, {16, 8, 4}));
  const auto translated = map.vmfScene()->serialize(map.worldNode());
  CHECK(translated != original);
  CHECK(translated.find(row) != std::string::npos);
  const auto count = map.modificationCount();
  const auto history = map.undoCommandName();
  REQUIRE_FALSE(
    rotateSelection(map, {0, 0, 0}, {0, 0, 1}, vm::constants<double>::quarter_pi()));
  CHECK(map.modificationCount() == count);
  CHECK(map.undoCommandName() == history);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == translated);
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  CHECK(readBinary(originalPath) == original);
}

TEST_CASE("VmfMap displacement translation undo and continued saving", "[vmf]")
{
  auto env = fs::TestEnvironment{};
  const auto originalPath = env.dir() / "displacement.vmf";
  const auto outputPath = env.dir() / "moved displacement.vmf";
  const auto original = nativeDisplacementRoom();
  writeBinary(originalPath, original);
  auto fixture = MapFixture{};
  auto& map = fixture.load(
    originalPath,
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  auto& node = ramp(map);
  selectNodes(map, {&node});
  const auto count = map.modificationCount();
  REQUIRE(translateSelection(map, {16, 8, 4}));
  CHECK(map.modificationCount() == count + 1);
  CHECK(node.brush().bounds().min == vm::vec3d{16, 8, 4});
  CHECK(node.physicalBounds().max == vm::vec3d{80, 72, 84});
  auto hits = PickResult{};
  pick(map, vm::ray3d{{48, 40, 128}, {0, 0, -1}}, hits);
  REQUIRE_FALSE(hits.empty());
  CHECK(hits.all()[0].distance() == Catch::Approx(44));
  CHECK(hits.all()[0].hitPoint() == vm::vec3d{48, 40, 84});
  map.undoCommand();
  CHECK(node.physicalBounds().max.z() == 80);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  map.redoCommand();
  CHECK(node.physicalBounds().max.z() == 84);

  const auto before = map.vmfScene()->serialize(map.worldNode());
  const auto beforeCount = map.modificationCount();
  const auto beforeHistory = map.undoCommandName();
  CHECK_FALSE(transformSelection(
    map, "Unclassified native rotation", vm::rotation_matrix(vm::vec3d{0, 0, 1}, 1.0)));
  CHECK_FALSE(scaleSelection(map, {0, 0, 0}, {2, 1, 1}));
  CHECK_FALSE(flipSelection(map, {0, 0, 0}, vm::axis::x));
  auto shear = vm::mat4x4d::identity();
  shear[1][0] = 0.25;
  CHECK_FALSE(transformSelection(map, "Unsupported displacement shear", shear));
  CHECK_FALSE(translateSelection(map, {0, 0, 10000}));
  CHECK(map.modificationCount() == beforeCount);
  CHECK(map.undoCommandName() == beforeHistory);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == before);

  const auto face = node.brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(face);
  deselectAll(map);
  selectBrushFaces(map, {BrushFaceHandle{node, *face}});
  REQUIRE(setSourceDisplacementDistance(map, 2, 2, 24));
  CHECK(node.physicalBounds().max.z() == 92);
  REQUIRE(map.saveAs(outputPath).is_success());
  const auto saved = readBinary(outputPath);
  CHECK(saved.find("[16 8 68]") != std::string::npos);
  CHECK(saved.find("+0  24  0") != std::string::npos);
  CHECK(saved.find("untouched_marker") != std::string::npos);
  CHECK(readBinary(originalPath) == original);
  auto reopened = MapFixture{};
  auto& loaded = reopened.load(
    outputPath,
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  CHECK(ramp(loaded).physicalBounds().max == vm::vec3d{80, 72, 92});
  const auto reopenedFace = ramp(loaded).brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(reopenedFace);
  CHECK(
    ramp(loaded).brush().face(*reopenedFace).sourceDisplacement()->positions()[12]
    == vm::vec3d{48, 40, 92});
  REQUIRE(setSourceDisplacementDistance(map, 2, 2, 32));
  REQUIRE(map.save().is_success());
  CHECK(readBinary(outputPath).find("+0  32  0") != std::string::npos);
  map.undoCommand();
  REQUIRE(map.save().is_success());
  CHECK(readBinary(outputPath) == saved);
  CHECK(readBinary(originalPath) == original);
}

TEST_CASE(
  "VmfMap native XYZ offset commands preserve geometry history and source", "[vmf]")
{
  const auto tablePresent = GENERATE(false, true);
  auto original = nativeDisplacementRoom();
  if (tablePresent)
  {
    auto table = std::string{"offsets { // original vector spellings\n"};
    for (size_t row = 0; row < 5; ++row)
    {
      table += "row" + std::to_string(row) + " \"";
      for (size_t column = 0; column < 5; ++column)
      {
        table += "0.00 +0 -0 ";
      }
      table += "\"\n";
    }
    table += "}\n";
    const auto pos = original.find("triangle_tags");
    REQUIRE(pos != std::string::npos);
    original.insert(pos, table);
  }
  auto env = fs::TestEnvironment{};
  const auto originalPath = env.dir() / "XYZ offset original.vmf";
  writeBinary(originalPath, original);
  const auto config =
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}};
  auto fixture = MapFixture{};
  auto& map = fixture.load(originalPath, config);
  auto& node = ramp(map);
  const auto face = node.brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(face);
  selectBrushFaces(map, {BrushFaceHandle{node, *face}});
  const auto before = *node.brush().face(*face).sourceDisplacement();
  REQUIRE(setSourceDisplacementDistance(map, 2, 2, 24));
  REQUIRE(map.vmfScene()->serialize(map.worldNode()) != original);
  map.undoCommand();
  REQUIRE(map.vmfScene()->serialize(map.worldNode()) == original);
  REQUIRE(before.canEditOffsets() == tablePresent);
  REQUIRE(before.canInitializeOffsets() != tablePresent);

  SECTION("production edit undo redo SaveAs reopen and base movement compose")
  {
    if (!tablePresent)
    {
      CHECK_FALSE(setSourceDisplacementOffset(map, 2, 2, {1, 2, 3}));
      REQUIRE(initializeSourceDisplacementOffsets(map));
      CHECK(
        node.brush().face(*face).sourceDisplacement()->positions() == before.positions());
    }
    CHECK_FALSE(initializeSourceDisplacementOffsets(map));
    const auto offset = vm::vec3d{1.25, -2.5, 3.75};
    const auto count = map.modificationCount();
    REQUIRE(setSourceDisplacementOffset(map, 2, 2, offset));
    CHECK(map.modificationCount() == count + 1);
    CHECK(
      node.brush().face(*face).sourceDisplacement()->positions()[12]
      == before.positions()[12] + offset);
    CHECK(
      node.brush().face(*face).sourceDisplacement()->basePositions()
      == before.basePositions());
    CHECK(node.brush().face(*face).sourceDisplacement()->alphas() == before.alphas());
    CHECK(
      node.brush().face(*face).sourceDisplacement()->distance(2, 2)
      == before.distance(2, 2));
    CHECK(node.brush().face(*face).sourceDisplacement()->bounds().max.z() == 83.75);
    const auto authored = map.vmfScene()->serialize(map.worldNode());
    REQUIRE(authored != original);
    map.undoCommand();
    CHECK(node.brush().face(*face).sourceDisplacement()->offset(2, 2) == vm::vec3d{});
    if (!tablePresent)
    {
      map.undoCommand();
      CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
      map.redoCommand();
    }
    else
    {
      CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    }
    map.redoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == authored);
    const auto savePath = env.dir() / "XYZ offset SaveAs.vmf";
    REQUIRE(map.saveAs(savePath).is_success());
    CHECK(readBinary(originalPath) == original);
    auto reopenedFixture = MapFixture{};
    auto& reopened = reopenedFixture.load(savePath, config);
    auto& reopenedNode = ramp(reopened);
    const auto reopenedFace = reopenedNode.brush().findFace(vm::vec3d{0, 0, 1});
    REQUIRE(reopenedFace);
    CHECK(
      reopenedNode.brush().face(*reopenedFace).sourceDisplacement()->offset(2, 2)
      == offset);
    CHECK(
      reopenedNode.brush().face(*reopenedFace).sourceDisplacement()->positions()
      == node.brush().face(*face).sourceDisplacement()->positions());
    REQUIRE(reopened.saveAs(savePath).is_success());
    CHECK(readBinary(savePath) == authored);
    deselectAll(map);
    selectNodes(map, {&node});
    const auto delta = vm::vec3d{96, 0, 0};
    REQUIRE(transformSelection(
      map, "Move offset-authored base", vm::translation_matrix(delta)));
    CHECK(
      node.brush().face(*face).sourceDisplacement()->positions()[12]
      == before.positions()[12] + offset + delta);
    REQUIRE(map.saveAs(savePath).is_success());
    auto movedFixture = MapFixture{};
    auto& moved = movedFixture.load(savePath, config);
    auto& movedNode = ramp(moved);
    const auto movedFace = movedNode.brush().findFace(vm::vec3d{0, 0, 1});
    REQUIRE(movedFace);
    CHECK(
      movedNode.brush().face(*movedFace).sourceDisplacement()->positions()[12]
      == before.positions()[12] + offset + delta);
    CHECK(readBinary(originalPath) == original);
  }
  SECTION("noops and invalid edits preserve pending redo and exact bytes")
  {
    if (!tablePresent)
    {
      REQUIRE(initializeSourceDisplacementOffsets(map));
    }
    const auto zero = map.vmfScene()->serialize(map.worldNode());
    REQUIRE(setSourceDisplacementOffset(map, 2, 2, {1, 2, 3}));
    const auto authored = map.vmfScene()->serialize(map.worldNode());
    map.undoCommand();
    const auto count = map.modificationCount();
    const auto redo = map.redoCommandName();
    REQUIRE(setSourceDisplacementOffset(map, 2, 2, {}));
    CHECK_FALSE(setSourceDisplacementOffset(map, 5, 2, {1, 2, 3}));
    CHECK_FALSE(setSourceDisplacementOffset(map, 2, 5, {1, 2, 3}));
    CHECK_FALSE(setSourceDisplacementOffset(map, 2, 2, {10000, 0, 0}));
    CHECK_FALSE(setSourceDisplacementOffset(
      map, 2, 2, {0, std::numeric_limits<double>::quiet_NaN(), 0}));
    CHECK(map.modificationCount() == count);
    CHECK(map.redoCommandName() == redo);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == zero);
    map.redoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == authored);
  }
  SECTION("selection and explicit readonly preview do not acquire edit authority")
  {
    deselectAll(map);
    const auto count = map.modificationCount();
    CHECK_FALSE(initializeSourceDisplacementOffsets(map));
    CHECK_FALSE(setSourceDisplacementOffset(map, 2, 2, {1, 2, 3}));
    selectBrushFaces(
      map, {BrushFaceHandle{node, (*face + 1) % node.brush().faceCount()}});
    CHECK_FALSE(initializeSourceDisplacementOffsets(map));
    CHECK_FALSE(setSourceDisplacementOffset(map, 2, 2, {}));
    CHECK(map.modificationCount() == count);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    auto previewConfig = config;
    previewConfig.readOnlyVmfPreview = true;
    auto previewFixture = MapFixture{};
    auto& preview = previewFixture.load(originalPath, previewConfig);
    auto& previewNode = ramp(preview);
    const auto previewFace = previewNode.brush().findFace(vm::vec3d{0, 0, 1});
    REQUIRE(previewFace);
    selectBrushFaces(preview, {BrushFaceHandle{previewNode, *previewFace}});
    const auto previewCount = preview.modificationCount();
    CHECK_FALSE(initializeSourceDisplacementOffsets(preview));
    CHECK_FALSE(setSourceDisplacementOffset(preview, 2, 2, {1, 2, 3}));
    CHECK_FALSE(setSourceDisplacementOffset(preview, 2, 2, {}));
    CHECK(preview.modificationCount() == previewCount);
    CHECK(preview.vmfScene()->serialize(preview.worldNode()) == original);
  }
  SECTION("explicit table initialization is a collation boundary")
  {
    if (!tablePresent)
    {
      map.setIsCommandCollationEnabled(true);
      REQUIRE(setSourceDisplacementDistance(map, 2, 2, 24));
      const auto distanceOnly = map.vmfScene()->serialize(map.worldNode());
      REQUIRE(initializeSourceDisplacementOffsets(map));
      REQUIRE(setSourceDisplacementOffset(map, 2, 2, {1, 2, 3}));
      REQUIRE(setSourceDisplacementOffset(map, 2, 2, {2, 3, 4}));
      map.undoCommand();
      CHECK(node.brush().face(*face).sourceDisplacement()->offset(2, 2) == vm::vec3d{});
      CHECK(node.brush().face(*face).sourceDisplacement()->canEditOffsets());
      map.undoCommand();
      CHECK(map.vmfScene()->serialize(map.worldNode()) == distanceOnly);
      map.undoCommand();
      CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    }
  }
}

TEST_CASE("VmfMap explicitly initializes absent alpha rows with exact history", "[vmf]")
{
  auto original = nativeDisplacementRoom();
  const auto parsed = VmfDocument::parse(original);
  const auto alpha =
    std::find_if(parsed.entries().begin(), parsed.entries().end(), [&](const auto& e) {
      return e.isBlock() && parsed.tokenContents(e.key) == "alphas";
    });
  REQUIRE(alpha != parsed.entries().end());
  original.erase(alpha->key.offset, alpha->end - alpha->key.offset);
  auto env = fs::TestEnvironment{};
  const auto originalPath = env.dir() / "missing alpha original.vmf";
  writeBinary(originalPath, original);
  const auto config =
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}};
  auto fixture = MapFixture{};
  auto& map = fixture.load(originalPath, config);
  auto& node = ramp(map);
  const auto face = node.brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(face);
  selectBrushFaces(map, {BrushFaceHandle{node, *face}});
  const auto before = *node.brush().face(*face).sourceDisplacement();
  REQUIRE(before.canInitializeAlphas());
  REQUIRE_FALSE(before.canEditAlphas());
  REQUIRE(setSourceDisplacementDistance(map, 2, 2, 24));
  CHECK(map.vmfScene()->serialize(map.worldNode()).find("24") != std::string::npos);
  map.undoCommand();
  REQUIRE(map.vmfScene()->serialize(map.worldNode()) == original);
  CHECK_FALSE(setSourceDisplacementAlpha(map, 2, 2, 17.5));
  CHECK_NOTHROW(map.vmfScene()->validateDuplication({&node}));

  SECTION("initialization scalar history save reopen and translation preserve data")
  {
    const auto count = map.modificationCount();
    const auto initialized = initializeSourceDisplacementAlphas(map);
    if (!initialized)
    {
      CHECK(map.modificationCount() == count);
      CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
      CHECK(*node.brush().face(*face).sourceDisplacement() == before);
    }
    REQUIRE(initialized);
    CHECK(map.modificationCount() == count + 1);
    CHECK(node.brush().face(*face).sourceDisplacement()->canEditAlphas());
    CHECK(
      node.brush().face(*face).sourceDisplacement()->alphas()
      == std::vector<double>(25, 0));
    CHECK_FALSE(initializeSourceDisplacementAlphas(map));
    REQUIRE(setSourceDisplacementAlpha(map, 2, 2, 17.5));
    CHECK(
      node.brush().face(*face).sourceDisplacement()->positions() == before.positions());
    const auto authored = map.vmfScene()->serialize(map.worldNode());
    map.undoCommand();
    CHECK(node.brush().face(*face).sourceDisplacement()->alpha(2, 2) == 0);
    CHECK(node.brush().face(*face).sourceDisplacement()->canEditAlphas());
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    CHECK(node.brush().face(*face).sourceDisplacement()->canInitializeAlphas());
    map.redoCommand();
    map.redoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == authored);
    const auto savePath = env.dir() / "initialized alpha SaveAs.vmf";
    REQUIRE(map.saveAs(savePath).is_success());
    CHECK(readBinary(originalPath) == original);
    auto reopenedFixture = MapFixture{};
    auto& reopened = reopenedFixture.load(savePath, config);
    auto& reopenedNode = ramp(reopened);
    const auto reopenedFace = reopenedNode.brush().findFace(vm::vec3d{0, 0, 1});
    REQUIRE(reopenedFace);
    CHECK(
      reopenedNode.brush().face(*reopenedFace).sourceDisplacement()->alpha(2, 2) == 17.5);
    CHECK_FALSE(reopenedNode.brush()
                  .face(*reopenedFace)
                  .sourceDisplacement()
                  ->canInitializeAlphas());
    deselectAll(map);
    selectNodes(map, {&node});
    const auto cloneCount = map.modificationCount();
    duplicateSelectedNodes(map);
    REQUIRE(map.selection().brushes.size() == 1);
    const auto* clone = map.selection().brushes.front();
    REQUIRE(clone != &node);
    CHECK(map.modificationCount() == cloneCount + 1);
    const auto clonedFace = clone->brush().findFace(vm::vec3d{0, 0, 1});
    REQUIRE(clonedFace);
    REQUIRE(clone->brush().face(*clonedFace).sourceDisplacement());
    CHECK(clone->brush().face(*clonedFace).sourceDisplacement()->alpha(2, 2) == 17.5);
    CHECK(map.vmfScene()->serialize(map.worldNode()) != authored);
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == authored);
    CHECK_NOTHROW(map.vmfScene()->validateDuplication({&node}));
    deselectAll(map);
    selectNodes(map, {&node});
    const auto delta = vm::vec3d{96, 0, 0};
    REQUIRE(
      transformSelection(map, "Move initialized alpha", vm::translation_matrix(delta)));
    const auto moved = map.vmfScene()->serialize(map.worldNode());
    CHECK(moved != authored);
    CHECK(
      node.brush().face(*face).sourceDisplacement()->positions()[12]
      == before.positions()[12] + delta);
    REQUIRE(map.saveAs(savePath).is_success());
    auto movedFixture = MapFixture{};
    auto& movedMap = movedFixture.load(savePath, config);
    auto& movedNode = ramp(movedMap);
    const auto movedFace = movedNode.brush().findFace(vm::vec3d{0, 0, 1});
    REQUIRE(movedFace);
    CHECK(movedNode.brush().face(*movedFace).sourceDisplacement()->alpha(2, 2) == 17.5);
    CHECK(
      movedNode.brush().face(*movedFace).sourceDisplacement()->positions()[12]
      == before.positions()[12] + delta);
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == authored);
    map.redoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == moved);
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == authored);
    CHECK(readBinary(originalPath) == original);

    const auto plainPath = env.dir() / "ordinary clone control.vmf";
    writeBinary(plainPath, nativeRamp(false));
    auto plainFixture = MapFixture{};
    auto& plain = plainFixture.load(plainPath, config);
    auto& plainNode = ramp(plain);
    selectNodes(plain, {&plainNode});
    duplicateSelectedNodes(plain);
    REQUIRE(plain.selection().brushes.size() == 1);
    CHECK(plain.selection().brushes.front() != &plainNode);
  }
  SECTION("explicit row creation is an undo boundary with normal collation enabled")
  {
    map.setIsCommandCollationEnabled(true);
    REQUIRE(setSourceDisplacementDistance(map, 2, 2, 24));
    const auto distanceOnly = map.vmfScene()->serialize(map.worldNode());
    REQUIRE(initializeSourceDisplacementAlphas(map));
    REQUIRE(setSourceDisplacementAlpha(map, 2, 2, 17.5));
    REQUIRE(setSourceDisplacementAlpha(map, 2, 2, 23.25));
    const auto authored = map.vmfScene()->serialize(map.worldNode());
    map.undoCommand();
    CHECK(node.brush().face(*face).sourceDisplacement()->alpha(2, 2) == 0);
    CHECK(node.brush().face(*face).sourceDisplacement()->canEditAlphas());
    map.undoCommand();
    CHECK(node.brush().face(*face).sourceDisplacement()->canInitializeAlphas());
    CHECK(map.vmfScene()->serialize(map.worldNode()) == distanceOnly);
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    map.redoCommand();
    map.redoCommand();
    map.redoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == authored);
    CHECK(node.brush().face(*face).sourceDisplacement()->alpha(2, 2) == 23.25);
  }
  SECTION("no selection and a plain side do not create data")
  {
    deselectAll(map);
    const auto count = map.modificationCount();
    CHECK_FALSE(initializeSourceDisplacementAlphas(map));
    selectBrushFaces(
      map, {BrushFaceHandle{node, (*face + 1) % node.brush().faceCount()}});
    CHECK_FALSE(initializeSourceDisplacementAlphas(map));
    CHECK(map.modificationCount() == count);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  }
  SECTION("explicit read-only preview cannot initialize even a valid absent table")
  {
    auto previewConfig = config;
    previewConfig.readOnlyVmfPreview = true;
    auto previewFixture = MapFixture{};
    auto& preview = previewFixture.load(originalPath, previewConfig);
    auto& previewNode = ramp(preview);
    const auto previewFace = previewNode.brush().findFace(vm::vec3d{0, 0, 1});
    REQUIRE(previewFace);
    selectBrushFaces(preview, {BrushFaceHandle{previewNode, *previewFace}});
    const auto count = preview.modificationCount();
    CHECK_FALSE(initializeSourceDisplacementAlphas(preview));
    CHECK(preview.modificationCount() == count);
    CHECK(preview.vmfScene()->serialize(preview.worldNode()) == original);
  }
}

TEST_CASE(
  "VmfMap displacement alpha command preserves geometry and exact history", "[vmf]")
{
  auto env = fs::TestEnvironment{};
  const auto originalPath = env.dir() / "alpha original.vmf";
  const auto original = nativeDisplacementRoom();
  writeBinary(originalPath, original);
  const auto config =
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}};
  auto fixture = MapFixture{};
  auto& map = fixture.load(originalPath, config);
  auto& node = ramp(map);
  const auto index = node.brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(index);
  REQUIRE(node.brush().face(*index).sourceDisplacement());
  selectBrushFaces(map, {BrushFaceHandle{node, *index}});
  const auto before = *node.brush().face(*index).sourceDisplacement();
  const auto positions = filePositions(map);
  const auto bounds = node.physicalBounds();
  REQUIRE(before.canEditAlphas());
  CHECK(before.alpha(2, 2) == 128);
  // Actual pre-existing distance command controls the alpha publish gate.
  REQUIRE(setSourceDisplacementDistance(map, 2, 2, 24));
  CHECK(node.physicalBounds().max.z() == 88);
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  const auto count = map.modificationCount();
  SECTION("no-op and invalid input never add history or mutate source")
  {
    CHECK(setSourceDisplacementAlpha(map, 2, 2, 128));
    CHECK_FALSE(setSourceDisplacementAlpha(map, 5, 2, 17));
    CHECK_FALSE(setSourceDisplacementAlpha(map, 2, 5, 17));
    CHECK_FALSE(setSourceDisplacementAlpha(map, 2, 2, -1));
    CHECK_FALSE(setSourceDisplacementAlpha(map, 2, 2, 256));
    CHECK(map.modificationCount() == count);
    CHECK(*node.brush().face(*index).sourceDisplacement() == before);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  }
  SECTION("requires exactly one selected native displacement face")
  {
    deselectAll(map);
    CHECK_FALSE(setSourceDisplacementAlpha(map, 2, 2, 17));
    const auto ordinary = (*index + 1) % node.brush().faceCount();
    selectBrushFaces(map, {BrushFaceHandle{node, ordinary}});
    CHECK_FALSE(setSourceDisplacementAlpha(map, 2, 2, 17));
    deselectAll(map);
    selectBrushFaces(
      map, {BrushFaceHandle{node, ordinary}, BrushFaceHandle{node, *index}});
    CHECK_FALSE(setSourceDisplacementAlpha(map, 2, 2, 17));
    CHECK(map.modificationCount() == count);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  }
  SECTION("fractional scalar save reopen undo redo and subsequent movement")
  {
    const auto weights = [&] {
      auto& cache = node.brushRendererBrushCache();
      cache.validateVertexCache(node);
      const auto& faces = cache.cachedFacesSortedByMaterial();
      const auto found = std::find_if(faces.begin(), faces.end(), [](const auto& face) {
        return bool(face.face->sourceDisplacement());
      });
      REQUIRE(found != faces.end());
      for (const auto& face : faces)
      {
        if (!face.face->sourceDisplacement())
        {
          CHECK(
            gl::getVertexComponent<3>(
              cache.cachedVertices()[face.indexOfFirstVertexRelativeToBrush])[0]
            == 0);
        }
      }
      const auto first = found->indexOfFirstVertexRelativeToBrush;
      return std::array<float, 3>{
        gl::getVertexComponent<3>(cache.cachedVertices()[first])[0],
        gl::getVertexComponent<3>(cache.cachedVertices()[first + 12])[0],
        gl::getVertexComponent<3>(cache.cachedVertices()[first + 4])[0]};
    };
    // Populate the real node cache before a geometry-identical scalar command.
    CHECK(weights() == std::array<float, 3>{0, static_cast<float>(128.0 / 255.0), 1});
    REQUIRE(setSourceDisplacementAlpha(map, 2, 2, 17.5));
    CHECK(weights() == std::array<float, 3>{0, static_cast<float>(17.5 / 255.0), 1});
    CHECK(map.modificationCount() == count + 1);
    REQUIRE(map.undoCommandName());
    CHECK(*map.undoCommandName() == "Change Displacement Alpha");
    const auto after = node.brush().face(*index).sourceDisplacement();
    CHECK(after->alpha(2, 2) == 17.5);
    CHECK(after->positions() == before.positions());
    CHECK(after->basePositions() == before.basePositions());
    CHECK(after->normals() == before.normals());
    CHECK(after->indices() == before.indices());
    CHECK(node.physicalBounds() == bounds);
    CHECK(filePositions(map) == positions);
    auto hits = PickResult{};
    pick(map, vm::ray3d{{32, 32, 128}, {0, 0, -1}}, hits);
    REQUIRE_FALSE(hits.empty());
    CHECK(hits.all()[0].distance() == Catch::Approx(48));
    const auto outputPath = env.dir() / "alpha saved.vmf";
    REQUIRE(map.saveAs(outputPath).is_success());
    auto expected = original;
    const auto row = std::string{"row2 \"0 64 128 192 255\""};
    const auto offset = expected.find(row);
    REQUIRE(offset != std::string::npos);
    expected.replace(offset, row.size(), "row2 \"0 64 17.5 192 255\"");
    CHECK(readBinary(outputPath) == expected);
    CHECK(readBinary(originalPath) == original);
    auto reopened = MapFixture{};
    auto& loaded = reopened.load(outputPath, config);
    const auto reopenedMesh = ramp(loaded).brush().face(*index).sourceDisplacement();
    REQUIRE(reopenedMesh);
    CHECK(reopenedMesh->alpha(2, 2) == 17.5);
    CHECK(reopenedMesh->positions() == before.positions());
    REQUIRE(loaded.save().is_success());
    CHECK(readBinary(outputPath) == expected);
    const auto savedCount = map.modificationCount();
    CHECK(setSourceDisplacementAlpha(map, 2, 2, 17.5));
    CHECK(map.modificationCount() == savedCount);
    map.undoCommand();
    CHECK(*node.brush().face(*index).sourceDisplacement() == before);
    CHECK(weights() == std::array<float, 3>{0, static_cast<float>(128.0 / 255.0), 1});
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    map.redoCommand();
    CHECK(weights() == std::array<float, 3>{0, static_cast<float>(17.5 / 255.0), 1});
    CHECK(map.vmfScene()->serialize(map.worldNode()) == expected);
    deselectAll(map);
    selectNodes(map, {&node});
    REQUIRE(translateSelection(map, {16, 8, 4}));
    CHECK(node.brush().face(*index).sourceDisplacement()->alpha(2, 2) == 17.5);
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == expected);
  }
}

TEST_CASE("VmfMap displacement distance undo and safe save", "[vmf]")
{
  auto env = fs::TestEnvironment{};
  const auto originalPath = env.dir() / "displacement.vmf";
  const auto outputPath = env.dir() / "displacement edited.vmf";
  const auto original = nativeDisplacementRoom();
  writeBinary(originalPath, original);
  auto fixture = MapFixture{};
  auto& map = fixture.load(
    originalPath,
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  auto& node = ramp(map);
  const auto index = node.brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(index);
  REQUIRE(node.brush().face(*index).sourceDisplacement());
  selectBrushFaces(map, {BrushFaceHandle{node, *index}});
  const auto count = map.modificationCount();
  auto hits = PickResult{};
  pick(map, vm::ray3d{{32, 32, 128}, {0, 0, -1}}, hits);
  REQUIRE_FALSE(hits.empty());
  CHECK(hits.all()[0].distance() == Catch::Approx(48));
  REQUIRE(setSourceDisplacementDistance(map, 2, 2, 24));
  CHECK(map.modificationCount() == count + 1);
  CHECK(node.physicalBounds().max.z() == 88);
  REQUIRE(map.undoCommandName());
  CHECK(*map.undoCommandName() == "Change Displacement Distance");
  hits = PickResult{};
  pick(map, vm::ray3d{{32, 32, 128}, {0, 0, -1}}, hits);
  REQUIRE_FALSE(hits.empty());
  CHECK(hits.all()[0].distance() == Catch::Approx(40));
  const auto changedCount = map.modificationCount();
  CHECK_FALSE(setSourceDisplacementDistance(map, 5, 2, 10));
  CHECK_FALSE(setSourceDisplacementDistance(map, 2, 2, 10000));
  CHECK(map.modificationCount() == changedCount);
  CHECK(node.brush().face(*index).sourceDisplacement()->distance(2, 2) == 24);
  REQUIRE(setSourceDisplacementDistance(map, 2, 2, 24));
  CHECK(map.modificationCount() == changedCount);
  map.undoCommand();
  CHECK(node.brush().face(*index).sourceDisplacement()->distance(2, 2) == 16);
  CHECK(node.physicalBounds().max.z() == 80);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  map.redoCommand();
  CHECK(node.brush().face(*index).sourceDisplacement()->distance(2, 2) == 24);
  REQUIRE(map.saveAs(outputPath).is_success());
  auto expected = original;
  const auto sample = expected.find("+0  16  0");
  REQUIRE(sample != std::string::npos);
  expected.replace(sample, 9, "+0  24  0");
  CHECK(readBinary(outputPath) == expected);
  CHECK(readBinary(originalPath) == original);
  auto reopened = MapFixture{};
  auto& loaded = reopened.load(
    outputPath,
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  CHECK(ramp(loaded).brush().face(*index).sourceDisplacement()->distance(2, 2) == 24);
  CHECK(ramp(loaded).physicalBounds().max.z() == 88);
}

TEST_CASE("VmfMap", "[vmf]")
{
  const auto config = MapFixtureConfig{
    .mapFormat = MapFormat::SourceVMF,
    .worldBounds = vm::bbox3d{4096},
  };

  SECTION("native disk load no-op save and clipboard preserve bindings and bytes")
  {
    const auto fractional = GENERATE(false, true);
    auto env = fs::TestEnvironment{};
    const auto path = env.dir() / "native ramp.vmf";
    const auto original = nativeRamp(fractional, true);
    writeBinary(path, original);
    auto fixture = MapFixture{};
    auto& map = fixture.load(path, config);
    REQUIRE(map.worldNode().mapFormat() == MapFormat::SourceVMF);
    CHECK(map.path() == path);
    CHECK(map.persistent());
    CHECK_FALSE(map.modified());
    const auto& brush = ramp(map).brush();
    CHECK(brush.faceCount() == 6u);
    CHECK(brush.vertexCount() == 8u);
    CHECK(brush.bounds().min == vm::vec3d{0, 0, 0});
    CHECK(brush.bounds().max.x() == 64.0);
    CHECK(brush.bounds().max.y() == 64.0);
    CHECK(
      brush.bounds().max.z() == Catch::Approx(fractional ? 64.0001 : 64.0).margin(1e-9));
    REQUIRE(map.save().is_success());
    CHECK(readBinary(path) == original);
    CHECK_FALSE(map.modified());

    selectNodes(map, {&ramp(map)});
    const auto positions = filePositions(map);
    const auto modificationCount = map.modificationCount();
    const auto clipboard = serializeSelectedNodes(map);
    CHECK(clipboard.starts_with("// SourceBroom native VMF copy\n"));
    CHECK(copySelectedNodes(map).starts_with("// SourceBroom native VMF copy "));
    CHECK(filePositions(map) == positions);
    CHECK(map.modificationCount() == modificationCount);
    CHECK_FALSE(map.modified());
    REQUIRE(map.save().is_success());
    CHECK(readBinary(path) == original);
    const auto copy = env.dir() / "clipboard control.vmf";
    REQUIRE(map.saveAs(copy).is_success());
    CHECK(readBinary(copy) == original);
    CHECK(readBinary(path) == original);
    CHECK(filePositions(map) == positions);
  }

  SECTION(
    "normal transform native Save As reopen undo and redo preserve exact invariants")
  {
    const auto fractional = GENERATE(false, true);
    const auto delta = GENERATE(vm::vec3d{16, 8, 4}, vm::vec3d{0.125, -0.5, 0.25});
    auto env = fs::TestEnvironment{};
    const auto path = env.dir() / "original.vmf";
    const auto editedPath = env.dir() / "edited.vmf";
    const auto original = nativeRamp(fractional);
    writeBinary(path, original);
    auto fixture = MapFixture{};
    auto& map = fixture.load(path, config);
    REQUIRE(map.worldNode().mapFormat() == MapFormat::SourceVMF);
    auto& node = ramp(map);
    const auto before = node.brush();
    const auto positions = filePositions(map);
    selectNodes(map, {&node});
    map.editorContext().setAlignmentLock(false);
    const auto transform = vm::translation_matrix(delta);
    REQUIRE(transformSelection(map, "Translate native VMF ramp", transform));
    REQUIRE(map.modified());
    const auto moved = node.brush();
    REQUIRE(moved.faceCount() == before.faceCount());
    CHECK(moved.bounds().min == delta);
    CHECK(moved.bounds().max.x() == 64.0 + delta.x());
    CHECK(moved.bounds().max.y() == 64.0 + delta.y());
    CHECK(
      moved.bounds().max.z()
      == Catch::Approx((fractional ? 64.0001 : 64.0) + delta.z()).margin(1e-9));
    for (size_t i = 0; i < moved.faceCount(); ++i)
    {
      REQUIRE(moved.face(i).preservesPlanePrecision());
      for (size_t p = 0; p < before.face(i).points().size(); ++p)
      {
        CHECK(moved.face(i).points()[p] == transform * before.face(i).points()[p]);
      }
      CHECK(moved.face(i).uvAttributes() == before.face(i).uvAttributes());
      CHECK(
        moved.face(i).takeUvCoordSystemSnapshot()
        == before.face(i).takeUvCoordSystemSnapshot());
    }
    CHECK(filePositions(map) == positions);
    const auto clipboard = serializeSelectedNodes(map);
    CHECK_FALSE(clipboard.empty());
    CHECK(filePositions(map) == positions);
    REQUIRE(map.saveAs(editedPath).is_success());
    CHECK(map.path() == editedPath);
    CHECK_FALSE(map.modified());
    CHECK(readBinary(path) == original);
    const auto saved = readBinary(editedPath);
    REQUIRE(saved != original);
    checkOnlyPlaneTokensChanged(original, saved);

    auto reopenedFixture = MapFixture{};
    auto& reopened = reopenedFixture.load(editedPath, config);
    REQUIRE(reopened.worldNode().mapFormat() == MapFormat::SourceVMF);
    checkReopenedBrush(ramp(reopened).brush(), moved);
    CHECK(filePositions(reopened) == positions);
    REQUIRE(reopened.save().is_success());
    CHECK(readBinary(editedPath) == saved);

    map.undoCommand();
    CHECK(node.brush() == before);
    CHECK(filePositions(map) == positions);
    CHECK(map.modified()); // Disk still contains the saved transformed state.
    const auto undonePath = env.dir() / "undone.vmf";
    REQUIRE(map.saveTo(undonePath).is_success());
    CHECK(readBinary(undonePath) == original);
    CHECK(map.modified()); // saveTo must not change the save point or backing path.
    CHECK(map.path() == editedPath);
    map.redoCommand();
    CHECK(node.brush() == moved);
    CHECK(filePositions(map) == positions);
    CHECK_FALSE(map.modified());
    const auto redonePath = env.dir() / "redone.vmf";
    REQUIRE(map.saveTo(redonePath).is_success());
    CHECK(readBinary(redonePath) == saved);
    REQUIRE(map.save().is_success());
    CHECK(readBinary(editedPath) == saved);
    CHECK(readBinary(path) == original);
  }

  SECTION(
    "externally changed backing destination is refused without clearing dirty state")
  {
    auto env = fs::TestEnvironment{};
    const auto path = env.dir() / "external change.vmf";
    const auto original = nativeRamp(true);
    writeBinary(path, original);
    auto fixture = MapFixture{};
    auto& map = fixture.load(path, config);
    selectNodes(map, {&ramp(map)});
    map.editorContext().setAlignmentLock(false);
    REQUIRE(transformSelection(
      map,
      "Translate before external change",
      vm::translation_matrix(vm::vec3d{16, 8, 4})));
    REQUIRE(map.modified());
    const auto moved = ramp(map).brush();
    const auto positions = filePositions(map);
    const auto modificationCount = map.modificationCount();
    const auto external = original + "// independently changed on disk\r\n";
    writeBinary(path, external);
    const auto files = env.directoryContents({});
    CHECK(map.save().is_error());
    CHECK(readBinary(path) == external);
    CHECK(map.path() == path);
    CHECK(map.modified());
    CHECK(map.modificationCount() == modificationCount);
    CHECK(ramp(map).brush() == moved);
    CHECK(filePositions(map) == positions);
    CHECK(env.directoryContents({}) == files);
    const auto recoveredPath = env.dir() / "recovered.vmf";
    REQUIRE(map.saveAs(recoveredPath).is_success());
    checkOnlyPlaneTokensChanged(original, readBinary(recoveredPath));
    CHECK(readBinary(path) == external);
    CHECK_FALSE(map.modified());
  }

  SECTION("default locked transforms retain texel mapping without preview dimensions")
  {
    auto env = fs::TestEnvironment{};
    const auto path = env.dir() / "locked native ramp.vmf";
    const auto original = nativeRamp(true);
    writeBinary(path, original);
    auto fixture = MapFixture{};
    auto& map = fixture.load(path, config);
    REQUIRE(map.editorContext().alignmentLock());
    const auto before = ramp(map).brush();
    for (const auto& face : before.faces())
    {
      REQUIRE(face.material() == nullptr);
      REQUIRE(face.textureSize() == vm::vec2f{1, 1});
    }
    const auto delta = vm::vec3d{16, 0, 0};
    selectNodes(map, {&ramp(map)});
    REQUIRE(transformSelection(map, "Locked native move", vm::translation_matrix(delta)));
    for (const auto& face : ramp(map).brush().faces())
    {
      CHECK(face.uvAttributes().offset.x() == -63.875f);
    }
    const auto edited = env.dir() / "locked edited.vmf";
    REQUIRE(map.saveAs(edited).is_success());
    auto recovered = MapFixture{};
    auto& reopened = recovered.load(edited, config);
    for (const auto& face : before.faces())
    {
      const auto found = std::ranges::find(
        ramp(reopened).brush().faces(), face.lineNumber(), &BrushFace::lineNumber);
      REQUIRE(found != ramp(reopened).brush().faces().end());
      const auto oldAxes = face.takeUvCoordSystemSnapshot();
      const auto newAxes = found->takeUvCoordSystemSnapshot();
      REQUIRE(oldAxes);
      REQUIRE(newAxes);
      const auto& oldUv = face.uvAttributes();
      const auto& newUv = found->uvAttributes();
      const auto p = face.points()[0];
      const auto q = p + delta;
      CHECK(
        vm::dot(oldAxes->uAxis, p) / oldUv.scale.x() + oldUv.offset.x()
        == Catch::Approx(vm::dot(newAxes->uAxis, q) / newUv.scale.x() + newUv.offset.x())
             .margin(0.00001));
      CHECK(
        vm::dot(oldAxes->vAxis, p) / oldUv.scale.y() + oldUv.offset.y()
        == Catch::Approx(vm::dot(newAxes->vAxis, q) / newUv.scale.y() + newUv.offset.y())
             .margin(0.00001));
    }
    REQUIRE(map.canUndoCommand());
    map.undoCommand();
    const auto undone = env.dir() / "locked undone.vmf";
    REQUIRE(map.saveAs(undone).is_success());
    CHECK(readBinary(undone) == original);
    CHECK(readBinary(path) == original);
  }

  SECTION("plain native affine routes preserve planes UVs bindings and exact history")
  {
    const auto operation = GENERATE(0, 1, 2);
    const auto lockUv = GENERATE(false, true);
    auto env = fs::TestEnvironment{};
    const auto path = env.dir() / "plain affine original.vmf";
    const auto original = nativeRamp(true);
    writeBinary(path, original);
    auto fixture = MapFixture{};
    auto& map = fixture.load(path, config);
    auto& node = ramp(map);
    const auto before = node.brush();
    const auto positions = filePositions(map);
    auto matrix = vm::scaling_matrix(vm::vec3d{2, 1.5, 0.5});
    if (operation == 1)
    {
      matrix = vm::mat4x4d::identity();
      matrix[1][0] = 0.25;
    }
    else if (operation == 2)
    {
      matrix = vm::scaling_matrix(vm::vec3d{-1, 1, 1});
    }
    selectNodes(map, {&node});
    map.editorContext().setAlignmentLock(lockUv);
    if (operation == 0)
    {
      REQUIRE(scaleSelection(map, {0, 0, 0}, {2, 1.5, 0.5}));
    }
    else if (operation == 1)
    {
      REQUIRE(transformSelection(map, "Plain native shear", matrix));
    }
    else
    {
      REQUIRE(flipSelection(map, {0, 0, 0}, vm::axis::x));
    }
    const auto changed = node.brush();
    CHECK(changed != before);
    CHECK(changed.faceCount() == before.faceCount());
    CHECK(filePositions(map) == positions);
    for (const auto& face : before.faces())
    {
      const auto found =
        std::ranges::find(changed.faces(), face.lineNumber(), &BrushFace::lineNumber);
      REQUIRE(found != changed.faces().end());
      const auto oldAxes = face.takeUvCoordSystemSnapshot();
      const auto newAxes = found->takeUvCoordSystemSnapshot();
      REQUIRE(oldAxes);
      REQUIRE(newAxes);
      const auto& oldUv = face.uvAttributes();
      const auto& newUv = found->uvAttributes();
      for (const auto& point : face.points())
      {
        const auto transformed = matrix * point;
        CHECK(
          vm::dot(found->boundary().normal, transformed)
          == Catch::Approx(found->boundary().distance).margin(0.000001));
        if (lockUv)
        {
          CHECK(
            vm::dot(oldAxes->uAxis, point) / oldUv.scale.x() + oldUv.offset.x()
            == Catch::Approx(
                 vm::dot(newAxes->uAxis, transformed) / newUv.scale.x()
                 + newUv.offset.x())
                 .margin(0.0001));
          CHECK(
            vm::dot(oldAxes->vAxis, point) / oldUv.scale.y() + oldUv.offset.y()
            == Catch::Approx(
                 vm::dot(newAxes->vAxis, transformed) / newUv.scale.y()
                 + newUv.offset.y())
                 .margin(0.0001));
        }
      }
    }
    const auto savedPath = env.dir() / "plain affine saved.vmf";
    REQUIRE(map.saveAs(savedPath).is_success());
    const auto saved = readBinary(savedPath);
    CHECK(saved != original);
    CHECK(readBinary(path) == original);
    auto reopenedFixture = MapFixture{};
    auto& reopened = reopenedFixture.load(savedPath, config);
    checkReopenedBrush(ramp(reopened).brush(), changed);
    CHECK(filePositions(reopened) == positions);
    REQUIRE(reopened.save().is_success());
    CHECK(readBinary(savedPath) == saved);
    map.undoCommand();
    CHECK(node.brush() == before);
    const auto undone = env.dir() / "plain affine undone.vmf";
    REQUIRE(map.saveTo(undone).is_success());
    CHECK(readBinary(undone) == original);
    map.redoCommand();
    CHECK(node.brush() == changed);
    const auto redone = env.dir() / "plain affine redone.vmf";
    REQUIRE(map.saveTo(redone).is_success());
    CHECK(readBinary(redone) == saved);
  }

  SECTION(
    "native new map resolves its VMF starter without retaining saved-file association")
  {
    auto env = fs::TestEnvironment{};
    const auto starter = env.dir() / "native starter.vmf";
    const auto original = nativeRamp(true);
    writeBinary(starter, original);
    auto nativeConfig = config;
    nativeConfig.mapFormat = MapFormat::SourceVMF;
    nativeConfig.gameInfo.gameConfig.fileFormats = {{"Source VMF", starter}};
    auto fixture = MapFixture{};
    auto& map = fixture.create(nativeConfig);
    REQUIRE(map.vmfScene());
    CHECK(map.worldNode().mapFormat() == MapFormat::SourceVMF);
    CHECK_FALSE(map.persistent());
    CHECK_FALSE(map.modified());
    CHECK(map.path() != starter);
    CHECK(map.worldNode().defaultLayer()->childCount() == 2);
    const auto saved = env.dir() / "new native map.vmf";
    REQUIRE(map.saveAs(saved).is_success());
    CHECK(readBinary(saved) == original);
    CHECK(readBinary(starter) == original);
    REQUIRE(createBrush(map, nativeCubePoints()));
    REQUIRE(map.save().is_success());
    auto reopenedFixture = MapFixture{};
    auto& reopened = reopenedFixture.load(saved, config);
    CHECK(reopened.worldNode().defaultLayer()->childCount() == 3);
    CHECK(readBinary(starter) == original);
  }

  SECTION(
    "native counters reserve large leading-zero group and side IDs without narrowing or "
    "reuse")
  {
    auto env = fs::TestEnvironment{};
    const auto path = env.dir() / "native ID control.vmf";
    auto original = nativeRamp(false);
    const auto groupId = std::string{"000900719925474099300000000000"};
    const auto at = original.find("editor { \"color\"");
    REQUIRE(at != std::string::npos);
    original.insert(
      at, "group { \"id\" \"" + groupId + "\" editor { color \"1 2 3\" } }\r\n");
    const auto oldSide = std::string{"\"id\" \"8\""};
    const auto sideAt = original.find(oldSide);
    REQUIRE(sideAt != std::string::npos);
    original.replace(sideAt, oldSide.size(), "\"id\" \"000800719925474099300000000000\"");
    writeBinary(path, original);
    auto fixture = MapFixture{};
    auto& map = fixture.load(path, config);
    const auto definition = EntityDefinition{
      .name = "info_target",
      .pointEntityDefinition = PointEntityDefinition{.bounds = vm::bbox3d{8}}};
    auto* point = createPointEntity(map, definition, vm::vec3d{16, 16, 16});
    REQUIRE(point);
    CHECK(map.vmfScene()->nativeId(*point) == "900719925474099300000000001");
    map.undoCommand();
    REQUIRE(map.worldNode().defaultLayer()->childCount() == 3);
    REQUIRE(dynamic_cast<GroupNode*>(&nativeNode(map, groupId)));
    REQUIRE(createBrush(map, nativeCubePoints()));
    auto* cube = map.selection().brushes.front();
    REQUIRE(map.vmfScene()->nativeId(*cube) == "900719925474099300000000002");
    const auto positions = filePositions(map);
    const auto saved = env.dir() / "large native IDs.vmf";
    REQUIRE(map.saveAs(saved).is_success());
    const auto bytes = readBinary(saved);
    CHECK(bytes.find("\"800719925474099300000000001\"") != std::string::npos);
    CHECK(nativeFragment(bytes, groupId) == nativeFragment(original, groupId));
    CHECK(filePositions(map) == positions);
    auto reopenedFixture = MapFixture{};
    auto& reopened = reopenedFixture.load(saved, config);
    CHECK(reopened.worldNode().defaultLayer()->childCount() == 4);
    CHECK(dynamic_cast<BrushNode*>(&nativeNode(reopened, "900719925474099300000000002")));
    CHECK(readBinary(path) == original);
  }

  SECTION(
    "fresh native duplicates retain distinct side sets through transform and history")
  {
    auto env = fs::TestEnvironment{};
    const auto path = env.dir() / "fresh duplicate control.vmf";
    writeBinary(path, nativeRamp(false));
    auto fixture = MapFixture{};
    auto& map = fixture.load(path, config);
    REQUIRE(createBrush(map, nativeCubePoints()));
    REQUIRE(map.vmfScene()->nativeId(*map.selection().brushes.front()) == "10");
    const auto before = env.dir() / "before fresh duplicate.vmf";
    REQUIRE(map.saveAs(before).is_success());
    const auto beforeBytes = readBinary(before);
    duplicateSelectedNodes(map);
    REQUIRE(map.selection().brushes.size() == 1);
    auto* duplicate = map.selection().brushes.front();
    REQUIRE(map.vmfScene()->nativeId(*duplicate) == "11");
    REQUIRE(map.worldNode().defaultLayer()->childCount() == 4);
    map.editorContext().setAlignmentLock(false);
    REQUIRE(transformSelection(
      map, "Move fresh duplicate", vm::translation_matrix(vm::vec3d{64, 0, 0})));
    const auto data = duplicate->brush();
    const auto positions = filePositions(map);
    const auto saved = env.dir() / "fresh duplicate.vmf";
    REQUIRE(map.saveAs(saved).is_success());
    const auto bytes = readBinary(saved);
    auto reopenedFixture = MapFixture{};
    auto& reopened = reopenedFixture.load(saved, config);
    checkReopenedBrush(
      dynamic_cast<BrushNode&>(nativeNode(reopened, "11")).brush(), data, false);
    CHECK(nativeFragment(bytes, "10") == nativeFragment(beforeBytes, "10"));
    map.undoCommand();
    map.undoCommand();
    const auto undone = env.dir() / "fresh duplicate undone.vmf";
    REQUIRE(map.saveAs(undone).is_success());
    CHECK(readBinary(undone) == beforeBytes);
    map.redoCommand();
    map.redoCommand();
    CHECK(filePositions(map) == positions);
    const auto redone = env.dir() / "fresh duplicate redone.vmf";
    REQUIRE(map.saveAs(redone).is_success());
    CHECK(readBinary(redone) == bytes);
  }

  SECTION(
    "native brush entity wrapping whole and partial duplication preserve ownership and "
    "metadata")
  {
    auto env = fs::TestEnvironment{};
    const auto path = env.dir() / "native ownership control.vmf";
    const auto original = nativeRamp(true);
    writeBinary(path, original);
    auto fixture = MapFixture{};
    auto& map = fixture.load(path, config);
    auto* brush = &ramp(map);
    selectNodes(map, {brush});
    const auto definition = EntityDefinition{.name = "func_detail"};
    auto* owner = createBrushEntity(map, definition);
    REQUIRE(owner);
    REQUIRE(map.vmfScene()->nativeId(*owner) == "10");
    CHECK(brush->parent() == owner);
    CHECK(map.vmfScene()->nativeId(*brush) == "2");
    const auto single = env.dir() / "single native owner.vmf";
    REQUIRE(map.saveAs(single).is_success());
    const auto singleBytes = readBinary(single);
    CHECK(nativeFragment(singleBytes, "2") == nativeFragment(original, "2"));
    deselectAll(map);
    REQUIRE(createBrush(map, nativeCubePoints()));
    auto* fresh = map.selection().brushes.front();
    REQUIRE(fresh->parent() == map.worldNode().defaultLayer());
    deselectAll(map);
    REQUIRE(reparentNodes(map, {{owner, {fresh}}}));
    REQUIRE(fresh->parent() == owner);
    REQUIRE(owner->childCount() == 2);
    REQUIRE(map.selection().nodes.empty());
    selectNodes(map, {fresh});
    const auto noOpPositions = filePositions(map);
    const auto noOpUndo = map.undoCommandName();
    REQUIRE(reparentNodes(map, {{owner, {fresh}}}));
    CHECK(map.undoCommandName() == noOpUndo);
    CHECK(filePositions(map) == noOpPositions);
    deselectAll(map);
    selectNodes(map, owner->children());
    REQUIRE(map.selection().brushes.size() == 2);
    duplicateSelectedNodes(map);
    REQUIRE(map.selection().brushes.size() == 2);
    auto* whole = dynamic_cast<EntityNode*>(map.selection().brushes.front()->parent());
    REQUIRE(whole);
    REQUIRE(whole != owner);
    REQUIRE(whole->childCount() == 2);
    const auto wholeId = map.vmfScene()->nativeId(*whole);
    deselectAll(map);
    selectNodes(map, {brush});
    duplicateSelectedNodes(map);
    REQUIRE(map.selection().brushes.size() == 1);
    auto* partial = dynamic_cast<EntityNode*>(map.selection().brushes.front()->parent());
    REQUIRE(partial);
    REQUIRE(partial != owner);
    REQUIRE(partial->childCount() == 1);
    const auto partialId = map.vmfScene()->nativeId(*partial);
    const auto saved = env.dir() / "native ownership duplicates.vmf";
    REQUIRE(map.saveAs(saved).is_success());
    const auto bytes = readBinary(saved);
    auto reopenedFixture = MapFixture{};
    auto& reopened = reopenedFixture.load(saved, config);
    CHECK(nativeNode(reopened, "10").childCount() == 2);
    CHECK(nativeNode(reopened, wholeId).childCount() == 2);
    CHECK(nativeNode(reopened, partialId).childCount() == 1);
    CHECK(nativeFragment(bytes, "9") == nativeFragment(original, "9"));
    CHECK(nativeFragment(bytes, "2") == nativeFragment(original, "2"));

    // Reopening makes the owner/solid original native subtrees. Editing a child
    // then deleting its ancestor must remove only that highest source span.
    auto deletionFixture = MapFixture{};
    auto& deletion = deletionFixture.load(single, config);
    selectNodes(deletion, {&nativeNode(deletion, "2")});
    REQUIRE(transformSelection(
      deletion,
      "Edit child before ancestor deletion",
      vm::translation_matrix(vm::vec3d{16, 0, 0})));
    // The selected last brush implicitly removes its now-empty native owner.
    REQUIRE(removeSelectedNodes(deletion));
    const auto deleted = env.dir() / "deleted native ancestor.vmf";
    REQUIRE(deletion.saveAs(deleted).is_success());
    auto expected = singleBytes;
    const auto span = nativeFragment(singleBytes, "10");
    expected.erase(expected.find(span), span.size());
    CHECK(readBinary(deleted) == expected);
    CHECK_NOTHROW(VmfScene::read(readBinary(deleted), deletion.worldBounds()));
    deletion.undoCommand();
    deletion.undoCommand();
    const auto restored = env.dir() / "native ancestor restored.vmf";
    REQUIRE(deletion.saveAs(restored).is_success());
    CHECK(readBinary(restored) == singleBytes);
    CHECK(readBinary(path) == original);
  }

  SECTION("fresh native brushes reject forged generic side identities before mutation")
  {
    auto env = fs::TestEnvironment{};
    const auto path = env.dir() / "fresh topology control.vmf";
    const auto original = nativeRamp(false);
    writeBinary(path, original);
    auto fixture = MapFixture{};
    auto& map = fixture.load(path, config);
    const auto points = std::vector<vm::vec3d>{
      {-32, -32, -32},
      {32, -32, -32},
      {-32, 32, -32},
      {32, 32, -32},
      {-32, -32, 32},
      {32, -32, 32},
      {-32, 32, 32},
      {32, 32, 32}};
    REQUIRE(createBrush(map, points));
    auto* cube = map.selection().brushes.front();
    REQUIRE(cube->brush().faceCount() == 6);
    const auto positions = filePositions(map);
    const auto count = map.modificationCount();
    const auto selection = map.selection().nodes;
    const auto undo = map.canUndoCommand();
    const auto redo = map.canRedoCommand();
    auto aliased = cube->brush();
    aliased.faces()[1].setFilePosition(aliased.faces()[0].lineNumber(), 1);
    CHECK_FALSE(map.executeAndStore(
      std::make_unique<SwapNodeContentsCommand>(
        "Duplicate native side identity",
        std::vector<std::pair<Node*, NodeContents>>{
          {cube, NodeContents{std::move(aliased)}}})));
    CHECK(cube->brush().faceCount() == 6);
    CHECK(filePositions(map) == positions);
    CHECK(map.modificationCount() == count);
    CHECK(map.selection().nodes == selection);
    CHECK(map.canUndoCommand() == undo);
    CHECK(map.canRedoCommand() == redo);
    const auto savedPath = env.dir() / "fresh topology refused.vmf";
    REQUIRE(map.saveAs(savedPath).is_success());
    CHECK_NOTHROW(VmfScene::read(readBinary(savedPath), map.worldBounds()));
    REQUIRE(cube->brush().faceCount() == 6);
    map.editorContext().setAlignmentLock(false);
    REQUIRE(transformSelection(
      map, "Move fresh native control", vm::translation_matrix(vm::vec3d{64, 0, 0})));
    const auto moved = env.dir() / "fresh transform control.vmf";
    REQUIRE(map.saveAs(moved).is_success());
    auto reopened = VmfScene::read(readBinary(moved), map.worldBounds());
    CHECK(reopened.world().defaultLayer()->childCount() == 3);
    CHECK(readBinary(path) == original);
  }

  SECTION(
    "ambiguous repeated classnames preserve no edit loading and fail geometry "
    "classification closed")
  {
    auto env = fs::TestEnvironment{};
    const auto path = env.dir() / "repeated classname control.vmf";
    auto original = nativeRamp(false);
    const auto classname = std::string{"\"classname\" \"info_target\""};
    const auto at = original.find(classname);
    REQUIRE(at != std::string::npos);
    original.insert(at + classname.size(), " " + classname);
    auto projection = std::optional<VmfScene>{};
    CHECK_NOTHROW(projection.emplace(VmfScene::read(original, vm::bbox3d{4096})));
    REQUIRE(projection);
    CHECK(projection->serialize(projection->world()) == original);
    writeBinary(path, original);
    auto fixture = MapFixture{};
    auto& map = fixture.load(path, config);
    REQUIRE(map.save().is_success());
    CHECK(readBinary(path) == original);
    auto& brush = ramp(map);
    selectNodes(map, {&brush});
    const auto positions = filePositions(map);
    const auto count = map.modificationCount();
    CHECK_FALSE(transformSelection(
      map, "Ambiguous reference guard", vm::translation_matrix(vm::vec3d{16, 0, 0})));
    CHECK_FALSE(removeSelectedNodes(map));
    CHECK(filePositions(map) == positions);
    CHECK(map.modificationCount() == count);
    CHECK(map.selection().nodes == std::vector<Node*>{&brush});
    REQUIRE(map.save().is_success());
    CHECK(readBinary(path) == original);
  }

  SECTION("native fresh brush point entity and outputs survive save reopen undo redo")
  {
    auto env = fs::TestEnvironment{};
    const auto path = env.dir() / "authoring control.vmf";
    const auto original = nativeRamp(true);
    writeBinary(path, original);
    auto fixture = MapFixture{};
    auto& map = fixture.load(path, config);
    const auto originalPositions = filePositions(map);
    const auto entryCount = map.vmfScene()->document().entries().size();
    const auto points = std::vector<vm::vec3d>{
      {128.0001, 0, 0},
      {192.0001, 0, 0},
      {128.0001, 64, 0},
      {192.0001, 64, 0},
      {128.0001, 0, 64},
      {192.0001, 0, 64},
      {128.0001, 64, 64},
      {192.0001, 64, 64}};
    REQUIRE(createBrush(map, points));
    REQUIRE(map.selection().brushes.size() == 1);
    auto* cube = map.selection().brushes.front();
    REQUIRE(map.vmfScene()->nativeId(*cube) == "10");
    CHECK(cube->lineNumber() > entryCount);
    CHECK(cube->brush().bounds().min.x() == Catch::Approx(128.0001).margin(1e-8));
    for (const auto& face : cube->brush().faces())
    {
      CHECK(face.lineNumber() > entryCount);
    }
    const auto definition = EntityDefinition{
      .name = "info_target",
      .pointEntityDefinition = PointEntityDefinition{.bounds = vm::bbox3d{8}}};
    auto* point = createPointEntity(map, definition, vm::vec3d{128, 32, 16});
    REQUIRE(point);
    REQUIRE(map.vmfScene()->nativeId(*point) == "11");
    REQUIRE(setSourceEntityConnections(
      map,
      {{"OnUser1", "!self,Enable,,0,-1", std::nullopt},
       {"OnUser1", "!self,Disable,,1,-1", std::nullopt}}));
    REQUIRE(map.worldNode().defaultLayer()->childCount() == 4);
    const auto cubeData = cube->brush();
    const auto positions = filePositions(map);
    CHECK_FALSE(serializeSelectedNodes(map).empty());
    CHECK(filePositions(map) == positions);
    const auto savedPath = env.dir() / "authored.vmf";
    REQUIRE(map.saveAs(savedPath).is_success());
    const auto saved = readBinary(savedPath);
    CHECK(nativeFragment(saved, "9") == nativeFragment(original, "9"));
    CHECK(nativeFragment(saved, "2") == nativeFragment(original, "2"));
    CHECK(filePositions(map) == positions);
    REQUIRE(map.save().is_success());
    CHECK(readBinary(savedPath) == saved);
    CHECK(readBinary(path) == original);
    auto reopenedFixture = MapFixture{};
    auto& reopened = reopenedFixture.load(savedPath, config);
    REQUIRE(reopened.worldNode().defaultLayer()->childCount() == 4);
    checkReopenedBrush(
      dynamic_cast<BrushNode&>(nativeNode(reopened, "10")).brush(), cubeData, false);
    const auto& entity = dynamic_cast<EntityNode&>(nativeNode(reopened, "11")).entity();
    REQUIRE(entity.property("origin"));
    CHECK(*entity.property("origin") == *point->entity().property("origin"));
    REQUIRE(entity.sourceConnections().size() == 2);
    CHECK(entity.sourceConnections()[0].value == "!self,Enable,,0,-1");
    CHECK(entity.sourceConnections()[1].value == "!self,Disable,,1,-1");
    for (size_t i = 0; i < 16 && map.canUndoCommand(); ++i)
    {
      map.undoCommand();
    }
    REQUIRE_FALSE(map.canUndoCommand());
    CHECK(filePositions(map) == originalPositions);
    const auto undone = env.dir() / "authoring undone.vmf";
    REQUIRE(map.saveAs(undone).is_success());
    CHECK(readBinary(undone) == original);
    REQUIRE(map.canRedoCommand());
    for (size_t i = 0; i < 16 && map.canRedoCommand(); ++i)
    {
      map.redoCommand();
    }
    REQUIRE_FALSE(map.canRedoCommand());
    CHECK(filePositions(map) == positions);
    const auto redone = env.dir() / "authoring redone.vmf";
    REQUIRE(map.saveAs(redone).is_success());
    CHECK(readBinary(redone) == saved);
    deselectAll(map);
    selectNodes(map, {&nativeNode(map, "10"), &nativeNode(map, "11")});
    REQUIRE(removeSelectedNodes(map));
    REQUIRE(map.worldNode().defaultLayer()->childCount() == 2);
    const auto deleted = env.dir() / "authoring deleted.vmf";
    REQUIRE(map.saveAs(deleted).is_success());
    CHECK(readBinary(deleted) == original);
    map.undoCommand();
    CHECK(filePositions(map) == positions);
    const auto restored = env.dir() / "authoring restored.vmf";
    REQUIRE(map.saveAs(restored).is_success());
    CHECK(readBinary(restored) == saved);
  }

  SECTION(
    "native duplicates use fresh IDs and retain template UV metadata and repeated "
    "outputs")
  {
    const auto kind = GENERATE(std::string{"brush"}, std::string{"entity"});
    CAPTURE(kind);
    auto env = fs::TestEnvironment{};
    const auto path = env.dir() / "duplicate control.vmf";
    auto original = nativeRamp(true);
    if (kind == "entity")
    {
      original.insert(
        original.rfind('}'), " editor { /*keep editor*/ color \"1 2 3\" } ");
    }
    writeBinary(path, original);
    auto fixture = MapFixture{};
    auto& map = fixture.load(path, config);
    const auto originalPositions = filePositions(map);
    auto& source = nativeNode(map, kind == "brush" ? "2" : "9");
    selectNodes(map, {&source});
    duplicateSelectedNodes(map);
    REQUIRE(map.worldNode().defaultLayer()->childCount() == 3);
    REQUIRE(map.selection().nodes.size() == 1);
    auto* duplicate = map.selection().nodes.front();
    CHECK(duplicate != &source);
    REQUIRE(map.vmfScene()->nativeId(*duplicate) == "10");
    if (kind == "brush")
    {
      map.editorContext().setAlignmentLock(false);
      REQUIRE(transformSelection(
        map, "Move native duplicate", vm::translation_matrix(vm::vec3d{16, 8, 4})));
    }
    else
    {
      auto rows = dynamic_cast<EntityNode*>(duplicate)->entity().sourceConnections();
      REQUIRE(rows.size() == 2);
      rows[0].value = "!self,Disable,,0.125,-1";
      REQUIRE(setSourceEntityConnections(map, rows));
    }
    const auto positions = filePositions(map);
    const auto savedPath = env.dir() / "duplicated.vmf";
    REQUIRE(map.saveAs(savedPath).is_success());
    const auto saved = readBinary(savedPath);
    CHECK(nativeFragment(saved, "2") == nativeFragment(original, "2"));
    CHECK(nativeFragment(saved, "9") == nativeFragment(original, "9"));
    CHECK(filePositions(map) == positions);
    CHECK(readBinary(path) == original);
    auto recovered = MapFixture{};
    auto& reopened = recovered.load(savedPath, config);
    REQUIRE(reopened.worldNode().defaultLayer()->childCount() == 3);
    if (kind == "brush")
    {
      checkReopenedBrush(
        dynamic_cast<BrushNode&>(nativeNode(reopened, "10")).brush(),
        dynamic_cast<BrushNode*>(duplicate)->brush(),
        false);
      CHECK(
        nativeFragment(saved, "10").find("[1 0 0 0.1250] 0.2500") != std::string::npos);
    }
    else
    {
      CHECK(saved.starts_with(original));
      const auto& rows = dynamic_cast<EntityNode&>(nativeNode(reopened, "10"))
                           .entity()
                           .sourceConnections();
      REQUIRE(rows.size() == 2);
      CHECK(rows[0].value == "!self,Disable,,0.125,-1");
      CHECK(rows[1].value == "marker,Disable,,1,-1");
      CHECK(
        nativeFragment(saved, "10").find("/*keep editor*/ color \"1 2 3\"")
        != std::string::npos);
    }
    map.undoCommand();
    map.undoCommand();
    CHECK(filePositions(map) == originalPositions);
    const auto undone = env.dir() / "duplicate undone.vmf";
    REQUIRE(map.saveAs(undone).is_success());
    CHECK(readBinary(undone) == original);
    map.redoCommand();
    map.redoCommand();
    CHECK(filePositions(map) == positions);
    const auto redone = env.dir() / "duplicate redone.vmf";
    REQUIRE(map.saveAs(redone).is_success());
    CHECK(readBinary(redone) == saved);
  }

  SECTION(
    "native original deletion removes only the native subtree and undo restores exact "
    "bytes")
  {
    auto env = fs::TestEnvironment{};
    const auto path = env.dir() / "deletion control.vmf";
    const auto original = nativeRamp(false);
    writeBinary(path, original);
    auto fixture = MapFixture{};
    auto& map = fixture.load(path, config);
    const auto positions = filePositions(map);
    auto& brush = ramp(map);
    const auto document = VmfDocument::parse(original);
    const auto& entry = document.entries()[brush.lineNumber() - 1];
    auto expected = original;
    expected.erase(entry.key.offset, entry.end - entry.key.offset);
    selectNodes(map, {&brush});
    REQUIRE(removeSelectedNodes(map));
    REQUIRE(map.worldNode().defaultLayer()->childCount() == 1);
    const auto deleted = env.dir() / "deleted original.vmf";
    REQUIRE(map.saveAs(deleted).is_success());
    CHECK(readBinary(deleted) == expected);
    CHECK(readBinary(path) == original);
    auto reopenedFixture = MapFixture{};
    auto& reopened = reopenedFixture.load(deleted, config);
    REQUIRE(reopened.worldNode().defaultLayer()->childCount() == 1);
    CHECK(nativeNode(reopened, "9").lineNumber() > 0);
    map.undoCommand();
    CHECK(filePositions(map) == positions);
    const auto undone = env.dir() / "deletion undone.vmf";
    REQUIRE(map.saveAs(undone).is_success());
    CHECK(readBinary(undone) == original);
    map.redoCommand();
    const auto redone = env.dir() / "deletion redone.vmf";
    REQUIRE(map.saveAs(redone).is_success());
    CHECK(readBinary(redone) == expected);
  }

  SECTION("authored room first-brush loop can retain an explicitly requested copy")
  {
    auto env = fs::TestEnvironment{};
    const auto* input = std::getenv("SOURCEBROOM_A4_INPUT");
    const auto* output = std::getenv("SOURCEBROOM_A4_OUTPUT");
    const auto original = input ? readBinary(input) : nativeRamp(true);
    const auto path = env.dir() / "room control.vmf";
    writeBinary(path, original);
    auto fixture = MapFixture{};
    auto& map = fixture.load(path, config);
    auto* selected = static_cast<BrushNode*>(nullptr);
    for (auto* child : map.worldNode().defaultLayer()->children())
    {
      if (auto* brush = dynamic_cast<BrushNode*>(child))
      {
        selected = brush;
      }
    }
    REQUIRE(selected);
    const auto before = selected->brush().bounds();
    selectNodes(map, {selected});
    REQUIRE(transformSelection(
      map, "Native room ramp move", vm::translation_matrix(vm::vec3d{16, 0, 0})));
    const auto expectedBounds = before.translate(vm::vec3d{16, 0, 0});
    CHECK(vm::is_equal(selected->brush().bounds().min, expectedBounds.min, 1e-8));
    CHECK(vm::is_equal(selected->brush().bounds().max, expectedBounds.max, 1e-8));
    const auto editOutputs = std::getenv("SOURCEBROOM_A5_OUTPUTS") != nullptr;
    if (editOutputs)
    {
      auto* relay = static_cast<EntityNode*>(nullptr);
      for (auto* child : map.worldNode().defaultLayer()->children())
      {
        if (auto* entity = dynamic_cast<EntityNode*>(child))
        {
          if (entity->entity().classname() == "logic_relay")
          {
            relay = entity;
          }
        }
      }
      REQUIRE(relay);
      auto rows = relay->entity().sourceConnections();
      REQUIRE(rows.size() == 2);
      const auto originalSecond = rows[1];
      rows[0].value = "!self,Disable,,0.125,-1";
      deselectAll(map);
      selectNodes(map, {relay});
      REQUIRE(setSourceEntityConnections(map, rows));
      REQUIRE(setEntityProperty(map, "spawnflags", "0"));
      CHECK(relay->entity().sourceConnections()[1] == originalSecond);
    }
    if (std::getenv("SOURCEBROOM_A52_AUTHORING"))
    {
      deselectAll(map);
      map.setCurrentMaterialName("tools/toolsnodraw");
      REQUIRE(createBrush(map, nativeCubePoints()));
      REQUIRE(transformSelection(
        map, "Place authored cube", vm::translation_matrix(vm::vec3d{0, 0, 64})));
      const auto count = map.worldNode().defaultLayer()->childCount();
      duplicateSelectedNodes(map);
      REQUIRE(map.worldNode().defaultLayer()->childCount() == count + 1);
      REQUIRE(removeSelectedNodes(map));
      CHECK(map.worldNode().defaultLayer()->childCount() == count);
      const auto definition = EntityDefinition{
        .name = "info_target",
        .pointEntityDefinition = PointEntityDefinition{.bounds = vm::bbox3d{8}}};
      REQUIRE(createPointEntity(map, definition, vm::vec3d{128, 0, 64}));
    }
    const auto destination =
      output ? std::filesystem::path{output} : env.dir() / "room edited.vmf";
    REQUIRE_FALSE(std::filesystem::exists(destination));
    REQUIRE(map.saveAs(destination).is_success());
    auto recovered = MapFixture{};
    auto& reopened = recovered.load(destination, config);
    CHECK(reopened.worldNode().mapFormat() == MapFormat::SourceVMF);
    CHECK(
      reopened.worldNode().defaultLayer()->childCount()
      == map.worldNode().defaultLayer()->childCount());
    if (editOutputs)
    {
      auto checked = false;
      for (auto* child : reopened.worldNode().defaultLayer()->children())
      {
        if (const auto* entity = dynamic_cast<const EntityNode*>(child))
        {
          if (entity->entity().classname() == "logic_relay")
          {
            const auto& rows = entity->entity().sourceConnections();
            REQUIRE(rows.size() == 2);
            CHECK(rows[0].value == "!self,Disable,,0.125,-1");
            CHECK(rows[1].value == "!self,Enable,,1,-1");
            REQUIRE(entity->entity().property("spawnflags"));
            CHECK(*entity->entity().property("spawnflags") == "0");
            checked = true;
          }
        }
      }
      CHECK(checked);
    }
    CHECK(readBinary(path) == original);
    if (input)
    {
      CHECK(readBinary(input) == original);
    }
  }

  SECTION("unknown global extensions preserve bytes but block geometry edits")
  {
    auto env = fs::TestEnvironment{};
    const auto path = env.dir() / "unknown extension.vmf";
    const auto original = nativeRamp(false, true);
    writeBinary(path, original);
    auto fixture = MapFixture{};
    auto& map = fixture.load(path, config);
    REQUIRE(map.save().is_success());
    selectNodes(map, {&ramp(map)});
    const auto positions = filePositions(map);
    const auto count = map.modificationCount();
    REQUIRE_FALSE(transformSelection(
      map, "Move with unknown root", vm::translation_matrix(vm::vec3d{16, 0, 0})));
    CHECK_FALSE(map.modified());
    CHECK(map.modificationCount() == count);
    CHECK(filePositions(map) == positions);
    REQUIRE(map.save().is_success());
    CHECK(readBinary(path) == original);
  }

  SECTION(
    "unsupported native actions refuse before changing objects selection or history")
  {
    const auto operation = GENERATE(
      std::string{"opaque topology"},
      std::string{"opaque duplicate"},
      std::string{"opaque delete"},
      std::string{"node paste"},
      std::string{"opaque paste"},
      std::string{"opaque csg"});
    CAPTURE(operation);
    auto env = fs::TestEnvironment{};
    const auto path = env.dir() / "admission control.vmf";
    auto original = nativeRamp(false);
    if (operation.starts_with("opaque"))
    {
      const auto needle = std::string{"\"smoothing_groups\" \"0\""};
      original.insert(
        original.find(needle) + needle.size(),
        " sourcebroom_opaque_geometry { key \"preserved\" }");
    }
    writeBinary(path, original);
    auto fixture = MapFixture{};
    auto& map = fixture.load(path, config);
    auto& brush = ramp(map);
    selectNodes(map, {&brush});
    const auto positions = filePositions(map);
    const auto count = map.modificationCount();
    const auto undo = map.canUndoCommand();
    const auto redo = map.canRedoCommand();
    if (operation == "opaque topology")
    {
      CHECK_FALSE(addVertex(map, vm::vec3d{32, 32, 128}));
    }
    else if (operation == "opaque duplicate")
    {
      duplicateSelectedNodes(map);
    }
    else if (operation == "opaque delete")
    {
      CHECK_FALSE(removeSelectedNodes(map));
    }
    else if (operation == "node paste")
    {
      const auto clipboard = serializeSelectedNodes(map);
      REQUIRE_FALSE(clipboard.empty());
      CHECK(paste(map, clipboard) == PasteType::Failed);
    }
    else if (operation == "opaque paste")
    {
      CHECK(paste(map, copySelectedNodes(map)) == PasteType::Failed);
    }
    else
    {
      CHECK_FALSE(csgHollow(map));
    }
    CHECK(map.worldNode().defaultLayer()->childCount() == 2);
    CHECK(map.selection().nodes == std::vector<Node*>{&brush});
    CHECK(filePositions(map) == positions);
    CHECK(map.modificationCount() == count);
    CHECK(map.canUndoCommand() == undo);
    CHECK(map.canRedoCommand() == redo);
    CHECK_FALSE(map.modified());
    REQUIRE(map.save().is_success());
    CHECK(readBinary(path) == original);
  }

  SECTION("unregistered low-level mutations remain unsavable and preserve destinations")
  {
    auto env = fs::TestEnvironment{};
    const auto path = env.dir() / "guarded original.vmf";
    const auto destination = env.dir() / "existing destination.vmf";
    const auto original = nativeRamp(false);
    const auto sentinel = std::string{"// do not replace this destination\r\n"};
    writeBinary(path, original);
    writeBinary(destination, sentinel);
    auto fixture = MapFixture{};
    auto& map = fixture.load(path, config);
    const auto before = ramp(map).brush();
    const auto positions = filePositions(map);
    selectNodes(map, {&ramp(map)});
    auto* unregistered = ramp(map).cloneRecursively(map.worldBounds());
    REQUIRE(map.executeAndStore(
      AddRemoveNodesCommand::add({{map.worldNode().defaultLayer(), {unregistered}}})));
    REQUIRE(map.worldNode().defaultLayer()->childCount() == 3u);
    REQUIRE(map.modified());
    const auto modificationCount = map.modificationCount();
    const auto unsafePositions = filePositions(map);
    const auto files = env.directoryContents({});
    CHECK(map.save().is_error());
    CHECK(map.saveAs(destination).is_error());
    CHECK(readBinary(path) == original);
    CHECK(readBinary(destination) == sentinel);
    CHECK(map.path() == path);
    CHECK(map.modified());
    CHECK(map.modificationCount() == modificationCount);
    CHECK(filePositions(map) == unsafePositions);
    CHECK(env.directoryContents({}) == files);
    map.undoCommand();
    CHECK(ramp(map).brush() == before);
    CHECK(filePositions(map) == positions);
    CHECK_FALSE(map.modified());
    REQUIRE(map.save().is_success());
    CHECK(readBinary(path) == original);
    map.redoCommand();
    REQUIRE(map.modified());
    CHECK(map.save().is_error());
    CHECK(readBinary(path) == original);
    CHECK(readBinary(destination) == sentinel);
    CHECK(map.modified());
  }
}
TEST_CASE("VmfMap native copy and paste", "[vmf]")
{
  const auto config = MapFixtureConfig{
    .mapFormat = MapFormat::SourceVMF,
    .worldBounds = vm::bbox3d{4096},
  };
  // Side data a MAP-text paste would reset to 16/0, and native editor text.
  const auto sourceData = [](std::string source) {
    for (const auto& [from, to] : std::array<std::pair<std::string, std::string>, 2>{
           {{"\"lightmapscale\" \"16\"", "\"lightmapscale\" \"32\""},
            {"\"smoothing_groups\" \"0\"", "\"smoothing_groups\" \"3\""}}})
    {
      for (auto at = source.find(from); at != std::string::npos;
           at = source.find(from, at + to.size()))
      {
        source.replace(at, from.size(), to);
      }
    }
    source.insert(source.rfind('}'), " editor { /*keep editor*/ color \"1 2 3\" } ");
    return source;
  };

  SECTION("same-map paste duplicates natively with Source data, history and save")
  {
    const auto kind = GENERATE(std::string{"brush"}, std::string{"entity"});
    CAPTURE(kind);
    auto env = fs::TestEnvironment{};
    const auto path = env.dir() / "paste control.vmf";
    const auto original = sourceData(nativeRamp(true));
    writeBinary(path, original);
    auto fixture = MapFixture{};
    auto& map = fixture.load(path, config);
    const auto originalPositions = filePositions(map);
    auto& source = nativeNode(map, kind == "brush" ? "2" : "9");
    selectNodes(map, {&source});
    const auto count = map.modificationCount();
    const auto clipboard = copySelectedNodes(map);
    REQUIRE(clipboard.starts_with("// SourceBroom native VMF copy "));
    CHECK(filePositions(map) == originalPositions);
    CHECK(map.modificationCount() == count);

    REQUIRE(paste(map, clipboard) == PasteType::Node);
    REQUIRE(map.worldNode().defaultLayer()->childCount() == 3);
    REQUIRE(map.selection().nodes.size() == 1);
    auto* pasted = map.selection().nodes.front();
    CHECK(pasted != &source);
    CHECK(map.vmfScene()->nativeId(*pasted) == "10");
    if (kind == "brush")
    {
      map.editorContext().setAlignmentLock(false);
      REQUIRE(translateSelection(map, {80, 0, 0}));
    }
    REQUIRE(paste(map, clipboard) == PasteType::Node);
    REQUIRE(map.worldNode().defaultLayer()->childCount() == 4);
    REQUIRE(map.selection().nodes.size() == 1);
    CHECK(map.vmfScene()->nativeId(*map.selection().nodes.front()) == "11");

    const auto positions = filePositions(map);
    const auto savedPath = env.dir() / "pasted.vmf";
    REQUIRE(map.saveAs(savedPath).is_success());
    const auto saved = readBinary(savedPath);
    CHECK(nativeFragment(saved, "2") == nativeFragment(original, "2"));
    CHECK(nativeFragment(saved, "9") == nativeFragment(original, "9"));
    CHECK(readBinary(path) == original);
    for (const auto& id : {std::string{"10"}, std::string{"11"}})
    {
      const auto fragment = nativeFragment(saved, id);
      if (kind == "brush")
      {
        CHECK(fragment.find("[1 0 0 0.1250] 0.2500") != std::string::npos);
        CHECK(fragment.find("\"lightmapscale\" \"32\"") != std::string::npos);
        CHECK(fragment.find("\"smoothing_groups\" \"3\"") != std::string::npos);
        CHECK(fragment.find("\"lightmapscale\" \"16\"") == std::string::npos);
      }
      else
      {
        CHECK(fragment.find("/*keep editor*/ color \"1 2 3\"") != std::string::npos);
      }
    }
    auto reopenedFixture = MapFixture{};
    auto& reopened = reopenedFixture.load(savedPath, config);
    REQUIRE(reopened.worldNode().defaultLayer()->childCount() == 4);
    if (kind == "brush")
    {
      checkReopenedBrush(
        dynamic_cast<BrushNode&>(nativeNode(reopened, "10")).brush(),
        dynamic_cast<BrushNode*>(pasted)->brush(),
        false);
      CHECK(
        dynamic_cast<BrushNode&>(nativeNode(reopened, "10")).brush().bounds().min
        == vm::vec3d{80, 0, 0});
    }
    else
    {
      for (const auto& id : {std::string{"10"}, std::string{"11"}})
      {
        const auto& rows = dynamic_cast<EntityNode&>(nativeNode(reopened, id))
                             .entity()
                             .sourceConnections();
        REQUIRE(rows.size() == 2);
        CHECK(rows[0].value == "marker,Enable,,0,-1");
        CHECK(rows[1].value == "marker,Disable,,1,-1");
      }
    }

    const auto steps = kind == "brush" ? 3 : 2;
    for (auto i = 0; i < steps; ++i)
    {
      map.undoCommand();
    }
    CHECK(filePositions(map) == originalPositions);
    const auto undone = env.dir() / "paste undone.vmf";
    REQUIRE(map.saveAs(undone).is_success());
    CHECK(readBinary(undone) == original);
    for (auto i = 0; i < steps; ++i)
    {
      map.redoCommand();
    }
    CHECK(filePositions(map) == positions);
    const auto redone = env.dir() / "paste redone.vmf";
    REQUIRE(map.saveAs(redone).is_success());
    CHECK(readBinary(redone) == saved);
  }

  SECTION("paste at the cursor leaves pasted objects editable")
  {
    auto env = fs::TestEnvironment{};
    const auto path = env.dir() / "cursor control.vmf";
    const auto original = nativeRamp(false);
    writeBinary(path, original);
    auto fixture = MapFixture{};
    auto& map = fixture.load(path, config);
    selectNodes(map, {&ramp(map)});
    const auto clipboard = copySelectedNodes(map);
    map.editorContext().setAlignmentLock(false);
    {
      // MapWindow::pasteAtCursorPosition hides the paste while picking its target.
      auto transaction = Transaction{map, "Paste"};
      REQUIRE(paste(map, clipboard) == PasteType::Node);
      const auto nodes = map.selection().nodes;
      auto picked = false;
      withNodesHidden(map, nodes, [&] {
        CHECK_FALSE(nodes.front()->visible());
        picked = true;
      });
      CHECK(picked);
      selectNodes(map, nodes);
      REQUIRE(translateSelection(map, {0, 96, 0}));
      REQUIRE(transaction.commit());
    }
    REQUIRE(map.selection().nodes.size() == 1);
    auto* pasted = map.selection().nodes.front();
    CHECK(pasted->visibilityState() == VisibilityState::Inherited);
    CHECK(pasted->visible());
    const auto pastedPath = env.dir() / "cursor pasted.vmf";
    REQUIRE(map.saveAs(pastedPath).is_success());
    const auto pastedBytes = readBinary(pastedPath);
    CHECK(pastedBytes.find("visgroup") == std::string::npos);
    duplicateSelectedNodes(map);
    REQUIRE(map.worldNode().defaultLayer()->childCount() == 4);
    map.undoCommand();
    const auto unduplicated = env.dir() / "cursor unduplicated.vmf";
    REQUIRE(map.saveAs(unduplicated).is_success());
    CHECK(readBinary(unduplicated) == pastedBytes);
    deselectAll(map);
    selectNodes(map, {pasted});
    REQUIRE(removeSelectedNodes(map));
    REQUIRE(map.worldNode().defaultLayer()->childCount() == 2);
    const auto removed = env.dir() / "cursor removed.vmf";
    REQUIRE(map.saveAs(removed).is_success());
    CHECK(readBinary(removed) == original);
    map.undoCommand();
    const auto restored = env.dir() / "cursor restored.vmf";
    REQUIRE(map.saveAs(restored).is_success());
    CHECK(readBinary(restored) == pastedBytes);
  }

  SECTION("a copy keeps its own state after the source changes")
  {
    auto env = fs::TestEnvironment{};
    const auto path = env.dir() / "snapshot control.vmf";
    const auto original = nativeRamp(false);
    writeBinary(path, original);
    auto fixture = MapFixture{};
    auto& map = fixture.load(path, config);
    auto& source = ramp(map);
    const auto copied = source.brush();
    selectNodes(map, {&source});
    const auto clipboard = copySelectedNodes(map);
    map.editorContext().setAlignmentLock(false);
    REQUIRE(translateSelection(map, {0, 0, 128}));
    REQUIRE(paste(map, clipboard) == PasteType::Node);
    REQUIRE(map.selection().brushes.size() == 1);
    checkReopenedBrush(map.selection().brushes.front()->brush(), copied, false);
    const auto savedPath = env.dir() / "snapshot.vmf";
    REQUIRE(map.saveAs(savedPath).is_success());
    auto reopenedFixture = MapFixture{};
    auto& reopened = reopenedFixture.load(savedPath, config);
    checkReopenedBrush(
      dynamic_cast<BrushNode&>(nativeNode(reopened, "10")).brush(), copied, false);
  }

  SECTION("brush entity and displacement copies paste with their native owners")
  {
    const auto kind = GENERATE(std::string{"brush entity"}, std::string{"displacement"});
    CAPTURE(kind);
    auto env = fs::TestEnvironment{};
    const auto path = env.dir() / "owner control.vmf";
    const auto original =
      kind == "displacement" ? nativeDisplacementRoom() : nativeRamp(false);
    writeBinary(path, original);
    auto fixture = MapFixture{};
    auto& map = fixture.load(path, config);
    auto* brush = &ramp(map);
    selectNodes(map, {brush});
    const auto definition = EntityDefinition{.name = "func_detail"};
    if (kind == "brush entity")
    {
      auto* owner = createBrushEntity(map, definition);
      REQUIRE(owner);
      REQUIRE(brush->parent() == owner);
      deselectAll(map);
      selectNodes(map, {brush});
    }
    REQUIRE(paste(map, copySelectedNodes(map)) == PasteType::Node);
    REQUIRE(map.selection().brushes.size() == 1);
    auto* pasted = map.selection().brushes.front();
    CHECK(pasted != brush);
    const auto savedPath = env.dir() / "owner pasted.vmf";
    REQUIRE(map.saveAs(savedPath).is_success());
    const auto saved = readBinary(savedPath);
    auto reopenedFixture = MapFixture{};
    auto& reopened = reopenedFixture.load(savedPath, config);
    if (kind == "brush entity")
    {
      auto* entity = dynamic_cast<EntityNode*>(pasted->parent());
      REQUIRE(entity);
      CHECK(entity != brush->parent());
      CHECK(entity->entity().classname() == "func_detail");
      CHECK(nativeNode(reopened, map.vmfScene()->nativeId(*entity)).childCount() == 1);
      CHECK(nativeNode(reopened, "10").childCount() == 1);
    }
    else
    {
      CHECK(pasted->parent() == map.worldNode().defaultLayer());
      const auto fragment = nativeFragment(saved, map.vmfScene()->nativeId(*pasted));
      CHECK(fragment.find("dispinfo") != std::string::npos);
      CHECK(nativeFragment(saved, "2") == nativeFragment(original, "2"));
      CHECK(reopened.worldNode().defaultLayer()->childCount() == 3);
    }
    CHECK(readBinary(path) == original);
  }

  SECTION("a standalone copy survives Cut, source closure and overlapping IDs")
  {
    const auto cut = GENERATE(false, true);
    CAPTURE(cut);
    auto env = fs::TestEnvironment{};
    const auto sourcePath = env.dir() / "from.vmf";
    const auto destinationPath = env.dir() / "to.vmf";
    const auto original = sourceData(nativeRamp(true));
    const auto destination = nativeRamp(false);
    writeBinary(sourcePath, original);
    writeBinary(destinationPath, destination);
    auto clipboard = std::string{};
    {
      auto fixture = MapFixture{};
      auto& map = fixture.load(sourcePath, config);
      selectNodes(map, {&ramp(map), &nativeNode(map, "9")});
      clipboard = copySelectedNodes(map);
      REQUIRE_FALSE(clipboard.empty());
      if (cut)
      {
        auto transaction = Transaction{map, "Cut"};
        REQUIRE(removeSelectedNodes(map));
        REQUIRE(transaction.commit());
        const auto removed = map.vmfScene()->serialize(map.worldNode());
        REQUIRE(map.worldNode().defaultLayer()->childCount() == 0);
        REQUIRE(paste(map, clipboard) == PasteType::Node);
        REQUIRE(map.worldNode().defaultLayer()->childCount() == 2);
        const auto pasted = map.vmfScene()->serialize(map.worldNode());
        CHECK(
          nativeFragment(pasted, "10").find("\"smoothing_groups\" \"3\"")
          != std::string::npos);
        map.undoCommand();
        CHECK(map.vmfScene()->serialize(map.worldNode()) == removed);
        map.undoCommand();
        CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
        map.redoCommand();
        map.redoCommand();
        CHECK(map.vmfScene()->serialize(map.worldNode()) == pasted);
      }
    }
    auto targetFixture = MapFixture{};
    auto& target = targetFixture.load(destinationPath, config);
    const auto entries = target.vmfScene()->document().entries().size();
    REQUIRE(paste(target, clipboard) == PasteType::Node);
    CHECK(target.vmfScene()->document().entries().size() == entries);
    CHECK(target.vmfScene()->document().serialize() == destination);
    REQUIRE(target.selection().nodes.size() == 2);
    auto& brush = dynamic_cast<BrushNode&>(nativeNode(target, "10"));
    auto& marker = dynamic_cast<EntityNode&>(nativeNode(target, "11"));
    REQUIRE(marker.entity().sourceConnections().size() == 2);
    target.editorContext().setAlignmentLock(false);
    REQUIRE(translateSelection(target, {128, 0, 0}));
    REQUIRE(paste(target, clipboard) == PasteType::Node);
    const auto path = env.dir() / "standalone.vmf";
    REQUIRE(target.saveAs(path).is_success());
    const auto saved = readBinary(path);
    CHECK(nativeFragment(saved, "2") == nativeFragment(destination, "2"));
    CHECK(nativeFragment(saved, "9") == nativeFragment(destination, "9"));
    CHECK(
      nativeFragment(saved, "10").find("\"lightmapscale\" \"32\"") != std::string::npos);
    CHECK(nativeFragment(saved, "12").find("[1 0 0 0.1250] 0.2500") != std::string::npos);
    CHECK(nativeFragment(saved, "11").find("/*keep editor*/") != std::string::npos);
    auto reopenedFixture = MapFixture{};
    auto& reopened = reopenedFixture.load(path, config);
    REQUIRE(reopened.worldNode().defaultLayer()->childCount() == 6);
    checkReopenedBrush(
      dynamic_cast<BrushNode&>(nativeNode(reopened, "10")).brush(), brush.brush(), false);
    const auto& rows =
      dynamic_cast<EntityNode&>(nativeNode(reopened, "13")).entity().sourceConnections();
    REQUIRE(rows.size() == 2);
    CHECK(rows[0].value == "marker,Enable,,0,-1");
    CHECK(rows[1].value == "marker,Disable,,1,-1");
    for (auto i = 0; i < 3; ++i)
    {
      target.undoCommand();
    }
    CHECK(target.vmfScene()->serialize(target.worldNode()) == destination);
    for (auto i = 0; i < 3; ++i)
    {
      target.redoCommand();
    }
    CHECK(target.vmfScene()->serialize(target.worldNode()) == saved);
    CHECK(readBinary(sourcePath) == original);
    CHECK(readBinary(destinationPath) == destination);
  }

  SECTION("portable groups, terrain and brush entities are editable after paste")
  {
    const auto kind =
      GENERATE(std::string{"group"}, std::string{"terrain"}, std::string{"brush entity"});
    CAPTURE(kind);
    auto env = fs::TestEnvironment{};
    const auto path = env.dir() / "source.vmf";
    const auto destination = env.dir() / "destination.vmf";
    writeBinary(
      path,
      kind == "group"     ? nativeGroupedRamp()
      : kind == "terrain" ? nativeDisplacementRoom()
                          : nativeRamp(false));
    writeBinary(destination, nativeGroupedRamp());
    auto fixture = MapFixture{};
    auto& map = fixture.load(path, config);
    auto targetFixture = MapFixture{};
    auto& target = targetFixture.load(destination, config);
    auto& node = nativeNode(map, kind == "group" ? "10" : "2");
    selectNodes(map, {&node});
    if (kind == "brush entity")
    {
      REQUIRE(createBrushEntity(map, EntityDefinition{.name = "func_detail"}));
      deselectAll(map);
      selectNodes(map, {&node});
    }
    const auto clipboard = copySelectedNodes(map);
    REQUIRE_FALSE(clipboard.empty());
    REQUIRE(paste(target, clipboard) == PasteType::Node);
    target.editorContext().setAlignmentLock(false);
    REQUIRE(translateSelection(target, {0, 128, 0}));
    const auto pasted = env.dir() / "pasted.vmf";
    REQUIRE(target.saveAs(pasted).is_success());
    auto reopenedFixture = MapFixture{};
    auto& reopened = reopenedFixture.load(pasted, config);
    auto& root = nativeNode(reopened, "12");
    if (kind == "group")
    {
      CHECK(dynamic_cast<GroupNode*>(&root));
      CHECK(nativeNode(reopened, "13").parent() == &root);
      CHECK(nativeNode(reopened, "14").parent() == &nativeNode(reopened, "13"));
      CHECK(nativeNode(reopened, "2").parent() == &nativeNode(reopened, "11"));
    }
    else if (kind == "terrain")
    {
      CHECK(
        nativeFragment(readBinary(pasted), "12").find("dispinfo") != std::string::npos);
      CHECK(dynamic_cast<BrushNode&>(root).brush().bounds().min.y() == 128);
    }
    else
    {
      CHECK(dynamic_cast<EntityNode&>(root).entity().classname() == "func_detail");
      CHECK(nativeNode(reopened, "13").parent() == &root);
    }
    REQUIRE(removeSelectedNodes(target));
    CHECK(target.vmfScene()->serialize(target.worldNode()) == nativeGroupedRamp());
    target.undoCommand();
    CHECK(target.vmfScene()->serialize(target.worldNode()) == readBinary(pasted));
  }

  SECTION("a portable copy cannot bind an unrelated visgroup with the same number")
  {
    auto env = fs::TestEnvironment{};
    const auto path = env.dir() / "members.vmf";
    const auto other = env.dir() / "other.vmf";
    writeBinary(
      path,
      "visgroups { visgroup { name A visgroupid 7 color \"1 2 3\" } }\n"
      "world { id 1 classname worldspawn }\n"
      "entity { id 2 classname info_target editor { visgroupid 7 visgroupshown 1 color "
      "\"6 5 4\" } }\n");
    writeBinary(
      other,
      "visgroups { visgroup { name B visgroupid 7 color \"4 5 6\" } }\n"
      "world { id 1 classname worldspawn }\n");
    auto fixture = MapFixture{};
    auto& map = fixture.load(path, config);
    selectNodes(map, {&nativeNode(map, "2")});
    const auto clipboard = copySelectedNodes(map);
    REQUIRE_FALSE(clipboard.empty());
    REQUIRE(paste(map, clipboard) == PasteType::Node);
    const auto local = nativeFragment(map.vmfScene()->serialize(map.worldNode()), "3");
    CHECK(local.find("visgroupid 7") != std::string::npos);
    auto targetFixture = MapFixture{};
    auto& target = targetFixture.load(other, config);
    REQUIRE(paste(target, clipboard) == PasteType::Node);
    const auto portable =
      nativeFragment(target.vmfScene()->serialize(target.worldNode()), "2");
    CHECK(portable.find("visgroup") == std::string::npos);
    CHECK(portable.find("color \"6 5 4\"") != std::string::npos);
    // Re-copying an imported template must not depend on either source map.
    const auto next = copySelectedNodes(target);
    REQUIRE_FALSE(next.empty());
    REQUIRE(paste(map, next) == PasteType::Node);
    const auto returned = nativeFragment(map.vmfScene()->serialize(map.worldNode()), "4");
    CHECK(returned.find("visgroup") == std::string::npos);
    CHECK(returned.find("color \"6 5 4\"") != std::string::npos);
  }

  SECTION("untrusted or incomplete native copies refuse without changing the map")
  {
    const auto operation = GENERATE(
      std::string{"truncated"},
      std::string{"malformed"},
      std::string{"unnamed copy"},
      std::string{"old format"});
    CAPTURE(operation);
    auto env = fs::TestEnvironment{};
    const auto path = env.dir() / "refusal control.vmf";
    const auto original = nativeRamp(false);
    writeBinary(path, original);
    auto fixture = MapFixture{};
    auto& map = fixture.load(path, config);
    auto otherFixture = MapFixture{};
    auto& other = otherFixture.load(path, config);
    selectNodes(map, {&ramp(map)});
    auto clipboard = copySelectedNodes(map);
    auto* target = &other;
    REQUIRE_FALSE(clipboard.empty());
    if (operation == "truncated")
    {
      clipboard.erase(clipboard.find('\n') - 2, 2);
    }
    else if (operation == "malformed")
    {
      clipboard.replace(clipboard.find(':') + 1, 2, "00");
    }
    else if (operation == "unnamed copy")
    {
      clipboard = serializeSelectedNodes(map);
    }
    else
    {
      clipboard =
        "// SourceBroom native VMF copy stale" + clipboard.substr(clipboard.find('\n'));
    }
    const auto childCount = target->worldNode().defaultLayer()->childCount();
    const auto selection = target->selection().nodes;
    const auto positions = filePositions(*target);
    const auto count = target->modificationCount();
    const auto* undo = target->undoCommandName();
    const auto undoName = undo ? *undo : std::string{};
    CHECK(paste(*target, clipboard) == PasteType::Failed);
    CHECK(target->worldNode().defaultLayer()->childCount() == childCount);
    CHECK(target->selection().nodes == selection);
    CHECK(filePositions(*target) == positions);
    CHECK(target->modificationCount() == count);
    undo = target->undoCommandName();
    CHECK((undo ? *undo : std::string{}) == undoName);
    CHECK(readBinary(path) == original);
  }

  SECTION("unmarked MAP text pastes as fresh native objects")
  {
    auto env = fs::TestEnvironment{};
    const auto path = env.dir() / "text control.vmf";
    const auto original = sourceData(nativeRamp(false));
    writeBinary(path, original);
    auto fixture = MapFixture{};
    auto& map = fixture.load(path, config);
    auto& source = ramp(map);
    selectNodes(map, {&source});
    auto text = serializeSelectedNodes(map);
    text.erase(0, text.find('\n') + 1);
    REQUIRE(paste(map, text) == PasteType::Node);
    REQUIRE(map.selection().brushes.size() == 1);
    auto* pasted = map.selection().brushes.front();
    CHECK(map.vmfScene()->nativeId(*pasted) == "10");
    const auto savedPath = env.dir() / "text pasted.vmf";
    REQUIRE(map.saveAs(savedPath).is_success());
    const auto saved = readBinary(savedPath);
    CHECK(nativeFragment(saved, "2") == nativeFragment(original, "2"));
    const auto fragment = nativeFragment(saved, "10");
    // Text carries no side data: native creation writes the defaults.
    CHECK(fragment.find("\"lightmapscale\" \"16\"") != std::string::npos);
    CHECK(fragment.find("\"smoothing_groups\" \"0\"") != std::string::npos);
    auto reopenedFixture = MapFixture{};
    auto& reopened = reopenedFixture.load(savedPath, config);
    checkReopenedBrush(
      dynamic_cast<BrushNode&>(nativeNode(reopened, "10")).brush(),
      source.brush(),
      false);
    map.undoCommand();
    const auto undone = env.dir() / "text undone.vmf";
    REQUIRE(map.saveAs(undone).is_success());
    CHECK(readBinary(undone) == original);
  }
}
TEST_CASE("VmfMap in-place ordinary clip history and admission", "[vmf]")
{
  const auto config =
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}};
  auto env = fs::TestEnvironment{};
  const auto path = env.dir() / "ordinary clip.vmf";
  const auto original = nativeRamp(false);
  writeBinary(path, original);
  auto fixture = MapFixture{};
  auto& map = fixture.load(path, config);
  auto& node = ramp(map);
  selectNodes(map, {&node});
  const auto binding = node.lineNumber();
  const auto selection = map.selection().nodes;
  const auto plane = std::array<vm::vec3d, 3>{{{32, 0, 0}, {32, 0, 64}, {32, 64, 0}}};

  SECTION("cut material and UV attributes match the nearest-face preview")
  {
    const auto source = std::ranges::find_if(node.brush().faces(), [](const auto& face) {
      return face.boundary().normal == vm::vec3d{1, 0, 0};
    });
    REQUIRE(source != node.brush().faces().end());
    const auto material = source->materialName();
    const auto uv = source->uvAttributes();
    REQUIRE(clipBrushes(map, {&node}, plane));
    CHECK(node.brush().bounds().max.x() == 32);
    const auto cut = std::ranges::find_if(node.brush().faces(), [&](const auto& face) {
      return face.lineNumber() > map.vmfScene()->document().entries().size();
    });
    REQUIRE(cut != node.brush().faces().end());
    CHECK(cut->materialName() == material);
    CHECK(cut->uvAttributes() == uv);
  }

  SECTION("repeated clips save reopen move undo and redo deterministically")
  {
    REQUIRE(clipBrushes(map, {&node}, plane));
    CHECK(node.lineNumber() == binding);
    CHECK(map.selection().nodes == selection);
    CHECK(node.brush().bounds().max.x() == 32);
    const auto first = map.vmfScene()->serialize(map.worldNode());
    REQUIRE(clipBrushes(map, {&node}, {{{0, 32, 0}, {64, 32, 0}, {0, 32, 64}}}));
    CHECK(node.brush().bounds().max.y() == 32);
    const auto second = map.vmfScene()->serialize(map.worldNode());
    CHECK(first != second);
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == first);
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    map.redoCommand();
    map.redoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == second);
    const auto saved = env.dir() / "clipped.vmf";
    REQUIRE(map.saveAs(saved).is_success());
    CHECK(readBinary(saved) == second);
    REQUIRE(map.save().is_success());
    CHECK(readBinary(saved) == second);
    auto recovered = MapFixture{};
    auto& reopened = recovered.load(saved, config);
    CHECK(ramp(reopened).brush().bounds() == node.brush().bounds());
    REQUIRE(translateSelection(map, {8, 0, 0}));
    auto painted = node.brush();
    for (auto& face : painted.faces())
    {
      face.setMaterialName("synthetic/after_clip");
    }
    REQUIRE(map.executeAndStore(
      std::make_unique<SwapNodeContentsCommand>(
        "Paint clipped brush",
        std::vector<std::pair<Node*, NodeContents>>{
          {&node, NodeContents{std::move(painted)}}})));
    REQUIRE(map.save().is_success());
    CHECK(readBinary(saved).find("synthetic/after_clip") != std::string::npos);
    CHECK_NOTHROW(
      VmfScene::read(map.vmfScene()->serialize(map.worldNode()), map.worldBounds()));
    CHECK(readBinary(path) == original);
  }

  SECTION(
    "outside tangent degenerate and later-invalid batches consume no IDs or history")
  {
    const auto count = map.modificationCount();
    const auto positions = filePositions(map);
    const auto undo = map.canUndoCommand();
    const auto redo = map.canRedoCommand();
    CHECK_FALSE(clipBrushes(map, {&node}, {{{128, 0, 0}, {128, 0, 64}, {128, 64, 0}}}));
    CHECK_FALSE(clipBrushes(map, {&node}, {{{64, 0, 0}, {64, 0, 64}, {64, 64, 0}}}));
    CHECK_FALSE(clipBrushes(map, {&node}, {{{0, 0, 0}, {0, 0, 0}, {0, 0, 0}}}));
    CHECK_FALSE(clipBrushes(map, {&node, &node}, plane));
    CHECK(map.modificationCount() == count);
    CHECK(map.canUndoCommand() == undo);
    CHECK(map.canRedoCommand() == redo);
    CHECK(map.selection().nodes == selection);
    CHECK(filePositions(map) == positions);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    REQUIRE(clipBrushes(map, {&node}, plane));
    CHECK(
      map.vmfScene()->serialize(map.worldNode()).find("side\n{\n\"id\" \"9\"")
      != std::string::npos);
  }

  SECTION("a later hidden template refuses the entire command batch")
  {
    duplicateSelectedNodes(map);
    auto* duplicate = map.selection().brushes.front();
    REQUIRE(duplicate != &node);
    const auto before = map.vmfScene()->serialize(map.worldNode());
    const auto count = map.modificationCount();
    const auto positions = filePositions(map);
    const auto selected = map.selection().nodes;
    const auto undo = map.canUndoCommand();
    const auto redo = map.canRedoCommand();
    duplicate->setVisibilityState(VisibilityState::Hidden);
    CHECK_FALSE(clipBrushes(map, {&node, duplicate}, plane));
    duplicate->setVisibilityState(VisibilityState::Inherited);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == before);
    CHECK(map.modificationCount() == count);
    CHECK(filePositions(map) == positions);
    CHECK(map.selection().nodes == selected);
    CHECK(map.canUndoCommand() == undo);
    CHECK(map.canRedoCommand() == redo);
    REQUIRE(clipBrushes(map, {&node}, plane));
    CHECK(
      map.vmfScene()->serialize(map.worldNode()).find("side\n{\n\"id\" \"15\"")
      != std::string::npos);
  }

  SECTION("generic content swap cannot acquire a new cut side")
  {
    auto candidate = node.brush();
    auto face = BrushFace::create(
      plane[0],
      plane[1],
      plane[2],
      "cut",
      UvAttributes{},
      SurfaceAttributes{},
      MapFormat::SourceVMF);
    REQUIRE(face.is_success());
    REQUIRE(candidate.clip(map.worldBounds(), std::move(face).value()).is_success());
    const auto count = map.modificationCount();
    CHECK_FALSE(map.executeAndStore(
      std::make_unique<SwapNodeContentsCommand>(
        "Unregistered clip",
        std::vector<std::pair<Node*, NodeContents>>{
          {&node, NodeContents{std::move(candidate)}}})));
    CHECK(map.modificationCount() == count);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    REQUIRE(clipBrushes(map, {&node}, plane));
  }
}

TEST_CASE(
  "VmfMap ordinary clip and Both unsupported attachments refuse atomically", "[vmf]")
{
  const auto both = GENERATE(false, true);
  const auto clip = both ? clipBrushesBoth : clipBrushes;
  CAPTURE(both);
  const auto kind = GENERATE(
    std::string{"opaque side"},
    std::string{"opaque solid"},
    std::string{"reference"},
    std::string{"instance"},
    std::string{"group"},
    std::string{"opaque group"},
    std::string{"unknown root"},
    std::string{"displacement"},
    std::string{"hidden"},
    std::string{"brush entity"},
    std::string{"generated"},
    std::string{"duplicate"},
    std::string{"generated reference"},
    std::string{"template reference"});
  CAPTURE(kind);
  auto original = kind == "displacement" ? nativeDisplacementRoom() : nativeRamp(false);
  if (kind == "opaque side")
  {
    original.insert(original.find("\"smoothing_groups\""), "foreign { key value } ");
  }
  if (kind == "opaque solid")
  {
    original.insert(original.find("solid {") + 7, "foreign { key value } ");
  }
  if (
    kind == "reference" || kind == "generated reference" || kind == "template reference")
  {
    original +=
      "entity { \"id\" \"100\" \"classname\" \"info_overlay\" \"sides\" \"3\" }";
  }
  if (kind == "instance")
  {
    original += "entity { id 100 classname func_instance file synthetic.vmf }";
  }
  if (kind == "unknown root")
  {
    original += "future_geometry_reference { sides 3 }";
  }
  if (kind == "group")
  {
    original.insert(
      original.find("solid {"), "group { id 100 editor { color \"1 2 3\" } } ");
  }
  if (kind == "opaque group")
  {
    original.insert(
      original.find("solid {"),
      "group { id 100 foreign { sides 3 } editor { color \"1 2 3\" } } ");
  }
  if (kind == "hidden")
  {
    original.insert(original.find("solid {"), "hidden { ");
    original.insert(original.find("editor { \"color\""), "} ");
  }
  if (kind == "brush entity")
  {
    original.insert(
      original.find("solid {"),
      "} entity { \"id\" \"100\" \"classname\" \"func_detail\" ");
  }
  auto env = fs::TestEnvironment{};
  const auto path = env.dir() / "clip refusal.vmf";
  writeBinary(path, original);
  const auto config =
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}};
  auto fixture = MapFixture{};
  auto& map = fixture.load(path, config);
  // Reference/instance arms add siblings; resolve the authoritative solid ID.
  auto* target = dynamic_cast<BrushNode*>(&nativeNode(map, "2"));
  REQUIRE(target);
  selectNodes(map, {target});
  if (kind == "duplicate" || kind == "template reference")
  {
    duplicateSelectedNodes(map);
    target = map.selection().brushes.front();
  }
  if (kind == "generated" || kind == "generated reference")
  {
    REQUIRE(createBrush(
      map,
      {{0, 0, 0},
       {64, 0, 0},
       {0, 64, 0},
       {64, 64, 0},
       {0, 0, 64},
       {64, 0, 64},
       {0, 64, 64},
       {64, 64, 64}}));
    target = map.selection().brushes.front();
  }
  const auto before = map.vmfScene()->serialize(map.worldNode());
  const auto count = map.modificationCount();
  const auto positions = filePositions(map);
  const auto selection = map.selection().nodes;
  if (
    kind == "brush entity" || kind == "generated" || kind == "duplicate"
    || kind == "group")
  {
    REQUIRE(clip(map, {target}, {{{32, 0, 0}, {32, 0, 64}, {32, 64, 0}}}));
    CHECK(target->brush().bounds().max.x() == 32);
    CHECK_NOTHROW(
      VmfScene::read(map.vmfScene()->serialize(map.worldNode()), map.worldBounds()));
    if (kind == "group")
    {
      CHECK(target->brush().bounds().max.x() == 32);
      auto& empty = nativeNode(map, "100");
      REQUIRE(dynamic_cast<GroupNode*>(&empty));
      CHECK(empty.childCount() == 0);
      const auto bytes = map.vmfScene()->serialize(map.worldNode());
      CHECK(nativeFragment(bytes, "100") == nativeFragment(original, "100"));
      const auto saved = env.dir() / "valid empty group clip.vmf";
      REQUIRE(map.saveAs(saved).is_success());
      auto reopenFixture = MapFixture{};
      auto& reopened = reopenFixture.load(saved, config);
      CHECK(nativeNode(reopened, "100").childCount() == 0);
      CHECK(
        reopened.worldNode().defaultLayer()->childCount()
        == map.worldNode().defaultLayer()->childCount());
      map.undoCommand();
      map.redoCommand();
      CHECK(map.vmfScene()->serialize(map.worldNode()) == bytes);
    }
    map.undoCommand();
  }
  else
  {
    CHECK_FALSE(clip(map, {target}, {{{32, 0, 0}, {32, 0, 64}, {32, 64, 0}}}));
  }
  CHECK(map.modificationCount() == count);
  CHECK(filePositions(map) == positions);
  CHECK(map.selection().nodes == selection);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == before);
  const auto controlPath = env.dir() / "plain clip control.vmf";
  writeBinary(controlPath, nativeRamp(false));
  auto controlFixture = MapFixture{};
  auto& control = controlFixture.load(controlPath, config);
  REQUIRE(clip(control, {&ramp(control)}, {{{32, 0, 0}, {32, 0, 64}, {32, 64, 0}}}));
  CHECK(
    dynamic_cast<BrushNode&>(nativeNode(control, "2")).brush().bounds().max.x() == 32);
}

TEST_CASE(
  "VmfMap ordinary clip generated and entity ownership before first save", "[vmf]")
{
  const auto route = GENERATE(
    std::string{"fresh"},
    std::string{"template"},
    std::string{"entity"},
    std::string{"wrapped original"},
    std::string{"wrapped fresh"},
    std::string{"duplicated child"},
    std::string{"clipped duplicate"});
  CAPTURE(route);
  const auto config =
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}};
  auto env = fs::TestEnvironment{};
  const auto path = env.dir() / "ownership input.vmf";
  auto original = nativeRamp(false);
  if (route == "entity" || route == "duplicated child")
  {
    const auto solid = nativeFragment(original, "2");
    original.erase(original.find(solid), solid.size());
    auto sibling = solid;
    for (int id = 8; id >= 2; --id)
    {
      const auto token = "\"id\" \"" + std::to_string(id) + "\"";
      const auto at = sibling.find(token);
      REQUIRE(at != std::string::npos);
      sibling.replace(at, token.size(), "\"id\" \"" + std::to_string(id + 20) + "\"");
    }
    original += "entity { \"id\" \"100\" classname func_detail " + solid + sibling
      + "connections { OnUser1 \"marker,Enable,,0,-1\" OnUser1 \"marker,Disable,,1,-1\" } "
        "editor { color \"001 002 003\" } }";
  }
  writeBinary(path, original);
  auto fixture = MapFixture{};
  auto& map = fixture.load(path, config);
  auto* node = dynamic_cast<BrushNode*>(&nativeNode(map, "2"));
  REQUIRE(node);
  selectNodes(map, {node});
  if (route == "fresh" || route == "wrapped fresh")
  {
    deselectAll(map);
    REQUIRE(createBrush(map, nativeCubePoints()));
    node = map.selection().brushes.front();
  }
  if (route == "wrapped original" || route == "wrapped fresh")
  {
    const auto definition = EntityDefinition{.name = "func_detail"};
    REQUIRE(createBrushEntity(map, definition));
  }
  const auto clipX = [&](BrushNode* target) {
    const auto x = target->brush().bounds().center().x();
    return clipBrushes(map, {target}, {{{x, 0, 0}, {x, 0, 64}, {x, 64, 0}}});
  };
  if (route == "clipped duplicate")
  {
    REQUIRE(clipX(node));
  }
  if (route == "template" || route == "duplicated child" || route == "clipped duplicate")
  {
    duplicateSelectedNodes(map);
    REQUIRE(map.selection().brushes.size() == 1);
    auto* duplicate = map.selection().brushes.front();
    REQUIRE(duplicate != node);
    node = duplicate;
  }
  const auto initial = map.vmfScene()->serialize(map.worldNode());
  const auto id = map.vmfScene()->nativeId(*node);
  const auto binding = node->lineNumber();
  const auto selected = map.selection().nodes;
  const auto oldBounds = node->brush().bounds();
  auto oldSides = std::set<size_t>{};
  for (const auto& face : node->brush().faces())
  {
    oldSides.insert(face.lineNumber());
  }
  REQUIRE(
    clipX(node)); // No save/reload has occurred since creation/duplication/wrapping.
  CHECK(node->lineNumber() == binding);
  CHECK(map.vmfScene()->nativeId(*node) == id);
  CHECK(map.selection().nodes == selected);
  CHECK(node->brush().bounds().max.x() == oldBounds.center().x());
  auto newSides = size_t{0};
  for (const auto& face : node->brush().faces())
  {
    newSides += oldSides.contains(face.lineNumber()) ? 0 : 1;
  }
  CHECK(newSides == 1);
  const auto first = map.vmfScene()->serialize(map.worldNode());
  CHECK(first == map.vmfScene()->serialize(map.worldNode()));
  CHECK(nativeFragment(first, "9") == nativeFragment(original, "9"));
  if (route == "template" || route == "clipped duplicate")
  {
    CHECK(nativeFragment(first, "2") == nativeFragment(initial, "2"));
    CHECK(nativeFragment(first, id).find("0.2500") != std::string::npos);
  }
  if (route == "entity" || route == "duplicated child")
  {
    CHECK(nativeFragment(first, "22") == nativeFragment(original, "22"));
    CHECK(
      first.find("OnUser1 \"marker,Enable,,0,-1\" OnUser1 \"marker,Disable,,1,-1\"")
      != std::string::npos);
    CHECK(first.find("color \"001 002 003\"") != std::string::npos);
  }
  const auto y = node->brush().bounds().center().y();
  REQUIRE(clipBrushes(map, {node}, {{{0, y, 0}, {64, y, 0}, {0, y, 64}}}));
  const auto second = map.vmfScene()->serialize(map.worldNode());
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == first);
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == initial);
  if (route != "entity")
  {
    map.undoCommand(); // Creation, wrapping or duplication remains a separate command.
    CHECK(map.vmfScene()->serialize(map.worldNode()) != initial);
    if (route == "wrapped fresh")
    {
      map.undoCommand();
      CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
      map.redoCommand();
    }
    map.redoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == initial);
  }
  map.redoCommand();
  map.redoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == second);
  const auto saved = env.dir() / "ownership saved.vmf";
  REQUIRE(map.saveAs(saved).is_success());
  REQUIRE(map.save().is_success());
  CHECK(readBinary(saved) == second);
  auto recovered = MapFixture{};
  auto& reopened = recovered.load(saved, config);
  auto& reopenedNode = dynamic_cast<BrushNode&>(nativeNode(reopened, id));
  checkReopenedBrush(reopenedNode.brush(), node->brush(), false);
  const auto reopenedX = reopenedNode.brush().bounds().center().x();
  REQUIRE(clipBrushes(
    reopened,
    {&reopenedNode},
    {{{reopenedX, 0, 0}, {reopenedX, 0, 64}, {reopenedX, 64, 0}}}));
  REQUIRE(translateSelection(map, {4, 0, 0}));
  auto painted = node->brush();
  for (auto& face : painted.faces())
  {
    face.setMaterialName("synthetic/ownership_paint");
  }
  REQUIRE(map.executeAndStore(
    std::make_unique<SwapNodeContentsCommand>(
      "Paint owned clip",
      std::vector<std::pair<Node*, NodeContents>>{
        {node, NodeContents{std::move(painted)}}})));
  REQUIRE(map.save().is_success());
  CHECK(readBinary(saved).find("synthetic/ownership_paint") != std::string::npos);
  CHECK(readBinary(path) == original);
}

TEST_CASE("VmfMap clip redo live owner refusal preserves retry history", "[vmf]")
{
  const auto refuseRedo = GENERATE(false, true);
  const auto wrapFresh = GENERATE(false, true);
  CAPTURE(refuseRedo, wrapFresh);
  auto env = fs::TestEnvironment{};
  const auto path = env.dir() / "redo owner input.vmf";
  writeBinary(path, nativeRamp(false));
  const auto config =
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}};
  auto fixture = MapFixture{};
  auto& map = fixture.load(path, config);
  auto* node = dynamic_cast<BrushNode*>(&nativeNode(map, "2"));
  REQUIRE(node);
  selectNodes(map, {node});
  if (wrapFresh)
  {
    deselectAll(map);
    REQUIRE(createBrush(map, nativeCubePoints()));
    node = map.selection().brushes.front();
    REQUIRE(createBrushEntity(map, EntityDefinition{.name = "func_detail"}));
  }
  else
  {
    duplicateSelectedNodes(map);
    node = map.selection().brushes.front();
  }
  const auto before = map.vmfScene()->serialize(map.worldNode());
  const auto beforeBounds = node->brush().bounds();
  const auto x = beforeBounds.center().x();
  REQUIRE(clipBrushes(map, {node}, {{{x, 0, 0}, {x, 0, 64}, {x, 64, 0}}}));
  const auto after = map.vmfScene()->serialize(map.worldNode());
  const auto afterPositions = filePositions(map);
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == before);
  REQUIRE(map.canRedoCommand());
  const auto redoName = map.redoCommandName();
  const auto selected = map.selection().nodes;
  const auto count = map.modificationCount();
  const auto positions = filePositions(map);
  const auto undoName = map.undoCommandName();
  auto* owner = node->parent();
  REQUIRE(owner);
  if (refuseRedo)
  {
    owner->setVisibilityState(VisibilityState::Hidden);
  }
  map.redoCommand();
  if (refuseRedo)
  {
    CHECK(node->brush().bounds() == beforeBounds);
    CHECK(map.modificationCount() == count);
    CHECK(filePositions(map) == positions);
    CHECK(map.undoCommandName() == undoName);
    REQUIRE(map.canRedoCommand());
    CHECK(map.redoCommandName() == redoName);
    CHECK(map.selection().nodes == selected);
    map.redoCommand();
    REQUIRE(map.canRedoCommand());
    CHECK(node->brush().bounds() == beforeBounds);
    CHECK(map.modificationCount() == count);
    CHECK(filePositions(map) == positions);
    CHECK(map.undoCommandName() == undoName);
    CHECK(map.redoCommandName() == redoName);
    owner->setVisibilityState(VisibilityState::Inherited);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == before);
    map.redoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == after);
    CHECK(filePositions(map) == afterPositions);
    CHECK(map.modificationCount() == count + 1);
    CHECK(node->brush().bounds().max.x() == x);
    CHECK_NOTHROW(
      VmfScene::read(map.vmfScene()->serialize(map.worldNode()), map.worldBounds()));
  }
  else
  {
    CHECK(map.vmfScene()->serialize(map.worldNode()) == after);
    CHECK(node->brush().bounds().max.x() == x);
  }
}

TEST_CASE("VmfMap Both native halves history ownership and preserving save", "[vmf]")
{
  const auto route = GENERATE(
    std::string{"loaded"},
    std::string{"fresh"},
    std::string{"template"},
    std::string{"entity"},
    std::string{"wrapped fresh"},
    std::string{"duplicated child"},
    std::string{"clipped duplicate"});
  CAPTURE(route);
  const auto config =
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}};
  auto env = fs::TestEnvironment{};
  const auto path = env.dir() / "both input.vmf";
  auto original = nativeRamp(false);
  if (route == "entity" || route == "duplicated child")
  {
    const auto solid = nativeFragment(original, "2");
    original.erase(original.find(solid), solid.size());
    original += "entity { id 100 classname func_detail " + solid
      + "connections { OnUser1 \"marker,Enable,,0,-1\" OnUser1 \"marker,Disable,,1,-1\" } "
        "editor { color \"001 002 003\" } }";
  }
  writeBinary(path, original);
  auto fixture = MapFixture{};
  auto& map = fixture.load(path, config);
  auto* node = dynamic_cast<BrushNode*>(&nativeNode(map, "2"));
  REQUIRE(node);
  selectNodes(map, {node});
  if (route == "fresh" || route == "wrapped fresh")
  {
    deselectAll(map);
    REQUIRE(createBrush(map, nativeCubePoints()));
    node = map.selection().brushes.front();
  }
  if (route == "wrapped fresh")
  {
    REQUIRE(createBrushEntity(map, EntityDefinition{.name = "func_detail"}));
  }
  if (route == "clipped duplicate")
  {
    REQUIRE(clipBrushes(map, {node}, {{{32, 0, 0}, {32, 0, 64}, {32, 64, 0}}}));
  }
  if (route == "template" || route == "duplicated child" || route == "clipped duplicate")
  {
    duplicateSelectedNodes(map);
    node = map.selection().brushes.front();
  }
  selectNodes(map, {node});
  auto* parent = node->parent();
  const auto children = parent->childCount();
  const auto id = map.vmfScene()->nativeId(*node);
  const auto binding = node->lineNumber();
  const auto before = node->brush();
  const auto beforeBytes = map.vmfScene()->serialize(map.worldNode());
  const auto beforeSelection = map.selection().nodes;
  const auto beforePositions = filePositions(map);
  const auto count = map.modificationCount();
  const auto x = before.bounds().center().x();
  REQUIRE(clipBrushesBoth(map, {node}, {{{x, 0, 0}, {x, 0, 64}, {x, 64, 0}}}));
  CHECK(map.modificationCount() == count + 1);
  CHECK(parent->childCount() == children + 1);
  REQUIRE(map.selection().brushes.size() == 2);
  auto* back = map.selection().brushes[0] == node ? map.selection().brushes[1]
                                                  : map.selection().brushes[0];
  CHECK(back->parent() == parent);
  CHECK(node->lineNumber() == binding);
  CHECK(map.vmfScene()->nativeId(*node) == id);
  CHECK(back->lineNumber() != binding);
  const auto backId = map.vmfScene()->nativeId(*back);
  CHECK(backId != id);
  CHECK(node->brush().closed());
  CHECK(back->brush().closed());
  CHECK(node->brush().fullySpecified());
  CHECK(back->brush().fullySpecified());
  auto frontBounds = before.bounds();
  auto backBounds = before.bounds();
  frontBounds.max[0] = x;
  backBounds.min[0] = x;
  if (route != "fresh" && route != "wrapped fresh")
  {
    frontBounds.max[2] = 32 + x / 2;
  }
  for (size_t axis = 0; axis < 3; ++axis)
  {
    CHECK(
      node->brush().bounds().min[axis]
      == Catch::Approx(frontBounds.min[axis]).margin(1e-9));
    CHECK(
      node->brush().bounds().max[axis]
      == Catch::Approx(frontBounds.max[axis]).margin(1e-9));
    CHECK(
      back->brush().bounds().min[axis]
      == Catch::Approx(backBounds.min[axis]).margin(1e-9));
    CHECK(
      back->brush().bounds().max[axis]
      == Catch::Approx(backBounds.max[axis]).margin(1e-9));
  }
  auto bindings = std::set<size_t>{};
  for (const auto* half : {node, back})
  {
    auto cutCount = size_t{0};
    const auto normal = half == node ? vm::vec3d{1, 0, 0} : vm::vec3d{-1, 0, 0};
    const auto nearest =
      std::ranges::min_element(before.faces(), {}, [&](const auto& face) {
        return vm::squared_length(face.boundary().normal - normal);
      });
    for (const auto& face : half->brush().faces())
    {
      CHECK(bindings.insert(face.lineNumber()).second);
      if (face.boundary().normal == normal)
      {
        ++cutCount;
        CHECK(face.materialName() == nearest->materialName());
        CHECK(face.uvAttributes() == nearest->uvAttributes());
        const auto uv = face.takeUvCoordSystemSnapshot();
        REQUIRE(uv);
        CHECK(uv->uAxis == (half == node ? vm::vec3d{0, 1, 0} : vm::vec3d{0, -1, 0}));
        CHECK(uv->vAxis == vm::vec3d{0, 0, -1});
      }
      else if (half == node)
      {
        CHECK(std::ranges::any_of(before.faces(), [&](const auto& source) {
          return source.lineNumber() == face.lineNumber();
        }));
      }
      else
      {
        CHECK(std::ranges::none_of(before.faces(), [&](const auto& source) {
          return source.lineNumber() == face.lineNumber();
        }));
      }
    }
    CHECK(cutCount == 1);
  }
  const auto front = node->brush();
  const auto backState = back->brush();
  const auto after = map.vmfScene()->serialize(map.worldNode());
  const auto afterPositions = filePositions(map);
  CHECK(after == map.vmfScene()->serialize(map.worldNode()));
  CHECK(nativeFragment(after, "9") == nativeFragment(original, "9"));
  if (route == "entity" || route == "duplicated child")
  {
    CHECK(after.find("color \"001 002 003\"") != std::string::npos);
    CHECK(after.find("OnUser1 \"marker,Disable,,1,-1\"") != std::string::npos);
  }
  for (int replay = 0; replay < 2; ++replay)
  {
    map.undoCommand();
    CHECK(map.modificationCount() == count);
    CHECK(parent->childCount() == children);
    CHECK(back->parent() == nullptr);
    CHECK(map.selection().nodes == beforeSelection);
    CHECK(filePositions(map) == beforePositions);
    checkReopenedBrush(node->brush(), before);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == beforeBytes);
    const auto parked = env.dir() / ("parked" + std::to_string(replay) + ".vmf");
    REQUIRE(map.saveAs(parked).is_success());
    CHECK(readBinary(parked) == beforeBytes);
    auto parkedScene = VmfScene::read(readBinary(parked), map.worldBounds());
    CHECK(parkedScene.serialize(parkedScene.world()) == beforeBytes);
    map.redoCommand();
    CHECK(map.modificationCount() == count + 1);
    CHECK(back->parent() == parent);
    CHECK(
      std::ranges::find(map.selection().brushes, back) != map.selection().brushes.end());
    checkReopenedBrush(node->brush(), front);
    checkReopenedBrush(back->brush(), backState);
    CHECK(filePositions(map) == afterPositions);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == after);
  }
  const auto saved = env.dir() / "both saved.vmf";
  REQUIRE(map.saveAs(saved).is_success());
  REQUIRE(map.save().is_success());
  CHECK(readBinary(saved) == after);
  auto recovered = MapFixture{};
  auto& reopened = recovered.load(saved, config);
  checkReopenedBrush(
    dynamic_cast<BrushNode&>(nativeNode(reopened, id)).brush(), front, false);
  checkReopenedBrush(
    dynamic_cast<BrushNode&>(nativeNode(reopened, backId)).brush(), backState, false);
  REQUIRE(translateSelection(map, {4, 0, 0}));
  CHECK_NOTHROW(
    VmfScene::read(map.vmfScene()->serialize(map.worldNode()), map.worldBounds()));
  map.undoCommand();
  const auto y = front.bounds().center().y();
  REQUIRE(clipBrushesBoth(map, {node, back}, {{{0, y, 0}, {64, y, 0}, {0, y, 64}}}));
  CHECK(map.selection().brushes.size() == 4);
  CHECK_NOTHROW(
    VmfScene::read(map.vmfScene()->serialize(map.worldNode()), map.worldBounds()));
  CHECK(readBinary(path) == original);
}

TEST_CASE("VmfMap Both no-op mixed and refusal allocator controls", "[vmf]")
{
  auto env = fs::TestEnvironment{};
  const auto path = env.dir() / "both controls.vmf";
  const auto original = nativeRamp(false);
  writeBinary(path, original);
  auto fixture = MapFixture{};
  const auto config =
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}};
  auto& map = fixture.load(path, config);
  auto* node = dynamic_cast<BrushNode*>(&nativeNode(map, "2"));
  REQUIRE(node);
  selectNodes(map, {node});
  const auto plane = std::array<vm::vec3d, 3>{{{32, 0, 0}, {32, 0, 64}, {32, 64, 0}}};
  SECTION(
    "all no-op tangent invalid plane duplicate and nonfinite leave all state unchanged")
  {
    const auto count = map.modificationCount();
    const auto positions = filePositions(map);
    const auto selected = map.selection().nodes;
    const auto undo = map.canUndoCommand();
    const auto redo = map.canRedoCommand();
    CHECK_FALSE(
      clipBrushesBoth(map, {node}, {{{128, 0, 0}, {128, 0, 64}, {128, 64, 0}}}));
    CHECK_FALSE(clipBrushesBoth(map, {node}, {{{64, 0, 0}, {64, 0, 64}, {64, 64, 0}}}));
    CHECK_FALSE(clipBrushesBoth(map, {node}, {{{0, 0, 0}, {0, 0, 64}, {0, 64, 0}}}));
    CHECK_FALSE(clipBrushesBoth(map, {node}, {{{0, 0, 0}, {0, 0, 0}, {0, 0, 0}}}));
    auto invalid = plane;
    invalid[0][0] = std::numeric_limits<double>::quiet_NaN();
    CHECK_FALSE(clipBrushesBoth(map, {node}, invalid));
    CHECK_FALSE(clipBrushesBoth(map, {node, node}, plane));
    CHECK(map.modificationCount() == count);
    CHECK(map.canUndoCommand() == undo);
    CHECK(map.canRedoCommand() == redo);
    CHECK(filePositions(map) == positions);
    CHECK(map.selection().nodes == selected);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    REQUIRE(clipBrushesBoth(map, {node}, plane));
    CHECK(map.vmfScene()->nativeId(*map.selection().brushes.back()) == "10");
    CHECK(
      map.vmfScene()->serialize(map.worldNode()).find("side\n{\n\"id\" \"9\"")
      != std::string::npos);
  }
  SECTION("mixed no-op survives selected and is validated even when it does not split")
  {
    duplicateSelectedNodes(map);
    auto* untouched = map.selection().brushes.front();
    REQUIRE(translateSelection(map, {128, 0, 0}));
    selectNodes(map, {node, untouched});
    const auto before = map.vmfScene()->serialize(map.worldNode());
    const auto untouchedState = untouched->brush();
    const auto count = map.modificationCount();
    const auto positions = filePositions(map);
    untouched->setVisibilityState(VisibilityState::Hidden);
    CHECK_FALSE(clipBrushesBoth(map, {node, untouched}, plane));
    untouched->setVisibilityState(VisibilityState::Inherited);
    CHECK(map.modificationCount() == count);
    CHECK(filePositions(map) == positions);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == before);
    REQUIRE(clipBrushesBoth(map, {node, untouched}, plane));
    CHECK(map.selection().brushes.size() == 3);
    CHECK(untouched->selected());
    checkReopenedBrush(untouched->brush(), untouchedState);
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == before);
    CHECK(untouched->selected());
  }
}

TEST_CASE(
  "VmfMap Both replay refuses changed live owner or parked payload without retry",
  "[vmf]")
{
  const auto changed =
    GENERATE(std::string{"owner"}, std::string{"parked"}, std::string{"live"});
  CAPTURE(changed);
  auto env = fs::TestEnvironment{};
  const auto path = env.dir() / "both replay.vmf";
  writeBinary(path, nativeRamp(false));
  auto fixture = MapFixture{};
  auto& map = fixture.load(
    path,
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  auto* node = dynamic_cast<BrushNode*>(&nativeNode(map, "2"));
  REQUIRE(node);
  selectNodes(map, {node});
  REQUIRE(clipBrushesBoth(map, {node}, {{{32, 0, 0}, {32, 0, 64}, {32, 64, 0}}}));
  auto* back = map.selection().brushes.back();
  REQUIRE(back != node);
  map.undoCommand();
  const auto count = map.modificationCount();
  const auto selected = map.selection().nodes;
  if (changed == "owner")
  {
    node->parent()->setVisibilityState(VisibilityState::Hidden);
  }
  else
  {
    auto* target = changed == "parked" ? back : node;
    auto payload = target->brush();
    payload.faces().front().setMaterialName("synthetic/forged");
    target->setBrush(std::move(payload));
  }
  const auto positions = filePositions(map);
  map.redoCommand();
  CHECK(map.modificationCount() == count);
  CHECK(filePositions(map) == positions);
  CHECK(map.selection().nodes == selected);
  CHECK_FALSE(map.canRedoCommand());
  CHECK(node->brush().bounds().max.x() == 64);
}

TEST_CASE("VmfMap Both multi-parent batch admission and ownership", "[vmf]")
{
  const auto kind = GENERATE(
    std::string{"valid"},
    std::string{"hidden owner"},
    std::string{"unsupported owner"},
    std::string{"opaque"},
    std::string{"displacement"});
  CAPTURE(kind);
  auto env = fs::TestEnvironment{};
  const auto path = env.dir() / "both parents.vmf";
  auto original = nativeRamp(false);
  auto second =
    nativeFragment(kind == "displacement" ? nativeDisplacementRoom() : original, "2");
  for (int id = 8; id >= 2; --id)
  {
    const auto token = "\"id\" \"" + std::to_string(id) + "\"";
    const auto at = second.find(token);
    REQUIRE(at != std::string::npos);
    second.replace(at, token.size(), "\"id\" \"" + std::to_string(id + 20) + "\"");
  }
  if (kind == "opaque")
  {
    second.insert(second.find("\"smoothing_groups\""), "future { key value } ");
  }
  original += "entity { id 100 classname func_detail " + second + " }";
  writeBinary(path, original);
  const auto config =
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}};
  auto fixture = MapFixture{};
  auto& map = fixture.load(path, config);
  auto* first = dynamic_cast<BrushNode*>(&nativeNode(map, "2"));
  auto* later = dynamic_cast<BrushNode*>(&nativeNode(map, "22"));
  REQUIRE(first);
  REQUIRE(later);
  auto* owner = dynamic_cast<EntityNode*>(later->parent());
  REQUIRE(owner);
  selectNodes(map, {first, later});
  const auto beforePositions = filePositions(map);
  const auto selected = map.selection().nodes;
  const auto count = map.modificationCount();
  const auto entity = owner->entity();
  if (kind == "hidden owner")
  {
    owner->setVisibilityState(VisibilityState::Hidden);
  }
  if (kind == "unsupported owner")
  {
    auto changed = entity;
    changed.setClassname("func_instance");
    owner->setEntity(std::move(changed));
  }
  const auto plane = std::array<vm::vec3d, 3>{{{32, 0, 0}, {32, 0, 64}, {32, 64, 0}}};
  if (kind != "valid")
  {
    CHECK_FALSE(clipBrushesBoth(map, {first, later}, plane));
    owner->setEntity(entity);
    owner->setVisibilityState(VisibilityState::Inherited);
    CHECK(map.modificationCount() == count);
    CHECK(filePositions(map) == beforePositions);
    CHECK(map.selection().nodes == selected);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    REQUIRE(clipBrushesBoth(map, {first}, plane));
    CHECK(
      map.vmfScene()->serialize(map.worldNode()).find("side\n{\n\"id\" \"29\"")
      != std::string::npos);
    CHECK(map.vmfScene()->nativeId(*map.selection().brushes.back()) == "101");
  }
  else
  {
    REQUIRE(clipBrushesBoth(map, {first, later}, plane));
    REQUIRE(map.selection().brushes.size() == 4);
    const auto halves = map.selection().nodes;
    CHECK(owner->childCount() == 2);
    CHECK(map.worldNode().defaultLayer()->childCount() == 4);
    const auto after = map.vmfScene()->serialize(map.worldNode());
    const auto afterPositions = filePositions(map);
    map.undoCommand();
    CHECK(owner->childCount() == 1);
    CHECK(map.worldNode().defaultLayer()->childCount() == 3);
    CHECK(map.selection().nodes == selected);
    CHECK(filePositions(map) == beforePositions);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    map.redoCommand();
    CHECK(map.selection().nodes == halves);
    CHECK(filePositions(map) == afterPositions);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == after);
    CHECK_NOTHROW(VmfScene::read(after, map.worldBounds()));
    // Destruction of attached command history must leave tree-owned halves alive.
    map.commandProcessor().clear();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == after);
  }
}

TEST_CASE("VmfMap native group authoring loaded projection and property control", "[vmf]")
{
  auto env = fs::TestEnvironment{};
  const auto path = env.dir() / "nested native groups.vmf";
  auto original = nativeRamp(false);
  const auto solidEnd = original.find("}\r\neditor { ");
  REQUIRE(solidEnd != std::string::npos);
  original.insert(solidEnd, "editor { \"groupid\" \"11\" }\r\n");
  const auto worldEditor = original.find("editor { \"color\"");
  REQUIRE(worldEditor != std::string::npos);
  original.insert(
    worldEditor,
    "group { \"id\" \"10\" editor { \"color\" \"1 2 3\" } }\r\n"
    "group { \"id\" \"11\" editor { \"groupid\" \"10\" } }\r\n");
  writeBinary(path, original);
  const auto config =
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}};
  auto fixture = MapFixture{};
  auto& map = fixture.load(path, config);
  const auto unchanged = env.dir() / "unchanged.vmf";
  REQUIRE(map.saveAs(unchanged).is_success());
  CHECK(readBinary(unchanged) == original);

  // This supported unrelated edit must ACT even before group projection exists.
  auto& marker = nativeNode(map, "9");
  selectNodes(map, {&marker});
  REQUIRE(setEntityProperty(map, "targetname", "acted_marker"));
  const auto changed = env.dir() / "changed.vmf";
  REQUIRE(map.saveAs(changed).is_success());
  auto expected = original;
  expected.replace(
    expected.find("untouched_marker"),
    std::string{"untouched_marker"}.size(),
    "acted_marker");
  CHECK(readBinary(changed) == expected);
  map.undoCommand();
  const auto undone = env.dir() / "undone.vmf";
  REQUIRE(map.saveAs(undone).is_success());
  CHECK(readBinary(undone) == original);

  auto groups = std::vector<GroupNode*>{};
  const auto visit = [&](auto&& self, Node& node) -> void {
    if (auto* group = dynamic_cast<GroupNode*>(&node))
    {
      groups.push_back(group);
    }
    for (auto* child : node.children())
    {
      self(self, *child);
    }
  };
  visit(visit, map.worldNode());
  REQUIRE(groups.size() == 2);
  CHECK(map.vmfScene()->nativeId(*groups[0]) == "10");
  CHECK(map.vmfScene()->nativeId(*groups[1]) == "11");
  CHECK(groups[1]->parent() == groups[0]);
  CHECK(nativeNode(map, "2").parent() == groups[1]);
  const auto originalOrder = map.worldNode().defaultLayer()->children();
  deselectAll(map);
  selectNodes(map, {&marker, groups[0]});
  REQUIRE(canGroupSelectedNodes(map));
  auto* outer = groupSelectedNodes(map, "ignored native name");
  REQUIRE(outer);
  CHECK(map.vmfScene()->nativeId(*outer) == "12");
  CHECK(outer->group().name() == "Group 12");
  CHECK(outer->children() == std::vector<Node*>{&marker, groups[0]});
  CHECK(map.selection().nodes == std::vector<Node*>{outer});
  const auto grouped = env.dir() / "grouped.vmf";
  REQUIRE(map.saveAs(grouped).is_success());
  const auto groupedBytes = readBinary(grouped);
  CHECK(groupedBytes != original);
  auto reopenedFixture = MapFixture{};
  auto& reopened = reopenedFixture.load(grouped, config);
  CHECK(nativeNode(reopened, "10").parent() == &nativeNode(reopened, "12"));
  CHECK(nativeNode(reopened, "9").parent() == &nativeNode(reopened, "12"));
  CHECK(
    nativeNode(reopened, "12").children()
    == std::vector<Node*>{&nativeNode(reopened, "10"), &nativeNode(reopened, "9")});
  CHECK(reopened.vmfScene()->serialize(reopened.worldNode()) == groupedBytes);
  REQUIRE(reopened.save().is_success());
  REQUIRE(reopened.save().is_success());
  CHECK(readBinary(grouped) == groupedBytes);
  map.undoCommand();
  CHECK(map.worldNode().defaultLayer()->children() == originalOrder);
  CHECK(map.selection().nodes == std::vector<Node*>{&marker, groups[0]});
  const auto groupUndone = env.dir() / "group undone.vmf";
  REQUIRE(map.saveAs(groupUndone).is_success());
  CHECK(readBinary(groupUndone) == original);
  map.redoCommand();
  CHECK(map.selection().nodes == std::vector<Node*>{outer});
  REQUIRE(canUngroupSelectedNodes(map));
  ungroupSelectedNodes(map);
  CHECK(groups[0]->parent() == map.worldNode().defaultLayer());
  CHECK(groups[1]->parent() == groups[0]);
  const auto dissolved = env.dir() / "dissolved.vmf";
  REQUIRE(map.saveAs(dissolved).is_success());
  CHECK(readBinary(dissolved) == original);
  map.undoCommand();
  const auto restored = env.dir() / "restored.vmf";
  REQUIRE(map.saveAs(restored).is_success());
  CHECK(readBinary(restored) == groupedBytes);
}

TEST_CASE("VmfMap native group authoring grouped ordinary actions", "[vmf]")
{
  auto env = fs::TestEnvironment{};
  const auto path = env.dir() / "grouped action.vmf";
  const auto original = nativeGroupedRamp();
  writeBinary(path, original);
  const auto config =
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}};
  auto fixture = MapFixture{};
  auto& map = fixture.load(path, config);
  auto* outer = dynamic_cast<GroupNode*>(&nativeNode(map, "10"));
  auto* inner = dynamic_cast<GroupNode*>(&nativeNode(map, "11"));
  auto* target = dynamic_cast<BrushNode*>(&nativeNode(map, "2"));
  REQUIRE(outer);
  REQUIRE(inner);
  REQUIRE(target);
  const auto saveReopen = [&]() {
    const auto bytes = map.vmfScene()->serialize(map.worldNode());
    const auto saved = env.dir() / "action saved.vmf";
    REQUIRE(map.saveAs(saved).is_success());
    CHECK(readBinary(saved) == bytes);
    auto reopenedFixture = MapFixture{};
    auto& reopened = reopenedFixture.load(saved, config);
    CHECK(reopened.vmfScene()->serialize(reopened.worldNode()) == bytes);
    CHECK(readBinary(path) == original);
  };

  SECTION("loaded UNGROUP removes only immediate container and replays original bytes")
  {
    selectNodes(map, {outer});
    REQUIRE(canUngroupSelectedNodes(map));
    ungroupSelectedNodes(map);
    CHECK(inner->parent() == map.worldNode().defaultLayer());
    CHECK(target->parent() == inner);
    CHECK(map.selection().nodes == std::vector<Node*>{inner});
    const auto bytes = map.vmfScene()->serialize(map.worldNode());
    const auto parsed = VmfDocument::parse(bytes);
    const auto metadata = SourceEditorMetadata::read(parsed);
    CHECK(metadata.groups.size() == 1);
    saveReopen();
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    CHECK(map.selection().nodes == std::vector<Node*>{outer});
    map.redoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == bytes);
  }
  SECTION("whole group transform and duplicate remap nested identities")
  {
    selectNodes(map, {outer});
    REQUIRE(
      transformSelection(map, "Move group", vm::translation_matrix(vm::vec3d{64, 0, 0})));
    CHECK(target->brush().bounds().min.x() == 64);
    saveReopen();
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    map.redoCommand();
    duplicateSelectedNodes(map);
    REQUIRE(map.selection().groups.size() == 1);
    auto* copy = map.selection().groups.front();
    REQUIRE(copy != outer);
    CHECK(map.vmfScene()->nativeId(*copy) == "12");
    CHECK(copy->linkId() != outer->linkId());
    REQUIRE(copy->childCount() == 1);
    auto* nested = dynamic_cast<GroupNode*>(copy->children().front());
    REQUIRE(nested);
    CHECK(map.vmfScene()->nativeId(*nested) == "13");
    CHECK(nested->linkId() != inner->linkId());
    REQUIRE(nested->childCount() == 1);
    CHECK(map.vmfScene()->nativeId(*nested->children().front()) == "14");
    const auto bytes = map.vmfScene()->serialize(map.worldNode());
    saveReopen();
    map.undoCommand();
    map.redoCommand();
    CHECK(map.selection().groups.front() == copy);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == bytes);
    REQUIRE(removeSelectedNodes(map));
    CHECK(outer->parent() == map.worldNode().defaultLayer());
    map.undoCommand();
    CHECK(map.selection().groups.front() == copy);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == bytes);
  }
  SECTION("open close is transient and create inside group keeps lexical world owner")
  {
    openGroup(map, *outer);
    openGroup(map, *inner);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    REQUIRE(createBrush(map, nativeCubePoints()));
    auto* added = map.selection().brushes.front();
    CHECK(added->parent() == inner);
    const auto id = map.vmfScene()->nativeId(*added);
    saveReopen();
    const auto bytes = map.vmfScene()->serialize(map.worldNode());
    CHECK(nativeFragment(bytes, id).find("groupid") != std::string::npos);
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    map.redoCommand();
    CHECK(map.selection().brushes.front() == added);
    closeGroup(map);
    closeGroup(map);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == bytes);
  }
  SECTION("leaf duplicate delete and plain brush entity wrapping")
  {
    openGroup(map, *outer);
    openGroup(map, *inner);
    selectNodes(map, {target});
    duplicateSelectedNodes(map);
    REQUIRE(map.selection().brushes.size() == 1);
    auto* copy = map.selection().brushes.front();
    REQUIRE(copy != target);
    CHECK(copy->parent() == inner);
    saveReopen();
    REQUIRE(removeSelectedNodes(map));
    map.undoCommand();
    CHECK(copy->parent() == inner);
    const auto definition = EntityDefinition{.name = "func_detail"};
    auto* entity = createBrushEntity(map, definition);
    REQUIRE(entity);
    CHECK(entity->parent() == inner);
    CHECK(copy->parent() == entity);
    saveReopen();
    map.undoCommand();
    CHECK(copy->parent() == inner);
    saveReopen();
  }
  SECTION("Front Back and Both ACT under nested group")
  {
    const auto mode = GENERATE(0, 1, 2);
    const auto plane =
      mode == 1 ? std::array<vm::vec3d, 3>{{{32, 0, 0}, {32, 64, 0}, {32, 0, 64}}}
                : std::array<vm::vec3d, 3>{{{32, 0, 0}, {32, 0, 64}, {32, 64, 0}}};
    openGroup(map, *outer);
    openGroup(map, *inner);
    selectNodes(map, {target});
    REQUIRE((mode == 2 ? clipBrushesBoth : clipBrushes)(map, {target}, plane));
    CHECK(target->parent() == inner);
    if (mode == 1)
    {
      CHECK(target->brush().bounds().min.x() == 32);
    }
    else
    {
      CHECK(target->brush().bounds().max.x() == 32);
    }
    CHECK(inner->childCount() == (mode == 2 ? 2 : 1));
    const auto bytes = map.vmfScene()->serialize(map.worldNode());
    saveReopen();
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    map.redoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == bytes);
  }
}

TEST_CASE(
  "VmfMap native group authoring fresh template promotion and exact order", "[vmf]")
{
  const auto templateMap = GENERATE(false, true);
  auto env = fs::TestEnvironment{};
  const auto starter = env.dir() / "starter.vmf";
  writeBinary(
    starter, templateMap ? nativeRamp(false) : "world { id 1 classname worldspawn }\n");
  auto config =
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}};
  config.gameInfo.gameConfig.fileFormats = {{"Source VMF", starter}};
  auto fixture = MapFixture{};
  auto& map = fixture.create(config);
  REQUIRE(createBrush(map, nativeCubePoints()));
  auto* brush = map.selection().brushes.front();
  auto* entity = createBrushEntity(map, EntityDefinition{.name = "func_detail"});
  REQUIRE(entity);
  REQUIRE(brush->parent() == entity);
  const auto definition = EntityDefinition{
    .name = "info_target",
    .pointEntityDefinition = PointEntityDefinition{.bounds = vm::bbox3d{8}}};
  auto* point = createPointEntity(map, definition, vm::vec3d{128, 0, 0});
  REQUIRE(point);
  auto* foreign = createPointEntity(map, definition, vm::vec3d{256, 0, 0});
  REQUIRE(foreign);
  // An unrelated sibling must not be detached merely to restore ordering.
  const auto order = map.worldNode().defaultLayer()->children();
  auto notifications = size_t{0};
  const auto witness =
    map.nodesWillBeRemovedNotifier.connect([&](const std::vector<Node*>& nodes) {
      CHECK(std::ranges::find(nodes, foreign) == nodes.end());
      ++notifications;
    });
  deselectAll(map);
  selectNodes(map, {brush, point});
  const auto selection = map.selection().nodes;
  const auto before = map.vmfScene()->serialize(map.worldNode());
  const auto count = map.modificationCount();
  auto* group = groupSelectedNodes(map, "not native metadata");
  REQUIRE(group);
  CHECK(group->children() == std::vector<Node*>{entity, point});
  CHECK(brush->parent() == entity);
  CHECK(map.modificationCount() == count + 1);
  const auto bytes = map.vmfScene()->serialize(map.worldNode());
  map.undoCommand();
  CHECK(map.modificationCount() == count);
  CHECK(map.worldNode().defaultLayer()->children() == order);
  CHECK(map.selection().nodes == selection);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == before);
  map.redoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == bytes);
  REQUIRE(notifications > 0);
  const auto saved = env.dir() / "fresh grouped.vmf";
  REQUIRE(map.saveAs(saved).is_success());
  auto reopenedFixture = MapFixture{};
  auto& reopened = reopenedFixture.load(saved, config);
  auto& reopenedEntity = nativeNode(reopened, map.vmfScene()->nativeId(*entity));
  CHECK(dynamic_cast<GroupNode*>(reopenedEntity.parent()));
  CHECK(
    nativeNode(reopened, map.vmfScene()->nativeId(*brush)).parent() == &reopenedEntity);
}

TEST_CASE(
  "VmfMap native group authoring unsupported components and allocator control", "[vmf]")
{
  const auto kind = GENERATE(
    std::string{"dangling"},
    std::string{"cycle"},
    std::string{"ambiguous"},
    std::string{"hidden"},
    std::string{"opaque"},
    std::string{"entity internal"},
    std::string{"duplicate group id"},
    std::string{"invalid group id"},
    std::string{"missing group id"},
    std::string{"repeated group id"},
    std::string{"dangling entity owner"});
  CAPTURE(kind);
  auto source = kind == "dangling entity owner" ? nativeRamp(false) : nativeGroupedRamp();
  if (kind == "dangling entity owner")
  {
    source.insert(
      source.find("solid {"),
      "} entity { id 12 classname func_detail editor { groupid 99 } ");
  }
  if (kind == "dangling")
  {
    source.replace(source.find("groupid 11"), 10, "groupid 99");
  }
  if (kind == "cycle")
  {
    source.replace(source.find("color \"1 2 3\""), 13, "groupid 11");
  }
  if (kind == "ambiguous")
  {
    source.insert(source.find("groupid 11"), "groupid 10 ");
  }
  if (kind == "hidden")
  {
    source.insert(source.find("solid {"), "hidden { ");
    source.insert(source.find("group { id 10"), "} ");
  }
  if (kind == "opaque")
  {
    source.insert(source.find("group { id 11") + 8, "foreign { sides 3 } ");
  }
  if (kind == "entity internal")
  {
    source.insert(source.find("solid {"), "} entity { id 12 classname func_detail ");
  }
  if (kind == "duplicate group id")
  {
    source.insert(source.find("group { id 11"), "group { id 10 } ");
  }
  if (kind == "invalid group id")
  {
    source.replace(source.find("id 10"), 5, "id nope");
  }
  if (kind == "missing group id")
  {
    source.erase(source.find("id 10"), 5);
  }
  if (kind == "repeated group id")
  {
    source.insert(source.find("id 10"), "id 10 ");
  }
  auto env = fs::TestEnvironment{};
  const auto path = env.dir() / "unsupported group.vmf";
  writeBinary(path, source);
  const auto config =
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}};
  auto fixture = MapFixture{};
  auto& map = fixture.load(path, config);
  CHECK_FALSE(map.vmfScene()->diagnostics().empty());
  auto& target = nativeNode(map, "2");
  auto& marker = nativeNode(map, "9");
  selectNodes(map, {&marker, &target}); // valid earlier candidate, invalid later closure
  if (kind == "hidden")
  {
    CHECK_FALSE(target.selected());
    REQUIRE(marker.selected());
    REQUIRE(map.selection().nodes == std::vector<Node*>{&marker});
    // Deliberately UNSAFE low-level precondition, not ordinary selectable behavior.
    // Keep the backend whole-closure refusal acted after the selection-veto proof.
    map.selectionWillChangeNotifier();
    target.select();
    auto changed = SelectionChange{};
    changed.selectedNodes = {&target};
    map.selectionDidChangeNotifier(changed);
    REQUIRE(target.selected());
    REQUIRE(map.selection().nodes == std::vector<Node*>{&marker, &target});
  }
  const auto selection = map.selection().nodes;
  const auto positions = filePositions(map);
  const auto count = map.modificationCount();
  CHECK_FALSE(canGroupSelectedNodes(map));
  CHECK_FALSE(groupSelectedNodes(map, ""));
  CHECK(map.selection().nodes == selection);
  CHECK(filePositions(map) == positions);
  CHECK(map.modificationCount() == count);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  if (kind == "dangling entity owner")
  {
    deselectAll(map);
    selectNodes(map, {&target});
    CHECK_FALSE(transformSelection(
      map, "Refuse unsupported owner", vm::translation_matrix(vm::vec3d{16, 0, 0})));
    auto* brush = dynamic_cast<BrushNode*>(&target);
    REQUIRE(brush);
    CHECK_FALSE(clipBrushes(map, {brush}, {{{32, 0, 0}, {32, 0, 64}, {32, 64, 0}}}));
    duplicateSelectedNodes(map);
    CHECK(map.selection().nodes == std::vector<Node*>{&target});
    CHECK_FALSE(removeSelectedNodes(map));
    CHECK(map.modificationCount() == count);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  }
  deselectAll(map);
  selectNodes(map, {&marker});
  REQUIRE(setEntityProperty(map, "targetname", "unrelated_acted"));
  CHECK(map.vmfScene()->serialize(map.worldNode()) != source);
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  const auto definition = EntityDefinition{
    .name = "info_target",
    .pointEntityDefinition = PointEntityDefinition{.bounds = vm::bbox3d{8}}};
  auto* control = createPointEntity(map, definition, vm::vec3d{128, 0, 0});
  REQUIRE(control);
  CHECK(
    map.vmfScene()->nativeId(*control)
    == (kind == "entity internal" || kind == "dangling entity owner" ? "13" : "12"));
}

TEST_CASE(
  "VmfMap native group authoring rename linked preview and inverse guards", "[vmf]")
{
  auto env = fs::TestEnvironment{};
  const auto path = env.dir() / "group guards.vmf";
  const auto source = nativeGroupedRamp();
  writeBinary(path, source);
  const auto preview = GENERATE(false, true);
  const auto config = MapFixtureConfig{
    .mapFormat = MapFormat::SourceVMF,
    .worldBounds = vm::bbox3d{4096},
    .readOnlyVmfPreview = preview};
  auto fixture = MapFixture{};
  auto& map = fixture.load(path, config);
  auto* outer = dynamic_cast<GroupNode*>(&nativeNode(map, "10"));
  REQUIRE(outer);
  selectNodes(map, {outer});
  const auto count = map.modificationCount();
  renameSelectedGroups(map, "forbidden");
  CHECK(outer->group().name() == "Group 10");
  CHECK_FALSE(canCreateLinkedDuplicate(map));
  CHECK_FALSE(createLinkedDuplicate(map));
  CHECK_FALSE(canSeparateSelectedLinkedGroups(map));
  separateSelectedLinkedGroups(map);
  CHECK_FALSE(canExtractLinkedGroups(map));
  CHECK(extractLinkedGroups(map).empty());
  mergeSelectedGroupsWithGroup(map, outer);
  CHECK(map.modificationCount() == count);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  if (preview)
  {
    CHECK_FALSE(canGroupSelectedNodes(map));
    CHECK_FALSE(canUngroupSelectedNodes(map));
    CHECK_FALSE(groupSelectedNodes(map, ""));
    ungroupSelectedNodes(map);
    CHECK(map.modificationCount() == count);
  }
  else
  {
    auto* group = groupSelectedNodes(map, "");
    REQUIRE(group);
    const auto grouped = map.vmfScene()->serialize(map.worldNode());
    const auto selected = map.selection().nodes;
    const auto order = map.worldNode().defaultLayer()->children();
    group->setVisibilityState(VisibilityState::Hidden);
    map.undoCommand();
    CHECK(map.selection().nodes == selected);
    CHECK(map.worldNode().defaultLayer()->children() == order);
    CHECK(outer->parent() == group);
    group->setVisibilityState(VisibilityState::Inherited);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == grouped);
  }
}

TEST_CASE(
  "VmfMap native group authoring raw membership numeric identity and budget guards",
  "[vmf]")
{
  const auto size = GENERATE(5, 90, 4097);
  auto source = nativeGroupedRamp();
  const auto id = size == 5 ? std::string{"00010"} : std::string(size - 1, '9') + '8';
  source.replace(source.find("id 10"), 5, "id " + id);
  source.replace(source.find("groupid 10"), 10, "groupid " + id);
  auto env = fs::TestEnvironment{};
  const auto path = env.dir() / "numeric groups.vmf";
  writeBinary(path, source);
  const auto config =
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}};
  auto fixture = MapFixture{};
  auto& map = fixture.load(path, config);
  auto* outer = dynamic_cast<GroupNode*>(&nativeNode(map, id));
  REQUIRE(outer);
  CHECK(outer->group().name() == "Group " + id);
  openGroup(map, *outer);
  auto* inner = dynamic_cast<GroupNode*>(&nativeNode(map, "11"));
  REQUIRE(inner);
  openGroup(map, *inner);
  auto& target = nativeNode(map, "2");
  selectNodes(map, {&target});
  const auto positions = filePositions(map);
  const auto count = map.modificationCount();
  if (size > 4096)
  {
    CHECK_FALSE(canGroupSelectedNodes(map));
    CHECK_FALSE(groupSelectedNodes(map, ""));
    CHECK(filePositions(map) == positions);
    CHECK(map.modificationCount() == count);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
    return;
  }
  auto* group = groupSelectedNodes(map, "");
  REQUIRE(group);
  const auto next = size == 5 ? std::string{"12"} : std::string(size - 1, '9') + '9';
  CHECK(map.vmfScene()->nativeId(*group) == next);
  auto expectedSolid = nativeFragment(source, "2");
  expectedSolid.replace(expectedSolid.find("groupid 11"), 10, "groupid \"" + next + "\"");
  const auto bytes = map.vmfScene()->serialize(map.worldNode());
  CHECK(nativeFragment(bytes, "2") == expectedSolid);
  CHECK(nativeFragment(bytes, id) == nativeFragment(source, id));
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  map.redoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == bytes);
  ungroupSelectedNodes(map);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  const auto saved = env.dir() / "numeric saved.vmf";
  REQUIRE(map.saveAs(saved).is_success());
  CHECK(readBinary(saved) == source);
}

TEST_CASE(
  "VmfMap native group authoring foreign siblings and live closure guards", "[vmf]")
{
  auto source = nativeGroupedRamp();
  source.insert(
    source.find("\"untouched_marker\"") + std::string{"\"untouched_marker\""}.size(),
    " editor { groupid 999 note first note second } ");
  auto env = fs::TestEnvironment{};
  const auto path = env.dir() / "foreign sibling.vmf";
  writeBinary(path, source);
  const auto config =
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}};
  auto fixture = MapFixture{};
  auto& map = fixture.load(path, config);
  auto& foreign = nativeNode(map, "9");
  auto& outer = nativeNode(map, "10");
  const auto order = map.worldNode().defaultLayer()->children();
  const auto witness =
    map.nodesWillBeRemovedNotifier.connect([&](const std::vector<Node*>& nodes) {
      CHECK(std::ranges::find(nodes, &foreign) == nodes.end());
    });
  selectNodes(map, {&outer});
  auto* created = groupSelectedNodes(map, "");
  REQUIRE(created);
  const auto bytes = map.vmfScene()->serialize(map.worldNode());
  CHECK(nativeFragment(bytes, "9") == nativeFragment(source, "9"));
  map.undoCommand();
  CHECK(map.worldNode().defaultLayer()->children() == order);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  map.redoCommand();
  const auto selected = map.selection().nodes;
  const auto count = map.modificationCount();
  const auto mode = GENERATE(0, 1, 2);
  if (mode == 0)
  {
    foreign.parent()->removeChild(&foreign);
    created->addChild(&foreign);
  }
  else if (mode == 1)
  {
    created->setLinkId("foreign-link");
  }
  else
  {
    auto* nested = dynamic_cast<GroupNode*>(&nativeNode(map, "11"));
    REQUIRE(nested);
    created->setLinkId(nested->linkId());
  }
  CHECK_FALSE(canUngroupSelectedNodes(map));
  ungroupSelectedNodes(map);
  CHECK(map.selection().nodes == selected);
  CHECK(map.modificationCount() == count);
  map.undoCommand();
  CHECK(outer.parent() == created);
  CHECK(map.selection().nodes == selected);
  CHECK_THROWS_AS(map.vmfScene()->serialize(map.worldNode()), std::invalid_argument);
  if (mode == 0)
  {
    created->removeChild(&foreign);
    map.worldNode().defaultLayer()->insertChild(0, &foreign);
  }
}

TEST_CASE(
  "VmfMap native group authoring staged later duplicate budget refusal is atomic",
  "[vmf]")
{
  auto source = nativeGroupedRamp();
  const auto huge = std::string(4095, '9') + '8';
  source.replace(source.find("id 10"), 5, "id " + huge);
  source.replace(source.find("groupid 10"), 10, "groupid " + huge);
  auto env = fs::TestEnvironment{};
  const auto path = env.dir() / "staged group budget.vmf";
  writeBinary(path, source);
  const auto config =
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}};
  auto fixture = MapFixture{};
  auto& map = fixture.load(path, config);
  auto& marker = nativeNode(map, "9");
  auto& inner = nativeNode(map, "11");
  selectNodes(map, {&marker, &inner}); // different physical parents, one whole batch
  const auto selection = map.selection().nodes;
  const auto positions = filePositions(map);
  const auto count = map.modificationCount();
  duplicateSelectedNodes(map); // first legal ID stages, a later ID grows to 4097 digits
  CHECK(map.selection().nodes == selection);
  CHECK(map.modificationCount() == count);
  CHECK(filePositions(map) == positions);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  auto* target = dynamic_cast<BrushNode*>(&nativeNode(map, "2"));
  REQUIRE(target);
  REQUIRE(clipBrushes(map, {target}, {{{32, 0, 0}, {32, 0, 64}, {32, 64, 0}}}));
  const auto clipped = VmfDocument::parse(map.vmfScene()->serialize(map.worldNode()));
  CHECK(std::ranges::any_of(clipped.entries(), [&](const auto& row) {
    return row.value && row.parent && clipped.tokenContents(row.key) == "id"
           && clipped.tokenContents(*row.value) == "9"
           && clipped.tokenContents(clipped.entries()[*row.parent].key) == "side";
  }));
  map.undoCommand();
  deselectAll(map);
  selectNodes(map, {&marker});
  REQUIRE(canGroupSelectedNodes(map));
  auto* group = groupSelectedNodes(map, "");
  REQUIRE(group);
  CHECK(map.vmfScene()->nativeId(*group) == std::string(4096, '9'));
  const auto bytes = map.vmfScene()->serialize(map.worldNode());
  const auto saved = env.dir() / "budget control.vmf";
  REQUIRE(map.saveAs(saved).is_success());
  CHECK(readBinary(saved) == bytes);
}

TEST_CASE(
  "VmfMap native group authoring admission ambiguous candidate isolation", "[vmf]")
{
  const auto editor = GENERATE(
    std::string{"editor { groupid 10 groupid 10 }"},
    std::string{"editor { groupid 10 groupid 20 }"},
    std::string{"editor { groupid 00010 groupid 020 }"},
    std::string{"editor { groupid 10 } editor { groupid 20 }"},
    std::string{"editor {} editor { groupid 010 }"},
    std::string{"editor scalar editor { groupid 010 }"});
  const auto entityMember = GENERATE(false, true);
  CAPTURE(editor, entityMember);
  const auto implicates20 = editor.find("20") != std::string::npos;
  auto source = nativeGroupedRamp();
  const auto old =
    std::string{"editor { groupid 11 color \"9 8 7\" note first note second }"};
  if (!entityMember)
  {
    source.replace(source.find(old), old.size(), editor);
  }
  source.insert(source.find("group { id 11"), "group { id 20 } group { id 30 } ");
  source += "entity { id 21 classname info_target "
    + (entityMember ? editor : std::string{"editor { groupid 10 }"}) + " }\r\n"
    "entity { id 22 classname info_target editor { groupid 20 } }\r\n"
    "entity { id 23 classname info_target editor { groupid 11 } }\r\n"
    "entity { id 24 classname info_target editor { groupid 10 } }\r\n";
  auto env = fs::TestEnvironment{};
  const auto path = env.dir() / "ambiguous candidates.vmf";
  writeBinary(path, source);
  auto fixture = MapFixture{};
  auto& map = fixture.load(
    path, {.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  auto& marker = nativeNode(map, "9");
  selectNodes(map, {&marker});
  REQUIRE(setEntityProperty(map, "targetname", "admission_control_acted"));
  CHECK(map.vmfScene()->serialize(map.worldNode()) != source);
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  auto ids = std::vector<std::string>{};
  const auto visit = [&](auto&& self, const Node& node) -> void {
    if (dynamic_cast<const GroupNode*>(&node))
    {
      ids.push_back(map.vmfScene()->nativeId(node));
    }
    for (const auto* child : node.children())
    {
      self(self, *child);
    }
  };
  visit(visit, map.worldNode());
  // Do not invoke old UNGROUP/delete on an incorrectly projected empty component.
  CHECK(ids == (implicates20 ? std::vector<std::string>{"30"}
                            : std::vector<std::string>{"20", "30"}));
  for (const auto& id : {"2", "21", "23", "24"})
  {
    deselectAll(map);
    selectNodes(map, {&nativeNode(map, id)});
    const auto selection = map.selection().nodes;
    const auto positions = filePositions(map);
    const auto count = map.modificationCount();
    const auto undo = map.canUndoCommand();
    const auto redo = map.canRedoCommand();
    CHECK_FALSE(canGroupSelectedNodes(map));
    CHECK_FALSE(groupSelectedNodes(map, ""));
    CHECK(map.selection().nodes == selection);
    CHECK(filePositions(map) == positions);
    CHECK(map.modificationCount() == count);
    CHECK(map.canUndoCommand() == undo);
    CHECK(map.canRedoCommand() == redo);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  }
  deselectAll(map);
  selectNodes(map, {&nativeNode(map, "22")});
  CHECK(canGroupSelectedNodes(map) == !implicates20);
  deselectAll(map);
  selectNodes(map, {&marker});
  REQUIRE(canGroupSelectedNodes(map));
  auto* control = groupSelectedNodes(map, "");
  REQUIRE(control);
  CHECK(map.vmfScene()->nativeId(*control) == "31");
  CHECK(marker.parent() == control);
  CHECK(map.vmfScene()->serialize(map.worldNode()) != source);
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
}

TEST_CASE(
  "VmfMap native group authoring admission malformed membership preflight", "[vmf]")
{
  const auto editor = GENERATE(
    std::string{"editor { groupid { raw 77 } }"},
    std::string{"editor { groupid 77 groupid { raw 77 } }"},
    std::string{"editor { visgroupid { raw 77 } }"},
    std::string{"editor { visgroupid 77 visgroupid { raw 77 } }"},
    std::string{"editor { visgroupshown { raw 1 } }"},
    std::string{"editor { visgroupshown 1 visgroupshown { raw 1 } }"},
    std::string{"editor { visgroupautoshown { raw 1 } }"},
    std::string{"editor { visgroupautoshown 1 visgroupautoshown { raw 1 } }"},
    std::string{"editor { visgroupshown yes }"},
    std::string{"editor { visgroupautoshown yes }"},
    std::string{"editor { visgroupshown 1 visgroupshown 1 }"},
    std::string{"editor { visgroupshown 0 }"},
    std::string{"editor { visgroupautoshown 0 }"},
    std::string{"editor { } editor { }"},
    std::string{"editor scalar"});
  CAPTURE(editor);
  auto source = nativeRamp(false);
  source.insert(source.find("}\r\neditor { "), editor + "\r\n");
  auto env = fs::TestEnvironment{};
  const auto path = env.dir() / "block membership.vmf";
  writeBinary(path, source);
  auto fixture = MapFixture{};
  auto& map = fixture.load(
    path, {.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  auto& marker = nativeNode(map, "9");
  selectNodes(map, {&marker});
  REQUIRE(setEntityProperty(map, "targetname", "shape_control_acted"));
  CHECK(map.vmfScene()->serialize(map.worldNode()) != source);
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  deselectAll(map);
  selectNodes(map, {&nativeNode(map, "2")});
  const auto selection = map.selection().nodes;
  const auto positions = filePositions(map);
  const auto count = map.modificationCount();
  const auto undo = map.canUndoCommand();
  const auto redo = map.canRedoCommand();
  CHECK_FALSE(canGroupSelectedNodes(map));
  CHECK_FALSE(groupSelectedNodes(map, ""));
  CHECK_FALSE(map.vmfScene()->diagnostics().empty());
  CHECK(map.selection().nodes == selection);
  CHECK(filePositions(map) == positions);
  CHECK(map.modificationCount() == count);
  CHECK(map.canUndoCommand() == undo);
  CHECK(map.canRedoCommand() == redo);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  deselectAll(map);
  selectNodes(map, {&marker});
  REQUIRE(canGroupSelectedNodes(map));
  auto* control = groupSelectedNodes(map, "");
  REQUIRE(control);
  CHECK(map.vmfScene()->nativeId(*control) == "10");
  CHECK(marker.parent() == control);
  CHECK(map.vmfScene()->serialize(map.worldNode()) != source);
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
}


TEST_CASE(
  "VmfMap native group authoring command live notification index lifetime", "[vmf]")
{
  const auto nested = GENERATE(false, true);
  const auto removeInsideContainer = GENERATE(false, true);
  CAPTURE(nested, removeInsideContainer);
  auto env = fs::TestEnvironment{};
  const auto path = env.dir() / "indexed groups.vmf";
  auto source = nativeGroupedRamp();
  if (nested)
  {
    source.insert(source.find("connections {"), "editor { groupid 11 } ");
  }
  writeBinary(path, source);
  auto fixture = MapFixture{};
  auto& map = fixture.load(
    path,
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  auto* marker = &nativeNode(map, "9");
  auto* inner = dynamic_cast<GroupNode*>(&nativeNode(map, "11"));
  auto* outer = dynamic_cast<GroupNode*>(&nativeNode(map, "10"));
  REQUIRE(inner);
  REQUIRE(outer);
  selectNodes(map, {marker});
  REQUIRE(setEntityProperty(map, "targetname", "index_control"));
  CHECK(map.findNodes("index_control") == std::vector<Node*>{marker});
  map.undoCommand();
  REQUIRE(map.vmfScene()->serialize(map.worldNode()) == source);
  if (nested)
  {
    openGroup(map, *outer);
    openGroup(map, *inner);
  }
  auto connection = NotifierConnection{};
  auto detached = size_t{0};
  auto visits = size_t{0};
  auto notified = std::vector<Node*>{};
  connection += map.nodesWereAddedNotifier.connect([&](const std::vector<Node*>& roots) {
    const auto visit = [&](auto&& self, Node* node) -> void {
      if (node == marker)
      {
        ++visits;
      }
      for (auto* child : node->children())
      {
        self(self, child);
      }
    };
    notified.insert(notified.end(), roots.begin(), roots.end());
    for (auto* root : roots)
    {
      auto* top = root;
      while (top->parent())
      {
        top = top->parent();
      }
      if (top != &map.worldNode())
      {
        ++detached;
      }
      visit(visit, root);
    }
  });
  const auto checkIndex = [&](Node* expectedRoot) {
    CHECK(notified == std::vector<Node*>{expectedRoot});
    notified.clear();
    CHECK(map.findNodes("untouched_marker") == std::vector<Node*>{marker});
    CHECK(detached == 0);
    CHECK(visits == 1);
    visits = 0;
    detached = 0;
  };
  deselectAll(map);
  selectNodes(map, {marker});
  auto* created = groupSelectedNodes(map, "");
  REQUIRE(created);
  auto* destination = nested ? static_cast<Node*>(inner) : map.worldNode().defaultLayer();
  CHECK(created->parent() == destination);
  CHECK(created->children() == std::vector<Node*>{marker});
  checkIndex(created);
  map.undoCommand();
  checkIndex(marker);
  map.redoCommand();
  checkIndex(created);
  ungroupSelectedNodes(map);
  REQUIRE(marker->parent() == destination);
  checkIndex(marker);
  map.undoCommand();
  checkIndex(created);
  map.redoCommand();
  checkIndex(marker);
  if (removeInsideContainer)
  {
    map.undoCommand();
    checkIndex(created);
    REQUIRE(marker->parent() == created);
  }
  selectNodes(map, {marker});
  REQUIRE(removeSelectedNodes(map));
  // Raw Node* queries only: no cast/dereference of a possibly stale result.
  CHECK(map.findNodes("untouched_marker").empty());
  map.commandProcessor().clear();
  CHECK(map.findNodes("untouched_marker").empty());
}

TEST_CASE("VmfMap native group authoring command parked replay preflight", "[vmf]")
{
  const auto grouping = GENERATE(false, true);
  const auto state = GENERATE(
    std::string{"normal"},
    std::string{"hidden"},
    std::string{"link"},
    std::string{"locked"},
    std::string{"unlocked"});
  CAPTURE(grouping, state);
  auto env = fs::TestEnvironment{};
  const auto path = env.dir() / "parked groups.vmf";
  const auto source = nativeGroupedRamp();
  writeBinary(path, source);
  auto fixture = MapFixture{};
  auto& map = fixture.load(
    path,
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  auto* marker = &nativeNode(map, "9");
  selectNodes(map, {marker});
  REQUIRE(setEntityProperty(map, "targetname", "park_control"));
  CHECK(map.findNodes("park_control") == std::vector<Node*>{marker});
  map.undoCommand();
  REQUIRE(map.vmfScene()->serialize(map.worldNode()) == source);
  GroupNode* parked = nullptr;
  if (grouping)
  {
    parked = groupSelectedNodes(map, "");
    REQUIRE(parked);
    map.undoCommand();
  }
  else
  {
    parked = dynamic_cast<GroupNode*>(&nativeNode(map, "10"));
    REQUIRE(parked);
    deselectAll(map);
    selectNodes(map, {parked});
    ungroupSelectedNodes(map);
  }
  REQUIRE(parked->parent() == nullptr);
  REQUIRE(parked->children().empty());
  const auto id = map.vmfScene()->nativeId(*parked);
  const auto link = parked->linkId();
  if (state == "hidden")
  {
    parked->setVisibilityState(VisibilityState::Hidden);
  }
  if (state == "link")
  {
    parked->setLinkId("changed-parked-link");
  }
  if (state == "locked")
  {
    parked->setLockState(LockState::Locked);
  }
  if (state == "unlocked")
  {
    parked->setLockState(LockState::Unlocked);
  }
  const auto before = map.vmfScene()->serialize(map.worldNode());
  const auto positions = filePositions(map);
  const auto order = map.worldNode().defaultLayer()->children();
  const auto selected = map.selection().nodes;
  const auto count = map.modificationCount();
  if (grouping)
  {
    map.redoCommand();
  }
  else
  {
    map.undoCommand();
  }
  if (state == "normal" || state == "unlocked")
  {
    REQUIRE(parked->parent() == map.worldNode().defaultLayer());
    CHECK(map.vmfScene()->nativeId(*parked) == id);
    CHECK(parked->linkId() == link);
    CHECK(
      parked->children()
      == std::vector<Node*>{grouping ? marker : &nativeNode(map, "11")});
    CHECK(map.selection().nodes == std::vector<Node*>{parked});
    if (grouping)
    {
      map.undoCommand();
    }
    else
    {
      map.redoCommand();
    }
    CHECK(map.vmfScene()->serialize(map.worldNode()) == before);
    CHECK(map.selection().nodes == selected);
    CHECK(map.worldNode().defaultLayer()->children() == order);
  }
  else
  {
    // Failed replay may destroy command-owned parked nodes. Never use the
    // retained pointer after this point, except as a raw address comparison.
    CHECK(map.modificationCount() == count);
    CHECK(map.selection().nodes == selected);
    CHECK(map.worldNode().defaultLayer()->children() == order);
    CHECK(filePositions(map) == positions);
    CHECK_FALSE(map.canRedoCommand());
    // Safe old-runtime RED cleanup only via a node that is actually live.
    for (auto* child : map.worldNode().defaultLayer()->children())
    {
      if (child == parked)
      {
        child->setVisibilityState(VisibilityState::Inherited);
        child->setLockState(LockState::Inherited);
        dynamic_cast<GroupNode*>(child)->setLinkId(link);
      }
    }
    CHECK(map.vmfScene()->serialize(map.worldNode()) == before);
    deselectAll(map);
    selectNodes(map, {marker});
    auto* control = groupSelectedNodes(map, "");
    REQUIRE(control);
    CHECK(map.vmfScene()->nativeId(*control) == (grouping ? "13" : "12"));
  }
}

TEST_CASE("VmfMap native group authoring command opened context refusal", "[vmf]")
{
  const auto ancestor = GENERATE(false, true);
  auto env = fs::TestEnvironment{};
  const auto path = env.dir() / "opened groups.vmf";
  const auto source = nativeGroupedRamp();
  writeBinary(path, source);
  auto fixture = MapFixture{};
  auto& map = fixture.load(
    path,
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  auto* outer = dynamic_cast<GroupNode*>(&nativeNode(map, "10"));
  auto* inner = dynamic_cast<GroupNode*>(&nativeNode(map, "11"));
  REQUIRE(outer);
  REQUIRE(inner);
  selectNodes(map, {&nativeNode(map, "9")});
  REQUIRE(setEntityProperty(map, "targetname", "context_control"));
  map.undoCommand();
  REQUIRE(map.vmfScene()->serialize(map.worldNode()) == source);
  openGroup(map, *outer);
  openGroup(map, *inner);
  deselectAll(map);
  selectNodes(map, {ancestor ? outer : inner});
  const auto positions = filePositions(map);
  const auto selected = map.selection().nodes;
  const auto count = map.modificationCount();
  const auto undo = map.canUndoCommand();
  const auto redo = map.canRedoCommand();
  // Stop the old unsafe branch before detaching any current editing context.
  REQUIRE_FALSE(canUngroupSelectedNodes(map));
  ungroupSelectedNodes(map);
  CHECK(map.editorContext().currentGroup() == inner);
  CHECK(inner->parent() == outer);
  CHECK(outer->parent() == map.worldNode().defaultLayer());
  CHECK(filePositions(map) == positions);
  CHECK(map.selection().nodes == selected);
  CHECK(map.modificationCount() == count);
  CHECK(map.canUndoCommand() == undo);
  CHECK(map.canRedoCommand() == redo);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  REQUIRE(createBrush(map, nativeCubePoints()));
  auto* brush = map.selection().brushes.front();
  CHECK(brush->parent() == inner);
  CHECK(map.vmfScene()->nativeId(*brush) == "12");
  auto* group = groupSelectedNodes(map, "");
  REQUIRE(group);
  CHECK(group->parent() == inner);
  CHECK(map.vmfScene()->nativeId(*group) == "13");
  REQUIRE(canUngroupSelectedNodes(map));
  ungroupSelectedNodes(map);
  CHECK(brush->parent() == inner);
  CHECK(map.editorContext().currentGroup() == inner);
}
TEST_CASE("VmfMap native group authoring isolation independent plain brush", "[vmf]")
{
  const auto opaque = GENERATE(false, true);
  const auto operation = GENERATE(
    std::string{"group"},
    std::string{"transform"},
    std::string{"front"},
    std::string{"back"},
    std::string{"both"});
  CAPTURE(opaque, operation);
  auto source = nativeRamp(false);
  const auto foreignId = opaque ? std::string{"100"} : std::string{"10"};
  // Keep the shared attachment fixture's opaque input unchanged; ordinary raw
  // group recognition must not accept its unknown geometry-reference child.
  source.insert(
    source.find("solid {"),
    opaque ? "group { id 100 foreign { sides 3 } editor { color \"1 2 3\" } } "
           : "group { id 10 } ");
  source.insert(
    source.find("\"untouched_marker\"") + std::string{"\"untouched_marker\""}.size(),
    " editor { groupid " + foreignId + " groupid " + foreignId + " } ");
  source += "entity { id 3 classname info_target targetname independent_control }\r\n";
  auto env = fs::TestEnvironment{};
  const auto path = env.dir() / "independent brush isolation.vmf";
  writeBinary(path, source);
  const auto config =
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}};
  auto fixture = MapFixture{};
  auto& map = fixture.load(path, config);
  auto& point = nativeNode(map, "3");
  auto& foreign = nativeNode(map, "9");
  auto* brush = dynamic_cast<BrushNode*>(&nativeNode(map, "2"));
  REQUIRE(brush);
  CHECK(brush->parent() == map.worldNode().defaultLayer());
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  selectNodes(map, {&point});
  REQUIRE(setEntityProperty(map, "targetname", "control_acted"));
  auto propertyBytes = source;
  propertyBytes.replace(
    propertyBytes.find("independent_control"),
    std::string{"independent_control"}.size(),
    "\"control_acted\"");
  CHECK(map.vmfScene()->serialize(map.worldNode()) == propertyBytes);
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);

  const auto foreignBytes = [&](const std::string& bytes) {
    CHECK(nativeFragment(bytes, foreignId) == nativeFragment(source, foreignId));
    CHECK(nativeFragment(bytes, "9") == nativeFragment(source, "9"));
  };
  deselectAll(map);
  selectNodes(map, {&foreign});
  const auto positions = filePositions(map);
  const auto foreignSelection = map.selection().nodes;
  const auto count = map.modificationCount();
  const auto undo = map.canUndoCommand();
  const auto redo = map.canRedoCommand();
  CHECK_FALSE(canGroupSelectedNodes(map));
  CHECK_FALSE(groupSelectedNodes(map, ""));
  CHECK(filePositions(map) == positions);
  CHECK(map.selection().nodes == foreignSelection);
  CHECK(map.modificationCount() == count);
  CHECK(map.canUndoCommand() == undo);
  CHECK(map.canRedoCommand() == redo);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);

  deselectAll(map);
  selectNodes(map, {brush});
  const auto brushSelection = map.selection().nodes;
  auto* created = static_cast<GroupNode*>(nullptr);
  auto acted = false;
  if (operation == "group")
  {
    CHECK(canGroupSelectedNodes(map) == !opaque);
    created = groupSelectedNodes(map, "");
    acted = created != nullptr;
  }
  else if (operation == "transform")
  {
    acted = transformSelection(
      map, "Move independent brush", vm::translation_matrix(vm::vec3d{16, 0, 0}));
  }
  else
  {
    const auto plane =
      operation == "back"
        ? std::array<vm::vec3d, 3>{{{32, 0, 0}, {32, 64, 0}, {32, 0, 64}}}
        : std::array<vm::vec3d, 3>{{{32, 0, 0}, {32, 0, 64}, {32, 64, 0}}};
    acted = (operation == "both" ? clipBrushesBoth : clipBrushes)(map, {brush}, plane);
  }
  if (opaque)
  {
    CHECK_FALSE(acted);
    CHECK(filePositions(map) == positions);
    CHECK(map.selection().nodes == brushSelection);
    CHECK(map.modificationCount() == count);
    CHECK(map.canUndoCommand() == undo);
    CHECK(map.canRedoCommand() == redo);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  }
  else
  {
    // RED stops safely here; never dereference a refused GROUP result.
    REQUIRE(acted);
    CHECK(map.modificationCount() == count + 1);
    if (operation == "group")
    {
      REQUIRE(created);
      CHECK(map.vmfScene()->nativeId(*created) == "11");
      CHECK(brush->parent() == created);
      CHECK(created->children() == std::vector<Node*>{brush});
    }
    else if (operation == "transform")
    {
      CHECK(brush->brush().bounds().min.x() == 16);
      CHECK(brush->brush().bounds().max.x() == 80);
    }
    else if (operation == "back")
    {
      CHECK(brush->brush().bounds().min.x() == 32);
    }
    else
    {
      CHECK(brush->brush().bounds().max.x() == 32);
    }
    const auto bytes = map.vmfScene()->serialize(map.worldNode());
    CHECK(bytes != source);
    foreignBytes(bytes);
    const auto saved = env.dir() / "acted isolation.vmf";
    REQUIRE(map.saveAs(saved).is_success());
    auto reopenedFixture = MapFixture{};
    auto& reopened = reopenedFixture.load(saved, config);
    CHECK(reopened.vmfScene()->serialize(reopened.worldNode()) == bytes);
    auto* reopenedBrush = dynamic_cast<BrushNode*>(&nativeNode(reopened, "2"));
    REQUIRE(reopenedBrush);
    CHECK(reopenedBrush->brush().bounds() == brush->brush().bounds());
    if (operation == "group")
    {
      CHECK(reopenedBrush->parent() == &nativeNode(reopened, "11"));
      CHECK(dynamic_cast<GroupNode*>(reopenedBrush->parent()));
    }
    if (operation == "both")
    {
      auto* back = dynamic_cast<BrushNode*>(&nativeNode(reopened, "11"));
      REQUIRE(back);
      CHECK(back->parent() == reopenedBrush->parent());
      CHECK(back->brush().bounds().min.x() == 32);
    }
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
    CHECK(filePositions(map) == positions);
    CHECK(map.modificationCount() == count);
    CHECK(map.selection().nodes == brushSelection);
    map.redoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == bytes);
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  }
  // A legal next GROUP proves the rejected ambiguous closure consumed no ID.
  // BOTH intentionally retains its admitted sibling ID even after undo.
  if (opaque || operation != "group")
  {
    deselectAll(map);
    selectNodes(map, {opaque ? &point : static_cast<Node*>(brush)});
    auto* control = groupSelectedNodes(map, "");
    REQUIRE(control);
    CHECK(map.vmfScene()->nativeId(*control) == (opaque ? "101" : operation == "both" ? "12" : "11"));
    foreignBytes(map.vmfScene()->serialize(map.worldNode()));
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  }
  CHECK(readBinary(path) == source);
}

TEST_CASE(
  "VmfMap content collation captures only the first successful native scope", "[vmf]")
{
  auto env = fs::TestEnvironment{};
  const auto path = env.dir() / "native scope.vmf";
  const auto source = nativeRamp(false);
  writeBinary(path, source);
  auto fixture = MapFixture{};
  auto& map = fixture.load(path, {.mapFormat = MapFormat::SourceVMF});
  map.setIsCommandCollationEnabled(true); // MapFixture disables it for unrelated tests.
  REQUIRE(map.commandProcessor().isCollationEnabled());
  auto& node = ramp(map);
  auto contents = node.brush();
  for (auto& face : contents.faces())
  {
    face.setMaterialName("synthetic/scope");
  }
  // An initial failure must not bind the command to that abandoned scope.
  class InitiallyRefusedSwap : public SwapNodeContentsCommand
  {
    bool m_refuse = true;

  public:
    using SwapNodeContentsCommand::SwapNodeContentsCommand;
    bool doPerformDo(Map& currentMap) override
    {
      if (m_refuse)
      {
        m_refuse = false;
        return false;
      }
      return SwapNodeContentsCommand::doPerformDo(currentMap);
    }
  };
  auto retried = InitiallyRefusedSwap{"Scope control", {{&node, NodeContents{contents}}}};
  auto sameScope =
    SwapNodeContentsCommand{"Scope control", {{&node, NodeContents{contents}}}};
  auto laterScope =
    SwapNodeContentsCommand{"Scope control", {{&node, NodeContents{contents}}}};
  map.startTransaction("Rejected scope", TransactionScope::LongRunning);
  const auto rejectedId = map.commandProcessor().outerTransactionId();
  CHECK_FALSE(retried.performDo(map));
  map.cancelTransaction();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);

  map.startTransaction("Accepted scope", TransactionScope::LongRunning);
  const auto acceptedId = map.commandProcessor().outerTransactionId();
  REQUIRE(acceptedId != rejectedId);
  REQUIRE(retried.performDo(map));
  REQUIRE(retried.performUndo(map));
  REQUIRE(sameScope.performDo(map));
  REQUIRE(sameScope.performUndo(map));
  CHECK(retried.doCollateWith(sameScope)); // Retain within-stroke coalescing.
  map.cancelTransaction();

  map.startTransaction("Later scope", TransactionScope::LongRunning);
  REQUIRE(map.commandProcessor().outerTransactionId() != acceptedId);
  REQUIRE(retried.performDo(map)); // Redo must retain Accepted scope, not Later.
  REQUIRE(retried.performUndo(map));
  REQUIRE(laterScope.performDo(map));
  REQUIRE(laterScope.performUndo(map));
  CHECK_FALSE(retried.doCollateWith(laterScope));
  CHECK(retried.doCollateWith(sameScope));
  map.cancelTransaction();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
}

TEST_CASE("VmfMap scope collation restriction leaves legacy swaps unchanged", "[vmf]")
{
  auto fixture = MapFixture{};
  auto& map = fixture.create();
  REQUIRE_FALSE(map.vmfScene());
  map.setIsCommandCollationEnabled(true);
  REQUIRE(map.commandProcessor().isCollationEnabled());
  auto first = SwapNodeContentsCommand{"Legacy control", {}};
  auto second = SwapNodeContentsCommand{"Legacy control", {}};
  map.startTransaction("First legacy scope", TransactionScope::LongRunning);
  const auto firstId = map.commandProcessor().outerTransactionId();
  REQUIRE(first.performDo(map));
  REQUIRE(first.performUndo(map));
  map.cancelTransaction();
  map.startTransaction("Second legacy scope", TransactionScope::LongRunning);
  REQUIRE(map.commandProcessor().outerTransactionId() != firstId);
  REQUIRE(second.performDo(map));
  REQUIRE(second.performUndo(map));
  CHECK(first.doCollateWith(second));
  map.cancelTransaction();
}

} // namespace tb::mdl

namespace tb::mdl
{
namespace
{
BrushNode& creationBrush(Map& map)
{
  auto* layer = map.worldNode().defaultLayer();
  REQUIRE(layer->childCount() == 1u);
  auto* node = dynamic_cast<BrushNode*>(layer->children().front());
  REQUIRE(node);
  return *node;
}
} // namespace
TEST_CASE(
  "VmfMap Create displacement native powers directions exact history and save",
  "[vmf][terrain-create]")
{
  const auto power = GENERATE(size_t{2}, size_t{3}, size_t{4});
  const auto direction =
    GENERATE(size_t{0}, size_t{1}, size_t{2}, size_t{3}, size_t{4}, size_t{5});
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "original.vmf";
  const auto output = env.dir() / "created.vmf";
  const auto original = test::displacementCreationFixture();
  writeBinary(input, original);
  const auto config =
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}};
  auto fixture = MapFixture{};
  auto& map = fixture.load(input, config);
  auto& node = creationBrush(map);
  const auto handle = BrushFaceHandle{node, direction};
  const auto nativeSide = map.vmfScene()->registeredBrushFaceEntry(node, direction);
  REQUIRE(nativeSide);
  selectBrushFaces(map, {handle});
  const auto count = map.modificationCount();
  CAPTURE(
    map.isReadOnlyVmfPreview(),
    map.isCurrentDocumentStateObservable(),
    map.commandProcessor().isTransactionActive(),
    map.selection().nodes.size(),
    map.selection().brushFaces.size(),
    map.editorContext().visible(node, handle.face()),
    map.editorContext().editable(node, handle.face()));
  CHECK_NOTHROW(map.vmfScene()->validateDisplacementCreation(
    node, *nativeSide + 1, power, map.worldBounds()));
  REQUIRE(canCreateSourceDisplacement(map, power));
  REQUIRE(createSourceDisplacement(map, power));
  CHECK(map.modificationCount() == count + 1);
  REQUIRE(map.undoCommandName());
  CHECK(*map.undoCommandName() == "Create Displacement");
  const auto mesh = handle.face().sourceDisplacement();
  REQUIRE(mesh);
  const auto size = (size_t{1} << power) + 1;
  CHECK(mesh->size() == size);
  CHECK(mesh->positions().size() == size * size);
  CHECK(mesh->positions() == mesh->basePositions());
  CHECK(mesh->canEditDistances());
  CHECK(mesh->canPaintAlphas());
  CHECK(mesh->canPaintOffsets());
  for (size_t y = 0; y < size; ++y)
    for (size_t x = 0; x < size; ++x)
    {
      CHECK(mesh->distance(y, x) == 0);
      CHECK(mesh->alpha(y, x) == 0);
      CHECK(mesh->offset(y, x) == vm::vec3d{});
      CHECK(
        vm::is_zero(
          vm::dot(
            mesh->positions()[y * size + x] - handle.face().vertexPositions()[0],
            handle.face().normal()),
          0.000001));
    }
  const auto created = map.vmfScene()->serialize(map.worldNode());
  const auto document = VmfDocument::parse(created);
  auto disp = std::optional<VmfEntryId>{};
  for (size_t i = 0; i < document.entries().size(); ++i)
    if (document.decodedKey(i) == "dispinfo")
    {
      REQUIRE_FALSE(disp);
      disp = i;
    }
  REQUIRE(disp);
  for (const auto name :
       {"normals", "distances", "alphas", "offsets", "offset_normals", "triangle_tags"})
  {
    auto table = std::optional<VmfEntryId>{};
    for (const auto child : document.entries()[*disp].children)
      if (document.decodedKey(child) == name)
        table = child;
    REQUIRE(table);
    CHECK(
      document.entries()[*table].children.size()
      == (std::string{name} == "triangle_tags" ? size - 1 : size));
  }
  const auto block = document.serializeEntry(*disp);
  const auto expected = map.vmfScene()->document().serialize(
    {},
    std::vector<VmfStructuralEdit>{
      {VmfStructuralEdit::Type::Append, *nativeSide, block + "\n"}});
  CHECK(created == expected);
  for (size_t repeat = 0; repeat < 4; ++repeat)
  {
    CHECK_NOTHROW(map.vmfScene()->validateContents(
      node, NodeContents{node.brush()}, map.worldBounds()));
    CHECK(map.vmfScene()->serialize(map.worldNode()) == created);
    map.undoCommand();
    CHECK_FALSE(handle.face().sourceDisplacement());
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    map.redoCommand();
    CHECK(handle.face().sourceDisplacement() == mesh);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == created);
  }
  const auto center = mesh->positions()[size * size / 2];
  REQUIRE(paintSourceDisplacementDistances(map, center, 8, 4));
  const auto painted = map.vmfScene()->serialize(map.worldNode());
  CHECK(painted != created);
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == created);
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  map.redoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == created);
  map.redoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == painted);
  REQUIRE(setSourceDisplacementAlpha(map, size / 2, size / 2, 123));
  REQUIRE(setSourceDisplacementOffset(map, size / 2, size / 2, vm::vec3d{1, 2, 3}));
  REQUIRE(map.saveAs(output).is_success());
  CHECK(readBinary(input) == original);
  const auto saved = readBinary(output);
  CHECK(saved == map.vmfScene()->serialize(map.worldNode()));
  auto reopened = MapFixture{};
  auto& loaded = reopened.load(output, config);
  const auto loadedMesh =
    creationBrush(loaded).brush().face(direction).sourceDisplacement();
  REQUIRE(loadedMesh);
  CHECK(loadedMesh->positions() == handle.face().sourceDisplacement()->positions());
  CHECK(loadedMesh->alpha(size / 2, size / 2) == 123);
}

TEST_CASE(
  "VmfMap Create displacement fresh explicit admission and guarded session base",
  "[vmf][terrain-create]")
{
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "original.vmf";
  const auto original = test::displacementCreationFixture();
  writeBinary(input, original);
  auto fixture = MapFixture{};
  auto& map = fixture.load(
    input,
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  auto& node = creationBrush(map);
  const auto handle = BrushFaceHandle{node, 0};
  const auto count = map.modificationCount();
  CHECK_FALSE(createSourceDisplacement(map, 2));
  selectNodes(map, {&node});
  CHECK_FALSE(createSourceDisplacement(map, 2));
  deselectAll(map);
  selectBrushFaces(map, {handle, BrushFaceHandle{node, 1}});
  CHECK_FALSE(createSourceDisplacement(map, 2));
  deselectAll(map);
  selectBrushFaces(map, {handle});
  for (const auto power : {size_t{0}, size_t{1}, size_t{5}, size_t{6}, size_t{99}})
    CHECK_FALSE(createSourceDisplacement(map, power));
  map.startTransaction("busy create refusal", TransactionScope::LongRunning);
  CHECK_FALSE(createSourceDisplacement(map, 2));
  map.cancelTransaction();
  CHECK(map.modificationCount() == count);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  REQUIRE(createSourceDisplacement(map, 2));
  const auto created = map.vmfScene()->serialize(map.worldNode());
  CHECK_FALSE(createSourceDisplacement(map, 2));
  auto removed = node.brush();
  removed.face(0).setSourceDisplacement(std::nullopt);
  CHECK_THROWS(
    map.vmfScene()->validateContents(node, NodeContents{removed}, map.worldBounds()));
  auto foreign =
    std::unique_ptr<BrushNode>{static_cast<BrushNode*>(node.clone(map.worldBounds()))};
  CHECK_FALSE(map.vmfScene()->registeredBrushFaceEntry(*foreign, 0));
  CHECK_FALSE(map.vmfScene()->registeredBrushFaceEntry(node, 6));
  CHECK_THROWS(map.vmfScene()->validateContents(
    *foreign, NodeContents{foreign->brush()}, map.worldBounds()));
  deselectAll(map);
  selectNodes(map, {&node});
  REQUIRE(translateSelection(map, vm::vec3d{1, 0, 0}));
  const auto moved = map.vmfScene()->serialize(map.worldNode());
  CHECK(moved != created);
  duplicateSelectedNodes(map);
  CHECK(map.selection().nodes == std::vector<Node*>{&node});
  CHECK(map.vmfScene()->serialize(map.worldNode()) == moved);
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == created);
}
} // namespace tb::mdl

namespace tb::mdl
{
TEST_CASE(
  "VmfMap Create displacement failed first pre-swap notification refunds admission",
  "[vmf][terrain-create]")
{
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "failed-create.vmf";
  const auto drawn = GENERATE(false, true);
  const auto source = drawn ? std::string{"world { id 1 classname worldspawn }\n"}
                            : test::displacementCreationFixture();
  writeBinary(input, source);
  auto fixture = MapFixture{};
  auto& map = fixture.load(
    input,
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  if (drawn)
  {
    REQUIRE(createBrush(map, nativeCubePoints()));
    deselectAll(map);
  }
  const auto original = drawn ? map.vmfScene()->serialize(map.worldNode()) : source;
  auto& node = creationBrush(map);
  const auto side = node.brush().face(0).lineNumber();
  const auto retainedCreation = GENERATE(false, true);
  auto parked = std::string{};
  if (retainedCreation)
  {
    selectBrushFaces(map, {BrushFaceHandle{node, 0}});
    REQUIRE(createSourceDisplacement(map, 2));
    parked = map.vmfScene()->serialize(map.worldNode());
    map.undoCommand();
    REQUIRE(map.commandProcessor().canRedo());
    REQUIRE(map.vmfScene()->serialize(map.worldNode()) == original);
  }
  auto contents = std::vector<std::pair<Node*, NodeContents>>{};
  contents.emplace_back(&node, NodeContents{node.brush()});
  auto command = SwapNodeContentsCommand{
    "Create Displacement",
    std::move(contents),
    false,
    false,
    false,
    std::pair{side, size_t{4}}};
  {
    auto failure = map.nodesWillChangeNotifier.connect([](const auto&) {
      throw std::runtime_error{"owned pre-swap notification control"};
    });
    CHECK_THROWS(command.doPerformDo(map));
  }
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  CHECK_FALSE(node.brush().face(0).sourceDisplacement());
  if (retainedCreation)
  {
    // Failed first B must not erase/reuse A's parked native origin or charge.
    REQUIRE(map.commandProcessor().canRedo());
    map.redoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == parked);
    REQUIRE(node.brush().face(0).sourceDisplacement());
    CHECK(node.brush().face(0).sourceDisplacement()->power() == 2);
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  }
  REQUIRE(command.doPerformDo(map));
  CHECK(node.brush().face(0).sourceDisplacement()->power() == 4);
  REQUIRE(command.doPerformUndo(map));
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  CHECK(map.vmfScene()->document().source() == source);
  CHECK(readBinary(input) == source);
}

TEST_CASE(
  "VmfMap Create displacement refuses unknown root without native or history mutation",
  "[vmf][terrain-create]")
{
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "unknown-create.vmf";
  const auto original = test::displacementCreationFixture()
                        + "sourcebroom_public_control { note first note second }\r\n";
  writeBinary(input, original);
  auto fixture = MapFixture{};
  auto& map = fixture.load(
    input,
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  auto& node = creationBrush(map);
  selectBrushFaces(map, {BrushFaceHandle{node, 0}});
  const auto count = map.modificationCount();
  REQUIRE(map.commandProcessor().canUndo());
  const auto undoName = *map.commandProcessor().undoCommandName();
  const auto canRedo = map.commandProcessor().canRedo();
  for (const auto power : {size_t{2}, size_t{3}, size_t{4}})
  {
    CHECK_FALSE(canCreateSourceDisplacement(map, power));
    CHECK_FALSE(createSourceDisplacement(map, power));
    CHECK_FALSE(node.brush().face(0).sourceDisplacement());
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    CHECK(map.modificationCount() == count);
    REQUIRE(map.commandProcessor().canUndo());
    CHECK(*map.commandProcessor().undoCommandName() == undoName);
    CHECK(map.commandProcessor().canRedo() == canRedo);
  }
  CHECK(readBinary(input) == original);
}
} // namespace tb::mdl

namespace tb::mdl
{
TEST_CASE(
  "VmfMap Draw brush creates native displacement without reopening and exact history",
  "[vmf][terrain-create][drawn-create]")
{
  const auto power = GENERATE(size_t{2}, size_t{3}, size_t{4});
  const auto lockUv = GENERATE(false, true);
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "draw.vmf";
  const auto original = std::string{
    "world { id 1 classname worldspawn }\r\nviewsettings { note first note second }\r\n"};
  writeBinary(input, original);
  auto fixture = MapFixture{};
  auto& map = fixture.load(
    input,
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  map.editorContext().setAlignmentLock(lockUv);
  REQUIRE(createBrush(map, nativeCubePoints()));
  auto& node = creationBrush(map);
  const auto index = node.brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(index);
  const auto handle = BrushFaceHandle{node, *index};
  const auto binding = handle.face().lineNumber();
  CHECK_FALSE(map.vmfScene()->registeredBrushFaceEntry(node, *index));
  CHECK_FALSE(map.vmfScene()->hasUnchangedOriginalBrushBase(node));
  CHECK(map.vmfScene()->displacementCreationTargetBinding(node, *index) == binding);
  const auto drawn = map.vmfScene()->serialize(map.worldNode());
  // Undo Draw before issuing any independent selection commands. The parked
  // Add command owns node while it is absent from the live tree.
  REQUIRE(map.undoCommandName());
  REQUIRE(*map.undoCommandName() == "Create Brush");
  map.undoCommand();
  CHECK_FALSE(map.vmfScene()->displacementCreationTargetBinding(node, *index));
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  map.redoCommand();
  {
    auto transaction = Transaction{map, "Select drawn terrain face"};
    deselectAll(map);
    selectBrushFaces(map, {handle});
    REQUIRE(transaction.commit());
  }
  REQUIRE(canCreateSourceDisplacement(map, power));
  auto states = std::vector<std::string>{drawn};
  auto update = UpdateBrushFaceAttributes{};
  update.materialName = "tools/toolsnodraw";
  update.xOffset = SetValue{13.0f};
  update.yOffset = SetValue{-7.0f};
  REQUIRE(setBrushFaceAttributes(map, update));
  states.push_back(map.vmfScene()->serialize(map.worldNode()));
  REQUIRE(createSourceDisplacement(map, power));
  states.push_back(map.vmfScene()->serialize(map.worldNode()));
  const auto size = (size_t{1} << power) + 1;
  REQUIRE(setSourceDisplacementDistance(map, size / 2, size / 2, 5));
  states.push_back(map.vmfScene()->serialize(map.worldNode()));
  REQUIRE(setSourceDisplacementAlpha(map, size / 2, size / 2, 123));
  states.push_back(map.vmfScene()->serialize(map.worldNode()));
  REQUIRE(setSourceDisplacementOffset(map, size / 2, size / 2, {1, 2, 3}));
  states.push_back(map.vmfScene()->serialize(map.worldNode()));
  const auto originalDocument = VmfDocument::parse(original);
  for (const auto& state : states)
  {
    const auto emitted = VmfDocument::parse(state);
    auto solid = std::optional<VmfEntryId>{};
    for (size_t id = 0; id < emitted.entries().size(); ++id)
      if (emitted.decodedKey(id) == "solid")
      {
        REQUIRE_FALSE(solid);
        solid = id;
      }
    REQUIRE(solid);
    CHECK(
      state
      == originalDocument.serialize(
        {},
        std::vector<VmfStructuralEdit>{
          {VmfStructuralEdit::Type::Append,
           originalDocument.roots().front(),
           emitted.serializeEntry(*solid) + "\n\n"}}));
  }
  const auto document = VmfDocument::parse(states.back());
  auto objectIds = std::set<std::string>{};
  auto sideIds = std::set<std::string>{};
  auto meshes = size_t{0};
  for (size_t id = 0; id < document.entries().size(); ++id)
  {
    const auto name = document.decodedKey(id);
    if (name == "id")
    {
      const auto parent = document.entries()[id].parent;
      REQUIRE(parent);
      auto& ids = document.decodedKey(*parent) == "side" ? sideIds : objectIds;
      REQUIRE(
        ids.insert(std::string{document.tokenContents(*document.entries()[id].value)})
          .second);
    }
    if (name == "dispinfo")
      ++meshes;
    if (
      name == "normals" || name == "distances" || name == "alphas" || name == "offsets"
      || name == "offset_normals" || name == "triangle_tags")
      CHECK(
        document.entries()[id].children.size()
        == (name == "triangle_tags" ? size - 1 : size));
  }
  CHECK(meshes == 1);
  CHECK(sideIds.size() == 6);
  const auto mesh = handle.face().sourceDisplacement();
  REQUIRE(mesh);
  CHECK_THROWS(mesh->editsFrom(*mesh)); // Private row IDs cannot edit the owner document.
  auto reopened = VmfScene::read(states.back(), map.worldBounds());
  const auto* loaded =
    dynamic_cast<const BrushNode*>(reopened.world().defaultLayer()->children().front());
  REQUIRE(loaded);
  const auto loadedIndex = loaded->brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(loadedIndex);
  const auto loadedMesh = loaded->brush().face(*loadedIndex).sourceDisplacement();
  REQUIRE(loadedMesh);
  CHECK(loadedMesh->positions() == handle.face().sourceDisplacement()->positions());
  CHECK(loadedMesh->alpha(size / 2, size / 2) == 123);
  CHECK(loadedMesh->offset(size / 2, size / 2) == vm::vec3d{1, 2, 3});
  for (size_t repeat = 0; repeat < 3; ++repeat)
  {
    CHECK(map.vmfScene()->serialize(map.worldNode()) == states.back());
    CHECK_NOTHROW(map.vmfScene()->validateContents(
      node, NodeContents{node.brush()}, map.worldBounds()));
  }
  for (size_t i = states.size() - 1; i > 0; --i)
  {
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == states[i - 1]);
  }
  REQUIRE(map.undoCommandName());
  REQUIRE(*map.undoCommandName() == "Select drawn terrain face");
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == drawn);
  REQUIRE(map.selection().brushes == std::vector<BrushNode*>{&node});
  REQUIRE(map.undoCommandName());
  REQUIRE(*map.undoCommandName() == "Create Brush");
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  map.redoCommand(); // Draw.
  CHECK(map.vmfScene()->serialize(map.worldNode()) == drawn);
  map.redoCommand(); // Explicit selection transaction, no native byte change.
  CHECK(map.vmfScene()->serialize(map.worldNode()) == drawn);
  REQUIRE(map.selection().brushFaces == std::vector<BrushFaceHandle>{handle});
  for (size_t i = 1; i < states.size(); ++i)
  {
    map.redoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == states[i]);
  }
  CHECK(map.vmfScene()->document().source() == original);
  CHECK(readBinary(input) == original);
}
} // namespace tb::mdl

namespace tb::mdl
{
TEST_CASE(
  "VmfMap drawn snapshots detach bound materials across Create history and catalogue "
  "retirement",
  "[vmf][terrain-create][drawn-create]")
{
  const auto createTerrain = GENERATE(false, true);
  const auto retireWhileRemoved = GENERATE(false, true);
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "bound-draw.vmf";
  const auto original = std::string{"world { id 1 classname worldspawn }\n"};
  writeBinary(input, original);
  auto fixture = std::make_unique<MapFixture>();
  auto& map = fixture->load(
    input,
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  const auto publish = [&] {
    auto materials = std::vector<gl::Material>{};
    materials.emplace_back(
      "synthetic/drawn_lifetime", gl::createTextureResource(gl::Texture{16, 16}));
    auto collections = std::vector<gl::MaterialCollection>{};
    collections.emplace_back(std::move(materials));
    map.materialManager().setMaterialCollections(std::move(collections));
  };
  publish();
  map.setCurrentMaterialName("synthetic/drawn_lifetime");
  auto* material = map.materialManager().material(map.currentMaterialName());
  REQUIRE(material);
  REQUIRE(material->usageCount() == 0);
  REQUIRE(createBrush(map, nativeCubePoints()));
  auto& node = creationBrush(map);
  REQUIRE(node.brush().faceCount() == 6);
  for (const auto& face : node.brush().faces())
    REQUIRE(face.material() == material);
  // Add already bound all six faces when registerDrawnBrush captured its hull.
  // The retained baseline must contribute no additional asset usages.
  CHECK(material->usageCount() == 6);
  const auto drawn = map.vmfScene()->serialize(map.worldNode());
  map.undoCommand(); // Draw owns the absent node, with no bound asset references.
  CHECK(material->usageCount() == 0);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  map.redoCommand();
  CHECK(material->usageCount() == 6);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == drawn);
  if (createTerrain)
  {
    {
      auto transaction = Transaction{map, "Select bound terrain face"};
      deselectAll(map);
      selectBrushFaces(map, {BrushFaceHandle{node, 0}});
      REQUIRE(transaction.commit());
    }
    REQUIRE(createSourceDisplacement(map, 2));
    CHECK(material->usageCount() == 6);
    const auto created = map.vmfScene()->serialize(map.worldNode());
    map.undoCommand(); // Create; the registered origin remains parked.
    CHECK(material->usageCount() == 6);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == drawn);
    map.redoCommand();
    CHECK(material->usageCount() == 6);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == created);
  }
  const auto beforeRemoval = map.vmfScene()->serialize(map.worldNode());
  REQUIRE(removeNodes(map, {&node}));
  CHECK(material->usageCount() == 0);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  map.undoCommand(); // Remove; neither the retained hull nor parked contents bind.
  CHECK(material->usageCount() == 6);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == beforeRemoval);
  if (retireWhileRemoved)
  {
    map.redoCommand(); // Remove owns node throughout catalogue retirement.
    CHECK(material->usageCount() == 0);
  }
  // Exercise public live-face cache bindings around catalogue replacement.
  // The original world has only this brush; a removed brush is history-owned.
  const auto bindLiveMaterial = [&](gl::Material* asset) {
    if (node.parent())
      for (size_t i = 0; i < node.brush().faceCount(); ++i)
        node.setFaceMaterial(i, asset);
  };
  // Explicitly check before freeing the asset; never inspect a retired pointer.
  bindLiveMaterial(nullptr);
  CHECK(material->usageCount() == 0);
  map.materialManager().clear();
  material = nullptr;
  publish();
  auto* replacement = map.materialManager().material("synthetic/drawn_lifetime");
  REQUIRE(replacement);
  bindLiveMaterial(replacement);
  CHECK(replacement->usageCount() == (retireWhileRemoved ? 0 : 6));
  if (retireWhileRemoved)
  {
    map.undoCommand(); // Rebind the history-owned brush to the new catalogue.
    CHECK(replacement->usageCount() == 6);
  }
  CHECK(map.vmfScene()->serialize(map.worldNode()) == beforeRemoval);
  bindLiveMaterial(nullptr);
  CHECK(replacement->usageCount() == 0);
  map.materialManager().clear();
  // Destroy scene and real Draw/Create history after both catalogues are gone.
  fixture.reset();
  CHECK(readBinary(input) == original);
}

TEST_CASE(
  "VmfMap drawn Create preserves unrelated legacy entity properties by append only",
  "[vmf][terrain-create][drawn-create]")
{
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "unrelated-reference.vmf";
  // info_target.sides is not an overlay/instance geometry-reference schema.
  // No existing side is changed or renumbered by appending a fresh drawn solid.
  const auto original = std::string{
    "world { id 1 classname worldspawn }\r\n"
    "entity { id 40 classname info_target sides 99 note first note second }\r\n"};
  writeBinary(input, original);
  auto fixture = MapFixture{};
  auto& map = fixture.load(
    input,
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  REQUIRE(createBrush(map, nativeCubePoints()));
  REQUIRE(map.selection().brushes.size() == 1);
  auto& node = *map.selection().brushes.front();
  deselectAll(map);
  selectBrushFaces(map, {BrushFaceHandle{node, 0}});
  const auto drawn = map.vmfScene()->serialize(map.worldNode());
  REQUIRE(createSourceDisplacement(map, 2));
  const auto created = map.vmfScene()->serialize(map.worldNode());
  const auto source = VmfDocument::parse(original);
  for (const auto& state : {drawn, created})
  {
    const auto emitted = VmfDocument::parse(state);
    auto solid = std::optional<VmfEntryId>{};
    for (size_t id = 0; id < emitted.entries().size(); ++id)
      if (emitted.decodedKey(id) == "solid")
      {
        REQUIRE_FALSE(solid);
        solid = id;
      }
    REQUIRE(solid);
    CHECK(
      state
      == source.serialize(
        {},
        std::vector<VmfStructuralEdit>{
          {VmfStructuralEdit::Type::Append,
           source.roots().front(),
           emitted.serializeEntry(*solid) + "\n\n"}}));
  }
  map.undoCommand(); // Create only.
  CHECK(map.vmfScene()->serialize(map.worldNode()) == drawn);
  map.redoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == created);
  CHECK(map.vmfScene()->document().source() == original);
  CHECK(readBinary(input) == original);
}

TEST_CASE(
  "VmfMap drawn Create refuses generic copy topology ownership and borrowed origins",
  "[vmf][terrain-create][drawn-create]")
{
  const auto kind = GENERATE(
    std::string{"generic"},
    std::string{"copy"},
    std::string{"move"},
    std::string{"scale"},
    std::string{"vertex"},
    std::string{"clip"},
    std::string{"csg"},
    std::string{"group"},
    std::string{"entity"},
    std::string{"opaque"},
    std::string{"reference"});
  CAPTURE(kind);
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "guard.vmf";
  auto original = std::string{"world { id 1 classname worldspawn }\n"};
  if (kind == "opaque")
    original += "future { note first note second }\n";
  if (kind == "reference")
    // The production geometry guard recognizes overlay/instance schema, not
    // arbitrary property names on unrelated info_target entities.
    original += "entity { id 40 classname info_overlay sides 1 }\n";
  writeBinary(input, original);
  auto fixture = MapFixture{};
  auto& map = fixture.load(
    input,
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  REQUIRE(createBrush(map, nativeCubePoints()));
  REQUIRE(map.selection().brushes.size() == 1);
  auto* node = map.selection().brushes.front();
  const auto drawn = map.vmfScene()->serialize(map.worldNode());
  if (kind == "generic")
  {
    auto plain = node->brush();
    for (auto& face : plain.faces())
      face.setFilePosition(0, 0);
    auto* fresh = new BrushNode{std::move(plain)};
    REQUIRE_FALSE(addNodes(map, {{map.worldNode().defaultLayer(), {fresh}}}).empty());
    node = fresh;
  }
  else if (kind == "copy")
  {
    duplicateSelectedNodes(map);
    REQUIRE(map.selection().brushes.size() == 1);
    REQUIRE(map.selection().brushes.front() != node);
    node = map.selection().brushes.front();
  }
  else if (kind == "move")
    REQUIRE(translateSelection(map, {1, 0, 0}));
  else if (kind == "scale")
    REQUIRE(scaleSelection(map, {0, 0, 0}, {1.125, 1, 1}));
  else if (kind == "vertex")
    REQUIRE(addVertex(map, {0, 0, 64}));
  else if (kind == "clip")
    REQUIRE(clipBrushes(map, {node}, {{{0, -32, -32}, {0, 32, -32}, {0, -32, 32}}}));
  else if (kind == "csg")
  {
    REQUIRE(csgHollow(map));
    REQUIRE_FALSE(map.selection().brushes.empty());
    node = map.selection().brushes.front();
  }
  else if (kind == "group")
    REQUIRE(groupSelectedNodes(map, "draw guard"));
  else if (kind == "entity")
    REQUIRE(createBrushEntity(map, EntityDefinition{.name = "func_detail"}));
  {
    auto transaction = Transaction{map, "Select hostile terrain face"};
    deselectAll(map);
    // Vertex insertion can remove the upward plane. Any surviving face must
    // still refuse; do not accidentally require the pre-edit topology here.
    selectBrushFaces(map, {BrushFaceHandle{*node, 0}});
    REQUIRE(transaction.commit());
  }
  CHECK_FALSE(map.vmfScene()->registeredDrawnDisplacementGroundBinding(*node, 0));
  CHECK_FALSE(map.vmfScene()->knownDrawnFlatGroundBinding(*node, 0));
  const auto before = map.vmfScene()->serialize(map.worldNode());
  const auto count = map.modificationCount();
  REQUIRE(map.undoCommandName());
  const auto undo = *map.undoCommandName();
  for (const auto power : {size_t{2}, size_t{3}, size_t{4}})
  {
    CHECK_FALSE(canCreateSourceDisplacement(map, power));
    CHECK_FALSE(createSourceDisplacement(map, power));
    CHECK(map.vmfScene()->serialize(map.worldNode()) == before);
    CHECK(map.modificationCount() == count);
    REQUIRE(map.undoCommandName());
    CHECK(*map.undoCommandName() == undo);
  }
  if (kind == "move" || kind == "scale" || kind == "vertex" || kind == "clip")
  {
    REQUIRE(map.undoCommandName());
    REQUIRE(*map.undoCommandName() == "Select hostile terrain face");
    map.undoCommand(); // Explicit selection, not geometry.
    CHECK(map.vmfScene()->serialize(map.worldNode()) == before);
    map.undoCommand(); // Exactly the one hostile geometry operation.
    CHECK(map.vmfScene()->serialize(map.worldNode()) == drawn);
    deselectAll(map);
    selectBrushFaces(map, {BrushFaceHandle{*node, 0}});
    CHECK(canCreateSourceDisplacement(map, 2));
    CHECK(
      map.vmfScene()->knownDrawnFlatGroundBinding(*node, 0)
      == node->brush().face(0).lineNumber());
  }
  CHECK(map.vmfScene()->document().source() == original);
}
} // namespace tb::mdl

namespace tb::mdl
{
TEST_CASE(
  "VmfMap drawn private terrain origin cannot cross owners or be silently omitted",
  "[vmf][terrain-create][drawn-create]")
{
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "own.vmf";
  writeBinary(input, "world { id 1 classname worldspawn }\n");
  auto fixture = MapFixture{};
  auto& map = fixture.load(
    input,
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  REQUIRE(createBrush(map, nativeCubePoints()));
  auto* first = &creationBrush(map);
  deselectAll(map);
  selectBrushFaces(map, {BrushFaceHandle{*first, 0}});
  REQUIRE(createSourceDisplacement(map, 2));
  const auto mesh = first->brush().face(0).sourceDisplacement();
  REQUIRE(mesh);
  REQUIRE(createBrush(map, nativeCubePoints()));
  REQUIRE(map.selection().brushes.size() == 1);
  auto* second = map.selection().brushes.front();
  REQUIRE(first != second);
  const auto before = map.vmfScene()->serialize(map.worldNode());
  const auto plain = second->brush();
  auto borrowed = plain;
  borrowed.face(0).setSourceDisplacement(*mesh);
  CHECK_THROWS(
    map.vmfScene()->validateContents(*second, NodeContents{borrowed}, map.worldBounds()));
  second->setBrush(borrowed); // Hostile unmanaged state, never an authoring path.
  CHECK_FALSE(map.vmfScene()->knownDrawnFlatGroundBinding(*second, 0));
  CHECK_THROWS(map.vmfScene()->serialize(map.worldNode()));
  second->setBrush(plain);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == before);
  auto foreign =
    std::unique_ptr<BrushNode>{static_cast<BrushNode*>(second->clone(map.worldBounds()))};
  CHECK_FALSE(map.vmfScene()->displacementCreationTargetBinding(*foreign, 0));
  CHECK_FALSE(map.vmfScene()->knownDrawnFlatGroundBinding(*foreign, 0));
  auto aliased = plain;
  aliased.face(0).setFilePosition(aliased.face(1).lineNumber(), 0);
  second->setBrush(aliased);
  CHECK_FALSE(map.vmfScene()->displacementCreationTargetBinding(*second, 0));
  CHECK_FALSE(map.vmfScene()->knownDrawnFlatGroundBinding(*second, 0));
  second->setBrush(plain);
  deselectAll(map);
  selectBrushFaces(map, {BrushFaceHandle{*second, 0}});
  CHECK(canCreateSourceDisplacement(map, 2));
}
} // namespace tb::mdl

namespace tb::mdl
{
TEST_CASE(
  "VmfMap drawn Create retained native sample budget is bounded atomic and idempotent",
  "[vmf][terrain-create][drawn-create]")
{
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "budget.vmf";
  const auto source = test::displacementBrushFixture(6);
  writeBinary(input, source);
  auto fixture = MapFixture{};
  auto& map = fixture.load(
    input,
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  auto* loaded =
    dynamic_cast<BrushNode*>(map.worldNode().defaultLayer()->children().front());
  REQUIRE(loaded);
  auto parked = std::vector<std::unique_ptr<BrushNode>>{};
  auto roots = std::vector<Node*>{};
  // The loaded power-6 terrain plus 247 retained native copies leave 776 samples.
  for (size_t i = 0; i < 247; ++i)
  {
    parked.emplace_back(static_cast<BrushNode*>(loaded->clone(map.worldBounds())));
    roots.push_back(parked.back().get());
  }
  REQUIRE_NOTHROW(map.vmfScene()->registerAdditions(roots, true));
  REQUIRE(createBrush(map, nativeCubePoints()));
  REQUIRE(map.selection().brushes.size() == 1);
  auto& node = *map.selection().brushes.front();
  deselectAll(map);
  selectBrushFaces(map, {BrushFaceHandle{node, 0}});
  const auto drawn = map.vmfScene()->serialize(map.worldNode());
  const auto createAndPark = [&](const size_t power) {
    REQUIRE(createSourceDisplacement(map, power));
    const auto saved = map.vmfScene()->serialize(map.worldNode());
    for (size_t i = 0; i < 3; ++i)
    {
      REQUIRE(node.brush().face(0).sourceDisplacement());
      CHECK(node.brush().face(0).sourceDisplacement()->canEditDistances());
      CHECK(
        map.vmfScene()->registeredDrawnDisplacementGroundBinding(node, 0)
        == node.brush().face(0).lineNumber());
      CHECK(
        map.vmfScene()->registeredTranslatedCreatedDisplacementGroundBinding(node, 0)
        == node.brush().face(0).lineNumber());
      CHECK_NOTHROW(map.vmfScene()->validateContents(
        node, NodeContents{node.brush()}, map.worldBounds()));
      CHECK(map.vmfScene()->serialize(map.worldNode()) == saved);
    }
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == drawn);
  };
  createAndPark(4); // 487 remain.
  createAndPark(4); // 198 remain.
  const auto count = map.modificationCount();
  const auto undo = map.undoCommandName();
  for (size_t i = 0; i < 3; ++i)
  {
    CHECK_FALSE(canCreateSourceDisplacement(map, 4));
    CHECK_FALSE(createSourceDisplacement(map, 4));
    CHECK(map.modificationCount() == count);
    CHECK(map.undoCommandName() == undo);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == drawn);
  }
  createAndPark(3); // 117 remain.
  createAndPark(3); // 36 remain.
  createAndPark(2); // 11 remain.
  CHECK_FALSE(canCreateSourceDisplacement(map, 2));
  CHECK_FALSE(createSourceDisplacement(map, 2));
  CHECK(map.vmfScene()->serialize(map.worldNode()) == drawn);
  CHECK(map.vmfScene()->document().source() == source);
  CHECK(readBinary(input) == source);
}
} // namespace tb::mdl

namespace tb::mdl
{
TEST_CASE(
  "VmfMap drawn Ground exact base composition and complete mesh history",
  "[vmf][ground][drawn-create]")
{
  const auto power = GENERATE(size_t{2}, size_t{3}, size_t{4});
  const auto lockUv = GENERATE(false, true);
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "dg.vmf";
  const auto original = std::string{"world { id 1 classname worldspawn }\n"};
  std::filesystem::create_directories(input.parent_path());
  writeBinary(input, original);
  REQUIRE(readBinary(input) == original);
  auto fixture = MapFixture{};
  auto& map = fixture.load(
    input,
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  map.setIsCommandCollationEnabled(false);
  map.editorContext().setAlignmentLock(lockUv);
  auto rectangle = nativeCubePoints();
  for (auto& point : rectangle)
    point[0] *= 1.5;
  REQUIRE(createBrush(map, rectangle));
  auto& node = creationBrush(map);
  const auto top = node.brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(top);
  const auto binding = node.brush().face(*top).lineNumber();
  const auto ray = vm::ray3d{{0, 0, 256}, {0, 0, -1}};
  const auto bounds = vm::bbox3d{8};
  const auto drawnFlat = sourcePropGroundSupport(map, ray, bounds);
  REQUIRE(drawnFlat);
  CHECK(drawnFlat->surface == SourcePropGroundSurface::Flat);
  CHECK_FALSE(drawnFlat->displacement);
  CHECK(drawnFlat->nativeSideBinding == binding);
  CHECK(drawnFlat->position == vm::vec3d{0, 0, 40});
  CHECK(map.vmfScene()->knownDrawnFlatGroundBinding(node, *top) == binding);
  CHECK_FALSE(map.vmfScene()->registeredDrawnDisplacementGroundBinding(node, *top));
  const auto drawn = map.vmfScene()->serialize(map.worldNode());
  {
    auto transaction = Transaction{map, "Select Draw Ground face"};
    deselectAll(map);
    selectBrushFaces(map, {BrushFaceHandle{node, *top}});
    REQUIRE(transaction.commit());
  }
  REQUIRE(createSourceDisplacement(map, power));
  const auto created = map.vmfScene()->serialize(map.worldNode());
  const auto flat = sourcePropGroundSupport(map, ray, bounds);
  REQUIRE(flat);
  CHECK(flat->nativeSideBinding == binding);
  CHECK(flat->position == vm::vec3d{0, 0, 40});
  CHECK_FALSE(map.vmfScene()->registeredBrushFaceEntry(node, *top));
  CHECK(map.vmfScene()->registeredDrawnDisplacementGroundBinding(node, *top) == binding);
  const auto size = (size_t{1} << power) + 1;
  REQUIRE(flat->displacement);
  CHECK(flat->displacement->positions().size() == size * size);
  for (const auto& position : flat->displacement->positions())
  {
    CHECK(position.z() == 32);
    const auto column = (position.x() + 48) / (96.0 / double(size - 1));
    const auto row = (position.y() + 32) / (64.0 / double(size - 1));
    CHECK(column == std::floor(column));
    CHECK(row == std::floor(row));
    CHECK(column >= 0);
    CHECK(column < double(size));
    CHECK(row >= 0);
    CHECK(row < double(size));
  }
  REQUIRE(setSourceDisplacementDistance(map, size / 2, size / 2, 16.125));
  const auto peak = sourcePropGroundSupport(map, ray, bounds);
  REQUIRE(peak);
  // The central actual lattice vertex is inside the enclosing footprint and is
  // the global maximum of every affine triangle, independently of the solver.
  CHECK(std::abs(peak->position.z() - 56.125) < 1e-10);
  REQUIRE(setSourceDisplacementOffset(map, size / 2, size / 2, {0, 0, 0.375}));
  const auto offset = sourcePropGroundSupport(map, ray, bounds);
  REQUIRE(offset);
  CHECK(std::abs(offset->position.z() - 56.5) < 1e-10);
  REQUIRE(setSourceDisplacementDistance(map, 0, 0, 1.25));
  const auto outside = sourcePropGroundSupport(map, ray, bounds);
  REQUIRE(outside);
  CHECK(outside->position == offset->position);
  CHECK(*outside != *offset);
  REQUIRE(setSourceDisplacementAlpha(map, 0, 0, 123));
  const auto alpha = sourcePropGroundSupport(map, ray, bounds);
  REQUIRE(alpha);
  CHECK(alpha->position == outside->position);
  CHECK(*alpha != *outside);
  const auto painted = map.vmfScene()->serialize(map.worldNode());
  const auto count = map.modificationCount();
  const auto undo = map.undoCommandName();
  for (size_t repeat = 0; repeat < 3; ++repeat)
  {
    CHECK(sourcePropGroundSupport(map, ray, bounds) == alpha);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == painted);
    CHECK(map.modificationCount() == count);
    CHECK(map.undoCommandName() == undo);
  }
  map.undoCommand(); // Alpha.
  CHECK(sourcePropGroundSupport(map, ray, bounds) == outside);
  map.undoCommand(); // Off-ray distance.
  CHECK(sourcePropGroundSupport(map, ray, bounds) == offset);
  map.undoCommand(); // Offset Z.
  CHECK(sourcePropGroundSupport(map, ray, bounds) == peak);
  map.undoCommand(); // Peak.
  CHECK(sourcePropGroundSupport(map, ray, bounds) == flat);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == created);
  map.undoCommand(); // Create: exact captured Draw flat support returns.
  CHECK(sourcePropGroundSupport(map, ray, bounds) == drawnFlat);
  CHECK_FALSE(map.vmfScene()->registeredDrawnDisplacementGroundBinding(node, *top));
  REQUIRE(map.undoCommandName());
  REQUIRE(*map.undoCommandName() == "Select Draw Ground face");
  map.undoCommand(); // Inspection selection.
  REQUIRE(map.undoCommandName());
  REQUIRE(*map.undoCommandName() == "Create Brush");
  map.undoCommand(); // Actual Draw; parked node is observed, never selected.
  CHECK_FALSE(map.vmfScene()->knownDrawnFlatGroundBinding(node, *top));
  CHECK_FALSE(map.vmfScene()->registeredDrawnDisplacementGroundBinding(node, *top));
  CHECK_FALSE(sourcePropGroundSupport(map, ray, bounds));
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  map.redoCommand(); // Draw.
  CHECK(map.vmfScene()->serialize(map.worldNode()) == drawn);
  CHECK(sourcePropGroundSupport(map, ray, bounds) == drawnFlat);
  map.redoCommand(); // Selection.
  map.redoCommand(); // Create.
  CHECK(sourcePropGroundSupport(map, ray, bounds) == flat);
  map.redoCommand(); // Peak.
  map.redoCommand(); // Offset Z.
  map.redoCommand(); // Off-ray distance.
  map.redoCommand(); // Alpha.
  CHECK(sourcePropGroundSupport(map, ray, bounds) == alpha);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == painted);
  CHECK(readBinary(input) == original);
}

TEST_CASE(
  "VmfMap drawn Ground all target faces retain binding not document identity",
  "[vmf][ground][drawn-create]")
{
  const auto power = GENERATE(size_t{2}, size_t{3}, size_t{4});
  const auto normal = GENERATE(
    vm::vec3d{1, 0, 0},
    vm::vec3d{-1, 0, 0},
    vm::vec3d{0, 1, 0},
    vm::vec3d{0, -1, 0},
    vm::vec3d{0, 0, 1},
    vm::vec3d{0, 0, -1});
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "df.vmf";
  std::filesystem::create_directories(input.parent_path());
  writeBinary(input, "world { id 1 classname worldspawn }\n");
  REQUIRE(readBinary(input) == "world { id 1 classname worldspawn }\n");
  auto fixture = MapFixture{};
  auto& map = fixture.load(
    input,
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  REQUIRE(createBrush(map, nativeCubePoints()));
  auto& node = creationBrush(map);
  const auto face = node.brush().findFace(normal);
  REQUIRE(face);
  {
    auto transaction = Transaction{map, "Select Draw Ground target"};
    deselectAll(map);
    selectBrushFaces(map, {BrushFaceHandle{node, *face}});
    REQUIRE(transaction.commit());
  }
  CHECK(
    map.vmfScene()->knownDrawnFlatGroundBinding(node, *face)
    == node.brush().face(*face).lineNumber());
  const auto drawnFlat =
    sourcePropGroundSupport(map, vm::ray3d{256.0 * normal, -normal}, vm::bbox3d{8});
  CHECK(bool(drawnFlat) == (normal == vm::vec3d{0, 0, 1}));
  if (drawnFlat)
  {
    CHECK(drawnFlat->surface == SourcePropGroundSurface::Flat);
    CHECK_FALSE(drawnFlat->displacement);
  }
  REQUIRE(createSourceDisplacement(map, power));
  CHECK_FALSE(map.vmfScene()->knownDrawnFlatGroundBinding(node, *face));
  CHECK(
    map.vmfScene()->registeredDrawnDisplacementGroundBinding(node, *face)
    == node.brush().face(*face).lineNumber());
  const auto support =
    sourcePropGroundSupport(map, vm::ray3d{256.0 * normal, -normal}, vm::bbox3d{8});
  CHECK(bool(support) == (normal == vm::vec3d{0, 0, 1}));
}
} // namespace tb::mdl

namespace tb::mdl
{
TEST_CASE(
  "VmfMap drawn Ground observer refuses hostile live identity frame and provenance",
  "[vmf][ground][drawn-create]")
{
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "dh.vmf";
  std::filesystem::create_directories(input.parent_path());
  writeBinary(input, "world { id 1 classname worldspawn }\n");
  REQUIRE(readBinary(input) == "world { id 1 classname worldspawn }\n");
  auto fixture = MapFixture{};
  auto& map = fixture.load(
    input,
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  map.setIsCommandCollationEnabled(false);
  REQUIRE(createBrush(map, nativeCubePoints()));
  auto& node = creationBrush(map);
  const auto top = node.brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(top);
  {
    auto transaction = Transaction{map, "Select hostile Ground base"};
    deselectAll(map);
    selectBrushFaces(map, {BrushFaceHandle{node, *top}});
    REQUIRE(transaction.commit());
  }
  REQUIRE(createSourceDisplacement(map, 2));
  const auto baseline = node.brush();
  const auto binding = baseline.face(*top).lineNumber();
  const auto ray = vm::ray3d{{0, 0, 256}, {0, 0, -1}};
  const auto proof = sourcePropGroundSupport(map, ray, vm::bbox3d{8});
  REQUIRE(proof);
  const auto bytes = map.vmfScene()->serialize(map.worldNode());
  SECTION("material and Valve UV remain allowed")
  {
    auto update = UpdateBrushFaceAttributes{};
    update.materialName = "tools/toolsnodraw";
    update.xOffset = SetValue{13.0f};
    update.yOffset = SetValue{-7.0f};
    REQUIRE(setBrushFaceAttributes(map, update));
    CHECK(sourcePropGroundSupport(map, ray, vm::bbox3d{8}) == proof);
    CHECK_NOTHROW(map.vmfScene()->serialize(map.worldNode()));
  }
  SECTION("proper rigid native save is not exact Draw Ground permission")
  {
    const auto rotation = GENERATE(false, true);
    {
      auto transaction = Transaction{map, "Select Ground transform"};
      deselectAll(map);
      selectNodes(map, {&node});
      REQUIRE(transaction.commit());
    }
    if (rotation)
      REQUIRE(rotateSelection(map, {0, 0, 0}, {0, 0, 1}, vm::to_radians(90.0)));
    else
      REQUIRE(translateSelection(map, {0, 0, 8}));
    CHECK_NOTHROW(map.vmfScene()->serialize(map.worldNode()));
    const auto currentTop = node.brush().findFace(vm::vec3d{0, 0, 1});
    REQUIRE(currentTop);
    CHECK_FALSE(
      map.vmfScene()->registeredDrawnDisplacementGroundBinding(node, *currentTop));
    const auto moved = sourcePropGroundSupport(map, ray, vm::bbox3d{8});
    if (rotation)
    {
      CHECK_FALSE(map.vmfScene()->registeredTranslatedCreatedDisplacementGroundBinding(
        node, *currentTop));
      CHECK(map.vmfScene()->registeredWorldZCreatedDisplacementGroundBinding(
        node, *currentTop) == binding);
      if (source_prop_ground_math::compiledForAuditedPlatform())
      {
        REQUIRE(moved);
        CHECK(moved->position == vm::vec3d{0, 0, 40});
      }
      else
        CHECK_FALSE(moved);
    }
    else
    {
      CHECK(
        map.vmfScene()->registeredTranslatedCreatedDisplacementGroundBinding(
          node, *currentTop)
        == binding);
      REQUIRE(moved);
      CHECK(moved->position == vm::vec3d{0, 0, 48});
      CHECK(*moved != *proof);
    }
    map.undoCommand();
    CHECK(sourcePropGroundSupport(map, ray, vm::bbox3d{8}) == proof);
    REQUIRE(map.undoCommandName());
    REQUIRE(*map.undoCommandName() == "Select Ground transform");
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == bytes);
  }
  SECTION("typed scale including near unit refuses without laundering frame")
  {
    const auto factor = GENERATE(1.125, 1.0000000000001);
    auto hostile = baseline;
    const auto mesh = *hostile.face(*top).sourceDisplacement();
    // Match the existing unmanaged Scene adversary: ordinary mesh-aware
    // transform can already refuse sub-tolerance scale before Ground sees it.
    hostile.face(*top).setSourceDisplacement(std::nullopt);
    const auto transform = vm::scaling_matrix(vm::vec3d{factor, factor, factor});
    REQUIRE(hostile.transform(map.worldBounds(), transform, true).is_success());
    const auto scaledTop = hostile.findFace(vm::vec3d{0, 0, 1});
    REQUIRE(scaledTop);
    REQUIRE(hostile.face(*scaledTop).lineNumber() == binding);
    hostile.face(*scaledTop).setSourceDisplacement(mesh.uniformlyScaled(transform));
    node.setBrush(
      std::move(hostile)); // Unmanaged hostile state, never an authoring path.
    CHECK_FALSE(
      map.vmfScene()->registeredDrawnDisplacementGroundBinding(node, *scaledTop));
    CHECK_FALSE(map.vmfScene()->registeredTranslatedCreatedDisplacementGroundBinding(
      node, *scaledTop));
    CHECK_FALSE(sourcePropGroundSupport(map, ray, vm::bbox3d{8}));
    node.setBrush(baseline);
    CHECK(sourcePropGroundSupport(map, ray, vm::bbox3d{8}) == proof);
  }
  SECTION("full sibling hull not just picked face is authoritative")
  {
    const auto side = baseline.findFace(vm::vec3d{1, 0, 0});
    REQUIRE(side);
    auto hostile = baseline;
    REQUIRE(hostile.moveBoundary(map.worldBounds(), *side, {1, 0, 0}, true).is_success());
    node.setBrush(std::move(hostile));
    CHECK_FALSE(map.vmfScene()->registeredDrawnDisplacementGroundBinding(node, *top));
    CHECK_FALSE(
      map.vmfScene()->registeredTranslatedCreatedDisplacementGroundBinding(node, *top));
    CHECK_FALSE(sourcePropGroundSupport(map, ray, vm::bbox3d{8}));
    node.setBrush(baseline);
    CHECK(sourcePropGroundSupport(map, ray, vm::bbox3d{8}) == proof);
  }
  SECTION("alias and changed side native binding refuse")
  {
    const auto alias = GENERATE(false, true);
    auto hostile = baseline;
    const auto sibling = (*top + 1) % hostile.faceCount();
    hostile.face(sibling).setFilePosition(alias ? binding : size_t{999999}, 0);
    node.setBrush(std::move(hostile));
    CHECK_FALSE(map.vmfScene()->registeredDrawnDisplacementGroundBinding(node, *top));
    CHECK_FALSE(
      map.vmfScene()->registeredTranslatedCreatedDisplacementGroundBinding(node, *top));
    node.setBrush(baseline);
    CHECK(sourcePropGroundSupport(map, ray, vm::bbox3d{8}) == proof);
  }
  SECTION("detached clone generic Add and foreign mesh never borrow authority")
  {
    auto clone =
      std::unique_ptr<BrushNode>{static_cast<BrushNode*>(node.clone(map.worldBounds()))};
    CHECK_FALSE(map.vmfScene()->registeredDrawnDisplacementGroundBinding(*clone, *top));
    CHECK_FALSE(
      map.vmfScene()->registeredTranslatedCreatedDisplacementGroundBinding(*clone, *top));
    auto foreign = VmfScene::read(test::displacementBrushFixture(), map.worldBounds());
    const auto* owner =
      dynamic_cast<const BrushNode*>(foreign.world().defaultLayer()->children().front());
    REQUIRE(owner);
    const auto foreignFace = owner->brush().findFace(vm::vec3d{0, 0, 1});
    REQUIRE(foreignFace);
    auto hostile = baseline;
    hostile.face(*top).setSourceDisplacement(
      *owner->brush().face(*foreignFace).sourceDisplacement());
    node.setBrush(std::move(hostile));
    CHECK_FALSE(map.vmfScene()->registeredDrawnDisplacementGroundBinding(node, *top));
    CHECK_FALSE(
      map.vmfScene()->registeredTranslatedCreatedDisplacementGroundBinding(node, *top));
    node.setBrush(baseline);
    auto plain = baseline;
    for (auto& face : plain.faces())
    {
      face.setFilePosition(0, 0);
      face.setSourceDisplacement(std::nullopt);
    }
    auto* added = new BrushNode{std::move(plain)};
    REQUIRE_FALSE(addNodes(map, {{map.worldNode().defaultLayer(), {added}}}).empty());
    CHECK_FALSE(map.vmfScene()->registeredDrawnDisplacementGroundBinding(*added, *top));
    CHECK_FALSE(
      map.vmfScene()->registeredTranslatedCreatedDisplacementGroundBinding(*added, *top));
    CHECK_FALSE(map.vmfScene()->knownDrawnFlatGroundBinding(*added, *top));
    CHECK_FALSE(map.vmfScene()->registeredTranslatedOriginalDisplacementGroundBinding(
      *added, *top));
    // The nearer generic generated-flat solid is not a fallback support.
    {
      auto transaction = Transaction{map, "Select obstruction"};
      deselectAll(map);
      selectNodes(map, {added});
      REQUIRE(transaction.commit());
    }
    REQUIRE(translateSelection(map, {0, 0, 64}));
    CHECK_FALSE(sourcePropGroundSupport(map, ray, vm::bbox3d{8}));
  }
  SECTION("a sibling mesh refuses but restored mesh-free Draw retains flat support")
  {
    const auto siblingMesh = GENERATE(false, true);
    auto hostile = baseline;
    if (siblingMesh)
      hostile.face((*top + 1) % hostile.faceCount())
        .setSourceDisplacement(*baseline.face(*top).sourceDisplacement());
    else
      hostile.face(*top).setSourceDisplacement(std::nullopt);
    node.setBrush(std::move(hostile));
    CHECK_FALSE(map.vmfScene()->registeredDrawnDisplacementGroundBinding(node, *top));
    CHECK_FALSE(
      map.vmfScene()->registeredTranslatedCreatedDisplacementGroundBinding(node, *top));
    if (siblingMesh)
    {
      CHECK_FALSE(map.vmfScene()->knownDrawnFlatGroundBinding(node, *top));
      CHECK_FALSE(sourcePropGroundSupport(map, ray, vm::bbox3d{8}));
    }
    else
    {
      const auto flat = sourcePropGroundSupport(map, ray, vm::bbox3d{8});
      REQUIRE(flat);
      CHECK(flat->surface == SourcePropGroundSurface::Flat);
      CHECK_FALSE(flat->displacement);
      CHECK(flat->nativeSideBinding == node.brush().face(*top).lineNumber());
      CHECK(flat->position == vm::vec3d{0, 0, 40});
    }
    node.setBrush(baseline);
    CHECK(sourcePropGroundSupport(map, ray, vm::bbox3d{8}) == proof);
  }
  SECTION("private-created duplication refuses without new member authority")
  {
    {
      auto transaction = Transaction{map, "Select copied terrain"};
      deselectAll(map);
      selectNodes(map, {&node});
      REQUIRE(transaction.commit());
    }
    const auto count = map.modificationCount();
    const auto undo = map.undoCommandName();
    duplicateSelectedNodes(map); // Existing native policy refuses private-created copies.
    CHECK(map.selection().brushes == std::vector<BrushNode*>{&node});
    CHECK(map.modificationCount() == count);
    CHECK(map.undoCommandName() == undo);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == bytes);
    CHECK(
      map.vmfScene()->registeredDrawnDisplacementGroundBinding(node, *top) == binding);
  }
  SECTION("substituted native solid binding cannot reuse retained Draw address")
  {
    const auto solidBinding = node.lineNumber();
    node.setFilePosition(size_t{999999}, 0);
    CHECK_FALSE(map.vmfScene()->registeredDrawnDisplacementGroundBinding(node, *top));
    CHECK_FALSE(
      map.vmfScene()->registeredTranslatedCreatedDisplacementGroundBinding(node, *top));
    node.setFilePosition(solidBinding, 0);
    CHECK(sourcePropGroundSupport(map, ray, vm::bbox3d{8}) == proof);
  }
  SECTION("hidden lock and absent live member refuse Ground")
  {
    hideNodes(map, {&node});
    CHECK(
      map.vmfScene()->registeredTranslatedCreatedDisplacementGroundBinding(node, *top)
      == binding);
    CHECK_FALSE(sourcePropGroundSupport(map, ray, vm::bbox3d{8}));
    map.undoCommand();
    lockNodes(map, {&node});
    CHECK(
      map.vmfScene()->registeredTranslatedCreatedDisplacementGroundBinding(node, *top)
      == binding);
    CHECK_FALSE(sourcePropGroundSupport(map, ray, vm::bbox3d{8}));
    map.undoCommand();
    REQUIRE(removeNodes(map, {&node}));
    CHECK_FALSE(map.vmfScene()->registeredDrawnDisplacementGroundBinding(node, *top));
    CHECK_FALSE(
      map.vmfScene()->registeredTranslatedCreatedDisplacementGroundBinding(node, *top));
    CHECK_FALSE(sourcePropGroundSupport(map, ray, vm::bbox3d{8}));
    map.undoCommand();
    CHECK(sourcePropGroundSupport(map, ray, vm::bbox3d{8}) == proof);
  }
}
} // namespace tb::mdl

namespace tb::mdl
{
TEST_CASE(
  "VmfMap registered translated Create Ground both origins exact public history",
  "[vmf][ground][translated-create]")
{
  const auto drawn = GENERATE(false, true);
  const auto power = GENERATE(size_t{2}, size_t{3}, size_t{4});
  const auto lockUv = GENERATE(false, true);
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "tg.vmf";
  const auto source = drawn ? std::string{"world { id 1 classname worldspawn }\n"}
                            : test::displacementCreationFixture();
  std::filesystem::create_directories(input.parent_path());
  writeBinary(input, source);
  REQUIRE(readBinary(input) == source);
  auto fixture = MapFixture{};
  auto& map = fixture.load(
    input,
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  map.setIsCommandCollationEnabled(false);
  map.editorContext().setAlignmentLock(lockUv);
  if (drawn)
  {
    auto points = nativeCubePoints();
    for (auto& point : points)
      point = point + vm::vec3d{32, 32, 32};
    REQUIRE(createBrush(map, points));
  }
  auto& node = creationBrush(map);
  const auto top = node.brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(top);
  const auto binding = node.brush().face(*top).lineNumber();
  const auto originalEntry = map.vmfScene()->registeredBrushFaceEntry(node, *top);
  const auto baseBytes = map.vmfScene()->serialize(map.worldNode());
  const auto bounds = vm::bbox3d{{-4, -6, -8}, {12, 10, 16}};
  const auto ray = vm::ray3d{{32, 32, 256}, {0, 0, -1}};
  {
    auto transaction = Transaction{map, "Select translated Create face"};
    deselectAll(map);
    selectBrushFaces(map, {BrushFaceHandle{node, *top}});
    REQUIRE(transaction.commit());
  }
  REQUIRE(createSourceDisplacement(map, power));
  const auto flat = sourcePropGroundSupport(map, ray, bounds);
  REQUIRE(flat);
  auto update = UpdateBrushFaceAttributes{};
  update.materialName = "tools/toolsnodraw";
  update.xOffset = SetValue{13.0f};
  update.yOffset = SetValue{-7.0f};
  REQUIRE(setBrushFaceAttributes(map, update));
  CHECK(sourcePropGroundSupport(map, ray, bounds) == flat);
  const auto size = (size_t{1} << power) + 1;
  REQUIRE(setSourceDisplacementDistance(map, size / 2, size / 2, 16.125));
  const auto peak = sourcePropGroundSupport(map, ray, bounds);
  REQUIRE(peak);
  CHECK(std::abs(peak->position.z() - 88.125) < 1e-10);
  {
    auto transaction = Transaction{map, "Select translated Create owner"};
    deselectAll(map);
    selectNodes(map, {&node});
    REQUIRE(transaction.commit());
  }
  auto proofs = std::vector<SourcePropGroundSupport>{*peak};
  auto bytes = std::vector<std::string>{map.vmfScene()->serialize(map.worldNode())};
  auto total = vm::vec3d{0, 0, 0};
  for (const auto delta :
       {vm::vec3d{16, -8, 7.125},
        vm::vec3d{-4.5, 2.25, -3.5},
        vm::vec3d{0.5, -0.25, 0.375},
        vm::vec3d{1, -1, 0}})
  {
    REQUIRE(translateSelection(map, delta));
    total = total + delta;
    const auto currentTop = node.brush().findFace(vm::vec3d{0, 0, 1});
    REQUIRE(currentTop);
    CHECK(
      map.vmfScene()->registeredTranslatedCreatedDisplacementGroundBinding(
        node, *currentTop)
      == binding);
    CHECK_FALSE(
      map.vmfScene()->registeredDrawnDisplacementGroundBinding(node, *currentTop));
    CHECK(map.vmfScene()->registeredBrushFaceEntry(node, *currentTop) == originalEntry);
    CHECK_FALSE(map.vmfScene()->registeredTranslatedOriginalDisplacementGroundBinding(
      node, *currentTop));
    CHECK_FALSE(map.vmfScene()->hasUnchangedOriginalBrushBase(node));
    // Independently inspect actual native geometry before querying Ground.
    const auto& mesh = *node.brush().face(*currentTop).sourceDisplacement();
    auto nativePeak = -std::numeric_limits<double>::infinity();
    for (const auto& position : mesh.positions())
      nativePeak = std::max(nativePeak, position.z());
    CHECK(nativePeak == 80.125 + total.z());
    const auto movedRay = vm::ray3d{ray.origin + total, ray.direction};
    const auto current = sourcePropGroundSupport(map, movedRay, bounds);
    REQUIRE(current);
    CHECK(current->position.x() == 28 + total.x());
    CHECK(current->position.y() == 30 + total.y());
    CHECK(std::abs(current->position.z() - (88.125 + total.z())) < 1e-10);
    CHECK_FALSE(sourcePropGroundSupport(map, movedRay, vm::bbox3d{4096}));
    CHECK(*current != proofs.back());
    proofs.push_back(*current);
    bytes.push_back(map.vmfScene()->serialize(map.worldNode()));
    const auto count = map.modificationCount();
    const auto undo = map.undoCommandName();
    for (size_t repeat = 0; repeat < 3; ++repeat)
    {
      CHECK(sourcePropGroundSupport(map, movedRay, bounds) == current);
      CHECK(map.vmfScene()->serialize(map.worldNode()) == bytes.back());
      CHECK(map.modificationCount() == count);
      CHECK(map.undoCommandName() == undo);
    }
  }
  const auto movedRay = vm::ray3d{ray.origin + total, ray.direction};
  {
    auto transaction = Transaction{map, "Inspect moved Create paint"};
    deselectAll(map);
    selectBrushFaces(map, {BrushFaceHandle{node, *top}});
    REQUIRE(transaction.commit());
  }
  REQUIRE(setSourceDisplacementDistance(map, 0, 0, 1.25));
  const auto outside = sourcePropGroundSupport(map, movedRay, bounds);
  REQUIRE(outside);
  CHECK(outside->position == proofs.back().position);
  CHECK(*outside != proofs.back());
  REQUIRE(setSourceDisplacementAlpha(map, 0, 0, 123));
  const auto alpha = sourcePropGroundSupport(map, movedRay, bounds);
  REQUIRE(alpha);
  CHECK(alpha->position == outside->position);
  CHECK(*alpha != *outside);
  map.undoCommand(); // Alpha.
  CHECK(sourcePropGroundSupport(map, movedRay, bounds) == outside);
  map.undoCommand(); // Off-footprint paint.
  CHECK(sourcePropGroundSupport(map, movedRay, bounds) == proofs.back());
  REQUIRE(map.undoCommandName());
  REQUIRE(*map.undoCommandName() == "Inspect moved Create paint");
  map.undoCommand(); // Inspection selection, before any geometry undo.
  for (size_t i = proofs.size() - 1; i > 0; --i)
  {
    map.undoCommand(); // Exactly one translation.
    const auto& expected = proofs[i - 1];
    CHECK(
      sourcePropGroundSupport(
        map, vm::ray3d{expected.rayOrigin, expected.rayDirection}, bounds)
      == expected);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == bytes[i - 1]);
  }
  for (size_t i = 1; i < proofs.size(); ++i)
  {
    map.redoCommand();
    const auto& expected = proofs[i];
    CHECK(
      sourcePropGroundSupport(
        map, vm::ray3d{expected.rayOrigin, expected.rayDirection}, bounds)
      == expected);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == bytes[i]);
  }
  for (size_t i = 1; i < proofs.size(); ++i)
    map.undoCommand();
  REQUIRE(map.undoCommandName());
  REQUIRE(*map.undoCommandName() == "Select translated Create owner");
  map.undoCommand();
  map.undoCommand(); // Peak paint.
  CHECK(sourcePropGroundSupport(map, ray, bounds) == flat);
  map.undoCommand(); // Material/UV.
  map.undoCommand(); // Create.
  CHECK_FALSE(
    map.vmfScene()->registeredTranslatedCreatedDisplacementGroundBinding(node, *top));
  REQUIRE(map.undoCommandName());
  REQUIRE(*map.undoCommandName() == "Select translated Create face");
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == baseBytes);
  if (drawn)
  {
    map.undoCommand(); // Draw parks this exact owner.
    CHECK_FALSE(
      map.vmfScene()->registeredTranslatedCreatedDisplacementGroundBinding(node, *top));
    CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
    map.redoCommand();
  }
  map.redoCommand(); // Face selection.
  map.redoCommand(); // Create restores the same registration/private origin.
  CHECK(sourcePropGroundSupport(map, ray, bounds) == flat);
  CHECK(readBinary(input) == source);
}
} // namespace tb::mdl

namespace tb::mdl
{
TEST_CASE(
  "VmfMap translated loaded terrain never gains private Create Ground permission",
  "[vmf][ground][translated-create]")
{
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "tl.vmf";
  const auto source = test::displacementBrushFixture();
  std::filesystem::create_directories(input.parent_path());
  writeBinary(input, source);
  REQUIRE(readBinary(input) == source);
  auto fixture = MapFixture{};
  auto& map = fixture.load(
    input,
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  map.setIsCommandCollationEnabled(false);
  auto& node = creationBrush(map);
  const auto top = node.brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(top);
  CHECK_FALSE(
    map.vmfScene()->registeredTranslatedCreatedDisplacementGroundBinding(node, *top));
  const auto ray = vm::ray3d{{32, 32, 256}, {0, 0, -1}};
  const auto before = sourcePropGroundSupport(map, ray, vm::bbox3d{8});
  REQUIRE(before);
  {
    auto transaction = Transaction{map, "Select loaded Ground move"};
    selectNodes(map, {&node});
    REQUIRE(transaction.commit());
  }
  REQUIRE(translateSelection(map, {16, -8, 7.125}));
  CHECK_FALSE(
    map.vmfScene()->registeredTranslatedCreatedDisplacementGroundBinding(node, *top));
  CHECK(
    map.vmfScene()->registeredTranslatedOriginalDisplacementGroundBinding(node, *top)
    == node.brush().face(*top).lineNumber());
  const auto moved =
    sourcePropGroundSupport(map, vm::ray3d{{48, 24, 256}, {0, 0, -1}}, vm::bbox3d{8});
  REQUIRE(moved);
  CHECK(moved->position == vm::vec3d{48, 24, 79.125});
  map.undoCommand();
  CHECK(sourcePropGroundSupport(map, ray, vm::bbox3d{8}) == before);
  CHECK(readBinary(input) == source);
}
} // namespace tb::mdl

namespace tb::mdl
{
TEST_CASE(
  "VmfMap XY translated Create invalidates fixed-ray plateau Ground proof",
  "[vmf][ground][translated-create][fixed-ray]")
{
  const auto drawn = GENERATE(false, true);
  const auto power = GENERATE(size_t{2}, size_t{3}, size_t{4});
  const auto lockUv = GENERATE(false, true);
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "fx.vmf";
  const auto source = drawn ? std::string{"world { id 1 classname worldspawn }\n"}
                            : test::displacementCreationFixture();
  std::filesystem::create_directories(input.parent_path());
  writeBinary(input, source);
  REQUIRE(readBinary(input) == source);
  auto fixture = MapFixture{};
  auto& map = fixture.load(
    input,
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  map.setIsCommandCollationEnabled(false);
  map.editorContext().setAlignmentLock(lockUv);
  if (drawn)
  {
    auto points = nativeCubePoints();
    for (auto& point : points)
      point = point + vm::vec3d{32, 32, 32};
    REQUIRE(createBrush(map, points));
  }
  auto& node = creationBrush(map);
  const auto top = node.brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(top);
  const auto binding = node.brush().face(*top).lineNumber();
  {
    auto transaction = Transaction{map, "Select fixed-ray Create face"};
    deselectAll(map);
    selectBrushFaces(map, {BrushFaceHandle{node, *top}});
    REQUIRE(transaction.commit());
  }
  REQUIRE(createSourceDisplacement(map, power));
  {
    auto transaction = Transaction{map, "Select fixed-ray Create owner"};
    deselectAll(map);
    selectNodes(map, {&node});
    REQUIRE(transaction.commit());
  }
  const auto ray = vm::ray3d{{32, 32, 256}, {0, 0, -1}};
  const auto bounds = vm::bbox3d{8};
  // Flat private creation is an exact native plateau, independent of the solver.
  for (const auto& position : node.brush().face(*top).sourceDisplacement()->positions())
    REQUIRE(position.z() == 64);
  const auto before = sourcePropGroundSupport(map, ray, bounds);
  REQUIRE(before);
  CHECK(before->distance == 192);
  CHECK(before->position == vm::vec3d{32, 32, 72});
  const auto beforeBytes = map.vmfScene()->serialize(map.worldNode());
  REQUIRE(translateSelection(map, {1, -1, 0}));
  const auto currentTop = node.brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(currentTop);
  CHECK(
    map.vmfScene()->registeredTranslatedCreatedDisplacementGroundBinding(
      node, *currentTop)
    == binding);
  for (const auto& position :
       node.brush().face(*currentTop).sourceDisplacement()->positions())
    REQUIRE(position.z() == 64);
  const auto moved = sourcePropGroundSupport(map, ray, bounds);
  REQUIRE(moved);
  CHECK(moved->rayOrigin == before->rayOrigin);
  CHECK(moved->rayDirection == before->rayDirection);
  CHECK(moved->distance == before->distance);
  const auto beforeHit = ray.origin + ray.direction * before->distance;
  const auto movedHit = ray.origin + ray.direction * moved->distance;
  CHECK(movedHit == beforeHit);
  CHECK(moved->position == before->position);
  CHECK(moved->displacement != before->displacement);
  CHECK(*moved != *before);
  const auto movedBytes = map.vmfScene()->serialize(map.worldNode());
  CHECK(movedBytes != beforeBytes);
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == beforeBytes);
  CHECK(sourcePropGroundSupport(map, ray, bounds) == before);
  map.redoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == movedBytes);
  CHECK(sourcePropGroundSupport(map, ray, bounds) == moved);
  CHECK(readBinary(input) == source);
}
} // namespace tb::mdl

namespace tb::mdl
{
TEST_CASE(
  "VmfMap known Draw flat exact captured hull and fractional native height",
  "[vmf][ground][drawn-flat]")
{
  const auto lockUv = GENERATE(false, true);
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "kf.vmf";
  const auto source = std::string{"world { id 1 classname worldspawn }\n"};
  std::filesystem::create_directories(input.parent_path());
  writeBinary(input, source);
  REQUIRE(readBinary(input) == source);
  auto fixture = MapFixture{};
  auto& map = fixture.load(
    input,
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  map.setIsCommandCollationEnabled(false);
  map.editorContext().setAlignmentLock(lockUv);
  auto points = nativeCubePoints();
  for (auto& point : points)
    point = point + vm::vec3d{32, 32, 32.125};
  REQUIRE(createBrush(map, points));
  auto& node = creationBrush(map);
  const auto top = node.brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(top);
  const auto binding = node.brush().face(*top).lineNumber();
  const auto base = node.brush();
  const auto ray = vm::ray3d{{32, 32, 256}, {0, 0, -1}};
  const auto bounds = vm::bbox3d{{-4, -6, -8}, {12, 10, 16}};
  const auto proof = sourcePropGroundSupport(map, ray, bounds);
  REQUIRE(proof);
  CHECK(proof->surface == SourcePropGroundSurface::Flat);
  CHECK_FALSE(proof->displacement);
  CHECK(proof->nativeSideBinding == binding);
  CHECK(proof->position == vm::vec3d{28, 30, 72.125});
  CHECK_FALSE(map.vmfScene()->registeredBrushFaceEntry(node, *top));
  SECTION("queries and material Valve UV preserve IDs bytes and history")
  {
    {
      auto transaction = Transaction{map, "Select known flat material"};
      deselectAll(map);
      selectBrushFaces(map, {BrushFaceHandle{node, *top}});
      REQUIRE(transaction.commit());
    }
    auto update = UpdateBrushFaceAttributes{};
    update.materialName = "tools/toolsnodraw";
    update.xOffset = SetValue{13.0f};
    update.yOffset = SetValue{-7.0f};
    REQUIRE(setBrushFaceAttributes(map, update));
    const auto bytes = map.vmfScene()->serialize(map.worldNode());
    const auto count = map.modificationCount();
    const auto undo = map.undoCommandName();
    for (size_t repeat = 0; repeat < 4; ++repeat)
    {
      CHECK(map.vmfScene()->knownDrawnFlatGroundBinding(node, *top) == binding);
      CHECK(sourcePropGroundSupport(map, ray, bounds) == proof);
      CHECK(map.vmfScene()->serialize(map.worldNode()) == bytes);
      CHECK(map.modificationCount() == count);
      CHECK(map.undoCommandName() == undo);
    }
  }
  SECTION("whole hull changes revoke even with unchanged selected plane")
  {
    auto changed = base;
    REQUIRE(
      changed
        .transform(map.worldBounds(), vm::scaling_matrix(vm::vec3d{0.5, 1, 1}), false)
        .is_success());
    const auto changedTop = changed.findFace(vm::vec3d{0, 0, 1});
    REQUIRE(changedTop);
    CHECK(changed.face(*changedTop).boundary() == base.face(*top).boundary());
    node.setBrush(changed);
    CHECK_FALSE(map.vmfScene()->knownDrawnFlatGroundBinding(node, *changedTop));
    CHECK_FALSE(sourcePropGroundSupport(map, ray, bounds));
    node.setBrush(base);
    CHECK(sourcePropGroundSupport(map, ray, bounds) == proof);
  }
  SECTION("translation rotation and scale cannot borrow the captured identity hull")
  {
    const auto frame = GENERATE(
      vm::translation_matrix(vm::vec3d{1, -1, 0}),
      vm::rotation_matrix(vm::vec3d{0, 0, 1}, 0.00000001),
      vm::scaling_matrix(vm::vec3d{1.00000001, 1.00000001, 1.00000001}));
    auto changed = base;
    REQUIRE(changed.transform(map.worldBounds(), frame, lockUv).is_success());
    node.setBrush(changed);
    CHECK_FALSE(map.vmfScene()->knownDrawnFlatGroundBinding(node, *top));
    CHECK_FALSE(sourcePropGroundSupport(map, ray, bounds));
    node.setBrush(base);
    CHECK(sourcePropGroundSupport(map, ray, bounds) == proof);
  }
  SECTION("any sibling mesh refuses even when target has no mesh")
  {
    auto foreign = VmfScene::read(test::displacementBrushFixture(), map.worldBounds());
    const auto& other =
      *dynamic_cast<const BrushNode*>(foreign.world().defaultLayer()->children().front());
    const auto foreignTop = other.brush().findFace(vm::vec3d{0, 0, 1});
    REQUIRE(foreignTop);
    auto changed = base;
    const auto bottom = changed.findFace(vm::vec3d{0, 0, -1});
    REQUIRE(bottom);
    changed.face(*bottom).setSourceDisplacement(
      *other.brush().face(*foreignTop).sourceDisplacement());
    node.setBrush(changed);
    CHECK_FALSE(map.vmfScene()->knownDrawnFlatGroundBinding(node, *top));
    CHECK_FALSE(sourcePropGroundSupport(map, ray, bounds));
    node.setBrush(base);
    CHECK(sourcePropGroundSupport(map, ray, bounds) == proof);
  }
  SECTION("private created sibling cannot turn a flat target into known Draw flat")
  {
    const auto bottom = node.brush().findFace(vm::vec3d{0, 0, -1});
    REQUIRE(bottom);
    {
      auto transaction = Transaction{map, "Select private sibling"};
      deselectAll(map);
      selectBrushFaces(map, {BrushFaceHandle{node, *bottom}});
      REQUIRE(transaction.commit());
    }
    REQUIRE(createSourceDisplacement(map, 2));
    CHECK_FALSE(node.brush().face(*top).sourceDisplacement());
    CHECK_FALSE(map.vmfScene()->knownDrawnFlatGroundBinding(node, *top));
    CHECK_FALSE(sourcePropGroundSupport(map, ray, bounds));
    map.undoCommand(); // Only Create, not inspection selection.
    CHECK(sourcePropGroundSupport(map, ray, bounds) == proof);
  }
  SECTION("detached alias and native side substitution refuse")
  {
    auto alias = BrushNode{base};
    alias.setFilePosition(node.lineNumber(), 0);
    CHECK_FALSE(map.vmfScene()->knownDrawnFlatGroundBinding(alias, *top));
    auto changed = base;
    changed.face(*top).setFilePosition(size_t{999999}, 0);
    node.setBrush(changed);
    CHECK_FALSE(map.vmfScene()->knownDrawnFlatGroundBinding(node, *top));
    node.setBrush(base);
    CHECK(sourcePropGroundSupport(map, ray, bounds) == proof);
  }
  SECTION("successful actual Draw over the retention cap remains an obstruction")
  {
    const auto beforeDraw = map.vmfScene()->serialize(map.worldNode());
    const auto material = std::string(4097, 'x');
    map.setCurrentMaterialName(material);
    auto nearer = points;
    for (auto& point : nearer)
      point = point + vm::vec3d{0, 0, 64};
    REQUIRE(createBrush(map, nearer));
    REQUIRE(map.selection().brushes.size() == 1);
    auto& unretained = *map.selection().brushes.front();
    const auto unretainedTop = unretained.brush().findFace(vm::vec3d{0, 0, 1});
    REQUIRE(unretainedTop);
    CHECK(unretained.brush().face(*unretainedTop).materialName() == material);
    CHECK_FALSE(map.vmfScene()->registeredBrushFaceEntry(unretained, *unretainedTop));
    CHECK(map.vmfScene()->knownDrawnFlatGroundBinding(node, *top) == binding);
    const auto bytes = map.vmfScene()->serialize(map.worldNode());
    const auto count = map.modificationCount();
    const auto undo = map.undoCommandName();
    REQUIRE(undo);
    CHECK(*undo == "Create Brush");
    for (size_t repeat = 0; repeat < 4; ++repeat)
    {
      CHECK_FALSE(
        map.vmfScene()->knownDrawnFlatGroundBinding(unretained, *unretainedTop));
      CHECK_FALSE(map.vmfScene()->registeredTranslatedOriginalDisplacementGroundBinding(
        unretained, *unretainedTop));
      CHECK_FALSE(sourcePropGroundSupport(map, ray, bounds));
      CHECK(map.vmfScene()->serialize(map.worldNode()) == bytes);
      CHECK(map.modificationCount() == count);
      CHECK(map.undoCommandName() == undo);
    }
    map.undoCommand(); // Exactly the successful, unretained Draw.
    CHECK(map.vmfScene()->serialize(map.worldNode()) == beforeDraw);
    CHECK(sourcePropGroundSupport(map, ray, bounds) == proof);
    map.redoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == bytes);
    CHECK_FALSE(map.vmfScene()->knownDrawnFlatGroundBinding(unretained, *unretainedTop));
    CHECK_FALSE(sourcePropGroundSupport(map, ray, bounds));
  }
  SECTION("visible editable and full footprint remain caller gates")
  {
    CHECK_FALSE(sourcePropGroundSupport(map, ray, vm::bbox3d{4096}));
    CHECK_FALSE(
      sourcePropGroundSupport(map, vm::ray3d{{32, 32, -256}, {0, 0, 1}}, bounds));
    hideNodes(map, {&node});
    CHECK_FALSE(sourcePropGroundSupport(map, ray, bounds));
    map.undoCommand();
    lockNodes(map, {&node});
    CHECK_FALSE(sourcePropGroundSupport(map, ray, bounds));
    map.undoCommand();
    CHECK(sourcePropGroundSupport(map, ray, bounds) == proof);
  }
  CHECK(readBinary(input) == source);
}

TEST_CASE(
  "VmfMap loaded original translated painted native Ground full proof history",
  "[vmf][ground][translated-original]")
{
  const auto power = GENERATE(size_t{2}, size_t{3}, size_t{4});
  const auto lockUv = GENERATE(false, true);
  const auto cachedLayout = GENERATE(false, true);
  auto source = test::displacementBrushFixture(power);
  if (cachedLayout)
  {
    const auto at = source.find("dispinfo {");
    REQUIRE(at != std::string::npos);
    source.insert(
      at,
      "vertices_plus { v \"0 0 64\" v \"0 64 64\" "
      "v \"64 64 64\" v \"64 0 64\" }\n");
  }
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "lo.vmf";
  std::filesystem::create_directories(input.parent_path());
  writeBinary(input, source);
  REQUIRE(readBinary(input) == source);
  auto fixture = MapFixture{};
  auto& map = fixture.load(
    input,
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  map.setIsCommandCollationEnabled(false);
  map.editorContext().setAlignmentLock(lockUv);
  auto& node = creationBrush(map);
  const auto top = node.brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(top);
  const auto binding = node.brush().face(*top).lineNumber();
  const auto bounds = vm::bbox3d{{-4, -6, -8}, {12, 10, 16}};
  const auto ray = vm::ray3d{{32, 32, 256}, {0, 0, -1}};
  {
    auto transaction = Transaction{map, "Select loaded paint"};
    selectBrushFaces(map, {BrushFaceHandle{node, *top}});
    REQUIRE(transaction.commit());
  }
  const auto size = (size_t{1} << power) + 1;
  REQUIRE(setSourceDisplacementDistance(map, size / 2, size / 2, 16.125));
  REQUIRE(setSourceDisplacementAlpha(map, 0, 0, 123));
  auto update = UpdateBrushFaceAttributes{};
  update.materialName = "tools/toolsnodraw";
  update.xOffset = SetValue{13.0f};
  update.yOffset = SetValue{-7.0f};
  REQUIRE(setBrushFaceAttributes(map, update));
  {
    auto transaction = Transaction{map, "Select loaded move"};
    deselectAll(map);
    selectNodes(map, {&node});
    REQUIRE(transaction.commit());
  }
  const auto before = sourcePropGroundSupport(map, ray, bounds);
  REQUIRE(before);
  auto proofs = std::vector<SourcePropGroundSupport>{*before};
  auto bytes = std::vector<std::string>{map.vmfScene()->serialize(map.worldNode())};
  auto total = vm::vec3d{0, 0, 0};
  for (const auto delta :
       {vm::vec3d{16, -8, 7.125},
        vm::vec3d{-4.5, 2.25, -3.5},
        vm::vec3d{-0.5, -0.25, -0.375}})
  {
    REQUIRE(translateSelection(map, delta));
    total = total + delta;
    CHECK(
      map.vmfScene()->registeredTranslatedOriginalDisplacementGroundBinding(node, *top)
      == binding);
    CHECK_FALSE(
      map.vmfScene()->registeredTranslatedCreatedDisplacementGroundBinding(node, *top));
    CHECK(map.vmfScene()->hasKnownOriginalDisplacementSurface(node, *top));
    CHECK_FALSE(map.vmfScene()->hasUnchangedOriginalBrushBase(node));
    auto nativePeak = -std::numeric_limits<double>::infinity();
    for (const auto& position : node.brush().face(*top).sourceDisplacement()->positions())
      nativePeak = std::max(nativePeak, position.z());
    CHECK(nativePeak == 80.125 + total.z());
    const auto current =
      sourcePropGroundSupport(map, vm::ray3d{ray.origin + total, ray.direction}, bounds);
    REQUIRE(current);
    CHECK(current->position.x() == 28 + total.x());
    CHECK(current->position.y() == 30 + total.y());
    CHECK(std::abs(current->position.z() - (88.125 + total.z())) < 1e-10);
    CHECK(*current != proofs.back());
    proofs.push_back(*current);
    bytes.push_back(map.vmfScene()->serialize(map.worldNode()));
  }
  {
    auto transaction = Transaction{map, "Inspect loaded moved paint"};
    deselectAll(map);
    selectBrushFaces(map, {BrushFaceHandle{node, *top}});
    update.xOffset = SetValue{-7.0f};
    update.yOffset = SetValue{13.0f};
    REQUIRE(setBrushFaceAttributes(map, update));
    REQUIRE(transaction.commit());
  }
  const auto movedRay = vm::ray3d{ray.origin + total, ray.direction};
  REQUIRE(setSourceDisplacementDistance(map, 0, 0, 1.25));
  const auto outside = sourcePropGroundSupport(map, movedRay, bounds);
  REQUIRE(outside);
  CHECK(outside->position == proofs.back().position);
  CHECK(*outside != proofs.back());
  REQUIRE(setSourceDisplacementAlpha(map, 0, 0, 17));
  const auto alpha = sourcePropGroundSupport(map, movedRay, bounds);
  REQUIRE(alpha);
  CHECK(alpha->position == outside->position);
  CHECK(*alpha != *outside);
  const auto painted = map.vmfScene()->serialize(map.worldNode());
  const auto count = map.modificationCount();
  const auto undo = map.undoCommandName();
  for (size_t repeat = 0; repeat < 3; ++repeat)
  {
    CHECK(sourcePropGroundSupport(map, movedRay, bounds) == alpha);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == painted);
    CHECK(map.modificationCount() == count);
    CHECK(map.undoCommandName() == undo);
  }
  map.undoCommand(); // Alpha.
  CHECK(sourcePropGroundSupport(map, movedRay, bounds) == outside);
  map.undoCommand(); // Off-footprint distance.
  CHECK(sourcePropGroundSupport(map, movedRay, bounds) == proofs.back());
  REQUIRE(map.undoCommandName());
  REQUIRE(*map.undoCommandName() == "Inspect loaded moved paint");
  map.undoCommand(); // Inspection selection before geometry.
  for (size_t i = proofs.size() - 1; i > 0; --i)
  {
    map.undoCommand();
    const auto& expected = proofs[i - 1];
    CHECK(
      sourcePropGroundSupport(map, {expected.rayOrigin, expected.rayDirection}, bounds)
      == expected);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == bytes[i - 1]);
  }
  for (size_t i = 1; i < proofs.size(); ++i)
  {
    map.redoCommand();
    const auto& expected = proofs[i];
    CHECK(
      sourcePropGroundSupport(map, {expected.rayOrigin, expected.rayDirection}, bounds)
      == expected);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == bytes[i]);
  }
  CHECK(readBinary(input) == source);
}
} // namespace tb::mdl

namespace tb::mdl
{
TEST_CASE(
  "VmfMap XY translated loaded original invalidates fixed-ray plateau Ground proof",
  "[vmf][ground][translated-original][fixed-ray]")
{
  const auto power = GENERATE(size_t{2}, size_t{3}, size_t{4});
  const auto lockUv = GENERATE(false, true);
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "fx.vmf";
  const auto source = test::displacementBrushFixture(power);
  std::filesystem::create_directories(input.parent_path());
  writeBinary(input, source);
  REQUIRE(readBinary(input) == source);
  auto fixture = MapFixture{};
  auto& map = fixture.load(
    input,
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  map.setIsCommandCollationEnabled(false);
  map.editorContext().setAlignmentLock(lockUv);
  auto& node = creationBrush(map);
  const auto top = node.brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(top);
  const auto binding = node.brush().face(*top).lineNumber();
  {
    auto transaction = Transaction{map, "Select fixed-ray loaded face"};
    deselectAll(map);
    selectBrushFaces(map, {BrushFaceHandle{node, *top}});
    REQUIRE(transaction.commit());
  }
  CHECK_FALSE(
    map.vmfScene()->registeredTranslatedCreatedDisplacementGroundBinding(node, *top));
  {
    auto transaction = Transaction{map, "Select fixed-ray loaded owner"};
    deselectAll(map);
    selectNodes(map, {&node});
    REQUIRE(transaction.commit());
  }
  const auto ray = vm::ray3d{{32, 32, 256}, {0, 0, -1}};
  const auto bounds = vm::bbox3d{8};
  // Loaded canonical terrain is an exact native plateau, independent of the solver.
  for (const auto& position : node.brush().face(*top).sourceDisplacement()->positions())
    REQUIRE(position.z() == 64);
  const auto before = sourcePropGroundSupport(map, ray, bounds);
  REQUIRE(before);
  CHECK(before->distance == 192);
  CHECK(before->position == vm::vec3d{32, 32, 72});
  const auto beforeBytes = map.vmfScene()->serialize(map.worldNode());
  REQUIRE(translateSelection(map, {1, -1, 0}));
  const auto currentTop = node.brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(currentTop);
  CHECK(
    map.vmfScene()->registeredTranslatedOriginalDisplacementGroundBinding(
      node, *currentTop)
    == binding);
  for (const auto& position :
       node.brush().face(*currentTop).sourceDisplacement()->positions())
    REQUIRE(position.z() == 64);
  const auto moved = sourcePropGroundSupport(map, ray, bounds);
  REQUIRE(moved);
  CHECK(moved->rayOrigin == before->rayOrigin);
  CHECK(moved->rayDirection == before->rayDirection);
  CHECK(moved->distance == before->distance);
  const auto beforeHit = ray.origin + ray.direction * before->distance;
  const auto movedHit = ray.origin + ray.direction * moved->distance;
  CHECK(movedHit == beforeHit);
  CHECK(moved->position == before->position);
  CHECK(moved->displacement != before->displacement);
  CHECK(*moved != *before);
  const auto movedBytes = map.vmfScene()->serialize(map.worldNode());
  CHECK(movedBytes != beforeBytes);
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == beforeBytes);
  CHECK(sourcePropGroundSupport(map, ray, bounds) == before);
  map.redoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == movedBytes);
  CHECK(sourcePropGroundSupport(map, ray, bounds) == moved);
  CHECK(readBinary(input) == source);
}
} // namespace tb::mdl

namespace tb::mdl
{
TEST_CASE(
  "VmfMap loaded original Ground power five and six stay outside solver",
  "[vmf][ground][translated-original]")
{
  const auto power = GENERATE(size_t{5}, size_t{6});
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "hp.vmf";
  const auto source = test::displacementBrushFixture(power);
  std::filesystem::create_directories(input.parent_path());
  writeBinary(input, source);
  REQUIRE(readBinary(input) == source);
  auto fixture = MapFixture{};
  auto& map = fixture.load(
    input,
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  auto& node = creationBrush(map);
  {
    auto transaction = Transaction{map, "Select unsupported power translation"};
    selectNodes(map, {&node});
    REQUIRE(transaction.commit());
  }
  REQUIRE(translateSelection(map, {1, -1, 0}));
  CHECK_FALSE(
    sourcePropGroundSupport(map, vm::ray3d{{32, 32, 256}, {0, 0, -1}}, vm::bbox3d{8}));
  CHECK(readBinary(input) == source);
}

TEST_CASE(
  "VmfMap native world Z Ground full copied proof and exact history",
  "[vmf][SourcePropWorldZGround]")
{
  const auto flow = GENERATE(0, 1, 2); // Loaded, original/Create, actual Draw/Create.
  const auto power = GENERATE(size_t{2}, size_t{3}, size_t{4});
  const auto lockUv = GENERATE(false, true);
  const auto cached = GENERATE(false, true);
  const auto degrees = GENERATE(37.25, -23.5, 90.0, 0.00000001);
  CAPTURE(flow, power, lockUv, cached, degrees);
  auto source = flow == 0 ? test::displacementBrushFixture(power)
                          : test::displacementCreationFixture();
  // Public native 96-unit box: centre 48 keeps ordinary dyadic body extrema in
  // one binade, without snapping the actual ray hit or relaxing exact target B.
  for (size_t at = 0; (at = source.find("64", at)) != std::string::npos; at += 2)
    source.replace(at, 2, "96");
  if (cached && flow == 0)
  {
    const auto at = source.find("dispinfo {");
    REQUIRE(at != std::string::npos);
    source.insert(
      at,
      "vertices_plus { v \"0 0 96\" v \"0 96 96\" "
      "v \"96 96 96\" v \"96 0 96\" }\n");
  }
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "wz.vmf";
  std::filesystem::create_directories(input.parent_path());
  writeBinary(input, source);
  auto fixture = MapFixture{};
  auto& map = fixture.load(
    input,
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  map.setIsCommandCollationEnabled(false);
  map.editorContext().setAlignmentLock(lockUv);
  if (flow == 2)
  {
    REQUIRE(removeNodes(map, {&creationBrush(map)}));
    REQUIRE(createBrush(
      map,
      {{0, 0, 0},
       {96, 0, 0},
       {0, 96, 0},
       {96, 96, 0},
       {0, 0, 96},
       {96, 0, 96},
       {0, 96, 96},
       {96, 96, 96}}));
  }
  auto& node = creationBrush(map);
  const auto top = node.brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(top);
  const auto binding = node.brush().face(*top).lineNumber();
  const auto target = [&]() {
    for (size_t i = 0; i < node.brush().faceCount(); ++i)
      if (node.brush().face(i).lineNumber() == binding)
        return i;
    FAIL("Native binding disappeared");
  };
  {
    auto transaction = Transaction{map, "Select world Z native face"};
    deselectAll(map);
    selectBrushFaces(map, {BrushFaceHandle{node, target()}});
    REQUIRE(transaction.commit());
  }
  auto states = std::vector<std::string>{map.vmfScene()->serialize(map.worldNode())};
  const auto record = [&]() {
    states.push_back(map.vmfScene()->serialize(map.worldNode()));
  };
  if (flow != 0)
  {
    REQUIRE(createSourceDisplacement(map, power));
    record();
  }
  const auto size = (size_t{1} << power) + 1;
  {
    auto transaction = Transaction{map, "Paint world Z native plateau and UV"};
    auto update = UpdateBrushFaceAttributes{};
    update.materialName = "tools/toolsnodraw";
    update.xOffset = SetValue{13.0f};
    update.yOffset = SetValue{-7.0f};
    REQUIRE(setBrushFaceAttributes(map, update));
    REQUIRE(setSourceDisplacementAlpha(map, 0, 0, 17));
    for (size_t y = 0; y < size; ++y)
      for (size_t x = 0; x < size; ++x)
        REQUIRE(setSourceDisplacementDistance(map, y, x, -15.875));
    REQUIRE(transaction.commit());
  }
  record();
  {
    auto transaction = Transaction{map, "Select world Z native owner"};
    deselectAll(map);
    selectNodes(map, {&node});
    REQUIRE(transaction.commit());
  }
  record();
  const auto bounds = vm::bbox3d{{-8, -8, -8}, {8, 8, 16}};
  // Exactly 128 above the independently verified plateau: native triangle
  // intersection retains the same scalar under rotation, not merely near it.
  const auto ray = vm::ray3d{{48, 48, 208.125}, {0, 0, -1}};
  const auto before = sourcePropGroundSupport(map, ray, bounds);
  REQUIRE(before);
  REQUIRE(before->position == vm::vec3d{48, 48, 88.125});
  REQUIRE(rotateSelection(map, {48, 48, 0}, {0, 0, 1}, vm::to_radians(degrees)));
  record();
  const auto admit = [&]() {
    return flow == 0 ? map.vmfScene()->registeredWorldZOriginalDisplacementGroundBinding(
                         node, target())
                     : map.vmfScene()->registeredWorldZCreatedDisplacementGroundBinding(
                         node, target());
  };
  REQUIRE(admit() == binding);
  CHECK_FALSE(map.vmfScene()->registeredTranslatedOriginalDisplacementGroundBinding(
    node, target()));
  CHECK_FALSE(
    map.vmfScene()->registeredTranslatedCreatedDisplacementGroundBinding(node, target()));
  CHECK(bool(map.vmfScene()->registeredBrushFaceEntry(node, target())) == (flow != 2));
  const auto& rotatedMesh = *node.brush().face(target()).sourceDisplacement();
  for (const auto& p : rotatedMesh.positions())
    REQUIRE(p.z() == 80.125);
  for (size_t y = 0; y < size; ++y)
    for (size_t x = 0; x < size; ++x)
      REQUIRE(rotatedMesh.distance(y, x) == -15.875);
  REQUIRE(rotatedMesh.alpha(0, 0) == 17);
  const auto rotated = sourcePropGroundSupport(map, ray, bounds);
  if (!source_prop_ground_math::compiledForAuditedPlatform())
  {
    CHECK_FALSE(rotated);
    return;
  }
  REQUIRE(rotated);
  CHECK(rotated->position == before->position);
  CHECK(rotated->distance == before->distance);
  CHECK(rotated->displacement != before->displacement);
  CHECK(*rotated != *before);
  map.undoCommand();
  CHECK(sourcePropGroundSupport(map, ray, bounds) == before);
  map.redoCommand();
  CHECK(sourcePropGroundSupport(map, ray, bounds) == rotated);
  REQUIRE(translateSelection(map, {0.125, -0.25, 0.5}));
  record();
  const auto movedRay =
    vm::ray3d{ray.origin + vm::vec3d{0.125, -0.25, 0.5}, ray.direction};
  for (const auto& p : node.brush().face(target()).sourceDisplacement()->positions())
    REQUIRE(p.z() == 80.625);
  const auto moved = sourcePropGroundSupport(map, movedRay, bounds);
  REQUIRE(moved);
  CHECK(moved->position == vm::vec3d{48.125, 47.75, 88.625});
  CHECK(*moved != *rotated);
  SECTION("independent actual oblique native intersection not ray base plane")
  {
    const auto oblique = vm::ray3d{{40, 44, 208.625}, {0.125, 0.0625, -1}};
    const auto& mesh = *node.brush().face(target()).sourceDisplacement();
    const auto distance = mesh.intersect(oblique);
    REQUIRE(distance);
    REQUIRE(*distance == 128);
    const auto actual = oblique.origin + oblique.direction * *distance;
    REQUIRE(actual == vm::vec3d{56, 52, 80.625});
    const auto baseDistance = (96.5 - oblique.origin.z()) / oblique.direction.z();
    const auto baseHit = oblique.origin + oblique.direction * baseDistance;
    REQUIRE(actual.x() != baseHit.x());
    const auto support = sourcePropGroundSupport(map, oblique, bounds);
    REQUIRE(support);
    CHECK(support->distance == *distance);
    CHECK(support->position == vm::vec3d{actual.x(), actual.y(), 88.625});
  }
  SECTION("oversized target and AABB inside but native quad outside")
  {
    CHECK_FALSE(sourcePropGroundSupport(map, movedRay, vm::bbox3d{80}));
    if (degrees == 37.25 || degrees == -23.5)
    {
      const auto& base = node.brush().face(target()).sourceDisplacement()->basePositions();
      const auto quad = std::array{
        base[0], base[size - 1], base[size * size - 1], base[size * (size - 1)]};
      const auto hit = movedRay.origin + movedRay.direction * 128.0;
      auto outsideQuad = false;
      for (const auto dx : {-40.0, 40.0})
        for (const auto dy : {-40.0, 40.0})
        {
          const auto corner = hit + vm::vec3d{dx, dy, 0};
          for (size_t axis = 0; axis < 2; ++axis)
          {
            auto low = base.front()[axis], high = low;
            for (const auto& p : base)
            {
              low = std::min(low, p[axis]);
              high = std::max(high, p[axis]);
            }
            REQUIRE(corner[axis] >= low);
            REQUIRE(corner[axis] <= high);
          }
          for (size_t i = 0; i < quad.size(); ++i)
          {
            const auto edge = quad[(i + 1) % quad.size()] - quad[i];
            const auto delta = corner - quad[i];
            // A large signed-area violation, not a numerical boundary tie.
            outsideQuad |= edge.x() * delta.y() - edge.y() * delta.x() < -1.0;
          }
        }
      REQUIRE(outsideQuad);
      CHECK_FALSE(sourcePropGroundSupport(map, movedRay, vm::bbox3d{40}));
    }
    // Fraction.from_float confirms both actual chosenX+extrema sums are inexact;
    // exact target B must refuse instead of rounding/snapping to fit this body.
    CHECK_FALSE(
      sourcePropGroundSupport(map, movedRay, vm::bbox3d{{0.1, -8, -8}, {1.3, 8, 16}}));
    lockNodes(map, {&node});
    CHECK_FALSE(sourcePropGroundSupport(map, movedRay, bounds));
    map.undoCommand();
    hideNodes(map, {&node});
    CHECK_FALSE(sourcePropGroundSupport(map, movedRay, bounds));
    map.undoCommand();
  }
  SECTION("hostile whole current native owner reaches the new observer")
  {
    const auto kind = GENERATE(0, 1, 2, 3, 4, 5, 6, 7);
    const auto good = node.brush();
    const auto current = target();
    const auto mesh = *good.face(current).sourceDisplacement();
    auto hostile = good;
    if (kind <= 2)
    {
      auto frame = vm::mat4x4d::identity();
      if (kind == 0)
        frame[1][0] = 0.00000000000001;
      if (kind == 1)
        frame[0][0] = -1;
      if (kind == 2)
      {
        frame[2][2] = 0.5;
        frame[3][2] = 0.5 * mesh.basePositions().front().z();
      } // The selected top stays fixed while the bottom and siblings move.
      hostile.face(current).setSourceDisplacement(std::nullopt);
      REQUIRE(hostile.transform(map.worldBounds(), frame, false).is_success());
      for (auto& face : hostile.faces())
        if (face.lineNumber() == binding)
        {
          if (kind == 2)
          {
            REQUIRE(face.points() == good.face(current).points());
            const auto vertices = face.vertexPositions();
            const auto original = good.face(current).vertexPositions();
            REQUIRE(std::is_permutation(
              vertices.begin(), vertices.end(), original.begin(), original.end()));
            REQUIRE(hostile.bounds().min.z() != good.bounds().min.z());
          }
          face.setSourceDisplacement(kind == 0 ? mesh.rigidlyTransformed(frame) : mesh);
        }
    }
    if (kind == 3)
    {
      const auto frame = vm::scaling_matrix(
        vm::vec3d{0x1.0000000000001p+0, 0x1.0000000000001p+0, 0x1.0000000000001p+0});
      hostile.face(current).setSourceDisplacement(std::nullopt);
      REQUIRE(hostile.transform(map.worldBounds(), frame, false).is_success());
      for (auto& face : hostile.faces())
        if (face.lineNumber() == binding)
          face.setSourceDisplacement(mesh.uniformlyScaled(frame));
    }
    if (kind == 4)
      hostile.face((current + 1) % hostile.faceCount()).setFilePosition(binding, 0);
    if (kind == 5)
      hostile.face((current + 1) % hostile.faceCount()).setFilePosition(999999, 0);
    if (kind == 6)
      hostile.face((current + 1) % hostile.faceCount()).setSourceDisplacement(mesh);
    if (kind == 7)
    {
      // A pure normal-up mesh-only move cannot grant a matching whole hull.
      hostile.face(current).setSourceDisplacement(
        mesh.rigidlyTransformed(vm::translation_matrix(vm::vec3d{0.125, 0, 0})));
    }
    node.setBrush(hostile);
    CHECK_FALSE(admit());
    node.setBrush(good);
    REQUIRE(admit());
    CHECK(sourcePropGroundSupport(map, movedRay, bounds) == moved);
    auto alias = BrushNode{good};
    alias.setFilePosition(node.lineNumber(), 0);
    CHECK_FALSE(
      map.vmfScene()->registeredWorldZOriginalDisplacementGroundBinding(alias, current));
    CHECK_FALSE(
      map.vmfScene()->registeredWorldZCreatedDisplacementGroundBinding(alias, current));
  }
  SECTION("native nearest generic obstruction never looks through to oriented terrain")
  {
    auto bare = node.brush();
    for (auto& face : bare.faces())
    {
      face.setSourceDisplacement(std::nullopt);
      face.setFilePosition(0, 0);
    }
    REQUIRE(
      bare
        .transform(map.worldBounds(), vm::translation_matrix(vm::vec3d{0, 0, 64}), false)
        .is_success());
    // The ray starts ABOVE the obstruction, not inside its 96-unit volume.
    REQUIRE(movedRay.origin.z() > bare.bounds().max.z());
    auto* obstruction = new BrushNode{std::move(bare)};
    REQUIRE_FALSE(
      addNodes(map, {{map.worldNode().defaultLayer(), {obstruction}}}).empty());
    auto picks = PickResult::byDistance();
    pick(map, movedRay, picks);
    const auto handle = hitToFaceHandle(picks.first(HitFilters::any()));
    REQUIRE(handle);
    REQUIRE(&handle->node() == obstruction);
    CHECK_FALSE(sourcePropGroundSupport(map, movedRay, bounds));
    map.undoCommand();
    CHECK(sourcePropGroundSupport(map, movedRay, bounds) == moved);
  }
  SECTION("independent native interior peak and full proof alpha off-footprint")
  {
    {
      auto transaction = Transaction{map, "Inspect world Z native samples"};
      deselectAll(map);
      selectBrushFaces(map, {BrushFaceHandle{node, target()}});
      REQUIRE(transaction.commit());
    }
    REQUIRE(setSourceDisplacementDistance(map, size / 2, size / 2, -0.375));
    auto peak = -std::numeric_limits<double>::infinity();
    for (const auto& p : node.brush().face(target()).sourceDisplacement()->positions())
      peak = std::max(peak, p.z());
    REQUIRE(peak == 96.125);
    if (degrees == 90.0)
    {
      // The square target has exact later-plane diagonal coincidences. Keep
      // that uncertainty refusal and test a separately specified rectangle.
      CHECK_FALSE(sourcePropGroundSupport(map, movedRay, bounds));
    }
    const auto peakBounds = vm::bbox3d{{-8, -3, -8}, {8, 3, 16}};
    const auto peakSupport = sourcePropGroundSupport(map, movedRay, peakBounds);
    REQUIRE(peakSupport);
    CHECK(peakSupport->position.z() >= 104.125);
    CHECK(peakSupport->position.z() <= 0x1.a080004p+6);
    map.undoCommand();
    REQUIRE(setSourceDisplacementDistance(map, 0, 0, -16.875));
    // Retain the same nonsingular target for nonconstant off-footprint rows;
    // the square's cardinal diagonal ambiguity is unrelated to proof freshness.
    const auto outside = sourcePropGroundSupport(map, movedRay, peakBounds);
    REQUIRE(outside);
    CHECK(outside->position == moved->position);
    CHECK(*outside != *moved);
    REQUIRE(setSourceDisplacementAlpha(map, 0, 0, 123));
    const auto alpha = sourcePropGroundSupport(map, movedRay, peakBounds);
    REQUIRE(alpha);
    CHECK(alpha->position == outside->position);
    CHECK(*alpha != *outside);
    map.undoCommand();
    CHECK(sourcePropGroundSupport(map, movedRay, peakBounds) == outside);
    REQUIRE(setSourceDisplacementOffset(map, 0, 0, {0, 0, -0.5}));
    const auto vertical = sourcePropGroundSupport(map, movedRay, peakBounds);
    REQUIRE(vertical);
    CHECK(vertical->position == outside->position);
    CHECK(*vertical != *outside);
    REQUIRE(setSourceDisplacementOffset(map, 0, 0, {0.125, 0, -0.5}));
    CHECK_FALSE(sourcePropGroundSupport(map, movedRay, peakBounds));
    CHECK_NOTHROW(map.vmfScene()->serialize(map.worldNode()));
    map.undoCommand();
    CHECK(sourcePropGroundSupport(map, movedRay, peakBounds) == vertical);
    map.undoCommand();
    CHECK(sourcePropGroundSupport(map, movedRay, peakBounds) == outside);
    map.undoCommand();
    CHECK(sourcePropGroundSupport(map, movedRay, peakBounds) == moved);
    map.undoCommand(); // Inspection selection.
  }
  const auto count = map.modificationCount();
  const auto undo = map.undoCommandName();
  for (size_t repeat = 0; repeat < 3; ++repeat)
  {
    CHECK(sourcePropGroundSupport(map, movedRay, bounds) == moved);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == states.back());
    CHECK(map.modificationCount() == count);
    CHECK(map.undoCommandName() == undo);
  }
  for (size_t i = states.size() - 1; i > 0; --i)
  {
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == states[i - 1]);
  }
  for (size_t i = 1; i < states.size(); ++i)
  {
    map.redoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == states[i]);
  }
  CHECK(sourcePropGroundSupport(map, movedRay, bounds) == moved);
  CHECK(readBinary(input) == source);
}

TEST_CASE(
  "VmfMap loaded convex Ground fresh native save reopen proof",
  "[vmf][SourcePropLoadedConvexGround]")
{
  const auto trapezoid = GENERATE(false, true);
  const auto power = GENERATE(size_t{2}, size_t{3}, size_t{4});
  const auto lockUv = GENERATE(false, true);
  CAPTURE(trapezoid, power, lockUv);
  auto source =
    std::string{"versioninfo { formatversion 100 }\n"}
    + (trapezoid ? test::displacementBrushFixture(power) : test::displacementCreationFixture());
  if (trapezoid)
  {
    const auto plane = std::string{"(64 0 0) (64 0 64) (64 64 0)"};
    const auto at = source.find(plane);
    REQUIRE(at != std::string::npos);
    source.replace(at, plane.size(), "(64 0 0) (64 0 64) (96 64 0)");
  }
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "convex-input.vmf";
  const auto saved = env.dir() / "convex-saved.vmf";
  std::filesystem::create_directories(input.parent_path());
  writeBinary(input, source);
  auto fixture = MapFixture{};
  auto& original = fixture.load(
    input,
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  original.setIsCommandCollationEnabled(false);
  original.editorContext().setAlignmentLock(lockUv);
  auto& owner = creationBrush(original);
  const auto originalTop = owner.brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(originalTop);
  selectBrushFaces(original, {BrushFaceHandle{owner, *originalTop}});
  if (!trapezoid)
    REQUIRE(createSourceDisplacement(original, power));
  const auto size = (size_t{1} << power) + 1;
  {
    auto transaction = Transaction{original, "Paint convex native plateau"};
    for (size_t y = 0; y < size; ++y)
      for (size_t x = 0; x < size; ++x)
        REQUIRE(setSourceDisplacementDistance(original, y, x, 0.125));
    REQUIRE(setSourceDisplacementAlpha(original, 0, 0, 17));
    auto attributes = UpdateBrushFaceAttributes{};
    attributes.materialName = "tools/toolsnodraw";
    attributes.xOffset = SetValue{13.0f};
    attributes.yOffset = SetValue{-7.0f};
    REQUIRE(setBrushFaceAttributes(original, attributes));
    deselectAll(original);
    selectNodes(original, {&owner});
    REQUIRE(transaction.commit());
  }
  if (!trapezoid)
    REQUIRE(rotateSelection(original, {32, 32, 0}, {0, 0, 1}, vm::to_radians(37.25)));
  REQUIRE(original.saveAs(saved).is_success());
  const auto savedBytes = readBinary(saved);
  REQUIRE(savedBytes == original.vmfScene()->serialize(original.worldNode()));
  auto reopenedFixture = MapFixture{};
  auto& map = reopenedFixture.load(
    saved,
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  map.setIsCommandCollationEnabled(false);
  map.editorContext().setAlignmentLock(lockUv);
  auto& node = creationBrush(map);
  const auto top = node.brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(top);
  const auto binding = node.brush().face(*top).lineNumber();
  const auto authority = [&] {
    REQUIRE(map.vmfScene()->registeredBrushFaceEntry(node, *top));
    REQUIRE(map.vmfScene()->hasKnownOriginalDisplacementSurface(node, *top));
    REQUIRE(
      map.vmfScene()->registeredTranslatedOriginalDisplacementGroundBinding(node, *top)
      == binding);
    REQUIRE_FALSE(
      map.vmfScene()->registeredWorldZOriginalDisplacementGroundBinding(node, *top));
    REQUIRE_FALSE(
      map.vmfScene()->registeredTranslatedCreatedDisplacementGroundBinding(node, *top));
  };
  authority();
  CHECK(node.brush().face(*top).materialName() == "tools/toolsnodraw");
  const auto& mesh = *node.brush().face(*top).sourceDisplacement();
  REQUIRE(mesh.power() == power);
  REQUIRE(mesh.size() == size);
  REQUIRE(mesh.canEditDistances());
  REQUIRE(mesh.canEditAlphas());
  REQUIRE(mesh.canEditOffsets());
  REQUIRE(mesh.alpha(0, 0) == 17);
  for (size_t y = 0; y < size; ++y)
    for (size_t x = 0; x < size; ++x)
    {
      const auto i = y * size + x;
      REQUIRE(mesh.distance(y, x) == 0.125);
      REQUIRE(mesh.basePositions()[i].z() == 64);
      REQUIRE(mesh.positions()[i] == mesh.basePositions()[i] + vm::vec3d{0, 0, 0.125});
      if (trapezoid)
      {
        const auto u = double(x) / double(size - 1);
        const auto v = double(y) / double(size - 1);
        REQUIRE(mesh.basePositions()[i] == vm::vec3d{64 * u + 32 * u * v, 64 * v, 64});
      }
    }
  if (trapezoid)
  {
    // Opposite edges differ: this is not a rotated rectangle/parallelogram.
    REQUIRE(
      mesh.basePositions().back()
      != mesh.basePositions()[size - 1] + mesh.basePositions()[size * (size - 1)]
           - mesh.basePositions()[0]);
  }
  const auto ray = vm::ray3d{{32, 32, 192.125}, {0, 0, -1}};
  const auto bounds = vm::bbox3d{{-8, -8, -8}, {8, 8, 16}};
  REQUIRE_FALSE(
    sourcePropHeightfieldGroundPosition(bounds, map.worldBounds(), ray, mesh, 128));
  REQUIRE(mesh.intersect(ray) == std::optional{128.0});
  const auto support = sourcePropGroundSupport(map, ray, bounds);
  if (!source_prop_ground_math::compiledForAuditedPlatform())
  {
    CHECK_FALSE(support);
    return;
  }
  REQUIRE(support);
  CHECK(support->position == vm::vec3d{32, 32, 72.125});
  CHECK(support->distance == 128);
  CHECK(support->displacement == mesh);
  const auto count = map.modificationCount();
  const auto undo = map.undoCommandName();
  for (size_t repeat = 0; repeat < 3; ++repeat)
  {
    CHECK(sourcePropGroundSupport(map, ray, bounds) == support);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == savedBytes);
    CHECK(map.modificationCount() == count);
    CHECK(map.undoCommandName() == undo);
  }
  SECTION("actual oblique native plateau hit is not base plane projection")
  {
    const auto oblique = vm::ray3d{{16, 24, 192.125}, {0.125, 0.0625, -1}};
    REQUIRE(mesh.intersect(oblique) == std::optional{128.0});
    REQUIRE(oblique.origin + oblique.direction * 128.0 == vm::vec3d{32, 32, 64.125});
    REQUIRE(oblique.origin + oblique.direction * 128.125 != vm::vec3d{32, 32, 64});
    const auto actual = sourcePropGroundSupport(map, oblique, bounds);
    REQUIRE(actual);
    CHECK(actual->position == vm::vec3d{32, 32, 72.125});
    CHECK(actual->distance == 128);
  }
  SECTION("whole quad rather than its AABB")
  {
    authority();
    if (trapezoid)
    {
      // x=92 lies in [0,96], but at y=32 the right edge is x=80.
      const auto edgeRay = vm::ray3d{{76, 32, 192.125}, {0, 0, -1}};
      REQUIRE(sourcePropGroundSupport(map, edgeRay, vm::bbox3d{1}));
      CHECK_FALSE(sourcePropGroundSupport(map, edgeRay, vm::bbox3d{16}));
    }
    else
    {
      // 37.25-degree square AABB contains [2,62]^2, but its quad does not.
      const auto domain = *vm::bbox3d::build(mesh.basePositions());
      REQUIRE(domain.min.x() < 2);
      REQUIRE(domain.max.x() > 62);
      REQUIRE(domain.min.y() < 2);
      REQUIRE(domain.max.y() > 62);
      CHECK_FALSE(sourcePropGroundSupport(map, ray, vm::bbox3d{30}));
    }
  }
  SECTION("translation preserves native lineage but changes full copied proof")
  {
    selectNodes(map, {&node});
    REQUIRE(translateSelection(map, {1, -1, 0}));
    authority();
    const auto moved = sourcePropGroundSupport(map, ray, bounds);
    REQUIRE(moved);
    CHECK(moved->position == support->position);
    CHECK(moved->distance == support->distance);
    CHECK(*moved != *support);
    map.undoCommand();
    CHECK(sourcePropGroundSupport(map, ray, bounds) == support);
    map.redoCommand();
    CHECK(sourcePropGroundSupport(map, ray, bounds) == moved);
  }
  SECTION("translated hull correspondence is not exact mesh equality")
  {
    const auto residual = GENERATE(0x1p-30, 0.125);
    selectNodes(map, {&node});
    REQUIRE(translateSelection(map, {1, -1, 0}));
    const auto good = node.brush();
    const auto cap = good.findFace(vm::vec3d{0, 0, 1});
    REQUIRE(cap);
    const auto native = *good.face(*cap).sourceDisplacement();
    auto candidate = good;
    const auto shifted =
      native.rigidlyTransformed(vm::translation_matrix(vm::vec3d{residual, 0, 0}));
    REQUIRE(shifted.positions() != native.positions());
    candidate.face(*cap).setSourceDisplacement(shifted);
    node.setBrush(candidate);
    const auto admitted =
      map.vmfScene()->registeredTranslatedOriginalDisplacementGroundBinding(node, *cap);
    // Existing hull correspondence uses its existing tolerance after motion.
    // Ground proves the actual shifted grid, not exact hull/save equivalence.
    CHECK(bool(admitted) == (residual == 0x1p-30));
    const auto current = sourcePropGroundSupport(map, ray, bounds);
    if (residual == 0x1p-30)
    {
      REQUIRE(current);
      CHECK(current->position == support->position);
      CHECK(current->displacement == shifted);
      CHECK(*current != *support);
    }
    else
      CHECK_FALSE(current);
    node.setBrush(good);
    map.undoCommand();
    CHECK(sourcePropGroundSupport(map, ray, bounds) == support);
  }
  SECTION("same pose alpha and off ray geometry invalidate full copied proof")
  {
    selectBrushFaces(map, {BrushFaceHandle{node, *top}});
    REQUIRE(setSourceDisplacementAlpha(map, 0, 0, 123));
    const auto alpha = sourcePropGroundSupport(map, ray, bounds);
    REQUIRE(alpha);
    CHECK(alpha->position == support->position);
    CHECK(alpha->distance == support->distance);
    CHECK(*alpha != *support);
    REQUIRE(setSourceDisplacementDistance(map, 0, 0, -0.875));
    const auto changed = sourcePropGroundSupport(map, ray, bounds);
    REQUIRE(changed);
    CHECK(changed->position == support->position);
    CHECK(changed->distance == support->distance);
    CHECK(*changed != *alpha);
    map.undoCommand();
    CHECK(sourcePropGroundSupport(map, ray, bounds) == alpha);
    map.undoCommand();
    CHECK(sourcePropGroundSupport(map, ray, bounds) == support);
  }
  SECTION("independent off ray interior peak excludes a larger distant peak")
  {
    if (trapezoid)
    {
      selectBrushFaces(map, {BrushFaceHandle{node, *top}});
      REQUIRE(setSourceDisplacementDistance(map, size / 2, size / 2, 16.125));
      REQUIRE(setSourceDisplacementDistance(map, size - 1, size - 1, 64.125));
      const auto& current = *node.brush().face(*top).sourceDisplacement();
      REQUIRE(
        current.positions()[(size / 2) * size + size / 2] == vm::vec3d{40, 32, 80.125});
      REQUIRE(current.positions().back() == vm::vec3d{96, 64, 128.125});
      // Only triangles in y>=48 touch the larger peak, outside B's y<=40.
      // B contains the off-ray native (40,32) peak; all other intersecting
      // vertices are <=80.125, so true M=80.125 independently of Ground.
      const auto wide = vm::bbox3d{{-16, -8, -8}, {16, 8, 16}};
      const auto peak = sourcePropGroundSupport(map, ray, wide);
      REQUIRE(peak);
      CHECK(peak->position.z() >= 88.125);
      CHECK(peak->position.z() <= 88.125 + 0x1p-20);
      CHECK(peak->position.z() < 136.125);
    }
  }
  SECTION("lateral and folded native samples refuse with original authority")
  {
    const auto fold = GENERATE(false, true);
    selectBrushFaces(map, {BrushFaceHandle{node, *top}});
    REQUIRE(setSourceDisplacementOffset(
      map, 0, 0, fold ? vm::vec3d{128, 128, 0} : vm::vec3d{0.125, 0, 0}));
    authority();
    CHECK_FALSE(sourcePropGroundSupport(map, ray, bounds));
    map.undoCommand();
    CHECK(sourcePropGroundSupport(map, ray, bounds) == support);
  }
  SECTION("whole hull sibling and mesh-only discrepancies cannot borrow a top")
  {
    const auto kind = GENERATE(0, 1, 2);
    const auto good = node.brush();
    auto candidate = good;
    if (kind == 0)
      candidate.face((*top + 1) % candidate.faceCount()).setSourceDisplacement(mesh);
    else if (kind == 1)
      candidate.face(*top).setSourceDisplacement(
        mesh.rigidlyTransformed(vm::translation_matrix(vm::vec3d{0.125, 0, 0})));
    else
    {
      // Keep the selected cap fixed, but move the bottom and lateral siblings.
      candidate.face(*top).setSourceDisplacement(std::nullopt);
      auto frame = vm::mat4x4d::identity();
      frame[2][2] = 0.5;
      frame[3][2] = 32;
      REQUIRE(candidate.transform(map.worldBounds(), frame, false).is_success());
      const auto cap = candidate.findFace(vm::vec3d{0, 0, 1});
      REQUIRE(cap);
      candidate.face(*cap).setSourceDisplacement(mesh);
      REQUIRE(candidate.bounds().min.z() != good.bounds().min.z());
    }
    node.setBrush(candidate);
    const auto cap = node.brush().findFace(vm::vec3d{0, 0, 1});
    REQUIRE(cap);
    CHECK_FALSE(
      map.vmfScene()->registeredTranslatedOriginalDisplacementGroundBinding(node, *cap));
    CHECK_FALSE(sourcePropGroundSupport(map, ray, bounds));
    node.setBrush(good);
    CHECK(sourcePropGroundSupport(map, ray, bounds) == support);
  }
  SECTION("native copied terrain and generic nearer obstruction do not gain permission")
  {
    const auto copied = GENERATE(false, true);
    if (copied)
    {
      selectNodes(map, {&node});
      duplicateSelectedNodes(map);
      REQUIRE(map.selection().brushes.size() == 1);
      auto* duplicate = map.selection().brushes.front();
      REQUIRE(duplicate != &node);
      REQUIRE(translateSelection(map, {0, 0, 32}));
      const auto cap = duplicate->brush().findFace(vm::vec3d{0, 0, 1});
      REQUIRE(cap);
      CHECK_FALSE(map.vmfScene()->registeredTranslatedOriginalDisplacementGroundBinding(
        *duplicate, *cap));
    }
    else
    {
      auto bare = node.brush();
      for (auto& face : bare.faces())
      {
        face.setSourceDisplacement(std::nullopt);
        face.setFilePosition(0, 0);
      }
      REQUIRE(bare
                .transform(
                  map.worldBounds(), vm::translation_matrix(vm::vec3d{0, 0, 32}), false)
                .is_success());
      auto* obstruction = new BrushNode{std::move(bare)};
      REQUIRE_FALSE(
        addNodes(map, {{map.worldNode().defaultLayer(), {obstruction}}}).empty());
    }
    auto picks = PickResult::byDistance();
    pick(map, ray, picks);
    const auto nearest = hitToFaceHandle(picks.first(HitFilters::any()));
    REQUIRE(nearest);
    REQUIRE(&nearest->node() != &node);
    CHECK_FALSE(sourcePropGroundSupport(map, ray, bounds));
  }
  SECTION("native terrain CSG and clip stay refused without mutation")
  {
    selectNodes(map, {&node});
    const auto before = map.vmfScene()->serialize(map.worldNode());
    const auto beforeCount = map.modificationCount();
    const auto beforeUndo = map.undoCommandName();
    CHECK_FALSE(csgHollow(map));
    CHECK_FALSE(clipBrushes(map, {&node}, {{{32, 0, 0}, {32, 0, 64}, {32, 64, 0}}}));
    CHECK(map.vmfScene()->serialize(map.worldNode()) == before);
    CHECK(map.modificationCount() == beforeCount);
    CHECK(map.undoCommandName() == beforeUndo);
    CHECK(sourcePropGroundSupport(map, ray, bounds) == support);
  }
  SECTION("further yaw tilt and typed scale do not gain loaded authority")
  {
    const auto kind = GENERATE(0, 1, 2, 3, 4, 5);
    selectNodes(map, {&node});
    if (kind < 4)
      REQUIRE(rotateSelection(
        map,
        {32, 32, 0},
        kind == 3 ? vm::vec3d{1, 0, 0} : vm::vec3d{0, 0, 1},
        vm::to_radians(
          kind == 0   ? 90.0
          : kind == 1 ? 11.5
                      : 0.00000001)));
    else
    {
      const auto beforeScale = map.vmfScene()->serialize(map.worldNode());
      const auto factor = kind == 4 ? 2.0 : 0x1.0000000000001p+0;
      if (!scaleSelection(map, {0, 0, 0}, {factor, factor, factor}))
      {
        // The public transform can reject tiny scale before publishing a frame.
        REQUIRE(kind == 5);
        CHECK(map.vmfScene()->serialize(map.worldNode()) == beforeScale);
        CHECK(sourcePropGroundSupport(map, ray, bounds) == support);
        CHECK(readBinary(input) == source);
        CHECK(readBinary(saved) == savedBytes);
        return;
      }
    }
    const auto current = node.brush().findFace(vm::vec3d{0, 0, 1});
    if (current)
      CHECK_FALSE(map.vmfScene()->registeredTranslatedOriginalDisplacementGroundBinding(
        node, *current));
    CHECK_FALSE(sourcePropGroundSupport(map, ray, bounds));
    map.undoCommand();
    CHECK(sourcePropGroundSupport(map, ray, bounds) == support);
  }
  CHECK(readBinary(input) == source);
  CHECK(readBinary(saved) == savedBytes);
}

TEST_CASE(
  "VmfMap loaded convex Ground native metadata and power refusals",
  "[vmf][SourcePropLoadedConvexGround]")
{
  const auto kind = GENERATE(0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10);
  CAPTURE(kind);
  const auto power = kind == 8 ? size_t{5} : kind == 9 ? size_t{6} : size_t{2};
  auto source = std::string{"versioninfo { formatversion 100 }\n"}
                + test::displacementBrushFixture(power);
  const auto replace = [&](const std::string& oldText, const std::string& newText) {
    const auto at = source.find(oldText);
    REQUIRE(at != std::string::npos);
    source.replace(at, oldText.size(), newText);
  };
  replace("(64 0 0) (64 0 64) (64 64 0)", "(64 0 0) (64 0 64) (96 64 0)");
  if (kind == 1)
    replace("triangle_tags {", "flags 1 triangle_tags {");
  if (kind == 2)
    replace(
      "triangle_tags {",
      "allowed_verts { 10 \"0 -1 -1 -1 -1 -1 -1 -1 -1 -1\" } triangle_tags {");
  if (kind == 3)
    replace("triangle_tags {\nrow0 \"0 ", "triangle_tags {\nrow0 \"1 ");
  if (kind == 4)
    replace("triangle_tags {", "future_surface 1 triangle_tags {");
  if (kind == 5)
    replace(
      "alphas { // keep original row spelling\nrow0",
      "alphas { // keep original row spelling\nrow9");
  if (kind == 6)
    replace("dispinfo {", "point_data { numpts 4 point0 \"0 0 64\" } dispinfo {");
  if (kind == 7)
    replace("triangle_tags {", "offset_normals { row0 \"bad\" } triangle_tags {");
  if (kind == 10)
    replace("formatversion 100", "formatversion 101");
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "convex-metadata.vmf";
  std::filesystem::create_directories(input.parent_path());
  writeBinary(input, source);
  if (kind == 5)
  {
    // This malformed alpha row is refused by native loading itself. Use its
    // public Result API, not MapFixture::load's successful-load contract. This
    // is an upstream refusal, not evidence of a live Ground branch being reached.
    auto loaderFixture = MapFixture{};
    auto& loaderContext = loaderFixture.create();
    const auto loaded = Map::loadMap(
      {},
      DefaultGameInfo,
      DefaultGameInfo.gamePathPreference.defaultValue,
      MapFormat::SourceVMF,
      vm::bbox3d{4096},
      input,
      loaderContext.taskManager(),
      loaderContext.resourceManager(),
      loaderContext.logger());
    REQUIRE(loaded.is_error());
    CHECK(readBinary(input) == source);
    return;
  }
  auto fixture = MapFixture{};
  auto& map = fixture.load(
    input,
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  auto& node = creationBrush(map);
  const auto top = node.brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(top);
  REQUIRE(node.brush().face(*top).sourceDisplacement());
  const auto count = map.modificationCount();
  const auto undo = map.undoCommandName();
  const auto ray = vm::ray3d{{32, 32, 192}, {0, 0, -1}};
  const auto result = sourcePropGroundSupport(map, ray, vm::bbox3d{8});
  if (kind == 0 && source_prop_ground_math::compiledForAuditedPlatform())
  {
    REQUIRE(
      map.vmfScene()->registeredTranslatedOriginalDisplacementGroundBinding(node, *top));
    REQUIRE(result);
    CHECK(result->position == vm::vec3d{32, 32, 72});
  }
  else
    CHECK_FALSE(result);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == source);
  CHECK(map.modificationCount() == count);
  CHECK(map.undoCommandName() == undo);
  CHECK(readBinary(input) == source);
}

TEST_CASE(
  "VmfMap world Z Ground actual dyadic native edge Fraction oracle",
  "[vmf][SourcePropWorldZGround]")
{
  const auto power = GENERATE(size_t{2}, size_t{3}, size_t{4});
  const auto lockUv = GENERATE(false, true);
  const auto oldPlanes = std::array<std::string, 6>{
    "(0 0 0) (0 64 0) (0 0 64)",
    "(64 0 0) (64 0 64) (64 64 0)",
    "(0 0 0) (0 0 64) (64 0 0)",
    "(0 64 0) (64 64 0) (0 64 64)",
    "(0 0 0) (64 0 0) (0 64 0)",
    "(0 0 64) (0 64 64) (64 0 64)"};
  const auto planes = std::array<std::string, 6>{
    "(0 0 0) (0 80 0) (0 0 64)",
    "(160 0 0) (160 0 64) (160 80 0)",
    "(0 0 0) (0 0 64) (160 0 0)",
    "(0 80 0) (160 80 0) (0 80 64)",
    "(0 0 0) (160 0 0) (0 80 0)",
    "(0 0 64) (0 80 64) (160 0 64)"};
  auto source = test::displacementBrushFixture(power);
  for (size_t i = 0; i < planes.size(); ++i)
  {
    const auto at = source.find(oldPlanes[i]);
    REQUIRE(at != std::string::npos);
    source.replace(at, oldPlanes[i].size(), planes[i]);
  }
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "edge.vmf";
  std::filesystem::create_directories(input.parent_path());
  writeBinary(input, source);
  auto fixture = MapFixture{};
  auto& map = fixture.load(
    input,
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}});
  map.setIsCommandCollationEnabled(false);
  auto& node = creationBrush(map);
  const auto top = node.brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(top);
  const auto binding = node.brush().face(*top).lineNumber();
  const auto size = (size_t{1} << power) + 1;
  {
    auto transaction = Transaction{map, "Paint independent edge native profile"};
    selectBrushFaces(map, {BrushFaceHandle{node, *top}});
    for (size_t y = 0; y < size; ++y)
      for (size_t x = 0; x < size; ++x)
        REQUIRE(setSourceDisplacementDistance(
          map, y, x, y == size / 2 && x == size / 2 ? 32.125 : 0.125));
    REQUIRE(transaction.commit());
  }
  // Public native rigid transform, not a synthetic kernel mesh or private field.
  auto frame = vm::mat4x4d::identity();
  frame[0][0] = frame[1][1] = 0.6;
  frame[0][1] = 0.8;
  frame[1][0] = -0.8;
  frame[3][0] = 200;
  frame[3][1] = 100;
  auto candidate = node.brush();
  REQUIRE(
    candidate
      .transform(map.worldBounds(), frame, lockUv, SourceTransformPolicy::ProperRotation)
      .is_success());
  node.setBrush(candidate);
  const auto currentTop = node.brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(currentTop);
  REQUIRE(node.brush().face(*currentTop).lineNumber() == binding);
  REQUIRE(
    map.vmfScene()->registeredWorldZOriginalDisplacementGroundBinding(node, *currentTop));
  const auto& mesh = *node.brush().face(*currentTop).sourceDisplacement();
  // Check EVERY actual native sample before using the independent rational oracle.
  for (size_t y = 0; y < size; ++y)
    for (size_t x = 0; x < size; ++x)
    {
      const auto u = double(x) / double(size - 1);
      const auto v = double(y) / double(size - 1);
      const auto base = vm::vec3d{200 + 96 * u - 64 * v, 100 + 128 * u + 48 * v, 64};
      REQUIRE(mesh.basePositions()[y * size + x] == base);
      REQUIRE(
        mesh.positions()[y * size + x]
        == base + vm::vec3d{0, 0, y == size / 2 && x == size / 2 ? 32.125 : 0.125});
    }
  const auto bytes = map.vmfScene()->serialize(map.worldNode());
  // Exercise the ORIGINAL exact [222,230]x[190,192] footprint at every power.
  // In power3 the certified t=6/12 crossing now keeps its true y=190 equality.
  const auto ray = vm::ray3d{{226, 191, 256}, {0, 0, -1}};
  const auto bounds = vm::bbox3d{{-4, -1, -8}, {4, 1, 16}};
  const auto result = sourcePropGroundSupport(map, ray, bounds);
  if (!source_prop_ground_math::compiledForAuditedPlatform())
  {
    CHECK_FALSE(result);
    return;
  }
  REQUIRE(result);
  // Fraction enumeration over all native triangle/box-edge candidates, not
  // Ground itself. Power2 max=(222,191,3653/40), true origin=3973/40.
  // Power3 max=3461/40, origin=3781/40; same original target, no substitute B.
  constexpr std::array originCeil = {
    0x1.8d4cccccccccdp+6, 0x1.7a1999999999ap+6, 0x1.53b3333333334p+6};
  constexpr std::array budgetFloor = {
    0x1.8d4ccd0ccccccp+6, 0x1.7a1999d999999p+6, 0x1.53b3337333333p+6};
  CHECK(result->position.x() == 226.0);
  CHECK(result->position.y() == 191);
  CHECK(result->position.z() >= originCeil[power - 2]);
  CHECK(result->position.z() <= budgetFloor[power - 2]);
  CHECK(result->position.z() < 104.125); // Not global-peak fallback.
  if (power == 3)
  {
    // Keep the old nearby target as an EXTRA control with exact symmetric
    // centering: rayX225.5 +/-3.5 gives [222,229], with the same true maximum.
    const auto nearby = sourcePropGroundSupport(
      map,
      vm::ray3d{{225.5, 191, 256}, {0, 0, -1}},
      vm::bbox3d{{-3.5, -1, -8}, {3.5, 1, 16}});
    REQUIRE(nearby);
    CHECK(nearby->position.x() == 225.5);
    CHECK(nearby->position.y() == 191);
    CHECK(nearby->position.z() >= originCeil[power - 2]);
    CHECK(nearby->position.z() <= budgetFloor[power - 2]);
    CHECK(nearby->position.z() < 104.125);
  }
  CHECK(map.vmfScene()->serialize(map.worldNode()) == bytes);
  CHECK(readBinary(input) == source);
}
namespace
{
std::string nativeCubeSolid(const size_t id, const int x0)
{
  const auto x1 = std::to_string(x0 + 64);
  const auto x = std::to_string(x0);
  const auto planes = std::array<std::string, 6>{
    "(" + x + " 0 0) (" + x + " 64 0) (" + x + " 0 64)",
    "(" + x1 + " 0 0) (" + x1 + " 0 64) (" + x1 + " 64 0)",
    "(" + x + " 0 0) (" + x + " 0 64) (" + x1 + " 0 0)",
    "(" + x + " 64 0) (" + x1 + " 64 0) (" + x + " 64 64)",
    "(" + x + " 0 0) (" + x1 + " 0 0) (" + x + " 64 0)",
    "(" + x + " 0 64) (" + x + " 64 64) (" + x1 + " 0 64)"};
  auto bytes = "solid { \"id\" \"" + std::to_string(id) + "\"\r\n";
  for (size_t i = 0; i < planes.size(); ++i)
  {
    bytes += "side { \"id\" \"" + std::to_string(id + 1 + i) + "\" \"plane\" \""
             + planes[i]
             + "\" \"material\" \"synthetic/detail\""
               " \"uaxis\" \"[1 0 0 0] 0.25\" \"vaxis\" \"[0 -1 0 0] 0.25\""
               " \"rotation\" \"0\" \"lightmapscale\" \"16\""
               " \"smoothing_groups\" \"0\" }\r\n";
  }
  return bytes + "editor { \"color\" \"0 180 0\" } }\r\n";
}

// Authored world ramp plus a func_detail owning one or two plain solids.
std::string nativeDetailMap(const bool twoSolids)
{
  auto bytes = nativeRamp(false);
  bytes += "entity { \"id\" \"20\" \"classname\" \"func_detail\"\r\n"
           + nativeCubeSolid(21, 128) + (twoSolids ? nativeCubeSolid(28, 256) : "")
           + "editor { \"color\" \"0 180 0\" } }\r\n";
  return bytes;
}

class StructuralCallback : public TagMatcherCallback
{
public:
  size_t selectOption(const std::vector<std::string>&) override { return 0; }
};

BrushNode& brushWithSolidId(Map& map, const std::string& id)
{
  auto* found = static_cast<BrushNode*>(nullptr);
  const auto visit = [&](const auto& self, Node& node) -> void {
    if (
      auto* brush = dynamic_cast<BrushNode*>(&node);
      brush && map.vmfScene()->nativeId(*brush) == id)
    {
      found = brush;
    }
    for (auto* child : node.children())
    {
      self(self, *child);
    }
  };
  visit(visit, map.worldNode());
  REQUIRE(found);
  return *found;
}
} // namespace

TEST_CASE("VmfMap snap vertices edits native brushes", "[vmf]")
{
  using Case = std::tuple<std::string, double>;
  const auto [shape, snapTo] =
    GENERATE(Case{"fractional", 1.0}, Case{"twisted", 1.0}, Case{"twisted", 16.0});
  CAPTURE(shape, snapTo);
  auto original = nativeRamp(shape == "fractional");
  if (shape == "twisted")
  {
    // Rounding these four top vertices leaves them non-coplanar at grid 1, so the
    // snapped top face splits and the edit must allocate a fresh native side.
    const auto from = std::string{"(0 0 32) (0 64 32) (64 0 64)"};
    original.replace(
      original.find(from), from.size(), "(0 0 40.4) (0 64 45.6) (64 0 50.6)");
  }
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "native snap input.vmf";
  writeBinary(input, original);
  const auto config = MapFixtureConfig{.mapFormat = MapFormat::SourceVMF};
  auto fixture = MapFixture{};
  auto& map = fixture.load(input, config);
  auto& node = ramp(map);
  selectNodes(map, {&node});
  REQUIRE(snapVertices(map, snapTo));
  // The saved plane points are exact; vertices are re-derived from those planes.
  const auto snapped = [&](const Brush& brush) {
    const auto onGrid = [&](const vm::vec3d& p, const double tolerance) {
      return vm::squared_length(p - snapTo * vm::round(p / snapTo))
             <= tolerance * tolerance;
    };
    return std::ranges::all_of(
             brush.faces(),
             [&](const auto& face) {
               return std::ranges::all_of(
                 face.points(), [&](const auto& p) { return onGrid(p, 0.0); });
             })
           && std::ranges::all_of(
             brush.vertexPositions(), [&](const auto& v) { return onGrid(v, 1e-9); });
  };
  CHECK(snapped(node.brush()));
  const auto edited = map.vmfScene()->serialize(map.worldNode());
  REQUIRE(edited != original);
  CHECK(nativeFragment(edited, "9") == nativeFragment(original, "9"));
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  map.redoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == edited);
  const auto output = env.dir() / "native snap edited.vmf";
  REQUIRE(map.saveAs(output).is_success());
  auto reopenedFixture = MapFixture{};
  auto& reopened = reopenedFixture.load(output, config);
  CHECK(snapped(ramp(reopened).brush()));
  CHECK(readBinary(input) == original);
}

TEST_CASE("VmfMap make structural returns brush entity solids to world", "[vmf]")
{
  const auto twoSolids = GENERATE(false, true);
  CAPTURE(twoSolids);
  const auto original = nativeDetailMap(twoSolids);
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "native structural input.vmf";
  writeBinary(input, original);
  const auto config = MapFixtureConfig{.mapFormat = MapFormat::SourceVMF};
  auto fixture = MapFixture{};
  auto& map = fixture.load(input, config);
  auto& detail = brushWithSolidId(map, "21");
  REQUIRE(dynamic_cast<EntityNode*>(detail.parent()));
  const auto before = detail.brush();
  selectNodes(map, {&detail});
  REQUIRE(canMakeStructural(map, map.selection().nodes));
  auto callback = StructuralCallback{};
  REQUIRE(makeStructural(map, map.selection().nodes, callback));
  CHECK(detail.parent() == map.worldNode().defaultLayer());
  CHECK(detail.brush() == before);
  const auto edited = map.vmfScene()->serialize(map.worldNode());
  const auto document = VmfDocument::parse(edited);
  // Same solid and side identities, now owned by world; the emptied owner is gone.
  const auto moved = nativeFragment(edited, "21");
  CHECK(moved.find("\"id\" \"22\"") != std::string::npos);
  CHECK(moved.find("\"id\" \"27\"") != std::string::npos);
  const auto world = nativeFragment(edited, "1");
  CHECK(world.find(moved) != std::string::npos);
  CHECK((edited.find("func_detail") != std::string::npos) == twoSolids);
  if (twoSolids)
  {
    CHECK(nativeFragment(edited, "20").find("\"id\" \"28\"") != std::string::npos);
    CHECK(nativeFragment(edited, "20").find("\"id\" \"21\"") == std::string::npos);
  }
  CHECK(nativeFragment(edited, "9") == nativeFragment(original, "9"));
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  map.redoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == edited);
  const auto output = env.dir() / "native structural edited.vmf";
  REQUIRE(map.saveAs(output).is_success());
  auto reopenedFixture = MapFixture{};
  auto& reopened = reopenedFixture.load(output, config);
  auto& reloaded = brushWithSolidId(reopened, "21");
  CHECK(reloaded.parent() == reopened.worldNode().defaultLayer());
  selectNodes(reopened, {&reloaded});
  REQUIRE(translateSelection(reopened, {1, 2, 3}));
  CHECK(readBinary(input) == original);
}
TEST_CASE("VmfMap make structural keeps entity solid polygon caches", "[vmf]")
{
  const auto indexed = GENERATE(false, true);
  const auto whole = GENERATE(false, true);
  CAPTURE(indexed, whole);
  const auto polygon =
    indexed
      ? std::
          string{R"(point_data { numpts 4 point "2 64.00 64 64" point "0 0.00 0 64" point "3 64 0 64" point "1 0 64 64" })"}
      : std::string{
          R"(vertices_plus { v "64.00 64 64" v "64 0 64" v "0.00 0 64" v "0 64 64" })"};
  const auto original = nativePolygonEntity(polygon);
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "cached owner.vmf";
  writeBinary(input, original);
  const auto config =
    MapFixtureConfig{.mapFormat = MapFormat::SourceVMF, .worldBounds = vm::bbox3d{4096}};
  auto fixture = MapFixture{};
  auto& map = fixture.load(input, config);
  auto& owner = nativeNode(map, "10");
  REQUIRE(owner.childCount() == 2);
  const auto children = owner.children();
  auto toMove = whole ? children : std::vector<Node*>{children.front()};
  deselectAll(map);
  selectNodes(map, toMove);
  auto callback = StructuralCallback{};
  REQUIRE(makeStructural(map, map.selection().nodes, callback));
  for (const auto* node : toMove)
  {
    CHECK(node->parent() == map.worldNode().defaultLayer());
  }
  const auto edited = map.vmfScene()->serialize(map.worldNode());
  CHECK((edited.find("func_detail") == std::string::npos) == whole);
  const auto cache = std::string{indexed ? "point_data" : "vertices_plus"};
  const auto world = nativeFragment(edited, "1");
  for (const auto* node : toMove)
  {
    const auto moved = nativeFragment(edited, map.vmfScene()->nativeId(*node));
    CHECK(world.find(moved) != std::string::npos);
    CHECK(moved.find(cache) != std::string::npos);
  }
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  map.redoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == edited);
  const auto output = env.dir() / "cached structural.vmf";
  REQUIRE(map.saveAs(output).is_success());
  auto reopenedFixture = MapFixture{};
  auto& reopened = reopenedFixture.load(output, config);
  deselectAll(reopened);
  selectNodes(reopened, reopened.worldNode().defaultLayer()->children());
  REQUIRE(translateSelection(reopened, {1, 2, 3}));
  CHECK(readBinary(input) == original);
}
TEST_CASE(
  "VmfMap make structural returns in-session brush entity solids to world", "[vmf]")
{
  const auto duplicated = GENERATE(false, true);
  CAPTURE(duplicated);
  const auto original = nativeDetailMap(false);
  auto env = fs::TestEnvironment{};
  const auto input = env.dir() / "native session structural input.vmf";
  writeBinary(input, original);
  const auto config = MapFixtureConfig{.mapFormat = MapFormat::SourceVMF};
  auto fixture = MapFixture{};
  auto& map = fixture.load(input, config);
  auto& detail = brushWithSolidId(map, "21");
  auto* owner = detail.parent();
  auto* session = static_cast<Node*>(nullptr);
  if (duplicated)
  {
    // A duplicated child gets a fresh copy of its owner entity.
    selectNodes(map, {&detail});
    duplicateSelectedNodes(map);
    session = map.selection().nodes.front();
    REQUIRE(session->parent() != owner);
  }
  else
  {
    // As the Surf Ramp Builder does: a fresh brush added to the existing owner.
    auto brush = detail.brush();
    REQUIRE(
      brush
        .transform(map.worldBounds(), vm::translation_matrix(vm::vec3d{0, 128, 0}), false)
        .is_success());
    auto fresh = std::make_unique<BrushNode>(std::move(brush));
    for (const auto& face : fresh->brush().faces())
    {
      face.setFilePosition(0, 0);
    }
    const auto added = addNodes(map, {{owner, {fresh.release()}}});
    REQUIRE(added.size() == 1);
    session = added.front();
    REQUIRE(session->parent() == owner);
  }
  const auto withSession = map.vmfScene()->serialize(map.worldNode());
  const auto sessionId = map.vmfScene()->nativeId(*session);
  deselectAll(map);
  selectNodes(map, {session});
  auto callback = StructuralCallback{};
  REQUIRE(makeStructural(map, map.selection().nodes, callback));
  CHECK(session->parent() == map.worldNode().defaultLayer());
  const auto edited = map.vmfScene()->serialize(map.worldNode());
  const auto world = nativeFragment(edited, "1");
  CHECK(world.find(nativeFragment(edited, sessionId)) != std::string::npos);
  // The original func_detail keeps its own solid either way.
  CHECK(nativeFragment(edited, "20").find("\"id\" \"21\"") != std::string::npos);
  map.undoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == withSession);
  map.redoCommand();
  CHECK(map.vmfScene()->serialize(map.worldNode()) == edited);
  const auto output = env.dir() / "native session structural edited.vmf";
  REQUIRE(map.saveAs(output).is_success());
  auto reopenedFixture = MapFixture{};
  auto& reopened = reopenedFixture.load(output, config);
  CHECK(
    brushWithSolidId(reopened, sessionId).parent()
    == reopened.worldNode().defaultLayer());
  CHECK(readBinary(input) == original);
}
} // namespace tb::mdl

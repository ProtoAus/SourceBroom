/*
 Copyright (C) 2026 ProtoAus
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "SourceDisplacementFixture.h"
#include "fs/TestEnvironment.h"
#include "mdl/BrushBuilder.h"
#include "mdl/BrushFace.h"
#include "mdl/BrushNode.h"
#include "mdl/BrushRendererBrushCache.h"
#include "mdl/EditorContext.h"
#include "mdl/EntityNode.h"
#include "mdl/GroupNode.h"
#include "mdl/Hit.h"
#include "mdl/LayerNode.h"
#include "mdl/Map.h"
#include "mdl/MapFixture.h"
#include "mdl/MapFormat.h"
#include "mdl/Map_Entities.h"
#include "mdl/Map_Geometry.h"
#include "mdl/Map_NativeVisgroups.h"
#include "mdl/Map_Nodes.h"
#include "mdl/Map_Selection.h"
#include "mdl/NodeContents.h"
#include "mdl/PickResult.h"
#include "mdl/SourceDisplacementFixture.h"
#include "mdl/SourceEditorMetadata.h"
#include "mdl/VmfScene.h"

#include "vm/mat.h"
#include "vm/mat_ext.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <limits>
#include <locale>
#include <map>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

namespace tb::mdl
{
namespace
{
std::string fixture(bool ramp = false, std::string attachment = {}, bool hidden = false)
{
  const auto planes = std::array<std::string, 6>{
    "(0 0 0) (0 64 0) (0 0 64)",
    "(64 0 0) (64 0 64) (64 64 0)",
    "(0 0 0) (0 0 64) (64 0 0)",
    "(0 64 0) (64 64 0) (0 64 64)",
    "(0 0 0) (64 0 0) (0 64 0)",
    ramp ? "(0 0 32) (0 64 32) (64 0 64)" : "(0 0 64) (0 64 64) (64 0 64)"};
  auto s = std::string{
    "// public synthetic fixture\r\nversioninfo { \"formatversion\" \"100\" }\r\n"
    "world { \"id\" \"1\" \"classname\" \"worldspawn\"\r\n"};
  if (hidden)
  {
    s += "hidden { ";
  }
  s += "solid { \"id\" \"2\"\r\n";
  for (size_t i = 0; i < planes.size(); ++i)
  {
    s += "side { \"id\" \"" + std::to_string(i + 3) + "\" \"plane\" \"" + planes[i]
      + "\" \"material\" \"synthetic/grid\" \"uaxis\" \"[1 0 0 0.1] 0.25\""
        " \"vaxis\" \"[0 -1 0 0] 0.25\" \"rotation\" \"0\" \"lightmapscale\" \"16\" ";
    if (i == 5)
    {
      s += attachment;
    }
    s += "}\r\n";
  }
  s += "}\r\n";
  if (hidden)
  {
    s += "}\r\n";
  }
  s +=
    "editor { \"color\" \"0 128 255\" } }\r\n"
    "entity { \"id\" \"9\" \"classname\" \"info_target\" \"origin\" \"8 16 24\""
    " \"targetname\" \"marker\" }\r\n";
  return s;
}
std::string brushEntityFixture()
{
  auto source = fixture(
    false, "vertices_plus { v \"0 0 64\" v \"0 64 64\" v \"64 64 64\" v \"64 0 64\" }");
  const auto worldHeader =
    std::string{"world { \"id\" \"1\" \"classname\" \"worldspawn\""};
  const auto at = source.find(worldHeader);
  source.replace(
    at, worldHeader.size(), "entity { \"id\" \"1\" \"classname\" \"func_detail\"");
  const auto solidStart = source.find("solid { \"id\" \"2\"");
  const auto solidEnd = source.find("editor { \"color\"", solidStart);
  auto second = source.substr(solidStart, solidEnd - solidStart);
  for (auto id = 2; id <= 8; ++id)
  {
    const auto oldId = "\"id\" \"" + std::to_string(id) + "\"";
    second.replace(
      second.find(oldId), oldId.size(), "\"id\" \"" + std::to_string(id + 20) + "\"");
  }
  source.insert(solidEnd, second);
  source += "world { \"id\" \"100\" \"classname\" \"worldspawn\" }\r\n";
  return source;
}
BrushNode& brush(WorldNode& world)
{
  return *dynamic_cast<BrushNode*>(world.defaultLayer()->children().at(0));
}
void translate(BrushNode& node)
{
  auto b = node.brush();
  REQUIRE(b.transform(vm::bbox3d{4096}, vm::translation_matrix(vm::vec3d{16, 8, 4}), true)
            .is_success());
  node.setBrush(std::move(b));
}
} // namespace

TEST_CASE(
  "VmfScene plane text preserves classic precision and exact edit bytes",
  "[vmf][SourcePlaneText]")
{
  const auto comma = GENERATE(false, true);
  const auto delta = GENERATE(
    vm::vec3d{0, 0, 0},
    vm::vec3d{16, 8, 4},
    vm::vec3d{0.1, -0.2, 0.0000001},
    vm::vec3d{-128.125, 8.333333333333333, -0.00001},
    vm::vec3d{1024.0000001, -512.123456789, 0.0001});
  CAPTURE(comma, delta);
  struct CommaPunct : std::numpunct<char>
  {
    char do_decimal_point() const override { return ','; }
    char do_thousands_sep() const override { return '.'; }
    std::string do_grouping() const override { return "\3"; }
  };
  struct RestoreLocale
  {
    std::locale previous;
    ~RestoreLocale() { std::locale::global(previous); }
  } restore{std::locale{}};
  if (comma)
  {
    std::locale::global(std::locale{std::locale::classic(), new CommaPunct{}});
  }
  const auto legacyNumber = [](const double value) {
    auto stream = std::ostringstream{};
    stream.imbue(std::locale::classic());
    stream << std::setprecision(std::numeric_limits<double>::max_digits10) << value;
    return stream.str();
  };
  const auto legacyPlane = [&](const BrushFace& face) {
    auto out = std::string{};
    for (const auto& point : face.points())
    {
      if (!out.empty())
      {
        out += ' ';
      }
      out += '(' + legacyNumber(point.x()) + ' ' + legacyNumber(point.y()) + ' '
             + legacyNumber(point.z()) + ')';
    }
    return out;
  };
  const auto bounds = vm::bbox3d{4096};
  auto bytes = fixture();
  bytes.replace(bytes.find("(0 0 0)"), 7, "(-0.000 0e+0 -0)");
  auto scene = VmfScene::read(bytes, bounds);
  auto& node = brush(scene.world());
  const auto original = node.brush();
  auto changed = original;
  REQUIRE(changed.transform(bounds, vm::translation_matrix(delta), false).is_success());
  auto expectedEdits = std::vector<VmfValueEdit>{};
  const auto& document = scene.document();
  for (auto i = size_t{0}; i < changed.faceCount(); ++i)
  {
    const auto& face = changed.face(i);
    REQUIRE(face.lineNumber() == original.face(i).lineNumber());
    if (face.points() != original.face(i).points())
    {
      auto found = false;
      for (const auto field : document.entries()[face.lineNumber() - 1].children)
      {
        if (document.decodedKey(field) == "plane")
        {
          REQUIRE_FALSE(found);
          expectedEdits.push_back({field, '"' + legacyPlane(face) + '"'});
          found = true;
        }
      }
      REQUIRE(found);
    }
  }
  const auto contents = NodeContents{changed};
  REQUIRE_NOTHROW(scene.validateContents(node, contents, bounds));
  CHECK(node.brush() == original);
  CHECK(scene.serialize(scene.world()) == bytes);
  node.setBrush(changed);
  const auto saved = scene.serialize(scene.world());
  CHECK(saved == document.serialize(expectedEdits));
  CHECK((saved == bytes) == (delta == vm::vec3d{0, 0, 0}));
  auto parsed = VmfScene::read(saved, bounds);
  REQUIRE(brush(parsed.world()).brush().faceCount() == changed.faceCount());
  for (auto i = size_t{0}; i < changed.faceCount(); ++i)
  {
    CHECK(brush(parsed.world()).brush().face(i).points() == changed.face(i).points());
  }
  node.setBrush(original);
  CHECK(scene.serialize(scene.world()) == bytes);
}

TEST_CASE(
  "VmfScene brush attachment checks preserve edits and restore bytes",
  "[vmf][SourceOpaqueScan]")
{
  const auto cached = GENERATE(false, true);
  const auto kind = GENERATE(0, 1, 2, 3);
  CAPTURE(cached, kind);
  const auto bounds = vm::bbox3d{4096};
  const auto bytes = fixture(
    false,
    cached ? "vertices_plus { v \"0 0 64\" v \"0 64 64\" v \"64 64 64\" v \"64 0 64\" }"
           : "");
  auto scene = VmfScene::read(bytes, bounds);
  auto& node = brush(scene.world());
  const auto original = node.brush();
  auto changed = original;
  if (kind == 1)
  {
    changed.face(changed.faceCount() - 1).setMaterialName("synthetic/changed");
  }
  else if (kind == 2)
  {
    for (auto& face : changed.faces())
    {
      face.setMaterialName("synthetic/changed");
    }
  }
  else if (kind == 3)
  {
    REQUIRE(changed.transform(bounds, vm::translation_matrix(vm::vec3d{16, 8, 4}), true)
              .is_success());
  }
  const auto contents = NodeContents{std::move(changed)};
  const auto& candidate = std::get<Brush>(contents.get());
  for (auto cycle = 0; cycle < 2; ++cycle)
  {
    CAPTURE(cycle);
    REQUIRE_NOTHROW(scene.validateContents(node, contents, bounds));
    CHECK(node.brush() == original);
    CHECK(scene.serialize(scene.world()) == bytes);
    node.setBrush(candidate);
    const auto output = scene.serialize(scene.world());
    CHECK((output == bytes) == (kind == 0));
    auto parsed = VmfScene::read(output, bounds);
    const auto& reloaded = brush(parsed.world()).brush();
    REQUIRE(reloaded.faceCount() == candidate.faceCount());
    for (auto i = size_t{0}; i < candidate.faceCount(); ++i)
    {
      CHECK(reloaded.face(i).points() == candidate.face(i).points());
      CHECK(reloaded.face(i).materialName() == candidate.face(i).materialName());
    }
    node.setBrush(original);
    CHECK(scene.serialize(scene.world()) == bytes);
  }
}

TEST_CASE(
  "VmfScene brush attachment checks retain whole owner refusals",
  "[vmf][SourceOpaqueScan]")
{
  const auto hazard = GENERATE(0, 1, 2);
  const auto cached = GENERATE(false, true);
  CAPTURE(hazard, cached);
  const auto bounds = vm::bbox3d{4096};
  auto bytes = fixture(
    false,
    std::string{
      cached ? "vertices_plus { v \"0 0 64\" v \"0 64 64\" v \"64 64 64\" v \"64 0 64\" }"
             : ""}
      + (hazard == 0 ? " future_attachment { key opaque } " : ""));
  if (hazard != 0)
  {
    const auto anchor = std::string{"solid { \"id\" \"2\""};
    const auto at = bytes.find(anchor);
    REQUIRE(at != std::string::npos);
    bytes.insert(
      at + anchor.size(),
      hazard == 1 ? " future_key opaque " : " future_attachment { key opaque } ");
  }
  auto scene = VmfScene::read(bytes, bounds);
  auto& node = brush(scene.world());
  const auto original = node.brush();
  const auto unchanged = NodeContents{original};
  REQUIRE_NOTHROW(scene.validateContents(node, unchanged, bounds));
  CHECK(scene.serialize(scene.world()) == bytes);
  for (auto kind = 0; kind < 2; ++kind)
  {
    CAPTURE(kind);
    auto changed = original;
    if (kind == 0)
    {
      // The hazard is on the last source side or the solid, not this edited side.
      changed.face(0).setMaterialName("synthetic/changed");
    }
    else
    {
      REQUIRE(changed.transform(bounds, vm::translation_matrix(vm::vec3d{16, 8, 4}), true)
                .is_success());
    }
    const auto contents = NodeContents{std::move(changed)};
    CHECK_THROWS_AS(
      scene.validateContents(node, contents, bounds), std::invalid_argument);
    CHECK(node.brush() == original);
    CHECK(scene.serialize(scene.world()) == bytes);
    node.setBrush(std::get<Brush>(contents.get()));
    CHECK_THROWS_AS(scene.serialize(scene.world()), std::invalid_argument);
    node.setBrush(original);
    CHECK(scene.serialize(scene.world()) == bytes);
    CHECK_NOTHROW(scene.validateContents(node, unchanged, bounds));
  }
}

TEST_CASE(
  "VmfScene candidate clone admission profile",
  "[.][vmf][profiling][SourceCandidateClone]")
{
  const auto precision = GENERATE(-1, 1, 3);
  CAPTURE(precision);
  const auto bounds = vm::bbox3d{4096};
  auto builder = BrushBuilder{MapFormat::Valve, bounds};
  const auto circle = precision < 0 ? CircleShape{EdgeAlignedCircle{4}}
                                    : CircleShape{ScalableCircle{size_t(precision)}};
  const auto shape =
    builder.createCylinder(
      vm::bbox3d{{-64, -64, 0}, {64, 64, 64}}, circle, vm::axis::z, "synthetic/missing")
    | kdl::value();
  REQUIRE(shape.faceCount() >= 6);
  REQUIRE(shape.faceCount() <= 128);
  auto text = std::ostringstream{};
  text.imbue(std::locale::classic());
  text.precision(std::numeric_limits<double>::max_digits10);
  text << "versioninfo { formatversion 100 }\nworld { id 1 classname worldspawn solid { "
          "id 2\n";
  for (auto i = size_t{0}; i < shape.faceCount(); ++i)
  {
    text << "side { id " << i + 3 << " plane \"";
    for (const auto& p : shape.face(i).points())
    {
      text << '(' << p.x() << ' ' << p.y() << ' ' << p.z() << ") ";
    }
    text << "\" material synthetic/missing uaxis \"[1 0 0 0] 1\" "
            "vaxis \"[0 -1 0 0] 1\" rotation 0 lightmapscale 16 }\n";
  }
  text << "} }\n";
  const auto bytes = text.str();
  auto scene = VmfScene::read(bytes, bounds);
  auto& solid = brush(scene.world());
  const auto original = solid.brush();
  REQUIRE(original.faceCount() == shape.faceCount());
  auto replacement = original;
  const auto delta = vm::vec3d{1, 2, 4};
  REQUIRE(
    replacement.transform(bounds, vm::translation_matrix(delta), true).is_success());
  const auto contents = NodeContents{std::move(replacement)};
  const auto& candidate = std::get<Brush>(contents.get());
  REQUIRE(candidate != original);
  for (auto i = size_t{0}; i < original.faceCount(); ++i)
  {
    CHECK(candidate.face(i).lineNumber() == original.face(i).lineNumber());
    for (auto j = size_t{0}; j < 3; ++j)
    {
      CHECK(candidate.face(i).points()[j] == original.face(i).points()[j] + delta);
    }
  }
  REQUIRE_NOTHROW(scene.validateContents(solid, contents, bounds));
  constexpr auto iterations = size_t{1000};
  auto checksum = size_t{0};
  const auto legacyStart = std::chrono::steady_clock::now();
  for (auto i = size_t{0}; i < iterations; ++i)
  {
    // Fixed legacy construction control remains identical in both test binaries.
    auto old = std::unique_ptr<BrushNode>{static_cast<BrushNode*>(solid.clone(bounds))};
    old->setBrush(candidate);
    checksum += old->brush().faceCount();
  }
  const auto legacyEnd = std::chrono::steady_clock::now();
  const auto admissionStart = std::chrono::steady_clock::now();
  for (auto i = size_t{0}; i < iterations; ++i)
  {
    REQUIRE_NOTHROW(scene.validateContents(solid, contents, bounds));
  }
  const auto admissionEnd = std::chrono::steady_clock::now();
  CHECK(checksum == iterations * candidate.faceCount());
  CHECK(solid.brush() == original);
  CHECK(scene.serialize(scene.world()) == bytes);
  std::cout
    << "A577_NATIVE_ADMISSION faces=" << original.faceCount()
    << " iterations=" << iterations << " legacy_clone_set_ms="
    << std::chrono::duration<double, std::milli>{legacyEnd - legacyStart}.count()
    << " admission_ms="
    << std::chrono::duration<double, std::milli>{admissionEnd - admissionStart}.count()
    << " exact_original_bytes=1 live_brush_unchanged=1 same_candidate=1\n";
}

TEST_CASE("VmfScene content admission profiling opt-in", "[.][vmf][profiling]")
{
  const auto bounds = vm::bbox3d{4096};
  auto bytes = fixture(
    false, "vertices_plus { v \"0 0 64\" v \"0 64 64\" v \"64 64 64\" v \"64 0 64\" }");
  constexpr auto extras = 16384;
  for (auto i = 0; i < extras; ++i)
  {
    bytes += "entity { id " + std::to_string(i + 100)
             + " classname info_target origin \"0 0 0\" }\n";
  }
  auto scene = VmfScene::read(bytes, bounds);
  auto& solid = brush(scene.world());
  auto candidate = solid.brush();
  REQUIRE(candidate.transform(bounds, vm::translation_matrix(vm::vec3d{1, 0, 0}), true)
            .is_success());
  const auto contents = NodeContents{std::move(candidate)};
  const auto start = std::chrono::steady_clock::now();
  for (auto i = 0; i < 24; ++i)
  {
    REQUIRE_NOTHROW(scene.validateContents(solid, contents, bounds));
  }
  const auto brushEnd = std::chrono::steady_clock::now();
  auto* entity =
    dynamic_cast<EntityNode*>(scene.world().defaultLayer()->children().at(1));
  REQUIRE(entity);
  auto point = entity->entity();
  point.addOrUpdateProperty("origin", "9 16 24");
  const auto pointContents = NodeContents{std::move(point)};
  const auto pointStart = std::chrono::steady_clock::now();
  for (auto i = 0; i < 24; ++i)
  {
    REQUIRE_NOTHROW(scene.validateContents(*entity, pointContents, bounds));
  }
  const auto pointEnd = std::chrono::steady_clock::now();
  CHECK(scene.serialize(scene.world()) == bytes);
  std::cout << "Native content admission: " << extras << " unrelated points, 24 brush "
            << std::chrono::duration<double, std::milli>{brushEnd - start}.count()
            << "ms, 24 point "
            << std::chrono::duration<double, std::milli>{pointEnd - pointStart}.count()
            << "ms, unchanged_native_bytes=1\n";
}

TEST_CASE("VmfScene combined visgroup observations match independent traversal", "[vmf]")
{
  const auto bounds = vm::bbox3d{4096};
  const auto preview = GENERATE(false, true);
  const auto hidden = GENERATE(false, true);
  CAPTURE(preview, hidden);
  const auto source = fixture(false, {}, hidden);
  auto scene = preview ? VmfScene::readReadOnlyPreview(source, bounds)
                       : VmfScene::read(source, bounds);
  const auto compare = [&](const VmfScene& owner, const WorldNode& observed) {
    // Independent legacy reference: make a snapshot, index active identities,
    // then traverse the requested live tree without using its binding index.
    auto expected = NativeVisgroupView{owner.visgroups(), {}};
    if (owner.isReadOnlyPreview())
    {
      expected.metadata.refusalReason =
        "Visgroup authoring is unavailable in read-only VMF preview";
    }
    auto indices = std::map<NativeVisgroupMemberId, size_t>{};
    for (const auto& member : expected.metadata.members)
    {
      if (member.active && member.projected)
      {
        indices.emplace(member.id, expected.members.size());
      }
      expected.members.push_back({member.id, {}, {}});
    }
    const auto visit = [&](auto&& self, const Node& node) -> void {
      if (const auto id = owner.registeredVisgroupMember(node))
      {
        if (const auto found = indices.find(*id); found != indices.end())
        {
          auto& row = expected.members[found->second];
          row.effectiveNativeVisibility = node.effectiveNativeVisibility();
          row.sessionVisible = node.sessionVisible();
        }
      }
      for (const auto* child : node.children())
      {
        self(self, *child);
      }
    };
    visit(visit, observed);
    const auto actual = owner.visgroupView(observed);
    CHECK(actual.metadata.records == expected.metadata.records);
    CHECK(actual.metadata.members == expected.metadata.members);
    CHECK(actual.metadata.refusalReason == expected.metadata.refusalReason);
    CHECK(actual.metadata.revision == expected.metadata.revision);
    REQUIRE(actual.members.size() == expected.members.size());
    for (size_t i = 0; i < actual.members.size(); ++i)
    {
      CHECK(actual.members[i].id == expected.members[i].id);
      CHECK(
        actual.members[i].effectiveNativeVisibility
        == expected.members[i].effectiveNativeVisibility);
      CHECK(actual.members[i].sessionVisible == expected.members[i].sessionVisible);
    }
  };
  compare(scene, scene.world());
  auto& solid = brush(scene.world());
  const auto session = solid.visibilityState();
  solid.setVisibilityState(VisibilityState::Hidden);
  compare(scene, scene.world());
  solid.setVisibilityState(session);
  const auto native = solid.nativeVisibility();
  solid.setNativeVisibility({native.wrapper, !native.manual, native.automatic});
  compare(scene, scene.world()); // A refused context is still display-only.
  solid.setNativeVisibility(native);
  auto foreign = VmfScene::read(source, bounds);
  compare(scene, foreign.world());
  const auto foreignView = scene.visgroupView(foreign.world());
  for (const auto& member : foreignView.members)
  {
    CHECK_FALSE(member.effectiveNativeVisibility);
    CHECK_FALSE(member.sessionVisible);
  }
  if (!preview && !hidden)
  {
    auto clone = std::unique_ptr<BrushNode>{static_cast<BrushNode*>(solid.clone(bounds))};
    auto* added = clone.get();
    auto* parent = scene.world().defaultLayer();
    scene.registerAdditions({added}, true, parent);
    parent->addChild(clone.release());
    compare(scene, scene.world());
    parent->removeChild(added);
    auto detached = std::unique_ptr<Node>{added};
    CHECK_THROWS_AS(scene.visgroups(), std::invalid_argument);
    CHECK_THROWS_AS(scene.visgroupView(scene.world()), std::invalid_argument);
    parent->addChild(detached.release());
    compare(scene, scene.world());
    const auto ticket = scene.prepareRemoval({added});
    parent->removeChild(added);
    auto parked = std::unique_ptr<Node>{added};
    scene.publishRemoval(ticket, {added});
    compare(scene, scene.world()); // Registered parked rows must remain unknown.
    scene.validateActivation(ticket, {{added, parent}});
    parent->addChild(parked.release());
    scene.activateRemoval(ticket, {added});
    compare(scene, scene.world());
  }
  auto moved = std::move(scene);
  auto world = moved.takeWorld();
  compare(moved, *world);
  if (!preview && hidden)
  {
    CHECK(moved.serialize(*world) == source);
  }
}

TEST_CASE("VmfScene scoped validation index never retains live authority", "[vmf]")
{
  const auto bounds = vm::bbox3d{4096};
  const auto bytes = fixture(
    false, "vertices_plus { v \"0 0 64\" v \"0 64 64\" v \"64 64 64\" v \"64 0 64\" }");
  auto scene = VmfScene::read(bytes, bounds);
  auto& original = brush(scene.world());
  auto clone =
    std::unique_ptr<BrushNode>{static_cast<BrushNode*>(original.clone(bounds))};
  auto* copy = clone.get();
  auto* parent = scene.world().defaultLayer();
  scene.registerAdditions({copy}, true, parent);
  parent->addChild(clone.release());
  const auto admitted = scene.serialize(scene.world());
  REQUIRE(scene.serialize(scene.world()) == admitted);

  SECTION("duplicate live bindings after a successful save are still refused")
  {
    const auto binding = copy->lineNumber();
    copy->setFilePosition(original.lineNumber(), 1);
    CHECK_THROWS_AS(scene.serialize(scene.world()), std::invalid_argument);
    copy->setFilePosition(binding, 1);
  }
  SECTION("late side-state failure unwinds the borrowed tree view")
  {
    const auto before = copy->brush();
    auto foreign = before;
    foreign.face(0).setFilePosition(std::numeric_limits<size_t>::max(), 1);
    copy->setBrush(std::move(foreign));
    CHECK_THROWS_AS(scene.serialize(scene.world()), std::invalid_argument);
    copy->setBrush(before);
  }
  SECTION("native visibility is revalidated despite the immutable source index")
  {
    const auto state = copy->nativeVisibility();
    copy->setNativeVisibility({true, true, true});
    CHECK_THROWS_AS(scene.serialize(scene.world()), std::invalid_argument);
    copy->setNativeVisibility(state);
  }
  SECTION("another world's identical source IDs cannot borrow authority")
  {
    auto other = VmfScene::read(bytes, bounds);
    CHECK_THROWS_AS(scene.serialize(other.world()), std::invalid_argument);
  }
  SECTION("scene moves and takeWorld preserve only original index lifetime")
  {
    auto moved = std::move(scene);
    auto world = moved.takeWorld();
    CHECK(moved.serialize(*world) == admitted);
    CHECK_NOTHROW(moved.validateContents(*copy, NodeContents{copy->brush()}, bounds));
    return;
  }
  SECTION("move assignment discards the destination's immutable source index")
  {
    auto world = scene.takeWorld();
    auto destination = VmfScene::read(fixture(false, "future { tag opaque }"), bounds);
    destination = std::move(scene);
    CHECK(destination.serialize(*world) == admitted);
    CHECK_NOTHROW(
      destination.validateContents(*copy, NodeContents{copy->brush()}, bounds));
    auto malformed = copy->brush();
    malformed.face(0).setFilePosition(std::numeric_limits<size_t>::max(), 1);
    CHECK_THROWS_AS(
      destination.validateContents(*copy, NodeContents{std::move(malformed)}, bounds),
      std::invalid_argument);
    CHECK(destination.serialize(*world) == admitted);
    return;
  }
  SECTION("positive content admission never caches a later visibility decision")
  {
    CHECK_NOTHROW(scene.validateContents(*copy, NodeContents{copy->brush()}, bounds));
    const auto visible = copy->nativeVisibility();
    copy->setNativeVisibility({false, true, false});
    CHECK_THROWS_AS(
      scene.validateContents(*copy, NodeContents{copy->brush()}, bounds),
      std::invalid_argument);
    copy->setNativeVisibility(visible);
  }
  // Public validation outside serialization must build its own fresh live
  // index, including after a refusal in the middle of a prior serialization.
  CHECK_NOTHROW(scene.validateContents(*copy, NodeContents{copy->brush()}, bounds));
  CHECK(scene.serialize(scene.world()) == admitted);
}

TEST_CASE(
  "VmfScene unchanged geometry still emits native side association changes", "[vmf]")
{
  const auto historical = GENERATE(false, true);
  const auto referenced = GENERATE(false, true);
  CAPTURE(historical, referenced);
  const auto bounds = vm::bbox3d{4096};
  auto bytes = fixture();
  if (referenced)
  {
    bytes +=
      "entity { id 50 classname info_overlay sides \"3\" material \"synthetic/grid\" }\n";
  }
  auto scene = VmfScene::read(bytes, bounds);
  auto& solid = brush(scene.world());
  if (historical)
  {
    auto admission =
      std::vector<std::pair<Node*, NodeContents>>{{&solid, NodeContents{solid.brush()}}};
    REQUIRE_NOTHROW(scene.registerBrushEdits(admission, bounds));
  }
  REQUIRE(scene.serialize(scene.world()) == bytes);
  auto changed = solid.brush();
  const auto first = changed.face(0).lineNumber();
  const auto second = changed.face(1).lineNumber();
  changed.face(0).setFilePosition(second, 1);
  changed.face(1).setFilePosition(first, 1);
  solid.setBrush(std::move(changed));
  if (referenced)
  {
    CHECK_THROWS_AS(scene.serialize(scene.world()), std::invalid_argument);
  }
  else
  {
    const auto saved = scene.serialize(scene.world());
    CHECK(saved != bytes);
    auto reopened = VmfScene::read(saved, bounds);
    CHECK(reopened.serialize(reopened.world()) == saved);
  }
}

TEST_CASE("VmfScene repeated member observations revalidate live side authority", "[vmf]")
{
  const auto source = fixture(
    false, "vertices_plus { v \"0 0 64\" v \"0 64 64\" v \"64 64 64\" v \"64 0 64\" }");
  const auto bounds = vm::bbox3d{4096};
  auto scene = VmfScene::read(source, bounds);
  auto& solid = brush(scene.world());
  const auto original = solid.brush();
  const auto id = scene.registeredVisgroupMember(solid);
  REQUIRE(id);
  const auto editable = [&] {
    const auto view = scene.visgroupView(scene.world());
    const auto member =
      std::ranges::find(view.metadata.members, *id, &NativeVisgroupMember::id);
    REQUIRE(member != view.metadata.members.end());
    return member->editable;
  };
  REQUIRE(editable());
  REQUIRE(editable()); // Warm immutable syntax and geometry proofs.
  auto changed = original;
  changed.face(0).setFilePosition(std::numeric_limits<size_t>::max(), 1);
  solid.setBrush(changed);
  CHECK_FALSE(editable());
  CHECK_THROWS_AS(scene.serialize(scene.world()), std::invalid_argument);
  solid.setBrush(original);
  CHECK(editable());
  const auto visibility = solid.nativeVisibility();
  solid.setNativeVisibility({false, true, false});
  CHECK_FALSE(editable());
  solid.setNativeVisibility(visibility);
  CHECK(editable());
  CHECK(scene.serialize(scene.world()) == source);
}

TEST_CASE("VmfScene brush-entity ownership observations stay fresh", "[vmf]")
{
  const auto source = brushEntityFixture();
  const auto bounds = vm::bbox3d{4096};
  auto scene = VmfScene::read(source, bounds);
  auto* owner = static_cast<EntityNode*>(nullptr);
  for (auto* node : scene.world().defaultLayer()->children())
  {
    if (auto* entity = dynamic_cast<EntityNode*>(node); entity && entity->hasChildren())
    {
      owner = entity;
    }
  }
  REQUIRE(owner);
  REQUIRE(owner->children().size() == 2);
  auto* first = dynamic_cast<BrushNode*>(owner->children()[0]);
  auto* second = dynamic_cast<BrushNode*>(owner->children()[1]);
  REQUIRE(first);
  REQUIRE(second);
  const auto original = first->brush();
  const auto firstId = scene.registeredVisgroupMember(*first);
  const auto secondId = scene.registeredVisgroupMember(*second);
  REQUIRE(firstId);
  REQUIRE(secondId);
  const auto editable = [&](const NativeVisgroupMemberId id) {
    const auto view = scene.visgroupView(scene.world());
    const auto found =
      std::ranges::find(view.metadata.members, id, &NativeVisgroupMember::id);
    REQUIRE(found != view.metadata.members.end());
    return found->editable;
  };
  REQUIRE(editable(*firstId));
  REQUIRE(editable(*secondId));
  const auto warmed = scene.visgroupView(scene.world());
  CHECK(scene.visgroupView(scene.world()).metadata.members == warmed.metadata.members);
  auto changed = original;
  changed.face(0).setFilePosition(std::numeric_limits<size_t>::max(), 1);
  first->setBrush(changed);
  CHECK_FALSE(editable(*firstId));
  CHECK(editable(*secondId)); // A bad sibling must not become blanket owner refusal.
  CHECK_THROWS_AS(scene.serialize(scene.world()), std::invalid_argument);
  first->setBrush(original);
  CHECK(editable(*firstId));
  CHECK(editable(*secondId));
  CHECK(scene.visgroupView(scene.world()).metadata.members == warmed.metadata.members);
  changed = original;
  REQUIRE(changed.transform(bounds, vm::translation_matrix(vm::vec3d{8, 0, 0}), true)
            .is_success());
  REQUIRE_NOTHROW(scene.validateContents(*first, NodeContents{changed}, bounds));
  first->setBrush(std::move(changed));
  CHECK(editable(*firstId));
  CHECK(editable(*secondId));
  const auto saved = scene.serialize(scene.world());
  CHECK(saved != source);
  auto reopened = VmfScene::read(saved, bounds);
  CHECK(reopened.serialize(reopened.world()) == saved);
  first->setBrush(original);
  CHECK(scene.serialize(scene.world()) == source);
  auto preview = VmfScene::readReadOnlyPreview(source, bounds);
  CHECK_FALSE(preview.visgroupView(preview.world()).metadata.refusalReason.empty());
}

TEST_CASE(
  "VmfScene brush-entity ownership observation profiling opt-in", "[.][vmf][profiling]")
{
  const auto bounds = vm::bbox3d{4096};
  const auto source = brushEntityFixture();
  auto scene = VmfScene::read(source, bounds);
  const auto expected = scene.visgroupView(scene.world()).metadata.members;
  const auto start = std::chrono::steady_clock::now();
  for (auto i = 0; i < 512; ++i)
  {
    CHECK(scene.visgroupView(scene.world()).metadata.members == expected);
  }
  const auto end = std::chrono::steady_clock::now();
  CHECK(scene.serialize(scene.world()) == source);
  std::cout << "Native brush-entity ownership: 512 two-child observations "
            << std::chrono::duration<double, std::milli>{end - start}.count()
            << "ms, unchanged_native_bytes=1\n";
}

TEST_CASE("VmfScene raw geometry proof never exempts opaque source or layout", "[vmf]")
{
  const auto fault = GENERATE(0, 1, 2);
  const auto cache = std::string{
    "vertices_plus { v \"0 0 64\" v \"0 64 64\" v \"64 64 64\" v \"64 0 64\" }"};
  const auto extra = std::array<std::string, 3>{
    "future { vertex 1 }",
    "editor { point_data { numpts 0 } }",
    "editor { opaque_geometry { sides 3 } }"};
  const auto bytes = fixture(false, cache + extra[fault]);
  const auto bounds = vm::bbox3d{4096};
  auto scene = VmfScene::read(bytes, bounds);
  auto& solid = brush(scene.world());
  for (size_t i = 0; i < 3; ++i)
  {
    CHECK_THROWS_AS(
      scene.validateClipContents(solid, NodeContents{solid.brush()}, bounds),
      std::invalid_argument);
    CHECK(scene.serialize(scene.world()) == bytes);
  }
}

// Installed maps are explicit read-only inputs, never public regression fixtures.
TEST_CASE("VmfScene native brush edit opt-in", "[.][vmf][installed]")
{
  const auto* input = std::getenv("SOURCEBROOM_NATIVE_EDIT_INPUT");
  const auto* requestedEntry = std::getenv("SOURCEBROOM_NATIVE_EDIT_ENTRY");
  REQUIRE(input);
  REQUIRE(requestedEntry);
  auto stream = std::ifstream{input, std::ios::binary};
  REQUIRE(stream.good());
  const auto original =
    std::string{std::istreambuf_iterator<char>{stream}, std::istreambuf_iterator<char>{}};
  const auto entry = static_cast<VmfEntryId>(std::stoull(requestedEntry));
  const auto bounds = vm::bbox3d{VmfScene::PreviewWorldExtent};
  auto scene = VmfScene::read(original, bounds);
  REQUIRE(entry < scene.document().entries().size());
  CHECK(scene.serialize(scene.world()) == original);

  auto schema = std::string{};
  const auto describe =
    [&](const auto& self, const VmfEntryId id, const size_t depth) -> void {
    const auto& native = scene.document().entries()[id];
    schema += std::string(depth, ' ')
              + std::string{scene.document().tokenContents(native.key)}
              + (native.isBlock() ? " {\\n" : "\\n");
    if (native.isBlock())
    {
      for (const auto child : native.children)
      {
        self(self, child, depth + 1);
      }
    }
  };
  describe(describe, entry, 0);
  INFO("Requested native entry schema:\\n" << schema);
  auto* selected = static_cast<BrushNode*>(nullptr);
  const auto find = [&](const auto& self, Node& node) -> void {
    if (node.lineNumber() == entry + 1)
    {
      selected = dynamic_cast<BrushNode*>(&node);
    }
    for (auto* child : node.children())
    {
      self(self, *child);
    }
  };
  find(find, scene.world());
  REQUIRE(selected);
  const auto before = selected->brush();
  auto moved = before;
  REQUIRE(moved.transform(bounds, vm::translation_matrix(vm::vec3d{16, 8, 4}), true)
            .is_success());
  REQUIRE(moved.bounds() != before.bounds());
  REQUIRE_NOTHROW(scene.validateContents(*selected, NodeContents{moved}, bounds));
  CHECK(selected->brush() == before);
  selected->setBrush(std::move(moved));
  const auto saved = scene.serialize(scene.world());
  REQUIRE(saved != original);
  auto reopened = VmfScene::read(saved, bounds);
  CHECK(reopened.serialize(reopened.world()) == saved);
  selected->setBrush(before);
  CHECK(scene.serialize(scene.world()) == original);
  stream.close();
  auto check = std::ifstream{input, std::ios::binary};
  CHECK(
    std::string{std::istreambuf_iterator<char>{check}, std::istreambuf_iterator<char>{}}
    == original);
}

TEST_CASE("VmfScene polygon caches same-combinatorics edits", "[vmf]")
{
  const auto indexed = GENERATE(false, true);
  const auto cache = indexed
    ? std::string{
        "point_data { \"numpts\" \"4\" "
        "\"point\" \"2 64.00 64 64\" \"point\" \"0 0.00 0 64\" "
        "\"point\" \"3 64 0 64\" \"point\" \"1 0 64 64\" }"}
    : std::string{
        "vertices_plus { \"v\" \"64.00 64 64\" \"v\" \"64 0 64\" "
        "\"v\" \"0.00 0 64\" \"v\" \"0 64 64\" }"};
  const auto withCache = GENERATE(false, true);
  const auto operation = GENERATE(0, 1, 2, 3, 4, 5);
  const auto bounds = vm::bbox3d{4096};
  const auto source = fixture(false, withCache ? cache : "");
  auto scene = VmfScene::read(source, bounds);
  auto& node = brush(scene.world());
  const auto before = node.brush();
  CHECK(scene.serialize(scene.world()) == source);
  auto changed = before;
  if (operation == 0)
  {
    REQUIRE(changed.transform(bounds, vm::translation_matrix(vm::vec3d{16, 8, 4}), true)
              .is_success());
  }
  else if (operation == 1)
  {
    REQUIRE(changed.transform(bounds, vm::rotation_matrix(vm::vec3d{0, 0, 1}, 0.37), true)
              .is_success());
  }
  else if (operation == 2)
  {
    REQUIRE(changed.transform(bounds, vm::scaling_matrix(vm::vec3d{2, 3, 4}), true)
              .is_success());
  }
  else if (operation == 3)
  {
    REQUIRE(
      changed
        .moveBoundary(bounds, *changed.findFace(vm::vec3d{1, 0, 0}), {16, 0, 0}, true)
        .is_success());
    const auto top = *before.findFace(vm::vec3d{0, 0, 1});
    CHECK(changed.face(top).points() == before.face(top).points());
    CHECK(changed.face(top).vertexPositions() != before.face(top).vertexPositions());
  }
  else if (operation == 4)
  {
    changed.face(0).setMaterialName("synthetic/changed");
  }
  else
  {
    auto uv = changed.face(0).uvAttributes();
    uv.offset = uv.offset + vm::vec2f{8, 16};
    REQUIRE(changed.face(0).setUvAttributes(uv).is_success());
  }
  REQUIRE(changed != before);
  REQUIRE_NOTHROW(scene.validateContents(node, NodeContents{changed}, bounds));
  node.setBrush(changed);
  const auto saved = scene.serialize(scene.world());
  REQUIRE(saved != source);
  auto reopened = VmfScene::read(saved, bounds);
  CHECK(reopened.serialize(reopened.world()) == saved);
  auto& reopenedNode = brush(reopened.world());
  auto continued = reopenedNode.brush();
  REQUIRE(continued.transform(bounds, vm::translation_matrix(vm::vec3d{1, 2, 3}), true)
            .is_success());
  REQUIRE(continued != reopenedNode.brush());
  REQUIRE_NOTHROW(
    reopened.validateContents(reopenedNode, NodeContents{continued}, bounds));
  reopenedNode.setBrush(std::move(continued));
  const auto continuedSaved = reopened.serialize(reopened.world());
  REQUIRE(continuedSaved != saved);
  auto continuedReopened = VmfScene::read(continuedSaved, bounds);
  CHECK(continuedReopened.serialize(continuedReopened.world()) == continuedSaved);
  if (withCache && operation == 3)
  {
    CHECK(saved.find("0.00 0 64") != std::string::npos);
    CHECK(saved.find("80 64 64") != std::string::npos);
  }
  if (withCache && operation >= 4)
  {
    CHECK(saved.find(cache) != std::string::npos);
  }
  node.setBrush(before);
  CHECK(scene.serialize(scene.world()) == source);
}

TEST_CASE("VmfScene point_data refuses unsafe cache and topology", "[vmf]")
{
  const auto cache = std::string{
    "point_data { \"numpts\" \"4\" \"point\" \"0 0 0 64\" "
    "\"point\" \"1 0 64 64\" \"point\" \"2 64 64 64\" \"point\" \"3 64 0 64\" }"};
  const auto bounds = vm::bbox3d{4096};
  SECTION("malformed caches remain lossless and guarded")
  {
    const auto fault = GENERATE(0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11);
    auto malformed = cache;
    const auto replace = [&](const std::string& from, const std::string& to) {
      malformed.replace(malformed.find(from), from.size(), to);
    };
    switch (fault)
    {
    case 0:
      replace("numpts\" \"4", "numpts\" \"999999999999999999999999");
      break;
    case 1:
      replace("1 0 64 64", "0 0 64 64");
      break;
    case 2:
      replace("1 0 64 64", "4 0 64 64");
      break;
    case 3:
      replace("1 0 64 64", "1 nan 64 64");
      break;
    case 4:
      replace("1 0 64 64", "1 33 64 64"); // Beyond the quarter vertex gap.
      break;
    case 5:
      malformed += cache;
      break;
    case 6:
      malformed.insert(malformed.size() - 1, "unknown { }");
      break;
    case 7:
      malformed.insert(malformed.size() - 1, "\"numpts\" \"4\"");
      break;
    case 8:
      replace("numpts", "other_count");
      break;
    case 9:
      replace("1 0 64 64", "1 64 64 64");
      replace("2 64 64 64", "2 0 64 64");
      break;
    case 10:
      replace("1 0 64 64", "1 0 64 64 0");
      break;
    case 11:
      replace("1 0 64 64", "1 0 64");
      break;
    }
    const auto source = fixture(false, malformed);
    auto scene = VmfScene::read(source, bounds);
    auto& node = brush(scene.world());
    CHECK_THROWS_AS(scene.validateDuplication({&node}), std::invalid_argument);
    CHECK_THROWS_AS(scene.validateRemoval({&node}), std::invalid_argument);
    auto moved = node.brush();
    REQUIRE(moved.transform(bounds, vm::translation_matrix(vm::vec3d{16, 8, 4}), true)
              .is_success());
    CHECK(scene.serialize(scene.world()) == source);
    if (fault == 4 || fault == 9)
    {
      // Well-formed tuples can move without certifying their geometry.
      CHECK_NOTHROW(scene.validateContents(node, NodeContents{moved}, bounds));
    }
    else
    {
      CHECK_THROWS_AS(
        scene.validateContents(node, NodeContents{moved}, bounds), std::invalid_argument);
    }
    auto reshaped = node.brush();
    REQUIRE(reshaped.transform(bounds, vm::scaling_matrix(vm::vec3d{2, 1, 1}), true)
              .is_success());
    CHECK_THROWS_AS(
      scene.validateContents(node, NodeContents{reshaped}, bounds),
      std::invalid_argument);
    CHECK(scene.serialize(scene.world()) == source);
  }
  SECTION("validated ownership does not relax clipping or reflection")
  {
    auto scene = VmfScene::read(fixture(false, cache), bounds);
    auto& node = brush(scene.world());
    CHECK_NOTHROW(scene.validateDuplication({&node}));
    CHECK_NOTHROW(scene.validateRemoval({&node}));
    auto mirrored = node.brush();
    REQUIRE(mirrored.transform(bounds, vm::scaling_matrix(vm::vec3d{-1, 1, 1}), true)
              .is_success());
    CHECK_THROWS_AS(
      scene.validateContents(node, NodeContents{mirrored}, bounds),
      std::invalid_argument);
    CHECK_THROWS_AS(
      scene.validateClipContents(node, NodeContents{node.brush()}, bounds),
      std::invalid_argument);
  }
  SECTION("combined point_data and displacement translation stages purely")
  {
    const auto source = fixture(false, cache + test::displacementBlock());
    auto scene = VmfScene::read(source, bounds);
    auto& node = brush(scene.world());
    auto moved = node.brush();
    REQUIRE(moved.transform(bounds, vm::translation_matrix(vm::vec3d{16, 8, 4}), true)
              .is_success());
    CHECK_NOTHROW(scene.validateContents(node, NodeContents{moved}, bounds));
    CHECK(scene.serialize(scene.world()) == source);
  }
  SECTION("misplaced cache remains opaque")
  {
    auto source = fixture();
    source.insert(source.find("solid {") + std::string{"solid {"}.size(), cache);
    auto scene = VmfScene::read(source, bounds);
    auto& node = brush(scene.world());
    auto moved = node.brush();
    REQUIRE(moved.transform(bounds, vm::translation_matrix(vm::vec3d{16, 8, 4}), true)
              .is_success());
    CHECK_THROWS_AS(
      scene.validateContents(node, NodeContents{moved}, bounds), std::invalid_argument);
  }
}

TEST_CASE("VmfScene coupled polygon displacement proper similarity", "[vmf]")
{
  const auto schema = GENERATE(0, 1, 2);
  const auto operation = GENERATE(0, 1, 2);
  const auto polygon =
    schema == 0 ? std::string{}
    : schema == 1
      ? std::
          string{R"(point_data { numpts 4 point "2 64.00 64 64" point "0 0.00 0 64" point "3 64 0 64" point "1 0 64 64" })"}
      : std::string{
          R"(vertices_plus { v "64.00 64 64" v "64 0 64" v "0.00 0 64" v "0 64 64" })"};
  auto vectors = std::string{"offsets {\n"};
  for (size_t i = 0; i < 5; ++i)
  {
    vectors += "row" + std::to_string(i) + " \"1.00 2 3  1 2 3  1 2 3  1 2 3  1 2 3\"\n";
  }
  vectors += "}\noffset_normals {\n";
  for (size_t i = 0; i < 5; ++i)
  {
    vectors += "row" + std::to_string(i) + " \"0 0 1  0 0 1  0 0 1  0 0 1  0 0 1\"\n";
  }
  vectors += "}\n";
  auto displacement = test::displacementBlock();
  displacement.insert(displacement.find("normals {"), vectors);
  const auto source = fixture(false, polygon + displacement);
  const auto bounds = vm::bbox3d{4096};
  auto scene = VmfScene::read(source, bounds);
  auto& node = brush(scene.world());
  const auto before = node.brush();
  const auto meshBinding = before.face(*before.findFace(vm::vec3d{0, 0, 1})).lineNumber();
  const auto meshFace = [&](const Brush& value) -> const BrushFace& {
    const auto found =
      std::find_if(value.faces().begin(), value.faces().end(), [&](const auto& face) {
        return face.lineNumber() == meshBinding;
      });
    REQUIRE(found != value.faces().end());
    REQUIRE(found->sourceDisplacement());
    return *found;
  };
  const auto& oldMesh = *meshFace(before).sourceDisplacement();
  const auto transform = operation == 0   ? vm::translation_matrix(vm::vec3d{16, 8, 4})
                         : operation == 1 ? vm::rotation_matrix(vm::vec3d{1, 0, 0}, 0.37)
                                          : vm::scaling_matrix(vm::vec3d{2, 2, 2});
  const auto policy = operation == 0   ? SourceTransformPolicy::TranslationOnly
                      : operation == 1 ? SourceTransformPolicy::ProperRotation
                                       : SourceTransformPolicy::PositiveUniformScale;
  auto changed = before;
  REQUIRE(changed.transform(bounds, transform, true, policy).is_success());
  REQUIRE(changed != before);
  REQUIRE_NOTHROW(scene.validateContents(node, NodeContents{changed}, bounds));
  node.setBrush(changed);
  const auto& mesh = *meshFace(node.brush()).sourceDisplacement();
  REQUIRE(mesh.baseTransformFrom(oldMesh));
  CHECK(*mesh.baseTransformFrom(oldMesh) == transform);
  auto cache = BrushRendererBrushCache{};
  cache.validateVertexCache(node);
  const auto& faces = cache.cachedFacesSortedByMaterial();
  const auto rendered = std::find_if(faces.begin(), faces.end(), [](const auto& face) {
    return bool(face.face->sourceDisplacement());
  });
  REQUIRE(rendered != faces.end());
  const auto linear = vm::slice<3, 3>(transform, 0, 0) / (operation == 2 ? 2.0 : 1.0);
  for (size_t i = 0; i < mesh.positions().size(); ++i)
  {
    CHECK(
      vm::is_equal(mesh.positions()[i], transform * oldMesh.positions()[i], 0.000001));
    CHECK(
      vm::is_equal(
        mesh.basePositions()[i], transform * oldMesh.basePositions()[i], 0.000001));
    CHECK(vm::is_equal(mesh.normals()[i], linear * oldMesh.normals()[i], 0.000001));
    const auto& vertex =
      cache.cachedVertices()[rendered->indexOfFirstVertexRelativeToBrush + i];
    CHECK(
      vm::is_equal(vertex.attr, vm::vec3f{transform * oldMesh.positions()[i]}, 0.0001f));
    CHECK(
      vm::is_equal(vertex.rest.attr, vm::vec3f{linear * oldMesh.normals()[i]}, 0.0001f));
  }
  CHECK(mesh.indices() == oldMesh.indices());
  CHECK(mesh.alphas() == oldMesh.alphas());
  const auto saved = scene.serialize(scene.world());
  REQUIRE(saved != source);
  if (operation == 0)
  {
    auto translatedBlock = displacement;
    translatedBlock.replace(translatedBlock.find("[0 0 64]"), 8, "[16 8 68]");
    CHECK(saved.find(translatedBlock) != std::string::npos);
    if (schema != 0)
    {
      CHECK(saved.find("80 72 68") != std::string::npos);
    }
  }
  auto reopened = VmfScene::read(saved, bounds);
  const auto& emitted = reopened.document();
  auto vectorRows = size_t{0};
  for (const auto& block : emitted.entries())
  {
    const auto name = emitted.tokenContents(block.key);
    if (
      block.isBlock()
      && (name == "normals" || name == "offsets" || name == "offset_normals"))
    {
      for (const auto row : block.children)
      {
        if (emitted.tokenContents(emitted.entries()[row].key) == "row0")
        {
          ++vectorRows;
          auto values = std::istringstream{
            std::string{emitted.tokenContents(*emitted.entries()[row].value)}};
          const auto expected = name == "offsets"
                                  ? vm::slice<3, 3>(transform, 0, 0) * vm::vec3d{1, 2, 3}
                                  : linear * vm::vec3d{0, 0, 1};
          for (size_t i = 0; i < 5; ++i)
          {
            auto x = double{};
            auto y = double{};
            auto z = double{};
            REQUIRE(static_cast<bool>(values >> x >> y >> z));
            CHECK(vm::is_equal(vm::vec3d{x, y, z}, expected, 0.000001));
          }
          values >> std::ws;
          CHECK(values.eof());
        }
      }
    }
  }
  CHECK(vectorRows == 3);
  auto& next = brush(reopened.world());
  const auto& reopenedMesh = *meshFace(next.brush()).sourceDisplacement();
  for (size_t i = 0; i < mesh.positions().size(); ++i)
  {
    CHECK(vm::is_equal(reopenedMesh.positions()[i], mesh.positions()[i], 0.000001));
    CHECK(vm::is_equal(reopenedMesh.normals()[i], mesh.normals()[i], 0.000001));
  }
  auto continued = next.brush();
  REQUIRE(continued
            .transform(
              bounds,
              vm::translation_matrix(vm::vec3d{1, 2, 3}),
              true,
              SourceTransformPolicy::TranslationOnly)
            .is_success());
  REQUIRE(continued != next.brush());
  REQUIRE_NOTHROW(reopened.validateContents(next, NodeContents{continued}, bounds));
  next.setBrush(std::move(continued));
  const auto continuedSaved = reopened.serialize(reopened.world());
  REQUIRE(continuedSaved != saved);
  auto final = VmfScene::read(continuedSaved, bounds);
  CHECK(final.serialize(final.world()) == continuedSaved);
  node.setBrush(before);
  CHECK(scene.serialize(scene.world()) == source);
}

TEST_CASE("VmfScene coupled polygon displacement preserves guard boundaries", "[vmf]")
{
  const auto indexed = GENERATE(false, true);
  const auto fault = GENERATE(0, 1, 2, 3, 4, 5);
  auto polygon =
    indexed
      ? std::
          string{R"(point_data { numpts 4 point "2 64 64 64" point "0 0 0 64" point "3 64 0 64" point "1 0 64 64" })"}
      : std::string{
          R"(vertices_plus { v "64 64 64" v "64 0 64" v "0 0 64" v "0 64 64" })"};
  if (fault == 2)
  {
    // Beyond the quarter-gap correspondence bound.
    polygon.replace(polygon.find("0 64 64"), 7, "33 64 64");
  }
  auto source = fixture(
    false,
    polygon + test::displacementBlock()
      + (fault == 4 ? "future_attachment { value opaque }" : ""));
  if (fault == 3)
  {
    source.insert(
      source.find("solid {") + std::string{"solid {"}.size(), test::displacementBlock());
  }
  if (fault == 5)
  {
    source += R"(entity { id 20 classname info_overlay sides "8" })";
  }
  const auto bounds = vm::bbox3d{4096};
  auto scene = VmfScene::read(source, bounds);
  auto& node = brush(scene.world());
  const auto before = node.brush();
  const auto top = *before.findFace(vm::vec3d{0, 0, 1});
  REQUIRE(before.face(top).sourceDisplacement());
  auto candidate = before;
  const auto delta = fault < 2 ? vm::vec3d{0.00000001, 0, 0} : vm::vec3d{16, 8, 4};
  if (fault == 0)
  {
    candidate.face(top).setSourceDisplacement(
      before.face(top).sourceDisplacement()->translated(delta));
  }
  else
  {
    REQUIRE(candidate
              .transform(
                bounds,
                vm::translation_matrix(delta),
                true,
                SourceTransformPolicy::TranslationOnly)
              .is_success());
    if (fault == 1)
    {
      candidate.face(top).setSourceDisplacement(*before.face(top).sourceDisplacement());
    }
  }
  REQUIRE(candidate != before);
  if (fault == 2)
  {
    CHECK_NOTHROW(scene.validateContents(node, NodeContents{candidate}, bounds));
  }
  else
  {
    CHECK_THROWS_AS(
      scene.validateContents(node, NodeContents{candidate}, bounds),
      std::invalid_argument);
  }
  CHECK(node.brush() == before);
  CHECK(scene.serialize(scene.world()) == source);
}

TEST_CASE("VmfScene vertices_plus strict schema and operation guards", "[vmf]")
{
  const auto cache = std::string{
    R"(vertices_plus { "v" "0 0 64" "v" "0 64 64" "v" "64 64 64" "v" "64 0 64" })"};
  const auto bounds = vm::bbox3d{4096};
  SECTION("malformed and mixed caches preserve bytes but refuse edits")
  {
    const auto fault = GENERATE(0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11);
    auto malformed = cache;
    const auto replace = [&](const std::string& from, const std::string& to) {
      malformed.replace(malformed.find(from), from.size(), to);
    };
    switch (fault)
    {
    case 0:
      replace("0 64 64", "nan 64 64");
      break;
    case 1:
      replace("0 64 64", "0 0 64");
      break;
    case 2:
      replace("0 64 64", "33 64 64"); // Beyond the quarter vertex gap.
      break;
    case 3:
      replace("0 64 64", "0 64");
      break;
    case 4:
      replace("0 64 64", "0 64 64 0");
      break;
    case 5:
      malformed = R"(vertices_plus { v "0 0 64" v "64 64 64" v "0 64 64" v "64 0 64" })";
      break;
    case 6:
      malformed += cache;
      break;
    case 7:
      malformed.insert(malformed.size() - 1, "numpts 4");
      break;
    case 8:
      replace("\"v\" \"0 64 64\"", "v { }");
      break;
    case 9:
      replace("\"v\" \"0 64 64\"", "");
      break;
    case 10:
      malformed.insert(malformed.size() - 1, "v \"0 0 64\"");
      break;
    case 11:
      malformed +=
        R"(point_data { numpts 4 point "0 0 0 64" point "1 0 64 64" point "2 64 64 64" point "3 64 0 64" })";
      break;
    }
    const auto source = fixture(false, malformed);
    auto scene = VmfScene::read(source, bounds);
    auto& node = brush(scene.world());
    CHECK_THROWS_AS(scene.validateDuplication({&node}), std::invalid_argument);
    CHECK_THROWS_AS(scene.validateRemoval({&node}), std::invalid_argument);
    auto moved = node.brush();
    REQUIRE(moved.transform(bounds, vm::translation_matrix(vm::vec3d{16, 8, 4}), true)
              .is_success());
    CHECK(scene.serialize(scene.world()) == source);
    if (fault == 1 || fault == 2 || fault == 5 || fault == 9 || fault == 10)
    {
      // Preserve even stale/redundant tuples under an exact carry, not a repair.
      CHECK_NOTHROW(scene.validateContents(node, NodeContents{moved}, bounds));
    }
    else
    {
      CHECK_THROWS_AS(
        scene.validateContents(node, NodeContents{moved}, bounds), std::invalid_argument);
    }
    auto reshaped = node.brush();
    REQUIRE(reshaped.transform(bounds, vm::scaling_matrix(vm::vec3d{2, 1, 1}), true)
              .is_success());
    CHECK_THROWS_AS(
      scene.validateContents(node, NodeContents{reshaped}, bounds),
      std::invalid_argument);
    CHECK(scene.serialize(scene.world()) == source);
  }
  SECTION("changed vertex cardinality refuses before dispatch")
  {
    auto scene = VmfScene::read(fixture(false, cache), bounds);
    auto& node = brush(scene.world());
    auto changed = node.brush();
    REQUIRE(changed.removeVertices(bounds, {{64, 64, 64}}).is_success());
    REQUIRE(changed.vertexCount() != node.brush().vertexCount());
    CHECK_THROWS_AS(
      scene.validateContents(node, NodeContents{changed}, bounds), std::invalid_argument);
    CHECK(scene.serialize(scene.world()) == fixture(false, cache));
  }
  SECTION("known vertices_plus does not relax other operations")
  {
    const auto attachment = GENERATE(0, 1, 2);
    const auto source = fixture(false, cache + (attachment == 1 ? test::displacementBlock() : attachment == 2 ? "unknown {}" : ""));
    auto scene = VmfScene::read(source, bounds);
    auto& node = brush(scene.world());
    auto moved = node.brush();
    REQUIRE(moved
              .transform(
                bounds,
                attachment == 0 ? vm::scaling_matrix(vm::vec3d{-1, 1, 1})
                                : vm::translation_matrix(vm::vec3d{16, 8, 4}),
                true)
              .is_success());
    if (attachment == 1)
    {
      CHECK_NOTHROW(scene.validateContents(node, NodeContents{moved}, bounds));
    }
    else
    {
      CHECK_THROWS_AS(
        scene.validateContents(node, NodeContents{moved}, bounds), std::invalid_argument);
    }
    if (attachment <= 1)
    {
      CHECK_NOTHROW(scene.validateDuplication({&node}));
      CHECK_NOTHROW(scene.validateRemoval({&node}));
      if (attachment == 1)
      {
        CHECK_THROWS_AS(scene.validateGroupClosure({&node}), std::invalid_argument);
      }
    }
    else
    {
      CHECK_THROWS_AS(scene.validateDuplication({&node}), std::invalid_argument);
      CHECK_THROWS_AS(scene.validateRemoval({&node}), std::invalid_argument);
    }
    CHECK_THROWS_AS(
      scene.validateClipContents(node, NodeContents{node.brush()}, bounds),
      std::invalid_argument);
    CHECK(scene.serialize(scene.world()) == source);
  }
  SECTION("misplaced cache and geometry references remain guarded")
  {
    const auto reference = GENERATE(false, true);
    auto source = fixture(false, reference ? cache : "");
    if (reference)
    {
      source += R"(entity { id 20 classname info_overlay sides "3" })";
    }
    else
    {
      source.insert(source.find("solid {") + std::string{"solid {"}.size(), cache);
    }
    auto scene = VmfScene::read(source, bounds);
    auto& node = brush(scene.world());
    auto moved = node.brush();
    REQUIRE(moved.transform(bounds, vm::translation_matrix(vm::vec3d{16, 8, 4}), true)
              .is_success());
    CHECK_THROWS_AS(
      scene.validateContents(node, NodeContents{moved}, bounds), std::invalid_argument);
    CHECK(scene.serialize(scene.world()) == source);
  }
}

TEST_CASE("VmfScene polygon ownership canonical provenance and allocator guards", "[vmf]")
{
  const auto indexed = GENERATE(false, true);
  const auto fault = GENERATE(0, 1, 2, 3);
  const auto polygon =
    indexed
      ? std::
          string{R"(point_data { numpts 4 point "2 64.00 64 64" point "0 0.00 0 64" point "3 64 0 64" point "1 0 64 64" })"}
      : std::string{
          R"(vertices_plus { v "64.00 64 64" v "64 0 64" v "0.00 0 64" v "0 64 64" })"};
  auto source = fixture(false, polygon);
  source.insert(
    source.find("editor {") + std::string{"editor {"}.size(),
    " solid { id 600 } side { id 700 } ");
  const auto bounds = vm::bbox3d{4096};
  auto scene = VmfScene::read(source, bounds);
  auto& original = brush(scene.world());
  auto* parent = original.parent();
  auto first =
    std::unique_ptr<BrushNode>{static_cast<BrushNode*>(original.clone(bounds))};
  auto second =
    std::unique_ptr<BrushNode>{static_cast<BrushNode*>(original.clone(bounds))};
  scene.registerAdditions({first.get(), second.get()}, true, parent);
  CHECK(scene.nativeId(*first) == "601");
  CHECK(scene.nativeId(*second) == "602");
  CHECK(first->brush().face(0).lineNumber() != second->brush().face(0).lineNumber());
  auto* clone = first.release();
  auto* other = second.release();
  parent->addChildren({clone, other});
  const auto before = scene.serialize(scene.world());
  const auto emitted = VmfDocument::parse(before);
  auto firstSideIds = std::vector<std::string>{};
  for (size_t i = 0; i < emitted.entries().size(); ++i)
  {
    const auto& entry = emitted.entries()[i];
    if (entry.isBlock() && emitted.tokenContents(entry.key) == "solid")
    {
      auto id = std::string{};
      for (const auto child : entry.children)
      {
        const auto& field = emitted.entries()[child];
        if (field.value && emitted.tokenContents(field.key) == "id")
        {
          id = std::string{emitted.tokenContents(*field.value)};
        }
      }
      if (id == "601")
      {
        for (const auto side : entry.children)
        {
          if (emitted.tokenContents(emitted.entries()[side].key) == "side")
          {
            for (const auto child : emitted.entries()[side].children)
            {
              const auto& field = emitted.entries()[child];
              if (field.value && emitted.tokenContents(field.key) == "id")
              {
                firstSideIds.emplace_back(emitted.tokenContents(*field.value));
              }
            }
          }
        }
      }
    }
  }
  REQUIRE(firstSideIds.size() == 6);
  CHECK(firstSideIds.front() == "701");
  auto forged = std::unique_ptr<BrushNode>{static_cast<BrushNode*>(clone->clone(bounds))};
  const auto foreign = fault == 0   ? original.brush().face(0).lineNumber()
                       : fault == 1 ? size_t{0}
                       : fault == 2 ? other->brush().face(0).lineNumber()
                                    : forged->brush().face(1).lineNumber();
  forged->brush().face(0).setFilePosition(foreign, 1);
  const auto forgedBinding = forged->lineNumber();
  CHECK_THROWS_AS(scene.validateDuplication({forged.get()}), std::invalid_argument);
  CHECK_THROWS_AS(scene.validateRemoval({forged.get()}), std::invalid_argument);
  CHECK_THROWS_AS(
    scene.registerAdditions({forged.get()}, true, parent), std::invalid_argument);
  CHECK(forged->lineNumber() == forgedBinding);
  CHECK(forged->brush().face(0).lineNumber() == foreign);
  auto cut = clone->brush();
  auto face = BrushFace::create(
    {32, 0, 0},
    {32, 0, 64},
    {32, 64, 0},
    "synthetic/cut",
    UvAttributes{},
    SurfaceAttributes{},
    MapFormat::SourceVMF);
  REQUIRE(face.is_success());
  REQUIRE(cut.clip(bounds, std::move(face).value()).is_success());
  REQUIRE(cut != clone->brush());
  CHECK_THROWS_AS(
    scene.validateClipContents(*clone, NodeContents{cut}, bounds), std::invalid_argument);
  auto batch = std::vector<std::pair<Node*, NodeContents>>{{clone, NodeContents{cut}}};
  CHECK_THROWS_AS(scene.registerClips(batch, bounds), std::invalid_argument);
  CHECK(scene.serialize(scene.world()) == before);
  auto valid =
    std::unique_ptr<BrushNode>{static_cast<BrushNode*>(original.clone(bounds))};
  scene.registerAdditions({valid.get()}, true, parent);
  CHECK(scene.nativeId(*valid) == "603");
  parent->addChild(valid.release());
  const auto saved = scene.serialize(scene.world());
  CHECK(saved.find("\"id\" \"713\"") != std::string::npos);
  auto reopened = VmfScene::read(saved, bounds);
  CHECK(reopened.serialize(reopened.world()) == saved);
}

TEST_CASE("VmfScene cached group ownership shares plain closure checks", "[vmf]")
{
  const auto schema = GENERATE(0, 1, 2);
  const auto member = GENERATE(false, true);
  const auto polygon =
    schema == 0 ? std::string{}
    : schema == 1
      ? std::
          string{R"(point_data { numpts 4 point "2 64 64 64" point "0 0 0 64" point "3 64 0 64" point "1 0 64 64" })"}
      : std::string{
          R"(vertices_plus { v "64 64 64" v "64 0 64" v "0 0 64" v "0 64 64" })"};
  auto source = fixture(false, polygon);
  if (member)
  {
    source.insert(source.find("}\r\neditor {"), "editor { groupid 20 } ");
  }
  source.insert(source.find("editor { \"color\""), "group { id 20 } ");
  const auto bounds = vm::bbox3d{4096};
  auto scene = VmfScene::read(source, bounds);
  const auto findBrush = [&](const auto& self, Node& node) -> BrushNode* {
    if (auto* brush = dynamic_cast<BrushNode*>(&node))
    {
      return brush;
    }
    for (auto* child : node.children())
    {
      if (auto* found = self(self, *child))
      {
        return found;
      }
    }
    return nullptr;
  };
  auto* subject = findBrush(findBrush, scene.world());
  REQUIRE(subject);
  if (member)
  {
    REQUIRE(dynamic_cast<GroupNode*>(subject->parent()));
    CHECK_NOTHROW(scene.validateDuplication({subject}));
    CHECK_NOTHROW(scene.validateRemoval({subject}));
  }
  else
  {
    auto* group = static_cast<GroupNode*>(nullptr);
    for (auto* child : scene.world().defaultLayer()->children())
    {
      if (auto* candidate = dynamic_cast<GroupNode*>(child))
      {
        group = candidate;
      }
    }
    REQUIRE(group);
    auto clone = std::unique_ptr<Node>{subject->clone(bounds)};
    REQUIRE_NOTHROW(scene.validateAdditions(*group, {clone.get()}, true));
    REQUIRE_NOTHROW(scene.registerAdditions({clone.get()}, true, group));
    CHECK(clone->lineNumber() != subject->lineNumber());
  }
  CHECK(scene.serialize(scene.world()) == source);
  auto hidden = VmfScene::read(fixture(false, polygon, true), bounds);
  auto& hiddenBrush = brush(hidden.world());
  CHECK_THROWS_AS(hidden.validateDuplication({&hiddenBrush}), std::invalid_argument);
  CHECK_THROWS_AS(hidden.validateRemoval({&hiddenBrush}), std::invalid_argument);
}

TEST_CASE(
  "VmfScene cached groups keep malformed and foreign components protected", "[vmf]")
{
  const auto bounds = vm::bbox3d{8192};
  const auto indexed = GENERATE(false, true);
  const auto fault = GENERATE(-1, 0, 1, 2, 3);
  CAPTURE(indexed, fault);
  auto cache = indexed
    ? std::string{"point_data { numpts 4 point \"0 0 0 64\" point \"1 0 64 64\" "
                  "point \"2 64 64 64\" point \"3 64 0 64\" }"}
    : std::string{"vertices_plus { v \"0 0 64\" v \"0 64 64\" v \"64 64 64\" v \"64 0 64\" }"};
  if (fault == 0)
  {
    cache.insert(cache.rfind('}'), " future \"owned data\" ");
  }
  else if (fault == 1)
  {
    cache.insert(cache.rfind('}'), " unknown { value 7 } ");
  }
  else if (fault == 2)
  {
    cache.replace(cache.find("64 64 64"), 8, "nan 64 64");
  }
  else if (fault == 3)
  {
    // Same cardinality, but duplicated geometric rows: no full derived-rebuild
    // recipe and no valid one-to-one correspondence may be inferred here.
    cache.replace(cache.find("64 0 64"), 7, "64 64 64");
  }
  auto source = fixture(false, cache);
  const auto header = std::string{"solid { \"id\" \"2\""};
  const auto first = source.find(header);
  REQUIRE(first != std::string::npos);
  source.insert(first + header.size(), " editor { groupid 20 } ");
  source.insert(first, "group { id 20 editor { color \"0 128 255\" } } ");
  auto scene = VmfScene::read(source, bounds);
  auto* subject = static_cast<BrushNode*>(nullptr);
  const auto find = [&](auto&& self, Node& node) -> void {
    if (auto* candidate = dynamic_cast<BrushNode*>(&node))
    {
      subject = candidate;
    }
    for (auto* child : node.children())
    {
      self(self, *child);
    }
  };
  find(find, scene.world());
  REQUIRE(subject);
  if (fault < 0)
  {
    REQUIRE(dynamic_cast<GroupNode*>(subject->parent()));
    CHECK_NOTHROW(scene.validateDuplication({subject}));
    CHECK_NOTHROW(scene.validateRemoval({subject}));
  }
  else
  {
    CHECK_FALSE(dynamic_cast<GroupNode*>(subject->parent()));
    CHECK_THROWS_AS(scene.validateDuplication({subject}), std::invalid_argument);
    CHECK_THROWS_AS(scene.validateRemoval({subject}), std::invalid_argument);
  }
  CHECK(scene.serialize(scene.world()) == source);
}

TEST_CASE(
  "VmfScene polygon ownership supports admitted grouped entity destination", "[vmf]")
{
  const auto schema = GENERATE(0, 1, 2);
  const auto polygon =
    schema == 0 ? std::string{}
    : schema == 1
      ? std::
          string{R"(point_data { numpts 4 point "2 64 64 64" point "0 0 0 64" point "3 64 0 64" point "1 0 64 64" })"}
      : std::string{
          R"(vertices_plus { v "64 64 64" v "64 0 64" v "0 0 64" v "0 64 64" })"};
  const auto bounds = vm::bbox3d{4096};
  auto plain = VmfScene::read(fixture(), bounds);
  const auto solid = VmfDocument::parse(
    plain.document().serializeEntry(brush(plain.world()).lineNumber() - 1));
  auto edits = std::vector<VmfValueEdit>{};
  for (size_t i = 0; i < solid.entries().size(); ++i)
  {
    const auto& entry = solid.entries()[i];
    if (entry.value && solid.tokenContents(entry.key) == "id")
    {
      const auto id = std::stoull(std::string{solid.tokenContents(*entry.value)});
      edits.push_back({i, '"' + std::to_string(id == 2 ? 31 : id + 29) + '"'});
    }
  }
  auto source = fixture(false, polygon);
  source.insert(source.find("editor { \"color\""), "group { id 20 } ");
  source += "entity { id 30 classname func_detail editor { groupid 20 } "
            + solid.serialize(edits) + " }";
  auto scene = VmfScene::read(source, bounds);
  auto* target = static_cast<EntityNode*>(nullptr);
  auto* subject = static_cast<BrushNode*>(nullptr);
  const auto find = [&](const auto& self, Node& node) -> void {
    if (dynamic_cast<EntityNode*>(&node) && scene.nativeId(node) == "30")
    {
      target = static_cast<EntityNode*>(&node);
    }
    if (dynamic_cast<BrushNode*>(&node) && scene.nativeId(node) == "2")
    {
      subject = static_cast<BrushNode*>(&node);
    }
    for (auto* child : node.children())
    {
      self(self, *child);
    }
  };
  find(find, scene.world());
  REQUIRE(subject);
  REQUIRE(target);
  REQUIRE(dynamic_cast<GroupNode*>(target->parent()));
  auto clone = std::unique_ptr<Node>{subject->clone(bounds)};
  REQUIRE_NOTHROW(scene.validateAdditions(*target, {clone.get()}, true));
  REQUIRE_NOTHROW(scene.registerAdditions({clone.get()}, true, target));
  target->addChild(clone.release());
  const auto saved = scene.serialize(scene.world());
  REQUIRE(saved != source);
  auto reopened = VmfScene::read(saved, bounds);
  CHECK(reopened.serialize(reopened.world()) == saved);
}

TEST_CASE("VmfScene Hammer++ root settings strict inert schemas", "[vmf]")
{
  const auto settings = std::string{R"(
palette_plus { color0 "0 128 255" color15 "255 0 64" }
colorcorrection_plus { name0 "" weight0 "+0.2500" name3 "" weight3 "1" }
light_plus { samples_sun 16 samples_ambient 8 samples_vis 4 texlight "" incremental_delay 0.5 bake_dist 1024 radius_scale 1 brightness_scale 1 ao_scale 1 bounced 2 incremental 1 supersample 2 bleed_hack 0 soften_cosine 0.5 debug 0 cubemap 2 }
postprocess_plus { enable 1 copied_from_controller 0 bloom_scale 1 bloom_exponent 2 bloom_saturation 1 auto_exposure_min 0.5 auto_exposure_max 2 tonemap_percent_target 0.6 tonemap_percent_bright_pixels 0.02 tonemap_min_avg_luminance 0.1 tonemap_rate 1 vignette_enable 1 vignette_start 0.5 vignette_end 1 vignette_blur 0.2 }
bgimages_plus { }
)"};
  const auto fault =
    GENERATE(-1, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17);
  auto roots = settings;
  const auto replace = [&](const std::string& from, const std::string& to) {
    roots.replace(roots.find(from), from.size(), to);
  };
  switch (fault)
  {
  case 0:
    roots += "unknown_plus {}";
    break;
  case 1:
    replace("color15", "color00");
    break;
  case 2:
    replace("name3", "name00");
    break;
  case 3:
    replace("0 128 255", "0 128 256");
    break;
  case 4:
    replace("0 128 255", "0 128.5 255");
    break;
  case 5:
    replace("samples_sun 16", "samples_sun 2147483648");
    break;
  case 6:
    replace("incremental 1", "incremental 2");
    break;
  case 7:
    replace("radius_scale 1", "radius_scale nan");
    break;
  case 8:
    replace("texlight \"\"", "texlight \"synthetic/light\"");
    break;
  case 9:
    replace("name0 \"\"", "name0 \"synthetic/lut.raw\"");
    break;
  case 10:
    replace("weight0 \"+0.2500\"", "");
    break;
  case 11:
    roots += "palette_plus {}";
    break;
  case 12:
    roots += "palette_plus 0";
    break;
  case 13:
    replace("bgimages_plus { }", "bgimages_plus 0");
    break;
  case 14:
    replace("color15", "color0");
    break;
  case 15:
    replace("color15 \"255 0 64\"", "color15 {}");
    break;
  case 16:
    replace("bgimages_plus { }", "bgimages_plus { image 0 }");
    break;
  case 17:
    replace("bloom_scale 1", "bloom_scale 1 unknown 0");
    break;
  }
  const auto source = fixture() + roots;
  const auto bounds = vm::bbox3d{4096};
  auto scene = VmfScene::read(source, bounds);
  auto& node = brush(scene.world());
  const auto before = node.brush();
  auto moved = before;
  REQUIRE(moved.transform(bounds, vm::translation_matrix(vm::vec3d{16, 8, 4}), true)
            .is_success());
  REQUIRE(moved != before);
  CHECK(scene.serialize(scene.world()) == source);
  if (fault == -1)
  {
    REQUIRE_NOTHROW(scene.validateContents(node, NodeContents{moved}, bounds));
    node.setBrush(moved);
    const auto saved = scene.serialize(scene.world());
    CHECK(saved != source);
    CHECK(saved.ends_with(roots));
    auto reopened = VmfScene::read(saved, bounds);
    auto& next = brush(reopened.world());
    auto continued = next.brush();
    REQUIRE(continued.transform(bounds, vm::translation_matrix(vm::vec3d{1, 2, 3}), true)
              .is_success());
    REQUIRE(continued != next.brush());
    CHECK_NOTHROW(reopened.validateContents(next, NodeContents{continued}, bounds));
    node.setBrush(before);
    CHECK(scene.serialize(scene.world()) == source);
  }
  else
  {
    CHECK_THROWS_AS(
      scene.validateContents(node, NodeContents{moved}, bounds), std::invalid_argument);
    CHECK(scene.serialize(scene.world()) == source);
  }
}

TEST_CASE("VmfScene renderer vertices keep outward clockwise faces", "[vmf]")
{
  for (const auto ramp : {false, true})
  {
    const auto source = fixture(ramp);
    auto scene = VmfScene::read(source, vm::bbox3d{4096});
    auto cache = BrushRendererBrushCache{};
    cache.validateVertexCache(brush(scene.world()));
    const auto& vertices = cache.cachedVertices();
    REQUIRE(vertices.size() == 24);
    REQUIRE(cache.cachedFacesSortedByMaterial().size() == 6);
    auto triangles = size_t{0};
    for (const auto& face : cache.cachedFacesSortedByMaterial())
    {
      const auto first = face.indexOfFirstVertexRelativeToBrush;
      const auto& a = vertices.at(first).attr;
      const auto& normal = vertices.at(first).rest.attr;
      const auto delta = vm::vec3d{normal} - face.face->normal();
      CHECK(vm::dot(delta, delta) < 1e-10);
      for (size_t i = 1; i + 1 < face.vertexCount; ++i)
      {
        const auto& b = vertices.at(first + i).attr;
        const auto& c = vertices.at(first + i + 1).attr;
        CHECK(vm::dot(vm::cross(b - a, c - a), normal) < 0.0f);
        ++triangles;
      }
    }
    CHECK(triangles == 12);
    CHECK(scene.serialize(scene.world()) == source);
  }
}

TEST_CASE("VmfScene native displacement mesh", "[vmf]")
{
  const auto bounds = vm::bbox3d{4096};
  const auto source = fixture(false, test::displacementBlock());
  auto scene = VmfScene::read(source, bounds);
  auto& node = brush(scene.world());
  const auto faceIndex = node.brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(faceIndex);
  const auto& face = node.brush().face(*faceIndex);
  REQUIRE(face.sourceDisplacement());
  const auto& mesh = *face.sourceDisplacement();
  CHECK(mesh.positions()[1] == vm::vec3d{16, 0, 64});
  CHECK(mesh.positions()[5] == vm::vec3d{0, 16, 64});
  CHECK(mesh.positions()[12] == vm::vec3d{32, 32, 80});
  CHECK(mesh.normals()[12].z() > 0);
  CHECK(mesh.alphas()[4] == 255);
  CHECK(node.physicalBounds().max.z() == 80);
  CHECK(scene.serialize(scene.world()) == source);

  SECTION("renderer submits the native grid rather than a planar polygon fan")
  {
    auto cache = BrushRendererBrushCache{};
    cache.validateVertexCache(node);
    const auto& faces = cache.cachedFacesSortedByMaterial();
    const auto found = std::find_if(faces.begin(), faces.end(), [](const auto& f) {
      return bool(f.face->sourceDisplacement());
    });
    REQUIRE(found != faces.end());
    CHECK(found->vertexCount == 25);
    CHECK(found->indexCount == 96);
    const auto first = found->indexOfFirstVertexRelativeToBrush;
    CHECK(cache.cachedVertices()[first + 12].attr == vm::vec3f{32, 32, 80});
    CHECK(
      cache.cachedVertices()[first + 12].rest.rest.attr
      == face.uvCoords(vm::vec3d{32, 32, 64}));
    auto indices = std::vector<GLuint>(found->indexCount);
    found->writeIndices(indices, first + 200);
    for (size_t i = 0; i < indices.size(); ++i)
    {
      CHECK(indices[i] == first + 200 + mesh.indices()[i]);
    }
    CHECK(cache.cachedEdges().size() > 50);
    // The 5x5 grid's 56 triangle edges: its outline of 16, and 40 inside it that are
    // drawn only while the displacement is selected. No brush edge is inside.
    const auto displacementEdges = [&](const bool interior) {
      return std::ranges::count_if(cache.cachedEdges(), [&](const auto& edge) {
        return edge.face1 == found->face && edge.face2 == found->face
               && edge.displacementInterior == interior;
      });
    };
    CHECK(displacementEdges(false) == 16);
    CHECK(displacementEdges(true) == 40);
    CHECK(std::ranges::none_of(cache.cachedEdges(), [&](const auto& edge) {
      return edge.displacementInterior && edge.face1 != found->face;
    }));
    const auto sideIndex = node.brush().findFace(vm::vec3d{1, 0, 0});
    REQUIRE(sideIndex);
    const auto* neighbor = &node.brush().face(*sideIndex);
    const auto highlighted = std::count_if(
      cache.cachedEdges().begin(), cache.cachedEdges().end(), [&](const auto& edge) {
        const auto a = cache.cachedVertices()[edge.vertexIndex1RelativeToBrush].attr;
        const auto b = cache.cachedVertices()[edge.vertexIndex2RelativeToBrush].attr;
        return edge.face1 == neighbor && edge.face2 == neighbor && a.z() == 64
               && b.z() == 64;
      });
    CHECK(highlighted == 1);
  }
  SECTION("pick hits the raised surface outside the original hull")
  {
    auto hits = PickResult{};
    node.pick(EditorContext{}, vm::ray3d{{32, 32, 128}, {0, 0, -1}}, hits);
    REQUIRE(hits.size() == 1);
    CHECK(hits.all()[0].distance() == Catch::Approx(48));
    CHECK(hits.all()[0].hitPoint() == vm::vec3d{32, 32, 80});
  }
  SECTION("distance and material edits preserve unrelated native bytes")
  {
    auto copy = node.brush();
    auto edited = *copy.face(*faceIndex).sourceDisplacement();
    edited.setDistance(2, 2, 24);
    copy.face(*faceIndex).setSourceDisplacement(std::move(edited));
    node.setBrush(std::move(copy));
    CHECK(mesh.positions()[12].z() == 80);
    CHECK(node.physicalBounds().max.z() == 88);
    auto expected = source;
    const auto token = expected.find("+0  16  0");
    REQUIRE(token != std::string::npos);
    expected.replace(token, 9, "+0  24  0");
    const auto saved = scene.serialize(scene.world());
    CHECK(saved == expected);
    auto reopened = VmfScene::read(saved, bounds);
    CHECK(
      brush(reopened.world())
        .brush()
        .face(*faceIndex)
        .sourceDisplacement()
        ->distance(2, 2)
      == 24);
    auto materialEdit = node.brush();
    materialEdit.face(*faceIndex).setMaterialName("synthetic/changed");
    node.setBrush(std::move(materialEdit));
    CHECK(scene.serialize(scene.world()).find("synthetic/changed") != std::string::npos);
  }
  SECTION("whole base translation preserves the native grid block")
  {
    const auto delta = vm::vec3d{16.125, 8.25, 4.5};
    const auto lockUv = GENERATE(false, true);
    const auto base = mesh.basePositions()[12];
    const auto expectedUv = face.uvCoords(lockUv ? base : base + delta);
    auto moved = node.brush();
    REQUIRE(moved.transform(bounds, vm::translation_matrix(delta), lockUv).is_success());
    const auto movedFace = moved.findFace(vm::vec3d{0, 0, 1});
    REQUIRE(movedFace);
    CHECK(
      vm::is_equal(moved.face(*movedFace).uvCoords(base + delta), expectedUv, 0.0001f));
    node.setBrush(std::move(moved));
    CHECK(node.physicalBounds().max == vm::vec3d{80.125, 72.25, 84.5});
    const auto saved = scene.serialize(scene.world());
    auto expectedBlock = test::displacementBlock();
    const auto start = expectedBlock.find("[0 0 64]");
    REQUIRE(start != std::string::npos);
    expectedBlock.replace(start, std::string{"[0 0 64]"}.size(), "[16.125 8.25 68.5]");
    CHECK(saved.find(expectedBlock) != std::string::npos);
    auto reopened = VmfScene::read(saved, bounds);
    const auto index = brush(reopened.world()).brush().findFace(vm::vec3d{0, 0, 1});
    REQUIRE(index);
    CHECK(
      brush(reopened.world()).brush().face(*index).sourceDisplacement()->positions()[12]
      == vm::vec3d{48.125, 40.25, 84.5});
    CHECK(brush(reopened.world()).physicalBounds().max == node.physicalBounds().max);
  }
  SECTION("mesh-only and base-only movement refuse even below arithmetic tolerance")
  {
    const auto meshOnly = GENERATE(false, true);
    const auto delta = GENERATE(vm::vec3d{16, 8, 4}, vm::vec3d{0.00000001, 0, 0});
    auto changed = node.brush();
    if (meshOnly)
    {
      changed.face(*faceIndex).setSourceDisplacement(mesh.translated(delta));
    }
    else
    {
      REQUIRE(
        changed.transform(bounds, vm::translation_matrix(delta), false).is_success());
      const auto movedFace = changed.findFace(vm::vec3d{0, 0, 1});
      REQUIRE(movedFace);
      changed.face(*movedFace).setSourceDisplacement(mesh);
    }
    node.setBrush(std::move(changed));
    CHECK_THROWS_AS(scene.serialize(scene.world()), std::invalid_argument);
  }
  SECTION("rotation and uniform scale update submitted cache and retained topology")
  {
    const auto scale = GENERATE(1.0, 2.0, 0.5);
    const auto rotation = scale == 1;
    const auto transform = rotation ? vm::rotation_matrix(vm::vec3d{1, 0, 0}, 0.37)
                                    : vm::scaling_matrix(vm::vec3d{scale, scale, scale});
    auto changed = node.brush();
    REQUIRE(changed
              .transform(
                bounds,
                transform,
                true,
                rotation ? SourceTransformPolicy::ProperRotation
                         : SourceTransformPolicy::PositiveUniformScale)
              .is_success());
    CHECK_NOTHROW(scene.validateContents(node, NodeContents{changed}, bounds));
    node.setBrush(std::move(changed));
    auto cache = BrushRendererBrushCache{};
    cache.validateVertexCache(node);
    const auto& faces = cache.cachedFacesSortedByMaterial();
    const auto found = std::find_if(faces.begin(), faces.end(), [](const auto& f) {
      return bool(f.face->sourceDisplacement());
    });
    REQUIRE(found != faces.end());
    CHECK(found->vertexCount == 25);
    CHECK(found->indexCount == 96);
    const auto first = found->indexOfFirstVertexRelativeToBrush;
    for (size_t i = 0; i < mesh.positions().size(); ++i)
    {
      const auto& vertex = cache.cachedVertices()[first + i];
      CHECK(
        vm::is_equal(vertex.attr, vm::vec3f{transform * mesh.positions()[i]}, 0.0001f));
      CHECK(
        vm::is_equal(
          vertex.rest.attr,
          vm::vec3f{(vm::slice<3, 3>(transform, 0, 0) / scale) * mesh.normals()[i]},
          0.0001f));
      CHECK(
        vertex.rest.rest.attr
        == found->face->uvCoords(transform * mesh.basePositions()[i]));
    }
    auto indices = std::vector<GLuint>(found->indexCount);
    found->writeIndices(indices, first + 200);
    for (size_t i = 0; i < indices.size(); ++i)
    {
      CHECK(indices[i] == first + 200 + mesh.indices()[i]);
    }
    const auto saved = scene.serialize(scene.world());
    CHECK(saved != source);
    auto reopened = VmfScene::read(saved, bounds);
    auto meshes = size_t{0};
    for (const auto& f : brush(reopened.world()).brush().faces())
    {
      if (const auto& reopenedMesh = f.sourceDisplacement())
      {
        ++meshes;
        CHECK(
          vm::is_equal(
            reopenedMesh->positions()[12], transform * mesh.positions()[12], 0.000001));
        CHECK(reopenedMesh->alphas() == mesh.alphas());
      }
    }
    CHECK(meshes == 1);
  }
  SECTION("mesh-only or base-only rotations refuse even below arithmetic tolerance")
  {
    const auto meshOnly = GENERATE(false, true);
    const auto angle = GENERATE(0.37, 0.00000001);
    const auto transform = vm::rotation_matrix(vm::vec3d{0, 0, 1}, angle);
    auto changed = node.brush();
    if (meshOnly)
    {
      changed.face(*faceIndex).setSourceDisplacement(mesh.rigidlyTransformed(transform));
    }
    else
    {
      REQUIRE(
        changed.transform(bounds, transform, false, SourceTransformPolicy::ProperRotation)
          .is_success());
      const auto binding = face.lineNumber();
      for (size_t i = 0; i < changed.faceCount(); ++i)
      {
        if (changed.face(i).lineNumber() == binding)
        {
          changed.face(i).setSourceDisplacement(mesh);
        }
      }
    }
    CHECK_THROWS_AS(
      scene.validateContents(node, NodeContents{changed}, bounds), std::invalid_argument);
    CHECK(scene.serialize(scene.world()) == source);
    node.setBrush(std::move(changed));
    CHECK_THROWS_AS(scene.serialize(scene.world()), std::invalid_argument);
  }
  SECTION("malformed meshes refuse strictly and are counted as preview omissions")
  {
    auto invalid = source;
    const auto token = invalid.find("+0  16  0");
    REQUIRE(token != std::string::npos);
    invalid.replace(token, 9, "+0  nan  0");
    CHECK_THROWS_AS(VmfScene::read(invalid, bounds), std::invalid_argument);
    auto preview = VmfScene::readReadOnlyPreview(invalid, bounds);
    CHECK(preview.unprojectedSolidCount() == 1);
    CHECK(preview.serialize(preview.world()) == invalid);
  }
}

TEST_CASE("VmfScene every displacement agrees with whole base movement", "[vmf]")
{
  const auto schema = GENERATE(0, 1, 2);
  const auto polygon =
    schema == 0 ? std::string{}
    : schema == 1
      ? std::
          string{R"(point_data { numpts 4 point "2 64 64 64" point "0 0 0 64" point "3 64 0 64" point "1 0 64 64" })"}
      : std::string{
          R"(vertices_plus { v "64 64 64" v "64 0 64" v "0 0 64" v "0 64 64" })"};
  const auto scenario = GENERATE(0, 1, 2);
  const auto motion = GENERATE(0, 1, 2);
  const auto rotation = motion == 1;
  const auto scaling = motion == 2;
  const auto bounds = vm::bbox3d{4096};
  auto source = fixture(false, polygon + test::displacementBlock());
  auto bottom = test::displacementBlock();
  const auto start = bottom.find("[0 0 64]");
  REQUIRE(start != std::string::npos);
  bottom.replace(start, std::string{"[0 0 64]"}.size(), "[0 0 0]");
  const auto owner = std::string{"side { \"id\" \"7\""};
  const auto where = source.find(owner);
  REQUIRE(where != std::string::npos);
  source.insert(where + owner.size(), "\n" + bottom + "\n");
  auto scene = VmfScene::read(source, bounds);
  auto& node = brush(scene.world());
  auto displaced = std::vector<size_t>{};
  for (size_t i = 0; i < node.brush().faceCount(); ++i)
  {
    if (node.brush().face(i).sourceDisplacement())
    {
      displaced.push_back(node.brush().face(i).lineNumber());
    }
  }
  REQUIRE(displaced.size() == 2);
  CHECK(scene.serialize(scene.world()) == source);
  const auto findFace = [](const Brush& b, const size_t binding) {
    for (size_t i = 0; i < b.faceCount(); ++i)
    {
      if (b.face(i).lineNumber() == binding)
      {
        return i;
      }
    }
    throw std::logic_error{"Native face binding disappeared"};
  };
  auto changed = node.brush();
  if (scenario != 1)
  {
    const auto transform = rotation  ? vm::rotation_matrix(vm::vec3d{0, 0, 1}, 0.37)
                           : scaling ? vm::scaling_matrix(vm::vec3d{2, 2, 2})
                                     : vm::translation_matrix(vm::vec3d{16, 8, 4});
    REQUIRE(changed
              .transform(
                bounds,
                transform,
                false,
                rotation  ? SourceTransformPolicy::ProperRotation
                : scaling ? SourceTransformPolicy::PositiveUniformScale
                          : SourceTransformPolicy::TranslationOnly)
              .is_success());
  }
  if (scenario == 0)
  {
    CHECK_NOTHROW(scene.validateContents(node, NodeContents{changed}, bounds));
    node.setBrush(std::move(changed));
    const auto saved = scene.serialize(scene.world());
    CHECK(saved != source);
    auto reopened = VmfScene::read(saved, bounds);
    const auto& reopenedBrush = brush(reopened.world()).brush();
    for (const auto binding : displaced)
    {
      CHECK(
        vm::is_equal(
          reopenedBrush.face(findFace(reopenedBrush, binding))
            .sourceDisplacement()
            ->positions()[12],
          node.brush()
            .face(findFace(node.brush(), binding))
            .sourceDisplacement()
            ->positions()[12],
          0.000001));
    }
  }
  else
  {
    const auto later = findFace(changed, displaced.back());
    const auto& mesh = *changed.face(later).sourceDisplacement();
    changed.face(later).setSourceDisplacement(
      rotation
        ? mesh.rigidlyTransformed(vm::rotation_matrix(vm::vec3d{0, 0, 1}, 0.00000001))
      : scaling ? mesh.uniformlyScaled(
                    vm::scaling_matrix(vm::vec3d{1.00000001, 1.00000001, 1.00000001}))
                : mesh.translated({0.00000001, 0, 0}));
    CHECK_THROWS_AS(
      scene.validateContents(node, NodeContents{changed}, bounds), std::invalid_argument);
    CHECK(scene.serialize(scene.world()) == source);
    node.setBrush(std::move(changed));
    CHECK_THROWS_AS(scene.serialize(scene.world()), std::invalid_argument);
  }
}

TEST_CASE(
  "VmfScene explicit native rotation retains opaque and reference guards", "[vmf]")
{
  const auto reference = GENERATE(false, true);
  const auto attachment =
    test::displacementBlock()
    + (reference ? " sides \"8\" " : " future_attachment { key opaque } ");
  const auto source = fixture(false, attachment);
  const auto bounds = vm::bbox3d{4096};
  auto scene = VmfScene::read(source, bounds);
  auto& node = brush(scene.world());
  CHECK(scene.serialize(scene.world()) == source);
  auto changed = node.brush();
  const auto scale = GENERATE(false, true);
  REQUIRE(changed
            .transform(
              bounds,
              scale ? vm::scaling_matrix(vm::vec3d{2, 2, 2})
                    : vm::rotation_matrix(vm::vec3d{1, 0, 0}, 0.37),
              false,
              scale ? SourceTransformPolicy::PositiveUniformScale
                    : SourceTransformPolicy::ProperRotation)
            .is_success());
  CHECK_THROWS_AS(
    scene.validateContents(node, NodeContents{changed}, bounds), std::invalid_argument);
  CHECK(scene.serialize(scene.world()) == source);
  node.setBrush(std::move(changed));
  CHECK_THROWS_AS(scene.serialize(scene.world()), std::invalid_argument);
}

TEST_CASE("VmfScene only parsed displacement sides relax opaque guards", "[vmf]")
{
  const auto misplaced =
    GENERATE(std::string{"none"}, std::string{"solid"}, std::string{"nested side"});
  auto source = fixture();
  if (misplaced != "none")
  {
    const auto owner = misplaced == "solid" ? std::string{"solid { \"id\" \"2\""}
                                            : std::string{"side { \"id\" \"3\""};
    const auto at = source.find(owner);
    REQUIRE(at != std::string::npos);
    const auto attachment = misplaced == "solid"
                              ? test::displacementBlock()
                              : "side { id 99 " + test::displacementBlock() + " }";
    source.insert(at + owner.size(), "\n" + attachment + "\n");
  }
  auto scene = VmfScene::read(source, vm::bbox3d{4096});
  auto& node = brush(scene.world());
  CHECK(scene.serialize(scene.world()) == source);
  for (const auto& face : node.brush().faces())
  {
    REQUIRE_FALSE(face.sourceDisplacement());
  }
  auto moved = node.brush();
  REQUIRE(
    moved.transform(vm::bbox3d{4096}, vm::translation_matrix(vm::vec3d{16, 8, 4}), false)
      .is_success());
  node.setBrush(std::move(moved));
  if (misplaced == "none")
  {
    CHECK(scene.serialize(scene.world()) != source);
  }
  else
  {
    CHECK_THROWS_AS(scene.serialize(scene.world()), std::invalid_argument);
  }
}

TEST_CASE("VmfScene read-only compatibility preview", "[vmf]")
{
  const auto bounds = vm::bbox3d{4096};
  auto source = fixture();
  auto expectedOmissions = size_t{0};
  auto strictRefuses = false;
  auto unlocated = false;
  SECTION("valid control is explicitly immutable too") {}
  SECTION("duplicate IDs are preserved, never repaired")
  {
    const auto at = source.find("\"id\" \"9\"");
    REQUIRE(at != std::string::npos);
    source.replace(at, std::string{"\"id\" \"9\""}.size(), "\"id\" \"0002\"");
    strictRefuses = true;
  }
  SECTION("invalid UV omits its entire solid, not just the failed side")
  {
    const auto at = source.find("[1 0 0 0.1] 0.25");
    REQUIRE(at != std::string::npos);
    source.replace(at, std::string{"[1 0 0 0.1] 0.25"}.size(), "[1 0 0 0.1] 0");
    expectedOmissions = 1;
    strictRefuses = true;
  }
  SECTION("incomplete solid has no proxy hull")
  {
    const auto first = source.find("side {");
    const auto last = source.find('}', first);
    REQUIRE(last != std::string::npos);
    source.erase(first, last - first + 1);
    expectedOmissions = 1;
    strictRefuses = true;
  }
  SECTION("an invalid first plane is explicitly unlocated")
  {
    const auto at = source.find("(0 0 0)");
    REQUIRE(at != std::string::npos);
    source.replace(at, 7, "(nan 0 0)");
    expectedOmissions = 1;
    strictRefuses = true;
    unlocated = true;
  }
  SECTION("an all-invalid brush entity does not become a fake point")
  {
    const auto oldWorld =
      std::string{"world { \"id\" \"1\" \"classname\" \"worldspawn\""};
    const auto at = source.find(oldWorld);
    REQUIRE(at != std::string::npos);
    source.replace(
      at,
      oldWorld.size(),
      oldWorld + " }\r\nentity { \"id\" \"10\" \"classname\" \"func_detail\"");
    const auto uv = source.find("[1 0 0 0.1] 0.25");
    REQUIRE(uv != std::string::npos);
    source.replace(uv, std::string{"[1 0 0 0.1] 0.25"}.size(), "[1 0 0 0.1] 0");
    expectedOmissions = 1;
    strictRefuses = true;
  }
  if (strictRefuses)
  {
    CHECK_THROWS_AS(VmfScene::read(source, bounds), std::invalid_argument);
  }
  else
  {
    const auto strict = VmfScene::read(source, bounds);
    CHECK_FALSE(strict.isReadOnlyPreview());
    CHECK(strict.serialize(strict.world()) == source);
  }
  auto scene = VmfScene::readReadOnlyPreview(source, bounds);
  CHECK(scene.isReadOnlyPreview());
  CHECK(scene.unprojectedSolidCount() == expectedOmissions);
  CHECK(scene.document().source() == source);
  CHECK(scene.serialize(scene.world()) == source);
  const auto& children = scene.world().defaultLayer()->children();
  REQUIRE(children.size() == (expectedOmissions ? 1u : 2u));
  if (expectedOmissions)
  {
    CHECK(std::ranges::none_of(children, [](const auto* node) {
      return dynamic_cast<const BrushNode*>(node) != nullptr;
    }));
    const auto omitted = std::ranges::find_if(
      scene.diagnostics(), [](const auto& d) { return d.unprojectedSolid; });
    REQUIRE(omitted != scene.diagnostics().end());
    CHECK(omitted->planeSample.has_value() == !unlocated);
  }
  auto* point = dynamic_cast<EntityNode*>(children.back());
  REQUIRE(point);
  CHECK(point->entity().classname() == "info_target");
  const auto binding = point->lineNumber();
  CHECK_THROWS_AS(scene.validateDuplication({point}), std::invalid_argument);
  CHECK_THROWS_AS(
    scene.validateAdditions(*scene.world().defaultLayer(), {point}, true),
    std::invalid_argument);
  CHECK_THROWS_AS(scene.registerAdditions({point}, true), std::invalid_argument);
  CHECK_THROWS_AS(scene.validateRemoval({point}), std::invalid_argument);
  CHECK_THROWS_AS(
    scene.validateReparent(*scene.world().defaultLayer(), {point}),
    std::invalid_argument);
  CHECK_THROWS_AS(
    scene.validateContents(*point, NodeContents{point->entity()}, bounds),
    std::invalid_argument);
  CHECK(point->lineNumber() == binding);
  CHECK(scene.serialize(scene.world()) == source);
  auto changed = point->entity();
  changed.addOrUpdateProperty("targetname", "preview_must_not_save");
  point->setEntity(std::move(changed));
  CHECK_THROWS_AS(scene.serialize(scene.world()), std::invalid_argument);
}

TEST_CASE("VmfScene world skyname edits preserve opaque attachments and history", "[vmf]")
{
  auto env = fs::TestEnvironment{};
  auto source = fixture(false, "future_side { raw keep }", true);
  const auto sky = std::string{"\"skyname\" \"sky_old\""};
  const auto offset = source.find("hidden {");
  source.insert(offset, sky + " // keep comment\r\nfuture_world { skyname nested }\r\n");
  const auto path = env.dir() / "sky.vmf";
  std::ofstream{path, std::ios::binary} << source;
  auto mapFixture = MapFixture{};
  const auto config = MapFixtureConfig{.mapFormat = MapFormat::SourceVMF};
  auto& map = mapFixture.load(path, config);
  const auto bytes = [&] { return map.vmfScene()->serialize(map.worldNode()); };
  REQUIRE(bytes() == source);
  auto expected = source;
  const auto remove = GENERATE(false, true);
  if (remove)
  {
    REQUIRE(removeEntityProperty(map, "skyname"));
    expected.erase(offset, sky.size());
  }
  else
  {
    REQUIRE(setEntityProperty(map, "skyname", "sky_new"));
    expected.replace(offset, sky.size(), "\"skyname\" \"sky_new\"");
  }
  CHECK(bytes() == expected);
  const auto output = env.dir() / "edited.vmf";
  REQUIRE(map.saveAs(output).is_success());
  auto reopenedFixture = MapFixture{};
  auto& reopened = reopenedFixture.load(output, config);
  CHECK(reopened.vmfScene()->serialize(reopened.worldNode()) == expected);
  CHECK(reopened.worldNode().entity().hasProperty("skyname") == !remove);
  if (remove)
  {
    REQUIRE(setEntityProperty(reopened, "skyname", "sky_again"));
    const auto restored = reopened.vmfScene()->serialize(reopened.worldNode());
    CHECK(restored.find("\"skyname\" \"sky_again\"") != std::string::npos);
    reopened.undoCommand();
    CHECK(reopened.vmfScene()->serialize(reopened.worldNode()) == expected);
  }
  map.undoCommand();
  CHECK(bytes() == source);
  map.redoCommand();
  CHECK(bytes() == expected);
}

TEST_CASE(
  "VmfScene world scalar exceptions preserve opaque bytes without granting other edits",
  "[vmf]")
{
  const auto bounds = vm::bbox3d{4096};
  const auto source =
    fixture(false, "future_side { \"raw\" \"keep exactly\" } // opaque sentinel\n");
  auto scene = VmfScene::read(source, bounds);
  const auto before = scene.world().entity();
  auto changed = before;
  changed.addOrUpdateProperty("_tb_def", "external:owned.fgd");
  scene.world().setEntity(changed);
  const auto saved = scene.serialize(scene.world());
  const auto document = VmfDocument::parse(source);
  const auto world = document.roots().at(1);
  REQUIRE(document.decodedKey(world) == "world");
  CHECK(
    saved
    == document.serialize(
      {},
      std::vector<VmfStructuralEdit>{
        {VmfStructuralEdit::Type::Append,
         world,
         "\"_tb_def\" \"external:owned.fgd\"\n"}}));
  scene.world().setEntity(before);
  CHECK(scene.serialize(scene.world()) == source);
  auto reopened = VmfScene::read(saved, bounds);
  auto updated = reopened.world().entity();
  updated.addOrUpdateProperty("_tb_def", "external:other.fgd");
  reopened.world().setEntity(updated);
  const auto resaved = reopened.serialize(reopened.world());
  CHECK(resaved.find("external:other.fgd") != std::string::npos);
  updated.removeProperty("_tb_def");
  reopened.world().setEntity(updated);
  CHECK(reopened.serialize(reopened.world()).find("_tb_def") == std::string::npos);
  changed.addOrUpdateProperty("skyname", "sky_new");
  scene.world().setEntity(changed);
  CHECK(scene.serialize(scene.world()).find("sky_new") != std::string::npos);
  for (const auto* key : {"skyname_extra", "_tb_def_extra", "classname"})
  {
    auto refused = changed;
    refused.addOrUpdateProperty(key, "not editor authority");
    scene.world().setEntity(refused);
    CHECK_THROWS_AS(scene.serialize(scene.world()), std::invalid_argument);
  }
  scene.world().setEntity(changed);
  const auto originalBrush = brush(scene.world()).brush();
  translate(brush(scene.world()));
  CHECK_THROWS_AS(scene.serialize(scene.world()), std::invalid_argument);
  brush(scene.world()).setBrush(originalBrush);
  scene.world().setEntity(before);
  CHECK(scene.serialize(scene.world()) == source);
  // The exception is world-owned only, not a bypass for opaque entities.
  auto entitySource = source;
  const auto marker = std::string{"\"targetname\" \"marker\""};
  entitySource.insert(
    entitySource.find(marker) + marker.size(), " payload { \"raw\" \"keep\" }");
  auto entityScene = VmfScene::read(entitySource, bounds);
  auto* entity =
    dynamic_cast<EntityNode*>(entityScene.world().defaultLayer()->children().at(1));
  REQUIRE(entity);
  const auto originalEntity = entity->entity();
  for (const auto* field :
       {"_tb_def",
        "skyname",
        "chaptertitle",
        "startdark",
        "detailmaterial",
        "detailvbsp"})
  {
    const auto key = std::string{field};
    auto properties = originalEntity;
    properties.addOrUpdateProperty(key, "not worldspawn");
    entity->setEntity(properties);
    CHECK_THROWS_AS(entityScene.serialize(entityScene.world()), std::invalid_argument);
    // A same-named block or duplicate scalar remains ambiguous, not writable.
    for (const auto& native : {key + " { raw keep }", key + " old " + key + " duplicate"})
    {
      auto ambiguous = source;
      const auto header = std::string{"\"classname\" \"worldspawn\""};
      ambiguous.insert(ambiguous.find(header) + header.size(), " " + native);
      auto unsafe = VmfScene::read(ambiguous, bounds);
      const auto original = unsafe.world().entity();
      auto edited = original;
      edited.addOrUpdateProperty(key, "replacement");
      unsafe.world().setEntity(edited);
      CHECK_THROWS_AS(unsafe.serialize(unsafe.world()), std::invalid_argument);
      if (original.hasProperty(key))
      {
        edited.removeProperty(key);
        unsafe.world().setEntity(edited);
        CHECK_THROWS_AS(unsafe.serialize(unsafe.world()), std::invalid_argument);
      }
    }
  }
}

TEST_CASE("VmfScene", "[vmf]")
{
  const auto bounds = vm::bbox3d{4096};
  SECTION("finite Source preview envelope accepts distant closed solids without repair")
  {
    const auto previewBounds =
      vm::bbox3d{-VmfScene::PreviewWorldExtent, VmfScene::PreviewWorldExtent};
    auto scene = VmfScene::read(fixture(), bounds);
    auto moved = brush(scene.world()).brush();
    REQUIRE(
      moved
        .transform(
          previewBounds, vm::translation_matrix(vm::vec3d{100000, -90000, 80000}), true)
        .is_success());
    brush(scene.world()).setBrush(std::move(moved));
    const auto native = scene.serialize(scene.world());
    CHECK_THROWS_AS(
      VmfScene::read(native, vm::bbox3d{-65536, 65536}), std::invalid_argument);
    auto reopened = VmfScene::read(native, previewBounds);
    CHECK(reopened.serialize(reopened.world()) == native);
    const auto& b = brush(reopened.world()).brush();
    CHECK(b.faceCount() == 6);
    CHECK(b.vertexCount() == 8);
    CHECK(b.bounds() == vm::bbox3d{{100000, -90000, 80000}, {100064, -89936, 80064}});

    auto open = fixture();
    const auto first = open.find("side {");
    const auto last = open.find('}', first);
    REQUIRE(first != std::string::npos);
    REQUIRE(last != std::string::npos);
    open.erase(first, last - first + 1);
    CHECK_THROWS_AS(VmfScene::read(open, previewBounds), std::invalid_argument);
    CHECK_THROWS_AS(
      VmfScene::read(open, vm::bbox3d{-1048576, 1048576}), std::invalid_argument);
  }
  SECTION("box bounds winding double axes and native bindings")
  {
    const auto source = fixture();
    auto scene = VmfScene::read(source, bounds);
    const auto& b = brush(scene.world());
    CHECK(b.brush().bounds() == vm::bbox3d{{0, 0, 0}, {64, 64, 64}});
    CHECK(b.brush().faceCount() == 6);
    CHECK(b.brush().vertexCount() == 8);
    CHECK(scene.nativeId(b) == "2");
    for (const auto& face : b.brush().faces())
    {
      CHECK(vm::dot(face.normal(), face.center() - vm::vec3d{32, 32, 32}) > 0);
      REQUIRE(face.takeUvCoordSystemSnapshot());
      CHECK(face.takeUvCoordSystemSnapshot()->uAxis == vm::vec3d{1, 0, 0});
      CHECK(face.uvAttributes().offset.x() == 0.1f);
    }
    CHECK(scene.serialize(scene.world()) == source);
    auto clone = std::unique_ptr<WorldNode>{
      static_cast<WorldNode*>(scene.world().cloneRecursively(bounds))};
    CHECK(scene.nativeId(brush(*clone)) == "2");
    CHECK_THROWS_AS(scene.serialize(*clone), std::invalid_argument);
    CHECK(scene.serialize(scene.world()) == source);
    CHECK(
      *dynamic_cast<EntityNode*>(clone->defaultLayer()->children()[1])
         ->entity()
         .property("targetname")
      == "marker");
  }
  SECTION("ramp actual transform save reopen and undo")
  {
    const auto source = fixture(true);
    auto scene = VmfScene::read(source, bounds);
    auto& live = brush(scene.world());
    const auto before = live.brush();
    translate(live);
    const auto saved = scene.serialize(scene.world());
    CHECK(saved != source);
    CHECK(saved.find("\"lightmapscale\" \"16\"") != std::string::npos);
    CHECK(saved.find("// public synthetic fixture\r\n") == 0);
    CHECK(saved.find("\"uaxis\" \"[1 0 0 0.1] 0.25\"") == std::string::npos);
    auto reopened = VmfScene::read(saved, bounds);
    CHECK(
      brush(reopened.world()).brush().bounds() == vm::bbox3d{{16, 8, 4}, {80, 72, 68}});
    CHECK(scene.nativeId(brush(reopened.world())) == "2");
    live.setBrush(before);
    CHECK(scene.serialize(scene.world()) == source);
  }
  SECTION("near-integer native ramp survives command transform save reopen and undo")
  {
    auto source = fixture(true);
    const auto plane = std::string{"(0 0 32) (0 64 32) (64 0 64)"};
    source.replace(
      source.find(plane), plane.size(), "(0 0 32.0001) (0 64 32.0001) (64 0 64.0001)");
    auto scene = VmfScene::read(source, bounds);
    auto& native = brush(scene.world());
    const auto topIndex =
      native.brush().findFace(vm::vec3d{-0.4472135954999579, 0, 0.8944271909999159});
    REQUIRE(topIndex);
    const auto top = *topIndex;
    const auto points = native.brush().face(top).points();
    CHECK(points[0].z() == 32.0001);
    CHECK(native.brush().bounds().max.z() == Catch::Approx(64.0001).margin(1e-9));
    CHECK(
      native.brush().findClosestVertexPosition({0, 0, 32.0001}).z()
      == Catch::Approx(32.0001).margin(1e-9));
    CHECK(scene.serialize(scene.world()) == source);

    auto mapFixture = MapFixture{};
    auto& map = mapFixture.create({.mapFormat = MapFormat::Valve, .worldBounds = bounds});
    auto* node = static_cast<BrushNode*>(native.clone(bounds));
    REQUIRE(node->brush().face(top).preservesPlanePrecision());
    addNodes(map, {{map.worldNode().defaultLayer(), {node}}});
    selectNodes(map, {node});
    map.editorContext().setAlignmentLock(false);
    const auto translation = vm::translation_matrix(vm::vec3d{16, 8, 4});
    REQUIRE(transformSelection(map, "Translate native ramp", translation));
    const auto& moved = node->brush().face(top);
    CHECK(moved.preservesPlanePrecision());
    for (size_t i = 0; i < points.size(); ++i)
    {
      CHECK(moved.points()[i] == translation * points[i]);
    }
    CHECK(node->brush().bounds().max.z() == Catch::Approx(68.0001).margin(1e-9));
    CHECK(
      node->brush().findClosestVertexPosition({16, 8, 36.0001}).z()
      == Catch::Approx(36.0001).margin(1e-9));
    // With alignment lock off, translation must not rewrite native UV tokens.
    for (size_t i = 0; i < native.brush().faceCount(); ++i)
    {
      CHECK(
        node->brush().face(i).uvAttributes() == native.brush().face(i).uvAttributes());
      CHECK(
        node->brush().face(i).takeUvCoordSystemSnapshot()
        == native.brush().face(i).takeUvCoordSystemSnapshot());
    }
    native.setBrush(node->brush());
    const auto saved = scene.serialize(scene.world());
    const auto originalDocument = VmfDocument::parse(source);
    const auto savedDocument = VmfDocument::parse(saved);
    REQUIRE(originalDocument.entries().size() == savedDocument.entries().size());
    auto planeEdits = std::vector<VmfValueEdit>{};
    for (size_t i = 0; i < originalDocument.entries().size(); ++i)
    {
      const auto& entry = originalDocument.entries()[i];
      if (entry.value && originalDocument.tokenContents(entry.key) == "plane")
      {
        planeEdits.push_back(
          {i, std::string{savedDocument.tokenText(*savedDocument.entries()[i].value)}});
      }
    }
    // Every byte outside the six plane tokens, including all original UV tokens,
    // must survive the normal command's native save unchanged.
    CHECK(originalDocument.serialize(planeEdits) == saved);
    auto reopened = VmfScene::read(saved, bounds);
    CHECK(brush(reopened.world()).brush().face(top).points() == moved.points());
    CHECK(
      brush(reopened.world()).brush().bounds().max.z()
      == Catch::Approx(68.0001).margin(1e-9));
    for (size_t i = 0; i < native.brush().faceCount(); ++i)
    {
      CHECK(
        brush(reopened.world()).brush().face(i).uvAttributes()
        == native.brush().face(i).uvAttributes());
      CHECK(
        brush(reopened.world()).brush().face(i).takeUvCoordSystemSnapshot()
        == native.brush().face(i).takeUvCoordSystemSnapshot());
    }
    // Vertex-derived plane updates also go through setPoints/correctPoints.
    auto regenerated = brush(reopened.world()).brush();
    REQUIRE(regenerated.face(top).updatePointsFromVertices().is_success());
    CHECK(regenerated.face(top).preservesPlanePrecision());
    for (const auto& p : regenerated.face(top).points())
    {
      CHECK(p.z() == Catch::Approx(0.5 * p.x() + 28.0001).margin(1e-9));
    }
    map.undoCommand();
    CHECK(node->brush().face(top).preservesPlanePrecision());
    CHECK(node->brush().face(top).points() == points);
    native.setBrush(node->brush());
    CHECK(scene.serialize(scene.world()) == source);
    map.redoCommand();
    CHECK(node->brush().face(top).preservesPlanePrecision());
    CHECK(node->brush().face(top).points()[0] == translation * points[0]);
  }
  SECTION("double UV axes and untouched decimal tokens")
  {
    auto source = fixture();
    const auto oldAxis = std::string{"[1 0 0 0.1] 0.25"};
    source.replace(
      source.find(oldAxis), oldAxis.size(), "[1 0.123456789012345 0 0.1] 0.25");
    auto scene = VmfScene::read(source, bounds);
    bool found = false;
    for (const auto& f : brush(scene.world()).brush().faces())
    {
      if (f.takeUvCoordSystemSnapshot()->uAxis.y() == 0.123456789012345)
      {
        found = true;
      }
    }
    CHECK(found);
    CHECK(scene.serialize(scene.world()) == source);
  }
  SECTION("entity surgical value edit")
  {
    const auto source = fixture();
    auto scene = VmfScene::read(source, bounds);
    auto* node = dynamic_cast<EntityNode*>(scene.world().defaultLayer()->children()[1]);
    auto e = node->entity();
    e.addOrUpdateProperty("targetname", "changed");
    node->setEntity(std::move(e));
    auto expected = source;
    expected.replace(expected.find("\"marker\""), 8, "\"changed\"");
    CHECK(scene.serialize(scene.world()) == expected);
  }
  SECTION("hidden and displacement bytes survive but transforms refuse")
  {
    const auto source =
      fixture(true, "sourcebroom_opaque_geometry { key \"preserved\" }", true);
    auto scene = VmfScene::read(source, bounds);
    CHECK(brush(scene.world()).visibilityState() == VisibilityState::Inherited);
    CHECK(brush(scene.world()).nativeVisibility().wrapper);
    CHECK_FALSE(scene.diagnostics().empty());
    CHECK(scene.serialize(scene.world()) == source);
    translate(brush(scene.world()));
    CHECK_THROWS_AS(scene.serialize(scene.world()), std::invalid_argument);
  }
  SECTION("connections on unsupported owners retain opaque brush guards")
  {
    for (const auto& owner : {"side", "solid", "world", "other"})
    {
      INFO(owner);
      const auto attachment =
        std::string{"connections { future_geometry { \"origin\" \"0 0 0\" } } "};
      auto source = fixture();
      if (std::string{owner} == "side")
        source = fixture(false, attachment);
      else if (std::string{owner} == "solid")
        source.insert(source.find("solid {") + 7, attachment);
      else if (std::string{owner} == "world")
        source.insert(source.find("world {") + 7, attachment);
      else
        source = fixture(false, "future { " + attachment + "} ");
      auto scene = VmfScene::read(source, bounds);
      CHECK(scene.serialize(scene.world()) == source);
      translate(brush(scene.world()));
      CHECK_THROWS_AS(scene.serialize(scene.world()), std::invalid_argument);
    }
  }
  SECTION("only supported flat entity outputs permit affected transforms")
  {
    for (const auto& contents :
         {"\"OnUser1\" \"!self,Use,,0.000,-1\"",
          "future { \"origin\" \"0 0 0\" }",
          "\"OnUser1\" \"malformed raw attachment\""})
    {
      INFO(contents);
      auto source = fixture();
      source.insert(source.rfind('}'), std::string{" connections { "} + contents + " } ");
      const auto supported = std::string{contents}.find("!self") != std::string::npos;
      // Origin edits must use the same conservative attachment check.
      {
        auto scene = VmfScene::read(source, bounds);
        CHECK(scene.serialize(scene.world()) == source);
        auto* node =
          dynamic_cast<EntityNode*>(scene.world().defaultLayer()->children()[1]);
        auto changed = node->entity();
        changed.addOrUpdateProperty("origin", "9 17 25");
        node->setEntity(changed);
        if (supported)
        {
          const auto saved = scene.serialize(scene.world());
          auto reopened = VmfScene::read(saved, bounds);
          CHECK(reopened.serialize(reopened.world()) == saved);
          CHECK(saved.find(contents) != std::string::npos);
        }
        else
          CHECK_THROWS_AS(scene.serialize(scene.world()), std::invalid_argument);
      }
      // Unsupported output attachments may refer to the moved brush.
      {
        auto scene = VmfScene::read(source, bounds);
        CHECK(scene.serialize(scene.world()) == source);
        translate(brush(scene.world()));
        if (supported)
          CHECK_NOTHROW(scene.serialize(scene.world()));
        else
          CHECK_THROWS_AS(scene.serialize(scene.world()), std::invalid_argument);
      }
    }
  }
  SECTION("topology additions deletions and lost bindings refuse")
  {
    auto scene = VmfScene::read(fixture(), bounds);
    auto* node = scene.world().defaultLayer()->children()[0];
    node->setFilePosition(0, 0);
    CHECK_THROWS_AS(scene.serialize(scene.world()), std::invalid_argument);
    node->setFilePosition(12345, 1);
    CHECK_THROWS_AS(scene.serialize(scene.world()), std::invalid_argument);
  }
  SECTION(
    "unregistered additions refuse but plain native deletion preserves unrelated bytes")
  {
    auto scene = VmfScene::read(fixture(), bounds);
    auto* layer = scene.world().defaultLayer();
    auto* original = layer->children()[0];
    auto copy = std::unique_ptr<Node>{original->clone(bounds)};
    layer->addChild(copy.get());
    CHECK_THROWS_AS(scene.serialize(scene.world()), std::invalid_argument);
    layer->removeChild(copy.get());
    const auto& entry = scene.document().entries()[original->lineNumber() - 1];
    auto expected = scene.document().source();
    expected.erase(entry.key.offset, entry.end - entry.key.offset);
    layer->removeChild(original);
    auto owned = std::unique_ptr<Node>{original};
    const auto deleted = scene.serialize(scene.world());
    CHECK(deleted == expected);
    auto reopened = VmfScene::read(deleted, bounds);
    CHECK(reopened.world().defaultLayer()->childCount() == layer->childCount());
    CHECK(reopened.serialize(reopened.world()) == deleted);
  }
  SECTION("face and object IDs have separate namespaces")
  {
    auto source = fixture();
    source.replace(source.find("\"id\" \"3\""), 8, "\"id\" \"1\"");
    source.replace(source.find("\"id\" \"4\""), 8, "\"id\" \"2\"");
    auto scene = VmfScene::read(source, bounds);
    CHECK(scene.serialize(scene.world()) == source);
    translate(brush(scene.world()));
    const auto edited = scene.serialize(scene.world());
    CHECK(edited != source);
    auto reopened = VmfScene::read(edited, bounds);
    CHECK(reopened.serialize(reopened.world()) == edited);

    auto duplicateFace = source;
    const auto secondSide = duplicateFace.find("side", duplicateFace.find("side") + 4);
    const auto secondId = duplicateFace.find("\"id\" \"2\"", secondSide);
    REQUIRE(secondId != std::string::npos);
    duplicateFace.replace(secondId, 8, "\"id\" \"001\"");
    CHECK_THROWS_AS(VmfScene::read(duplicateFace, bounds), std::invalid_argument);
    auto duplicateObject = source;
    duplicateObject.replace(duplicateObject.find("\"id\" \"9\""), 8, "\"id\" \"1\"");
    CHECK_THROWS_AS(VmfScene::read(duplicateObject, bounds), std::invalid_argument);
  }
  SECTION("unknown version and overlay references refuse edits")
  {
    auto source = fixture();
    source.replace(source.find("\"100\""), 5, "\"999\"");
    auto scene = VmfScene::read(source, bounds);
    CHECK(scene.serialize(scene.world()) == source);
    translate(brush(scene.world()));
    CHECK_THROWS_AS(scene.serialize(scene.world()), std::invalid_argument);
    for (const auto* classname :
         {"info_overlay",
          "info_overlay_transition",
          "func_instance",
          "func_instance_parms"})
    {
      CAPTURE(classname);
      source = fixture();
      source.replace(source.find("info_target"), 11, classname);
      auto attached = VmfScene::read(source, bounds);
      CHECK(attached.serialize(attached.world()) == source);
      translate(brush(attached.world()));
      CHECK_THROWS_AS(attached.serialize(attached.world()), std::invalid_argument);
    }
  }
  SECTION("read-only editor metadata survives acted brush edits without relaxing guards")
  {
    const auto metadataBytes = std::string{
      "visgroups { visgroup { \"visgroupid\" \"10\" \"name\" \"Synthetic\" } }\r\n"
      "cameras { \"activecamera\" \"0\" camera { \"position\" \"[8 16 24]\" "
      "\"look\" \"[32 32 32]\" } }\r\n"
      "cordons { \"active\" \"1\" cordon { \"name\" \"Synthetic\" \"active\" \"1\" "
      "box { \"mins\" \"-128 -128 -128\" \"maxs\" \"128 128 128\" } } }\r\n"};
    for (const auto hidden : {false, true})
    {
      CAPTURE(hidden);
      const auto source = fixture(false, {}, hidden) + metadataBytes;
      auto scene = VmfScene::read(source, bounds);
      const auto snapshot = SourceEditorMetadata::read(scene.document());
      REQUIRE(snapshot.diagnostics.empty());
      REQUIRE(snapshot.memberships.size() == 3);
      CHECK(snapshot.memberships[1].hiddenByContainer == hidden);
      CHECK(scene.serialize(scene.world()) == source);
      translate(brush(scene.world()));
      const auto saved = scene.serialize(scene.world());
      CHECK(saved != source);
      CHECK(saved.substr(saved.size() - metadataBytes.size()) == metadataBytes);
      auto reopened = VmfScene::read(saved, bounds);
      const auto acted = SourceEditorMetadata::read(reopened.document());
      CHECK(acted.diagnostics.empty());
      CHECK(acted.memberships[1].hiddenByContainer == hidden);
      CHECK(acted.activeCamera == snapshot.activeCamera);
      CHECK(acted.cameras[0].eye == snapshot.cameras[0].eye);
      CHECK(acted.cordons[0].boxes == snapshot.cordons[0].boxes);
      CHECK(
        brush(reopened.world()).brush().bounds() == vm::bbox3d{{16, 8, 4}, {80, 72, 68}});
      CHECK(brush(reopened.world()).nativeVisibility().wrapper == hidden);
      brush(reopened.world()).setVisibilityState(VisibilityState::Hidden);
      // Session hiding must not author or erase the independently saved native wrapper.
      CHECK(reopened.serialize(reopened.world()) == saved);
      CHECK(brush(reopened.world()).nativeVisibility().wrapper == hidden);
    }
    // Interpreting metadata does not make geometry-bearing opaque blocks editable.
    auto opaque = VmfScene::read(
      fixture(false, "sourcebroom_opaque_geometry { key \"preserved\" }") + metadataBytes,
      bounds);
    CHECK(SourceEditorMetadata::read(opaque.document()).cameras[0].navigable());
    CHECK(opaque.serialize(opaque.world()) == opaque.document().source());
    translate(brush(opaque.world()));
    CHECK_THROWS_AS(opaque.serialize(opaque.world()), std::invalid_argument);
  }
  SECTION("valid empty native groups project without blocking unrelated transforms")
  {
    auto source = fixture();
    const auto editor = source.find("editor { \"color\"");
    REQUIRE(editor != std::string::npos);
    source.insert(editor, "group { \"id\" \"20\" editor { \"color\" \"1 2 3\" } } ");
    auto scene = VmfScene::read(source, bounds);
    const auto snapshot = SourceEditorMetadata::read(scene.document());
    REQUIRE(snapshot.groups.size() == 1);
    CHECK(snapshot.groups[0].nativeId == "20");
    CHECK(snapshot.diagnostics.empty());
    CHECK(scene.serialize(scene.world()) == source);
    CHECK(scene.world().defaultLayer()->childCount() == 3);
    translate(brush(scene.world()));
    const auto changed = scene.serialize(scene.world());
    CHECK(changed != source);
    auto reopened = VmfScene::read(changed, bounds);
    CHECK(reopened.serialize(reopened.world()) == changed);
  }
  SECTION("invalid plane UV and duplicate ID refuse without dropped faces")
  {
    for (const auto& pair : std::array<std::pair<std::string, std::string>, 3>{
           std::pair{"(0 0 0) (0 64 0) (0 0 64)", "(0 0 0) (0 0 0) (0 0 0)"},
           std::pair{"[1 0 0 0.1] 0.25", "[1 0 0 nan] 0.25"},
           std::pair{"\"id\" \"9\"", "\"id\" \"2\""}})
    {
      auto source = fixture();
      source.replace(source.find(pair.first), pair.first.size(), pair.second);
      CHECK_THROWS_AS(VmfScene::read(source, bounds), std::invalid_argument);
    }
  }
}
TEST_CASE("VmfScene ordinary clip admission and surgical side deltas", "[vmf]")
{
  const auto bounds = vm::bbox3d{4096};
  auto original = fixture(
    false,
    "// retained side metadata\r\n"
    "\"lightmapscale\" \"00032\" \"smoothing_groups\" \"0017\" "
    "\"smoothing_groups\" \"4\" editor { \"color\" \"2 4 6\" } ");
  const auto rotation = original.rfind("\"rotation\" \"0\"");
  REQUIRE(rotation != std::string::npos);
  original.replace(
    rotation, std::string{"\"rotation\" \"0\""}.size(), "\"rotation\" \"12.500\"");
  auto scene = VmfScene::read(original, bounds);
  auto& node = brush(scene.world());
  const auto solidBinding = node.lineNumber();
  auto candidate = node.brush();
  auto cut = BrushFace::create(
    {32, 0, 0},
    {32, 0, 64},
    {32, 64, 0},
    "synthetic/cut",
    UvAttributes{},
    SurfaceAttributes{},
    MapFormat::SourceVMF);
  REQUIRE(cut.is_success());
  REQUIRE(candidate.clip(bounds, std::move(cut).value()).is_success());
  auto nodes =
    std::vector<std::pair<Node*, NodeContents>>{{&node, NodeContents{candidate}}};

  SECTION("registered survivors retain exact native subtrees and stable cut identity")
  {
    CHECK_THROWS_AS(
      scene.validateContents(node, nodes.front().second, bounds), std::invalid_argument);
    const auto before = node.brush();
    scene.registerClips(nodes, bounds);
    node.setBrush(std::get<Brush>(nodes.front().second.get()));
    CHECK(node.lineNumber() == solidBinding);
    CHECK(scene.nativeId(node) == "2");
    CHECK(node.brush().bounds().max.x() == 32);
    const auto saved = scene.serialize(scene.world());
    CHECK(saved == scene.serialize(scene.world()));
    CHECK(saved.find("\"id\" \"4\"") == std::string::npos);
    CHECK(saved.find("side\n{\n\"id\" \"9\"") != std::string::npos);
    for (const auto& face : node.brush().faces())
    {
      if (face.lineNumber() <= scene.document().entries().size())
      {
        CHECK(
          saved.find(scene.document().serializeEntry(face.lineNumber() - 1))
          != std::string::npos);
      }
    }
    CHECK_NOTHROW(VmfScene::read(saved, bounds));
    node.setBrush(before);
    CHECK(scene.serialize(scene.world()) == original);
    node.setBrush(std::get<Brush>(nodes.front().second.get()));
    CHECK(scene.serialize(scene.world()) == saved);
    auto aliased = node.brush();
    aliased.faces()[1].setFilePosition(aliased.faces()[0].lineNumber(), 1);
    node.setBrush(std::move(aliased));
    CHECK_THROWS_AS(scene.serialize(scene.world()), std::invalid_argument);
  }

  SECTION("later invalid candidate is atomic including the side allocator")
  {
    // Repeating an owner in the same batch must fail after staging the first.
    nodes.push_back(nodes.front());
    CHECK_THROWS_AS(scene.registerClips(nodes, bounds), std::invalid_argument);
    CHECK(scene.serialize(scene.world()) == original);
    CHECK(
      std::ranges::any_of(
        std::get<Brush>(nodes.front().second.get()).faces(),
        [](const auto& face) { return face.lineNumber() == 0; }));
    nodes.pop_back();
    scene.registerClips(nodes, bounds);
    node.setBrush(std::get<Brush>(nodes.front().second.get()));
    CHECK(
      scene.serialize(scene.world()).find("side\n{\n\"id\" \"9\"") != std::string::npos);
  }

  SECTION("unregistered direct-save topology refuses")
  {
    node.setBrush(candidate);
    CHECK_THROWS_AS(scene.serialize(scene.world()), std::invalid_argument);
  }
}

TEST_CASE("VmfScene clip keeps arbitrary length reserved side namespace", "[vmf]")
{
  auto source = fixture();
  const auto huge = std::string(80, '9');
  source += "opaque { side { \"id\" \"000" + huge + "\" } }\n";
  // An unknown root intentionally prevents topology, but still reserves IDs.
  auto refused = VmfScene::read(source, vm::bbox3d{4096});
  auto& node = brush(refused.world());
  auto candidate = node.brush();
  auto cut = BrushFace::create(
    {32, 0, 0},
    {32, 0, 64},
    {32, 64, 0},
    "synthetic/cut",
    UvAttributes{},
    SurfaceAttributes{},
    MapFormat::SourceVMF);
  REQUIRE(cut.is_success());
  REQUIRE(candidate.clip(vm::bbox3d{4096}, std::move(cut).value()).is_success());
  auto nodes =
    std::vector<std::pair<Node*, NodeContents>>{{&node, NodeContents{candidate}}};
  CHECK_THROWS_AS(refused.registerClips(nodes, vm::bbox3d{4096}), std::invalid_argument);
  CHECK(refused.serialize(refused.world()) == source);

  // Recognized editor metadata is preserved and its opaque IDs reserve maxima.
  source = fixture(false, "editor { side { \"id\" \"000" + huge + "\" } }");
  auto scene = VmfScene::read(source, vm::bbox3d{4096});
  auto& ordinary = brush(scene.world());
  nodes = {{&ordinary, NodeContents{candidate}}};
  scene.registerClips(nodes, vm::bbox3d{4096});
  ordinary.setBrush(std::get<Brush>(nodes.front().second.get()));
  const auto saved = scene.serialize(scene.world());
  CHECK(saved.find("\"id\" \"1" + std::string(80, '0') + "\"") != std::string::npos);
  CHECK(scene.nativeId(ordinary) == "2");
}

TEST_CASE("VmfScene generated clip exact states and live owner guards", "[vmf]")
{
  const auto freshTarget = GENERATE(false, true);
  CAPTURE(freshTarget);
  const auto bounds = vm::bbox3d{4096};
  auto scene = VmfScene::read(
    fixture(
      false,
      "// retained template side\r\n\"lightmapscale\" \"00032\" "
      "\"smoothing_groups\" \"0017\" editor { \"color\" \"2 4 6\" } "),
    bounds);
  auto& original = brush(scene.world());
  auto owned = std::unique_ptr<Node>{original.clone(bounds)};
  auto* node = dynamic_cast<BrushNode*>(owned.get());
  REQUIRE(node);
  auto* layer = scene.world().defaultLayer();
  if (freshTarget)
  {
    node->setFilePosition(0, 0);
    for (const auto& face : node->brush().faces())
    {
      face.setFilePosition(0, 0);
    }
  }
  scene.validateAdditions(*layer, {node}, !freshTarget);
  scene.registerAdditions({node}, !freshTarget);
  layer->addChild(owned.release());
  const auto initialBrush = node->brush();
  const auto initial = scene.serialize(scene.world());
  const auto candidate = [&](BrushNode& target, const bool second) {
    auto result = target.brush();
    auto face = second ? BrushFace::create(
                           {0, 32, 0},
                           {64, 32, 0},
                           {0, 32, 64},
                           "synthetic/cut",
                           UvAttributes{},
                           SurfaceAttributes{},
                           MapFormat::SourceVMF)
                       : BrushFace::create(
                           {32, 0, 0},
                           {32, 0, 64},
                           {32, 64, 0},
                           "synthetic/cut",
                           UvAttributes{},
                           SurfaceAttributes{},
                           MapFormat::SourceVMF);
    REQUIRE(face.is_success());
    REQUIRE(result.clip(bounds, std::move(face).value()).is_success());
    return result;
  };
  auto batch = std::vector<std::pair<Node*, NodeContents>>{
    {node, NodeContents{candidate(*node, false)}}};

  SECTION(
    "diagonal clipping removes multiple template or fresh sides without reconstruction")
  {
    auto diagonal = node->brush();
    auto face = BrushFace::create(
      {32, 0, 0},
      {32, 0, 64},
      {0, 32, 0},
      "synthetic/diagonal",
      UvAttributes{},
      SurfaceAttributes{},
      MapFormat::SourceVMF);
    REQUIRE(face.is_success());
    REQUIRE(diagonal.clip(bounds, std::move(face).value()).is_success());
    REQUIRE(diagonal.faceCount() == 5);
    // The normalized diagonal-plane intersection has double-precision roundoff.
    CHECK(diagonal.bounds().max.x() == Catch::Approx{32.0}.epsilon(0).margin(1e-9));
    CHECK(diagonal.bounds().max.y() == Catch::Approx{32.0}.epsilon(0).margin(1e-9));
    batch = {{node, NodeContents{std::move(diagonal)}}};
    scene.registerClips(batch, bounds);
    node->setBrush(std::get<Brush>(batch.front().second.get()));
    const auto saved = scene.serialize(scene.world());
    CHECK(saved == scene.serialize(scene.world()));
    CHECK_NOTHROW(VmfScene::read(saved, bounds));
    node->setBrush(initialBrush);
    CHECK(scene.serialize(scene.world()) == initial);
    node->setBrush(std::get<Brush>(batch.front().second.get()));
    CHECK(scene.serialize(scene.world()) == saved);
  }

  SECTION("mixed fresh template entity batch stages nothing on a late invalid owner")
  {
    auto freshOwned = std::unique_ptr<Node>{original.clone(bounds)};
    auto* fresh = dynamic_cast<BrushNode*>(freshOwned.get());
    REQUIRE(fresh);
    fresh->setFilePosition(0, 0);
    for (const auto& face : fresh->brush().faces())
    {
      face.setFilePosition(0, 0);
    }
    scene.validateAdditions(*layer, {fresh}, false);
    scene.registerAdditions({fresh}, false);
    layer->addChild(freshOwned.release());
    auto entityOwned =
      std::make_unique<EntityNode>(Entity{{{"classname", "func_detail"}}});
    auto* entity = entityOwned.get();
    scene.validateAdditions(*layer, {entity}, false);
    scene.registerAdditions({entity}, false);
    layer->addChild(entityOwned.release());
    scene.validateReparent(*entity, {&original});
    layer->removeChild(&original);
    entity->addChild(&original);
    const auto before = scene.serialize(scene.world());
    batch.emplace_back(fresh, NodeContents{candidate(*fresh, false)});
    batch.emplace_back(&original, NodeContents{candidate(original, false)});
    auto foreign = std::unique_ptr<Node>{original.clone(bounds)};
    auto* foreignBrush = dynamic_cast<BrushNode*>(foreign.get());
    REQUIRE(foreignBrush);
    batch.emplace_back(foreignBrush, NodeContents{candidate(*foreignBrush, false)});
    // Detached foreign ancestry fails only after all three valid routes staged.
    CHECK_THROWS_AS(scene.registerClips(batch, bounds), std::invalid_argument);
    CHECK(scene.serialize(scene.world()) == before);
    for (const auto& [target, contents] : batch)
    {
      CHECK(
        std::ranges::any_of(
          std::get<Brush>(contents.get()).faces(),
          [](const auto& face) { return face.lineNumber() == 0; }));
    }
    batch.pop_back();
    scene.registerClips(batch, bounds);
    for (const auto& [target, contents] : batch)
    {
      dynamic_cast<BrushNode*>(target)->setBrush(std::get<Brush>(contents.get()));
    }
    // Initial template uses9..14; fresh uses15..20. A failed batch must not
    // consume21, the first cut identity of the subsequent valid batch.
    CHECK(
      scene.serialize(scene.world()).find("side\n{\n\"id\" \"21\"") != std::string::npos);
  }

  SECTION("live owner gates reject hidden point group layer and foreign world bypasses")
  {
    const auto kind = GENERATE(0, 1, 2, 3, 4);
    CAPTURE(kind);
    scene.registerClips(batch, bounds);
    node->setBrush(std::get<Brush>(batch.front().second.get()));
    const auto good = node->brush();
    const auto saved = scene.serialize(scene.world());
    if (kind == 0)
    {
      layer->setVisibilityState(VisibilityState::Hidden);
      CHECK_THROWS_AS(
        scene.validateClipContents(*node, NodeContents{initialBrush}, bounds),
        std::invalid_argument);
      // Session visibility is transient; native persistence bytes do not change.
      CHECK(scene.serialize(scene.world()) == saved);
      layer->setVisibilityState(VisibilityState::Inherited);
    }
    else
    {
      layer->removeChild(node);
      if (kind == 1)
      {
        auto* point = dynamic_cast<EntityNode*>(layer->children().back());
        REQUIRE(point);
        point->addChild(node);
        CHECK_THROWS_AS(
          scene.validateClipContents(*node, NodeContents{initialBrush}, bounds),
          std::invalid_argument);
        CHECK_THROWS_AS(scene.serialize(scene.world()), std::invalid_argument);
        point->removeChild(node);
      }
      if (kind == 2)
      {
        auto group = std::make_unique<GroupNode>(Group{"unsupported"});
        group->setFilePosition(99999, 1);
        layer->addChild(group.get());
        group->addChild(node);
        CHECK_THROWS_AS(
          scene.validateClipContents(*node, NodeContents{initialBrush}, bounds),
          std::invalid_argument);
        CHECK_THROWS_AS(scene.serialize(scene.world()), std::invalid_argument);
        group->removeChild(node);
        layer->removeChild(group.get());
      }
      if (kind == 3)
      {
        auto custom = std::make_unique<LayerNode>(Layer{"unsupported"});
        scene.world().addChild(custom.get());
        custom->addChild(node);
        CHECK_THROWS_AS(
          scene.validateClipContents(*node, NodeContents{initialBrush}, bounds),
          std::invalid_argument);
        CHECK_THROWS_AS(scene.serialize(scene.world()), std::invalid_argument);
        custom->removeChild(node);
        scene.world().removeChild(custom.get());
      }
      if (kind == 4)
      {
        auto foreign = VmfScene::read(fixture(), bounds);
        foreign.world().defaultLayer()->addChild(node);
        CHECK_THROWS_AS(
          scene.validateClipContents(*node, NodeContents{initialBrush}, bounds),
          std::invalid_argument);
        foreign.world().defaultLayer()->removeChild(node);
      }
      layer->addChild(node);
    }
    CHECK(scene.serialize(scene.world()) == saved);
    CHECK_NOTHROW(scene.validateClipContents(*node, NodeContents{good}, bounds));
  }

  SECTION("generic admission direct save and redo reject side and ancestry forgeries")
  {
    CHECK_THROWS_AS(
      scene.validateContents(*node, batch.front().second, bounds), std::invalid_argument);
    scene.registerClips(batch, bounds);
    node->setBrush(std::get<Brush>(batch.front().second.get()));
    const auto firstBrush = node->brush();
    if (!freshTarget)
    {
      const auto emitted = scene.serialize(scene.world());
      for (size_t i = 0; i < initialBrush.faceCount(); ++i)
      {
        if (std::ranges::any_of(firstBrush.faces(), [&](const auto& face) {
              return face.lineNumber() == initialBrush.face(i).lineNumber();
            }))
        {
          const auto sourceSide = original.brush().face(i).lineNumber() - 1;
          auto expected = scene.document().serializeEntry(sourceSide);
          auto sourceId = std::string{};
          for (const auto child : scene.document().entries()[sourceSide].children)
          {
            const auto& entry = scene.document().entries()[child];
            if (entry.value && scene.document().tokenContents(entry.key) == "id")
            {
              sourceId = scene.document().tokenContents(*entry.value);
            }
          }
          REQUIRE_FALSE(sourceId.empty());
          const auto oldId = "\"id\" \"" + sourceId + "\"";
          const auto at = expected.find(oldId);
          REQUIRE(at != std::string::npos);
          expected.replace(at, oldId.size(), "\"id\" \"" + std::to_string(i + 9) + "\"");
          CHECK(emitted.find(expected) != std::string::npos);
        }
      }
      CHECK(emitted.find("\"lightmapscale\" \"00032\"") != std::string::npos);
      CHECK(emitted.find("\"smoothing_groups\" \"0017\"") != std::string::npos);
    }
    auto second = std::vector<std::pair<Node*, NodeContents>>{
      {node, NodeContents{candidate(*node, true)}}};
    scene.registerClips(second, bounds);
    node->setBrush(std::get<Brush>(second.front().second.get()));
    const auto good = node->brush();
    const auto saved = scene.serialize(scene.world());
    auto retired = size_t{0};
    for (const auto& face : initialBrush.faces())
    {
      if (std::ranges::none_of(firstBrush.faces(), [&](const auto& current) {
            return current.lineNumber() == face.lineNumber();
          }))
      {
        retired = face.lineNumber();
      }
    }
    REQUIRE(retired != 0);
    const auto forgery = GENERATE(0, 1, 2, 3, 4);
    auto bad = good;
    if (forgery == 0)
      bad.faces()[0].setFilePosition(0, 0);
    if (forgery == 1)
      bad.faces()[0].setFilePosition(bad.faces()[1].lineNumber(), 1);
    if (forgery == 2)
      bad.faces()[0].setFilePosition(original.brush().face(0).lineNumber(), 1);
    if (forgery == 3)
      bad.faces()[0].setFilePosition(node->lineNumber(), 1);
    if (forgery == 4)
    {
      const auto cut = std::ranges::find_if(bad.faces(), [&](const auto& face) {
        return std::ranges::none_of(initialBrush.faces(), [&](const auto& old) {
          return old.lineNumber() == face.lineNumber();
        });
      });
      REQUIRE(cut != bad.faces().end());
      cut->setFilePosition(
        retired, 1); // Unique, owned, but never an admitted complete set.
    }
    CHECK_THROWS_AS(
      scene.validateClipContents(*node, NodeContents{bad}, bounds),
      std::invalid_argument);
    node->setBrush(std::move(bad));
    CHECK_THROWS_AS(scene.serialize(scene.world()), std::invalid_argument);
    node->setBrush(good);
    node->setVisibilityState(VisibilityState::Hidden);
    CHECK_THROWS_AS(
      scene.validateClipContents(*node, NodeContents{firstBrush}, bounds),
      std::invalid_argument);
    // Session visibility is transient; native persistence bytes do not change.
    CHECK(scene.serialize(scene.world()) == saved);
    node->setVisibilityState(VisibilityState::Inherited);
    layer->removeChild(node);
    CHECK_THROWS_AS(
      scene.validateClipContents(*node, NodeContents{firstBrush}, bounds),
      std::invalid_argument);
    layer->addChild(node);
    CHECK(scene.serialize(scene.world()) == saved);
    CHECK_NOTHROW(scene.validateClipContents(*node, NodeContents{initialBrush}, bounds));
    CHECK_NOTHROW(scene.validateClipContents(*node, NodeContents{firstBrush}, bounds));
    node->setBrush(initialBrush);
    CHECK(scene.serialize(scene.world()) == initial);
  }
}

TEST_CASE("VmfScene Both stages provenance siblings and keeper identities once", "[vmf]")
{
  const auto bounds = vm::bbox3d{4096};
  const auto original = fixture(
    false,
    "// retained literal side data\r\n\"lightmapscale\" \"00032\" "
    "\"smoothing_groups\" \"0017\" \"smoothing_groups\" \"4\" "
    "editor { \"color\" \"2 4 6\" }");
  auto scene = VmfScene::read(original, bounds);
  auto& node = brush(scene.world());
  const auto before = node.brush();
  const auto half = [&](const bool back) {
    auto result = before;
    auto face = BrushFace::create(
      {32, 0, 0},
      back ? vm::vec3d{32, 64, 0} : vm::vec3d{32, 0, 64},
      back ? vm::vec3d{32, 0, 64} : vm::vec3d{32, 64, 0},
      "synthetic/cut",
      UvAttributes{},
      SurfaceAttributes{},
      MapFormat::SourceVMF);
    REQUIRE(face.is_success());
    REQUIRE(result.clip(bounds, std::move(face).value()).is_success());
    return result;
  };
  auto sibling = std::unique_ptr<BrushNode>{static_cast<BrushNode*>(node.clone(bounds))};
  sibling->setBrush(half(true));
  const auto backBefore = sibling->brush();
  auto keepers =
    std::vector<std::pair<Node*, NodeContents>>{{&node, NodeContents{half(false)}}};
  auto siblings = std::vector<BrushNode*>{sibling.get()};

  const auto refuseFirst = GENERATE(false, true);
  CAPTURE(refuseFirst);
  if (refuseFirst)
  {
    auto other = std::unique_ptr<BrushNode>{static_cast<BrushNode*>(node.clone(bounds))};
    other->setBrush(half(true));
    keepers.push_back(keepers.front());
    siblings.push_back(other.get());
    CHECK_THROWS_AS(
      scene.registerBothClips({&node}, keepers, siblings, bounds), std::invalid_argument);
    CHECK(scene.serialize(scene.world()) == original);
    CHECK(sibling->lineNumber() == node.lineNumber());
    CHECK(
      std::ranges::any_of(
        std::get<Brush>(keepers.front().second.get()).faces(),
        [](const auto& face) { return !face.lineNumber(); }));
    keepers.pop_back();
    siblings.pop_back();
    auto bad = std::get<Brush>(keepers.front().second.get());
    auto& survivor = *std::ranges::find_if(
      bad.faces(), [](const auto& face) { return face.lineNumber() != 0; });
    survivor.setMaterialName("synthetic/forged");
    auto forged = std::vector<std::pair<Node*, NodeContents>>{{&node, NodeContents{bad}}};
    CHECK_THROWS_AS(
      scene.registerBothClips({&node}, forged, siblings, bounds), std::invalid_argument);
    CHECK(scene.serialize(scene.world()) == original);
  }
  scene.registerBothClips({&node}, keepers, siblings, bounds);
  CHECK(scene.nativeId(*sibling) == "10");
  const auto front = std::get<Brush>(keepers.front().second.get());
  const auto savedBack = sibling->brush();
  node.setBrush(front);
  auto* back = sibling.release();
  node.parent()->addChild(back);
  const auto saved = scene.serialize(scene.world());
  CHECK(saved.find("side\n{\n\"id\" \"9\"") != std::string::npos);
  auto objectIds = std::set<std::string>{};
  auto sideIds = std::set<std::string>{};
  const auto reparsed = VmfDocument::parse(saved);
  for (const auto& entry : reparsed.entries())
  {
    if (entry.value && reparsed.tokenContents(entry.key) == "id")
    {
      REQUIRE(entry.parent);
      const auto side =
        reparsed.tokenContents(reparsed.entries()[*entry.parent].key) == "side";
      auto& ids = side ? sideIds : objectIds;
      CHECK(ids.insert(std::string{reparsed.tokenContents(*entry.value)}).second);
    }
  }
  for (const auto& face : node.brush().faces())
  {
    if (face.lineNumber() <= scene.document().entries().size())
    {
      CHECK(
        saved.find(scene.document().serializeEntry(face.lineNumber() - 1))
        != std::string::npos);
    }
  }
  for (size_t i = 0; i < backBefore.faceCount(); ++i)
  {
    const auto& sourceFace = backBefore.faces()[i];
    if (sourceFace.lineNumber())
    {
      const auto source = sourceFace.lineNumber() - 1;
      auto idEntry = VmfEntryId{};
      for (const auto child : scene.document().entries()[source].children)
      {
        const auto& entry = scene.document().entries()[child];
        if (entry.value && scene.document().tokenContents(entry.key) == "id")
        {
          idEntry = child;
        }
      }
      // IDs are not exposed for faces; check the emitted side by its allocated
      // sequence, which is deterministic and independent of plane matching.
      const auto generatedId = std::to_string(10 + i);
      const auto edits = std::vector<VmfValueEdit>{{idEntry, "\"" + generatedId + "\""}};
      const auto expected = scene.document().serializeEntry(source, edits);
      CHECK(saved.find(expected) != std::string::npos);
    }
  }
  CHECK_NOTHROW(VmfScene::read(saved, bounds));
  auto* parent = back->parent();
  auto removal = scene.prepareRemoval({back});
  parent->removeChild(back);
  scene.publishRemoval(removal, {back});
  sibling.reset(back);
  node.setBrush(before);
  CHECK(scene.serialize(scene.world()) == original);
  CHECK_NOTHROW(scene.validateBothClipReplay({&node}, keepers, siblings, bounds));
  auto tampered = sibling->brush();
  tampered.faces().front().setFilePosition(node.brush().faces().front().lineNumber(), 1);
  sibling->setBrush(std::move(tampered));
  CHECK_THROWS_AS(
    scene.validateBothClipReplay({&node}, keepers, siblings, bounds),
    std::invalid_argument);
  sibling->setBrush(savedBack);
  CHECK_NOTHROW(scene.validateBothClipReplay({&node}, keepers, siblings, bounds));
  parent->addChild(sibling.release());
  scene.activateRemoval(removal, {back});
  node.setBrush(front);
  CHECK(scene.serialize(scene.world()) == saved);
}

TEST_CASE(
  "VmfScene Both native identity length budgets refuse before publication", "[vmf]")
{
  const auto objectBudget = GENERATE(false, true);
  const auto exhausted = GENERATE(false, true);
  CAPTURE(objectBudget, exhausted);
  const auto bounds = vm::bbox3d{4096};
  const auto huge = std::string(exhausted ? 4096 : 4095, '9');
  auto source = fixture();
  // Recognized editor payload reserves namespaces without becoming opaque geometry.
  const auto at = source.find("editor { \"color\"");
  REQUIRE(at != std::string::npos);
  source.insert(
    at + 9,
    objectBudget ? "solid { id \"" + huge + "\" } " : "side { id \"" + huge + "\" } ");
  auto scene = VmfScene::read(source, bounds);
  auto& node = brush(scene.world());
  const auto half = [&](const bool back) {
    auto result = node.brush();
    auto face = BrushFace::create(
      {32, 0, 0},
      back ? vm::vec3d{32, 64, 0} : vm::vec3d{32, 0, 64},
      back ? vm::vec3d{32, 0, 64} : vm::vec3d{32, 64, 0},
      "synthetic/cut",
      UvAttributes{},
      SurfaceAttributes{},
      MapFormat::SourceVMF);
    REQUIRE(face.is_success());
    REQUIRE(result.clip(bounds, std::move(face).value()).is_success());
    return result;
  };
  auto sibling = std::unique_ptr<BrushNode>{static_cast<BrushNode*>(node.clone(bounds))};
  sibling->setBrush(half(true));
  auto keepers =
    std::vector<std::pair<Node*, NodeContents>>{{&node, NodeContents{half(false)}}};
  const auto originalBinding = sibling->lineNumber();
  if (exhausted)
  {
    CHECK_THROWS_AS(
      scene.registerBothClips({&node}, keepers, {sibling.get()}, bounds),
      std::invalid_argument);
    CHECK(scene.serialize(scene.world()) == source);
    CHECK(sibling->lineNumber() == originalBinding);
    CHECK(
      std::ranges::any_of(
        std::get<Brush>(keepers.front().second.get()).faces(),
        [](const auto& face) { return !face.lineNumber(); }));
    if (objectBudget)
    {
      // A cut side was staged before the sibling object ID overflow. Ordinary
      // clipping still gets side 9, proving no partial counter publication.
      scene.registerClips(keepers, bounds);
      node.setBrush(std::get<Brush>(keepers.front().second.get()));
      CHECK(
        scene.serialize(scene.world()).find("side\n{\n\"id\" \"9\"")
        != std::string::npos);
    }
  }
  else
  {
    CHECK_NOTHROW(scene.registerBothClips({&node}, keepers, {sibling.get()}, bounds));
    node.setBrush(std::get<Brush>(keepers.front().second.get()));
    node.parent()->addChild(sibling.release());
    const auto saved = scene.serialize(scene.world());
    CHECK(saved.find("\"id\" \"1" + std::string(4095, '0') + "\"") != std::string::npos);
    CHECK_NOTHROW(VmfScene::read(saved, bounds));
  }
}

TEST_CASE("VmfScene Both combined ID byte budget is atomic after staged halves", "[vmf]")
{
  const auto bounds = vm::bbox3d{4096};
  auto source = fixture();
  const auto at = source.find("editor { \"color\"");
  REQUIRE(at != std::string::npos);
  source.insert(at + 9, "side { id \"" + std::string(4095, '9') + "\" } ");
  auto scene = VmfScene::read(source, bounds);
  auto& node = brush(scene.world());
  auto owned = std::vector<std::unique_ptr<BrushNode>>{};
  auto roots = std::vector<Node*>{};
  // 4,086 generated sides at 4,096 ID bytes each leave room for one Both
  // output pair, but not two. This reaches the real production byte guard
  // without a private budget override or a million-object fixture.
  for (size_t i = 0; i < 681; ++i)
  {
    owned.emplace_back(static_cast<BrushNode*>(node.clone(bounds)));
    roots.push_back(owned.back().get());
  }
  scene.validateAdditions(*node.parent(), roots, true);
  scene.registerAdditions(roots, true);
  for (auto& root : owned)
  {
    node.parent()->addChild(root.release());
  }
  const auto before = scene.serialize(scene.world());
  auto* other = static_cast<BrushNode*>(roots.front());
  auto keepers = std::vector<std::pair<Node*, NodeContents>>{};
  auto siblings = std::vector<std::unique_ptr<BrushNode>>{};
  for (auto* target : {&node, other})
  {
    const auto half = [&](const bool back) {
      auto result = target->brush();
      auto cut = BrushFace::create(
        {32, 0, 0},
        back ? vm::vec3d{32, 64, 0} : vm::vec3d{32, 0, 64},
        back ? vm::vec3d{32, 0, 64} : vm::vec3d{32, 64, 0},
        "synthetic/cut",
        UvAttributes{},
        SurfaceAttributes{},
        MapFormat::SourceVMF);
      REQUIRE(cut.is_success());
      REQUIRE(result.clip(bounds, std::move(cut).value()).is_success());
      return result;
    };
    keepers.emplace_back(target, NodeContents{half(false)});
    auto sibling =
      std::unique_ptr<BrushNode>{static_cast<BrushNode*>(target->clone(bounds))};
    sibling->setBrush(half(true));
    siblings.push_back(std::move(sibling));
  }
  CHECK_THROWS_AS(
    scene.registerBothClips(
      {&node, other}, keepers, {siblings[0].get(), siblings[1].get()}, bounds),
    std::invalid_argument);
  CHECK(scene.serialize(scene.world()) == before);
  CHECK(siblings[0]->lineNumber() == node.lineNumber());
  CHECK(
    std::ranges::any_of(
      std::get<Brush>(keepers.front().second.get()).faces(),
      [](const auto& face) { return !face.lineNumber(); }));
  keepers.pop_back();
  CHECK_NOTHROW(scene.registerClips(keepers, bounds));
  node.setBrush(std::get<Brush>(keepers.front().second.get()));
  const auto expectedId = "1" + std::string(4091, '0') + "4086";
  CHECK(
    scene.serialize(scene.world()).find("\"id\" \"" + expectedId + "\"")
    != std::string::npos);
}

TEST_CASE("VmfScene native group admission registered detached container", "[vmf]")
{
  const auto generated = GENERATE(false, true);
  const auto source = generated ? std::string{"world { id 1 classname worldspawn }"}
                                : std::string{
                                    "world { id 1 classname worldspawn group { id 10 "
                                    "editor { color \"1 2 3\" } } }"};
  auto scene = VmfScene::read(source, vm::bbox3d{4096});
  auto* layer = scene.world().defaultLayer();
  auto owner = std::unique_ptr<GroupNode>{};
  if (generated)
  {
    owner = std::make_unique<GroupNode>(Group{"staged"});
    scene.registerGroupChanges(owner.get(), {{owner.get(), layer}});
    layer->addChild(owner.release());
  }
  auto* group = dynamic_cast<GroupNode*>(layer->children().front());
  REQUIRE(group);
  CHECK_THROWS_AS(scene.validateRegisteredDetachedGroup(*group), std::invalid_argument);
  layer->removeChild(group);
  owner.reset(group);
  const auto before = scene.serialize(scene.world());
  const auto binding = group->lineNumber();
  const auto link = group->linkId();
  const auto nativeId = scene.nativeId(*group);
  REQUIRE_NOTHROW(scene.validateRegisteredDetachedGroup(*group));
  // Detached admission must not weaken the strictly live closure API.
  CHECK_THROWS_AS(scene.validateGroupClosure({group}), std::invalid_argument);
  for (const auto state : {VisibilityState::Hidden, VisibilityState::Shown})
  {
    group->setVisibilityState(state);
    CHECK_THROWS_AS(scene.validateRegisteredDetachedGroup(*group), std::invalid_argument);
  }
  group->setVisibilityState(VisibilityState::Inherited);
  group->setLinkId("changed-parked-link");
  CHECK_THROWS_AS(scene.validateRegisteredDetachedGroup(*group), std::invalid_argument);
  group->setLinkId(link);
  for (const auto wrong : {size_t{0}, binding + 1})
  {
    group->setFilePosition(wrong, 1);
    CHECK_THROWS_AS(scene.validateRegisteredDetachedGroup(*group), std::invalid_argument);
  }
  group->setFilePosition(binding, 1);
  auto foreign = GroupNode{Group{"foreign"}};
  CHECK_THROWS_AS(scene.validateRegisteredDetachedGroup(foreign), std::invalid_argument);
  foreign.setFilePosition(binding, 1);
  foreign.setLinkId(link);
  CHECK_THROWS_AS(scene.validateRegisteredDetachedGroup(foreign), std::invalid_argument);
  REQUIRE_NOTHROW(scene.validateRegisteredDetachedGroup(*group));
  CHECK(scene.nativeId(*group) == nativeId);
  CHECK(group->lineNumber() == binding);
  CHECK(group->parent() == nullptr);
  CHECK(scene.serialize(scene.world()) == before);
  CHECK(scene.document().serialize() == source);
  auto control = std::make_unique<GroupNode>(Group{"control"});
  scene.registerGroupChanges(control.get(), {{control.get(), layer}});
  CHECK(scene.nativeId(*control) == (generated ? "3" : "11"));
  auto* other = control.get();
  const auto otherLink = other->linkId();
  layer->addChild(control.release());
  other->setLinkId(link);
  CHECK_THROWS_AS(scene.validateRegisteredDetachedGroup(*group), std::invalid_argument);
  other->setLinkId(otherLink);
  REQUIRE_NOTHROW(scene.validateRegisteredDetachedGroup(*group));
  layer->addChild(owner.release());
}

TEST_CASE(
  "VmfScene native group admission unsupported and preview detached containers", "[vmf]")
{
  const auto source = std::string{
    "world { id 1 classname worldspawn group { id 10 editor { visgroupshown 0 } } group "
    "{ id 30 } }"};
  auto scene = VmfScene::read(source, vm::bbox3d{4096});
  const auto metadata = SourceEditorMetadata::read(scene.document());
  REQUIRE(metadata.groups.size() == 2);
  auto unprojected = GroupNode{Group{"foreign"}};
  unprojected.setFilePosition(metadata.groups.front().entry + 1, 1);
  CHECK_THROWS_AS(
    scene.validateRegisteredDetachedGroup(unprojected), std::invalid_argument);
  CHECK(scene.serialize(scene.world()) == source);
  auto preview = VmfScene::readReadOnlyPreview(source, vm::bbox3d{4096});
  auto* parent = preview.world().defaultLayer();
  REQUIRE(parent->childCount() == 2);
  CHECK(parent->children().front()->nativeVisibility().manual);
  auto* group = dynamic_cast<GroupNode*>(parent->children().back());
  REQUIRE(group);
  parent->removeChild(group);
  auto owner = std::unique_ptr<GroupNode>{group};
  CHECK_THROWS_AS(preview.validateRegisteredDetachedGroup(*group), std::invalid_argument);
  parent->addChild(owner.release());
  CHECK(preview.serialize(preview.world()) == source);
}

TEST_CASE(
  "NativeCordon scene geometry guards and native group namespace remain independent",
  "[vmf]")
{
  const auto bounds = vm::bbox3d{131072.0};
  const auto legacy = GENERATE(false, true);
  const auto controller =
    legacy ? std::string{"cordon { mins \"(0 0 0)\" maxs \"(64 64 64)\" }"}
           : std::string{
               "cordons { cordon { box { mins \"(0 0 0)\" maxs \"(64 64 64)\" } } }"};
  const auto source = fixture() + controller;
  auto scene = VmfScene::read(source, bounds);
  auto control = VmfScene::read(source, bounds);
  auto& node = brush(scene.world());
  const auto binding = node.lineNumber();
  auto* layer = scene.world().defaultLayer();
  const auto siblings = layer->children();
  node.select();
  auto request = NativeCordonRequest{scene.cordons()};
  request.records[0].boxes[0].maxs = {80, 90, 100};
  request.records[0].active = true;
  auto change = scene.prepareCordonChange(request);
  REQUIRE(change);
  scene.applyCordonChange(*change, NativeCordonDirection::Forward);
  auto invalid = NativeCordonRequest{scene.cordons()};
  invalid.records[0].boxes[0].maxs[0] = -1;
  CHECK_THROWS_AS(scene.prepareCordonChange(invalid), std::invalid_argument);
  CHECK(node.selected());
  CHECK(node.lineNumber() == binding);
  CHECK(layer->children() == siblings);
  CHECK(node.brush().bounds() == vm::bbox3d{{0, 0, 0}, {64, 64, 64}});
  CHECK(node.visibilityState() == VisibilityState::Inherited);
  if (legacy)
  {
    CHECK_THROWS_AS(scene.validateRemoval({&node}), std::invalid_argument);
    CHECK_THROWS_AS(
      control.validateRemoval({&brush(control.world())}), std::invalid_argument);
  }
  else
  {
    CHECK_NOTHROW(scene.validateRemoval({&node}));
    auto group = std::make_unique<GroupNode>(Group{"new"});
    auto matched = std::make_unique<GroupNode>(Group{"control"});
    scene.registerGroupChanges(group.get(), {{group.get(), layer}});
    control.registerGroupChanges(
      matched.get(), {{matched.get(), control.world().defaultLayer()}});
    CHECK(scene.nativeId(*group) == control.nativeId(*matched));
    layer->addChild(group.release());
    control.world().defaultLayer()->addChild(matched.release());
  }
  scene.applyCordonChange(*change, NativeCordonDirection::Backward);
  CHECK(scene.serialize(scene.world()) == control.serialize(control.world()));
}

TEST_CASE(
  "NativeCordon scene preserves hidden opaque and saved metadata authority", "[vmf]")
{
  const auto bounds = vm::bbox3d{131072.0};
  const auto source = fixture(false, "future_side { data retained }", true)
    + "visgroups { visgroup { name \"preserved\" visgroupid 100 color \"1 2 3\" } }\r\n"
      "future { output first output second }\r\n"
      "cordons { active 0 cordon { name \"saved\" box { mins \"(0 0 0)\" maxs \"(72 83 94)\" } } }";
  auto scene = VmfScene::read(source, bounds);
  auto& node = brush(scene.world());
  REQUIRE(node.visibilityState() == VisibilityState::Inherited);
  CHECK(node.nativeVisibility().wrapper);
  CHECK(node.effectiveNativeVisibility().hidden());
  CHECK_THROWS_AS(scene.validateRemoval({&node}), std::invalid_argument);
  auto request = NativeCordonRequest{scene.cordons()};
  request.records[0].boxes[0].maxs = {172, 183, 194};
  request.records[0].name = "live";
  auto change = scene.prepareCordonChange(request);
  REQUIRE(change);
  scene.applyCordonChange(*change, NativeCordonDirection::Forward);
  auto expected = source;
  expected.replace(
    expected.find("(72 83 94)"), std::string{"(72 83 94)"}.size(), "(172 183 194)");
  expected.replace(
    expected.find("\"saved\""), std::string{"\"saved\""}.size(), "\"live\"");
  CHECK(scene.serialize(scene.world()) == expected);
  CHECK(node.visibilityState() == VisibilityState::Inherited);
  CHECK(node.nativeVisibility().wrapper);
  CHECK(node.effectiveNativeVisibility().hidden());
  CHECK_THROWS_AS(scene.validateRemoval({&node}), std::invalid_argument);
  const auto metadata = SourceEditorMetadata::read(scene.document());
  REQUIRE(metadata.cordons.size() == 1);
  CHECK(metadata.cordons[0].name == "saved");
  CHECK(scene.cordons().records[0].name == "live");
  CHECK(scene.document().source() == source);
  scene.applyCordonChange(*change, NativeCordonDirection::Backward);
  CHECK(scene.serialize(scene.world()) == source);
  CHECK(node.visibilityState() == VisibilityState::Inherited);
  CHECK(node.nativeVisibility().wrapper);
  CHECK(node.effectiveNativeVisibility().hidden());
}

} // namespace tb::mdl

namespace tb::mdl
{
TEST_CASE(
  "VmfScene registered original brush face observation is live and stable",
  "[vmf][terrain-create]")
{
  const auto bounds = vm::bbox3d{4096};
  auto scene = VmfScene::read(fixture(), bounds);
  auto& node = brush(scene.world());
  for (size_t index = 0; index < node.brush().faceCount(); ++index)
  {
    const auto entry = scene.registeredBrushFaceEntry(node, index);
    REQUIRE(entry);
    CHECK(scene.document().decodedKey(*entry) == "side");
    auto edited = node.brush();
    edited.face(index).setMaterialName("synthetic/changed");
    REQUIRE_NOTHROW(scene.validateContents(node, NodeContents{edited}, bounds));
    node.setBrush(std::move(edited));
    CHECK(scene.registeredBrushFaceEntry(node, index) == entry);
  }
  CHECK_FALSE(scene.registeredBrushFaceEntry(node, node.brush().faceCount()));
  auto foreign = std::unique_ptr<BrushNode>{static_cast<BrushNode*>(node.clone(bounds))};
  CHECK_FALSE(scene.registeredBrushFaceEntry(*foreign, 0));
  auto copy = std::unique_ptr<BrushNode>{static_cast<BrushNode*>(node.clone(bounds))};
  scene.registerAdditions({copy.get()}, true, scene.world().defaultLayer());
  scene.world().defaultLayer()->addChild(copy.release());
  auto* generated =
    dynamic_cast<BrushNode*>(scene.world().defaultLayer()->children().back());
  REQUIRE(generated);
  CHECK_FALSE(scene.registeredBrushFaceEntry(*generated, 0));
}

TEST_CASE(
  "VmfScene Create displacement opaque hidden entity and read-only owners refuse",
  "[vmf][terrain-create]")
{
  const auto bounds = vm::bbox3d{4096};
  const auto kind = GENERATE(0, 1, 2, 3);
  const auto source = kind == 0   ? fixture(false, "unknown { opaque yes }")
                      : kind == 1 ? fixture(false, {}, true)
                      : kind == 2 ? brushEntityFixture()
                                  : fixture();
  auto scene = kind == 3 ? VmfScene::readReadOnlyPreview(source, bounds)
                         : VmfScene::read(source, bounds);
  auto* target = static_cast<BrushNode*>(nullptr);
  const auto visit = [&](auto&& self, Node& node) -> void {
    if (auto* candidate = dynamic_cast<BrushNode*>(&node))
      target = candidate;
    for (auto* child : node.children())
      self(self, *child);
  };
  visit(visit, scene.world());
  REQUIRE(target);
  auto& node = *target;
  CHECK_THROWS(scene.validateDisplacementCreation(
    node, node.brush().faces().front().lineNumber(), 2, bounds));
  CHECK(scene.serialize(scene.world()) == source);
}

TEST_CASE(
  "VmfScene Create displacement retained budget is idempotent and failed admission "
  "atomic",
  "[vmf][terrain-create]")
{
  const auto bounds = vm::bbox3d{4096};
  const auto loadedDocument = VmfDocument::parse(test::displacementBrushFixture(6));
  auto loadedSolid = std::string{};
  for (size_t id = 0; id < loadedDocument.entries().size(); ++id)
    if (loadedDocument.decodedKey(id) == "solid")
      loadedSolid = loadedDocument.serializeEntry(id);
  REQUIRE_FALSE(loadedSolid.empty());
  // Unique native IDs for the loaded terrain source, separate from the plain box.
  for (size_t id = 2; id <= 8; ++id)
  {
    const auto token = "id " + std::to_string(id);
    const auto at = loadedSolid.find(token);
    REQUIRE(at != std::string::npos);
    loadedSolid.replace(at, token.size(), "id " + std::to_string(id + 20));
  }
  const auto plainDocument = VmfDocument::parse(test::displacementCreationFixture());
  const auto original = plainDocument.serialize(
    {},
    std::vector<VmfStructuralEdit>{
      {VmfStructuralEdit::Type::Append, plainDocument.roots().front(), loadedSolid}});
  auto scene = VmfScene::read(original, bounds);
  auto* plain =
    dynamic_cast<BrushNode*>(scene.world().defaultLayer()->children().front());
  auto* loaded =
    dynamic_cast<BrushNode*>(scene.world().defaultLayer()->children().back());
  REQUIRE(plain);
  REQUIRE(loaded);
  auto parked = std::vector<std::unique_ptr<BrushNode>>{};
  auto roots = std::vector<Node*>{};
  // 248 * 4225 = 1,047,800 retained loaded samples, leaving 776.
  for (size_t i = 0; i < 247; ++i)
  {
    parked.emplace_back(static_cast<BrushNode*>(loaded->clone(bounds)));
    roots.push_back(parked.back().get());
  }
  REQUIRE_NOTHROW(scene.registerAdditions(roots, true));
  const auto side = plain->brush().faces().front().lineNumber();
  const auto before = plain->brush();
  const auto create = [&](const size_t power) {
    auto nodes = std::vector<std::pair<Node*, NodeContents>>{};
    nodes.emplace_back(plain, NodeContents{plain->brush()});
    scene.registerDisplacementCreation(nodes, side, power, bounds);
    plain->setBrush(std::get<Brush>(nodes.front().second.get()));
  };
  REQUIRE_NOTHROW(create(4)); // 289, leaves 487.
  const auto first = plain->brush();
  const auto saved = scene.serialize(scene.world());
  for (size_t i = 0; i < 4; ++i)
  {
    CHECK_NOTHROW(scene.validateContents(*plain, NodeContents{plain->brush()}, bounds));
    CHECK(scene.serialize(scene.world()) == saved);
    plain->setBrush(before); // Exact command-owned parked state, not generic editing.
    CHECK(scene.serialize(scene.world()) == original);
    plain->setBrush(first);
  }
  plain->setBrush(before);
  REQUIRE_NOTHROW(create(4)); // Another parked identity: leaves 198.
  plain->setBrush(before);
  for (size_t i = 0; i < 3; ++i)
    CHECK_THROWS(create(4));  // A refused first admission never spends the remaining 198.
  REQUIRE_NOTHROW(create(3)); // 81, leaves 117.
  plain->setBrush(before);
  REQUIRE_NOTHROW(create(3)); // 81, leaves 36.
  plain->setBrush(before);
  REQUIRE_NOTHROW(create(2)); // 25, leaves 11.
  plain->setBrush(before);
  CHECK_THROWS(create(2));
  CHECK(scene.serialize(scene.world()) == original);
}
} // namespace tb::mdl

namespace tb::mdl
{
TEST_CASE(
  "VmfScene Create displacement sloped native quad private row namespace",
  "[vmf][terrain-create]")
{
  const auto power = GENERATE(size_t{2}, size_t{3}, size_t{4});
  const auto bounds = vm::bbox3d{4096};
  const auto source = fixture(true);
  auto scene = VmfScene::read(source, bounds);
  auto& node = brush(scene.world());
  size_t index = 0;
  for (size_t i = 0; i < node.brush().faceCount(); ++i)
    if (node.brush().face(i).normal().z() > 0)
      index = i;
  const auto side = node.brush().face(index).lineNumber();
  auto nodes = std::vector<std::pair<Node*, NodeContents>>{};
  nodes.emplace_back(&node, NodeContents{node.brush()});
  REQUIRE_NOTHROW(scene.registerDisplacementCreation(nodes, side, power, bounds));
  node.setBrush(std::get<Brush>(nodes.front().second.get()));
  const auto mesh = node.brush().face(index).sourceDisplacement();
  REQUIRE(mesh);
  CHECK(mesh->positions() == mesh->basePositions());
  CHECK(
    mesh->positions().size() == ((size_t{1} << power) + 1) * ((size_t{1} << power) + 1));
  // Local generated row IDs are never an edit list for the scene document.
  CHECK_THROWS(mesh->editsFrom(*mesh));
  auto edited = *mesh;
  edited.setDistance(1, 1, 5);
  edited.setAlpha(1, 1, 42);
  edited.setOffset(1, 1, vm::vec3d{1, 2, 3});
  auto candidate = node.brush();
  candidate.face(index).setSourceDisplacement(edited);
  REQUIRE_NOTHROW(scene.validateContents(node, NodeContents{candidate}, bounds));
  node.setBrush(candidate);
  const auto saved = scene.serialize(scene.world());
  auto reopened = VmfScene::read(saved, bounds);
  const auto reloaded = brush(reopened.world()).brush().face(index).sourceDisplacement();
  REQUIRE(reloaded);
  CHECK(reloaded->positions() == edited.positions());
  CHECK(reloaded->alphas() == edited.alphas());
  auto foreign = VmfScene::read(source, bounds);
  auto& foreignNode = brush(foreign.world());
  auto forged = foreignNode.brush();
  forged.face(index).setSourceDisplacement(edited);
  CHECK_THROWS(foreign.validateContents(foreignNode, NodeContents{forged}, bounds));
  CHECK(foreign.serialize(foreign.world()) == source);
}
} // namespace tb::mdl

namespace tb::mdl
{
TEST_CASE(
  "VmfScene created terrain material Valve UV and shared rigid base workflow",
  "[vmf][terrain-create]")
{
  const auto power = GENERATE(size_t{2}, size_t{3}, size_t{4});
  const auto lockUv = GENERATE(false, true);
  const auto sloped = GENERATE(false, true);
  const auto bounds = vm::bbox3d{4096};
  const auto source = fixture(sloped);
  auto scene = VmfScene::read(source, bounds);
  auto& node = brush(scene.world());
  size_t top = 0;
  for (size_t i = 0; i < node.brush().faceCount(); ++i)
    if (node.brush().face(i).normal().z() > 0)
      top = i;
  const auto side = node.brush().face(top).lineNumber();
  // These are also legal BEFORE Create; neither save nor rebasing is involved.
  auto attributed = node.brush();
  attributed.face(top).setMaterialName("synthetic/terrain");
  auto uv = attributed.face(top).uvAttributes();
  uv.offset = {13, -7};
  uv.scale = {0.5f, 0.75f};
  REQUIRE(attributed.face(top).setUvAttributes(uv).is_success());
  REQUIRE_NOTHROW(scene.validateContents(node, NodeContents{attributed}, bounds));
  node.setBrush(attributed);
  auto nodes = std::vector<std::pair<Node*, NodeContents>>{};
  nodes.emplace_back(&node, NodeContents{node.brush()});
  REQUIRE_NOTHROW(scene.registerDisplacementCreation(nodes, side, power, bounds));
  node.setBrush(std::get<Brush>(nodes.front().second.get()));
  auto states = std::vector<Brush>{node.brush()};
  auto bytes = std::vector<std::string>{scene.serialize(scene.world())};
  const auto publish = [&](Brush candidate) {
    CAPTURE(power, lockUv, sloped, states.size());
    REQUIRE_NOTHROW(scene.validateContents(node, NodeContents{candidate}, bounds));
    node.setBrush(candidate);
    states.push_back(candidate);
    bytes.push_back(scene.serialize(scene.world()));
    CHECK(scene.serialize(scene.world()) == bytes.back());
    CHECK(scene.document().source() == source);
  };
  auto candidate = node.brush();
  auto mesh = *candidate.face(top).sourceDisplacement();
  mesh.setDistance(1, 1, 6);
  mesh.setAlpha(1, 1, 90);
  mesh.setOffset(1, 1, vm::vec3d{0.25, 0.5, 1});
  candidate.face(top).setSourceDisplacement(mesh);
  publish(candidate);
  candidate.face(top).setMaterialName("synthetic/painted");
  auto& sibling = candidate.face((top + 1) % candidate.faceCount());
  sibling.setMaterialName("synthetic/sibling");
  auto siblingUv = sibling.uvAttributes();
  siblingUv.offset = {17, 19};
  REQUIRE(sibling.setUvAttributes(siblingUv).is_success());
  publish(candidate);
  uv.offset = {-29, 31};
  uv.rotation = 45;
  REQUIRE(candidate.face(top).setUvAttributes(uv).is_success());
  publish(candidate);
  REQUIRE(candidate.transform(bounds, vm::translation_matrix(vm::vec3d{16, 8, 4}), lockUv)
            .is_success());
  publish(candidate);
  REQUIRE(candidate
            .transform(
              bounds,
              vm::rotation_matrix(vm::vec3d{0, 0, 1}, 0.37),
              lockUv,
              SourceTransformPolicy::ProperRotation)
            .is_success());
  publish(candidate);
  mesh = *candidate.face(top).sourceDisplacement();
  mesh.setDistance(1, 1, 11);
  mesh.setAlpha(1, 1, 123);
  candidate.face(top).setSourceDisplacement(mesh);
  publish(candidate);
  CHECK_THROWS(mesh.editsFrom(mesh)); // Private row namespace never becomes owner edits.
  // Independent surgical oracle: only existing plane/material/Valve UV value
  // tokens and one dispinfo append may differ from the untouched raw document.
  const auto savedDocument = VmfDocument::parse(bytes.back());
  const auto& originalDocument = scene.document();
  auto savedSides = std::vector<VmfEntryId>{};
  auto originalSides = std::vector<VmfEntryId>{};
  for (size_t id = 0; id < savedDocument.entries().size(); ++id)
    if (savedDocument.decodedKey(id) == "side")
      savedSides.push_back(id);
  for (size_t id = 0; id < originalDocument.entries().size(); ++id)
    if (originalDocument.decodedKey(id) == "side")
      originalSides.push_back(id);
  REQUIRE(savedSides.size() == originalSides.size());
  auto values = std::vector<VmfValueEdit>{};
  auto structure = std::vector<VmfStructuralEdit>{};
  const auto allowed =
    std::set<std::string>{"plane", "material", "uaxis", "vaxis", "rotation"};
  for (size_t i = 0; i < originalSides.size(); ++i)
  {
    for (const auto child : savedDocument.entries()[savedSides[i]].children)
    {
      const auto key = savedDocument.decodedKey(child);
      if (key == "dispinfo")
      {
        structure.push_back(
          {VmfStructuralEdit::Type::Append,
           originalSides[i],
           savedDocument.serializeEntry(child) + "\n"});
        continue;
      }
      for (const auto old : originalDocument.entries()[originalSides[i]].children)
      {
        if (
          originalDocument.decodedKey(old) != key
          || !originalDocument.entries()[old].value)
          continue;
        REQUIRE(savedDocument.entries()[child].value);
        const auto token =
          std::string{savedDocument.tokenText(*savedDocument.entries()[child].value)};
        if (token != originalDocument.tokenText(*originalDocument.entries()[old].value))
        {
          REQUIRE(allowed.contains(std::string{key}));
          values.push_back({old, token});
        }
      }
    }
  }
  REQUIRE(structure.size() == 1);
  CHECK(originalDocument.serialize(values, structure) == bytes.back());
  for (size_t i = states.size(); i-- > 0;)
  {
    node.setBrush(states[i]);
    CHECK(scene.serialize(scene.world()) == bytes[i]);
  }
  for (size_t i = 0; i < states.size(); ++i)
  {
    node.setBrush(states[i]);
    CHECK(scene.serialize(scene.world()) == bytes[i]);
  }
  auto reopened = VmfScene::read(bytes.back(), bounds);
  const auto reloaded = brush(reopened.world()).brush().face(top).sourceDisplacement();
  REQUIRE(reloaded);
  REQUIRE(reloaded->positions().size() == mesh.positions().size());
  for (size_t i = 0; i < mesh.positions().size(); ++i)
    CHECK(
      vm::is_equal(
        reloaded->positions()[i],
        mesh.positions()[i],
        SourceDisplacement::TransformEpsilon));
  CHECK(reloaded->alphas() == mesh.alphas());
}

TEST_CASE(
  "VmfScene created terrain refuses unmanaged base and nonrigid motion atomically",
  "[vmf][terrain-create]")
{
  const auto bounds = vm::bbox3d{4096};
  const auto kind = GENERATE(0, 1, 2, 3, 4, 5, 6);
  auto scene = VmfScene::read(fixture(), bounds);
  auto& node = brush(scene.world());
  const auto side = node.brush().face(0).lineNumber();
  auto nodes = std::vector<std::pair<Node*, NodeContents>>{};
  nodes.emplace_back(&node, NodeContents{node.brush()});
  scene.registerDisplacementCreation(nodes, side, 2, bounds);
  node.setBrush(std::get<Brush>(nodes.front().second.get()));
  const auto saved = scene.serialize(scene.world());
  auto candidate = node.brush();
  const auto originalMesh = candidate.face(0).sourceDisplacement();
  if (kind == 0)
  {
    REQUIRE(candidate.transform(bounds, vm::translation_matrix(vm::vec3d{1, 2, 3}), false)
              .is_success());
    candidate.face(0).setSourceDisplacement(*originalMesh);
  }
  else if (kind == 1)
  {
    candidate.face(0).setSourceDisplacement(originalMesh->translated({1, 2, 3}));
  }
  else
  {
    const auto scale = kind == 2   ? vm::vec3d{2, 2, 2}
                       : kind == 3 ? vm::vec3d{2, 1, 1}
                       : kind == 6 ? vm::vec3d{1 + 1e-13, 1 + 1e-13, 1 + 1e-13}
                                   : vm::vec3d{-1, 1, 1};
    // Strip only to construct a hostile unmanaged candidate; this is not an edit API.
    candidate.face(0).setSourceDisplacement(std::nullopt);
    auto transform = vm::scaling_matrix(scale);
    if (kind == 5)
      transform[1][0] = 0.25;
    REQUIRE(candidate.transform(bounds, transform, false).is_success());
    if (kind == 2 || kind == 6)
      candidate.face(0).setSourceDisplacement(originalMesh->uniformlyScaled(transform));
    else
      candidate.face(0).setSourceDisplacement(*originalMesh);
  }
  CHECK_THROWS(scene.validateContents(node, NodeContents{candidate}, bounds));
  const auto original = node.brush();
  node.setBrush(candidate);
  CHECK_FALSE(scene.registeredTranslatedCreatedDisplacementGroundBinding(node, 0));
  node.setBrush(original);
  CHECK(scene.registeredTranslatedCreatedDisplacementGroundBinding(node, 0) == side);
  CHECK(scene.serialize(scene.world()) == saved);
  CHECK(scene.document().source() == fixture());
}
} // namespace tb::mdl

namespace tb::mdl
{
TEST_CASE(
  "VmfScene created terrain side and owner identity cannot be borrowed",
  "[vmf][terrain-create]")
{
  const auto bounds = vm::bbox3d{4096};
  const auto source = fixture();
  auto scene = VmfScene::read(source, bounds);
  auto& node = brush(scene.world());
  auto nodes = std::vector<std::pair<Node*, NodeContents>>{};
  nodes.emplace_back(&node, NodeContents{node.brush()});
  scene.registerDisplacementCreation(nodes, node.brush().face(0).lineNumber(), 2, bounds);
  node.setBrush(std::get<Brush>(nodes.front().second.get()));
  const auto saved = scene.serialize(scene.world());
  const auto mesh = node.brush().face(0).sourceDisplacement();
  auto candidate = node.brush();
  candidate.face(0).setSourceDisplacement(std::nullopt);
  candidate.face(1).setSourceDisplacement(*mesh);
  CHECK_THROWS(scene.validateContents(node, NodeContents{candidate}, bounds));
  candidate = node.brush();
  candidate.face(1).setSourceDisplacement(*mesh);
  CHECK_THROWS(scene.validateContents(node, NodeContents{candidate}, bounds));
  auto foreign = VmfScene::read(source, bounds);
  auto& foreignNode = brush(foreign.world());
  CHECK_THROWS(foreign.validateContents(foreignNode, NodeContents{node.brush()}, bounds));
  auto copy = std::unique_ptr<BrushNode>{static_cast<BrushNode*>(node.clone(bounds))};
  CHECK_THROWS(scene.registerAdditions({copy.get()}, true, scene.world().defaultLayer()));
  CHECK(scene.serialize(scene.world()) == saved);
  CHECK(foreign.serialize(foreign.world()) == source);
}

TEST_CASE(
  "VmfScene Create still refuses geometry edits before registration",
  "[vmf][terrain-create]")
{
  const auto bounds = vm::bbox3d{4096};
  auto scene = VmfScene::read(fixture(), bounds);
  auto& node = brush(scene.world());
  auto candidate = node.brush();
  REQUIRE(candidate.transform(bounds, vm::translation_matrix(vm::vec3d{1, 2, 3}), false)
            .is_success());
  REQUIRE_NOTHROW(scene.validateContents(node, NodeContents{candidate}, bounds));
  node.setBrush(candidate);
  const auto saved = scene.serialize(scene.world());
  CHECK_THROWS(scene.validateDisplacementCreation(
    node, node.brush().face(0).lineNumber(), 2, bounds));
  CHECK(scene.serialize(scene.world()) == saved);
}

TEST_CASE(
  "VmfScene created tiny unshared base motion refuses admission and direct save",
  "[vmf][terrain-create][created-rigid]")
{
  const auto power = GENERATE(size_t{2}, size_t{3}, size_t{4});
  const auto rotation = GENERATE(false, true);
  const auto meshOnly = GENERATE(false, true);
  const auto lockUv = GENERATE(false, true);
  CAPTURE(power, rotation, meshOnly, lockUv);
  const auto bounds = vm::bbox3d{4096};
  const auto source = fixture();
  auto scene = VmfScene::read(source, bounds);
  auto& node = brush(scene.world());
  const auto side = node.brush().face(0).lineNumber();
  auto nodes = std::vector<std::pair<Node*, NodeContents>>{};
  nodes.emplace_back(&node, NodeContents{node.brush()});
  scene.registerDisplacementCreation(nodes, side, power, bounds);
  node.setBrush(std::get<Brush>(nodes.front().second.get()));
  const auto original = node.brush();
  const auto mesh = original.face(0).sourceDisplacement();
  REQUIRE(mesh);
  const auto saved = scene.serialize(scene.world());
  const auto transform = rotation ? vm::rotation_matrix(vm::vec3d{0, 0, 1}, 1e-10)
                                  : vm::translation_matrix(vm::vec3d{1e-8, 0, 0});
  auto candidate = original;
  if (meshOnly)
  {
    candidate.face(0).setSourceDisplacement(mesh->rigidlyTransformed(transform));
  }
  else
  {
    REQUIRE(candidate
              .transform(bounds, transform, lockUv, SourceTransformPolicy::ProperRotation)
              .is_success());
    auto index = std::optional<size_t>{};
    for (size_t i = 0; i < candidate.faceCount(); ++i)
      if (candidate.face(i).lineNumber() == side)
        index = i;
    REQUIRE(index);
    candidate.face(*index).setSourceDisplacement(*mesh);
  }
  CHECK_THROWS(scene.validateContents(node, NodeContents{candidate}, bounds));
  CHECK(scene.serialize(scene.world()) == saved);
  CHECK(scene.document().source() == source);
  node.setBrush(candidate);
  CHECK_FALSE(scene.registeredTranslatedCreatedDisplacementGroundBinding(node, 0));
  CHECK_THROWS(scene.serialize(scene.world()));
  node.setBrush(original);
  CHECK(scene.serialize(scene.world()) == saved);
  CHECK(scene.document().source() == source);
}

TEST_CASE(
  "VmfScene created tiny shared base motion retains real rigid permission",
  "[vmf][terrain-create][created-rigid]")
{
  const auto power = GENERATE(size_t{2}, size_t{3}, size_t{4});
  const auto rotation = GENERATE(false, true);
  const auto lockUv = GENERATE(false, true);
  CAPTURE(power, rotation, lockUv);
  const auto bounds = vm::bbox3d{4096};
  const auto source = fixture();
  auto scene = VmfScene::read(source, bounds);
  auto& node = brush(scene.world());
  auto nodes = std::vector<std::pair<Node*, NodeContents>>{};
  nodes.emplace_back(&node, NodeContents{node.brush()});
  scene.registerDisplacementCreation(
    nodes, node.brush().face(0).lineNumber(), power, bounds);
  node.setBrush(std::get<Brush>(nodes.front().second.get()));
  const auto original = node.brush();
  const auto saved = scene.serialize(scene.world());
  const auto transform = rotation ? vm::rotation_matrix(vm::vec3d{0, 0, 1}, 1e-10)
                                  : vm::translation_matrix(vm::vec3d{1e-8, 0, 0});
  auto candidate = original;
  REQUIRE(
    candidate.transform(bounds, transform, lockUv, SourceTransformPolicy::ProperRotation)
      .is_success());
  REQUIRE_NOTHROW(scene.validateContents(node, NodeContents{candidate}, bounds));
  node.setBrush(candidate);
  for (size_t i = 0; i < node.brush().faceCount(); ++i)
    if (node.brush().face(i).sourceDisplacement())
      CHECK(
        bool(scene.registeredTranslatedCreatedDisplacementGroundBinding(node, i))
        == !rotation);
  const auto moved = scene.serialize(scene.world());
  CHECK(moved != saved);
  CHECK(scene.serialize(scene.world()) == moved);
  CHECK(scene.document().source() == source);
  REQUIRE_NOTHROW(VmfScene::read(moved, bounds));
  node.setBrush(original);
  CHECK(scene.serialize(scene.world()) == saved);
}
} // namespace tb::mdl

namespace tb::mdl
{
TEST_CASE(
  "VmfScene unchanged original brush base observation is exact and read only",
  "[vmf][terrain-create]")
{
  const auto bounds = vm::bbox3d{4096};
  const auto source = fixture();
  auto scene = VmfScene::read(source, bounds);
  auto& node = brush(scene.world());
  const auto original = node.brush();
  REQUIRE(scene.hasUnchangedOriginalBrushBase(node));
  auto changed = original;
  changed.face(0).setMaterialName("synthetic/observed");
  auto uv = changed.face(0).uvAttributes();
  uv.offset = {13, -7};
  uv.scale = {0.5f, 0.75f};
  REQUIRE(changed.face(0).setUvAttributes(uv).is_success());
  node.setBrush(changed);
  CHECK(scene.hasUnchangedOriginalBrushBase(node));
  auto creation = std::vector<std::pair<Node*, NodeContents>>{};
  creation.emplace_back(&node, NodeContents{node.brush()});
  scene.registerDisplacementCreation(creation, changed.face(0).lineNumber(), 2, bounds);
  node.setBrush(std::get<Brush>(creation.front().second.get()));
  CHECK(scene.hasUnchangedOriginalBrushBase(node));
  auto painted = node.brush();
  auto mesh = *painted.face(0).sourceDisplacement();
  mesh.setDistance(1, 1, 4);
  painted.face(0).setSourceDisplacement(mesh);
  node.setBrush(painted);
  CHECK(scene.hasUnchangedOriginalBrushBase(node));
  auto foreign = std::unique_ptr<BrushNode>{static_cast<BrushNode*>(node.clone(bounds))};
  CHECK_FALSE(scene.hasUnchangedOriginalBrushBase(*foreign));
  auto moved = painted;
  REQUIRE(moved.transform(bounds, vm::translation_matrix(vm::vec3d{1e-8, 0, 0}), false)
            .is_success());
  node.setBrush(moved);
  CHECK_FALSE(scene.hasUnchangedOriginalBrushBase(node));
  node.setBrush(original);
  CHECK(scene.hasUnchangedOriginalBrushBase(node));
  auto aliased = original;
  aliased.face(0).setFilePosition(aliased.face(1).lineNumber(), 0);
  node.setBrush(aliased);
  CHECK_FALSE(scene.hasUnchangedOriginalBrushBase(node));
  node.setBrush(original);
  auto fresh = original;
  for (auto& face : fresh.faces())
    face.setFilePosition(0, 0);
  auto copy = std::make_unique<BrushNode>(std::move(fresh));
  scene.registerAdditions({copy.get()}, false, scene.world().defaultLayer());
  auto* generated = copy.get();
  scene.world().defaultLayer()->addChild(copy.release());
  CHECK_FALSE(scene.hasUnchangedOriginalBrushBase(*generated));
  CHECK_FALSE(scene.displacementCreationTargetBinding(*generated, 0));
  auto preview = VmfScene::readReadOnlyPreview(source, bounds);
  CHECK_FALSE(preview.hasUnchangedOriginalBrushBase(brush(preview.world())));
  CHECK(scene.document().source() == source);
}
} // namespace tb::mdl

namespace tb::mdl
{
TEST_CASE(
  "VmfScene translated created Ground exact linear frame not proper rotation",
  "[vmf][ground][translated-create]")
{
  const auto power = GENERATE(size_t{2}, size_t{3}, size_t{4});
  const auto lockUv = GENERATE(false, true);
  const auto bounds = vm::bbox3d{4096};
  const auto source = fixture();
  auto scene = VmfScene::read(source, bounds);
  auto& node = brush(scene.world());
  const auto top = node.brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(top);
  const auto binding = node.brush().face(*top).lineNumber();
  const auto entry = scene.registeredBrushFaceEntry(node, *top);
  auto nodes = std::vector<std::pair<Node*, NodeContents>>{};
  nodes.emplace_back(&node, NodeContents{node.brush()});
  scene.registerDisplacementCreation(nodes, binding, power, bounds);
  node.setBrush(std::get<Brush>(nodes.front().second.get()));
  const auto baseline = node.brush();
  const auto before = scene.serialize(scene.world());
  CHECK(
    scene.registeredTranslatedCreatedDisplacementGroundBinding(node, *top) == binding);
  const auto findMesh = [&]() {
    auto index = std::optional<size_t>{};
    for (size_t i = 0; i < node.brush().faceCount(); ++i)
      if (node.brush().face(i).lineNumber() == binding)
        index = i;
    REQUIRE(index);
    return *index;
  };
  SECTION("composed integer and binary fractional translations")
  {
    for (const auto delta : {vm::vec3d{16, -8, 7.125}, vm::vec3d{-4.5, 2.25, -3.5}})
    {
      auto moved = node.brush();
      REQUIRE(
        moved.transform(bounds, vm::translation_matrix(delta), lockUv).is_success());
      REQUIRE_NOTHROW(scene.validateContents(node, NodeContents{moved}, bounds));
      node.setBrush(std::move(moved));
      const auto current = findMesh();
      CHECK(
        scene.registeredTranslatedCreatedDisplacementGroundBinding(node, current)
        == binding);
      CHECK(scene.registeredBrushFaceEntry(node, current) == entry);
      CHECK_FALSE(scene.hasUnchangedOriginalBrushBase(node));
      CHECK(scene.hasKnownOriginalDisplacementSurface(node, current));
      const auto saved = scene.serialize(scene.world());
      for (size_t repeat = 0; repeat < 3; ++repeat)
      {
        CHECK(
          scene.registeredTranslatedCreatedDisplacementGroundBinding(node, current)
          == binding);
        CHECK(scene.serialize(scene.world()) == saved);
        CHECK(scene.document().source() == source);
      }
      auto clone =
        std::unique_ptr<BrushNode>{static_cast<BrushNode*>(node.clone(bounds))};
      CHECK_FALSE(
        scene.registeredTranslatedCreatedDisplacementGroundBinding(*clone, current));
    }
  }
  SECTION("all proper rotations including exact quarter matrix refuse Ground only")
  {
    const auto kind = GENERATE(0, 1, 2, 3, 4, 5);
    auto transform =
      kind == 3   ? vm::rotation_matrix(vm::vec3d{1, 0, 0}, vm::to_radians(90.0))
      : kind == 4 ? vm::rotation_matrix(vm::vec3d{0, 1, 0}, vm::to_radians(90.0))
                  : vm::rotation_matrix(
                      vm::vec3d{0, 0, 1},
                      vm::to_radians(
                        kind == 0   ? 90.0
                        : kind == 1 ? 180.0
                                    : 37.25));
    if (kind == 5)
    {
      transform = vm::mat4x4d::identity();
      transform[0][0] = 0;
      transform[0][1] = 1;
      transform[1][0] = -1;
      transform[1][1] = 0;
    }
    auto rotated = baseline;
    REQUIRE(
      rotated.transform(bounds, transform, lockUv, SourceTransformPolicy::ProperRotation)
        .is_success());
    REQUIRE_NOTHROW(scene.validateContents(node, NodeContents{rotated}, bounds));
    node.setBrush(std::move(rotated));
    CHECK_NOTHROW(scene.serialize(scene.world()));
    CHECK_FALSE(
      scene.registeredTranslatedCreatedDisplacementGroundBinding(node, findMesh()));
  }
  node.setBrush(baseline);
  CHECK(
    scene.registeredTranslatedCreatedDisplacementGroundBinding(node, *top) == binding);
  CHECK(scene.serialize(scene.world()) == before);
  auto preview = VmfScene::readReadOnlyPreview(before, bounds);
  auto& previewNode = brush(preview.world());
  const auto previewTop = previewNode.brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(previewTop);
  CHECK_FALSE(preview.registeredTranslatedCreatedDisplacementGroundBinding(
    previewNode, *previewTop));
}
} // namespace tb::mdl

namespace tb::mdl
{
TEST_CASE(
  "VmfScene loaded original Ground typed frame whole hull and native rows",
  "[vmf][ground][translated-original]")
{
  const auto layout = GENERATE(false, true);
  const auto bounds = vm::bbox3d{4096};
  const auto source =
    layout ? fixture(false, test::displacementBlock()) : test::displacementBrushFixture();
  auto scene = VmfScene::read(source, bounds);
  auto& node = brush(scene.world());
  const auto top = node.brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(top);
  const auto binding = node.brush().face(*top).lineNumber();
  const auto baseline = node.brush();
  const auto originalMesh = *baseline.face(*top).sourceDisplacement();
  REQUIRE(
    scene.registeredTranslatedOriginalDisplacementGroundBinding(node, *top) == binding);
  CHECK_FALSE(scene.registeredTranslatedCreatedDisplacementGroundBinding(node, *top));
  SECTION("loaded translation uses current full native hull")
  {
    auto moved = baseline;
    REQUIRE(
      moved.transform(bounds, vm::translation_matrix(vm::vec3d{16, -8, 7.125}), true)
        .is_success());
    node.setBrush(moved);
    CHECK(
      scene.registeredTranslatedOriginalDisplacementGroundBinding(node, *top) == binding);
    CHECK_FALSE(scene.registeredTranslatedCreatedDisplacementGroundBinding(node, *top));
    CHECK_FALSE(scene.hasUnchangedOriginalBrushBase(node));
    CHECK(scene.hasKnownOriginalDisplacementSurface(node, *top));
    auto alias = BrushNode{moved};
    alias.setFilePosition(node.lineNumber(), 0);
    CHECK_FALSE(scene.registeredTranslatedOriginalDisplacementGroundBinding(alias, *top));
    auto preview = VmfScene::readReadOnlyPreview(source, bounds);
    CHECK_FALSE(preview.registeredTranslatedOriginalDisplacementGroundBinding(
      brush(preview.world()), *top));
  }
  SECTION("mesh only and bare base only tiny movement are not shared intent")
  {
    const auto meshOnly = GENERATE(false, true);
    const auto delta = GENERATE(vm::vec3d{1, 2, 3}, vm::vec3d{0.00000001, 0, 0});
    auto changed = baseline;
    changed.face(*top).setSourceDisplacement(std::nullopt);
    if (!meshOnly)
      REQUIRE(
        changed.transform(bounds, vm::translation_matrix(delta), false).is_success());
    changed.face(*top).setSourceDisplacement(
      meshOnly ? originalMesh.translated(delta) : originalMesh);
    node.setBrush(changed);
    CHECK_FALSE(scene.registeredTranslatedOriginalDisplacementGroundBinding(node, *top));
  }
  SECTION("unmanaged typed near-unit scale actually reaches observer")
  {
    const auto scale = GENERATE(1.00000001, 2.0, 0.5);
    const auto frame = vm::scaling_matrix(vm::vec3d{scale, scale, scale});
    auto changed = baseline;
    changed.face(*top).setSourceDisplacement(std::nullopt);
    REQUIRE(changed.transform(bounds, frame, false).is_success());
    changed.face(*top).setSourceDisplacement(originalMesh.uniformlyScaled(frame));
    node.setBrush(changed);
    CHECK_FALSE(scene.registeredTranslatedOriginalDisplacementGroundBinding(node, *top));
    CHECK_FALSE(scene.registeredTranslatedCreatedDisplacementGroundBinding(node, *top));
  }
  SECTION("proper and near-identity rotations are not translation")
  {
    const auto angle = GENERATE(0.37, 0.00000001);
    auto changed = baseline;
    REQUIRE(changed
              .transform(
                bounds,
                vm::rotation_matrix(vm::vec3d{0, 0, 1}, angle),
                false,
                SourceTransformPolicy::ProperRotation)
              .is_success());
    node.setBrush(changed);
    CHECK_FALSE(scene.registeredTranslatedOriginalDisplacementGroundBinding(node, *top));
  }
  SECTION("reflection shear and changed sibling hull reach observer and refuse")
  {
    const auto kind = GENERATE(0, 1, 2);
    auto frame = vm::mat4x4d::identity();
    if (kind == 0)
      frame = vm::scaling_matrix(vm::vec3d{-1, 1, 1});
    else if (kind == 1)
      frame[1][0] = 0.125;
    else
      frame = vm::scaling_matrix(vm::vec3d{0.5, 1, 1});
    auto changed = baseline;
    changed.face(*top).setSourceDisplacement(std::nullopt);
    REQUIRE(changed.transform(bounds, frame, false).is_success());
    changed.face(*top).setSourceDisplacement(originalMesh);
    node.setBrush(changed);
    CHECK_FALSE(scene.registeredTranslatedOriginalDisplacementGroundBinding(node, *top));
  }
  SECTION("native side alias cannot borrow original rows")
  {
    auto changed = baseline;
    const auto sibling = (*top + 1) % changed.faceCount();
    changed.face(sibling).setFilePosition(binding, 0);
    node.setBrush(changed);
    CHECK_FALSE(scene.registeredTranslatedOriginalDisplacementGroundBinding(node, *top));
  }
  SECTION("foreign matching geometry with distinct native row spelling refuses")
  {
    auto foreignSource = source;
    const auto at = foreignSource.find("distances");
    REQUIRE(at != std::string::npos);
    const auto row = foreignSource.find("row0", at);
    REQUIRE(row != std::string::npos);
    const auto value = foreignSource.find('"', row + 4);
    REQUIRE(value != std::string::npos);
    foreignSource.insert(value + 1, " "); // Change native row text, not trivia.
    auto foreign = VmfScene::read(foreignSource, bounds);
    const auto& foreignBrush = brush(foreign.world()).brush();
    const auto foreignTop = foreignBrush.findFace(vm::vec3d{0, 0, 1});
    REQUIRE(foreignTop);
    const auto& foreignMesh = foreignBrush.face(*foreignTop).sourceDisplacement();
    REQUIRE(foreignMesh);
    REQUIRE(foreignMesh->positions() == originalMesh.positions());
    REQUIRE(foreignMesh->basePositions() == originalMesh.basePositions());
    REQUIRE(foreignMesh->indices() == originalMesh.indices());
    auto structure = std::vector<VmfStructuralEdit>{};
    REQUIRE_THROWS_AS(
      foreignMesh->editsFrom(originalMesh, structure), std::invalid_argument);
    auto changed = baseline;
    changed.face(*top).setSourceDisplacement(*foreignMesh);
    node.setBrush(changed);
    CHECK_FALSE(scene.registeredTranslatedOriginalDisplacementGroundBinding(node, *top));
  }
  node.setBrush(baseline);
  CHECK(
    scene.registeredTranslatedOriginalDisplacementGroundBinding(node, *top) == binding);
  CHECK(scene.serialize(scene.world()) == source);
}
} // namespace tb::mdl

namespace tb::mdl
{
TEST_CASE(
  "VmfScene loaded original Ground refuses opaque native owners and references",
  "[vmf][ground][translated-original]")
{
  const auto hazard = GENERATE(0, 1, 2, 3);
  auto source = test::displacementBrushFixture();
  if (hazard == 0)
    source += "future_root { key opaque }\n";
  else if (hazard == 1)
    source += "entity { id 99 classname info_overlay sides \"8\" }\n";
  else
  {
    const auto at = source.find("side { id 3");
    REQUIRE(at != std::string::npos);
    const auto body = source.find("\n", at);
    REQUIRE(body != std::string::npos);
    source.insert(
      body,
      hazard == 2 ? " future_attachment { key opaque } "
                  : " point_data { future_cache opaque } ");
  }
  auto scene = VmfScene::read(source, vm::bbox3d{4096});
  auto& node = brush(scene.world());
  const auto top = node.brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(top);
  translate(node);
  CHECK_FALSE(scene.registeredTranslatedOriginalDisplacementGroundBinding(node, *top));
  CHECK_FALSE(scene.registeredTranslatedCreatedDisplacementGroundBinding(node, *top));
}

TEST_CASE(
  "VmfScene world Z Ground observes actual loaded ownership and stored frame",
  "[vmf][SourcePropWorldZGround]")
{
  const auto layout = GENERATE(false, true);
  const auto bounds = vm::bbox3d{4096};
  const auto source =
    layout ? fixture(false, test::displacementBlock()) : test::displacementBrushFixture();
  auto scene = VmfScene::read(source, bounds);
  auto& node = brush(scene.world());
  const auto top = node.brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(top);
  const auto baseline = node.brush();
  const auto binding = baseline.face(*top).lineNumber();
  const auto resolve = [&]() -> size_t {
    for (size_t i = 0; i < node.brush().faceCount(); ++i)
      if (node.brush().face(i).lineNumber() == binding)
        return i;
    FAIL("Native target binding disappeared");
  };
  CHECK_FALSE(scene.registeredWorldZOriginalDisplacementGroundBinding(node, resolve()));
  auto rotated = baseline;
  REQUIRE(rotated
            .transform(
              bounds,
              vm::rotation_matrix(vm::vec3d{0, 0, 1}, vm::to_radians(37.25)),
              true,
              SourceTransformPolicy::ProperRotation)
            .is_success());
  node.setBrush(rotated);
  REQUIRE(
    scene.registeredWorldZOriginalDisplacementGroundBinding(node, resolve()) == binding);
  CHECK_FALSE(scene.registeredWorldZCreatedDisplacementGroundBinding(node, resolve()));
  CHECK_FALSE(
    scene.registeredTranslatedOriginalDisplacementGroundBinding(node, resolve()));
  const auto positive = node.brush();
  const auto mesh = *positive.face(resolve()).sourceDisplacement();
  SECTION("nonidentity cardinal tiny and negative rotations retain explicit lineage")
  {
    const auto degrees = GENERATE(90.0, -23.5, 0.00000001);
    auto candidate = baseline;
    auto frame = vm::rotation_matrix(vm::vec3d{0, 0, 1}, vm::to_radians(degrees));
    if (degrees == 90)
    {
      frame = vm::mat4x4d::identity();
      frame[0][0] = frame[1][1] = 0;
      frame[0][1] = 1;
      frame[1][0] = -1;
    }
    REQUIRE(
      candidate.transform(bounds, frame, false, SourceTransformPolicy::ProperRotation)
        .is_success());
    node.setBrush(candidate);
    CHECK(
      scene.registeredWorldZOriginalDisplacementGroundBinding(node, resolve())
      == binding);
  }
  SECTION("passed address must be the actual live owner")
  {
    auto alias = BrushNode{positive};
    alias.setFilePosition(node.lineNumber(), 0);
    CHECK_FALSE(
      scene.registeredWorldZOriginalDisplacementGroundBinding(alias, resolve()));
    CHECK_FALSE(scene.registeredWorldZCreatedDisplacementGroundBinding(alias, resolve()));
  }
  SECTION("wrong native parent and detached live owner cannot lend lineage")
  {
    const auto detached = GENERATE(false, true);
    auto* parent = node.parent();
    auto group = std::make_unique<GroupNode>(Group{"foreign Ground parent"});
    group->setFilePosition(999999, 1);
    parent->removeChild(&node);
    if (!detached)
    {
      parent->addChild(group.get());
      group->addChild(&node);
    }
    CHECK_FALSE(scene.registeredWorldZOriginalDisplacementGroundBinding(node, resolve()));
    CHECK_FALSE(scene.registeredWorldZCreatedDisplacementGroundBinding(node, resolve()));
    if (!detached)
    {
      group->removeChild(&node);
      parent->removeChild(group.get());
    }
    parent->addChild(&node);
  }
  SECTION("already oriented native load is not an immutable axis baseline")
  {
    const auto rotatedText = scene.serialize(scene.world());
    auto reloaded = VmfScene::read(rotatedText, bounds);
    auto& other = brush(reloaded.world());
    auto candidate = other.brush();
    REQUIRE(candidate
              .transform(
                bounds,
                vm::rotation_matrix(vm::vec3d{0, 0, 1}, vm::to_radians(-23.5)),
                false,
                SourceTransformPolicy::ProperRotation)
              .is_success());
    other.setBrush(candidate);
    const auto otherTop = other.brush().findFace(vm::vec3d{0, 0, 1});
    REQUIRE(otherTop);
    CHECK_FALSE(
      reloaded.registeredWorldZOriginalDisplacementGroundBinding(other, *otherTop));
  }
  SECTION("actual proper 3D save remains positive but Ground rejects tilt")
  {
    const auto angle = GENERATE(0.37, 0.00000001);
    const auto axis = GENERATE(vm::vec3d{1, 0, 0}, vm::vec3d{0, 1, 0});
    auto candidate = positive;
    REQUIRE(candidate
              .transform(
                bounds,
                vm::rotation_matrix(axis, angle),
                false,
                SourceTransformPolicy::ProperRotation)
              .is_success());
    node.setBrush(candidate);
    CHECK_FALSE(scene.registeredWorldZOriginalDisplacementGroundBinding(node, resolve()));
    CHECK_NOTHROW(scene.serialize(scene.world()));
  }
  SECTION("typed scale including next representable unit reaches observation")
  {
    const auto scale = GENERATE(0x1.0000000000001p+0, 1.00000001, 2.0);
    const auto frame = vm::scaling_matrix(vm::vec3d{scale, scale, scale});
    auto candidate = positive;
    candidate.face(resolve()).setSourceDisplacement(std::nullopt);
    REQUIRE(candidate.transform(bounds, frame, false).is_success());
    const auto target = candidate.findFace(vm::vec3d{0, 0, 1});
    REQUIRE(target);
    candidate.face(*target).setSourceDisplacement(mesh.uniformlyScaled(frame));
    node.setBrush(candidate);
    CHECK_FALSE(scene.registeredWorldZOriginalDisplacementGroundBinding(node, resolve()));
  }
  SECTION("whole hull shear reflection and sibling movement reach observation")
  {
    const auto kind = GENERATE(0, 1, 2, 3);
    auto frame = vm::mat4x4d::identity();
    if (kind == 0)
      frame[1][0] = 0.125;
    if (kind == 1)
      frame[1][0] = 0.00000000000001;
    if (kind == 2)
      frame[0][0] = -1;
    if (kind == 3)
    {
      frame[2][2] = 0.5;
      frame[3][2] = 0.5 * mesh.basePositions().front().z();
    } // Scale about the selected top: only bottom/sibling geometry changes.
    auto candidate = positive;
    candidate.face(resolve()).setSourceDisplacement(std::nullopt);
    REQUIRE(candidate.transform(bounds, frame, false).is_success());
    for (auto& face : candidate.faces())
      if (face.lineNumber() == binding)
      {
        if (kind == 3)
        {
          const auto& before = positive.face(resolve());
          REQUIRE(face.points() == before.points());
          const auto vertices = face.vertexPositions();
          const auto original = before.vertexPositions();
          REQUIRE(std::is_permutation(
            vertices.begin(), vertices.end(), original.begin(), original.end()));
          REQUIRE(candidate.bounds().min.z() != positive.bounds().min.z());
        }
        face.setSourceDisplacement(kind == 1 ? mesh.rigidlyTransformed(frame) : mesh);
      }
    node.setBrush(candidate);
    CHECK_FALSE(scene.registeredWorldZOriginalDisplacementGroundBinding(node, resolve()));
  }
  SECTION("mesh only or hull only intent cannot borrow matching top normals")
  {
    const auto meshOnly = GENERATE(false, true);
    auto candidate = meshOnly ? baseline : positive;
    for (auto& face : candidate.faces())
      if (face.lineNumber() == binding)
        face.setSourceDisplacement(
          meshOnly ? mesh : *baseline.face(*top).sourceDisplacement());
    node.setBrush(candidate);
    CHECK_FALSE(scene.registeredWorldZOriginalDisplacementGroundBinding(node, resolve()));
  }
  SECTION("foreign same scalar geometry differs inside original quoted row")
  {
    auto foreignText = source;
    const auto row = foreignText.find("row0", foreignText.find("distances"));
    REQUIRE(row != std::string::npos);
    const auto value = foreignText.find('"', row + 4);
    REQUIRE(value != std::string::npos);
    foreignText.insert(value + 1, " ");
    auto foreign = VmfScene::read(foreignText, bounds);
    auto candidate = brush(foreign.world()).brush();
    REQUIRE(candidate
              .transform(
                bounds,
                vm::rotation_matrix(vm::vec3d{0, 0, 1}, vm::to_radians(37.25)),
                true,
                SourceTransformPolicy::ProperRotation)
              .is_success());
    const auto ft = candidate.findFace(vm::vec3d{0, 0, 1});
    REQUIRE(ft);
    const auto foreignMesh = *candidate.face(*ft).sourceDisplacement();
    REQUIRE(foreignMesh.positions() == mesh.positions());
    auto structure = std::vector<VmfStructuralEdit>{};
    REQUIRE_THROWS_AS(foreignMesh.editsFrom(mesh, structure), std::invalid_argument);
    candidate = positive;
    candidate.face(resolve()).setSourceDisplacement(foreignMesh);
    node.setBrush(candidate);
    CHECK_FALSE(scene.registeredWorldZOriginalDisplacementGroundBinding(node, resolve()));
  }
  SECTION("public nonaffine and nonfinite frames refuse upstream without mutation")
  {
    const auto kind = GENERATE(0, 1, 2);
    auto frame = vm::mat4x4d::identity();
    if (kind == 0)
      frame[0][3] = 0.00000000000001;
    if (kind == 1)
      frame[3][0] = std::numeric_limits<double>::infinity();
    if (kind == 2)
      frame[0][0] = std::numeric_limits<double>::quiet_NaN();
    // No public seam can install this invalid stored frame. This is upstream
    // native refusal coverage, not an exercised observer finite/affine branch.
    const auto unchanged = mesh;
    REQUIRE_THROWS_AS(mesh.rigidlyTransformed(frame), std::invalid_argument);
    CHECK(mesh == unchanged);
    CHECK(node.brush() == positive);
    CHECK(
      scene.registeredWorldZOriginalDisplacementGroundBinding(node, resolve())
      == binding);
  }
  SECTION("all native sides and full mesh count remain authoritative")
  {
    const auto duplicateMesh = GENERATE(false, true);
    auto candidate = positive;
    const auto sibling = (resolve() + 1) % candidate.faceCount();
    if (duplicateMesh)
      candidate.face(sibling).setSourceDisplacement(mesh);
    else
      candidate.face(sibling).setFilePosition(binding, 0);
    node.setBrush(candidate);
    CHECK_FALSE(scene.registeredWorldZOriginalDisplacementGroundBinding(node, resolve()));
  }
  node.setBrush(positive);
  const auto bytes = scene.serialize(scene.world());
  for (size_t i = 0; i < 3; ++i)
  {
    CHECK(
      scene.registeredWorldZOriginalDisplacementGroundBinding(node, resolve())
      == binding);
    CHECK(scene.serialize(scene.world()) == bytes);
  }
  node.setBrush(baseline);
  CHECK(scene.serialize(scene.world()) == source);
}

TEST_CASE(
  "VmfScene world Z Ground retains opaque reference version and preview guards",
  "[vmf][SourcePropWorldZGround]")
{
  const auto hazard = GENERATE(0, 1, 2, 3, 4, 5);
  auto source = test::displacementBrushFixture();
  if (hazard == 0)
    source += "future_root { key opaque }\n";
  if (hazard == 1)
    source += "entity { id 99 classname info_overlay sides \"8\" }\n";
  if (hazard == 2 || hazard == 3)
  {
    const auto at = source.find("side { id 3");
    REQUIRE(at != std::string::npos);
    const auto body = source.find('\n', at);
    REQUIRE(body != std::string::npos);
    source.insert(
      body,
      hazard == 2 ? " future_attachment { key opaque } "
                  : " point_data { future_cache opaque } ");
  }
  if (hazard == 4)
  {
    // The fixture has no version block; construct the unsupported version explicitly.
    source = "versioninfo { formatversion 101 }\n" + source;
  }
  const auto bounds = vm::bbox3d{4096};
  auto scene = hazard == 5 ? VmfScene::readReadOnlyPreview(source, bounds)
                           : VmfScene::read(source, bounds);
  auto& node = brush(scene.world());
  const auto top = node.brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(top);
  const auto binding = node.brush().face(*top).lineNumber();
  auto current = node.brush();
  REQUIRE(current
            .transform(
              bounds,
              vm::rotation_matrix(vm::vec3d{0, 0, 1}, vm::to_radians(37.25)),
              false,
              SourceTransformPolicy::ProperRotation)
            .is_success());
  node.setBrush(current);
  const auto target = node.brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(target);
  REQUIRE(node.brush().face(*target).lineNumber() == binding);
  CHECK_FALSE(scene.registeredWorldZOriginalDisplacementGroundBinding(node, *target));
  CHECK_FALSE(scene.registeredWorldZCreatedDisplacementGroundBinding(node, *target));
  CHECK(scene.document().source() == source);
}

TEST_CASE(
  "VmfScene world Z created Ground requires actual nonnull immutable private origin",
  "[vmf][SourcePropWorldZGround]")
{
  const auto loadedForeign = GENERATE(false, true);
  const auto bounds = vm::bbox3d{4096};
  const auto source = fixture();
  auto scene = VmfScene::read(source, bounds);
  auto& node = brush(scene.world());
  const auto top = node.brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(top);
  const auto binding = node.brush().face(*top).lineNumber();
  auto contents = std::vector<std::pair<Node*, NodeContents>>{};
  contents.emplace_back(&node, NodeContents{node.brush()});
  scene.registerDisplacementCreation(contents, binding, 2, bounds);
  node.setBrush(std::get<Brush>(contents.front().second.get()));
  const auto createdBytes = scene.serialize(scene.world());
  const auto frame = vm::rotation_matrix(vm::vec3d{0, 0, 1}, vm::to_radians(37.25));
  auto current = node.brush();
  REQUIRE(current.transform(bounds, frame, true, SourceTransformPolicy::ProperRotation)
            .is_success());
  node.setBrush(current);
  const auto target = node.brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(target);
  REQUIRE(node.brush().face(*target).lineNumber() == binding);
  REQUIRE(
    scene.registeredWorldZCreatedDisplacementGroundBinding(node, *target) == binding);
  CHECK_FALSE(scene.registeredWorldZOriginalDisplacementGroundBinding(node, *target));
  auto other = VmfScene::read(loadedForeign ? createdBytes : source, bounds);
  auto& foreignNode = brush(other.world());
  const auto foreignTop = foreignNode.brush().findFace(vm::vec3d{0, 0, 1});
  REQUIRE(foreignTop);
  if (!loadedForeign)
  {
    auto foreignContents = std::vector<std::pair<Node*, NodeContents>>{};
    foreignContents.emplace_back(&foreignNode, NodeContents{foreignNode.brush()});
    other.registerDisplacementCreation(
      foreignContents, foreignNode.brush().face(*foreignTop).lineNumber(), 2, bounds);
    foreignNode.setBrush(std::get<Brush>(foreignContents.front().second.get()));
  }
  auto foreignHull = foreignNode.brush();
  REQUIRE(
    foreignHull.transform(bounds, frame, true, SourceTransformPolicy::ProperRotation)
      .is_success());
  const auto foreignTarget = foreignHull.findFace(vm::vec3d{0, 0, 1});
  REQUIRE(foreignTarget);
  const auto foreignMesh = *foreignHull.face(*foreignTarget).sourceDisplacement();
  const auto mesh = *current.face(*target).sourceDisplacement();
  REQUIRE(foreignMesh.positions() == mesh.positions());
  REQUIRE(foreignMesh.basePositions() == mesh.basePositions());
  auto hostile = current;
  hostile.face(*target).setSourceDisplacement(foreignMesh);
  node.setBrush(hostile);
  CHECK_FALSE(scene.registeredWorldZCreatedDisplacementGroundBinding(node, *target));
  CHECK_FALSE(scene.registeredWorldZOriginalDisplacementGroundBinding(node, *target));
  node.setBrush(current);
  CHECK(scene.registeredWorldZCreatedDisplacementGroundBinding(node, *target) == binding);
  auto alias = BrushNode{current};
  alias.setFilePosition(node.lineNumber(), 0);
  CHECK_FALSE(scene.registeredWorldZCreatedDisplacementGroundBinding(alias, *target));
  CHECK_NOTHROW(scene.serialize(scene.world()));
}

TEST_CASE("VmfScene numeric fields keep classic stream parsing", "[vmf][SourcePlaneText]")
{
  // Plain decimal text takes a fast parser; every other form keeps the stream
  // parser, so acceptance, values and refusal reasons must not change.
  const auto bounds = vm::bbox3d{4096};
  const auto canonical = fixture();
  const auto expected = brush(VmfScene::read(canonical, bounds).world()).brush();
  const auto withPlane = [&](const std::string& plane) {
    auto bytes = canonical;
    const auto original = std::string{"(0 0 0) (0 64 0) (0 0 64)"};
    bytes.replace(bytes.find(original), original.size(), plane);
    return bytes;
  };

  SECTION("equivalent spellings load identical brushes")
  {
    const auto plane = GENERATE(
      std::string{"(.0 0. -0) (0 64. 0) (0 0 6.4e1)"},
      std::string{"(0 0 0)(0 64 0)(0 0 64)"},
      std::string{" (0 0 0)\t(0 64 0) (0 0 640E-1) "},
      std::string{"(0 0 0) (0 64 0) (0 0 64.000000000000000000000001)"},
      std::string{"(+0 0 0) (0 +64 0) (0 0 64)"},
      std::string{"(0 0 0) (0 64 0) (0 0 6400e-2)"});
    CAPTURE(plane);
    CHECK(brush(VmfScene::read(withPlane(plane), bounds).world()).brush() == expected);

    auto uv = canonical;
    const auto axis = std::string{"\"[1 0 0 0.1] 0.25\""};
    uv.replace(uv.find(axis), axis.size(), "\"[1. 0 -0 .1] 25e-2\"");
    CHECK(brush(VmfScene::read(uv, bounds).world()).brush() == expected);
  }

  SECTION("malformed numbers keep their refusal reasons")
  {
    const auto [plane, reason] = GENERATE(
      std::pair{std::string{"(0 0 0) (0 64 0) (0 0 64e)"}, "invalid finite number"},
      std::pair{std::string{"(0 0 0) (0 64 0) (0 0 1e400)"}, "invalid finite number"},
      std::pair{std::string{"(0 0 0) (0 64 0) (0 0 inf)"}, "invalid finite number"},
      std::pair{std::string{"(0 0 0) (0 64 0) (0 0 -)"}, "invalid finite number"},
      std::pair{std::string{"(0 0 0) (0 64 0) (0 0 64.0.0)"}, "invalid numeric tuple"},
      std::pair{std::string{"(0 0 0) (0 64 0) (0 0 64) x"}, "trailing numeric data"});
    CAPTURE(plane);
    CHECK_THROWS_WITH(
      VmfScene::read(withPlane(plane), bounds),
      Catch::Matchers::ContainsSubstring(reason));
  }

  SECTION("underflow and hexadecimal spellings follow the platform's classic stream")
  {
    // The fast parser leaves these to the C++ library's stream parser, whose handling is
    // library-defined: libstdc++ reads an underflowing literal as zero and stops before
    // "x", while MSVC's library refuses the underflow and reads a hexadecimal float.
    const auto underflow = withPlane("(0 0 1e-400) (0 64 0) (0 0 64)");
    const auto hexadecimal = withPlane("(0 0 0) (0 64 0) (0 0 0x40)");
#if defined(_MSC_VER)
    CHECK_THROWS_WITH(
      VmfScene::read(underflow, bounds),
      Catch::Matchers::ContainsSubstring("invalid finite number"));
    CHECK_NOTHROW(VmfScene::read(hexadecimal, bounds));
#else
    CHECK(brush(VmfScene::read(underflow, bounds).world()).brush() == expected);
    CHECK_THROWS_WITH(
      VmfScene::read(hexadecimal, bounds),
      Catch::Matchers::ContainsSubstring("invalid numeric tuple"));
#endif
  }
}
} // namespace tb::mdl

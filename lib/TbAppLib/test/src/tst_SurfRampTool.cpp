#include "fs/TestEnvironment.h"
#include "gl/Material.h"
#include "gl/MaterialCollection.h"
#include "gl/MaterialManager.h"
#include "gl/Texture.h"
#include "gl/TextureResource.h"
#include "mdl/BrushBuilder.h"
#include "mdl/BrushFace.h"
#include "mdl/BrushFaceHandle.h"
#include "mdl/BrushNode.h"
#include "mdl/CommandProcessor.h"
#include "mdl/LayerNode.h"
#include "mdl/Map.h"
#include "mdl/MapFixture.h"
#include "mdl/Map_Nodes.h"
#include "mdl/Map_Selection.h"
#include "mdl/ModelUtils.h"
#include "mdl/SourceDisplacementFixture.h"
#include "mdl/SurfRampTexture.h"
#include "mdl/TransactionScope.h"
#include "mdl/VmfScene.h"
#include "mdl/WorldNode.h"
#include "ui/MapDocument.h"
#include "ui/MapDocumentFixture.h"
#include "ui/SurfRampTool.h"

#include <algorithm>
#include <array>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

namespace tb::ui
{
namespace
{
const auto config = mdl::MapFixtureConfig{.mapFormat = mdl::MapFormat::SourceVMF};
struct RampFixture
{
  fs::TestEnvironment env;
  MapDocumentFixture fixture;
  MapDocument& document;
  explicit RampFixture(std::string source = mdl::test::displacementCreationFixture())
    : document{load(std::move(source))}
  {
  }
  MapDocument& load(std::string source)
  {
    env.createFile("ramp.vmf", source);
    return fixture.load(env.dir() / "ramp.vmf", config);
  }
};
mdl::BrushNode& seed(mdl::Map& map)
{
  return *static_cast<mdl::BrushNode*>(
    map.worldNode().defaultLayer()->children().front());
}
void selectEnd(mdl::Map& map)
{
  auto& node = seed(map);
  mdl::deselectAll(map);
  mdl::selectBrushFaces(
    map, {mdl::BrushFaceHandle{node, *node.brush().findFace(vm::vec3d{1, 0, 0})}});
}
std::string bytes(mdl::Map& map)
{
  return map.vmfScene()->serialize(map.worldNode());
}
} // namespace

TEST_CASE("SurfRampTool preview native build reopen and one-step undo")
{
  auto f = RampFixture{};
  auto& document = f.document;
  auto& map = document.map();
  selectEnd(map);
  const auto original = bytes(map);
  const auto source = seed(map).brush();
  auto tool = SurfRampTool{document};
  REQUIRE(tool.canStart());
  REQUIRE(tool.activate());
  REQUIRE(tool.setPlan({{{512, 1, 2, 1}}, {}, tool.plan().material}));
  REQUIRE(tool.canBuild());
  const auto count = tool.brushCount();
  CHECK(count > 1);
  CHECK(bytes(map) == original);
  CHECK_FALSE(map.commandProcessor().isTransactionActive());
  REQUIRE(tool.build());
  CHECK_FALSE(map.commandProcessor().isTransactionActive());
  CHECK(seed(map).brush() == source);
  const auto built = bytes(map);
  CHECK(built != original);
  CHECK(built.find("viewsettings { note first note second }") != std::string::npos);
  CHECK(map.worldNode().defaultLayer()->children().size() == count + 1);
  f.env.createFile("built.vmf", built);
  auto reopened = mdl::MapFixture{};
  auto& reopenedMap = reopened.load(f.env.dir() / "built.vmf", config);
  CHECK(bytes(reopenedMap) == built);
  CHECK(reopenedMap.worldNode().defaultLayer()->children().size() == count + 1);
  map.undoCommand();
  CHECK(bytes(map) == original);
  CHECK(map.selection().brushFaces.size() == 1);
  map.redoCommand();
  CHECK(bytes(map) == built);
  map.undoCommand();
  tool.deactivate();
}

TEST_CASE("SurfRampTool treats connected VMF faces as one end")
{
  auto f = RampFixture{};
  auto& map = f.document.map();
  auto& first = seed(map);
  const auto builder = mdl::BrushBuilder{mdl::MapFormat::SourceVMF, map.worldBounds()};
  auto box = builder.createCuboid(vm::bbox3d{{0, 64, 0}, {64, 128, 64}}, "dev/second");
  REQUIRE(box.is_success());
  auto* second = new mdl::BrushNode{std::move(box).value()};
  REQUIRE(mdl::addNodes(map, {{first.parent(), {second}}}).size() == 1);
  const auto end =
    mdl::BrushFaceHandle{first, *first.brush().findFace(vm::vec3d{1, 0, 0})};
  const auto faces = mdl::collectConnectedCoplanarFaces(
    end, map.editorContext(), map.worldNode().nodeTree());
  REQUIRE(faces.size() == 2);
  mdl::selectBrushFaces(map, faces);
  const auto original = bytes(map);
  auto tool = SurfRampTool{f.document};
  REQUIRE(tool.canStart());
  REQUIRE(tool.activate());
  INFO(tool.error());
  REQUIRE(tool.canBuild());
  CHECK(tool.endFaceCount() == 2);
  const auto plan = SurfRampTool::Plan{{{256}}, {.pinstripe = true}, "dev/fallback"};
  REQUIRE(tool.setPlan(plan));
  CHECK(tool.brushCount() == 1);
  CHECK(bytes(map) == original);

  SECTION("one full-width brush, saved and undone together")
  {
    REQUIRE(tool.build());
    REQUIRE(map.selection().brushes.size() == 1);
    const auto& brush = map.selection().brushes.front()->brush();
    CHECK(brush.bounds() == vm::bbox3d{{64, 0, 0}, {320, 128, 64}});
    CHECK(brush.face(*brush.findFace(vm::vec3d{0, 1, 0})).materialName() == "dev/second");
    const auto built = bytes(map);
    f.env.createFile("joined.vmf", built);
    auto reopened = mdl::MapFixture{};
    auto& loaded = reopened.load(f.env.dir() / "joined.vmf", config);
    CHECK(bytes(loaded) == built);
    CHECK(loaded.worldNode().defaultLayer()->children().size() == 3);
    map.undoCommand();
    CHECK(bytes(map) == original);
    CHECK(map.selection().brushFaces == faces);
    map.redoCommand();
    CHECK(bytes(map) == built);
  }
  SECTION("draft is for the full selection, independent of click order")
  {
    tool.deactivate();
    selectEnd(map);
    REQUIRE(tool.activate());
    CHECK_FALSE(tool.resumed());
    tool.deactivate();
    mdl::deselectAll(map);
    mdl::selectBrushFaces(map, {faces.back(), faces.front()});
    REQUIRE(tool.activate());
    CHECK(tool.resumed());
    CHECK(tool.plan() == plan);
    mdl::deselectAll(map);
    CHECK_FALSE(tool.canBuild());
    REQUIRE(tool.resume());
    CHECK(map.selection().brushFaces.size() == 2);
    CHECK(tool.plan() == plan);
    CHECK(tool.canBuild());
  }
  SECTION("losing even the second face cannot resume a partial ramp")
  {
    mdl::deselectAll(map);
    mdl::selectNodes(map, {second});
    mdl::removeSelectedNodes(map);
    CHECK_FALSE(tool.canBuild());
    CHECK_FALSE(tool.resume());
    CHECK_FALSE(tool.build());
  }
  SECTION("an unrelated plane gets an explanation and no partial preview")
  {
    tool.deactivate();
    mdl::deselectAll(map);
    mdl::selectBrushFaces(
      map, {end, {*second, *second->brush().findFace(vm::vec3d{0, 1, 0})}});
    REQUIRE(tool.activate());
    CHECK_FALSE(tool.canBuild());
    CHECK(tool.brushCount() == 0);
    CHECK(tool.error().find("same plane") != std::string::npos);
    CHECK_FALSE(tool.build());
    CHECK(bytes(map) == original);
  }
  tool.deactivate();
}

TEST_CASE("SurfRampTool pinstripes an existing strip in one reversible native edit")
{
  const auto bank = GENERATE(0, 1);
  auto source = mdl::test::displacementCreationFixture();
  const auto material = std::string{"dev/dev_measurewall01a"};
  source.replace(source.rfind(material), material.size(), "dev/top");
  const auto uvStart = source.rfind("\"uaxis\"");
  source.replace(
    uvStart,
    source.rfind("\"lightmapscale\"") - uvStart,
    R"("uaxis" "[0 1 0 39.75] -0.5" "vaxis" "[1 0 0 -11.5] 0.25" "rotation" "90" )");
  auto f = RampFixture{source};
  auto& map = f.document.map();
  selectEnd(map);
  auto tool = SurfRampTool{f.document};
  REQUIRE(tool.activate());
  REQUIRE(tool.setPlan({{{512, 1, 0, bank}}, {}, "dev/ignored"}));
  REQUIRE(tool.build());
  tool.deactivate();
  const auto built = bytes(map);
  CHECK(built.find("dev/ignored") == std::string::npos);
  auto strip = std::vector<mdl::BrushFaceHandle>{};
  for (auto* child : map.worldNode().defaultLayer()->children())
  {
    auto& node = *static_cast<mdl::BrushNode*>(child);
    if (&node == &seed(map))
    {
      continue;
    }
    for (size_t i = 0; i < node.brush().faceCount(); ++i)
    {
      if (node.brush().face(i).materialName() == "dev/top")
      {
        strip.emplace_back(node, i);
      }
    }
  }
  REQUIRE(strip.size() > 4);
  mdl::deselectAll(map);
  mdl::selectBrushFaces(map, {strip.front(), strip.back()});
  CHECK(
    mdl::pinstripeSelectedFaces(map, "dev/pinstripes")
      .is_error()); // a gap, no partial edit
  CHECK(bytes(map) == built);
  mdl::deselectAll(map);
  const auto position = GENERATE(0, 1, 2);
  if (position == 1)
  {
    std::swap(strip.front(), strip[3]); // Work outwards from an interior face.
  }
  else if (position == 2)
  {
    std::ranges::reverse(strip);
  }
  mdl::selectBrushFaces(map, strip);
  const auto anchorAxes = strip.front().face().takeUvCoordSystemSnapshot();
  const auto anchorAttributes = strip.front().face().uvAttributes();
  REQUIRE(anchorAxes);
  CHECK(anchorAttributes.offset == vm::vec2f{39.75f, -11.5f});
  map.setCurrentMaterialName("dev/pinstripes");
  map.startTransaction("Foreign root", mdl::TransactionScope::LongRunning);
  CHECK_FALSE(mdl::canPinstripeSelectedFaces(map));
  map.cancelTransaction();
  REQUIRE(mdl::canPinstripeSelectedFaces(map));
  const auto result = mdl::pinstripeSelectedFaces(map, map.currentMaterialName());
  INFO((result.is_error() ? std::get<Error>(result.error()).msg : ""));
  REQUIRE(result.is_success());
  const auto painted = bytes(map);
  CHECK(painted != built);
  CHECK(strip.front().face().takeUvCoordSystemSnapshot() == anchorAxes);
  CHECK(strip.front().face().uvAttributes() == anchorAttributes);
  for (const auto& handle : strip)
  {
    CHECK(handle.face().materialName() == "dev/pinstripes");
  }
  f.env.createFile("painted.vmf", painted);
  auto reopened = mdl::MapFixture{};
  auto& reopenedMap = reopened.load(f.env.dir() / "painted.vmf", config);
  CHECK(bytes(reopenedMap) == painted);
  // Inspect the re-parsed axes, not just the token-preserving serializer. Both
  // rails and both ends of each split diagonal must agree after a disk round trip.
  auto seen = std::vector<std::pair<vm::vec3d, vm::vec2f>>{};
  auto shared = size_t{0};
  for (const auto* child : reopenedMap.worldNode().defaultLayer()->children())
  {
    for (const auto& face : static_cast<const mdl::BrushNode*>(child)->brush().faces())
    {
      if (face.materialName() != "dev/pinstripes")
      {
        continue;
      }
      for (const auto& p : face.vertexPositions())
      {
        const auto uv = face.uvCoordSystem().uvCoords(p, vm::vec2f::one());
        const auto it = std::ranges::find_if(seen, [&](const auto& sample) {
          return vm::is_equal(p, sample.first, mdl::SurfRampOptions::geometryEpsilon);
        });
        if (it != seen.end())
        {
          ++shared;
          CHECK(vm::is_equal(uv, it->second, 0.003f));
        }
        else
        {
          seen.emplace_back(p, uv);
        }
      }
    }
  }
  CHECK(shared >= 2 * (strip.size() - 1));
  map.undoCommand();
  CHECK(bytes(map) == built);
  map.redoCommand();
  CHECK(bytes(map) == painted);
}

TEST_CASE("SurfRampTool can override all exposed materials without painting hidden joins")
{
  auto f = RampFixture{};
  auto& map = f.document.map();
  selectEnd(map);
  auto tool = SurfRampTool{f.document};
  REQUIRE(tool.activate());
  const auto options =
    mdl::SurfRampOptions{.keepProfileMaterials = false, .pinstripe = true};
  REQUIRE(tool.setPlan({{{128}, {128}}, options, "dev/racing"}));
  CHECK(tool.brushCount() == 2); // The preview shows the last piece on its own.
  REQUIRE(tool.build());
  tool.deactivate();
  CHECK(map.worldNode().defaultLayer()->children().size() == 2);
  const auto& brush =
    static_cast<mdl::BrushNode*>(map.worldNode().defaultLayer()->children().back())
      ->brush();
  for (const auto& face : brush.faces())
  {
    CHECK(
      face.materialName()
      == (face.normal().x() == -1 ? "tools/toolsnodraw" : "dev/racing"));
  }
}

TEST_CASE("SurfRampTool refusal and closing never publish preview geometry")
{
  auto f = RampFixture{};
  auto& document = f.document;
  auto& map = document.map();
  auto tool = SurfRampTool{document};
  CHECK_FALSE(tool.canStart());
  selectEnd(map);
  const auto original = bytes(map);
  REQUIRE(tool.activate());
  SECTION("valid close")
  {
    REQUIRE(tool.canBuild());
    tool.deactivate();
    CHECK(bytes(map) == original);
    CHECK_FALSE(map.commandProcessor().isTransactionActive());
  }
  SECTION("late invalid piece is all or nothing")
  {
    CHECK_FALSE(tool.setPlan({{{256}, {-1}}, {}, tool.plan().material}));
    CHECK(tool.brushCount() == 0);
    CHECK_FALSE(tool.build());
    CHECK(bytes(map) == original);
  }
  SECTION("curve into the original source solid refuses")
  {
    CHECK_FALSE(tool.setPlan({{{256, 2}, {256, 2}, {256, 2}, {256, 2}}, {}, "dev/a"}));
    CHECK_FALSE(tool.error().empty());
    CHECK_FALSE(tool.build());
    CHECK(bytes(map) == original);
  }
  SECTION("selection invalidation")
  {
    mdl::deselectAll(map);
    CHECK_FALSE(tool.fresh());
    CHECK_FALSE(tool.build());
    CHECK(bytes(map) == original);
  }
  if (tool.active())
  {
    tool.deactivate();
  }
}

TEST_CASE("SurfRampTool triangular surf profile and nodraw cap keep riding material")
{
  const auto bank = GENERATE(0, 2);
  const auto planes = std::array<std::string, 5>{
    "(0 0 0) (0 64 0) (0 0 64)",
    "(64 0 0) (64 0 64) (64 64 0)",
    "(0 64 0) (64 64 0) (0 64 64)",
    "(0 0 0) (64 0 0) (0 64 0)",
    "(0 0 0) (0 64 64) (64 0 0)"};
  auto text = std::string{
    "world { \"id\" \"1\" \"classname\" \"worldspawn\" solid { \"id\" \"2\"\n"};
  for (size_t i = 0; i < planes.size(); ++i)
  {
    text += "side { \"id\" \"" + std::to_string(i + 3) + "\" \"plane\" \"" + planes[i]
      + "\" \"material\" \"" + (i < 2 ? "tools/toolsnodraw" : "dev/surf_test")
      + "\" \"uaxis\" \"[1 0 0 0] 1\" \"vaxis\" \"[0 -1 0 0] 1\" \"rotation\" \"0\" \"lightmapscale\" \"16\" }\n";
  }
  text += "} }\n";
  auto f = RampFixture{text};
  auto& map = f.document.map();
  map.setCurrentMaterialName("tools/toolsnodraw");
  selectEnd(map);
  REQUIRE(map.selection().brushFaces.front().face().vertexCount() == 3);
  const auto original = bytes(map);
  auto tool = SurfRampTool{f.document};
  REQUIRE(tool.activate());
  CHECK(tool.plan().material == "dev/surf_test");
  const auto ok = tool.setPlan({{{512, 2, 0, bank}}, {}, tool.plan().material});
  INFO(tool.error());
  REQUIRE(ok);
  REQUIRE(tool.build());
  CHECK(bytes(map).find("dev/surf_test") != std::string::npos);
  map.undoCommand();
  CHECK(bytes(map) == original);
  tool.deactivate();
}

TEST_CASE("SurfRampTool refuses foreign and intervening empty transactions")
{
  auto f = RampFixture{};
  auto& document = f.document;
  auto& map = document.map();
  selectEnd(map);
  const auto original = bytes(map);
  auto tool = SurfRampTool{document};
  SECTION("foreign root before activation")
  {
    map.startTransaction("Foreign", mdl::TransactionScope::LongRunning);
    const auto id = map.commandProcessor().outerTransactionId();
    CHECK_FALSE(tool.activate());
    CHECK(map.commandProcessor().outerTransactionId() == id);
    map.cancelTransaction();
  }
  SECTION("foreign root after preview")
  {
    REQUIRE(tool.activate());
    map.startTransaction("Foreign", mdl::TransactionScope::LongRunning);
    const auto id = map.commandProcessor().outerTransactionId();
    CHECK_FALSE(tool.build());
    tool.deactivate();
    CHECK(map.commandProcessor().outerTransactionId() == id);
    map.cancelTransaction();
  }
  SECTION("completed empty transaction is still stale")
  {
    REQUIRE(tool.activate());
    map.startTransaction("Intervening", mdl::TransactionScope::Oneshot);
    REQUIRE(map.commitTransaction());
    CHECK_FALSE(tool.fresh());
    CHECK_FALSE(tool.build());
    tool.deactivate();
  }
  CHECK(bytes(map) == original);
}

TEST_CASE("SurfRampTool retires nonnull material references before content replacement")
{
  const auto filesystem = GENERATE(false, true);
  auto f = RampFixture{};
  auto& map = f.document.map();
  auto materials = std::vector<gl::Material>{};
  materials.emplace_back(
    "dev/dev_measurewall01a", gl::createTextureResource(gl::Texture{4, 4}));
  auto collections = std::vector<gl::MaterialCollection>{};
  collections.emplace_back(std::move(materials));
  map.materialManager().setMaterialCollections(std::move(collections));
  auto* live = map.materialManager().material("dev/dev_measurewall01a");
  REQUIRE(live);
  for (size_t i = 0; i < seed(map).brush().faceCount(); ++i)
  {
    seed(map).setFaceMaterial(i, live);
  }
  const auto worldReferences = live->usageCount();
  REQUIRE(worldReferences > 0);
  selectEnd(map);
  const auto original = bytes(map);
  auto tool = SurfRampTool{f.document};
  REQUIRE(tool.activate());
  REQUIRE(tool.canBuild());
  REQUIRE(live->usageCount() > worldReferences);
  auto reached = false;
  auto observer = (filesystem ? map.gameFileSystemWillChangeNotifier
                              : map.materialCollectionsWillChangeNotifier)
                    .connect([&] {
                      reached = true;
                      // Abort before any destruction if the tool failed to unbind. This
                      // tests nonnull ownership synchronously without deliberately
                      // dereferencing freed memory.
                      auto remainingWorld = size_t{0};
                      for (const auto& face : seed(map).brush().faces())
                      {
                        if (face.material() == live)
                        {
                          ++remainingWorld;
                        }
                      }
                      REQUIRE(live->usageCount() == remainingWorld);
                      REQUIRE_FALSE(tool.fresh());
                    });
  if (filesystem)
  {
    f.env.createDirectory("content");
    map.setGamePath(f.env.dir() / "content");
  }
  else
  {
    map.materialCollectionsWillChangeNotifier();
    for (size_t i = 0; i < seed(map).brush().faceCount(); ++i)
    {
      seed(map).setFaceMaterial(i, nullptr);
    }
    map.materialManager().clear();
  }
  REQUIRE(reached);
  CHECK_FALSE(tool.canBuild());
  tool.deactivate();
  CHECK(bytes(map) == original);
  CHECK_FALSE(map.commandProcessor().isTransactionActive());
}

TEST_CASE("SurfRampTool defers own rollback beneath a foreign observer child")
{
  const auto commitChild = GENERATE(false, true);
  auto f = RampFixture{};
  auto& document = f.document;
  auto& map = document.map();
  selectEnd(map);
  const auto original = bytes(map);
  auto tool = SurfRampTool{document};
  REQUIRE(tool.activate());
  auto once = false;
  auto child = std::optional<uint64_t>{};
  auto completions = std::vector<std::string>{};
  auto completed = f.document.transactionDoneNotifier.connect(
    [&](const std::string& name, auto&&...) { completions.push_back(name); });
  auto connection = map.nodesWereAddedNotifier.connect([&](const auto&) {
    if (!once)
    {
      once = true;
      map.startTransaction("Foreign observer child", mdl::TransactionScope::LongRunning);
      child = map.commandProcessor().outerTransactionId();
    }
  });
  CHECK_FALSE(tool.build());
  REQUIRE(once);
  CHECK(map.commandProcessor().transactionDepth() == 2);
  CHECK(map.commandProcessor().outerTransactionId() == child);
  CHECK(
    std::find(completions.begin(), completions.end(), "Foreign observer child")
    == completions.end());
  tool.deactivate();
  if (commitChild)
  {
    REQUIRE(map.commitTransaction());
  }
  else
  {
    map.cancelTransaction(); // Owner, not the addition wrapper, closes its child.
  }
  CHECK_FALSE(map.commandProcessor().isTransactionActive());
  CHECK(bytes(map) == original);
}

TEST_CASE("SurfRampTool goes on where it was left")
{
  auto f = RampFixture{};
  auto& map = f.document.map();
  auto tool = SurfRampTool{f.document};
  CHECK_FALSE(tool.canStart());
  CHECK_FALSE(tool.activate());
  selectEnd(map);
  REQUIRE(tool.activate());
  CHECK_FALSE(tool.resumed());
  const auto initial = tool.plan();
  CHECK(initial.pieces == std::vector<mdl::SurfRampPiece>{{}});
  const auto original = bytes(map);

  SECTION("not if nothing was changed")
  {
    tool.deactivate();
    mdl::deselectAll(map);
    CHECK_FALSE(tool.canStart());
  }

  SECTION("after an accident")
  {
    const auto plan = SurfRampTool::Plan{
      {{512, 1, 1, 0}, {256, 0, 1, 1}}, {.pinstripe = true}, "dev/other"};
    REQUIRE(tool.setPlan(plan));
    const auto count = tool.brushCount();

    SECTION("closed, with the same end selected")
    {
      tool.deactivate();
      REQUIRE(tool.activate());
      CHECK(tool.resumed());
      CHECK(tool.plan() == plan);
      CHECK(tool.brushCount() == count);
    }

    SECTION("closed, with nothing selected")
    {
      tool.deactivate();
      mdl::deselectAll(map);
      REQUIRE(tool.canStart());
      REQUIRE(tool.activate());
      CHECK(tool.plan() == plan);
      REQUIRE(map.selection().brushFaces.size() == 1);
      CHECK(map.selection().brushFaces.front().face().normal() == vm::vec3d{1, 0, 0});
      CHECK(tool.canBuild());
    }

    SECTION("interrupted by a change of the map")
    {
      mdl::deselectAll(map);
      CHECK_FALSE(tool.canBuild());
      CHECK(tool.plan() == plan);
      REQUIRE(tool.resume());
      CHECK(tool.canBuild());
      CHECK(tool.plan() == plan);
      CHECK(tool.brushCount() == count);
    }

    SECTION("built and undone")
    {
      REQUIRE(tool.build());
      tool.deactivate();
      mdl::deselectAll(map);
      CHECK_FALSE(tool.canStart()); // It is finished.
      map.undoCommand();
      map.undoCommand();
      CHECK(bytes(map) == original);
      selectEnd(map);
      REQUIRE(tool.activate());
      CHECK(tool.plan() == plan);
      CHECK(tool.brushCount() == count);
    }

    SECTION("but another end starts a new ramp")
    {
      tool.deactivate();
      auto& node = seed(map);
      mdl::deselectAll(map);
      mdl::selectBrushFaces(
        map, {mdl::BrushFaceHandle{node, *node.brush().findFace(vm::vec3d{0, 1, 0})}});
      REQUIRE(tool.activate());
      CHECK_FALSE(tool.resumed());
      CHECK(tool.plan().pieces == initial.pieces);
      tool.deactivate();

      selectEnd(map);
      REQUIRE(tool.activate());
      CHECK(tool.plan() == plan);
    }

    SECTION("unless the user starts over")
    {
      REQUIRE(tool.startOver());
      CHECK(tool.plan() == initial);
      tool.deactivate();
      mdl::deselectAll(map);
      CHECK_FALSE(tool.canStart());
    }

    SECTION("unless the ramp is gone")
    {
      tool.deactivate();
      mdl::deselectAll(map);
      mdl::selectNodes(map, {&seed(map)});
      mdl::removeSelectedNodes(map);
      CHECK_FALSE(tool.activate());
      CHECK_FALSE(tool.canStart());
      map.undoCommand();
    }
  }
  if (tool.active())
  {
    tool.deactivate();
  }
  CHECK(bytes(map) == original);
}

TEST_CASE("SurfRampTool explains end faces that point up")
{
  auto f = RampFixture{};
  auto& map = f.document.map();
  auto& node = seed(map);
  mdl::selectBrushFaces(
    map, {mdl::BrushFaceHandle{node, *node.brush().findFace(vm::vec3d{0, 0, 1})}});
  auto tool = SurfRampTool{f.document};
  REQUIRE(tool.activate());
  CHECK_FALSE(tool.canBuild());
  CHECK(tool.error().find("points up or down") != std::string::npos);
  tool.deactivate();
}
} // namespace tb::ui

/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <QAbstractItemModel>
#include <QCheckBox>
#include <QCompleter>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSortFilterProxyModel>
#include <QStyleOptionViewItem>
#include <QTest>

#include "fs/TestEnvironment.h"
#include "gl/GlManager.h"
#include "gl/Material.h"
#include "gl/MaterialCollection.h"
#include "gl/MaterialManager.h"
#include "gl/Texture.h"
#include "gl/TextureResource.h"
#include "mdl/Entity.h"
#include "mdl/EntityDefinition.h"
#include "mdl/EntityDefinitionManager.h"
#include "mdl/EntityNode.h"
#include "mdl/GameConfigFixture.h"
#include "mdl/LayerNode.h"
#include "mdl/Map.h"
#include "mdl/MapFormat.h"
#include "mdl/Map_Nodes.h"
#include "mdl/Map_Selection.h"
#include "mdl/PropertyDefinition.h"
#include "mdl/WorldNode.h"
#include "ui/AppControllerFixture.h"
#include "ui/EntityMaterialDialog.h"
#include "ui/EntityPropertyItemDelegate.h"
#include "ui/EntityPropertyModel.h"
#include "ui/EntityPropertyTable.h"
#include "ui/MapDocument.h"
#include "ui/MapDocumentFixture.h"
#include "ui/MaterialBrowserView.h"
#include "ui/SmartMaterialEditor.h"

#include "kd/result.h"

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

namespace tb::ui
{
namespace
{
using Names = std::vector<std::string>;

Names listed(MaterialBrowserView& view)
{
  auto result = Names{};
  view.scrollToCell([&](const LayoutCell& cell) {
    result.push_back(cell.itemAs<const gl::Material*>()->name());
    return false;
  });
  return result;
}

template <typename T>
T& child(QWidget& widget, const char* name)
{
  auto* result = widget.findChild<T*>(name);
  REQUIRE(result);
  return *result;
}

struct MountedDecals
{
  fs::TestEnvironment env;
  AppControllerFixture app;
  std::unique_ptr<MapDocument> document;

  MountedDecals()
  {
    env.createDirectory("game/materials/brick");
    env.createDirectory("game/materials/decals");
    env.createDirectory("game/materials/de_town");
    env.createFile(
      "game/gameinfo.txt",
      "GameInfo { FileSystem { SearchPaths { Game |gameinfo_path|. } } }");
    const auto material = [&](const std::string& name, const std::string& body) {
      env.createFile("game/materials/" + name + ".vmt", body);
    };
    material("brick/wall", "LightmappedGeneric { $basetexture brick/wall }");
    material("decals/sitea", "LightmappedGeneric { $basetexture decals/sitea $decal 1 }");
    // Kept next to the world materials, without a telling name.
    material(
      "de_town/arrow", "LightmappedGeneric { $basetexture de_town/arrow $decal 1 }");
    material("de_town/burn", "DecalModulate { $basetexture de_town/burn }");
    material("de_town/plaster", "LightmappedGeneric { $basetexture de_town/plaster }");
    env.createFile("map.vmf", "world { id 1 classname worldspawn }\n");

    auto info = mdl::QuakeGameInfo;
    info.gameConfig.name = "Decal picker";
    info.gameConfig.fileSystemConfig.searchPath.clear();
    info.gameConfig.fileSystemConfig.packageFormat = {{".vpk"}, "vpk"};
    info.gameConfig.materialConfig.root = "materials";
    info.gameConfig.materialConfig.extensions = {".vmt"};
    info.gameConfig.materialConfig.palette.clear();
    info.gameConfig.materialConfig.shaderSearchPath.clear();
    info.gameConfig.entityConfig.defFilePaths.clear();
    info.gamePathPreference = Preference<std::filesystem::path>{
      std::filesystem::path{"Tests/DecalPicker"} / env.dir().filename(),
      env.dir() / "game"};
    document = MapDocument::loadDocument(
                 app.appController().environmentConfig(),
                 info,
                 mdl::MapFormat::SourceVMF,
                 vm::bbox3d{8192},
                 env.dir() / "map.vmf",
                 app.appController().taskManager(),
                 app.appController().glManager().resourceManager())
               | kdl::value();
  }
};
} // namespace

TEST_CASE("EntityMaterialDialog lists decals from every folder until unticked")
{
  auto fixture = MountedDecals{};
  auto scan = SourceDecalScan{*fixture.document};
  auto dialog = EntityMaterialDialog{
    fixture.app.appController(), *fixture.document, scan, "de_town/burn", true};
  // Not shown: these materials have no textures, and what cannot be drawn is not listed.

  auto* view = dialog.findChild<MaterialBrowserView*>();
  REQUIRE(view);
  auto& decalsOnly = child<QCheckBox>(dialog, "entityMaterialDecalsOnly");
  CHECK(decalsOnly.isChecked());

  const auto decals = Names{"de_town/arrow", "de_town/burn", "decals/sitea"};
  REQUIRE(QTest::qWaitFor([&] { return listed(*view) == decals; }, 5000));
  CHECK(scan.finished());
  CHECK(child<QLabel>(dialog, "entityMaterialStatus").text().isEmpty());
  CHECK(dialog.materialName() == "de_town/burn");
  CHECK(child<QPushButton>(dialog, "entityMaterialUse").isEnabled());

  decalsOnly.setChecked(false);
  CHECK(
    listed(*view)
    == Names{
      "brick/wall", "de_town/arrow", "de_town/burn", "de_town/plaster", "decals/sitea"});

  decalsOnly.setChecked(true);
  CHECK(listed(*view) == decals);
}

TEST_CASE("EntityMaterialDialog starts with every material for a key that takes any")
{
  auto fixture = MountedDecals{};
  auto scan = SourceDecalScan{*fixture.document};
  auto dialog = EntityMaterialDialog{
    fixture.app.appController(), *fixture.document, scan, "brick/missing", false};

  auto* view = dialog.findChild<MaterialBrowserView*>();
  REQUIRE(view);
  CHECK_FALSE(child<QCheckBox>(dialog, "entityMaterialDecalsOnly").isChecked());
  CHECK(listed(*view).size() == 5);
  // A value that is not mounted stays as it is until the user picks a picture.
  CHECK(dialog.materialName() == "brick/missing");
  CHECK_FALSE(child<QPushButton>(dialog, "entityMaterialUse").isEnabled());
  CHECK(
    child<QLabel>(dialog, "entityMaterialSelection").text().contains("brick/missing"));
}

TEST_CASE("SmartMaterialEditor writes the chosen material")
{
  auto fixture = MapDocumentFixture{};
  auto& document = fixture.create();
  auto& map = document.map();
  map.entityDefinitionManager().setDefinitions({
    {"infodecal",
     {},
     {},
     {{"texture", mdl::PropertyValueTypes::Material{{}, true}, "", ""},
      {"material", mdl::PropertyValueTypes::Material{}, "", ""}}},
  });
  auto* entity = new mdl::EntityNode{
    mdl::Entity{{{"classname", "infodecal"}, {"texture", "decals/old"}}}};
  mdl::addNodes(map, {{&mdl::parentForNodes(map), {entity}}});
  mdl::selectNodes(map, {entity});

  auto editor = SmartMaterialEditor{document};
  auto answer = std::optional<std::string>{"decals/new"};
  auto asked = std::vector<std::pair<std::string, bool>>{};
  editor.setChooser([&](const std::string& current, const bool decal) {
    asked.emplace_back(current, decal);
    return answer;
  });
  auto& button = child<QPushButton>(editor, "smartMaterialChoose");

  editor.activate("texture");
  editor.update({entity});
  CHECK(button.text() == "Choose Decal...");
  CHECK(child<QLabel>(editor, "smartMaterialLabel").text().contains("decals/old"));

  button.click();
  REQUIRE(asked.size() == 1);
  CHECK(asked.back() == std::pair{std::string{"decals/old"}, true});
  CHECK(*entity->entity().property("texture") == "decals/new");

  map.undoCommand();
  CHECK(*entity->entity().property("texture") == "decals/old");

  answer = std::nullopt; // Cancelled.
  button.click();
  CHECK(*entity->entity().property("texture") == "decals/old");
  editor.deactivate();

  editor.activate("material");
  editor.update({entity});
  CHECK(button.text() == "Choose Material...");
  button.click();
  CHECK(asked.back() == std::pair{std::string{}, false});
  editor.deactivate();
}

TEST_CASE("SmartMaterialEditor offers the tools for overlays")
{
  auto env = fs::TestEnvironment{};
  env.createFile("map.vmf", R"vmf(world { "id" "1" "classname" "worldspawn" }
entity { "id" "9" "classname" "info_overlay" "material" "overlays/old"
"StartU" "0" "EndU" "1" "StartV" "1" "EndV" "0" "BasisOrigin" "0 0 0"
"BasisU" "1 0 0" "BasisV" "0 1 0" "BasisNormal" "0 0 1"
"uv0" "-8 -8 0" "uv1" "-8 8 0" "uv2" "8 8 0" "uv3" "8 -8 0" "sides" "" "origin" "0 0 0" }
entity { "id" "10" "classname" "info_target" "material" "x" "origin" "0 0 0" }
)vmf");
  auto fixture = MapDocumentFixture{};
  auto& document =
    fixture.load(env.dir() / "map.vmf", {.mapFormat = mdl::MapFormat::SourceVMF});
  auto& map = document.map();
  const auto& nodes = map.worldNode().defaultLayer()->children();
  auto* overlay = dynamic_cast<mdl::EntityNode*>(nodes.front());
  auto* other = dynamic_cast<mdl::EntityNode*>(nodes.back());
  REQUIRE((overlay && other));

  auto materials = std::vector<gl::Material>{};
  materials.emplace_back(
    "overlays/old", gl::createTextureResource(gl::Texture{256, 128}));
  materials.emplace_back(
    "overlays/new", gl::createTextureResource(gl::Texture{128, 128}));
  auto collections = std::vector<gl::MaterialCollection>{};
  collections.emplace_back(std::move(materials));
  map.materialManager().setMaterialCollections(std::move(collections));

  auto editor = SmartMaterialEditor{document};
  editor.setChooser(
    [](const auto&, const bool) { return std::optional<std::string>{"overlays/new"}; });
  auto& size = child<QPushButton>(editor, "smartMaterialOverlaySize");
  auto& cover = child<QPushButton>(editor, "smartMaterialOverlayCover");

  mdl::selectNodes(map, {overlay});
  editor.activate("material");
  editor.update({overlay});
  CHECK_FALSE(size.isHidden());
  CHECK_FALSE(cover.isHidden());

  size.click();
  REQUIRE(overlay->sourceOverlay());
  CHECK(overlay->sourceOverlay()->size() == vm::vec2d{64, 32});
  child<QPushButton>(editor, "smartMaterialChoose").click();
  CHECK(*overlay->entity().property("material") == "overlays/new");
  CHECK(overlay->sourceOverlay()->size() == vm::vec2d{32, 32});

  mdl::deselectAll(map);
  mdl::selectNodes(map, {other});
  editor.update({other});
  CHECK(size.isHidden());
  CHECK(cover.isHidden());
  editor.deactivate();
}

TEST_CASE("Entity class completion finds text anywhere in the name")
{
  auto fixture = MapDocumentFixture{};
  auto& document = fixture.create();
  auto& map = document.map();
  auto definitions = std::vector<mdl::EntityDefinition>{};
  for (const auto* name :
       {"awp_stand",
        "env_drawpile",
        "info_player_start",
        "info_projecteddecal",
        "infodecal",
        "weapon_awp"})
  {
    auto definition = mdl::EntityDefinition{name, {}, {}, {}};
    definition.pointEntityDefinition =
      mdl::PointEntityDefinition{vm::bbox3d{8.0}, {}, {}};
    definitions.push_back(std::move(definition));
  }
  map.entityDefinitionManager().setDefinitions(std::move(definitions));
  auto* entity = new mdl::EntityNode{mdl::Entity{{{"classname", "infodecal"}}}};
  mdl::addNodes(map, {{&mdl::parentForNodes(map), {entity}}});
  mdl::selectNodes(map, {entity});

  auto table = EntityPropertyTable{};
  auto model = EntityPropertyModel{document};
  auto proxy = QSortFilterProxyModel{};
  proxy.setSourceModel(&model);
  table.setModel(&proxy);
  const auto delegate = EntityPropertyItemDelegate{&table, &model, &proxy};
  const auto index = proxy.mapFromSource(model.index(
    model.rowIndexForPropertyKey("classname"), EntityPropertyModel::ColumnValue));
  REQUIRE(index.isValid());

  const auto widget = std::unique_ptr<QWidget>{
    delegate.createEditor(nullptr, QStyleOptionViewItem{}, index)};
  auto* edit = qobject_cast<QLineEdit*>(widget.get());
  REQUIRE(edit);
  delegate.setEditorData(edit, index);
  REQUIRE(edit->completer());

  const auto completions = [&](const QString& text) {
    edit->clear();
    QTest::keyClicks(edit, text);
    auto* completer = edit->completer();
    completer->setCompletionPrefix(text);
    auto result = Names{};
    for (auto row = 0; completer->setCurrentRow(row); ++row)
    {
      result.push_back(completer->currentCompletion().toStdString());
    }
    return result;
  };

  CHECK(completions("deca") == Names{"info_projecteddecal", "infodecal"});
  CHECK(completions("info_player") == Names{"info_player_start"});
  CHECK(completions("start") == Names{"info_player_start"});
  // Names that begin with the text come first, then words inside a name.
  CHECK(completions("awp") == Names{"awp_stand", "weapon_awp", "env_drawpile"});
  CHECK(completions("AWP") == Names{"awp_stand", "weapon_awp", "env_drawpile"});
  CHECK(completions("nothing").empty());
}
} // namespace tb::ui

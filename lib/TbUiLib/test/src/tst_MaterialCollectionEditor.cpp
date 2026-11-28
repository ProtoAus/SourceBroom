/*
 SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <QListWidget>
#include <QSignalSpy>

#include "fs/TestEnvironment.h"
#include "gl/MaterialCollection.h"
#include "gl/MaterialManager.h"
#include "mdl/LayerNode.h"
#include "mdl/Map.h"
#include "mdl/Map_Assets.h"
#include "mdl/Map_Geometry.h"
#include "mdl/Map_Selection.h"
#include "mdl/WorldNode.h"
#include "ui/MapDocument.h"
#include "ui/MapDocumentFixture.h"
#include "ui/MaterialCollectionEditor.h"

#include <fstream>

#include <catch2/catch_test_macros.hpp>

namespace tb::ui
{
TEST_CASE("MaterialCollectionEditor refreshes only changed material state")
{
  auto env = fs::TestEnvironment{};
  const auto path = env.dir() / "materials.vmf";
  {
    auto file = std::ofstream{path};
    file << R"(versioninfo { editorversion 400 formatversion 100 }
world { id 1 classname worldspawn }
entity { id 2 classname info_player_start origin "0 0 0" }
)";
  }
  auto fixture = MapDocumentFixture{};
  auto& document = fixture.load(path, {.mapFormat = mdl::MapFormat::SourceVMF});
  auto& map = document.map();
  auto collections = std::vector<gl::MaterialCollection>{};
  collections.emplace_back("materials/First", std::vector<gl::Material>{});
  collections.emplace_back("materials/Second", std::vector<gl::Material>{});
  map.materialManager().setMaterialCollections(std::move(collections));
  auto editor = MaterialCollectionEditor{document};
  auto* enabled = editor.findChild<QListWidget*>("MaterialCollections_Enabled");
  auto* available = editor.findChild<QListWidget*>("MaterialCollections_Available");
  REQUIRE(enabled);
  REQUIRE(available);
  REQUIRE(enabled->count() == 1);
  REQUIRE(available->count() == 0);
  auto enabledResets = QSignalSpy{enabled->model(), &QAbstractItemModel::modelReset};
  auto availableResets = QSignalSpy{available->model(), &QAbstractItemModel::modelReset};

  SECTION("ordinary edits and undo retain lists and selection")
  {
    enabled->item(0)->setSelected(true);
    mdl::selectNodes(map, {map.worldNode().defaultLayer()->children().front()});
    REQUIRE(mdl::translateSelection(map, {1, 0, 0}));
    map.undoCommand();
    CHECK(enabledResets.count() == 0);
    CHECK(availableResets.count() == 0);
    CHECK(enabled->selectedItems().size() == 1);
  }
  SECTION("enabled property changes and undo refresh the lists")
  {
    mdl::setEnabledMaterialCollections(map, {});
    CHECK(enabledResets.count() > 0);
    CHECK(availableResets.count() > 0);
    CHECK(enabled->count() == 0);
    CHECK(available->count() == 1);
    map.undoCommand();
    CHECK(enabled->count() == 1);
    CHECK(available->count() == 0);
  }
  SECTION("catalogue invalidation refreshes unchanged default-all property")
  {
    map.materialManager().clear();
    document.materialCollectionsDidChangeNotifier();
    CHECK(enabledResets.count() > 0);
    CHECK(enabled->count() == 0);
    CHECK(available->count() == 0);
  }
}
} // namespace tb::ui

/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <QAbstractButton>
#include <QApplication>
#include <QCheckBox>
#include <QEvent>
#include <QPushButton>
#include <QResizeEvent>
#include <QScopeGuard>

#include "TestPreferenceStore.h"
#include "base/PreferenceManager.h"
#include "fs/TestEnvironment.h"
#include "gl/GlManager.h"
#include "mdl/EntityDefinition.h"
#include "mdl/EntityDefinitionManager.h"
#include "mdl/EntityModel.h"
#include "mdl/GameConfigFixture.h"
#include "mdl/Map.h"
#include "mdl/MapFormat.h"
#include "mdl/Map_Entities.h"
#include "mdl/Map_Selection.h"
#include "prefs/Preferences.h"
#include "ui/AppControllerFixture.h"
#include "ui/EntityBrowser.h"
#include "ui/EntityBrowserView.h"
#include "ui/MapDocument.h"
#include "ui/ViewEditor.h"

#include "kd/k.h"
#include "kd/result.h"

#include <algorithm>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

namespace tb::ui
{
namespace
{
using Names = std::vector<std::string>;

std::vector<mdl::EntityDefinition> definitions()
{
  auto result = std::vector<mdl::EntityDefinition>{};
  for (const auto* name :
       {"prop_static",
        "light_spot",
        "env_cubemap",
        "info_player_terrorist",
        "info_player_start",
        "logic_relay",
        "env_sprite",
        "light",
        "ambient_generic",
        "prop_dynamic",
        "func_instance"})
  {
    result.push_back({name, {}, "", {}, mdl::PointEntityDefinition{}});
  }
  // Brush classes are not offered by this browser.
  result.push_back({"trigger_multiple", {}, "", {}});
  return result;
}

std::unique_ptr<MapDocument> load(
  AppController& app, const fs::TestEnvironment& env, const mdl::MapFormat format)
{
  if (format != mdl::MapFormat::SourceVMF)
  {
    return MapDocument::createDocument(
             app.environmentConfig(),
             mdl::QuakeGameInfo,
             format,
             vm::bbox3d{8192},
             app.taskManager(),
             app.glManager().resourceManager())
           | kdl::value();
  }
  {
    auto stream = std::ofstream{env.dir() / "entities.vmf", std::ios::binary};
    stream << "world { id 1 classname worldspawn }\n";
    REQUIRE(stream);
  }
  return MapDocument::loadDocument(
           app.environmentConfig(),
           mdl::QuakeGameInfo,
           format,
           vm::bbox3d{8192},
           env.dir() / "entities.vmf",
           app.taskManager(),
           app.glManager().resourceManager())
         | kdl::value();
}

// Cell titles in layout order; a hidden view lays out on request.
Names listed(EntityBrowserView& view)
{
  auto result = Names{};
  view.scrollToCell([&](const LayoutCell& cell) {
    result.push_back(cell.title());
    return false;
  });
  return result;
}

// The browser stores its list with a queued call. One QApplication::processEvents()
// turn did not deliver it when this test ran alone in a fresh process, so deliver the
// receiver's queued calls directly.
void deliverQueuedCalls(QObject& receiver)
{
  QCoreApplication::sendPostedEvents(&receiver, QEvent::MetaCall);
}

struct RecentScope
{
  // The stored list belongs to the game; tests must not leave theirs behind.
  Preference<std::string> preference{
    std::filesystem::path{"Entity Browser"} / "Recent"
      / mdl::QuakeGameInfo.gameConfig.name,
    ""};
  RecentScope() { clear(); }
  ~RecentScope() { clear(); }
  void clear()
  {
    auto& prefs = PreferenceManager::instance();
    prefs.set(preference, std::string{});
    prefs.saveChanges();
  }
  std::string stored() const
  {
    return std::string{PreferenceManager::instance().get(preference)};
  }
};
} // namespace

TEST_CASE(
  "Entity browser turns only Source player thumbnails left and fits the sun billboard")
{
  const auto forward = vm::vec3f{1, 0, 0};
  const auto left = vm::vec3f{0, 1, 0};
  const auto view = vm::quatf{vm::vec3f{0, 1, 0}, vm::to_radians(20.0f)};
  for (const auto format : {mdl::MapFormat::SourceVMF, mdl::MapFormat::Standard})
  {
    const auto source = format == mdl::MapFormat::SourceVMF;
    for (const auto* name : {"info_player_start", "info_player_deathmatch"})
    {
      const auto rotation =
        entityBrowserModelRotation(format, name, mdl::Orientation::Oriented, view);
      CHECK(vm::is_equal(rotation * forward, view * (source ? left : forward), 0.0001f));
    }
    const auto teleport = entityBrowserModelRotation(
      format, "info_teleport_destination", mdl::Orientation::Oriented, view);
    CHECK(teleport == view);
    const auto sun = entityBrowserModelRotation(
      format, "light_environment", mdl::Orientation::ViewPlaneParallel, view);
    CHECK(vm::is_equal(sun * forward, source ? forward : view * forward, 0.0001f));
  }
}

TEST_CASE("Entity browser groups Source entities by kind with important kinds first")
{
  auto env = fs::TestEnvironment{};
  auto recentScope = RecentScope{};
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto document = load(app, env, mdl::MapFormat::SourceVMF);
  auto& map = document->map();
  map.entityDefinitionManager().setDefinitions(definitions());

  auto browser = EntityBrowser{app, *document};
  auto* view = browser.findChild<EntityBrowserView*>();
  REQUIRE(view);
  view->resize(600, 800);
  auto* group = static_cast<QAbstractButton*>(nullptr);
  for (auto* button : browser.findChildren<QPushButton*>())
  {
    if (button->text() == "Group")
    {
      group = button;
    }
  }
  REQUIRE(group);
  CHECK(group->isChecked());

  // Kinds in order of use, whole class names, alphabetical within a kind.
  CHECK(
    listed(*view)
    == Names{
      "info_player_start",
      "info_player_terrorist",
      "env_cubemap",
      "light",
      "light_spot",
      "prop_dynamic",
      "prop_static",
      "logic_relay",
      "env_sprite",
      "ambient_generic",
      "func_instance"});
  CHECK(
    view->groupTitles()
    == Names{
      "Player spawns and teleports",
      "Lights, sky and atmosphere",
      "Props",
      "Logic and targets",
      "Effects",
      "Sound",
      "Other"});

  SECTION("a search leaves no empty heading")
  {
    view->setFilterText("light");
    CHECK(listed(*view) == Names{"light", "light_spot"});
    CHECK(view->groupTitles() == Names{"Lights, sky and atmosphere"});
  }

  SECTION("what was placed last is offered first, and remembered for the game")
  {
    const auto* light = map.entityDefinitionManager().definition("light_spot");
    const auto* prop = map.entityDefinitionManager().definition("prop_static");
    REQUIRE(light);
    REQUIRE(prop);
    REQUIRE(mdl::createPointEntity(map, *light, vm::vec3d{0, 0, 0}));
    mdl::deselectAll(map);
    REQUIRE(mdl::createPointEntity(map, *prop, vm::vec3d{64, 0, 0}));
    mdl::deselectAll(map);
    REQUIRE(mdl::createPointEntity(map, *light, vm::vec3d{128, 0, 0}));

    const auto cells = listed(*view); // Lays out; the headings are of this layout.
    REQUIRE(view->groupTitles().size() == 8);
    CHECK(view->groupTitles().front() == "Recently used");
    REQUIRE(cells.size() == 13);
    CHECK(cells[0] == "light_spot");
    CHECK(cells[1] == "prop_static");
    // The kinds follow unchanged, so both classes are also where they belong.
    CHECK(cells[2] == "info_player_start");
    // The list is stored on the next turn of the event loop, not inside the command.
    CHECK(recentScope.stored().empty());
    deliverQueuedCalls(browser);
    CHECK(recentScope.stored() == "light_spot prop_static");

    // Undoing and redoing, or moving an entity, places nothing new.
    map.undoCommand();
    map.redoCommand();
    deliverQueuedCalls(browser);
    CHECK(recentScope.stored() == "light_spot prop_static");
    const auto* player = map.entityDefinitionManager().definition("info_player_start");
    REQUIRE(player);
    mdl::deselectAll(map);
    REQUIRE(mdl::createPointEntity(map, *player, vm::vec3d{0, 64, 0}));
    deliverQueuedCalls(browser);
    CHECK(recentScope.stored() == "info_player_start light_spot prop_static");
    map.undoCommand();
    map.redoCommand();
    map.undoCommand();
    deliverQueuedCalls(browser);
    CHECK(recentScope.stored() == "info_player_start light_spot prop_static");
    listed(*view);

    // Another window of the same game starts with the same list.
    auto second = EntityBrowser{app, *document};
    auto* secondView = second.findChild<EntityBrowserView*>();
    REQUIRE(secondView);
    secondView->resize(600, 800);
    const auto secondCells = listed(*secondView);
    REQUIRE(secondCells.size() == 14);
    CHECK(secondCells[0] == "info_player_start");
    CHECK(secondCells[1] == "light_spot");
    CHECK(secondCells[2] == "prop_static");

    // Without grouping the list is the plain alphabetical one.
    group->click();
    CHECK_FALSE(group->isChecked());
    const auto flat = listed(*view);
    CHECK(view->groupTitles().empty());
    REQUIRE(flat.size() == 11);
    CHECK(flat.front() == "ambient_generic");
    CHECK(flat.back() == "prop_static");
  }
}

TEST_CASE("Entity browser stores its recent list where preferences are saved on request")
{
  // Linux and Windows keep preference changes pending until they are saved; the test
  // binaries otherwise save at once. Placing an entity crashed the editor there: the
  // pending value referred to a preference object that no longer existed.
  struct PendingPreferences
  {
    PendingPreferences()
    {
      PreferenceManager::createInstance(
        std::make_unique<TestPreferenceStore>(), !K(saveInstantly));
    }
    ~PendingPreferences()
    {
      PreferenceManager::createInstance(
        std::make_unique<TestPreferenceStore>(), K(saveInstantly));
    }
  };
  const auto pendingPreferences = PendingPreferences{};
  REQUIRE_FALSE(PreferenceManager::instance().saveInstantly());

  auto env = fs::TestEnvironment{};
  auto recentScope = RecentScope{};
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto document = load(app, env, mdl::MapFormat::SourceVMF);
  auto& map = document->map();
  map.entityDefinitionManager().setDefinitions(definitions());
  auto browser = EntityBrowser{app, *document};
  auto* view = browser.findChild<EntityBrowserView*>();
  REQUIRE(view);
  view->resize(600, 800);

  const auto* light = map.entityDefinitionManager().definition("light_spot");
  const auto* prop = map.entityDefinitionManager().definition("prop_static");
  REQUIRE(light);
  REQUIRE(prop);
  REQUIRE(mdl::createPointEntity(map, *light, vm::vec3d{0, 0, 0}));
  deliverQueuedCalls(browser);
  CHECK(recentScope.stored() == "light_spot");
  CHECK_FALSE(PreferenceManager::instance().hasUnsavedChanges());

  mdl::deselectAll(map);
  REQUIRE(mdl::createPointEntity(map, *prop, vm::vec3d{64, 0, 0}));
  deliverQueuedCalls(browser);
  CHECK(recentScope.stored() == "prop_static light_spot");
  CHECK(listed(*view).front() == "prop_static");
}

TEST_CASE("Entity browser keeps its grouping for other map formats")
{
  auto env = fs::TestEnvironment{};
  auto recentScope = RecentScope{};
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto document = load(app, env, mdl::MapFormat::Valve);
  document->map().entityDefinitionManager().setDefinitions(definitions());

  auto browser = EntityBrowser{app, *document};
  auto* view = browser.findChild<EntityBrowserView*>();
  REQUIRE(view);
  view->resize(600, 800);
  auto* group = static_cast<QAbstractButton*>(nullptr);
  for (auto* button : browser.findChildren<QPushButton*>())
  {
    if (button->text() == "Group")
    {
      group = button;
    }
  }
  REQUIRE(group);
  CHECK_FALSE(group->isChecked());
  CHECK(view->groupTitles().empty());
  CHECK(listed(*view).front() == "ambient_generic");

  // Grouping is by the name's first word, with the rest as the title.
  group->click();
  const auto cells = listed(*view);
  const auto titles = view->groupTitles();
  CHECK_FALSE(titles.empty());
  CHECK(std::ranges::find(titles, "Recently used") == titles.end());
  CHECK(std::ranges::find(titles, "Props") == titles.end());
  CHECK(std::ranges::find(cells, "static") != cells.end());
  CHECK(std::ranges::find(cells, "prop_static") == cells.end());
}

TEST_CASE("View editor ignores a refresh for definitions it was not built for")
{
  // Every preference change refreshes the entity visibility boxes. Definitions that
  // were replaced before the rebuild notification arrives must not be indexed with
  // the old boxes (this crashed when a preference changed inside a command).
  auto env = fs::TestEnvironment{};
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto document = load(app, env, mdl::MapFormat::SourceVMF);
  auto& manager = document->map().entityDefinitionManager();
  manager.setDefinitions({{"light", {}, "", {}, mdl::PointEntityDefinition{}}});
  auto editor = ViewEditor{*document};

  manager.setDefinitions(definitions()); // No notification: the boxes are stale.
  auto& prefs = PreferenceManager::instance();
  const auto showAxes = pref(Preferences::ShowAxes);
  const auto restore = qScopeGuard([&] {
    prefs.set(Preferences::ShowAxes, showAxes);
    prefs.saveChanges();
  });
  prefs.set(Preferences::ShowAxes, !showAxes);
  prefs.saveChanges();
  SUCCEED("refreshed without touching boxes of other definitions");

  // The notification rebuilds the boxes, and refreshing works again.
  document->entityDefinitionsDidChangeNotifier();
  prefs.set(Preferences::ShowAxes, showAxes);
  prefs.saveChanges();
  CHECK(editor.findChildren<QCheckBox*>().size() >= int(definitions().size()));
}

} // namespace tb::ui

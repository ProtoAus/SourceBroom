/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <QAction>
#include <QApplication>
#include <QResizeEvent>
#include <QScopeGuard>
#include <QTest>
#include <QToolButton>

#include "base/Logger.h"
#include "base/PreferenceManager.h"
#include "fs/TestEnvironment.h"
#include "gl/GlManager.h"
#include "gl/Material.h"
#include "gl/MaterialCollection.h"
#include "gl/MaterialManager.h"
#include "gl/Texture.h"
#include "gl/TextureResource.h"
#include "mdl/GameConfigFixture.h"
#include "mdl/Map.h"
#include "mdl/MapFormat.h"
#include "mdl/SourceMaterialCategory.h"
#include "prefs/Preferences.h"
#include "ui/AppControllerFixture.h"
#include "ui/MapDocument.h"
#include "ui/MaterialBrowser.h"
#include "ui/MaterialBrowserView.h"

#include "kd/result.h"

#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

namespace tb::ui
{
namespace
{
using Category = mdl::SourceMaterialCategory;
using Names = std::vector<std::string>;

constexpr auto bit = [](const Category category) {
  return mdl::sourceMaterialCategoryBit(category);
};

gl::Material material(const std::string& name, const bool failed = false)
{
  if (!failed)
  {
    return gl::Material{name, gl::createTextureResource(gl::Texture{16, 16})};
  }
  auto resource = std::make_shared<gl::TextureResource>(
    []() -> Result<gl::Texture> { return Error{"image not found"}; });
  resource->loadSync();
  REQUIRE(std::holds_alternative<gl::ResourceFailed>(resource->state()));
  return gl::Material{name, std::move(resource)};
}

// One collection per folder, like a mounted Source catalogue.
std::vector<gl::MaterialCollection> mountedCatalogue()
{
  auto result = std::vector<gl::MaterialCollection>{};
  const auto add = [&](const std::string& folder, std::vector<gl::Material> materials) {
    result.emplace_back(
      std::filesystem::path{"materials"} / folder, std::move(materials));
  };
  auto concrete = std::vector<gl::Material>{};
  concrete.push_back(material("concrete/floor"));
  concrete.push_back(material("concrete/wall"));
  add("concrete", std::move(concrete));
  auto metal = std::vector<gl::Material>{};
  metal.push_back(material("metal/broken", true));
  add("metal", std::move(metal));
  for (const auto* name :
       {"tools/toolsnodraw",
        "models/props/crate",
        "decals/blood",
        "effects/glow",
        "vgui/icon",
        "skybox/day_bk",
        "debug/wire"})
  {
    auto materials = std::vector<gl::Material>{};
    materials.push_back(material(name));
    add(std::filesystem::path{name}.parent_path().generic_string(), std::move(materials));
  }
  return result;
}

Names listed(MaterialBrowserView& view)
{
  auto result = Names{};
  view.scrollToCell([&](const LayoutCell& cell) {
    result.push_back(cell.itemAs<const gl::Material*>()->name());
    return false;
  });
  return result;
}

const Names Everything = {
  "concrete/floor",
  "concrete/wall",
  "debug/wire",
  "decals/blood",
  "effects/glow",
  "metal/broken",
  "models/props/crate",
  "skybox/day_bk",
  "tools/toolsnodraw",
  "vgui/icon"};

struct ListingFixture
{
  AppControllerFixture app;
  std::unique_ptr<MapDocument> document =
    MapDocument::createDocument(
      app.appController().environmentConfig(),
      mdl::QuakeGameInfo,
      mdl::MapFormat::Valve,
      vm::bbox3d{8192},
      app.appController().taskManager(),
      app.appController().glManager().resourceManager())
    | kdl::value();
  NullLogger logger;
  gl::MaterialManager manager{logger};
  MaterialBrowserView view{app.appController(), nullptr, *document};

  ListingFixture()
  {
    manager.setMaterialCollections(mountedCatalogue());
    view.setMaterialManager(&manager);
    view.resize(1000, 700);
    auto resize = QResizeEvent{view.size(), QSize{}};
    QApplication::sendEvent(&view, &resize);
  }
  ~ListingFixture() { view.setMaterialManager(nullptr); }
};

} // namespace

TEST_CASE("Material browser lists Source material kinds on request")
{
  auto f = ListingFixture{};
  auto& view = f.view;

  SECTION("nothing is left out unless asked")
  {
    CHECK(listed(view) == Everything);
    CHECK(view.listedMaterialCount() == 10);
    CHECK(view.catalogueMaterialCount() == 10);
    CHECK_FALSE(view.hidingCategory("models/props/crate"));
  }

  SECTION("a brush-face picker lists world materials only")
  {
    view.setHiddenSourceCategories(mdl::NonWorldSourceMaterialCategories);
    CHECK(
      listed(view)
      == Names{"concrete/floor", "concrete/wall", "metal/broken", "tools/toolsnodraw"});
    CHECK(view.listedMaterialCount() == 4);
    CHECK(view.catalogueMaterialCount() == 10);
    CHECK(view.hidingCategory("models/props/crate") == Category::Model);
    CHECK(view.hidingCategory("vgui/icon") == Category::Interface);
    CHECK_FALSE(view.hidingCategory("concrete/wall"));
    CHECK_FALSE(view.acceptsMaterialName("models/props/crate"));
    CHECK(view.acceptsMaterialName("concrete/wall"));
  }

  SECTION("each kind is chosen separately and world materials always stay")
  {
    view.setHiddenSourceCategories(bit(Category::Decal) | bit(Category::World));
    CHECK(view.hiddenSourceCategories() == bit(Category::Decal));
    auto expected = Everything;
    std::erase(expected, "decals/blood");
    CHECK(listed(view) == expected);

    view.setHiddenSourceCategories(bit(Category::Model) | bit(Category::Internal));
    expected = Everything;
    std::erase(expected, "models/props/crate");
    std::erase(expected, "debug/wire");
    CHECK(listed(view) == expected);
  }

  SECTION("opening a folder of a hidden kind lists it")
  {
    view.setHiddenSourceCategories(mdl::NonWorldSourceMaterialCategories);
    view.setMaterialFolder("models");
    CHECK(listed(view) == Names{"models/props/crate"});
    CHECK_FALSE(view.hidingCategory("models/props/crate"));
    CHECK(view.acceptsMaterialName("models/props/crate"));
    // Other hidden kinds stay hidden, and the folder does not match them anyway.
    CHECK(view.hidingCategory("decals/blood") == Category::Decal);

    view.setMaterialFolder("concrete");
    CHECK(listed(view) == Names{"concrete/floor", "concrete/wall"});
    view.setMaterialFolder("");
    CHECK(listed(view).size() == 4);
  }

  SECTION("a search does not reach into hidden kinds")
  {
    view.setHiddenSourceCategories(mdl::NonWorldSourceMaterialCategories);
    view.setFilterText("crate");
    CHECK(listed(view).empty());
    view.setHiddenSourceCategories(0);
    CHECK(listed(view) == Names{"models/props/crate"});
  }

  SECTION("materials whose preview failed are left out on request")
  {
    view.setHideUnavailable(true);
    auto expected = Everything;
    std::erase(expected, "metal/broken");
    CHECK(listed(view) == expected);
    // The name is still a valid choice; only its tile is not offered.
    CHECK(view.acceptsMaterialName("metal/broken"));
    view.setHideUnavailable(false);
    CHECK(listed(view) == Everything);
  }

  SECTION("what the map uses is listed whatever its kind or state")
  {
    view.setHiddenSourceCategories(mdl::NonWorldSourceMaterialCategories);
    view.setHideUnavailable(true);
    f.manager.material("models/props/crate")->incUsageCount();
    f.manager.material("metal/broken")->incUsageCount();
    f.manager.material("concrete/wall")->incUsageCount();
    view.setHideUnused(true);
    CHECK(listed(view) == Names{"concrete/wall", "metal/broken", "models/props/crate"});
    CHECK_FALSE(view.hidingCategory("models/props/crate"));
    view.setHideUnused(false);
    CHECK(listed(view) == Names{"concrete/floor", "concrete/wall", "tools/toolsnodraw"});
  }

  SECTION("grouping shows no empty heading for a hidden folder")
  {
    view.setGroup(true);
    view.setHiddenSourceCategories(mdl::NonWorldSourceMaterialCategories);
    view.setHideUnavailable(true);
    CHECK(listed(view) == Names{"concrete/floor", "concrete/wall", "tools/toolsnodraw"});
    CHECK(view.listedGroupCount() == 2);
    view.setHiddenSourceCategories(0);
    view.setHideUnavailable(false);
    CHECK(listed(view).size() == 10);
    CHECK(view.listedGroupCount() == 9);
  }
}

TEST_CASE("Material browser drops a tile when its preview turns out to be unavailable")
{
  // A preview is requested, and so known to be missing, only once its tile is drawn.
  auto f = ListingFixture{};
  auto& view = f.view;
  auto pending = std::make_shared<gl::TextureResource>(
    []() -> Result<gl::Texture> { return Error{"image not found"}; });
  auto materials = std::vector<gl::Material>{};
  materials.emplace_back("brick/late", pending);
  materials.push_back(material("brick/wall"));
  auto collections = std::vector<gl::MaterialCollection>{};
  collections.emplace_back("materials/brick", std::move(materials));
  f.manager.clear();
  f.manager.setMaterialCollections(std::move(collections));
  view.setHideUnavailable(true);
  REQUIRE(listed(view) == Names{"brick/late", "brick/wall"});

  view.setAttribute(Qt::WA_DontShowOnScreen);
  view.show();
  const auto hide = qScopeGuard([&] { view.hide(); });
  if (!QTest::qWaitFor(
        [&] { return view.isValid() && !view.grabFramebuffer().isNull(); }, 3000))
  {
    SKIP("No OpenGL context on this platform");
  }
  pending->loadSync();
  REQUIRE(std::holds_alternative<gl::ResourceFailed>(pending->state()));
  // The layout is not rebuilt behind a paint's back...
  const auto builds = view.layoutBuildCount();
  REQUIRE_FALSE(view.grabFramebuffer().isNull());
  CHECK(view.layoutBuildCount() == builds);
  // ...but right after it, once.
  REQUIRE(QTest::qWaitFor([&] { return view.layoutBuildCount() > builds; }, 3000));
  CHECK(listed(view) == Names{"brick/wall"});
  const auto settled = view.layoutBuildCount();
  REQUIRE_FALSE(view.grabFramebuffer().isNull());
  QApplication::processEvents();
  CHECK(view.layoutBuildCount() == settled);
}

TEST_CASE("Failed on-demand previews are logged only when the map uses them")
{
  // Scrolling a picker over tens of thousands of mounted materials requests many
  // previews that cannot exist; their tiles show that. The console is for the map.
  struct Recorder : Logger
  {
    std::vector<std::pair<LogLevel, std::string>> messages;
    void doLog(const LogLevel level, const std::string_view message) override
    {
      messages.emplace_back(level, std::string{message});
    }
  };
  auto f = ListingFixture{};
  auto& manager = f.document->map().materialManager();
  manager.clear();
  manager.setMaterialCollections(mountedCatalogue());
  auto recorder = Recorder{};
  f.document->setTargetLogger(&recorder);
  const auto detach = qScopeGuard([&] { f.document->setTargetLogger(nullptr); });
  recorder.messages.clear(); // Attaching replays what the document logged so far.

  const auto* broken = manager.material("metal/broken");
  REQUIRE(broken);
  const auto id = broken->textureResource().id();
  f.document->reportOnDemandResourceFailure(id, "Could not load texture 'x'");
  CHECK(recorder.messages.empty());

  broken->incUsageCount();
  f.document->reportOnDemandResourceFailure(id, "Could not load texture 'x'");
  REQUIRE(recorder.messages.size() == 1);
  CHECK(recorder.messages[0].first == LogLevel::Warn);
  CHECK(recorder.messages[0].second.find("Could not load texture 'x'") == 0);
  CHECK(recorder.messages[0].second.find("used by this map") != std::string::npos);

  // A preview from another catalogue (another game's content) is not this map's.
  const auto foreign = material("concrete/elsewhere", true);
  f.document->reportOnDemandResourceFailure(foreign.textureResource().id(), "other");
  CHECK(recorder.messages.size() == 1);
}

TEST_CASE("Material browser Show menu applies only to Source maps")
{
  auto env = fs::TestEnvironment{};
  auto& prefs = PreferenceManager::instance();
  const auto restore = qScopeGuard([&] {
    prefs.resetToDefault(Preferences::SourceMaterialBrowserHiddenCategories);
    prefs.resetToDefault(Preferences::SourceMaterialBrowserHideUnavailable);
  });
  prefs.resetToDefault(Preferences::SourceMaterialBrowserHiddenCategories);
  prefs.resetToDefault(Preferences::SourceMaterialBrowserHideUnavailable);
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();

  SECTION("other formats keep listing everything and have no menu")
  {
    auto document = MapDocument::createDocument(
                      app.environmentConfig(),
                      mdl::QuakeGameInfo,
                      mdl::MapFormat::Valve,
                      vm::bbox3d{8192},
                      app.taskManager(),
                      app.glManager().resourceManager())
                    | kdl::value();
    auto browser = MaterialBrowser{app, *document};
    auto* view = browser.findChild<MaterialBrowserView*>();
    auto* show = browser.findChild<QToolButton*>("materialBrowserShow");
    REQUIRE(view);
    REQUIRE(show);
    CHECK(show->isHidden());
    CHECK(view->hiddenSourceCategories() == 0u);
    CHECK_FALSE(view->hidesUnavailable());
  }

  SECTION("a Source map starts with world materials and stores each choice")
  {
    {
      auto stream = std::ofstream{env.dir() / "listing.vmf", std::ios::binary};
      stream << "world { id 1 classname worldspawn }\n";
      REQUIRE(stream);
    }
    auto document = MapDocument::loadDocument(
                      app.environmentConfig(),
                      mdl::QuakeGameInfo,
                      mdl::MapFormat::SourceVMF,
                      vm::bbox3d{8192},
                      env.dir() / "listing.vmf",
                      app.taskManager(),
                      app.glManager().resourceManager())
                    | kdl::value();
    auto browser = MaterialBrowser{app, *document};
    auto other = MaterialBrowser{app, *document};
    auto* view = browser.findChild<MaterialBrowserView*>();
    auto* otherView = other.findChild<MaterialBrowserView*>();
    auto* show = browser.findChild<QToolButton*>("materialBrowserShow");
    auto* models = browser.findChild<QAction*>("materialBrowserShowModels");
    auto* unavailable = browser.findChild<QAction*>("materialBrowserShowUnavailable");
    auto* everything = browser.findChild<QAction*>("materialBrowserShowEverything");
    auto* worldOnly = browser.findChild<QAction*>("materialBrowserShowWorldOnly");
    REQUIRE(view);
    REQUIRE(otherView);
    REQUIRE(show);
    REQUIRE(models);
    REQUIRE(unavailable);
    REQUIRE(everything);
    REQUIRE(worldOnly);
    CHECK_FALSE(show->isHidden());
    CHECK(view->hiddenSourceCategories() == mdl::NonWorldSourceMaterialCategories);
    CHECK(view->hidesUnavailable());
    CHECK_FALSE(models->isChecked());
    CHECK_FALSE(unavailable->isChecked());

    models->trigger();
    CHECK(models->isChecked());
    const auto withoutModels =
      mdl::NonWorldSourceMaterialCategories & ~bit(Category::Model);
    CHECK(view->hiddenSourceCategories() == withoutModels);
    CHECK(pref(Preferences::SourceMaterialBrowserHiddenCategories) == int(withoutModels));
    // The stored choice reaches every open browser, and nothing else changed.
    CHECK(otherView->hiddenSourceCategories() == withoutModels);
    CHECK(view->hidesUnavailable());

    unavailable->trigger();
    CHECK(unavailable->isChecked());
    CHECK_FALSE(view->hidesUnavailable());
    CHECK_FALSE(pref(Preferences::SourceMaterialBrowserHideUnavailable));
    CHECK(view->hiddenSourceCategories() == withoutModels);
    CHECK(models->isChecked());

    worldOnly->trigger();
    CHECK(view->hiddenSourceCategories() == mdl::NonWorldSourceMaterialCategories);
    CHECK(view->hidesUnavailable());
    CHECK_FALSE(models->isChecked());
    CHECK_FALSE(unavailable->isChecked());

    everything->trigger();
    CHECK(view->hiddenSourceCategories() == 0u);
    CHECK_FALSE(view->hidesUnavailable());
    CHECK(otherView->hiddenSourceCategories() == 0u);
    CHECK(models->isChecked());
    CHECK(unavailable->isChecked());
  }

  SECTION("revealing a hidden material lists its kind here without storing it")
  {
    {
      auto stream = std::ofstream{env.dir() / "reveal.vmf", std::ios::binary};
      stream << "world { id 1 classname worldspawn }\n";
      REQUIRE(stream);
    }
    auto document = MapDocument::loadDocument(
                      app.environmentConfig(),
                      mdl::QuakeGameInfo,
                      mdl::MapFormat::SourceVMF,
                      vm::bbox3d{8192},
                      env.dir() / "reveal.vmf",
                      app.taskManager(),
                      app.glManager().resourceManager())
                    | kdl::value();
    auto logger = NullLogger{};
    auto manager = gl::MaterialManager{logger};
    manager.setMaterialCollections(mountedCatalogue());
    auto browser = MaterialBrowser{app, *document};
    browser.setMaterialManager(&manager);
    const auto detach = qScopeGuard([&] { browser.setMaterialManager(nullptr); });
    auto* view = browser.findChild<MaterialBrowserView*>();
    auto* models = browser.findChild<QAction*>("materialBrowserShowModels");
    auto* unavailable = browser.findChild<QAction*>("materialBrowserShowUnavailable");
    REQUIRE(view);
    REQUIRE(models);
    REQUIRE(unavailable);
    view->resize(1000, 700);
    REQUIRE(
      listed(*view) == Names{"concrete/floor", "concrete/wall", "tools/toolsnodraw"});

    browser.revealMaterial(manager.material("models/props/crate"));
    CHECK(models->isChecked());
    CHECK(
      listed(*view)
      == Names{
        "concrete/floor", "concrete/wall", "models/props/crate", "tools/toolsnodraw"});
    CHECK(
      pref(Preferences::SourceMaterialBrowserHiddenCategories)
      == int(mdl::NonWorldSourceMaterialCategories));

    browser.revealMaterial(manager.material("metal/broken"));
    CHECK(unavailable->isChecked());
    CHECK(listed(*view).size() == 5);
    CHECK(pref(Preferences::SourceMaterialBrowserHideUnavailable));
  }
}

} // namespace tb::ui

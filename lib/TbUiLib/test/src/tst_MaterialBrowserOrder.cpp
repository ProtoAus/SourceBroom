/*
 SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <QApplication>
#include <QResizeEvent>
#include <QScopeGuard>

#include "base/Logger.h"
#include "gl/GlManager.h"
#include "gl/Material.h"
#include "gl/MaterialCollection.h"
#include "gl/MaterialManager.h"
#include "gl/Texture.h"
#include "gl/TextureResource.h"
#include "mdl/GameConfigFixture.h"
#include "mdl/Map.h"
#include "mdl/MapFormat.h"
#include "mdl/Map_Assets.h"
#include "ui/AppControllerFixture.h"
#include "ui/MapDocument.h"
#include "ui/MaterialBrowserView.h"

#include "kd/result.h"
#include "kd/string_compare_natural.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

namespace tb::ui
{
namespace
{
using Materials = std::vector<const gl::Material*>;
using Collections = std::vector<const gl::MaterialCollection*>;

struct Query
{
  std::string text;
  std::string folder;
  bool all = true;
};

std::unique_ptr<MapDocument> createOrderDocument(AppController& app)
{
  return MapDocument::createDocument(
           app.environmentConfig(),
           mdl::QuakeGameInfo,
           mdl::MapFormat::Valve,
           vm::bbox3d{8192},
           app.taskManager(),
           app.glManager().resourceManager())
         | kdl::value();
}

gl::MaterialCollection collection(
  std::filesystem::path path, const std::vector<std::string>& names)
{
  auto values = std::vector<gl::Material>{};
  for (const auto& name : names)
  {
    values.emplace_back(name, gl::createTextureResource(gl::Texture{16, 16}));
  }
  return gl::MaterialCollection{std::move(path), std::move(values)};
}

std::vector<gl::MaterialCollection> uniqueCatalogue()
{
  auto result = std::vector<gl::MaterialCollection>{};
  result.push_back(collection(
    "first",
    {"brick/m20_red_wall", "brick/m3_blue_floor", "brick/m1_red_wall", "tools/nodraw"}));
  result.push_back(collection(
    "second",
    {"brickish/red_wall",
     "brick/nested/m11_red_wall",
     "brick/nested/m2_blue_floor",
     "other/stone"}));
  return result;
}

Collections selectedCollections(
  const gl::MaterialManager& manager,
  const std::optional<std::vector<std::filesystem::path>>& paths = std::nullopt)
{
  auto result = Collections{};
  for (const auto& item : manager.collections())
  {
    if (!paths || std::ranges::find(*paths, item.path()) != paths->end())
    {
      result.push_back(&item);
    }
  }
  return result;
}

// The pre-cache gather -> filter -> unstable sort pipeline, independently applied
// to original collection entries (NOT manager.materials(), which deduplicates names).
Materials referenceOrder(
  const Collections& collections,
  const Query& query,
  const bool grouped,
  const bool hideUnused = false,
  const MaterialSortOrder order = MaterialSortOrder::Name)
{
  const auto filteredSorted = [&](Materials values) {
    std::erase_if(values, [&](const auto* material) {
      return (hideUnused && material->usageCount() == 0)
             || !materialMatchesFilter(
               material->name(), query.folder, query.text, query.all);
    });
    std::sort(values.begin(), values.end(), [&](const auto* lhs, const auto* rhs) {
      if (order == MaterialSortOrder::Usage && lhs->usageCount() != rhs->usageCount())
      {
        return lhs->usageCount() > rhs->usageCount();
      }
      return kdl::ci::string_less_natural{}(lhs->name(), rhs->name());
    });
    return values;
  };
  auto result = Materials{};
  for (const auto* item : collections)
  {
    auto group = Materials{};
    for (const auto& material : item->materials())
    {
      group.push_back(&material);
    }
    if (grouped)
    {
      group = filteredSorted(std::move(group));
    }
    result.insert(result.end(), group.begin(), group.end());
  }
  return grouped ? result : filteredSorted(std::move(result));
}

Materials layoutOrder(MaterialBrowserView& view)
{
  auto result = Materials{};
  view.scrollToCell([&](const LayoutCell& cell) {
    result.push_back(cell.itemAs<const gl::Material*>());
    return false;
  });
  return result;
}

void applyQuery(MaterialBrowserView& view, const Query& query)
{
  view.setMatchAllTerms(query.all);
  view.setMaterialFolder(query.folder);
  view.setFilterText(query.text);
}

struct OrderFixture
{
  AppControllerFixture app;
  std::unique_ptr<MapDocument> document = createOrderDocument(app.appController());
  NullLogger logger;
  gl::MaterialManager first{logger};
  gl::MaterialManager second{logger};
  MaterialBrowserView view{app.appController(), nullptr, *document};

  OrderFixture()
  {
    first.setMaterialCollections(uniqueCatalogue());
    second.setMaterialCollections(uniqueCatalogue());
    view.setMaterialManager(&first);
    view.resize(1000, 700);
    // Hidden CPU-layout control: deliver the same resize without opening a GL window.
    auto resize = QResizeEvent{view.size(), QSize{}};
    QApplication::sendEvent(&view, &resize);
  }
};

std::uint64_t checksum(const Materials& values)
{
  auto value = std::uint64_t{14695981039346656037ull};
  for (const auto* material : values)
  {
    for (const auto c : material->name())
    {
      value = (value ^ static_cast<unsigned char>(c)) * 1099511628211ull;
    }
    value = (value ^ 0xffu) * 1099511628211ull;
  }
  return value;
}
} // namespace

TEST_CASE("Material browser Name order reuse retains live catalogue semantics")
{
  auto f = OrderFixture{};
  auto& view = f.view;
  const auto queries = std::vector<Query>{
    {"", "", true},
    {"red wall", "", true},
    {"red unknown", "", false},
    {"blue\tfloor", "", true},
    {"blue\tfloor", "", false},
    {"", "BRICK", true},
    {" ", "brick/nested/", true},
    {"red", "brick/nest", true},
    {"no_match", "", true},
    {"red red wall", "brick", true}};

  SECTION("unique names reuse Name order across queries and grouped layouts")
  {
    for (const auto grouped : {false, true})
    {
      CAPTURE(grouped);
      view.setGroup(grouped);
      applyQuery(view, {});
      REQUIRE(
        layoutOrder(view) == referenceOrder(selectedCollections(f.first), {}, grouped));
      const auto sorts = view.nameSortCount();
      for (const auto& query : queries)
      {
        CAPTURE(query.text, query.folder, query.all);
        applyQuery(view, query);
        CHECK(
          layoutOrder(view)
          == referenceOrder(selectedCollections(f.first), query, grouped));
        CHECK(view.nameSortCount() == sorts);
      }
    }
  }
  SECTION("cold narrow queries never sort an entire catalogue just to fill the cache")
  {
    view.clear();
    for (const auto& query : std::vector<Query>{
           {"nodraw", "", true}, {"red", "", true}, {"no_match", "", true}})
    {
      applyQuery(view, query);
      const auto count = view.nameSortMaterialCount();
      const auto expected = referenceOrder(selectedCollections(f.first), query, false);
      CHECK(layoutOrder(view) == expected);
      CHECK(view.nameSortMaterialCount() - count == expected.size());
    }
  }
  SECTION("in-place names cannot silently reuse a stale or newly equivalent order")
  {
    REQUIRE(layoutOrder(view) == referenceOrder(selectedCollections(f.first), {}, false));
    auto* material = f.first.material("brick/m1_red_wall");
    REQUIRE(material);
    const auto image = gl::createTextureResource(gl::Texture{16, 16});
    auto sorts = view.nameSortCount();
    *material = gl::Material{"zzz/new_name", image};
    view.invalidate();
    CHECK(layoutOrder(view) == referenceOrder(selectedCollections(f.first), {}, false));
    CHECK(view.nameSortCount() == sorts + 1);
    sorts = view.nameSortCount();
    applyQuery(view, {"red", "", true});
    CHECK(
      layoutOrder(view)
      == referenceOrder(selectedCollections(f.first), {"red", "", true}, false));
    CHECK(view.nameSortCount() == sorts);
    *material = gl::Material{"brick/m3_blue_floor", image};
    applyQuery(view, {});
    CHECK(layoutOrder(view) == referenceOrder(selectedCollections(f.first), {}, false));
    CHECK(view.nameSortCount() > sorts);
  }
  SECTION("equivalent names retain original unstable-sort subset behavior")
  {
    auto names = std::vector<std::string>{};
    for (auto i = 0; i < 40; ++i)
    {
      names.push_back(
        i % 3 == 0   ? "brick/same"
        : i % 3 == 1 ? "BRICK/SAME"
                     : "other/item" + std::to_string(i));
    }
    auto values = std::vector<gl::MaterialCollection>{};
    values.push_back(collection("one", names));
    std::reverse(names.begin(), names.end());
    values.push_back(collection("two", names));
    f.first.clear();
    f.first.setMaterialCollections(std::move(values));
    REQUIRE(f.first.materials().size() < 80); // Browser must retain shadowed entries.
    for (const auto grouped : {false, true})
    {
      view.setGroup(grouped);
      for (const auto& query : std::vector<Query>{
             {"", "", true},
             {"same", "", true},
             {"item", "", true},
             {"SaMe", "brick", false}})
      {
        const auto sorts = view.nameSortCount();
        applyQuery(view, query);
        view.invalidate();
        const auto collections = selectedCollections(f.first);
        CHECK(layoutOrder(view) == referenceOrder(collections, query, grouped));
        const auto hasTies = [](const Materials& materials) {
          return std::ranges::adjacent_find(
                   materials,
                   [](const auto* lhs, const auto* rhs) {
                     return !kdl::ci::string_less_natural{}(lhs->name(), rhs->name())
                            && !kdl::ci::string_less_natural{}(rhs->name(), lhs->name());
                   })
                 != materials.end();
        };
        const auto fallback =
          grouped ? std::ranges::any_of(
                      collections,
                      [&](const auto* item) {
                        return hasTies(referenceOrder(Collections{item}, query, false));
                      })
                  : hasTies(referenceOrder(collections, query, false));
        if (fallback)
        {
          CHECK(view.nameSortCount() > sorts); // Original subset sort, no tie-breaker.
        }
        else
        {
          CHECK(view.nameSortCount() == sorts); // Safe strict subset may still reuse.
        }
      }
    }
  }
  SECTION("live Usage and Hide-unused remain authoritative without re-sorting names")
  {
    auto* first = f.first.material("brick/m20_red_wall");
    auto* second = f.first.material("brick/m3_blue_floor");
    REQUIRE(first);
    REQUIRE(second);
    auto release = qScopeGuard([&] {
      for (const auto* material : {first, second})
      {
        for (auto i = material->usageCount(); i > 0; --i)
        {
          material->decUsageCount();
        }
      }
    });
    first->incUsageCount();
    second->incUsageCount();
    second->incUsageCount();
    applyQuery(view, {});
    REQUIRE(layoutOrder(view) == referenceOrder(selectedCollections(f.first), {}, false));
    const auto sorts = view.nameSortCount();
    view.setSortOrder(MaterialSortOrder::Usage);
    CHECK(
      layoutOrder(view)
      == referenceOrder(
        selectedCollections(f.first), {}, false, false, MaterialSortOrder::Usage));
    view.setHideUnused(true);
    f.document->materialUsageCountsDidChangeNotifier();
    CHECK(
      layoutOrder(view)
      == referenceOrder(
        selectedCollections(f.first), {}, false, true, MaterialSortOrder::Usage));
    view.setSortOrder(MaterialSortOrder::Name);
    CHECK(
      layoutOrder(view) == referenceOrder(selectedCollections(f.first), {}, false, true));
    CHECK(view.nameSortCount() == sorts);
    const auto builds = view.layoutBuildCount();
    first->decUsageCount(); // A live Used-only membership change, not a query change.
    f.document->materialUsageCountsDidChangeNotifier();
    CHECK(
      layoutOrder(view) == referenceOrder(selectedCollections(f.first), {}, false, true));
    CHECK(view.layoutBuildCount() == builds + 1);
    CHECK(view.nameSortCount() == sorts);
  }
  SECTION(
    "manager switches, disable, clear and same-sized replacement discard old pointers")
  {
    view.setMaterialManager(&f.second);
    REQUIRE(
      layoutOrder(view) == referenceOrder(selectedCollections(f.second), {}, false));
    view.setMaterialManager(&f.first);
    REQUIRE(layoutOrder(view) == referenceOrder(selectedCollections(f.first), {}, false));
    const auto oldImage = f.first.material("brick/m1_red_wall")->weakTextureResource();
    view.setBrowsingEnabled(false);
    CHECK(layoutOrder(view).empty());
    f.first.clear();
    CHECK(oldImage.expired()); // Cache must not pin resources or old catalogues.
    auto replacement = std::vector<gl::MaterialCollection>{};
    replacement.push_back(collection("first", {"new/z", "new/a", "new/d", "new/b"}));
    replacement.push_back(collection("second", {"new/c", "new/y", "new/x", "new/e"}));
    f.first.setMaterialCollections(std::move(replacement));
    view.setBrowsingEnabled(true);
    CHECK(layoutOrder(view) == referenceOrder(selectedCollections(f.first), {}, false));
    f.first.clear();
    f.first.setMaterialCollections(uniqueCatalogue()); // Same size, while still enabled.
    view.invalidate();
    CHECK(layoutOrder(view) == referenceOrder(selectedCollections(f.first), {}, false));
    const auto sorts = view.nameSortCount();
    view.clear();
    view.invalidate();
    CHECK(layoutOrder(view) == referenceOrder(selectedCollections(f.first), {}, false));
    CHECK(view.nameSortCount() == sorts + 1);
  }
  SECTION(
    "enabled path selection invalidates order even without catalogue revision changes")
  {
    auto& map = f.document->map();
    auto& manager = map.materialManager();
    manager.clear();
    manager.setMaterialCollections(uniqueCatalogue());
    view.setMaterialManager(nullptr);
    const auto revision = manager.catalogueRevision();
    for (const auto& paths : std::vector<std::vector<std::filesystem::path>>{
           {"first"}, {"second"}, {"first", "second"}, {"first"}})
    {
      mdl::setEnabledMaterialCollections(map, paths);
      REQUIRE(manager.catalogueRevision() == revision);
      view.invalidate();
      CHECK(
        layoutOrder(view)
        == referenceOrder(selectedCollections(manager, paths), {}, false));
    }
  }
}

TEST_CASE("Material browser never reads cells of a replaced catalogue")
{
  // A SIGSEGV report (19 Nov 2026) showed the browser activating an already freed
  // Material: its catalogue was replaced before the view was told to invalidate.
  auto f = OrderFixture{};
  auto& view = f.view;
  const auto currentMaterials = [](const gl::MaterialManager& manager) {
    auto result = std::vector<const gl::Material*>{};
    for (const auto& item : manager.collections())
    {
      for (const auto& material : item.materials())
      {
        result.push_back(&material);
      }
    }
    return result;
  };
  const auto allCurrent = [&](
                            const Materials& cells, const gl::MaterialManager& manager) {
    const auto live = currentMaterials(manager);
    return std::ranges::all_of(cells, [&](const auto* material) {
      return std::ranges::find(live, material) != live.end();
    });
  };
  auto replacement = [] {
    auto result = std::vector<gl::MaterialCollection>{};
    result.push_back(collection("first", {"new/z", "new/a"}));
    result.push_back(collection("second", {"new/c", "new/y", "new/x"}));
    return result;
  };

  SECTION("document catalogue replaced without a notification")
  {
    auto& manager = f.document->map().materialManager();
    manager.clear();
    manager.setMaterialCollections(uniqueCatalogue());
    view.setMaterialManager(nullptr);
    REQUIRE(layoutOrder(view).size() == 8);

    manager.clear();
    manager.setMaterialCollections(replacement());
    const auto builds = view.layoutBuildCount();
    const auto cells = layoutOrder(view); // No invalidate(): the old cells are freed.
    CHECK(view.layoutBuildCount() == builds + 1);
    CHECK(allCurrent(cells, manager));
    CHECK(cells == referenceOrder(selectedCollections(manager), {}, false));

    // An unchanged catalogue keeps its layout.
    CHECK(layoutOrder(view) == cells);
    CHECK(view.layoutBuildCount() == builds + 1);
  }

  SECTION("a replacement manager at the same address has a different revision")
  {
    auto slot = std::optional<gl::MaterialManager>{};
    slot.emplace(f.logger);
    slot->setMaterialCollections(uniqueCatalogue());
    const auto* address = &*slot;
    const auto oldRevision = slot->catalogueRevision();
    view.setMaterialManager(&*slot);
    REQUIRE(layoutOrder(view).size() == 8);

    slot.reset();
    slot.emplace(f.logger);
    slot->setMaterialCollections(replacement());
    REQUIRE(&*slot == address);
    CHECK(slot->catalogueRevision() != oldRevision);
    const auto cells = layoutOrder(view);
    CHECK(allCurrent(cells, *slot));
    CHECK(cells == referenceOrder(selectedCollections(*slot), {}, false));
    view.setMaterialManager(nullptr);
  }

  SECTION("disabled browsing has no cells to go stale")
  {
    view.setBrowsingEnabled(false);
    CHECK(layoutOrder(view).empty());
    const auto builds = view.layoutBuildCount();
    f.first.clear();
    CHECK(layoutOrder(view).empty());
    CHECK(view.layoutBuildCount() == builds);
  }
}

TEST_CASE("Material browser defers a hidden layout until it is used")
{
  // Building a 55k-material layout for the (hidden) Face inspector page during window
  // construction cost about 0.45 s of CPU per opened Momentum map.
  auto f = OrderFixture{};
  auto& view = f.view;
  REQUIRE_FALSE(view.isVisible());
  CHECK(view.layoutBuildCount() == 0);

  view.resize(800, 600);
  auto resize = QResizeEvent{view.size(), QSize{1000, 700}};
  QApplication::sendEvent(&view, &resize);
  CHECK(view.layoutBuildCount() == 0);

  CHECK(layoutOrder(view).size() == 8);
  CHECK(view.layoutBuildCount() == 1);
}

TEST_CASE("Material browser Name sort matches case-insensitive natural order")
{
  auto f = OrderFixture{};
  auto names = std::vector<std::string>{
    "Tex10",
    "tex9",
    "TEX09",
    "tex9 ",
    "tex 9",
    "a",
    "A",
    "b2",
    "B10",
    "b02",
    "caf\xc3\xa9",
    "Caf\xc3\xa9",
    "cafe",
    "Z",
    "z_1",
    "z-1",
    "_x",
    "0",
    "00",
    "brick/A1",
    "Brick/a01",
    "brick/a1",
    "a",
    "Tex10",
    // 'I' does not fold to 'i' in Turkish and Azeri locales.
    "INDUSTRIAL/pipe",
    "industrial/Pipe2",
    "glass/window",
    "Iris",
    "iris"};
  auto values = std::vector<gl::MaterialCollection>{};
  values.push_back(collection("mixed", names));
  f.first.clear();
  f.first.setMaterialCollections(std::move(values));
  auto& view = f.view;
  for (const auto order : {MaterialSortOrder::Name, MaterialSortOrder::Usage})
  {
    CAPTURE(order == MaterialSortOrder::Name);
    view.setSortOrder(order);
    view.invalidate();
    const auto toNames = [](const Materials& values) {
      auto result = std::vector<std::string>{};
      for (const auto* material : values)
      {
        result.push_back(material->name());
      }
      return result;
    };
    const auto actual = layoutOrder(view);
    const auto expected =
      referenceOrder(selectedCollections(f.first), {}, false, false, order);
    CHECK(toNames(actual) == toNames(expected));
    CHECK(actual == expected);
  }
}

TEST_CASE("Material browser Name order profiling opt-in", "[.][profiling]")
{
  auto f = OrderFixture{};
  auto names = std::vector<std::string>{};
  for (auto i = 0; i < 20000; ++i)
  {
    names.push_back(
      "group" + std::to_string(i % 4) + "/material" + std::to_string(100000 + i)
      + (i % 2 == 0 ? "_red_wall" : "_blue_floor"));
  }
  auto values = std::vector<gl::MaterialCollection>{};
  values.push_back(collection("materials", names));
  f.first.clear();
  f.first.setMaterialCollections(std::move(values));
  auto& view = f.view;
  const auto queries = std::vector<Query>{
    {"", "", true},
    {"material", "", true},
    {"MATERIAL", "", true},
    {"red wall", "", true},
    {"blue unknown", "", false},
    {"", "group0", true},
    {"", "group1", true},
    {"material", "group2", true},
    {"wall unknown", "", false},
    {"red", "", true},
    {"floor", "", true},
    {"material", "", false}};
  auto expected = std::vector<std::uint64_t>{};
  for (const auto& query : queries)
  {
    expected.push_back(
      checksum(referenceOrder(selectedCollections(f.first), query, false)));
  }
  // Warm font/layout once on both versions; compare repeated query rebuilds, not startup.
  view.invalidate();
  REQUIRE(layoutOrder(view).size() == 20000);
  for (auto sample = 0; sample < 3; ++sample)
  {
    const auto sorts = view.nameSortCount();
    const auto builds = view.layoutBuildCount();
    const auto start = std::chrono::steady_clock::now();
    auto actual = std::vector<std::uint64_t>{};
    for (const auto& query : queries)
    {
      applyQuery(view, query);
      actual.push_back(checksum(layoutOrder(view)));
    }
    const auto ms =
      std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start)
        .count();
    CHECK(actual == expected);
    std::cout << "MATERIAL_ORDER_PROFILE materials=20000 queries=" << queries.size()
              << " sample=" << sample << " ms=" << ms
              << " name_sorts=" << view.nameSortCount() - sorts
              << " layouts=" << view.layoutBuildCount() - builds
              << " first_checksum=" << actual.front() << '\n';
  }
}
} // namespace tb::ui

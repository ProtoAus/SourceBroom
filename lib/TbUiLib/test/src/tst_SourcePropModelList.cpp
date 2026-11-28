/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <QAbstractItemModelTester>
#include <QPersistentModelIndex>
#include <QSignalSpy>

#include "ui/MaterialBrowserView.h"
#include "ui/SourcePropModelList.h"

#include <catch2/catch_test_macros.hpp>

namespace tb::ui
{
TEST_CASE("Source prop model list")
{
  auto model = SourcePropModelList{};
  auto tester = QAbstractItemModelTester{
    &model, QAbstractItemModelTester::FailureReportingMode::Fatal};
  const auto paths = std::vector<std::filesystem::path>{
    "models/props/chair.mdl",
    "models/props/chair_big.mdl",
    "models/props/nested/table.mdl",
    "models/props_extra/chair.mdl",
    "models/other/table.mdl"};
  model.setPaths(paths);

  SECTION("read-only flat rows expose full native paths, tooltips and accessible names")
  {
    REQUIRE(model.rowCount() == int(paths.size()));
    CHECK(model.rowCount(model.index(0, 0)) == 0);
    CHECK_FALSE(model.index(0, 1).isValid());
    CHECK_FALSE(model.index(0, 0).parent().isValid());
    CHECK_FALSE(model.data({}).isValid());
    CHECK(model.path({}).empty());
    CHECK_FALSE(model.indexForPath("models/missing.mdl").isValid());
    auto other = SourcePropModelList{};
    other.setPaths(paths);
    CHECK_FALSE(model.data(other.index(0, 0)).isValid());
    CHECK(model.path(other.index(0, 0)).empty());
    for (auto row = 0; row < model.rowCount(); ++row)
    {
      const auto index = model.index(row, 0);
      const auto text = QString::fromStdString(paths[std::size_t(row)].generic_string());
      CHECK(model.path(index) == paths[std::size_t(row)]);
      CHECK(model.indexForPath(paths[std::size_t(row)]) == index);
      CHECK_FALSE(model.flags(index).testFlag(Qt::ItemIsEditable));
      for (const auto role :
           {Qt::DisplayRole,
            Qt::UserRole,
            Qt::ToolTipRole,
            Qt::AccessibleTextRole,
            Qt::AccessibleDescriptionRole})
      {
        CHECK(model.data(index, role).toString() == text);
      }
    }
  }
  SECTION("folder boundaries and all-term queries match the existing Source filter")
  {
    for (const auto* folder : {"", "models/props", "MODELS/PROPS/", "models/missing"})
    {
      for (const auto* query :
           {"", "  \t\r\n", "CHAIR props", "chair\tBIG", "table\r\nnested", "absent"})
      {
        CAPTURE(folder, query);
        auto expected = std::vector<std::filesystem::path>{};
        for (const auto& path : paths)
        {
          if (materialMatchesFilter(path.generic_string(), folder, query, true))
          {
            expected.push_back(path);
          }
        }
        model.setFilter(folder, query);
        auto actual = std::vector<std::filesystem::path>{};
        for (auto row = 0; row < model.rowCount(); ++row)
        {
          actual.push_back(model.path(model.index(row, 0)));
        }
        CHECK(actual == expected);
      }
    }
  }
  SECTION("reload and filter changes invalidate indexes and never retain removed paths")
  {
    auto resets = QSignalSpy{&model, &QAbstractItemModel::modelReset};
    const auto old = QPersistentModelIndex{model.index(0, 0)};
    model.setFilter("models/props", "chair");
    CHECK_FALSE(old.isValid());
    CHECK(resets.size() == 1);
    model.setFilter("models/props", "chair");
    CHECK(resets.size() == 1);
    CHECK_FALSE(model.indexForPath(paths.back()).isValid());
    model.setPaths({"models/props/new_chair.mdl", "models/props_extra/chair.mdl"});
    REQUIRE(model.rowCount() == 1);
    CHECK(model.path(model.index(0, 0)) == "models/props/new_chair.mdl");
    CHECK_FALSE(model.indexForPath(paths.front()).isValid());
    model.setPaths({});
    CHECK(model.rowCount() == 0);
    model.setPaths(paths);
    CHECK(model.rowCount() == 2);
  }
  SECTION("large catalogues retain strings across filters without per-row insertions")
  {
    auto large = std::vector<std::filesystem::path>{};
    constexpr auto count = 32768;
    large.reserve(count);
    for (auto i = 0; i < count; ++i)
    {
      large.emplace_back("models/props/model_" + std::to_string(i) + ".mdl");
    }
    model.setPaths(std::move(large));
    REQUIRE(model.rowCount() == count);
    const auto label = model.data(model.index(1234, 0)).toString();
    auto insertions = QSignalSpy{&model, &QAbstractItemModel::rowsInserted};
    for (auto i = 0; i < 8; ++i)
    {
      model.setFilter("models/props", "MODEL_1234 .MDL");
      REQUIRE(model.rowCount() == 11);
      CHECK(model.data(model.index(0, 0)).toString().constData() == label.constData());
      model.setFilter({}, {});
      CHECK(model.rowCount() == count);
      CHECK(model.data(model.index(1234, 0)).toString().constData() == label.constData());
    }
    CHECK(insertions.isEmpty());
  }
}
} // namespace tb::ui

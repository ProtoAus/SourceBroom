/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <QAbstractItemModelTester>
#include <QComboBox>
#include <QPersistentModelIndex>
#include <QSignalSpy>

#include "ui/SourcePropFolderList.h"
#include "ui/SourcePropModelList.h"

#include <utility>

#include <catch2/catch_test_macros.hpp>

namespace tb::ui
{
TEST_CASE("Source prop folder list")
{
  auto model = SourcePropFolderList{};
  auto tester = QAbstractItemModelTester{
    &model, QAbstractItemModelTester::FailureReportingMode::Fatal};
  auto resets = QSignalSpy{&model, &QAbstractItemModel::modelReset};
  auto insertions = QSignalSpy{&model, &QAbstractItemModel::rowsInserted};
  CHECK(model.rowCount() == 0);
  model.setFolders(
    {"models", "models/props", "models/props_extra"}, "All model folders (3)");
  CHECK(resets.count() == 1);
  CHECK(insertions.isEmpty());

  SECTION("read-only demand data validates model and row and shares prepared strings")
  {
    CHECK(model.rowCount() == 4);
    CHECK(model.rowCount(model.index(0, 0)) == 0);
    CHECK_FALSE(model.index(0, 1).isValid());
    CHECK_FALSE(model.data({}).isValid());
    CHECK_FALSE(model.data(model.index(0, 0), Qt::DecorationRole).isValid());
    CHECK(model.index(0, 0).data().toString() == "All model folders (3)");
    CHECK(model.index(0, 0).data(Qt::UserRole).toString().isEmpty());
    auto other = SourcePropFolderList{};
    other.setFolders({}, "Other");
    CHECK_FALSE(model.data(other.index(0, 0)).isValid());
    for (auto row = 1; row < model.rowCount(); ++row)
    {
      const auto index = model.index(row, 0);
      const auto label = index.data().toString();
      CHECK_FALSE(model.flags(index).testFlag(Qt::ItemIsEditable));
      CHECK_FALSE(model.setData(index, "cannot edit"));
      for (const auto role :
           {Qt::UserRole,
            Qt::ToolTipRole,
            Qt::AccessibleTextRole,
            Qt::AccessibleDescriptionRole})
      {
        CHECK(index.data(role).toString().constData() == label.constData());
      }
    }
  }
  SECTION("combo currentData retains prefix boundaries and all-folder semantics")
  {
    auto combo = QComboBox{};
    combo.setModel(&model);
    auto paths = SourcePropModelList{};
    paths.setPaths(
      {"models/props/chair.mdl",
       "models/props/nested/table.mdl",
       "models/props_extra/chair.mdl"});
    combo.setCurrentIndex(2);
    CHECK(combo.currentText() == "models/props");
    CHECK(combo.currentData().toString() == "models/props");
    paths.setFilter(combo.currentData().toString().toStdString(), "CHAIR");
    REQUIRE(paths.rowCount() == 1);
    CHECK(paths.path(paths.index(0, 0)) == "models/props/chair.mdl");
    combo.setCurrentIndex(0);
    paths.setFilter(combo.currentData().toString().toStdString(), "CHAIR");
    CHECK(paths.rowCount() == 2);
  }
  SECTION("reset clears persistent authority and reuses the same model on remount")
  {
    const auto old = QPersistentModelIndex{model.index(2, 0)};
    model.clear();
    CHECK_FALSE(old.isValid());
    CHECK(model.rowCount() == 0);
    model.setFolders({"models/new"}, "All model folders (1)");
    CHECK(model.rowCount() == 2);
    CHECK(model.index(1, 0).data(Qt::UserRole).toString() == "models/new");
    model.setFolders({}, "All model folders (0)");
    CHECK(model.rowCount() == 1);
    CHECK(resets.count() == 4);
    CHECK(insertions.isEmpty());
  }
}

TEST_CASE("Source prop folder list publishes 100000 owned folders without row insertion")
{
  auto folders = SourcePropFolderList::PreparedFolders{};
  constexpr auto count = 100000;
  folders.reserve(count);
  for (auto i = 0; i < count; ++i)
  {
    folders.push_back(QString{"models/folder_%1"}.arg(i));
  }
  const auto sample = folders[98765];
  auto model = SourcePropFolderList{};
  auto resets = QSignalSpy{&model, &QAbstractItemModel::modelReset};
  auto insertions = QSignalSpy{&model, &QAbstractItemModel::rowsInserted};
  model.setFolders(std::move(folders), "All model folders (100000)");
  REQUIRE(model.rowCount() == count + 1);
  CHECK(resets.count() == 1);
  CHECK(insertions.isEmpty());
  for (auto i = 0; i < 20; ++i)
  {
    CHECK(model.index(98766, 0).data().toString().constData() == sample.constData());
    CHECK(model.index(98766, 0).data(Qt::UserRole).toString() == sample);
  }
  CHECK(model.children().isEmpty());
  model.clear();
  CHECK(model.rowCount() == 0);
  CHECK(resets.count() == 2);
}
} // namespace tb::ui

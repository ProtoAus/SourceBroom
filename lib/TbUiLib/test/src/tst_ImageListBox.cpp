/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <QAccessible>
#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QListWidget>
#include <QPixmap>
#include <QTemporaryDir>
#include <QtEndian>

#include "base/PreferenceManager.h"
#include "mdl/GameConfigFixture.h"
#include "ui/GameListBox.h"
#include "ui/ImageListBox.h"
#include "ui/QPathUtils.h"
#include "ui/SourceAssetPicker.h"

#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

namespace tb::ui
{
namespace
{
class AccessibleImages : public ImageListBox
{
public:
  using ControlListBox::reload;
  using ControlListBox::updateItems;
  std::vector<std::pair<QString, QString>> values;
  AccessibleImages()
    : ImageListBox{"Empty", false}
  {
  }

private:
  size_t itemCount() const override { return values.size(); }
  QString title(size_t index) const override { return values[index].first; }
  QString subtitle(size_t index) const override { return values[index].second; }
};
} // namespace

TEST_CASE("Game list icons preserve CSS size and halve Momentum without upscaling")
{
  for (const auto extent : {32, 64, 128})
  {
    for (const auto ratio : {1.0, 1.25, 1.5, 2.0})
    {
      auto input = QPixmap{extent, extent};
      input.setDevicePixelRatio(ratio);
      input.fill(Qt::red);
      const auto fitted = gameListIcon(input);
      CHECK(fitted.deviceIndependentSize() == QSizeF{32, 32});
      CHECK(fitted.devicePixelRatio() == ratio);
      CHECK(
        fitted.toImage().pixelColor(fitted.width() / 2, fitted.height() / 2) == Qt::red);
    }
  }
  auto wide = QPixmap{32, 16};
  wide.fill(Qt::red);
  const auto image = gameListIcon(wide).toImage();
  CHECK(image.pixelColor(16, 0).alpha() == 0);
  CHECK(image.pixelColor(16, 7).alpha() == 0);
  CHECK(image.pixelColor(16, 8) == Qt::red);
  CHECK(image.pixelColor(16, 23) == Qt::red);
  CHECK(image.pixelColor(16, 24).alpha() == 0);
  auto css = QPixmap{32, 32};
  css.fill(Qt::green);
  CHECK(gameListIcon(css).toImage() == css.toImage());
  auto small = QPixmap{16, 16};
  small.fill(Qt::blue);
  const auto padded = gameListIcon(small).toImage();
  CHECK(padded.pixelColor(16, 7).alpha() == 0);
  CHECK(padded.pixelColor(16, 8) == Qt::blue);
  CHECK(padded.pixelColor(16, 23) == Qt::blue);
  CHECK(padded.pixelColor(16, 24).alpha() == 0);
  CHECK(gameListIcon({}).isNull());
}

TEST_CASE("Explicit Source profile logo is not replaced by the installed game icon")
{
  auto root = QTemporaryDir{};
  REQUIRE(root.isValid());
  auto info = mdl::QuakeGameInfo;
  info.gameConfig.name = "Source 1 (Generic)";
  info.gameConfig.fileFormats = {{"Source VMF", {}}};
  info.gameConfig.fileSystemConfig.packageFormat.format = "vpk";
  auto logo = QPixmap{32, 32};
  logo.fill(Qt::green);
  const auto configured = root.path() + "/profile.png";
  REQUIRE(logo.save(configured, "PNG"));
  info.gameConfig.icon = pathFromQString(configured);
  auto installed = QPixmap{32, 32};
  installed.fill(Qt::blue);
  auto png = QByteArray{};
  auto buffer = QBuffer{&png};
  REQUIRE(buffer.open(QIODevice::WriteOnly));
  REQUIRE(installed.save(&buffer, "PNG"));
  auto ico = QByteArray(22, '\0');
  qToLittleEndian<quint16>(1, ico.data() + 2);
  qToLittleEndian<quint16>(1, ico.data() + 4);
  ico[6] = 32;
  ico[7] = 32;
  qToLittleEndian<quint16>(1, ico.data() + 10);
  qToLittleEndian<quint16>(32, ico.data() + 12);
  qToLittleEndian<quint32>(quint32(png.size()), ico.data() + 14);
  qToLittleEndian<quint32>(22, ico.data() + 18);
  REQUIRE(QDir{}.mkpath(root.path() + "/resource"));
  auto file = QFile{root.path() + "/resource/game.ico"};
  REQUIRE(file.open(QIODevice::WriteOnly));
  REQUIRE(file.write(ico + png) == ico.size() + png.size());
  file.close();
  REQUIRE_FALSE(sourceAssetGameIcon(pathFromQString(root.path())).isNull());
  const auto oldPath = pref(info.gamePathPreference);
  struct RestorePath
  {
    mdl::GameInfo& info;
    std::filesystem::path path;
    ~RestorePath() { setPref(info.gamePathPreference, path); }
  } restore{info, oldPath};
  setPref(info.gamePathPreference, pathFromQString(root.path()));
  CHECK(gameListDisplayInfo(info).image.toImage() == logo.toImage());
  info.gameConfig.icon.clear();
  info.gamePathPreference.defaultValue = pathFromQString(root.path());
  CHECK(gameListDisplayInfo(info).image.toImage().pixelColor(16, 16) == Qt::blue);
  // A Generic map may use CSS content but must identify Source with HL2 artwork.
  const auto hl2 = root.path() + "/hl2";
  REQUIRE(QDir{}.mkpath(hl2 + "/resource"));
  REQUIRE(logo.save(hl2 + "/resource/game.png", "PNG"));
  info.gamePathPreference.defaultValue = pathFromQString(hl2);
  info.gameConfig.experimental = true;
  const auto displayed = gameListDisplayInfo(info);
  CHECK(displayed.image.toImage().pixelColor(16, 16) == Qt::green);
  CHECK(displayed.title == "Source 1 (Generic)");
  CHECK_FALSE(displayed.title.contains("experimental"));
}

TEST_CASE("ImageListBox exposes full accessible item labels and updates")
{
  auto box = AccessibleImages{};
  box.values = {
    {"Counter-Strike: Source", "Installed Source profile"},
    {"Momentum Mod", "Installed game directory"}};
  box.reload();
  auto* list = box.findChild<QListWidget*>("controlListBox_listWidget");
  REQUIRE(list);
  REQUIRE(list->count() == 2);
  CHECK(list->item(0)->data(Qt::AccessibleTextRole).toString() == box.values[0].first);
  CHECK(list->item(1)->data(Qt::AccessibleTextRole).toString() == box.values[1].first);
  CHECK(
    list->item(1)->data(Qt::AccessibleDescriptionRole).toString()
    == box.values[1].second);
  // The visual renderer is unchanged; do not draw an extra default list label.
  CHECK(list->item(0)->data(Qt::DisplayRole).toString().isEmpty());
  auto* accessible = QAccessible::queryAccessibleInterface(list);
  REQUIRE(accessible);
  REQUIRE(accessible->childCount() >= 2);
  REQUIRE(accessible->child(0));
  CHECK(accessible->child(0)->text(QAccessible::Name) == box.values[0].first);
  box.setCurrentRow(1);
  CHECK(box.selectedRow() == 1);
  box.values[1] = {
    QString::fromUtf8("Моментум ✓ ") + QString(1000, 'x'), "Updated description"};
  box.updateItems();
  CHECK(list->item(1)->data(Qt::AccessibleTextRole).toString() == box.values[1].first);
  CHECK(
    list->item(1)->data(Qt::AccessibleDescriptionRole).toString()
    == "Updated description");
  CHECK(box.selectedRow() == 1);
  REQUIRE(accessible->child(1));
  CHECK(accessible->child(1)->text(QAccessible::Name) == box.values[1].first);
  box.values.erase(box.values.begin());
  box.reload();
  REQUIRE(list->count() == 1);
  CHECK(list->item(0)->data(Qt::AccessibleTextRole).toString() == box.values[0].first);
  box.values.clear();
  box.reload();
  CHECK(list->count() == 0);
}
} // namespace tb::ui

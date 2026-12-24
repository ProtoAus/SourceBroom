/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <QComboBox>
#include <QDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPointer>
#include <QPushButton>
#include <QTest>

#include "base/Preference.h"
#include "fs/TestEnvironment.h"
#include "mdl/LayerNode.h"
#include "mdl/Map.h"
#include "mdl/MapFixture.h"
#include "mdl/Map_Selection.h"
#include "mdl/TransactionScope.h"
#include "mdl/VmfScene.h"
#include "mdl/WorldNode.h"
#include "ui/MapDocument.h"
#include "ui/MapDocumentFixture.h"
#include "ui/SourceWorldEditor.h"

#include <bit>
#include <cstdint>
#include <string>

#include <catch2/catch_test_macros.hpp>

namespace tb::ui
{
namespace
{
std::string skyPixel(const int format)
{
  auto bytes = std::string(80, '\0');
  const auto put = [&](
                     size_t i, uint8_t value) { bytes[i] = std::bit_cast<char>(value); };
  bytes.replace(0, 3, "VTF");
  put(4, 7);
  put(8, 2);
  put(12, 80);
  put(16, 4);
  put(18, 4);
  put(24, 1);
  put(52, uint8_t(format));
  put(56, 1);
  put(63, 1);
  if (format == 0)
  {
    for (int i = 0; i < 16; ++i)
    {
      bytes.append("\x11\x22\x33\x00", 4);
    }
  }
  else
  {
    if (format != 13)
    {
      bytes.append(8, '\0');
    }
    bytes.append("\x00\xf8\x00\x00\x00\x00\x00\x00", 8);
  }
  return bytes;
}

std::string worldMap()
{
  return "world { id 1 classname worldspawn skyname \"original\" future { id 8 } }\n"
         "entity { id 2 classname info_target targetname untouched origin \"0 0 0\" }\n";
}
} // namespace

TEST_CASE("Source skybox picker browses mounted materials and applies only to worldspawn")
{
  auto env = fs::TestEnvironment{};
  env.createFile("map.vmf", worldMap());
  env.createDirectory("game/materials/Skybox/custom");
  env.createFile(
    "game/gameinfo.txt",
    "GameInfo { FileSystem { SearchPaths { Game |gameinfo_path|. } } }");
  auto format = 13;
  for (const auto* face : {"ft", "rt", "bk", "lf", "up", "dn"})
  {
    const auto path = std::string{"game/materials/Skybox/custom/Dawn"} + face;
    env.createFile(
      path + ".VMT", std::string{"sky { $basetexture skybox/custom/Dawn"} + face + " }");
    env.createFile(path + ".vtf", skyPixel(format <= 15 ? format++ : 0));
  }
  env.createFile("game/materials/Skybox/partialFT.vmt", "sky { $basetexture missing }");
  env.createFile("game/materials/Skybox/unrelated.vmt", "sky {} ");
  auto config = mdl::MapFixtureConfig{.mapFormat = mdl::MapFormat::SourceVMF};
  auto& info = config.gameInfo.gameConfig;
  info.fileSystemConfig.searchPath.clear();
  info.fileSystemConfig.packageFormat = {{".vpk"}, "vpk"};
  info.materialConfig.root = "materials";
  info.materialConfig.extensions = {".vmt"};
  info.materialConfig.palette.clear();
  info.materialConfig.shaderSearchPath.clear();
  config.gameInfo.gamePathPreference =
    Preference<std::filesystem::path>{"Tests/WorldEditor/Skybox", env.dir() / "game"};
  auto fixture = MapDocumentFixture{};
  auto& document = fixture.load(env.dir() / "map.vmf", config);
  auto& map = document.map();
  auto* point = map.worldNode().defaultLayer()->children().front();
  mdl::selectNodes(map, {point});
  auto editor = SourceWorldEditor{document};
  editor.show();
  auto* browse = editor.findChild<QPushButton*>("sourceBrowseSkyboxes");
  REQUIRE(browse);
  browse->click();
  auto picker = QPointer<QDialog>{editor.findChild<QDialog*>("sourceSkyboxPicker")};
  REQUIRE(picker);
  auto* list = picker->findChild<QListWidget*>("skyboxGallery");
  auto* search = picker->findChild<QLineEdit*>("skyboxSearch");
  auto* apply = picker->findChild<QPushButton*>("skyboxApply");
  REQUIRE(list);
  REQUIRE(search);
  REQUIRE(apply);
  REQUIRE(QTest::qWaitFor([&] { return list->count() == 2; }));
  CHECK(list->item(0)->text() == "custom/Dawn");
  CHECK(list->item(1)->text().contains("partial"));
  for (const auto* face : {"ft", "rt", "bk", "lf", "up", "dn"})
  {
    const auto* side = picker->findChild<QLabel*>(QString{"skyboxFace_%1"}.arg(face));
    REQUIRE(side);
    REQUIRE(QTest::qWaitFor([&] { return !side->pixmap().isNull(); }));
    const auto color = side->pixmap().toImage().pixelColor(0, 0);
    CHECK(
      color
      == (QString{"ftrtbk"}.contains(face) ? QColor{255, 0, 0} : QColor{17, 34, 51}));
  }
  search->setText("partial");
  CHECK(list->currentRow() == 1);
  CHECK_FALSE(apply->isEnabled());
  search->setText("no such sky");
  CHECK_FALSE(apply->isEnabled());
  search->setText("DAWN");
  REQUIRE(apply->isEnabled());
  const auto bytes = [&] { return map.vmfScene()->serialize(map.worldNode()); };
  CHECK(bytes() == worldMap());
  SECTION("one undoable edit")
  {
    apply->click();
    auto expected = worldMap();
    expected.replace(expected.find("original"), 8, "custom/Dawn");
    CHECK(bytes() == expected);
    CHECK(point->selected());
    map.undoCommand();
    CHECK(bytes() == worldMap());
    map.redoCommand();
    CHECK(bytes() == expected);
    REQUIRE(map.saveAs(env.dir() / "saved.vmf").is_success());
    auto other = MapDocumentFixture{};
    auto& reopened = other.load(env.dir() / "saved.vmf", config).map();
    CHECK(reopened.vmfScene()->serialize(reopened.worldNode()) == expected);
  }
  SECTION("stale sky")
  {
    REQUIRE(setSourceWorldField(document, "skyname", "different"));
    apply->click();
    CHECK(map.worldNode().entity().hasProperty("skyname", "different"));
  }
  SECTION("a change of mounts closes the picker")
  {
    document.gameFileSystemWillChangeNotifier();
    CHECK_FALSE((picker && picker->isVisible()));
    CHECK(bytes() == worldMap());
  }
  SECTION("cancel")
  {
    picker->reject();
    CHECK(bytes() == worldMap());
  }
  SECTION("read-only previews allow browsing but never editing")
  {
    config.readOnlyVmfPreview = true;
    auto readOnlyFixture = MapDocumentFixture{};
    auto& readOnly = readOnlyFixture.load(env.dir() / "map.vmf", config);
    auto previewEditor = SourceWorldEditor{readOnly};
    CHECK_FALSE(setSourceWorldField(readOnly, "skyname", "custom/Dawn"));
    browseSourceSkyboxes(readOnly, &previewEditor);
    auto* gallery = previewEditor.findChild<QListWidget*>("skyboxGallery");
    auto* use = previewEditor.findChild<QPushButton*>("skyboxApply");
    REQUIRE(gallery);
    REQUIRE(use);
    REQUIRE(QTest::qWaitFor([&] { return gallery->count() == 2; }));
    CHECK_FALSE(use->isEnabled());
    CHECK(readOnly.map().vmfScene()->serialize(readOnly.map().worldNode()) == worldMap());
  }
}

TEST_CASE(
  "Source world settings edit and remove independent scalars through native history")
{
  auto env = fs::TestEnvironment{};
  env.createFile("map.vmf", worldMap());
  const auto config = mdl::MapFixtureConfig{.mapFormat = mdl::MapFormat::SourceVMF};
  auto fixture = MapDocumentFixture{};
  auto& document = fixture.load(env.dir() / "map.vmf", config);
  auto& map = document.map();
  auto editor = SourceWorldEditor{document};
  auto* field = editor.findChild<QComboBox*>("sourceWorldField");
  auto* value = editor.findChild<QLineEdit*>("sourceWorldValue");
  auto* toggle = editor.findChild<QComboBox*>("sourceWorldStartDark");
  auto* apply = editor.findChild<QPushButton*>("sourceWorldApply");
  auto* remove = editor.findChild<QPushButton*>("sourceWorldRemove");
  REQUIRE(field);
  REQUIRE(value);
  REQUIRE(toggle);
  REQUIRE(apply);
  REQUIRE(remove);
  const auto count = map.modificationCount();
  apply->click();
  CHECK(map.modificationCount() == count);
  CHECK_FALSE(setSourceWorldField(document, "classname", "other"));
  SECTION("missing libraries leave manual sky entry available")
  {
    browseSourceSkyboxes(document, &editor);
    auto* message = editor.findChild<QLabel*>("skyboxStatus");
    auto* use = editor.findChild<QPushButton*>("skyboxApply");
    REQUIRE(message);
    REQUIRE(use);
    REQUIRE(QTest::qWaitFor([&] { return message->text().contains("No skyboxes"); }));
    CHECK_FALSE(use->isEnabled());
    CHECK(map.modificationCount() == count);
  }
  CHECK_FALSE(setSourceWorldField(document, "startdark", "2"));
  CHECK_FALSE(setSourceWorldField(document, "skyname", "not\na\nname"));
  map.startTransaction("drag", mdl::TransactionScope::LongRunning);
  CHECK_FALSE(setSourceWorldField(document, "skyname", "different"));
  map.cancelTransaction();
  auto index = 1;
  for (const auto* key : {"chaptertitle", "startdark", "detailmaterial", "detailvbsp"})
  {
    CAPTURE(key);
    field->setCurrentIndex(index++);
    value->setText("Custom value");
    toggle->setCurrentIndex(2);
    apply->click();
    CHECK(map.worldNode().entity().hasProperty(
      key, field->currentIndex() == 2 ? "1" : "Custom value"));
    remove->click();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == worldMap());
    map.undoCommand();
    CHECK(map.worldNode().entity().hasProperty(key));
    map.undoCommand();
    CHECK(map.vmfScene()->serialize(map.worldNode()) == worldMap());
  }
}
} // namespace tb::ui

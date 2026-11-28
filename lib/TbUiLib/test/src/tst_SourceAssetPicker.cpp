/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDoubleSpinBox>
#include <QIcon>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QScopeGuard>
#include <QSettings>
#include <QStandardPaths>
#include <QTest>
#include <QWidget>

#include "../../../TbMdlLib/test/src/SourceModelFixture.h"
#include "base/PreferenceManager.h"
#include "fs/FileSystem.h"
#include "fs/PathInfo.h"
#include "fs/TestEnvironment.h"
#include "gl/GlManager.h"
#include "gl/Material.h"
#include "gl/MaterialManager.h"
#include "mdl/EntityDefinitionManager.h"
#include "mdl/EntityModel.h"
#include "mdl/EntityModelManager.h"
#include "mdl/EntityNode.h"
#include "mdl/GameConfigFixture.h"
#include "mdl/GameFileSystem.h"
#include "mdl/LayerNode.h"
#include "mdl/LoadTexture.h"
#include "mdl/Map.h"
#include "mdl/Map_Selection.h"
#include "mdl/SourceContent.h"
#include "mdl/Transaction.h"
#include "mdl/VmfScene.h"
#include "mdl/WorldNode.h"
#include "prefs/Preferences.h"
#include "ui/AppControllerFixture.h"
#include "ui/MapDocument.h"
#include "ui/MapView.h"
#include "ui/MapView3D.h"
#include "ui/MapWindow.h"
#include "ui/MaterialBrowserView.h"
#include "ui/MaterialCollectionEditor.h"
#include "ui/QPathUtils.h"
#include "ui/SourceAssetPicker.h"
#include "ui/SourceMaterialBrowser.h"
#include "ui/SourceModelPreview.h"
#include "ui/SourcePropBrowser.h"
#include "ui/WidgetShowObserver.h"

#include <algorithm>
#include <bit>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <string>

#ifdef __GLIBC__
#include <malloc.h>
#endif

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

namespace tb::ui
{
namespace
{
std::string pixel(
  const unsigned char red, const unsigned char green = 0, const unsigned char blue = 0)
{
  constexpr auto side = size_t{64};
  auto bytes = std::string(80 + side * side * 4, '\0');
  const auto put = [&](size_t offset, uint32_t value, size_t count = 4) {
    for (size_t i = 0; i < count; ++i)
    {
      bytes[offset + i] = char(value >> (8 * i));
    }
  };
  put(0, 0x00465456);
  put(4, 7);
  put(8, 2);
  put(12, 80);
  put(16, uint32_t(side), 2);
  put(18, uint32_t(side), 2);
  put(20, 0x2000);
  put(24, 1, 2);
  put(52, 0);
  put(56, 1, 1);
  put(63, 1, 2);
  for (auto offset = size_t{80}; offset < bytes.size(); offset += 4)
  {
    bytes[offset] = std::bit_cast<char>(red);
    bytes[offset + 1] = std::bit_cast<char>(green);
    bytes[offset + 2] = std::bit_cast<char>(blue);
    bytes[offset + 3] = std::bit_cast<char>(uint8_t{255});
  }
  return bytes;
}
void installation(
  fs::TestEnvironment& env, const std::string& directory, unsigned char red)
{
  env.createDirectory(
    std::filesystem::path{directory}.parent_path() / "shared/materials");
  env.createDirectory(directory + "/materials/brick");
  env.createDirectory(directory + "/models/props");
  env.createFile(
    directory + "/gameinfo.txt",
    "GameInfo { FileSystem { SearchPaths { Game |gameinfo_path|. Game "
    "|gameinfo_path|../shared } } }");
  env.createFile(
    directory + "/materials/brick/shared.vmt", "Patch { include materials/base.vmt }");
  env.createFile(
    directory + "/materials/base.vmt", "UnlitGeneric { $basetexture brick/pixel }");
  env.createFile(directory + "/materials/brick/pixel.vtf", pixel(red));
  env.createFile(
    directory + "/materials/brick/unsupported.vmt",
    "UnimplementedTF2Shader { $basetexture brick/pixel }");
  auto prop = mdl::test::SyntheticProp{};
  // Same virtual MDL path, different VVD companion geometry per installation.
  const auto width = red < 100 ? 2.0f : 6.0f;
  for (size_t i = 2; i < 4; ++i)
  {
    mdl::test::put(prop.vvd, 64 + i * 48 + 16, std::bit_cast<uint32_t>(width));
  }
  env.createFile(directory + "/models/props/valid.mdl", prop.mdl);
  env.createFile(directory + "/models/props/valid.vvd", prop.vvd);
  env.createFile(directory + "/models/props/valid.dx90.vtx", prop.vtx);
  env.createDirectory(directory + "/materials/models/test");
  env.createFile(
    directory + "/materials/models/test/metal.vmt",
    "VertexLitGeneric { $basetexture brick/pixel }");
  auto unsupported = std::string(408, '\0');
  unsupported.replace(0, 4, "IDST");
  unsupported[4] = 99; // Deliberately unsupported studio version, not a Valve asset.
  env.createFile(directory + "/models/props/shared.mdl", unsupported);
}
mdl::GameInfo gameInfo(const std::filesystem::path& directory, const std::string& label)
{
  auto info = mdl::QuakeGameInfo;
  info.gameConfig.name = label;
  info.gameConfig.fileSystemConfig.searchPath.clear();
  info.gameConfig.fileSystemConfig.packageFormat = {{".vpk"}, "vpk"};
  info.gameConfig.materialConfig.root = "materials";
  info.gameConfig.materialConfig.extensions = {".vmt"};
  info.gameConfig.materialConfig.palette.clear();
  info.gameConfig.materialConfig.shaderSearchPath.clear();
  info.gameConfig.entityConfig.defFilePaths.clear();
  info.gamePathPreference = Preference<std::filesystem::path>{
    std::filesystem::path{"Tests/A562"} / label / directory.filename(), directory};
  return info;
}
template <typename T>
T* child(QWidget& widget, const char* name)
{
  auto* result = widget.findChild<T*>(name);
  REQUIRE(result);
  return result;
}
unsigned char textureRed(const fs::FileSystem& fs)
{
  auto loaded = mdl::loadTexture("materials/brick/shared.vmt", "shared", fs);
  REQUIRE(loaded.is_success());
  auto texture = std::move(loaded) | kdl::value();
  REQUIRE_FALSE(texture.buffersIfLoaded().empty());
  return texture.buffersIfLoaded()[0].data()[0];
}
} // namespace

TEST_CASE("Source game logos use local Steam artwork and refresh earlier missing icons")
{
  auto env = fs::TestEnvironment{};
  env.createDirectory("icons/sourcebroom-test/32x32/apps");
  env.createFile(
    "icons/sourcebroom-test/index.theme",
    "[Icon Theme]\nName=SourceBroom test\nDirectories=32x32/apps\n"
    "[32x32/apps]\nSize=32\nType=Fixed\nContext=Applications\n");
  auto image = QImage{32, 32, QImage::Format_ARGB32};
  image.fill(Qt::green);
  REQUIRE(image.save(pathAsQString(
    env.dir() / "icons/sourcebroom-test/32x32/apps/steam_icon_362890.png")));
  const auto oldPaths = QIcon::themeSearchPaths();
  const auto oldTheme = QIcon::themeName();
  auto restore = qScopeGuard([&] {
    QIcon::setThemeSearchPaths(oldPaths);
    QIcon::setThemeName(oldTheme);
  });
  QIcon::setThemeSearchPaths({pathAsQString(env.dir() / "icons")});
  QIcon::setThemeName("sourcebroom-test");
  const auto bms = sourceAssetGameIcon(env.dir() / "bms");
  REQUIRE_FALSE(bms.isNull());
  CHECK(bms.pixmap(32, 32).toImage().pixelColor(16, 16) == Qt::green);
  CHECK(sourceAssetGameName(env.dir() / "bms") == "Black Mesa");
  CHECK(sourceAssetGameName(env.dir() / "portal2") == "Portal 2");
  CHECK(sourceAssetGameName(env.dir() / "left4dead2") == "Left 4 Dead 2");
  const auto custom = env.dir() / "owned-unregistered-game";
  CHECK(sourceAssetGameIcon(custom).isNull());
  env.createDirectory("owned-unregistered-game/resource");
  REQUIRE(image.save(pathAsQString(custom / "resource/game.png")));
  CHECK_FALSE(sourceAssetGameIcon(custom).isNull());
}

TEST_CASE("SourceAssetPicker game defaults")
{
  const auto profile =
    GENERATE(std::string{"Counter-Strike: Source"}, std::string{"Momentum Mod"});
  auto env = fs::TestEnvironment{};
  installation(env, "document", 31);
  installation(env, "external", 219);
  installation(env, "empty-steam/steamapps/common/fake/tf", 219);
  env.createFile(
    "empty-steam/steamapps/appmanifest_1.acf", "AppState { installdir fake }");
  env.createFile("map.vmf", "world { id 1 classname worldspawn }\n");
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto info = gameInfo(env.dir() / "document", profile);
  auto document = MapDocument::loadDocument(
                    app.environmentConfig(),
                    info,
                    mdl::MapFormat::SourceVMF,
                    vm::bbox3d{8192},
                    env.dir() / "map.vmf",
                    app.taskManager(),
                    app.glManager().resourceManager())
                  | kdl::value();
  auto picker = SourceAssetPicker{*document, true, nullptr, {env.dir() / "empty-steam"}};
  REQUIRE(
    QTest::qWaitFor(
      [&] { return child<QComboBox>(picker, "sourceAssetGame")->count() == 2; }, 5000));
  CHECK(child<QComboBox>(picker, "sourceAssetGame")->itemText(1) == "Team Fortress 2");
  CHECK(
    sourceAssetDirectoryIdentity(pathFromQString(
      child<QComboBox>(picker, "sourceAssetGame")
        ->itemData(1, Qt::ToolTipRole)
        .toString()))
    == sourceAssetDirectoryIdentity(env.dir() / "empty-steam/steamapps/common/fake/tf"));
  CHECK(picker.documentContext());
  CHECK(&picker.materialManager() == &document->map().materialManager());
  CHECK(&picker.modelManager() == &document->map().entityModelManager());
  CHECK(
    child<QComboBox>(picker, "sourceAssetGame")
      ->currentText()
      .contains(QString::fromStdString(profile)));
  const auto original =
    document->map().vmfScene()->serialize(document->map().worldNode());
  const auto initialRows = child<QComboBox>(picker, "sourceAssetGame")->count();
  env.createDirectory("missing-info");
  for (const auto& invalid : {env.dir() / "nonexistent", env.dir() / "missing-info"})
  {
    CHECK_FALSE(picker.addGameDirectory(invalid));
    CHECK(picker.documentContext());
    CHECK(child<QComboBox>(picker, "sourceAssetGame")->count() == initialRows);
  }
  REQUIRE(picker.addGameDirectory(env.dir() / "external"));
  REQUIRE(QTest::qWaitFor([&] { return picker.available(); }, 5000));
  CHECK_FALSE(picker.documentContext());
  CHECK(&picker.materialManager() != &document->map().materialManager());
  REQUIRE(picker.addGameDirectory(env.dir() / "external/../external"));
  CHECK(child<QComboBox>(picker, "sourceAssetGame")->count() == initialRows + 1);
  env.createDirectory("malformed");
  env.createFile("malformed/gameinfo.txt", "GameInfo {");
  REQUIRE(picker.addGameDirectory(env.dir() / "malformed"));
  REQUIRE(
    QTest::qWaitFor(
      [&] {
        return child<QLabel>(picker, "sourceAssetContextStatus")
          ->text()
          .contains("unavailable");
      },
      5000));
  CHECK_FALSE(picker.available());
  CHECK(document->map().vmfScene()->serialize(document->map().worldNode()) == original);
  picker.reset();
  CHECK(picker.documentContext());
  CHECK(child<QComboBox>(picker, "sourceAssetGame")->currentIndex() == 0);
}

TEST_CASE(
  "Material Browser settings leave out games a library mounts and remember it",
  "[MaterialLibraries]")
{
  auto env = fs::TestEnvironment{};
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  installation(env, "cstrike", 31);
  // A mount of an app no Steam library has uses its placeholder: here a folder of
  // this fixture, so that the test does not depend on the games installed.
  env.createFile(
    "cstrike/gameinfo.txt",
    "GameInfo { mount { 999999999 { fallback extra } } FileSystem { SearchPaths { Game "
    "|gameinfo_path|. } } }");
  env.createDirectory("extra/materials/brick");
  env.createFile(
    "extra/materials/brick/mounted.vmt", "UnlitGeneric { $basetexture brick/pixel }");
  env.createFile("mounts.vmf", "world { id 1 classname worldspawn }\n");
  const auto info = gameInfo(env.dir() / "cstrike", "Mount settings");
  const auto forget =
    qScopeGuard([&] { MapDocument::storeSourceDisabledMounts(info, {}); });
  MapDocument::storeSourceDisabledMounts(info, {});
  const auto load = [&] {
    return MapDocument::loadDocument(
             app.environmentConfig(),
             info,
             mdl::MapFormat::SourceVMF,
             vm::bbox3d{8192},
             env.dir() / "mounts.vmf",
             app.taskManager(),
             app.glManager().resourceManager())
           | kdl::value();
  };
  const auto mounted = [](const mdl::Map& map) {
    return map.gameFileSystem().pathInfo("materials/brick/mounted.vmt")
           == fs::PathInfo::File;
  };
  {
    auto document = load();
    auto& map = document->map();
    const auto original = map.vmfScene()->serialize(map.worldNode());
    REQUIRE(mounted(map));
    CHECK(map.sourceDisabledMounts().empty());
    CHECK(map.materialManager().material("brick/mounted"));

    auto editor = MaterialCollectionEditor{*document};
    auto* mounts = editor.findChild<QListWidget*>("sourceMaterialMountedGames");
    auto* apply = editor.findChild<QPushButton*>("sourceMaterialApplyLibraries");
    REQUIRE(mounts);
    REQUIRE(apply);
    REQUIRE(mounts->count() == 1);
    CHECK(mounts->item(0)->text().contains("999999999"));
    CHECK(mounts->item(0)->text().contains("not installed"));
    CHECK(mounts->item(0)->checkState() == Qt::Checked);
    CHECK_FALSE(mounts->parentWidget()->isHidden());

    mounts->item(0)->setCheckState(Qt::Unchecked);
    apply->click();
    CHECK_FALSE(mounted(map));
    CHECK(map.sourceDisabledMounts() == std::vector<std::string>{"999999999"});
    CHECK_FALSE(map.materialManager().material("brick/mounted"));
    CHECK(map.materialManager().material("brick/shared")); // The game's own stays.
    CHECK(
      MapDocument::storedSourceDisabledMounts(info)
      == std::vector<std::string>{"999999999"});
    REQUIRE(mounts->count() == 1);
    CHECK(mounts->item(0)->checkState() == Qt::Unchecked);
    // Editor content only: the map is not touched.
    CHECK(map.modificationCount() == 0);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);

    // Without explicit libraries the game's own content is rebuilt in place.
    REQUIRE(map.setSourceContent(std::nullopt, {}).is_success());
    CHECK(mounted(map));
    REQUIRE(map.setSourceDisabledMounts({"999999999", "999999999"}).is_success());
    CHECK_FALSE(mounted(map));
    CHECK(map.sourceDisabledMounts().size() == 1);
    CHECK(map.setSourceDisabledMounts({"tf"}).is_error());
    CHECK_FALSE(mounted(map));
  }
  {
    // The next map of this game opens without the game that was left out.
    auto document = load();
    auto& map = document->map();
    CHECK_FALSE(mounted(map));
    CHECK(map.sourceDisabledMounts() == std::vector<std::string>{"999999999"});
    auto editor = MaterialCollectionEditor{*document};
    auto* mounts = editor.findChild<QListWidget*>("sourceMaterialMountedGames");
    REQUIRE(mounts);
    REQUIRE(mounts->count() == 1);
    CHECK(mounts->item(0)->checkState() == Qt::Unchecked);
    // A map reloaded from disk keeps the choice of its session.
    const auto reloaded = map.reload();
    REQUIRE(reloaded.is_success());
    CHECK_FALSE(mounted(*reloaded.value()));
  }
  {
    // A game without a mount block shows no such list.
    env.createFile(
      "cstrike/gameinfo.txt",
      "GameInfo { FileSystem { SearchPaths { Game |gameinfo_path|. } } }");
    auto document = load();
    auto editor = MaterialCollectionEditor{*document};
    auto* mounts = editor.findChild<QListWidget*>("sourceMaterialMountedGames");
    REQUIRE(mounts);
    CHECK(mounts->count() == 0);
    CHECK(mounts->parentWidget()->isHidden());
  }
}

TEST_CASE(
  "Applying game libraries redraws the map with the new library's materials",
  "[MaterialLibraries]")
{
  // The 3D view crashed on its next frame after Apply: its renderers still held the
  // materials of the content that had just been unmounted.
#ifdef __GLIBC__
  // Freed memory is overwritten, so that drawing with a dropped material fails here
  // instead of working by luck on memory nobody has reused yet.
  mallopt(M_PERTURB, 0xa5);
#endif
  auto env = fs::TestEnvironment{};
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  installation(env, "cstrike", 31);
  installation(env, "tf", 219);
  // Catalogues of different sizes: equal ones are rebuilt at the same addresses,
  // where a pointer to a dropped material finds its successor.
  for (auto i = 0; i < 48; ++i)
  {
    env.createFile(
      "tf/materials/brick/a" + std::to_string(i) + ".vmt",
      "UnlitGeneric { $basetexture brick/pixel }");
  }
  auto vmf = std::string{"world\n{\n\t\"id\" \"1\"\n\t\"classname\" \"worldspawn\"\n"}
             + "\tsolid\n\t{\n\t\t\"id\" \"2\"\n";
  auto sideId = 0;
  for (const auto* plane :
       {"(0 64 64) (64 64 64) (64 0 64)",
        "(0 0 0) (64 0 0) (64 64 0)",
        "(0 64 64) (0 0 64) (0 0 0)",
        "(64 64 0) (64 0 0) (64 0 64)",
        "(64 64 64) (0 64 64) (0 64 0)",
        "(64 0 0) (0 0 0) (0 0 64)"})
  {
    ++sideId;
    const auto horizontal = sideId <= 2;
    vmf += "\t\tside\n\t\t{\n\t\t\t\"id\" \"" + std::to_string(sideId)
           + "\"\n\t\t\t\"plane\" \"" + plane
           + "\"\n\t\t\t\"material\" \"BRICK/SHARED\"\n\t\t\t\"uaxis\" \""
           + (sideId == 3 || sideId == 4 ? "[0 1 0 0] 0.25" : "[1 0 0 0] 0.25")
           + "\"\n\t\t\t\"vaxis\" \""
           + (horizontal ? "[0 -1 0 0] 0.25" : "[0 0 -1 0] 0.25")
           + "\"\n\t\t\t\"rotation\" \"0\"\n\t\t\t\"lightmapscale\" \"16\"\n"
           + "\t\t\t\"smoothing_groups\" \"0\"\n\t\t}\n";
  }
  vmf += "\t}\n}\n";
  env.createFile("redraw.vmf", vmf);
  // Map keeps a reference to its GameInfo, so it must outlive the document.
  const auto info = gameInfo(env.dir() / "cstrike", "Library redraw");
  auto loaded = MapDocument::loadDocument(
    app.environmentConfig(),
    info,
    mdl::MapFormat::SourceVMF,
    vm::bbox3d{8192},
    env.dir() / "redraw.vmf",
    app.taskManager(),
    app.glManager().resourceManager());
  REQUIRE(loaded.is_success());
  auto owned = std::move(loaded) | kdl::value();
  auto& map = owned->map();
  REQUIRE(map.worldNode().defaultLayer()->childCount() == 1);
  auto window = MapWindow{app, std::move(owned)};
  window.setAttribute(Qt::WA_DeleteOnClose, false);
  window.setAttribute(Qt::WA_DontShowOnScreen);
  window.resize(900, 700);
  window.show();
  const auto hide = qScopeGuard([&] { window.hide(); });
  MapView3D* view = nullptr;
  for (auto* candidate : window.findChildren<MapView3D*>())
  {
    if (candidate->isVisible())
    {
      view = candidate;
      break;
    }
  }
  REQUIRE(view);
  if (!QTest::qWaitFor([&] { return view->isValid(); }, 5000))
  {
    SKIP("No OpenGL context on this platform");
  }
  static_cast<MapView*>(view)->moveCameraToPosition(
    {32, -128, 224}, false, vm::vec3f{0, 1, -1});
  // The fixture textures are pure red, dark in one library and bright in the other.
  // Count the pixels of each; the axis lines are red too, but only a few pixels wide.
  struct Reds
  {
    size_t dark = 0;
    size_t bright = 0;
  };
  const auto reds = [&] {
    view->update();
    const auto image = view->grabFramebuffer();
    auto result = Reds{};
    for (auto y = 0; y < image.height(); ++y)
    {
      for (auto x = 0; x < image.width(); ++x)
      {
        const auto color = image.pixelColor(x, y);
        if (color.green() < color.red() / 3 && color.blue() < color.red() / 3)
        {
          result.dark += color.red() > 12 && color.red() < 100;
          result.bright += color.red() > 150;
        }
      }
    }
    return result;
  };
  constexpr auto Covered = size_t{6000};
  // Textures are loaded on demand, so the first frames show a placeholder.
  REQUIRE(QTest::qWaitFor([&] { return reds().dark > Covered; }, 10000));
  CHECK(reds().bright < Covered);

  REQUIRE(map.setSourceMaterialLibraries({env.dir() / "tf"}).is_success());
  {
    // The very next frame: the new texture is not loaded yet, and nothing of the
    // unmounted library may be drawn any more.
    const auto next = reds();
    INFO("dark " << next.dark << " bright " << next.bright);
    CHECK(next.dark < Covered);
  }
  REQUIRE(QTest::qWaitFor([&] { return reds().bright > Covered; }, 10000));
  CHECK(reds().dark < Covered);

  // And back, with both mounted: the first library wins.
  REQUIRE(map.setSourceMaterialLibraries({env.dir() / "cstrike", env.dir() / "tf"})
            .is_success());
  REQUIRE(QTest::qWaitFor([&] { return reds().dark > Covered; }, 10000));
  CHECK(reds().bright < Covered);
  if (const auto* frames = std::getenv("SOURCEBROOM_ASSET_FRAME_DIR"))
  {
    view->grabFramebuffer().save(QString{frames} + "/library-redraw.png");
  }
}

TEST_CASE(
  "Material browser shows both textures of a blend material", "[MaterialLibraries]")
{
  // A WorldVertexTransition material's tile fades from its first texture on the left
  // into its second on the right, instead of showing the first alone.
  auto env = fs::TestEnvironment{};
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  env.createDirectory("blendgame/materials/terrain");
  env.createFile(
    "blendgame/gameinfo.txt",
    "GameInfo { FileSystem { SearchPaths { Game |gameinfo_path|. } } }");
  env.createFile("blendgame/materials/terrain/red.vtf", pixel(255, 0, 0));
  env.createFile("blendgame/materials/terrain/blue.vtf", pixel(0, 0, 255));
  env.createFile(
    "blendgame/materials/terrain/blend.vmt",
    "WorldVertexTransition { $basetexture terrain/red $basetexture2 terrain/blue }");
  env.createFile(
    "blendgame/materials/terrain/plain.vmt",
    "LightmappedGeneric { $basetexture terrain/red }");
  env.createFile("blend.vmf", "world { id 1 classname worldspawn }\n");
  const auto info = gameInfo(env.dir() / "blendgame", "Blend preview");
  auto document = MapDocument::loadDocument(
                    app.environmentConfig(),
                    info,
                    mdl::MapFormat::SourceVMF,
                    vm::bbox3d{8192},
                    env.dir() / "blend.vmf",
                    app.taskManager(),
                    app.glManager().resourceManager())
                  | kdl::value();
  auto& map = document->map();
  REQUIRE(map.materialManager().material("terrain/blend"));
  auto view = MaterialBrowserView{app, nullptr, *document};
  view.setMaterialManager(&map.materialManager());
  view.setAttribute(Qt::WA_DontShowOnScreen);
  view.resize(400, 300);
  view.show();
  const auto hide = qScopeGuard([&] { view.hide(); });
  if (!QTest::qWaitFor(
        [&] { return view.isValid() && !view.grabFramebuffer().isNull(); }, 5000))
  {
    SKIP("No OpenGL context on this platform");
  }
  struct Colours
  {
    size_t red = 0;
    size_t blue = 0;
    size_t mixed = 0;
  };
  const auto colours = [&](const std::string& filter) {
    view.setFilterText(filter);
    auto result = Colours{};
    // Textures load on demand once their tile is drawn.
    QTest::qWaitFor(
      [&] {
        view.update();
        const auto image = view.grabFramebuffer();
        result = {};
        for (auto y = 0; y < image.height(); ++y)
        {
          for (auto x = 0; x < image.width(); ++x)
          {
            const auto c = image.pixelColor(x, y);
            if (c.green() > 40)
            {
              continue;
            }
            result.red += c.red() > 180 && c.blue() < 60;
            result.blue += c.blue() > 180 && c.red() < 60;
            result.mixed += c.red() > 70 && c.blue() > 70;
          }
        }
        return result.red > 200;
      },
      10000);
    return result;
  };
  const auto blend = colours("terrain/blend");
  CHECK(blend.red > 200);
  CHECK(blend.blue > 200);
  CHECK(blend.mixed > 100);
  // An ordinary material is drawn as before.
  const auto plain = colours("terrain/plain");
  CHECK(plain.red > 200);
  CHECK(plain.blue == 0);
  CHECK(plain.mixed == 0);
}

TEST_CASE(
  "Material Browser settings choose game libraries without changing native data",
  "[MaterialLibraries]")
{
  auto env = fs::TestEnvironment{};
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  installation(env, "cstrike", 31);
  installation(env, "tf", 219);
  env.createFile("library.vmf", "world { id 1 classname worldspawn }\n");
  // Map keeps a reference to its GameInfo, so it must outlive the document.
  const auto info = gameInfo(env.dir() / "cstrike", "Library settings");
  auto document = MapDocument::loadDocument(
                    app.environmentConfig(),
                    info,
                    mdl::MapFormat::SourceVMF,
                    vm::bbox3d{8192},
                    env.dir() / "library.vmf",
                    app.taskManager(),
                    app.glManager().resourceManager())
                  | kdl::value();
  auto& map = document->map();
  const auto original = map.vmfScene()->serialize(map.worldNode());
  const auto profile = map.gameInfo().gameConfig.name;
  const auto path = map.gamePath();
  const auto identity = pathAsQString(sourceAssetDirectoryIdentity(path));
  const auto key =
    QString{"SourceMaterialLibraries/"}
    + QCryptographicHash::hash(identity.toUtf8(), QCryptographicHash::Sha256).toHex();
  struct RestoreSetting
  {
    QString key;
    QVariant value;
    bool existed;
    ~RestoreSetting()
    {
      if (existed)
        QSettings{}.setValue(key, value);
      else
        QSettings{}.remove(key);
    }
  } restore{key, QSettings{}.value(key), QSettings{}.contains(key)};
  QSettings{}.remove(key);
  auto editor = MaterialCollectionEditor{*document};
  REQUIRE(editor.addSourceLibrary(env.dir() / "tf"));
  CHECK_FALSE(editor.addSourceLibrary(env.dir() / "missing"));
  auto* list = editor.findChild<QListWidget*>("sourceMaterialGameLibraries");
  auto* apply = editor.findChild<QPushButton*>("sourceMaterialApplyLibraries");
  REQUIRE(list);
  REQUIRE(apply);
  const auto choose = [&](const std::vector<std::filesystem::path>& directories) {
    for (auto i = 0; i < list->count(); ++i)
    {
      const auto directory = sourceAssetDirectoryIdentity(
        pathFromQString(list->item(i)->data(Qt::UserRole).toString()));
      const auto enabled = std::ranges::any_of(directories, [&](const auto& input) {
        return directory == sourceAssetDirectoryIdentity(input);
      });
      list->item(i)->setCheckState(enabled ? Qt::Checked : Qt::Unchecked);
    }
    apply->click();
  };
  choose({env.dir() / "cstrike", env.dir() / "tf"});
  CHECK(textureRed(map.gameFileSystem()) == 31); // first checked library wins
  CHECK(map.sourceMaterialLibraries().size() == 2);
  choose({env.dir() / "tf"});
  CHECK(textureRed(map.gameFileSystem()) == 219);
  CHECK(map.sourceMaterialLibraries().size() == 1);
  PreferenceManager::instance().preferenceDidChangeNotifier(Preferences::UvLock.path);
  CHECK(textureRed(map.gameFileSystem()) == 219);
  choose({});
  CHECK(map.sourceMaterialLibraries().empty());
  CHECK(
    map.gameFileSystem().pathInfo("materials/brick/shared.vmt") == fs::PathInfo::Unknown);
  choose({env.dir() / "cstrike"});
  CHECK(textureRed(map.gameFileSystem()) == 31);
  const auto active = map.sourceMaterialLibraries();
  {
    auto transaction = mdl::Transaction{map, "Library transaction guard"};
    CHECK(map.setSourceMaterialLibraries({env.dir() / "tf"}).is_error());
    CHECK(map.sourceMaterialLibraries() == active);
    transaction.cancel();
  }
  CHECK(map.setSourceMaterialLibraries({env.dir() / "missing"}).is_error());
  env.createFile("bad/gameinfo.txt", "GameInfo {");
  CHECK(map.setSourceMaterialLibraries({env.dir() / "bad"}).is_error());
  CHECK(map.sourceMaterialLibraries() == active);
  CHECK(textureRed(map.gameFileSystem()) == 31);
  CHECK(map.gamePath() == path);
  CHECK(map.gameInfo().gameConfig.name == profile);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  CHECK(map.modificationCount() == 0);
  CHECK_FALSE(map.canUndoCommand());
  CHECK_FALSE(map.canRedoCommand());
}

TEST_CASE("Installed Source game icons opt-in", "[.SourceGameIcons]")
{
  const auto* directory = std::getenv("SOURCEBROOM_ICON_GAME");
  REQUIRE(directory);
  // Explicit read-only installed-icon opt-in also permits looking up the user's
  // local Steam shortcut artwork. Ordinary synthetic tests keep isolated paths.
  const auto testMode = QStandardPaths::isTestModeEnabled();
  const auto restoreMode =
    qScopeGuard([&] { QStandardPaths::setTestModeEnabled(testMode); });
  QStandardPaths::setTestModeEnabled(false);
  const auto paths = QCoreApplication::libraryPaths();
  const auto restore = qScopeGuard([&] { QCoreApplication::setLibraryPaths(paths); });
  const auto plugins = qEnvironmentVariable("SOURCEBROOM_ICON_PLUGIN_ROOT");
  if (!plugins.isEmpty())
  {
    // Packaging control: exclude the developer Qt installation's image plugins.
    QCoreApplication::setLibraryPaths({plugins});
  }
  const auto icon = sourceAssetGameIcon(std::filesystem::path{directory});
  CHECK_FALSE(icon.isNull());
  CHECK_FALSE(icon.pixmap(32, 32).isNull());
}

TEST_CASE(
  "Source content library explicitly remounts only this document", "[MappingUsability]")
{
  auto env = fs::TestEnvironment{};
  installation(env, "cstrike", 31);
  installation(env, "tf", 219);
  env.createDirectory("empty-steam/steamapps");
  env.createFile("map.vmf", "world { id 1 classname worldspawn }\n");
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  const auto info = gameInfo(env.dir() / "cstrike", "Content remount"); // see above
  auto document = MapDocument::loadDocument(
                    app.environmentConfig(),
                    info,
                    mdl::MapFormat::SourceVMF,
                    vm::bbox3d{8192},
                    env.dir() / "map.vmf",
                    app.taskManager(),
                    app.glManager().resourceManager())
                  | kdl::value();
  auto& map = document->map();
  const auto original = map.vmfScene()->serialize(map.worldNode());
  const auto modifications = map.modificationCount();
  const auto originalProfile = map.gameInfo().gameConfig.name;
  auto picker = SourceAssetPicker{*document, true, nullptr, {env.dir() / "empty-steam"}};
  REQUIRE(picker.addGameDirectory(env.dir() / "tf"));
  REQUIRE(QTest::qWaitFor([&] { return picker.available(); }, 5000));
  CHECK_FALSE(picker.documentContext());
  CHECK(textureRed(map.gameFileSystem()) == 31);
  auto noQuestions = 0;
  {
    auto observer = WidgetShowObserver<QMessageBox>{[&](auto& question) {
      ++noQuestions;
      CHECK(question.isVisible());
      auto* button = question.button(QMessageBox::No);
      CHECK(button);
      if (button)
      {
        button->click();
      }
      else
      {
        question.reject();
      }
    }};
    child<QPushButton>(picker, "sourceAssetUseForMap")->click();
  }
  CHECK(noQuestions == 1);
  CHECK(
    sourceAssetDirectoryIdentity(map.gamePath())
    == sourceAssetDirectoryIdentity(env.dir() / "cstrike"));
  auto yesQuestions = 0;
  {
    auto observer = WidgetShowObserver<QMessageBox>{[&](auto& question) {
      ++yesQuestions;
      CHECK(question.isVisible());
      auto* button = question.button(QMessageBox::Yes);
      CHECK(button);
      if (button)
      {
        button->click();
      }
      else
      {
        question.reject();
      }
    }};
    child<QPushButton>(picker, "sourceAssetUseForMap")->click();
  }
  CHECK(yesQuestions == 1);
  REQUIRE(QTest::qWaitFor([&] { return picker.documentContext(); }, 5000));
  CHECK(
    sourceAssetDirectoryIdentity(map.gamePath())
    == sourceAssetDirectoryIdentity(env.dir() / "tf"));
  CHECK(textureRed(map.gameFileSystem()) == 219);
  CHECK(textureRed(picker.fileSystem()) == 219);
  // An unrelated preference refresh must not undo this document's content choice.
  PreferenceManager::instance().preferenceDidChangeNotifier(Preferences::UvLock.path);
  CHECK(
    sourceAssetDirectoryIdentity(map.gamePath())
    == sourceAssetDirectoryIdentity(env.dir() / "tf"));
  CHECK(textureRed(map.gameFileSystem()) == 219);
  // Deliberate profile game-path changes still replace the session choice.
  const auto configuredRoot = pref(map.gameInfo().gamePathPreference);
  PreferenceManager::instance().preferenceDidChangeNotifier(
    map.gameInfo().gamePathPreference.path);
  CHECK(
    sourceAssetDirectoryIdentity(map.gamePath())
    == sourceAssetDirectoryIdentity(configuredRoot));
  CHECK(picker.documentContext());
  CHECK(map.gameInfo().gameConfig.name == originalProfile);
  CHECK(map.modificationCount() == modifications);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  CHECK_FALSE(map.canUndoCommand());
}

TEST_CASE(
  "SourceAssetPicker preserves independent VMT closures precedence and borrower lifetime")
{
  auto env = fs::TestEnvironment{};
  installation(env, "cstrike", 31);
  installation(env, "tf", 219);
  env.createDirectory("shared/materials");
  env.createFile(
    "shared/materials/base.vmt",
    "UnlitGeneric { $basetexture missing/dependency_loses }");
  env.createFile(
    "shared/materials/dependency.vmt", "UnlitGeneric { $basetexture brick/pixel }");
  env.createDirectory("empty-steam/steamapps");
  env.createFile("map.vmf", "world { id 1 classname worldspawn }\n");
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto info = gameInfo(env.dir() / "cstrike", "A562 independent closures");
  auto document = MapDocument::loadDocument(
                    app.environmentConfig(),
                    info,
                    mdl::MapFormat::SourceVMF,
                    vm::bbox3d{8192},
                    env.dir() / "map.vmf",
                    app.taskManager(),
                    app.glManager().resourceManager())
                  | kdl::value();
  auto& map = document->map();
  const auto original = map.vmfScene()->serialize(map.worldNode());
  const auto count = map.modificationCount();
  const auto couldUndo = map.canUndoCommand();
  const auto compilerContractSize = map.gameInfo().gameConfig.compilationTools.size();
  const auto directory = map.gamePath();
  auto picker = std::make_unique<SourceAssetPicker>(
    *document,
    true,
    nullptr,
    std::vector<std::filesystem::path>{env.dir() / "empty-steam"});
  CHECK(
    sourceAssetDirectoryIdentity(env.dir() / "cstrike/../cstrike")
    == sourceAssetDirectoryIdentity(env.dir() / "cstrike"));
  CHECK(textureRed(picker->fileSystem()) == 31);
  REQUIRE(picker->addGameDirectory(env.dir() / "tf"));
  REQUIRE(QTest::qWaitFor([&] { return picker->available(); }, 5000));
  CHECK(textureRed(picker->fileSystem()) == 219);
  auto include = mdl::loadSourceMaterial(
    "materials/brick/shared.vmt",
    picker->fileSystem(),
    mdl::SourceMaterialMode::BaseTexturePreview);
  REQUIRE(include.is_success());
  CHECK((include | kdl::value()).baseTexture == "materials/brick/pixel.vtf");
  CHECK(picker->materialManager().material("dependency") != nullptr);
  const auto* foreign = picker->materialManager().material("brick/shared");
  REQUIRE(foreign);
  auto borrower = foreign->weakTextureResource().lock();
  REQUIRE(borrower);
  auto* enabled = child<QCheckBox>(*picker, "sourceAssetGameEnabled");
  enabled->setChecked(false);
  CHECK_FALSE(picker->available());
  auto* games = child<QComboBox>(*picker, "sourceAssetGame");
  games->setCurrentIndex(0);
  CHECK(picker->documentContext());
  games->setCurrentIndex(1);
  CHECK_FALSE(
    picker->available()); // Explicit disable is retained, never auto-substituted.
  enabled->setChecked(true);
  CHECK(picker->available());
  CHECK(textureRed(picker->fileSystem()) == 219);
  CHECK(textureRed(map.gameFileSystem()) == 31);
  CHECK(map.gamePath() == directory);
  CHECK(map.gameInfo().gameConfig.compilationTools.size() == compilerContractSize);
  CHECK(map.modificationCount() == count);
  CHECK(map.canUndoCommand() == couldUndo);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  picker.reset(); // Managers die, but a lazy texture borrower owns its FS/logger storage.
  const_cast<gl::TextureResource&>(*borrower).loadSync();
  REQUIRE(borrower->get());
  CHECK(borrower->get()->buffersIfLoaded()[0].data()[0] == 219);
}

TEST_CASE(
  "Source game browsers refuse stale external authoring and unsupported model previews")
{
  auto env = fs::TestEnvironment{};
  installation(env, "cstrike", 31);
  installation(env, "tf", 219);
  env.createFile(
    "tf/materials/brick/missing.vmt", "UnlitGeneric { $basetexture brick/not_present }");
  env.createFile(
    "map.vmf",
    "world { id 1 classname worldspawn }\n"
    "entity { id 2 classname prop_dynamic model models/props/valid.mdl "
    "origin \"16 32 48\" angles \"0 45 0\" skin 0 body 0 }\n");
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto info = gameInfo(env.dir() / "cstrike", "A562 browser guards");
  auto document = MapDocument::loadDocument(
                    app.environmentConfig(),
                    info,
                    mdl::MapFormat::SourceVMF,
                    vm::bbox3d{8192},
                    env.dir() / "map.vmf",
                    app.taskManager(),
                    app.glManager().resourceManager())
                  | kdl::value();
  auto& map = document->map();
  map.entityDefinitionManager().setDefinitions(
    {mdl::EntityDefinition{
       .name = "prop_dynamic",
       .pointEntityDefinition = mdl::PointEntityDefinition{.bounds = vm::bbox3d{8}}},
     mdl::EntityDefinition{
       .name = "prop_static",
       .pointEntityDefinition = mdl::PointEntityDefinition{.bounds = vm::bbox3d{8}}}});
  auto* selectedProp =
    dynamic_cast<mdl::EntityNode*>(map.worldNode().defaultLayer()->children().front());
  REQUIRE(selectedProp);
  mdl::selectNodes(map, {selectedProp});
  const auto original = map.vmfScene()->serialize(map.worldNode());
  const auto currentMaterial = map.currentMaterialName();
  const auto count = map.modificationCount();
  auto owner = QWidget{};
  auto materials = SourceMaterialBrowser{app, *document, &owner};
  auto* materialGames = materials.findChild<SourceAssetPicker*>();
  REQUIRE(materialGames);
  auto* use = child<QPushButton>(materials, "sourceMaterialUse");
  materials.selectMaterialName("brick/shared");
  REQUIRE(use->isEnabled());
  use->pressed();
  REQUIRE(materialGames->addGameDirectory(env.dir() / "tf"));
  use->clicked(); // Queued/directly emitted old signals cannot become new intent.
  REQUIRE(QTest::qWaitFor([&] { return materialGames->available(); }, 5000));
  materials.selectMaterialName("brick/shared");
  CHECK_FALSE(use->isEnabled());
  use->pressed();
  use->clicked();
  child<QPushButton>(materials, "sourceMaterialApply")->clicked();
  CHECK(map.currentMaterialName() == currentMaterial);
  const auto* unsupportedMaterial =
    materialGames->materialManager().material("brick/unsupported");
  REQUIRE(unsupportedMaterial);
  const_cast<gl::TextureResource&>(unsupportedMaterial->textureResource()).loadSync();
  // The editor may show a base image for an unknown shader, without weakening
  // strict material assessment or granting foreign-catalogue authoring authority.
  REQUIRE(unsupportedMaterial->texture());
  CHECK(unsupportedMaterial->texture()->buffersIfLoaded()[0].data()[0] == 219);
  CHECK(
    mdl::loadSourceMaterial(
      "materials/brick/unsupported.vmt", materialGames->fileSystem())
      .is_error());
  materials.selectMaterialName("brick/unsupported");
  CHECK_FALSE(
    child<QLabel>(materials, "sourceMaterialStatus")
      ->text()
      .contains("Preview unavailable"));
  CHECK_FALSE(use->isEnabled());
  const auto* missingMaterial =
    materialGames->materialManager().material("brick/missing");
  REQUIRE(missingMaterial);
  const_cast<gl::TextureResource&>(missingMaterial->textureResource()).loadSync();
  CHECK(
    std::holds_alternative<gl::ResourceFailed>(
      missingMaterial->textureResource().state()));
  materials.selectMaterialName("brick/missing");
  CHECK(
    child<QLabel>(materials, "sourceMaterialStatus")
      ->text()
      .contains("Preview unavailable"));
  auto placementCalls = 0;
  auto groundCalls = 0;
  auto props = SourcePropBrowser{
    app,
    *document,
    [&](const vm::bbox3d&) -> std::optional<vm::vec3d> {
      ++placementCalls;
      return vm::vec3d{64, 64, 64};
    },
    &owner,
    [&](const vm::bbox3d&) -> std::optional<SourcePropGroundPlacement> {
      ++groundCalls;
      return SourcePropGroundPlacement{vm::vec3d{64, 64, 64}, [] { return true; }};
    }};
  auto* modelGames = props.findChild<SourceAssetPicker*>();
  REQUIRE(modelGames);
  CHECK(modelGames->documentContext());
  REQUIRE(QTest::qWaitFor([&] { return props.catalogueReady(); }, 5000));
  const auto* documentModel = map.entityModelManager().model("models/props/valid.mdl");
  REQUIRE(documentModel);
  const_cast<mdl::EntityModelDataResource&>(documentModel->dataResource()).loadSync();
  REQUIRE(documentModel->data());
  CHECK(
    map.entityModelManager()
      .frame({"models/props/valid.mdl", 0, 0, 0})
      ->bounds()
      .size()
      .x()
    == 2.0f);
  // Each authoring action is capable in the native document context before its
  // press. Neither a queued old activation nor directly emitted foreign signals
  // can turn that press into authoring against the external catalogue.
  for (const auto* name :
       {"sourcePropReplace", "sourcePropPlace", "sourcePropAppearance"})
  {
    REQUIRE(modelGames->addGameDirectory(env.dir() / "cstrike"));
    REQUIRE(QTest::qWaitFor([&] { return props.catalogueReady(); }, 5000));
    props.selectModelPath("models/props/valid.mdl");
    auto* button = child<QPushButton>(props, name);
    REQUIRE(button->isEnabled());
    REQUIRE(child<QPushButton>(props, "sourcePropReadSelection")->isEnabled());
    button->pressed();
    REQUIRE(
      QMetaObject::invokeMethod(
        button, [button] { button->clicked(); }, Qt::QueuedConnection));
    REQUIRE(modelGames->addGameDirectory(env.dir() / "tf"));
    button->clicked();
    REQUIRE(
      QTest::qWaitFor(
        [&] { return modelGames->available() && props.catalogueReady(); }, 5000));
    props.selectModelPath("models/props/valid.mdl");
    CHECK_FALSE(button->isEnabled());
    button->pressed();
    button->clicked();
    QCoreApplication::processEvents();
    CHECK(map.modificationCount() == count);
    CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
    CHECK(placementCalls == 0);
  }
  props.selectModelPath("models/props/valid.mdl");
  const auto* externalModel = modelGames->modelManager().model("models/props/valid.mdl");
  REQUIRE(externalModel);
  const_cast<mdl::EntityModelDataResource&>(externalModel->dataResource()).loadSync();
  REQUIRE(externalModel->data());
  CHECK(
    modelGames->modelManager()
      .frame({"models/props/valid.mdl", 0, 0, 0})
      ->bounds()
      .size()
      .x()
    == 6.0f);
  child<QCheckBox>(props, "sourcePropGroundSupport")->setChecked(true);
  CHECK_FALSE(child<QPushButton>(props, "sourcePropPlace")->isEnabled());
  child<QPushButton>(props, "sourcePropPlace")->pressed();
  child<QPushButton>(props, "sourcePropPlace")->clicked();
  CHECK(groundCalls == 0);
  auto* placementYaw = child<QDoubleSpinBox>(props, "sourcePropPlacementYaw");
  placementYaw->setValue(90.0);
  REQUIRE(props.findChild<SourceModelPreview*>());
  CHECK(props.findChild<SourceModelPreview*>()->placementYaw() == 90.0);
  props.findChild<SourceModelPreview*>()->resetView();
  CHECK(props.findChild<SourceModelPreview*>()->placementYaw() == 90.0);
  placementYaw->setValue(0.0);
  CHECK(map.modificationCount() == count);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  CHECK(placementCalls == 0);
  if (qEnvironmentVariableIsSet("SOURCEBROOM_ASSET_RENDER_CONTROL"))
  {
    // Native GL acceptance: colors come from the active context's real uploaded
    // texture, not a placeholder or only a CPU bounds/metadata assertion.
    const auto strongestRed = [](const QImage& image) {
      auto result = 0;
      auto redPixels = size_t{0};
      for (auto y = 0; y < image.height(); ++y)
      {
        for (auto x = 0; x < image.width(); ++x)
        {
          const auto color = image.pixelColor(x, y);
          if (
            color.red() > color.green() + 15 && color.red() > color.blue() + 15
            && std::abs(color.green() - color.blue()) <= 8)
          {
            result = std::max(result, color.red());
            ++redPixels;
          }
        }
      }
      return redPixels > 1024 ? result : 0;
    };
    const auto capture = [&](QOpenGLWidget* view, const QString& name) {
      auto image = QImage{};
      REQUIRE(
        QTest::qWaitFor(
          [&] {
            view->update();
            image = view->grabFramebuffer();
            return view->isValid() && !image.isNull() && strongestRed(image) > 15;
          },
          10000));
      const auto frames = qEnvironmentVariable("SOURCEBROOM_ASSET_FRAME_DIR");
      if (!frames.isEmpty())
      {
        REQUIRE(image.save(frames + "/" + name + ".png"));
      }
      return strongestRed(image);
    };
    props.show();
    materials.show();
    materials.selectMaterialName("brick/shared");
    auto* textureView = materials.findChild<MaterialBrowserView*>();
    auto* modelView = props.findChild<SourceModelPreview*>();
    REQUIRE(textureView);
    REQUIRE(modelView);
    // A genuine unavailable image must draw the magenta error checker in the
    // production browser, not black. Isolate its tile and remove the red border.
    textureView->setFilterText("brick/missing");
    materials.selectMaterialName("brick/missing");
    textureView->setSelectedMaterial(nullptr);
    auto missingFrame = QImage{};
    REQUIRE(
      QTest::qWaitFor(
        [&] {
          textureView->update();
          missingFrame = textureView->grabFramebuffer();
          auto pink = size_t{0};
          for (auto y = 0; y < missingFrame.height(); ++y)
          {
            for (auto x = 0; x < missingFrame.width(); ++x)
            {
              const auto pixel = missingFrame.pixelColor(x, y);
              if (pixel.red() > 170 && pixel.green() < 90 && pixel.blue() > 140)
              {
                ++pink;
              }
            }
          }
          return textureView->isValid() && pink > 256;
        },
        10000));
    const auto frames = qEnvironmentVariable("SOURCEBROOM_ASSET_FRAME_DIR");
    if (!frames.isEmpty())
    {
      REQUIRE(missingFrame.save(frames + "/unavailable-material.png"));
    }
    textureView->setFilterText("");
    materials.selectMaterialName("brick/shared");
    // The selection outline is pure red too; remove it so capture waits for
    // actual uploaded texels rather than mistaking a border for a ready texture.
    textureView->setSelectedMaterial(nullptr);
    const auto foreignTextureRed = capture(textureView, "external-material");
    const auto foreignModelRed = capture(modelView, "external-model");
    REQUIRE(materialGames->addGameDirectory(env.dir() / "cstrike"));
    REQUIRE(modelGames->addGameDirectory(env.dir() / "cstrike"));
    REQUIRE(QTest::qWaitFor([&] { return props.catalogueReady(); }, 5000));
    materials.selectMaterialName("brick/shared");
    props.selectModelPath("models/props/valid.mdl");
    textureView->setSelectedMaterial(nullptr);
    const auto nativeTextureRed = capture(textureView, "document-material");
    const auto nativeModelRed = capture(modelView, "document-model");
    CHECK(foreignTextureRed > nativeTextureRed + 20);
    CHECK(foreignModelRed > nativeModelRed + 20);
    std::cout << "ASSET_CONTEXT_GL document_texture_red=" << nativeTextureRed
              << " external_texture_red=" << foreignTextureRed
              << " document_model_red=" << nativeModelRed
              << " external_model_red=" << foreignModelRed << '\n';
    materials.hide();
    props.hide();
    REQUIRE(modelGames->addGameDirectory(env.dir() / "tf"));
    REQUIRE(QTest::qWaitFor([&] { return props.catalogueReady(); }, 5000));
  }
  for (const auto* name :
       {"sourcePropReplace", "sourcePropPlace", "sourcePropAppearance"})
  {
    auto* button = child<QPushButton>(props, name);
    button->pressed();
    button->clicked();
  }
  props.selectModelPath("models/props/shared.mdl");
  const auto* model = modelGames->modelManager().model("models/props/shared.mdl");
  REQUIRE(model);
  const_cast<mdl::EntityModelDataResource&>(model->dataResource()).loadSync();
  CHECK(std::holds_alternative<gl::ResourceFailed>(model->dataResource().state()));
  CHECK_FALSE(props.findChild<SourceModelPreview*>()->ready());
  const auto foreignPath = child<QLineEdit>(props, "sourcePropPath")->text();
  auto* readSelection = child<QPushButton>(props, "sourcePropReadSelection");
  CHECK_FALSE(readSelection->isEnabled());
  readSelection->clicked();
  CHECK(child<QLineEdit>(props, "sourcePropPath")->text() == foreignPath);
  for (const auto* name :
       {"sourcePropReplace", "sourcePropPlace", "sourcePropAppearance"})
  {
    auto* button = child<QPushButton>(props, name);
    CHECK_FALSE(button->isEnabled());
    button->pressed();
    button->clicked();
  }
  // Repeated identity/remount transitions join workers and reject completed old results.
  for (auto i = 0; i < 3; ++i)
  {
    modelGames->reset();
    REQUIRE(modelGames->addGameDirectory(env.dir() / "tf"));
    modelGames->reset();
    CHECK(modelGames->documentContext());
  }
  QTest::qWait(30);
  CHECK(modelGames->documentContext());
  CHECK(map.modificationCount() == count);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
  CHECK(groundCalls == 0);
  CHECK(placementCalls == 0);
  // An explicit document path change, unlike browser toggles, remounts document content.
  map.setGamePath(env.dir() / "tf");
  CHECK(materialGames->documentContext());
  CHECK(modelGames->documentContext());
  CHECK(textureRed(map.gameFileSystem()) == 219);
  CHECK(map.vmfScene()->serialize(map.worldNode()) == original);
}
} // namespace tb::ui

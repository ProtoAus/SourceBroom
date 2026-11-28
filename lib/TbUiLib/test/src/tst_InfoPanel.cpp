/* Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later */
#include <QApplication>
#include <QScopeGuard>
#include <QSplitter>
#include <QTableView>
#include <QTest>

#include "fs/TestEnvironment.h"
#include "gl/GlManager.h"
#include "mdl/GameConfigFixture.h"
#include "mdl/Map.h"
#include "mdl/MapFormat.h"
#include "ui/AppControllerFixture.h"
#include "ui/IssueBrowser.h"
#include "ui/IssueBrowserView.h"
#include "ui/MapDocument.h"
#include "ui/MapWindow.h"

#include "kd/result.h"

#include <string>

#ifdef __GLIBC__
#include <malloc.h>
#endif

#include <catch2/catch_test_macros.hpp>

namespace tb::ui
{
namespace
{
// A 64 unit cube whose top is at 64.5: its brush has non-integer vertices, an issue.
std::string fractionalBrushMap()
{
  auto vmf = std::string{"world\n{\n\t\"id\" \"1\"\n\t\"classname\" \"worldspawn\"\n"}
             + "\tsolid\n\t{\n\t\t\"id\" \"2\"\n";
  auto id = 0;
  for (const auto* plane :
       {"(0 64 64.5) (64 64 64.5) (64 0 64.5)",
        "(0 0 0) (64 0 0) (64 64 0)",
        "(0 64 64) (0 0 64) (0 0 0)",
        "(64 64 0) (64 0 0) (64 0 64)",
        "(64 64 64) (0 64 64) (0 64 0)",
        "(64 0 0) (0 0 0) (0 0 64)"})
  {
    const auto horizontal = id < 2;
    ++id;
    vmf +=
      "\t\tside\n\t\t{\n\t\t\t\"id\" \"" + std::to_string(id) + "\"\n\t\t\t\"plane\" \""
      + plane + "\"\n\t\t\t\"material\" \"DEV/WALL\"\n\t\t\t\"uaxis\" \""
      + (id == 3 || id == 4 ? "[0 1 0 0] 0.25" : "[1 0 0 0] 0.25")
      + "\"\n\t\t\t\"vaxis\" \"" + (horizontal ? "[0 -1 0 0] 0.25" : "[0 0 -1 0] 0.25")
      + "\"\n\t\t\t\"rotation\" \"0\"\n\t\t\t\"lightmapscale\" \"16\"\n"
      + "\t\t\t\"smoothing_groups\" \"0\"\n\t\t}\n";
  }
  return vmf + "\t}\n}\n";
}
} // namespace

TEST_CASE("Issue browser does not read issues the map has freed")
{
  // The nodes own their issues and free them when they change, also outside commands:
  // here new materials after a game path change. Reading such an issue crashed the
  // editor when the Issues tab was drawn.
#ifdef __GLIBC__
  mallopt(M_PERTURB, 0xa5); // Freed memory reads as garbage instead of by luck.
#endif
  auto env = fs::TestEnvironment{};
  env.createFile("issues.vmf", fractionalBrushMap());
  env.createDirectory("other");
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto document = MapDocument::loadDocument(
                    app.environmentConfig(),
                    mdl::QuakeGameInfo,
                    mdl::MapFormat::SourceVMF,
                    vm::bbox3d{8192},
                    env.dir() / "issues.vmf",
                    app.taskManager(),
                    app.glManager().resourceManager())
                  | kdl::value();
  auto& map = document->map();
  auto browser = IssueBrowser{*document};
  auto tabBar = QWidget{};
  browser.createTabBarPage(&tabBar); // As the Info panel does: its filter controls.
  auto* table = browser.findChild<QTableView*>();
  REQUIRE(table);
  auto* model = table->model();
  const auto description = [&] { return model->data(model->index(0, 1)).toString(); };
  // In the editor it exists before a map is loaded; here it starts afterwards.
  auto* view = browser.findChild<IssueBrowserView*>();
  REQUIRE(view);
  view->reload();
  REQUIRE(QTest::qWaitFor([&] { return model->rowCount() > 0; }, 5000));
  REQUIRE(description() == "Brush has non-integer vertices");

  map.setGamePath(env.dir() / "other");
  // The issue behind the row is gone; the row shows nothing until it is collected again.
  CHECK(model->data(model->index(0, 1)).isNull());
  CHECK(model->data(model->index(0, 1), Qt::FontRole).isNull());
  REQUIRE(QTest::qWaitFor([&] { return !description().isEmpty(); }, 5000));
  CHECK(description() == "Brush has non-integer vertices");

  // Reloading the document replaces every node.
  REQUIRE(document
            ->load(
              app.environmentConfig(),
              mdl::QuakeGameInfo,
              mdl::MapFormat::SourceVMF,
              vm::bbox3d{8192},
              env.dir() / "issues.vmf")
            .is_success());
  CHECK(model->data(model->index(0, 1)).isNull());
  REQUIRE(QTest::qWaitFor([&] { return !description().isEmpty(); }, 5000));
  CHECK(description() == "Brush has non-integer vertices");
}

TEST_CASE("The console and issues panel can be folded away below the map views")
{
  auto fixture = AppControllerFixture{};
  auto& app = fixture.appController();
  auto document = MapDocument::createDocument(
                    app.environmentConfig(),
                    mdl::QuakeGameInfo,
                    mdl::MapFormat::Valve,
                    vm::bbox3d{8192},
                    app.taskManager(),
                    app.glManager().resourceManager())
                  | kdl::value();
  auto window = MapWindow{app, std::move(document)};
  window.setAttribute(Qt::WA_DeleteOnClose, false);
  window.setAttribute(Qt::WA_DontShowOnScreen);
  window.resize(1200, 800);
  window.show();
  const auto hide = qScopeGuard([&] { window.hide(); });
  QApplication::processEvents();
  auto* splitter = window.findChild<QSplitter*>("MapWindow_VerticalSplitterSplitter");
  REQUIRE(splitter);
  REQUIRE(splitter->count() == 2);
  const auto total = splitter->sizes()[0] + splitter->sizes()[1];

  splitter->setSizes({total, 0});
  CHECK(splitter->sizes()[1] == 0); // Folded all the way down.
  splitter->setSizes({total - 200, 200});
  CHECK(splitter->sizes()[1] == 200); // And back.
  splitter->setSizes({0, total});
  CHECK(splitter->sizes()[0] > 0); // The map views cannot be folded away.
}

} // namespace tb::ui

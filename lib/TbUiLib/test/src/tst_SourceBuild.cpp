/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QLockFile>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QTextBrowser>
#include <QTextStream>

#include "SourceBuildTestTool.h"
#include "mdl/PointTrace.h"
#include "ui/SourceBuild.h"
#include "ui/SourceBuildDialog.h"
#include "ui/SourceBuildOutput.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <sstream>
#include <tuple>
#include <utility>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

namespace tb::ui
{
namespace
{
void writeFile(const QString& path, const QByteArray& bytes)
{
  auto file = QFile{path};
  REQUIRE(file.open(QIODevice::WriteOnly));
  REQUIRE(file.write(bytes) == bytes.size());
}

QByteArray readFile(const QString& path)
{
  auto file = QFile{path};
  REQUIRE(file.open(QIODevice::ReadOnly));
  return file.readAll();
}
} // namespace

TEST_CASE("SourceBuild installed toolchain opt-in", "[.SourceBuildInstalled]")
{
  const auto vmf = qEnvironmentVariable("SOURCEBROOM_REAL_VMF");
  if (vmf.isEmpty())
  {
    SKIP("Installed compiler check requires explicit owned VMF/staging environment");
  }
  const auto staging = qEnvironmentVariable("SOURCEBROOM_REAL_STAGING");
  const auto target = qEnvironmentVariable("SOURCEBROOM_REAL_TARGET");
  REQUIRE(QFileInfo{vmf}.isAbsolute());
  REQUIRE_FALSE(staging.isEmpty());
  REQUIRE(QFileInfo{staging}.isAbsolute());
  REQUIRE((target == "css" || target == "momentum"));
  REQUIRE(QDir{}.mkpath(staging));
  const auto original = readFile(vmf);
  auto settings = defaultSourceBuildSettings(
    target == "css" ? SourceBuildTarget::CounterStrikeSource
                    : SourceBuildTarget::Momentum);
  if (qEnvironmentVariable("SOURCEBROOM_REAL_LEGACY_BSP20") == "1")
  {
    REQUIRE(target == "momentum");
    settings.allowLegacyBsp20 = true;
    settings.bspTarget = SourceBspTarget::Css20;
  }
  const auto toolsPlusPlus = qEnvironmentVariable("SOURCEBROOM_REAL_TOOLS_PLUS_PLUS");
  if (!toolsPlusPlus.isEmpty())
  {
    REQUIRE(QFileInfo{toolsPlusPlus}.isAbsolute());
    const auto selected = sourceBuildToolsPlusPlusSettings(settings, {toolsPlusPlus});
    REQUIRE(selected);
    settings = *selected;
  }
  settings.stagingDirectory = staging;
  settings.outputDirectory =
    QDir{staging}.filePath("published-" + QUuid::createUuid().toString(QUuid::Id128));
  settings.toolTimeoutMs = 60000;
  const auto quality = qEnvironmentVariable("SOURCEBROOM_REAL_QUALITY");
  REQUIRE((
    quality.isEmpty() || quality == "normal" || quality == "fast" || quality == "final"));
  const auto legacyFast = qEnvironmentVariable("SOURCEBROOM_REAL_FAST") == "1";
  if (!quality.isEmpty() || legacyFast)
  {
    REQUIRE(
      toolsPlusPlus.isEmpty()); // Managed options are stock branch capabilities only.
    const auto fast = quality == "fast" || (quality.isEmpty() && legacyFast);
    mergeSourceBuildOptions(
      settings.vvisArguments,
      settings.vradArguments,
      {fast, fast, quality == "final", false});
    if (legacyFast)
      settings.vradArguments.append({"-bounce", "0", "-threads", "2"});
  }
  auto build = SourceBuild{};
  auto finished = QSignalSpy{&build, &SourceBuild::finished};
  auto output = QTextStream{stdout};
  auto transcript = QString{};
  QObject::connect(&build, &SourceBuild::output, [&](const QString& text) {
    transcript += text;
    output << text;
    output.flush();
  });
  if (qEnvironmentVariable("SOURCEBROOM_REAL_EXPECT_PREFLIGHT_REFUSAL") == "1")
  {
    CHECK_FALSE(build.start(vmf, settings, false));
    REQUIRE(finished.size() == 1);
    CHECK_FALSE(finished[0][0].toBool());
    CHECK(transcript.contains("power in 2..4"));
    CHECK_FALSE(transcript.contains("Running: "));
    CHECK(readFile(vmf) == original);
    CHECK_FALSE(build.running());
    output << "INSTALLED_PREFLIGHT_REFUSAL no_compiler_started=1 input_unchanged=1\n";
    output.flush();
    return;
  }
  REQUIRE(build.start(vmf, settings, false));
  if (finished.isEmpty())
  {
    REQUIRE(finished.wait(190000));
  }
  REQUIRE(finished.size() == 1);
  REQUIRE(finished[0][0].toBool());
  const auto bsp = finished[0][1].toString();
  auto message = QString{};
  CHECK(SourceBuild::validateBsp(bsp, settings.bspTarget, message));
  CHECK(bsp.startsWith(QDir::fromNativeSeparators(staging)));
  CHECK(readFile(vmf) == original);
  CHECK_FALSE(build.running());
}

TEST_CASE("SourceBuild installed ordinary button loop", "[.SourceBuildInstalled]")
{
  const auto vmf = qEnvironmentVariable("SOURCEBROOM_REAL_VMF");
  if (vmf.isEmpty())
  {
    SKIP("Real buttons require an explicitly supplied owned VMF/staging root");
  }
  const auto staging = qEnvironmentVariable("SOURCEBROOM_REAL_STAGING");
  const auto target = qEnvironmentVariable("SOURCEBROOM_REAL_TARGET");
  const auto play = qEnvironmentVariable("SOURCEBROOM_REAL_PLAY") == "1";
  REQUIRE(QFileInfo{vmf}.isAbsolute());
  REQUIRE(QFileInfo{staging}.isAbsolute());
  REQUIRE((target == "css" || target == "momentum"));
  REQUIRE(QDir{}.mkpath(staging));
  const auto original = readFile(vmf);

  // The real buttons save their settings. Redirect default QSettings into this
  // owned temporary directory, never the operator's compiler/runtime profiles.
  auto preferences = QTemporaryDir{};
  REQUIRE(preferences.isValid());
  const auto previous = QSettings::defaultFormat();
  struct RestoreFormat
  {
    QSettings::Format format;
    ~RestoreFormat() { QSettings::setDefaultFormat(format); }
  } restore{previous};
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, preferences.path());
  QSettings::setPath(QSettings::IniFormat, QSettings::SystemScope, preferences.path());
  const auto settings = defaultSourceBuildSettings(
    target == "css" ? SourceBuildTarget::CounterStrikeSource
                    : SourceBuildTarget::Momentum);
  auto dialog = SourceBuildDialog{nullptr, vmf, play, settings.gameDirectory};
  auto* directory = dialog.findChild<QLineEdit*>("sourceBuildStagingDirectory");
  auto* arguments = dialog.findChild<QPlainTextEdit*>("sourceBuildLaunchArguments");
  REQUIRE(directory);
  REQUIRE(arguments);
  directory->setText(staging);
  auto* outputMode = dialog.findChild<QComboBox*>("sourceBuildOutputMode");
  auto* outputFolder = dialog.findChild<QLineEdit*>("sourceBuildOutputDirectory");
  REQUIRE(outputMode);
  REQUIRE(outputFolder);
  const auto published = QDir{staging}.filePath(
    "button-published-" + QUuid::createUuid().toString(QUuid::Id128));
  outputMode->setCurrentIndex(1);
  outputFolder->setText(published);
  if (play)
  {
    // Runtime publication needs the separate explicit Play opt-in; never hang
    // unattended controls on replacement of an existing operator map.
    REQUIRE_FALSE(
      QFileInfo::exists(
        QDir{settings.mapsDirectory}.filePath(sourceBuildMapName(vmf) + ".bsp")));
  }
  const auto launch = qEnvironmentVariable("SOURCEBROOM_REAL_LAUNCH_ARGUMENTS");
  if (!launch.isEmpty())
  {
    arguments->setPlainText(launch);
  }
  auto* build = dialog.findChild<SourceBuild*>();
  auto* button =
    dialog.findChild<QPushButton*>(play ? "sourceBuildPlayButton" : "sourceBuildButton");
  auto* status = dialog.findChild<QLabel*>("sourceBuildSetupStatus");
  REQUIRE(build);
  REQUIRE(button);
  REQUIRE(status);
  INFO(status->text().toStdString());
  REQUIRE(button->isEnabled());
  auto finished = QSignalSpy{build, &SourceBuild::finished};
  auto output = QTextStream{stdout};
  QObject::connect(build, &SourceBuild::output, [&](const QString& text) {
    output << text;
    output.flush();
  });
  button->click(); // Same signal/slot path as the shipped Build / Build & Play buttons.
  if (finished.isEmpty())
  {
    REQUIRE(finished.wait(600000));
  }
  REQUIRE(finished.size() == 1);
  REQUIRE(finished[0][0].toBool());
  const auto bsp = finished[0][1].toString();
  auto message = QString{};
  REQUIRE(SourceBuild::validateBsp(bsp, settings.bspTarget, message));
  REQUIRE(
    bsp
    == sourceBuildResolvedOutput(
      QDir{published}.filePath(sourceBuildMapName(vmf) + ".bsp")));
  REQUIRE(
    build->retainedBuildDirectory().startsWith(QDir::fromNativeSeparators(staging)));
  if (play)
  {
    const auto runtime = QDir(settings.mapsDirectory).filePath(QFileInfo{bsp}.fileName());
    REQUIRE(readFile(runtime) == readFile(bsp));
    output << "UI_LOOP_RUNTIME=" << runtime << '\n';
  }
  output << "UI_LOOP_BSP=" << bsp << '\n';
  output.flush();
  CHECK(readFile(vmf) == original);
  CHECK_FALSE(build->running());
  CHECK(button->isEnabled());
}

TEST_CASE(
  "SourceBuild SDK contract refuses unsafe dialect and displacement power before "
  "children")
{
  const auto target =
    GENERATE(SourceBspTarget::Generic, SourceBspTarget::Css20, SourceBspTarget::Strata25);
  const auto bytes = GENERATE(
    QByteArray{"world { id 1 }"},
    QByteArray{"world { \"id\" 1 }"},
    QByteArray{"world { \"id\" \"1\" solid { side { dispinfo { \"power\" \"5\" } } } }"},
    QByteArray{"world { \"id\" \"1\" solid { side { dispinfo { \"power\" \"6\" } } } }"},
    QByteArray{"world { \"id\" \"1\" solid { side { dispinfo { \"power\" \"2\" \"power\" "
               "\"3\" } } } }"},
    QByteArray{"world { \"id\" \"1\" solid { side { dispinfo {} } } }"});
  auto root = QTemporaryDir{};
  REQUIRE(root.isValid());
  auto settings = SourceBuildSettings{};
  settings.bspTarget = target;
  settings.vbsp = settings.vvis = settings.vrad = SOURCE_BUILD_TEST_TOOL_PATH;
  settings.gameDirectory = root.path() + "/game";
  settings.stagingDirectory = root.path() + "/staging";
  REQUIRE(QDir{}.mkpath(settings.gameDirectory));
  writeFile(settings.gameDirectory + "/gameinfo.txt", "success");
  const auto vmf = root.path() + "/explicit-contract.vmf";
  writeFile(vmf, bytes);
  auto build = SourceBuild{};
  auto finished = QSignalSpy{&build, &SourceBuild::finished};
  auto output = QString{};
  QObject::connect(
    &build, &SourceBuild::output, [&](const QString& text) { output += text; });
  CHECK_FALSE(build.start(vmf, settings, false));
  REQUIRE(finished.size() == 1);
  CHECK_FALSE(finished[0][0].toBool());
  QTest::qWait(50);
  CHECK_FALSE(output.contains("Running: "));
  CHECK_FALSE(QFileInfo::exists(settings.gameDirectory + "/calls.txt"));
  CHECK((output.contains("quoted VMF") || output.contains("power in 2..4")));
  CHECK(readFile(vmf) == bytes);
  CHECK_FALSE(build.running());
}

TEST_CASE("Source build output names and game/custom destinations are explicit")
{
  auto settings = SourceBuildSettings{};
  settings.gameDirectory = "/owned/Momentum Mod Playtest/momentum";
  settings.mapsDirectory = settings.gameDirectory + "/maps";
  CHECK(sourceBuildMapName("/work/testmap.vmf") == "testmap");
  CHECK(sourceBuildMapName("/work/Surf My Map.vmf") == "surf_my_map");
  CHECK(sourceBuildMapName("/work/con.vmf") == "con_map");
  CHECK(sourceBuildMapName("/work/?.vmf") == "map");
  CHECK(sourceBuildOutputDirectory(settings) == settings.gameDirectory + "/maps");
  CHECK(
    sourceBuildOutputFiles("testmap.vmf", settings, false)
    == QStringList{settings.mapsDirectory + "/testmap.bsp"});
  CHECK(sourceBuildOutputFiles("testmap.vmf", settings, true).size() == 1);
  settings.outputDirectory = "/owned/chosen compiled maps";
  CHECK(
    sourceBuildOutputFiles("testmap.vmf", settings, true)
    == QStringList{
      settings.outputDirectory + "/testmap.bsp",
      settings.mapsDirectory + "/testmap.bsp"});
}

TEST_CASE("Source build BSP publication streams binary data and guards existing outputs")
{
  auto root = QTemporaryDir{};
  REQUIRE(root.isValid());
  const auto source = root.path() + "/stage.bsp";
  const auto target = root.path() + "/maps/testmap.bsp";
  const auto bytes = QByteArray("VBSP\0new-data", 13) + QByteArray(2 * 1024 * 1024, 'x');
  writeFile(source, bytes);
  auto error = QString{};
  const auto published = publishSourceBuildBsp(source, target, {}, {}, false, error);
  CAPTURE(error);
  REQUIRE(published);
  CHECK(readFile(target) == bytes);
  CHECK(readFile(source) == bytes);
  CHECK_FALSE(publishSourceBuildBsp(source, target, {}, {}, false, error));
  auto digest = QByteArray{};
  auto identity = QByteArray{};
  REQUIRE(sourceBuildOutputSnapshot(target, digest, identity));
  writeFile(source, "new compiled bytes");
  const auto replaced = publishSourceBuildBsp(source, target, digest, identity, true, error);
  CAPTURE(error);
  REQUIRE(replaced);
  CHECK(readFile(target) == "new compiled bytes");
  REQUIRE(sourceBuildOutputSnapshot(target, digest, identity));
  writeFile(target, "external replacement");
  CHECK_FALSE(publishSourceBuildBsp(source, target, digest, identity, true, error));
  CHECK(readFile(target) == "external replacement");
  CHECK(readFile(source) == "new compiled bytes");
  REQUIRE(sourceBuildOutputSnapshot(target, digest, identity));
  REQUIRE_FALSE(identity.isEmpty());
  // Keep the old object alive so the replacement cannot reuse its file identity.
  REQUIRE(QFile::rename(target, target + ".prior"));
  writeFile(target, "external replacement");
  CHECK_FALSE(publishSourceBuildBsp(source, target, digest, identity, true, error));
  CHECK(readFile(target) == "external replacement");
  REQUIRE(QFile::remove(target + ".prior"));
  REQUIRE(sourceBuildOutputSnapshot(target, digest, identity));
  auto lock = QLockFile{target + ".sourcebroom-publish.lock"};
  REQUIRE(lock.tryLock(0));
  CHECK_FALSE(publishSourceBuildBsp(source, target, digest, identity, true, error));
  CHECK(readFile(target) == "external replacement");
  lock.unlock();
#ifndef Q_OS_WIN
  REQUIRE(QFile::remove(target));
  REQUIRE(QFile::link(source, target));
  CHECK_FALSE(sourceBuildOutputSnapshot(target, digest, identity));
  CHECK_FALSE(publishSourceBuildBsp(source, target, {}, {}, false, error));
  CHECK(readFile(source) == "new compiled bytes");
#endif
  CHECK(
    QDir{root.path() + "/maps"}.entryList(
      QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot)
    == QStringList{"testmap.bsp"});
}

TEST_CASE("SourceBuild")
{
  // The normal UI test runner already owns QApplication.
  int argc = 1;
  char appName[] = "SourceBuildTest";
  char* argv[] = {appName, nullptr};
  auto app = std::unique_ptr<QApplication>{};
  if (!QCoreApplication::instance())
  {
    app = std::make_unique<QApplication>(argc, argv);
  }

  SECTION("compiler text decoding is incremental and strips terminal metadata only")
  {
    const auto filename = QString::fromUtf8("caf\xc3\xa9.vmf").toLocal8Bit();
    const auto encoded =
      QByteArray{
        "\x1b[37mCompiler\x1b[0m\r\n"
        "\x1b[93mWARNING: keep this warning\x1b[0m\r"
        "\x1b]8;;https://example.invalid\x1b\\label\x1b]8;;\x1b\\\n"
        "\x1b]0;invisible title\x07"
        "\x1b(Bplain [37m text\t"}
      + filename + "\n";
    const auto expected =
      QString{"Compiler\nWARNING: keep this warning\nlabel\nplain [37m text\t"}
      + QString::fromLocal8Bit(filename) + '\n';
    for (auto chunk = qsizetype{1}; chunk <= encoded.size(); ++chunk)
    {
      CAPTURE(chunk);
      auto decoder = SourceBuildTextDecoder{};
      auto text = QString{};
      for (auto offset = qsizetype{0}; offset < encoded.size(); offset += chunk)
      {
        text += decoder.consume(
          QByteArrayView{encoded}.sliced(
            offset, std::min(chunk, encoded.size() - offset)));
      }
      CHECK(text == expected);
    }
    auto decoder = SourceBuildTextDecoder{};
    CHECK(decoder.consume("\x1b[123").isEmpty());
    CHECK(decoder.consume("\nERROR: still visible\n") == "\nERROR: still visible\n");
    CHECK(decoder.consume(QByteArray{"\x1b]0;"} + QByteArray(65536, 'x')).isEmpty());
    CHECK(decoder.consume("\nWARNING: still visible\n") == "\nWARNING: still visible\n");
    for (const auto* tail : {"\x1b", "\x1b[", "\x1b]0;title"})
    {
      CHECK(decoder.consume(tail).isEmpty());
      decoder.reset();
      CHECK(decoder.consume("Next compiler\n") == "Next compiler\n");
    }
  }

  SECTION("argument arrays preserve paths and spaces without shell quoting")
  {
    auto root = QTemporaryDir{};
    REQUIRE(root.isValid());
    const auto directory = QDir{root.path()};
    const auto staging = directory.filePath("owned staging");
    auto settings = SourceBuildSettings{};
    settings.vbsp = directory.filePath("tools with spaces/vbsp.exe");
    settings.vvis = directory.filePath("tools with spaces/vvis.exe");
    settings.vrad = directory.filePath("tools with spaces/vrad.exe");
    settings.gameDirectory = directory.filePath("game with spaces/game");
    settings.launchArguments = {"-game", "{game}", "+map", "{map}", "literal argument"};
    const auto vmf = QDir{staging}.filePath("ramp test.vmf");
    const auto command = SourceBuild::compilerCommand(settings, 0, vmf);
    CHECK(command.program == settings.vbsp);
    CHECK(command.workingDirectory == staging);
    CHECK(command.arguments == QStringList{"-game", settings.gameDirectory, vmf});
    CHECK(
      SourceBuild::compilerCommand(settings, 1, vmf).arguments.last()
      == QDir{staging}.filePath("ramp test.bsp"));
    CHECK(SourceBuild::compilerCommand(settings, 2, vmf).program == settings.vrad);
    CHECK(
      SourceBuild::engineArguments(settings, "unique_map")
      == QStringList{
        "-game", settings.gameDirectory, "+map", "unique_map", "literal argument"});
  }

  SECTION("presets separate compiler content from optional runtime")
  {
    const auto momentum = defaultSourceBuildSettings(SourceBuildTarget::Momentum);
    const auto css = defaultSourceBuildSettings(SourceBuildTarget::CounterStrikeSource);
    const auto fte = defaultSourceBuildSettings(SourceBuildTarget::FteSurf);
    CHECK(
      (momentum.gameDirectory.isEmpty() || momentum.gameDirectory.endsWith("/momentum")));
    CHECK((css.gameDirectory.isEmpty() || css.gameDirectory.endsWith("/cstrike")));
    CHECK(fte.gameDirectory == momentum.gameDirectory);
    CHECK(momentum.bspTarget == SourceBspTarget::Strata25);
    CHECK(css.bspTarget == SourceBspTarget::Css20);
    CHECK(css.vradArguments.isEmpty());
    CHECK(fte.launchArguments == QStringList{"+cfg_save_auto", "0", "+map", "{map}"});
  }

  SECTION("native preflight refuses invalid structure before any compiler child")
  {
    const auto bytes = GENERATE(
      QByteArray{"entity { \"id\" \"1\" }"},
      QByteArray{"world {} world {}"},
      QByteArray{"world { \"id\""});
    auto root = QTemporaryDir{};
    REQUIRE(root.isValid());
    auto settings = SourceBuildSettings{};
    settings.vbsp = settings.vvis = settings.vrad = SOURCE_BUILD_TEST_TOOL_PATH;
    settings.gameDirectory = root.path() + "/game";
    settings.stagingDirectory = root.path() + "/staging";
    REQUIRE(QDir{}.mkpath(settings.gameDirectory));
    writeFile(settings.gameDirectory + "/gameinfo.txt", "success");
    const auto vmf = root.path() + "/invalid.vmf";
    writeFile(vmf, bytes);
    auto build = SourceBuild{};
    auto finished = QSignalSpy{&build, &SourceBuild::finished};
    auto output = QString{};
    QObject::connect(
      &build, &SourceBuild::output, [&](const QString& text) { output += text; });
    CHECK_FALSE(build.start(vmf, settings, false));
    REQUIRE(finished.size() == 1);
    CHECK_FALSE(finished[0][0].toBool());
    // Give queued work an event-loop opportunity; the paired successful-tool
    // controls below prove that this helper really writes calls.txt when run.
    QTest::qWait(50);
    CHECK_FALSE(output.contains("Running: "));
    CHECK_FALSE(QFileInfo::exists(settings.gameDirectory + "/calls.txt"));
    CHECK(readFile(vmf) == bytes);
    CHECK((output.contains("Native") || output.contains("Preflight")));
    CHECK_FALSE(build.running());
  }

  SECTION("owned staging, real child process exits, missing output and stale controls")
  {
    const auto mode = GENERATE(
      "success",
      "diagnostic",
      "formatted-output",
      "leak-failure",
      "wrong-version",
      "missing",
      "invalid",
      "failure",
      "failure-vis",
      "failure-rad",
      "timeout",
      "startup-timeout");
    CAPTURE(mode);
    auto root = QTemporaryDir{};
    REQUIRE(root.isValid());
    auto settings = SourceBuildSettings{};
    settings.bspTarget = SourceBspTarget::Css20;
    settings.gameDirectory = root.path() + "/game with spaces";
    settings.stagingDirectory = root.path() + "/owned staging";
    settings.mapsDirectory = root.path() + "/runtime maps";
    settings.vbsp = SOURCE_BUILD_TEST_TOOL_PATH;
    settings.vvis = settings.vbsp;
    settings.vrad = settings.vbsp;
    settings.engine = settings.vbsp;
    settings.engineWorkingDirectory = root.path();
    settings.launchArguments = {"+map", "{map}"};
    settings.toolTimeoutMs = QString{mode}.endsWith("timeout") ? 100 : 5000;
    REQUIRE(QDir{}.mkpath(settings.gameDirectory));
    REQUIRE(QDir{}.mkpath(settings.stagingDirectory));
    writeFile(settings.gameDirectory + "/gameinfo.txt", mode);
    const auto original = root.path() + "/owner map.vmf";
    const auto originalBytes =
      QByteArray{"// synthetic document\nworld { \"id\" \"1\" }\n"};
    writeFile(original, originalBytes);
    // A valid-looking stale BSP beside the original must never become this run's output.
    auto stale = QByteArray(1036, '\0');
    stale.replace(0, 4, "VBSP");
    writeFile(root.path() + "/owner map.bsp", stale);
    writeFile(root.path() + "/owner map.lin", "0 0 0\n1 1 1\n");
    auto dialog = SourceBuildDialog{nullptr, original, false};
    auto* child = dialog.findChild<SourceBuild*>();
    REQUIRE(child);
    auto& build = *child;
    auto navigation = QSignalSpy{&dialog, &SourceBuildDialog::navigateToPosition};
    auto showLeak = QSignalSpy{&dialog, &SourceBuildDialog::showLeak};
    auto finished = QSignalSpy{&build, &SourceBuild::finished};
    auto leaks = QSignalSpy{&build, &SourceBuild::leakReady};
    auto diagnostics = QSignalSpy{&build, &SourceBuild::diagnostic};
    auto output = QString{};
    QObject::connect(
      &build, &SourceBuild::output, [&](const QString& text) { output += text; });
    const auto success = QString{mode} == "success" || QString{mode} == "diagnostic"
                         || QString{mode} == "formatted-output";
    REQUIRE(build.start(original, settings, !success));
    if (finished.isEmpty())
    {
      REQUIRE(finished.wait(10000));
    }
    REQUIRE(finished.size() == 1);
    if (QString{mode} == "diagnostic" || QString{mode} == "leak-failure")
    {
      REQUIRE(leaks.size() == 1);
      CHECK(leaks[0][0].toString().startsWith(settings.stagingDirectory));
      auto error = QString{};
      CHECK(validateSourceLeak(leaks[0][0].toString(), error));
      REQUIRE_FALSE(diagnostics.isEmpty());
      const auto location = parseSourceBuildDiagnostic(diagnostics[0][0].toString());
      REQUIRE(location.position.has_value());
      CHECK(*location.position == QVector3D{128, -64, 32});
      auto* log = dialog.findChild<QTextBrowser*>("sourceBuildLog");
      REQUIRE(log);
      emit log->anchorClicked(QUrl{"sourcebuild:0"});
      REQUIRE(navigation.size() == 1);
      CHECK(navigation[0][0].value<QVector3D>() == QVector3D{128, -64, 32});
      emit log->anchorClicked(QUrl{"sourcebuild:leak"});
      REQUIRE(showLeak.size() == 1);
      CHECK(showLeak[0][0].toString() == leaks[0][0].toString());
    }
    else
    {
      CHECK(leaks.isEmpty());
    }
    if (QString{mode} == "formatted-output")
    {
      auto* log = dialog.findChild<QTextBrowser*>("sourceBuildLog");
      REQUIRE(log);
      CHECK_FALSE(output.contains(QChar{0x1b}));
      CHECK_FALSE(output.contains("[37m"));
      CHECK_FALSE(output.contains("[93m"));
      CHECK_FALSE(output.contains("unfinished title"));
      CHECK_FALSE(output.contains('\r'));
      CHECK(output.count("Bounce 1 added RGB(10, 20, 30)") == 3);
      CHECK(output.count("Warning: missing synthetic light file") == 3);
      CHECK(output.count("Next compiler text") == 2);
      CHECK(output.count("Next compiler warning") == 2);
      const auto visible = log->toPlainText();
      CHECK(visible.count("Go to:") == 3);
      CHECK_FALSE(visible.contains("Go to: Bounce"));
      CHECK_FALSE(visible.contains(QChar{0x1b}));
      CHECK_FALSE(visible.contains("[37m"));
      const auto retained =
        readFile(QDir{build.retainedBuildDirectory()}.filePath("build.log"));
      CHECK_FALSE(retained.contains('\x1b'));
      CHECK(retained.contains("Warning: missing synthetic light file"));
    }
    CHECK(finished[0][0].toBool() == success);
    CHECK(build.running() == false);
    CHECK(readFile(original) == originalBytes);
    CHECK(readFile(root.path() + "/owner map.bsp") == stale);
    CHECK_FALSE(QFileInfo::exists(settings.mapsDirectory));
    if (success)
    {
      const auto bsp = finished[0][1].toString();
      REQUIRE(SourceBuild::isSourceBsp(bsp));
      CHECK(bsp == settings.gameDirectory + "/maps/owner_map.bsp");
      CHECK(build.compiledBspPath() == bsp);
      const auto stage = build.retainedBuildDirectory();
      CHECK(readFile(QDir{stage}.filePath("owner_map.vmf")) == originalBytes);
      const auto calls = readFile(settings.gameDirectory + "/calls.txt");
      CHECK(calls.count("-game") == 3);
      CHECK(calls.contains(stage.toUtf8()));
      CHECK(calls.contains(settings.gameDirectory.toUtf8()));
      CHECK(readFile(QDir{stage}.filePath("build.log")).contains("Build succeeded"));
      // Same friendly output, but explicit approval and a fresh internal directory.
      CHECK_FALSE(build.start(original, settings, false));
      REQUIRE(finished.size() == 2);
      CHECK_FALSE(finished[1][0].toBool());
      auto approval = SourceBuildOutputApproval{};
      approval.path = bsp;
      REQUIRE(sourceBuildOutputSnapshot(bsp, approval.digest, approval.identity));
      settings.approvedOutputs = {approval};
      REQUIRE(build.start(original, settings, false));
      REQUIRE(finished.wait(10000));
      CAPTURE(output.right(600));
      CHECK(finished[2][0].toBool());
      CHECK(finished[2][1].toString() == bsp);
      CHECK(build.retainedBuildDirectory() != stage);
    }
    else
    {
      CHECK(finished[0][1].toString().isEmpty());
      CHECK(output.contains("ERROR:"));
      const auto callsPath = settings.gameDirectory + "/calls.txt";
      if (QString{mode}.endsWith("timeout"))
      {
        // A 100ms deadline may expire before the child reaches main/logging. It
        // must still time out, reap that child and never start another stage.
        CHECK(output.contains("Compiler timed out;"));
        CHECK(output.contains("Compiler exit code:"));
        CHECK_FALSE(output.contains("Could not start compiler:"));
        CHECK(output.count("Running: ") == 1);
        const auto calls =
          QFileInfo::exists(callsPath) ? readFile(callsPath).count("-game") : 0;
        CHECK(calls <= 1);
        if (QString{mode} == "startup-timeout")
        {
          CHECK(calls == 0);
        }
      }
      else
      {
        const auto expectedCalls = QString{mode} == "failure-vis"   ? 2
                                   : QString{mode} == "failure-rad" ? 3
                                                                    : 1;
        CHECK(readFile(callsPath).count("-game") == expectedCalls);
      }
    }
  }

  SECTION("approved existing BSP is kept when VVIS or VRAD fails")
  {
    const auto mode = GENERATE("failure-vis", "failure-rad");
    auto root = QTemporaryDir{};
    REQUIRE(root.isValid());
    auto settings = SourceBuildSettings{};
    settings.bspTarget = SourceBspTarget::Css20;
    settings.vbsp = settings.vvis = settings.vrad = SOURCE_BUILD_TEST_TOOL_PATH;
    settings.gameDirectory = root.path() + "/game";
    settings.stagingDirectory = root.path() + "/staging";
    settings.outputDirectory = root.path() + "/published";
    REQUIRE(QDir{}.mkpath(settings.gameDirectory));
    REQUIRE(QDir{}.mkpath(settings.outputDirectory));
    writeFile(settings.gameDirectory + "/gameinfo.txt", mode);
    const auto vmf = root.path() + "/testmap.vmf";
    const auto bytes = QByteArray{"world { \"id\" \"1\" }\n"};
    writeFile(vmf, bytes);
    const auto target = settings.outputDirectory + "/testmap.bsp";
    auto old = QByteArray(1036, '\0');
    old.replace(0, 4, "VBSP");
    old[4] = 20;
    old.append("owned previous BSP");
    writeFile(target, old);
    auto approval = SourceBuildOutputApproval{};
    approval.path = sourceBuildResolvedOutput(target);
    REQUIRE(sourceBuildOutputSnapshot(target, approval.digest, approval.identity));
    settings.approvedOutputs = {approval};
    auto build = SourceBuild{};
    auto finished = QSignalSpy{&build, &SourceBuild::finished};
    REQUIRE(build.start(vmf, settings, false));
    REQUIRE(finished.wait(10000));
    CHECK_FALSE(finished[0][0].toBool());
    CHECK(readFile(target) == old);
    CHECK(readFile(vmf) == bytes);
    CHECK_FALSE(QFileInfo::exists(settings.gameDirectory + "/maps"));
  }

  SECTION("custom delivery and a late destination conflict retain the staged BSP")
  {
    const auto conflict = GENERATE(false, true);
    auto root = QTemporaryDir{};
    REQUIRE(root.isValid());
    auto settings = SourceBuildSettings{};
    settings.bspTarget = SourceBspTarget::Css20;
    settings.vbsp = settings.vvis = settings.vrad = SOURCE_BUILD_TEST_TOOL_PATH;
    settings.gameDirectory = root.path() + "/game";
    settings.stagingDirectory = root.path() + "/staging";
    settings.outputDirectory = root.path() + "/chosen compiled maps";
    REQUIRE(QDir{}.mkpath(settings.gameDirectory));
    REQUIRE(QDir{}.mkpath(settings.outputDirectory));
    writeFile(settings.gameDirectory + "/gameinfo.txt", "success");
    const auto vmf = root.path() + "/testmap.vmf";
    const auto bytes = QByteArray{"world { \"id\" \"1\" }\n"};
    writeFile(vmf, bytes);
    const auto target = settings.outputDirectory + "/testmap.bsp";
    auto build = SourceBuild{};
    auto finished = QSignalSpy{&build, &SourceBuild::finished};
    auto conflicted = false;
    auto errors = QString{};
    QObject::connect(&build, &SourceBuild::output, [&](const QString& text) {
      if (text.startsWith("ERROR: "))
      {
        errors += text;
      }
    });
    QObject::connect(&build, &SourceBuild::output, [&](const QString& text) {
      if (conflict && !conflicted && text.startsWith("Running: "))
      {
        conflicted = true;
        writeFile(target, "external output after Build started");
      }
    });
    REQUIRE(build.start(vmf, settings, false));
    REQUIRE(finished.wait(10000));
    CAPTURE(errors);
    CHECK(finished[0][0].toBool() == !conflict);
    const auto staged = build.retainedBuildDirectory() + "/testmap.bsp";
    CHECK(SourceBuild::isSourceBsp(staged));
    CHECK(build.compiledBspPath() == (conflict ? staged : target));
    if (conflict)
      CHECK(readFile(target) == "external output after Build started");
    else
      CHECK(readFile(target) == readFile(staged));
    CHECK_FALSE(QFileInfo::exists(settings.gameDirectory + "/maps"));
    CHECK(readFile(vmf) == bytes);
  }

  SECTION("friendly map names preserve safe game-mode prefixes without UUID suffixes")
  {
    const auto stem = GENERATE(
      QString{"surf_public map"},
      QString{"bhop_public+map"},
      QString{"kz_"} + QString(80, 'a'));
    auto root = QTemporaryDir{};
    REQUIRE(root.isValid());
    auto settings = SourceBuildSettings{};
    settings.bspTarget = SourceBspTarget::Css20;
    settings.gameDirectory = root.path() + "/game";
    settings.stagingDirectory = root.path() + "/staging";
    settings.vbsp = SOURCE_BUILD_TEST_TOOL_PATH;
    settings.vvis = settings.vbsp;
    settings.vrad = settings.vbsp;
    REQUIRE(QDir{}.mkpath(settings.gameDirectory));
    writeFile(settings.gameDirectory + "/gameinfo.txt", "success");
    const auto vmf = root.path() + '/' + stem + ".vmf";
    const auto bytes =
      QByteArray{"world { \"id\" \"1\" \"classname\" \"worldspawn\" }\n"};
    writeFile(vmf, bytes);
    auto build = SourceBuild{};
    auto finished = QSignalSpy{&build, &SourceBuild::finished};
    REQUIRE(build.start(vmf, settings, false));
    REQUIRE(finished.wait(10000));
    REQUIRE(finished[0][0].toBool());
    const auto bsp = finished[0][1].toString();
    const auto name = QFileInfo{bsp}.completeBaseName();
    const auto prefix = stem.section('_', 0, 0) + '_';
    CHECK(name.startsWith(prefix));
    CHECK(name == sourceBuildMapName(vmf));
    CHECK(name.size() <= 52);
    CHECK(QRegularExpression{"^[a-z0-9_]+$"}.match(name).hasMatch());
    CHECK(readFile(vmf) == bytes);
  }

  SECTION("strict leak input rejects malformed, nonfinite and excessive data")
  {
    auto root = QTemporaryDir{};
    REQUIRE(root.isValid());
    const auto path = root.path() + "/test.lin";
    auto error = QString{};
    CHECK_FALSE(validateSourceLeak(path, error));
    const auto invalid = GENERATE(
      QByteArray{},
      QByteArray{"0 0 0\n"},
      QByteArray{"0 0 0\n1 2\n"},
      QByteArray{"0 0 0\nnan 0 1\n"},
      QByteArray{"0 0 0\ninf 0 1\n"},
      QByteArray{"0 0 0\n1000001 0 1\n"},
      QByteArray{"0 0 0\n0 0 0\n"},
      QByteArray{"0 0 0\n1 2 3 extra\n"},
      QByteArray(4 * 1024 * 1024 + 1, '0'));
    writeFile(path, invalid);
    CHECK_FALSE(validateSourceLeak(path, error));
    CHECK_FALSE(error.isEmpty());
    auto tooMany = QByteArray{};
    for (auto i = 0; i < 65537; ++i)
    {
      tooMany += i % 2 ? "1 0 0\n" : "0 0 0\n";
    }
    writeFile(path, tooMany);
    CHECK_FALSE(validateSourceLeak(path, error));
    writeFile(path, "-1000000 0 0\n1000000 0 0\n-1000000 0 0\n1000000 0 0\n");
    CHECK_FALSE(validateSourceLeak(path, error));
    writeFile(path, "0 0 0\n128 -64 32\n");
    CHECK(validateSourceLeak(path, error));
  }

  SECTION("leak validation checks production pointfile smoothing and navigation")
  {
    using T = std::tuple<QByteArray, bool, bool>;
    const auto [contents, finiteDirections, accepted] = GENERATE(
      values<T>({
        {"0 0 0\n128 0 0\n0 0 0\n", false, false},
        {"0 0 0\n128 0 0\n0 0 0\n128 0 0\n", true, true},
        {"0 0 0\n128 0 0\n0 0 0\n128 0 0\n0 0 0\n", false, false},
        {"0 0 0\n0 0 0\n128 0 0\n", true, false},
        {"0 0 0\n128 0 0\n128 0 0\n", true, false},
        {"0 0 0\n128 0 0\n128 128 0\n0 0 0\n", true, true},
        {"0 0 0\n128 0 0\n256 0 0\n", true, true},
      }));
    CAPTURE(contents.constData());
    auto root = QTemporaryDir{};
    REQUIRE(root.isValid());
    const auto path = root.path() + "/staged.lin";
    writeFile(path, contents);

    // Load the actual owned file through the production parser, not a test
    // approximation of smoothPoints. Include both endpoints in both directions.
    auto stream = std::istringstream{readFile(path).toStdString()};
    auto result = mdl::loadPointFile(stream);
    REQUIRE(result.is_success());
    auto trace = std::move(result).value();
    const auto finiteDirection = [&] {
      const auto direction = trace.currentDirection();
      return std::isfinite(direction.x()) && std::isfinite(direction.y())
             && std::isfinite(direction.z()) && vm::squared_length(direction) > 0.0f;
    };
    auto allFinite = finiteDirection();
    while (trace.hasNextPoint())
    {
      trace.advance();
      allFinite = finiteDirection() && allFinite;
    }
    while (trace.hasPreviousPoint())
    {
      trace.retreat();
      allFinite = finiteDirection() && allFinite;
    }
    CHECK(allFinite == finiteDirections);

    auto error = QString{};
    CHECK(validateSourceLeak(path, error) == accepted);
    CHECK(error.isEmpty() == accepted);
  }

  SECTION("BSP target contract is explicit and generic does not infer compatibility")
  {
    auto root = QTemporaryDir{};
    REQUIRE(root.isValid());
    const auto path = root.path() + "/test.bsp";
    auto data = QByteArray(1036, '\0');
    data.replace(0, 4, "VBSP");
    data[4] = 25;
    writeFile(path, data);
    auto message = QString{};
    CHECK(SourceBuild::validateBsp(path, SourceBspTarget::Generic, message));
    CHECK(message.contains("compatibility unknown"));
    CHECK(SourceBuild::validateBsp(path, SourceBspTarget::Strata25, message));
    CHECK_FALSE(SourceBuild::validateBsp(path, SourceBspTarget::Css20, message));
    writeFile(path, data.left(1035));
    CHECK_FALSE(SourceBuild::validateBsp(path, SourceBspTarget::Generic, message));
  }

  SECTION("diagnostic parsing keeps indices distinct from VMF IDs")
  {
    const auto diagnostic =
      parseSourceBuildDiagnostic("Error: Entity 2, Brush 3 at (1.5, -2, 3e2)");
    REQUIRE(diagnostic.position.has_value());
    CHECK(*diagnostic.position == QVector3D{1.5f, -2, 300});
    CHECK(diagnostic.reference == "Entity 2, Brush 3");
    CHECK_FALSE(parseSourceBuildDiagnostic("WARNING: (nan 0 0)").position);
    CHECK_FALSE(parseSourceBuildDiagnostic("ERROR: (1e99 0 0)").position);
    for (const auto* line :
         {"Bounce 1 added RGB(12791, 14293, 11871)",
          "Bounce 2 added RGB (675, 589, 274)",
          "WARNING: average RGB(1, 2, 3)",
          "Statistics (1 2 3)"})
    {
      CAPTURE(line);
      CHECK_FALSE(parseSourceBuildDiagnostic(line).position);
    }
    const auto sunlight = parseSourceBuildDiagnostic("Sunlight at (0 0 2304) is dynamic");
    REQUIRE(sunlight.position);
    CHECK(*sunlight.position == QVector3D{0, 0, 2304});
    const auto mixed = parseSourceBuildDiagnostic("WARNING: RGB(1, 2, 3) at (4 5 6)");
    REQUIRE(mixed.position);
    CHECK(*mixed.position == QVector3D{4, 5, 6});
  }

  SECTION("dialog diagnostic link emits the actual navigation coordinate")
  {
    auto dialog = SourceBuildDialog{nullptr, "unused.vmf", false};
    auto* build = dialog.findChild<SourceBuild*>();
    auto* log = dialog.findChild<QTextBrowser*>("sourceBuildLog");
    REQUIRE(build);
    REQUIRE(log);
    auto navigation = QSignalSpy{&dialog, &SourceBuildDialog::navigateToPosition};
    emit build->diagnostic("WARNING: entity 2 at (128 -64 32)");
    CHECK(log->toHtml().contains("sourcebuild:0"));
    emit log->anchorClicked(QUrl{"sourcebuild:0"});
    REQUIRE(navigation.size() == 1);
    CHECK(navigation[0][0].value<QVector3D>() == QVector3D{128, -64, 32});
    emit log->anchorClicked(QUrl{"sourcebuild:999"});
    CHECK(navigation.size() == 1);
  }

  SECTION("missing compiler and unsaved input fail before staging")
  {
    auto build = SourceBuild{};
    auto finished = QSignalSpy{&build, &SourceBuild::finished};
    CHECK_FALSE(build.start("not-a-saved-map.vmf", SourceBuildSettings{}, false));
    REQUIRE(finished.size() == 1);
    CHECK_FALSE(finished[0][0].toBool());
    auto root = QTemporaryDir{};
    REQUIRE(root.isValid());
    const auto vmf = root.path() + "/saved.vmf";
    writeFile(vmf, "world {}");
    CHECK_FALSE(build.start(vmf, SourceBuildSettings{}, false));
    REQUIRE(finished.size() == 2);
    CHECK_FALSE(finished[1][0].toBool());
  }
}
} // namespace tb::ui

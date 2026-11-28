/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QLabel>
#include <QLineEdit>
#include <QMap>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardItemModel>
#include <QTemporaryDir>
#include <QTextBrowser>
#include <QTimer>
#include <QUuid>
#include <QVariant>

#include "SourceBuildTestTool.h"
#include "ui/SourceBuild.h"
#include "ui/SourceBuildDialog.h"
#include "ui/SourceToolInstaller.h"
#include "ui/WidgetShowObserver.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

namespace tb::ui
{
namespace
{
void writeFile(const QString& path, const QByteArray& bytes)
{
  REQUIRE(QDir{}.mkpath(QFileInfo{path}.absolutePath()));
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

// The runner redirects QSettings to an owned temporary INI directory. Preserve
// other tests' values as well; never use the operator's profile as a fixture.
class ScopedBuildSettings
{
private:
  QMap<QString, QVariant> m_previous;

public:
  ScopedBuildSettings()
  {
    auto prefs = QSettings{};
    prefs.beginGroup("SourceBroom/SourceBuild");
    for (const auto& key : prefs.allKeys())
    {
      m_previous.insert(key, prefs.value(key));
    }
    prefs.remove("");
  }
  ~ScopedBuildSettings()
  {
    auto prefs = QSettings{};
    prefs.beginGroup("SourceBroom/SourceBuild");
    prefs.remove("");
    for (auto it = m_previous.cbegin(); it != m_previous.cend(); ++it)
    {
      prefs.setValue(it.key(), it.value());
    }
  }
};

#ifdef Q_OS_WIN
const auto toolSuffix = QString{".exe"};
const auto cssBin = QString{"bin/x64"};
const auto momentumBin = QString{"bin/win64"};
const auto cssEngine = QString{"cstrike_win64.exe"};
#else
const auto toolSuffix = QString{};
const auto cssBin = QString{"bin/linux64"};
const auto momentumBin = QString{"bin/linux64"};
const auto cssEngine = QString{"cstrike_linux64"};
#endif

void copySetupTool(const QString& path)
{
  REQUIRE(QDir{}.mkpath(QFileInfo{path}.absolutePath()));
  REQUIRE(QFile::copy(SOURCE_BUILD_TEST_TOOL_PATH, path));
}

void createToolsPlusPlus(const QString& directory)
{
  for (const auto& name : {"vbsp++", "vvis++", "vrad++"})
  {
    copySetupTool(directory + "/" + name + toolSuffix);
  }
}

struct ScopedFileDialogs
{
  const bool previous = QApplication::testAttribute(Qt::AA_DontUseNativeDialogs);
  ScopedFileDialogs() { QApplication::setAttribute(Qt::AA_DontUseNativeDialogs, true); }
  ~ScopedFileDialogs()
  {
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs, previous);
  }
};

void createSetupGame(const QString& gameDirectory, const QString& bin)
{
  const auto root = QFileInfo{gameDirectory}.dir().absolutePath();
  writeFile(gameDirectory + "/gameinfo.txt", "success");
  for (const auto& name : {"vbsp", "vvis", "vrad"})
  {
    copySetupTool(root + "/" + bin + "/" + name + toolSuffix);
  }
  copySetupTool(
    root + "/"
    + (gameDirectory.endsWith("/momentum") ? momentumBin + "/momentum" + toolSuffix : cssEngine));
}
} // namespace

TEST_CASE(
  "Source compile form automatically uses discovered tools without misleading folder "
  "wording")
{
  const auto manual = GENERATE(false, true);
  auto root = QTemporaryDir{};
  REQUIRE(root.isValid());
  auto preferences = ScopedBuildSettings{};
  const auto game = root.path() + "/CSS/cstrike";
  createSetupGame(game, cssBin);
  const auto install = QFileInfo{game}.dir().absolutePath();
  for (const auto* name : {"vbsp", "vvis", "vrad"})
  {
    REQUIRE(QFile::remove(install + "/" + cssBin + "/" + name + toolSuffix));
  }
  const auto tools = install + "/tools++_windows";
  createToolsPlusPlus(tools);
  if (manual)
  {
    auto settings = sourceBuildSettingsForGameDirectory(game);
    settings.compilerFamily = 0;
    settings.vbsp = root.path() + "/deliberate manual draft";
    saveSourceBuildSettings(settings, game);
  }
  const auto keys = QSettings{}.allKeys();
  const auto vmf = root.path() + "/testmap.vmf";
  writeFile(vmf, "world { \"id\" \"1\" }\n");
  auto dialog = SourceBuildDialog{nullptr, vmf, false, game};
  auto* family = dialog.findChild<QComboBox*>("sourceBuildCompilerFamily");
  auto* use = dialog.findChild<QPushButton*>("sourceBuildDownloadTools");
  auto* status = dialog.findChild<QLabel*>("sourceBuildSetupStatus");
  REQUIRE(family);
  REQUIRE(use);
  REQUIRE(status);
  CHECK(family->currentIndex() == (manual ? 0 : 2));
  if (manual)
  {
    CHECK(dialog.findChild<QLineEdit*>("sourceBuildVbsp")
            ->text()
            .endsWith("deliberate manual draft"));
    CHECK(use->text() == "Use Tools++");
    use->click();
  }
  CHECK(family->currentIndex() == 2);
  CHECK(use->text() == "Tools++ ready");
  CHECK_FALSE(use->isEnabled());
  CHECK(use->toolTip().contains(tools));
  CHECK(
    dialog.findChild<QLineEdit*>("sourceBuildVbsp")->text()
    == tools + "/vbsp++" + toolSuffix);
  CHECK(status->text().contains("Ready to build"));
  CHECK_FALSE(status->text().contains('\n'));
  CHECK_FALSE(status->toolTip().isEmpty());
  CHECK_FALSE(dialog.findChild<QLineEdit*>("sourceBuildVmfFile")->toolTip().isEmpty());
  auto* bspArgs = dialog.findChild<QPlainTextEdit*>("sourceBuildVbspArguments");
  auto* visArgs = dialog.findChild<QPlainTextEdit*>("sourceBuildVvisArguments");
  auto* radArgs = dialog.findChild<QPlainTextEdit*>("sourceBuildVradArguments");
  REQUIRE(bspArgs);
  REQUIRE(visArgs);
  REQUIRE(radArgs);
  const auto bspDraft = QString{"-owned-bsp\nquoted value"};
  const auto visDraft = QString{"-owned-vis"};
  const auto radDraft = QString{"-cpu\n-owned-rad"};
  bspArgs->setPlainText(bspDraft);
  visArgs->setPlainText(visDraft);
  radArgs->setPlainText(radDraft);
  family->setCurrentIndex(0);
  REQUIRE(use->isEnabled());
  use->click();
  CHECK(bspArgs->toPlainText() == bspDraft);
  CHECK(visArgs->toPlainText() == visDraft);
  CHECK(radArgs->toPlainText() == radDraft);
  auto* bspPath = dialog.findChild<QLineEdit*>("sourceBuildVbsp");
  bspPath->setText(root.path() + "/manual path edit");
  CHECK(family->currentIndex() == 0);
  CHECK(use->text() == "Use Tools++");
  REQUIRE(use->isEnabled());
  use->click();
  CHECK(family->currentIndex() == 2);
  CHECK(use->text() == "Tools++ ready");
  CHECK(bspPath->text() == tools + "/vbsp++" + toolSuffix);
  CHECK(bspArgs->toPlainText() == bspDraft);
  CHECK(visArgs->toPlainText() == visDraft);
  CHECK(radArgs->toPlainText() == radDraft);
  CHECK_FALSE(dialog.findChild<SourceBuild*>()->running());
  CHECK_FALSE(QFileInfo::exists(game + "/calls.txt"));
  CHECK_FALSE(QFileInfo::exists(game + "/maps"));
  CHECK(QSettings{}.allKeys() == keys);
}

TEST_CASE("Source build output controls expose game default and custom delivery")
{
  auto root = QTemporaryDir{};
  REQUIRE(root.isValid());
  auto preferences = ScopedBuildSettings{};
  const auto game = root.path() + "/css/cstrike";
  createSetupGame(game, cssBin);
  auto settings = sourceBuildSettingsForGameDirectory(game);
  settings.stagingDirectory = root.path() + "/staging";
  saveSourceBuildSettings(settings, game);
  const auto vmf = root.path() + "/testmap.vmf";
  const auto bytes = QByteArray{"world { \"id\" \"1\" }\n"};
  writeFile(vmf, bytes);
  auto dialog = SourceBuildDialog{nullptr, vmf, false, game};
  auto* mode = dialog.findChild<QComboBox*>("sourceBuildOutputMode");
  auto* folder = dialog.findChild<QLineEdit*>("sourceBuildOutputDirectory");
  auto* planned = dialog.findChild<QLineEdit*>("sourceBuildOutputPath");
  auto* last = dialog.findChild<QLineEdit*>("sourceBuildLastOutput");
  auto* open = dialog.findChild<QPushButton*>("sourceBuildOpenOutputFolder");
  auto* button = dialog.findChild<QPushButton*>("sourceBuildButton");
  auto* build = dialog.findChild<SourceBuild*>();
  auto* log = dialog.findChild<QTextBrowser*>("sourceBuildLog");
  REQUIRE(log);
  CHECK(
    log->font().family() == QFontDatabase::systemFont(QFontDatabase::FixedFont).family());
  REQUIRE(mode);
  REQUIRE(folder);
  REQUIRE(planned);
  REQUIRE(last);
  REQUIRE(open);
  REQUIRE(button);
  REQUIRE(build);
  CHECK(mode->currentIndex() == 0);
  CHECK(folder->isReadOnly());
  CHECK(planned->text() == game + "/maps/testmap.bsp");
  CHECK_FALSE(open->isEnabled());
  mode->setCurrentIndex(1);
  const auto custom = root.path() + "/chosen outputs";
  folder->setText(custom);
  CHECK_FALSE(folder->isReadOnly());
  CHECK(planned->text() == custom + "/testmap.bsp");
  CHECK(button->isEnabled());
  auto finished = QSignalSpy{build, &SourceBuild::finished};
  button->click();
  CHECK_FALSE(folder->isEnabled());
  REQUIRE(finished.wait(10000));
  REQUIRE(finished[0][0].toBool());
  CHECK(folder->isEnabled());
  CHECK(last->text() == custom + "/testmap.bsp");
  CHECK(open->isEnabled());
  CHECK(readFile(vmf) == bytes);
  CHECK_FALSE(QFileInfo::exists(game + "/maps"));
  CHECK(loadSourceBuildSettings(game).outputDirectory == custom);
  CHECK(
    loadSourceBuildSettings(root.path() + "/other/cstrike").outputDirectory.isEmpty());
  auto consentCount = 0;
  auto defaultNo = false;
  auto refusal = WidgetShowObserver<QMessageBox>{[&](QMessageBox& box) {
    ++consentCount;
    defaultNo = box.defaultButton() == box.button(QMessageBox::No);
    CHECK(box.icon() == QMessageBox::Question);
    CHECK(box.text().contains("Rebuild from the currently saved VMF"));
    CHECK(box.text().contains("kept unless the new build succeeds"));
    CHECK_FALSE(box.text().contains("Your VMF is not changed"));
    CHECK_FALSE(box.text().contains("Failed compilation"));
    box.button(QMessageBox::No)->click();
  }};
  button->click();
  CHECK(refusal.observed());
  CHECK(consentCount == 1);
  CHECK(defaultNo);
  CHECK(finished.size() == 1);
  CHECK(SourceBuild::isSourceBsp(last->text()));
  const auto firstStage = build->retainedBuildDirectory();
  const auto edited = QByteArray{
    "// current saved revision\nworld { \"id\" \"1\" \"mapversion\" \"2\" }\n"};
  writeFile(vmf, edited);
  auto approval = WidgetShowObserver<QMessageBox>{
    [&](QMessageBox& box) { box.button(QMessageBox::Yes)->click(); }};
  button->click();
  CHECK(approval.observed());
  REQUIRE(finished.wait(10000));
  REQUIRE(finished.size() == 2);
  CHECK(finished[1][0].toBool());
  CHECK(build->retainedBuildDirectory() != firstStage);
  CHECK(readFile(build->retainedBuildDirectory() + "/testmap.vmf") == edited);
  CHECK(readFile(vmf) == edited);
  auto changed = false;
  auto changedConsent = WidgetShowObserver<QMessageBox>{[&](QMessageBox& box) {
    auto file = QFile{custom + "/testmap.bsp"};
    const auto replacement = QByteArray{"changed while confirmation was open"};
    changed =
      file.open(QIODevice::WriteOnly) && file.write(replacement) == replacement.size();
    file.close();
    box.button(QMessageBox::Yes)->click();
  }};
  button->click();
  CHECK(changed);
  CHECK(changedConsent.observed());
  REQUIRE(finished.size() == 3);
  CHECK_FALSE(finished[2][0].toBool());
  CHECK(readFile(custom + "/testmap.bsp") == "changed while confirmation was open");
  CHECK(readFile(game + "/calls.txt").count("-game") == 6);
  CHECK(loadSourceBuildSettings(game).approvedOutputs.empty());
  auto reopened = SourceBuildDialog{nullptr, vmf, false, game};
  CHECK(reopened.findChild<QComboBox*>("sourceBuildOutputMode")->currentIndex() == 1);
  CHECK(reopened.findChild<QLineEdit*>("sourceBuildOutputDirectory")->text() == custom);
}

TEST_CASE(
  "Runtime game selection is separate from editor content",
  "[MappingUsability][SourceBuildSetup]")
{
  const auto owned = QTemporaryDir{};
  REQUIRE(owned.isValid());
  auto preferences = ScopedBuildSettings{};
  const auto momentum = owned.path() + "/momentum-install/momentum";
  const auto css = owned.path() + "/css-install/cstrike";
  createSetupGame(momentum, momentumBin);
  createSetupGame(css, cssBin);
  const auto vmf = owned.path() + "/owned.vmf";
  writeFile(vmf, "world { id 1 classname worldspawn }\n");
  auto dialog = SourceBuildDialog{nullptr, vmf, false, momentum};
  auto* game = dialog.findChild<QLineEdit*>("sourceBuildGameDirectory");
  auto* target = dialog.findChild<QComboBox*>("sourceBuildTarget");
  auto* family = dialog.findChild<QComboBox*>("sourceBuildCompilerFamily");
  auto* adopt = dialog.findChild<QPushButton*>("sourceBuildAdoptGame");
  auto* chooseTools = dialog.findChild<QPushButton*>("sourceBuildChooseToolsPlusPlus");
  auto* advanced = dialog.findChild<QScrollArea*>("sourceBuildSettingsScroll");
  REQUIRE(game);
  REQUIRE(target);
  REQUIRE(family);
  REQUIRE(adopt);
  REQUIRE(chooseTools);
  REQUIRE(advanced);
  CHECK_FALSE(advanced->isAncestorOf(game));
  CHECK(target->currentIndex() == int(SourceBspTarget::Strata25));
  game->setText(css);
  adopt->click();
  CHECK(game->text() == css);
  CHECK(target->currentIndex() == int(SourceBspTarget::Css20));
  CHECK(family->currentIndex() == 1);
  const auto expected = sourceBuildSettingsForGameDirectory(css);
  CHECK(dialog.findChild<QLineEdit*>("sourceBuildVbsp")->text() == expected.vbsp);
  CHECK(dialog.findChild<QLineEdit*>("sourceBuildEngine")->text() == expected.engine);
  game->setText(momentum);
  adopt->click();
  CHECK(target->currentIndex() == int(SourceBspTarget::Strata25));
  CHECK(
    dialog.findChild<QLineEdit*>("sourceBuildVbsp")->text()
    == sourceBuildSettingsForGameDirectory(momentum).vbsp);
  // Persisted runtime B remains separate from document-content scope A on reopen.
  saveSourceBuildSettings(expected, momentum);
  auto reopened = SourceBuildDialog{nullptr, vmf, false, momentum};
  auto* reopenedFamily = reopened.findChild<QComboBox*>("sourceBuildCompilerFamily");
  REQUIRE(reopenedFamily);
  CHECK(reopened.findChild<QLineEdit*>("sourceBuildGameDirectory")->text() == css);
  CHECK(reopened.findChild<QLabel*>("sourceBuildSelectedGame")->toolTip().contains(css));
  reopenedFamily->setCurrentIndex(0);
  reopenedFamily->setCurrentIndex(1);
  CHECK(reopened.findChild<QLineEdit*>("sourceBuildVbsp")->text() == expected.vbsp);
  reopened.findChild<QPushButton*>("sourceBuildDetectButton")->click();
  CHECK(reopened.findChild<QLineEdit*>("sourceBuildEngine")->text() == expected.engine);
  CHECK(
    reopened.findChild<QComboBox*>("sourceBuildTarget")->currentIndex()
    == int(SourceBspTarget::Css20));
  saveSourceBuildSettings(sourceBuildSettingsForGameDirectory(momentum), css);
  auto momentumReopened = SourceBuildDialog{nullptr, vmf, false, css};
  auto* momentumFamily =
    momentumReopened.findChild<QComboBox*>("sourceBuildCompilerFamily");
  REQUIRE(momentumFamily);
  CHECK(momentumReopened.findChild<QLabel*>("sourceBuildSelectedGame")
          ->toolTip()
          .contains(momentum));
  CHECK_FALSE(
    qobject_cast<QStandardItemModel*>(momentumFamily->model())->item(2)->isEnabled());
  momentumFamily->setCurrentIndex(0);
  momentumFamily->setCurrentIndex(1);
  CHECK(
    momentumReopened.findChild<QLineEdit*>("sourceBuildVbsp")->text()
    == sourceBuildSettingsForGameDirectory(momentum).vbsp);
  CHECK(
    momentumReopened.findChild<QComboBox*>("sourceBuildTarget")->currentIndex()
    == int(SourceBspTarget::Strata25));

  // A recognized CSS runtime does not require stock SDK tools before adoption.
  const auto noStock = owned.path() + "/css-no-stock/cstrike";
  writeFile(noStock + "/gameinfo.txt", "success");
  copySetupTool(QFileInfo{noStock}.dir().absolutePath() + "/" + cssEngine);
  game->setText(noStock);
  adopt->click();
  CHECK(target->currentIndex() == int(SourceBspTarget::Css20));
  CHECK(
    dialog.findChild<QLineEdit*>("sourceBuildEngine")->text()
    == sourceBuildSettingsForGameDirectory(noStock).engine);
  CHECK_FALSE(qobject_cast<QStandardItemModel*>(family->model())->item(1)->isEnabled());
  family->setCurrentIndex(0);
  auto* vbsp = dialog.findChild<QLineEdit*>("sourceBuildVbsp");
  REQUIRE(vbsp);
  vbsp->setText(expected.vbsp);
  const auto external = owned.path() + "/explicit-tools";
  createToolsPlusPlus(external);
  auto fileDialogs = ScopedFileDialogs{};
  auto choosers = 0;
  auto chooserObserver = WidgetShowObserver<QFileDialog>{[&](auto& chooser) {
    ++choosers;
    CHECK(chooser.isVisible());
    chooser.setDirectory(external);
    chooser.selectFile(external);
    static_cast<QDialog&>(chooser).done(QDialog::Accepted);
  }};
  QTimer::singleShot(5000, &dialog, [] {
    if (auto* chooser = qobject_cast<QFileDialog*>(QApplication::activeModalWidget()))
    {
      chooser->reject();
    }
  });
  chooseTools->click();
  CHECK(choosers == 1);
  CHECK(family->currentIndex() == 2);
  CHECK(vbsp->text() == external + "/vbsp++" + toolSuffix);
  auto* extra = dialog.findChild<QPlainTextEdit*>("sourceBuildVbspArguments");
  REQUIRE(extra);
  extra->setPlainText("-owned-tools-draft");
  family->setCurrentIndex(0);
  CHECK(vbsp->text() == expected.vbsp);
  family->setCurrentIndex(2);
  CHECK(vbsp->text() == external + "/vbsp++" + toolSuffix);
  CHECK(extra->toPlainText() == "-owned-tools-draft");
  CHECK(readFile(vmf) == "world { id 1 classname worldspawn }\n");
}

TEST_CASE(
  "Momentum can explicitly choose Tools++ BSP20 without claiming BSP25",
  "[SourceBuildSetup][MaterialLibraries]")
{
  auto prefs = ScopedBuildSettings{};
  auto owned = QTemporaryDir{};
  REQUIRE(owned.isValid());
  const auto momentum = owned.path() + "/momentum-install/momentum";
  const auto root = QFileInfo{momentum}.dir().absolutePath();
  createSetupGame(momentum, momentumBin);
  const auto external = root + "/tools++_windows";
  createToolsPlusPlus(external);
  const auto vmf = owned.path() + "/legacy.vmf";
  writeFile(vmf, "world { id 1 classname worldspawn }\n");
  auto settings = sourceBuildSettingsForGameDirectory(momentum);
  CHECK(settings.bspTarget == SourceBspTarget::Strata25);
  CHECK_FALSE(sourceBuildToolsPlusPlusSettings(settings, {external}));
  settings.allowLegacyBsp20 = true;
  CHECK_FALSE(
    sourceBuildToolsPlusPlusSettings(settings, {external})); // never a BSP25 tool
  settings.bspTarget = SourceBspTarget::Css20;
  auto tools = sourceBuildToolsPlusPlusSettings(settings, {external});
  REQUIRE(tools);
  CHECK(tools->compilerFamily == 2);
  CHECK(tools->bspTarget == SourceBspTarget::Css20);
  CHECK(tools->gameDirectory == momentum);
  CHECK(tools->engine == settings.engine);
  CHECK(sourceBuildCompilerFamily(*tools) == 2);
  CHECK(sourceBuildSetupProblems(*tools, false).isEmpty());
  tools->allowLegacyBsp20 = false;
  CHECK_FALSE(sourceBuildSetupProblems(*tools, false).isEmpty());
  tools->allowLegacyBsp20 = true;
  saveSourceBuildSettings(*tools, momentum);
  CHECK(loadSourceBuildSettings(momentum).allowLegacyBsp20);
  auto dialog = SourceBuildDialog{nullptr, vmf, false, momentum};
  auto* family = dialog.findChild<QComboBox*>("sourceBuildCompilerFamily");
  auto* target = dialog.findChild<QComboBox*>("sourceBuildTarget");
  auto* legacy = dialog.findChild<QCheckBox*>("sourceBuildAllowLegacyBsp20");
  REQUIRE(family);
  REQUIRE(target);
  REQUIRE(legacy);
  CHECK(legacy->isChecked());
  CHECK(family->currentIndex() == 2);
  CHECK(target->currentIndex() == int(SourceBspTarget::Css20));
  family->setCurrentIndex(1);
  CHECK(target->currentIndex() == int(SourceBspTarget::Strata25));
  family->setCurrentIndex(2);
  CHECK(target->currentIndex() == int(SourceBspTarget::Css20));
  legacy->setChecked(false);
  CHECK(family->currentIndex() == 1);
  CHECK(target->currentIndex() == int(SourceBspTarget::Strata25));
  CHECK_FALSE(qobject_cast<QStandardItemModel*>(family->model())->item(2)->isEnabled());
  legacy->setChecked(true);
  CHECK(qobject_cast<QStandardItemModel*>(family->model())->item(2)->isEnabled());
  family->setCurrentIndex(2);
  CHECK(target->currentIndex() == int(SourceBspTarget::Css20));
  CHECK(dialog.findChild<QLineEdit*>("sourceBuildGameDirectory")->text() == momentum);
  CHECK(dialog.findChild<QLineEdit*>("sourceBuildVbsp")->text() == tools->vbsp);
  CHECK(readFile(vmf) == "world { id 1 classname worldspawn }\n");
}

TEST_CASE(
  "Source Tools++ native discovery and download require no compiler file picker",
  "[SourceBuildSetup]")
{
  const auto owned = QTemporaryDir{};
  REQUIRE(owned.isValid());
  auto prefs = ScopedBuildSettings{};
  const auto game = owned.path() + "/install/cstrike";
  createSetupGame(game, cssBin);
  const auto root = QFileInfo{game}.dir().absolutePath();
  const auto tools = root + "/tools++_linux";
  createToolsPlusPlus(tools);
  auto settings = sourceBuildSettingsForGameDirectory(game);
  auto found = sourceBuildToolsPlusPlusSettings(settings, {root});
  REQUIRE(found);
  CHECK(found->vbsp == tools + "/vbsp++" + toolSuffix);
  auto dialog = SourceBuildDialog{nullptr, owned.path() + "/map.vmf", false, game};
  auto* download = dialog.findChild<QPushButton*>("sourceBuildDownloadTools");
  auto* downloader = dialog.findChild<SourceToolDownloader*>();
  auto* family = dialog.findChild<QComboBox*>("sourceBuildCompilerFamily");
  auto* advanced = dialog.findChild<QScrollArea*>("sourceBuildSettingsScroll");
  REQUIRE(download);
  REQUIRE(downloader);
  REQUIRE(family);
  REQUIRE(advanced);
  CHECK(advanced->isAncestorOf(
    dialog.findChild<QPushButton*>("sourceBuildChooseToolsPlusPlus")));
  auto fileDialogs = 0;
  auto observer = WidgetShowObserver<QFileDialog>{[&](auto& picker) {
    ++fileDialogs;
    picker.reject();
  }};
  download->click();
  CHECK(fileDialogs == 0);
  CHECK_FALSE(downloader->running());
  CHECK(family->currentIndex() == 2);
  CHECK(dialog.findChild<QLineEdit*>("sourceBuildVbsp")->text() == found->vbsp);
  family->setCurrentIndex(1);
  CHECK(dialog.findChild<QLineEdit*>("sourceBuildVbsp")->text() == settings.vbsp);
}

TEST_CASE(
  "Source Tools++ download consent defaults to No and does not change tools",
  "[SourceBuildSetup]")
{
  if (!sourceToolsDownloadSupported())
    return;
  struct ApplicationScope
  {
    QString previous = QCoreApplication::applicationName();
    ApplicationScope()
    {
      QCoreApplication::setApplicationName(
        "SourceTools-" + QUuid::createUuid().toString(QUuid::Id128));
    }
    ~ApplicationScope() { QCoreApplication::setApplicationName(previous); }
  } applicationScope;
  const auto owned = QTemporaryDir{};
  REQUIRE(owned.isValid());
  auto prefs = ScopedBuildSettings{};
  const auto game = owned.path() + "/install/cstrike";
  createSetupGame(game, cssBin);
  const auto settings = sourceBuildSettingsForGameDirectory(game);
  auto dialog = SourceBuildDialog{nullptr, owned.path() + "/map.vmf", false, game};
  auto* download = dialog.findChild<QPushButton*>("sourceBuildDownloadTools");
  auto* downloader = dialog.findChild<SourceToolDownloader*>();
  REQUIRE(download);
  REQUIRE(downloader);
  auto seen = false;
  auto defaultNo = false;
  auto observer = WidgetShowObserver<QMessageBox>{[&](auto& question) {
    seen = true;
    defaultNo = question.defaultButton() == question.button(QMessageBox::No);
    question.done(QMessageBox::No);
  }};
  download->click();
  CHECK(seen);
  CHECK(defaultNo);
  CHECK_FALSE(downloader->running());
  CHECK_FALSE(QFileInfo::exists(sourceToolsInstallDirectory()));
  CHECK(dialog.findChild<QLineEdit*>("sourceBuildVbsp")->text() == settings.vbsp);
  CHECK(dialog.findChild<QComboBox*>("sourceBuildCompilerFamily")->currentIndex() == 1);
  CHECK(dialog.findChild<QPushButton*>("sourceBuildCancelDownload")->isHidden());
  CHECK_FALSE(loadSourceBuildSettings(game).compilerFamily == 2);
  auto* runtime = dialog.findChild<QLineEdit*>("sourceBuildGameDirectory");
  auto* legacy = dialog.findChild<QCheckBox*>("sourceBuildAllowLegacyBsp20");
  REQUIRE(runtime);
  REQUIRE(legacy);
  const auto momentum = owned.path() + "/momentum-install/momentum";
  createSetupGame(momentum, momentumBin);
  runtime->setText(momentum);
  CHECK_FALSE(download->isEnabled());
  seen = false;
  download->click();
  CHECK_FALSE(seen); // No consent or network for an incompatible runtime.
  CHECK_FALSE(downloader->running());
  legacy->setChecked(true);
  CHECK(download->isEnabled());
  legacy->setChecked(false);
  CHECK_FALSE(download->isEnabled());
  runtime->setText(owned.path() + "/unknown");
  CHECK_FALSE(download->isEnabled());
  runtime->setText(game);
  CHECK(download->isEnabled());
}

TEST_CASE("Source build managed stock options", "[SourceBuildSetup]")
{
  auto vis = QStringList{"-unknown", "path with spaces", "-FAST", "-fast"};
  auto rad = QStringList{"-threads", "2", "-fast", "-final", "-final"};
  const auto parsed = parseSourceBuildOptions(vis, rad);
  CHECK(parsed.custom);
  CHECK(parsed.fastVisibility);
  CHECK(parsed.fastLighting);
  CHECK(parsed.finalLighting);
  mergeSourceBuildOptions(vis, rad, {true, false, true, false});
  CHECK(vis == QStringList{"-unknown", "path with spaces", "-fast"});
  CHECK(rad == QStringList{"-threads", "2", "-final"});
  CHECK_FALSE(parseSourceBuildOptions(vis, rad).custom);
  mergeSourceBuildOptions(vis, rad, {true, false, true, false});
  CHECK(rad == QStringList{"-threads", "2", "-final"});
  auto settings = SourceBuildSettings{};
  settings.gameDirectory = "/game with spaces";
  settings.vvisArguments = vis;
  settings.vradArguments = rad;
  const auto command =
    SourceBuild::compilerCommand(settings, 2, "/staging path/input.vmf");
  CHECK(
    command.arguments
    == QStringList{
      "-threads",
      "2",
      "-final",
      "-game",
      "/game with spaces",
      "/staging path/input.bsp"});
  settings.vbspArguments = {"-lights", "/lights path/custom.rad"};
  settings.vvisArguments = {"-threads", "2"};
  CHECK_FALSE(sourceBuildSetupProblems(settings, false).join('\n').contains("operand"));
  mergeSourceBuildOptions(vis, rad, {});
  CHECK(vis == QStringList{"-unknown", "path with spaces"});
  CHECK(rad == QStringList{"-threads", "2"});
  for (const auto& operand :
       {QString{"-GAME"},
        QString{"-game=/other"},
        QString{"/other/map.vmf"},
        QString{"map.bsp"}})
  {
    settings.vbspArguments = {operand};
    CHECK(
      sourceBuildSetupProblems(settings, false).join('\n').contains("pipeline-owned"));
  }
}

TEST_CASE("Source build automatic setup", "[SourceBuildSetup]")
{
  auto root = QTemporaryDir{};
  REQUIRE(root.isValid());
  auto scopedSettings = ScopedBuildSettings{};
  const auto css =
    root.path()
    + QString::fromUtf8("/Steam library \xE6\xB8\xAC\xE8\xA9\xA6/CSS/cstrike");
  const auto momentum = root.path() + "/another library/Momentum/momentum";

  SECTION("Tools++ requires a complete single-folder set and preserves the game contract")
  {
    createSetupGame(css, cssBin);
    auto base = sourceBuildSettingsForGameDirectory(css);
    base.vbspArguments = {"-native-only"};
    base.vvisArguments = {"-another-native-only"};
    base.vradArguments = {"-cpu", "-final"};
    const auto external =
      root.path() + QString::fromUtf8("/External \xE6\xB8\xAC\xE8\xA9\xA6");
    const auto tools = external + "/tools++_windows";
    const auto other = root.path() + "/different tools";
    copySetupTool(tools + "/vbsp++" + toolSuffix);
    copySetupTool(tools + "/vvis++" + toolSuffix);
    copySetupTool(other + "/vrad++" + toolSuffix);
    CHECK_FALSE(sourceBuildToolsPlusPlusSettings(base, {external, other}));
    copySetupTool(tools + "/vrad++" + toolSuffix);
    const auto keysBefore = QSettings{}.allKeys();
    const auto found = sourceBuildToolsPlusPlusSettings(base, {external});
    REQUIRE(found);
    CHECK(found->vbsp == tools + "/vbsp++" + toolSuffix);
    CHECK(found->vvis == tools + "/vvis++" + toolSuffix);
    CHECK(found->vrad == tools + "/vrad++" + toolSuffix);
    CHECK(found->vbspArguments.isEmpty());
    CHECK(found->vvisArguments.isEmpty());
    CHECK(found->vradArguments == QStringList{"-cpu"});
    CHECK(found->bspTarget == SourceBspTarget::Css20);
    CHECK(found->gameDirectory == base.gameDirectory);
    CHECK(found->engine == base.engine);
    CHECK(found->engineWorkingDirectory == base.engineWorkingDirectory);
    CHECK(found->mapsDirectory == base.mapsDirectory);
    CHECK(found->stagingDirectory == base.stagingDirectory);
    CHECK(found->launchArguments == base.launchArguments);
    CHECK(QSettings{}.allKeys() == keysBefore);
    CHECK_FALSE(QFileInfo::exists(momentum + "/calls.txt"));
    CHECK_FALSE(QFileInfo::exists(momentum + "/maps"));
    CHECK_FALSE(sourceBuildToolsPlusPlusSettings(base, {"relative/tools"}));
  }

  SECTION(
    "compiler choice switches only tools and persists in existing per-game profiles")
  {
    createSetupGame(css, cssBin);
    const auto tools = QFileInfo{css}.dir().absolutePath() + "/tools++_windows";
    createToolsPlusPlus(tools);
    const auto keysBefore = QSettings{}.allKeys();
    auto dialog = SourceBuildDialog{nullptr, root.path() + "/original.vmf", false, css};
    auto* choice = dialog.findChild<QComboBox*>("sourceBuildCompilerFamily");
    auto* target = dialog.findChild<QComboBox*>("sourceBuildTarget");
    auto* game = dialog.findChild<QLineEdit*>("sourceBuildGameDirectory");
    auto* engine = dialog.findChild<QLineEdit*>("sourceBuildEngine");
    auto* vbsp = dialog.findChild<QLineEdit*>("sourceBuildVbsp");
    auto* child = dialog.findChild<SourceBuild*>();
    REQUIRE(choice);
    REQUIRE(target);
    REQUIRE(game);
    REQUIRE(engine);
    REQUIRE(vbsp);
    REQUIRE(child);
    auto finished = QSignalSpy{child, &SourceBuild::finished};
    const auto runtime = engine->text();
    CHECK(choice->currentIndex() == 1);
    REQUIRE(dialog.findChild<QScrollArea*>("sourceBuildSettingsScroll"));
    CHECK(dialog.minimumSizeHint().height() < 800);
    choice->setCurrentIndex(2);
    CHECK(vbsp->text() == tools + "/vbsp++" + toolSuffix);
    auto* vradArguments = dialog.findChild<QPlainTextEdit*>("sourceBuildVradArguments");
    REQUIRE(vradArguments);
    CHECK(vradArguments->toPlainText() == "-cpu");
    CHECK(target->currentIndex() == static_cast<int>(SourceBspTarget::Css20));
    CHECK(game->text() == css);
    CHECK(engine->text() == runtime);
    choice->setCurrentIndex(1);
    CHECK(vbsp->text() == sourceBuildSettingsForGameDirectory(css).vbsp);
    CHECK(vradArguments->toPlainText().isEmpty());
    CHECK(engine->text() == runtime);
    CHECK_FALSE(child->running());
    CHECK(finished.isEmpty());
    CHECK(QSettings{}.allKeys() == keysBefore);
    CHECK_FALSE(QFileInfo::exists(css + "/calls.txt"));
    auto selected =
      sourceBuildToolsPlusPlusSettings(sourceBuildSettingsForGameDirectory(css));
    REQUIRE(selected);
    saveSourceBuildSettings(*selected);
    CHECK(loadSourceBuildSettings(css).vbsp == selected->vbsp);
    CHECK(loadSourceBuildSettings(css).bspTarget == SourceBspTarget::Css20);
  }

  SECTION(
    "Tools++ uses the staged pipeline and cannot bypass a Strata BSP version mismatch")
  {
    const auto tools = root.path() + "/external tools";
    createToolsPlusPlus(tools);
    for (const auto strata : {false, true})
    {
      const auto game = root.path() + (strata ? "/Momentum/momentum" : "/CSS/cstrike");
      createSetupGame(game, strata ? momentumBin : cssBin);
      auto selected =
        std::optional<SourceBuildSettings>{sourceBuildSettingsForGameDirectory(game)};
      if (strata)
      {
        CHECK_FALSE(sourceBuildToolsPlusPlusSettings(*selected, {tools}));
        // Explicit manual overrides still cannot bypass staged BSP validation.
        selected->compilerFamily = 0;
        selected->vbsp = tools + "/vbsp++" + toolSuffix;
        selected->vvis = tools + "/vvis++" + toolSuffix;
        selected->vrad = tools + "/vrad++" + toolSuffix;
      }
      else
      {
        selected = sourceBuildToolsPlusPlusSettings(*selected, {tools});
        REQUIRE(selected);
      }
      selected->stagingDirectory = root.path() + "/owned staged builds";
      const auto vmf = root.path() + (strata ? "/strata input.vmf" : "/css input.vmf");
      const auto original =
        QByteArray{"world { \"id\" \"1\" \"classname\" \"worldspawn\" }\n"};
      writeFile(vmf, original);
      auto build = SourceBuild{};
      auto finished = QSignalSpy{&build, &SourceBuild::finished};
      REQUIRE(build.start(vmf, *selected, false));
      REQUIRE(finished.wait(10000));
      REQUIRE(finished[0][0].toBool() == !strata); // Synthetic tool always emits BSP20.
      CHECK(readFile(game + "/calls.txt").count("-game") == (strata ? 1 : 3));
      CHECK(readFile(vmf) == original);
      CHECK(QFileInfo::exists(game + "/maps") == !strata);
    }
  }

  SECTION("known game layouts use a complete matching toolset without writing files")
  {
    createSetupGame(css, cssBin);
    createSetupGame(momentum, momentumBin);
    const auto settings = sourceBuildSettingsForGameDirectory(css);
    CHECK(settings.gameDirectory == css);
    CHECK(settings.bspTarget == SourceBspTarget::Css20);
    CHECK(settings.vbsp.endsWith(cssBin + "/vbsp" + toolSuffix));
    CHECK(settings.vradArguments.isEmpty()); // Stock VRAD must not receive Tools++ -cpu.
    CHECK(settings.engine.endsWith(cssEngine));
    CHECK(sourceBuildSetupProblems(settings, true).isEmpty());
    CHECK_FALSE(QFileInfo::exists(settings.mapsDirectory));
    CHECK_FALSE(QFileInfo::exists(css + "/calls.txt"));
    const auto mom = sourceBuildSettingsForGameDirectory(momentum);
    CHECK(mom.bspTarget == SourceBspTarget::Strata25);
    CHECK(mom.vbsp.endsWith(momentumBin + "/vbsp" + toolSuffix));
    CHECK(mom.engine.endsWith(momentumBin + "/momentum" + toolSuffix));
    CHECK(mom.engineWorkingDirectory == QFileInfo{momentum}.dir().absolutePath());
    CHECK(sourceBuildSetupProblems(mom, true).isEmpty());
  }

  SECTION("partial installations never mix tool directories and allow complete fallback")
  {
    const auto install = QFileInfo{css}.dir().absolutePath();
    writeFile(css + "/gameinfo.txt", "success");
    copySetupTool(install + "/" + cssBin + "/vbsp" + toolSuffix);
    copySetupTool(install + "/bin/vvis" + toolSuffix);
    copySetupTool(install + "/bin/vrad" + toolSuffix);
    const auto partial = sourceBuildSettingsForGameDirectory(css);
    CHECK(partial.vbsp.isEmpty());
    CHECK(partial.vvis.isEmpty());
    CHECK(partial.vrad.isEmpty());
    CHECK(sourceBuildSetupProblems(partial, false).join('\n').contains("SDK/tools"));
    copySetupTool(install + "/bin/vbsp" + toolSuffix);
    const auto fallback = sourceBuildSettingsForGameDirectory(css);
    CHECK(fallback.vbsp == install + "/bin/vbsp" + toolSuffix);
    CHECK(fallback.vvis == install + "/bin/vvis" + toolSuffix);
    CHECK(fallback.vrad == install + "/bin/vrad" + toolSuffix);
    CHECK(sourceBuildSetupProblems(fallback, false).isEmpty());
    CHECK_FALSE(sourceBuildSetupProblems(fallback, true).isEmpty());
  }

  SECTION("unknown game folders retain Generic and do not guess another branch")
  {
    const auto mod = root.path() + "/Unknown/tf";
    createSetupGame(mod, cssBin);
    const auto settings = sourceBuildSettingsForGameDirectory(mod);
    CHECK(settings.bspTarget == SourceBspTarget::Generic);
    CHECK(settings.vbsp.isEmpty());
    CHECK(settings.engine.isEmpty());
    CHECK_FALSE(sourceBuildSetupProblems(settings, false).isEmpty());
    const auto empty = sourceBuildSettingsForGameDirectory({});
    CHECK(empty.gameDirectory.isEmpty());
    CHECK(empty.vbsp.isEmpty());
    CHECK(empty.bspTarget == SourceBspTarget::Generic);
  }

  SECTION("Steam manifests discover games across libraries including spaces and Unicode")
  {
    const auto steam = root.path() + "/Steam";
    const auto library =
      root.path() + QString::fromUtf8("/Library \xE6\xB8\xAC\xE8\xA9\xA6");
    const auto game1 = steam + "/steamapps/common/CSS Install/cstrike";
    const auto game2 = library + "/steamapps/common/Momentum Install/momentum";
    createSetupGame(game1, cssBin);
    createSetupGame(game2, momentumBin);
    writeFile(
      steam + "/steamapps/libraryfolders.vdf",
      ("libraryfolders { \"0\" { path \"" + steam + "\" } \"1\" { path \"" + library
       + "\" } }")
        .toUtf8());
    writeFile(
      steam + "/steamapps/appmanifest_240.acf",
      "AppState { installdir \"CSS Install\" }");
    writeFile(
      library + "/steamapps/appmanifest_669270.acf",
      "AppState { installdir \"Momentum Install\" }");
    const auto found = discoverSourceBuildSettings({steam});
    REQUIRE(found.installations.size() == 2);
    CHECK(found.diagnostics.isEmpty());
    auto directories = QStringList{};
    for (const auto& installation : found.installations)
    {
      directories.push_back(installation.gameDirectory);
      CHECK(sourceBuildSetupProblems(installation, true).isEmpty());
      CHECK_FALSE(QFileInfo::exists(installation.mapsDirectory));
      CHECK_FALSE(QFileInfo::exists(installation.gameDirectory + "/calls.txt"));
    }
    CHECK(directories.contains(game1));
    CHECK(directories.contains(game2));
  }

  SECTION("TF2 content discovery is not an automatic compiler contract")
  {
    const auto steam = root.path() + "/Steam";
    const auto tf = steam + "/steamapps/common/Team Fortress 2/tf";
    writeFile(tf + "/gameinfo.txt", "GameInfo {}");
    writeFile(
      steam + "/steamapps/appmanifest_440.acf",
      "AppState { installdir \"Team Fortress 2\" }");
    const auto found = discoverSourceBuildSettings({steam});
    REQUIRE(found.installations.size() == 1);
    const auto& candidate = found.installations.front();
    CHECK(candidate.gameDirectory == tf);
    CHECK(candidate.bspTarget == SourceBspTarget::Generic);
    CHECK(candidate.vbsp.isEmpty());
    CHECK(sourceBuildCompilerFamily(candidate) == 0);
  }

  SECTION("missing stock automatically selects complete compatible discovered Tools++")
  {
    writeFile(css + "/gameinfo.txt", "success");
    createToolsPlusPlus(QFileInfo{css}.dir().absolutePath() + "/tools++_windows");
    auto dialog = SourceBuildDialog{nullptr, root.path() + "/original.vmf", false, css};
    auto* family = dialog.findChild<QComboBox*>("sourceBuildCompilerFamily");
    REQUIRE(family);
    CHECK(family->currentIndex() == 2);
    CHECK(
      dialog.findChild<QLineEdit*>("sourceBuildVbsp")->text()
      == QFileInfo{css}.dir().absolutePath() + "/tools++_windows/vbsp++" + toolSuffix);
    CHECK(dialog.findChild<QPushButton*>("sourceBuildButton")->isEnabled());
    auto* model = qobject_cast<QStandardItemModel*>(family->model());
    REQUIRE(model);
    CHECK_FALSE(model->item(1)->isEnabled());
    CHECK(model->item(2)->isEnabled()); // Compatible CSS alternative; no tool execution.
  }

  SECTION("empty and malformed Steam metadata give actionable discovery diagnostics")
  {
    const auto steam = root.path() + "/Steam";
    REQUIRE(QDir{}.mkpath(steam + "/steamapps"));
    CHECK_FALSE(discoverSourceBuildSettings({steam}).diagnostics.isEmpty());
    writeFile(steam + "/steamapps/libraryfolders.vdf", "libraryfolders {");
    const auto malformed = discoverSourceBuildSettings({steam});
    CHECK(malformed.installations.empty());
    REQUIRE_FALSE(malformed.diagnostics.isEmpty());
    CHECK(malformed.diagnostics.front().contains("Steam discovery failed"));
  }

  SECTION("saved tool overrides are scoped to the document game, not the last build")
  {
    createSetupGame(css, cssBin);
    createSetupGame(momentum, momentumBin);
    auto customCss = sourceBuildSettingsForGameDirectory(css);
    customCss.vbsp = "/custom/css/vbsp" + toolSuffix;
    customCss.compilerFamily = 0;
    customCss.vbspArguments = {"-custom-bsp", "path with spaces"};
    customCss.vvisArguments = {"-custom-vis"};
    customCss.vradArguments = {"-cpu", "-final"};
    customCss.launchArguments = {"-game", "{game}", "+map", "{map}", "custom runtime"};
    saveSourceBuildSettings(customCss);
    CHECK(loadSourceBuildSettings(momentum).gameDirectory == momentum);
    CHECK(loadSourceBuildSettings(momentum).bspTarget == SourceBspTarget::Strata25);
    auto customMom = sourceBuildSettingsForGameDirectory(momentum);
    customMom.vbsp = "/custom/momentum/vbsp" + toolSuffix;
    customMom.vbspArguments = {"-mom-bsp"};
    customMom.vvisArguments = {"-fast"};
    customMom.vradArguments = {"-final"};
    customMom.compilerFamily = 0;
    saveSourceBuildSettings(customMom);
    const auto loadedCss = loadSourceBuildSettings(css + "/../cstrike");
    CHECK(loadedCss.gameDirectory == css);
    CHECK(loadedCss.vbsp == customCss.vbsp);
    CHECK(loadedCss.vradArguments == customCss.vradArguments);
    CHECK(loadedCss.vvisArguments == customCss.vvisArguments);
    CHECK(loadedCss.vbspArguments == customCss.vbspArguments);
    CHECK(loadedCss.launchArguments == customCss.launchArguments);
    CHECK(loadedCss.compilerFamily == 0);
    CHECK(loadedCss.engine == customCss.engine);
    CHECK(loadSourceBuildSettings(momentum).vvisArguments == customMom.vvisArguments);
    CHECK(loadSourceBuildSettings(momentum).vradArguments == customMom.vradArguments);
    CHECK(loadedCss.bspTarget == SourceBspTarget::Css20);
    CHECK(loadSourceBuildSettings(momentum).vbsp == customMom.vbsp);
  }

  SECTION("Advanced compiler game override is saved under the selected document scope")
  {
    createSetupGame(css, cssBin);
    createSetupGame(momentum, momentumBin);
    const auto expectedMomentum = sourceBuildSettingsForGameDirectory(momentum);
    auto settings = sourceBuildSettingsForGameDirectory(css);
    settings.gameDirectory = momentum; // The other game has NO saved document profile.
    settings.compilerFamily = 0;
    settings.vbspArguments = {"-css-custom"};
    settings.vvisArguments = {"-css-vis"};
    settings.vradArguments = {"-css-light"};
    saveSourceBuildSettings(settings, css);
    CHECK(loadSourceBuildSettings(css).gameDirectory == momentum);
    CHECK(loadSourceBuildSettings(css).vbspArguments == settings.vbspArguments);
    const auto loadedMomentum = loadSourceBuildSettings(momentum);
    CHECK(loadedMomentum.gameDirectory == momentum);
    CHECK(loadedMomentum.vbsp == expectedMomentum.vbsp);
    CHECK(loadedMomentum.vvis == expectedMomentum.vvis);
    CHECK(loadedMomentum.vrad == expectedMomentum.vrad);
    CHECK(loadedMomentum.vbspArguments == expectedMomentum.vbspArguments);
    CHECK(loadedMomentum.vvisArguments == expectedMomentum.vvisArguments);
    CHECK(loadedMomentum.vradArguments == expectedMomentum.vradArguments);
    CHECK(loadedMomentum.engine == expectedMomentum.engine);
    CHECK(loadedMomentum.mapsDirectory == expectedMomentum.mapsDirectory);
    CHECK(loadedMomentum.bspTarget == SourceBspTarget::Strata25);
  }

  SECTION("legacy settings migrate only for the same game and never infer a contract")
  {
    auto prefs = QSettings{};
    prefs.beginGroup("SourceBroom/SourceBuild");
    prefs.setValue("gameDirectory", css);
    prefs.setValue("vbsp", "/legacy/vbsp" + toolSuffix);
    prefs.setValue("vradArguments", QStringList{"-cpu"});
    prefs.sync();
    const auto loaded = loadSourceBuildSettings(css);
    CHECK(loaded.vbsp == "/legacy/vbsp" + toolSuffix);
    CHECK(loaded.bspTarget == SourceBspTarget::Generic);
    CHECK(loaded.vradArguments == QStringList{"-cpu"});
    const auto other = loadSourceBuildSettings(momentum);
    CHECK(other.gameDirectory == momentum);
    CHECK(other.vbsp.isEmpty());
    CHECK(other.vradArguments.isEmpty());
  }

  SECTION("dialog uses the document game and auto-detect does not run or save anything")
  {
    createSetupGame(css, cssBin);
    createSetupGame(momentum, momentumBin);
    saveSourceBuildSettings(sourceBuildSettingsForGameDirectory(momentum));
    const auto keysBefore = QSettings{}.allKeys();
    const auto vmf = root.path() + "/original.vmf";
    const auto original =
      QByteArray{"world { \"id\" \"1\" \"classname\" \"worldspawn\" }\n"};
    writeFile(vmf, original);
    auto dialog = SourceBuildDialog{nullptr, vmf, false, css};
    auto* child = dialog.findChild<SourceBuild*>();
    REQUIRE(child);
    auto finished = QSignalSpy{child, &SourceBuild::finished};
    auto* game = dialog.findChild<QLineEdit*>("sourceBuildGameDirectory");
    auto* vbsp = dialog.findChild<QLineEdit*>("sourceBuildVbsp");
    auto* engine = dialog.findChild<QLineEdit*>("sourceBuildEngine");
    auto* status = dialog.findChild<QLabel*>("sourceBuildSetupStatus");
    auto* build = dialog.findChild<QPushButton*>("sourceBuildButton");
    auto* play = dialog.findChild<QPushButton*>("sourceBuildPlayButton");
    auto* detect = dialog.findChild<QPushButton*>("sourceBuildDetectButton");
    REQUIRE(game);
    REQUIRE(vbsp);
    REQUIRE(engine);
    REQUIRE(status);
    REQUIRE(build);
    REQUIRE(play);
    REQUIRE(detect);
    CHECK(game->text() == css);
    CHECK(build->isEnabled());
    CHECK(play->isEnabled());
    CHECK(status->text().contains("Ready to build"));
    vbsp->setText("missing");
    CHECK_FALSE(build->isEnabled());
    CHECK_FALSE(play->isEnabled());
    CHECK(status->text().contains("VBSP is missing"));
    detect->click();
    CHECK(build->isEnabled());
    CHECK(play->isEnabled());
    CHECK(vbsp->text() == sourceBuildSettingsForGameDirectory(css).vbsp);
    engine->clear();
    CHECK(build->isEnabled());
    CHECK_FALSE(play->isEnabled());
    CHECK_FALSE(child->running());
    CHECK(finished.isEmpty());
    CHECK(readFile(vmf) == original);
    CHECK_FALSE(QFileInfo::exists(css + "/calls.txt"));
    CHECK_FALSE(QFileInfo::exists(css + "/maps"));
    CHECK(QSettings{}.allKeys() == keysBefore);
    CHECK(loadSourceBuildSettings().gameDirectory == momentum);
  }

  SECTION("Advanced is collapsed and custom drafts and options are lossless")
  {
    createSetupGame(css, cssBin);
    createToolsPlusPlus(QFileInfo{css}.dir().absolutePath() + "/tools++_windows");
    auto custom = sourceBuildSettingsForGameDirectory(css);
    custom.compilerFamily = 0;
    custom.vbspArguments = {"", "-custom", "value with spaces"};
    custom.vvisArguments = {"-unknown", "untouched"};
    custom.vradArguments = {"-threads", "2", "-final"};
    saveSourceBuildSettings(custom);
    const auto before = QSettings{}.allKeys();
    auto dialog = SourceBuildDialog{nullptr, root.path() + "/original.vmf", false, css};
    auto* family = dialog.findChild<QComboBox*>("sourceBuildCompilerFamily");
    auto* advanced = dialog.findChild<QPushButton*>("sourceBuildAdvanced");
    auto* scroll = dialog.findChild<QScrollArea*>("sourceBuildSettingsScroll");
    auto* vbsp = dialog.findChild<QPlainTextEdit*>("sourceBuildVbspArguments");
    auto* vvis = dialog.findChild<QPlainTextEdit*>("sourceBuildVvisArguments");
    auto* vrad = dialog.findChild<QPlainTextEdit*>("sourceBuildVradArguments");
    auto* fast = dialog.findChild<QCheckBox*>("sourceBuildFastLighting");
    auto* final = dialog.findChild<QCheckBox*>("sourceBuildFinalLighting");
    REQUIRE(family);
    REQUIRE(advanced);
    REQUIRE(scroll);
    REQUIRE(vbsp);
    REQUIRE(vvis);
    REQUIRE(vrad);
    REQUIRE(fast);
    REQUIRE(final);
    CHECK(family->currentIndex() == 0);
    CHECK(scroll->isHidden());
    CHECK_FALSE(fast->isEnabled());
    advanced->click();
    advanced->click();
    CHECK(vbsp->toPlainText() == custom.vbspArguments.join('\n'));
    family->setCurrentIndex(1);
    CHECK(fast->isEnabled());
    vrad->setPlainText("-fast\n-final\n-final");
    CHECK(
      dialog.findChild<QLabel*>("sourceBuildOptionsStatus")->text().contains("Custom"));
    CHECK_FALSE(dialog.findChild<QPushButton*>("sourceBuildButton")->isEnabled());
    fast->click(); // Explicit normalization retains final, removes duplicates/conflict.
    CHECK(vrad->toPlainText() == "-final");
    vvis->setPlainText("-unknown\nvalue with spaces");
    fast->click();
    CHECK(vrad->toPlainText() == "-fast");
    final->click();
    CHECK_FALSE(fast->isChecked());
    CHECK(vrad->toPlainText() == "-final");
    CHECK(vvis->toPlainText() == "-unknown\nvalue with spaces");
    family->setCurrentIndex(2);
    CHECK(vrad->toPlainText() == "-cpu");
    CHECK_FALSE(final->isEnabled());
    family->setCurrentIndex(1);
    CHECK(vrad->toPlainText() == "-final");
    family->setCurrentIndex(0);
    CHECK(vbsp->toPlainText() == custom.vbspArguments.join('\n'));
    CHECK(vvis->toPlainText() == custom.vvisArguments.join('\n'));
    CHECK(vrad->toPlainText() == custom.vradArguments.join('\n'));
    CHECK(QSettings{}.allKeys() == before);
    CHECK(loadSourceBuildSettings(css).vbspArguments == custom.vbspArguments);
  }

  SECTION("saved external Tools++ remains available after a family round trip")
  {
    createSetupGame(css, cssBin);
    const auto toolsDirectory = root.path() + "/unrelated external installation/custom";
    createToolsPlusPlus(toolsDirectory);
    const auto stock = sourceBuildSettingsForGameDirectory(css);
    REQUIRE_FALSE(sourceBuildToolsPlusPlusSettings(stock));
    auto saved = sourceBuildToolsPlusPlusSettings(stock, {toolsDirectory});
    REQUIRE(saved);
    saved->vradArguments = {"-cpu", "-threads", "2"};
    saveSourceBuildSettings(*saved, css);
    auto dialog = SourceBuildDialog{nullptr, root.path() + "/original.vmf", false, css};
    auto* family = dialog.findChild<QComboBox*>("sourceBuildCompilerFamily");
    REQUIRE(family);
    auto* model = qobject_cast<QStandardItemModel*>(family->model());
    REQUIRE(model);
    CHECK(family->currentIndex() == 2);
    CHECK(model->item(2)->isEnabled());
    CHECK_FALSE(family->itemText(2).contains("unavailable"));
    family->setCurrentIndex(1);
    family->setCurrentIndex(2);
    CHECK(dialog.findChild<QLineEdit*>("sourceBuildVbsp")->text() == saved->vbsp);
    CHECK(
      dialog.findChild<QPlainTextEdit*>("sourceBuildVradArguments")->toPlainText()
      == saved->vradArguments.join('\n'));
  }

  SECTION("changing the shared output contract retains family argument drafts")
  {
    createSetupGame(css, cssBin);
    createToolsPlusPlus(QFileInfo{css}.dir().absolutePath() + "/tools++_windows");
    auto dialog = SourceBuildDialog{nullptr, root.path() + "/original.vmf", false, css};
    auto* family = dialog.findChild<QComboBox*>("sourceBuildCompilerFamily");
    auto* target = dialog.findChild<QComboBox*>("sourceBuildTarget");
    auto* fastVis = dialog.findChild<QCheckBox*>("sourceBuildFastVisibility");
    REQUIRE(family);
    REQUIRE(target);
    REQUIRE(fastVis);
    REQUIRE(family->currentIndex() == 1);
    fastVis->click();
    REQUIRE(fastVis->isChecked());
    target->setCurrentIndex(0);
    CHECK(family->currentIndex() == 1);
    family->setCurrentIndex(2);
    family->setCurrentIndex(1);
    CHECK(target->currentIndex() == 0);
    CHECK(
      dialog.findChild<QPlainTextEdit*>("sourceBuildVvisArguments")->toPlainText()
      == "-fast");
  }

  SECTION("all setup and common options freeze during an active build")
  {
    const auto game = root.path() + "/CSS/cstrike";
    createSetupGame(game, cssBin);
    auto settings = sourceBuildSettingsForGameDirectory(game);
    settings.stagingDirectory = root.path() + "/owned staging";
    saveSourceBuildSettings(settings);
    const auto vmf = root.path() + "/original.vmf";
    writeFile(vmf, "world { \"id\" \"1\" \"classname\" \"worldspawn\" }\n");
    auto dialog = SourceBuildDialog{nullptr, vmf, false, game};
    auto* child = dialog.findChild<SourceBuild*>();
    REQUIRE(child);
    auto finished = QSignalSpy{child, &SourceBuild::finished};
    dialog.findChild<QPushButton*>("sourceBuildButton")->click();
    REQUIRE(child->running());
    for (const auto& name :
         {"sourceBuildAdvanced",
          "sourceBuildDetectButton",
          "sourceBuildCompilerFamily",
          "sourceBuildTarget",
          "sourceBuildVbsp",
          "sourceBuildVvis",
          "sourceBuildVrad",
          "sourceBuildGameDirectory",
          "sourceBuildStagingDirectory",
          "sourceBuildEngine",
          "sourceBuildWorkingDirectory",
          "sourceBuildMapsDirectory",
          "sourceBuildVbspArguments",
          "sourceBuildVvisArguments",
          "sourceBuildVradArguments",
          "sourceBuildLaunchArguments",
          "sourceBuildFastVisibility",
          "sourceBuildFastLighting",
          "sourceBuildFinalLighting"})
    {
      auto* field = dialog.findChild<QWidget*>(name);
      REQUIRE(field);
      CHECK_FALSE(field->isEnabled());
    }
    REQUIRE(finished.wait(10000));
    CHECK(dialog.findChild<QPushButton*>("sourceBuildAdvanced")->isEnabled());
  }

  SECTION("Momentum and TF2 never offer neighboring Tools++ as supported")
  {
    for (const auto& game : {momentum, root.path() + "/TF2/tf"})
    {
      createSetupGame(game, momentumBin);
      createToolsPlusPlus(QFileInfo{game}.dir().absolutePath() + "/tools++_windows");
      const auto settings = sourceBuildSettingsForGameDirectory(game);
      CHECK_FALSE(sourceBuildToolsPlusPlusSettings(settings));
      auto dialog =
        SourceBuildDialog{nullptr, root.path() + "/original.vmf", false, game};
      auto* family = dialog.findChild<QComboBox*>("sourceBuildCompilerFamily");
      REQUIRE(family);
      auto* model = qobject_cast<QStandardItemModel*>(family->model());
      REQUIRE(model);
      CHECK_FALSE(model->item(2)->isEnabled());
      CHECK(family->currentIndex() == (game == momentum ? 1 : 0));
    }
  }

  SECTION("autodetected compiler trio runs the real staged pipeline, not the input VMF")
  {
    // Keep execution paths ASCII: the tiny test helper's argv is not a Unicode API.
    const auto game = root.path() + "/CSS/cstrike";
    createSetupGame(game, cssBin);
    auto settings = sourceBuildSettingsForGameDirectory(game);
    settings.stagingDirectory = root.path() + "/owned staging";
    const auto vmf = root.path() + "/original.vmf";
    const auto original =
      QByteArray{"world { \"id\" \"1\" \"classname\" \"worldspawn\" }\n"};
    writeFile(vmf, original);
    auto build = SourceBuild{};
    auto finished = QSignalSpy{&build, &SourceBuild::finished};
    REQUIRE(build.start(vmf, settings, false));
    REQUIRE(finished.wait(10000));
    REQUIRE(finished[0][0].toBool());
    CHECK(finished[0][1].toString() == game + "/maps/original.bsp");
    CHECK(build.retainedBuildDirectory().startsWith(settings.stagingDirectory + "/"));
    CHECK(readFile(game + "/calls.txt").count("-game") == 3);
    CHECK(readFile(vmf) == original);
    CHECK(SourceBuild::isSourceBsp(game + "/maps/original.bsp"));
  }
}
} // namespace tb::ui

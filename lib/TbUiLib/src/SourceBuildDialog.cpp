/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "ui/SourceBuildDialog.h"

#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMap>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QStandardItemModel>
#include <QTextBrowser>
#include <QTextCursor>
#include <QUrl>
#include <QVBoxLayout>
#include <QVector>

#include "ui/QPathUtils.h"
#include "ui/SourceAssetPicker.h"
#include "ui/SourceBuild.h"
#include "ui/SourceBuildOutput.h"
#include "ui/SourceToolInstaller.h"
#include "ui/SourceToolsDialog.h"

#include <array>
#include <memory>
#include <utility>

namespace tb::ui
{
SourceBuildDialog* showSourceBuildDialog(
  QWidget* parent,
  const QString& savedVmf,
  const bool initialPlay,
  const QString& gameDirectory)
{
  auto* dialog = new SourceBuildDialog{parent, savedVmf, initialPlay, gameDirectory};
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->show();
  return dialog;
}

SourceBuildDialog::SourceBuildDialog(
  QWidget* parent,
  const QString& savedVmf,
  const bool initialPlay,
  const QString& gameDirectory)
  : QDialog{parent}
  , m_build{new SourceBuild{this}}
{
  setWindowTitle(tr("Source Build / Build & Play"));
  resize(850, 800);
  auto* layout = new QVBoxLayout{this};
  auto* description = new QLabel{tr("VMF Map File:"), this};
  description->setToolTip(tr(
    "Builds a staged copy of the saved VMF, not unsaved edits. Existing BSPs need "
    "replacement confirmation. Build & Play may write normal game settings."));
  layout->addWidget(description);
  auto* source = new QLineEdit{savedVmf, this};
  source->setReadOnly(true);
  source->setObjectName("sourceBuildVmfFile");
  source->setToolTip(description->toolTip());
  layout->addWidget(source);
  auto* selectedGame = new QLabel{
    tr("Game: %1")
      .arg(
        gameDirectory.isEmpty() ? tr("Not selected")
                                : sourceAssetGameName(pathFromQString(gameDirectory))),
    this};
  selectedGame->setObjectName("sourceBuildSelectedGame");
  selectedGame->setToolTip(gameDirectory);
  selectedGame->setWordWrap(true);
  layout->addWidget(selectedGame);
  auto* setup = new QWidget{this};
  auto* setupLayout = new QVBoxLayout{setup};
  setupLayout->setContentsMargins(0, 0, 0, 0);
  layout->addWidget(setup);
  auto* adoptGame = new QPushButton{tr("Use game folder"), setup};
  adoptGame->setObjectName("sourceBuildAdoptGame");
  auto* chooseTools = new QPushButton{tr("Choose tools folder…"), setup};
  chooseTools->setObjectName("sourceBuildChooseToolsPlusPlus");
  auto* download = new QPushButton{tr("Download Tools++…"), setup};
  download->setObjectName("sourceBuildDownloadTools");
  setupLayout->addWidget(download);
  auto* downloadProgress = new QProgressBar{setup};
  downloadProgress->setObjectName("sourceBuildDownloadProgress");
  downloadProgress->hide();
  setupLayout->addWidget(downloadProgress);
  auto* cancelDownload = new QPushButton{tr("Cancel compiler download"), setup};
  cancelDownload->setObjectName("sourceBuildCancelDownload");
  cancelDownload->hide();
  setupLayout->addWidget(cancelDownload);
  auto* downloader = new SourceToolDownloader{this};
  connect(
    cancelDownload, &QPushButton::clicked, downloader, &SourceToolDownloader::cancel);
  connect(
    downloader,
    &SourceToolDownloader::progress,
    this,
    [downloadProgress](const qint64 received, const qint64 total) {
      downloadProgress->setRange(0, total > 0 ? 100 : 0);
      if (total > 0)
        downloadProgress->setValue(int(100 * received / total));
    });
  auto* allowLegacy = new QCheckBox{tr("BSP20 compatibility (Tools++)"), setup};
  allowLegacy->setObjectName("sourceBuildAllowLegacyBsp20");
  allowLegacy->setToolTip(tr(
    "Explicit compatibility override: these tools emit BSP20, never BSP25. "
    "Momentum-only features/assets may be unsupported. Runtime acceptance must be "
    "tested. "
    "The editor game profile and source VMF are not changed."));
  setupLayout->addWidget(allowLegacy);
  auto* detect = new QPushButton{tr("Use selected game's stock tools"), this};
  detect->setObjectName("sourceBuildDetectButton");
  detect->setToolTip(tr(
    "Explicitly switches compiler tools only; keeps family drafts and does not save "
    "preferences."));
  auto* advanced = new QPushButton{tr("Advanced…"), this};
  advanced->setToolTip(tr("Manual compiler paths, arguments and BSP compatibility."));
  advanced->setObjectName("sourceBuildAdvanced");
  advanced->setCheckable(true);
  layout->addWidget(advanced);
  auto* fields = new QWidget{this};
  auto* form = new QFormLayout{fields};
  auto* settingsScroll = new QScrollArea{this};
  settingsScroll->setObjectName("sourceBuildSettingsScroll");
  settingsScroll->setWidgetResizable(true);
  settingsScroll->setFrameShape(QFrame::NoFrame);
  settingsScroll->setMinimumHeight(180);
  settingsScroll->setWidget(fields);
  // Keep the log and Build/Play buttons reachable on smaller screens.
  layout->addWidget(settingsScroll, 2);
  settingsScroll->hide();
  connect(advanced, &QPushButton::toggled, settingsScroll, &QWidget::setVisible);
  form->addRow(detect);
  form->addRow(chooseTools); // Manual folder selection is an advanced fallback only.
  auto* target = new QComboBox{fields};
  target->setObjectName("sourceBuildTarget");
  target->addItems(
    {tr("Generic / unknown compatibility"),
     tr("Classic CSS — VBSP 20"),
     tr("Strata — VBSP 25")});
  form->addRow(tr("Compiler output contract (not VMF version)"), target);
  auto* compilers = new QComboBox{setup};
  compilers->setObjectName("sourceBuildCompilerFamily");
  compilers->addItems(
    {tr("Selected / custom executables"),
     tr("Game SDK / stock tools"),
     tr("Hammer++ / Tools++ (external)")});
  compilers->setToolTip(tr(
    "Tools++ is a separate third-party compiler set, not the Hammer++ editor. "
    "Uses a complete vbsp++ / vvis++ / vrad++ set from one folder. "
    "Each family keeps its argument draft while this dialog is open (Tools++ starts with "
    "VRAD -cpu), "
    "not the game, runtime or BSP contract."));
  setupLayout->addWidget(new QLabel{tr("Compiler:"), setup});
  setupLayout->addWidget(compilers);
  auto* options = new QWidget{setup};
  auto* optionsLayout = new QHBoxLayout{options};
  optionsLayout->setContentsMargins(0, 0, 0, 0);
  auto* fastVis = new QCheckBox{tr("Fast visibility"), options};
  auto* fastLight = new QCheckBox{tr("Fast lighting"), options};
  auto* finalLight = new QCheckBox{tr("Final lighting"), options};
  fastVis->setObjectName("sourceBuildFastVisibility");
  fastLight->setObjectName("sourceBuildFastLighting");
  finalLight->setObjectName("sourceBuildFinalLighting");
  for (auto* control : {fastVis, fastLight, finalLight})
  {
    optionsLayout->addWidget(control);
  }
  setupLayout->addWidget(options);
  auto* optionStatus = new QLabel{setup};
  optionStatus->setObjectName("sourceBuildOptionsStatus");
  optionStatus->setWordWrap(true);
  setupLayout->addWidget(optionStatus);
  using PathMember = QString SourceBuildSettings::*;
  const auto members = std::array<PathMember, 8>{
    &SourceBuildSettings::vbsp,
    &SourceBuildSettings::vvis,
    &SourceBuildSettings::vrad,
    &SourceBuildSettings::gameDirectory,
    &SourceBuildSettings::stagingDirectory,
    &SourceBuildSettings::engine,
    &SourceBuildSettings::engineWorkingDirectory,
    &SourceBuildSettings::mapsDirectory};
  const auto labels = QStringList{
    tr("VBSP"),
    tr("VVIS"),
    tr("VRAD"),
    tr("Compiler game directory"),
    tr("Owned staging root"),
    tr("Runtime executable"),
    tr("Runtime working directory"),
    tr("Runtime maps directory")};
  const auto names = QStringList{
    "sourceBuildVbsp",
    "sourceBuildVvis",
    "sourceBuildVrad",
    "sourceBuildGameDirectory",
    "sourceBuildStagingDirectory",
    "sourceBuildEngine",
    "sourceBuildWorkingDirectory",
    "sourceBuildMapsDirectory"};
  auto edits = std::array<QLineEdit*, 8>{};
  for (auto i = 0; i < 8; ++i)
  {
    auto* row = new QWidget{fields};
    auto* rowLayout = new QHBoxLayout{row};
    rowLayout->setContentsMargins(0, 0, 0, 0);
    auto* edit = new QLineEdit{row};
    edit->setObjectName(names[i]);
    edits[i] = edit;
    auto* browse = new QPushButton{tr("Browse…"), row};
    rowLayout->addWidget(edit);
    rowLayout->addWidget(browse);
    if (i == 3)
    {
      setupLayout->addWidget(new QLabel{tr("Game folder:"), setup});
      setupLayout->addWidget(row);
      setupLayout->addWidget(adoptGame);
    }
    else
    {
      form->addRow(labels[i], row);
    }
    connect(browse, &QPushButton::clicked, this, [this, edit, i] {
      const auto directory = i == 3 || i == 4 || i == 6 || i == 7;
      const auto selected =
        directory
          ? QFileDialog::getExistingDirectory(this, tr("Choose directory"), edit->text())
          : QFileDialog::getOpenFileName(this, tr("Choose executable"), edit->text());
      if (!selected.isEmpty())
      {
        edit->setText(selected);
      }
    });
  }
  using ArgumentMember = QStringList SourceBuildSettings::*;
  const auto argumentMembers = std::array<ArgumentMember, 3>{
    &SourceBuildSettings::vbspArguments,
    &SourceBuildSettings::vvisArguments,
    &SourceBuildSettings::vradArguments};
  auto compilerArguments = std::array<QPlainTextEdit*, 3>{};
  for (auto i = 0; i < 3; ++i)
  {
    compilerArguments[i] = new QPlainTextEdit{fields};
    compilerArguments[i]->setObjectName(QString{names[i]} + "Arguments");
    compilerArguments[i]->setMaximumHeight(55);
    form->addRow(labels[i] + tr(" extra args (one per line)"), compilerArguments[i]);
  }
  auto* arguments = new QPlainTextEdit{fields};
  arguments->setObjectName("sourceBuildLaunchArguments");
  arguments->setMaximumHeight(110);
  form->addRow(tr("Launch args (one per line; {map}, {game})"), arguments);
  const auto compilerFamily = sourceBuildCompilerFamily;
  const auto probeTools = [allowLegacy](
                            SourceBuildSettings base, const QStringList& roots = {}) {
    base.allowLegacyBsp20 = allowLegacy->isChecked();
    if (
      base.allowLegacyBsp20
      && sourceBuildSettingsForGameDirectory(base.gameDirectory).bspTarget
           == SourceBspTarget::Strata25)
    {
      base.bspTarget = SourceBspTarget::Css20;
    }
    return sourceBuildToolsPlusPlusSettings(base, roots);
  };
  const auto original = std::make_shared<SourceBuildSettings>();
  const auto populate = [edits,
                         members,
                         arguments,
                         compilerArguments,
                         argumentMembers,
                         target,
                         compilers,
                         compilerFamily,
                         allowLegacy,
                         original](const SourceBuildSettings& s) {
    const auto legacyBlocker = QSignalBlocker{allowLegacy};
    allowLegacy->setChecked(s.allowLegacyBsp20);
    *original = s;
    for (auto i = 0; i < 8; ++i)
    {
      edits[i]->setText(s.*members[i]);
    }
    const auto blocker = QSignalBlocker{compilers};
    compilers->setCurrentIndex(compilerFamily(s));
    target->setCurrentIndex(static_cast<int>(s.bspTarget));
    arguments->setPlainText(s.launchArguments.join('\n'));
    for (auto i = 0; i < 3; ++i)
    {
      compilerArguments[i]->setPlainText((s.*argumentMembers[i]).join('\n'));
    }
  };
  populate(
    gameDirectory.isEmpty() ? sourceBuildSettingsForGameDirectory({})
                            : loadSourceBuildSettings(gameDirectory));
  selectedGame->setText(
    tr("Game: %1")
      .arg(
        original->gameDirectory.isEmpty()
          ? tr("Not selected")
          : sourceAssetGameName(pathFromQString(original->gameDirectory))));
  selectedGame->setToolTip(original->gameDirectory);
  auto* destinationBox = new QGroupBox{tr("Compiled map output"), this};
  destinationBox->setObjectName("sourceBuildOutputGroup");
  auto* destinationForm = new QFormLayout{destinationBox};
  auto* outputMode = new QComboBox{destinationBox};
  outputMode->setObjectName("sourceBuildOutputMode");
  outputMode->addItems(
    {tr("Selected game's maps folder (default)"), tr("Custom folder")});
  outputMode->setCurrentIndex(original->outputDirectory.isEmpty() ? 0 : 1);
  destinationForm->addRow(tr("Destination"), outputMode);
  auto* outputRow = new QWidget{destinationBox};
  auto* outputLayout = new QHBoxLayout{outputRow};
  outputLayout->setContentsMargins(0, 0, 0, 0);
  auto* outputFolder = new QLineEdit{sourceBuildOutputDirectory(*original), outputRow};
  outputFolder->setObjectName("sourceBuildOutputDirectory");
  auto* chooseOutput = new QPushButton{tr("Choose folder…"), outputRow};
  chooseOutput->setObjectName("sourceBuildChooseOutput");
  outputLayout->addWidget(outputFolder);
  outputLayout->addWidget(chooseOutput);
  destinationForm->addRow(tr("Folder"), outputRow);
  auto* plannedOutput = new QLineEdit{destinationBox};
  plannedOutput->setObjectName("sourceBuildOutputPath");
  plannedOutput->setReadOnly(true);
  destinationForm->addRow(tr("Next BSP"), plannedOutput);
  auto* resultRow = new QWidget{destinationBox};
  auto* resultLayout = new QHBoxLayout{resultRow};
  resultLayout->setContentsMargins(0, 0, 0, 0);
  auto* lastOutput = new QLineEdit{resultRow};
  lastOutput->setObjectName("sourceBuildLastOutput");
  lastOutput->setReadOnly(true);
  lastOutput->setPlaceholderText(tr("No compiled BSP in this dialog yet"));
  auto* openOutput = new QPushButton{tr("Open compiled folder"), resultRow};
  openOutput->setObjectName("sourceBuildOpenOutputFolder");
  openOutput->setEnabled(false);
  resultLayout->addWidget(lastOutput);
  resultLayout->addWidget(openOutput);
  destinationForm->addRow(tr("Last compiled"), resultRow);
  layout->insertWidget(layout->indexOf(advanced), destinationBox);
  connect(chooseOutput, &QPushButton::clicked, this, [=, this] {
    const auto path = QFileDialog::getExistingDirectory(
      this, tr("Compiled BSP destination"), outputFolder->text());
    if (!path.isEmpty())
      outputFolder->setText(path);
  });
  connect(openOutput, &QPushButton::clicked, this, [lastOutput] {
    if (QFileInfo{lastOutput->text()}.isFile())
      QDesktopServices::openUrl(
        QUrl::fromLocalFile(QFileInfo{lastOutput->text()}.absolutePath()));
  });
  auto* status = new QLabel{this};
  status->setObjectName("sourceBuildSetupStatus");
  status->setWordWrap(true);
  layout->addWidget(status);
  auto* log = new QTextBrowser{this};
  log->setObjectName("sourceBuildLog");
  log->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
  log->setOpenLinks(false);
  log->setOpenExternalLinks(false);
  const auto locations = std::make_shared<QVector<SourceBuildDiagnostic>>();
  const auto leak = std::make_shared<QString>();
  connect(
    log, &QTextBrowser::anchorClicked, this, [this, locations, leak](const QUrl& url) {
      if (url.scheme() != "sourcebuild")
      {
        return;
      }
      if (url.path() == "leak" && !leak->isEmpty())
      {
        auto error = QString{};
        if (validateSourceLeak(*leak, error))
        {
          emit showLeak(*leak);
        }
        else
        {
          QMessageBox::warning(this, tr("Leak display refused"), error);
        }
        return;
      }
      auto ok = false;
      const auto index = url.path().toInt(&ok);
      if (!ok || index < 0 || index >= locations->size())
      {
        return;
      }
      const auto& location = (*locations)[index];
      if (location.position)
      {
        emit navigateToPosition(*location.position);
      }
      else
      {
        QMessageBox::information(
          this,
          tr("Compiler reference"),
          location.text
            + tr(
              "\nCompiler entity/brush indices are not native VMF IDs. "
              "Locate this reference in the retained compiler log; "
              "automatic scene selection is unavailable."));
      }
    });
  connect(m_build, &SourceBuild::diagnostic, this, [log, locations](const QString& line) {
    const auto location = parseSourceBuildDiagnostic(line);
    if (!location.position && location.reference.isEmpty())
    {
      return;
    }
    const auto index = locations->size();
    locations->push_back(location);
    log->moveCursor(QTextCursor::End);
    log->insertHtml(
      QString("<br/><a href=\"sourcebuild:%1\">%2</a><br/>")
        .arg(index)
        .arg((location.position ? QString("Go to: ") : QString("Reference: "))
               .append(line)
               .toHtmlEscaped()));
  });
  connect(m_build, &SourceBuild::leakReady, this, [log, leak](const QString& path) {
    *leak = path;
    log->moveCursor(QTextCursor::End);
    log->insertHtml(
      "<br/><a href=\"sourcebuild:leak\">Show this build's leak path "
      "(use existing next/previous point controls)</a><br/>");
  });
  layout->addWidget(log, 1);
  auto* buttons = new QHBoxLayout{};
  layout->addLayout(buttons);
  auto* build = new QPushButton{tr("Build"), this};
  auto* play = new QPushButton{tr("Build & Play"), this};
  build->setObjectName("sourceBuildButton");
  play->setObjectName("sourceBuildPlayButton");
  auto* tools = new QPushButton{tr("Map tools…"), this};
  tools->setObjectName("sourceToolsButton");
  auto* close = new QPushButton{tr("Close"), this};
  build->setDefault(!initialPlay);
  play->setDefault(initialPlay);
  buttons->addWidget(build);
  buttons->addWidget(play);
  buttons->addWidget(tools);
  buttons->addStretch();
  buttons->addWidget(close);
  const auto currentSettings = [target,
                                edits,
                                members,
                                arguments,
                                compilerArguments,
                                argumentMembers,
                                original,
                                compilers,
                                allowLegacy,
                                outputMode,
                                outputFolder] {
    auto settings = *original;
    settings.compilerFamily = compilers->currentIndex();
    settings.allowLegacyBsp20 = allowLegacy->isChecked();
    settings.outputDirectory =
      outputMode->currentIndex() == 1 ? outputFolder->text().trimmed() : QString{};
    settings.bspTarget = static_cast<SourceBspTarget>(target->currentIndex());
    for (auto i = 0; i < 8; ++i)
    {
      settings.*members[i] = edits[i]->text();
    }
    for (auto i = 0; i < 3; ++i)
    {
      if (
        compilerArguments[i]->toPlainText()
        != (original.get()->*argumentMembers[i]).join('\n'))
      {
        settings.*argumentMembers[i] =
          compilerArguments[i]->toPlainText().isEmpty()
            ? QStringList{}
            : compilerArguments[i]->toPlainText().split('\n', Qt::KeepEmptyParts);
      }
    }
    if (arguments->toPlainText() != original->launchArguments.join('\n'))
    {
      settings.launchArguments = arguments->toPlainText().split('\n', Qt::KeepEmptyParts);
    }
    return settings;
  };
  const auto updateStatus = [this,
                             currentSettings,
                             status,
                             build,
                             play,
                             options,
                             fastVis,
                             fastLight,
                             finalLight,
                             optionStatus,
                             allowLegacy,
                             downloader,
                             outputMode,
                             outputFolder] {
    const auto settings = currentSettings();
    auto buildProblems = sourceBuildSetupProblems(settings, false);
    auto playProblems = sourceBuildSetupProblems(settings, true);
    if (outputMode->currentIndex() == 1 && outputFolder->text().trimmed().isEmpty())
    {
      buildProblems << tr("Choose a custom compiled output folder.");
      playProblems << tr("Choose a custom compiled output folder.");
    }
    auto text = buildProblems.isEmpty()
                  ? tr(
                      "Ready to build — paths checked. Compatibility is checked during "
                      "compilation.")
                  : tr("Setup needed:\n") + buildProblems.join('\n');
    if (buildProblems.isEmpty() && !playProblems.isEmpty())
    {
      text += tr("\nBuild & Play needs:\n") + playProblems.join('\n');
    }
    if (settings.bspTarget == SourceBspTarget::Generic)
    {
      text += tr("\nGeneric target: select matching tools and output contract manually.");
    }
    const auto managed =
      parseSourceBuildOptions(settings.vvisArguments, settings.vradArguments);
    const auto supported = sourceBuildCompilerFamily(settings) == 1;
    options->setEnabled(supported && !m_build->running());
    const auto visBlock = QSignalBlocker{fastVis};
    const auto fastBlock = QSignalBlocker{fastLight};
    const auto finalBlock = QSignalBlocker{finalLight};
    fastVis->setChecked(managed.fastVisibility);
    fastLight->setChecked(managed.fastLighting);
    finalLight->setChecked(managed.finalLighting);
    optionStatus->setText(
      !supported       ? tr("Options in Advanced.")
      : managed.custom ? tr("Custom options.")
                       : QString{});
    optionStatus->setVisible(!optionStatus->text().isEmpty());
    optionStatus->setToolTip(
      !supported ? tr(
                     "Stock option flags are not certified for this toolset. Use manual "
                     "arguments in Advanced.")
                 : tr(
                     "VVIS -fast; VRAD -fast or -final. Toggling normalizes only these "
                     "managed flags."));
    const auto momentum = QFileInfo{settings.gameDirectory}.fileName().compare(
                            "momentum", Qt::CaseInsensitive)
                          == 0;
    allowLegacy->setVisible(momentum);
    if (momentum)
    {
      text +=
        settings.allowLegacyBsp20
          ? tr(
              "\nBSP20 compatibility is allowed: Tools++ output is NOT BSP25. "
              "Momentum-specific features and runtime support are not guaranteed.")
          : tr(
              "\nFor Hammer++ / Tools++, explicitly allow BSP20 compatibility above. "
              "These tools cannot emit native Momentum BSP25.");
    }
    status->setToolTip(text);
    auto summary = buildProblems.isEmpty()
                     ? tr("Ready to build.")
                     : tr("Setup needed: %1").arg(buildProblems.front());
    if (buildProblems.isEmpty() && !playProblems.isEmpty())
    {
      summary += tr(" Play needs setup.");
    }
    if (momentum && settings.allowLegacyBsp20)
    {
      summary += tr(" (BSP20)");
    }
    status->setText(summary);
    build->setEnabled(
      !m_build->running() && !downloader->running() && buildProblems.isEmpty());
    play->setEnabled(
      !m_build->running() && !downloader->running() && playProblems.isEmpty());
  };
  for (auto* edit : edits)
  {
    connect(edit, &QLineEdit::textChanged, this, updateStatus);
  }
  const auto updateOutput = [=] {
    if (outputMode->currentIndex() == 0)
    {
      auto base = currentSettings();
      base.outputDirectory.clear();
      const auto blocker = QSignalBlocker{outputFolder};
      outputFolder->setText(sourceBuildOutputDirectory(base));
    }
    outputFolder->setReadOnly(outputMode->currentIndex() == 0);
    chooseOutput->setEnabled(outputMode->currentIndex() == 1);
    const auto next = sourceBuildOutputFiles(savedVmf, currentSettings(), false).front();
    plannedOutput->setText(next);
    plannedOutput->setToolTip(next);
    updateStatus();
  };
  connect(outputMode, &QComboBox::currentIndexChanged, this, updateOutput);
  connect(outputFolder, &QLineEdit::textChanged, this, updateOutput);
  connect(edits[3], &QLineEdit::textChanged, this, updateOutput);
  updateOutput();
  if (SourceBuild::isSourceBsp(plannedOutput->text()))
  {
    lastOutput->setText(plannedOutput->text());
    openOutput->setEnabled(true);
  }
  connect(target, &QComboBox::currentIndexChanged, this, updateStatus);
  connect(arguments, &QPlainTextEdit::textChanged, this, updateStatus);
  const auto drafts = std::make_shared<QMap<int, SourceBuildSettings>>();
  const auto activeFamily = std::make_shared<int>(compilers->currentIndex());
  const auto switching = std::make_shared<bool>(false);
  const auto refreshCompilerFamily = [compilers, activeFamily, switching, updateStatus] {
    if (*switching)
    {
      return;
    }
    const auto blocker = QSignalBlocker{compilers};
    compilers->setCurrentIndex(0);
    *activeFamily = 0;
    updateStatus();
  };
  for (auto i = 0; i < 4; ++i)
  {
    connect(edits[i], &QLineEdit::textChanged, this, refreshCompilerFamily);
  }
  // The output contract is shared, not an argument-family ownership change.
  const auto stock = std::make_shared<SourceBuildSettings>(
    sourceBuildSettingsForGameDirectory(original->gameDirectory));
  const auto external =
    std::make_shared<std::optional<SourceBuildSettings>>(probeTools(*stock));
  if (!*external)
  {
    *external = probeTools(
      *stock,
      {QFileInfo{original->vbsp}.absolutePath(),
       QCoreApplication::applicationDirPath()
         + "/../Hammer++ Compilers/tools++_windows"});
  }
  auto* model = qobject_cast<QStandardItemModel*>(compilers->model());
  const auto supportsTools = [=] {
    const auto base = sourceBuildSettingsForGameDirectory(edits[3]->text());
    return base.bspTarget == SourceBspTarget::Css20
           || (base.bspTarget == SourceBspTarget::Strata25 && allowLegacy->isChecked());
  };
  const auto updateFamilies = [=] {
    const auto supported = supportsTools();
    download->setVisible(sourceToolsDownloadSupported() || external->has_value());
    const auto active = compilers->currentIndex() == 2 && external->has_value()
                        && edits[0]->text() == external->value().vbsp
                        && edits[1]->text() == external->value().vvis
                        && edits[2]->text() == external->value().vrad;
    download->setEnabled(!downloader->running() && supported && !active);
    download->setText(
      active      ? tr("Tools++ ready")
      : *external ? tr("Use Tools++")
                  : tr("Download Tools++…"));
    download->setToolTip(
      tr(
        "Optional direct publisher download for Linux x86-64. Requires CSS or explicit "
        "Momentum BSP20 compatibility. Hash-verified; no bundled SDK/game assets. "
        "No preferences are saved until Build.")
      + (*external ? tr("\nDiscovered folder: %1").arg(QFileInfo{external->value().vbsp}.absolutePath()) : QString{}));
    model->item(1)->setEnabled(!stock->vbsp.isEmpty());
    model->item(2)->setEnabled(external->has_value());
    compilers->setItemText(
      1,
      stock->vbsp.isEmpty() ? tr("Stock tools - unavailable for selected game")
                            : tr("Matching stock tools (recommended)"));
    compilers->setItemText(
      2,
      *external ? tr("Hammer++ / Tools++ (BSP20)")
                : tr("Tools++ - unavailable / unsupported branch"));
  };
  updateFamilies();
  connect(edits[3], &QLineEdit::textChanged, this, [=] { updateFamilies(); });
  connect(adoptGame, &QPushButton::clicked, this, [=, this] {
    const auto next = sourceBuildSettingsForGameDirectory(edits[3]->text());
    if (
      next.bspTarget == SourceBspTarget::Generic
      || !QFileInfo{next.gameDirectory + "/gameinfo.txt"}.isFile())
    {
      QMessageBox::warning(
        this,
        tr("Runtime game setup"),
        tr(
          "Select a CSS cstrike or Momentum game folder containing gameinfo.txt, "
          "or use Advanced for explicit custom paths and output contract."));
      return;
    }
    *switching = true;
    {
      const auto blocker = QSignalBlocker{allowLegacy};
      allowLegacy->setChecked(false);
    }
    *stock = next;
    *external = probeTools(next);
    if (!*external)
    {
      *external = probeTools(
        next,
        {QFileInfo{original->vbsp}.absolutePath(),
         QCoreApplication::applicationDirPath()
           + "/../Hammer++ Compilers/tools++_windows"});
    }
    auto settings = next;
    settings.stagingDirectory = edits[4]->text();
    drafts->clear();
    populate(settings);
    *activeFamily = compilers->currentIndex();
    *switching = false;
    selectedGame->setText(
      tr("Game: %1").arg(sourceAssetGameName(pathFromQString(settings.gameDirectory))));
    selectedGame->setToolTip(settings.gameDirectory);
    updateFamilies();
    updateStatus();
  });
  connect(chooseTools, &QPushButton::clicked, this, [=, this] {
    const auto folder = QFileDialog::getExistingDirectory(
      this,
      tr("Select folder containing vbsp++, vvis++ and vrad++"),
      QCoreApplication::applicationDirPath() + "/../Hammer++ Compilers");
    if (folder.isEmpty())
    {
      return;
    }
    auto tools = probeTools(currentSettings(), {folder});
    if (!tools)
    {
      QMessageBox::warning(
        this,
        tr("Tools++ incompatible or incomplete"),
        tr(
          "Choose a complete vbsp++ / vvis++ / vrad++ toolset for BSP20. "
          "For Momentum, explicitly allow BSP20 compatibility above. "
          "These compilers do not emit Momentum/Strata BSP25."));
      return;
    }
    tools->compilerFamily = 2;
    drafts->insert(*activeFamily, currentSettings());
    *external = tools;
    drafts->insert(2, *tools);
    *switching = true;
    populate(*tools);
    *activeFamily = 2;
    *switching = false;
    updateFamilies();
    updateStatus();
  });
  connect(
    compilers,
    &QComboBox::currentIndexChanged,
    this,
    [currentSettings,
     edits,
     compilerArguments,
     argumentMembers,
     compilers,
     drafts,
     activeFamily,
     switching,
     stock,
     external,
     target,
     allowLegacy,
     updateStatus,
     original](const int index) {
      if (*switching)
      {
        return;
      }
      auto previous = currentSettings();
      previous.compilerFamily = *activeFamily;
      drafts->insert(*activeFamily, previous);
      auto selected = std::optional<SourceBuildSettings>{};
      if (drafts->contains(index))
      {
        selected = drafts->value(index);
      }
      else if (index == 1 && !stock->vbsp.isEmpty())
      {
        selected = *stock;
      }
      else if (index == 2)
      {
        selected = *external;
      }
      else if (index == 0)
      {
        selected = previous;
      }
      const auto momentum =
        sourceBuildSettingsForGameDirectory(previous.gameDirectory).bspTarget
        == SourceBspTarget::Strata25;
      if (index == 2 && momentum && !allowLegacy->isChecked())
        selected.reset();
      if (!selected)
      {
        const auto blocker = QSignalBlocker{compilers};
        compilers->setCurrentIndex(*activeFamily);
        return;
      }
      *switching = true;
      if (momentum && index == 2)
      {
        target->setCurrentIndex(static_cast<int>(SourceBspTarget::Css20));
      }
      else if (momentum && index == 1 && *activeFamily == 2)
      {
        target->setCurrentIndex(static_cast<int>(SourceBspTarget::Strata25));
      }
      original->vbspArguments = selected->vbspArguments;
      original->vvisArguments = selected->vvisArguments;
      original->vradArguments = selected->vradArguments;
      edits[0]->setText(selected->vbsp);
      edits[1]->setText(selected->vvis);
      edits[2]->setText(selected->vrad);
      for (size_t i = 0; i < compilerArguments.size(); ++i)
      {
        compilerArguments[i]->setPlainText(((*selected).*argumentMembers[i]).join('\n'));
      }
      *activeFamily = index;
      *switching = false;
      updateStatus();
    });
  connect(compilers, &QComboBox::currentIndexChanged, this, updateFamilies);
  for (size_t i = 0; i < 3; ++i)
  {
    // Runs after refreshCompilerFamily has moved a manual edit to Custom.
    connect(edits[i], &QLineEdit::textChanged, this, updateFamilies);
  }
  const auto selectDiscoveredTools = [=] {
    if (!*external || !supportsTools())
    {
      return;
    }
    if (compilers->currentIndex() != 2)
    {
      // Restore this family's argument draft before rebinding discovered paths.
      compilers->setCurrentIndex(2);
    }
    const auto previousSwitching = *switching;
    *switching = true;
    edits[0]->setText(external->value().vbsp);
    edits[1]->setText(external->value().vvis);
    edits[2]->setText(external->value().vrad);
    *switching = previousSwitching;
    target->setCurrentIndex(static_cast<int>(SourceBspTarget::Css20));
    updateFamilies();
    updateStatus();
  };
  const auto autoSelectDiscoveredTools = [=] {
    // Never replace configured/partly entered manual tools. Momentum's BSP20
    // override still requires explicit checkbox consent before discovery succeeds.
    if (
      *external && compilers->currentIndex() == 0 && edits[0]->text().trimmed().isEmpty()
      && edits[1]->text().trimmed().isEmpty() && edits[2]->text().trimmed().isEmpty())
    {
      selectDiscoveredTools();
    }
  };
  connect(adoptGame, &QPushButton::clicked, this, autoSelectDiscoveredTools);
  connect(download, &QPushButton::clicked, this, [=, this] {
    if (!supportsTools() || downloader->running())
      return;
    if (*external)
    {
      selectDiscoveredTools();
      return;
    }
    auto consent = QMessageBox{
      QMessageBox::Question,
      tr("Download third-party Tools++?"),
      tr(
        "Download Linux x86-64 compilers directly from ficool2's official release?\n\n"
        "These are third-party executables, not bundled with or licensed by SourceBroom. "
        "Review the publisher's terms below. The publisher requires permission before "
        "redistributing the compilers in a mod. Do not redistribute this download "
        "without the required permission. You must supply a properly licensed game.\n\n"
        "Installs a pinned, SHA-256-verified package in your per-user application data. "
        "Setup does not run it. Stock tools and your original maps stay untouched. "
        "Tools++ uses the BSP20 contract here, not native Momentum BSP25.\n\n"
        "Publisher: %1\nDownload: %2\nSHA-256: %3")
        .arg(
          sourceToolsPublisherUrl(),
          sourceToolsDownloadUrl(),
          QString::fromLatin1(sourceToolsDownloadSha256())),
      QMessageBox::Yes | QMessageBox::No,
      this};
    consent.setDefaultButton(QMessageBox::No);
    consent.setTextInteractionFlags(
      Qt::TextSelectableByMouse | Qt::LinksAccessibleByMouse);
    if (consent.exec() != QMessageBox::Yes)
      return;
    downloadProgress->setRange(0, 0);
    downloadProgress->show();
    cancelDownload->show();
    downloader->start();
    updateFamilies();
    updateStatus();
  });
  connect(
    downloader,
    &SourceToolDownloader::finished,
    this,
    [=](const bool success, const QString& message) {
      downloadProgress->hide();
      cancelDownload->hide();
      log->append(message.toHtmlEscaped());
      if (success)
      {
        *external = probeTools(currentSettings());
        if (*external)
        {
          selectDiscoveredTools();
        }
      }
      updateFamilies();
      updateStatus();
    });
  connect(allowLegacy, &QCheckBox::toggled, this, [=, this](const bool checked) {
    const auto runtime = sourceBuildSettingsForGameDirectory(edits[3]->text()).bspTarget;
    if (
      !checked && runtime == SourceBspTarget::Strata25 && compilers->currentIndex() == 2)
    {
      compilers->setCurrentIndex(stock->vbsp.isEmpty() ? 0 : 1);
      target->setCurrentIndex(static_cast<int>(SourceBspTarget::Strata25));
    }
    *external = probeTools(currentSettings());
    if (!*external)
    {
      *external = probeTools(
        currentSettings(),
        {QFileInfo{edits[0]->text()}.absolutePath(),
         QCoreApplication::applicationDirPath()
           + "/../Hammer++ Compilers/tools++_windows"});
    }
    updateFamilies();
    autoSelectDiscoveredTools();
    updateStatus();
  });
  connect(detect, &QPushButton::clicked, this, [compilers, stock] {
    if (!stock->vbsp.isEmpty())
    {
      compilers->setCurrentIndex(1);
    }
  });
  for (auto* control : {fastVis, fastLight, finalLight})
  {
    connect(
      control,
      &QCheckBox::clicked,
      this,
      [control,
       fastVis,
       fastLight,
       finalLight,
       currentSettings,
       compilerArguments,
       updateStatus] {
        if (control == fastLight && fastLight->isChecked())
        {
          finalLight->setChecked(false);
        }
        if (control == finalLight && finalLight->isChecked())
        {
          fastLight->setChecked(false);
        }
        auto s = currentSettings();
        mergeSourceBuildOptions(
          s.vvisArguments,
          s.vradArguments,
          {fastVis->isChecked(), fastLight->isChecked(), finalLight->isChecked(), false});
        const auto blockVis = QSignalBlocker{compilerArguments[1]};
        const auto blockRad = QSignalBlocker{compilerArguments[2]};
        compilerArguments[1]->setPlainText(s.vvisArguments.join('\n'));
        compilerArguments[2]->setPlainText(s.vradArguments.join('\n'));
        updateStatus();
      });
  }
  for (auto* args : compilerArguments)
  {
    connect(args, &QPlainTextEdit::textChanged, this, updateStatus);
  }
  updateStatus();
  autoSelectDiscoveredTools();
  updateFamilies();
  const auto start = [=, this](const bool run) {
    auto settings = currentSettings();
    if (outputMode->currentIndex() == 1 && outputFolder->text().trimmed().isEmpty())
      return;
    auto existing = QStringList{};
    for (const auto& path : sourceBuildOutputFiles(savedVmf, settings, run))
    {
      if (QFileInfo::exists(path) || QFileInfo{path}.isSymLink())
      {
        auto approval = SourceBuildOutputApproval{};
        approval.path = sourceBuildResolvedOutput(path);
        if (!sourceBuildOutputSnapshot(approval.path, approval.digest, approval.identity))
        {
          QMessageBox::warning(
            this,
            tr("Compiled map destination"),
            tr("Cannot replace a linked, non-regular or unreadable destination:\n%1")
              .arg(path));
          return;
        }
        existing << approval.path;
        settings.approvedOutputs.push_back(std::move(approval));
      }
    }
    if (!existing.isEmpty())
    {
      const auto answer = QMessageBox::question(
        this,
        tr("Rebuild and replace compiled BSP?"),
        tr(
          "Rebuild from the currently saved VMF and replace these compiled BSP "
          "files?\n\n%1\n\n"
          "The existing BSP files are kept unless the new build succeeds. "
          "Compiling does not modify your VMF file. "
          "The destination is checked again before replacement.")
          .arg(existing.join('\n')),
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::No);
      if (answer != QMessageBox::Yes)
        return;
    }
    log->clear();
    locations->clear();
    leak->clear();
    saveSourceBuildSettings(settings, gameDirectory);
    advanced->setEnabled(false);
    fields->setEnabled(false);
    setup->setEnabled(false);
    destinationBox->setEnabled(false);
    build->setEnabled(false);
    play->setEnabled(false);
    tools->setEnabled(false);
    close->setEnabled(false);
    m_build->start(savedVmf, settings, run);
  };
  connect(build, &QPushButton::clicked, this, [start] { start(false); });
  connect(play, &QPushButton::clicked, this, [start] { start(true); });
  connect(close, &QPushButton::clicked, this, &QDialog::reject);
  connect(tools, &QPushButton::clicked, this, [this, savedVmf, target] {
    auto* dialog = new SourceToolsDialog{
      this, savedVmf, static_cast<SourceBspTarget>(target->currentIndex())};
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(
      dialog,
      &SourceToolsDialog::navigateToPosition,
      this,
      &SourceBuildDialog::navigateToPosition);
    connect(
      dialog,
      &SourceToolsDialog::navigateToCameraView,
      this,
      &SourceBuildDialog::navigateToCameraView);
    dialog->show();
  });
  connect(m_build, &SourceBuild::output, this, [log](const QString& text) {
    log->moveCursor(QTextCursor::End);
    log->insertPlainText(text);
    log->ensureCursorVisible();
  });
  connect(m_build, &SourceBuild::finished, this, [=, this](bool, const QString&) {
    destinationBox->setEnabled(true);
    const auto path = m_build->compiledBspPath();
    if (!path.isEmpty())
    {
      lastOutput->setText(path);
      lastOutput->setToolTip(path);
      openOutput->setEnabled(QFileInfo{path}.isFile());
    }
    advanced->setEnabled(true);
    fields->setEnabled(true);
    setup->setEnabled(true);
    tools->setEnabled(true);
    close->setEnabled(true);
    updateStatus();
  });
}

void SourceBuildDialog::reject()
{
  if (!m_build->running())
  {
    QDialog::reject();
  }
}

void SourceBuildDialog::closeEvent(QCloseEvent* event)
{
  if (m_build->running())
  {
    event->ignore();
  }
  else
  {
    QDialog::closeEvent(event);
  }
}
} // namespace tb::ui

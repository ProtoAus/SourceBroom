/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "ui/SourceBuild.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QUuid>
#include <QtEndian>

#include "mdl/PointTrace.h"
#include "mdl/SourceCapabilities.h"
#include "mdl/SourceContent.h"
#include "ui/QPathUtils.h"
#include "ui/SourceBuildOutput.h"
#include "ui/SourceDocumentReader.h"
#include "ui/SourceToolInstaller.h"

#include <algorithm>
#include <cmath>
#include <exception>
#include <sstream>
#include <utility>

namespace tb::ui
{
namespace
{
const auto settingsKeys = QStringList{
  "vbsp",
  "vvis",
  "vrad",
  "gameDirectory",
  "stagingDirectory",
  "engine",
  "engineWorkingDirectory",
  "mapsDirectory"};

QStringList settingsPaths(const SourceBuildSettings& s)
{
  return {
    s.vbsp,
    s.vvis,
    s.vrad,
    s.gameDirectory,
    s.stagingDirectory,
    s.engine,
    s.engineWorkingDirectory,
    s.mapsDirectory};
}

void setSettingsPaths(SourceBuildSettings& s, const QStringList& paths)
{
  s.vbsp = paths[0];
  s.vvis = paths[1];
  s.vrad = paths[2];
  s.gameDirectory = paths[3];
  s.stagingDirectory = paths[4];
  s.engine = paths[5];
  s.engineWorkingDirectory = paths[6];
  s.mapsDirectory = paths[7];
}

QString normalizedGameDirectory(const QString& path)
{
  if (path.isEmpty())
  {
    return {};
  }
  const auto info = QFileInfo{path};
  auto result =
    QDir::cleanPath(info.exists() ? info.canonicalFilePath() : info.absoluteFilePath());
#ifdef Q_OS_WIN
  result = result.toCaseFolded();
#endif
  return result;
}

QString profileGroup(const QString& gameDirectory)
{
  const auto key = QCryptographicHash::hash(
    normalizedGameDirectory(gameDirectory).toUtf8(), QCryptographicHash::Sha256);
  return "SourceBroom/SourceBuild/profiles/" + QString::fromLatin1(key.toHex());
}

SourceBuildSettings readSettings(QSettings& prefs, SourceBuildSettings s)
{
  auto paths = settingsPaths(s);
  for (auto i = 0; i < paths.size(); ++i)
  {
    paths[i] = prefs.value(settingsKeys[i], paths[i]).toString();
  }
  setSettingsPaths(s, paths);
  // Legacy profiles without an explicit contract remain Generic, not path-inferred.
  const auto target = prefs.value("bspTarget", 0).toInt();
  s.bspTarget = target == 1   ? SourceBspTarget::Css20
                : target == 2 ? SourceBspTarget::Strata25
                              : SourceBspTarget::Generic;
  s.compilerFamily = prefs.value("compilerFamily", -1).toInt();
  s.allowLegacyBsp20 = prefs.value("allowLegacyBsp20", false).toBool();
  s.outputDirectory = prefs.value("outputDirectory", s.outputDirectory).toString();
  s.vbspArguments = prefs.value("vbspArguments", s.vbspArguments).toStringList();
  s.vvisArguments = prefs.value("vvisArguments", s.vvisArguments).toStringList();
  s.vradArguments = prefs.value("vradArguments", s.vradArguments).toStringList();
  s.launchArguments = prefs.value("launchArguments", s.launchArguments).toStringList();
  return s;
}

void writeSettings(QSettings& prefs, const SourceBuildSettings& s)
{
  const auto paths = settingsPaths(s);
  for (auto i = 0; i < paths.size(); ++i)
  {
    prefs.setValue(settingsKeys[i], paths[i]);
  }
  prefs.setValue("outputDirectory", s.outputDirectory);
  prefs.setValue("compilerFamily", s.compilerFamily);
  prefs.setValue("allowLegacyBsp20", s.allowLegacyBsp20);
  prefs.setValue("bspTarget", static_cast<int>(s.bspTarget));
  prefs.setValue("vbspArguments", s.vbspArguments);
  prefs.setValue("vvisArguments", s.vvisArguments);
  prefs.setValue("vradArguments", s.vradArguments);
  prefs.setValue("launchArguments", s.launchArguments);
}
} // namespace

SourceBuildOptions parseSourceBuildOptions(
  const QStringList& vvis, const QStringList& vrad)
{
  const auto count = [](const QStringList& args, const QString& token) {
    return args
      .filter(
        QRegularExpression{
          "^" + QRegularExpression::escape(token) + "$",
          QRegularExpression::CaseInsensitiveOption})
      .size();
  };
  const auto visibility = count(vvis, "-fast");
  const auto fast = count(vrad, "-fast");
  const auto final = count(vrad, "-final");
  return {
    visibility > 0,
    fast > 0,
    final > 0,
    visibility > 1 || fast > 1 || final > 1 || (fast && final)};
}

void mergeSourceBuildOptions(
  QStringList& vvis, QStringList& vrad, const SourceBuildOptions& options)
{
  const auto remove = [](QStringList& args, const QStringList& tokens) {
    for (auto i = args.size(); i > 0; --i)
    {
      if (tokens.contains(args[i - 1], Qt::CaseInsensitive))
      {
        args.removeAt(i - 1);
      }
    }
  };
  remove(vvis, {"-fast"});
  remove(vrad, {"-fast", "-final"});
  if (options.fastVisibility)
  {
    vvis.append("-fast");
  }
  if (options.fastLighting)
  {
    vrad.append("-fast");
  }
  else if (options.finalLighting)
  {
    vrad.append("-final");
  }
}

int sourceBuildCompilerFamily(const SourceBuildSettings& s)
{
  if (s.compilerFamily == 0)
  {
    return 0;
  }
  const auto stock = sourceBuildSettingsForGameDirectory(s.gameDirectory);
  if (
    !stock.vbsp.isEmpty() && s.vbsp == stock.vbsp && s.vvis == stock.vvis
    && s.vrad == stock.vrad && s.bspTarget == stock.bspTarget)
  {
    return 1;
  }
  if (s.bspTarget == SourceBspTarget::Css20)
  {
    const auto tools =
      sourceBuildToolsPlusPlusSettings(s, {QFileInfo{s.vbsp}.absolutePath()});
    if (tools && tools->vbsp == s.vbsp && tools->vvis == s.vvis && tools->vrad == s.vrad)
    {
      return 2;
    }
  }
  return 0;
}

SourceBuildSettings sourceBuildSettingsForGameDirectory(const QString& gameDirectory)
{
  auto s = SourceBuildSettings{};
  s.stagingDirectory =
    QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/source-builds";
  s.launchArguments = {"-game", "{game}", "+map", "{map}"};
  if (gameDirectory.isEmpty())
  {
    return s;
  }
  s.gameDirectory = QDir::cleanPath(QFileInfo{gameDirectory}.absoluteFilePath());
  s.mapsDirectory = s.gameDirectory + "/maps";
  const auto game = QFileInfo{s.gameDirectory}.fileName().toLower();
  const auto root = QFileInfo{s.gameDirectory}.dir().absolutePath();
  if (game != "cstrike" && game != "momentum")
  {
    // A gameinfo.txt alone cannot identify an arbitrary Source branch/toolchain.
    return s;
  }
  const auto momentum = game == "momentum";
  s.bspTarget = momentum ? SourceBspTarget::Strata25 : SourceBspTarget::Css20;
  s.engineWorkingDirectory = root;
#ifdef Q_OS_WIN
  const auto suffix = QString{".exe"};
  const auto bins =
    momentum ? QStringList{"bin/win64", "bin"} : QStringList{"bin/x64", "bin"};
  const auto engines = momentum ? QStringList{"bin/win64/momentum.exe", "momentum.exe"}
                                : QStringList{"cstrike_win64.exe", "hl2.exe"};
#else
  const auto suffix = QString{};
  const auto bins = QStringList{"bin/linux64", "bin"};
  const auto engines = momentum ? QStringList{"bin/linux64/momentum", "momentum"}
                                : QStringList{"cstrike_linux64", "hl2.sh", "hl2_linux"};
#endif
  for (const auto& bin : bins)
  {
    const auto directory = root + "/" + bin;
    const auto vbsp = directory + "/vbsp" + suffix;
    const auto vvis = directory + "/vvis" + suffix;
    const auto vrad = directory + "/vrad" + suffix;
    if (
      QFileInfo{vbsp}.isFile() && QFileInfo{vbsp}.isExecutable()
      && QFileInfo{vvis}.isFile() && QFileInfo{vvis}.isExecutable()
      && QFileInfo{vrad}.isFile() && QFileInfo{vrad}.isExecutable())
    {
      // Never silently mix architectures/directories or borrow another game's tools.
      s.vbsp = vbsp;
      s.vvis = vvis;
      s.vrad = vrad;
      break;
    }
  }
  for (const auto& engine : engines)
  {
    const auto path = root + "/" + engine;
    if (QFileInfo{path}.isFile() && QFileInfo{path}.isExecutable())
    {
      s.engine = path;
      break;
    }
  }
  return s;
}

std::optional<SourceBuildSettings> sourceBuildToolsPlusPlusSettings(
  const SourceBuildSettings& base, const QStringList& searchRoots)
{
  // These compilers always emit BSP20. A Momentum runtime may explicitly opt
  // into that compatibility contract, but must never label its output BSP25.
  const auto runtime = sourceBuildSettingsForGameDirectory(base.gameDirectory).bspTarget;
  if (base.bspTarget != SourceBspTarget::Css20
      || (runtime != SourceBspTarget::Css20
          && !(runtime == SourceBspTarget::Strata25 && base.allowLegacyBsp20)))
  {
    return std::nullopt;
  }
  auto roots = searchRoots;
  if (roots.isEmpty())
  {
    if (!base.gameDirectory.isEmpty())
    {
      const auto gameRoot = QFileInfo{base.gameDirectory}.dir().absolutePath();
      roots.append(
        {gameRoot + "/bin/linux64",
         gameRoot + "/bin/x64",
         gameRoot + "/bin/win64",
         gameRoot + "/bin",
         gameRoot,
         gameRoot + "/hammerplusplus"});
    }
    const auto app = QCoreApplication::applicationDirPath();
    roots.append(
      {app, app + "/compilers", QDir{app}.absoluteFilePath("../Hammer++ Compilers")});
    const auto cached = sourceToolsInstallDirectory();
    if (!cached.isEmpty())
    {
      roots.append(cached);
    }
  }
#ifdef Q_OS_WIN
  const auto suffix = QString{".exe"};
#else
  const auto suffix = QString{};
#endif
  for (const auto& root : roots)
  {
    if (!QDir::isAbsolutePath(root))
    {
      continue;
    }
    for (const auto& candidate :
         {root, root + "/tools++_windows", root + "/tools++_linux"})
    {
      const auto directory = QDir::cleanPath(candidate);
      const auto vbsp = directory + "/vbsp++" + suffix;
      const auto vvis = directory + "/vvis++" + suffix;
      const auto vrad = directory + "/vrad++" + suffix;
      if (
        QFileInfo{vbsp}.isFile() && QFileInfo{vbsp}.isExecutable()
        && QFileInfo{vvis}.isFile() && QFileInfo{vvis}.isExecutable()
        && QFileInfo{vrad}.isFile() && QFileInfo{vrad}.isExecutable())
      {
        auto result = base;
        result.compilerFamily = 2;
        result.vbsp = vbsp;
        result.vvis = vvis;
        result.vrad = vrad;
        result.vbspArguments.clear();
        result.vvisArguments.clear();
        // This external family supports CPU mode; stock VRAD does not. Avoid
        // hanging default GPU probing on systems without a supported GPU.
        result.vradArguments = {"-cpu"};
        return result;
      }
    }
  }
  return std::nullopt;
}

SourceBuildDiscovery discoverSourceBuildSettings(const QStringList& steamRoots)
{
  auto roots = std::vector<std::filesystem::path>{};
  for (const auto& root : steamRoots)
  {
    roots.push_back(pathFromQString(root));
  }
#ifdef Q_OS_WIN
  if (roots.empty())
  {
    const auto steam =
      QSettings{R"(HKEY_CURRENT_USER\Software\Valve\Steam)", QSettings::NativeFormat};
    const auto steamPath = steam.value("SteamPath").toString();
    if (!steamPath.isEmpty())
    {
      roots.push_back(pathFromQString(steamPath));
      const auto programFiles = qEnvironmentVariable("ProgramFiles(x86)");
      if (!programFiles.isEmpty())
      {
        roots.push_back(pathFromQString(programFiles + "/Steam"));
      }
    }
  }
#endif
  auto result = SourceBuildDiscovery{};
  const auto games = mdl::sourceInstalledGames(roots);
  if (games.is_error())
  {
    result.diagnostics.push_back(
      "Steam discovery failed: "
      + QString::fromStdString(std::get<Error>(games.error()).msg));
    return result;
  }
  for (const auto& game : games.value())
  {
    result.installations.push_back(
      sourceBuildSettingsForGameDirectory(pathAsQPath(game)));
  }
  if (result.installations.empty())
  {
    result.diagnostics.push_back(
      "No Steam Source installations found. Choose the game's folder containing "
      "gameinfo.txt; games and SDK tools must already be installed.");
  }
  return result;
}

QStringList sourceBuildSetupProblems(const SourceBuildSettings& s, const bool play)
{
  auto problems = QStringList{};
  if (
    s.compilerFamily == 2
    && sourceBuildSettingsForGameDirectory(s.gameDirectory).bspTarget
         == SourceBspTarget::Strata25
    && (!s.allowLegacyBsp20 || s.bspTarget != SourceBspTarget::Css20))
  {
    problems << "Momentum Tools++ builds require explicit BSP20 compatibility; Tools++ "
                "does not emit BSP25.";
  }
  if (
    !QDir::isAbsolutePath(s.gameDirectory)
    || !QFileInfo{s.gameDirectory + "/gameinfo.txt"}.isFile())
  {
    problems.push_back("Choose a game folder containing gameinfo.txt.");
  }
  for (const auto& [name, path] :
       {std::pair{QString{"VBSP"}, s.vbsp},
        std::pair{QString{"VVIS"}, s.vvis},
        std::pair{QString{"VRAD"}, s.vrad}})
  {
    if (
      !QFileInfo{path}.isAbsolute() || !QFileInfo{path}.isFile()
      || !QFileInfo{path}.isExecutable())
    {
      problems.push_back(name + " is missing. Install the matching game's SDK/tools "
        "or select its executable manually.");
    }
  }
  for (const auto& args : {s.vbspArguments, s.vvisArguments, s.vradArguments})
  {
    auto precedingOption = QString{};
    for (const auto& arg : args)
    {
      const auto token = QString{arg}.remove('"').trimmed().toLower();
      // Only known value-taking switches may consume a separate operand. Unknown
      // switches remain lossless drafts, but cannot smuggle a second input map.
      const auto valueOptions =
        QStringList{"-threads", "-bounce", "-extrasky", "-lights", "-materialpath"};
      if (!token.startsWith('-') && !valueOptions.contains(precedingOption))
      {
        problems.push_back(
          "Compiler extras contain an unowned positional operand; the pipeline supplies "
          "the map.");
      }
      if (
        token == "-game" || token.startsWith("-game=") || token.startsWith("-game ")
        || token.startsWith("-game\t") || token.endsWith(".vmf") || token.endsWith(".bsp")
        || token.contains('\n') || token.contains('\r'))
      {
        problems.push_back(
          "Compiler extras must not override pipeline-owned -game or map operands.");
      }
      precedingOption = token.startsWith('-') ? token : QString{};
    }
  }
  if (
    sourceBuildCompilerFamily(s) == 1
    && parseSourceBuildOptions(s.vvisArguments, s.vradArguments).custom)
  {
    problems.push_back(
      "Custom managed options: duplicate -fast/-final or conflicting lighting flags. "
      "Normalize using the common controls or edit Advanced.");
  }
  const auto destination = sourceBuildOutputDirectory(s);
  if (
    !QDir::isAbsolutePath(destination)
    || (QFileInfo{destination}.exists() && !QFileInfo{destination}.isDir()))
    problems.push_back(
      "Choose an absolute compiled output folder (default: selected game/maps).");
  if (!QDir::isAbsolutePath(s.stagingDirectory) || s.toolTimeoutMs <= 0)
  {
    problems.push_back("Choose an absolute staging folder and a positive tool timeout.");
  }
  if (play)
  {
    if (
      !QFileInfo{s.engine}.isAbsolute() || !QFileInfo{s.engine}.isFile()
      || !QFileInfo{s.engine}.isExecutable())
    {
      problems.push_back("Choose the game's engine executable for Build & Play.");
    }
    if (
      !QDir::isAbsolutePath(s.engineWorkingDirectory)
      || !QFileInfo{s.engineWorkingDirectory}.isDir())
    {
      problems.push_back("Choose an existing absolute engine working folder.");
    }
    if (!QDir::isAbsolutePath(s.mapsDirectory))
    {
      problems.push_back("Choose an absolute runtime maps folder.");
    }
    if (!s.launchArguments.join('\n').contains("{map}"))
    {
      problems.push_back("Launch arguments must contain {map}.");
    }
  }
  return problems;
}

SourceBuildSettings defaultSourceBuildSettings(const SourceBuildTarget target)
{
  auto s = sourceBuildSettingsForGameDirectory({});
  const auto expected =
    target == SourceBuildTarget::CounterStrikeSource ? "cstrike" : "momentum";
  for (const auto& installation : discoverSourceBuildSettings().installations)
  {
    if (
      QFileInfo{installation.gameDirectory}.fileName().compare(
        expected, Qt::CaseInsensitive)
      == 0)
    {
      s = installation;
      break;
    }
  }
  s.bspTarget = target == SourceBuildTarget::CounterStrikeSource
                  ? SourceBspTarget::Css20
                  : SourceBspTarget::Strata25;
  if (target == SourceBuildTarget::FteSurf)
  {
    // Optional runtime; never assume a developer-specific C:/FTESurf installation.
    s.engine = QStandardPaths::findExecutable("ftesurf64");
    s.engineWorkingDirectory =
      s.engine.isEmpty() ? QString{} : QFileInfo{s.engine}.absolutePath();
    s.mapsDirectory =
      s.engine.isEmpty() ? QString{} : s.engineWorkingDirectory + "/ftesurf/maps";
    s.launchArguments = {"+cfg_save_auto", "0", "+map", "{map}"};
  }
  return s;
}

SourceBuildSettings loadSourceBuildSettings(const QString& gameDirectory)
{
  auto s = sourceBuildSettingsForGameDirectory(gameDirectory);
  if (gameDirectory.isEmpty())
  {
    for (const auto& installation : discoverSourceBuildSettings().installations)
    {
      if (installation.bspTarget != SourceBspTarget::Generic)
      {
        s = installation;
        break;
      }
    }
  }
  auto prefs = QSettings{};
  if (!gameDirectory.isEmpty())
  {
    prefs.beginGroup(profileGroup(gameDirectory));
    if (prefs.contains("gameDirectory"))
    {
      return readSettings(prefs, std::move(s));
    }
    prefs.endGroup();
  }
  prefs.beginGroup("SourceBroom/SourceBuild");
  // New global records carry the document scope independently of an Advanced
  // compiler-game override. Only genuinely legacy records infer scope from tools.
  const auto savedScope =
    prefs.value("selectedGameDirectory", prefs.value("gameDirectory")).toString();
  if (
    prefs.contains("gameDirectory")
    && (gameDirectory.isEmpty() || normalizedGameDirectory(savedScope) == normalizedGameDirectory(gameDirectory)))
  {
    return readSettings(prefs, std::move(s));
  }
  return s;
}

void saveSourceBuildSettings(
  const SourceBuildSettings& s, const QString& selectedGameDirectory)
{
  const auto scope =
    selectedGameDirectory.isEmpty() ? s.gameDirectory : selectedGameDirectory;
  auto prefs = QSettings{};
  prefs.beginGroup("SourceBroom/SourceBuild");
  writeSettings(prefs, s);
  prefs.setValue("selectedGameDirectory", normalizedGameDirectory(scope));
  prefs.endGroup();
  if (!scope.isEmpty())
  {
    prefs.beginGroup(profileGroup(scope));
    writeSettings(prefs, s);
  }
}

QString SourceBuildTextDecoder::consume(const QByteArrayView bytes)
{
  const QString decoded = m_decoder(bytes);
  auto text = QString{};
  const auto append = [&](const QChar ch) {
    const auto value = ch.unicode();
    if (ch == '\r')
    {
      text += '\n';
      m_afterCarriageReturn = true;
    }
    else if (
      ch == '\n' || ch == '\t' || (value >= 0x20 && !(value >= 0x7f && value <= 0x9f)))
    {
      if (ch != '\n' || !m_afterCarriageReturn)
      {
        text += ch;
      }
      m_afterCarriageReturn = false;
    }
  };
  for (const auto ch : decoded)
  {
    const auto value = ch.unicode();
    // Broken control strings must not hide subsequent warning/error lines.
    if (ch == '\r' || ch == '\n')
    {
      m_state = State::Text;
      append(ch);
      continue;
    }
    switch (m_state)
    {
    case State::Text:
      if (value == 0x1b)
      {
        m_state = State::Escape;
      }
      else if (value == 0x9b)
      {
        m_state = State::Csi;
      }
      else if (value == 0x9d)
      {
        m_state = State::Osc;
      }
      else
      {
        append(ch);
      }
      break;
    case State::Escape:
      if (ch == '[')
      {
        m_state = State::Csi;
      }
      else if (ch == ']')
      {
        m_state = State::Osc;
      }
      else if (value != 0x1b && !(value >= 0x20 && value <= 0x2f))
      {
        m_state = State::Text;
      }
      break;
    case State::Csi:
      if (value == 0x1b)
      {
        m_state = State::Escape;
      }
      else if (value >= 0x40 && value <= 0x7e)
      {
        m_state = State::Text;
      }
      break;
    case State::Osc:
      if (value == 0x07 || value == 0x9c)
      {
        m_state = State::Text;
      }
      else if (value == 0x1b)
      {
        m_state = State::OscEscape;
      }
      break;
    case State::OscEscape:
      if (ch == '\\' || value == 0x07 || value == 0x9c)
      {
        m_state = State::Text;
      }
      else if (value != 0x1b)
      {
        m_state = State::Osc;
      }
      break;
    }
  }
  return text;
}

void SourceBuildTextDecoder::reset()
{
  m_decoder.resetState();
  m_state = State::Text;
  m_afterCarriageReturn = false;
}

SourceBuild::SourceBuild(QObject* parent)
  : QObject{parent}
{
  m_timeout.setSingleShot(true);
  connect(this, &SourceBuild::output, this, [this](const QString& text) {
    if (m_log.isOpen())
    {
      m_log.write(text.toUtf8());
      m_log.flush();
    }
  });
  connect(&m_timeout, &QTimer::timeout, this, [this] {
    m_timedOut = true;
    emit output("Compiler timed out; terminating this build's child process.\n");
    m_process.kill();
  });
  connect(&m_process, &QProcess::readyReadStandardOutput, this, [this] {
    consumeOutput(m_process.readAllStandardOutput(), m_stdout);
  });
  connect(&m_process, &QProcess::readyReadStandardError, this, [this] {
    consumeOutput(m_process.readAllStandardError(), m_stderr);
  });
  connect(&m_process, &QProcess::errorOccurred, this, [this](auto error) {
    emit output("Process error: " + m_process.errorString() + "\n");
    if (m_running && error == QProcess::FailedToStart)
    {
      fail("Could not start compiler: " + m_process.errorString());
    }
  });
  connect(&m_process, &QProcess::finished, this, [this](int code, auto status) {
    m_timeout.stop();
    consumeOutput(m_process.readAllStandardOutput(), m_stdout, true);
    consumeOutput(m_process.readAllStandardError(), m_stderr, true);
    if (!m_running)
    {
      return;
    }
    emit output(QString("Compiler exit code: %1\n").arg(code));
    if (m_step == 0)
    {
      inspectLeak();
    }
    if (m_timedOut || status != QProcess::NormalExit || code != 0)
    {
      fail("Compiler failed; no BSP will be promoted or launched.");
      return;
    }
    auto headerMessage = QString{};
    if (!validateBsp(m_bsp, m_settings.bspTarget, headerMessage))
    {
      fail(headerMessage);
      return;
    }
    emit output(headerMessage + "\n");
    ++m_step;
    runNext();
  });
}

bool SourceBuild::running() const
{
  return m_running;
}
QString SourceBuild::compiledBspPath() const
{
  return m_compiledBsp;
}
QString SourceBuild::retainedBuildDirectory() const
{
  return m_runDirectory;
}

SourceBuildCommand SourceBuild::compilerCommand(
  const SourceBuildSettings& s, const int step, const QString& stagedVmf)
{
  const auto program = step == 0 ? s.vbsp : step == 1 ? s.vvis : s.vrad;
  const auto input = step == 0 ? stagedVmf
                               : QFileInfo(stagedVmf).dir().filePath(
                                   QFileInfo(stagedVmf).completeBaseName() + ".bsp");
  auto arguments = step == 0   ? s.vbspArguments
                   : step == 1 ? s.vvisArguments
                               : s.vradArguments;
  arguments.append({"-game", s.gameDirectory, input});
  return {program, arguments, QFileInfo(stagedVmf).absolutePath()};
}

QStringList SourceBuild::engineArguments(
  const SourceBuildSettings& settings, const QString& mapName)
{
  auto result = settings.launchArguments;
  for (auto& arg : result)
  {
    arg.replace("{game}", settings.gameDirectory);
    arg.replace("{map}", mapName);
  }
  return result;
}

bool SourceBuild::isSourceBsp(const QString& path)
{
  auto file = QFile{path};
  // A Source BSP has a 1036-byte header (magic, version, 64 lump records, revision).
  return QFileInfo(path).isFile() && file.open(QIODevice::ReadOnly) && file.size() >= 1036
         && file.read(4) == "VBSP";
}

bool SourceBuild::validateBsp(
  const QString& path, const SourceBspTarget target, QString& message)
{
  if (!isSourceBsp(path))
  {
    message = "Compiler did not leave a complete VBSP header; refusing promotion.";
    return false;
  }
  auto file = QFile{path};
  if (!file.open(QIODevice::ReadOnly) || !file.seek(4))
  {
    message = "Cannot read staged BSP version.";
    return false;
  }
  const auto bytes = file.read(4);
  if (bytes.size() != 4)
  {
    message = "Truncated BSP version.";
    return false;
  }
  const auto version = qFromLittleEndian<qint32>(bytes.constData());
  const auto expected = target == SourceBspTarget::Css20      ? 20
                        : target == SourceBspTarget::Strata25 ? 25
                                                              : 0;
  message = QString("Staged VBSP header version %1; %2.")
              .arg(version)
              .arg(
                expected ? QString("required target version %1").arg(expected)
                         : QString("generic target, compatibility unknown"));
  if (expected && version != expected)
  {
    message += " Target mismatch: refusing promotion and launch.";
    return false;
  }
  return true;
}

namespace
{
std::optional<QVector3D> sourcePosition(const QStringList& fields)
{
  if (fields.size() != 3)
  {
    return std::nullopt;
  }
  auto values = QVector3D{};
  for (auto i = 0; i < 3; ++i)
  {
    auto ok = false;
    const auto value = fields[i].toDouble(&ok);
    if (!ok || !std::isfinite(value) || std::abs(value) > 1000000.0)
    {
      return std::nullopt;
    }
    values[i] = static_cast<float>(value);
  }
  return values;
}
} // namespace

SourceBuildDiagnostic parseSourceBuildDiagnostic(const QString& line)
{
  auto result = SourceBuildDiagnostic{line, std::nullopt, {}};
  static const auto coordinates =
    QRegularExpression{R"(\(\s*([-+\d.eE]+)[,\s]+([-+\d.eE]+)[,\s]+([-+\d.eE]+)\s*\))"};
  static const auto spatialHint = QRegularExpression{
    R"(\b(?:at|origin|position|entity|brush|side|leak(?:ed)?|warning|error)\b)",
    QRegularExpression::CaseInsensitiveOption};
  static const auto colorPrefix = QRegularExpression{
    R"(\b(?:rgb|rgba|color)\s*[:=]?\s*$)", QRegularExpression::CaseInsensitiveOption};
  if (spatialHint.match(line).hasMatch())
  {
    auto positions = coordinates.globalMatch(line);
    while (positions.hasNext())
    {
      const auto match = positions.next();
      if (colorPrefix.match(line.left(match.capturedStart())).hasMatch())
      {
        continue;
      }
      result.position =
        sourcePosition({match.captured(1), match.captured(2), match.captured(3)});
      if (result.position)
      {
        break;
      }
    }
  }
  static const auto reference = QRegularExpression{
    R"(\b(?:entity|brush)\s*(?:#|:)?\s*\d+\b)",
    QRegularExpression::CaseInsensitiveOption};
  auto matches = reference.globalMatch(line);
  while (matches.hasNext())
  {
    if (!result.reference.isEmpty())
    {
      result.reference += ", ";
    }
    result.reference += matches.next().captured();
  }
  return result;
}

bool validateSourceLeak(const QString& path, QString& error)
{
  auto file = QFile{path};
  const auto reject = [&error] {
    error =
      "Missing or invalid .lin: expected 2..65536 finite XYZ points, bounded "
      "coordinates and path length, and finite nonzero navigation directions; "
      "leak display refused.";
    return false;
  };
  if (
    QFileInfo(path).isSymLink() || !file.open(QIODevice::ReadOnly)
    || file.size() > 4 * 1024 * 1024)
  {
    return reject();
  }
  auto contents = QByteArray{};
  auto count = 0;
  auto length = 0.0;
  auto previous = QVector3D{};
  while (!file.atEnd())
  {
    const auto line = file.readLine(1025);
    if (line.size() > 1024)
    {
      return reject();
    }
    const auto fields = QString::fromLatin1(line).trimmed().split(
      QRegularExpression{"\\s+"}, Qt::SkipEmptyParts);
    const auto point = sourcePosition(fields);
    if (!point || ++count > 65536)
    {
      return reject();
    }
    if (count > 1)
    {
      const auto distance = (*point - previous).length();
      // Existing pointfile segmentation normalizes each segment; reject duplicates.
      if (distance == 0.0f)
      {
        return reject();
      }
      length += distance;
      if (length > 4000000.0)
      {
        return reject();
      }
    }
    previous = *point;
    contents += line;
  }
  if (count < 2)
  {
    return reject();
  }
  // Validate the exact bytes above using the same smoothing and segmentation as
  // navigation. Nonadjacent repeats can collapse into zero-length segments.
  auto stream = std::istringstream{contents.toStdString()};
  auto result = mdl::loadPointFile(stream);
  if (!result.is_success())
  {
    return reject();
  }
  auto trace = std::move(result).value();
  while (true)
  {
    const auto direction = trace.currentDirection();
    if (
      !std::isfinite(direction.x()) || !std::isfinite(direction.y())
      || !std::isfinite(direction.z()) || vm::squared_length(direction) == 0.0f)
    {
      return reject();
    }
    if (!trace.hasNextPoint())
    {
      break;
    }
    trace.advance();
  }
  error.clear();
  return true;
}

void SourceBuild::consumeOutput(
  const QByteArray& bytes, OutputChannel& channel, const bool flush)
{
  const auto text = channel.decoder.consume(bytes);
  if (!text.isEmpty())
  {
    emit output(text);
  }
  auto& pending = channel.pending;
  pending += text;
  while (pending.contains('\n'))
  {
    const auto end = pending.indexOf('\n');
    emit diagnostic(pending.left(end).left(16384).trimmed());
    pending.remove(0, end + 1);
  }
  // Avoid unbounded diagnostics buffering from malformed tool output.
  if (flush || pending.size() > 16384)
  {
    if (!pending.isEmpty())
    {
      if (flush)
      {
        emit output("\n"); // Keep the exit/status line off an unfinished tool line.
      }
      emit diagnostic(pending.left(16384));
    }
    pending.clear();
  }
}

void SourceBuild::inspectLeak()
{
  const auto path =
    QDir(m_runDirectory).filePath(QFileInfo(m_stagedVmf).completeBaseName() + ".lin");
  if (!QFileInfo::exists(path))
  {
    return;
  }
  auto error = QString{};
  if (
    QFileInfo(path).canonicalPath() != QFileInfo(m_runDirectory).canonicalFilePath()
    || !validateSourceLeak(path, error))
  {
    emit output("WARNING: Leak display refused. " + error + "\n");
    return;
  }
  emit output("Validated leak path from this build: " + path + "\n");
  emit leakReady(path);
}

bool SourceBuild::start(
  const QString& savedVmf, const SourceBuildSettings& settings, const bool play)
{
  if (m_running || m_process.state() != QProcess::NotRunning)
  {
    emit output("A build is already running.\n");
    return false;
  }
  m_log.close();
  m_settings = settings;
  m_play = play;
  m_compiledBsp.clear();
  m_runDirectory.clear();
  m_stagedVmf.clear();
  m_bsp.clear();
  m_destinations.clear();
  m_running = true;
  m_step = 0;
  m_stdout = {};
  m_stderr = {};
  if (
    !QFileInfo(savedVmf).isFile()
    || QFileInfo(savedVmf).suffix().compare("vmf", Qt::CaseInsensitive) != 0)
  {
    fail("Choose an existing saved VMF; the editor must save native edits first.");
    return false;
  }
  const auto setupProblems = sourceBuildSetupProblems(settings, play);
  if (!setupProblems.isEmpty())
  {
    fail(setupProblems.join('\n'));
    return false;
  }
  for (const auto& path : sourceBuildOutputFiles(savedVmf, settings, play))
  {
    auto destination = Destination{};
    destination.path = sourceBuildResolvedOutput(path);
    const auto info = QFileInfo{destination.path};
    destination.existed = info.exists();
    if (
      destination.path.isEmpty() || info.isSymLink() || (info.exists() && !info.isFile()))
    {
      fail("Compiled destination is unsafe: " + path);
      return false;
    }
    const auto approval = std::ranges::find_if(
      settings.approvedOutputs,
      [&](const auto& candidate) { return candidate.path == destination.path; });
    if (destination.existed || approval != settings.approvedOutputs.end())
    {
      if (
        !destination.existed || approval == settings.approvedOutputs.end()
        || !sourceBuildOutputSnapshot(
          destination.path, destination.expectedDigest, destination.expectedIdentity)
        || approval->digest != destination.expectedDigest
        || approval->identity != destination.expectedIdentity)
      {
        fail(
          "Compiled file exists or changed; confirm its current replacement in the build "
          "dialog: "
          + path);
        return false;
      }
    }
    m_destinations.push_back(std::move(destination));
  }
  const auto nonce = QUuid::createUuid().toString(QUuid::Id128);
  const auto runName = "sourcebroom_" + nonce;
  // Keep a recognizable safe name. Freshness comes from the exclusive directory,
  // not a UUID appended to the map's in-game identity.
  const auto name = sourceBuildMapName(savedVmf);
  if (
    !QDir{}.mkpath(settings.stagingDirectory)
    || !QDir(settings.stagingDirectory).mkdir(runName))
  {
    fail("Cannot create a new owned staging directory.");
    return false;
  }
  m_runDirectory = QDir(settings.stagingDirectory).filePath(runName);
  m_stagedVmf = QDir(m_runDirectory).filePath(name + ".vmf");
  m_bsp = QDir(m_runDirectory).filePath(name + ".bsp");
  if (!QFile::copy(savedVmf, m_stagedVmf))
  {
    fail("Cannot copy saved VMF into staging.");
    return false;
  }
  m_log.setFileName(QDir(m_runDirectory).filePath("build.log"));
  if (!m_log.open(QIODevice::WriteOnly | QIODevice::NewOnly))
  {
    fail("Cannot create build log in staging.");
    return false;
  }
  emit output("Owned build staging (retained for diagnostics): " + m_runDirectory + "\n");
  // Assess the actual staged bytes, not a different read of the original. Refusal
  // leaves its owned log/VMF for diagnosis and starts no external process.
  try
  {
    auto error = QString{};
    const auto document = readSavedSourceDocument(m_stagedVmf, error);
    if (!document)
    {
      fail(error);
      return false;
    }
    auto target = mdl::SourceCapabilityTarget::Generic;
    switch (settings.bspTarget)
    {
    case SourceBspTarget::Generic:
      break;
    case SourceBspTarget::Css20:
      target = mdl::SourceCapabilityTarget::ClassicCss;
      break;
    case SourceBspTarget::Strata25:
      target = mdl::SourceCapabilityTarget::Strata;
      break;
    default:
      fail("Unknown compiler target contract; choose Generic, CSS20 or Strata25.");
      return false;
    }
    // This bounded build path has an explicit stock SDK admission contract,
    // independent of the chosen BSP header/version. Both installed CSS and
    // Momentum VBSPs crash on the owned power-6 control. Unknown custom toolchains
    // remain outside this contract rather than inheriting editor preview limits.
    auto policy = mdl::SourceCapabilityOptions{};
    policy.compilerMaxDisplacementPower = 4;
    policy.requireQuotedScalarTokens = true;
    const auto assessment = mdl::assessSourceCapabilities(*document, target, policy);
    for (const auto& diagnostic : assessment.diagnostics)
    {
      const auto severity =
        diagnostic.severity == mdl::SourceCapabilitySeverity::Error ? QString{"ERROR"}
        : diagnostic.severity == mdl::SourceCapabilitySeverity::Warning
          ? QString{"WARNING"}
          : QString{"INFO"};
      auto location = QString{};
      if (diagnostic.line)
      {
        location =
          QString{" line %1, column %2"}.arg(*diagnostic.line).arg(*diagnostic.column);
      }
      if (diagnostic.nativeId)
      {
        location += " (native id " + QString::fromStdString(*diagnostic.nativeId) + ")";
      }
      emit output(
        "Preflight " + severity + location + ": "
        + QString::fromStdString(diagnostic.message) + "\n");
    }
    if (!assessment.mayCompile())
    {
      fail(
        "Native preflight refused compilation; inspect the findings above. No compiler "
        "started.");
      return false;
    }
  }
  catch (const std::exception& exception)
  {
    fail(
      "Native preflight failed before compiler start: "
      + QString::fromUtf8(exception.what()));
    return false;
  }
  emit output(
    "Native VMF format is independent of BSP target. Header checking is not feature "
    "validation; displacements, instances, packing and branch extensions are not "
    "certified by this build dialog.\n");
  if (settings.bspTarget == SourceBspTarget::Generic)
  {
    emit output("WARNING: Generic target: no game/version compatibility is inferred.\n");
  }
  runNext();
  return true;
}

void SourceBuild::runNext()
{
  if (m_step == 3)
  {
    complete();
    return;
  }
  // Freshness is established by exclusive creation of an empty per-run directory,
  // not filesystem timestamps (which may be coarse). No previous BSP is ever reused.
  const auto command = compilerCommand(m_settings, m_step, m_stagedVmf);
  emit output(
    "Running: " + command.program + "\nArguments: [" + command.arguments.join("] [")
    + "]\nWorking directory: " + command.workingDirectory + "\n");
  m_timedOut = false;
  // Every compiler has independent encoding, terminal-control and line state.
  m_stdout = {};
  m_stderr = {};
  m_process.setWorkingDirectory(command.workingDirectory);
  m_process.start(command.program, command.arguments);
  if (m_running)
  {
    m_timeout.start(m_settings.toolTimeoutMs);
  }
}

void SourceBuild::fail(const QString& message)
{
  m_timeout.stop();
  m_running = false;
  emit output("ERROR: " + message + "\n");
  emit finished(false, {});
}

void SourceBuild::complete()
{
  auto error = QString{};
  if (!validateBsp(m_bsp, m_settings.bspTarget, error))
  {
    fail(error);
    return;
  }
  m_compiledBsp = m_bsp;
  for (const auto& destination : m_destinations)
  {
    if (!publishSourceBuildBsp(
          m_bsp,
          destination.path,
          destination.expectedDigest,
          destination.expectedIdentity,
          destination.existed,
          error))
    {
      fail(error + "\nValidated BSP retained at: " + m_compiledBsp);
      return;
    }
    if (destination.path == m_destinations.front().path)
      m_compiledBsp = destination.path;
    emit output("Compiled BSP published: " + destination.path + "\n");
  }
  if (m_play)
  {
    const auto mapName = QFileInfo(m_bsp).completeBaseName();
    // Detached engine is never terminated by this object or used to infer play success.
    if (!QProcess::startDetached(
          m_settings.engine,
          engineArguments(m_settings, mapName),
          m_settings.engineWorkingDirectory))
    {
      fail("BSP built, but engine launch failed. Compiled BSP: " + m_compiledBsp);
      return;
    }
    emit output(
      "Engine launch requested; in-game compatibility requires owner verification.\n");
  }
  m_running = false;
  emit output("Build succeeded: " + m_compiledBsp + "\n");
  emit finished(true, m_compiledBsp);
}
} // namespace tb::ui

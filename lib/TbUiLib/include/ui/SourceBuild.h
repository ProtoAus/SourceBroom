/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include <QFile>
#include <QObject>
#include <QProcess>
#include <QString>
#include <QStringDecoder>
#include <QStringList>
#include <QTimer>
#include <QVector3D>

#include <optional>
#include <vector>

namespace tb::ui
{

// Incremental plain-text compiler log decoder, not a terminal emulator. Keep one
// per process pipe; escape sequences and encoded characters may span reads.
class SourceBuildTextDecoder
{
private:
  enum class State
  {
    Text,
    Escape,
    Csi,
    Osc,
    OscEscape
  };
  QStringDecoder m_decoder{QStringDecoder::System};
  State m_state = State::Text;
  bool m_afterCarriageReturn = false;

public:
  QString consume(QByteArrayView bytes);
  void reset();
};

enum class SourceBuildTarget
{
  Momentum,
  CounterStrikeSource,
  FteSurf
};

enum class SourceBspTarget
{
  Generic,
  Css20,
  Strata25
};

struct SourceBuildDiagnostic
{
  QString text;
  std::optional<QVector3D> position;
  QString reference;
};

// Compiler indices are not native VMF IDs. Never use these references to select nodes.
SourceBuildDiagnostic parseSourceBuildDiagnostic(const QString& line);
// Strict, bounded Source .lin input, before handing it to the existing pointfile view.
bool validateSourceLeak(const QString& path, QString& error);

// Pure managed stock-option model. Unknown tokens are retained in their original order.
struct SourceBuildOptions
{
  bool fastVisibility = false;
  bool fastLighting = false;
  bool finalLighting = false;
  bool custom = false; // Duplicate or conflicting managed tokens.
};
SourceBuildOptions parseSourceBuildOptions(
  const QStringList& vvis, const QStringList& vrad);
void mergeSourceBuildOptions(
  QStringList& vvis, QStringList& vrad, const SourceBuildOptions& options);

// Exact destination state shown to the user before default-No overwrite consent.
struct SourceBuildOutputApproval
{
  QString path;
  QByteArray digest;
  QByteArray identity;
};

struct SourceBuildSettings
{
  // -1 migrates legacy paths; 0 manual, 1 matching stock, 2 CSS Tools++.
  int compilerFamily = -1;
  SourceBspTarget bspTarget = SourceBspTarget::Generic;
  // Explicit opt-in: a Momentum runtime may be tested with legacy BSP20 output.
  // Never treats BSP20 as BSP25 or changes the source VMF/profile.
  bool allowLegacyBsp20 = false;
  QString vbsp;
  QString vvis;
  QString vrad;
  QStringList vbspArguments;
  QStringList vvisArguments;
  QStringList vradArguments;
  QString gameDirectory;
  QString stagingDirectory;
  QString engine;
  QString engineWorkingDirectory;
  QString mapsDirectory;
  // Empty means the selected game's maps folder. A custom path is game-scoped.
  QString outputDirectory;
  // One-attempt consent only; never persisted. Snapshot before the prompt and
  // recheck before compilation and atomic publication, never truncate in place.
  std::vector<SourceBuildOutputApproval> approvedOutputs;
  // One array element per argument; {map} and {game} are substituted, not shell parsed.
  QStringList launchArguments;
  int toolTimeoutMs = 300000;
};

// Stable, Source-safe basename; unique staging belongs to the directory, not map name.
QString sourceBuildMapName(const QString& savedVmf);
QString sourceBuildOutputDirectory(const SourceBuildSettings& settings);
QStringList sourceBuildOutputFiles(
  const QString& savedVmf, const SourceBuildSettings& settings, bool play);

struct SourceBuildDiscovery
{
  std::vector<SourceBuildSettings> installations;
  QStringList diagnostics;
};

// Read-only discovery: never creates directories, runs a tool or saves preferences.
// Known CSS/Momentum layouts only; unknown games retain the Generic contract.
SourceBuildSettings sourceBuildSettingsForGameDirectory(const QString& gameDirectory);
// CSS only: a complete external Tools++ trio. Retains the game/runtime/BSP contract,
// resets compiler arguments (Tools++ CPU VRAD), and never runs tools or writes files.
// Explicit roots isolate discovery; default roots are known game/app neighbors.
std::optional<SourceBuildSettings> sourceBuildToolsPlusPlusSettings(
  const SourceBuildSettings& base, const QStringList& searchRoots = {});
int sourceBuildCompilerFamily(const SourceBuildSettings& settings);
SourceBuildDiscovery discoverSourceBuildSettings(const QStringList& steamRoots = {});
// Path readiness, not compiler/runtime compatibility certification.
QStringList sourceBuildSetupProblems(const SourceBuildSettings& settings, bool play);
SourceBuildSettings defaultSourceBuildSettings(SourceBuildTarget target);
// A document's game directory scopes settings; never borrow another game's last build.
SourceBuildSettings loadSourceBuildSettings(const QString& gameDirectory = {});
void saveSourceBuildSettings(
  const SourceBuildSettings& settings, const QString& selectedGameDirectory = {});

struct SourceBuildCommand
{
  QString program;
  QStringList arguments;
  QString workingDirectory;
};

// Each invocation owns a new staging directory. The supplied saved VMF is read only.
// This intentionally does not use CompilationExportMap or mdl::Map's Quake exporter.
class SourceBuild : public QObject
{
  Q_OBJECT
private:
  QProcess m_process;
  QFile m_log;
  QTimer m_timeout;
  SourceBuildSettings m_settings;
  QString m_stagedVmf;
  QString m_bsp;
  QString m_runDirectory;
  QString m_compiledBsp;
  struct Destination
  {
    QString path;
    QByteArray expectedDigest;
    QByteArray expectedIdentity;
    bool existed = false;
  };
  std::vector<Destination> m_destinations;
  int m_step = 0;
  bool m_running = false;
  bool m_play = false;
  bool m_timedOut = false;
  struct OutputChannel
  {
    SourceBuildTextDecoder decoder;
    QString pending;
  };
  OutputChannel m_stdout;
  OutputChannel m_stderr;

public:
  explicit SourceBuild(QObject* parent = nullptr);
  bool running() const;
  // A validated current-attempt BSP, including retained staging on delivery failure.
  QString compiledBspPath() const;
  QString retainedBuildDirectory() const;
  // Returns false on validation/staging failure (also emits finished(false, "")).
  bool start(const QString& savedVmf, const SourceBuildSettings& settings, bool play);

  static SourceBuildCommand compilerCommand(
    const SourceBuildSettings& settings, int step, const QString& stagedVmf);
  static QStringList engineArguments(
    const SourceBuildSettings& settings, const QString& mapName);
  static bool isSourceBsp(const QString& path);
  static bool validateBsp(const QString& path, SourceBspTarget target, QString& message);

signals:
  void output(const QString& text);
  void diagnostic(const QString& line);
  // Only a validated .lin adjacent to this attempt's uniquely staged VMF.
  void leakReady(const QString& path);
  // bspPath is nonempty only after all compiler steps and output validation succeed.
  void finished(bool success, const QString& bspPath);

private:
  void consumeOutput(const QByteArray& bytes, OutputChannel& channel, bool flush = false);
  void inspectLeak();
  void runNext();
  void fail(const QString& message);
  void complete();
};

} // namespace tb::ui

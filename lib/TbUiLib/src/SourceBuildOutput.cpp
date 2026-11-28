/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "ui/SourceBuildOutput.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLockFile>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QTemporaryFile>

#include "ui/QPathUtils.h"
#include "ui/SourceBuild.h"

#include <chrono>
#include <filesystem>
#include <thread>
#ifdef Q_OS_UNIX
#include <sys/stat.h>
#include <unistd.h>
#elif defined(Q_OS_WIN)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <io.h>
#include <windows.h>
#endif

namespace tb::ui
{
namespace
{
// Like QSaveFile::commit, make the copied BSP durable before it gets its final name.
bool syncToDisk(QFile& file)
{
#ifdef Q_OS_UNIX
  return ::fsync(file.handle()) == 0;
#elif defined(Q_OS_WIN)
  const auto handle = reinterpret_cast<HANDLE>(_get_osfhandle(file.handle()));
  return handle != INVALID_HANDLE_VALUE && FlushFileBuffers(handle);
#else
  return true;
#endif
}

// Antivirus scanners and indexers briefly open newly written files without delete
// sharing, and Windows then refuses to replace them. Retry for about a second.
void replaceFile(
  const std::filesystem::path& from, const std::filesystem::path& to, std::error_code& ec)
{
#ifdef Q_OS_WIN
  for (auto attempt = 0; attempt < 10; ++attempt)
  {
    ec.clear();
    std::filesystem::rename(from, to, ec);
    if (
      !ec
      || (ec.value() != ERROR_SHARING_VIOLATION && ec.value() != ERROR_ACCESS_DENIED))
    {
      return;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds{100});
  }
#else
  std::filesystem::rename(from, to, ec);
#endif
}
} // namespace

QString sourceBuildResolvedOutput(const QString& path)
{
  auto ec = std::error_code{};
  const auto parent = std::filesystem::weakly_canonical(
    pathFromQString(QFileInfo{path}.absolutePath()), ec);
  return ec ? QString{}
            : QDir{pathAsQString(parent)}.filePath(QFileInfo{path}.fileName());
}

bool sourceBuildOutputSnapshot(
  const QString& path, QByteArray& digest, QByteArray& identity)
{
  const auto info = QFileInfo{path};
  if (info.isSymLink() || !info.isFile())
  {
    return false;
  }
  auto file = QFile{path};
  if (!file.open(QIODevice::ReadOnly))
  {
    return false;
  }
#ifdef Q_OS_UNIX
  struct stat stat{};
  if (::fstat(file.handle(), &stat) != 0)
  {
    return false;
  }
  identity = QByteArray::number(qulonglong(stat.st_dev)) + ':'
             + QByteArray::number(qulonglong(stat.st_ino));
#elif defined(Q_OS_WIN)
  const auto descriptor = file.handle();
  if (descriptor < 0)
  {
    return false;
  }
  const auto handle = reinterpret_cast<HANDLE>(_get_osfhandle(descriptor));
  auto nativeInfo = BY_HANDLE_FILE_INFORMATION{};
  if (
    handle == INVALID_HANDLE_VALUE || !GetFileInformationByHandle(handle, &nativeInfo)
    || (nativeInfo.nFileIndexHigh == 0 && nativeInfo.nFileIndexLow == 0))
  {
    return false;
  }
  identity = QByteArray::number(qulonglong(nativeInfo.dwVolumeSerialNumber)) + ':'
             + QByteArray::number(qulonglong(nativeInfo.nFileIndexHigh)) + ':'
             + QByteArray::number(qulonglong(nativeInfo.nFileIndexLow));
#else
  return false; // An unknown file identity cannot authorize replacement.
#endif
  auto hash = QCryptographicHash{QCryptographicHash::Sha256};
  if (!hash.addData(&file))
  {
    return false;
  }
  digest = hash.result();
  return !QFileInfo{path}.isSymLink();
}

bool publishSourceBuildBsp(
  const QString& source,
  const QString& destination,
  const QByteArray& expectedDigest,
  const QByteArray& expectedIdentity,
  const bool existed,
  QString& error)
{
  error.clear();
  const auto reject = [&](const QString& reason) {
    error = reason + ": " + destination;
    return false;
  };
  const auto parent = QFileInfo{destination}.absolutePath();
  if (!QDir::isAbsolutePath(destination) || !QDir{}.mkpath(parent))
  {
    return reject("Cannot prepare compiled output directory");
  }
  if (const auto resolved = sourceBuildResolvedOutput(destination); resolved != destination)
  {
    return reject("Compiled output path resolves elsewhere (" + resolved + ")");
  }
  auto lock = QLockFile{destination + ".sourcebroom-publish.lock"};
  if (!lock.tryLock(0))
  {
    return reject("Another build is publishing this map");
  }
  const auto unchanged = [&] {
    const auto info = QFileInfo{destination};
    if (info.isSymLink() || info.exists() != existed)
    {
      return false;
    }
    if (!existed)
    {
      return true;
    }
    auto digest = QByteArray{};
    auto identity = QByteArray{};
    return sourceBuildOutputSnapshot(destination, digest, identity)
           && digest == expectedDigest && identity == expectedIdentity;
  };
  if (!unchanged())
  {
    return reject("Compiled destination changed since Build; refusing replacement");
  }
  if (QFileInfo{source}.isSymLink() || !QFileInfo{source}.isFile())
  {
    return reject("Staged BSP is not a regular file");
  }
  auto input = QFile{source};
  if (!input.open(QIODevice::ReadOnly))
  {
    return reject("Cannot read staged BSP");
  }
  // Write into our own exclusive sibling, never a user leaf; the link or rename below is
  // the only step that touches the destination name. (Saving over the sibling with
  // QSaveFile could not commit on Windows.)
  auto temporary = QString{};
  {
    auto sibling = QTemporaryFile{parent + "/.sourcebroom-bsp-XXXXXX"};
    if (!sibling.open())
    {
      return reject("Cannot create private output sibling");
    }
    while (!input.atEnd())
    {
      const auto bytes = input.read(1024 * 1024);
      if (bytes.isEmpty() || sibling.write(bytes) != bytes.size())
      {
        return reject("Cannot copy complete BSP; old output kept");
      }
    }
    if (input.error() != QFile::NoError || !sibling.flush() || !syncToDisk(sibling))
    {
      return reject("Cannot flush compiled BSP; old output kept");
    }
    // Windows cannot rename a file that is still open, so the QTemporaryFile is closed
    // and destroyed here; the guard below removes the sibling name instead.
    temporary = sibling.fileName();
    sibling.setAutoRemove(false);
  }
  const auto removeSibling = qScopeGuard([&] { QFile::remove(temporary); });
  if (!unchanged())
  {
    return reject("Compiled destination changed during copy; refusing replacement");
  }
  auto ec = std::error_code{};
  if (existed)
  {
    replaceFile(pathFromQString(temporary), pathFromQString(destination), ec);
  }
  else
  {
    // No-replace even if another writer arrives after unchanged().
    std::filesystem::create_hard_link(
      pathFromQString(temporary), pathFromQString(destination), ec);
  }
  if (ec)
  {
    return reject(
      "Could not publish BSP (" + QString::fromLocal8Bit(ec.message())
      + "); validated staging was retained");
  }
  return true; // Only the private sibling name is removed; the final name stays.
}

QString sourceBuildMapName(const QString& savedVmf)
{
  auto name = QFileInfo{savedVmf}.completeBaseName().toLower();
  name.replace(QRegularExpression{"[^a-z0-9_]+"}, "_");
  name = name.left(52);
  if (!name.contains(QRegularExpression{"[a-z0-9]"}))
  {
    name = "map";
  }
  if (QRegularExpression{"^(con|prn|aux|nul|com[1-9]|lpt[1-9])$"}.match(name).hasMatch())
  {
    name += "_map";
  }
  return name;
}
QString sourceBuildOutputDirectory(const SourceBuildSettings& settings)
{
  return settings.outputDirectory.isEmpty()
           ? (settings.gameDirectory.isEmpty()
                ? QString{}
                : QDir{settings.gameDirectory}.filePath("maps"))
           : settings.outputDirectory;
}
QStringList sourceBuildOutputFiles(
  const QString& savedVmf, const SourceBuildSettings& settings, const bool play)
{
  auto result = QStringList{QDir{sourceBuildOutputDirectory(settings)}.filePath(
    sourceBuildMapName(savedVmf) + ".bsp")};
  if (play)
  {
    const auto runtime =
      QDir{settings.mapsDirectory}.filePath(sourceBuildMapName(savedVmf) + ".bsp");
    if (sourceBuildResolvedOutput(runtime) != sourceBuildResolvedOutput(result.front()))
    {
      result.append(runtime);
    }
  }
  return result;
}
} // namespace tb::ui

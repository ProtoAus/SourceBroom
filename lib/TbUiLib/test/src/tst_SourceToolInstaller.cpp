/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QTemporaryDir>
#include <QTimer>
#include <QtEndian>

#include "ui/SourceToolInstaller.h"

#include <miniz.h>

#include <cstring>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

namespace tb::ui
{
namespace
{
QByteArray elf()
{
  auto bytes = QByteArray(64, '\0');
  bytes.replace(0, 7, QByteArray::fromHex("7f454c46020101"));
  qToLittleEndian<quint16>(3, bytes.data() + 16);
  qToLittleEndian<quint16>(62, bytes.data() + 18);
  return bytes; // Synthetic headers only. Never a runnable/licensed binary.
}
QByteArray entry(const QByteArray& name, const QByteArray& data, const char type = '0')
{
  auto header = QByteArray(512, '\0');
  header.replace(0, name.size(), name);
  const auto size = QByteArray::number(data.size(), 8).rightJustified(11, '0') + '\0';
  header.replace(124, 12, size);
  header[156] = type;
  header.replace(257, 8, QByteArray("ustar  \0", 8));
  header.replace(148, 8, QByteArray(8, ' '));
  auto sum = quint64{0};
  for (const auto c : header)
  {
    sum += static_cast<unsigned char>(c);
  }
  header.replace(148, 8, QByteArray::number(sum, 8).rightJustified(6, '0') + '\0' + ' ');
  return header + data + QByteArray((512 - data.size() % 512) % 512, '\0');
}
QByteArray trio()
{
  auto tar = QByteArray{};
  for (const auto* name : {"vbsp++", "vvis++", "vrad++"})
  {
    tar += entry(QByteArray{"tools++_linux/"} + name, elf());
  }
  return tar;
}
QByteArray gzip(const QByteArray& data)
{
  auto deflated = QByteArray(qsizetype(mz_compressBound(data.size())), '\0');
  auto size = mz_ulong(deflated.size());
  REQUIRE(
    mz_compress2(
      reinterpret_cast<unsigned char*>(deflated.data()),
      &size,
      reinterpret_cast<const unsigned char*>(data.constData()),
      data.size(),
      6)
    == MZ_OK);
  deflated.resize(qsizetype(size));
  auto result =
    QByteArray::fromHex("1f8b0800000000000003") + deflated.mid(2, deflated.size() - 6);
  auto footer = QByteArray(8, '\0');
  qToLittleEndian<quint32>(
    quint32(
      mz_crc32(0, reinterpret_cast<const unsigned char*>(data.constData()), data.size())),
    footer.data());
  qToLittleEndian<quint32>(quint32(data.size()), footer.data() + 4);
  return result + footer;
}
QByteArray digest(const QByteArray& data)
{
  return QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex();
}
QByteArray read(const QString& path)
{
  auto file = QFile{path};
  REQUIRE(file.open(QIODevice::ReadOnly));
  return file.readAll();
}
struct ReplyPlan
{
  int status = 200;
  QByteArray body = "not a compiler package";
  QUrl redirect;
  QNetworkReply::NetworkError error = QNetworkReply::NoError;
  bool hold = false;
};
class FakeReply : public QNetworkReply
{
  ReplyPlan m_plan;
  qsizetype m_position = 0;

public:
  FakeReply(const QNetworkRequest& request, ReplyPlan plan, QObject* parent)
    : QNetworkReply{parent}
    , m_plan{std::move(plan)}
  {
    setRequest(request);
    setUrl(request.url());
    setOperation(QNetworkAccessManager::GetOperation);
    setAttribute(QNetworkRequest::HttpStatusCodeAttribute, m_plan.status);
    if (!m_plan.redirect.isEmpty())
    {
      setAttribute(QNetworkRequest::RedirectionTargetAttribute, m_plan.redirect);
    }
    open(QIODevice::ReadOnly | QIODevice::Unbuffered);
    QTimer::singleShot(0, this, [this] {
      if (isFinished() || m_plan.hold)
      {
        return;
      }
      if (m_plan.error != NoError)
      {
        setError(m_plan.error, "synthetic network error");
      }
      emit readyRead();
      if (isFinished())
      {
        return; // An oversize readyRead can abort synchronously.
      }
      setFinished(true);
      emit finished();
    });
  }
  void abort() override
  {
    if (isFinished())
    {
      return;
    }
    setError(OperationCanceledError, "synthetic cancellation");
    setFinished(true);
    emit finished();
  }
  qint64 bytesAvailable() const override
  {
    return qint64(m_plan.body.size() - m_position) + QNetworkReply::bytesAvailable();
  }

protected:
  qint64 readData(char* data, qint64 max) override
  {
    const auto count = qMin(max, qint64(m_plan.body.size() - m_position));
    if (count <= 0)
    {
      return -1;
    }
    std::memcpy(data, m_plan.body.constData() + m_position, size_t(count));
    m_position += qsizetype(count);
    return count;
  }
};
class FakeNetwork : public QNetworkAccessManager
{
public:
  QList<ReplyPlan> plans;
  QList<QNetworkRequest> requests;

protected:
  QNetworkReply* createRequest(
    Operation, const QNetworkRequest& request, QIODevice*) override
  {
    const auto index = requests.size();
    requests.push_back(request);
    return new FakeReply{
      request, index < plans.size() ? plans[index] : ReplyPlan{}, this};
  }
};
} // namespace

TEST_CASE(
  "Source Tools++ installer verifies and atomically publishes synthetic trio",
  "[source-tools]")
{
  auto dir = QTemporaryDir{};
  REQUIRE(dir.isValid());
  const auto target = dir.path() + "/compiler";
  auto tar = entry("tools++_linux/", {}, '5') + trio();
  tar += entry("tools++_linux/toolsplusplus.fgd", "synthetic-not-an-asset");
  const auto bytes = gzip(tar + QByteArray(1024, '\0'));
  auto error = QString{};
  REQUIRE(installSourceToolsArchive(bytes, target, digest(bytes), error));
  CHECK(error.isEmpty());
  for (const auto* name : {"vbsp++", "vvis++", "vrad++"})
  {
    const auto path = target + "/" + name;
    CHECK(read(path) == elf());
#ifndef Q_OS_WIN
    CHECK(QFileInfo{path}.isExecutable());
    CHECK_FALSE(QFileInfo{path}.permissions().testFlag(QFile::WriteOther));
#endif
  }
  CHECK_FALSE(QFileInfo{target + "/toolsplusplus.fgd"}.isExecutable());
  CHECK(read(target + "/SOURCEBROOM-DOWNLOAD.txt").contains(digest(bytes)));
  CHECK_FALSE(installSourceToolsArchive(bytes, target, digest(bytes), error));
  CHECK(read(target + "/vbsp++") == elf());
  CHECK(
    QDir{dir.path()}.entryList(QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot)
    == QStringList{"compiler"});
}

TEST_CASE(
  "Source Tools++ installer refuses unsafe or invalid archives without publication",
  "[source-tools]")
{
  const auto kind = GENERATE(0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12);
  auto dir = QTemporaryDir{};
  REQUIRE(dir.isValid());
  auto tar = trio();
  if (kind == 0)
  {
    tar += entry("tools++_linux/../../escaped", elf());
  }
  if (kind == 1)
  {
    tar += entry("/absolute", elf());
  }
  if (kind == 2)
  {
    tar += entry("tools++_linux/evil", {}, '2');
  }
  if (kind == 3)
  {
    tar += entry("tools++_linux/vbsp++", elf());
  }
  if (kind == 4)
  {
    tar = entry("tools++_linux/vbsp++", elf()); // Missing VIS/RAD.
  }
  if (kind == 5)
  {
    tar[148] = '9'; // Bad tar checksum.
  }
  if (kind == 6)
  {
    tar = entry("tools++_linux/vbsp++", "MZ-not-ELF") + trio();
  }
  if (kind == 7)
  {
    tar += entry("tools++_linux/extended", "path=../escape", 'x');
  }
  if (kind != 8)
  {
    tar += QByteArray(1024, '\0'); // Missing EOF blocks.
  }
  auto bytes = gzip(tar);
  if (kind == 9)
  {
    bytes[bytes.size() - 8] ^= 1; // CRC (with a valid outer digest).
  }
  if (kind == 10)
  {
    bytes[bytes.size() - 4] ^= 1; // Expanded length.
  }
  if (kind == 11)
  {
    bytes.insert(bytes.size() - 8, "junk"); // Trailing compressed payload.
  }
  const auto expected = kind == 12 ? QByteArray(64, '0') : digest(bytes);
  const auto target = dir.path() + "/compiler";
  auto error = QString{};
  CHECK_FALSE(installSourceToolsArchive(bytes, target, expected, error));
  CHECK_FALSE(error.isEmpty());
  CHECK_FALSE(QFileInfo::exists(target));
  CHECK(
    QDir{dir.path()}
      .entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot)
      .isEmpty());
}

TEST_CASE(
  "Source Tools++ installer bounds expansion and preserves existing destinations",
  "[source-tools]")
{
  auto dir = QTemporaryDir{};
  REQUIRE(dir.isValid());
  auto error = QString{};
  const auto target = dir.path() + "/compiler";
  SECTION("compressed size")
  {
    const auto bytes = QByteArray(8 * 1024 * 1024 + 1, 'x');
    CHECK_FALSE(installSourceToolsArchive(bytes, target, digest(bytes), error));
  }
  SECTION("expansion size")
  {
    const auto bytes = gzip(QByteArray(32 * 1024 * 1024 + 512, '\0'));
    CHECK_FALSE(installSourceToolsArchive(bytes, target, digest(bytes), error));
  }
  SECTION("existing regular file")
  {
    auto file = QFile{target};
    REQUIRE(file.open(QIODevice::WriteOnly));
    REQUIRE(file.write("keep") == 4);
    file.close();
    const auto bytes = gzip(trio() + QByteArray(1024, '\0'));
    CHECK_FALSE(installSourceToolsArchive(bytes, target, digest(bytes), error));
    CHECK(read(target) == "keep");
  }
#ifndef Q_OS_WIN
  SECTION("dangling destination symlink")
  {
    REQUIRE(QFile::link(dir.path() + "/missing", target));
    const auto bytes = gzip(trio() + QByteArray(1024, '\0'));
    CHECK_FALSE(installSourceToolsArchive(bytes, target, digest(bytes), error));
    CHECK(QFileInfo{target}.isSymLink());
    CHECK_FALSE(QFileInfo::exists(dir.path() + "/missing"));
  }
#endif
  CHECK_FALSE(error.isEmpty());
}

TEST_CASE(
  "Source Tools++ downloader fails closed with offline fake replies", "[source-tools]")
{
  if (!sourceToolsDownloadSupported())
  {
    return;
  }
  const auto mode = GENERATE(0, 1, 2, 3, 4, 5, 6, 7);
  auto* network = new FakeNetwork{};
  auto plan = ReplyPlan{};
  if (mode == 1)
  {
    plan.status = 503;
  }
  if (mode == 2)
  {
    plan.error = QNetworkReply::ConnectionRefusedError;
  }
  if (mode == 3)
  {
    plan.redirect = QUrl{"http://github.com/unsafe"};
  }
  if (mode == 4)
  {
    plan.redirect = QUrl{"https://unapproved.invalid/tools"};
  }
  if (mode == 5)
  {
    plan.redirect = QUrl{sourceToolsDownloadUrl()};
    for (auto i = 0; i < 6; ++i)
    {
      network->plans.push_back(plan);
    }
  }
  if (mode == 6)
  {
    plan.body = QByteArray(8 * 1024 * 1024 + 1, 'x');
  }
  if (mode == 7)
  {
    plan.redirect = QUrl{"https://release-assets.githubusercontent.com/allowed"};
  }
  if (mode != 5)
  {
    network->plans.push_back(plan);
  }
  if (mode == 7)
  {
    auto failed = ReplyPlan{};
    failed.status = 503;
    network->plans.push_back(failed);
  }
  const auto installedBefore = QFileInfo::exists(sourceToolsInstallDirectory());
  auto downloader = SourceToolDownloader{nullptr, network};
  auto completions = 0;
  auto success = true;
  auto message = QString{};
  auto loop = QEventLoop{};
  QObject::connect(
    &downloader,
    &SourceToolDownloader::finished,
    &loop,
    [&](const bool ok, const QString& text) {
      ++completions;
      success = ok;
      message = text;
      loop.quit();
    });
  QTimer::singleShot(1000, &loop, &QEventLoop::quit);
  downloader.start();
  CHECK(downloader.running());
  loop.exec();
  QCoreApplication::processEvents();
  CHECK(completions == 1);
  CHECK_FALSE(success);
  CHECK_FALSE(message.isEmpty());
  CHECK_FALSE(downloader.running());
  CHECK(QFileInfo::exists(sourceToolsInstallDirectory()) == installedBefore);
  CHECK(network->requests.size() == (mode == 5 ? 6 : mode == 7 ? 2 : 1));
  for (const auto& request : network->requests)
  {
    CHECK(request.url().scheme() == "https");
    CHECK(
      request.attribute(QNetworkRequest::RedirectPolicyAttribute).toInt()
      == QNetworkRequest::ManualRedirectPolicy);
  }
}

TEST_CASE(
  "Source Tools++ downloader cancel timeout restart and destruction are bounded",
  "[source-tools]")
{
  if (!sourceToolsDownloadSupported())
  {
    return;
  }
  const auto timeout = GENERATE(false, true);
  auto* network = new FakeNetwork{};
  auto held = ReplyPlan{};
  held.hold = true;
  network->plans.push_back(held);
  auto failed = ReplyPlan{};
  failed.status = 503;
  network->plans.push_back(failed);
  auto downloader = SourceToolDownloader{nullptr, network};
  auto completions = 0;
  auto message = QString{};
  auto loop = QEventLoop{};
  QObject::connect(
    &downloader,
    &SourceToolDownloader::finished,
    &loop,
    [&](const bool ok, const QString& text) {
      CHECK_FALSE(ok);
      ++completions;
      message = text;
      loop.quit();
    });
  downloader.start();
  downloader.start(); // No second request while already running.
  CHECK(network->requests.size() == 1);
  auto* timer = downloader.findChild<QTimer*>("sourceToolsDownloadTimeout");
  REQUIRE(timer);
  CHECK(timer->interval() == 180000);
  if (timeout)
  {
    REQUIRE(QMetaObject::invokeMethod(timer, "timeout", Qt::DirectConnection));
  }
  else
  {
    downloader.cancel();
  }
  downloader.cancel(); // Idempotent after completion.
  CHECK(completions == 1);
  CHECK_FALSE(downloader.running());
  CHECK(message.contains(timeout ? "timed out" : "cancelled"));
  downloader.start();
  QTimer::singleShot(1000, &loop, &QEventLoop::quit);
  loop.exec();
  CHECK(completions == 2);
  CHECK(network->requests.size() == 2);
  CHECK_FALSE(downloader.running());
  auto* owner = new QObject{};
  auto* pendingNetwork = new FakeNetwork{};
  pendingNetwork->plans.push_back(held);
  auto pending =
    QPointer<SourceToolDownloader>{new SourceToolDownloader{owner, pendingNetwork}};
  auto manager = QPointer<QNetworkAccessManager>{pendingNetwork};
  pending->start();
  CHECK(pending->running());
  delete owner;
  CHECK(pending.isNull());
  CHECK(manager.isNull());
  QCoreApplication::processEvents(); // No late access or request can survive its owner.
}

// Explicit developer-only integration against an independently verified official
// archive outside the repo. No network, licensed fixture, compiler execution or
// persistent cache write is part of this test.
TEST_CASE("Source Tools++ pinned publisher archive integration", "[.][source-tools]")
{
  const auto path = qEnvironmentVariable("SOURCE_TOOLS_REVIEW_ARCHIVE");
  REQUIRE_FALSE(path.isEmpty());
  auto dir = QTemporaryDir{};
  REQUIRE(dir.isValid());
  auto error = QString{};
  REQUIRE(installSourceToolsArchive(
    read(path), dir.path() + "/compiler", sourceToolsDownloadSha256(), error));
}
} // namespace tb::ui

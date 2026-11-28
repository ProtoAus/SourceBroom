/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "ui/SourceToolInstaller.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMap>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSet>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>
#include <QUrl>
#include <QtEndian>

#include <miniz.h>

#include <cstring>
#include <optional>

namespace tb::ui
{
namespace
{
constexpr qsizetype DownloadLimit = 8 * 1024 * 1024;
constexpr qsizetype ExpandedLimit = 32 * 1024 * 1024;
const auto Tools = QStringList{"vbsp++", "vvis++", "vrad++"};
const auto PackageFiles = QStringList{
  "vbsp++", "vvis++", "vrad++", "bspzip++", "studiomdl++", "toolsplusplus.fgd"};

std::optional<quint64> octal(QByteArray field)
{
  field.replace('\0', ' ');
  field = field.trimmed();
  if (field.isEmpty())
  {
    return std::nullopt;
  }
  for (const auto c : field)
  {
    if (c < '0' || c > '7')
    {
      return std::nullopt;
    }
  }
  auto ok = false;
  const auto value = field.toULongLong(&ok, 8);
  return ok ? std::optional<quint64>{value} : std::nullopt;
}

bool linuxElf(const QByteArray& bytes)
{
  return bytes.size() >= 64 && bytes.startsWith(QByteArray::fromHex("7f454c46020101"))
         && (qFromLittleEndian<quint16>(bytes.constData() + 16) == 2
             || qFromLittleEndian<quint16>(bytes.constData() + 16) == 3)
         && qFromLittleEndian<quint16>(bytes.constData() + 18) == 62;
}

// Deliberately not a general tar/gzip extractor: only the pinned publisher layout.
// Reject optional gzip headers, links, extensions, duplicate/unknown paths and
// trailing payloads rather than attempting permissive filesystem interpretation.
bool unpack(const QByteArray& bytes, QMap<QString, QByteArray>& files)
{
  if (bytes.size() < 18 || !bytes.startsWith(QByteArray::fromHex("1f8b0800")))
  {
    return false;
  }
  auto output = QByteArray{ExpandedLimit, '\0'};
  auto inputSize = size_t(bytes.size() - 18);
  auto outputSize = size_t(output.size());
  auto state = tinfl_decompressor{};
  tinfl_init(&state);
  const auto status = tinfl_decompress(
    &state,
    reinterpret_cast<const mz_uint8*>(bytes.constData() + 10),
    &inputSize,
    reinterpret_cast<mz_uint8*>(output.data()),
    reinterpret_cast<mz_uint8*>(output.data()),
    &outputSize,
    TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF);
  if (
    status != TINFL_STATUS_DONE || inputSize != size_t(bytes.size() - 18)
    || outputSize != qFromLittleEndian<quint32>(bytes.constData() + bytes.size() - 4)
    || mz_crc32(0, reinterpret_cast<const unsigned char*>(output.constData()), outputSize)
         != qFromLittleEndian<quint32>(bytes.constData() + bytes.size() - 8))
  {
    return false;
  }
  output.resize(qsizetype(outputSize));
  auto seen = QSet<QByteArray>{};
  auto end = false;
  for (qsizetype offset = 0; offset < output.size();)
  {
    if (output.size() - offset < 512)
    {
      return false;
    }
    auto header = output.mid(offset, 512);
    if (header == QByteArray(512, '\0'))
    {
      // Two EOF blocks followed by zero padding only.
      if (output.size() - offset < 1024)
      {
        return false;
      }
      for (auto i = offset; i < output.size(); ++i)
      {
        if (output[i] != '\0')
        {
          return false;
        }
      }
      end = true;
      break;
    }
    const auto checksum = octal(header.mid(148, 8));
    std::memset(header.data() + 148, ' ', 8);
    auto sum = quint64{0};
    for (const auto c : header)
    {
      sum += static_cast<unsigned char>(c);
    }
    const auto size = octal(header.mid(124, 12));
    if (
      !checksum || *checksum != sum || !size || *size > quint64(ExpandedLimit)
      || header.mid(257, 5) != "ustar")
    {
      return false;
    }
    for (auto i = 345; i < 500; ++i)
    {
      if (header[i] != '\0')
      {
        return false; // No prefix or GNU extensions.
      }
    }
    const auto name = header.left(100).split('\0').front();
    if (seen.contains(name))
    {
      return false;
    }
    seen.insert(name);
    offset += 512;
    const auto padded = qsizetype((*size + 511) / 512 * 512);
    if (padded > output.size() - offset)
    {
      return false;
    }
    if (header[156] == '5')
    {
      if (name != "tools++_linux/" || *size != 0)
      {
        return false;
      }
    }
    else
    {
      if (
        (header[156] != '0' && header[156] != '\0') || !name.startsWith("tools++_linux/"))
      {
        return false;
      }
      const auto file = QString::fromLatin1(name.mid(14));
      if (!PackageFiles.contains(file) || *size == 0)
      {
        return false;
      }
      auto data = output.mid(offset, qsizetype(*size));
      if (file != "toolsplusplus.fgd" && !linuxElf(data))
      {
        return false;
      }
      files.insert(file, std::move(data));
    }
    offset += padded;
  }
  for (const auto& tool : Tools)
  {
    if (!files.contains(tool))
    {
      return false;
    }
  }
  return end;
}
} // namespace

bool sourceToolsDownloadSupported()
{
#if defined(Q_OS_LINUX) && defined(Q_PROCESSOR_X86_64)
  return true;
#else
  return false;
#endif
}
QString sourceToolsDownloadUrl()
{
  return "https://github.com/ficool2/misc_tools/releases/download/v1/"
         "tools%2B%2B_linux.tar.gz";
}
QByteArray sourceToolsDownloadSha256()
{
  // Publisher asset 680036681; independently fetched and hashed during integration.
  // A mutable release URL must NOT silently select a new, unreviewed binary.
  return "f412b847e1a8a0d8c6db8725a847d6153d965e4e1cf3e61cd89e0f0ee259348a";
}
QString sourceToolsPublisherUrl()
{
  return "https://ficool2.github.io/HammerPlusPlus-Website/tools.html";
}
QString sourceToolsInstallDirectory()
{
  if (!sourceToolsDownloadSupported())
  {
    return {};
  }
  const auto data =
    QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
  if (data.isEmpty())
  {
    return {};
  }
  return data + "/compilers/toolsplusplus-linux-x86_64-"
         + QString::fromLatin1(sourceToolsDownloadSha256().left(16));
}

bool installSourceToolsArchive(
  const QByteArray& archive,
  const QString& destination,
  const QByteArray& expectedSha256,
  QString& error)
{
  error.clear();
  if (
    archive.isEmpty() || archive.size() > DownloadLimit || expectedSha256.size() != 64
    || QCryptographicHash::hash(archive, QCryptographicHash::Sha256).toHex()
         != expectedSha256)
  {
    error = "Tools++ package size/digest verification failed; nothing was installed.";
    return false;
  }
  auto files = QMap<QString, QByteArray>{};
  if (!unpack(archive, files))
  {
    error = "Tools++ archive layout, integrity or Linux x86-64 executables are invalid.";
    return false;
  }
  const auto target = QFileInfo{destination};
  if (
    !target.isAbsolute() || target.fileName().isEmpty() || target.exists()
    || target.isSymLink() || QFileInfo{target.absolutePath()}.isSymLink())
  {
    error = "Tools++ destination already exists or is unsafe; it was left unchanged.";
    return false;
  }
  if (!QDir{}.mkpath(target.absolutePath()))
  {
    error = "Cannot create the per-user compiler directory.";
    return false;
  }
  auto temporary = QTemporaryDir{target.absolutePath() + "/.tools-install-XXXXXX"};
  if (!temporary.isValid())
  {
    error = "Cannot create a private temporary compiler directory.";
    return false;
  }
  for (auto it = files.cbegin(); it != files.cend(); ++it)
  {
    auto file = QFile{temporary.path() + "/" + it.key()};
    const auto executable = it.key() != "toolsplusplus.fgd";
    const auto permissions = QFile::ReadOwner | QFile::WriteOwner
                             | (executable ? QFile::ExeOwner : QFile::Permissions{});
    if (
      !file.open(QIODevice::WriteOnly | QIODevice::NewOnly)
      || file.write(it.value()) != it.value().size() || !file.flush()
      || !file.setPermissions(permissions))
    {
      error = "Cannot write the complete compiler package; previous tools are unchanged.";
      return false;
    }
  }
  auto notice = QFile{temporary.path() + "/SOURCEBROOM-DOWNLOAD.txt"};
  const auto provenance =
    ("Downloaded directly from publisher for this user; not bundled with SourceBroom.\n"
     "Tools++ publisher terms and redistribution restrictions: "
     + sourceToolsPublisherUrl() + "\nURL: " + sourceToolsDownloadUrl()
     + "\nSHA256: " + QString::fromLatin1(expectedSha256) + "\n")
      .toUtf8();
  if (
    !notice.open(QIODevice::WriteOnly | QIODevice::NewOnly)
    || notice.write(provenance) != provenance.size() || !notice.flush())
  {
    error = "Cannot publish the complete compiler package; previous tools are unchanged.";
    return false;
  }
  notice.close();
  if (!QDir{}.rename(temporary.path(), destination))
  {
    error = "Cannot publish the complete compiler package; previous tools are unchanged.";
    return false;
  }
  temporary.setAutoRemove(false);
  return true;
}

SourceToolDownloader::SourceToolDownloader(
  QObject* parent, QNetworkAccessManager* network)
  : QObject{parent}
  , m_network{network ? network : new QNetworkAccessManager{this}}
  , m_timer{new QTimer{this}}
{
  m_network->setParent(this);
  m_timer->setObjectName("sourceToolsDownloadTimeout");
  m_timer->setSingleShot(true);
  connect(m_timer, &QTimer::timeout, this, [this] {
    m_error = "Tools++ download timed out. No tools were changed.";
    if (m_reply)
    {
      m_reply->abort();
    }
  });
}
bool SourceToolDownloader::running() const
{
  return m_running;
}
void SourceToolDownloader::start()
{
  if (m_running)
  {
    return;
  }
  if (!sourceToolsDownloadSupported())
  {
    emit finished(
      false, "Automatic Tools++ download currently supports Linux x86-64 only.");
    return;
  }
  m_running = true;
  m_error.clear();
  m_bytes.clear();
  m_redirects = 0;
  m_timer->start(180000);
  request(QUrl{sourceToolsDownloadUrl()});
}
void SourceToolDownloader::cancel()
{
  if (!m_running)
  {
    return;
  }
  m_error = "Tools++ download cancelled. No tools were changed.";
  if (m_reply)
  {
    m_reply->abort();
  }
}
void SourceToolDownloader::finish(const QString& error)
{
  m_timer->stop();
  m_running = false;
  m_bytes.clear();
  emit finished(error.isEmpty(), error.isEmpty() ? sourceToolsInstallDirectory() : error);
}
void SourceToolDownloader::request(const QUrl& url)
{
  if (url.scheme() != "https" || !url.userInfo().isEmpty()
      || (url.port() != -1 && url.port() != 443)
      || !QStringList{"github.com", "release-assets.githubusercontent.com",
                      "objects.githubusercontent.com"}.contains(url.host()))
  {
    finish("Tools++ download refused an unapproved redirect. No tools were changed.");
    return;
  }
  auto request = QNetworkRequest{url};
  request.setAttribute(
    QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
  request.setRawHeader("User-Agent", "SourceBroom-ToolsInstaller/1");
  m_reply = m_network->get(request);
  auto* reply = m_reply;
  reply->setReadBufferSize(DownloadLimit + 1);
  connect(reply, &QNetworkReply::downloadProgress, this, &SourceToolDownloader::progress);
  const auto read = [this, reply] {
    const auto remaining = DownloadLimit - m_bytes.size();
    const auto incoming = reply->read(remaining + 1);
    if (incoming.size() > remaining)
    {
      m_error = "Tools++ download exceeded its size limit. No tools were changed.";
      reply->abort();
    }
    else
    {
      m_bytes.append(incoming);
    }
  };
  connect(reply, &QIODevice::readyRead, this, read);
  connect(reply, &QNetworkReply::finished, this, [this, reply, read] {
    read();
    m_reply = nullptr;
    reply->deleteLater();
    if (!m_error.isEmpty())
    {
      finish(m_error);
      return;
    }
    if (reply->error() != QNetworkReply::NoError)
    {
      // Do not log CDN signed redirect URLs or environment-specific proxy details.
      finish("Tools++ network download failed. Retry or use Advanced manual setup.");
      return;
    }
    const auto redirect = reply->attribute(QNetworkRequest::RedirectionTargetAttribute);
    if (redirect.isValid())
    {
      if (++m_redirects > 5)
      {
        finish("Too many Tools++ download redirects.");
        return;
      }
      m_bytes.clear();
      this->request(reply->url().resolved(redirect.toUrl()));
      return;
    }
    auto error = QString{};
    if (reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() != 200)
    {
      error = "Tools++ server did not return a complete package.";
    }
    else
    {
      installSourceToolsArchive(
        m_bytes, sourceToolsInstallDirectory(), sourceToolsDownloadSha256(), error);
    }
    finish(error);
  });
}
} // namespace tb::ui

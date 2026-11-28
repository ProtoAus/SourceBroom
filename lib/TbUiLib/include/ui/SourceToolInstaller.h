/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>

class QNetworkAccessManager;
class QNetworkReply;
class QTimer;
class QUrl;

namespace tb::ui
{
bool sourceToolsDownloadSupported();
QString sourceToolsDownloadUrl();
QByteArray sourceToolsDownloadSha256();
QString sourceToolsPublisherUrl();
QString sourceToolsInstallDirectory();

// Installs only a digest-pinned Linux x86-64 Tools++ package, never executes it.
// expectedSha256 MUST be a trusted application pin, not download/server metadata.
// Synthetic archives can supply their own pin in offline tests. Publication is
// atomic and refuses any existing destination (including links); failure preserves it.
bool installSourceToolsArchive(
  const QByteArray& archive,
  const QString& destination,
  const QByteArray& expectedSha256,
  QString& error);

// Explicitly started by a consented UI action, never startup/discovery. Bounded
// HTTPS download, approved publisher/CDN redirects, timeout, cancellation, hash
// verification and safe extraction. No compiler is launched by this object.
class SourceToolDownloader : public QObject
{
  Q_OBJECT
private:
  QNetworkAccessManager* m_network;
  QNetworkReply* m_reply = nullptr;
  QTimer* m_timer;
  QByteArray m_bytes;
  QString m_error;
  int m_redirects = 0;
  bool m_running = false;

  void request(const QUrl& url);
  void finish(const QString& error);

public:
  // An optional manager transfers ownership to this object (offline fake replies
  // in tests); the production URL, pin and redirect policy remain unchanged.
  explicit SourceToolDownloader(
    QObject* parent = nullptr, QNetworkAccessManager* network = nullptr);
  bool running() const;
  void start();
  void cancel();

signals:
  void progress(qint64 received, qint64 total);
  void finished(bool success, const QString& message);
};
} // namespace tb::ui

/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once
#include <QByteArray>
#include <QString>

namespace tb::ui
{
// Resolve parent aliases; publication rejects a symlink/nonregular leaf.
QString sourceBuildResolvedOutput(const QString& path);
bool sourceBuildOutputSnapshot(
  const QString& path, QByteArray& digest, QByteArray& identity);
// Stream into an exclusive private destination sibling. New targets use atomic
// no-replace. Explicitly approved replacements use optimistic digest/identity
// checks and atomic rename, not in-place truncation. SourceBroom writers share
// a lock, but arbitrary external writers can race the final check/rename; this
// is NOT filesystem compare-and-swap. The original staging BSP is never removed.
bool publishSourceBuildBsp(
  const QString& source,
  const QString& destination,
  const QByteArray& expectedDigest,
  const QByteArray& expectedIdentity,
  bool existed,
  QString& error);
} // namespace tb::ui

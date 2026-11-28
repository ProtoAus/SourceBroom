/*
 SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <optional>

namespace tb::gl
{

// Order matches ResourceState's alternatives; no resource contents are retained.
enum class ResourcePhase
{
  Unloaded,
  Loading,
  Loaded,
  Ready,
  Dropping,
  Dropped,
  Failed
};

struct ResourceMemoryUsage
{
  // Main-thread-owned payload only. Workers/futures, object overhead, driver
  // staging/alignment and other GPU allocations are deliberately not included.
  size_t cpuBufferBytes = 0;
  size_t pendingUploadBytes = 0;
  size_t residentBytesEstimate = 0;
  bool known = false;
};

struct ResourceSnapshot
{
  std::array<size_t, 7> phases{};
  size_t registeredEntries = 0;
  size_t duplicateEntries = 0;
  std::optional<size_t> loadLimit;
  bool loadAdmissionTracking = false;
  size_t activeLoadLeases = 0;
  size_t peakLoadLeases = 0;
  size_t deniedLoadStarts = 0;
  size_t dormant = 0;
  size_t requested = 0;
  size_t unknownPayloadResources = 0;
  size_t cpuBufferBytes = 0;
  size_t pendingUploadBytes = 0;
  size_t residentBytesEstimate = 0;

  size_t count(const ResourcePhase phase) const
  {
    return phases[static_cast<size_t>(phase)];
  }
};

struct ResourceProcessMetrics
{
  size_t visited = 0;
  size_t changed = 0;
  size_t loadsStarted = 0;
  size_t deniedLoadStarts = 0;
  size_t uploads = 0;
  size_t uploadBytes = 0;
  std::chrono::steady_clock::duration elapsed{};
  std::chrono::steady_clock::duration notificationElapsed{};
  // CPU wall time issuing a complete resource upload, not GPU completion time.
  std::chrono::steady_clock::duration maxUploadElapsed{};
};

} // namespace tb::gl

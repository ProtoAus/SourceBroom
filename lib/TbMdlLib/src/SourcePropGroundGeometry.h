/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include <cstdint>
#include <optional>
#include <span>

namespace tb::mdl::source_prop_ground_geometry
{
// Private scalar geometry only. Success conveys no native ownership, metadata,
// editing, save or placement permission. Spans borrow stable storage for the call.
struct Point3
{
  double x;
  double y;
  double z;
};

struct BoxData
{
  Point3 min;
  Point3 max;
};

struct Footprint
{
  double minX;
  double maxX;
  double minY;
  double maxY;
};

struct Query
{
  unsigned int power;
  std::span<const Point3> basePositions;
  std::span<const Point3> positions;
  std::span<const std::uint32_t> indices;
  double chosenX;
  double chosenY;
  BoxData localBounds;
  Footprint deliveredFootprint;
  BoxData worldBounds;
};

struct Contact
{
  double originZ;
  double heightUpper;
  double excessUpper;
};

// Actual rounded XY disk, exact translated target and certified contact excess
// <= 2^-20 Source units, or refusal. No asynchronous FP control mutation during
// the call; production only observes controls. No persistent state or allocation.
std::optional<Contact> contact(const Query& query) noexcept;
} // namespace tb::mdl::source_prop_ground_geometry

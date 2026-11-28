/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include <optional>

namespace tb::mdl::source_prop_ground_math
{
// Private arithmetic foundation, not a geometry or authoring permission API.
struct Interval
{
  double lo;
  double hi;
};

struct TwoSum
{
  double sum;
  double residual;
};

enum class Direction
{
  Down,
  Up
};

bool compiledForAuditedPlatform() noexcept;
bool currentEnvironmentAdmitted() noexcept;

// Each numerical entry observes the executing thread's controls before arithmetic
// and again before publishing success. No asynchronous FP control mutation may
// occur during a call. Sticky exception flags may change; controls are never set.
// Intervals admit only ordered finite normal-or-zero endpoints. Signed zeros
// denote the same real. Any unsupported environment or unproved range refuses.
std::optional<Interval> interval(double lo, double hi) noexcept;
std::optional<Interval> add(Interval a, Interval b) noexcept;
std::optional<Interval> subtract(Interval a, Interval b) noexcept;
std::optional<Interval> multiply(Interval a, Interval b) noexcept;
std::optional<Interval> divide(Interval a, Interval b) noexcept;
std::optional<TwoSum> reviewedTwoSum(double a, double b) noexcept;
std::optional<double> exactSum(double a, double b) noexcept;

// Representation oracle only: the immediate finite IEEE neighbor, which MAY be
// subnormal. Such a result is NOT an admissible interval endpoint. Input must be
// normal or zero; stepping beyond max finite refuses rather than returning Inf.
std::optional<double> adjacentRepresentation(double value, Direction direction) noexcept;
} // namespace tb::mdl::source_prop_ground_math

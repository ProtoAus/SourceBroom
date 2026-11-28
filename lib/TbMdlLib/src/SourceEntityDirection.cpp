/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "mdl/SourceEntityDirection.h"

#include "vm/mat_ext.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>

namespace tb::mdl
{
namespace
{
bool whitespace(const char c)
{
  return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\f' || c == '\v';
}

std::optional<double> component(std::string_view& value)
{
  while (!value.empty() && whitespace(value.front()))
  {
    value.remove_prefix(1);
  }
  const auto end = value.find_first_of(" \t\r\n\f\v");
  auto token = value.substr(0, end);
  value.remove_prefix(token.size());
  // from_chars does not accept the ordinary leading plus sign.
  if (!token.empty() && token.front() == '+')
  {
    token.remove_prefix(1);
    if (token.empty() || token.front() == '-' || token.front() == '+')
    {
      return std::nullopt;
    }
  }
  if (token.empty())
  {
    return std::nullopt;
  }
  double number = 0;
  const auto [ptr, error] =
    std::from_chars(token.data(), token.data() + token.size(), number);
  if (
    error != std::errc{} || ptr != token.data() + token.size() || !std::isfinite(number))
  {
    return std::nullopt;
  }
  return number;
}

vm::mat4x4d orientation(const SourceEntityDirection& direction)
{
  const auto& a = direction.angles;
  // Reduce in degrees first so even very large finite input stays usable.
  return vm::rotation_matrix(
    vm::to_radians(std::remainder(a.z(), 360.0)),
    vm::to_radians(std::remainder(a.x(), 360.0)),
    vm::to_radians(std::remainder(a.y(), 360.0)));
}

double yawDegrees(const double radians)
{
  auto degrees = std::fmod(vm::to_degrees(radians), 360.0);
  if (degrees < 0)
  {
    const auto wrapped = degrees + 360;
    // Wrapping a tiny negative yaw can round away the entire rotation.
    if (wrapped != 360)
    {
      degrees = wrapped;
    }
  }
  return degrees == 0 ? 0 : degrees;
}

std::string encode(const vm::vec3d& angles, const bool scalar)
{
  auto stream = std::ostringstream{};
  stream.imbue(std::locale::classic());
  stream << std::setprecision(std::numeric_limits<double>::max_digits10);
  if (scalar)
  {
    stream << angles.y();
  }
  else
  {
    stream << angles.x() << ' ' << angles.y() << ' ' << angles.z();
  }
  return stream.str();
}
} // namespace

std::optional<SourceEntityDirection> parseSourceEntityDirection(
  const std::string_view key, std::string_view value)
{
  const auto kind = key == "angle"    ? SourceDirectionKind::Yaw
                    : key == "angles" ? SourceDirectionKind::Angles
                                      : SourceDirectionKind::Direction;
  if (key != "angle" && key != "angles" && key != "pushdir" && key != "movedir")
  {
    return std::nullopt;
  }
  auto angles = vm::vec3d{0, 0, 0};
  const auto count = kind == SourceDirectionKind::Yaw ? 1u : 3u;
  for (size_t i = 0; i < count; ++i)
  {
    const auto number = component(value);
    if (!number)
    {
      return std::nullopt;
    }
    angles[count == 1 ? 1 : i] = *number;
  }
  if (!std::all_of(value.begin(), value.end(), whitespace))
  {
    return std::nullopt;
  }
  const auto vertical = kind != SourceDirectionKind::Angles && angles.x() == 0
                        && angles.z() == 0 && (angles.y() == -1 || angles.y() == -2);
  if (vertical)
  {
    angles = vm::vec3d{angles.y() == -1 ? -90.0 : 90.0, 0, 0};
  }
  return SourceEntityDirection{angles, kind, vertical};
}

vm::vec3d sourceEntityDirectionForward(const SourceEntityDirection& direction)
{
  return orientation(direction) * vm::vec3d{1, 0, 0};
}

std::optional<std::string> rotateSourceEntityDirection(
  const std::string_view key,
  const std::string_view original,
  const vm::vec3d& axis,
  const double radians)
{
  const auto direction = parseSourceEntityDirection(key, original);
  if (
    !direction || !std::isfinite(radians) || !std::isfinite(axis.x())
    || !std::isfinite(axis.y()) || !std::isfinite(axis.z()))
  {
    return std::nullopt;
  }
  const auto scale =
    std::max({std::abs(axis.x()), std::abs(axis.y()), std::abs(axis.z())});
  if (scale == 0)
  {
    return std::nullopt;
  }
  const auto scalar = direction->kind == SourceDirectionKind::Yaw;
  if (scalar && (direction->vertical || axis.x() != 0 || axis.y() != 0))
  {
    return std::nullopt;
  }
  const auto angle = std::remainder(radians, vm::constants<double>::two_pi());
  if (angle == 0)
  {
    return std::string{original};
  }
  const auto rotation = vm::rotation_matrix(vm::normalize(axis / scale), angle);
  const auto matrix = rotation * orientation(*direction);
  if (
    direction->vertical
    && vm::length(matrix * vm::vec3d{1, 0, 0} - sourceEntityDirectionForward(*direction))
         <= 8 * std::numeric_limits<double>::epsilon())
  {
    return std::string{original};
  }
  // atan2 with the horizontal length remains stable near both pitch poles.
  // At a pole yaw and roll are coupled; choose zero roll and retain their
  // combined orientation in yaw instead of dividing by cos(pitch).
  const auto horizontal = std::hypot(matrix[0][0], matrix[0][1]);
  const auto pitch = std::atan2(-matrix[0][2], horizontal);
  const auto pole = horizontal <= 8 * std::numeric_limits<double>::epsilon();
  const auto yaw = pole ? std::atan2(-matrix[1][0], matrix[1][1])
                        : std::atan2(matrix[0][1], matrix[0][0]);
  // Undo yaw in the O(1) XY basis entries. Using the two O(cos(pitch))
  // Z residuals loses roll precision when a world rotation cancels near a pole.
  const auto sine = std::sin(yaw);
  const auto cosine = std::cos(yaw);
  const auto roll = pole ? 0.0
                         : std::atan2(
                             sine * matrix[2][0] - cosine * matrix[2][1],
                             -sine * matrix[1][0] + cosine * matrix[1][1]);
  // Wrapped yaw avoids accidentally emitting a direction sentinel.
  return encode(
    vm::vec3d{vm::to_degrees(pitch), yawDegrees(yaw), vm::to_degrees(roll)}, scalar);
}
} // namespace tb::mdl

/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "mdl/SourceEntityDirection.h"

#include "mdl/EntityDefinition.h"
#include "mdl/PropertyDefinition.h"

#include "vm/mat_ext.h"

#include <fmt/format.h>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <limits>
#include <variant>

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

// Trigonometry leaves noise such as 359.99999999999994 or 12.500000000000002. Keep up to
// three decimals where the result is that value, and two for any other orientation.
double cleanDegrees(const double degrees)
{
  const auto fine = std::round(degrees * 1000.0) / 1000.0;
  const auto clean =
    std::abs(degrees - fine) < 1e-6 ? fine : std::round(degrees * 100.0) / 100.0;
  return clean == 0 ? 0 : clean; // no negative zero
}

double cleanYaw(const double degrees)
{
  const auto wrapped = std::fmod(degrees, 360.0);
  const auto clean = cleanDegrees(wrapped < 0 ? wrapped + 360.0 : wrapped);
  // Yaw stays in [0, 360), so it can never turn into a -1 or -2 direction sentinel.
  return clean >= 360 ? 0 : clean;
}

vm::vec3d cleanAngles(const vm::vec3d& angles)
{
  const auto roll = cleanDegrees(angles.z());
  return {cleanDegrees(angles.x()), cleanYaw(angles.y()), roll == -180 ? 180 : roll};
}

std::string encode(const vm::vec3d& angles, const bool scalar)
{
  // The shortest text that reads back as the same number, in any locale.
  return scalar ? fmt::format("{}", angles.y())
                : fmt::format("{} {} {}", angles.x(), angles.y(), angles.z());
}
} // namespace

std::optional<SourceDirectionKind> sourceEntityDirectionKind(
  const std::string_view key, const EntityDefinition* definition)
{
  if (key == "angle")
  {
    return SourceDirectionKind::Yaw;
  }
  if (key == "angles")
  {
    return SourceDirectionKind::Angles;
  }
  if (key == "pushdir" || key == "movedir")
  {
    return SourceDirectionKind::Direction;
  }
  const auto* property =
    definition ? getKeyValuePropertyDefinition(*definition, std::string{key}) : nullptr;
  return property
             && std::holds_alternative<PropertyValueTypes::Angles>(property->valueType)
           ? std::optional{SourceDirectionKind::Angles}
           : std::nullopt;
}

std::optional<SourceEntityDirection> parseSourceEntityDirection(
  const std::string_view key, const std::string_view value)
{
  const auto kind = sourceEntityDirectionKind(key);
  return kind ? parseSourceEntityDirection(*kind, value) : std::nullopt;
}

std::optional<SourceEntityDirection> parseSourceEntityDirection(
  const SourceDirectionKind kind, std::string_view value)
{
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
  const auto kind = sourceEntityDirectionKind(key);
  return kind ? rotateSourceEntityDirection(*kind, original, axis, radians)
              : std::nullopt;
}

std::optional<std::string> rotateSourceEntityDirection(
  const SourceDirectionKind kind,
  const std::string_view original,
  const vm::vec3d& axis,
  const double radians)
{
  const auto direction = parseSourceEntityDirection(kind, original);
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
  // Below the written precision an encoded vertical direction stays as it is.
  if (
    direction->vertical
    && vm::length(matrix * vm::vec3d{1, 0, 0} - sourceEntityDirectionForward(*direction))
         <= vm::to_radians(0.005))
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
  const auto result = cleanAngles(
    vm::vec3d{vm::to_degrees(pitch), vm::to_degrees(yaw), vm::to_degrees(roll)});
  // A rotation below the written precision is no edit: keep the original text.
  const auto& before = direction->angles;
  const auto unchanged = [&](const size_t i) {
    return std::abs(std::remainder(result[i] - before[i], 360.0)) < 1e-9;
  };
  return !direction->vertical && unchanged(1)
             && (scalar || (unchanged(0) && unchanged(2)))
           ? std::string{original}
           : encode(result, scalar);
}
} // namespace tb::mdl

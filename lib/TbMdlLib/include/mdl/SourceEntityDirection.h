/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include "vm/vec.h"

#include <optional>
#include <string>
#include <string_view>

namespace tb::mdl
{
struct EntityDefinition;

enum class SourceDirectionKind
{
  Yaw,
  Angles,
  Direction
};

struct SourceEntityDirection
{
  // Source degrees: pitch (positive down), yaw, roll. Not an XYZ direction vector.
  vm::vec3d angles;
  SourceDirectionKind kind;
  bool vertical;
};

// How a key encodes a direction. "angle", "angles", "pushdir" and "movedir" have fixed
// meanings; any other key qualifies only if the definition declares it as an FGD "angle".
std::optional<SourceDirectionKind> sourceEntityDirectionKind(
  std::string_view key, const EntityDefinition* definition = nullptr);

std::optional<SourceEntityDirection> parseSourceEntityDirection(
  SourceDirectionKind kind, std::string_view value);
std::optional<SourceEntityDirection> parseSourceEntityDirection(
  std::string_view key, std::string_view value);
vm::vec3d sourceEntityDirectionForward(const SourceEntityDirection& direction);
// Applies a world-axis rotation to the original value, not to a previous preview.
// Scalar yaw accepts only Z axes and refuses encoded vertical values.
// Results are clean decimals: at most three places, no 360 and no negative zero. A
// rotation too small to change them returns the original text.
std::optional<std::string> rotateSourceEntityDirection(
  SourceDirectionKind kind,
  std::string_view original,
  const vm::vec3d& axis,
  double radians);
std::optional<std::string> rotateSourceEntityDirection(
  std::string_view key, std::string_view original, const vm::vec3d& axis, double radians);
} // namespace tb::mdl

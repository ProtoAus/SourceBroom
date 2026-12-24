/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include "base/Result.h"

#include "vm/vec.h"

#include <optional>
#include <string>

namespace tb::mdl
{
class Map;

enum class SourceSurfPreset
{
  Teleport,
  StageTeleport,
  FallReset,
  Booster,
  Checkpoint
};

struct SourceSurfPresetOptions
{
  SourceSurfPreset preset = SourceSurfPreset::Teleport;
  std::string destination = {}; // Empty generates a name, except for FallReset.
  std::optional<vm::vec3d> exitPosition = std::nullopt;
  vm::vec3d pushAngles{0, 0, 0};
  int speed = 1000;
};

std::optional<vm::vec3d> defaultSourceSurfExit(const Map& map, SourceSurfPreset preset);

/** Returns the destination name (empty for a booster). Checkpoints are named
 * destination points only; all triggers convert one selected world brush. */
Result<std::string> createSourceSurfPreset(
  Map& map, const SourceSurfPresetOptions& options = {});
} // namespace tb::mdl

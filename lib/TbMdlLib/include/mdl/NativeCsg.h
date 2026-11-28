/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include "mdl/Brush.h"

#include <utility>
#include <vector>

namespace tb::mdl
{
class Map;
class BrushNode;
enum class NativeCsgOperation
{
  Merge,
  Subtract,
  Intersect,
  Hollow
};
/** Source-only, bounded ordinary-brush CSG with native ownership/history. */
bool nativeCsg(Map& map, NativeCsgOperation operation);

/** Adopt prepared outward extrusions additively. Each face must retain its literal
 * source-side provenance. Fresh solid/side IDs, source ownership and history are
 * admitted as one batch; original solids are never removed or rewritten.
 * Returns output pointers only after success; rejected candidates stay private.
 */
std::vector<BrushNode*> nativeExtrudeBrushesOutward(
  Map& map, std::vector<std::pair<BrushNode*, Brush>> candidates);
} // namespace tb::mdl

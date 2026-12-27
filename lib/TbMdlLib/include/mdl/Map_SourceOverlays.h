/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include "mdl/NodeContents.h"

#include "vm/mat.h"
#include "vm/vec.h"

#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace tb::mdl
{
class Entity;
class Map;
class Node;
struct EntityDefinition;

/**
 * Turns a new entity into an overlay that can be saved. Unless it has a material, it
 * takes the current material if that is a decal, or else that of the overlay that was
 * added last. It is on no surface yet.
 */
void initSourceOverlay(
  const Map& map, Entity& entity, const EntityDefinition* definition);

/**
 * Turns another point entity into an overlay on the surface closest to it. An infodecal
 * keeps its image.
 */
void convertToSourceOverlay(const Map& map, Entity& entity);

/**
 * Fixes the overlays among nodes that are about to be transformed. An overlay moves along
 * with the brushes it is on. Without them it sticks to the surface it gets closest to.
 */
void transformSourceOverlays(
  const Map& map,
  const vm::mat4x4d& transformation,
  std::vector<std::pair<Node*, NodeContents>>& nodes);

/**
 * Finds the sides for selected overlays that list sides which they do not touch, such as
 * after pasting them from another map.
 */
bool repairSelectedSourceOverlays(Map& map);

/** Puts the selected overlays on every side of their surface that they cover. */
bool coverSurfaceWithSelectedSourceOverlays(Map& map);

/** The size at which an image looks like the materials around it, once it is loaded. */
std::optional<vm::vec2d> sourceOverlayImageSize(
  const Map& map, const std::string& materialName);

/** Gives the selected overlays the size of their image. */
bool resetSelectedSourceOverlaySizes(Map& map);

/**
 * Sets the material of the selected entities. Overlays that had the size of their old
 * image, or none, get the size of the new one.
 */
bool setSourceOverlayMaterial(
  Map& map, const std::string& key, const std::string& materialName);
} // namespace tb::mdl

/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include "mdl/SourceDecal.h"

#include "kd/reflection_decl.h"

#include "vm/bbox.h"
#include "vm/mat.h"
#include "vm/vec.h"

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace tb::mdl
{
class Brush;
class BrushFace;
class Entity;
struct EntityDefinition;

constexpr auto SourceOverlayClassname = std::string_view{"info_overlay"};

/**
 * What an info_overlay prints, and on which brush sides.
 *
 * The image is a quad in the plane through the origin with the axes u and v. Compilers
 * move it along the normal onto each of the listed sides and cut it off at their edges.
 */
struct SourceOverlay
{
  vm::vec3d origin;
  vm::vec3d u;
  vm::vec3d v;
  vm::vec3d normal;
  // Relative to the origin, along u and v. Clockwise from the lower left.
  std::array<vm::vec2d, 4> corners;
  // The part of the image to show, where 0 is left or top and 1 is right or bottom. The
  // first corner takes start, the third takes end.
  vm::vec2d start;
  vm::vec2d end;
  // Native side IDs.
  std::vector<std::string> sides;

  kdl_reflect_decl(SourceOverlay, origin, u, v, normal, corners, start, end, sides);

  std::array<vm::vec3d, 4> positions() const;
  // A little thicker than the image, towards the player.
  vm::bbox3d bounds() const;
  vm::vec2d size() const;
};

bool isSourceOverlay(const Entity& entity);

/**
 * Reads an info_overlay. Returns nullopt for any other class, and if a key that decides
 * where the overlay is has no or no clear value. Such an overlay must be kept as it is.
 */
std::optional<SourceOverlay> readSourceOverlay(const Entity& entity);

/**
 * Updates the keys whose value differs and keeps the text of all others. Missing keys are
 * added with the spelling of the given definition, or else with that of Valve's. The
 * entity's own origin follows that of the overlay.
 */
void writeSourceOverlay(
  Entity& entity,
  const SourceOverlay& overlay,
  const EntityDefinition* definition = nullptr);

/** An upright overlay of the given size on a surface, on no sides yet. */
SourceOverlay makeSourceOverlay(
  const vm::vec3d& origin, const vm::vec3d& normal, const vm::vec2d& size);

/** Gives the overlay another size around the middle of its image. */
SourceOverlay resizeSourceOverlay(SourceOverlay overlay, const vm::vec2d& size);

/**
 * Moves an overlay together with the surface that it is on. A mirrored image stays a
 * right-handed overlay: its texture coordinates are swapped instead. Returns nullopt if
 * nothing would be left of it.
 */
std::optional<SourceOverlay> transformSourceOverlay(
  const SourceOverlay& overlay, const vm::mat4x4d& transformation);

/**
 * Puts an overlay onto the plane of a face. It keeps its angle to the upright position,
 * so an image that is upright on one wall is upright on every other wall.
 */
SourceOverlay alignSourceOverlay(SourceOverlay overlay, const BrushFace& face);

/**
 * The parts of an overlay that lie on a face or, if it has one, on its displacement.
 * Empty if the overlay misses the face or the face is not drawn in game. Clockwise seen
 * from outside, like the polygon of a decal. Does not check whether the overlay lists the
 * face.
 */
std::vector<std::vector<SourceDecalVertex>> sourceOverlayPolygons(
  const SourceOverlay& overlay, const Brush& brush, const BrushFace& face);

/** A side that an overlay can be on. */
struct SourceOverlaySurface
{
  const Brush* brush = nullptr;
  const BrushFace* face = nullptr;
  std::string side;
};

/** The surface that is closest to the overlay, within reach. */
const SourceOverlaySurface* findSourceOverlaySurface(
  const SourceOverlay& overlay, const std::vector<SourceOverlaySurface>& surfaces);

/** The sides in the plane of the given surface that the overlay covers a part of. */
std::vector<std::string> coveredSourceOverlaySides(
  const SourceOverlay& overlay,
  const SourceOverlaySurface& surface,
  const std::vector<SourceOverlaySurface>& surfaces);

// How far an overlay looks for a surface to stick to.
constexpr auto SourceOverlayReach = 64.0;
} // namespace tb::mdl

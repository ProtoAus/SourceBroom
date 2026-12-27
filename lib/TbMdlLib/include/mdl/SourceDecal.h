/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include "vm/bbox.h"
#include "vm/plane.h"
#include "vm/ray.h"
#include "vm/vec.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace tb::mdl
{
class Brush;
class BrushFace;
class Grid;
struct EntityDefinition;

// How far from a surface Source still prints an infodecal on it.
constexpr auto SourceDecalDistance = 4.0;

struct SourceDecalVertex
{
  vm::vec3d position;
  vm::vec2f uv;
};

// Whether a surface with this material is there in game: not nodraw, a trigger or the sky.
bool isDrawnInSourceGame(const std::string& materialName);

// The directions in which an upright image runs to its right and to its bottom. The top
// is up on walls, towards +Y on floors and towards -Y on ceilings.
struct SourceDecalAxes
{
  vm::vec3d s;
  vm::vec3d t;
};
SourceDecalAxes sourceDecalAxes(const vm::vec3d& normal);

/**
 * The part of an infodecal that Source prints on one brush face, in the winding order of
 * the face. Empty if the face is out of reach, is not drawn in game or does not meet the
 * decal. The surface alone orients the image, so there is no angle to pass.
 *
 * Displacement surfaces are not supported and give an empty result.
 */
std::vector<SourceDecalVertex> sourceDecalPolygon(
  const Brush& brush,
  const BrushFace& face,
  const vm::vec3d& origin,
  const vm::vec2d& size);

// Every brush that can receive a decal of the given size meets these bounds.
vm::bbox3d sourceDecalBounds(const vm::vec3d& origin, const vm::vec2d& size);

// Whether entities of this class print a decal, such as infodecal.
bool isDecalEntity(const EntityDefinition& definition);

// Whether new entities of this class go onto the surface that the user points at.
bool isPlacedOnSourceSurface(const EntityDefinition& definition);

// Whether a material key of this class takes a decal or overlay rather than any material.
bool isDecalMaterialKey(const EntityDefinition& definition, const std::string& key);

// Whether the name alone marks a decal: its folder, a leading '{' or a word in the name.
// Games also keep decals next to the world materials they belong to, under any name.
bool isDecalMaterialName(std::string_view name);

// Whether the text of a VMT declares a decal, by $decal or by the DecalModulate shader.
bool isDecalMaterialText(std::string_view vmt);

// Where a new decal or overlay goes when the user points at a surface: on the surface itself, since
// the usual placement keeps the entity's box in front of it and out of the decal's reach.
std::optional<vm::vec3d> sourceDecalOrigin(
  const Grid& grid, const vm::plane3d& surface, const vm::ray3d& ray);
} // namespace tb::mdl

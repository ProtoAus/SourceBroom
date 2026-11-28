/*
 Copyright (C) 2025 Kristian Duske

 This file is part of TrenchBroom.

 TrenchBroom is free software: you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation, either version 3 of the License, or
 (at your option) any later version.

 TrenchBroom is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.

 You should have received a copy of the GNU General Public License
 along with TrenchBroom. If not, see <http://www.gnu.org/licenses/>.
 */

#pragma once

#include "vm/plane.h"
#include "vm/util.h"
#include "vm/vec.h"

#include <vector>

namespace tb::mdl
{
struct UvAttributes;
class Map;
class BrushFaceHandle;
struct UvCoordSystemSnapshot;

enum class UvAxis;
enum class UvSign;
enum class UvPolicy;
enum class UvFitMode;

struct UpdateBrushFaceAttributes;

enum class WrapStyle;

enum class UvJustifyDirection
{
  Left,
  Right,
  Up,
  Down,
};

enum class UvFitDirection
{
  Horizontal,
  Vertical,
};

bool createBrush(Map& map, const std::vector<vm::vec3d>& points);

bool setBrushFaceAttributes(Map& map, const UpdateBrushFaceAttributes& update);
bool canSetSourceLightmapScale(
  const Map& map, const std::vector<BrushFaceHandle>& faces, int scale);
bool setSourceLightmapScale(
  Map& map, const std::vector<BrushFaceHandle>& faces, int scale);
bool canCreateSourceDisplacement(const Map& map, size_t power);
bool createSourceDisplacement(Map& map, size_t power);

bool setSourceDisplacementDistance(Map& map, size_t row, size_t column, double distance);
bool paintSourceDisplacementDistances(
  Map& map, const vm::vec3d& center, double radius, double amount);
bool levelSourceDisplacementDistances(
  Map& map, const vm::vec3d& center, double radius, double level, double strength);
bool smoothSourceDisplacementDistances(
  Map& map, const vm::vec3d& center, double radius, double strength);
bool paintSourceDisplacementAlphas(
  Map& map, const vm::vec3d& center, double radius, double amount);
bool setSourceDisplacementAlpha(Map& map, size_t row, size_t column, double alpha);
bool initializeSourceDisplacementAlphas(Map& map);
bool setSourceDisplacementOffset(
  Map& map, size_t row, size_t column, const vm::vec3d& offset);
bool paintSourceDisplacementOffsets(
  Map& map, const vm::vec3d& center, double radius, const vm::vec3d& vector);
bool initializeSourceDisplacementOffsets(Map& map);
bool canSewSourceDisplacements(const Map& map);
bool sewSourceDisplacements(Map& map);

bool copyUv(
  Map& map,
  const UvCoordSystemSnapshot& coordSystemSnapshot,
  const UvAttributes& uvAttributes,
  const vm::plane3d& sourceFacePlane,
  WrapStyle wrapStyle);

bool translateUv(
  Map& map,
  const vm::vec3f& cameraUp,
  const vm::vec3f& cameraRight,
  const vm::vec2f& delta);

bool rotateUv(Map& map, float angle);

bool shearUv(Map& map, const vm::vec2f& factors);

bool flipUv(
  Map& map,
  const vm::vec3f& cameraUp,
  const vm::vec3f& cameraRight,
  vm::direction cameraRelativeFlipDirection);

void alignUv(Map& map, UvPolicy uvPolicy);
void justifyUv(Map& map, UvJustifyDirection uvJustifyDirection, UvPolicy uvPolicy);
void fitUv(
  Map& map, UvFitDirection uvFitDirection, UvPolicy uvPolicy, UvFitMode uvFitMode);
void autoFitUv(Map& map);

} // namespace tb::mdl

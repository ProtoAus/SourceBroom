/* Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include "base/Color.h"

#include "kd/reflection_decl.h"

#include <iosfwd>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace tb::mdl
{

// Hammer FGD helpers: editor-only visuals that a class header declares and the editor
// draws for selected point entities. Every value is read from entity keys when drawn.

// sphere(key): a sphere whose radius is the key's value ("radius" when omitted).
struct SphereHelper
{
  std::string radiusKey = "radius";

  kdl_reflect_decl(SphereHelper, radiusKey);
};

// line(r g b, otherKey, thisKey[, otherKey2, thisKey2]): with one pair, lines from this
// entity to every entity whose otherKey equals this entity's thisKey value (e.g.
// targetname = target); with two pairs, lines between the two matched entity sets.
struct LineHelper
{
  Color color;
  std::string otherKey;
  std::string thisKey;
  std::optional<std::string> endOtherKey = std::nullopt;
  std::optional<std::string> endThisKey = std::nullopt;

  kdl_reflect_decl(LineHelper, color, otherKey, thisKey, endOtherKey, endThisKey);
};

// lightcone(inner, outer, color, pitchScale): a spotlight's inner and outer cones,
// whose half-angles in degrees are the inner/outer keys. The light points along
// -pitch * pitchScale, because light pitch is inverted relative to entity angles.
//
// lightconenew(inner, outer, color) is Black Mesa's form for its newer lights, whose
// keys hold full cone angles: its FGD notes that a value of 90 is Hammer's 45 degree
// cone. It is the same helper with the angles halved (angleScale 0.5).
struct LightConeHelper
{
  std::string innerKey = "_inner_cone";
  std::string outerKey = "_cone";
  std::string colorKey = "_light";
  float pitchScale = 1.0f;
  float angleScale = 1.0f;

  kdl_reflect_decl(LightConeHelper, innerKey, outerKey, colorKey, pitchScale, angleScale);
};

// frustum(fov, near, far, color, pitchScale): a projected texture's view frustum with
// the given full field of view in degrees and near/far distances.
struct FrustumHelper
{
  std::string fovKey = "_fov";
  std::string nearKey = "_nearplane";
  std::string farKey = "_farplane";
  std::string colorKey = "_light";
  float pitchScale = -1.0f;

  kdl_reflect_decl(FrustumHelper, fovKey, nearKey, farKey, colorKey, pitchScale);
};

using EntityHelper = std::variant<SphereHelper, LineHelper, LightConeHelper, FrustumHelper>;

std::ostream& operator<<(std::ostream& lhs, const EntityHelper& rhs);

// Appends helpers not already present, keeping declaration order.
void appendEntityHelpers(
  std::vector<EntityHelper>& helpers, const std::vector<EntityHelper>& additional);

} // namespace tb::mdl

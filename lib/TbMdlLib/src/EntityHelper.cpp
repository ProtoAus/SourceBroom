/* Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later */

#include "mdl/EntityHelper.h"

#include "kd/reflection_impl.h"

#include <algorithm>
#include <ostream>

namespace tb::mdl
{

kdl_reflect_impl(SphereHelper);
kdl_reflect_impl(LineHelper);
kdl_reflect_impl(LightConeHelper);
kdl_reflect_impl(FrustumHelper);

std::ostream& operator<<(std::ostream& lhs, const EntityHelper& rhs)
{
  std::visit([&](const auto& helper) { lhs << helper; }, rhs);
  return lhs;
}

void appendEntityHelpers(
  std::vector<EntityHelper>& helpers, const std::vector<EntityHelper>& additional)
{
  for (const auto& helper : additional)
  {
    if (std::ranges::find(helpers, helper) == helpers.end())
    {
      helpers.push_back(helper);
    }
  }
}

} // namespace tb::mdl

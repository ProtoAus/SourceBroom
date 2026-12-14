/* Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later */
#include "mdl/Entity.h"
#include "mdl/EntityNode.h"
#include "mdl/LayerNode.h"
#include "mdl/MapFormat.h"
#include "mdl/WorldNode.h"
#include "render/EntityModelRenderer.h"

#include <catch2/catch_test_macros.hpp>

namespace tb::render
{
TEST_CASE("EntityModelRenderer reads per-entity Source light and sun shadow colors")
{
  const auto anchored = vm::bbox3f{{-8, -8, 0}, {8, 8, 16}};
  auto world = mdl::WorldNode{{}, {}, mdl::MapFormat::SourceVMF};
  for (const auto* name : {"light", "light_spot", "light_environment"})
  {
    CAPTURE(name);
    auto* node = new mdl::EntityNode{mdl::Entity{
      {{"classname", name}, {"_light", "255 0 0 10"}, {"_AMBIENT", "0 0 255 400"}}}};
    world.defaultLayer()->addChild(node);
    const auto sprite = sourceLightSprite(*node, anchored);
    REQUIRE(sprite);
    CHECK(sprite->light == RgbaF{1, 0, 0, 1});
    if (node->entity().classname() == "light_environment")
    {
      CHECK(sprite->ambient == RgbaF{0, 0, 1, 1});
      CHECK(sprite->verticalOffset == -8.0f);
      CHECK(sourceLightSprite(*node, vm::bbox3f{8.0f})->verticalOffset == 0.0f);
    }
    else
    {
      CHECK(sprite->ambient == RgbaF{0, 0, 0, 0});
      CHECK(sprite->verticalOffset == 0.0f);
    }
    node->setEntity(mdl::Entity{{{"classname", name}, {"_light", "0 255 0 0"}}});
    CHECK(sourceLightSprite(*node, anchored)->light == RgbaF{0, 1, 0, 1});
  }

  auto* other = new mdl::EntityNode{mdl::Entity{{{"classname", "env_sprite"}}}};
  world.defaultLayer()->addChild(other);
  CHECK_FALSE(sourceLightSprite(*other, anchored));
  auto quake = mdl::WorldNode{{}, {}, mdl::MapFormat::Standard};
  auto* light = new mdl::EntityNode{mdl::Entity{{{"classname", "light"}}}};
  quake.defaultLayer()->addChild(light);
  CHECK_FALSE(sourceLightSprite(*light, anchored));
}
} // namespace tb::render

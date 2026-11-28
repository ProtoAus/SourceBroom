/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "mdl/SourceEntityCategory.h"

#include <algorithm>
#include <set>
#include <string>

#include <catch2/catch_test_macros.hpp>

namespace tb::mdl
{

TEST_CASE("sourceEntityCategory")
{
  using enum SourceEntityCategory;

  SECTION("what a mapper places most")
  {
    CHECK(sourceEntityCategory("info_player_start") == Player);
    CHECK(sourceEntityCategory("info_player_terrorist") == Player);
    CHECK(sourceEntityCategory("info_player_counterterrorist") == Player);
    CHECK(sourceEntityCategory("info_teleport_destination") == Player);
    CHECK(sourceEntityCategory("light") == Lighting);
    CHECK(sourceEntityCategory("light_spot") == Lighting);
    CHECK(sourceEntityCategory("light_environment") == Lighting);
    CHECK(sourceEntityCategory("prop_static") == Prop);
    CHECK(sourceEntityCategory("prop_dynamic") == Prop);
    CHECK(sourceEntityCategory("prop_physics_multiplayer") == Prop);
  }

  SECTION("a whole name wins over the first word")
  {
    // The env_ classes are several kinds of thing.
    CHECK(sourceEntityCategory("env_cubemap") == Lighting);
    CHECK(sourceEntityCategory("env_fog_controller") == Lighting);
    CHECK(sourceEntityCategory("env_soundscape") == Sound);
    CHECK(sourceEntityCategory("env_soundscape_triggerable") == Sound);
    CHECK(sourceEntityCategory("env_message") == Display);
    CHECK(sourceEntityCategory("env_entity_maker") == Logic);
    CHECK(sourceEntityCategory("env_sprite") == Effect);
    CHECK(sourceEntityCategory("env_smokestack") == Effect);
    // info_ and point_ classes likewise.
    CHECK(sourceEntityCategory("info_target") == Logic);
    CHECK(sourceEntityCategory("info_particle_system") == Effect);
    CHECK(sourceEntityCategory("info_overlay") == Decal);
    CHECK(sourceEntityCategory("point_template") == Logic);
    CHECK(sourceEntityCategory("point_viewcontrol") == Display);
    CHECK(sourceEntityCategory("point_spotlight") == Lighting);
    CHECK(sourceEntityCategory("logic_playmovie") == Display);
    CHECK(sourceEntityCategory("game_text") == Display);
    CHECK(sourceEntityCategory("game_globalvars") == Logic);
  }

  SECTION("the other kinds")
  {
    CHECK(sourceEntityCategory("logic_relay") == Logic);
    CHECK(sourceEntityCategory("math_counter") == Logic);
    CHECK(sourceEntityCategory("filter_activator_name") == Logic);
    CHECK(sourceEntityCategory("ambient_generic") == Sound);
    CHECK(sourceEntityCategory("weapon_ak47") == Item);
    CHECK(sourceEntityCategory("item_healthkit") == Item);
    CHECK(sourceEntityCategory("momentum_powerup_haste") == Item);
    CHECK(sourceEntityCategory("infodecal") == Decal);
    CHECK(sourceEntityCategory("path_track") == Physics);
    CHECK(sourceEntityCategory("phys_hinge") == Physics);
    CHECK(sourceEntityCategory("npc_citizen") == Npc);
    CHECK(sourceEntityCategory("info_node_hint") == Npc);
  }

  SECTION("unknown names, case and near misses")
  {
    CHECK(sourceEntityCategory("") == Other);
    CHECK(sourceEntityCategory("func_instance") == Other);
    CHECK(sourceEntityCategory("my_custom_entity") == Other);
    CHECK(sourceEntityCategory("INFO_PLAYER_START") == Player);
    CHECK(sourceEntityCategory("Prop_Static") == Prop);
    // "light" begins every light class; "lighthouse_prop" is not asked for, but a
    // class that merely contains a known word elsewhere is not that kind.
    CHECK(sourceEntityCategory("my_light") == Other);
    CHECK(sourceEntityCategory("info_targets") == Other);
  }
}

TEST_CASE("Source entity categories have distinct headings in display order")
{
  CHECK(SourceEntityCategories.front() == SourceEntityCategory::Player);
  CHECK(SourceEntityCategories[1] == SourceEntityCategory::Lighting);
  CHECK(SourceEntityCategories[2] == SourceEntityCategory::Prop);
  CHECK(SourceEntityCategories.back() == SourceEntityCategory::Other);
  auto names = std::set<std::string>{};
  for (const auto category : SourceEntityCategories)
  {
    const auto name = sourceEntityCategoryName(category);
    CHECK_FALSE(name.empty());
    names.insert(std::string{name});
  }
  CHECK(names.size() == SourceEntityCategories.size());
}

} // namespace tb::mdl

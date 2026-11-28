/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "mdl/SourceEntityCategory.h"

#include "kd/string_format.h"

#include <algorithm>
#include <array>
#include <string>
#include <string_view>
#include <utility>

namespace tb::mdl
{
namespace
{
using Category = SourceEntityCategory;

// Whole class names. These come first: they are the classes whose first word says
// little or something else (env_cubemap is lighting, env_soundscape is sound).
constexpr auto ExactNames = std::to_array<std::pair<std::string_view, Category>>({
  {"info_teleport_destination", Category::Player},
  {"info_coop_spawn", Category::Player},
  {"info_deathmatch_spawn", Category::Player},
  {"info_survivor_position", Category::Player},
  {"point_teleport", Category::Player},

  {"env_cubemap", Category::Lighting},
  {"env_sun", Category::Lighting},
  {"env_projectedtexture", Category::Lighting},
  {"env_lightglow", Category::Lighting},
  {"env_tonemap_controller", Category::Lighting},
  {"env_fog_controller", Category::Lighting},
  {"env_cascade_light", Category::Lighting},
  {"env_ambient_light", Category::Lighting},
  {"env_particlelight", Category::Lighting},
  {"env_dof_controller", Category::Lighting},
  {"env_detail_controller", Category::Lighting},
  {"shadow_control", Category::Lighting},
  {"sunlight_shadow_control", Category::Lighting},
  {"point_spotlight", Category::Lighting},
  {"beam_spotlight", Category::Lighting},
  {"sky_camera", Category::Lighting},
  {"skybox_swapper", Category::Lighting},
  {"color_correction", Category::Lighting},
  {"postprocess_controller", Category::Lighting},
  {"obb_volumefog", Category::Lighting},
  {"water_lod_control", Category::Lighting},
  {"info_lighting", Category::Lighting},
  {"info_lighting_relative", Category::Lighting},
  {"info_no_dynamic_shadow", Category::Lighting},

  {"simple_physics_prop", Category::Prop},
  {"physics_cannister", Category::Prop},

  {"info_target", Category::Logic},
  {"info_landmark", Category::Logic},
  {"info_null", Category::Logic},
  {"info_game_event_proxy", Category::Logic},
  {"point_template", Category::Logic},
  {"point_servercommand", Category::Logic},
  {"point_clientcommand", Category::Logic},
  {"point_proximity_sensor", Category::Logic},
  {"point_anglesensor", Category::Logic},
  {"point_angularvelocitysensor", Category::Logic},
  {"point_velocitysensor", Category::Logic},
  {"point_entity_finder", Category::Logic},
  {"point_bonusmaps_accessor", Category::Logic},
  {"point_gamestats_counter", Category::Logic},
  {"env_global", Category::Logic},
  {"env_entity_maker", Category::Logic},
  {"env_texturetoggle", Category::Logic},
  {"env_player_surface_trigger", Category::Logic},
  {"material_modify_control", Category::Logic},
  {"target_changegravity", Category::Logic},

  {"info_particle_system", Category::Effect},
  {"point_tesla", Category::Effect},
  {"point_hurt", Category::Effect},
  {"gibshooter", Category::Effect},
  {"spark_shower", Category::Effect},
  {"beam", Category::Effect},

  {"ambient_generic", Category::Sound},
  {"env_microphone", Category::Sound},
  {"env_speaker", Category::Sound},

  {"game_text", Category::Display},
  {"game_ui", Category::Display},
  {"env_message", Category::Display},
  {"env_hudhint", Category::Display},
  {"env_instructor_hint", Category::Display},
  {"info_target_instructor_hint", Category::Display},
  {"env_credits", Category::Display},
  {"env_screenoverlay", Category::Display},
  {"env_screeneffect", Category::Display},
  {"env_fade", Category::Display},
  {"env_zoom", Category::Display},
  {"point_viewcontrol", Category::Display},
  {"point_viewproxy", Category::Display},
  {"point_camera", Category::Display},
  {"point_devshot_camera", Category::Display},
  {"info_camera_link", Category::Display},
  {"point_message", Category::Display},
  {"point_worldtext", Category::Display},
  {"point_commentary_node", Category::Display},
  {"commentary_auto", Category::Display},
  {"panorama_screen", Category::Display},
  {"logic_playmovie", Category::Display},

  {"infodecal", Category::Decal},
  {"info_overlay", Category::Decal},
  {"info_overlay_transition", Category::Decal},
  {"info_projecteddecal", Category::Decal},

  {"info_constraint_anchor", Category::Physics},
  {"info_mass_center", Category::Physics},
  {"info_ladder_dismount", Category::Physics},
  {"func_useableladder", Category::Physics},
  {"func_ladderendpoint", Category::Physics},
  {"point_playermoveconstraint", Category::Physics},
  {"point_posecontroller", Category::Physics},
  {"point_enable_motion_fixup", Category::Physics},

  {"generic_actor", Category::Npc},
  {"info_hint", Category::Npc},
});

// Beginnings of class names, tried in this order after the whole names.
constexpr auto Prefixes = std::to_array<std::pair<std::string_view, Category>>({
  {"info_player", Category::Player},
  {"player_", Category::Player},

  {"light", Category::Lighting},

  {"prop_", Category::Prop},

  {"logic_", Category::Logic},
  {"math_", Category::Logic},
  {"filter_", Category::Logic},
  {"game_", Category::Logic},

  {"env_soundscape", Category::Sound},
  {"vgui_", Category::Display},

  {"env_", Category::Effect},

  {"weapon_", Category::Item},
  {"item_", Category::Item},
  {"ammo_", Category::Item},
  {"momentum_pickup", Category::Item},
  {"momentum_powerup", Category::Item},
  {"momentum_weapon", Category::Item},
  {"momentum_generic", Category::Item},

  {"path_", Category::Physics},
  {"phys_", Category::Physics},
  {"move_", Category::Physics},
  {"keyframe_", Category::Physics},

  {"npc_", Category::Npc},
  {"ai_", Category::Npc},
  {"monster_", Category::Npc},
  {"scripted_", Category::Npc},
  {"aiscripted_", Category::Npc},
  {"cycler", Category::Npc},
  {"info_node", Category::Npc},
  {"tanktrain_", Category::Npc},
});

} // namespace

SourceEntityCategory sourceEntityCategory(const std::string_view classname)
{
  const auto name = kdl::str_to_lower(classname);
  const auto exact = std::ranges::find(
    ExactNames, std::string_view{name}, [](const auto& entry) { return entry.first; });
  if (exact != ExactNames.end())
  {
    return exact->second;
  }
  for (const auto& [prefix, category] : Prefixes)
  {
    if (name.starts_with(prefix))
    {
      return category;
    }
  }
  return SourceEntityCategory::Other;
}

std::string_view sourceEntityCategoryName(const SourceEntityCategory category)
{
  switch (category)
  {
  case SourceEntityCategory::Player:
    return "Player spawns and teleports";
  case SourceEntityCategory::Lighting:
    return "Lights, sky and atmosphere";
  case SourceEntityCategory::Prop:
    return "Props";
  case SourceEntityCategory::Logic:
    return "Logic and targets";
  case SourceEntityCategory::Effect:
    return "Effects";
  case SourceEntityCategory::Sound:
    return "Sound";
  case SourceEntityCategory::Display:
    return "Screen, text and cameras";
  case SourceEntityCategory::Item:
    return "Items and weapons";
  case SourceEntityCategory::Decal:
    return "Decals and overlays";
  case SourceEntityCategory::Physics:
    return "Paths and physics";
  case SourceEntityCategory::Npc:
    return "NPCs and AI";
  case SourceEntityCategory::Other:
    return "Other";
  }
  return "Other";
}

} // namespace tb::mdl

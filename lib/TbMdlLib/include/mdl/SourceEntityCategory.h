/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include <array>
#include <cstdint>
#include <string_view>

namespace tb::mdl
{

// What a Source point entity is for, judged from its class name. An entity browser
// groups by this instead of by the name's first word, which splits what belongs
// together (info_player_start and player_speedmod) and joins what does not (the 65
// env_ classes are lights, sounds, screen effects and logic). The order is the order
// of the groups: what a mapper places most comes first.
enum class SourceEntityCategory : uint8_t
{
  Player,   // spawn points, teleport destinations, player modifiers
  Lighting, // lights, sky, fog, colour correction and other atmosphere
  Prop,     // prop_ models
  Logic,    // logic_, math_, filters, targets, templates and commands
  Effect,   // particles, sprites, explosions and the other env_ effects
  Sound,    // ambient_generic, soundscapes, microphones
  Display,  // screen overlays, messages, world text, cameras and monitors
  Item,     // weapons, ammunition and pickups
  Decal,    // decals and overlays
  Physics,  // paths, constraints, ladders and other movement helpers
  Npc,      // characters, their navigation and scripting
  Other,
};

inline constexpr auto SourceEntityCategories = std::array{
  SourceEntityCategory::Player,
  SourceEntityCategory::Lighting,
  SourceEntityCategory::Prop,
  SourceEntityCategory::Logic,
  SourceEntityCategory::Effect,
  SourceEntityCategory::Sound,
  SourceEntityCategory::Display,
  SourceEntityCategory::Item,
  SourceEntityCategory::Decal,
  SourceEntityCategory::Physics,
  SourceEntityCategory::Npc,
  SourceEntityCategory::Other,
};

// Case does not matter. An unknown class name is Other.
SourceEntityCategory sourceEntityCategory(std::string_view classname);

// English heading of the category's group.
std::string_view sourceEntityCategoryName(SourceEntityCategory category);

} // namespace tb::mdl

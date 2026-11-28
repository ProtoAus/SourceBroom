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

// What a mounted Source material is for, judged from its top-level folder alone so a
// catalogue of tens of thousands of materials is classified without opening any VMT.
// Like Hammer's material exclusion directories, this only decides what a material
// picker offers; every material stays in the catalogue and renders when a map uses it.
enum class SourceMaterialCategory : uint8_t
{
  World,     // anything a mapper normally puts on a brush face, including tools/ and dev/
  Model,     // models/: prop, weapon and character skins
  Decal,     // decals/ and overlays/
  Effect,    // effects/, particles, sprites, detail sprites and rope materials
  Interface, // vgui/, hud/, console/, item icons, overviews and other screen art
  Skybox,    // skybox/ faces
  Internal,  // debug/, engine/, editor/, shader tests and compiler-generated maps/
};

inline constexpr auto SourceMaterialCategories = std::array{
  SourceMaterialCategory::World,
  SourceMaterialCategory::Model,
  SourceMaterialCategory::Decal,
  SourceMaterialCategory::Effect,
  SourceMaterialCategory::Interface,
  SourceMaterialCategory::Skybox,
  SourceMaterialCategory::Internal,
};

// Bit set of categories; bit N is SourceMaterialCategory N.
using SourceMaterialCategoryMask = uint32_t;

constexpr SourceMaterialCategoryMask sourceMaterialCategoryBit(
  const SourceMaterialCategory category)
{
  return SourceMaterialCategoryMask{1} << static_cast<unsigned>(category);
}

// Everything except world materials: what a brush-face picker hides unless asked.
inline constexpr SourceMaterialCategoryMask NonWorldSourceMaterialCategories =
  sourceMaterialCategoryBit(SourceMaterialCategory::Model)
  | sourceMaterialCategoryBit(SourceMaterialCategory::Decal)
  | sourceMaterialCategoryBit(SourceMaterialCategory::Effect)
  | sourceMaterialCategoryBit(SourceMaterialCategory::Interface)
  | sourceMaterialCategoryBit(SourceMaterialCategory::Skybox)
  | sourceMaterialCategoryBit(SourceMaterialCategory::Internal);

// Category of a material name relative to materials/, e.g. "models/props/crate01".
// Case and slash direction do not matter. A name without a folder is a world material.
SourceMaterialCategory sourceMaterialCategory(std::string_view materialName);

// Category of a material folder such as "models" or "models/props"; "" is World.
SourceMaterialCategory sourceMaterialFolderCategory(std::string_view folder);

} // namespace tb::mdl

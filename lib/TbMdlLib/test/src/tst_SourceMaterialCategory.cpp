/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "mdl/SourceMaterialCategory.h"

#include <catch2/catch_test_macros.hpp>

namespace tb::mdl
{

TEST_CASE("sourceMaterialCategory")
{
  using enum SourceMaterialCategory;

  SECTION("brush materials, tool textures and unknown folders are world materials")
  {
    CHECK(sourceMaterialCategory("concrete/concretefloor001a") == World);
    CHECK(sourceMaterialCategory("tools/toolsnodraw") == World);
    CHECK(sourceMaterialCategory("dev/dev_measuregeneric01b") == World);
    CHECK(sourceMaterialCategory("de_dust/sitebwall14a") == World);
    CHECK(sourceMaterialCategory("my_custom_pack/wall") == World);
  }

  SECTION("only the top-level folder decides")
  {
    CHECK(sourceMaterialCategory("models/props_c17/oildrum001") == Model);
    CHECK(sourceMaterialCategory("metal/models/plate") == World);
    CHECK(sourceMaterialCategory("props/models") == World);
    // A material file directly in materials/ has no folder, whatever its name.
    CHECK(sourceMaterialCategory("models") == World);
    CHECK(sourceMaterialCategory("skybox") == World);
    CHECK(sourceMaterialCategory("") == World);
    // A longer folder name that merely starts like a known one is not that folder.
    CHECK(sourceMaterialCategory("models_custom/wall") == World);
    CHECK(sourceMaterialCategory("decalsheet/wall") == World);
  }

  SECTION("each category")
  {
    CHECK(sourceMaterialCategory("decals/blood1") == Decal);
    CHECK(sourceMaterialCategory("overlays/road_stripe") == Decal);
    CHECK(sourceMaterialCategory("effects/combine_binocoverlay") == Effect);
    CHECK(sourceMaterialCategory("particle/smokesprites_0001") == Effect);
    CHECK(sourceMaterialCategory("sprites/glow01") == Effect);
    CHECK(sourceMaterialCategory("cable/cable") == Effect);
    CHECK(sourceMaterialCategory("vgui/logos/spray") == Interface);
    CHECK(sourceMaterialCategory("hud/800corner1") == Interface);
    CHECK(sourceMaterialCategory("backpack/weapons/c_models/c_bat") == Interface);
    CHECK(sourceMaterialCategory("skybox/sky_day01_01bk") == Skybox);
    CHECK(sourceMaterialCategory("debug/debugwireframe") == Internal);
    CHECK(sourceMaterialCategory("editor/light") == Internal);
    CHECK(sourceMaterialCategory("maps/de_dust2/concrete/wall_10_20_30") == Internal);
  }

  SECTION("case, slash direction and leading slashes do not matter")
  {
    CHECK(sourceMaterialCategory("MODELS/Props/Crate") == Model);
    CHECK(sourceMaterialCategory("Models\\props\\crate") == Model);
    CHECK(sourceMaterialCategory("/models/props/crate") == Model);
    CHECK(sourceMaterialCategory("VGUI/hud/icon") == Interface);
  }
}

TEST_CASE("sourceMaterialFolderCategory")
{
  using enum SourceMaterialCategory;

  CHECK(sourceMaterialFolderCategory("") == World);
  CHECK(sourceMaterialFolderCategory("concrete") == World);
  CHECK(sourceMaterialFolderCategory("models") == Model);
  CHECK(sourceMaterialFolderCategory("models/") == Model);
  CHECK(sourceMaterialFolderCategory("Models/props_c17") == Model);
  CHECK(sourceMaterialFolderCategory("decals/concrete") == Decal);
  CHECK(sourceMaterialFolderCategory("metal/models") == World);
}

TEST_CASE("Source material category masks")
{
  CHECK(
    (NonWorldSourceMaterialCategories
     & sourceMaterialCategoryBit(SourceMaterialCategory::World))
    == 0u);
  for (const auto category : SourceMaterialCategories)
  {
    if (category != SourceMaterialCategory::World)
    {
      CHECK(
        (NonWorldSourceMaterialCategories & sourceMaterialCategoryBit(category)) != 0u);
    }
  }
}

} // namespace tb::mdl

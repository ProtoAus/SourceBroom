/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "mdl/SourceMaterialCategory.h"

#include <algorithm>
#include <array>
#include <string_view>
#include <utility>

namespace tb::mdl
{
namespace
{

// Top-level folders of the Valve games' material trees that never hold brush-face
// materials. Measured on a Momentum install mounting HL2, TF2, CS:S, CS:GO and
// Portal 2: of 55,422 materials, 26,967 are under models/ and 8,848 under backpack/.
constexpr auto TopLevelFolders =
  std::to_array<std::pair<std::string_view, SourceMaterialCategory>>({
    {"models", SourceMaterialCategory::Model},

    {"decals", SourceMaterialCategory::Decal},
    {"overlays", SourceMaterialCategory::Decal},

    {"effects", SourceMaterialCategory::Effect},
    {"particle", SourceMaterialCategory::Effect},
    {"particles", SourceMaterialCategory::Effect},
    {"sprites", SourceMaterialCategory::Effect},
    {"detail", SourceMaterialCategory::Effect},
    {"cable", SourceMaterialCategory::Effect},
    {"fx", SourceMaterialCategory::Effect},
    {"paintblobs", SourceMaterialCategory::Effect},

    {"vgui", SourceMaterialCategory::Interface},
    {"hud", SourceMaterialCategory::Interface},
    {"console", SourceMaterialCategory::Interface},
    {"backpack", SourceMaterialCategory::Interface},
    {"overviews", SourceMaterialCategory::Interface},
    {"voice", SourceMaterialCategory::Interface},
    {"logo", SourceMaterialCategory::Interface},
    {"panorama", SourceMaterialCategory::Interface},
    {"scaleform", SourceMaterialCategory::Interface},
    {"lobby_mapveto", SourceMaterialCategory::Interface},
    {"sticker_preview", SourceMaterialCategory::Interface},
    {"sixense_controller_manager", SourceMaterialCategory::Interface},

    {"skybox", SourceMaterialCategory::Skybox},

    {"debug", SourceMaterialCategory::Internal},
    {"engine", SourceMaterialCategory::Internal},
    {"editor", SourceMaterialCategory::Internal},
    {"hlmv", SourceMaterialCategory::Internal},
    {"vr", SourceMaterialCategory::Internal},
    {"scripted", SourceMaterialCategory::Internal},
    {"shadertest", SourceMaterialCategory::Internal},
    {"perftest", SourceMaterialCategory::Internal},
    {"matsys_regressiontest", SourceMaterialCategory::Internal},
    {"rendering_regression_test", SourceMaterialCategory::Internal},
    {"cubemaps", SourceMaterialCategory::Internal},
    {"cubemaptest", SourceMaterialCategory::Internal},
    {"heatmap", SourceMaterialCategory::Internal},
    // VBSP writes cubemap-patched copies of a map's materials here.
    {"maps", SourceMaterialCategory::Internal},
  });

bool isSlash(const char c)
{
  return c == '/' || c == '\\';
}

char asciiLower(const char c)
{
  return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}

SourceMaterialCategory topLevelFolderCategory(const std::string_view folder)
{
  for (const auto& [name, category] : TopLevelFolders)
  {
    if (std::ranges::equal(folder, name, {}, asciiLower))
    {
      return category;
    }
  }
  return SourceMaterialCategory::World;
}

std::string_view withoutLeadingSlashes(std::string_view path)
{
  while (!path.empty() && isSlash(path.front()))
  {
    path.remove_prefix(1);
  }
  return path;
}

} // namespace

SourceMaterialCategory sourceMaterialCategory(const std::string_view materialName)
{
  const auto name = withoutLeadingSlashes(materialName);
  const auto slash = std::ranges::find_if(name, isSlash);
  // A file directly in materials/ has no folder to judge it by.
  return slash == name.end()
           ? SourceMaterialCategory::World
           : topLevelFolderCategory(name.substr(0, size_t(slash - name.begin())));
}

SourceMaterialCategory sourceMaterialFolderCategory(const std::string_view folder)
{
  const auto name = withoutLeadingSlashes(folder);
  const auto slash = std::ranges::find_if(name, isSlash);
  return topLevelFolderCategory(name.substr(0, size_t(slash - name.begin())));
}

} // namespace tb::mdl

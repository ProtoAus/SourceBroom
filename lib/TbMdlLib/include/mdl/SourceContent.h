/*
 Copyright (C) 2026 SourceBroom contributors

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
#include "base/Result.h"
#include "img/ImageAlphaDomain.h"

#include <array>
#include <filesystem>
#include <optional>
#include <span>
#include <stop_token>
#include <string_view>
#include <vector>

namespace tb::fs
{
class FileSystem;
}

namespace tb::mdl
{
// Editor/content profiles, not a certification of their compiler/runtime branches.
struct SourceGameProfile
{
  std::string_view configDirectory;
  std::string_view name;
  std::string_view directory;
  std::string_view fgd;
  std::string_view steamAppId;
};
std::span<const SourceGameProfile> sourceGameProfiles();
const SourceGameProfile* sourceGameProfile(std::string_view name);
const SourceGameProfile* sourceGameProfileForDirectory(
  const std::filesystem::path& directory);
// Resolve installed definitions without copying SDK assets. Generic Source keeps
// the bundled generic FGD; explicit map definition overrides remain authoritative.
std::optional<std::filesystem::path> sourceGameDefinitionFile(
  std::string_view profileName,
  const std::filesystem::path& gameDirectory,
  const std::vector<std::filesystem::path>& steamRoots = {});

// Results are in Source search order (first entry has highest priority). Mounts whose
// Steam app ID is listed as disabled contribute nothing, not even their placeholder.
Result<std::vector<std::filesystem::path>> sourceSearchPaths(
  std::string_view gameInfo,
  const std::filesystem::path& gameDirectory,
  const std::vector<std::filesystem::path>& steamRoots = {},
  const std::vector<std::string>& disabledMounts = {});
// Another game that a gameinfo.txt "mount" block brings in by Steam app ID, the way
// Momentum Mod adds Team Fortress 2, Counter-Strike and Portal 2 content.
struct SourceMount
{
  std::string appId;
  // Steam's name for an installed app; otherwise the best name known for the ID.
  std::string name;
  bool installed = false;

  friend bool operator==(const SourceMount&, const SourceMount&) = default;
};
// In gameinfo order. Empty for the usual gameinfo.txt without a mount block.
Result<std::vector<SourceMount>> sourceMounts(
  std::string_view gameInfo, const std::vector<std::filesystem::path>& steamRoots = {});
enum class SourceMaterialMode
{
  Strict,
  // Resolve the base image/basic alpha policy, not full shaders or surface effects.
  BaseTexturePreview,
  // Explicit brush terrain layers and standard masks, not full Source shader parity.
  TerrainBlendPreview,
  // Last-resort editor image preview: ignore unsupported shader effects/proxies.
  // Never executes material code and does not claim Source shader parity.
  EditorPreview
};
struct SourceMaterialInfo
{
  // Empty only in EditorPreview for generic shaders without an image: a solid colour.
  std::filesystem::path baseTexture;
  img::ImageAlphaDomain alphaDomain;
  bool noCull = false;
  float alphaTestReference = 0.5f;
  std::optional<std::filesystem::path> secondaryBaseTexture = std::nullopt;
  float opacity = 1.0f; // Explicit translucent preview, not terrain blend weight.
  std::optional<std::filesystem::path> blendModulateTexture = std::nullopt;
  std::array<float, 3> colorModulation{1.0f, 1.0f, 1.0f};
  // Sprite shader anchor in texture coordinates (EditorPreview only); centred if unset.
  std::optional<std::array<float, 2>> spriteOrigin = std::nullopt;
  bool additive = false;      // EditorPreview hint; not a strict shader admission.
  float decalScale = 1.0f;    // $decalscale (EditorPreview only)
  bool decalModulate = false; // DecalModulate shader (EditorPreview only)
};
Result<SourceMaterialInfo> sourceMaterial(
  std::string_view vmt, SourceMaterialMode mode = SourceMaterialMode::Strict);
// Resolve bounded scalar Patch chains using the mounted filesystem, on demand.
Result<SourceMaterialInfo> loadSourceMaterial(
  const std::filesystem::path& path,
  const fs::FileSystem& fs,
  SourceMaterialMode mode = SourceMaterialMode::Strict);
Result<std::filesystem::path> sourceBaseTexture(
  std::string_view vmt, SourceMaterialMode mode = SourceMaterialMode::Strict);
// Explicit roots are manual overrides; otherwise inspect standard platform locations.
Result<std::vector<std::filesystem::path>> sourceSteamLibraries(
  const std::vector<std::filesystem::path>& steamRoots = {});
// Enumerate manifest-backed installs with immediate child gameinfo.txt directories.
Result<std::vector<std::filesystem::path>> sourceInstalledGames(
  const std::vector<std::filesystem::path>& steamRoots = {},
  std::stop_token stopToken = {});
} // namespace tb::mdl

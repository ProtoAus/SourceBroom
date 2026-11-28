/* Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "base/Result.h"
#include "fs/Reader.h"
#include "mdl/EntityModel.h"

#include <cstddef>
#include <filesystem>
#include <optional>
namespace tb
{
class Logger;
namespace fs
{
class FileSystem;
}
namespace mdl
{
bool canLoadSourceModel(const std::filesystem::path& path, fs::Reader reader);
inline constexpr size_t SourceModelTextureBudget = 128u * 1024u * 1024u;
// Resolves only this model's sidecars and referenced skins. Owns the completed data.
// The aggregate retained-mip budget reserves 4 KiB for a shared magenta fallback.
// Over-budget/unsupported materials warn and use that fallback; budgets below
// 4 KiB refuse the model. Other material callers keep the decoder's default cap.
Result<EntityModelData> loadSourceModel(
  const std::filesystem::path& path,
  const fs::FileSystem& fs,
  Logger& logger,
  size_t decodedTextureBudget = SourceModelTextureBudget);

// Hammer editor sprites: FGD iconsprite("editor/x.vmt") and sprite("editor/x") name a
// Sprite material relative to materials/, with or without the extension. Returns the
// mounted material path, or nothing if the path is not such a sprite.
std::optional<std::filesystem::path> findSourceSpriteMaterial(
  const std::filesystem::path& path, const fs::FileSystem& fs);
// A camera-facing quad at Hammer's quarter scale (64 px = 16 units), anchored by the
// material's $spriteorigin. Animated sprites show their first frame.
Result<EntityModelData> loadSourceSpriteModel(
  const std::filesystem::path& materialPath, const fs::FileSystem& fs);
} // namespace mdl
} // namespace tb

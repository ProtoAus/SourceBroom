/* Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later */
#include "mdl/LoadSourceModel.h"

#include "base/Logger.h"
#include "fs/FileSystem.h"
#include "fs/PathInfo.h"
#include "gl/IndexRangeMap.h"
#include "gl/Material.h"
#include "gl/PrimType.h"
#include "gl/TextureBuffer.h"
#include "gl/TextureResource.h"
#include "mdl/LoadVtfTexture.h"
#include "mdl/SourceContent.h"
#include "mdl/SourceModelReader.h"

#include "kd/path_utils.h"
#include "kd/string_compare.h"
#include "kd/vector_utils.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <stdexcept>

namespace tb::mdl
{
namespace
{
std::string readFile(
  const fs::FileSystem& fs, const std::filesystem::path& path, size_t limit)
{
  auto result = fs.openFile(path);
  if (result.is_error())
  {
    throw std::runtime_error("Source model: cannot open " + path.generic_string());
  }
  const auto file = std::move(result) | kdl::value();
  auto reader = file->reader();
  if (reader.size() > limit)
  {
    throw std::runtime_error("Source model: file size limit exceeded");
  }
  auto bytes = std::string(reader.size(), '\0');
  reader.read(bytes.data(), bytes.size());
  return bytes;
}
// Entity-model materials currently require ready pixels at upload (unlike the brush
// catalog). Decode only this prop's referenced textures, with an aggregate budget.
struct Materials
{
  const fs::FileSystem& fs;
  Logger& logger;
  // Reserve one shared 32x32 RGBA fallback, even if every material decodes.
  static constexpr size_t FallbackBytes = 32u * 32u * 4u;
  size_t remaining;
  std::shared_ptr<gl::TextureResource> fallback;
  struct Skin
  {
    std::shared_ptr<gl::TextureResource> texture;
    bool additive = false;
  };
  // A material can be shared by the floor and the solid figure. Their texture
  // alpha policies differ, so never reuse the floor's pixels for the figure.
  std::map<std::pair<std::string, bool>, Skin> cache;

  gl::Material load(
    const std::string& name,
    const std::vector<std::string>& directories,
    const bool teleportFloor)
  {
    auto path = std::filesystem::path{};
    for (const auto& directory : name.empty() ? std::vector<std::string>{} : directories)
    {
      auto candidate = std::filesystem::path{"materials"} / directory / name;
      candidate.replace_extension(".vmt");
      if (fs.pathInfo(candidate) == fs::PathInfo::File)
      {
        path = std::move(candidate);
        break;
      }
    }
    const auto key = path.empty() ? name : path.generic_string();
    const auto makeMaterial = [&](const Skin& skin) {
      auto material = gl::Material{key, skin.texture};
      material.setRelativePath(path);
      if (skin.additive)
      {
        material.setBlendFunc(GL_SRC_ALPHA, GL_ONE);
      }
      return material;
    };
    const auto cacheKey = std::pair{key, teleportFloor};
    if (const auto it = cache.find(cacheKey); it != cache.end())
    {
      return makeMaterial(it->second);
    }
    if (cache.size() >= 256)
    {
      throw std::runtime_error("Source model: referenced material limit exceeded");
    }
    auto skin = [&]() -> Skin {
      try
      {
        if (path.empty())
        {
          throw std::runtime_error(
            name.empty() ? "unusable material name" : "material not found: " + name);
        }
        auto base = loadSourceMaterial(path, fs, SourceMaterialMode::BaseTexturePreview);
        if (base.is_error())
        {
          // Like the material browser, show the base image of shaders and effects
          // this preview does not implement (phong, rim lights, teeth...) rather
          // than the fallback tile.
          base = loadSourceMaterial(path, fs, SourceMaterialMode::EditorPreview);
        }
        if (base.is_error())
        {
          throw std::runtime_error(
            "unsupported or invalid VMT: " + key + " ("
            + std::get<Error>(base.error()).msg + ")");
        }
        const auto info = std::move(base) | kdl::value();
        if (info.baseTexture.empty())
        {
          // Untextured generic material: white modulated by $color.
          auto pixels = makeSourceSolidColorTexture(info.colorModulation);
          for (const auto& buffer : pixels.buffersIfLoaded())
          {
            remaining -= std::min(remaining, buffer.size());
          }
          return {gl::createTextureResource(std::move(pixels))};
        }
        const auto bytes = readFile(fs, info.baseTexture, SourceModelMaxFileSize);
        auto reader = fs::Reader::from(bytes.data(), bytes.data() + bytes.size());
        auto decoded = loadVtfTexture(reader, remaining, true);
        if (decoded.is_error())
        {
          throw std::runtime_error(
            "unsupported or invalid VTF: " + key + " ("
            + std::get<Error>(decoded.error()).msg + ")");
        }
        auto pixels = std::move(decoded) | kdl::value();
        // Both hologram materials declare $additive. Only the horizontal ring
        // should let the map show through in the editor, not the player.
        const auto additive = teleportFloor && info.additive;
        pixels.setAlphaDomain(
          additive ? img::ImageAlphaDomain::Graduated : info.alphaDomain);
        pixels.setEmbeddedDefaults(
          gl::SourceEmbeddedDefaults{info.noCull, info.alphaTestReference, info.opacity});
        for (const auto& buffer : pixels.buffersIfLoaded())
        {
          remaining -= buffer.size();
        }
        return {gl::createTextureResource(std::move(pixels)), additive};
      }
      catch (const std::exception& e)
      {
        logger.warn() << "Source prop material fallback: " << e.what();
        if (!fallback)
        {
          auto pixels = gl::TextureBuffer{FallbackBytes};
          for (size_t i = 0; i < pixels.size(); i += 4)
          {
            pixels.data()[i] = 255;
            pixels.data()[i + 1] = 0;
            pixels.data()[i + 2] = 255;
            pixels.data()[i + 3] = 255;
          }
          fallback = gl::createTextureResource(
            gl::Texture{
              32, 32, RgbaF{}, GL_RGBA, gl::NoEmbeddedDefaults{}, std::move(pixels)});
        }
        return {fallback};
      }
    }();
    cache.emplace(cacheKey, skin);
    return makeMaterial(skin);
  }
};
} // namespace

bool canLoadSourceModel(const std::filesystem::path& path, fs::Reader reader)
{
  return kdl::path_to_lower(path.extension()) == ".mdl" && reader.size() >= 4
         && reader.readUnsignedInt<uint32_t>() == 0x54534449
         // IDST v10 belongs to GoldSrc and is supported by Assimp. Unknown
         // Source versions remain ours so unsupported features cannot fall through.
         && (reader.size() < 8 || reader.readUnsignedInt<uint32_t>() != 10);
}

Result<EntityModelData> loadSourceModel(
  const std::filesystem::path& path,
  const fs::FileSystem& fs,
  Logger& logger,
  const size_t decodedTextureBudget)
{
  try
  {
    auto vvdPath = path;
    vvdPath.replace_extension(".vvd");
    auto vtxPath = path;
    vtxPath.replace_extension(".dx90.vtx");
    const auto mdl = readFile(fs, path, SourceModelMaxFileSize);
    if (classifySourceModelGeometry(mdl) == SourceModelGeometryKind::Empty)
    {
      // Animation libraries have no drawable body variants and no VTX/VVD.
      // They are valid metadata, not failed visible entity models.
      auto data = EntityModelData{PitchType::Normal, Orientation::Oriented};
      data.addFrame("empty", vm::bbox3f{0.0f});
      // Match the existing valid blank-body representation: a successful empty
      // renderer, not nullptr (which the manager reports as a renderer failure).
      data.setBodyParts({EntityModelBodyPart{1, {{}}, "empty", {"empty"}}}, {});
      return data;
    }
    const auto geometry = readSourceModel(
      mdl,
      readFile(fs, vvdPath, SourceModelMaxFileSize),
      readFile(fs, vtxPath, SourceModelMaxFileSize));
    auto data = EntityModelData{PitchType::Normal, Orientation::Oriented};
    data.addFrame("static", vm::bbox3f{0.0f});
    auto bodyParts = std::vector<EntityModelBodyPart>{};
    for (const auto& part : geometry.bodyParts)
    {
      auto models = std::vector<std::vector<size_t>>{};
      for (const auto& model : part.models)
      {
        auto surfaces = std::vector<size_t>{};
        for (size_t i = 0; i < model.meshCount; ++i)
        {
          surfaces.push_back(model.firstMesh + i);
        }
        models.push_back(std::move(surfaces));
      }
      auto names = std::vector<std::string>{};
      for (const auto& model : part.models)
      {
        names.push_back(model.name);
      }
      bodyParts.push_back({part.base, std::move(models), part.name, std::move(names)});
    }
    auto surfaceFrames = std::vector<std::unique_ptr<EntityModelFrame>>{};
    if (decodedTextureBudget < Materials::FallbackBytes)
    {
      throw std::runtime_error("Source model: texture budget cannot hold fallback");
    }
    auto materials =
      Materials{fs, logger, decodedTextureBudget - Materials::FallbackBytes, {}, {}};
    const auto teleport =
      kdl::ci::str_is_equal(path.filename().string(), "info_teleport_destination.mdl");
    for (size_t i = 0; i < geometry.meshes.size(); ++i)
    {
      const auto& mesh = geometry.meshes[i];
      auto& surface = data.addSurface("mesh" + std::to_string(i), 1);
      // Classify the entire mesh in local coordinates rather than relying on
      // skin order or the names of installed editor materials.
      const auto teleportFloor =
        teleport && std::ranges::all_of(mesh.indices, [&](const auto index) {
          return std::abs(geometry.vertices[index].position[2]) < 0.001f;
        });
      auto skins = std::vector<gl::Material>{};
      for (const auto& name : mesh.materials)
      {
        skins.push_back(
          materials.load(name, geometry.materialDirectories, teleportFloor));
      }
      surface.setSkins(std::move(skins));
      auto vertices = std::vector<EntityModelVertex>{};
      vertices.reserve(mesh.indices.size());
      for (const auto index : mesh.indices)
      {
        const auto& v = geometry.vertices[index];
        vertices.emplace_back(
          vm::vec3f{v.position[0], v.position[1], v.position[2]},
          vm::vec2f{v.uv[0], v.uv[1]});
      }
      auto bounds = vm::bbox3f{vm::vec3f{
        geometry.vertices[mesh.indices.front()].position[0],
        geometry.vertices[mesh.indices.front()].position[1],
        geometry.vertices[mesh.indices.front()].position[2]}};
      for (const auto index : mesh.indices)
      {
        const auto& p = geometry.vertices[index].position;
        bounds = vm::merge(bounds, vm::vec3f{p[0], p[1], p[2]});
      }
      auto frame = std::make_unique<EntityModelFrame>(0, "static", bounds);
      surface.addMesh(
        *frame,
        std::move(vertices),
        gl::IndexRangeMap{gl::PrimType::Triangles, 0, mesh.indices.size()});
      surfaceFrames.push_back(std::move(frame));
    }
    data.setBodyParts(std::move(bodyParts), std::move(surfaceFrames));
    return data;
  }
  catch (const std::exception& e)
  {
    return Error{e.what()};
  }
}

std::optional<std::filesystem::path> findSourceSpriteMaterial(
  const std::filesystem::path& path, const fs::FileSystem& fs)
{
  const auto extension = kdl::path_to_lower(path.extension());
  // "sprites/glow01.spr" is the GoldSrc spelling that FGD defaults and many maps still
  // carry; the engine loads the material of that name.
  const auto legacySprite = extension == ".spr";
  if (path.empty() || (!extension.empty() && extension != ".vmt" && !legacySprite))
  {
    return std::nullopt;
  }
  auto candidate =
    kdl::ci::str_is_equal(kdl::path_front(path).generic_string(), "materials")
      ? path
      : std::filesystem::path{"materials"} / path;
  if (extension.empty())
  {
    candidate += ".vmt";
  }
  else if (legacySprite)
  {
    candidate.replace_extension(".vmt");
  }
  return fs.pathInfo(candidate) == fs::PathInfo::File ? std::optional{candidate}
                                                       : std::nullopt;
}

Result<EntityModelData> loadSourceSpriteModel(
  const std::filesystem::path& materialPath, const fs::FileSystem& fs)
{
  constexpr auto SpriteTextureBudget = size_t{16} * 1024 * 1024;
  constexpr auto UnitsPerPixel = 0.25f;
  try
  {
    return loadSourceMaterial(materialPath, fs, SourceMaterialMode::EditorPreview)
           | kdl::and_then([&](auto info) -> Result<EntityModelData> {
               if (info.baseTexture.empty())
               {
                 return Error{"Source sprite material has no image"};
               }
               const auto bytes = readFile(fs, info.baseTexture, SourceModelMaxFileSize);
               auto reader = fs::Reader::from(bytes.data(), bytes.data() + bytes.size());
               return loadVtfTexture(reader, SpriteTextureBudget, true)
                      | kdl::transform([&](auto texture) {
                          // Sprites blend by their texture's own alpha and face the
                          // camera, so keep the VTF alpha domain and never cull.
                          texture.setEmbeddedDefaults(gl::SourceEmbeddedDefaults{
                            true, info.alphaTestReference, info.opacity});
                          const auto w = float(texture.width()) * UnitsPerPixel;
                          const auto h = float(texture.height()) * UnitsPerPixel;
                          const auto origin =
                            info.spriteOrigin.value_or(std::array{0.5f, 0.5f});
                          // Texture v grows downward, view-plane y grows upward.
                          const auto x1 = -origin[0] * w, x2 = x1 + w;
                          const auto y2 = origin[1] * h, y1 = y2 - h;

                          auto data =
                            EntityModelData{PitchType::Normal, Orientation::ViewPlaneParallel};
                          auto& surface =
                            data.addSurface(materialPath.filename().string(), 1);
                          auto material = gl::Material{
                            materialPath.generic_string(),
                            gl::createTextureResource(std::move(texture))};
                          material.setRelativePath(materialPath);
                          surface.setSkins(kdl::vec_from(std::move(material)));

                          const auto extent = std::max(std::abs(x1), std::abs(x2));
                          auto& frame = data.addFrame(
                            "frame",
                            vm::bbox3f{
                              vm::vec3f{-extent, -extent, y1},
                              vm::vec3f{extent, extent, y2}});
                          auto vertices = std::vector<EntityModelVertex>{
                            EntityModelVertex{{x1, y1, 0}, {0, 1}},
                            EntityModelVertex{{x1, y2, 0}, {0, 0}},
                            EntityModelVertex{{x2, y2, 0}, {1, 0}},
                            EntityModelVertex{{x2, y2, 0}, {1, 0}},
                            EntityModelVertex{{x2, y1, 0}, {1, 1}},
                            EntityModelVertex{{x1, y1, 0}, {0, 1}},
                          };
                          surface.addMesh(
                            frame,
                            std::move(vertices),
                            gl::IndexRangeMap{gl::PrimType::Triangles, 0, 6});
                          return data;
                        });
             });
  }
  catch (const std::exception& e)
  {
    return Error{e.what()};
  }
}
} // namespace tb::mdl

/*
 Copyright (C) 2024 Kristian Duske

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

#include "gl/Texture.h"

#include "gl/GlInterface.h"

#include "kd/contracts.h"
#include "kd/overload.h"
#include "kd/reflection_impl.h"
#include "kd/vector_utils.h"

#include "vm/vec_io.h" // IWYU pragma: keep

#include <algorithm>
#include <stdexcept>

namespace tb::gl
{

namespace
{

auto makeTextureLoadedState(
  const size_t width,
  const size_t height,
  const GLenum format,
  std::vector<TextureBuffer> buffers)
{
  const auto compressed = isCompressedFormat(format);
  [[maybe_unused]] const auto bytesPerPixel =
    compressed ? 0U : bytesPerPixelForFormat(format);
  [[maybe_unused]] const auto blockSize = compressed ? blockSizeForFormat(format) : 0U;

  for (size_t level = 0; level < buffers.size(); ++level)
  {
    [[maybe_unused]] const auto mipSize = sizeAtMipLevel(width, height, level);
    [[maybe_unused]] const auto numBytes =
      compressed ? (blockSize * std::max(size_t(1), mipSize.x() / 4)
                    * std::max(size_t(1), mipSize.y() / 4))
                 : (bytesPerPixel * mipSize.x() * mipSize.y());
    contract_assert(buffers[level].size() >= numBytes);
  }

  return TextureLoadedState{std::move(buffers)};
}

auto textureUploadBytes(
  const GLenum format,
  const bool disableMipMaps,
  const std::vector<TextureBuffer>& buffers,
  const size_t width,
  const size_t height)
{
  auto transfer = size_t{0};
  auto resident = size_t{0};
  const auto levels =
    disableMipMaps ? std::min(size_t{1}, buffers.size()) : buffers.size();
  for (auto level = size_t{0}; level < levels; ++level)
  {
    const auto dimensions = sizeAtMipLevel(width, height, level);
    const auto pixels = dimensions.x() * dimensions.y();
    const auto compressed = isCompressedFormat(format);
    transfer +=
      compressed ? buffers[level].size() : pixels * bytesPerPixelForFormat(format);
    // Uncompressed uploadTexture requests GL_RGBA storage, even for RGB sources.
    resident += compressed ? buffers[level].size() : pixels * 4;
  }
  return std::pair{transfer, resident};
}

auto uploadTexture(
  Gl& gl,
  const GLenum format,
  const bool disableMipMaps,
  const std::vector<TextureBuffer>& buffers,
  const size_t width,
  const size_t height)
{
  const auto compressed = isCompressedFormat(format);
  auto useMipmap = false;

  auto textureId = GLuint(0);
  gl.genTextures(1, &textureId);

  gl.pixelStorei(GL_UNPACK_SWAP_BYTES, false);
  gl.pixelStorei(GL_UNPACK_LSB_FIRST, false);
  gl.pixelStorei(GL_UNPACK_ROW_LENGTH, 0);
  gl.pixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
  gl.pixelStorei(GL_UNPACK_SKIP_ROWS, 0);
  gl.pixelStorei(GL_UNPACK_ALIGNMENT, 1);

  gl.bindTexture(GL_TEXTURE_2D, textureId);
  gl.texParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
  gl.texParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);

  if (disableMipMaps)
  {
    // masked textures don't work well with automatic mipmaps, so we force
    // GL_NEAREST filtering
    gl.texParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    gl.texParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  }
  else
  {
    gl.texParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, GLint(buffers.size() - 1));
    useMipmap = buffers.size() > 1;
  }

  // Upload only the first mipmap for masked textures.
  const auto mipmapsToUpload = disableMipMaps ? 1u : buffers.size();

  for (size_t j = 0; j < mipmapsToUpload; ++j)
  {
    const auto mipSize = sizeAtMipLevel(width, height, j);

    const auto* data = reinterpret_cast<const GLvoid*>(buffers[j].data());
    if (compressed)
    {
      const auto dataSize = GLsizei(buffers[j].size());

      gl.compressedTexImage2D(
        GL_TEXTURE_2D,
        GLint(j),
        format,
        GLsizei(mipSize.x()),
        GLsizei(mipSize.y()),
        0,
        dataSize,
        data);
    }
    else
    {
      gl.texImage2D(
        GL_TEXTURE_2D,
        GLint(j),
        GL_RGBA,
        GLsizei(mipSize.x()),
        GLsizei(mipSize.y()),
        0,
        format,
        GL_UNSIGNED_BYTE,
        data);
    }
  }

  return std::tuple{textureId, useMipmap};
}

void dropTexture(Gl& gl, GLuint textureId)
{
  gl.deleteTextures(1, &textureId);
}

auto textureFilterMode(const int filter, const bool useMipmap)
{
  switch (filter)
  {
  case GL_LINEAR_MIPMAP_NEAREST:
  case GL_LINEAR_MIPMAP_LINEAR:
    return useMipmap ? filter : GL_LINEAR;
  case GL_NEAREST_MIPMAP_NEAREST:
  case GL_NEAREST_MIPMAP_LINEAR:
    return useMipmap ? filter : GL_NEAREST;
  default:
    return filter;
  }
}

} // namespace

std::ostream& operator<<(std::ostream& lhs, const EmbeddedDefaults& rhs)
{
  std::visit([&](const auto& x) { lhs << x; }, rhs);
  return lhs;
}

kdl_reflect_impl(NoEmbeddedDefaults);
kdl_reflect_impl(Q2EmbeddedDefaults);
kdl_reflect_impl(SourceEmbeddedDefaults);

kdl_reflect_impl(TextureLoadedState);
kdl_reflect_impl(TextureReadyState);
kdl_reflect_impl(TextureDroppedState);

kdl_reflect_impl(Texture);

Texture::Texture(
  const size_t width,
  const size_t height,
  const Color averageColor,
  const GLenum format,
  EmbeddedDefaults embeddedDefaults,
  std::vector<TextureBuffer> buffers)
  : m_width{width}
  , m_height{height}
  , m_averageColor{averageColor}
  , m_format{format}
  , m_embeddedDefaults{std::move(embeddedDefaults)}
  , m_state{makeTextureLoadedState(m_width, m_height, m_format, std::move(buffers))}
{
  contract_pre(m_width > 0);
  contract_pre(m_height > 0);
}

Texture::Texture(
  const size_t width,
  const size_t height,
  const Color averageColor,
  const GLenum format,
  EmbeddedDefaults embeddedDefaults,
  TextureBuffer buffer)
  : Texture{
      width,
      height,
      averageColor,
      format,
      std::move(embeddedDefaults),
      kdl::vec_from(std::move(buffer))}
{
}

Texture::Texture(size_t width, size_t height)
  : Texture{
      width, height, RgbaF{}, GL_RGBA, NoEmbeddedDefaults{}, std::vector<TextureBuffer>{}}
{
}

size_t Texture::width() const
{
  return m_width;
}

size_t Texture::height() const
{
  return m_height;
}

vm::vec2f Texture::sizef() const
{
  return vm::vec2f(float(m_width), float(m_height));
}

const Color& Texture::averageColor() const
{
  return m_averageColor;
}

GLenum Texture::format() const
{
  return m_format;
}

img::ImageAlphaDomain Texture::alphaDomain() const
{
  return m_alphaDomain;
}

void Texture::setAlphaDomain(const img::ImageAlphaDomain alphaDomain)
{
  m_alphaDomain = alphaDomain;
  if (m_sourceBlendTexture)
  {
    m_sourceBlendTexture->setAlphaDomain(alphaDomain);
  }
}

const EmbeddedDefaults& Texture::embeddedDefaults() const
{
  return m_embeddedDefaults;
}

void Texture::setEmbeddedDefaults(EmbeddedDefaults defaults)
{
  if (
    (m_sourceBlendTexture || m_sourceBlendMaskTexture)
    && !std::holds_alternative<SourceEmbeddedDefaults>(defaults))
  {
    throw std::invalid_argument("A Source blend texture requires Source render hints");
  }
  m_embeddedDefaults = std::move(defaults);
}

const Texture* Texture::sourceBlendTexture() const
{
  return m_sourceBlendTexture.get();
}

void Texture::setSourceBlendTexture(Texture texture)
{
  if (
    !std::holds_alternative<SourceEmbeddedDefaults>(m_embeddedDefaults)
    || m_sourceBlendTexture || texture.m_sourceBlendTexture
    || texture.m_sourceBlendMaskTexture
    || !std::holds_alternative<TextureLoadedState>(m_state)
    || !std::holds_alternative<TextureLoadedState>(texture.m_state)
    || buffersIfLoaded().empty() || texture.buffersIfLoaded().empty())
  {
    throw std::invalid_argument(
      "Source blend images require two loaded, unnested layers");
  }
  texture.setAlphaDomain(m_alphaDomain);
  m_sourceBlendTexture = std::make_unique<Texture>(std::move(texture));
}

const Texture* Texture::sourceBlendMaskTexture() const
{
  return m_sourceBlendMaskTexture.get();
}

void Texture::setSourceBlendMaskTexture(Texture texture)
{
  if (
    !std::holds_alternative<SourceEmbeddedDefaults>(m_embeddedDefaults)
    || !m_sourceBlendTexture || m_sourceBlendMaskTexture || texture.m_sourceBlendTexture
    || texture.m_sourceBlendMaskTexture
    || !std::holds_alternative<TextureLoadedState>(m_state)
    || !std::holds_alternative<TextureLoadedState>(m_sourceBlendTexture->m_state)
    || !std::holds_alternative<TextureLoadedState>(texture.m_state)
    || buffersIfLoaded().empty() || texture.buffersIfLoaded().empty())
  {
    throw std::invalid_argument(
      "Source blend masks require loaded, unnested data and two color layers");
  }
  texture.setAlphaDomain(img::ImageAlphaDomain::Opaque);
  m_sourceBlendMaskTexture = std::make_unique<Texture>(std::move(texture));
}

bool Texture::isReady() const
{
  return std::holds_alternative<TextureReadyState>(m_state)
         && (!m_sourceBlendTexture || m_sourceBlendTexture->isReady())
         && (!m_sourceBlendMaskTexture || m_sourceBlendMaskTexture->isReady());
}

bool Texture::activate(Gl& gl, const int minFilter, const int magFilter) const
{
  if (!isReady())
  {
    return false;
  }
  return std::visit(
    kdl::overload(
      [](const TextureLoadedState&) { return false; },
      [&](const TextureReadyState& readyState) {
        gl.bindTexture(GL_TEXTURE_2D, readyState.textureId);
        setFilterMode(gl, minFilter, magFilter, readyState.useMipmap);
        return true;
      },
      [](const TextureDroppedState&) { return false; }),
    m_state);
}

bool Texture::deactivate(Gl& gl) const
{
  if (isReady())
  {
    gl.bindTexture(GL_TEXTURE_2D, 0);
    return true;
  }

  return false;
}

void Texture::upload(Gl& gl)
{
  m_state = std::visit(
    kdl::overload(
      [&](const TextureLoadedState& textureLoadedState) -> TextureState {
        // Keep legacy pixel-art cutouts unchanged, but Source cutouts have authored
        // mip chains and alpha-test thresholds. Dropping their mips causes shimmer.
        const auto disableMipMaps =
          m_alphaDomain == img::ImageAlphaDomain::Binary
          && !std::holds_alternative<SourceEmbeddedDefaults>(m_embeddedDefaults);
        m_residentBytesEstimate =
          textureUploadBytes(
            m_format, disableMipMaps, textureLoadedState.buffers, m_width, m_height)
            .second;
        const auto [textureId, useMipmap] = uploadTexture(
          gl, m_format, disableMipMaps, textureLoadedState.buffers, m_width, m_height);
        return TextureReadyState{textureId, useMipmap};
      },
      [](TextureReadyState textureReadyState) -> TextureState {
        return textureReadyState;
      },
      [](TextureDroppedState textureDroppedState) -> TextureState {
        return textureDroppedState;
      }),
    std::move(m_state));
  if (m_sourceBlendTexture)
  {
    m_sourceBlendTexture->upload(gl);
  }
  if (m_sourceBlendMaskTexture)
  {
    m_sourceBlendMaskTexture->upload(gl);
  }
}

void Texture::drop(Gl& gl)
{
  m_residentBytesEstimate = 0;
  if (m_sourceBlendMaskTexture)
  {
    m_sourceBlendMaskTexture->drop(gl);
  }
  if (m_sourceBlendTexture)
  {
    m_sourceBlendTexture->drop(gl);
  }
  m_state = std::visit(
    kdl::overload(
      [&](const TextureLoadedState&) { return TextureDroppedState{}; },
      [&](const TextureReadyState& textureReadyState) {
        dropTexture(gl, textureReadyState.textureId);
        return TextureDroppedState{};
      },
      [](TextureDroppedState textureDroppedState) { return textureDroppedState; }),
    std::move(m_state));
}

const std::vector<TextureBuffer>& Texture::buffersIfLoaded() const
{
  static const auto empty = std::vector<TextureBuffer>{};
  return std::visit(
    kdl::overload(
      [](const TextureLoadedState& state) -> const std::vector<TextureBuffer>& {
        return state.buffers;
      },
      [](const TextureReadyState&) -> const std::vector<TextureBuffer>& { return empty; },
      [](const TextureDroppedState&) -> const std::vector<TextureBuffer>& {
        return empty;
      }),
    m_state);
}

ResourceMemoryUsage Texture::memoryUsage() const
{
  auto result = ResourceMemoryUsage{.known = true};
  if (const auto* loaded = std::get_if<TextureLoadedState>(&m_state))
  {
    for (const auto& buffer : loaded->buffers)
    {
      result.cpuBufferBytes += buffer.size();
    }
    const auto legacyCutout =
      m_alphaDomain == img::ImageAlphaDomain::Binary
      && !std::holds_alternative<SourceEmbeddedDefaults>(m_embeddedDefaults);
    result.pendingUploadBytes =
      textureUploadBytes(m_format, legacyCutout, loaded->buffers, m_width, m_height)
        .first;
  }
  result.residentBytesEstimate = m_residentBytesEstimate;
  for (const auto* layer : {m_sourceBlendTexture.get(), m_sourceBlendMaskTexture.get()})
  {
    if (layer)
    {
      const auto memory = layer->memoryUsage();
      result.cpuBufferBytes += memory.cpuBufferBytes;
      result.pendingUploadBytes += memory.pendingUploadBytes;
      result.residentBytesEstimate += memory.residentBytesEstimate;
    }
  }
  return result;
}

void Texture::setFilterMode(
  Gl& gl, const int minFilter, const int magFilter, const bool useMipmap) const
{
  const auto legacyCutout =
    m_alphaDomain == img::ImageAlphaDomain::Binary
    && !std::holds_alternative<SourceEmbeddedDefaults>(m_embeddedDefaults);
  if (legacyCutout)
  {
    // Preserve the old hard pixel-art cutout policy for non-Source textures.
    gl.texParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    gl.texParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  }
  else
  {
    gl.texParameteri(
      GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, textureFilterMode(minFilter, useMipmap));
    gl.texParameteri(
      GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, textureFilterMode(magFilter, false));
  }

  const auto maximum = gl.maxTextureAnisotropy();
  if (maximum > 1.0f)
  {
    const auto smooth =
      minFilter == GL_LINEAR_MIPMAP_LINEAR || minFilter == GL_LINEAR_MIPMAP_NEAREST;
    gl.texParameterf(
      GL_TEXTURE_2D,
      0x84FE /* GL_TEXTURE_MAX_ANISOTROPY_EXT */,
      !legacyCutout && useMipmap && smooth ? std::min(16.0f, maximum) : 1.0f);
  }
}

} // namespace tb::gl

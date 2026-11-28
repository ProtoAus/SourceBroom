/* Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

// BC7 (BPTC unorm) block decoding for texture previews, following the BC7 format
// specification. Self-contained so it can be checked against other decoders.

#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>

namespace tb::mdl::bc7
{
namespace detail
{

struct Mode
{
  uint8_t subsets;
  uint8_t partitionBits;
  uint8_t rotationBits;
  uint8_t indexSelectionBits;
  uint8_t colorBits;
  uint8_t alphaBits;
  uint8_t endpointPBits;
  uint8_t sharedPBits;
  uint8_t indexBits;
  uint8_t secondaryIndexBits;
};

inline constexpr auto Modes = std::array<Mode, 8>{{
  {3, 4, 0, 0, 4, 0, 1, 0, 3, 0},
  {2, 6, 0, 0, 6, 0, 0, 1, 3, 0},
  {3, 6, 0, 0, 5, 0, 0, 0, 2, 0},
  {2, 6, 0, 0, 7, 0, 1, 0, 2, 0},
  {1, 0, 2, 1, 5, 6, 0, 0, 2, 3},
  {1, 0, 2, 0, 7, 8, 0, 0, 2, 2},
  {1, 0, 0, 0, 7, 7, 1, 0, 4, 0},
  {2, 6, 0, 0, 5, 5, 1, 0, 2, 0},
}};

// Two-subset partitions: bit i is texel i's subset.
inline constexpr auto Partitions2 = std::array<uint16_t, 64>{
  0xcccc, 0x8888, 0xeeee, 0xecc8, 0xc880, 0xfeec, 0xfec8, 0xec80, 0xc800, 0xffec, 0xfe80,
  0xe800, 0xffe8, 0xff00, 0xfff0, 0xf000, 0xf710, 0x008e, 0x7100, 0x08ce, 0x008c, 0x7310,
  0x3100, 0x8cce, 0x088c, 0x3110, 0x6666, 0x366c, 0x17e8, 0x0ff0, 0x718e, 0x399c, 0xaaaa,
  0xf0f0, 0x5a5a, 0x33cc, 0x3c3c, 0x55aa, 0x9696, 0xa55a, 0x73ce, 0x13c8, 0x324c, 0x3bdc,
  0x6996, 0xc33c, 0x9966, 0x0660, 0x0272, 0x04e4, 0x4e40, 0x2720, 0xc936, 0x936c, 0x39c6,
  0x639c, 0x9336, 0x9cc6, 0x817e, 0xe718, 0xccf0, 0x0fcc, 0x7744, 0xee22};

// Three-subset partitions: texel subsets in row-major order.
inline constexpr uint8_t Partitions3[64][16] = {
  {0, 0, 1, 1, 0, 0, 1, 1, 0, 2, 2, 1, 2, 2, 2, 2},
  {0, 0, 0, 1, 0, 0, 1, 1, 2, 2, 1, 1, 2, 2, 2, 1},
  {0, 0, 0, 0, 2, 0, 0, 1, 2, 2, 1, 1, 2, 2, 1, 1},
  {0, 2, 2, 2, 0, 0, 2, 2, 0, 0, 1, 1, 0, 1, 1, 1},
  {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 2, 2, 1, 1, 2, 2},
  {0, 0, 1, 1, 0, 0, 1, 1, 0, 0, 2, 2, 0, 0, 2, 2},
  {0, 0, 2, 2, 0, 0, 2, 2, 1, 1, 1, 1, 1, 1, 1, 1},
  {0, 0, 1, 1, 0, 0, 1, 1, 2, 2, 1, 1, 2, 2, 1, 1},
  {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2},
  {0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 2, 2, 2, 2},
  {0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 2, 2, 2, 2},
  {0, 0, 1, 2, 0, 0, 1, 2, 0, 0, 1, 2, 0, 0, 1, 2},
  {0, 1, 1, 2, 0, 1, 1, 2, 0, 1, 1, 2, 0, 1, 1, 2},
  {0, 1, 2, 2, 0, 1, 2, 2, 0, 1, 2, 2, 0, 1, 2, 2},
  {0, 0, 1, 1, 0, 1, 1, 2, 1, 1, 2, 2, 1, 2, 2, 2},
  {0, 0, 1, 1, 2, 0, 0, 1, 2, 2, 0, 0, 2, 2, 2, 0},
  {0, 0, 0, 1, 0, 0, 1, 1, 0, 1, 1, 2, 1, 1, 2, 2},
  {0, 1, 1, 1, 0, 0, 1, 1, 2, 0, 0, 1, 2, 2, 0, 0},
  {0, 0, 0, 0, 1, 1, 2, 2, 1, 1, 2, 2, 1, 1, 2, 2},
  {0, 0, 2, 2, 0, 0, 2, 2, 0, 0, 2, 2, 1, 1, 1, 1},
  {0, 1, 1, 1, 0, 1, 1, 1, 0, 2, 2, 2, 0, 2, 2, 2},
  {0, 0, 0, 1, 0, 0, 0, 1, 2, 2, 2, 1, 2, 2, 2, 1},
  {0, 0, 0, 0, 0, 0, 1, 1, 0, 1, 2, 2, 0, 1, 2, 2},
  {0, 0, 0, 0, 1, 1, 0, 0, 2, 2, 1, 0, 2, 2, 1, 0},
  {0, 1, 2, 2, 0, 1, 2, 2, 0, 0, 1, 1, 0, 0, 0, 0},
  {0, 0, 1, 2, 0, 0, 1, 2, 1, 1, 2, 2, 2, 2, 2, 2},
  {0, 1, 1, 0, 1, 2, 2, 1, 1, 2, 2, 1, 0, 1, 1, 0},
  {0, 0, 0, 0, 0, 1, 1, 0, 1, 2, 2, 1, 1, 2, 2, 1},
  {0, 0, 2, 2, 1, 1, 0, 2, 1, 1, 0, 2, 0, 0, 2, 2},
  {0, 1, 1, 0, 0, 1, 1, 0, 2, 0, 0, 2, 2, 2, 2, 2},
  {0, 0, 1, 1, 0, 1, 2, 2, 0, 1, 2, 2, 0, 0, 1, 1},
  {0, 0, 0, 0, 2, 0, 0, 0, 2, 2, 1, 1, 2, 2, 2, 1},
  {0, 0, 0, 0, 0, 0, 0, 2, 1, 1, 2, 2, 1, 2, 2, 2},
  {0, 2, 2, 2, 0, 0, 2, 2, 0, 0, 1, 2, 0, 0, 1, 1},
  {0, 0, 1, 1, 0, 0, 1, 2, 0, 0, 2, 2, 0, 2, 2, 2},
  {0, 1, 2, 0, 0, 1, 2, 0, 0, 1, 2, 0, 0, 1, 2, 0},
  {0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 0, 0, 0, 0},
  {0, 1, 2, 0, 1, 2, 0, 1, 2, 0, 1, 2, 0, 1, 2, 0},
  {0, 1, 2, 0, 2, 0, 1, 2, 1, 2, 0, 1, 0, 1, 2, 0},
  {0, 0, 1, 1, 2, 2, 0, 0, 1, 1, 2, 2, 0, 0, 1, 1},
  {0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 0, 0, 0, 0, 1, 1},
  {0, 1, 0, 1, 0, 1, 0, 1, 2, 2, 2, 2, 2, 2, 2, 2},
  {0, 0, 0, 0, 0, 0, 0, 0, 2, 1, 2, 1, 2, 1, 2, 1},
  {0, 0, 2, 2, 1, 1, 2, 2, 0, 0, 2, 2, 1, 1, 2, 2},
  {0, 0, 2, 2, 0, 0, 1, 1, 0, 0, 2, 2, 0, 0, 1, 1},
  {0, 2, 2, 0, 1, 2, 2, 1, 0, 2, 2, 0, 1, 2, 2, 1},
  {0, 1, 0, 1, 2, 2, 2, 2, 2, 2, 2, 2, 0, 1, 0, 1},
  {0, 0, 0, 0, 2, 1, 2, 1, 2, 1, 2, 1, 2, 1, 2, 1},
  {0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 2, 2, 2, 2},
  {0, 2, 2, 2, 0, 1, 1, 1, 0, 2, 2, 2, 0, 1, 1, 1},
  {0, 0, 0, 2, 1, 1, 1, 2, 0, 0, 0, 2, 1, 1, 1, 2},
  {0, 0, 0, 0, 2, 1, 1, 2, 2, 1, 1, 2, 2, 1, 1, 2},
  {0, 2, 2, 2, 0, 1, 1, 1, 0, 1, 1, 1, 0, 2, 2, 2},
  {0, 0, 0, 2, 1, 1, 1, 2, 1, 1, 1, 2, 0, 0, 0, 2},
  {0, 1, 1, 0, 0, 1, 1, 0, 0, 1, 1, 0, 2, 2, 2, 2},
  {0, 0, 0, 0, 0, 0, 0, 0, 2, 1, 1, 2, 2, 1, 1, 2},
  {0, 1, 1, 0, 0, 1, 1, 0, 2, 2, 2, 2, 2, 2, 2, 2},
  {0, 0, 2, 2, 0, 0, 1, 1, 0, 0, 1, 1, 0, 0, 2, 2},
  {0, 0, 2, 2, 1, 1, 2, 2, 1, 1, 2, 2, 0, 0, 2, 2},
  {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 1, 1, 2},
  {0, 0, 0, 2, 0, 0, 0, 1, 0, 0, 0, 2, 0, 0, 0, 1},
  {0, 2, 2, 2, 1, 2, 2, 2, 0, 2, 2, 2, 1, 2, 2, 2},
  {0, 1, 0, 1, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2},
  {0, 1, 1, 1, 2, 0, 1, 1, 2, 2, 0, 1, 2, 2, 2, 0},
};

// Anchor texel of subset 1 (two subsets), and of subsets 1 and 2 (three subsets).
inline constexpr auto Anchors2 = std::array<uint8_t, 64>{
  15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 2,  8,  2,  2,  8,
  8,  15, 2,  8,  2,  2,  8,  8,  2,  2,  15, 15, 6,  8,  2,  8,  15, 15, 2,  8,  2,  2,
  2,  15, 15, 6,  6,  2,  6,  8,  15, 15, 2,  2,  15, 15, 15, 15, 15, 2,  2,  15};
inline constexpr auto Anchors3a = std::array<uint8_t, 64>{
  3, 3,  15, 15, 8, 3,  15, 15, 8,  8,  6,  6,  6,  5,  3,  3,  3,  3,  8,  15, 3,  3,
  6, 10, 5,  8,  8, 6,  8,  5,  15, 15, 8,  15, 3,  5,  6,  10, 8,  15, 15, 3,  15, 5,
  15, 15, 15, 15, 3, 15, 5,  5,  5,  8,  5,  10, 5,  10, 8,  13, 15, 12, 3,  3};
inline constexpr auto Anchors3b = std::array<uint8_t, 64>{
  15, 8,  8,  3,  15, 15, 3,  8,  15, 15, 15, 15, 15, 15, 15, 8, 15, 8,  15, 3,  15, 8,
  15, 8,  3,  15, 6,  10, 15, 15, 10, 8,  15, 3,  15, 10, 10, 8, 9,  10, 6,  15, 8,  15,
  3,  6,  6,  8,  15, 3,  15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 3, 15, 15, 8};

inline constexpr auto Weights2 = std::array<uint8_t, 4>{0, 21, 43, 64};
inline constexpr auto Weights3 = std::array<uint8_t, 8>{0, 9, 18, 27, 37, 46, 55, 64};
inline constexpr auto Weights4 =
  std::array<uint8_t, 16>{0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64};

class BitReader
{
private:
  const unsigned char* m_block;
  size_t m_position = 0;

public:
  explicit BitReader(const unsigned char* block)
    : m_block{block}
  {
  }

  unsigned int read(const size_t count)
  {
    auto value = 0u;
    for (size_t i = 0; i < count && m_position < 128; ++i, ++m_position)
    {
      value |= ((m_block[m_position >> 3] >> (m_position & 7)) & 1u) << i;
    }
    return value;
  }
};

inline unsigned int weight(const size_t bits, const unsigned int index)
{
  return bits == 2 ? Weights2[index] : bits == 3 ? Weights3[index] : Weights4[index];
}

inline unsigned int interpolate(
  const unsigned int e0, const unsigned int e1, const unsigned int w)
{
  return ((64 - w) * e0 + w * e1 + 32) >> 6;
}

} // namespace detail

// Decodes one 16-byte block into 16 RGBA8 texels (row-major, 64 bytes). Reserved
// mode 8 blocks decode to transparent black, as the specification requires.
inline void decodeBlock(const unsigned char* block, unsigned char* rgba)
{
  using namespace detail;
  auto modeIndex = size_t{0};
  while (modeIndex < 8 && !(block[0] & (1u << modeIndex)))
  {
    ++modeIndex;
  }
  if (modeIndex == 8)
  {
    for (size_t i = 0; i < 64; ++i)
    {
      rgba[i] = 0;
    }
    return;
  }

  const auto& mode = Modes[modeIndex];
  auto bits = BitReader{block};
  bits.read(modeIndex + 1);
  const auto partition = bits.read(mode.partitionBits);
  const auto rotation = bits.read(mode.rotationBits);
  const auto indexSelection = bits.read(mode.indexSelectionBits);

  const auto endpointCount = size_t{mode.subsets} * 2;
  unsigned int endpoints[6][4] = {};
  for (size_t channel = 0; channel < 3; ++channel)
  {
    for (size_t e = 0; e < endpointCount; ++e)
    {
      endpoints[e][channel] = bits.read(mode.colorBits);
    }
  }
  for (size_t e = 0; e < endpointCount && mode.alphaBits; ++e)
  {
    endpoints[e][3] = bits.read(mode.alphaBits);
  }

  unsigned int pBits[6] = {};
  if (mode.endpointPBits)
  {
    for (size_t e = 0; e < endpointCount; ++e)
    {
      pBits[e] = bits.read(1);
    }
  }
  else if (mode.sharedPBits)
  {
    for (size_t s = 0; s < mode.subsets; ++s)
    {
      pBits[2 * s] = pBits[2 * s + 1] = bits.read(1);
    }
  }
  const auto hasPBits = mode.endpointPBits || mode.sharedPBits;
  for (size_t e = 0; e < endpointCount; ++e)
  {
    for (size_t channel = 0; channel < 4; ++channel)
    {
      const auto precision = channel == 3 ? mode.alphaBits : mode.colorBits;
      if (precision == 0)
      {
        endpoints[e][channel] = 255;
        continue;
      }
      auto value = endpoints[e][channel];
      auto count = size_t{precision};
      if (hasPBits)
      {
        value = (value << 1) | pBits[e];
        ++count;
      }
      value <<= 8 - count;
      endpoints[e][channel] = value | (value >> count);
    }
  }

  const auto subsetOf = [&](const size_t texel) -> size_t {
    return mode.subsets == 1   ? 0
           : mode.subsets == 2 ? (Partitions2[partition] >> texel) & 1u
                               : Partitions3[partition][texel];
  };
  const auto isAnchor = [&](const size_t texel) {
    return texel == 0 || (mode.subsets == 2 && texel == Anchors2[partition])
           || (mode.subsets == 3
               && (texel == Anchors3a[partition] || texel == Anchors3b[partition]));
  };

  unsigned int primary[16] = {};
  unsigned int secondary[16] = {};
  for (size_t texel = 0; texel < 16; ++texel)
  {
    primary[texel] = bits.read(mode.indexBits - (isAnchor(texel) ? 1 : 0));
  }
  for (size_t texel = 0; texel < 16 && mode.secondaryIndexBits; ++texel)
  {
    secondary[texel] = bits.read(mode.secondaryIndexBits - (texel == 0 ? 1 : 0));
  }

  for (size_t texel = 0; texel < 16; ++texel)
  {
    const auto subset = subsetOf(texel);
    const auto* e0 = endpoints[2 * subset];
    const auto* e1 = endpoints[2 * subset + 1];
    auto colorWeight = weight(mode.indexBits, primary[texel]);
    auto alphaWeight = colorWeight;
    if (mode.secondaryIndexBits)
    {
      const auto secondaryWeight = weight(mode.secondaryIndexBits, secondary[texel]);
      if (indexSelection)
      {
        alphaWeight = colorWeight;
        colorWeight = secondaryWeight;
      }
      else
      {
        alphaWeight = secondaryWeight;
      }
    }
    unsigned int out[4] = {
      interpolate(e0[0], e1[0], colorWeight),
      interpolate(e0[1], e1[1], colorWeight),
      interpolate(e0[2], e1[2], colorWeight),
      interpolate(e0[3], e1[3], alphaWeight)};
    if (rotation)
    {
      std::swap(out[3], out[rotation - 1]);
    }
    for (size_t channel = 0; channel < 4; ++channel)
    {
      rgba[4 * texel + channel] = static_cast<unsigned char>(out[channel]);
    }
  }
}

} // namespace tb::mdl::bc7

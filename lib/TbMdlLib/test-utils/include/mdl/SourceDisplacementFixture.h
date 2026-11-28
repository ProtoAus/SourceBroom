/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <array>
#include <cstddef>
#include <string>
#include <utility>

namespace tb::mdl::test
{
inline std::string displacementBrushFixture(
  const size_t power = 2, const bool raised = false)
{
  const auto planes = std::array<std::string, 6>{
    "(0 0 0) (0 64 0) (0 0 64)",
    "(64 0 0) (64 0 64) (64 64 0)",
    "(0 0 0) (0 0 64) (64 0 0)",
    "(0 64 0) (64 64 0) (0 64 64)",
    "(0 0 0) (64 0 0) (0 64 0)",
    "(0 0 64) (0 64 64) (64 0 64)"};
  auto text = std::string{
    "// Distance brush provenance control\nworld { id 1 classname worldspawn\nsolid { id "
    "2\n"};
  for (size_t face = 0; face < planes.size(); ++face)
  {
    text += "side { id " + std::to_string(face + 3) + " plane \"" + planes[face]
            + "\" material \"synthetic/missing\" uaxis \"[1 0 0 0] 1\" vaxis \"[0 -1 0 0] 1\" rotation 0\n";
    if (face == 5)
    {
      const auto size = (size_t{1} << power) + 1;
      text +=
        "dispinfo { power " + std::to_string(power) + " startposition \"[0 0 64]\"\n";
      for (const auto& [name, sample] :
           {std::pair{"normals", "0 0 1 "},
            std::pair{"distances", "0.00 "},
            std::pair{"alphas", "+128.00 "},
            std::pair{"offsets", "0.00 +0 -0 "}})
      {
        text += std::string{name} + " { // keep original row spelling\n";
        for (size_t row = 0; row < size; ++row)
        {
          text += "row" + std::to_string(row) + " \"";
          for (size_t column = 0; column < size; ++column)
          {
            text += raised && std::string{name} == "distances" && row == size / 2
                        && column == size / 2
                      ? "16 "
                      : sample;
          }
          text += "\"\n";
        }
        text += "}\n";
      }
      text += "triangle_tags {\n";
      for (size_t row = 0; row + 1 < size; ++row)
      {
        text += "row" + std::to_string(row) + " \"";
        for (size_t column = 0; column < 2 * (size - 1); ++column)
        {
          text += "0 ";
        }
        text += "\"\n";
      }
      text += "}\n}\n";
    }
    text += "}\n";
  }
  return text + "}\n}\n";
}
// Public original native box, deliberately without displacement/generated bindings.
inline std::string displacementCreationFixture()
{
  const auto planes = std::array<std::string, 6>{
    "(0 0 0) (0 64 0) (0 0 64)",
    "(64 0 0) (64 0 64) (64 64 0)",
    "(0 0 0) (0 0 64) (64 0 0)",
    "(0 64 0) (64 64 0) (0 64 64)",
    "(0 0 0) (64 0 0) (0 64 0)",
    "(0 0 64) (0 64 64) (64 0 64)"};
  auto text = std::string{
    "// Owned public Create control; retain CRLF and repeated editor metadata\r\n"
    "world { \"id\" \"1\" \"classname\" \"worldspawn\"\r\n"
    "solid { \"id\" \"2\"\r\n"};
  for (size_t face = 0; face < planes.size(); ++face)
  {
    text += "side { \"id\" \"" + std::to_string(face + 3)
      + "\" \"plane\" \"" + planes[face]
      + "\" \"material\" \"dev/dev_measurewall01a\" \"uaxis\" \"[1 0 0 +0.00] 1.00\""
        " \"vaxis\" \"[0 -1 0 -0] 1.00\" \"rotation\" \"0\" \"lightmapscale\" \"16\" }\r\n";
  }
  return text + "}\r\n}\r\nviewsettings { note first note second }\r\n";
}
} // namespace tb::mdl::test

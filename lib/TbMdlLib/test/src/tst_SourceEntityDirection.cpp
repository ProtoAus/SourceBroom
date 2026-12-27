/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "mdl/EntityDefinition.h"
#include "mdl/PropertyDefinition.h"
#include "mdl/SourceEntityDirection.h"

#include "vm/mat_ext.h"

#include <cmath>
#include <limits>
#include <string>

#include <catch2/catch_test_macros.hpp>

namespace tb::mdl
{
namespace
{
vm::mat4x4d directionOrientation(const SourceEntityDirection& direction)
{
  return vm::rotation_matrix(
    vm::to_radians(direction.angles.z()),
    vm::to_radians(direction.angles.x()),
    vm::to_radians(direction.angles.y()));
}

// Written angles have two decimals unless they are whole, half or similar values.
constexpr auto WrittenPrecision = 3e-4;

void checkOrientation(const vm::mat4x4d& actual, const vm::mat4x4d& expected)
{
  for (const auto basis : {vm::vec3d{1, 0, 0}, vm::vec3d{0, 1, 0}, vm::vec3d{0, 0, 1}})
  {
    CHECK(vm::length(actual * basis - expected * basis) < WrittenPrecision);
  }
}

void checkForward(
  const std::string_view key, const std::string_view value, const vm::vec3d& expected)
{
  const auto direction = parseSourceEntityDirection(key, value);
  REQUIRE(direction);
  CHECK(vm::length(sourceEntityDirectionForward(*direction) - expected) < 1e-12);
}
} // namespace

TEST_CASE("SourceEntityDirection")
{
  const auto z = vm::vec3d{0, 0, 1};
  const auto quarter = vm::constants<double>::half_pi();

  SECTION("cardinal Source Euler and scalar conventions")
  {
    checkForward("angle", "0", {1, 0, 0});
    checkForward("angle", "90", {0, 1, 0});
    checkForward("angle", "180", {-1, 0, 0});
    checkForward("angle", "270", {0, -1, 0});
    for (const auto key : {"angles", "pushdir", "movedir"})
    {
      checkForward(key, "0 0 0", {1, 0, 0});
      checkForward(key, "0 90 0", {0, 1, 0});
      checkForward(key, "90 0 0", {0, 0, -1});
      checkForward(key, "-90 0 0", {0, 0, 1});
      checkForward(key, "0 0 90", {1, 0, 0});
    }
    const auto angles = parseSourceEntityDirection("angles", " +1.25e1\t-3.5 .25 \r\n");
    REQUIRE(angles);
    CHECK(angles->angles == vm::vec3d{12.5, -3.5, .25});
    CHECK(angles->kind == SourceDirectionKind::Angles);
    CHECK_FALSE(angles->vertical);
    CHECK(parseSourceEntityDirection("angle", "1")->kind == SourceDirectionKind::Yaw);
    CHECK(
      parseSourceEntityDirection("pushdir", "1 2 3")->kind
      == SourceDirectionKind::Direction);
    const auto roll = parseSourceEntityDirection("angles", "0 0 90");
    REQUIRE(roll);
    CHECK(
      vm::length(directionOrientation(*roll) * vm::vec3d{0, 1, 0} - vm::vec3d{0, 0, 1})
      < 1e-12);
  }

  SECTION("sentinels are key specific and can become ordinary Euler directions")
  {
    checkForward("angle", "-1", {0, 0, 1});
    checkForward("angle", "-2", {0, 0, -1});
    for (const auto key : {"pushdir", "movedir"})
    {
      checkForward(key, "0 -1 0", {0, 0, 1});
      checkForward(key, "0 -2 0", {0, 0, -1});
      CHECK(parseSourceEntityDirection(key, "0 -1 0")->vertical);
      const auto rotated = rotateSourceEntityDirection(key, "0 -1 0", {0, 1, 0}, quarter);
      REQUIRE(rotated);
      checkForward(key, *rotated, {1, 0, 0});
      CHECK_FALSE(parseSourceEntityDirection(key, *rotated)->vertical);
      CHECK(rotateSourceEntityDirection(key, " 0 -1.0 0 ", z, quarter) == " 0 -1.0 0 ");
    }
    const auto normal = parseSourceEntityDirection("angles", "0 -1 0");
    REQUIRE(normal);
    CHECK_FALSE(normal->vertical);
    CHECK(normal->angles == vm::vec3d{0, -1, 0});
    CHECK_FALSE(rotateSourceEntityDirection("angle", "-1", z, 0));
    CHECK_FALSE(rotateSourceEntityDirection("angle", "-2", z, quarter));
    // Output must not accidentally become a sentinel when yaw crosses zero.
    for (const auto key : {"angle", "pushdir", "movedir"})
    {
      const auto rotated = rotateSourceEntityDirection(
        key, key == std::string_view{"angle"} ? "0" : "0 0 0", z, vm::to_radians(-1.0));
      REQUIRE(rotated);
      const auto parsed = parseSourceEntityDirection(key, *rotated);
      REQUIRE(parsed);
      CHECK_FALSE(parsed->vertical);
      CHECK(std::abs(parsed->angles.y() - 359) < 1e-12);
    }
  }

  SECTION("scalar quarter turns fractional angles and signed axes")
  {
    for (const auto yaw : {0.0, 12.125, 90.0, 270.0})
    {
      const auto original = std::to_string(yaw);
      const auto rotated =
        rotateSourceEntityDirection("angle", original, {0, 0, 20}, quarter);
      REQUIRE(rotated);
      const auto parsed = parseSourceEntityDirection("angle", *rotated);
      REQUIRE(parsed);
      CHECK(std::abs(parsed->angles.y() - std::fmod(yaw + 90, 360)) < 1e-12);
      const auto inverse = rotateSourceEntityDirection("angle", *rotated, z, -quarter);
      REQUIRE(inverse);
      checkForward(
        "angle",
        *inverse,
        sourceEntityDirectionForward(*parseSourceEntityDirection("angle", original)));
    }
    const auto rotated = rotateSourceEntityDirection("angle", "0", {0, 0, -1}, quarter);
    REQUIRE(rotated);
    checkForward("angle", *rotated, {0, -1, 0});
    CHECK_FALSE(rotateSourceEntityDirection("angle", "0", {1, 0, 1}, quarter));
    CHECK_FALSE(rotateSourceEntityDirection("angle", "0", {1, 0, 0}, 0));
  }

  SECTION(
    "world composition and inverse preserve all three orientation axes including roll")
  {
    for (const auto key : {"angles", "pushdir", "movedir"})
    {
      for (const auto original : {"12.125 34.5 56.75", "0 0 90", "80 -120 -70"})
      {
        for (const auto axis :
             {vm::vec3d{1, 0, 0},
              vm::vec3d{0, 1, 0},
              z,
              vm::normalize(vm::vec3d{1, 2, 3})})
        {
          const auto start = parseSourceEntityDirection(key, original);
          REQUIRE(start);
          const auto rotated = rotateSourceEntityDirection(key, original, axis, quarter);
          REQUIRE(rotated);
          const auto parsed = parseSourceEntityDirection(key, *rotated);
          REQUIRE(parsed);
          checkOrientation(
            directionOrientation(*parsed),
            vm::rotation_matrix(axis, quarter) * directionOrientation(*start));
          const auto inverse = rotateSourceEntityDirection(key, *rotated, axis, -quarter);
          REQUIRE(inverse);
          const auto restored = parseSourceEntityDirection(key, *inverse);
          REQUIRE(restored);
          checkOrientation(directionOrientation(*restored), directionOrientation(*start));
        }
      }
    }
  }

  SECTION("Euler extraction is stable at and near both gimbal poles")
  {
    for (const auto original :
         {"90 35 21",
          "-90 35 21",
          "89.999999999 35 21",
          "-89.999999999 35 21",
          "0 35 21"})
    {
      for (const auto axis : {z, vm::vec3d{0, 1, 0}})
      {
        const auto start = parseSourceEntityDirection("angles", original);
        REQUIRE(start);
        const auto rotated =
          rotateSourceEntityDirection("angles", original, axis, quarter);
        REQUIRE(rotated);
        const auto parsed = parseSourceEntityDirection("angles", *rotated);
        REQUIRE(parsed);
        checkOrientation(
          directionOrientation(*parsed),
          vm::rotation_matrix(axis, quarter) * directionOrientation(*start));
      }
    }
  }

  SECTION("world compositions into both poles retain roll without cancellation loss")
  {
    for (const auto yaw : {0.0, 35.0, 90.0, 145.0, -120.0})
    {
      for (const auto pitch : {45.0, -45.0})
      {
        for (const auto roll : {37.0, -70.0, 0.0})
        {
          const auto original = std::to_string(pitch) + " " + std::to_string(yaw) + " "
                                + std::to_string(roll);
          const auto axis =
            vm::rotation_matrix(z, vm::to_radians(yaw)) * vm::vec3d{0, 1, 0};
          const auto delta = vm::to_radians(pitch > 0 ? 44.999999999 : -44.999999999);
          const auto start = parseSourceEntityDirection("angles", original);
          REQUIRE(start);
          const auto rotated =
            rotateSourceEntityDirection("angles", original, axis, delta);
          REQUIRE(rotated);
          const auto result = parseSourceEntityDirection("angles", *rotated);
          REQUIRE(result);
          checkOrientation(
            directionOrientation(*result),
            vm::rotation_matrix(axis, delta) * directionOrientation(*start));
        }
      }
    }
  }

  SECTION("zero and equivalent rotations preserve exact lexical text")
  {
    for (const auto key : {"angles", "pushdir", "movedir"})
    {
      for (const auto text : {" +012.5000\t-23.0 004.25 ", "0 -1 0", "-0 +0.0 0e0"})
      {
        CHECK(rotateSourceEntityDirection(key, text, z, 0) == text);
        CHECK(
          rotateSourceEntityDirection(key, text, z, 4 * vm::constants<double>::two_pi())
          == text);
      }
    }
    CHECK(rotateSourceEntityDirection("angle", " +012.5000 ", z, 0) == " +012.5000 ");
    const auto tiny = rotateSourceEntityDirection("angle", "0", z, 1e-10);
    REQUIRE(tiny);
    CHECK(*tiny == "0");
    CHECK(rotateSourceEntityDirection("angle", "0", z, -1e-20) == "0");
    CHECK(rotateSourceEntityDirection("angle", " +012.5000 ", z, 1e-10) == " +012.5000 ");
    CHECK(
      rotateSourceEntityDirection(
        "angle", " +012.5000 ", z, vm::constants<double>::two_pi())
      == " +012.5000 ");
  }

  SECTION("results are written as clean decimals")
  {
    using vm::to_radians;
    CHECK(rotateSourceEntityDirection("angle", "0", z, quarter) == "90");
    CHECK(rotateSourceEntityDirection("angle", "270", z, quarter) == "0");
    CHECK(rotateSourceEntityDirection("angle", "0", z, to_radians(-90.0)) == "270");
    CHECK(rotateSourceEntityDirection("angle", "10", z, to_radians(-10.0)) == "0");
    CHECK(rotateSourceEntityDirection("angle", "359.99999", z, quarter) == "90");
    CHECK(rotateSourceEntityDirection("angle", "359.99999", z, to_radians(1e-5)) == "0");
    CHECK(rotateSourceEntityDirection("angle", "0", z, to_radians(22.5)) == "22.5");
    CHECK(rotateSourceEntityDirection("angle", "0", z, to_radians(11.125)) == "11.125");
    CHECK(rotateSourceEntityDirection("angle", "0", z, to_radians(33.33333)) == "33.33");
    CHECK(rotateSourceEntityDirection("angles", "0 0 0", z, quarter) == "0 90 0");
    CHECK(rotateSourceEntityDirection("angles", "0 90 0", z, -quarter) == "0 0 0");
    CHECK(rotateSourceEntityDirection("angles", "0 0 0", {0, 1, 0}, quarter) == "90 0 0");
    CHECK(
      rotateSourceEntityDirection("angles", "0 0 0", {0, 1, 0}, -quarter) == "-90 0 0");
    CHECK(
      rotateSourceEntityDirection("angles", "0 0 0", {1, 0, 0}, 2 * quarter)
      == "0 0 180");
    CHECK(
      rotateSourceEntityDirection("angles", "0 0 0", {1, 0, 0}, -2 * quarter)
      == "0 0 180");
    CHECK(
      rotateSourceEntityDirection("pushdir", "0 -1 0", {0, 1, 0}, quarter) == "0 0 0");
  }

  SECTION("clean values do not drift over many turns")
  {
    for (const auto key : {"angle", "angles"})
    {
      const auto original = key == std::string_view{"angle"} ? "0" : "0 0 0";
      auto value = std::string{original};
      for (size_t i = 0; i < 3 * 24; ++i)
      {
        value = rotateSourceEntityDirection(key, value, z, vm::to_radians(15.0)).value();
        CHECK(value.find('.') == std::string::npos);
        CHECK(value.find('-') == std::string::npos);
      }
      CHECK(value == original);
    }
  }

  SECTION("other keys are angles only if their definition says so")
  {
    const auto definition = EntityDefinition{
      "trigger_setspeed",
      {},
      {},
      {{"HorizontalSpeedAngle", PropertyValueTypes::Angles{}, "", ""},
       {"speed", PropertyValueTypes::String{}, "", ""},
       {"angle", PropertyValueTypes::Angles{}, "", ""}}};

    CHECK(
      sourceEntityDirectionKind("HorizontalSpeedAngle", &definition)
      == SourceDirectionKind::Angles);
    CHECK_FALSE(sourceEntityDirectionKind("HorizontalSpeedAngle"));
    CHECK_FALSE(sourceEntityDirectionKind("speed", &definition));
    CHECK_FALSE(sourceEntityDirectionKind("missing", &definition));
    // The scalar key keeps its meaning, whatever the definition declares.
    CHECK(sourceEntityDirectionKind("angle", &definition) == SourceDirectionKind::Yaw);
    CHECK(
      rotateSourceEntityDirection(SourceDirectionKind::Angles, "0 0 0", z, quarter)
      == "0 90 0");
  }

  SECTION("strict counts finite decimal components and allowlisted keys")
  {
    for (const auto text :
         {"",
          " ",
          "1 2",
          "1x",
          "nan",
          "inf",
          "-inf",
          "1e309",
          "1e-999",
          "0x1p2",
          "+-1",
          "++1",
          "+"})
    {
      CHECK_FALSE(parseSourceEntityDirection("angle", text));
    }
    for (const auto text :
         {"",
          "0",
          "0 0",
          "0 0 0 0",
          "0 0 1x",
          "0 nan 0",
          "0 0 inf",
          "0 0 1e309",
          "0,0,0",
          "0 0 +"})
    {
      for (const auto key : {"angles", "pushdir", "movedir"})
      {
        CHECK_FALSE(parseSourceEntityDirection(key, text));
        CHECK_FALSE(rotateSourceEntityDirection(key, text, z, 0));
      }
    }
    for (const auto key :
         {"", "Angle", "Angles", "mangle", "direction", "origin", "pushdir "})
    {
      CHECK_FALSE(parseSourceEntityDirection(key, "0 0 0"));
      CHECK_FALSE(rotateSourceEntityDirection(key, "0 0 0", z, 0));
    }
    CHECK_FALSE(parseSourceEntityDirection("angle", std::string{"0\0junk", 6}));
    CHECK(parseSourceEntityDirection("angles", "1e308 -1e308 1e308"));
    const auto huge =
      rotateSourceEntityDirection("angles", "1e308 -1e308 1e308", z, quarter);
    REQUIRE(huge);
    CHECK(parseSourceEntityDirection("angles", *huge));
  }

  SECTION("invalid and extreme axes and rotation values")
  {
    const auto inf = std::numeric_limits<double>::infinity();
    const auto nan = std::numeric_limits<double>::quiet_NaN();
    for (const auto axis :
         {vm::vec3d{0, 0, 0},
          vm::vec3d{inf, 0, 1},
          vm::vec3d{0, nan, 1},
          vm::vec3d{0, 0, -inf}})
    {
      CHECK_FALSE(rotateSourceEntityDirection("angles", "0 0 0", axis, 0));
    }
    CHECK_FALSE(rotateSourceEntityDirection("angles", "0 0 0", z, inf));
    CHECK_FALSE(rotateSourceEntityDirection("angles", "0 0 0", z, nan));
    for (const auto magnitude : {1e-300, 1e300})
    {
      const auto rotated =
        rotateSourceEntityDirection("angles", "0 0 0", {0, 0, magnitude}, quarter);
      REQUIRE(rotated);
      checkForward("angles", *rotated, {0, 1, 0});
    }
  }
}
} // namespace tb::mdl

#include "mdl/BrushBuilder.h"
#include "mdl/BrushFace.h"
#include "mdl/MapFormat.h"
#include "mdl/SurfRamp.h"
#include "mdl/SurfRampTexture.h"

#include "kd/result.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

namespace tb::mdl
{
namespace
{
const auto bounds = vm::bbox3d{32768.0};
const auto rectangle =
  std::vector<vm::vec3d>{{0, -16, -8}, {0, 16, -8}, {0, 16, 8}, {0, -16, 8}};
const auto wedge = std::vector<vm::vec3d>{{0, -128, 0}, {0, 128, 0}, {0, 0, 256}};
const auto rightTriangle =
  std::vector<vm::vec3d>{{0, -128, 0}, {0, 128, 0}, {0, -128, 256}};

std::string message(const auto& result)
{
  return result.is_error() ? std::get<Error>(result.error()).msg : "";
}

auto generate(
  const std::vector<SurfRampPiece>& pieces,
  const SurfRampOptions& options = {},
  const std::vector<vm::vec3d>& profile = rectangle,
  const vm::vec3d& normal = vm::vec3d{1, 0, 0},
  const double slope = 0.0)
{
  return generateSurfRamp(
    {profile, normal, slope},
    pieces,
    options,
    MapFormat::SourceVMF,
    bounds,
    "tools/toolsnodraw");
}

auto generateWedge(const std::vector<SurfRampPiece>& pieces)
{
  return generate(pieces, {}, wedge);
}

bool hasCap(const Brush& brush, std::vector<vm::vec3d> cap)
{
  if (brush.hasFace(vm::polygon3d{cap}, SurfRampOptions::geometryEpsilon))
  {
    return true;
  }
  std::reverse(cap.begin(), cap.end());
  return brush.hasFace(vm::polygon3d{cap}, SurfRampOptions::geometryEpsilon);
}

void checkGeometry(const SurfRampGeometry& geometry, const std::vector<vm::vec3d>& seed)
{
  REQUIRE(geometry.stations.front() == seed);
  REQUIRE(geometry.stations.size() == geometry.brushes.size() + 1);
  REQUIRE(geometry.lastPiece < geometry.brushes.size());
  for (size_t i = 0; i < geometry.brushes.size(); ++i)
  {
    const auto& brush = geometry.brushes[i];
    CHECK(brush.closed());
    CHECK(brush.fullySpecified());
    CHECK(hasCap(brush, geometry.stations[i]));
    CHECK(hasCap(brush, geometry.stations[i + 1]));
    for (const auto& face : brush.faces())
    {
      CHECK(face.preservesPlanePrecision());
      CHECK_FALSE(face.sourceDisplacement());
      CHECK_FALSE(face.sourceLightmapScale());
      CHECK(face.lineNumber() == 0);
      CHECK(face.uvAttributes().valid());
      CHECK(face.materialName() == "tools/toolsnodraw");
    }
  }
}

bool isMultiple(const double value, const double grid)
{
  return std::abs(value - std::round(value / grid) * grid) < 1e-6;
}

std::vector<vm::vec3d> translated(std::vector<vm::vec3d> points, const vm::vec3d& offset)
{
  for (auto& point : points)
  {
    point = point + offset;
  }
  return points;
}

// The solid that a ramp continues.
Brush solidBefore(const std::vector<vm::vec3d>& profile)
{
  auto points = translated(profile, {-64, 0, 0});
  points.insert(points.end(), profile.begin(), profile.end());
  return BrushBuilder{MapFormat::SourceVMF, bounds}.createBrush(points, "dev/ramp")
         | kdl::value();
}
} // namespace

TEST_CASE("SurfRamp straight pieces")
{
  SECTION("are one brush of the chosen length")
  {
    const auto size = GENERATE(256, 512, 1024, 2048, 4096);
    const auto geometry = generateWedge({{size}}) | kdl::value();
    checkGeometry(geometry, wedge);
    CHECK(geometry.brushes.size() == 1);
    CHECK(geometry.stations.back() == translated(wedge, {double(size), 0, 0}));
  }

  SECTION("are joined as long as nothing bends")
  {
    const auto geometry = generateWedge({{256}, {512}, {1024}}) | kdl::value();
    checkGeometry(geometry, wedge);
    CHECK(geometry.brushes.size() == 1);
    CHECK(geometry.stations.back() == translated(wedge, {1792, 0, 0}));
  }

  SECTION("keep the last piece apart for a preview")
  {
    const auto options = SurfRampOptions{.separateLastPiece = true};
    const auto geometry = generate({{256}, {512}, {1024}}, options, wedge) | kdl::value();
    checkGeometry(geometry, wedge);
    REQUIRE(geometry.brushes.size() == 2);
    CHECK(geometry.lastPiece == 1);
    CHECK(geometry.stations[1] == translated(wedge, {768, 0, 0}));
  }

  SECTION("bend evenly into a slope and end on whole units")
  {
    const auto level = GENERATE(-4, -3, -2, -1, 1, 2, 3, 4);
    const auto size = GENERATE(256, 512, 1024, 2048, 4096);
    CAPTURE(level, size);
    const auto geometry = generateWedge({{size, 0, level}}) | kdl::value();
    checkGeometry(geometry, wedge);
    CHECK(geometry.brushes.size() >= 3);
    CHECK(
      geometry.stations.back()
      == translated(wedge, {double(size), 0, size * surfRampSlope(level) / 2.0}));
  }

  SECTION("return to whole units after an uneven slope")
  {
    const auto geometry =
      generate({{512, 0, 0}}, {}, wedge, {1, 0, 0}, 0.3) | kdl::value();
    checkGeometry(geometry, wedge);
    CHECK(isMultiple(geometry.stations.back().front().z(), 1.0));
  }
}

TEST_CASE("SurfRamp turns")
{
  SECTION("end on the grid at 45 and 90 degrees")
  {
    const auto side = GENERATE(-1, 1);
    const auto size = GENERATE(256, 512, 1024, 2048, 4096);
    CAPTURE(side, size);
    const auto scale = double(size) / 1024.0;

    const auto half = generateWedge({{size, side}}) | kdl::value();
    checkGeometry(half, wedge);
    CHECK_FALSE(half.widened);
    // The middle of the ramp.
    CHECK(
      vm::is_equal(
        half.stations.back()[2], vm::vec3d{704 * scale, side * 320 * scale, 256}, 1e-9));

    const auto quarter = generateWedge({{size, 2 * side}}) | kdl::value();
    checkGeometry(quarter, wedge);
    CHECK(
      vm::is_equal(
        quarter.stations.back()[2],
        vm::vec3d{1024 * scale, side * 1024 * scale, 256},
        1e-9));
    for (const auto& point : quarter.stations.back())
    {
      CHECK(isMultiple(point.x(), 1.0));
      CHECK(isMultiple(point.y(), 1.0));
      CHECK(isMultiple(point.z(), 1.0));
    }
  }

  SECTION("return onto the grid after two halves")
  {
    const auto geometry =
      generateWedge({{1024, 1}, {512}, {1024, 1}, {512}}) | kdl::value();
    checkGeometry(geometry, wedge);
    for (const auto& point : geometry.stations.back())
    {
      CHECK(isMultiple(point.x(), 1.0));
      CHECK(isMultiple(point.y(), 1.0));
    }
  }

  SECTION("climb by whole units")
  {
    const auto from = GENERATE(-4, -1, 0, 2);
    const auto to = GENERATE(-3, 0, 1, 4);
    const auto turn = GENERATE(-2, -1, 1, 2);
    CAPTURE(from, to, turn);
    const auto geometry =
      generateWedge({{512, 0, from}, {1024, turn, to}}) | kdl::value();
    checkGeometry(geometry, wedge);
    const auto climb =
      256 * surfRampSlope(from)
      + 1024 * 0.75 * std::abs(turn) * (surfRampSlope(from) + surfRampSlope(to)) / 2.0;
    const auto height = geometry.stations.back().front().z();
    CHECK(isMultiple(height, 1.0));
    CHECK(std::abs(height - climb) <= 1.0);
  }

  SECTION("are widened if the ramp does not fit around them")
  {
    const auto wide = std::vector<vm::vec3d>{{0, -512, 0}, {0, 512, 0}, {0, 0, 768}};
    const auto geometry = generate({{256, 2}}, {}, wide) | kdl::value();
    checkGeometry(geometry, wide);
    CHECK(geometry.widened);
    CHECK(geometry.stations.back()[2] == vm::vec3d{1024, 1024, 768});
  }
}

TEST_CASE("SurfRamp banks")
{
  SECTION("lean to the side of their sign and keep whole units")
  {
    const auto level = GENERATE(-3, -2, -1, 1, 2, 3);
    const auto turn = GENERATE(-1, 0, 2);
    CAPTURE(level, turn);
    const auto geometry =
      generateWedge({{1024, turn, 0, level}, {512, 0, 0, level}}) | kdl::value();
    checkGeometry(geometry, wedge);
    const auto& end = geometry.stations.back();
    const auto forward = vm::normalize(end[0] - geometry.stations.end()[-2][0]);
    const auto right = vm::cross(forward, vm::vec3d{0, 0, 1});
    CHECK((vm::dot(end[2] - (end[0] + end[1]) / 2.0, right) > 0.0) == (level > 0));
    if (turn != -1)
    {
      for (const auto& point : end)
      {
        CHECK(isMultiple(point.x(), 1.0));
        CHECK(isMultiple(point.y(), 1.0));
        CHECK(isMultiple(point.z(), 1.0));
      }
    }
  }

  SECTION("return to the exact cross-section")
  {
    const auto geometry = generateWedge({{512, 0, 0, 2}, {512, 0, 0, 0}}) | kdl::value();
    checkGeometry(geometry, wedge);
    CHECK(geometry.stations.back() == translated(wedge, {1024, 0, 0}));
  }

  SECTION("settle on upright sides if they are close")
  {
    // The side of the wedge is 27 degrees off upright, the second level leans by 30.
    const auto geometry = generateWedge({{1024, 0, 0, 2}}) | kdl::value();
    const auto& end = geometry.stations.back();
    CHECK(end[1].y() != end[2].y());
    CHECK(end[0].y() == end[2].y());
  }
}

TEST_CASE("SurfRamp accepts every combination of levels for common ramps")
{
  // The sides of climbing turns are folded, by very little if the slope is low. Building
  // brushes from such planes used to fail at random.
  const auto profile = GENERATE(wedge, rightTriangle);
  const auto turn = GENERATE(-2, -1, 1, 2);
  const auto size = GENERATE(512, 2048);
  for (int from = -SurfRampPiece::maxSlope; from <= SurfRampPiece::maxSlope; ++from)
  {
    for (int to = -SurfRampPiece::maxSlope; to <= SurfRampPiece::maxSlope; ++to)
    {
      CAPTURE(turn, size, from, to);
      const auto geometry =
        generate({{size, turn, to, 0}}, {}, profile, {1, 0, 0}, surfRampSlope(from));
      INFO(message(geometry));
      CHECK(geometry.is_success());
    }
  }
}

TEST_CASE("SurfRamp starts from any upright end face")
{
  SECTION("away from the grid")
  {
    const auto offset = vm::vec3d{2816.3, -1350.7, 128.9};
    const auto profile = translated(wedge, offset);
    const auto geometry = generate({{1024, 2}, {512}}, {}, profile) | kdl::value();
    checkGeometry(geometry, profile);
  }

  SECTION("in any direction")
  {
    const auto degrees = GENERATE(0.0, 17.0, 45.0, 90.0, 135.0, 180.0, 211.0, 270.0);
    CAPTURE(degrees);
    const auto c = std::cos(vm::to_radians(degrees));
    const auto s = std::sin(vm::to_radians(degrees));
    auto profile = wedge;
    for (auto& point : profile)
    {
      point = {-s * point.y(), c * point.y(), point.z()};
    }
    const auto normal = vm::vec3d{c, s, 0};
    const auto geometry =
      generate({{1024}, {512, 1, 2}}, {}, profile, normal) | kdl::value();
    checkGeometry(geometry, profile);
    const auto travel = geometry.stations[1][0] - geometry.stations[0][0];
    CHECK(vm::dot(vm::normalize(travel), normal) > 0.9999);
  }

  SECTION("tilted, which it brings upright on a grid line")
  {
    // The end of a ramp that climbs by 1/2, cut at a right angle.
    auto profile = wedge;
    for (auto& point : profile)
    {
      point = point + vm::vec3d{3.0 - point.z() / 2.0, 0, 0};
    }
    const auto normal = vm::normalize(vm::vec3d{2, 0, 1});
    const auto geometry =
      generate({{512, 0, 3}}, {}, profile, normal, 0.5) | kdl::value();
    checkGeometry(geometry, profile);
    for (const auto& point : geometry.stations[1])
    {
      CHECK(isMultiple(point.x(), 16.0));
    }
  }

  SECTION("with either winding")
  {
    auto profile = wedge;
    std::ranges::reverse(profile);
    checkGeometry(generate({{512, 1, 1, 1}}, {}, profile) | kdl::value(), profile);
  }
}

TEST_CASE("SurfRamp refusals")
{
  const auto nan = std::numeric_limits<double>::quiet_NaN();
  SECTION("unknown pieces")
  {
    CHECK(generate({}).is_error());
    CHECK(generate({{0}}).is_error());
    CHECK(generate({{-512}}).is_error());
    CHECK(generate({{512, 3}}).is_error());
    CHECK(generate({{512, 0, 5}}).is_error());
    CHECK(generate({{512, 0, 0, -4}}).is_error());
    CHECK(generate(std::vector<SurfRampPiece>(65)).is_error());
  }

  SECTION("bad end faces")
  {
    const auto start = [&](const auto& profile, const vm::vec3d& normal) {
      return generate({{}}, {}, profile, normal);
    };
    CHECK(start(rectangle, {0, 0, 0}).is_error());
    CHECK(start(rectangle, {nan, 0, 0}).is_error());
    CHECK(start(rectangle, {0, 1, 0}).is_error());
    CHECK(start(rectangle, {0, 0, 1}).is_error());
    CHECK(generate({{}}, {}, rectangle, {1, 0, 0}, nan).is_error());
    auto profile = rectangle;
    profile[0] = profile[1];
    CHECK(start(profile, {1, 0, 0}).is_error());
    profile = rectangle;
    profile[0] = profile[0] + vm::vec3d{1, 0, 0};
    CHECK(start(profile, {1, 0, 0}).is_error());
    profile = rectangle;
    profile[0] = {nan, 0, 0};
    CHECK(start(profile, {1, 0, 0}).is_error());
    profile = rectangle;
    std::swap(profile[1], profile[2]);
    CHECK(start(profile, {1, 0, 0}).is_error());
    CHECK(start(std::vector<vm::vec3d>{{0, 0, 0}, {0, 1, 0}}, {1, 0, 0}).is_error());
    CHECK(start(std::vector<vm::vec3d>(33), {1, 0, 0}).is_error());
  }

  SECTION("leaving the map")
  {
    const auto pieces = std::vector<SurfRampPiece>(20, SurfRampPiece{2048});
    const auto result = generateWedge(pieces);
    REQUIRE(result.is_error());
    CHECK(message(result) == "The ramp leaves the map here.");
  }

  SECTION("running into itself")
  {
    const auto result = generateWedge({{1024, 2}, {512, 2}, {512, 2}, {1024}});
    REQUIRE(result.is_error());
    CHECK(message(result) == "The ramp runs into itself here.");
  }
}

TEST_CASE("surfRampSeed reads the slope of the ramp it continues")
{
  const auto level = GENERATE(-4, -2, 0, 1, 3);
  const auto turn = GENERATE(-1, 0, 2);
  CAPTURE(level, turn);
  const auto geometry =
    generateWedge({{1024, 0, level}, {1024, turn, level}}) | kdl::value();
  const auto& last = geometry.brushes.back();
  const auto forward = turn == 0   ? vm::vec3d{1, 0, 0}
                       : turn == 2 ? vm::vec3d{0, 1, 0}
                                   : vm::normalize(vm::vec3d{1, -1, 0});
  const auto end = std::ranges::find_if(last.faces(), [&](const auto& face) {
    return vm::is_equal(face.normal(), forward, 1e-6);
  });
  REQUIRE(end != last.faces().end());

  const auto seed = surfRampSeed(last, size_t(end - last.faces().begin())) | kdl::value();
  CHECK(seed.profile.size() == 3);
  CHECK(nearestSurfRampSlopeLevel(seed.slope) == level);
  CHECK(std::abs(seed.slope - surfRampSlope(level)) < 0.01);

  const auto bottom = std::ranges::find_if(
    last.faces(), [](const auto& face) { return face.normal().z() < -0.9; });
  if (bottom != last.faces().end())
  {
    CHECK(surfRampSeed(last, size_t(bottom - last.faces().begin())).is_error());
  }
}

TEST_CASE("SurfRamp turns two triangle ends as one wedge")
{
  const auto left = solidBefore({wedge[0], {0, 0, 0}, wedge[2]});
  const auto right = solidBefore({{0, 0, 0}, wedge[1], wedge[2]});
  const auto normal = vm::vec3d{1, 0, 0};
  const auto ends = std::vector<SurfRampSource>{
    {left, *left.findFace(normal)}, {right, *right.findFace(normal)}};
  const auto joined = surfRampSeed(ends) | kdl::value();
  REQUIRE(joined.profile.size() == wedge.size());
  const auto pieces = std::vector<SurfRampPiece>{{1024, 2, 1, -1}};
  const auto whole = generateWedge(pieces) | kdl::value();
  auto turn =
    generate(pieces, {}, joined.profile, joined.normal, joined.slope) | kdl::value();
  REQUIRE(turn.brushes.size() == whole.brushes.size());
  for (size_t i = 0; i < turn.brushes.size(); ++i)
  {
    CHECK(hasCap(turn.brushes[i], whole.stations[i]));
    CHECK(hasCap(turn.brushes[i], whole.stations[i + 1]));
  }
  CHECK(textureSurfRamp(turn, ends, {.pinstripe = true}).is_success());
}

TEST_CASE("SurfRamp joins tiled end faces, including a partial shared edge")
{
  const auto builder = BrushBuilder{MapFormat::SourceVMF, bounds};
  const auto box =
    [&](
      const double y, const double z, const double height, const std::string& material) {
      return builder.createCuboid(
               vm::bbox3d{{-64, y, z}, {0, y + 32, z + height}}, material)
             | kdl::value();
    };
  const auto left = box(-32, 0, 64, "dev/left");
  const auto bottom = box(0, 0, 32, "dev/bottom");
  const auto top = box(0, 32, 32, "dev/top");
  const auto end = [](const Brush& brush) {
    return SurfRampSource{brush, *brush.findFace(vm::vec3d{1, 0, 0})};
  };
  const auto ends = std::vector<SurfRampSource>{end(left), end(top), end(bottom)};
  const auto joined = surfRampSeed(ends);
  INFO(message(joined));
  REQUIRE(joined.is_success());
  const auto& seed = joined.value();
  REQUIRE(seed.profile.size() == 4);
  const auto options = SurfRampOptions{.pinstripe = true};
  auto route = generate({{256}}, options, seed.profile, seed.normal) | kdl::value();
  REQUIRE(route.brushes.size() == 1);
  auto& brush = route.brushes.front();
  CHECK(hasCap(brush, {{0, -32, 0}, {0, 32, 0}, {0, 32, 64}, {0, -32, 64}}));
  const auto textured = textureSurfRamp(route, ends, options);
  INFO(message(textured));
  REQUIRE(textured.is_success());
  CHECK(brush.face(*brush.findFace(vm::vec3d{0, 1, 0})).materialName() == "dev/top");
  CHECK(brush.face(*brush.findFace(vm::vec3d{0, -1, 0})).materialName() == "dev/left");
  CHECK(brush.face(*brush.findFace(vm::vec3d{0, 0, 1})).materialName() == "dev/left");
  CHECK(brush.face(*brush.findFace(vm::vec3d{1, 0, 0})).materialName() == "dev/left");

  auto turn =
    generate({{1024, 1, 1, 1}}, options, seed.profile, seed.normal) | kdl::value();
  checkGeometry(turn, seed.profile);
  REQUIRE(textureSurfRamp(turn, ends, options).is_success());
  const auto first = turn.brushes.front();
  overlapSurfRampSeams(turn, nullptr, bounds);
  CHECK(turn.brushes.front() == first);

  const auto gap = box(1, 0, 64, "dev/gap");
  const auto corner = box(0, 64, 32, "dev/corner");
  const auto overlap = box(-16, 0, 64, "dev/overlap");
  CHECK(surfRampSeed({end(left), end(gap)}).is_error());
  CHECK(surfRampSeed({end(left), end(corner)}).is_error());
  CHECK(surfRampSeed({end(left), end(overlap)}).is_error());
  CHECK(surfRampSeed({end(left), end(bottom)}).is_error()); // L shape
  CHECK(surfRampSeed({end(left), end(left)}).is_error());
  CHECK(surfRampSeed({end(left), {top, *top.findFace(vm::vec3d{0, 1, 0})}}).is_error());

  const auto west = box(-32, 0, 96, "dev/west");
  const auto east = box(32, 0, 96, "dev/east");
  CHECK(surfRampSeed({end(west), end(bottom), end(east), end(corner)}).is_error());
  CHECK(surfRampSeed({end(west), end(bottom), end(east), end(corner), end(top)})
          .is_success());
}

TEST_CASE("overlapSurfRampSeams")
{
  const auto seed = solidBefore(wedge);

  SECTION("hides the ends of brushes that rise towards the player")
  {
    const auto pieces = GENERATE(
      std::vector<SurfRampPiece>{{1024, 2}},
      std::vector<SurfRampPiece>{{1024, 0, 2}},
      std::vector<SurfRampPiece>{{1024, -1, -2, 1}, {512, 2, 0, 0}});
    const auto plain = generateWedge(pieces) | kdl::value();
    auto geometry = plain;
    overlapSurfRampSeams(geometry, &seed, bounds);
    REQUIRE(geometry.brushes.size() == plain.brushes.size());
    CHECK(geometry.stations == plain.stations);

    const auto inside =
      [](const Brush& brush, const vm::vec3d& point, const double tolerance) {
        return std::ranges::all_of(brush.faces(), [&](const auto& face) {
          return face.boundary().point_distance(point) <= tolerance;
        });
      };
    auto changed = false;
    for (size_t i = 0; i < geometry.brushes.size(); ++i)
    {
      const auto& brush = geometry.brushes[i];
      const auto& before = i == 0 ? seed : plain.brushes[i - 1];
      CHECK(brush.closed());
      CHECK(brush.fullySpecified());
      changed |= brush != plain.brushes[i];
      for (const auto& vertex : brush.vertexPositions())
      {
        // It only grows into the brush before it, so no surface moves.
        CHECK((inside(plain.brushes[i], vertex, 0.002) || inside(before, vertex, 0.002)));
      }
      for (const auto& vertex : plain.brushes[i].vertexPositions())
      {
        CHECK(inside(brush, vertex, SurfRampOptions::geometryEpsilon));
      }
    }
    CHECK(changed);
  }

  SECTION("leaves straight and falling ramps alone")
  {
    const auto profile =
      std::vector<vm::vec3d>{{0, -128, 0}, {0, 128, 0}, {0, 128, 256}, {0, -128, 256}};
    const auto plain = generate({{512}, {1024, 0, -2}}, {}, profile) | kdl::value();
    auto geometry = plain;
    const auto prior = solidBefore(profile);
    overlapSurfRampSeams(geometry, &prior, bounds);
    CHECK(geometry.brushes == plain.brushes);
  }

  SECTION("keeps textures and lightmap scales")
  {
    auto geometry = generateWedge({{1024, 2}}) | kdl::value();
    for (auto& brush : geometry.brushes)
    {
      for (auto& face : brush.faces())
      {
        if (face.normal().z() > 0.1)
        {
          face.setMaterialName("dev/surf");
          face.setSourceLightmapScale(32);
          REQUIRE(
            face.setUvAttributes({{7.0f, -3.0f}, {0.5f, 0.25f}, 0.0f}).is_success());
        }
      }
    }
    const auto plain = geometry;
    overlapSurfRampSeams(geometry, &seed, bounds);
    for (size_t i = 0; i < plain.brushes.size(); ++i)
    {
      for (const auto& face : plain.brushes[i].faces())
      {
        if (face.materialName() == "dev/surf")
        {
          // The visible sides still end where they meet their neighbours.
          const auto& brush = geometry.brushes[i];
          const auto index =
            brush.findFace(face.polygon(), SurfRampOptions::geometryEpsilon);
          REQUIRE(index);
          CHECK(brush.face(*index).materialName() == "dev/surf");
          CHECK(brush.face(*index).sourceLightmapScale() == 32);
          CHECK(brush.face(*index).uvAttributes() == face.uvAttributes());
          CHECK(
            brush.face(*index).takeUvCoordSystemSnapshot()
            == face.takeUvCoordSystemSnapshot());
        }
      }
    }
  }
}

TEST_CASE("SurfRamp pinstripes continue the seed's translated rotated and mirrored UVs")
{
  const auto overrideMaterial = GENERATE(false, true);
  const auto bank = GENERATE(0, 1);
  auto profile = rectangle;
  for (auto& p : profile)
  {
    p = p + vm::vec3d{2816, -1350, 128};
  }
  auto before = profile;
  for (auto& p : before)
  {
    p[0] -= 64;
  }
  auto seed = (generate({{64}}, {}, before) | kdl::value()).brushes.front();
  const auto end = *seed.findFace(vm::vec3d{1, 0, 0});
  auto& top = seed.face(*seed.findFace(vm::vec3d{0, 0, 1}));
  top.setMaterialName("dev/stripe");
  REQUIRE(top.setUvAttributes({{47.5f, -13.25f}, {-0.5f, 0.25f}, 90.0f}).is_success());
  // Explicit skew as well as signed scales. Both U and V advance along travel.
  top.restoreUvCoordSystemSnapshot({{0.6, 0.8, 0}, {0.8, -0.4, 0}});
  const auto options =
    SurfRampOptions{.keepProfileMaterials = !overrideMaterial, .pinstripe = true};
  CAPTURE(bank, overrideMaterial);
  auto generated = generate({{128}, {512, 1, 0, bank}}, options, profile);
  INFO((generated.is_error() ? std::get<Error>(generated.error()).msg : ""));
  REQUIRE(generated.is_success());
  auto route = std::move(generated).value();
  const auto textured = textureSurfRamp(route, {{seed, end}}, options);
  INFO((textured.is_error() ? std::get<Error>(textured.error()).msg : ""));
  REQUIRE(textured.is_success());
  const auto& first = route.brushes.front();
  const auto& straight = first.face(*first.findFace(vm::vec3d{0, 0, 1}));
  CHECK(
    straight.materialName() == (overrideMaterial ? "tools/toolsnodraw" : "dev/stripe"));
  // At both ends of the first straight panel the original world projection
  // must agree, including the texel phase far from the origin.
  for (const auto& p : straight.vertexPositions())
  {
    CHECK(
      vm::is_equal(
        straight.uvCoordSystem().uvCoords(p, vm::vec2f::one()),
        top.uvCoordSystem().uvCoords(p, vm::vec2f::one()),
        0.002f));
  }
  const auto& last = route.brushes.back();
  const auto& start = route.stations.front();
  const auto& stop = route.stations.back();
  const auto midpoint = [](const auto& station) {
    return (station[2] + station[3]) / 2.0;
  };
  auto distance = 0.0;
  for (size_t i = 1; i < route.stations.size(); ++i)
  {
    distance += vm::length(midpoint(route.stations[i]) - midpoint(route.stations[i - 1]));
  }
  const auto expected = top.uvCoordSystem().uvCoords(
    midpoint(start) + vm::vec3d{distance, 0, 0}, vm::vec2f::one());
  auto checked = false;
  for (const auto& face : last.faces())
  {
    const auto points = face.vertexPositions();
    const auto has = [&](const auto& p) {
      return std::ranges::any_of(points, [&](const auto& q) {
        return vm::is_equal(p, q, SurfRampOptions::geometryEpsilon);
      });
    };
    if (has(stop[2]) && has(stop[3]) && !has(stop[0]) && !has(stop[1]))
    {
      CHECK(
        vm::is_equal(
          face.uvCoordSystem().uvCoords(midpoint(stop), vm::vec2f::one()),
          expected,
          0.003f));
      checked = true;
    }
  }
  CHECK(checked);
}

TEST_CASE("SurfRamp pinstripes preserve the profile and both ends of every UV seam")
{
  const auto bank = GENERATE(0, 1);
  const auto profile = GENERATE(rectangle, wedge);
  auto prior = profile;
  for (auto& p : prior)
  {
    p[0] -= 64;
  }
  auto source = generate({{64}}, {}, prior) | kdl::value();
  auto& seed = source.brushes.front();
  const auto end = *seed.findFace(vm::vec3d{1, 0, 0});
  for (size_t f = 0; f < seed.faceCount(); ++f)
  {
    seed.face(f).setMaterialName("dev/side" + std::to_string(f));
  }
  const auto original = seed;
  auto options = SurfRampOptions{.pinstripe = true};
  auto route =
    generate({{512, 1, 0, bank}, {128, 0, 0, bank}}, options, profile) | kdl::value();
  const auto result = textureSurfRamp(route, {{seed, end}}, options);
  INFO((result.is_error() ? std::get<Error>(result.error()).msg : ""));
  REQUIRE(result.is_success());
  CHECK(seed == original);
  const auto texels = [](const BrushFace& face, const vm::vec3d& p) {
    return face.uvCoordSystem().uvCoords(p, vm::vec2f::one());
  };
  auto seams = size_t{0};
  auto seedSeams = size_t{0};
  for (size_t i = 0; i < route.brushes.size(); ++i)
  {
    const auto& brush = route.brushes[i];
    const auto last = i + 1 == route.brushes.size();
    auto hidden = size_t{0};
    for (const auto& face : brush.faces())
    {
      if (face.materialName() == "tools/toolsnodraw")
      {
        ++hidden;
        continue;
      }
      REQUIRE(face.materialName().starts_with("dev/side"));
      CHECK(face.uvAttributes().valid());
      if (face.materialName() == seed.face(end).materialName())
      {
        CHECK(last);
        continue;
      }
      if (i == 0)
      {
        const auto& sourceFace = seed.face(*seed.findFace(face.materialName()));
        for (const auto& p : face.vertexPositions())
        {
          if (vm::abs(p.x()) < SurfRampOptions::geometryEpsilon)
          {
            CHECK(vm::is_equal(texels(face, p), texels(sourceFace, p), 0.002f));
            ++seedSeams;
          }
        }
      }
      // Any two panels of the same strip must agree at every shared vertex,
      // including the diagonal where a bank splits a panel into triangles.
      for (size_t j = i; j <= std::min(i + 1, route.brushes.size() - 1); ++j)
      {
        for (const auto& other : route.brushes[j].faces())
        {
          if (&other == &face || other.materialName() != face.materialName())
          {
            continue;
          }
          for (const auto& p : face.vertexPositions())
          {
            if (std::ranges::any_of(other.vertexPositions(), [&](const auto& q) {
                  return vm::is_equal(p, q, SurfRampOptions::geometryEpsilon);
                }))
            {
              CHECK(vm::is_equal(texels(face, p), texels(other, p), 0.002f));
              ++seams;
            }
          }
        }
      }
    }
    CHECK(hidden == (last ? 1 : 2));
  }
  CHECK(seedSeams >= 2 * profile.size());
  CHECK(seams >= 2 * profile.size() * (route.brushes.size() - 1));
}

TEST_CASE("SurfRamp avoids planes VBSP would snap to an axis")
{
  // VBSP's SnapVector rotates planes that are almost parallel to an axis onto it, and so
  // out of their seams. A surf triangle that heads 30 degrees off the X axis gets there
  // in a turn.
  const auto triangle30 =
    std::vector<vm::vec3d>{{5100, -3174, 1000}, {5000, -3001, 1256}, {5000, -3001, 1000}};
  auto normal = vm::normalize(
    vm::cross(triangle30[1] - triangle30[0], triangle30[2] - triangle30[0]));
  if (normal.x() < 0)
  {
    normal = -normal;
  }
  const auto turn = GENERATE(-2, -1, 1, 2);
  const auto slope = GENERATE(-1, 0, 3);
  CAPTURE(turn, slope);
  const auto geometry =
    generate({{2048, turn, slope}, {512, 0, 0}}, {}, triangle30, normal) | kdl::value();
  checkGeometry(geometry, triangle30);
  for (const auto& brush : geometry.brushes)
  {
    for (const auto& face : brush.faces())
    {
      for (size_t i = 0; i < 3; ++i)
      {
        const auto gap = 1.0 - std::abs(face.normal()[i]);
        CHECK((gap <= 1e-12 || gap >= 2e-5));
      }
    }
  }
}
} // namespace tb::mdl

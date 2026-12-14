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
const auto bounds = vm::bbox3d{16384.0};
const auto rectangle =
  std::vector<vm::vec3d>{{0, -16, -8}, {0, 16, -8}, {0, 16, 8}, {0, -16, 8}};
const auto triangle = std::vector<vm::vec3d>{{0, -16, -8}, {0, 16, -8}, {0, -16, 24}};

auto generate(
  const std::vector<SurfRampSection>& sections,
  const SurfRampOptions& options = {},
  const std::vector<vm::vec3d>& profile = rectangle,
  const vm::vec3d& normal = vm::vec3d{1, 0, 0})
{
  return generateSurfRamp(
    profile,
    normal,
    sections,
    options,
    MapFormat::SourceVMF,
    bounds,
    "tools/toolsnodraw");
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
  REQUIRE(geometry.tangents.size() == geometry.stations.size());
  for (size_t i = 0; i < geometry.brushes.size(); ++i)
  {
    const auto& brush = geometry.brushes[i];
    CHECK(brush.closed());
    CHECK(brush.fullySpecified());
    CHECK(hasCap(brush, geometry.stations[i]));
    CHECK(hasCap(brush, geometry.stations[i + 1]));
    auto volume = 0.0;
    const auto origin = brush.vertexPositions().front();
    for (const auto& face : brush.faces())
    {
      CHECK(face.preservesPlanePrecision());
      CHECK_FALSE(face.sourceDisplacement());
      CHECK_FALSE(face.sourceLightmapScale());
      CHECK(face.lineNumber() == 0);
      CHECK(face.uvAttributes().valid());
      CHECK(face.materialName() == "tools/toolsnodraw");
      const auto p = face.vertexPositions();
      for (size_t j = 1; j + 1 < p.size(); ++j)
      {
        volume +=
          vm::dot(p[0] - origin, vm::cross(p[j] - origin, p[j + 1] - origin)) / 6.0;
      }
    }
    CHECK(std::abs(volume) > 0.0001);
  }
}
} // namespace

TEST_CASE("SurfRamp tiny signed steering preserves its requested axis")
{
  const auto angle = GENERATE(-1e-9, 1e-9);
  const auto pitch = GENERATE(false, true);
  const auto theta = angle * std::acos(-1.0) / 180.0;
  auto result = generate({SurfRampSection{256, pitch ? 0.0 : angle,
    pitch ? angle : 0.0, 0}});
  REQUIRE(result.is_success());
  const auto& tangent = result.value().tangents.back();
  CHECK(std::abs(tangent[pitch ? 2 : 1] - std::sin(theta)) < 1e-16);
  CHECK(std::abs(tangent[pitch ? 1 : 2]) < 1e-16);
  CHECK(std::abs(tangent.x() - std::cos(theta)) < 1e-16);
}

TEST_CASE("SurfRamp circular yaw and pitch")
{
  const auto angle = GENERATE(-45.0, 22.5, 45.0, 90.0, 135.0, 180.0);
  const auto usePitch = GENERATE(false, true);
  const auto useTriangle = GENERATE(false, true);
  const auto& profile = useTriangle ? triangle : rectangle;
  const auto sections = std::vector<SurfRampSection>{
    {1024, usePitch ? 0.0 : angle, usePitch ? angle : 0.0, 0}};
  auto result = generate(sections, {}, profile);
  INFO((result.is_error() ? std::get<Error>(result | kdl::error()).msg : ""));
  REQUIRE(result.is_success());
  const auto geometry = std::move(result) | kdl::value();
  checkGeometry(geometry, profile);
  const auto theta = angle * std::acos(-1.0) / 180.0;
  const auto& tangent = geometry.tangents.back();
  CHECK(std::abs(tangent[0] - std::cos(theta)) < 1e-8);
  CHECK(std::abs(tangent[usePitch ? 2 : 1] - std::sin(theta)) < 1e-8);
  // Rectangle center is zero: the route follows an arc, not a rotated straight cap.
  if (!useTriangle)
  {
    auto c = vm::vec3d{};
    for (const auto& p : geometry.stations.back())
    {
      c = c + p / 4.0;
    }
    CHECK(std::abs(c[0] - 1024.0 * std::sin(theta) / theta) < 1e-7);
    CHECK(
      std::abs(c[usePitch ? 2 : 1] - 1024.0 * (1.0 - std::cos(theta)) / theta) < 1e-7);
  }
}

TEST_CASE("SurfRamp straight bank combined and accumulated sections")
{
  const auto sections = GENERATE(
    std::vector<SurfRampSection>{{256, 0, 0, 0}},
    std::vector<SurfRampSection>{{512, 0, 0, 45}},
    std::vector<SurfRampSection>{{512, 22.5, -30, 25}},
    std::vector<SurfRampSection>{
      {512, 45, 0, 15}, {384, -22.5, 15, -30}, {256, 0, -15, 5}});
  auto first = generate(sections);
  auto second = generate(sections);
  REQUIRE(first.is_success());
  REQUIRE(second.is_success());
  const auto a = std::move(first) | kdl::value();
  const auto b = std::move(second) | kdl::value();
  checkGeometry(a, rectangle);
  CHECK(a.stations == b.stations);
  CHECK(a.tangents == b.tangents);
  CHECK(a.sectionEndStations.size() == sections.size());
  for (size_t i = 0; i < a.brushes.size(); ++i)
  {
    CHECK(a.brushes[i].vertexPositions() == b.brushes[i].vertexPositions());
  }
}

TEST_CASE("SurfRamp offset rotated and vertical seeds")
{
  const auto vertical = GENERATE(false, true);
  auto seed = rectangle;
  const auto n = vertical ? vm::vec3d{0, 0, 1} : vm::vec3d{0.6, 0.8, 0};
  for (auto& p : seed)
  {
    p = vertical ? vm::vec3d{p[1] + 10.25, p[2] - 30.5, 42.125}
                 : vm::vec3d{-0.8 * p[1] + 10.25, 0.6 * p[1] - 30.5, p[2] + 42.125};
  }
  auto result = generate({{512, 30, 20, -15}}, {}, seed, n);
  INFO((result.is_error() ? std::get<Error>(result | kdl::error()).msg : ""));
  REQUIRE(result.is_success());
  checkGeometry(std::move(result) | kdl::value(), seed);
}

TEST_CASE("SurfRamp integer shared caps preserve noninteger seed")
{
  auto options = SurfRampOptions{};
  options.snapToIntegers = true;
  auto seed = rectangle;
  for (auto& p : seed)
  {
    p = p + vm::vec3d{0.25, 0.25, 0.25};
  }
  auto result = generate({{256, 0, 0, 0}, {256, 0, 0, 0}}, options, seed);
  INFO((result.is_error() ? std::get<Error>(result | kdl::error()).msg : ""));
  REQUIRE(result.is_success());
  const auto geometry = std::move(result) | kdl::value();
  checkGeometry(geometry, seed);
  for (size_t i = 1; i < geometry.stations.size(); ++i)
  {
    for (const auto& p : geometry.stations[i])
    {
      for (size_t j = 0; j < 3; ++j)
      {
        CHECK(p[j] == std::round(p[j]));
      }
    }
  }
}

TEST_CASE("SurfRamp bank is independent of travel steering")
{
  const auto geometry = generate({{512, 0, 0, 45}}) | kdl::value();
  CHECK(geometry.tangents.back() == vm::vec3d{1, 0, 0});
  const auto c = std::sqrt(0.5);
  const auto& point = geometry.stations.back()[0];
  CHECK(std::abs(point[0] - 512) < 1e-8);
  CHECK(std::abs(point[1] - (-16 * c + 8 * c)) < 1e-8);
  CHECK(std::abs(point[2] - (-16 * c - 8 * c)) < 1e-8);
}

TEST_CASE("SurfRamp reversed winding and accumulated endpoints")
{
  auto reversed = triangle;
  std::reverse(reversed.begin(), reversed.end());
  auto result = generate({{512, -45, -20, -30}}, {}, reversed);
  REQUIRE(result.is_success());
  checkGeometry(std::move(result) | kdl::value(), reversed);
  const auto first = generate({{512, 45, 10, 20}}) | kdl::value();
  const auto both = generate({{512, 45, 10, 20}, {256, -30, -10, -5}}) | kdl::value();
  const auto end = both.sectionEndStations[0];
  CHECK(both.stations[end] == first.stations.back());
  CHECK(both.tangents[end] == first.tangents.back());
  CHECK(both.stations.back() != first.stations.back());
}

TEST_CASE("SurfRamp invalid input and whole-result refusals")
{
  const auto nan = std::numeric_limits<double>::quiet_NaN();
  const auto inf = std::numeric_limits<double>::infinity();
  SECTION("bad lengths and angles")
  {
    for (const auto length : {0.0, -1.0, 1e-9, nan, inf})
    {
      CHECK(generate({{length, 0, 0, 0}}).is_error());
    }
    CHECK(generate({{512, nan, 0, 0}}).is_error());
    CHECK(generate({{512, 0, inf, 0}}).is_error());
    CHECK(generate({{512, 0, 0, nan}}).is_error());
    CHECK(generate({}).is_error());
  }
  SECTION("bad profile and normals")
  {
    CHECK(generate({{}}, {}, rectangle, {0, 0, 0}).is_error());
    CHECK(generate({{}}, {}, rectangle, {nan, 0, 0}).is_error());
    CHECK(generate({{}}, {}, rectangle, {0, 1, 0}).is_error());
    auto seed = rectangle;
    seed[0] = seed[1];
    CHECK(generate({{}}, {}, seed).is_error());
    seed = rectangle;
    seed[0] = seed[0] + vm::vec3d{1, 0, 0};
    CHECK(generate({{}}, {}, seed).is_error());
    seed = rectangle;
    seed[0] = {nan, 0, 0};
    CHECK(generate({{}}, {}, seed).is_error());
    seed = rectangle;
    std::swap(seed[1], seed[2]);
    CHECK(generate({{}}, {}, seed).is_error());
    CHECK(generate({{}}, {}, {{0, 0, 0}, {0, 1, 0}}).is_error());
    CHECK(generate({{}}, {}, std::vector<vm::vec3d>(33)).is_error());
  }
  SECTION("bounds budgets and options")
  {
    CHECK(generate({{100000, 0, 0, 0}}).is_error());
    CHECK(generate(std::vector<SurfRampSection>(65)).is_error());
    auto options = SurfRampOptions{};
    options.maxBrushes = 2;
    CHECK(generate({{512, 90, 0, 0}}, options).is_error());
    CHECK(generate({{}}, options).is_success()); // Straight is one cell.
    options.maxBrushes = 1025;
    CHECK(generate({{}}, options).is_error());
    options = {};
    options.maxAngle = nan;
    CHECK(generate({{}}, options).is_error());
    options = {};
    options.maxSegmentLength = 0;
    CHECK(generate({{}}, options).is_error());
    CHECK(generateSurfRamp(
            rectangle, {1, 0, 0}, {{}}, {}, MapFormat::SourceVMF, vm::bbox3d{16}, "test")
            .is_error());
  }
  SECTION("tight folds and closed loop overlap")
  {
    CHECK(generate({{16, 180, 0, 0}}).is_error());
    CHECK(generate({{2048, 360, 0, 0}}).is_error());
    // Earlier valid cells must not be returned when a later section folds.
    CHECK(generate({{256, 0, 0, 0}, {16, 180, 0, 0}}).is_error());
  }
  SECTION("rounding collapse and nonplanarity")
  {
    auto options = SurfRampOptions{};
    options.snapToIntegers = true;
    CHECK(generate({{128, 0, 0, 0}}, options, {{0, 0, 0}, {0, 0.1, 0}, {0, 0, 0.1}})
            .is_error());
    CHECK(generate({{512, 22.5, 30, 25}}, options).is_error());
  }
}
TEST_CASE("SurfRamp straight sections are single cells")
{
  const auto options = SurfRampOptions{.maxSegmentLength = 32.0};
  const auto geometry =
    generate({{1024, 0, 0, 0}, {512, 45, 0, 0}, {768, 0, 0, 0}}, options) | kdl::value();
  checkGeometry(geometry, rectangle);
  REQUIRE(geometry.sectionEndStations.size() == 3);
  CHECK(geometry.sectionEndStations[0] == 1);
  // The curve keeps its length/angle sampling; only straight runs collapse.
  CHECK(geometry.sectionEndStations[1] - geometry.sectionEndStations[0] == 16);
  CHECK(geometry.sectionEndStations[2] - geometry.sectionEndStations[1] == 1);
  CHECK(geometry.brushes.size() == 18);
}

TEST_CASE("SurfRamp merges adjacent straight runs before sampling and budgeting")
{
  auto options = SurfRampOptions{.maxBrushes = 1};
  auto route = generate({{128}, {256}, {512}}, options) | kdl::value();
  checkGeometry(route, rectangle);
  REQUIRE(route.brushes.size() == 1);
  CHECK(route.sectionEndStations == std::vector<size_t>{1, 1, 1});
  CHECK(route.stations.back()[0] == rectangle[0] + vm::vec3d{896, 0, 0});
  CHECK(generate({{128}, {0}, {512}}, options).is_error());
  options.maxBrushes = 3;
  route = generate({{128}, {128}, {64, 5}, {100}, {24}}, options) | kdl::value();
  CHECK(route.sectionEndStations == std::vector<size_t>{1, 1, 2, 3, 3});
  CHECK(route.brushes.size() == 3);
}

TEST_CASE("SurfRamp pinstripes continue the seed's translated rotated and mirrored UVs")
{
  const auto overrideMaterial = GENERATE(false, true);
  const auto bank = GENERATE(0.0, 20.0);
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
  const auto options = SurfRampOptions{
    .maxAngle = 10.0, .keepProfileMaterials = !overrideMaterial, .pinstripe = true};
  CAPTURE(bank, overrideMaterial);
  auto generated = generate({{96}, {512, 60, 0, bank}}, options, profile);
  INFO((generated.is_error() ? std::get<Error>(generated.error()).msg : ""));
  REQUIRE(generated.is_success());
  auto route = std::move(generated).value();
  const auto textured = textureSurfRamp(route, seed, end, options);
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
  const auto bank = GENERATE(0.0, 20.0);
  const auto profile = GENERATE(rectangle, triangle);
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
  auto route = generate({{512, 60, 0, bank}, {128}}, options, profile) | kdl::value();
  const auto result = textureSurfRamp(route, seed, end, options);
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
  // An on-grid surf triangle heading 30 degrees off X. Turning it 90 degrees with
  // the default 18 cells puts a seam 0.03 degrees off the Y axis, which VBSP's
  // SnapVector would rotate onto the axis and out of its seam.
  const auto triangle30 =
    std::vector<vm::vec3d>{{5100, -3174, 1000}, {5000, -3001, 1256}, {5000, -3001, 1000}};
  auto normal = vm::normalize(
    vm::cross(triangle30[1] - triangle30[0], triangle30[2] - triangle30[0]));
  if (normal.x() < 0)
  {
    normal = -normal;
  }
  const auto geometry =
    generate({{2048, 90, 0, 0}}, {}, triangle30, normal) | kdl::value();
  checkGeometry(geometry, triangle30);
  CHECK(geometry.brushes.size() > 18);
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

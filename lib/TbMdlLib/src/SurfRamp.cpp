#include "mdl/SurfRamp.h"

#include "mdl/BrushBuilder.h"
#include "mdl/BrushFace.h"
#include "mdl/BrushGeometry.h"
#include "mdl/MapFormat.h"

#include "kd/reflection_impl.h"
#include "kd/result.h"

#include "vm/intersection.h"
#include "vm/polygon.h"
#include "vm/scalar.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <utility>

namespace tb::mdl
{
kdl_reflect_impl(SurfRampPiece);
kdl_reflect_impl(SurfRampOptions);

namespace
{
constexpr auto epsilon = SurfRampOptions::geometryEpsilon;
constexpr auto noDraw = "tools/toolsnodraw";

// The ordinary model target may use fast-math; reject nonfinite input by bits.
bool finite(const double v)
{
  return (std::bit_cast<uint64_t>(v) & UINT64_C(0x7ff0000000000000))
         != UINT64_C(0x7ff0000000000000);
}

bool finite(const vm::vec3d& v)
{
  return finite(v[0]) && finite(v[1]) && finite(v[2]);
}

double norm(const vm::vec3d& v)
{
  return std::sqrt(vm::dot(v, v));
}

// Ordered strictly convex polygon, no collinear/repeated/omitted hull vertices.
bool validProfile(const std::vector<vm::vec3d>& points, const vm::vec3d& normal)
{
  auto sign = 0.0;
  for (size_t i = 0; i < points.size(); ++i)
  {
    const auto distance = vm::dot(points[i] - points[0], normal);
    if (!finite(points[i]) || !finite(distance) || std::abs(distance) > epsilon)
    {
      return false;
    }
    const auto edge = points[(i + 1) % points.size()] - points[i];
    const auto length = norm(edge);
    if (!finite(length) || length <= epsilon)
    {
      return false;
    }
    for (size_t j = 0; j < points.size(); ++j)
    {
      if (j == i || j == (i + 1) % points.size())
      {
        continue;
      }
      const auto side = vm::dot(vm::cross(edge, points[j] - points[i]), normal) / length;
      if (
        !finite(side) || std::abs(side) <= epsilon || (sign != 0.0 && side * sign <= 0.0))
      {
        return false;
      }
      sign = side > 0.0 ? 1.0 : -1.0;
    }
  }
  return true;
}

bool insideBounds(const vm::vec3d& p, const vm::bbox3d& bounds)
{
  for (size_t i = 0; i < 3; ++i)
  {
    if (p[i] < bounds.min[i] || p[i] > bounds.max[i])
    {
      return false;
    }
  }
  return true;
}

std::optional<size_t> findCap(const Brush& brush, const std::vector<vm::vec3d>& station)
{
  if (const auto face = brush.findFace(vm::polygon3d{station}, epsilon))
  {
    return face;
  }
  auto reversed = station;
  std::reverse(reversed.begin(), reversed.end());
  return brush.findFace(vm::polygon3d{reversed}, epsilon);
}

bool separated(
  const std::vector<vm::vec3d>& a, const std::vector<vm::vec3d>& b, vm::vec3d axis)
{
  const auto length = norm(axis);
  if (length < 1e-10)
  {
    return false;
  }
  axis = axis / length;
  auto amin = std::numeric_limits<double>::max();
  auto amax = -amin;
  auto bmin = amin;
  auto bmax = amax;
  // Subtract a common origin to reduce world-coordinate cancellation.
  for (const auto& p : a)
  {
    const auto d = vm::dot(p - a[0], axis);
    amin = std::min(amin, d);
    amax = std::max(amax, d);
  }
  for (const auto& p : b)
  {
    const auto d = vm::dot(p - a[0], axis);
    bmin = std::min(bmin, d);
    bmax = std::max(bmax, d);
  }
  // Require a positive gap for nonadjacent cells: ambiguous near-contact refuses.
  return amax + epsilon < bmin || bmax + epsilon < amin;
}

bool disjoint(const Brush& a, const Brush& b)
{
  for (size_t i = 0; i < 3; ++i)
  {
    if (
      a.bounds().max[i] + epsilon < b.bounds().min[i]
      || b.bounds().max[i] + epsilon < a.bounds().min[i])
    {
      return true;
    }
  }
  const auto av = a.vertexPositions();
  const auto bv = b.vertexPositions();
  for (const auto& face : a.faces())
  {
    if (separated(av, bv, face.normal()))
    {
      return true;
    }
  }
  for (const auto& face : b.faces())
  {
    if (separated(av, bv, face.normal()))
    {
      return true;
    }
  }
  for (const auto* ae : a.edges())
  {
    for (const auto* be : b.edges())
    {
      if (separated(av, bv, vm::cross(ae->vector(), be->vector())))
      {
        return true;
      }
    }
  }
  return false;
}

// The first eighth of the polygon that every turn follows, in 1/1024 of its radius. It is
// a circle, eased just enough for the corner at 45 degrees to reach 11/16: a turn with a
// radius of 1024 then ends 704 units along both axes. Source reads coordinates as 32 bit
// floats, which hold these fractions exactly.
constexpr auto cornersPerTurnStep = 8;
constexpr auto corners = 8 * cornersPerTurnStep;
constexpr auto polygonScale = 1024.0;
constexpr auto polygon = std::array<std::array<int, 2>, 9>{{
  {1024, 0},
  {1020, 78},
  {1008, 159},
  {987, 244},
  {955, 333},
  {911, 427},
  {854, 522},
  {784, 615},
  {704, 704},
}};
// How far each side counts for a climb. The sides of 45 degrees add up to 3/4.
constexpr auto sideRuns = std::array<int, 8>{76, 79, 85, 92, 101, 107, 112, 116};
constexpr auto runPerTurnStep = 0.75;

// VBSP moves a plane onto an axis if it is within about 0.26 degrees of it, which opens
// the seams it takes part in. Sides and slopes stay clear of that, or exactly on the
// axis.
constexpr auto axisWindow = 0.0055; // radians
constexpr auto flattestSlope = 0.007;
// The sides of a climbing turn are folded. A fold needs some slope to be more than noise.
constexpr auto flattestTurnSlopes = std::array{0.04, 0.06, 0.1, 1.0};

constexpr auto almostUpright = 6.0; // degrees

constexpr auto shortestCell = 32.0;
constexpr auto leadInGrid = 16.0;

int wrapCorner(const int corner)
{
  return ((corner % corners) + corners) % corners;
}

vm::vec2d polygonCorner(const int corner)
{
  const auto index = wrapCorner(corner);
  const auto quadrant = index / 16;
  const auto offset = index % 16;
  const auto& entry = polygon[size_t(offset <= 8 ? offset : 16 - offset)];
  const auto x = double(entry[offset <= 8 ? 0 : 1]) / polygonScale;
  const auto y = double(entry[offset <= 8 ? 1 : 0]) / polygonScale;
  switch (quadrant)
  {
  case 0:
    return {x, y};
  case 1:
    return {-y, x};
  case 2:
    return {-x, -y};
  default:
    return {y, -x};
  }
}

double sideRun(const int side)
{
  const auto offset = wrapCorner(side) % 16;
  return double(sideRuns[size_t(offset < 8 ? offset : 15 - offset)]) / polygonScale;
}

bool nearAxis(const vm::vec2d& direction)
{
  const auto small = std::min(std::abs(direction.x()), std::abs(direction.y()));
  const auto large = std::max(std::abs(direction.x()), std::abs(direction.y()));
  return small != 0.0 && small < axisWindow * large;
}

// The direction of travel, in corners of the polygon. The polygon is turned to fit end
// faces that do not stand at a multiple of 45 degrees.
struct Compass
{
  int heading = 0;
  std::optional<double> rotation;

  vm::vec2d corner(const int index) const
  {
    const auto result = polygonCorner(index);
    if (!rotation)
    {
      return result;
    }
    const auto c = std::cos(*rotation);
    const auto s = std::sin(*rotation);
    auto turned =
      vm::vec2d{c * result.x() - s * result.y(), s * result.x() + c * result.y()};
    if (nearAxis(turned))
    {
      turned[std::abs(turned.x()) < std::abs(turned.y()) ? 0 : 1] = 0.0;
    }
    return turned;
  }
  vm::vec2d forward(const int at) const { return corner(at); }
  vm::vec2d left(const int at) const { return corner(at + corners / 4); }
};

Compass compassFor(const vm::vec2d& direction)
{
  const auto angle = std::atan2(direction.y(), direction.x());
  const auto steps = std::round(angle / (vm::Cd::pi() / 4.0));
  return std::abs(angle - steps * vm::Cd::pi() / 4.0) < 1e-4
           ? Compass{wrapCorner(int(steps) * cornersPerTurnStep), std::nullopt}
           : Compass{0, angle};
}

// The cross-section, as offsets to the left of the route and heights above it.
using Profile = std::vector<vm::vec2d>;

struct ProfileShape
{
  Profile upright;
  vm::vec2d pivot;
  bool wholeUnits = false;

  // The angle of a bank level. A side that would lean almost upright then stands upright:
  // otherwise it would be folded by next to nothing wherever the ramp climbs in a turn.
  double angle(const int level) const
  {
    const auto wanted = surfRampBank(level);
    auto result = wanted;
    auto nearest = level == 0 ? 0.0 : almostUpright;
    for (size_t i = 0; i < upright.size(); ++i)
    {
      const auto side = upright[(i + 1) % upright.size()] - upright[i];
      // The angle that is left until the side is upright, from -90 to 90 degrees.
      const auto left = vm::to_degrees(std::atan(side.x() / side.y()));
      for (const auto candidate : {left, left - 180.0, left + 180.0})
      {
        if (side.y() != 0.0 && std::abs(candidate - wanted) < nearest)
        {
          nearest = std::abs(candidate - wanted);
          result = candidate;
        }
      }
    }
    return result;
  }

  Profile leaning(const double degrees) const
  {
    const auto c = std::cos(vm::to_radians(degrees));
    const auto s = std::sin(vm::to_radians(degrees));
    auto result = upright;
    for (auto& point : result)
    {
      const auto offset = point - pivot;
      point =
        pivot
        + vm::vec2d{c * offset.x() - s * offset.y(), s * offset.x() + c * offset.y()};
    }
    return result;
  }

  // The shape that a bank level settles at.
  Profile atLevel(const int level) const
  {
    auto result = level == 0 ? upright : leaning(angle(level));
    if (level != 0)
    {
      for (size_t i = 0; i < result.size(); ++i)
      {
        auto& next = result[(i + 1) % result.size()];
        if (std::abs(next.x() - result[i].x()) < epsilon)
        {
          next[0] = result[i].x();
        }
      }
    }
    if (level != 0 && wholeUnits)
    {
      for (auto& point : result)
      {
        point = {std::round(point.x()), std::round(point.y())};
      }
    }
    return result;
  }

  // Rolls at an even rate, and blends in the rounding of the levels at both ends.
  Profile between(const int from, const int to, const double t) const
  {
    if (from == to || t <= 0.0)
    {
      return atLevel(from);
    }
    if (t >= 1.0)
    {
      return atLevel(to);
    }
    const auto a = angle(from);
    const auto b = angle(to);
    auto result = leaning(a + (b - a) * t);
    const auto first = atLevel(from);
    const auto last = atLevel(to);
    const auto exactFirst = leaning(a);
    const auto exactLast = leaning(b);
    for (size_t i = 0; i < result.size(); ++i)
    {
      result[i] =
        result[i] + (first[i] - exactFirst[i]) * (1.0 - t) + (last[i] - exactLast[i]) * t;
    }
    return result;
  }
};

ProfileShape shapeFor(Profile upright)
{
  auto low = upright.front();
  auto high = upright.front();
  auto shortest = std::numeric_limits<double>::max();
  for (size_t i = 0; i < upright.size(); ++i)
  {
    low = vm::min(low, upright[i]);
    high = vm::max(high, upright[i]);
    shortest =
      std::min(shortest, vm::length(upright[(i + 1) % upright.size()] - upright[i]));
  }
  const auto middle = (low + high) / 2.0;
  // Rounding a small or finely rounded profile would distort it.
  return {
    std::move(upright),
    {std::round(middle.x()), std::round(middle.y())},
    shortest >= 32.0};
}

struct Station
{
  std::vector<vm::vec3d> points;
  vm::vec3d forward;
};

struct Cell
{
  Station end;
  // Set for cells that only continue the cross-section in a straight line.
  std::optional<double> prismSlope;
  size_t piece = 0;
  // Whether the end may move up or down a little: it is within a piece whose sides fold.
  bool loose = false;
};

/** Lays out the stations of a route. Knows nothing about brushes. */
class Route
{
  double m_flattestTurnSlope;
  Compass m_compass;
  ProfileShape m_shape;
  vm::vec2d m_position;
  double m_height = 0.0;
  double m_slope = 0.0;
  int m_bank = 0;
  bool m_widened = false;
  std::vector<Cell> m_cells;

public:
  Route(const SurfRampSeed& seed, const double flattestTurnSlope)
    : m_flattestTurnSlope{flattestTurnSlope}
    , m_compass{compassFor(vm::vec2d{seed.normal})}
    , m_slope{seed.slope}
  {
    const auto forward = vm::normalize(m_compass.forward(m_compass.heading));
    const auto left = m_compass.left(m_compass.heading);
    // Carry a tilted end face forward to an upright one, along the ramp it belongs to.
    auto profile = seed.profile;
    const auto tilted = std::abs(seed.normal.z()) > 1e-4 * vm::length(seed.normal);
    if (tilted)
    {
      auto reach = -std::numeric_limits<double>::max();
      for (const auto& point : profile)
      {
        reach = std::max(reach, vm::dot(vm::vec2d{point}, forward));
      }
      // On a diagonal, the grid lines are closer together than on an axis.
      const auto grid =
        leadInGrid * std::max(std::abs(forward.x()), std::abs(forward.y()));
      reach = (std::floor(reach / grid) + 1.0) * grid;
      for (auto& point : profile)
      {
        const auto distance = reach - vm::dot(vm::vec2d{point}, forward);
        point = point + vm::vec3d{forward * distance, seed.slope * distance};
      }
    }

    auto middle = vm::vec2d{0, 0};
    auto low = profile.front();
    auto high = profile.front();
    for (const auto& point : profile)
    {
      low = vm::min(low, point);
      high = vm::max(high, point);
    }
    middle = vm::vec2d{(low + high) / 2.0};
    // Turns move this point by multiples of 16, and all others along with it.
    const auto axis =
      std::abs(left.x()) >= std::abs(left.y()) - 1e-9 ? size_t{0} : size_t{1};
    m_position =
      m_compass.rotation
        ? middle
        : middle
            + left
                * ((std::round(middle[axis] / leadInGrid) * leadInGrid - middle[axis]) / left[axis]);

    auto upright = Profile{};
    for (const auto& point : profile)
    {
      upright.emplace_back(
        vm::dot(vm::vec2d{point} - m_position, left) / vm::dot(left, left), point.z());
    }
    m_shape = shapeFor(std::move(upright));
    // Rise over run is measured in the polygon's units, which are shorter on a diagonal.
    m_slope = levelSlope(m_slope * vm::length(m_compass.forward(m_compass.heading)));
    if (tilted)
    {
      m_cells.push_back({Station{std::move(profile), vm::vec3d{forward, 0}}, m_slope, 0});
    }
  }

  void add(const SurfRampPiece& piece, const size_t index)
  {
    if (piece.turn == 0)
    {
      addStraight(piece, index);
    }
    else
    {
      addTurn(piece, index);
    }
    m_slope = surfRampSlope(piece.slope);
    m_bank = piece.bank;
  }

  bool widened() const { return m_widened; }
  std::vector<Cell>& cells() { return m_cells; }

private:
  static double levelSlope(const double slope)
  {
    const auto level = surfRampSlope(nearestSurfRampSlopeLevel(slope));
    return std::abs(slope - level) < 0.002 || std::abs(slope) < flattestSlope / 2.0
             ? level
             : slope;
  }

  // The slope closest to level, except for those that are.
  static double flattest(const std::vector<double>& slopes)
  {
    auto result = std::numeric_limits<double>::max();
    for (const auto slope : slopes)
    {
      result = slope != 0.0 ? std::min(result, std::abs(slope)) : result;
    }
    return result;
  }

  // Ramps that begin at some odd slope get back to whole units where they bend anyway.
  double heightCorrection(const double rise) const
  {
    const auto end = m_height + m_shape.pivot.y() + rise;
    const auto correction = std::round(end) - end;
    return std::abs(correction) > 1e-6 ? correction : 0.0;
  }

  void addCell(
    const vm::vec2d& position,
    const double height,
    const int heading,
    const Profile& profile,
    const std::optional<double>& prismSlope,
    const size_t piece,
    const bool loose = false)
  {
    const auto left = m_compass.left(heading);
    auto station = Station{{}, vm::vec3d{m_compass.forward(heading), 0}};
    for (const auto& point : profile)
    {
      station.points.emplace_back(position + left * point.x(), point.y() + height);
    }
    m_cells.push_back({std::move(station), prismSlope, piece, loose});
  }

  void addStraight(const SurfRampPiece& piece, const size_t index)
  {
    const auto size = double(piece.size);
    const auto forward = m_compass.forward(m_compass.heading);
    const auto target = surfRampSlope(piece.slope);
    if (target == m_slope && piece.bank == m_bank)
    {
      m_position = m_position + forward * size;
      m_height += m_slope * size;
      addCell(
        m_position, m_height, m_compass.heading, m_shape.atLevel(m_bank), m_slope, index);
      return;
    }

    // Two half cells keep the slope and bank of the neighbouring pieces, so that nothing
    // bends where the pieces meet. Everything between them bends by the same amount.
    const auto slopesOf = [&](const size_t steps) {
      auto result = std::vector<double>{};
      for (size_t i = 0; i <= steps; ++i)
      {
        result.push_back(m_slope + (target - m_slope) * double(i) / double(steps));
      }
      return result;
    };
    const auto lean = std::abs(surfRampBank(piece.bank) - surfRampBank(m_bank));
    const auto wanted =
      std::max({2.0, std::abs(target - m_slope) * 16.0, lean / 2.5 + 1.0});
    const auto most = size_t(size / shortestCell);
    auto steps = std::min(std::bit_ceil(size_t(std::ceil(wanted))), most);
    for (const auto candidate : {steps, steps * 2, steps / 2})
    {
      if (
        candidate >= 2 && candidate <= most
        && flattest(slopesOf(candidate)) >= flattestSlope)
      {
        steps = candidate;
        break;
      }
    }

    auto slopes = slopesOf(steps);
    const auto length = size / double(steps);
    const auto correction =
      heightCorrection(size * (m_slope + target) / 2.0) / (size - length);
    for (size_t i = 0; i <= steps; ++i)
    {
      const auto inner = i > 0 && i < steps;
      const auto distance = inner ? length : length / 2.0;
      m_position = m_position + forward * distance;
      m_height += distance * (slopes[i] + (inner ? correction : 0.0));
      const auto rolled = std::min(1.0, double(i) / double(steps - 1));
      addCell(
        m_position,
        m_height,
        m_compass.heading,
        m_shape.between(m_bank, piece.bank, rolled),
        inner ? std::nullopt : std::optional{slopes[i]},
        index,
        inner && i + 1 < steps && piece.bank != m_bank);
    }
  }

  void addTurn(const SurfRampPiece& piece, const size_t index)
  {
    const auto side = piece.turn > 0 ? 1 : -1;
    const auto count = cornersPerTurnStep * std::abs(piece.turn);
    const auto target = surfRampSlope(piece.slope);

    auto profiles = std::vector<Profile>{};
    auto inside = 0.0;
    for (int i = 0; i <= count; ++i)
    {
      profiles.push_back(m_shape.between(m_bank, piece.bank, double(i) / double(count)));
      for (const auto& point : profiles.back())
      {
        inside = std::max(inside, side * point.x());
      }
    }
    // Keep at least a quarter of the radius on the inside of the turn.
    auto radius = double(piece.size);
    while (inside > 0.75 * radius)
    {
      radius *= 2.0;
      m_widened = true;
    }

    auto stops = std::vector<int>{0};
    const auto heading = m_compass.heading;
    const auto start = m_compass.left(heading);
    const auto left = [&](const int i) { return m_compass.left(heading + side * i); };
    for (int i = 1; i <= count; ++i)
    {
      stops.push_back(i);
      // Only a turned polygon can have a side next to an axis. Join it to its neighbour.
      if (
        m_compass.rotation && stops.size() > 2
        && nearAxis(left(i) - left(stops[stops.size() - 2])))
      {
        stops.erase(stops.end() - 2);
      }
    }

    // Distance along the turn at every corner, for a radius of 1.
    auto distances = std::vector<double>{0.0};
    for (int i = 0; i < count; ++i)
    {
      distances.push_back(
        distances.back() + sideRun(side > 0 ? heading + i : heading - i - 1));
    }
    const auto total = runPerTurnStep * std::abs(piece.turn);
    // Every group of sides climbs at the slope of its middle. That way the rise does not
    // depend on how many groups there are.
    const auto slopesOf = [&](const int groups) {
      auto result = std::vector<double>{};
      const auto size = count / groups;
      for (int i = 0; i < count; ++i)
      {
        const auto first = size_t(i / size * size);
        const auto middle = (distances[first] + distances[first + size_t(size)]) / 2.0;
        result.push_back(m_slope + (target - m_slope) * middle / total);
      }
      return result;
    };
    auto slopes = slopesOf(count);
    for (auto groups = count / 2; groups >= 1 && flattest(slopes) < m_flattestTurnSlope;
         groups /= 2)
    {
      auto candidate = slopesOf(groups);
      if (flattest(candidate) > flattest(slopes))
      {
        slopes = std::move(candidate);
      }
    }

    const auto correction =
      target == m_slope ? 0.0
                        : heightCorrection(radius * total * (m_slope + target) / 2.0);
    auto heights = std::vector<double>{m_height};
    for (size_t i = 0; i < size_t(count); ++i)
    {
      const auto run = distances[i + 1] - distances[i];
      heights.push_back(
        heights.back() + radius * run * slopes[i] + correction * run / total);
    }

    const auto position = [&](const int i) {
      return m_position + (start - left(i)) * (side * radius);
    };
    for (const auto stop : stops)
    {
      if (stop > 0)
      {
        addCell(
          position(stop),
          heights[size_t(stop)],
          heading + side * stop,
          profiles[size_t(stop)],
          std::nullopt,
          index,
          stop < count && (target != 0.0 || m_slope != 0.0 || piece.bank != m_bank));
      }
    }
    m_position = position(count);
    m_height = heights.back();
    m_compass.heading = wrapCorner(heading + side * count);
  }
};

// Every seam is a place where a player can snag, so continue straight runs in one brush.
void joinStraightRuns(std::vector<Cell>& cells, const std::optional<size_t> keepApart)
{
  auto result = std::vector<Cell>{};
  for (auto& cell : cells)
  {
    if (
      !result.empty() && cell.prismSlope && result.back().prismSlope == cell.prismSlope
      && (cell.piece != keepApart || result.back().piece == keepApart))
    {
      result.back() = std::move(cell);
    }
    else
    {
      result.push_back(std::move(cell));
    }
  }
  cells = std::move(result);
}

// Checks that the hull of two stations is a proper brush that keeps both as its ends.
std::optional<Brush> buildCell(
  const Station& first,
  const Station& last,
  const BrushBuilder& builder,
  const std::string& materialName)
{
  auto capNormal =
    vm::cross(last.points[1] - last.points[0], last.points[2] - last.points[0]);
  if (!finite(capNormal) || norm(capNormal) <= epsilon)
  {
    return std::nullopt;
  }
  capNormal = capNormal / norm(capNormal);
  if (!validProfile(last.points, capNormal))
  {
    return std::nullopt;
  }
  auto points = first.points;
  points.insert(points.end(), last.points.begin(), last.points.end());
  auto result = builder.createBrush(points, materialName);
  if (result.is_error())
  {
    return std::nullopt;
  }
  auto brush = std::move(result) | kdl::value();
  if (!brush.closed() || !brush.fullySpecified())
  {
    return std::nullopt;
  }
  const auto firstCap = findCap(brush, first.points);
  const auto lastCap = findCap(brush, last.points);
  if (
    !firstCap || !lastCap || *firstCap == *lastCap
    || vm::dot(brush.face(*firstCap).normal(), first.forward) > -epsilon
    || vm::dot(brush.face(*lastCap).normal(), last.forward) < epsilon)
  {
    return std::nullopt;
  }
  auto volume = 0.0;
  const auto origin = points.front();
  for (const auto& face : brush.faces())
  {
    const auto vertices = face.vertexPositions();
    for (size_t i = 1; i + 1 < vertices.size(); ++i)
    {
      volume +=
        vm::dot(
          vertices[0] - origin, vm::cross(vertices[i] - origin, vertices[i + 1] - origin))
        / 6.0;
    }
  }
  if (!finite(volume) || std::abs(volume) <= epsilon * epsilon * epsilon)
  {
    return std::nullopt;
  }
  return brush;
}

// Turns a route into brushes. Clears fits if it is only the brushes that do not work out.
Result<SurfRampGeometry> buildRoute(
  const SurfRampSeed& seed,
  Route& route,
  const size_t last,
  const bool separateLastPiece,
  const BrushBuilder& builder,
  const vm::bbox3d& worldBounds,
  const std::string& materialName,
  bool& fits)
{
  auto& cells = route.cells();
  joinStraightRuns(cells, separateLastPiece ? std::optional{last} : std::nullopt);
  if (cells.size() > SurfRampOptions::maxBrushes)
  {
    return Error{"The ramp has too many brushes. Build it and continue from its end."};
  }

  auto geometry = SurfRampGeometry{};
  geometry.widened = route.widened();
  geometry.brushes.reserve(cells.size());

  for (const auto& cell : cells)
  {
    for (const auto& point : cell.end.points)
    {
      if (!finite(point) || !insideBounds(point, worldBounds))
      {
        return Error{"The ramp leaves the map here."};
      }
    }
  }

  // Brushes are stored as planes. Where two of them are almost the same, the corners do
  // not always survive that. Then try again with one end of the brush slightly higher or
  // lower.
  constexpr auto maxLift = 8;
  constexpr auto liftOf = [](const size_t choice) {
    const auto lift = double((choice + 1) / 2) / 16.0;
    return choice % 2 == 1 ? lift : -lift;
  };
  constexpr auto maxAttempts = size_t{2000};
  auto choices = std::vector<size_t>(cells.size(), 0);
  auto stations = std::vector<Station>{{seed.profile, seed.normal}};
  for (size_t attempts = 0; stations.size() <= cells.size(); ++attempts)
  {
    const auto i = stations.size() - 1;
    if (choices[i] >= (cells[i].loose ? size_t(2 * maxLift + 1) : size_t{1}))
    {
      choices[i] = 0;
      if (i == 0 || attempts > maxAttempts)
      {
        fits = false;
        return Error{
          "This piece does not fit onto the ramp. Try a larger size, or less slope or "
          "bank."};
      }
      stations.pop_back();
      geometry.brushes.pop_back();
      ++choices[i - 1];
      continue;
    }

    auto station = cells[i].end;
    for (auto& point : station.points)
    {
      point[2] += liftOf(choices[i]);
    }
    auto brush = buildCell(stations.back(), station, builder, materialName);
    if (!brush)
    {
      ++choices[i];
      continue;
    }
    // Neighbours share a full cap and lie on opposite sides of it. All others must keep
    // their distance.
    for (size_t j = 0; j + 1 < i; ++j)
    {
      if (!disjoint(*brush, geometry.brushes[j]))
      {
        return Error{"The ramp runs into itself here."};
      }
    }
    geometry.brushes.push_back(std::move(*brush));
    stations.push_back(std::move(station));
  }

  for (auto& station : stations)
  {
    geometry.stations.push_back(std::move(station.points));
  }
  const auto firstOfLast =
    std::ranges::find_if(cells, [&](const auto& cell) { return cell.piece == last; });
  geometry.lastPiece = size_t(firstOfLast - cells.begin());
  return geometry;
}

// How far brushes reach into the one before them, and how far they stay below its surface
// there. Without the latter, sides that do not bend would overlap in the same plane.
constexpr auto seamOverlap = 4.0;
constexpr auto seamTaper = 0.25;

// The planes of all sides of a brush that touch one of its cross-sections.
std::vector<vm::plane3d> sidesAt(
  const Brush& brush, const std::vector<vm::vec3d>& station, const vm::plane3d& seam)
{
  auto result = std::vector<vm::plane3d>{};
  for (const auto& face : brush.faces())
  {
    const auto vertices = face.vertexPositions();
    const auto onSeam = [&](const auto& p) {
      return std::abs(seam.point_distance(p)) <= epsilon;
    };
    if (
      !std::ranges::all_of(vertices, onSeam)
      && std::ranges::any_of(vertices, [&](const auto& p) {
           return std::ranges::any_of(
             station, [&](const auto& q) { return vm::is_equal(p, q, epsilon); });
         }))
    {
      result.push_back(face.boundary());
    }
  }
  return result;
}

// Whether a surface that faces up rises when the player gets from one brush to the next.
bool bendsUp(
  const std::vector<vm::plane3d>& before,
  const Brush& next,
  const std::vector<vm::vec3d>& station,
  const vm::plane3d& seam)
{
  return std::ranges::any_of(before, [&](const auto& side) {
    const auto touching = std::ranges::count_if(station, [&](const auto& point) {
      return std::abs(side.point_distance(point)) <= epsilon;
    });
    return side.normal.z() > 0.01 && touching >= 2
           && std::ranges::any_of(next.vertexPositions(), [&](const auto& p) {
                return side.point_distance(p) > 3e-4 * std::abs(seam.point_distance(p))
                       && side.point_distance(p) > epsilon;
              });
  });
}

std::optional<Brush> overlapSeam(
  const Brush& before,
  const Brush& next,
  const std::vector<vm::vec3d>& station,
  const double overlap,
  const vm::bbox3d& worldBounds)
{
  auto seam = vm::plane3d{
    station[0],
    vm::normalize(vm::cross(station[1] - station[0], station[2] - station[0]))};
  if (std::ranges::any_of(next.vertexPositions(), [&](const auto& p) {
        return seam.point_distance(p) < -epsilon;
      }))
  {
    seam = seam.flip();
  }

  const auto sidesBefore = sidesAt(before, station, seam);
  if (!bendsUp(sidesBefore, next, station, seam))
  {
    return std::nullopt;
  }

  // The new end lies within the brush before, and below the sides of the next.
  const auto right = vm::normalize(
    vm::cross(
      seam.normal,
      vm::get_abs_max_component_axis(seam.normal) == vm::vec3d{0, 0, 1}
        ? vm::vec3d{1, 0, 0}
        : vm::vec3d{0, 0, 1}));
  const auto up = vm::cross(seam.normal, right);
  const auto middle = station[0] - seam.normal * overlap;
  const auto reach = vm::length(worldBounds.size());
  auto end = std::vector{
    middle - right * reach - up * reach,
    middle + right * reach - up * reach,
    middle + right * reach + up * reach,
    middle - right * reach + up * reach};
  auto sides = sidesAt(next, station, seam);
  sides.insert(sides.end(), sidesBefore.begin(), sidesBefore.end());
  for (const auto& side : sides)
  {
    const auto lowered = vm::plane3d{side.distance - seamTaper, side.normal};
    end = vm::polygon_clip_by_plane(lowered, end.begin(), end.end());
    if (end.size() < 3)
    {
      return std::nullopt;
    }
  }

  auto points = next.vertexPositions();
  points.insert(points.end(), end.begin(), end.end());
  auto built =
    BrushBuilder{MapFormat::SourceVMF, worldBounds}.createBrush(points, noDraw);
  if (built.is_error())
  {
    return std::nullopt;
  }
  auto result = std::move(built) | kdl::value();
  if (
    !result.closed() || !result.fullySpecified()
    || !std::ranges::all_of(next.vertexPositions(), [&](const auto& p) {
         return result.hasVertex(p, epsilon);
       }))
  {
    return std::nullopt;
  }

  // The sides keep their look. All that is new is hidden.
  for (auto& face : result.faces())
  {
    const auto source = std::ranges::find_if(next.faces(), [&](const auto& candidate) {
      return vm::dot(candidate.normal(), face.normal()) > 0.0
             && std::ranges::all_of(face.vertexPositions(), [&](const auto& p) {
                  return std::abs(candidate.boundary().point_distance(p)) <= epsilon;
                });
    });
    const auto& look = source != next.faces().end() ? *source : next.face(0);
    face.setSourceLightmapScale(look.sourceLightmapScale());
    if (source != next.faces().end())
    {
      face.setMaterialName(look.materialName());
      if (face.setUvAttributes(look.uvAttributes()).is_error())
      {
        return std::nullopt;
      }
      if (const auto axes = look.takeUvCoordSystemSnapshot())
      {
        face.restoreUvCoordSystemSnapshot(*axes);
      }
    }
  }
  return result;
}
} // namespace

double surfRampSlope(const int level)
{
  const auto steepness = std::min(std::abs(level), SurfRampPiece::maxSlope);
  const auto slope = steepness == 0 ? 0.0 : std::ldexp(1.0, steepness - 4);
  return level < 0 ? -slope : slope;
}

int nearestSurfRampSlopeLevel(const double slope)
{
  auto best = 0;
  for (int level = -SurfRampPiece::maxSlope; level <= SurfRampPiece::maxSlope; ++level)
  {
    if (std::abs(surfRampSlope(level) - slope) < std::abs(surfRampSlope(best) - slope))
    {
      best = level;
    }
  }
  return best;
}

double surfRampBank(const int level)
{
  return 15.0 * std::clamp(level, -SurfRampPiece::maxBank, SurfRampPiece::maxBank);
}

Result<SurfRampSeed> surfRampSeed(const Brush& brush, const size_t faceIndex)
{
  if (
    faceIndex >= brush.faceCount()
    || brush.face(faceIndex).vertexCount() > SurfRampOptions::maxProfileVertices)
  {
    return Error{"This face has too many corners to continue it as a ramp."};
  }
  const auto& face = brush.face(faceIndex);
  const auto normal = face.normal();
  const auto run = vm::length(vm::vec2d{normal});
  if (run < 0.5)
  {
    return Error{
      "This face points up or down. Select the end of the ramp, where it should "
      "continue."};
  }

  auto seed = SurfRampSeed{face.polygon().vertices(), normal, 0.0};
  const auto forward = vm::vec3d{vm::vec2d{normal} / run, 0.0};
  const auto isEnd = [&](const auto& position) {
    return std::ranges::any_of(
      seed.profile, [&](const auto& p) { return vm::is_equal(p, position, epsilon); });
  };
  // The sides of the brush tell how steep it arrives here. In a turn they differ in
  // length but rise by the same height, so compare the sums.
  auto distance = 0.0;
  auto rise = 0.0;
  auto flattest = std::numeric_limits<double>::max();
  auto steepest = -flattest;
  for (const auto* edge : brush.edges())
  {
    auto a = edge->firstVertex()->position();
    auto b = edge->secondVertex()->position();
    if (isEnd(a) == isEnd(b))
    {
      continue;
    }
    if (isEnd(a))
    {
      std::swap(a, b);
    }
    const auto travel = b - a;
    const auto along = vm::dot(travel, forward);
    if (along <= epsilon)
    {
      distance = 0.0;
      break;
    }
    distance += along;
    rise += travel.z();
    flattest = std::min(flattest, travel.z() / along);
    steepest = std::max(steepest, travel.z() / along);
  }
  if (distance <= 0.0)
  {
    // No sides to follow: assume that the end face is square to the ramp.
    seed.slope = normal.z() / run;
    return seed;
  }
  seed.slope = rise / distance;
  if (steepest - flattest > 1e-3)
  {
    const auto level = surfRampSlope(nearestSurfRampSlopeLevel(seed.slope));
    if (std::abs(seed.slope - level) <= std::max(0.01, 0.1 * std::abs(level)))
    {
      seed.slope = level;
    }
  }
  return seed;
}

Result<SurfRampSeed> surfRampSeed(const std::vector<SurfRampSource>& ends)
{
  if (ends.empty() || ends.size() > SurfRampOptions::maxEndFaces)
  {
    return Error{"Select between 1 and 32 faces at the end of the ramp."};
  }
  auto first = surfRampSeed(ends.front().brush, ends.front().faceIndex);
  if (first.is_error() || ends.size() == 1)
  {
    return first;
  }

  // Brush planes reconstruct the same corner at slightly different positions. Give it
  // one index, keeping an actual source position rather than rounding to a grid.
  auto seed = std::move(first).value();
  const auto plane = vm::plane3d{seed.profile.front(), seed.normal};
  auto points = std::vector<vm::vec3d>{};
  auto polygons = std::vector<std::vector<size_t>>{};
  for (const auto& [brush, index] : ends)
  {
    if (
      index >= brush.faceCount()
      || brush.face(index).vertexCount() > SurfRampOptions::maxProfileVertices)
    {
      return Error{"Select ordinary ramp ends with at most 32 corners each."};
    }
    const auto& face = brush.face(index);
    auto& polygon = polygons.emplace_back();
    for (const auto& p : face.vertexPositions())
    {
      if (
        !vm::is_equal(face.normal(), seed.normal, epsilon)
        || std::abs(plane.point_distance(p)) > epsilon)
      {
        return Error{"Select end faces on the same plane, facing the same way."};
      }
      const auto it = std::ranges::find_if(
        points, [&](const auto& q) { return vm::is_equal(p, q, epsilon); });
      polygon.push_back(size_t(it - points.begin()));
      if (it == points.end())
      {
        points.push_back(p);
      }
    }
  }

  // Split at T-junctions before cancelling opposite edges. In particular, a long
  // edge of one brush can meet two shorter edges on its neighbours.
  auto edges = std::set<std::pair<size_t, size_t>>{};
  for (const auto& polygon : polygons)
  {
    for (size_t i = 0; i < polygon.size(); ++i)
    {
      const auto a = polygon[i];
      const auto b = polygon[(i + 1) % polygon.size()];
      const auto delta = points[b] - points[a];
      const auto length = norm(delta);
      if (length <= epsilon)
      {
        return Error{"An end face has an edge too short to join."};
      }
      const auto direction = delta / length;
      auto cuts = std::vector<std::pair<double, size_t>>{{0.0, a}, {length, b}};
      for (size_t j = 0; j < points.size(); ++j)
      {
        const auto t = vm::dot(points[j] - points[a], direction);
        if (
          t > epsilon && t < length - epsilon
          && vm::is_equal(points[j], points[a] + direction * t, epsilon))
        {
          cuts.emplace_back(t, j);
        }
      }
      std::ranges::sort(cuts);
      for (size_t j = 1; j < cuts.size(); ++j)
      {
        if (!edges.emplace(cuts[j - 1].second, cuts[j].second).second)
        {
          return Error{"The selected end faces overlap. Select adjoining faces only."};
        }
      }
    }
  }

  // The remaining edges must be one simple loop. Taking the convex hull instead
  // would quietly bridge gaps, cover holes and fill missing parts of the ramp.
  const auto notJoined = Error{"Select one connected ramp end without gaps or holes."};
  auto next = std::map<size_t, size_t>{};
  for (const auto& [a, b] : edges)
  {
    if (!edges.contains({b, a}) && !next.emplace(a, b).second)
    {
      return notJoined;
    }
  }
  if (next.empty())
  {
    return notJoined;
  }
  const auto start = next.begin()->first;
  auto current = start;
  auto outline = std::vector<vm::vec3d>{};
  do
  {
    const auto it = next.find(current);
    if (it == next.end())
    {
      return notJoined;
    }
    outline.push_back(points[current]);
    current = it->second;
    next.erase(it);
  } while (current != start);
  if (!next.empty())
  {
    return notJoined;
  }

  seed.profile.clear();
  for (size_t i = 0; i < outline.size(); ++i)
  {
    const auto& a = outline[(i + outline.size() - 1) % outline.size()];
    const auto& b = outline[i];
    const auto& c = outline[(i + 1) % outline.size()];
    if (
      vm::dot(b - a, c - b) <= 0.0
      || norm(vm::cross(b - a, c - a)) > epsilon * norm(c - a))
    {
      seed.profile.push_back(b);
    }
  }
  if (seed.profile.size() > SurfRampOptions::maxProfileVertices)
  {
    return Error{"The joined end has more than 32 corners. Select fewer faces."};
  }
  if (seed.profile.size() < 3 || !validProfile(seed.profile, seed.normal))
  {
    return Error{"Select a convex ramp end, without inward corners or overlaps."};
  }
  return seed;
}

Result<SurfRampGeometry> generateSurfRamp(
  const SurfRampSeed& seed,
  const std::vector<SurfRampPiece>& pieces,
  const SurfRampOptions& options,
  const MapFormat mapFormat,
  const vm::bbox3d& worldBounds,
  const std::string& materialName,
  const UvAttributes& uvAttributes,
  const SurfaceAttributes& surfaceAttributes)
{
  if (
    seed.profile.size() < 3 || seed.profile.size() > SurfRampOptions::maxProfileVertices
    || !finite(seed.normal) || !finite(seed.slope)
    || !(vm::length(vm::vec2d{seed.normal}) >= 0.5 * norm(seed.normal))
    || !(norm(seed.normal) > epsilon) || mapFormat == MapFormat::Unknown
    || !uvAttributes.valid()
    || !validProfile(seed.profile, seed.normal / norm(seed.normal)))
  {
    return Error{"A ramp can only continue from a flat, upright end face."};
  }
  if (pieces.empty() || pieces.size() > SurfRampOptions::maxPieces)
  {
    return Error{"The ramp has too many pieces. Build it and continue from its end."};
  }
  for (const auto& piece : pieces)
  {
    if (
      piece.size < 64 || piece.size > 8192
      || std::abs(piece.turn) > SurfRampPiece::maxTurn
      || std::abs(piece.slope) > SurfRampPiece::maxSlope
      || std::abs(piece.bank) > SurfRampPiece::maxBank)
    {
      return Error{"Unknown ramp piece."};
    }
  }

  const auto builder =
    BrushBuilder{mapFormat, worldBounds, uvAttributes, surfaceAttributes};
  auto result = Result<SurfRampGeometry>{Error{}};
  for (const auto flattestTurnSlope : flattestTurnSlopes)
  {
    auto route = Route{seed, flattestTurnSlope};
    for (size_t i = 0; i < pieces.size(); ++i)
    {
      route.add(pieces[i], i);
    }
    auto fits = true;
    result = buildRoute(
      seed,
      route,
      pieces.size() - 1,
      options.separateLastPiece,
      builder,
      worldBounds,
      materialName,
      fits);
    if (fits)
    {
      break;
    }
  }
  return result;
}

void overlapSurfRampSeams(
  SurfRampGeometry& geometry, const Brush* seed, const vm::bbox3d& worldBounds)
{
  // Work backwards so the preceding brush still has its original cross-section.
  for (auto end = geometry.brushes.size(); end > (seed ? 0u : 1u); --end)
  {
    const auto i = end - 1;
    const auto& before = i == 0 ? *seed : geometry.brushes[i - 1];
    auto& next = geometry.brushes[i];
    for (const auto overlap : {seamOverlap, 0.75 * seamOverlap, 0.5 * seamOverlap})
    {
      if (
        auto brush =
          overlapSeam(before, next, geometry.stations[i], overlap, worldBounds))
      {
        next = std::move(*brush);
        break;
      }
    }
  }
}
} // namespace tb::mdl

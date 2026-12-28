#include "mdl/SurfRampTexture.h"

#include "mdl/ApplyAndSwap.h"
#include "mdl/Brush.h"
#include "mdl/BrushFace.h"
#include "mdl/BrushFaceHandle.h"
#include "mdl/CommandProcessor.h"
#include "mdl/EditorContext.h"
#include "mdl/Map.h"
#include "mdl/Selection.h"
#include "mdl/SurfRamp.h"
#include "mdl/UvUtils.h"

#include "vm/intersection.h"

#include <algorithm>
#include <array>
#include <map>
#include <optional>
#include <vector>

namespace tb::mdl
{
namespace
{
constexpr auto epsilon = SurfRampOptions::geometryEpsilon;
constexpr auto noDraw = "tools/toolsnodraw";
using Quad = std::array<vm::vec3d, 4>; // Perimeter A, B, B', A'; travel A -> A'.

bool same(const vm::vec3d& a, const vm::vec3d& b)
{
  return vm::is_equal(a, b, epsilon);
}

bool contains(const std::vector<vm::vec3d>& points, const vm::vec3d& p)
{
  return std::ranges::any_of(points, [&](const auto& q) { return same(p, q); });
}

struct Projection
{
  UvCoordSystemSnapshot axes;
  UvAttributes attributes;

  bool apply(BrushFace& face) const
  {
    if (face.setUvAttributes(attributes).is_error())
    {
      return false;
    }
    face.restoreUvCoordSystemSnapshot(axes);
    return true;
  }
};

// An affine map through three world/texel pairs. The reciprocal basis lets U and
// V shear independently, unlike rotating a texture around each face's centre.
struct Affine
{
  vm::vec3d origin;
  vm::vec2d uv;
  vm::vec3d u;
  vm::vec3d v;

  // Valve offsets are the UVs of the world origin, not of the ramp's start.
  // Read the actual signed axes in texels, independent of preview image size.
  static Affine fromFace(const BrushFace& face)
  {
    const auto& system = face.uvCoordSystem();
    const auto attr = face.uvAttributes();
    return {
      vm::vec3d{0, 0, 0},
      vm::vec2d{attr.offset},
      system.uAxis() / double(attr.scale.x()),
      system.vAxis() / double(attr.scale.y())};
  }

  vm::vec2d delta(const vm::vec3d& direction) const
  {
    return vm::vec2d{vm::dot(direction, u), vm::dot(direction, v)};
  }

  vm::vec2d at(const vm::vec3d& p) const { return uv + delta(p - origin); }

  std::optional<Projection> projection() const
  {
    if (!(vm::length(u) > 1e-9 && vm::length(v) > 1e-9))
    {
      return std::nullopt;
    }
    const auto axes = UvCoordSystemSnapshot{vm::normalize(u), vm::normalize(v)};
    const auto normal = vm::cross(axes.uAxis, axes.vAxis);
    if (!(vm::length(normal) > 1e-5))
    {
      return std::nullopt;
    }
    auto attr = UvAttributes{};
    attr.scale = vm::vec2f{float(1 / vm::length(u)), float(1 / vm::length(v))};
    if (!attr.valid())
    {
      return std::nullopt;
    }
    // Anchor after rounding the VMF scales, especially far from the world origin.
    attr.offset = vm::vec2f{
      float(uv.x() - vm::dot(origin, axes.uAxis) / attr.scale.x()),
      float(uv.y() - vm::dot(origin, axes.vAxis) / attr.scale.y())};
    if (
      !attr.valid()
      || validateUvCoordSystem(axes.uAxis, axes.vAxis, vm::normalize(normal), attr)
           .is_error())
    {
      return std::nullopt;
    }
    return Projection{axes, attr};
  }
};

std::optional<Affine> solve(
  const vm::vec3d& p,
  const vm::vec3d& q,
  const vm::vec3d& r,
  const vm::vec2d& a,
  const vm::vec2d& b,
  const vm::vec2d& c)
{
  const auto n = vm::cross(q - p, r - p);
  if (!(vm::dot(n, n) > 1e-12))
  {
    return std::nullopt;
  }
  const auto x = vm::cross(r - p, n) / vm::dot(n, n);
  const auto y = vm::cross(n, q - p) / vm::dot(n, n);
  return Affine{
    p,
    a,
    x * (b.x() - a.x()) + y * (c.x() - a.x()),
    x * (b.y() - a.y()) + y * (c.y() - a.y())};
}

// Carry both texel coordinates at both ends of the incoming edge. Matching just
// the midpoint leaves a visible discontinuity at either rail of a wide bend.
struct Stripe
{
  vm::vec2d a;
  vm::vec2d b;
  vm::vec2d texelsPerUnit;

  static Stripe fromSeed(
    const Quad& quad, const BrushFace& source, const vm::vec3d& outward)
  {
    // Transfer the signed UV gradients from the adjoining seed face, not the
    // selected end cap. This keeps rotations, mirrors and shears on both rails.
    const auto frame = Affine::fromFace(source);
    const auto travel = outward - source.normal() * vm::dot(outward, source.normal());
    const auto a = frame.at(quad[0]);
    const auto b = frame.at(quad[1]);
    if (vm::length(travel) > epsilon)
    {
      const auto rate = frame.delta(vm::normalize(travel));
      const auto span = b - a;
      if (vm::abs(rate.x() * span.y() - rate.y() * span.x()) > 1e-9)
      {
        return {a, b, rate};
      }
    }
    // Some imported brushes use the same world projection even on edge-on
    // sides. There is no 2D mapping to continue there. Keep the start texel.
    const auto scale = source.uvAttributes().scale;
    return {
      a,
      a + vm::vec2d{0, vm::length(quad[1] - quad[0]) / scale.y()},
      vm::vec2d{1.0 / scale.x(), 0}};
  }

  // A planar quad has only one affine UV frame. Constrain its entry and the
  // outgoing midpoint, then propagate the *actual* outgoing UVs. A twisted
  // panel is already two triangles: both can hit all four rail targets exactly.
  bool advance(
    const Quad& quad,
    const std::vector<const BrushFace*>& faces,
    std::map<const BrushFace*, Projection>& result)
  {
    const auto next = (quad[2] + quad[3]) / 2.0;
    const auto travel = vm::length(next - (quad[0] + quad[1]) / 2.0);
    if (!(travel > epsilon))
    {
      return false;
    }
    const auto step = texelsPerUnit * travel;
    if (faces.size() == 1 && faces[0]->vertexCount() == 4)
    {
      const auto frame = solve(quad[0], quad[1], next, a, b, (a + b) / 2.0 + step);
      if (!frame || !std::ranges::all_of(faces[0]->vertexPositions(), [&](const auto& p) {
            return std::ranges::any_of(quad, [&](const auto& q) { return same(p, q); });
          }))
      {
        return false;
      }
      const auto projection = frame->projection();
      if (!projection)
      {
        return false;
      }
      result.emplace(faces[0], *projection);
      a = frame->at(quad[3]);
      b = frame->at(quad[2]);
      return true;
    }
    if (faces.size() != 2)
    {
      return false;
    }
    const auto target = std::array{a, b, b + step, a + step};
    for (const auto* face : faces)
    {
      const auto vertices = face->vertexPositions();
      auto indices = std::vector<size_t>{};
      for (size_t i = 0; i < quad.size(); ++i)
      {
        if (contains(vertices, quad[i]))
        {
          indices.push_back(i);
        }
      }
      if (vertices.size() != 3 || indices.size() != 3)
      {
        return false;
      }
      const auto i = indices[0], j = indices[1], k = indices[2];
      const auto frame =
        solve(quad[i], quad[j], quad[k], target[i], target[j], target[k]);
      if (!frame)
      {
        return false;
      }
      const auto projection = frame->projection();
      if (!projection)
      {
        return false;
      }
      result.emplace(face, *projection);
    }
    a = a + step;
    b = b + step;
    return true;
  }
};

// Reconstruct one panel per selected brush. A banked hull can split the panel
// along either diagonal; remove that diagonal, not one of the outside rails.
struct Panel
{
  std::vector<const BrushFace*> faces;
  Quad corners;
  std::array<Panel*, 4> neighbours{};

  bool findCorners()
  {
    const auto p = faces.front()->vertexPositions();
    if (faces.size() == 1 && p.size() == 4)
    {
      std::ranges::copy(p, corners.begin());
      return true;
    }
    if (faces.size() != 2 || p.size() != 3 || faces.back()->vertexCount() != 3)
    {
      return false;
    }
    const auto q = faces.back()->vertexPositions();
    for (size_t i = 0; i < 3; ++i)
    {
      for (size_t j = 0; j < 3; ++j)
      {
        if (same(p[i], q[(j + 1) % 3]) && same(p[(i + 1) % 3], q[j]))
        {
          corners = {p[i], q[(j + 2) % 3], p[(i + 1) % 3], p[(i + 2) % 3]};
          return true;
        }
      }
    }
    return false;
  }
};

bool followStrip(
  std::vector<Panel>& panels, std::map<const BrushFace*, Projection>& result)
{
  // VMF planes reconstruct shared vertices with small numerical differences.
  // Compare whole edges, not rounded keys or nearest face centres.
  for (size_t i = 0; i < panels.size(); ++i)
  {
    auto& a = panels[i];
    if (!a.findCorners())
    {
      return false;
    }
    for (size_t j = 0; j < i; ++j)
    {
      auto& b = panels[j];
      for (size_t x = 0; x < 4; ++x)
      {
        for (size_t y = 0; y < 4; ++y)
        {
          if (
            same(a.corners[x], b.corners[(y + 1) % 4])
            && same(a.corners[(x + 1) % 4], b.corners[y]))
          {
            if (a.neighbours[x] || b.neighbours[y])
            {
              return false;
            }
            a.neighbours[x] = &b;
            b.neighbours[y] = &a;
          }
        }
      }
    }
  }
  if (panels.size() < 2)
  {
    return false;
  }

  // The mapper's first face is the fixed reference, even in the middle of a
  // strip. Don't re-solve it: retain its exact VMF axes, offsets and rotation.
  auto& anchor = panels.front();
  const auto& p = anchor.corners;
  const auto frame = Affine::fromFace(*anchor.faces.front());
  auto uv = std::array{frame.at(p[0]), frame.at(p[1]), frame.at(p[2]), frame.at(p[3])};
  if (anchor.faces.size() == 2)
  {
    // findCorners puts the first triangle at 0,2,3. Extend its two rails
    // across the diagonal without changing any of those three texels.
    uv[1] = uv[0] + uv[2] - uv[3];
    const auto other = solve(p[0], p[1], p[2], uv[0], uv[1], uv[2]);
    if (!other)
    {
      return false;
    }
    const auto projection = other->projection();
    if (!projection)
    {
      return false;
    }
    result.emplace(anchor.faces.back(), *projection);
  }

  // Walk outwards in both directions, following shared edges rather than the
  // remaining selection order. Reverse the outgoing edge for the next panel.
  size_t visited = 1;
  for (size_t edge = 0; edge < 4; ++edge)
  {
    auto* current = anchor.neighbours[edge];
    if (!current)
    {
      continue;
    }
    const auto next = (edge + 1) % 4;
    const auto opposite = (edge + 2) % 4;
    const auto last = (edge + 3) % 4;
    if (anchor.neighbours[next] || anchor.neighbours[last])
    {
      return false;
    }
    const auto length = vm::length(p[edge] + p[next] - p[opposite] - p[last]);
    if (!(length > 2 * epsilon))
    {
      return false;
    }
    const auto rate = (uv[edge] + uv[next] - uv[opposite] - uv[last]) / length;
    auto stripe = Stripe{uv[next], uv[edge], rate};
    auto* previous = &anchor;
    while (current)
    {
      const auto& neighbours = current->neighbours;
      const auto it = std::ranges::find(neighbours, previous);
      if (it == neighbours.end() || current == &anchor || ++visited > panels.size())
      {
        return false;
      }
      const auto entry = size_t(it - neighbours.begin());
      if (neighbours[(entry + 1) % 4] || neighbours[(entry + 3) % 4])
      {
        return false;
      }
      auto corners = current->corners;
      std::ranges::rotate(corners, corners.begin() + entry);
      if (!stripe.advance(corners, current->faces, result))
      {
        return false;
      }
      previous = current;
      current = neighbours[(entry + 2) % 4];
    }
  }
  return visited == panels.size();
}
} // namespace

Result<void> textureSurfRamp(
  SurfRampGeometry& geometry,
  const std::vector<SurfRampSource>& ends,
  const SurfRampOptions& options)
{
  if (
    geometry.brushes.empty() || geometry.stations.size() != geometry.brushes.size() + 1
    || ends.empty()
    || std::ranges::any_of(
      ends, [](const auto& end) { return end.faceIndex >= end.brush.faceCount(); })
    || geometry.stations.front().size() < 3
    || std::ranges::any_of(geometry.stations, [&](const auto& station) {
         return station.size() != geometry.stations.front().size();
       }))
  {
    return Error{"Invalid surf ramp texture profile"};
  }
  const auto& firstEnd = ends.front().brush.face(ends.front().faceIndex);
  const auto& start = geometry.stations.front();
  auto sources = std::vector<const BrushFace*>(start.size());
  for (size_t e = 0; e < start.size(); ++e)
  {
    // A straight outer edge may span several selected faces. One generated strip
    // has one mapping: take the first selected brush that contributes to this edge.
    const auto side = vm::segment3d{start[e], start[(e + 1) % start.size()]};
    for (const auto& [brush, index] : ends)
    {
      for (const auto* edge : brush.face(index).edges())
      {
        if (vm::segments_overlap(side, edge->segment(), epsilon))
        {
          const auto a = edge->firstFace()->payload();
          const auto b = edge->secondFace()->payload();
          const auto other = a == index ? b : a;
          if (other)
          {
            sources[e] = &brush.face(*other);
            break;
          }
        }
      }
      if (sources[e])
      {
        break;
      }
    }
    if (!sources[e])
    {
      return Error{"Could not match the profile to its adjoining brush faces"};
    }
  }
  auto stripes = std::vector<std::optional<Stripe>>(start.size());
  for (size_t i = 0; i < geometry.brushes.size(); ++i)
  {
    auto& brush = geometry.brushes[i];
    const auto& in = geometry.stations[i];
    const auto& out = geometry.stations[i + 1];
    auto panels = std::vector<std::vector<const BrushFace*>>(start.size());
    for (auto& face : brush.faces())
    {
      face.setSourceLightmapScale(16);
      const auto vertices = face.vertexPositions();
      const auto onCap = [&](const auto& cap) {
        return std::ranges::all_of(
          vertices, [&](const auto& p) { return contains(cap, p); });
      };
      if (onCap(in) || onCap(out))
      {
        // The exposed far end inherits the chosen end face; the original seed
        // remains untouched, even if its attachment face wasn't nodraw.
        if (i + 1 == geometry.brushes.size() && onCap(out))
        {
          if (options.keepProfileMaterials)
          {
            face.setMaterialName(firstEnd.materialName());
          }
        }
        else
        {
          face.setMaterialName(noDraw);
        }
        continue;
      }
      auto matched = false;
      for (size_t e = 0; e < in.size(); ++e)
      {
        const auto f = (e + 1) % in.size();
        if (
          !(contains(vertices, in[e]) && contains(vertices, in[f]))
          && !(contains(vertices, out[e]) && contains(vertices, out[f])))
        {
          continue;
        }
        const auto& source = *sources[e];
        if (options.keepProfileMaterials)
        {
          face.setMaterialName(source.materialName());
          face.setSourceLightmapScale(source.sourceLightmapScale().value_or(16));
          if (!options.pinstripe)
          {
            if (face.setUvAttributes(source.uvAttributes()).is_error())
            {
              return Error{"Could not carry the source texture attributes"};
            }
            if (same(face.normal(), source.normal()))
            {
              if (const auto axes = source.takeUvCoordSystemSnapshot())
              {
                face.restoreUvCoordSystemSnapshot(*axes);
              }
            }
          }
        }
        panels[e].push_back(&face);
        matched = true;
        break;
      }
      if (!matched && (options.keepProfileMaterials || options.pinstripe))
      {
        return Error{"Ramp hull has an unmatched side; reduce the bend or bank"};
      }
    }
    if (!options.pinstripe)
    {
      continue;
    }
    auto projections = std::map<const BrushFace*, Projection>{};
    for (size_t e = 0; e < in.size(); ++e)
    {
      const auto f = (e + 1) % in.size();
      const auto corners = Quad{in[e], in[f], out[f], out[e]};
      if (panels[e].empty())
      {
        return Error{"The ramp hull did not preserve a continuous texture strip"};
      }
      if (!stripes[e])
      {
        stripes[e] = Stripe::fromSeed(corners, *sources[e], firstEnd.normal());
      }
      if (!stripes[e]->advance(corners, panels[e], projections))
      {
        return Error{
          "Cannot pinstripe a folded or degenerate panel; reduce the bend or bank"};
      }
    }
    for (auto& face : brush.faces())
    {
      if (
        const auto it = projections.find(&face);
        it != projections.end() && !it->second.apply(face))
      {
        return Error{"Invalid pinstripe texture axes"};
      }
    }
  }
  return kdl::void_success;
}

bool canPinstripeSelectedFaces(const Map& map)
{
  const auto count = map.selection().brushFaces.size();
  return map.vmfScene() && !map.isReadOnlyVmfPreview()
         && map.isCurrentDocumentStateObservable()
         && !map.commandProcessor().isTransactionActive() && map.selection().nodes.empty()
         && count >= 2 && count <= 2 * SurfRampOptions::maxBrushes;
}

Result<void> pinstripeSelectedFaces(Map& map, const std::string& material)
{
  if (!canPinstripeSelectedFaces(map))
  {
    return Error{"Select a strip of editable Source brush faces"};
  }
  if (material.empty() || material == BrushFace::NoMaterialName)
  {
    return Error{"Choose a material to follow the ramp"};
  }
  const auto& selection = map.selection().brushFaces;
  auto panels = std::vector<Panel>{};
  auto indices = std::map<BrushNode*, size_t>{};
  for (const auto& handle : selection)
  {
    if (
      handle.face().sourceDisplacement()
      || !map.editorContext().visible(handle.node(), handle.face())
      || !map.editorContext().editable(handle.node(), handle.face()))
    {
      return Error{"Pinstriping requires visible, editable, non-displacement faces"};
    }
    const auto [it, inserted] = indices.emplace(&handle.node(), panels.size());
    if (inserted)
    {
      panels.emplace_back();
    }
    panels[it->second].faces.push_back(&handle.face());
  }
  auto projections = std::map<const BrushFace*, Projection>{};
  if (
    panels.size() > SurfRampOptions::maxBrushes || !followStrip(panels, projections)
    || projections.size() + 1 != selection.size())
  {
    return Error{
      "Select one open strip across adjacent brushes: one quad or both triangles "
      "per brush. Leave out caps, branches and gaps."};
  }
  auto index = size_t{0};
  if (!applyAndSwap(
        map,
        "Pinstripe Selected Faces",
        selection,
        [&](BrushFace& face) {
          face.setMaterialName(material);
          const auto& original = selection[index++].face();
          return &original == &selection.front().face()
                 || projections.at(&original).apply(face);
        },
        false))
  {
    return Error{"Could not apply pinstripe material and axes to all selected faces"};
  }
  return kdl::void_success;
}
} // namespace tb::mdl

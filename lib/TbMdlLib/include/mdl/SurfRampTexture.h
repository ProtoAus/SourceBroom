#pragma once

#include "base/Result.h"

#include <cstddef>
#include <string>

namespace tb::mdl
{
class Brush;
class Map;
struct SurfRampGeometry;
struct SurfRampOptions;

// Dress a detached, generated Source ramp before publishing its preview. On error
// discard the entire candidate. Never changes the existing brush or its end cap.
Result<void> textureSurfRamp(
  SurfRampGeometry& geometry,
  const Brush& seed,
  size_t endFace,
  const SurfRampOptions& options);

// Pinstripe one connected strip using the picker material. The first selected
// face keeps its exact UV mapping; shared edges determine the remaining order.
bool canPinstripeSelectedFaces(const Map& map);
Result<void> pinstripeSelectedFaces(Map& map, const std::string& material);
} // namespace tb::mdl

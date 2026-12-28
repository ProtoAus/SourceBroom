#pragma once

#include "base/Result.h"

#include <string>
#include <vector>

namespace tb::mdl
{
class Map;
struct SurfRampGeometry;
struct SurfRampOptions;
struct SurfRampSource;

// Dress a detached, generated Source ramp before publishing its preview. On error
// discard the entire candidate. Never changes the existing brushes or their end caps.
Result<void> textureSurfRamp(
  SurfRampGeometry& geometry,
  const std::vector<SurfRampSource>& ends,
  const SurfRampOptions& options);

// Pinstripe one connected strip using the picker material. The first selected
// face keeps its exact UV mapping; shared edges determine the remaining order.
bool canPinstripeSelectedFaces(const Map& map);
Result<void> pinstripeSelectedFaces(Map& map, const std::string& material);
} // namespace tb::mdl

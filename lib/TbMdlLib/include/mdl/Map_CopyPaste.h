/*
 Copyright (C) 2025 Kristian Duske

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

#pragma once

#include <memory>
#include <string>
#include <vector>

namespace tb::mdl
{
class Map;
class Node;

enum class PasteType;

/** Objects copied from a native VMF map, kept by that map. The clipboard text only
 * names the copy: it cannot carry outputs, lightmap scales, smoothing groups,
 * displacements or other native data, so paste uses these clones instead. */
struct NativeVmfCopy
{
  // Written into the clipboard text. Names the copy; grants nothing by itself.
  std::string token;
  // Detached clones shaped as Duplicate makes them, without asset references.
  // They keep the copying map's bindings, so only that map may paste them.
  std::vector<std::unique_ptr<Node>> roots;
};

/** On a native VMF map the text begins with a marker line, so that a paste into a
 * native map never rebuilds these objects from their lossy MAP text. */
std::string serializeSelectedNodes(Map& map);
/** serializeSelectedNodes, also keeping a native VMF map's copy for paste. */
std::string copySelectedNodes(Map& map);
std::string serializeSelectedBrushFaces(Map& map);

PasteType paste(Map& map, const std::string& str);

} // namespace tb::mdl

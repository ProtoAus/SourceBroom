/*
 Copyright (C) 2010 Kristian Duske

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

#include "gl/MaterialCollection.h"
#include "gl/ResourceId.h"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace tb
{
class Logger;

namespace gl
{
class Material;
class MaterialCollection;

class MaterialManager
{
private:
  Logger& m_logger;

  std::vector<MaterialCollection> m_collections;
  uint64_t m_catalogueRevision = 0;

  std::unordered_map<std::string, Material*> m_materialsByName;
  std::vector<const Material*> m_materials;
  // Same lifetime as m_materials. Every processed resource batch is looked up here by
  // the map, the renderer and the log, so a scan of a large catalogue is too slow.
  std::unordered_multimap<ResourceId, const Material*> m_materialsByTextureResource;

public:
  explicit MaterialManager(Logger& logger);
  ~MaterialManager();

  void setMaterialCollections(std::vector<MaterialCollection> collections);

  void clear();

  const Material* material(const std::string& name) const;
  Material* material(const std::string& name);

  const std::vector<const Material*> findMaterialsByTextureResourceId(
    const std::vector<ResourceId>& textureResourceIds) const;

  const std::vector<const Material*>& materials() const;
  const std::vector<MaterialCollection>& collections() const;
  // Structure/identity only; texture readiness does not change this revision.
  // Unique across all managers in the process: equal revisions mean the same manager
  // in the same state, so borrowed Material/collection pointers are still valid.
  uint64_t catalogueRevision() const;

private:
  void addMaterialCollection(MaterialCollection collection);
  void updateMaterials();
};

} // namespace gl
} // namespace tb

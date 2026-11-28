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

#include "gl/MaterialManager.h"

#include "base/Logger.h"
#include "gl/Material.h"
#include "gl/MaterialCollection.h"

#include "kd/const_overload.h"
#include "kd/contracts.h"
#include "kd/ranges/to.h"
#include "kd/string_format.h"

#include <atomic>
#include <limits>
#include <ranges>
#include <string>
#include <unordered_set>
#include <vector>

namespace tb::gl
{

namespace
{

// Process-wide, so distinct managers never publish the same revision. A view that
// recorded a revision can then detect a replaced manager allocated at the same address.
uint64_t nextCatalogueRevision()
{
  static auto counter = std::atomic<uint64_t>{0};
  const auto revision = counter.fetch_add(1, std::memory_order_relaxed) + 1;
  contract_assert(revision < std::numeric_limits<uint64_t>::max());
  return revision;
}

} // namespace

MaterialManager::MaterialManager(Logger& logger)
  : m_logger{logger}
  , m_catalogueRevision{nextCatalogueRevision()}
{
}

MaterialManager::~MaterialManager() = default;

void MaterialManager::setMaterialCollections(std::vector<MaterialCollection> collections)
{
  m_catalogueRevision = nextCatalogueRevision();
  for (auto& collection : collections)
  {
    addMaterialCollection(std::move(collection));
  }
  updateMaterials();
}

void MaterialManager::clear()
{
  m_catalogueRevision = nextCatalogueRevision();
  m_collections.clear();
  m_materialsByName.clear();
  m_materials.clear();
  m_materialsByTextureResource.clear();

  // Remove logging because it might fail when the document is already destroyed.
}

const Material* MaterialManager::material(const std::string& name) const
{
  auto it = m_materialsByName.find(kdl::str_to_lower(name));
  return it != m_materialsByName.end() ? it->second : nullptr;
}

Material* MaterialManager::material(const std::string& name)
{
  return KDL_CONST_OVERLOAD(material(name));
}

const std::vector<const Material*> MaterialManager::findMaterialsByTextureResourceId(
  const std::vector<ResourceId>& textureResourceIds) const
{
  // Repeated ids must not repeat a material.
  const auto resourceIdSet =
    std::unordered_set<ResourceId>{textureResourceIds.begin(), textureResourceIds.end()};

  auto result = std::vector<const Material*>{};
  for (const auto& id : resourceIdSet)
  {
    const auto [first, last] = m_materialsByTextureResource.equal_range(id);
    for (auto it = first; it != last; ++it)
    {
      result.push_back(it->second);
    }
  }
  return result;
}

const std::vector<const Material*>& MaterialManager::materials() const
{
  return m_materials;
}

const std::vector<MaterialCollection>& MaterialManager::collections() const
{
  return m_collections;
}

uint64_t MaterialManager::catalogueRevision() const
{
  return m_catalogueRevision;
}

void MaterialManager::addMaterialCollection(MaterialCollection collection)
{
  const auto index = m_collections.size();
  m_collections.push_back(std::move(collection));

  m_logger.debug() << "Added material collection " << m_collections[index].path();
}

void MaterialManager::updateMaterials()
{
  m_materialsByName.clear();
  m_materials.clear();

  for (auto& collection : m_collections)
  {
    for (auto& material : collection.materials())
    {
      const auto key = kdl::str_to_lower(material.name());

      auto mIt = m_materialsByName.find(key);
      if (mIt != m_materialsByName.end())
      {
        mIt->second = &material;
      }
      else
      {
        m_materialsByName.insert(std::make_pair(key, &material));
      }
    }
  }

  m_materials =
    m_materialsByName | std::views::values
    | std::views::transform([](auto* t) { return const_cast<const Material*>(t); })
    | kdl::ranges::to<std::vector>();

  m_materialsByTextureResource.clear();
  m_materialsByTextureResource.reserve(m_materials.size());
  for (const auto* material : m_materials)
  {
    m_materialsByTextureResource.emplace(material->textureResource().id(), material);
  }
}
} // namespace tb::gl

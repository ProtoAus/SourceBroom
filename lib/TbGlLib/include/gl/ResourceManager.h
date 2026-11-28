/*
 Copyright (C) 2024 Kristian Duske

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

#include "base/Notifier.h"
#include "gl/Resource.h"
#include "gl/ResourceId.h"
#include "gl/ResourceLoadAdmission.h"

#include "kd/ranges/to.h"
#include "kd/reflection_impl.h"

#include <algorithm>
#include <chrono>
#include <memory>
#include <ranges>
#include <unordered_set>
#include <vector>

namespace tb::gl
{

class ResourceWrapperBase
{
public:
  virtual ~ResourceWrapperBase() = default;

  virtual const ResourceId& id() const = 0;

  virtual long useCount() const = 0;

  virtual bool isDropped() const = 0;
  virtual bool needsProcessing() const = 0;
  virtual ResourcePhase phase() const = 0;
  virtual ResourceMemoryUsage memoryUsage() const = 0;

  virtual void drop() = 0;
  virtual bool process(TaskRunner taskRunner, const ProcessContext& processContext) = 0;
};

template <typename T>
class ResourceWrapper : public ResourceWrapperBase
{
private:
  std::shared_ptr<Resource<T>> m_resource;

  kdl_reflect_inline(ResourceWrapper, m_resource);

public:
  explicit ResourceWrapper(std::shared_ptr<Resource<T>> resource)
    : m_resource{std::move(resource)}
  {
  }

  const ResourceId& id() const override { return m_resource->id(); }
  long useCount() const override { return m_resource.use_count(); }
  bool isDropped() const override { return m_resource->isDropped(); }
  bool needsProcessing() const override { return m_resource->needsProcessing(); }
  ResourcePhase phase() const override { return m_resource->phase(); }
  ResourceMemoryUsage memoryUsage() const override { return m_resource->memoryUsage(); }
  void drop() override { m_resource->drop(); }
  bool process(TaskRunner taskRunner, const ProcessContext& processContext) override
  {
    return m_resource->process(taskRunner, processContext);
  }
  std::optional<std::string> error() const
  {
    return std::visit(
      kdl::overload(
        [](const ResourceFailed& failed) { return std::optional{failed.error}; },
        [](const auto&) { return std::nullopt; }),
      m_resource->state());
  };
};

class ResourceManager
{
public:
  Notifier<const std::vector<ResourceId>&> resourcesWereProcessedNotifier;

private:
  std::vector<std::unique_ptr<ResourceWrapperBase>> m_resources;
  size_t m_nextResource = 0;
  std::unique_ptr<detail::ResourceLoadAdmission> m_loadAdmission;
  bool m_startedAsyncLoading = false;
  size_t m_deniedLoadStarts = 0;

public:
  // Experimental per-manager count policy. First enable before any async start,
  // since previously orphaned untracked jobs cannot be retroactively accounted.
  // Once enabled, disabling the limit keeps tracking all subsequent admissions.
  Result<void> setLoadLimit(const std::optional<size_t> limit)
  {
    if (limit && *limit == 0)
    {
      return Error{"Resource load limit must be positive"};
    }
    if (m_loadAdmission)
    {
      m_loadAdmission->setLimit(limit);
    }
    else if (limit)
    {
      if (m_startedAsyncLoading)
      {
        return Error{"Enable resource load admission before starting async loads"};
      }
      m_loadAdmission = std::make_unique<detail::ResourceLoadAdmission>(*limit);
    }
    return kdl::void_success;
  }
  std::optional<size_t> loadLimit() const
  {
    return m_loadAdmission ? m_loadAdmission->limit() : std::nullopt;
  }
  size_t activeLoadLeases() const
  {
    return m_loadAdmission ? m_loadAdmission->active() : 0;
  }
  size_t peakLoadLeases() const { return m_loadAdmission ? m_loadAdmission->peak() : 0; }
  bool loadAdmissionTracking() const { return bool(m_loadAdmission); }
  size_t deniedLoadStarts() const { return m_deniedLoadStarts; }

  bool needsProcessing() const
  {
    return std::ranges::any_of(m_resources, [](const auto& resourceWrapper) {
      return resourceWrapper->useCount() == 1 || resourceWrapper->needsProcessing();
    });
  }

  std::vector<const ResourceWrapperBase*> resources() const
  {
    return m_resources | std::views::transform([](const auto& resourceWrapper) {
             return static_cast<const ResourceWrapperBase*>(resourceWrapper.get());
           })
           | kdl::ranges::to<std::vector>();
  }

  // Explicit diagnostics only: unique IDs avoid double-counting aliases. This
  // allocates a temporary set but never consumes futures. Loading payload bytes
  // remain unknown until main-thread collection, not an empty-memory claim.
  ResourceSnapshot snapshot() const
  {
    auto result = ResourceSnapshot{};
    result.registeredEntries = m_resources.size();
    result.loadLimit = loadLimit();
    result.loadAdmissionTracking = loadAdmissionTracking();
    result.activeLoadLeases = activeLoadLeases();
    result.peakLoadLeases = peakLoadLeases();
    result.deniedLoadStarts = deniedLoadStarts();
    auto seen = std::unordered_set<ResourceId>{};
    seen.reserve(m_resources.size());
    for (const auto& resource : m_resources)
    {
      if (!seen.insert(resource->id()).second)
      {
        ++result.duplicateEntries;
        continue;
      }
      const auto phase = resource->phase();
      ++result.phases[static_cast<size_t>(phase)];
      if (phase == ResourcePhase::Unloaded)
      {
        resource->needsProcessing() ? ++result.requested : ++result.dormant;
      }
      const auto memory = resource->memoryUsage();
      result.cpuBufferBytes += memory.cpuBufferBytes;
      result.pendingUploadBytes += memory.pendingUploadBytes;
      result.residentBytesEstimate += memory.residentBytesEstimate;
      if (
        !memory.known || phase == ResourcePhase::Loading
        || phase == ResourcePhase::Unloaded)
      {
        ++result.unknownPayloadResources;
      }
    }
    return result;
  }

  template <typename ResourceT>
  void addResource(std::shared_ptr<Resource<ResourceT>> resource)
  {
    m_resources.push_back(
      std::make_unique<ResourceWrapper<ResourceT>>(std::move(resource)));
  }

  void process(
    TaskRunner taskRunner,
    const ProcessContext& processContext,
    std::optional<std::chrono::milliseconds> timeout = std::nullopt,
    ResourceProcessMetrics* metrics = nullptr)
  {
    const auto start = metrics ? std::chrono::steady_clock::now()
                               : std::chrono::steady_clock::time_point{};
    if (metrics)
    {
      *metrics = {};
    }
    const auto checkTimeout =
      timeout ? std::function{[timeout_ = *timeout,
                               startTime = std::chrono::steady_clock::now()]() {
        return std::chrono::steady_clock::now() - startTime < timeout_;
      }}
              : std::function{[]() { return true; }};

    auto processedResourceIds = std::vector<ResourceId>{};

    // Continue after the previous budget boundary. Restarting at the front can
    // starve later requested textures in large on-demand Source catalogs.
    auto remaining = m_resources.size();
    auto compact = false;
    auto deniedAdmission = false;
    auto afterLastAdmission = std::optional<size_t>{};
    while (remaining > 0 && !m_resources.empty() && checkTimeout())
    {
      if (m_nextResource >= m_resources.size())
      {
        m_nextResource = 0;
      }
      auto& resourceWrapper = m_resources[m_nextResource];
      if (metrics)
      {
        ++metrics->visited;
      }
      if (resourceWrapper->useCount() == 1 && !resourceWrapper->isDropped())
      {
        resourceWrapper->drop();
      }

      if (resourceWrapper->needsProcessing())
      {
        const auto phase = resourceWrapper->phase();
        auto lease = std::shared_ptr<void>{};
        auto admitted = true;
        if (phase == ResourcePhase::Unloaded && m_loadAdmission)
        {
          lease = m_loadAdmission->tryAcquire();
          admitted = bool(lease);
          if (!admitted)
          {
            deniedAdmission = true;
            ++m_deniedLoadStarts;
            if (metrics)
            {
              ++metrics->deniedLoadStarts;
            }
          }
          else
          {
            afterLastAdmission = m_nextResource + 1;
          }
        }
        auto admittedContext = std::optional<ProcessContext>{};
        if (lease)
        {
          admittedContext.emplace(
            ProcessContext{
              processContext.gl,
              processContext.errorHandler,
              std::move(lease),
              processContext.onDemandErrorHandler});
        }
        if (admitted && phase == ResourcePhase::Unloaded)
        {
          m_startedAsyncLoading = true;
        }
        const auto uploadBytes = metrics && phase == ResourcePhase::Loaded
                                   ? resourceWrapper->memoryUsage().pendingUploadBytes
                                   : 0;
        const auto uploadStart = metrics && phase == ResourcePhase::Loaded
                                   ? std::chrono::steady_clock::now()
                                   : std::chrono::steady_clock::time_point{};
        if (
          admitted
          && resourceWrapper->process(
            taskRunner, admittedContext ? *admittedContext : processContext))
        {
          processedResourceIds.push_back(resourceWrapper->id());
          if (metrics)
          {
            ++metrics->changed;
            if (
              phase == ResourcePhase::Unloaded
              && resourceWrapper->phase() == ResourcePhase::Loading)
            {
              ++metrics->loadsStarted;
            }
            if (phase == ResourcePhase::Loaded)
            {
              ++metrics->uploads;
              metrics->uploadBytes += uploadBytes;
              metrics->maxUploadElapsed = std::max(
                metrics->maxUploadElapsed,
                std::chrono::steady_clock::now() - uploadStart);
            }
          }
        }
      }

      compact =
        compact || (resourceWrapper->useCount() == 1 && resourceWrapper->isDropped());
      ++m_nextResource;
      --remaining;
    }
    if (remaining == 0 && deniedAdmission && afterLastAdmission)
    {
      // A full pass normally wraps to its start. Under a count limit, resume
      // after the last grant instead, so fresh low-index requests cannot steal
      // every newly freed slot. Budget-limited passes keep their existing cursor.
      m_nextResource = *afterLastAdmission;
    }
    if (compact)
    {
      // Erasing each dead entry shifts the remainder of a large catalog once
      // per texture. Compact once and preserve the next original queue position.
      const auto boundary = m_nextResource;
      auto write = size_t{0};
      auto next = size_t{0};
      for (auto read = size_t{0}; read < m_resources.size(); ++read)
      {
        if (m_resources[read]->useCount() == 1 && m_resources[read]->isDropped())
        {
          continue;
        }
        if (read < boundary)
        {
          ++next;
        }
        if (write != read)
        {
          m_resources[write] = std::move(m_resources[read]);
        }
        ++write;
      }
      m_resources.resize(write);
      m_nextResource = next;
    }

    if (!processedResourceIds.empty())
    {
      const auto notifyStart = metrics ? std::chrono::steady_clock::now()
                                       : std::chrono::steady_clock::time_point{};
      resourcesWereProcessedNotifier(processedResourceIds);
      if (metrics)
      {
        metrics->notificationElapsed = std::chrono::steady_clock::now() - notifyStart;
      }
    }
    if (metrics)
    {
      metrics->elapsed = std::chrono::steady_clock::now() - start;
    }
  }
};

} // namespace tb::gl

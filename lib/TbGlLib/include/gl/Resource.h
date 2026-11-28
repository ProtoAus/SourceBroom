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

#include "ResourceId.h"
#include "base/Macros.h"
#include "base/Result.h"
#include "gl/ResourceStats.h"

#include "kd/overload.h"
#include "kd/reflection_impl.h"
#include "kd/result.h"

#include <atomic>
#include <exception>
#include <functional>
#include <future>
#include <iostream>
#include <memory>
#include <variant>

namespace tb::gl
{
class Gl;

template <typename T>
using ResourceLoader = std::function<Result<T>()>;

enum class ResourceLoadingPolicy
{
  Eager,
  OnDemand
};

using ErrorHandler = std::function<void(const ResourceId&, const std::string&)>;

struct ProcessContext
{
  Gl& gl;
  ErrorHandler errorHandler;
  std::shared_ptr<void> loadingKeepAlive = {};
  // Optional. Receives the failures of on-demand resources instead of errorHandler.
  // Such a resource is only loaded because a view or a scene reference asked for it,
  // and a view presents the failure itself, so a caller may report these differently.
  ErrorHandler onDemandErrorHandler = {};
};

class TaskResult
{
private:
  // Kept in the actual polymorphic base so typed finishLoading casts stay valid.
  // Derived payload is destroyed before this ownership is released.
  std::shared_ptr<void> m_loadingKeepAlive;

public:
  virtual ~TaskResult() = default;
  void setLoadingKeepAlive(std::shared_ptr<void> keepAlive)
  {
    m_loadingKeepAlive = std::move(keepAlive);
  }
};

template <typename T>
class LoaderTaskResult : public TaskResult
{
private:
  Result<T> m_result;

public:
  explicit LoaderTaskResult(Result<T> result)
    : m_result{std::move(result)}
  {
  }

  Result<T>&& get() { return std::move(m_result); }
};

using Task = std::function<std::unique_ptr<TaskResult>()>;
using TaskRunner = std::function<std::future<std::unique_ptr<TaskResult>>(Task)>;

template <typename T>
struct ResourceUnloaded
{
  ResourceLoader<T> loader;

  kdl_reflect_inline_empty(ResourceUnloaded);
};

template <typename T>
struct ResourceLoading
{
  std::future<std::unique_ptr<TaskResult>> future;

  kdl_reflect_inline_empty(ResourceLoading);
};

template <typename T>
struct ResourceLoaded
{
  T resource;

  kdl_reflect_inline(ResourceLoaded, resource);
};

template <typename T>
struct ResourceReady
{
  T resource;

  kdl_reflect_inline(ResourceReady, resource);
};

template <typename T>
struct ResourceDropping
{
  T resource;

  kdl_reflect_inline(ResourceDropping, resource);
};

struct ResourceDropped
{
  kdl_reflect_inline_empty(ResourceDropped);
};

struct ResourceFailed
{
  std::string error;

  kdl_reflect_inline(ResourceFailed, error);
};

template <typename T>
using ResourceState = std::variant<
  ResourceUnloaded<T>,
  ResourceLoading<T>,
  ResourceLoaded<T>,
  ResourceReady<T>,
  ResourceDropping<T>,
  ResourceDropped,
  ResourceFailed>;

template <typename T>
std::ostream& operator<<(std::ostream& lhs, const ResourceState<T>& rhs)
{
  std::visit([&](const auto& x) { lhs << x; }, rhs);
  return lhs;
}

namespace detail
{

template <typename T>
Result<T> loadResource(const ResourceLoader<T>& loader)
{
  try
  {
    return loader();
  }
  catch (const std::exception& e)
  {
    return Error{"Resource loader threw: " + std::string{e.what()}};
  }
  catch (...)
  {
    return Error{"Resource loader threw an unknown exception"};
  }
}

template <typename T>
ResourceState<T> triggerLoading(
  ResourceUnloaded<T> state, TaskRunner taskRunner, std::shared_ptr<void> keepAlive = {})
{
  try
  {
    auto future = taskRunner([loader = std::move(state.loader), keepAlive]() {
      auto result = std::make_unique<LoaderTaskResult<T>>(loadResource<T>(loader));
      result->setLoadingKeepAlive(keepAlive);
      return result;
    });
    return ResourceLoading<T>{std::move(future)};
  }
  catch (const std::exception& e)
  {
    return ResourceFailed{"Resource scheduling failed: " + std::string{e.what()}};
  }
  catch (...)
  {
    return ResourceFailed{"Resource scheduling failed with an unknown exception"};
  }
}

template <typename T>
ResourceState<T> finishLoading(ResourceLoading<T> state)
{
  if (!state.future.valid())
  {
    return ResourceFailed{"Invalid future"};
  }
  if (state.future.wait_for(std::chrono::seconds{0}) == std::future_status::ready)
  {
    auto taskResult = std::unique_ptr<TaskResult>{};
    try
    {
      taskResult = state.future.get();
    }
    catch (const std::exception& e)
    {
      return ResourceFailed{"Resource future failed: " + std::string{e.what()}};
    }
    if (!taskResult)
    {
      return ResourceFailed{"Resource task returned no result"};
    }
    auto loaderTaskResult = static_cast<LoaderTaskResult<T>*>(taskResult.get());

    return std::move(loaderTaskResult->get())
           | kdl::transform([](auto value) -> ResourceState<T> {
               return ResourceLoaded<T>{std::move(value)};
             })
           | kdl::transform_error([](auto error) -> ResourceState<T> {
               return ResourceFailed{std::move(error.msg)};
             })
           | kdl::value();
  }
  return state;
}

template <typename T>
ResourceState<T> upload(ResourceLoaded<T> state, Gl& gl)
{
  state.resource.upload(gl);
  return ResourceReady<T>{std::move(state.resource)};
}

template <typename T>
ResourceState<T> triggerDropping(ResourceReady<T> state)
{
  return ResourceDropping<T>{std::move(state.resource)};
}

template <typename T>
ResourceState<T> drop(ResourceReady<T> state, Gl& gl)
{
  state.resource.drop(gl);
  return ResourceDropped{};
}

template <typename T>
ResourceState<T> drop(ResourceDropping<T> state, Gl& gl)
{
  state.resource.drop(gl);
  return ResourceDropped{};
}

} // namespace detail

/**
 * A resource that can be loaded, uploaded, and dropped.
 *
 * The following table shows the state transitions of a resource:
 *
 * | State          | Transition       | New state       |
 * |----------------|------------------|-----------------|
 * | Unloaded       | process          | Loading         |
 * | Loading        | process          | Loaded or Failed|
 * | Loaded         | process          | Ready           |
 * | Ready          | drop             | Dropping        |
 * | Dropping       | process          | Dropped         |
 * | Dropped        | -                | -               |
 * | Failed         | -                | -               |
 */
template <typename T>
class Resource
{
private:
  ResourceId m_id;
  ResourceState<T> m_state;
  ResourceLoadingPolicy m_loadingPolicy = ResourceLoadingPolicy::Eager;
  std::shared_ptr<std::atomic_bool> m_loadingRequested;
  std::shared_ptr<void> m_loadingKeepAlive;

  void releaseFinishedLoading()
  {
    if (
      std::holds_alternative<ResourceReady<T>>(m_state)
      || std::holds_alternative<ResourceFailed>(m_state)
      || std::holds_alternative<ResourceDropped>(m_state))
    {
      m_loadingKeepAlive.reset();
    }
  }

  kdl_reflect_inline(Resource, m_state);

public:
  explicit Resource(ResourceLoader<T> loader)
    : m_state(ResourceUnloaded<T>{std::move(loader)})
  {
  }

  explicit Resource(T resource)
    : m_state(ResourceLoaded<T>{std::move(resource)})
  {
  }

  moveOnly(Resource);

  const ResourceId& id() const { return m_id; }

  const ResourceState<T>& state() const { return m_state; }

  ResourcePhase phase() const { return static_cast<ResourcePhase>(m_state.index()); }

  ResourceMemoryUsage memoryUsage() const
  {
    if constexpr (requires(const T& value) { value.memoryUsage(); })
    {
      return std::visit(
        kdl::overload(
          [](const ResourceLoaded<T>& state) { return state.resource.memoryUsage(); },
          [](const ResourceReady<T>& state) { return state.resource.memoryUsage(); },
          [](const ResourceDropping<T>& state) { return state.resource.memoryUsage(); },
          [](const auto&) { return ResourceMemoryUsage{.known = true}; }),
        m_state);
    }
    return {};
  }

  // Set before publishing a resource. Requests may also come from scene references.
  void setLoadingPolicy(const ResourceLoadingPolicy policy)
  {
    if (policy == ResourceLoadingPolicy::OnDemand && !m_loadingRequested)
    {
      m_loadingRequested = std::make_shared<std::atomic_bool>(false);
    }
    m_loadingPolicy = policy;
  }
  void requestLoading()
  {
    if (m_loadingRequested)
    {
      m_loadingRequested->store(true, std::memory_order_relaxed);
    }
  }

  const T* get() const
  {
    return std::visit(
      kdl::overload(
        [](const ResourceLoaded<T>& state) -> const T* { return &state.resource; },
        [](const ResourceReady<T>& state) -> const T* { return &state.resource; },
        [](const auto&) -> const T* { return nullptr; }),
      m_state);
  }

  T* get()
  {
    return std::visit(
      kdl::overload(
        [](ResourceLoaded<T>& state) -> T* { return &state.resource; },
        [](ResourceReady<T>& state) -> T* { return &state.resource; },
        [](auto&) -> T* { return nullptr; }),
      m_state);
  }

  bool isLoaded() const
  {
    return std::visit(
      kdl::overload(
        [](const ResourceUnloaded<T>&) { return false; },
        [](const ResourceLoading<T>&) { return false; },
        [](const ResourceLoaded<T>&) { return true; },
        [](const ResourceReady<T>&) { return true; },
        [](const ResourceDropping<T>&) { return false; },
        [](const ResourceDropped&) { return false; },
        [](const ResourceFailed&) { return false; }),
      m_state);
  }

  bool isDropped() const { return std::holds_alternative<ResourceDropped>(m_state); }

  bool needsProcessing() const
  {
    if (std::holds_alternative<ResourceUnloaded<T>>(m_state))
    {
      return m_loadingPolicy == ResourceLoadingPolicy::Eager
             || (m_loadingRequested && m_loadingRequested->load(std::memory_order_relaxed));
    }
    return !std::holds_alternative<ResourceReady<T>>(m_state)
           && !std::holds_alternative<ResourceFailed>(m_state);
  }

  bool process(TaskRunner taskRunner, const ProcessContext& context)
  {
    const auto previousStateIndex = m_state.index();
    if (std::holds_alternative<ResourceUnloaded<T>>(m_state) && needsProcessing())
    {
      m_loadingKeepAlive = context.loadingKeepAlive;
    }
    m_state = std::visit(
      kdl::overload(
        [&](ResourceUnloaded<T> state) -> ResourceState<T> {
          if (!needsProcessing())
          {
            return state;
          }
          return detail::triggerLoading(std::move(state), taskRunner, m_loadingKeepAlive);
        },
        [&](ResourceLoading<T> state) -> ResourceState<T> {
          return detail::finishLoading(std::move(state));
        },
        [&](ResourceLoaded<T> state) -> ResourceState<T> {
          return detail::upload(std::move(state), context.gl);
        },
        [&](ResourceDropping<T> state) -> ResourceState<T> {
          return detail::drop(std::move(state), context.gl);
        },
        [](auto state) -> ResourceState<T> { return state; }),
      std::move(m_state));

    releaseFinishedLoading();
    if (previousStateIndex != m_state.index())
    {
      if (const auto* failedState = std::get_if<ResourceFailed>(&m_state))
      {
        const auto& handler = m_loadingPolicy == ResourceLoadingPolicy::OnDemand
                                  && context.onDemandErrorHandler
                                ? context.onDemandErrorHandler
                                : context.errorHandler;
        handler(m_id, failedState->error);
      }
      return true;
    }

    return false;
  }

  void drop()
  {
    m_state = std::visit(
      kdl::overload(
        [](ResourceLoaded<T>) -> ResourceState<T> { return ResourceDropped{}; },
        [](ResourceReady<T> state) -> ResourceState<T> {
          return detail::triggerDropping(std::move(state));
        },
        [&](ResourceDropping<T> state) -> ResourceState<T> { return state; },
        [](auto) -> ResourceState<T> { return ResourceDropped{}; }),
      std::move(m_state));
    releaseFinishedLoading();
  }

  void loadSync()
  {
    m_state = std::visit(
      kdl::overload(
        [&](ResourceUnloaded<T> state) -> ResourceState<T> {
          return detail::loadResource<T>(state.loader)
                 | kdl::transform([](auto value) -> ResourceState<T> {
                     return ResourceLoaded<T>{std::move(value)};
                   })
                 | kdl::transform_error([](auto error) -> ResourceState<T> {
                     return ResourceFailed{std::move(error.msg)};
                   })
                 | kdl::value();
        },
        [](auto state) -> ResourceState<T> { return state; }),
      std::move(m_state));
    releaseFinishedLoading();
  }

  void uploadSync(Gl& gl)
  {
    m_state = std::visit(
      kdl::overload(
        [&](ResourceLoaded<T> state) -> ResourceState<T> {
          return detail::upload(std::move(state), gl);
        },
        [](auto state) -> ResourceState<T> { return state; }),
      std::move(m_state));
    releaseFinishedLoading();
  }

  void dropSync(Gl& gl)
  {
    m_state = std::visit(
      kdl::overload(
        [&](ResourceReady<T> state) -> ResourceState<T> {
          return detail::drop(std::move(state), gl);
        },
        [&](ResourceDropping<T> state) -> ResourceState<T> {
          return detail::drop(std::move(state), gl);
        },
        [](auto) -> ResourceState<T> { return ResourceDropped{}; }),
      std::move(m_state));
    releaseFinishedLoading();
  }
};

template <typename T>
Resource(T) -> Resource<T>;

template <typename T>
std::ostream& operator<<(std::ostream& lhs, const std::shared_ptr<Resource<T>>& rhs)
{
  if (rhs)
  {
    lhs << *rhs;
  }
  else
  {
    lhs << "nullptr";
  }
  return lhs;
}

} // namespace tb::gl

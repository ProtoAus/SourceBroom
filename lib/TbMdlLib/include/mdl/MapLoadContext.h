/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include <exception>
#include <functional>
#include <stdexcept>
#include <stop_token>
#include <string>
#include <string_view>
#include <vector>

namespace tb::mdl
{
inline constexpr std::string_view MapLoadCancelledMessage = "Map loading cancelled.";

class MapLoadCancelled : public std::exception
{
public:
  const char* what() const noexcept override { return MapLoadCancelledMessage.data(); }
};

class MapLoadWorkError : public std::runtime_error
{
public:
  using std::runtime_error::runtime_error;
};

/**
 * Constructor-only asset work policy. The default stays synchronous for headless
 * tools/tests. A supplied executor may run work elsewhere, but MUST invoke it once
 * and join before returning/throwing. Never retain this context in a loaded Map.
 * Callers using another thread must supply a thread-safe logger.
 */
struct MapLoadContext
{
  std::stop_token stopToken;
  std::function<void(std::string_view, const std::function<void()>&)> execute;
  // Steam app IDs of gameinfo.txt mounts the user switched off for this game. Given
  // with the load because the content is indexed while the map is constructed.
  std::vector<std::string> disabledSourceMounts = {};

  void checkCancelled() const
  {
    if (stopToken.stop_requested())
    {
      throw MapLoadCancelled{};
    }
  }

  void perform(const std::string_view label, const std::function<void()>& work) const
  {
    checkCancelled();
    auto completed = false;
    auto started = false;
    const auto task = [&] {
      if (started)
      {
        throw std::logic_error{"Asset work invoked more than once"};
      }
      started = true;
      checkCancelled();
      work();
      checkCancelled();
      completed = true;
    };
    try
    {
      if (execute)
      {
        execute(label, task);
      }
      else
      {
        task();
      }
      if (!completed)
      {
        throw std::logic_error{"Asset executor returned without completing its task"};
      }
    }
    catch (const MapLoadCancelled&)
    {
      throw;
    }
    catch (const std::exception& e)
    {
      throw MapLoadWorkError{
        "Source content loading failed (" + std::string{label} + "): " + e.what()};
    }
    catch (...)
    {
      throw MapLoadWorkError{
        "Source content loading failed (" + std::string{label} + "): unknown error"};
    }
    checkCancelled();
  }
};
} // namespace tb::mdl

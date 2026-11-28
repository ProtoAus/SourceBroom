/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "gl/ResourceId.h"

#include <thread>
#include <unordered_set>
#include <vector>

#include <catch2/catch_test_macros.hpp>

namespace tb::gl
{
TEST_CASE("ResourceId concurrent allocation remains unique")
{
  auto ids = std::vector<std::vector<size_t>>(4);
  auto workers = std::vector<std::jthread>{};
  for (auto& lane : ids)
  {
    workers.emplace_back([&lane] {
      for (auto i = 0; i < 1000; ++i)
      {
        lane.push_back(std::hash<ResourceId>{}(ResourceId{}));
      }
    });
  }
  for (auto& worker : workers)
  {
    worker.join();
  }
  auto unique = std::unordered_set<size_t>{};
  for (const auto& lane : ids)
  {
    unique.insert(lane.begin(), lane.end());
  }
  CHECK(unique.size() == 4000);
  CHECK_FALSE(unique.contains(0));
}
} // namespace tb::gl

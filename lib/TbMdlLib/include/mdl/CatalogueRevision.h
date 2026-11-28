/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include <atomic>
#include <cstdint>

namespace tb::mdl
{

// A number that no other caller in this process receives. A manager that hands out
// pointers into storage it can replace stamps each replacement with one. A view that
// borrowed pointers then sees that they are stale by comparing revisions, even when a
// new manager was created at the address of the old one.
inline uint64_t nextCatalogueRevision()
{
  static auto next = std::atomic<uint64_t>{0};
  return next.fetch_add(1, std::memory_order_relaxed) + 1;
}

} // namespace tb::mdl

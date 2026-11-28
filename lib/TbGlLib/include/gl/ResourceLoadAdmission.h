/*
 SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include <atomic>
#include <cstddef>
#include <memory>
#include <optional>

namespace tb::gl::detail
{

// Acquired/configured on the manager thread; the last owner can release on any
// worker. The ledger outlives its manager while tasks/results still hold a lease.
// This bounds admitted jobs/backlog, not bytes or process-wide work.
class ResourceLoadAdmission
{
private:
  struct Ledger
  {
    std::atomic_size_t active{0};
    std::atomic_size_t peak{0};
  };
  struct Lease
  {
    std::shared_ptr<Ledger> ledger;
    explicit Lease(std::shared_ptr<Ledger> value)
      : ledger{std::move(value)}
    {
      const auto active = ledger->active.fetch_add(1, std::memory_order_relaxed) + 1;
      auto peak = ledger->peak.load(std::memory_order_relaxed);
      while (
        peak < active
        && !ledger->peak.compare_exchange_weak(peak, active, std::memory_order_relaxed))
      {
      }
    }
    ~Lease() { ledger->active.fetch_sub(1, std::memory_order_relaxed); }
  };
  std::shared_ptr<Ledger> m_ledger = std::make_shared<Ledger>();
  std::optional<size_t> m_limit;

public:
  explicit ResourceLoadAdmission(const size_t limit)
    : m_limit{limit}
  {
  }
  void setLimit(std::optional<size_t> limit) { m_limit = limit; }
  std::optional<size_t> limit() const { return m_limit; }
  size_t active() const { return m_ledger->active.load(std::memory_order_relaxed); }
  size_t peak() const { return m_ledger->peak.load(std::memory_order_relaxed); }
  std::shared_ptr<void> tryAcquire()
  {
    if (m_limit && active() >= *m_limit)
    {
      return {};
    }
    return std::make_shared<Lease>(m_ledger);
  }
};

} // namespace tb::gl::detail

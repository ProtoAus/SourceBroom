/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include "base/Result.h"
#include "mdl/LoadMaterialCollections.h"

#include <atomic>
#include <filesystem>
#include <functional>
#include <optional>
#include <stop_token>
#include <string>
#include <thread>
#include <vector>

namespace tb::ui
{
// GUI-owned, joined worker. Query must own/pin its filesystem or have a caller
// that cancels and joins BEFORE invalidating that filesystem and its logger.
// The worker never calls widgets, emits Qt signals or publishes partial models.
class SourceMaterialCatalogueTask
{
public:
  using Query = std::function<Result<mdl::PreparedSourceMaterialPaths>(std::stop_token)>;

private:
  std::optional<Result<mdl::PreparedSourceMaterialPaths>> m_result;
  std::atomic_bool m_finished{false};
  bool m_taken = false;
  std::jthread m_worker;

public:
  explicit SourceMaterialCatalogueTask(Query query);
  ~SourceMaterialCatalogueTask();
  SourceMaterialCatalogueTask(const SourceMaterialCatalogueTask&) = delete;
  SourceMaterialCatalogueTask& operator=(const SourceMaterialCatalogueTask&) = delete;

  bool finished() const;
  void requestStop();
  // Used at owner/filesystem lifetime boundaries; may wait for the current OS call.
  void cancelAndWait();
  // GUI thread only. Once-only; cancellation before consumption beats success.
  std::optional<Result<mdl::PreparedSourceMaterialPaths>> takeResult();
};
} // namespace tb::ui

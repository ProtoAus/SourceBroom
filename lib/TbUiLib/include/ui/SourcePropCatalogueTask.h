/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include "base/Result.h"
#include "ui/SourcePropFolderList.h"
#include "ui/SourcePropModelList.h"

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
struct SourcePropCatalogue
{
  SourcePropModelList::PreparedPaths entries;
  SourcePropFolderList::PreparedFolders folders;
};

// GUI-owned, joined worker. Query must own/pin its filesystem or have a caller
// that cancels and joins BEFORE invalidating that filesystem and its logger.
// The worker never calls widgets, emits Qt signals or publishes partial models.
class SourcePropCatalogueTask
{
public:
  using Query =
    std::function<Result<std::vector<std::filesystem::path>>(std::stop_token)>;

private:
  std::optional<Result<SourcePropCatalogue>> m_result;
  std::atomic_bool m_finished{false};
  bool m_taken = false;
  std::jthread m_worker;

public:
  explicit SourcePropCatalogueTask(Query query);
  ~SourcePropCatalogueTask();
  SourcePropCatalogueTask(const SourcePropCatalogueTask&) = delete;
  SourcePropCatalogueTask& operator=(const SourcePropCatalogueTask&) = delete;

  bool finished() const;
  void requestStop();
  // Used at owner/filesystem lifetime boundaries; may wait for the current OS call.
  void cancelAndWait();
  // GUI thread only. Once-only; cancellation before consumption beats success.
  std::optional<Result<SourcePropCatalogue>> takeResult();
};
} // namespace tb::ui

/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "ui/SourcePropCatalogueTask.h"

#include "kd/contracts.h"
#include "kd/result.h"

#include <exception>
#include <limits>
#include <set>
#include <utility>

namespace tb::ui
{
namespace
{
Result<SourcePropCatalogue> prepareCatalogue(
  std::vector<std::filesystem::path> paths, const std::stop_token stopToken)
{
  if (paths.size() > std::size_t(std::numeric_limits<int>::max()))
  {
    return Error{"Source model catalogue exceeds the supported row count"};
  }
  auto entries = SourcePropModelList::preparePaths(std::move(paths), stopToken);
  if (!entries)
  {
    return Error{"Source model catalogue cancelled"};
  }
  auto folders = std::set<std::string>{};
  for (const auto& entry : *entries)
  {
    auto slash = entry.name.rfind('/');
    while (slash != std::string::npos && slash > 0)
    {
      if (stopToken.stop_requested())
      {
        return Error{"Source model catalogue cancelled"};
      }
      auto folder = entry.name.substr(0, slash);
      const auto inserted = folders.insert(std::move(folder)).second;
      // Reserve row zero for the all-folders choice. Refuse, never truncate.
      if (folders.size() >= std::size_t(std::numeric_limits<int>::max()))
      {
        return Error{"Source model folders exceed the supported row count"};
      }
      // Earlier entries completed their chains; no ancestor work remains here.
      if (!inserted)
      {
        break;
      }
      slash = entry.name.rfind('/', slash - 1);
    }
  }
  if (stopToken.stop_requested())
  {
    return Error{"Source model catalogue cancelled"};
  }
  auto preparedFolders = SourcePropFolderList::PreparedFolders{};
  preparedFolders.reserve(folders.size());
  for (const auto& folder : folders)
  {
    if (stopToken.stop_requested())
    {
      return Error{"Source model catalogue cancelled"};
    }
    preparedFolders.push_back(QString::fromStdString(folder));
  }
  if (stopToken.stop_requested())
  {
    return Error{"Source model catalogue cancelled"};
  }
  return SourcePropCatalogue{std::move(*entries), std::move(preparedFolders)};
}
} // namespace

SourcePropCatalogueTask::SourcePropCatalogueTask(Query query)
{
  contract_pre(bool(query));
  m_worker =
    std::jthread{[this, query = std::move(query)](const std::stop_token stopToken) {
      auto result = Result<SourcePropCatalogue>{Error{"Source model catalogue failed"}};
      try
      {
        result = query(stopToken) | kdl::and_then([&](auto paths) {
                   return prepareCatalogue(std::move(paths), stopToken);
                 });
      }
      catch (const std::exception& error)
      {
        result = Error{std::string{"Source model catalogue failed: "} + error.what()};
      }
      catch (...)
      {
        result = Error{"Source model catalogue failed with an unknown exception"};
      }
      m_result.emplace(std::move(result));
      m_finished.store(true, std::memory_order_release);
    }};
}

SourcePropCatalogueTask::~SourcePropCatalogueTask()
{
  cancelAndWait();
}

bool SourcePropCatalogueTask::finished() const
{
  return !m_taken && m_finished.load(std::memory_order_acquire);
}

void SourcePropCatalogueTask::requestStop()
{
  m_worker.request_stop();
}

void SourcePropCatalogueTask::cancelAndWait()
{
  requestStop();
  if (m_worker.joinable())
  {
    m_worker.join();
  }
  m_taken = true;
  m_result.reset();
}

std::optional<Result<SourcePropCatalogue>> SourcePropCatalogueTask::takeResult()
{
  if (!finished())
  {
    return std::nullopt;
  }
  if (m_worker.joinable())
  {
    m_worker.join();
  }
  m_taken = true;
  if (m_worker.get_stop_token().stop_requested())
  {
    m_result.reset();
    return Result<SourcePropCatalogue>{Error{"Source model catalogue cancelled"}};
  }
  return std::exchange(m_result, std::nullopt);
}
} // namespace tb::ui

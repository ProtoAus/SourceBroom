/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "ui/SourceMaterialCatalogueTask.h"

#include "kd/contracts.h"
#include "kd/result.h"

#include <exception>
#include <utility>

namespace tb::ui
{
SourceMaterialCatalogueTask::SourceMaterialCatalogueTask(Query query)
{
  contract_pre(bool(query));
  m_worker =
    std::jthread{[this, query = std::move(query)](const std::stop_token stopToken) {
      auto result = Result<mdl::PreparedSourceMaterialPaths>{
        Error{"Source material catalogue failed"}};
      try
      {
        result = query(stopToken);
      }
      catch (const std::exception& error)
      {
        result = Error{std::string{"Source material catalogue failed: "} + error.what()};
      }
      catch (...)
      {
        result = Error{"Source material catalogue failed with an unknown exception"};
      }
      m_result.emplace(std::move(result));
      m_finished.store(true, std::memory_order_release);
    }};
}

SourceMaterialCatalogueTask::~SourceMaterialCatalogueTask()
{
  cancelAndWait();
}

bool SourceMaterialCatalogueTask::finished() const
{
  return !m_taken && m_finished.load(std::memory_order_acquire);
}

void SourceMaterialCatalogueTask::requestStop()
{
  m_worker.request_stop();
}

void SourceMaterialCatalogueTask::cancelAndWait()
{
  requestStop();
  if (m_worker.joinable())
  {
    m_worker.join();
  }
  m_taken = true;
  m_result.reset();
}

std::optional<Result<mdl::PreparedSourceMaterialPaths>> SourceMaterialCatalogueTask::
  takeResult()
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
    return Result<mdl::PreparedSourceMaterialPaths>{
      Error{"Source material catalogue cancelled"}};
  }
  return std::exchange(m_result, std::nullopt);
}
} // namespace tb::ui

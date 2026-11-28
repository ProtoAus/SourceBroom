/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "ui/SourcePropModelList.h"

#include "kd/contracts.h"
#include "kd/string_compare.h"
#include "kd/string_utils.h"

#include <algorithm>
#include <limits>
#include <utility>

namespace tb::ui
{
SourcePropModelList::SourcePropModelList(QObject* parent)
  : QAbstractListModel{parent}
{
}

std::optional<SourcePropModelList::PreparedPaths> SourcePropModelList::preparePaths(
  std::vector<std::filesystem::path> paths, const std::stop_token stopToken)
{
  contract_pre(paths.size() <= std::size_t(std::numeric_limits<int>::max()));
  auto entries = PreparedPaths{};
  entries.reserve(paths.size());
  for (auto& path : paths)
  {
    if (stopToken.stop_requested())
    {
      return std::nullopt;
    }
    auto name = path.generic_string();
    auto label = QString::fromStdString(name);
    entries.push_back({std::move(path), std::move(name), std::move(label)});
  }
  return stopToken.stop_requested() ? std::nullopt : std::optional{std::move(entries)};
}

void SourcePropModelList::setPaths(std::vector<std::filesystem::path> paths)
{
  auto prepared = preparePaths(std::move(paths));
  contract_assert(prepared.has_value());
  setPreparedPaths(std::move(*prepared));
}

void SourcePropModelList::setPreparedPaths(PreparedPaths entries)
{
  contract_pre(entries.size() <= std::size_t(std::numeric_limits<int>::max()));
  beginResetModel();
  m_entries = std::move(entries);
  m_visible = matchingRows();
  endResetModel();
}

void SourcePropModelList::setFilter(std::string folder, std::string query)
{
  if (m_folder == folder && m_query == query)
  {
    return;
  }
  m_folder = std::move(folder);
  m_query = std::move(query);
  // Split once per query, not once per model on each keystroke.
  m_terms = kdl::str_split(m_query, " \t\r\n");
  auto visible = matchingRows();
  beginResetModel();
  m_visible = std::move(visible);
  endResetModel();
}

std::vector<std::size_t> SourcePropModelList::matchingRows() const
{
  auto result = std::vector<std::size_t>{};
  result.reserve(m_entries.size());
  for (auto i = std::size_t{0}; i < m_entries.size(); ++i)
  {
    const auto& name = m_entries[i].name;
    if (!m_folder.empty()
        && (!kdl::ci::str_is_prefix(name, m_folder)
            || (m_folder.back() != '/'
                && (name.size() <= m_folder.size() || name[m_folder.size()] != '/'))))
    {
      continue;
    }
    if (std::ranges::all_of(m_terms, [&](const auto& term) {
          return kdl::ci::str_contains(name, term);
        }))
    {
      result.push_back(i);
    }
  }
  return result;
}

std::filesystem::path SourcePropModelList::path(const QModelIndex& index) const
{
  return index.model() == this && index.isValid() && index.column() == 0
             && index.row() >= 0 && index.row() < rowCount()
           ? m_entries[m_visible[std::size_t(index.row())]].path
           : std::filesystem::path{};
}

QModelIndex SourcePropModelList::indexForPath(const std::filesystem::path& path) const
{
  const auto it = std::ranges::find_if(
    m_visible, [&](const auto row) { return m_entries[row].path == path; });
  return it != m_visible.end() ? index(int(it - m_visible.begin()), 0) : QModelIndex{};
}

int SourcePropModelList::rowCount(const QModelIndex& parent) const
{
  return parent.isValid() ? 0 : int(m_visible.size());
}

QVariant SourcePropModelList::data(const QModelIndex& index, const int role) const
{
  if (
    index.model() != this || !index.isValid() || index.column() != 0 || index.row() < 0
    || index.row() >= rowCount())
  {
    return {};
  }
  switch (role)
  {
  case Qt::DisplayRole:
  case Qt::UserRole:
  case Qt::ToolTipRole:
  case Qt::AccessibleTextRole:
  case Qt::AccessibleDescriptionRole:
    return m_entries[m_visible[std::size_t(index.row())]].label;
  default:
    return {};
  }
}
} // namespace tb::ui

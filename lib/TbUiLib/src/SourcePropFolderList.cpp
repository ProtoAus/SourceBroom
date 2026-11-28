/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "ui/SourcePropFolderList.h"

#include "kd/contracts.h"

#include <limits>
#include <utility>

namespace tb::ui
{
SourcePropFolderList::SourcePropFolderList(QObject* parent)
  : QAbstractListModel{parent}
{
}

void SourcePropFolderList::setFolders(PreparedFolders folders, QString allFoldersLabel)
{
  contract_pre(folders.size() < std::size_t(std::numeric_limits<int>::max()));
  beginResetModel();
  m_folders = std::move(folders);
  m_allFoldersLabel = std::move(allFoldersLabel);
  endResetModel();
}

void SourcePropFolderList::clear()
{
  beginResetModel();
  m_folders.clear();
  m_allFoldersLabel.reset();
  endResetModel();
}

int SourcePropFolderList::rowCount(const QModelIndex& parent) const
{
  return parent.isValid() || !m_allFoldersLabel ? 0 : int(m_folders.size()) + 1;
}

QVariant SourcePropFolderList::data(const QModelIndex& index, const int role) const
{
  if (
    index.model() != this || !index.isValid() || index.column() != 0 || index.row() < 0
    || index.row() >= rowCount())
  {
    return {};
  }
  switch (role)
  {
  case Qt::UserRole:
    return index.row() == 0 ? QString{} : m_folders[std::size_t(index.row() - 1)];
  case Qt::DisplayRole:
  case Qt::ToolTipRole:
  case Qt::AccessibleTextRole:
  case Qt::AccessibleDescriptionRole:
    return index.row() == 0 ? *m_allFoldersLabel
                            : m_folders[std::size_t(index.row() - 1)];
  default:
    return {};
  }
}
} // namespace tb::ui

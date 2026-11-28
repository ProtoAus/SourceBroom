/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include <QAbstractListModel>
#include <QString>

#include <optional>
#include <vector>

namespace tb::ui
{
// Owned metadata only: labels and UserRole paths share the prepared QString value.
// No per-folder QObject/items or asset loading, including on demand-data queries.
class SourcePropFolderList : public QAbstractListModel
{
public:
  using PreparedFolders = std::vector<QString>;

private:
  PreparedFolders m_folders;
  std::optional<QString> m_allFoldersLabel;

public:
  explicit SourcePropFolderList(QObject* parent = nullptr);
  // Includes an extra row for the GUI-translated all-folders label.
  void setFolders(PreparedFolders folders, QString allFoldersLabel);
  void clear();

  int rowCount(const QModelIndex& parent = {}) const override;
  QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
};
} // namespace tb::ui

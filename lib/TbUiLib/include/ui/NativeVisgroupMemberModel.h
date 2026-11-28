/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include <QAbstractTableModel>

#include "mdl/Map_NativeVisgroups.h"

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace tb::ui
{
// Immutable display-only observations, not edit admission. Text is formatted only
// for requested cells, not for every member during each document notification.
class NativeVisgroupMemberModel : public QAbstractTableModel
{
  std::shared_ptr<const mdl::NativeVisgroupView> m_view;
  std::vector<std::size_t> m_rows;
  std::vector<int> m_rowForMember;
  std::map<mdl::NativeVisgroupMemberId, std::size_t> m_indices;
  std::string m_query;
  std::vector<std::string> m_terms;
  int m_activeCount = 0;

public:
  explicit NativeVisgroupMemberModel(QObject* parent = nullptr);
  void setView(std::shared_ptr<const mdl::NativeVisgroupView> view);
  // All terms must match native ID, owner ID or a direct visgroup reference.
  // Filtering uses metadata only, never per-cell display/visibility formatting.
  void setFilter(std::string query);
  int activeMemberCount() const;
  std::optional<mdl::NativeVisgroupMemberId> memberId(const QModelIndex& index) const;
  QModelIndex indexForMember(const mdl::NativeVisgroupMemberId& id) const;

  int rowCount(const QModelIndex& parent = {}) const override;
  int columnCount(const QModelIndex& parent = {}) const override;
  QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
  QVariant headerData(
    int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;

private:
  void rebuildRows();
  int metadataIndex(const QModelIndex& index) const;
};
} // namespace tb::ui

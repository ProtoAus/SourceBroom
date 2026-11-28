/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "ui/NativeVisgroupMemberModel.h"

#include <QStringList>

#include "kd/string_compare.h"
#include "kd/string_utils.h"

#include <algorithm>
#include <utility>

namespace tb::ui
{
namespace
{
QString kindText(const mdl::NativeVisgroupMemberKind kind)
{
  switch (kind)
  {
  case mdl::NativeVisgroupMemberKind::WorldSolid:
    return QObject::tr("World solid");
  case mdl::NativeVisgroupMemberKind::PointEntity:
    return QObject::tr("Point entity");
  case mdl::NativeVisgroupMemberKind::BrushEntity:
    return QObject::tr("Whole brush entity");
  case mdl::NativeVisgroupMemberKind::InternalSolid:
    return QObject::tr("Internal solid");
  case mdl::NativeVisgroupMemberKind::Group:
    return QObject::tr("Native group");
  case mdl::NativeVisgroupMemberKind::Unsupported:
    return QObject::tr("Unsupported");
  }
  return {};
}
QString flagText(const std::optional<bool> flag)
{
  return !flag   ? QObject::tr("not set")
         : *flag ? QObject::tr("shown")
                 : QObject::tr("hidden");
}
QString causes(const mdl::NativeVisibility& mask)
{
  auto result = QStringList{};
  if (mask.wrapper)
  {
    result << QObject::tr("wrapper");
  }
  if (mask.manual)
  {
    result << QObject::tr("manual");
  }
  if (mask.automatic)
  {
    result << QObject::tr("automatic");
  }
  return result.empty() ? QObject::tr("none") : result.join(", ");
}
} // namespace

NativeVisgroupMemberModel::NativeVisgroupMemberModel(QObject* parent)
  : QAbstractTableModel{parent}
{
}

void NativeVisgroupMemberModel::setView(
  std::shared_ptr<const mdl::NativeVisgroupView> view)
{
  auto indices = std::map<mdl::NativeVisgroupMemberId, std::size_t>{};
  if (view)
  {
    for (auto i = std::size_t{0}; i < view->metadata.members.size(); ++i)
    {
      indices.emplace(view->metadata.members[i].id, i);
    }
  }
  beginResetModel();
  m_view = std::move(view);
  m_indices = std::move(indices);
  rebuildRows();
  endResetModel();
}

void NativeVisgroupMemberModel::setFilter(std::string query)
{
  if (m_query == query)
  {
    return;
  }
  m_query = std::move(query);
  m_terms = kdl::str_split(m_query, " \t\r\n");
  beginResetModel();
  rebuildRows();
  endResetModel();
}

int NativeVisgroupMemberModel::activeMemberCount() const
{
  return m_activeCount;
}

void NativeVisgroupMemberModel::rebuildRows()
{
  m_rows.clear();
  m_rowForMember.clear();
  m_activeCount = 0;
  if (!m_view)
  {
    return;
  }
  const auto& members = m_view->metadata.members;
  m_rows.reserve(members.size());
  m_rowForMember.resize(members.size(), -1);
  for (auto i = std::size_t{0}; i < members.size(); ++i)
  {
    const auto& member = members[i];
    if (!member.active)
    {
      continue;
    }
    ++m_activeCount;
    const auto* owner = static_cast<const mdl::NativeVisgroupMember*>(nullptr);
    if (!m_terms.empty() && member.owner)
    {
      const auto found = m_indices.find(*member.owner);
      if (found != m_indices.end())
      {
        owner = &members[found->second];
      }
    }
    if (std::ranges::all_of(m_terms, [&](const auto& term) {
          return kdl::ci::str_contains(member.nativeId, term)
                 || (owner && kdl::ci::str_contains(owner->nativeId, term))
                 || std::ranges::any_of(member.memberships, [&](const auto& ref) {
                      return kdl::ci::str_contains(ref, term);
                    });
        }))
    {
      m_rowForMember[i] = int(m_rows.size());
      m_rows.push_back(i);
    }
  }
}

int NativeVisgroupMemberModel::metadataIndex(const QModelIndex& index) const
{
  return index.model() == this && index.isValid() && index.column() >= 0
             && index.column() < columnCount() && index.row() >= 0
             && index.row() < rowCount()
           ? int(m_rows[std::size_t(index.row())])
           : -1;
}

std::optional<mdl::NativeVisgroupMemberId> NativeVisgroupMemberModel::memberId(
  const QModelIndex& index) const
{
  const auto i = metadataIndex(index);
  return i >= 0 ? std::optional{m_view->metadata.members[std::size_t(i)].id}
                : std::nullopt;
}

QModelIndex NativeVisgroupMemberModel::indexForMember(
  const mdl::NativeVisgroupMemberId& id) const
{
  const auto found = m_indices.find(id);
  if (found == m_indices.end())
  {
    return {};
  }
  const auto row = m_rowForMember[found->second];
  return row >= 0 ? index(row, 0) : QModelIndex{};
}

int NativeVisgroupMemberModel::rowCount(const QModelIndex& parent) const
{
  return parent.isValid() ? 0 : int(m_rows.size());
}

int NativeVisgroupMemberModel::columnCount(const QModelIndex& parent) const
{
  return parent.isValid() ? 0 : 3;
}

QVariant NativeVisgroupMemberModel::data(const QModelIndex& index, const int role) const
{
  const auto row = metadataIndex(index);
  if (row < 0)
  {
    return {};
  }
  if (role == Qt::UserRole)
  {
    return row;
  }
  if (
    role != Qt::DisplayRole && role != Qt::ToolTipRole && role != Qt::AccessibleTextRole
    && role != Qt::AccessibleDescriptionRole)
  {
    return {};
  }
  const auto i = std::size_t(row);
  const auto& member = m_view->metadata.members[i];
  if (index.column() == 0)
  {
    auto identity = kindText(member.kind) + " " + QString::fromStdString(member.nativeId);
    if (member.owner)
    {
      const auto owner = m_indices.find(*member.owner);
      if (owner != m_indices.end())
      {
        identity +=
          tr(" / owner %1")
            .arg(
              QString::fromStdString(m_view->metadata.members[owner->second].nativeId));
      }
    }
    return identity;
  }
  if (index.column() == 1)
  {
    auto refs = QStringList{};
    for (const auto& ref : member.memberships)
    {
      refs << QString::fromStdString(ref);
    }
    return refs.join(", ");
  }
  auto reason = tr("Own manual %1; auto %2; wrapper %3.")
                  .arg(
                    flagText(member.manualShown),
                    flagText(member.autoShown),
                    member.wrapperHidden ? tr("hidden") : tr("none"));
  const auto* display = i < m_view->members.size() && m_view->members[i].id == member.id
                          ? &m_view->members[i]
                          : nullptr;
  reason += display && display->effectiveNativeVisibility
              ? tr(" Effective native (including inherited): %1.")
                  .arg(causes(*display->effectiveNativeVisibility))
              : tr(" Effective native: unknown (unprojected).");
  reason +=
    display && display->sessionVisible
      ? (*display->sessionVisible ? tr(" Session shown.") : tr(" Session hidden."))
      : tr(" Session unknown.");
  if (!member.editable)
  {
    reason += tr(" Protected: %1 %2")
                .arg(
                  QString::fromStdString(member.refusalReason),
                  QString::fromStdString(member.contextRefusalReason));
  }
  return reason;
}

QVariant NativeVisgroupMemberModel::headerData(
  const int section, const Qt::Orientation orientation, const int role) const
{
  if (orientation != Qt::Horizontal || role != Qt::DisplayRole)
  {
    return {};
  }
  switch (section)
  {
  case 0:
    return tr("Member / owner");
  case 1:
    return tr("Direct references");
  case 2:
    return tr("Visibility / protection");
  default:
    return {};
  }
}
} // namespace tb::ui

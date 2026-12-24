/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include <QWidget>

#include "base/NotifierConnection.h"
#include "mdl/Map_NativeVisgroups.h"

#include <array>
#include <functional>
#include <memory>

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QShowEvent;
class QTreeWidget;
class QTreeView;
class QTimer;

namespace tb::ui
{
class MapDocument;
class NativeVisgroupMemberModel;
class NativeVisgroupEditor : public QWidget
{
  Q_OBJECT
private:
  MapDocument& m_document;
  NotifierConnection m_connections;
  std::shared_ptr<const mdl::NativeVisgroupView> m_view =
    std::make_shared<const mdl::NativeVisgroupView>();
  uint64_t m_rowRevision = 0;
  QTimer* m_refreshTimer = nullptr;
  bool m_refreshOnShow = false;
  bool m_refreshPending = false;
  std::function<void()> m_pendingAction;
  QPushButton* m_pendingButton = nullptr;
  QTreeWidget* m_tree;
  QTreeView* m_members;
  NativeVisgroupMemberModel* m_memberModel;
  QLineEdit* m_memberFilter;
  QLabel* m_memberCount;
  QComboBox* m_parent;
  QLineEdit* m_newName;
  QLineEdit* m_name;
  std::array<QSpinBox*, 3> m_color;
  QLabel* m_colorState;
  QLabel* m_summary;
  QLabel* m_status;
  QPushButton* m_create;
  QPushButton* m_apply;
  QPushButton* m_setColor;
  QPushButton* m_delete;
  QPushButton* m_show;
  QPushButton* m_hide;
  QPushButton* m_assignSelection;
  QPushButton* m_unassignSelection;
  QPushButton* m_assignMembers;
  QPushButton* m_unassignMembers;

public:
  explicit NativeVisgroupEditor(MapDocument& document, QWidget* parent = nullptr);

protected:
  void showEvent(QShowEvent* event) override;

private:
  void deferRefresh(const QString& message);
  void requestRefresh();
  void refresh(bool selectCreated = false);
  void rebindMembers(const std::function<void()>& update);
  void updateMemberActions();
  void showRows();
  int recordIndex() const;
  void dispatch(const mdl::NativeVisgroupRequest& request);
};
} // namespace tb::ui

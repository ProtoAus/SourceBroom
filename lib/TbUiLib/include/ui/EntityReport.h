/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include <QDialog>

#include "base/NotifierConnection.h"

#include <vector>

class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSortFilterProxyModel;
class QTableView;
class QTimer;

namespace tb::mdl
{
class Node;
}

namespace tb::ui
{
class AppController;
class EntityReportModel;
class MapView;
class MapWindow;
class SourceModelPreview;

/** Browse placed VMF entities. Changing the report cursor never changes the map. */
class EntityReport : public QDialog
{
  Q_OBJECT
private:
  MapWindow& m_window;
  MapView& m_view;
  EntityReportModel* m_model = nullptr;
  QSortFilterProxyModel* m_sort = nullptr;
  QTableView* m_table = nullptr;
  QLineEdit* m_search = nullptr;
  QComboBox* m_filter = nullptr;
  QLabel* m_count = nullptr;
  QPlainTextEdit* m_details = nullptr;
  SourceModelPreview* m_preview = nullptr;
  QLabel* m_hint = nullptr;
  QPushButton* m_goTo = nullptr;
  QPushButton* m_select = nullptr;
  QTimer* m_refresh = nullptr;
  NotifierConnection m_connections;

public:
  EntityReport(AppController& appController, MapWindow& window, MapView& view);
  void focusSearch();

private:
  void showEvent(QShowEvent* event) override;
  void requestRefresh();
  void refresh(bool reload);
  void inspect();
  void goToEntity();
  std::vector<mdl::Node*> selectionNodes() const;
  void updateSelectionAction();
  void selectInMap();
};
} // namespace tb::ui

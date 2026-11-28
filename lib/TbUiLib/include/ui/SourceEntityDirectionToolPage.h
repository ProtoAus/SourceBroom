/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once
#include <QWidget>

#include "base/NotifierConnection.h"
#include "ui/SourceEntityDirectionTool.h"

class QLabel;
class QComboBox;
namespace tb::ui
{
class MapDocument;
class SourceEntityDirectionToolPage : public QWidget
{
  MapDocument& m_document;
  SourceEntityDirectionTool& m_tool;
  QLabel* m_label;
  QComboBox* m_mode;
  bool m_refreshQueued = false;
  uint64_t m_generation = 0;
  uint64_t m_transactionGeneration = 0;
  std::optional<SourceEntityDirectionTarget> m_presented;
  NotifierConnection m_connection;
  NotifierConnection m_scopeConnection;
  void queueRefresh();
  void refresh();
  void bindScope();
  void chooseMode(int mode);

public:
  SourceEntityDirectionToolPage(
    MapDocument& document, SourceEntityDirectionTool& tool, QWidget* parent = nullptr);
};
} // namespace tb::ui

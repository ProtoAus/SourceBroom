/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <QWidget>

#include "base/NotifierConnection.h"

class QComboBox;
class QToolButton;
namespace tb::ui
{
class MapDocument;
class SignalDelayer;
class SourceLightmapControls : public QWidget
{
  MapDocument& m_document;
  QComboBox* m_scale = nullptr;
  QToolButton* m_painter = nullptr;
  SignalDelayer* m_delayer = nullptr;
  NotifierConnection m_connection;
  bool m_updating = false;
  bool m_restorePaintFocus = false;

public:
  explicit SourceLightmapControls(MapDocument& document, QWidget* parent = nullptr);

private:
  void refreshDelayed();
  void refresh();
  void applyScale();
};
} // namespace tb::ui

/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include <QWidget>

#include "base/NotifierConnection.h"

namespace tb::ui
{
class MapDocument;

class SourceSurfPresets : public QWidget
{
private:
  NotifierConnection m_connections;

public:
  explicit SourceSurfPresets(MapDocument& document, QWidget* parent = nullptr);
};
} // namespace tb::ui

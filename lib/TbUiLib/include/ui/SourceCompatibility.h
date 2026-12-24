/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include <QWidget>

#include "base/NotifierConnection.h"

namespace tb::mdl
{
class Map;
}

namespace tb::ui
{
class MapDocument;

class SourceCompatibility : public QWidget
{
  Q_OBJECT
private:
  NotifierConnection m_connections;

public:
  explicit SourceCompatibility(MapDocument& document, QWidget* parent = nullptr);

private:
  static QString check(const mdl::Map& map);
};
} // namespace tb::ui

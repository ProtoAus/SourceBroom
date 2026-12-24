/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include <QWidget>

#include "base/NotifierConnection.h"

#include <string>
#include <string_view>

namespace tb::ui
{
class MapDocument;

// Explicitly target worldspawn, even if a brush or point entity is selected.
bool setSourceWorldField(
  MapDocument& document, std::string_view key, const std::string& value);
void browseSourceSkyboxes(MapDocument& document, QWidget* parent);

class SourceWorldEditor : public QWidget
{
private:
  NotifierConnection m_connections;

public:
  explicit SourceWorldEditor(MapDocument& document, QWidget* parent = nullptr);
};
} // namespace tb::ui

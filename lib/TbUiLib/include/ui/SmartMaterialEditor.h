/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include "ui/SmartPropertyEditor.h"

#include <functional>
#include <optional>
#include <string>
#include <vector>

class QLabel;
class QPushButton;

namespace tb::ui
{
class MapDocument;

/**
 * Opens a picture browser for keys that the entity definition declares as a material or
 * decal.
 */
class SmartMaterialEditor : public SmartPropertyEditor
{
  Q_OBJECT
public:
  // Asks the user for a material, given the current one and whether the key takes a
  // decal.
  using Chooser = std::function<std::optional<std::string>(const std::string&, bool)>;

private:
  Chooser m_chooser;
  QLabel* m_label;
  QPushButton* m_button;
  QPushButton* m_overlaySize;
  QPushButton* m_overlayCover;

public:
  explicit SmartMaterialEditor(MapDocument& document, QWidget* parent = nullptr);

  void setChooser(Chooser chooser);

private:
  bool takesDecal() const;
  bool isForOverlays();
  void choose();
  void doUpdateVisual(const std::vector<mdl::EntityNodeBase*>& nodes) override;
};
} // namespace tb::ui

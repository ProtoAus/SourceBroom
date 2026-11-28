/* Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include <QWidget>

#include "base/NotifierConnection.h"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>

class QAbstractButton;
class QButtonGroup;
class QComboBox;
class QLabel;
class QToolButton;
class QResizeEvent;

namespace tb::mdl
{
class BrushNode;
}

namespace tb::ui
{
class MapDocument;
class SignalDelayer;
class SliderField;
struct SourceDisplacementBrushSettings;

// The displacement paint settings, in the spirit of Hammer's Paint Geometry window:
// Raise, Lower, Level, Smooth and Blend, with radius and strength sliders, and whether
// selected displacements show their wireframe. Embedded to the right of Shape, it
// shows Create for a creatable face, or painting settings for displacement faces.
// It edits the document-local brush settings without adding a viewport row.
class SourceDisplacementPaintBar : public QWidget
{
  Q_OBJECT
private:
  MapDocument& m_document;
  QWidget* m_creationControls = nullptr;
  QComboBox* m_creationPower = nullptr;
  QAbstractButton* m_create = nullptr;
  struct CreationIntent
  {
    std::size_t generation;
    uint64_t mapGeneration;
    uint64_t transactionGeneration;
    const mdl::BrushNode* node;
    std::size_t sideBinding;
    std::size_t power;
  };
  std::optional<CreationIntent> m_creationIntent;
  std::size_t m_generation = 0;
  QWidget* m_paintControls = nullptr;
  // One button per SourceDisplacementBrushMode, in its order.
  std::array<QToolButton*, 5> m_modeButtons = {};
  QButtonGroup* m_modes = nullptr;
  SliderField* m_radius = nullptr;
  SliderField* m_strength = nullptr;
  SliderField* m_level = nullptr;
  QWidget* m_seamControls = nullptr;
  QToolButton* m_sew = nullptr;
  std::optional<std::size_t> m_sewIntent;
  QToolButton* m_wireframe = nullptr;
  QLabel* m_status = nullptr;
  bool m_wanted = false;
  bool m_updating = false;
  bool m_compact = false;
  SignalDelayer* m_refreshDelayer = nullptr;
  NotifierConnection m_notifierConnection;

public:
  explicit SourceDisplacementPaintBar(MapDocument& document, QWidget* parent = nullptr);

  // Whether Create or the paint settings should be shown for this selection.
  bool wanted() const;

signals:
  void wantedChanged(bool wanted);

private:
  void resizeEvent(QResizeEvent* event) override;
  void createGui();
  void connectObservers();
  void invalidateCreationIntent();
  void refreshDelayed();
  void refresh();
  void apply(const std::function<void(SourceDisplacementBrushSettings&)>& change);
};

} // namespace tb::ui

/* Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include <QPointer>
#include <QWidget>

#include <optional>

class QLineEdit;

namespace tb::ui
{

// A number shown as a slider: a bar filled to the value within the slider range, with
// the label and value on it. Dragging sets the value under the cursor, the mouse wheel
// steps it, and a click without dragging opens it for typing, which may go beyond the
// slider range (within the limits). Enter or leaving the field applies a typed value,
// Escape discards it. It takes no keyboard focus except while typing, and gives focus
// back afterwards, so a click on it does not cost the map view its next click.
class SliderField : public QWidget
{
  Q_OBJECT
private:
  QString m_label;
  QString m_suffix;
  double m_minimum = 0.0;
  double m_maximum = 100.0;
  double m_sliderMinimum = 0.0;
  double m_sliderMaximum = 100.0;
  double m_singleStep = 1.0;
  int m_decimals = 1;
  double m_value = 0.0;

  QLineEdit* m_editor = nullptr;
  QPointer<QWidget> m_focusBeforeEditing;
  std::optional<int> m_pressX;
  bool m_dragging = false;
  bool m_finishing = false;

public:
  explicit SliderField(QWidget* parent = nullptr);

  void setLabel(const QString& label);
  void setSuffix(const QString& suffix);
  void setDecimals(int decimals);
  // The limits of the value; a value outside is clamped.
  void setRange(double minimum, double maximum);
  // The values the bar spans, inside the limits.
  void setSliderRange(double minimum, double maximum);
  void setSingleStep(double step);

  double minimum() const;
  double maximum() const;
  double value() const;
  QString text() const;
  bool editing() const;

  // Rounded to the decimals and clamped to the limits; valueChanged if it changed.
  void setValue(double value);
  // Opens the field for typing, as a click does.
  void startEditing();

  QSize sizeHint() const override;
  QSize minimumSizeHint() const override;

signals:
  void valueChanged(double value);

protected:
  void paintEvent(QPaintEvent* event) override;
  void mousePressEvent(QMouseEvent* event) override;
  void mouseMoveEvent(QMouseEvent* event) override;
  void mouseReleaseEvent(QMouseEvent* event) override;
  void wheelEvent(QWheelEvent* event) override;
  void resizeEvent(QResizeEvent* event) override;
  bool eventFilter(QObject* watched, QEvent* event) override;

private:
  double fraction() const;
  double valueAt(int x) const;
  QString number(double value) const;
  void finishEditing(bool apply);
};

} // namespace tb::ui

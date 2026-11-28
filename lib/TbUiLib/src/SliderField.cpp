/* Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later */
#include "ui/SliderField.h"

#include <QApplication>
#include <QKeyEvent>
#include <QLineEdit>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

namespace tb::ui
{
namespace
{
// Movement before a press counts as a drag rather than a click.
constexpr auto DragThreshold = 3;
constexpr auto Padding = 6;
} // namespace

SliderField::SliderField(QWidget* parent)
  : QWidget{parent}
  , m_editor{new QLineEdit{this}}
{
  setFocusPolicy(Qt::NoFocus);
  setCursor(Qt::SizeHorCursor);
  setAttribute(Qt::WA_Hover);
  m_editor->hide();
  m_editor->setFrame(false);
  m_editor->setAlignment(Qt::AlignCenter);
  m_editor->installEventFilter(this);
  connect(m_editor, &QLineEdit::editingFinished, this, [this] { finishEditing(true); });
}

void SliderField::setLabel(const QString& label)
{
  m_label = label;
  updateGeometry();
  update();
}

void SliderField::setSuffix(const QString& suffix)
{
  m_suffix = suffix;
  updateGeometry();
  update();
}

void SliderField::setDecimals(const int decimals)
{
  m_decimals = std::clamp(decimals, 0, 6);
  setValue(m_value);
  updateGeometry();
  update();
}

void SliderField::setRange(const double minimum, const double maximum)
{
  m_minimum = std::min(minimum, maximum);
  m_maximum = std::max(minimum, maximum);
  setSliderRange(m_sliderMinimum, m_sliderMaximum);
  setValue(m_value);
  updateGeometry();
}

void SliderField::setSliderRange(const double minimum, const double maximum)
{
  m_sliderMinimum = std::clamp(std::min(minimum, maximum), m_minimum, m_maximum);
  m_sliderMaximum = std::clamp(std::max(minimum, maximum), m_minimum, m_maximum);
  update();
}

void SliderField::setSingleStep(const double step)
{
  m_singleStep = std::abs(step);
}

double SliderField::minimum() const
{
  return m_minimum;
}

double SliderField::maximum() const
{
  return m_maximum;
}

double SliderField::value() const
{
  return m_value;
}

QString SliderField::text() const
{
  auto result = number(m_value) + m_suffix;
  return m_label.isEmpty() ? result : m_label + "  " + result;
}

bool SliderField::editing() const
{
  return m_editor->isVisible();
}

void SliderField::setValue(const double value)
{
  if (!std::isfinite(value))
  {
    return;
  }
  const auto scale = std::pow(10.0, m_decimals);
  auto next = std::round(value * scale) / scale;
  next = std::clamp(next, m_minimum, m_maximum);
  if (next != m_value)
  {
    m_value = next;
    update();
    emit valueChanged(m_value);
  }
}

void SliderField::startEditing()
{
  if (!isEnabled() || editing())
  {
    return;
  }
  m_focusBeforeEditing = QApplication::focusWidget();
  m_editor->setText(number(m_value));
  m_editor->setGeometry(rect().adjusted(2, 2, -2, -2));
  m_editor->show();
  m_editor->setFocus(Qt::MouseFocusReason);
  m_editor->selectAll();
}

QSize SliderField::sizeHint() const
{
  const auto metrics = fontMetrics();
  // Room for the widest value of the slider range, and some for typing more digits.
  const auto widest = std::max(
    {metrics.horizontalAdvance(number(m_sliderMaximum)),
     metrics.horizontalAdvance(number(m_sliderMinimum)),
     metrics.horizontalAdvance(number(m_value))});
  const auto label = m_label.isEmpty() ? 0 : metrics.horizontalAdvance(m_label + "  ");
  return {
    label + widest + metrics.horizontalAdvance(m_suffix) + 2 * Padding + 8,
    std::max(metrics.height() + 8, 22)};
}

QSize SliderField::minimumSizeHint() const
{
  return sizeHint();
}

void SliderField::paintEvent(QPaintEvent*)
{
  auto painter = QPainter{this};
  painter.setRenderHint(QPainter::Antialiasing);
  const auto group = isEnabled() ? QPalette::Normal : QPalette::Disabled;
  const auto frame = QRectF{rect()}.adjusted(0.5, 0.5, -0.5, -0.5);
  auto outline = QPainterPath{};
  outline.addRoundedRect(frame, 3, 3);

  // On the button colour, with a brighter fill than the highlight itself, so that the
  // level reads at a glance in dark themes too.
  painter.fillPath(outline, palette().color(group, QPalette::Button));
  auto fill = palette().color(group, QPalette::Highlight).lighter(135);
  fill.setAlpha(isEnabled() ? 230 : 90);
  painter.save();
  painter.setClipPath(outline);
  painter.fillRect(
    QRectF{frame.left(), frame.top(), frame.width() * fraction(), frame.height()}, fill);
  painter.restore();
  painter.setPen(
    palette().color(group, underMouse() ? QPalette::Highlight : QPalette::Dark));
  painter.drawPath(outline);

  if (!editing())
  {
    painter.setPen(palette().color(group, QPalette::ButtonText));
    painter.drawText(rect().adjusted(Padding, 0, -Padding, 0), Qt::AlignCenter, text());
  }
}

void SliderField::mousePressEvent(QMouseEvent* event)
{
  if (event->button() != Qt::LeftButton || editing())
  {
    QWidget::mousePressEvent(event);
    return;
  }
  m_pressX = int(event->position().x());
  m_dragging = false;
  event->accept();
}

void SliderField::mouseMoveEvent(QMouseEvent* event)
{
  if (!m_pressX || !(event->buttons() & Qt::LeftButton))
  {
    QWidget::mouseMoveEvent(event);
    return;
  }
  const auto x = int(event->position().x());
  m_dragging = m_dragging || std::abs(x - *m_pressX) >= DragThreshold;
  if (m_dragging)
  {
    setValue(valueAt(x));
  }
  event->accept();
}

void SliderField::mouseReleaseEvent(QMouseEvent* event)
{
  if (event->button() != Qt::LeftButton || !m_pressX)
  {
    QWidget::mouseReleaseEvent(event);
    return;
  }
  const auto clicked = !m_dragging;
  m_pressX.reset();
  m_dragging = false;
  if (clicked)
  {
    startEditing();
  }
  event->accept();
}

void SliderField::wheelEvent(QWheelEvent* event)
{
  if (!isEnabled() || editing())
  {
    QWidget::wheelEvent(event);
    return;
  }
  const auto steps = event->angleDelta().y() / 120.0;
  if (steps != 0.0)
  {
    setValue(m_value + steps * m_singleStep);
  }
  event->accept();
}

void SliderField::resizeEvent(QResizeEvent* event)
{
  QWidget::resizeEvent(event);
  m_editor->setGeometry(rect().adjusted(2, 2, -2, -2));
}

bool SliderField::eventFilter(QObject* watched, QEvent* event)
{
  if (watched == m_editor && event->type() == QEvent::KeyPress)
  {
    if (static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape)
    {
      finishEditing(false);
      return true;
    }
  }
  return QWidget::eventFilter(watched, event);
}

double SliderField::fraction() const
{
  const auto span = m_sliderMaximum - m_sliderMinimum;
  return span > 0 ? std::clamp((m_value - m_sliderMinimum) / span, 0.0, 1.0) : 0.0;
}

double SliderField::valueAt(const int x) const
{
  const auto t = std::clamp(double(x) / std::max(1, width()), 0.0, 1.0);
  return m_sliderMinimum + t * (m_sliderMaximum - m_sliderMinimum);
}

QString SliderField::number(const double value) const
{
  return QLocale{}.toString(value, 'f', m_decimals);
}

void SliderField::finishEditing(const bool apply)
{
  // Hiding the editor takes its focus, which finishes editing a second time.
  if (m_finishing || !editing())
  {
    return;
  }
  m_finishing = true;
  if (apply)
  {
    auto text = m_editor->text().trimmed();
    if (!m_suffix.isEmpty() && text.endsWith(m_suffix.trimmed()))
    {
      text.chop(m_suffix.trimmed().size());
    }
    auto ok = false;
    auto typed = QLocale{}.toDouble(text, &ok);
    if (!ok)
    {
      typed = QLocale::c().toDouble(text, &ok);
    }
    if (ok)
    {
      setValue(typed);
    }
  }
  m_editor->hide();
  if (m_focusBeforeEditing && m_focusBeforeEditing != m_editor)
  {
    m_focusBeforeEditing->setFocus(Qt::OtherFocusReason);
  }
  m_focusBeforeEditing.clear();
  m_finishing = false;
  update();
}

} // namespace tb::ui

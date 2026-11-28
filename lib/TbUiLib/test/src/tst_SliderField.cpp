/* Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later */
#include <QApplication>
#include <QLineEdit>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTest>
#include <QWheelEvent>

#include "ui/SliderField.h"

#include <cmath>

#include <catch2/catch_test_macros.hpp>

namespace tb::ui
{

TEST_CASE("SliderField")
{
  auto window = QWidget{};
  auto* other = new QLineEdit{&window}; // Has the focus before the slider is used.
  auto* slider = new SliderField{&window};
  slider->setLabel("Radius");
  slider->setSuffix(" u");
  slider->setRange(1, 1000);
  slider->setSliderRange(0, 100);
  slider->setDecimals(0);
  slider->setSingleStep(8);
  slider->setValue(50);
  slider->setGeometry(0, 40, 200, 24);
  other->setGeometry(0, 0, 200, 24);
  window.resize(220, 80);
  window.show();
  const auto hide = qScopeGuard([&] { window.hide(); });
  window.activateWindow();
  REQUIRE(QTest::qWaitForWindowActive(&window));
  other->setFocus();
  REQUIRE(QTest::qWaitFor([&] { return other->hasFocus(); }, 1000));
  auto changes = QSignalSpy{slider, &SliderField::valueChanged};
  auto* editor = slider->findChild<QLineEdit*>();
  REQUIRE(editor);

  SECTION("shows its label, value and suffix, and takes no focus")
  {
    CHECK(slider->text() == "Radius  50 u");
    CHECK(slider->focusPolicy() == Qt::NoFocus);
    CHECK_FALSE(slider->editing());
  }

  SECTION("values are rounded and kept within the limits")
  {
    slider->setValue(12.6);
    CHECK(slider->value() == 13);
    slider->setValue(0);
    CHECK(slider->value() == 1);
    slider->setValue(5000);
    CHECK(slider->value() == 1000);
    CHECK(changes.count() == 3);
    slider->setValue(1000); // Unchanged: no signal.
    CHECK(changes.count() == 3);
  }

  SECTION("dragging sets the value under the cursor, within the slider range")
  {
    QTest::mousePress(slider, Qt::LeftButton, {}, QPoint{100, 12});
    QTest::mouseMove(slider, QPoint{150, 12});
    CHECK(slider->value() == 75);
    QTest::mouseMove(slider, QPoint{20, 12});
    CHECK(std::abs(slider->value() - 10) <= 1); // Within a pixel of the cursor.
    QTest::mouseRelease(slider, Qt::LeftButton, {}, QPoint{20, 12});
    CHECK_FALSE(slider->editing()); // A drag is not a click.
    CHECK(other->hasFocus());
  }

  SECTION("a click opens it for typing; Enter applies, also beyond the slider range")
  {
    QTest::mouseClick(slider, Qt::LeftButton, {}, QPoint{100, 12});
    REQUIRE(slider->editing());
    CHECK(slider->value() == 50); // The click itself changes nothing.
    CHECK(editor->hasFocus());
    CHECK(editor->selectedText() == "50");
    QTest::keyClicks(editor, "640");
    QTest::keyClick(editor, Qt::Key_Return);
    CHECK_FALSE(slider->editing());
    CHECK(slider->value() == 640);
    CHECK(other->hasFocus()); // Focus goes back where it was.
  }

  SECTION("Escape discards what was typed")
  {
    slider->startEditing();
    REQUIRE(slider->editing());
    QTest::keyClicks(editor, "7");
    QTest::keyClick(editor, Qt::Key_Escape);
    CHECK_FALSE(slider->editing());
    CHECK(slider->value() == 50);
    CHECK(changes.count() == 0);
  }

  SECTION("text that is not a number changes nothing; a typed suffix is fine")
  {
    slider->startEditing();
    QTest::keyClicks(editor, "wide");
    QTest::keyClick(editor, Qt::Key_Return);
    CHECK(slider->value() == 50);
    slider->startEditing();
    QTest::keyClicks(editor, "96 u");
    QTest::keyClick(editor, Qt::Key_Return);
    CHECK(slider->value() == 96);
  }

  SECTION("the mouse wheel steps the value")
  {
    auto up = QWheelEvent{
      QPointF{100, 12},
      slider->mapToGlobal(QPointF{100, 12}),
      QPoint{},
      QPoint{0, 120},
      Qt::NoButton,
      Qt::NoModifier,
      Qt::NoScrollPhase,
      false};
    QApplication::sendEvent(slider, &up);
    CHECK(slider->value() == 58);
  }

  SECTION("a disabled slider neither drags nor opens")
  {
    slider->setEnabled(false);
    QTest::mouseClick(slider, Qt::LeftButton, {}, QPoint{100, 12});
    CHECK_FALSE(slider->editing());
    QTest::mousePress(slider, Qt::LeftButton, {}, QPoint{100, 12});
    QTest::mouseMove(slider, QPoint{150, 12});
    QTest::mouseRelease(slider, Qt::LeftButton, {}, QPoint{150, 12});
    CHECK(slider->value() == 50);
  }
}

} // namespace tb::ui

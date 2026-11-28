/*
 SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <QApplication>
#include <QDialog>
#include <QTest>
#include <QWidget>

#include "ui/WidgetShowObserver.h"

#include <memory>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

namespace tb::ui
{
TEST_CASE("WidgetShowObserver binds one matching Show and both lifetimes")
{
  auto calls = 0;
  SECTION("hidden and unrelated widgets do not trigger; matching Show is one-shot")
  {
    auto dialog = QDialog{};
    dialog.setAttribute(Qt::WA_DontShowOnScreen);
    auto observer = WidgetShowObserver<QDialog>{[&](auto& shown) {
      CHECK(&shown == &dialog);
      CHECK(shown.isVisible());
      ++calls;
    }};
    QApplication::processEvents();
    CHECK(calls == 0);
    CHECK_FALSE(observer.observed());
    auto unrelated = QWidget{};
    unrelated.setAttribute(Qt::WA_DontShowOnScreen);
    unrelated.show();
    QApplication::processEvents();
    CHECK(calls == 0);
    CHECK_FALSE(observer.observed());
    dialog.show();
    REQUIRE(QTest::qWaitFor([&] { return calls == 1; }, 1000));
    CHECK(observer.observed());
    dialog.hide();
    dialog.show();
    QApplication::processEvents();
    CHECK(calls == 1);
  }
  SECTION("queued inspection cannot outlive either object")
  {
    const auto retireObserver = GENERATE(false, true);
    CAPTURE(retireObserver);
    auto dialog = std::make_unique<QDialog>();
    auto observer =
      std::make_unique<WidgetShowObserver<QDialog>>([&](auto&) { ++calls; });
    // Queue the probe without native show/setup reentry, then retire before delivery.
    auto show = QEvent{QEvent::Show};
    QApplication::sendEvent(dialog.get(), &show);
    REQUIRE(observer->observed());
    REQUIRE(calls == 0);
    if (retireObserver)
    {
      observer.reset();
    }
    else
    {
      dialog.reset();
    }
    auto barrier = false;
    auto context = QObject{};
    QTimer::singleShot(0, &context, [&] { barrier = true; });
    REQUIRE(QTest::qWaitFor([&] { return barrier; }, 1000));
    QApplication::sendPostedEvents();
    CHECK(calls == 0);
  }
}
} // namespace tb::ui

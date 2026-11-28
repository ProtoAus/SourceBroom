/*
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include <QCoreApplication>
#include <QEvent>
#include <QObject>
#include <QPointer>
#include <QTimer>

#include <functional>
#include <utility>

namespace tb::ui
{
// Scoped, UI-thread-only, one-shot probe for the next matching widget Show.
// Unlike a timer started before exec(), this cannot inspect before construction.
// The callback is bound to both observer and widget lifetimes. Callers must check
// their observed counts, avoid throwing through Qt, and close even on failed checks.
template <typename Widget>
class WidgetShowObserver : public QObject
{
private:
  bool m_active = true;
  bool m_observed = false;
  std::function<void(Widget&)> m_inspect;

  bool eventFilter(QObject* watched, QEvent* event) override
  {
    if (!m_observed && event->type() == QEvent::Show)
    {
      if (auto* widget = qobject_cast<Widget*>(watched))
      {
        m_observed = true;
        QTimer::singleShot(0, this, [this, widget = QPointer<Widget>{widget}] {
          if (m_active && widget)
          {
            m_inspect(*widget.data());
          }
        });
      }
    }
    return false;
  }

public:
  explicit WidgetShowObserver(std::function<void(Widget&)> inspect)
    : m_inspect{std::move(inspect)}
  {
    QCoreApplication::instance()->installEventFilter(this);
  }
  ~WidgetShowObserver() override
  {
    m_active = false;
    QCoreApplication::instance()->removeEventFilter(this);
  }

  bool observed() const { return m_observed; }
};
} // namespace tb::ui

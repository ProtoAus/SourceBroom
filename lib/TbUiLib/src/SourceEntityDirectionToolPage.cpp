/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "ui/SourceEntityDirectionToolPage.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QSignalBlocker>
#include <QTimer>

#include "mdl/CommandProcessor.h"
#include "mdl/Map.h"
#include "ui/MapDocument.h"

namespace tb::ui
{
SourceEntityDirectionToolPage::SourceEntityDirectionToolPage(
  MapDocument& document, SourceEntityDirectionTool& tool, QWidget* parent)
  : QWidget{parent}
  , m_document{document}
  , m_tool{tool}
  , m_label{new QLabel{this}}
  , m_mode{new QComboBox{this}}
{
  setObjectName("sourceEntityDirectionToolPage");
  m_mode->setObjectName("sourceEntityDirectionMode");
  m_mode->addItems({tr("Direction"), tr("Up"), tr("Down")});
  m_mode->setToolTip(tr(
    "Up/Down use Source's special direction values. Direction returns to 0 degrees; drag "
    "the rings to aim. Scalar angle has a yaw ring only."));
  auto* hint = new QLabel{tr("Drag rings to aim"), this};
  hint->setToolTip(tr(
    "Only the selected property changes. Brush geometry and other direction keys stay "
    "untouched. Angle snapping follows the grid setting."));
  auto* layout = new QHBoxLayout{this};
  layout->setContentsMargins(0, 0, 0, 0);
  layout->addWidget(m_label);
  layout->addWidget(m_mode);
  layout->addWidget(hint);
  layout->addStretch();
  connect(
    m_mode, &QComboBox::activated, this, &SourceEntityDirectionToolPage::chooseMode);
  const auto changed = [this](auto&&...) { queueRefresh(); };
  m_connection += tool.toolActivatedNotifier.connect(changed);
  m_connection += tool.toolDeactivatedNotifier.connect(changed);
  m_connection += document.entityDirectionPropertyDidChangeNotifier.connect(changed);
  m_connection += document.selectionDidChangeNotifier.connect(changed);
  m_connection += document.documentDidChangeNotifier.connect(changed);
  m_connection += document.documentWillChangeMapNotifier.connect([this] {
    m_scopeConnection.disconnect();
    m_presented.reset();
    queueRefresh();
  });
  m_connection += document.documentWasLoadedNotifier.connect([this] {
    bindScope();
    queueRefresh();
  });
  bindScope();
  refresh();
}
void SourceEntityDirectionToolPage::bindScope()
{
  m_scopeConnection.disconnect();
  m_scopeConnection +=
    m_document.map().transactionScopeDidCloseNotifier.connect([this] { queueRefresh(); });
}
void SourceEntityDirectionToolPage::queueRefresh()
{
  if (m_refreshQueued)
  {
    return;
  }
  m_refreshQueued = true;
  QTimer::singleShot(0, this, [this] {
    m_refreshQueued = false;
    refresh();
  });
}
void SourceEntityDirectionToolPage::refresh()
{
  m_presented = m_tool.target();
  m_generation = m_document.mapGeneration();
  m_transactionGeneration = m_document.map().commandProcessor().transactionGeneration();
  const auto blocker = QSignalBlocker{m_mode};
  m_label->setText(
    m_presented ? QString::fromStdString(m_presented->key) : tr("Direction"));
  m_label->setToolTip(
    m_presented ? QString::fromStdString(m_presented->value) : QString{});
  m_mode->setVisible(
    m_presented && m_presented->direction.kind != mdl::SourceDirectionKind::Angles);
  m_mode->setEnabled(m_tool.active() && m_tool.canEdit());
  auto mode = 0;
  if (m_presented && m_presented->direction.vertical)
  {
    mode = m_presented->direction.angles.x() < 0 ? 1 : 2;
  }
  m_mode->setCurrentIndex(mode);
}
void SourceEntityDirectionToolPage::chooseMode(const int mode)
{
  const auto current = m_tool.target();
  if (
    !m_presented || !current || !m_tool.active() || !m_tool.canEdit() || mode < 0
    || mode > 2 || m_generation != m_document.mapGeneration()
    || m_transactionGeneration
         != m_document.map().commandProcessor().transactionGeneration()
    || current->node != m_presented->node || current->nativeId != m_presented->nativeId
    || current->key != m_presented->key || current->value != m_presented->value
    || current->direction.kind == mdl::SourceDirectionKind::Angles)
  {
    queueRefresh();
    return;
  }
  const auto scalar = current->direction.kind == mdl::SourceDirectionKind::Yaw;
  if (mode != 0 || current->direction.vertical)
  {
    m_tool.setValue(
      mode == 0   ? (scalar ? "0" : "0 0 0")
      : mode == 1 ? (scalar ? "-1" : "0 -1 0")
                  : (scalar ? "-2" : "0 -2 0"));
  }
  queueRefresh();
}
} // namespace tb::ui

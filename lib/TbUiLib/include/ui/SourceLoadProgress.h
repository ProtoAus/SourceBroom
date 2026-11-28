/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include <QDialog>
#include <QEventLoop>

#include "mdl/MapLoadContext.h"

class QCloseEvent;
class QLabel;
class QPushButton;

namespace tb::ui
{
/**
 * One constructor-scoped Source load. Worker jobs are joined before returning;
 * only this UI thread touches widgets or publishes the candidate document.
 * Top-level/application-modal deliberately avoids a parent deleting a stack-owned
 * dialog during application shutdown. Closing/Escape requests stop, not detachment.
 */
class SourceLoadProgress : public QDialog
{
  Q_OBJECT

private:
  QEventLoopLocker m_quitLock;
  std::stop_source m_stopSource;
  QLabel* m_label = nullptr;
  QPushButton* m_cancel = nullptr;

public:
  SourceLoadProgress();
  mdl::MapLoadContext context();
  bool cancelled() const;
  void finish();

public slots:
  void cancelLoading();
  void reject() override;

signals:
  void stageStarted(const QString& stage);

protected:
  void closeEvent(QCloseEvent* event) override;

private:
  void runStage(std::string_view label, const std::function<void()>& work);
};
} // namespace tb::ui

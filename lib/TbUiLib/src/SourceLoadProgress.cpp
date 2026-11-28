/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "ui/SourceLoadProgress.h"

#include <QCloseEvent>
#include <QCoreApplication>
#include <QEventLoop>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QThread>
#include <QTimer>
#include <QVBoxLayout>

#include <atomic>
#include <exception>
#include <thread>

namespace tb::ui
{
SourceLoadProgress::SourceLoadProgress()
  : QDialog{nullptr}
{
  setObjectName("SourceLoadProgress");
  setWindowTitle(tr("Loading Source map"));
  setWindowModality(Qt::ApplicationModal);
  setMinimumWidth(440);
  auto* layout = new QVBoxLayout{this};
  m_label = new QLabel{tr("Preparing Source map…"), this};
  m_label->setWordWrap(true);
  m_label->setAccessibleName(tr("Current Source loading stage"));
  layout->addWidget(m_label);
  auto* progress = new QProgressBar{this};
  progress->setRange(0, 0); // Stage activity, not an invented byte/percentage estimate.
  progress->setAccessibleName(tr("Source content loading activity"));
  layout->addWidget(progress);
  m_cancel = new QPushButton{tr("Cancel"), this};
  m_cancel->setAccessibleName(tr("Cancel Source map loading"));
  m_cancel->setAutoDefault(false);
  layout->addWidget(m_cancel, 0, Qt::AlignRight);
  connect(m_cancel, &QPushButton::clicked, this, &SourceLoadProgress::cancelLoading);
  connect(qApp, &QCoreApplication::aboutToQuit, this, &SourceLoadProgress::cancelLoading);
}

mdl::MapLoadContext SourceLoadProgress::context()
{
  return {m_stopSource.get_token(), [this](const auto label, const auto& work) {
            runStage(label, work);
          }};
}

bool SourceLoadProgress::cancelled() const
{
  return m_stopSource.stop_requested();
}

void SourceLoadProgress::cancelLoading()
{
  m_stopSource.request_stop();
  m_cancel->setEnabled(false);
  m_label->setText(tr("Cancelling — waiting for the current loading operation to finish…"));
}

void SourceLoadProgress::reject()
{
  cancelLoading();
}

void SourceLoadProgress::closeEvent(QCloseEvent* event)
{
  cancelLoading();
  event->ignore();
}

void SourceLoadProgress::finish()
{
  QDialog::accept();
}

void SourceLoadProgress::runStage(
  const std::string_view label, const std::function<void()>& work)
{
  if (QThread::currentThread() != thread())
  {
    throw mdl::MapLoadWorkError{"Source progress must start on the UI thread"};
  }
  if (cancelled())
  {
    throw mdl::MapLoadCancelled{};
  }
  const auto text = QString::fromUtf8(label.data(), static_cast<qsizetype>(label.size()));
  m_label->setText(text);
  show();
  emit stageStarted(text);

  auto done = std::atomic_bool{false};
  auto error = std::exception_ptr{};
  // This thread's implicit stop token is intentionally NOT the load token: jthread's
  // destructor must not poison a successfully loaded filesystem's later refreshes.
  auto worker = std::jthread{[&] {
    try
    {
      work();
    }
    catch (...)
    {
      error = std::current_exception();
    }
    done.store(true, std::memory_order_release);
  }};
  auto loop = QEventLoop{};
  auto poll = QTimer{};
  connect(&poll, &QTimer::timeout, &loop, [&] {
    if (done.load(std::memory_order_acquire))
    {
      loop.quit();
    }
  });
  poll.start(10);
  if (!done.load(std::memory_order_acquire))
  {
    loop.exec();
  }
  if (!done.load(std::memory_order_acquire))
  {
    // App shutdown may exit nested event loops. Stop and join before any captured
    // map/logger/filesystem/context can be destroyed. Blocking OS I/O is not detached.
    cancelLoading();
  }
  worker.join();
  if (error)
  {
    std::rethrow_exception(error);
  }
}
} // namespace tb::ui

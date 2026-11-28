/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "ui/SourceLightmapControls.h"

#include <QComboBox>
#include <QAbstractItemView>
#include <QHBoxLayout>
#include <QIntValidator>
#include <QKeyEvent>
#include <QLineEdit>
#include <QPainter>
#include <QSignalBlocker>
#include <QToolButton>

#include "base/PreferenceManager.h"
#include "mdl/BrushFace.h"
#include "mdl/BrushFaceHandle.h"
#include "mdl/CommandProcessor.h"
#include "mdl/Map.h"
#include "mdl/Map_Brushes.h"
#include "mdl/Selection.h"
#include "prefs/Preferences.h"
#include "ui/MapDocument.h"
#include "ui/MapView3D.h"
#include "ui/SignalDelayer.h"

#include <algorithm>
#include <utility>

namespace tb::ui
{
namespace
{
class ScaleCombo : public QComboBox
{
  MapDocument& m_document;

public:
  uint64_t epoch;
  bool openingPopup = false;
  bool textEdited = false;
  explicit ScaleCombo(MapDocument& document)
    : m_document{document}
    , epoch{document.mapGeneration()}
  {
  }
  void showPopup() override
  {
    epoch = m_document.mapGeneration();
    openingPopup = true;
    QComboBox::showPopup();
    openingPopup = false;
  }
  bool popupOpen() const { return openingPopup || view()->isVisible(); }
  void keyPressEvent(QKeyEvent* event) override
  {
    epoch = m_document.mapGeneration();
    QComboBox::keyPressEvent(event);
  }
};
} // namespace
SourceLightmapControls::SourceLightmapControls(MapDocument& document, QWidget* parent)
  : QWidget{parent}
  , m_document{document}
  , m_delayer{new SignalDelayer{this}}
{
  setObjectName("sourceLightmapControls");
  setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
  m_painter = new QToolButton{};
  m_painter->setObjectName("sourceLightmapPainter");
  m_painter->setCheckable(true);
  m_painter->setFocusPolicy(Qt::NoFocus);
  m_painter->setToolTip(tr(
    "Paint lightmap scale: drag over 3D surfaces. Escape exits; undo restores a whole "
    "stroke."));
  auto icon = QPixmap{20, 20};
  icon.fill(Qt::transparent);
  {
    auto painter = QPainter{&icon};
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen{palette().color(QPalette::ButtonText), 2.0});
    painter.drawLine(3, 17, 14, 6);
    painter.drawLine(10, 8, 12, 10);
    painter.drawLine(15, 1, 15, 4);
    painter.drawLine(18, 5, 20, 5);
    painter.drawLine(8, 2, 10, 4);
  }
  m_painter->setIcon(QIcon{icon});
  auto* combo = new ScaleCombo{document};
  m_scale = combo;
  m_scale->setObjectName("sourceLightmapScale");
  m_scale->setAccessibleName(tr("Lightmap scale"));
  m_scale->setEditable(true);
  m_scale->setInsertPolicy(QComboBox::NoInsert);
  m_scale->setCompleter(nullptr); // Numeric custom values must not become e.g. 6 -> 64.
  m_scale->addItems({"1", "2", "4", "8", "16", "32", "64", "128", "256", "512", "1024"});
  m_scale->setValidator(new QIntValidator{1, 1024, m_scale});
  m_scale->setFixedWidth(72);
  const auto height = m_scale->sizeHint().height();
  m_scale->setFixedHeight(height);
  m_painter->setFixedHeight(height);
  m_scale->setToolTip(tr(
    "World units per lightmap texel (1–1024). Choosing a scale changes all selected "
    "surfaces; without a selection it sets the wand's scale."));
  connect(
    m_scale, QOverload<int>::of(&QComboBox::activated), this, [this] { applyScale(); });
  connect(m_scale->lineEdit(), &QLineEdit::textEdited, this, [this, combo] {
    if (!m_updating)
    {
      combo->epoch = m_document.mapGeneration();
      combo->textEdited = true;
    }
  });
  connect(m_scale->lineEdit(), &QLineEdit::editingFinished, this, [this, combo] {
    // Opening an editable combo's popup also ends line editing. It is not an
    // edit commit: disabling/refocusing the combo here immediately closes it.
    if (combo->textEdited && !combo->popupOpen())
    {
      applyScale();
    }
  });
  connect(m_painter, &QToolButton::clicked, this, [this](const bool active) {
    auto& map = m_document.map();
    if (
      !map.vmfScene() || map.isReadOnlyVmfPreview()
      || map.commandProcessor().isTransactionActive())
    {
      refreshDelayed();
      return;
    }
    bool valid = false;
    const auto scale = m_scale->currentText().toInt(&valid);
    if (valid)
    {
      m_document.setLightmapScale(scale);
    }
    setPref(Preferences::ShowSourceLightmapScale, active);
    m_document.setLightmapPainterActive(active);
    m_restorePaintFocus = active;
    refreshDelayed();
  });
  auto* layout = new QHBoxLayout{this};
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(4);
  layout->addWidget(m_painter);
  layout->addWidget(m_scale);
  connect(m_delayer, &SignalDelayer::processSignal, this, [this] { refresh(); });
  const auto defer = [this](const auto&...) { refreshDelayed(); };
  m_connection += document.documentWasLoadedNotifier.connect(defer);
  m_connection += document.documentWillChangeMapNotifier.connect([this] {
    // Hiding the popup can emit editingFinished; invalidate queued edits first.
    refreshDelayed();
    m_scale->hidePopup();
  });
  m_connection += document.documentDidChangeNotifier.connect(defer);
  m_connection += document.selectionDidChangeNotifier.connect(defer);
  m_connection += document.editorContextDidChangeNotifier.connect(defer);
  m_connection += document.nodeVisibilityDidChangeNotifier.connect(defer);
  m_connection += document.nodeLockingDidChangeNotifier.connect(defer);
  m_connection += document.commandDoNotifier.connect(defer);
  m_connection += document.commandUndoNotifier.connect(defer);
  m_connection += document.lightmapBrushDidChangeNotifier.connect(defer);
  refresh();
}
void SourceLightmapControls::refreshDelayed()
{
  // Never alter row geometry while viewport input is being dispatched in paintGL.
  m_scale->setEnabled(false);
  m_painter->setEnabled(false);
  m_delayer->queueSignal();
}
void SourceLightmapControls::refresh()
{
  m_updating = true;
  const auto block = QSignalBlocker{m_scale};
  const auto buttonBlock = QSignalBlocker{m_painter};
  auto& map = m_document.map();
  setVisible(bool(map.vmfScene()));
  const auto writable = map.vmfScene() && !map.isReadOnlyVmfPreview()
                        && map.isCurrentDocumentStateObservable()
                        && !map.commandProcessor().isTransactionActive();
  m_scale->setEnabled(writable);
  m_painter->setEnabled(writable);
  m_painter->setChecked(m_document.lightmapPainterActive());
  const auto faces = map.selection().allBrushFaces();
  if (faces.empty() || m_document.lightmapPainterActive())
  {
    m_scale->setCurrentText(QString::number(m_document.lightmapScale()));
  }
  else
  {
    const auto scale = faces.front().face().sourceLightmapScale();
    const auto same = std::ranges::all_of(faces, [&](const auto& face) {
      return face.face().sourceLightmapScale() == scale;
    });
    m_scale->setCurrentText(
      !same   ? tr("Mixed")
      : scale ? QString::number(*scale)
              : tr("Unknown"));
  }
  m_updating = false;
  if (std::exchange(m_restorePaintFocus, false) && m_document.lightmapPainterActive())
  {
    // Leaving the combo focused makes the activation tracker swallow the first
    // viewport click. Restore the current 3D view after the popup has closed.
    MapView3D* target = nullptr;
    for (auto* view : window()->findChildren<MapView3D*>())
    {
      if (view->isVisibleTo(window()) && (!target || view->isCurrent()))
      {
        target = view;
      }
    }
    if (target)
    {
      target->setFocus(Qt::OtherFocusReason);
      target->setCursor(Qt::CrossCursor);
    }
  }
}
void SourceLightmapControls::applyScale()
{
  if (
    m_updating || !m_scale->isEnabled()
    || static_cast<ScaleCombo*>(m_scale)->epoch != m_document.mapGeneration())
  {
    return;
  }
  bool valid = false;
  const auto scale = m_scale->currentText().toInt(&valid);
  auto& map = m_document.map();
  if (
    !valid || scale < 1 || scale > 1024 || !map.vmfScene() || map.isReadOnlyVmfPreview()
    || map.commandProcessor().isTransactionActive())
  {
    refreshDelayed();
    return;
  }
  static_cast<ScaleCombo*>(m_scale)->textEdited = false;
  m_document.setLightmapScale(scale);
  m_restorePaintFocus = m_document.lightmapPainterActive();
  const auto faces = map.selection().allBrushFaces();
  if (!faces.empty() && !mdl::setSourceLightmapScale(map, faces, scale))
  {
    m_scale->setToolTip(
      tr("This selection cannot be edited safely as native Source surfaces."));
  }
  refreshDelayed();
}
} // namespace tb::ui

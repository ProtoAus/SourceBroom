/* Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later */
#include "ui/SourceDisplacementPaintBar.h"

#include <QButtonGroup>
#include <QComboBox>
#include <QResizeEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QToolButton>

#include "base/PreferenceManager.h"
#include "mdl/BrushFace.h"
#include "mdl/BrushFaceHandle.h"
#include "mdl/CommandProcessor.h"
#include "mdl/Map.h"
#include "mdl/Map_Brushes.h"
#include "mdl/Selection.h"
#include "mdl/SourceDisplacement.h"
#include "mdl/VmfScene.h"
#include "prefs/Preferences.h"
#include "ui/MapDocument.h"
#include "ui/SignalDelayer.h"
#include "ui/SliderField.h"

#include <algorithm>
#include <functional>
#include <tuple>
#include <utility>

namespace tb::ui
{
namespace
{
// Selected faces count, when every selected face is a native displacement.
size_t selectedDisplacementCount(const mdl::Map& map)
{
  const auto& faces = map.selection().brushFaces;
  return map.vmfScene() && map.selection().nodes.empty()
             && std::ranges::all_of(
               faces,
               [](const auto& face) {
                 return face.face().sourceDisplacement() != nullptr;
               })
           ? faces.size()
           : 0;
}

// Mirrors mdl::paintableDisplacements: one dab edits at most this many faces.
constexpr auto MaxPaintedFaces = size_t{256};

// Selected displacement faces that the mode cannot edit. Every selected face must be
// editable, so one such face stops the whole stroke.
size_t facesRefusingMode(const mdl::Map& map, const SourceDisplacementBrushMode mode)
{
  return size_t(std::ranges::count_if(map.selection().brushFaces, [&](const auto& face) {
    const auto& mesh = face.face().sourceDisplacement();
    return mesh
           && !(
             mode == SourceDisplacementBrushMode::Blend ? mesh->canPaintAlphas()
                                                        : mesh->canSculptDistances());
  }));
}

SliderField* makeSlider(const char* name, const QString& label, const QString& suffix)
{
  auto* slider = new SliderField{};
  slider->setObjectName(name);
  slider->setLabel(label);
  slider->setSuffix(suffix);
  return slider;
}
} // namespace

SourceDisplacementPaintBar::SourceDisplacementPaintBar(
  MapDocument& document, QWidget* parent)
  : QWidget{parent}
  , m_document{document}
  , m_refreshDelayer{new SignalDelayer{this}}
{
  createGui();
  connectObservers();
  refresh();
}

bool SourceDisplacementPaintBar::wanted() const
{
  return m_wanted;
}

void SourceDisplacementPaintBar::resizeEvent(QResizeEvent* event)
{
  const auto compact = event->size().width() < 850;
  if (compact != m_compact)
  {
    m_compact = compact;
    const auto names =
      std::array{tr("Raise"), tr("Lower"), tr("Level"), tr("Smooth"), tr("Blend")};
    const auto icons =
      std::array{QString{"↑"}, QString{"↓"}, QString{"="}, QString{"~"}, QString{"B"}};
    for (size_t i = 0; i < m_modeButtons.size(); ++i)
    {
      m_modeButtons[i]->setText(compact ? icons[i] : names[i]);
      m_modeButtons[i]->setAccessibleName(names[i]);
    }
  }
  QWidget::resizeEvent(event);
}

void SourceDisplacementPaintBar::createGui()
{
  setObjectName("sourceDisplacementPaintBar");
  setAttribute(Qt::WA_StyledBackground, true);
  // The current mode and the wireframe toggle must stand out; not every style shows a
  // checked tool button clearly.
  setStyleSheet(
    "#sourceDisplacementPaintBar { background: palette(window); } "
    "QToolButton:checked { background-color: palette(highlight); "
    "color: palette(highlighted-text); border-radius: 3px; }");
  setToolTip(tr(
    "Drag on the selected displacements in the 3D view to paint them. Escape "
    "cancels a stroke; one Undo restores it."));
  setVisible(false); // Until a creatable face or displacement faces are selected.

  m_creationControls = new QWidget{};
  m_creationControls->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
  auto* creationLayout = new QHBoxLayout{m_creationControls};
  creationLayout->setContentsMargins(0, 0, 0, 0);
  creationLayout->setSpacing(6);
  creationLayout->addWidget(new QLabel{tr("Displacement")});
  m_creationPower = new QComboBox{};
  m_creationPower->setObjectName("sourceDisplacementCreatePower");
  m_creationPower->addItems({"2", "3", "4"});
  m_creationPower->setToolTip(tr("Power: 2, 3 or 4"));
  m_creationPower->setSizeAdjustPolicy(QComboBox::AdjustToContents);
  m_creationPower->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
  auto* create = new QToolButton{};
  create->setText(tr("Create"));
  create->setToolButtonStyle(Qt::ToolButtonTextOnly);
  create->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
  m_create = create;
  m_create->setObjectName("sourceDisplacementCreate");
  m_create->setEnabled(false);
  m_create->setFocusPolicy(Qt::NoFocus);
  m_create->setToolTip(tr(
    "Turn the selected four-sided face into a displacement of this power. "
    "Paint it with the settings on this Shape bar."));
  creationLayout->addWidget(m_creationPower);
  creationLayout->addWidget(m_create);
  connect(m_creationPower, &QComboBox::currentIndexChanged, this, [this] { refresh(); });
  connect(m_create, &QAbstractButton::pressed, this, [this] {
    m_creationIntent.reset();
    auto& map = m_document.map();
    const auto power = static_cast<size_t>(m_creationPower->currentIndex() + 2);
    if (
      !m_create->isEnabled() || !m_create->isDown()
      || !mdl::canCreateSourceDisplacement(map, power))
    {
      return;
    }
    const auto& face = map.selection().brushFaces.front();
    const auto side =
      map.vmfScene()->displacementCreationTargetBinding(face.node(), face.faceIndex());
    if (!side)
    {
      return;
    }
    m_creationIntent = CreationIntent{
      m_generation,
      m_document.mapGeneration(),
      map.commandProcessor().transactionGeneration(),
      &face.node(),
      *side,
      power};
  });
  connect(m_create, &QAbstractButton::clicked, this, [this] {
    const auto intent = std::exchange(m_creationIntent, std::nullopt);
    if (
      !intent || !m_create->isEnabled() || intent->generation != m_generation
      || intent->mapGeneration != m_document.mapGeneration()
      || intent->power != static_cast<size_t>(m_creationPower->currentIndex() + 2))
    {
      return;
    }
    auto& map = m_document.map();
    if (
      intent->transactionGeneration != map.commandProcessor().transactionGeneration()
      || !mdl::canCreateSourceDisplacement(map, intent->power))
    {
      return;
    }
    const auto& face = map.selection().brushFaces.front();
    if (
      &face.node() != intent->node
      || map.vmfScene()->displacementCreationTargetBinding(face.node(), face.faceIndex())
           != intent->sideBinding)
    {
      return;
    }
    mdl::createSourceDisplacement(map, intent->power);
    refresh();
  });

  m_paintControls = new QWidget{};
  // In the order of SourceDisplacementBrushMode.
  const auto modes = std::array<std::tuple<const char*, QString, QString>, 5>{{
    {"sourceDisplacementPaintRaise", tr("Raise"), tr("Raise the surface. Shift: lower.")},
    {"sourceDisplacementPaintLower", tr("Lower"), tr("Lower the surface. Shift: raise.")},
    {"sourceDisplacementPaintLevel",
     tr("Level"),
     tr(
       "Bring the surface to the Height above the face. Shift: to the height where "
       "the stroke starts.")},
    {"sourceDisplacementPaintSmooth",
     tr("Smooth"),
     tr("Even out bumps. The outer edge of each displacement stays put.")},
    {"sourceDisplacementPaintBlend",
     tr("Blend"),
     tr("Paint toward the second texture of a blend material. Shift: paint back.")},
  }};
  m_modes = new QButtonGroup{this};
  m_modes->setExclusive(true);
  auto* modeLayout = new QHBoxLayout{};
  modeLayout->setContentsMargins(0, 0, 0, 0);
  modeLayout->setSpacing(0);
  for (size_t i = 0; i < modes.size(); ++i)
  {
    const auto& [name, text, tip] = modes[i];
    auto* button = new QToolButton{};
    button->setObjectName(name);
    button->setText(text);
    button->setToolTip(tip);
    button->setCheckable(true);
    button->setToolButtonStyle(Qt::ToolButtonTextOnly);
    m_modes->addButton(button, int(i));
    m_modeButtons[i] = button;
    modeLayout->addWidget(button);
  }

  const auto typing = tr(" Drag to set it, or click to type a value.");
  m_radius = makeSlider("sourceDisplacementPaintRadius", tr("Radius"), tr(" u"));
  m_radius->setRange(1, 16384);
  m_radius->setSliderRange(1, 512);
  m_radius->setDecimals(0);
  m_radius->setSingleStep(8);
  m_radius->setToolTip(tr("Brush radius in world units.") + typing);
  m_strength = makeSlider("sourceDisplacementPaintStrength", tr("Strength"), {});
  m_level = makeSlider("sourceDisplacementPaintLevel", tr("Height"), tr(" u"));
  m_level->setRange(-32768, 32768);
  m_level->setSliderRange(-256, 256);
  m_level->setDecimals(1);
  m_level->setSingleStep(8);
  m_level->setToolTip(tr("Height above the displacement's face to level to.") + typing);

  m_sew = new QToolButton{};
  m_sew->setObjectName("sourceDisplacementSew");
  m_sew->setText(tr("Sew"));
  m_sew->setFocusPolicy(Qt::NoFocus);
  m_sew->setEnabled(false);
  m_sew->setToolTip(
    tr("Sew displacement seams: close gaps along selected shared edges."));
  connect(m_sew, &QAbstractButton::pressed, this, [this] {
    m_sewIntent = m_sew->isEnabled() && m_sew->isDown()
                    ? std::optional<size_t>{m_generation}
                    : std::nullopt;
  });
  connect(m_sew, &QAbstractButton::clicked, this, [this] {
    const auto intent = std::exchange(m_sewIntent, std::nullopt);
    if (!intent || !m_sew->isEnabled() || *intent != m_generation)
      return;
    mdl::sewSourceDisplacements(m_document.map());
    refreshDelayed();
  });
  m_wireframe = new QToolButton{};
  m_wireframe->setObjectName("sourceDisplacementPaintWireframe");
  m_wireframe->setText(tr("Wireframe"));
  m_wireframe->setCheckable(true);
  m_wireframe->setToolButtonStyle(Qt::ToolButtonTextOnly);
  m_wireframe->setToolTip(tr(
    "Show the triangles of the selected displacements. Others only ever show their "
    "outline."));

  m_status = new QLabel{};
  m_status->setObjectName("sourceDisplacementPaintStatus");

  auto* layout = new QHBoxLayout{m_paintControls};
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(6);
  layout->addLayout(modeLayout);
  layout->addSpacing(6);
  layout->addWidget(m_radius);
  layout->addWidget(m_strength);
  layout->addWidget(m_level);
  layout->addSpacing(6);
  layout->addWidget(m_status);
  layout->addStretch(1);

  auto* outerLayout = new QHBoxLayout{this};
  outerLayout->setContentsMargins(0, 0, 0, 0);
  outerLayout->addWidget(m_creationControls, 0, Qt::AlignLeft | Qt::AlignVCenter);
  outerLayout->addWidget(m_paintControls);
  m_seamControls = new QWidget{};
  m_seamControls->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
  auto* seamLayout = new QHBoxLayout{m_seamControls};
  seamLayout->setContentsMargins(0, 0, 0, 0);
  seamLayout->setSpacing(4);
  seamLayout->addWidget(m_sew);
  seamLayout->addWidget(m_wireframe);
  outerLayout->addWidget(m_seamControls, 0, Qt::AlignLeft | Qt::AlignVCenter);

  // Clicking these must not take keyboard focus from the map view: a view that lost
  // focus treats the next left click as its activation and discards it, so the first
  // stroke after a change would not paint. The sliders take focus only while typing.
  m_wireframe->setFocusPolicy(Qt::NoFocus);
  for (auto* button : m_modeButtons)
  {
    button->setFocusPolicy(Qt::NoFocus);
  }

  connect(m_modes, &QButtonGroup::idClicked, this, [this](const int id) {
    apply([&](auto& settings) {
      settings.mode = static_cast<SourceDisplacementBrushMode>(id);
    });
  });
  connect(m_radius, &SliderField::valueChanged, this, [this](const double value) {
    apply([&](auto& settings) { settings.radius = value; });
  });
  connect(m_strength, &SliderField::valueChanged, this, [this](const double value) {
    apply([&](auto& settings) {
      // The slider shows the field of the mode the bar was last refreshed for.
      switch (settings.mode)
      {
      case SourceDisplacementBrushMode::Raise:
      case SourceDisplacementBrushMode::Lower:
      case SourceDisplacementBrushMode::Level:
        settings.amount = value;
        break;
      case SourceDisplacementBrushMode::Blend:
        settings.alphaAmount = value;
        break;
      case SourceDisplacementBrushMode::Smooth:
        settings.smoothStrength = value;
        break;
      }
    });
  });
  connect(m_level, &SliderField::valueChanged, this, [this](const double value) {
    apply([&](auto& settings) { settings.level = value; });
  });
  connect(m_wireframe, &QToolButton::toggled, this, [this](const bool checked) {
    if (!m_updating)
    {
      auto& prefs = PreferenceManager::instance();
      prefs.set(Preferences::ShowSourceDisplacementWireframe, checked);
      prefs.saveChanges();
    }
  });
}

void SourceDisplacementPaintBar::connectObservers()
{
  connect(
    m_refreshDelayer,
    &SignalDelayer::processSignal,
    this,
    &SourceDisplacementPaintBar::refresh);
  const auto deferRefresh = [this] { refreshDelayed(); };
  m_notifierConnection += m_document.documentWasLoadedNotifier.connect(deferRefresh);
  m_notifierConnection += m_document.documentDidChangeNotifier.connect(deferRefresh);
  m_notifierConnection += m_document.documentWillChangeMapNotifier.connect(deferRefresh);
  m_notifierConnection += m_document.editorContextDidChangeNotifier.connect(deferRefresh);
  m_notifierConnection +=
    m_document.displacementBrushDidChangeNotifier.connect([this] { refresh(); });
  m_notifierConnection += m_document.nodeVisibilityDidChangeNotifier.connect(
    [this](const auto&) { refreshDelayed(); });
  m_notifierConnection += m_document.nodeLockingDidChangeNotifier.connect(
    [this](const auto&) { refreshDelayed(); });
  m_notifierConnection +=
    m_document.commandDoNotifier.connect([this](auto&) { refreshDelayed(); });
  m_notifierConnection +=
    m_document.commandUndoNotifier.connect([this](auto&) { refreshDelayed(); });
  m_notifierConnection += m_document.selectionDidChangeNotifier.connect(
    [this](const auto&) { refreshDelayed(); });
  m_notifierConnection +=
    PreferenceManager::instance().preferenceDidChangeNotifier.connect(
      [this](const auto& path) {
        if (path == Preferences::ShowSourceDisplacementWireframe.path)
        {
          refresh();
        }
      });
}

void SourceDisplacementPaintBar::invalidateCreationIntent()
{
  ++m_generation;
  m_creationIntent.reset();
  m_sewIntent.reset();
  m_sew->setEnabled(false);
  m_create->setEnabled(false);
}

void SourceDisplacementPaintBar::refreshDelayed()
{
  // Viewport input is dispatched inside RenderView::paintGL. Changing visibility
  // there can resize GL widgets and destroy framebuffer textures still referenced
  // by Qt's current backing-store composition. Invalidate actions now, but defer
  // layout changes until that paint has returned (as the Face inspector does).
  invalidateCreationIntent();
  m_refreshDelayer->queueSignal();
}

void SourceDisplacementPaintBar::refresh()
{
  invalidateCreationIntent();
  m_updating = true;
  const auto& map = m_document.map();
  const auto& settings = m_document.displacementBrush();
  const auto count = selectedDisplacementCount(map);
  const auto selectedFaces = map.selection().allBrushFaces();
  const auto anyDisplacement = std::ranges::any_of(selectedFaces, [](const auto& face) {
    return bool(face.face().sourceDisplacement());
  });
  const auto canSew = mdl::canSewSourceDisplacements(map);
  const auto writable = count > 0 && !map.isReadOnlyVmfPreview();

  const auto canCreate = mdl::canCreateSourceDisplacement(
    map, static_cast<size_t>(m_creationPower->currentIndex() + 2));
  m_creationControls->setVisible(canCreate);
  m_creationPower->setEnabled(canCreate);
  m_create->setEnabled(canCreate);
  m_paintControls->setVisible(count > 0);
  m_seamControls->setVisible(anyDisplacement || canSew);
  if (
    const auto wanted = count > 0 || canCreate || anyDisplacement || canSew;
    wanted != m_wanted)
  {
    m_wanted = wanted;
    setVisible(wanted);
    emit wantedChanged(wanted);
  }
  const auto mode = settings.mode;
  const auto validMode = static_cast<size_t>(mode) < m_modeButtons.size();
  for (auto* widget : m_paintControls->findChildren<QWidget*>(Qt::FindDirectChildrenOnly))
  {
    widget->setEnabled((writable && validMode) || widget == m_status);
  }
  m_sew->setEnabled(canSew);
  m_wireframe->setEnabled(anyDisplacement);
  m_wireframe->setChecked(pref(Preferences::ShowSourceDisplacementWireframe));

  if (validMode)
  {
    m_modeButtons[static_cast<size_t>(mode)]->setChecked(true);
  }
  m_radius->setValue(settings.radius);
  m_level->setValue(settings.level);
  m_level->setVisible(mode == SourceDisplacementBrushMode::Level);
  const auto typing = tr(" Drag to set it, or click to type a value.");
  switch (mode)
  {
  case SourceDisplacementBrushMode::Raise:
  case SourceDisplacementBrushMode::Lower:
  case SourceDisplacementBrushMode::Level:
    m_strength->setDecimals(1);
    m_strength->setRange(0.1, 4096);
    m_strength->setSliderRange(0.1, 32);
    m_strength->setSingleStep(1);
    m_strength->setSuffix(tr(" u"));
    m_strength->setValue(settings.amount);
    m_strength->setToolTip(
      tr("Units moved at the centre of the brush per dab.") + typing);
    break;
  case SourceDisplacementBrushMode::Blend:
    m_strength->setDecimals(0);
    m_strength->setRange(1, 255);
    m_strength->setSliderRange(1, 255);
    m_strength->setSingleStep(8);
    m_strength->setSuffix(QString{});
    m_strength->setValue(settings.alphaAmount);
    m_strength->setToolTip(
      tr("Blend painted at the centre of the brush per dab, of 255.") + typing);
    break;
  case SourceDisplacementBrushMode::Smooth:
    m_strength->setDecimals(2);
    m_strength->setRange(0.01, 1);
    m_strength->setSliderRange(0.01, 1);
    m_strength->setSingleStep(0.05);
    m_strength->setSuffix(QString{});
    m_strength->setValue(settings.smoothStrength);
    m_strength->setToolTip(tr("How far toward smooth per dab, from 0 to 1.") + typing);
    break;
  }

  // A stroke that the model would refuse does nothing, so say why before it is tried.
  // Otherwise there is nothing to say.
  const auto refusing = writable && validMode ? facesRefusingMode(map, mode) : 0;
  m_status->setText(
    count == 0                   ? QString{}
    : !validMode                 ? tr("Unsupported paint mode")
    : map.isReadOnlyVmfPreview() ? tr("Read-only preview")
    : count > MaxPaintedFaces
      ? tr("Select at most %1 faces to paint").arg(qulonglong(MaxPaintedFaces))
    : refusing == 0 ? QString{}
    : mode == SourceDisplacementBrushMode::Blend
      ? tr("%1 of %2 selected have no blend data")
          .arg(qulonglong(refusing))
          .arg(qulonglong(count))
      : tr("%1 of %2 selected have incomplete height data")
          .arg(qulonglong(refusing))
          .arg(qulonglong(count)));
  m_status->setVisible(!m_status->text().isEmpty());
  m_updating = false;
}

void SourceDisplacementPaintBar::apply(
  const std::function<void(SourceDisplacementBrushSettings&)>& change)
{
  if (m_updating)
  {
    return;
  }
  // Only the edited field is written. The other sliders show rounded copies of
  // settings that may be kept at a finer precision.
  change(m_document.displacementBrush());
  m_document.displacementBrushDidChangeNotifier();
}

} // namespace tb::ui

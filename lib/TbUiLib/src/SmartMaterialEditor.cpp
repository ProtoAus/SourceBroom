/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "ui/SmartMaterialEditor.h"

#include <QLabel>
#include <QPointer>
#include <QPushButton>
#include <QVBoxLayout>

#include "gl/Material.h"
#include "gl/MaterialManager.h"
#include "mdl/EntityNodeBase.h"
#include "mdl/Map.h"
#include "mdl/Map_SourceOverlays.h"
#include "mdl/SourceDecal.h"
#include "mdl/SourceOverlay.h"
#include "ui/MapDocument.h"
#include "ui/MapWindow.h"
#include "ui/ViewConstants.h"

#include <algorithm>
#include <utility>

namespace tb::ui
{
SmartMaterialEditor::SmartMaterialEditor(MapDocument& document, QWidget* parent)
  : SmartPropertyEditor{document, parent}
  , m_chooser{[this](const std::string& current, const bool decal) {
    auto* owner = qobject_cast<MapWindow*>(window());
    return owner ? owner->chooseEntityMaterial(current, decal) : std::nullopt;
  }}
  , m_label{new QLabel{this}}
  , m_button{new QPushButton{this}}
  , m_overlaySize{new QPushButton{tr("Original Size"), this}}
  , m_overlayCover{new QPushButton{tr("Cover Surface"), this}}
{
  m_label->setObjectName("smartMaterialLabel");
  m_label->setWordWrap(true);
  m_button->setObjectName("smartMaterialChoose");
  m_button->setAutoDefault(false);
  connect(m_button, &QPushButton::clicked, this, &SmartMaterialEditor::choose);

  m_overlaySize->setObjectName("smartMaterialOverlaySize");
  m_overlaySize->setAutoDefault(false);
  m_overlaySize->setToolTip(tr("Give the overlay the size and shape of its image"));
  connect(m_overlaySize, &QPushButton::clicked, this, [this] {
    mdl::resetSelectedSourceOverlaySizes(this->document().map());
  });
  m_overlayCover->setObjectName("smartMaterialOverlayCover");
  m_overlayCover->setAutoDefault(false);
  m_overlayCover->setToolTip(
    tr("Show the overlay on every brush that is flush with the surface under it"));
  connect(m_overlayCover, &QPushButton::clicked, this, [this] {
    mdl::coverSurfaceWithSelectedSourceOverlays(this->document().map());
  });

  auto* layout = new QVBoxLayout{this};
  layout->setContentsMargins(
    LayoutConstants::WideHMargin,
    LayoutConstants::WideVMargin,
    LayoutConstants::WideHMargin,
    LayoutConstants::WideVMargin);
  layout->setSpacing(LayoutConstants::NarrowVMargin);
  layout->addWidget(m_button);
  layout->addWidget(m_overlaySize);
  layout->addWidget(m_overlayCover);
  layout->addWidget(m_label);
  layout->addStretch(1);
}

void SmartMaterialEditor::setChooser(Chooser chooser)
{
  m_chooser = std::move(chooser);
}

bool SmartMaterialEditor::takesDecal() const
{
  const auto selected = nodes();
  return !selected.empty() && std::ranges::all_of(selected, [&](const auto* node) {
    const auto* definition = node->entity().definition();
    return definition && mdl::isDecalMaterialKey(*definition, propertyKey());
  });
}

bool SmartMaterialEditor::isForOverlays()
{
  const auto selected = nodes();
  return document().map().vmfScene() && !selected.empty()
         && std::ranges::all_of(selected, [](const auto* node) {
              return mdl::readSourceOverlay(node->entity()).has_value();
            });
}

void SmartMaterialEditor::choose()
{
  const auto generation = document().mapGeneration();
  const auto key = propertyKey();
  const auto target = nodes();
  const auto self = QPointer{this};
  const auto name = m_chooser(mdl::selectPropertyValue(key, target), takesDecal());
  // The dialog ran its own event loop: only write to what the user was looking at.
  if (
    name && self && generation == document().mapGeneration() && usesPropertyKey(key)
    && target == nodes())
  {
    if (isForOverlays())
    {
      mdl::setSourceOverlayMaterial(document().map(), key, *name);
    }
    else
    {
      addOrUpdateProperty(*name);
    }
  }
}

void SmartMaterialEditor::doUpdateVisual(const std::vector<mdl::EntityNodeBase*>& nodes)
{
  const auto& map = document().map();
  const auto value = mdl::selectPropertyValue(propertyKey(), nodes);
  m_button->setText(takesDecal() ? tr("Choose Decal...") : tr("Choose Material..."));
  m_button->setEnabled(!nodes.empty() && !map.isReadOnlyVmfPreview());
  for (auto* button : {m_overlaySize, m_overlayCover})
  {
    button->setVisible(isForOverlays());
    button->setEnabled(m_button->isEnabled());
  }
  m_overlaySize->setEnabled(m_overlaySize->isEnabled() && !value.empty());
  m_label->setText(
    value.empty() || map.materialManager().material(value)
      ? QString{}
      : tr("%1 is not in the mounted content").arg(QString::fromStdString(value)));
}
} // namespace tb::ui

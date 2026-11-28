/*
 Copyright (C) 2023 Kristian Duske

 This file is part of TrenchBroom.

 TrenchBroom is free software: you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation, either version 3 of the License, or
 (at your option) any later version.

 TrenchBroom is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.

 You should have received a copy of the GNU General Public License
 along with TrenchBroom. If not, see <http://www.gnu.org/licenses/>.
 */

#include "ui/DrawShapeToolPage.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QStackedLayout>
#include <QToolButton>

#include "base/PreferenceManager.h"
#include "mdl/Map.h"
#include "mdl/WorldNode.h"
#include "prefs/Preferences.h"
#include "ui/BitmapButton.h"
#include "ui/DrawShapeToolExtensionManager.h"
#include "ui/DrawShapeToolExtensionPages.h"
#include "ui/ImageUtils.h"
#include "ui/MapDocument.h"
#include "ui/SourceDisplacementPaintBar.h"
#include "ui/ViewConstants.h"

#include "kd/ranges/enumerate_view.h"

namespace tb::ui
{

DrawShapeToolPage::DrawShapeToolPage(
  DrawShapeToolExtensionManager& extensionManager, QWidget* parent)
  : QWidget{parent}
  , m_extensionManager{extensionManager}
{
  createGui();
  m_notifierConnection += m_extensionManager.currentExtensionDidChangeNotifier.connect(
    this, &DrawShapeToolPage::currentExtensionDidChange);
  m_notifierConnection +=
    PreferenceManager::instance().preferenceDidChangeNotifier.connect(
      this, &DrawShapeToolPage::preferenceDidChange);
}

void DrawShapeToolPage::createGui()
{
  setObjectName("drawShapeToolPage");
  auto* label = new QLabel{tr("Shape")};
  label->setObjectName("drawShapeLabel");
  m_extensionButton = createBitmapButton(
    m_extensionManager.currentExtension().iconPath(), tr("Click to select a shape"));
  m_extensionButton->setObjectName("toolButton_withBorder");

  auto* extensionMenu = new QMenu{m_extensionButton};
  const auto extensions = m_extensionManager.extensions();
  for (const auto [i, extension] : kdl::views::enumerate(extensions))
  {
    auto icon = loadSVGIcon(extension->iconPath());

    auto* action = extensionMenu->addAction(
      icon, QString::fromStdString(extension->name()), this, [this, i]() {
        m_extensionManager.setCurrentExtensionIndex(size_t(i));
      });
    action->setIconVisibleInMenu(true);
  }
  m_extensionButton->setMenu(extensionMenu);
  m_extensionButton->setPopupMode(QToolButton::InstantPopup);

  m_extensionPages = new QStackedLayout{};
  for (auto* extensionPage : createDrawShapeToolExtensionPages(
         m_extensionManager.document(), m_extensionManager.parameters(), this))
  {
    m_notifierConnection += extensionPage->applyParametersNotifier.connect(
      m_extensionManager.applyParametersNotifier);
    m_extensionPages->addWidget(extensionPage);
  }

  m_groupButton = createBitmapToggleButton(
    "Group.svg",
    tr("Group the created brushes if the shape consists of more than one brush"));
  m_groupButton->setChecked(pref(Preferences::GroupBrushesCreatedByShapeTool));
  connect(m_groupButton, &QToolButton::toggled, this, [](const auto groupCreatedBrushes) {
    setPref(Preferences::GroupBrushesCreatedByShapeTool, groupCreatedBrushes);
  });

  auto* layout = new QHBoxLayout();
  layout->setContentsMargins(QMargins{});
  layout->setSpacing(LayoutConstants::MediumHMargin);

  layout->addWidget(label, 0, Qt::AlignVCenter);
  layout->addWidget(m_extensionButton, 0, Qt::AlignVCenter);
  layout->addWidget(m_groupButton, 0, Qt::AlignVCenter);
  auto& document = m_extensionManager.document();
  if (document.map().worldNode().mapFormat() == mdl::MapFormat::SourceVMF)
  {
    auto* displacementBar = new SourceDisplacementPaintBar{document, this};
    layout->addWidget(displacementBar, 1);
    connect(
      displacementBar,
      &SourceDisplacementPaintBar::wantedChanged,
      this,
      [this](const auto) {
        currentExtensionDidChange(size_t(m_extensionPages->currentIndex()));
      });
  }
  layout->addLayout(m_extensionPages);
  if (document.map().worldNode().mapFormat() != mdl::MapFormat::SourceVMF)
  {
    layout->addStretch(2);
  }

  setLayout(layout);
  currentExtensionDidChange(size_t(m_extensionPages->currentIndex()));
}

void DrawShapeToolPage::currentExtensionDidChange(const size_t index)
{
  auto icon = loadSVGIcon(m_extensionManager.currentExtension().iconPath());
  m_extensionButton->setIcon(icon);
  m_extensionPages->setCurrentIndex(int(index));
  if (
    m_extensionManager.document().map().worldNode().mapFormat()
    == mdl::MapFormat::SourceVMF)
  {
    // Shape parameters are for drawing, not displacement editing. Only the active
    // page contributes a width, and gives up its place while displacement controls
    // are shown. Otherwise hidden (often very wide) pages squeeze the shared row.
    const auto* bar = findChild<SourceDisplacementPaintBar*>();
    const auto showParameters = !bar || !bar->wanted();
    for (auto i = 0; i < m_extensionPages->count(); ++i)
    {
      auto* page = m_extensionPages->widget(i);
      auto policy = page->sizePolicy();
      const auto active = showParameters && i == m_extensionPages->currentIndex();
      policy.setHorizontalPolicy(active ? QSizePolicy::Preferred : QSizePolicy::Ignored);
      page->setSizePolicy(policy);
      page->setVisible(active);
    }
  }
}

void DrawShapeToolPage::preferenceDidChange(const std::filesystem::path& path)
{
  if (path == Preferences::GroupBrushesCreatedByShapeTool.path)
  {
    m_groupButton->setChecked(pref(Preferences::GroupBrushesCreatedByShapeTool));
  }
}

} // namespace tb::ui

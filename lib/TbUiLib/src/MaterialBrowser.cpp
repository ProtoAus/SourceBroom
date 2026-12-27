/*
 Copyright (C) 2010 Kristian Duske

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

#include "ui/MaterialBrowser.h"

#include <QAction>
#include <QActionGroup>
#include <QLineEdit>
#include <QLocale>
#include <QMenu>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QToolButton>
#include <QVBoxLayout>
#include <QtGlobal>

#include "base/PreferenceManager.h"
#include "gl/Material.h"
#include "gl/MaterialManager.h"
#include "mdl/GameInfo.h"
#include "mdl/Map.h"
#include "mdl/MapFormat.h"
#include "mdl/SourceMaterialCategory.h"
#include "mdl/WorldNode.h"
#include "prefs/Preferences.h"
#include "ui/MapDocument.h"
#include "ui/MaterialBrowserView.h"
#include "ui/SearchBox.h"
#include "ui/ViewConstants.h"

#include <algorithm>
#include <variant>

// for use in QVariant
Q_DECLARE_METATYPE(tb::ui::MaterialSortOrder)

namespace tb::ui
{

MaterialBrowser::MaterialBrowser(
  AppController& appController, MapDocument& document, QWidget* parent)
  : QWidget{parent}
  , m_document{document}
{
  createGui(appController);
  bindEvents();
  connectObservers();
  reload();
}

const gl::Material* MaterialBrowser::selectedMaterial() const
{
  return m_view->selectedMaterial();
}

void MaterialBrowser::setSelectedMaterial(const gl::Material* selectedMaterial)
{
  m_view->setSelectedMaterial(selectedMaterial);
}

void MaterialBrowser::revealMaterial(const gl::Material* material)
{
  setFilterText("");
  if (material)
  {
    // Revealing a material that the listing leaves out lists its kind in this browser,
    // without changing the stored choice.
    const auto category = m_view->hidingCategory(material->name());
    if (category)
    {
      m_view->setHiddenSourceCategories(
        m_view->hiddenSourceCategories() & ~mdl::sourceMaterialCategoryBit(*category));
    }
    if (std::holds_alternative<gl::ResourceFailed>(material->textureResource().state()))
    {
      m_view->setHideUnavailable(false);
    }
    updateShowButton();
    if (category)
    {
      emit sourceListingChanged();
    }
  }
  m_view->revealMaterial(material);
}

void MaterialBrowser::setSortOrder(const MaterialSortOrder sortOrder)
{
  m_view->setSortOrder(sortOrder);
  for (auto* action : m_sortOrderChoice->menu()->actions())
  {
    if (action->data().value<MaterialSortOrder>() == sortOrder)
    {
      action->setChecked(true);
      m_sortOrderChoice->setText(action->text());
    }
  }
}

void MaterialBrowser::setGroup(const bool group)
{
  m_view->setGroup(group);
  m_groupButton->setChecked(group);
}

void MaterialBrowser::setHideUnused(const bool hideUnused)
{
  m_view->setHideUnused(hideUnused);
  m_usedButton->setChecked(hideUnused);
}

void MaterialBrowser::setFilterText(const std::string& filterText)
{
  if (m_view->setFilterText(filterText))
  {
    emit filterChanged();
  }
  m_filterBox->setText(QString::fromStdString(filterText));
}

void MaterialBrowser::setMaterialManager(gl::MaterialManager* manager)
{
  m_view->setMaterialManager(manager);
}

void MaterialBrowser::setBrowsingEnabled(const bool enabled)
{
  m_view->setBrowsingEnabled(enabled);
}

bool MaterialBrowser::acceptsMaterialName(const std::string& name) const
{
  return m_view->acceptsMaterialName(name);
}

void MaterialBrowser::setMaterialFolder(const std::string& folder)
{
  if (m_view->setMaterialFolder(folder))
  {
    emit filterChanged();
  }
}

uint32_t MaterialBrowser::hiddenSourceCategories() const
{
  return m_view->hiddenSourceCategories();
}

void MaterialBrowser::setMatchAllTerms(const bool matchAll)
{
  m_view->setMatchAllTerms(matchAll);
}

void MaterialBrowser::setFollowCurrentMaterial(const bool follow)
{
  m_followCurrentMaterial = follow;
  if (follow)
  {
    updateSelectedMaterial();
  }
}

void MaterialBrowser::pickAnyMaterial(std::function<bool(const gl::Material&)> filter)
{
  m_picksAnyMaterial = true;
  applySourceListing();
  m_view->setMaterialFilter(std::move(filter));
}

void MaterialBrowser::setShowBrowseButton(const bool show)
{
  m_showBrowseButton = show;
  m_browseButton->setVisible(show && listsSourceMaterials());
}

void MaterialBrowser::focusSearch()
{
  m_filterBox->setFocus(Qt::ShortcutFocusReason);
  m_filterBox->selectAll();
}

/**
 * See EntityBrowser::createGui
 */
void MaterialBrowser::createGui(AppController& appController)
{
  auto* browserPanel = new QWidget{};
  m_scrollBar = new QScrollBar{Qt::Vertical};

  m_view = new MaterialBrowserView{appController, m_scrollBar, m_document};

  auto* browserPanelSizer = new QHBoxLayout{};
  browserPanelSizer->setContentsMargins(0, 0, 0, 0);
  browserPanelSizer->setSpacing(0);
  browserPanelSizer->addWidget(m_view, 1);
  browserPanelSizer->addWidget(m_scrollBar, 0);
  browserPanel->setLayout(browserPanelSizer);

  m_sortOrderChoice = new QToolButton{};
  m_sortOrderChoice->setObjectName("materialBrowserSort");
  m_sortOrderChoice->setText(tr("Name"));
  m_sortOrderChoice->setPopupMode(QToolButton::InstantPopup);
  m_sortOrderChoice->setToolTip(tr("Select ordering criterion"));
  auto* sortMenu = new QMenu{m_sortOrderChoice};
  auto* sortGroup = new QActionGroup{sortMenu};
  sortGroup->setExclusive(true);
  for (const auto& [label, order] :
       {std::pair{tr("Name"), MaterialSortOrder::Name},
        std::pair{tr("Usage"), MaterialSortOrder::Usage}})
  {
    auto* action = sortMenu->addAction(label);
    action->setCheckable(true);
    action->setData(QVariant::fromValue(order));
    action->setChecked(order == MaterialSortOrder::Name);
    sortGroup->addAction(action);
  }
  m_sortOrderChoice->setMenu(sortMenu);
  connect(sortGroup, &QActionGroup::triggered, this, [this](const auto* action) {
    setSortOrder(action->data().template value<MaterialSortOrder>());
  });

  m_groupButton = new QToolButton{};
  m_groupButton->setObjectName("materialBrowserGroup");
  m_groupButton->setText(tr("Group"));
  m_groupButton->setToolTip(tr("Group materials by material collection"));
  m_groupButton->setCheckable(true);
  connect(m_groupButton, &QAbstractButton::clicked, this, [&]() {
    m_view->setGroup(m_groupButton->isChecked());
  });

  m_usedButton = new QToolButton{};
  m_usedButton->setObjectName("materialBrowserUsed");
  m_usedButton->setText(tr("Used"));
  m_usedButton->setToolTip(tr("Only show materials currently in use"));
  m_usedButton->setCheckable(true);
  connect(m_usedButton, &QAbstractButton::clicked, this, [&]() {
    m_view->setHideUnused(m_usedButton->isChecked());
  });

  createShowMenu();

  m_browseButton = new QToolButton{};
  m_browseButton->setObjectName("sourceBrowseMaterials");
  m_browseButton->setText(tr("Browse"));
  m_browseButton->setToolTip(
    tr("Open the full material browser. Browsing does not change selected faces."));
  m_browseButton->hide();
  connect(m_browseButton, &QToolButton::clicked, this, &MaterialBrowser::browseRequested);

  // One native button class, frame, height and popup style throughout this row.
  // In particular Name and Show use the same menu arrow, not a combo-box arrow.
  const auto height = std::max(24, fontMetrics().height() + 10);
  for (auto* button :
       {m_sortOrderChoice, m_groupButton, m_usedButton, m_showButton, m_browseButton})
  {
    button->setToolButtonStyle(Qt::ToolButtonTextOnly);
    button->setAutoRaise(false);
    button->setFixedHeight(height);
    button->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
  }

  m_filterBox = createSearchBox();
  m_filterBox->setObjectName("materialBrowserSearch");
  m_filterBox->setAccessibleName(tr("Search materials"));
  m_filterBox->setMinimumWidth(60);
  m_filterBox->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
  m_filterBox->setFixedHeight(height);
  connect(m_filterBox, &QLineEdit::textEdited, this, [&]() {
    m_view->setFilterText(m_filterBox->text().toStdString());
    emit filterChanged();
  });

  auto* controlLayout = new QHBoxLayout{};
  controlLayout->setContentsMargins(
    LayoutConstants::NarrowHMargin,
    LayoutConstants::NarrowVMargin,
    LayoutConstants::NarrowHMargin,
    LayoutConstants::NarrowVMargin);
  controlLayout->setSpacing(LayoutConstants::NarrowHMargin);
  controlLayout->addWidget(m_sortOrderChoice);
  controlLayout->addWidget(m_groupButton);
  controlLayout->addWidget(m_usedButton);
  controlLayout->addWidget(m_showButton);
  controlLayout->addWidget(m_browseButton);
  controlLayout->addWidget(m_filterBox, 1);

  auto* outerLayout = new QVBoxLayout{};
  outerLayout->setContentsMargins(0, 0, 0, 0);
  outerLayout->setSpacing(0);
  outerLayout->addWidget(browserPanel, 1);
  outerLayout->addLayout(controlLayout, 0);

  setLayout(outerLayout);
}

void MaterialBrowser::createShowMenu()
{
  // The default of Preferences::SourceMaterialBrowserHiddenCategories.
  static_assert(mdl::NonWorldSourceMaterialCategories == 0x7e);

  m_showButton = new QToolButton{};
  m_showButton->setObjectName("materialBrowserShow");
  m_showButton->setText(tr("Show"));
  m_showButton->setPopupMode(QToolButton::InstantPopup);
  m_showButton->setToolButtonStyle(Qt::ToolButtonTextOnly);

  auto* menu = new QMenu{m_showButton};
  menu->setToolTipsVisible(true);
  using Category = mdl::SourceMaterialCategory;
  struct Kind
  {
    Category category;
    const char* objectName;
    QString label;
    QString toolTip;
  };
  const auto kinds = std::vector<Kind>{
    {Category::Model,
     "materialBrowserShowModels",
     tr("Model materials"),
     tr("Prop, weapon and character skins (models/). Not made for brush faces.")},
    {Category::Decal,
     "materialBrowserShowDecals",
     tr("Decals and overlays"),
     tr("decals/ and overlays/")},
    {Category::Effect,
     "materialBrowserShowEffects",
     tr("Effects, particles and sprites"),
     tr("effects/, particle/, sprites/, detail sprites and rope materials")},
    {Category::Interface,
     "materialBrowserShowInterface",
     tr("Interface, HUD and icons"),
     tr("vgui/, hud/, console/, item icons and map overviews")},
    {Category::Skybox,
     "materialBrowserShowSkyboxes",
     tr("Skybox faces"),
     tr("skybox/. Sky brushes use tools/toolsskybox instead.")},
    {Category::Internal,
     "materialBrowserShowInternal",
     tr("Engine, editor and debug materials"),
     tr("debug/, engine/, editor/, shader tests and compiler-generated maps/")},
  };
  const auto storeChoices = [this] {
    auto hidden = uint32_t{0};
    for (const auto& [bit, action] : m_categoryActions)
    {
      hidden |= action->isChecked() ? 0u : bit;
    }
    // Read every choice first: each change notification re-applies the stored
    // choices to every open browser, including the check marks of this menu.
    const auto hideUnavailable = !m_unavailableAction->isChecked();
    setPref(Preferences::SourceMaterialBrowserHiddenCategories, int(hidden));
    setPref(Preferences::SourceMaterialBrowserHideUnavailable, hideUnavailable);
  };
  for (const auto& kind : kinds)
  {
    auto* action = menu->addAction(kind.label);
    action->setObjectName(kind.objectName);
    action->setToolTip(kind.toolTip);
    action->setCheckable(true);
    connect(action, &QAction::triggered, this, storeChoices);
    m_categoryActions.emplace_back(mdl::sourceMaterialCategoryBit(kind.category), action);
  }
  menu->addSeparator();
  m_unavailableAction = menu->addAction(tr("Materials without a preview"));
  m_unavailableAction->setObjectName("materialBrowserShowUnavailable");
  m_unavailableAction->setToolTip(tr(
    "Materials whose image is missing or is drawn by the engine at run time. "
    "Hover a tile for the reason."));
  m_unavailableAction->setCheckable(true);
  connect(m_unavailableAction, &QAction::triggered, this, storeChoices);
  menu->addSeparator();
  const auto setAll = [this, storeChoices](const bool shown) {
    for (const auto& [bit, action] : m_categoryActions)
    {
      action->setChecked(shown);
    }
    m_unavailableAction->setChecked(shown);
    storeChoices();
  };
  auto* everything = menu->addAction(tr("Show everything"));
  everything->setObjectName("materialBrowserShowEverything");
  connect(everything, &QAction::triggered, this, [setAll] { setAll(true); });
  auto* worldOnly = menu->addAction(tr("World materials only"));
  worldOnly->setObjectName("materialBrowserShowWorldOnly");
  connect(worldOnly, &QAction::triggered, this, [setAll] { setAll(false); });
  m_showButton->setMenu(menu);
}

bool MaterialBrowser::listsSourceMaterials() const
{
  return m_document.map().worldNode().mapFormat() == mdl::MapFormat::SourceVMF;
}

void MaterialBrowser::applySourceListing()
{
  const auto source = listsSourceMaterials();
  const auto hiddenBefore = m_view->hiddenSourceCategories();
  m_view->setHiddenSourceCategories(
    source && !m_picksAnyMaterial
      ? uint32_t(pref(Preferences::SourceMaterialBrowserHiddenCategories))
      : 0u);
  m_view->setHideUnavailable(
    source && pref(Preferences::SourceMaterialBrowserHideUnavailable));
  m_showButton->setVisible(source && !m_picksAnyMaterial);
  m_browseButton->setVisible(source && m_showBrowseButton);
  updateShowButton();
  if (m_view->hiddenSourceCategories() != hiddenBefore)
  {
    emit sourceListingChanged();
  }
}

void MaterialBrowser::updateShowButton()
{
  const auto hidden = m_view->hiddenSourceCategories();
  for (const auto& [bit, action] : m_categoryActions)
  {
    const auto blocker = QSignalBlocker{action};
    action->setChecked((hidden & bit) == 0);
  }
  const auto blocker = QSignalBlocker{m_unavailableAction};
  m_unavailableAction->setChecked(!m_view->hidesUnavailable());
  const auto locale = QLocale{};
  m_showButton->setToolTip(
    tr(
      "Choose which kinds of Source material are listed.\n"
      "%1 of %2 materials listed. Opening a folder, or Used, lists every kind.")
      .arg(locale.toString(qulonglong(m_view->listedMaterialCount())))
      .arg(locale.toString(qulonglong(m_view->catalogueMaterialCount()))));
}

void MaterialBrowser::bindEvents()
{
  connect(
    m_view,
    &MaterialBrowserView::materialSelected,
    this,
    &MaterialBrowser::materialSelected);
  connect(
    m_view,
    &MaterialBrowserView::listedMaterialsChanged,
    this,
    &MaterialBrowser::updateShowButton);
}

void MaterialBrowser::connectObservers()
{
  m_notifierConnection += m_document.documentWasLoadedNotifier.connect([&] { reload(); });
  m_notifierConnection += m_document.documentDidChangeNotifier.connect([&] {
    // Geometry edits do not change the catalogue or its thumbnail geometry.
    // The view separately rebuilds usage-sorted/filtered layouts when counts change.
    updateSelectedMaterial();
    m_view->update();
  });
  m_notifierConnection +=
    m_document.materialCollectionsDidChangeNotifier.connect([&] { reload(); });
  m_notifierConnection += m_document.currentMaterialNameDidChangeNotifier.connect(
    [&] { updateSelectedMaterial(); });

  auto& prefs = PreferenceManager::instance();
  m_notifierConnection +=
    prefs.preferenceDidChangeNotifier.connect([&](const auto& path) {
      if (
        path == Preferences::SourceMaterialBrowserHiddenCategories.path
        || path == Preferences::SourceMaterialBrowserHideUnavailable.path)
      {
        applySourceListing();
      }
      else if (
        path == m_document.map().gameInfo().gamePathPreference.path
        || path == Preferences::MaterialBrowserIconSize.path)
      {
        reload();
      }
      else
      {
        m_view->update();
      }
    });
}

void MaterialBrowser::reload()
{
  if (m_view)
  {
    applySourceListing();
    updateSelectedMaterial();
    m_view->invalidate();
    m_view->update();
  }
}

void MaterialBrowser::updateSelectedMaterial()
{
  if (!m_followCurrentMaterial)
  {
    return;
  }
  auto& map = m_document.map();

  const auto& materialName = map.currentMaterialName();
  const auto* material = map.materialManager().material(materialName);
  m_view->setSelectedMaterial(material);
}

} // namespace tb::ui

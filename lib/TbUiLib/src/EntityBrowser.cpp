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

#include "ui/EntityBrowser.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QMetaObject>
#include <QPushButton>
#include <QScrollBar>
#include <QtGlobal>

#include "base/PreferenceManager.h"
#include "mdl/EntityDefinitionManager.h"
#include "mdl/EntityDefinitionUtils.h"
#include "mdl/EntityNode.h"
#include "mdl/GameConfig.h"
#include "mdl/GameInfo.h"
#include "mdl/Map.h"
#include "mdl/MapFormat.h"
#include "mdl/WorldNode.h"
#include "ui/EntityBrowserView.h"
#include "ui/MapDocument.h"
#include "ui/MapWindow.h"
#include "ui/SearchBox.h"
#include "ui/ViewConstants.h"

#include "kd/string_compare.h"
#include "kd/string_utils.h"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

// for use in QVariant
Q_DECLARE_METATYPE(tb::mdl::EntityDefinitionSortOrder)

namespace tb::ui
{
namespace
{
constexpr auto MaxRecentClassnames = size_t{9};

// One stored string per game: recently placed class names, most recent first.
Preference<std::string> recentClassnamesPreference(const mdl::Map& map)
{
  return Preference<std::string>{
    std::filesystem::path{"Entity Browser"} / "Recent" / map.gameInfo().gameConfig.name,
    ""};
}

template <typename Visit>
void visitNodes(const mdl::Node& node, const Visit& visit)
{
  visit(node);
  for (const auto* child : node.children())
  {
    visitNodes(*child, visit);
  }
}
} // namespace

EntityBrowser::EntityBrowser(
  AppController& appController, MapDocument& document, QWidget* parent)
  : QWidget{parent}
  , m_document{document}
{
  createGui(appController);
  connectObservers();
  applyFormatDefaults();
}

void EntityBrowser::reload()
{
  if (m_view)
  {
    m_view->setDefaultModelScaleExpression(
      m_document.map().worldNode().entityPropertyConfig().defaultModelScaleExpression);

    m_view->invalidate();
  }
}

void EntityBrowser::createGui(AppController& appController)
{
  m_scrollBar = new QScrollBar{Qt::Vertical};
  m_view = new EntityBrowserView{appController, m_scrollBar, m_document};

  auto* browserPanelSizer = new QHBoxLayout{};
  browserPanelSizer->setContentsMargins(0, 0, 0, 0);
  browserPanelSizer->setSpacing(0);
  browserPanelSizer->addWidget(m_view, 1);
  browserPanelSizer->addWidget(m_scrollBar, 0);

  auto* browserPanel = new QWidget{};
  browserPanel->setLayout(browserPanelSizer);

  m_sortOrderChoice = new QComboBox{};
  m_sortOrderChoice->addItem(
    tr("Name"), QVariant::fromValue(mdl::EntityDefinitionSortOrder::Name));
  m_sortOrderChoice->addItem(
    tr("Usage"), QVariant::fromValue(mdl::EntityDefinitionSortOrder::Usage));
  m_sortOrderChoice->setCurrentIndex(0);
  m_sortOrderChoice->setToolTip(tr("Select ordering criterion"));
  connect(
    m_sortOrderChoice, QOverload<int>::of(&QComboBox::activated), this, [&](int index) {
      auto sortOrder = static_cast<mdl::EntityDefinitionSortOrder>(
        m_sortOrderChoice->itemData(index).toInt());
      m_view->setSortOrder(sortOrder);
    });

  m_groupButton = new QPushButton{tr("Group")};
  m_groupButton->setToolTip(tr("Group entity definitions by category"));
  m_groupButton->setCheckable(true);
  connect(m_groupButton, &QAbstractButton::clicked, this, [&]() {
    m_view->setGroup(m_groupButton->isChecked());
  });

  m_usedButton = new QPushButton{tr("Used")};
  m_usedButton->setToolTip(tr("Only show entity definitions currently in use"));
  m_usedButton->setCheckable(true);
  connect(m_usedButton, &QAbstractButton::clicked, this, [&]() {
    m_view->setHideUnused(m_usedButton->isChecked());
  });

  m_reportButton = new QPushButton{tr("Report…")};
  m_reportButton->setObjectName("openEntityReport");
  m_reportButton->setToolTip(tr("Browse the entities placed in this map"));
  connect(m_reportButton, &QAbstractButton::clicked, this, [this] {
    if (auto* owner = qobject_cast<MapWindow*>(window()))
    {
      owner->showEntityReport();
    }
  });

  m_filterBox = createSearchBox();
  connect(m_filterBox, &QLineEdit::textEdited, this, [&]() {
    m_view->setFilterText(m_filterBox->text().toStdString());
  });

  auto* controlSizer = new QHBoxLayout{};
  controlSizer->setContentsMargins(
    LayoutConstants::NarrowHMargin,
    LayoutConstants::NarrowVMargin,
    LayoutConstants::NarrowHMargin,
    LayoutConstants::NarrowVMargin);
  controlSizer->setSpacing(LayoutConstants::NarrowHMargin);
  controlSizer->addWidget(m_sortOrderChoice, 0);
  controlSizer->addWidget(m_groupButton, 0);
  controlSizer->addWidget(m_usedButton, 0);
  controlSizer->addWidget(m_reportButton, 0);
  controlSizer->addWidget(m_filterBox, 1);

  auto* outerSizer = new QVBoxLayout{};
  outerSizer->setContentsMargins(0, 0, 0, 0);
  outerSizer->setSpacing(0);
  outerSizer->addWidget(browserPanel, 1);
  outerSizer->addLayout(controlSizer, 0);

  setLayout(outerSizer);
}

void EntityBrowser::applyFormatDefaults()
{
  m_removedNodes.clear();
  const auto& map = m_document.map();
  const auto source = map.worldNode().mapFormat() == mdl::MapFormat::SourceVMF;
  m_view->setGroupByKind(source);
  m_reportButton->setVisible(source);
  m_groupButton->setToolTip(
    source
      ? tr(
          "Group by kind of entity: recently used first, then player spawns, lights, "
          "props and the rest. The order within a group follows the sort choice.")
      : tr("Group entity definitions by category"));
  if (source)
  {
    // The flat list of a Source FGD is a few hundred names in a row.
    m_groupButton->setChecked(true);
    m_view->setGroup(true);
  }
  // Copy at once: an unset preference returns a reference into the temporary.
  const auto stored =
    std::string{PreferenceManager::instance().get(recentClassnamesPreference(map))};
  m_recentClassnames = kdl::str_split(stored, " ");
  if (m_recentClassnames.size() > MaxRecentClassnames)
  {
    m_recentClassnames.resize(MaxRecentClassnames);
  }
  m_view->setRecentClassnames(m_recentClassnames);
}

void EntityBrowser::nodesWereAdded(const std::vector<mdl::Node*>& nodes)
{
  auto added = std::vector<std::string>{};
  for (const auto* node : nodes)
  {
    visitNodes(*node, [&](const mdl::Node& visited) {
      if (m_removedNodes.erase(&visited) != 0)
      {
        return; // Back in the map, not new to it.
      }
      if (const auto* entityNode = dynamic_cast<const mdl::EntityNode*>(&visited))
      {
        added.push_back(entityNode->entity().classname());
      }
    });
  }
  // Only what the browser offers: point classes it knows.
  const auto& manager = m_document.map().entityDefinitionManager();
  auto recent = m_recentClassnames;
  for (const auto& classname : added)
  {
    const auto* definition = manager.definition(classname);
    if (!definition || !definition->pointEntityDefinition)
    {
      continue;
    }
    std::erase_if(
      recent, [&](const auto& other) { return kdl::ci::str_is_equal(other, classname); });
    recent.insert(recent.begin(), definition->name);
  }
  if (recent.size() > MaxRecentClassnames)
  {
    recent.resize(MaxRecentClassnames);
  }
  if (recent != m_recentClassnames)
  {
    m_recentClassnames = std::move(recent);
    m_view->setRecentClassnames(m_recentClassnames);
    // Stored on the next turn of the event loop: a preference change notifies every
    // panel at once, and this runs in the middle of the command that adds the nodes.
    if (!std::exchange(m_recentClassnamesUnsaved, true))
    {
      QMetaObject::invokeMethod(
        this,
        [this] {
          m_recentClassnamesUnsaved = false;
          auto& prefs = PreferenceManager::instance();
          prefs.set(
            recentClassnamesPreference(m_document.map()),
            kdl::str_join(m_recentClassnames, " "));
          prefs.saveChanges();
        },
        Qt::QueuedConnection);
    }
  }
}

void EntityBrowser::connectObservers()
{
  m_notifierConnection += m_document.documentWasLoadedNotifier.connect([&]() {
    applyFormatDefaults();
    reload();
  });
  m_notifierConnection +=
    m_document.nodesWereAddedNotifier.connect(this, &EntityBrowser::nodesWereAdded);
  m_notifierConnection +=
    m_document.nodesWereRemovedNotifier.connect([&](const auto& nodes) {
      // Bounded: deleting a large part of a map must not keep its addresses forever.
      if (m_removedNodes.size() > 65536)
      {
        m_removedNodes.clear();
      }
      for (const auto* node : nodes)
      {
        visitNodes(
          *node, [&](const mdl::Node& removed) { m_removedNodes.insert(&removed); });
      }
    });
  m_notifierConnection +=
    m_document.documentDidChangeNotifier.connect([&]() { reload(); });
  m_notifierConnection +=
    m_document.resourcesWereProcessedNotifier.connect([&](const auto&) { reload(); });
  m_notifierConnection +=
    m_document.entityDefinitionsDidChangeNotifier.connect([&]() { reload(); });

  auto& prefs = PreferenceManager::instance();
  m_notifierConnection +=
    prefs.preferenceDidChangeNotifier.connect([&](const auto& path) {
      if (path == m_document.map().gameInfo().gamePathPreference.path)
      {
        reload();
      }
      else
      {
        m_view->update();
      }
    });
}

} // namespace tb::ui

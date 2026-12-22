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

#pragma once

#include <QWidget>

#include "base/NotifierConnection.h"

#include <string>
#include <unordered_set>
#include <vector>

class QPushButton;
class QComboBox;
class QLineEdit;
class QScrollBar;

namespace tb::mdl
{
class Node;
}

namespace tb::ui
{
class AppController;
class EntityBrowserView;
class MapDocument;

class EntityBrowser : public QWidget
{
  Q_OBJECT
private:
  MapDocument& m_document;
  QComboBox* m_sortOrderChoice = nullptr;
  QPushButton* m_groupButton = nullptr;
  QPushButton* m_usedButton = nullptr;
  QPushButton* m_reportButton = nullptr;
  QLineEdit* m_filterBox = nullptr;
  QScrollBar* m_scrollBar = nullptr;
  EntityBrowserView* m_view = nullptr;
  // Point entity classes placed most recently in maps of this game, most recent
  // first. Stored per game, so they are there again in the next session.
  std::vector<std::string> m_recentClassnames;
  bool m_recentClassnamesUnsaved = false;
  // Nodes that left the map. One that comes back (a move to another layer or group,
  // an undone deletion) was not placed anew and does not count as recently used.
  // Compared by address only, never dereferenced.
  std::unordered_set<const mdl::Node*> m_removedNodes;

  NotifierConnection m_notifierConnection;

public:
  EntityBrowser(
    AppController& appController, MapDocument& document, QWidget* parent = nullptr);

  void reload();

private:
  void createGui(AppController& appController);

  void connectObservers();
  // Source maps group by kind of entity by default; other formats are unchanged.
  void applyFormatDefaults();
  void nodesWereAdded(const std::vector<mdl::Node*>& nodes);
};

} // namespace tb::ui

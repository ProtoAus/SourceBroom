/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "ui/EntityReport.h"

#include <QAbstractTableModel>
#include <QCheckBox>
#include <QComboBox>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSortFilterProxyModel>
#include <QSplitter>
#include <QTableView>
#include <QTimer>
#include <QVBoxLayout>

#include "mdl/CommandProcessor.h"
#include "mdl/EditorContext.h"
#include "mdl/EntityNode.h"
#include "mdl/Map.h"
#include "mdl/Map_Selection.h"
#include "mdl/Map_SourceProps.h"
#include "mdl/Transaction.h"
#include "mdl/VmfScene.h"
#include "mdl/WorldNode.h"
#include "ui/Inspector.h"
#include "ui/MapDocument.h"
#include "ui/MapView.h"
#include "ui/MapViewToolBox.h"
#include "ui/MapWindow.h"
#include "ui/QPathUtils.h"
#include "ui/QVecUtils.h"
#include "ui/SourceModelPreview.h"

#include "kd/result.h"

#include <algorithm>
#include <array>
#include <unordered_set>
#include <vector>

namespace tb::ui
{
namespace
{
enum Column
{
  Classname,
  Targetname,
  Kind,
  Id,
  Position,
  Model,
  ColumnCount
};

enum Filter
{
  All,
  Points,
  Brushes,
  Named,
  Outputs,
  Hidden,
  Selected
};

QString entityValue(const mdl::Entity& entity, const char* key)
{
  const auto* value = entity.property(key);
  return value ? QString::fromStdString(*value) : QString{};
}

mdl::ModelSpecification previewModel(const mdl::Entity& entity)
{
  auto spec = entity.modelSpecification() | kdl::value_or(mdl::ModelSpecification{});
  // A prop can still have a useful model when its FGD is missing.
  const auto path = pathFromQString(entityValue(entity, "model").replace('\\', '/'));
  if (mdl::isSourceModelPath(path))
  {
    spec.path = path;
    spec.skinIndex = entityValue(entity, "skin").toUInt();
    spec.body = entityValue(entity, "body").toUInt();
  }
  return mdl::isSourceModelPath(spec.path) ? spec : mdl::ModelSpecification{};
}

QString describe(const mdl::Entity& entity)
{
  auto lines = QStringList{};
  for (const auto& prop : entity.properties())
  {
    lines << QString::fromStdString(prop.key()) + " = "
               + QString::fromStdString(prop.value());
  }
  if (!entity.sourceConnections().empty())
  {
    lines << "" << EntityReport::tr("Outputs");
    for (const auto& output : entity.sourceConnections())
    {
      lines << QString::fromStdString(output.event) + " → "
                 + QString::fromStdString(output.value).replace(QChar{0x1b}, ',');
    }
  }
  return lines.join('\n');
}

struct Row
{
  mdl::NodePath path;
  size_t binding;
  std::array<QString, ColumnCount> cells;
  QString details;
  bool brush;
  bool outputs;
  bool hidden;
  bool selected;

  bool matches(const int filter, const QStringList& terms) const
  {
    if (
      (filter == Points && (brush || path.indices.empty()))
      || (filter == Brushes && !brush) || (filter == Named && cells[Targetname].isEmpty())
      || (filter == Outputs && !outputs) || (filter == Hidden && !hidden)
      || (filter == Selected && !selected))
    {
      return false;
    }
    return std::ranges::all_of(terms, [&](const auto& term) {
      if (term.startsWith('#') && term.size() > 1 && term[1].isDigit())
      {
        return cells[Id] == QStringView{term}.sliced(1);
      }
      const auto contains = [&](const QString& s) {
        return s.contains(term, Qt::CaseInsensitive);
      };
      return contains(details) || std::ranges::any_of(cells, contains);
    });
  }
};
} // namespace

class EntityReportModel : public QAbstractTableModel
{
private:
  std::vector<Row> m_rows;
  std::vector<size_t> m_matches;

public:
  using QAbstractTableModel::QAbstractTableModel;
  int rowCount(const QModelIndex& parent = {}) const override
  {
    return parent.isValid() ? 0 : int(m_matches.size());
  }
  int columnCount(const QModelIndex& parent = {}) const override
  {
    return parent.isValid() ? 0 : ColumnCount;
  }
  size_t total() const { return m_rows.size(); }
  const Row& row(const QModelIndex& index) const
  {
    return m_rows[m_matches[size_t(index.row())]];
  }

  QVariant headerData(int column, Qt::Orientation orientation, int role) const override
  {
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole)
    {
      return {};
    }
    const auto labels = std::array{
      tr("Class"), tr("Name"), tr("Type"), tr("ID"), tr("Position"), tr("Model")};
    return labels[size_t(column)];
  }

  QVariant data(const QModelIndex& index, int role) const override
  {
    if (
      !index.isValid()
      || (role != Qt::DisplayRole && role != Qt::ToolTipRole && role != Qt::UserRole))
    {
      return {};
    }
    const auto& text = row(index).cells[size_t(index.column())];
    if (role == Qt::UserRole && index.column() == Id)
    {
      return text.rightJustified(20, '0');
    }
    return role == Qt::ToolTipRole ? text.toHtmlEscaped() : text;
  }

  void update(const mdl::Map& map, bool reload, int filter, const QString& search)
  {
    beginResetModel();
    if (reload)
    {
      m_rows.clear();
      auto path = mdl::NodePath{};
      // Build paths during traversal, rather than scanning siblings for every row.
      const auto visit = [&](auto&& self, const mdl::Node& node) -> void {
        if (const auto* base = dynamic_cast<const mdl::EntityNodeBase*>(&node))
        {
          const auto& entity = base->entity();
          const auto world = path.indices.empty();
          const auto brush = !world && node.hasChildren();
          const auto hidden = !world && !map.editorContext().visible(node);
          auto kind = world ? tr("World") : brush ? tr("Brush") : tr("Point");
          if (hidden)
          {
            kind += tr(" (hidden)");
          }
          m_rows.push_back(
            Row{
              path,
              node.lineNumber(),
              {QString::fromStdString(entity.classname()),
               entityValue(entity, "targetname"),
               kind,
               QString::fromStdString(map.vmfScene()->nativeId(node)),
               world ? QString{}
                     : toString(brush ? node.logicalBounds().center() : entity.origin()),
               entityValue(entity, "model")},
              describe(entity),
              brush,
              !entity.sourceConnections().empty(),
              hidden,
              !world && (node.transitivelySelected() || node.descendantSelected())});
          if (!world)
          {
            return;
          }
        }
        for (size_t i = 0; i < node.childCount(); ++i)
        {
          path.indices.push_back(i);
          self(self, *node.children()[i]);
          path.indices.pop_back();
        }
      };
      visit(visit, map.worldNode());
      for (const auto& omitted : map.vmfScene()->unprojectedEntities())
      {
        const auto& entity = omitted.entity;
        m_rows.push_back(
          Row{
            {},
            omitted.entry + 1,
            {QString::fromStdString(entity.classname()),
             entityValue(entity, "targetname"),
             tr("Brush (not projected)"),
             QString::fromStdString(omitted.nativeId),
             {},
             entityValue(entity, "model")},
            describe(entity),
            true,
            !entity.sourceConnections().empty(),
            omitted.wrapperHidden,
            false});
      }
    }
    const auto terms = search.simplified().split(' ', Qt::SkipEmptyParts);
    m_matches.clear();
    for (size_t i = 0; i < m_rows.size(); ++i)
    {
      if (m_rows[i].matches(filter, terms))
      {
        m_matches.push_back(i);
      }
    }
    endResetModel();
  }

  mdl::EntityNode* resolve(mdl::Map& map, const QModelIndex& index) const
  {
    if (!index.isValid() || map.commandProcessor().isTransactionActive())
    {
      return nullptr;
    }
    // VMF file positions are unique scene bindings, unlike names or even native
    // IDs in a read-only preview. A moved/replaced child must never be retargeted.
    const auto& item = row(index);
    auto* node = dynamic_cast<mdl::EntityNode*>(map.worldNode().resolvePath(item.path));
    return node && node->lineNumber() == item.binding ? node : nullptr;
  }
};

EntityReport::EntityReport(AppController& appController, MapWindow& window, MapView& view)
  : QDialog{&window}
  , m_window{window}
  , m_view{view}
{
  auto& document = window.document();
  setWindowTitle(tr("Entity Report"));
  resize(1060, 560);
  auto* layout = new QVBoxLayout{this};
  auto* filters = new QHBoxLayout{};
  m_search = new QLineEdit{};
  m_search->setClearButtonEnabled(true);
  m_search->setAccessibleName(tr("Search placed entities"));
  new QShortcut{QKeySequence::Find, this, [this] { focusSearch(); }};
  m_search->setPlaceholderText(
    tr("Search class, name, #ID, model, properties or outputs…"));
  m_search->setToolTip(
    tr("Match all words, in any order. Use #42 for an exact entity ID."));
  m_filter = new QComboBox{};
  m_filter->addItems(
    {tr("All entities"),
     tr("Point entities"),
     tr("Brush entities"),
     tr("Named"),
     tr("With outputs"),
     tr("Hidden"),
     tr("Selected in map")});
  m_count = new QLabel{};
  filters->addWidget(m_search, 1);
  filters->addWidget(m_filter);
  filters->addWidget(m_count);
  layout->addLayout(filters);

  auto* splitter = new QSplitter{Qt::Horizontal};
  m_table = new QTableView{};
  m_table->setAccessibleName(tr("Map entities"));
  auto* down =
    new QShortcut{QKeySequence{Qt::Key_Down}, m_search, [this] { m_table->setFocus(); }};
  down->setContext(Qt::WidgetShortcut);
  m_model = new EntityReportModel{this};
  m_sort = new QSortFilterProxyModel{this};
  m_sort->setSourceModel(m_model);
  m_sort->setSortRole(Qt::UserRole);
  m_sort->setSortCaseSensitivity(Qt::CaseInsensitive);
  m_table->setModel(m_sort);
  m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
  m_table->setSelectionMode(QAbstractItemView::ExtendedSelection);
  m_table->setAlternatingRowColors(true);
  m_table->setSortingEnabled(true);
  m_table->sortByColumn(Classname, Qt::AscendingOrder);
  m_table->verticalHeader()->hide();
  m_table->horizontalHeader()->setStretchLastSection(true);
  m_table->setColumnWidth(Classname, 150);
  m_table->setColumnWidth(Targetname, 125);
  m_table->setColumnWidth(Kind, 100);
  m_table->setColumnWidth(Id, 60);
  m_table->setColumnWidth(Position, 130);
  m_table->setColumnWidth(Model, 130);
  splitter->addWidget(m_table);
  auto* info = new QSplitter{Qt::Vertical};
  auto* previewPanel = new QWidget{};
  auto* previewLayout = new QVBoxLayout{previewPanel};
  previewLayout->setContentsMargins(0, 0, 0, 0);
  m_preview = new SourceModelPreview{appController, document, previewPanel};
  previewLayout->addWidget(m_preview, 1);
  m_preview->setToolTip(tr("Drag to orbit. Scroll to zoom."));
  auto* description = new QLabel{};
  description->setTextFormat(Qt::PlainText);
  description->setWordWrap(true);
  description->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
  connect(m_preview, &SourceModelPreview::modelStateChanged, this, [this, description] {
    description->setText(m_preview->description());
  });
  previewLayout->addWidget(description);
  info->addWidget(previewPanel);
  m_details = new QPlainTextEdit{};
  m_details->setAccessibleName(tr("Properties and outputs"));
  m_details->setReadOnly(true);
  info->addWidget(m_details);
  splitter->addWidget(info);
  splitter->setSizes({720, 300});
  layout->addWidget(splitter, 1);

  auto* actions = new QHBoxLayout{};
  m_hint = new QLabel{};
  m_hint->setWordWrap(true);
  actions->addWidget(m_hint, 1);
  auto* follow = new QCheckBox{tr("Follow with camera")};
  follow->setToolTip(tr("Frame each entity as you move through the list."));
  actions->addWidget(follow);
  m_goTo = new QPushButton{tr("Go to")};
  m_goTo->setObjectName("entityReportGoTo");
  m_goTo->setDefault(true);
  m_select = new QPushButton{tr("Select in map")};
  m_select->setObjectName("entityReportSelect");
  m_select->setToolTip(tr("Replace the map selection and open the Entity inspector."));
  auto* closeButton = new QPushButton{tr("Close")};
  actions->addWidget(m_goTo);
  actions->addWidget(m_select);
  actions->addWidget(closeButton);
  layout->addLayout(actions);

  connect(closeButton, &QPushButton::clicked, this, &QDialog::reject);
  connect(m_goTo, &QPushButton::clicked, this, &EntityReport::goToEntity);
  connect(m_table, &QTableView::doubleClicked, this, &EntityReport::goToEntity);
  connect(m_select, &QPushButton::clicked, this, &EntityReport::selectInMap);
  connect(
    m_table->selectionModel(),
    &QItemSelectionModel::currentRowChanged,
    this,
    [this, follow] {
      inspect();
      if (follow->isChecked())
      {
        goToEntity();
      }
    });
  connect(follow, &QCheckBox::toggled, this, [this](bool enabled) {
    if (enabled)
    {
      goToEntity();
    }
  });
  connect(
    m_table->selectionModel(),
    &QItemSelectionModel::selectionChanged,
    this,
    &EntityReport::updateSelectionAction);
  connect(m_search, &QLineEdit::textChanged, this, [this] { refresh(false); });
  connect(m_filter, &QComboBox::currentIndexChanged, this, [this](int index) {
    refresh(index == Selected);
  });
  m_refresh = new QTimer{this};
  m_refresh->setSingleShot(true);
  connect(m_refresh, &QTimer::timeout, this, [this] { refresh(true); });
  const auto changed = [this](auto&&...) { requestRefresh(); };
  m_connections += document.documentDidChangeNotifier.connect(changed);
  // A normal map click should not rebuild a large report or reset its preview.
  m_connections += document.selectionDidChangeNotifier.connect([this](const auto&) {
    if (m_filter->currentIndex() == Selected)
    {
      requestRefresh();
    }
  });
  m_connections += document.groupWasOpenedNotifier.connect(changed);
  m_connections += document.groupWasClosedNotifier.connect(changed);
  m_connections += document.nodeVisibilityDidChangeNotifier.connect(changed);
  m_connections += document.nodeLockingDidChangeNotifier.connect(changed);
  m_connections += document.editorContextDidChangeNotifier.connect(changed);
  m_connections += document.entityDefinitionsDidChangeNotifier.connect(changed);
  m_connections += window.toolBox().toolActivatedNotifier.connect(changed);
  m_connections += window.toolBox().toolDeactivatedNotifier.connect(changed);
  m_connections += document.documentWillChangeMapNotifier.connect([this] {
    m_refresh->stop();
    hide();
    m_preview->setModel({});
    m_table->selectionModel()->clear();
    m_select->setEnabled(false);
    m_goTo->setEnabled(false);
  });
}

void EntityReport::focusSearch()
{
  m_search->setFocus();
  m_search->selectAll();
}

void EntityReport::showEvent(QShowEvent* event)
{
  QDialog::showEvent(event);
  refresh(true);
}

void EntityReport::requestRefresh()
{
  if (isVisible())
  {
    m_goTo->setEnabled(false);
    m_select->setEnabled(false);
    m_refresh->start(0);
  }
}

void EntityReport::refresh(bool reload)
{
  auto& map = m_window.document().map();
  if (!isVisible() || !map.vmfScene())
  {
    return;
  }
  if (map.commandProcessor().isTransactionActive())
  {
    // Empty or cancelled drags don't necessarily emit a final change notification.
    m_select->setEnabled(false);
    m_goTo->setEnabled(false);
    m_refresh->start(50);
    return;
  }
  const auto previous = m_sort->mapToSource(m_table->currentIndex());
  const auto binding = previous.isValid() ? m_model->row(previous).binding : 0;
  auto* selection = m_table->selectionModel();
  auto selected = std::unordered_set<size_t>{};
  if (reload)
  {
    for (const auto& row : selection->selectedRows())
    {
      selected.insert(m_model->row(m_sort->mapToSource(row)).binding);
    }
  }
  {
    const auto blocker = QSignalBlocker{selection};
    m_model->update(
      map, reload || m_refresh->isActive(), m_filter->currentIndex(), m_search->text());
    m_refresh->stop();
    auto current = QModelIndex{};
    auto restored = QItemSelection{};
    for (int i = 0; i < m_model->rowCount(); ++i)
    {
      const auto index = m_model->index(i, 0);
      const auto& item = m_model->row(index);
      if (!current.isValid() && (binding ? item.binding == binding : item.selected))
      {
        current = m_sort->mapFromSource(index);
      }
      if (selected.contains(item.binding))
      {
        const auto row = m_sort->mapFromSource(index);
        restored.select(row, row.siblingAtColumn(ColumnCount - 1));
      }
    }
    if (!restored.isEmpty())
    {
      selection->select(restored, QItemSelectionModel::ClearAndSelect);
      selection->setCurrentIndex(
        current.isValid() ? current : QModelIndex{restored.first().topLeft()},
        QItemSelectionModel::NoUpdate);
    }
    else
    {
      m_table->setCurrentIndex(current.isValid() ? current : m_sort->index(0, 0));
    }
  }
  if (m_table->currentIndex().isValid())
  {
    m_table->scrollTo(m_table->currentIndex());
  }
  m_count->setText(tr("%1 of %2").arg(m_model->rowCount()).arg(m_model->total()));
  inspect();
}

void EntityReport::inspect()
{
  auto& map = m_window.document().map();
  const auto index = m_sort->mapToSource(m_table->currentIndex());
  auto* node = m_model->resolve(map, index);
  m_goTo->setEnabled(node && !m_refresh->isActive());
  updateSelectionAction();
  m_details->setPlainText(
    index.isValid() ? m_model->row(index).details : tr("No matching entities."));
  const auto spec = node && !node->hasChildren() ? previewModel(node->entity())
                                                 : mdl::ModelSpecification{};
  m_preview->setModel(spec);
  m_preview->parentWidget()->setVisible(!spec.path.empty());
}

void EntityReport::goToEntity()
{
  auto& map = m_window.document().map();
  if (m_goTo->isEnabled())
  {
    if (auto* node = m_model->resolve(map, m_sort->mapToSource(m_table->currentIndex())))
    {
      m_view.focusCameraOnNodes({node}, true);
    }
  }
}

std::vector<mdl::Node*> EntityReport::selectionNodes() const
{
  auto& map = m_window.document().map();
  if (
    m_refresh->isActive() || !map.editorContext().canChangeSelection()
    || m_window.toolBox().anyModalToolActive()
    || map.commandProcessor().isTransactionActive() || map.isReadOnlyVmfPreview())
  {
    return {};
  }
  auto nodes = std::vector<mdl::Node*>{};
  for (const auto& index : m_table->selectionModel()->selectedRows())
  {
    mdl::Node* entity = m_model->resolve(map, m_sort->mapToSource(index));
    if (!entity)
    {
      return {};
    }
    const auto required = entity->nodesRequiredForViewSelection();
    nodes.insert(nodes.end(), required.begin(), required.end());
  }
  if (!std::ranges::all_of(
        nodes, [&](const auto* node) { return map.editorContext().selectable(*node); }))
  {
    return {};
  }
  return nodes;
}

void EntityReport::updateSelectionAction()
{
  const auto selectable = !selectionNodes().empty();
  m_select->setEnabled(selectable);
  const auto index = m_sort->mapToSource(m_table->currentIndex());
  if (!index.isValid())
  {
    m_hint->setText(tr("Try a different search or filter."));
  }
  else if (m_model->row(index).path.indices.empty())
  {
    m_hint->setText(
      m_model->row(index).brush
        ? tr("No solid could be displayed for this brush entity. Properties only.")
        : tr("World properties have no individual location."));
  }
  else if (m_window.document().map().isReadOnlyVmfPreview())
  {
    m_hint->setText(tr("Read-only preview. Double-click to frame an entity."));
  }
  else
  {
    m_hint->setText(
      selectable
        ? tr("Double-click to frame without changing the map selection.")
        : tr("Select only visible, unlocked entities in the current edit context."));
  }
}

void EntityReport::selectInMap()
{
  const auto nodes = selectionNodes();
  if (nodes.empty())
  {
    return;
  }
  auto& map = m_window.document().map();
  auto transaction = mdl::Transaction{map, "Select Report Entities"};
  mdl::deselectAll(map);
  mdl::selectNodes(map, nodes);
  if (transaction.commit())
  {
    m_window.switchToInspectorPage(InspectorPage::Entity);
  }
}
} // namespace tb::ui

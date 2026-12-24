/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "ui/NativeVisgroupEditor.h"

#include <QComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTimer>
#include <QTreeView>
#include <QTreeWidget>
#include <QVBoxLayout>

#include "mdl/CommandProcessor.h"
#include "mdl/Map.h"
#include "mdl/MapFormat.h"
#include "mdl/WorldNode.h"
#include "ui/MapDocument.h"
#include "ui/NativeVisgroupMemberModel.h"

#include <algorithm>
#include <map>
#include <memory>
#include <set>

namespace tb::ui
{
namespace
{
QString rgbText(const mdl::NativeVisgroupRecord& record)
{
  if (!record.colorRefusalReason.empty())
  {
    return QObject::tr("preserved / unsupported");
  }
  if (!record.color)
  {
    return QObject::tr("not stored");
  }
  const auto& color = *record.color;
  return QString::number(color[0]) + " " + QString::number(color[1]) + " "
         + QString::number(color[2]);
}
std::string decimalKey(const std::string& id)
{
  const auto first = id.find_first_not_of('0');
  return first == std::string::npos ? "0" : id.substr(first);
}
} // namespace

NativeVisgroupEditor::NativeVisgroupEditor(MapDocument& document, QWidget* parent)
  : QWidget{parent}
  , m_document{document}
{
  m_refreshTimer = new QTimer{this};
  m_refreshTimer->setSingleShot(true);
  connect(m_refreshTimer, &QTimer::timeout, this, [this] { refresh(); });
  auto* outer = new QVBoxLayout{this};
  outer->setContentsMargins(0, 0, 0, 0);
  // Keep creation reachable even when the member table needs horizontal scrolling.
  auto* createRow = new QHBoxLayout{};
  m_newName = new QLineEdit{};
  m_newName->setObjectName("visgroupNewName");
  m_newName->setPlaceholderText(tr("New layer name"));
  m_newName->setAccessibleName(tr("New layer name"));
  m_create = new QPushButton{tr("Add layer")};
  m_create->setObjectName("visgroupCreate");
  m_create->setToolTip(tr("Create a VMF visgroup under the chosen parent"));
  createRow->addWidget(m_newName);
  createRow->addWidget(m_create);
  outer->addLayout(createRow);
  connect(m_newName, &QLineEdit::returnPressed, m_create, &QPushButton::click);
  connect(m_newName, &QLineEdit::textChanged, this, [this] { ++m_rowRevision; });

  auto* scroll = new QScrollArea{};
  scroll->setWidgetResizable(true);
  scroll->setMaximumHeight(400);
  auto* content = new QWidget{};
  scroll->setWidget(content);
  outer->addWidget(scroll);
  auto* layout = new QVBoxLayout{content};
  auto* title = new QLabel{tr(
    "VMF layers are Hammer visgroups. Use Assign selection to add objects. "
    "An object can belong to multiple layers.")};
  title->setWordWrap(true);
  layout->addWidget(title);
  m_tree = new QTreeWidget{};
  m_tree->setObjectName("visgroupTree");
  m_tree->setHeaderLabels({tr("Group"), tr("ID / edit restrictions"), tr("Color")});
  m_tree->setMinimumHeight(100);
  layout->addWidget(m_tree);
  auto* form = new QFormLayout{};
  form->setRowWrapPolicy(QFormLayout::WrapLongRows);
  m_name = new QLineEdit{};
  m_name->setObjectName("visgroupName");
  form->addRow(tr("Selected layer"), m_name);
  auto* rgb = new QWidget{};
  auto* channels = new QHBoxLayout{rgb};
  channels->setContentsMargins(0, 0, 0, 0);
  const auto names = std::array{"visgroupRed", "visgroupGreen", "visgroupBlue"};
  const auto labels = std::array{tr("R"), tr("G"), tr("B")};
  for (size_t i = 0; i < m_color.size(); ++i)
  {
    m_color[i] = new QSpinBox{};
    m_color[i]->setObjectName(names[i]);
    m_color[i]->setRange(0, 255);
    channels->addWidget(new QLabel{labels[i]});
    channels->addWidget(m_color[i]);
  }
  form->addRow(tr("RGB (explicit Set only)"), rgb);
  m_colorState = new QLabel{};
  m_colorState->setObjectName("visgroupColorState");
  m_colorState->setWordWrap(true);
  form->addRow(m_colorState);
  m_parent = new QComboBox{};
  m_parent->setObjectName("visgroupParent");
  m_parent->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
  m_parent->setMinimumContentsLength(20);
  form->addRow(tr("Parent (also for new layers)"), m_parent);
  layout->addLayout(form);
  const auto button = [&](const char* name, const QString& text) {
    auto* result = new QPushButton{text};
    result->setObjectName(name);
    layout->addWidget(result);
    return result;
  };
  m_apply = button("visgroupApply", tr("Apply name / reparent"));
  m_assignSelection = button("visgroupAssignSelection", tr("Assign selection"));
  m_unassignSelection = button("visgroupUnassignSelection", tr("Unassign selection"));
  for (auto* action : {m_assignSelection, m_unassignSelection})
  {
    action->setToolTip(tr("Applies to selected native objects and their descendants"));
  }
  m_setColor = button("visgroupSetColor", tr("Set RGB on this visgroup only"));
  m_delete = button("visgroupDelete", tr("Delete subtree and its supported references"));
  m_show = button("visgroupShow", tr("Show members"));
  m_hide = button("visgroupHide", tr("Hide members"));
  auto* explanation = new QLabel{tr(
    "Sets the aggregate manual visibility flag on this group’s supported member closure. "
    "It does not change hidden wrappers, automatic-hidden state, or ordinary session "
    "visibility. Not a saved Hammer checkbox. Overlapping operations: last explicit "
    "action wins per object; assigning/reparenting does not replay an old action.")};
  explanation->setWordWrap(true);
  layout->addWidget(explanation);
  m_summary = new QLabel{};
  m_summary->setObjectName("visgroupSummary");
  m_summary->setWordWrap(true);
  layout->addWidget(m_summary);
  m_memberFilter = new QLineEdit{};
  m_memberFilter->setObjectName("visgroupMemberFilter");
  m_memberFilter->setAccessibleName(tr("Filter native members"));
  m_memberFilter->setPlaceholderText(
    tr("Native ID, owner ID or direct visgroup reference…"));
  m_memberFilter->setClearButtonEnabled(true);
  m_memberFilter->setToolTip(tr(
    "Every term must match a native ID, owner ID or direct visgroup reference. "
    "Only the list is filtered; actions still use their full native closures."));
  auto* filterLabel = new QLabel{tr("Find native members")};
  filterLabel->setBuddy(m_memberFilter);
  layout->addWidget(filterLabel);
  layout->addWidget(m_memberFilter);
  m_memberCount = new QLabel{};
  m_memberCount->setObjectName("visgroupMemberCount");
  m_memberCount->setWordWrap(true);
  layout->addWidget(m_memberCount);
  m_members = new QTreeView{};
  m_members->setObjectName("visgroupMembers");
  m_members->setAccessibleName(tr("Native members"));
  m_members->setRootIsDecorated(false);
  m_members->setItemsExpandable(false);
  m_members->setUniformRowHeights(true);
  m_members->setVerticalScrollMode(QAbstractItemView::ScrollPerItem);
  m_members->setSelectionBehavior(QAbstractItemView::SelectRows);
  m_members->setSelectionMode(QAbstractItemView::ExtendedSelection);
  m_members->setEditTriggers(QAbstractItemView::NoEditTriggers);
  m_memberModel = new NativeVisgroupMemberModel{m_members};
  m_members->setModel(m_memberModel);
  m_members->setMinimumHeight(100);
  layout->addWidget(m_members);
  m_assignMembers = button("visgroupAssignMembers", tr("Assign highlighted members"));
  m_unassignMembers =
    button("visgroupUnassignMembers", tr("Unassign highlighted members"));
  m_assignMembers->setToolTip(tr("Includes highlighted hidden members"));
  m_status = new QLabel{};
  m_status->setObjectName("visgroupStatus");
  m_status->setWordWrap(true);
  outer->addWidget(m_status);
  connect(m_tree, &QTreeWidget::currentItemChanged, this, [this] { showRows(); });
  connect(m_memberFilter, &QLineEdit::textChanged, this, [this](const auto& text) {
    rebindMembers([&] { m_memberModel->setFilter(text.toStdString()); });
  });
  // Highlighted handles are explicit action inputs. A keyboard/mouse change after
  // press must not apply the previous handles on release; a fresh press is valid.
  connect(
    m_members->selectionModel(), &QItemSelectionModel::selectionChanged, this, [this] {
      ++m_rowRevision;
      updateMemberActions();
    });
  connect(
    m_members->selectionModel(), &QItemSelectionModel::currentChanged, this, [this] {
      ++m_rowRevision;
      updateMemberActions();
    });
  m_connections += m_document.documentWasLoadedNotifier.connect([this] {
    m_newName->clear();
    refresh();
  });
  m_connections +=
    m_document.documentDidChangeNotifier.connect([this] { requestRefresh(); });
  const auto refreshAfterTransaction = [this](const auto&, bool, bool) {
    // Session visibility is non-modifying and has no documentDidChange event.
    // Finish its pending inspection too, but coalesce with any final edit event.
    if (m_refreshPending && !m_document.map().commandProcessor().isTransactionActive())
    {
      requestRefresh();
    }
  };
  m_connections += m_document.transactionDoneNotifier.connect(refreshAfterTransaction);
  m_connections += m_document.transactionUndoneNotifier.connect(refreshAfterTransaction);
  m_connections += m_document.nodeVisibilityDidChangeNotifier.connect(
    [this](const auto&) { requestRefresh(); });
  refresh();
}

int NativeVisgroupEditor::recordIndex() const
{
  const auto* item = m_tree->currentItem();
  return item ? item->data(0, Qt::UserRole).toInt() : -1;
}

void NativeVisgroupEditor::showEvent(QShowEvent* event)
{
  QWidget::showEvent(event);
  if (m_refreshOnShow)
  {
    refresh();
  }
}

void NativeVisgroupEditor::deferRefresh(const QString& message)
{
  m_refreshPending = true;
  m_pendingAction = {};
  m_pendingButton = nullptr;
  for (auto* button :
       {m_create,
        m_apply,
        m_setColor,
        m_delete,
        m_show,
        m_hide,
        m_assignSelection,
        m_unassignSelection,
        m_assignMembers,
        m_unassignMembers})
  {
    button->setDown(false);
    button->setEnabled(false);
  }
  m_newName->setEnabled(false);
  m_name->setEnabled(false);
  m_parent->setEnabled(false);
  for (auto* channel : m_color)
  {
    channel->setEnabled(false);
  }
  m_status->setText(message);
}

void NativeVisgroupEditor::requestRefresh()
{
  // Before first show there need not be an event loop. Hidden ancestor handling
  // and format eligibility also belong to refresh(), not a queued stale snapshot.
  if (!isVisible())
  {
    refresh();
    return;
  }
  ++m_rowRevision;
  deferRefresh(tr("Native member inspection is updating; actions are unavailable"));
  // One owned zero-shot per event-loop turn, not a debounce that can starve under
  // continuous input. Notifications retain no tree/pointers or edit authority.
  // Replace the transaction poll on commit so it need not wait another 25ms.
  if (!m_refreshTimer->isActive() || m_refreshTimer->interval() != 0)
  {
    m_refreshTimer->start(0);
  }
}

void NativeVisgroupEditor::refresh(const bool selectCreated)
{
  // Long-running drag transactions publish each observable intermediate step.
  // Rebuilding/validating every native member there blocks every mouse move.
  // Freeze stale actions immediately; refresh once the outer transaction ends.
  // The timer also covers cancellation of an empty outer transaction, which has
  // no final modification notification. It never grants model admission.
  ++m_rowRevision;
  m_refreshTimer->stop();
  // A hidden ancestor inspector tab needs no member-tree rebuild on each nudge.
  // Invalidate all action identities now, and rebuild synchronously before showing.
  // This includes a window that is not shown yet: the Map inspector creates this
  // editor inside a collapsed panel, and a large map's first inspection costs a
  // significant part of opening the window.
  // An explicitly hidden widget must still re-evaluate Source-format eligibility.
  if (window() != this && !isVisible() && !isHidden())
  {
    m_refreshOnShow = true;
    deferRefresh(tr("Native member inspection updates when this inspector is shown"));
    return;
  }
  m_refreshOnShow = false;
  if (m_document.map().commandProcessor().isTransactionActive())
  {
    deferRefresh(tr("Native member inspection updates when the active edit ends"));
    m_refreshTimer->start(25);
    return;
  }
  const auto oldIndex = recordIndex();
  const auto oldId = oldIndex >= 0
                       ? std::optional{m_view->metadata.records[size_t(oldIndex)].id}
                       : std::nullopt;
  m_view = std::make_shared<const mdl::NativeVisgroupView>(
    mdl::nativeVisgroupView(m_document.map()));
  m_refreshPending = false;
  setVisible(m_document.map().worldNode().mapFormat() == mdl::MapFormat::SourceVMF);
  const QSignalBlocker treeBlock{m_tree};
  const auto& snapshot = m_view->metadata;
  m_tree->clear();
  auto items = std::vector<QTreeWidgetItem*>{};
  auto treeIndices = std::map<mdl::NativeVisgroupId, size_t>{};
  for (size_t i = 0; i < snapshot.records.size(); ++i)
  {
    const auto& record = snapshot.records[i];
    auto* item = new QTreeWidgetItem{QStringList{
      QString::fromUtf8(record.name),
      QString::fromStdString(
        record.nativeId
        + (record.refusalReason.empty() ? "" : " — " + record.refusalReason)),
      rgbText(record)}};
    item->setData(0, Qt::UserRole, int(i));
    items.push_back(item);
    treeIndices.emplace(record.id, i);
  }
  for (size_t i = 0; i < items.size(); ++i)
  {
    const auto& parent = snapshot.records[i].parent;
    const auto found = parent ? treeIndices.find(*parent) : treeIndices.end();
    if (found == treeIndices.end())
    {
      m_tree->addTopLevelItem(items[i]);
    }
    else
    {
      items[found->second]->addChild(items[i]);
    }
  }
  m_tree->expandAll();
  auto* current = items.empty() ? nullptr : items.front();
  if (selectCreated && !items.empty())
  {
    // Create appends one record to the request. Names need not be unique.
    current = items.back();
  }
  else if (oldId)
  {
    for (size_t i = 0; i < items.size(); ++i)
    {
      if (snapshot.records[i].id == *oldId)
      {
        current = items[i];
      }
    }
  }
  m_tree->setCurrentItem(current);
  rebindMembers([this] { m_memberModel->setView(m_view); });
  showRows();
  if (m_pendingAction)
  {
    m_status->setText(
      tr("Stale visgroup action: review current identities and try again"));
  }
}

void NativeVisgroupEditor::rebindMembers(const std::function<void()>& update)
{
  ++m_rowRevision;
  const auto vertical = m_members->verticalScrollBar()->value();
  const auto horizontal = m_members->horizontalScrollBar()->value();
  const auto topMember = vertical > 0
                           ? m_memberModel->memberId(m_memberModel->index(vertical, 0))
                           : std::nullopt;
  auto selectedMembers = std::vector<mdl::NativeVisgroupMemberId>{};
  const auto currentMember = m_memberModel->memberId(m_members->currentIndex());
  for (const auto& index : m_members->selectionModel()->selectedRows())
  {
    if (const auto id = m_memberModel->memberId(index))
    {
      selectedMembers.push_back(*id);
    }
  }
  const auto blocker = QSignalBlocker{m_members->selectionModel()};
  // Both snapshot refresh and list-only filtering restore only visible handles.
  // No backend work occurs for filtering and hidden candidates never resurrect.
  update();
  auto selection = QItemSelection{};
  for (const auto& id : selectedMembers)
  {
    const auto index = m_memberModel->indexForMember(id);
    if (index.isValid())
    {
      selection.select(index, index.siblingAtColumn(2));
    }
  }
  m_members->selectionModel()->select(selection, QItemSelectionModel::ClearAndSelect);
  m_members->selectionModel()->setCurrentIndex(
    currentMember ? m_memberModel->indexForMember(*currentMember) : QModelIndex{},
    QItemSelectionModel::NoUpdate);
  if (topMember || horizontal > 0)
  {
    // A model reset must not jump a scrolled inspector back to its first row.
    // Anchor to the old top handle when it survives; clamp if it was removed.
    m_members->doItemsLayout();
    const auto top =
      topMember ? m_memberModel->indexForMember(*topMember) : QModelIndex{};
    m_members->verticalScrollBar()->setValue(top.isValid() ? top.row() : vertical);
    m_members->horizontalScrollBar()->setValue(horizontal);
  }
  m_memberCount->setText(
    tr("Showing %1 of %2 active members. Highlight rows to assign or unassign.")
      .arg(m_memberModel->rowCount())
      .arg(m_memberModel->activeMemberCount()));
  updateMemberActions();
}

void NativeVisgroupEditor::updateMemberActions()
{
  const auto index = recordIndex();
  const auto enabled = !m_refreshPending && !m_refreshOnShow
                       && !m_document.map().commandProcessor().isTransactionActive()
                       && index >= 0 && size_t(index) < m_view->metadata.records.size()
                       && m_view->metadata.refusalReason.empty()
                       && m_view->metadata.records[size_t(index)].refusalReason.empty()
                       && m_members->selectionModel()->hasSelection();
  m_assignMembers->setEnabled(enabled);
  m_unassignMembers->setEnabled(enabled);
}

void NativeVisgroupEditor::showRows()
{
  ++m_rowRevision;
  if (m_refreshPending || m_document.map().commandProcessor().isTransactionActive())
  {
    deferRefresh(tr("Native member inspection is updating; actions are unavailable"));
    if (!m_refreshTimer->isActive() && !m_refreshOnShow)
    {
      m_refreshTimer->start(25);
    }
    return;
  }
  const auto& snapshot = m_view->metadata;
  const auto index = recordIndex();
  const bool valid = index >= 0 && size_t(index) < snapshot.records.size();
  const bool available = snapshot.refusalReason.empty();
  const bool editable =
    available && valid && snapshot.records[size_t(index)].refusalReason.empty();
  const QSignalBlocker nameBlock{m_name};
  const QSignalBlocker parentBlock{m_parent};
  m_name->setText(
    valid ? QString::fromUtf8(snapshot.records[size_t(index)].name) : QString{});
  m_name->setModified(false);
  m_parent->clear();
  m_parent->addItem(tr("Root"));
  int parentIndex = 0;
  for (size_t i = 0; i < snapshot.records.size(); ++i)
  {
    const auto& record = snapshot.records[i];
    m_parent->addItem(
      QString::fromUtf8(record.name) + " [" + QString::fromStdString(record.nativeId)
      + "]");
    if (valid && snapshot.records[size_t(index)].parent == record.id)
    {
      parentIndex = int(i) + 1;
    }
  }
  m_parent->setCurrentIndex(parentIndex);
  m_name->setEnabled(editable);
  const auto* selectedRecord = valid ? &snapshot.records[size_t(index)] : nullptr;
  const auto colorEditable = editable && selectedRecord->colorRefusalReason.empty();
  for (size_t i = 0; i < m_color.size(); ++i)
  {
    const QSignalBlocker colorBlock{m_color[i]};
    m_color[i]->setValue(
      selectedRecord && selectedRecord->color ? (*selectedRecord->color)[i] : 255);
    m_color[i]->setEnabled(colorEditable);
  }
  m_setColor->setEnabled(colorEditable);
  m_colorState->setText(
    !selectedRecord ? tr("No visgroup selected.")
    : !selectedRecord->colorRefusalReason.empty()
      ? QString::fromStdString(selectedRecord->colorRefusalReason)
    : selectedRecord->color
      ? tr("Stored RGB; only Set RGB authors these values.")
      : tr("RGB not stored. White is a draft only; Set RGB explicitly writes it."));
  m_parent->setEnabled(available);
  m_newName->setEnabled(available);
  m_create->setEnabled(available);
  for (auto* button :
       {m_apply,
        m_delete,
        m_show,
        m_hide,
        m_assignSelection,
        m_unassignSelection,
        m_assignMembers,
        m_unassignMembers})
  {
    button->setEnabled(editable);
  }
  updateMemberActions();
  m_status->setText(
    QString::fromStdString(
      !available ? snapshot.refusalReason
      : valid    ? snapshot.records[size_t(index)].refusalReason
                 : ""));

  auto treeChildren = std::map<mdl::NativeVisgroupId, std::vector<size_t>>{};
  for (size_t i = 0; i < snapshot.records.size(); ++i)
  {
    if (snapshot.records[i].parent)
    {
      treeChildren[*snapshot.records[i].parent].push_back(i);
    }
  }
  auto groupIds = std::set<std::string>{};
  auto pendingGroups = std::vector<size_t>{};
  if (valid)
  {
    pendingGroups.push_back(size_t(index));
  }
  for (size_t i = 0; i < pendingGroups.size(); ++i)
  {
    const auto& record = snapshot.records[pendingGroups[i]];
    if (!groupIds.insert(decimalKey(record.nativeId)).second)
    {
      continue;
    }
    const auto found = treeChildren.find(record.id);
    if (found != treeChildren.end())
    {
      pendingGroups.insert(
        pendingGroups.end(), found->second.begin(), found->second.end());
    }
  }
  // Derived display only; backend independently validates the full desired closure.
  auto memberChildren = std::map<mdl::NativeVisgroupMemberId, std::vector<size_t>>{};
  auto pendingMembers = std::vector<size_t>{};
  for (size_t i = 0; i < snapshot.members.size(); ++i)
  {
    const auto& member = snapshot.members[i];
    if (member.owner)
    {
      memberChildren[*member.owner].push_back(i);
    }
    if (std::ranges::any_of(member.memberships, [&](const auto& ref) {
          return groupIds.contains(decimalKey(ref));
        }))
    {
      pendingMembers.push_back(i);
    }
  }
  auto closure = std::vector<bool>(snapshot.members.size(), false);
  for (size_t i = 0; i < pendingMembers.size(); ++i)
  {
    const auto row = pendingMembers[i];
    if (closure[row])
    {
      continue;
    }
    closure[row] = true;
    const auto found = memberChildren.find(snapshot.members[row].id);
    if (found != memberChildren.end())
    {
      pendingMembers.insert(
        pendingMembers.end(), found->second.begin(), found->second.end());
    }
  }
  size_t shown = 0, hidden = 0, absent = 0, protectedCount = 0, stillHidden = 0,
         unknown = 0;
  for (size_t i = 0; i < snapshot.members.size(); ++i)
  {
    const auto& member = snapshot.members[i];
    if (!closure[i] || !member.active)
    {
      continue;
    }
    if (!member.manualShown)
    {
      ++absent;
    }
    else if (*member.manualShown)
    {
      ++shown;
    }
    else
    {
      ++hidden;
    }
    if (!member.editable)
    {
      ++protectedCount;
    }
    if (!m_view->members[i].effectiveNativeVisibility)
    {
      ++unknown;
    }
    else if (m_view->members[i].effectiveNativeVisibility->hidden())
    {
      ++stillHidden;
    }
  }
  m_summary->setText(
    tr(
      "Derived closure manual: %1 shown / %2 hidden / %3 not set; %4 protected; %5 "
      "effectively native hidden / %6 unknown. Session visibility is separate (not "
      "class/tag/view filters). Inspect member rows for own/inherited causes.")
      .arg(qulonglong(shown))
      .arg(qulonglong(hidden))
      .arg(qulonglong(absent))
      .arg(qulonglong(protectedCount))
      .arg(qulonglong(stillHidden))
      .arg(qulonglong(unknown)));

  // Aliasing ownership avoids copying all member metadata for every row switch.
  // Requests still take their own expected snapshot at the explicit press.
  const auto state =
    std::shared_ptr<const mdl::NativeVisgroupSnapshot>{m_view, &m_view->metadata};
  const auto bind = [&](QPushButton* button, auto build) {
    disconnect(button, nullptr, this, nullptr);
    connect(button, &QPushButton::pressed, this, [this, button, build, state] {
      if (
        m_refreshPending || !button->isEnabled()
        || m_document.map().commandProcessor().isTransactionActive())
      {
        m_pendingAction = {};
        m_pendingButton = nullptr;
        m_status->setText(tr("Stale visgroup action: wait for current inspection"));
        return;
      }
      const auto revision = m_rowRevision;
      // Qt can cancel the first button's click when a second button is pressed.
      // Reject both identities now; do not rely on that first click to invalidate
      // the second request later.
      if (m_pendingButton && m_pendingButton != button)
      {
        m_pendingAction = {};
        m_pendingButton = nullptr;
        m_status->setText(tr("Stale visgroup action: overlapping button presses"));
        return;
      }
      m_pendingButton = button;
      auto request = mdl::NativeVisgroupRequest{*state};
      if (!build(request))
      {
        m_pendingAction = {};
        return;
      }
      m_pendingAction = [this, request = std::move(request), revision] {
        if (
          m_refreshPending || revision != m_rowRevision
          || m_document.map().commandProcessor().isTransactionActive())
        {
          m_status->setText(
            tr("Stale visgroup action: review current identities and try again"));
          return;
        }
        dispatch(request);
      };
    });
    connect(button, &QPushButton::clicked, this, [this, button] {
      if (m_pendingButton != button)
      {
        m_pendingAction = {};
        m_pendingButton = nullptr;
        m_status->setText(tr("Stale visgroup action: button identity changed"));
        return;
      }
      m_pendingButton = nullptr;
      auto action = std::move(m_pendingAction);
      m_pendingAction = {};
      if (action)
      {
        action();
      }
    });
  };
  const auto parent = [this, state]() -> std::optional<mdl::NativeVisgroupTarget> {
    const auto i = m_parent->currentIndex() - 1;
    return i >= 0 && size_t(i) < state->records.size()
             ? std::optional<mdl::NativeVisgroupTarget>{state->records[size_t(i)].id}
             : std::nullopt;
  };
  bind(m_create, [this, parent](auto& request) {
    const auto name = m_newName->text().trimmed();
    request.records.push_back(
      {mdl::NativeVisgroupDraftKey{1},
       parent(),
       name.isEmpty() ? "New visgroup" : name.toStdString()});
    return true;
  });
  bind(m_apply, [this, index, valid, parent](auto& request) {
    if (!valid)
    {
      return false;
    }
    auto record = request.records[size_t(index)];
    const auto previousParent = record.parent;
    record.parent = parent();
    if (m_name->isModified())
    {
      record.name = m_name->text().toUtf8().toStdString();
    }
    if (record.parent != previousParent)
    {
      // Retained siblings keep their order; a moved record appends at its destination.
      request.records.erase(request.records.begin() + index);
      request.records.push_back(std::move(record));
    }
    else
    {
      request.records[size_t(index)] = std::move(record);
    }
    return true;
  });
  bind(m_setColor, [this, index, valid, state](auto& request) {
    if (!valid)
    {
      return false;
    }
    request.color = mdl::NativeVisgroupColorAction{
      state->records[size_t(index)].id,
      {m_color[0]->value(), m_color[1]->value(), m_color[2]->value()}};
    return true;
  });
  bind(m_delete, [index, valid, state, treeChildren](auto& request) {
    if (!valid)
    {
      return false;
    }
    auto deleted = std::set<mdl::NativeVisgroupId>{};
    auto pending = std::vector<size_t>{size_t(index)};
    for (size_t i = 0; i < pending.size(); ++i)
    {
      const auto id = state->records[pending[i]].id;
      if (!deleted.insert(id).second)
      {
        continue;
      }
      const auto found = treeChildren.find(id);
      if (found != treeChildren.end())
      {
        pending.insert(pending.end(), found->second.begin(), found->second.end());
      }
    }
    std::erase_if(request.records, [&](const auto& record) {
      const auto* id = std::get_if<mdl::NativeVisgroupId>(&record.key);
      return id && deleted.contains(*id);
    });
    return true;
  });
  for (const auto shownAction : {true, false})
  {
    bind(
      shownAction ? m_show : m_hide, [valid, index, state, shownAction](auto& request) {
        if (!valid)
        {
          return false;
        }
        request.manual = mdl::NativeVisgroupManualAction{
          {state->records[size_t(index)].id}, shownAction};
        return true;
      });
  }
  const auto membership = [this, index, valid, state](
                            auto& request, const bool assign, const bool selection) {
    if (!valid)
    {
      return false;
    }
    auto roots = selection ? mdl::nativeVisgroupSelection(m_document.map())
                           : std::vector<mdl::NativeVisgroupMemberId>{};
    if (!selection)
    {
      for (const auto& memberIndex : m_members->selectionModel()->selectedRows())
      {
        if (const auto id = m_memberModel->memberId(memberIndex))
        {
          roots.push_back(*id);
        }
      }
    }
    if (roots.empty())
    {
      m_status->setText(
        tr("Choose explicit member handles or a current native selection"));
      return false;
    }
    request.memberships.push_back(
      {std::move(roots), state->records[size_t(index)].id, assign});
    return true;
  };
  bind(m_assignSelection, [membership](auto& request) {
    return membership(request, true, true);
  });
  bind(m_unassignSelection, [membership](auto& request) {
    return membership(request, false, true);
  });
  bind(m_assignMembers, [membership](auto& request) {
    return membership(request, true, false);
  });
  bind(m_unassignMembers, [membership](auto& request) {
    return membership(request, false, false);
  });
}

void NativeVisgroupEditor::dispatch(const mdl::NativeVisgroupRequest& request)
{
  const auto result = mdl::applyNativeVisgroups(m_document.map(), request);
  if (result.status == mdl::NativeVisgroupApplyStatus::Refused)
  {
    m_status->setText(QString::fromStdString(result.reason));
  }
  else
  {
    const auto created = result.status == mdl::NativeVisgroupApplyStatus::Changed
                         && request.records.size() > request.expected.records.size();
    if (created)
    {
      m_newName->clear();
    }
    refresh(created);
  }
}
} // namespace tb::ui

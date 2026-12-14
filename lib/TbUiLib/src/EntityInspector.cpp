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

#include "ui/EntityInspector.h"

#include <QHBoxLayout>
#include <QComboBox>
#include <QCompleter>
#include <QStyledItemDelegate>
#include <QAbstractItemView>
#include <QScreen>
#include <QStyle>
#include <algorithm>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

#include "base/NotifierConnection.h"
#include "mdl/EntityDefinition.h"
#include "mdl/EntityNode.h"
#include "mdl/Map.h"
#include "mdl/MapFormat.h"
#include "mdl/Map_Entities.h"
#include "mdl/Node.h"
#include "mdl/PropertyDefinition.h"
#include "mdl/WorldNode.h"
#include "kd/string_compare.h"
#include "ui/EntityBrowser.h"
#include "ui/EntityDefinitionFileChooser.h"
#include "ui/EntityPropertyEditor.h"
#include "ui/MapDocument.h"
#include "ui/Splitter.h"
#include "ui/SwitchableTitledPanel.h"
#include "ui/WidgetState.h"

#include <array>
#include <functional>
#include <vector>

namespace tb::ui
{
namespace
{
class SourceOutputCombo : public QComboBox
{
public:
  explicit SourceOutputCombo(QWidget* parent)
    : QComboBox{parent}
  {
  }
  void showPopup() override
  {
    auto textWidth = 0;
    for (auto row = 0; row < count(); ++row)
    {
      textWidth = std::max(textWidth, fontMetrics().horizontalAdvance(itemText(row)));
    }
    const auto padding = style()->pixelMetric(QStyle::PM_ScrollBarExtent)
                         + 2 * style()->pixelMetric(QStyle::PM_DefaultFrameWidth) + 24;
    const auto available = screen()->availableGeometry();
    const auto width =
      std::min(available.width(), std::max(this->width(), textWidth + padding));
    view()->setTextElideMode(Qt::ElideNone);
    view()->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    view()->setMinimumWidth(
      width - 2 * style()->pixelMetric(QStyle::PM_DefaultFrameWidth));
    QComboBox::showPopup();
    auto* popup = view()->window();
    if (popup->windowType() != Qt::Popup)
    {
      return;
    }
    popup->resize(width, popup->height());
    popup->move(
      std::clamp(popup->x(), available.left(), available.right() - width + 1),
      popup->y());
  }
};

class SourceOutputDelegate : public QStyledItemDelegate
{
  std::function<QStringList(int, int)> m_options;

public:
  SourceOutputDelegate(std::function<QStringList(int, int)> options, QObject* parent)
    : QStyledItemDelegate{parent}
    , m_options{std::move(options)}
  {
  }
  QWidget* createEditor(
    QWidget* parent, const QStyleOptionViewItem&, const QModelIndex& index) const override
  {
    auto* combo = new SourceOutputCombo{parent};
    combo->setObjectName("sourceOutputChoices");
    combo->setEditable(index.column() != 6);
    combo->setInsertPolicy(QComboBox::NoInsert);
    auto options = m_options(index.row(), index.column());
    const auto current = index.data(Qt::EditRole).toString();
    if (!options.contains(current))
    {
      options.prepend(current);
    }
    combo->addItems(options);
    if (combo->completer())
    {
      combo->completer()->setCaseSensitivity(Qt::CaseInsensitive);
    }
    auto* self = const_cast<SourceOutputDelegate*>(this);
    connect(combo, &QComboBox::activated, combo, [self, combo] {
      emit self->commitData(combo);
      emit self->closeEditor(combo);
    });
    return combo;
  }
  void setEditorData(QWidget* editor, const QModelIndex& index) const override
  {
    auto* combo = qobject_cast<QComboBox*>(editor);
    const auto text = index.data(Qt::EditRole).toString();
    if (combo->isEditable())
    {
      combo->setEditText(text);
    }
    else
    {
      combo->setCurrentText(text);
    }
  }
  void setModelData(
    QWidget* editor, QAbstractItemModel* model, const QModelIndex& index) const override
  {
    const auto text = qobject_cast<QComboBox*>(editor)->currentText();
    if (text != index.data(Qt::EditRole).toString())
    {
      model->setData(index, text, Qt::EditRole);
    }
  }
};

class SourceOutputsEditor : public QWidget
{
  MapDocument& m_document;
  QTableWidget* m_table;
  QPushButton* m_add;
  QPushButton* m_remove;
  QLabel* m_status;
  NotifierConnection m_connection;
  bool m_refreshing = false;

  const mdl::Entity* selected() const
  {
    const auto entities = m_document.map().selection().allEntities();
    if (entities.size() != 1 || !dynamic_cast<mdl::EntityNode*>(entities.front()))
      return nullptr;
    return &entities.front()->entity();
  }

  std::vector<const mdl::Entity*> destinations(const std::string& target) const
  {
    if (target == "!self")
    {
      return selected() ? std::vector{selected()} : std::vector<const mdl::Entity*>{};
    }
    auto result = std::vector<const mdl::Entity*>{};
    auto pending = std::vector<const mdl::Node*>{&m_document.map().worldNode()};
    while (!pending.empty())
    {
      const auto* node = pending.back();
      pending.pop_back();
      if (const auto* entity = dynamic_cast<const mdl::EntityNode*>(node))
      {
        if (
          const auto* name = entity->entity().property("targetname");
          name && kdl::ci::str_is_equal(*name, target))
        {
          result.push_back(&entity->entity());
        }
      }
      for (const auto* child : node->children())
      {
        pending.push_back(child);
      }
    }
    return result;
  }

  QStringList choices(const int row, const int column) const
  {
    const auto* entity = selected();
    if (!entity)
    {
      return {};
    }
    auto result = QStringList{};
    if (column == 0 && entity->definition())
    {
      for (const auto& property : entity->definition()->propertyDefinitions)
      {
        if (std::holds_alternative<mdl::PropertyValueTypes::Output>(property.valueType))
        {
          result.push_back(QString::fromStdString(property.key));
        }
      }
    }
    else if (column == 1)
    {
      result = {"!self", "!activator", "!caller", "!player"};
      auto pending = std::vector<const mdl::Node*>{&m_document.map().worldNode()};
      while (!pending.empty())
      {
        const auto* node = pending.back();
        pending.pop_back();
        if (const auto* target = dynamic_cast<const mdl::EntityNode*>(node))
        {
          if (
            const auto* name = target->entity().property("targetname");
            name && !name->empty())
          {
            result.push_back(QString::fromStdString(*name));
          }
        }
        for (const auto* child : node->children())
        {
          pending.push_back(child);
        }
      }
    }
    else if (
      (column == 2 || column == 3) && row >= 0
      && size_t(row) < entity->sourceConnections().size())
    {
      const auto fields =
        mdl::parseSourceConnection(entity->sourceConnections()[size_t(row)].value);
      if (fields)
      {
        for (const auto* target : destinations(fields->target))
        {
          if (const auto* definition = target->definition())
          {
            for (const auto& property : definition->propertyDefinitions)
            {
              if (
                const auto* input =
                  std::get_if<mdl::PropertyValueTypes::Input>(&property.valueType))
              {
                if (column == 2)
                {
                  result.push_back(QString::fromStdString(property.key));
                }
                else if (property.key == fields->input)
                {
                  using Type = mdl::PropertyValueTypes::IOParameterType;
                  switch (input->parameterType)
                  {
                  case Type::Boolean:
                    result.append({"0", "1"});
                    break;
                  case Type::Integer:
                  case Type::Float:
                    result.append({"0", "1"});
                    break;
                  case Type::Vector:
                    result.append("0 0 0");
                    break;
                  case Type::Color255:
                    result.append("255 255 255");
                    break;
                  default:
                    break;
                  }
                }
              }
            }
          }
        }
      }
    }
    else if (column == 4)
    {
      result = {"0", "0.1", "0.5", "1"};
    }
    else if (column == 5)
    {
      result = {"-1", "1", "0"};
    }
    else if (column == 6)
    {
      result = {",", "ESC"};
    }
    result.removeDuplicates();
    result.sort(Qt::CaseInsensitive);
    return result;
  }

  QString explanation(const int column) const
  {
    static const auto descriptions = std::array{
      QT_TR_NOOP(
        "Event raised by this entity. Suggestions come from its FGD outputs; custom "
        "events are allowed."),
      QT_TR_NOOP(
        "Entity targetname to receive the output. !self means this entity; !activator "
        "and !caller are resolved at runtime."),
      QT_TR_NOOP(
        "Input to call on the target. Suggestions come from the named target's FGD, not "
        "the emitting entity."),
      QT_TR_NOOP(
        "Value passed to the target input. Leave empty when unused. Examples depend on "
        "the input type; custom values are allowed."),
      QT_TR_NOOP(
        "Delay in seconds before calling the input. Any finite nonnegative number is "
        "allowed."),
      QT_TR_NOOP(
        "Maximum number of times to fire: -1 is unlimited, 1 is once, 0 never fires."),
      QT_TR_NOOP(
        "Native storage separator. ESC permits commas in the parameter; changing it is "
        "an explicit conversion.")};
    return tr(descriptions.at(size_t(column)));
  }

  void refresh()
  {
    m_refreshing = true;
    const auto* entity = isHidden() ? nullptr : selected();
    m_table->setRowCount(0);
    m_add->setEnabled(entity != nullptr);
    m_remove->setEnabled(entity != nullptr);
    m_status->setText(entity ? QString{} : tr("Select one entity to edit outputs."));
    if (entity)
    {
      for (const auto& row : entity->sourceConnections())
      {
        const auto fields = mdl::parseSourceConnection(row.value);
        const auto index = m_table->rowCount();
        m_table->insertRow(index);
        const auto values = fields
          ? QStringList{QString::fromStdString(row.event), QString::fromStdString(fields->target),
              QString::fromStdString(fields->input), QString::fromStdString(fields->parameter),
              QString::fromStdString(fields->delay), QString::fromStdString(fields->maxFires),
              fields->delimiter == '' ? "ESC" : ","}
          : QStringList{QString::fromStdString(row.event), {}, {}, QString::fromStdString(row.value), {}, {}, {}};
        for (int column = 0; column < values.size(); ++column)
        {
          auto* item = new QTableWidgetItem{values[column]};
          item->setToolTip(
            explanation(column)
            + (!fields ? tr("\nMalformed native row: read-only.") : QString{}));
          if (!fields)
            item->setFlags(item->flags() & ~Qt::ItemIsEditable);
          m_table->setItem(index, column, item);
        }
      }
    }
    m_refreshing = false;
  }

  void apply(std::vector<mdl::SourceEntityConnection> rows)
  {
    if (!mdl::setSourceEntityConnections(m_document.map(), std::move(rows)))
    {
      refresh();
      m_status->setText(tr(
        "Output edit refused: check delimiter, fields, nonnegative finite delay and max "
        "fires >= -1."));
    }
  }

public:
  explicit SourceOutputsEditor(MapDocument& document, QWidget* parent)
    : QWidget{parent}
    , m_document{document}
  {
    auto* layout = new QVBoxLayout{this};
    layout->addWidget(new QLabel{tr("Source Outputs"), this});
    m_table = new QTableWidget{0, 7, this};
    m_table->setObjectName("sourceOutputs");
    m_table->setItemDelegate(new SourceOutputDelegate{
      [this](int row, int column) { return choices(row, column); }, m_table});
    m_table->setHorizontalHeaderLabels(
      {tr("Event"),
       tr("Target"),
       tr("Input"),
       tr("Parameter"),
       tr("Delay"),
       tr("Max fires"),
       tr("Delimiter")});
    m_table->horizontalHeader()->setMinimumSectionSize(38);
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_table->verticalHeader()->hide();
    for (auto column = 0; column < 7; ++column)
    {
      m_table->horizontalHeaderItem(column)->setToolTip(explanation(column));
    }
    layout->addWidget(m_table);
    auto* buttons = new QHBoxLayout{};
    m_add = new QPushButton{tr("Add output"), this};
    m_remove = new QPushButton{tr("Remove output"), this};
    buttons->addWidget(m_add);
    buttons->addWidget(m_remove);
    layout->addLayout(buttons);
    m_status = new QLabel{this};
    m_status->setWordWrap(true);
    layout->addWidget(m_status);
    connect(m_add, &QPushButton::clicked, this, [this] {
      if (const auto* entity = selected())
      {
        auto rows = entity->sourceConnections();
        rows.push_back({"OnUser1", "!self,Use,,0,-1", std::nullopt});
        apply(std::move(rows));
      }
    });
    connect(m_remove, &QPushButton::clicked, this, [this] {
      const auto index = m_table->currentRow();
      if (const auto* entity = selected(); entity && index >= 0)
      {
        auto rows = entity->sourceConnections();
        rows.erase(rows.begin() + index);
        apply(std::move(rows));
      }
    });
    connect(m_table, &QTableWidget::cellChanged, this, [this](int index, int column) {
      if (m_refreshing)
        return;
      if (const auto* entity = selected())
      {
        auto rows = entity->sourceConnections();
        if (index < 0 || size_t(index) >= rows.size())
        {
          refresh();
          return;
        }
        auto& row = rows.at(static_cast<size_t>(index));
        const auto field = static_cast<mdl::SourceConnectionField>(column);
        const auto original = mdl::sourceConnectionFieldText(row, field);
        // Display decoding must never become an implicit conversion of native bytes.
        if (!original || QString::fromStdString(*original).toStdString() != *original)
        {
          refresh();
          m_status->setText(tr(
            "Output edit refused: this field is not lossless UTF-8. Other fields "
            "can still be edited without changing its original bytes."));
          return;
        }
        const auto text = m_table->item(index, column)->text();
        if (QString::fromStdString(text.toStdString()) != text)
        {
          refresh();
          m_status->setText(
            tr("Output edit refused: entered text is not lossless UTF-8."));
          return;
        }
        const auto edited =
          mdl::editSourceConnectionField(row, field, text.toStdString());
        if (!edited)
        {
          refresh();
          m_status->setText(tr("Output edit refused: invalid field or delimiter."));
          return;
        }
        row = *edited;
        apply(std::move(rows));
      }
    });
    hide();
    m_connection += document.documentWasLoadedNotifier.connect([this] { refresh(); });
    m_connection += document.documentDidChangeNotifier.connect([this] { refresh(); });
    m_connection +=
      document.selectionDidChangeNotifier.connect([this](const auto&) { refresh(); });
    refresh();
  }

  void setShowSourceOutputs(const bool show)
  {
    setVisible(
      show && m_document.map().worldNode().mapFormat() == mdl::MapFormat::SourceVMF);
    refresh();
  }
};
} // namespace


EntityInspector::EntityInspector(
  AppController& appController, MapDocument& document, QWidget* parent)
  : TabBookPage{parent}
{
  createGui(appController, document);
}

EntityInspector::~EntityInspector()
{
  saveWidgetState(m_splitter);
}

void EntityInspector::createGui(AppController& appController, MapDocument& document)
{
  m_splitter = new Splitter{Qt::Vertical};
  m_splitter->setObjectName("EntityInspector_Splitter");

  m_splitter->addWidget(createEntityPropertyEditor(document, m_splitter));
  auto* outputs = new SourceOutputsEditor{document, m_splitter};
  m_splitter->addWidget(outputs);
  m_splitter->setCollapsible(1, false);
  connect(
    m_attributeEditor,
    &EntityPropertyEditor::showSourceOutputsChanged,
    outputs,
    &SourceOutputsEditor::setShowSourceOutputs);
  m_splitter->addWidget(createEntityBrowser(appController, document, m_splitter));

  // when the window resizes, keep the attribute editor size constant
  m_splitter->setStretchFactor(0, 0);
  m_splitter->setStretchFactor(1, 0);
  m_splitter->setStretchFactor(2, 1);

  auto* layout = new QVBoxLayout{};
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(0);
  layout->addWidget(m_splitter, 1);
  setLayout(layout);

  restoreWidgetState(m_splitter);
}

QWidget* EntityInspector::createEntityPropertyEditor(
  MapDocument& document, QWidget* parent)
{
  m_attributeEditor = new EntityPropertyEditor{document, parent};
  return m_attributeEditor;
}

QWidget* EntityInspector::createEntityBrowser(
  AppController& appController, MapDocument& document, QWidget* parent)
{
  auto* panel = new SwitchableTitledPanel{
    tr("Entity Browser"), {{tr("Browser"), tr("Settings")}}, parent};

  m_entityBrowser = new EntityBrowser{appController, document};

  auto* entityBrowserLayout = new QVBoxLayout{};
  entityBrowserLayout->setContentsMargins(0, 0, 0, 0);
  entityBrowserLayout->addWidget(m_entityBrowser, 1);
  panel->getPanel(0)->setLayout(entityBrowserLayout);

  auto* entityDefinitionFileEditor = new EntityDefinitionFileChooser{document};

  auto* entityDefinitionFileEditorLayout = new QVBoxLayout{};
  entityDefinitionFileEditorLayout->setContentsMargins(0, 0, 0, 0);
  entityDefinitionFileEditorLayout->addWidget(entityDefinitionFileEditor, 1);
  panel->getPanel(1)->setLayout(entityDefinitionFileEditorLayout);

  return panel;
}

} // namespace tb::ui

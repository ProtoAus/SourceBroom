/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "ui/SourceWorldEditor.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

#include "mdl/CommandProcessor.h"
#include "mdl/Map.h"
#include "mdl/Map_Nodes.h"
#include "mdl/NodeContents.h"
#include "mdl/WorldNode.h"
#include "ui/MapDocument.h"

#include <algorithm>
#include <array>
#include <utility>

namespace tb::ui
{
namespace
{
constexpr auto keys = std::array<std::string_view, 5>{
  "skyname", "chaptertitle", "startdark", "detailmaterial", "detailvbsp"};
} // namespace

bool setSourceWorldField(
  MapDocument& document, const std::string_view key, const std::string& value)
{
  auto& map = document.map();
  if (
    !map.vmfScene() || map.isReadOnlyVmfPreview()
    || !map.isCurrentDocumentStateObservable()
    || map.commandProcessor().isTransactionActive()
    || std::ranges::find(keys, key) == keys.end()
    || (key == "startdark" && !value.empty() && value != "0" && value != "1")
    || std::ranges::any_of(value, [](unsigned char c) { return c < 32 || c == 127; }))
  {
    return false;
  }
  auto& world = map.worldNode();
  auto entity = world.entity();
  const auto name = std::string{key};
  const auto* original = entity.property(name);
  if (value.empty())
  {
    if (!original)
    {
      return true;
    }
    entity.removeProperty(name);
  }
  else
  {
    if (original && *original == value)
    {
      return true;
    }
    entity.addOrUpdateProperty(name, value);
  }
  return mdl::updateNodeContents(
    map,
    "Set World " + name,
    {{&world, mdl::NodeContents{std::move(entity)}}},
    {},
    false);
}

SourceWorldEditor::SourceWorldEditor(MapDocument& document, QWidget* parent)
  : QWidget{parent}
{
  auto* layout = new QVBoxLayout{this};
  auto* browse = new QPushButton{tr("Browse skyboxes…")};
  browse->setObjectName("sourceBrowseSkyboxes");
  layout->addWidget(browse);
  auto* field = new QComboBox{};
  field->setObjectName("sourceWorldField");
  field->addItems(
    {tr("Skybox name"),
     tr("Chapter title"),
     tr("Start dark"),
     tr("Detail material"),
     tr("Detail sprite file")});
  layout->addWidget(field);
  auto* value = new QLineEdit{};
  value->setObjectName("sourceWorldValue");
  value->setClearButtonEnabled(true);
  layout->addWidget(value);
  auto* toggle = new QComboBox{};
  toggle->setObjectName("sourceWorldStartDark");
  toggle->addItems({tr("Not set"), tr("No"), tr("Yes")});
  layout->addWidget(toggle);
  auto* actions = new QHBoxLayout{};
  auto* apply = new QPushButton{tr("Apply")};
  apply->setObjectName("sourceWorldApply");
  auto* remove = new QPushButton{tr("Remove")};
  remove->setObjectName("sourceWorldRemove");
  actions->addWidget(apply);
  actions->addWidget(remove);
  layout->addLayout(actions);
  auto* status = new QLabel{};
  status->setTextFormat(Qt::PlainText);
  status->setWordWrap(true);
  layout->addWidget(status);

  const auto refresh = [=, &document] {
    const auto& map = document.map();
    const auto key = keys.at(size_t(field->currentIndex()));
    const auto name = QString::fromLatin1(key.data(), qsizetype(key.size()));
    const auto* current = map.worldNode().entity().property(std::string{key});
    const auto text = current ? QString::fromUtf8(*current) : QString{};
    const auto editable = map.vmfScene() && !map.isReadOnlyVmfPreview();
    const auto binary = key == "startdark";
    value->setVisible(!binary);
    value->setText(text);
    value->setPlaceholderText(tr("%1 (not set)").arg(name));
    value->setReadOnly(!editable);
    toggle->setVisible(binary);
    toggle->setCurrentIndex(!current ? 0 : text == "0" ? 1 : text == "1" ? 2 : -1);
    toggle->setEnabled(editable);
    const auto lossless = !current || text.toStdString() == *current;
    apply->setEnabled(editable && lossless);
    remove->setEnabled(editable && current);
    status->setText(
      !editable   ? tr("Read-only preview")
      : !lossless ? tr("This value cannot be represented as UTF-8.")
                  : tr("World property: %1").arg(name));
  };
  connect(field, &QComboBox::currentIndexChanged, this, refresh);
  connect(browse, &QPushButton::clicked, this, [this, &document] {
    browseSourceSkyboxes(document, this);
  });
  const auto commit = [=, &document](const bool erase) {
    const auto key = keys.at(size_t(field->currentIndex()));
    auto text = value->text();
    if (key == "startdark")
    {
      if (!erase && toggle->currentIndex() < 0)
      {
        status->setText(tr("Choose a start mode first."));
        return;
      }
      text = toggle->currentIndex() == 0 ? QString{}
                                         : QString::number(toggle->currentIndex() - 1);
    }
    if (!erase && text.isEmpty())
    {
      status->setText(tr("Enter a value or use Remove to clear this property."));
      return;
    }
    if (!setSourceWorldField(document, key, erase ? std::string{} : text.toStdString()))
    {
      status->setText(tr("World edit refused. Check the console for VMF details."));
    }
    else
    {
      refresh();
    }
  };
  connect(apply, &QPushButton::clicked, this, [commit] { commit(false); });
  connect(remove, &QPushButton::clicked, this, [commit] { commit(true); });
  connect(value, &QLineEdit::returnPressed, apply, &QPushButton::click);
  m_connections += document.documentWasLoadedNotifier.connect(refresh);
  m_connections += document.documentDidChangeNotifier.connect(refresh);
  refresh();
}
} // namespace tb::ui

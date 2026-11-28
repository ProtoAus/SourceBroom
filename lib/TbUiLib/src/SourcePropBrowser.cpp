/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "ui/SourcePropBrowser.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QHBoxLayout>
#include <QHideEvent>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QPushButton>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QSplitter>
#include <QStandardItemModel>
#include <QTimer>
#include <QVBoxLayout>

#include "mdl/CommandProcessor.h"
#include "mdl/EntityNode.h"
#include "mdl/GameFileSystem.h"
#include "mdl/Map.h"
#include "mdl/Map_SourceProps.h"
#include "mdl/WorldNode.h"
#include "ui/MapDocument.h"
#include "ui/SourceAssetPicker.h"
#include "ui/SourceModelPreview.h"
#include "ui/SourcePropCatalogueTask.h"
#include "ui/SourcePropFolderList.h"
#include "ui/SourcePropModelList.h"
#include "ui/WidgetState.h"

#include "kd/string_compare.h"

#include <algorithm>
#include <charconv>
#include <exception>
#include <limits>
#include <utility>
namespace tb::ui
{
namespace
{
int64_t bodyDigit(const mdl::SourcePropBodyPart& part, const int64_t body)
{
  return part.choices <= 1 || part.base == 0 ? 0 : (body / part.base) % part.choices;
}
std::optional<int> bodyWithChoice(
  const std::vector<mdl::SourcePropBodyPart>& parts,
  const size_t index,
  const int choice,
  const int body)
{
  const auto& part = parts[index];
  const auto candidate =
    int64_t{body} + (int64_t{choice} - bodyDigit(part, body)) * int64_t{part.base};
  if (candidate < 0 || candidate > std::numeric_limits<int>::max())
  {
    return std::nullopt;
  }
  // Noncanonical bases may alias other digits. Never silently carry into even an
  // undisplayed part; advanced packed-body editing remains explicit in that case.
  for (size_t i = 0; i < parts.size(); ++i)
  {
    if (
      bodyDigit(parts[i], candidate)
      != (i == index ? int64_t{choice} : bodyDigit(parts[i], body)))
    {
      return std::nullopt;
    }
  }
  return int(candidate);
}
} // namespace

SourcePropBrowser::SourcePropBrowser(
  AppController& appController,
  MapDocument& document,
  SourcePropPosition position,
  QWidget* owner,
  SourcePropGroundQuery groundQuery)
  : QDialog{owner}
  , m_document{document}
  , m_position{std::move(position)}
  , m_groundQuery{std::move(groundQuery)}
{
  setObjectName("SourcePropBrowser");
  setWindowTitle(tr("Source Prop Browser"));
  setModal(false);
  resize(1000, 700);
  setMinimumSize(700, 450);
  auto* layout = new QVBoxLayout{this};
  m_games = new SourceAssetPicker{document, false, this};
  layout->addWidget(m_games);
  auto* row = new QHBoxLayout{};
  m_folder = new QComboBox{this};
  m_folderModel = new SourcePropFolderList{m_folder};
  m_folder->setModel(m_folderModel);
  m_folder->setObjectName("sourcePropFolder");
  m_folder->setAccessibleName(tr("Model folder"));
  m_search = new QLineEdit{this};
  m_search->setObjectName("sourcePropSearch");
  m_search->setPlaceholderText(tr("Search models by path; all words must match"));
  m_search->setAccessibleName(tr("Search mounted Source models"));
  auto* reloadButton = new QPushButton{tr("Refresh list"), this};
  reloadButton->setObjectName("sourcePropRefresh");
  row->addWidget(m_folder);
  row->addWidget(m_search, 1);
  row->addWidget(reloadButton);
  layout->addLayout(row);
  auto* catalogueRow = new QHBoxLayout{};
  m_catalogueStatus = new QLabel{this};
  m_catalogueStatus->setObjectName("sourcePropCatalogueStatus");
  m_catalogueStatus->setWordWrap(true);
  m_cancelCatalogue = new QPushButton{tr("Cancel scan"), this};
  m_cancelCatalogue->setObjectName("sourcePropCatalogueCancel");
  m_cancelCatalogue->setAutoDefault(false);
  catalogueRow->addWidget(m_catalogueStatus, 1);
  catalogueRow->addWidget(m_cancelCatalogue);
  layout->addLayout(catalogueRow);
  m_catalogueTimer = new QTimer{this};
  connect(m_catalogueTimer, &QTimer::timeout, this, &SourcePropBrowser::pollCatalogue);
  connect(
    m_cancelCatalogue, &QPushButton::clicked, this, &SourcePropBrowser::cancelCatalogue);
  auto* splitter = new QSplitter{Qt::Horizontal, this};
  m_list = new QListView{splitter};
  m_list->setObjectName("sourcePropModels");
  m_list->setAccessibleName(tr("Mounted Source model paths"));
  m_list->setUniformItemSizes(true);
  m_list->setEditTriggers(QAbstractItemView::NoEditTriggers);
  m_listModel = new SourcePropModelList{m_list};
  m_list->setModel(m_listModel);
  auto* right = new QWidget{splitter};
  auto* rightLayout = new QVBoxLayout{right};
  m_preview = new SourceModelPreview{appController, document, right};
  rightLayout->addWidget(m_preview, 1);
  auto* previewTools = new QHBoxLayout{};
  m_skin = new QSpinBox{right};
  m_skin->setObjectName("sourcePropPreviewSkin");
  m_skin->setRange(0, 255);
  m_skin->setAccessibleName(tr("Staged skin family; apply explicitly"));
  m_body = new QSpinBox{right};
  m_body->setObjectName("sourcePropBody");
  m_body->setRange(0, std::numeric_limits<int>::max());
  m_body->setAccessibleName(tr("Staged packed body; apply explicitly"));
  auto* reset = new QPushButton{tr("Reset view"), right};
  previewTools->addWidget(new QLabel{tr("Skin family"), right});
  previewTools->addWidget(m_skin);
  previewTools->addWidget(new QLabel{tr("Packed body (advanced)"), right});
  previewTools->addWidget(m_body);
  previewTools->addStretch();
  previewTools->addWidget(reset);
  rightLayout->addLayout(previewTools);
  auto* bodyTools = new QHBoxLayout{};
  m_bodyPart = new QComboBox{right};
  m_bodyPart->setObjectName("sourcePropBodyPart");
  m_bodyPart->setAccessibleName(tr("Named body part; staged only"));
  m_bodyChoice = new QComboBox{right};
  m_bodyChoice->setObjectName("sourcePropBodyChoice");
  m_bodyChoice->setAccessibleName(tr("Named body choice; staged only"));
  for (auto* combo : {m_bodyPart, m_bodyChoice})
  {
    combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    combo->setMinimumContentsLength(12);
    combo->setMaxVisibleItems(12);
    combo->view()->setMinimumWidth(200);
  }
  bodyTools->addWidget(new QLabel{tr("Body part"), right});
  bodyTools->addWidget(m_bodyPart, 1);
  bodyTools->addWidget(new QLabel{tr("Choice"), right});
  bodyTools->addWidget(m_bodyChoice, 1);
  rightLayout->addLayout(bodyTools);
  m_readSelection = new QPushButton{tr("Read selected prop's model / appearance"), right};
  m_readSelection->setObjectName("sourcePropReadSelection");
  m_readSelection->setAutoDefault(false);
  rightLayout->addWidget(m_readSelection);
  m_info = new QLabel{right};
  m_info->setObjectName("sourcePropAppearanceInfo");
  m_info->setWordWrap(true);
  rightLayout->addWidget(m_info);
  splitter->setSizes({360, 620});
  layout->addWidget(splitter, 1);
  m_path = new QLineEdit{this};
  m_path->setObjectName("sourcePropPath");
  m_path->setReadOnly(true);
  m_path->setAccessibleName(tr("Selected Source model path"));
  layout->addWidget(m_path);
  auto* placement = new QHBoxLayout{};
  placement->addWidget(new QLabel{tr("New prop class"), this});
  m_class = new QComboBox{this};
  m_class->setObjectName("sourcePropClass");
  m_class->setAccessibleName(tr("Class for new prop, from current FGD"));
  placement->addWidget(m_class, 1);
  m_yaw = new QDoubleSpinBox{this};
  m_yaw->setObjectName("sourcePropPlacementYaw");
  m_yaw->setRange(-360.0, 360.0);
  m_yaw->setDecimals(2);
  m_yaw->setSuffix(tr(" deg"));
  m_yaw->setAccessibleName(tr("Yaw for new props only; world +Z degrees"));
  placement->addWidget(new QLabel{tr("New prop yaw"), this});
  placement->addWidget(m_yaw);
  m_modelBounds = new QCheckBox{tr("Use model preview bounds for placement"), this};
  m_modelBounds->setObjectName("sourcePropModelBounds");
  m_modelBounds->setToolTip(tr(
    "Optional yaw-rotated selected-body preview surface union, not engine "
    "collision or physics. Conservative bounds do not promise ground contact. "
    "Unavailable or invalid bounds refuse placement; no FGD fallback."));
  placement->addWidget(m_modelBounds);
  m_ground = new QCheckBox{tr("Ground support (last active 3D viewport position)"), this};
  m_ground->setObjectName("sourcePropGroundSupport");
  m_ground->setToolTip(tr(
    "New props only: center yaw-rotated bounds on the last active 3D viewport pick, "
    "bottom supported by a flat upward face or complete native Z-heightfield on an "
    "original or registered same-session Create horizontal base, or an unchanged "
    "mesh-free actual Draw face. Includes safe translation of loaded original, "
    "original/Create and Draw/Create terrain "
    "(powers 2–4, rectangular XY lattice only). "
    "The entire yaw-rotated XY bounding box must fit; no grid snap or overhang. "
    "Created-base rotation, scale and general shape edits are unsupported. "
    "Misses, walls, sloped bases and "
    "unsupported nearest surfaces refuse, never search behind an obstruction. "
    "FGD/rendered bounds only: no physics, collision or clearance guarantee."));
  layout->addLayout(placement);
  layout->addWidget(m_ground);
  m_status = new QLabel{this};
  m_status->setObjectName("sourcePropStatus");
  m_status->setWordWrap(true);
  layout->addWidget(m_status);
  auto* actions = new QHBoxLayout{};
  m_replace = new QPushButton{tr("Replace selected prop model"), this};
  m_replace->setObjectName("sourcePropReplace");
  m_replace->setToolTip(
    tr("Change only the selected entity's model path. Other properties stay unchanged."));
  m_place = new QPushButton{tr("Place new prop in viewport"), this};
  m_place->setObjectName("sourcePropPlace");
  m_appearance = new QPushButton{tr("Apply skin / body to selected prop"), this};
  m_appearance->setObjectName("sourcePropAppearance");
  auto* close = new QPushButton{tr("Close"), this};
  for (auto* button : {m_replace, m_place, m_appearance, close, reloadButton, reset})
  {
    button->setAutoDefault(false);
  }
  actions->addWidget(m_replace);
  actions->addWidget(m_place);
  actions->addWidget(m_appearance);
  actions->addStretch();
  actions->addWidget(close);
  layout->addLayout(actions);
  connect(close, &QPushButton::clicked, this, &QDialog::close);
  connect(reset, &QPushButton::clicked, m_preview, &SourceModelPreview::resetView);
  connect(m_search, &QLineEdit::textChanged, this, [this] { filter(); });
  connect(m_folder, &QComboBox::currentIndexChanged, this, [this] { filter(); });
  connect(reloadButton, &QPushButton::clicked, this, &SourcePropBrowser::reload);
  connect(m_class, &QComboBox::currentIndexChanged, this, &SourcePropBrowser::refresh);
  connect(m_yaw, &QDoubleSpinBox::valueChanged, this, [this](const double yaw) {
    ++m_generation;
    m_intent.reset();
    m_preview->setPlacementYaw(yaw);
    refresh();
  });
  connect(m_ground, &QCheckBox::toggled, this, &SourcePropBrowser::refresh);
  connect(m_modelBounds, &QCheckBox::toggled, this, &SourcePropBrowser::refresh);
  connect(
    m_list->selectionModel(),
    &QItemSelectionModel::currentChanged,
    this,
    [this](const auto& index) { selectModelPath(m_listModel->path(index)); });
  connect(
    m_readSelection, &QPushButton::clicked, this, &SourcePropBrowser::readSelection);
  connect(m_skin, &QSpinBox::valueChanged, this, [this] { selectModelPath(m_model); });
  connect(m_body, &QSpinBox::valueChanged, this, [this] { selectModelPath(m_model); });
  connect(m_bodyPart, &QComboBox::currentIndexChanged, this, [this] { refresh(); });
  connect(
    m_bodyChoice,
    &QComboBox::currentIndexChanged,
    this,
    &SourcePropBrowser::chooseBodyChoice);
  connect(m_preview, &SourceModelPreview::modelStateChanged, this, [this] {
    m_info->setText(m_preview->description());
    refresh();
  });
  for (auto* button : {m_replace, m_place, m_appearance})
  {
    const auto action = button == m_place        ? Action::Place
                        : button == m_appearance ? Action::Appearance
                                                 : Action::Replace;
    connect(button, &QPushButton::pressed, this, [this, button, action] {
      m_intent.reset();
      if (
        button->isEnabled()
        && (action != Action::Place || !m_ground->isChecked() || button->isDown()))
      {
        const auto transactionGeneration =
          action == Action::Place && m_ground->isChecked()
            ? std::optional<uint64_t>{m_document.map()
                                        .commandProcessor()
                                        .transactionGeneration()}
            : std::nullopt;
        m_intent = Intent{m_generation, action, transactionGeneration};
      }
    });
    connect(button, &QPushButton::clicked, this, [this, action] { act(action); });
  }
  m_connections += document.selectionDidChangeNotifier.connect([this](const auto&) {
    classes();
    refresh();
  });
  m_connections += document.documentDidChangeNotifier.connect([this] { refresh(); });
  m_connections += document.documentWasLoadedNotifier.connect([this] {
    hide();
    {
      const auto blocker = QSignalBlocker{m_search};
      m_search->clear();
    }
    reload();
  });
  connect(m_games, &SourceAssetPicker::contextWillChange, this, [this] {
    // A same-document remount resets the picker to its document row, but must not
    // discard the A5.61 staged body-part/skin draft captured by the FS barrier.
    const auto preserveDraft = m_fileSystemChanges > 0 && m_games->documentContext();
    invalidateCatalogue(true, preserveDraft);
    m_preview->setModelManager(nullptr);
  });
  connect(m_games, &SourceAssetPicker::contextChanged, this, [this] {
    m_preview->setModelManager(
      m_games->documentContext() ? nullptr : &m_games->modelManager());
    if (m_games->available())
    {
      if (m_fileSystemChanges > 0 && m_games->documentContext())
      {
        queueCatalogue();
      }
      else
      {
        reload();
      }
    }
  });
  m_connections += document.documentWillChangeMapNotifier.connect([this] {
    m_yaw->setValue(0.0);
    m_fileSystemChanges = 0;
    invalidateCatalogue(true);
  });
  m_connections += document.gameFileSystemWillChangeNotifier.connect(
    [this] { beforeFileSystemChange(); });
  m_connections +=
    document.gameFileSystemDidChangeNotifier.connect([this] { afterFileSystemChange(); });
  m_connections +=
    document.modsWillChangeNotifier.connect([this] { beforeFileSystemChange(); });
  m_connections +=
    document.modsDidChangeNotifier.connect([this] { afterFileSystemChange(); });
  m_connections += document.entityDefinitionsDidChangeNotifier.connect([this] {
    classes();
    refresh();
  });
  m_connections += document.transactionDoneNotifier.connect(
    [this](const auto&, bool, bool) { refresh(); });
  m_connections += document.transactionUndoneNotifier.connect(
    [this](const auto&, bool, bool) { refresh(); });
  reload();
  restoreWidgetGeometry(this);
}
SourcePropBrowser::~SourcePropBrowser()
{
  m_games->stop();
  m_catalogueTimer->stop();
  if (m_catalogueTask)
  {
    m_catalogueTask->cancelAndWait();
    m_catalogueTask.reset();
  }
  saveWidgetGeometry(this);
}
bool SourcePropBrowser::catalogueReady() const
{
  return m_catalogueReady;
}
bool SourcePropBrowser::catalogueBusy() const
{
  return m_catalogueTask || m_reloadQueued;
}
void SourcePropBrowser::focusSearch()
{
  m_search->setFocus(Qt::ShortcutFocusReason);
  m_search->selectAll();
}
void SourcePropBrowser::hideEvent(QHideEvent* event)
{
  m_selectionRequest.reset();
  ++m_generation;
  m_intent.reset();
  if (m_catalogueTask || m_reloadQueued)
  {
    cancelCatalogue();
  }
  QDialog::hideEvent(event);
}
void SourcePropBrowser::showEvent(QShowEvent* event)
{
  QDialog::showEvent(event);
  if (!m_catalogueReady && !m_reloadQueued)
  {
    reload();
  }
}
void SourcePropBrowser::syncBodyControls()
{
  if (!m_catalogueReady)
  {
    m_bodyPart->setEnabled(false);
    m_bodyChoice->setEnabled(false);
    return;
  }
  const auto options = mdl::sourcePropAppearanceOptions(m_games->modelManager(), m_model);
  const auto partBlocker = QSignalBlocker{m_bodyPart};
  const auto choiceBlocker = QSignalBlocker{m_bodyChoice};
  if (!options.is_success())
  {
    m_partsModel.clear();
    m_bodyPart->clear();
    m_bodyChoice->clear();
    m_bodyPart->setEnabled(false);
    m_bodyChoice->setEnabled(false);
    return;
  }
  const auto& parts = options.value().bodyParts;
  const auto label = [this](const std::string& name, const int index, const bool part) {
    const auto ordinal = part ? tr("Part %1").arg(index + 1) : tr("Choice %1").arg(index);
    return name.empty() ? ordinal
                        : ordinal + ": " + QString::fromStdString(name).left(100);
  };
  // Only one choice list is materialized. All parts remain reachable; names and
  // visible popup rows are bounded independently of packed-body semantics.
  if (m_partsModel != m_model || m_bodyPart->count() != int(parts.size()))
  {
    m_bodyPart->clear();
    for (size_t i = 0; i < parts.size(); ++i)
    {
      m_bodyPart->addItem(label(parts[i].name, int(i), true));
    }
    m_partsModel = m_model;
  }
  if (m_restorePart)
  {
    m_bodyPart->setCurrentIndex(
      m_bodyPart->count() > 0 ? std::clamp(*m_restorePart, 0, m_bodyPart->count() - 1)
                              : -1);
    m_restorePart.reset();
  }
  // The same mounted path/count can acquire fresh metadata without a browser
  // reload. Update labels in place so a ready-to-ready remount keeps the chosen part.
  for (size_t i = 0; i < parts.size(); ++i)
  {
    const auto text = label(parts[i].name, int(i), true);
    if (m_bodyPart->itemText(int(i)) != text)
    {
      m_bodyPart->setItemText(int(i), text);
    }
  }
  m_bodyPart->setEnabled(!parts.empty());
  m_bodyChoice->clear();
  const auto index = m_bodyPart->currentIndex();
  if (index < 0 || size_t(index) >= parts.size())
  {
    return;
  }
  const auto& part = parts[size_t(index)];
  const auto body = m_body->value();
  const auto current = bodyDigit(part, body);
  for (size_t choice = 0; choice < part.choices; ++choice)
  {
    const auto name =
      choice < part.choiceNames.size() ? part.choiceNames[choice] : std::string{};
    m_bodyChoice->addItem(label(name, int(choice), false));
    const auto representable =
      bodyWithChoice(parts, size_t(index), int(choice), body).has_value();
    if (!representable)
    {
      auto* items = qobject_cast<QStandardItemModel*>(m_bodyChoice->model());
      if (items)
      {
        items->item(int(choice))->setEnabled(false);
      }
      m_bodyChoice->setItemData(
        int(choice),
        tr("Not representable without changing another part or overflowing packed body"),
        Qt::ToolTipRole);
    }
  }
  m_bodyChoice->setCurrentIndex(int(current));
  m_bodyChoice->setEnabled(part.choices > 1 && part.base > 0);
}
void SourcePropBrowser::chooseBodyChoice(const int choice)
{
  ++m_generation;
  m_intent.reset();
  const auto options = mdl::sourcePropAppearanceOptions(m_games->modelManager(), m_model);
  const auto index = m_bodyPart->currentIndex();
  if (
    !options.is_success() || index < 0 || choice < 0
    || size_t(index) >= options.value().bodyParts.size())
  {
    refresh();
    return;
  }
  const auto& parts = options.value().bodyParts;
  const auto& part = parts[size_t(index)];
  if (part.choices <= 1 || part.base == 0 || size_t(choice) >= part.choices)
  {
    refresh();
    return;
  }
  const auto candidate = bodyWithChoice(parts, size_t(index), choice, m_body->value());
  if (!candidate)
  {
    refresh();
    m_status->setText(tr(
      "Choice cannot preserve every other body part within the packed-body range. Use "
      "the advanced control explicitly."));
    return;
  }
  m_body->setValue(*candidate);
}
void SourcePropBrowser::invalidateCatalogue(const bool wait, const bool preserveDraft)
{
  if (preserveDraft && m_catalogueReady && !m_model.empty())
  {
    m_catalogueDraft = CatalogueDraft{
      m_model,
      m_skin->value(),
      m_body->value(),
      m_restorePart.value_or(m_bodyPart->currentIndex()),
      m_document.mapGeneration()};
  }
  else if (!preserveDraft)
  {
    m_catalogueDraft.reset();
  }
  ++m_catalogueEpoch;
  m_catalogueReady = false;
  m_reloadQueued = false;
  m_restorePart.reset();
  m_catalogueTimer->stop();
  if (m_catalogueTask)
  {
    m_catalogueTask->requestStop();
    if (wait)
    {
      // A synchronous lifetime barrier, not a GUI event-pumping wait. In particular
      // no filesystem replacement or deferred logger release may overtake it.
      m_catalogueTask->cancelAndWait();
      m_catalogueTask.reset();
    }
    else
    {
      m_catalogueTimer->start(15);
    }
  }
  m_model.clear();
  if (!preserveDraft)
  {
    m_partsModel.clear();
    for (auto* control : {m_skin, m_body})
    {
      const auto blocker = QSignalBlocker{control};
      control->setValue(0);
    }
    const auto partBlocker = QSignalBlocker{m_bodyPart};
    const auto choiceBlocker = QSignalBlocker{m_bodyChoice};
    m_bodyPart->clear();
    m_bodyChoice->clear();
  }
  {
    const auto blocker = QSignalBlocker{m_list->selectionModel()};
    m_listModel->setPreparedPaths({});
  }
  {
    const auto blocker = QSignalBlocker{m_folder};
    m_folderModel->clear();
  }
  m_list->setEnabled(false);
  m_folder->setEnabled(false);
  m_cancelCatalogue->setEnabled(bool(m_catalogueTask));
  m_preview->setModel({});
  m_path->clear();
  refresh();
}
void SourcePropBrowser::beforeFileSystemChange()
{
  ++m_fileSystemChanges;
  invalidateCatalogue(true, true);
  m_catalogueStatus->setText(tr("Game content is changing; model actions are disabled."));
}
void SourcePropBrowser::afterFileSystemChange()
{
  if (m_fileSystemChanges > 0)
  {
    --m_fileSystemChanges;
  }
  if (m_fileSystemChanges == 0)
  {
    queueCatalogue();
  }
}
void SourcePropBrowser::cancelCatalogue()
{
  invalidateCatalogue(false);
  m_cancelCatalogue->setEnabled(false);
  m_catalogueStatus->setText(tr(
    "Model scan cancelled. No partial catalogue is used; Refresh list or reopen to "
    "retry."));
}
void SourcePropBrowser::reload()
{
  invalidateCatalogue(false);
  queueCatalogue();
}
void SourcePropBrowser::queueCatalogue()
{
  m_reloadQueued = true;
  m_cancelCatalogue->setEnabled(true);
  m_catalogueStatus->setText(tr("Scanning mounted Source models in the background…"));
  if (m_fileSystemChanges == 0)
  {
    m_catalogueTimer->start(m_catalogueTask ? 15 : 0);
  }
}
void SourcePropBrowser::pollCatalogue()
{
  if (m_catalogueTask)
  {
    if (!m_catalogueTask->finished())
    {
      return;
    }
    auto result = m_catalogueTask->takeResult();
    m_catalogueTask.reset();
    const auto current = m_taskEpoch == m_catalogueEpoch
                         && m_catalogueMapGeneration == m_document.mapGeneration()
                         && !m_reloadQueued && m_fileSystemChanges == 0;
    if (current && result)
    {
      m_catalogueTimer->stop();
      m_cancelCatalogue->setEnabled(false);
      if (!result->is_success())
      {
        m_catalogueDraft.reset();
        m_catalogueStatus->setText(
          tr("Model catalogue could not be read: %1")
            .arg(QString::fromStdString(std::get<Error>(result->error()).msg)));
        refresh();
        return;
      }
      auto catalogue = std::move(*result).value();
      const auto modelCount = qulonglong(catalogue.entries.size());
      {
        const auto blocker = QSignalBlocker{m_folder};
        m_folderModel->setFolders(
          std::move(catalogue.folders), tr("All model folders (%1)").arg(modelCount));
        m_folder->setCurrentIndex(0);
      }
      {
        const auto blocker = QSignalBlocker{m_list->selectionModel()};
        m_listModel->setPreparedPaths(std::move(catalogue.entries));
      }
      m_catalogueReady = true;
      m_list->setEnabled(true);
      m_folder->setEnabled(true);
      classes();
      filter();
      const auto draft = std::exchange(m_catalogueDraft, std::nullopt);
      if (
        draft && draft->mapGeneration == m_document.mapGeneration()
        && m_listModel->indexForPath(draft->model).isValid())
      {
        for (const auto& [control, value] :
             {std::pair{m_skin, draft->skin}, std::pair{m_body, draft->body}})
        {
          const auto blocker = QSignalBlocker{control};
          control->setValue(value);
        }
        selectModelPath(draft->model);
        m_restorePart = draft->part;
      }
      refresh();
      m_catalogueStatus->setText(
        tr("Model catalogue ready (%1 models).").arg(modelCount));
      m_status->setText(
        m_games->documentContext() ? QString{}
                                   : tr("PREVIEW ONLY. Select map content to edit."));
      resolveSelectionRequest();
      return;
    }
  }
  if (!m_reloadQueued || m_fileSystemChanges != 0 || !m_games->available())
  {
    m_catalogueTimer->stop();
    return;
  }
  m_reloadQueued = false;
  if (m_document.map().worldNode().mapFormat() != mdl::MapFormat::SourceVMF)
  {
    m_catalogueTimer->stop();
    m_cancelCatalogue->setEnabled(false);
    m_catalogueStatus->setText(tr("Model browsing requires a native Source document."));
    return;
  }
  m_taskEpoch = m_catalogueEpoch;
  m_catalogueMapGeneration = m_document.mapGeneration();
  const auto* fileSystem = &m_games->fileSystem();
  try
  {
    // Only a borrowed filesystem, never Map/MapDocument/widgets. The synchronous
    // WillChange barriers join this worker before its filesystem/logger can change.
    m_catalogueTask = std::make_unique<SourcePropCatalogueTask>(
      [fileSystem](const std::stop_token token) {
        return mdl::sourceModelPaths(*fileSystem, token);
      });
    m_catalogueTimer->start(15);
  }
  catch (const std::exception& e)
  {
    m_catalogueTimer->stop();
    m_cancelCatalogue->setEnabled(false);
    m_catalogueStatus->setText(
      tr("Could not start model scan: %1").arg(QString::fromUtf8(e.what())));
  }
}
void SourcePropBrowser::filter()
{
  auto current = QModelIndex{};
  {
    const auto blocker = QSignalBlocker{m_list->selectionModel()};
    m_listModel->setFilter(
      m_folder->currentData().toString().toStdString(), m_search->text().toStdString());
    current = m_listModel->indexForPath(m_model);
    m_list->setCurrentIndex(current);
  }
  // Filtering must not reset a surviving preview's orbit or allow an invisible
  // candidate to apply. Invalidate pressed action intent even if it stays visible.
  if (!current.isValid())
  {
    selectModelPath({});
  }
  else
  {
    refresh();
  }
}
void SourcePropBrowser::classes()
{
  auto choice = m_class->currentData().toString().toStdString();
  if (const auto* prop = mdl::selectedSourceProp(m_document.map()))
  {
    choice = prop->entity().classname();
  }
  const auto names = mdl::sourcePropClasses(m_document.map());
  const auto blocker = QSignalBlocker{m_class};
  m_class->clear();
  m_class->addItem(tr("Choose a prop class from the current FGD…"), QString{});
  for (const auto& name : names)
  {
    m_class->addItem(QString::fromStdString(name), QString::fromStdString(name));
  }
  const auto index = m_class->findData(QString::fromStdString(choice));
  m_class->setCurrentIndex(index > 0 ? index : names.size() == 1 ? 1 : 0);
}
void SourcePropBrowser::selectModelPath(const std::filesystem::path& path)
{
  if (!m_catalogueReady && !path.empty())
  {
    return;
  }
  if (path != m_model)
  {
    m_restorePart.reset();
  }
  const auto index = m_listModel->indexForPath(path); // path can alias m_model.
  m_model = m_listModel->path(index);
  {
    const auto blocker = QSignalBlocker{m_list->selectionModel()};
    m_list->setCurrentIndex(index);
    if (!index.isValid())
    {
      m_list->selectionModel()->clear();
    }
  }
  m_path->setText(QString::fromStdString(m_model.generic_string()));
  m_preview->setModel({m_model, size_t(m_skin->value()), 0, uint32_t(m_body->value())});
  m_info->setText(m_preview->description());
  refresh();
}
void SourcePropBrowser::refresh()
{
  ++m_generation;
  m_intent.reset();
  for (auto* button : {m_replace, m_place, m_appearance})
  {
    button->setDown(false);
  }
  syncBodyControls();
  m_skin->setEnabled(m_catalogueReady);
  m_body->setEnabled(m_catalogueReady);
  m_modelBounds->setEnabled(m_catalogueReady && m_games->documentContext());
  m_class->setEnabled(m_games->documentContext());
  if (!m_catalogueReady)
  {
    for (auto* button : {m_replace, m_place, m_appearance, m_readSelection})
    {
      button->setEnabled(false);
    }
    m_info->setText(m_preview->description());
    return;
  }
  const auto& map = m_document.map();
  const auto ready = m_games->documentContext() && m_catalogueReady
                     && m_catalogueMapGeneration == m_document.mapGeneration()
                     && map.worldNode().mapFormat() == mdl::MapFormat::SourceVMF
                     && !map.isReadOnlyVmfPreview()
                     && map.isCurrentDocumentStateObservable()
                     && !map.commandProcessor().isTransactionActive() && !m_model.empty()
                     && m_preview->ready();
  const auto* prop = mdl::selectedSourceProp(map);
  m_replace->setEnabled(ready && prop);
  m_readSelection->setEnabled(
    m_games->documentContext() && m_catalogueReady && prop != nullptr);
  const auto options = mdl::sourcePropAppearanceOptions(m_games->modelManager(), m_model);
  const auto appearanceReady =
    ready && options.is_success() && size_t(m_skin->value()) < options.value().skins;
  if (!m_games->documentContext())
  {
    m_place->setEnabled(false);
    m_appearance->setEnabled(false);
    m_info->setText(m_preview->description());
    return;
  }
  const auto placementBounds = mdl::sourcePropPlacementBounds(
    map,
    m_class->currentData().toString().toStdString(),
    m_model,
    m_modelBounds->isChecked(),
    uint32_t(m_body->value()),
    m_yaw->value());
  m_place->setEnabled(
    appearanceReady && (m_ground->isChecked() ? bool(m_groundQuery) : bool(m_position))
    && placementBounds.is_success());
  m_appearance->setEnabled(
    appearanceReady && prop
    && kdl::ci::str_is_equal(
      std::filesystem::path{*prop->entity().property("model")}.generic_string(),
      m_model.generic_string()));
  auto info = m_preview->description();
  if (options.is_success())
  {
    info += tr(" · %1 skins · %2 body parts")
              .arg(options.value().skins)
              .arg(options.value().bodyParts.size());
  }
  m_info->setText(info);
}
void SourcePropBrowser::requestReadSelection()
{
  if (!m_games->documentContext())
  {
    m_games->reset();
  }
  const auto* node = mdl::selectedSourceProp(m_document.map());
  if (!node)
  {
    m_selectionRequest.reset();
    return;
  }
  m_selectionRequest = SelectionRequest{
    node,
    m_document.mapGeneration(),
    m_document.map().commandProcessor().transactionGeneration()};
  if (m_catalogueReady)
  {
    resolveSelectionRequest();
  }
}
void SourcePropBrowser::resolveSelectionRequest()
{
  const auto request = std::exchange(m_selectionRequest, std::nullopt);
  if (
    request && m_games->documentContext()
    && request->mapGeneration == m_document.mapGeneration()
    && request->transactionGeneration
         == m_document.map().commandProcessor().transactionGeneration()
    && request->node == mdl::selectedSourceProp(m_document.map()))
  {
    readSelection();
  }
}
void SourcePropBrowser::readSelection()
{
  if (!m_games->documentContext() || !m_catalogueReady)
  {
    return;
  }
  m_restorePart.reset();
  const auto* prop = mdl::selectedSourceProp(m_document.map());
  if (!prop)
  {
    return;
  }
  auto valid = true;
  for (const auto& [key, control] :
       {std::pair{"skin", m_skin}, std::pair{"body", m_body}})
  {
    auto value = int{0};
    if (const auto* token = prop->entity().property(key))
    {
      const auto parsed =
        std::from_chars(token->data(), token->data() + token->size(), value);
      if (
        parsed.ec != std::errc{} || parsed.ptr != token->data() + token->size()
        || value < control->minimum() || value > control->maximum())
      {
        value = 0;
        valid = false;
      }
    }
    const auto blocker = QSignalBlocker{control};
    control->setValue(value);
  }
  selectModelPath(*prop->entity().property("model"));
  m_status->setText(
    valid ? QString{}
          : tr(
              "Unsupported raw appearance preserved in the map; zero is "
              "staged only. Apply explicitly to replace it."));
}
void SourcePropBrowser::act(const Action action)
{
  const auto intent = std::exchange(m_intent, std::nullopt);
  if (
    !intent || intent->generation != m_generation || intent->action != action
    || (intent->groundTransactionGeneration
        && *intent->groundTransactionGeneration
             != m_document.map().commandProcessor().transactionGeneration()))
  {
    m_status->setText(tr("Selection or tool state changed. Click the action again."));
    return;
  }
  auto& map = m_document.map();
  if (
    !m_games->documentContext() || !m_catalogueReady
    || m_catalogueMapGeneration != m_document.mapGeneration() || !m_preview->ready()
    || map.worldNode().mapFormat() != mdl::MapFormat::SourceVMF
    || map.isReadOnlyVmfPreview() || !map.isCurrentDocumentStateObservable()
    || map.commandProcessor().isTransactionActive())
  {
    refresh();
    return;
  }
  auto changed = false;
  const auto appearance =
    mdl::SourcePropAppearance{uint32_t(m_skin->value()), uint32_t(m_body->value())};
  if (action == Action::Place)
  {
    const auto classname = m_class->currentData().toString().toStdString();
    const auto model = m_model;
    const auto useModelBounds = m_modelBounds->isChecked();
    const auto yaw = m_yaw->value();
    const auto ground = m_ground->isChecked();
    const auto bounds =
      ground ? mdl::sourcePropGroundPlacementBounds(
                 map, classname, model, useModelBounds, appearance.body, yaw)
             : mdl::sourcePropPlacementBounds(
                 map, classname, model, useModelBounds, appearance.body, yaw);
    const auto mapGeneration = m_document.mapGeneration();
    if (bounds.is_success() && (ground ? bool(m_groundQuery) : bool(m_position)))
    {
      const auto support = ground ? m_groundQuery(bounds.value())
                                  : std::optional<SourcePropGroundPlacement>{};
      const auto position =
        ground ? (support ? std::optional{support->position} : std::nullopt)
               : m_position(bounds.value());
      // Callbacks may reenter. Reject document/choice changes before querying again.
      if (
        position && intent->generation == m_generation
        && mapGeneration == m_document.mapGeneration() && ground == m_ground->isChecked()
        && m_games->documentContext() && m_catalogueReady
        && m_catalogueMapGeneration == mapGeneration && m_preview->ready()
        && (!intent->groundTransactionGeneration
            || *intent->groundTransactionGeneration
                 == m_document.map().commandProcessor().transactionGeneration()))
      {
        auto& currentMap = m_document.map();
        const auto currentBounds =
          ground ? mdl::sourcePropGroundPlacementBounds(
                     currentMap, classname, model, useModelBounds, appearance.body, yaw)
                 : mdl::sourcePropPlacementBounds(
                     currentMap, classname, model, useModelBounds, appearance.body, yaw);
        if (
          currentBounds.is_success() && currentBounds.value() == bounds.value()
          && !currentMap.isReadOnlyVmfPreview()
          && currentMap.isCurrentDocumentStateObservable()
          && !currentMap.commandProcessor().isTransactionActive())
        {
          // Production validation performs a fresh last-viewport-ray/native support pick.
          // No event-loop work occurs between that check and the ordinary atomic place.
          const auto supported =
            !ground || (support && support->revalidate && support->revalidate());
          if (
            supported && intent->generation == m_generation
            && mapGeneration == m_document.mapGeneration()
            && (!intent->groundTransactionGeneration
                || *intent->groundTransactionGeneration
                     == m_document.map().commandProcessor().transactionGeneration()))
          {
            changed = mdl::placeSourceProp(
                        m_document.map(),
                        classname,
                        model,
                        *position,
                        appearance,
                        yaw,
                        ground ? mdl::SourcePropPlacementOrigin::ExactAbsolute
                               : mdl::SourcePropPlacementOrigin::LegacyTranslated)
                      != nullptr;
          }
        }
      }
    }
  }
  else if (action == Action::Appearance)
  {
    changed = mdl::setSelectedSourcePropAppearance(map, m_model, appearance);
  }
  else
  {
    changed = mdl::replaceSelectedSourcePropModel(map, m_model);
  }
  m_status->setText(
    changed ? tr("Done.")
            : tr(
                "Prop command refused by the Source asset/selection/geometry guard. No "
                "partial placement is kept; see the console."));
  refresh();
}
SourcePropBrowser* showSourcePropBrowser(
  AppController& appController,
  MapDocument& document,
  QWidget* owner,
  SourcePropPosition position,
  SourcePropGroundQuery groundQuery)
{
  if (!owner || document.map().worldNode().mapFormat() != mdl::MapFormat::SourceVMF)
  {
    return nullptr;
  }
  const auto dialogs =
    owner->findChildren<SourcePropBrowser*>(QString{}, Qt::FindDirectChildrenOnly);
  auto* dialog =
    dialogs.empty()
      ? new SourcePropBrowser{appController, document, std::move(position), owner, std::move(groundQuery)}
      : dialogs.front();
  dialog->show();
  dialog->raise();
  dialog->activateWindow();
  dialog->focusSearch();
  return dialog;
}
} // namespace tb::ui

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

#include "ui/MaterialCollectionEditor.h"

#include <QCryptographicHash>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QSettings>
#include <QSignalBlocker>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include "base/PreferenceManager.h"
#include "mdl/GameInfo.h"
#include "mdl/Map.h"
#include "mdl/MapFormat.h"
#include "mdl/Map_Assets.h"
#include "mdl/SourceContent.h"
#include "mdl/WorldNode.h" // IWYU pragma: keep
#include "ui/BitmapButton.h"
#include "ui/BorderLine.h"
#include "ui/MapDocument.h"
#include "ui/MiniToolBarLayout.h"
#include "ui/QPathUtils.h"
#include "ui/SourceAssetPicker.h"
#include "ui/TitledPanel.h"
#include "ui/ViewConstants.h"

#include "kd/result.h"
#include "kd/vector_utils.h"

#include <algorithm>
#include <cassert>
#include <exception>
#include <mutex>
#include <thread>

namespace tb::ui
{

struct MaterialCollectionEditor::SourceLibraryState
{
  std::mutex mutex;
  std::optional<Result<std::vector<std::filesystem::path>>> result;
  bool started = false;
  // Last member: cancellation/join completes before result/mutex are destroyed.
  std::jthread discovery;
};

MaterialCollectionEditor::MaterialCollectionEditor(MapDocument& document, QWidget* parent)
  : QWidget{parent}
  , m_document{document}
  , m_sourceLibraryState{std::make_unique<SourceLibraryState>()}
{
  createGui();
  connectObservers();
  updateUi();
}

MaterialCollectionEditor::~MaterialCollectionEditor()
{
  m_sourceLibraryTimer->stop();
}

bool MaterialCollectionEditor::addSourceLibrary(
  const std::filesystem::path& directory, const bool checked)
{
  const auto path = sourceAssetDirectoryIdentity(directory);
  if (!QFileInfo{pathAsQString(path / "gameinfo.txt")}.isFile())
    return false;
  const auto value = pathAsQString(path);
  for (auto i = 0; i < m_sourceGames->count(); ++i)
  {
    if (m_sourceGames->item(i)->data(Qt::UserRole).toString() == value)
      return true;
  }
  auto* item = new QListWidgetItem{
    sourceAssetGameIcon(path), sourceAssetGameName(path), m_sourceGames};
  item->setData(Qt::UserRole, value);
  item->setToolTip(value);
  item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
  item->setCheckState(checked ? Qt::Checked : Qt::Unchecked);
  return true;
}

void MaterialCollectionEditor::updateSourceLibraries()
{
  const auto source =
    m_document.map().worldNode().mapFormat() == mdl::MapFormat::SourceVMF;
  m_sourceLibrariesPanel->setVisible(source);
  if (!source)
    return;
  if (
    m_sourceLibrarySettingsKey.isEmpty()
    || m_sourceLibraryGamePath != m_document.map().gamePath()
    || m_sourceLibraryGeneration != m_document.mapGeneration())
  {
    m_sourceLibraryGamePath = m_document.map().gamePath();
    m_sourceLibraryGeneration = m_document.mapGeneration();
    const auto identity =
      pathAsQString(sourceAssetDirectoryIdentity(m_sourceLibraryGamePath));
    m_sourceLibrarySettingsKey =
      "SourceMaterialLibraries/"
      + QCryptographicHash::hash(identity.toUtf8(), QCryptographicHash::Sha256).toHex();
    auto selected = QStringList{};
    for (const auto& path : m_document.map().sourceMaterialLibraries())
      selected.push_back(pathAsQString(sourceAssetDirectoryIdentity(path)));
    auto settings = QSettings{};
    const auto remembered =
      settings.value(m_sourceLibrarySettingsKey, selected).toStringList();
    auto known = QStringList{};
    for (auto i = 0; i < m_sourceGames->count(); ++i)
      known.push_back(m_sourceGames->item(i)->data(Qt::UserRole).toString());
    m_sourceGames->clear();
    for (const auto& path : remembered)
      addSourceLibrary(pathFromQString(path), true);
    addSourceLibrary(m_sourceLibraryGamePath, remembered.contains(identity));
    for (const auto& path : known)
      addSourceLibrary(pathFromQString(path));
    updateSourceMounts();
    m_sourceLibraryStatus->setText(
      (remembered == selected
         ? QString{}
         : tr("Remembered checklist is not yet applied to this map. "))
      + tr(
        "Check games, then Apply. Drag to reorder; the first checked game wins duplicate "
        "names. "
        "This changes editor content, not entities, the VMF or the runtime's mounts."));
  }
  if (!m_sourceLibraryState->started)
  {
    m_sourceLibraryState->started = true;
    auto* state = m_sourceLibraryState.get();
    state->discovery = std::jthread{[state](const std::stop_token stop) {
      auto result =
        Result<std::vector<std::filesystem::path>>{Error{"Game discovery failed"}};
      try
      {
        result = mdl::sourceInstalledGames({}, stop);
      }
      catch (const std::exception& error)
      {
        result = Error{error.what()};
      }
      const auto lock = std::lock_guard{state->mutex};
      state->result = std::move(result);
    }};
    m_sourceLibraryTimer->start();
  }
}

void MaterialCollectionEditor::updateSourceMounts()
{
  const auto& map = m_document.map();
  const auto& disabled = map.sourceDisabledMounts();
  // One row per app, whichever of the applied libraries mounts it.
  auto mounts = std::vector<mdl::SourceMount>{};
  for (const auto& library : map.sourceMaterialLibraries())
  {
    auto file = QFile{pathAsQString(library / "gameinfo.txt")};
    if (!file.open(QIODevice::ReadOnly))
    {
      continue;
    }
    mdl::sourceMounts(file.readAll().toStdString())
      | kdl::transform([&](const auto& found) {
          for (const auto& mount : found)
          {
            if (std::ranges::none_of(mounts, [&](const auto& known) {
                  return known.appId == mount.appId;
                }))
            {
              mounts.push_back(mount);
            }
          }
        })
      | kdl::transform_error([](const auto&) {});
  }
  const auto blocker = QSignalBlocker{m_sourceMounts};
  m_sourceMounts->clear();
  for (const auto& mount : mounts)
  {
    auto* item = new QListWidgetItem{
      mount.installed ? QString::fromStdString(mount.name)
                      : tr("%1 (not installed)").arg(QString::fromStdString(mount.name)),
      m_sourceMounts};
    item->setData(Qt::UserRole, QString::fromStdString(mount.appId));
    item->setToolTip(tr("Steam app %1").arg(QString::fromStdString(mount.appId)));
    item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
    item->setCheckState(
      std::ranges::find(disabled, mount.appId) == disabled.end() ? Qt::Checked
                                                                 : Qt::Unchecked);
  }
  m_sourceMountsPanel->setVisible(!mounts.empty());
}

void MaterialCollectionEditor::pollSourceLibraries()
{
  auto pending = std::optional<Result<std::vector<std::filesystem::path>>>{};
  {
    const auto lock = std::lock_guard{m_sourceLibraryState->mutex};
    if (!m_sourceLibraryState->result)
      return;
    pending = std::move(m_sourceLibraryState->result);
    m_sourceLibraryState->result.reset();
  }
  m_sourceLibraryTimer->stop();
  if (pending->is_error())
  {
    m_sourceLibraryStatus->setText(
      tr("Game discovery: %1. You can add a directory manually.")
        .arg(QString::fromStdString(std::get<Error>(pending->error()).msg)));
    return;
  }
  for (const auto& path : *pending | kdl::value())
    addSourceLibrary(path);
}

void MaterialCollectionEditor::applySourceLibraries()
{
  auto directories = std::vector<std::filesystem::path>{};
  auto remembered = QStringList{};
  for (auto i = 0; i < m_sourceGames->count(); ++i)
  {
    const auto* item = m_sourceGames->item(i);
    if (item->checkState() == Qt::Checked)
    {
      remembered.push_back(item->data(Qt::UserRole).toString());
      directories.push_back(pathFromQString(remembered.back()));
    }
  }
  // Mounts of a library that is only now being added are not listed yet; they start
  // out mounted and appear below once it is applied.
  auto disabledMounts = std::vector<std::string>{};
  for (auto i = 0; i < m_sourceMounts->count(); ++i)
  {
    const auto* item = m_sourceMounts->item(i);
    if (item->checkState() != Qt::Checked)
    {
      disabledMounts.push_back(item->data(Qt::UserRole).toString().toStdString());
    }
  }
  auto& map = m_document.map();
  const auto applied = map.setSourceContent(std::move(directories), disabledMounts);
  if (applied.is_error())
  {
    m_sourceLibraryStatus->setText(
      tr("Libraries not changed: %1")
        .arg(QString::fromStdString(std::get<Error>(applied.error()).msg)));
    return;
  }
  QSettings{}.setValue(m_sourceLibrarySettingsKey, remembered);
  MapDocument::storeSourceDisabledMounts(map.gameInfo(), map.sourceDisabledMounts());
  updateSourceMounts();
  const auto leftOut = map.sourceDisabledMounts().size();
  m_sourceLibraryStatus->setText(
    tr(
      "Applied %1 game libraries%2. Existing folder filters below still apply. "
      "The runtime must mount the same assets; stock content is not copied. "
      "Your checklist is remembered; click Apply after reopening a map. Games left "
      "out are remembered and stay out without it.")
      .arg(remembered.size())
      .arg(
        leftOut == 0 ? QString{} : tr(", leaving out %1 mounted game(s)").arg(leftOut)));
}

void MaterialCollectionEditor::addSelectedMaterialCollections()
{
  const auto availableCollections = availableMaterialCollections();
  auto enabledCollections = enabledMaterialCollections();

  if (m_document.map().worldNode().mapFormat() == mdl::MapFormat::SourceVMF)
  {
    if (!canAddMaterialCollections())
    {
      return;
    }
    enabledCollections.insert(
      enabledCollections.end(), availableCollections.begin(), availableCollections.end());
    setEnabledMaterialCollections(m_document.map(), enabledCollections);
    return;
  }

  for (auto* selectedItem : m_availableCollectionsList->selectedItems())
  {
    const auto index = size_t(m_availableCollectionsList->row(selectedItem));
    enabledCollections.push_back(availableCollections[index]);
  }

  enabledCollections = kdl::vec_sort_and_remove_duplicates(std::move(enabledCollections));

  setEnabledMaterialCollections(m_document.map(), enabledCollections);
}

void MaterialCollectionEditor::removeSelectedMaterialCollections()
{
  if (m_document.map().worldNode().mapFormat() == mdl::MapFormat::SourceVMF)
  {
    if (canRemoveMaterialCollections())
    {
      setEnabledMaterialCollections(m_document.map(), {});
    }
    return;
  }
  auto enabledCollections = enabledMaterialCollections();

  auto selections = std::vector<int>{};
  for (auto* selectedItem : m_enabledCollectionsList->selectedItems())
  {
    selections.push_back(m_enabledCollectionsList->row(selectedItem));
  }

  // erase back to front
  for (auto sIt = std::rbegin(selections), sEnd = std::rend(selections); sIt != sEnd;
       ++sIt)
  {
    const auto index = size_t(*sIt);
    enabledCollections = kdl::vec_erase_at(std::move(enabledCollections), index);
  }

  setEnabledMaterialCollections(m_document.map(), enabledCollections);
}

void MaterialCollectionEditor::reloadMaterialCollections()
{
  mdl::reloadMaterialCollections(m_document.map());
}

void MaterialCollectionEditor::availableMaterialCollectionSelectionChanged()
{
  updateButtons();
}

void MaterialCollectionEditor::enabledMaterialCollectionSelectionChanged()
{
  updateButtons();
}

bool MaterialCollectionEditor::canAddMaterialCollections() const
{
  return !m_document.map().isReadOnlyVmfPreview()
         && !m_availableCollectionsList->selectedItems().empty();
}

bool MaterialCollectionEditor::canRemoveMaterialCollections() const
{
  return !m_document.map().isReadOnlyVmfPreview()
         && !m_enabledCollectionsList->selectedItems().empty();
}

bool MaterialCollectionEditor::canReloadMaterialCollections() const
{
  return m_enabledCollectionsList->count() != 0;
}

/**
 * See ModEditor::createGui
 */
void MaterialCollectionEditor::createGui()
{
  auto* availableCollectionsContainer = new TitledPanel{"Available", false, true};
  availableCollectionsContainer->setBackgroundRole(QPalette::Base);
  availableCollectionsContainer->setAutoFillBackground(true);

  m_availableCollectionsList = new QListWidget{};
  m_availableCollectionsList->setObjectName("MaterialCollections_Available");
  m_availableCollectionsList->setSelectionMode(QAbstractItemView::ExtendedSelection);

  auto* availableCollectionsContainerLayout = new QVBoxLayout{};
  availableCollectionsContainerLayout->setContentsMargins(0, 0, 0, 0);
  availableCollectionsContainerLayout->setSpacing(0);
  availableCollectionsContainerLayout->addWidget(m_availableCollectionsList);
  availableCollectionsContainer->getPanel()->setLayout(
    availableCollectionsContainerLayout);

  auto* enabledCollectionsContainer = new TitledPanel{"Enabled", false, true};
  enabledCollectionsContainer->setBackgroundRole(QPalette::Base);
  enabledCollectionsContainer->setAutoFillBackground(true);

  m_enabledCollectionsList = new QListWidget{};
  m_enabledCollectionsList->setObjectName("MaterialCollections_Enabled");
  m_enabledCollectionsList->setSelectionMode(QAbstractItemView::ExtendedSelection);

  auto* enabledCollectionsContainerLayout = new QVBoxLayout{};
  enabledCollectionsContainerLayout->setContentsMargins(0, 0, 0, 0);
  enabledCollectionsContainerLayout->setSpacing(0);
  enabledCollectionsContainerLayout->addWidget(m_enabledCollectionsList);
  enabledCollectionsContainer->getPanel()->setLayout(enabledCollectionsContainerLayout);

  m_addCollectionsButton =
    createBitmapButton("Add.svg", tr("Enable the selected material collections"), this);
  m_removeCollectionsButton = createBitmapButton(
    "Remove.svg", tr("Disable the selected material collections"), this);
  m_reloadCollectionsButton = createBitmapButton(
    "Refresh.svg", tr("Reload all enabled material collections"), this);

  auto* toolBar = createMiniToolBarLayout(
    m_addCollectionsButton,
    m_removeCollectionsButton,
    LayoutConstants::WideHMargin,
    m_reloadCollectionsButton);

  auto* layout = new QGridLayout{};
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(0);

  layout->addWidget(availableCollectionsContainer, 0, 0);
  layout->addWidget(new BorderLine{BorderLine::Direction::Vertical}, 0, 1, 3, 1);
  layout->addWidget(enabledCollectionsContainer, 0, 2);
  layout->addWidget(new BorderLine{}, 1, 0, 1, 3);
  layout->addLayout(toolBar, 2, 2);

  auto* folders = new QWidget{this};
  folders->setLayout(layout);
  m_sourceLibrariesPanel = new QWidget{this};
  auto* gamesLayout = new QVBoxLayout{m_sourceLibrariesPanel};
  gamesLayout->setContentsMargins(0, 0, 0, 0);
  gamesLayout->addWidget(
    new QLabel{tr("Show materials from games"), m_sourceLibrariesPanel});
  m_sourceGames = new QListWidget{m_sourceLibrariesPanel};
  m_sourceGames->setObjectName("sourceMaterialGameLibraries");
  m_sourceGames->setMinimumHeight(85);
  m_sourceGames->setMaximumHeight(180);
  m_sourceGames->setDragDropMode(QAbstractItemView::InternalMove);
  gamesLayout->addWidget(m_sourceGames);
  m_sourceMountsPanel = new QWidget{m_sourceLibrariesPanel};
  auto* mountsLayout = new QVBoxLayout{m_sourceMountsPanel};
  mountsLayout->setContentsMargins(0, 0, 0, 0);
  auto* mountsLabel = new QLabel{
    tr("Games these also bring in (untick to leave one out)"), m_sourceMountsPanel};
  mountsLabel->setToolTip(tr(
    "A game can mount the content of other installed games: Momentum Mod mounts "
    "Team Fortress 2, Counter-Strike and Portal 2. Leaving one out hides its "
    "materials, models and sounds in the editor. The choice is remembered for the "
    "game and changes nothing in the map or in the game itself."));
  mountsLayout->addWidget(mountsLabel);
  m_sourceMounts = new QListWidget{m_sourceMountsPanel};
  m_sourceMounts->setObjectName("sourceMaterialMountedGames");
  m_sourceMounts->setMinimumHeight(60);
  m_sourceMounts->setMaximumHeight(120);
  mountsLayout->addWidget(m_sourceMounts);
  gamesLayout->addWidget(m_sourceMountsPanel);
  auto* gameButtons = new QHBoxLayout{};
  auto* add = new QPushButton{tr("Add game directory…"), m_sourceLibrariesPanel};
  add->setObjectName("sourceMaterialAddLibrary");
  auto* apply = new QPushButton{tr("Apply game libraries"), m_sourceLibrariesPanel};
  apply->setObjectName("sourceMaterialApplyLibraries");
  gameButtons->addWidget(add);
  gameButtons->addWidget(apply);
  gamesLayout->addLayout(gameButtons);
  m_sourceLibraryStatus = new QLabel{m_sourceLibrariesPanel};
  m_sourceLibraryStatus->setObjectName("sourceMaterialLibraryStatus");
  m_sourceLibraryStatus->setWordWrap(true);
  gamesLayout->addWidget(m_sourceLibraryStatus);
  auto* outer = new QVBoxLayout{};
  outer->setContentsMargins(0, 0, 0, 0);
  outer->addWidget(m_sourceLibrariesPanel);
  outer->addWidget(folders, 1);
  setLayout(outer);
  m_sourceLibraryTimer = new QTimer{this};
  m_sourceLibraryTimer->setInterval(50);
  connect(
    m_sourceLibraryTimer,
    &QTimer::timeout,
    this,
    &MaterialCollectionEditor::pollSourceLibraries);
  connect(
    apply, &QPushButton::clicked, this, &MaterialCollectionEditor::applySourceLibraries);
  connect(add, &QPushButton::clicked, this, [this] {
    const auto directory = QFileDialog::getExistingDirectory(
      this, tr("Source game directory containing gameinfo.txt"));
    if (!directory.isEmpty() && !addSourceLibrary(pathFromQString(directory), true))
      m_sourceLibraryStatus->setText(
        tr("Not added: choose a game directory containing gameinfo.txt."));
  });

  connect(
    m_availableCollectionsList,
    &QListWidget::itemSelectionChanged,
    this,
    &MaterialCollectionEditor::availableMaterialCollectionSelectionChanged);
  connect(
    m_enabledCollectionsList,
    &QListWidget::itemSelectionChanged,
    this,
    &MaterialCollectionEditor::enabledMaterialCollectionSelectionChanged);
  connect(
    m_availableCollectionsList,
    &QListWidget::itemDoubleClicked,
    this,
    &MaterialCollectionEditor::addSelectedMaterialCollections);
  connect(
    m_enabledCollectionsList,
    &QListWidget::itemDoubleClicked,
    this,
    &MaterialCollectionEditor::removeSelectedMaterialCollections);
  connect(
    m_addCollectionsButton,
    &QAbstractButton::clicked,
    this,
    &MaterialCollectionEditor::addSelectedMaterialCollections);
  connect(
    m_removeCollectionsButton,
    &QAbstractButton::clicked,
    this,
    &MaterialCollectionEditor::removeSelectedMaterialCollections);
  connect(
    m_reloadCollectionsButton,
    &QAbstractButton::clicked,
    this,
    &MaterialCollectionEditor::reloadMaterialCollections);
}

void MaterialCollectionEditor::updateButtons()
{
  m_addCollectionsButton->setEnabled(canAddMaterialCollections());
  m_removeCollectionsButton->setEnabled(canRemoveMaterialCollections());
  m_reloadCollectionsButton->setEnabled(canReloadMaterialCollections());
}

void MaterialCollectionEditor::connectObservers()
{
  m_notifierConnection += m_document.documentWasLoadedNotifier.connect([this] {
    m_catalogueDirty = true;
    updateUi();
  });
  m_notifierConnection +=
    m_document.documentDidChangeNotifier.connect([this] { updateUi(); });
  m_notifierConnection += m_document.materialCollectionsDidChangeNotifier.connect([this] {
    m_catalogueDirty = true;
    updateUi();
  });

  auto& prefs = PreferenceManager::instance();
  m_notifierConnection +=
    prefs.preferenceDidChangeNotifier.connect([&](const auto& path) {
      if (path == pref(m_document.map().gameInfo().gamePathPreference))
      {
        m_catalogueDirty = true;
        updateUi();
      }
    });
}

void MaterialCollectionEditor::updateUi()
{
  updateSourceLibraries();
  const auto* value = m_document.map().worldNode().entity().property(
    mdl::EntityPropertyKeys::TbEnabledMaterialCollections);
  auto property = value ? std::optional{*value} : std::nullopt;
  if (m_catalogueDirty || property != m_enabledProperty)
  {
    // Geometry/selection edits do not change the catalogue or enabled folders.
    // Avoid sorting every mounted collection and resetting the lists per edit.
    updateAllMaterialCollections();
    m_enabledProperty = std::move(property);
    m_catalogueDirty = false;
  }
  updateButtons();
}

void MaterialCollectionEditor::updateAllMaterialCollections()
{
  updateAvailableMaterialCollections();
  updateEnabledMaterialCollections();
}

namespace
{

void updateListBox(
  QListWidget* box, const std::vector<std::filesystem::path>& paths, const mdl::Map& map)
{
  // We need to block QListWidget::itemSelectionChanged from firing while clearing and
  // rebuilding the list because it will cause debugUIConsistency() to fail, as the
  // number of list items in the UI won't match the document's material collections
  // lists.
  auto blocker = QSignalBlocker{box};

  box->clear();
  if (map.worldNode().mapFormat() == mdl::MapFormat::SourceVMF && !paths.empty())
  {
    // Presentation only: saved per-folder selections and catalog entries stay intact.
    auto* item =
      new QListWidgetItem{QString::fromStdString(map.gameInfo().gameConfig.name), box};
    item->setToolTip(
      QObject::tr(
        "Material root: %1\nIncludes the game's mounted search paths.\n"
        "Saved partial folder selections are retained. Enable this entry "
        "to browse the whole mount; disable it to hide the mount.")
        .arg(pathAsQString(map.gameInfo().gameConfig.materialConfig.root)));
    return;
  }
  for (const auto& path : paths)
  {
    box->addItem(pathAsQString(path));
  }
}

} // namespace

void MaterialCollectionEditor::updateAvailableMaterialCollections()
{
  updateListBox(
    m_availableCollectionsList, availableMaterialCollections(), m_document.map());
}

void MaterialCollectionEditor::updateEnabledMaterialCollections()
{
  updateListBox(m_enabledCollectionsList, enabledMaterialCollections(), m_document.map());
}

std::vector<std::filesystem::path> MaterialCollectionEditor::
  availableMaterialCollections() const
{
  return disabledMaterialCollections(m_document.map());
}

std::vector<std::filesystem::path> MaterialCollectionEditor::enabledMaterialCollections()
  const
{
  return mdl::enabledMaterialCollections(m_document.map());
}

} // namespace tb::ui

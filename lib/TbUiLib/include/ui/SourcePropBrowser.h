/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <QDialog>

#include "base/NotifierConnection.h"

#include "vm/bbox.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QHideEvent;
class QLabel;
class QLineEdit;
class QListView;
class QPushButton;
class QSpinBox;
class QShowEvent;
class QTimer;
namespace tb::mdl
{
class EntityNode;
}
namespace tb::ui
{
class AppController;
class MapDocument;
class SourceModelPreview;
class SourceAssetPicker;
class SourcePropFolderList;
class SourcePropModelList;
class SourcePropCatalogueTask;
using SourcePropPosition = std::function<std::optional<vm::vec3d>(const vm::bbox3d&)>;
struct SourcePropGroundPlacement
{
  vm::vec3d position;
  // Must perform a fresh query, not authorize from cached handles/booleans.
  std::function<bool()> revalidate;
};
using SourcePropGroundQuery =
  std::function<std::optional<SourcePropGroundPlacement>(const vm::bbox3d&)>;
class SourcePropBrowser : public QDialog
{
  Q_OBJECT
  MapDocument& m_document;
  SourcePropPosition m_position;
  SourcePropGroundQuery m_groundQuery;
  std::filesystem::path m_model;
  QLineEdit* m_search = nullptr;
  QComboBox* m_folder = nullptr;
  SourcePropFolderList* m_folderModel = nullptr;
  QListView* m_list = nullptr;
  SourcePropModelList* m_listModel = nullptr;
  QComboBox* m_class = nullptr;
  QCheckBox* m_modelBounds = nullptr;
  QCheckBox* m_ground = nullptr;
  QDoubleSpinBox* m_yaw = nullptr;
  QLineEdit* m_path = nullptr;
  QSpinBox* m_skin = nullptr;
  QSpinBox* m_body = nullptr;
  QComboBox* m_bodyPart = nullptr;
  QComboBox* m_bodyChoice = nullptr;
  std::filesystem::path m_partsModel;
  QPushButton* m_appearance = nullptr;
  QPushButton* m_readSelection = nullptr;
  QLabel* m_info = nullptr;
  QLabel* m_status = nullptr;
  SourceModelPreview* m_preview = nullptr;
  SourceAssetPicker* m_games = nullptr;
  QPushButton* m_replace = nullptr;
  QPushButton* m_place = nullptr;
  QPushButton* m_cancelCatalogue = nullptr;
  QLabel* m_catalogueStatus = nullptr;
  QTimer* m_catalogueTimer = nullptr;
  std::unique_ptr<SourcePropCatalogueTask> m_catalogueTask;
  uint64_t m_catalogueEpoch = 0;
  uint64_t m_taskEpoch = 0;
  uint64_t m_catalogueMapGeneration = 0;
  std::size_t m_fileSystemChanges = 0;
  bool m_reloadQueued = false;
  bool m_catalogueReady = false;
  struct CatalogueDraft
  {
    std::filesystem::path model;
    int skin;
    int body;
    int part;
    uint64_t mapGeneration;
  };
  std::optional<CatalogueDraft> m_catalogueDraft;
  std::optional<int> m_restorePart;
  std::size_t m_generation = 0;
  enum class Action
  {
    Replace,
    Place,
    Appearance
  };
  struct Intent
  {
    std::size_t generation;
    Action action;
    std::optional<uint64_t> groundTransactionGeneration;
  };
  std::optional<Intent> m_intent;
  struct SelectionRequest
  {
    const mdl::EntityNode* node;
    uint64_t mapGeneration;
    uint64_t transactionGeneration;
  };
  std::optional<SelectionRequest> m_selectionRequest;
  NotifierConnection m_connections;

public:
  SourcePropBrowser(
    AppController& appController,
    MapDocument& document,
    SourcePropPosition position,
    QWidget* owner,
    SourcePropGroundQuery groundQuery = {});
  ~SourcePropBrowser() override;
  void selectModelPath(const std::filesystem::path& path);
  void focusSearch();
  void requestReadSelection();
  bool catalogueReady() const;
  bool catalogueBusy() const;

private:
  void hideEvent(QHideEvent* event) override;
  void showEvent(QShowEvent* event) override;
  void invalidateCatalogue(bool wait, bool preserveDraft = false);
  void cancelCatalogue();
  void queueCatalogue();
  void pollCatalogue();
  void beforeFileSystemChange();
  void afterFileSystemChange();
  void syncBodyControls();
  void chooseBodyChoice(int choice);
  void reload();
  void filter();
  void classes();
  void refresh();
  void readSelection();
  void resolveSelectionRequest();
  void act(Action action);
};
SourcePropBrowser* showSourcePropBrowser(
  AppController& appController,
  MapDocument& document,
  QWidget* owner,
  SourcePropPosition position,
  SourcePropGroundQuery groundQuery = {});
} // namespace tb::ui

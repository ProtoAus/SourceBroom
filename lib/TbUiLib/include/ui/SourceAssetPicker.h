/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include <QWidget>

#include "base/NotifierConnection.h"

#include <filesystem>
#include <memory>
#include <vector>

class QCheckBox;
class QComboBox;
class QIcon;
class QLabel;
class QTimer;
namespace tb::fs
{
class FileSystem;
}
namespace tb::gl
{
class MaterialManager;
}
namespace tb::mdl
{
class EntityModelManager;
}
namespace tb::ui
{
class MapDocument;

// UI-only resolution contexts. External contexts never confer authoring authority.
// The document row borrows existing managers; no duplicate default catalogue/map.
class SourceAssetPicker : public QWidget
{
  Q_OBJECT
  struct State;
  std::unique_ptr<State> m_state;
  MapDocument& m_document;
  QComboBox* m_games;
  QCheckBox* m_enabled;
  QLabel* m_status;
  QTimer* m_timer;
  NotifierConnection m_connections;

public:
  SourceAssetPicker(
    MapDocument& document,
    bool materials,
    QWidget* parent,
    std::vector<std::filesystem::path> steamRoots = {});
  ~SourceAssetPicker() override;
  bool documentContext() const;
  bool available() const;
  gl::MaterialManager& materialManager() const;
  mdl::EntityModelManager& modelManager() const;
  const fs::FileSystem& fileSystem() const;
  bool addGameDirectory(const std::filesystem::path& directory);
  void reset();
  void stop();

signals:
  // Emitted synchronously BEFORE managers/borrowed pointers can be released.
  void contextWillChange();
  void contextChanged();

private:
  void activate();
  void poll();
  void addDirectory();
};

// Read the installed game's own icon, without copying/distributing stock artwork.
QIcon sourceAssetGameIcon(const std::filesystem::path& directory);
QString sourceAssetGameName(const std::filesystem::path& directory);

// Canonical physical installation identity, using host filesystem case rules.
std::filesystem::path sourceAssetDirectoryIdentity(
  const std::filesystem::path& directory);
} // namespace tb::ui

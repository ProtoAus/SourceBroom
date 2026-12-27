/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include <QDialog>
#include <QObject>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

class QCheckBox;
class QLabel;
class QPushButton;
class QTimer;

namespace tb::gl
{
class Material;
}

namespace tb::ui
{
class AppController;
class MapDocument;
class MaterialBrowser;

/**
 * Finds the decals among the mounted materials. Many are kept next to the world materials
 * they belong to (de_train/train_logo_decal_01), so their VMTs have to be read. That
 * happens in short slices between user events, once per material catalogue.
 */
class SourceDecalScan : public QObject
{
  Q_OBJECT
  MapDocument& m_document;
  QTimer* m_timer;
  std::unordered_set<std::string> m_decals;
  // Materials whose name does not tell, by collection and index.
  std::vector<std::pair<std::size_t, std::size_t>> m_candidates;
  std::size_t m_next = 0;
  // Map generation and catalogue revision the candidates belong to.
  std::optional<std::pair<std::uint64_t, std::uint64_t>> m_catalogue;

public:
  explicit SourceDecalScan(MapDocument& document, QObject* parent = nullptr);

  bool isDecal(const gl::Material& material) const;
  // Starts or continues; restarts after a change of the mounted materials.
  void start();
  void pause();
  bool finished() const;
  int percentDone() const;

signals:
  void decalsFound();
  void progressed();

private:
  bool isCurrent() const;
  void advance();
};

/**
 * Lets the user pick the material of an entity key by its picture.
 */
class EntityMaterialDialog : public QDialog
{
  Q_OBJECT
  MapDocument& m_document;
  SourceDecalScan& m_scan;
  MaterialBrowser* m_browser;
  QCheckBox* m_decalsOnly;
  QLabel* m_status;
  QLabel* m_selection;
  QPushButton* m_accept;
  QTimer* m_refresh;
  std::string m_materialName;

public:
  /**
   * @param materialName the current value of the key, shown and selected if it exists
   * @param decal whether the key takes a decal, which limits the list to decals at first
   */
  EntityMaterialDialog(
    AppController& appController,
    MapDocument& document,
    SourceDecalScan& scan,
    std::string materialName,
    bool decal,
    QWidget* parent = nullptr);
  ~EntityMaterialDialog() override;

  const std::string& materialName() const;

private:
  void applyFilter();
  void select(const gl::Material* material);
  void updateStatus();
};
} // namespace tb::ui

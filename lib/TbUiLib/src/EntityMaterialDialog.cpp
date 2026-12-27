/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "ui/EntityMaterialDialog.h"

#include <QApplication>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QElapsedTimer>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>

#include "fs/File.h"
#include "fs/FileSystem.h"
#include "fs/Reader.h"
#include "gl/Material.h"
#include "gl/MaterialCollection.h"
#include "gl/MaterialManager.h"
#include "mdl/GameFileSystem.h"
#include "mdl/Map.h"
#include "mdl/SourceDecal.h"
#include "ui/MapDocument.h"
#include "ui/MaterialBrowser.h"
#include "ui/QStyleUtils.h"

#include "kd/result.h"

#include <algorithm>
#include <memory>
#include <utility>

namespace tb::ui
{
namespace
{
// A VMT is a small text file; anything larger is no decal worth reading.
constexpr auto MaxVmtSize = std::size_t{64} * 1024;
constexpr auto SliceMilliseconds = 8;
constexpr auto RefreshMilliseconds = 400;

bool readsAsDecal(const gl::Material& material, const fs::FileSystem& files)
{
  return files.openFile(material.relativePath()) | kdl::transform([](const auto& file) {
           if (file->size() > MaxVmtSize)
           {
             return false;
           }
           auto text = std::string(file->size(), '\0');
           auto reader = file->reader();
           reader.read(text.data(), text.size());
           return mdl::isDecalMaterialText(text);
         })
         | kdl::value_or(false);
}
} // namespace

SourceDecalScan::SourceDecalScan(MapDocument& document, QObject* parent)
  : QObject{parent}
  , m_document{document}
  , m_timer{new QTimer{this}}
{
  m_timer->setInterval(0);
  connect(m_timer, &QTimer::timeout, this, &SourceDecalScan::advance);
}

bool SourceDecalScan::isDecal(const gl::Material& material) const
{
  return mdl::isDecalMaterialName(material.name()) || m_decals.contains(material.name());
}

void SourceDecalScan::start()
{
  if (!isCurrent())
  {
    m_decals.clear();
    m_candidates.clear();
    m_next = 0;
    const auto& manager = m_document.map().materialManager();
    m_catalogue = {m_document.mapGeneration(), manager.catalogueRevision()};
    const auto& collections = manager.collections();
    for (std::size_t c = 0; c < collections.size(); ++c)
    {
      const auto& materials = collections[c].materials();
      for (std::size_t m = 0; m < materials.size(); ++m)
      {
        if (!mdl::isDecalMaterialName(materials[m].name()))
        {
          m_candidates.emplace_back(c, m);
        }
      }
    }
  }
  if (!finished())
  {
    m_timer->start();
  }
}

void SourceDecalScan::pause()
{
  m_timer->stop();
}

bool SourceDecalScan::finished() const
{
  return m_next >= m_candidates.size();
}

int SourceDecalScan::percentDone() const
{
  return m_candidates.empty() ? 100
                              : static_cast<int>(100 * m_next / m_candidates.size());
}

bool SourceDecalScan::isCurrent() const
{
  return m_catalogue
         && *m_catalogue
              == std::pair{
                m_document.mapGeneration(),
                m_document.map().materialManager().catalogueRevision()};
}

void SourceDecalScan::advance()
{
  if (!isCurrent())
  {
    // The indices belong to materials that may be gone.
    m_timer->stop();
    start();
    return;
  }

  const auto& map = m_document.map();
  const auto& collections = map.materialManager().collections();
  auto elapsed = QElapsedTimer{};
  elapsed.start();
  auto found = false;
  while (!finished() && elapsed.elapsed() < SliceMilliseconds)
  {
    const auto [collection, index] = m_candidates[m_next++];
    const auto& material = collections[collection].materials()[index];
    if (readsAsDecal(material, map.gameFileSystem()))
    {
      m_decals.insert(material.name());
      found = true;
    }
  }
  if (finished())
  {
    m_timer->stop();
  }
  if (found)
  {
    emit decalsFound();
  }
  emit progressed();
}

EntityMaterialDialog::EntityMaterialDialog(
  AppController& appController,
  MapDocument& document,
  SourceDecalScan& scan,
  std::string materialName,
  const bool decal,
  QWidget* parent)
  : QDialog{parent}
  , m_document{document}
  , m_scan{scan}
  , m_browser{new MaterialBrowser{appController, document, this}}
  , m_decalsOnly{new QCheckBox{tr("Decals only"), this}}
  , m_status{new QLabel{this}}
  , m_selection{new QLabel{this}}
  , m_accept{nullptr}
  , m_refresh{new QTimer{this}}
  , m_materialName{std::move(materialName)}
{
  setObjectName("EntityMaterialDialog");
  setWindowTitle(decal ? tr("Choose Decal") : tr("Choose Material"));
  setWindowIconTB(this);
  resize(900, 640);

  m_browser->setFollowCurrentMaterial(false);
  m_browser->setMatchAllTerms(true);
  m_browser->setGroup(false);
  m_browser->setHideUnused(false);

  m_decalsOnly->setObjectName("entityMaterialDecalsOnly");
  m_decalsOnly->setToolTip(
    tr("Untick to list every mounted material. Not every material works as a decal."));
  m_decalsOnly->setChecked(decal);
  m_status->setObjectName("entityMaterialStatus");
  m_selection->setObjectName("entityMaterialSelection");
  m_selection->setTextInteractionFlags(Qt::TextSelectableByMouse);

  auto* options = new QHBoxLayout{};
  options->addWidget(m_decalsOnly);
  options->addWidget(m_status, 1);

  auto* buttons = new QDialogButtonBox{QDialogButtonBox::Cancel, this};
  m_accept = buttons->addButton(tr("Use"), QDialogButtonBox::AcceptRole);
  m_accept->setObjectName("entityMaterialUse");
  m_accept->setDefault(true);
  connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
  connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

  auto* bottom = new QHBoxLayout{};
  bottom->addWidget(m_selection, 1);
  bottom->addWidget(buttons);

  auto* layout = new QVBoxLayout{this};
  layout->addLayout(options);
  layout->addWidget(m_browser, 1);
  layout->addLayout(bottom);

  // Clicking the same picture twice in a row takes it.
  auto lastClick = std::make_shared<QElapsedTimer>();
  connect(
    m_browser,
    &MaterialBrowser::materialSelected,
    this,
    [this, lastClick](const auto* material) {
      const auto again = material && material->name() == m_materialName
                         && lastClick->isValid()
                         && lastClick->elapsed() < QApplication::doubleClickInterval();
      select(material);
      lastClick->start();
      if (again)
      {
        accept();
      }
    });

  // Every batch of newly found decals rebuilds the list, so collect them for a moment.
  m_refresh->setSingleShot(true);
  m_refresh->setInterval(RefreshMilliseconds);
  connect(m_refresh, &QTimer::timeout, this, &EntityMaterialDialog::applyFilter);
  connect(&m_scan, &SourceDecalScan::decalsFound, this, [this] {
    if (m_decalsOnly->isChecked() && !m_refresh->isActive())
    {
      m_refresh->start();
    }
  });
  connect(&m_scan, &SourceDecalScan::progressed, this, [this] { updateStatus(); });
  connect(m_decalsOnly, &QCheckBox::toggled, this, [this] { applyFilter(); });

  applyFilter();
  const auto* current = m_document.map().materialManager().material(m_materialName);
  select(current);
  // The list has to be laid out before it can scroll to the current material.
  QTimer::singleShot(0, this, [this] {
    if (
      const auto* material = m_document.map().materialManager().material(m_materialName))
    {
      m_browser->revealMaterial(material);
    }
    m_browser->focusSearch();
  });
}

EntityMaterialDialog::~EntityMaterialDialog()
{
  m_scan.pause();
}

const std::string& EntityMaterialDialog::materialName() const
{
  return m_materialName;
}

void EntityMaterialDialog::applyFilter()
{
  if (m_decalsOnly->isChecked())
  {
    m_scan.start();
    m_browser->pickAnyMaterial(
      [this](const auto& material) { return m_scan.isDecal(material); });
  }
  else
  {
    m_scan.pause();
    m_browser->pickAnyMaterial({});
  }
  updateStatus();
}

void EntityMaterialDialog::select(const gl::Material* material)
{
  m_browser->setSelectedMaterial(material);
  if (material)
  {
    m_materialName = material->name();
  }
  m_selection->setText(
    material                 ? QString::fromStdString(material->name())
    : m_materialName.empty() ? tr("Nothing chosen")
                             : tr("%1 is not in the mounted content")
                                 .arg(QString::fromStdString(m_materialName)));
  m_accept->setEnabled(material != nullptr);
}

void EntityMaterialDialog::updateStatus()
{
  m_status->setText(
    m_decalsOnly->isChecked() && !m_scan.finished()
      ? tr("Looking for decals in other folders: %1%").arg(m_scan.percentDone())
      : QString{});
}
} // namespace tb::ui

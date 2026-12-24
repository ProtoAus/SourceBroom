/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "ui/SourceSurfPresets.h"

#include <QComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>

#include "mdl/Map.h"
#include "mdl/SourceSurfPresets.h"
#include "ui/MapDocument.h"

#include "vm/vec_io.h"

namespace tb::ui
{
SourceSurfPresets::SourceSurfPresets(MapDocument& document, QWidget* parent)
  : QWidget{parent}
{
  using Preset = mdl::SourceSurfPreset;
  setObjectName("sourceSurfPresets");
  auto* form = new QFormLayout{this};
  form->setContentsMargins(6, 6, 6, 6);
  form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
  auto* preset = new QComboBox{};
  preset->setObjectName("sourceSurfPreset");
  preset->addItem(tr("Teleport pair"), int(Preset::Teleport));
  preset->addItem(tr("Stage teleport"), int(Preset::StageTeleport));
  preset->addItem(tr("Fall reset"), int(Preset::FallReset));
  preset->addItem(tr("Booster"), int(Preset::Booster));
  preset->addItem(tr("Checkpoint point"), int(Preset::Checkpoint));
  form->addRow(tr("Preset"), preset);
  auto* name = new QLineEdit{};
  name->setObjectName("sourceSurfDestination");
  form->addRow(tr("Name"), name);
  auto* position = new QLineEdit{};
  position->setObjectName("sourceSurfExit");
  position->setClearButtonEnabled(true);
  position->setToolTip(
    tr("Absolute X Y Z. Clear for the suggested position. Check clearance before play."));
  form->addRow(tr("Exit XYZ"), position);
  auto* angles = new QLineEdit{"0 0 0"};
  angles->setObjectName("sourceSurfPushAngles");
  angles->setToolTip(tr("Pitch yaw roll in degrees. Use -90 0 0 for up."));
  form->addRow(tr("Push angles"), angles);
  auto* speed = new QSpinBox{};
  speed->setObjectName("sourceSurfSpeed");
  speed->setRange(1, 100000);
  speed->setValue(1000);
  form->addRow(tr("Speed"), speed);
  auto* create = new QPushButton{};
  create->setObjectName("sourceSurfCreate");
  create->setToolTip(tr(
    "Trigger presets convert the selected brush and set all sides to tools/toolstrigger. "
    "A checkpoint only adds a point."));
  form->addRow(create);
  auto* status = new QLabel{};
  status->setObjectName("sourceSurfStatus");
  status->setTextFormat(Qt::PlainText);
  status->setWordWrap(true);
  status->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
  status->setTextInteractionFlags(Qt::TextSelectableByMouse);
  form->addRow(status);

  const auto current = [preset] { return Preset(preset->currentData().toInt()); };
  const auto refresh = [=, &document] {
    const auto kind = current();
    const auto booster = kind == Preset::Booster;
    const auto reset = kind == Preset::FallReset;
    const auto checkpoint = kind == Preset::Checkpoint;
    form->setRowVisible(name, !booster);
    form->setRowVisible(position, !booster && !reset);
    form->setRowVisible(angles, booster);
    form->setRowVisible(speed, booster);
    name->setPlaceholderText(reset ? tr("Existing destination") : tr("Automatic"));
    const auto& map = document.map();
    const auto exit = mdl::defaultSourceSurfExit(map, kind);
    position->setPlaceholderText(
      exit ? QStringLiteral("%1 %2 %3").arg(exit->x()).arg(exit->y()).arg(exit->z())
           : tr("X Y Z"));
    create->setText(
      checkpoint ? tr("Place checkpoint")
      : booster  ? tr("Create booster")
      : reset    ? tr("Create fall reset")
                 : tr("Create teleport pair"));
    const auto editable = map.vmfScene() && !map.isReadOnlyVmfPreview();
    create->setEnabled(editable && (exit || checkpoint));
    status->setText(
      !editable    ? tr("Requires an editable VMF.")
      : checkpoint ? tr("Named exit for fall resets. No progress tracking.")
      : !exit      ? tr("Select one ordinary world brush.")
      : reset      ? tr("Convert brush to a player teleport to an existing exit.")
      : booster    ? tr("Convert brush to a player push trigger.")
      : kind == Preset::StageTeleport
        ? tr("Convert brush and add a numbered stage exit. No timer logic.")
        : tr("Convert brush and add a player exit. Check exit clearance."));
  };
  connect(preset, &QComboBox::currentIndexChanged, this, [=] {
    name->clear();
    refresh();
  });
  m_connections += document.documentWasLoadedNotifier.connect([=] {
    name->clear();
    position->clear();
    refresh();
  });
  m_connections +=
    document.selectionDidChangeNotifier.connect([=](const auto&) { refresh(); });
  m_connections += document.documentDidChangeNotifier.connect(refresh);
  m_connections +=
    document.nodeLockingDidChangeNotifier.connect([=](const auto&...) { refresh(); });
  connect(create, &QPushButton::clicked, this, [=, &document] {
    auto options = mdl::SourceSurfPresetOptions{};
    options.preset = current();
    options.destination = name->text().trimmed().toStdString();
    options.speed = speed->value();
    if (options.preset == Preset::Booster)
    {
      const auto parsed =
        vm::parse<double, 3>(angles->text().toStdString(), vm::parse_mode::strict);
      if (!parsed)
        return status->setText(tr("Enter push pitch, yaw and roll in degrees."));
      options.pushAngles = *parsed;
    }
    else if (options.preset != Preset::FallReset && !position->text().trimmed().isEmpty())
    {
      options.exitPosition =
        vm::parse<double, 3>(position->text().toStdString(), vm::parse_mode::strict);
      if (!options.exitPosition)
        return status->setText(tr("Enter three coordinates: X Y Z."));
    }
    const auto result = mdl::createSourceSurfPreset(document.map(), options);
    if (result.is_error())
      return status->setText(QString::fromStdString(std::get<Error>(result.error()).msg));
    position->clear();
    if (options.preset != Preset::FallReset)
      name->clear();
    status->setText(
      result.value().empty()
        ? tr("Created player booster.")
        : tr("Destination: %1").arg(QString::fromStdString(result.value())));
  });
  refresh();
}
} // namespace tb::ui

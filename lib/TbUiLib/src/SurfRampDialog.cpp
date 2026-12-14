#include "ui/SurfRampDialog.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QTimer>
#include <QVBoxLayout>

#include "mdl/Map.h"
#include "ui/MapDocument.h"
#include "ui/SurfRampTool.h"

#include <algorithm>

namespace tb::ui
{
SurfRampDialog::SurfRampDialog(MapDocument& document, SurfRampTool& tool, QWidget* parent)
  : QDialog{parent, Qt::Tool}
  , m_document{document}
  , m_tool{tool}
{
  setObjectName("surfRampBuilder");
  setWindowTitle(tr("Surf Ramp Builder"));
  setWindowModality(Qt::NonModal);
  setAttribute(Qt::WA_DeleteOnClose);
  setMinimumWidth(480);
  auto* outer = new QVBoxLayout{this};
  auto* scroll = new QScrollArea{this};
  scroll->setWidgetResizable(true);
  scroll->setFrameShape(QFrame::NoFrame);
  auto* body = new QWidget{scroll};
  scroll->setWidget(body);
  outer->addWidget(scroll, 1);
  auto* layout = new QVBoxLayout{body};
  auto* intro = new QLabel{
    tr(
      "Extend the selected end face into a solid ramp.\n"
      "Steer, climb and bank the next section, then add another or build the whole "
      "route."),
    this};
  intro->setWordWrap(true);
  layout->addWidget(intro);

  m_sectionLabel = new QLabel{this};
  auto titleFont = m_sectionLabel->font();
  titleFont.setBold(true);
  m_sectionLabel->setFont(titleFont);
  layout->addWidget(m_sectionLabel);
  const auto spin = [&](
                      const char* name,
                      const double min,
                      const double max,
                      const double value,
                      const QString& suffix) {
    auto* box = new QDoubleSpinBox{this};
    box->setObjectName(name);
    box->setRange(min, max);
    box->setDecimals(2);
    box->setValue(value);
    box->setSuffix(suffix);
    box->setKeyboardTracking(false);
    return box;
  };
  m_length = spin("surfRampLength", 1, 32768, 512, tr(" units"));
  m_length->setSingleStep(32);
  m_step = spin("surfRampAngleStep", 0.1, 360, 45, tr("°"));
  m_step->setToolTip(tr(
    "Preset magnitude used by the steering, slope and bank buttons. Custom values are "
    "allowed."));
  auto* lengths = new QFormLayout{};
  lengths->addRow(tr("Section arc length"), m_length);
  lengths->addRow(tr("Button angle"), m_step);
  layout->addLayout(lengths);

  auto* direction = new QGroupBox{tr("Next section — direction and slope"), this};
  auto* grid = new QGridLayout{direction};
  m_yaw = spin("surfRampYaw", -360, 360, 0, tr("°"));
  m_pitch = spin("surfRampPitch", -360, 360, 0, tr("°"));
  m_bank = spin("surfRampBank", -360, 360, 0, tr("°"));
  const auto button = [&](
                        const QString& text,
                        const char* name,
                        QGridLayout* into,
                        const int row,
                        const int column,
                        const auto& action) {
    auto* b = new QPushButton{text, this};
    b->setObjectName(name);
    b->setAutoDefault(false);
    b->setMinimumHeight(38);
    connect(b, &QPushButton::clicked, this, action);
    into->addWidget(b, row, column);
    return b;
  };
  button(tr("↶ Left"), "surfRampLeft", grid, 0, 0, [this] {
    m_yaw->setValue(m_step->value());
  });
  button(
    tr("↑ Straight"), "surfRampStraight", grid, 0, 1, [this] { m_yaw->setValue(0); });
  button(tr("Right ↷"), "surfRampRight", grid, 0, 2, [this] {
    m_yaw->setValue(-m_step->value());
  });
  button(tr("↓ Down"), "surfRampDown", grid, 1, 0, [this] {
    m_pitch->setValue(-m_step->value());
  });
  button(
    tr("Keep slope"), "surfRampKeepSlope", grid, 1, 1, [this] { m_pitch->setValue(0); });
  button(
    tr("↑ Up"), "surfRampUp", grid, 1, 2, [this] { m_pitch->setValue(m_step->value()); });
  grid->addWidget(new QLabel{tr("Turn change"), this}, 2, 0);
  grid->addWidget(m_yaw, 2, 1, 1, 2);
  grid->addWidget(new QLabel{tr("Incline change"), this}, 3, 0);
  grid->addWidget(m_pitch, 3, 1, 1, 2);
  m_yaw->setToolTip(tr(
    "Relative heading change about world up. Positive turns left; larger/custom bends "
    "are supported when they do not fold or overlap."));
  m_pitch->setToolTip(tr(
    "Relative incline change. Positive climbs. Combined turn/incline follows a "
    "constant-curvature arc or helix."));
  layout->addWidget(direction);

  auto* bank = new QGroupBox{tr("Bank — smooth twist of the cross-section"), this};
  auto* bankGrid = new QGridLayout{bank};
  button(tr("↶ Bank left"), "surfRampBankLeft", bankGrid, 0, 0, [this] {
    m_bank->setValue(-m_step->value());
  });
  button(
    tr("Keep bank"), "surfRampKeepBank", bankGrid, 0, 1, [this] { m_bank->setValue(0); });
  button(tr("Bank right ↷"), "surfRampBankRight", bankGrid, 0, 2, [this] {
    m_bank->setValue(m_step->value());
  });
  bankGrid->addWidget(new QLabel{tr("Bank change"), this}, 1, 0);
  bankGrid->addWidget(m_bank, 1, 1, 1, 2);
  m_bank->setToolTip(tr(
    "Relative roll around travel, eased at both ends. Zero preserves the incoming "
    "cross-section's bank; it does not flatten it."));
  layout->addWidget(bank);

  auto* quality = new QGroupBox{tr("Geometry and surface"), this};
  auto* qualityLayout = new QFormLayout{quality};
  m_span = spin("surfRampSpan", 1, 4096, 256, tr(" units"));
  m_resolution = spin("surfRampResolution", 0.5, 45, 5, tr("°"));
  qualityLayout->addRow(tr("Maximum segment length"), m_span);
  qualityLayout->addRow(tr("Maximum angular step"), m_resolution);
  m_integer = new QCheckBox{tr("Round generated vertices to whole units"), this};
  m_integer->setObjectName("surfRampInteger");
  m_integer->setToolTip(tr(
    "Not recommended for curved, inclined or banked ramps. Each new vertex moves by "
    "up to about 0.9 units on its own, so neighbouring segments meet at uneven "
    "angles; in simulated Source collision this caused dead stops at seams. Shared "
    "vertices are rounded once and the original attachment stays exact. Warped, "
    "collapsed or mismatched rounded caps refuse instead of leaving cracks."));
  qualityLayout->addRow(m_integer);
  auto* wire = new QCheckBox{tr("Show construction wireframe"), this};
  wire->setObjectName("surfRampWireframe");
  wire->setChecked(tool.wireframe());
  qualityLayout->addRow(wire);
  m_keepMaterials = new QCheckBox{tr("Keep each side’s original material"), this};
  m_keepMaterials->setObjectName("surfRampKeepMaterials");
  m_keepMaterials->setChecked(true);
  m_keepMaterials->setToolTip(tr(
    "Extend the materials around the selected end face. "
    "Only hidden joins get tools/toolsnodraw. Uncheck to use one material instead."));
  qualityLayout->addRow(m_keepMaterials);
  m_pinstripe = new QCheckBox{tr("Pinstripe — follow the bend"), this};
  m_pinstripe->setObjectName("surfRampPinstripe");
  m_pinstripe->setToolTip(tr(
    "Continue each side's existing texture placement around the bend. "
    "Align the stripes on the original ramp before building."));
  qualityLayout->addRow(m_pinstripe);
  m_material = new QLineEdit{QString::fromStdString(tool.material()), this};
  m_material->setObjectName("surfRampMaterial");
  m_material->setEnabled(false);
  qualityLayout->addRow(tr("Override material"), m_material);
  auto* useCurrent = new QPushButton{tr("Use current texture picker material"), this};
  useCurrent->setAutoDefault(false);
  qualityLayout->addRow(useCurrent);
  connect(useCurrent, &QPushButton::clicked, this, [this] {
    if (!m_retired)
    {
      m_keepMaterials->setChecked(false);
      m_material->setText(QString::fromStdString(m_document.map().currentMaterialName()));
    }
  });
  connect(wire, &QCheckBox::toggled, this, [this](const bool on) {
    if (!m_retired)
    {
      m_tool.setWireframe(on);
    }
  });
  layout->addWidget(quality);

  auto* steps = new QHBoxLayout{};
  m_back = new QPushButton{tr("← Back / remove last section"), this};
  m_back->setObjectName("surfRampBack");
  m_back->setAutoDefault(false);
  m_next = new QPushButton{tr("Add next section →"), this};
  m_next->setObjectName("surfRampNext");
  m_next->setAutoDefault(false);
  steps->addWidget(m_back);
  steps->addWidget(m_next);
  // Keep construction navigation reachable without scrolling through quality.
  outer->addLayout(steps);
  m_status = new QLabel{this};
  m_status->setObjectName("surfRampStatus");
  m_status->setTextFormat(Qt::PlainText);
  m_status->setWordWrap(true);
  m_status->setMinimumHeight(fontMetrics().height() * 2 + 8);
  outer->addWidget(m_status);
  auto* note = new QLabel{
    tr(
      "Preview only until Build Ramp; the complete route is one undo step.\n"
      "Native brushes approximate the curve with facets. Compile and play-test "
      "collision."),
    this};
  note->setWordWrap(true);
  outer->addWidget(note);
  auto* buttons = new QDialogButtonBox{QDialogButtonBox::Cancel, this};
  m_build = buttons->addButton(tr("Build Ramp"), QDialogButtonBox::AcceptRole);
  m_build->setObjectName("surfRampBuild");
  m_build->setAutoDefault(false);
  outer->addWidget(buttons);
  connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
  connect(m_build, &QPushButton::clicked, this, [this] {
    if (apply() && m_tool.build())
    {
      accept();
    }
    else
    {
      updateStatus();
    }
  });

  m_rebuild = new QTimer{this};
  m_rebuild->setSingleShot(true);
  m_rebuild->setInterval(75);
  connect(m_rebuild, &QTimer::timeout, this, [this] { apply(); });
  m_statusTimer = new QTimer{this};
  m_statusTimer->setInterval(200);
  connect(m_statusTimer, &QTimer::timeout, this, &SurfRampDialog::updateStatus);
  m_statusTimer->start();
  for (auto* s : {m_length, m_yaw, m_pitch, m_bank, m_span, m_resolution})
  {
    connect(s, &QDoubleSpinBox::valueChanged, this, [this] { schedule(); });
  }
  connect(m_integer, &QCheckBox::toggled, this, [this] { schedule(); });
  connect(m_keepMaterials, &QCheckBox::toggled, this, [this](const bool keep) {
    m_material->setEnabled(!keep);
    schedule();
  });
  connect(m_pinstripe, &QCheckBox::toggled, this, [this] { schedule(); });
  connect(m_material, &QLineEdit::textChanged, this, [this] { schedule(); });
  connect(m_next, &QPushButton::clicked, this, [this] {
    if (!apply() || m_sections.size() >= mdl::SurfRampOptions::maxSections)
    {
      return;
    }
    m_sections.push_back(mdl::SurfRampSection{.length = m_sections.back().length});
    loadCurrent();
    schedule();
  });
  connect(m_back, &QPushButton::clicked, this, [this] {
    if (m_sections.size() <= 1)
    {
      return;
    }
    m_sections.pop_back();
    loadCurrent();
    schedule();
  });
  // Deactivation can originate in viewport input delivery inside paintGL. Own
  // and queue this UI operation; never close/resize the popup from that stack.
  connect(this, &QDialog::finished, this, [this] {
    m_retired = true;
    m_rebuild->stop();
    m_statusTimer->stop();
    m_connection.disconnect();
  });
  m_connection += tool.toolDeactivatedNotifier.connect([this](auto&) {
    QTimer::singleShot(0, this, [this] {
      if (!m_retired)
      {
        reject();
      }
    });
  });
  apply();
  resize(520, std::min(840, screen()->availableGeometry().height() - 60));
}
SurfRampDialog::~SurfRampDialog() = default;
void SurfRampDialog::schedule()
{
  if (m_retired)
  {
    return;
  }
  m_build->setEnabled(false);
  m_next->setEnabled(false);
  m_rebuild->start();
}
bool SurfRampDialog::apply()
{
  if (m_retired)
  {
    return false;
  }
  m_rebuild->stop();
  m_sections.back() = {
    m_length->value(), m_yaw->value(), m_pitch->value(), m_bank->value()};
  auto options = mdl::SurfRampOptions{};
  options.maxSegmentLength = m_span->value();
  options.maxAngle = m_resolution->value();
  options.snapToIntegers = m_integer->isChecked();
  options.keepProfileMaterials = m_keepMaterials->isChecked();
  options.pinstripe = m_pinstripe->isChecked();
  const auto ok =
    m_tool.setPlan(m_sections, options, m_material->text().trimmed().toStdString());
  updateStatus();
  return ok;
}
void SurfRampDialog::loadCurrent()
{
  const auto& s = m_sections.back();
  const auto a = QSignalBlocker{m_length};
  const auto b = QSignalBlocker{m_yaw};
  const auto c = QSignalBlocker{m_pitch};
  const auto d = QSignalBlocker{m_bank};
  m_length->setValue(s.length);
  m_yaw->setValue(s.yaw);
  m_pitch->setValue(s.pitch);
  m_bank->setValue(s.bank);
}
void SurfRampDialog::updateStatus()
{
  if (m_retired)
  {
    return;
  }
  m_sectionLabel->setText(tr("Section %1 of %2 — editing the last section")
                            .arg(m_sections.size())
                            .arg(m_sections.size()));
  m_back->setEnabled(m_sections.size() > 1);
  const auto ready = !m_rebuild->isActive() && m_tool.canBuild();
  m_build->setEnabled(ready);
  m_next->setEnabled(ready && m_sections.size() < mdl::SurfRampOptions::maxSections);
  m_status->setText(
    ready                   ? tr(
                                "Preview: %1 sections, %2 native convex brushes. Attachment and shared "
                                "caps validated.")
                                .arg(m_sections.size())
                                .arg(m_tool.brushCount())
    : m_rebuild->isActive() ? tr("Updating preview…")
                            : QString::fromStdString(m_tool.error()));
}
} // namespace tb::ui

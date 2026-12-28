#include "ui/SurfRampDialog.h"

#include <QAbstractButton>
#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QPushButton>
#include <QSlider>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <tuple>
#include <utility>

namespace tb::ui
{
namespace
{
constexpr auto sizes = std::array{256, 512, 1024, 2048, 4096};
constexpr auto iconSize = 40;

// Button groups give IDs below zero a meaning of their own, so a turn can't be one.
constexpr int turnId(const int turn)
{
  return turn + mdl::SurfRampPiece::maxTurn;
}
constexpr int turnOfId(const int id)
{
  return id - mdl::SurfRampPiece::maxTurn;
}

// The way the ramp goes, seen from above.
QIcon turnIcon(const int turn, const QPalette& palette)
{
  constexpr auto scale = 2;
  const auto draw = [&](const QColor& color) {
    auto pixmap = QPixmap{iconSize * scale, iconSize * scale};
    pixmap.setDevicePixelRatio(scale);
    pixmap.fill(Qt::transparent);

    const auto angle = double(turn) * std::numbers::pi / 4.0;
    const auto radius = std::abs(turn) == 2 ? 16.0 : 28.0;
    auto position = QPointF{iconSize / 2.0 + 5.0 * turn, iconSize - 6.0};
    auto path = QPainterPath{position};
    constexpr auto steps = 16;
    for (int i = 1; i <= steps; ++i)
    {
      const auto heading = angle * (double(i) - 0.5) / double(steps);
      const auto step =
        (turn == 0 ? iconSize - 14.0 : radius * std::abs(angle)) / double(steps);
      position += QPointF{-std::sin(heading), -std::cos(heading)} * step;
      path.lineTo(position);
    }

    auto painter = QPainter{&pixmap};
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen{color, 5.0, Qt::SolidLine, Qt::FlatCap, Qt::RoundJoin});
    painter.drawPath(path);
    const auto forward = QPointF{-std::sin(angle), -std::cos(angle)};
    const auto side = QPointF{-forward.y(), forward.x()};
    painter.setPen(Qt::NoPen);
    painter.setBrush(color);
    painter.drawPolygon(
      QPolygonF{
        {position + forward * 7.0,
         position - forward * 1.0 + side * 7.0,
         position - forward * 1.0 - side * 7.0}});
    return pixmap;
  };
  auto icon = QIcon{};
  icon.addPixmap(draw(palette.color(QPalette::Active, QPalette::ButtonText)));
  icon.addPixmap(
    draw(palette.color(QPalette::Active, QPalette::HighlightedText)),
    QIcon::Normal,
    QIcon::On);
  icon.addPixmap(
    draw(palette.color(QPalette::Disabled, QPalette::ButtonText)), QIcon::Disabled);
  return icon;
}

QString slopeText(const int level)
{
  if (level == 0)
  {
    return SurfRampDialog::tr("Level");
  }
  const auto degrees = int(std::lround(
    std::atan(std::abs(mdl::surfRampSlope(level))) * 180.0 / std::numbers::pi));
  return (level > 0 ? SurfRampDialog::tr("Up %1°") : SurfRampDialog::tr("Down %1°"))
    .arg(degrees);
}

QString bankText(const int level)
{
  if (level == 0)
  {
    return SurfRampDialog::tr("Upright");
  }
  const auto degrees = int(std::lround(std::abs(mdl::surfRampBank(level))));
  return (level > 0 ? SurfRampDialog::tr("Right %1°") : SurfRampDialog::tr("Left %1°"))
    .arg(degrees);
}

// Wide enough for every text it can show, so that the window keeps its size.
void fitLevelTexts(QLabel& label, const int levels, QString (*text)(int))
{
  auto width = 0;
  for (int level = -levels; level <= levels; ++level)
  {
    width = std::max(width, label.fontMetrics().horizontalAdvance(text(level)));
  }
  label.setFixedWidth(width + 8);
}
} // namespace

SurfRampDialog::SurfRampDialog(
  SurfRampTool& tool, ChooseMaterial chooseMaterial, QWidget* parent)
  : QDialog{parent, Qt::Tool}
  , m_tool{tool}
  , m_chooseMaterial{std::move(chooseMaterial)}
{
  setObjectName("surfRampBuilder");
  setWindowTitle(tr("Surf Ramp Builder"));
  setWindowModality(Qt::NonModal);
  setAttribute(Qt::WA_DeleteOnClose);

  const auto button = [&](const QString& text, const char* name, const auto& action) {
    auto* result = new QPushButton{text, this};
    result->setObjectName(name);
    result->setAutoDefault(false);
    connect(result, &QPushButton::clicked, this, action);
    return result;
  };

  auto* layout = new QVBoxLayout{this};
  layout->setSizeConstraint(QLayout::SetFixedSize);

  m_title = new QLabel{this};
  m_title->setObjectName("surfRampTitle");
  auto titleFont = m_title->font();
  titleFont.setBold(true);
  m_title->setFont(titleFont);
  layout->addWidget(m_title);
  layout->addWidget(createPieceControls());

  m_remove = button(tr("Remove Piece"), "surfRampBack", [this] {
    edit([](auto& plan) { plan.pieces.pop_back(); });
  });
  m_add = button(tr("Add Piece"), "surfRampNext", [this] {
    edit([](auto& plan) {
      // Go on like the last piece, but do not run in circles.
      auto next = plan.pieces.back();
      next.turn = 0;
      plan.pieces.push_back(next);
    });
  });
  m_add->setToolTip(tr("Keep this piece and go on with the next one (Enter)"));
  m_add->setDefault(true);
  auto* pieces = new QHBoxLayout{};
  pieces->addWidget(m_remove);
  pieces->addWidget(m_add, 1);
  layout->addLayout(pieces);

  m_status = new QLabel{this};
  m_status->setObjectName("surfRampStatus");
  m_status->setTextFormat(Qt::PlainText);
  m_status->setWordWrap(true);
  // The text must not decide the size of the window: it would jump with every message.
  m_status->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
  m_status->setFixedHeight(fontMetrics().lineSpacing() * 3);
  m_status->setAlignment(Qt::AlignLeft | Qt::AlignTop);
  layout->addWidget(m_status);
  // Takes the place of Add Piece while there is nothing to add to.
  m_continue = button(tr("Continue Ramp"), "surfRampContinue", [this] {
    if (!m_tool.resume())
    {
      m_status->setText(tr(
        "The ramp these pieces belong to is gone. Close this and select another end."));
    }
  });
  pieces->addWidget(m_continue, 1);

  layout->addWidget(createOptions());

  m_startOver =
    button(tr("Start Over"), "surfRampStartOver", [this] { m_tool.startOver(); });
  auto* close = button(tr("Close"), "surfRampClose", [this] { reject(); });
  close->setToolTip(tr("Your pieces are kept. Open the builder again to go on."));
  m_build = button(tr("Build Ramp"), "surfRampBuild", [this] {
    if (m_tool.build())
    {
      accept();
    }
  });
  m_build->setToolTip(tr("Turn the preview into brushes, as one undo step"));
  auto* footer = new QHBoxLayout{};
  footer->addWidget(m_startOver);
  footer->addStretch(1);
  footer->addWidget(close);
  footer->addWidget(m_build);
  layout->addLayout(footer);

  m_pulse = new QTimer{this};
  m_pulse->setInterval(40);
  connect(m_pulse, &QTimer::timeout, this, &SurfRampDialog::pulse);
  m_time.start();
  m_pulse->start();

  // Deactivation can originate in viewport input delivery inside paintGL. Own
  // and queue this UI operation; never close/resize the popup from that stack.
  connect(this, &QDialog::finished, this, [this] {
    m_retired = true;
    m_pulse->stop();
    m_connection.disconnect();
  });
  m_connection += tool.previewDidChangeNotifier.connect(
    [this] { QTimer::singleShot(0, this, [this] { updateControls(); }); });
  m_connection += tool.toolDeactivatedNotifier.connect([this](auto&) {
    QTimer::singleShot(0, this, [this] {
      if (!m_retired)
      {
        reject();
      }
    });
  });
  updateControls();
}

SurfRampDialog::~SurfRampDialog() = default;

QWidget* SurfRampDialog::createPieceControls()
{
  auto* controls = new QWidget{this};
  // What is chosen has to be clear at a glance.
  controls->setStyleSheet(
    "QToolButton:checked { background-color: palette(highlight); "
    "color: palette(highlighted-text); border: 1px solid palette(highlight); "
    "border-radius: 3px; }");
  auto* form = new QFormLayout{controls};
  form->setContentsMargins(0, 0, 0, 0);

  const auto group = [&](const auto& setup) {
    auto* result = new QButtonGroup{this};
    auto* row = new QHBoxLayout{};
    row->setSpacing(4);
    setup(*result, *row);
    return std::pair{result, row};
  };
  const auto choice =
    [&](QButtonGroup& buttons, QHBoxLayout& row, const int id, const QString& name) {
      auto* result = new QToolButton{controls};
      result->setObjectName(name);
      result->setCheckable(true);
      result->setMinimumSize(iconSize + 16, 28);
      result->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
      buttons.addButton(result, id);
      row.addWidget(result);
      return result;
    };

  QHBoxLayout* turns = nullptr;
  std::tie(m_turn, turns) = group([&](auto& buttons, auto& row) {
    for (int turn = mdl::SurfRampPiece::maxTurn; turn >= -mdl::SurfRampPiece::maxTurn;
         --turn)
    {
      auto* result =
        choice(buttons, row, turnId(turn), QString{"surfRampTurn%1"}.arg(turn));
      result->setIcon(turnIcon(turn, palette()));
      result->setIconSize({iconSize, iconSize});
      result->setToolTip(
        turn == 0  ? tr("Straight ahead")
        : turn > 0 ? tr("%1° to the left").arg(45 * turn)
                   : tr("%1° to the right").arg(-45 * turn));
    }
  });
  form->addRow(turns);

  QHBoxLayout* lengths = nullptr;
  std::tie(m_size, lengths) = group([&](auto& buttons, auto& row) {
    for (const auto size : sizes)
    {
      auto* result = choice(buttons, row, size, QString{"surfRampSize%1"}.arg(size));
      result->setText(QString::number(size));
      result->setToolTip(tr("The length of a straight piece, or the radius of a turn"));
    }
  });
  form->addRow(tr("Size"), lengths);

  const auto slider = [&](const char* name, const int levels, QLabel*& text) {
    auto* result = new QSlider{Qt::Horizontal, this};
    result->setObjectName(name);
    result->setRange(-levels, levels);
    result->setPageStep(1);
    result->setTickInterval(1);
    result->setTickPosition(QSlider::TicksBelow);
    result->setMinimumWidth(190);
    text = new QLabel{this};
    text->setObjectName(QString{name} + "Text");
    auto* row = new QHBoxLayout{};
    row->addWidget(result, 1);
    row->addWidget(text);
    return std::pair{result, row};
  };
  auto [slope, slopeRow] =
    slider("surfRampSlope", mdl::SurfRampPiece::maxSlope, m_slopeText);
  m_slope = slope;
  fitLevelTexts(*m_slopeText, mdl::SurfRampPiece::maxSlope, slopeText);
  m_slope->setToolTip(tr("How steep the ramp is at the end of this piece"));
  form->addRow(tr("Slope"), slopeRow);
  auto [bank, bankRow] = slider("surfRampBank", mdl::SurfRampPiece::maxBank, m_bankText);
  m_bank = bank;
  fitLevelTexts(*m_bankText, mdl::SurfRampPiece::maxBank, bankText);
  m_bank->setToolTip(tr("How far the ramp leans over at the end of this piece"));
  form->addRow(tr("Bank"), bankRow);

  connect(m_turn, &QButtonGroup::idClicked, this, [this](const int id) {
    editPiece([&](auto& piece) { piece.turn = turnOfId(id); });
  });
  connect(m_size, &QButtonGroup::idClicked, this, [this](const int size) {
    editPiece([&](auto& piece) { piece.size = size; });
  });
  connect(m_slope, &QSlider::valueChanged, this, [this](const int level) {
    editPiece([&](auto& piece) { piece.slope = level; });
  });
  connect(m_bank, &QSlider::valueChanged, this, [this](const int level) {
    editPiece([&](auto& piece) { piece.bank = level; });
  });
  return controls;
}

QWidget* SurfRampDialog::createOptions()
{
  auto* result = new QWidget{this};
  auto* layout = new QVBoxLayout{result};
  layout->setContentsMargins(0, 0, 0, 0);

  auto* toggle = new QToolButton{result};
  toggle->setObjectName("surfRampOptions");
  toggle->setText(tr("Look"));
  toggle->setCheckable(true);
  toggle->setAutoRaise(true);
  toggle->setArrowType(Qt::RightArrow);
  toggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
  layout->addWidget(toggle);

  auto* options = new QWidget{result};
  auto* optionsLayout = new QVBoxLayout{options};
  optionsLayout->setContentsMargins(20, 0, 0, 0);
  m_keepMaterials = new QCheckBox{tr("Continue the materials of the ramp"), options};
  m_keepMaterials->setObjectName("surfRampKeepMaterials");
  m_material = new QPushButton{options};
  m_material->setObjectName("surfRampMaterial");
  m_material->setAutoDefault(false);
  m_material->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
  m_pinstripe = new QCheckBox{tr("Bend textures along with the ramp"), options};
  m_pinstripe->setObjectName("surfRampPinstripe");
  m_pinstripe->setToolTip(tr("Keeps stripes parallel to the edges of the ramp"));
  auto* wireframe = new QCheckBox{tr("Show brush edges in the preview"), options};
  wireframe->setObjectName("surfRampWireframe");
  wireframe->setChecked(m_tool.wireframe());
  optionsLayout->addWidget(m_keepMaterials);
  optionsLayout->addWidget(m_material);
  optionsLayout->addWidget(m_pinstripe);
  optionsLayout->addWidget(wireframe);
  options->hide();
  layout->addWidget(options);

  connect(toggle, &QToolButton::toggled, this, [toggle, options](const bool open) {
    toggle->setArrowType(open ? Qt::DownArrow : Qt::RightArrow);
    options->setVisible(open);
  });
  connect(m_keepMaterials, &QCheckBox::toggled, this, [this](const bool keep) {
    edit([&](auto& plan) { plan.options.keepProfileMaterials = keep; });
  });
  connect(m_pinstripe, &QCheckBox::toggled, this, [this](const bool bend) {
    edit([&](auto& plan) { plan.options.pinstripe = bend; });
  });
  connect(m_material, &QPushButton::clicked, this, [this] {
    // The dialog runs its own event loop, in which this may be closed.
    const auto self = QPointer{this};
    const auto material = m_chooseMaterial(m_tool.plan().material);
    if (material && self && !m_retired)
    {
      edit([&](auto& plan) { plan.material = *material; });
    }
  });
  connect(wireframe, &QCheckBox::toggled, this, [this](const bool show) {
    if (!m_retired)
    {
      m_tool.setWireframe(show);
    }
  });
  return result;
}

void SurfRampDialog::edit(const std::function<void(SurfRampTool::Plan&)>& change)
{
  if (!m_updating && !m_retired && m_tool.fresh())
  {
    auto plan = m_tool.plan();
    change(plan);
    m_tool.setPlan(std::move(plan));
    updateControls();
  }
}

void SurfRampDialog::editPiece(const std::function<void(mdl::SurfRampPiece&)>& change)
{
  edit([&](auto& plan) { change(plan.pieces.back()); });
}

void SurfRampDialog::updateControls()
{
  if (m_retired || m_tool.plan().pieces.empty())
  {
    return;
  }
  m_updating = true;
  const auto& plan = m_tool.plan();
  const auto& piece = plan.pieces.back();
  m_title->setText(
    m_tool.endFaceCount() > 1
      ? tr("Piece %1 · %2 end faces").arg(plan.pieces.size()).arg(m_tool.endFaceCount())
      : tr("Piece %1").arg(plan.pieces.size()));
  if (auto* turn = m_turn->button(turnId(piece.turn)))
  {
    turn->setChecked(true);
  }
  if (auto* size = m_size->button(piece.size))
  {
    size->setChecked(true);
  }
  m_slope->setValue(piece.slope);
  m_slopeText->setText(slopeText(piece.slope));
  m_bank->setValue(piece.bank);
  m_bankText->setText(bankText(piece.bank));
  m_keepMaterials->setChecked(plan.options.keepProfileMaterials);
  m_material->setEnabled(!plan.options.keepProfileMaterials);
  const auto material = QString::fromStdString(plan.material);
  m_material->setText(m_material->fontMetrics().elidedText(
    material, Qt::ElideMiddle, m_keepMaterials->sizeHint().width()));
  m_material->setToolTip(
    tr("The material for all sides of the new pieces: %1").arg(material));
  m_pinstripe->setChecked(plan.options.pinstripe);
  m_updating = false;
  updateStatus();
}

void SurfRampDialog::updateStatus()
{
  const auto count = m_tool.plan().pieces.size();
  const auto fresh = m_tool.fresh();
  const auto ready = m_tool.canBuild();
  m_build->setEnabled(ready);
  m_add->setEnabled(ready && count < mdl::SurfRampOptions::maxPieces);
  m_remove->setEnabled(fresh && count > 1);
  m_startOver->setEnabled(fresh);
  m_add->setVisible(fresh);
  m_continue->setVisible(!fresh);
  (fresh ? m_add : m_continue)->setDefault(true);
  m_status->setText(
    !ready             ? QString::fromStdString(m_tool.error())
    : m_tool.widened() ? tr("A turn was too tight for this ramp and is wider now.")
    : m_tool.resumed() ? tr("You can go on where you left off.")
                       : tr("Shape the glowing piece, then add another or build."));
}

void SurfRampDialog::pulse()
{
  // The map can change without the preview noticing.
  if (m_tool.canBuild() != m_build->isEnabled())
  {
    updateStatus();
  }
  // Do not keep the views busy behind another application.
  if (QApplication::applicationState() == Qt::ApplicationActive)
  {
    constexpr auto period = 1800.0;
    const auto phase = double(m_time.elapsed()) / period * 2.0 * std::numbers::pi;
    m_tool.setGlow(float(0.5 - 0.5 * std::cos(phase)));
  }
}
} // namespace tb::ui

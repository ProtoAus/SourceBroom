#pragma once

#include <QDialog>
#include <QElapsedTimer>

#include "base/NotifierConnection.h"
#include "ui/SurfRampTool.h"

#include <functional>
#include <optional>
#include <string>

class QButtonGroup;
class QCheckBox;
class QLabel;
class QPushButton;
class QSlider;
class QTimer;

namespace tb::ui
{

/**
 * Builds a ramp piece by piece. The controls always show the last piece, which pulsates
 * in the map views. The tool owns the plan, so nothing is lost when this is closed.
 */
class SurfRampDialog : public QDialog
{
  Q_OBJECT

public:
  // Asks for a material, given the current one.
  using ChooseMaterial = std::function<std::optional<std::string>(const std::string&)>;

private:
  SurfRampTool& m_tool;
  ChooseMaterial m_chooseMaterial;
  QLabel* m_title = nullptr;
  QButtonGroup* m_turn = nullptr;
  QButtonGroup* m_size = nullptr;
  QSlider* m_slope = nullptr;
  QLabel* m_slopeText = nullptr;
  QSlider* m_bank = nullptr;
  QLabel* m_bankText = nullptr;
  QCheckBox* m_keepMaterials = nullptr;
  QPushButton* m_material = nullptr;
  QCheckBox* m_pinstripe = nullptr;
  QLabel* m_status = nullptr;
  QPushButton* m_continue = nullptr;
  QPushButton* m_remove = nullptr;
  QPushButton* m_add = nullptr;
  QPushButton* m_startOver = nullptr;
  QPushButton* m_build = nullptr;
  QTimer* m_pulse = nullptr;
  QElapsedTimer m_time;
  NotifierConnection m_connection;
  bool m_updating = false;
  bool m_retired = false;

public:
  SurfRampDialog(
    SurfRampTool& tool, ChooseMaterial chooseMaterial, QWidget* parent = nullptr);
  ~SurfRampDialog() override;

private:
  QWidget* createPieceControls();
  QWidget* createOptions();
  void edit(const std::function<void(SurfRampTool::Plan&)>& change);
  void editPiece(const std::function<void(mdl::SurfRampPiece&)>& change);
  void updateControls();
  void updateStatus();
  void pulse();
};
} // namespace tb::ui

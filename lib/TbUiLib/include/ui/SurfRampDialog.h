#pragma once

#include <QDialog>

#include "base/NotifierConnection.h"
#include "mdl/SurfRamp.h"

#include <vector>

class QCheckBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTimer;

namespace tb::ui
{
class MapDocument;
class SurfRampTool;

class SurfRampDialog : public QDialog
{
  Q_OBJECT

  MapDocument& m_document;
  SurfRampTool& m_tool;
  std::vector<mdl::SurfRampSection> m_sections{{}};
  QDoubleSpinBox* m_length = nullptr;
  QDoubleSpinBox* m_yaw = nullptr;
  QDoubleSpinBox* m_pitch = nullptr;
  QDoubleSpinBox* m_bank = nullptr;
  QDoubleSpinBox* m_step = nullptr;
  QDoubleSpinBox* m_span = nullptr;
  QDoubleSpinBox* m_resolution = nullptr;
  QCheckBox* m_integer = nullptr;
  QCheckBox* m_keepMaterials = nullptr;
  QCheckBox* m_pinstripe = nullptr;
  QLineEdit* m_material = nullptr;
  QLabel* m_status = nullptr;
  QLabel* m_sectionLabel = nullptr;
  QPushButton* m_next = nullptr;
  QPushButton* m_back = nullptr;
  QPushButton* m_build = nullptr;
  QTimer* m_rebuild = nullptr;
  QTimer* m_statusTimer = nullptr;
  NotifierConnection m_connection;
  bool m_retired = false;

public:
  SurfRampDialog(MapDocument& document, SurfRampTool& tool, QWidget* parent = nullptr);
  ~SurfRampDialog() override;

private:
  void schedule();
  bool apply();
  void loadCurrent();
  void updateStatus();
};
} // namespace tb::ui

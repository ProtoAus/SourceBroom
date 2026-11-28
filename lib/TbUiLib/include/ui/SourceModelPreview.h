/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <QPointF>

#include "base/NotifierConnection.h"
#include "mdl/ModelSpecification.h"
#include "ui/RenderView.h"
class QTimer;
namespace tb::mdl
{
class EntityModelManager;
}
namespace tb::ui
{
class MapDocument;
class SourceModelPreview : public RenderView
{
  Q_OBJECT
  MapDocument& m_document;
  mdl::EntityModelManager* m_alternateManager = nullptr;
  mdl::ModelSpecification m_spec;
  QTimer* m_timer = nullptr;
  NotifierConnection m_connections;
  QString m_description;
  double m_placementYaw = 0.0;
  float m_yaw = -30.0f;
  float m_pitch = 20.0f;
  float m_zoom = 1.0f;
  QPointF m_last;
  bool m_dragging = false;

public:
  SourceModelPreview(
    AppController& appController, MapDocument& document, QWidget* parent);
  // Borrowed manager: the owner must detach before destruction/remount.
  void setModelManager(mdl::EntityModelManager* manager);
  void setModel(const mdl::ModelSpecification& specification);
  bool ready() const;
  QString description() const;
  void resetView();
  void setPlacementYaw(double yaw);
  double placementYaw() const;
signals:
  void modelStateChanged();

protected:
  void mousePressEvent(QMouseEvent* event) override;
  void mouseMoveEvent(QMouseEvent* event) override;
  void mouseReleaseEvent(QMouseEvent* event) override;
  void wheelEvent(QWheelEvent* event) override;
  void showEvent(QShowEvent* event) override;
  void hideEvent(QHideEvent* event) override;

private:
  mdl::EntityModelManager& modelManager() const;
  void refresh();
  bool shouldRenderFocusIndicator() const override { return false; }
  void renderContents(gl::Gl& gl) override;
  void processEvent(const KeyEvent&) override {}
  void processEvent(const MouseEvent&) override {}
  void processEvent(const GestureEvent&) override {}
  void processEvent(const ScrollEvent&) override {}
  void processEvent(const CancelEvent&) override {}
};
} // namespace tb::ui

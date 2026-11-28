/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "ui/SourceModelPreview.h"

#include <QMouseEvent>
#include <QTimer>
#include <QWheelEvent>

#include "base/PreferenceManager.h"
#include "gl/ActiveShader.h"
#include "gl/GlInterface.h"
#include "gl/MaterialIndexRangeRenderer.h"
#include "gl/MaterialRenderFunc.h"
#include "gl/Shader.h"
#include "gl/Shaders.h"
#include "mdl/EntityModel.h"
#include "mdl/EntityModelManager.h"
#include "mdl/Map.h"
#include "mdl/Map_SourceProps.h"
#include "prefs/Preferences.h"
#include "render/Transformation.h"
#include "ui/MapDocument.h"

#include "vm/mat_ext.h"
#include "vm/quat.h"

#include <algorithm>
#include <cmath>

namespace tb::ui
{
SourceModelPreview::SourceModelPreview(
  AppController& appController, MapDocument& document, QWidget* parent)
  : RenderView{appController, parent}
  , m_document{document}
{
  setObjectName("sourceModelPreview");
  setAccessibleName(tr("Source model preview. Drag to orbit, wheel to zoom."));
  setMinimumSize(260, 220);
  m_timer = new QTimer{this};
  m_timer->setInterval(100);
  connect(m_timer, &QTimer::timeout, this, &SourceModelPreview::refresh);
  m_connections += document.resourcesWereProcessedNotifier.connect([this](const auto&) {
    if (isVisible())
    {
      update();
    }
  });
}
mdl::EntityModelManager& SourceModelPreview::modelManager() const
{
  return m_alternateManager ? *m_alternateManager : m_document.map().entityModelManager();
}
void SourceModelPreview::setModelManager(mdl::EntityModelManager* manager)
{
  m_spec = {};
  m_alternateManager = manager;
  resetView();
  refresh();
}
void SourceModelPreview::setModel(const mdl::ModelSpecification& spec)
{
  m_spec = spec;
  resetView();
  refresh();
}
void SourceModelPreview::setPlacementYaw(const double yaw)
{
  if (!std::isfinite(yaw) || yaw < -360.0 || yaw > 360.0)
  {
    return;
  }
  m_placementYaw = yaw - 360.0 * std::floor((yaw + 180.0) / 360.0);
  refresh();
  update();
}
double SourceModelPreview::placementYaw() const
{
  return m_placementYaw;
}
void SourceModelPreview::resetView()
{
  m_yaw = -30.0f;
  m_pitch = 20.0f;
  m_zoom = 1.0f;
  update();
}
bool SourceModelPreview::ready() const
{
  auto& manager = modelManager();
  return !m_spec.path.empty() && manager.frame(m_spec) && manager.renderer(m_spec);
}
QString SourceModelPreview::description() const
{
  return m_description;
}
void SourceModelPreview::refresh()
{
  auto text = tr("Select a model. Drag preview to orbit; wheel to zoom.");
  if (!m_spec.path.empty())
  {
    const auto* model = modelManager().model(m_spec.path);
    if (!model)
    {
      text = tr("Preview unavailable. See the console for model/dependency errors.");
    }
    else if (
      const auto* failed =
        std::get_if<gl::ResourceFailed>(&model->dataResource().state()))
    {
      text = tr("Preview unavailable: %1").arg(QString::fromStdString(failed->error));
    }
    else if (const auto* frame = modelManager().frame(m_spec))
    {
      const auto rotation = mdl::sourcePropPlacementRotation(m_placementYaw);
      const auto size = vm::bbox3d{frame->bounds()}.transform(rotation).size();
      text = tr(
               "Bounds: %1 × %2 × %3 units. Static frame; animation/physics are not "
               "simulated.")
               .arg(size.x(), 0, 'g', 5)
               .arg(size.y(), 0, 'g', 5)
               .arg(size.z(), 0, 'g', 5);
    }
    else
    {
      text = tr("Loading model and supported dependencies…");
    }
  }
  if (text != m_description)
  {
    m_description = text;
    emit modelStateChanged();
    update();
  }
}
void SourceModelPreview::showEvent(QShowEvent* event)
{
  RenderView::showEvent(event);
  m_timer->start();
  refresh();
}
void SourceModelPreview::hideEvent(QHideEvent* event)
{
  m_timer->stop();
  RenderView::hideEvent(event);
}
void SourceModelPreview::mousePressEvent(QMouseEvent* event)
{
  if (event->button() == Qt::LeftButton)
  {
    m_dragging = true;
    m_last = event->position();
    event->accept();
  }
}
void SourceModelPreview::mouseMoveEvent(QMouseEvent* event)
{
  if (!m_dragging)
  {
    return;
  }
  const auto delta = event->position() - m_last;
  m_last = event->position();
  m_yaw += float(delta.x()) * .5f;
  m_pitch = std::clamp(m_pitch + float(delta.y()) * .5f, -85.0f, 85.0f);
  update();
  event->accept();
}
void SourceModelPreview::mouseReleaseEvent(QMouseEvent* event)
{
  m_dragging = false;
  event->accept();
}
void SourceModelPreview::wheelEvent(QWheelEvent* event)
{
  m_zoom = std::clamp(m_zoom * (event->angleDelta().y() > 0 ? .9f : 1.1f), .2f, 5.0f);
  update();
  event->accept();
}
void SourceModelPreview::renderContents(gl::Gl& gl)
{
  auto& manager = modelManager();
  const auto* frame = m_spec.path.empty() ? nullptr : manager.frame(m_spec);
  if (!frame)
  {
    return;
  }
  auto* renderer = manager.renderer(m_spec);
  if (!renderer)
  {
    return;
  }
  const auto placementRotation = mdl::sourcePropPlacementRotation(m_placementYaw);
  const auto bounds =
    vm::bbox3f{vm::bbox3d{frame->bounds()}.transform(placementRotation)};
  const auto size = bounds.size();
  const auto radius = std::max({size.x(), size.y(), size.z(), 1.0f}) * .9f * m_zoom;
  const auto aspect = float(std::max(width(), 1)) / float(std::max(height(), 1));
  const auto extentY = radius * std::max(1.0f, 1.0f / aspect);
  const auto extentX = extentY * aspect;
  const auto position = vm::vec3f{0, 0, 0};
  const auto direction = vm::vec3f{-1, 0, 0};
  const auto up = vm::vec3f{0, 0, 1};
  const auto projection =
    vm::ortho_matrix(-radius * 10, radius * 10, -extentX, extentY, extentX, -extentY);
  const auto view = vm::view_matrix(direction, up);
  auto transformation = render::Transformation{gl, projection, view};
  const auto rotation = vm::quatf{vm::vec3f{0, 0, 1}, vm::to_radians(m_yaw)}
                        * vm::quatf{vm::vec3f{0, 1, 0}, vm::to_radians(m_pitch)};
  const auto modelMatrix = vm::rotation_matrix(rotation)
                           * vm::translation_matrix(-bounds.center())
                           * vm::mat4x4f{placementRotation};
  auto modelTransform = render::MultiplyModelMatrix{transformation, modelMatrix};
  manager.prepare(gl, vboManager());
  gl.enable(GL_DEPTH_TEST);
  gl.depthFunc(GL_LEQUAL);
  gl.enable(GL_CULL_FACE);
  gl.frontFace(GL_CW);
  auto shader = gl::ActiveShader{gl, shaderManager(), gl::Shaders::EntityModelShader};
  shader.set("ApplyTinting", false);
  shader.set("Brightness", pref(Preferences::Brightness));
  shader.set("GrayScale", false);
  shader.set("CameraPosition", position);
  shader.set("CameraDirection", direction);
  shader.set("CameraRight", vm::cross(direction, up));
  shader.set("CameraUp", up);
  shader.set("ViewMatrix", view);
  shader.set("Orientation", int(mdl::Orientation::Oriented));
  shader.set("ModelMatrix", modelMatrix);
  auto renderFunc = gl::AlphaTestedMaterialRenderFunc{
    shader, pref(Preferences::TextureMinFilter), pref(Preferences::TextureMagFilter)};
  renderer->render(gl, shader.program(), renderFunc);
}
} // namespace tb::ui

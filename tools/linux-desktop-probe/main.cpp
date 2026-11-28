// Owned-window Linux acceptance probe. Not an editor feature or operator-acceptance
// claim.
#include <QApplication>
#include <QCommandLineParser>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QFileDialog>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <QOpenGLWidget>
#include <QSurfaceFormat>
#include <QTimer>
#include <QXmlStreamReader>

#include <iostream>
#include <memory>
#include <string>

namespace
{
void report(const QJsonObject& object)
{
  std::cout << QJsonDocument{object}.toJson(QJsonDocument::Compact).constData()
            << std::endl;
}

// Qt 6.12's portal helper hide() does not issue Request.Close. Explicitly clean
// up ONLY this probe's sole request; this is not evidence of physical Cancel UI.
bool closeOwnPortalRequest()
{
  auto bus = QDBusConnection::sessionBus();
  auto sender = bus.baseService().mid(1);
  sender.replace('.', '_');
  const auto root = "/org/freedesktop/portal/desktop/request/" + sender;
  const auto inspect = QDBusMessage::createMethodCall(
    "org.freedesktop.portal.Desktop",
    root,
    "org.freedesktop.DBus.Introspectable",
    "Introspect");
  const auto reply = bus.call(inspect, QDBus::Block, 2000);
  if (reply.type() == QDBusMessage::ErrorMessage || reply.arguments().isEmpty())
  {
    return false;
  }
  auto xml = QXmlStreamReader{reply.arguments().first().toString()};
  auto tokens = QStringList{};
  while (!xml.atEnd())
  {
    xml.readNext();
    if (xml.isStartElement() && xml.name() == u"node")
    {
      const auto name = xml.attributes().value("name").toString();
      if (name.startsWith("qt") && !name.contains('/'))
      {
        tokens.push_back(name);
      }
    }
  }
  if (xml.hasError() || tokens.size() != 1)
  {
    return false;
  }
  const auto close = QDBusMessage::createMethodCall(
    "org.freedesktop.portal.Desktop",
    root + '/' + tokens.first(),
    "org.freedesktop.portal.Request",
    "Close");
  return bus.call(close, QDBus::Block, 2000).type() != QDBusMessage::ErrorMessage;
}

class Window : public QOpenGLWidget
{
public:
  bool painted = false;
  QJsonObject gl;

protected:
  void initializeGL() override
  {
    auto* functions = context()->functions();
    functions->initializeOpenGLFunctions();
    gl = {
      {"vendor", reinterpret_cast<const char*>(functions->glGetString(GL_VENDOR))},
      {"renderer", reinterpret_cast<const char*>(functions->glGetString(GL_RENDERER))},
      {"version", reinterpret_cast<const char*>(functions->glGetString(GL_VERSION))}};
  }

  void paintGL() override
  {
    auto* functions = context()->functions();
    functions->glClearColor(0.15f, 0.35f, 0.65f, 1.0f);
    functions->glClear(GL_COLOR_BUFFER_BIT);
    painted = true;
  }
};
} // namespace

int main(int argc, char** argv)
{
  auto format = QSurfaceFormat{};
  format.setRenderableType(QSurfaceFormat::OpenGL);
  format.setVersion(2, 1);
  format.setProfile(QSurfaceFormat::CompatibilityProfile);
  QSurfaceFormat::setDefaultFormat(format);
  QGuiApplication::setHighDpiScaleFactorRoundingPolicy(
    Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
  auto app = QApplication{argc, argv};
  app.setApplicationName("SourceBroomDesktopProbe");
  app.setDesktopFileName("sourcebroom-desktop-probe");
  auto parser = QCommandLineParser{};
  parser.addHelpOption();
  parser.addOption({"frame", "Owned framebuffer output path", "path"});
  parser.addOption({"directory", "Owned initial file-dialog directory", "path"});
  parser.addOption(
    {"portal", "Open then reject a real native dialog; never select a file"});
  parser.addOption(
    {"wait-for-monitor", "Wait for one input line after publishing the bus name"});
  parser.process(app);

  report(
    {{"event", "ready"},
     {"bus_name", QDBusConnection::sessionBus().baseService()},
     {"pid", static_cast<double>(QCoreApplication::applicationPid())}});
  if (parser.isSet("wait-for-monitor"))
  {
    auto line = std::string{};
    if (!std::getline(std::cin, line) || line != "go")
    {
      return 2;
    }
  }

  auto window = Window{};
  window.setWindowTitle("SourceBroom owned desktop probe");
  window.resize(320, 240);
  window.show();
  auto dialog = std::unique_ptr<QFileDialog>{};

  QTimer::singleShot(12000, &app, [&] {
    report({{"event", "deadline"}});
    app.exit(3);
  });
  auto poll = QTimer{};
  QObject::connect(&poll, &QTimer::timeout, &app, [&] {
    if (!window.painted || !window.isValid())
    {
      return;
    }
    poll.stop();
    const auto frame = window.grabFramebuffer();
    const auto center = frame.pixelColor(frame.width() / 2, frame.height() / 2);
    const auto valid = !frame.isNull() && center.blue() > center.red() + 50;
    const auto saved = !parser.isSet("frame") || frame.save(parser.value("frame"));
    report(
      {{"event", "render"},
       {"qpa", QGuiApplication::platformName()},
       {"qt", qVersion()},
       {"dpr", window.devicePixelRatioF()},
       {"logical_width", window.width()},
       {"logical_height", window.height()},
       {"frame_width", frame.width()},
       {"frame_height", frame.height()},
       {"paint_valid", valid},
       {"frame_saved", saved},
       {"gl", window.gl}});
    if (!valid || !saved)
    {
      app.exit(4);
      return;
    }
    if (!parser.isSet("portal"))
    {
      window.close();
      return;
    }
    if (app.testAttribute(Qt::AA_DontUseNativeDialogs))
    {
      app.exit(5);
      return;
    }
    // Construct after the event loop has run: the theme discovers portal support
    // asynchronously; constructing before exec() can permanently choose a widget helper.
    dialog = std::make_unique<QFileDialog>(&window, "SourceBroom owned portal check");
    dialog->setDirectory(parser.value("directory"));
    dialog->setNameFilter("Source maps (*.vmf *.map)");
    dialog->setFileMode(QFileDialog::ExistingFile);
    dialog->setAcceptMode(QFileDialog::AcceptOpen);
    dialog->setOption(QFileDialog::DontUseNativeDialog, false);
    report({{"event", "dialog-request"}});
    dialog->open();
    QTimer::singleShot(2000, &app, [&] {
      const auto closed = closeOwnPortalRequest();
      report({{"event", "portal-request-cleanup"}, {"request_closed", closed}});
      dialog->reject();
      if (!closed)
      {
        app.exit(6);
        return;
      }
      QTimer::singleShot(200, &app, [&] { window.close(); });
    });
  });
  poll.start(50);
  return app.exec();
}

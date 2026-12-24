/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <QDialog>
#include <QDialogButtonBox>
#include <QGridLayout>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollBar>
#include <QTextDocument>
#include <QThreadPool>
#include <QTimer>
#include <QVBoxLayout>

#include "fs/File.h" // IWYU pragma: keep
#include "fs/PathMatcher.h"
#include "fs/Reader.h" // IWYU pragma: keep
#include "fs/TraversalMode.h"
#include "gl/Texture.h"
#include "mdl/GameFileSystem.h" // IWYU pragma: keep
#include "mdl/LoadVtfTexture.h"
#include "mdl/Map.h"
#include "mdl/SourceContent.h"
#include "mdl/WorldNode.h"
#include "ui/MapDocument.h"
#include "ui/QPathUtils.h"
#include "ui/SourceWorldEditor.h"

#include "kd/result.h"

#include <algorithm>
#include <array>
#include <filesystem>
#include <map>
#include <optional>
#include <stop_token>
#include <string>
#include <utility>
#include <vector>

namespace tb::ui
{
namespace
{
constexpr auto faces = std::array{"ft", "rt", "bk", "lf", "up", "dn"};
struct Sky
{
  QString name;
  std::array<std::filesystem::path, 6> paths;
  bool thumbnailLoaded = false;

  bool complete() const
  {
    return std::ranges::none_of(paths, [](const auto& path) { return path.empty(); });
  }
};

std::vector<Sky> catalogue(const fs::FileSystem& files, const std::stop_token stop)
{
  auto found = files.find(
    "materials/skybox",
    fs::TraversalMode::Recursive,
    fs::makeExtensionPathMatcher({".vmt"}),
    stop);
  if (found.is_error())
  {
    return {};
  }
  auto groups = std::map<QString, Sky>{};
  const auto paths = std::move(found) | kdl::value();
  for (const auto& path : paths)
  {
    if (stop.stop_requested())
    {
      return {};
    }
    const auto prefix = QStringLiteral("materials/skybox/");
    const auto relative = pathAsGenericQString(path);
    if (!relative.startsWith(prefix, Qt::CaseInsensitive))
    {
      continue;
    }
    const auto stem = relative.mid(prefix.size()).chopped(4);
    if (stem.size() <= 2 || stem.size() > 255 || stem.at(stem.size() - 3) == '/')
    {
      continue;
    }
    const auto suffix = stem.right(2).toLower();
    const auto face = std::ranges::find(faces, suffix);
    if (face == faces.end())
    {
      continue;
    }
    const auto name = stem.chopped(2);
    auto& sky = groups[name.toCaseFolded()];
    if (sky.name.isEmpty() || face == faces.begin())
    {
      sky.name = name;
    }
    sky.paths[size_t(face - faces.begin())] = path;
  }
  auto result = std::vector<Sky>{};
  for (auto& [key, sky] : groups)
  {
    result.push_back(std::move(sky));
  }
  std::ranges::stable_partition(result, &Sky::complete);
  return result;
}

// The normal renderer uploads S3TC directly to the GPU. For a small CPU preview
// sample just the required texels; all three DXT formats share this colour block.
QRgb dxtPixel(const unsigned char* block, const bool dxt1, const size_t x, const size_t y)
{
  const auto rgb565 = [](const int word) {
    return qRgb(
      (word >> 11) * 255 / 31, ((word >> 5) & 63) * 255 / 63, (word & 31) * 255 / 31);
  };
  const auto a = block[0] | (block[1] << 8);
  const auto b = block[2] | (block[3] << 8);
  const auto first = rgb565(a);
  const auto second = rgb565(b);
  const auto index = (block[4 + y % 4] >> (2 * (x % 4))) & 3;
  if (index < 2)
  {
    return index == 0 ? first : second;
  }
  const auto three = dxt1 && a <= b;
  if (three && index == 3)
  {
    return qRgb(0, 0, 0);
  }
  const auto blend = [&](int left, int right) {
    return three        ? (left + right) / 2
           : index == 2 ? (2 * left + right) / 3
                        : (left + 2 * right) / 3;
  };
  return qRgb(
    blend(qRed(first), qRed(second)),
    blend(qGreen(first), qGreen(second)),
    blend(qBlue(first), qBlue(second)));
}

QImage preview(const fs::FileSystem& files, const std::filesystem::path& path)
{
  auto material =
    mdl::loadSourceMaterial(path, files, mdl::SourceMaterialMode::EditorPreview);
  if (material.is_error())
  {
    return {};
  }
  const auto info = std::move(material) | kdl::value();
  if (info.baseTexture.empty())
  {
    return {};
  }
  auto opened = files.openFile(info.baseTexture);
  if (opened.is_error())
  {
    return {};
  }
  const auto file = std::move(opened) | kdl::value();
  auto reader = file->reader();
  auto loaded = mdl::loadVtfTexture(reader, 32u * 1024u * 1024u, true);
  if (loaded.is_error())
  {
    return {};
  }
  const auto texture = std::move(loaded) | kdl::value();
  const auto& buffers = texture.buffersIfLoaded();
  const auto format = texture.format();
  auto width = texture.width();
  auto height = texture.height();
  auto mip = size_t{0};
  constexpr auto side = 128;
  while (width >= 2 * side && height >= 2 * side && mip + 1 < buffers.size())
  {
    width /= 2;
    height /= 2;
    ++mip;
  }
  const auto compressed = gl::isCompressedFormat(format);
  const auto stride =
    compressed ? gl::blockSizeForFormat(format) : gl::bytesPerPixelForFormat(format);
  const auto blocks = (width + 3) / 4;
  const auto count = compressed ? blocks * ((height + 3) / 4) : width * height;
  if (
    buffers.empty() || buffers[mip].size() != count * stride
    || (compressed ? stride != 8 && stride != 16 : stride < 3))
  {
    return {};
  }
  const auto* data = buffers[mip].data();
  auto image = QImage{side, side, QImage::Format_RGB32};
  for (int j = 0; j < side; ++j)
  {
    const auto y = (size_t(j) * 2 + 1) * height / (2 * side);
    for (int i = 0; i < side; ++i)
    {
      const auto x = (size_t(i) * 2 + 1) * width / (2 * side);
      auto color = QRgb{};
      if (compressed)
      {
        const auto* block = data + (y / 4 * blocks + x / 4) * stride + stride - 8;
        color = dxtPixel(block, stride == 8, x, y);
      }
      else
      {
        const auto* rgb = data + (y * width + x) * stride;
        const auto bgr = format == GL_BGR || format == GL_BGRA;
        color = qRgb(rgb[bgr ? 2 : 0], rgb[1], rgb[bgr ? 0 : 2]);
      }
      image.setPixel(i, j, color);
    }
  }
  return image;
}

class SkyboxPicker : public QDialog
{
  MapDocument& m_document;
  NotifierConnection m_connections;
  QThreadPool m_pool;
  std::stop_source m_stop;
  std::vector<Sky> m_skies;
  QListWidget* m_list = new QListWidget{};
  QLineEdit* m_search = new QLineEdit{};
  QLabel* m_status = new QLabel{};
  QPushButton* m_apply = new QPushButton{tr("Use skybox")};
  std::array<QLabel*, 6> m_sides{};
  std::array<bool, 6> m_ready{};
  bool m_busy = true;
  std::optional<std::string> m_original;

  std::optional<std::string> skyname() const
  {
    const auto* value = m_document.map().worldNode().entity().property("skyname");
    return value ? std::optional{*value} : std::nullopt;
  }

  void stop()
  {
    m_stop.request_stop();
    m_pool.waitForDone(); // The mounted filesystem is borrowed until this point.
  }

  void filter()
  {
    const auto text = m_search->text().trimmed();
    auto first = -1;
    for (int row = 0; row < m_list->count(); ++row)
    {
      const auto visible = m_skies[size_t(row)].name.contains(text, Qt::CaseInsensitive);
      m_list->setRowHidden(row, !visible);
      if (visible && first < 0)
      {
        first = row;
      }
    }
    if (m_list->currentRow() < 0 || m_list->isRowHidden(m_list->currentRow()))
    {
      m_list->setCurrentRow(first);
    }
    if (first == -1 && !m_skies.empty())
    {
      m_status->setText(tr("No matching skies."));
    }
    QTimer::singleShot(0, this, [this] { nextPreview(); });
  }

  void select(const int row)
  {
    m_ready.fill(false);
    m_apply->setEnabled(false);
    auto missing = QStringList{};
    for (size_t i = 0; i < faces.size(); ++i)
    {
      const auto absent = row < 0 || m_skies[size_t(row)].paths[i].empty();
      m_sides[i]->setText(absent ? tr("Missing") : tr("Loading…"));
      if (absent)
      {
        missing << faces[i];
        m_ready[i] = true;
      }
    }
    if (row >= 0 && !m_stop.stop_requested())
    {
      const auto& name = m_skies[size_t(row)].name;
      m_status->setText(
        missing.isEmpty() ? tr("%1 · Six materials found").arg(name)
                          : tr("%1 · Missing: %2").arg(name, missing.join(", ")));
      m_apply->setEnabled(missing.isEmpty() && !m_document.map().isReadOnlyVmfPreview());
      nextPreview();
    }
  }

  // Only one read at a time, selected faces first, then visible gallery tiles.
  void nextPreview()
  {
    if (m_stop.stop_requested() || m_busy)
    {
      return;
    }
    const auto row = m_list->currentRow();
    if (row >= 0)
    {
      for (size_t face = 0; face < faces.size(); ++face)
      {
        if (!m_ready[face])
        {
          load(row, face);
          return;
        }
      }
    }
    for (int i = 0; i < m_list->count(); ++i)
    {
      auto& sky = m_skies[size_t(i)];
      if (
        !sky.thumbnailLoaded && !m_list->isRowHidden(i)
        && m_list->viewport()->rect().intersects(m_list->visualItemRect(m_list->item(i))))
      {
        const auto first =
          std::ranges::find_if(sky.paths, [](const auto& path) { return !path.empty(); });
        load(i, size_t(first - sky.paths.begin()));
        return;
      }
    }
  }

  void load(const int row, const size_t face)
  {
    m_busy = true;
    const auto& sky = m_skies[size_t(row)];
    const auto path = sky.paths[face];
    const auto* files = &m_document.map().gameFileSystem();
    m_pool.start([this, files, path, row, face] {
      auto image = QImage{};
      try
      {
        image = preview(*files, path);
      }
      catch (const std::exception&)
      {
        // A missing, unsupported or malformed material doesn't hide other skies.
      }
      QMetaObject::invokeMethod(
        this,
        [this, row, face, image] {
          if (m_stop.stop_requested())
          {
            return;
          }
          auto& item = m_skies[size_t(row)];
          if (!item.thumbnailLoaded || face == 0)
          {
            item.thumbnailLoaded = true;
            if (!image.isNull())
            {
              m_list->item(row)->setIcon(QPixmap::fromImage(image));
            }
            else
            {
              m_list->item(row)->setToolTip(tr("No preview for this material"));
            }
          }
          if (row == m_list->currentRow())
          {
            m_ready[face] = true;
            if (image.isNull())
            {
              m_sides[face]->setText(tr("No preview"));
            }
            else
            {
              m_sides[face]->setPixmap(QPixmap::fromImage(image));
            }
          }
          m_busy = false;
          nextPreview();
        },
        Qt::QueuedConnection);
    });
  }

  void resizeEvent(QResizeEvent* event) override
  {
    QDialog::resizeEvent(event);
    QTimer::singleShot(0, this, [this] { nextPreview(); });
  }

public:
  SkyboxPicker(MapDocument& document, QWidget* parent)
    : QDialog{parent}
    , m_document{document}
    , m_original{skyname()}
  {
    setAttribute(Qt::WA_DeleteOnClose);
    setObjectName("sourceSkyboxPicker");
    setWindowTitle(tr("Choose a skybox"));
    auto* layout = new QVBoxLayout{this};
    auto* current =
      new QLabel{tr("Current sky: %1")
                   .arg(m_original ? QString::fromUtf8(*m_original) : tr("Not set"))};
    current->setTextFormat(Qt::PlainText);
    current->setWordWrap(true);
    layout->addWidget(current);
    m_search->setObjectName("skyboxSearch");
    m_search->setPlaceholderText(tr("Search mounted skyboxes…"));
    m_search->setClearButtonEnabled(true);
    layout->addWidget(m_search);
    m_list->setObjectName("skyboxGallery");
    m_list->setViewMode(QListView::IconMode);
    m_list->setMovement(QListView::Static);
    m_list->setResizeMode(QListView::Adjust);
    m_list->setUniformItemSizes(true);
    m_list->setIconSize({104, 104});
    m_list->setGridSize({154, 140});
    m_list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    layout->addWidget(m_list, 1);
    m_status->setObjectName("skyboxStatus");
    m_status->setTextFormat(Qt::PlainText);
    m_status->setWordWrap(true);
    m_status->setText(tr("Looking for mounted skybox materials…"));
    layout->addWidget(m_status);
    auto* strip = new QGridLayout{};
    const auto labels = std::array{
      tr("Front"), tr("Right"), tr("Back"), tr("Left"), tr("Top"), tr("Bottom")};
    for (size_t i = 0; i < faces.size(); ++i)
    {
      auto* side = new QLabel{QStringLiteral("—")};
      side->setObjectName(QString{"skyboxFace_%1"}.arg(faces[i]));
      side->setAlignment(Qt::AlignCenter);
      side->setFixedSize(112, 112);
      side->setScaledContents(true);
      side->setFrameShape(QFrame::StyledPanel);
      strip->addWidget(side, 0, int(i), Qt::AlignCenter);
      strip->addWidget(new QLabel{labels[i]}, 1, int(i), Qt::AlignCenter);
      m_sides[i] = side;
    }
    layout->addLayout(strip);
    auto* note = new QLabel{
      document.map().isReadOnlyVmfPreview()
        ? tr("Read-only preview. You can inspect skies but cannot apply one.")
        : tr("Double-click a sky to apply it. HDR and in-game lighting may differ.")};
    note->setWordWrap(true);
    layout->addWidget(note);
    auto* actions = new QDialogButtonBox{QDialogButtonBox::Cancel};
    actions->addButton(m_apply, QDialogButtonBox::AcceptRole);
    m_apply->setObjectName("skyboxApply");
    m_apply->setAutoDefault(false);
    m_apply->setDefault(false);
    actions->button(QDialogButtonBox::Cancel)->setAutoDefault(false);
    m_apply->setEnabled(false);
    layout->addWidget(actions);
    resize(840, 610);
    connect(m_search, &QLineEdit::textChanged, this, [this] { filter(); });
    connect(m_list, &QListWidget::currentRowChanged, this, &SkyboxPicker::select);
    connect(m_list->verticalScrollBar(), &QScrollBar::valueChanged, this, [this] {
      nextPreview();
    });
    connect(m_list, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* item) {
      if (m_list->currentItem() == item)
      {
        m_apply->click();
      }
    });
    connect(actions, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_apply, &QPushButton::clicked, this, [this] {
      const auto row = m_list->currentRow();
      if (
        row < 0 || m_stop.stop_requested() || m_list->isRowHidden(row)
        || !m_skies[size_t(row)].complete())
      {
        return;
      }
      if (skyname() != m_original)
      {
        m_status->setText(tr("Sky changed since opening. Reopen the picker."));
        return;
      }
      if (!setSourceWorldField(
            m_document, "skyname", m_skies[size_t(row)].name.toStdString()))
      {
        m_status->setText(tr("Skybox edit refused. Check the console for VMF details."));
        return;
      }
      accept();
    });
    const auto invalidate = [this] {
      stop();
      reject();
    };
    m_connections += document.documentWillChangeMapNotifier.connect(invalidate);
    m_connections += document.gameFileSystemWillChangeNotifier.connect(invalidate);
    m_connections += document.modsWillChangeNotifier.connect(invalidate);
    const auto* files = &document.map().gameFileSystem();
    m_pool.setMaxThreadCount(1);
    m_pool.start([this, files, token = m_stop.get_token()] {
      auto skies = std::vector<Sky>{};
      try
      {
        skies = catalogue(*files, token);
      }
      catch (const std::exception&)
      {
        // Mount or path errors are reported as unavailable content, not a map edit.
      }
      QMetaObject::invokeMethod(
        this,
        [this, skies = std::move(skies)]() mutable {
          if (m_stop.stop_requested())
          {
            return;
          }
          m_skies = std::move(skies);
          if (m_skies.empty())
          {
            m_status->setText(
              tr("No skyboxes found. Check the game libraries in the Material Browser."));
            return;
          }
          auto selected = 0;
          auto placeholder = QPixmap{104, 104};
          placeholder.fill(palette().mid().color());
          const auto icon = QIcon{placeholder};
          for (const auto& sky : m_skies)
          {
            if (
              m_original
              && sky.name.compare(QString::fromUtf8(*m_original), Qt::CaseInsensitive)
                   == 0)
            {
              selected = m_list->count();
            }
            auto* item = new QListWidgetItem{
              icon,
              sky.complete() ? sky.name : tr("%1 (incomplete)").arg(sky.name),
              m_list};
            item->setToolTip(Qt::convertFromPlainText(sky.name));
          }
          m_list->setCurrentRow(selected);
          filter();
          m_busy = false;
          nextPreview();
        },
        Qt::QueuedConnection);
    });
  }
  ~SkyboxPicker() override { stop(); }
};
} // namespace

void browseSourceSkyboxes(MapDocument& document, QWidget* parent)
{
  if (document.map().vmfScene())
  {
    (new SkyboxPicker{document, parent})->open();
  }
}
} // namespace tb::ui

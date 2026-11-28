/*
 Copyright (C) 2010 Kristian Duske

 This file is part of TrenchBroom.

 TrenchBroom is free software: you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation, either version 3 of the License, or
 (at your option) any later version.

 TrenchBroom is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.

 You should have received a copy of the GNU General Public License
 along with TrenchBroom. If not, see <http://www.gnu.org/licenses/>.
 */

#include "ui/GameListBox.h"

#include <QIcon>
#include <QPainter>

#include "base/PreferenceManager.h"
#include "mdl/GameConfig.h"
#include "mdl/GameManager.h"
#include "ui/AppController.h"
#include "ui/ImageUtils.h"
#include "ui/SourceAssetPicker.h"

#include "kd/contracts.h"
#include "kd/range_utils.h"

#include <filesystem>
#include <string>
#include <vector>

namespace tb::ui
{
QPixmap gameListIcon(const QPixmap& image)
{
  if (image.isNull())
    return {};
  if (image.deviceIndependentSize() == QSizeF{32, 32})
    return image; // Keep the existing CSS raster byte-for-byte and avoid resampling.
  const auto ratio = image.devicePixelRatio();
  const auto extent = qRound(32 * ratio);
  auto result = QPixmap{extent, extent};
  result.setDevicePixelRatio(ratio);
  result.fill(Qt::transparent);
  const auto fitted =
    image.width() <= extent && image.height() <= extent
      ? image
      : image.scaled(extent, extent, Qt::KeepAspectRatio, Qt::SmoothTransformation);
  auto painter = QPainter{&result};
  painter.drawPixmap(
    QPointF{(32 - fitted.width() / ratio) / 2, (32 - fitted.height() / ratio) / 2},
    fitted);
  return result;
}

GameDisplayInfo gameListDisplayInfo(const mdl::GameInfo& gameInfo)
{
  auto gameName = gameInfo.gameConfig.name;

  auto iconPath = gameInfo.gameConfig.findConfigFile(gameInfo.gameConfig.icon);
  if (iconPath.empty())
  {
    iconPath = std::filesystem::path{"DefaultGameIcon.svg"};
  }

  auto title = QString::fromStdString(gameInfo.gameConfig.name);

  auto gamePath = pref(gameInfo.gamePathPreference);
  auto image = loadPixmap(iconPath);
  // Explicit custom artwork wins. Otherwise use the same installed artwork as
  // the material browser, with Generic Source identifying the engine as HL2.
  if (
    gameInfo.gameConfig.icon.empty()
    && gameInfo.gameConfig.fileSystemConfig.packageFormat.format == "vpk")
  {
    auto installedPath = gamePath;
    if (gameInfo.gameConfig.name == "Source 1 (Generic)")
    {
      installedPath = gameInfo.gamePathPreference.defaultValue;
      if (installedPath.empty())
      {
        installedPath = "hl2";
      }
    }
    const auto installed = sourceAssetGameIcon(installedPath).pixmap(64, 64);
    if (!installed.isNull())
      image = installed;
  }
  auto subTitle = QString::fromStdString(
    gamePath.empty() ? std::string("Game not found") : gamePath.string());

  const auto sourceProfile = std::ranges::any_of(
    gameInfo.gameConfig.fileFormats,
    [](const auto& format) { return format.format == "Source VMF"; });
  return GameDisplayInfo{
    std::move(gameName),
    sourceProfile ? gameListIcon(image) : std::move(image),
    std::move(title),
    std::move(subTitle),
  };
}

GameListBox::GameListBox(
  AppController& appController, QWidget* parent, const bool sourceOnly)
  : ImageListBox{"No Games Found", true, parent}
  , m_appController{appController}
  , m_sourceOnly{sourceOnly}
{
  reloadGameInfos();
}

const mdl::GameInfo* GameListBox::selectedGameInfo() const
{
  const auto& gameManager = m_appController.gameManager();
  const auto index = selectedRow();
  return index >= 0 && index < static_cast<int>(m_displayInfos.size())
           ? gameManager.gameInfo(m_displayInfos[static_cast<size_t>(index)].name)
           : nullptr;
}

void GameListBox::selectGame(const size_t index)
{
  setCurrentRow(static_cast<int>(index));
}

void GameListBox::reloadGameInfos()
{
  const auto& gameManager = m_appController.gameManager();

  const auto* currentGameInfo = selectedGameInfo();
  m_displayInfos.clear();

  for (const auto& game : gameManager.gameInfos())
  {
    const auto supportsSource = std::ranges::any_of(
      game.gameConfig.fileFormats,
      [](const auto& format) { return format.format == "Source VMF"; });
    if (!m_sourceOnly || supportsSource)
    {
      m_displayInfos.push_back(gameListDisplayInfo(game));
    }
  }

  reload();

  if (
    const auto selectedGameIndex =
      kdl::index_of(m_displayInfos, [&](const auto& display) {
        return currentGameInfo && display.name == currentGameInfo->gameConfig.name;
      }))
  {
    selectGame(*selectedGameIndex);
  }
}

void GameListBox::updateGameInfos()
{
  const auto& gameManager = m_appController.gameManager();

  for (auto& displayInfo : m_displayInfos)
  {
    if (const auto* gameInfo = gameManager.gameInfo(displayInfo.name))
    {
      displayInfo = gameListDisplayInfo(*gameInfo);
    }
  }
  updateItems();
}

size_t GameListBox::itemCount() const
{
  return m_displayInfos.size();
}

QPixmap GameListBox::image(const size_t index) const
{
  contract_pre(index < m_displayInfos.size());

  return m_displayInfos[index].image;
}

QString GameListBox::title(const size_t n) const
{
  contract_pre(n < m_displayInfos.size());

  return m_displayInfos[n].title;
}

QString GameListBox::subtitle(const size_t n) const
{
  contract_pre(n < m_displayInfos.size());

  return m_displayInfos[n].subtitle;
}

void GameListBox::selectedRowChanged(const int index)
{
  if (index >= 0 && index < count())
  {
    emit currentGameChanged(
      QString::fromStdString(m_displayInfos[static_cast<size_t>(index)].name));
  }
}

void GameListBox::doubleClicked(const size_t index)
{
  if (index < static_cast<size_t>(count()))
  {
    emit selectCurrentGame(QString::fromStdString(m_displayInfos[index].name));
  }
}

} // namespace tb::ui

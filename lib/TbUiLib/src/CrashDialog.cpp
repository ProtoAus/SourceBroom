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

#include "ui/CrashDialog.h"

#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QFile>
#include <QLabel>
#include <QPushButton>
#include <QUrl>

#include "ui/DialogButtonLayout.h"
#include "ui/DialogHeader.h"
#include "ui/FormWithSectionsLayout.h"
#include "ui/GetVersion.h"
#include "ui/QPathUtils.h"
#include "ui/ViewConstants.h"

namespace tb::ui
{

CrashDialog::CrashDialog(
  const std::string& reason,
  const std::filesystem::path& reportPath,
  const std::filesystem::path& mapPath,
  const std::filesystem::path& logPath)
{
  createGui(reason, reportPath, mapPath, logPath);
}

void CrashDialog::createGui(
  const std::string& reason,
  const std::filesystem::path& reportPath,
  const std::filesystem::path& mapPath,
  const std::filesystem::path& logPath)
{
  setWindowTitle(tr("SourceBroom — crash report"));

  auto* header = new DialogHeader{"Crash Report"};

  auto* text1 = new QLabel{tr(
    "SourceBroom stopped unexpectedly. Diagnostic files were saved locally below; "
    "a recovery map is listed only if recovery succeeded.\n\n"
    "Nothing is uploaded automatically. Copy/review the report, then open a bug "
    "report if you wish. Logs and recovery maps can contain private paths or map "
    "content: attach them only after reviewing them.")};
  text1->setWordWrap(true);

  auto* reasonText = new QLabel{QString::fromStdString(reason)};
  auto* reportPathText = new QLabel{pathAsQString(reportPath)};
  auto* mapPathText = new QLabel{pathAsQString(mapPath)};
  auto* logPathText = new QLabel{pathAsQString(logPath)};
  auto* versionText = new QLabel{getBuildVersion()};
  auto* buildText = new QLabel{getBuildIdStr()};

  auto* reportLayout = new FormWithSectionsLayout{};
  reportLayout->setContentsMargins(
    0, LayoutConstants::MediumVMargin, 0, LayoutConstants::MediumVMargin);
  reportLayout->setVerticalSpacing(2);

  reportLayout->addRow(text1);

  reportLayout->addSection("Info");
  reportLayout->addRow("Reason", reasonText);
  reportLayout->addRow("Version", versionText);
  reportLayout->addRow("Build", buildText);

  reportLayout->addSection("Files");
  reportLayout->addRow("Crash Report", reportPathText);
  reportLayout->addRow("Map File", mapPathText);
  reportLayout->addRow("Log File", logPathText);

  auto* buttonBox = new QDialogButtonBox{};
  buttonBox->addButton(QDialogButtonBox::Close);
  auto* copyButton =
    buttonBox->addButton(tr("Copy report"), QDialogButtonBox::ActionRole);
  auto* folderButton =
    buttonBox->addButton(tr("Open report folder"), QDialogButtonBox::ActionRole);
  auto* reportButton =
    buttonBox->addButton(tr("Open bug report…"), QDialogButtonBox::ActionRole);
  connect(copyButton, &QAbstractButton::clicked, this, [reason, reportPath]() {
    auto file = QFile{pathAsQString(reportPath)};
    auto report = QString::fromStdString(reason);
    if (file.open(QIODevice::ReadOnly))
    {
      report = QString::fromUtf8(file.readAll());
    }
    QApplication::clipboard()->setText(report);
  });
  connect(folderButton, &QAbstractButton::clicked, this, [reportPath]() {
    QDesktopServices::openUrl(
      QUrl::fromLocalFile(pathAsQString(reportPath.parent_path())));
  });

  connect(reportButton, &QAbstractButton::clicked, this, []() {
    QDesktopServices::openUrl(QUrl{"https://github.com/ProtoAus/SourceBroom/issues/new"});
  });
  connect(buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);

  auto* outerLayout = new QVBoxLayout{};
  outerLayout->setSizeConstraint(QLayout::SetFixedSize);
  outerLayout->setContentsMargins(0, 0, 0, 0);
  outerLayout->addWidget(header);
  outerLayout->addLayout(reportLayout, 1);
  outerLayout->addLayout(wrapDialogButtonBox(buttonBox));

  setLayout(outerLayout);

  // TODO: needs spacing tweaks
}

} // namespace tb::ui

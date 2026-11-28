/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include <QAbstractListModel>
#include <QString>

#include <filesystem>
#include <optional>
#include <stop_token>
#include <string>
#include <vector>

namespace tb::ui
{
// Metadata only. Filtering retains catalogue strings and stores visible row indices;
// it never creates per-path Qt items, opens model files or loads preview resources.
class SourcePropModelList : public QAbstractListModel
{
public:
  // Plain value data: preparation is safe off the GUI thread. Publication is not.
  struct Entry
  {
    std::filesystem::path path;
    std::string name;
    QString label;
  };
  using PreparedPaths = std::vector<Entry>;
  static std::optional<PreparedPaths> preparePaths(
    std::vector<std::filesystem::path> paths, std::stop_token stopToken = {});

private:
  PreparedPaths m_entries;
  std::vector<std::size_t> m_visible;
  std::string m_folder;
  std::string m_query;
  std::vector<std::string> m_terms;

public:
  explicit SourcePropModelList(QObject* parent = nullptr);

  void setPaths(std::vector<std::filesystem::path> paths);
  void setPreparedPaths(PreparedPaths entries);
  void setFilter(std::string folder, std::string query);
  std::filesystem::path path(const QModelIndex& index) const;
  QModelIndex indexForPath(const std::filesystem::path& path) const;

  int rowCount(const QModelIndex& parent = {}) const override;
  QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;

private:
  std::vector<std::size_t> matchingRows() const;
};
} // namespace tb::ui

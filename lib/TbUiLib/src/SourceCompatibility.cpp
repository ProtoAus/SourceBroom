/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "ui/SourceCompatibility.h"

#include <QPlainTextEdit>
#include <QPushButton>
#include <QStringList>
#include <QVBoxLayout>

#include "mdl/BrushNode.h"
#include "mdl/CommandProcessor.h"
#include "mdl/EntityNodeBase.h"
#include "mdl/Map.h"
#include "mdl/VmfScene.h"
#include "ui/MapDocument.h"

#include "kd/string_compare.h"
#include "kd/string_format.h"

#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace tb::ui
{
namespace
{
QString display(const std::string_view value)
{
  const auto sample = value.substr(0, 240);
  return QString::fromUtf8(sample.data(), qsizetype(sample.size())).simplified()
         + (sample.size() < value.size() ? "…" : "");
}

struct Findings
{
  int count = 0;
  QStringList examples;

  void add(const QString& message)
  {
    if (++count <= 32)
    {
      examples << message;
    }
  }

  void appendTo(QStringList& lines, const QString& title) const
  {
    if (count > 0)
    {
      lines << "" << title + ": " + QString::number(count) << examples;
      if (count > examples.size())
      {
        lines << SourceCompatibility::tr("… %1 more").arg(count - examples.size());
      }
    }
  }
};

std::string_view entityValue(const mdl::Entity& entity, const std::string_view name)
{
  for (const auto& p : entity.properties())
  {
    if (kdl::ci::str_is_equal(p.key(), name))
    {
      return p.value();
    }
  }
  return {};
}
} // namespace

QString SourceCompatibility::check(const mdl::Map& map)
{
  const auto& scene = *map.vmfScene();
  auto lines = QStringList{};
  if (scene.isReadOnlyPreview())
  {
    lines << tr("Read-only preview. Omitted solids: %1 · omitted brush entities: %2")
               .arg(scene.unprojectedSolidCount())
               .arg(scene.unprojectedEntities().size());
  }
  if (const auto& problem = scene.geometryReferenceProblem())
  {
    lines << tr("Geometry guard: %1").arg(display(*problem));
  }

  auto omissions = Findings{};
  auto warnings = Findings{};
  auto preserved = std::map<std::string_view, int>{};
  const auto& document = scene.document();
  for (const auto& diagnostic : scene.diagnostics())
  {
    const auto key = document.decodedKey(diagnostic.entry);
    if (diagnostic.informational)
    {
      if (key != "world")
      {
        ++preserved[key];
      }
      continue;
    }
    auto where = tr("VMF entry %1").arg(diagnostic.entry);
    for (const auto child : document.entry(diagnostic.entry).children)
    {
      const auto& value = document.entry(child).value;
      if (value && document.decodedKey(child) == "id")
      {
        where +=
          " (" + display(key) + " #" + display(document.tokenContents(*value)) + ")";
        break;
      }
    }
    auto& findings = diagnostic.unprojectedSolid ? omissions : warnings;
    findings.add(where + ": " + display(diagnostic.message));
  }

  auto protectedData = Findings{};
  auto names = std::map<std::string, int>{};
  auto teleports = std::vector<std::pair<std::string, std::string_view>>{};
  const auto index = [&](const mdl::Entity& entity, const std::string& id) {
    if (const auto name = entityValue(entity, "targetname"); !name.empty())
    {
      ++names[kdl::str_to_lower(name)];
    }
    if (kdl::ci::str_is_equal(entity.classname(), "trigger_teleport"))
    {
      teleports.emplace_back(id, entityValue(entity, "target"));
    }
  };
  const auto visit = [&](const auto& self, const mdl::Node& node) -> void {
    const auto* entity = dynamic_cast<const mdl::EntityNodeBase*>(&node);
    if (entity || dynamic_cast<const mdl::BrushNode*>(&node))
    {
      if (const auto problem = scene.attachmentProblem(node))
      {
        const auto kind = entity ? display(entity->entity().classname()) : tr("solid");
        protectedData.add(
          kind + " #" + display(scene.nativeId(node)) + ": " + display(*problem));
      }
      if (entity)
      {
        index(entity->entity(), scene.nativeId(node));
      }
    }
    for (const auto* child : node.children())
    {
      self(self, *child);
    }
  };
  visit(visit, map.worldNode());
  for (const auto& omitted : scene.unprojectedEntities())
  {
    index(omitted.entity, omitted.nativeId);
  }

  auto targets = Findings{};
  for (const auto& [id, target] : teleports)
  {
    const auto label = "trigger_teleport #" + display(id) + ": ";
    if (target.empty())
    {
      targets.add(label + tr("missing target"));
    }
    else if (
      !target.starts_with('!') && target.find_first_of("*?") == std::string_view::npos)
    {
      const auto count = names[kdl::str_to_lower(target)];
      if (count == 0)
      {
        targets.add(label + tr("no targetname matches %1").arg(display(target)));
      }
      else if (count > 1)
      {
        targets.add(
          label + tr("ambiguous target (%1 matches): ").arg(count) + display(target));
      }
    }
  }

  lines << tr("%1 protected · %2 load warnings · %3 teleport issues")
             .arg(protectedData.count)
             .arg(warnings.count)
             .arg(targets.count);
  protectedData.appendTo(lines, tr("Protected native data"));
  omissions.appendTo(lines, tr("Omitted solids"));
  warnings.appendTo(lines, tr("Load warnings"));
  targets.appendTo(lines, tr("Literal teleport targets"));
  auto blocks = Findings{};
  for (const auto& [name, count] : preserved)
  {
    blocks.add(display(name) + " × " + QString::number(count));
  }
  blocks.appendTo(lines, tr("Preserved block types at load"));
  lines << ""
        << tr(
             "Checks literal teleport names, not runtime targets. Not edit or compile "
             "approval.");
  return lines.join('\n');
}

SourceCompatibility::SourceCompatibility(MapDocument& document, QWidget* parent)
  : QWidget{parent}
{
  auto* layout = new QVBoxLayout{this};
  layout->setContentsMargins(0, 0, 0, 0);
  auto* run = new QPushButton{tr("Run check")};
  run->setObjectName("sourceCompatibilityRun");
  layout->addWidget(run);
  auto* results = new QPlainTextEdit{};
  results->setObjectName("sourceCompatibilityResults");
  results->setReadOnly(true);
  results->setTabChangesFocus(true);
  results->setFixedHeight(10 * results->fontMetrics().lineSpacing());
  results->setPlaceholderText(
    tr("Check this VMF for protected data, load warnings and teleport targets."));
  layout->addWidget(results);
  connect(run, &QPushButton::clicked, this, [&document, results] {
    const auto& map = document.map();
    if (!map.vmfScene())
    {
      return;
    }
    try
    {
      results->setPlainText(
        map.commandProcessor().isTransactionActive()
          ? tr("Finish the current edit, then run the check again.")
          : check(map));
    }
    catch (const std::invalid_argument& e)
    {
      results->setPlainText(tr("Check incomplete: %1").arg(display(e.what())));
    }
  });
  const auto invalidate = [results] {
    if (!results->document()->isEmpty())
    {
      results->clear();
    }
  };
  const auto changed = [invalidate](const auto&) { invalidate(); };
  m_connections += document.nodesWillChangeNotifier.connect(changed);
  m_connections += document.nodesWillBeRemovedNotifier.connect(changed);
  m_connections += document.nodesWereAddedNotifier.connect(changed);
  m_connections += document.documentDidChangeNotifier.connect(invalidate);
  m_connections += document.documentWillChangeMapNotifier.connect([run, invalidate] {
    run->setEnabled(false);
    invalidate();
  });
  const auto loaded = [&document, run] {
    run->setEnabled(document.map().vmfScene() != nullptr);
  };
  m_connections += document.documentWasLoadedNotifier.connect(loaded);
  loaded();
}
} // namespace tb::ui

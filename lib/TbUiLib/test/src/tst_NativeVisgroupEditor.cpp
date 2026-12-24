/*
 Copyright (C) 2026 SourceBroom contributors
 SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <QAbstractItemModelTester>
#include <QAbstractItemView>
#include <QComboBox>
#include <QElapsedTimer>
#include <QLabel>
#include <QLineEdit>
#include <QPersistentModelIndex>
#include <QPushButton>
#include <QScrollBar>
#include <QSettings>
#include <QSignalSpy>
#include <QSpinBox>
#include <QTest>
#include <QTreeView>
#include <QTreeWidget>

#include "fs/TestEnvironment.h"
#include "mdl/LayerNode.h"
#include "mdl/Map.h"
#include "mdl/Map_Geometry.h"
#include "mdl/Map_NativeVisgroups.h"
#include "mdl/Map_NodeVisibility.h"
#include "mdl/Map_Selection.h"
#include "mdl/TransactionScope.h"
#include "mdl/VmfScene.h"
#include "mdl/WorldNode.h"
#include "ui/CollapsibleTitledPanel.h"
#include "ui/LayerEditor.h"
#include "ui/MapDocument.h"
#include "ui/MapDocumentFixture.h"
#include "ui/MapInspector.h"
#include "ui/NativeVisgroupEditor.h"
#include "ui/NativeVisgroupMemberModel.h"

#include <algorithm>
#include <array>
#include <bit>
#include <fstream>
#include <iostream>
#include <memory>
#include <set>

#include <catch2/catch_test_macros.hpp>

namespace tb::ui
{
namespace
{
const auto config = mdl::MapFixtureConfig{.mapFormat = mdl::MapFormat::SourceVMF};
class VisgroupSettingsScope
{
  QSettings::Format m_previous = QSettings::defaultFormat();

public:
  explicit VisgroupSettingsScope(const std::filesystem::path& path)
  {
    QSettings::setDefaultFormat(QSettings::IniFormat);
    for (const auto scope : {QSettings::UserScope, QSettings::SystemScope})
    {
      QSettings::setPath(
        QSettings::IniFormat, scope, QString::fromStdString(path.string()));
    }
  }
  ~VisgroupSettingsScope() { QSettings::setDefaultFormat(m_previous); }
};
void write(const std::filesystem::path& path, const std::string& bytes)
{
  auto stream = std::ofstream{path, std::ios::binary};
  stream << bytes;
}
std::string serialize(const mdl::Map& map)
{
  return map.vmfScene()->serialize(map.worldNode());
}
template <typename T>
T* child(QWidget& editor, const char* name)
{
  auto* result = editor.findChild<T*>(name);
  REQUIRE(result);
  return result;
}
void click(QWidget& editor, const char* name)
{
  child<QPushButton>(editor, name)->click();
}
void edit(QWidget& editor, const char* value)
{
  auto* field = child<QLineEdit>(editor, "visgroupName");
  field->selectAll();
  QTest::keyClicks(field, value);
}
const auto minimal = std::string{
  "visgroups { visgroup { name Loaded visgroupid 007 color \"1 2 3\" } }\n"
  "world { id 1 classname worldspawn }\n"
  "entity { id 0002 classname info_target origin \"0 0 0\" editor { visgroupid 7 } }\n"};
} // namespace
TEST_CASE("NativeVisgroup refresh profiling opt-in", "[.][profiling][visgroups]")
{
  auto env = fs::TestEnvironment{};
  auto settings = VisgroupSettingsScope{env.dir()};
  auto source = std::string{
    "visgroups { visgroup { name Large visgroupid 7 } }\n"
    "world { id 1 classname worldspawn }\n"};
  constexpr auto count = 8192;
  for (auto i = 0; i < count; ++i)
  {
    source += "entity { id " + std::to_string(i + 2)
              + " classname info_target origin \"0 0 0\" editor { visgroupid 7 } }\n";
  }
  write(env.dir() / "large.vmf", source);
  auto fixture = MapDocumentFixture{};
  auto& document = fixture.load(env.dir() / "large.vmf", config);
  REQUIRE(serialize(document.map()) == source);
  auto elapsed = QElapsedTimer{};
  elapsed.start();
  auto editor = NativeVisgroupEditor{document};
  const auto constructionMs = elapsed.elapsed();
  auto* members = child<QAbstractItemView>(editor, "visgroupMembers");
  REQUIRE(members->model()->rowCount() == count);
  auto resets = QSignalSpy{members->model(), &QAbstractItemModel::modelReset};
  elapsed.restart();
  for (auto i = 0; i < 12; ++i)
  {
    document.documentDidChangeNotifier();
    QApplication::processEvents();
    REQUIRE(members->model()->rowCount() == count);
  }
  const auto refreshMs = elapsed.elapsed();
  REQUIRE(resets.count() == 12);
  elapsed.restart();
  for (auto i = 0; i < 12; ++i)
  {
    document.documentDidChangeNotifier();
  }
  REQUIRE(resets.count() == 12);
  QApplication::processEvents();
  REQUIRE(resets.count() == 13);
  const auto burstMs = elapsed.elapsed();
  elapsed.restart();
  for (auto i = 0; i < 12; ++i)
  {
    const auto view = mdl::nativeVisgroupView(document.map());
    REQUIRE(view.metadata.members.size() == count);
  }
  const auto snapshotMs = elapsed.elapsed();
  elapsed.restart();
  for (auto i = 0; i < 12; ++i)
  {
    const auto metadata = mdl::nativeVisgroups(document.map());
    REQUIRE(metadata.members.size() == count);
  }
  const auto admissionMs = elapsed.elapsed();
  auto* filter = child<QLineEdit>(editor, "visgroupMemberFilter");
  elapsed.restart();
  for (auto i = 0; i < 8; ++i)
  {
    filter->setText("8193");
    REQUIRE(members->model()->rowCount() == 1);
    filter->setText("missing");
    REQUIRE(members->model()->rowCount() == 0);
    filter->clear();
    REQUIRE(members->model()->rowCount() == count);
  }
  const auto filterMs = elapsed.elapsed();
  CHECK(serialize(document.map()) == source);
  std::cout << "Native member refresh: " << count << " members, construction "
            << constructionMs << "ms, 12 full refreshes " << refreshMs
            << "ms, 12-notification burst / 1 refresh " << burstMs
            << "ms, 12 observed snapshots " << snapshotMs << "ms, 12 admission snapshots "
            << admissionMs << "ms, 24 list-only filters " << filterMs << "ms\n";
}

TEST_CASE("NativeVisgroup inspection waits for drag commit or cancel", "[vmf][visgroups]")
{
  auto cancel = false;
  SECTION("commit refreshes on the next idle turn") {}
  SECTION("cancel of empty outer transaction refreshes on timer")
  {
    cancel = true;
  }
  auto env = fs::TestEnvironment{};
  auto settings = VisgroupSettingsScope{env.dir()};
  write(env.dir() / "loaded.vmf", minimal);
  auto fixture = MapDocumentFixture{};
  auto& document = fixture.load(env.dir() / "loaded.vmf", config);
  auto& map = document.map();
  auto editor = NativeVisgroupEditor{document};
  auto* tree = child<QTreeWidget>(editor, "visgroupTree");
  auto* create = child<QPushButton>(editor, "visgroupCreate");
  REQUIRE(create->isEnabled());
  mdl::selectNodes(map, {map.worldNode().defaultLayer()->children().front()});
  auto resets = QSignalSpy{tree->model(), &QAbstractItemModel::modelReset};
  REQUIRE(resets.isValid());
  map.startTransaction("Drag", mdl::TransactionScope::LongRunning);
  for (size_t i = 0; i < 3; ++i)
  {
    REQUIRE(mdl::translateSelection(map, {1, 0, 0}));
    QTest::qWait(30);
    CHECK_FALSE(create->isEnabled());
    CHECK(resets.count() == 0);
  }
  if (cancel)
  {
    map.cancelTransaction();
    QTest::qWait(75);
  }
  else
  {
    REQUIRE(map.commitTransaction());
    REQUIRE(QTest::qWaitFor([&] { return create->isEnabled(); }, 1000));
  }
  CHECK(create->isEnabled());
  CHECK(resets.count() > 0);
  if (!cancel)
  {
    map.undoCommand();
  }
  CHECK(serialize(map) == minimal);
}

TEST_CASE("NativeVisgroup UI acted live dispatch", "[vmf][visgroups]")
{
  auto env = fs::TestEnvironment{};
  auto settings = VisgroupSettingsScope{env.dir()};
  write(env.dir() / "loaded.vmf", minimal);
  auto fixture = MapDocumentFixture{};
  auto& document = fixture.load(env.dir() / "loaded.vmf", config);
  auto& map = document.map();
  auto editor = NativeVisgroupEditor{document};
  CHECK(
    QSettings{}.fileName().startsWith(
      QString::fromStdString(env.dir().generic_string())));
  CHECK(serialize(map) == minimal);
  const auto count = map.modificationCount();
  click(editor, "visgroupApply");
  CHECK(map.modificationCount() == count);
  CHECK(serialize(map) == minimal);
  child<QComboBox>(editor, "visgroupParent")->setCurrentIndex(1);
  edit(editor, "invalid self parent");
  click(editor, "visgroupApply");
  CHECK(serialize(map) == minimal);
  CHECK(map.modificationCount() == count);
  child<QComboBox>(editor, "visgroupParent")->setCurrentIndex(0);
  edit(editor, "Live UNSAVED");
  QTest::mouseClick(child<QPushButton>(editor, "visgroupApply"), Qt::LeftButton);
  CHECK(mdl::nativeVisgroups(map).records[0].name == "Live UNSAVED");
  CHECK(serialize(map).find("Live UNSAVED") != std::string::npos);
  CHECK(map.modificationCount() == count + 1);
  CHECK(map.undoCommandName() != nullptr);
}
namespace
{
std::string cube(const int id, const std::string& metadata = {})
{
  const auto planes = std::array<std::string, 6>{
    "(0 0 0) (0 64 0) (0 0 64)",
    "(64 0 0) (64 0 64) (64 64 0)",
    "(0 0 0) (0 0 64) (64 0 0)",
    "(0 64 0) (64 64 0) (0 64 64)",
    "(0 0 0) (64 0 0) (0 64 0)",
    "(0 0 64) (0 64 64) (64 0 64)"};
  auto text = "solid { id " + std::to_string(id) + "\n";
  for (size_t i = 0; i < planes.size(); ++i)
  {
    text += "side { id " + std::to_string(id + int(i) + 1) + " plane \"" + planes[i]
      + "\" material synthetic/grid uaxis \"[1 0 0 0] 0.25\" vaxis \"[0 -1 0 0] 0.25\" rotation 0 lightmapscale 16 }\n";
  }
  return text + metadata + "}\n";
}
std::string familySource()
{
  auto source = std::string{
    "// public loaded family; retained numeric text\n"
    "visgroups { visgroup { name Root visgroupid 007 color \"1 2 3\" visgroup { name Overlap visgroupid 8 color \"4 5 6\" } } visgroup { name Isolated visgroupid 9 color \"7 8 9\" } }\n"
    "world { id 1 classname worldspawn group { id 30 editor { visgroupid 7 } } group { id 31 editor { groupid 30 } }\n"}
    + cube(2, "editor { groupid 31 visgroupid 007 visgroupid 8 }")
    + "}\nentity { id 40 classname info_target origin \"128.000 0 0\" editor { visgroupid 8 visgroupautoshown 0 } connections { OnX \"a,b,,0,-1\" OnX \"c,d,,0,-1\" } }\n"
    "hidden { entity { id 41 classname info_target origin \"192 0 0\" editor { visgroupid 8 } } }\n"
    "entity { id 50 classname func_detail " + cube(60) + cube(70) + "}\n"
    "entity { id 99 classname info_target origin \"256 0 0\" editor { visgroupid 9 } future { token \"-001.250\" } }\n";
  auto crlf = std::string{};
  for (const auto c : source)
  {
    crlf += c == '\n' ? "\r\n" : std::string(1, c);
  }
  return crlf;
}
QTreeWidgetItem* row(QWidget& editor, const std::string& name)
{
  const auto rows =
    child<QTreeWidget>(editor, "visgroupTree")
      ->findItems(QString::fromUtf8(name), Qt::MatchExactly | Qt::MatchRecursive, 0);
  REQUIRE(rows.size() == 1);
  return rows.front();
}
void choose(QWidget& editor, const std::string& name)
{
  child<QTreeWidget>(editor, "visgroupTree")->setCurrentItem(row(editor, name));
}
void chooseMember(QWidget& editor, const mdl::Map& map, const std::string& id)
{
  const auto metadata = mdl::nativeVisgroups(map);
  auto* tree = child<QTreeView>(editor, "visgroupMembers");
  tree->clearSelection();
  for (int i = 0; i < tree->model()->rowCount(); ++i)
  {
    const auto index = tree->model()->index(i, 0);
    if (metadata.members[size_t(index.data(Qt::UserRole).toInt())].nativeId == id)
    {
      tree->setCurrentIndex(index);
      tree->selectionModel()->select(
        index, QItemSelectionModel::Select | QItemSelectionModel::Rows);
      return;
    }
  }
  FAIL("Missing native member row " << id);
}
QString memberText(QWidget& editor, const int column)
{
  auto* tree = child<QTreeView>(editor, "visgroupMembers");
  return tree->currentIndex().siblingAtColumn(column).data().toString();
}
mdl::NativeVisgroupMember member(const mdl::Map& map, const std::string& id)
{
  const auto metadata = mdl::nativeVisgroups(map);
  const auto found =
    std::ranges::find(metadata.members, id, &mdl::NativeVisgroupMember::nativeId);
  REQUIRE(found != metadata.members.end());
  return *found;
}
mdl::Node* node(mdl::Map& map, const std::string& id)
{
  mdl::Node* result = nullptr;
  const auto target = member(map, id).id;
  const auto visit = [&](auto&& self, mdl::Node& current) -> void {
    if (map.vmfScene()->registeredVisgroupMember(current) == target)
    {
      result = &current;
    }
    for (auto* child : current.children())
    {
      self(self, *child);
    }
  };
  visit(visit, map.worldNode());
  REQUIRE(result);
  return result;
}
void parentChoice(QWidget& editor, const std::string& nativeId)
{
  auto* combo = child<QComboBox>(editor, "visgroupParent");
  for (int i = 0; i < combo->count(); ++i)
  {
    if (combo->itemText(i).endsWith("[" + QString::fromStdString(nativeId) + "]"))
    {
      combo->setCurrentIndex(i);
      return;
    }
  }
  FAIL("Missing visgroup parent " << nativeId);
}
void waitForInspection(QWidget& editor)
{
  auto* create = child<QPushButton>(editor, "visgroupCreate");
  REQUIRE(QTest::qWaitFor([&] { return create->isEnabled(); }, 1000));
}
} // namespace

TEST_CASE(
  "NativeVisgroup layers create and assign in a VMF without visgroups",
  "[vmf][visgroups]")
{
  auto env = fs::TestEnvironment{};
  auto settings = VisgroupSettingsScope{env.dir()};
  const auto original = "world { id 1 classname worldspawn\n" + cube(2) + "}\n";
  write(env.dir() / "plain.vmf", original);
  auto fixture = MapDocumentFixture{};
  auto& document = fixture.load(env.dir() / "plain.vmf", config);
  auto& map = document.map();
  auto editor = NativeVisgroupEditor{document};
  auto* name = child<QLineEdit>(editor, "visgroupNewName");
  auto* create = child<QPushButton>(editor, "visgroupCreate");
  REQUIRE(name->isEnabled());
  REQUIRE(create->isEnabled());
  mdl::selectNodes(map, {node(map, "2")});
  const auto count = map.modificationCount();
  name->setText("Stale");
  create->pressed();
  name->setText("Surf ramps");
  create->clicked();
  CHECK(serialize(map) == original);
  QTest::keyClick(name, Qt::Key_Return);
  const auto added = mdl::nativeVisgroups(map);
  REQUIRE(added.records.size() == 1);
  CHECK(added.records.front().name == "Surf ramps");
  CHECK(map.modificationCount() == count + 1);
  const auto created = serialize(map);
  click(editor, "visgroupAssignSelection");
  CHECK(member(map, "2").memberships == std::vector{added.records.front().nativeId});
  const auto assigned = serialize(map);
  REQUIRE(map.saveAs(env.dir() / "saved.vmf").is_success());
  auto reopenedFixture = MapDocumentFixture{};
  auto& reopened = reopenedFixture.load(env.dir() / "saved.vmf", config).map();
  CHECK(serialize(reopened) == assigned);
  const auto saved = mdl::nativeVisgroups(reopened);
  REQUIRE(saved.records.size() == 1);
  CHECK(saved.records.front().name == "Surf ramps");
  CHECK(member(reopened, "2").memberships == member(map, "2").memberships);
  map.undoCommand();
  CHECK(serialize(map) == created);
  map.undoCommand();
  CHECK(serialize(map) == original);
  map.redoCommand();
  map.redoCommand();
  CHECK(serialize(map) == assigned);
}

TEST_CASE(
  "NativeVisgroup layers keep the ordinary layer editor for non-VMF maps", "[visgroups]")
{
  auto env = fs::TestEnvironment{};
  auto settings = VisgroupSettingsScope{env.dir()};
  auto fixture = MapDocumentFixture{};
  auto inspector = MapInspector{fixture.create()};
  inspector.show();
  auto* layers = inspector.findChild<LayerEditor*>();
  REQUIRE(layers);
  CHECK(layers->isVisible());
  CHECK_FALSE(
    child<CollapsibleTitledPanel>(inspector, "sourceMapVisgroupsSection")->isVisible());
}

TEST_CASE(
  "NativeVisgroup visible notifications coalesce and immediately freeze stale intent",
  "[vmf][visgroups]")
{
  auto env = fs::TestEnvironment{};
  auto settings = VisgroupSettingsScope{env.dir()};
  const auto original = familySource();
  write(env.dir() / "idle.vmf", original);
  auto fixture = MapDocumentFixture{};
  auto& document = fixture.load(env.dir() / "idle.vmf", config);
  auto editor = NativeVisgroupEditor{document};
  editor.show();
  QApplication::processEvents();
  chooseMember(editor, document.map(), "2");
  auto* tree = child<QTreeView>(editor, "visgroupMembers");
  auto* apply = child<QPushButton>(editor, "visgroupApply");
  auto resets = QSignalSpy{tree->model(), &QAbstractItemModel::modelReset};
  REQUIRE(resets.isValid());
  const auto old = QPersistentModelIndex{tree->currentIndex()};
  const auto count = document.map().modificationCount();
  edit(editor, "Old pressed name");
  apply->pressed();
  for (auto i = 0; i < 12; ++i)
  {
    document.documentDidChangeNotifier();
    CHECK_FALSE(apply->isEnabled());
    CHECK(resets.count() == 0);
  }
  CHECK(old.isValid()); // Only display storage is retained, never live authority.
  // Row switches, highlights and list-only filtering must not thaw stale bindings.
  choose(editor, "Overlap");
  child<QLineEdit>(editor, "visgroupMemberFilter")->setText("2");
  chooseMember(editor, document.map(), "2");
  for (const auto* name :
       {"visgroupCreate",
        "visgroupApply",
        "visgroupSetColor",
        "visgroupDelete",
        "visgroupShow",
        "visgroupHide",
        "visgroupAssignSelection",
        "visgroupUnassignSelection",
        "visgroupAssignMembers",
        "visgroupUnassignMembers"})
  {
    auto* button = child<QPushButton>(editor, name);
    CHECK_FALSE(button->isEnabled());
    // Even directly emitted signals cannot dispatch a stale snapshot.
    button->pressed();
    button->clicked();
  }
  CHECK(serialize(document.map()) == original);
  CHECK(document.map().modificationCount() == count);
  resets.clear();
  waitForInspection(editor);
  CHECK(resets.count() == 1);
  CHECK_FALSE(old.isValid());
  CHECK(memberText(editor, 0).contains("2"));
  CHECK(child<QLineEdit>(editor, "visgroupMemberFilter")->text() == "2");
  // An old release cannot turn into a fresh press after the queued refresh.
  apply->clicked();
  CHECK(serialize(document.map()) == original);
  edit(editor, "Deliberate fresh name");
  apply->click();
  CHECK(mdl::nativeVisgroups(document.map()).records[1].name == "Deliberate fresh name");
  document.map().undoCommand();
  waitForInspection(editor);
  CHECK(serialize(document.map()) == original);
}

TEST_CASE(
  "NativeVisgroup idle inspection observes latest history and session visibility",
  "[vmf][visgroups]")
{
  auto env = fs::TestEnvironment{};
  auto settings = VisgroupSettingsScope{env.dir()};
  write(env.dir() / "idle.vmf", minimal);
  auto fixture = MapDocumentFixture{};
  auto& document = fixture.load(env.dir() / "idle.vmf", config);
  auto& map = document.map();
  auto editor = NativeVisgroupEditor{document};
  editor.show();
  QApplication::processEvents();
  chooseMember(editor, map, "2");
  auto* tree = child<QTreeView>(editor, "visgroupMembers");
  auto resets = QSignalSpy{tree->model(), &QAbstractItemModel::modelReset};
  const auto count = map.modificationCount();
  SECTION("authored membership and undo redo are fresh after the idle turn")
  {
    auto request = mdl::NativeVisgroupRequest{mdl::nativeVisgroups(map)};
    request.memberships.push_back({{member(map, "2").id}, request.records[0].key, false});
    REQUIRE(
      mdl::applyNativeVisgroups(map, request).status
      == mdl::NativeVisgroupApplyStatus::Changed);
    map.undoCommand();
    map.redoCommand();
    CHECK(resets.count() == 0);
    CHECK(memberText(editor, 1) == "7");
    waitForInspection(editor);
    CHECK(resets.count() == 1);
    CHECK(memberText(editor, 1).isEmpty());
    map.undoCommand();
    CHECK_FALSE(child<QPushButton>(editor, "visgroupCreate")->isEnabled());
    waitForInspection(editor);
    CHECK(memberText(editor, 1) == "7");
  }
  SECTION("nonmodifying session visibility refreshes after commit and undo")
  {
    mdl::hideNodes(map, {node(map, "2")});
    CHECK_FALSE(child<QPushButton>(editor, "visgroupCreate")->isEnabled());
    CHECK(resets.count() == 0);
    waitForInspection(editor);
    CHECK(resets.count() == 1);
    CHECK(memberText(editor, 2).contains("Session hidden"));
    CHECK(map.modificationCount() == count);
    map.undoCommand();
    waitForInspection(editor);
    CHECK(memberText(editor, 2).contains("Session shown"));
  }
  SECTION("nested drag commit or cancellation never publishes intermediate rows")
  {
    auto cancel = false;
    SECTION("commit") {}
    SECTION("cancel")
    {
      cancel = true;
    }
    mdl::selectNodes(map, {node(map, "2")});
    map.startTransaction("Outer drag", mdl::TransactionScope::LongRunning);
    for (auto i = 0; i < 3; ++i)
    {
      map.startTransaction("Inner drag", mdl::TransactionScope::Oneshot);
      REQUIRE(mdl::translateSelection(map, {1, 0, 0}));
      REQUIRE(map.commitTransaction());
      QTest::qWait(30);
      CHECK(resets.count() == 0);
      CHECK_FALSE(child<QPushButton>(editor, "visgroupCreate")->isEnabled());
      choose(editor, "Loaded");
      CHECK_FALSE(child<QPushButton>(editor, "visgroupApply")->isEnabled());
    }
    if (cancel)
    {
      map.cancelTransaction();
    }
    else
    {
      REQUIRE(map.commitTransaction());
    }
    waitForInspection(editor);
    CHECK(resets.count() == 1);
    if (!cancel)
    {
      map.undoCommand();
      waitForInspection(editor);
    }
  }
  CHECK(serialize(map) == minimal);
}

TEST_CASE(
  "NativeVisgroup queued inspection cannot outlive reload hiding or destruction",
  "[vmf][visgroups]")
{
  auto env = fs::TestEnvironment{};
  auto settings = VisgroupSettingsScope{env.dir()};
  write(env.dir() / "old.vmf", minimal);
  auto replacement = minimal;
  replacement.replace(replacement.find("Loaded"), 6, "Fresh");
  write(env.dir() / "new.vmf", replacement);
  auto fixture = MapDocumentFixture{};
  auto& document = fixture.load(env.dir() / "old.vmf", config);
  auto top = QWidget{};
  auto pane = QWidget{&top};
  auto editor = std::make_unique<NativeVisgroupEditor>(document, &pane);
  top.show();
  QApplication::processEvents();
  chooseMember(*editor, document.map(), "2");
  auto* tree = child<QTreeView>(*editor, "visgroupMembers");
  auto resets = QSignalSpy{tree->model(), &QAbstractItemModel::modelReset};
  auto* create = child<QPushButton>(*editor, "visgroupCreate");
  create->pressed();
  document.documentDidChangeNotifier();
  REQUIRE_FALSE(create->isEnabled());
  SECTION("hidden ancestor waits until show and reload drops old numeric identities")
  {
    pane.hide();
    REQUIRE(document
              .load(
                config.environmentConfig,
                config.gameInfo,
                *config.mapFormat,
                vm::bbox3d{8192},
                env.dir() / "new.vmf")
              .is_success());
    QTest::qWait(50);
    CHECK(resets.count() == 0);
    CHECK(row(*editor, "Loaded"));
    CHECK_FALSE(create->isEnabled());
    pane.show();
    waitForInspection(*editor);
    CHECK(resets.count() == 1);
    CHECK(row(*editor, "Fresh"));
    CHECK_FALSE(tree->currentIndex().isValid());
    CHECK(tree->selectionModel()->selectedRows().empty());
    create->clicked();
    CHECK(serialize(document.map()) == replacement);
  }
  SECTION("queued work cannot thaw a reloaded read-only document")
  {
    REQUIRE(document
              .load(
                config.environmentConfig,
                config.gameInfo,
                *config.mapFormat,
                vm::bbox3d{8192},
                env.dir() / "new.vmf",
                true)
              .is_success());
    QTest::qWait(50);
    CHECK(resets.count() == 1);
    CHECK(row(*editor, "Fresh"));
    CHECK_FALSE(tree->currentIndex().isValid());
    CHECK_FALSE(create->isEnabled());
    create->pressed();
    create->clicked();
    CHECK(serialize(document.map()) == replacement);
  }
  SECTION("empty outer cancellation is eventually observed without a final edit")
  {
    document.map().startTransaction("Empty drag", mdl::TransactionScope::LongRunning);
    QTest::qWait(50);
    CHECK(resets.count() == 0);
    CHECK_FALSE(create->isEnabled());
    document.map().cancelTransaction();
    waitForInspection(*editor);
    CHECK(resets.count() == 1);
    CHECK(serialize(document.map()) == minimal);
  }
  SECTION("destruction cancels the owned timer and all notifier connections")
  {
    editor.reset();
    document.documentDidChangeNotifier();
    QTest::qWait(50);
    CHECK(serialize(document.map()) == minimal);
  }
}

TEST_CASE("NativeVisgroup UI explicit RGB dispatch and exact history", "[vmf][visgroups]")
{
  auto env = fs::TestEnvironment{};
  auto settings = VisgroupSettingsScope{env.dir()};
  const auto original = familySource();
  write(env.dir() / "rgb.vmf", original);
  auto fixture = MapDocumentFixture{};
  auto& document = fixture.load(env.dir() / "rgb.vmf", config);
  auto& map = document.map();
  auto editor = NativeVisgroupEditor{document};
  // An actual existing UI action controls the absent-new-controls RED.
  edit(editor, "RGB control acted");
  click(editor, "visgroupApply");
  CHECK(mdl::nativeVisgroups(map).records[0].name == "RGB control acted");
  CHECK(serialize(map).find("color \"1 2 3\"") != std::string::npos);
  map.undoCommand();
  waitForInspection(editor);
  CHECK(serialize(map) == original);
  auto* red = child<QSpinBox>(editor, "visgroupRed");
  auto* green = child<QSpinBox>(editor, "visgroupGreen");
  auto* blue = child<QSpinBox>(editor, "visgroupBlue");
  auto* set = child<QPushButton>(editor, "visgroupSetColor");
  CHECK(red->value() == 1);
  CHECK(green->value() == 2);
  CHECK(blue->value() == 3);
  CHECK(row(editor, "Root")->text(2) == "1 2 3");
  const auto count = map.modificationCount();
  SECTION("name edits do not author draft RGB; explicit Set saves and replays")
  {
    red->setValue(17);
    green->setValue(0);
    blue->setValue(255);
    edit(editor, "Name only");
    click(editor, "visgroupApply");
    CHECK(
      mdl::nativeVisgroups(map).records[0].color == mdl::NativeVisgroupColor{1, 2, 3});
    CHECK(serialize(map).find("color \"1 2 3\"") != std::string::npos);
    map.undoCommand();
    waitForInspection(editor);
    CHECK(serialize(map) == original);
    red->setValue(17);
    green->setValue(0);
    blue->setValue(255);
    set->click();
    CHECK(
      mdl::nativeVisgroups(map).records[0].color == mdl::NativeVisgroupColor{17, 0, 255});
    CHECK(map.modificationCount() == count + 1);
    CHECK(row(editor, "Root")->text(2) == "17 0 255");
    const auto saved = serialize(map);
    CHECK(saved != original);
    REQUIRE(map.saveAs(env.dir() / "rgb-saved.vmf").is_success());
    auto reopenedFixture = MapDocumentFixture{};
    auto& reopened = reopenedFixture.load(env.dir() / "rgb-saved.vmf", config);
    CHECK(serialize(reopened.map()) == saved);
    CHECK(
      mdl::nativeVisgroups(reopened.map()).records[0].color
      == mdl::NativeVisgroupColor{17, 0, 255});
    map.undoCommand();
    CHECK(serialize(map) == original);
    map.redoCommand();
    waitForInspection(editor);
    CHECK(serialize(map) == saved);
    CHECK(red->value() == 17);
  }
  SECTION("new record has no invented RGB until explicit Set")
  {
    click(editor, "visgroupCreate");
    choose(editor, "New visgroup");
    CHECK_FALSE(mdl::nativeVisgroups(map).records.back().color);
    CHECK(child<QLabel>(editor, "visgroupColorState")->text().contains("not stored"));
    CHECK(red->value() == 255);
    CHECK(green->value() == 255);
    CHECK(blue->value() == 255);
    const auto created = serialize(map);
    click(editor, "visgroupApply");
    CHECK(serialize(map) == created);
    CHECK_FALSE(mdl::nativeVisgroups(map).records.back().color);
    set->click();
    CHECK(
      mdl::nativeVisgroups(map).records.back().color
      == mdl::NativeVisgroupColor{255, 255, 255});
    CHECK(serialize(map) != created);
    map.undoCommand();
    CHECK(serialize(map) == created);
    map.undoCommand();
    CHECK(serialize(map) == original);
  }
  SECTION("press-time color action cannot retarget another row")
  {
    red->setValue(99);
    Q_EMIT set->pressed();
    choose(editor, "Overlap");
    Q_EMIT set->clicked();
    CHECK(serialize(map) == original);
    CHECK(map.modificationCount() == count);
    CHECK(child<QLabel>(editor, "visgroupStatus")->text().contains("Stale"));
  }
}

TEST_CASE("NativeVisgroup UI early child moves behind retained roots", "[vmf][visgroups]")
{
  auto env = fs::TestEnvironment{};
  auto settings = VisgroupSettingsScope{env.dir()};
  const auto original = familySource();
  write(env.dir() / "family.vmf", original);
  auto fixture = MapDocumentFixture{};
  auto& document = fixture.load(env.dir() / "family.vmf", config);
  auto& map = document.map();
  auto editor = NativeVisgroupEditor{document};
  const auto count = map.modificationCount();
  choose(editor, "Overlap");
  child<QComboBox>(editor, "visgroupParent")->setCurrentIndex(0);
  click(editor, "visgroupApply");
  CHECK(row(editor, "Overlap")->parent() == nullptr);
  auto roots = std::vector<std::string>{};
  for (const auto& record : mdl::nativeVisgroups(map).records)
  {
    if (!record.parent)
    {
      roots.push_back(record.nativeId);
    }
  }
  REQUIRE(roots == std::vector<std::string>{"7", "9", "8"});
  CHECK(map.modificationCount() == count + 1);
  const auto saved = serialize(map);
  CHECK(saved != original);
  REQUIRE(map.saveAs(env.dir() / "reparented.vmf").is_success());
  auto reopenedFixture = MapDocumentFixture{};
  auto& reopened = reopenedFixture.load(env.dir() / "reparented.vmf", config);
  CHECK(serialize(reopened.map()) == saved);
  const auto records = mdl::nativeVisgroups(reopened.map()).records;
  REQUIRE(records.size() == 3);
  CHECK(records.back().nativeId == "8");
  CHECK_FALSE(records.back().parent.has_value());
  map.undoCommand();
  CHECK(serialize(map) == original);
}

TEST_CASE(
  "NativeVisgroup UI loaded complete family and continued saved history",
  "[vmf][visgroups]")
{
  auto env = fs::TestEnvironment{};
  auto settings = VisgroupSettingsScope{env.dir()};
  const auto original = familySource();
  write(env.dir() / "family.vmf", original);
  auto fixture = MapDocumentFixture{};
  auto& document = fixture.load(env.dir() / "family.vmf", config);
  auto& map = document.map();
  auto editor = NativeVisgroupEditor{document};
  CHECK(serialize(map) == original);
  REQUIRE(mdl::nativeVisgroups(map).refusalReason.empty());
  REQUIRE(member(map, "2").editable);
  REQUIRE(member(map, "60").editable);
  REQUIRE_FALSE(member(map, "99").editable);
  choose(editor, "Root");
  edit(editor, "Renamed root");
  click(editor, "visgroupApply");
  CHECK(mdl::nativeVisgroups(map).records[0].name == "Renamed root");
  CHECK(child<QLabel>(editor, "visgroupSummary")->text().contains("not set"));
  parentChoice(editor, "7");
  click(editor, "visgroupCreate");
  const auto afterCreate = mdl::nativeVisgroups(map);
  REQUIRE(afterCreate.records.size() == 4);
  const auto newRecord = afterCreate.records.back();
  choose(editor, "New visgroup");
  edit(editor, "New child");
  click(editor, "visgroupApply");
  choose(editor, "Overlap");
  parentChoice(editor, newRecord.nativeId);
  click(editor, "visgroupApply");
  CHECK(row(editor, "Overlap")->parent() == row(editor, "New child"));
  chooseMember(editor, map, "60");
  click(editor, "visgroupAssignMembers");
  CHECK(member(map, "60").memberships == std::vector<std::string>{"8"});
  CHECK(member(map, "50").memberships.empty());
  CHECK(member(map, "70").memberships.empty());
  CHECK(memberText(editor, 0).contains("owner 50"));
  choose(editor, "Renamed root");
  chooseMember(editor, map, "50");
  click(editor, "visgroupAssignMembers");
  mdl::selectNodes(map, {node(map, "70")});
  click(editor, "visgroupUnassignSelection");
  CHECK(member(map, "70").memberships.empty());
  CHECK(member(map, "50").memberships == std::vector<std::string>{"7"});
  click(editor, "visgroupAssignSelection");
  CHECK(member(map, "50").memberships == std::vector<std::string>{"7"});
  CHECK(member(map, "60").memberships.size() == 2);
  CHECK(member(map, "70").memberships == std::vector<std::string>{"7"});
  const auto beforeHide = serialize(map);
  click(editor, "visgroupHide");
  CHECK(member(map, "2").manualShown == false);
  CHECK(member(map, "60").manualShown == false);
  CHECK(map.selection().nodes.empty());
  choose(editor, "Overlap");
  click(editor, "visgroupShow");
  CHECK(member(map, "2").manualShown == true);
  CHECK(member(map, "60").manualShown == true);
  CHECK(member(map, "70").manualShown == false);
  CHECK(member(map, "40").autoShown == false);
  CHECK(member(map, "41").wrapperHidden);
  CHECK(node(map, "2")->effectiveNativeVisibility().manual);
  CHECK_FALSE(node(map, "40")->visible());
  CHECK_FALSE(node(map, "41")->visible());
  CHECK(
    child<QLabel>(editor, "visgroupSummary")
      ->text()
      .contains("effectively native hidden"));
  chooseMember(editor, map, "2");
  click(editor, "visgroupUnassignMembers");
  CHECK(member(map, "2").memberships == std::vector<std::string>{"7"});
  map.undoCommand();
  CHECK(member(map, "2").memberships.size() == 2);
  map.redoCommand();
  waitForInspection(editor);
  choose(editor, "Isolated");
  const auto protectedBefore = serialize(map);
  const auto protectedCount = map.modificationCount();
  click(editor, "visgroupHide");
  CHECK(serialize(map) == protectedBefore);
  CHECK(map.modificationCount() == protectedCount);
  CHECK_FALSE(child<QLabel>(editor, "visgroupStatus")->text().isEmpty());
  click(editor, "visgroupDelete");
  CHECK(serialize(map) == protectedBefore);
  choose(editor, "New child");
  click(editor, "visgroupDelete");
  CHECK(mdl::nativeVisgroups(map).records.size() == 2);
  CHECK(member(map, "60").memberships == std::vector<std::string>{"7"});
  CHECK(member(map, "40").memberships.empty());
  const auto savedBytes = serialize(map);
  CHECK(savedBytes.find("OnX \"a,b,,0,-1\" OnX \"c,d,,0,-1\"") != std::string::npos);
  CHECK(savedBytes.find("-001.250") != std::string::npos);
  CHECK(savedBytes.find("128.000") != std::string::npos);
  REQUIRE(map.saveAs(env.dir() / "saved.vmf").is_success());
  CHECK(serialize(map) == savedBytes);
  auto reopenedFixture = MapDocumentFixture{};
  auto& reopened = reopenedFixture.load(env.dir() / "saved.vmf", config);
  auto reopenedEditor = NativeVisgroupEditor{reopened};
  CHECK(serialize(reopened.map()) == savedBytes);
  choose(reopenedEditor, "Renamed root");
  edit(reopenedEditor, "Continued");
  click(reopenedEditor, "visgroupApply");
  CHECK(mdl::nativeVisgroups(reopened.map()).records[0].name == "Continued");
  reopened.map().undoCommand();
  CHECK(serialize(reopened.map()) == savedBytes);
  while (map.undoCommandName())
  {
    map.undoCommand();
  }
  CHECK(serialize(map) == original);
  waitForInspection(editor);
  CHECK(child<QLineEdit>(editor, "visgroupName")->text() == "Root");
  while (map.redoCommandName())
  {
    map.redoCommand();
  }
  CHECK(serialize(map) == savedBytes);
  CHECK(beforeHide != savedBytes);
}
TEST_CASE(
  "NativeVisgroup UI press identity stale scope and explicit name bytes",
  "[vmf][visgroups]")
{
  auto env = fs::TestEnvironment{};
  auto settings = VisgroupSettingsScope{env.dir()};
  auto original = minimal;
  original.replace(
    original.find("Loaded"), 6, std::string{"bad"} + std::bit_cast<char>(uint8_t{255}));
  write(env.dir() / "raw.vmf", original);
  auto fixture = MapDocumentFixture{};
  auto& document = fixture.load(env.dir() / "raw.vmf", config);
  auto editor = NativeVisgroupEditor{document};
  click(editor, "visgroupApply");
  CHECK(serialize(document.map()) == original);
  click(editor, "visgroupCreate");
  CHECK(
    mdl::nativeVisgroups(document.map()).records[0].name
    == std::string{"bad"} + std::bit_cast<char>(uint8_t{255}));
  document.map().undoCommand();
  waitForInspection(editor);
  CHECK(serialize(document.map()) == original);
  click(editor, "visgroupCreate");
  auto* apply = child<QPushButton>(editor, "visgroupApply");
  edit(editor, "queued");
  QTest::mousePress(apply, Qt::LeftButton);
  SECTION("undo revision")
  {
    document.map().undoCommand();
    document.map().redoCommand();
  }
  SECTION("same name recreation")
  {
    auto request = mdl::NativeVisgroupRequest{mdl::nativeVisgroups(document.map())};
    request.records.clear();
    REQUIRE(
      mdl::applyNativeVisgroups(document.map(), request).status
      == mdl::NativeVisgroupApplyStatus::Changed);
    request = mdl::NativeVisgroupRequest{mdl::nativeVisgroups(document.map())};
    request.records.push_back({mdl::NativeVisgroupDraftKey{1}, std::nullopt, "Loaded"});
    REQUIRE(
      mdl::applyNativeVisgroups(document.map(), request).status
      == mdl::NativeVisgroupApplyStatus::Changed);
  }
  SECTION("document replacement")
  {
    REQUIRE(document
              .load(
                config.environmentConfig,
                config.gameInfo,
                *config.mapFormat,
                vm::bbox3d{8192},
                env.dir() / "raw.vmf")
              .is_success());
  }
  SECTION("row switch")
  {
    auto* tree = child<QTreeWidget>(editor, "visgroupTree");
    REQUIRE(tree->currentItem() == row(editor, "New visgroup"));
    tree->setCurrentItem(tree->topLevelItem(0));
  }
  const auto before = serialize(document.map());
  const auto count = document.map().modificationCount();
  QTest::mouseRelease(apply, Qt::LeftButton);
  CHECK(serialize(document.map()) == before);
  CHECK(document.map().modificationCount() == count);
  CHECK_FALSE(apply->isDown()); // Invalidation cancels an actual Qt mouse press.
  waitForInspection(editor);
  edit(editor, "Explicit replacement");
  click(editor, "visgroupApply");
  CHECK(child<QLineEdit>(editor, "visgroupName")->text() == "Explicit replacement");
  const auto crossBefore = serialize(document.map());
  auto* create = child<QPushButton>(editor, "visgroupCreate");
  auto* remove = child<QPushButton>(editor, "visgroupDelete");
  QTest::mousePress(create, Qt::LeftButton);
  QTest::mousePress(remove, Qt::LeftButton);
  QTest::mouseRelease(create, Qt::LeftButton);
  CHECK(serialize(document.map()) == crossBefore);
  // Cancel the still-down other button, then a fresh matched delete must act.
  QTest::mouseRelease(remove, Qt::LeftButton);
  CHECK(serialize(document.map()) == crossBefore);
  remove->click();
  CHECK(serialize(document.map()) != crossBefore);
}

TEST_CASE("NativeVisgroup member model is read-only observation", "[vmf][visgroups]")
{
  auto env = fs::TestEnvironment{};
  auto settings = VisgroupSettingsScope{env.dir()};
  const auto original = familySource();
  write(env.dir() / "members.vmf", original);
  write(env.dir() / "replacement.vmf", minimal);
  auto fixture = MapDocumentFixture{};
  auto& document = fixture.load(env.dir() / "members.vmf", config);
  const auto count = document.map().modificationCount();
  auto view =
    std::make_shared<mdl::NativeVisgroupView>(mdl::nativeVisgroupView(document.map()));
  auto model = NativeVisgroupMemberModel{};
  auto tester = QAbstractItemModelTester{
    &model, QAbstractItemModelTester::FailureReportingMode::Fatal};
  CHECK(model.rowCount() == 0);
  CHECK(model.columnCount() == 3);
  CHECK_FALSE(model.memberId({}));
  CHECK_FALSE(model.data({}).isValid());
  model.setView(view);
  const auto modelIndex = [&](const std::string& id) {
    const auto index = model.indexForMember(member(document.map(), id).id);
    REQUIRE(index.isValid());
    return index;
  };

  SECTION(
    "flat rows retain full owner, native and session visibility and accessible text")
  {
    CHECK(model.columnCount(model.index(0, 0)) == 0);
    CHECK(model.rowCount(model.index(0, 0)) == 0);
    CHECK_FALSE(model.index(0, 0).parent().isValid());
    CHECK_FALSE(model.index(0, 3).isValid());
    CHECK(model.headerData(0, Qt::Horizontal).toString() == "Member / owner");
    CHECK(model.headerData(1, Qt::Horizontal).toString() == "Direct references");
    CHECK(model.headerData(2, Qt::Horizontal).toString() == "Visibility / protection");
    CHECK_FALSE(model.headerData(3, Qt::Horizontal).isValid());
    CHECK_FALSE(model.headerData(0, Qt::Vertical).isValid());
    auto other = NativeVisgroupMemberModel{};
    other.setView(view);
    CHECK_FALSE(model.data(other.index(0, 0)).isValid());
    CHECK_FALSE(model.memberId(other.index(0, 0)));
    for (auto row = 0; row < model.rowCount(); ++row)
    {
      const auto index = model.index(row, 0);
      const auto metadataRow = std::size_t(index.data(Qt::UserRole).toInt());
      CHECK(model.memberId(index) == view->metadata.members[metadataRow].id);
      CHECK(model.indexForMember(view->metadata.members[metadataRow].id) == index);
      for (auto column = 0; column < model.columnCount(); ++column)
      {
        const auto cell = index.siblingAtColumn(column);
        CHECK_FALSE(model.flags(cell).testFlag(Qt::ItemIsEditable));
        CHECK_FALSE(model.setData(cell, "accidental edit"));
        CHECK(cell.data(Qt::AccessibleTextRole) == cell.data());
        CHECK(cell.data(Qt::AccessibleDescriptionRole) == cell.data());
        CHECK(cell.data(Qt::ToolTipRole) == cell.data());
      }
    }
    CHECK(modelIndex("60").data().toString().contains("owner 50"));
    CHECK(modelIndex("2").siblingAtColumn(1).data().toString() == "7, 8");
    const auto hidden = modelIndex("41").siblingAtColumn(2).data().toString();
    CHECK(hidden.contains("wrapper hidden"));
    CHECK(hidden.contains("including inherited): wrapper"));
    CHECK(modelIndex("40").siblingAtColumn(2).data().toString().contains("automatic"));
    const auto group = modelIndex("30");
    const auto& observation =
      view->members[std::size_t(group.data(Qt::UserRole).toInt())];
    CHECK(group.siblingAtColumn(2).data().toString().contains(
      observation.sessionVisible
        ? (*observation.sessionVisible ? "Session shown" : "Session hidden")
        : "Session unknown"));
  }
  SECTION(
    "all-term filters use native IDs, owners and direct references without retargeting")
  {
    const auto active = model.activeMemberCount();
    REQUIRE(active == model.rowCount());
    auto resets = QSignalSpy{&model, &QAbstractItemModel::modelReset};
    const auto old = QPersistentModelIndex{model.index(0, 0)};
    model.setFilter("50");
    REQUIRE(model.rowCount() == 3); // Owner and its two internal solids.
    CHECK_FALSE(old.isValid());
    CHECK(model.activeMemberCount() == active);
    model.setFilter("50\t60");
    REQUIRE(model.rowCount() == 1);
    CHECK(model.memberId(model.index(0, 0)) == member(document.map(), "60").id);
    CHECK(model.index(0, 0).data().toString().contains("owner 50"));
    CHECK_FALSE(model.indexForMember(member(document.map(), "50").id).isValid());
    model.setFilter("50\t60");
    CHECK(resets.size() == 2);
    model.setFilter("7 2");
    REQUIRE(model.rowCount() == 1);
    CHECK(model.memberId(model.index(0, 0)) == member(document.map(), "2").id);
    model.setFilter("no such ID");
    CHECK(model.rowCount() == 0);
    CHECK(model.activeMemberCount() == active);
    model.setView(view);
    CHECK(model.rowCount() == 0);
    model.setFilter(" \t\r\n");
    CHECK(model.rowCount() == active);
  }
  SECTION("missing or mismatched observations stay unknown, not another member's state")
  {
    const auto index = modelIndex("40");
    const auto row = std::size_t(index.data(Qt::UserRole).toInt());
    auto missing = std::make_shared<mdl::NativeVisgroupView>(*view);
    missing->members.clear();
    model.setView(missing);
    CHECK(model.data(modelIndex("40").siblingAtColumn(2))
            .toString()
            .contains("Effective native: unknown"));
    CHECK(model.data(modelIndex("40").siblingAtColumn(2))
            .toString()
            .contains("Session unknown"));
    auto mismatched = std::make_shared<mdl::NativeVisgroupView>(*view);
    mismatched->members[row].id = member(document.map(), "41").id;
    model.setView(mismatched);
    CHECK(model.data(modelIndex("40").siblingAtColumn(2))
            .toString()
            .contains("Session unknown"));
  }
  SECTION("inactive and removed members cannot retain indexes or retarget numeric IDs")
  {
    const auto id = member(document.map(), "2").id;
    const auto index = model.indexForMember(id);
    const auto old = QPersistentModelIndex{index};
    auto inactive = std::make_shared<mdl::NativeVisgroupView>(*view);
    inactive->metadata.members[std::size_t(index.data(Qt::UserRole).toInt())].active =
      false;
    const auto before = model.rowCount();
    model.setView(inactive);
    CHECK_FALSE(old.isValid());
    CHECK(model.rowCount() == before - 1);
    CHECK_FALSE(model.indexForMember(id).isValid());
    REQUIRE(document
              .load(
                config.environmentConfig,
                config.gameInfo,
                *config.mapFormat,
                vm::bbox3d{8192},
                env.dir() / "replacement.vmf")
              .is_success());
    model.setView(
      std::make_shared<const mdl::NativeVisgroupView>(
        mdl::nativeVisgroupView(document.map())));
    REQUIRE(model.rowCount() == 1);
    CHECK_FALSE(model.indexForMember(id).isValid());
    CHECK(model.indexForMember(member(document.map(), "2").id).isValid());
    CHECK(serialize(document.map()) == minimal);
    return;
  }
  SECTION("model retains immutable storage independently of caller lifetime")
  {
    const auto identity = modelIndex("60").data();
    const auto id = member(document.map(), "60").id;
    view.reset();
    CHECK(model.indexForMember(id).data() == identity);
    const auto index = QPersistentModelIndex{model.indexForMember(id)};
    model.setView({});
    CHECK_FALSE(index.isValid());
    CHECK(model.rowCount() == 0);
    CHECK_FALSE(model.indexForMember(id).isValid());
  }
  CHECK(serialize(document.map()) == original);
  CHECK(document.map().modificationCount() == count);
}

TEST_CASE(
  "NativeVisgroup member filtering is nonmutating and cancels hidden intent",
  "[vmf][visgroups]")
{
  auto env = fs::TestEnvironment{};
  auto settings = VisgroupSettingsScope{env.dir()};
  const auto original =
    minimal
    + "entity { id 3 classname info_target origin \"32 0 0\" editor { visgroupid 7 } }\n";
  write(env.dir() / "filter.vmf", original);
  auto fixture = MapDocumentFixture{};
  auto& document = fixture.load(env.dir() / "filter.vmf", config);
  auto& map = document.map();
  auto editor = NativeVisgroupEditor{document};
  auto* filter = child<QLineEdit>(editor, "visgroupMemberFilter");
  auto* tree = child<QTreeView>(editor, "visgroupMembers");
  auto* button = child<QPushButton>(editor, "visgroupUnassignMembers");
  CHECK_FALSE(button->isEnabled());
  chooseMember(editor, map, "2");
  REQUIRE(button->isEnabled());
  button->pressed();
  filter->setText("7 2");
  REQUIRE(tree->model()->rowCount() == 1);
  CHECK(memberText(editor, 0).contains("2"));
  button->clicked();
  CHECK(serialize(map) == original);
  CHECK(child<QLabel>(editor, "visgroupStatus")->text().contains("Stale"));
  QTest::keyClick(filter, Qt::Key_Return);
  CHECK(serialize(map) == original);
  button->click();
  CHECK(member(map, "2").memberships.empty());
  CHECK(tree->model()->rowCount() == 0);
  CHECK_FALSE(button->isEnabled());
  map.undoCommand();
  waitForInspection(editor);
  CHECK(tree->model()->rowCount() == 1);
  CHECK_FALSE(tree->currentIndex().isValid());
  CHECK_FALSE(button->isEnabled());
  CHECK(serialize(map) == original);
  chooseMember(editor, map, "2");
  button->pressed();
  filter->setText("absent");
  CHECK(tree->selectionModel()->selectedRows().isEmpty());
  button->clicked();
  CHECK(serialize(map) == original);
  CHECK_FALSE(button->isEnabled());
  CHECK(child<QLabel>(editor, "visgroupMemberCount")->text().contains("0 of 2"));
  filter->clear();
  CHECK_FALSE(tree->currentIndex().isValid());
  CHECK_FALSE(button->isEnabled());
  filter->setText("2");
  click(editor, "visgroupHide");
  CHECK(member(map, "2").manualShown == false);
  CHECK(member(map, "3").manualShown == false);
  map.undoCommand();
  CHECK(serialize(map) == original);
  CHECK(filter->text() == "2");
  REQUIRE(document
            .load(
              config.environmentConfig,
              config.gameInfo,
              *config.mapFormat,
              vm::bbox3d{8192},
              env.dir() / "filter.vmf")
            .is_success());
  CHECK(filter->text() == "2");
  CHECK(tree->model()->rowCount() == 1);
  CHECK_FALSE(tree->currentIndex().isValid());
  CHECK_FALSE(button->isEnabled());
}

TEST_CASE(
  "NativeVisgroup highlighted member changes invalidate pressed actions",
  "[vmf][visgroups]")
{
  auto env = fs::TestEnvironment{};
  auto settings = VisgroupSettingsScope{env.dir()};
  const auto original = familySource();
  write(env.dir() / "members.vmf", original);
  auto fixture = MapDocumentFixture{};
  auto& document = fixture.load(env.dir() / "members.vmf", config);
  auto editor = NativeVisgroupEditor{document};
  chooseMember(editor, document.map(), "2");
  auto* button = child<QPushButton>(editor, "visgroupUnassignMembers");
  button->pressed();
  chooseMember(editor, document.map(), "40");
  button->clicked();
  CHECK(serialize(document.map()) == original);
  CHECK(child<QLabel>(editor, "visgroupStatus")->text().contains("Stale"));
  chooseMember(editor, document.map(), "2");
  button->click();
  CHECK(member(document.map(), "2").memberships == std::vector<std::string>{"8"});
  document.map().undoCommand();
  CHECK(serialize(document.map()) == original);
}

TEST_CASE(
  "NativeVisgroup member rows rebind fresh snapshots and preserve identities",
  "[vmf][visgroups]")
{
  auto env = fs::TestEnvironment{};
  auto settings = VisgroupSettingsScope{env.dir()};
  write(env.dir() / "rows.vmf", minimal);
  auto fixture = MapDocumentFixture{};
  auto& document = fixture.load(env.dir() / "rows.vmf", config);
  auto editor = NativeVisgroupEditor{document};
  auto* tree = child<QTreeView>(editor, "visgroupMembers");
  chooseMember(editor, document.map(), "2");
  const auto old = QPersistentModelIndex{tree->currentIndex()};
  const auto identity = memberText(editor, 0);
  REQUIRE(old.isValid());
  REQUIRE(memberText(editor, 1) == "7");
  click(editor, "visgroupUnassignMembers");
  CHECK_FALSE(old.isValid());
  CHECK(memberText(editor, 0) == identity);
  CHECK(tree->selectionModel()->selectedRows().size() == 1);
  CHECK(memberText(editor, 1).isEmpty());
  CHECK(member(document.map(), "2").memberships.empty());
  document.map().undoCommand();
  waitForInspection(editor);
  CHECK(memberText(editor, 0) == identity);
  CHECK(memberText(editor, 1) == "7");
  CHECK(member(document.map(), "2").memberships == std::vector<std::string>{"7"});
}

TEST_CASE(
  "NativeVisgroup scrolled members retain viewport and selection after edits",
  "[vmf][visgroups]")
{
  auto env = fs::TestEnvironment{};
  auto settings = VisgroupSettingsScope{env.dir()};
  auto source = minimal;
  for (auto i = 3; i < 103; ++i)
  {
    source += "entity { id " + std::to_string(i)
              + " classname info_target origin \"0 0 0\" editor { visgroupid 7 } }\n";
  }
  write(env.dir() / "scroll.vmf", source);
  auto fixture = MapDocumentFixture{};
  auto& document = fixture.load(env.dir() / "scroll.vmf", config);
  auto editor = NativeVisgroupEditor{document};
  editor.resize(700, 650);
  editor.show();
  QApplication::processEvents();
  auto* tree = child<QTreeView>(editor, "visgroupMembers");
  chooseMember(editor, document.map(), "70");
  auto* model = dynamic_cast<NativeVisgroupMemberModel*>(tree->model());
  REQUIRE(model);
  const auto second = model->indexForMember(member(document.map(), "71").id);
  REQUIRE(second.isValid());
  tree->selectionModel()->select(
    second, QItemSelectionModel::Select | QItemSelectionModel::Rows);
  tree->setColumnWidth(2, 1200);
  tree->doItemsLayout();
  tree->verticalScrollBar()->setValue(40);
  tree->horizontalScrollBar()->setValue(25);
  const auto vertical = tree->verticalScrollBar()->value();
  const auto horizontal = tree->horizontalScrollBar()->value();
  REQUIRE(vertical > 0);
  REQUIRE(horizontal > 0);
  const auto top = tree->model()->index(vertical, 0).data();
  const auto current = memberText(editor, 0);
  click(editor, "visgroupUnassignMembers");
  CHECK(tree->model()->index(tree->verticalScrollBar()->value(), 0).data() == top);
  CHECK(tree->horizontalScrollBar()->value() == horizontal);
  CHECK(memberText(editor, 0) == current);
  CHECK(tree->selectionModel()->selectedRows().size() == 2);
  CHECK(member(document.map(), "70").memberships.empty());
  CHECK(member(document.map(), "71").memberships.empty());
  document.map().undoCommand();
  waitForInspection(editor);
  CHECK(tree->model()->index(tree->verticalScrollBar()->value(), 0).data() == top);
  CHECK(tree->horizontalScrollBar()->value() == horizontal);
  CHECK(memberText(editor, 0) == current);
  CHECK(tree->selectionModel()->selectedRows().size() == 2);
  CHECK(serialize(document.map()) == source);
}

TEST_CASE(
  "NativeVisgroup hidden ancestor defers rows but never grants stale actions",
  "[vmf][visgroups]")
{
  auto env = fs::TestEnvironment{};
  auto settings = VisgroupSettingsScope{env.dir()};
  write(env.dir() / "old.vmf", minimal);
  auto replacement = minimal;
  replacement.replace(replacement.find("Loaded"), 6, "Fresh");
  write(env.dir() / "new.vmf", replacement);
  auto fixture = MapDocumentFixture{};
  auto& document = fixture.load(env.dir() / "old.vmf", config);
  auto top = QWidget{};
  auto pane = QWidget{&top};
  auto editor = NativeVisgroupEditor{document, &pane};
  top.resize(700, 800);
  pane.resize(650, 750);
  top.show();
  QApplication::processEvents();
  REQUIRE(editor.isVisible());
  auto* create = child<QPushButton>(editor, "visgroupCreate");
  create->pressed();
  pane.hide();
  REQUIRE(document
            .load(
              config.environmentConfig,
              config.gameInfo,
              *config.mapFormat,
              vm::bbox3d{8192},
              env.dir() / "new.vmf")
            .is_success());
  const auto before = serialize(document.map());
  CHECK_FALSE(create->isEnabled());
  CHECK(child<QTreeWidget>(editor, "visgroupTree")->topLevelItem(0)->text(0) == "Loaded");
  create->clicked();
  CHECK(serialize(document.map()) == before);
  pane.show();
  QApplication::processEvents();
  CHECK(editor.isVisible());
  CHECK(create->isEnabled());
  CHECK(child<QTreeWidget>(editor, "visgroupTree")->topLevelItem(0)->text(0) == "Fresh");
  child<QLineEdit>(editor, "visgroupName")->setText("Current creation");
  create->click();
  CHECK(serialize(document.map()) != before);
}

TEST_CASE(
  "NativeVisgroup UI cross-button press cancels even without first click",
  "[vmf][visgroups]")
{
  auto env = fs::TestEnvironment{};
  auto settings = VisgroupSettingsScope{env.dir()};
  write(env.dir() / "map.vmf", minimal);
  auto fixture = MapDocumentFixture{};
  auto& document = fixture.load(env.dir() / "map.vmf", config);
  auto editor = NativeVisgroupEditor{document};
  auto* create = child<QPushButton>(editor, "visgroupCreate");
  auto* remove = child<QPushButton>(editor, "visgroupDelete");
  const auto before = serialize(document.map());
  // Some styles/focus transitions suppress the first clicked signal entirely.
  create->pressed();
  remove->pressed();
  remove->clicked();
  create->clicked();
  CHECK(serialize(document.map()) == before);
  CHECK(child<QLabel>(editor, "visgroupStatus")->text().contains("Stale"));
  remove->click();
  CHECK(serialize(document.map()) != before);
}

TEST_CASE(
  "NativeVisgroup UI read view inherited session unknown and admission",
  "[vmf][visgroups]")
{
  auto env = fs::TestEnvironment{};
  auto settings = VisgroupSettingsScope{env.dir()};
  const auto original = std::string{
    "visgroups { visgroup { name Root visgroupid 7 color \"1 2 3\" } }\n"
    "world { id 1 classname worldspawn group { id 30 editor { visgroupshown 0 } } }\n"
    "entity { id 40 classname info_target origin \"0 0 0\" editor { groupid 30 "
    "visgroupid 7 visgroupshown 1 } future { x 1 } }\n"
    "entity { id 41 classname info_target origin \"128 0 0\" }\n"};
  write(env.dir() / "view.vmf", original);
  auto fixture = MapDocumentFixture{};
  auto& document = fixture.load(env.dir() / "view.vmf", config);
  auto& map = document.map();
  const auto baseline = mdl::nativeVisgroups(map);
  const auto count = map.modificationCount();
  const auto view = mdl::nativeVisgroupView(map);
  const auto display = [&](const std::string& id) {
    const auto m = member(map, id);
    const auto found =
      std::ranges::find(view.members, m.id, &mdl::NativeVisgroupMemberView::id);
    REQUIRE(found != view.members.end());
    return *found;
  };
  CHECK(display("40").effectiveNativeVisibility->manual);
  CHECK(display("40").sessionVisible == true);
  CHECK_FALSE(display("30").effectiveNativeVisibility.has_value());
  CHECK_FALSE(display("30").sessionVisible.has_value());
  CHECK(display("41").sessionVisible == true);
  CHECK_FALSE(display("41").effectiveNativeVisibility->hidden());
  auto editor = NativeVisgroupEditor{document};
  chooseMember(editor, map, "40");
  const auto selected = memberText(editor, 2);
  CHECK(selected.contains("Own manual shown"));
  CHECK(selected.contains("including inherited): manual"));
  CHECK(selected.contains("Session shown"));
  CHECK(selected.contains("Protected"));
  CHECK(mdl::nativeVisgroups(map).revision == baseline.revision);
  CHECK(map.modificationCount() == count);
  // The actual mixed-scene transaction previously refused session visibility.
  // It must now commit without persisting session state or changing native causes.
  chooseMember(editor, map, "41");
  mdl::hideNodes(map, {node(map, "41")});
  REQUIRE(map.undoCommandName());
  CHECK_FALSE(node(map, "41")->sessionVisible());
  waitForInspection(editor);
  CHECK(memberText(editor, 2).contains("Session hidden"));
  CHECK(serialize(map) == original);
  CHECK(mdl::nativeVisgroups(map).revision == baseline.revision);
  CHECK(map.modificationCount() == count);
  CHECK(node(map, "40")->effectiveNativeVisibility().manual);
  REQUIRE(map.saveAs(env.dir() / "mixed-hidden.vmf").is_success());
  CHECK(serialize(map) == original);
  map.undoCommand();
  CHECK(node(map, "41")->sessionVisible());
  waitForInspection(editor);
  CHECK(memberText(editor, 2).contains("Session shown"));
  CHECK(serialize(map) == original);
  // Isolate genuine ordinary session command+undo on a supported loaded scene.
  write(env.dir() / "session.vmf", minimal);
  auto sessionFixture = MapDocumentFixture{};
  auto& sessionDocument = sessionFixture.load(env.dir() / "session.vmf", config);
  auto& sessionMap = sessionDocument.map();
  auto sessionEditor = NativeVisgroupEditor{sessionDocument};
  chooseMember(sessionEditor, sessionMap, "2");
  const auto sessionBaseline = mdl::nativeVisgroups(sessionMap);
  const auto sessionCount = sessionMap.modificationCount();
  mdl::hideNodes(sessionMap, {node(sessionMap, "2")});
  REQUIRE(sessionMap.undoCommandName());
  CHECK_FALSE(node(sessionMap, "2")->sessionVisible());
  waitForInspection(sessionEditor);
  CHECK(memberText(sessionEditor, 2).contains("Session hidden"));
  CHECK(mdl::nativeVisgroups(sessionMap).revision == sessionBaseline.revision);
  CHECK(sessionMap.modificationCount() == sessionCount);
  CHECK(serialize(sessionMap) == minimal);
  sessionMap.undoCommand();
  waitForInspection(sessionEditor);
  CHECK(memberText(sessionEditor, 2).contains("Session shown"));
  CHECK(mdl::nativeVisgroups(sessionMap).revision == sessionBaseline.revision);
  CHECK(sessionMap.modificationCount() == sessionCount);
  CHECK_FALSE(node(sessionMap, "2")->effectiveNativeVisibility().hidden());
  CHECK(serialize(sessionMap) == minimal);
  const auto leadingView = mdl::nativeVisgroupView(sessionMap);
  REQUIRE(leadingView.members.size() == 1);
  REQUIRE(leadingView.members[0].effectiveNativeVisibility);
  CHECK_FALSE(leadingView.members[0].effectiveNativeVisibility->hidden());
  CHECK(leadingView.members[0].sessionVisible == true);
  CHECK(sessionMap.vmfScene()->nativeId(*node(sessionMap, "2")) == "0002");
  click(sessionEditor, "visgroupCreate");
  choose(sessionEditor, "New visgroup");
  mdl::selectNodes(sessionMap, {node(sessionMap, "2")});
  click(sessionEditor, "visgroupAssignSelection");
  CHECK(member(sessionMap, "2").memberships.size() == 2);
  CHECK(serialize(sessionMap).find("id 0002") != std::string::npos);

  // Same numeric object IDs remain protected, but observations use exact handles.
  const auto duplicateSource = std::string{
    "world { id 1 classname worldspawn }\n"
    "entity { id 0002 classname info_target origin \"0 0 0\" editor { visgroupshown 0 } "
    "}\n"
    "entity { id 2 classname info_target origin \"128 0 0\" editor { visgroupautoshown 0 "
    "} }\n"};
  write(env.dir() / "duplicate.vmf", duplicateSource);
  auto duplicateConfig = config;
  duplicateConfig.readOnlyVmfPreview = true;
  auto duplicateFixture = MapDocumentFixture{};
  auto& duplicateDocument =
    duplicateFixture.load(env.dir() / "duplicate.vmf", duplicateConfig);
  auto& duplicateMap = duplicateDocument.map();
  const auto duplicateView = mdl::nativeVisgroupView(duplicateMap);
  REQUIRE(duplicateView.members.size() == 2);
  auto* duplicateLayer = duplicateMap.worldNode().defaultLayer();
  REQUIRE(duplicateLayer->childCount() == 2);
  for (size_t i = 0; i < 2; ++i)
  {
    const auto exact =
      duplicateMap.vmfScene()->registeredVisgroupMember(*duplicateLayer->children()[i]);
    REQUIRE(exact);
    const auto observation = std::ranges::find(
      duplicateView.members, *exact, &mdl::NativeVisgroupMemberView::id);
    REQUIRE(observation != duplicateView.members.end());
    REQUIRE(observation->effectiveNativeVisibility);
    CHECK(observation->effectiveNativeVisibility->manual == (i == 0));
    CHECK(observation->effectiveNativeVisibility->automatic == (i == 1));
    CHECK(observation->sessionVisible == true);
    CHECK_FALSE(duplicateView.metadata.members[i].editable);
  }
  auto duplicateEditor = NativeVisgroupEditor{duplicateDocument};
  CHECK_FALSE(
    child<QPushButton>(duplicateEditor, "visgroupAssignSelection")->isEnabled());
  CHECK(serialize(duplicateMap) == duplicateSource);
  const auto a = member(map, "40").id;
  const auto b = member(map, "41").id;
  auto otherFixture = MapDocumentFixture{};
  auto& other = otherFixture.load(env.dir() / "view.vmf", config);
  const auto foreign = member(other.map(), "40").id;
  CHECK_FALSE(a < a);
  CHECK_FALSE(a < mdl::NativeVisgroupMemberId{a});
  CHECK((a < b) != (b < a));
  CHECK((a < foreign) != (foreign < a));
  auto ids = std::set<mdl::NativeVisgroupMemberId>{a, a, b, foreign};
  CHECK(ids.size() == 3);
  CHECK(ids.contains(a));
  auto previewConfig = config;
  previewConfig.readOnlyVmfPreview = true;
  auto previewFixture = MapDocumentFixture{};
  auto& preview = previewFixture.load(env.dir() / "view.vmf", previewConfig);
  auto previewEditor = NativeVisgroupEditor{preview};
  CHECK_FALSE(child<QPushButton>(previewEditor, "visgroupCreate")->isEnabled());
  CHECK_FALSE(child<QLineEdit>(previewEditor, "visgroupNewName")->isEnabled());
  CHECK_FALSE(child<QPushButton>(previewEditor, "visgroupShow")->isEnabled());
  auto nonNativeFixture = MapDocumentFixture{};
  auto& nonNative = nonNativeFixture.create();
  auto nonNativeEditor = NativeVisgroupEditor{nonNative};
  CHECK(nonNativeEditor.isHidden());
}
} // namespace tb::ui

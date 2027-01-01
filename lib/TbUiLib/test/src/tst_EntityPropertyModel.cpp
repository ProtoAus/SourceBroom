/*
 Copyright (C) 2025 Kristian Duske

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

#include "mdl/Entity.h"
#include "mdl/EntityDefinitionManager.h"
#include "mdl/EntityNode.h"
#include "mdl/GroupNode.h"
#include "mdl/Map.h"
#include "mdl/Map_Entities.h"
#include "mdl/Map_Nodes.h"
#include "mdl/Map_Selection.h"
#include "ui/CatchConfig.h"
#include "ui/EntityPropertyModel.h"
#include "ui/MapDocument.h"
#include "ui/MapDocumentFixture.h"

#include <catch2/catch_test_macros.hpp>

namespace tb::ui
{

TEST_CASE("EntityPropertyModel keeps I/O declarations out of ordinary keyvalue rows")
{
  auto fixture = MapDocumentFixture{};
  auto& document = fixture.create();
  auto& map = document.map();
  map.entityDefinitionManager().setDefinitions({
    {"io_probe",
     {},
     {},
     {
       {"Trigger", mdl::PropertyValueTypes::Input{}},
       {"OnTrigger", mdl::PropertyValueTypes::Output{}},
       {"shared", mdl::PropertyValueTypes::Input{}},
       {"shared", mdl::PropertyValueTypes::Output{}},
       {"shared", mdl::PropertyValueTypes::String{std::string{"hint"}}},
     }},
  });
  auto* entity = new mdl::EntityNode{mdl::Entity{{{"classname", "io_probe"}}}};
  mdl::addNodes(map, {{&mdl::parentForNodes(map), {entity}}});
  mdl::selectNodes(map, {entity});
  auto model = EntityPropertyModel{document};
  REQUIRE(model.showDefaultRows());

  SECTION(
    "definition-only inputs and outputs are neither default rows nor key completions")
  {
    CHECK(model.rowIndexForPropertyKey("Trigger") == -1);
    CHECK(model.rowIndexForPropertyKey("OnTrigger") == -1);
    const auto shared = model.rowIndexForPropertyKey("shared");
    REQUIRE(shared >= 0);
    CHECK(model.rows()[static_cast<size_t>(shared)].valueMutable);
    const auto row = model.rowIndexForPropertyKey("classname");
    REQUIRE(row >= 0);
    const auto completions =
      model.getCompletions(model.index(row, EntityPropertyModel::ColumnKey));
    CHECK_FALSE(completions.contains("Trigger"));
    CHECK_FALSE(completions.contains("OnTrigger"));
    CHECK(completions.contains("shared"));
    REQUIRE(model.setData(
      model.index(shared, EntityPropertyModel::ColumnValue), "ordinary", Qt::EditRole));
    REQUIRE(entity->entity().property("shared"));
    CHECK(*entity->entity().property("shared") == "ordinary");
  }
  SECTION(
    "genuine native keys remain ordinary even when an I/O declaration shares the name")
  {
    REQUIRE(mdl::setEntityProperty(map, "OnTrigger", "owner_defined"));
    model.updateFromMap();
    const auto row = model.rowIndexForPropertyKey("OnTrigger");
    REQUIRE(row >= 0);
    CHECK(model.rows()[static_cast<size_t>(row)].valueMutable);
    CHECK(model.getCompletions(model.index(row, EntityPropertyModel::ColumnKey))
            .contains("OnTrigger"));
    REQUIRE(model.setData(
      model.index(row, EntityPropertyModel::ColumnValue), "changed", Qt::EditRole));
    REQUIRE(entity->entity().property("OnTrigger"));
    CHECK(*entity->entity().property("OnTrigger") == "changed");
    CHECK(entity->entity().sourceConnections().empty());
  }
}

TEST_CASE("EntityPropertyModel")
{
  auto fixture = MapDocumentFixture{};
  auto& document = fixture.create();
  auto& map = document.map();

  auto* entityNode1 = new mdl::EntityNode{mdl::Entity{{
    {"some_key", "some_value"},
  }}};

  auto* entityNode2 = new mdl::EntityNode{mdl::Entity{{
    {"some_key", "some_other_value"},
    {"some_other_key", "yet_another_value"},
  }}};

  auto* groupedEntityNode = new mdl::EntityNode{mdl::Entity{{
    {"some_key", "some_value"},
  }}};

  auto* groupNode = new mdl::GroupNode{mdl::Group{"group"}};
  groupNode->addChild(groupedEntityNode);

  map.entityDefinitionManager().setDefinitions({
    {"source_entity",
     {},
     {},
     {
       {
         mdl::EntityPropertyKeys::Target,
         mdl::PropertyValueTypes::LinkSource{},
         {},
         {},
       },
     }},
    {"target_entity",
     {},
     {},
     {
       {
         mdl::EntityPropertyKeys::Targetname,
         mdl::PropertyValueTypes::LinkTarget{},
         {},
         {},
       },
     }},
    {"readonly_entity",
     {},
     {},
     {
       {"readonly",
        mdl::PropertyValueTypes::Input{mdl::PropertyValueTypes::IOParameterType::Void}},
       {
         "readonly",
         mdl::PropertyValueTypes::String{},
         {},
         {},
         true,
       },
     }},
    {"default_entity",
     {},
     {},
     {
       {
         "default_key",
         mdl::PropertyValueTypes::String{"default_value"},
         {},
         {},
       },
       {
         "no_default_key",
         mdl::PropertyValueTypes::String{},
         {},
         {},
       },
     }},
  });

  auto* sourceEntity = new mdl::EntityNode{mdl::Entity{{
    {"classname", "source_entity"},
    {"target", "some_target"},
  }}};

  auto* targetEntity = new mdl::EntityNode{mdl::Entity{{
    {"classname", "target_entity"},
    {"targetname", "some_target"},
  }}};

  auto* readonlyEntity = new mdl::EntityNode{mdl::Entity{{
    {"classname", "readonly_entity"},
    {"readonly", "some_value"},
  }}};

  mdl::addNodes(
    map,
    {
      {&mdl::parentForNodes(map),
       {
         entityNode1,
         entityNode2,
         groupNode,
         sourceEntity,
         targetEntity,
         readonlyEntity,
       }},
    });

  auto model = EntityPropertyModel{document};

  SECTION("constructor")
  {
    CHECK(model.showDefaultRows());
    CHECK(!model.shouldShowProtectedProperties());

    SECTION("calls updateFromMap")
    {
      CHECK(
        model.rows()
        == std::vector<PropertyRow>{
          {
            .key = "classname",
            .value = "worldspawn",
            .valueState = ValueState::SingleValue,
            .keyMutable = false,
            .valueMutable = false,
            .protection = PropertyProtection::NotProtectable,
            .linkType = LinkType::None,
            .tooltip = "No description found",
          },
        });
    }
  }

  SECTION("showDefaultRows")
  {
    REQUIRE(model.showDefaultRows());

    // select a node so that we can check that updateFromMap is called
    mdl::selectNodes(map, {entityNode1});

    model.setShowDefaultRows(false);

    CHECK(!model.showDefaultRows());
    CHECK(
      model.rows()
      == std::vector<PropertyRow>{
        {
          .key = "some_key",
          .value = "some_value",
          .valueState = ValueState::SingleValue,
          .keyMutable = true,
          .valueMutable = true,
          .protection = PropertyProtection::NotProtectable,
          .linkType = LinkType::None,
          .tooltip = "No description found",
        },
      });
  }

  SECTION("shouldShowProtectedProperties")
  {
    REQUIRE(!model.shouldShowProtectedProperties());

    SECTION("nothing selected")
    {
      mdl::deselectAll(map);
      model.updateFromMap();
      CHECK(!model.shouldShowProtectedProperties());
    }

    SECTION("only ungrouped entities selected")
    {
      mdl::selectNodes(map, {entityNode1});
      model.updateFromMap();
      CHECK(!model.shouldShowProtectedProperties());
    }

    SECTION("mixed selection of grouped and ungrouped entities")
    {
      mdl::selectNodes(map, {entityNode1, groupedEntityNode});
      model.updateFromMap();
      CHECK(!model.shouldShowProtectedProperties());
    }

    SECTION("only grouped entities selected")
    {
      mdl::selectNodes(map, {groupedEntityNode});
      model.updateFromMap();
      CHECK(model.shouldShowProtectedProperties());
    }
  }

  SECTION("rowForModelIndex")
  {
    // cannot be tested because QModelIndex cannot be created
  }

  SECTION("rowIndexForPropertyKey")
  {
    selectNodes(map, {entityNode2});
    model.updateFromMap();

    CHECK(
      model.rows()
      == std::vector<PropertyRow>{
        {
          .key = "some_key",
          .value = "some_other_value",
          .valueState = ValueState::SingleValue,
          .keyMutable = true,
          .valueMutable = true,
          .protection = PropertyProtection::NotProtectable,
          .linkType = LinkType::None,
          .tooltip = "No description found",
        },
        {
          .key = "some_other_key",
          .value = "yet_another_value",
          .valueState = ValueState::SingleValue,
          .keyMutable = true,
          .valueMutable = true,
          .protection = PropertyProtection::NotProtectable,
          .linkType = LinkType::None,
          .tooltip = "No description found",
        },
      });

    CHECK(model.rowIndexForPropertyKey("asdf") == -1);
    CHECK(model.rowIndexForPropertyKey("some_key") == 0);
    CHECK(model.rowIndexForPropertyKey("some_other_key") == 1);
  }

  SECTION("getCompletions")
  {
    // cannot be tested because QModelIndex cannot be created
  }

  SECTION("updateFromMap")
  {
    SECTION("nothing selected")
    {
      mdl::deselectAll(map);
      model.updateFromMap();

      CHECK(
        model.rows()
        == std::vector<PropertyRow>{
          {
            .key = "classname",
            .value = "worldspawn",
            .valueState = ValueState::SingleValue,
            .keyMutable = false,
            .valueMutable = false,
            .protection = PropertyProtection::NotProtectable,
            .linkType = LinkType::None,
            .tooltip = "No description found",
          },
        });
    }

    SECTION("only a single entity selected")
    {
      mdl::selectNodes(map, {entityNode1});
      model.updateFromMap();

      CHECK(
        model.rows()
        == std::vector<PropertyRow>{
          {
            .key = "some_key",
            .value = "some_value",
            .valueState = ValueState::SingleValue,
            .keyMutable = true,
            .valueMutable = true,
            .protection = PropertyProtection::NotProtectable,
            .linkType = LinkType::None,
            .tooltip = "No description found",
          },
        });
    }

    SECTION("multiple entities selected")
    {
      mdl::selectNodes(map, {entityNode1, entityNode2});
      model.updateFromMap();

      CHECK(
        model.rows()
        == std::vector<PropertyRow>{
          {
            .key = "some_key",
            .value = "multi",
            .valueState = ValueState::MultipleValues,
            .keyMutable = true,
            .valueMutable = true,
            .protection = PropertyProtection::NotProtectable,
            .linkType = LinkType::None,
            .tooltip = "No description found",
          },
          {
            .key = "some_other_key",
            .value = "yet_another_value",
            .valueState = ValueState::SingleValueAndUnset,
            .keyMutable = true,
            .valueMutable = true,
            .protection = PropertyProtection::NotProtectable,
            .linkType = LinkType::None,
            .tooltip = "No description found",
          },
        });
    }

    SECTION("source entity")
    {
      mdl::selectNodes(map, {sourceEntity});
      model.updateFromMap();

      CHECK(
        model.rows()
        == std::vector<PropertyRow>{
          {
            .key = "classname",
            .value = "source_entity",
            .valueState = ValueState::SingleValue,
            .keyMutable = true,
            .valueMutable = true,
            .protection = PropertyProtection::NotProtectable,
            .linkType = LinkType::None,
            .tooltip = "No description found",
          },
          {
            .key = mdl::EntityPropertyKeys::Target,
            .value = "some_target",
            .valueState = ValueState::SingleValue,
            .keyMutable = true,
            .valueMutable = true,
            .protection = PropertyProtection::NotProtectable,
            .linkType = LinkType::Source,
            .tooltip = "",
          },
        });
    }

    SECTION("target entity")
    {
      mdl::selectNodes(map, {targetEntity});
      model.updateFromMap();

      CHECK(
        model.rows()
        == std::vector<PropertyRow>{
          {
            .key = "classname",
            .value = "target_entity",
            .valueState = ValueState::SingleValue,
            .keyMutable = true,
            .valueMutable = true,
            .protection = PropertyProtection::NotProtectable,
            .linkType = LinkType::None,
            .tooltip = "No description found",
          },
          {
            .key = mdl::EntityPropertyKeys::Targetname,
            .value = "some_target",
            .valueState = ValueState::SingleValue,
            .keyMutable = true,
            .valueMutable = true,
            .protection = PropertyProtection::NotProtectable,
            .linkType = LinkType::Target,
            .tooltip = "",
          },
        });
    }

    SECTION("readonly properties")
    {
      mdl::selectNodes(map, {readonlyEntity});
      model.updateFromMap();

      CHECK(
        model.rows()
        == std::vector<PropertyRow>{
          {
            .key = "classname",
            .value = "readonly_entity",
            .valueState = ValueState::SingleValue,
            .keyMutable = true,
            .valueMutable = true,
            .protection = PropertyProtection::NotProtectable,
            .linkType = LinkType::None,
            .tooltip = "No description found",
          },
          {
            .key = "readonly",
            .value = "some_value",
            .valueState = ValueState::SingleValue,
            .keyMutable = false,
            .valueMutable = false,
            .protection = PropertyProtection::NotProtectable,
            .linkType = LinkType::None,
            .tooltip = "",
          },
        });
    }

    SECTION("properties with special characters")
    {
      const auto specialKey = std::string{"name%with%specials"};

      auto* literalKeyEntityNode = new mdl::EntityNode{mdl::Entity{{
        {specialKey, "literal_value"},
      }}};
      auto* wildcardMatchedEntityNode = new mdl::EntityNode{mdl::Entity{{
        {"name1with2specials", "wildcard_value"},
      }}};

      mdl::addNodes(
        map,
        {{
          &mdl::parentForNodes(map),
          {literalKeyEntityNode, wildcardMatchedEntityNode},
        }});

      mdl::selectNodes(map, {literalKeyEntityNode, wildcardMatchedEntityNode});
      model.updateFromMap();

      const auto rowIndex = model.rowIndexForPropertyKey(specialKey);
      REQUIRE(rowIndex != -1);

      const auto rowKey = model.propertyKey(rowIndex);
      CHECK(rowKey == specialKey);
    }
  }

  SECTION("setData")
  {
    auto* unsetEntityNode = new mdl::EntityNode{mdl::Entity{{
      {"classname", "source_entity"},
    }}};

    mdl::addNodes(map, {{&mdl::parentForNodes(map), {unsetEntityNode}}});

    const auto valueIndex = [&](const std::string& propertyKey) {
      return model.index(
        model.rowIndexForPropertyKey(propertyKey), EntityPropertyModel::ColumnValue);
    };

    SECTION("Sets a changed value")
    {
      mdl::selectNodes(map, {unsetEntityNode});
      model.updateFromMap();

      CHECK(model.setData(valueIndex("target"), "some_target", Qt::EditRole));
      CHECK(
        unsetEntityNode->entity().properties()
        == std::vector<mdl::EntityProperty>{
          {"classname", "source_entity"},
          {"target", "some_target"},
        });
    }

    SECTION("Does nothing if the value is unchanged")
    {
      SECTION("Default property")
      {
        mdl::selectNodes(map, {unsetEntityNode});
        model.updateFromMap();

        const auto index = valueIndex("target");
        REQUIRE(model.rows().at(size_t(index.row())).valueState == ValueState::Unset);

        CHECK(model.setData(index, index.data(Qt::EditRole), Qt::EditRole));
        CHECK(
          unsetEntityNode->entity().properties()
          == std::vector<mdl::EntityProperty>{
            {"classname", "source_entity"},
          });
      }

      SECTION("Property with multiple values")
      {
        mdl::selectNodes(map, {entityNode1, entityNode2});
        model.updateFromMap();

        const auto index = valueIndex("some_key");
        REQUIRE(
          model.rows().at(size_t(index.row())).valueState == ValueState::MultipleValues);

        CHECK(model.setData(index, index.data(Qt::EditRole), Qt::EditRole));
        CHECK(entityNode1->entity().hasProperty("some_key", "some_value"));
        CHECK(entityNode2->entity().hasProperty("some_key", "some_other_value"));
      }

      SECTION("Property that is unset for some entities")
      {
        mdl::selectNodes(map, {entityNode1, entityNode2});
        model.updateFromMap();

        const auto index = valueIndex("some_other_key");
        REQUIRE(
          model.rows().at(size_t(index.row())).valueState
          == ValueState::SingleValueAndUnset);

        CHECK(model.setData(index, index.data(Qt::EditRole), Qt::EditRole));
        CHECK(!entityNode1->entity().hasProperty("some_other_key"));
      }
    }
  }

  SECTION("promoteDefaultProperty")
  {
    auto* unsetEntityNode = new mdl::EntityNode{mdl::Entity{{
      {"classname", "default_entity"},
    }}};
    mdl::addNodes(map, {{&mdl::parentForNodes(map), {unsetEntityNode}}});
    auto* setEntityNode = new mdl::EntityNode{mdl::Entity{{
      {"classname", "default_entity"},
      {"default_key", "some_value"},
    }}};
    mdl::addNodes(map, {{&mdl::parentForNodes(map), {setEntityNode}}});

    const auto index = [&](const std::string& propertyKey, const int column) {
      return model.index(model.rowIndexForPropertyKey(propertyKey), column);
    };

    SECTION("Sets an unset property to its default value")
    {
      mdl::selectNodes(map, {unsetEntityNode});
      model.updateFromMap();

      CHECK(model.promoteDefaultProperty(
        index("default_key", EntityPropertyModel::ColumnValue)));
      CHECK(
        unsetEntityNode->entity().properties()
        == std::vector<mdl::EntityProperty>{
          {"classname", "default_entity"},
          {"default_key", "default_value"},
        });
    }

    SECTION("Does nothing for other cells")
    {
      mdl::selectNodes(map, {unsetEntityNode});
      model.updateFromMap();

      CHECK(!model.promoteDefaultProperty(QModelIndex{}));
      CHECK(!model.promoteDefaultProperty(
        index("default_key", EntityPropertyModel::ColumnKey)));
      CHECK(!model.promoteDefaultProperty(
        index("no_default_key", EntityPropertyModel::ColumnValue)));
      CHECK(
        unsetEntityNode->entity().properties()
        == std::vector<mdl::EntityProperty>{
          {"classname", "default_entity"},
        });
    }

    SECTION("Does nothing if the property is set for some entities")
    {
      mdl::selectNodes(map, {unsetEntityNode, setEntityNode});
      model.updateFromMap();

      CHECK(!model.promoteDefaultProperty(
        index("default_key", EntityPropertyModel::ColumnValue)));
      CHECK(!unsetEntityNode->entity().hasProperty("default_key"));
      CHECK(setEntityNode->entity().hasProperty("default_key", "some_value"));
    }
  }

  SECTION("lessThan")
  {
    auto* entityNode = new mdl::EntityNode{mdl::Entity{{
      {"classname", "source_entity"},
      {"angle", "some_value"},
      {"wad2", "some_value"},
      {"wad10", "some_value"},
      {"Zhlt", "some_value"},
    }}};

    mdl::addNodes(map, {{&mdl::parentForNodes(map), {entityNode}}});
    mdl::selectNodes(map, {entityNode});
    model.updateFromMap();

    const auto rowIndex = [&](const std::string& propertyKey) {
      return size_t(model.rowIndexForPropertyKey(propertyKey));
    };

    REQUIRE(model.rowIndexForPropertyKey("target") != -1);
    REQUIRE(model.rows().at(rowIndex("target")).valueState == ValueState::Unset);

    SECTION("set properties sort before default properties")
    {
      CHECK(model.lessThan(rowIndex("wad2"), rowIndex("target")));
      CHECK(!model.lessThan(rowIndex("target"), rowIndex("wad2")));
    }

    SECTION("property keys sort naturally")
    {
      CHECK(model.lessThan(rowIndex("wad2"), rowIndex("wad10")));
      CHECK(!model.lessThan(rowIndex("wad10"), rowIndex("wad2")));
    }

    SECTION("property keys sort case insensitively")
    {
      CHECK(model.lessThan(rowIndex("angle"), rowIndex("Zhlt")));
      CHECK(!model.lessThan(rowIndex("Zhlt"), rowIndex("angle")));
    }
  }
}

} // namespace tb::ui

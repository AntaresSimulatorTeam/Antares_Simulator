// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#define WIN32_LEAN_AND_MEAN

#include "antares/expressions/nodes/LiteralNode.h"
#include "antares/study/system-model/component.h"
// If we don't turn clang-format off here, some antlr4 header does not compile :
// it collides with a #include <windows.h> somewhere in Yuni
// clang-format off
#include <unit_test_utils.h>
// clang-format on
#include <boost/test/unit_test.hpp>

using namespace Antares::ModelerStudy::SystemModel;
using namespace Antares::LinearProblem;

struct ComponentBuilderCreationFixture
{
    ComponentBuilder component_builder;
};

static Model createModelWithParameters()
{
    ModelBuilder model_builder;
    return model_builder.withId("model")
      .withParameters({Parameter("param1", TimeDependent::NO, ScenarioDependent::NO),
                       Parameter("param2", TimeDependent::NO, ScenarioDependent::NO)})
      .build();
}

static Model createModelWithoutParameters()
{
    ModelBuilder model_builder;
    return model_builder.withId("model").build();
}

BOOST_FIXTURE_TEST_SUITE(_Component_, ComponentBuilderCreationFixture)

std::pair<std::string, ParameterTypeAndValue> build_context_parameter_with(
  const std::string& id,
  const std::string& value,
  const VariabilityType& type = VariabilityType::CONSTANT_IN_TIME_AND_SCENARIO)
{
    return {id, {.id = id, .type = type, .value = value}};
}

BOOST_AUTO_TEST_CASE(nominal_build_with_parameters)
{
    Model model = createModelWithParameters();
    auto component = component_builder.withId("component")
                       .withModel(&model)
                       .withParameterValues({build_context_parameter_with("param1", "5"),
                                             build_context_parameter_with("param2", "3")})
                       .withScenarioGroupId("scenario_group")
                       .build();
    BOOST_CHECK_EQUAL(component.Id(), "component");
    BOOST_CHECK_EQUAL(component.getModel(), &model);
    BOOST_CHECK_EQUAL(std::stod(component.getParameterValue("param1")), 5);
    BOOST_CHECK_EQUAL(std::stod(component.getParameterValue("param2")), 3);
    BOOST_CHECK_EXCEPTION(component.getParameterValue("param3"),
                          std::invalid_argument,
                          containsMessage("Parameter 'param3' not found in component 'component'"));
    BOOST_CHECK_EQUAL(component.getScenarioGroupId(), "scenario_group");
}

BOOST_AUTO_TEST_CASE(nominal_build_without_parameters1)
{
    Model model = createModelWithoutParameters();
    auto component = component_builder.withId("component2")
                       .withModel(&model)
                       .withParameterValues({})
                       .withScenarioGroupId("scenario_group2")
                       .build();
    BOOST_CHECK_EQUAL(component.Id(), "component2");
    BOOST_CHECK_EQUAL(component.getModel(), &model);
    BOOST_CHECK_EXCEPTION(component.getParameterValue("param1"),
                          std::invalid_argument,
                          containsMessage(
                            "Parameter 'param1' not found in component 'component2'"));
    BOOST_CHECK_EQUAL(component.getScenarioGroupId(), "scenario_group2");
}

BOOST_AUTO_TEST_CASE(nominal_build_without_parameters2)
{
    Model model = createModelWithoutParameters();
    auto component = component_builder.withId("component3")
                       .withModel(&model)
                       .withScenarioGroupId("scenario_group3")
                       .build();
    BOOST_CHECK_EQUAL(component.Id(), "component3");
    BOOST_CHECK_EQUAL(component.getModel(), &model);
    BOOST_CHECK_EQUAL(component.getScenarioGroupId(), "scenario_group3");
}

BOOST_AUTO_TEST_CASE(reuse_builder)
{
    Model model1 = createModelWithoutParameters();
    auto component1 = component_builder.withId("component1")
                        .withModel(&model1)
                        .withScenarioGroupId("scenario_group1")
                        .build();
    Model model2 = createModelWithParameters();
    auto component2 = component_builder.withId("component2")
                        .withModel(&model2)
                        .withParameterValues({build_context_parameter_with("param1", "5"),
                                              build_context_parameter_with("param2", "3")})
                        .withScenarioGroupId("scenario_group2")
                        .build();

    BOOST_CHECK_EQUAL(component1.Id(), "component1");
    BOOST_CHECK_EQUAL(component1.getModel(), &model1);
    BOOST_CHECK_EQUAL(component1.getScenarioGroupId(), "scenario_group1");
    BOOST_CHECK(component1.getParameterValues().empty());

    BOOST_CHECK_EQUAL(component2.Id(), "component2");
    BOOST_CHECK_EQUAL(component2.getModel(), &model2);
    BOOST_CHECK_EQUAL(component2.getScenarioGroupId(), "scenario_group2");
    BOOST_CHECK_EQUAL(component2.getParameterValues().size(), 2);
    BOOST_CHECK_EQUAL(std::stod(component2.getParameterValues().at("param1").value), 5);
    BOOST_CHECK_EQUAL(std::stod(component2.getParameterValues().at("param2").value), 3);
}

BOOST_AUTO_TEST_CASE(fail_on_no_id)
{
    Model model = createModelWithoutParameters();
    auto component = component_builder.withModel(&model).withScenarioGroupId("scenario_group");
    BOOST_CHECK_EXCEPTION(component_builder.build(),
                          std::invalid_argument,
                          containsMessage("A component can't have an empty id"));
}

BOOST_AUTO_TEST_CASE(fail_on_no_model)
{
    auto component = component_builder.withId("component").withScenarioGroupId("scenario_group");
    BOOST_CHECK_EXCEPTION(component_builder.build(),
                          std::invalid_argument,
                          containsMessage("A component can't have an empty model"));
}

BOOST_AUTO_TEST_CASE(fail_on_no_params1)
{
    Model model = createModelWithParameters();
    auto component = component_builder.withId("component")
                       .withModel(&model)
                       .withScenarioGroupId("scenario_group");
    BOOST_CHECK_EXCEPTION(component_builder.build(),
                          std::invalid_argument,
                          containsMessage(
                            "The component \"component\" has 0 parameter(s), but its model has 2"));
}

BOOST_AUTO_TEST_CASE(fail_on_no_params2)
{
    Model model = createModelWithParameters();
    auto component = component_builder.withId("component")
                       .withModel(&model)
                       .withParameterValues({})
                       .withScenarioGroupId("scenario_group");
    BOOST_CHECK_EXCEPTION(component_builder.build(),
                          std::invalid_argument,
                          containsMessage(
                            "The component \"component\" has 0 parameter(s), but its model has 2"));
}

BOOST_AUTO_TEST_CASE(fail_on_missing_param)
{
    Model model = createModelWithParameters();
    auto component = component_builder.withId("component")
                       .withModel(&model)
                       .withParameterValues({build_context_parameter_with("param2", "3")})
                       .withScenarioGroupId("scenario_group");
    BOOST_CHECK_EXCEPTION(component_builder.build(),
                          std::invalid_argument,
                          containsMessage(
                            "The component \"component\" has 1 parameter(s), but its model has 2"));
}

BOOST_AUTO_TEST_CASE(fail_on_missing_wrong_param)
{
    Model model = createModelWithParameters();
    auto component = component_builder.withId("component")
                       .withModel(&model)
                       .withParameterValues({build_context_parameter_with("param_1", "3"),
                                             build_context_parameter_with("param2", "3")})
                       .withScenarioGroupId("scenario_group");
    BOOST_CHECK_EXCEPTION(component_builder.build(),
                          std::invalid_argument,
                          containsMessage(
                            "The component 'component' has no value for parameter 'param1'"));
}

BOOST_AUTO_TEST_CASE(fail_on_too_many_params1)
{
    Model model = createModelWithParameters();
    auto component = component_builder.withId("component")
                       .withModel(&model)
                       .withParameterValues({build_context_parameter_with("param1", "3"),
                                             build_context_parameter_with("param2", "3"),
                                             build_context_parameter_with("param3", "3")})
                       .withScenarioGroupId("scenario_group");
    BOOST_CHECK_EXCEPTION(component_builder.build(),
                          std::invalid_argument,
                          containsMessage(
                            "The component \"component\" has 3 parameter(s), but its model has 2"));
}

BOOST_AUTO_TEST_CASE(fail_on_too_many_params2)
{
    Model model = createModelWithoutParameters();
    auto component = component_builder.withId("component")
                       .withModel(&model)
                       .withParameterValues({build_context_parameter_with("param1", "3")})
                       .withScenarioGroupId("scenario_group");
    BOOST_CHECK_EXCEPTION(component_builder.build(),
                          std::invalid_argument,
                          containsMessage(
                            "The component \"component\" has 1 parameter(s), but its model has 0"));
}

BOOST_AUTO_TEST_CASE(param_variability_scenario_mismatch)
{
    Model model = createModelWithParameters();
    auto component = component_builder.withId("component")
                       .withModel(&model)
                       .withParameterValues(
                         {build_context_parameter_with("param1",
                                                       "3",
                                                       VariabilityType::VARYING_IN_SCENARIO_ONLY),
                          build_context_parameter_with("param2", "3")})
                       .withScenarioGroupId("scenario_group");
    BOOST_CHECK_EXCEPTION(component_builder.build(),
                          std::invalid_argument,
                          containsMessage(
                            "Model 'model': Component 'component': Parameter 'param1': "
                            "Scenario dependance mismatch between model and system"));
}

BOOST_AUTO_TEST_CASE(param_variability_time_mismatch)
{
    Model model = createModelWithParameters();
    auto component = component_builder.withId("component")
                       .withModel(&model)
                       .withParameterValues(
                         {build_context_parameter_with("param1", "3"),
                          build_context_parameter_with("param2",
                                                       "3",
                                                       VariabilityType::VARYING_IN_TIME_ONLY)})
                       .withScenarioGroupId("scenario_group");
    BOOST_CHECK_EXCEPTION(component_builder.build(),
                          std::invalid_argument,
                          containsMessage(
                            "Model 'model': Component 'component': Parameter 'param2': "
                            "Time dependance mismatch between model and system"));
}

BOOST_AUTO_TEST_CASE(param_variability_time_and_scenario_mismatch)
{
    Model model = createModelWithParameters();
    auto component = component_builder.withId("component")
                       .withModel(&model)
                       .withParameterValues({build_context_parameter_with(
                                               "param1",
                                               "3",
                                               VariabilityType::VARYING_IN_TIME_AND_SCENARIO),
                                             build_context_parameter_with("param2", "3")})
                       .withScenarioGroupId("scenario_group");
    BOOST_CHECK_EXCEPTION(component_builder.build(),
                          std::invalid_argument,
                          containsMessage(
                            "Model 'model': Component 'component': Parameter 'param1': "
                            "Time and Scenario dependance mismatch between model and system"));
}

BOOST_AUTO_TEST_CASE(fail_when_connecting_area_to_unexisting_port)
{
    ModelBuilder model_builder;
    auto model = model_builder.withId("myModel").build();

    auto component = component_builder.withId("myComponent")
                       .withModel(&model)
                       .withScenarioGroupId("sg")
                       .build();

    // Fail if trying to connect an area to an unexisting port
    BOOST_CHECK_EXCEPTION(
      component.addAreaConnection("wrongPort", "area1"),
      std::invalid_argument,
      containsMessage(
        "Cannot connect area 'area1' to port 'wrongPort' of component "
        "'myComponent': Port with id 'wrongPort' not found in component 'myComponent'."));
    BOOST_CHECK(component.portToAreaConnections().empty());
}

BOOST_AUTO_TEST_CASE(fail_when_connecting_thermal_capacity_to_unexisting_port)
{
    ModelBuilder model_builder;
    auto model = model_builder.withId("myModel").build();

    auto component = component_builder.withId("myComponent")
                       .withModel(&model)
                       .withScenarioGroupId("sg")
                       .build();

    // Fail if trying to connect thermal capacity to an unexisting port
    BOOST_CHECK_EXCEPTION(
      component.addThermalCapacityConnection("wrongPort", "area1", "cluster265"),
      std::invalid_argument,
      containsMessage(
        "Cannot connect thermal capacity '(area = area1, "
        "clusterId = cluster265)' to port 'wrongPort' of component 'myComponent': Port "
        "with id 'wrongPort' not found in component 'myComponent'."));
    BOOST_CHECK(component.portToAreaConnections().empty());
}

BOOST_AUTO_TEST_CASE(fail_when_connecting_area_to_port_with_no_area_connection_field_id)
{
    PortField field1("field1");
    std::vector portFields1 = {field1};
    PortType portTypeWithoutAreaConnection("portType1", std::move(portFields1));

    Port portNoAC("portNoAC", portTypeWithoutAreaConnection);
    ModelBuilder model_builder;
    auto model = model_builder.withId("myModel").withPorts({portNoAC}).build();

    auto component = component_builder.withId("myComponent")
                       .withModel(&model)
                       .withScenarioGroupId("sg")
                       .build();

    BOOST_CHECK_EQUAL(component.areaConnectedToPort("portNoAC").has_value(), false);
    BOOST_CHECK_EXCEPTION(
      component.addAreaConnection("portNoAC", "area1"),
      std::invalid_argument,
      containsMessage(
        "Cannot connect area 'area1' to port 'portNoAC' of component 'myComponent': port "
        "type 'portType1' has no area-connection field ID defined"));
    BOOST_CHECK_EQUAL(component.areaConnectedToPort("portNoAC").has_value(), false);
    BOOST_CHECK(component.portToAreaConnections().empty());
}

BOOST_AUTO_TEST_CASE(fail_when_connecting_area_to_port_with_no_thermal_capacity_connection_field_id)
{
    PortField field1("field1");
    std::vector portFields1 = {field1};
    PortType portTypeWithoutThermalCapacityConnection("portType1", std::move(portFields1), {}, "");

    Port portNoAC("portNoAC", portTypeWithoutThermalCapacityConnection);
    ModelBuilder model_builder;
    auto model = model_builder.withId("myModel").withPorts({portNoAC}).build();

    auto component = component_builder.withId("myComponent")
                       .withModel(&model)
                       .withScenarioGroupId("sg")
                       .build();

    BOOST_CHECK_EQUAL(component.thermalCapacityConnectedToPort("portNoAC").has_value(), false);
    BOOST_CHECK_EXCEPTION(
      component.addThermalCapacityConnection("portNoAC", "area1", "cluster236"),
      std::invalid_argument,
      containsMessage("Cannot connect thermal capacity '(area = area1, "
                      "clusterId = cluster236)' to port 'portNoAC' of component 'myComponent': "
                      "port type 'portType1' has no thermal-capacity-connection field ID defined"));
    BOOST_CHECK_EQUAL(component.thermalCapacityConnectedToPort("portNoAC").has_value(), false);
    BOOST_CHECK(component.portToAreaConnections().empty());
}

BOOST_AUTO_TEST_CASE(fail_when_connecting_area_to_undefined_field)
{
    PortField field2("field2");
    std::vector portFields2 = {field2};
    PortType portTypeWithAreaConnection("portType2",
                                        std::move(portFields2),
                                        {"field2", "", "", ""});

    Port portACNoDef("portACNoDef", portTypeWithAreaConnection);
    ModelBuilder model_builder;
    auto model = model_builder.withId("myModel").withPorts({portACNoDef}).build();

    auto component = component_builder.withId("myComponent")
                       .withModel(&model)
                       .withScenarioGroupId("sg")
                       .build();

    BOOST_CHECK_EQUAL(component.areaConnectedToPort("portACNoDef").has_value(), false);
    BOOST_CHECK_NO_THROW(component.addAreaConnection("portACNoDef", "area1"));
    BOOST_CHECK_EQUAL(component.areaConnectedToPort("portACNoDef").has_value(),
                      true); // because injection field is defined
    BOOST_CHECK(!component.portToAreaConnections().empty());
}

BOOST_AUTO_TEST_CASE(fail_when_connecting_thermal_capacity_to_undefined_field)
{
    PortField field2("field2");
    std::vector portFields2 = {field2};
    PortType portTypeWithThermalCapacityConnection("portType2",
                                                   std::move(portFields2),
                                                   {},
                                                   "field2");

    Port portACNoDef("portACNoDef", portTypeWithThermalCapacityConnection);
    ModelBuilder model_builder;
    auto model = model_builder.withId("myModel").withPorts({portACNoDef}).build();

    auto component = component_builder.withId("myComponent")
                       .withModel(&model)
                       .withScenarioGroupId("sg")
                       .build();

    BOOST_CHECK_EQUAL(component.thermalCapacityConnectedToPort("portACNoDef").has_value(), false);
    BOOST_CHECK_EXCEPTION(
      component.addThermalCapacityConnection("portACNoDef", "area1", "cluster989"),
      std::invalid_argument,
      containsMessage("Cannot connect thermal capacity '(area = area1, "
                      "clusterId = cluster989)' to port 'portACNoDef' of component 'myComponent': "
                      "port field 'field2' is not defined in the component's model 'myModel'"));
    BOOST_CHECK_EQUAL(component.thermalCapacityConnectedToPort("portACNoDef").has_value(), false);
    BOOST_CHECK(component.portToThermalCapacityConnections().empty());
}

BOOST_AUTO_TEST_CASE(connect_area_to_port_with_price_field_of_the_port_type)
{
    PortField field_flow("flow");
    PortField field_price("price");
    PortType portType("port-type-id", {field_flow, field_price}, {"flow", "", "", "price"});

    Port port("port", portType);
    ModelBuilder model_builder;
    auto model = model_builder.withId("myModel").withPorts({port}).build();
    auto component = component_builder.withId("myComponent")
                       .withModel(&model)
                       .withScenarioGroupId("sg")
                       .build();

    BOOST_CHECK_NO_THROW(component.addAreaConnection("port", "area1"));
    BOOST_CHECK_EQUAL(component.areaConnectedToPort("port").value(), "area1");
}

BOOST_AUTO_TEST_CASE(connect_area_to_port_with_price_field_not_in_port_type__exception_raised)
{
    PortField field_flow("flow");
    PortType portType("port-type-id", {field_flow}, {"flow", "", "", "price"});

    Port port("port", portType);
    ModelBuilder model_builder;
    auto model = model_builder.withId("myModel").withPorts({port}).build();
    auto component = component_builder.withId("myComponent")
                       .withModel(&model)
                       .withScenarioGroupId("sg")
                       .build();

    BOOST_CHECK_EXCEPTION(component.addAreaConnection("port", "area1"),
                          std::invalid_argument,
                          containsMessage("Cannot connect area 'area1' to port 'port' of component "
                                          "'myComponent': price field 'price' is not a field of "
                                          "port type 'port-type-id'"));
    BOOST_CHECK(!component.areaConnectedToPort("port").has_value());
}

BOOST_AUTO_TEST_CASE(successfully_connect_area_to_port)
{
    PortField field_flow("flow");
    std::vector portFields = {field_flow};
    PortType portTypeWithAreaConnection("port-type-id",
                                        std::move(portFields),
                                        {"flow", "", "", ""});

    Port portACDef("portACDef", portTypeWithAreaConnection);
    std::vector<PortFieldDefinition> portFieldDefs;
    portFieldDefs.emplace_back(portACDef, field_flow, Expression());

    ModelBuilder model_builder;
    auto model = model_builder.withId("myModel")
                   .withPorts({portACDef})
                   .withPortFieldDefinitions(std::move(portFieldDefs))
                   .build();

    auto component = component_builder.withId("myComponent")
                       .withModel(&model)
                       .withScenarioGroupId("sg")
                       .build();

    BOOST_CHECK_EQUAL(component.areaConnectedToPort("portACDef").has_value(), false);
    component.addAreaConnection("portACDef", "area1");
    BOOST_CHECK_EQUAL(component.areaConnectedToPort("portACDef").has_value(), true);
    BOOST_CHECK_EQUAL(component.areaConnectedToPort("portACDef").value(), "area1");
    BOOST_CHECK_EQUAL(component.portToAreaConnections().size(), 1);
    BOOST_CHECK_EQUAL(component.portToAreaConnections().at("portACDef"), "area1");
    BOOST_CHECK_EXCEPTION(component.addAreaConnection("portACDef", "area2"),
                          std::invalid_argument,
                          containsMessage(
                            "Cannot connect area 'area2' to port 'portACDef' of component "
                            "'myComponent': port is already connected to 'area1'"));
    BOOST_CHECK_EQUAL(component.areaConnectedToPort("portACDef").has_value(), true);
    BOOST_CHECK_EQUAL(component.areaConnectedToPort("portACDef").value(), "area1");
    BOOST_CHECK_EQUAL(component.portToAreaConnections().size(), 1);
    BOOST_CHECK_EQUAL(component.portToAreaConnections().at("portACDef"), "area1");

    BOOST_CHECK_THROW(component.nodeAtPortField("wrong port", "field"), std::invalid_argument);
}

BOOST_AUTO_TEST_CASE(successfully_connect_thermal_capacity_to_port)
{
    PortField field2("field2");
    std::vector portFields2 = {field2};
    PortType portTypeWithThermalCapacityConnection("portType2",
                                                   std::move(portFields2),
                                                   {},
                                                   "field2");

    Port portACDef("portACDef", portTypeWithThermalCapacityConnection);
    std::vector<PortFieldDefinition> portFieldDefs;
    portFieldDefs.emplace_back(portACDef, field2, Expression());

    ModelBuilder model_builder;
    auto model = model_builder.withId("myModel")
                   .withPorts({portACDef})
                   .withPortFieldDefinitions(std::move(portFieldDefs))
                   .build();

    auto component = component_builder.withId("myComponent")
                       .withModel(&model)
                       .withScenarioGroupId("sg")
                       .build();

    BOOST_CHECK_EQUAL(component.thermalCapacityConnectedToPort("portACDef").has_value(), false);
    component.addThermalCapacityConnection("portACDef", "area1", "cluster57");
    const auto thermalConnectionOpt = component.thermalCapacityConnectedToPort("portACDef");
    BOOST_CHECK_EQUAL(thermalConnectionOpt.has_value(), true);
    const auto [areaId, clusterId] = thermalConnectionOpt.value();
    BOOST_CHECK_EQUAL(areaId, "area1");
    BOOST_CHECK_EQUAL(clusterId, "cluster57");
    BOOST_CHECK_EQUAL(component.portToThermalCapacityConnections().size(), 1);

    BOOST_CHECK_EXCEPTION(component.addThermalCapacityConnection("portACDef", "area2", "cluster58"),
                          std::invalid_argument,
                          containsMessage(
                            "port 'portACDef' port is already connected to '(area = area2, "
                            "clusterId = cluster58)'"));
}

BOOST_AUTO_TEST_CASE(successfully_connect_link_capacity_to_port)
{
    PortField direct("direct");
    PortField indirect("indirect");
    std::vector portFields = {direct, indirect};
    PortType portTypeWithLinkCapacityConnection("portType2",
                                                std::move(portFields),
                                                {},
                                                "",
                                                "direct",
                                                "indirect");

    Port portACDef("portACDef", portTypeWithLinkCapacityConnection);
    std::vector<PortFieldDefinition> portFieldDefs;
    portFieldDefs.emplace_back(portACDef, direct, Expression());
    portFieldDefs.emplace_back(portACDef, indirect, Expression());

    ModelBuilder model_builder;
    auto model = model_builder.withId("myModel")
                   .withPorts({portACDef})
                   .withPortFieldDefinitions(std::move(portFieldDefs))
                   .build();

    auto component = component_builder.withId("myComponent")
                       .withModel(&model)
                       .withScenarioGroupId("sg")
                       .build();

    BOOST_CHECK(component.portToLinkCapacityConnections().empty());
    component.addLinkCapacityConnection("portACDef", {"DE", "fr"});
    BOOST_REQUIRE_EQUAL(component.portToLinkCapacityConnections().size(), 1);
    const auto& [from, to] = component.portToLinkCapacityConnections().at("portACDef");
    BOOST_CHECK_EQUAL(from, "de");
    BOOST_CHECK_EQUAL(to, "fr");

    BOOST_CHECK_EXCEPTION(component.addLinkCapacityConnection("portACDef", {"be", "fr"}),
                          std::invalid_argument,
                          containsMessage("Cannot connect link '(from = be, to = fr)' to port "
                                          "'portACDef' of component 'myComponent': port is already "
                                          "connected to '(from = de, to = fr)'"));
}

BOOST_AUTO_TEST_CASE(connecting_link_capacity_fails_on_invalid_ports)
{
    PortField direct("direct");
    PortField indirect("indirect");
    PortType linkType("linkType", {direct, indirect}, {}, "", "direct", "indirect");
    PortType plainType("plainType", {direct, indirect}, {}, "", "", "");

    Port linkPortNoDirect("linkPortNoDirect", linkType);
    Port linkPortNoIndirect("linkPortNoIndirect", linkType);
    Port plainPort("plainPort", plainType);

    std::vector<PortFieldDefinition> portFieldDefs;
    portFieldDefs.emplace_back(linkPortNoDirect, indirect, Expression());
    portFieldDefs.emplace_back(linkPortNoIndirect, direct, Expression());

    ModelBuilder model_builder;
    auto model = model_builder.withId("myModel")
                   .withPorts({linkPortNoDirect, linkPortNoIndirect, plainPort})
                   .withPortFieldDefinitions(std::move(portFieldDefs))
                   .build();
    ComponentBuilder component_builder;
    auto component = component_builder.withId("myComponent")
                       .withModel(&model)
                       .withScenarioGroupId("sg")
                       .build();

    BOOST_CHECK_EXCEPTION(component.addLinkCapacityConnection("unknownPort", {"de", "fr"}),
                          std::invalid_argument,
                          containsMessage("Port with id 'unknownPort' not found"));
    BOOST_CHECK_EXCEPTION(component.addLinkCapacityConnection("plainPort", {"de", "fr"}),
                          std::invalid_argument,
                          containsMessage("port type 'plainType' has no link-capacity-connection "
                                          "field IDs defined"));
    BOOST_CHECK_EXCEPTION(component.addLinkCapacityConnection("linkPortNoDirect", {"de", "fr"}),
                          std::invalid_argument,
                          containsMessage("port field 'direct' is not defined"));
    BOOST_CHECK_EXCEPTION(component.addLinkCapacityConnection("linkPortNoIndirect", {"de", "fr"}),
                          std::invalid_argument,
                          containsMessage("port field 'indirect' is not defined"));
    BOOST_CHECK(component.portToLinkCapacityConnections().empty());
}

BOOST_AUTO_TEST_CASE(connecting_area_to_multiple_fields_port_fails_because_port_definition_missing)
{
    // Defining a PortType
    //  fields:
    PortField flow("flow");
    PortField to_area_bound("to-area-bound");
    PortField from_area_bound("from-area-bound");
    std::vector portFields = {flow, to_area_bound, from_area_bound};
    //  area-connection:
    AreaConnection area_connection = {"flow", "to-area-bound", "from-area-bound", ""};
    //  Finally : the port type
    PortType portTypeWithAreaConnection("port-type-id", std::move(portFields), area_connection);

    // Definig a Model
    // ... port with an area connection
    Port balance_port("balance-port", portTypeWithAreaConnection);
    // ... definitions associated to the port
    std::vector<PortFieldDefinition> portFieldDefs;
    portFieldDefs.emplace_back(balance_port, flow, Expression());
    portFieldDefs.emplace_back(balance_port, to_area_bound, Expression());
    // =======================================================
    // Here definition of port "from-area-bound "is missing
    // =======================================================

    // ... Finally, the model
    ModelBuilder model_builder;
    auto model = model_builder.withId("my-model")
                   .withPorts({balance_port})
                   .withPortFieldDefinitions(std::move(portFieldDefs))
                   .build();

    // Make a component from the model
    auto component = component_builder.withId("my-component")
                       .withModel(&model)
                       .withScenarioGroupId("scenario-group")
                       .build();

    // Now checking what we have
    BOOST_CHECK(not component.areaConnectedToPort("balance-port").has_value());

    BOOST_CHECK_NO_THROW(component.addAreaConnection("balance-port", "some-area"));
}

BOOST_AUTO_TEST_CASE(connecting_area_to_multiple_fields_port_is_successful)
{
    // Defining a PortType
    //  fields:
    PortField flow("flow");
    PortField to_area_bound("to-area-bound");
    PortField from_area_bound("from-area-bound");
    std::vector portFields = {flow, to_area_bound, from_area_bound};
    //  area-connection:
    AreaConnection area_connection = {"flow", "to-area-bound", "from-area-bound", ""};
    //  Finally : the port type
    PortType portTypeWithAreaConnection("port-type-id", std::move(portFields), area_connection);

    // Definig a Model
    // ... port with an area connection
    Port balance_port("balance-port", portTypeWithAreaConnection);
    // ... definitions associated to the port
    std::vector<PortFieldDefinition> portFieldDefs;
    portFieldDefs.emplace_back(balance_port, flow, Expression());
    portFieldDefs.emplace_back(balance_port, to_area_bound, Expression());
    portFieldDefs.emplace_back(balance_port, from_area_bound, Expression());

    // ... Finally, the model
    ModelBuilder model_builder;
    auto model = model_builder.withId("my-model")
                   .withPorts({balance_port})
                   .withPortFieldDefinitions(std::move(portFieldDefs))
                   .build();

    // Make a component from the model
    auto component = component_builder.withId("my-component")
                       .withModel(&model)
                       .withScenarioGroupId("scenario-group")
                       .build();

    // Now checking what we have
    BOOST_CHECK(not component.areaConnectedToPort("balance-port").has_value());
    component.addAreaConnection("balance-port", "some-area");
    BOOST_CHECK(component.areaConnectedToPort("balance-port").has_value());
    BOOST_CHECK_EQUAL(component.areaConnectedToPort("balance-port").value(), "some-area");
    BOOST_CHECK_EQUAL(component.portToAreaConnections().size(), 1);
    BOOST_CHECK_EQUAL(component.portToAreaConnections().at("balance-port"), "some-area");

    std::string errMsg = "Cannot connect area 'area-2' to port 'balance-port' of component "
                         "'my-component': port is already connected to 'some-area'";
    BOOST_CHECK_EXCEPTION(component.addAreaConnection("balance-port", "area-2"),
                          std::invalid_argument,
                          containsMessage(errMsg));
    BOOST_CHECK(component.areaConnectedToPort("balance-port").has_value());
    BOOST_CHECK_EQUAL(component.areaConnectedToPort("balance-port").value(), "some-area");
    BOOST_CHECK_EQUAL(component.portToAreaConnections().size(), 1);
    BOOST_CHECK_EQUAL(component.portToAreaConnections().at("balance-port"), "some-area");

    BOOST_CHECK_THROW(component.nodeAtPortField("wrong port", "field"), std::invalid_argument);
}

BOOST_AUTO_TEST_CASE(integer_strategy_defaults_to_exact)
{
    Model model = createModelWithoutParameters();
    auto component = component_builder.withId("component").withModel(&model).build();
    BOOST_CHECK_EQUAL(component.integerStrategy().id, "exact");
    BOOST_CHECK(!component.hasRelaxedIntegerVariables());
    BOOST_CHECK(!component.heuristicType().has_value());
}

BOOST_AUTO_TEST_CASE(integer_strategy_relaxed_and_heuristic)
{
    Model model = createModelWithoutParameters();
    auto relaxed = component_builder.withId("relaxed")
                     .withModel(&model)
                     .withIntegerStrategy("relaxed")
                     .build();
    BOOST_CHECK(relaxed.hasRelaxedIntegerVariables());
    BOOST_CHECK(!relaxed.heuristicType().has_value());

    auto accurate = component_builder.withId("accurate")
                      .withModel(&model)
                      .withIntegerStrategy("heuristic", "accurate")
                      .build();
    BOOST_CHECK(accurate.hasRelaxedIntegerVariables());
    BOOST_REQUIRE(accurate.heuristicType().has_value());
    BOOST_CHECK(accurate.heuristicType().value() == HeuristicType::Accurate);

    // The builder is reset after build(): the strategy must not leak into the next component
    auto exact = component_builder.withId("exact").withModel(&model).build();
    BOOST_CHECK_EQUAL(exact.integerStrategy().id, "exact");
    BOOST_CHECK(exact.integerStrategy().heuristic_id.empty());
}

BOOST_AUTO_TEST_CASE(invalid_integer_strategies)
{
    Model model = createModelWithoutParameters();
    BOOST_CHECK_EXCEPTION(
      component_builder.withId("c").withModel(&model).withIntegerStrategy("integer").build(),
      std::invalid_argument,
      containsMessage("Component 'c': invalid integer strategy 'integer'. Expected 'exact', "
                      "'relaxed' or 'heuristic'"));
    BOOST_CHECK_EXCEPTION(
      component_builder.withId("c").withModel(&model).withIntegerStrategy("heuristic").build(),
      std::invalid_argument,
      containsMessage("Component 'c': 'heuristic-id' is mandatory when integer strategy is "
                      "'heuristic'"));
    BOOST_CHECK_EXCEPTION(component_builder.withId("c")
                            .withModel(&model)
                            .withIntegerStrategy("heuristic", "slow")
                            .build(),
                          std::invalid_argument,
                          containsMessage("Component 'c': invalid heuristic-id 'slow'. Expected "
                                          "'fast' or 'accurate'"));
    BOOST_CHECK_EXCEPTION(
      component_builder.withId("c").withModel(&model).withIntegerStrategy("exact", "fast").build(),
      std::invalid_argument,
      containsMessage("Component 'c': 'heuristic-id' must not be specified when integer strategy "
                      "is 'exact'"));
}
BOOST_AUTO_TEST_SUITE_END()

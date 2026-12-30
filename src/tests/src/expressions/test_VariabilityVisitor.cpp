// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#define WIN32_LEAN_AND_MEAN

#include <inmemory-modeler.h>
#include <string>

#include <boost/test/data/test_case.hpp>
#include <boost/test/unit_test.hpp>

#include <antares/expressions/Registry.hxx>
#include <antares/expressions/nodes/ExpressionsNodes.h>
#include <antares/expressions/visitors/VariabilityVisitor.h>
#include <antares/optimisation/linear-problem-api/linearProblemBuilder.h>
#include "antares/optimisation/linear-problem-api/IScenario.h"
#include "antares/optimisation/linear-problem-data-impl/Scenario.h"
#include "antares/optimisation/linear-problem-data-impl/timeSeriesSet.h"
#include "antares/study/system-model/connection.h"

#include "mockModelerObjects.h"

using namespace Antares::Expressions;
using namespace Antares::Expressions::Nodes;
using namespace Antares::Expressions::Visitors;
using namespace Antares::ModelerStudy;
using namespace Antares::LinearProblem;

namespace bdata = boost::unit_test::data;

namespace Antares::LinearProblem
{
static std::ostream& operator<<(std::ostream& os, VariabilityType v)
{
    switch (v)
    {
    case VariabilityType::CONSTANT_IN_TIME_AND_SCENARIO:
        return os << "LinearProblem::VariabilityType::CONSTANT_IN_TIME_AND_SCENARIO";
    case VariabilityType::VARYING_IN_TIME_ONLY:
        return os << "LinearProblem::VariabilityType::VARYING_IN_TIME_ONLY";
    case VariabilityType::VARYING_IN_SCENARIO_ONLY:
        return os << "LinearProblem::VariabilityType::VARYING_IN_SCENARIO_ONLY";
    case VariabilityType::VARYING_IN_TIME_AND_SCENARIO:
        return os << "LinearProblem::VariabilityType::VARYING_IN_TIME_AND_SCENARIO";
    default:
        return os << "<unknown>";
    }
}
} // namespace Antares::LinearProblem

namespace
{
struct TestVariabilityVisitorFixture
{
    Test::Modeler::LinearProblemBuildingFixture fixture;
    LiteralNode literalNode{65.};
    ParameterNode parameterNode{"param", VariabilityType::VARYING_IN_SCENARIO_ONLY};
    VariableNode variableNode{"v1", 0, VariabilityType::VARYING_IN_TIME_ONLY};
    std::optional<VariabilityVisitor> variabilityVisitor;
    DataImpl::LinearProblemData data_;
    DataImpl::LinearProblemData data2_;

    void setup()
    {
        fixture.createModel("model",
                            {"param"},
                            {{"v1", ValueType::FLOAT, fixture.literal(0.), fixture.literal(100.)}},
                            {});
        fixture.createComponent(
          "model",
          "compo",
          {build_context_parameter_with("param", "0", VariabilityType::VARYING_IN_SCENARIO_ONLY)},
          "group");

        auto bounds_time_series = std::make_unique<DataImpl::TimeSeriesSet>("bounds", 3);
        Api::FillContext ctx{0, 2, 0, 2, 0};
        // setting 3 hours (including h 1 and 2)
        bounds_time_series->add({10., 11., 12.});
        data_.addDataSeries(std::move(bounds_time_series));
        std::vector<std::unique_ptr<Api::IScenario>> scenarios;
        auto scenario0 = std::make_unique<DataImpl::Scenario>("group");
        scenario0->setTimeSerieNumber(0, 0);
        scenarios.push_back(std::move(scenario0));

        fixture.buildLinearProblem(ctx, data_, scenarios);
        variabilityVisitor.emplace(*fixture.optimEntityContainer, fixture.components[0], true);
    }
};

// sum_connections(port.field, fallback) on a component, with an optional peer on the other end
struct PortFallbackFixture: TestVariabilityVisitorFixture
{
    Registry<Node> ownerRegistry;
    SystemModel::PortField field{"field"};
    SystemModel::PortType portType{"type", {field}};
    SystemModel::Port port{"port", portType};
    std::vector<std::unique_ptr<SystemModel::Model>> models;
    std::vector<std::unique_ptr<SystemModel::Component>> components;

    SystemModel::Component& addComponent(const std::string& id,
                                         Node* fieldRoot,
                                         Registry<Node>&& registry)
    {
        std::vector<SystemModel::PortFieldDefinition> definitions;
        if (fieldRoot)
        {
            definitions.emplace_back(
              port,
              field,
              SystemModel::Expression(id + "_field", NodeRegistry(fieldRoot, std::move(registry))));
        }
        SystemModel::ModelBuilder modelBuilder;
        auto& model = *models.emplace_back(
          std::make_unique<SystemModel::Model>(modelBuilder.withId(id + "_model")
                                                 .withPorts({port})
                                                 .withPortFieldDefinitions(std::move(definitions))
                                                 .build()));
        SystemModel::ComponentBuilder componentBuilder;
        return *components.emplace_back(std::make_unique<SystemModel::Component>(
          componentBuilder.withId(id).withModel(&model).withScenarioGroupId("group").build()));
    }

    // Variability of sum_connections(port.field, fallback) seen from the owner; peerVariability
    // is nullopt for an unconnected port
    VariabilityType owner(VariabilityType fallbackVariability,
                          std::optional<VariabilityType> peerVariability)
    {
        auto& ownerCompo = addComponent("owner", nullptr, {});
        if (peerVariability)
        {
            Registry<Node> peerRegistry;
            auto* peerRoot = peerRegistry.create<VariableNode>("p", 0, *peerVariability);
            auto& peer = addComponent("peer", peerRoot, std::move(peerRegistry));
            ownerCompo.addComponentConnection("port", SystemModel::ConnectionEnd(peer, port));
        }
        auto* fallback = ownerRegistry.create<VariableNode>("f", 0, fallbackVariability);
        auto* sum = ownerRegistry.create<PortFieldSumNode>("port", "field", fallback);
        VariabilityVisitor visitor(*fixture.optimEntityContainer, ownerCompo, true);
        return visitor.dispatch(sum);
    }
};
} // namespace

BOOST_FIXTURE_TEST_SUITE(TestVariabilityVisitor, TestVariabilityVisitorFixture)

BOOST_AUTO_TEST_CASE(simple_time_dependant_expression)
{
    BOOST_CHECK_EQUAL(variabilityVisitor->dispatch(&literalNode),
                      VariabilityType::CONSTANT_IN_TIME_AND_SCENARIO);
    BOOST_CHECK_EQUAL(variabilityVisitor->dispatch(&parameterNode),
                      VariabilityType::VARYING_IN_SCENARIO_ONLY);
    BOOST_CHECK_EQUAL(variabilityVisitor->dispatch(&variableNode),
                      VariabilityType::VARYING_IN_TIME_ONLY);

    // addition of literalNode, parameterNode and variableNode is time and scenario dependent
    Node* expr = fixture.nodeRegistry.create<SumNode>(&literalNode, &parameterNode, &variableNode);
    BOOST_CHECK_EQUAL(variabilityVisitor->dispatch(expr),
                      VariabilityType::VARYING_IN_TIME_AND_SCENARIO);
}

BOOST_AUTO_TEST_CASE(timeShift_expression)
{
    TimeShiftNode constant_time_shift_node(&literalNode, &parameterNode);

    BOOST_CHECK_EQUAL(variabilityVisitor->dispatch(&constant_time_shift_node),
                      VariabilityType::CONSTANT_IN_TIME_AND_SCENARIO);

    TimeShiftNode scenario_only_time_shift_node(&parameterNode, &literalNode);

    BOOST_CHECK_EQUAL(variabilityVisitor->dispatch(&scenario_only_time_shift_node),
                      VariabilityType::VARYING_IN_SCENARIO_ONLY);

    TimeShiftNode time_dep_only_time_shift_node(&variableNode, &literalNode);
    BOOST_CHECK_EQUAL(variabilityVisitor->dispatch(&time_dep_only_time_shift_node),
                      VariabilityType::VARYING_IN_TIME_ONLY);
}

BOOST_AUTO_TEST_CASE(timeIndexNode_expression)
{
    TimeIndexNode t1(&literalNode, &parameterNode);

    BOOST_CHECK_EQUAL(variabilityVisitor->dispatch(&t1),
                      VariabilityType::CONSTANT_IN_TIME_AND_SCENARIO);

    TimeIndexNode t2(&parameterNode, &literalNode);

    BOOST_CHECK_EQUAL(variabilityVisitor->dispatch(&t2),
                      VariabilityType::CONSTANT_IN_TIME_AND_SCENARIO);

    TimeIndexNode t3(&variableNode, &literalNode);
    BOOST_CHECK_EQUAL(variabilityVisitor->dispatch(&t3),
                      VariabilityType::CONSTANT_IN_TIME_AND_SCENARIO);
}

BOOST_AUTO_TEST_CASE(timeSumNode_expression)
{
    TimeSumNode t1(&literalNode, &parameterNode, &literalNode);

    BOOST_CHECK_EQUAL(variabilityVisitor->dispatch(&t1),
                      VariabilityType::CONSTANT_IN_TIME_AND_SCENARIO);

    TimeSumNode t2(&literalNode, &parameterNode, &parameterNode);

    BOOST_CHECK_EQUAL(variabilityVisitor->dispatch(&t2), VariabilityType::VARYING_IN_SCENARIO_ONLY);

    TimeSumNode t3(&literalNode, &parameterNode, &variableNode);
    BOOST_CHECK_EQUAL(variabilityVisitor->dispatch(&t3), VariabilityType::VARYING_IN_TIME_ONLY);
}

BOOST_AUTO_TEST_CASE(tPlusNode_expression)
{
    TPlusNode t1(&parameterNode);

    BOOST_CHECK_EQUAL(variabilityVisitor->dispatch(&t1), VariabilityType::VARYING_IN_SCENARIO_ONLY);

    TPlusNode t2(&variableNode);
    BOOST_CHECK_EQUAL(variabilityVisitor->dispatch(&t2), VariabilityType::VARYING_IN_TIME_ONLY);
}

BOOST_AUTO_TEST_CASE(alltimeSumNode_expression)
{
    AllTimeSumNode t1(&literalNode);

    BOOST_CHECK_EQUAL(variabilityVisitor->dispatch(&t1),
                      VariabilityType::CONSTANT_IN_TIME_AND_SCENARIO);

    AllTimeSumNode t2(&parameterNode);

    BOOST_CHECK_EQUAL(variabilityVisitor->dispatch(&t2),
                      VariabilityType::CONSTANT_IN_TIME_AND_SCENARIO);

    AllTimeSumNode t3(&variableNode);
    BOOST_CHECK_EQUAL(variabilityVisitor->dispatch(&t3),
                      VariabilityType::CONSTANT_IN_TIME_AND_SCENARIO);
}

BOOST_AUTO_TEST_CASE(variability_of_a_reduced_cost_operator___case_varying_in_time)
{
    VariableNode timeVariableNode{"my-var", 0, VariabilityType::VARYING_IN_TIME_ONLY};
    FunctionNode reducedCostNode(FunctionNodeType::reduced_cost, &timeVariableNode);
    BOOST_CHECK_EQUAL(variabilityVisitor->dispatch(&reducedCostNode),
                      VariabilityType::VARYING_IN_TIME_ONLY);
}

BOOST_AUTO_TEST_CASE(variability_of_reduced_cost_operator___case_constant)
{
    VariableNode timeVariableNode{"my-var", 0, VariabilityType::CONSTANT_IN_TIME_AND_SCENARIO};
    FunctionNode reducedCostNode(FunctionNodeType::reduced_cost, &timeVariableNode);

    BOOST_CHECK_EQUAL(variabilityVisitor->dispatch(&reducedCostNode),
                      VariabilityType::CONSTANT_IN_TIME_AND_SCENARIO);
}

BOOST_AUTO_TEST_CASE(variability_of_the_dual_of_constraint___case_constant)
{
    LiteralNode zero(0);
    ParameterNode paramNode("param", VariabilityType::CONSTANT_IN_TIME_AND_SCENARIO);
    FunctionNode dualNode(FunctionNodeType::dual, &zero, &paramNode);

    // gp : missing a constraint in the optimEntityContainer to test this case
    BOOST_CHECK(true); // avoiding warning about no check
    // BOOST_CHECK_EQUAL(variabilityVisitor->dispatch(&dualNode),
    //                   VariabilityType::CONSTANT_IN_TIME_AND_SCENARIO);
}

BOOST_AUTO_TEST_CASE(variability_of_power_operator___case_varying_in_scenario_only)
{
    LiteralNode two(2);
    ParameterNode paramNode = ParameterNode("param", VariabilityType::VARYING_IN_TIME_ONLY);
    FunctionNode power(FunctionNodeType::pow, &paramNode, &two);

    // Because parameter varying status is set in fixture to VARYING_IN_SCENARIO_ONLY.
    BOOST_CHECK_EQUAL(variabilityVisitor->dispatch(&power),
                      VariabilityType::VARYING_IN_SCENARIO_ONLY);
}

// gp : unit tests for max and min function are missing.

BOOST_AUTO_TEST_CASE(variability_of_floor_operator___case_constant)
{
    LiteralNode literalNode(2.3);
    FunctionNode floorNode(FunctionNodeType::floor, &literalNode);

    BOOST_CHECK_EQUAL(variabilityVisitor->dispatch(&floorNode),
                      VariabilityType::CONSTANT_IN_TIME_AND_SCENARIO);
}

BOOST_AUTO_TEST_CASE(variability_of_floor_operator___case_varying_in_scenario_only)
{
    ParameterNode paramNode = ParameterNode("param", VariabilityType::VARYING_IN_TIME_ONLY);
    FunctionNode floorNode(FunctionNodeType::floor, &paramNode);

    BOOST_CHECK_EQUAL(variabilityVisitor->dispatch(&floorNode),
                      VariabilityType::VARYING_IN_SCENARIO_ONLY);
}

BOOST_AUTO_TEST_CASE(variability_of_ceil_operator___case_constant)
{
    LiteralNode literalNode(3.7);
    FunctionNode ceilNode(FunctionNodeType::ceil, &literalNode);

    BOOST_CHECK_EQUAL(variabilityVisitor->dispatch(&ceilNode),
                      VariabilityType::CONSTANT_IN_TIME_AND_SCENARIO);
}

BOOST_AUTO_TEST_CASE(variability_of_ceil_operator___case_varying_in_scenario_only)
{
    ParameterNode paramNode = ParameterNode("param", VariabilityType::VARYING_IN_TIME_ONLY);
    FunctionNode ceilNode(FunctionNodeType::ceil, &paramNode);

    BOOST_CHECK_EQUAL(variabilityVisitor->dispatch(&ceilNode),
                      VariabilityType::VARYING_IN_SCENARIO_ONLY);
}

BOOST_AUTO_TEST_CASE(variability_of_round_operator___case_constant)
{
    LiteralNode literalNode(3.7);
    FunctionNode roundNode(FunctionNodeType::round, &literalNode);

    BOOST_CHECK_EQUAL(variabilityVisitor->dispatch(&roundNode),
                      VariabilityType::CONSTANT_IN_TIME_AND_SCENARIO);
}

BOOST_AUTO_TEST_CASE(variability_of_round_operator___case_varying_in_scenario_only)
{
    ParameterNode paramNode = ParameterNode("param", VariabilityType::VARYING_IN_TIME_ONLY);
    FunctionNode roundNode(FunctionNodeType::round, &paramNode);

    BOOST_CHECK_EQUAL(variabilityVisitor->dispatch(&roundNode),
                      VariabilityType::VARYING_IN_SCENARIO_ONLY);
}

BOOST_AUTO_TEST_CASE(variability_of_abs_operator___case_constant)
{
    LiteralNode literalNode(3.7);
    FunctionNode absNode(FunctionNodeType::abs, &literalNode);

    BOOST_CHECK_EQUAL(variabilityVisitor->dispatch(&absNode),
                      VariabilityType::CONSTANT_IN_TIME_AND_SCENARIO);
}

BOOST_AUTO_TEST_CASE(variability_of_abs_operator___case_varying_in_scenario_only)
{
    ParameterNode paramNode = ParameterNode("param", VariabilityType::VARYING_IN_TIME_ONLY);
    FunctionNode absNode(FunctionNodeType::abs, &paramNode);

    BOOST_CHECK_EQUAL(variabilityVisitor->dispatch(&absNode),
                      VariabilityType::VARYING_IN_SCENARIO_ONLY);
}

template<class T>
static Node* singleNode(Registry<Node>& registry)
{
    return registry.create<T>("hello", "world");
}

static const std::vector<Node* (*)(Registry<Node>&)> nodesNotHandledByVariabilityVisitor{
  &singleNode<PortFieldNode>};

BOOST_DATA_TEST_CASE_F(TestVariabilityVisitorFixture,
                       catching_exceptions_when_visiting_not_handled_nodes,
                       bdata::make(nodesNotHandledByVariabilityVisitor),
                       not_handled_node)
{
    Node* nonHandldedNode = not_handled_node(fixture.nodeRegistry);
    BOOST_CHECK_THROW(variabilityVisitor->dispatch(nonHandldedNode), std::invalid_argument);
}

BOOST_AUTO_TEST_CASE(test_time_index_logical_operator)
{
    BOOST_CHECK_EQUAL(VariabilityType::CONSTANT_IN_TIME_AND_SCENARIO
                        | VariabilityType::CONSTANT_IN_TIME_AND_SCENARIO,
                      VariabilityType::CONSTANT_IN_TIME_AND_SCENARIO);
    BOOST_CHECK_EQUAL(VariabilityType::CONSTANT_IN_TIME_AND_SCENARIO
                        | VariabilityType::VARYING_IN_TIME_ONLY,
                      VariabilityType::VARYING_IN_TIME_ONLY);
    BOOST_CHECK_EQUAL(VariabilityType::CONSTANT_IN_TIME_AND_SCENARIO
                        | VariabilityType::VARYING_IN_SCENARIO_ONLY,
                      VariabilityType::VARYING_IN_SCENARIO_ONLY);
    BOOST_CHECK_EQUAL(VariabilityType::CONSTANT_IN_TIME_AND_SCENARIO
                        | VariabilityType::VARYING_IN_TIME_AND_SCENARIO,
                      VariabilityType::VARYING_IN_TIME_AND_SCENARIO);

    BOOST_CHECK_EQUAL(VariabilityType::VARYING_IN_TIME_ONLY
                        | VariabilityType::CONSTANT_IN_TIME_AND_SCENARIO,
                      VariabilityType::VARYING_IN_TIME_ONLY);
    BOOST_CHECK_EQUAL(VariabilityType::VARYING_IN_TIME_ONLY | VariabilityType::VARYING_IN_TIME_ONLY,
                      VariabilityType::VARYING_IN_TIME_ONLY);
    BOOST_CHECK_EQUAL(VariabilityType::VARYING_IN_TIME_ONLY
                        | VariabilityType::VARYING_IN_SCENARIO_ONLY,
                      VariabilityType::VARYING_IN_TIME_AND_SCENARIO);
    BOOST_CHECK_EQUAL(VariabilityType::VARYING_IN_TIME_ONLY
                        | VariabilityType::VARYING_IN_TIME_AND_SCENARIO,
                      VariabilityType::VARYING_IN_TIME_AND_SCENARIO);

    BOOST_CHECK_EQUAL(VariabilityType::VARYING_IN_SCENARIO_ONLY
                        | VariabilityType::CONSTANT_IN_TIME_AND_SCENARIO,
                      VariabilityType::VARYING_IN_SCENARIO_ONLY);
    BOOST_CHECK_EQUAL(VariabilityType::VARYING_IN_SCENARIO_ONLY
                        | VariabilityType::VARYING_IN_TIME_ONLY,
                      VariabilityType::VARYING_IN_TIME_AND_SCENARIO);
    BOOST_CHECK_EQUAL(VariabilityType::VARYING_IN_SCENARIO_ONLY
                        | VariabilityType::VARYING_IN_SCENARIO_ONLY,
                      VariabilityType::VARYING_IN_SCENARIO_ONLY);
    BOOST_CHECK_EQUAL(VariabilityType::VARYING_IN_SCENARIO_ONLY
                        | VariabilityType::VARYING_IN_TIME_AND_SCENARIO,
                      VariabilityType::VARYING_IN_TIME_AND_SCENARIO);

    BOOST_CHECK_EQUAL(VariabilityType::VARYING_IN_TIME_AND_SCENARIO
                        | VariabilityType::CONSTANT_IN_TIME_AND_SCENARIO,
                      VariabilityType::VARYING_IN_TIME_AND_SCENARIO);
    BOOST_CHECK_EQUAL(VariabilityType::VARYING_IN_TIME_AND_SCENARIO
                        | VariabilityType::VARYING_IN_TIME_ONLY,
                      VariabilityType::VARYING_IN_TIME_AND_SCENARIO);
    BOOST_CHECK_EQUAL(VariabilityType::VARYING_IN_TIME_AND_SCENARIO
                        | VariabilityType::VARYING_IN_SCENARIO_ONLY,
                      VariabilityType::VARYING_IN_TIME_AND_SCENARIO);
    BOOST_CHECK_EQUAL(VariabilityType::VARYING_IN_TIME_AND_SCENARIO
                        | VariabilityType::VARYING_IN_TIME_AND_SCENARIO,
                      VariabilityType::VARYING_IN_TIME_AND_SCENARIO);
}

BOOST_AUTO_TEST_CASE(overwrite_variability_in_model_by_variablility_in_component)
{
    // When LinearProblem::VariabilityType in component parameter is less varying than in model,
    // the
    // component's LinearProblem::VariabilityType should be returned

    fixture.createModel("model",
                        {"param"},
                        {{"v1", ValueType::FLOAT, fixture.literal(0.), fixture.literal(100.)}},
                        {});
    fixture.createComponent(
      "model",
      "compo",
      {build_context_parameter_with("param", "0", VariabilityType::CONSTANT_IN_TIME_AND_SCENARIO)},
      "group");

    auto bounds_time_series = std::make_unique<DataImpl::TimeSeriesSet>("bounds", 3);
    Api::FillContext ctx{0, 2, 0, 2, 0};
    // setting 3 hours (including h 1 and 2)
    bounds_time_series->add({10., 11., 12.});
    data2_.addDataSeries(std::move(bounds_time_series));
    std::vector<std::unique_ptr<Api::IScenario>> scenarios;
    auto scenario0 = std::make_unique<DataImpl::Scenario>("group2");
    scenario0->setTimeSerieNumber(0, 0);
    scenarios.push_back(std::move(scenario0));

    fixture.buildLinearProblem(ctx, data2_, scenarios);
    variabilityVisitor.emplace(*fixture.optimEntityContainer, fixture.components[1]);

    BOOST_CHECK_EQUAL(variabilityVisitor->dispatch(&parameterNode),
                      VariabilityType::CONSTANT_IN_TIME_AND_SCENARIO);
}

BOOST_FIXTURE_TEST_CASE(unconnected_port_takes_the_variability_of_its_fallback, PortFallbackFixture)
{
    BOOST_CHECK_EQUAL(owner(VariabilityType::VARYING_IN_TIME_ONLY, std::nullopt),
                      VariabilityType::VARYING_IN_TIME_ONLY);
    BOOST_CHECK_EQUAL(owner(VariabilityType::VARYING_IN_SCENARIO_ONLY, std::nullopt),
                      VariabilityType::VARYING_IN_SCENARIO_ONLY);
    BOOST_CHECK_EQUAL(owner(VariabilityType::VARYING_IN_TIME_AND_SCENARIO, std::nullopt),
                      VariabilityType::VARYING_IN_TIME_AND_SCENARIO);
}

BOOST_FIXTURE_TEST_CASE(connected_port_ignores_the_variability_of_its_fallback, PortFallbackFixture)
{
    // Constant peer: a varying fallback must not leak in
    BOOST_CHECK_EQUAL(owner(VariabilityType::VARYING_IN_TIME_AND_SCENARIO,
                            VariabilityType::CONSTANT_IN_TIME_AND_SCENARIO),
                      VariabilityType::CONSTANT_IN_TIME_AND_SCENARIO);
    // Peer and fallback differ: only the peer counts
    BOOST_CHECK_EQUAL(owner(VariabilityType::VARYING_IN_SCENARIO_ONLY,
                            VariabilityType::VARYING_IN_TIME_ONLY),
                      VariabilityType::VARYING_IN_TIME_ONLY);
}

BOOST_AUTO_TEST_SUITE_END()

// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#define WIN32_LEAN_AND_MEAN

#include <map>
#include <memory>
#include <optional>
#include <ostream>
#include <string>
#include <vector>

#include <boost/test/data/monomorphic.hpp>
#include <boost/test/data/test_case.hpp>
#include <boost/test/unit_test.hpp>

#include <antares/exception/InvalidArgumentError.hpp>
#include <antares/solver/optim-model-filler/ReadLinearExpressionVisitor.h>
#include <antares/solver/optim-model-filler/outOfBoundsTimeShift.h>
#include "antares/expressions/visitors/EvalVisitor.h"
#include "antares/study/system-model/connection.h"

#include "visitorFixture.hpp"

namespace bdata = boost::unit_test::data;

namespace
{
// Time steps of the fixture go from 0 to 2
struct PortFieldSumTimeShiftFixture: VisitorFixture<ReadLinearExpressionVisitor>
{
    using ParameterValues = std::map<std::string, SystemModel::ParameterTypeAndValue>;

    Api::FillContext fillContext{0, 2, 0, 2, 0};

    SystemModel::PortField field{"field"};
    SystemModel::PortType portType{"type", {field}};
    SystemModel::Port port{"port", portType};

    // ConnectionEnd holds references: models and components need stable addresses
    std::vector<std::unique_ptr<SystemModel::Model>> models;
    std::vector<std::unique_ptr<SystemModel::Component>> componentsStorage;

    SystemModel::Component& owner = addComponent("owner", nullptr);

    // Adds a component with a port "port", whose field "field" is defined by fieldExpression
    // (no definition if nullptr). Create every node of fieldExpression before calling this: the
    // fixture's registry is transferred to the component's expression.
    SystemModel::Component& addComponent(const std::string& id,
                                         Node* fieldExpression,
                                         const ParameterValues& parameterValues = {})
    {
        std::vector<SystemModel::PortFieldDefinition> fieldDefinitions;
        if (fieldExpression)
        {
            fieldDefinitions.emplace_back(port,
                                          field,
                                          SystemModel::Expression(id + "_field",
                                                                  NodeRegistry(fieldExpression,
                                                                               std::move(*this))));
        }
        std::vector<SystemModel::Parameter> parameters;
        for (const auto& [parameterId, value]: parameterValues)
        {
            parameters.emplace_back(parameterId,
                                    SystemModel::TimeDependent::NO,
                                    SystemModel::ScenarioDependent::NO);
        }

        SystemModel::ModelBuilder modelBuilder;
        auto& model = *models.emplace_back(std::make_unique<SystemModel::Model>(
          modelBuilder.withId(id + "_model")
            .withPorts({port})
            .withParameters(std::move(parameters))
            .withPortFieldDefinitions(std::move(fieldDefinitions))
            .build()));

        SystemModel::ComponentBuilder componentBuilder;
        return *componentsStorage.emplace_back(
          std::make_unique<SystemModel::Component>(componentBuilder.withId(id)
                                                     .withModel(&model)
                                                     .withScenarioGroupId("group")
                                                     .withParameterValues(parameterValues)
                                                     .build()));
    }

    void connect(SystemModel::Component& from, SystemModel::Component& to)
    {
        from.addComponentConnection("port", SystemModel::ConnectionEnd(to, port));
    }

    // Expression of the owner: port.field == 0 (or shift(port.field, outerShift) == 0)
    Node* ownerExpression(std::optional<double> outerShift = std::nullopt)
    {
        Node* portFieldSum = create<PortFieldSumNode>("port", "field");
        if (outerShift)
        {
            portFieldSum = create<TimeShiftNode>(portFieldSum, create<LiteralNode>(*outerShift));
        }
        return create<EqualNode>(portFieldSum, create<LiteralNode>(0.));
    }

    Node* shifted(double shift)
    {
        return create<TimeShiftNode>(create<LiteralNode>(0.), create<LiteralNode>(shift));
    }

    bool outOfBoundsAt(const Node* node, unsigned timeStep)
    {
        EvalVisitor evalVisitor(optimContainer,
                                fillContext,
                                owner,
                                &data,
                                scenarioGroupRepository.scenario("group"));
        return hasOutOfBoundsTimeShift(node, timeStep, fillContext, evalVisitor);
    }
};

struct ShiftCase
{
    double peerShift;
    unsigned timeStep;
    bool expectedOutOfBounds;
};

std::ostream& operator<<(std::ostream& os, const ShiftCase& c)
{
    return os << "{peerShift=" << c.peerShift << ", timeStep=" << c.timeStep
              << ", expectedOutOfBounds=" << c.expectedOutOfBounds << "}";
}
} // namespace

BOOST_AUTO_TEST_SUITE(out_of_bounds_time_shift_port)

BOOST_DATA_TEST_CASE_F(PortFieldSumTimeShiftFixture,
                       connected_port_field_shift,
                       bdata::make(std::vector<ShiftCase>{
                         // Negative shift: out of bounds at the first step, in bounds afterwards
                         {-1., 0, true},
                         {-1., 1, false},
                         // Positive shift: in bounds at the first step, out of bounds at the last
                         {1., 0, false},
                         {1., 2, true},
                         // Neutral case
                         {0., 0, false}}),
                       c)
{
    auto* expression = ownerExpression();
    auto& peer = addComponent("peer", shifted(c.peerShift));
    connect(owner, peer);

    BOOST_CHECK_EQUAL(outOfBoundsAt(expression, c.timeStep), c.expectedOutOfBounds);
}

BOOST_FIXTURE_TEST_CASE(no_connection_is_in_bounds, PortFieldSumTimeShiftFixture)
{
    BOOST_CHECK(!outOfBoundsAt(ownerExpression(), 0));
}

BOOST_FIXTURE_TEST_CASE(unconnected_port_checks_the_no_connection_expression,
                        PortFieldSumTimeShiftFixture)
{
    auto* node = create<PortFieldSumNode>("port", "field", shifted(-1.));
    BOOST_CHECK(outOfBoundsAt(node, 0));
    BOOST_CHECK(!outOfBoundsAt(node, 1));
}

BOOST_FIXTURE_TEST_CASE(connected_port_ignores_the_no_connection_expression,
                        PortFieldSumTimeShiftFixture)
{
    auto* node = create<PortFieldSumNode>("port", "field", shifted(-1.));
    auto& peer = addComponent("peer", create<LiteralNode>(0.));
    connect(owner, peer);

    BOOST_CHECK(!outOfBoundsAt(node, 0));
    BOOST_CHECK(!outOfBoundsAt(node, 1));
}

BOOST_FIXTURE_TEST_CASE(shift_outside_the_sum_is_still_detected_when_port_is_connected,
                        PortFieldSumTimeShiftFixture)
{
    auto* sum = create<PortFieldSumNode>("port", "field", shifted(-1.));
    auto* node = create<SumNode>(std::vector<Node*>{sum, shifted(-1.)});
    auto& peer = addComponent("peer", create<LiteralNode>(0.));
    connect(owner, peer);

    BOOST_CHECK(outOfBoundsAt(node, 0));
    BOOST_CHECK(!outOfBoundsAt(node, 1));
}

BOOST_FIXTURE_TEST_CASE(time_index_ignores_time_sum_in_inactive_fallback_when_connected,
                        PortFieldSumTimeShiftFixture)
{
    // Fallback contains a TimeSumNode (time-dependent), while the connected peer is constant.
    auto* fallback = create<TimeSumNode>(create<LiteralNode>(0.),
                                         create<LiteralNode>(1.),
                                         create<LiteralNode>(1.));
    auto* sum = create<PortFieldSumNode>("port", "field", fallback);
    auto* indexed = create<TimeIndexNode>(sum, create<LiteralNode>(99.));

    // Unconnected: fallback is active -> time-dependent -> out-of-range index throws
    BOOST_CHECK_THROW(outOfBoundsAt(indexed, 0), Antares::Error::InvalidArgumentError);

    // Connected to constant peer: fallback is ignored -> time-independent -> does not throw
    auto& peer = addComponent("peer", create<LiteralNode>(0.));
    connect(owner, peer);
    BOOST_CHECK(!outOfBoundsAt(indexed, 0));
}

BOOST_FIXTURE_TEST_CASE(only_second_connection_is_shifted, PortFieldSumTimeShiftFixture)
{
    auto* expression = ownerExpression();
    auto& peerA = addComponent("peerA", create<LiteralNode>(0.));
    auto& peerB = addComponent("peerB", shifted(-1.));
    connect(owner, peerA);
    connect(owner, peerB);

    BOOST_CHECK(outOfBoundsAt(expression, 0));
    BOOST_CHECK(!outOfBoundsAt(expression, 1));
}

BOOST_FIXTURE_TEST_CASE(peer_field_is_itself_a_port_field_sum, PortFieldSumTimeShiftFixture)
{
    auto* expression = ownerExpression();
    auto& farPeer = addComponent("farPeer", shifted(-1.));
    auto& nearPeer = addComponent("nearPeer", create<PortFieldSumNode>("port", "field"));
    connect(owner, nearPeer);
    connect(nearPeer, farPeer);

    BOOST_CHECK(outOfBoundsAt(expression, 0));
    BOOST_CHECK(!outOfBoundsAt(expression, 1));
}

BOOST_FIXTURE_TEST_CASE(shift_nested_in_larger_peer_expression, PortFieldSumTimeShiftFixture)
{
    // peer field: 1 + shift(0, -1)
    auto* expression = ownerExpression();
    auto& peer = addComponent("peer", create<SumNode>(create<LiteralNode>(1.), shifted(-1.)));
    connect(owner, peer);

    BOOST_CHECK(outOfBoundsAt(expression, 0));
    BOOST_CHECK(!outOfBoundsAt(expression, 1));
}

BOOST_FIXTURE_TEST_CASE(shift_value_is_evaluated_in_the_peer_context, PortFieldSumTimeShiftFixture)
{
    // "peer_shift" only exists on the peer: evaluating it in the owner's context would throw
    auto* expression = ownerExpression();
    auto& peer = addComponent("peer",
                              create<TimeShiftNode>(create<LiteralNode>(0.),
                                                    create<ParameterNode>("peer_shift")),
                              {{"peer_shift",
                                {.id = "peer_shift",
                                 .type = VariabilityType::CONSTANT_IN_TIME_AND_SCENARIO,
                                 .value = "-1."}}});
    connect(owner, peer);

    BOOST_CHECK(outOfBoundsAt(expression, 0));
    BOOST_CHECK(!outOfBoundsAt(expression, 1));
}

BOOST_FIXTURE_TEST_CASE(nested_time_shifts_compose, PortFieldSumTimeShiftFixture)
{
    // shift(shift(0, +1), +1): total shift of +2, last time step is 2
    Node* expression = create<TimeShiftNode>(shifted(1.), create<LiteralNode>(1.));

    BOOST_CHECK(!outOfBoundsAt(expression, 0));
    BOOST_CHECK(outOfBoundsAt(expression, 1));
}

BOOST_FIXTURE_TEST_CASE(outer_shift_composes_with_connected_port_field_shift,
                        PortFieldSumTimeShiftFixture)
{
    // Owner: shift(port.field, +1). Peer field: shift(0, +1). Total shift: +2
    auto* expression = ownerExpression(1.);
    auto& peer = addComponent("peer", shifted(1.));
    connect(owner, peer);

    BOOST_CHECK(!outOfBoundsAt(expression, 0));
    // 1 + 1 + 1 = 3 > 2: only detected if the outer shift is carried into the peer field
    BOOST_CHECK(outOfBoundsAt(expression, 1));
}

namespace
{
struct TimeSumCase
{
    double from; // relative to t (t + from)
    double to;   // relative to t (t + to)
    unsigned timeStep;
    bool expectedOutOfBounds;
};

std::ostream& operator<<(std::ostream& os, const TimeSumCase& c)
{
    return os << "{from=t+" << c.from << ", to=t+" << c.to << ", timeStep=" << c.timeStep
              << ", expectedOutOfBounds=" << c.expectedOutOfBounds << "}";
}
} // namespace

BOOST_DATA_TEST_CASE_F(
  PortFieldSumTimeShiftFixture,
  relative_time_sum_window,
  bdata::make(std::vector<TimeSumCase>{// Window leaves the block on the left / on the right
                                       {-1., 0., 0, true},
                                       {-1., 0., 1, false},
                                       {0., 1., 1, false},
                                       {0., 1., 2, true},
                                       // Window fully inside, or centered on t
                                       {0., 0., 2, false},
                                       {-1., 1., 1, false},
                                       {-1., 1., 0, true},
                                       // Empty window: no term, never out of bounds
                                       {1., -1., 0, false},
                                       {5., -5., 2, false},
                                       // Window longer than the block
                                       {-10., 10., 1, true}}),
  c)
{
    Node* expression = create<TimeSumNode>(create<TPlusNode>(create<LiteralNode>(c.from)),
                                           create<TPlusNode>(create<LiteralNode>(c.to)),
                                           create<LiteralNode>(1.));
    BOOST_CHECK_EQUAL(outOfBoundsAt(expression, c.timeStep), c.expectedOutOfBounds);
}

BOOST_FIXTURE_TEST_CASE(time_sum_with_absolute_bounds, PortFieldSumTimeShiftFixture)
{
    Node* inside = create<TimeSumNode>(create<LiteralNode>(0.),
                                       create<LiteralNode>(2.),
                                       create<LiteralNode>(1.));
    Node* outside = create<TimeSumNode>(create<LiteralNode>(0.),
                                        create<LiteralNode>(3.),
                                        create<LiteralNode>(1.));
    BOOST_CHECK(!outOfBoundsAt(inside, 1));
    // An absolute bound outside the block is an error, not a reason to drop the constraint
    BOOST_CHECK_THROW(outOfBoundsAt(outside, 1), Antares::Error::InvalidArgumentError);
}

BOOST_FIXTURE_TEST_CASE(time_sum_body_shift_is_checked_at_each_window_step,
                        PortFieldSumTimeShiftFixture)
{
    // sum(t .. t+1, shift(0, +1)): at t = 1 the window is {1, 2} and the shift at 2 is out of
    // bounds, even though the shift is in bounds at t = 1
    Node* expression = create<TimeSumNode>(create<TPlusNode>(create<LiteralNode>(0.)),
                                           create<TPlusNode>(create<LiteralNode>(1.)),
                                           shifted(1.));
    BOOST_CHECK(!outOfBoundsAt(expression, 0));
    BOOST_CHECK(outOfBoundsAt(expression, 1));
}

BOOST_FIXTURE_TEST_CASE(time_sum_in_constraint_expression, PortFieldSumTimeShiftFixture)
{
    // sum(t-1 .. t, 1) <= 0
    Node* sum = create<TimeSumNode>(create<TPlusNode>(create<LiteralNode>(-1.)),
                                    create<TPlusNode>(create<LiteralNode>(0.)),
                                    create<LiteralNode>(1.));
    Node* expression = create<EqualNode>(sum, create<LiteralNode>(0.));
    BOOST_CHECK(outOfBoundsAt(expression, 0));
    BOOST_CHECK(!outOfBoundsAt(expression, 1));
}

BOOST_FIXTURE_TEST_CASE(time_sum_inside_fixed_index_uses_the_selected_step,
                        PortFieldSumTimeShiftFixture)
{
    // x + (sum(t-1 .. t, 1))[1]: the sum is evaluated at local step 1, window [0, 1]: in bounds
    Node* sum = create<TimeSumNode>(create<TPlusNode>(create<LiteralNode>(-1.)),
                                    create<TPlusNode>(create<LiteralNode>(0.)),
                                    create<LiteralNode>(1.));
    Node* expression = create<TimeIndexNode>(sum, create<LiteralNode>(1.));
    BOOST_CHECK(!outOfBoundsAt(expression, 0));
    // Selected step 0: window [-1, 0] leaves the block
    Node* sumAtZero = create<TimeSumNode>(create<TPlusNode>(create<LiteralNode>(-1.)),
                                          create<TPlusNode>(create<LiteralNode>(0.)),
                                          create<LiteralNode>(1.));
    BOOST_CHECK(outOfBoundsAt(create<TimeIndexNode>(sumAtZero, create<LiteralNode>(0.)), 1));
}

BOOST_FIXTURE_TEST_CASE(fixed_index_outside_the_block_is_an_error, PortFieldSumTimeShiftFixture)
{
    // sum(t .. t, 1)[N] varies in time: an absolute index outside the block is an error, not a drop
    for (double index: {-1., 3.})
    {
        Node* sum = create<TimeSumNode>(create<TPlusNode>(create<LiteralNode>(0.)),
                                        create<TPlusNode>(create<LiteralNode>(0.)),
                                        create<LiteralNode>(1.));
        Node* expression = create<TimeIndexNode>(sum, create<LiteralNode>(index));
        BOOST_CHECK_THROW(outOfBoundsAt(expression, 1), Antares::Error::InvalidArgumentError);
    }
}

BOOST_FIXTURE_TEST_CASE(fixed_index_on_time_independent_operand_is_not_checked,
                        PortFieldSumTimeShiftFixture)
{
    // (1)[7]: a constant is returned as is, whatever the index
    Node* expression = create<TimeIndexNode>(create<LiteralNode>(1.), create<LiteralNode>(7.));
    BOOST_CHECK(!outOfBoundsAt(expression, 1));
    // ...but a shift inside it is still checked: (shift(1, -1))[7] at t = 0
    Node* shiftedConstant = create<TimeIndexNode>(shifted(-1.), create<LiteralNode>(7.));
    BOOST_CHECK(outOfBoundsAt(shiftedConstant, 0));
}

BOOST_FIXTURE_TEST_CASE(deeply_nested_time_sums_are_checked_once_per_time_step,
                        PortFieldSumTimeShiftFixture)
{
    // 12 nested sums over a 20-step block: without caching, the innermost body is visited
    // 20^12 (about 4e15) times, i.e. the test never ends; with it, 12 * 20 times. No timing
    // assertion on purpose (flaky): a regression shows up as a timeout.
    fillContext = Api::FillContext(0, 19, 0, 19, 0);
    Node* expression = create<LiteralNode>(1.);
    for (int i = 0; i < 12; ++i)
    {
        expression = create<TimeSumNode>(create<LiteralNode>(0.),
                                         create<LiteralNode>(19.),
                                         expression);
    }

    BOOST_CHECK(!outOfBoundsAt(expression, 10));
}

BOOST_AUTO_TEST_SUITE_END()

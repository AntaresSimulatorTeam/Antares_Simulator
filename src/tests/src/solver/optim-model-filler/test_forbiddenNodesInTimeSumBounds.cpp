// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#define WIN32_LEAN_AND_MEAN

#include <unit_test_utils.h>

#include <boost/test/unit_test.hpp>

#include <antares/expressions/nodes/ExpressionsNodes.h>
#include <antares/solver/optim-model-filler/ReadLinearExpressionVisitor.h>
#include "antares/exception/LoadingError.hpp"

#include "visitorFixture.hpp"

using namespace Antares::Expressions;
using namespace Antares::Expressions::Nodes;
using namespace Antares::Expressions::Visitors;
using namespace Antares::ModelerStudy;
using namespace Antares::Optimization;

// ============================================================================
// Time-sum bounds: variables and solution-dependent nodes must be rejected
// ============================================================================

BOOST_AUTO_TEST_SUITE(forbidden_nodes_in_time_sum_bounds)

// --- Time-constant variable in a time-sum bound ----------------------------

BOOST_FIXTURE_TEST_CASE(time_constant_variable_in_time_sum_from_bound_throws,
                        VisitorFixture<ReadLinearExpressionVisitor>)
{
    // sum(k .. 2, x) where k is a time-constant variable
    // The variability check alone would let this through (k is not time-dependent),
    // but evaluating k calls solutionValue() before the solve → silent 0 or crash.
    Node* from = create<VariableNode>("var1", 0, VariabilityType::CONSTANT_IN_TIME_AND_SCENARIO);
    Node* to = create<LiteralNode>(2.);
    Node* body = create<LiteralNode>(1.);
    Node* sum = create<TimeSumNode>(from, to, body);

    ctx = Api::FillContext(0, 2, 0, 2, 0);
    BOOST_CHECK_EXCEPTION(visitor().dispatch(sum),
                          Antares::Error::LoadingError,
                          containsMessage("'VariableNode' is not allowed"));
}

BOOST_FIXTURE_TEST_CASE(time_constant_variable_in_time_sum_to_bound_throws,
                        VisitorFixture<ReadLinearExpressionVisitor>)
{
    // sum(0 .. k, x) where k is a time-constant variable
    Node* from = create<LiteralNode>(0.);
    Node* to = create<VariableNode>("var1", 0, VariabilityType::CONSTANT_IN_TIME_AND_SCENARIO);
    Node* body = create<LiteralNode>(1.);
    Node* sum = create<TimeSumNode>(from, to, body);

    ctx = Api::FillContext(0, 2, 0, 2, 0);
    BOOST_CHECK_EXCEPTION(visitor().dispatch(sum),
                          Antares::Error::LoadingError,
                          containsMessage("'VariableNode' is not allowed"));
}

// --- Variable wrapped in t+var (TPlusNode) ---------------------------------

BOOST_FIXTURE_TEST_CASE(time_constant_variable_in_tplus_time_sum_bound_throws,
                        VisitorFixture<ReadLinearExpressionVisitor>)
{
    // sum(t+k .. t+2, x) where k is a time-constant variable
    Node* from = create<TPlusNode>(
      create<VariableNode>("var1", 0, VariabilityType::CONSTANT_IN_TIME_AND_SCENARIO));
    Node* to = create<TPlusNode>(create<LiteralNode>(2.));
    Node* body = create<LiteralNode>(1.);
    Node* sum = create<TimeSumNode>(from, to, body);

    ctx = Api::FillContext(0, 2, 0, 2, 0);
    BOOST_CHECK_EXCEPTION(visitor().dispatch(sum),
                          Antares::Error::LoadingError,
                          containsMessage("'VariableNode' is not allowed"));
}

// --- Variable indexed by a constant (y[0]) in a time-sum bound -------------

BOOST_FIXTURE_TEST_CASE(indexed_variable_in_time_sum_bound_throws,
                        VisitorFixture<ReadLinearExpressionVisitor>)
{
    // sum(y[0] .. 2, x) — VariabilityVisitor reports TimeIndexNode as constant,
    // so the variability check alone would let this through; but y[0] still calls
    // solutionValue() at evaluation time.
    Node* indexedVar = create<TimeIndexNode>(
      create<VariableNode>("var1", 0, VariabilityType::VARYING_IN_TIME_ONLY),
      create<LiteralNode>(0.));
    Node* to = create<LiteralNode>(2.);
    Node* body = create<LiteralNode>(1.);
    Node* sum = create<TimeSumNode>(indexedVar, to, body);

    ctx = Api::FillContext(0, 2, 0, 2, 0);
    BOOST_CHECK_EXCEPTION(visitor().dispatch(sum),
                          Antares::Error::LoadingError,
                          containsMessage("'VariableNode' is not allowed"));
}

// --- dual() and reduced_cost() in time-sum bounds --------------------------

BOOST_FIXTURE_TEST_CASE(dual_in_time_sum_bound_throws, VisitorFixture<ReadLinearExpressionVisitor>)
{
    // sum(dual(c, 0) .. 2, x) — dual depends on the solution
    Node* from = create<FunctionNode>(FunctionNodeType::dual,
                                      create<ParameterNode>("param_3"),
                                      create<LiteralNode>(0));
    Node* to = create<LiteralNode>(2.);
    Node* body = create<LiteralNode>(1.);
    Node* sum = create<TimeSumNode>(from, to, body);

    ctx = Api::FillContext(0, 2, 0, 2, 0);
    BOOST_CHECK_EXCEPTION(visitor().dispatch(sum),
                          Antares::Error::LoadingError,
                          containsMessage("is not allowed"));
}

BOOST_FIXTURE_TEST_CASE(reduced_cost_in_time_sum_bound_throws,
                        VisitorFixture<ReadLinearExpressionVisitor>)
{
    // sum(reduced_cost(var1) .. 2, x) — reduced_cost depends on the solution
    Node* from = create<FunctionNode>(FunctionNodeType::reduced_cost,
                                      create<VariableNode>("var1", 0));
    Node* to = create<LiteralNode>(2.);
    Node* body = create<LiteralNode>(1.);
    Node* sum = create<TimeSumNode>(from, to, body);

    ctx = Api::FillContext(0, 2, 0, 2, 0);
    BOOST_CHECK_EXCEPTION(visitor().dispatch(sum),
                          Antares::Error::LoadingError,
                          containsMessage("is not allowed"));
}

// --- Valid bounds still work -----------------------------------------------

BOOST_FIXTURE_TEST_CASE(literal_bounds_in_time_sum_still_work,
                        VisitorFixture<ReadLinearExpressionVisitor>)
{
    // sum(0 .. 2, 1) — all-literal bounds should not throw
    Node* from = create<LiteralNode>(0.);
    Node* to = create<LiteralNode>(2.);
    Node* body = create<LiteralNode>(1.);
    Node* sum = create<TimeSumNode>(from, to, body);

    ctx = Api::FillContext(0, 2, 0, 2, 0);
    BOOST_CHECK_NO_THROW(visitor().dispatch(sum));
}

BOOST_FIXTURE_TEST_CASE(parameter_bounds_in_time_sum_still_work,
                        VisitorFixture<ReadLinearExpressionVisitor>)
{
    // sum(0 .. param_3, 1) — time-constant parameter is valid
    Node* from = create<LiteralNode>(0.);
    Node* to = create<ParameterNode>("param_3");
    Node* body = create<LiteralNode>(1.);
    Node* sum = create<TimeSumNode>(from, to, body);

    ctx = Api::FillContext(0, 2, 0, 2, 0);
    BOOST_CHECK_NO_THROW(visitor().dispatch(sum));
}

BOOST_AUTO_TEST_SUITE_END()

// ============================================================================
// TimeShift / TimeIndex arguments: same issue for the offset/index operand
// ============================================================================

BOOST_AUTO_TEST_SUITE(forbidden_nodes_in_time_shift_index_args)

BOOST_FIXTURE_TEST_CASE(variable_in_time_shift_offset_throws,
                        VisitorFixture<ReadLinearExpressionVisitor>)
{
    // shift(x, k) where k is a time-constant variable — k would be evaluated via
    // solutionValue() before the solve.
    Node* shifted = create<TimeShiftNode>(
      create<VariableNode>("var1", 0),
      create<VariableNode>("var2", 1, VariabilityType::CONSTANT_IN_TIME_AND_SCENARIO));

    ctx = Api::FillContext(0, 2, 0, 2, 0);
    BOOST_CHECK_EXCEPTION(visitor().dispatch(shifted),
                          Antares::Error::LoadingError,
                          containsMessage("'VariableNode' is not allowed"));
}

BOOST_FIXTURE_TEST_CASE(variable_in_time_index_argument_throws,
                        VisitorFixture<ReadLinearExpressionVisitor>)
{
    // x[k] where k is a time-constant variable
    Node* indexed = create<TimeIndexNode>(
      create<VariableNode>("var1", 0),
      create<VariableNode>("var2", 1, VariabilityType::CONSTANT_IN_TIME_AND_SCENARIO));

    ctx = Api::FillContext(0, 2, 0, 2, 0);
    BOOST_CHECK_EXCEPTION(visitor().dispatch(indexed),
                          Antares::Error::LoadingError,
                          containsMessage("'VariableNode' is not allowed"));
}

BOOST_FIXTURE_TEST_CASE(literal_in_time_shift_offset_still_works,
                        VisitorFixture<ReadLinearExpressionVisitor>)
{
    // shift(var1, 1) — literal offset is valid
    Node* shifted = create<TimeShiftNode>(create<VariableNode>("var1", 0), create<LiteralNode>(1.));

    ctx = Api::FillContext(0, 2, 0, 2, 0);
    BOOST_CHECK_NO_THROW(visitor().dispatch(shifted));
}

BOOST_FIXTURE_TEST_CASE(literal_in_time_index_argument_still_works,
                        VisitorFixture<ReadLinearExpressionVisitor>)
{
    // var1[0] — literal index is valid
    Node* indexed = create<TimeIndexNode>(create<VariableNode>("var1", 0), create<LiteralNode>(0.));

    ctx = Api::FillContext(0, 2, 0, 2, 0);
    BOOST_CHECK_NO_THROW(visitor().dispatch(indexed));
}

BOOST_AUTO_TEST_SUITE_END()

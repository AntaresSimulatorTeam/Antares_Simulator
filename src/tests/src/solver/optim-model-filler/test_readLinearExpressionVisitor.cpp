// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#define WIN32_LEAN_AND_MEAN

#include <limits>
#include <unit_test_utils.h>

#include <boost/test/unit_test.hpp>

#include <antares/expressions/nodes/ExpressionsNodes.h>
#include <antares/solver/optim-model-filler/ReadLinearExpressionVisitor.h>
#include <antares/solver/optim-model-filler/outOfBoundsTimeShift.h>
#include "antares/exception/InvalidArgumentError.hpp"
#include "antares/exception/LoadingError.hpp"
#include "antares/optimisation/linear-problem-data-impl/Scenario.h"
#include "antares/optimisation/linear-problem-data-impl/linearProblemData.h"
#include "antares/optimisation/linear-problem-data-impl/timeSeriesSet.h"
#include "antares/study/system-model/connection.h"

#include "visitorFixture.hpp"
using namespace Antares::Expressions;
using namespace Antares::Expressions::Nodes;
using namespace Antares::Expressions::Visitors;
using namespace Antares::ModelerStudy;
using namespace Antares::Optimization;

BOOST_AUTO_TEST_SUITE(_read_linear_expression_visitor_)

BOOST_FIXTURE_TEST_CASE(name, VisitorFixture<ReadLinearExpressionVisitor>)
{
    BOOST_CHECK_EQUAL(visitor().name(), "ReadLinearExpressionVisitor");
}

BOOST_FIXTURE_TEST_CASE(visit_literal, VisitorFixture<ReadLinearExpressionVisitor>)
{
    Node* node = create<LiteralNode>(5.);
    auto linear_expression = visitor().dispatch(node);
    BOOST_REQUIRE_EQUAL(linear_expression.size(), 1);
    BOOST_CHECK_EQUAL(linear_expression[0].constant(), 5.);
    BOOST_CHECK_EQUAL(linear_expression[0].size(), 0);
}

BOOST_FIXTURE_TEST_CASE(visit_max_two_literals, VisitorFixture<ReadLinearExpressionVisitor>)
{
    Node* five = create<LiteralNode>(5.);
    Node* six = create<LiteralNode>(6.);
    Node* max = create<FunctionNode>(FunctionNodeType::max, five, six);
    auto linear_expression = visitor().dispatch(max);
    BOOST_REQUIRE_EQUAL(linear_expression.size(), 1);
    BOOST_CHECK_EQUAL(linear_expression[0].constant(), 6.);
    BOOST_CHECK_EQUAL(linear_expression[0].size(), 0);
}

BOOST_FIXTURE_TEST_CASE(visit_min_two_literals, VisitorFixture<ReadLinearExpressionVisitor>)
{
    Node* five = create<LiteralNode>(5.);
    Node* six = create<LiteralNode>(6.);
    Node* min = create<FunctionNode>(FunctionNodeType::min, five, six);
    auto linear_expression = visitor().dispatch(min);
    BOOST_REQUIRE_EQUAL(linear_expression.size(), 1);
    BOOST_CHECK_EQUAL(linear_expression[0].constant(), 5.);
    BOOST_CHECK_EQUAL(linear_expression[0].size(), 0);
}

BOOST_FIXTURE_TEST_CASE(visit_pow_two_literals, VisitorFixture<ReadLinearExpressionVisitor>)
{
    Node* five = create<LiteralNode>(5.);
    Node* six = create<LiteralNode>(6.);
    Node* pow = create<FunctionNode>(FunctionNodeType::pow, five, six);
    auto linear_expression = visitor().dispatch(pow);
    BOOST_REQUIRE_EQUAL(linear_expression.size(), 1);
    BOOST_CHECK_EQUAL(linear_expression[0].constant(), std::pow(5, 6));
    BOOST_CHECK_EQUAL(linear_expression[0].size(), 0);
}

BOOST_FIXTURE_TEST_CASE(visit_pow_simple_linear_0, VisitorFixture<ReadLinearExpressionVisitor>)
{
    Node* variable = create<VariableNode>("variable", 0 /* index */);
    Node* eight = create<LiteralNode>(8);
    Node* zero = create<LiteralNode>(0.);
    Node* mult = create<MultiplicationNode>(eight, variable);
    Node* pow = create<FunctionNode>(FunctionNodeType::pow, mult, zero); // (8 * variable)^0
    auto linear_expression = visitor().dispatch(pow);
    BOOST_REQUIRE_EQUAL(linear_expression.size(), 1);
    BOOST_CHECK_EQUAL(linear_expression[0].constant(), 1);
    BOOST_CHECK_EQUAL(linear_expression[0].size(), 0);
}

BOOST_FIXTURE_TEST_CASE(visit_pow_simple_linear_1, VisitorFixture<ReadLinearExpressionVisitor>)
{
    Node* variable = create<VariableNode>("variable", 0);
    Node* eight = create<LiteralNode>(8);
    Node* one = create<LiteralNode>(1.);
    Node* mult = create<MultiplicationNode>(eight, variable);
    Node* pow = create<FunctionNode>(FunctionNodeType::pow, mult, one); // (8 * variable)^1
    auto linear_expression = visitor().dispatch(pow);
    BOOST_REQUIRE_EQUAL(linear_expression.size(), 1);
    BOOST_CHECK_EQUAL(linear_expression[0].constant(), 0);
    BOOST_CHECK_EQUAL(linear_expression[0].size(), 1);
    BOOST_CHECK(linear_expression[0].hasCoefs());
    BOOST_CHECK_EQUAL(linear_expression[0].begin()->second, 8);
}

BOOST_FIXTURE_TEST_CASE(visit_pow_simple__non_linear_linear,
                        VisitorFixture<ReadLinearExpressionVisitor>)
{
    Node* variable = create<VariableNode>("variable", 0);
    Node* eight = create<LiteralNode>(8);
    Node* six = create<LiteralNode>(6.);
    Node* mult = create<MultiplicationNode>(eight, variable);
    Node* pow = create<FunctionNode>(FunctionNodeType::pow, mult, six); // (8 * variable)^6
    BOOST_CHECK_THROW(visitor().dispatch(pow), std::invalid_argument);
}

BOOST_FIXTURE_TEST_CASE(visit_literal_plus_param, VisitorFixture<ReadLinearExpressionVisitor>)
{
    // 5 + param(3) = 8
    Node* sum = create<SumNode>(create<LiteralNode>(5.), create<ParameterNode>("param_3"));
    auto linear_expression = visitor().dispatch(sum);
    BOOST_REQUIRE_EQUAL(linear_expression.size(), 1);
    BOOST_CHECK_EQUAL(linear_expression[0].constant(), 8.);
    BOOST_CHECK_EQUAL(linear_expression[0].size(), 0);
}

BOOST_FIXTURE_TEST_CASE(visit__max_literal__param, VisitorFixture<ReadLinearExpressionVisitor>)
{
    // max(5, param(3)) = 5
    Node* maxNode = create<FunctionNode>(FunctionNodeType::max,
                                         create<LiteralNode>(5.),
                                         create<ParameterNode>("param_3"));
    auto linear_expression = visitor().dispatch(maxNode);
    BOOST_REQUIRE_EQUAL(linear_expression.size(), 1);
    BOOST_CHECK_EQUAL(linear_expression[0].constant(), 5.);
    BOOST_CHECK_EQUAL(linear_expression[0].size(), 0);
}

BOOST_FIXTURE_TEST_CASE(visit__min_literal__param, VisitorFixture<ReadLinearExpressionVisitor>)
{
    // min(5, param(3)) = 3
    Node* minNode = create<FunctionNode>(FunctionNodeType::min,
                                         create<LiteralNode>(5.),
                                         create<ParameterNode>("param_3"));
    auto linear_expression = visitor().dispatch(minNode);
    BOOST_REQUIRE_EQUAL(linear_expression.size(), 1);
    BOOST_CHECK_EQUAL(linear_expression[0].constant(), 3.);
    BOOST_CHECK_EQUAL(linear_expression[0].size(), 0);
}

BOOST_FIXTURE_TEST_CASE(linear_expr_from_floor_of_a_literal,
                        VisitorFixture<ReadLinearExpressionVisitor>)
{
    // floor(4.5) = 4
    Node* floorNode = create<FunctionNode>(FunctionNodeType::floor, create<LiteralNode>(4.5));

    auto linear_expression = visitor().dispatch(floorNode);

    BOOST_REQUIRE_EQUAL(linear_expression.size(), 1);
    BOOST_CHECK_EQUAL(linear_expression[0].constant(), 4.);
    BOOST_CHECK_EQUAL(linear_expression[0].hasCoefs(), false); // Not variable
}

BOOST_FIXTURE_TEST_CASE(linear_expr_from_floor_of_a_constant_param,
                        VisitorFixture<ReadLinearExpressionVisitor>)
{
    // floor(param(4.5)) = 4
    Node* floorNode = create<FunctionNode>(FunctionNodeType::floor,
                                           create<ParameterNode>("four.five"));

    auto linear_expression = visitor().dispatch(floorNode);

    BOOST_REQUIRE_EQUAL(linear_expression.size(), 1);
    BOOST_CHECK_EQUAL(linear_expression[0].constant(), 4.);
    BOOST_CHECK_EQUAL(linear_expression[0].hasCoefs(), false); // Not variable
}

BOOST_FIXTURE_TEST_CASE(linear_expr_from_floor_of_a_variable_throws,
                        VisitorFixture<ReadLinearExpressionVisitor>)
{
    // floor(7 * var) is not linear: argument has non-zero coefficients
    Node* var = create<VariableNode>("var", 0);
    Node* product = create<MultiplicationNode>(create<LiteralNode>(7.), var);
    Node* floorNode = create<FunctionNode>(FunctionNodeType::floor, product);

    BOOST_CHECK_EXCEPTION(visitor().dispatch(floorNode),
                          std::invalid_argument,
                          containsMessage(
                            "floor operator: its argument is not constant, but has to be."));
}

BOOST_FIXTURE_TEST_CASE(linear_expr_from_ceil_of_a_literal,
                        VisitorFixture<ReadLinearExpressionVisitor>)
{
    // ceil(4.5) = 5
    Node* ceilNode = create<FunctionNode>(FunctionNodeType::ceil, create<LiteralNode>(4.5));

    auto linear_expression = visitor().dispatch(ceilNode);

    BOOST_REQUIRE_EQUAL(linear_expression.size(), 1);
    BOOST_CHECK_EQUAL(linear_expression[0].constant(), 5.);
    BOOST_CHECK_EQUAL(linear_expression[0].hasCoefs(), false); // Not variable
}

BOOST_FIXTURE_TEST_CASE(linear_expr_from_ceil_of_a_constant_param,
                        VisitorFixture<ReadLinearExpressionVisitor>)
{
    // ceil(param(4.5)) = 5
    Node* ceilNode = create<FunctionNode>(FunctionNodeType::ceil,
                                          create<ParameterNode>("four.five"));

    auto linear_expression = visitor().dispatch(ceilNode);

    BOOST_REQUIRE_EQUAL(linear_expression.size(), 1);
    BOOST_CHECK_EQUAL(linear_expression[0].constant(), 5.);
    BOOST_CHECK_EQUAL(linear_expression[0].hasCoefs(), false); // Not variable
}

BOOST_FIXTURE_TEST_CASE(linear_expr_from_ceil_of_a_variable_throws,
                        VisitorFixture<ReadLinearExpressionVisitor>)
{
    // ceil(7 * var) is not linear: argument has non-zero coefficients
    Node* var = create<VariableNode>("var", 0);
    Node* product = create<MultiplicationNode>(create<LiteralNode>(7.), var);
    Node* ceilNode = create<FunctionNode>(FunctionNodeType::ceil, product);

    BOOST_CHECK_EXCEPTION(visitor().dispatch(ceilNode),
                          std::invalid_argument,
                          containsMessage(
                            "ceil operator: its argument is not constant, but has to be."));
}

BOOST_FIXTURE_TEST_CASE(linear_expr_from_round_of_a_literal,
                        VisitorFixture<ReadLinearExpressionVisitor>)
{
    // round(4.4) = 4
    Node* roundNode = create<FunctionNode>(FunctionNodeType::round, create<LiteralNode>(4.4));

    auto linear_expression = visitor().dispatch(roundNode);

    BOOST_REQUIRE_EQUAL(linear_expression.size(), 1);
    BOOST_CHECK_EQUAL(linear_expression[0].constant(), 4.);
    BOOST_CHECK_EQUAL(linear_expression[0].hasCoefs(), false);
}

BOOST_FIXTURE_TEST_CASE(linear_expr_from_round_of_a_constant_param,
                        VisitorFixture<ReadLinearExpressionVisitor>)
{
    // round(param(4.5)) = 5
    Node* roundNode = create<FunctionNode>(FunctionNodeType::round,
                                           create<ParameterNode>("four.five"));

    auto linear_expression = visitor().dispatch(roundNode);

    BOOST_REQUIRE_EQUAL(linear_expression.size(), 1);
    BOOST_CHECK_EQUAL(linear_expression[0].constant(), 5.);
    BOOST_CHECK_EQUAL(linear_expression[0].hasCoefs(), false);
}

BOOST_FIXTURE_TEST_CASE(linear_expr_from_round_of_a_variable_throws,
                        VisitorFixture<ReadLinearExpressionVisitor>)
{
    // round(7 * var) is not linear: argument has non-zero coefficients
    Node* var = create<VariableNode>("var", 0);
    Node* product = create<MultiplicationNode>(create<LiteralNode>(7.), var);
    Node* roundNode = create<FunctionNode>(FunctionNodeType::round, product);

    BOOST_CHECK_EXCEPTION(visitor().dispatch(roundNode),
                          std::invalid_argument,
                          containsMessage(
                            "round operator: its argument is not constant, but has to be."));
}

BOOST_FIXTURE_TEST_CASE(linear_expr_from_abs_of_a_literal,
                        VisitorFixture<ReadLinearExpressionVisitor>)
{
    // abs(-4.5) = 4.5
    Node* absNode = create<FunctionNode>(FunctionNodeType::abs, create<LiteralNode>(-4.5));

    auto linear_expression = visitor().dispatch(absNode);

    BOOST_REQUIRE_EQUAL(linear_expression.size(), 1);
    BOOST_CHECK_EQUAL(linear_expression[0].constant(), 4.5);
    BOOST_CHECK_EQUAL(linear_expression[0].hasCoefs(), false);
}

BOOST_FIXTURE_TEST_CASE(linear_expr_from_abs_of_a_constant_param,
                        VisitorFixture<ReadLinearExpressionVisitor>)
{
    // abs(param(-2)) = 2
    Node* absNode = create<FunctionNode>(FunctionNodeType::abs, create<ParameterNode>("param1"));

    auto linear_expression = visitor().dispatch(absNode);

    BOOST_REQUIRE_EQUAL(linear_expression.size(), 1);
    BOOST_CHECK_EQUAL(linear_expression[0].constant(), 2.);
    BOOST_CHECK_EQUAL(linear_expression[0].hasCoefs(), false);
}

BOOST_FIXTURE_TEST_CASE(linear_expr_from_abs_of_a_variable_throws,
                        VisitorFixture<ReadLinearExpressionVisitor>)
{
    // abs(7 * var) is not linear: argument has non-zero coefficients
    Node* var = create<VariableNode>("var", 0);
    Node* product = create<MultiplicationNode>(create<LiteralNode>(7.), var);
    Node* absNode = create<FunctionNode>(FunctionNodeType::abs, product);

    BOOST_CHECK_EXCEPTION(visitor().dispatch(absNode),
                          std::invalid_argument,
                          containsMessage(
                            "abs operator: its argument is not constant, but has to be."));
}

BOOST_FIXTURE_TEST_CASE(visit_literal_plus_param_plus_var,
                        VisitorFixture<ReadLinearExpressionVisitor>)
{
    // 60 + param(-5) + 7 * var = { 55, {var : 7} }
    Node* product = create<MultiplicationNode>(create<LiteralNode>(7.),
                                               create<VariableNode>("var", 0));
    Node* sum = create<SumNode>(create<LiteralNode>(60.),
                                create<ParameterNode>("param_m5"),
                                product);
    auto linear_expression = visitor().dispatch(sum);
    BOOST_REQUIRE_EQUAL(linear_expression.size(), 1 /* timestep (constant expression) */);

    // Constant
    BOOST_CHECK_EQUAL(linear_expression[0].constant(), 55.);

    // Coefs
    BOOST_CHECK_EQUAL(linear_expression[0].size(), 1);
    BOOST_CHECK_EQUAL(linear_expression[0][0].first, 0);
    BOOST_CHECK_EQUAL(linear_expression[0][0].second, 7.);
}

BOOST_FIXTURE_TEST_CASE(visit_timeSum, VisitorFixture<ReadLinearExpressionVisitor>)
{
    // param = {0, 1, 2}
    // 5 + sum( t-2 .. t+1, param) :
    //
    // t = 0 :
    // 5 + param[-2] + param[-1] + param[0] + param[1] = 5 + (1 + 2 + 0 + 1) = 9
    //
    // t = 1 :
    // 5 +param[-1] + param[0] + param[1] + param[2] --> 5 + (2 + 0 + 1 + 2) = 10
    Node* from = create<TPlusNode>(create<LiteralNode>(-2.));
    Node* to = create<TPlusNode>(create<LiteralNode>(1.));
    Node* sum = create<SumNode>(create<LiteralNode>(5.),
                                create<TimeSumNode>(from, to, create<ParameterNode>("param_ts")));

    ctx = Api::FillContext(0, 2, 0, 2, 0);

    auto linear_expression = visitor().dispatch(sum);
    BOOST_REQUIRE_EQUAL(linear_expression.size(), 3 /* timesteps */);

    // Constants
    BOOST_CHECK_EQUAL(linear_expression[0].constant(), 9.);
    BOOST_CHECK_EQUAL(linear_expression[1].constant(), 10.);

    // Coefs
    BOOST_CHECK_EQUAL(linear_expression[0].size(), 0);
    BOOST_CHECK_EQUAL(linear_expression[1].size(), 0);
}

BOOST_FIXTURE_TEST_CASE(visit_timeSum_with_mixed_bounds,
                        VisitorFixture<ReadLinearExpressionVisitor>)
{
    // param = {0, 1, 2}
    // 5 + sum( 1 .. t+1, param)
    Node* from = create<LiteralNode>(1.);
    Node* to = create<TPlusNode>(create<LiteralNode>(1.));
    Node* sum = create<SumNode>(create<LiteralNode>(5.),
                                create<TimeSumNode>(from, to, create<ParameterNode>("param_ts")));

    ctx = Api::FillContext(0, 2, 0, 2, 0);

    auto linear_expression = visitor().dispatch(sum);
    BOOST_REQUIRE_EQUAL(linear_expression.size(), 3);

    BOOST_CHECK_EQUAL(linear_expression[0].constant(), 6.);
    BOOST_CHECK_EQUAL(linear_expression[1].constant(), 8.);
    BOOST_CHECK_EQUAL(linear_expression[2].constant(), 8.);

    BOOST_CHECK_EQUAL(linear_expression[0].size(), 0);
    BOOST_CHECK_EQUAL(linear_expression[1].size(), 0);
    BOOST_CHECK_EQUAL(linear_expression[2].size(), 0);
}

BOOST_FIXTURE_TEST_CASE(visit_timeSum_with_time_dependent_fixed_bound_throws,
                        VisitorFixture<ReadLinearExpressionVisitor>)
{
    Node* from = create<VariableNode>("var1", 0, VariabilityType::VARYING_IN_TIME_ONLY);
    Node* to = create<LiteralNode>(2.);
    Node* sum = create<TimeSumNode>(from, to, create<LiteralNode>(1.));

    BOOST_CHECK_EXCEPTION(visitor().dispatch(sum),
                          Antares::Error::LoadingError,
                          containsMessage("'VariableNode' is not allowed"));
}

BOOST_FIXTURE_TEST_CASE(visit_timeSum_with_time_dependent_moving_bound_throws,
                        VisitorFixture<ReadLinearExpressionVisitor>)
{
    Node* from = create<LiteralNode>(1.);
    Node* to = create<TPlusNode>(create<VariableNode>("var1", 0));
    Node* sum = create<TimeSumNode>(from, to, create<LiteralNode>(1.));

    BOOST_CHECK_EXCEPTION(visitor().dispatch(sum),
                          Antares::Error::LoadingError,
                          containsMessage("'VariableNode' is not allowed"));
}

BOOST_FIXTURE_TEST_CASE(visit_AllTimeSum, VisitorFixture<ReadLinearExpressionVisitor>)
{
    // param = {0, 1, 2}
    // 5 + sum(param) = 5 + param[0] + param[1] + param[2] = 5 + (0 + 1 + 2)  = 8

    Node* sum = create<SumNode>(create<LiteralNode>(5.),
                                create<AllTimeSumNode>(create<ParameterNode>("param_ts")));

    ctx = Api::FillContext(0, 2, 0, 2, 0);
    auto linear_expression = visitor().dispatch(sum);
    BOOST_REQUIRE_EQUAL(linear_expression.size(), 3 /* timesteps */);

    // Constants
    BOOST_CHECK_EQUAL(linear_expression[0].constant(), 8.);

    // Coefs
    BOOST_CHECK_EQUAL(linear_expression[0].size(), 0);
}

BOOST_FIXTURE_TEST_CASE(visit_timeSum_with_time_dependent_variable_coefficients,
                        VisitorFixture<ReadLinearExpressionVisitor>)
{
    // var1 is time-dependent, so the number of coefficients in the sum reflects the window size.
    // 0..3, 1..3, 2..3, 3..3 -> 4, 3, 2, 1 coefficients.
    Node* var = create<VariableNode>("var1", 0, VariabilityType::VARYING_IN_TIME_ONLY);

    ctx = Api::FillContext(0, 3, 0, 3, 0);

    auto sum = create<TimeSumNode>(create<LiteralNode>(1.),
                                   create<TPlusNode>(create<LiteralNode>(0)),
                                   var);

    auto expr = visitor().dispatch(sum);

    BOOST_REQUIRE_EQUAL(expr[0].size(), 0); // sum(1..0, var1) = 0
    BOOST_REQUIRE_EQUAL(expr[1].size(), 1); // sum(1..1, var1) = var1[1]
    BOOST_REQUIRE_EQUAL(expr[2].size(), 2); // sum(1..2, var1) = var1[1] + var1[2]
    BOOST_REQUIRE_EQUAL(expr[3].size(), 3); // sum(1..3, var1) = var1[1] + var1[2] + var1[3]
}

BOOST_FIXTURE_TEST_CASE(visit_literal_plus_time_dependent_param_plus_var,
                        VisitorFixture<ReadLinearExpressionVisitor>)
{
    // 60 + param_at_0 + 7 * var = { 60, {var : 7} }
    // 60 + param_at_1 + 7 * var = { 61, {var : 7} }
    Node* product = create<MultiplicationNode>(create<LiteralNode>(7.),
                                               create<VariableNode>("var", 0));
    Node* sum = create<SumNode>(create<LiteralNode>(60.),
                                create<ParameterNode>("param_ts"),
                                product);

    unsigned hour_0 = 0;
    unsigned hour_1 = 1;
    ctx = Api::FillContext(hour_0, hour_1, hour_0, hour_1, 0);
    auto linear_expression = visitor().dispatch(sum);
    BOOST_REQUIRE_EQUAL(linear_expression.size(), 2 /* timesteps */);
    // Constants
    BOOST_CHECK_EQUAL(linear_expression[0].constant(), 60.);
    BOOST_CHECK_EQUAL(linear_expression[1].constant(), 61.);

    // Coefs
    auto checkAt = [&](unsigned int t)
    {
        BOOST_REQUIRE_EQUAL(linear_expression[t].size(), 1);
        BOOST_CHECK_EQUAL(linear_expression[t][0].first, t);
        BOOST_CHECK_EQUAL(linear_expression[t][0].second, 7.);
    };
    checkAt(0);
    checkAt(1);
}

BOOST_FIXTURE_TEST_CASE(visit_negate_literal_plus_var, VisitorFixture<ReadLinearExpressionVisitor>)
{
    // -(60 + 7 * var) = { -60, {var : -7} }
    Node* product = create<MultiplicationNode>(create<LiteralNode>(7.),
                                               create<VariableNode>("var", 0));
    Node* sum = create<SumNode>(create<LiteralNode>(60.), product);
    Node* neg = create<NegationNode>(sum);
    auto linear_expression = visitor().dispatch(neg);
    BOOST_REQUIRE_EQUAL(linear_expression.size(), 1 /* timesteps */);

    // Constants
    BOOST_CHECK_EQUAL(linear_expression[0].constant(), -60.);

    // Coefs
    BOOST_CHECK_EQUAL(linear_expression[0].size(), 1);
    BOOST_CHECK_EQUAL(linear_expression[0][0].first, 0);
    BOOST_CHECK_EQUAL(linear_expression[0][0].second, -7.);
}

BOOST_FIXTURE_TEST_CASE(visit_literal_minus_var, VisitorFixture<ReadLinearExpressionVisitor>)
{
    // 60 - 7 * var = { 60, {var : -7} }
    Node* product = create<MultiplicationNode>(create<LiteralNode>(7.),
                                               create<VariableNode>("var", 0));
    Node* sub = create<SubtractionNode>(create<LiteralNode>(60.), product);
    auto linear_expression = visitor().dispatch(sub);
    BOOST_REQUIRE_EQUAL(linear_expression.size(), 1 /* timesteps */);

    // Constants
    BOOST_CHECK_EQUAL(linear_expression[0].constant(), 60.);

    // Coefs
    BOOST_REQUIRE_EQUAL(linear_expression[0].size(), 1);
    BOOST_CHECK_EQUAL(linear_expression[0][0].first, 0);
    BOOST_CHECK_EQUAL(linear_expression[0][0].second, -7.);
}

BOOST_FIXTURE_TEST_CASE(visit_complex_expression, VisitorFixture<ReadLinearExpressionVisitor>)
{
    // 2 * (13 + 3 * param1(-2) + 14 * var1) / 7 + param2(8) + 6 * var2 = {10 ; {var1:4, var2:6}}

    // small_sum = 13 + 3 * param1(-2) + 14 * var1
    Node* small_sum = create<SumNode>(create<LiteralNode>(13.),
                                      create<MultiplicationNode>(create<LiteralNode>(3),
                                                                 create<ParameterNode>("param1")),
                                      create<MultiplicationNode>(create<LiteralNode>(14),
                                                                 create<VariableNode>("var1", 0)));

    // big_sum = 2 * small_sum / 7 + param2(8) + 6 * var2
    Node* big_sum = create<SumNode>(
      create<DivisionNode>(create<MultiplicationNode>(create<LiteralNode>(2.), small_sum),
                           create<LiteralNode>(7.)), // 2 * small_sum / 7
      create<ParameterNode>("param2"),               // param2
      create<MultiplicationNode>(create<LiteralNode>(6.),
                                 create<VariableNode>("var2", 1)) // 6 * var2
    );

    auto linear_expression = visitor().dispatch(big_sum);
    // Constants
    BOOST_CHECK_EQUAL(linear_expression[0].constant(), 10.);

    // Coefs
    BOOST_REQUIRE_EQUAL(linear_expression[0].size(), 2);

    BOOST_CHECK_EQUAL(linear_expression[0][0].first, 0);
    BOOST_CHECK_EQUAL(linear_expression[0][0].second, 4.);

    BOOST_CHECK_EQUAL(linear_expression[0][1].first, 1);
    BOOST_CHECK_EQUAL(linear_expression[0][1].second, 6.);
}

BOOST_FIXTURE_TEST_CASE(comparison_nodes__exception_thrown,
                        VisitorFixture<ReadLinearExpressionVisitor>)
{
    Node* literal = create<LiteralNode>(5.);
    auto predicate = containsMessage("A linear expression can't contain comparison operators.");

    Node* node = create<EqualNode>(literal, literal);
    BOOST_CHECK_EXCEPTION(visitor().dispatch(node),
                          Antares::Error::InvalidArgumentError,
                          predicate);

    node = create<LessThanOrEqualNode>(literal, literal);
    BOOST_CHECK_EXCEPTION(visitor().dispatch(node),
                          Antares::Error::InvalidArgumentError,
                          predicate);

    node = create<GreaterThanOrEqualNode>(literal, literal);
    BOOST_CHECK_EXCEPTION(visitor().dispatch(node),
                          Antares::Error::InvalidArgumentError,
                          predicate);
}

BOOST_FIXTURE_TEST_CASE(not_implemented_nodes__exception_thrown,
                        VisitorFixture<ReadLinearExpressionVisitor>)
{
    Node* node = create<PortFieldNode>("port", "field");

    BOOST_CHECK_EXCEPTION(
      visitor().dispatch(node),
      Antares::Error::InvalidArgumentError,
      containsMessage("Port field 'port.field' cannot be used directly in a linear expression. "
                      "Use 'sum_connections(port.field)' to aggregate port field values from "
                      "connected components."));

    node = create<FunctionNode>(FunctionNodeType::dual,
                                create<ParameterNode>("constraint1"),
                                create<LiteralNode>(0));
    BOOST_CHECK_EXCEPTION(visitor().dispatch(node),
                          Antares::Error::InvalidArgumentError,
                          containsMessage(
                            "A linear expression can't contain extra output operator dual."));

    node = create<FunctionNode>(FunctionNodeType::reduced_cost, create<VariableNode>("var", 0));
    BOOST_CHECK_EXCEPTION(
      visitor().dispatch(node),
      Antares::Error::InvalidArgumentError,
      containsMessage("A linear expression can't contain extra output operator reduced_cost."));
}

BOOST_AUTO_TEST_CASE(area_connection_price_field_forbidden_in_linear_expression)
{
    // Defense in depth: ModelConverter already rejects this at parse time
    // (see checkPriceFieldNotUsedInConstraintsOrObjectives), this test exercises the
    // ReadLinearExpressionVisitor-level guard directly, bypassing that earlier check.
    SystemModel::AreaConnection areaConnection{.inject_to_balance = "flow",
                                               .spillage_bound = "",
                                               .unsupplied_energy_bound = "",
                                               .price = "price"};
    SystemModel::PortType portType("flow_port",
                                   {SystemModel::PortField("flow"),
                                    SystemModel::PortField("price")},
                                   areaConnection);
    SystemModel::Port port("generation", portType);

    SystemModel::Model model = SystemModel::ModelBuilder()
                                 .withId("gen_model")
                                 .withPorts({port})
                                 .build();
    SystemModel::Component component = SystemModel::ComponentBuilder()
                                         .withId("gen1")
                                         .withModel(&model)
                                         .withScenarioGroupId("GROUP")
                                         .build();
    component.addAreaConnection("generation", "area1");

    MockLinearProblem linearProblem(false);
    OptimEntityContainer optimContainer(linearProblem);
    std::vector<SystemModel::Component> components;
    components.push_back(std::move(component));
    optimContainer.addFromSystemComponents(components);

    MockLinearProblemData data;
    ScenarioGroupRepository scenarioGroupRepository = createScenario();
    Api::FillContext ctx{0, 0, 0, 0, 0};

    ReadLinearExpressionVisitor visitor(optimContainer,
                                        ctx,
                                        components[0],
                                        &data,
                                        scenarioGroupRepository);

    PortFieldSumNode priceSum("generation", "price");
    BOOST_CHECK_EXCEPTION(
      visitor.dispatch(&priceSum),
      Antares::Error::InvalidArgumentError,
      containsMessage("Field 'price' of port 'generation' holds the dual value of a legacy area's "
                      "balance equation and can only be used in extra-outputs, not in a linear "
                      "expression."));

    // Unconnected port with a no_connection_expr must still reject the price field
    SystemModel::Component unconnected = SystemModel::ComponentBuilder()
                                           .withId("gen2")
                                           .withModel(&model)
                                           .withScenarioGroupId("GROUP")
                                           .build();
    ReadLinearExpressionVisitor unconnectedVisitor(optimContainer,
                                                   ctx,
                                                   unconnected,
                                                   &data,
                                                   scenarioGroupRepository);
    LiteralNode fallback(42.);
    PortFieldSumNode priceSumWithFallback("generation", "price", &fallback);
    BOOST_CHECK_EXCEPTION(
      unconnectedVisitor.dispatch(&priceSumWithFallback),
      Antares::Error::InvalidArgumentError,
      containsMessage("Field 'price' of port 'generation' holds the dual value of a legacy area's "
                      "balance equation and can only be used in extra-outputs, not in a linear "
                      "expression."));
}

BOOST_FIXTURE_TEST_CASE(sum_connections_on_unconnected_port_uses_no_connection_expr,
                        VisitorFixture<ReadLinearExpressionVisitor>)
{
    // sum_connections(port.field, no_connection_expr = param_3 + 7 * var) = { 3, {var : 7} }
    Node* product = create<MultiplicationNode>(create<LiteralNode>(7.),
                                               create<VariableNode>("var", 0));
    Node* noConnectionExpr = create<SumNode>(create<ParameterNode>("param_3"), product);
    Node* node = create<PortFieldSumNode>("port", "field", noConnectionExpr);

    auto linear_expression = visitor().dispatch(node);
    BOOST_REQUIRE_EQUAL(linear_expression.size(), 1);
    BOOST_CHECK_EQUAL(linear_expression[0].constant(), 3.);
    BOOST_REQUIRE_EQUAL(linear_expression[0].size(), 1);
    BOOST_CHECK_EQUAL(linear_expression[0][0].first, 0);
    BOOST_CHECK_EQUAL(linear_expression[0][0].second, 7.);
}

BOOST_FIXTURE_TEST_CASE(sum_connections_on_connected_port_ignores_no_connection_expr,
                        VisitorFixture<ReadLinearExpressionVisitor>)
{
    SystemModel::PortField field("field");
    SystemModel::Port port("port", SystemModel::PortType("port_type", {field}));

    // A peer component sends 5 through "port.field"
    Registry<Node> peerRegistry;
    Node* five = peerRegistry.create<LiteralNode>(5.);
    std::vector<SystemModel::PortFieldDefinition> definitions;
    definitions.emplace_back(port,
                             field,
                             SystemModel::Expression("5",
                                                     NodeRegistry(five, std::move(peerRegistry))));
    auto peerModel = SystemModel::ModelBuilder()
                       .withId("peer_model")
                       .withPorts({port})
                       .withPortFieldDefinitions(std::move(definitions))
                       .build();
    auto peer = SystemModel::ComponentBuilder()
                  .withId("peer")
                  .withModel(&peerModel)
                  .withScenarioGroupId("group")
                  .build();

    // The receiving component has a default (8) for its connected port
    auto receiverModel = SystemModel::ModelBuilder()
                           .withId("receiver_model")
                           .withPorts({port})
                           .build();
    auto receiver = SystemModel::ComponentBuilder()
                      .withId("receiver")
                      .withModel(&receiverModel)
                      .withScenarioGroupId("group")
                      .build();
    receiver.addComponentConnection("port", SystemModel::ConnectionEnd(peer, port));

    Node* node = create<PortFieldSumNode>("port", "field", create<LiteralNode>(8.));

    ReadLinearExpressionVisitor receiverVisitor(optimContainer,
                                                ctx,
                                                receiver,
                                                &data,
                                                scenarioGroupRepository);
    auto linear_expression = receiverVisitor.dispatch(node);
    BOOST_REQUIRE_EQUAL(linear_expression.size(), 1);
    BOOST_CHECK_EQUAL(linear_expression[0].constant(), 5.);
    BOOST_CHECK_EQUAL(linear_expression[0].size(), 0);
}

BOOST_FIXTURE_TEST_CASE(visit_timeSum_with_inverted_bounds_returns_zero,
                        VisitorFixture<ReadLinearExpressionVisitor>)
{
    // sum(t+5 .. t+1, param) with from > to should return 0
    Node* from = create<TPlusNode>(create<LiteralNode>(5.));
    Node* to = create<TPlusNode>(create<LiteralNode>(1.));
    Node* sum = create<TimeSumNode>(from, to, create<ParameterNode>("param_ts"));

    ctx = Api::FillContext(0, 2, 0, 2, 0);
    auto linear_expression = visitor().dispatch(sum);

    BOOST_REQUIRE_EQUAL(linear_expression.size(), 3);
    BOOST_CHECK_EQUAL(linear_expression[0].constant(), 0.);
    BOOST_CHECK_EQUAL(linear_expression[1].constant(), 0.);
    BOOST_CHECK_EQUAL(linear_expression[2].constant(), 0.);
}

BOOST_FIXTURE_TEST_CASE(visit_timeSum_with_invalid_bounds_throws,
                        VisitorFixture<ReadLinearExpressionVisitor>)
{
    ctx = Api::FillContext(0, 2, 0, 2, 0); // block of 3 steps: absolute indices are in [0, 2]
    constexpr double intMax = std::numeric_limits<int>::max();
    const auto sumOf = [this](Node* from, Node* to, Node* operand)
    { return create<TimeSumNode>(from, to, operand); };

    // Series and constant operands go through different branches
    for (Node* operand: {static_cast<Node*>(create<ParameterNode>("param_ts")),
                         static_cast<Node*>(create<LiteralNode>(13.))})
    {
        const std::vector<std::pair<Node*, Node*>> invalidBounds = {
          {create<LiteralNode>(0.), create<LiteralNode>(3.)},  // above the block
          {create<LiteralNode>(-1.), create<LiteralNode>(2.)}, // below the block
          {create<LiteralNode>(0.), create<LiteralNode>(1.5)}, // not an integer
          {create<TPlusNode>(create<LiteralNode>(0.)), create<TPlusNode>(create<LiteralNode>(1.5))},
          {create<TPlusNode>(create<LiteralNode>(1.5)), create<TPlusNode>(create<LiteralNode>(0.))},
          {create<TPlusNode>(create<LiteralNode>(0.)),
           create<TPlusNode>(create<LiteralNode>(intMax))}};
        for (const auto& [from, to]: invalidBounds)
        {
            BOOST_CHECK_THROW(visitor().dispatch(sumOf(from, to, operand)),
                              Antares::Error::InvalidArgumentError);
        }
    }
}

namespace
{
// Offsets that are not integers or do not fit in an int
std::vector<double> invalidTimeShiftOffsets()
{
    return {1.5,
            -1.5,
            static_cast<double>(std::numeric_limits<int>::max()) + 1,
            static_cast<double>(std::numeric_limits<int>::min()) - 1,
            std::numeric_limits<double>::infinity(),
            std::numeric_limits<double>::quiet_NaN()};
}
} // namespace

BOOST_FIXTURE_TEST_CASE(visit_timeShift_with_invalid_offset_throws,
                        VisitorFixture<ReadLinearExpressionVisitor>)
{
    Node* operands[] = {create<LiteralNode>(13.), create<ParameterNode>("param_ts")};
    for (unsigned lastTimeStep: {0u, 2u})
    {
        ctx = Api::FillContext(0, lastTimeStep, 0, lastTimeStep, 0);
        for (Node* operand: operands)
        {
            for (double offset: invalidTimeShiftOffsets())
            {
                Node* shift = create<TimeShiftNode>(operand, create<LiteralNode>(offset));
                BOOST_CHECK_THROW(visitor().dispatch(shift), Antares::Error::InvalidArgumentError);
            }
            Node* fraction = create<DivisionNode>(create<LiteralNode>(-3.),
                                                  create<LiteralNode>(2.));
            Node* shift = create<TimeShiftNode>(operand, fraction);
            BOOST_CHECK_THROW(visitor().dispatch(shift), Antares::Error::InvalidArgumentError);
        }
    }
}

BOOST_FIXTURE_TEST_CASE(visit_timeShift_with_integer_offset_preserves_cyclic_wrapping,
                        VisitorFixture<ReadLinearExpressionVisitor>)
{
    ctx = Api::FillContext(0, 2, 0, 2, 0);
    for (double offset: {-4., -1., 2., 5.})
    {
        Node* shift = create<TimeShiftNode>(create<ParameterNode>("param_ts"),
                                            create<LiteralNode>(offset));
        const auto expression = visitor().dispatch(shift);
        BOOST_REQUIRE_EQUAL(expression.size(), 3);
        BOOST_CHECK_EQUAL(expression[0].constant(), 2.);
        BOOST_CHECK_EQUAL(expression[1].constant(), 0.);
        BOOST_CHECK_EQUAL(expression[2].constant(), 1.);
    }
}

BOOST_FIXTURE_TEST_CASE(drop_checker_with_invalid_time_shift_offset_throws,
                        VisitorFixture<ReadLinearExpressionVisitor>)
{
    ctx = Api::FillContext(0, 2, 0, 2, 0);
    EvalVisitor evalVisitor(optimContainer, ctx, components[0], &data, empty_scenario);
    for (double offset: invalidTimeShiftOffsets())
    {
        Node* shift = create<TimeShiftNode>(create<LiteralNode>(13.), create<LiteralNode>(offset));
        BOOST_CHECK_THROW(hasOutOfBoundsTimeShift(shift, 1, ctx, evalVisitor),
                          Antares::Error::InvalidArgumentError);
    }

    Node* fraction = create<DivisionNode>(create<LiteralNode>(-3.), create<LiteralNode>(2.));
    Node* shift = create<TimeShiftNode>(create<LiteralNode>(13.), fraction);
    BOOST_CHECK_THROW(hasOutOfBoundsTimeShift(shift, 1, ctx, evalVisitor),
                      Antares::Error::InvalidArgumentError);

    for (double offset: {static_cast<double>(std::numeric_limits<int>::min()),
                         static_cast<double>(std::numeric_limits<int>::max())})
    {
        Node* largeShift = create<TimeShiftNode>(create<LiteralNode>(13.),
                                                 create<LiteralNode>(offset));
        BOOST_CHECK(hasOutOfBoundsTimeShift(largeShift, 1, ctx, evalVisitor));
    }
}

BOOST_FIXTURE_TEST_CASE(visit_timeIndex_with_time_dependent_index_throws,
                        VisitorFixture<ReadLinearExpressionVisitor>)
{
    // param_ts[param_ts]: the index changes with time but is evaluated only once
    Node* index = create<TimeIndexNode>(create<ParameterNode>("param_ts"),
                                        create<ParameterNode>("param_ts"));
    ctx = Api::FillContext(0, 2, 0, 2, 0);

    BOOST_CHECK_THROW(visitor().dispatch(index), Antares::Error::InvalidArgumentError);
}

BOOST_FIXTURE_TEST_CASE(visit_timeIndex_with_non_integer_index_throws,
                        VisitorFixture<ReadLinearExpressionVisitor>)
{
    // param_ts[1.5] must not be silently truncated to param_ts[1]
    Node* index = create<TimeIndexNode>(create<ParameterNode>("param_ts"),
                                        create<LiteralNode>(1.5));
    ctx = Api::FillContext(0, 2, 0, 2, 0);

    BOOST_CHECK_THROW(visitor().dispatch(index), Antares::Error::InvalidArgumentError);
}

BOOST_FIXTURE_TEST_CASE(visit_timeSum_with_absolute_bounds_at_block_limits_is_accepted,
                        VisitorFixture<ReadLinearExpressionVisitor>)
{
    ctx = Api::FillContext(0, 2, 0, 2, 0);
    // param_ts = {0, 1, 2}: sum(0 .. 2, param_ts) covers the whole block
    Node* sum = create<TimeSumNode>(create<LiteralNode>(0.),
                                    create<LiteralNode>(2.),
                                    create<ParameterNode>("param_ts"));
    const auto linear_expression = visitor().dispatch(sum);
    BOOST_REQUIRE_EQUAL(linear_expression.size(), 3);
    for (std::size_t t = 0; t < 3; ++t)
    {
        BOOST_CHECK_EQUAL(linear_expression[t].constant(), 3.);
    }
}

BOOST_FIXTURE_TEST_CASE(visit_timeSum_of_constant_over_full_int_range_does_not_overflow,
                        VisitorFixture<ReadLinearExpressionVisitor>)
{
    // sum(t+INT_MIN .. t+INT_MAX, 13) on a one-step block covers 2^32 indices:
    // the count does not fit in an int.
    Node* from = create<TPlusNode>(
      create<LiteralNode>(static_cast<double>(std::numeric_limits<int>::min())));
    Node* to = create<TPlusNode>(
      create<LiteralNode>(static_cast<double>(std::numeric_limits<int>::max())));
    Node* sum = create<TimeSumNode>(from, to, create<LiteralNode>(13.));

    ctx = Api::FillContext(0, 0, 0, 0, 0);
    const auto linear_expression = visitor().dispatch(sum);

    BOOST_REQUIRE_EQUAL(linear_expression.size(), 1);
    BOOST_CHECK_EQUAL(linear_expression[0].constant(), 13. * 4294967296.);
}

BOOST_FIXTURE_TEST_CASE(visit_timeSum_of_series_over_very_long_window_wraps_without_iterating,
                        VisitorFixture<ReadLinearExpressionVisitor>)
{
    // sum(t-1e9 .. t+1e9, param_ts) : 2e9+1 = 3 * 666666667 steps, so each of the 3 indices is
    // covered 666666667 times. param_ts = {0, 1, 2}.
    Node* from = create<TPlusNode>(create<LiteralNode>(-1e9));
    Node* to = create<TPlusNode>(create<LiteralNode>(1e9));
    Node* sum = create<TimeSumNode>(from, to, create<ParameterNode>("param_ts"));

    ctx = Api::FillContext(0, 2, 0, 2, 0);
    const auto linear_expression = visitor().dispatch(sum);

    BOOST_REQUIRE_EQUAL(linear_expression.size(), 3);
    for (std::size_t t = 0; t < 3; ++t)
    {
        BOOST_CHECK_EQUAL(linear_expression[t].constant(), 3. * 666666667.);
    }
}

BOOST_FIXTURE_TEST_CASE(visit_timeSum_multi_cycle_of_cancelling_large_values_is_not_nan,
                        VisitorFixture<ReadLinearExpressionVisitor>)
{
    // sum(t .. t+5, (param_ts - 1) * 1e308) with param_ts = {0, 1, 2}: series {-1e308, 0, 1e308}.
    // The window covers 2 full cycles: scaling each term by 2 first would give -inf + inf = NaN.
    Node* series = create<MultiplicationNode>(
      create<SubtractionNode>(create<ParameterNode>("param_ts"), create<LiteralNode>(1.)),
      create<LiteralNode>(1e308));
    Node* from = create<TPlusNode>(create<LiteralNode>(0.));
    Node* to = create<TPlusNode>(create<LiteralNode>(5.));
    Node* sum = create<TimeSumNode>(from, to, series);

    ctx = Api::FillContext(0, 2, 0, 2, 0);
    const auto linear_expression = visitor().dispatch(sum);

    BOOST_REQUIRE_EQUAL(linear_expression.size(), 3);
    for (std::size_t t = 0; t < 3; ++t)
    {
        BOOST_CHECK_EQUAL(linear_expression[t].constant(), 0.);
    }
}

BOOST_FIXTURE_TEST_CASE(visit_timeIndex_on_constant_uses_block_length,
                        VisitorFixture<ReadLinearExpressionVisitor>)
{
    ctx = Api::FillContext(0, 2, 0, 2, 0);
    auto* constant = create<LiteralNode>(13.);
    auto* valid = create<TimeIndexNode>(constant, create<LiteralNode>(2.));
    const auto indexed = visitor().dispatch(valid);
    BOOST_REQUIRE_EQUAL(indexed.size(), 1);
    BOOST_CHECK_EQUAL(indexed[0].constant(), 13.);

    for (double index: {-1., 3.})
    {
        auto* invalid = create<TimeIndexNode>(constant, create<LiteralNode>(index));
        BOOST_CHECK_THROW(visitor().dispatch(invalid), Antares::Error::LoadingError);
    }

    auto* fractional = create<TimeIndexNode>(constant, create<LiteralNode>(1.5));
    BOOST_CHECK_THROW(visitor().dispatch(fractional), Antares::Error::InvalidArgumentError);
}

BOOST_FIXTURE_TEST_CASE(visit_timeIndex_on_single_step_series_checks_range,
                        VisitorFixture<ReadLinearExpressionVisitor>)
{
    auto* series = create<ParameterNode>("param_ts");
    auto* valid = create<TimeIndexNode>(series, create<LiteralNode>(0.));
    const auto indexed = visitor().dispatch(valid);
    BOOST_REQUIRE_EQUAL(indexed.size(), 1);
    BOOST_CHECK_EQUAL(indexed[0].constant(), 0.);

    auto* invalid = create<TimeIndexNode>(series, create<LiteralNode>(1.));
    BOOST_CHECK_THROW(visitor().dispatch(invalid), Antares::Error::LoadingError);
}

BOOST_FIXTURE_TEST_CASE(all_time_sum_of_constant_expression_scales_with_horizon,
                        VisitorFixture<ReadLinearExpressionVisitor>)
{
    ctx = Api::FillContext{0, 2, 0, 2, 0};
    auto* sum = create<AllTimeSumNode>(create<LiteralNode>(2.));

    const auto expression = visitor().dispatch(sum);

    BOOST_REQUIRE_EQUAL(expression.size(), 1);
    BOOST_CHECK_EQUAL(expression[0].constant(), 6.);
}

BOOST_AUTO_TEST_SUITE_END()

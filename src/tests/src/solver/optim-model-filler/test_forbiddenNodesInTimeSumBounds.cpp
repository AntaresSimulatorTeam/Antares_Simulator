// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#define WIN32_LEAN_AND_MEAN

#include <unit_test_utils.h>

#include <boost/test/data/test_case.hpp>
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

namespace bdata = boost::unit_test::data;

// Each tag maps to a forbidden node built inside the fixture
enum class ForbiddenTag
{
    Variable,
    IndexedVariable,
    Dual,
    ReducedCost,
    PortField,
    PortFieldSum,
    Comparison
};

static std::ostream& operator<<(std::ostream& os, ForbiddenTag t)
{
    static const char* names[] = {"Variable",
                                  "IndexedVariable",
                                  "Dual",
                                  "ReducedCost",
                                  "PortField",
                                  "PortFieldSum",
                                  "Comparison"};
    return os << names[static_cast<int>(t)];
}

static constexpr ForbiddenTag allTags[] = {ForbiddenTag::Variable,
                                           ForbiddenTag::IndexedVariable,
                                           ForbiddenTag::Dual,
                                           ForbiddenTag::ReducedCost,
                                           ForbiddenTag::PortField,
                                           ForbiddenTag::PortFieldSum,
                                           ForbiddenTag::Comparison};

struct F: VisitorFixture<ReadLinearExpressionVisitor>
{
    Node* forbidden(ForbiddenTag t)
    {
        switch (t)
        {
        case ForbiddenTag::Variable:
            return create<VariableNode>("var1", 0, VariabilityType::CONSTANT_IN_TIME_AND_SCENARIO);
        case ForbiddenTag::IndexedVariable:
            return create<TimeIndexNode>(
              create<VariableNode>("var1", 0, VariabilityType::VARYING_IN_TIME_ONLY),
              create<LiteralNode>(0.));
        case ForbiddenTag::Dual:
            return create<FunctionNode>(FunctionNodeType::dual,
                                        create<ParameterNode>("param_3"),
                                        create<LiteralNode>(0));
        case ForbiddenTag::ReducedCost:
            return create<FunctionNode>(FunctionNodeType::reduced_cost,
                                        create<VariableNode>("var1", 0));
        case ForbiddenTag::PortField:
            return create<PortFieldNode>("port", "field");
        case ForbiddenTag::PortFieldSum:
            return create<PortFieldSumNode>("port", "field");
        case ForbiddenTag::Comparison:
            return create<EqualNode>(create<LiteralNode>(1.), create<LiteralNode>(2.));
        }
        return nullptr;
    }
};

BOOST_AUTO_TEST_SUITE(forbidden_nodes_in_time_arguments)

BOOST_DATA_TEST_CASE_F(F, in_time_sum_bound, bdata::make(allTags), tag)
{
    ctx = Api::FillContext(0, 2, 0, 2, 0);
    Node* sum = create<TimeSumNode>(forbidden(tag),
                                    create<LiteralNode>(2.),
                                    create<LiteralNode>(1.));
    BOOST_CHECK_EXCEPTION(visitor().dispatch(sum),
                          Antares::Error::LoadingError,
                          containsMessage("is not allowed"));
}

BOOST_DATA_TEST_CASE_F(F, in_time_shift_offset, bdata::make(allTags), tag)
{
    ctx = Api::FillContext(0, 2, 0, 2, 0);
    Node* n = create<TimeShiftNode>(create<VariableNode>("var1", 0), forbidden(tag));
    BOOST_CHECK_EXCEPTION(visitor().dispatch(n),
                          Antares::Error::LoadingError,
                          containsMessage("is not allowed"));
}

BOOST_DATA_TEST_CASE_F(F, in_time_index_arg, bdata::make(allTags), tag)
{
    ctx = Api::FillContext(0, 2, 0, 2, 0);
    Node* n = create<TimeIndexNode>(create<VariableNode>("var1", 0), forbidden(tag));
    BOOST_CHECK_EXCEPTION(visitor().dispatch(n),
                          Antares::Error::LoadingError,
                          containsMessage("is not allowed"));
}

// Valid expressions must still work
BOOST_FIXTURE_TEST_CASE(literal_bounds_in_time_sum, F)
{
    ctx = Api::FillContext(0, 2, 0, 2, 0);
    Node* sum = create<TimeSumNode>(create<LiteralNode>(0.),
                                    create<LiteralNode>(2.),
                                    create<LiteralNode>(1.));
    BOOST_CHECK_NO_THROW(visitor().dispatch(sum));
}

BOOST_FIXTURE_TEST_CASE(literal_in_time_shift, F)
{
    ctx = Api::FillContext(0, 2, 0, 2, 0);
    BOOST_CHECK_NO_THROW(visitor().dispatch(
      create<TimeShiftNode>(create<VariableNode>("var1", 0), create<LiteralNode>(1.))));
}

BOOST_FIXTURE_TEST_CASE(literal_in_time_index, F)
{
    ctx = Api::FillContext(0, 2, 0, 2, 0);
    BOOST_CHECK_NO_THROW(visitor().dispatch(
      create<TimeIndexNode>(create<VariableNode>("var1", 0), create<LiteralNode>(0.))));
}

BOOST_AUTO_TEST_SUITE_END()

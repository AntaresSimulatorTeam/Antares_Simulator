// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#include <stdexcept>
#include <string>
#include <vector>

#include <boost/test/unit_test.hpp>

#include <antares/optimization-options/extract_QP_params.h>

#include "unit_test_utils.h"

using namespace Antares::Optimization;
using namespace operations_research::math_opt;

BOOST_AUTO_TEST_SUITE(ExtractingQPParamsTests)

BOOST_AUTO_TEST_CASE(empty_input_returns_mathopt_defaults)
{
    const SolveParameters emptySolveParams;

    BOOST_CHECK_EQUAL(extractQPparams("").Proto().SerializeAsString(),
                      emptySolveParams.Proto().SerializeAsString());

    BOOST_CHECK_EQUAL(extractQPparams(" \t\n ").Proto().SerializeAsString(),
                      emptySolveParams.Proto().SerializeAsString());
    BOOST_CHECK_EQUAL(extractQPparams(" \t\n\r\f\v").Proto().SerializeAsString(),
                      emptySolveParams.Proto().SerializeAsString());
}

BOOST_AUTO_TEST_CASE(trims_surrounding_whitespace_but_preserves_quoted_values)
{
    const auto actual = extractQPparams(" \t\n\r\f\v"
                                        "gurobi { parameters { name: \"example\" "
                                        "value: \" value \" } }"
                                        " \t\n\r\f\v");
    const auto actual_proto = actual.Proto();
    BOOST_REQUIRE_EQUAL(actual_proto.gurobi().parameters_size(), 1);
    BOOST_CHECK_EQUAL(actual_proto.gurobi().parameters(0).value(), " value ");

    BOOST_CHECK_EQUAL(
      extractQPparams(" \t\n\r\f\vthreads: 2 \t\n\r\f\v").Proto().SerializeAsString(),
      extractQPparams("threads: 2").Proto().SerializeAsString());
}

BOOST_AUTO_TEST_CASE(parses_generic_and_solver_specific_parameters)
{
    const auto actual = extractQPparams("threads: 2 presolve: EMPHASIS_HIGH "
                                        "relative_gap_tolerance: 1e-4 "
                                        "time_limit { seconds: 5 } "
                                        "pdlp { verbosity_level: 1 }");
    BOOST_REQUIRE(actual.threads);
    BOOST_CHECK_EQUAL(*actual.threads, 2);
    BOOST_CHECK(actual.presolve == Emphasis::kHigh);
    BOOST_REQUIRE(actual.relative_gap_tolerance);
    BOOST_CHECK_EQUAL(*actual.relative_gap_tolerance, 1e-4);
    BOOST_CHECK_EQUAL(actual.Proto().time_limit().seconds(), 5);
    BOOST_CHECK_EQUAL(actual.pdlp.verbosity_level(), 1);
}

BOOST_AUTO_TEST_CASE(threads_arg_is_taken_into_account)
{
    const std::string input = "threads: 2";
    const std::string expected_unparsed_args = "threads: 2 gscip { } gurobi { } glop { } cp_sat { "
                                               "} "
                                               "pdlp { } glpk { } highs { } xpress { }";

    BOOST_CHECK_EQUAL(AbslUnparseFlag(extractQPparams(input)), expected_unparsed_args);
}

BOOST_AUTO_TEST_CASE(presolve_arg_is_taken_into_account)
{
    const std::string input = "presolve: EMPHASIS_HIGH";
    const std::string expected_unparsed_args = "presolve: EMPHASIS_HIGH gscip { } gurobi { } glop "
                                               "{ } cp_sat { } "
                                               "pdlp { } glpk { } highs { } xpress { }";
    BOOST_CHECK_EQUAL(AbslUnparseFlag(extractQPparams(input)), expected_unparsed_args);
}

BOOST_AUTO_TEST_CASE(iteration_limit_arg_is_taken_into_account)
{
    const std::string input = "iteration_limit: 10";
    const std::string expected_unparsed_args = "iteration_limit: 10 gscip { } gurobi { } glop { } "
                                               "cp_sat { } "
                                               "pdlp { } glpk { } highs { } xpress { }";
    BOOST_CHECK_EQUAL(AbslUnparseFlag(extractQPparams(input)), expected_unparsed_args);
}

BOOST_AUTO_TEST_CASE(rejects_invalid_text_proto)
{
    BOOST_CHECK_EXCEPTION(extractQPparams("threads: invalid"),
                          std::invalid_argument,
                          containsMessage("Invalid quadratic solver parameters"));
    BOOST_CHECK_THROW(extractQPparams("unknown_parameter: 1"), std::invalid_argument);
    BOOST_CHECK_THROW(extractQPparams("threads 2"), std::invalid_argument);
    BOOST_CHECK_THROW(extractQPparams("threads: 2 threads: 3"), std::invalid_argument);
    BOOST_CHECK_THROW(extractQPparams("presolve: kHigh"), std::invalid_argument);
}

BOOST_AUTO_TEST_CASE(rejects_invalid_mathopt_values)
{
    std::vector<std::string> various_params = {"threads: 0",
                                               "iteration_limit: -1",
                                               "node_limit: -1",
                                               "solution_limit: 0",
                                               "solution_pool_size: 0",
                                               "cutoff_limit: inf",
                                               "objective_limit: nan",
                                               "best_bound_limit: nan",
                                               "absolute_gap_tolerance: -1",
                                               "relative_gap_tolerance: -1",
                                               "time_limit { seconds: -1 }"};

    for (const std::string& input: various_params)
    {
        BOOST_TEST_CONTEXT(input)
        {
            BOOST_CHECK_THROW(extractQPparams(input), std::invalid_argument);
        }
    }
}

BOOST_AUTO_TEST_CASE(reports_negative_iteration_limit)
{
    BOOST_CHECK_EXCEPTION(extractQPparams("iteration_limit: -1"),
                          std::invalid_argument,
                          containsMessage("iteration_limit"));
}

BOOST_AUTO_TEST_SUITE_END()

// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#include <cmath>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <boost/test/unit_test.hpp>

#include <antares/optimization-options/extract_QP_params.h>

#include "unit_test_utils.h"

using namespace Antares::Optimization;

BOOST_AUTO_TEST_SUITE(ExtractingQPParamsTests)

BOOST_AUTO_TEST_CASE(empty_input_parameters_list_leaves_all_output_parameters_unset)
{
    BOOST_CHECK(extractQPparams("").empty());
    BOOST_CHECK(extractQPparams(" \t\n ").empty());
    BOOST_CHECK(extractQPparams("\r\v\f").empty());
}

BOOST_AUTO_TEST_CASE(extracts_every_supported_parameter)
{
    // Arrange
    std::string params = "iteration_limit 100 node_limit 20 cutoff_limit -2.5 objective_limit 3.5 "
                         "best_bound_limit -4.5 solution_limit 6 threads 7 random_seed -8 "
                         "absolute_gap_tolerance 9e-4 relative_gap_tolerance 1e-5 "
                         "solution_pool_size 11 "
                         "presolve off cuts low heuristics medium scaling very_high";
    // Act
    const auto actual = extractQPparams(params);

    // Assert
    SolverParams expected_output;
    expected_output.iteration_limit = 100;
    expected_output.node_limit = 20;
    expected_output.cutoff_limit = -2.5;
    expected_output.objective_limit = 3.5;
    expected_output.best_bound_limit = -4.5;
    expected_output.solution_limit = 6;
    expected_output.threads = 7;
    expected_output.random_seed = -8;
    expected_output.absolute_gap_tolerance = 9e-4;
    expected_output.relative_gap_tolerance = 1e-5;
    expected_output.solution_pool_size = 11;
    expected_output.presolve = SolverParamEmphasis::OFF;
    expected_output.cuts = SolverParamEmphasis::LOW;
    expected_output.heuristics = SolverParamEmphasis::MEDIUM;
    expected_output.scaling = SolverParamEmphasis::VERY_HIGH;

    BOOST_CHECK(actual == expected_output);
}

BOOST_AUTO_TEST_CASE(input_params_string_accepts_whitespace_and_reordering)
{
    std::string params = " \t presolve high \nthreads 2  objective_limit 1.25e+2 ";
    std::string params_reordered = "objective_limit 125 threads 2 presolve high";
    BOOST_CHECK(extractQPparams(params) == extractQPparams(params_reordered));
    BOOST_CHECK(extractQPparams("\r\vthreads\f2\n") == extractQPparams("threads 2"));
}

BOOST_AUTO_TEST_CASE(rejects_leading_plus_signs_in_numeric_values)
{
    for (const std::string input: {"iteration_limit +2",
                                   "random_seed +2",
                                   "threads +2",
                                   "objective_limit +1.25e2",
                                   "cutoff_limit +inf"})
    {
        BOOST_TEST_CONTEXT(input)
        {
            BOOST_CHECK_EXCEPTION(extractQPparams(input),
                                  std::invalid_argument,
                                  containsMessage("Invalid quadratic solver parameter"));
        }
    }
}

BOOST_AUTO_TEST_CASE(extracts_each_emphasis_value_for_each_emphasis_parameter)
{
    BOOST_TEST_CONTEXT("presolve off")
    {
        SolverParams expected;
        expected.presolve = SolverParamEmphasis::OFF;
        BOOST_CHECK(extractQPparams("presolve off") == expected);
    }

    BOOST_TEST_CONTEXT("cuts low")
    {
        SolverParams expected;
        expected.cuts = SolverParamEmphasis::LOW;
        BOOST_CHECK(extractQPparams("cuts low") == expected);
    }

    BOOST_TEST_CONTEXT("heuristics medium")
    {
        SolverParams expected;
        expected.heuristics = SolverParamEmphasis::MEDIUM;
        BOOST_CHECK(extractQPparams("heuristics medium") == expected);
    }

    BOOST_TEST_CONTEXT("scaling high")
    {
        SolverParams expected;
        expected.scaling = SolverParamEmphasis::HIGH;
        BOOST_CHECK(extractQPparams("scaling high") == expected);
    }
    BOOST_TEST_CONTEXT("scaling very_high")
    {
        SolverParams expected;
        expected.scaling = SolverParamEmphasis::VERY_HIGH;
        BOOST_CHECK(extractQPparams("scaling very_high") == expected);
    }
}

BOOST_AUTO_TEST_CASE(zero_values_are_present_not_unset)
{
    std::string params
      = "iteration_limit 0 node_limit 0 random_seed 0 cutoff_limit 0 objective_limit 0 "
        "best_bound_limit 0 absolute_gap_tolerance 0 relative_gap_tolerance 0 presolve off";

    const auto actual = extractQPparams(params);

    SolverParams expected;
    expected.iteration_limit = 0;
    expected.node_limit = 0;
    expected.random_seed = 0;
    expected.cutoff_limit = 0;
    expected.objective_limit = 0;
    expected.best_bound_limit = 0;
    expected.absolute_gap_tolerance = 0;
    expected.relative_gap_tolerance = 0;
    expected.presolve = SolverParamEmphasis::OFF;

    BOOST_CHECK(actual == expected);
    BOOST_CHECK(!actual.empty());
}

BOOST_AUTO_TEST_CASE(accepts_integer_boundaries)
{
    std::string params = "iteration_limit 9223372036854775807 node_limit 9223372036854775807 "
                         "threads 2147483647 solution_limit 2147483647 solution_pool_size "
                         "2147483647 "
                         "random_seed -2147483648";

    const auto actual = extractQPparams(params);

    BOOST_CHECK(actual.iteration_limit == std::numeric_limits<int64_t>::max());
    BOOST_CHECK(actual.node_limit == std::numeric_limits<int64_t>::max());
    BOOST_CHECK(actual.threads == std::numeric_limits<int32_t>::max());
    BOOST_CHECK(actual.solution_limit == std::numeric_limits<int32_t>::max());
    BOOST_CHECK(actual.solution_pool_size == std::numeric_limits<int32_t>::max());
    BOOST_CHECK(actual.random_seed == std::numeric_limits<int32_t>::min());
    BOOST_CHECK(extractQPparams("random_seed 2147483647").random_seed
                == std::numeric_limits<int32_t>::max());
}

BOOST_AUTO_TEST_CASE(accepts_mathopt_supported_infinite_limits_and_tolerances)
{
    const double infinity = std::numeric_limits<double>::infinity();
    const auto actual = extractQPparams("objective_limit inf best_bound_limit -inf "
                                        "absolute_gap_tolerance inf relative_gap_tolerance inf");
    BOOST_CHECK(actual.objective_limit == infinity);
    BOOST_CHECK(actual.best_bound_limit == -infinity);
    BOOST_CHECK(actual.absolute_gap_tolerance == infinity);
    BOOST_CHECK(actual.relative_gap_tolerance == infinity);
}

BOOST_AUTO_TEST_CASE(accepts_unrestricted_values_and_negative_zero)
{
    const auto actual = extractQPparams("random_seed -42 objective_limit -3 best_bound_limit -4 "
                                        "iteration_limit -0 absolute_gap_tolerance -0 "
                                        "presolve high");

    BOOST_CHECK(actual.random_seed == -42);
    BOOST_CHECK(actual.objective_limit == -3);
    BOOST_CHECK(actual.best_bound_limit == -4);
    BOOST_CHECK(actual.iteration_limit == 0);
    BOOST_CHECK(actual.absolute_gap_tolerance == 0);
    BOOST_CHECK(actual.presolve == SolverParamEmphasis::HIGH);
}

BOOST_AUTO_TEST_CASE(rejects_parameter_without_value)
{
    BOOST_CHECK_EXCEPTION(extractQPparams("threads"),
                          std::invalid_argument,
                          containsMessage("the number of tokens should be even. "
                                          "Found an odd number of tokens."));
}

BOOST_AUTO_TEST_CASE(rejects_last_parameter_without_value)
{
    BOOST_CHECK_EXCEPTION(extractQPparams("threads 2 presolve"),
                          std::invalid_argument,
                          containsMessage("the number of tokens should be even. "
                                          "Found an odd number of tokens."));
}

BOOST_AUTO_TEST_CASE(rejects_extra_value_without_parameter_name)
{
    BOOST_CHECK_EXCEPTION(extractQPparams("threads 2 3"),
                          std::invalid_argument,
                          containsMessage("the number of tokens should be even. "
                                          "Found an odd number of tokens."));
}

BOOST_AUTO_TEST_CASE(rejects_unknown_parameter_without_value)
{
    BOOST_CHECK_EXCEPTION(extractQPparams(" \tunknown 1 presolve \n"),
                          std::invalid_argument,
                          containsMessage("the number of tokens should be even. "
                                          "Found an odd number of tokens."));
}

BOOST_AUTO_TEST_CASE(rejects_duplicate_names)
{
    BOOST_CHECK_EXCEPTION(extractQPparams("presolve low threads 2 presolve high"),
                          std::invalid_argument,
                          containsMessage("Duplicate quadratic solver parameter 'presolve'"));
}

BOOST_AUTO_TEST_CASE(rejects_unknown_parameter_name)
{
    BOOST_CHECK_EXCEPTION(extractQPparams("unknown_param 1"),
                          std::invalid_argument,
                          containsMessage("Unknown quadratic solver parameter 'unknown_param'"));
}

BOOST_AUTO_TEST_CASE(rejects_invalid_integer_syntax_overflow_and_numeric_ranges)
{
    const std::vector<std::string> inputs = {
      "iteration_limit abc",
      "iteration_limit 1.5",
      "iteration_limit 1e2",
      "iteration_limit 2x",
      "iteration_limit ++1",
      "iteration_limit +-1",
      "iteration_limit +",
      "iteration_limit nan",
      "iteration_limit 9223372036854775808",
      "iteration_limit -9223372036854775809",
      "threads 2147483648",
      "threads -2147483649",
      "iteration_limit -1",
      "threads 0",
      "absolute_gap_tolerance -0.01",
      "relative_gap_tolerance -inf",
      "cutoff_limit inf"};

    for (const std::string& input: inputs)
    {
        BOOST_TEST_CONTEXT(input)
        {
            BOOST_CHECK_THROW(extractQPparams(input), std::invalid_argument);
        }
    }
}

BOOST_AUTO_TEST_CASE(reports_specific_numeric_validation_failures)
{
    for (const auto& [input, reason]:
         {std::pair{"iteration_limit -1", "must be nonnegative"},
          std::pair{"threads 0", "must be positive"},
          std::pair{"cutoff_limit inf", "must be finite"},
          std::pair{"absolute_gap_tolerance -1", "must be nonnegative"}})
    {
        BOOST_TEST_CONTEXT(input)
        {
            BOOST_CHECK_EXCEPTION(extractQPparams(input),
                                  std::invalid_argument,
                                  containsMessage(reason));
        }
    }

    for (const std::string name: {"cutoff_limit",
                                  "objective_limit",
                                  "best_bound_limit",
                                  "absolute_gap_tolerance",
                                  "relative_gap_tolerance"})
    {
        for (const std::string value: {"nan", "-nan"})
        {
            BOOST_TEST_CONTEXT(name << " " << value)
            {
                BOOST_CHECK_EXCEPTION(extractQPparams(name + " " + value),
                                      std::invalid_argument,
                                      containsMessage("must not be NaN"));
            }
        }
    }
}

BOOST_AUTO_TEST_CASE(rejects_invalid_double_syntax_overflow_and_nan)
{
    for (const std::string name: {"cutoff_limit",
                                  "objective_limit",
                                  "best_bound_limit",
                                  "absolute_gap_tolerance",
                                  "relative_gap_tolerance"})
    {
        for (const std::string value:
             {"abc", "1.2x", "1,5", "++1", "+-1", "+", "1e999", "-1e999", "nan", "-nan"})
        {
            BOOST_TEST_CONTEXT(name << " " << value)
            {
                BOOST_CHECK_EXCEPTION(extractQPparams(name + " " + value),
                                      std::invalid_argument,
                                      containsMessage(name));
            }
        }
    }
}

BOOST_AUTO_TEST_CASE(rejects_invalid_emphasis_values)
{
    for (const std::string name: {"presolve", "cuts", "heuristics", "scaling"})
    {
        for (const std::string value: {"unknown", "HIGH", "kHigh", "1", "true", "very-high"})
        {
            BOOST_TEST_CONTEXT(name << " " << value)
            {
                BOOST_CHECK_EXCEPTION(extractQPparams(name + " " + value),
                                      std::invalid_argument,
                                      containsMessage(name));
            }
        }
    }
}

BOOST_AUTO_TEST_SUITE_END()

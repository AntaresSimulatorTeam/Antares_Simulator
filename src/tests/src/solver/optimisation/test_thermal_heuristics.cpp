// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#define WIN32_LEAN_AND_MEAN

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>
#include <stdexcept>
#include <vector>

#include <boost/test/unit_test.hpp>

#include "antares/solver/optim-model-filler/VariableBoundOverrides.h"
#include "antares/solver/optimisation/thermalHeuristicsCore.h"

using namespace Antares::LinearProblem;

BOOST_AUTO_TEST_SUITE(thermal_heuristics_core)

BOOST_AUTO_TEST_CASE(fast_guide_is_ceil_of_production_over_unit_size)
{
    const std::vector<double> production = {0., 150., 200., 0.005, 99.};
    std::vector<int> guide(production.size(), -1);
    OPT_CalculerLaCourbeGuideDuNombreDeGroupes(
      static_cast<int>(production.size()),
      [&production](int t) { return production[t]; },
      100.,
      guide);
    const std::vector<int> expected = {0, 2, 2, 0, 1};
    BOOST_CHECK_EQUAL_COLLECTIONS(guide.begin(), guide.end(), expected.begin(), expected.end());
}

BOOST_AUTO_TEST_CASE(fast_guide_without_unit_size_is_ceil_of_production)
{
    const std::vector<double> production = {0., 2.3};
    std::vector<int> guide(production.size(), -1);
    OPT_CalculerLaCourbeGuideDuNombreDeGroupes(
      static_cast<int>(production.size()),
      [&production](int t) { return production[t]; },
      0.,
      guide);
    BOOST_CHECK_EQUAL(guide[0], 0);
    BOOST_CHECK_EQUAL(guide[1], 3);
}

BOOST_AUTO_TEST_CASE(fast_guide_checks_the_rounded_value_before_casting)
{
    constexpr auto max = std::numeric_limits<int>::max();
    std::vector<int> guide(1);
    OPT_CalculerLaCourbeGuideDuNombreDeGroupes(1, [](int) { return double(max); }, 1., guide);
    BOOST_CHECK_EQUAL(guide.front(), max);
    const auto above = std::nextafter(double(max), std::numeric_limits<double>::infinity());
    BOOST_CHECK_THROW(OPT_CalculerLaCourbeGuideDuNombreDeGroupes(
                        1,
                        [above](int) { return above; },
                        1.,
                        guide),
                      std::invalid_argument);
}

BOOST_AUTO_TEST_CASE(legacy_fast_keeps_its_short_block)
{
    std::vector<int> guide(168), units(168);
    guide[155] = 1;
    BOOST_REQUIRE(OPT_CalculerLeNombreDeGroupesParBlocsDeMUTetMDT(168, 10, guide, units));
    for (int hour = 0; hour < 168; ++hour)
    {
        BOOST_CHECK_EQUAL(units[hour], (hour >= 150 && hour < 158 ? 1 : 0));
    }
}

BOOST_AUTO_TEST_CASE(fast_number_of_units_is_constant_by_blocks)
{
    std::vector<int> guide = {0, 2, 0, 0, 0, 0};
    std::vector<int> numberOfUnits(guide.size());
    BOOST_REQUIRE(OPT_CalculerLeNombreDeGroupesParBlocsDeMUTetMDT(6, 2, guide, numberOfUnits));
    const std::vector<int> expected = {2, 2, 0, 0, 0, 0};
    BOOST_CHECK_EQUAL_COLLECTIONS(numberOfUnits.begin(),
                                  numberOfUnits.end(),
                                  expected.begin(),
                                  expected.end());
}

BOOST_AUTO_TEST_CASE(full_block_fast_schedule_keeps_a_cyclic_run_at_least_as_long_as_the_duration)
{
    const std::vector<int> guide{1, 0, 0, 0, 0, 0, 0, 1};
    const auto schedule = Antares::Optimization::computeFullBlockSchedule(guide, 3);
    BOOST_CHECK_EQUAL(schedule.front(), 1);
    BOOST_CHECK_EQUAL(schedule.back(), 1);
    BOOST_CHECK_EQUAL(std::ranges::count(schedule, 1), 3);
}

BOOST_AUTO_TEST_CASE(legacy_fast_rejects_aliased_buffers)
{
    std::vector<int> units{0, 2, 0, 0, 0, 0};
    BOOST_CHECK_THROW(static_cast<void>(
                        OPT_CalculerLeNombreDeGroupesParBlocsDeMUTetMDT(6, 2, units, units)),
                      std::invalid_argument);
}

BOOST_AUTO_TEST_CASE(fast_rejects_invalid_arguments)
{
    std::vector<int> guide(6, 1);
    std::vector<int> numberOfUnits(6);
    // Zero and negative durations: the block computation would never advance
    BOOST_CHECK_THROW(
      static_cast<void>(
        OPT_CalculerLeNombreDeGroupesParBlocsDeMUTetMDT(6, 0, guide, numberOfUnits)),
      std::invalid_argument);
    BOOST_CHECK_THROW(
      static_cast<void>(
        OPT_CalculerLeNombreDeGroupesParBlocsDeMUTetMDT(6, -1, guide, numberOfUnits)),
      std::invalid_argument);
    // Duration longer than the horizon
    BOOST_CHECK_THROW(
      static_cast<void>(
        OPT_CalculerLeNombreDeGroupesParBlocsDeMUTetMDT(6, 7, guide, numberOfUnits)),
      std::invalid_argument);
    // Vectors shorter than the horizon
    std::vector<int> shortNumberOfUnits(5);
    BOOST_CHECK_THROW(
      static_cast<void>(
        OPT_CalculerLeNombreDeGroupesParBlocsDeMUTetMDT(6, 2, guide, shortNumberOfUnits)),
      std::invalid_argument);
    std::vector<int> shortGuide(5);
    BOOST_CHECK_THROW(OPT_CalculerLaCourbeGuideDuNombreDeGroupes(
                        6,
                        [](int) { return 100.; },
                        100.,
                        shortGuide),
                      std::invalid_argument);
}

BOOST_AUTO_TEST_CASE(accurate_enforces_minimum_up_duration)
{
    std::vector<int> minNumberOfUnits = {0, 1, 0, 0, 0, 0};
    const std::vector<int> maxNumberOfUnits(6, 2);
    OPT_ResoudreLePbLineaireDuNombreMinDeGroupesEnMarche(minNumberOfUnits,
                                                         maxNumberOfUnits,
                                                         3,
                                                         1,
                                                         6);
    // Several optima exist (the period is cyclic): the unit started for hour 1 must stay on for
    // 3 consecutive hours, and not longer
    BOOST_CHECK_EQUAL(minNumberOfUnits[1], 1);
    BOOST_CHECK_EQUAL(std::accumulate(minNumberOfUnits.begin(), minNumberOfUnits.end(), 0), 3);
    const auto nbTimeSteps = static_cast<int>(minNumberOfUnits.size());
    int starts = 0;
    for (int t = 0; t < nbTimeSteps; ++t)
    {
        BOOST_CHECK(minNumberOfUnits[t] == 0 || minNumberOfUnits[t] == 1);
        if (minNumberOfUnits[t] == 1 && minNumberOfUnits[(t + nbTimeSteps - 1) % nbTimeSteps] == 0)
        {
            ++starts;
        }
    }
    BOOST_CHECK_EQUAL(starts, 1); // the 3 hours are consecutive
}

BOOST_AUTO_TEST_CASE(accurate_enforces_minimum_down_duration_across_the_week_boundary)
{
    std::vector<int> minimum = {0, 1, 0, 0, 0, 1};
    const std::vector<int> maximum(6, 1);
    BOOST_REQUIRE(OPT_ResoudreLePbLineaireDuNombreMinDeGroupesEnMarche(minimum, maximum, 1, 2, 6));
    BOOST_CHECK_EQUAL(minimum.front(), 1);
}

BOOST_AUTO_TEST_CASE(accurate_leaves_the_input_unchanged_when_no_schedule_exists)
{
    std::vector<int> minimum = {2, 0, 0, 0};
    const auto original = minimum;
    const std::vector<int> maximum(4, 1);
    BOOST_CHECK(!OPT_ResoudreLePbLineaireDuNombreMinDeGroupesEnMarche(minimum, maximum, 3, 1, 4));
    BOOST_CHECK_EQUAL_COLLECTIONS(minimum.begin(), minimum.end(), original.begin(), original.end());
}

BOOST_AUTO_TEST_CASE(accurate_rejects_invalid_arguments)
{
    std::vector<int> minNumberOfUnits(6, 0);
    const std::vector<int> maxNumberOfUnits(6, 2);
    // No time step
    BOOST_CHECK_THROW(OPT_ResoudreLePbLineaireDuNombreMinDeGroupesEnMarche(minNumberOfUnits,
                                                                           maxNumberOfUnits,
                                                                           1,
                                                                           1,
                                                                           0),
                      std::invalid_argument);
    // Zero duration
    BOOST_CHECK_THROW(OPT_ResoudreLePbLineaireDuNombreMinDeGroupesEnMarche(minNumberOfUnits,
                                                                           maxNumberOfUnits,
                                                                           0,
                                                                           1,
                                                                           6),
                      std::invalid_argument);
    // Minimum down duration longer than the horizon
    BOOST_CHECK_THROW(OPT_ResoudreLePbLineaireDuNombreMinDeGroupesEnMarche(minNumberOfUnits,
                                                                           maxNumberOfUnits,
                                                                           1,
                                                                           7,
                                                                           6),
                      std::invalid_argument);
    // Auxiliary problem whose size does not fit in an int
    std::vector<int> largeMinNumberOfUnits(30000, 0);
    const std::vector<int> largeMaxNumberOfUnits(30000, 1);
    BOOST_CHECK_THROW(OPT_ResoudreLePbLineaireDuNombreMinDeGroupesEnMarche(largeMinNumberOfUnits,
                                                                           largeMaxNumberOfUnits,
                                                                           30000,
                                                                           30000,
                                                                           30000),
                      std::invalid_argument);
    // Vector shorter than the horizon
    const std::vector<int> shortMaxNumberOfUnits(5, 2);
    BOOST_CHECK_THROW(OPT_ResoudreLePbLineaireDuNombreMinDeGroupesEnMarche(minNumberOfUnits,
                                                                           shortMaxNumberOfUnits,
                                                                           1,
                                                                           1,
                                                                           6),
                      std::invalid_argument);
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE(variable_bound_overrides)

BOOST_AUTO_TEST_CASE(overrides_tighten_bounds_of_the_right_time_steps)
{
    VariableBoundOverrides overrides;
    overrides.reset(168); // week starting at global time step 168
    overrides.setLowerBounds("thermal", "generation", {10., 20., 30., 40.});
    overrides.setUpperBounds("thermal", "nb_units_on", {1., 2., 3., 4.});
    BOOST_CHECK(overrides.contains("thermal", "generation"));
    BOOST_CHECK(!overrides.contains("thermal", "nb_starting"));

    // Problem covering global time steps 169 and 170 (e.g. a daily optimisation)
    const Api::FillContext ctx{0, 1, 169, 170, 0};

    std::vector<double> lb = {25., 0.};
    std::vector<double> ub = {100., 35.};
    overrides.apply("thermal", "generation", ctx, lb, ub);
    BOOST_CHECK_EQUAL(lb[0], 25.);
    BOOST_CHECK_EQUAL(lb[1], 30.);
    BOOST_CHECK_EQUAL(ub[0], 100.);
    BOOST_CHECK_EQUAL(ub[1], 35.);

    std::vector<double> lbUnits = {0., 0.};
    std::vector<double> ubUnits = {3., 4.};
    overrides.apply("thermal", "nb_units_on", ctx, lbUnits, ubUnits);
    BOOST_CHECK_EQUAL(ubUnits[0], 2.);
    BOOST_CHECK_EQUAL(ubUnits[1], 3.);
    BOOST_CHECK_EQUAL(lbUnits[1], 0.);

    overrides.reset(0);
    BOOST_CHECK(overrides.empty());
}

BOOST_AUTO_TEST_CASE(overrides_reject_empty_intersections)
{
    VariableBoundOverrides overrides;
    const Api::FillContext ctx{0, 0, 170, 170, 0};
    overrides.reset(170);
    std::vector<double> lb{10.}, ub{20.};
    overrides.setLowerBounds("thermal", "generation", {30.});
    BOOST_CHECK_EXCEPTION(
      overrides.apply("thermal", "generation", ctx, lb, ub),
      std::invalid_argument,
      [](const auto& error)
      {
          return std::string_view(error.what()).find("thermal.generation' at time step 170")
                 != std::string_view::npos;
      });
    overrides.setLowerBounds("thermal", "generation", {std::numeric_limits<double>::quiet_NaN()});
    BOOST_CHECK_THROW(overrides.apply("thermal", "generation", ctx, lb, ub), std::invalid_argument);
    overrides.setLowerBounds("thermal", "generation", {15.});
    overrides.setUpperBounds("thermal", "generation", {12.});
    BOOST_CHECK_THROW(overrides.apply("thermal", "generation", ctx, lb, ub), std::invalid_argument);
    BOOST_CHECK_EQUAL(lb.front(), 10.);
    BOOST_CHECK_EQUAL(ub.front(), 20.);
}

BOOST_AUTO_TEST_CASE(time_steps_before_the_week_are_not_overridden)
{
    VariableBoundOverrides overrides;
    overrides.reset(168);
    overrides.setLowerBounds("thermal", "generation", {10., 20.});
    // Problem covering global time steps 167 and 168: only 168 is in the week
    const Api::FillContext ctx{0, 1, 167, 168, 0};
    std::vector<double> lb = {0., 0.};
    std::vector<double> ub = {100., 100.};
    overrides.apply("thermal", "generation", ctx, lb, ub);
    BOOST_CHECK_EQUAL(lb[0], 0.);
    BOOST_CHECK_EQUAL(lb[1], 10.);
}

BOOST_AUTO_TEST_CASE(compatible_overrides_do_not_loosen_the_model_bounds)
{
    VariableBoundOverrides overrides;
    overrides.reset(0);
    overrides.setLowerBounds("thermal", "generation", {10., 20.});
    overrides.setUpperBounds("thermal", "generation", {80., 110.});
    const Api::FillContext ctx{0, 1, 0, 1, 0};

    std::vector<double> lb = {15., 0.};
    std::vector<double> ub = {100., 100.};
    overrides.apply("thermal", "generation", ctx, lb, ub);
    BOOST_CHECK_EQUAL(lb[0], 15.);
    BOOST_CHECK_EQUAL(lb[1], 20.);
    BOOST_CHECK_EQUAL(ub[0], 80.);
    BOOST_CHECK_EQUAL(ub[1], 100.);
}

BOOST_AUTO_TEST_SUITE_END()

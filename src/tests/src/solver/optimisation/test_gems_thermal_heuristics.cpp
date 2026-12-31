// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#define WIN32_LEAN_AND_MEAN

#include <cmath>
#include <fmt/format.h>
#include <limits>
#include <memory>
#include <string>
#include <unit_test_utils.h>
#include <vector>

#include <boost/test/unit_test.hpp>

#include "antares/io/inputs/model-converter/modelConverter.h"
#include "antares/io/inputs/yml-model/parser.h"
#include "antares/io/inputs/yml-system/converter.h"
#include "antares/io/inputs/yml-system/parser.h"
#include "antares/modeler-optimisation-container/OptimEntityContainer.h"
#include "antares/optimisation/linear-problem-api/mipSolution.h"
#include "antares/optimisation/linear-problem-data-impl/Scenario.h"
#include "antares/optimisation/linear-problem-data-impl/linearProblemData.h"
#include "antares/optimisation/linear-problem-data-impl/timeSeriesSet.h"
#include "antares/optimisation/linear-problem-mpsolver-impl/linearProblem.h"
#include "antares/solver/modeler/ModelerData.h"
#include "antares/solver/optim-model-filler/ComponentFiller.h"
#include "antares/solver/optimisation/gemsThermalHeuristics.h"

using namespace std::string_literals;
using namespace Antares;
using namespace Antares::LinearProblem;
using namespace Antares::LinearProblem::DataImpl;
using namespace Antares::ModelerStudy::SystemModel;
using Antares::Optimization::GemsHeuristicSession;

namespace
{
const auto libraryYaml = R"(
library:
  id: lib
  models:
    - id: thermal
      parameters:
        - id: p_min_unit
          time-dependent: false
          scenario-dependent: false
        - id: p_max_unit
          time-dependent: false
          scenario-dependent: false
        - id: d_min_down
          time-dependent: false
          scenario-dependent: false
        - id: p_max_cluster
        - id: d_min_down_scenario
          time-dependent: false
      variables:
        - id: generation
          lower-bound: 0
          upper-bound: p_max_cluster
        - id: nb_units_on
          lower-bound: 0
          upper-bound: ceil(p_max_cluster / p_max_unit)
          variable-type: integer
        - id: invested
          lower-bound: 0
          upper-bound: 2
          time-dependent: false
          scenario-dependent: false
      objective-contributions:
        - id: production
          expression: sum(-generation - nb_units_on)
        - id: investment
          expression: -invested
)"s;

std::string component(const std::string& id, const std::string& heuristicId)
{
    return R"(
    - id: )"
           + id + R"(
      model: lib.thermal
      scenario-group: SG
      integer-strategy:
        id: heuristic
        heuristic-id: )"
           + heuristicId + R"(
      parameters:
        - id: p_min_unit
          time-dependent: false
          scenario-dependent: false
          value: 50
        - id: p_max_unit
          time-dependent: false
          scenario-dependent: false
          value: 100
        - id: d_min_down
          time-dependent: false
          scenario-dependent: false
          value: 1
        - id: p_max_cluster
          time-dependent: true
          scenario-dependent: true
          value: pmax_ts
        - id: d_min_down_scenario
          time-dependent: false
          scenario-dependent: true
          value: dmin_ts)";
}

// G: heuristic fast, H: heuristic accurate. The inputs use every kind of source (variable
// solution, lower and upper bounds of time-dependent and constant variables, constant,
// time-dependent and scenario-dependent parameters).
FastHeuristic fastHeuristic()
{
    using enum HeuristicElement;
    using enum ComponentValueSource;
    return {.generationPower = {GENERATION_POWER, {"generation", VARIABLE_SOLUTION}},
            .clusterMaxGeneration = {CLUSTER_MAX_GENERATION, {"p_max_cluster", PARAMETER}},
            .minPowerPerUnit = {MIN_POWER_PER_UNIT, {"p_min_unit", PARAMETER}},
            .maxPowerPerUnit = {MAX_POWER_PER_UNIT, {"p_max_unit", PARAMETER}},
            .minUpDuration = {MIN_UP_DURATION, {"invested", VARIABLE_UPPER_BOUND}},
            .minDownDuration = {MIN_DOWN_DURATION, {"d_min_down", PARAMETER}},
            .minimumGenerationPower = {MINIMUM_GENERATION_POWER,
                                       "generation",
                                       HeuristicOutputTarget::VARIABLE_LOWER_BOUND}};
}

AccurateHeuristic accurateHeuristic()
{
    using enum HeuristicElement;
    using enum ComponentValueSource;
    return {.numUnitsOnOpt = {NUM_UNITS_ON_OPT, {"nb_units_on", VARIABLE_SOLUTION}},
            .numUnitsMax = {NUM_UNITS_MAX, {"nb_units_on", VARIABLE_UPPER_BOUND}},
            .minUpDuration = {MIN_UP_DURATION, {"invested", VARIABLE_SOLUTION}},
            .minDownDuration = {MIN_DOWN_DURATION, {"d_min_down_scenario", PARAMETER}},
            .minimumNumUnitsOn = {MINIMUM_NUM_UNITS_ON,
                                  "nb_units_on",
                                  HeuristicOutputTarget::VARIABLE_LOWER_BOUND}};
}

/// Hybrid-like setup: a 4 time step problem holding the GEMS components G and H, solved as a
/// "first optimisation" (the components are relaxed: integer strategy heuristic)
struct GemsHeuristicsFixture
{
    GemsHeuristicsFixture():
        linearProblem(true, "scip"),
        optimEntityContainer(linearProblem)
    {
        setHeuristics({fastHeuristic(), accurateHeuristic()});
        setAvailability({150., 150., 0., 0., 150., 150., 150., 150.});
        auto scenario = std::make_unique<Scenario>("SG");
        scenario->setTimeSerieNumber(0, 1);
        modelerData.scenarioGroupRepository.addScenario("SG", std::move(scenario));
    }

    void setAvailability(const std::vector<double>& availability)
    {
        DataSeriesRepository dataSeries;
        auto pmax = std::make_unique<TimeSeriesSet>("pmax_ts", availability.size());
        pmax->add(availability);
        dataSeries.addDataSeries(std::move(pmax));
        auto dmin = std::make_unique<TimeSeriesSet>("dmin_ts", 1);
        dmin->add(std::vector{1.});
        dataSeries.addDataSeries(std::move(dmin));
        modelerData.dataSeries = std::make_unique<LinearProblemData>(std::move(dataSeries));
    }

    /// Builds the library, whose thermal model has the given heuristics, and the system
    void setHeuristics(std::vector<HeuristicDefinition> heuristics)
    {
        IO::Inputs::YmlModel::Parser modelParser;
        modelerData.system.reset();
        modelerData.libraries.clear();
        modelerData.libraries.push_back(
          IO::Inputs::ModelConverter::convert(modelParser.parse(libraryYaml),
                                              {{"lib.thermal", std::move(heuristics)}}));
        IO::Inputs::YmlSystem::Parser systemParser;
        const auto systemYaml = "system:\n  id: s\n  components:" + component("G", "fast")
                                + component("H", "accurate") + "\n";
        modelerData.system = std::make_unique<System>(
          IO::Inputs::SystemConverter::convert(systemParser.parse(systemYaml, ""),
                                               modelerData.libraries));
    }

    void solveFirstOptimisation(double invested = 2.)
    {
        const auto& components = modelerData.system->Components();
        optimEntityContainer.addFromSystemComponents(components);
        std::vector<std::unique_ptr<ComponentFiller>> fillers;
        for (const auto& c: components)
        {
            if (!c.heuristic())
            {
                continue;
            }
            fillers.push_back(
              std::make_unique<ComponentFiller>(c,
                                                modelerData.dataSeries.get(),
                                                optimEntityContainer,
                                                modelerData.scenarioGroupRepository,
                                                Solver::Config::Location::SUBPROBLEMS));
        }
        for (const auto& filler: fillers)
        {
            filler->addVariables(ctx);
        }
        for (const auto& filler: fillers)
        {
            filler->addObjectives(ctx);
        }
        auto& investment = optimEntityContainer.getComponentVariable(components.front(), 2, 1)[0];
        investment->setUb(invested);
        if (invested == linearProblem.infinity())
        {
            linearProblem.setObjectiveCoefficient(investment.get(), 0.);
        }
        linearProblem.setMinimization();
        BOOST_REQUIRE(linearProblem.solve(false)->getStatus() == Api::MipStatus::OPTIMAL);
    }

    GemsHeuristicSession capture() const
    {
        return GemsHeuristicSession(modelerData,
                                    optimEntityContainer,
                                    ctx,
                                    ctx.getLocalNumberOfTimeSteps());
    }

    Solver::ModelerData modelerData;
    MpsolverImpl::OrtoolsLinearProblem linearProblem;
    OptimEntityContainer optimEntityContainer;
    Api::FillContext ctx{0, 3, 0, 3, 0};
};

void checkEqual(const std::vector<double>& actual, const std::vector<double>& expected)
{
    BOOST_CHECK_EQUAL_COLLECTIONS(actual.begin(), actual.end(), expected.begin(), expected.end());
}
} // namespace

BOOST_FIXTURE_TEST_SUITE(gems_thermal_heuristics, GemsHeuristicsFixture)

BOOST_AUTO_TEST_CASE(heuristics_compute_the_bounds_of_the_second_optimisation)
{
    solveFirstOptimisation();
    const auto overrides = capture().computeOverrides();

    // fast: 2 units of 100 MW for 150 MW, kept on by blocks of max(2, 1) hours,
    // minimum generation = 2 * p_min_unit
    const auto* fast = overrides.find("G", "generation");
    BOOST_REQUIRE(fast);
    checkEqual(fast->lower, {100., 100., 0., 0.});

    const auto* accurate = overrides.find("H", "nb_units_on");
    BOOST_REQUIRE(accurate);
    checkEqual(accurate->lower, {2., 2., 0., 0.});
}

BOOST_AUTO_TEST_CASE(fast_uses_full_length_cyclic_blocks_for_gems)
{
    setHeuristics({fastHeuristic()});
    ctx = {0, 7, 0, 7, 0};
    setAvailability({100., 0., 0., 0., 0., 0., 0., 100.});
    solveFirstOptimisation(3.);
    // Give the off hours capacity to support a minimum without changing the captured dispatch.
    setAvailability(std::vector<double>(8, 100.));
    const auto overrides = capture().computeOverrides();
    const auto* bounds = overrides.find("G", "generation");
    BOOST_REQUIRE(bounds);
    // No optimum is allowed to leave only the two guide hours on.
    BOOST_CHECK_EQUAL(bounds->lower.front(), 50.);
    BOOST_CHECK_EQUAL(bounds->lower.back(), 50.);
    BOOST_CHECK_EQUAL(std::ranges::count(bounds->lower, 50.), 3);
}

BOOST_AUTO_TEST_CASE(fast_does_not_add_a_unit_for_numerical_noise)
{
    setAvailability({200.00000001, 200., 0., 0.});
    solveFirstOptimisation();
    const auto overrides = capture().computeOverrides();
    const auto* bounds = overrides.find("G", "generation");
    BOOST_REQUIRE(bounds);
    checkEqual(bounds->lower, {100., 100., 0., 0.});
}

BOOST_AUTO_TEST_CASE(separate_weeks_capture_independent_values_and_offsets)
{
    solveFirstOptimisation();
    const auto first = capture();
    GemsHeuristicsFixture second;
    second.ctx = {0, 3, 4, 7, 0};
    second.solveFirstOptimisation();
    const auto firstOverrides = first.computeOverrides();
    const auto secondOverrides = second.capture().computeOverrides();
    std::vector<double> lb(4, 0.), ub(4, 150.);
    firstOverrides.apply("G", "generation", second.ctx, lb, ub);
    checkEqual(lb, {0., 0., 0., 0.});
    secondOverrides.apply("G", "generation", second.ctx, lb, ub);
    checkEqual(lb, {100., 100., 100., 100.});
}

BOOST_AUTO_TEST_CASE(partial_week_is_rejected)
{
    BOOST_CHECK_EXCEPTION(GemsHeuristicSession(modelerData, optimEntityContainer, ctx, 8),
                          Optimization::GemsHeuristicError,
                          containsMessage("does not cover the full GEMS week"));
}

BOOST_AUTO_TEST_CASE(overrides_apply_to_time_dependent_model_bounds)
{
    solveFirstOptimisation();
    const auto overrides = capture().computeOverrides();
    BOOST_REQUIRE(overrides.contains("G", "generation"));

    // Second optimisation: the upper bound of generation is the time series p_max_cluster
    MpsolverImpl::OrtoolsLinearProblem secondProblem(true, "scip");
    OptimEntityContainer secondContainer(secondProblem);
    const auto& components = modelerData.system->Components();
    secondContainer.addFromSystemComponents(components);
    ComponentFiller filler(components[0],
                           modelerData.dataSeries.get(),
                           secondContainer,
                           modelerData.scenarioGroupRepository,
                           Solver::Config::Location::SUBPROBLEMS,
                           nullptr,
                           &overrides);
    filler.addVariables(ctx);
    const auto generation = secondContainer.getComponentVariable(components[0], 0, 4);
    BOOST_CHECK_EQUAL(generation[0]->getUb(), 150.);
    BOOST_CHECK_EQUAL(generation[2]->getUb(), 0.);
}

BOOST_AUTO_TEST_CASE(fast_does_nothing_without_minimum_power)
{
    auto heuristic = fastHeuristic();
    heuristic.minPowerPerUnit.binding = {"invested", ComponentValueSource::VARIABLE_LOWER_BOUND};
    setHeuristics({heuristic, accurateHeuristic()});

    solveFirstOptimisation();
    const auto overrides = capture().computeOverrides();
    BOOST_CHECK(!overrides.contains("G", "generation"));
    BOOST_CHECK(overrides.contains("H", "nb_units_on"));
}

BOOST_AUTO_TEST_CASE(fast_rejects_invalid_availability)
{
    solveFirstOptimisation();
    for (const double invalid:
         {-1., std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::infinity()})
    {
        setAvailability({150., invalid, 0., 0.});
        BOOST_CHECK_EXCEPTION(capture().computeOverrides(),
                              Optimization::GemsHeuristicError,
                              containsMessage("Component 'G': invalid fast heuristic generation "
                                              "bounds at time step 1 (cluster_max_generation:"));
    }
}

BOOST_AUTO_TEST_CASE(accurate_rejects_invalid_maximum_number_of_units)
{
    auto heuristic = accurateHeuristic();
    heuristic.numUnitsMax.binding = {"p_max_cluster", ComponentValueSource::PARAMETER};
    auto fast = fastHeuristic();
    fast.minPowerPerUnit.binding = {"invested", ComponentValueSource::VARIABLE_LOWER_BOUND};
    setHeuristics({fast, heuristic});
    solveFirstOptimisation();
    for (const double invalid: {-0.25, std::numeric_limits<double>::infinity()})
    {
        setAvailability({150., invalid, 0., 0.});
        BOOST_CHECK_EXCEPTION(capture().computeOverrides(),
                              Optimization::GemsHeuristicError,
                              containsMessage(
                                "'num_units_max' cannot be converted to a number of units"));
    }
}

BOOST_AUTO_TEST_CASE(fast_rejects_a_number_of_units_above_int_max)
{
    // 1e12 MW / 100 MW per unit = 1e10 units, above INT_MAX
    setAvailability({1e12, 150., 0., 0.});
    solveFirstOptimisation();
    BOOST_CHECK_EXCEPTION(capture().computeOverrides(),
                          Optimization::GemsHeuristicError,
                          containsMessage("'generation_power' cannot be converted to a number of "
                                          "units"));
}

BOOST_AUTO_TEST_CASE(a_zero_horizon_is_rejected)
{
    BOOST_CHECK_EXCEPTION(GemsHeuristicSession(modelerData, optimEntityContainer, ctx, 0),
                          Optimization::GemsHeuristicError,
                          containsMessage("Invalid number of time steps for weekly GEMS data: 0"));
    // The last time step of the week would overflow
    const auto last = std::numeric_limits<unsigned>::max();
    const Api::FillContext overflow{0, 1, last, last, 0};
    BOOST_CHECK_THROW(GemsHeuristicSession(modelerData, optimEntityContainer, overflow, 2),
                      Optimization::GemsHeuristicError);
}

BOOST_AUTO_TEST_CASE(fast_rejects_an_infinite_duration)
{
    // min_up_duration is the upper bound of invested for G
    solveFirstOptimisation(linearProblem.infinity());
    BOOST_CHECK_EXCEPTION(capture().computeOverrides(),
                          Optimization::GemsHeuristicError,
                          containsMessage("Component 'G': value inf of heuristic input "
                                          "'min_up_duration' is not a valid duration"));
}

BOOST_AUTO_TEST_CASE(a_very_large_duration_is_bounded_to_the_horizon)
{
    solveFirstOptimisation(1e12);
    const auto overrides = capture().computeOverrides();
    BOOST_CHECK(overrides.contains("G", "generation"));
}

BOOST_AUTO_TEST_CASE(nothing_is_done_without_system)
{
    const Solver::ModelerData emptyData;
    const GemsHeuristicSession session(emptyData, optimEntityContainer, ctx, 4);
    BOOST_CHECK(session.computeOverrides().empty());
}

BOOST_AUTO_TEST_CASE(unknown_input_variable)
{
    auto heuristic = fastHeuristic();
    heuristic.generationPower.binding.id = "unknown";
    setHeuristics({heuristic, accurateHeuristic()});

    solveFirstOptimisation();
    BOOST_CHECK_THROW(capture(), Optimization::GemsHeuristicError);
}

BOOST_AUTO_TEST_SUITE_END()

namespace
{
// A thermal model whose generation is coupled to the number of units on: 80 MW <= generation per
// unit <= 100 MW, generation bounded by generation_max and demand
const auto coupledLibraryYaml = R"(
library:
  id: lib
  models:
    - id: coupled
      parameters:
        - id: p_min_unit
          time-dependent: false
          scenario-dependent: false
        - id: p_max_unit
          time-dependent: false
          scenario-dependent: false
        - id: d_min
          time-dependent: false
          scenario-dependent: false
        - id: nb_units_max
          time-dependent: false
          scenario-dependent: false
        - id: generation_max
          time-dependent: false
          scenario-dependent: false
      variables:
        - id: generation
          lower-bound: 0
          upper-bound: generation_max
        - id: nb_units_on
          lower-bound: 0
          upper-bound: nb_units_max
          variable-type: integer
      constraints:
        - id: min_generation
          expression: generation >= p_min_unit * nb_units_on
        - id: max_generation
          expression: generation <= p_max_unit * nb_units_on
        - id: demand
          expression: generation >= 150
      objective-contributions:
        - id: cost
          expression: sum(nb_units_on + generation)
)"s;

std::string constantParameter(const std::string& id, double value)
{
    return "\n        - id: " + id
           + "\n          time-dependent: false\n          scenario-dependent: false\n"
             "          value: "
           + fmt::format("{}", value);
}

AccurateHeuristic coupledAccurateHeuristic(HeuristicOutputTarget target)
{
    using enum HeuristicElement;
    using enum ComponentValueSource;
    return {.numUnitsOnOpt = {NUM_UNITS_ON_OPT, {"nb_units_on", VARIABLE_SOLUTION}},
            .numUnitsMax = {NUM_UNITS_MAX, {"nb_units_on", VARIABLE_UPPER_BOUND}},
            .minUpDuration = {MIN_UP_DURATION, {"d_min", PARAMETER}},
            .minDownDuration = {MIN_DOWN_DURATION, {"d_min", PARAMETER}},
            .minimumNumUnitsOn = {MINIMUM_NUM_UNITS_ON, "nb_units_on", target}};
}

/// One component of the coupled model, solved twice as in a hybrid study: a relaxed first
/// optimisation, the accurate heuristic, then a second optimisation with its bounds
struct CoupledBoundsFixture
{
    explicit CoupledBoundsFixture(
      double generationMax,
      double unitCap = 2.,
      HeuristicOutputTarget target = HeuristicOutputTarget::VARIABLE_LOWER_BOUND)
    {
        IO::Inputs::YmlModel::Parser modelParser;
        modelerData.libraries.push_back(IO::Inputs::ModelConverter::convert(
          modelParser.parse(coupledLibraryYaml),
          {{"lib.coupled", {coupledAccurateHeuristic(target)}}}));
        const auto systemYaml = R"(system:
  id: s
  components:
    - id: C
      model: lib.coupled
      scenario-group: SG
      integer-strategy:
        id: heuristic
        heuristic-id: accurate
      parameters:)" + constantParameter("p_min_unit", 80.)
                                + constantParameter("p_max_unit", 100.)
                                + constantParameter("d_min", 1.)
                                + constantParameter("nb_units_max", unitCap)
                                + constantParameter("generation_max", generationMax) + "\n";
        IO::Inputs::YmlSystem::Parser systemParser;
        modelerData.system = std::make_unique<System>(
          IO::Inputs::SystemConverter::convert(systemParser.parse(systemYaml, ""),
                                               modelerData.libraries));
        modelerData.dataSeries = std::make_unique<LinearProblemData>(DataSeriesRepository{});
        auto scenario = std::make_unique<Scenario>("SG");
        scenario->setTimeSerieNumber(0, 1);
        modelerData.scenarioGroupRepository.addScenario("SG", std::move(scenario));
    }

    /// Fills and solves one optimisation of the component, with the given bound overrides
    Api::MipStatus solve(MpsolverImpl::OrtoolsLinearProblem& problem,
                         OptimEntityContainer& container,
                         const VariableBoundOverrides* boundOverrides)
    {
        const auto& component = modelerData.system->Components()[0];
        container.addFromSystemComponents(modelerData.system->Components());
        ComponentFiller filler(component,
                               modelerData.dataSeries.get(),
                               container,
                               modelerData.scenarioGroupRepository,
                               Solver::Config::Location::SUBPROBLEMS,
                               nullptr,
                               boundOverrides);
        filler.addVariables(ctx);
        filler.addConstraints(ctx);
        filler.addObjectives(ctx);
        problem.setMinimization();
        return problem.solve(false)->getStatus();
    }

    /// Relaxed first optimisation then the heuristics; returns the status of the second one
    Api::MipStatus solveBothOptimisations()
    {
        MpsolverImpl::OrtoolsLinearProblem firstProblem(true, "scip");
        OptimEntityContainer firstContainer(firstProblem);
        BOOST_REQUIRE(solve(firstProblem, firstContainer, nullptr) == Api::MipStatus::OPTIMAL);
        const auto& component = modelerData.system->Components().front();
        for (const auto& variable: firstContainer.getComponentVariable(component, 1, 4))
        {
            BOOST_CHECK_EQUAL(variable->solutionValue(), 1.5);
        }
        overrides = GemsHeuristicSession(modelerData, firstContainer, ctx, 4).computeOverrides();

        MpsolverImpl::OrtoolsLinearProblem secondProblem(true, "scip");
        OptimEntityContainer secondContainer(secondProblem);
        const auto status = solve(secondProblem, secondContainer, &overrides);
        const auto units = secondContainer.getComponentVariable(component, 1, 4);
        secondPassCommitmentUpperBound = units.front()->getUb();
        return status;
    }

    Solver::ModelerData modelerData;
    const Api::FillContext ctx{0, 3, 0, 3, 0};
    VariableBoundOverrides overrides;
    double secondPassCommitmentUpperBound = 0.;
};
} // namespace

BOOST_AUTO_TEST_SUITE(accurate_heuristic_coupled_bounds)

BOOST_AUTO_TEST_CASE(generation_bound_covering_the_rounded_units_keeps_the_second_pass_feasible)
{
    // As the reference thermal model: max(150, 80 * ceil(150 / 100)) = 160 MW
    CoupledBoundsFixture fixture(160.);
    const auto status = fixture.solveBothOptimisations();
    // First pass: 1.5 units at 150 MW (100 MW per unit); the heuristic rounds up to 2 units
    std::vector<double> lb(4, 0.);
    std::vector<double> ub(4, 2.);
    fixture.overrides.apply("C", "nb_units_on", fixture.ctx, lb, ub);
    checkEqual(lb, {2., 2., 2., 2.});
    checkEqual(ub, {2., 2., 2., 2.});
    BOOST_CHECK(status == Api::MipStatus::OPTIMAL);
}

BOOST_AUTO_TEST_CASE(rounded_guide_cannot_exceed_a_fractional_hard_cap)
{
    CoupledBoundsFixture fixture(160., 1.5);
    BOOST_CHECK_EXCEPTION(fixture.solveBothOptimisations(),
                          Optimization::GemsHeuristicError,
                          containsMessage("exceeds the available whole units"));
}

BOOST_AUTO_TEST_CASE(accurate_respects_hard_caps_just_below_and_above_an_integer)
{
    for (const double cap: {std::nextafter(2., 1.), std::nextafter(2., 3.)})
    {
        CoupledBoundsFixture fixture(160., cap);
        BOOST_CHECK(fixture.solveBothOptimisations() == Api::MipStatus::OPTIMAL);
        const auto* bounds = fixture.overrides.find("C", "nb_units_on");
        BOOST_REQUIRE(bounds);
        checkEqual(bounds->lower, std::vector<double>(4, std::min(2., cap)));
        BOOST_CHECK_EQUAL(fixture.secondPassCommitmentUpperBound, cap);
    }
}

BOOST_AUTO_TEST_CASE(accurate_can_cap_second_pass_commitment)
{
    // The first pass chooses 1.5 units with an authored cap of 3; the heuristic caps at 2.
    CoupledBoundsFixture fixture(150., 3., HeuristicOutputTarget::VARIABLE_UPPER_BOUND);
    BOOST_CHECK(fixture.solveBothOptimisations() == Api::MipStatus::OPTIMAL);
    BOOST_CHECK_EQUAL(fixture.secondPassCommitmentUpperBound, 2.);
}

BOOST_AUTO_TEST_CASE(generation_bound_below_the_rounded_units_makes_the_second_pass_infeasible)
{
    // 2 units need at least 160 MW: the heuristic does not adjust the generation bound
    CoupledBoundsFixture fixture(150.);
    const auto status = fixture.solveBothOptimisations();
    BOOST_CHECK(status == Api::MipStatus::INFEASIBLE);
}

BOOST_AUTO_TEST_SUITE_END()

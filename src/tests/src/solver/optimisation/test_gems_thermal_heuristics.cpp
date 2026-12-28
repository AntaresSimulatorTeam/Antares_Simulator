// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#define WIN32_LEAN_AND_MEAN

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
using Antares::Optimization::GemsHeuristicsState;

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
    using enum HeuristicInputSource;
    return {.generationPower = {GENERATION_POWER, "generation", VARIABLE_SOLUTION},
            .clusterMaxGeneration = {CLUSTER_MAX_GENERATION, "p_max_cluster", PARAMETER},
            .minPowerPerUnit = {MIN_POWER_PER_UNIT, "p_min_unit", PARAMETER},
            .maxPowerPerUnit = {MAX_POWER_PER_UNIT, "p_max_unit", PARAMETER},
            .minUpDuration = {MIN_UP_DURATION, "invested", VARIABLE_UPPER_BOUND},
            .minDownDuration = {MIN_DOWN_DURATION, "d_min_down", PARAMETER},
            .minimumGenerationPower = {MINIMUM_GENERATION_POWER,
                                       "generation",
                                       HeuristicOutputTarget::VARIABLE_LOWER_BOUND}};
}

AccurateHeuristic accurateHeuristic()
{
    using enum HeuristicElement;
    using enum HeuristicInputSource;
    return {.numUnitsOnOpt = {NUM_UNITS_ON_OPT, "nb_units_on", VARIABLE_SOLUTION},
            .numUnitsMax = {NUM_UNITS_MAX, "nb_units_on", VARIABLE_UPPER_BOUND},
            .minUpDuration = {MIN_UP_DURATION, "invested", VARIABLE_SOLUTION},
            .minDownDuration = {MIN_DOWN_DURATION, "d_min_down_scenario", PARAMETER},
            .minimumNumUnitsOn = {MINIMUM_NUM_UNITS_ON,
                                  "nb_units_on",
                                  HeuristicOutputTarget::VARIABLE_UPPER_BOUND}};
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

        DataSeriesRepository dataSeries;
        auto pmax = std::make_unique<TimeSeriesSet>("pmax_ts", 8);
        pmax->add(std::vector{150., 150., 0., 0., 150., 150., 150., 150.});
        dataSeries.addDataSeries(std::move(pmax));
        auto dmin = std::make_unique<TimeSeriesSet>("dmin_ts", 1);
        dmin->add(std::vector{1.});
        dataSeries.addDataSeries(std::move(dmin));
        modelerData.dataSeries = std::make_unique<LinearProblemData>(std::move(dataSeries));

        auto scenario = std::make_unique<Scenario>("SG");
        scenario->setTimeSerieNumber(0, 1);
        modelerData.scenarioGroupRepository.addScenario("SG", std::move(scenario));

        Optimization::resetGemsHeuristicsState(state, 0, 4);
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

    void solveFirstOptimisation()
    {
        const auto& components = modelerData.system->Components();
        optimEntityContainer.addFromSystemComponents(components);
        std::vector<std::unique_ptr<ComponentFiller>> fillers;
        for (const auto& c: components)
        {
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
        linearProblem.setMinimization();
        linearProblem.solve(false);
    }

    std::vector<double> overriddenLowerBounds(const std::string& componentId,
                                              const std::string& variableId)
    {
        std::vector<double> lb(4, 0.);
        std::vector<double> ub(4, 1000.);
        state.boundOverrides.apply(componentId, variableId, ctx, lb, ub);
        return lb;
    }

    std::vector<double> overriddenUpperBounds(const std::string& componentId,
                                              const std::string& variableId)
    {
        std::vector<double> lb(4, 0.);
        std::vector<double> ub(4, 1000.);
        state.boundOverrides.apply(componentId, variableId, ctx, lb, ub);
        return ub;
    }

    Solver::ModelerData modelerData;
    MpsolverImpl::OrtoolsLinearProblem linearProblem;
    OptimEntityContainer optimEntityContainer;
    const Api::FillContext ctx{0, 3, 0, 3, 0};
    GemsHeuristicsState state;
};

void checkEqual(const std::vector<double>& actual, const std::vector<double>& expected)
{
    BOOST_CHECK_EQUAL_COLLECTIONS(actual.begin(), actual.end(), expected.begin(), expected.end());
}
} // namespace

BOOST_FIXTURE_TEST_SUITE(gems_thermal_heuristics, GemsHeuristicsFixture)

BOOST_AUTO_TEST_CASE(inputs_are_captured_after_the_first_optimisation)
{
    solveFirstOptimisation();
    Optimization::captureGemsHeuristicInputs(state, modelerData, optimEntityContainer, ctx);

    // generation and nb_units_on at their authored upper bounds
    checkEqual(state.solutions.at({"G", "generation"}), {150., 150., 0., 0.});
    checkEqual(state.solutions.at({"H", "nb_units_on"}), {2., 2., 0., 0.});
    // a constant variable is repeated at each time step
    checkEqual(state.solutions.at({"H", "invested"}), {2., 2., 2., 2.});
    checkEqual(state.upperBounds.at({"G", "invested"}), {2., 2., 2., 2.});
    checkEqual(state.upperBounds.at({"H", "nb_units_on"}), {2., 2., 0., 0.});
    // inputs read from parameters are not captured
    BOOST_CHECK(!state.solutions.contains({"G", "p_max_cluster"}));
}

BOOST_AUTO_TEST_CASE(heuristics_compute_the_bounds_of_the_second_optimisation)
{
    solveFirstOptimisation();
    Optimization::captureGemsHeuristicInputs(state, modelerData, optimEntityContainer, ctx);
    Optimization::runGemsThermalHeuristics(state, modelerData, 0);

    // fast: 2 units of 100 MW for 150 MW, kept on by blocks of max(2, 1) hours,
    // minimum generation = 2 * p_min_unit
    BOOST_CHECK(state.boundOverrides.contains("G", "generation"));
    checkEqual(overriddenLowerBounds("G", "generation"), {100., 100., 0., 0.});

    // accurate: 2 units, applied to the upper bound (output target of the test)
    BOOST_CHECK(state.boundOverrides.contains("H", "nb_units_on"));
    checkEqual(overriddenUpperBounds("H", "nb_units_on"), {2., 2., 0., 0.});
}

BOOST_AUTO_TEST_CASE(fast_uses_full_length_cyclic_blocks_for_gems)
{
    setHeuristics({fastHeuristic()});
    Optimization::resetGemsHeuristicsState(state, 0, 8);
    state.solutions[{"G", "generation"}] = {0., 0., 0., 0., 0., 100., 100., 0.};
    state.upperBounds[{"G", "invested"}] = {3.};
    Optimization::runGemsThermalHeuristics(state, modelerData, 0);
    const auto* bounds = state.boundOverrides.find("G", "generation");
    BOOST_REQUIRE(bounds);
    // No optimum is allowed to leave only the two guide hours on.
    BOOST_CHECK_EQUAL(bounds->lower[5], 50.);
    BOOST_CHECK_EQUAL(bounds->lower[6], 50.);
    BOOST_CHECK_EQUAL(std::ranges::count(bounds->lower, 50.), 3);

    state.solutions.at({"G", "generation"}) = {100., 0., 0., 0., 0., 0., 0., 100.};
    Optimization::runGemsThermalHeuristics(state, modelerData, 0);
    BOOST_CHECK_EQUAL(bounds->lower.front(), 50.);
    BOOST_CHECK_EQUAL(bounds->lower.back(), 50.);
    BOOST_CHECK_EQUAL(std::ranges::count(bounds->lower, 50.), 3);

    state.upperBounds.at({"G", "invested"}).front() = 5.;
    Optimization::runGemsThermalHeuristics(state, modelerData, 0);
    checkEqual(bounds->lower, {50., 50., 0., 0., 50., 50., 50., 50.});
}

BOOST_AUTO_TEST_CASE(reset_clears_the_previous_week)
{
    solveFirstOptimisation();
    Optimization::captureGemsHeuristicInputs(state, modelerData, optimEntityContainer, ctx);
    Optimization::runGemsThermalHeuristics(state, modelerData, 0);

    Optimization::resetGemsHeuristicsState(state, 168, 4);
    BOOST_CHECK(state.solutions.empty());
    BOOST_CHECK(state.lowerBounds.empty());
    BOOST_CHECK(state.upperBounds.empty());
    BOOST_CHECK(state.boundOverrides.empty());
    BOOST_CHECK_EQUAL(state.firstGlobalTimeStep, 168);
}

BOOST_AUTO_TEST_CASE(scalar_inputs_are_captured_day_by_day)
{
    // Daily optimisation: two problems of 2 time steps. invested (not time-dependent) is 2 on the
    // first day and 1 on the second one for H
    const auto& components = modelerData.system->Components();
    for (unsigned day = 0; day < 2; ++day)
    {
        MpsolverImpl::OrtoolsLinearProblem problem(true, "scip");
        OptimEntityContainer container(problem);
        const Api::FillContext dayCtx{0, 1, 2 * day, 2 * day + 1, 0};
        container.addFromSystemComponents(components);
        std::vector<std::unique_ptr<ComponentFiller>> fillers;
        for (const auto& c: components)
        {
            fillers.push_back(
              std::make_unique<ComponentFiller>(c,
                                                modelerData.dataSeries.get(),
                                                container,
                                                modelerData.scenarioGroupRepository,
                                                Solver::Config::Location::SUBPROBLEMS));
        }
        for (const auto& filler: fillers)
        {
            filler->addVariables(dayCtx);
            filler->addObjectives(dayCtx);
        }
        if (day == 1)
        {
            container.getComponentVariable(components[1], 2, 1)[0]->setUb(1.);
        }
        problem.setMinimization();
        problem.solve(false);
        Optimization::captureGemsHeuristicInputs(state, modelerData, container, dayCtx);
    }
    checkEqual(state.solutions.at({"H", "invested"}), {2., 2., 1., 1.});
}

BOOST_AUTO_TEST_CASE(values_before_the_week_are_not_captured)
{
    // The week starts at global time step 1: time step 0 of the problem is before it
    Optimization::resetGemsHeuristicsState(state, 1, 4);
    solveFirstOptimisation();
    Optimization::captureGemsHeuristicInputs(state, modelerData, optimEntityContainer, ctx);
    checkEqual(state.solutions.at({"G", "generation"}), {150., 0., 0., 0.});
}

BOOST_AUTO_TEST_CASE(overrides_apply_to_time_dependent_model_bounds)
{
    solveFirstOptimisation();
    Optimization::captureGemsHeuristicInputs(state, modelerData, optimEntityContainer, ctx);
    Optimization::runGemsThermalHeuristics(state, modelerData, 0);
    BOOST_REQUIRE(state.boundOverrides.contains("G", "generation"));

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
                           &state.boundOverrides);
    filler.addVariables(ctx);
    const auto generation = secondContainer.getComponentVariable(components[0], 0, 4);
    BOOST_CHECK_EQUAL(generation[0]->getUb(), 150.);
    BOOST_CHECK_EQUAL(generation[2]->getUb(), 0.);
}

BOOST_AUTO_TEST_CASE(missing_first_optimisation_values)
{
    // runGemsThermalHeuristics without captureGemsHeuristicInputs
    BOOST_CHECK_THROW(Optimization::runGemsThermalHeuristics(state, modelerData, 0),
                      Optimization::GemsHeuristicError);
}

BOOST_AUTO_TEST_CASE(fast_does_nothing_without_minimum_power)
{
    auto heuristic = fastHeuristic();
    heuristic.minPowerPerUnit = {HeuristicElement::MIN_POWER_PER_UNIT,
                                 "invested",
                                 HeuristicInputSource::VARIABLE_LOWER_BOUND}; // = 0
    setHeuristics({heuristic, accurateHeuristic()});

    solveFirstOptimisation();
    Optimization::captureGemsHeuristicInputs(state, modelerData, optimEntityContainer, ctx);
    Optimization::runGemsThermalHeuristics(state, modelerData, 0);

    BOOST_CHECK(!state.boundOverrides.contains("G", "generation"));
    BOOST_CHECK(state.boundOverrides.contains("H", "nb_units_on"));
}

namespace
{
/// Captures the inputs, replaces the week values of an input by `value`, then runs the heuristics
void runWithInputValue(GemsHeuristicsFixture& fixture,
                       std::map<GemsHeuristicsState::VariableKey, std::vector<double>>& values,
                       const GemsHeuristicsState::VariableKey& componentAndVariable,
                       double value)
{
    fixture.solveFirstOptimisation();
    Optimization::captureGemsHeuristicInputs(fixture.state,
                                             fixture.modelerData,
                                             fixture.optimEntityContainer,
                                             fixture.ctx);
    std::ranges::fill(values.at(componentAndVariable), value);
    Optimization::runGemsThermalHeuristics(fixture.state, fixture.modelerData, 0);
}
} // namespace

BOOST_AUTO_TEST_CASE(accurate_rejects_an_infinite_maximum_number_of_units)
{
    // num_units_max is the upper bound of nb_units_on for H
    BOOST_CHECK_EXCEPTION(runWithInputValue(*this,
                                            state.upperBounds,
                                            {"H", "nb_units_on"},
                                            std::numeric_limits<double>::infinity()),
                          Optimization::GemsHeuristicError,
                          containsMessage("Component 'H': value inf of heuristic input "
                                          "'num_units_max' cannot be converted to a number of "
                                          "units"));
}

BOOST_AUTO_TEST_CASE(accurate_rejects_a_nan_number_of_units_on)
{
    BOOST_CHECK_EXCEPTION(runWithInputValue(*this,
                                            state.solutions,
                                            {"H", "nb_units_on"},
                                            std::numeric_limits<double>::quiet_NaN()),
                          Optimization::GemsHeuristicError,
                          containsMessage("of heuristic input 'num_units_on_opt' cannot be "
                                          "converted to a number of units"));
}

BOOST_AUTO_TEST_CASE(fast_rejects_a_number_of_units_above_int_max)
{
    // 1e12 MW / 100 MW per unit = 1e10 units, above INT_MAX
    BOOST_CHECK_EXCEPTION(runWithInputValue(*this, state.solutions, {"G", "generation"}, 1e12),
                          Optimization::GemsHeuristicError,
                          containsMessage("heuristic input 'generation_power': Fast thermal "
                                          "heuristic: guide unit count out of range"));
}

BOOST_AUTO_TEST_CASE(accurate_rejects_negative_availability)
{
    BOOST_CHECK_THROW(runWithInputValue(*this, state.upperBounds, {"H", "nb_units_on"}, -0.25),
                      Optimization::GemsHeuristicError);
}

BOOST_AUTO_TEST_CASE(a_zero_horizon_is_rejected)
{
    BOOST_CHECK_EXCEPTION(Optimization::resetGemsHeuristicsState(state, 0, 0),
                          Optimization::GemsHeuristicError,
                          containsMessage(
                            "Invalid number of time steps for the GEMS heuristics: 0"));
    // The last time step of the week would overflow
    BOOST_CHECK_THROW(Optimization::resetGemsHeuristicsState(state,
                                                             std::numeric_limits<unsigned>::max(),
                                                             2),
                      Optimization::GemsHeuristicError);
}

BOOST_AUTO_TEST_CASE(fast_rejects_an_infinite_duration)
{
    // min_up_duration is the upper bound of invested for G
    BOOST_CHECK_EXCEPTION(runWithInputValue(*this,
                                            state.upperBounds,
                                            {"G", "invested"},
                                            std::numeric_limits<double>::infinity()),
                          Optimization::GemsHeuristicError,
                          containsMessage("Component 'G': value inf of heuristic input "
                                          "'min_up_duration' is not a valid duration"));
}

BOOST_AUTO_TEST_CASE(accurate_rejects_a_nan_duration)
{
    // min_up_duration is the solution of invested for H
    BOOST_CHECK_EXCEPTION(runWithInputValue(*this,
                                            state.solutions,
                                            {"H", "invested"},
                                            std::numeric_limits<double>::quiet_NaN()),
                          Optimization::GemsHeuristicError,
                          containsMessage("of heuristic input 'min_up_duration' is not a valid "
                                          "duration"));
}

BOOST_AUTO_TEST_CASE(a_very_large_duration_is_bounded_to_the_horizon)
{
    BOOST_CHECK_NO_THROW(runWithInputValue(*this, state.solutions, {"H", "invested"}, 1e12));
    BOOST_CHECK(state.boundOverrides.contains("H", "nb_units_on"));
}

BOOST_AUTO_TEST_CASE(nothing_is_done_without_system)
{
    const Solver::ModelerData emptyData;
    Optimization::captureGemsHeuristicInputs(state, emptyData, optimEntityContainer, ctx);
    Optimization::runGemsThermalHeuristics(state, emptyData, 0);
    BOOST_CHECK(state.solutions.empty());
    BOOST_CHECK(state.boundOverrides.empty());
}

BOOST_AUTO_TEST_CASE(unknown_input_variable)
{
    auto heuristic = fastHeuristic();
    heuristic.generationPower.id = "unknown";
    setHeuristics({heuristic, accurateHeuristic()});

    solveFirstOptimisation();
    BOOST_CHECK_THROW(
      Optimization::captureGemsHeuristicInputs(state, modelerData, optimEntityContainer, ctx),
      Optimization::GemsHeuristicError);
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
           + std::to_string(value);
}

AccurateHeuristic coupledAccurateHeuristic()
{
    using enum HeuristicElement;
    using enum HeuristicInputSource;
    return {.numUnitsOnOpt = {NUM_UNITS_ON_OPT, "nb_units_on", VARIABLE_SOLUTION},
            .numUnitsMax = {NUM_UNITS_MAX, "nb_units_on", VARIABLE_UPPER_BOUND},
            .minUpDuration = {MIN_UP_DURATION, "d_min", PARAMETER},
            .minDownDuration = {MIN_DOWN_DURATION, "d_min", PARAMETER},
            .minimumNumUnitsOn = {MINIMUM_NUM_UNITS_ON,
                                  "nb_units_on",
                                  HeuristicOutputTarget::VARIABLE_LOWER_BOUND}};
}

/// One component of the coupled model, solved twice as in a hybrid study: a relaxed first
/// optimisation, the accurate heuristic, then a second optimisation with its bounds
struct CoupledBoundsFixture
{
    explicit CoupledBoundsFixture(double generationMax, double unitCap = 2.)
    {
        IO::Inputs::YmlModel::Parser modelParser;
        modelerData.libraries.push_back(
          IO::Inputs::ModelConverter::convert(modelParser.parse(coupledLibraryYaml),
                                              {{"lib.coupled", {coupledAccurateHeuristic()}}}));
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
        Optimization::resetGemsHeuristicsState(state, 0, 4);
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
        Optimization::captureGemsHeuristicInputs(state, modelerData, firstContainer, ctx);
        Optimization::runGemsThermalHeuristics(state, modelerData, 0);

        MpsolverImpl::OrtoolsLinearProblem secondProblem(true, "scip");
        OptimEntityContainer secondContainer(secondProblem);
        return solve(secondProblem, secondContainer, &state.boundOverrides);
    }

    Solver::ModelerData modelerData;
    const Api::FillContext ctx{0, 3, 0, 3, 0};
    GemsHeuristicsState state;
};
} // namespace

BOOST_AUTO_TEST_SUITE(accurate_heuristic_coupled_bounds)

BOOST_AUTO_TEST_CASE(generation_bound_covering_the_rounded_units_keeps_the_second_pass_feasible)
{
    // As the reference thermal model: max(150, 80 * ceil(150 / 100)) = 160 MW
    CoupledBoundsFixture fixture(160.);
    const auto status = fixture.solveBothOptimisations();
    // First pass: 1.5 units at 150 MW (100 MW per unit); the heuristic rounds up to 2 units
    checkEqual(fixture.state.solutions.at({"C", "nb_units_on"}), {1.5, 1.5, 1.5, 1.5});
    std::vector<double> lb(4, 0.);
    std::vector<double> ub(4, 2.);
    fixture.state.boundOverrides.apply("C", "nb_units_on", fixture.ctx, lb, ub);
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

BOOST_AUTO_TEST_CASE(generation_bound_below_the_rounded_units_makes_the_second_pass_infeasible)
{
    // 2 units need at least 160 MW: the heuristic does not adjust the generation bound
    CoupledBoundsFixture fixture(150.);
    const auto status = fixture.solveBothOptimisations();
    checkEqual(fixture.state.solutions.at({"C", "nb_units_on"}), {1.5, 1.5, 1.5, 1.5});
    BOOST_CHECK(status == Api::MipStatus::INFEASIBLE);
}

BOOST_AUTO_TEST_SUITE_END()

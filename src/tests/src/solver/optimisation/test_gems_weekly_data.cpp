// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#include <array>

#include <boost/test/unit_test.hpp>

#include <antares/io/inputs/model-converter/modelConverter.h>
#include <antares/io/inputs/yml-model/parser.h>
#include <antares/modeler-optimisation-container/GemsWeeklyData.h>
#include <antares/modeler-optimisation-container/OptimEntityContainer.h>
#include <antares/modeler-optimisation-container/scenarioGroupRepo.h>
#include <antares/optimisation/linear-problem-api/mipSolution.h>
#include <antares/optimisation/linear-problem-data-impl/Scenario.h>
#include <antares/optimisation/linear-problem-data-impl/linearProblemData.h>
#include <antares/optimisation/linear-problem-data-impl/timeSeriesSet.h>
#include <antares/optimisation/linear-problem-mpsolver-impl/linearProblem.h>
#include <antares/solver/optim-model-filler/ComponentFiller.h>

using namespace Antares;
using namespace Antares::LinearProblem;
using namespace Antares::LinearProblem::DataImpl;
using namespace Antares::ModelerStudy::SystemModel;

namespace
{
constexpr auto storageLibrary = R"(
library:
  id: lib
  models:
    - id: storage
      parameters:
        - id: fixed
          time-dependent: false
          scenario-dependent: false
        - id: by_scenario
          time-dependent: false
        - id: by_hour
          scenario-dependent: false
        - id: capacity
      variables:
        - id: discharge
          lower-bound: fixed
          upper-bound: capacity
        - id: investment
          lower-bound: 1
          upper-bound: 2
          time-dependent: false
          scenario-dependent: false
      objective-contributions:
        - id: discharge_cost
          expression: sum(-discharge)
)";

struct WeeklyDataFixture
{
    WeeklyDataFixture()
    {
        auto scenario = std::make_unique<Scenario>("SG");
        scenario->setTimeSerieNumber(0, 1);
        scenario->setTimeSerieNumber(1, 2);
        scenarios.addScenario("SG", std::move(scenario));
    }

    Component storage(const std::string& id, const std::string& minimum) const
    {
        using enum VariabilityType;
        return ComponentBuilder()
          .withId(id)
          .withModel(&library.Models().at("storage"))
          .withScenarioGroupId("SG")
          .withParameterValues(
            {{"fixed", {"fixed", CONSTANT_IN_TIME_AND_SCENARIO, minimum}},
             {"by_scenario", {"by_scenario", VARYING_IN_SCENARIO_ONLY, "scalar"}},
             {"by_hour", {"by_hour", VARYING_IN_TIME_ONLY, "series"}},
             {"capacity", {"capacity", VARYING_IN_TIME_AND_SCENARIO, "series"}}})
          .build();
    }

    static DataSeriesRepository series()
    {
        DataSeriesRepository repository;
        auto time = std::make_unique<TimeSeriesSet>("series", 4);
        time->add(std::vector{3., 4., 5., 6.});
        time->add(std::vector{7., 8., 9., 10.});
        repository.addDataSeries(std::move(time));
        auto scalar = std::make_unique<TimeSeriesSet>("scalar", 1);
        scalar->add(std::vector{11.});
        scalar->add(std::vector{12.});
        repository.addDataSeries(std::move(scalar));
        return repository;
    }

    Library library = IO::Inputs::ModelConverter::convert(
      IO::Inputs::YmlModel::Parser().parse(storageLibrary));
    ScenarioGroupRepository scenarios;
    LinearProblemData inputData{series()};
    Api::FillContext context{0, 1, 2, 3, 1};
};

void checkValues(std::span<const double> actual, std::array<double, 2> expected)
{
    BOOST_CHECK_EQUAL_COLLECTIONS(actual.begin(), actual.end(), expected.begin(), expected.end());
}
} // namespace

BOOST_FIXTURE_TEST_SUITE(GemsWeeklyDataSuite, WeeklyDataFixture)

BOOST_AUTO_TEST_CASE(captures_distinct_sources_and_keeps_values_after_solver_destruction)
{
    using enum ComponentValueSource;
    const ComponentValueBinding solution{"discharge", VARIABLE_SOLUTION};
    const ComponentValueBinding lower{"discharge", VARIABLE_LOWER_BOUND};
    const ComponentValueBinding upper{"discharge", VARIABLE_UPPER_BOUND};
    const ComponentValueBinding investment{"investment", VARIABLE_UPPER_BOUND};
    const std::vector components{storage("A", "1"), storage("B", "2")};
    GemsWeeklyData week(&inputData, scenarios, context, 2);
    {
        MpsolverImpl::OrtoolsLinearProblem problem(false, "highs");
        OptimEntityContainer entities(problem);
        entities.addFromSystemComponents(components);
        for (const auto& component: components)
        {
            ComponentFiller filler(component,
                                   &inputData,
                                   entities,
                                   scenarios,
                                   Solver::Config::Location::SUBPROBLEMS);
            filler.addVariables(context);
            filler.addObjectives(context);
        }
        problem.setMinimization();
        BOOST_REQUIRE(problem.solve(false)->getStatus() == Api::MipStatus::OPTIMAL);

        const auto& first = components[0];
        const auto& second = components[1];
        week.capture(entities, first, solution);
        week.capture(entities, first, lower);
        week.capture(entities, first, upper);
        week.capture(entities, first, investment);
        week.capture(entities, second, lower);

        // Re-requesting a binding preserves the snapshot, even if its source changes.
        entities.getComponentVariable(first, 0, 2).front()->setUb(8.);
        week.capture(entities, first, upper);
    }
    checkValues(week.values(components[0], solution), {9., 10.});
    checkValues(week.values(components[0], lower), {1., 1.});
    checkValues(week.values(components[0], upper), {9., 10.});
    checkValues(week.values(components[1], lower), {2., 2.});
    checkValues(week.values(components[0], investment), {2., 2.});
    BOOST_CHECK_EQUAL(week.scalar(components[0], investment), 2.);
    BOOST_CHECK_THROW(std::ignore = week.values(components[1], upper), GemsWeeklyDataError);
}

BOOST_AUTO_TEST_CASE(evaluates_parameters_using_the_solved_week_and_scenario)
{
    const auto component = storage("A", "1");
    const GemsWeeklyData week(&inputData, scenarios, context, 2);

    BOOST_CHECK_EQUAL(week.firstGlobalTimeStep(), 2U);
    BOOST_CHECK_EQUAL(week.scalar(component, {"fixed"}), 1.);
    BOOST_CHECK_EQUAL(week.scalar(component, {"by_scenario"}), 12.);
    BOOST_CHECK_EQUAL(week.scalar(component, {"capacity"}), 9.);
    checkValues(week.values(component, {"fixed"}), {1., 1.});
    checkValues(week.values(component, {"by_scenario"}), {12., 12.});
    checkValues(week.values(component, {"by_hour"}), {5., 6.});
    checkValues(week.values(component, {"capacity"}), {9., 10.});
}

BOOST_AUTO_TEST_SUITE_END()

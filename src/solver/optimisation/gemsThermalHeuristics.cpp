// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#include "antares/solver/optimisation/gemsThermalHeuristics.h"

#include <algorithm>
#include <cmath>
#include <fmt/format.h>
#include <limits>
#include <span>
#include <stdexcept>
#include <variant>

#include <antares/logs/logs.h>
#include <antares/modeler-optimisation-container/EvaluationContext.h>
#include <antares/modeler-optimisation-container/OptimEntityContainer.h>
#include <antares/solver/modeler/ModelerData.h>
#include <antares/study/system-model-base/variabilityType.h>
#include <antares/utils/utils.h>
#include "antares/solver/optimisation/thermalHeuristicsCore.h"

using namespace Antares::ModelerStudy::SystemModel;

namespace Antares::Optimization
{

namespace
{
constexpr double ZERO_PMIN = 1.e-2;

unsigned variableIndex(const Component& component, const std::string& variableId)
{
    const auto& variables = component.getModel()->Variables();
    const auto it = std::ranges::find(variables, variableId, &Variable::Id);
    if (it == variables.end())
    {
        throw GemsHeuristicError(
          fmt::format("Component '{}': no variable '{}' in the model", component.Id(), variableId));
    }
    return static_cast<unsigned>(std::distance(variables.begin(), it));
}

template<class State>
auto* capturedValues(State& state, HeuristicInputSource source)
{
    using Values = decltype(&state.solutions);
    switch (source)
    {
    case HeuristicInputSource::VARIABLE_SOLUTION:
        return &state.solutions;
    case HeuristicInputSource::VARIABLE_LOWER_BOUND:
        return &state.lowerBounds;
    case HeuristicInputSource::VARIABLE_UPPER_BOUND:
        return &state.upperBounds;
    case HeuristicInputSource::PARAMETER:
    default:
        return static_cast<Values>(nullptr);
    }
}

double readVariable(const LinearProblem::Api::IMipVariable& variable, HeuristicInputSource source)
{
    switch (source)
    {
    case HeuristicInputSource::VARIABLE_LOWER_BOUND:
        return variable.getLb();
    case HeuristicInputSource::VARIABLE_UPPER_BOUND:
        return variable.getUb();
    default:
        return variable.solutionValue();
    }
}

/// Week values of a variable used as heuristic input, captured after the first optimisation
const std::vector<double>& capturedInput(const GemsHeuristicsState& state,
                                         const Component& component,
                                         const HeuristicInput& input)
{
    const auto* values = capturedValues(state, input.source);
    const auto it = values->find({component.Id(), input.id});
    if (it == values->end())
    {
        throw GemsHeuristicError(
          fmt::format("Component '{}': value of variable '{}' from the first optimisation is not "
                      "available for heuristic input '{}'",
                      component.Id(),
                      input.id,
                      toString(input.element)));
    }
    return it->second;
}

/// Context to evaluate the parameters of a component
LinearProblem::EvaluationContext parameterContext(const Solver::ModelerData& modelerData,
                                                  const Component& component)
{
    return LinearProblem::EvaluationContext(&component,
                                            modelerData.dataSeries.get(),
                                            &modelerData.scenarioGroupRepository.scenario(
                                              component.getScenarioGroupId()));
}

/// Values of a heuristic input over the week (a constant input is repeated at each time step)
std::vector<double> inputValues(const GemsHeuristicsState& state,
                                const Solver::ModelerData& modelerData,
                                const Component& component,
                                const HeuristicInput& input,
                                unsigned year)
{
    if (input.source != HeuristicInputSource::PARAMETER)
    {
        return capturedInput(state, component, input);
    }

    const auto context = parameterContext(modelerData, component);
    const auto parameter = context.getParameter(input.id);
    if (LinearProblem::isConstant(parameter.type))
    {
        return std::vector<double>(state.nbTimeSteps,
                                   LinearProblem::parameterValueToDouble(input.id,
                                                                         parameter.value));
    }
    if (parameter.type == LinearProblem::VariabilityType::VARYING_IN_SCENARIO_ONLY)
    {
        return std::vector<double>(state.nbTimeSteps, context.getParameterValue(input.id, year, 0));
    }
    // The week in one call (the horizon is checked by resetGemsHeuristicsState)
    const auto values = context.getParameterValue(input.id,
                                                  year,
                                                  state.firstGlobalTimeStep,
                                                  state.firstGlobalTimeStep + state.nbTimeSteps
                                                    - 1);
    return {values.begin(), values.end()};
}

/// Value of a scalar heuristic input (min/max power per unit, durations): its value at the first
/// time step of the week, read without building the week values
double scalarInputValue(const GemsHeuristicsState& state,
                        const Solver::ModelerData& modelerData,
                        const Component& component,
                        const HeuristicInput& input,
                        unsigned year)
{
    if (input.source != HeuristicInputSource::PARAMETER)
    {
        return capturedInput(state, component, input).front();
    }

    const auto context = parameterContext(modelerData, component);
    const auto parameter = context.getParameter(input.id);
    if (LinearProblem::isConstant(parameter.type))
    {
        return LinearProblem::parameterValueToDouble(input.id, parameter.value);
    }
    if (parameter.type == LinearProblem::VariabilityType::VARYING_IN_SCENARIO_ONLY)
    {
        return context.getParameterValue(input.id, year, 0);
    }
    return context.getParameterValue(input.id, year, state.firstGlobalTimeStep);
}

/// ceil(value) as a number of units. The heuristics work on int: a value that cannot be
/// represented (infinite bound, NaN, too large) is an error
int checkedCeilToInt(double value, const Component& component, HeuristicElement element)
{
    const double rounded = Antares::Utils::ceil(value);
    if (!std::isfinite(rounded) || rounded < static_cast<double>(std::numeric_limits<int>::min())
        || rounded > static_cast<double>(std::numeric_limits<int>::max()))
    {
        throw GemsHeuristicError(
          fmt::format("Component '{}': value {} of heuristic input '{}' cannot be converted to a "
                      "number of units",
                      component.Id(),
                      value,
                      toString(element)));
    }
    return static_cast<int>(rounded);
}

/// Duration in time steps, bounded to [1, nbTimeSteps] as the legacy durations. The bounds are
/// applied before the conversion to int, and nbTimeSteps is checked by resetGemsHeuristicsState
int toDuration(double value,
               unsigned nbTimeSteps,
               const Component& component,
               HeuristicElement element)
{
    if (!std::isfinite(value))
    {
        throw GemsHeuristicError(fmt::format("Component '{}': value {} of heuristic input '{}' is "
                                             "not a valid duration",
                                             component.Id(),
                                             value,
                                             toString(element)));
    }
    return static_cast<int>(std::clamp(std::round(value), 1.0, static_cast<double>(nbTimeSteps)));
}

void setOutput(GemsHeuristicsState& state,
               const Component& component,
               const HeuristicOutput& output,
               std::vector<double> values)
{
    if (output.target == HeuristicOutputTarget::VARIABLE_LOWER_BOUND)
    {
        state.boundOverrides.setLowerBounds(component.Id(), output.id, std::move(values));
    }
    else
    {
        state.boundOverrides.setUpperBounds(component.Id(), output.id, std::move(values));
    }
}

/// Legacy OPT_CalculerLesPminThermiquesEnFonctionDeMUTetMDT, applied to a GEMS component
void runHeuristic(GemsHeuristicsState& state,
                  const Solver::ModelerData& modelerData,
                  const Component& component,
                  const FastHeuristic& heuristic,
                  unsigned year)
{
    auto input = [&state, &modelerData, &component, year](const HeuristicInput& binding)
    { return inputValues(state, modelerData, component, binding, year); };
    auto scalar = [&state, &modelerData, &component, year](const HeuristicInput& binding)
    { return scalarInputValue(state, modelerData, component, binding, year); };

    const auto production = input(heuristic.generationPower);
    const auto clusterMaxGeneration = input(heuristic.clusterMaxGeneration);
    const double minPowerPerUnit = scalar(heuristic.minPowerPerUnit);
    const double maxPowerPerUnit = scalar(heuristic.maxPowerPerUnit);

    if (std::fabs(minPowerPerUnit) < ZERO_PMIN)
    {
        return;
    }

    const int minUpDownDuration = std::max(toDuration(scalar(heuristic.minUpDuration),
                                                      state.nbTimeSteps,
                                                      component,
                                                      HeuristicElement::MIN_UP_DURATION),
                                           toDuration(scalar(heuristic.minDownDuration),
                                                      state.nbTimeSteps,
                                                      component,
                                                      HeuristicElement::MIN_DOWN_DURATION));

    // The legacy guide computes ceil(production / maxPowerPerUnit) as an int
    for (const double power: production)
    {
        checkedCeilToInt(maxPowerPerUnit > ZERO_PMIN ? power / maxPowerPerUnit : power,
                         component,
                         HeuristicElement::GENERATION_POWER);
    }

    const int nbTimeSteps = static_cast<int>(state.nbTimeSteps);
    std::vector<int> guide(state.nbTimeSteps);
    std::vector<int> numberOfUnits(state.nbTimeSteps);
    OPT_CalculerLaCourbeGuideDuNombreDeGroupes(
      nbTimeSteps,
      [&production](int t) { return production[static_cast<std::size_t>(t)]; },
      maxPowerPerUnit,
      guide);
    if (!OPT_CalculerLeNombreDeGroupesParBlocsDeMUTetMDT(nbTimeSteps,
                                                         minUpDownDuration,
                                                         guide,
                                                         numberOfUnits))
    {
        return;
    }

    std::vector<double> minimumGeneration(state.nbTimeSteps);
    for (std::size_t t = 0; t < minimumGeneration.size(); ++t)
    {
        minimumGeneration[t] = std::min(minPowerPerUnit * numberOfUnits[t],
                                        clusterMaxGeneration[t]);
    }
    setOutput(state, component, heuristic.minimumGenerationPower, std::move(minimumGeneration));
}

/// Legacy OPT_AjusterLeNombreMinDeGroupesDemarresCoutsDeDemarrage, applied to a GEMS component.
/// The variables of the component are always relaxed, so the auxiliary linear problem is always
/// solved.
void runHeuristic(GemsHeuristicsState& state,
                  const Solver::ModelerData& modelerData,
                  const Component& component,
                  const AccurateHeuristic& heuristic,
                  unsigned year)
{
    auto input = [&state, &modelerData, &component, year](const HeuristicInput& binding)
    { return inputValues(state, modelerData, component, binding, year); };
    auto scalar = [&state, &modelerData, &component, year](const HeuristicInput& binding)
    { return scalarInputValue(state, modelerData, component, binding, year); };

    const auto numUnitsOn = input(heuristic.numUnitsOnOpt);
    const auto numUnitsMax = input(heuristic.numUnitsMax);
    const int minUpDuration = toDuration(scalar(heuristic.minUpDuration),
                                         state.nbTimeSteps,
                                         component,
                                         HeuristicElement::MIN_UP_DURATION);
    const int minDownDuration = toDuration(scalar(heuristic.minDownDuration),
                                           state.nbTimeSteps,
                                           component,
                                           HeuristicElement::MIN_DOWN_DURATION);

    std::vector<int> minNumUnits(state.nbTimeSteps);
    std::vector<int> maxNumUnits(state.nbTimeSteps);
    for (std::size_t t = 0; t < minNumUnits.size(); ++t)
    {
        minNumUnits[t] = checkedCeilToInt(numUnitsOn[t],
                                          component,
                                          HeuristicElement::NUM_UNITS_ON_OPT);
        maxNumUnits[t] = std::max(checkedCeilToInt(numUnitsMax[t],
                                                   component,
                                                   HeuristicElement::NUM_UNITS_MAX),
                                  minNumUnits[t]);
    }

    OPT_ResoudreLePbLineaireDuNombreMinDeGroupesEnMarche(minNumUnits,
                                                         maxNumUnits,
                                                         minUpDuration,
                                                         minDownDuration,
                                                         static_cast<int>(state.nbTimeSteps));

    setOutput(state,
              component,
              heuristic.minimumNumUnitsOn,
              std::vector<double>(minNumUnits.begin(), minNumUnits.end()));
}

/// Stores the values of a variable used as heuristic input, read after the first optimisation
void captureInput(GemsHeuristicsState& state,
                  const LinearProblem::OptimEntityContainer& optimEntityContainer,
                  const LinearProblem::Api::FillContext& fillContext,
                  const Component& component,
                  const HeuristicInput& input)
{
    auto* values = capturedValues(state, input.source);
    if (!values)
    {
        return;
    }
    const auto index = variableIndex(component, input.id);
    const bool timeDependent = component.getModel()->Variables()[index].isTimeDependent();
    const std::size_t nbVariables = timeDependent ? fillContext.getLocalNumberOfTimeSteps() : 1;
    const auto variables = optimEntityContainer.getComponentVariable(component, index, nbVariables);

    auto& weekValues = (*values)[{component.Id(), input.id}];
    weekValues.resize(state.nbTimeSteps, 0.);
    // Only the time steps of this problem are written (e.g. one day in daily optimisation): the
    // value of a variable that is not time-dependent is repeated over these time steps only
    for (std::size_t t = 0; t < fillContext.getLocalNumberOfTimeSteps(); ++t)
    {
        const auto globalTimeStep = fillContext.getGlobalFirstTimeStep() + t;
        if (globalTimeStep < state.firstGlobalTimeStep)
        {
            continue;
        }
        const auto weekTimeStep = globalTimeStep - state.firstGlobalTimeStep;
        if (weekTimeStep < weekValues.size())
        {
            weekValues[weekTimeStep] = readVariable(*variables[timeDependent ? t : 0],
                                                    input.source);
        }
    }
}
} // namespace

void resetGemsHeuristicsState(GemsHeuristicsState& state,
                              unsigned firstGlobalTimeStep,
                              unsigned nbTimeSteps)
{
    // The heuristics work on int numbers of time steps, and the last time step of the week must be
    // representable
    if (nbTimeSteps == 0 || nbTimeSteps > static_cast<unsigned>(std::numeric_limits<int>::max())
        || nbTimeSteps - 1 > std::numeric_limits<unsigned>::max() - firstGlobalTimeStep)
    {
        throw GemsHeuristicError(
          fmt::format("Invalid number of time steps for the GEMS heuristics: {}", nbTimeSteps));
    }
    state.firstGlobalTimeStep = firstGlobalTimeStep;
    state.nbTimeSteps = nbTimeSteps;
    state.solutions.clear();
    state.lowerBounds.clear();
    state.upperBounds.clear();
    state.boundOverrides.reset(firstGlobalTimeStep);
}

void captureGemsHeuristicInputs(GemsHeuristicsState& state,
                                const Solver::ModelerData& modelerData,
                                const LinearProblem::OptimEntityContainer& optimEntityContainer,
                                const LinearProblem::Api::FillContext& fillContext)
{
    if (!modelerData.system)
    {
        return;
    }
    for (const auto& component: modelerData.system->Components())
    {
        const auto* heuristic = component.heuristic();
        if (!heuristic)
        {
            continue;
        }

        std::visit(
          [&state, &optimEntityContainer, &fillContext, &component](const auto& bindings)
          {
              for (const HeuristicInput& input: heuristicInputs(bindings))
              {
                  captureInput(state, optimEntityContainer, fillContext, component, input);
              }
          },
          *heuristic);
    }
}

void runGemsThermalHeuristics(GemsHeuristicsState& state,
                              const Solver::ModelerData& modelerData,
                              unsigned year)
{
    if (!modelerData.system)
    {
        return;
    }
    for (const auto& component: modelerData.system->Components())
    {
        const auto* heuristic = component.heuristic();
        if (!heuristic)
        {
            continue;
        }

        std::visit([&state, &modelerData, &component, year](const auto& bindings)
                   { runHeuristic(state, modelerData, component, bindings, year); },
                   *heuristic);
    }
}

} // namespace Antares::Optimization

// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#include "antares/solver/optimisation/gemsThermalHeuristics.h"

#include <algorithm>
#include <cmath>
#include <fmt/format.h>
#include <functional>
#include <limits>
#include <stdexcept>
#include <type_traits>
#include <variant>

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
} // namespace

/// Week values of a variable used as heuristic input, captured after the first optimisation
const std::vector<double>& GemsHeuristicSession::capturedInput(const Component& component,
                                                               const HeuristicInput& input) const
{
    const auto* values = capturedValues(values_, input.source);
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
static LinearProblem::EvaluationContext parameterContext(const Solver::ModelerData& modelerData,
                                                         const Component& component)
{
    return LinearProblem::EvaluationContext(&component,
                                            modelerData.dataSeries.get(),
                                            &modelerData.scenarioGroupRepository.scenario(
                                              component.getScenarioGroupId()));
}

/// Values of a heuristic input over the week (a constant input is repeated at each time step)
std::vector<double> GemsHeuristicSession::inputValues(const Component& component,
                                                      const HeuristicInput& input) const
{
    if (input.source != HeuristicInputSource::PARAMETER)
    {
        return capturedInput(component, input);
    }

    const auto context = parameterContext(modelerData_, component);
    const auto parameter = context.getParameter(input.id);
    if (LinearProblem::isConstant(parameter.type))
    {
        return std::vector<double>(nbTimeSteps_,
                                   LinearProblem::parameterValueToDouble(input.id,
                                                                         parameter.value));
    }
    if (parameter.type == LinearProblem::VariabilityType::VARYING_IN_SCENARIO_ONLY)
    {
        return std::vector<double>(nbTimeSteps_, context.getParameterValue(input.id, year_, 0));
    }
    const auto values = context.getParameterValue(input.id,
                                                  year_,
                                                  firstGlobalTimeStep_,
                                                  firstGlobalTimeStep_ + (nbTimeSteps_ - 1));
    return {values.begin(), values.end()};
}

/// Value of a scalar heuristic input (min/max power per unit, durations): its value at the first
/// time step of the week, read without building the week values
double GemsHeuristicSession::scalarInputValue(const Component& component,
                                              const HeuristicInput& input) const
{
    if (input.source != HeuristicInputSource::PARAMETER)
    {
        return capturedInput(component, input).front();
    }

    const auto context = parameterContext(modelerData_, component);
    const auto parameter = context.getParameter(input.id);
    if (LinearProblem::isConstant(parameter.type))
    {
        return LinearProblem::parameterValueToDouble(input.id, parameter.value);
    }
    if (parameter.type == LinearProblem::VariabilityType::VARYING_IN_SCENARIO_ONLY)
    {
        return context.getParameterValue(input.id, year_, 0);
    }
    return context.getParameterValue(input.id, year_, firstGlobalTimeStep_);
}

namespace
{
/// ceil(value) as a number of units. The heuristics work on int: a value that cannot be
/// represented (infinite bound, NaN, too large) is an error
int checkedCeilToInt(double value, const Component& component, HeuristicElement element)
{
    const double rounded = Antares::Utils::ceil(value);
    if (!std::isfinite(rounded) || value < 0.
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

/// Duration in time steps, bounded to [1, nbTimeSteps] before conversion as in legacy.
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

void setOutput(LinearProblem::VariableBoundOverrides& overrides,
               const Component& component,
               const HeuristicOutput& output,
               std::vector<double> values)
{
    if (output.target == HeuristicOutputTarget::VARIABLE_LOWER_BOUND)
    {
        overrides.setLowerBounds(component.Id(), output.id, std::move(values));
    }
    else
    {
        overrides.setUpperBounds(component.Id(), output.id, std::move(values));
    }
}
} // namespace

/// Legacy OPT_CalculerLesPminThermiquesEnFonctionDeMUTetMDT, applied to a GEMS component
void GemsHeuristicSession::runHeuristic(LinearProblem::VariableBoundOverrides& overrides,
                                        const Component& component,
                                        const FastHeuristic& heuristic) const
{
    const auto scalar = [this, &component](const HeuristicInput& input)
    { return scalarInputValue(component, input); };
    const double minPowerPerUnit = scalar(heuristic.minPowerPerUnit);
    const double maxPowerPerUnit = scalar(heuristic.maxPowerPerUnit);

    if (!std::isfinite(minPowerPerUnit) || minPowerPerUnit < 0. || !std::isfinite(maxPowerPerUnit)
        || maxPowerPerUnit < 0.)
    {
        throw GemsHeuristicError(
          fmt::format("Component '{}': invalid power per unit", component.Id()));
    }

    if (std::fabs(minPowerPerUnit) < ZERO_PMIN)
    {
        return;
    }

    const auto production = inputValues(component, heuristic.generationPower);
    const auto clusterMaxGeneration = inputValues(component, heuristic.clusterMaxGeneration);
    const int minUpDownDuration = std::max(toDuration(scalar(heuristic.minUpDuration),
                                                      nbTimeSteps_,
                                                      component,
                                                      HeuristicElement::MIN_UP_DURATION),
                                           toDuration(scalar(heuristic.minDownDuration),
                                                      nbTimeSteps_,
                                                      component,
                                                      HeuristicElement::MIN_DOWN_DURATION));

    const int nbTimeSteps = static_cast<int>(nbTimeSteps_);
    std::vector<int> guide(nbTimeSteps_);
    try
    {
        OPT_CalculerLaCourbeGuideDuNombreDeGroupes(
          nbTimeSteps,
          [&production](int t)
          {
              const auto power = production[t];
              if (power <= -ZERO_PMIN)
              {
                  throw std::invalid_argument("negative generation at time step "
                                              + std::to_string(t));
              }
              return power;
          },
          maxPowerPerUnit,
          guide);
    }
    catch (const std::invalid_argument& error)
    {
        throw GemsHeuristicError(
          fmt::format("Component '{}': heuristic input 'generation_power': {}",
                      component.Id(),
                      error.what()));
    }
    const auto numberOfUnits = computeFullBlockSchedule(guide, minUpDownDuration);

    std::vector<double> minimumGeneration(nbTimeSteps_);
    for (std::size_t t = 0; t < minimumGeneration.size(); ++t)
    {
        const double available = clusterMaxGeneration[t];
        const double minimum = minPowerPerUnit * numberOfUnits[t];
        if (!std::isfinite(available) || available < 0. || !std::isfinite(minimum))
        {
            throw GemsHeuristicError(fmt::format(
              "Component '{}': invalid fast heuristic generation bounds at time step {} "
              "(cluster_max_generation: {}, computed minimum: {})",
              component.Id(),
              firstGlobalTimeStep_ + t,
              available,
              minimum));
        }
        minimumGeneration[t] = std::min(minimum, available);
    }
    setOutput(overrides, component, heuristic.minimumGenerationPower, std::move(minimumGeneration));
}

/// Legacy OPT_AjusterLeNombreMinDeGroupesDemarresCoutsDeDemarrage, applied to a GEMS component.
/// The variables of the component are always relaxed, so the auxiliary linear problem is always
/// solved.
void GemsHeuristicSession::runHeuristic(LinearProblem::VariableBoundOverrides& overrides,
                                        const Component& component,
                                        const AccurateHeuristic& heuristic) const
{
    const auto scalar = [this, &component](const HeuristicInput& input)
    { return scalarInputValue(component, input); };

    const auto numUnitsOn = inputValues(component, heuristic.numUnitsOnOpt);
    const auto numUnitsMax = inputValues(component, heuristic.numUnitsMax);
    const auto& output = heuristic.minimumNumUnitsOn;
    const HeuristicInput targetUpperBound{HeuristicElement::MINIMUM_NUM_UNITS_ON,
                                          output.id,
                                          HeuristicInputSource::VARIABLE_UPPER_BOUND};
    const auto& hardUpper = capturedInput(component, targetUpperBound);
    const int minUpDuration = toDuration(scalar(heuristic.minUpDuration),
                                         nbTimeSteps_,
                                         component,
                                         HeuristicElement::MIN_UP_DURATION);
    const int minDownDuration = toDuration(scalar(heuristic.minDownDuration),
                                           nbTimeSteps_,
                                           component,
                                           HeuristicElement::MIN_DOWN_DURATION);

    std::vector<int> minNumUnits(nbTimeSteps_);
    std::vector<int> maxNumUnits(nbTimeSteps_);
    for (std::size_t t = 0; t < minNumUnits.size(); ++t)
    {
        const double unitsOn = numUnitsOn[t] < 0. && numUnitsOn[t] > -1e-6 ? 0. : numUnitsOn[t];
        minNumUnits[t] = checkedCeilToInt(unitsOn, component, HeuristicElement::NUM_UNITS_ON_OPT);
        const int available = checkedCeilToInt(numUnitsMax[t],
                                               component,
                                               HeuristicElement::NUM_UNITS_MAX);
        const auto upper = std::min(static_cast<double>(available), std::floor(hardUpper[t]));
        if (std::isnan(hardUpper[t]) || upper < minNumUnits[t])
        {
            throw GemsHeuristicError(
              fmt::format("Component '{}': heuristic minimum {} for '{}' exceeds the available "
                          "whole units ({}) at time step {}",
                          component.Id(),
                          minNumUnits[t],
                          output.id,
                          upper,
                          firstGlobalTimeStep_ + t));
        }
        maxNumUnits[t] = static_cast<int>(upper);
    }

    if (!OPT_ResoudreLePbLineaireDuNombreMinDeGroupesEnMarche(minNumUnits,
                                                              maxNumUnits,
                                                              minUpDuration,
                                                              minDownDuration,
                                                              static_cast<int>(nbTimeSteps_))
        || !std::ranges::equal(minNumUnits, maxNumUnits, std::less_equal{}))
    {
        throw GemsHeuristicError(
          fmt::format("Component '{}': no valid accurate heuristic schedule", component.Id()));
    }

    setOutput(overrides, component, output, {minNumUnits.begin(), minNumUnits.end()});
}

/// Stores the values of a variable used as heuristic input, read after the first optimisation
void GemsHeuristicSession::captureInput(const LinearProblem::OptimEntityContainer& entities,
                                        const Component& component,
                                        const HeuristicInput& input)
{
    auto* values = capturedValues(values_, input.source);
    if (!values)
    {
        return;
    }
    auto [it, inserted] = values->try_emplace({component.Id(), input.id});
    if (!inserted)
    {
        return;
    }
    const auto index = variableIndex(component, input.id);
    const bool timeDependent = component.getModel()->Variables()[index].isTimeDependent();
    const auto variables = entities.getComponentVariable(component,
                                                         index,
                                                         timeDependent ? nbTimeSteps_ : 1);
    auto& weekValues = it->second;
    weekValues.reserve(nbTimeSteps_);
    for (unsigned t = 0; t < nbTimeSteps_; ++t)
    {
        weekValues.push_back(readVariable(*variables[timeDependent ? t : 0], input.source));
    }
}

GemsHeuristicSession::GemsHeuristicSession(const Solver::ModelerData& modelerData,
                                           const LinearProblem::OptimEntityContainer& entities,
                                           const LinearProblem::Api::FillContext& context,
                                           unsigned nbTimeSteps):
    modelerData_(modelerData),
    firstGlobalTimeStep_(context.getGlobalFirstTimeStep()),
    nbTimeSteps_(nbTimeSteps),
    year_(context.getYear())
{
    // The heuristics work on int numbers of time steps, and the last time step of the week must be
    // representable
    if (nbTimeSteps == 0 || nbTimeSteps > static_cast<unsigned>(std::numeric_limits<int>::max())
        || nbTimeSteps - 1 > std::numeric_limits<unsigned>::max() - firstGlobalTimeStep_)
    {
        throw GemsHeuristicError(
          fmt::format("Invalid number of time steps for the GEMS heuristics: {}", nbTimeSteps));
    }
    if (context.getLocalNumberOfTimeSteps() != nbTimeSteps
        || context.getGlobalLastTimeStep() != firstGlobalTimeStep_ + (nbTimeSteps - 1))
    {
        throw GemsHeuristicError("First optimisation does not cover the full GEMS heuristic week");
    }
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
          [this, &entities, &component](const auto& bindings)
          {
              for (const HeuristicInput& input: heuristicInputs(bindings))
              {
                  captureInput(entities, component, input);
              }
              if constexpr (std::is_same_v<std::decay_t<decltype(bindings)>, AccurateHeuristic>)
              {
                  captureInput(entities,
                               component,
                               {HeuristicElement::MINIMUM_NUM_UNITS_ON,
                                bindings.minimumNumUnitsOn.id,
                                HeuristicInputSource::VARIABLE_UPPER_BOUND});
              }
          },
          *heuristic);
    }
}

LinearProblem::VariableBoundOverrides GemsHeuristicSession::computeOverrides() const
{
    LinearProblem::VariableBoundOverrides overrides;
    overrides.reset(firstGlobalTimeStep_);
    if (!modelerData_.system)
    {
        return overrides;
    }
    for (const auto& component: modelerData_.system->Components())
    {
        const auto* heuristic = component.heuristic();
        if (!heuristic)
        {
            continue;
        }

        std::visit([this, &overrides, &component](const auto& bindings)
                   { runHeuristic(overrides, component, bindings); },
                   *heuristic);
    }
    return overrides;
}

} // namespace Antares::Optimization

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
#include <vector>

#include <antares/solver/modeler/ModelerData.h>
#include <antares/utils/utils.h>
#include "antares/solver/optimisation/thermalHeuristicsCore.h"

using namespace Antares::ModelerStudy::SystemModel;

namespace Antares::Optimization
{

namespace
{
constexpr double ZERO_PMIN = 1.e-2;

ComponentValueBinding targetUpperBound(const AccurateHeuristic& heuristic)
{
    return {heuristic.minimumNumUnitsOn.id, ComponentValueSource::VARIABLE_UPPER_BOUND};
}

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
               std::vector<double> values,
               std::size_t expectedTimeSteps)
{
    if (values.size() != expectedTimeSteps)
    {
        throw GemsHeuristicError(fmt::format("Component '{}': heuristic output '{}' has {} values; "
                                             "expected {} time steps",
                                             component.Id(),
                                             toString(output.element),
                                             values.size(),
                                             expectedTimeSteps));
    }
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
    { return data_.scalar(component, input.binding); };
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

    const auto production = data_.values(component, heuristic.generationPower.binding);
    const auto clusterMaxGeneration = data_.values(component,
                                                   heuristic.clusterMaxGeneration.binding);
    const auto timeSteps = data_.timeSteps();
    const int minUpDownDuration = std::max(toDuration(scalar(heuristic.minUpDuration),
                                                      timeSteps,
                                                      component,
                                                      HeuristicElement::MIN_UP_DURATION),
                                           toDuration(scalar(heuristic.minDownDuration),
                                                      timeSteps,
                                                      component,
                                                      HeuristicElement::MIN_DOWN_DURATION));

    std::vector<int> guide(timeSteps);
    for (std::size_t t = 0; t < guide.size(); ++t)
    {
        const double power = production[t];
        if (std::fabs(power) < ZERO_PMIN)
        {
            continue;
        }
        const double units = maxPowerPerUnit > ZERO_PMIN ? power / maxPowerPerUnit : power;
        guide[t] = checkedCeilToInt(units, component, HeuristicElement::GENERATION_POWER);
    }
    const auto numberOfUnits = computeFullBlockSchedule(guide, minUpDownDuration);

    std::vector<double> minimumGeneration(timeSteps);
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
              data_.firstGlobalTimeStep() + t,
              available,
              minimum));
        }
        minimumGeneration[t] = std::min(minimum, available);
    }
    setOutput(overrides,
              component,
              heuristic.minimumGenerationPower,
              std::move(minimumGeneration),
              timeSteps);
}

/// Legacy OPT_AjusterLeNombreMinDeGroupesDemarresCoutsDeDemarrage, applied to a GEMS component.
/// The variables of the component are always relaxed, so the auxiliary linear problem is always
/// solved.
void GemsHeuristicSession::runHeuristic(LinearProblem::VariableBoundOverrides& overrides,
                                        const Component& component,
                                        const AccurateHeuristic& heuristic) const
{
    const auto scalar = [this, &component](const HeuristicInput& input)
    { return data_.scalar(component, input.binding); };

    const auto numUnitsOn = data_.values(component, heuristic.numUnitsOnOpt.binding);
    const auto numUnitsMax = data_.values(component, heuristic.numUnitsMax.binding);
    const auto& output = heuristic.minimumNumUnitsOn;
    const auto hardUpper = data_.values(component, targetUpperBound(heuristic));
    const auto timeSteps = data_.timeSteps();
    const int minUpDuration = toDuration(scalar(heuristic.minUpDuration),
                                         timeSteps,
                                         component,
                                         HeuristicElement::MIN_UP_DURATION);
    const int minDownDuration = toDuration(scalar(heuristic.minDownDuration),
                                           timeSteps,
                                           component,
                                           HeuristicElement::MIN_DOWN_DURATION);

    std::vector<int> minNumUnits(timeSteps);
    std::vector<int> maxNumUnits(timeSteps);
    for (std::size_t t = 0; t < minNumUnits.size(); ++t)
    {
        const double unitsOn = numUnitsOn[t] < 0. && numUnitsOn[t] > -1e-6 ? 0. : numUnitsOn[t];
        minNumUnits[t] = checkedCeilToInt(unitsOn, component, HeuristicElement::NUM_UNITS_ON_OPT);
        const int available = checkedCeilToInt(numUnitsMax[t],
                                               component,
                                               HeuristicElement::NUM_UNITS_MAX);
        const auto upper = std::min(static_cast<double>(available),
                                    Antares::Utils::floor(hardUpper[t]));
        if (std::isnan(hardUpper[t]) || hardUpper[t] < 0. || upper < minNumUnits[t])
        {
            throw GemsHeuristicError(
              fmt::format("Component '{}': heuristic minimum {} for '{}' exceeds the available "
                          "whole units ({}) at time step {}",
                          component.Id(),
                          minNumUnits[t],
                          output.id,
                          upper,
                          data_.firstGlobalTimeStep() + t));
        }
        maxNumUnits[t] = static_cast<int>(upper);
    }

    if (!OPT_ResoudreLePbLineaireDuNombreMinDeGroupesEnMarche(minNumUnits,
                                                              maxNumUnits,
                                                              minUpDuration,
                                                              minDownDuration,
                                                              static_cast<int>(timeSteps))
        || !std::ranges::equal(minNumUnits, maxNumUnits, std::less_equal{}))
    {
        throw GemsHeuristicError(
          fmt::format("Component '{}': no valid accurate heuristic schedule", component.Id()));
    }

    std::vector<double> commitment(minNumUnits.begin(), minNumUnits.end());
    if (output.target == HeuristicOutputTarget::VARIABLE_LOWER_BOUND)
    {
        for (std::size_t t = 0; t < commitment.size(); ++t)
        {
            // A cap rounded up for the auxiliary problem still applies as authored in pass two.
            commitment[t] = std::min(commitment[t], hardUpper[t]);
        }
    }
    setOutput(overrides, component, output, std::move(commitment), timeSteps);
}

GemsHeuristicSession::GemsHeuristicSession(const Solver::ModelerData& modelerData,
                                           const LinearProblem::OptimEntityContainer& entities,
                                           const LinearProblem::Api::FillContext& context,
                                           unsigned nbTimeSteps)

try : modelerData_(modelerData),
  data_(modelerData.dataSeries.get(), modelerData.scenarioGroupRepository, context, nbTimeSteps)
{
    if (nbTimeSteps > static_cast<unsigned>(std::numeric_limits<int>::max()))
    {
        throw GemsHeuristicError(
          fmt::format("Invalid number of time steps for the GEMS heuristics: {}", nbTimeSteps));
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
                  data_.capture(entities, component, input.binding);
              }
              if constexpr (std::is_same_v<std::decay_t<decltype(bindings)>, AccurateHeuristic>)
              {
                  data_.capture(entities, component, targetUpperBound(bindings));
              }
          },
          *heuristic);
    }
}

catch (const LinearProblem::GemsWeeklyDataError& error)
{
    throw GemsHeuristicError(error.what());
}

LinearProblem::VariableBoundOverrides GemsHeuristicSession::computeOverrides() const
try
{
    LinearProblem::VariableBoundOverrides overrides;
    overrides.reset(data_.firstGlobalTimeStep());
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
catch (const LinearProblem::GemsWeeklyDataError& error)
{
    throw GemsHeuristicError(error.what());
}

} // namespace Antares::Optimization

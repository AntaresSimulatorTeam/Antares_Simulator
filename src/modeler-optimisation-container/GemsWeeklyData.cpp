// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#include "antares/modeler-optimisation-container/GemsWeeklyData.h"

#include <algorithm>
#include <limits>

#include <antares/modeler-optimisation-container/EvaluationContext.h>
#include <antares/modeler-optimisation-container/OptimEntityContainer.h>
#include <antares/modeler-optimisation-container/scenarioGroupRepo.h>
#include <antares/optimisation/linear-problem-api/ILinearProblemData.h>

using namespace Antares::ModelerStudy::SystemModel;

namespace Antares::LinearProblem
{
namespace
{
double readVariable(const Api::IMipVariable& variable, ComponentValueSource source)
{
    switch (source)
    {
    case ComponentValueSource::VARIABLE_LOWER_BOUND:
        return variable.getLb();
    case ComponentValueSource::VARIABLE_UPPER_BOUND:
        return variable.getUb();
    default:
        return variable.solutionValue();
    }
}

double readParameter(const EvaluationContext& context,
                     const ComponentValueBinding& binding,
                     const ParameterTypeAndValue& parameter,
                     unsigned year,
                     unsigned firstTimeStep)
{
    if (isConstant(parameter.type))
    {
        return parameterValueToDouble(binding.id, parameter.value);
    }
    return context.getParameterValue(binding.id,
                                     year,
                                     isTimeDependent(parameter.type) ? firstTimeStep : 0);
}
} // namespace

GemsWeeklyData::GemsWeeklyData(const Api::ILinearProblemData* data,
                               const ScenarioGroupRepository& scenarios,
                               const Api::FillContext& context,
                               unsigned expectedTimeSteps):
    data_(data),
    scenarios_(scenarios),
    firstGlobalTimeStep_(context.getGlobalFirstTimeStep()),
    timeSteps_(expectedTimeSteps),
    year_(context.getYear())
{
    if (timeSteps_ == 0
        || timeSteps_ - 1 > std::numeric_limits<unsigned>::max() - firstGlobalTimeStep_)
    {
        throw GemsWeeklyDataError("Invalid number of time steps for weekly GEMS data: "
                                  + std::to_string(timeSteps_));
    }
    if (context.getLocalFirstTimeStep() > context.getLocalLastTimeStep()
        || context.getLocalNumberOfTimeSteps() != timeSteps_
        || context.getGlobalLastTimeStep() != firstGlobalTimeStep_ + (timeSteps_ - 1))
    {
        throw GemsWeeklyDataError("The solved problem does not cover the full GEMS week");
    }
}

void GemsWeeklyData::capture(const OptimEntityContainer& entities,
                             const Component& component,
                             const ComponentValueBinding& binding)
{
    if (binding.source == ComponentValueSource::PARAMETER)
    {
        return;
    }
    const Key key{component.Id(), binding.id, binding.source};
    if (captured_.contains(key))
    {
        return;
    }
    const auto prefix = "Component '" + component.Id() + "': ";
    const auto& variables = component.getModel()->Variables();
    const auto it = std::ranges::find(variables, binding.id, &Variable::Id);
    if (it == variables.end())
    {
        throw GemsWeeklyDataError(prefix + "no variable '" + binding.id + "' in the model");
    }
    const bool timeDependent = it->isTimeDependent();
    std::vector<double> result;
    try
    {
        const auto index = static_cast<unsigned>(std::distance(variables.begin(), it));
        const auto solved = entities.getComponentVariable(component,
                                                          index,
                                                          timeDependent ? timeSteps_ : 1);
        if (timeDependent)
        {
            result.reserve(timeSteps_);
            for (const auto& variable: solved)
            {
                result.push_back(readVariable(*variable, binding.source));
            }
        }
        else
        {
            result.assign(timeSteps_, readVariable(*solved.front(), binding.source));
        }
    }
    catch (const std::out_of_range&)
    {
        throw GemsWeeklyDataError(prefix + "variable '" + binding.id
                                  + "' is unavailable in the solved problem");
    }
    captured_.emplace(key, std::move(result));
}

std::span<const double> GemsWeeklyData::values(const Component& component,
                                               const ComponentValueBinding& binding) const
{
    const Key key{component.Id(), binding.id, binding.source};
    if (binding.source != ComponentValueSource::PARAMETER)
    {
        const auto it = captured_.find(key);
        if (it == captured_.end())
        {
            throw GemsWeeklyDataError("Component '" + component.Id() + "': value of variable '"
                                      + binding.id + "' has not been captured");
        }
        return it->second;
    }

    const EvaluationContext context(&component,
                                    data_,
                                    &scenarios_.scenario(component.getScenarioGroupId()));
    const auto parameter = context.getParameter(binding.id);
    if (isTimeDependent(parameter.type))
    {
        const auto series = context.getParameterValue(binding.id,
                                                      year_,
                                                      firstGlobalTimeStep_,
                                                      firstGlobalTimeStep_ + (timeSteps_ - 1));
        if (series.size() != timeSteps_)
        {
            throw GemsWeeklyDataError("Component '" + component.Id() + "': parameter '" + binding.id
                                      + "' does not cover the full GEMS week");
        }
        return series;
    }

    const auto existing = broadcastParameters_.find(key);
    if (existing != broadcastParameters_.end())
    {
        return existing->second;
    }
    const double value = readParameter(context, binding, parameter, year_, firstGlobalTimeStep_);
    return broadcastParameters_.try_emplace(key, timeSteps_, value).first->second;
}

double GemsWeeklyData::scalar(const Component& component,
                              const ComponentValueBinding& binding) const
{
    if (binding.source != ComponentValueSource::PARAMETER)
    {
        return values(component, binding).front();
    }
    const EvaluationContext context(&component,
                                    data_,
                                    &scenarios_.scenario(component.getScenarioGroupId()));
    return readParameter(context,
                         binding,
                         context.getParameter(binding.id),
                         year_,
                         firstGlobalTimeStep_);
}

unsigned GemsWeeklyData::firstGlobalTimeStep() const
{
    return firstGlobalTimeStep_;
}

unsigned GemsWeeklyData::timeSteps() const
{
    return timeSteps_;
}
} // namespace Antares::LinearProblem

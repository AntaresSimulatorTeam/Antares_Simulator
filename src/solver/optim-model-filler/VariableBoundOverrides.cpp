// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#include "antares/solver/optim-model-filler/VariableBoundOverrides.h"

#include <algorithm>
#include <fmt/format.h>
#include <string>

#include <antares/logs/logs.h>

namespace Antares::LinearProblem
{

void VariableBoundOverrides::reset(unsigned firstGlobalTimeStep)
{
    overrides_.clear();
    firstGlobalTimeStep_ = firstGlobalTimeStep;
}

void VariableBoundOverrides::setLowerBounds(const std::string& componentId,
                                            const std::string& variableId,
                                            std::vector<double> values)
{
    overrides_[{componentId, variableId}].lower = std::move(values);
}

void VariableBoundOverrides::setUpperBounds(const std::string& componentId,
                                            const std::string& variableId,
                                            std::vector<double> values)
{
    overrides_[{componentId, variableId}].upper = std::move(values);
}

bool VariableBoundOverrides::contains(std::string_view componentId,
                                      std::string_view variableId) const
{
    return find(componentId, variableId) != nullptr;
}

const VariableBoundOverrides::Bounds* VariableBoundOverrides::find(
  std::string_view componentId,
  std::string_view variableId) const
{
    const auto it = overrides_.find(
      std::pair<std::string_view, std::string_view>(componentId, variableId));
    return it == overrides_.end() ? nullptr : &it->second;
}

unsigned VariableBoundOverrides::apply(std::string_view componentId,
                                       std::string_view variableId,
                                       const Api::FillContext& ctx,
                                       std::vector<double>& lb,
                                       std::vector<double>& ub) const
{
    const auto* bounds = find(componentId, variableId);
    return bounds ? apply(componentId, variableId, *bounds, ctx, lb, ub) : 0;
}

unsigned VariableBoundOverrides::apply(std::string_view componentId,
                                       std::string_view variableId,
                                       const Bounds& bounds,
                                       const Api::FillContext& ctx,
                                       std::vector<double>& lb,
                                       std::vector<double>& ub) const
{
    const auto& [lower, upper] = bounds;

    unsigned nbLoosened = 0;
    std::string firstLoosened;
    const auto loosen =
      [&nbLoosened,
       &firstLoosened](const char* bound, double from, double to, std::size_t globalTimeStep)
    {
        if (nbLoosened++ == 0)
        {
            firstLoosened = fmt::format("{} bound {} -> {} at time step {}",
                                        bound,
                                        from,
                                        to,
                                        globalTimeStep);
        }
    };

    const auto nbTimeSteps = std::min({lb.size(), ub.size(), ctx.getLocalNumberOfTimeSteps()});
    for (std::size_t t = 0; t < nbTimeSteps; ++t)
    {
        const auto globalTimeStep = ctx.getGlobalFirstTimeStep() + t;
        if (globalTimeStep < firstGlobalTimeStep_)
        {
            continue;
        }
        const auto index = globalTimeStep - firstGlobalTimeStep_;
        if (index < lower.size())
        {
            lb[t] = std::max(lb[t], lower[index]);
            if (lb[t] > ub[t])
            {
                loosen("upper", ub[t], lb[t], globalTimeStep);
                ub[t] = lb[t];
            }
        }
        if (index < upper.size())
        {
            ub[t] = std::min(ub[t], upper[index]);
            if (ub[t] < lb[t])
            {
                loosen("lower", lb[t], ub[t], globalTimeStep);
                lb[t] = ub[t];
            }
        }
    }

    if (nbLoosened > 0)
    {
        logs.warning() << "Heuristic bounds of " << std::string(componentId) << "."
                       << std::string(variableId) << ": the model bound is loosened at "
                       << nbLoosened
                       << " time step(s) to keep the variable feasible (first: " << firstLoosened
                       << ")";
    }
    return nbLoosened;
}

} // namespace Antares::LinearProblem

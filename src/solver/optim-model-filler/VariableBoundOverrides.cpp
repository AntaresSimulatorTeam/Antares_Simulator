// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#include "antares/solver/optim-model-filler/VariableBoundOverrides.h"

#include <algorithm>
#include <cmath>
#include <fmt/format.h>
#include <limits>
#include <stdexcept>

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

void VariableBoundOverrides::apply(std::string_view componentId,
                                   std::string_view variableId,
                                   const Api::FillContext& ctx,
                                   std::vector<double>& lb,
                                   std::vector<double>& ub) const
{
    if (const auto* bounds = find(componentId, variableId))
    {
        apply(componentId, variableId, *bounds, ctx, lb, ub);
    }
}

void VariableBoundOverrides::apply(std::string_view componentId,
                                   std::string_view variableId,
                                   const Bounds& bounds,
                                   const Api::FillContext& ctx,
                                   std::vector<double>& lb,
                                   std::vector<double>& ub) const
{
    const auto& [lower, upper] = bounds;

    const auto nbTimeSteps = ctx.getLocalNumberOfTimeSteps();
    if (lb.size() != nbTimeSteps || ub.size() != nbTimeSteps)
    {
        throw std::invalid_argument(fmt::format("Invalid model bound dimensions for '{}.{}': "
                                                "expected {} time steps, got {} lower and {} upper",
                                                componentId,
                                                variableId,
                                                nbTimeSteps,
                                                lb.size(),
                                                ub.size()));
    }
    for (std::size_t t = 0; t < nbTimeSteps; ++t)
    {
        const auto globalTimeStep = ctx.getGlobalFirstTimeStep() + t;
        if (globalTimeStep < firstGlobalTimeStep_)
        {
            continue;
        }
        const auto index = globalTimeStep - firstGlobalTimeStep_;
        const bool hasLower = index < lower.size();
        const bool hasUpper = index < upper.size();
        if (!hasLower && !hasUpper)
        {
            continue;
        }
        constexpr auto infinity = std::numeric_limits<double>::infinity();
        const double proposedLb = hasLower ? lower[index] : -infinity;
        const double proposedUb = hasUpper ? upper[index] : infinity;
        const double newLb = std::max(lb[t], proposedLb);
        const double newUb = std::min(ub[t], proposedUb);
        if ((hasLower && !std::isfinite(proposedLb)) || (hasUpper && !std::isfinite(proposedUb))
            || newLb > newUb)
        {
            throw std::invalid_argument(fmt::format("Invalid heuristic bounds for '{}.{}' at time "
                                                    "step {}: proposed [{}, {}], model [{}, {}]",
                                                    componentId,
                                                    variableId,
                                                    globalTimeStep,
                                                    proposedLb,
                                                    proposedUb,
                                                    lb[t],
                                                    ub[t]));
        }
        lb[t] = newLb;
        ub[t] = newUb;
    }
}

} // namespace Antares::LinearProblem

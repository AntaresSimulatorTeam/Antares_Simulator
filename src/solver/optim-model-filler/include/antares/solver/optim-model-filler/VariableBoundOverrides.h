// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <antares/optimisation/linear-problem-api/ILinearProblemData.h>

namespace Antares::LinearProblem
{

/**
 * Bounds computed outside of the model (typically by a thermal heuristic between two
 * optimisations) that tighten the bounds of time-dependent component variables when the
 * optimisation problem is built.
 *
 * Values are indexed by time step, index 0 being the global time step given to reset().
 * A lower bound override never loosens the lower bound of the model, and raises the upper bound if
 * needed to keep the variable feasible (and conversely for an upper bound override).
 */
class VariableBoundOverrides final
{
public:
    /// Overridden bounds of a variable, indexed by time step from the global time step of reset()
    struct Bounds
    {
        std::vector<double> lower;
        std::vector<double> upper;
    };

    /// Removes all overrides, and sets the global time step of index 0
    void reset(unsigned firstGlobalTimeStep);

    void setLowerBounds(const std::string& componentId,
                        const std::string& variableId,
                        std::vector<double> values);
    void setUpperBounds(const std::string& componentId,
                        const std::string& variableId,
                        std::vector<double> values);

    [[nodiscard]] bool contains(std::string_view componentId, std::string_view variableId) const;

    /// The overridden bounds of a variable, nullptr if there are none (no string is allocated)
    [[nodiscard]] const Bounds* find(std::string_view componentId,
                                     std::string_view variableId) const;

    [[nodiscard]] bool empty() const
    {
        return overrides_.empty();
    }

    /**
     * Applies the overrides of a variable to its bounds. A model bound loosened to keep the
     * variable feasible is reported by a warning.
     * @param lb, ub bounds of the variable, indexed by local time step of ctx
     * @return the number of time steps where a model bound was loosened
     */
    unsigned apply(std::string_view componentId,
                   std::string_view variableId,
                   const Api::FillContext& ctx,
                   std::vector<double>& lb,
                   std::vector<double>& ub) const;

    /// Same as above with the bounds given by find(): a single lookup per variable
    unsigned apply(std::string_view componentId,
                   std::string_view variableId,
                   const Bounds& bounds,
                   const Api::FillContext& ctx,
                   std::vector<double>& lb,
                   std::vector<double>& ub) const;

private:
    /// Orders the (component id, variable id) keys, and compares them to pairs of string views
    struct KeyLess
    {
        using is_transparent = void;

        template<class Lhs, class Rhs>
        bool operator()(const Lhs& lhs, const Rhs& rhs) const
        {
            return std::pair<std::string_view, std::string_view>(lhs.first, lhs.second)
                   < std::pair<std::string_view, std::string_view>(rhs.first, rhs.second);
        }
    };

    std::map<std::pair<std::string, std::string>, Bounds, KeyLess> overrides_;
    unsigned firstGlobalTimeStep_ = 0;
};

} // namespace Antares::LinearProblem

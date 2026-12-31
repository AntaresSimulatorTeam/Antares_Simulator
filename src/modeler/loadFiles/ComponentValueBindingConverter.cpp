// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#include "ComponentValueBindingConverter.h"

#include <algorithm>
#include <fmt/format.h>

#include <boost/algorithm/string/predicate.hpp>

#include <antares/exception/InvalidArgumentError.hpp>
#include <antares/solver/modeler/loadFiles/loadFiles.h>
#include <antares/study/system-model/component.h>

using namespace Antares::ModelerStudy::SystemModel;
using namespace Antares::IO::Inputs;

namespace Antares::Solver::LoadFiles
{
ComponentValueSource convertComponentValueSource(const std::string& type,
                                                 const std::string& errorPrefix)
{
    using enum ComponentValueSource;
    if (type == "parameter")
    {
        return PARAMETER;
    }
    if (type == "variable-solution")
    {
        return VARIABLE_SOLUTION;
    }
    if (type == "variable-lower-bound")
    {
        return VARIABLE_LOWER_BOUND;
    }
    if (type == "variable-upper-bound")
    {
        return VARIABLE_UPPER_BOUND;
    }
    throw Error::InvalidArgumentError(errorPrefix + "unknown component value source '" + type
                                      + "'");
}

void checkComponentValueBinding(const YmlModel::Model& model,
                                const ComponentValueBinding& binding,
                                ExpectedTimeDependency expected,
                                const std::string& prefix)
{
    using enum ComponentValueSource;
    const auto& [id, source] = binding;
    if (source == PARAMETER)
    {
        const auto it = std::ranges::find(model.parameters, id, &YmlModel::Parameter::id);
        if (it == model.parameters.end())
        {
            throw Error::InvalidArgumentError(prefix + "no parameter '" + id + "' in the model");
        }
        if (expected == ExpectedTimeDependency::TIME_DEPENDENT && !it->time_dependent)
        {
            throw Error::InvalidArgumentError(prefix + "'" + id + "' must be time-dependent");
        }
        // For scalar parameters, check actual variability when the component is loaded.
        return;
    }

    const auto it = std::ranges::find(model.variables, id, &YmlModel::Variable::id);
    if (it == model.variables.end())
    {
        throw Error::InvalidArgumentError(prefix + "no variable '" + id + "' in the model");
    }
    if (!boost::iequals(it->location, "subproblems")
        && !boost::iequals(it->location, "master-and-subproblems"))
    {
        throw Error::InvalidArgumentError(prefix + "'" + id
                                          + "' must be located in the subproblems");
    }
    if (expected == ExpectedTimeDependency::CONSTANT && it->time_dependent)
    {
        throw Error::InvalidArgumentError(prefix + "'" + id + "' must not be time-dependent");
    }
    if (expected == ExpectedTimeDependency::TIME_DEPENDENT && !it->time_dependent)
    {
        throw Error::InvalidArgumentError(prefix + "'" + id + "' must be time-dependent");
    }

    if (source == VARIABLE_LOWER_BOUND || source == VARIABLE_UPPER_BOUND)
    {
        const bool isLower = source == VARIABLE_LOWER_BOUND;
        const auto& bound = isLower ? it->lower_bound : it->upper_bound;
        if (bound.input_expr.empty() && it->variable_type != YmlModel::ValueType::BOOL)
        {
            throw Error::InvalidArgumentError(prefix + "'" + id + "' has no "
                                              + (isLower ? "lower" : "upper") + " bound");
        }
    }
}

void checkComponentParameterBinding(const Component& component,
                                    const ComponentValueBinding& binding,
                                    ExpectedTimeDependency expected,
                                    std::string_view role)
{
    if (binding.source != ComponentValueSource::PARAMETER
        || expected == ExpectedTimeDependency::ANY)
    {
        return;
    }

    const bool timeDependent = LinearProblem::isTimeDependent(
      component.getParameterValues().at(binding.id).type);
    const bool expectsTimeSeries = expected == ExpectedTimeDependency::TIME_DEPENDENT;
    if (timeDependent != expectsTimeSeries)
    {
        throw ErrorLoadingYaml(fmt::format("Component '{}': parameter '{}' is used as {} and must "
                                           "{}be time-dependent",
                                           component.Id(),
                                           binding.id,
                                           role,
                                           expectsTimeSeries ? "" : "not "));
    }
}
} // namespace Antares::Solver::LoadFiles

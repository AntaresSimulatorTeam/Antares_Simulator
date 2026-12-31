// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <string>

namespace Antares::ModelerStudy::SystemModel
{
enum class ComponentValueSource
{
    PARAMETER,
    VARIABLE_SOLUTION,
    VARIABLE_LOWER_BOUND,
    VARIABLE_UPPER_BOUND
};

struct ComponentValueBinding
{
    std::string id; ///< Parameter or variable id in the model.
    ComponentValueSource source = ComponentValueSource::PARAMETER;
};

enum class ExpectedTimeDependency
{
    CONSTANT,
    TIME_DEPENDENT,
    ANY
};
} // namespace Antares::ModelerStudy::SystemModel

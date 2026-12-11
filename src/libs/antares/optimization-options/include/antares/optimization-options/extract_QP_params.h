// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <ortools/math_opt/cpp/parameters.h>
#include <string>

namespace Antares::Optimization
{
operations_research::math_opt::SolveParameters extractQPparams(const std::string& parameters);
} // namespace Antares::Optimization

// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#pragma once
#include <optional>
#include <string>

#include "antares/optimisation/linear-problem-api/hasStatus.h"

namespace Antares::IO::Outputs
{
using BlockIndex = unsigned;       // 0-based index of an optimised block
using AbsoluteTimeStep = unsigned; // time step counted from the start of the year
using LocalTimeStep = unsigned;    // time step within the block being filled

struct SimulationTableEntry
{
    BlockIndex block;
    std::optional<std::string> component;
    std::string output;
    std::optional<AbsoluteTimeStep> absolute_time_index;
    std::optional<unsigned> block_time_index;
    unsigned scenario_index;
    std::optional<double> value;
    std::optional<Antares::LinearProblem::Api::MipBasisStatus> status;
};
} // namespace Antares::IO::Outputs

// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <cstdint>
#include <optional>
#include <string>

namespace Antares::Optimization
{
enum class SolverParamEmphasis
{
    OFF,
    LOW,
    MEDIUM,
    HIGH,
    VERY_HIGH
};

struct SolverParams
{
    std::optional<int64_t> iteration_limit;
    std::optional<int64_t> node_limit;
    std::optional<double> cutoff_limit;
    std::optional<double> objective_limit;
    std::optional<double> best_bound_limit;
    std::optional<int32_t> solution_limit;
    std::optional<int32_t> threads;
    std::optional<int32_t> random_seed;
    std::optional<double> absolute_gap_tolerance;
    std::optional<double> relative_gap_tolerance;
    std::optional<int32_t> solution_pool_size;
    std::optional<SolverParamEmphasis> presolve;
    std::optional<SolverParamEmphasis> cuts;
    std::optional<SolverParamEmphasis> heuristics;
    std::optional<SolverParamEmphasis> scaling;

    bool operator==(const SolverParams&) const = default;

    bool empty() const
    {
        return *this == SolverParams{};
    }
};

SolverParams extractQPparams(const std::string& parameters);
} // namespace Antares::Optimization

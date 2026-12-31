// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <stdexcept>

#include <antares/modeler-optimisation-container/GemsWeeklyData.h>
#include <antares/solver/optim-model-filler/VariableBoundOverrides.h>
#include <antares/study/system-model/heuristic.h>

namespace Antares::Solver
{
struct ModelerData;
}

namespace Antares::LinearProblem
{
class OptimEntityContainer;
}

namespace Antares::ModelerStudy::SystemModel
{
class Component;
}

namespace Antares::Optimization
{

/// Error raised when the heuristics of the GEMS components cannot be applied (inconsistent
/// heuristic definition, missing value of the first optimisation...)
class GemsHeuristicError final: public std::runtime_error
{
public:
    using std::runtime_error::runtime_error;
};

/// Captures one successful weekly solve and computes bound overrides for the second pass.
class GemsHeuristicSession
{
public:
    GemsHeuristicSession(const Solver::ModelerData& modelerData,
                         const LinearProblem::OptimEntityContainer& entities,
                         const LinearProblem::Api::FillContext& context,
                         unsigned nbTimeSteps);

    [[nodiscard]] LinearProblem::VariableBoundOverrides computeOverrides() const;

private:
    using Component = ModelerStudy::SystemModel::Component;
    void runHeuristic(LinearProblem::VariableBoundOverrides&,
                      const Component&,
                      const ModelerStudy::SystemModel::FastHeuristic&) const;
    void runHeuristic(LinearProblem::VariableBoundOverrides&,
                      const Component&,
                      const ModelerStudy::SystemModel::AccurateHeuristic&) const;

    const Solver::ModelerData& modelerData_;
    LinearProblem::GemsWeeklyData data_;
};

} // namespace Antares::Optimization

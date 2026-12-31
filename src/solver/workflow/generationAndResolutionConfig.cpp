// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#include "antares/solver/workflow/generationAndResolutionConfig.h"

#include <antares/solver/modeler/ModelerData.h>
#include <antares/solver/optimisation/MipDetection.h>
#include <antares/solver/optimisation/gemsThermalHeuristics.h>
#include <antares/study/system-model/component.h>
#include <antares/study/system-model/model.h>
#include <antares/study/system-model/optimConfig.h>

using namespace Antares::Optimization;
using namespace Antares::Solver::Config;

namespace Antares::Solver::Workflow
{
static GenerationAndResolutionConfig buildLegacyConfig(Data::UnitCommitmentMode ucMode)
{
    GenerationAndResolutionConfig config;
    config.legacyCommitmentIsInteger = ucMode == Data::ucMILP;
    config.useThermalHeuristic = (ucMode == Data::ucHeuristicFast
                                  || ucMode == Data::ucHeuristicAccurate);
    config.subproblems = config.legacyCommitmentIsInteger ? SolverType::MILP : SolverType::LP;
    return config;
}

static SolverType determineMasterSolverType(ResolutionMode resMode, const ModelerData* modelerData)
{
    if (resMode == ResolutionMode::BENDERS_DECOMPOSITION
        && !hasIntegerVariables(modelerData, Location::MASTER))
    {
        return SolverType::LP;
    }
    return SolverType::MILP;
}

static SolverType determineSubproblemSolverType(bool legacyCommitmentIsInteger,
                                                const ModelerData* modelerData)
{
    if (legacyCommitmentIsInteger || hasIntegerVariables(modelerData, Location::SUBPROBLEMS))
    {
        return SolverType::MILP;
    }

    return SolverType::LP;
}

static void applyModelerConfig(GenerationAndResolutionConfig& config,
                               const ModelerData* modelerData)
{
    auto resMode = modelerData->resolutionMode;
    config.resolutionMode = resMode;
    config.master = determineMasterSolverType(resMode, modelerData);
    config.subproblems = determineSubproblemSolverType(config.legacyCommitmentIsInteger,
                                                       modelerData);
    config.useGemsThermalHeuristics = hasHeuristicComponents(*modelerData);
}

GenerationAndResolutionConfig getWorkflow(const Data::Study& study)
{
    // legacy behavior is default
    const auto ucMode = study.parameters.unitCommitment.ucMode;
    auto config = buildLegacyConfig(ucMode);

    // modeler allows more complex config
    if (auto* modelerData = study.getModelerData(); modelerData)
    {
        applyModelerConfig(config, modelerData);
    }

    // The expansion mode runs a single optimisation: the heuristics, run between two
    // optimisations, would be silently skipped
    if (config.useGemsThermalHeuristics && study.parameters.mode == Data::SimulationMode::Expansion)
    {
        throw GemsHeuristicError("GEMS integer strategy 'heuristic' is not supported in "
                                 "expansion mode");
    }
    if (config.useGemsThermalHeuristics
        && study.parameters.simplexOptimizationRange != Data::sorWeek)
    {
        throw GemsHeuristicError("GEMS integer strategy 'heuristic' requires weekly optimization "
                                 "(simplex-range = week)");
    }
    return config;
}

} // namespace Antares::Solver::Workflow

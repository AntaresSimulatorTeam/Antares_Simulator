// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#include <cassert>

#include <antares/antares/fatal-error.h>
#include <antares/logs/logs.h>
#include "antares/io/outputs/SimulationTable.h"
#include "antares/optimization-options/options.h"
#include "antares/solver/optimisation/opt_fonctions.h"
#include "antares/solver/optimisation/opt_structure_probleme_a_resoudre.h"
#include "antares/solver/optimisation/simplex/InfeasibilityAnalyzer.h"
#include "antares/solver/optimisation/simplex/LpFiller.h"
#include "antares/solver/optimisation/simplex/SimplexOrchestrator.h"
#include "antares/solver/optimisation/simplex/SimplexResult.h"
#include "antares/solver/utils/opt_period_string_generator.h"
#include "antares/study/InactiveComponentsAnalyzer.h"
#include "antares/writer/i_writer.h"

using Antares::Solver::Optimization::Simplex::applyResults;
using Antares::Solver::Optimization::Simplex::InfeasibilityAnalyzer;
using Antares::Solver::Optimization::Simplex::SimplexOrchestrator;

namespace Antares::Solver::Optimization
{

bool OPT_AppelDuSimplexe(const Antares::Optimization::LinearOptimOptions& options,
                         PROBLEME_HEBDO& problemeHebdo,
                         int NumIntervalle,
                         int optimizationNumber,
                         const OptPeriodStringGenerator& optPeriodStringGenerator,
                         IResultWriter& writer,
                         IO::Outputs::SimulationTable* simulationTable,
                         const Antares::Data::InactiveComponentsAnalyzer* inactiveComponents,
                         const LinearProblem::VariableBoundOverrides* boundOverrides)
{
    SimplexOrchestrator orchestrator(options,
                                     problemeHebdo,
                                     NumIntervalle,
                                     optimizationNumber,
                                     optPeriodStringGenerator,
                                     writer,
                                     simulationTable,
                                     inactiveComponents);
    auto result = orchestrator.solve(boundOverrides);
    const int opt = optimizationNumber - 1;
    assert(opt >= 0 && opt < 2);
    problemeHebdo.timeMeasure[opt] = result.timeMeasure;

    if (result.success)
    {
        Simplex::applyResults(problemeHebdo, result, NumIntervalle, optimizationNumber);
        return true;
    }
    else
    {
        return InfeasibilityAnalyzer::analyze(problemeHebdo,
                                              result.originalProblem,
                                              options,
                                              NumIntervalle,
                                              optPeriodStringGenerator,
                                              writer,
                                              optimizationNumber,
                                              boundOverrides);
    }
}

} // namespace Antares::Solver::Optimization

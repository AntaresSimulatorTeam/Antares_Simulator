// Copyright 2007-2026, RTE (https://www.rte-france.com)
// SPDX-License-Identifier: MPL-2.0

#include "antares/solver/optimisation/LegacySimulationTableSnapshot.h"

#include <algorithm>
#include <cassert>
#include <mutex>
#include <utility>
#include <vector>

#include <antares/antares/constants.h>
#include <antares/logs/logs.h>
#include "antares/io/outputs/SimulationTableGenerator.h"
#include "antares/modeler-optimisation-container/OptimEntityContainer.h"
#include "antares/solver/modeler/ModelerData.h"
#include "antares/solver/optimisation/HebdoAreaPriceProvider.h"
#include "antares/solver/optimisation/LegacyExtraOutputs.h"
#include "antares/solver/optimisation/LegacyVariableInfo.h"
#include "antares/solver/optimisation/opt_structure_probleme_a_resoudre.h"
#include "antares/solver/optimisation/variables/VariableManagerUtils.h"
#include "antares/solver/simulation/sim_structure_probleme_economique.h"

using Antares::IO::Outputs::BlockOrigin;
using Antares::IO::Outputs::SimulationTable;
using Antares::LinearProblem::Api::FillContext;

namespace Antares::Optimization
{

using Data::InactiveComponentsAnalyzer;

namespace
{
// The post-processed solution, read back from the result address tables without
// touching the solver state. Post-processes mutate PROBLEME_HEBDO's result
// structures in place and never write into ProblemeAResoudre's X / duals, and
// each address points at the exact result slot the solve published with
// `*address = X[i]`.
struct StageSolution
{
    std::vector<double> primal;
    std::vector<double> duals;
};

// Entries without an address are never published to the results, so they keep
// the value the optimizer left. Post-processing cannot change them, except the
// parts of a moved link flow (see splitMovedFlows).
std::vector<double> readBackFromAddresses(const std::vector<double>& values,
                                          const std::vector<double*>& addresses)
{
    std::vector<double> out = values;
    const std::size_t count = std::min(out.size(), addresses.size());
    for (std::size_t i = 0; i < count; ++i)
    {
        if (addresses[i] != nullptr)
        {
            out[i] = *addresses[i];
        }
    }
    return out;
}

// The direct / indirect parts of a link's flow have no result address: split again
// the flows moved by post-processing (curtailment sharing), net of the loop flow,
// as the legacy hurdle cost output does. The other flows keep the solver's split.
void splitMovedFlows(PROBLEME_HEBDO& problemeHebdo, std::vector<double>& primal)
{
    const std::vector<double>& solved = problemeHebdo.ProblemeAResoudre->X;
    auto variableManager = VariableManagerFromProblemHebdo(&problemeHebdo);
    for (uint32_t interco = 0; interco < problemeHebdo.NombreDInterconnexions; ++interco)
    {
        const COUTS_DE_TRANSPORT& hurdleCosts = problemeHebdo.CoutDeTransport[interco];
        if (!hurdleCosts.IntercoGereeAvecDesCouts)
        {
            continue; // no split variables
        }
        for (int pdt = 0; pdt < problemeHebdo.NombreDePasDeTempsPourUneOptimisation; ++pdt)
        {
            const int flow = variableManager.DirectFlow(interco, pdt);
            if (primal[flow] == solved[flow])
            {
                continue;
            }
            const double loopFlow = hurdleCosts.IntercoGereeAvecLoopFlow
                                      ? problemeHebdo.ValeursDeNTC[pdt]
                                          .ValeurDeLoopFlowOrigineVersExtremite[interco]
                                      : 0.;
            const double netFlow = primal[flow] - loopFlow;
            primal[variableManager.PositiveDirectFlow(interco, pdt)] = std::max(netFlow, 0.);
            primal[variableManager.PositiveIndirectFlow(interco, pdt)] = std::max(-netFlow, 0.);
        }
    }
}

StageSolution stageSolution(PROBLEME_HEBDO& problemeHebdo)
{
    const PROBLEME_ANTARES_A_RESOUDRE& problem = *problemeHebdo.ProblemeAResoudre;
    StageSolution solution{
      readBackFromAddresses(problem.X, problem.AdresseOuPlacerLaValeurDesVariablesOptimisees),
      readBackFromAddresses(problem.CoutsMarginauxDesContraintes,
                            problem.AdresseOuPlacerLaValeurDesCoutsMarginaux)};
    splitMovedFlows(problemeHebdo, solution.primal);
    return solution;
}

std::once_flag dailyRangeWarningFlag;
} // namespace

void FillLegacySimulationTable(SimulationTable& simulationTable,
                               PROBLEME_HEBDO& problemeHebdo,
                               const LegacySolution& solution,
                               const FillContext& fillContext,
                               const LegacyNameMapper& nameMapper,
                               const BlockOrigin& blockOrigin,
                               const InactiveComponentsAnalyzer* inactiveComponents)
{
    const PROBLEME_ANTARES_A_RESOUDRE& problem = *problemeHebdo.ProblemeAResoudre;

    // LegacyVariablesInfo and CoutLineaire are sized to NombreDeVariables in
    // resizeProbleme, and the solution view mirrors X, so the index-based reads
    // below are always in bounds.
    assert(problem.LegacyVariablesInfo.size() == static_cast<std::size_t>(problem.NombreDeVariables)
           && solution.primal.size() == static_cast<std::size_t>(problem.NombreDeVariables));
    const unsigned weekStart = problemeHebdo.weekInTheYear * Constants::nbHoursInAWeek;
    for (int index = 0; index < problem.NombreDeVariables; ++index)
    {
        const auto& info = problem.LegacyVariablesInfo[static_cast<std::size_t>(index)];
        if (!info)
        {
            continue;
        }

        // Variable names carry the time step 168 * weekInTheYear + pdt: recover pdt.
        const auto time = IO::Outputs::toTimeBlock(fillContext,
                                                   blockOrigin,
                                                   info->timeIndex - weekStart);
        simulationTable.addEntry({.block = time.block,
                                  .component = info->component,
                                  .output = nameMapper.mapOutput(info->name),
                                  .absolute_time_index = time.absoluteTimeIndex,
                                  .block_time_index = time.blockTimeIndex,
                                  .scenario_index = fillContext.getYear(),
                                  .value = solution.primal[static_cast<std::size_t>(index)],
                                  .status = std::nullopt});
    }

    AddLegacyExtraOutputs(simulationTable,
                          problemeHebdo,
                          solution,
                          fillContext,
                          blockOrigin,
                          inactiveComponents);
}

BlockOrigin LegacyBlockOrigin(const PROBLEME_HEBDO& problemeHebdo, int interval)
{
    const auto weekStart = static_cast<IO::Outputs::AbsoluteTimeStep>(
      problemeHebdo.HeureDansLAnnee);
    if (problemeHebdo.OptimisationAuPasHebdomadaire)
    {
        return {.block = problemeHebdo.weekInTheYear, .firstTimeStep = weekStart};
    }
    // Daily optimisation: each day is its own block, counted from the simulation start.
    constexpr unsigned daysInAWeek = Constants::nbHoursInAWeek / HOURS_PER_DAY;
    const auto day = static_cast<unsigned>(interval);
    return {.block = problemeHebdo.weekInTheYear * daysInAWeek + day,
            .firstTimeStep = weekStart + day * HOURS_PER_DAY};
}

void DumpSimulationTableAfterPostProcess(SimulationTable& simulationTable,
                                         PROBLEME_HEBDO& problemeHebdo,
                                         const FillContext& fillContext,
                                         const BlockOrigin& blockOrigin,
                                         const InactiveComponentsAnalyzer* inactiveComponents)
{
    if (!problemeHebdo.OptimisationAuPasHebdomadaire)
    {
        std::call_once(dailyRangeWarningFlag,
                       []
                       {
                           logs.warning() << "Simulation tables are not produced after "
                                             "post-processing when the simplex optimization "
                                             "range is daily";
                       });
        return;
    }

    // Modeler rows first, as during the solve, so a stage table has the same
    // row order as the optimisation ones. The LP kept on problemeHebdo is the
    // last pass' solved problem: a failing week throws before post-processes
    // run, and post-processing never mutates the solver's solution, so the
    // objective read from it here is the value the solver left.
    if (problemeHebdo.modelerData && problemeHebdo.ortoolsProblem_
        && problemeHebdo.optimEntityContainer)
    {
        const auto& lp = *problemeHebdo.ortoolsProblem_;
        const HebdoAreaPriceProvider areaPriceProvider(problemeHebdo, lp);
        IO::Outputs::FillSimulationTable(simulationTable,
                                         lp,
                                         lp.objectiveValue(),
                                         *problemeHebdo.modelerData,
                                         *problemeHebdo.optimEntityContainer,
                                         fillContext,
                                         blockOrigin,
                                         true,
                                         &areaPriceProvider);
    }

    static constexpr LegacyNameMapper nameMapper;

    const StageSolution solution = stageSolution(problemeHebdo);
    FillLegacySimulationTable(simulationTable,
                              problemeHebdo,
                              {solution.primal, solution.duals},
                              fillContext,
                              nameMapper,
                              blockOrigin,
                              inactiveComponents);
}

} // namespace Antares::Optimization
